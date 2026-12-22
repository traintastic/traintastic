/**
 * This file is part of Traintastic,
 * see <https://github.com/traintastic/traintastic>.
 *
 * Copyright (C) 2026 Reinder Feenstra
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include "sprogkernel.hpp"
#include "sprogmessages.hpp"
#include "../dcc/messages.hpp"
#include "../../../core/eventloop.hpp"
#include "../../../log/log.hpp"
#include "../../../log/logmessageexception.hpp"
#include "../../../utils/fromchars.hpp"
#include "../../../utils/setthreadname.hpp"

namespace {

constexpr auto dccPacketInterval = std::chrono::milliseconds(20);
constexpr auto statusInterval = std::chrono::seconds(2);

constexpr float voltageMultiplier = 4.88e-3f; //!< ADC steps of 4.88 mV, most likely a resistor divider is used.
constexpr float currentMultiplier = 4.88e-3f / 0.47f; //!< ADC steps of 4.88 mV across 0.47 Ohm shunt to Ampere. (See JMRI sources)

}

namespace SProg {

Kernel::Kernel(std::string logId_, const Config& config, bool simulation)
  : KernelBase(std::move(logId_))
  , m_simulation{simulation}
  , m_dccPacketTimer{ioContext()}
  , m_statusTimer{ioContext()}
  , m_config{config}
{
  assert(isEventLoopThread());
}

void Kernel::setConfig(const Config& config)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, newConfig=config]()
    {
      if(m_config.locoF0F4Repeat == 0 && newConfig.locoF0F4Repeat != 0)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::F0F4);
      }
      if(m_config.locoF5F8Repeat == 0 && newConfig.locoF5F8Repeat != 0)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::F5F8);
      }
      if(m_config.locoF9F12Repeat == 0 && newConfig.locoF9F12Repeat != 0)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::F9F12);
      }
      if(m_config.locoF13F20Repeat == 0 && newConfig.locoF13F20Repeat != 0)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::F13F20);
      }
      if(m_config.locoF21F28Repeat == 0 && newConfig.locoF21F28Repeat != 0)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::F21F28);
      }
      m_config = newConfig;
    });
}

void Kernel::start()
{
  assert(isEventLoopThread());
  assert(m_ioHandler);

  m_thread = std::thread(
    [this]()
    {
      setThreadName("sprog");
      auto work = std::make_shared<boost::asio::io_context::work>(m_ioContext);
      m_ioContext.run();
    });

  boost::asio::post(m_ioContext,
    [this]()
    {
      try
      {
        m_ioHandler->start();
      }
      catch(const LogMessageException& e)
      {
        EventLoop::call(
          [this, e]()
          {
            Log::log(logId, e.message(), e.args());
            error();
          });
        return;
      }
    });
}

void Kernel::stop()
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this]()
    {
      m_dccPacketTimer.cancel();
      m_ioHandler->stop();
      m_ioContext.stop();
    });

  m_thread.join();
}

void Kernel::started()
{
  assert(isKernelThread());

  send(Messages::help());
  send(Messages::getMode());
  send(Messages::getStatus());
  send("I"); // what does it mean, current limit?
  send(Messages::ztcCompatibilityMode(m_config.ztcCompatibilityMode));

  restartStatusTimer();

  ::KernelBase::started();
}

void Kernel::receive(std::string_view message)
{
  assert(isKernelThread());

  if(m_config.debugLogRXTX)
  {
    EventLoop::call(
      [this, msg=std::string(message)]()
      {
        Log::log(logId, LogMessage::D2002_RX_X, msg);
      });
  }

  if(message.starts_with("S=") && message.size() >= 13) // status response, e.g. "S=h0001 h0001 h60A36F"
  {
    uint16_t voltage;
    if(message[2] == 'h' && fromChars(message.substr(3, 4), voltage, 16).ec == std::errc{})
    {
      m_status.voltage = voltage * voltageMultiplier;
    }

    uint16_t current;
    if(message[8] == 'h' && fromChars(message.substr(9, 4), current, 16).ec == std::errc{})
    {
      m_status.current = current * currentMultiplier;
    }

    // 3rd value:
    // seems to be a 24bit monotonic counter running at approx 17.29 kHz (57.8 us per increment)
    // most likely the timer for DCC timing, a half one bit is generally 58 us.
  }
  else
  if(message.starts_with("M=h")) // mode response, e.g. "M=h0800"
  {
    uint16_t mode;
    if(fromChars(message.substr(3), mode, 16).ec == std::errc{})
    {
      m_mode = Mode(mode);
    }
  }
  else if(message.find("SPROG") != std::string_view::npos) // help response, e.g. "SPROG II Ver 4.8"
  {
    EventLoop::call(
      [this, text=std::string(message)]()
      {
        Log::log(logId, LogMessage::I2005_X, text);
      });
  }
}

void Kernel::powerOff()
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this]()
    {
      if(m_powerOn != TriState::False)
      {
        send(Messages::powerOff());
        m_powerOn = TriState::False;

        m_dccPacketTimer.cancel();
      }
    });
}

void Kernel::powerOn()
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this]()
    {
      if(m_powerOn != TriState::True)
      {
        send(Messages::powerOn());
        m_powerOn = TriState::True;

        restartPacketTimer();
      }
    });
}

void Kernel::setReset(bool value)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, value]()
    {
      if(!m_reset && value && m_powerOn == TriState::True)
      {
        m_packetBuffer.erase(PacketBuffer::Instruction::SpeedDirection);

        auto& packet = m_packetQueue.emplace(Packet{});
        packet.repeat = 10;
        packet.length = sizeof(DCC::BroadcastLocomotiveEStop);
        new(packet.data) DCC::BroadcastLocomotiveEStop();
      }
      m_reset = value;
    });
}

void Kernel::setLocoSpeedDirection(uint16_t address, bool longAddress, uint8_t speedStep, uint8_t speedSteps, bool forward, bool eStop, bool f0)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, speedStep, speedSteps, forward, eStop, f0]()
    {
      Packet packet;
      packet.repeat = 0; // forever
      switch(speedSteps)
      {
        case 14:
        {
          if(!longAddress)
          {
            packet.length = sizeof(DCC::LocomotiveShortSpeed14);
            new(packet.data) DCC::LocomotiveShortSpeed14(address, speedStep, forward, eStop | m_reset, f0);
          }
          else
          {
            packet.length = sizeof(DCC::LocomotiveLongSpeed14);
            new(packet.data) DCC::LocomotiveLongSpeed14(address, speedStep, forward, eStop | m_reset, f0);
          }
          break;
        }
        case 28:
          if(!longAddress)
          {
            packet.length = sizeof(DCC::LocomotiveShortSpeed28);
            new(packet.data) DCC::LocomotiveShortSpeed28(address, speedStep, forward, eStop | m_reset);
          }
          else
          {
            packet.length = sizeof(DCC::LocomotiveLongSpeed28);
            new(packet.data) DCC::LocomotiveLongSpeed28(address, speedStep, forward, eStop | m_reset);
          }
          break;

        case 128:
          if(!longAddress)
          {
            packet.length = sizeof(DCC::LocomotiveShortSpeed128);
            new(packet.data) DCC::LocomotiveShortSpeed128(address, speedStep, forward, eStop | m_reset);
          }
          else
          {
            packet.length = sizeof(DCC::LocomotiveLongSpeed128);
            new(packet.data) DCC::LocomotiveLongSpeed128(address, speedStep, forward, eStop | m_reset);
          }
          break;

        default:
          assert(false);
          return;
      }

      m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::SpeedDirection, packet);
    });
}

void Kernel::setLocoF0F4(uint16_t address, bool longAddress, bool f0, bool f1, bool f2, bool f3, bool f4)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, f0, f1, f2, f3, f4]()
    {
      Packet packet;
      packet.repeat = m_config.locoF0F4Repeat;
      if(!longAddress)
      {
        packet.length = sizeof(DCC::LocomotiveShortF0F4);
        new(packet.data) DCC::LocomotiveShortF0F4(address, f0, f1, f2, f3, f4);
      }
      else
      {
        packet.length = sizeof(DCC::LocomotiveLongF0F4);
        new(packet.data) DCC::LocomotiveLongF0F4(address, f0, f1, f2, f3, f4);
      }

      if(m_config.locoF0F4Repeat == 0)
      {
        m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::F0F4, packet);
      }
      else
      {
        m_packetQueue.emplace(packet);
      }
    });
}

void Kernel::setLocoF5F8(uint16_t address, bool longAddress, bool f5, bool f6, bool f7, bool f8)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, f5, f6, f7, f8]()
    {
      Packet packet;
      packet.repeat = m_config.locoF5F8Repeat;
      if(!longAddress)
      {
        packet.length = sizeof(DCC::LocomotiveShortF5F8);
        new(packet.data) DCC::LocomotiveShortF5F8(address, f5, f6, f7, f8);
      }
      else
      {
        packet.length = sizeof(DCC::LocomotiveLongF5F8);
        new(packet.data) DCC::LocomotiveLongF5F8(address, f5, f6, f7, f8);
      }

      if(m_config.locoF5F8Repeat == 0)
      {
        m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::F5F8, packet);
      }
      else
      {
        m_packetQueue.emplace(packet);
      }
    });
}

void Kernel::setLocoF9F12(uint16_t address, bool longAddress, bool f9, bool f10, bool f11, bool f12)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, f9, f10, f11, f12]()
    {
      Packet packet;
      packet.repeat = m_config.locoF9F12Repeat;
      if(!longAddress)
      {
        packet.length = sizeof(DCC::LocomotiveShortF9F12);
        new(packet.data) DCC::LocomotiveShortF9F12(address, f9, f10, f11, f12);
      }
      else
      {
        packet.length = sizeof(DCC::LocomotiveLongF9F12);
        new(packet.data) DCC::LocomotiveLongF9F12(address, f9, f10, f11, f12);
      }

      if(m_config.locoF9F12Repeat == 0)
      {
        m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::F9F12, packet);
      }
      else
      {
        m_packetQueue.emplace(packet);
      }
    });
}

void Kernel::setLocoF13F20(uint16_t address, bool longAddress, bool f13, bool f14, bool f15, bool f16, bool f17, bool f18, bool f19, bool f20)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, f13, f14, f15, f16, f17, f18, f19, f20]()
    {
      Packet packet;
      packet.repeat = m_config.locoF13F20Repeat;
      if(!longAddress)
      {
        packet.length = sizeof(DCC::LocomotiveShortF13F20);
        new(packet.data) DCC::LocomotiveShortF13F20(address, f13, f14, f15, f16, f17, f18, f19, f20);
      }
      else
      {
        packet.length = sizeof(DCC::LocomotiveLongF13F20);
        new(packet.data) DCC::LocomotiveLongF13F20(address, f13, f14, f15, f16, f17, f18, f19, f20);
      }

      if(m_config.locoF13F20Repeat == 0)
      {
        m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::F13F20, packet);
      }
      else
      {
        m_packetQueue.emplace(packet);
      }
    });
}

void Kernel::setLocoF21F28(uint16_t address, bool longAddress, bool f21, bool f22, bool f23, bool f24, bool f25, bool f26, bool f27, bool f28)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, longAddress, f21, f22, f23, f24, f25, f26, f27, f28]()
    {
      Packet packet;
      packet.repeat = m_config.locoF21F28Repeat;
      if(!longAddress)
      {
        packet.length = sizeof(DCC::LocomotiveShortF21F28);
        new(packet.data) DCC::LocomotiveShortF21F28(address, f21, f22, f23, f24, f25, f26, f27, f28);
      }
      else
      {
        packet.length = sizeof(DCC::LocomotiveLongF21F28);
        new(packet.data) DCC::LocomotiveLongF21F28(address, f21, f22, f23, f24, f25, f26, f27, f28);
      }

      if(m_config.locoF21F28Repeat == 0)
      {
        m_packetBuffer.update(address, longAddress, PacketBuffer::Instruction::F21F28, packet);
      }
      else
      {
        m_packetQueue.emplace(packet);
      }
    });
}

void Kernel::setAccessory(uint16_t address, bool secondOutput)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, secondOutput]()
    {
      assert(m_config.accessoryRepeat != 0);
      auto& packet = m_packetQueue.emplace(Packet{});
      packet.repeat = m_config.accessoryRepeat;
      packet.length = sizeof(DCC::SetSimpleAccessory);
      new(packet.data) DCC::SetSimpleAccessory(address, secondOutput, true);
    });
}

void Kernel::setAdvancedAccessoryValue(uint16_t address, uint8_t aspect)
{
  assert(isEventLoopThread());

  boost::asio::post(m_ioContext,
    [this, address, aspect]()
    {
      assert(m_config.accessoryRepeat != 0);
      auto& packet = m_packetQueue.emplace(Packet{});
      packet.repeat = m_config.accessoryRepeat;
      packet.length = sizeof(DCC::SetAdvancedAccessoryValue);
      new(packet.data) DCC::SetAdvancedAccessoryValue(address, aspect);
    });
}

void Kernel::setIOHandler(std::unique_ptr<IOHandler> handler)
{
  assert(isEventLoopThread());
  assert(handler);
  assert(!m_ioHandler);
  m_ioHandler = std::move(handler);
}

void Kernel::send(std::string message)
{
  assert(isKernelThread());

  if(m_config.debugLogRXTX && (message[0] != 'O' || m_config.debugLogDCC))
  {
    EventLoop::call(
      [this, message]()
      {
        Log::log(logId, LogMessage::D2001_TX_X, message);
      });
  }

  m_ioHandler->send(std::move(message));
}

void Kernel::restartPacketTimer()
{
  assert(isKernelThread());
  m_dccPacketTimer.expires_after(dccPacketInterval);
  m_dccPacketTimer.async_wait(
    [this](std::error_code ec)
    {
      if(ec)
      {
        return;
      }

      const bool addChecksum = !m_mode.calcError();

      if(!m_packetTimed.empty() && m_packetTimed.top().deadline < (std::chrono::steady_clock::now() + (dccPacketInterval / 2)))
      {
        const auto& packet = m_packetTimed.top();
        send(Messages::dccPacket({packet.data, packet.length}, addChecksum));
        if(--const_cast<TimedPacket&>(packet).repeat == 0)
        {
          m_packetTimed.pop();
        }
      }
      else if(!m_packetQueue.empty())
      {
        auto& packet = m_packetQueue.front();
        send(Messages::dccPacket({packet.data, packet.length}, addChecksum));
        if(DCC::SetSimpleAccessory::check({packet.data, packet.length}) && packet.repeat == m_config.accessoryRepeat) // queue off command
        {
          const auto& accessory = *reinterpret_cast<const DCC::SetSimpleAccessory*>(packet.data);
          if(accessory.enable())
          {
            TimedPacket packetOff;
            packetOff.repeat = m_config.accessoryRepeat;
            packetOff.length = sizeof(DCC::SetSimpleAccessory);
            new(packetOff.data) DCC::SetSimpleAccessory(accessory.address(), accessory.pair(), false);
            packetOff.deadline = std::chrono::steady_clock::now() + m_config.accessorySwitchTime;
            m_packetTimed.emplace(std::move(packetOff));
          }
        }
        if(--packet.repeat == 0)
        {
          m_packetQueue.pop();
        }
      }
      else if(!m_packetBuffer.empty())
      {
        auto& packet = m_packetBuffer.front();
        send(Messages::dccPacket({packet.data, packet.length}, addChecksum));
        if(packet.repeat > 0 && --packet.repeat == 0)
        {
          m_packetBuffer.pop();
        }
        else
        {
          m_packetBuffer.rotate();
        }
      }
      else
      {
        send(Messages::dccPacket(DCC::Idle(), addChecksum));
      }

      restartPacketTimer();
    });
}

void Kernel::restartStatusTimer()
{
  assert(isKernelThread());
  m_statusTimer.expires_after(statusInterval);
  m_statusTimer.async_wait(
    [this](std::error_code ec)
    {
      if(ec)
      {
        return;
      }

      send(Messages::getStatus());

      restartStatusTimer();
    });
}

}

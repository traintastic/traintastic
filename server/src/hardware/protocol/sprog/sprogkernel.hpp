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

#ifndef TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGKERNEL_HPP
#define TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGKERNEL_HPP

#include "../kernelbase.hpp"
#include <map>
#include <queue>
#include <boost/asio/steady_timer.hpp>
#include <traintastic/enum/tristate.hpp>
#include "sprogconfig.hpp"
#include "iohandler/sprogiohandler.hpp"
#include "../../../utils/bit.hpp"

namespace SProg {

class Kernel : public ::KernelBase
{
public:
  template<class IOHandlerType, class... Args>
  static std::unique_ptr<Kernel> create(std::string logId_, const Config& config, Args... args)
  {
    static_assert(std::is_base_of_v<IOHandler, IOHandlerType>);
    std::unique_ptr<Kernel> kernel{new Kernel(std::move(logId_), config, isSimulation<IOHandlerType>())};
    kernel->setIOHandler(std::make_unique<IOHandlerType>(*kernel, std::forward<Args>(args)...));
    return kernel;
  }

#ifndef NDEBUG
  bool isKernelThread() const
  {
    return std::this_thread::get_id() == m_thread.get_id();
  }
#endif

  void setConfig(const Config& config);

  void start();
  void stop();

  void started() final;

  void receive(std::string_view message);

  void powerOff();
  void powerOn();
  void setReset(bool value);

  void setLocoSpeedDirection(uint16_t address, bool longAddress, uint8_t speedStep, uint8_t speedSteps, bool forward, bool eStop, bool f0);
  void setLocoF0F4(uint16_t address, bool longAddress, bool f0, bool f1, bool f2, bool f3, bool f4);
  void setLocoF5F8(uint16_t address, bool longAddress, bool f5, bool f6, bool f7, bool f8);
  void setLocoF9F12(uint16_t address, bool longAddress, bool f9, bool f10, bool f11, bool f12);
  void setLocoF13F20(uint16_t address, bool longAddress, bool f13, bool f14, bool f15, bool f16, bool f17, bool f18, bool f19, bool f20);
  void setLocoF21F28(uint16_t address, bool longAddress, bool f21, bool f22, bool f23, bool f24, bool f25, bool f26, bool f27, bool f28);

  void setAccessory(uint16_t address, bool secondOutput);
  void setAdvancedAccessoryValue(uint16_t address, uint8_t aspect);

private:
  class Mode
  {
  public:
    Mode()
      : m_value{0}
    {
    }

    Mode(uint16_t value)
      : m_value{value}
    {
    }

    //! If set the SPROG calculates error byte for O command.
    //! If clear then error byte must be supplied on the command line.
    bool calcError() const
    {
      return getBit<3>(m_value);
    }

  private:
    uint16_t m_value;
  };

  struct Status
  {
    float voltage;
    float current;
  };

  std::unique_ptr<IOHandler> m_ioHandler;
  const bool m_simulation;
  boost::asio::steady_timer m_dccPacketTimer;
  boost::asio::steady_timer m_statusTimer;
  Config m_config;
  Mode m_mode;
  Status m_status;
  bool m_reset = true;
  TriState m_powerOn = TriState::Undefined;

  struct Packet
  {
    uint8_t data[6];
    uint8_t length;
    uint8_t repeat;
  };
  class PacketBuffer
  {
  public:
    enum class Instruction
    {
      SpeedDirection,
      F0F4,
      F5F8,
      F9F12,
      F13F20,
      F21F28,
    };

    bool empty() const
    {
      return m_queue.empty();
    }

    Packet& front()
    {
      assert(!empty());
      assert(m_packets.contains(m_queue.front()));
      return m_packets.at(m_queue.front());
    }

    void pop()
    {
      assert(!empty());
      assert(m_packets.contains(m_queue.front()));
      m_packets.erase(m_queue.front());
      m_queue.pop_front();
      assert(m_queue.size() == m_packets.size());
    }

    void rotate()
    {
      assert(!empty());
      m_queue.push_back(m_queue.front());
      m_queue.pop_front();
      assert(m_queue.size() == m_packets.size());
    }

    void update(uint16_t address, bool longAddress, Instruction instruction, Packet packet)
    {
      const auto k = key(address, longAddress, instruction);
      m_packets[k] = packet;
      if(auto it = std::find(m_queue.begin(), m_queue.end(), k); it != m_queue.end())
      {
        m_queue.erase(it);
      }
      m_queue.push_front(k);
      assert(m_queue.size() == m_packets.size());
    }

    void erase(Instruction instruction)
    {
      for(auto it = m_queue.begin(); it != m_queue.end();)
      {
        if(static_cast<Instruction>(*it >> 15) == instruction)
        {
          m_packets.erase(*it);
          it = m_queue.erase(it);
        }
        else
        {
          it++;
        }
      }
      assert(m_queue.size() == m_packets.size());
    }

  private:
    std::deque<uint32_t> m_queue;
    std::map<uint32_t, Packet> m_packets;

    static uint32_t key(uint16_t address, bool longAddress, Instruction instruction)
    {
      return
        address |
        (longAddress ? (1 << 14) : 0) |
        (static_cast<uint32_t>(instruction) << 15);
    }
  };
  using PacketQueue = std::queue<Packet>;
  struct TimedPacket : Packet
  {
    std::chrono::time_point<std::chrono::steady_clock> deadline;
  };
  struct TimedPacketCompare
  {
    bool operator()(const TimedPacket& lhs, const TimedPacket& rhs) const
    {
      return lhs.deadline > rhs.deadline;
    }
  };
  using PacketTimed = std::priority_queue<TimedPacket, std::vector<TimedPacket>, TimedPacketCompare>;

  PacketBuffer m_packetBuffer;
  PacketQueue m_packetQueue;
  PacketTimed m_packetTimed;

  Kernel(std::string logId_, const Config& config, bool simulation);

  Kernel(const Kernel&) = delete;
  Kernel& operator =(const Kernel&) = delete;

  void setIOHandler(std::unique_ptr<IOHandler> handler);

  void send(std::string message);

  void restartPacketTimer();
  void restartStatusTimer();
};

}

#endif

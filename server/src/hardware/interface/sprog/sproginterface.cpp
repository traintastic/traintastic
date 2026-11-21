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

#include "sproginterface.hpp"
#include "sprogsettings.hpp"
#include "../../decoder/decoderchangeflags.hpp"
#include "../../decoder/list/decoderlist.hpp"
#include "../../decoder/list/decoderlisttablemodel.hpp"
#include "../../output/list/outputlist.hpp"
#include "../../protocol/dcc/dcc.hpp"
#include "../../protocol/sprog/sprogkernel.hpp"
#include "../../protocol/sprog/sprogmessages.hpp"
#include "../../protocol/sprog/iohandler/sprogserialiohandler.hpp"
#include "../../protocol/sprog/iohandler/sprogsimulationiohandler.hpp"
#include "../../../core/attributes.hpp"
#include "../../../core/eventloop.hpp"
#include "../../../core/method.tpp"
#include "../../../core/objectproperty.tpp"
#include "../../../log/log.hpp"
#include "../../../log/logmessageexception.hpp"
#include "../../../utils/displayname.hpp"
#include "../../../utils/inrange.hpp"
#include "../../../utils/makearray.hpp"
#include "../../../utils/serialport.hpp"
#include "../../../world/world.hpp"

constexpr auto decoderListColumns = DecoderListColumn::Id | DecoderListColumn::Name | DecoderListColumn::Address;
constexpr auto outputListColumns = OutputListColumn::Channel | OutputListColumn::Address;

CREATE_IMPL(SProgInterface)

SProgInterface::SProgInterface(World& world, std::string_view _id)
  : Interface(world, _id)
  , DecoderController(*this, decoderListColumns)
  , OutputController(static_cast<IdObject&>(*this))
  , device{this, "device", "", PropertyFlags::ReadWrite | PropertyFlags::Store}
  , baudrate{this, "baudrate", 9600, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , sprog{this, "sprog", nullptr, PropertyFlags::ReadOnly | PropertyFlags::Store | PropertyFlags::SubObject}
{
  name = "SProg";
  sprog.setValueInternal(std::make_shared<SProgSettings>(*this, sprog.name()));

  Attributes::addEnabled(device, !online);
  m_interfaceItems.insertBefore(device, notes);

  Attributes::addDisplayName(baudrate, DisplayName::Serial::baudrate);
  Attributes::addEnabled(baudrate, !online);
  Attributes::addMinMax(baudrate, SerialPort::baudrateMin, SerialPort::baudrateMax);
  Attributes::addValues(baudrate, SerialPort::baudrateValues);
  m_interfaceItems.insertBefore(baudrate, notes);

  m_interfaceItems.insertBefore(sprog, notes);

  m_interfaceItems.insertBefore(decoders, notes);

  m_interfaceItems.insertBefore(outputs, notes);

  m_sprogPropertyChanged = sprog->propertyChanged.connect(
    [this](BaseProperty& /*property*/)
    {
      if(m_kernel)
      {
        m_kernel->setConfig(sprog->config());
      }
    });
}

SProgInterface::~SProgInterface() = default;

std::span<const DecoderProtocol> SProgInterface::decoderProtocols() const
{
  static constexpr std::array<DecoderProtocol, 2> protocols{DecoderProtocol::DCCShort, DecoderProtocol::DCCLong};
  return std::span<const DecoderProtocol>{protocols.data(), protocols.size()};
}

void SProgInterface::decoderChanged(const Decoder& decoder, DecoderChangeFlags changes, uint32_t functionNumber)
{
  (void)decoder;
  (void)changes;
  (void)functionNumber;

  if(!m_kernel)
  {
    return;
  }

  const auto address = decoder.address.value();
  const auto longAddress = (decoder.protocol == DecoderProtocol::DCCLong);

  if(has(changes, DecoderChangeFlags::EmergencyStop | DecoderChangeFlags::Direction | DecoderChangeFlags::Throttle | DecoderChangeFlags::SpeedSteps) ||
      (decoder.speedSteps == 14 && has(changes, DecoderChangeFlags::FunctionValue) && functionNumber == 0))
  {
    m_kernel->setLocoSpeedDirection(
      address,
      longAddress,
      Decoder::throttleToSpeedStep<uint8_t>(decoder.throttle, decoder.speedSteps == 128 ? 126 : decoder.speedSteps),
      decoder.speedSteps,
      decoder.direction == Direction::Forward,
      decoder.emergencyStop,
      decoder.getFunctionValue(0));
  }

  if(has(changes, DecoderChangeFlags::FunctionValue))
  {
    if(functionNumber <= 4)
    {
      m_kernel->setLocoF0F4(
        address,
        longAddress,
        decoder.getFunctionValue(0),
        decoder.getFunctionValue(1),
        decoder.getFunctionValue(2),
        decoder.getFunctionValue(3),
        decoder.getFunctionValue(4));
    }
    else if(functionNumber <= 8)
    {
      m_kernel->setLocoF5F8(
        address,
        longAddress,
        decoder.getFunctionValue(5),
        decoder.getFunctionValue(6),
        decoder.getFunctionValue(7),
        decoder.getFunctionValue(8));
    }
    else if(functionNumber <= 12)
    {
      m_kernel->setLocoF9F12(
        address,
        longAddress,
        decoder.getFunctionValue(9),
        decoder.getFunctionValue(10),
        decoder.getFunctionValue(11),
        decoder.getFunctionValue(12));
    }
    else if(functionNumber <= 20)
    {
      m_kernel->setLocoF13F20(
        address,
        longAddress,
        decoder.getFunctionValue(13),
        decoder.getFunctionValue(14),
        decoder.getFunctionValue(15),
        decoder.getFunctionValue(16),
        decoder.getFunctionValue(17),
        decoder.getFunctionValue(18),
        decoder.getFunctionValue(19),
        decoder.getFunctionValue(20));
    }
    else if(functionNumber <= 28)
    {
      m_kernel->setLocoF21F28(
        address,
        longAddress,
        decoder.getFunctionValue(21),
        decoder.getFunctionValue(22),
        decoder.getFunctionValue(23),
        decoder.getFunctionValue(24),
        decoder.getFunctionValue(25),
        decoder.getFunctionValue(26),
        decoder.getFunctionValue(27),
        decoder.getFunctionValue(28));
    }
  }
}

std::span<const OutputChannel> SProgInterface::outputChannels() const
{
  static const auto values = makeArray(OutputChannel::Accessory, OutputChannel::DCCext);
  return values;
}

std::pair<uint32_t, uint32_t> SProgInterface::outputAddressMinMax(OutputChannel channel) const
{
  return OutputController::outputAddressMinMax(channel == OutputChannel::Accessory ? OutputChannel::AccessoryDCC : channel);
}

bool SProgInterface::setOutputValue(OutputChannel channel, const OutputLocation& location, OutputValue value)
{
  if(m_kernel)
  {
    switch(channel)
    {
      case OutputChannel::Accessory:
        assert(std::holds_alternative<OutputPairValue>(value));
        if(const auto v = std::get<OutputPairValue>(value); v == OutputPairValue::First || v == OutputPairValue::Second)
        {
          assert(std::holds_alternative<OutputAddress>(location));
          m_kernel->setAccessory(static_cast<uint16_t>(std::get<OutputAddress>(location).address), v == OutputPairValue::Second);
          return true;
        }
        break;

      case OutputChannel::DCCext:
        assert(std::holds_alternative<int16_t>(value));
        if(const auto v = std::get<int16_t>(value); inRange<int16_t>(v, std::numeric_limits<uint8_t>::min(), std::numeric_limits<uint8_t>::max()))
        {
          assert(std::holds_alternative<OutputAddress>(location));
          m_kernel->setAdvancedAccessoryValue(static_cast<uint16_t>(std::get<OutputAddress>(location).address), static_cast<uint8_t>(v));
          return true;
        }
        break;

      default: [[unlikely]]
        assert(false);
        break;
    }
  }
  return false;
}

bool SProgInterface::setOnline(bool& value, bool simulation)
{
  if(!m_kernel && value)
  {
    try
    {
      if(simulation)
      {
        m_kernel = SProg::Kernel::create<SProg::SimulationIOHandler>(id.value(), sprog->config());
      }
      else
      {
        m_kernel = SProg::Kernel::create<SProg::SerialIOHandler>(id.value(), sprog->config(), device.value(), baudrate.value());
      }

      setState(InterfaceState::Initializing);

      m_kernel->setOnStarted(
        [this]()
        {
          setState(InterfaceState::Online);

          if(contains(m_world.state.value(), WorldState::PowerOn))
          {
            m_kernel->powerOn();
          }
          else
          {
            m_kernel->powerOff();
          }

          if(contains(m_world.state.value(), WorldState::Run))
          {
            m_kernel->setReset(false);
            restoreDecoderSpeed();
          }
          else
          {
            m_kernel->setReset(true);
          }
        });
      m_kernel->setOnError(
        [this]()
        {
          setState(InterfaceState::Error);
          online = false; // communication no longer possible
        });
      //m_kernel->setDecoderController(this);
      //m_kernel->setInputController(this);
      //m_kernel->setOutputController(this);
      m_kernel->start();

      Attributes::setEnabled({device, baudrate}, false);
    }
    catch(const LogMessageException& e)
    {
      setState(InterfaceState::Offline);
      Log::log(*this, e.message(), e.args());
      return false;
    }
  }
  else if(m_kernel && !value)
  {
    Attributes::setEnabled({device, baudrate}, true);

    m_kernel->stop();
    EventLoop::deleteLater(m_kernel.release());

    if(status->state != InterfaceState::Error)
    {
      setState(InterfaceState::Offline);
    }
  }
  return true;
}

void SProgInterface::addToWorld()
{
  Interface::addToWorld();
  DecoderController::addToWorld();
  OutputController::addToWorld(outputListColumns);
}

void SProgInterface::destroying()
{
  m_sprogPropertyChanged.disconnect();
  OutputController::destroying();
  DecoderController::destroying();
  Interface::destroying();
}

void SProgInterface::worldEvent(WorldState state, WorldEvent event)
{
  Interface::worldEvent(state, event);

  if(m_kernel)
  {
    switch(event)
    {
      case WorldEvent::PowerOff:
        m_kernel->powerOff();
        m_kernel->setReset(true);
        break;

      case WorldEvent::PowerOn:
        m_kernel->powerOn();
        break;

      case WorldEvent::Stop:
        m_kernel->setReset(true);
        break;

      case WorldEvent::Run:
        m_kernel->powerOn();
        m_kernel->setReset(false);
        restoreDecoderSpeed();
        break;

      default:
        break;
    }
  }
}

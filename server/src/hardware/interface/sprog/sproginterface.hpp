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

#ifndef TRAINTASTIC_SERVER_HARDWARE_INTERFACE_SPROG_SPROGINTERFACE_HPP
#define TRAINTASTIC_SERVER_HARDWARE_INTERFACE_SPROG_SPROGINTERFACE_HPP

#include "../interface.hpp"
#include "../../decoder/decodercontroller.hpp"
#include "../../output/outputcontroller.hpp"
#include "../../../core/serialdeviceproperty.hpp"
#include "../../../core/objectproperty.hpp"

class SProgSettings;

namespace SProg {
class Kernel;
}

class SProgInterface final
  : public Interface
  , public DecoderController
  , public OutputController
{
  CLASS_ID("interface.sprog")
  DEFAULT_ID("sprog")
  CREATE_DEF(SProgInterface)

public:
  SerialDeviceProperty device;
  Property<uint32_t> baudrate;
  ObjectProperty<SProgSettings> sprog;

  SProgInterface(World& world, std::string_view _id);
  ~SProgInterface() final;

  // DecoderController:
  std::span<const DecoderProtocol> decoderProtocols() const final;
  void decoderChanged(const Decoder& decoder, DecoderChangeFlags changes, uint32_t functionNumber) final;

  // OutputController:
  std::span<const OutputChannel> outputChannels() const final;
  std::pair<uint32_t, uint32_t> outputAddressMinMax(OutputChannel channel) const final;
  [[nodiscard]] bool setOutputValue(OutputChannel channel, const OutputLocation& location, OutputValue value) final;

protected:
  bool setOnline(bool& value, bool simulation) final;

private:
  std::unique_ptr<SProg::Kernel> m_kernel;
  boost::signals2::connection m_sprogPropertyChanged;

  void addToWorld() final;
  void destroying() final;
  void worldEvent(WorldState state, WorldEvent event) final;
};

#endif

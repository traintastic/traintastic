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

#ifndef TRAINTASTIC_SERVER_HARDWARE_INTERFACE_SPROG_SPROGSETTINGS_HPP
#define TRAINTASTIC_SERVER_HARDWARE_INTERFACE_SPROG_SPROGSETTINGS_HPP

#include "../../../core/subobject.hpp"
#include "../../../core/property.hpp"
#include "../../protocol/sprog/sprogconfig.hpp"

class SProgSettings : public SubObject
{
  CLASS_ID("sprog_settings")

public:
  Property<uint8_t> locoF0F4Repeat;
  Property<uint8_t> locoF5F8Repeat;
  Property<uint8_t> locoF9F12Repeat;
  Property<uint8_t> locoF13F20Repeat;
  Property<uint8_t> locoF21F28Repeat;
  Property<uint8_t> accessoryRepeat;
  Property<uint16_t> accessorySwitchTime;
  Property<bool> ztcCompatibilityMode;
  Property<bool> debugLogRXTX;
  Property<bool> debugLogDCC;

  SProgSettings(Object& _parent, std::string_view parentPropertyName);

  SProg::Config config() const;
};

#endif

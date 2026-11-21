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

#include "sprogsettings.hpp"
#include "../../../core/attributes.hpp"
#include "../../../utils/displayname.hpp"
#include "../../../utils/unit.hpp"

namespace {

constexpr uint8_t repeatForever = 0;
constexpr uint8_t repeatMinAccessory = 1;
constexpr uint8_t repeatMinLoco = 0;
constexpr uint8_t repeatMax = 10;
constexpr std::array<uint8_t, 1> repeatAliasKeys{{repeatForever}};
constexpr std::array<std::string_view, 1> repeatAliasValues{{"$dcc.repeat:forever$"}};

constexpr uint16_t accessorySwitchTimeMin = 20;
constexpr uint16_t accessorySwitchTimeMax = 1000;

}

SProgSettings::SProgSettings(Object& _parent, std::string_view parentPropertyName)
  : SubObject(_parent, parentPropertyName)
  , locoF0F4Repeat{this, "loco_f0_f4_repeat", repeatForever, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , locoF5F8Repeat{this, "loco_f5_f8_repeat", repeatForever, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , locoF9F12Repeat{this, "locoF9F12_repeat", 3, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , locoF13F20Repeat{this, "loco_f13_f20_repeat", 3, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , locoF21F28Repeat{this, "loco_f21_f28_repeat", 3, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , accessoryRepeat{this, "accessory_repeat", 2, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , accessorySwitchTime{this, "accessory_switch_time", 200, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , ztcCompatibilityMode{this, "ztc_compatibility_mode", false, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , debugLogRXTX{this, "debug_log", false, PropertyFlags::ReadWrite | PropertyFlags::Store}
  , debugLogDCC{this, "debug_log_dcc", false, PropertyFlags::ReadWrite | PropertyFlags::Store}
{
  Attributes::addMinMax(accessorySwitchTime, accessorySwitchTimeMin, accessorySwitchTimeMax);
  Attributes::addUnit(accessorySwitchTime, Unit::milliSeconds);
  m_interfaceItems.add(accessorySwitchTime);

  m_interfaceItems.add(ztcCompatibilityMode);

  Attributes::addAliases(locoF0F4Repeat, repeatAliasKeys, repeatAliasValues);
  Attributes::addMinMax(locoF0F4Repeat, repeatMinLoco, repeatMax);
  m_interfaceItems.add(locoF0F4Repeat);

  Attributes::addAliases(locoF5F8Repeat, repeatAliasKeys, repeatAliasValues);
  Attributes::addMinMax(locoF5F8Repeat, repeatMinLoco, repeatMax);
  m_interfaceItems.add(locoF5F8Repeat);

  Attributes::addAliases(locoF9F12Repeat, repeatAliasKeys, repeatAliasValues);
  Attributes::addMinMax(locoF9F12Repeat, repeatMinLoco, repeatMax);
  m_interfaceItems.add(locoF9F12Repeat);

  Attributes::addAliases(locoF13F20Repeat, repeatAliasKeys, repeatAliasValues);
  Attributes::addMinMax(locoF13F20Repeat, repeatMinLoco, repeatMax);
  m_interfaceItems.add(locoF13F20Repeat);

  Attributes::addAliases(locoF21F28Repeat, repeatAliasKeys, repeatAliasValues);
  Attributes::addMinMax(locoF21F28Repeat, repeatMinLoco, repeatMax);
  m_interfaceItems.add(locoF21F28Repeat);

  Attributes::addMinMax(accessoryRepeat, repeatMinAccessory, repeatMax);
  m_interfaceItems.add(accessoryRepeat);

  Attributes::addDisplayName(debugLogRXTX, DisplayName::Hardware::debugLogRXTX);
  m_interfaceItems.add(debugLogRXTX);

  m_interfaceItems.add(debugLogDCC);
}

SProg::Config SProgSettings::config() const
{
  return SProg::Config{
    .locoF0F4Repeat = locoF0F4Repeat,
    .locoF5F8Repeat = locoF5F8Repeat,
    .locoF9F12Repeat = locoF9F12Repeat,
    .locoF13F20Repeat = locoF13F20Repeat,
    .locoF21F28Repeat = locoF21F28Repeat,
    .accessoryRepeat = accessoryRepeat,
    .ztcCompatibilityMode = ztcCompatibilityMode,
    .accessorySwitchTime = std::chrono::milliseconds(accessorySwitchTime.value()),
    .debugLogRXTX = debugLogRXTX,
    .debugLogDCC = debugLogDCC,
  };
}

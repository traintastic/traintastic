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

#ifndef TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGCONFIG_HPP
#define TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGCONFIG_HPP

#include <cstdint>
#include <chrono>

namespace SProg {

struct Config
{
  uint8_t locoF0F4Repeat;
  uint8_t locoF5F8Repeat;
  uint8_t locoF9F12Repeat;
  uint8_t locoF13F20Repeat;
  uint8_t locoF21F28Repeat;
  uint8_t accessoryRepeat;
  bool ztcCompatibilityMode;
  std::chrono::milliseconds accessorySwitchTime;
  bool debugLogRXTX;
  bool debugLogDCC;
};

}

#endif

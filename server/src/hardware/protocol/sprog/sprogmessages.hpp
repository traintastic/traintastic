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

#ifndef TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGMESSAGES_HPP
#define TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_SPROGMESSAGES_HPP

#include <cstdint>
#include <span>
#include <string>
#include "../dcc/dcc.hpp"
#include "../../../compat/stdformat.hpp"

namespace SProg::Messages {

inline std::string help()
{
  return "?";
}

inline std::string getStatus()
{
  return "S";
}

inline std::string getMode()
{
  return "M";
}

inline std::string powerOff()
{
  return "-";
}

inline std::string powerOn()
{
  return "+";
}

inline std::string dccPacket(std::span<const uint8_t> bytes, bool addChecksum)
{
  std::string s("O");
  for (const uint8_t by : bytes)
  {
    s.append(std::format(" {:02X}", by));
  }
  if(addChecksum)
  {
    s.append(std::format(" {:02X}", DCC::calcChecksum(bytes)));
  }
  return s;
}

template<typename T>
requires(std::is_trivially_copyable_v<T>)
std::string dccPacket(const T& message, bool addChecksum)
{
  return dccPacket({reinterpret_cast<const uint8_t*>(&message), sizeof(message)}, addChecksum);
}

inline std::string ztcCompatibilityMode(bool enable)
{
  return std::format("Z {}", enable ? 1 : 0);
}

}

#endif

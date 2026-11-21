/**
 * This file is part of Traintastic,
 * see <https://github.com/traintastic/traintastic>.
 *
 * Copyright (C) 2024-2026 Reinder Feenstra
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

#ifndef TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_DCC_MESSAGES_HPP
#define TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_DCC_MESSAGES_HPP

#include <cstdint>
#include <cassert>
#ifndef NDEBUG
  #include "dcc.hpp"
#endif
#include "../../../utils/bit.hpp"

namespace DCC {

struct Reset
{
  const uint8_t data1 = 0x00;
  const uint8_t data2 = 0x00;

  static bool check(std::span<const uint8_t> message)
  {
    return
      message.size() == sizeof(Reset) &&
      message[0] == 0x00 &&
      message[1] == 0x00;
  }
};
static_assert(sizeof(Reset) == 2);

struct Idle
{
  const uint8_t data1 = 0xFF;
  const uint8_t data2 = 0x00;

  static bool check(std::span<const uint8_t> message)
  {
    return
      message.size() == sizeof(Idle) &&
      message[0] == 0xFF &&
      message[1] == 0x00;
  }
};
static_assert(sizeof(Idle) == 2);

struct BroadcastLocomotiveEStop
{
  const uint8_t data1 = 0x00;
  const uint8_t data2 = 0x41;

  static bool check(std::span<const uint8_t> message)
  {
    return
      message.size() == sizeof(BroadcastLocomotiveEStop) &&
      message[0] == 0x00 &&
      message[1] == 0x41;
  }
};
static_assert(sizeof(BroadcastLocomotiveEStop) == 2);

//! Locomotive short address, 7 bit
struct LocomotiveShortMessage
{
  uint8_t address1;

protected:
  explicit LocomotiveShortMessage(uint8_t address)
    : address1{static_cast<uint8_t>(address & 0x7F)}
  {
    assert(address >= addressMin && address <= addressShortMax);
  }
};

//! Locomotive long address, 14 bit
struct LocomotiveLongMessage
{
  uint8_t address1;
  uint8_t address2;

protected:
  explicit LocomotiveLongMessage(uint16_t address)
    : address1{static_cast<uint8_t>(0xC0 | ((address >> 8) & 0x3F))}
    , address2{static_cast<uint8_t>(address & 0xFF)}
  {
    assert(address >= addressMin && address <= addressLongMax);
  }
};

//! Speed and Direction Instruction, 14 steps
struct SpeedAndDirection14
{
  uint8_t data1;

protected:
  SpeedAndDirection14(uint8_t speed, bool forward, bool eStop, bool f0)
    : data1{static_cast<uint8_t>(
        0x40 |
        (forward ? 0x20 : 0x00) |
        (f0 ? 0x10 : 0x00) |
        (eStop ? 0x01 : ((speed + 1) & 0x0F)))}
  {
    assert(speed <= 14);
  }
};

//! Speed and Direction Instruction, 28 steps
struct SpeedAndDirection28
{
  uint8_t data1;

protected:
  SpeedAndDirection28(uint8_t speed, bool forward, bool eStop)
    : data1{static_cast<uint8_t>(
        0x40 |
        (forward ? 0x20 : 0x00) |
        encodeSpeed(speed, eStop))}
  {
    assert(speed <= 28);
  }

  //! \see RCN-212 2.2.1
  static constexpr uint8_t encodeSpeed(uint8_t speed, bool eStop)
  {
    if(eStop)
    {
      return 1;
    }
    if(speed == 0)
    {
      return 0;
    }
    speed += 3;
    return (speed >> 1) | ((speed << 4) & 0x10);
  }
};

//! Speed and Direction Instruction, 128 steps
struct SpeedAndDirection128
{
  uint8_t data1;
  uint8_t data2;

protected:
  SpeedAndDirection128(uint8_t speed, bool forward, bool eStop)
    : data1{0x3F}
    , data2{static_cast<uint8_t>(
        (forward ? 0x80 : 0x00) |
        (eStop ? 0x01 : ((speed + 1) & 0x7F)))}
  {
    assert(speed <= 126);
  }
};

//! Function Group 1 Instruction (F0-F4)
struct FunctionGroup1
{
  uint8_t data1;

protected:
  FunctionGroup1(bool f0, bool f1, bool f2, bool f3, bool f4)
    : data1{static_cast<uint8_t>(
        0x80 |
        (f0 ? 0x10 : 0x00) |
        (f1 ? 0x01 : 0x00) |
        (f2 ? 0x02 : 0x00) |
        (f3 ? 0x04 : 0x00) |
        (f4 ? 0x08 : 0x00))}
  {
  }
};

//! Function Group 2 Instruction (F5-F8)
struct FunctionGroup2
{
  uint8_t data1;

protected:
  FunctionGroup2(bool f5, bool f6, bool f7, bool f8)
    : data1{static_cast<uint8_t>(
        0xB0 |
        (f5 ? 0x01 : 0x00) |
        (f6 ? 0x02 : 0x00) |
        (f7 ? 0x04 : 0x00) |
        (f8 ? 0x08 : 0x00))}
  {
  }
};

//! Function Group 3 Instruction (F9-F12)
struct FunctionGroup3
{
  uint8_t data1;

protected:
  FunctionGroup3(bool f9, bool f10, bool f11, bool f12)
    : data1{static_cast<uint8_t>(
        0xA0 |
        (f9 ? 0x01 : 0x00) |
        (f10 ? 0x02 : 0x00) |
        (f11 ? 0x04 : 0x00) |
        (f12 ? 0x08 : 0x00))}
  {
  }
};

//! Function Group 4 Instruction (F13-F20)
struct FunctionGroup4
{
  uint8_t data1;
  uint8_t data2;

protected:
  FunctionGroup4(bool f13, bool f14, bool f15, bool f16, bool f17, bool f18, bool f19, bool f20)
    : data1{0xDE}
    , data2{static_cast<uint8_t>(
        (f13 ? 0x01 : 0x00) |
        (f14 ? 0x02 : 0x00) |
        (f15 ? 0x04 : 0x00) |
        (f16 ? 0x08 : 0x00) |
        (f17 ? 0x10 : 0x00) |
        (f18 ? 0x20 : 0x00) |
        (f19 ? 0x40 : 0x00) |
        (f20 ? 0x80 : 0x00))}
  {
  }
};

//! Function Group 5 Instruction (F21-F28)
struct FunctionGroup5
{
  uint8_t data1;
  uint8_t data2;

protected:
  FunctionGroup5(bool f21, bool f22, bool f23, bool f24, bool f25, bool f26, bool f27, bool f28)
    : data1{0xDF}
    , data2{static_cast<uint8_t>(
        (f21 ? 0x01 : 0x00) |
        (f22 ? 0x02 : 0x00) |
        (f23 ? 0x04 : 0x00) |
        (f24 ? 0x08 : 0x00) |
        (f25 ? 0x10 : 0x00) |
        (f26 ? 0x20 : 0x00) |
        (f27 ? 0x40 : 0x00) |
        (f28 ? 0x80 : 0x00))}
  {
  }
};

//! Short address, Speed and Direction Instruction, 14 steps
struct LocomotiveShortSpeed14
  : LocomotiveShortMessage
  , SpeedAndDirection14
{
  LocomotiveShortSpeed14(uint8_t address, uint8_t speed, bool forward, bool eStop, bool f0)
    : LocomotiveShortMessage{address}
    , SpeedAndDirection14{speed, forward, eStop, f0}
  {
  }
};
static_assert(sizeof(LocomotiveShortSpeed14) == 2);

//! Long address, Speed and Direction Instruction, 14 steps
struct LocomotiveLongSpeed14
  : LocomotiveLongMessage
  , SpeedAndDirection14
{
  LocomotiveLongSpeed14(uint16_t address, uint8_t speed, bool forward, bool eStop, bool f0)
    : LocomotiveLongMessage{address}
    , SpeedAndDirection14{speed, forward, eStop, f0}
  {
  }
};
static_assert(sizeof(LocomotiveLongSpeed14) == 3);

//! Short address, Speed and Direction Instruction, 28 steps
struct LocomotiveShortSpeed28
  : LocomotiveShortMessage
  , SpeedAndDirection28
{
  LocomotiveShortSpeed28(uint8_t address, uint8_t speed, bool forward, bool eStop)
    : LocomotiveShortMessage{address}
    , SpeedAndDirection28{speed, forward, eStop}
  {
  }
};
static_assert(sizeof(LocomotiveShortSpeed28) == 2);

//! Long address, Speed and Direction Instruction, 28 steps
struct LocomotiveLongSpeed28
  : LocomotiveLongMessage
  , SpeedAndDirection28
{
  LocomotiveLongSpeed28(uint16_t address, uint8_t speed, bool forward, bool eStop)
    : LocomotiveLongMessage{address}
    , SpeedAndDirection28{speed, forward, eStop}
  {
  }
};
static_assert(sizeof(LocomotiveLongSpeed28) == 3);

//! Short address, Speed and Direction Instruction, 128 steps
struct LocomotiveShortSpeed128
  : LocomotiveShortMessage
  , SpeedAndDirection128
{
  LocomotiveShortSpeed128(uint8_t address, uint8_t speed, bool forward, bool eStop)
    : LocomotiveShortMessage{address}
    , SpeedAndDirection128{speed, forward, eStop}
  {
  }
};
static_assert(sizeof(LocomotiveShortSpeed128) == 3);

//! Long address, Speed and Direction Instruction, 128 steps
struct LocomotiveLongSpeed128
  : LocomotiveLongMessage
  , SpeedAndDirection128
{
  LocomotiveLongSpeed128(uint16_t address, uint8_t speed, bool forward, bool eStop)
    : LocomotiveLongMessage{address}
    , SpeedAndDirection128{speed, forward, eStop}
  {
  }
};
static_assert(sizeof(LocomotiveLongSpeed128) == 4);

//! Short address, Function Group 1 (F0-F4)
struct LocomotiveShortF0F4
  : LocomotiveShortMessage
  , FunctionGroup1
{
  LocomotiveShortF0F4(uint8_t address, bool f0, bool f1, bool f2, bool f3, bool f4)
    : LocomotiveShortMessage{address}
    , FunctionGroup1{f0, f1, f2, f3, f4}
  {
  }
};
static_assert(sizeof(LocomotiveShortF0F4) == 2);

//! Long address, Function Group 1 (F0-F4)
struct LocomotiveLongF0F4
  : LocomotiveLongMessage
  , FunctionGroup1
{
  LocomotiveLongF0F4(uint16_t address, bool f0, bool f1, bool f2, bool f3, bool f4)
    : LocomotiveLongMessage{address}
    , FunctionGroup1{f0, f1, f2, f3, f4}
  {
  }
};
static_assert(sizeof(LocomotiveLongF0F4) == 3);

//! Short address, Function Group 2 (F5-F8)
struct LocomotiveShortF5F8
  : LocomotiveShortMessage
  , FunctionGroup2
{
  LocomotiveShortF5F8(uint8_t address, bool f5, bool f6, bool f7, bool f8)
    : LocomotiveShortMessage{address}
    , FunctionGroup2{f5, f6, f7, f8}
  {
  }
};
static_assert(sizeof(LocomotiveShortF5F8) == 2);

//! Long address, Function Group 2 (F5-F8)
struct LocomotiveLongF5F8
  : LocomotiveLongMessage
  , FunctionGroup2
{
  LocomotiveLongF5F8(uint16_t address, bool f5, bool f6, bool f7, bool f8)
    : LocomotiveLongMessage{address}
    , FunctionGroup2{f5, f6, f7, f8}
  {
  }
};
static_assert(sizeof(LocomotiveLongF5F8) == 3);

//! Short address, Function Group 3 (F9-F12)
struct LocomotiveShortF9F12
  : LocomotiveShortMessage
  , FunctionGroup3
{
  LocomotiveShortF9F12(uint8_t address, bool f9, bool f10, bool f11, bool f12)
    : LocomotiveShortMessage{address}
    , FunctionGroup3{f9, f10, f11, f12}
  {
  }
};
static_assert(sizeof(LocomotiveShortF9F12) == 2);

//! Long address, Function Group 3 (F9-F12)
struct LocomotiveLongF9F12
  : LocomotiveLongMessage
  , FunctionGroup3
{
  LocomotiveLongF9F12(uint16_t address, bool f9, bool f10, bool f11, bool f12)
    : LocomotiveLongMessage{address}
    , FunctionGroup3{f9, f10, f11, f12}
  {
  }
};
static_assert(sizeof(LocomotiveLongF9F12) == 3);

//! Short address, Function Group 4 (F13-F20)
struct LocomotiveShortF13F20
  : LocomotiveShortMessage
  , FunctionGroup4
{
  LocomotiveShortF13F20(uint8_t address, bool f13, bool f14, bool f15, bool f16, bool f17, bool f18, bool f19, bool f20)
    : LocomotiveShortMessage{address}
    , FunctionGroup4{f13, f14, f15, f16, f17, f18, f19, f20}
  {
  }
};
static_assert(sizeof(LocomotiveShortF13F20) == 3);

//! Long address, Function Group 4 (F13-F20)
struct LocomotiveLongF13F20
  : LocomotiveLongMessage
  , FunctionGroup4
{
  LocomotiveLongF13F20(uint16_t address, bool f13, bool f14, bool f15, bool f16, bool f17, bool f18, bool f19, bool f20)
    : LocomotiveLongMessage{address}
    , FunctionGroup4{f13, f14, f15, f16, f17, f18, f19, f20}
  {
  }
};
static_assert(sizeof(LocomotiveLongF13F20) == 4);

//! Short address, Function Group 5 (F21-F28)
struct LocomotiveShortF21F28
  : LocomotiveShortMessage
  , FunctionGroup5
{
  LocomotiveShortF21F28(uint8_t address, bool f21, bool f22, bool f23, bool f24, bool f25, bool f26, bool f27, bool f28)
    : LocomotiveShortMessage{address}
    , FunctionGroup5{f21, f22, f23, f24, f25, f26, f27, f28}
  {
  }
};
static_assert(sizeof(LocomotiveShortF21F28) == 3);

//! Long address, Function Group 5 (F21-F28)
struct LocomotiveLongF21F28
  : LocomotiveLongMessage
  , FunctionGroup5
{
  LocomotiveLongF21F28(uint16_t address, bool f21, bool f22, bool f23, bool f24, bool f25, bool f26, bool f27, bool f28)
    : LocomotiveLongMessage{address}
    , FunctionGroup5{f21, f22, f23, f24, f25, f26, f27, f28}
  {
  }
};
static_assert(sizeof(LocomotiveLongF21F28) == 4);

//! \see RCN-213 2.1
struct SetSimpleAccessory
{
  static constexpr uint8_t enableBit = 0;
  static constexpr uint8_t pairBit = 3;

  uint8_t data1;
  uint8_t data2;

  SetSimpleAccessory(uint16_t address_, bool pair_, bool enable_)
  {
    // Format is: [10AAAAAA] [1AAADAAR]
    // where:
    // A = addressbit
    // D = enable/disable
    // R = 0=first/red 1=second/green
    //
    // See RCN-213: http://normen.railcommunity.de/RCN-213.pdf

    assert(address_ >= Accessory::addressMin && address_ <= Accessory::addressMax);

    address_ += 3; // User address 1 is address 4 in the command

    data1 = 0x80 | ((address_ >> 2) & 0x3F);
    data2 = ((~address_ >> 4) & 0x70) | ((address_ << 1) & 0x06) | 0x80; // Note: Address bits 8-10 are inverted!

    setBit<enableBit>(data2, enable_);
    setBit<pairBit>(data2, pair_);
  }

  uint16_t address() const
  {
    return
      (
        ((data1 & 0x3F) << 2) |
        ((data2 & 0x06) >> 1) |
        ((~data2 & 0x70) << 4)
      ) - 3;
  }

  bool pair() const
  {
    return getBit<pairBit>(data2);
  }

  bool enable() const
  {
    return getBit<enableBit>(data2);
  }

  static bool check(std::span<const uint8_t> message)
  {
    return
      message.size() == sizeof(SetSimpleAccessory) &&
      (message[0] & 0xC0) == 0x80 &&
      (message[1] & 0x80) == 0x80;
  }
};
static_assert(sizeof(SetSimpleAccessory) == 2);

//! \see RCN-213 2.2
struct SetAdvancedAccessoryValue
{
  uint8_t address1;
  uint8_t address2;
  uint8_t value;

  SetAdvancedAccessoryValue(uint16_t address, uint8_t value_)
    : value{value_}
  {
    // Format is: [10AAAAAA] [0AAA0AA1] [DDDDDDDD] (3 bytes)
    // where:
    // A = address bit
    // D = data/aspect
    //
    // See RCN-213: http://normen.railcommunity.de/RCN-213.pdf

    assert(address >= Accessory::addressMin && address <= Accessory::addressMax);

    address += 3; // User address 1 is address 4 in the command

    address1 = 0x80 | ((address >> 2) & 0x3F);
    address2 = ((~address >> 4) & 0x70) | ((address << 1) & 0x06) | 0x01; // Note: Address bits 8-10 are inverted!
  }

  static bool check(std::span<const uint8_t> message)
  {
    return
      message.size() == sizeof(SetAdvancedAccessoryValue) &&
      (message[0] & 0xC0) == 0x80 &&
      (message[1] & 0x81) == 0x01;
  }
};
static_assert(sizeof(SetAdvancedAccessoryValue) == 3);

}

#endif

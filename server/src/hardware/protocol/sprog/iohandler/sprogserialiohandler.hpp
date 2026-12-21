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

#ifndef TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_IOHANDLER_SPROGSERIALIOHANDLER_HPP
#define TRAINTASTIC_SERVER_HARDWARE_PROTOCOL_SPROG_IOHANDLER_SPROGSERIALIOHANDLER_HPP

#include "sprogiohandler.hpp"
#include <queue>
#include <boost/asio/serial_port.hpp>

namespace SProg {

class SerialIOHandler final : public IOHandler
{
public:
  SerialIOHandler(Kernel& kernel, const std::string& device, uint32_t baudrate);
  ~SerialIOHandler() final;

  void start() final;
  void stop() final;
  bool send(std::string message) final;

private:
  boost::asio::serial_port m_serialPort;
  std::array<char, 1024> m_readBuffer;
  size_t m_readBufferOffset = 0;
  std::queue<std::string> m_writeQueue;
  bool m_waitingForPrompt = false;

  void read();
  void write();
};

}

#endif


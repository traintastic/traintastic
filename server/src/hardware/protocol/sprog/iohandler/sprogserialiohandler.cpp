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

#include "sprogserialiohandler.hpp"
#include <boost/asio/write.hpp>
#include "../sprogkernel.hpp"
#include "../../../../core/eventloop.hpp"
#include "../../../../log/log.hpp"
#include "../../../../utils/serialport.hpp"

namespace SProg {

SerialIOHandler::SerialIOHandler(Kernel& kernel, const std::string& device, uint32_t baudrate)
  : IOHandler(kernel)
  , m_serialPort{m_kernel.ioContext()}
{
  SerialPort::open(m_serialPort, device, baudrate, 8, SerialParity::None, SerialStopBits::One, SerialFlowControl::None);
}

SerialIOHandler::~SerialIOHandler()
{
  if(m_serialPort.is_open())
  {
    boost::system::error_code ec;
    m_serialPort.close(ec);
    // ignore the error
  }
}

void SerialIOHandler::start()
{
  read();
  m_kernel.started();
}

void SerialIOHandler::stop()
{
  m_serialPort.close();
}

bool SerialIOHandler::send(std::string message)
{
  if(m_writeQueue.size() > 100)
  {
    return false;
  }

  const bool wasEmpty = m_writeQueue.empty();

  message.append("\r");
  m_writeQueue.emplace(std::move(message));

  if(wasEmpty)
  {
    write();
  }

  return true;
}

void SerialIOHandler::read()
{
  m_serialPort.async_read_some(boost::asio::buffer(m_readBuffer.data() + m_readBufferOffset, m_readBuffer.size() - m_readBufferOffset),
    [this](const boost::system::error_code& ec, std::size_t bytesTransferred)
    {
      if(!ec)
      {
        const char* pos = reinterpret_cast<const char*>(m_readBuffer.data());
        bytesTransferred += m_readBufferOffset;

        size_t i = 0;
        while(i < bytesTransferred)
        {
          if(*(pos + i) == '\r')
          {
            m_kernel.receive(std::string_view{pos, i + 1});
            pos += i + 1;
            bytesTransferred -= i + 1;
            i = 0;
          }
          else
          {
            i++;
          }
        }

        if(bytesTransferred != 0)
        {
          memmove(m_readBuffer.data(), pos, bytesTransferred);
        }
        m_readBufferOffset = bytesTransferred;

        read();
      }
      else if(ec != boost::asio::error::operation_aborted)
      {
        EventLoop::call(
          [this, ec]()
          {
            Log::log(m_kernel.logId, LogMessage::E2002_SERIAL_READ_FAILED_X, ec);
            m_kernel.error();
          });
      }
    });
}

void SerialIOHandler::write()
{
  assert(!m_writeQueue.empty());
  boost::asio::async_write(m_serialPort, boost::asio::buffer(m_writeQueue.front().data(), m_writeQueue.front().size()),
    [this](const boost::system::error_code& ec, std::size_t /*bytesTransferred*/)
    {
      if(!ec)
      {
        m_writeQueue.pop();
        if(!m_writeQueue.empty())
        {
          write();
        }
      }
      else if(ec != boost::asio::error::operation_aborted)
      {
        EventLoop::call(
          [this, ec]()
          {
            Log::log(m_kernel.logId, LogMessage::E2001_SERIAL_WRITE_FAILED_X, ec);
            m_kernel.error();
          });
      }
    });
}

}

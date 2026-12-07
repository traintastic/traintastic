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

#include "sprogsimulationiohandler.hpp"
#include <boost/asio/post.hpp>
#include "../sprogkernel.hpp"

namespace SProg {

SimulationIOHandler::SimulationIOHandler(Kernel& kernel)
  : IOHandler(kernel)
{
}

void SimulationIOHandler::start()
{
  m_kernel.started();
}

bool SimulationIOHandler::send(std::string message)
{
  if(message == "?")
  {
    reply("SPROG II Ver 3.1");
  }
  return true;
}

void SimulationIOHandler::reply(std::string message)
{
  // post the reply, so it has some delay
  //! \todo better delay simulation? at least message transfer time?
  boost::asio::post(m_kernel.ioContext(),
    [this, data=std::move(message)]()
    {
      m_kernel.receive(data);
    });
}

}

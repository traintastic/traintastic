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

#ifndef TRAINTASTIC_SERVER_TRAIN_WAITCONDITION_TRAINWAITCONDITIONDURATION_HPP
#define TRAINTASTIC_SERVER_TRAIN_WAITCONDITION_TRAINWAITCONDITIONDURATION_HPP

#include "trainwaitcondition.hpp"
#include <boost/asio/steady_timer.hpp>
#include <boost/signals2/connection.hpp>

class TrainWaitConditionDuration : public TrainWaitCondition
{
private:
  struct Private {};

public:
  static void assign(Train& train, std::chrono::milliseconds duration);
  static void assign(Train& train, std::chrono::milliseconds durationMin, std::chrono::milliseconds durationMax);

  TrainWaitConditionDuration(Train& train, std::chrono::milliseconds duration, Private);

protected:
  void init() override;

private:
  boost::asio::steady_timer m_timer;
  const std::chrono::milliseconds m_duration;
  std::chrono::time_point<std::chrono::steady_clock> m_deadline;
  boost::signals2::scoped_connection m_trainPropertyChanged;

  std::chrono::milliseconds remaining() const;

  void start();
  void restartTimer();
};

#endif

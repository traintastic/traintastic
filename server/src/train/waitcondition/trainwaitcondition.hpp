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

#ifndef TRAINTASTIC_SERVER_TRAIN_WAITCONDITION_TRAINWAITCONDITION_HPP
#define TRAINTASTIC_SERVER_TRAIN_WAITCONDITION_TRAINWAITCONDITION_HPP

#include <memory>
#include <chrono>

class Train;

class TrainWaitCondition : public std::enable_shared_from_this<TrainWaitCondition>
{
public:
  virtual ~TrainWaitCondition();

protected:
  static void assign(std::shared_ptr<TrainWaitCondition> condition);

  Train& m_train;

  TrainWaitCondition(Train& train);

  virtual void init() = 0;

  void completed();
  void cancel();

  void setRemainingWaitTime(std::chrono::milliseconds value);
  void setRemainingWaitTimeUnknown();

private:
  enum class State
  {
    Active,
    Canceled,
    Completed,
  };
  State m_state = State::Active;

  void clear();
};

#endif

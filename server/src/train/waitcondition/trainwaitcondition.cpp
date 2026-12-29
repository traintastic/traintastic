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

#include "trainwaitcondition.hpp"
#include "../train.hpp"
#include "../../traffic/dispatcher.hpp"
#include "../../traffic/traintracking.hpp"

void TrainWaitCondition::assign(std::shared_ptr<TrainWaitCondition> condition)
{
  auto& train = condition->m_train;
  if(train.m_waitCondition && train.m_waitCondition->m_state == State::Active)
  {
    train.m_waitCondition->cancel();
  }
  train.m_waitCondition = std::move(condition);
  train.isWaiting.setValueInternal(true);
  train.m_waitCondition->init();
  Dispatcher::trainWaitConditionAssigned(train);
}

TrainWaitCondition::TrainWaitCondition(Train& train)
  : m_train{train}
{
}

TrainWaitCondition::~TrainWaitCondition()
{
  if(m_state == State::Active)
  {
    cancel();
  }
}

void TrainWaitCondition::cancel()
{
  assert(m_state == State::Active);
  m_state = State::Canceled;
  clear();
  Dispatcher::trainWaitConditionCancelled(m_train);
  TrainTracking::trainWaitConditionCancelled(m_train);
}

void TrainWaitCondition::completed()
{
  assert(m_state == State::Active);
  m_state = State::Completed;
  m_train.remainingWaitTime.setValueInternal(0.0);
  clear();
  Dispatcher::trainWaitConditionCompleted(m_train);
  TrainTracking::trainWaitConditionCompleted(m_train);
}

void TrainWaitCondition::setRemainingWaitTime(std::chrono::milliseconds value)
{
  using namespace std::chrono_literals;
  assert(value > 0ms);
  m_train.remainingWaitTime.setValueInternal(std::max(value, 1ms).count() / 1000.0);
}

void TrainWaitCondition::setRemainingWaitTimeUnknown()
{
  m_train.remainingWaitTime.setValueInternal(std::numeric_limits<double>::infinity());
}

void TrainWaitCondition::clear()
{
  m_train.isWaiting.setValueInternal(false);
  setRemainingWaitTimeUnknown();
  if(m_train.m_waitCondition.get() == this)
  {
    m_train.m_waitCondition.reset();
  }
}

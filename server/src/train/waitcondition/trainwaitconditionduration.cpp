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

#include "trainwaitconditionduration.hpp"
#include <random>
#include "../train.hpp"
#include "../../core/eventloop.hpp"

namespace {

std::chrono::milliseconds randomDuration(std::chrono::milliseconds durationMin, std::chrono::milliseconds durationMax)
{
  static std::mt19937 rng(std::random_device{}());
  std::uniform_int_distribution dist(durationMin.count(), durationMax.count());
  return std::chrono::milliseconds(dist(rng));
}

}

using namespace std::chrono_literals;

void TrainWaitConditionDuration::assign(Train& train, std::chrono::milliseconds duration)
{
  if(duration > 0ms)
  {
    TrainWaitCondition::assign(std::make_shared<TrainWaitConditionDuration>(train, duration, Private{}));
  }
}

void TrainWaitConditionDuration::assign(Train& train, std::chrono::milliseconds durationMin, std::chrono::milliseconds durationMax)
{
  assign(train, randomDuration(durationMin, durationMax));
}

TrainWaitConditionDuration::TrainWaitConditionDuration(Train& train, std::chrono::milliseconds duration, Private)
  : TrainWaitCondition(train)
  , m_timer{EventLoop::ioContext()}
  , m_duration{std::max(100ms, duration)}
{
}

void TrainWaitConditionDuration::init()
{
  setRemainingWaitTime(m_duration);

  if(m_train.isStopped)
  {
    start();
  }
  else // wait for train to stop
  {
    m_trainPropertyChanged = m_train.propertyChanged.connect(
      [this](BaseProperty& property)
      {
        if(&property == &m_train.isStopped && m_train.isStopped)
        {
          m_trainPropertyChanged.disconnect();
          start();
        }
      });
  }
}

std::chrono::milliseconds TrainWaitConditionDuration::remaining() const
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(m_deadline - std::chrono::steady_clock::now());
}

void TrainWaitConditionDuration::start()
{
  m_deadline = std::chrono::steady_clock::now() + m_duration;
  restartTimer();
}

void TrainWaitConditionDuration::restartTimer()
{
  const auto expire = remaining() % 1000;
  m_timer.expires_after(expire == 0ms ? 1000ms : expire); // sync to second interval
  m_timer.async_wait(
    [weak=weak_from_this()](std::error_code ec)
    {
      if(ec)
      {
        return;
      }
      if(auto self = std::static_pointer_cast<TrainWaitConditionDuration>(weak.lock()))
      {
        const auto remaining = self->remaining();
        if(remaining > 0ms)
        {
          self->setRemainingWaitTime(remaining);
          self->restartTimer();
        }
        else
        {
          self->completed();
        }
      }
    });
}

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

#include "applyrouteentrywaitcondition.hpp"
#include "trainroute.hpp"
#include "trainrouteentry.hpp"
#include "../core/objectproperty.tpp"
#include "../train/train.hpp"
#include "../train/waitcondition/trainwaitconditionduration.hpp"

void applyRouteEntryWaitCondition(Train& train)
{
  const auto& route = train.route.value();
  if(!route)
  {
    return;
  }
  if(train.routePosition >= route->entriesResolved.size())
  {
    return;
  }
  const auto& entry = route->entriesResolved[train.routePosition.value()];
  if(entry->waitTimeMax > 0)
  {
    using namespace std::chrono_literals;
    TrainWaitConditionDuration::assign(train, entry->waitTimeMin.value() * 1000ms, entry->waitTimeMax.value() * 1000ms);
  }
}

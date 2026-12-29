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

#include "traintracking.hpp"
#include "dispatcher.hpp"
#include "../train/train.hpp"
#include "../train/trainblockstatus.hpp"
#include "../board/tile/rail/blockrailtile.hpp"
#include "../board/map/blockpath.hpp"
#include "../core/objectproperty.tpp"
#include "../hardware/trackdriver/blocktrackdriver.hpp"
#include "../hardware/trackdriver/trackdriver.hpp"
#include "../hardware/trackdriver/trackdrivercontroller.hpp"
#include "../log/log.hpp"
#include "../route/applyrouteentrywaitcondition.hpp"
#include "../route/trainroute.hpp"
#include "../route/trainrouteentry.hpp"
#include "../zone/blockzonelist.hpp"
#include "../world/world.hpp"

namespace {

bool allFree(const VectorProperty<SensorState>& sensorStates)
{
  return std::all_of(sensorStates.begin(), sensorStates.end(),
    [](auto value)
    {
      return value == SensorState::Free;
    });
}

constexpr bool isDirectionTowardsSide(BlockTrainDirection direction, BlockSide side)
{
  return
    (direction == BlockTrainDirection::TowardsA && side == BlockSide::A) ||
    (direction == BlockTrainDirection::TowardsB && side == BlockSide::B);
}

const std::shared_ptr<TrackDriver> getTrackDriver(BlockRailTile& block)
{
  if(block.trackDriver)
  {
    return block.trackDriver->trackDriver();
  }
  static const std::shared_ptr<TrackDriver> null;
  return null;
}

void trackDriverTrainAdded(Train& train, BlockRailTile& block, BlockTrainDirection direction)
{
  if(const auto& btd = block.trackDriver.value())
  {
    if(const auto& td = btd->trackDriver())
    {
      td->trainAdded(block, btd->invertPolarity, train, direction);
    }
  }
}

void trackDriverTrainFlipped(Train& train, BlockRailTile& block, BlockTrainDirection direction)
{
  if(const auto& td = getTrackDriver(block))
  {
    td->trainFlipped(block, train, direction);
  }
}

void trackDriverTrainRemoved(Train& train, BlockRailTile& block)
{
  if(const auto& td = getTrackDriver(block))
  {
    td->trainRemoved(block, train);
  }
}

}

void TrainTracking::assignTrainToBlock(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  const auto direction = (train->direction == Direction::Reverse) ? BlockTrainDirection::TowardsA : BlockTrainDirection::TowardsB;

  auto status = TrainBlockStatus::create(*block, *train, direction);
  status->entered.setValueInternal(true);
  train->blocks.appendInternal(status);
  block->trains.appendInternal(status);

  block->updateTrainMethodEnabled();
  block->updateState();

  trackDriverTrainAdded(*train, *block, direction);

  checkZoneAssigned(train, block);
  fireTrainAssignedToBlockEvents(train, block);
}

void TrainTracking::flipped(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction)
{
  assert(train);
  assert(block);

  trackDriverTrainFlipped(*train, *block, direction);
}

void TrainTracking::reserve(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction)
{
  assert(train);
  assert(block);

  trackDriverTrainAdded(*train, *block, direction);

  checkZoneLeaving(train, block);

  block->trains.appendInternal(TrainBlockStatus::create(*block, *train, direction));
  block->updateTrainMethodEnabled();

  checkZoneEntering(train, block);

  fireTrainReservedBlockEvents(train, block, direction);
}

//! \todo rename enterSurprise()
void TrainTracking::enter(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction)
{
  assert(train);
  assert(block);

  trackDriverTrainAdded(*train, *block, direction);

  checkZoneLeaving(train, block);

  auto status = TrainBlockStatus::create(*block, *train, direction);
  status->entered.setValueInternal(true);
  block->trains.appendInternal(status);

  block->updateTrainMethodEnabled();

  enter(status);
}

//! \todo rename enterReserved()
void TrainTracking::enter(const std::shared_ptr<TrainBlockStatus>& blockStatus)
{
  assert(blockStatus);
  const auto& train = blockStatus->train.value();
  const auto& block = blockStatus->block.value();
  const auto direction = blockStatus->direction.value();

  blockStatus->entered.setValueInternal(true);

  // Block already reserved, no need to notify track driver.

  blockStatus->train->blocks.insertInternal(0, blockStatus); // head of train

  if(const auto& route = train->route.value();
      route &&
      train->routePosition < route->entriesResolved.size() - 1 &&
      route->entriesResolved[train->routePosition + 1]->block.value() == block)
  {
    train->routePosition.setValueInternal(train->routePosition + 1);
    applyRouteEntryWaitCondition(*train);
  }
  Dispatcher::trainEnteredBlock(*train, *block);

  checkZoneEntering(train, block);
  checkZoneEntered(train, block);

  fireTrainEnteredBlockEvents(train, block, direction);

  // Release any reserved tail blocks:
  // - When there is an undetected section (e.g. turnouts) between blocks,
  //   the train may leave the block before entering the next one causeing
  //   previous block be reserved.
  while(train->blocks.size() > 1)
  {
    if(!checkBlockLeft(*train->blocks.back()->block))
    {
      break;
    }
  }
}

void TrainTracking::left(std::shared_ptr<TrainBlockStatus> blockStatus)
{
  assert(blockStatus);
  const auto& train = blockStatus->train.value();
  const auto& block = blockStatus->block.value();
  const auto direction = blockStatus->direction.value();

  trackDriverTrainRemoved(*train, *block);

  train->blocks.removeInternal(blockStatus);
  block->trains.removeInternal(blockStatus);

  block->updateTrainMethodEnabled();
  block->updateState();

  checkZoneEntered(train, block);
  checkZoneLeft(train, block);

  fireTrainLeftBlockEvents(train, block, direction);

  const auto pathA = block->getReservedPath(BlockSide::A);
  const bool exitA = pathA && &pathA->fromBlock() == block.get();

  const auto pathB = block->getReservedPath(BlockSide::B);
  const bool exitB = pathB && &pathB->fromBlock() == block.get();

  if(direction == BlockTrainDirection::TowardsA && exitA)
  {
    pathA->delayedRelease(block->world().pathReleaseDelay);
  }
  else if(direction == BlockTrainDirection::TowardsB && exitB)
  {
    pathB->delayedRelease(block->world().pathReleaseDelay);
  }

  blockStatus->destroy();
#ifndef NDEBUG
  std::weak_ptr<TrainBlockStatus> blockStatusWeak = blockStatus;
  blockStatus.reset();
  assert(blockStatusWeak.expired());
#endif
}

void TrainTracking::removed(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  trackDriverTrainRemoved(*train, *block);

  checkZoneRemoved(train, block);
  fireTrainRemovedFromBlockEvents(train, block);
}

void TrainTracking::blockSensorEvent(BlockRailTile& block, const BlockInputMapItem& sensor)
{
  if(sensor.value() == SensorState::Occupied)
  {
    switch(block.state.value())
    {
      case BlockState::Free:
      case BlockState::Unknown:
      {
        // Something entered the block, try to determine what it is.

        if(block.inputMap->items.size() > 2 && (&sensor != block.inputMap->items.front().get()) && (&sensor != block.inputMap->items.back().get()))
        {
          // Non block edge sensor.

          //! \todo log something (at least in debug)

          break;
        }

        const bool anySide = block.inputMap->items.size() == 1; // block with one sensor
        const BlockSide enterSide = (&sensor == block.inputMap->items.front().get()) ? BlockSide::A : BlockSide::B;

        std::shared_ptr<Train> train;
        BlockTrainDirection direction = BlockTrainDirection::Unknown;

        for(const auto& path : block.m_pathsIn)
        {
          if(path->toBlock().get() == &block && (anySide || path->toSide() == enterSide) && !path->fromBlock().trains.empty() && path->isReady())
          {
            const auto status = path->fromSide() == BlockSide::A ? path->fromBlock().trains.front() : path->fromBlock().trains.back();

            if(isDirectionTowardsSide(status->direction, path->fromSide()) &&
                status->train &&
                status->train->powered &&
                !status->train->isStopped)
            {
              if(train) // another train?? then we don't know
              {
                train.reset();
                //! \todo log something (at least in debug)
                break;
              }

              train = status->train.value();
              direction = path->toSide() == BlockSide::A ? BlockTrainDirection::TowardsB : BlockTrainDirection::TowardsA;
            }
          }
        }

        if(train)
        {
          TrainTracking::enter(train, block.shared_ptr<BlockRailTile>(), direction);
        }
        break;
      }
      case BlockState::Reserved:
      {
        const bool inputA = (block.inputMap->items.front().get() == &sensor);
        const auto pathA = inputA ? block.m_reservedPaths[0].lock() : nullptr;
        const bool enterA = pathA && pathA->toBlock().get() == &block;

        const bool inputB = (block.inputMap->items.back().get() == &sensor);
        const auto pathB = inputB ? block.m_reservedPaths[1].lock() : nullptr;
        const bool enterB = pathB && pathB->toBlock().get() == &block;

        if(enterA != enterB)
        {
          const auto& blockStatus = enterA ? block.trains.front() : block.trains.back();
          TrainTracking::enter(blockStatus);
        }
        else
        {
          // assignment or something is wrong
        }
        break;
      }
      case BlockState::Occupied:

        break;
    }
  }

  if(block.inputMap->items.size() != block.sensorStates.size())
  {
    std::vector<SensorState> values;
    values.reserve(block.inputMap->items.size());
    for(const auto& v : block.inputMap->items)
      values.emplace_back(v->value());
    block.sensorStates.setValuesInternal(values);
  }
  else
    block.sensorStates.setValueInternal(block.inputMap->items.indexOf(sensor), sensor.value());

  if(block.state == BlockState::Occupied && block.inputMap->items.size() >= 2 && block.trains.size() != 0)
  {
    if(const auto& status = block.trains.front(); status && status->train)
    {
      const bool isFront = (block.inputMap->items.front().get() == &sensor);
      const bool isBack = (block.inputMap->items.back().get() == &sensor);
      const bool towardsA = (status->direction == BlockTrainDirection::TowardsA);
      const bool towardsB = (status->direction == BlockTrainDirection::TowardsB);

      if((isFront && towardsA) || (isBack && towardsB))
      {
        if(sensor.value() == SensorState::Occupied)
        {
          fireTrainApproachingBlockEndEvents(*status);
        }
        else if(sensor.value() == SensorState::Free)
        {
          checkBlockLeft(block);
        }
      }
    }
  }

  block.updateState();
}

void TrainTracking::identificationEvent(BlockRailTile& block, const BlockInputMapItem& /*item*/, IdentificationEventType eventType, uint16_t identifier, Direction direction, uint8_t /*category*/)
{
  //const auto self = block.shared_ptr<BlockRailTile>();
  BlockTrainDirection blockDirection = BlockTrainDirection::Unknown;
  if(direction != Direction::Unknown)
    blockDirection = (direction == Direction::Reverse) ? BlockTrainDirection::TowardsB : BlockTrainDirection::TowardsA;

  if(block.trains.empty())
  {
    switch(eventType)
    {
      case IdentificationEventType::Absent:
        break; // nothing to do...its gone

      case IdentificationEventType::Present:
        //!< \todo assign train (if allowed and possible)
        block.trains.appendInternal(TrainBlockStatus::create(block, std::string("#").append(std::to_string(identifier)), blockDirection));
        block.updateTrainMethodEnabled();
        if(block.state == BlockState::Free || block.state == BlockState::Unknown)
        {
          block.updateState();
        }
        break;

      case IdentificationEventType::Seen:
        break;
    }
  }
  else
  {
    switch(eventType)
    {
      case IdentificationEventType::Absent:
      {
        const auto identification = std::string("#").append(std::to_string(identifier));
        for(const auto& train : block.trains)
        {
          if(train->identification.value() == identification)
          {
            train->destroy();
            block.updateState();
            break;
          }
        }
        break;
      }
      case IdentificationEventType::Present:
        break;

      case IdentificationEventType::Seen:
        break;
    }
  }
}

void TrainTracking::trainStopped(Train& train)
{
  assert(train.isStopped);
  checkRouteCompleted(train);
}

void TrainTracking::trainWaitConditionCancelled(Train& train)
{
  assert(!train.isWaiting);
  checkRouteCompleted(train);
}

void TrainTracking::trainWaitConditionCompleted(Train& train)
{
  assert(!train.isWaiting);
  checkRouteCompleted(train);
}

void TrainTracking::checkRouteCompleted(Train& train)
{
  if(train.isStopped && !train.isWaiting && train.route && train.routePosition == train.route->entriesResolved.size() - 1)
  {
    auto route = train.route.value();
    train.route.setValueInternal(nullptr);
    Dispatcher::trainRouteChanged(train);
    fireTrainCompletedRouteEvent(train.shared_ptr<Train>(), route);
    if(route->temporary)
    {
      route->destroy();
    }
  }
}

bool TrainTracking::checkBlockLeft(BlockRailTile& block)
{
  if(allFree(block.sensorStates) && block.trains.size() == 1)
  {
    const auto& blockStatus = block.trains.front();

    // Train must be in at least two blocks, else we loose it.
    // Release tailing block of train only. (When using current detection not all wagons might consume power.)
    if(blockStatus->train &&
        blockStatus->train->blocks.size() > 1 &&
        blockStatus->train->blocks.back() == blockStatus)
    {
      left(blockStatus);
      return true;
    }
  }
  return false;
}

void TrainTracking::checkZoneAssigned(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(auto& zone : *block->zones)
  {
    auto zoneStatus = zone->getTrainZoneStatus(train);
    if(zoneStatus)
    {
      continue; // train already known
    }

    zoneStatus = TrainZoneStatus::create(*zone, *train, ZoneTrainState::Entered);
    zone->trains.appendInternal(zoneStatus);
    train->zones.appendInternal(zoneStatus);

    trainEnteredOrLeftZone(*train, *zone);

    fireTrainAssignedToZoneEvents(train, zone);
  }
}

void TrainTracking::checkZoneEntering(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(auto& zone : *block->zones)
  {
    auto zoneStatus = zone->getTrainZoneStatus(train);
    if(zoneStatus && (zoneStatus->state == ZoneTrainState::Entering || zoneStatus->state == ZoneTrainState::Entered))
    {
      continue; // train already in or entering zone
    }

    if(!zoneStatus)
    {
      zoneStatus = TrainZoneStatus::create(*zone, *train, ZoneTrainState::Entering);
      zone->trains.appendInternal(zoneStatus);
      train->zones.appendInternal(zoneStatus);
    }
    else
    {
      assert(zoneStatus->state.value() == ZoneTrainState::Leaving);
      zoneStatus->state.setValueInternal(ZoneTrainState::Entering);
    }

    fireTrainEnteringZoneEvents(train, zone);
  }
}

void TrainTracking::checkZoneEntered(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(auto& zone : *block->zones)
  {
    auto zoneStatus = zone->getTrainZoneStatus(train);
    if(zoneStatus && zoneStatus->state == ZoneTrainState::Entered)
    {
      continue; // train already in zone
    }

    if(!zoneStatus)
    {
      zoneStatus = TrainZoneStatus::create(*zone, *train, ZoneTrainState::Entered);
      zone->trains.appendInternal(zoneStatus);
      train->zones.appendInternal(zoneStatus);
    }
    else
    {
      assert(zoneStatus->state == ZoneTrainState::Entering || zoneStatus->state.value() == ZoneTrainState::Leaving);
      zoneStatus->state.setValueInternal(ZoneTrainState::Entered);
    }

    trainEnteredOrLeftZone(*train, *zone);

    fireTrainEnteredZoneEvents(train, zone);
  }
}

void TrainTracking::checkZoneLeaving(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(const auto& zoneStatus : *train->zones)
  {
    const auto& zone = zoneStatus->zone.value();
    if(!block->zones->containsObject(zone))
    {
      zoneStatus->state.setValueInternal(ZoneTrainState::Leaving);
      fireTrainLeavingZoneEvents(train, zone);
    }
  }
}

void TrainTracking::checkZoneLeft(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(const auto& zone : *block->zones)
  {
    if(removeTrainIfNotInZone(train, zone))
    {
      trainEnteredOrLeftZone(*train, *zone);

      fireTrainLeftZoneEvents(train, zone);
    }
  }
}

void TrainTracking::checkZoneRemoved(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  assert(train);
  assert(block);

  for(auto& zone : *block->zones)
  {
    if(removeTrainIfNotInZone(train, zone))
    {
      trainEnteredOrLeftZone(*train, *zone);

      fireTrainRemovedFromZoneEvents(train, zone);
    }
  }
}

bool TrainTracking::removeTrainIfNotInZone(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  assert(train);
  assert(zone);

  if(std::find_if(train->blocks.begin(), train->blocks.end(),
    [&zone](const auto& trainBlockStatus)
    {
      return trainBlockStatus->block->zones->containsObject(zone);
    }) == train->blocks.end())
  {
    auto zoneStatus = zone->getTrainZoneStatus(train);

    zone->trains.removeInternal(zoneStatus);
    train->zones.removeInternal(zoneStatus);

    zoneStatus->destroy();
#ifndef NDEBUG
    std::weak_ptr<TrainZoneStatus> zoneStatusWeak = zoneStatus;
    zoneStatus.reset();
    assert(zoneStatusWeak.expired());
#endif

    return true; // removed
  }
  return false;
}

void TrainTracking::trainEnteredOrLeftZone(Train& train, Zone& zone)
{
  // Re-evaluate zone limitations:
  if(zone.mute)
  {
    train.updateMute();
  }
  if(zone.noSmoke)
  {
    train.updateNoSmoke();
  }
  if(zone.speedLimit.hasLimit())
  {
    train.updateSpeedLimit();
  }
}

void TrainTracking::fireTrainApproachingBlockEndEvents(const TrainBlockStatus& blockStatus)
{
  const auto& train = blockStatus.train.value();
  const auto& block = blockStatus.block.value();
  const auto direction = blockStatus.direction.value();

  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3029_TRAIN_X_APPROACHING_END_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainApproachingEnd, train, block, direction);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3029_TRAIN_X_APPROACHING_END_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockApproachingEnd, train, block, direction);
}

void TrainTracking::fireTrainAssignedToBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3010_TRAIN_X_ASSIGNED_TO_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainAssigned, train, block);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3010_TRAIN_X_ASSIGNED_TO_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockAssigned, train, block);
}

void TrainTracking::fireTrainAssignedToZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3020_TRAIN_X_ASSIGNED_TO_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainAssigned, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3020_TRAIN_X_ASSIGNED_TO_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneAssigned, train, zone);
}

void TrainTracking::fireTrainCompletedRouteEvent(const std::shared_ptr<Train>& train, const std::shared_ptr<TrainRoute>& route)
{
  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3028_TRAIN_X_COMPLETED_ROUTE_X, train->name.value(), route->name.value());
  }
  train->fireEvent(train->onRouteCompleted, train, route);
}

void TrainTracking::fireTrainEnteredBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3012_TRAIN_X_ENTERED_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainEntered, train, block, trainDirection);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3012_TRAIN_X_ENTERED_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockEntered, train, block, trainDirection);
}

void TrainTracking::fireTrainEnteredZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3022_TRAIN_X_ENTERED_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainEntered, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3022_TRAIN_X_ENTERED_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneEntered, train, zone);
}

void TrainTracking::fireTrainEnteringZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3021_TRAIN_X_ENTERING_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainEntering, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3021_TRAIN_X_ENTERING_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneEntering, train, zone);
}

void TrainTracking::fireTrainLeavingZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3023_TRAIN_X_LEAVING_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainLeaving, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3023_TRAIN_X_LEAVING_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneLeaving, train, zone);
}

void TrainTracking::fireTrainLeftBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3013_TRAIN_X_LEFT_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainLeft, train, block, trainDirection);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3013_TRAIN_X_LEFT_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockLeft, train, block, trainDirection);
}

void TrainTracking::fireTrainLeftZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3024_TRAIN_X_LEFT_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainLeft, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3024_TRAIN_X_LEFT_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneLeft, train, zone);
}

void TrainTracking::fireTrainRemovedFromBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block)
{
  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3014_TRAIN_X_REMOVED_FROM_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainRemoved, train, block);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3014_TRAIN_X_REMOVED_FROM_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockRemoved, train, block);
}

void TrainTracking::fireTrainRemovedFromZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone)
{
  if(zone->world().debugZoneEvents)
  {
    Log::log(*zone, LogMessage::D3025_TRAIN_X_REMOVED_FROM_ZONE_X, train->name.value(), zone->name.value());
  }
  zone->fireEvent(zone->onTrainRemoved, train, zone);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3025_TRAIN_X_REMOVED_FROM_ZONE_X, train->name.value(), zone->name.value());
  }
  train->fireEvent(train->onZoneRemoved, train, zone);
}

void TrainTracking::fireTrainReservedBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(block->world().debugBlockEvents)
  {
    Log::log(*block, LogMessage::D3011_TRAIN_X_RESERVED_BLOCK_X, train->name.value(), block->name.value());
  }
  block->fireEvent(block->onTrainReserved, train, block, trainDirection);

  if(train->world().debugTrainEvents)
  {
    Log::log(*train, LogMessage::D3011_TRAIN_X_RESERVED_BLOCK_X, train->name.value(), block->name.value());
  }
  train->fireEvent(train->onBlockReserved, train, block, trainDirection);
}

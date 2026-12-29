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

#ifndef TRAINTASTIC_SERVER_TRAFFIC_TRAINTRACKING_HPP
#define TRAINTASTIC_SERVER_TRAFFIC_TRAINTRACKING_HPP

#include <memory>
#include <traintastic/enum/blocktraindirection.hpp>

class Train;
class TrainRoute;
class BlockRailTile;
class BlockInputMapItem;
class TrainBlockStatus;
class Zone;
enum class Direction : uint8_t;
enum class IdentificationEventType : uint8_t;

class TrainTracking final
{
private:
  TrainTracking() = default;
  TrainTracking(const TrainTracking&) = delete;
  TrainTracking& operator=(const TrainTracking&) = delete;

  static void checkRouteCompleted(Train& train);

  static bool checkBlockLeft(BlockRailTile& block);

  static void checkZoneAssigned(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void checkZoneEntering(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void checkZoneEntered(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void checkZoneLeaving(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void checkZoneLeft(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void checkZoneRemoved(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);

  static bool removeTrainIfNotInZone(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);

  static void trainEnteredOrLeftZone(Train& train, Zone& zone);

public:
  static void assignTrainToBlock(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void flipped(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction);
  static void reserve(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction);
  static void enter(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection direction); // enter unreserved block
  static void enter(const std::shared_ptr<TrainBlockStatus>& blockStatus); // enter reserved block
  static void left(std::shared_ptr<TrainBlockStatus> blockStatus);
  static void removed(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);

  static void blockSensorEvent(BlockRailTile& block, const BlockInputMapItem& sensor);
  static void identificationEvent(BlockRailTile& block, const BlockInputMapItem& item, IdentificationEventType eventType, uint16_t identifier, Direction direction, uint8_t category);

  static void trainStopped(Train& train);
  static void trainWaitConditionCancelled(Train& train);
  static void trainWaitConditionCompleted(Train& train);

private:
  static void fireTrainApproachingBlockEndEvents(const TrainBlockStatus& blockStatus);
  static void fireTrainAssignedToBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void fireTrainAssignedToZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainCompletedRouteEvent(const std::shared_ptr<Train>& train, const std::shared_ptr<TrainRoute>& route);
  static void fireTrainEnteredBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);
  static void fireTrainEnteredZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainEnteringZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainLeavingZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainLeftBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);
  static void fireTrainLeftZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainRemovedFromBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block);
  static void fireTrainRemovedFromZoneEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<Zone>& zone);
  static void fireTrainReservedBlockEvents(const std::shared_ptr<Train>& train, const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);
};

#endif

/**
 * This file is part of Traintastic,
 * see <https://github.com/traintastic/traintastic>.
 *
 * Copyright (C) 2019-2026 Reinder Feenstra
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

#ifndef TRAINTASTIC_SERVER_TRAIN_TRAIN_HPP
#define TRAINTASTIC_SERVER_TRAIN_TRAIN_HPP

#include "../core/idobject.hpp"
#include <boost/asio/steady_timer.hpp>
#include <traintastic/enum/blocktraindirection.hpp>
#include "../core/event.hpp"
#include "../core/method.hpp"
#include "../core/objectproperty.hpp"
#include "../core/objectvectorproperty.hpp"
#include "../core/lengthproperty.hpp"
#include "../core/speedproperty.hpp"
#include "../core/weightproperty.hpp"
#include "../enum/direction.hpp"

class TrainVehicleList;
class TrainBlockStatus;
class TrainZoneStatus;
class TrainRoute;
class BlockRailTile;
class PoweredRailVehicle;
class Zone;
class Throttle;

class Train : public IdObject
{
  friend class TrainVehicleList;
  friend class TrainTracking;

  private:
    enum class SpeedState
    {
      Idle,
      Accelerate,
      Braking,
    };

    std::vector<std::shared_ptr<PoweredRailVehicle>> m_poweredVehicles;

    boost::asio::steady_timer m_speedTimer;
    SpeedState m_speedState = SpeedState::Idle;
    std::shared_ptr<Throttle> m_throttle;

    void setSpeed(double kmph);
    void updateSpeed();

    void vehiclesChanged();
    void updateLength();
    void updateWeight();
    void updatePowered();
    void updateSpeedMax();
    void updateEnabled();
    bool setTrainActive(bool val);

    void fireBlockReserved(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);
    void fireBlockEntered(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);
    void fireBlockLeft(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection);

    void fireZoneAssigned(const std::shared_ptr<Zone>& zone);
    void fireZoneEntering(const std::shared_ptr<Zone>& zone);
    void fireZoneEntered(const std::shared_ptr<Zone>& zone);
    void fireZoneLeaving(const std::shared_ptr<Zone>& zone);
    void fireZoneLeft(const std::shared_ptr<Zone>& zone);
    void fireZoneRemoved(const std::shared_ptr<Zone>& zone);

  protected:
    void addToWorld() override;
    void destroying() override;
    void loaded() override;
    void worldEvent(WorldState state, WorldEvent event) override;

  public:
    CLASS_ID("train")
    CREATE_DEF(Train)

    Property<std::string> name;
    LengthProperty length;
    Property<bool> overrideLength;
    Property<Direction> direction;
    Property<bool> isStopped;
    SpeedProperty speed;
    SpeedProperty speedMax;
    SpeedProperty speedLimit;
    SpeedProperty throttleSpeed;
    Method<void()> stop;
    Property<bool> emergencyStop;
    WeightProperty weight;
    Property<bool> overrideWeight;
    Property<double> accelerationRate;
    Property<double> brakingRate;
    ObjectProperty<TrainVehicleList> vehicles;
    Property<bool> powered;
    Property<bool> active;
    Property<bool> automatic;
    Property<bool> mute;
    Property<bool> noSmoke;
    Property<bool> hasThrottle;
    Property<std::string> throttleName;

    //! \brief List of block status the train is in
    //! Index 0 is the block where the head of the train is.
    //! If the train changes direction this list will be reversed.
    ObjectVectorProperty<TrainBlockStatus> blocks;
    ObjectVectorProperty<TrainZoneStatus> zones;
    Property<std::string> notes;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&> onBlockAssigned;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&, BlockTrainDirection> onBlockReserved;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&, BlockTrainDirection> onBlockEntered;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&, BlockTrainDirection> onBlockApproachingEnd;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&, BlockTrainDirection> onBlockLeft;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<BlockRailTile>&> onBlockRemoved;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneAssigned;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneEntering;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneEntered;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneLeaving;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneLeft;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<Zone>&> onZoneRemoved;

    ObjectProperty<TrainRoute> route;
    Property<uint32_t> routePosition;
    Method<bool(const std::shared_ptr<TrainRoute>&)> assignRoute;
    Method<void()> cancelRoute;
    Method<bool(const std::shared_ptr<BlockRailTile>&, BlockTrainDirection)> goto_;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<TrainRoute>&> onRouteAssigned;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<TrainRoute>&> onRouteCanceled;
    Event<const std::shared_ptr<Train>&, const std::shared_ptr<TrainRoute>&> onRouteCompleted;

    Train(World& world, std::string_view _id);

    void updateMute();
    void updateNoSmoke();
    void updateSpeedLimit();

    std::error_code acquire(Throttle& throttle, bool steal = false);
    std::error_code release(Throttle& throttle);
    std::error_code setSpeed(Throttle& throttle, double value);
    std::error_code setTargetSpeed(Throttle& throttle, double value);
    std::error_code setDirection(Throttle& throttle, Direction value);

    void fireBlockAssigned(const std::shared_ptr<BlockRailTile>& block);
    void fireBlockRemoved(const std::shared_ptr<BlockRailTile>& block);
};

#endif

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

#include "train.hpp"
#include "trainlist.hpp"
#include "trainvehiclelist.hpp"
#include "../world/world.hpp"
#include "trainblockstatus.hpp"
#include "trainlisttablemodel.hpp"
#include "../core/attributes.hpp"
#include "../core/errorcode.hpp"
#include "../core/method.tpp"
#include "../core/objectproperty.tpp"
#include "../core/objectvectorproperty.tpp"
#include "../core/eventloop.hpp"
#include "../board/tile/rail/blockrailtile.hpp"
#include "../vehicle/rail/poweredrailvehicle.hpp"
#include "../hardware/decoder/decoder.hpp"
#include "../log/log.hpp"
#include "../route/trainroute.hpp"
#include "../throttle/autothrottle.hpp"
#include "../traffic/dispatcher.hpp"
#include "../traffic/traintracking.hpp"
#include "../utils/almostzero.hpp"
#include "../utils/displayname.hpp"
#include "../utils/unit.hpp"
#include "../zone/zone.hpp"

CREATE_IMPL(Train)

namespace {

constexpr double accelerationRateDefault = 1.0;
constexpr double accelerationRateMin = 0.1;
constexpr double accelerationRateMax = 10.0;
constexpr double accelerationRateStep = 0.1;

constexpr double brakingRateDefault = 0.5;
constexpr double brakingRateMin = 0.1;
constexpr double brakingRateMax = 10.0;
constexpr double brakingRateStep = 0.1;

}

static inline bool isPowered(const RailVehicle& vehicle)
{
  return dynamic_cast<const PoweredRailVehicle*>(&vehicle);
}

Train::Train(World& world, std::string_view _id) :
  IdObject(world, _id),
  m_speedTimer{EventLoop::ioContext()},
  name{this, "name", id, PropertyFlags::ReadWrite | PropertyFlags::Store | PropertyFlags::ScriptReadOnly},
  length{*this, "length", 0, LengthUnit::MilliMeter, PropertyFlags::ReadWrite | PropertyFlags::Store},
  overrideLength{this, "override_length", false, PropertyFlags::ReadWrite | PropertyFlags::Store,
    [this](bool value)
    {
      Attributes::setEnabled(length, value);
      if(!value)
        updateLength();
    }},
  direction{this, "direction", Direction::Forward, PropertyFlags::ReadWrite | PropertyFlags::StoreState,
    [this](Direction value)
    {
      // update train direction from the block perspective:
      for(const auto& status : *blocks)
        status->direction.setValueInternal(!status->direction.value());
      blocks.reverseInternal(); // index 0 is head of train

      for(const auto& vehicle : m_poweredVehicles)
        vehicle->setDirection(value);

      Dispatcher::trainDirectionChanged(*this);

      updateEnabled();
    },
    [](Direction& value)
    {
      // only accept valid direction values, don't accept Unknown direction
      return value == Direction::Forward || value == Direction::Reverse;
    }},
  isStopped{this, "is_stopped", true, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly},
  speed{*this, "speed", 0, SpeedUnit::KiloMeterPerHour, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly},
  speedMax{*this, "speed_max", 0, SpeedUnit::KiloMeterPerHour, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly},
  speedLimit{*this, "speed_limit", SpeedLimitProperty::noLimitValue, SpeedUnit::KiloMeterPerHour, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly},
  throttleSpeed{*this, "throttle_speed", 0, SpeedUnit::KiloMeterPerHour, PropertyFlags::ReadWrite | PropertyFlags::StoreState,
    [this](double value, SpeedUnit unit)
    {
      const double currentSpeed = speed.getValue(unit);

      emergencyStop.setValueInternal(false);

      if(value > currentSpeed) // Accelerate
      {
        if(m_speedState == SpeedState::Accelerate)
          return;

        m_speedTimer.cancel();
        m_speedState = SpeedState::Accelerate;
        updateSpeed();
      }
      else if(value < currentSpeed) // brake
      {
        if(m_speedState == SpeedState::Braking)
          return;

        m_speedTimer.cancel();
        m_speedState = SpeedState::Braking;
        updateSpeed();
      }
    }},
  stop{*this, "stop", MethodFlags::ScriptCallable,
    [this]()
    {
      throttleSpeed.setValue(0);
    }},
  emergencyStop{this, "emergency_stop", true, PropertyFlags::ReadWrite | PropertyFlags::StoreState | PropertyFlags::ScriptReadWrite,
    [this](bool value)
    {
      if(value)
      {
        m_speedState = SpeedState::Idle;
        m_speedTimer.cancel();
        throttleSpeed.setValueInternal(0);
        speed.setValueInternal(0);
        if(!isStopped)
        {
          isStopped.setValueInternal(true);
          TrainTracking::trainStopped(*this);
        }
        updateEnabled();
      }

      if(active)
      {
        //Propagate to all vehicles in this Train
        for(const auto& vehicle : m_poweredVehicles)
          vehicle->setEmergencyStop(value);
      }

      Dispatcher::trainEmergencyStopChanged(*this);
    }},
  weight{*this, "weight", 0, WeightUnit::Ton, PropertyFlags::ReadWrite | PropertyFlags::Store},
  overrideWeight{this, "override_weight", false, PropertyFlags::ReadWrite | PropertyFlags::Store,
    [this](bool value)
    {
      Attributes::setEnabled(weight, value);
      if(!value)
        updateWeight();
    }},
  accelerationRate{this, "acceleration_rate", accelerationRateDefault, PropertyFlags::ReadWrite | PropertyFlags::Store | PropertyFlags::ScriptReadOnly},
  brakingRate{this, "braking_rate", brakingRateDefault, PropertyFlags::ReadWrite | PropertyFlags::Store | PropertyFlags::ScriptReadOnly},
  vehicles{this, "vehicles", nullptr, PropertyFlags::ReadOnly | PropertyFlags::Store | PropertyFlags::SubObject},
  powered{this, "powered", false, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly},
  active{this, "active", false, PropertyFlags::ReadWrite | PropertyFlags::StoreState | PropertyFlags::ScriptReadOnly,
    [this](bool value)
    {
      updateSpeed();
      if(!value && m_throttle)
      {
        m_throttle->release();
      }
    },
    std::bind(&Train::setTrainActive, this, std::placeholders::_1)}
  , automatic{this, "automatic", false, PropertyFlags::ReadWrite | PropertyFlags::StoreState | PropertyFlags::ScriptReadWrite, nullptr,
      [this](bool& value)
      {
        if(value)
        {
          std::error_code ec;
          AutoThrottle::assign(shared_ptr<Train>(), true, ec);
          if(ec)
          {
            return false;
          }
        }
        else
        {
          assert(std::dynamic_pointer_cast<AutoThrottle>(m_throttle));
          m_throttle->release();
        }
        return true;
      }}
  , mute{this, "mute", false, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly}
  , noSmoke{this, "no_smoke", false, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly}
  , hasThrottle{this, "has_throttle", false, PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly}
  , throttleName{this, "throttle_name", "", PropertyFlags::ReadOnly | PropertyFlags::NoStore | PropertyFlags::ScriptReadOnly}
  , blocks{*this, "blocks", {}, PropertyFlags::ReadOnly | PropertyFlags::StoreState | PropertyFlags::ScriptReadOnly}
  , zones{*this, "zones", {}, PropertyFlags::ReadOnly | PropertyFlags::StoreState | PropertyFlags::ScriptReadOnly}
  , notes{this, "notes", "", PropertyFlags::ReadWrite | PropertyFlags::Store}
  , onBlockAssigned{*this, "on_block_assigned", EventFlags::Scriptable}
  , onBlockReserved{*this, "on_block_reserved", EventFlags::Scriptable}
  , onBlockEntered{*this, "on_block_entered", EventFlags::Scriptable}
  , onBlockApproachingEnd{*this, "on_block_approaching_end", EventFlags::Scriptable}
  , onBlockLeft{*this, "on_block_left", EventFlags::Scriptable}
  , onBlockRemoved{*this, "on_block_removed", EventFlags::Scriptable}
  , onZoneAssigned{*this, "on_zone_assigned", EventFlags::Scriptable}
  , onZoneEntering{*this, "on_zone_entering", EventFlags::Scriptable}
  , onZoneEntered{*this, "on_zone_entered", EventFlags::Scriptable}
  , onZoneLeaving{*this, "on_zone_leaving", EventFlags::Scriptable}
  , onZoneLeft{*this, "on_zone_left", EventFlags::Scriptable}
  , onZoneRemoved{*this, "on_zone_removed", EventFlags::Scriptable}
  , route{this, "route", nullptr, PropertyFlags::ReadOnly | PropertyFlags::StoreState | PropertyFlags::ScriptReadOnly}
  , routePosition{this, "route_position", 0, PropertyFlags::ReadOnly | PropertyFlags::StoreState | PropertyFlags::ScriptReadOnly}
  , assignRoute{*this, "assign_route", MethodFlags::ScriptCallable,
      [this](const std::shared_ptr<TrainRoute>& newRoute)
      {
        if(!newRoute || !newRoute->enabled)
        {
          return false;
        }

        auto oldRoute = route.value();
        if(oldRoute == newRoute)
        {
          return true;
        }

        route.setValueInternal(newRoute);
        routePosition.setValueInternal(0);
        Dispatcher::trainRouteChanged(*this);

        if(route->temporary)
        {
          route->enabled.setValueInternal(false); // route is intended for one time use
        }

        auto self = shared_ptr<Train>();
        if(oldRoute)
        {
          if(m_world.debugTrainEvents)
          {
            Log::log(*this, LogMessage::D3027_TRAIN_X_CANCELED_ROUTE_X, name.value(), oldRoute->name.value());
          }
          fireEvent(onRouteCanceled, self, oldRoute);
          if(oldRoute->temporary)
          {
            oldRoute->destroy();
          }
        }
        if(m_world.debugTrainEvents)
        {
          Log::log(*this, LogMessage::D3026_TRAIN_X_ASSIGNED_ROUTE_X, name.value(), newRoute->name.value());
        }
        fireEvent(onRouteAssigned, self, newRoute);

        return true;
      }}
  , cancelRoute{*this, "cancel_route", MethodFlags::ScriptCallable,
      [this]()
      {
        if(route)
        {
          auto oldRoute = route.value();
          route.setValueInternal(nullptr);
          routePosition.setValueInternal(0);
          Dispatcher::trainRouteChanged(*this);
          if(m_world.debugTrainEvents)
          {
            Log::log(*this, LogMessage::D3027_TRAIN_X_CANCELED_ROUTE_X, name.value(), oldRoute->name.value());
          }
          fireEvent(onRouteCanceled, shared_ptr<Train>(), oldRoute);
          if(oldRoute->temporary)
          {
            oldRoute->destroy();
          }
        }
      }}
  , goto_{*this, "goto", MethodFlags::ScriptCallable,
      [this](const std::shared_ptr<BlockRailTile>& to, BlockTrainDirection toDir)
      {
        if(!to || blocks.empty())
        {
          return false;
        }
        return assignRoute(TrainRoute::createTemporary(blocks[0]->block.value(), blocks[0]->direction, to, toDir));
      }}
  , onRouteAssigned{*this, "on_route_assigned", EventFlags::Scriptable}
  , onRouteCanceled{*this, "on_route_canceled", EventFlags::Scriptable}
  , onRouteCompleted{*this, "on_route_completed", EventFlags::Scriptable}
{
  vehicles.setValueInternal(std::make_shared<TrainVehicleList>(*this, vehicles.name()));

  Attributes::addDisplayName(name, DisplayName::Object::name);
  Attributes::addEnabled(name, false);
  m_interfaceItems.add(name);
  Attributes::addEnabled(length, overrideLength);
  m_interfaceItems.add(length);
  m_interfaceItems.add(overrideLength);
  Attributes::addEnabled(direction, false);
  Attributes::addValues(direction, DirectionValues);
  Attributes::addObjectEditor(direction, false);
  m_interfaceItems.add(direction);

  Attributes::addObjectEditor(isStopped, false);
  m_interfaceItems.add(isStopped);

  Attributes::addObjectEditor(speed, false);
  Attributes::addMinMax(speed, 0., 0., SpeedUnit::KiloMeterPerHour);
  m_interfaceItems.add(speed);
  m_interfaceItems.add(speedMax);

  Attributes::addObjectEditor(speedLimit, false);
  m_interfaceItems.add(speedLimit);

  Attributes::addMinMax(throttleSpeed, 0., 0., SpeedUnit::KiloMeterPerHour);
  Attributes::addEnabled(throttleSpeed, false);
  Attributes::addObjectEditor(throttleSpeed, false);
  m_interfaceItems.add(throttleSpeed);

  Attributes::addEnabled(stop, false);
  Attributes::addObjectEditor(stop, false);
  m_interfaceItems.add(stop);

  Attributes::addEnabled(emergencyStop, false);
  Attributes::addObjectEditor(emergencyStop, false);
  m_interfaceItems.add(emergencyStop);

  Attributes::addEnabled(weight, overrideWeight);
  m_interfaceItems.add(weight);
  m_interfaceItems.add(overrideWeight);

  Attributes::addMinMax(accelerationRate, accelerationRateMin, accelerationRateMax);
  Attributes::addStep(accelerationRate, accelerationRateStep);
  Attributes::addUnit(accelerationRate, Unit::meterPerSecondSquared);
  m_interfaceItems.add(accelerationRate);

  Attributes::addMinMax(brakingRate, brakingRateMin, brakingRateMax);
  Attributes::addStep(brakingRate, brakingRateStep);
  Attributes::addUnit(brakingRate, Unit::meterPerSecondSquared);
  m_interfaceItems.add(brakingRate);

  m_interfaceItems.add(vehicles);

  Attributes::addEnabled(active, true);
  m_interfaceItems.add(active);

  Attributes::addObjectEditor(automatic, false);
  m_interfaceItems.add(automatic);

  Attributes::addObjectEditor(mute, false);
  m_interfaceItems.add(mute);

  Attributes::addObjectEditor(noSmoke, false);
  m_interfaceItems.add(noSmoke);

  Attributes::addObjectEditor(hasThrottle, false);
  m_interfaceItems.add(hasThrottle);

  Attributes::addObjectEditor(throttleName, false);
  m_interfaceItems.add(throttleName);

  Attributes::addObjectEditor(blocks, false);
  m_interfaceItems.add(blocks);

  Attributes::addObjectEditor(zones, false);
  m_interfaceItems.add(zones);

  Attributes::addObjectEditor(route, false);
  m_interfaceItems.add(route);

  Attributes::addObjectEditor(powered, false);
  m_interfaceItems.add(powered);
  Attributes::addDisplayName(notes, DisplayName::Object::notes);
  m_interfaceItems.add(notes);

  m_interfaceItems.add(onBlockAssigned);
  m_interfaceItems.add(onBlockReserved);
  m_interfaceItems.add(onBlockEntered);
  m_interfaceItems.add(onBlockApproachingEnd);
  m_interfaceItems.add(onBlockLeft);
  m_interfaceItems.add(onBlockRemoved);

  m_interfaceItems.add(onZoneAssigned);
  m_interfaceItems.add(onZoneEntering);
  m_interfaceItems.add(onZoneEntered);
  m_interfaceItems.add(onZoneLeaving);
  m_interfaceItems.add(onZoneLeft);
  m_interfaceItems.add(onZoneRemoved);

  Attributes::addObjectList(assignRoute, world.trainRoutes);
  Attributes::addObjectEditor(assignRoute, false);
  m_interfaceItems.add(assignRoute);
  Attributes::addObjectEditor(cancelRoute, false);
  m_interfaceItems.add(cancelRoute);
  Attributes::addObjectEditor(goto_, false);
  m_interfaceItems.add(goto_);
  m_interfaceItems.add(onRouteAssigned);
  m_interfaceItems.add(onRouteCanceled);
  m_interfaceItems.add(onRouteCompleted);

  updateEnabled();
  updateMute();
  updateNoSmoke();
}

void Train::updateMute()
{
  bool value = contains(m_world.state, WorldState::Mute);
  if(!value)
  {
    for(const auto& zoneStatus : zones)
    {
      if(zoneStatus->zone->mute)
      {
        value = true;
        break;
      }
    }
  }
  if(value != mute)
  {
    mute.setValueInternal(value);
    if(active)
    {
      for(const auto& vehicle : *vehicles)
      {
        vehicle->updateMute();
      }
    }
  }
}

void Train::updateNoSmoke()
{
  bool value = contains(m_world.state, WorldState::NoSmoke);
  if(!value)
  {
    for(const auto& zoneStatus : zones)
    {
      if(zoneStatus->zone->noSmoke)
      {
        value = true;
        break;
      }
    }
  }
  if(value != noSmoke)
  {
    noSmoke.setValueInternal(value);
    if(active)
    {
      for(const auto& vehicle : *vehicles)
      {
        vehicle->updateNoSmoke();
      }
    }
  }
}

void Train::updateSpeedLimit()
{
  double value = SpeedLimitProperty::noLimitValue;
  SpeedUnit unit = speedLimit.unit();
  for(const auto& zoneStatus : zones)
  {
    const auto& zoneSpeedLimit = zoneStatus->zone->speedLimit;
    if(zoneSpeedLimit.getValue(unit) < value)
    {
      unit = zoneSpeedLimit.unit();
      value = zoneSpeedLimit.getValue(unit);
    }
  }
  if(value != speedLimit.getValue(unit))
  {
    speedLimit.setValueInternal(value, unit);
    //! \todo Apply to train
  }
}

void Train::addToWorld()
{
  IdObject::addToWorld();
  m_world.trains->addObject(shared_ptr<Train>());
}

void Train::destroying()
{
  auto self = shared_ptr<Train>();
  for(const auto& vehicle : *vehicles)
  {
    vehicle->trains.removeInternal(self);
  }
  m_world.trains->removeObject(self);
  IdObject::destroying();
}

void Train::loaded()
{
  IdObject::loaded();

  Attributes::setEnabled(length, overrideLength);
  Attributes::setEnabled(weight, overrideWeight);

  auto self = shared_ptr<Train>();
  for(auto& vehicle : *vehicles)
  {
    vehicle->trains.appendInternal(self);
  }

  vehiclesChanged();
  updateMute();
  updateNoSmoke();

  if(automatic)
  {
    std::error_code ec;
    AutoThrottle::assign(shared_ptr<Train>(), true, ec);
    if(ec)
      automatic.setValueInternal(false);
  }

  if(active)
  {
    for(const auto& vehicle : m_poweredVehicles)
    {
      vehicle->setDirection(direction);
    }
  }
}

void Train::worldEvent(WorldState state, WorldEvent event)
{
  IdObject::worldEvent(state, event);

  switch(event)
  {
    case WorldEvent::EditEnabled:
    case WorldEvent::EditDisabled:
      updateEnabled();
      break;

    case WorldEvent::Mute:
    case WorldEvent::Unmute:
      updateMute();
      break;

    case WorldEvent::NoSmoke:
    case WorldEvent::Smoke:
      updateNoSmoke();
      break;

    default:
      break;
  }
}

void Train::setSpeed(const double kmph)
{
  for(const auto& vehicle : m_poweredVehicles)
    vehicle->setSpeed(kmph);
  speed.setValueInternal(convertUnit(kmph, SpeedUnit::KiloMeterPerHour, speed.unit()));
  updateEnabled();
}

void Train::updateSpeed()
{
  if(m_speedState == SpeedState::Idle)
    return;

  if(m_speedState == SpeedState::Accelerate && !active)
    return;

  const double targetSpeed = throttleSpeed.getValue(SpeedUnit::MeterPerSecond);
  double currentSpeed = speed.getValue(SpeedUnit::MeterPerSecond);

  double acceleration = 0;
  if(m_speedState == SpeedState::Accelerate)
  {
    //! \todo add realistic acceleration
    acceleration = accelerationRate; // m/s^2
  }
  else if(m_speedState == SpeedState::Braking)
  {
    //! \todo add realistic braking
    acceleration = -brakingRate; // m/s^2
  }
  else
    assert(false);

  currentSpeed += acceleration * 0.1; // x 100ms

  if((m_speedState == SpeedState::Accelerate && currentSpeed >= targetSpeed) ||
      (m_speedState == SpeedState::Braking && currentSpeed <= targetSpeed))
  {
    m_speedState = SpeedState::Idle;
    setSpeed(convertUnit(targetSpeed, SpeedUnit::MeterPerSecond, SpeedUnit::KiloMeterPerHour));
    currentSpeed = targetSpeed;
  }
  else
  {
    using namespace std::literals;
    setSpeed(convertUnit(currentSpeed, SpeedUnit::MeterPerSecond, SpeedUnit::KiloMeterPerHour));
    m_speedTimer.expires_after(100ms);
    m_speedTimer.async_wait(
      [this](const boost::system::error_code& ec)
      {
        if(!ec)
          updateSpeed();
      });
  }

  const bool currentValue = isStopped;
  isStopped.setValueInternal(m_speedState == SpeedState::Idle && almostZero(currentSpeed) && almostZero(targetSpeed));
  if(currentValue != isStopped)
  {
    if(isStopped)
    {
      TrainTracking::trainStopped(*this);
    }
    updateEnabled();
  }
}

void Train::vehiclesChanged()
{
  updateLength();
  updateWeight();
  updatePowered();
  updateSpeedMax();
  updateEnabled();
}

void Train::updateLength()
{
  if(overrideLength)
    return;

  double mm = 0;
  for(const auto& vehicle : *vehicles)
    mm += vehicle->length.getValue(LengthUnit::MilliMeter);
  length.setValueInternal(convertUnit(mm, LengthUnit::MilliMeter, length.unit()));
}

void Train::updateWeight()
{
  if(overrideWeight)
    return;

  double ton = 0;
  for(const auto& vehicle : *vehicles)
    ton += vehicle->totalWeight.getValue(WeightUnit::Ton);
  weight.setValueInternal(convertUnit(ton, WeightUnit::Ton, weight.unit()));
}

void Train::updatePowered()
{
  m_poweredVehicles.clear();
  for(const auto& vehicle : *vehicles)
    if(auto poweredVehicle = std::dynamic_pointer_cast<PoweredRailVehicle>(vehicle))
      m_poweredVehicles.emplace_back(poweredVehicle);
  powered.setValueInternal(!m_poweredVehicles.empty());
}

void Train::updateSpeedMax()
{
  if(!vehicles->empty() && powered)
  {
    const auto itEnd = vehicles->end();
    auto it = vehicles->begin();
    double kmph = (*it)->speedMax.getValue(SpeedUnit::KiloMeterPerHour);
    for(; it != itEnd; ++it)
    {
      const double v = (*it)->speedMax.getValue(SpeedUnit::KiloMeterPerHour);
      if((v > 0 || isPowered(**it)) && v < kmph)
        kmph = v;
    }
    speedMax.setValueInternal(convertUnit(kmph, SpeedUnit::KiloMeterPerHour, speedMax.unit()));
  }
  else
    speedMax.setValueInternal(0);

  speed.setUnit(speedMax.unit());
  Attributes::setMax(speed, speedMax.value(), speedMax.unit());
  throttleSpeed.setUnit(speedMax.unit());
  Attributes::setMax(throttleSpeed, speedMax.value(), speedMax.unit());
}

void Train::updateEnabled()
{
  const bool stopped = isStopped;
  const bool editable = contains(m_world.state, WorldState::Edit);

  Attributes::setEnabled(name, stopped && editable);
  Attributes::setEnabled(direction, stopped && powered);
  Attributes::setEnabled(throttleSpeed, powered);
  Attributes::setEnabled(stop, powered);
  Attributes::setEnabled(emergencyStop, powered);
  Attributes::setEnabled(vehicles->add, stopped);
  Attributes::setEnabled(vehicles->remove, stopped);
  Attributes::setEnabled(vehicles->move, stopped);
  Attributes::setEnabled(vehicles->reverse, stopped);
}

bool Train::setTrainActive(bool val)
{
  auto self = this->shared_ptr<Train>();

  if(val)
  {
    if(vehicles->empty())
    {
      return false; // activating a train without vehicles is useless.
    }

    //To activate a train, ensure all vehicles are stopped and free
    for(const auto& vehicle : *vehicles)
    {
      assert(vehicle->activeTrain.value() != self);
      if(vehicle->activeTrain.value())
      {
        return false; //Not free
      }

      if(auto decoder = vehicle->decoder.value(); decoder && !almostZero(decoder->throttle.value()))
      {
        return false; //Already running
      }
    }

    //Now really activate
    //Register this train as activeTrain
    for(const auto& vehicle : *vehicles)
    {
      vehicle->setActiveTrain(self);
    }

    //Sync Emergency Stop state
    const bool stopValue = emergencyStop;
    for(const auto& vehicle : m_poweredVehicles)
      vehicle->setEmergencyStop(stopValue);
  }
  else
  {
    //To deactivate a Train it must be stopped first
    if(!isStopped)
      return false;

    //Deactivate all vehicles
    for(const auto& vehicle : *vehicles)
    {
      assert(vehicle->activeTrain.value() == self);
      vehicle->setActiveTrain(nullptr);
    }
  }

  return true;
}

std::error_code Train::acquire(Throttle& throttle, bool steal)
{
  if(m_throttle)
  {
    if(!steal)
    {
      return make_error_code(ErrorCode::AlreadyAcquired);
    }
    m_throttle->release(!steal);
  }
  if(!active)
  {
    try
    {
      active = true; // TODO: activate();
    }
    catch(...)
    {
    }
    if(!active)
    {
      return make_error_code(ErrorCode::CanNotActivateTrain);
    }
  }
  assert(!m_throttle);
  m_throttle = throttle.shared_ptr<Throttle>();
  hasThrottle.setValueInternal(true);
  throttleName.setValueInternal(m_throttle->name);
  Dispatcher::trainThrottleChanged(*this);
  return {};
}

std::error_code Train::release(Throttle& throttle)
{
  if(m_throttle.get() != &throttle)
  {
    return make_error_code(ErrorCode::InvalidThrottle);
  }
  m_throttle.reset();
  automatic.setValueInternal(false);
  hasThrottle.setValueInternal(false);
  throttleName.setValueInternal("");
  Dispatcher::trainThrottleChanged(*this);
  if(isStopped && blocks.empty())
  {
    active = false; // deactive train if it is stopped and not assigned to a block
  }
  return {};
}

std::error_code Train::setSpeed(Throttle& throttle, double value)
{
  if(m_throttle.get() != &throttle)
  {
    return make_error_code(ErrorCode::InvalidThrottle);
  }
  assert(active);

  value = std::clamp(value, Attributes::getMin(speed), Attributes::getMax(speed));

  setSpeed(convertUnit(value, speed.unit(), SpeedUnit::KiloMeterPerHour));
  throttleSpeed.setValue(convertUnit(value, speed.unit(), throttleSpeed.unit()));
  m_speedTimer.cancel();
  m_speedState = SpeedState::Idle;

  const bool currentValue = isStopped;
  isStopped.setValueInternal(m_speedState == SpeedState::Idle && almostZero(speed.value()) && almostZero(throttleSpeed.value()));
  if(currentValue != isStopped)
  {
    if(isStopped)
    {
      TrainTracking::trainStopped(*this);
    }
    updateEnabled();
  }
  return {};
}

std::error_code Train::setTargetSpeed(Throttle& throttle, double value)
{
  if(m_throttle.get() != &throttle)
  {
    return make_error_code(ErrorCode::InvalidThrottle);
  }
  assert(active);
  throttleSpeed.setValue(std::clamp(value, Attributes::getMin(throttleSpeed), Attributes::getMax(throttleSpeed)));
  return {};
}

std::error_code Train::setDirection(Throttle& throttle, Direction value)
{
  if(m_throttle.get() != &throttle)
  {
    return make_error_code(ErrorCode::InvalidThrottle);
  }
  if(direction != value)
  {
    if(!isStopped)
    {
      return make_error_code(ErrorCode::TrainMustBeStoppedToChangeDirection);
    }
    assert(active);
    direction = value;
  }
  return {};
}

void Train::fireBlockAssigned(const std::shared_ptr<BlockRailTile>& block)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3010_TRAIN_X_ASSIGNED_TO_BLOCK_X, name.value(), block->name.value());
  }
  fireEvent(
    onBlockAssigned,
    shared_ptr<Train>(),
    block);
}

void Train::fireBlockReserved(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3011_TRAIN_X_RESERVED_BLOCK_X, name.value(), block->name.value());
  }
  fireEvent(
    onBlockReserved,
    shared_ptr<Train>(),
    block,
    trainDirection);
}

void Train::fireBlockEntered(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3012_TRAIN_X_ENTERED_BLOCK_X, name.value(), block->name.value());
  }
  fireEvent(
    onBlockEntered,
    shared_ptr<Train>(),
    block,
    trainDirection);
}

void Train::fireBlockLeft(const std::shared_ptr<BlockRailTile>& block, BlockTrainDirection trainDirection)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3013_TRAIN_X_LEFT_BLOCK_X, name.value(), block->name.value());
  }
  fireEvent(
    onBlockLeft,
    shared_ptr<Train>(),
    block,
    trainDirection);
}

void Train::fireBlockRemoved(const std::shared_ptr<BlockRailTile>& block)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3014_TRAIN_X_REMOVED_FROM_BLOCK_X, name.value(), block->name.value());
  }
  fireEvent(
    onBlockRemoved,
    shared_ptr<Train>(),
    block);
}

void Train::fireZoneAssigned(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3020_TRAIN_X_ASSIGNED_TO_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneAssigned, shared_ptr<Train>(), zone);
}

void Train::fireZoneEntering(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3021_TRAIN_X_ENTERING_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneEntering, shared_ptr<Train>(), zone);
}

void Train::fireZoneEntered(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3022_TRAIN_X_ENTERED_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneEntered, shared_ptr<Train>(), zone);
}

void Train::fireZoneLeaving(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3023_TRAIN_X_LEAVING_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneLeaving, shared_ptr<Train>(), zone);
}

void Train::fireZoneLeft(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3024_TRAIN_X_LEFT_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneLeft, shared_ptr<Train>(), zone);
}

void Train::fireZoneRemoved(const std::shared_ptr<Zone>& zone)
{
  if(m_world.debugTrainEvents)
  {
    Log::log(*this, LogMessage::D3025_TRAIN_X_REMOVED_FROM_ZONE_X, name.value(), zone->name.value());
  }
  fireEvent(onZoneRemoved, shared_ptr<Train>(), zone);
}

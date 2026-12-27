// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofVillager.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "buildings/noBuilding.h"
#include "buildings/nobBaseWarehouse.h"
#include "civ/Content.h"
#include "civ/Population.h"
#include "pathfinding/PathConditionHuman.h"
#include "world/GameWorld.h"
#include <algorithm>

namespace {
/// Ereignis: Er hat genug getrunken
constexpr unsigned DRINK_EVENT_ID = 1;

/// Dieselbe Strecke von hinten nach vorn
std::vector<Direction> getReversed(const std::vector<Direction>& route)
{
    std::vector<Direction> result;
    result.reserve(route.size());
    for(auto it = route.rbegin(); it != route.rend(); ++it)
        result.push_back(*it + 3u);
    return result;
}
} // namespace

nofVillager::nofVillager(const MapPoint pos, const unsigned char player, noBaseBuilding& home,
                         std::vector<Direction> route, std::vector<GoodType> wares, const unsigned need)
    : noFigure(Job::Helper, pos, player), building_(&home), wares_(std::move(wares)), need_(need),
      route_(std::move(route))
{
    RTTR_Assert(!route_.empty());
}

nofVillager::nofVillager(SerializedGameData& sgd, const unsigned obj_id)
    : noFigure(sgd, obj_id), building_(sgd.PopObject<noBaseBuilding>())
{
    helpers::popContainer(sgd, wares_);
    need_ = sgd.PopUnsignedChar();
    helpers::popContainer(sgd, route_);
    routePos_ = sgd.PopUnsignedInt();
    isGoingHome_ = sgd.PopBool();
    carries_ = sgd.PopBool();
}

void nofVillager::Destroy()
{
    RTTR_Assert(!building_);
    noFigure::Destroy();
}

void nofVillager::Serialize(SerializedGameData& sgd) const
{
    noFigure::Serialize(sgd);
    sgd.PushObject(building_);
    helpers::pushContainer(sgd, wares_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(need_));
    helpers::pushContainer(sgd, route_);
    sgd.PushUnsignedInt(routePos_);
    sgd.PushBool(isGoingHome_);
    sgd.PushBool(carries_);
}

void nofVillager::Draw(const DrawPoint drawPt)
{
    if(carries_)
        DrawWalkingCarrier(drawPt, wares_.front(), false);
    else
        DrawWalking(drawPt);
}

void nofVillager::Start()
{
    StartWalking(route_.front());
}

void nofVillager::Walked()
{
    if(!building_)
    {
        Vanish();
        return;
    }
    if(!isGoingHome_)
    {
        ++routePos_;
        if(routePos_ == route_.size())
        {
            isGoingHome_ = true;
            if(IsDrinking())
            {
                current_ev =
                  GetEvMgr().AddEvent(this, civ::getActiveContent().GetPopulation()->drinkGFs, DRINK_EVENT_ID);
                return;
            }
            carries_ = true;
        }
    } else
    {
        --routePos_;
        if(routePos_ == 0)
        {
            world->GetPlayer(player).GetPopulation().FetcherBack(*this);
            building_ = nullptr;
            Vanish();
            return;
        }
    }
    GoOn();
}

void nofVillager::HandleDerivedEvent(const unsigned /*id*/)
{
    current_ev = nullptr;
    if(building_)
        GoOn();
    else
        Vanish();
}

bool nofVillager::CanWalk(const Direction dir) const
{
    const MapPoint next = world->GetNeighbour(pos, dir);
    // Ins Gebäude hinein und aus dem Lager heraus führt der Weg über die Fahne davor
    if(isGoingHome_ && routePos_ == 1)
        return next == building_->GetPos();
    if(isGoingHome_ && !IsDrinking() && routePos_ == route_.size())
        return true;
    if(!isGoingHome_ && !IsDrinking() && routePos_ + 1u == route_.size())
    {
        const auto* warehouse = world->GetSpecObj<nobBaseWarehouse>(next);
        return warehouse && warehouse->GetPlayer() == player;
    }
    const PathConditionHuman condition(*world);
    return condition.IsEdgeOk(pos, dir) && condition.IsNodeOk(next);
}

bool nofVillager::FindWayAround()
{
    // Zwischen zwei Fahnen oder zwischen Fahne und Ufer: An den Türen gibt es nur einen Weg
    MapPoint target = pos;
    if(isGoingHome_)
    {
        if(routePos_ <= 1)
            return false;
        target = building_->GetFlagPos();
    } else
    {
        const unsigned end = static_cast<unsigned>(route_.size()) - (IsDrinking() ? 0u : 1u);
        for(unsigned i = routePos_; i < end; ++i)
            target = world->GetNeighbour(target, route_[i]);
    }
    std::vector<Direction> way;
    if(target == pos
       || !world->FindHumanPath(pos, target, civ::getActiveContent().GetTransport().maxDistance, false, nullptr, &way))
        return false;
    if(isGoingHome_)
    {
        const std::vector<Direction> fromFlag = getReversed(way);
        route_ = {Direction::SouthEast};
        route_.insert(route_.end(), fromFlag.begin(), fromFlag.end());
        routePos_ = static_cast<unsigned>(route_.size());
    } else
    {
        const Direction last = route_.back();
        route_.resize(routePos_, last);
        route_.insert(route_.end(), way.begin(), way.end());
        if(!IsDrinking())
            route_.push_back(last);
    }
    return true;
}

void nofVillager::GoOn()
{
    const auto getNext = [this]() { return isGoingHome_ ? route_[routePos_ - 1u] + 3u : route_[routePos_]; };
    if(!CanWalk(getNext()) && !(FindWayAround() && CanWalk(getNext())))
    {
        Vanish();
        return;
    }
    StartWalking(getNext());
}

void nofVillager::Vanish()
{
    if(building_)
    {
        world->GetPlayer(player).GetPopulation().FetcherLost(*this);
        building_ = nullptr;
    }
    GetEvMgr().AddToKillList(world->RemoveFigure(pos, *this));
}

void nofVillager::GoalReached() {}

void nofVillager::AbrogateWorkplace() {}

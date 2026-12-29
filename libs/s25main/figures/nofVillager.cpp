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
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "helpers/serializePoint.h"
#include "pathfinding/PathConditionHuman.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/GameWorld.h"
#include <algorithm>

namespace {
/// Ereignis: Er hat genug getrunken
constexpr unsigned DRINK_EVENT_ID = 1;
/// Ereignis: Die Straße, auf der er stand und wartete, ist weg
constexpr unsigned LOST_ROAD_EVENT_ID = 2;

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
                         std::vector<Direction> route, const unsigned need)
    : noFigure(Job::Helper, pos, player), building_(&home), need_(need), route_(std::move(route)), isDrinking_(true),
      isOnRoads_(false)
{
    RTTR_Assert(!route_.empty());
}

nofVillager::nofVillager(const MapPoint pos, const unsigned char player, noBaseBuilding& home,
                         const nobBaseWarehouse& warehouse, std::vector<GoodType> wares, const unsigned need)
    : noFigure(Job::Helper, pos, player), building_(&home), wares_(std::move(wares)), need_(need), isDrinking_(false),
      isOnRoads_(true), target_(warehouse.GetPos())
{
    RTTR_Assert(!wares_.empty());
}

nofVillager::nofVillager(SerializedGameData& sgd, const unsigned obj_id)
    : noFigure(sgd, obj_id), building_(sgd.PopObject<noBaseBuilding>())
{
    helpers::popContainer(sgd, wares_);
    need_ = sgd.PopUnsignedChar();
    helpers::popContainer(sgd, route_);
    routePos_ = sgd.PopUnsignedInt();
    isDrinking_ = sgd.PopBool();
    isOnRoads_ = sgd.PopBool();
    target_ = sgd.PopMapPoint();
    networkVersion_ = sgd.PopUnsignedInt();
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
    sgd.PushBool(isDrinking_);
    sgd.PushBool(isOnRoads_);
    helpers::pushPoint(sgd, target_);
    sgd.PushUnsignedInt(networkVersion_);
    sgd.PushBool(isGoingHome_);
    sgd.PushBool(carries_);
}

void nofVillager::Draw(const DrawPoint drawPt)
{
    if(carries_ && !wares_.empty())
        DrawWalkingCarrier(drawPt, wares_.front(), false);
    else
        DrawWalking(drawPt);
}

void nofVillager::Start()
{
    if(isOnRoads_)
        GoOnByRoad();
    else
        StartWalking(route_.front());
}

void nofVillager::Walked()
{
    if(!building_)
    {
        Vanish();
        return;
    }
    if(isOnRoads_)
    {
        if(!cur_rs)
            WalkHomeCrossCountry();
        else if(rs_pos < cur_rs->GetLength())
            StartWalking(cur_rs->GetDir(rs_dir, rs_pos));
        else
        {
            cur_rs = nullptr;
            rs_pos = 0;
            GoOnByRoad();
        }
        return;
    }
    if(!isGoingHome_)
    {
        ++routePos_;
        if(routePos_ == route_.size())
        {
            isGoingHome_ = true;
            current_ev = GetEvMgr().AddEvent(this, civ::getActiveContent().GetPopulation()->drinkGFs, DRINK_EVENT_ID);
            return;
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

void nofVillager::GoOnByRoad()
{
    GamePlayer& owner = world->GetPlayer(player);
    auto* here = world->GetSpecObj<noRoadNode>(pos);
    if(!here)
    {
        WalkHomeCrossCountry();
        return;
    }
    if(pos == target_)
    {
        if(isGoingHome_)
        {
            owner.GetPopulation().FetcherBack(*this);
            building_ = nullptr;
            Vanish();
            return;
        }
        // Im Lager: Er nimmt die Waren und gibt die leeren Eimer vom letzten Mal zurück
        auto* warehouse = world->GetSpecObj<nobBaseWarehouse>(pos);
        RTTR_Assert(warehouse);
        owner.GetPopulation().FetcherTakesWares(*this, *warehouse);
        carries_ = true;
        isGoingHome_ = true;
        target_ = building_->GetPos();
        route_.clear();
    }
    const unsigned version = owner.GetHaulage().GetNetworkVersion();
    if(routePos_ >= route_.size() || networkVersion_ != version)
    {
        const auto findRoute = [&](noRoadNode* goal) {
            return goal && world->GetRoadPathFinder().FindWalkingRoute(*here, *goal, route_) && !route_.empty();
        };
        routePos_ = 0;
        networkVersion_ = version;
        bool isFound = false;
        if(!isGoingHome_)
        {
            auto* warehouse = world->GetSpecObj<nobBaseWarehouse>(target_);
            isFound = warehouse && warehouse->GetPlayer() == player && findRoute(warehouse);
            if(!isFound)
            {
                ReturnWares();
                isGoingHome_ = true;
                target_ = building_->GetPos();
                if(pos == target_)
                {
                    GoOnByRoad();
                    return;
                }
            }
        }
        if(!isFound && !findRoute(building_))
        {
            WalkHomeCrossCountry();
            return;
        }
    }
    const Direction dir = route_[routePos_++];
    cur_rs = here->GetRoute(dir);
    RTTR_Assert(cur_rs);
    rs_pos = 0;
    rs_dir = here != cur_rs->GetF1();
    StartWalking(dir);
}

void nofVillager::ReturnWares()
{
    world->GetPlayer(player).GetPopulation().FetcherWithoutWares(*this);
    auto* warehouse = world->GetSpecObj<nobBaseWarehouse>(target_);
    if(warehouse && warehouse->GetPlayer() == player)
    {
        GoodCounts goods;
        for(const GoodType ware : wares_)
            ++goods[ware];
        warehouse->AddToInventory(goods, true, WareSource::Returned);
    }
    wares_.clear();
}

void nofVillager::RoadLost()
{
    cur_rs = nullptr;
    rs_pos = 0;
    // Läuft er gerade, merkt er es am nächsten Knoten. Wartete er auf einen freien Knoten, geht er jetzt weiter
    if(!waiting_for_free_node)
        return;
    waiting_for_free_node = false;
    if(IsStoppedBetweenNodes())
        StartMoving(GetCurMoveDir(), GetPausedEvent().length);
    else
        current_ev = GetEvMgr().AddEvent(this, 1, LOST_ROAD_EVENT_ID);
}

void nofVillager::WalkHomeCrossCountry()
{
    cur_rs = nullptr;
    rs_pos = 0;
    if(!isGoingHome_)
        ReturnWares();
    isOnRoads_ = false;
    isGoingHome_ = true;
    route_ = {Direction::SouthEast};
    routePos_ = 1;
    if(pos == building_->GetPos())
    {
        routePos_ = 0;
        world->GetPlayer(player).GetPopulation().FetcherBack(*this);
        building_ = nullptr;
        Vanish();
        return;
    }
    if(pos != building_->GetFlagPos())
    {
        // Ab jetzt gilt der Weg wie beim Trinken: vom Haus zu dieser Stelle, er geht ihn zurück
        std::vector<Direction> way;
        constexpr unsigned MAX_WAY = 200;
        if(!world->FindHumanPath(pos, building_->GetFlagPos(), MAX_WAY, false, nullptr, &way))
        {
            Vanish();
            return;
        }
        const std::vector<Direction> fromFlag = getReversed(way);
        route_.insert(route_.end(), fromFlag.begin(), fromFlag.end());
        routePos_ = static_cast<unsigned>(route_.size());
    }
    GoOn();
}

void nofVillager::HandleDerivedEvent(const unsigned id)
{
    current_ev = nullptr;
    if(!building_)
        Vanish();
    else if(id == LOST_ROAD_EVENT_ID)
        WalkHomeCrossCountry();
    else
        GoOn();
}

bool nofVillager::CanWalk(const Direction dir) const
{
    const MapPoint next = world->GetNeighbour(pos, dir);
    // Ins Gebäude hinein führt der Weg über die Fahne davor
    if(isGoingHome_ && routePos_ == 1)
        return next == building_->GetPos();
    const PathConditionHuman condition(*world);
    return condition.IsEdgeOk(pos, dir) && condition.IsNodeOk(next);
}

bool nofVillager::FindWayAround()
{
    // Zwischen Fahne und Ufer: An der Tür gibt es nur einen Weg
    MapPoint target = pos;
    if(isGoingHome_)
    {
        if(routePos_ <= 1)
            return false;
        target = building_->GetFlagPos();
    } else
    {
        for(unsigned i = routePos_; i < route_.size(); ++i)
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
        route_.resize(routePos_, Direction::SouthEast);
        route_.insert(route_.end(), way.begin(), way.end());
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
    cur_rs = nullptr;
    // Noch auf dem Hinweg: Die Waren liegen noch im Lager
    if(!isGoingHome_ && !wares_.empty())
        ReturnWares();
    if(building_)
    {
        world->GetPlayer(player).GetPopulation().FetcherLost(*this);
        building_ = nullptr;
    }
    GetEvMgr().AddToKillList(world->RemoveFigure(pos, *this));
}

void nofVillager::GoalReached() {}

void nofVillager::AbrogateWorkplace() {}

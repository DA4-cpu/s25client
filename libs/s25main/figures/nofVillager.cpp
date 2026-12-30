// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofVillager.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/nobBaseWarehouse.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "helpers/serializePoint.h"
#include "pathfinding/PathConditionHuman.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include <algorithm>
#include <utility>

namespace {
/// Ereignis: Er hat genug getrunken
constexpr unsigned DRINK_EVENT_ID = 1;
/// Ereignis: Die Straße, auf der er stand und wartete, ist weg
constexpr unsigned LOST_ROAD_EVENT_ID = 2;
/// Ereignis: Er hat sich ausgeruht
constexpr unsigned REST_EVENT_ID = 3;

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

nofVillager::nofVillager(const Job job, const unsigned char player, noBaseBuilding& home)
    : noFigure(job, home.GetPos(), player), state_(State::Errand), building_(&home)
{}

nofVillager::nofVillager(noFigure& worker, noBaseBuilding& workplace, noBaseBuilding& home)
    : noFigure(worker.GetJobType(), workplace.GetPos(), worker.GetPlayer()), state_(State::ToHome), building_(&home),
      worker_(&worker), workplace_(&workplace)
{}

nofVillager::nofVillager(SerializedGameData& sgd, const unsigned obj_id)
    : noFigure(sgd, obj_id), state_(sgd.Pop<State>()), building_(sgd.PopObject<noBaseBuilding>()),
      worker_(sgd.PopObject<noFigure>()), workplace_(sgd.PopObject<noBaseBuilding>())
{
    errand_.need = sgd.PopUnsignedChar();
    errand_.isDrinking = sgd.PopBool();
    errand_.isDelivery = sgd.PopBool();
    errand_.deliverTo = sgd.PopMapPoint();
    helpers::popContainer(sgd, errand_.waterRoute);
    errand_.source = sgd.PopMapPoint();
    helpers::popContainer(sgd, errand_.wares);
    numErrands_ = sgd.PopUnsignedInt();
    helpers::popContainer(sgd, route_);
    routePos_ = sgd.PopUnsignedInt();
    isOnRoads_ = sgd.PopBool();
    target_ = sgd.PopMapPoint();
    networkVersion_ = sgd.PopUnsignedInt();
    isGoingHome_ = sgd.PopBool();
    carries_ = sgd.PopBool();
}

void nofVillager::Destroy()
{
    RTTR_Assert(!building_);
    RTTR_Assert(!worker_);
    noFigure::Destroy();
}

void nofVillager::Serialize(SerializedGameData& sgd) const
{
    noFigure::Serialize(sgd);
    sgd.PushEnum<uint8_t>(state_);
    sgd.PushObject(building_);
    sgd.PushObject(worker_);
    sgd.PushObject(workplace_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(errand_.need));
    sgd.PushBool(errand_.isDrinking);
    sgd.PushBool(errand_.isDelivery);
    helpers::pushPoint(sgd, errand_.deliverTo);
    helpers::pushContainer(sgd, errand_.waterRoute);
    helpers::pushPoint(sgd, errand_.source);
    helpers::pushContainer(sgd, errand_.wares);
    sgd.PushUnsignedInt(numErrands_);
    helpers::pushContainer(sgd, route_);
    sgd.PushUnsignedInt(routePos_);
    sgd.PushBool(isOnRoads_);
    helpers::pushPoint(sgd, target_);
    sgd.PushUnsignedInt(networkVersion_);
    sgd.PushBool(isGoingHome_);
    sgd.PushBool(carries_);
}

void nofVillager::Draw(const DrawPoint drawPt)
{
    // Zu Hause ist er nicht zu sehen. Verschwindet er beim nächsten Schritt, steht ab jetzt eine andere Figur für ihn
    // da
    if(state_ == State::Resting || (!building_ && !worker_))
        return;
    if(state_ == State::Errand && carries_ && !errand_.wares.empty())
        DrawWalkingCarrier(drawPt, errand_.wares.front(), false);
    // Mit dem Wasser für die Soldaten vom Ufer nach Hause und von dort zu ihnen
    else if(state_ == State::Errand && errand_.deliverTo.isValid() && errand_.isDrinking == isGoingHome_)
        DrawWalkingCarrier(drawPt, GoodType::Water, false);
    else if(GetJobType() == Job::Porter)
        DrawWalkingCarrier(drawPt, std::nullopt, false);
    else
        DrawWalking(drawPt);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Pause

void nofVillager::StartBreak()
{
    RTTR_Assert(worker_ && workplace_ && building_);
    if(workplace_ == building_)
        ArrivedInBuilding();
    else
    {
        target_ = building_->GetPos();
        GoOnByRoad();
    }
}

void nofVillager::StartErrand(civ::Errand errand)
{
    RTTR_Assert(building_ && pos == building_->GetPos());
    errand_ = std::move(errand);
    state_ = State::Errand;
    isGoingHome_ = carries_ = false;
    routePos_ = 0;
    isOnRoads_ = !errand_.isDrinking;
    if(errand_.isDrinking)
    {
        route_ = errand_.waterRoute;
        RTTR_Assert(!route_.empty());
        GoOn();
    } else
    {
        RTTR_Assert(!errand_.wares.empty());
        route_.clear();
        target_ = errand_.source;
        GoOnByRoad();
    }
}

void nofVillager::ArrivedInBuilding()
{
    isOnRoads_ = true;
    route_.clear();
    routePos_ = 0;
    if(state_ == State::ToWork)
    {
        BackAtWork();
        return;
    }
    if(state_ == State::ToHome)
    {
        state_ = State::Resting;
        current_ev =
          GetEvMgr().AddEvent(this, std::max(1u, civ::getActiveContent().GetPopulation()->restGFs), REST_EVENT_ID);
        return;
    }
    if(errand_.isDrinking && errand_.deliverTo.isValid())
    {
        // Vom Ufer zurück, jetzt weiter zu den Soldaten
        errand_.isDrinking = false;
        isGoingHome_ = false;
        target_ = errand_.deliverTo;
        GoOnByRoad();
        return;
    }
    world->GetPlayer(player).GetPopulation().FetcherBack(*this);
    errand_ = civ::Errand();
    carries_ = false;
    if(worker_)
        ChooseNextTask();
    else
    {
        building_ = nullptr;
        Vanish();
    }
}

void nofVillager::ChooseNextTask()
{
    if(building_ && numErrands_ < civ::getActiveContent().GetPopulation()->maxErrands)
    {
        if(auto errand = world->GetPlayer(player).GetPopulation().TakeErrand(*this))
        {
            ++numErrands_;
            StartErrand(std::move(*errand));
            return;
        }
    }
    GoToWork();
}

void nofVillager::GoToWork()
{
    state_ = State::ToWork;
    if(pos == workplace_->GetPos())
    {
        BackAtWork();
        return;
    }
    isOnRoads_ = true;
    route_.clear();
    routePos_ = 0;
    target_ = workplace_->GetPos();
    GoOnByRoad();
}

void nofVillager::BackAtWork()
{
    noFigure& worker = *worker_;
    world->GetPlayer(player).GetPopulation().BreakOver(*this);
    worker_ = nullptr;
    workplace_ = building_ = nullptr;
    Vanish();
    worker.EndBreak();
}

void nofVillager::WorkerGone()
{
    if(building_)
    {
        if(state_ == State::Errand)
        {
            if(!isGoingHome_)
                ReturnWares();
            CancelDelivery();
            world->GetPlayer(player).GetPopulation().FetcherLost(*this);
        }
        world->GetPlayer(player).GetPopulation().BreakOver(*this);
    }
    worker_ = nullptr;
    workplace_ = building_ = nullptr;
    LeaveRest(State::ToHome);
}

void nofVillager::HomeLost()
{
    if(state_ == State::Errand)
    {
        if(!isGoingHome_)
            ReturnWares();
        CancelDelivery();
    }
    building_ = nullptr;
    LeaveRest(State::ToWork);
}

void nofVillager::LeaveRest(const State state)
{
    // Sonst merkt er beim nächsten Schritt, dass sich etwas geändert hat
    if(state_ == State::Resting)
        GetEvMgr().RemoveEvent(current_ev);
    else if(state_ == State::ToWork && !workplace_)
    {
        state_ = state;
        return;
    } else
        return;
    state_ = state;
    current_ev = GetEvMgr().AddEvent(this, 1, LOST_ROAD_EVENT_ID);
}

void nofVillager::Dissolve()
{
    RTTR_Assert(!worker_);
    if(!building_)
        return;
    if(!isGoingHome_)
        ReturnWares();
    CancelDelivery();
    world->GetPlayer(player).GetPopulation().FetcherLost(*this);
    building_ = nullptr;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Laufen

void nofVillager::Walked()
{
    if(!building_ && state_ != State::ToWork)
    {
        if(!worker_)
        {
            Vanish();
            return;
        }
        // Das Zuhause steht nicht mehr: zurück an die Arbeit
        state_ = State::ToWork;
        errand_ = civ::Errand();
        carries_ = false;
        target_ = workplace_->GetPos();
        route_.clear();
        routePos_ = 0;
        if(!isOnRoads_)
        {
            WalkCrossCountry();
            return;
        }
    }
    if(isOnRoads_)
    {
        if(!cur_rs)
            WalkCrossCountry();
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
    if(!IsWalkingToBuilding())
    {
        ++routePos_;
        if(routePos_ == route_.size())
        {
            isGoingHome_ = true;
            current_ev = GetEvMgr().AddEvent(this, std::max(1u, civ::getActiveContent().GetPopulation()->drinkGFs),
                                             DRINK_EVENT_ID);
            return;
        }
    } else
    {
        --routePos_;
        if(routePos_ == 0)
        {
            ArrivedInBuilding();
            return;
        }
    }
    GoOn();
}

void nofVillager::ArrivedByRoad()
{
    if(state_ != State::Errand || isGoingHome_)
    {
        ArrivedInBuilding();
        return;
    }
    civ::Population& population = world->GetPlayer(player).GetPopulation();
    if(errand_.isDelivery)
    {
        population.GarrisonGotWater(errand_.deliverTo, errand_.need);
        errand_.deliverTo = MapPoint::Invalid();
    } else
    {
        // Er nimmt die Waren und gibt die leeren Eimer vom letzten Mal zurück
        population.FetcherTakesWares(*this, errand_.wares);
        carries_ = !errand_.wares.empty();
    }
    isGoingHome_ = true;
    target_ = building_->GetPos();
    route_.clear();
}

void nofVillager::GoOnByRoad()
{
    GamePlayer& owner = world->GetPlayer(player);
    auto* here = world->GetSpecObj<noRoadNode>(pos);
    if(!here)
    {
        WalkCrossCountry();
        return;
    }
    if(pos == target_)
    {
        const bool isAtSource = state_ == State::Errand && !isGoingHome_;
        // Ein Lager oder eine Fahne mit seinen Waren steht noch da. Sonst stimmte der Weg nicht mehr (siehe unten)
        ArrivedByRoad();
        if(!isAtSource)
            return;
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
        if(state_ == State::Errand && !isGoingHome_)
        {
            auto* source = world->GetSpecObj<noRoadNode>(target_);
            isFound = source && source->GetPlayer() == player
                      && (errand_.isDelivery ?
                            source->GetGOT() == GO_Type::NobMilitary :
                            source->GetGOT() == GO_Type::Flag || nobBaseWarehouse::isStorehouseGOT(source->GetGOT()))
                      && findRoute(source);
            if(!isFound)
            {
                ReturnWares();
                CancelDelivery();
                isGoingHome_ = true;
                target_ = building_->GetPos();
                if(pos == target_)
                {
                    ArrivedInBuilding();
                    return;
                }
            }
        }
        if(!isFound && !findRoute(GetTargetBuilding()))
        {
            if(state_ != State::ToHome || pos == workplace_->GetPos())
            {
                WalkCrossCountry();
                return;
            }
            // Keine Straße mehr nach Hause: zurück an die Arbeit
            GoToWork();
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
    if(!errand_.wares.empty())
        world->GetPlayer(player).GetPopulation().FetcherWithoutWares(*this, errand_);
    errand_.wares.clear();
}

void nofVillager::CancelDelivery()
{
    if(errand_.deliverTo.isValid())
        world->GetPlayer(player).GetPopulation().DeliveryLost(errand_.deliverTo, errand_.need);
    errand_.deliverTo = MapPoint::Invalid();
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

void nofVillager::WalkCrossCountry()
{
    cur_rs = nullptr;
    rs_pos = 0;
    if(state_ == State::Errand && !isGoingHome_)
    {
        ReturnWares();
        CancelDelivery();
        isGoingHome_ = true;
    }
    isOnRoads_ = false;
    route_ = {Direction::SouthEast};
    routePos_ = 1;
    const noBaseBuilding& building = *GetTargetBuilding();
    if(pos == building.GetPos())
    {
        ArrivedInBuilding();
        return;
    }
    if(pos != building.GetFlagPos())
    {
        // Ab jetzt gilt der Weg wie beim Trinken: vom Haus zu dieser Stelle, er geht ihn zurück
        std::vector<Direction> way;
        constexpr unsigned MAX_WAY = 400;
        if(!world->FindHumanPath(pos, building.GetFlagPos(), MAX_WAY, false, nullptr, &way))
        {
            GiveUp();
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
    if(id == REST_EVENT_ID)
        ChooseNextTask();
    else if(!building_ && state_ != State::ToWork)
        Walked();
    else if(id == LOST_ROAD_EVENT_ID)
        WalkCrossCountry();
    else
        GoOn();
}

bool nofVillager::CanWalk(const Direction dir) const
{
    const MapPoint next = world->GetNeighbour(pos, dir);
    // Ins Gebäude hinein führt der Weg über die Fahne davor
    if(IsWalkingToBuilding() && routePos_ == 1)
        return next == GetTargetBuilding()->GetPos();
    const PathConditionHuman condition(*world);
    return condition.IsEdgeOk(pos, dir) && condition.IsNodeOk(next);
}

bool nofVillager::FindWayAround()
{
    // Zwischen Fahne und Ufer: An der Tür gibt es nur einen Weg
    MapPoint target = pos;
    const bool isToBuilding = IsWalkingToBuilding();
    if(isToBuilding)
    {
        if(routePos_ <= 1)
            return false;
        target = GetTargetBuilding()->GetFlagPos();
    } else
    {
        for(unsigned i = routePos_; i < route_.size(); ++i)
            target = world->GetNeighbour(target, route_[i]);
    }
    std::vector<Direction> way;
    const unsigned maxWay = std::max<unsigned>(civ::getActiveContent().GetPopulation()->fetchDistance,
                                               static_cast<unsigned>(route_.size()) + 20u);
    if(target == pos || !world->FindHumanPath(pos, target, maxWay, false, nullptr, &way))
        return false;
    if(isToBuilding)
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
    const auto getNext = [this]() { return IsWalkingToBuilding() ? route_[routePos_ - 1u] + 3u : route_[routePos_]; };
    if(!CanWalk(getNext()) && !(FindWayAround() && CanWalk(getNext())))
    {
        GiveUp();
        return;
    }
    StartWalking(getNext());
}

void nofVillager::GiveUp()
{
    if(state_ == State::Errand && building_)
    {
        // Noch auf dem Hinweg: Die Waren liegen noch an ihrem Platz
        if(!isGoingHome_)
            ReturnWares();
        CancelDelivery();
        world->GetPlayer(player).GetPopulation().FetcherLost(*this);
    }
    if(worker_)
        BackAtWork();
    else
    {
        building_ = nullptr;
        Vanish();
    }
}

void nofVillager::Vanish()
{
    cur_rs = nullptr;
    GetEvMgr().AddToKillList(world->RemoveFigure(pos, *this));
}

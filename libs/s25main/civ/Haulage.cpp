// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Haulage.h"
#include "EventManager.h"
#include "FindWhConditions.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <limits>

namespace civ {

namespace {
    /// Einstellen und Entlassen in Arbeitsgebäuden alle so viele GFs
    constexpr unsigned HIRE_INTERVAL = 200;
    /// Dauer eines Gangs zu einer 18 Knoten entfernten Quelle und zurück (Nutzer: Stellen für volle Leistung bei der
    /// gemessenen mittleren Entfernung zum Lager nach 1 Stunde)
    constexpr unsigned REFERENCE_TRIP_GFS = 760;
    constexpr unsigned MAX_PORTERS_IN_WORKSHOP = 3;
    /// So viele Stück einer Ware sind höchstens zugleich auf dem Weg in das Lager beim Abnehmer (Restock)
    constexpr unsigned MAX_RESTOCK_ON_THE_WAY = 6;
    /// Bei so vielen Fahnen prüft ein Lagerträger auf dem Rückweg den genauen Umweg
    constexpr unsigned MAX_FREIGHT_CHECKS = 4;
    /// Ein Träger, der weniger als diesen Teil seiner Zeit unterwegs ist, kann entlassen werden
    constexpr unsigned DISMISS_BUSY_PERCENT = 10;

    bool isWarehouse(const noRoadNode& node) { return nobBaseWarehouse::isStorehouseGOT(node.GetGOT()); }

    std::optional<unsigned> getWalkingLength(GameWorld& world, const noRoadNode& start, const noRoadNode& goal,
                                             const unsigned max = std::numeric_limits<unsigned>::max())
    {
        if(&start == &goal)
            return 0u;
        std::vector<Direction> route;
        unsigned length;
        if(!world.GetRoadPathFinder().FindWalkingRoute(start, goal, route, max, &length))
            return std::nullopt;
        return length;
    }

    /// Die erste Ware ohne Ziel an der Fahne, die eine der gesuchten ist (in deren Reihenfolge)
    Ware* findOwnerless(const noFlag& flag, const std::vector<GoodType>& wares)
    {
        for(const GoodType good : wares)
        {
            for(const auto& ware : flag.GetWares())
            {
                if(ware->IsLostWare() && ConvertShields(ware->type) == ConvertShields(good))
                    return ware.get();
            }
        }
        return nullptr;
    }

    bool isOwnerlessAtFlag(const Ware& ware) { return ware.IsLostWare() && ware.IsWaitingAtFlag(); }
} // namespace

bool usesPorters(const GameWorldBase& world)
{
    return isEnabled(world);
}

unsigned getNumPorterPlaces(const GameWorldBase& world, const BuildingType bld)
{
    if(!usesPorters(world))
        return 0;
    const Content& content = getActiveContent();
    if(const std::optional<unsigned> fixed = content.GetNumPorters(bld))
        return *fixed;
    if(BuildingProperties::IsWareHouse(bld))
        return bld == BuildingType::Headquarters ? 12u : 6u;
    if(!BuildingProperties::IsUsual(bld))
        return 0;
    const BldWorkDescription& workDesc = BLD_WORK_DESC[bld];
    unsigned numRecipes = 1;
    for(const InputSlot& slot : workDesc.inputs)
        numRecipes = std::max<unsigned>(numRecipes, static_cast<unsigned>(slot.recipeAmounts.size()));
    // Hundertstel Waren je Arbeitsschritt, die jemand holen muss: die Gruppe mit den meisten
    unsigned perStep = 0;
    for(unsigned recipe = 0; recipe < numRecipes; ++recipe)
    {
        unsigned sum = 0;
        for(const InputSlot& slot : workDesc.inputs)
        {
            if(!slot.IsUsedBy(recipe) || slot.surplusOnly || slot.fertilizer || slot.breeding || slot.wares.empty())
                continue;
            if(isDistributionActive(world) && getBuildingProducts(world, bld).IsOwnSeed(recipe, slot.wares.front()))
                continue;
            unsigned amount = 0;
            for(unsigned w = 0; w < slot.wares.size(); ++w)
                amount += slot.GetAmount(w, recipe);
            sum += amount / static_cast<unsigned>(slot.wares.size());
        }
        perStep = std::max(perStep, sum);
    }
    const WorkTimes times = content.GetWorkTimes(bld);
    const unsigned stepGFs = std::max(1u, times.work + times.wait + times.waitAfter);
    const unsigned needed = perStep * REFERENCE_TRIP_GFS;
    return std::min(MAX_PORTERS_IN_WORKSHOP, (needed + stepGFs * 100u - 1u) / (stepGFs * 100u));
}

/// Ein Auftrag für Lagerträger
struct Haulage::Job
{
    enum class Kind : uint8_t
    {
        /// Baustelle oder Militärgebäude beliefern
        Deliver,
        /// Ware ohne Ziel einsammeln
        Collect,
        /// In ein anderes Lager bringen
        Transfer
    };
    Ware* ware;
    Kind kind;
    /// Lager, dessen Träger zuständig sind
    nobBaseWarehouse* responsible;
    /// Einsammeln: An der Fahne liegen viele Waren, oder diese wartet schon sehr lange
    bool isUrgent;
    /// So lange ist er überfällig (ohne die Zeit, die eine Ware für Käufer liegen bleibt)
    unsigned overdue;
    bool assigned = false;

    bool operator<(const Job& rhs) const
    {
        if(kind != rhs.kind)
            return kind < rhs.kind;
        if(isUrgent != rhs.isUrgent)
            return isUrgent;
        if(overdue != rhs.overdue)
            return overdue > rhs.overdue;
        return ware->GetObjId() < rhs.ware->GetObjId();
    }
};

unsigned Haulage::GetCapacity(const GamePlayer& player) const
{
    unsigned result = getActiveContent().GetTransport().capacity;
    const TechTree& tree = player.GetGameWorld().GetTechTree();
    for(const auto& [tech, capacity] : tree.GetTransportTechs())
    {
        if(player.GetResearch().IsResearched(tech))
            result = std::max(result, capacity);
    }
    return result;
}

const Haulage::NearestWarehouse* Haulage::GetNearestWarehouse(GamePlayer& player, const noRoadNode& node)
{
    if(nearestVersion_ != networkVersion_)
    {
        nearest_.clear();
        nearestVersion_ = networkVersion_;
        std::vector<const noRoadNode*> starts;
        for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
        {
            starts.push_back(wh);
            nearest_[wh] = {wh, 0};
        }
        player.GetGameWorld().GetRoadPathFinder().Explore(
          starts, getActiveContent().GetTransport().maxDistance, [this](const noRoadNode& cur, const unsigned length) {
              if(cur.prev)
                  nearest_[&cur] = {nearest_[cur.prev].warehouse, length};
              return false;
          });
    }
    const auto it = nearest_.find(&node);
    return it == nearest_.end() ? nullptr : &it->second;
}

nobBaseWarehouse* Haulage::FindWarehouseForWare(GamePlayer& player, const noRoadNode& from, const GoodType good)
{
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    const auto nearest = [&](const auto& condition) { return player.FindWarehouse(from, condition, true, false); };
    const FW::CollectsWare collects(good);
    if(helpers::contains_if(warehouses, [&](const nobBaseWarehouse* wh) { return collects(*wh); }))
    {
        if(nobBaseWarehouse* wh = nearest(collects))
            return wh;
    }
    const FW::AcceptsWareButNoSend accepts(good);
    if(const NearestWarehouse* entry = GetNearestWarehouse(player, from))
    {
        if(entry->warehouse && accepts(*entry->warehouse))
            return entry->warehouse;
    }
    if(nobBaseWarehouse* wh = nearest(accepts))
        return wh;
    return nearest(FW::AcceptsWare(good));
}

nobBaseWarehouse* Haulage::FindCollector(GamePlayer& player, const noRoadNode& flag, const GoodType good)
{
    // Weiter als ein Gang erlaubt: niemand holt sie, bis dort ein Lager steht oder ein Käufer kommt
    if(!GetNearestWarehouse(player, flag))
        return nullptr;
    const bool isTaken = helpers::contains_if(
      player.GetBuildingRegister().GetStorehouses(),
      [accepts = FW::AcceptsWareButNoSend(good)](const nobBaseWarehouse* wh) { return accepts(*wh); });
    if(!isTaken)
        return nullptr;
    nobBaseWarehouse* wh = FindWarehouseForWare(player, flag, good);
    if(!wh || !FW::AcceptsWareButNoSend(good)(*wh))
        return nullptr;
    const NearestWarehouse* entry = GetNearestWarehouse(player, flag);
    if(entry->warehouse != wh
       && !getWalkingLength(player.GetGameWorld(), flag, *wh, getActiveContent().GetTransport().maxDistance))
        return nullptr;
    return wh;
}

noRoadNode* Haulage::FindNextStop(GamePlayer& player, noRoadNode& from, const Ware& ware) const
{
    return ware.GetGoal() ? FindNextStop(player, from, *ware.GetGoal()) : nullptr;
}

noRoadNode* Haulage::FindNextStop(GamePlayer& player, noRoadNode& from, noBaseBuilding& goal) const
{
    if(&goal == &from || !isWarehouse(goal))
        return &goal;
    GameWorld& world = player.GetGameWorld();
    const unsigned maxDistance = getActiveContent().GetTransport().maxDistance;
    // Zu Fuß erreichbar?
    noRoadNode* target = &goal;
    std::optional<unsigned> length = getWalkingLength(world, from, goal);
    if(!length)
    {
        // Nur mit dem Schiff: der Hafen, von dem aus der ganze Weg am kürzesten ist
        unsigned bestCost = std::numeric_limits<unsigned>::max();
        for(nobHarborBuilding* harbor : player.GetBuildingRegister().GetHarbors())
        {
            unsigned shipCost;
            if(harbor == &goal
               || world.FindPathForWareOnRoads(*harbor, goal, &shipCost, nullptr) != RoadPathDirection::Ship)
                continue;
            const auto way = getWalkingLength(world, from, *harbor);
            if(way && *way + shipCost < bestCost)
            {
                bestCost = *way + shipCost;
                target = harbor;
                length = way;
            }
        }
        if(!length)
            return nullptr;
    }
    if(*length <= maxDistance)
        return target;
    // Zu weit für einen Gang: das Lager in Reichweite, das dem Ziel am nächsten ist
    noRoadNode* best = nullptr;
    unsigned bestRest = *length;
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        if(wh == &from || wh == target || !getWalkingLength(world, from, *wh, maxDistance))
            continue;
        const auto rest = getWalkingLength(world, *wh, *target, bestRest);
        if(rest && *rest < bestRest)
        {
            bestRest = *rest;
            best = wh;
        }
    }
    return best;
}

void Haulage::CancelOrder(GamePlayer& player, Ware& ware)
{
    if(ware.IsWaitingInWarehouse())
    {
        auto* wh = static_cast<nobBaseWarehouse*>(ware.GetLocation());
        ware.NotifyGoalAboutLostWare();
        player.RemoveWare(ware);
        Ware* cancelled = &ware;
        wh->CancelWare(cancelled);
    } else
        ware.NotifyGoalAboutLostWare();
}

Ware* Haulage::Order(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                     const WarehouseFilter& filter)
{
    if(!goal.IsConnected())
        return nullptr;
    auto* building = dynamic_cast<nobUsual*>(&goal);
    if(building && !building->HasHandsForOrder())
        return nullptr;
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();

    // Was gibt es überhaupt?
    std::vector<GoodType> inWarehouses, atFlags;
    for(const GoodType good : wares)
    {
        if(good == GoodType::Nothing)
            continue;
        const bool isInStock =
          helpers::contains_if(player.GetBuildingRegister().GetStorehouses(), [&](const nobBaseWarehouse* wh) {
              return wh != &goal && wh->GetNumRealWares(good) > 0 && (!filter || filter(*wh));
          });
        if(isInStock && player.MayTakeFromWarehouses(good, goal))
            inWarehouses.push_back(good);
        if(helpers::contains_if(player.GetWares(), [good](const Ware* ware) {
               return isOwnerlessAtFlag(*ware) && ConvertShields(ware->type) == ConvertShields(good);
           }))
            atFlags.push_back(good);
    }
    if(inWarehouses.empty() && atFlags.empty())
        return nullptr;

    // Wer noch nicht losgegangen ist, nimmt eine weitere Ware nur mit, wenn sie fast auf seinem Weg liegt
    const noRoadNode* const firstStop = building ? building->GetStopOfStartingTrip() : nullptr;
    const auto isOnTheWay = [&](const noRoadNode& node) {
        if(!firstStop || firstStop == &node)
            return true;
        return world.CalcDistance(firstStop->GetPos(), node.GetPos()) <= rules.detour / 2u
               && getWalkingLength(world, *firstStop, node, rules.detour / 2u).has_value();
    };
    // Eine Ware an einer Fahne bringt ein Lagerträger zu Baustellen und Militärgebäuden: Ein Lager muss in Reichweite
    // sein
    GetNearestWarehouse(player, goal);
    nobBaseWarehouse* warehouse = nullptr;
    Ware* ware = nullptr;
    GoodType found = GoodType::Nothing;
    world.GetRoadPathFinder().Explore({&goal}, rules.maxDistance, [&](const noRoadNode& node, unsigned) {
        if(&node == &goal)
            return false;
        if(isWarehouse(node))
        {
            const auto& wh = static_cast<const nobBaseWarehouse&>(node);
            if(filter && !filter(wh))
                return false;
            const auto it = std::find_if(inWarehouses.begin(), inWarehouses.end(),
                                         [&wh](const GoodType good) { return wh.GetNumRealWares(good) > 0; });
            if(it == inWarehouses.end())
                return false;
            found = *it;
            warehouse = const_cast<nobBaseWarehouse*>(&wh);
            return true;
        }
        if(node.GetGOT() != GO_Type::Flag || atFlags.empty() || (!building && nearest_.count(&node) == 0))
            return false;
        ware = findOwnerless(static_cast<const noFlag&>(node), atFlags);
        return ware != nullptr;
    });
    if(!warehouse && !ware)
    {
        Restock(player, inWarehouses, goal, filter);
        return nullptr;
    }
    const noRoadNode& source = warehouse ? static_cast<const noRoadNode&>(*warehouse) : *ware->GetLocation();
    if(!isOnTheWay(source))
        return nullptr;
    // Wer geht, steht fest, bevor die Ware als bestellt zählt: Danach fehlt dem Gebäude nichts mehr
    nofPorter* const hauler = building ? &building->ChooseHauler(source) : nullptr;
    if(warehouse)
        ware = warehouse->OrderWare(found, goal);
    else
        ware->SetGoal(&goal);
    RTTR_Assert(ware);
    if(hauler)
        hauler->Assign(*ware);
    return ware;
}

void Haulage::Restock(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                      const WarehouseFilter& filter)
{
    const NearestWarehouse* nearest = GetNearestWarehouse(player, *goal.GetFlag());
    if(!nearest || !nearest->warehouse)
        return;
    nobBaseWarehouse& wh = *nearest->warehouse;
    for(const GoodType good : wares)
    {
        if(&wh == &goal || !FW::AcceptsWareButNoSend(good)(wh) || wh.GetNumRealWares(good) > 0
           || wh.CountWaresOnTheWay(good) >= MAX_RESTOCK_ON_THE_WAY)
            continue;
        const WarehouseFilter hasGood = [&](const nobBaseWarehouse& other) {
            return &other != &wh && other.GetNumRealWares(good) > 0 && (!filter || filter(other));
        };
        nobBaseWarehouse* source = player.FindWarehouse(wh, hasGood, false, true);
        if(source && FindNextStop(player, *source, wh))
        {
            source->OrderWare(good, wh);
            return;
        }
    }
}

std::vector<Haulage::Job> Haulage::FindJobs(GamePlayer& player)
{
    const TransportRules& rules = getActiveContent().GetTransport();
    std::vector<Job> jobs;
    for(Ware* ware : player.GetWares())
    {
        if(ware->GetHauler() || (!ware->IsWaitingAtFlag() && !ware->IsWaitingInWarehouse()))
            continue;
        const unsigned waited = ware->GetWaitingGFs();
        noBaseBuilding* goal = ware->GetGoal();
        if(!goal)
        {
            if(!ware->IsWaitingAtFlag() || waited < rules.collectDelay)
                continue;
            const auto& flag = static_cast<const noFlag&>(*ware->GetLocation());
            if(nobBaseWarehouse* wh = FindCollector(player, flag, ware->type))
            {
                // Wer sehr lange wartet, kommt so früh dran wie die Waren an vollen Fahnen, sonst blieben einzelne
                // Waren an abgelegenen Fahnen für immer liegen
                const unsigned overdue = waited - rules.collectDelay;
                const bool isUrgent = flag.GetNumWares() >= rules.fullFlag || overdue >= 2u * rules.assistDelay;
                jobs.push_back({ware, Job::Kind::Collect, wh, isUrgent, overdue});
            }
            continue;
        }
        nobBaseWarehouse* responsible;
        if(ware->IsWaitingInWarehouse())
            responsible = static_cast<nobBaseWarehouse*>(ware->GetLocation());
        else
        {
            const NearestWarehouse* nearest = GetNearestWarehouse(player, *ware->GetLocation());
            responsible = nearest ? nearest->warehouse : nullptr;
        }
        if(!responsible)
        {
            // Kein Lager mehr in Reichweite der Fahne: Das Ziel bestellt neu
            CancelOrder(player, *ware);
        } else
        {
            jobs.push_back(
              {ware, isWarehouse(*goal) ? Job::Kind::Transfer : Job::Kind::Deliver, responsible, false, waited});
        }
    }
    std::sort(jobs.begin(), jobs.end());
    return jobs;
}

void Haulage::Give(nofPorter& porter, Job& job)
{
    if(!job.ware->GetGoal())
        job.ware->SetGoal(job.responsible);
    porter.Assign(*job.ware);
    job.assigned = true;
}

void Haulage::FillUp(GamePlayer& player, nofPorter& porter, const Job& first, std::vector<Job>& jobs) const
{
    if(!porter.CanTakeMore())
        return;
    GameWorld& world = player.GetGameWorld();
    const unsigned maxLength = getActiveContent().GetTransport().detour / 2u;
    const auto isNear = [&](const noRoadNode& lhs, const noRoadNode& rhs) {
        return &lhs == &rhs
               || (world.CalcDistance(lhs.GetPos(), rhs.GetPos()) <= maxLength
                   && getWalkingLength(world, lhs, rhs, maxLength).has_value());
    };
    // Erst genau derselbe Weg, dann ein Umweg von höchstens zweimal der Entfernung zwischen den Orten
    for(const bool exact : {true, false})
    {
        for(Job& job : jobs)
        {
            if(!porter.CanTakeMore())
                return;
            if(job.assigned || (job.kind == Job::Kind::Collect) != (first.kind == Job::Kind::Collect))
                continue;
            const noRoadNode& from = *job.ware->GetLocation();
            const noRoadNode& firstFrom = *first.ware->GetLocation();
            if(first.kind == Job::Kind::Collect)
            {
                if(job.responsible != first.responsible || (exact ? &from != &firstFrom : !isNear(from, firstFrom)))
                    continue;
            } else if(&from != &firstFrom
                      || (exact ? job.ware->GetGoal() != first.ware->GetGoal() :
                                  !isNear(*job.ware->GetGoal(), *first.ware->GetGoal())))
                continue;
            Give(porter, job);
        }
    }
}

void Haulage::AssignJobs(GamePlayer& player, std::vector<Job>& jobs)
{
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();
    const unsigned gf = world.GetEvMgr().GetCurrentGF();
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    // Lager, deren Träger alle beschäftigt sind, in der Reihenfolge ihres längsten Auftrags
    std::vector<std::pair<nobBaseWarehouse*, unsigned>> busy;
    for(Job& job : jobs)
    {
        if(job.assigned)
            continue;
        PorterCrew& crew = *job.responsible->GetPorterCrew();
        nofPorter* porter = crew.FindFree();
        if(!porter && job.overdue >= rules.assistDelay)
        {
            // Träger eines anderen Lagers helfen aus, der nächste zuerst
            unsigned bestLength = rules.maxDistance + 1u;
            for(nobBaseWarehouse* wh : warehouses)
            {
                nofPorter* free = wh == job.responsible ? nullptr : wh->GetPorterCrew()->FindFree();
                if(!free || world.CalcDistance(wh->GetPos(), job.ware->GetLocation()->GetPos()) >= bestLength)
                    continue;
                const auto length = getWalkingLength(world, *wh, *job.ware->GetLocation(), bestLength - 1u);
                if(length && *length < bestLength)
                {
                    bestLength = *length;
                    porter = free;
                }
            }
        }
        if(porter)
        {
            crew.AddWait(job.overdue, gf);
            Give(*porter, job);
            FillUp(player, *porter, job, jobs);
        } else if(!helpers::contains_if(busy, [&job](const auto& entry) { return entry.first == job.responsible; }))
            busy.emplace_back(job.responsible, job.overdue);
    }
    waiting_.clear();
    for(const Job& job : jobs)
    {
        if(job.assigned)
            continue;
        WaitingJobs& waiting = waiting_[job.responsible];
        ++waiting.num;
        waiting.longest = std::max(waiting.longest, job.overdue);
    }
    // Wer noch gar keinen Träger hat, stellt sofort einen ein. Sonst, wenn ein Auftrag lange wartet
    for(const auto& [wh, overdue] : busy)
    {
        PorterCrew& crew = *wh->GetPorterCrew();
        const bool isFirst = crew.GetNumHired() == 0;
        if(crew.GetNumHired() >= getNumPorterPlaces(world, wh->GetBuildingType())
           || (!isFirst && (overdue < rules.hireDelay || gf - crew.GetLastHireGF() < HIRE_INTERVAL)))
            continue;
        if(Hire(player, *wh))
            crew.SetLastHireGF(gf);
    }
}

Haulage::WaitingJobs Haulage::GetWaitingJobs(const nobBaseWarehouse& warehouse) const
{
    const auto it = waiting_.find(&warehouse);
    return it == waiting_.end() ? WaitingJobs() : it->second;
}

bool Haulage::Hire(GamePlayer& player, noBaseBuilding& employer)
{
    nobBaseWarehouse* wh = player.FindWarehouse(employer, FW::HasFigure(::Job::Helper, false), false, false);
    if(!wh)
        return false;
    if(wh == &employer)
        wh->HireOwnPorter();
    else
        wh->OrderJob(::Job::Porter, employer, true);
    return true;
}

void Haulage::HireForBuildings(GamePlayer& player)
{
    GameWorld& world = player.GetGameWorld();
    const unsigned lossLimit = getActiveContent().GetTransport().lossLimit;
    std::vector<std::pair<unsigned, nobUsual*>> candidates;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        const auto& buildings = player.GetBuildingRegister().GetBuildings(bld);
        const unsigned places = buildings.empty() ? 0u : getNumPorterPlaces(world, bld);
        if(places == 0)
            continue;
        for(nobUsual* building : buildings)
        {
            const unsigned loss = building->GetFetchLoss();
            if(loss >= lossLimit && building->GetPorterCrew()->GetNumHired() < places && building->HasWorker())
                candidates.emplace_back(loss, building);
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });
    for(const auto& candidate : candidates)
    {
        if(Hire(player, *candidate.second))
            candidate.second->ResetFetchLoss();
    }
}

void Haulage::DismissIfNeeded(GamePlayer& player)
{
    if(!player.IsAnyJobWanted())
        return;
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    if(helpers::contains_if(warehouses,
                            [](const nobBaseWarehouse* wh) { return wh->GetNumRealFigures(::Job::Helper) > 0; }))
        return;
    nofPorter* laziest = nullptr;
    unsigned lowest = DISMISS_BUSY_PERCENT;
    const auto check = [&](const PorterCrew& crew) {
        for(nofPorter* porter : crew.GetPorters())
        {
            if(porter->IsFree() && porter->IsMeasured() && porter->GetBusyPercent() < lowest)
            {
                laziest = porter;
                lowest = porter->GetBusyPercent();
            }
        }
    };
    for(nobBaseWarehouse* wh : warehouses)
        check(*wh->GetPorterCrew());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
            check(*building->GetPorterCrew());
    }
    if(laziest)
        laziest->Dismiss();
}

void Haulage::Run(GamePlayer& player, const unsigned gf)
{
    if(gf < nextRunGF_)
        return;
    nextRunGF_ = gf + INTERVAL;
    std::vector<Job> jobs = FindJobs(player);
    AssignJobs(player, jobs);
    if(gf >= nextHireGF_)
    {
        nextHireGF_ = gf + HIRE_INTERVAL;
        HireForBuildings(player);
        DismissIfNeeded(player);
    }
}

void Haulage::TakeOwnProducts(GamePlayer& player, nofPorter& porter)
{
    auto* building = dynamic_cast<nobUsual*>(porter.GetWorkplace());
    if(!building)
        return;
    // Nur, wenn er geradewegs in ein Lager geht: Dort legt er die Produkte ab, bevor er die Waren aufnimmt
    const noRoadNode* target = porter.GetPlanned().front()->GetLocation();
    if(!isWarehouse(*target) || helpers::contains_if(porter.GetPlanned(), [target](const Ware* ware) {
           return ware->GetLocation() != target;
       }))
        return;
    auto* wh = const_cast<nobBaseWarehouse*>(static_cast<const nobBaseWarehouse*>(target));
    std::vector<Ware*> products;
    for(const auto& ware : building->GetFlag()->GetWares())
    {
        // Was das Gebäude selbst braucht (eigenes Saatgut), bleibt liegen
        if(products.size() < GetCapacity(player) && ware->IsLostWare() && FW::AcceptsWareButNoSend(ware->type)(*wh)
           && building->FindInputFor(ware->type) < 0)
            products.push_back(ware.get());
    }
    for(Ware* ware : products)
        ware->SetGoal(wh);
    porter.PlanBefore(products);
}

void Haulage::TakeReturnFreight(GamePlayer& player, nofPorter& porter, noRoadNode& here)
{
    noBaseBuilding* home = porter.GetWorkplace();
    if(!home || !isWarehouse(*home))
        return;
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();
    auto& wh = static_cast<nobBaseWarehouse&>(*home);
    const auto takes = [&](const Ware& ware) {
        return isOwnerlessAtFlag(ware) && !ware.GetHauler() && ware.GetWaitingGFs() >= rules.collectDelay
               && FW::AcceptsWareButNoSend(ware.type)(wh);
    };
    std::optional<unsigned> direct;
    // Fahnen, nach der Entfernung durch die Luft auf dem Weg: die mit dem kleinsten Umweg zuerst
    std::vector<std::pair<unsigned, noFlag*>> flags;
    for(const Ware* ware : player.GetWares())
    {
        if(!takes(*ware))
            continue;
        auto* flag = static_cast<noFlag*>(const_cast<noRoadNode*>(ware->GetLocation()));
        if(helpers::contains_if(flags, [flag](const auto& entry) { return entry.second == flag; }))
            continue;
        if(!direct)
        {
            direct = getWalkingLength(world, here, wh);
            if(!direct)
                return;
        }
        const unsigned air =
          world.CalcDistance(here.GetPos(), flag->GetPos()) + world.CalcDistance(flag->GetPos(), wh.GetPos());
        if(air <= *direct + rules.detour)
            flags.emplace_back(air, flag);
    }
    std::stable_sort(flags.begin(), flags.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    if(flags.size() > MAX_FREIGHT_CHECKS)
        flags.resize(MAX_FREIGHT_CHECKS);
    for(const auto& [air, flag] : flags)
    {
        const auto toFlag = getWalkingLength(world, here, *flag, *direct + rules.detour);
        if(!toFlag)
            continue;
        const auto toHome = getWalkingLength(world, *flag, wh, *direct + rules.detour - *toFlag);
        if(!toHome)
            continue;
        std::vector<Ware*> freight;
        for(const auto& ware : flag->GetWares())
        {
            if(freight.size() < GetCapacity(player) && takes(*ware))
                freight.push_back(ware.get());
        }
        for(Ware* ware : freight)
            ware->SetGoal(&wh);
        porter.PlanBefore(freight);
        return;
    }
}

void Haulage::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedInt(networkVersion_);
    sgd.PushUnsignedInt(nextRunGF_);
    sgd.PushUnsignedInt(nextHireGF_);
}

void Haulage::Deserialize(SerializedGameData& sgd)
{
    networkVersion_ = sgd.PopUnsignedInt();
    nextRunGF_ = sgd.PopUnsignedInt();
    nextHireGF_ = sgd.PopUnsignedInt();
}

} // namespace civ

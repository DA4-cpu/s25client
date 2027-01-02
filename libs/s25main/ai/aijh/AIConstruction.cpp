// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AIConstruction.h"
#include "BuildingPlanner.h"
#include "GlobalGameSettings.h"
#include "Jobs.h"
#include "Point.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "ai/AIInterface.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/random.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/Inventory.h"
#include "gameTypes/JobTypes.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "s25util/warningSuppression.h"
#include <boost/range/adaptor/reversed.hpp>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <list>
#include <optional>

namespace AIJH {

namespace {
    /// Expansion: At most this many military building sites at the same time (incl. just ordered ones)
    constexpr unsigned MAX_MILITARY_SITES = 20;
    /// Expansion: Soldiers that must be in the warehouses for each military building site (incl. the new one)
    constexpr unsigned MIN_SOLDIERS_PER_MILITARY_SITE = 1;
    /// Buildings that are handled before all others. If material is short, it is kept free for them
    constexpr std::array<BuildingType, 9> IMPORTANT_BUILDINGS = {
      BuildingType::Armory,   BuildingType::Metalworks, BuildingType::Ironsmelter, BuildingType::Mint,
      BuildingType::CoalMine, BuildingType::IronMine,   BuildingType::GoldMine,    BuildingType::Sawmill,
      BuildingType::Brewery};
    /// Near the border: Within this distance (in nodes) of a land border the AI only builds military buildings and the
    /// buildings allowed there (civ::Content::IsAINearBorder: woodcutter, quarry, fishery, mines, harbor, catapult;
    /// civilization mode: aiNearBorder in workshops.lua), so the space stays free for the next military buildings. A
    /// border counts only if there is land behind it within the same distance (see AIInterface::IsLandBorder)
    constexpr unsigned BORDER_RESERVE_RADIUS = 4;
    /// Eine neue Straße darf höchstens so viele Knoten hintereinander haben, auf denen keine Fahne stehen kann
    constexpr unsigned MAX_PART_WITHOUT_FLAG = 2;
} // namespace

AIConstruction::AIConstruction(AIPlayerJH& aijh)
    : aijh(aijh), aii(aijh.GetInterface()), bldPlanner(aijh.GetBldPlanner())
{
    std::fill(constructionorders.begin(), constructionorders.end(), 0u);
}

AIConstruction::~AIConstruction() = default;

void AIConstruction::AddBuildJob(std::unique_ptr<BuildJob> job, bool front)
{
    // E.g. not yet researched in the civilization mode
    if(!aii.CanBuildBuildingtype(job->GetType()))
        return;
    // Werften für Schiffe nur an einem Hafenplatz. Der Planer baut Werften für Boote, sie stehen überall
    if(job->GetType() == BuildingType::Shipyard && !job->IsFromPlanner()
       && aijh.IsInvalidShipyardPosition(job->GetAround()))
        return;
    if(BuildingProperties::IsMilitary(
         job->GetType())) // non military buildings can only be added once to the contruction que for every location
    {
        // Slower expansion: No new military jobs while the limit is reached (they are planned again regularly)
        if(!CanStartMilitarySite())
            return;
        if(front)
            buildJobs.push_front(std::move(job));
        else
            buildJobs.push_back(std::move(job));
    } else // check if the buildjob is already in list and if so dont add it again
    {
        bool alreadyinlist = false;
        for(auto& buildJob : buildJobs)
        {
            if(buildJob->GetType() == job->GetType() && buildJob->GetAround() == job->GetAround())
            {
                alreadyinlist = true;
                break;
            }
        }
        if(!alreadyinlist)
        {
            if(front)
                buildJobs.push_front(std::move(job));
            else
                buildJobs.push_back(std::move(job));
        }
    }
}

/*void AIConstruction::AddJob(BuildJob* job, bool front)
{
    if (front)
        buildJobs.push_front(job);
    else
        buildJobs.push_back(job);

}*/

void AIConstruction::ExecuteJobs(unsigned limit)
{
    // Important buildings first (stable: otherwise keep the order). Material they wait for is kept free for them
    reservedFor.clear();
    std::stable_partition(buildJobs.begin(), buildJobs.end(), [](const std::unique_ptr<BuildJob>& job) {
        return AIConstruction::IsImportantBuilding(job->GetType());
    });
    //limit = std::min<unsigned>(limit, 10); // limit to 10 jobs per tick
    unsigned i = 0; // count up to limit
    unsigned initconjobs = std::min<unsigned>(connectJobs.size(), 5);
    unsigned initbuildjobs = std::min<unsigned>(buildJobs.size(), 5);
    for(; i < limit && !connectJobs.empty() && i < initconjobs;
        i++) // go through list, until limit is reached or list empty or when every entry has been checked
    {
        auto job = std::move(connectJobs.front());
        connectJobs.pop_front();
        job->ExecuteJob();
        if(job->GetState() != JobState::Finished
           && job->GetState() != JobState::Failed) // couldnt do job? -> move to back of list
        {
            connectJobs.push_back(std::move(job));
        }
    }
    for(; i < limit && !buildJobs.empty() && i < (initconjobs + initbuildjobs); i++)
    {
        auto job = GetBuildJob();
        job->ExecuteJob();
        if(job->GetState() != JobState::Finished
           && job->GetState() != JobState::Failed) // couldnt do job? -> move to back of list
        {
            buildJobs.push_back(std::move(job));
        }
    }
}

void AIConstruction::SetFlagsAlongRoad(const noRoadNode& roadNode, Direction dir)
{
    // does the roadsegment still exist?
    const RoadSegment& roadSeg = *roadNode.GetRoute(dir);
    bool isBwdDir = roadSeg.GetNodeID(roadNode);
    MapPoint curPos = roadNode.GetPos();
    // Skip first
    curPos = aii.gwb.GetNeighbour(curPos, roadSeg.GetDir(isBwdDir, 0));
    // Start after getting first neighbor (min distance == 2)
    // and skip last 2 points (min distance and last is flag)
    for(unsigned i = 1; i + 2 < roadSeg.GetLength(); ++i)
    {
        curPos = aii.gwb.GetNeighbour(curPos, roadSeg.GetDir(isBwdDir, i));
        aii.SetFlag(curPos);
        constructionlocations.push_back(curPos);
    }
}

std::unique_ptr<BuildJob> AIConstruction::GetBuildJob()
{
    if(buildJobs.empty())
        return nullptr;

    std::unique_ptr<BuildJob> job = std::move(buildJobs.front());
    buildJobs.pop_front();
    return job;
}

void AIConstruction::AddConnectFlagJob(const noFlag* flag)
{
    // already in list?
    for(auto& connectJob : connectJobs)
    {
        if(connectJob->getFlag() == flag->GetPos())
            return;
    }
    // add to list
    connectJobs.push_back(std::make_unique<ConnectJob>(aijh, flag->GetPos()));
}

bool AIConstruction::CanStillConstructHere(const MapPoint pt) const
{
    for(const auto& constructionlocation : constructionlocations)
    {
        if(aii.gwb.CalcDistance(pt, constructionlocation) < 12)
            return false;
    }
    return true;
}

void AIConstruction::ConstructionOrdered(const BuildJob& job)
{
    RTTR_Assert(job.GetTarget().isValid());
    // add new construction area to the list of active orders in the current nwf
    constructionlocations.push_back(job.GetTarget());
    constructionorders[job.GetType()]++;
    BuildingSiteOrdered(job.GetTarget(), job.GetType());
}

void AIConstruction::BuildingSiteOrdered(const MapPoint pt, const BuildingType type)
{
    pendingSites.push_back(PendingSite{pt, type, 0});
}

bool AIConstruction::IsImportantBuilding(const BuildingType type)
{
    return helpers::contains(IMPORTANT_BUILDINGS, type);
}

bool AIConstruction::IsAllowedNearBorder(const BuildingType type)
{
    // Military buildings, the built-in ones of the original list (civ::Content, civilization mode: aiNearBorder of
    // rttr:SetBuilding) and workshops with aiNearBorder = true
    return civ::getActiveContent().IsAINearBorder(type);
}

unsigned AIConstruction::GetBorderReserve(const BuildingType type)
{
    return IsAllowedNearBorder(type) ? 0u : BORDER_RESERVE_RADIUS;
}

unsigned AIConstruction::GetMaxMilitarySites()
{
    return MAX_MILITARY_SITES;
}

unsigned AIConstruction::GetMinSoldiersPerMilitarySite()
{
    return MIN_SOLDIERS_PER_MILITARY_SITE;
}

BuildingCosts getMaterialOrder(const BuildingType type)
{
    BuildingCosts result = BUILDING_COSTS[type];
    const auto numOthers = [&](const unsigned entry, const GoodType good) {
        unsigned num = 0;
        for(unsigned i = 0; i < result.size(); ++i)
        {
            if(i != entry && helpers::contains(result[i].wares, good))
                ++num;
        }
        return num;
    };
    for(unsigned i = 0; i < result.size(); ++i)
    {
        std::vector<std::pair<unsigned, GoodType>> wares;
        for(const GoodType good : result[i].wares)
            wares.emplace_back(numOthers(i, good), good);
        std::stable_sort(wares.begin(), wares.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
        for(unsigned j = 0; j < wares.size(); ++j)
            result[i].wares[j] = wares[j].second;
    }
    return result;
}

std::vector<unsigned> getEntryOrder(const BuildingCosts& costs)
{
    std::vector<unsigned> result(costs.size());
    for(unsigned i = 0; i < result.size(); ++i)
        result[i] = i;
    std::stable_sort(result.begin(), result.end(), [&](const unsigned lhs, const unsigned rhs) {
        return costs[lhs].wares.size() < costs[rhs].wares.size();
    });
    return result;
}

namespace {
    /// Take `amount` wares of the construction material from the free material, the first matching wares first. If
    /// there are not enough, the rest is taken from the first ware (negative) and false is returned
    bool takeMaterial(ConstructionMaterial& free, const CostEntry& entry, int amount)
    {
        for(const GoodType good : entry.wares)
        {
            if(amount <= 0)
                break;
            const int taken = std::min(std::max(free[good], 0), amount);
            free[good] -= taken;
            amount -= taken;
        }
        if(amount <= 0)
            return true;
        free[entry.wares.front()] -= amount;
        return false;
    }

    /// Take all construction material of the building type. False if there is not enough
    bool takeMaterial(ConstructionMaterial& free, const BuildingType type)
    {
        bool enough = true;
        const BuildingCosts costs = getMaterialOrder(type);
        for(const unsigned i : getEntryOrder(costs))
            enough &= takeMaterial(free, costs[i], costs[i].amount);
        return enough;
    }
} // namespace

ConstructionMaterial AIConstruction::GetFreeConstructionMaterial() const
{
    ConstructionMaterial result{};
    // Real stock (not the displayed one): Wares ordered by building sites already left it
    for(const nobBaseWarehouse* wh : aii.GetStorehouses())
    {
        for(const auto good : helpers::enumRange<GoodType>())
            result[good] += static_cast<int>(wh->GetNumRealWares(good));
    }
    // Waren ohne Ziel an einer Fahne bekommt eine Baustelle genauso (civ::Haulage, GamePlayer::OrderLostWare). Sind
    // alle Lager voll, liegt neues Baumaterial nur dort. Zählte es nicht, käme nie Material für das Lagerhaus zusammen,
    // das Platz schaffen soll
    for(const Ware* ware : aijh.player.GetWares())
    {
        if(ware->IsLostWare() && ware->IsWaitingAtFlag() && ware->type != GoodType::Nothing)
            ++result[ware->type];
    }
    // What existing building sites still need: costs minus used, lying at the site and on the way
    for(const noBuildingSite* site : aii.GetBuildingSites())
    {
        const BuildingCosts costs = getMaterialOrder(site->GetBuildingType());
        const auto& materials = site->GetMaterials();
        for(const unsigned i : getEntryOrder(costs))
        {
            if(i >= materials.size())
                continue;
            const int have =
              materials[i].used + static_cast<int>(materials[i].delivered.size() + materials[i].ordered.size());
            if(costs[i].amount > have)
                takeMaterial(result, costs[i], costs[i].amount - have);
        }
    }
    // Just ordered sites (not yet existing) need everything
    for(const PendingSite& site : pendingSites)
    {
        if(HasSiteAt(site.pos))
            continue;
        takeMaterial(result, site.type);
    }
    return result;
}

bool AIConstruction::HasMaterialFor(const BuildingType type) const
{
    ConstructionMaterial free = GetFreeConstructionMaterial();
    for(const auto good : helpers::enumRange<GoodType>())
        free[good] -= plannerReservation_[good];
    if(!IsImportantBuilding(type))
    {
        for(const BuildingType reserved : reservedFor)
            takeMaterial(free, reserved);
    }
    return takeMaterial(free, type);
}

void AIConstruction::ReserveMaterialFor(const BuildingType type)
{
    reservedFor.push_back(type);
}

unsigned AIConstruction::GetNumMilitarySitesInProgress() const
{
    unsigned result = 0;
    for(const noBuildingSite* site : aii.GetBuildingSites())
    {
        if(BuildingProperties::IsMilitary(site->GetBuildingType()))
            ++result;
    }
    for(const PendingSite& site : pendingSites)
    {
        if(BuildingProperties::IsMilitary(site.type) && !HasSiteAt(site.pos))
            ++result;
    }
    return result;
}

bool AIConstruction::HasSoldiersForMilitarySite() const
{
    unsigned numSoldiers = 0;
    for(const nobBaseWarehouse* wh : aii.GetStorehouses())
        numSoldiers += wh->GetNumSoldiers();
    return numSoldiers >= MIN_SOLDIERS_PER_MILITARY_SITE * (GetNumMilitarySitesInProgress() + 1);
}

bool AIConstruction::CanStartMilitarySite() const
{
    return GetNumMilitarySitesInProgress() < MAX_MILITARY_SITES && HasSoldiersForMilitarySite();
}

bool AIConstruction::HasSiteAt(const MapPoint pt) const
{
    const auto got = aii.gwb.GetNO(pt)->GetGOT();
    return got == GO_Type::Buildingsite || aii.gwb.GetNO(pt)->GetType() == NodalObjectType::Building;
}

bool AIConstruction::IsSitePending(const MapPoint pt) const
{
    return helpers::contains_if(pendingSites, [pt](const PendingSite& site) { return site.pos == pt; });
}

std::vector<MapPoint> AIConstruction::GetPendingSitePositions() const
{
    std::vector<MapPoint> result;
    result.reserve(pendingSites.size());
    for(const PendingSite& site : pendingSites)
        result.push_back(site.pos);
    return result;
}

unsigned AIConstruction::GetNumPendingSites(const BuildingType type) const
{
    return static_cast<unsigned>(
      std::count_if(pendingSites.begin(), pendingSites.end(),
                    [this, type](const PendingSite& site) { return site.type == type && !HasSiteAt(site.pos); }));
}

void AIConstruction::ConstructionsExecuted()
{
    constructionlocations.clear();
    std::fill(constructionorders.begin(), constructionorders.end(), 0u);
    // Orders become building sites with a delay of up to 2 NWFs. Forget them once the site exists (then it is counted
    // via GetBuildingSites) or if it never appeared (command failed, e.g. the place was taken meanwhile)
    static constexpr unsigned MAX_PENDING_SITE_AGE = 4;
    for(PendingSite& site : pendingSites)
        ++site.age;
    helpers::erase_if(
      pendingSites, [this](const PendingSite& site) { return site.age > MAX_PENDING_SITE_AGE || HasSiteAt(site.pos); });
}

namespace {
    struct Point2FlagAI
    {
        const GameWorldBase& world_;
        Point2FlagAI(const GameWorldBase& world) : world_(world) {}
        const noFlag* operator()(const MapPoint pt, unsigned /*r*/) const { return world_.GetSpecObj<noFlag>(pt); }
    };

    struct IsValidFlag
    {
        const unsigned playerId_;
        IsValidFlag(const unsigned playerId) : playerId_(playerId) {}
        bool operator()(const noFlag* const flag) const { return flag && flag->GetPlayer() == playerId_; }
    };
} // namespace

std::vector<const noFlag*> AIConstruction::FindFlags(const MapPoint pt, unsigned short radius) const
{
    std::vector<const noFlag*> flags =
      aii.gwb.GetPointsInRadius<30>(pt, radius, Point2FlagAI(aii.gwb), IsValidFlag(aii.GetPlayerId()));
    // When the radius is at least half the size of the map then we may have duplicates that need to be removed
    if(radius >= std::min(aii.gwb.GetSize().x, aii.gwb.GetSize().y))
    {
        helpers::makeUniqueStable(flags);
        // If at this pos is a flag, then it might be included due to wrapping.
        // This is wrong and needs to be removed
        const auto* flag = aii.gwb.GetSpecObj<noFlag>(pt);
        if(flag)
        {
            auto it = helpers::find(flags, flag);
            if(it != flags.end())
                flags.erase(it);
        }
    }

    // TODO Performance Killer!
    /*
    if (radius > 10)
    {
        list<nobBaseMilitary*> military;
        gwb->LookForMilitaryBuildings(military, pt, 2);
        for(const nobBaseMilitary* milBld: military)
        {
            unsigned distance = gwb->CalcDistance(milBld->GetPos(), pt);
            if (distance < radius && milBld->GetPlayer() == player->getPlayerId())
            {
                FindFlags(flags, milBld->GetPos(), 10, pt, radius, false);
            }
        }
    }
    */
    return flags;
}

bool AIConstruction::MilitaryBuildingWantsRoad(const nobMilitary& milbld)
{
    if(milbld.GetFrontierDistance() != FrontierDistance::Far) // close to front or harbor? connect!
        return true;
    if(!aijh.UpgradeBldPos.isValid()) // no upgrade bld on last update -> connect all that want to connect
        return true;
    if(aijh.UpgradeBldPos
       == milbld.GetPos()) // upgrade bld should have road already but just in case it doesnt -> get a road asap
        return true;
    // TODO: This probably does not do what is wanted...
    const auto bldIdx = helpers::indexOf(aii.GetMilitaryBuildings(), &milbld);
    return bldIdx
           > static_cast<int>(aii.GetMilitaryBuildings().size() - aijh.GetNumPlannedConnectedInlandMilitaryBlds());
}

bool AIConstruction::ConnectFlagToRoadSytem(const noFlag* flag, std::vector<Direction>& route,
                                            unsigned maxSearchRadius /*= 14*/)
{
    // TODO: die methode kann  ganz schön böse Laufzeiten bekommen... Optimieren?

    // Radius in dem nach würdigen Fahnen gesucht wird
    // const unsigned short maxSearchRadius = 10;

    // flag of a military building? -> check if we really want to connect this right now
    const MapPoint bldPos = aii.gwb.GetNeighbour(flag->GetPos(), Direction::NorthWest);
    if(const auto* milBld = aii.gwb.GetSpecObj<const nobMilitary>(bldPos))
    {
        if(!MilitaryBuildingWantsRoad(*milBld))
            return false;
    }
    // Ziel, das möglichst schnell erreichbar sein soll
    // noFlag *targetFlag = gwb->GetSpecObj<nobHQ>(player->hqPos)->GetFlag();
    noFlag* targetFlag = FindTargetStoreHouseFlag(flag->GetPos());

    // Falls kein Lager mehr vorhanden ist, brauchen wir auch keinen Weg suchen
    if(!targetFlag)
        return false;

    // Flaggen in der Umgebung holen
    std::vector<const noFlag*> flags = FindFlags(flag->GetPos(), maxSearchRadius);

#ifdef DEBUG_AI
    std::cout << "FindFlagsNum: " << flags.size() << std::endl;
#endif

    const noFlag* shortest = nullptr;
    unsigned shortestLength = 99999;
    std::vector<Direction> tmpRoute;

    // Zuerst nur Fahnen ohne Militärgebäude. Erst wenn es dort keinen Anschluss gibt, auch die der Militärgebäude: An
    // der Grenze ist das oft die letzte Fahne der Straße, dahinter liegt nur neues Land. Vorher waren sie immer
    // ausgeschlossen, und die Baustelle wurde wieder abgerissen (F-124). Straßen zu einem Militärgebäude baut die KI
    // nicht ab, solange es steht (AIPlayerJH::RemoveUnusedRoad)
    for(const bool atMilitary : {false, true})
    {
        // Jede Flagge testen...
        for(const noFlag* curFlag : flags)
        {
            if(IsFlagOfMilitaryBuilding(*curFlag) != atMilitary)
                continue;
            tmpRoute.clear();
            unsigned length;
            // Gibts überhaupt einen Pfad zu dieser Flagge
            if(!aii.FindFreePathForNewRoad(flag->GetPos(), curFlag->GetPos(), &tmpRoute, &length))
                continue;

            // check for non-flag points on planned route: more than 2 nonflaggable spaces on the route -> not really
            // valid path
            const unsigned maxNonFlagPts = GetLongestPartWithoutFlag(flag->GetPos(), tmpRoute);
            if(maxNonFlagPts > MAX_PART_WITHOUT_FLAG)
                continue;

            // Wenn ja, dann gucken ob dieser Pfad möglichst kurz zum "höheren" Ziel (allgemeines Lager im Moment) ist
            // Find path from current flag to target. If the current flag IS the target then we have already a path with
            // distance=0
            unsigned distance = 0;
            bool pathFound = curFlag == targetFlag || aii.FindPathOnRoads(*curFlag, *targetFlag, &distance);

            // Gewählte Fahne hat leider auch kein Anschluß an ein Lager, zu schade!
            if(!pathFound)
                continue;

            // Sind wir mit der Fahne schon verbunden? Einmal reicht!
            if(aii.FindPathOnRoads(*curFlag, *flag))
                continue;

            // Kürzer als der letzte? Nehmen! Existierende Strecke höher gewichten (2), damit möglichst kurze
            // Baustrecken bevorzugt werden bei ähnlich langen Wegmöglichkeiten
            if(2 * length + distance + 10 * maxNonFlagPts < shortestLength)
            {
                shortest = curFlag;
                shortestLength = 2 * length + distance + 10 * maxNonFlagPts;
                route = tmpRoute;
            }
        }
        if(shortest)
            break;
    }

    if(shortest)
    {
        // LOG.write(("ai build main road player %i at %i %i\n", flag->GetPlayer(), flag->GetPos());
        if(!MinorRoadImprovements(flag, shortest, route))
            return false;
        // add new construction area to the list of active orders in the current nwf
        // to wait till path is constructed
        constructionlocations.push_back(flag->GetPos());
        constructionlocations.push_back(shortest->GetPos());
        return true;
    }
    return false;
}

bool AIConstruction::IsFlagOfMilitaryBuilding(const noFlag& flag) const
{
    return aii.gwb.IsMilitaryBuildingOnNode(aii.gwb.GetNeighbour(flag.GetPos(), Direction::NorthWest), true);
}

unsigned AIConstruction::GetLongestPartWithoutFlag(const MapPoint start, const std::vector<Direction>& route) const
{
    unsigned result = 0, current = 0;
    MapPoint pos = start;
    for(const Direction dir : route)
    {
        pos = aii.gwb.GetNeighbour(pos, dir);
        if(aii.GetBuildingQuality(pos) == BuildingQuality::Nothing)
            ++current;
        else
        {
            result = std::max(result, current);
            current = 0;
        }
    }
    return result;
}

bool AIConstruction::CanConnectBuilding(const MapPoint bldPos) const
{
    const GameWorldBase& world = aii.gwb;
    const MapPoint flagPos = world.GetNeighbour(bldPos, Direction::SouthEast);
    if(const auto* flag = world.GetSpecObj<noFlag>(flagPos))
    {
        if(flag->GetPlayer() == aii.GetPlayerId() && IsConnectedToRoadSystem(flag))
            return true;
    } else if(world.IsOnRoad(flagPos))
        return true; // Die Fahne des Gebäudes teilt die Straße
    const noFlag* targetFlag = FindTargetStoreHouseFlag(flagPos);
    if(!targetFlag)
        return false;
    // Alle Punkte, die eine Straße von hier aus erreichen kann, ohne eine andere zu kreuzen. Nur Fahnen daneben kommen
    // in Frage: Das erspart die Wegsuche zu allen anderen
    std::vector<bool> visited(prodOfComponents(world.GetSize()));
    visited[world.GetIdx(flagPos)] = true;
    std::vector<MapPoint> todo{flagPos};
    while(!todo.empty())
    {
        const MapPoint pt = todo.back();
        todo.pop_back();
        for(const MapPoint nb : world.GetNeighbours(pt))
        {
            if(nb == bldPos || visited[world.GetIdx(nb)] || world.CalcDistance(nb, flagPos) > MAX_CONNECT_RADIUS)
                continue;
            const bool isFlag = world.GetSpecObj<noFlag>(nb) != nullptr;
            if(!isFlag && !AIInterface::IsRoadNodeOk(world, nb))
                continue;
            visited[world.GetIdx(nb)] = true;
            if(!isFlag)
                todo.push_back(nb);
        }
    }
    std::vector<Direction> route;
    for(const noFlag* flag : FindFlags(flagPos, MAX_CONNECT_RADIUS))
    {
        if(!visited[world.GetIdx(flag->GetPos())])
            continue;
        route.clear();
        if(aii.FindFreePathForNewRoad(flagPos, flag->GetPos(), &route)
           && GetLongestPartWithoutFlag(flagPos, route) <= MAX_PART_WITHOUT_FLAG
           && (flag == targetFlag || aii.FindPathOnRoads(*flag, *targetFlag)))
            return true;
    }
    return false;
}

bool AIConstruction::MinorRoadImprovements(const noRoadNode* start, const noRoadNode* target,
                                           std::vector<Direction>& route)
{
    return BuildRoad(start, target, route);
    // TODO: Enable later after checking for performance and correctness
    // RTTR_IGNORE_UNREACHABLE_CODE
    MapPoint pStart = start->GetPos(); //-V779
    for(unsigned i = 0; i + 1 < route.size(); i++)
    {
        // switching current and next route element will result in the same position after building both
        if((route[i] + 1u == route[i + 1]) || (route[i] - 1u == route[i + 1]))
        {
            MapPoint t(pStart);
            t = aii.gwb.GetNeighbour(t, route[i + 1]);
            pStart = aii.gwb.GetNeighbour(pStart, route[i]);
            // can the alternative road be build?
            if(aii.gwb.IsRoadAvailable(false, t) && aii.IsOwnTerritory(t))
            {
                // does the alternative road block a lower buildingquality point than the normal planned route?
                if(aii.CalcBQSumDifference(pStart, t))
                {
                    // LOG.write(("AIConstruction::road improvements p%i from %i,%i moved node %i,%i to %i,%i i:%i,
                    // i+1:%i\n",playerID, start->GetX(), start->GetY(), ptx, pt.y, t.x, t.y,route[i],route[i+1]);
                    pStart = t; // we move the alternative path so move x&y and switch the route entries
                    std::swap(route[i], route[i + 1]);
                }
            }
        } else
            pStart = aii.gwb.GetNeighbour(pStart, route[i]);
    }
    return BuildRoad(start, target, route);
    RTTR_POP_DIAGNOSTIC
}

bool AIConstruction::BuildRoad(const noRoadNode* start, const noRoadNode* target, std::vector<Direction>& route)
{
    bool foundPath;

    // Gucken obs einen Weg gibt
    if(route.empty())
    {
        foundPath = aii.FindFreePathForNewRoad(start->GetPos(), target->GetPos(), &route);
    } else
    {
        // Wenn Route übergeben wurde, davon ausgehen dass diese auch existiert
        foundPath = true;
    }

    // Wenn Pfad gefunden, Befehl zum Straße bauen und Flagen setzen geben
    if(foundPath)
    {
        aii.BuildRoad(start->GetPos(), false, route);
        // set flags along the road just after contruction - todo: handle failed road construction by removing the
        // useless flags!
        /*MapCoord tx=x,ty=y;
        for(unsigned i=0;i<route.size()-2;i++)
        {
            x=aii.GetXA(tx,ty,route[i]);
            y=aii.GetXA(tx,ty,route[i]);
            tx=x;
            ty=y;
            if(i>0 && i%2==0)
                aii.SetFlag(tx,ty);
        }*/
        return true;
    }
    return false;
}

bool AIConstruction::IsConnectedToRoadSystem(const noFlag* flag) const
{
    noFlag* targetFlag = FindTargetStoreHouseFlag(flag->GetPos());
    if(targetFlag)
        return (targetFlag == flag) || aii.FindPathOnRoads(*flag, *targetFlag);
    else
        return false;
}

helpers::OptionalEnum<BuildingType> AIConstruction::GetSmallestAllowedMilBuilding() const
{
    for(BuildingType bld : BuildingProperties::GetMilitaryBuildings())
    {
        if(aii.CanBuildBuildingtype(bld))
            return bld;
    }
    return std::nullopt;
}

helpers::OptionalEnum<BuildingType> AIConstruction::GetBiggestAllowedMilBuilding() const
{
    for(BuildingType bld : boost::adaptors::reverse(BuildingProperties::GetMilitaryBuildings()))
    {
        if(aii.CanBuildBuildingtype(bld))
            return bld;
    }
    return std::nullopt;
}

BuildingType AIConstruction::GetGuardhouseRole()
{
    // There are always the 4 built-in military buildings
    const std::vector<BuildingType>& military = BuildingProperties::GetMilitaryBuildings();
    RTTR_Assert(military.size() >= 4u);
    return military[1];
}

BuildingType AIConstruction::GetWatchtowerRole()
{
    const std::vector<BuildingType>& military = BuildingProperties::GetMilitaryBuildings();
    RTTR_Assert(military.size() >= 4u);
    return military[military.size() - 2];
}

bool AIConstruction::IsSmallMilitary(const BuildingType bld)
{
    const std::vector<BuildingType>& military = BuildingProperties::GetMilitaryBuildings();
    const auto it = helpers::find(military, bld);
    return it != military.end() && it - military.begin() <= 1;
}

bool AIConstruction::IsBigMilitary(const BuildingType bld)
{
    const std::vector<BuildingType>& military = BuildingProperties::GetMilitaryBuildings();
    const auto it = helpers::find(military, bld);
    return it != military.end() && military.end() - it <= 2;
}

helpers::OptionalEnum<BuildingType> AIConstruction::ChooseMilitaryBuilding(const MapPoint pt)
{
    // default : 2 barracks for each guardhouse
    // stones & low soldiers -> only guardhouse (no stones -> only barracks)
    // harbor nearby that could be used to attack/get attacked -> tower
    // enemy nearby? -> tower or fortress
    // to do: important location or an area with a very low amount of buildspace? -> try large buildings
    // buildings with requirement > small have a chance to be replaced with small buildings to avoid getting stuck if
    // there are no places for medium/large buildings
    auto bld = GetSmallestAllowedMilBuilding();
    // If we are not allowed to build a military building, return early
    if(!bld)
        return std::nullopt;

    const BuildingType biggestBld = GetBiggestAllowedMilBuilding().value();

    const Inventory& inventory = aii.GetInventory();
    // Roles by the place in the sorted military buildings (see GetGuardhouseRole)
    const BuildingType guardhouse = GetGuardhouseRole();
    const BuildingType watchtower = GetWatchtowerRole();
    if((inventory.people[Job::Private] < 15 || AI::randomChance(3))
       && (inventory.goods[GoodType::Stones] > 6 || bldPlanner.GetNumBuildings(BuildingType::Quarry) > 0))
        bld = guardhouse;
    if(aijh.getAIInterface().isHarborPosClose(pt, 19) && !AI::randomChance(10)
       && aijh.ggs.isEnabled(AddonId::SEA_ATTACK))
    {
        if(aii.CanBuildBuildingtype(watchtower))
            return watchtower;
        return GetBiggestAllowedMilBuilding();
    }
    if(IsBigMilitary(biggestBld))
    {
        if(!aijh.UpdateUpgradeBuilding() && bldPlanner.GetNumBuildingSites(biggestBld) < 1
           && (inventory.goods[GoodType::Stones] > 20 || bldPlanner.GetNumBuildings(BuildingType::Quarry) > 0)
           && !AI::randomChance(10))
        {
            return biggestBld;
        }
    }

    uint8_t playerId = aii.GetPlayerId();
    sortedMilitaryBlds military = aii.gwb.LookForMilitaryBuildings(pt, 3);
    for(const nobBaseMilitary* milBld : military)
    {
        const unsigned distance = aii.gwb.CalcDistance(milBld->GetPos(), pt);

        // Check for close enemy
        if(milBld->GetPlayer() != playerId && distance < 35)
        {
            bool buildCatapult = AI::randomChance(8) && aii.CanBuildCatapult()
                                 && bldPlanner.GetNumAdditionalBuildingsWanted(BuildingType::Catapult) > 0;
            // another catapult within this radius? ->dont build here!
            constexpr unsigned minCatapultDist = 16;
            if(buildCatapult && aii.gwb.CalcDistance(pt, aii.GetStorehouses().front()->GetPos()) < minCatapultDist)
                buildCatapult = false;
            if(buildCatapult)
            {
                for(const nobUsual* catapult : aii.GetBuildings(BuildingType::Catapult))
                {
                    if(aii.gwb.CalcDistance(pt, catapult->GetPos()) < minCatapultDist)
                    {
                        buildCatapult = false;
                        break;
                    }
                }
            }
            if(buildCatapult)
            {
                for(const noBuildingSite* bldSite : aii.GetBuildingSites())
                {
                    if(bldSite->GetBuildingType() == bld
                       && aii.gwb.CalcDistance(pt, bldSite->GetPos()) < minCatapultDist)
                    {
                        buildCatapult = false;
                        break;
                    }
                }
            }
            if(buildCatapult)
                bld = BuildingType::Catapult;
            else
            {
                // slim chance for a guardhouse instead of tower or fortress so we can expand towards an enemy even if
                // there are no big building spots in that direction
                if(AI::randomChance(10))
                {
                    if(aii.CanBuildBuildingtype(guardhouse))
                        bld = guardhouse;
                    else
                        bld = GetSmallestAllowedMilBuilding();
                } else
                {
                    if(aii.CanBuildBuildingtype(watchtower) && AI::randomChance())
                        bld = watchtower;
                    else
                        bld = biggestBld;
                }
            }
            break;
        }
    }

    return bld;
}

bool AIConstruction::Wanted(BuildingType type) const
{
    if(!aii.CanBuildBuildingtype(type))
        return false;
    if(type == BuildingType::Catapult && !aii.CanBuildCatapult())
        return false;
    if(BuildingProperties::IsMilitary(type) || type == BuildingType::Storehouse)
        return bldPlanner.WantMoreMilitaryBlds(aijh);
    return constructionorders[type] < bldPlanner.GetNumAdditionalBuildingsWanted(type);
}

bool AIConstruction::HasEnoughBuildersAvailable() const
{
    // Bestand der eigenen Lager. Wichtig: der *echte* Bestand (real), nicht der angezeigte (visual). Ein Bauarbeiter,
    // der schon für eine Baustelle losgeschickt wurde, aber noch nicht aus dem Lager heraus ist, zählt im angezeigten
    // Bestand noch mit - dann würde die KI für ihn eine zweite Baustelle eröffnen.
    unsigned availableBuilders = 0, availableHammers = 0, availableHelpers = 0;
    // Werkzeug, das ein Träger braucht, um Bauarbeiter zu werden (aus den Spieldaten)
    std::vector<GoodType> builderTools;
    if(civ::isEnabled(aii.gwb))
        builderTools = civ::getActiveContent().GetJobTools(Job::Builder);
    else if(const auto tool = JOB_CONSTS[Job::Builder].tool; tool && *tool != GoodType::Nothing)
        builderTools.push_back(*tool);
    for(const nobBaseWarehouse* wh : aii.GetStorehouses())
    {
        // Bauarbeiter, die schon ausgebildet und einsatzbereit in einem Lagerhaus/HQ liegen
        availableBuilders += wh->GetNumRealFigures(Job::Builder);
        // Werkzeuge (Hammer), mit denen bei Bedarf noch ein freier Träger zum Bauarbeiter ausgebildet werden könnte
        for(const GoodType tool : builderTools)
            availableHammers += wh->GetNumRealWares(tool);
        if(builderTools.empty())
            availableHammers += wh->GetNumRealFigures(Job::Helper);
        // Dafür wird zusätzlich ein freier Träger benötigt - ohne den nützt der Hammer nichts
        availableHelpers += wh->GetNumRealFigures(Job::Helper);
    }
    // Bevölkerung: Die Siedler warten in ihren Behausungen, nicht im Lager
    const GamePlayer& player = aijh.player;
    if(civ::usesPopulation(player.GetGameWorld()))
    {
        availableBuilders = player.GetPopulation().GetNumIdle(Job::Builder);
        availableHelpers = player.GetPopulation().GetNumFree();
        if(builderTools.empty())
            availableHammers = availableHelpers;
    }
    const unsigned potentialBuilders = availableBuilders + std::min(availableHammers, availableHelpers);

    // Beauftragte Baustellen, die es noch nicht gibt: Die Spielbefehle werden erst bis zu 2 NWFs später ausgeführt,
    // sie stehen also noch nicht in GetBuildingSites(), brauchen aber gleich je einen Bauarbeiter. Ohne sie bestehen
    // mehrere Bauaufträge hintereinander dieselbe Prüfung und die KI eröffnet mehr Baustellen, als Bauarbeiter da sind.
    unsigned pendingDemand = 0;
    for(const PendingSite& site : pendingSites)
    {
        if(!HasSiteAt(site.pos))
            ++pendingDemand;
    }
    // Baustellen, die noch auf ihren Bauarbeiter warten (schon zugewiesene zählen nicht mehr mit)
    for(const noBuildingSite* site : aii.GetBuildingSites())
    {
        if(!site->HasBuilder())
            ++pendingDemand;
    }
    // Laufende Expeditionen, die noch auf ihren Bauarbeiter für die Kolonie-Gründung warten
    for(const nobHarborBuilding* harbor : aii.GetHarbors())
    {
        if(harbor->IsExpeditionActive() && !harbor->HasExpeditionBuilder())
            ++pendingDemand;
    }

    // Nur "ja" sagen, wenn nach Abzug des bereits wartenden Bedarfs noch mindestens 1 Bauarbeiter übrig bliebe
    return potentialBuilders > pendingDemand;
}

bool AIConstruction::BuildAlternativeRoad(const noFlag* flag, std::vector<Direction>& route)
{
    // LOG.write(("ai build alt road player %i at %i %i\n", flag->GetPlayer(), flag->GetPos());
    // Radius in dem nach würdigen Fahnen gesucht wird
    const unsigned short maxRoadLength = 10;
    // Faktor um den der Weg kürzer sein muss als ein vorhander Pfad, um gebaut zu werden
    const double lengthFactor = 2;

    // Flaggen in der Umgebung holen
    // Der Umkreis eines Köhlers bleibt für die Meiler frei: Er bekommt nur die Straße, die ihn anschließt (F-209)
    if(aii.IsNearCharburner(flag->GetPos(), AIInterface::GetCharburnerRadius()))
        return false;
    std::vector<const noFlag*> flags = FindFlags(flag->GetPos(), maxRoadLength);
    std::vector<Direction> mainroad = route;
    // targetflag for mainroad
    MapPoint t = flag->GetPos();
    for(auto i : mainroad)
    {
        t = aii.gwb.GetNeighbour(t, i);
    }
    const auto* mainflag = aii.gwb.GetSpecObj<noFlag>(t);

    // Jede Flagge testen...
    for(const noFlag* i : flags)
    {
        const noFlag& curFlag = *i;
        // When the current flag is the end of the main route, we skip it as crossing the main route is dissallowed by
        // crossmainpath check a bit below
        if(mainflag && &curFlag == mainflag)
            continue;

        route.clear();
        unsigned newLength;
        // the flag should not be at a military building!
        if(aii.gwb.IsMilitaryBuildingOnNode(aii.gwb.GetNeighbour(curFlag.GetPos(), Direction::NorthWest), true))
            continue;

        if(!IsConnectedToRoadSystem(&curFlag))
            continue;

        // Gibts überhaupt einen Pfad zu dieser Flagge
        if(!aii.FindFreePathForNewRoad(flag->GetPos(), curFlag.GetPos(), &route, &newLength))
            continue;

        // Wenn ja, dann gucken ob unser momentaner Weg zu dieser Flagge vielleicht voll weit ist und sich eine Straße
        // lohnt
        unsigned oldLength = 0;

        // Aktuelle Strecke zu der Flagge
        bool pathAvailable = aii.FindPathOnRoads(curFlag, *flag, &oldLength);
        if(!pathAvailable && mainflag)
        {
            pathAvailable = aii.FindPathOnRoads(curFlag, *mainflag, &oldLength);
            if(pathAvailable)
                oldLength += mainroad.size();
        }
        bool crossmainpath = false;
        unsigned size = 0;
        // more than 5 nonflaggable spaces on the route -> not really valid path
        unsigned temp = 0;
        t = flag->GetPos();
        for(auto j : route)
        {
            t = aii.gwb.GetNeighbour(t, j);
            MapPoint t2 = flag->GetPos();
            // check if we cross the planned main road
            for(auto k : mainroad)
            {
                t2 = aii.gwb.GetNeighbour(t2, k);
                if(t2 == t)
                {
                    crossmainpath = true;
                    break;
                }
            }
            RTTR_Assert(aii.GetBuildingQuality(t) == aijh.GetAINode(t).bq);
            if(aii.GetBuildingQuality(t) == BuildingQuality::Nothing)
                temp++;
            else
            {
                if(size < temp)
                    size = temp;
                temp = 0;
            }
        }
        if(size > 2 || crossmainpath)
            continue;

        // Lohnt sich die Straße?
        if(!pathAvailable || newLength * lengthFactor < oldLength)
        {
            if(BuildRoad(flag, &curFlag, route))
            {
                constructionlocations.push_back(flag->GetPos());
                return true;
            }
        }
    }

    return false;
}

bool AIConstruction::OtherUsualBuildingInRadius(MapPoint pt, unsigned radius, BuildingType bt)
{
    for(const nobUsual* bld : aii.GetBuildings(bt))
    {
        if(aii.gwb.CalcDistance(bld->GetPos(), pt) < radius)
            return true;
    }
    for(const noBuildingSite* bldSite : aii.GetBuildingSites())
    {
        if(bldSite->GetBuildingType() == bt)
        {
            if(aii.gwb.CalcDistance(bldSite->GetPos(), pt) < radius)
                return true;
        }
    }
    return false;
}

bool AIConstruction::OtherStoreInRadius(MapPoint pt, unsigned radius)
{
    for(const nobBaseWarehouse* wh : aii.GetStorehouses())
    {
        if(aii.gwb.CalcDistance(wh->GetPos(), pt) < radius)
            return true;
    }
    for(const noBuildingSite* bldSite : aii.GetBuildingSites())
    {
        if(BuildingProperties::IsWareHouse(bldSite->GetBuildingType()))
        {
            if(aii.gwb.CalcDistance(bldSite->GetPos(), pt) < radius)
                return true;
        }
    }
    return false;
}

noFlag* AIConstruction::FindTargetStoreHouseFlag(const MapPoint pt) const
{
    unsigned minDistance = std::numeric_limits<unsigned>::max();
    const nobBaseWarehouse* minTarget = nullptr;
    for(const nobBaseWarehouse* wh : aii.GetStorehouses())
    {
        unsigned dist = aii.gwb.CalcDistance(pt, wh->GetPos());
        if(dist < minDistance)
        {
            minDistance = dist;
            minTarget = wh;
        }
    }
    if(!minTarget)
        return nullptr;
    else
        return minTarget->GetFlag();
}

} // namespace AIJH

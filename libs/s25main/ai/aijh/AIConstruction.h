// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "helpers/OptionalEnum.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/BuildingTypes.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <deque>
#include <memory>
#include <vector>

class AIInterface;
class noFlag;
class noRoadNode;
class nobMilitary;
namespace boost {
template<class T, std::size_t N>
class array;
}

namespace AIJH {
class AIPlayerJH;
class BuildingPlanner;
class BuildJob;
class ConnectJob;

/// Free construction material per ware (may be negative if more is needed than available)
using ConstructionMaterial = helpers::EnumArray<int, GoodType>;

/// Construction costs of the building in the order they are taken from the free material: in each entry first the
/// wares fewer other entries take (wood for walls and roof, adobe only for walls: adobe first). The entries keep their
/// order (index i matches the materials of a building site)
BuildingCosts getMaterialOrder(BuildingType type);
/// Indices of the entries in the order they take their material: fewest wares (alternatives) first
std::vector<unsigned> getEntryOrder(const BuildingCosts& costs);

class AIConstruction
{
public:
    AIConstruction(AIPlayerJH& aijh);
    ~AIConstruction();

    /// Adds a build job to the queue
    void AddBuildJob(std::unique_ptr<BuildJob> job, bool front);

    std::unique_ptr<BuildJob> GetBuildJob();
    unsigned GetBuildJobNum() const { return buildJobs.size(); }
    unsigned GetConnectJobNum() const { return connectJobs.size(); }

    void AddConnectFlagJob(const noFlag* flag);

    bool BuildJobAvailable() const { return !buildJobs.empty(); }
    /// Finds flags in the area around pt
    std::vector<const noFlag*> FindFlags(MapPoint pt, unsigned short radius) const;
    /// returns true if the military building should be connected to the roadsystem
    bool MilitaryBuildingWantsRoad(const nobMilitary& milbld);
    /// Connects a specific flag to a roadsystem nearby and returns true if succesful. Also returns the route of the
    /// future road.
    /// Die Straße endet an einer Fahne, die mit einem Lager verbunden ist. Zuerst an einer ohne Militärgebäude, geht
    /// das nicht, auch an der Fahne eines Militärgebäudes (an der Grenze ist sie oft die einzige)
    bool ConnectFlagToRoadSytem(const noFlag* flag, std::vector<Direction>& route, unsigned maxSearchRadius = 14);
    /// So weit weg darf die Fahne liegen, an der eine Militärbaustelle an das Straßennetz angeschlossen wird
    static constexpr unsigned MAX_CONNECT_RADIUS = 24;
    /// Ein neues Gebäude an diesem Punkt lässt sich an das Straßennetz anschließen (dieselben Regeln wie
    /// ConnectFlagToRoadSytem mit MAX_CONNECT_RADIUS)
    bool CanConnectBuilding(MapPoint bldPos) const;
    /// Builds a street between two roadnodes and sets flags on it, if route is empty, it will be calculated
    bool BuildRoad(const noRoadNode* start, const noRoadNode* target, std::vector<Direction>& route);
    /// whenever a given route contains 2 segment alternatives these get tested for their buildquality and the one with
    /// the lower bq is picked for the final path
    bool MinorRoadImprovements(const noRoadNode* start, const noRoadNode* target, std::vector<Direction>& route);
    /// Checks whether a flag is connected to the road system or not (connected = has path to HQ)
    bool IsConnectedToRoadSystem(const noFlag* flag) const;

    helpers::OptionalEnum<BuildingType> GetSmallestAllowedMilBuilding() const;
    helpers::OptionalEnum<BuildingType> GetBiggestAllowedMilBuilding() const;
    /// Roles of the military buildings by their place in BuildingProperties::GetMilitaryBuildings() (sorted by
    /// soldiers, then radius, then order of definition). With the 4 built-in ones: barracks, guardhouse, watchtower,
    /// fortress. The role of the guardhouse is the 2nd, the one of the watchtower the one before the last
    static BuildingType GetGuardhouseRole();
    static BuildingType GetWatchtowerRole();
    /// The 1st or 2nd (like barracks and guardhouse)
    static bool IsSmallMilitary(BuildingType bld);
    /// The last or the one before (like watchtower and fortress)
    static bool IsBigMilitary(BuildingType bld);
    /// Randomly chooses a military building, preferring bigger buildings if enemy nearby
    helpers::OptionalEnum<BuildingType> ChooseMilitaryBuilding(MapPoint pt);
    /// Checks whether a building type is wanted atm
    bool Wanted(BuildingType type) const;
    /// Checks whether there are enough builders available (idle Bauarbeiter, or Hammer + free Helper that could be
    /// trained into one) to justify starting one more building site or expedition. Takes already pending building
    /// sites/expeditions (which are still waiting for their own builder) into account, so the AI does not queue up
    /// more construction than it can realistically staff.
    bool HasEnoughBuildersAvailable() const;
    /// Tries to build a second road to a flag, which is in any way better than the first one
    bool BuildAlternativeRoad(const noFlag* flag, std::vector<Direction>& route);

    bool OtherStoreInRadius(MapPoint pt, unsigned radius);

    bool OtherUsualBuildingInRadius(MapPoint pt, unsigned radius, BuildingType bt);

    noFlag* FindTargetStoreHouseFlag(MapPoint pt) const;

    bool CanStillConstructHere(MapPoint pt) const;

    void ExecuteJobs(unsigned limit);
    /// Set flags along the road starting at the given node in the given direction
    void SetFlagsAlongRoad(const noRoadNode& roadNode, Direction dir);
    /// To be called after a new construction site was added
    void ConstructionOrdered(const BuildJob& job);
    /// To be called after a building site was ordered (game command sent). Until the site exists it counts as pending
    /// demand for builders and material (see HasEnoughBuildersAvailable, GetFreeConstructionMaterial)
    void BuildingSiteOrdered(MapPoint pt, BuildingType type);

    /// Buildings which are handled before all others (see IMPORTANT_BUILDINGS in AIConstruction.cpp)
    static bool IsImportantBuilding(BuildingType type);
    /// Buildings which may be built near a land border (see BORDER_RESERVE_RADIUS in AIConstruction.cpp): military
    /// buildings, the ones in BUILDINGS_NEAR_BORDER and workshops with aiNearBorder = true in lua
    static bool IsAllowedNearBorder(BuildingType type);
    /// Distance to land borders (in nodes) the building must keep. 0: it may be built next to the border
    static unsigned GetBorderReserve(BuildingType type);
    /// At most this many military building sites at the same time (MAX_MILITARY_SITES in AIConstruction.cpp)
    static unsigned GetMaxMilitarySites();
    /// Soldiers in the warehouses per military building site (MIN_SOLDIERS_PER_MILITARY_SITE in AIConstruction.cpp)
    static unsigned GetMinSoldiersPerMilitarySite();
    /// Boards and stones in the warehouses and without a goal at flags minus what the existing and the just ordered
    /// building sites still need
    ConstructionMaterial GetFreeConstructionMaterial() const;
    /// True if the free material suffices for the building. For non-important buildings the material reserved for
    /// important buildings (which are waiting for material) is not available
    bool HasMaterialFor(BuildingType type) const;
    /// Keep material free for an important building which could not be built for lack of material (until the next
    /// call of ExecuteJobs)
    void ReserveMaterialFor(BuildingType type);
    /// Civilization mode: material the economy planner keeps for its needed orders waiting for material. No other
    /// building may take it (until the planner sets it again)
    void SetPlannerReservation(const ConstructionMaterial& material) { plannerReservation_ = material; }
    /// Number of military building sites, including the just ordered ones
    unsigned GetNumMilitarySitesInProgress() const;
    /// Enough soldiers in the warehouses for another military building site (MIN_SOLDIERS_PER_MILITARY_SITE for each
    /// military site including the new one), without the limit of sites
    bool HasSoldiersForMilitarySite() const;
    /// True if another military building site may be started: less than MAX_MILITARY_SITES in progress and enough
    /// soldiers in the warehouses (MIN_SOLDIERS_PER_MILITARY_SITE for each military site including the new one)
    bool CanStartMilitarySite() const;
    /// To be called when the current pending construction orders were processed (usually on NWF)
    void ConstructionsExecuted();
    /// True if there is a building site or a building (of any type) at the point
    bool HasSiteAt(MapPoint pt) const;
    /// True if a building site was ordered at the point and the command was not executed yet
    bool IsSitePending(MapPoint pt) const;
    /// Points of the building sites ordered whose commands were not executed yet
    std::vector<MapPoint> GetPendingSitePositions() const;
    /// Building sites of the type ordered whose commands were not executed yet
    unsigned GetNumPendingSites(BuildingType type) const;

private:
    /// Längste Strecke der Straße (in Knoten), auf der keine Fahne stehen kann
    unsigned GetLongestPartWithoutFlag(MapPoint start, const std::vector<Direction>& route) const;
    /// Die Fahne gehört zu einem Militärgebäude (nicht Hauptquartier und Hafen)
    bool IsFlagOfMilitaryBuilding(const noFlag& flag) const;

    AIPlayerJH& aijh;
    AIInterface& aii;
    const BuildingPlanner& bldPlanner;
    /// Contains the build jobs the AI should try to execute
    std::deque<std::unique_ptr<BuildJob>> buildJobs;
    std::deque<std::unique_ptr<ConnectJob>> connectJobs;
    /// contains the locations pt at which the ai has done some kind of construction since the last nwf
    // -> so the commands are not yet executed and for now the ai will just not build again in the area until the next
    // nwf
    std::deque<MapPoint> constructionlocations;
    // contains the amount of buildings ordered since the last nwf
    helpers::EnumArray<uint8_t, BuildingType> constructionorders;
    /// Building sites which were ordered but do not exist yet. Game commands of the AI are sent at the next NWF and
    /// executed one NWF later, so for a while they are not part of aii.GetBuildingSites(), but each of them will need
    /// a builder. Removed once the site exists or after MAX_PENDING_SITE_AGE NWFs (command failed)
    struct PendingSite
    {
        MapPoint pos;
        BuildingType type;
        unsigned age; // NWFs since the order
    };
    /// Important buildings in the current ExecuteJobs call which wait for material: it is kept free for them
    std::vector<BuildingType> reservedFor;
    ConstructionMaterial plannerReservation_{};
    std::vector<PendingSite> pendingSites;
};

} // namespace AIJH

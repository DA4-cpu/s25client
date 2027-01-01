// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/AIEventManager.h"
#include "ai/AIPlayer.h"
#include "ai/aijh/AIMap.h"
#include "ai/aijh/AIResourceMap.h"
#include "helpers/OptionalEnum.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Resource.h"
#include <boost/container/static_vector.hpp>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <queue>

class noFlag;
class noShip;
class nobBaseWarehouse;
namespace AIEvent {
class Base;
}

namespace civ {
struct CustomBuilding;
struct LuaWork;
}

namespace civai {
class CivAI;
class EconomyPlanner;
} // namespace civai

namespace AIJH {
class BuildingPlanner;
class AIConstruction;
class AIJob;

/// Create a subscription which records all nodes for which the BQ (may) have changed
/// Requires arguments to have the same lifetime as the subscription
Subscription recordBQsToUpdate(const GameWorldBase& gw, std::vector<MapPoint>& bqsToUpdate);

/// Klasse für die besser JH-KI
class AIPlayerJH final : public AIPlayer
{
public:
    AIPlayerJH(unsigned char playerId, const GameWorldBase& gwb, AI::Level level);
    ~AIPlayerJH() override;

    AIInterface& GetInterface() { return aii; }
    const AIInterface& GetInterface() const { return aii; }
    const GameWorldBase& GetWorld() const { return gwb; }
    // Required by the AIJobs:
    AIConstruction& GetConstruction() { return *construction; }
    const BuildingPlanner& GetBldPlanner() const { return *bldPlanner; }
    const AIJob* GetCurrentJob() const { return currentJob.get(); }
    unsigned GetNumJobs() const;

    void RunGF(unsigned gf, bool gfisnwf) override;
    void OnChatMessage(unsigned sendPlayerId, ChatDestination, const std::string& msg) override;

    /// Test whether the player should resign or not
    bool TestDefeat();
    /// calculates the values the ai should pick for harbor flag & 1 bar buildings between 50% and 100%
    /// return value is whatever has to be added to 4(=50%) for harbor and if anything is left that has to be added to 1
    /// bar setting
    unsigned CalcMilSettings();
    /// military & tool production settings
    void AdjustSettings();
    /// return number of seaIds with at least 2 harbor spots
    unsigned GetNumAIRelevantSeaIds() const;

    BuildingType ChooseRandomMineType();
    BuildingType ChooseRandomGrainUser();

    bool IsInvalidShipyardPosition(MapPoint pt);

    int GetResMapValue(MapPoint pt, AIResource res) const;
    const AIResourceMap& GetResMap(AIResource res) const;

    Node& GetAINode(const MapPoint pt) { return aiMap[pt]; }
    const Node& GetAINode(const MapPoint pt) const { return aiMap[pt]; }

    unsigned GetNumPlannedConnectedInlandMilitaryBlds()
    {
        return std::max<unsigned>(6u, aii.GetMilitaryBuildings().size() / 5u);
    }
    /// returns the percentage*100 of possible normal building places
    unsigned BQsurroundcheck(MapPoint pt, unsigned range, bool includeexisting, unsigned limit = 0);
    /// returns the building the AI uses for troop upgrades
    const nobMilitary* UpdateUpgradeBuilding();
    /// returns amount of good/people stored in warehouses right now
    unsigned AmountInStorage(GoodType good) const;
    unsigned AmountInStorage(Job job) const;

    void PlanNewBuildings(unsigned gf);

    void SendAIEvent(std::unique_ptr<AIEvent::Base> ev);

    /// Executes a job form the job queue
    void ExecuteAIJob();
    /// Tries to build a bld of the given type at that point.
    /// If front is true, then the job is enqueued at the front, else the back
    /// If searchPosition is true, then the point is searched for a good position (around that pt) otherwise the point
    /// is taken
    void AddBuildJob(BuildingType type, MapPoint pt, bool front = false, bool searchPosition = true);
    /// Platziert bldToPlace direkt neben whPos – umgeht Wanted()/BuildingsWanted komplett.
    /// Tut nichts, falls bldToAvoid schon in der Nähe von whPos existiert.
    void PlaceBuildingNextToPoint(MapPoint whPos, BuildingType bldToPlace, BuildingType bldToAvoid);
    /// Build a new military building at that position
    void AddMilitaryBuildJob(MapPoint pt);
    /// adds buildjobs for a buildingtype around every warehouse or military building
    void AddBuildJobAroundEveryWarehouse(BuildingType bt);
    void AddBuildJobAroundEveryMilBld(BuildingType bt);
    /// blocks goods in each warehouse that has at least limit amount of that good - if all warehouses have enough they
    /// unblock
    void DistributeGoodsByBlocking(GoodType good, unsigned limit);
    /// blocks max rank soldiers in warehouse 1 (hq most often), then balances soldiers among frontier warehouses - if
    /// there are no frontier warehouses just pick anything but 1 if there is just 1 then dont block
    void DistributeMaxRankSoldiersByBlocking(unsigned limit, nobBaseWarehouse* upwh);
    /// returns true if at least 1 military building has a flag > 0
    bool HasFrontierBuildings();
    /// returns the warehouse closest to the upgradebuilding or if it cant find a way the first warehouse and if there
    /// is no warehouse left null
    nobBaseWarehouse* GetUpgradeBuildingWarehouse();
    /// activate gathering of swords,shields,beer,privates(if there is an upgrade building), helpers(if necessary)
    void SetGatheringForUpgradeWarehouse(nobBaseWarehouse* upgradewarehouse);
    /// Initializes the nodes on start of the game
    void InitNodes();
    /// Updates the nodes around a position
    void UpdateNodesAround(MapPoint pt, unsigned radius);
    /// Returns the resource on a specific point
    AINodeResource CalcResource(MapPoint pt);
    /// Initialize the resource maps
    void InitResourceMaps();
    /// Initialize the Store and Military building lists (only required when loading games but the AI doesnt know
    /// whether its a load game or new game so this runs when the ai starts in both cases)
    // now used to init farm space around farms ... lazy legacy
    void InitStoreAndMilitarylists();
    // set default start values for the ai for distribution
    void InitDistribution();
    /// Tool reform (civilization mode): True while the distribution prefers the metalworks because tools are missing
    bool toolShortageDistribution_ = false;
    // returns true if we can get to the startflag in <maxlen without turning back
    bool IsFlagPartofCircle(const noFlag& startFlag, unsigned maxlen, const noFlag& curFlag,
                            helpers::OptionalEnum<Direction> excludeDir, std::vector<const noFlag*> oldFlags);
    /// Finds the best position for a specific resource in an area using the resource maps,
    /// satisfying the minimum value, returns false if no such position is found.
    /// borderReserve > 0: No land border within this distance (AIConstruction::GetBorderReserve)
    MapPoint FindBestPosition(const MapPoint& pt, AIResource res, BuildingQuality size, unsigned radius,
                              int minimum = 1, unsigned borderReserve = 0);
    /// Finds a position for the desired building size (borderReserve like in FindBestPosition)
    MapPoint SimpleFindPosition(const MapPoint& pt, BuildingQuality size, unsigned radius,
                                unsigned borderReserve = 0) const;
    /// Platz für ein Gebäude mit einer Arbeitsweise aus Lua (Werkstatt oder eingebautes Gebäude mit rttr:SetBuilding):
    /// Sammler neben ihren Objekten, Minen am Erz, Plantagen, wo sie pflanzen können, sonst irgendwo
    MapPoint FindLuaWorkPosition(const MapPoint& around, BuildingType type, const civ::LuaWork& work, unsigned radius,
                                 unsigned borderReserve) const;
    /// Position for a workshop collecting map objects (civilization mode) with the most objects in its range
    MapPoint FindCollectorPosition(const MapPoint& around, BuildingType type, const civ::LuaWork& building,
                                   unsigned radius, unsigned borderReserve) const;
    /// Position for a mine of the civilization mode with the most of its ore in range of the miner
    MapPoint FindCustomMinePosition(const MapPoint& around, BuildingType type, ResourceType resource, unsigned radius,
                                    unsigned borderReserve) const;
    /// Position for a plantation of the civilization mode with the most places to plant (and harvest) in its range
    MapPoint FindPlantationPosition(const MapPoint& around, BuildingType type, const civ::LuaWork& building,
                                    unsigned radius, unsigned borderReserve) const;
    /// Find a position for a specific building around a given point
    MapPoint FindPositionForBuildingAround(BuildingType type, const MapPoint& around);
    /// Returns the position of the forester (finished or still under construction) that is
    /// responsible for supplying wood around `pt`, i.e. the closest forester within its
    /// effective planting radius (RES_RADIUS[Wood]). Returns MapPoint::Invalid() if no
    /// forester is close enough to serve this spot. This provides the single, unambiguous
    /// forester-assignment used both when placing and when removing woodcutters.
    MapPoint FindServingForesterPos(const MapPoint& pt) const;
    /// Counts how many woodcutters (finished or still under construction) are currently
    /// assigned to the forester at `foresterPos`, i.e. for how many woodcutters this
    /// forester is the closest one (see FindServingForesterPos).
    unsigned CountWoodcuttersServing(const MapPoint& foresterPos) const;
    /// Density in percent (0-100)
    unsigned GetDensity(MapPoint pt, AIResource res, int radius);
    /// Does some actions after a new military building is occupied
    void HandleNewMilitaryBuildingOccupied(MapPoint pt);
    /// Does some actions after a military building is lost
    void HandleMilitaryBuilingLost(MapPoint pt);
    /// Does some actions after a building is destroyed
    void HandleBuilingDestroyed(MapPoint pt, BuildingType bld);
    // Handle event "no more resources"
    void HandleNoMoreResourcesReachable(MapPoint pt, BuildingType bld);
    // A new ship has been built -> handle it
    void HandleShipBuilt(MapPoint pt);
    // A new road has been built -> handle it
    void HandleRoadConstructionComplete(MapPoint pt, Direction dir);
    // A road construction has failed -> handle it
    void HandleRoadConstructionFailed(MapPoint pt, Direction dir);
    // Handle border event
    void HandleBorderChanged(MapPoint pt);
    // Handle usual building finished
    void HandleBuildingFinished(MapPoint pt, BuildingType bld);

    void HandleExpedition(MapPoint pt);
    void HandleExpedition(const noShip& ship);
    // Handle chopped tree, test for new space
    void HandleTreeChopped(MapPoint pt);
    // Handle new colony
    void HandleNewColonyFounded(MapPoint pt);
    /// Lost land to another player
    void HandleLostLand(MapPoint pt);
    /// check expeditions (order new / cancel)
    void CheckExpeditions();
    /// if we have 1 complete forester but less than 1 military building and less than 2 buildingsites stop production
    void CheckForester();
    /// Destroys woodcutters that are surplus to a forester's quota of WOODCUTTERS_PER_FORESTER.
    /// This is needed because a forester can be built next to woodcutters that were originally
    /// placed for natural forest (or for a different, nearby forester); nothing else ever
    /// revisits that assignment, so without this the surplus woodcutters would stay forever.
    void PruneExcessForesterWoodcutters();
    /// stop/resume granitemine production
    void CheckGranitMine();
    /// Civilization mode: Choose the next technology to research if there is no current research
    /// or switch to an affordable one if the current research is stuck (no wares available)
    void CheckResearch(unsigned gf);
    /// Tries to attack the enemy
    void TryToAttack();
    /// sea attack
    void TrySeaAttack();
    /// checks if there is at least 1 sea id connected to the harbor spot with at least 2 harbor spots! when
    /// onlyempty=true there has to be at least 1 other free harborId
    bool HarborPosRelevant(HarborId harborId, bool onlyempty = false) const;
    /// Update BQ and farming ground around new building site + road
    void RecalcGround(MapPoint buildingPos, std::vector<Direction>& route_road);

    void SaveResourceMapsToFile();

    void InitReachableNodes();
    void IterativeReachableNodeChecker(std::queue<MapPoint> toCheck);
    void UpdateReachableNodes(const std::vector<MapPoint>& pts);

    /// disconnects 'inland' military buildings from road system(and sends out soldiers), sets stop gold, uses the
    /// upgrade building (order new private, kick out general)
    void MilUpgradeOptim();
    /// Besatzungsregler eines Militärgebäudes: Rekruten (Rang 0) und alle höheren Ränge. Schickt nur, was sich ändert
    void SetTroopLimits(const nobMilitary& building, unsigned recruits, unsigned others);

    void SetFarmedNodes(MapPoint pt, bool set);
    /// Hält den Umkreis eines Köhlers von Gebäuden und ihren Fahnen frei oder gibt ihn wieder her
    void SetCharburnerNodes(MapPoint pt, bool set);
    /// Hält die Umkreise aller Bauernhöfe und Köhler frei, außer dem an `except`
    void KeepFieldsFree(MapPoint except = MapPoint::Invalid());
    // removes a no longer used road(and its flags) returns true when there is a building at the flag that might need a
    // new connection
    bool RemoveUnusedRoad(const noFlag& startFlag, helpers::OptionalEnum<Direction> excludeDir, bool firstflag = true,
                          bool allowcircle = true, bool keepstartflag = false);
    // finds all unused flags and roads, removes flags or reconnects them as neccessary
    void RemoveAllUnusedRoads(MapPoint pt);
    /// Schließt Baustellen ohne Weg zu einem Lager an und reißt sie nach MAX_UNCONNECTED_MINUTES ab
    void CheckForUnconnectedBuildingSites(unsigned gf);
    // check if there are free soldiers (in hq/storehouses)
    unsigned SoldierAvailable(int rank = -1);

    bool HuntablesinRange(MapPoint pt, unsigned min);
    /// At least `min` animals to hunt that a hunter at the point can reach (no rule about other hunters)
    bool AnimalsInRange(MapPoint pt, unsigned min);

    bool ValidTreeinRange(MapPoint pt);

    bool ValidStoneinRange(MapPoint pt);

    bool ValidFishInRange(MapPoint pt);

    bool WarehouseOrHarborNearby(MapPoint pt, unsigned maxDistance) const;

    void ExecuteLuaConstructionOrder(MapPoint pt, BuildingType bt, bool forced = false);

    bool NoEnemyHarbor();

    MapPoint UpgradeBldPos;

private:
    /// The current job the AI is working on
    std::unique_ptr<AIJob> currentJob;
    /// List of coordinates at which military buildings should be
    std::list<MapPoint> milBuildings;
    /// List of coordinates at which military buildingsites should be
    std::list<MapPoint> milBuildingSites;
    /// Nodes containing some information about every map node
    AIMap aiMap;
    /// Resource maps, containing a rating for every map point concerning a resource
    helpers::EnumArray<AIResourceMap, AIResource> resourceMaps;

    unsigned attack_interval;
    /// Civilization mode: Last checked research and its paid amount to detect stuck research
    std::optional<unsigned> lastResearchTech_;
    unsigned lastResearchPaid_ = 0;
    unsigned lastResearchProgressGF_ = 0;
    unsigned build_interval;
    int isInitGfCompleted;
    /// resigned yes/no
    bool defeated;
    /// Whether new recruits (rank 0 / "Schütze") are currently funneled exclusively into the central upgrade
    /// building (see MilUpgradeOptim). Turned on once we have more than 1 coin in storage and only turned off
    /// again once we have less than 1 (i.e. 0) - this hysteresis avoids flipping the troop limit back and forth
    /// every time MilUpgradeOptim runs while storage sits right at the threshold.
    bool recruitFunnelActive = false;
    AIEventManager eventManager;
    /// Civilization mode: new AI (perception, economic model, plan of the production buildings). Declared before the
    /// building planner, which asks it for the plan (also in its constructor)
    std::unique_ptr<civai::CivAI> civAI_;
    std::unique_ptr<civai::EconomyPlanner> economyPlanner_;
    /// So lange darf eine Baustelle ohne Weg zu einem Lager sein, bevor sie abgerissen wird
    static constexpr unsigned MAX_UNCONNECTED_MINUTES = 5;
    /// Baustellen ohne Weg zu einem Lager und seit welchem Spielschritt (CheckForUnconnectedBuildingSites)
    std::map<MapPoint, unsigned, MapPointLess> unconnectedSites_;
    std::unique_ptr<BuildingPlanner> bldPlanner;
    std::unique_ptr<AIConstruction> construction;

public:
    const civai::CivAI* GetCivAI() const { return civAI_.get(); }
    /// Civilization mode: planner of the production buildings (priority list), nullptr before it is created
    const civai::EconomyPlanner* GetEconomyPlanner() const { return economyPlanner_.get(); }
    civai::EconomyPlanner* GetEconomyPlanner() { return economyPlanner_.get(); }
    /// Places a building site at the point and connects it to the roads (the caller checked everything else)
    bool PlaceBuilding(BuildingType type, MapPoint pos);
    /// Eine Baustelle des Planers fand keinen Anschluss an das Straßennetz und wurde abgerissen (Jobs.cpp)
    void OnPlannerSiteNotConnected(BuildingType type, MapPoint pos);
    /// Civilization mode: place for a harvester beside the renewer planted for it (the source in its reach does not
    /// count): the nearest place within `radius` of the renewer
    MapPoint FindHarvesterPositionBeside(BuildingType type, const MapPoint& renewerPos, unsigned radius);
    /// The best place for the resource around the point (like FindBestPosition) that also fulfills `condition`. The
    /// places tried and not fitting are skipped (at most `maxTries`)
    template<class T_Condition>
    MapPoint FindBestPositionWhere(const MapPoint& pt, AIResource res, BuildingQuality size, unsigned radius,
                                   unsigned borderReserve, const T_Condition& condition, unsigned maxTries = 8);
    /// Bester Platz für ein Militärgebäude im Umkreis von 15 um den Punkt: der mit dem meisten fremden Land in 5
    /// Feldern (Borderland). Nie im Umkreis von 4 um ein anderes Militärgebäude (Regel des Spiels: Der Bauauftrag
    /// schlüge fehl). `condition`: weitere Bedingung an den Platz (leer: keine). Erfüllt der beste Platz sie nicht,
    /// zählt der nächste
    MapPoint FindMilitaryPosition(BuildingType type, const MapPoint& around,
                                  const std::function<bool(MapPoint)>& condition = nullptr);
    /// Civilization mode: place for a forester in reach of the woodcutter at the point, not within the distance of the
    /// points to avoid (clearing woodcutters and charburners: their radius plus the radius of the forester). radius >
    /// 0: within this radius of the point instead (a forester for a woodcutter which has no place yet)
    MapPoint FindForesterPosition(const MapPoint& woodcutterPos,
                                  const std::vector<std::pair<MapPoint, unsigned>>& avoid, unsigned radius = 0);
    /// Civilization mode: the places for a building of the type within `radius` of the point, the nearest first.
    /// Checked: reachable, own territory, building quality, no fields of farms and charburners, no site ordered there,
    /// not at a harbor place, not in the border reserve of the type
    std::vector<MapPoint> GetPlacesAround(BuildingType type, const MapPoint& around, unsigned radius);
    /// Civilization mode: the rules of the old AI that stay for the place of a building (Nutzer, 2026-11-17): a
    /// hunter reaches at least 9 animals, a quarry and a fishery reach their stones and fish, a storehouse is 15 away
    /// from other warehouses, farm and charburner have space to plant
    bool IsPlaceAllowed(BuildingType type, const MapPoint& pt);

private:
    Subscription subBuilding, subExpedition, subResource, subRoad, subShip, subBQ;
    std::vector<MapPoint> nodesWithOutdatedBQ;
};

} // namespace AIJH

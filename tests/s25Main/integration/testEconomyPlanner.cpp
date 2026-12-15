// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/AIPlayer.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/civ/EconomyPlanner.h"
#include "buildings/WorkTimeMeasure.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/Inventory.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ToolConsts.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

// Planner of the production buildings of the civilization mode: the priority list (DESIGN.md "Neufassung der
// Planung"). A small chain: the pit collects loam from deposits, the kiln makes clay of loam, the research costs clay
BOOST_AUTO_TEST_SUITE(EconomyPlannerSuite)

namespace {
WareDesc makeWare(const std::string& name)
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.look = "Stones";
    desc.transport = "Stones";
    return desc;
}

WorkshopDesc makeWorkshop(const std::string& name)
{
    WorkshopDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.size = "small";
    desc.cost = {{{"Boards"}, 2}};
    desc.look = "Quarry";
    desc.worker.title = name + "Worker";
    desc.worker.look = "Stonemason";
    desc.workTime = 200;
    return desc;
}

/// Lehm (Ware 0) sammelt die Grube (Werkstatt 0) von Vorkommen (Kartenobjekt 0), Ton (Ware 1) macht der Brennofen
/// (Werkstatt 1) aus Lehm. Die Technologie "pottery" kostet 5 Ton (oder `techCost`)
WorldDescription makeDesc(const decltype(TechnologyDesc::cost)& techCost = {{"Clay", 5}})
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("Loam"));
    desc.wares.push_back(makeWare("Clay"));
    MapObjectDesc deposit;
    deposit.name = "LoamDeposit";
    deposit.title = "LoamDepositTitle";
    deposit.sizes = 2;
    deposit.look = "Granite1";
    desc.mapObjects.push_back(deposit);
    WorkshopDesc pit = makeWorkshop("Pit");
    pit.collectObject = "LoamDeposit";
    pit.collectRadius = 6;
    pit.outputs = {{"Loam"}};
    desc.workshops.push_back(pit);
    WorkshopDesc kiln = makeWorkshop("Kiln");
    kiln.inputs = {InputDesc{{"Loam"}}};
    kiln.outputs = {{"Clay"}};
    desc.workshops.push_back(kiln);
    TechnologyDesc tech;
    tech.name = "pottery";
    tech.title = "Pottery";
    tech.cost = techCost;
    desc.technologies.add(tech);
    return desc;
}

constexpr GoodType LOAM = GoodType::Custom0;
/// Trees of a forest a woodcutter is placed at by the rules of the old AI (without a forester it needs a wood density
/// of 8 % in radius 7)
constexpr unsigned FOREST = 18;
const GoodType CLAY = getCustomGood(1);
const BuildingType PIT = getCustomBuilding(0);
const BuildingType KILN = getCustomBuilding(1);

struct PlannerFixture : public WorldWithGCExecution<1, 32, 32>
{
    std::unique_ptr<AIPlayer> ai;

    /// Start the civilization mode with the game data. Construction material, helpers and builders in the HQ
    void startGame(const WorldDescription& desc, unsigned numBoards = 40, unsigned numBuilders = 5)
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        hq().AddToInventory(GoodCounts::make(GoodType::Boards, numBoards), true);
        hq().AddToInventory(GoodCounts::make(GoodType::Stones, 40), true);
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 30), true);
        hq().AddToInventory(PeopleCounts::make(Job::Builder, numBuilders), true);
    }
    /// Create the AI after the map is prepared (it scans the map at the start). The planner exists after the
    /// initialization of the AI, it did not plan yet
    void startAI()
    {
        world.InitAfterLoad();
        ai = AIFactory::Create(AI::Info(AI::Type::Default, AI::Level::Hard), curPlayer, world);
        for(unsigned gf = 0; gf < 15; gf++)
        {
            em.ExecuteNextGF();
            ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
        }
        BOOST_TEST_REQUIRE(planner());
        executeCommands();
    }
    /// One planning step and the commands of the AI. Mit der Umgebungsvariable PLANNER_REPORT schreibt jeder Schritt
    /// den Bericht des Planers ins Testprotokoll (zur Fehlersuche, z. B. PLANNER_REPORT=1 mit --log_level=message)
    void step()
    {
        planner()->Step();
        executeCommands();
        if(std::getenv("PLANNER_REPORT"))
            BOOST_TEST_MESSAGE(planner()->GetReport());
    }
    /// Let the game and the AI run
    void runAI(unsigned numGFs)
    {
        for(unsigned gf = 0; gf < numGFs; gf++)
        {
            em.ExecuteNextGF();
            ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
            if(gf % 5 == 4)
                executeCommands();
        }
    }
    void executeCommands()
    {
        for(gc::GameCommandPtr& gc : ai->FetchGameCommands())
            gc->Execute(world, curPlayer);
    }

    nobBaseWarehouse& hq() { return *world.GetPlayer(curPlayer).GetHQ(); }
    /// Die Ware in der Gesamtverteilung anhalten (vom Spieler im Fenster der Gesamtverteilung, nicht nach Überschuss):
    /// Ihre fertigen Erzeuger sind von der Gesamtverteilung angehalten
    void pauseInDistribution(GoodType good)
    {
        const civ::WareDistribution& distribution = world.GetPlayer(curPlayer).GetWareDistribution();
        civ::WareSetting setting = distribution.GetSetting(good);
        setting.autoPause = false;
        setting.paused = true;
        BOOST_TEST_REQUIRE(this->SetWareDistribution(distribution.UsesForecast(), {{good, setting}}));
        civ::updateDistribution(world, curPlayer);
    }
    civai::EconomyPlanner* planner() { return static_cast<AIJH::AIPlayerJH&>(*ai).GetEconomyPlanner(); }
    const civai::WareStatus& ware(GoodType good) { return planner()->GetWareStatus(good); }

    /// Map objects (deposits, trees) in the territory near the HQ
    void placeDeposits(Position offset = Position(4, 4))
    {
        for(const Position delta : {Position(0, 0), Position(1, 0), Position(0, 1)})
            placeObject(offset + delta, [](MapPoint pt) { return new noDeposit(pt, 0, 1); });
    }
    void placeTrees(Position offset, unsigned num)
    {
        static const std::vector<Position> deltas = {{0, 0}, {1, 0},  {0, 1},  {1, 1},  {-1, 0}, {0, -1},
                                                     {2, 0}, {0, 2},  {-1, 1}, {2, 1},  {1, 2},  {-1, -1},
                                                     {2, 2}, {-2, 0}, {0, -2}, {-2, 1}, {3, 0},  {0, 3}};
        BOOST_TEST_REQUIRE(num <= deltas.size());
        for(unsigned i = 0; i < num; i++)
            placeObject(offset + deltas[i], [](MapPoint pt) { return new noTree(pt, 0, 3); });
    }
    template<class T_Create>
    void placeObject(Position offset, const T_Create& create)
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        BOOST_TEST_REQUIRE(world.GetNode(pt).owner == curPlayer + 1u);
        world.DestroyNO(pt, false);
        world.SetNO(pt, create(pt));
        world.RecalcBQAroundPointBig(pt);
    }

    std::vector<const civai::Order*> list() { return planner()->GetList(); }
    /// The construction costs of a ware alone of the orders that are not placed and not blocked (waiting for
    /// resources is no block): what the orders of the list plan of it (a blocked order counts for nothing)
    double costsOfUnblockedOrders(GoodType good)
    {
        double result = 0;
        for(const civai::Order* order : list())
        {
            if(!civai::EconomyPlanner::IsPlanned(*order))
                continue;
            for(const CostEntry& entry : BUILDING_COSTS[order->building])
            {
                if(entry.wares.size() == 1u && entry.wares.front() == good)
                    result += entry.amount;
            }
        }
        return result;
    }
    /// Position of the order in the list, -1 if not there
    int findOrder(BuildingType bld)
    {
        const std::vector<const civai::Order*> orders = list();
        for(unsigned i = 0; i < orders.size(); i++)
        {
            if(orders[i]->building == bld)
                return static_cast<int>(i);
        }
        return -1;
    }
    const civai::Order& getOrder(BuildingType bld)
    {
        const int idx = findOrder(bld);
        BOOST_TEST_REQUIRE(idx >= 0);
        return *list()[idx];
    }
    MapPoint findSite(BuildingType bld)
    {
        for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        {
            if(site->GetBuildingType() == bld)
                return site->GetPos();
        }
        return MapPoint::Invalid();
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(NeedOrdersTheChainFromTheBottom, PlannerFixture)
{
    startGame(makeDesc());
    placeDeposits();
    startAI();
    // Die Forschung fragt 5 Ton an, keiner ist da und nichts stellt Ton her: Bedarf (Nutzer, 2026-12-14)
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST((ware(CLAY).state == civai::SupplyState::Shortage));
    BOOST_TEST(ware(CLAY).openDemand == 5u);
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) == 0.5);
    BOOST_TEST(!planner()->IsProducible(CLAY));
    // Der Brennofen macht Ton aus Lehm: der Pflichtauftrag des Bedarfs. Nichts stellt Lehm her: Der Brennofen verplant
    // ihn, das ist ein Bedarf an Lehm. Die Grube wird für den Brennofen bestellt und steht über ihm
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.kind == civai::OrderKind::Needed));
    BOOST_TEST((kiln.cause == civai::OrderCause::Need));
    BOOST_TEST(kiln.mandatory);
    BOOST_TEST((kiln.forWare == CLAY));
    BOOST_TEST((kiln.usesWare == GoodType::Nothing));
    BOOST_TEST((kiln.state == civai::OrderState::Waiting));
    BOOST_TEST(kiln.reason.find("Eingang fehlt") == 0u);
    const civai::Order& pit = getOrder(PIT);
    BOOST_TEST(pit.parent == kiln.id);
    BOOST_TEST((pit.cause == civai::OrderCause::Need));
    BOOST_TEST((pit.kind == civai::OrderKind::Needed));
    BOOST_TEST(pit.mandatory);
    BOOST_TEST((pit.forWare == LOAM));
    BOOST_TEST(findOrder(PIT) < findOrder(KILN));

    // Next step: the pit is placed. The kiln follows at once, beside the site of the pit (not once the pit works)
    step();
    BOOST_TEST((getOrder(PIT).state == civai::OrderState::Placed));
    const MapPoint pitPos = findSite(PIT);
    BOOST_TEST_REQUIRE(pitPos.isValid());
    if(!findSite(KILN).isValid())
        step();
    const MapPoint kilnPos = findSite(KILN);
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    BOOST_TEST(world.CalcDistance(pitPos, kilnPos) <= 4u);
    // What the sites will make counts: the clay is not short anymore, no second kiln
    step();
    step();
    BOOST_TEST((ware(CLAY).state != civai::SupplyState::Shortage));
    unsigned numKilns = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        numKilns += site->GetBuildingType() == KILN ? 1u : 0u;
    BOOST_TEST(numKilns == 1u);
}

BOOST_FIXTURE_TEST_CASE(EnoughStockIsNoShortageButANeed, PlannerFixture)
{
    // Die Forschung fragt 5 Ton an, 40 sind da: Die Prognose (Bestand minus angefragt, plus was hergestellt wird, minus
    // was verbraucht wird) ist nicht negativ, kein Mangel. Aber Ton wird verbraucht und nichts stellt ihn her: Bedarf,
    // der Bestand zählt nicht (Nutzer, 2026-12-14). Der Brennofen ist benötigt
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(CLAY, 40), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST(ware(CLAY).openDemand == 5u);
    BOOST_TEST(ware(CLAY).forecast == 35.);
    BOOST_TEST((ware(CLAY).state != civai::SupplyState::Shortage));
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) == 0.5);
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.cause == civai::OrderCause::Need));
    BOOST_TEST((kiln.kind == civai::OrderKind::Needed));
}

BOOST_FIXTURE_TEST_CASE(NoWayShowsTheReason, PlannerFixture)
{
    // No deposits: the kiln cannot get loam
    startGame(makeDesc());
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.state == civai::OrderState::Blocked));
    BOOST_TEST_INFO(kiln.reason);
    BOOST_TEST(kiln.reason.find("kein Weg zu") == 0u);
    BOOST_TEST(kiln.reason.find("nicht im Gebiet: LoamDeposit") != std::string::npos);
    BOOST_TEST(findOrder(PIT) == -1);
    // Nothing changed: it stays blocked and nothing is placed
    step();
    BOOST_TEST((getOrder(KILN).state == civai::OrderState::Blocked));
    BOOST_TEST(world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites().empty());
}

BOOST_FIXTURE_TEST_CASE(SurplusOfANormalProductIsExpanding, PlannerFixture)
{
    // 20 Lehm, und niemand verbraucht ihn: Überschuss (mehr als der Mindestbestand von 8). Ton ist normal (keine
    // Forschung): kein Problem, der Brennofen darf nur expandieren (jedes Gebäude darf expandieren, Nutzer 2026-12-14).
    // Keine Bretter: Er bleibt in der Liste
    startGame(makeDesc(), 0);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    BOOST_TEST((ware(LOAM).state == civai::SupplyState::Surplus));
    BOOST_TEST((ware(CLAY).state == civai::SupplyState::Normal));
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.kind == civai::OrderKind::Expanding));
    BOOST_TEST((kiln.forWare == CLAY));
    BOOST_TEST((kiln.usesWare == LOAM));
    BOOST_TEST_INFO(kiln.reason);
    BOOST_TEST(kiln.reason.find("Boards fehlt") == 0u);
    // With boards it is placed and leaves the list
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 2), true);
    step();
    BOOST_TEST(findSite(KILN).isValid());
}

BOOST_FIXTURE_TEST_CASE(EveryBuildingMayExpand, PlannerFixture)
{
    // Die Liste in ai.lua ist entfallen (Nutzer, 2026-12-14): Der Brennofen expandiert für den normalen Ton mit dem
    // Lehm im Überschuss, er wird platziert und verlässt die Liste
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    BOOST_TEST(findSite(KILN).isValid());
    BOOST_TEST(findOrder(KILN) == -1);
}

BOOST_FIXTURE_TEST_CASE(SurplusIsUsedForAShortProduct, PlannerFixture)
{
    // Clay is short (research), loam in surplus: the needed kiln is the producer. The surplus is there for it: no pit
    // (no deposits anyway), the kiln is placed
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.kind == civai::OrderKind::Needed));
    BOOST_TEST((kiln.cause == civai::OrderCause::Need));
    BOOST_TEST((kiln.state == civai::OrderState::Placed));
    BOOST_TEST(findSite(KILN).isValid());
}

BOOST_FIXTURE_TEST_CASE(HarvestersOfDepositsExpand, PlannerFixture)
{
    // Die Grube sammelt Vorkommen (Kartenobjekte aus Lua): Wie Holzfäller und Steinbrüche räumt sie sie ab, unabhängig
    // vom Bestand. Die Forschung kostet Lehm (nicht gesetzt): Ton hat keine Verwendung, kein Brennofen expandiert dafür
    // und verplant Lehm
    startGame(makeDesc({{"Loam", 5}}), 0);
    placeDeposits();
    startAI();
    step();
    const civai::Order& pit = getOrder(PIT);
    BOOST_TEST((pit.kind == civai::OrderKind::Expanding));
    BOOST_TEST((pit.cause == civai::OrderCause::Deposits));
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 2), true);
    step();
    BOOST_TEST(findSite(PIT).isValid());
}

BOOST_FIXTURE_TEST_CASE(ExpandingOrdersArePlacedAndLeaveTheList, PlannerFixture)
{
    startGame(makeDesc({{"Loam", 5}}));
    placeDeposits();
    startAI();
    step();
    BOOST_TEST(findSite(PIT).isValid());
    // Expanding orders have no start-up time
    BOOST_TEST(findOrder(PIT) == -1);
}

BOOST_FIXTURE_TEST_CASE(FullStorageAllowsOnlyNeededOrders, PlannerFixture)
{
    // The HQ holds 85 wares and has 80 (40 boards, 40 stones): more than 90 %. The pit (expanding) must wait, a
    // storehouse is ordered
    WorldDescription desc = makeDesc();
    desc.warehouseCapacity = {{"Headquarters", 85}};
    startGame(desc);
    placeDeposits();
    startAI();
    step();
    BOOST_TEST(planner()->IsStorageFull());
    const civai::Order& pit = getOrder(PIT);
    BOOST_TEST_INFO(pit.reason);
    BOOST_TEST(pit.reason.find("Lager voll (80 von 85)") == 0u);
    BOOST_TEST(!findSite(PIT).isValid());
    // Its place is searched by the rules of the old AI (no other warehouse within 15 of the center): none in this
    // small world
    const civai::Order& storehouse = getOrder(BuildingType::Storehouse);
    BOOST_TEST((storehouse.kind == civai::OrderKind::Needed));
    BOOST_TEST((storehouse.cause == civai::OrderCause::Storage));
}

BOOST_FIXTURE_TEST_CASE(NoPlaceOrdersAMilitaryBuilding, PlannerFixture)
{
    // The storage is full, the storehouse finds no place (15 away from the HQ is outside the territory): a needed
    // military building is ordered for it (Schritt 3). It is placed at the border once a soldier is free. Without a
    // problem one expanding military building is in the list too
    WorldDescription desc = makeDesc();
    desc.warehouseCapacity = {{"Headquarters", 85}};
    startGame(desc);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 5), true);
    placeDeposits();
    startAI();
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& storehouse = getOrder(BuildingType::Storehouse);
    BOOST_TEST_REQUIRE((storehouse.state == civai::OrderState::Blocked));
    BOOST_TEST(storehouse.reason.find("kein Bauplatz") == 0u);
    const unsigned storehouseId = storehouse.id;
    const auto isFor = [&](const civai::Order* order) {
        return order->cause == civai::OrderCause::Territory && order->parent == storehouseId;
    };
    const std::vector<const civai::Order*> orders = list();
    const auto military = std::find_if(orders.begin(), orders.end(), isFor);
    BOOST_TEST_REQUIRE((military != orders.end()));
    const civai::Order& militaryOrder = **military;
    BOOST_TEST((militaryOrder.kind == civai::OrderKind::Needed));
    BOOST_TEST((militaryOrder.territory == civai::TerritoryNeed::Place));
    BOOST_TEST(BuildingProperties::IsMilitary(militaryOrder.building));
    BOOST_TEST(helpers::contains_if(orders, [](const civai::Order* order) {
        return order->cause == civai::OrderCause::Territory && order->territory == civai::TerritoryNeed::Expansion
               && order->kind == civai::OrderKind::Expanding;
    }));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    bool placed = false;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        placed |= BuildingProperties::IsMilitary(site->GetBuildingType());
    BOOST_TEST(placed);
}

BOOST_FIXTURE_TEST_CASE(PlansWithAWarehouseFromLua, PlannerFixture)
{
    // A warehouse defined in lua (workshop 2) is no production building: the AI plans around it
    WorldDescription desc = makeDesc();
    WorkshopDesc shed;
    shed.name = "Shed";
    shed.title = "ShedTitle";
    shed.size = "small";
    shed.cost = {{{"Boards"}, 2}};
    shed.look = "Storehouse";
    shed.warehouseCapacity = 50;
    shed.warehouseWares = {{"Boards"}};
    desc.workshops.push_back(shed);
    startGame(desc);
    placeDeposits();
    BuildingFactory::CreateBuilding(world, getCustomBuilding(2), world.MakeMapPoint(hqPos + Position(-4, 2)), curPlayer,
                                    Nation::Romans);
    startAI();
    BOOST_TEST(!planner()->IsManaged(getCustomBuilding(2)));
    for(unsigned i = 0; i < 5; i++)
        step();
    runAI(600);
    BOOST_TEST(findSite(PIT).isValid());
    BOOST_TEST(findOrder(getCustomBuilding(2)) == -1);
}

BOOST_FIXTURE_TEST_CASE(BuildingLimitDependsOnTheLand, PlannerFixture)
{
    // Grenze: Basis 0 + 1 je Fläche von 331 Knoten (das Land des HQ): eine Grube. Die zweiten Vorkommen liegen
    // außerhalb der Reichweite der ersten Grube (eine zweite Grube bekommt ein freies Vorkommen, L2). Ton hat keine
    // Verwendung: Kein Brennofen verplant Lehm
    WorldDescription desc = makeDesc({{"Loam", 5}});
    desc.aiBuildingLimitBase = 0;
    desc.aiBuildingLimitPerArea = 1;
    desc.aiBuildingLimitAreaSize = 331;
    startGame(desc);
    placeDeposits();
    placeDeposits(Position(-5, -4));
    startAI();
    BOOST_TEST(planner()->GetBuildingLimit() == 1u);
    step();
    BOOST_TEST_REQUIRE(findSite(PIT).isValid());
    step();
    const civai::Order& order = getOrder(PIT);
    BOOST_TEST_INFO(order.reason);
    BOOST_TEST(order.reason == "Höchstzahl erreicht: 1 von 1");
    BOOST_TEST(world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites().size() == 1u);
}

BOOST_FIXTURE_TEST_CASE(BuildingLimitCountsOnlyWholeAreas, PlannerFixture)
{
    // Less land than one area: only the base counts (no "at least 1 area")
    WorldDescription desc = makeDesc();
    desc.aiBuildingLimitBase = 2;
    desc.aiBuildingLimitPerArea = 3;
    desc.aiBuildingLimitAreaSize = 100000;
    startGame(desc);
    startAI();
    BOOST_TEST(planner()->GetBuildingLimit() == 2u);
}

BOOST_FIXTURE_TEST_CASE(OneExpandingOrderPerBuildingType, PlannerFixture)
{
    // The carver makes two knowledge media, both in normal state, and is in the list of ai.lua: one expanding order,
    // not one per medium
    WorldDescription desc = makeDesc();
    for(unsigned i = 0; i < 2; i++)
    {
        WareDesc ware = makeWare(i == 0 ? "CarvedL" : "CarvedI");
        ware.kind = {"Carved"};
        ware.knowledge[i] = 1;
        desc.wares.push_back(ware);
    }
    WorkshopDesc carver = makeWorkshop("Carver");
    carver.outputs = {{"Carved"}};
    carver.outputChoice = "knowledge";
    desc.workshops.push_back(carver);
    startGame(desc);
    startAI();
    step();
    // Placed right away (expanding orders leave the list): one site, not two
    unsigned numCarvers = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        numCarvers += site->GetBuildingType() == getCustomBuilding(2) ? 1 : 0;
    BOOST_TEST(numCarvers == 1u);
}

BOOST_FIXTURE_TEST_CASE(NeededOrderKeepsItsMaterial, PlannerFixture)
{
    WorldDescription desc = makeDesc();
    desc.workshops[0].cost = {{{"Boards"}, 5}};
    // 3 boards: not enough for the pit
    startGame(desc, 3);
    placeDeposits();
    startAI();
    AIJH::AIConstruction& construction = static_cast<AIJH::AIPlayerJH&>(*ai).GetConstruction();
    BOOST_TEST_REQUIRE(construction.HasMaterialFor(BuildingType::Woodcutter));
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    {
        const civai::Order& pit = getOrder(PIT);
        BOOST_TEST((pit.state == civai::OrderState::Blocked));
        BOOST_TEST_INFO(pit.reason);
        // Exactly what is missing and why
        BOOST_TEST(pit.reason.find("Boards fehlt: 5 nötig, 3 frei (Lager 3") == 0u);
        // It waits for material (no block): its costs are planned
        BOOST_TEST(civai::EconomyPlanner::WaitsForResources(pit));
        BOOST_TEST(ware(GoodType::Boards).planned == costsOfUnblockedOrders(GoodType::Boards));
        BOOST_TEST(ware(GoodType::Boards).planned >= 5.);
        // The 3 boards are kept for the pit: the old AI cannot use them for other buildings (e.g. military buildings)
        BOOST_TEST(!construction.HasMaterialFor(BuildingType::Woodcutter));
        BOOST_TEST(world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites().empty());
    }
    // Now the boards are short: the sawmill for them is blocked (no trees, no way to wood). It counts for nothing
    // (Nutzer, 2026-11-17), its stones are not planned. The boards never come: the pit is a dead end (Konzept
    // "Problemlösung"). It holds nothing, its way gets a mark, it is removed, the 3 boards are free again
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& sawmill = getOrder(BuildingType::Sawmill);
    BOOST_TEST((sawmill.state == civai::OrderState::Blocked));
    BOOST_TEST((sawmill.retry.kind == civai::RetryCondition::Kind::NoWay));
    BOOST_TEST(!civai::EconomyPlanner::IsPlanned(sawmill));
    BOOST_TEST(ware(GoodType::Stones).plannedByOrders == costsOfUnblockedOrders(GoodType::Stones));
    BOOST_TEST(findOrder(PIT) == -1);
    BOOST_TEST(construction.HasMaterialFor(BuildingType::Woodcutter));
    const std::string report = planner()->GetReport();
    BOOST_TEST(report.find("Sackgassen:") != std::string::npos);
    BOOST_TEST(report.find(" Vermerke") != std::string::npos);
    // Boards come (here: put into the warehouse): the mark is gone, the pit is ordered again and placed
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 2), true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST((getOrder(PIT).state == civai::OrderState::Placed));
    BOOST_TEST(findSite(PIT).isValid());
}

BOOST_FIXTURE_TEST_CASE(DeadEndUsesAnotherWay, PlannerFixture)
{
    // Ton kommt vom Brennofen (Lehm der Grube) oder vom Tonmacher (ohne Eingänge: ein neues Gebäude weniger, der
    // bessere Weg). Der Tonmacher kostet Glas, nichts stellt Glas her: Er wird nie gebaut. Der Planer erkennt die
    // Sackgasse (Konzept "Problemlösung"): Sein Weg bekommt einen Vermerk für den Ton (Bedarf), sein Auftrag geht, der
    // Ton kommt vom Brennofen
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Glass"));
    WorkshopDesc maker = makeWorkshop("ClayMaker");
    maker.outputs = {{"Clay"}};
    maker.cost = {{{"Glass"}, 2}};
    desc.workshops.push_back(maker);
    const BuildingType MAKER = getCustomBuilding(2);
    const GoodType GLASS = getCustomGood(2);
    startGame(desc);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findOrder(MAKER) >= 0);
    BOOST_TEST(findOrder(KILN) == -1);
    // Der Ton kommt dann vom Brennofen: ein Auftrag des Bedarfs, oder der für den Ton expandierende Brennofen ist schon
    // platziert (seine Baustelle zählt für den Bedarf)
    const auto kilnComes = [&]() { return findOrder(KILN) >= 0 || findSite(KILN).isValid(); };
    for(unsigned i = 0; i < 4 && !kilnComes(); i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(MAKER) == -1);
    BOOST_TEST(kilnComes());
    BOOST_TEST(planner()->HasDeadEndForShortage({CLAY}, MAKER, CLAY));
    BOOST_TEST(planner()->GetReport().find("ClayMaker (Clay") != std::string::npos);
    // Glass comes (here: put into the warehouse): the cause is gone, the mark goes
    hq().AddToInventory(GoodCounts::make(GLASS, 2), true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planner()->HasDeadEndForShortage({CLAY}, MAKER, CLAY));
}

BOOST_FIXTURE_TEST_CASE(ShortagesAreEvaluatedWithTheBuildingMaterialFactor, PlannerFixture)
{
    // Eine Baustelle der Grube ohne Straße fragt ihre 8 Bretter an, 9 liegen im Lager. Dazu verplanen die
    // expandierenden Aufträge Bretter (der Brennofen für den Lehm-Überschuss der kommenden Grube, die Farm, ein
    // Militärgebäude: 7). Prognose 9 - 8 - 7 = -6: Mangel. Die Bewertung der Mängel zählt alle Baukosten x
    // BUILDING_MATERIAL_FACTOR (0,5): 9 - 7,5 = 1,5, kein Mangel, kein Sawmill aus dem Mangel (Nutzer, 2026-11-21). Die
    // Prognose selbst bleibt (Bericht, Liste, Gesamtverteilung). Den Bedarf kümmert das nicht: Bretter werden
    // verbraucht und nichts stellt sie her, ein Sawmill für den Bedarf (Nutzer, 2026-12-14: Baukosten zählen voll)
    WorldDescription desc = makeDesc();
    desc.workshops[0].cost = {{{"Boards"}, 8}};
    startGame(desc, 9);
    startAI();
    bool sitePlaced = false;
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            world.SetBuildingSite(PIT, pt, curPlayer);
            sitePlaced = true;
            break;
        }
    }
    BOOST_TEST_REQUIRE(sitePlaced);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::WareStatus& boards = ware(GoodType::Boards);
    BOOST_TEST(boards.openDemand == 8.);
    BOOST_TEST(std::abs(boards.forecast - (9. - boards.openDemand - boards.planned)) < 0.01);
    constexpr double factor = civai::EconomyPlanner::BUILDING_MATERIAL_FACTOR;
    BOOST_TEST(std::abs(boards.evaluated - (9. - factor * (boards.openDemand + boards.planned))) < 0.01);
    BOOST_TEST((boards.state == civai::SupplyState::Shortage));
    BOOST_TEST(!boards.evaluatedShortage);
    BOOST_TEST(!helpers::contains_if(list(), [](const civai::Order* order) {
        return order->building == BuildingType::Sawmill && order->cause == civai::OrderCause::Shortage;
    }));
    BOOST_TEST(planner()->GetNeedPerMinute({GoodType::Boards}) >= 0.8);
    BOOST_TEST((getOrder(BuildingType::Sawmill).cause == civai::OrderCause::Need));
    // The distribution of all wares counts the construction costs fully: its forecast is the one of the planner
    civ::updateDistribution(world, curPlayer);
    BOOST_TEST(world.GetPlayer(curPlayer).GetWareDistribution().GetNumber(GoodType::Boards)
               == std::llround(boards.forecast * 100));
}

BOOST_FIXTURE_TEST_CASE(PlannedDemandGoesToTheGame, PlannerFixture)
{
    // The pit waits for its boards: its construction costs are planned. The AI sends them to the game, the distribution
    // of all wares counts them fully: its forecast is the one of the planner (Nutzer, 2026-11-21)
    WorldDescription desc = makeDesc();
    desc.workshops[0].cost = {{{"Boards"}, 5}};
    startGame(desc, 3);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    // One step: in the next one the boards are short and cannot be made (no trees), the pit would be a dead end
    step();
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::WaitsForResources(getOrder(PIT)));
    civ::WareDistribution& distribution = world.GetPlayer(curPlayer).GetWareDistribution();
    unsigned boards = 0;
    for(const civ::PlannedDemand& demand : distribution.GetPlanned())
    {
        if(demand.wares == std::vector<GoodType>{GoodType::Boards})
            boards += demand.amount;
    }
    BOOST_TEST(boards == ware(GoodType::Boards).plannedByOrders);
    BOOST_TEST(boards >= 5u);
    BOOST_TEST(distribution.UsesForecast());
    civ::updateDistribution(world, curPlayer);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(distribution.GetNumber(GoodType::Boards) == std::llround(ware(GoodType::Boards).forecast * 100));
    BOOST_TEST(distribution.GetNumber(GoodType::Boards) < 0);
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterNeedsEnoughTrees, PlannerFixture)
{
    // Clearing woodcutters come where at least CLEARING_MIN_TREES trees are
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    placeTrees(Position(-5, 3), civai::EconomyPlanner::CLEARING_MIN_TREES - 1u);
    startAI();
    step();
    BOOST_TEST(findOrder(BuildingType::Woodcutter) == -1);
    BOOST_TEST(!findSite(BuildingType::Woodcutter).isValid());
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterDespiteWoodInStock, PlannerFixture)
{
    // Lots of wood in stock does not matter: the trees on the map do (and the woodcutter is no part of ai.lua here)
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 40), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    step();
    const MapPoint pos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(planner()->IsClearingWoodcutter(pos));
    // The mark is a game command, kept in the savegame
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
}

BOOST_FIXTURE_TEST_CASE(QuarryAtFewStonePiles, PlannerFixture)
{
    // MIN_DEPOSITS_IN_REACH stone piles are enough for a quarry
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 2), true);
    for(unsigned i = 0; i < civai::EconomyPlanner::MIN_DEPOSITS_IN_REACH; ++i)
        placeObject(Position(-4, 4 + 2 * static_cast<int>(i)),
                    [](MapPoint) { return new noGranite(GraniteType::One, 5); });
    startAI();
    step();
    // Stones in stock (40) do not matter
    const MapPoint pos = findSite(BuildingType::Quarry);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(civai::EconomyPlanner::CountStonePiles(world.GetPlayer(curPlayer), pos, 8)
               >= civai::EconomyPlanner::MIN_DEPOSITS_IN_REACH);
}

BOOST_FIXTURE_TEST_CASE(NoOrdersForInputsOfABuildingThatCannotWork, PlannerFixture)
{
    // The glassworks needs loam and sand. Loam can be made (pit at the deposits), sand not: no pit for it (like no
    // well for a brewery without grain)
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Sand"));
    desc.wares.push_back(makeWare("Glass"));
    WorkshopDesc glassworks = makeWorkshop("Glassworks");
    glassworks.inputs = {InputDesc{{"Loam"}}, InputDesc{{"Sand"}}};
    glassworks.outputs = {{"Glass"}};
    desc.workshops.push_back(glassworks);
    TechnologyDesc tech;
    tech.name = "windows";
    tech.title = "Windows";
    tech.cost = {{"Glass", 2}};
    desc.technologies.add(tech);
    startGame(desc);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 1));
    step();
    step();
    const civai::Order& order = getOrder(getCustomBuilding(2));
    BOOST_TEST((order.state == civai::OrderState::Blocked));
    BOOST_TEST_INFO(order.reason);
    BOOST_TEST(order.reason.find("kein Weg zu SandTitle") != std::string::npos);
    // Kein Auftrag für seinen Lehm (die Grube darf als Sammler der Vorkommen oder für den expandierenden Brennofen
    // kommen)
    const unsigned glassworksId = order.id;
    for(const civai::Order* other : list())
    {
        BOOST_TEST(other->parent != glassworksId);
        BOOST_TEST(!helpers::contains(other->alsoFor, glassworksId));
    }
}

namespace {
/// Clay is short (research): the kiln is needed, but the 8 loam do not suffice for it (it works fast). The brickworks
/// (expanding, slow) would get by with them and comes below the kiln
WorldDescription makeBrickworksDesc()
{
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Brick"));
    WorkshopDesc brickworks = makeWorkshop("Brickworks");
    brickworks.inputs = {InputDesc{{"Loam"}}};
    brickworks.outputs = {{"Brick"}};
    brickworks.workTime = 4000;
    desc.workshops.push_back(brickworks);
    TechnologyDesc tech;
    tech.name = "walls";
    tech.title = "Walls";
    tech.cost = {{"Brick", 1}};
    desc.technologies.add(tech);
    return desc;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(MissingInputIsKeptForTheOrderAbove, PlannerFixture)
{
    // Loam can be made (deposits): the kiln waits for it, the loam that is there is kept for the kiln
    startGame(makeBrickworksDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 8), true);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const int kiln = findOrder(KILN);
    BOOST_TEST_REQUIRE(kiln >= 0);
    BOOST_TEST(list()[kiln]->inputsMissing == std::vector<GoodType>{LOAM});
    const civai::Order& order = getOrder(getCustomBuilding(2));
    BOOST_TEST_INFO(order.reason);
    BOOST_TEST(order.reason == "LoamTitle vorbehalten für Kiln");
    BOOST_TEST(!findSite(getCustomBuilding(2)).isValid());
}

BOOST_FIXTURE_TEST_CASE(NoInputIsKeptForAnOrderThatCannotBeBuilt, PlannerFixture)
{
    // No loam can be made: the kiln cannot be built, it keeps no loam (otherwise it would block the brickworks for
    // good)
    startGame(makeBrickworksDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 8), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.state == civai::OrderState::Blocked));
    BOOST_TEST_INFO(kiln.reason);
    BOOST_TEST(kiln.reason.find("kein Weg zu LoamTitle") == 0u);
    const int brickworks = findOrder(getCustomBuilding(2));
    if(brickworks >= 0)
    {
        BOOST_TEST_INFO(list()[brickworks]->reason);
        BOOST_TEST(list()[brickworks]->reason.find("vorbehalten") == std::string::npos);
    }
}

BOOST_FIXTURE_TEST_CASE(BasicEconomyComesFirst, PlannerFixture)
{
    // The research costs loam and clay. Loam is short first (pit), but the kiln is in the first level of the basic
    // economy: it comes first among the needed orders
    WorldDescription desc = makeDesc({{"Loam", 5}, {"Clay", 5}});
    desc.aiBasicEconomy = {{"Kiln"}};
    startGame(desc);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    planner()->Step();
    const int kiln = findOrder(KILN), pit = findOrder(PIT);
    BOOST_TEST_REQUIRE(kiln >= 0);
    BOOST_TEST_REQUIRE(pit >= 0);
    BOOST_TEST(kiln < pit);
}

BOOST_FIXTURE_TEST_CASE(StartStockIsNoSurplus, PlannerFixture)
{
    WorldDescription desc = makeDesc();
    desc.aiStartStockNoSurplus = {{"Loam"}};
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    BOOST_TEST(ware(LOAM).startStockLeft == 20u);
    BOOST_TEST((ware(LOAM).state == civai::SupplyState::Normal));
    BOOST_TEST(findOrder(KILN) == -1);
}

BOOST_FIXTURE_TEST_CASE(SitesPlanNoInputSpaces, PlannerFixture)
{
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    BOOST_TEST_REQUIRE(findSite(KILN).isValid());
    step();
    // The input spaces of the kiln sites are not planned (Nutzer, 2026-11-17): what the kilns will use counts as the
    // consumption of coming buildings (no kiln worked yet: by the work time)
    unsigned numSites = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        numSites += site->GetBuildingType() == KILN ? 1u : 0u;
    BOOST_TEST(numSites >= 1u);
    BOOST_TEST(ware(LOAM).planned == 0.);
    BOOST_TEST(ware(LOAM).free == 20.);
    BOOST_TEST(ware(LOAM).forecastConsumption > 0.);
    BOOST_TEST(ware(LOAM).inTransit == 0u);
}

BOOST_FIXTURE_TEST_CASE(SelfSolvingWoodcutterGetsTheBoards, PlannerFixture)
{
    // The research costs wood: a woodcutter is needed. 1 board, promised to a barracks site, and no boards made. The
    // woodcutter needs 2 and is part of the board chain (sawmill without wood): it is not blocked, the barracks site
    // (nothing built in yet) is cancelled for it
    startGame(makeDesc({{"Wood", 5}}), 1);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    // The site of the barracks is placed after the old AI ran (it would decide about it itself)
    MapPoint sitePos = MapPoint::Invalid();
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            world.SetBuildingSite(BuildingType::Barracks, pt, curPlayer);
            sitePos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(sitePos.isValid());
    BOOST_TEST_REQUIRE(findSite(BuildingType::Barracks).isValid());
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    // Der Holzfäller für das Holz der Forschung (Bedarf: nichts stellt Holz her) kann arbeiten und stellt her, was den
    // Brettern fehlt (das Sawmill hat kein Holz): Vorrang
    step();
    {
        const civai::Order& order = getOrder(BuildingType::Woodcutter);
        BOOST_TEST((order.kind == civai::OrderKind::Needed));
        BOOST_TEST((order.cause == civai::OrderCause::Need));
        BOOST_TEST(order.mandatory);
        BOOST_TEST(!order.clearing);
        BOOST_TEST(order.selfSolving);
        BOOST_TEST_INFO(order.reason);
        BOOST_TEST(order.reason.find("Vorrang") == 0u);
        BOOST_TEST(order.reason.find("abgebrochen: Barracks") != std::string::npos);
        BOOST_TEST(!findSite(BuildingType::Barracks).isValid());
    }
    // Bretter werden verbraucht (der Holzfäller und die Barracks verplanen sie) und nichts stellt sie her: Bedarf, ein
    // Sawmill, unter dem Holzfäller. Sein Holz kommt von den Holzfällern des Bedarfs an Holz
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(BuildingType::Woodcutter) < findOrder(BuildingType::Sawmill));
    const civai::Order& sawmill = getOrder(BuildingType::Sawmill);
    BOOST_TEST((sawmill.cause == civai::OrderCause::Need));
    BOOST_TEST(sawmill.mandatory);
    // The board is free again, one more comes: the woodcutter gets them before anybody else
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 1), true);
    step();
    const MapPoint pos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(!planner()->IsClearingWoodcutter(pos));
}

BOOST_FIXTURE_TEST_CASE(ExpandingOrderNeverSolvesAProblem, PlannerFixture)
{
    // Ohne Bedarf an Holz: Der rodende Holzfäller ist expandierend. Ihm fehlen Bretter (1 von 2), aber er löst kein
    // Problem: kein Vorrang, er wartet am Ende der Liste. Er wartet auf Material (kein Block): Seine Kosten sind
    // angefragt, die Bretter sind knapp. (Im nächsten Schritt verplant das expandierende Sawmill Holz, nichts stellt es
    // her: Der Holzfäller dieses Bedarfs ersetzt ihn)
    startGame(makeDesc(), 1);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 40), true);
    placeTrees(Position(-5, 3), civai::EconomyPlanner::CLEARING_MIN_TREES + 2u);
    startAI();
    step();
    const civai::Order* clearing = nullptr;
    for(const civai::Order* order : list())
    {
        if(order->building == BuildingType::Woodcutter && order->clearing)
            clearing = order;
    }
    BOOST_TEST_REQUIRE(clearing);
    BOOST_TEST((clearing->kind == civai::OrderKind::Expanding));
    BOOST_TEST((clearing->cause == civai::OrderCause::Deposits));
    BOOST_TEST(!clearing->selfSolving);
    BOOST_TEST_INFO(clearing->reason);
    BOOST_TEST(clearing->reason.find("Boards fehlt") == 0u);
    BOOST_TEST(civai::EconomyPlanner::WaitsForResources(*clearing));
    BOOST_TEST(ware(GoodType::Boards).plannedByOrders == costsOfUnblockedOrders(GoodType::Boards));
    BOOST_TEST(ware(GoodType::Boards).plannedByOrders >= 2.);
    // All needed orders stand above it
    bool expandingSeen = false;
    for(const civai::Order* other : list())
    {
        if(other->kind == civai::OrderKind::Expanding)
            expandingSeen = true;
        else
            BOOST_TEST(!expandingSeen);
    }
}

BOOST_FIXTURE_TEST_CASE(ClearingMarkIsSaved, PlannerFixture)
{
    startGame(makeDesc());
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(4, 2));
    world.SetBuildingSite(BuildingType::Woodcutter, pt, curPlayer);
    const MapPoint other = world.MakeMapPoint(hqPos + Position(-4, 2));
    // Only woodcutters are marked
    this->SetClearingWoodcutter(other, true);
    this->SetClearingWoodcutter(pt, true);
    BOOST_TEST(world.GetPlayer(curPlayer).GetClearingWoodcutters() == std::vector<MapPoint>{pt});

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(pt));

    this->SetClearingWoodcutter(pt, false);
    BOOST_TEST(world.GetPlayer(curPlayer).GetClearingWoodcutters().empty());
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterIsPlacedAtTheForest, PlannerFixture)
{
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    step();
    const MapPoint pos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(planner()->IsClearingWoodcutter(pos));
    BOOST_TEST(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, 6)
               >= civai::EconomyPlanner::CLEARING_MIN_TREES);
}

BOOST_FIXTURE_TEST_CASE(CountsTrees, PlannerFixture)
{
    startGame(makeDesc());
    const MapPoint center = world.MakeMapPoint(hqPos + Position(-5, 3));
    const unsigned before = civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), center, 2);
    placeTrees(Position(-5, 3), 4);
    BOOST_TEST(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), center, 2) == before + 4u);
}

BOOST_FIXTURE_TEST_CASE(NeededOrderReplacesTheExpandingOne, PlannerFixture)
{
    // Die Grube wird als Sammler der Vorkommen bestellt (expandierend) und dann für den Brennofen (benötigt: Der
    // Brennofen verplant Lehm, nichts stellt ihn her): Der benötigte ersetzt den expandierenden (gleiches Gebäude und
    // gleiche Ware). Benötigte Aufträge beachten die Grenze je Gebäudetyp nicht
    WorldDescription desc = makeDesc();
    desc.aiBuildingLimitBase = 0;
    desc.aiBuildingLimitPerArea = 0;
    startGame(desc);
    placeDeposits();
    startAI();
    BOOST_TEST(planner()->GetBuildingLimit() == 0u);
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    unsigned numPits = 0;
    for(const civai::Order* order : list())
    {
        if(order->building != PIT)
            continue;
        ++numPits;
        BOOST_TEST((order->kind == civai::OrderKind::Needed));
        BOOST_TEST((order->cause == civai::OrderCause::Need));
    }
    BOOST_TEST(numPits == 1u);
    // Placed although the limit is 0
    step();
    BOOST_TEST(findSite(PIT).isValid());
    BOOST_TEST((getOrder(PIT).state == civai::OrderState::Placed));
}

namespace {
/// Die Forschung fragt `amount` Ton an: Bedarf von amount / BALANCE_MINUTES je Minute (nichts stellt Ton her, der
/// Bestand zählt nicht). `loam` Lehm im Lager. Gibt die Zahl der dafür bestellten Brennöfen zurück
unsigned numKilnsForClay(PlannerFixture& fixture, const unsigned amount, const unsigned loam)
{
    fixture.startGame(makeDesc({{"Clay", amount}}));
    fixture.hq().AddToInventory(GoodCounts::make(LOAM, loam), true);
    fixture.startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(fixture.world, fixture.curPlayer, 0));
    fixture.planner()->Step();
    unsigned numKilns = 0;
    for(const civai::Order* order : fixture.list())
    {
        if(order->building == KILN)
        {
            ++numKilns;
            BOOST_TEST((order->cause == civai::OrderCause::Need));
        }
    }
    return numKilns;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(OneProducerForASmallDeficit, PlannerFixture)
{
    // 1 clay per minute: one kiln makes more than that by its work time (loam in surplus: its input suffices)
    BOOST_TEST(numKilnsForClay(*this, civai::EconomyPlanner::BALANCE_MINUTES, 100) == 1u);
}

BOOST_FIXTURE_TEST_CASE(ProducersByTheDeficit, PlannerFixture)
{
    // 10 clay per minute: more than one kiln makes by its work time
    BOOST_TEST(numKilnsForClay(*this, 10 * civai::EconomyPlanner::BALANCE_MINUTES, 100) > 1u);
}

BOOST_FIXTURE_TEST_CASE(OrdersOfATypeAreLimited, PlannerFixture)
{
    // Very much clay per minute: not more than MAX_ORDERS_PER_TYPE kilns at the same time
    const unsigned numKilns = numKilnsForClay(*this, 5000, 5000);
    BOOST_TEST(numKilns > 1u);
    BOOST_TEST(numKilns <= civai::EconomyPlanner::MAX_ORDERS_PER_TYPE);
}

BOOST_FIXTURE_TEST_CASE(OneProducerWaitsForItsInputs, PlannerFixture)
{
    // The same without loam: the input of the kiln does not suffice. One kiln waits for it (the loam is ordered for
    // it), more once it suffices
    BOOST_TEST(numKilnsForClay(*this, 50, 0) == 1u);
}

namespace {
/// Finished woodcutter near the trees placed before. Returns its position
MapPoint placeWoodcutter(PlannerFixture& fixture)
{
    for(const Position offset : {Position(-3, 5), Position(-6, 6), Position(-7, 1), Position(-2, 1), Position(-4, -1)})
    {
        const MapPoint pt = fixture.world.MakeMapPoint(fixture.hqPos + offset);
        if(fixture.world.GetBQ(pt, fixture.curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(fixture.world, BuildingType::Woodcutter, pt, fixture.curPlayer,
                                            Nation::Romans);
            return pt;
        }
    }
    return MapPoint::Invalid();
}
} // namespace

BOOST_FIXTURE_TEST_CASE(RenewerWhenTheSourceGetsFew, PlannerFixture)
{
    // A woodcutter for good with fewer than RENEW_BELOW trees in reach gets a forester near it
    startGame(makeDesc());
    placeTrees(Position(-5, 3), 5);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    const unsigned radius = nofFarmhand::GetWorkRadius(Job::Woodcutter);
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, radius)
                       < civai::EconomyPlanner::RENEW_BELOW);
    startAI();
    planner()->Step();
    const civai::Order& forester = getOrder(BuildingType::Forester);
    BOOST_TEST((forester.cause == civai::OrderCause::Renewal));
    BOOST_TEST((forester.kind == civai::OrderKind::Needed));
    BOOST_TEST((forester.near == pos));
    // One per woodcutter at a time
    planner()->Step();
    unsigned numForesters = 0;
    for(const civai::Order* order : list())
        numForesters += order->building == BuildingType::Forester ? 1u : 0u;
    BOOST_TEST(numForesters == 1u);
}

BOOST_FIXTURE_TEST_CASE(OnlyTheFirstRenewerIsNeeded, PlannerFixture)
{
    // F-110 (Nutzer, 2026-12-15): Nur der erste Förster ist benötigt (und Pflicht), solange der Spieler keinen Förster
    // hat (fertig, Baustelle oder platziert). Zwei Holzfäller ohne Bäume: ein Förster benötigt, der zweite expandierend
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    std::vector<MapPoint> woodcutters;
    for(const Position offset : {Position(5, -3), Position(-5, 3), Position(6, 2), Position(-3, -4), Position(3, 5)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(woodcutters.size() < 2u && world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut
           && std::none_of(woodcutters.begin(), woodcutters.end(),
                           [&](MapPoint other) { return world.CalcDistance(pt, other) < 4; }))
        {
            BuildingFactory::CreateBuilding(world, BuildingType::Woodcutter, pt, curPlayer, Nation::Romans);
            woodcutters.push_back(pt);
        }
    }
    BOOST_TEST_REQUIRE(woodcutters.size() == 2u);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    unsigned numNeeded = 0, numExpanding = 0, numMandatory = 0;
    for(const civai::Order* order : list())
    {
        if(order->cause != civai::OrderCause::Renewal)
            continue;
        BOOST_TEST(helpers::contains(woodcutters, order->near));
        numNeeded += order->kind == civai::OrderKind::Needed ? 1u : 0u;
        numExpanding += order->kind == civai::OrderKind::Expanding ? 1u : 0u;
        numMandatory += order->mandatory ? 1u : 0u;
    }
    BOOST_TEST(numNeeded == 1u);
    BOOST_TEST(numExpanding == 1u);
    BOOST_TEST(numMandatory == 1u);
}

BOOST_FIXTURE_TEST_CASE(NoNeededRenewerWhenOneStands, PlannerFixture)
{
    // F-110: Steht schon ein Förster, ist der Förster für einen Holzfäller ohne Bäume expandierend (keine Vorrechte,
    // nicht Pflicht)
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    bool foresterPlaced = false;
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(!foresterPlaced && world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut && world.CalcDistance(pt, pos) >= 4)
        {
            BuildingFactory::CreateBuilding(world, BuildingType::Forester, pt, curPlayer, Nation::Romans);
            foresterPlaced = true;
        }
    }
    BOOST_TEST_REQUIRE(foresterPlaced);
    startAI();
    planner()->Step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& forester = getOrder(BuildingType::Forester);
    BOOST_TEST((forester.cause == civai::OrderCause::Renewal));
    BOOST_TEST((forester.kind == civai::OrderKind::Expanding));
    BOOST_TEST(!forester.mandatory);
}

BOOST_FIXTURE_TEST_CASE(NoRenewerWithEnoughOfTheSource, PlannerFixture)
{
    startGame(makeDesc());
    placeTrees(Position(-5, 3), 18);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    const unsigned radius = nofFarmhand::GetWorkRadius(Job::Woodcutter);
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, radius)
                       >= civai::EconomyPlanner::RENEW_BELOW);
    startAI();
    step();
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
}

BOOST_FIXTURE_TEST_CASE(SoldiersAreAWare, PlannerFixture)
{
    // Eine Barracks fragt Soldaten an, die Lager haben keine: Soldaten sind knapp (Verbrauch und Produktion). Schwerter
    // und Schilde sind da, Bier nicht: Für den Mangel wird das Bier bestellt (die Brewery, expandierend). Der Bedarf
    // zählt den Bestand nicht (Nutzer, 2026-12-14): Die Soldaten, die die Barracks anfragt, und die Reserve von 16 sind
    // verplant, nichts stellt Bier, Schwerter oder Schilde her: Die Brewery und die Armory sind benötigt
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Sword, 10), true);
    hq().AddToInventory(GoodCounts::make(GoodType::ShieldRomans, 10), true);
    MapPoint barracksPos = MapPoint::Invalid();
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(world, BuildingType::Barracks, pt, curPlayer, Nation::Romans);
            barracksPos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(barracksPos.isValid());
    startAI();
    planner()->Step();
    const civai::WareStatus& soldiers = planner()->GetSoldierStatus();
    BOOST_TEST_INFO("Soldiers: stock " << soldiers.stock << ", open " << soldiers.openDemand);
    BOOST_TEST((soldiers.state == civai::SupplyState::Shortage));
    const double perMinute = (soldiers.openDemand + civai::EconomyPlanner::SOLDIER_RESERVE)
                             / static_cast<double>(civai::EconomyPlanner::BALANCE_MINUTES);
    for(const GoodType good : {GoodType::Beer, GoodType::Sword, GoodType::ShieldRomans})
        BOOST_TEST(std::abs(planner()->GetNeedPerMinute({good}) - perMinute) < 0.01);
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& brewery = getOrder(BuildingType::Brewery);
    BOOST_TEST((brewery.cause == civai::OrderCause::Need));
    BOOST_TEST((brewery.forWare == GoodType::Beer));
    BOOST_TEST((getOrder(BuildingType::Armory).cause == civai::OrderCause::Need));
}

BOOST_FIXTURE_TEST_CASE(SoldierReserveIsANeed, PlannerFixture)
{
    // Kein Militärgebäude fragt Soldaten an: Nur die Reserve von 16 ist verplant (Nutzer, 2026-12-14)
    startGame(makeDesc());
    startAI();
    step();
    BOOST_TEST(planner()->GetSoldierStatus().openDemand == 0.);
    const double perMinute =
      civai::EconomyPlanner::SOLDIER_RESERVE / static_cast<double>(civai::EconomyPlanner::BALANCE_MINUTES);
    BOOST_TEST(std::abs(planner()->GetNeedPerMinute({GoodType::Beer}) - perMinute) < 0.01);
}

BOOST_FIXTURE_TEST_CASE(ToolMakersByTheirCapacity, PlannerFixture)
{
    // Werkzeuge fehlen (der Vorrat jeder Art) und niemand stellt sie her: Werkzeughersteller nach ihrer Leistung,
    // einmal über alle ihre Produkte gezählt (Regel A), nicht einer je Werkzeug. Werkzeuge sind kein Bedarf (die
    // Gebäude arbeiten ohne sie, Nutzer 2026-12-14): Die Aufträge kommen aus Verbrauch und Produktion, expandierend
    ggs.setSelection(AddonId::TOOL_ORDERING, 1);
    startGame(makeDesc());
    startAI();
    step();
    step();
    unsigned numMakers = 0;
    for(const civai::Order* order : list())
    {
        if(order->building != BuildingType::Metalworks)
            continue;
        ++numMakers;
        BOOST_TEST((order->cause == civai::OrderCause::Shortage));
        BOOST_TEST((order->kind == civai::OrderKind::Expanding));
    }
    BOOST_TEST(numMakers >= 1u);
    BOOST_TEST(numMakers <= civai::EconomyPlanner::MAX_ORDERS_PER_TYPE);
}

BOOST_FIXTURE_TEST_CASE(GroupsOfWaresAConsumerTakes, PlannerFixture)
{
    // The mixer takes sand or gravel (any of them): one group of both. Sand and gravel alone are no group a consumer
    // takes; the group has the stock of both
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Sand"));
    desc.wares.back().kind = {"Aggregate"};
    desc.wares.push_back(makeWare("Gravel"));
    desc.wares.back().kind = {"Aggregate"};
    desc.wares.push_back(makeWare("Concrete"));
    WorkshopDesc mixer = makeWorkshop("Mixer");
    // One input for both
    mixer.inputs = {InputDesc{{"Aggregate"}}};
    mixer.outputs = {{"Concrete"}};
    desc.workshops.push_back(mixer);
    startGame(desc);
    const GoodType sand = getCustomGood(2), gravel = getCustomGood(3);
    hq().AddToInventory(GoodCounts::make(sand, 5), true);
    hq().AddToInventory(GoodCounts::make(gravel, 6), true);
    startAI();
    step();
    const civai::WareGroup* both = planner()->FindGroup({sand, gravel});
    BOOST_TEST_REQUIRE(both);
    BOOST_TEST(both->demanded);
    BOOST_TEST(both->status.stock == 11u);
    const civai::WareGroup* sandAlone = planner()->FindGroup({sand});
    BOOST_TEST_REQUIRE(sandAlone);
    BOOST_TEST(!sandAlone->demanded);
    BOOST_TEST(sandAlone->status.stock == 5u);
}

BOOST_FIXTURE_TEST_CASE(NoOrdersForConstructionMaterial, PlannerFixture)
{
    // Der Grube (Lehm) und dem Mischer (Mörtel) fehlen Bretter, keine liegen im Lager. Für ihr Baumaterial entstehen
    // keine Aufträge (Nutzer, 2026-11-17): Sie warten darauf, ihre Kosten sind verplant, die Bretter sind knapp. Nichts
    // stellt Bretter her: ein benötigtes Sawmill für den Bedarf
    WorldDescription desc = makeDesc({{"Loam", 5}, {"Mortar", 5}});
    desc.wares.push_back(makeWare("Mortar"));
    WorkshopDesc mixer = makeWorkshop("Mixer");
    mixer.outputs = {{"Mortar"}};
    desc.workshops.push_back(mixer);
    const BuildingType MIXER = getCustomBuilding(2);
    startGame(desc, 0);
    placeDeposits();
    placeTrees(Position(-5, 3), civai::EconomyPlanner::RENEW_BELOW + 1u);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    // The costs of the orders count from the step after they were made
    step();
    for(unsigned i = 0; i < 3; i++)
    {
        step();
        const unsigned pitId = getOrder(PIT).id;
        const unsigned mixerId = getOrder(MIXER).id;
        unsigned numSawmills = 0;
        for(const civai::Order* order : list())
        {
            BOOST_TEST(order->parent != pitId);
            BOOST_TEST(order->parent != mixerId);
            BOOST_TEST(!helpers::contains(order->alsoFor, pitId));
            BOOST_TEST(!helpers::contains(order->alsoFor, mixerId));
            if(order->building == BuildingType::Sawmill)
            {
                ++numSawmills;
                BOOST_TEST((order->cause == civai::OrderCause::Need));
                BOOST_TEST((order->kind == civai::OrderKind::Needed));
            }
        }
        BOOST_TEST(numSawmills == 1u);
        BOOST_TEST((ware(GoodType::Boards).state == civai::SupplyState::Shortage));
        BOOST_TEST(civai::EconomyPlanner::WaitsForResources(getOrder(PIT)));
        BOOST_TEST_INFO(planner()->GetReport());
        BOOST_TEST(ware(GoodType::Boards).plannedByOrders == costsOfUnblockedOrders(GoodType::Boards));
    }
}

namespace {
/// The hut costs 2 "walls" (loam or clay) and 2 "roof" (clay or straw), it makes hutwork. The research costs 5 hutwork
WorldDescription makeHutDesc()
{
    WorldDescription desc = makeDesc({{"Hutwork", 5}});
    desc.wares[0].kind = {"Wall"};
    desc.wares[1].kind = {"Wall"};
    desc.wares[1].properties = {"Roof"};
    desc.wares.push_back(makeWare("Straw"));
    desc.wares.back().kind = {"Roof"};
    desc.wares.push_back(makeWare("Hutwork"));
    WorkshopDesc hut = makeWorkshop("Hut");
    hut.cost = {{{"Wall"}, 2}, {{"Roof"}, 2}};
    hut.outputs = {{"Hutwork"}};
    desc.workshops.push_back(hut);
    return desc;
}
const BuildingType HUT = getCustomBuilding(2);
const GoodType STRAW = getCustomGood(2);
} // namespace

BOOST_FIXTURE_TEST_CASE(GroupsSharingWaresCountTheStockOnce, PlannerFixture)
{
    // 3 Ton sind da: Wände und Dach allein hätten genug (3 von 2), zusammen fehlt einer. Die Prüfung des Materials
    // nimmt die Einträge nacheinander: Der Hütte fehlt Material. Sie wartet darauf, ihre Kosten sind verplant und
    // aufgeteilt: Die Wände bekommen 2 Ton, das Dach 1, ihm fehlt einer. Es gibt keine Vereinigung der zwei Gruppen
    // (Nutzer, 2026-11-17: nur Gruppen, die ein Verbraucher nimmt). Ein Schritt: Die Kosten der Hütte sind an seinem
    // Ende verplant. (Im nächsten Schritt ist ihr Dach ein Bedarf ohne Weg, keine Lehmvorkommen: Die Hütte ist eine
    // Sackgasse)
    startGame(makeHutDesc());
    hq().AddToInventory(GoodCounts::make(CLAY, 3), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& order = getOrder(HUT);
    BOOST_TEST_REQUIRE((order.cause == civai::OrderCause::Need));
    BOOST_TEST_REQUIRE(planner()->FindGroup({LOAM, CLAY}));
    BOOST_TEST_REQUIRE(planner()->FindGroup({CLAY, STRAW}));
    BOOST_TEST(!planner()->FindGroup({LOAM, CLAY, STRAW}));
    BOOST_TEST(!findSite(HUT).isValid());
    BOOST_TEST(order.reason.find("fehlt: 2 nötig, 1 frei") != std::string::npos);
    BOOST_TEST(civai::EconomyPlanner::WaitsForResources(order));
    BOOST_TEST(ware(CLAY).planned == 3.);
    BOOST_TEST(ware(CLAY).forecast == 0.);
    BOOST_TEST(planner()->FindGroup({LOAM, CLAY})->status.forecast == 0.);
    BOOST_TEST(planner()->FindGroup({CLAY, STRAW})->status.forecast == -1.);
}

BOOST_FIXTURE_TEST_CASE(EntriesAreSharedOutAmongTheirWares, PlannerFixture)
{
    // A hut site without a road asks for all of its costs: 2 walls (loam or clay), 2 roof (clay or straw). Each entry
    // takes its wares, the ones fewer other entries take first: the walls get 2 of the 3 clay, the roof the last one,
    // it lacks one. The clay is given to the entries, not free for anyone else (no surplus)
    startGame(makeHutDesc());
    hq().AddToInventory(GoodCounts::make(CLAY, 3), true);
    startAI();
    bool sitePlaced = false;
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            world.SetBuildingSite(HUT, pt, curPlayer);
            sitePlaced = true;
            break;
        }
    }
    BOOST_TEST_REQUIRE(sitePlaced);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::WareGroup* walls = planner()->FindGroup({LOAM, CLAY});
    const civai::WareGroup* roof = planner()->FindGroup({CLAY, STRAW});
    BOOST_TEST_REQUIRE(walls);
    BOOST_TEST_REQUIRE(roof);
    BOOST_TEST(!planner()->FindGroup({LOAM, CLAY, STRAW}));
    BOOST_TEST(ware(CLAY).openDemand == 3.);
    BOOST_TEST(ware(CLAY).forecast == 0.);
    BOOST_TEST((ware(CLAY).state == civai::SupplyState::Normal));
    BOOST_TEST(walls->status.forecast == 0.);
    BOOST_TEST(roof->status.forecast == -1.);
    BOOST_TEST(roof->status.missing == 1.);
    BOOST_TEST((roof->status.state == civai::SupplyState::Shortage));
    BOOST_TEST((walls->status.state == civai::SupplyState::Normal));
    // 20 clay: 16 left after both entries, 16 is the surplus of the clay (not 20)
    hq().AddToInventory(GoodCounts::make(CLAY, 17), true);
    step();
    // The groups are found again: new groups may have been added in the step
    walls = planner()->FindGroup({LOAM, CLAY});
    roof = planner()->FindGroup({CLAY, STRAW});
    BOOST_TEST_REQUIRE(walls);
    BOOST_TEST_REQUIRE(roof);
    BOOST_TEST(ware(CLAY).forecast == 16.);
    BOOST_TEST(walls->status.forecast == 16.);
    BOOST_TEST(roof->status.forecast == 16.);
    BOOST_TEST(roof->status.missing == 0.);
}

BOOST_FIXTURE_TEST_CASE(ExpandingSiteCountsForTheNeed, PlannerFixture)
{
    // Ein rodender Holzfäller ist platziert (expandierend). Dann braucht die Forschung viel Holz, nichts stellt Holz
    // her: Bedarf. Die Baustelle des rodenden Holzfällers ist ein Erzeuger von Holz (Nutzer, 2026-12-14): Kein
    // Holzfäller des Bedarfs ist Pflicht. Die dauerhaften Holzfäller finden keinen Platz mit genug Bäumen: Sie fallen
    // weg (kein Zwang), für sie wird kein Förster bestellt
    startGame(makeDesc({{"Wood", 200}}));
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 2), true);
    placeTrees(Position(-5, 3), FOREST);
    placeTrees(Position(5, -5), 4);
    startAI();
    step();
    const MapPoint clearingPos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(clearingPos.isValid());
    BOOST_TEST_REQUIRE(planner()->IsClearingWoodcutter(clearingPos));
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetNeedPerMinute({GoodType::Wood}) >= 20.);
    for(const civai::Order* order : list())
    {
        if(order->cause == civai::OrderCause::Need && order->building == BuildingType::Woodcutter)
            BOOST_TEST(!order->mandatory);
        BOOST_TEST(!(order->building == BuildingType::Forester && order->parent != 0));
    }
    BOOST_TEST(planner()->GetReport().find("Ohne Zwang weggefallen: Woodcutter") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(HarvesterBesideItsRenewer, PlannerFixture)
{
    // Wood is short, no place has enough trees for a woodcutter for good (fewer than RENEW_BELOW, and too few for a
    // clearing one): a forester is ordered for it first, the woodcutter is placed beside its site
    startGame(makeDesc({{"Wood", 5}}));
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 2), true);
    placeTrees(Position(-5, 3), 4);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const civai::Order& woodcutter = getOrder(BuildingType::Woodcutter);
    const unsigned woodcutterId = woodcutter.id;
    BOOST_TEST((woodcutter.kind == civai::OrderKind::Needed));
    BOOST_TEST((woodcutter.state == civai::OrderState::Waiting));
    BOOST_TEST_INFO(woodcutter.reason);
    BOOST_TEST(woodcutter.reason.find("kein Bauplatz mit") == 0u);
    const civai::Order& forester = getOrder(BuildingType::Forester);
    BOOST_TEST((forester.cause == civai::OrderCause::Renewal));
    BOOST_TEST(forester.parent == woodcutterId);
    BOOST_TEST(findOrder(BuildingType::Forester) < findOrder(BuildingType::Woodcutter));
    // The forester is placed in the same step (orders made while the list is worked on are worked on in the same
    // step), the woodcutter waits for its site. Then the woodcutter is placed beside the site
    const MapPoint foresterPos = findSite(BuildingType::Forester);
    BOOST_TEST_REQUIRE(foresterPos.isValid());
    BOOST_TEST(!findSite(BuildingType::Woodcutter).isValid());
    step();
    const MapPoint woodcutterPos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(woodcutterPos.isValid());
    BOOST_TEST(world.CalcDistance(woodcutterPos, foresterPos) <= nofFarmhand::GetWorkRadius(Job::Forester));
    BOOST_TEST(!planner()->IsClearingWoodcutter(woodcutterPos));
    // The forester renews around the woodcutter now: no second one for it
    step();
    const auto isRenewerOf = [&](const civai::Order* order) {
        return order->building == BuildingType::Forester && order->near == woodcutterPos;
    };
    const std::vector<const civai::Order*> orders = list();
    BOOST_TEST(std::count_if(orders.begin(), orders.end(), isRenewerOf) == 1);
}

BOOST_FIXTURE_TEST_CASE(ToolsOfComingBuildingsAreAskedFor, PlannerFixture)
{
    // Wood is needed, a woodcutter is ordered. One axe is there: the woodcutter is placed. Its worker is recruited
    // with an axe: the site asks for it (planned) before the building is finished, with the ones the player keeps in
    // stock. They are ordered
    ggs.setSelection(AddonId::TOOL_ORDERING, 1);
    startGame(makeDesc({{"Wood", 5}}));
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    placeTrees(Position(-5, 3), civai::EconomyPlanner::RENEW_BELOW + 1u);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findSite(BuildingType::Woodcutter).isValid());
    step();
    const civai::WareGroup* axes = planner()->FindGroup({GoodType::Axe});
    BOOST_TEST_REQUIRE(axes);
    BOOST_TEST(axes->status.planned >= 1u + civai::EconomyPlanner::TOOLS_IN_STOCK);
    BOOST_TEST((axes->status.state == civai::SupplyState::Shortage));
}

BOOST_FIXTURE_TEST_CASE(ToolsOfWaitingOrdersAreAskedFor, PlannerFixture)
{
    // No axe: the woodcutter waits for its tool. Waiting for resources is no block: its axe is planned with the ones
    // kept in stock. They are ordered
    ggs.setSelection(AddonId::TOOL_ORDERING, 1);
    startGame(makeDesc({{"Wood", 5}}));
    placeTrees(Position(-5, 3), civai::EconomyPlanner::RENEW_BELOW + 1u);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& woodcutter = getOrder(BuildingType::Woodcutter);
    BOOST_TEST(civai::EconomyPlanner::WaitsForResources(woodcutter));
    const civai::WareGroup* axes = planner()->FindGroup({GoodType::Axe});
    BOOST_TEST_REQUIRE(axes);
    BOOST_TEST(axes->status.planned == 1u + civai::EconomyPlanner::TOOLS_IN_STOCK);
    BOOST_TEST(axes->status.plannedByOrders == 1.);
    BOOST_TEST((axes->status.state == civai::SupplyState::Shortage));
}

namespace {
/// makeDesc with the tool reform: the woodcutter works slowly without its axe (baseSpeed 25) or not at all (0)
WorldDescription makeToolDesc(const decltype(TechnologyDesc::cost)& techCost, const unsigned baseSpeed = 25)
{
    WorldDescription desc = makeDesc(techCost);
    ToolMaterialDesc iron;
    iron.name = "Iron";
    iron.title = "Eisen";
    desc.toolMaterials = {iron};
    desc.toolMaterialPriorities = {{"Iron", 5}};
    ToolDesc axe;
    axe.ware = "Axe";
    axe.material = "Iron";
    axe.durability = 100;
    axe.speed = 100;
    desc.tools = {axe};
    BuildingToolsDesc woodcutter;
    woodcutter.baseSpeed = baseSpeed;
    woodcutter.tools = {{"Axe"}};
    desc.buildingTools = {{"Woodcutter", woodcutter}};
    return desc;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SlowBuildingDoesNotWaitForItsTool, PlannerFixture)
{
    // Wood is needed. The woodcutter works slowly without its axe (base speed 25): it does not wait for it (Nutzer,
    // 2026-11-18). The axe is still asked for: no axe and no maker (no iron in the territory) -> the tool maker is
    // short and ordered
    startGame(makeToolDesc({{"Wood", 5}}));
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findSite(BuildingType::Woodcutter).isValid());
    const civai::WareGroup* axes = planner()->FindGroup({GoodType::Axe});
    BOOST_TEST_REQUIRE(axes);
    BOOST_TEST(axes->status.planned >= 1.);
    // Werkzeuge sind kein Bedarf (Nutzer, 2026-12-14: Die Gebäude arbeiten ohne sie): Der Hersteller der Axt kommt für
    // den Mangel, expandierend
    BOOST_TEST(planner()->GetNeedPerMinute({GoodType::Axe}) == 0.);
    const std::vector<const civai::Order*> orders = list();
    const auto forAxe = std::find_if(orders.begin(), orders.end(), [](const civai::Order* order) {
        return order->building == BuildingType::Metalworks && order->forWare == GoodType::Axe;
    });
    BOOST_TEST_REQUIRE((forAxe != orders.end()));
    BOOST_TEST(((*forAxe)->kind == civai::OrderKind::Expanding));
    BOOST_TEST(((*forAxe)->cause == civai::OrderCause::Shortage));
}

BOOST_FIXTURE_TEST_CASE(ToolForecastDecidesForBuildingsNotWorkingWithout, PlannerFixture)
{
    // The woodcutter does not work without its axe (base speed 0): no axe and no maker -> the forecast of the axes does
    // not allow it, it waits. With an axe in stock it is placed
    startGame(makeToolDesc({{"Wood", 5}}, 0));
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    const civai::Order& order = getOrder(BuildingType::Woodcutter);
    BOOST_TEST((order.state == civai::OrderState::Blocked));
    BOOST_TEST_INFO(order.reason);
    BOOST_TEST(order.reason.find("Werkzeug fehlt: Axe") == 0u);
    BOOST_TEST(civai::EconomyPlanner::WaitsForResources(order));
    BOOST_TEST(!findSite(BuildingType::Woodcutter).isValid());
    // The tool maker is short: it is ordered and shows why it cannot come
    BOOST_TEST(findOrder(BuildingType::Metalworks) >= 0);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    step();
    BOOST_TEST(findSite(BuildingType::Woodcutter).isValid());
}

BOOST_FIXTURE_TEST_CASE(AToolOfAnySlotLetsItWork, PlannerFixture)
{
    // Base speed 0, slots for an axe and a saw: a saw in stock lets the woodcutter work, it does not wait for the axe.
    // The axe is still asked for
    WorldDescription desc = makeToolDesc({{"Wood", 5}}, 0);
    ToolDesc saw = desc.tools.front();
    saw.ware = "Saw";
    desc.tools.push_back(saw);
    desc.buildingTools["Woodcutter"].tools = {TagQuery{"Axe"}, TagQuery{"Saw"}};
    startGame(desc);
    placeTrees(Position(-5, 3), FOREST);
    hq().AddToInventory(GoodCounts::make(GoodType::Saw, 1), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findSite(BuildingType::Woodcutter).isValid());
    const civai::WareGroup* axes = planner()->FindGroup({GoodType::Axe});
    BOOST_TEST_REQUIRE(axes);
    BOOST_TEST(axes->status.planned >= 1.);
}

BOOST_FIXTURE_TEST_CASE(WaitingConsumersCountInTheForecast, PlannerFixture)
{
    // Ein Brennofen ohne Lehm (und noch ohne Arbeiter): Was er nach Arbeitszeit verbrauchen würde, zählt. Lehm wird
    // verbraucht und nichts stellt ihn her: eine Grube für den Bedarf (kein Auftrag "steht still")
    startGame(makeDesc());
    placeDeposits();
    MapPoint kilnPos = MapPoint::Invalid();
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(world, KILN, pt, curPlayer, Nation::Romans);
            kilnPos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    startAI();
    step();
    BOOST_TEST(ware(LOAM).forecastConsumption > 0.);
    // Die für den Bedarf bestellten Gruben sind platziert (sie sind jetzt in der Prognose)
    const civai::Order& pit = getOrder(PIT);
    BOOST_TEST((pit.cause == civai::OrderCause::Need));
    BOOST_TEST((pit.kind == civai::OrderKind::Needed));
    BOOST_TEST((pit.state == civai::OrderState::Placed));
}

BOOST_FIXTURE_TEST_CASE(StoppedBuildingsCountWithTheirFullWork, PlannerFixture)
{
    // A kiln stopped for longer than a balance length (by the player; by the distribution of all wares the same, Nutzer
    // 2026-11-22). The research asks for clay: the stopped kiln counts with what it makes by its work time (none of its
    // minutes ran), no other kiln comes. What it would use does not count: no needed pit for its loam
    startGame(makeDesc());
    placeDeposits();
    MapPoint kilnPos = MapPoint::Invalid();
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(world, KILN, pt, curPlayer, Nation::Romans);
            kilnPos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    world.GetSpecObj<nobUsual>(kilnPos)->SetProductionEnabled(false);
    const unsigned windowGFs = civai::EconomyPlanner::BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    for(unsigned i = 0; i < windowGFs + 600; ++i)
    {
        em.ExecuteNextGF();
        civ::runDistributions(world, em.GetCurrentGF());
    }
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(ware(CLAY).forecastProduction >= 5.);
    BOOST_TEST(ware(LOAM).forecastConsumption == 0.);
    // Vom Spieler angehalten: Ton ist nicht herstellbar (Nutzer, 2026-12-14: nur ein von der Gesamtverteilung
    // angehaltenes Gebäude zählt), Bedarf an Ton. Der angehaltene Brennofen zählt als vorhandener Erzeuger mit seiner
    // Leistung ab: kein weiterer Brennofen
    BOOST_TEST(!planner()->IsProducible(CLAY));
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) > 0.);
    BOOST_TEST(findOrder(KILN) == -1);
    // A pit comes at most as a harvester of the deposits (expanding), not for the loam of the kiln
    BOOST_TEST(!helpers::contains_if(list(), [](const civai::Order* order) {
        return order->building == PIT && order->kind == civai::OrderKind::Needed;
    }));
}

BOOST_FIXTURE_TEST_CASE(ExpandingOrderCreatesANeed, PlannerFixture)
{
    // Der Brennofen expandiert für den normalen Ton, der Lehm im Lager reicht für ihn. Keine Bretter: Er wartet auf sie
    // und verplant seine Baukosten. Nichts stellt Bretter her: Bedarf (Nutzer, 2026-12-14: "Ja, auf jeden Fall können
    // expandierende Aufträge auch Bedarf erzeugen."). Der Sawmill ist benötigt und Pflicht, der Brennofen bleibt
    // expandierend. Im ersten Schritt entsteht der Brennofen, im zweiten zählen seine Baukosten zum Bedarf
    startGame(makeDesc(), 0);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.kind == civai::OrderKind::Expanding));
    BOOST_TEST(planner()->GetNeedPerMinute({GoodType::Boards}) > 0.);
    const civai::Order& sawmill = getOrder(BuildingType::Sawmill);
    BOOST_TEST((sawmill.cause == civai::OrderCause::Need));
    BOOST_TEST((sawmill.kind == civai::OrderKind::Needed));
    BOOST_TEST(sawmill.mandatory);
}

BOOST_FIXTURE_TEST_CASE(ExpansionOnlyWhenTheInputsSuffice, PlannerFixture)
{
    // F-111 (Nutzer, 2026-12-15): Vergrößerung nur, wenn die Eingänge des Gebäudes reichen. Ton ist normal, Lehm gibt
    // es nicht und nichts kann ihn herstellen (keine Vorkommen): kein Brennofen zur Vergrößerung (er stünde nur da und
    // wartete auf Lehm), also auch kein Bedarf an Lehm aus ihm. Mit Lehm im Lager expandiert er
    // (EveryBuildingMayExpand)
    startGame(makeDesc());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(KILN) == -1);
    BOOST_TEST(!findSite(KILN).isValid());
    BOOST_TEST(planner()->GetNeedPerMinute({LOAM}) == 0.);
}

namespace {
/// Fertiger Brennofen (ohne Straße) beim HQ. Gibt seine Position zurück
MapPoint placeKiln(PlannerFixture& fixture)
{
    for(const Position offset : {Position(5, -3), Position(6, 2), Position(3, 5), Position(-3, -4)})
    {
        const MapPoint pt = fixture.world.MakeMapPoint(fixture.hqPos + offset);
        if(fixture.world.GetBQ(pt, fixture.curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(fixture.world, KILN, pt, fixture.curPlayer, Nation::Romans);
            return pt;
        }
    }
    return MapPoint::Invalid();
}
} // namespace

BOOST_FIXTURE_TEST_CASE(ProducibleWareHasNoNeed, PlannerFixture)
{
    // Ein Brennofen mit Straße, Arbeiter und Lehm arbeitet: Ton ist herstellbar. Die Forschung fragt Ton an: kein
    // Bedarf, kein benötigter Brennofen (höchstens ein expandierender nach Verbrauch und Produktion)
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 30), true);
    const MapPoint kilnPos = placeKiln(*this);
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    this->BuildRoadForBlds(kilnPos, hqPos);
    const nobUsual& kiln = *world.GetSpecObj<nobUsual>(kilnPos);
    for(unsigned gf = 0; gf < 3000 && !(kiln.HasWorker() && kiln.GetNumWares(0) > 0); ++gf)
        em.ExecuteNextGF();
    BOOST_TEST_REQUIRE(kiln.HasWorker());
    BOOST_TEST_REQUIRE(kiln.GetNumWares(0) > 0u);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->IsProducible(CLAY));
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) == 0.);
    for(const civai::Order* order : list())
    {
        if(order->building == KILN)
            BOOST_TEST((order->kind == civai::OrderKind::Expanding));
    }
}

BOOST_FIXTURE_TEST_CASE(ProducibleWhileItMadeSomethingInTheBalanceLength, PlannerFixture)
{
    // F-111 (Nutzer, 2026-12-15): „Arbeitet" heißt für herstellbar: arbeitet gerade oder hat in der Bilanzlänge eine
    // Ware hergestellt. Der Brennofen hat aus 2 Lehm 2 Ton gemacht und wartet jetzt lange auf Lehm: Ton bleibt
    // herstellbar, kein Bedarf. Nach der Messung wartet er auf Eingang (Produktivität unter 50 %, die fehlende Zeit
    // fast ganz auf Lehm gewartet)
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 2), true);
    const MapPoint kilnPos = placeKiln(*this);
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    this->BuildRoadForBlds(kilnPos, hqPos);
    const nobUsual& kiln = *world.GetSpecObj<nobUsual>(kilnPos);
    for(unsigned gf = 0; gf < 6000 && kiln.GetWorkTotals().produced < 2u; ++gf)
        em.ExecuteNextGF();
    BOOST_TEST_REQUIRE(kiln.GetWorkTotals().produced == 2u);
    for(unsigned gf = 0; gf < 6000; ++gf)
        em.ExecuteNextGF();
    BOOST_TEST_REQUIRE((kiln.GetWorkMode() == WorkTimeMeasure::Mode::WaitingForInputs));
    BOOST_TEST_REQUIRE(kiln.GetWorkTotals().GetProductivity() < civai::EconomyPlanner::WAITING_BELOW_PRODUCTIVITY);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    const std::string report = planner()->GetReport();
    BOOST_TEST_INFO(report);
    BOOST_TEST(planner()->IsProducible(CLAY));
    BOOST_TEST_INFO(report);
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) == 0.);
    BOOST_TEST_INFO(report);
    BOOST_TEST(report.find("1 wartet auf Eingang") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(OneNeedOrderForAllProductsOfItsBuilding, PlannerFixture)
{
    // F-112 (Nutzer, 2026-12-15): Ein Bedarfsauftrag zählt für alle Bedarfsgruppen, die sein Gebäude herstellt. Die
    // Schmiede stellt Klingen und Griffe her, die Forschung fragt beide an, nichts stellt sie her: Bedarf an beiden,
    // aber nur eine Schmiede (wie eine Armory für Schwert und Schild)
    WorldDescription desc = makeDesc({{"Blade", 5}, {"Guard", 5}});
    desc.wares.push_back(makeWare("Blade"));
    desc.wares.push_back(makeWare("Guard"));
    WorkshopDesc smithy = makeWorkshop("Smithy");
    smithy.outputs = {{"Blade"}, {"Guard"}};
    desc.workshops.push_back(smithy);
    startGame(desc, 0);
    const BuildingType SMITHY = getCustomBuilding(2);
    const GoodType BLADE = getCustomGood(2);
    const GoodType GUARD = getCustomGood(3);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    for(unsigned i = 0; i < 2; ++i)
    {
        step();
        BOOST_TEST_INFO(planner()->GetReport());
        BOOST_TEST(planner()->GetNeedPerMinute({BLADE}) > 0.);
        BOOST_TEST(planner()->GetNeedPerMinute({GUARD}) > 0.);
        const std::vector<const civai::Order*> orders = list();
        BOOST_TEST_INFO(planner()->GetReport());
        BOOST_TEST(std::count_if(orders.begin(), orders.end(),
                                 [&](const civai::Order* order) { return order->building == SMITHY; })
                   == 1);
    }
}

BOOST_FIXTURE_TEST_CASE(RecruitmentToolIsANeed, PlannerFixture)
{
    // Kein Bauarbeiter im HQ, kein Hammer: Die Aufträge warten an der Regel "kein Bauarbeiter". Der Bauarbeiter wird
    // mit einem Hammer rekrutiert, nichts stellt Hämmer her: Bedarf an Hämmern (Nutzer, 2026-12-14), die Metalworks ist
    // benötigt
    startGame(makeDesc(), 40, 0);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(helpers::contains_if(list(), [](const civai::Order* order) {
        return order->state == civai::OrderState::Blocked && order->reason.find("kein Bauarbeiter") == 0u;
    }));
    BOOST_TEST(!planner()->IsProducible(GoodType::Hammer));
    BOOST_TEST(planner()->GetNeedPerMinute({GoodType::Hammer}) > 0.);
    BOOST_TEST(helpers::contains_if(list(), [](const civai::Order* order) {
        return order->building == BuildingType::Metalworks && order->cause == civai::OrderCause::Need
               && order->forWare == GoodType::Hammer && order->kind == civai::OrderKind::Needed;
    }));
}

BOOST_FIXTURE_TEST_CASE(OnlyTheFirstNeedOrderIsMandatory, PlannerFixture)
{
    // Die Forschung fragt viel Lehm an, nichts stellt Lehm her: Bedarf für mehrere Gruben. Keine Bretter: Sie warten
    // auf ihr Material. Nur die erste ist Pflicht (Nutzer, 2026-12-14: "so viele wie der Bedarf verlangt, aber kein
    // Zwang")
    startGame(makeDesc({{"Loam", 2000}}), 0);
    placeDeposits();
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    unsigned numPits = 0;
    unsigned numMandatory = 0;
    unsigned firstPit = 0;
    for(const civai::Order* order : list())
    {
        if(order->building != PIT)
            continue;
        BOOST_TEST((order->cause == civai::OrderCause::Need));
        BOOST_TEST((order->kind == civai::OrderKind::Needed));
        if(numPits++ == 0)
            firstPit = order->id;
        numMandatory += order->mandatory ? 1u : 0u;
    }
    BOOST_TEST_REQUIRE(numPits > 1u);
    BOOST_TEST(numMandatory == 1u);
    for(const civai::Order* order : list())
    {
        if(order->building == PIT && order->mandatory)
            BOOST_TEST(order->id == firstPit);
    }
    // Mit Brettern: Die Vorkommen liegen an einer Stelle. Die erste Grube wird platziert, die anderen finden jetzt
    // keinen Bauplatz: Sie fallen weg, für sie wird kein Militärgebäude bestellt
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 40), true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    unsigned numSites = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        numSites += site->GetBuildingType() == PIT ? 1u : 0u;
    BOOST_TEST(numSites == 1u);
    for(const civai::Order* order : list())
    {
        if(order->building == PIT)
            BOOST_TEST((order->state == civai::OrderState::Placed));
        BOOST_TEST(!(order->cause == civai::OrderCause::Territory && order->forBuilding == PIT));
    }
    BOOST_TEST(planner()->GetReport().find("Ohne Zwang weggefallen: Pit") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(NeedEndsOnceProducible, PlannerFixture)
{
    // Die Forschung fragt viel Ton an, Lehm ist da: Bedarf, Brennöfen werden bestellt. Bretter für einen davon: Er wird
    // platziert, die anderen warten auf ihr Material. Dann gibt es einen fertigen Brennofen, den die Gesamtverteilung
    // angehalten hat: Ton ist herstellbar (Nutzer, 2026-12-14), der Bedarf endet (Antwort A). Die nicht platzierten
    // Aufträge für Brennöfen fallen weg, die Baustelle bleibt
    startGame(makeDesc({{"Clay", 2000}}), 2);
    hq().AddToInventory(GoodCounts::make(LOAM, 2000), true);
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const MapPoint sitePos = findSite(KILN);
    BOOST_TEST_REQUIRE(sitePos.isValid());
    BOOST_TEST(helpers::contains_if(list(), [](const civai::Order* order) {
        return order->building == KILN && order->cause == civai::OrderCause::Need
               && order->state != civai::OrderState::Placed;
    }));
    const MapPoint kilnPos = placeKiln(*this);
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    pauseInDistribution(CLAY);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(kilnPos)->IsPausedByDistribution());
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->IsProducible(CLAY));
    BOOST_TEST(planner()->GetNeedPerMinute({CLAY}) == 0.);
    BOOST_TEST(!helpers::contains_if(list(), [](const civai::Order* order) {
        return order->building == KILN && order->cause == civai::OrderCause::Need
               && order->state != civai::OrderState::Placed;
    }));
    BOOST_TEST(world.GetSpecObj<noBuildingSite>(sitePos));
}

BOOST_FIXTURE_TEST_CASE(OldCausesAreExpanding, PlannerFixture)
{
    // Ein von der Gesamtverteilung angehaltener Brennofen: Ton ist herstellbar, kein Bedarf. Die Forschung fragt viel
    // Ton an: Mangel nach Verbrauch und Produktion. Der Brennofen für den Mangel ist expandierend (Nutzer, 2026-12-14),
    // die Grenze je Gebäudetyp nach Land gilt: Mit Grenze 0 wird er nicht platziert
    WorldDescription desc = makeDesc({{"Clay", 2000}});
    desc.aiBuildingLimitBase = 0;
    desc.aiBuildingLimitPerArea = 0;
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 2000), true);
    const MapPoint kilnPos = placeKiln(*this);
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    pauseInDistribution(CLAY);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(kilnPos)->IsPausedByDistribution());
    startAI();
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->IsProducible(CLAY));
    BOOST_TEST((ware(CLAY).state == civai::SupplyState::Shortage));
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.cause == civai::OrderCause::Shortage));
    BOOST_TEST((kiln.kind == civai::OrderKind::Expanding));
    BOOST_TEST(!kiln.mandatory);
    BOOST_TEST(!findSite(KILN).isValid());
}

BOOST_FIXTURE_TEST_CASE(HarvestersShareTheUnitsOfTheirSource, PlannerFixture)
{
    // 3 deposits of 2 wares each: 6 units. The first pit may come (no other one reaches them: 1 unit suffices). A
    // second one would share them: 3 units each, fewer than UNITS_PER_HARVESTER (Nutzer, 2026-11-18). It gets no place
    startGame(makeDesc(), 40);
    placeDeposits();
    startAI();
    step();
    BOOST_TEST_REQUIRE(findSite(PIT).isValid());
    for(unsigned i = 0; i < 4; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    unsigned numPits = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        numPits += site->GetBuildingType() == PIT ? 1u : 0u;
    BOOST_TEST(numPits == 1u);
}

BOOST_FIXTURE_TEST_CASE(NoHarvesterWhereItsWorkerCannotWalk, PlannerFixture)
{
    // One deposit, surrounded by stone piles: in reach, but its worker cannot walk to it (like nofFarmhand: a path of
    // at most 20). No pit is placed for it
    startGame(makeDesc(), 40);
    const Position center(4, 4);
    placeObject(center, [](MapPoint pt) { return new noDeposit(pt, 0, 1); });
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        const MapPoint pt = world.GetNeighbour(world.MakeMapPoint(hqPos + center), dir);
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noGranite(GraniteType::One, 5));
        world.RecalcBQAroundPointBig(pt);
    }
    startAI();
    for(unsigned i = 0; i < 3; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!findSite(PIT).isValid());
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterWithFewTreesGetsTheForester, PlannerFixture)
{
    // A woodcutter for good without trees gets a forester ordered. A clearing woodcutter with fewer than
    // CLEARING_UPGRADE_BELOW trees becomes one for good and gets that forester (Nutzer, 2026-11-18); the other one
    // waits for the next forester
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 3), true);
    std::vector<MapPoint> places;
    for(const Position offset : {Position(5, -3), Position(-5, 3), Position(6, 2), Position(-3, -4), Position(3, 5)})
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut
           && std::none_of(places.begin(), places.end(),
                           [&](MapPoint other) { return world.CalcDistance(pt, other) < 4; }))
            places.push_back(pt);
    }
    BOOST_TEST_REQUIRE(places.size() >= 2u);
    const MapPoint forGood = places[0];
    const MapPoint clearing = places[1];
    BuildingFactory::CreateBuilding(world, BuildingType::Woodcutter, forGood, curPlayer, Nation::Romans);
    BuildingFactory::CreateBuilding(world, BuildingType::Woodcutter, clearing, curPlayer, Nation::Romans);
    this->SetClearingWoodcutter(clearing, true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!world.GetPlayer(curPlayer).IsClearingWoodcutter(clearing));
    BOOST_TEST(!planner()->IsClearingWoodcutter(clearing));
    const auto renewerOf = [&](const MapPoint pt) {
        const std::vector<const civai::Order*> orders = list();
        return std::count_if(orders.begin(), orders.end(), [&](const civai::Order* order) {
            return order->cause == civai::OrderCause::Renewal && order->near == pt;
        });
    };
    BOOST_TEST(renewerOf(clearing) == 1);
    // The other one gets the next forester
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(renewerOf(forGood) == 1);
}

BOOST_FIXTURE_TEST_CASE(SurplusConsumerMakingTheWareIsNoConsumer, PlannerFixture)
{
    // L9 (Nutzer, 2026-12-05): Der Ofen verbraucht Lehm und bekommt mit jedem Ton einen Lehm zurück (Nebenprodukt).
    // Er verkleinert den Lehm-Überschuss nicht: kein Auftrag für ihn als Verbraucher, der Bericht nennt den Grund
    WorldDescription desc = makeDesc();
    ByproductDesc byproduct;
    byproduct.building = "Kiln";
    byproduct.ware = {"Loam"};
    desc.byproducts.push_back(byproduct);
    startGame(desc, 0);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    step();
    BOOST_TEST((ware(LOAM).state == civai::SupplyState::Surplus));
    BOOST_TEST((ware(CLAY).state == civai::SupplyState::Normal));
    const std::string report = planner()->GetReport();
    BOOST_TEST_INFO(report);
    for(const civai::Order* order : list())
        BOOST_TEST(!(order->building == KILN && order->usesWare == LOAM));
    BOOST_TEST(report.find("Überschuss ohne Verbraucher") != std::string::npos);
    BOOST_TEST(report.find("Kiln stellt") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(NoSecondHarvesterWithoutFreeSource, PlannerFixture)
{
    // L2: 3 deposits of 2 wares each in the reach of the first pit. A second pit would share them: 3 of
    // UNITS_PER_HARVESTER units. The way check knows it before the place search: no order for a second pit at all
    startGame(makeDesc(), 40);
    placeDeposits();
    startAI();
    step();
    BOOST_TEST_REQUIRE(findSite(PIT).isValid());
    for(unsigned i = 0; i < 3; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    // Die Grube ist platziert (ein Auftrag eines Bedarfs bleibt, bis sein Gebäude fertig ist), keine zweite
    for(const civai::Order* order : list())
    {
        if(order->building == PIT)
            BOOST_TEST((order->state == civai::OrderState::Placed));
    }
}

BOOST_FIXTURE_TEST_CASE(ResearchForANeedWithoutWay, PlannerFixture)
{
    // L6 (Nutzer, 2026-12-05): Ton fehlt (die Forschung „pottery" kostet ihn), der Ofen ist nur nicht erforscht. Die
    // Technologie „kilns", die ihn freischaltet, steht in der Forschung nach Bedarf
    WorldDescription desc = makeDesc();
    TechnologyDesc kilns;
    kilns.name = "kilns";
    kilns.title = "Kilns";
    kilns.unlockedBuildings = {"Kiln"};
    desc.technologies.add(kilns);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    startAI();
    BOOST_TEST_REQUIRE(!world.GetPlayer(curPlayer).IsBuildingEnabled(KILN));
    BOOST_TEST_REQUIRE(civ::setResearch(world, curPlayer, 0));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const std::vector<civ::TechIdx> wanted = planner()->GetResearchWanted();
    BOOST_TEST_REQUIRE(wanted.size() == 1u);
    BOOST_TEST(world.GetTechTree().get(wanted.front()).name == "kilns");
}

BOOST_AUTO_TEST_SUITE_END()

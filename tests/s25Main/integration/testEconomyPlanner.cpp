// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RoadSegment.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/AIPlayer.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/civ/EconomyGraph.h"
#include "ai/civ/EconomyPlanner.h"
#include "buildings/PorterCrew.h"
#include "buildings/WorkTimeMeasure.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/InputDistribution.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civRecipeHelpers.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "worldFixtures/terrainHelpers.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/Inventory.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ToolConsts.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <numeric>

// Planer der Gebäude des Zivilisationsmodus (DESIGN.md, „Zielplanung"): Ziele, Zielwirtschaft, Aufträge. Eine kleine
// Kette: Die Grube sammelt Lehm von Vorkommen, der Brennofen macht Ton aus Lehm. Eine Hütte kostet Ton (Baumaterial)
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
WorldDescription makeDesc(const decltype(TechnologyDesc::cost)& techCost = {{{"Clay"}, 5}})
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

/// Die Hütte (die nächste Werkstatt) kostet `amount` der Ware (Ton: Ton ist dann Baumaterial). Gibt ihren Gebäudetyp
/// zurück
BuildingType addHut(WorldDescription& desc, unsigned amount = 6, const std::string& ware = "Clay")
{
    WorkshopDesc hut = makeWorkshop("Hut");
    hut.cost = {{{ware}, amount}};
    desc.workshops.push_back(hut);
    return getCustomBuilding(static_cast<unsigned>(desc.workshops.size() - 1u));
}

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
        BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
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
    /// So viele große Vorkommen (Kartenobjekt 0 mit je 16 Waren) um den Punkt
    void placeBigDeposits(Position offset, unsigned num)
    {
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(world.MakeMapPoint(hqPos + offset), 4))
        {
            if(num == 0)
                return;
            if(world.GetNode(pt).owner != curPlayer + 1u || world.GetNO(pt)->GetType() != NodalObjectType::Nothing)
                continue;
            world.SetNO(pt, new noDeposit(pt, 0, 15));
            world.RecalcBQAroundPointBig(pt);
            --num;
        }
        BOOST_TEST_REQUIRE(num == 0u);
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
    /// Bis zu `num` Bäume auf freie Knoten in `radius` um den Punkt (nicht auf Gebäude, Fahnen, Wege). Gibt die Zahl
    /// der gesetzten zurück
    unsigned placeTreesAround(MapPoint center, unsigned radius, unsigned num)
    {
        unsigned placed = 0;
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(center, radius))
        {
            if(placed >= num)
                break;
            if(world.GetNode(pt).owner != curPlayer + 1u || world.GetNO(pt)->GetType() != NodalObjectType::Nothing)
                continue;
            bool road = false;
            for(const auto dir : helpers::EnumRange<Direction>{})
                road |= world.GetPointRoad(pt, dir) != PointRoad::None;
            const auto nbType = world.GetNO(world.GetNeighbour(pt, Direction::SouthEast))->GetType();
            if(road || nbType == NodalObjectType::Building || nbType == NodalObjectType::Buildingsite)
                continue;
            world.DestroyNO(pt, false);
            world.SetNO(pt, new noTree(pt, 0, 3));
            world.RecalcBQAroundPointBig(pt);
            ++placed;
        }
        return placed;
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
    /// Baustelle des Gebäudes nahe dem HQ (am ersten der Punkte mit genug Bauqualität). Ihre Baukosten sind offene
    /// Anfrage an Baumaterial
    MapPoint placeSite(BuildingType bld)
    {
        for(const Position offset : {Position(-4, 2), Position(4, -2), Position(-2, -4), Position(3, 4)})
        {
            const MapPoint pt = world.MakeMapPoint(hqPos + offset);
            if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut && !world.GetNode(pt).obj)
            {
                world.SetBuildingSite(bld, pt, curPlayer);
                return pt;
            }
        }
        return MapPoint::Invalid();
    }
    /// Zeile der Zielwirtschaft für den Gebäudetyp, nullptr wenn es keine gibt
    const civai::PlanLine* planLine(BuildingType bld)
    {
        for(const civai::PlanLine& line : planner()->GetPlan())
        {
            if(line.building == bld)
                return &line;
        }
        return nullptr;
    }
    unsigned countOrders(BuildingType bld)
    {
        unsigned result = 0;
        for(const civai::Order* order : list())
            result += order->building == bld ? 1u : 0u;
        return result;
    }
    unsigned countSites(BuildingType bld)
    {
        unsigned result = 0;
        for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
            result += site->GetBuildingType() == bld ? 1u : 0u;
        return result;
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

BOOST_FIXTURE_TEST_CASE(MaterialGoalPlansTheChainFromTheBottom, PlannerFixture)
{
    // Die Baustelle der Hütte braucht 6 Ton, keiner ist im Lager: Ziel Baumaterial, 6 Ton in MATERIAL_HORIZON_MINUTES.
    // Der Brennofen macht Ton aus Lehm (Stufe 0), die Grube sammelt den Lehm für ihn (Stufe 1). Beide kommen in die
    // Zielwirtschaft und als Aufträge in die Liste, die Grube über dem Brennofen (Zulieferer vor Abnehmer)
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* kilnLine = planLine(KILN);
    BOOST_TEST_REQUIRE(kilnLine);
    BOOST_TEST((kilnLine->goal == civai::PlanGoal::Material));
    BOOST_TEST(kilnLine->depth == 0u);
    BOOST_TEST((kilnLine->ware == CLAY));
    BOOST_TEST(kilnLine->target == 1u);
    const civai::PlanLine* pitLine = planLine(PIT);
    BOOST_TEST_REQUIRE(pitLine);
    BOOST_TEST((pitLine->goal == civai::PlanGoal::Material));
    BOOST_TEST(pitLine->depth == 1u);
    BOOST_TEST((pitLine->ware == LOAM));
    BOOST_TEST(pitLine->target == 1u);
    BOOST_TEST_INFO(pitLine->why);
    BOOST_TEST(pitLine->why.find("Kiln") != std::string::npos);
    const civai::Order& kiln = getOrder(KILN);
    BOOST_TEST((kiln.cause == civai::OrderCause::Goal));
    BOOST_TEST((kiln.goal == civai::PlanGoal::Material));
    BOOST_TEST((kiln.forWare == CLAY));
    const civai::Order& pit = getOrder(PIT);
    BOOST_TEST((pit.cause == civai::OrderCause::Goal));
    BOOST_TEST(pit.goalDepth == 1u);
    BOOST_TEST(findOrder(PIT) < findOrder(KILN));
    // Die Entscheidungen stehen im Bericht
    const std::string report = planner()->GetReport();
    BOOST_TEST(report.find("Zielwirtschaft") != std::string::npos);

    // Die Grube wird platziert, der Brennofen nahe bei ihr (ihre Baustelle ist sein Partner)
    for(unsigned i = 0; i < 3 && !findSite(KILN).isValid(); i++)
        step();
    const MapPoint pitPos = findSite(PIT);
    const MapPoint kilnPos = findSite(KILN);
    BOOST_TEST_REQUIRE(pitPos.isValid());
    BOOST_TEST_REQUIRE(kilnPos.isValid());
    BOOST_TEST(world.CalcDistance(pitPos, kilnPos) <= 6u);
}

BOOST_FIXTURE_TEST_CASE(OrdersFollowTheTargetEconomy, PlannerFixture)
{
    // Die Zielwirtschaft braucht einen Brennofen und eine Grube: In weiteren Schritten kommt keine zweite dazu, auch
    // solange die Baustellen noch nichts herstellen
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    for(unsigned i = 0; i < 6; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(KILN) == 1u);
    BOOST_TEST(countSites(PIT) == 1u);
    BOOST_TEST(countOrders(KILN) <= 1u);
    BOOST_TEST(countOrders(PIT) <= 1u);
}

BOOST_FIXTURE_TEST_CASE(StockCoversTheMaterialGoal, PlannerFixture)
{
    // 40 Ton im Lager decken die 6 Ton der Baustelle (einmalige Mengen kommen zuerst aus dem Lager, es zählt voll).
    // Kein Ziel für Ton, kein Brennofen
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(CLAY, 40), true);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planLine(KILN));
    BOOST_TEST(findOrder(KILN) == -1);
    BOOST_TEST(findOrder(PIT) == -1);
}

BOOST_FIXTURE_TEST_CASE(NoWayMeansNoOrder, PlannerFixture)
{
    // Keine Lehmvorkommen: Der Brennofen bekäme keinen Lehm. Er kommt nicht in die Zielwirtschaft, und kein Auftrag
    // wird angelegt. Der Bericht nennt die Ware ohne Erzeuger und den Grund
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    const std::string report = planner()->GetReport();
    BOOST_TEST_INFO(report);
    BOOST_TEST(!planLine(KILN));
    BOOST_TEST(findOrder(KILN) == -1);
    BOOST_TEST(findOrder(PIT) == -1);
    BOOST_TEST(report.find("Ohne Erzeuger") != std::string::npos);
    BOOST_TEST(report.find("LoamDeposit") != std::string::npos);
    step();
    BOOST_TEST(!findSite(KILN).isValid());
    BOOST_TEST(!findSite(PIT).isValid());
}

namespace {
/// Den Lehm macht statt der Grube eine Zucht: Sie fängt erst 2 Hirsche oder bekommt 2 Ham aus dem Lager
struct BreedingPlannerFixture : public PlannerFixture
{
    WorldDescription desc = makeDesc();
    BuildingType hut;
    BreedingPlannerFixture()
    {
        WorkshopDesc& farm = desc.workshops[0];
        farm.collectObject.clear();
        farm.collectRadius = 0;
        farm.capture = CaptureDesc{{"Stag"}, {"Ham"}, 2, 8};
        hut = addHut(desc);
        startGame(desc);
    }
    void addStags(const Position& offset, unsigned num)
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        for(unsigned i = 0; i < num; ++i)
            world.AddFigure(pt, std::make_unique<noAnimal>(Species::Stag, pt));
    }
    void planOneStep()
    {
        BOOST_TEST_REQUIRE(placeSite(hut).isValid());
        startAI();
        step();
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(NoBreedingWithoutAnimals, BreedingPlannerFixture)
{
    // Kein Hirsch im Gebiet, kein Ham im Lager: Die Zucht käme nie in Gang, die KI plant sie nicht
    planOneStep();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planLine(PIT));
    BOOST_TEST(findOrder(PIT) == -1);
}

BOOST_FIXTURE_TEST_CASE(BreedingNearWildAnimals, BreedingPlannerFixture)
{
    // 2 Hirsche im Gebiet: Die Zucht kommt in ihre Reichweite
    addStags(Position(4, 4), 2);
    planOneStep();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planLine(PIT));
    for(unsigned i = 0; i < 3 && !findSite(PIT).isValid(); i++)
        step();
    const MapPoint pos = findSite(PIT);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(world.CalcDistance(pos, world.MakeMapPoint(hqPos + Position(4, 4))) <= 8u);
}

BOOST_FIXTURE_TEST_CASE(BreedingWithAnimalsFromTheStock, BreedingPlannerFixture)
{
    // 2 Ham im Lager, kein Hirsch: Die Zucht kann überall stehen
    hq().AddToInventory(GoodCounts::make(GoodType::Ham, 2), true);
    planOneStep();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planLine(PIT));
    for(unsigned i = 0; i < 3 && !findSite(PIT).isValid(); i++)
        step();
    BOOST_TEST(findSite(PIT).isValid());
}

BOOST_FIXTURE_TEST_CASE(SoldierGoalWhenTheStockGetsLow, PlannerFixture)
{
    // F-114 (Nutzer, 2026-12-17): Das Soldatenziel gilt nicht von Beginn an, sondern erst, wenn die Soldaten im Lager
    // über der Reserve (16) nicht mehr für die Vorlaufzeit (SOLDIER_LEAD_MINUTES = 60) reichen. Verbrauch der
    // Ausdehnung: das kleinste Militärgebäude (Barracks, 2 Soldaten) alle 3 Minuten = 0,67 je Minute, das Ziel gilt ab
    // 16 + 60 × 0,67 = 56 Soldaten im Lager
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Private, 91), true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planner()->IsSoldierGoalActive());
    BOOST_TEST(planner()->GetReport().find("für Beer für Soldaten") == std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(SoldierGoalWithFewSoldiers, PlannerFixture)
{
    // 40 Soldaten reichen (40 − 16) ÷ 0,67 = 36 Minuten: Das Ziel gilt. Jede Ware der Rekrutierung ist ein Bedarf der
    // Zielwirtschaft
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Private, 40), true);
    startAI();
    step();
    const std::string report = planner()->GetReport();
    BOOST_TEST_INFO(report);
    BOOST_TEST(planner()->IsSoldierGoalActive());
    // In dieser kleinen Welt fehlen Wasser und Eisenerz: Die Ketten stehen unter „Ohne Erzeuger", mit dem Ziel
    BOOST_TEST(report.find("für Beer für Soldaten") != std::string::npos);
    BOOST_TEST(report.find("für Sword für Soldaten") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(ResearchForALockedProducer, PlannerFixture)
{
    // Ton fehlt für die Hütte, der Brennofen ist nur nicht erforscht. Die Technologie „kilns", die ihn freischaltet,
    // ist die gewünschte Forschung
    WorldDescription desc = makeDesc();
    TechnologyDesc kilns;
    kilns.name = "kilns";
    kilns.title = "Kilns";
    kilns.unlockedBuildings = {"Kiln"};
    desc.technologies.add(kilns);
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    BOOST_TEST_REQUIRE(!world.GetPlayer(curPlayer).IsBuildingEnabled(KILN));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const std::vector<civ::TechIdx> wanted = planner()->GetResearchWanted();
    BOOST_TEST_REQUIRE(wanted.size() == 1u);
    BOOST_TEST(world.GetTechTree().get(wanted.front()).name == "kilns");
    BOOST_TEST(findOrder(KILN) == -1);
}

BOOST_FIXTURE_TEST_CASE(ResearchForALockedSupplier, PlannerFixture)
{
    // Der Brennofen ist erforscht, die Grube für seinen Lehm nicht (wie Brewery und Well). Die Technologie „digging",
    // die die Grube freischaltet, ist die gewünschte Forschung
    WorldDescription desc = makeDesc();
    TechnologyDesc digging;
    digging.name = "digging";
    digging.title = "Digging";
    digging.unlockedBuildings = {"Pit"};
    desc.technologies.add(digging);
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    BOOST_TEST_REQUIRE(world.GetPlayer(curPlayer).IsBuildingEnabled(KILN));
    BOOST_TEST_REQUIRE(!world.GetPlayer(curPlayer).IsBuildingEnabled(PIT));
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const std::vector<civ::TechIdx> wanted = planner()->GetResearchWanted();
    BOOST_TEST_REQUIRE(wanted.size() == 1u);
    BOOST_TEST(world.GetTechTree().get(wanted.front()).name == "digging");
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
            // Der nächste kommt woanders hin
            fixture.world.RecalcBQAroundPointBig(pt);
            return pt;
        }
    }
    return MapPoint::Invalid();
}
} // namespace

BOOST_FIXTURE_TEST_CASE(NoForesterInADenseForest, PlannerFixture)
{
    // Walddichte (Stand 2026-12-16): Ein dauerhafter Holzfäller mit mindestens WOOD_LOW_TREES (12) Bäumen in seiner
    // Reichweite bekommt noch keinen Förster
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    placeTrees(Position(-5, 3), FOREST);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, 6) >= 12u);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
}

BOOST_FIXTURE_TEST_CASE(ForesterWhenTheForestThins, PlannerFixture)
{
    // Weniger als WOOD_LOW_TREES Bäume am dauerhaften Holzfäller: Er bekommt einen Förster in seiner Reichweite, einen
    // je Holzfäller
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    placeTrees(Position(-5, 3), 5);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, 6) < 12u);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::Order& forester = getOrder(BuildingType::Forester);
    BOOST_TEST((forester.cause == civai::OrderCause::Renewal));
    BOOST_TEST((forester.near == pos));
    step();
    BOOST_TEST(countOrders(BuildingType::Forester) == 1u);
}

BOOST_FIXTURE_TEST_CASE(NoForesterBesideAForester, PlannerFixture)
{
    // Ein Förster steht nahe beim Holzfäller: Er deckt ihn, kein weiterer Förster
    startGame(makeDesc());
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    bool foresterPlaced = false;
    for(int dy = -6; dy <= 6 && !foresterPlaced; dy++)
    {
        for(int dx = -6; dx <= 6 && !foresterPlaced; dx++)
        {
            const MapPoint pt = world.MakeMapPoint(Position(pos) + Position(dx, dy));
            const unsigned distance = world.CalcDistance(pt, pos);
            if(distance >= 3 && distance <= 6 && world.GetNode(pt).owner == curPlayer + 1u
               && world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
            {
                BuildingFactory::CreateBuilding(world, BuildingType::Forester, pt, curPlayer, Nation::Romans);
                foresterPlaced = true;
            }
        }
    }
    BOOST_TEST_REQUIRE(foresterPlaced);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
}

BOOST_FIXTURE_TEST_CASE(KnowledgeLeavesTheMaterialOfTheExpansion, PlannerFixture)
{
    // F-117: Ohne eigene Herstellung bleibt im Lager, was die Ausdehnung der nächsten 10 Minuten braucht. Eine Barracks
    // alle 3 Minuten kostet 2 Bretter: 20 ÷ 3 = 6,7 Bretter. Der Brennofen kostet 2 Bretter
    startGame(makeDesc(), 40);
    startAI();
    step();
    // (40 − 6,7) ÷ 2 = 16, weniger wenn schon Aufträge und Baustellen Bretter brauchen
    BOOST_TEST_INFO(planner()->GetReport());
    const unsigned many = planner()->GetMaterialForKnowledge(KILN);
    BOOST_TEST(many > 5u);
    BOOST_TEST(many <= 16u);
}

BOOST_FIXTURE_TEST_CASE(NoKnowledgeBuildingFromTheLastMaterial, PlannerFixture)
{
    // 8 Bretter: Nach einem Brennofen (2) blieben 6, weniger als die 6,7 für die Ausdehnung. Kein Gebäude nur für
    // Wissen
    startGame(makeDesc(), 8);
    startAI();
    step();
    BOOST_TEST(planner()->GetMaterialForKnowledge(KILN) == 0u);
}

namespace {
/// Der Brennofen ist gesperrt, seine Technologie „kilns" kostet 2 IWP. „BrickMaker" macht aus Lehm Ziegel (Ware 2,
/// Baumaterial des Hauses) und gibt 2 IWP. Er verbraucht im vollen Betrieb höchstens 2 Lehm je Minute, eine Grube
/// bringt mehr
const BuildingType BRICK_MAKER = getCustomBuilding(2);
WorldDescription makeKnowledgeDesc(const std::string& brickInput = "Loam")
{
    WorldDescription desc = makeDesc();
    // Große Vorkommen: Eine Grube nur für Wissen braucht eins, das eine Stunde reicht (F-211)
    desc.mapObjects[0].sizes = 16;
    desc.wares.push_back(makeWare("Brick"));
    WorkshopDesc bricks = makeWorkshop("BrickMaker");
    bricks.inputs = {InputDesc{{brickInput}}};
    bricks.outputs = {{"Brick"}};
    bricks.workTime = 600;
    desc.workshops.push_back(bricks);
    addHut(desc);
    WorkshopDesc house = makeWorkshop("House");
    house.cost = {{{"Brick"}, 1}};
    desc.workshops.push_back(house);
    TechnologyDesc kilns;
    kilns.name = "kilns";
    kilns.title = "Kilns";
    kilns.unlockedBuildings = {"Kiln"};
    kilns.knowledge = {{0, 2, 0}};
    desc.technologies.add(kilns);
    desc.buildingKnowledge["BrickMaker"] = {{0, 2, 0}};
    return desc;
}
const BuildingType KNOWLEDGE_HUT = getCustomBuilding(3);
} // namespace

BOOST_FIXTURE_TEST_CASE(KnowledgeBuildingComesWithItsSuppliers, PlannerFixture)
{
    // F-129 (Nutzer, 2026-12-22): Es gibt noch keinen Lehm. Der BrickMaker nur für Wissen kommt mit der Grube, die er
    // im vollen Betrieb braucht, und die Grube steht über ihm in der Liste
    startGame(makeKnowledgeDesc());
    placeBigDeposits(Position(4, 4), 14);
    BOOST_TEST_REQUIRE(placeSite(KNOWLEDGE_HUT).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* maker = planLine(BRICK_MAKER);
    BOOST_TEST_REQUIRE(maker);
    BOOST_TEST((maker->goal == civai::PlanGoal::Knowledge));
    BOOST_TEST(maker->target == 1u);
    const civai::PlanLine* pit = planLine(PIT);
    BOOST_TEST_REQUIRE(pit);
    BOOST_TEST((pit->goal == civai::PlanGoal::Knowledge));
    BOOST_TEST(pit->depth == 1u);
    BOOST_TEST(pit->target == 1u);
    for(unsigned i = 0; i < 4; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(PIT) == 1u);
    BOOST_TEST(countSites(BRICK_MAKER) == 1u);
}

BOOST_FIXTURE_TEST_CASE(NoKnowledgeBuildingWithoutItsInput, PlannerFixture)
{
    // Ohne Lehmvorkommen gibt es keinen Zulieferer: kein BrickMaker, auch wenn ein paar Lehm im Lager liegen. Sie
    // reichen keine Stunde
    startGame(makeKnowledgeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 30), true);
    BOOST_TEST_REQUIRE(placeSite(KNOWLEDGE_HUT).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planLine(BRICK_MAKER));
}

BOOST_FIXTURE_TEST_CASE(KnowledgeBuildingFromAFullStock, PlannerFixture)
{
    // 300 Lehm im Lager reichen für 2 je Minute länger als eine Stunde: Der BrickMaker kommt ohne Grube
    startGame(makeKnowledgeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 300), true);
    BOOST_TEST_REQUIRE(placeSite(KNOWLEDGE_HUT).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* maker = planLine(BRICK_MAKER);
    BOOST_TEST_REQUIRE(maker);
    BOOST_TEST(maker->target == 1u);
    BOOST_TEST(!planLine(PIT));
    // Eine Werkstatt braucht kein Vorkommen, das eine Stunde reicht (F-211). Sonst gälte sie ohne Bauplatz nie als
    // fehlgeschlagen, und die KI wählte sie immer wieder
    BOOST_TEST(!getOrder(BRICK_MAKER).longSource);
}

BOOST_FIXTURE_TEST_CASE(NoKnowledgeBuildingFromLackingMaterial, PlannerFixture)
{
    // Der BrickMaker verbraucht hier Ton. Ton ist das Baumaterial der Hütte, und ihre Baustelle wartet darauf: Kein
    // Gebäude nur für Wissen nimmt ihn ihr weg
    startGame(makeKnowledgeDesc("Clay"));
    placeBigDeposits(Position(4, 4), 14);
    BOOST_TEST_REQUIRE(placeSite(KNOWLEDGE_HUT).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planLine(BRICK_MAKER));
}

BOOST_FIXTURE_TEST_CASE(RunningResearchGetsKnowledgeWithoutOtherGoals, PlannerFixture)
{
    // Kein Ziel braucht eine Forschung (keine Baustelle will Ziegel). Die laufende Forschung „kilns“ kostet 2 IWP: Der
    // BrickMaker kommt nur für Wissen. Vorher bekam sie keine Wissenspunkte, und die KI blieb stehen
    startGame(makeKnowledgeDesc());
    hq().AddToInventory(GoodCounts::make(LOAM, 300), true);
    const auto kilns = world.GetTechTree().find("kilns");
    BOOST_TEST_REQUIRE(kilns.has_value());
    world.GetPlayer(curPlayer).GetResearch().SetCurrent(*kilns);
    startAI();
    world.GetPlayer(curPlayer).GetResearch().SetCurrent(*kilns);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* maker = planLine(BRICK_MAKER);
    BOOST_TEST_REQUIRE(maker);
    BOOST_TEST((maker->goal == civai::PlanGoal::Knowledge));
}

namespace {
/// Die laufende Forschung „kilns“ kostet 2 IWP. Nur das Gebäude `building` gibt welche. Die Grube sammelt Lehm für den
/// gesperrten Brennofen, die Wirtschaft braucht ihn noch nicht
struct KnowledgeHarvesterFixture : public PlannerFixture
{
    void start(const std::string& building, const std::function<void()>& prepare)
    {
        WorldDescription desc = makeDesc();
        desc.mapObjects[0].sizes = 16;
        TechnologyDesc kilns;
        kilns.name = "kilns";
        kilns.title = "Kilns";
        kilns.unlockedBuildings = {"Kiln"};
        kilns.knowledge = {{0, 2, 0}};
        desc.technologies.add(kilns);
        desc.buildingKnowledge[building] = {{0, 2, 0}};
        startGame(desc);
        prepare();
        civ::updateDistribution(world, curPlayer);
        startAI();
        const auto tech = world.GetTechTree().find("kilns");
        BOOST_TEST_REQUIRE(tech.has_value());
        world.GetPlayer(curPlayer).GetResearch().SetCurrent(*tech);
        for(unsigned i = 0; i < 6; i++)
            step();
    }
    /// Ein See mit Fischen neben dem Hauptquartier und Angeln für die Fishery
    void placeFish()
    {
        hq().AddToInventory(GoodCounts::make(GoodType::RodAndLine, 4), true);
        const auto water = GetWaterTerrain(world.GetDescription());
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(world.MakeMapPoint(hqPos + Position(5, 5)), 2))
        {
            MapNode& node = world.GetNodeWriteable(pt);
            node.t1 = node.t2 = water;
            node.resources = Resource(ResourceType::Fish, 7);
        }
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
            world.RecalcBQ(pt);
    }
    bool isPlannedForKnowledge(const BuildingType bld)
    {
        const civai::PlanLine* line = planLine(bld);
        return line && line->goal == civai::PlanGoal::Knowledge;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(KnowledgeHarvesterNeedsALongSource, KnowledgeHarvesterFixture)
{
    // F-211 „Gebäude nur für Wissen“ (Nutzer 2026-12-25): Die Grube sammelt rund 3 Lehm je Minute. 14 Vorkommen mit je
    // 16 Lehm (224) reichen länger als eine Stunde (176)
    start("Pit", [&] { placeBigDeposits(Position(4, 4), 14); });
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(countSites(PIT) == 1u);
    BOOST_TEST(getOrder(PIT).longSource);
}

BOOST_FIXTURE_TEST_CASE(NoKnowledgeHarvesterAtASmallSource, KnowledgeHarvesterFixture)
{
    // 6 Vorkommen (96 Lehm) reichen nur eine halbe Stunde: Danach verschwänden die Punkte mit der Grube
    start("Pit", [&] { placeBigDeposits(Position(4, 4), 6); });
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!isPlannedForKnowledge(PIT));
    BOOST_TEST(countSites(PIT) == 0u);
}

BOOST_FIXTURE_TEST_CASE(KnowledgeFisheryWhileFishIsNeeded, KnowledgeHarvesterFixture)
{
    // Im Lager liegt kein Fisch: Eine Fishery nur für Wissen arbeitet, sie ist erlaubt
    start("Fishery", [&] { placeFish(); });
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(BuildingType::Fishery) == 1u);
}

BOOST_FIXTURE_TEST_CASE(NoKnowledgeFisheryWhileFishIsSurplus, KnowledgeHarvesterFixture)
{
    // 100 Fische liegen im Lager, niemand braucht sie: Eine neue Fishery stünde still
    start("Fishery", [&] {
        placeFish();
        hq().AddToInventory(GoodCounts::make(GoodType::Fish, 100), true);
    });
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(world.GetPlayer(curPlayer).GetWareDistribution().IsUnwanted(GoodType::Fish));
    BOOST_TEST(!isPlannedForKnowledge(BuildingType::Fishery));
    BOOST_TEST(countSites(BuildingType::Fishery) == 0u);
}

BOOST_FIXTURE_TEST_CASE(SmallSourceIsGoodEnoughForWares, KnowledgeHarvesterFixture)
{
    // Gegenprobe: Wird der Lehm gebraucht (Baumaterial der Hütte), kommt die Grube auch an das kleine Vorkommen
    WorldDescription desc = makeDesc();
    desc.mapObjects[0].sizes = 16;
    const BuildingType hut = addHut(desc, 6, "Loam");
    startGame(desc);
    placeBigDeposits(Position(4, 4), 6);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    for(unsigned i = 0; i < 6; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(PIT) == 1u);
}

BOOST_FIXTURE_TEST_CASE(TransportGearForBusyPorters, PlannerFixture)
{
    // T85 „Transportmittel“: Hat die KI 45 Lagerträger, und ist mindestens die Hälfte der Stellen besetzt, plant sie
    // Körbe für sie. Der Korbflechter ist noch gesperrt: Sie erforscht ihn
    WorldDescription desc = makeDesc();
    WareDesc basketWare = desc.wares.front();
    basketWare.name = basketWare.title = "Basket";
    desc.wares.push_back(basketWare);
    TransportGearDesc gear;
    gear.ware = "Basket";
    gear.capacity = 100;
    gear.durability = 500;
    desc.transportGear.push_back(gear);
    WorkshopDesc weaver = desc.workshops.back();
    weaver.name = "Weaver";
    weaver.title = "WeaverTitle";
    weaver.inputs.clear();
    weaver.outputs = {{"Basket"}};
    desc.workshops.push_back(weaver);
    const BuildingType WEAVER = getCustomBuilding(static_cast<unsigned>(desc.workshops.size()) - 1u);
    TechnologyDesc weaving;
    weaving.name = "weaving";
    weaving.title = "Weaving";
    weaving.cost = {{{"Clay"}, 5}};
    weaving.unlockedBuildings = {"Weaver"};
    desc.technologies.add(weaving);
    BuiltinBuildingDesc headquarters;
    headquarters.name = "Headquarters";
    headquarters.porters = 90;
    desc.builtinBuildings.push_back(headquarters);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(CLAY, 20), true);
    hq().AddToInventory(PeopleCounts::make(Job::Helper, 60), true);
    startAI();
    // Eine Ladung passte nicht in die Hände, aber noch gibt es zu wenige Träger
    for(unsigned i = 0; i < 44; i++)
        hq().HireOwnPorter();
    hq().GetPorterCrew()->GearWasMissing(em.GetCurrentGF());
    planner()->Step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetReport().find("Transport: 44 von 90 Lagerträgern") != std::string::npos);
    BOOST_TEST(planner()->GetReport().find("Basket fehlen") == std::string::npos);
    executeCommands();
    hq().HireOwnPorter();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetReport().find("Transport: 45 von 90 Lagerträgern; 1 Basket fehlen") != std::string::npos);
    BOOST_TEST(
      planner()->GetReport().find("Weaver nicht erforscht; Forschung vorgemerkt – für Basket für den Transport")
      != std::string::npos);
    BOOST_TEST(planner()->GetReport().find("Forschung: weaving") != std::string::npos);
    // Danach baut sie ihn
    civ::completeResearch(world, curPlayer, *world.GetTechTree().find("weaving"));
    for(unsigned i = 0; i < 6 && countSites(WEAVER) == 0; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(WEAVER) == 1u);
}

BOOST_FIXTURE_TEST_CASE(CheapestTransportGearAndItsFeed, PlannerFixture)
{
    // T85, Schritt B: Von den Transportmitteln, die sie herstellen kann, plant die KI das mit den kleinsten Kosten je
    // Volumen und Knoten, Futter eingerechnet. Der Ox trägt 4 über 60 000 Knoten und frisst 1 Loam je 600, der Basket
    // trägt 1 über 500
    WorldDescription desc = makeDesc();
    const auto addGear = [&](const std::string& name, const unsigned capacity, const unsigned durability) {
        WareDesc ware = desc.wares.front();
        ware.name = ware.title = name;
        desc.wares.push_back(ware);
        TransportGearDesc gear;
        gear.ware = name;
        gear.capacity = capacity;
        gear.durability = durability;
        desc.transportGear.push_back(gear);
        WorkshopDesc maker = makeWorkshop(name + "Maker");
        maker.outputs = {{name}};
        desc.workshops.push_back(maker);
    };
    addGear("Basket", 100, 500);
    addGear("Ox", 400, 60000);
    desc.transportGear.back().fuel = FuelDesc();
    desc.transportGear.back().fuel->tags = {"Loam"};
    desc.transportGear.back().fuel->per = 600;
    BuiltinBuildingDesc headquarters;
    headquarters.name = "Headquarters";
    headquarters.porters = 60;
    desc.builtinBuildings.push_back(headquarters);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 40), true);
    hq().AddToInventory(PeopleCounts::make(Job::Helper, 60), true);
    startAI();
    for(unsigned i = 0; i < 50; i++)
        hq().HireOwnPorter();
    hq().GetPorterCrew()->GearWasMissing(em.GetCurrentGF());
    step();
    {
        BOOST_TEST_INFO(planner()->GetReport());
        BOOST_TEST(planner()->GetReport().find("Ox für den Transport") != std::string::npos);
        BOOST_TEST(planner()->GetReport().find("Basket für den Transport") == std::string::npos);
        BOOST_TEST(planner()->GetReport().find("als Futter oder Treibstoff") == std::string::npos);
    }
    // Was die Ox in den letzten 10 Minuten gefressen haben, plant sie auch weiter
    const unsigned kind = civ::getActiveContent().GetTransportGear(getCustomGood(3))->fuel.kind;
    for(unsigned i = 0; i < 30; i++)
        hq().UseFuel(LOAM, kind);
    BOOST_TEST(hq().GetPorterCrew()->GetFuel().GetParts(kind) == 30u * civ::Fuel::WARE_PARTS);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetReport().find("LoamTitle als Futter oder Treibstoff") != std::string::npos);
}

namespace {
struct CharburnerPlannerFixture : public PlannerFixture
{
    MapPoint place;
    void start()
    {
        ggs.setSelection(AddonId::CHARBURNER, 1);
        startGame(makeDesc());
        place = world.MakeMapPoint(hqPos + Position(0, 6));
        startAI();
        step();
    }
    AIInterface& aiInterface() { return static_cast<AIJH::AIPlayerJH&>(*ai).GetInterface(); }
    unsigned getNearestToPlace(const MapPoint from, const std::vector<Direction>& route)
    {
        unsigned result = 100;
        MapPoint pt = from;
        for(unsigned i = 0; i + 1u < route.size(); i++)
        {
            pt = world.GetNeighbour(pt, route[i]);
            result = std::min(result, world.CalcDistance(pt, place));
        }
        return result;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(RoadsKeepAwayFromACharburner, CharburnerPlannerFixture)
{
    // F-209 „Platz für Meiler“ (Nutzer 2026-12-25)
    start();
    const MapPoint west = world.MakeMapPoint(place + Position(-5, 0)),
                   east = world.MakeMapPoint(place + Position(5, 0));
    std::vector<Direction> route;
    BOOST_TEST_REQUIRE(aiInterface().FindFreePathForNewRoad(west, east, &route));
    BOOST_TEST(getNearestToPlace(west, route) <= 3u);
    // Mit einem Köhler dazwischen führt die Straße um seinen Umkreis herum
    world.SetBuildingSite(BuildingType::Charburner, place, curPlayer);
    BOOST_TEST_REQUIRE(aiInterface().GetCharburners().size() == 1u);
    route.clear();
    BOOST_TEST_REQUIRE(aiInterface().FindFreePathForNewRoad(west, east, &route));
    BOOST_TEST(getNearestToPlace(west, route) == 4u);
    // Er selbst wird angeschlossen
    const MapPoint flagPt = world.GetNeighbour(place, Direction::SouthEast);
    route.clear();
    BOOST_TEST(aiInterface().FindFreePathForNewRoad(flagPt, east, &route));
}

BOOST_FIXTURE_TEST_CASE(CharburnerNeedsSpaceForPiles, CharburnerPlannerFixture)
{
    start();
    // Freies Land: genug Platz für mindestens 3 Meiler neben der Straße, die ihn anschließt
    BOOST_TEST(planner()->CountPilePlaces(place) >= civai::EconomyPlanner::MIN_PILE_PLACES);
    // 6 Fahnen im Umkreis: Neben jeder darf kein Meiler stehen
    for(const Position offset :
        {Position(-3, 0), Position(3, 0), Position(-2, -2), Position(2, -2), Position(-2, 2), Position(2, 2)})
        world.SetFlag(world.MakeMapPoint(place + offset), curPlayer);
    BOOST_TEST(planner()->CountPilePlaces(place) < civai::EconomyPlanner::MIN_PILE_PLACES);
}

namespace {
/// Zum BrickMaker (2 IWP beim Bau, hier weiter mit Lehm) kommt der „Scribe“: Er bringt beim Bau nichts, macht aber aus
/// Lehm Wissensmedien, 1,2 je Minute. Die Technologie „kilns“ kostet `points` der Art
WorldDescription makeMediaDesc(const KnowledgeValues& points)
{
    WorldDescription desc = makeKnowledgeDesc();
    WareDesc medium = makeWare("TabletIWP");
    medium.kind = {"Tablet"};
    medium.knowledge = {{0, 1, 0}};
    desc.wares.push_back(medium);
    medium = makeWare("TabletMWP");
    medium.kind = {"Tablet"};
    medium.knowledge = {{0, 0, 1}};
    desc.wares.push_back(medium);
    WorkshopDesc scribe = makeWorkshop("Scribe");
    scribe.inputs = {InputDesc{{"Loam"}}};
    scribe.outputs = {{"Tablet"}};
    scribe.workTime = 1000;
    desc.workshops.push_back(scribe);
    desc.technologies.getMutable(desc.technologies.getIndex("kilns")).knowledge = points;
    return desc;
}
const BuildingType SCRIBE = getCustomBuilding(5);

struct MediaPlannerFixture : public PlannerFixture
{
    /// Die laufende Forschung „kilns“ kostet `points`, im Lager liegen `numLoam` Lehm
    void start(const KnowledgeValues& points, const unsigned numLoam)
    {
        startGame(makeMediaDesc(points));
        hq().AddToInventory(GoodCounts::make(LOAM, numLoam), true);
        startAI();
        const auto kilns = world.GetTechTree().find("kilns");
        BOOST_TEST_REQUIRE(kilns.has_value());
        world.GetPlayer(curPlayer).GetResearch().SetCurrent(*kilns);
        step();
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(MediaCountForTheKnowledgeBuilding, MediaPlannerFixture)
{
    // F-156 „Medien bei der Wahl der KI“ (Nutzer 2026-12-23): 10 IWP fehlen. Der BrickMaker bringt 2 beim Bau. Der
    // Scribe bringt beim Bau nichts, aber 1,2 Medien je Minute × 30 Minuten × 0,5 im Hauptquartier = 18
    start({{0, 10, 0}}, 300);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Industry) == 18.,
               boost::test_tools::tolerance(0.01));
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Agriculture) == 0.);
    BOOST_TEST(planner()->GetMediaPoints(BRICK_MAKER, civ::KnowledgeType::Industry) == 0.);
    const civai::PlanLine* scribe = planLine(SCRIBE);
    BOOST_TEST_REQUIRE(scribe);
    BOOST_TEST((scribe->goal == civai::PlanGoal::Knowledge));
    BOOST_TEST(scribe->target == 1u);
    BOOST_TEST(!planLine(BRICK_MAKER));
    // Steht die Baustelle, reichen ihre Medien: kein weiteres Gebäude für Wissen
    for(unsigned i = 0; i < 4 && countSites(SCRIBE) == 0u; i++)
        step();
    BOOST_TEST_REQUIRE(countSites(SCRIBE) == 1u);
    for(unsigned i = 0; i < 3; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(SCRIBE) == 1u);
    BOOST_TEST(findOrder(BRICK_MAKER) == -1);
    BOOST_TEST(!planLine(BRICK_MAKER));
}

BOOST_FIXTURE_TEST_CASE(MediaOnlyAsFarAsTheInputsGo, MediaPlannerFixture)
{
    // 18 Lehm reichen in 30 Minuten für 0,6 je Minute, die Hälfte: 9 Punkte. Der Scribe steht jetzt im Plan und zählt
    // als vorhanden (numOwn = 1). Für einen zweiten bleibt nichts
    start({{0, 10, 0}}, 18);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(planLine(SCRIBE));
    BOOST_TEST(planLine(SCRIBE)->target == 1u);
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Industry, 1) == 9.,
               boost::test_tools::tolerance(0.01));
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Industry) == 0.);
}

BOOST_FIXTURE_TEST_CASE(NoMediaWithoutInputs, MediaPlannerFixture)
{
    start({{0, 10, 0}}, 0);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Industry) == 0.);
    BOOST_TEST(!planLine(SCRIBE));
}

BOOST_FIXTURE_TEST_CASE(MediaForMilitaryKnowledge, MediaPlannerFixture)
{
    // Militärpunkte bringt nicht nur die Ausdehnung: Der Scribe macht sie aus Lehm. Fehlen IWP und MWP, teilt er sie
    // sich nach den fehlenden Punkten auf (danach stellt die KI den Regler „Wissen“)
    start({{0, 5, 15}}, 300);
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Industry) == 4.5,
               boost::test_tools::tolerance(0.01));
    BOOST_TEST(planner()->GetMediaPoints(SCRIBE, civ::KnowledgeType::Military) == 13.5,
               boost::test_tools::tolerance(0.01));
    BOOST_TEST(planLine(SCRIBE));
}

BOOST_FIXTURE_TEST_CASE(PlansEverySourceOfABuildingAlone, PlannerFixture)
{
    // Zusammengelegte Gebäude (T52): Die Grube holt Lehm oder Zinn. Die Hütte kostet Zinn. Lehm liegt näher, aber die
    // KI baut die Grube am Zinn. Diese hilft danach nicht gegen einen Mangel an Lehm
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Tin")); // Ware 2
    MapObjectDesc tin = desc.mapObjects.front();
    tin.name = "TinDeposit";
    tin.title = "TinDepositTitle";
    desc.mapObjects.push_back(tin);
    WorkshopDesc& pit = desc.workshops.front();
    pit.collectObject.clear();
    pit.collectRadius = 3;
    pit.outputs.clear();
    for(const auto& [object, ware] :
        std::vector<std::pair<std::string, std::string>>{{"LoamDeposit", "Loam"}, {"TinDeposit", "Tin"}})
    {
        RecipeDesc recipe;
        recipe.object = object;
        OutputDesc output;
        output.tags = {ware};
        recipe.outputs = {output};
        pit.recipes.push_back(recipe);
    }
    WorkshopDesc hut = makeWorkshop("Hut");
    hut.cost = {{{"Tin"}, 6}};
    desc.workshops.push_back(hut);
    WorkshopDesc house = makeWorkshop("House");
    house.cost = {{{"Loam"}, 6}};
    desc.workshops.push_back(house);
    startGame(desc);
    placeDeposits(Position(3, 0));
    const Position tinOffset(-6, -3);
    for(const Position delta : {Position(0, 0), Position(1, 0), Position(0, 1)})
        placeObject(tinOffset + delta, [](MapPoint pt) { return new noDeposit(pt, 1, 1); });
    BOOST_TEST_REQUIRE(placeSite(getCustomBuilding(2)).isValid());
    startAI();
    const auto findLine = [&](const int group) -> const civai::PlanLine* {
        for(const civai::PlanLine& line : planner()->GetPlan())
        {
            if(line.building == PIT && line.group == group)
                return &line;
        }
        return nullptr;
    };
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findLine(1));
    BOOST_TEST(findLine(1)->target == 1u);
    BOOST_TEST(!findLine(0));
    for(unsigned i = 0; i < 4 && countSites(PIT) == 0; i++)
        step();
    BOOST_TEST_REQUIRE(countSites(PIT) == 1u);
    const MapPoint site = findSite(PIT);
    BOOST_TEST(world.CalcDistance(site, world.MakeMapPoint(hqPos + tinOffset)) <= 4u);
    BOOST_TEST(planner()->GetGroupAt(PIT, site) == 1);
    // Ein Haus braucht jetzt Lehm: Die Grube am Zinn zählt nur für Zinn
    BOOST_TEST_REQUIRE(placeSite(getCustomBuilding(3)).isValid());
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findLine(0));
    BOOST_TEST(findLine(0)->have == 0u);
    BOOST_TEST(findLine(0)->target == 1u);
    BOOST_TEST_REQUIRE(findLine(1));
    BOOST_TEST(findLine(1)->have == 1u);
}

namespace {
/// Schwerter und Keulen sind Waffen. Keulen (Ware 2) macht der ClubMaker (Werkstatt 2) aus Lehm
const BuildingType CLUB_MAKER = getCustomBuilding(2);
WorldDescription makeClubDesc(const std::vector<TagQuery>& recruitment)
{
    WorldDescription desc = makeDesc();
    BuiltinWareDesc sword;
    sword.kind = {"Weapon"};
    desc.builtinWares["Sword"] = sword;
    WareDesc club = makeWare("Club");
    club.kind = {"Weapon"};
    desc.wares.push_back(club);
    WorkshopDesc maker = makeWorkshop("ClubMaker");
    maker.inputs = {InputDesc{{"Loam"}}};
    maker.outputs = {{"Club"}};
    desc.workshops.push_back(maker);
    desc.recruitment = recruitment;
    return desc;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SoldiersWithAnyWeapon, PlannerFixture)
{
    // T37 (F-130, Nutzer 2026-12-22): Eine Keule aus Lehm ist auch eine Waffe. Zu Schwertern gibt es hier keinen Weg,
    // also baut die KI für ihre Soldaten Keulen
    startGame(makeClubDesc({{"Weapon"}}));
    placeDeposits();
    hq().AddToInventory(PeopleCounts::make(Job::Private, 40), true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->IsSoldierGoalActive());
    const civai::PlanLine* line = planLine(CLUB_MAKER);
    BOOST_TEST_REQUIRE(line);
    BOOST_TEST((line->goal == civai::PlanGoal::Soldiers));
    BOOST_TEST(planLine(PIT));
}

BOOST_FIXTURE_TEST_CASE(WeaponsWaitForTheBeer, PlannerFixture)
{
    // Ein Soldat braucht auch Bier, und dazu gibt es hier keinen Weg (kein Wasser, kein Getreide). Ohne Bier nützen
    // Keulen nichts: Kein ClubMaker
    startGame(makeClubDesc({{"Beer"}, {"Weapon"}}));
    placeDeposits();
    hq().AddToInventory(PeopleCounts::make(Job::Private, 40), true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->IsSoldierGoalActive());
    BOOST_TEST(!planLine(CLUB_MAKER));
    // Mit 5 Bier im Lager braucht die KI Waffen für 5 Soldaten
    hq().AddToInventory(GoodCounts::make(GoodType::Beer, 5), true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planLine(CLUB_MAKER));
}

BOOST_FIXTURE_TEST_CASE(GrowsFasterWithSpareMaterial, PlannerFixture)
{
    // F-125 (Nutzer, 2026-12-22): 2 Militärbaustellen, je 3 Militärgebäude, für die das Baumaterial übrig ist, eine
    // mehr, höchstens 6. Das Soldatenziel wächst ab 10 übrigen, höchstens auf das Dreifache
    using civai::EconomyPlanner;
    BOOST_TEST(EconomyPlanner::GetMaxExpansionSites(0) == 2u);
    BOOST_TEST(EconomyPlanner::GetMaxExpansionSites(2.9) == 2u);
    BOOST_TEST(EconomyPlanner::GetMaxExpansionSites(3) == 3u);
    BOOST_TEST(EconomyPlanner::GetMaxExpansionSites(100) == 6u);
    BOOST_TEST(EconomyPlanner::GetSoldierGrowth(9) == 1.);
    BOOST_TEST(EconomyPlanner::GetSoldierGrowth(20) == 2.);
    BOOST_TEST(EconomyPlanner::GetSoldierGrowth(500) == 3.);
    // Viel Startvorrat, aber noch keine eigene Herstellung: Nichts ist übrig
    startGame(makeDesc(), 400);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 91), true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetSpareMilitaryBuildings() == 0.);
    BOOST_TEST(!planner()->IsSoldierGoalActive());
    // In den letzten 10 Minuten wurden 60 Bretter hergestellt, mehr als die Ausdehnung braucht (2 alle 3 Minuten)
    world.GetPlayer(curPlayer).IncreaseInventoryWare(GoodType::Boards, 60, WareSource::Production);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->GetSpareMilitaryBuildings() > 100.);
    BOOST_TEST(planner()->IsSoldierGoalActive());
}

BOOST_AUTO_TEST_CASE(ForestersOfAGroupShareTheirTrees)
{
    // Holzfäller 0,53 Bäume je Minute, Förster 0,78 (Spieldaten)
    const auto sum = [](const std::vector<double>& values) {
        return std::accumulate(values.begin(), values.end(), 0.);
    };
    // 3 Holzfäller, 2 Förster erreichen alle: 1,56 von 1,59 Bäumen, fast alles gedeckt
    std::vector<double> planted = civai::EconomyPlanner::ShareRenewers({{0, 1}, {0, 1}, {0, 1}}, 2, 0.53, 0.78);
    BOOST_TEST(sum(planted) == 1.56, boost::test_tools::tolerance(1e-3));
    for(const double trees : planted)
        BOOST_TEST(trees >= 0.9 * 0.53);
    // Holzfäller 0 steht nur bei Förster 0, Holzfäller 1 bei beiden: 1 bekommt seine Bäume von 1, 0 bleibt nicht
    // zurück. Zu gleichen Teilen bekäme 0 nur 0,39 Bäume, und ein dritter Förster käme
    planted = civai::EconomyPlanner::ShareRenewers({{0}, {0, 1}}, 2, 0.53, 0.78);
    BOOST_TEST(planted[0] == 0.53, boost::test_tools::tolerance(1e-3));
    BOOST_TEST(planted[1] == 0.53, boost::test_tools::tolerance(1e-3));
    // In umgekehrter Reihenfolge: Holzfäller 0 nimmt zuerst von Förster 0 und muss ihn für 1 wieder abgeben
    planted = civai::EconomyPlanner::ShareRenewers({{0, 1}, {0}}, 2, 0.53, 0.78);
    BOOST_TEST(planted[0] == 0.53, boost::test_tools::tolerance(1e-3));
    BOOST_TEST(planted[1] == 0.53, boost::test_tools::tolerance(1e-3));
    // Ohne Förster in der Nähe: keine Bäume
    planted = civai::EconomyPlanner::ShareRenewers({{}, {0}}, 1, 0.53, 0.78);
    BOOST_TEST(planted[0] == 0.);
    BOOST_TEST(planted[1] == 0.53, boost::test_tools::tolerance(1e-3));
}

BOOST_FIXTURE_TEST_CASE(NewWoodcutterInAForestIsClearing, PlannerFixture)
{
    // Holz wird gebraucht (Bretter für die Ausdehnung): Ein Holzfäller kommt in den Wald. Mit mindestens WOOD_LOW_TREES
    // Bäumen in seiner Reichweite ist er rodend und bekommt keinen Förster
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const MapPoint pos = findSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, 6) >= 12u);
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
    BOOST_TEST(planner()->IsClearingWoodcutter(pos));
    step();
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterBecomesPermanentWhenNeeded, PlannerFixture)
{
    // Aufstieg: Der rodende Holzfäller hat weniger als WOOD_LOW_TREES Bäume, die Zielwirtschaft braucht Holzfäller
    // (Bretter für die Hütte), kein dauerhafter ist da, und ein Förster passt in seine Reichweite: Er wird dauerhaft
    // und bekommt einen Förster
    WorldDescription desc = makeDesc();
    addHut(desc, 60, "Boards");
    startGame(desc, 3);
    const BuildingType hut = getCustomBuilding(2);
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Saw, 2), true);
    placeTrees(Position(-5, 3), 5);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    this->SetClearingWoodcutter(pos, true);
    BOOST_TEST_REQUIRE(world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* woodcutters = planLine(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(woodcutters);
    BOOST_TEST_REQUIRE(woodcutters->target >= 1u);
    BOOST_TEST(!world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
    BOOST_TEST(!planner()->IsClearingWoodcutter(pos));
    step();
    const civai::Order& forester = getOrder(BuildingType::Forester);
    BOOST_TEST((forester.near == pos));
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterInAForestStaysClearing, PlannerFixture)
{
    // Ein rodender Holzfäller mit noch mindestens WOOD_LOW_TREES Bäumen bleibt rodend und bekommt keinen Förster, auch
    // wenn die Zielwirtschaft Holzfäller braucht: Erst wenn sein Wald fast gefällt ist, kann er dauerhaft werden
    WorldDescription desc = makeDesc();
    addHut(desc, 60, "Boards");
    startGame(desc, 3);
    const BuildingType hut = getCustomBuilding(2);
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    placeTrees(Position(-5, 3), FOREST);
    const MapPoint pos = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), pos, 6) >= 12u);
    this->SetClearingWoodcutter(pos, true);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
}

BOOST_FIXTURE_TEST_CASE(NoPromotionBesideAnotherClearingWoodcutter, PlannerFixture)
{
    // Wie ClearingWoodcutterBecomesPermanentWhenNeeded, aber im Umkreis steht ein zweiter rodender Holzfäller: Neben
    // ihm darf kein Förster stehen, der dauerhafte bekäme also keinen (Nutzer, 2026-12-25). Beide bleiben rodend, bis
    // einer weg ist. Der andere wird dann dauerhaft
    WorldDescription desc = makeDesc();
    addHut(desc, 60, "Boards");
    startGame(desc, 3);
    const BuildingType hut = getCustomBuilding(2);
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 3), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Saw, 2), true);
    // Ein Förster für den ersten steht schon am linken Rand, weit genug vom anderen: Nur die Regel hält den Aufstieg
    // auf
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(-4, -1));
    const MapPoint other = world.MakeMapPoint(hqPos + Position(6, 2));
    for(const MapPoint pt : {pos, other})
    {
        BOOST_TEST_REQUIRE((world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut));
        BuildingFactory::CreateBuilding(world, BuildingType::Woodcutter, pt, curPlayer, Nation::Romans);
        world.RecalcBQAroundPointBig(pt);
    }
    const MapPoint forester = world.MakeMapPoint(hqPos + Position(-7, -2));
    BOOST_TEST_REQUIRE((world.GetBQ(forester, curPlayer) >= BuildingQuality::Hut));
    BuildingFactory::CreateBuilding(world, BuildingType::Forester, forester, curPlayer, Nation::Romans);
    placeTrees(Position(-5, 3), 5);
    BOOST_TEST_REQUIRE(world.CalcDistance(pos, other) <= 12u);
    BOOST_TEST_REQUIRE(world.CalcDistance(forester, pos) <= 6u);
    BOOST_TEST_REQUIRE(world.CalcDistance(forester, other) > 12u);
    this->SetClearingWoodcutter(pos, true);
    this->SetClearingWoodcutter(other, true);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(planLine(BuildingType::Woodcutter));
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
    BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(other));

    this->DestroyBuilding(other);
    // Der Aufstieg wird nicht in jedem Schritt geprüft
    for(unsigned gf = 0; gf < 400; ++gf)
        em.ExecuteNextGF();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!world.GetPlayer(curPlayer).IsClearingWoodcutter(pos));
}

BOOST_FIXTURE_TEST_CASE(EveryForestIsCleared, PlannerFixture)
{
    // Roden (F-205): Holz wird nicht gebraucht (die Säge ist gesperrt, sonst braucht es hier niemand). In jeden Wald
    // kommt trotzdem ein rodender Holzfäller, mehrere gleichzeitig (keine Höchstzahl), und keiner bekommt einen Förster
    startGame(makeDesc(), 400, 10);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 6), true);
    world.GetPlayer(curPlayer).DisableBuilding(BuildingType::Sawmill);
    placeTrees(Position(-6, 3), FOREST);
    placeTrees(Position(3, -4), FOREST);
    startAI();
    for(unsigned i = 0; i < 6; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* line = planLine(BuildingType::Woodcutter);
    BOOST_TEST((!line || line->target == 0u));
    unsigned numClearing = 0;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
    {
        if(site->GetBuildingType() != BuildingType::Woodcutter)
            continue;
        BOOST_TEST(world.GetPlayer(curPlayer).IsClearingWoodcutter(site->GetPos()));
        ++numClearing;
    }
    BOOST_TEST(numClearing >= 2u);
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
    BOOST_TEST(countSites(BuildingType::Forester) == 0u);
}

BOOST_FIXTURE_TEST_CASE(ForestOnAnIslandDoesNotStopTheClearing, PlannerFixture)
{
    // Der größere Wald steht auf einer Insel (Ring aus Wasser): Kein Holzfäller kommt zu Fuß hin. Die KI prüft je Suche
    // nur einige Plätze und merkt sich die erfolglosen, sonst käme der andere Wald nie dran
    startGame(makeDesc(), 400, 10);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 6), true);
    world.GetPlayer(curPlayer).DisableBuilding(BuildingType::Sawmill);
    const MapPoint island = world.MakeMapPoint(hqPos + Position(-6, 3));
    const auto water = GetWaterTerrain(world.GetDescription());
    for(const MapPoint pt : world.GetPointsInRadius(island, 5))
    {
        if(world.CalcDistance(island, pt) < 4)
            continue;
        MapNode& node = world.GetNodeWriteable(pt);
        node.t1 = node.t2 = water;
    }
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
        world.RecalcBQ(pt);
    BOOST_TEST_REQUIRE(placeTreesAround(island, 3, 37) >= 30u);
    const MapPoint mainland = world.MakeMapPoint(hqPos + Position(3, -4));
    placeTrees(Position(3, -4), 13);
    BOOST_TEST_REQUIRE(!world.FindHumanPath(world.GetNeighbour(hqPos, Direction::SouthEast), island, 40));
    startAI();
    for(unsigned i = 0; i < 40; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    const auto& clearing = world.GetPlayer(curPlayer).GetClearingWoodcutters();
    BOOST_TEST_REQUIRE(clearing.size() == 1u);
    BOOST_TEST(world.CalcDistance(clearing.front(), mainland) <= 6u);
}

BOOST_FIXTURE_TEST_CASE(NoClearingBesideAForester, PlannerFixture)
{
    // Der Förster pflanzt nach: Im selben Wald würde ein rodender Holzfäller nie fertig. Die Umkreise beider
    // überschneiden sich nicht
    startGame(makeDesc(), 400, 10);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 6), true);
    world.GetPlayer(curPlayer).DisableBuilding(BuildingType::Sawmill);
    placeTrees(Position(-6, 3), FOREST);
    const MapPoint forester = world.MakeMapPoint(hqPos + Position(-3, -3));
    BOOST_TEST_REQUIRE((world.GetBQ(forester, curPlayer) >= BuildingQuality::Hut));
    BuildingFactory::CreateBuilding(world, BuildingType::Forester, forester, curPlayer, Nation::Romans);
    startAI();
    for(unsigned i = 0; i < 4; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    for(const MapPoint pos : world.GetPlayer(curPlayer).GetClearingWoodcutters())
        BOOST_TEST(world.CalcDistance(pos, forester) > 12u);
}

namespace {
/// Zwei Welten in einem Testfall: Die Straßen baut die Vorrichtung selbst
struct RoadPlannerFixture : public PlannerFixture
{
    void connect(const MapPoint pos) { this->BuildRoadForBlds(pos, hqPos); }
};
} // namespace

BOOST_AUTO_TEST_CASE(IdleWoodcuttersDoNotLowerTheExpectedOutput)
{
    // F-206: 3 Holzfäller stehen seit 5 Minuten ohne Bäume da. Wie viele Holzfäller die KI für die Hütte braucht, hängt
    // nicht von ihnen ab: Ein neuer kommt dorthin, wo Bäume stehen. Früher rechnete die KI mit der halben Leistung,
    // also mit doppelt so vielen
    std::vector<double> buildings;
    for(const bool withIdle : {false, true})
    {
        RoadPlannerFixture fixture;
        WorldDescription desc = makeDesc();
        const BuildingType hut = addHut(desc, 60, "Wood");
        fixture.startGame(desc);
        fixture.hq().AddToInventory(GoodCounts::make(GoodType::Axe, 6), true);
        if(withIdle)
        {
            for(unsigned i = 0; i < 3; ++i)
            {
                const MapPoint pos = placeWoodcutter(fixture);
                BOOST_TEST_REQUIRE(pos.isValid());
                fixture.connect(pos);
            }
        }
        for(unsigned gf = 0; gf < 5 * EconomyStatistics::GetGFsPerMinute(); ++gf)
            fixture.em.ExecuteNextGF();
        fixture.placeTrees(Position(3, -4), FOREST);
        BOOST_TEST_REQUIRE(fixture.placeSite(hut).isValid());
        fixture.startAI();
        fixture.step();
        BOOST_TEST_INFO(fixture.planner()->GetReport());
        const civai::PlanLine* line = fixture.planLine(BuildingType::Woodcutter);
        BOOST_TEST_REQUIRE(line);
        buildings.push_back(line->buildings / line->perMinute);
    }
    BOOST_TEST(buildings[1] == buildings[0], boost::test_tools::tolerance(0.05));
}

BOOST_FIXTURE_TEST_CASE(NoForesterWithoutSaplings, PlannerFixture)
{
    // F-206: Der Förster braucht Setzlinge, und die bringt nur ein gefällter Baum. Auf der Karte steht kein Baum, im
    // Lager liegt kein Setzling: Weder ein Förster noch ein Holzfäller neben ihm würde je arbeiten. Mit Setzlingen im
    // Lager kommt der Förster
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("PineSapling"));
    const GoodType sapling = getCustomGood(2);
    BuiltinBuildingDesc forester;
    forester.name = "Forester";
    forester.fields = {"inputs"};
    forester.inputs = std::vector<InputDesc>{InputDesc{{"PineSapling"}}};
    desc.builtinBuildings.push_back(forester);
    const BuildingType hut = addHut(desc, 60, "Wood");
    startGame(desc, 100);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 6), true);
    hq().AddToInventory(PeopleCounts::make(Job::Forester, 3), true);
    const MapPoint woodcutter = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(woodcutter.isValid());
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    for(unsigned i = 0; i < 4; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(findOrder(BuildingType::Forester) == -1);
    BOOST_TEST(countSites(BuildingType::Forester) == 0u);
    BOOST_TEST(countSites(BuildingType::Woodcutter) == 0u);

    hq().AddToInventory(GoodCounts::make(sapling, 10), true);
    for(unsigned i = 0; i < 4; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST((findOrder(BuildingType::Forester) >= 0 || countSites(BuildingType::Forester) > 0u));
}

BOOST_FIXTURE_TEST_CASE(NoBuildingIsStoppedByThePlanner, PlannerFixture)
{
    // Der Planer hält kein Gebäude an (Nutzer, 2026-12-17: „Im Idealfall sollte kein Gebäude jemals manuell angehalten
    // werden“): auch keinen Förster im dichten Wald (er findet dort keinen Platz zum Pflanzen) und keinen Holzfäller,
    // von dem die Zielwirtschaft weniger braucht, als da sind
    startGame(makeDesc());
    const MapPoint woodcutter = placeWoodcutter(*this);
    BOOST_TEST_REQUIRE(woodcutter.isValid());
    MapPoint forester = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadiusWithCenter(woodcutter, 4))
    {
        if(world.CalcDistance(pt, woodcutter) >= 3 && world.GetNode(pt).owner == curPlayer + 1u
           && world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut)
        {
            BuildingFactory::CreateBuilding(world, BuildingType::Forester, pt, curPlayer, Nation::Romans);
            forester = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(forester.isValid());
    placeTreesAround(forester, 6, 40);
    BOOST_TEST_REQUIRE(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), forester, 6) >= 28u);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 200), true);
    startAI();
    for(unsigned i = 0; i < 5; ++i)
    {
        em.ExecuteNextGF();
        step();
    }
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!world.GetSpecObj<nobUsual>(forester)->IsProductionDisabled());
    BOOST_TEST(!world.GetSpecObj<nobUsual>(woodcutter)->IsProductionDisabled());
}

BOOST_FIXTURE_TEST_CASE(ExistingBuildingsComeBeforeNewOnes, PlannerFixture)
{
    // Vorhandene Leistung zählt vor jedem neuen Gebäude, auch pausierte (Nutzer, 2026-12-17: „neue Erzeuger, obwohl die
    // meisten vorhandenen angehalten sind“). Die Hütte braucht 6 Ton in 10 Minuten; ein Brennofen und eine Grube
    // stehen, die Gesamtverteilung hat sie angehalten: kein zweiter Brennofen, keine zweite Grube
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    for(const auto& [bld, offset] : {std::make_pair(KILN, Position(-4, -3)), std::make_pair(PIT, Position(6, 2))})
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, curPlayer, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
    }
    startAI();
    pauseInDistribution(CLAY);
    pauseInDistribution(LOAM);
    for(unsigned i = 0; i < 3; ++i)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* line = planLine(KILN);
    BOOST_TEST_REQUIRE(line);
    BOOST_TEST(line->have == 1u);
    BOOST_TEST(line->target == 1u);
    BOOST_TEST(findOrder(KILN) == -1);
    BOOST_TEST(findOrder(PIT) == -1);
    BOOST_TEST(countSites(KILN) == 0u);
}

BOOST_FIXTURE_TEST_CASE(ProductsOfATreeSpeciesCountAsMade, PlannerFixture)
{
    // Bast bringt der Holzfäller nur von Birken. Die Holzfäller stehen in einem Wald aus Kiefern und sind frei, bringen
    // also Holz, aber nie Bast. Die Hütte braucht Tuch, der Weber macht es aus Fasern (Bast oder Schilf): Die KI
    // rechnet nicht mit dem Bast der Holzfäller, sondern baut den Schilfsammler
    WorldDescription desc = makeDesc();
    WareDesc bast = makeWare("Bast");
    bast.kind = {"Fibers"};
    WareDesc reed = makeWare("Reed");
    reed.kind = {"Fibers"};
    desc.wares.push_back(bast);
    desc.wares.push_back(reed);
    desc.wares.push_back(makeWare("Cloth"));
    BuiltinBuildingDesc woodcutter;
    woodcutter.name = "Woodcutter";
    woodcutter.fields = {"recipes"};
    RecipeDesc felling;
    felling.outputs = {civTest::makeOutput({"Wood"}), civTest::makeOutput({"Bast"})};
    felling.outputs[1].trees = {"Birch"};
    woodcutter.recipes = std::vector<RecipeDesc>{felling};
    desc.builtinBuildings.push_back(woodcutter);
    WorkshopDesc reedCollector = makeWorkshop("ReedCollector");
    reedCollector.collectObject = "LoamDeposit";
    reedCollector.collectRadius = 6;
    reedCollector.outputs = {{"Reed"}};
    desc.workshops.push_back(reedCollector);
    WorkshopDesc weaver = makeWorkshop("Weaver");
    weaver.inputs = {InputDesc{{"Fibers"}}};
    weaver.outputs = {{"Cloth"}};
    desc.workshops.push_back(weaver);
    const BuildingType collectorType = getCustomBuilding(2), weaverType = getCustomBuilding(3);
    const BuildingType hut = addHut(desc, 6, "Cloth");
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 3), true);
    // Holzfäller im Kiefernwald, zusammen mindestens 10 Minuten Arbeit (vorher zählen die Spieldaten)
    for(unsigned i = 0; i < 3; ++i)
    {
        const MapPoint pos = placeWoodcutter(*this);
        BOOST_TEST_REQUIRE(pos.isValid());
        this->BuildRoadForBlds(pos, hqPos);
        BOOST_TEST_REQUIRE(placeTreesAround(pos, 5, 12) >= 10u);
    }
    const EconomyStatistics& statistics = world.GetPlayer(curPlayer).GetEconomyStatistics();
    RTTR_SKIP_GFS(5 * EconomyStatistics::GetGFsPerMinute());
    const unsigned gf = em.GetCurrentGF();
    BOOST_TEST(statistics.GetProducedBy(BuildingType::Woodcutter, GoodType::Wood, 10, gf) > 0u);
    BOOST_TEST(statistics.GetProducedBy(BuildingType::Woodcutter, getCustomGood(2), 10, gf) == 0u);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(planLine(weaverType));
    const civai::PlanLine* line = planLine(collectorType);
    BOOST_TEST_REQUIRE(line);
    BOOST_TEST(line->target >= 1u);
}

BOOST_FIXTURE_TEST_CASE(ConverterInsteadOfMoreHarvesters, PlannerFixture)
{
    // Nettoertrag eines Umwandlers (Konzept 7.7): Das Sägewerk macht aus 1 Stamm 2 Bretter, und beides ist
    // Baumaterial: 1 mehr je Schritt. Mit vorhandenen Holzfällern verarbeitet es deren Stämme und macht sich schneller
    // bezahlt als dauerhafte Holzfäller mit eigenem Wald und Förster
    WorldDescription desc = makeDesc();
    WorkshopDesc hut = makeWorkshop("Hut");
    WareDesc timber = makeWare("Timber");
    timber.kind = {"HutMaterial"};
    WareDesc plank = makeWare("Plank");
    plank.kind = {"HutMaterial"};
    desc.wares.push_back(timber);
    desc.wares.push_back(plank);
    // Der Fäller sammelt Timber von Vorkommen (langsam), die Säge macht aus 1 Timber 2 Plank
    WorkshopDesc feller = makeWorkshop("Feller");
    feller.collectObject = "LoamDeposit";
    feller.collectRadius = 6;
    feller.outputs = {{"Timber"}};
    feller.workTime = 1000;
    desc.workshops.push_back(feller);
    WorkshopDesc saw = makeWorkshop("Saw");
    saw.inputs = {InputDesc{{"Timber"}}};
    saw.outputs = {{"Plank"}};
    saw.outputRatio = 200;
    saw.workTime = 1000;
    desc.workshops.push_back(saw);
    hut.cost = {{{"HutMaterial"}, 20}};
    desc.workshops.push_back(hut);
    const BuildingType fellerType = getCustomBuilding(2), sawType = getCustomBuilding(3),
                       hutType = getCustomBuilding(4);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hutType).isValid());
    // 1 Fäller steht. Die Hütte braucht 20 in 10 Minuten = 2 je Minute, der Fäller gibt weniger
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(6, 2));
    BuildingFactory::CreateBuilding(world, fellerType, pos, curPlayer, Nation::Romans);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
    this->BuildRoadForBlds(pos, hqPos);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* line = planLine(sawType);
    BOOST_TEST_REQUIRE(line);
    BOOST_TEST(line->target >= 1u);
    BOOST_TEST((line->goal == civai::PlanGoal::Material));
    // Ihr Eingang kommt aus dem Bedarf selbst (die Säge gibt netto 1 je Schritt), und die Säge steht mit dem Vergleich
    // im Bericht
    BOOST_TEST(line->compare.find("Amortisation") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(HuntersShareTheAnimals, PlannerFixture)
{
    // Nutzer, 2026-12-17: Jäger brauchen genug eigene Tiere. 12 Hirsche reichen für einen Jäger (9). Ein zweiter, der
    // dieselben erreicht, bekäme 12 ÷ 2 = 6
    startGame(makeDesc());
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(4, 4));
    for(unsigned i = 0; i < 12; ++i)
        world.AddFigure(pt, std::make_unique<noAnimal>(Species::Deer, pt));
    startAI();
    const MapPoint place = world.MakeMapPoint(hqPos + Position(-4, 2));
    BOOST_TEST(planner()->GetAnimalsForHunter(place) == 12.);
    const MapPoint hunter = world.MakeMapPoint(hqPos + Position(4, -2));
    BuildingFactory::CreateBuilding(world, BuildingType::Hunter, hunter, curPlayer, Nation::Romans);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(hunter));
    BOOST_TEST(planner()->GetAnimalsForHunter(place) == 6.);
    BOOST_TEST(planner()->GetAnimalsForHunter(place) < civai::EconomyPlanner::ANIMALS_PER_HUNTER);
}

BOOST_FIXTURE_TEST_CASE(ToolGainOfTheBronzeAxe, PlannerFixture)
{
    // Rechnung des Nutzers (Konzept 7.2): Tempo und Ausbeute multiplizieren sich. Bronzeaxt: Tempo +25 %, Ausbeute
    // +0,25. In einer Werkstatt 1,25 × 1,25 = 1,5625, also 56 % mehr. Der Holzfäller geht zu seinem Baum, der Weg wird
    // nicht kürzer: Das Tempo zählt halb, 1,125 × 1,25 = 1,406, also 41 % mehr
    WorldDescription desc = makeDesc();
    ToolMaterialDesc bronze;
    bronze.name = "Bronze";
    bronze.title = "Bronze";
    desc.toolMaterials = {bronze};
    ToolDesc axe;
    axe.ware = "Axe";
    axe.material = "Bronze";
    axe.durability = 150;
    axe.speed = 25;
    axe.outputRatio = 25;
    desc.tools = {axe};
    BuildingToolsDesc tools;
    tools.baseSpeed = 100;
    tools.tools = {{"Axe"}};
    desc.buildingTools = {{"Woodcutter", tools}, {"Sawmill", tools}};
    startGame(desc);
    startAI();
    const auto gainOf = [&](const BuildingType bld) {
        for(const civai::Recipe& recipe : world.GetDistributionData().graph.GetRecipes())
        {
            if(recipe.building == bld)
                return planner()->GetToolGain(recipe, GoodType::Axe);
        }
        return 0.;
    };
    BOOST_TEST(gainOf(BuildingType::Sawmill) == 0.5625, boost::test_tools::tolerance(1e-9));
    BOOST_TEST(gainOf(BuildingType::Woodcutter) == 1.125 * 1.25 - 1., boost::test_tools::tolerance(1e-9));
}

BOOST_FIXTURE_TEST_CASE(ConsumerWaitsForItsInput, PlannerFixture)
{
    // Der einzige Lehm liegt zwischen Steinen: Die Grube bekommt keinen Bauplatz. Der Brennofen wird nicht gebaut,
    // solange kein Lehm im Lager ist, keiner hergestellt wird und keine Grube im Bau ist (Zielplanung, 2026-12-16)
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    const Position center(4, 4);
    placeObject(center, [](MapPoint pt) { return new noDeposit(pt, 0, 1); });
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        const MapPoint pt = world.GetNeighbour(world.MakeMapPoint(hqPos + center), dir);
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noGranite(GraniteType::One, 5));
        world.RecalcBQAroundPointBig(pt);
    }
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    for(unsigned i = 0; i < 3; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!findSite(PIT).isValid());
    BOOST_TEST(!findSite(KILN).isValid());
}

BOOST_FIXTURE_TEST_CASE(NoBuildingWithoutAPossibleSupplier, PlannerFixture)
{
    // F-256, Regel 2 (Nutzer 2026-12-29): Nirgends gibt es Lehm, der Brennofen bekäme also keinen. Früher kostete er
    // dann 100 000 Minuten und wurde trotzdem gebaut, wenn es nichts anderes gab. Er ist nur möglich, solange das Lager
    // für 10 Minuten reicht
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    hq().AddToInventory(GoodCounts::make(LOAM, 1), true);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!planLine(KILN));
    hq().AddToInventory(GoodCounts::make(LOAM, 60), true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planLine(KILN));
}

BOOST_FIXTURE_TEST_CASE(OnlyAQuickSupplierCountsWhileItIsBuilt, PlannerFixture)
{
    // F-256, Regel 1 und 3 (Nutzer 2026-12-29). Bast bringt der Holzfäller nur von Birken, Rüben wachsen auf einem Feld
    WorldDescription desc = makeDesc();
    desc.wares.push_back(makeWare("Bast"));
    desc.wares.push_back(makeWare("Turnip"));
    const GoodType bast = getCustomGood(2), turnip = getCustomGood(3);
    BuiltinBuildingDesc woodcutter;
    woodcutter.name = "Woodcutter";
    woodcutter.fields = {"recipes"};
    RecipeDesc felling;
    felling.outputs = {civTest::makeOutput({"Wood"}), civTest::makeOutput({"Bast"})};
    felling.outputs[1].trees = {"Birch"};
    woodcutter.recipes = std::vector<RecipeDesc>{felling};
    desc.builtinBuildings.push_back(woodcutter);
    MapObjectDesc field = desc.mapObjects.front();
    field.name = field.title = "TurnipField";
    field.growTime = 100;
    desc.mapObjects.push_back(field);
    WorkshopDesc farm = makeWorkshop("Farm2");
    farm.plantObject = "TurnipField";
    farm.plantRadius = 2;
    farm.outputs = {{"Turnip"}};
    desc.workshops.push_back(farm);
    startGame(desc);
    const MapPoint woodcutterPos = placeSite(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(woodcutterPos.isValid());
    BOOST_TEST_REQUIRE(placeSite(PIT).isValid());
    BOOST_TEST_REQUIRE(placeSite(KILN).isValid());
    BOOST_TEST_REQUIRE(placeSite(getCustomBuilding(2)).isValid());
    // Kiefern: Holz kommt, Bast nie
    BOOST_TEST_REQUIRE(placeTreesAround(woodcutterPos, 5, 10) == 10u);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(planner()->WillBeMadeSoon(GoodType::Wood));
    BOOST_TEST(!planner()->WillBeMadeSoon(bast));
    // Die Grube liefert sofort. Der Brennofen im Bau liefert nichts, denn sein Lehm ist noch nicht da
    BOOST_TEST(planner()->WillBeMadeSoon(LOAM));
    BOOST_TEST(!planner()->WillBeMadeSoon(CLAY));
    // Die Rüben müssen erst wachsen
    BOOST_TEST(!planner()->WillBeMadeSoon(turnip));
    // 5 Birken reichen nicht, 6 schon
    const std::optional<unsigned> birch = civ::getActiveContent().FindTreeSpecies("Birch");
    BOOST_TEST_REQUIRE(birch.has_value());
    unsigned numBirches = 0;
    for(const MapPoint pt : world.GetPointsInRadius(woodcutterPos, 5))
    {
        if(numBirches == 6u || !world.GetSpecObj<noTree>(pt))
            continue;
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noTree(pt, *birch, 3));
        ++numBirches;
        BOOST_TEST(planner()->WillBeMadeSoon(bast) == (numBirches >= 6u));
    }
    BOOST_TEST(numBirches == 6u);
}

BOOST_FIXTURE_TEST_CASE(StarvedWorkshopIsTornDown, PlannerFixture)
{
    // F-256, Regel 5 (Nutzer 2026-12-29): Der Brennofen bekommt 20 Minuten lang keinen Lehm, und niemand wird welchen
    // herstellen. Die KI reißt ihn ab, Arbeiter und Bauplatz sind frei
    startGame(makeDesc());
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
    BuildingFactory::CreateBuilding(world, KILN, pos, curPlayer, Nation::Romans);
    this->BuildRoadForBlds(pos, hqPos);
    startAI();
    const unsigned minute = EconomyStatistics::GetGFsPerMinute();
    for(unsigned i = 0; i < 19; ++i)
    {
        RTTR_SKIP_GFS(minute);
        step();
    }
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
    for(unsigned i = 0; i < 6; ++i)
    {
        RTTR_SKIP_GFS(minute);
        step();
    }
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!world.GetSpecObj<nobUsual>(pos));
}

BOOST_FIXTURE_TEST_CASE(NobodyBuildsAConsumerThatWouldGetNothing, PlannerFixture)
{
    // F-256, Regel 4 (Nutzer 2026-12-29): Lehm ist knapp, und der Töpfer macht daraus Krüge, die dringend gebraucht
    // werden. Ton braucht niemand: Die Inputverteilung gäbe einem Brennofen nichts
    WorldDescription desc = makeDesc({{{"Jug"}, 60}});
    desc.wares.push_back(makeWare("Jug"));
    WorkshopDesc potter = makeWorkshop("Potter");
    potter.inputs = {InputDesc{{"Loam"}}};
    potter.outputs = {{"Jug"}};
    desc.workshops.push_back(potter);
    const BuildingType potterType = getCustomBuilding(2);
    startGame(desc);
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
    BuildingFactory::CreateBuilding(world, potterType, pos, curPlayer, Nation::Romans);
    this->BuildRoadForBlds(pos, hqPos);
    hq().AddToInventory(GoodCounts::make(LOAM, 5), true);
    hq().AddToInventory(GoodCounts::make(CLAY, 200), true);
    world.GetPlayer(curPlayer).GetResearch().SetCurrent(0);
    RTTR_SKIP_GFS(200);
    startAI();
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, curPlayer, true);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::EconomyGraph graph(world);
    const auto getRecipe = [&](const BuildingType bld) { return graph.GetRecipes()[graph.GetRecipesOf(bld)[0]]; };
    BOOST_TEST_REQUIRE(world.GetPlayer(curPlayer).GetWareDistribution().GetInputs().GetCost(LOAM).value_or(0) > 0);
    BOOST_TEST(planner()->IsOutbid(getRecipe(KILN)));
    BOOST_TEST(!planner()->IsOutbid(getRecipe(potterType)));
}

BOOST_FIXTURE_TEST_CASE(SurplusIsComposted, PlannerFixture)
{
    // Ziel „Überschuss verwerten“: Ein Gebäude mit einem Eingang „nur Überschuss“ (surplusOnly) kommt, wenn sich davon
    // mindestens DISPOSAL_MIN_EXCESS über der Schwelle eines Überschusses staut. 60 Lehm im Lager, vom Spieler in der
    // Gesamtverteilung angehalten (nicht gewollt): der Komposter (Werkstatt 2) in der Zielwirtschaft
    WorldDescription desc = makeDesc();
    WorkshopDesc composter = makeWorkshop("Composter");
    InputDesc input{{"Loam"}};
    input.surplusOnly = true;
    composter.inputs = {input};
    composter.outputs = {{"Clay"}};
    desc.workshops.push_back(composter);
    const BuildingType composterType = getCustomBuilding(2);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 60), true);
    startAI();
    pauseInDistribution(LOAM);
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const civai::PlanLine* line = planLine(composterType);
    BOOST_TEST_REQUIRE(line);
    BOOST_TEST((line->goal == civai::PlanGoal::Disposal));
    BOOST_TEST(line->target >= 1u);
    // Der Lehm ist kein Eingang des Komposters: Er erzeugt keinen Bedarf (kein Brennofen, keine Grube dafür)
    BOOST_TEST(findOrder(PIT) == -1);
}

BOOST_FIXTURE_TEST_CASE(SiteWithoutRoadBlocksItsSurroundings, PlannerFixture)
{
    // Eine Baustelle des Planers findet keinen Anschluss an das Straßennetz (Jobs.cpp reißt sie ab): Plätze im Umkreis
    // NO_ROAD_RADIUS sind für NO_ROAD_GFS gesperrt, weiter entfernte nicht. Danach ist die Sperre aufgehoben
    startGame(makeDesc());
    startAI();
    const MapPoint center = world.MakeMapPoint(hq().GetPos() + Position(4, 4));
    planner()->OnSiteNotConnected(BuildingType::Woodcutter, center);
    BOOST_TEST(planner()->IsNoRoadPlace(center));
    unsigned blocked = 0, free = 0;
    for(const MapPoint pt : world.GetPointsInRadius(center, civai::EconomyPlanner::NO_ROAD_RADIUS + 1))
    {
        if(world.CalcDistance(pt, center) <= civai::EconomyPlanner::NO_ROAD_RADIUS)
        {
            BOOST_TEST(planner()->IsNoRoadPlace(pt));
            ++blocked;
        } else
        {
            BOOST_TEST(!planner()->IsNoRoadPlace(pt));
            ++free;
        }
    }
    BOOST_TEST(blocked > 0u);
    BOOST_TEST(free > 0u);
    for(unsigned gf = 0; gf < civai::EconomyPlanner::NO_ROAD_GFS; ++gf)
        em.ExecuteNextGF();
    BOOST_TEST(!planner()->IsNoRoadPlace(center));
}

BOOST_FIXTURE_TEST_CASE(NoSiteWhereNoPorterComes, PlannerFixture)
{
    // Testpartie 2026-12-30: Alle 14 Baustellen lagen 41 bis 55 Knoten vom einzigen Lager entfernt, ein Lagerträger
    // ging höchstens 40. Sie bekamen nie Material, und die KI blieb stehen. Hier geht er höchstens 5 Knoten
    WorldDescription desc = makeDesc();
    desc.transport.maxDistance = desc.transport.porterDistance = 5;
    startGame(desc);
    startAI();
    step();
    BOOST_TEST(!planner()->IsTooFarForPorters(world.MakeMapPoint(hqPos + Position(3, 0)), KILN));
    const MapPoint far = world.MakeMapPoint(hqPos + Position(7, 0));
    BOOST_TEST(planner()->IsTooFarForPorters(far, KILN));
    BOOST_TEST(!planner()->HasFarPlace());
    // Eine Straße dorthin ändert nichts: Der Weg bleibt zu weit. Nach 3 Minuten reißt die KI die Baustelle ab und will
    // ein Lager in dieser Richtung
    world.SetBuildingSite(KILN, far, curPlayer);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(far));
    this->BuildRoadForBlds(far, hqPos);
    const unsigned minute = EconomyStatistics::GetGFsPerMinute();
    step();
    RTTR_SKIP_GFS(2 * minute);
    step();
    BOOST_TEST(world.GetSpecObj<noBuildingSite>(far));
    RTTR_SKIP_GFS(2 * minute);
    step();
    BOOST_TEST(!world.GetSpecObj<noBuildingSite>(far));
    BOOST_TEST(planner()->HasFarPlace());
    BOOST_TEST(planner()->IsNoRoadPlace(far));
}

BOOST_FIXTURE_TEST_CASE(FullStorageOrdersAWarehouse, PlannerFixture)
{
    // The HQ holds 85 wares and has 80 (40 boards, 40 stones): more than 90 %. A storehouse is ordered (its place is
    // searched by the rules of the old AI: no other warehouse within 15 of the center, none in this small world)
    WorldDescription desc = makeDesc();
    desc.warehouseCapacity = {{"Headquarters", 85}};
    startGame(desc);
    placeDeposits();
    startAI();
    step();
    BOOST_TEST(planner()->IsStorageFull());
    const civai::Order& storehouse = getOrder(BuildingType::Storehouse);
    BOOST_TEST((storehouse.cause == civai::OrderCause::Storage));
}

BOOST_FIXTURE_TEST_CASE(NoPlaceOrdersAMilitaryBuilding, PlannerFixture)
{
    // The storage is full, the storehouse finds no place (15 away from the HQ is outside the territory): a military
    // building is ordered for it. It is placed at the border once a soldier is free. The expansion has its own
    // military order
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
    const std::vector<const civai::Order*> orders = list();
    const auto military = std::find_if(orders.begin(), orders.end(), [&](const civai::Order* order) {
        return order->cause == civai::OrderCause::Territory && order->parent == storehouseId;
    });
    BOOST_TEST_REQUIRE((military != orders.end()));
    BOOST_TEST(((*military)->territory == civai::TerritoryNeed::Place));
    BOOST_TEST(BuildingProperties::IsMilitary((*military)->building));
    step();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    bool placed = false;
    for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        placed |= BuildingProperties::IsMilitary(site->GetBuildingType());
    BOOST_TEST(placed);
}

BOOST_FIXTURE_TEST_CASE(HarvestersShareTheUnitsOfTheirSource, PlannerFixture)
{
    // Viel Ton für die Hütte: Die Zielwirtschaft will mehrere Gruben. 3 Vorkommen mit je 2 Waren: 6 Einheiten. Die
    // erste Grube darf kommen (kein anderer Sammler erreicht sie: 1 Einheit reicht). Eine zweite teilte sie: 3
    // Einheiten je Grube, weniger als UNITS_PER_HARVESTER (Nutzer, 2026-11-18). Sie bekommt keinen Platz und keinen
    // Auftrag
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc, 60);
    startGame(desc);
    placeDeposits();
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_REQUIRE(findSite(PIT).isValid());
    for(unsigned i = 0; i < 4; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(PIT) == 1u);
    for(const civai::Order* order : list())
    {
        if(order->building == PIT)
            BOOST_TEST((order->state == civai::OrderState::Placed));
    }
}

BOOST_FIXTURE_TEST_CASE(HarvesterOnlyWhereItPaysOff, PlannerFixture)
{
    // F-122 (Nutzer, 2026-12-22): Eine Grube ist schon im Bau, Lehm wird also hergestellt. Eine zweite kommt nur an ein
    // Vorkommen, dessen Lehm so viel wert ist wie ihr Baumaterial. 1 Einheit abseits der ersten reicht dafür nicht
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc, 60);
    startGame(desc);
    placeDeposits(Position(6, 1));
    const Position small(-6, 0);
    placeObject(small, [](MapPoint pt) { return new noDeposit(pt, 0, 0); });
    MapPoint firstPit = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadius(world.MakeMapPoint(hqPos + Position(6, 1)), 3))
    {
        if(world.GetBQ(pt, curPlayer) >= BuildingQuality::Hut && !world.GetNode(pt).obj
           && world.CalcDistance(pt, world.MakeMapPoint(hqPos + small)) > 6u)
        {
            firstPit = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(firstPit.isValid());
    world.SetBuildingSite(PIT, firstPit, curPlayer);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    // Freie Bauplätze zählen (sonst gelten Bauplätze als höchst knapp, und kein Vorkommen brächte sie ein)
    civ::updateDistribution(world, curPlayer);
    startAI();
    for(unsigned i = 0; i < 4; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    const double needed = planner()->GetUnitsToPayOff(PIT);
    BOOST_TEST_REQUIRE(needed > 1.);
    BOOST_TEST(countSites(PIT) == 1u);
    // Genug Lehm an derselben Stelle: Die zweite Grube kommt
    unsigned units = 0;
    for(const MapPoint pt : world.GetPointsInRadius(world.MakeMapPoint(hqPos + small), 3))
    {
        if(units >= 2 * needed)
            break;
        if(world.GetNode(pt).owner != curPlayer + 1u || world.GetNO(pt)->GetType() != NodalObjectType::Nothing
           || world.CalcDistance(pt, firstPit) <= 6u)
            continue;
        world.SetNO(pt, new noDeposit(pt, 0, 1));
        world.RecalcBQAroundPointBig(pt);
        units += 2;
    }
    BOOST_TEST_REQUIRE(units >= needed);
    startAI();
    for(unsigned i = 0; i < 4; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(countSites(PIT) == 2u);
}

BOOST_FIXTURE_TEST_CASE(NoHarvesterWhereItsWorkerCannotWalk, PlannerFixture)
{
    // One deposit, surrounded by stone piles: in reach, but its worker cannot walk to it (like nofFarmhand: a path of
    // at most 20). No pit is placed for it
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    const Position center(4, 4);
    placeObject(center, [](MapPoint pt) { return new noDeposit(pt, 0, 1); });
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        const MapPoint pt = world.GetNeighbour(world.MakeMapPoint(hqPos + center), dir);
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noGranite(GraniteType::One, 5));
        world.RecalcBQAroundPointBig(pt);
    }
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    for(unsigned i = 0; i < 3; i++)
        step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST(!findSite(PIT).isValid());
}

BOOST_FIXTURE_TEST_CASE(PlannedDemandGoesToTheGame, PlannerFixture)
{
    // The pit waits for its boards (5 needed, 3 there, the woodcutter and the sawmill will make more): its
    // construction costs are planned. The AI sends them to the game, the distribution of all wares counts them fully:
    // its forecast is the one of the planner (Nutzer, 2026-11-21)
    WorldDescription desc = makeDesc();
    desc.workshops[0].cost = {{{"Boards"}, 5}};
    const BuildingType hut = addHut(desc);
    startGame(desc, 3);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 2), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Saw, 2), true);
    placeDeposits();
    placeTrees(Position(-5, 3), FOREST);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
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
    const GamePlayer& owner = world.GetPlayer(curPlayer);
    civ::EconomyForecast::Extra extra;
    for(const civ::PlannedDemand& demand : distribution.GetPlanned())
        extra.planned.push_back({demand.wares, static_cast<civ::Amount>(demand.amount) * civ::AMOUNT_UNIT, true});
    civ::EconomyForecast forecast(world.GetDistributionData().graph);
    forecast.Compute(owner, em.GetCurrentGF(), takeEconomySnapshot(owner), extra);
    BOOST_TEST(forecast.GetWare(GoodType::Boards).forecast == std::llround(ware(GoodType::Boards).forecast * 100));
}

BOOST_FIXTURE_TEST_CASE(SitesPlanNoInputSpaces, PlannerFixture)
{
    // Ton für die Hütte, 20 Lehm im Lager: Der Brennofen bekommt seinen Lehm aus dem Lager
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc);
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(LOAM, 20), true);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findSite(KILN).isValid());
    step();
    // The input spaces of the kiln sites are not planned (Nutzer, 2026-11-17): what the kilns will use counts as the
    // consumption of coming buildings (no kiln worked yet: by the work time)
    BOOST_TEST(countSites(KILN) == 1u);
    BOOST_TEST(ware(LOAM).planned == 0.);
    BOOST_TEST(ware(LOAM).free == 20.);
    BOOST_TEST(ware(LOAM).forecastConsumption > 0.);
    BOOST_TEST(ware(LOAM).inTransit == 0u);
}

BOOST_FIXTURE_TEST_CASE(QuarryForStones, PlannerFixture)
{
    // Die Baustelle der Hütte braucht 50 Steine, 40 sind im Lager: (50 − 40) ÷ 10 = 1 Stein je Minute (Ziel
    // Baumaterial). MIN_DEPOSITS_IN_REACH stone piles are enough for a quarry
    WorldDescription desc = makeDesc();
    const BuildingType hut = addHut(desc, 50, "Stones");
    startGame(desc);
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 2), true);
    for(unsigned i = 0; i < civai::EconomyPlanner::MIN_DEPOSITS_IN_REACH; ++i)
        placeObject(Position(-4, 4 + 2 * static_cast<int>(i)),
                    [](MapPoint) { return new noGranite(GraniteType::One, 5); });
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    const MapPoint pos = findSite(BuildingType::Quarry);
    BOOST_TEST_REQUIRE(pos.isValid());
    BOOST_TEST(civai::EconomyPlanner::CountStonePiles(world.GetPlayer(curPlayer), pos, 8)
               >= civai::EconomyPlanner::MIN_DEPOSITS_IN_REACH);
}

BOOST_FIXTURE_TEST_CASE(ToolsOfComingBuildingsAreAskedFor, PlannerFixture)
{
    // Holz für Bretter (Ausdehnung): Ein Holzfäller kommt. Eine Axt ist da: Er wird platziert. Sein Arbeiter wird mit
    // einer Axt rekrutiert: Die Baustelle fragt sie an (verplant), bevor das Gebäude fertig ist, dazu die Werkzeuge,
    // die der Spieler im Lager hält
    ggs.setSelection(AddonId::TOOL_ORDERING, 1);
    startGame(makeDesc());
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    placeTrees(Position(-5, 3), FOREST);
    startAI();
    step();
    BOOST_TEST_INFO(planner()->GetReport());
    BOOST_TEST_REQUIRE(findSite(BuildingType::Woodcutter).isValid());
    step();
    const civai::WareGroup* axes = planner()->FindGroup({GoodType::Axe});
    BOOST_TEST_REQUIRE(axes);
    BOOST_TEST(axes->status.planned >= 1u + civai::EconomyPlanner::TOOLS_IN_STOCK);
    BOOST_TEST((axes->status.state == civai::SupplyState::Shortage));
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
    const BuildingType hut = addHut(desc);
    startGame(desc);
    placeDeposits();
    BuildingFactory::CreateBuilding(world, getCustomBuilding(2), world.MakeMapPoint(hqPos + Position(-4, 2)), curPlayer,
                                    Nation::Romans);
    BOOST_TEST_REQUIRE(placeSite(hut).isValid());
    startAI();
    BOOST_TEST(!planner()->IsManaged(getCustomBuilding(2)));
    for(unsigned i = 0; i < 5; i++)
        step();
    runAI(600);
    const bool pitThere =
      findSite(PIT).isValid() || world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildings(PIT).size() == 1u;
    BOOST_TEST(pitThere);
    BOOST_TEST(findOrder(getCustomBuilding(2)) == -1);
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

BOOST_FIXTURE_TEST_CASE(CountsTrees, PlannerFixture)
{
    startGame(makeDesc());
    const MapPoint center = world.MakeMapPoint(hqPos + Position(-5, 3));
    const unsigned before = civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), center, 2);
    placeTrees(Position(-5, 3), 4);
    BOOST_TEST(civai::EconomyPlanner::CountTrees(world.GetPlayer(curPlayer), center, 2) == before + 4u);
}

BOOST_AUTO_TEST_SUITE_END()

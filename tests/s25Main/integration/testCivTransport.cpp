// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RoadSegment.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobStorehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civRecipeHelpers.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPorter.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/SeaWorldWithGCExecution.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noShip.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Zivilisationsmodus, T84 „Transport und Träger“: Träger und Facharbeiter aus Gebäuden tragen die Waren, auf den
// Straßen steht niemand
BOOST_AUTO_TEST_SUITE(CivTransportSuite)

namespace {
bool loadLua(const std::string& content, WorldDescription& desc)
{
    rttr::test::TmpFolder tmp;
    {
        boost::nowide::ofstream file(tmp / "default.lua");
        file << content;
    }
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    return loader.Load();
}

WareDesc makeWare(const std::string& name)
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.look = "Boards";
    desc.transport = "Boards";
    return desc;
}

constexpr GoodType RAW = GoodType::Custom0;
const GoodType PRODUCT = getCustomGood(1);
const GoodType OTHER = getCustomGood(2);
constexpr BuildingType SHOP = BuildingType::Custom0;
const BuildingType MAKER = getCustomBuilding(1);
/// Arbeitszeit der Werkstatt: Warten, Arbeiten, Warten danach
constexpr unsigned WAIT_GFS = 100, WORK_GFS = 200, WAIT_AFTER_GFS = 60;
constexpr unsigned STEP_GFS = WAIT_GFS + WORK_GFS + WAIT_AFTER_GFS;

/// Waren Raw, Product und Other. Die Werkstatt "Shop" macht aus 1 Raw 1 Product, "Maker" macht Raw aus nichts.
/// `porters`: Stellen für Träger in der Werkstatt
WorldDescription makeDesc(const unsigned porters)
{
    WorldDescription desc;
    for(const char* name : {"Raw", "Product", "Other"})
        desc.wares.push_back(makeWare(name));
    WorkshopDesc shop;
    shop.name = "Shop";
    shop.title = "ShopTitle";
    shop.size = "small";
    shop.cost = {{{"Boards"}, 2}};
    shop.look = "Sawmill";
    shop.worker.title = "ShopWorker";
    shop.worker.look = "Carpenter";
    shop.inputs = {InputDesc{{"Raw"}}};
    shop.storage = 6;
    shop.outputs = {{"Product"}};
    shop.waitTime = WAIT_GFS;
    shop.workTime = WORK_GFS;
    shop.waitAfterTime = WAIT_AFTER_GFS;
    shop.porters = porters;
    desc.workshops.push_back(shop);
    WorkshopDesc maker = shop;
    maker.name = "Maker";
    maker.title = "MakerTitle";
    maker.inputs.clear();
    maker.outputs = {{"Raw"}};
    maker.porters = 0;
    desc.workshops.push_back(maker);
    TechnologyDesc frames;
    frames.name = "frames";
    frames.title = "Frames";
    frames.transportCapacity = 2;
    desc.technologies.add(frames);
    return desc;
}

template<unsigned T_width, unsigned T_height>
struct TransportFixtureBase : public WorldWithGCExecution<1, T_width, T_height>
{
    using Parent = WorldWithGCExecution<1, T_width, T_height>;
    using Parent::hqPos;
    using Parent::world;

    void init(const WorldDescription& desc)
    {
        this->ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        // Die ganze Karte gehört dem Spieler
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
            {
                world.SetOwner(pt, 1);
                player().ChangeStatisticValue(StatisticType::Country, 1);
            }
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 60), true);
    }
    GamePlayer& player() { return world.GetPlayer(0); }
    nobBaseWarehouse& hq() { return *player().GetHQ(); }
    const auto& people() { return player().GetInventory().people; }
    unsigned inInventory(const GoodType good) { return player().GetInventory()[good]; }
    template<class T = nobUsual>
    T& get(const MapPoint pos)
    {
        T* bld = world.template GetSpecObj<T>(pos);
        BOOST_TEST_REQUIRE(bld);
        return *bld;
    }

    /// Ein fertiges Gebäude, dessen Straße an der Fahne von `connectTo` beginnt
    MapPoint place(const BuildingType bld, const Position offset, const MapPoint connectTo)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.template GetSpecObj<noBaseBuilding>(pos));
        this->BuildRoadForBlds(pos, connectTo);
        return pos;
    }
    MapPoint place(const BuildingType bld, const Position offset) { return place(bld, offset, hqPos); }
    noFlag& flagOf(const MapPoint bldPos)
    {
        return *world.template GetSpecObj<noFlag>(world.GetNeighbour(bldPos, Direction::SouthEast));
    }
    /// Eine Ware ohne Ziel an einer Fahne, wie ein Arbeiter sie ablegt
    Ware& layDown(const GoodType good, noFlag& flag)
    {
        auto ware = std::make_unique<Ware>(good, nullptr, &flag);
        Ware& result = *ware;
        ware->WaitAtFlag(&flag);
        player().IncreaseInventoryWare(good, 1, WareSource::Production);
        flag.AddWare(std::move(ware));
        return result;
    }
    void stock(const GoodType good, const unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }

    /// Jeder Träger des Spielers auf der Karte
    std::vector<const nofPorter*> findPorters()
    {
        std::vector<const nofPorter*> result;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            for(const noBase& figure : world.GetFigures(pt))
            {
                if(const auto* porter = dynamic_cast<const nofPorter*>(&figure))
                    result.push_back(porter);
            }
        }
        return result;
    }
    /// Jemand trägt gerade eine Ware
    const nofPorter* findLoadedPorter()
    {
        for(const nofPorter* porter : findPorters())
        {
            if(!porter->GetCargo().empty())
                return porter;
        }
        return nullptr;
    }
    /// Die Inventur zählt jede Ware genau einmal: in den Lagern, in den Eingängen der Gebäude, auf Baustellen und
    /// unterwegs
    void checkInventory(const GoodType good)
    {
        unsigned num = 0;
        for(const nobBaseWarehouse* wh : player().GetBuildingRegister().GetStorehouses())
            num += wh->GetNumRealWares(good);
        for(const BuildingType type : {SHOP, MAKER})
        {
            for(const nobUsual* bld : player().GetBuildingRegister().GetBuildings(type))
                num += good == RAW && type == SHOP ? bld->GetNumWares(0) : 0u;
        }
        for(const noBuildingSite* site : player().GetBuildingRegister().GetBuildingSites())
        {
            for(const auto& material : site->GetMaterials())
                num += static_cast<unsigned>(std::count(material.delivered.begin(), material.delivered.end(), good));
        }
        for(const Ware* ware : player().GetWares())
            num += ware->type == good ? 1u : 0u;
        BOOST_TEST(inInventory(good) == num);
    }
    void saveAndLoad()
    {
        SerializedGameData sgd;
        sgd.MakeSnapshot(*this->game);
        MockLocalGameState lgs;
        this->em.Clear();
        world.Unload();
        sgd.ReadSnapshot(*this->game, lgs);
        civ::startGame(world);
        SerializedGameData sgd2;
        sgd2.MakeSnapshot(*this->game);
        BOOST_TEST(sgd.GetLength() == sgd2.GetLength());
    }
};
struct TransportFixture : public TransportFixtureBase<48, 32>
{};
/// So viele Knoten liegen zwischen dem Hauptquartier und einem Gebäude 16 Knoten östlich: 16 von Fahne zu Fahne und je
/// einer in die Gebäude
constexpr unsigned NODES = 18;
const Position FAR(16, 0);
constexpr unsigned TRIP_GFS = 2 * NODES * 20;
} // namespace

BOOST_AUTO_TEST_CASE(TransportFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:SetTransport{ capacity = 2, maxDistance = 50, collectDelay = 10, fullFlag = 5, hireDelay = 20, lossLimit = 40,
    assistDelay = 90, detour = 6, helpSpeed = 10 }
rttr:SetBuilding{ name = "Headquarters", porters = 20 }
rttr:SetBuilding{ name = "Sawmill", porters = 0 }
rttr:AddTechnology{ name = "carts", title = "Carts", unlocks = { transport = { capacity = 4 } } })",
                               desc));
    const civ::TechTree tree(desc);
    const civ::TransportRules& rules = tree.GetContent().GetTransport();
    BOOST_TEST(rules.capacity == 2u);
    BOOST_TEST(rules.maxDistance == 50u);
    // Zeiten in Lua in Sekunden, im Spiel in GFs
    BOOST_TEST(rules.collectDelay == 200u);
    BOOST_TEST(rules.fullFlag == 5u);
    BOOST_TEST(rules.hireDelay == 400u);
    BOOST_TEST(rules.lossLimit == 800u);
    BOOST_TEST(rules.assistDelay == 1800u);
    BOOST_TEST(rules.detour == 6u);
    BOOST_TEST(rules.helpSpeed == 10u);
    BOOST_TEST(tree.GetContent().GetNumPorters(BuildingType::Headquarters).value() == 20u);
    BOOST_TEST(tree.GetContent().GetNumPorters(BuildingType::Sawmill).value() == 0u);
    BOOST_TEST(!tree.GetContent().GetNumPorters(BuildingType::Mill));
    BOOST_TEST_REQUIRE(tree.GetTransportTechs().size() == 1u);
    BOOST_TEST(tree.GetTransportTechs().front().second == 4u);

    for(const std::string& invalid : {
          std::string("rttr:SetTransport{ capacity = 0 }"),
          std::string("rttr:SetTransport{ capacity = 1.5 }"),
          std::string("rttr:SetTransport{ maxDistance = 5 }"),
          std::string("rttr:SetTransport{ fullFlag = 9 }"),
          std::string("rttr:SetTransport{ typo = 1 }"),
          std::string("rttr:SetTransport{ }\nrttr:SetTransport{ }"),
          std::string(R"(rttr:SetBuilding{ name = "Sawmill", porters = -1 })"),
          std::string(R"(rttr:SetBuilding{ name = "Sawmill", porters = 0.5 })"),
          std::string(R"(rttr:AddTechnology{ name = "carts", title = "Carts", unlocks = { transport = { } } })"),
        })
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
}

BOOST_AUTO_TEST_CASE(ShippedTransport)
{
    const civ::TechTree tree = civ::loadDefaultTechTree();
    const civ::TransportRules& rules = tree.GetContent().GetTransport();
    BOOST_TEST(rules.capacity == 1u);
    // Obergrenze der Entfernung (Nutzer, 2026-12-25)
    BOOST_TEST(rules.maxDistance == 100u);
    // Das Tragegestell: 2 Waren je Gang
    const auto frames = tree.find("carrying_frames");
    BOOST_TEST_REQUIRE(frames.has_value());
    BOOST_TEST_REQUIRE(tree.GetTransportTechs().size() == 1u);
    BOOST_TEST(tree.GetTransportTechs().front().first == *frames);
    BOOST_TEST(tree.GetTransportTechs().front().second == 2u);
}

BOOST_FIXTURE_TEST_CASE(CraftsmanFetchesAfterTheWholeWorkStep, TransportFixture)
{
    // Ohne Träger holt der Arbeiter selbst. waitTime, workTime und waitAfterTime zählen voll, der Weg kommt dazu
    // (Nutzer, 2026-12-25): Ein Umlauf dauert STEP_GFS + TRIP_GFS
    init(makeDesc(0));
    stock(RAW, 4);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(3000, shop.HasWorker() && shop.GetFetchingCraftsman());
    // Er ist auf dem Weg: Seine Figur im Gebäude wartet, eine zweite läuft
    BOOST_TEST((shop.GetWorker()->GetState() == nofBuildingWorker::State::Fetching));
    BOOST_TEST(shop.GetFetchingCraftsman()->IsCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetJobType() == shop.GetWorker()->GetJobType()));
    BOOST_TEST((shop.GetWorkMode() == WorkTimeMeasure::Mode::Fetching));
    // Er zählt nur einmal
    BOOST_TEST(people()[shop.GetWorker()->GetJobType()] == 1u);

    const auto beginsStep = [&]() { return shop.GetWorker()->GetState() == nofBuildingWorker::State::Waiting1; };
    RTTR_EXEC_TILL(3000, beginsStep());
    const unsigned firstStart = em.GetCurrentGF();
    BOOST_TEST(!shop.GetFetchingCraftsman());
    // Während des ganzen Arbeitsschritts geht er nicht, auch nicht, während er das Product an die Fahne bringt
    RTTR_EXEC_TILL(3000, shop.GetFetchingCraftsman());
    const unsigned leaves = em.GetCurrentGF();
    BOOST_TEST(leaves - firstStart >= STEP_GFS);
    BOOST_TEST(leaves - firstStart <= STEP_GFS + 120u);
    RTTR_EXEC_TILL(3000, beginsStep());
    const unsigned secondStart = em.GetCurrentGF();
    BOOST_TEST(secondStart - leaves >= TRIP_GFS);
    BOOST_TEST(secondStart - leaves <= TRIP_GFS + 20u);
    // Danach jeder Umlauf gleich lang
    RTTR_EXEC_TILL(8000, inInventory(RAW) == 0u);
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 0u);
    RTTR_EXEC_TILL(8000, hq().GetNumRealWares(PRODUCT) == 4u);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(CraftsmanTakesHisProductAlong, TransportFixture)
{
    // Holt er etwas aus einem Lager, nimmt er sein Product mit. Kein Lagerträger muss dafür gehen
    WorldDescription desc = makeDesc(0);
    BuiltinBuildingDesc headquarters;
    headquarters.name = "Headquarters";
    headquarters.porters = 0;
    desc.builtinBuildings.push_back(headquarters);
    init(desc);
    stock(RAW, 3);
    place(SHOP, FAR);
    RTTR_EXEC_TILL(10000, hq().GetNumRealWares(PRODUCT) == 2u);
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 0u);
    // Das letzte Product bleibt an der Fahne: Er muss nichts mehr holen
    RTTR_EXEC_TILL(3000, inInventory(PRODUCT) == 3u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(hq().GetNumRealWares(PRODUCT) == 2u);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(PorterIsHiredWhenFetchingCostsTime, TransportFixture)
{
    init(makeDesc(1));
    stock(RAW, 60);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(3000, shop.HasWorker());
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 0u);
    // Nach 30 s verlorener Arbeitszeit (lossLimit) stellt das Gebäude einen Träger ein
    RTTR_EXEC_TILL(3000, shop.GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(3000, shop.GetPorterCrew()->GetPorters().front()->GetState() != nofPorter::State::FigureWork);
    BOOST_TEST(people()[Job::Porter] >= 1u);
    // Er holt auf Vorrat, während der Arbeiter arbeitet. Je Gang eine Ware: Der Träger braucht für einen Gang 720 GF,
    // der Arbeitsschritt dauert 360 GF, der Arbeiter geht also weiterhin mit
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 1u);
    const unsigned before = inInventory(PRODUCT);
    RTTR_SKIP_GFS(12000);
    // Ohne Träger höchstens 12000 / (360 + 720) = 11
    BOOST_TEST(inInventory(PRODUCT) - before > 12u);
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 1u); // Nicht mehr als seine Stellen
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(PorterInTheHouseSpeedsUpTheWork, TransportFixture)
{
    // Ein Träger, der nichts zu holen hat, hilft: +25 % Tempo für den Arbeitsschritt
    init(makeDesc(1));
    stock(RAW, 12);
    const MapPoint pos = place(SHOP, Position(4, 2));
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(6000, shop.GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(shop.GetWorkSpeed() == 100u);
    // Die Straße ist kurz: Bald ist alles da, und er bleibt im Haus
    RTTR_EXEC_TILL(12000, hq().GetNumRealWares(RAW) == 0u && shop.GetPorterCrew()->GetNumFree() == 1u);
    RTTR_EXEC_TILL(1000, !shop.is_working);
    RTTR_EXEC_TILL(1000, shop.is_working && shop.GetPorterCrew()->GetNumFree() == 1u);
    BOOST_TEST(shop.ScaleWorkDuration(1000) == 800u);
    BOOST_TEST(shop.GetAverageHelpSpeed() > 0u);
}

BOOST_FIXTURE_TEST_CASE(NearestSourceAndOnlyOneBuyer, TransportFixture)
{
    // 2 Werkstätten brauchen Raw. 1 Stück liegt an einer Fahne neben ihnen, im Hauptquartier (18 Knoten) keins:
    // Genau eine bestellt es
    init(makeDesc(0));
    const MapPoint pos1 = place(SHOP, FAR);
    const MapPoint pos2 = place(SHOP, FAR + Position(0, 4), pos1);
    const nobUsual& shop1 = get(pos1);
    const nobUsual& shop2 = get(pos2);
    RTTR_EXEC_TILL(4000, shop1.HasWorker() && shop2.HasWorker());
    Ware& ware = layDown(RAW, flagOf(pos1));
    RTTR_EXEC_TILL(600, ware.GetHauler());
    BOOST_TEST(shop1.GetNumOrderedWares(0) + shop2.GetNumOrderedWares(0) == 1u);
    BOOST_TEST(ware.GetHauler()->IsCraftsman());
    RTTR_EXEC_TILL(4000, hq().GetNumRealWares(PRODUCT) == 1u);

    // Jetzt gibt es Raw im Hauptquartier und an der Fahne neben der Werkstatt: Sie holt das an der Fahne
    stock(RAW, 1);
    Ware& nearWare = layDown(RAW, flagOf(pos1));
    RTTR_EXEC_TILL(600, shop1.GetFetchingCraftsman() || shop2.GetFetchingCraftsman());
    BOOST_TEST(nearWare.GetHauler());
    BOOST_TEST(hq().GetNumRealWares(RAW) == 1u);
    RTTR_EXEC_TILL(8000, hq().GetNumRealWares(PRODUCT) == 3u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(WarehousePortersCollectAfterTheDelay, TransportFixture)
{
    init(makeDesc(0));
    const MapPoint pos = place(MAKER, FAR);
    Ware& ware = layDown(OTHER, flagOf(pos));
    const unsigned start = em.GetCurrentGF();
    // 30 s bleibt sie für Käufer liegen
    RTTR_SKIP_GFS(599);
    BOOST_TEST(!ware.GetHauler());
    BOOST_TEST(ware.IsLostWare());
    // Dann stellt das Lager seinen ersten Träger ein, und er holt sie: 18 Knoten hin und zurück
    RTTR_EXEC_TILL(200, ware.GetHauler());
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(2000, hq().GetNumRealWares(OTHER) == 1u);
    BOOST_TEST(em.GetCurrentGF() - start <= 600u + TRIP_GFS + 100u);
    checkInventory(OTHER);
    // Auf keiner Straße steht jemand
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        const RoadSegment* road = dir == Direction::NorthWest ? nullptr : flagOf(pos).GetRoute(dir);
        BOOST_TEST((!road || !road->hasCarrier(0)));
    }
}

BOOST_FIXTURE_TEST_CASE(BuildingSiteIsSupplied, TransportFixture)
{
    init(makeDesc(0));
    stock(GoodType::Boards, 10);
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 1), true);
    const MapPoint pos = world.MakeMapPoint(hqPos + FAR);
    world.SetBuildingSite(SHOP, pos, 0);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(pos));
    this->BuildRoadForBlds(pos, hqPos);
    RTTR_EXEC_TILL(300, player().GetWares().size() == 2u);
    for(const Ware* ware : player().GetWares())
        BOOST_TEST(ware->GetGoal() == world.GetSpecObj<noBuildingSite>(pos));
    RTTR_EXEC_TILL(10000, world.GetSpecObj<nobUsual>(pos));
    BOOST_TEST(inInventory(GoodType::Boards) == 8u);
    checkInventory(GoodType::Boards);
}

BOOST_FIXTURE_TEST_CASE(CoinsReachTheMilitaryBuilding, TransportFixture)
{
    // Eine Münze, die erst nach dem Einzug der Soldaten entsteht, kommt an: Das Gebäude fragt immer wieder nach
    init(makeDesc(0));
    hq().AddToInventory(PeopleCounts::make(Job::Private, 5), true);
    const MapPoint pos = place(BuildingType::Barracks, FAR);
    const auto& barracks = get<nobMilitary>(pos);
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    RTTR_SKIP_GFS(1000);
    layDown(GoodType::Coins, flagOf(pos));
    RTTR_EXEC_TILL(3000, barracks.GetNumCoins() == 1u || inInventory(GoodType::Coins) == 0u);
    stock(GoodType::Coins, 1);
    RTTR_EXEC_TILL(4000, hq().GetNumRealWares(GoodType::Coins) == 0u);
}

BOOST_FIXTURE_TEST_CASE(CarryingFramesDoubleTheLoad, TransportFixture)
{
    WorldDescription desc = makeDesc(1);
    init(desc);
    stock(RAW, 6);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    BOOST_TEST(player().GetHaulage().GetCapacity(player()) == 1u);
    civ::completeResearch(world, 0, *world.GetTechTree().find("frames"));
    BOOST_TEST(player().GetHaulage().GetCapacity(player()) == 2u);
    RTTR_EXEC_TILL(3000, shop.GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(6000, shop.GetPorterCrew()->GetPorters().front()->GetCargo().size() == 2u);
    RTTR_EXEC_TILL(20000, hq().GetNumRealWares(PRODUCT) == 6u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(SavedOnTheWay, TransportFixture)
{
    // Gespeichert, während ein Träger, der Arbeiter und ein Lagerträger unterwegs sind
    init(makeDesc(1));
    stock(RAW, 20);
    const MapPoint pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(6000, get(pos).GetFetchingCraftsman());
    saveAndLoad();
    BOOST_TEST(get(pos).GetFetchingCraftsman());
    RTTR_EXEC_TILL(6000, get(pos).GetFetchingCraftsman() && !get(pos).GetFetchingCraftsman()->GetCargo().empty());
    saveAndLoad();
    RTTR_EXEC_TILL(6000, get(pos).GetPorterCrew()->GetNumHired() == 1u);
    saveAndLoad();
    BOOST_TEST_REQUIRE(get(pos).GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(6000, !get(pos).GetPorterCrew()->GetPorters().front()->GetCargo().empty());
    saveAndLoad();
    RTTR_EXEC_TILL(6000, hq().GetPorterCrew()->GetNumHired() > 0u && findLoadedPorter());
    saveAndLoad();
    RTTR_EXEC_TILL(60000, hq().GetNumRealWares(PRODUCT) == 20u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
    // Einmal gezählt: die Träger im Haus und im Lager
    BOOST_TEST(people()[Job::Porter] == findPorters().size());
}

BOOST_FIXTURE_TEST_CASE(NothingIsLostTrackOf, TransportFixture)
{
    // Mitten im Gang verschwindet das eigene Gebäude, das Ziel, die Straße oder die Fahne. Danach stimmt die Inventur,
    // niemand hält eine Ware für einen Gang vorgemerkt, den es nicht mehr gibt
    const auto check = [&]() {
        RTTR_SKIP_GFS(6000);
        checkInventory(RAW);
        checkInventory(PRODUCT);
        checkInventory(GoodType::Boards);
        BOOST_TEST(people()[Job::Porter] == findPorters().size());
        for(const Ware* ware : player().GetWares())
        {
            if(ware->GetHauler())
                BOOST_TEST(helpers::contains(findPorters(), ware->GetHauler()));
        }
    };
    init(makeDesc(1));
    stock(RAW, 100);
    stock(GoodType::Boards, 30);
    // Der Arbeiter ist mit der Ware unterwegs: sein Gebäude verschwindet
    MapPoint pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(6000, findLoadedPorter());
    BOOST_TEST_REQUIRE(findLoadedPorter()->IsCraftsman());
    this->DestroyBuilding(pos);
    BOOST_TEST_REQUIRE(!world.GetSpecObj<nobUsual>(pos));
    check();
    // Er kam ins Lager zurück, mit der Ware
    BOOST_TEST(hq().GetNumRealWares(RAW) == 100u);

    // Der angestellte Träger ist unterwegs: sein Gebäude verschwindet
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(12000, get(pos).GetPorterCrew()->GetNumHired() == 1u
                            && !get(pos).GetPorterCrew()->GetPorters().front()->GetCargo().empty());
    this->DestroyBuilding(pos);
    check();

    // Die Straße unter beiden verschwindet
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(12000, get(pos).GetFetchingCraftsman() && get(pos).GetPorterCrew()->GetNumHired() == 1u
                            && findLoadedPorter());
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    BOOST_TEST(!world.GetSpecObj<nobUsual>(pos));
    check();

    // Eine Baustelle verschwindet, während ihr Material unterwegs ist
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 1), true);
    const unsigned boards = inInventory(GoodType::Boards);
    world.SetBuildingSite(SHOP, pos, 0);
    this->BuildRoadForBlds(pos, hqPos);
    RTTR_EXEC_TILL(3000, findLoadedPorter() && findLoadedPorter()->GetCargo().front()->type == GoodType::Boards);
    this->DestroyBuilding(pos);
    check();
    BOOST_TEST(hq().GetNumRealWares(GoodType::Boards) == boards);

    // Eine bestellte Ware liegt an einer Fahne, die verschwindet, bevor jemand sie holt
    const MapPoint makerPos = place(MAKER, Position(-14, 0));
    pos = place(SHOP, FAR);
    stock(RAW, 0);
    RTTR_EXEC_TILL(4000, get(pos).HasWorker());
    layDown(RAW, flagOf(makerPos));
    this->DestroyFlag(world.GetNeighbour(makerPos, Direction::SouthEast));
    check();
    // Alles arbeitet weiter
    const unsigned products = inInventory(PRODUCT);
    RTTR_EXEC_TILL(6000, inInventory(PRODUCT) > products);
}

BOOST_FIXTURE_TEST_CASE(WarehouseDisappears, TransportFixture)
{
    // Ein Lager mit Trägern unterwegs wird abgerissen: Die Träger verlieren ihre Stelle, seine Waren sind verloren
    init(makeDesc(0));
    const MapPoint whPos = place(BuildingType::Storehouse, FAR);
    const MapPoint makerPos = place(MAKER, FAR + Position(0, 6), whPos);
    auto& storehouse = get<nobStorehouse>(whPos);
    storehouse.AddToInventory(PeopleCounts::make(Job::Helper, 5), true);
    layDown(OTHER, flagOf(makerPos));
    layDown(OTHER, flagOf(makerPos));
    RTTR_EXEC_TILL(4000, findLoadedPorter());
    BOOST_TEST((findLoadedPorter()->GetWorkplace() == &storehouse));
    this->DestroyBuilding(whPos);
    RTTR_EXEC_TILL(6000, hq().GetNumRealWares(OTHER) == 2u);
    checkInventory(OTHER);
    BOOST_TEST(people()[Job::Porter] == findPorters().size());
}

namespace {
struct LongWorldFixture : public TransportFixtureBase<240, 24>
{
    /// Straße nach Osten in Stücken von 40 Knoten: Gebäude 40, 80, 120 und 150 Knoten vom Hauptquartier
    std::vector<MapPoint> flags;
    MapPoint placeFar(const BuildingType bld, const unsigned x)
    {
        MapPoint last = world.GetNeighbour(hqPos, Direction::SouthEast);
        for(unsigned pos = 40; pos < x; pos += 40)
        {
            const MapPoint cur =
              world.MakeMapPoint(Position(world.GetNeighbour(hqPos, Direction::SouthEast)) + Position(pos, 0));
            if(!world.GetSpecObj<noFlag>(cur))
            {
                std::vector<Direction> route(40, Direction::East);
                this->BuildRoad(last, false, route);
                BOOST_TEST_REQUIRE(world.GetSpecObj<noFlag>(cur));
            }
            last = cur;
        }
        const MapPoint pos = world.MakeMapPoint(hqPos + Position(x, 0));
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        const auto* flag = world.GetSpecObj<noFlag>(last);
        if(!flag->GetRoute(Direction::East))
        {
            this->BuildRoad(last, false, std::vector<Direction>((x - 1u) % 40u + 1u, Direction::East));
            BOOST_TEST_REQUIRE(world.GetSpecObj<noFlag>(last)->GetRoute(Direction::East));
        }
        return pos;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(FartherThanAllowed, LongWorldFixture)
{
    // Die Werkstatt ist 112 Knoten vom Hauptquartier entfernt, weiter als 100: Niemand geht so weit
    init(makeDesc(0));
    stock(RAW, 3);
    const MapPoint pos = placeFar(SHOP, 110);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(4000, shop.HasWorker());
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(hq().GetNumRealWares(RAW) == 3u);
    BOOST_TEST(!shop.GetFetchingCraftsman());
    // Ein Lager dazwischen: Lagerträger bringen Raw dorthin, der Arbeiter holt es dort
    const MapPoint whPos = world.MakeMapPoint(hqPos + Position(80, 0));
    BuildingFactory::CreateBuilding(world, BuildingType::Storehouse, whPos, 0, Nation::Romans);
    BOOST_TEST_REQUIRE(get<nobStorehouse>(whPos).IsConnected());
    RTTR_EXEC_TILL(10000, shop.GetFetchingCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetPlanned().front()->GetLocation() == &get<nobStorehouse>(whPos)));
    RTTR_EXEC_TILL(20000, inInventory(PRODUCT) == 3u);
    checkInventory(RAW);
}

namespace {
/// 2 Häfen des Spielers auf verschiedenen Seiten des Meers, das Hauptquartier an einem davon, und ein Schiff
struct SeaTransportFixture : public SeaWorldWithGCExecution<1>
{
    MapPoint hqPos;
    nobHarborBuilding* harbors[2] = {};
    SeaTransportFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeDesc(0)));
        civ::startGame(world);
        GamePlayer& player = world.GetPlayer(0);
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
            {
                world.SetOwner(pt, 1);
                player.ChangeStatisticValue(StatisticType::Country, 1);
            }
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        hqPos = player.GetHQPos();
        // Der nächste Hafenplatz und einer, der nur mit dem Schiff erreichbar ist
        const MapPoint hbPos = world.GetHarborPoint(HarborId(1));
        MapPoint otherPos = MapPoint::Invalid();
        for(unsigned i = 2; i <= world.GetNumHarborPoints(); ++i)
        {
            const MapPoint pt = world.GetHarborPoint(HarborId(i));
            if(!otherPos.isValid() || world.CalcDistance(pt, hqPos) > world.CalcDistance(otherPos, hqPos))
                otherPos = pt;
        }
        unsigned idx = 0;
        for(const MapPoint pt : {hbPos, otherPos})
        {
            harbors[idx++] = dynamic_cast<nobHarborBuilding*>(
              BuildingFactory::CreateBuilding(world, BuildingType::HarborBuilding, pt, 0, Nation::Romans));
            BOOST_TEST_REQUIRE(harbors[idx - 1u]);
        }
        this->BuildRoadForBlds(hbPos, hqPos);
        MapPoint shipPos(hbPos.x, hbPos.y - 3);
        if(!world.IsSeaPoint(shipPos))
            shipPos.y += 6;
        BOOST_TEST_REQUIRE(world.IsSeaPoint(shipPos));
        auto& ship = world.AddFigure(shipPos, std::make_unique<noShip>(shipPos, 0));
        player.RegisterShip(ship);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(WaresCrossTheSea, SeaTransportFixture)
{
    // Eine Werkstatt am zweiten Hafen braucht Raw aus dem Hauptquartier: Träger bringen es zum ersten Hafen, das Schiff
    // zum zweiten, der Arbeiter holt es dort
    GamePlayer& player = world.GetPlayer(0);
    player.GetHQ()->AddToInventory(PeopleCounts::make(Job::Helper, 30), true);
    player.GetHQ()->AddToInventory(GoodCounts::make(RAW, 3), true);
    harbors[1]->AddToInventory(PeopleCounts::make(Job::Helper, 10), true);
    MapPoint pos = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadius(harbors[1]->GetPos(), 6))
    {
        if(world.GetBQ(pt, 0) == BuildingQuality::Castle && world.CalcDistance(pt, harbors[1]->GetPos()) >= 4)
        {
            pos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(pos.isValid());
    BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
    this->BuildRoadForBlds(pos, harbors[1]->GetPos());
    RTTR_EXEC_TILL(30000, player.GetInventory()[PRODUCT] == 3u);
    BOOST_TEST(player.GetInventory()[RAW] == 0u);
}

BOOST_AUTO_TEST_SUITE_END()

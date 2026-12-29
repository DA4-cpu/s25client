// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Zivilisationsmodus, T18 „Wohnhäuser“: Siedler wohnen in Behausungen, haben Bedürfnisse, vermehren sich und sterben

#include "EconomySnapshot.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobHouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPassiveWorker.h"
#include "figures/nofPorter.h"
#include "figures/nofVillager.h"
#include "files.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "pathfinding/FindPathForRoad.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/SeaWorldWithGCExecution.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ShieldConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>

BOOST_AUTO_TEST_SUITE(CivPopulationSuite)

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

constexpr unsigned GFS_10_MINUTES = 12000;
constexpr unsigned GFS_PER_MINUTE = 1200;
const GoodType FIREWOOD = getCustomGood(0);
const GoodType COAT = getCustomGood(1);
const GoodType BUCKET = getCustomGood(2);
constexpr BuildingType SHOP = BuildingType::Custom0;
const BuildingType COTTAGE = getCustomBuilding(1);
const BuildingType HUT = getCustomBuilding(2);
const BuildingType MANOR = getCustomBuilding(3);
enum NeedIdx
{
    FOOD,
    WATER,
    WARMTH
};

/// Waren: Bread ist Nahrung, Firewood und Coat bringen Wärme. Shop ohne Betten, Cottage mit 2, Hut mit 8, Manor mit 8
/// für die Oberschicht (Faktor 1.2, darf keine Handarbeit). growth: neue Siedler je Bewohner in 10 Minuten.
/// unemploymentWeight: 0, damit Arbeitslose nur dort stören, wo es ein Test prüft
std::string makeLua(const std::string& growth = "0.01", const std::string& deadlyBelow = "20",
                    const std::string& unemploymentWeight = "0")
{
    return R"(
rttr:SetWare{ Bread = { kind = { "Food" } } }
rttr:AddWare{ name = "Firewood", title = "Firewood", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Coat", title = "Coat", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Bucket", title = "Bucket", look = "Water", transport = "Water" }
rttr:AddNeed{ name = "Food", wares = { "Food" }, amount = 0.2, weight = 3, growthFrom = 90,
    deadly = { minutes = 20, text = "died of hunger" } }
rttr:AddNeed{ name = "Water", wares = { "Water" }, amount = 0.25, weight = 2, drink = 0.25,
    returns = { ware = "Bucket", amount = 0.9 }, deadly = { minutes = 10, text = "died of thirst" } }
rttr:AddNeed{ name = "Warmth", wares = { "Firewood", { tags = "Coat", gives = 0.5 } }, amount = 0.1, weight = 1,
    cold = { below = 30, factor = 3 }, deadly = { minutes = 10, below = )"
           + deadlyBelow + R"(, text = "froze to death" } }
rttr:AddEstate{ name = "Folk", rank = "lower", needs = { "Food", "Water", "Warmth" }, jobs = "all" }
rttr:AddEstate{ name = "Lords", rank = "upper", share = 1.2, needs = { "Food", "Water", "Warmth" }, jobs = { "Arms", "Learning" } }
rttr:SetPopulation{ growth = )"
           + growth + R"(, dying = 0.25, minSpeed = 75, maxSpeed = 125, urgency = 3, residentsPerFetcher = 4,
    homeMinutes = 5, drinkTime = 5, start = { verylow = 30, low = 40, normal = 50, alot = 70 },
    unemployment = { tolerance = 10, weight = )"
           + unemploymentWeight + R"( } }
rttr:SetBuilding{ name = "Headquarters", porters = 0, dwelling = { estate = "Folk" } }
rttr:AddWorkshop{ name = "Shop", title = "Shop", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "Shopper", look = "Carpenter" }, jobGroup = "Craft", porters = 0,
    outputs = { "Boards" }, waitTime = 100, workTime = 200, waitAfterTime = 60 }
rttr:AddWorkshop{ name = "Cottage", title = "Cottage", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "Cottager", look = "Carpenter" }, jobGroup = "Craft", porters = 0,
    dwelling = { beds = 2, estate = "Folk" },
    outputs = { "Boards" }, waitTime = 100, workTime = 200, waitAfterTime = 60 }
rttr:AddWorkshop{ name = "Hut", title = "Hut", size = "small", cost = { Boards = 1 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Folk" } }
rttr:AddWorkshop{ name = "Manor", title = "Manor", size = "small", cost = { Boards = 1 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Lords" } }
)";
}

struct PopulationFixture : public WorldWithGCExecution<1, 64, 40>
{
    void init(const std::string& lua)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(lua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
                world.SetOwner(pt, 1);
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        // Keine Waren und Leute außer denen des Tests
        for(const auto good : helpers::enumRange<GoodType>())
        {
            // Die Schilde anderer Völker zählt ein Lager als römische
            if(ConvertShields(good) == good)
                hq().TakeWares(good, hq().GetNumRealWares(good), WareUse::Lost);
        }
        for(const auto job : helpers::enumRange<Job>())
        {
            if(isSoldier(job))
                continue;
            const unsigned count = hq().GetNumRealFigures(job);
            hq().RemoveSettlers(job, count);
            player().DecreaseInventoryJob(job, count);
        }
    }
    GamePlayer& player() { return world.GetPlayer(0); }
    nobBaseWarehouse& hq() { return *player().GetHQ(); }
    civ::Population& population() { return player().GetPopulation(); }
    const civ::Dwelling& home(const noBaseBuilding& building)
    {
        const civ::Dwelling* dwelling = population().GetDwelling(building);
        BOOST_TEST_REQUIRE(dwelling);
        return *dwelling;
    }
    void addSettlers(const unsigned count, const Job job = Job::Helper)
    {
        hq().AddSettlers(job, count);
        player().IncreaseInventoryJob(job, count);
    }
    /// Lässt Siedler ohne Arbeit in dieses Haus einziehen
    void moveIn(noBaseBuilding& building, const unsigned count)
    {
        for(unsigned i = 0; i < count; ++i)
        {
            player().IncreaseInventoryJob(Job::Helper, 1);
            auto figure = std::make_unique<nofPassiveWorker>(Job::Helper, building.GetPos(), 0, nullptr);
            population().ComesHome(building, std::move(figure));
        }
    }
    void addWares(const GoodType good, const unsigned count)
    {
        if(count > 0)
            hq().AddToInventory(GoodCounts::make(good, count), true, WareSource::Added);
    }
    template<class T = nobUsual>
    T& place(const BuildingType bld, const Position offset)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        T* building = world.GetSpecObj<T>(pos);
        BOOST_TEST_REQUIRE(building);
        this->BuildRoadForBlds(pos, hqPos);
        return *building;
    }
    unsigned fulfilment(const noBaseBuilding& building, const unsigned need)
    {
        return home(building).needs[need].GetFulfilment();
    }
    /// Genau eine Rechnung
    void step() { RTTR_SKIP_GFS(civ::Population::INTERVAL); }
    void checkSettlers() { BOOST_TEST(population().CheckConsistency() == ""); }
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
    /// Ein kleiner See an diesem Knoten
    void makeLake(const Position offset)
    {
        const auto water = world.GetDescription().terrain.find([](const TerrainDesc& terrain) {
            return terrain.kind == TerrainKind::Water && !terrain.Is(ETerrain::Walkable);
        });
        for(int y = 0; y < 4; ++y)
        {
            for(int x = 0; x < 4; ++x)
            {
                MapNode& node = world.GetNodeWriteable(world.MakeMapPoint(hqPos + offset + Position(x, y)));
                node.t1 = node.t2 = water;
            }
        }
        auto climate = std::make_unique<civ::ClimateMap>();
        climate->Init(world, nullptr);
        world.SetClimate(std::move(climate));
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(NeedsAndEstatesFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(makeLua(), desc));
    const civ::TechTree tree(desc);
    const civ::Content& content = tree.GetContent();
    BOOST_TEST_REQUIRE(content.GetNeeds().size() == 3u);
    const civ::Need& food = content.GetNeeds()[FOOD];
    BOOST_TEST(food.amount == 20u);
    BOOST_TEST(food.weight == 300u);
    BOOST_TEST(food.growthFrom == 90u);
    BOOST_TEST(food.deadlyGFs == 20u * GFS_PER_MINUTE);
    BOOST_TEST(food.GetGives(GoodType::Bread) == 100u);
    BOOST_TEST(food.GetGives(FIREWOOD) == 0u);
    const civ::Need& warmth = content.GetNeeds()[WARMTH];
    BOOST_TEST(warmth.GetGives(FIREWOOD) == 100u);
    BOOST_TEST(warmth.GetGives(COAT) == 50u);
    // Unter 30 Grad steigt der Bedarf bis auf das Dreifache
    BOOST_TEST(warmth.GetAmountAt(30) == 10u);
    BOOST_TEST(warmth.GetAmountAt(15) == 20u);
    BOOST_TEST(warmth.GetAmountAt(0) == 30u);
    BOOST_TEST_REQUIRE(content.GetEstates().size() == 2u);
    BOOST_TEST(content.GetEstates()[0].Allows("Craft"));
    BOOST_TEST(!content.GetEstates()[1].Allows("Craft"));
    BOOST_TEST(content.GetEstates()[1].Allows("Arms"));
    BOOST_TEST(content.IsHouse(HUT));
    BOOST_TEST(!content.IsHouse(COTTAGE));
    BOOST_TEST(!content.GetDwelling(SHOP).has_value());
    BOOST_TEST(content.GetDwelling(HUT)->beds == 8u);
    BOOST_TEST(content.GetDwelling(BuildingType::Headquarters)->beds == 0u);
    // Beispiel des Konzepts: 83 % Zufriedenheit sind 117 % Tempo
    BOOST_TEST(content.GetPopulation()->GetWorkSpeed(83) == 117u);
    BOOST_TEST(content.GetPopulation()->GetWorkSpeed(0) == 75u);
}

BOOST_AUTO_TEST_CASE(WrongLuaIsReported)
{
    const auto fails = [](const std::string& extra) {
        WorldDescription desc;
        if(!loadLua(makeLua() + extra, desc))
            return true;
        try
        {
            const civ::TechTree tree(desc);
        } catch(const std::exception&)
        {
            return true;
        }
        return false;
    };
    BOOST_TEST(!fails(""));
    // Bedürfnis ohne Waren im Spiel, unbekannter Stand, unbekanntes Bedürfnis, Haus mit Arbeitsfeldern, doppelter Name
    BOOST_TEST(fails(R"(rttr:AddNeed{ name = "Fun", wares = { "NoSuchTag" }, amount = 1 })"));
    BOOST_TEST(fails(R"(rttr:AddWorkshop{ name = "Tent", title = "Tent", size = "small", cost = { Boards = 1 },
        look = "Woodcutter", dwelling = { beds = 2, estate = "Nobody" } })"));
    BOOST_TEST(fails(R"(rttr:AddEstate{ name = "Monks", needs = { "Prayer" }, jobs = "all" })"));
    BOOST_TEST(fails(R"(rttr:AddWorkshop{ name = "Tent", title = "Tent", size = "small", cost = { Boards = 1 },
        look = "Woodcutter", dwelling = { beds = 2, estate = "Folk" }, inputs = { "Boards" } })"));
    BOOST_TEST(fails(R"(rttr:AddNeed{ name = "Food", wares = { "Food" }, amount = 1 })"));
}

BOOST_AUTO_TEST_CASE(StartWaresFromLua)
{
    // „Startwaren in Lua einstellbar“ (Nutzer 2026-12-27)
    const std::string startWares = R"(
rttr:SetStartWares{ normal = { wares = { Bread = 7, Firewood = 3 }, people = { Builder = 4, Private = 5 } } }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(makeLua() + startWares, desc));
    {
        WorldFixture<CreateEmptyWorld, 1> empty;
        empty.ggs.setSelection(AddonId::CIVILIZATION, 1);
        empty.world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        const auto& content = civ::getActiveContent();
        BOOST_TEST(!content.GetStartInventory(StartWares::VLow).has_value());
        BOOST_TEST_REQUIRE(content.GetStartInventory(StartWares::Normal).has_value());
        nobHQ& hq = *empty.world.GetPlayer(0).GetHQ();
        const unsigned breadBefore = hq.GetNumRealWares(GoodType::Bread);
        const unsigned boardsBefore = hq.GetNumRealWares(GoodType::Boards);
        empty.ggs.startWares = StartWares::Normal;
        hq.addStartWares();
        BOOST_TEST(hq.GetNumRealWares(GoodType::Bread) == breadBefore + 7u);
        BOOST_TEST(hq.GetNumRealWares(FIREWOOD) == 3u);
        BOOST_TEST(hq.GetNumRealWares(GoodType::Boards) == boardsBefore);
        // Eine Stufe, die fehlt: wie im Original
        empty.ggs.startWares = StartWares::VLow;
        hq.addStartWares();
        BOOST_TEST(hq.GetNumRealWares(GoodType::Boards) == boardsBefore + 11u);
    }
    // Tippfehler nennt das Spiel beim Laden
    for(const std::string wrong :
        {"{ normal = { wares = { Braed = 7 } } }", "{ normal = { people = { Bilder = 7 } } }"})
    {
        WorldDescription wrongDesc;
        BOOST_TEST_REQUIRE(loadLua(makeLua() + "rttr:SetStartWares" + wrong, wrongDesc));
        BOOST_CHECK_THROW(std::make_unique<civ::TechTree>(wrongDesc), GameDataError);
    }
    for(const std::string wrong : {"{ normal = { wares = { Bread = 1.5 } } }",
                                   "{ normal = { wares = { Bread = -1 } } }", "{ plenty = { wares = { Bread = 1 } } }"})
    {
        WorldDescription wrongDesc;
        BOOST_TEST(!loadLua(makeLua() + "rttr:SetStartWares" + wrong, wrongDesc), wrong);
    }
}

BOOST_AUTO_TEST_CASE(ShippedStartWaresAreValid)
{
    WorldDescription desc;
    GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree techTree(desc);
    unsigned last = 0;
    for(const auto level : helpers::enumRange<StartWares>())
    {
        const auto& inventory = techTree.GetContent().GetStartInventory(level);
        BOOST_TEST_REQUIRE(inventory.has_value());
        // Mehr Startwaren sind auch wirklich mehr
        unsigned sum = 0;
        for(const auto good : helpers::enumRange<GoodType>())
            sum += (*inventory)[good];
        BOOST_TEST(sum > last);
        last = sum;
        BOOST_TEST((*inventory)[Job::Builder] > 0u);
    }
}

BOOST_AUTO_TEST_CASE(ShippedPopulationIsValid)
{
    WorldDescription desc;
    GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree tree(desc);
    const civ::Content& content = tree.GetContent();
    BOOST_TEST_REQUIRE(content.GetPopulation().has_value());
    BOOST_TEST(content.GetNeeds().size() == 3u);
    BOOST_TEST(content.GetEstates().size() == 1u);
    // Ein Jäger ernährt Siedler auch ohne Küche
    BOOST_TEST(content.GetNeeds()[FOOD].GetGives(GoodType::Meat) == 100u);
    BOOST_TEST(content.GetDwelling(BuildingType::Hunter).has_value());
    BOOST_TEST(content.GetDwelling(BuildingType::Fishery)->beds == 2u);
    BOOST_TEST(!content.GetDwelling(BuildingType::Quarry).has_value());
    BOOST_TEST(content.GetJobGroup(BuildingType::Bakery) == "Craft");
    unsigned numHouses = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
        numHouses += content.IsHouse(bld) ? 1u : 0u;
    BOOST_TEST(numHouses == 1u);
}

BOOST_FIXTURE_TEST_CASE(NeedsMakeTheSatisfaction, PopulationFixture)
{
    // Beispiel des Konzepts: 8 Siedler, Nahrung und Wärme reichen, Wasser nur zur Hälfte
    init(makeLua());
    addSettlers(8);
    addWares(GoodType::Bread, 5);
    addWares(FIREWOOD, 5);
    // Von jedem Bedürfnis ist zu Beginn 1 Stück zu Hause: Beim Wasser ist das die Hälfte der 2 Eimer in 10 Minuten
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(fulfilment(hq(), FOOD) == 100u);
    BOOST_TEST(fulfilment(hq(), WATER) >= 49u);
    BOOST_TEST(fulfilment(hq(), WATER) <= 51u);
    BOOST_TEST(fulfilment(hq(), WARMTH) == 100u);
    BOOST_TEST(home(hq()).satisfaction >= 82u);
    BOOST_TEST(home(hq()).satisfaction <= 84u);
    // Verbraucht: 1,6 Bread und 0,8 Firewood. Der Haushalt füllt seinen Vorrat auf, der Rest bleibt im Lager
    const uint32_t used = static_cast<uint32_t>(1.6 * civ::Population::UNIT);
    const uint32_t atHome = home(hq()).needs[FOOD].stock;
    const uint32_t inStore = hq().GetNumRealWares(GoodType::Bread) * civ::Population::UNIT;
    BOOST_TEST(atHome + inStore + used == 6u * civ::Population::UNIT);
    checkSettlers();
    // Und die Statistik zählt es als Verbrauch der Haushalte
    BOOST_TEST(player().GetEconomyStatistics().GetTotalUsed(GoodType::Bread, WareUse::Household)
               == 5u - hq().GetNumRealWares(GoodType::Bread));
}

BOOST_FIXTURE_TEST_CASE(ManyWithoutWorkMakeEverybodyUnhappy, PopulationFixture)
{
    // „Arbeitslose Siedler erhöhen Unzufriedenheit“ (Nutzer 2026-12-27)
    init(makeLua("0", "20", "0.5"));
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    addSettlers(10);
    // Zu Beginn stört es noch niemanden: Die Minuten vor dem Spiel zählen mit 0 %
    step();
    BOOST_TEST(population().GetUnemployment() <= 10u);
    BOOST_TEST(home(hq()).satisfaction == 100u);
    // Nach 10 Minuten ohne Arbeit: 100 %, 90 davon zu viel, je 0,5 Punkte
    RTTR_SKIP_GFS(GFS_10_MINUTES + GFS_PER_MINUTE);
    BOOST_TEST(population().GetUnemployment() == 100u);
    BOOST_TEST(population().GetUnemploymentPenalty() == 45u);
    BOOST_TEST(home(hq()).satisfaction == 55u);
    BOOST_TEST(fulfilment(hq(), FOOD) == 100u);
    // Es wird gespeichert
    saveAndLoad();
    BOOST_TEST(population().GetUnemployment() == 100u);
    // Regeln: bis zur Grenze nichts, darüber gleichmäßig
    civ::PopulationRules rules;
    BOOST_TEST(rules.GetUnemploymentPenalty(0) == 0u);
    BOOST_TEST(rules.GetUnemploymentPenalty(10) == 0u);
    BOOST_TEST(rules.GetUnemploymentPenalty(12) == 1u);
    BOOST_TEST(rules.GetUnemploymentPenalty(40) == 15u);
}

BOOST_FIXTURE_TEST_CASE(SettlersAndBedsAreBalancedLikeWares, PopulationFixture)
{
    // „Siedler sollten richtig in die Verteilung integriert werden“, dazu der Wohnraum (Nutzer 2026-12-27)
    init(makeLua("0.25"));
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    auto& hut = place<nobHouse>(HUT, Position(4, 2));
    moveIn(hut, 6);
    const auto getBalance = [&] { return population().CalcBalance(takeEconomySnapshot(player())); };
    civ::PopulationBalance balance = getBalance();
    BOOST_TEST(balance.freeSettlers == 6u);
    BOOST_TEST(balance.openJobs == 0u);
    // 6 Bewohner, je 4 ein neuer in 10 Minuten: 1,5
    BOOST_TEST(balance.births == 150u);
    // Im Hut sind 2 Betten frei, im Hauptquartier wohnt niemand
    BOOST_TEST(balance.freeBeds == 2u + population().GetNumFreeBeds(home(hq())));
    BOOST_TEST(balance.withoutBed == 0u);
    BOOST_TEST(balance.GetBedsNeeded() == 150);
    // Baustellen: eine Stelle im Shop, 8 Betten im Hut. Planierer und Bauarbeiter fehlen
    world.SetBuildingSite(SHOP, world.MakeMapPoint(hqPos + Position(-4, 2)), 0);
    world.SetBuildingSite(HUT, world.MakeMapPoint(hqPos + Position(-4, -2)), 0);
    balance = getBalance();
    BOOST_TEST(balance.siteJobs == 1u);
    BOOST_TEST(balance.siteBeds == 8u);
    // Zu voll: Wer kein Bett hat, zählt als Bedarf
    moveIn(hut, 5);
    BOOST_TEST(getBalance().withoutBed == 3u);
    // Die Gesamtverteilung rechnet damit: Es gibt mehr freie Siedler als Stellen
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    const civ::WareValues& worths = player().GetWareDistribution().GetWorths();
    balance = getBalance();
    BOOST_TEST(worths.GetWorker().scarcity.Get()
               == civ::calcScarcity(balance.GetSettlersNeeded(), balance.GetSettlersAvailable()));
    BOOST_TEST(worths.GetBed().scarcity.Get()
               == civ::calcScarcity(balance.GetBedsNeeded(), balance.GetBedsAvailable()));
    // Ein Bett kostet seinen Teil des billigsten Hauses, ein Siedler seine Nahrung und ein Bett
    BOOST_TEST(worths.GetBed().base > 0);
    BOOST_TEST(worths.GetWorker().base > worths.GetBed().base);
}

BOOST_FIXTURE_TEST_CASE(OneWareServesSeveralNeeds, PopulationFixture)
{
    // Mehrere Bedürfnisse teilen sich eine Ware nicht: 1 Stück zählt für alle zugleich (Nutzer 2026-12-26)
    init(makeLua() + R"(rttr:AddNeed{ name = "Light", wares = { { tags = "Firewood", gives = 0.5 } }, amount = 0.05 }
rttr:AddEstate{ name = "Readers", needs = { "Warmth", "Light" }, jobs = "all" }
rttr:AddWorkshop{ name = "Study", title = "Study", size = "small", cost = { Boards = 1 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Readers" } })");
    auto& study = place<nobHouse>(getCustomBuilding(4), Position(6, 0));
    moveIn(study, 4);
    const uint32_t warmth = home(study).needs[0].stock, light = home(study).needs[1].stock;
    BOOST_TEST(warmth == civ::Population::UNIT);
    addWares(FIREWOOD, 1);
    // Der Vorrat reicht 25 Minuten. 5 Minuten vorher bringt der Abholer das Stück: 1 Wärme und 0,5 Licht
    const uint32_t usedPerStep = 4 * 10;
    unsigned steps = 0;
    while(hq().GetNumRealWares(FIREWOOD) > 0 || !home(study).fetchers.empty())
    {
        step();
        BOOST_TEST_REQUIRE(++steps < 400u);
    }
    BOOST_TEST(home(study).needs[0].stock + steps * usedPerStep == warmth + civ::Population::UNIT);
    BOOST_TEST(home(study).needs[1].stock + steps * 4 * 5 == light + civ::Population::UNIT / 2);
}

BOOST_FIXTURE_TEST_CASE(SettlersComeOnlyWithEnoughFood, PopulationFixture)
{
    // 40 Siedler essen 8 Bread in 10 Minuten, 1 ist zu Hause. growth ist so klein, dass keiner dazukommt
    for(const unsigned food : {7u, 6u})
    {
        WorldFixture<CreateEmptyWorld, 1, 64, 40> dummy;
        PopulationFixture game;
        game.init(makeLua());
        game.addSettlers(40);
        game.addWares(GoodType::Bread, food);
        game.addWares(FIREWOOD, 20);
        // Nach 9 Minuten und 6 Sekunden: 7 + 1 sind 100 %, 6 + 1 sind 7 von 7,3 (Rest 0,3 fehlt), am Ende 87 %
        for(unsigned i = 0; i < civ::Population::STEPS_PER_10_MINUTES; ++i)
            game.step();
        const unsigned percent = game.fulfilment(game.hq(), FOOD);
        BOOST_TEST_INFO(food);
        BOOST_TEST(percent == (food == 7u ? 100u : 87u));
        BOOST_TEST(game.population().GetGFsToNextSettler(game.home(game.hq())).has_value() == (food == 7u));
        // Das fehlende Wasser ändert daran nichts
        BOOST_TEST(game.fulfilment(game.hq(), WATER) < 50u);
    }
}

BOOST_FIXTURE_TEST_CASE(PopulationGrows, PopulationFixture)
{
    init(makeLua("0.25"));
    addSettlers(40);
    addWares(GoodType::Bread, 40);
    addWares(GoodType::Water, 40);
    addWares(FIREWOOD, 40);
    // Genau 40 Betten: Neue Siedler ziehen in die Hütte, solange dort Platz ist
    auto& hut = place<nobHouse>(HUT, Position(6, 0));
    RTTR_SKIP_GFS(GFS_10_MINUTES + 400);
    BOOST_TEST(population().GetNumBeds() == 48u);
    BOOST_TEST(population().GetNumBorn() >= 10u);
    BOOST_TEST(population().GetNumBorn() <= 12u);
    BOOST_TEST(population().GetNumSettlers() == 40u + population().GetNumBorn());
    BOOST_TEST(home(hut).GetNumResidents() >= 8u);
    // Zu viele Bewohner: Die Zufriedenheit sinkt
    BOOST_TEST(home(hq()).GetNumResidents() > 40u);
    BOOST_TEST(home(hq()).satisfaction < 100u);
    checkSettlers();
    // Wer im Hauptquartier wohnt, wartet nicht im Lager: Neue Gehilfen macht es nicht mehr
    const unsigned settlers = population().GetNumSettlers();
    hq().TakeWares(GoodType::Bread, 100, WareUse::Lost);
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    const unsigned later = population().GetNumSettlers();
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    BOOST_TEST(later >= settlers);
    BOOST_TEST(population().GetNumSettlers() == later);
}

BOOST_FIXTURE_TEST_CASE(HungerKillsAfterAWhile, PopulationFixture)
{
    init(makeLua());
    addSettlers(20);
    addWares(GoodType::Water, 100);
    // Nur das 1 Bread zu Hause: Es reicht 2,5 Minuten, dann 20 Minuten ganz ohne
    RTTR_SKIP_GFS(22 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
    BOOST_TEST(population().GetNumSettlers() == 20u);
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) == 1u);
    BOOST_TEST(population().GetNumSettlers() == 19u);
    checkSettlers();
    const PostBox& box = world.GetPostMgr().AddPostBox(0);
    // Danach 1 je 4 Bewohner in 10 Minuten
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDead(FOOD) >= 5u);
    BOOST_TEST(population().GetNumDead(FOOD) <= 6u);
    BOOST_TEST_REQUIRE(box.GetNumMsgs() > 0u);
    BOOST_TEST(box.GetMsg(0)->GetText().find("died of hunger") != std::string::npos);
    // Mit Nahrung hört es auf
    addWares(GoodType::Bread, 50);
    RTTR_SKIP_GFS(2 * GFS_PER_MINUTE);
    const unsigned dead = population().GetNumDead(FOOD);
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDead(FOOD) == dead);
    BOOST_TEST(population().GetNumDead(WATER) == 0u);
    // Kälte tötet nur unter 20 Grad, die Karte ohne Klima hat 50
    BOOST_TEST(fulfilment(hq(), WARMTH) == 0u);
    BOOST_TEST(population().GetNumDead(WARMTH) == 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SomeFoodKeepsThemAliveLonger, PopulationFixture)
{
    init(makeLua());
    addSettlers(20);
    addWares(GoodType::Water, 100);
    // 20 Siedler essen 4 in 10 Minuten. 1 Bread alle 10 Minuten ist ein Viertel: rund 40 statt 20 Minuten
    for(unsigned i = 0; i < 3; ++i)
    {
        RTTR_SKIP_GFS(GFS_10_MINUTES);
        addWares(GoodType::Bread, 1);
    }
    RTTR_SKIP_GFS(6 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
    RTTR_SKIP_GFS(9 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) > 0u);
    // Mit der Hälfte stirbt niemand
    addWares(GoodType::Bread, 4);
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    const unsigned dead = population().GetNumDead(FOOD);
    for(unsigned i = 0; i < 8; ++i)
    {
        addWares(GoodType::Bread, 2);
        RTTR_SKIP_GFS(GFS_10_MINUTES);
    }
    BOOST_TEST(population().GetNumDead(FOOD) == dead);
}

BOOST_FIXTURE_TEST_CASE(ThirstAndColdKill, PopulationFixture)
{
    // Kälte tötet hier unter 60 Grad, die Karte hat 50
    init(makeLua("0.01", "60"));
    addSettlers(8);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    // 1 Eimer reicht 5 Minuten, dann 10 Minuten ganz ohne
    RTTR_SKIP_GFS(14 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(WATER) == 0u);
    RTTR_SKIP_GFS(2 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(WATER) == 1u);
    BOOST_TEST(population().GetNumDead(WARMTH) == 0u);
    addWares(GoodType::Water, 100);
    hq().TakeWares(FIREWOOD, 100, WareUse::Lost);
    RTTR_SKIP_GFS(40 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(WARMTH) > 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(WorkersAndPortersCanDie, PopulationFixture)
{
    init(makeLua());
    auto& cottage = place(COTTAGE, Position(6, 0));
    addSettlers(1);
    player().FindWarehouseForAllJobs();
    RTTR_EXEC_TILL(600, cottage.HasWorker());
    // Er wohnt in seinem Gebäude. Dort fehlt alles
    BOOST_TEST(home(cottage).GetNumResidents() == 1u);
    BOOST_TEST(population().GetNumSettlers() == 1u);
    RTTR_SKIP_GFS(75 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumSettlers() == 0u);
    BOOST_TEST(!cottage.HasWorker());
    BOOST_TEST(player().IsJobWanted(cottage));
    checkSettlers();
    // Ein neuer Siedler übernimmt die Arbeit
    addSettlers(1);
    RTTR_EXEC_TILL(1200, cottage.HasWorker());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(WorkersCanDieAfterFetching, PopulationFixture)
{
    // Ein Sammler findet draußen nichts und holt in der Zeit seine Eingänge selbst (T87 „Absturz beim Speichern“)
    init(makeLua() + R"(rttr:AddMapObject{ name = "LoamDeposit", title = "Loam", sizes = 4, look = "Granite2" }
rttr:AddWorkshop{ name = "LoamPit", title = "Loam Pit", size = "small", cost = { Boards = 1 }, look = "Quarry",
    worker = { title = "Digger", look = "Planer" }, jobGroup = "Labour", porters = 0,
    dwelling = { beds = 2, estate = "Folk" }, collect = { object = "LoamDeposit", radius = 4 },
    inputs = { "Coal" }, outputs = { "Boards" }, waitTime = 100, workTime = 140 })");
    addWares(GoodType::Coal, 40);
    addSettlers(1);
    const MapPoint pitPos = place(getCustomBuilding(4), Position(6, 0)).GetPos();
    const auto getPit = [&]() -> nobUsual& { return *world.GetSpecObj<nobUsual>(pitPos); };
    player().FindWarehouseForAllJobs();
    RTTR_EXEC_TILL(1200, getPit().HasWorker());
    // Beim ersten Mal fehlt ihm der Eingang ganz, beim zweiten Mal hat er draußen vergeblich gesucht
    RTTR_EXEC_TILL(2000, getPit().GetPorterCrew()->GetCraftsman());
    RTTR_EXEC_TILL(4000, !getPit().GetPorterCrew()->GetCraftsman());
    RTTR_EXEC_TILL(4000, getPit().GetPorterCrew()->GetCraftsman());
    // Unterwegs und danach lässt sich speichern
    saveAndLoad();
    RTTR_EXEC_TILL(4000, !getPit().GetPorterCrew()->GetCraftsman());
    saveAndLoad();
    // Er stirbt, wenn er wieder zu Hause ist. Danach übernimmt ein anderer
    RTTR_SKIP_GFS(75 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumSettlers() == 0u);
    BOOST_TEST(!getPit().HasWorker());
    checkSettlers();
    addSettlers(1);
    RTTR_EXEC_TILL(1200, getPit().HasWorker());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(PortersArriveByShip, SeaWorldWithGCExecution<>)
{
    // Ein Hafen auf einer anderen Insel stellt einen Träger ein, der mit dem Schiff kommt: Er arbeitet dort
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(makeLua(), desc));
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(desc));
    civ::startGame(world);
    GamePlayer& player = world.GetPlayer(curPlayer);
    const MapPoint harborPos = world.GetHarborPoint(HarborId(1));
    auto* harbor = dynamic_cast<nobHarborBuilding*>(
      BuildingFactory::CreateBuilding(world, BuildingType::HarborBuilding, harborPos, curPlayer, Nation::Romans));
    BOOST_TEST_REQUIRE(harbor);
    const unsigned settlers = player.GetPopulation().GetNumSettlers();
    player.IncreaseInventoryJob(Job::Porter, 1);
    auto porter = std::make_unique<nofPorter>(player.GetHQPos(), curPlayer, *harbor);
    player.GetPopulation().SetHome(*porter, *player.GetHQ());
    harbor->GotWorker(Job::Porter, *porter);
    porter->StartShipJourney();
    std::list<std::unique_ptr<noFigure>> figures;
    std::list<std::unique_ptr<Ware>> wares;
    figures.push_back(std::move(porter));
    harbor->ReceiveGoodsFromShip(figures, wares);
    BOOST_TEST(harbor->GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(harbor->GetPorterCrew()->GetNumFree() == 1u);
    RTTR_SKIP_GFS(400);
    BOOST_TEST(harbor->GetPorterCrew()->GetNumHired() >= 1u);
    BOOST_TEST(player.GetPopulation().GetNumSettlers() == settlers + 1u);
    BOOST_TEST(player.GetPopulation().CheckConsistency() == "");
}

BOOST_FIXTURE_TEST_CASE(EverybodyWithoutWorkTakesEveryJob, PopulationFixture)
{
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(6, 0));
    moveIn(hut, 2);
    auto& shop = place(SHOP, Position(-6, 0));
    // Aus der Hütte, ohne dass jemand im Lager wartet
    BOOST_TEST(hq().GetNumRealFigures(Job::Helper) == 0u);
    step();
    BOOST_TEST(home(hut).idle.size() == 1u);
    BOOST_TEST(home(hut).away.size() == 1u);
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    // Der Shop hat keine Betten: Er wohnt weiter in der Hütte
    BOOST_TEST(home(hut).GetNumResidents() == 2u);
    BOOST_TEST(shop.GetWorker()->GetHome() == &hut);
    // Ein Haus ist zufrieden, das andere nicht: Das Tempo folgt dem Zuhause des Arbeiters
    addWares(GoodType::Bread, 10);
    addWares(GoodType::Water, 10);
    addWares(FIREWOOD, 10);
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST(home(hut).satisfaction == 100u);
    BOOST_TEST(shop.GetSatisfactionSpeed() == 125u);
    BOOST_TEST(shop.GetWorkSpeed() == 125u);
    checkSettlers();
    // Der Cottage hat 2 Betten: Der Arbeiter zieht ein
    auto& cottage = place(COTTAGE, Position(0, 6));
    RTTR_EXEC_TILL(1200, cottage.HasWorker());
    BOOST_TEST(cottage.GetWorker()->GetHome() == &cottage);
    BOOST_TEST(home(hut).GetNumResidents() == 1u);
    checkSettlers();
    // Abgerissen: Er geht in das nächste freie Bett und wartet dort
    const MapPoint pos = cottage.GetPos();
    world.DestroyBuilding(pos, 0);
    RTTR_SKIP_GFS(2 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumSettlers() == 2u);
    BOOST_TEST(population().GetNumHomeless() == 0u);
    BOOST_TEST(population().GetNumIdle() == 1u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(EstatesDecideAboutJobs, PopulationFixture)
{
    init(makeLua());
    // Nur ein Lord da: Er darf kein Handwerk. Zieht er in ein freies Bett der Hütte, gehört er zum Volk und darf
    // Das Hauptquartier hat so viele Betten wie Siedler zu Beginn: 1, und das ist belegt
    addSettlers(1);
    step();
    auto& manor = place<nobHouse>(MANOR, Position(6, 0));
    moveIn(manor, 1);
    auto& shop = place(SHOP, Position(-6, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    BOOST_TEST(shop.GetWorker()->GetHome() == &hq());
    auto& shop2 = place(SHOP, Position(0, 6));
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    BOOST_TEST(!shop2.HasWorker());
    auto& hut = place<nobHouse>(HUT, Position(0, -6));
    RTTR_EXEC_TILL(2400, shop2.HasWorker());
    BOOST_TEST(shop2.GetWorker()->GetHome() == &hut);
    BOOST_TEST(home(manor).GetNumResidents() == 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(NobodyWaitsInAWarehouse, PopulationFixture)
{
    init(makeLua());
    addSettlers(3);
    auto& storehouse = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(8, 0));
    // Er kommt ins Lager, z. B. als Bauarbeiter, der es gebaut hat, und geht nach Hause
    player().IncreaseInventoryJob(Job::Builder, 1);
    storehouse.AddSettlers(Job::Builder, 1);
    checkSettlers();
    RTTR_SKIP_GFS(600);
    BOOST_TEST(storehouse.GetNumRealFigures(Job::Builder) == 0u);
    BOOST_TEST(hq().GetNumRealFigures(Job::Builder) == 1u);
    BOOST_TEST(population().GetNumSettlers() == 4u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(ALostHomeMakesThemFlee, PopulationFixture)
{
    init(makeLua());
    addSettlers(2);
    auto& hut = place<nobHouse>(HUT, Position(6, 0));
    moveIn(hut, 6);
    addWares(GoodType::Bread, 20);
    addWares(GoodType::Water, 20);
    // Ein Abholer ist unterwegs, er verschwindet mit dem Haus
    RTTR_EXEC_TILL(GFS_10_MINUTES, !home(hut).fetchers.empty());
    world.DestroyBuilding(hut.GetPos(), 0);
    BOOST_TEST(population().GetDwellings().size() == 1u);
    RTTR_SKIP_GFS(3 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumSettlers() == 8u);
    BOOST_TEST(population().GetNumHomeless() == 0u);
    BOOST_TEST(home(hq()).GetNumResidents() == 8u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(FarWaresComeToTheWarehouseOfTheHousehold, PopulationFixture)
{
    // Testspiele 2026-12-29: Siedler erfroren, obwohl Brennholz im Lager lag, nur in einem weiter als maxDistance. Das
    // Lager in ihrer Nähe bestellt es jetzt dort, wie für ein Gebäude (Regel 10 des Transports)
    std::string lua = makeLua() + "rttr:SetTransport{ maxDistance = 20 }";
    const std::string noPorters = R"("Headquarters", porters = 0)";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = 2)");
    init(lua);
    addSettlers(6);
    auto& storehouse = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(16, 0));
    const MapPoint hutPos = world.MakeMapPoint(storehouse.GetPos() + Position(10, 0));
    BuildingFactory::CreateBuilding(world, HUT, hutPos, 0, Nation::Romans);
    this->BuildRoadForBlds(hutPos, storehouse.GetPos());
    auto& hut = *world.GetSpecObj<nobHouse>(hutPos);
    moveIn(hut, 6);
    addWares(GoodType::Bread, 40);
    addWares(GoodType::Water, 40);
    addWares(FIREWOOD, 40);
    BOOST_TEST(world.CalcDistance(hutPos, hqPos) > 20u);
    RTTR_SKIP_GFS(3 * GFS_10_MINUTES);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(fulfilment(hut, need) >= 90u);
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
    // Nicht mehr, als gebraucht wird: Das meiste bleibt, wo es ist
    BOOST_TEST(storehouse.GetNumRealWares(GoodType::Bread) <= 6u);
    BOOST_TEST(storehouse.GetNumRealWares(FIREWOOD) <= 6u);
    checkSettlers();

    // Umgekehrt: Wer im Hauptquartier wohnt, bekommt es aus dem anderen Lager
    for(const GoodType good : {GoodType::Bread, GoodType::Water, FIREWOOD})
    {
        const unsigned count = hq().GetNumRealWares(good);
        hq().TakeWares(good, count, WareUse::Lost);
        storehouse.AddToInventory(GoodCounts::make(good, count), true, WareSource::Added);
    }
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(fulfilment(hq(), need) >= 90u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(FetchersBringWaresAndEmptyBuckets, PopulationFixture)
{
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 20);
    addWares(GoodType::Water, 40);
    addWares(FIREWOOD, 20);
    RTTR_SKIP_GFS(5 * GFS_10_MINUTES);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(fulfilment(hut, need) == 100u);
    BOOST_TEST(home(hut).satisfaction == 100u);
    // 9 von 10 Eimern kommen leer zurück
    const unsigned used = 40u - hq().GetNumRealWares(GoodType::Water);
    BOOST_TEST(used >= 10u);
    BOOST_TEST(hq().GetNumRealWares(BUCKET) == used * 9u / 10u);
    // Zu weit weg: Er findet kein Lager in 100 Knoten nicht mehr, hier ist alles näher
    BOOST_TEST(population().GetNumFetchers(home(hut)) == 2u);
}

BOOST_FIXTURE_TEST_CASE(FetchersWalkOnlyOnRoads, PopulationFixture)
{
    // „Wenn er etwas von Gebäuden holt, dann läuft er immer auf Straßen“ (Nutzer 2026-12-29)
    init(makeLua());
    addWares(GoodType::Bread, 40);
    addWares(GoodType::Water, 40);
    addWares(FIREWOOD, 40);
    // Die Straße macht einen Umweg: 5 Knoten nach oben, 8 nach links, 5 nach unten, also rund 18 statt 8
    const MapPoint hutPos = world.MakeMapPoint(hqPos + Position(8, 0));
    BuildingFactory::CreateBuilding(world, HUT, hutPos, 0, Nation::Romans);
    auto& hut = *world.GetSpecObj<nobHouse>(hutPos);
    moveIn(hut, 8);
    // Ohne Straße bekommt das Haus nichts
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    BOOST_TEST(home(hut).fetchers.empty());
    BOOST_TEST(home(hut).needs[FOOD].incoming == 0u);
    BOOST_TEST(!population().GetStoreDistance(home(hut)).has_value());

    std::vector<Direction> road(6, Direction::NorthEast);
    road.insert(road.end(), 8, Direction::West);
    road.insert(road.end(), 6, Direction::SouthWest);
    const MapPoint flag = hut.GetFlagPos();
    this->BuildRoad(flag, false, road);
    BOOST_TEST_REQUIRE((world.GetPointRoad(flag, road.front()) == PointRoad::Normal));
    BOOST_TEST_REQUIRE(population().GetStoreDistance(home(hut)).has_value());
    // 20 auf der Straße, dazu 1 Schritt an jeder Tür
    BOOST_TEST(*population().GetStoreDistance(home(hut)) == 22u);

    unsigned numSteps = 0;
    for(unsigned gf = 0; gf < GFS_10_MINUTES; gf += 5)
    {
        RTTR_SKIP_GFS(5);
        for(const nofVillager* fetcher : home(hut).fetchers)
        {
            ++numSteps;
            BOOST_TEST_REQUIRE(fetcher->IsOnRoads());
            const MapPoint pos = fetcher->GetPos();
            const bool isBuilding = pos == hutPos || pos == hqPos;
            BOOST_TEST_REQUIRE((isBuilding || world.IsOnRoad(pos)));
        }
    }
    BOOST_TEST(numSteps > 50u);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(home(hut).needs[need].stock > 0u);
    BOOST_TEST(hq().GetNumRealWares(BUCKET) > 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(FetchersUseTheNearestStoreByRoad, PopulationFixture)
{
    init(makeLua());
    addWares(GoodType::Bread, 10);
    // Das Storehouse liegt 4 Knoten neben dem Haus, seine Straße führt aber erst zum Hauptquartier
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    const MapPoint storePos = world.MakeMapPoint(hqPos + Position(14, 0));
    BuildingFactory::CreateBuilding(world, BuildingType::Storehouse, storePos, 0, Nation::Romans);
    auto& store = *world.GetSpecObj<nobBaseWarehouse>(storePos);
    std::vector<Direction> road(5, Direction::SouthWest);
    road.insert(road.end(), 9, Direction::West);
    road.insert(road.end(), 5, Direction::NorthWest);
    this->BuildRoad(store.GetFlagPos(), false, road);
    BOOST_TEST_REQUIRE((world.GetPointRoad(store.GetFlagPos(), road.front()) == PointRoad::Normal));
    store.AddToInventory(GoodCounts::make(GoodType::Bread, 10), true, WareSource::Added);
    moveIn(hut, 8);
    RTTR_EXEC_TILL(GFS_10_MINUTES, !home(hut).fetchers.empty());
    BOOST_TEST(hq().GetNumRealWares(GoodType::Bread) < 10u);
    BOOST_TEST(store.GetNumRealWares(GoodType::Bread) == 10u);
}

BOOST_FIXTURE_TEST_CASE(FetchersLoseTheirRoad, PopulationFixture)
{
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(12, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 40);
    const auto getBread = [&]() { return hq().GetNumRealWares(GoodType::Bread); };
    // Auf dem Hinweg wird die Straße abgerissen: Das Brot bleibt im Lager, er geht querfeldein heim und holt nichts
    // mehr
    RTTR_EXEC_TILL(GFS_10_MINUTES, !home(hut).fetchers.empty());
    BOOST_TEST_REQUIRE(getBread() < 40u);
    RTTR_SKIP_GFS(100);
    BOOST_TEST_REQUIRE(home(hut).fetchers.size() == 1u);
    BOOST_TEST_REQUIRE(home(hut).fetchers.front()->GetCurrentRoad());
    const unsigned settlers = population().GetNumSettlers();
    for(const Direction dir :
        {Direction::West, Direction::East, Direction::SouthWest, Direction::SouthEast, Direction::NorthEast})
        hut.GetFlag()->DestroyRoad(dir);
    RTTR_SKIP_GFS(40);
    BOOST_TEST(getBread() == 40u);
    for(const nofVillager* fetcher : home(hut).fetchers)
        BOOST_TEST(!fetcher->IsOnRoads());
    RTTR_SKIP_GFS(600);
    BOOST_TEST(home(hut).fetchers.empty());
    BOOST_TEST(home(hut).needs[FOOD].incoming == 0u);
    BOOST_TEST(home(hut).needs[FOOD].stock < civ::Population::UNIT);
    BOOST_TEST(population().GetNumSettlers() == settlers);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(FetchersSurviveChangingRoads, PopulationFixture)
{
    // Straßen verschwinden und entstehen zufällig, auch beim Speichern und Laden: Nie geht jemand verloren oder kommt
    // dazu
    init(makeLua());
    std::vector<MapPoint> huts;
    for(const Position offset : {Position(8, 0), Position(-8, 0), Position(0, 8), Position(8, 8)})
    {
        auto& hut = place<nobHouse>(HUT, offset);
        moveIn(hut, 8);
        huts.push_back(hut.GetPos());
    }
    addWares(GoodType::Bread, 400);
    addWares(GoodType::Water, 400);
    addWares(FIREWOOD, 400);
    unsigned random = 7, numBroken = 0;
    const auto next = [&](const unsigned max) {
        random = random * 1103515245u + 12345u;
        return (random >> 16) % max;
    };
    const unsigned settlers = population().GetNumSettlers();
    for(unsigned i = 0; i < 400; ++i)
    {
        RTTR_SKIP_GFS(20 + next(60));
        const MapPoint hutPos = huts[next(static_cast<unsigned>(huts.size()))];
        const MapPoint flag = world.GetNeighbour(hutPos, Direction::SouthEast);
        const auto* flagObj = world.GetSpecObj<noFlag>(flag);
        BOOST_TEST_REQUIRE(flagObj);
        bool hasRoad = false;
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            if(dir != Direction::NorthWest && flagObj->GetRoute(dir) && next(3) == 0)
            {
                world.GetSpecObj<noFlag>(flag)->DestroyRoad(dir);
                ++numBroken;
            } else if(dir != Direction::NorthWest && flagObj->GetRoute(dir))
                hasRoad = true;
        }
        if(!hasRoad && next(2) == 0)
        {
            const std::vector<Direction> way = FindPathForRoad(world, flag, hq().GetFlagPos(), false);
            if(!way.empty())
                this->BuildRoad(flag, false, way);
        }
        BOOST_TEST_REQUIRE(population().CheckConsistency() == "");
        if(i % 40 == 39)
            saveAndLoad();
    }
    BOOST_TEST(numBroken > 20u);
    BOOST_TEST(population().GetNumSettlers() + population().GetNumDead(FOOD) + population().GetNumDead(WATER)
                 + population().GetNumDead(WARMTH)
               == settlers + population().GetNumBorn());
}

BOOST_FIXTURE_TEST_CASE(OwnProductsStayAtHome, PopulationFixture)
{
    // Der Baker macht Bread und wohnt in der Backstube. Es gibt kein Lager in der Nähe mit Bread
    init(makeLua() + R"(rttr:AddWorkshop{ name = "Bakehouse", title = "Bakehouse", size = "small",
    cost = { Boards = 1 }, look = "Bakery", worker = { title = "Baker", look = "Baker" }, porters = 0,
    dwelling = { beds = 2, estate = "Folk" }, outputs = { "Bread" }, waitTime = 11000, workTime = 200 })");
    addWares(GoodType::Water, 10);
    addWares(FIREWOOD, 10);
    addSettlers(1);
    auto& bakehouse = place(getCustomBuilding(4), Position(6, 0));
    RTTR_EXEC_TILL(1200, bakehouse.HasWorker());
    RTTR_SKIP_GFS(40 * GFS_PER_MINUTE);
    BOOST_TEST(home(bakehouse).needs[FOOD].stock < civ::Population::UNIT / 4);
    BOOST_TEST(player().GetEconomyStatistics().GetTotalUsed(GoodType::Bread, WareUse::Household) == 0u);
    RTTR_SKIP_GFS(14 * GFS_PER_MINUTE);
    // Kurz bevor sein Vorrat zu Ende geht, behält er 1 Bread
    BOOST_TEST(home(bakehouse).needs[FOOD].stock > civ::Population::UNIT / 2);
    BOOST_TEST(player().GetEconomyStatistics().GetTotalUsed(GoodType::Bread, WareUse::Household) == 1u);
    BOOST_TEST(bakehouse.GetFlag()->GetNumWares() > 0u);
}

BOOST_FIXTURE_TEST_CASE(SettlersDrinkAtALake, PopulationFixture)
{
    init(makeLua());
    makeLake(Position(16, 4));
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 20);
    addWares(FIREWOOD, 20);
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST_REQUIRE(population().GetWaterDistance(home(hut)).has_value());
    BOOST_TEST(*population().GetWaterDistance(home(hut)) <= 9u);
    BOOST_TEST(fulfilment(hut, WATER) == 100u);
    BOOST_TEST(fulfilment(hut, FOOD) == 100u);
    // Was sie am Ufer trinken, muss kein Brunnen liefern
    for(const civ::Population::Demand& demand : population().GetDemand())
        BOOST_TEST(demand.need != static_cast<unsigned>(WATER));
}

BOOST_FIXTURE_TEST_CASE(SoldiersNeedPlaces, PopulationFixture)
{
    init(makeLua());
    addSettlers(30);
    addWares(GoodType::Sword, 20);
    addWares(GoodType::ShieldRomans, 20);
    addWares(GoodType::Beer, 20);
    addWares(GoodType::Bread, 50);
    addWares(GoodType::Water, 50);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 10), true);
    const unsigned soldiers = population().GetNumSoldiers();
    BOOST_TEST(soldiers >= 10u);
    RTTR_SKIP_GFS(2000);
    // Das Hauptquartier hat so viele Plätze wie Soldaten zu Beginn: Niemand wird Soldat
    BOOST_TEST(population().GetNumSoldierPlaces() == soldiers);
    BOOST_TEST(population().GetNumSoldiers() == soldiers);
    // Ein besetztes Militärgebäude bringt Plätze
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(8, 0));
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    BOOST_TEST(population().GetNumSoldierPlaces() == soldiers + 2u);
    RTTR_SKIP_GFS(4000);
    BOOST_TEST(population().GetNumSoldiers() == soldiers + 2u);
    BOOST_TEST(population().GetNumSettlers() == 28u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(RecruitsWalkFromTheirHomes, PopulationFixture)
{
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 50);
    addWares(GoodType::Water, 50);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 10), true);
    step();
    addWares(GoodType::Sword, 1);
    addWares(GoodType::ShieldRomans, 1);
    addWares(GoodType::Beer, 1);
    const unsigned soldiers = population().GetNumSoldiers();
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(-8, 0));
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    RTTR_SKIP_GFS(4000);
    BOOST_TEST(population().GetNumSoldiers() == soldiers + 1u);
    BOOST_TEST(population().GetNumSettlers() == 7u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SomebodyGivesUpHisJob, PopulationFixture)
{
    init(makeLua());
    // Nur Bauarbeiter da: Einer legt seinen Hammer ins Lager und wird Arbeiter. Dabei fragt das Lager nach dem Hammer,
    // während der Spieler noch Arbeiter verteilt (Absturz am 26.12.)
    addSettlers(4, Job::Builder);
    BOOST_TEST(population().GetNumFree() == 1u);
    auto& shop = place(SHOP, Position(6, 0));
    auto& shop2 = place(SHOP, Position(-6, 0));
    step();
    RTTR_EXEC_TILL(1200, shop.HasWorker() && shop2.HasWorker());
    BOOST_TEST(player().GetInventory()[Job::Builder] == 2u);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 2u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(EstatesShareScarceWaresByTheirFactor, PopulationFixture)
{
    init(makeLua());
    // Zwei gleich große Stände mit Faktor 1,0 und 1,2, zusammen 160 Bewohner. Sie brauchen 32 Nahrung in 10 Minuten, es
    // gibt 26 (81 %)
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    auto& manor = place<nobHouse>(MANOR, Position(-8, 0));
    moveIn(hut, 80);
    moveIn(manor, 80);
    addWares(GoodType::Bread, 26);
    civ::updateDistribution(world, 0, true);
    const civ::InputDistribution& inputs = player().GetWareDistribution().GetInputs();
    BOOST_TEST_REQUIRE(inputs.IsActive());
    civ::Amount folk = 0, lords = 0;
    for(const civ::InputShare& share : inputs.GetShares())
    {
        if(!share.target.IsHousehold() || share.good != GoodType::Bread)
            continue;
        (share.target.sources == 0 ? folk : lords) += share.amount;
    }
    BOOST_TEST(folk + lords > 2500);
    // Verhältnis rund 1,2
    BOOST_TEST(lords * 100 / std::max<civ::Amount>(1, folk) >= 112);
    BOOST_TEST(lords * 100 / std::max<civ::Amount>(1, folk) <= 128);
    // Der Bedarf steht auch in der Prognose: Bread ist knapp
    BOOST_TEST(player().GetWareDistribution().GetWorths().GetScarcity(GoodType::Bread) > civ::SCARCITY_UNIT);
}

BOOST_FIXTURE_TEST_CASE(HungryHousesShareTheFood, PopulationFixture)
{
    init(makeLua());
    addSettlers(8);
    std::vector<const nobHouse*> huts;
    for(const Position offset : {Position(8, 0), Position(-8, 0), Position(0, 8), Position(8, 8), Position(-8, 8)})
    {
        huts.push_back(&place<nobHouse>(HUT, offset));
        moveIn(const_cast<nobHouse&>(*huts.back()), 8);
    }
    addWares(GoodType::Water, 200);
    addWares(FIREWOOD, 100);
    // 48 Siedler brauchen 9,6 Nahrung in 10 Minuten, es kommen 7: Alle bekommen etwa gleich viel, niemand stirbt
    for(unsigned i = 0; i < 42; ++i)
    {
        RTTR_SKIP_GFS(GFS_10_MINUTES / 7);
        addWares(GoodType::Bread, 1);
    }
    for(const nobHouse* hut : huts)
    {
        BOOST_TEST(fulfilment(*hut, FOOD) >= 50u);
        BOOST_TEST_MESSAGE("Hut " << fulfilment(*hut, FOOD));
    }
    BOOST_TEST_MESSAGE("HQ " << fulfilment(hq(), FOOD));
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
    BOOST_TEST(population().GetNumBorn() == 0u);
}

BOOST_FIXTURE_TEST_CASE(HouseholdsGetTheShareSetByHand, PopulationFixture)
{
    init(makeLua());
    addSettlers(40);
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    moveIn(hut, 20);
    addWares(GoodType::Water, 400);
    addWares(FIREWOOD, 200);
    addWares(GoodType::Bread, 200);
    // 60 Siedler brauchen 12 in 10 Minuten. Mit 4 % von rund 200 bekommen sie 8
    player().GetWareDistribution().GetInputs().SetManualPercent(GoodType::Bread, civ::InputTarget::HOUSEHOLDS, 4);
    civ::runDistributions(world, 0);
    for(unsigned gf = 0; gf < 3 * GFS_10_MINUTES; gf += civ::DISTRIBUTION_INTERVAL)
    {
        RTTR_SKIP_GFS(civ::DISTRIBUTION_INTERVAL);
        civ::runDistributions(world, gf);
    }
    BOOST_TEST(*population().GetFulfilment(FOOD, std::nullopt) >= 50u);
    BOOST_TEST(*population().GetFulfilment(FOOD, std::nullopt) <= 75u);
}

BOOST_FIXTURE_TEST_CASE(PopulationIsSaved, PopulationFixture)
{
    init(makeLua("0.25"));
    makeLake(Position(16, 4));
    addSettlers(20);
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 8);
    place(SHOP, Position(-6, 0));
    place(COTTAGE, Position(0, 6));
    addWares(GoodType::Bread, 40);
    addWares(FIREWOOD, 20);
    RTTR_SKIP_GFS(3 * GFS_PER_MINUTE + 37);
    checkSettlers();
    // Mit Abholern unterwegs
    while(home(hut).fetchers.empty())
        RTTR_SKIP_GFS(5);
    const unsigned settlers = population().GetNumSettlers(), beds = population().GetNumBeds();
    const unsigned atHome = home(hut).needs[FOOD].stock, satisfaction = home(hut).satisfaction;
    const MapPoint hutPos = hut.GetPos();
    const auto numFetchers = home(hut).fetchers.size();
    saveAndLoad();
    const auto& loadedHut = *world.GetSpecObj<nobHouse>(hutPos);
    BOOST_TEST(population().GetNumSettlers() == settlers);
    BOOST_TEST(population().GetNumBeds() == beds);
    BOOST_TEST(home(loadedHut).needs[FOOD].stock == atHome);
    BOOST_TEST(home(loadedHut).satisfaction == satisfaction);
    BOOST_TEST(home(loadedHut).fetchers.size() == numFetchers);
    BOOST_TEST(player().GetBuildingRegister().GetHouses().size() == 1u);
    checkSettlers();
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumSettlers() > settlers);
    checkSettlers();
}

BOOST_AUTO_TEST_SUITE_END()

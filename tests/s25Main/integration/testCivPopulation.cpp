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
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobHouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/InputDistribution.h"
#include "civ/NodeInfo.h"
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
#include "ingameWindows/dwellingRows.h"
#include "lua/GameDataLoader.h"
#include "pathfinding/FindPathForRoad.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/SeaWorldWithGCExecution.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingProperties.h"
#include "gameData/SettingTypeConv.h"
#include "gameData/ShieldConsts.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <set>
#include <string>
#include <tuple>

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
/// für die Oberschicht (Faktor 1.2, darf keine Handarbeit). growth: neue Siedler je Bewohner in 10 Minuten bei voller
/// Nahrung. coldBelow: Unter dieser Temperatur tötet Kälte. commonEffects: Effekte für alle Behausungen, zum Beispiel
/// Arbeitslose
std::string makeLua(const std::string& growth = "0.01", const std::string& coldBelow = "33",
                    const std::string& commonEffects = "")
{
    return R"(
rttr:SetWare{ Bread = { kind = { "Food" } } }
rttr:AddWare{ name = "Firewood", title = "Firewood", kind = "Warmth", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Coat", title = "Coat", kind = { { "Warmth", gives = 0.5 } }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Bucket", title = "Bucket", look = "Water", transport = "Water" }
rttr:AddEffect{ name = "popgrowth", title = "Growth", kind = "population" }
rttr:AddEffect{ name = "consumption", title = "Consumption", kind = "consumption" }
rttr:AddEffect{ name = "slots", title = "Kinds", kind = "slots" }
rttr:AddEffect{ name = "workspeed", title = "Work speed", kind = "workSpeed" }
rttr:AddEffect{ name = "mood", title = "Mood", kind = "satisfaction" }
rttr:AddEffect{ name = "unemployment", title = "Unemployment", kind = "growthBrake" }
rttr:AddEffect{ name = "nohousing", title = "No housing", kind = "growthBrake" }
rttr:AddNeed{ name = "Food", wares = { "Food" }, amount = 0.2, weight = 3, deathText = "died of hunger",
    effects = { popgrowth = { fulfilment = { [0] = 0.75, [50] = 1, [100] = 1 + )"
           + growth + R"( } } } }
rttr:AddNeed{ name = "Water", wares = { "Water" }, amount = 0.25, weight = 2, drink = 0.25,
    returns = { ware = "Bucket", amount = 0.9 }, deathText = "died of thirst",
    effects = { popgrowth = { fulfilment = { [0] = 0.5, [50] = 1 } } } }
rttr:AddNeed{ name = "Warmth", wares = { "Warmth" }, amount = 0.1, weight = 1, deathText = "froze to death",
    effects = { popgrowth = { fulfilment = { [0] = 0.5, [50] = 1 }, strength = { temperature = { [0] = 1, [)"
           + coldBelow + R"(] = 0 } } }, consumption = { temperature = { [0] = 3, [30] = 1 } } } }
rttr:AddEstate{ name = "Folk", rank = "lower", needs = { "Food", "Water", "Warmth" }, jobs = "all" }
rttr:AddEstate{ name = "Lords", rank = "upper", share = 1.2, needs = { "Food", "Water", "Warmth" }, jobs = { "Arms", "Learning" } }
rttr:SetPopulation{ urgency = 3, workMinutes = 10, restTime = 60, maxErrands = 3, fetchDistance = 40,
    homeMinutes = 5, drinkTime = 5, start = { verylow = 30, low = 40, normal = 50, alot = 70 },
    effects = { workspeed = { satisfaction = { [0] = 0.75, [100] = 1.25 } }, )"
           + commonEffects + R"( } }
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

/// Das Hauptquartier gehört zu einem anderen Stand: Bei der Verteilung der Betten zieht niemand vom Volk dorthin
std::string withoutBedsInHq(std::string lua)
{
    const std::string estate = R"("Headquarters", porters = 0, dwelling = { estate = "Folk" })";
    return lua.replace(lua.find(estate), estate.size(),
                       R"("Headquarters", porters = 0, dwelling = { estate = "Lords" })");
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
    /// Der Regler der Rekrutierung steht auf 0
    void stopRecruiting()
    {
        MilitarySettings settings;
        for(unsigned i = 0; i < settings.size(); ++i)
            settings[i] = i == 0 ? uint8_t(0) : player().GetMilitarySetting(i);
        this->ChangeMilitary(settings);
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
        // Baustellen und Gebäude räumen dabei noch Figuren weg
        this->em.Clear();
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
    BOOST_TEST(food.deathText == "died of hunger");
    BOOST_TEST(food.GetPopulationFactor(0) == 750);
    BOOST_TEST(food.GetPopulationFactor(25) == 875);
    BOOST_TEST(food.GetPopulationFactor(50) == 1000);
    BOOST_TEST(food.GetPopulationFactor(100) == 1010);
    BOOST_TEST(food.MakesGrowth());
    BOOST_TEST(food.IsDeadly());
    BOOST_TEST(food.GetGives(GoodType::Bread) == 100u);
    BOOST_TEST(food.GetGives(FIREWOOD) == 0u);
    const civ::Need& warmth = content.GetNeeds()[WARMTH];
    BOOST_TEST(warmth.GetGives(FIREWOOD) == 100u);
    BOOST_TEST(warmth.GetGives(COAT) == 50u);
    BOOST_TEST(warmth.GetSlots(COAT) == 1000);
    // Unter 30 Grad steigt der Bedarf bis auf das Dreifache
    MeasureValues values = civ::makeGoodMeasures();
    const auto at = [&](const int temperature) {
        values[Measure::Temperature] = temperature;
        return values;
    };
    BOOST_TEST(warmth.GetAmountAt(at(30)) == 1000u);
    BOOST_TEST(warmth.GetAmountAt(at(15)) == 2000u);
    BOOST_TEST(warmth.GetAmountAt(at(0)) == 3000u);
    // Kälte tötet, aber nur, wo es kalt ist: ganz ohne Wärme bei 0 Grad 0,5, bei 11 Grad (Stärke 2/3) 0,667, ab 33 Grad
    // 1
    values[Measure::Fulfilment] = 0;
    BOOST_TEST(warmth.IsDeadly());
    BOOST_TEST(!warmth.MakesGrowth());
    BOOST_TEST(civ::combineEffects(warmth.effects, EffectKind::Population, at(0)) == 500);
    BOOST_TEST(civ::combineEffects(warmth.effects, EffectKind::Population, at(11)) / 10 == 66);
    BOOST_TEST(civ::combineEffects(warmth.effects, EffectKind::Population, at(33)) == 1000);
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
    // Effekte: unbekannter Name, unbekannter Messwert, verbotener Wert, doppelter Name, unbekannte Art, keine Kurve
    const auto failsNeed = [&](const std::string& effects) {
        return fails(R"(rttr:AddNeed{ name = "Fun", wares = { "Food" }, amount = 1, effects = { )" + effects + " } }");
    };
    BOOST_TEST(!failsNeed("popgrowth = { fulfilment = { [0] = 1, [100] = 1.1 } }, slots = 2"));
    BOOST_TEST(failsNeed("growth = { fulfilment = { [0] = 1 } }"));
    BOOST_TEST(failsNeed("popgrowth = { hunger = { [0] = 1 } }"));
    BOOST_TEST(failsNeed("popgrowth = { fulfilment = { [0] = -1 } }"));
    BOOST_TEST(failsNeed("popgrowth = { }"));
    BOOST_TEST(failsNeed("popgrowth = { fulfilment = 1, strength = 1 }"));
    BOOST_TEST(fails(R"(rttr:AddEffect{ name = "slots", kind = "slots" })"));
    BOOST_TEST(fails(R"(rttr:AddEffect{ name = "ghosts", kind = "ghosts" })"));
    // Was es seit den Kurven nicht mehr gibt, nennt der Ladefehler
    BOOST_TEST(fails(R"(rttr:AddNeed{ name = "Fun", wares = { "Food" }, amount = 1, growthFrom = 90 })"));
    BOOST_TEST(fails(R"(rttr:AddNeed{ name = "Fun", wares = { { tags = "Food", gives = 0.5 } }, amount = 1 })"));
    // Werte an einem Tag, den kein Bedürfnis nutzt, und falsche Schreibweisen
    const auto failsKind = [&](const std::string& kind) {
        return fails(R"(rttr:AddWare{ name = "Fig", look = "Wood", transport = "Wood", kind = )" + kind + " }");
    };
    BOOST_TEST(!failsKind(R"({ "Sweet", { "Food", gives = 0.5, slots = 0.5 } })"));
    BOOST_TEST(failsKind(R"({ { "Fodo", gives = 0.5 } })"));
    BOOST_TEST(failsKind(R"({ "Food", gives = 0.5 })"));
    BOOST_TEST(failsKind(R"({ { "Food", "Sweet", gives = 0.5 } })"));
    BOOST_TEST(failsKind(R"({ { "Food", give = 0.5 } })"));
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
    BOOST_TEST(content.GetNeeds()[FOOD].GetSlots(GoodType::Meat) == 1000);
    BOOST_TEST(content.GetNeeds()[FOOD].GetGives(GoodType::Bread) == 100u);
    // Startwerte des Nutzers (31.12.2026)
    for(const auto& [need, percent, factor] : std::vector<std::tuple<unsigned, unsigned, int>>{
          {FOOD, 0, 750}, {FOOD, 50, 1000}, {FOOD, 100, 1250}, {WATER, 0, 500}, {WATER, 50, 1000}, {WATER, 100, 1000}})
        BOOST_TEST(content.GetNeeds()[need].GetPopulationFactor(percent) == factor);
    const civ::Need& warmth = content.GetNeeds()[WARMTH];
    MeasureValues cold = civ::makeGoodMeasures();
    cold[Measure::Temperature] = 0;
    BOOST_TEST(warmth.GetNeededSlots(cold) == 2000);
    cold[Measure::Temperature] = 17;
    BOOST_TEST(warmth.GetNeededSlots(cold) == 1000);
    // Skins ist das umbenannte eingebaute Fell der Kuh
    BOOST_TEST(warmth.GetGives(GoodType::Skins) == 500u);
    BOOST_TEST(warmth.satisfiers.size() == 16u);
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
    const uint32_t atHome = home(hq()).needs[FOOD].GetStock();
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
    init(makeLua("0", "33", "mood = { unemployed = { [10] = 0, [100] = -0.45 } }"));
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
    BOOST_TEST(population().GetSatisfactionPenalty() == 45u);
    BOOST_TEST(home(hq()).satisfaction == 55u);
    BOOST_TEST(fulfilment(hq(), FOOD) == 100u);
    // Es wird gespeichert
    saveAndLoad();
    BOOST_TEST(population().GetUnemployment() == 100u);
    // Bis zur Grenze nichts, darüber gleichmäßig. 40 % ohne Arbeit kosten 15 Punkte
    for(const auto& [unemployed, points] : std::vector<std::pair<int, int>>{{0, 0}, {10, 0}, {12, -1}, {40, -15}})
    {
        MeasureValues values = civ::makeGoodMeasures();
        values[Measure::Unemployed] = unemployed;
        BOOST_TEST(
          civ::combineEffects(civ::getActiveContent().GetPopulation()->effects, EffectKind::Satisfaction, values)
          == points);
    }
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
    std::string lua = makeLua();
    const std::string kind = R"(kind = "Warmth")";
    lua.replace(lua.find(kind), kind.size(), R"(kind = { "Warmth", { "Light", gives = 0.5 } })");
    init(lua + R"(rttr:AddNeed{ name = "Light", wares = { "Light" }, amount = 0.05 }
rttr:AddEstate{ name = "Readers", needs = { "Warmth", "Light" }, jobs = "all" }
rttr:AddWorkshop{ name = "Study", title = "Study", size = "small", cost = { Boards = 1 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Readers" } })");
    auto& study = place<nobHouse>(getCustomBuilding(4), Position(6, 0));
    moveIn(study, 4);
    const uint32_t warmth = home(study).needs[0].GetStock(), light = home(study).needs[1].GetStock();
    BOOST_TEST(warmth == civ::Population::UNIT);
    addWares(FIREWOOD, 1);
    // Der Vorrat reicht 25 Minuten. 5 Minuten vorher bringt der Abholer das Stück: 1 Wärme und 0,5 Licht
    const uint32_t usedPerStep = 4 * 1000;
    unsigned steps = 0;
    while(hq().GetNumRealWares(FIREWOOD) > 0 || !home(study).fetchers.empty())
    {
        step();
        BOOST_TEST_REQUIRE(++steps < 400u);
    }
    BOOST_TEST(home(study).needs[0].GetStock() + steps * usedPerStep == warmth + civ::Population::UNIT);
    BOOST_TEST(home(study).needs[1].GetStock() + steps * 4 * 500 == light + civ::Population::UNIT / 2);
}

BOOST_AUTO_TEST_CASE(HouseholdsChooseTheirSlots)
{
    using Choice = std::vector<unsigned>;
    // Beispiel des Konzepts: 2 Plätze nötig, Waren mit 1,5, 1 und 1: die beiden mit 1
    BOOST_TEST((civ::chooseSlotWares({1500, 1000, 1000}, 2000) == Choice{1, 2}));
    // 1,5 und 1 sind 2,5: Es geht nicht sparsamer
    BOOST_TEST((civ::chooseSlotWares({1500, 1000}, 2000) == Choice{0, 1}));
    // Zu wenig: alles
    BOOST_TEST((civ::chooseSlotWares({500}, 1000) == Choice{0}));
    BOOST_TEST((civ::chooseSlotWares({500, 1000}, 1000) == Choice{1}));
    BOOST_TEST(civ::chooseSlotWares({}, 1000).empty());
    // Mehr Waren, als es probiert
    BOOST_TEST(civ::chooseSlotWares(std::vector<int>(30, 100), 2000).size() == 30u);
}

BOOST_FIXTURE_TEST_CASE(EveryWareFillsOnlyItsOwnSlots, PopulationFixture)
{
    // Beispiel des Konzepts: 8 Bewohner brauchen 1,6 Nahrung in 10 Minuten. Fish und Meat bringen je 0,5 und füllen je
    // 0,5 Plätze, Bread bringt 1 und füllt 1
    const std::string raw = R"(
rttr:SetWare{ Fish = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
rttr:SetWare{ Meat = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
)";
    struct Case
    {
        std::vector<GoodType> wares;
        unsigned fulfilment;
        /// Verbrauchte Stück in 10 Minuten, in Zehnteln
        unsigned used;
    };
    for(const Case& test : std::vector<Case>{{{GoodType::Fish}, 50, 16},
                                             {{GoodType::Fish, GoodType::Meat}, 100, 32},
                                             {{GoodType::Bread}, 100, 16},
                                             {{GoodType::Bread, GoodType::Fish}, 100, 16}})
    {
        WorldFixture<CreateEmptyWorld, 1, 64, 40> dummy;
        PopulationFixture game;
        game.init(makeLua("0") + raw);
        game.addSettlers(8);
        game.addWares(FIREWOOD, 100);
        game.addWares(GoodType::Water, 100);
        for(const GoodType good : test.wares)
            game.addWares(good, 100);
        // Bis das Mitgebrachte weg ist
        RTTR_SKIP_GFS(0);
        for(unsigned i = 0; i < 2 * civ::Population::STEPS_PER_10_MINUTES; ++i)
            game.step();
        BOOST_TEST_INFO(test.wares.size() << " " << test.used);
        BOOST_TEST(game.fulfilment(game.hq(), FOOD) == test.fulfilment);
        BOOST_TEST(game.population().GetNumSettlers() == 8u);
        const auto getUsed = [&]() {
            uint64_t parts = 0;
            for(const GoodType good : test.wares)
            {
                const unsigned gives = civ::getActiveContent().GetNeeds()[FOOD].GetGives(good);
                const civ::NeedState::WareStock* stock = game.home(game.hq()).needs[FOOD].FindWare(good);
                parts += (100u - game.hq().GetNumRealWares(good)) * uint64_t(civ::Population::UNIT)
                         - (stock ? stock->stock * uint64_t(100) / gives : 0u);
            }
            return parts;
        };
        const uint64_t before = getUsed();
        for(unsigned i = 0; i < civ::Population::STEPS_PER_10_MINUTES; ++i)
            game.step();
        BOOST_TEST((getUsed() - before) * 10u / civ::Population::UNIT == test.used);
    }
}

BOOST_FIXTURE_TEST_CASE(ColdHomesNeedTwoKindsOfWarmth, PopulationFixture)
{
    // Wie bei Temperatur 10: 2 Plätze. Nur mit Firewood ist die Wärme zu 50 % erfüllt, mit Firewood und Coat ganz
    std::string lua = makeLua("0");
    const std::string consumption = "consumption = { temperature = { [0] = 3, [30] = 1 } }";
    lua.replace(lua.find(consumption), consumption.size(), consumption + ", slots = 2");
    init(lua);
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    RTTR_SKIP_GFS(3 * GFS_10_MINUTES);
    BOOST_TEST(fulfilment(hut, WARMTH) == 50u);
    BOOST_TEST(population().GetNumDead(WARMTH) == 0u);
    // Die Abholer bringen die zweite Ware, aber nicht noch mehr Firewood
    const unsigned firewood = hq().GetNumRealWares(FIREWOOD);
    addWares(COAT, 20);
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST(fulfilment(hut, WARMTH) == 100u);
    BOOST_TEST(hq().GetNumRealWares(COAT) < 20u);
    BOOST_TEST(hq().GetNumRealWares(FIREWOOD) + 2u >= firewood);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(ClimateDecidesWhatAHomeNeeds, PopulationFixture)
{
    std::string lua = makeLua("0");
    const std::string consumption = "consumption = { temperature = { [0] = 3, [30] = 1 } }";
    lua.replace(lua.find(consumption), consumption.size(),
                consumption + ", slots = { temperature = { [20] = 2, [21] = 1 } }");
    init(lua);
    // Links Temperatur 10, rechts 60
    libsiedler2::ArchivItem_Map map;
    auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
    header->setWidth(world.GetWidth());
    header->setHeight(world.GetHeight());
    map.init(std::move(header));
    const auto isCold = [this](const MapPoint pt) { return pt.x < hqPos.x; };
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        map.setMapDataAt(libsiedler2::MapLayer::Unknown7, pt.x, pt.y,
                         static_cast<uint8_t>(civ::CLIMATE_MARKER | (isCold(pt) ? 10u : 60u)));
        map.setMapDataAt(libsiedler2::MapLayer::Unknown9, pt.x, pt.y, 50);
        map.setMapDataAt(libsiedler2::MapLayer::Unknown10, pt.x, pt.y, 0);
    }
    auto climate = std::make_unique<civ::ClimateMap>();
    climate->Init(world, &map);
    world.SetClimate(std::move(climate));

    auto& coldHut = place<nobHouse>(HUT, Position(-8, 0));
    auto& warmHut = place<nobHouse>(HUT, Position(8, 0));
    BOOST_TEST_REQUIRE(isCold(coldHut.GetPos()));
    moveIn(coldHut, 4);
    moveIn(warmHut, 4);
    // 0,1 mal 2,33 und 2 Plätze gegen 0,1 und 1 Platz
    BOOST_TEST(population().GetAmountPerSettler(home(coldHut), WARMTH) == 2333u);
    BOOST_TEST(population().GetNeededSlots(home(coldHut), WARMTH) == 2000);
    BOOST_TEST(population().GetAmountPerSettler(home(warmHut), WARMTH) == 1000u);
    BOOST_TEST(population().GetNeededSlots(home(warmHut), WARMTH) == 1000);
    // Im Baumenü und am Mauszeiger
    BOOST_TEST(civ::describeLiving(world, coldHut.GetPos(), 0) == "Warmth x2.33 (2 slots, deadly without)");
    BOOST_TEST(civ::describeLiving(world, warmHut.GetPos(), 0).empty());
    // Ganz ohne Wärme sterben sie nur im kalten Haus
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    RTTR_SKIP_GFS(6 * GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDead(WARMTH) > 0u);
    BOOST_TEST(home(coldHut).GetNumResidents() < 4u);
    BOOST_TEST(home(warmHut).GetNumResidents() == 4u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(RawFoodGetsOnlyItsShare, PopulationFixture)
{
    // Fish füllt nur den halben Platz: Mehr als für die Hälfte des Bedarfs teilt ihm die Inputverteilung nicht zu, auch
    // wenn genug da ist. 100 Siedler brauchen 20 Einheiten in 10 Minuten, die Hälfte sind 10, also 20 Fish
    init(makeLua("0") + R"(
rttr:SetWare{ Fish = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
rttr:SetWare{ Meat = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
)");
    addSettlers(100);
    addWares(GoodType::Fish, 500);
    const auto getShare = [&](const GoodType good) {
        for(unsigned i = 0; i < 30; ++i)
            civ::updateDistribution(world, 0, true);
        civ::Amount amount = 0;
        for(const civ::InputShare& share : player().GetWareDistribution().GetInputs().GetShares())
            amount += share.target.IsHousehold() && share.good == good ? share.amount : 0;
        return amount;
    };
    const civ::Amount fish = getShare(GoodType::Fish);
    BOOST_TEST(fish >= 1900);
    BOOST_TEST(fish <= 2000);
    // Mit Meat dazu deckt jede ihre Hälfte
    addWares(GoodType::Meat, 500);
    BOOST_TEST(getShare(GoodType::Meat) >= 1900);
    BOOST_TEST(getShare(GoodType::Fish) >= 1900);
    // Gibt es auch Bread, reicht es allein: Zusammen bekommen sie nicht mehr als den ganzen Bedarf
    addWares(GoodType::Bread, 500);
    const civ::Amount units = getShare(GoodType::Bread) + (getShare(GoodType::Fish) + getShare(GoodType::Meat)) / 2;
    BOOST_TEST(units >= 1900);
    BOOST_TEST(units <= 2050);
}

BOOST_FIXTURE_TEST_CASE(OneRawFoodIsNoSurplusForTheOthers, PopulationFixture)
{
    // Testpartie 2026-12-30: 74 Meat im Lager, 13 Fisheries angehalten („Überschuss“), die Siedler hatten nur 50 %
    init(makeLua("0") + R"(
rttr:SetWare{ Fish = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
rttr:SetWare{ Meat = { kind = { { "Food", gives = 0.5, slots = 0.5 } } } }
)");
    addSettlers(100);
    addWares(GoodType::Meat, 500);
    const auto getScarcity = [&](const GoodType good) {
        for(unsigned i = 0; i < 2 * civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0, true);
        return player().GetWareDistribution().GetWorths().GetScarcity(good);
    };
    // Meat ist Überschuss, Fish fehlt
    BOOST_TEST(getScarcity(GoodType::Meat) < civ::SCARCITY_UNIT / 2);
    BOOST_TEST(getScarcity(GoodType::Fish) > civ::SCARCITY_UNIT * 2);
    const civ::WareDistribution& distribution = player().GetWareDistribution();
    BOOST_TEST(distribution.IsUnwanted(GoodType::Meat));
    BOOST_TEST(!distribution.IsUnwanted(GoodType::Fish));
    // Mit beiden fehlt nichts mehr, auch Bread nicht
    addWares(GoodType::Fish, 500);
    BOOST_TEST(getScarcity(GoodType::Fish) < civ::SCARCITY_UNIT / 2);
    BOOST_TEST(getScarcity(GoodType::Bread) < civ::SCARCITY_UNIT / 2);
    BOOST_TEST(distribution.IsUnwanted(GoodType::Fish));
}

BOOST_FIXTURE_TEST_CASE(FactorsAreMultiplied, PopulationFixture)
{
    // „Bei Nahrung mit Faktor 1.2 und Wärme 0.5 wäre dann halt Wachstum auf 0.6“ (Nutzer 2026-12-30)
    init(makeLua("0.2"));
    addSettlers(8);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    BOOST_TEST(population().GetPopulationFactor(home(hq())) == 1200);
    BOOST_TEST(population().GetGFsToNextSettler(home(hq())).has_value());
    // Ohne Wasser: Faktor 0,5
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST(fulfilment(hq(), WATER) == 0u);
    BOOST_TEST(population().GetPopulationFactor(home(hq())) == 600);
    BOOST_TEST(!population().GetGFsToNextSettler(home(hq())).has_value());
    BOOST_TEST(population().GetGFsToNextDeath(home(hq())).has_value());
    const auto parts = population().GetFactorParts(home(hq()));
    BOOST_TEST_REQUIRE(parts.size() == 2u);
    BOOST_TEST(parts[0].title == "Food");
    BOOST_TEST(parts[0].factor == 1200);
    BOOST_TEST(parts[1].title == "Water");
    BOOST_TEST(parts[1].factor == 500);
    // Sie verdursten, sie verhungern nicht
    BOOST_TEST(population().GetNumDead(WATER) > 0u);
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
}

BOOST_FIXTURE_TEST_CASE(UnemployedAndHomelessOnlySlowTheGrowth, PopulationFixture)
{
    // Beispiel des Nutzers (30.12.2026): 1,25, mit vollem Effekt der Arbeitslosen 1,2, dazu mit vollem Effekt „Kein
    // Wohnraum“ 1,16. Beide Effekte zählen immer
    const std::string brakes = R"(unemployment = { unemployed = { [0] = 1, [100] = 0.8 } },
        nohousing = { homeless = { [0] = 1, [100] = 0.8 } })";
    init(makeLua("0.25", "33", brakes));
    // 72 von 80 haben kein Bett: 90 %
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    moveIn(hut, 80);
    addWares(GoodType::Bread, 1000);
    addWares(GoodType::Water, 1000);
    addWares(FIREWOOD, 1000);
    step();
    BOOST_TEST(population().GetHomelessPercent() >= 85u);
    BOOST_TEST(population().GetHomelessPercent() <= 90u);
    // Bremse 1 - 0,2 * 0,9 = 0,82 für den Wohnraum, die Arbeitslosen zählen als Mittel von 10 Minuten noch kaum
    BOOST_TEST(population().GetPopulationFactor(home(hut)) > 1195);
    BOOST_TEST(population().GetPopulationFactor(home(hut)) < 1215);
    const auto& rules = *civ::getActiveContent().GetPopulation();
    MeasureValues values = civ::makeGoodMeasures();
    values[Measure::Unemployed] = 100;
    BOOST_TEST(civ::combineEffects(rules.effects, EffectKind::GrowthBrake, values) == 800);
    values[Measure::Homeless] = 100;
    BOOST_TEST(civ::combineEffects(rules.effects, EffectKind::GrowthBrake, values) == 640);
    // 0,25 * 0,64 = 0,16
}

BOOST_FIXTURE_TEST_CASE(LuxuryOnlyAddsSatisfaction, PopulationFixture)
{
    // F-248 „Luxus“ (Nutzer 2026-12-30): Er gibt Zufriedenheit dazu, sein Fehlen zieht nichts ab
    std::string lua = makeLua("0");
    const std::string needs = R"(needs = { "Food", "Water", "Warmth")";
    lua.insert(lua.find(needs) + needs.size(), R"(, "Jewelry")");
    init(lua + R"(
rttr:AddWare{ name = "Ring", title = "Ring", kind = "Jewelry", look = "Gold", transport = "Gold" }
rttr:AddEffect{ name = "luxury", title = "Luxury", kind = "satisfaction", bonus = 15 }
rttr:AddNeed{ name = "Jewelry", wares = { "Jewelry" }, amount = 0.1, weight = 0,
    effects = { luxury = { fulfilment = { [0] = 0, [100] = 1 } } } }
)");
    const GoodType ring = getCustomGood(3);
    addSettlers(8);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    // Ohne Wasser: (300 + 100) / 6 = 67 %. Schmuck fehlt nach dem Mitgebrachten
    RTTR_SKIP_GFS(3 * GFS_10_MINUTES);
    const unsigned settlers = population().GetNumSettlers();
    BOOST_TEST_REQUIRE(settlers > 0u);
    BOOST_TEST(home(hq()).satisfaction == 67u);
    addWares(ring, 100);
    RTTR_SKIP_GFS(GFS_10_MINUTES + GFS_PER_MINUTE);
    BOOST_TEST_REQUIRE(population().GetNumSettlers() > 0u);
    BOOST_TEST(home(hq()).satisfaction == 82u);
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
    // Nur das 1 Mitgebrachte zu Hause: Es reicht 2,5 Minuten. Danach sinkt die Erfüllung, ab 7,5 Minuten liegt sie
    // unter 50 % und der Faktor unter 1. Ganz ohne ist er 0,75: 5 von 20 in 10 Minuten
    RTTR_SKIP_GFS(7 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) == 0u);
    BOOST_TEST(population().GetNumSettlers() == 20u);
    RTTR_SKIP_GFS(6 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(FOOD) == 1u);
    BOOST_TEST(population().GetNumSettlers() == 19u);
    checkSettlers();
    const PostBox& box = world.GetPostMgr().AddPostBox(0);
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDead(FOOD) >= 5u);
    BOOST_TEST(population().GetNumDead(FOOD) <= 6u);
    BOOST_TEST_REQUIRE(box.GetNumMsgs() > 0u);
    BOOST_TEST(box.GetMsg(0)->GetText().find("died of hunger") != std::string::npos);
    // Mit Nahrung hört es auf
    addWares(GoodType::Bread, 50);
    RTTR_SKIP_GFS(5 * GFS_PER_MINUTE);
    const unsigned dead = population().GetNumDead(FOOD);
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDead(FOOD) == dead);
    BOOST_TEST(population().GetNumDead(WATER) == 0u);
    // Kälte tötet nur unter 33 Grad, die Karte ohne Klima hat 50
    BOOST_TEST(fulfilment(hq(), WARMTH) == 0u);
    BOOST_TEST(population().GetNumDead(WARMTH) == 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SomeFoodKeepsThemAliveLonger, PopulationFixture)
{
    init(makeLua());
    addSettlers(20);
    addWares(GoodType::Water, 100);
    // 20 Siedler essen 4 in 10 Minuten. 1 Bread alle 10 Minuten ist ein Viertel: Der Faktor ist rund 0,875 statt 0,75,
    // es sterben halb so viele
    for(unsigned i = 0; i < 4; ++i)
    {
        RTTR_SKIP_GFS(GFS_10_MINUTES);
        addWares(GoodType::Bread, 1);
    }
    BOOST_TEST(population().GetNumDead(FOOD) >= 4u);
    BOOST_TEST(population().GetNumDead(FOOD) <= 8u);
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
    // Kälte tötet hier unter 100 Grad, die Karte hat 50: halbe Stärke, ganz ohne Wärme Faktor 0,75
    init(makeLua("0.01", "100"));
    addSettlers(8);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    // 1 Eimer reicht 5 Minuten, nach 10 liegt die Erfüllung bei 50 %, dann sinkt sie. Ganz ohne sterben 4 von 8 in 10
    // Minuten
    RTTR_SKIP_GFS(10 * GFS_PER_MINUTE);
    BOOST_TEST(population().GetNumDead(WATER) == 0u);
    RTTR_SKIP_GFS(6 * GFS_PER_MINUTE);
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
    init(withoutBedsInHq(makeLua()));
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
    // Testspiele 2026-12-29: Siedler erfroren, obwohl Brennholz im Lager lag, nur in einem weiter als fetchDistance.
    // Das Lager in ihrer Nähe bestellt es jetzt dort, wie für ein Gebäude (Regel 10 des Transports)
    std::string lua = makeLua();
    const std::string distance = "fetchDistance = 40";
    lua.replace(lua.find(distance), distance.size(), "fetchDistance = 20");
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
    // Höchstens die Hälfte der Bewohner ohne Arbeit ist unterwegs
    BOOST_TEST(population().GetMaxFetchers(home(hut)) == 4u);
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
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() == 0u);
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
        BOOST_TEST(home(hut).needs[need].GetStock() > 0u);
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
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() == 0u);
    BOOST_TEST(home(hut).needs[FOOD].GetStock() < civ::Population::UNIT);
    BOOST_TEST(population().GetNumSettlers() == settlers);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(HouseholdsFetchFromFlags, PopulationFixture)
{
    // F-269 „Volles Lager“ (Nutzer 2026-12-30: Ja): Liegt das Brot ohne Besitzer an einer Fahne, holen die Bewohner es
    // dort
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 4);
    noFlag& flag = *hq().GetFlag();
    for(unsigned i = 0; i < 3; ++i)
    {
        auto bread = std::make_unique<Ware>(GoodType::Bread, nullptr, &flag);
        bread->WaitAtFlag(&flag);
        player().IncreaseInventoryWare(GoodType::Bread, 1, WareSource::Added);
        flag.AddWare(std::move(bread));
    }
    RTTR_EXEC_TILL(GFS_10_MINUTES, !home(hut).fetchers.empty());
    // Vorgemerkt: Niemand sonst nimmt es, es liegt noch dort
    BOOST_TEST(flag.GetNumWares() == 3u);
    BOOST_TEST(helpers::contains_if(flag.GetWares(), [](const auto& ware) { return ware->IsForHome(); }));
    saveAndLoad();
    const noFlag& loadedFlag = *hq().GetFlag();
    const MapPoint hutPos = world.MakeMapPoint(hqPos + Position(10, 0));
    const nobHouse& loadedHut = *world.GetSpecObj<nobHouse>(hutPos);
    RTTR_EXEC_TILL(1000, home(loadedHut).fetchers.empty());
    BOOST_TEST(loadedFlag.GetNumWares() < 3u);
    BOOST_TEST(player().GetInventory()[GoodType::Bread] == loadedFlag.GetNumWares());
    BOOST_TEST(home(loadedHut).needs[FOOD].GetStock() > civ::Population::UNIT);
    BOOST_TEST(home(loadedHut).needs[FOOD].GetIncoming() == 0u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(EverybodyGetsAboutTheSame, PopulationFixture)
{
    // Testpartie 2026-12-30: 77 Häuser hatten 100 % Nahrung, das Hauptquartier 7 %, denn sie nahmen alles schon von den
    // Fahnen. Jetzt lassen satte Haushalte die Waren den anderen, und auch die Bewohner des Hauptquartiers gehen los
    init(makeLua());
    addSettlers(4);
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 4);
    const auto setFulfilment = [&](const noBaseBuilding& building, const unsigned percent) {
        auto& need = const_cast<civ::NeedState&>(home(building).needs[FOOD]);
        need.wares.clear();
        need.needed.fill(100000);
        need.used.fill(percent * 1000);
    };
    // Im Mittel 60 %: Über 80 % holt niemand mehr
    setFulfilment(hq(), 35);
    setFulfilment(hut, 85);
    noFlag& flag = *hq().GetFlag();
    auto bread = std::make_unique<Ware>(GoodType::Bread, nullptr, &flag);
    bread->WaitAtFlag(&flag);
    player().IncreaseInventoryWare(GoodType::Bread, 1, WareSource::Added);
    flag.AddWare(std::move(bread));
    step();
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() == 0u);
    RTTR_EXEC_TILL(1000, home(hq()).needs[FOOD].GetStock() > 0u);

    // Bis 20 Prozentpunkte über dem Mittel holt jeder
    setFulfilment(hq(), 62);
    setFulfilment(hut, 98);
    addWares(GoodType::Bread, 40);
    step();
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() > 0u);
    RTTR_EXEC_TILL(1000, home(hut).fetchers.empty());

    // Sind beide etwa gleich hungrig, holt jeder
    setFulfilment(hq(), 45);
    setFulfilment(hut, 55);
    addWares(GoodType::Bread, 40);
    step();
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() > 0u);

    // Ein Haus, das gar nichts bekommt, drückt das Mittel nicht: Die anderen essen weiter
    setFulfilment(hq(), 0);
    setFulfilment(hut, 100);
    step();
    BOOST_TEST(home(hut).needs[FOOD].GetIncoming() > 0u);
}

namespace {
/// Nahrung eines Haushalts: Erfüllung der letzten 10 Minuten in Prozent, und für so viele Minuten reicht sein Vorrat
void setFood(const civ::Dwelling& dwelling, const unsigned percent, const unsigned minutes = 0)
{
    auto& need = const_cast<civ::NeedState&>(dwelling.needs[FOOD]);
    need.wares.clear();
    if(minutes > 0)
    {
        const uint64_t perMinute =
          dwelling.GetConsumers() * need.amount * civ::Population::STEPS_PER_10_MINUTES / 1000u;
        need.wares.push_back({GoodType::Nothing, static_cast<uint32_t>(perMinute * minutes), 0});
    }
    need.needed.fill(100000);
    need.used.fill(percent * 1000);
}
} // namespace

BOOST_FIXTURE_TEST_CASE(HousesInNeedGetTheirShare, PopulationFixture)
{
    // Testpartie 2026-12-30: In Häusern, deren Bewohner alle Arbeit haben, starben Siedler, obwohl das Bedürfnis im
    // Mittel zu 90 % erfüllt war. Sie holen nur in ihrer Pause, und bis dahin war alles weg. Jetzt bleibt liegen, was
    // schlechter Versorgten fehlt
    init(withoutBedsInHq(makeLua()));
    auto& poor = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(poor, 1);
    auto& shop = place(SHOP, Position(-10, 6));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    auto& rich = place<nobHouse>(HUT, Position(10, 0));
    moveIn(rich, 4);
    const auto isFetching = [&]() { return home(rich).needs[FOOD].GetIncoming() > 0u; };
    setFood(home(poor), 0);
    setFood(home(rich), 100);
    addWares(GoodType::Bread, 1);
    step();
    BOOST_TEST(!isFetching());
    // Auch von der Fahne nicht, solange das Lager das Brot für die anderen noch nicht hat
    hq().TakeWares(GoodType::Bread, 1, WareUse::Lost);
    noFlag& flag = *rich.GetFlag();
    auto bread = std::make_unique<Ware>(GoodType::Bread, nullptr, &flag);
    bread->WaitAtFlag(&flag);
    player().IncreaseInventoryWare(GoodType::Bread, 1, WareSource::Added);
    flag.AddWare(std::move(bread));
    // Auch wer selbst wenig hat, wartet: Bis 2027-01-01 galt das erst ab 75 %. Unter 75 % holten Bewohner ohne Arbeit
    // alles weg, und wer arbeitete, verhungerte
    for(const unsigned percent : {100u, 60u, 20u})
    {
        setFood(home(poor), 0);
        setFood(home(rich), percent);
        step();
        BOOST_TEST_INFO(percent);
        BOOST_TEST(!isFetching());
    }
    // Sind die Arbeitenden versorgt, nimmt er es
    setFood(home(poor), 100, 15);
    setFood(home(rich), 60);
    RTTR_EXEC_TILL(1000, isFetching());
    RTTR_EXEC_TILL(1000, home(rich).fetchers.empty());

    // Das Brot bleibt liegen, bis der Arbeiter Pause macht
    setFood(home(poor), 0);
    addWares(GoodType::Bread, 1);
    for(unsigned gf = 0; home(poor).needs[FOOD].GetIncoming() == 0u; gf += civ::Population::INTERVAL)
    {
        BOOST_TEST_REQUIRE(gf < 2 * GFS_10_MINUTES);
        BOOST_TEST_REQUIRE(!isFetching());
        setFood(home(rich), 100);
        step();
    }
    RTTR_EXEC_TILL(2000, home(poor).needs[FOOD].GetStock() > 0u);
    // Mehr als das nimmt, wer will
    setFood(home(poor), 0);
    setFood(home(rich), 100);
    addWares(GoodType::Bread, 5);
    step();
    BOOST_TEST(isFetching());
    BOOST_TEST(hq().GetNumRealWares(GoodType::Bread) >= 1u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(AHouseholdTakesAllItNeedsAtOnce, PopulationFixture)
{
    // Was ihm selbst fehlt, hält es nicht auf: Nach dem ersten Stück ist es besser versorgt als seine Anmeldung sagt
    init(makeLua());
    addSettlers(40);
    addWares(GoodType::Bread, 40);
    setFood(home(hq()), 20);
    step();
    // 40 Siedler und die Soldaten des Hauptquartiers essen in 5 Minuten (homeMinutes) 0,1 je Kopf
    const unsigned taken = 40u - hq().GetNumRealWares(GoodType::Bread);
    BOOST_TEST(taken * 10u >= home(hq()).GetConsumers() / 100u);
    BOOST_TEST(taken >= 4u);
}

BOOST_FIXTURE_TEST_CASE(ScarceFoodGoesToWorkersThenSoldiersThenTheUnemployed, PopulationFixture)
{
    // „Also erst Arbeitslose, dann Soldaten und dann der Rest“ sterben (Nutzer 2027-01-01): In umgekehrter Reihenfolge
    // bekommen sie die Nahrung, wenn sie nicht für alle reicht
    std::string lua = withoutBedsInHq(makeLua());
    const std::string noPorters = R"("Headquarters", porters = 0)", homeMinutes = "homeMinutes = 5";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = 2)");
    lua.replace(lua.find(homeMinutes), homeMinutes.size(), R"(homeMinutes = 5, soldiers = "Folk")");
    init(lua);
    stopRecruiting();
    auto& worker = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(worker, 1);
    auto& shop = place(SHOP, Position(-10, 6));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    hq().AddToInventory(PeopleCounts::make(Job::Private, 6), true);
    player().ChangeMilitarySettings(MILITARY_SETTINGS_SCALE);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(10, 0));
    RTTR_EXEC_TILL(3000, barracks.GetNumTroops() == 2u);
    // Alle übrigen Soldaten sind satt
    auto& unemployed = place<nobHouse>(HUT, Position(0, 8));
    moveIn(unemployed, 4);
    step();
    BOOST_TEST_REQUIRE(home(worker).GetNumIdle() == 0u);
    BOOST_TEST_REQUIRE(population().GetGarrison(barracks));
    const civ::Dwelling& garrison = *population().GetGarrison(barracks);
    const auto incoming = [](const civ::Dwelling& dwelling) { return dwelling.needs[FOOD].GetIncoming(); };
    addWares(GoodType::Bread, 1);
    const auto starveAll = [&](const unsigned workerFood, const unsigned soldierFood) {
        setFood(home(hq()), 100, 15);
        setFood(home(worker), workerFood, workerFood > 0 ? 15 : 0);
        setFood(garrison, soldierFood, soldierFood > 0 ? 15 : 0);
        setFood(home(unemployed), 0);
    };
    // Soldaten bestellen 1-mal je Minute, in Not bei jeder Rechnung
    for(unsigned i = 0; i < 3; ++i)
    {
        starveAll(0, 0);
        step();
        BOOST_TEST(incoming(garrison) == 0u);
        BOOST_TEST(incoming(home(unemployed)) == 0u);
    }
    // Der Arbeiter ist satt: das Brot ist für die Soldaten
    starveAll(100, 0);
    step();
    BOOST_TEST(incoming(garrison) > 0u);
    BOOST_TEST(incoming(home(unemployed)) == 0u);
    // Auch sie sind satt: Das nächste holt, wer keine Arbeit hat
    starveAll(100, 100);
    addWares(GoodType::Bread, 1);
    step();
    BOOST_TEST(incoming(home(unemployed)) > 0u);
}

BOOST_FIXTURE_TEST_CASE(TheWellSuppliedSaveForStarvingHousesFarAway, PopulationFixture)
{
    // Testpartie 2027-01-01: Die Nahrung war im Mittel zu 88 % erfüllt, und in einer Siedlung weitab verhungerten 30
    // Siedler. Jetzt nimmt dann niemand mehr etwas, dessen Erfüllung über 75 % liegt, und Lagerträger bringen es
    // dorthin
    std::string lua = withoutBedsInHq(makeLua());
    const std::string noPorters = R"("Headquarters", porters = 0)", fetchDistance = "fetchDistance = 40";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = 2)");
    lua.replace(lua.find(fetchDistance), fetchDistance.size(), "fetchDistance = 10");
    init(lua);
    auto& rich = place<nobHouse>(HUT, Position(8, 0));
    moveIn(rich, 6);
    auto& store = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(-20, 0));
    const MapPoint poorPos = world.MakeMapPoint(hqPos + Position(-26, 0));
    BuildingFactory::CreateBuilding(world, HUT, poorPos, 0, Nation::Romans);
    BuildRoadForBlds(poorPos, store.GetPos());
    auto& poor = *world.GetSpecObj<nobHouse>(poorPos);
    moveIn(poor, 4);
    RTTR_SKIP_GFS(GFS_PER_MINUTE);
    const auto setAll = [&]() {
        setFood(home(rich), 90);
        if(home(poor).needs[FOOD].GetIncoming() == 0u)
            setFood(home(poor), 0);
    };
    setAll();
    step();
    noFlag& flag = *rich.GetFlag();
    auto bread = std::make_unique<Ware>(GoodType::Bread, nullptr, &flag);
    bread->WaitAtFlag(&flag);
    player().IncreaseInventoryWare(GoodType::Bread, 1, WareSource::Added);
    flag.AddWare(std::move(bread));
    bool wasOrdered = false;
    for(unsigned gf = 0; home(poor).needs[FOOD].GetIncoming() == 0u; gf += civ::Population::INTERVAL)
    {
        BOOST_TEST_REQUIRE(gf < 5 * GFS_PER_MINUTE);
        BOOST_TEST_REQUIRE(home(rich).needs[FOOD].GetIncoming() == 0u);
        setAll();
        step();
        wasOrdered |= !store.GetWaresOnTheWayFor(poor.GetPos()).empty();
    }
    BOOST_TEST(wasOrdered);
    saveAndLoad();
}

BOOST_FIXTURE_TEST_CASE(WaresForTheDyingAreCollectedFirst, PopulationFixture)
{
    // Der einzige Lagerträger ist im Rückstand: An einer Fahne liegen immer 8 Boards. An einer anderen liegt 1 Bread,
    // für die Bewohner zu weit weg, und in ihrem Haus stirbt bald jemand: Er holt es vor den Boards. Bis 2027-01-01
    // kamen volle Fahnen zuerst
    std::string lua = withoutBedsInHq(makeLua());
    const std::string noPorters = R"("Headquarters", porters = 0)", fetchDistance = "fetchDistance = 40";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = 1)");
    lua.replace(lua.find(fetchDistance), fetchDistance.size(), "fetchDistance = 12");
    init(lua);
    auto& hut = place<nobHouse>(HUT, Position(-8, 0));
    moveIn(hut, 4);
    noFlag& boardsFlag = *place(SHOP, Position(20, 0)).GetFlag();
    // Ein leeres Haus: Dort legt niemand anderes etwas ab
    noFlag& breadFlag = *place<nobHouse>(HUT, Position(0, 14)).GetFlag();
    const auto layDown = [&](const GoodType good, noFlag& flag) {
        auto ware = std::make_unique<Ware>(good, nullptr, &flag);
        ware->WaitAtFlag(&flag);
        player().IncreaseInventoryWare(good, 1, WareSource::Added);
        flag.AddWare(std::move(ware));
    };
    const auto fillBoards = [&]() {
        while(boardsFlag.HasSpaceForWare())
            layDown(GoodType::Boards, boardsFlag);
    };
    for(unsigned minute = 0; minute < 5; ++minute)
    {
        fillBoards();
        setFood(home(hut), 100, 15);
        RTTR_SKIP_GFS(GFS_PER_MINUTE);
    }
    BOOST_TEST_REQUIRE(hq().GetPorterCrew()->GetNumHired() == 1u);
    layDown(GoodType::Bread, breadFlag);
    unsigned gf = 0;
    for(; gf < 4 * GFS_PER_MINUTE && hq().GetNumRealWares(GoodType::Bread) == 0u; gf += civ::Population::INTERVAL)
    {
        fillBoards();
        setFood(home(hut), 20);
        step();
    }
    BOOST_TEST(gf < 4 * GFS_PER_MINUTE);
}

BOOST_FIXTURE_TEST_CASE(WorkersRestAtHome, PopulationFixture)
{
    // Pendeln (T107, Nutzer 2026-12-30): Nach 10 Minuten Arbeit beendet er den Arbeitsschritt, geht auf der Straße nach
    // Hause, ruht 1 Minute und geht zurück
    init(withoutBedsInHq(makeLua()));
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    auto& shop = place(SHOP, Position(10, 0));
    moveIn(hut, 1);
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    RTTR_EXEC_TILL(1200, shop.GetWorker()->GetState() == nofBuildingWorker::State::Waiting1);
    BOOST_TEST(shop.GetWorker()->GetHome() == &hut);
    unsigned worked = 0;
    while(!shop.GetWorker()->GetBreakFigure())
    {
        em.ExecuteNextGF();
        BOOST_TEST_REQUIRE(++worked < GFS_10_MINUTES + 1000u);
    }
    BOOST_TEST(worked + 1u >= GFS_10_MINUTES);
    // Höchstens ein Arbeitsschritt (360 GF) und der Gang zur Fahne danach
    BOOST_TEST(worked <= GFS_10_MINUTES + 500u);
    unsigned walked = 0, rested = 0;
    while(const nofVillager* villager = shop.GetWorker()->GetBreakFigure())
    {
        BOOST_TEST_REQUIRE((shop.GetWorker()->GetState() == nofBuildingWorker::State::OnBreak));
        BOOST_TEST_REQUIRE(villager->IsOnRoads());
        if(villager->IsAtHome())
        {
            BOOST_TEST_REQUIRE(villager->GetPos() == hut.GetPos());
            ++rested;
        } else
            ++walked;
        em.ExecuteNextGF();
        BOOST_TEST_REQUIRE(walked + rested < 5000u);
    }
    BOOST_TEST(rested == GFS_PER_MINUTE);
    // 20 Knoten und 1 Schritt an jeder Tür, hin und zurück
    BOOST_TEST(walked >= 2u * 22u * 20u);
    BOOST_TEST(walked <= 2u * 22u * 20u + 100u);
    // Die Pause zählt nicht zur Soll-Arbeitszeit
    BOOST_TEST(shop.GetWorkTotals().breakGFs >= walked + rested - 2u);
    RTTR_SKIP_GFS(100);
    BOOST_TEST((shop.GetWorker()->GetState() != nofBuildingWorker::State::OnBreak));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(WorkersFetchInTheirBreak, PopulationFixture)
{
    // Alle Bewohner haben Arbeit: Wer Pause macht, holt danach, was dem Haus fehlt. Der Vorrat muss bis zur nächsten
    // Pause reichen
    std::string lua = makeLua();
    const std::string homeMinutes = "homeMinutes = 5";
    lua.replace(lua.find(homeMinutes), homeMinutes.size(), "homeMinutes = 15");
    init(withoutBedsInHq(lua));
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 1);
    auto& shop = place(SHOP, Position(10, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    addWares(GoodType::Bread, 10);
    addWares(GoodType::Water, 10);
    addWares(FIREWOOD, 10);
    // Der Vorrat vom Einzug (je 1 Einheit) reicht lange. Dann holt er nach
    unsigned numErrands = 0;
    bool wasErrand = false;
    for(unsigned gf = 0; gf < 8 * GFS_10_MINUTES; ++gf)
    {
        em.ExecuteNextGF();
        const nofVillager* villager = shop.GetWorker()->GetBreakFigure();
        const bool isErrand = villager && villager->GetState() == nofVillager::State::Errand;
        numErrands += isErrand && !wasErrand ? 1u : 0u;
        wasErrand = isErrand;
    }
    BOOST_TEST(numErrands >= 2u);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Bread) < 10u);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(fulfilment(hut, need) == 100u);
    checkSettlers();

    // Wohnt jemand ohne Arbeit im Haus, holt der die Waren, und der Arbeiter ruht sich nur aus
    moveIn(hut, 1);
    for(unsigned gf = 0; gf < 6 * GFS_10_MINUTES; ++gf)
    {
        em.ExecuteNextGF();
        const nofVillager* villager = shop.GetWorker()->GetBreakFigure();
        BOOST_TEST_REQUIRE(
          !(villager && villager->GetState() == nofVillager::State::Errand && home(hut).GetNumIdle() > 0));
        if(home(hut).GetNumIdle() == 0)
            break;
    }
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(WorkersHelpWhenTheIdleCannotKeepUp, PopulationFixture)
{
    // Testpartie 2026-12-30: Im Hauptquartier sollten 2 ohne Arbeit für 70 Bewohner Wasser holen, es war zu 27 %
    // erfüllt. Reicht der Vorrat keine 5 Minuten mehr, holt auch, wer Pause macht
    init(withoutBedsInHq(makeLua()));
    makeLake(Position(-6, 6));
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 3);
    auto& shop = place(SHOP, Position(10, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    const auto helps = [&](const bool isDry) {
        // Eine Pause lang
        bool result = false;
        RTTR_EXEC_TILL(2 * GFS_10_MINUTES, shop.GetWorker()->GetBreakFigure());
        while(const nofVillager* villager = shop.GetWorker()->GetBreakFigure())
        {
            BOOST_TEST_REQUIRE(home(hut).GetNumIdle() == 2u);
            result |= villager->GetState() == nofVillager::State::Errand;
            if(isDry)
            {
                for(auto& ware : const_cast<civ::NeedState&>(home(hut).needs[WATER]).wares)
                    ware.stock = 0;
            }
            em.ExecuteNextGF();
        }
        return result;
    };
    BOOST_TEST(!helps(false));
    BOOST_TEST(helps(true));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(BreaksEndWithTheWorkplaceOrTheHome, PopulationFixture)
{
    init(withoutBedsInHq(makeLua()));
    const auto startBreak = [&](nobUsual& shop, const bool atHome) {
        for(unsigned gf = 0; gf < 2 * GFS_10_MINUTES; ++gf)
        {
            em.ExecuteNextGF();
            const nofVillager* villager = shop.GetWorker()->GetBreakFigure();
            if(villager && villager->IsAtHome() == atHome)
                return;
        }
        BOOST_TEST_REQUIRE(false);
    };
    const auto check = [&](const unsigned numSettlers) {
        checkSettlers();
        RTTR_SKIP_GFS(3 * GFS_PER_MINUTE);
        BOOST_TEST(population().GetNumSettlers() == numSettlers);
        checkSettlers();
    };
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    // Der Arbeitsplatz brennt, während er zu Hause ist: Er bleibt dort
    {
        auto& shop = place(SHOP, Position(10, 0));
        moveIn(hut, 1);
        RTTR_EXEC_TILL(1200, shop.HasWorker());
        startBreak(shop, true);
        world.DestroyBuilding(shop.GetPos(), 0);
        BOOST_TEST(home(hut).GetNumIdle() == 1u);
        check(1);
        BOOST_TEST(home(hut).GetNumIdle() == 1u);
        world.DestroyNO(world.MakeMapPoint(hqPos + Position(10, 0)), false);
    }
    // Er ist unterwegs: Er irrt von dort umher und geht nach Hause
    {
        auto& shop = place(SHOP, Position(10, 4));
        RTTR_EXEC_TILL(1200, shop.HasWorker());
        startBreak(shop, false);
        saveAndLoad();
        nobUsual& loaded = *world.GetSpecObj<nobUsual>(world.MakeMapPoint(hqPos + Position(10, 4)));
        BOOST_TEST_REQUIRE(loaded.GetWorker()->GetBreakFigure());
        world.DestroyBuilding(loaded.GetPos(), 0);
        check(1);
        BOOST_TEST(population().GetNumIdle() == 1u);
    }
    // Das Zuhause brennt, während er dort ist: Er geht zurück an die Arbeit und wohnt ab jetzt woanders
    {
        auto& shop = place(SHOP, Position(10, -4));
        RTTR_EXEC_TILL(1200, shop.HasWorker());
        startBreak(shop, true);
        world.DestroyBuilding(world.MakeMapPoint(hqPos + Position(-10, 0)), 0);
        check(1);
        BOOST_TEST_REQUIRE(shop.GetWorker());
        BOOST_TEST(!shop.GetWorker()->GetBreakFigure());
        BOOST_TEST(shop.GetWorker()->GetHome() == &hq());
    }
}

BOOST_FIXTURE_TEST_CASE(BuildersAndPortersRestToo, PopulationFixture)
{
    std::string lua = makeLua();
    const std::string noPorters = R"("Headquarters", porters = 0)";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = 1)");
    init(lua);
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 1);
    // Ein Bauarbeiter ohne Material und ein Lagerträger, der etwas zu tragen bekam
    addSettlers(1, Job::Builder);
    const MapPoint sitePos = world.MakeMapPoint(hqPos + Position(10, 0));
    world.SetBuildingSite(HUT, sitePos, 0);
    this->BuildRoadForBlds(sitePos, hqPos);
    addWares(GoodType::Bread, 2);
    unsigned builderBreaks = 0, porterBreaks = 0;
    std::set<const noFigure*> resting;
    noFlag& flag = *hq().GetFlag();
    auto ware = std::make_unique<Ware>(GoodType::Stones, nullptr, &flag);
    ware->WaitAtFlag(&flag);
    player().IncreaseInventoryWare(GoodType::Stones, 1, WareSource::Added);
    flag.AddWare(std::move(ware));
    for(unsigned gf = 0; gf < 3 * GFS_10_MINUTES; ++gf)
    {
        em.ExecuteNextGF();
        std::set<const noFigure*> nowResting;
        for(const auto& dwelling : population().GetDwellings())
        {
            for(const nofVillager* villager : dwelling->fetchers)
            {
                if(!villager->GetWorker())
                    continue;
                nowResting.insert(villager->GetWorker());
                if(resting.count(villager->GetWorker()) > 0)
                    continue;
                builderBreaks += villager->GetWorker()->GetJobType() == Job::Builder ? 1u : 0u;
                porterBreaks += villager->GetWorker()->GetJobType() == Job::Porter ? 1u : 0u;
            }
        }
        resting = nowResting;
        if(gf % 1200u == 0)
            checkSettlers();
    }
    BOOST_TEST(builderBreaks >= 2u);
    BOOST_TEST(porterBreaks >= 1u);
    // Mit Material baut er danach weiter
    addWares(GoodType::Boards, 5);
    RTTR_EXEC_TILL(2 * GFS_10_MINUTES, world.GetSpecObj<nobHouse>(sitePos));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(FetchersSurviveChangingRoads, PopulationFixture)
{
    // Straßen verschwinden und entstehen zufällig, auch beim Speichern und Laden: Nie geht jemand verloren oder kommt
    // dazu. Arbeiter machen nach jeder Minute Pause
    std::string lua = makeLua();
    const std::string workMinutes = "workMinutes = 10";
    lua.replace(lua.find(workMinutes), workMinutes.size(), "workMinutes = 1");
    init(lua);
    std::vector<MapPoint> huts;
    unsigned numShops = 0;
    for(const Position offset : {Position(8, 0), Position(-8, 0), Position(0, 8), Position(8, 8)})
    {
        auto& hut = place<nobHouse>(HUT, offset);
        moveIn(hut, 8);
        huts.push_back(hut.GetPos());
    }
    for(const Position offset : {Position(4, -8), Position(-4, -8)})
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
        const MapPoint flag = world.GetNeighbour(pos, Direction::SouthEast);
        const std::vector<Direction> way = FindPathForRoad(world, flag, hq().GetFlagPos(), false);
        if(!way.empty())
            this->BuildRoad(flag, false, way);
        numShops += way.empty() ? 0u : 1u;
    }
    BOOST_TEST_REQUIRE(numShops > 0u);
    addWares(GoodType::Bread, 400);
    addWares(GoodType::Water, 400);
    addWares(FIREWOOD, 400);
    unsigned random = 7, numBroken = 0, numBreaks = 0;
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
        for(const auto& dwelling : population().GetDwellings())
        {
            for(const nofVillager* villager : dwelling->fetchers)
                numBreaks += villager->GetWorker() ? 1u : 0u;
        }
        if(i % 40 == 39)
            saveAndLoad();
    }
    BOOST_TEST(numBroken > 20u);
    BOOST_TEST(numBreaks > 100u);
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
    BOOST_TEST(home(bakehouse).needs[FOOD].GetStock() < civ::Population::UNIT / 4);
    BOOST_TEST(player().GetEconomyStatistics().GetTotalUsed(GoodType::Bread, WareUse::Household) == 0u);
    RTTR_SKIP_GFS(14 * GFS_PER_MINUTE);
    // Kurz bevor sein Vorrat zu Ende geht, behält er 1 Bread
    BOOST_TEST(home(bakehouse).needs[FOOD].GetStock() > civ::Population::UNIT / 2);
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
    // Damit sucht die KI Plätze für Wohnhäuser: derselbe Weg, ab der Fahne gezählt
    const unsigned fromFlag = *population().GetWaterDistance(home(hut)) - 1u;
    const unsigned flagIdx = world.GetIdx(hut.GetFlagPos());
    BOOST_TEST(civ::getShoreDistances(world, 40)[flagIdx] == fromFlag);
    BOOST_TEST(civ::getShoreDistances(world, fromFlag - 1u)[flagIdx] == civ::NO_SHORE);
    BOOST_TEST(fulfilment(hut, WATER) == 100u);
    BOOST_TEST(fulfilment(hut, FOOD) == 100u);
    // Was sie am Ufer trinken, muss kein Brunnen liefern
    for(const civ::Population::Demand& demand : population().GetDemand())
        BOOST_TEST(demand.need != static_cast<unsigned>(WATER));
}

BOOST_FIXTURE_TEST_CASE(WellsDeliverWhatTheFetchersCannotDrink, PopulationFixture)
{
    // Fish macht kaum satt: Die Abholer sind nur noch mit Fish unterwegs und trinken zu selten. Was fehlt, sollen
    // Brunnen liefern
    init(makeLua() + "rttr:SetWare{ Fish = { kind = { { \"Food\", gives = 0.01 } } } }");
    makeLake(Position(16, 4));
    auto& hut = place<nobHouse>(HUT, Position(10, 0));
    moveIn(hut, 8);
    addWares(GoodType::Fish, 2000);
    addWares(FIREWOOD, 20);
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST_REQUIRE(population().GetWaterDistance(home(hut)).has_value());
    const unsigned water = fulfilment(hut, WATER);
    BOOST_TEST_REQUIRE(water < 90u);
    const auto demands = population().GetDemand();
    const auto it = helpers::find_if(
      demands, [](const civ::Population::Demand& demand) { return demand.need == static_cast<unsigned>(WATER); });
    BOOST_TEST_REQUIRE((it != demands.end()));
    BOOST_TEST(it->amount >= 8u * 25u * (100u - water) / 100u - 5u);
    BOOST_TEST(it->amount < 8u * 25u);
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

BOOST_FIXTURE_TEST_CASE(FreeSoldierPlacesNeedTheirWares, PopulationFixture)
{
    // Testpartien 2026-12-31: 8 KI hatten 3 Stunden lang 36 Soldaten für 108 Plätze, mit Beer und Speeren im Lager, aber
    // ohne Schilde. Schilde galten als unnötig, weil ohne sie niemand rekrutiert wurde und so keiner verbraucht wurde
    init(makeLua());
    addSettlers(30);
    addWares(GoodType::Sword, 20);
    addWares(GoodType::Beer, 20);
    addWares(GoodType::Bread, 50);
    addWares(GoodType::Water, 50);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 10), true);
    RTTR_SKIP_GFS(2000);
    const auto getScarcity = [&](const GoodType good) {
        for(unsigned i = 0; i < 20; ++i)
            civ::updateDistribution(world, 0);
        return player().GetWareDistribution().GetScarcity(good);
    };
    // Kein freier Platz: Niemand braucht Schilde
    BOOST_TEST(getScarcity(GoodType::ShieldRomans) < civ::SCARCITY_UNIT);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(8, 0));
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    BOOST_TEST_REQUIRE(population().GetNumSoldierPlaces() == population().GetNumSoldiers() + 2u);
    BOOST_TEST(getScarcity(GoodType::ShieldRomans) > 5u * civ::SCARCITY_UNIT);
    // Schwerter liegen genug da
    BOOST_TEST(getScarcity(GoodType::Sword) < civ::SCARCITY_UNIT);
    BOOST_TEST(player().GetWareDistribution().IsUnwanted(GoodType::Sword));
    // 30 bestellte Soldaten, 20 Schwerter: Mehr als 16 liegen da, trotzdem sind sie kein Überschuss. Vorher stand die
    // Brewery neben 17 Beer still, obwohl für 60 Plätze Beer fehlte
    this->ChangeSoldierOrders(30);
    getScarcity(GoodType::Sword);
    BOOST_TEST(!player().GetWareDistribution().IsUnwanted(GoodType::Sword));
    this->ChangeSoldierOrders(-30);
    // Der Regler der Rekrutierung steht auf 0: kein Bedarf
    stopRecruiting();
    BOOST_TEST(getScarcity(GoodType::ShieldRomans) < civ::SCARCITY_UNIT);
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

namespace {
/// Zwei volle Häuser an den Enden einer Straße, in jedem wohnt der Arbeiter der Werkstatt am anderen Ende
struct BedsFixture : public PopulationFixture
{
    nobHouse *left, *right;
    nobUsual *leftShop, *rightShop;
    void initBeds(const unsigned numIdle)
    {
        init(makeLua());
        left = &place<nobHouse>(HUT, Position(-14, 0));
        right = &place<nobHouse>(HUT, Position(14, 0));
        moveIn(*left, 1);
        moveIn(*right, 1);
        leftShop = &place(SHOP, Position(-10, 0));
        rightShop = &place(SHOP, Position(10, 0));
        RTTR_EXEC_TILL(1200, leftShop->HasWorker() && rightShop->HasWorker());
        BOOST_TEST_REQUIRE(leftShop->GetWorker()->GetHome() == left);
        population().SetHome(getWorker(*leftShop), *right);
        population().SetHome(getWorker(*rightShop), *left);
        moveIn(*left, numIdle);
        moveIn(*right, numIdle);
    }
    static noFigure& getWorker(const nobUsual& shop) { return const_cast<nofBuildingWorker&>(*shop.GetWorker()); }
    static bool isDone(const nobUsual& shop, const nobHouse& home) { return shop.GetWorker()->GetHome() == &home; }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(BedsAreSwappedForShorterWays, BedsFixture)
{
    // „weil eigentlich sollte dynamisch immer die beste Aufteilung … erzielt werden, nur halt hier mit Laufwegen“
    // (Nutzer 2026-12-30). Beide Häuser sind voll: Die Arbeiter tauschen
    initBeds(7);
    BOOST_TEST(population().GetNumFreeBeds(home(*left)) == 0u);
    RTTR_EXEC_TILL(GFS_10_MINUTES + 200, isDone(*leftShop, *left) && isDone(*rightShop, *right));
    BOOST_TEST(home(*left).GetNumResidents() == 8u);
    BOOST_TEST(home(*right).GetNumResidents() == 8u);
    checkSettlers();
    // Die nächste Pause führt in das neue Haus
    RTTR_EXEC_TILL(2 * GFS_10_MINUTES, leftShop->GetWorker()->GetBreakFigure());
    RTTR_EXEC_TILL(2000, leftShop->GetWorker()->GetBreakFigure()->IsAtHome());
    const MapPoint pos = leftShop->GetWorker()->GetBreakFigure()->GetPos();
    BOOST_TEST((pos == left->GetPos() || pos == right->GetPos()));
    // Danach bleibt es so
    RTTR_SKIP_GFS(2 * GFS_10_MINUTES);
    BOOST_TEST(isDone(*leftShop, *left));
    BOOST_TEST(isDone(*rightShop, *right));
}

BOOST_FIXTURE_TEST_CASE(FreeBedsShortenTheWay, BedsFixture)
{
    initBeds(0);
    RTTR_EXEC_TILL(GFS_10_MINUTES + 200, isDone(*leftShop, *left) && isDone(*rightShop, *right));
    checkSettlers();
    // Ohne Straße zieht niemand um
    population().SetHome(getWorker(*leftShop), *right);
    for(const Direction dir :
        {Direction::West, Direction::East, Direction::SouthWest, Direction::SouthEast, Direction::NorthEast})
        left->GetFlag()->DestroyRoad(dir);
    RTTR_SKIP_GFS(GFS_10_MINUTES + 200);
    BOOST_TEST(!isDone(*leftShop, *left));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(ToolsAreFetchedOnFoot, PopulationFixture)
{
    // Wer eine Arbeit mit Werkzeug beginnt, holt es zu Fuß aus dem Lager (Nutzer 2026-12-30)
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 1);
    addWares(GoodType::Hammer, 1);
    const MapPoint sitePos = world.MakeMapPoint(hqPos + Position(-14, 0));
    world.SetBuildingSite(HUT, sitePos, 0);
    this->BuildRoadForBlds(sitePos, hut.GetPos());
    RTTR_EXEC_TILL(500, !home(hut).away.empty());
    const noFigure* builder = home(hut).away.front();
    BOOST_TEST_REQUIRE((builder->GetJobType() == Job::Builder));
    BOOST_TEST(builder->IsVisitingStore());
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 0u);
    em.ExecuteNextGF();
    saveAndLoad();
    const nobHouse& loaded = *world.GetSpecObj<nobHouse>(world.MakeMapPoint(hqPos + Position(-10, 0)));
    builder = home(loaded).away.front();
    RTTR_EXEC_TILL(1000, builder->GetPos() == hqPos);
    RTTR_EXEC_TILL(2000, builder->GetPos() == sitePos);
    BOOST_TEST(!builder->IsVisitingStore());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(ToolsAreBroughtBackOnFoot, PopulationFixture)
{
    // Sein Gebäude ist weg: Er bringt sein Werkzeug auf dem Weg nach Hause in ein Lager
    init(makeLua());
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 1);
    auto& shop = place(SHOP, Position(10, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    noFigure& worker = const_cast<nofBuildingWorker&>(*shop.GetWorker());
    worker.TakeTools({GoodType::Hammer});
    world.DestroyBuilding(shop.GetPos(), 0);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 0u);
    RTTR_EXEC_TILL(6000, hq().GetNumRealWares(GoodType::Hammer) == 1u);
    // Er ist noch unterwegs
    BOOST_TEST(home(hut).GetNumIdle() == 0u);
    RTTR_EXEC_TILL(2000, home(hut).GetNumIdle() == 1u);
    BOOST_TEST(player().GetInventory()[GoodType::Hammer] == 1u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SimpleToolsMakeBuildersAndPlaners, PopulationFixture)
{
    // Nutzer 2026-12-31: „Was ist mit den Diggern los?“ Bauarbeiter und Planierer wurden nur mit genau dem IronHammer
    // und der IronShovel ausgebildet. Jetzt reicht jedes Werkzeug der Art, das einfachste zuerst
    init(makeLua() + R"(
rttr:AddWare{ name = "Wedge", title = "Wedge", kind = { "Hammer", "Shovel" }, look = "Stones", transport = "PickAxe" }
rttr:AddToolMaterial{ name = "Rock", title = "Rock" }
rttr:AddTool{ ware = "Wedge", material = "Rock", durability = 100, speed = 12 }
rttr:AddTool{ ware = "Hammer", material = "Rock", durability = 100, speed = 30 }
)");
    const GoodType WEDGE = getCustomGood(3);
    const civ::Content& content = civ::getActiveContent();
    BOOST_TEST_REQUIRE(content.HasToolReform());
    const std::vector<GoodType> builderTools = {WEDGE, GoodType::Hammer};
    BOOST_TEST((content.GetJobTools(Job::Builder) == builderTools));
    BOOST_TEST(helpers::contains(content.GetJobTools(Job::Planer), WEDGE));
    BOOST_TEST(!helpers::contains(content.GetJobTools(Job::Scout), WEDGE));
    BOOST_TEST(content.GetJobTools(Job::Porter).empty());
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 1);
    const MapPoint sitePos = world.MakeMapPoint(hqPos + Position(-14, 0));
    world.SetBuildingSite(HUT, sitePos, 0);
    this->BuildRoadForBlds(sitePos, hut.GetPos());
    // Ohne Werkzeug kommt niemand, und die Rechnung kennt den Bedarf: eines der beiden
    RTTR_SKIP_GFS(500);
    const auto& site = *world.GetSpecObj<noBuildingSite>(sitePos);
    BOOST_TEST(player().IsJobWanted(site));
    const EconomySnapshot snapshot = takeEconomySnapshot(player());
    BOOST_TEST(helpers::contains_if(snapshot.openDemand, [&](const OpenDemand& demand) {
        return demand.purpose == WareUse::Tool && demand.wares.size() == 2u && helpers::contains(demand.wares, WEDGE);
    }));
    addWares(WEDGE, 1);
    addWares(GoodType::Hammer, 1);
    RTTR_EXEC_TILL(500, !home(hut).away.empty());
    BOOST_TEST((home(hut).away.front()->GetJobType() == Job::Builder));
    BOOST_TEST(hq().GetNumRealWares(WEDGE) == 0u);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 1u);
    em.ExecuteNextGF();
    saveAndLoad();
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(JobsGiveBackTheirOwnTool, PopulationFixture)
{
    // Wer seinen Beruf aufgibt, legt das Werkzeug ins Lager, mit dem er ihn ergriffen hat: Aus einem Wedge wird kein
    // Hammer
    init(makeLua() + R"(
rttr:AddWare{ name = "Wedge", title = "Wedge", kind = { "Hammer", "Shovel" }, look = "Stones", transport = "PickAxe" }
rttr:AddToolMaterial{ name = "Rock", title = "Rock" }
rttr:AddTool{ ware = "Wedge", material = "Rock", durability = 100, speed = 12 }
rttr:AddTool{ ware = "Hammer", material = "Rock", durability = 100, speed = 30 }
)");
    const GoodType WEDGE = getCustomGood(3);
    addSettlers(1);
    addWares(GoodType::Hammer, 1);
    BOOST_TEST_REQUIRE(population().SendWorker(Job::Geologist, *hq().GetFlag()));
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 0u);
    RTTR_EXEC_TILL(12000, population().GetNumIdle(Job::Geologist) == 1u);
    auto& shop = place(SHOP, Position(6, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    BOOST_TEST(player().GetInventory()[Job::Geologist] == 0u);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Hammer) == 1u);
    BOOST_TEST(hq().GetNumRealWares(WEDGE) == 0u);
}

namespace {
std::string makeLuaWithSoldiers(const unsigned porters)
{
    std::string lua = makeLua();
    const std::string noPorters = R"("Headquarters", porters = 0)";
    lua.replace(lua.find(noPorters), noPorters.size(), R"("Headquarters", porters = )" + std::to_string(porters));
    const std::string homeMinutes = "homeMinutes = 5";
    lua.replace(lua.find(homeMinutes), homeMinutes.size(), R"(homeMinutes = 5, soldiers = "Folk")");
    return lua;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(PortersSupplySoldiers, PopulationFixture)
{
    // „Soldaten wohnen in den Militärgebäuden müssen aber von anderen Siedlern versorgt werden, da sie auch Bedürfnisse
    // haben“ (Nutzer 2026-12-30)
    init(makeLuaWithSoldiers(2));
    addSettlers(4);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 6), true);
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    // Volle Besatzung auch weit weg von Feinden
    player().ChangeMilitarySettings(MILITARY_SETTINGS_SCALE);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(10, 0));
    RTTR_EXEC_TILL(3000, barracks.GetNumTroops() == 2u);
    RTTR_SKIP_GFS(200);
    BOOST_TEST_REQUIRE(population().GetGarrison(barracks));
    // Sie zählen nicht als Siedler
    BOOST_TEST(population().GetNumSettlers() == 4u);
    RTTR_SKIP_GFS(6 * GFS_10_MINUTES);
    saveAndLoad();
    const auto& loaded = *world.GetSpecObj<nobMilitary>(world.MakeMapPoint(hqPos + Position(10, 0)));
    const civ::Dwelling* garrison = population().GetGarrison(loaded);
    BOOST_TEST_REQUIRE(garrison);
    for(const unsigned need : {FOOD, WATER, WARMTH})
        BOOST_TEST(garrison->needs[need].GetFulfilment() == 100u);
    BOOST_TEST(loaded.GetNumTroops() == 2u);
    // Der Bedarf zählt in der Inputverteilung: alle Soldaten und 4 Siedler
    const auto demands = population().GetDemand();
    const auto it = helpers::find_if(
      demands, [](const civ::Population::Demand& demand) { return demand.need == static_cast<unsigned>(FOOD); });
    BOOST_TEST_REQUIRE((it != demands.end()));
    BOOST_TEST(it->residents == population().GetNumSoldiers() + 4u);
    BOOST_TEST(player().GetInventory()[GoodType::Bread]
               == hq().GetNumRealWares(GoodType::Bread) + player().GetWares().size());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(TheLastSoldierCanStarve, PopulationFixture)
{
    // „letzte Soldat eines Gebäudes kann auch sterben“, das Gebäude steht dann leer (Nutzer 2026-12-30)
    init(makeLuaWithSoldiers(1));
    addSettlers(2);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 4), true);
    const unsigned soldiers = population().GetNumSoldiers();
    // Volle Besatzung auch weit weg von Feinden
    player().ChangeMilitarySettings(MILITARY_SETTINGS_SCALE);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(10, 0));
    const MapPoint pos = barracks.GetPos();
    RTTR_EXEC_TILL(3000, barracks.GetNumTroops() == 2u);
    BOOST_TEST(population().GetNumSoldiers() == soldiers);
    // Nichts zu essen und zu trinken: Am Ende ist niemand mehr da
    RTTR_EXEC_TILL(40 * GFS_10_MINUTES, population().GetNumSoldiers() == 0u);
    BOOST_TEST(barracks.GetNumTroops() == 0u);
    BOOST_TEST(population().GetNumDeadSoldiers() == soldiers);
    checkSettlers();
    // Das Land bleibt, auch nach dem Laden
    RTTR_SKIP_GFS(500);
    saveAndLoad();
    auto* empty = world.GetSpecObj<nobMilitary>(pos);
    BOOST_TEST_REQUIRE(empty);
    BOOST_TEST(!empty->IsNewBuilt());
    BOOST_TEST(empty->GetNumTroops() == 0u);
    BOOST_TEST(world.GetNode(world.MakeMapPoint(Position(pos) + Position(5, 0))).owner == 1u);
    // Neue Soldaten rücken nach
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 6), true);
    RTTR_EXEC_TILL(3000, empty->GetNumTroops() == 2u);
}

BOOST_FIXTURE_TEST_CASE(EverySoldierEats, PopulationFixture)
{
    // „jeder Soldat brauch Nahrung, egal wo er sich befindet“ (Nutzer 2026-12-30): im Hauptquartier, auf dem Weg und in
    // einem Lager ohne Betten
    init(makeLuaWithSoldiers(2));
    addSettlers(4);
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(FIREWOOD, 100);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 6), true);
    const unsigned atHq = hq().CountOwnSoldiers();
    BOOST_TEST(atHq >= 6u);
    const auto countEaters = [&]() {
        unsigned result = 0;
        for(const civ::Population::Demand& demand : population().GetDemand())
        {
            if(demand.need == static_cast<unsigned>(FOOD))
                result += demand.residents;
        }
        return result;
    };
    step();
    BOOST_TEST(home(hq()).GetNumSoldiers() == atHq);
    BOOST_TEST(countEaters() == atHq + 4u);

    // Auf dem Weg gehören sie schon zum neuen Gebäude
    player().ChangeMilitarySettings(MILITARY_SETTINGS_SCALE);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(10, 0));
    RTTR_EXEC_TILL(1000, population().GetGarrison(barracks));
    BOOST_TEST(barracks.GetNumTroops() == 0u);
    BOOST_TEST(population().GetGarrison(barracks)->GetNumSoldiers() == 2u);
    BOOST_TEST(home(hq()).GetNumSoldiers() == atHq - 2u);
    BOOST_TEST(countEaters() == atHq + 4u);

    // Ein Lager holt für seine Soldaten, was es nicht hat
    auto& store = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(-10, 0));
    store.AddToInventory(PeopleCounts::make(Job::Private, 3), true);
    step();
    BOOST_TEST_REQUIRE(population().GetGarrison(store));
    BOOST_TEST(countEaters() == atHq + 7u);
    RTTR_SKIP_GFS(5 * GFS_10_MINUTES);
    BOOST_TEST(population().GetNumDeadSoldiers() == 0u);
    BOOST_TEST(countEaters() >= atHq + 7u);
    for(const unsigned need : {FOOD, WATER, WARMTH})
    {
        BOOST_TEST(fulfilment(hq(), need) == 100u);
        BOOST_TEST(population().GetGarrison(store)->needs[need].GetFulfilment() == 100u);
        BOOST_TEST(population().GetGarrison(barracks)->needs[need].GetFulfilment() == 100u);
    }
    saveAndLoad();
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SoldiersInAWarehouseDrinkWaterFromTheFlags, PopulationFixture)
{
    // T120: „Dann sollten die Soldaten in Lagerhäusern auch versorgt werden“ (Nutzer 2026-12-31). Water ist knapp und
    // liegt nie in einem Lager, nur an der Fahne vor dem Well. Bis dahin holte ein Lager nur aus anderen Lagern, und 60
    // Soldaten verdursteten dort, während die Militärgebäude daneben genug hatten
    init(makeLuaWithSoldiers(3));
    addSettlers(8);
    stopRecruiting();
    auto& store = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(-10, 0));
    store.AddToInventory(PeopleCounts::make(Job::Private, 12), true);
    store.AddToInventory(GoodCounts::make(GoodType::Bread, 100), true);
    store.AddToInventory(GoodCounts::make(FIREWOOD, 100), true);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    auto& shop = place(SHOP, Position(8, 0));
    noFlag& flag = *shop.GetFlag();
    step();
    const civ::Dwelling* garrison = population().GetGarrison(store);
    BOOST_TEST_REQUIRE(garrison);
    // 12 Soldaten brauchen in 10 Minuten 3 Water, die anderen Leute im Hauptquartier etwa genauso viel. Jede Minute
    // kommt eins an die Fahne
    for(unsigned minute = 0; minute < 40; ++minute)
    {
        if(flag.HasSpaceForWare())
        {
            auto water = std::make_unique<Ware>(GoodType::Water, nullptr, &flag);
            water->WaitAtFlag(&flag);
            player().IncreaseInventoryWare(GoodType::Water, 1, WareSource::Added);
            flag.AddWare(std::move(water));
        }
        RTTR_SKIP_GFS(GFS_PER_MINUTE);
    }
    BOOST_TEST(population().GetNumDeadSoldiers() == 0u);
    BOOST_TEST(garrison->GetNumSoldiers() == 12u);
    BOOST_TEST(garrison->needs[WATER].GetFulfilment() >= 90u);
    saveAndLoad();
}

BOOST_FIXTURE_TEST_CASE(SoldiersInAWarehouseAreSuppliedBeforeWaresAreStored, PopulationFixture)
{
    // T120: Der Lagerträger ist im Rückstand, weil an einer weit entfernten Fahne immer neue Boards liegen. Water, das
    // Soldaten eines anderen Lagers bestellt haben, bringt er trotzdem zuerst. Bis 2026-12-31 galt es als Umlagern und
    // kam nach allem anderen: In einer Testpartie warteten 12 Water über 10 Minuten, und 23 Soldaten verdursteten
    init(makeLuaWithSoldiers(1));
    addSettlers(8);
    stopRecruiting();
    auto& store = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(-10, 0));
    store.AddToInventory(PeopleCounts::make(Job::Private, 12), true);
    store.AddToInventory(GoodCounts::make(GoodType::Bread, 100), true);
    store.AddToInventory(GoodCounts::make(FIREWOOD, 100), true);
    addWares(GoodType::Bread, 100);
    addWares(FIREWOOD, 100);
    addWares(GoodType::Water, 100);
    noFlag& farFlag = *place(SHOP, Position(20, 0)).GetFlag();
    step();
    const civ::Dwelling* garrison = population().GetGarrison(store);
    BOOST_TEST_REQUIRE(garrison);
    for(unsigned minute = 0; minute < 40; ++minute)
    {
        while(farFlag.HasSpaceForWare())
        {
            auto boards = std::make_unique<Ware>(GoodType::Boards, nullptr, &farFlag);
            boards->WaitAtFlag(&farFlag);
            player().IncreaseInventoryWare(GoodType::Boards, 1, WareSource::Added);
            farFlag.AddWare(std::move(boards));
        }
        RTTR_SKIP_GFS(GFS_PER_MINUTE);
        BOOST_TEST(farFlag.GetNumWares() > 0u);
        BOOST_TEST(garrison->needs[WATER].GetFulfilment() >= 75u);
    }
    BOOST_TEST(population().GetNumDeadSoldiers() == 0u);
    saveAndLoad();
}

BOOST_FIXTURE_TEST_CASE(TheUnemployedStarveFirstThenSoldiers, PopulationFixture)
{
    // „Also erst Arbeitslose, dann Soldaten und dann der Rest“ (Nutzer 2027-01-01). Vorher starben im Hauptquartier die
    // Soldaten vor allen Siedlern
    init(makeLuaWithSoldiers(0));
    addSettlers(6);
    stopRecruiting();
    hq().AddToInventory(PeopleCounts::make(Job::Sergeant, 2), true);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 4), true);
    place<nobUsual>(SHOP, Position(-4, 0));
    step();
    const civ::Dwelling& dwelling = home(hq());
    const auto count = [&](const Job job) { return player().GetInventory()[job]; };
    const unsigned numSoldiers = population().GetNumSoldiers();
    BOOST_TEST_REQUIRE(numSoldiers >= 6u);
    // Wer Arbeit hat
    const unsigned numWorkers = population().GetNumSettlers() - population().GetNumIdle();
    BOOST_TEST_REQUIRE(numWorkers > 0u);
    BOOST_TEST_REQUIRE(dwelling.GetNumIdle() > 0u);
    BOOST_TEST(getNextDeathText(dwelling) == "Next settler dies in");
    for(unsigned gf = 0; population().GetNumIdle() > 0u; ++gf)
    {
        BOOST_TEST_REQUIRE(gf < 40 * GFS_10_MINUTES);
        BOOST_TEST_REQUIRE(population().GetNumSoldiers() == numSoldiers);
        em.ExecuteNextGF();
    }
    BOOST_TEST(getNextDeathText(dwelling) == "Next soldier dies in");
    for(unsigned gf = 0; population().GetNumSoldiers() > 0u; ++gf)
    {
        BOOST_TEST_REQUIRE(gf < 40 * GFS_10_MINUTES);
        BOOST_TEST_REQUIRE(population().GetNumSettlers() == numWorkers);
        // Der niedrigste Rang zuerst
        BOOST_TEST_REQUIRE((count(Job::Sergeant) == 2u || count(Job::Private) == 0u));
        em.ExecuteNextGF();
    }
    BOOST_TEST(hq().CountOwnSoldiers() == 0u);
    RTTR_EXEC_TILL(40 * GFS_10_MINUTES, population().GetNumSettlers() < numWorkers);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SettlersBringWaterToSoldiers, PopulationFixture)
{
    // Ohne Brunnen bringt jemand den Soldaten Wasser vom Ufer
    init(makeLuaWithSoldiers(1));
    makeLake(Position(-6, 6));
    addWares(GoodType::Bread, 200);
    addWares(FIREWOOD, 200);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 6), true);
    auto& hut = place<nobHouse>(HUT, Position(-10, 0));
    moveIn(hut, 4);
    // Volle Besatzung auch weit weg von Feinden
    player().ChangeMilitarySettings(MILITARY_SETTINGS_SCALE);
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(10, 0));
    RTTR_EXEC_TILL(3000, barracks.GetNumTroops() == 2u);
    bool wasOnRoad = false;
    for(unsigned gf = 0; gf < 6 * GFS_10_MINUTES; ++gf)
    {
        em.ExecuteNextGF();
        for(const nofVillager* villager : home(hut).fetchers)
            wasOnRoad |= villager->IsOnRoads() && villager->GetPos() == barracks.GetPos();
    }
    const civ::Dwelling* garrison = population().GetGarrison(barracks);
    BOOST_TEST_REQUIRE(garrison);
    BOOST_TEST(wasOnRoad);
    BOOST_TEST(garrison->needs[WATER].GetFulfilment() >= 95u);
    // Verschwindet das Gebäude, während jemand unterwegs ist, geht er heim
    RTTR_EXEC_TILL(2 * GFS_10_MINUTES, garrison->needs[WATER].GetIncoming() > 0u);
    const unsigned settlers = population().GetNumSettlers();
    population().RemoveBuilding(barracks);
    BOOST_TEST(population().GetGarrisons().empty());
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(population().GetNumSettlers() == settlers);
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

namespace {
/// Verteilung mehrmals rechnen, damit die Preise stehen
void runDistribution(GameWorld& world, const unsigned times = 8)
{
    for(unsigned i = 0; i < times; ++i)
        civ::updateDistribution(world, 0, true);
}

/// Werkstatt für Bread. Sie braucht nichts, damit nur der Preis des Bread zählt
const std::string bakery = R"(
rttr:AddWorkshop{ name = "Bakehouse", title = "Bakehouse", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "Baker", look = "Carpenter" }, jobGroup = "Craft", porters = 0,
    outputs = { "Bread" }, waitTime = 100, workTime = 200, waitAfterTime = 60 }
)";
const BuildingType BAKEHOUSE = getCustomBuilding(4);

std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    BOOST_TEST_REQUIRE(text.find(from) != std::string::npos);
    return text.replace(text.find(from), from.size(), to);
}
} // namespace

BOOST_FIXTURE_TEST_CASE(StoppedBuildingsReleaseTheirPeople, PopulationFixture)
{
    // T100, F-283 (Nutzer 2026-12-31): Nach 1 Minute am Stück angehalten sind der Arbeiter und die Träger frei
    init(replaced(makeLua(), R"(jobGroup = "Craft", porters = 0,)", R"(jobGroup = "Craft", porters = 1,)"));
    addSettlers(2);
    auto& shop = place(SHOP, Position(6, 0));
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    BOOST_TEST_REQUIRE(civ::Haulage::HireFor(player(), shop));
    RTTR_SKIP_GFS(400);
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(population().GetNumIdle() == 0u);
    // Kurz angehalten: Alle bleiben
    this->SetProductionEnabled(shop.GetPos(), false);
    RTTR_SKIP_GFS(GFS_PER_MINUTE - 200);
    BOOST_TEST(shop.HasWorker());
    this->SetProductionEnabled(shop.GetPos(), true);
    step();
    BOOST_TEST(shop.HasWorker());
    BOOST_TEST(!shop.IsStaffReleased());
    // Länger: Beide gehen nach Hause
    this->SetProductionEnabled(shop.GetPos(), false);
    RTTR_SKIP_GFS(GFS_PER_MINUTE + 1000);
    BOOST_TEST(!shop.HasWorker());
    BOOST_TEST(shop.IsStaffReleased());
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 0u);
    BOOST_TEST(population().GetNumIdle() == 2u);
    BOOST_TEST(!player().IsJobWanted(shop));
    checkSettlers();
    // Sie übernehmen andere Arbeit
    auto& other = place(SHOP, Position(-6, 0));
    RTTR_EXEC_TILL(1200, other.HasWorker());
    saveAndLoad();
    auto& loadedShop = *world.GetSpecObj<nobUsual>(world.MakeMapPoint(hqPos + Position(6, 0)));
    BOOST_TEST(loadedShop.IsStaffReleased());
    BOOST_TEST(!loadedShop.HasWorker());
    // Darf es wieder arbeiten, ruft es einen neuen Arbeiter
    this->SetProductionEnabled(loadedShop.GetPos(), true);
    RTTR_EXEC_TILL(1200, loadedShop.HasWorker());
    BOOST_TEST(!loadedShop.IsStaffReleased());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(ReleasedWorkersKeepTheirBeds, PopulationFixture)
{
    init(withoutBedsInHq(makeLua()));
    auto& hut = place<nobHouse>(HUT, Position(6, 0));
    moveIn(hut, 1);
    auto& cottage = place(COTTAGE, Position(-6, 0));
    RTTR_EXEC_TILL(1200, cottage.HasWorker());
    BOOST_TEST_REQUIRE(cottage.GetWorker()->GetHome() == &cottage);
    this->SetProductionEnabled(cottage.GetPos(), false);
    RTTR_SKIP_GFS(GFS_PER_MINUTE + 400);
    BOOST_TEST(!cottage.HasWorker());
    BOOST_TEST(home(cottage).idle.size() == 1u);
    BOOST_TEST(home(hut).GetNumResidents() == 0u);
    checkSettlers();
    this->SetProductionEnabled(cottage.GetPos(), true);
    RTTR_EXEC_TILL(600, cottage.HasWorker());
    BOOST_TEST(cottage.GetWorker()->GetHome() == &cottage);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(StoppedBuildingsCallNobody, PopulationFixture)
{
    // Ein neues Gebäude, das gleich angehalten ist, bekommt niemanden, solange es nicht arbeiten darf
    init(makeLua());
    auto& shop = place(SHOP, Position(6, 0));
    this->SetProductionEnabled(shop.GetPos(), false);
    addSettlers(1);
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(!shop.HasWorker());
    BOOST_TEST(shop.IsStaffReleased());
    BOOST_TEST(population().GetNumIdle() == 1u);
    this->SetProductionEnabled(shop.GetPos(), true);
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(TheBestJobGetsTheNextSettler, PopulationFixture)
{
    // T100, F-284 (Nutzer 2026-12-31): „Sonst kommt bei Foodmangel kein Siedler in meine zuletzt gebaute Fishery, weil
    // erstmal die anderen Gebäude gefüllt werden.“ Die Soldaten hungern, arbeiten aber nicht
    init(makeLuaWithSoldiers(0) + bakery);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 20), true);
    // Der Shop wartet schon länger
    auto& shop = place(SHOP, Position(-6, 0));
    RTTR_SKIP_GFS(5 * GFS_PER_MINUTE);
    auto& bakehouse = place(BAKEHOUSE, Position(0, 8));
    runDistribution(world);
    BOOST_TEST(player().IsJobWanted(shop));
    BOOST_TEST(player().IsJobWanted(bakehouse));
    const civ::WareValues& worths = player().GetWareDistribution().GetWorths();
    BOOST_TEST(worths.GetJobIncome(BAKEHOUSE) > 2 * worths.GetJobIncome(SHOP));
    BOOST_TEST(player().GetJobIncome(bakehouse) == worths.GetJobIncome(BAKEHOUSE));
    // Wer nichts herstellt, zählt so viel wie der Durchschnitt
    BOOST_TEST(worths.GetJobIncome(HUT) == civ::WORTH_UNIT);
    BOOST_TEST(worths.GetJobIncome(BuildingType::Barracks) == civ::WORTH_UNIT);
    BOOST_TEST(worths.GetJobIncome(BuildingType::Storehouse) == civ::WORTH_UNIT);
    BOOST_TEST(player().GetJobIncome(*hq().GetFlag()) == civ::WORTH_UNIT);
    addSettlers(1);
    step();
    BOOST_TEST(!player().IsJobWanted(bakehouse));
    BOOST_TEST(player().IsJobWanted(shop));
    RTTR_EXEC_TILL(1200, bakehouse.HasWorker());
    BOOST_TEST(!shop.HasWorker());
    // Kein Abwerben (F-285): Der Nächste geht in den Shop, der Bäcker bleibt
    addSettlers(1);
    RTTR_EXEC_TILL(1200, shop.HasWorker());
    BOOST_TEST(bakehouse.HasWorker());
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(SitesCountLikeTheirBuildings, PopulationFixture)
{
    init(makeLuaWithSoldiers(0) + bakery);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 20), true);
    addWares(GoodType::Hammer, 2);
    // Die Baustellen brauchen selbst Boards: Es sind genug da
    addWares(GoodType::Boards, 30);
    const MapPoint shopPos = world.MakeMapPoint(hqPos + Position(-6, 0));
    const MapPoint bakePos = world.MakeMapPoint(hqPos + Position(0, 8));
    // Zuerst die Baustelle des Shops
    world.SetBuildingSite(SHOP, shopPos, 0);
    this->BuildRoadForBlds(shopPos, hqPos);
    RTTR_SKIP_GFS(5 * GFS_PER_MINUTE);
    world.SetBuildingSite(BAKEHOUSE, bakePos, 0);
    this->BuildRoadForBlds(bakePos, hqPos);
    runDistribution(world);
    const auto& shopSite = *world.GetSpecObj<noBuildingSite>(shopPos);
    const auto& bakeSite = *world.GetSpecObj<noBuildingSite>(bakePos);
    BOOST_TEST(player().GetJobIncome(bakeSite) == player().GetWareDistribution().GetWorths().GetJobIncome(BAKEHOUSE));
    BOOST_TEST(player().GetJobIncome(bakeSite) > player().GetJobIncome(shopSite));
    BOOST_TEST(player().IsJobWanted(shopSite));
    BOOST_TEST(player().IsJobWanted(bakeSite));
    addSettlers(1);
    step();
    BOOST_TEST(!player().IsJobWanted(bakeSite));
    BOOST_TEST(player().IsJobWanted(shopSite));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(WarehousePortersComeLast, PopulationFixture)
{
    // T100, F-286 (Nutzer 2026-12-31): Nur den ersten Träger bekommt ein Lager immer sofort
    init(replaced(makeLua(), R"("Headquarters", porters = 0)", R"("Headquarters", porters = 3)"));
    auto& shop = place(SHOP, Position(-6, 0));
    BOOST_TEST(player().IsJobWanted(shop));
    // Waren ohne Ziel an einer Fahne: Arbeit für mehr als einen Träger
    noFlag& flag = *shop.GetFlag();
    for(unsigned i = 0; i < 8; ++i)
    {
        auto boards = std::make_unique<Ware>(GoodType::Boards, nullptr, &flag);
        boards->WaitAtFlag(&flag);
        player().IncreaseInventoryWare(GoodType::Boards, 1, WareSource::Added);
        flag.AddWare(std::move(boards));
    }
    RTTR_EXEC_TILL(3000, hq().GetPorterCrew()->NeedsFirst());
    saveAndLoad();
    BOOST_TEST(hq().GetPorterCrew()->NeedsFirst());
    const MapPoint shopPos = world.MakeMapPoint(hqPos + Position(-6, 0));
    const nobUsual& loadedShop = *world.GetSpecObj<nobUsual>(shopPos);
    addSettlers(1);
    RTTR_SKIP_GFS(100);
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(!hq().GetPorterCrew()->NeedsFirst());
    BOOST_TEST(player().IsJobWanted(loadedShop));
    // Der zweite geht in den Shop, erst der dritte wird wieder Träger
    addSettlers(1);
    step();
    BOOST_TEST(!player().IsJobWanted(loadedShop));
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 1u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(LongWaitingOrdersGetAPorterFirst, PopulationFixture)
{
    // F-289 „Wartegrenze für Lagerträger“ (Nutzer 2026-12-31: „Ja“): Wartet der älteste Auftrag eines Lagers seit
    // urgentDelay (2 Minuten), bekommt es den nächsten freien Siedler vor allen anderen Stellen, auch wenn es schon
    // einen Träger hat
    init(replaced(makeLua(), R"("Headquarters", porters = 0)", R"("Headquarters", porters = 3)"));
    BOOST_TEST(civ::getActiveContent().GetTransport().urgentDelay == 2u * GFS_PER_MINUTE);
    const auto& shop = place(SHOP, Position(-6, 0));
    const auto& farShop = place(SHOP, Position(20, 0));
    noFlag& flag = *farShop.GetFlag();
    const auto addBoards = [&](const unsigned count) {
        for(unsigned i = 0; i < count; ++i)
        {
            auto boards = std::make_unique<Ware>(GoodType::Boards, nullptr, &flag);
            boards->WaitAtFlag(&flag);
            player().IncreaseInventoryWare(GoodType::Boards, 1, WareSource::Added);
            flag.AddWare(std::move(boards));
        }
    };
    addBoards(8);
    // Den ersten bekommt es sofort
    RTTR_EXEC_TILL(3000, hq().GetPorterCrew()->NeedsFirst());
    addSettlers(1);
    RTTR_EXEC_TILL(200, hq().GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(!hq().GetPorterCrew()->NeedsFirst());
    // Der eine Träger schafft es nicht: Nach 2 Minuten ist das Lager zuerst dran
    RTTR_EXEC_TILL(4 * GFS_PER_MINUTE, hq().GetPorterCrew()->NeedsFirst());
    BOOST_TEST(player().IsJobWanted(shop));
    BOOST_TEST(player().IsJobWanted(farShop));
    addSettlers(1);
    RTTR_SKIP_GFS(100);
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 2u);
    BOOST_TEST(player().IsJobWanted(shop));
    BOOST_TEST(player().IsJobWanted(farShop));
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(HouseholdsNeedAsMuchAsTheirWaresGive, PopulationFixture)
{
    // Nutzer 2026-12-31: „Bei vollem Lager bekommt trotzdem kaum jemand etwas.“ Die Rechnung teilte den Bedarf an Wärme
    // durch das Mittel aller Waren, die Wärme bringen, auch derer, die es gar nicht gibt. Mit Fellen zu je 9 Wärme
    // galten so 2 Firewood als genug für 10 Einheiten
    init(replaced(makeLua(), R"(gives = 0.5)", R"(gives = 9)"));
    addSettlers(100);
    addWares(FIREWOOD, 2);
    // 100 Siedler brauchen mindestens 10 Wärme in 10 Minuten, und nur 2 Firewood sind da: mindestens x4
    for(unsigned i = 0; i < 20; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(player().GetWareDistribution().GetScarcity(FIREWOOD) >= 4u * civ::SCARCITY_UNIT);
}

BOOST_FIXTURE_TEST_CASE(SoldiersCanBeOrdered, PopulationFixture)
{
    // T100, F-287: 5 bestellt, im Lager 2 Schwerter, 5 Schilde und kein Beer: 3 Schwerter und 5 Beer mitbestellt
    init(makeLua());
    addSettlers(10);
    addWares(GoodType::Bread, 100);
    addWares(GoodType::Water, 100);
    addWares(GoodType::Sword, 2);
    addWares(GoodType::ShieldRomans, 5);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 10), true);
    step();
    // Der Regler der Rekrutierung steht auf 0
    stopRecruiting();
    const civ::WareDistribution& distribution = player().GetWareDistribution();
    this->ChangeSoldierOrders(5);
    BOOST_TEST(distribution.GetSoldierOrders() == 5u);
    BOOST_TEST(distribution.GetOrders(GoodType::Sword) == 3u);
    BOOST_TEST(distribution.GetOrders(GoodType::ShieldRomans) == 0u);
    BOOST_TEST(distribution.GetOrders(GoodType::Beer) == 5u);
    BOOST_TEST(distribution.GetOrdersForSoldiers(GoodType::Beer) == 5u);
    // Weniger Soldaten: Die übrigen Waren werden wieder abbestellt, eigene Bestellungen bleiben
    this->ChangeWareOrders(GoodType::Beer, 2);
    this->ChangeSoldierOrders(-2);
    BOOST_TEST(distribution.GetOrders(GoodType::Sword) == 1u);
    BOOST_TEST(distribution.GetOrders(GoodType::Beer) == 3u);
    this->ChangeWareOrders(GoodType::Beer, -3);
    // Von Hand abbestellt, die Soldaten brauchen es trotzdem
    civ::updateDistribution(world, 0);
    BOOST_TEST(distribution.GetOrders(GoodType::Beer) == 3u);
    // Alles da, aber kein Platz: Die Bestellung bleibt offen
    const unsigned soldiers = population().GetNumSoldiers();
    addWares(GoodType::Sword, 1);
    addWares(GoodType::Beer, 3);
    RTTR_SKIP_GFS(1000);
    civ::updateDistribution(world, 0);
    BOOST_TEST(population().GetNumSoldierPlaces() == soldiers);
    BOOST_TEST(population().GetNumSoldiers() == soldiers);
    BOOST_TEST(distribution.GetSoldierOrders() == 3u);
    BOOST_TEST(distribution.GetOrders(GoodType::Sword) == 0u);
    BOOST_TEST(distribution.GetOrders(GoodType::Beer) == 0u);
    saveAndLoad();
    BOOST_TEST(player().GetWareDistribution().GetSoldierOrders() == 3u);
    // Mit einem neuen Militärgebäude werden 2 rekrutiert, obwohl der Regler auf 0 steht
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(8, 0));
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    RTTR_SKIP_GFS(300);
    BOOST_TEST(population().GetNumSoldiers() == soldiers + 2u);
    BOOST_TEST(player().GetWareDistribution().GetSoldierOrders() == 1u);
    BOOST_TEST(population().GetNumSettlers() == 8u);
    BOOST_TEST(hq().GetNumRealWares(GoodType::Beer) == 1u);
    checkSettlers();
}

BOOST_FIXTURE_TEST_CASE(OrderedSoldiersGetTheirWaresTogether, PopulationFixture)
{
    // Schwert und Schild liegen im Hauptquartier, Beer in einem anderen Lager. Die Rekruten wohnen in einer Hütte
    init(replaced(makeLua(), R"("Headquarters", porters = 0)", R"("Headquarters", porters = 2)"));
    auto& hut = place<nobHouse>(HUT, Position(8, 0));
    moveIn(hut, 8);
    addWares(GoodType::Bread, 60);
    addWares(GoodType::Water, 60);
    addWares(GoodType::Sword, 2);
    addWares(GoodType::ShieldRomans, 2);
    hq().AddToInventory(PeopleCounts::make(Job::Private, 10), true);
    auto& storehouse = place<nobBaseWarehouse>(BuildingType::Storehouse, Position(0, 8));
    storehouse.AddToInventory(GoodCounts::make(GoodType::Beer, 2), true, WareSource::Added);
    step();
    stopRecruiting();
    auto& barracks = place<nobMilitary>(BuildingType::Barracks, Position(-8, 0));
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    const unsigned soldiers = population().GetNumSoldiers();
    this->ChangeSoldierOrders(2);
    BOOST_TEST(player().GetWareDistribution().GetOrders(GoodType::Beer) == 0u);
    RTTR_EXEC_TILL(6000, population().GetNumSoldiers() == soldiers + 2u);
    BOOST_TEST(player().GetWareDistribution().GetSoldierOrders() == 0u);
    BOOST_TEST(player().GetInventory()[GoodType::Beer] == 0u);
    checkSettlers();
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
    const unsigned atHome = home(hut).needs[FOOD].GetStock(), satisfaction = home(hut).satisfaction;
    const MapPoint hutPos = hut.GetPos();
    const auto numFetchers = home(hut).fetchers.size();
    saveAndLoad();
    const auto& loadedHut = *world.GetSpecObj<nobHouse>(hutPos);
    BOOST_TEST(population().GetNumSettlers() == settlers);
    BOOST_TEST(population().GetNumBeds() == beds);
    BOOST_TEST(home(loadedHut).needs[FOOD].GetStock() == atHome);
    BOOST_TEST(home(loadedHut).satisfaction == satisfaction);
    BOOST_TEST(home(loadedHut).fetchers.size() == numFetchers);
    BOOST_TEST(player().GetBuildingRegister().GetHouses().size() == 1u);
    checkSettlers();
    RTTR_SKIP_GFS(GFS_10_MINUTES);
    BOOST_TEST(population().GetNumSettlers() > settlers);
    checkSettlers();
}

BOOST_AUTO_TEST_SUITE_END()

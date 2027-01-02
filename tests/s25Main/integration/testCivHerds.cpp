// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Herds.h"
#include "civ/MapCodes.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/algorithm/string/replace.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>

// Höfe (T122 „Inhaltsupdate Nutztiere“, Nutzer 2027-01-01): mehrere Tierarten (breeds), das Klima der Tiere und die
// Weide
BOOST_AUTO_TEST_SUITE(CivHerdsSuite)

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

/// Ein Rinderhof: Kühe geben Milk, Zebus Hide. Beide fressen Hay oder weiden auf Grass
const std::string waresLua = R"(
rttr:AddWare{ name = "Hay", kind = "Forage", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Cow", climate = { temperature = {20, 60}, humidity = {30, 90} }, grazes = { "Grass" }, look = "Ham", transport = "Ham" }
rttr:AddWare{ name = "Zebu", climate = { temperature = {60, 100}, humidity = {10, 70} }, grazes = { "Grass" }, look = "Ham", transport = "Ham" }
rttr:AddWare{ name = "Milk", look = "Water", transport = "Water" }
rttr:AddWare{ name = "Hide", look = "Skins", transport = "Skins" }
rttr:AddAnimal{ name = "Aurochs", look = "Stag" }
rttr:AddAnimal{ name = "IndianAurochs", look = "Stag" }
rttr:AddMapObject{ name = "Grass", sizes = 4, look = "Granite1", regrow = 3000 }
rttr:SetPlantGrowth{ minYield = 0.5, bestFields = 8 }
)";
std::string farmLua(const std::string& capture, const std::string& recipes)
{
    return "rttr:AddWorkshop{ name = \"CattleHut\", size = \"large\", cost = { Boards = 1 }, look = \"PigFarm\", "
           "worker = { "
           "title = \"Breeder\", look = \"PigBreeder\" }, workTime = 50, waitTime = 400, capture = { count = 2, radius "
           "= 10, "
           + capture + " }, recipes = { " + recipes + " } }\n";
}
const std::string breeds =
  R"(breeds = { { ware = "Cow", animals = { "Aurochs" } }, { ware = "Zebu", animals = { "IndianAurochs" } } })";
const std::string cowRecipe =
  R"({ breed = "Cow", inputs = { { tags = "Forage", amount = 0.5, graze = true } }, outputs = { "Milk" } })";
const std::string zebuRecipe =
  R"({ breed = "Zebu", inputs = { { tags = "Forage", graze = true } }, outputs = { "Hide" } })";

// Ohne einen Weg zu Hay hätten weder Hay noch Milk und Hide einen Preis
const std::string mowerLua = R"(
rttr:AddWorkshop{ name = "Mower", size = "small", cost = { Boards = 1 }, look = "Sawmill", worker = { look = "Carpenter" }, workTime = 50,
    outputs = { "Hay" } })";

constexpr GoodType HAY = GoodType::Custom0;
const GoodType COW = getCustomGood(1);
const GoodType ZEBU = getCustomGood(2);
const GoodType MILK = getCustomGood(3);
const GoodType HIDE = getCustomGood(4);
constexpr BuildingType FARM = BuildingType::Custom0;

struct HerdFixture : public WorldWithGCExecution1P
{
    explicit HerdFixture(const std::string& wares = waresLua)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(
          loadLua(wares + farmLua("grazeRadius = 6, " + breeds, cowRecipe + ", " + zebuRecipe) + mowerLua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 20), true);
        civ::updateDistribution(world, 0);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    void stock(GoodType good, unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }
    unsigned inInventory(GoodType good) { return world.GetPlayer(0).GetInventory()[good]; }
    nobUsual& placeFarm(const Position offset = Position(4, 2))
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, FARM, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return *world.GetSpecObj<nobUsual>(pos);
    }
    /// Gras mit 4 Einheiten neben dem Hof
    MapPoint placeGrass(const nobUsual& farm)
    {
        const MapPoint pt = world.MakeMapPoint(farm.GetPos() + Position(3, 1));
        BOOST_TEST_REQUIRE((world.GetNO(pt)->GetType() == NodalObjectType::Nothing));
        world.SetNO(pt, new noDeposit(pt, 0, 3));
        return pt;
    }
    /// Der Spieler legt fest, wie sehr beide Waren fehlen (in Tausendsteln)
    void setNeeds(const unsigned milk, const unsigned hide)
    {
        for(const auto& [good, scarcity] : {std::make_pair(MILK, milk), std::make_pair(HIDE, hide)})
        {
            civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
            setting.autoValue = false;
            setting.manualScarcity = static_cast<uint16_t>(scarcity);
            setting.autoPause = false;
            setting.paused = false;
            BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
        }
        civ::updateDistribution(world, 0);
    }
    /// Die Gesamtverteilung rechnet mit wie in einer Partie
    void run(const unsigned gfs)
    {
        for(unsigned i = 0; i < gfs; ++i)
        {
            em.ExecuteNextGF();
            civ::runDistributions(world, em.GetCurrentGF());
        }
    }
    /// Überall dieses Klima
    void setClimate(const unsigned temperature, const unsigned humidity)
    {
        libsiedler2::ArchivItem_Map map;
        auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
        header->setWidth(world.GetWidth());
        header->setHeight(world.GetHeight());
        map.init(std::move(header));
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            map.setMapDataAt(libsiedler2::MapLayer::Unknown7, pt.x, pt.y, civ::CLIMATE_MARKER | temperature);
            map.setMapDataAt(libsiedler2::MapLayer::Unknown9, pt.x, pt.y, humidity);
            map.setMapDataAt(libsiedler2::MapLayer::Unknown10, pt.x, pt.y, civ::encodeZone(0));
        }
        auto climate = std::make_unique<civ::ClimateMap>();
        climate->Init(world, &map);
        world.SetClimate(std::move(climate));
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(BreedsFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(waresLua + farmLua("grazeRadius = 6, " + breeds, cowRecipe + ", " + zebuRecipe), desc));
    const civ::TechTree tree(desc);
    const civ::Content& content = tree.GetContent();
    const civ::LuaWork& work = *content.GetLuaWork(FARM);
    BOOST_TEST_REQUIRE(work.capture.has_value());
    BOOST_TEST_REQUIRE(work.capture->breeds.size() == 2u);
    BOOST_TEST((work.capture->breeds[1].ware == ZEBU));
    BOOST_TEST(work.capture->grazeRadius == 6u);
    BOOST_TEST(work.HasSeveralBreeds());
    BOOST_TEST(work.GetBreedOf(0) == 0u);
    BOOST_TEST(work.GetBreedOf(1) == 1u);
    // Jede Art hat ihren eigenen Platz für 2 Zuchttiere
    const auto& inputs = content.GetBuilding(FARM)->workDesc.inputs;
    BOOST_TEST(std::count_if(inputs.begin(), inputs.end(), [](const InputSlot& slot) { return slot.breeding; }) == 2);
    BOOST_TEST(helpers::contains_if(inputs, [](const InputSlot& slot) {
        return slot.breeding && slot.storage == 2u && slot.wares == std::vector<GoodType>{ZEBU};
    }));

    const auto isValid = [](const std::string& code) {
        WorldDescription other;
        if(!loadLua(code, other))
            return false;
        try
        {
            const civ::TechTree otherTree(other);
        } catch(const GameDataError&)
        {
            return false;
        }
        return true;
    };
    // Die einfache Schreibweise mit einer Art gilt weiter
    BOOST_TEST(isValid(waresLua + farmLua(R"(animals = { "Aurochs" }, ware = "Cow")", R"({ outputs = { "Milk" } })")));
    for(const std::string& invalid : {
          // Mehrere Arten: Jede Gruppe nennt ihre, und jede Art hat eine Gruppe
          farmLua(breeds, R"({ outputs = { "Milk" } })"),
          farmLua(breeds, R"({ breed = "Cow", outputs = { "Milk" } })"),
          farmLua(breeds, R"({ breed = "Cow", outputs = { "Milk" } }, { breed = "Hide", outputs = { "Hide" } })"),
          farmLua("breeds = { }", cowRecipe),
          // Weide: grazeRadius, graze am Eingang und grazes an der Ware gehören zusammen
          farmLua(breeds, cowRecipe + ", " + zebuRecipe),
          farmLua("grazeRadius = 6, " + breeds,
                  R"({ breed = "Cow", outputs = { "Milk" } }, { breed = "Zebu", outputs = { "Hide" } })"),
          farmLua("grazeRadius = 50, " + breeds, cowRecipe + ", " + zebuRecipe),
          // breed gibt es nur in einem Hof
          std::string(R"(rttr:AddWorkshop{ name = "Shop", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { look = "Carpenter" }, workTime = 50, recipes = { { breed = "Cow", outputs = { "Milk" } } } })"),
          std::string(R"(rttr:AddWare{ name = "Yak", grazes = { "Moss" }, look = "Ham", transport = "Ham" })"),
          std::string(
            R"(rttr:AddWare{ name = "Yak", climate = { temperature = {60, 20} }, look = "Ham", transport = "Ham" })"),
        })
    {
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!isValid(waresLua + invalid));
    }
}

BOOST_FIXTURE_TEST_CASE(AnimalsThriveInTheirClimate, HerdFixture)
{
    // Das Beispiel aus dem Konzept: Hof in der heißen Wüste (Temperatur 85, Feuchtigkeit 20). Die Kuh (20 bis 60) ist
    // 25 Punkte zu warm und 10 zu trocken, das Zebu (60 bis 100) bringt die volle Menge
    const civ::Content& content = world.GetTechTree().GetContent();
    const auto& herds = content.GetLuaWork(FARM)->capture->breeds;
    const auto yieldOf = [&](const unsigned breed) {
        return content.GetAnimalYield(herds[breed].care, world.GetClimate(), hqPos);
    };
    setClimate(85, 40);
    // 25 Punkte daneben: 100 % - 25/30 von 50 %
    BOOST_TEST(yieldOf(0) == 58u);
    BOOST_TEST(yieldOf(1) == 100u);
    setClimate(50, 50);
    BOOST_TEST(yieldOf(0) == 100u);
    BOOST_TEST(yieldOf(1) == 83u);
    // Weniger als die Hälfte wird es nie
    setClimate(0, 0);
    BOOST_TEST(yieldOf(1) == 50u);
}

BOOST_FIXTURE_TEST_CASE(FarmKeepsOneBreed, HerdFixture)
{
    // 2 Zebus im Lager, keine Kuh: Der Hof hält Zebus und macht nur Hide
    stock(ZEBU, 2);
    stock(HAY, 200);
    nobUsual& farm = placeFarm();
    RTTR_EXEC_TILL(10000, inInventory(HIDE) >= 1u);
    BOOST_TEST_REQUIRE(farm.GetBreed().has_value());
    BOOST_TEST(*farm.GetBreed() == 1u);
    BOOST_TEST(farm.GetNumMissingBreeders() == 0u);
    BOOST_TEST(hq().GetNumRealWares(ZEBU) == 0u);
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(inInventory(MILK) == 0u);
}

BOOST_FIXTURE_TEST_CASE(FarmHoldsWhatTheEconomyNeeds, HerdFixture)
{
    // Nutzer 2027-01-01: „Es sollte das gewählt werden, was am meisten für die Wirtschaft bringt unter Berücksichtigung
    // des Klimas.“ Hier ist es kalt (Temperatur 30): Die Kuh gedeiht voll, das Zebu nur halb. Hide fehlt aber viel mehr
    // als Milk: Der Hof nimmt Zebus
    setClimate(30, 50);
    stock(COW, 2);
    stock(ZEBU, 2);
    stock(HAY, 400);
    setNeeds(1000, 8000);
    nobUsual& farm = placeFarm();
    BOOST_TEST(farm.GetBreedYield(0) == 100u);
    BOOST_TEST(farm.GetBreedYield(1) == 50u);
    run(4000);
    BOOST_TEST_REQUIRE(farm.GetBreed().has_value());
    BOOST_TEST(*farm.GetBreed() == 1u);
    BOOST_TEST(hq().GetNumRealWares(ZEBU) == 0u);

    // Jetzt fehlt Milk mehr. Von Hide braucht die Wirtschaft weiter etwas: Erst nach 10 Minuten wechselt er zu Kühen
    const unsigned minute = EconomyStatistics::GetGFsPerMinute();
    setNeeds(8000, 1000);
    run(9 * minute);
    BOOST_TEST(*farm.GetBreed() == 1u);
    run(3 * minute);
    BOOST_TEST_REQUIRE(farm.GetBreed().has_value());
    BOOST_TEST(*farm.GetBreed() == 0u);
    run(2 * minute);
    BOOST_TEST(hq().GetNumRealWares(ZEBU) == 2u);
    BOOST_TEST(hq().GetNumRealWares(COW) == 0u);
    BOOST_TEST(inInventory(MILK) >= 1u);

    // Das Zebu brächte nur wenig mehr: Er bleibt bei den Kühen
    const auto worthOf = [&](const unsigned breed) {
        return static_cast<double>(civ::calcBreedWorth(world, farm, breed).value_or(0));
    };
    setNeeds(1000, 1000);
    const double ratio = worthOf(0) / worthOf(1);
    BOOST_TEST_REQUIRE(ratio > 0.5);
    setNeeds(1000, static_cast<unsigned>(1000 * ratio * 1.15));
    BOOST_TEST(worthOf(1) > worthOf(0));
    run(12 * minute);
    BOOST_TEST(*farm.GetBreed() == 0u);
}

BOOST_FIXTURE_TEST_CASE(FarmsChangeTheirBreedOneByOne, HerdFixture)
{
    // Zwei Höfe halten Zebus, dann fehlt Milk mehr: Zuerst wechselt einer, der andere frühestens 10 Minuten später
    stock(ZEBU, 4);
    stock(COW, 4);
    stock(HAY, 800);
    setNeeds(1000, 8000);
    nobUsual& first = placeFarm();
    nobUsual& second = placeFarm(Position(-5, 2));
    run(4000);
    BOOST_TEST_REQUIRE((first.GetBreed().has_value() && second.GetBreed().has_value()));
    BOOST_TEST_REQUIRE((*first.GetBreed() == 1u && *second.GetBreed() == 1u));
    const auto countCows = [&]() { return (first.GetBreed() == 0u ? 1u : 0u) + (second.GetBreed() == 0u ? 1u : 0u); };
    const unsigned minute = EconomyStatistics::GetGFsPerMinute();
    setNeeds(8000, 1000);
    run(13 * minute);
    BOOST_TEST(countCows() == 1u);
    run(13 * minute);
    BOOST_TEST(countCows() == 2u);
}

/// Hier wächst Gras alle 150 Sekunden (3000 GF) um eine Einheit nach
struct QuickGrassFixture : public HerdFixture
{
    QuickGrassFixture() : HerdFixture(boost::algorithm::replace_all_copy(waresLua, "regrow = 3000", "regrow = 150")) {}
};
BOOST_FIXTURE_TEST_CASE(GrassCostsNothing, QuickGrassFixture)
{
    // Ein Schritt dauert rund 450 GF, auf einem Gras wächst alle 3000 GF eine Einheit nach: 15 % des Futters je Gras.
    // Was die Herde auf der Weide findet, zählt nicht als Kosten
    nobUsual& farm = placeFarm();
    BOOST_TEST_REQUIRE(farm.GetStepGFs() * 100u / 3000u == 15u);
    civ::updateDistribution(world, 0);
    BOOST_TEST(farm.GetPastureShare(0) == 0u);
    const civ::Worth costs = civ::calcInputsWorth(world, farm, 1, farm.GetToolsInUse());
    BOOST_TEST_REQUIRE(costs > 0);
    placeGrass(farm);
    farm.UpdateSources();
    BOOST_TEST(farm.GetPastureShare(0) == 15u);
    BOOST_TEST(farm.GetPastureShare(1) == 15u);
    BOOST_TEST(civ::calcInputsWorth(world, farm, 1, farm.GetToolsInUse()) == costs * 85 / 100);
}

BOOST_FIXTURE_TEST_CASE(HerdGrazes, HerdFixture)
{
    // Kein Hay im Lager, aber Gras in der Nähe: Die Herde frisst es, 1 Einheit je Schritt der Zebus
    stock(ZEBU, 2);
    nobUsual& farm = placeFarm();
    const MapPoint grassPt = placeGrass(farm);
    bool wasOnPasture = false;
    RTTR_EXEC_TILL(
      20000, (wasOnPasture |= farm.HasWorker() && farm.GetWorker()->GetState() == nofBuildingWorker::State::Grazing,
              inInventory(HIDE) >= 4u));
    BOOST_TEST(wasOnPasture);
    const auto* grass = world.GetSpecObj<noDeposit>(grassPt);
    BOOST_TEST_REQUIRE(grass);
    // Abgeweidet, es wächst nach. Ohne Gras und Hay ruht der Hof, die Zebus leben weiter
    BOOST_TEST(grass->IsEmpty());
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(inInventory(HIDE) == 4u);
    BOOST_TEST(farm.GetNumMissingBreeders() == 0u);

    // Mit Hay geht es weiter
    stock(HAY, 10);
    RTTR_EXEC_TILL(20000, inInventory(HIDE) >= 8u);
    BOOST_TEST(inInventory(HAY) < 10u);
}

BOOST_FIXTURE_TEST_CASE(GrassBeforeHay, HerdFixture)
{
    // Solange Gras da ist, bleibt das Hay im Vorrat des Hofs: Er holt es, aber die Herde frisst zuerst draußen
    stock(ZEBU, 2);
    stock(HAY, 50);
    nobUsual& farm = placeFarm();
    const MapPoint grassPt = placeGrass(farm);
    RTTR_EXEC_TILL(10000, inInventory(HIDE) >= 1u);
    const unsigned hay = inInventory(HAY);
    RTTR_EXEC_TILL(10000, inInventory(HIDE) >= 3u);
    BOOST_TEST(inInventory(HAY) == hay);
    BOOST_TEST(!world.GetSpecObj<noDeposit>(grassPt)->IsEmpty());
}

BOOST_FIXTURE_TEST_CASE(HerdIsSaved, HerdFixture)
{
    stock(ZEBU, 2);
    nobUsual& farm = placeFarm();
    placeGrass(farm);
    const MapPoint pos = farm.GetPos();
    RTTR_EXEC_TILL(20000, farm.HasWorker() && farm.GetWorker()->GetState() == nofBuildingWorker::State::Grazing);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    const auto& loaded = *world.GetSpecObj<nobUsual>(pos);
    BOOST_TEST_REQUIRE(loaded.GetBreed().has_value());
    BOOST_TEST(*loaded.GetBreed() == 1u);
    BOOST_TEST((loaded.GetWorker()->GetState() == nofBuildingWorker::State::Grazing));
    RTTR_EXEC_TILL(10000, inInventory(HIDE) >= 2u);
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrConfig.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "ai/civ/MapProfile.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/MapCodes.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBreeder.h"
#include "figures/nofBuildingWorker.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "mapGenerator/RandomMap.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/MapLoader.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noTree.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <map>
#include <memory>
#include <set>

// Zivilisationsmodus: Tierarten aus Lua (rttr:AddAnimal), ihre Produkte beim Jäger, Tierzucht (capture) und Obstbäume,
// die niemand fällt
BOOST_AUTO_TEST_SUITE(CivAnimalsSuite)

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

/// Wolf (Haut), Elefant (3-facher Ertrag, dazu 2 Elfenbein), Schimpanse (nicht jagdbar), Wildschwein (Zucht). Eine
/// Werkstatt als Schweinezucht, ein Obstbaum mit Sammler
const std::string animalsLua = R"(
rttr:AddWare{ name = "WolfSkin", look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "Ivory", look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "Peach", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "PeachSapling", look = "Grain", transport = "Grain" }
rttr:AddAnimal{ name = "Wolf", title = "Grey Wolf", look = "Fox", tint = 0xA0A0A0 }
rttr:AddAnimal{ name = "Elephant", look = "Stag", yield = 3 }
rttr:AddAnimal{ name = "Chimpanzee", look = "Rabbit", huntable = false }
rttr:AddAnimal{ name = "WildBoar", look = "Fox" }
rttr:AddTree{ name = "PeachTree", look = "Cherry", sapling = "PeachSapling", fellable = false }
rttr:AddMapObject{ name = "PeachCrop", sizes = 4, look = "Granite1", guest = true, refill = 600 }
rttr:AddMapResource{ name = "Peaches", object = "PeachCrop", host = { "PeachTree" }, amount = 100 }
rttr:SetBuilding{ name = "Hunter", waitTime = 20, recipes = { { outputs = { "Meat", { "WolfSkin", animal = "Wolf" },
    { "Ivory", amount = 2, animal = { "Elephant" } } } } } }
rttr:SetBuilding{ name = "Forester", inputs = { "PeachSapling" }, waitTime = 20 }
rttr:AddWorkshop{ name = "BoarFarm", size = "large", cost = { Boards = 1 }, look = "PigFarm",
    worker = { title = "Breeder", look = "PigBreeder" }, workTime = 50, waitTime = 20,
    capture = { animals = { "WildBoar" }, count = 2, radius = 10, ware = "Ham" },
    recipes = { { inputs = { "Grain" }, outputs = { { "Ham", steps = 2 } } } } }
rttr:AddWorkshop{ name = "Picker", size = "small", cost = { Boards = 1 }, look = "Forester",
    worker = { title = "Picker", look = "Forester" }, workTime = 50, waitTime = 20, collect = { radius = 6 },
    recipes = { { object = "PeachCrop", outputs = { "Peach", { "PeachSapling", steps = 8 } } } } }
)";
constexpr GoodType WOLF_SKIN = GoodType::Custom0;
const GoodType IVORY = getCustomGood(1);
const GoodType PEACH = getCustomGood(2);
const GoodType PEACH_SAPLING = getCustomGood(3);
constexpr unsigned WOLF = civ::NUM_BUILTIN_ANIMAL_KINDS;
constexpr unsigned ELEPHANT = WOLF + 1u;
constexpr unsigned CHIMPANZEE = WOLF + 2u;
constexpr unsigned WILD_BOAR = WOLF + 3u;
constexpr unsigned PEACH_TREE = civ::NUM_BUILTIN_TREE_SPECIES;
constexpr BuildingType BOAR_FARM = BuildingType::Custom0;
const BuildingType PICKER = getCustomBuilding(1);

struct AnimalWorldFixture : public WorldWithGCExecution<1, 40, 40>
{
    AnimalWorldFixture()
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(animalsLua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 20), true);
        hq().AddToInventory(GoodCounts::make(GoodType::Bow, 1), true);
        hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 1), true);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    MapPoint placeBuilding(BuildingType bld, Position offset = Position(5, 2))
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
    void addAnimal(unsigned kind, Position offset)
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        world.AddFigure(pt, std::make_unique<noAnimal>(static_cast<uint8_t>(kind), pt)).StartLiving();
    }
    unsigned countAnimals(unsigned kind)
    {
        unsigned result = 0;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            for(const noBase& figure : world.GetFigures(pt))
            {
                if(figure.GetType() == NodalObjectType::Animal
                   && static_cast<const noAnimal&>(figure).GetKind() == kind)
                    ++result;
            }
        }
        return result;
    }
    /// numGFs lang lebt an offset ein Tier dieser Art (Tiere neben einer Straße sterben von selbst, dann kommt ein
    /// neues). Geht der Arbeiter des Gebäudes in dieser Zeit auf die Jagd?
    bool isHuntedWithin(const MapPoint bldPos, const std::vector<std::pair<unsigned, Position>>& animals,
                        unsigned numGFs)
    {
        const auto& bld = *world.GetSpecObj<nobUsual>(bldPos);
        for(unsigned gf = 0; gf < numGFs; gf += 10)
        {
            for(const auto& animal : animals)
            {
                if(countAnimals(animal.first) == 0u)
                    addAnimal(animal.first, animal.second);
            }
            RTTR_SKIP_GFS(10);
            if(bld.GetWorker() && bld.GetWorker()->GetState() == nofBuildingWorker::State::HunterChasing)
                return true;
        }
        return false;
    }
    unsigned countTrees(unsigned species)
    {
        unsigned result = 0;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            const auto* tree = world.GetSpecObj<noTree>(pt);
            if(tree && tree->GetSpecies() == species)
                ++result;
        }
        return result;
    }
    void placeTree(Position offset, unsigned species)
    {
        const MapPoint pt = world.MakeMapPoint(hqPos + offset);
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noTree(pt, static_cast<unsigned char>(species), 3));
    }
    void setPaused(GoodType good, bool paused)
    {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = paused;
        this->SetWareDistribution({{good, setting}});
        civ::updateDistribution(world, 0);
    }
    void saveAndLoad()
    {
        SerializedGameData sgd;
        sgd.MakeSnapshot(*game);
        MockLocalGameState lgs;
        em.Clear();
        world.Unload();
        sgd.ReadSnapshot(*game, lgs);
        civ::startGame(world);
        // Noch einmal gespeichert: dieselben Daten
        SerializedGameData sgd2;
        sgd2.MakeSnapshot(*game);
        BOOST_TEST(sgd.GetLength() == sgd2.GetLength());
    }
};
struct NoWorldCreator
{
    explicit NoWorldCreator(const MapExtent&) {}
    bool operator()(GameWorldBase&) { return true; }
};
using UninitializedWorldFixture = WorldFixture<NoWorldCreator, 2>;
} // namespace

BOOST_AUTO_TEST_CASE(AnimalKindsFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(animalsLua, desc));
    const civ::TechTree techTree(desc);
    const civ::Content& content = techTree.GetContent();
    const auto& kinds = content.GetAnimalKinds();
    BOOST_TEST_REQUIRE(kinds.size() == civ::NUM_BUILTIN_ANIMAL_KINDS + 4u);
    // Die eingebauten mit den Nummern von Species
    BOOST_TEST(kinds[static_cast<unsigned>(Species::Stag)].name == "Stag");
    BOOST_TEST(!kinds[static_cast<unsigned>(Species::Duck)].huntable);
    BOOST_TEST(content.FindAnimalKinds("Rabbit").size() == 2u);
    BOOST_TEST(content.FindAnimalKinds("Dragon").empty());
    BOOST_TEST(kinds[WOLF].name == "Wolf");
    BOOST_TEST(kinds[WOLF].title == "Grey Wolf");
    BOOST_TEST((kinds[WOLF].look == Species::Fox));
    BOOST_TEST(kinds[WOLF].tint == 0xA0A0A0u);
    BOOST_TEST(kinds[WOLF].yield == 100u);
    BOOST_TEST(kinds[WOLF].huntable);
    BOOST_TEST(kinds[ELEPHANT].title == "Elephant");
    BOOST_TEST(kinds[ELEPHANT].yield == 300u);
    BOOST_TEST(!kinds[CHIMPANZEE].huntable);
    BOOST_TEST(helpers::contains(content.GetSignature(), std::string("A:Wolf")));

    const auto& products = content.GetProducts(BuildingType::Hunter)->recipes.at(0).products;
    BOOST_TEST_REQUIRE(products.size() == 3u);
    BOOST_TEST(products[0].animals.empty());
    BOOST_TEST(products[1].animals == std::vector<unsigned>{WOLF}, boost::test_tools::per_element());
    BOOST_TEST(products[1].AppliesTo(std::nullopt, WOLF));
    BOOST_TEST(!products[1].AppliesTo(std::nullopt, ELEPHANT));
    BOOST_TEST(!products[1].AppliesTo(std::nullopt));

    // Zucht: ein eigener Eingang für 2 Zuchttiere, den kein Arbeitsschritt verbraucht
    const civ::LuaWork* work = content.GetLuaWork(BOAR_FARM);
    BOOST_TEST_REQUIRE(work);
    BOOST_TEST_REQUIRE(work->capture.has_value());
    BOOST_TEST_REQUIRE(work->capture->breeds.size() == 1u);
    BOOST_TEST(work->capture->breeds[0].animals == std::vector<unsigned>{WILD_BOAR}, boost::test_tools::per_element());
    BOOST_TEST(work->capture->count == 2u);
    BOOST_TEST(work->capture->radius == 10u);
    const auto& inputs = content.GetBuilding(BOAR_FARM)->workDesc.inputs;
    BOOST_TEST_REQUIRE(inputs.size() == 2u);
    BOOST_TEST(!inputs[0].breeding);
    BOOST_TEST(inputs[1].breeding);
    BOOST_TEST(inputs[1].storage == 2u);
    BOOST_TEST(helpers::contains(inputs[1].wares, GoodType::Ham));

    // Obstbaum: niemand fällt ihn
    BOOST_TEST(!content.IsFellable(PEACH_TREE));
    BOOST_TEST((content.GetTreeOfSapling(PEACH_SAPLING) == PEACH_TREE));
}

BOOST_AUTO_TEST_CASE(InvalidAnimals)
{
    const std::string farm =
      R"(rttr:AddWorkshop{ name = "Farm2", size = "large", cost = { Boards = 1 }, look = "PigFarm",
        worker = { title = "Breeder", look = "PigBreeder" }, workTime = 50, )";
    for(
      const std::string& lua : std::vector<std::string>{
        R"(rttr:AddAnimal{ name = "Wolf", look = "Dog" })", R"(rttr:AddAnimal{ name = "Wolf" })",
        R"(rttr:AddAnimal{ name = "Stag", look = "Stag" })", R"(rttr:AddAnimal{ name = "Rabbit", look = "Stag" })",
        R"(rttr:AddAnimal{ name = "Wolf", look = "Fox" } rttr:AddAnimal{ name = "Wolf", look = "Fox" })",
        R"(rttr:AddAnimal{ name = "Wolf", look = "Fox", yield = 0 })",
        R"(rttr:AddAnimal{ name = "Wolf", look = "Fox", yield = 9 })",
        R"(rttr:AddAnimal{ name = "Wolf", look = "Fox", teeth = 9 })",
        // animal nur beim Jäger, nur mit bekannten Arten
        R"(rttr:SetBuilding{ name = "Hunter", recipes = { { outputs = { "Meat", { "Ham", animal = "Wolf" } } } } })",
        R"(rttr:SetBuilding{ name = "Woodcutter", recipes = { { outputs = { "Wood", { "Ham", animal = "Stag" } } } } })",
        R"(rttr:SetBuilding{ name = "Hunter", recipes = { { outputs = { "Meat", { "Ham", tree = "Pine" } } } } })",
        // capture: nur im Gebäude, bekannte Tiere, eine Ware, die kein Eingang ist
        farm + R"(outputs = { "Ham" }, capture = { animals = { "Wolf" }, radius = 5, ware = "Ham" } })",
        farm + R"(outputs = { "Ham" }, capture = { animals = { "Duck" }, radius = 5, ware = "Ham" } })",
        farm + R"(outputs = { "Ham" }, capture = { animals = { "Stag" }, radius = 21, ware = "Ham" } })",
        farm + R"(outputs = { "Ham" }, capture = { animals = { "Stag" }, radius = 5, count = 0, ware = "Ham" } })",
        farm + R"(outputs = { "Ham" }, capture = { animals = { "Stag" }, radius = 5 } })",
        farm
          + R"(inputs = { "Ham" }, outputs = { "Meat" }, capture = { animals = { "Stag" }, radius = 5, ware = "Ham" } })",
        R"(rttr:SetBuilding{ name = "Quarry", capture = { animals = { "Stag" }, radius = 5, ware = "Ham" } })",
        R"(rttr:SetBuilding{ name = "Storehouse", capture = { animals = { "Stag" }, radius = 5, ware = "Ham" } })",
        // Ein Baum, den niemand fällt, hat kein Holz
        R"(rttr:AddTree{ name = "Peach", look = "Cherry", wood = "Wood", fellable = false })"})
    {
        BOOST_TEST_INFO(lua);
        WorldDescription desc;
        bool failed = !loadLua(lua, desc);
        if(!failed)
        {
            try
            {
                const civ::Content content(desc);
            } catch(const std::exception&)
            {
                failed = true;
            }
        }
        BOOST_TEST(failed);
    }
}

BOOST_AUTO_TEST_CASE(MapCodesOfAnimals)
{
    BOOST_TEST(!civ::decodeAnimal(0));
    for(uint8_t code = 1; code <= 6; ++code)
        BOOST_TEST(!civ::decodeAnimal(code));
    BOOST_TEST(!civ::decodeAnimal(0xFF));
    for(unsigned i = 0; i < civ::MAX_CUSTOM_ANIMALS; ++i)
        BOOST_TEST((civ::decodeAnimal(civ::encodeAnimal(i)) == i));
}

BOOST_FIXTURE_TEST_CASE(HunterBringsTheProductsOfTheSpecies, AnimalWorldFixture)
{
    const MapPoint bldPos = placeBuilding(BuildingType::Hunter);
    const unsigned meat = countInHQ(GoodType::Meat);
    addAnimal(WOLF, Position(4, 6));
    // Ein Wolf: 1 Fleisch, 1 Haut. Gespeichert und geladen, während er ihn trägt
    const auto& hunter = *world.GetSpecObj<nobUsual>(bldPos);
    RTTR_EXEC_TILL(20000, hunter.GetWorker()
                            && hunter.GetWorker()->GetState() == nofBuildingWorker::State::HunterEviscerating);
    saveAndLoad();
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Meat) == meat + 1u && countInHQ(WOLF_SKIN) == 1u);
    BOOST_TEST(countAnimals(WOLF) == 0u);
    // Ein Elefant: 3 Fleisch (yield), aber 2 Elfenbein (feste Menge), keine Wolfshaut
    addAnimal(ELEPHANT, Position(4, 6));
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Meat) == meat + 4u && countInHQ(IVORY) == 2u);
    // Den Schimpansen jagt er nie
    BOOST_TEST(!isHuntedWithin(bldPos, {{CHIMPANZEE, Position(6, 5)}}, 5000));
    BOOST_TEST(countInHQ(GoodType::Meat) == meat + 4u);
    BOOST_TEST(countInHQ(IVORY) == 2u);
    BOOST_TEST(countInHQ(WOLF_SKIN) == 1u);
}

BOOST_FIXTURE_TEST_CASE(HunterTakesOnlyWantedSpecies, AnimalWorldFixture)
{
    // Kein Fleisch und kein Elfenbein gebraucht, nur die Wolfshaut: Er lässt Hirsch und Elefant leben
    setPaused(GoodType::Meat, true);
    setPaused(IVORY, true);
    setPaused(WOLF_SKIN, false);
    BOOST_TEST(civ::isAnimalWanted(world, 0, WOLF));
    BOOST_TEST(!civ::isAnimalWanted(world, 0, ELEPHANT));
    BOOST_TEST(!civ::isAnimalWanted(world, 0, static_cast<unsigned>(Species::Stag)));
    const MapPoint bldPos = placeBuilding(BuildingType::Hunter);
    const nobUsual& hunter = *world.GetSpecObj<nobUsual>(bldPos);
    BOOST_TEST(!hunter.IsProductionStopped());
    const std::vector<std::pair<unsigned, Position>> unwanted = {
      {ELEPHANT, Position(6, 5)}, {static_cast<unsigned>(Species::Stag), Position(3, 6)}};
    BOOST_TEST(!isHuntedWithin(bldPos, unwanted, 5000));
    BOOST_TEST_REQUIRE(hunter.HasWorker());
    BOOST_TEST(isHuntedWithin(bldPos, {{WOLF, Position(4, 6)}}, 5000));
    RTTR_EXEC_TILL(20000, countInHQ(WOLF_SKIN) == 1u);
    // Auch die Haut ist angehalten: Das Gebäude steht
    setPaused(WOLF_SKIN, true);
    BOOST_TEST(hunter.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(BreederCatchesHisAnimals, AnimalWorldFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Grain, 20), true);
    BOOST_TEST_REQUIRE(countInHQ(GoodType::Ham) == 0u);
    MapPoint bldPos = placeBuilding(BOAR_FARM);
    const auto farm = [&]() -> nobUsual& { return *world.GetSpecObj<nobUsual>(bldPos); };
    BOOST_TEST(farm().GetNumMissingBreeders() == 2u);
    BOOST_TEST(farm().GetNumBreedersToCatch() == 2u);
    // Ohne Wildschwein arbeitet er nicht. Das Getreide holt er noch nicht: Vor der Zucht braucht er es nicht
    BOOST_TEST(!isHuntedWithin(bldPos, {{WOLF, Position(6, 5)}}, 4000));
    BOOST_TEST_REQUIRE(farm().GetWorker());
    BOOST_TEST((farm().GetWorker()->GetGOT() == GO_Type::NofBreeder));
    BOOST_TEST(farm().GetNumWares(0) == 0u);
    BOOST_TEST(countInHQ(GoodType::Ham) == 0u);

    addAnimal(WILD_BOAR, Position(6, 6));
    // Gespeichert und geladen auf dem Weg zum Tier und mit dem Tier auf dem Weg nach Hause
    using State = nofBuildingWorker::State;
    RTTR_EXEC_TILL(20000, farm().GetWorker()->GetState() == State::HunterChasing);
    saveAndLoad();
    RTTR_EXEC_TILL(20000, farm().GetWorker()->GetState() == State::HunterEviscerating);
    saveAndLoad();
    RTTR_EXEC_TILL(20000, farm().GetWorker()->GetState() == State::WalkingHome);
    saveAndLoad();
    RTTR_EXEC_TILL(5000, farm().GetNumMissingBreeders() == 1u);
    BOOST_TEST(world.GetPlayer(0).GetInventory().goods[GoodType::Ham] == 1u);
    BOOST_TEST(isHuntedWithin(bldPos, {{WILD_BOAR, Position(6, 6)}}, 5000));
    RTTR_EXEC_TILL(20000, farm().GetNumMissingBreeders() == 0u);
    // Jetzt züchtet er mit dem Getreide, das er holt. Die Zuchttiere bleiben, ein weiteres Wildschwein fängt er nicht
    BOOST_TEST(!isHuntedWithin(bldPos, {{WILD_BOAR, Position(6, 6)}}, 5000));
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Ham) >= 3u);
    BOOST_TEST(farm().GetNumWares(1) == 2u);
    BOOST_TEST(farm().GetNumMissingBreeders() == 0u);
}

BOOST_FIXTURE_TEST_CASE(BreederTakesAnimalsFromTheWarehouse, AnimalWorldFixture)
{
    // Liegen 2 Tiere im Lager, bestellt die Zucht sie und fängt nichts
    hq().AddToInventory(GoodCounts::make(GoodType::Grain, 20), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Ham, 10), true);
    const unsigned ham = countInHQ(GoodType::Ham);
    addAnimal(WILD_BOAR, Position(6, 6));
    const MapPoint bldPos = placeBuilding(BOAR_FARM);
    const auto& farm = *world.GetSpecObj<nobUsual>(bldPos);
    RTTR_EXEC_TILL(5000, farm.GetNumBreedersToCatch() == 0u);
    BOOST_TEST(countInHQ(GoodType::Ham) == ham - 2u);
    // Er geht nie hinaus (das Tier zu zählen reicht nicht: Tiere, die nicht weiterkommen, sterben von selbst)
    using State = nofBuildingWorker::State;
    bool leftTheHouse = false;
    for(unsigned gf = 0; gf < 10000 && countInHQ(GoodType::Ham) < ham; ++gf)
    {
        RTTR_SKIP_GFS(1);
        leftTheHouse |= farm.GetWorker()->GetState() == State::HunterChasing;
    }
    BOOST_TEST(farm.GetNumMissingBreeders() == 0u);
    BOOST_TEST(countInHQ(GoodType::Ham) == ham);
    BOOST_TEST(!leftTheHouse);
}

BOOST_FIXTURE_TEST_CASE(ForesterPlantsAnOrchardOnlyForItsPicker, AnimalWorldFixture)
{
    hq().AddToInventory(GoodCounts::make(PEACH_SAPLING, 30), true);
    const nobUsual& forester = *world.GetSpecObj<nobUsual>(placeBuilding(BuildingType::Forester, Position(5, 2)));
    // Ohne Sammler in der Nähe pflanzt er keine Pfirsichbäume: Niemand fiele sie
    BOOST_TEST(!civ::isSaplingWantedBy(world, forester, PEACH_SAPLING));
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(countTrees(PEACH_TREE) == 0u);
    placeBuilding(PICKER, Position(-5, 2));
    BOOST_TEST(!civ::isSaplingWantedBy(world, forester, PEACH_SAPLING)); // zu weit weg
    placeBuilding(PICKER, Position(2, 4));
    BOOST_TEST(civ::isSaplingWantedBy(world, forester, PEACH_SAPLING));
    civ::updateDistribution(world, 0);
    BOOST_TEST(!forester.IsProductionStopped());
    // Er pflanzt, aber höchstens MAX_ORCHARD_TREES
    RTTR_EXEC_TILL(60000, countTrees(PEACH_TREE) >= 5u);
    RTTR_SKIP_GFS(60000);
    BOOST_TEST(countTrees(PEACH_TREE) <= civ::MAX_ORCHARD_TREES);
    BOOST_TEST(countTrees(PEACH_TREE) >= 5u);
    // Der Sammler erntet, die Bäume stehen noch
    BOOST_TEST(countInHQ(PEACH) > 0u);
}

BOOST_FIXTURE_TEST_CASE(AIKnowsAnimalsAndBreeding, AnimalWorldFixture)
{
    const civai::EconomyGraph graph(world);
    const auto& recipes = graph.GetRecipes();
    // Jäger: Haut und Elfenbein kommen nur von einem Teil der Tiere (13 Arten, eine davon nicht jagdbar, dazu die Ente)
    const auto hunter = std::find_if(recipes.begin(), recipes.end(),
                                     [](const civai::Recipe& r) { return r.building == BuildingType::Hunter; });
    BOOST_TEST_REQUIRE((hunter != recipes.end()));
    BOOST_TEST((hunter->outputs == std::vector<GoodType>{GoodType::Meat}));
    BOOST_TEST((hunter->byproducts == std::vector<GoodType>{WOLF_SKIN, IVORY}));
    BOOST_TEST_REQUIRE(hunter->byproductShares.size() == 2u);
    BOOST_TEST(hunter->byproductShares[0] < 20u);
    BOOST_TEST(hunter->byproductShares[0] > 0u);
    // Zucht: Die Zuchttiere sind kein Eingang des Rezepts
    const auto farm =
      std::find_if(recipes.begin(), recipes.end(), [](const civai::Recipe& r) { return r.building == BOAR_FARM; });
    BOOST_TEST_REQUIRE((farm != recipes.end()));
    BOOST_TEST((farm->inputWares == std::vector<GoodType>{GoodType::Grain}));
    // Wildtiere, die eine Zucht fangen könnte
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(5, 2));
    BOOST_TEST(civai::MapProfile::CountBreeders(world, pt, BOAR_FARM, 0) == 0u);
    addAnimal(WILD_BOAR, Position(6, 5));
    addAnimal(WOLF, Position(6, 5));
    addAnimal(WILD_BOAR, Position(-15, 5)); // zu weit weg
    BOOST_TEST(civai::MapProfile::CountBreeders(world, pt, BOAR_FARM, 0) == 1u);
}

BOOST_FIXTURE_TEST_CASE(GeneratedMapHasTheAnimalsOfItsZones, UninitializedWorldFixture)
{
    using namespace rttr::mapGenerator;
    // Mit allen Daten des Spiels: Karte erzeugen, laden, spielen. Alle Tiere, auch die später entstandenen, und alle
    // Bäume gehören zur Zone ihres Baums oder zu einer Nachbarzone (Tiere laufen)
    WorldDescription civDesc;
    {
        GameDataLoader loader(civDesc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
        BOOST_TEST_REQUIRE(loader.Load());
    }
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(civDesc));
    WorldDescription worldDesc;
    loadGameData(worldDesc);
    MapSettings settings;
    settings.size = MapExtent(128, 128);
    settings.numPlayers = 2;
    RandomUtility rnd(7);
    const Map map = GenerateRandomMap(rnd, worldDesc, settings);
    const libsiedler2::Archiv archive = map.CreateArchiv();
    MapLoader loader(world);
    BOOST_TEST_REQUIRE(
      loader.Load(*static_cast<const libsiedler2::ArchivItem_Map*>(archive[0]), Exploration::Disabled));
    const civ::Content& content = world.GetTechTree().GetContent();
    BOOST_TEST_REQUIRE(world.GetClimate().HasClimate());
    std::set<std::string> allowed;
    unsigned numAnimals = 0, numCustom = 0, numTrees = 0;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        const MapZonePackageDesc* package = civ::getZonePackage(world, pt);
        BOOST_TEST_REQUIRE(package);
        if(const auto* tree = world.GetSpecObj<noTree>(pt))
        {
            ++numTrees;
            const std::string name = content.GetTreeSpecies(tree->GetSpecies())->name;
            BOOST_TEST_REQUIRE(
              helpers::contains_if(package->trees, [&](const auto& entry) { return entry.first == name; }));
        }
        for(const noBase& figure : world.GetFigures(pt))
        {
            if(figure.GetType() != NodalObjectType::Animal)
                continue;
            ++numAnimals;
            const unsigned kind = static_cast<const noAnimal&>(figure).GetKind();
            numCustom += kind >= civ::NUM_BUILTIN_ANIMAL_KINDS ? 1u : 0u;
            BOOST_TEST_REQUIRE(helpers::contains_if(package->animals, [&](const auto& entry) {
                return helpers::contains(content.FindAnimalKinds(entry.first), kind);
            }));
        }
    }
    BOOST_TEST(numTrees > 100u);
    BOOST_TEST(numAnimals > 50u);
    BOOST_TEST(numCustom > 20u);
}

BOOST_AUTO_TEST_CASE(ShippedSpeciesFitTogether)
{
    // Die Daten des Spiels: Jeder Name in den Zonenpaketen ist bekannt, jede neue Art kommt vor, in jedem Klima jeder
    // Zone gibt es Holz, jede Frucht hat einen Baum und einen Sammler, jede Feldpflanze ihr Saatgut
    WorldDescription worldDesc;
    loadGameData(worldDesc);
    WorldDescription civDesc;
    GameDataLoader loader(civDesc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree techTree(civDesc);
    const civ::Content& content = techTree.GetContent();
    std::set<unsigned> usedTrees, usedAnimals;
    std::map<std::string, std::set<std::string>> zonesOf;
    for(const MapZoneDesc& zone : worldDesc.mapGen.zones)
    {
        for(const MapZonePackageDesc& package : zone.packages)
        {
            BOOST_TEST_CONTEXT(zone.name << " " << package.name)
            {
                bool hasGame = false;
                unsigned fellable = 0, unfellable = 0;
                for(const auto& entry : package.trees)
                {
                    BOOST_TEST_INFO(entry.first);
                    const auto species = content.FindTreeSpecies(entry.first);
                    BOOST_TEST_REQUIRE(species.has_value());
                    usedTrees.insert(*species);
                    zonesOf[entry.first].insert(zone.name);
                    (content.IsFellable(*species) ? fellable : unfellable) += entry.second;
                }
                for(const auto& entry : package.animals)
                {
                    BOOST_TEST_INFO(entry.first);
                    const std::vector<unsigned> kinds = content.FindAnimalKinds(entry.first);
                    BOOST_TEST_REQUIRE(!kinds.empty());
                    usedAnimals.insert(kinds.begin(), kinds.end());
                    zonesOf[entry.first].insert(zone.name);
                    hasGame |= content.GetAnimalKind(kinds.front())->huntable;
                }
                // Holz überall, und höchstens etwa jeder 8. Baum bleibt für immer stehen (sonst wäre dort nie Bauland)
                BOOST_TEST(fellable > 0u);
                BOOST_TEST(unfellable * 7u <= fellable);
                BOOST_TEST(hasGame);
            }
        }
        // Für jedes Klima gilt ein Paket, sonst blieben dort Bäume und Tiere aus
        for(unsigned temperature = 0; temperature <= 100; ++temperature)
        {
            for(unsigned humidity = 0; humidity <= 100; ++humidity)
            {
                for(const unsigned height : {0u, 50u, 100u})
                {
                    if(!helpers::contains_if(zone.packages, [&](const auto& package) {
                           return package.climate.matches(temperature, humidity, height);
                       }))
                        BOOST_ERROR(zone.name << ": nothing for temperature " << temperature << ", humidity "
                                              << humidity << ", height " << height);
                }
            }
        }
    }
    for(unsigned i = 0; i < content.GetTreeSpecies().size(); ++i)
    {
        BOOST_TEST_INFO(content.GetTreeSpecies()[i].name);
        BOOST_TEST(usedTrees.count(i) == 1u);
    }
    for(unsigned i = civ::NUM_BUILTIN_ANIMAL_KINDS; i < content.GetAnimalKinds().size(); ++i)
    {
        BOOST_TEST_INFO(content.GetAnimalKinds()[i].name);
        BOOST_TEST(usedAnimals.count(i) == 1u);
    }
    // Regel des Nutzers (12 000 Jahre): Jede Art steht nur in Zonen, in denen sie oder ihre wilde Stammform schon vor
    // 12 000 Jahren lebte. Die Tabelle nennt alle Zonen, in denen eine Art stehen darf, nicht alle, in denen sie steht
    // (Lücken sind gewollt). Eine neue Art braucht hier einen Eintrag
    const std::set<std::string> north = {"Europa", "Orient", "Asia", "Northamerica"};
    const std::set<std::string> africa = {"Africa"}, asia = {"Asia"}, australia = {"Australia"}, europe = {"Europa"},
                                northAmerica = {"Northamerica"}, oceania = {"Ozeanien"}, orient = {"Orient"},
                                southAmerica = {"Southamerica"}, everywhere;
    const std::map<std::string, std::set<std::string>> homes = {
      // Bäume
      {"Oak", north},
      {"Pine", north},
      {"Fir", north},
      {"Birch", north},
      {"Linden", north},
      {"Cherry", north},
      {"Cypress", {"Europa", "Orient", "Asia", "Northamerica", "Africa"}},
      {"Palm1", everywhere},
      {"Palm2", everywhere},
      {"Pineapple", southAmerica},
      {"HazelTree", north},
      {"CrabAppleTree", north},
      {"DatePalm", {"Orient", "Africa"}},
      {"OliveTree", {"Orient", "Europa", "Africa"}},
      {"BaobabTree", {"Africa", "Australia"}},
      {"KolaTree", africa},
      {"PeachTree", asia},
      {"MulberryTree", asia},
      {"SugarMaple", northAmerica},
      {"PecanTree", northAmerica},
      {"BrazilNutTree", southAmerica},
      {"CacaoTree", southAmerica},
      {"BreadfruitTree", oceania},
      {"CoconutPalm", {"Ozeanien", "Asia"}},
      {"MacadamiaTree", australia},
      {"WattleTree", australia},
      {"MahoganyTree", africa},
      {"AcaciaTree", {"Africa", "Orient"}},
      {"RubberTree", {"Africa", "Southamerica", "Northamerica"}},
      {"AraucariaTree", {"Southamerica", "Ozeanien", "Australia"}},
      {"SouthernBeech", {"Southamerica", "Ozeanien", "Australia"}},
      {"SagoPalm", oceania},
      {"KauriTree", {"Ozeanien", "Australia"}},
      {"EucalyptusTree", {"Australia", "Ozeanien"}},
      {"CiderGum", australia},
      {"CypressPine", {"Australia", "Ozeanien"}},
      {"GrassTree", australia},
      // Tiere
      {"Duck", everywhere},
      {"Deer", {"Europa", "Orient", "Asia", "Northamerica", "Southamerica"}},
      {"Stag", north},
      {"Rabbit", {"Europa", "Orient", "Asia", "Northamerica", "Africa"}},
      {"Fox", {"Europa", "Orient", "Asia", "Northamerica", "Africa"}},
      {"Sheep", {"Orient", "Asia", "Northamerica"}},
      {"WildBoar", {"Europa", "Orient", "Asia", "Africa"}},
      {"Aurochs", {"Europa", "Orient", "Asia", "Africa"}},
      {"Wolf", north},
      {"Bear", north},
      {"Beaver", north},
      {"Reindeer", {"Europa", "Asia", "Northamerica"}},
      {"GiantDeer", {"Europa", "Asia"}},
      {"Gazelle", {"Orient", "Africa", "Asia"}},
      {"WildGoat", orient},
      {"Lion", {"Orient", "Africa", "Asia"}},
      {"Elephant", {"Africa", "Asia"}},
      {"Rhino", {"Africa", "Asia"}},
      {"Leopard", {"Africa", "Asia", "Orient"}},
      {"Antelope", {"Africa", "Asia"}},
      {"Ostrich", {"Africa", "Orient", "Asia"}},
      {"GiantBuffalo", africa},
      {"ElephantBird", africa},
      {"GiantLemur", africa},
      {"GuineaFowl", africa},
      // Orient: der Asiatische Wildesel (Nutzer 2026-12-28)
      {"WildAss", {"Africa", "Orient"}},
      {"Chimpanzee", africa},
      {"Tiger", {"Asia", "Orient"}},
      {"WaterBuffalo", asia},
      {"Junglefowl", asia},
      {"Bison", northAmerica},
      {"Turkey", northAmerica},
      {"Mammoth", {"Northamerica", "Asia"}},
      {"AmericanHorse", northAmerica},
      {"WildHorse", {"Europa", "Asia"}},
      {"WildRabbit", europe},
      {"GreylagGoose", {"Europa", "Asia"}},
      {"SwanGoose", asia},
      {"RockDove", {"Europa", "Orient", "Asia", "Africa"}},
      {"Wildcat", {"Orient", "Africa"}},
      {"WildDromedary", orient},
      {"IndianAurochs", asia},
      {"WildYak", asia},
      {"Banteng", asia},
      {"Gaur", asia},
      {"WildBactrianCamel", asia},
      {"Vicuna", southAmerica},
      // auch in Mittelamerika (Northamerica) heimisch, dort aber nicht eingetragen
      {"MuscovyDuck", {"Southamerica", "Northamerica"}},
      {"Mastodon", northAmerica},
      {"GroundSloth", {"Northamerica", "Southamerica"}},
      {"Camelops", northAmerica},
      {"Guanaco", southAmerica},
      {"Jaguar", {"Southamerica", "Northamerica"}},
      {"Capybara", southAmerica},
      {"GuineaPig", southAmerica},
      {"Megatherium", southAmerica},
      {"Glyptodon", southAmerica},
      {"Toxodon", southAmerica},
      {"Cassowary", {"Ozeanien", "Australia"}},
      {"Cuscus", {"Ozeanien", "Australia"}},
      {"TreeKangaroo", {"Ozeanien", "Australia"}},
      {"Moa", oceania},
      {"HornedTurtle", {"Ozeanien", "Australia"}},
      {"Kangaroo", australia},
      {"Emu", australia},
      {"Possum", australia},
      {"Crocodile", {"Australia", "Ozeanien", "Asia", "Africa"}},
      {"Thylacine", australia},
      // Feldpflanzen und andere Vorkommen, die leben
      {"PapyrusDeposit", {"Africa", "Orient"}},
      {"HempDeposit", asia},
      {"LinDeposit", {"Europa", "Orient"}},
      {"OldWorldCottonDeposit", {"Africa", "Asia"}},
      {"NewWorldCottonDeposit", {"Northamerica", "Southamerica"}},
      {"ReedDeposit", everywhere},
      {"WheatDeposit", orient},
      {"BarleyDeposit", orient},
      {"RyeDeposit", orient},
      {"ChickpeaDeposit", orient},
      {"CabbageDeposit", europe},
      {"WarrigalGreensDeposit", {"Australia", "Ozeanien", "Asia"}},
      {"KangarooGrassDeposit", {"Australia", "Ozeanien", "Asia", "Africa"}},
      {"SorghumDeposit", africa},
      {"PearlMilletDeposit", africa},
      {"YamDeposit", africa},
      {"RiceDeposit", asia},
      {"FoxtailMilletDeposit", asia},
      {"SoybeanDeposit", asia},
      {"BambooDeposit", asia},
      {"TeaDeposit", asia},
      {"CornDeposit", northAmerica},
      {"SquashDeposit", northAmerica},
      {"BeanDeposit", {"Northamerica", "Southamerica"}},
      {"AgaveDeposit", northAmerica},
      {"TomatoDeposit", southAmerica},
      {"PotatoDeposit", southAmerica},
      {"QuinoaDeposit", southAmerica},
      {"CassavaDeposit", southAmerica},
      {"CocaDeposit", southAmerica},
      {"TaroDeposit", {"Ozeanien", "Asia"}},
      {"BananaDeposit", {"Ozeanien", "Asia"}},
      {"YamDaisyDeposit", australia},
      {"AlfalfaDeposit", orient},
      {"IchuDeposit", southAmerica},
      {"BottleGourdDeposit", africa},
      {"GrasslandDeposit", everywhere},
      {"LichenDeposit", {"Europa", "Asia"}},
      {"MusselBed", everywhere},
      {"KelpBed", everywhere},
      // Purpurschnecken: im Mittelmeer
      {"MurexBed", {"Orient", "Europa"}},
      {"WildRiceDeposit", northAmerica},
      {"NopalDeposit", {"Northamerica", "Southamerica"}},
      {"SealColony", everywhere},
      {"SeaTurtleColony", everywhere},
      // Honigbienen: Amerika, Ozeanien und Australia bekamen sie erst durch Siedler
      {"Beehive", {"Europa", "Orient", "Asia", "Africa"}}};
    // Vorkommen, die nicht leben: überall möglich
    const std::set<std::string> lifeless = {
      "LoamDeposit", "LimeDeposit", "PeatDeposit", "ObsidianDeposit", "CopperDeposit", "IronDeposit", "TinDeposit",
      "AsphaltLake", "FlintDeposit", "QuartziteDeposit",
      // seit 2027-01-01 (T122 "Inhaltsupdate Nutztiere")
      "GuanoDeposit", "DriftwoodPile", "JadeDeposit", "SoapstoneDeposit", "GypsumDeposit", "SaltPan", "TidePool",
      "BrineSpring", "NativeCopperDeposit", "GoldPlacerDeposit", "MeteoriteDeposit", "OchreDeposit",
      "VolcanicAshDeposit"};
    for(const MapResourceDesc& rule : worldDesc.mapGen.resources)
    {
        const auto idx = content.FindMapObject(rule.object);
        if(!idx || lifeless.count(rule.object) == 1u)
            continue;
        // Früchte und Harze gehören zu ihrem Baum, sie stehen überall, wo er steht. Bienen nicht
        if(!rule.hosts.empty() && rule.object != "Beehive")
            continue;
        std::set<std::string>& zones = zonesOf[rule.object];
        if(!rule.zones.empty())
            zones.insert(rule.zones.begin(), rule.zones.end());
        else
        {
            for(const MapZoneDesc& zone : worldDesc.mapGen.zones)
                zones.insert(zone.name);
        }
    }
    BOOST_TEST(zonesOf["Beehive"].count("Northamerica") == 0u);
    BOOST_TEST(zonesOf["OldWorldCottonDeposit"].count("Orient") == 0u);
    for(const auto& entry : zonesOf)
    {
        BOOST_TEST_CONTEXT(entry.first)
        {
            const auto home = homes.find(entry.first);
            BOOST_TEST_REQUIRE((home != homes.end()));
            for(const std::string& zone : entry.second)
            {
                BOOST_TEST_INFO(zone);
                BOOST_TEST((home->second.empty() || home->second.count(zone) == 1u));
            }
        }
    }

    // Kartenobjekte: Jede Regel nennt ein bekanntes Objekt, jeder Gast sitzt auf einem Wirt und hat einen Sammler, jede
    // Pflanze mit growTime außer der SealColony gehört zu einer Plantage
    std::set<unsigned> collected, planted, withHost, withRule;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const civ::LuaWork* work = content.IsUsed(bld) ? content.GetLuaWork(bld) : nullptr;
        if(!work)
            continue;
        collected.insert(work->collectObjects.begin(), work->collectObjects.end());
        // Die Weide der Herden (grazes), z.B. die Flechten der Rentiere
        if(work->capture)
        {
            for(const civ::Breed& breed : work->capture->breeds)
                collected.insert(breed.care.grazes.begin(), breed.care.grazes.end());
        }
        planted.insert(work->plantObjects.begin(), work->plantObjects.end());
    }
    for(const MapResourceDesc& rule : worldDesc.mapGen.resources)
    {
        for(const std::string& host : rule.hosts)
        {
            BOOST_TEST_INFO(rule.name << " " << host);
            BOOST_TEST((content.FindTreeSpecies(host).has_value() || content.FindMapObject(host).has_value()));
        }
        if(const auto idx = content.FindMapObject(rule.object))
            (rule.hosts.empty() ? withRule : withHost).insert(*idx);
    }
    for(unsigned i = 0; i < content.GetMapObjects().size(); ++i)
    {
        const civ::CustomMapObject& obj = content.GetMapObjects()[i];
        BOOST_TEST_INFO(obj.name);
        BOOST_TEST((obj.guest ? withHost : withRule).count(i) == 1u);
        BOOST_TEST((collected.count(i) == 1u || planted.count(i) == 1u));
        if(obj.CanBePlanted() && obj.name != "SealColony" && obj.name != "LichenDeposit")
            BOOST_TEST(planted.count(i) == 1u);
    }
}

BOOST_AUTO_TEST_CASE(ShippedFieldPlantsHaveClimateCurves)
{
    // Die Daten des Spiels (F-242): Jede Feldpflanze hat Kurven statt fester Grenzen für Temperatur und Feuchtigkeit.
    // Irgendwo wächst sie voll, irgendwo schlechter
    WorldDescription worldDesc;
    loadGameData(worldDesc);
    WorldDescription civDesc;
    GameDataLoader loader(civDesc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree techTree(civDesc);
    const civ::Content& content = techTree.GetContent();
    const MapResourceDesc* reed = nullptr;
    unsigned numPlants = 0;
    for(const MapResourceDesc& rule : worldDesc.mapGen.resources)
    {
        const auto idx = content.FindMapObject(rule.object);
        if(!idx || !content.GetMapObjects()[*idx].CanBePlanted() || rule.object == "SealColony")
            continue;
        ++numPlants;
        if(rule.object == "ReedDeposit")
            reed = &rule;
        BOOST_TEST_CONTEXT(rule.name)
        {
            // Ichu wächst nur im Hochland
            const unsigned height = rule.object == "IchuDeposit" ? 60u : 30u;
            BOOST_TEST(rule.climate.matches(0, 0, height));
            BOOST_TEST(rule.climate.matches(100, 100, height));
            double best = 0., worst = 1.;
            for(unsigned temperature = 10; temperature < 100; temperature += 20)
            {
                for(unsigned humidity = 10; humidity < 100; humidity += 20)
                {
                    for(const unsigned height : {10u, 20u, 30u})
                    {
                        const double factor = rule.factor.get(temperature, humidity, height);
                        best = std::max(best, factor);
                        worst = std::min(worst, factor);
                    }
                }
            }
            BOOST_TEST(best == 1.);
            BOOST_TEST(worst < 0.25);
        }
    }
    BOOST_TEST(numPlants == 39u);
    // Schilf: am nassen Ufer voll, im Regenwald gar nicht, am Fluss in der heißen Wüste gut (dort hat das Ufer unter
    // 90)
    BOOST_TEST_REQUIRE(reed);
    BOOST_TEST(reed->factor.get(70, 100, 10) == 1.);
    BOOST_TEST(reed->factor.get(70, 70, 10) == 1.);
    BOOST_TEST(reed->factor.get(50, 100, 10) == 0.8);
    BOOST_TEST(reed->factor.get(90, 100, 10) == 0.);
    BOOST_TEST(reed->factor.get(90, 85, 10) == 0.8);
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Dünger der Plantagen (rttr:SetFertilizer, Nutzer 2026-12-22, F-66)

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/BuildingFactory.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

namespace bnw = boost::nowide;

BOOST_AUTO_TEST_SUITE(CivFertilizerSuite)

namespace {
const BuildingType PLANTATION = BuildingType::Custom0;
const BuildingType PRESS = getCustomBuilding(1);
const GoodType REED = GoodType::Custom0;
const GoodType COMPOST = getCustomGood(1);
/// Wachstumszeit des Schilfs: 30 Sekunden zu 20 GF, in einem einzigen Schritt (plantSize = 2)
constexpr unsigned GROW_GFS = 600;

WareDesc makeWare(const std::string& name, const std::vector<std::string>& kind = {})
{
    WareDesc desc;
    desc.name = name;
    desc.title = name;
    desc.look = "Grain";
    desc.transport = "Grain";
    desc.kind = kind;
    return desc;
}

WorkshopDesc makeWorkshop(const std::string& name)
{
    WorkshopDesc desc;
    desc.name = name;
    desc.title = name;
    desc.size = "small";
    desc.cost = {{{"Boards"}, 2}};
    desc.look = "Farm";
    desc.worker.title = name + "Worker";
    desc.worker.look = "Farmer";
    desc.workTime = 20;
    desc.waitTime = 20;
    return desc;
}

/// Eine Plantage pflanzt mit Wasser Schilf und erntet es, eine Presse macht aus Schilf Papier (keine Plantage)
WorldDescription makeDesc(const unsigned amount = 100)
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("Reed"));
    desc.wares.push_back(makeWare("Compost", {"Fertilizer"}));
    desc.wares.push_back(makeWare("Paper"));
    MapObjectDesc reed;
    reed.name = "ReedField";
    reed.title = "ReedField";
    reed.sizes = 2;
    reed.look = "Granite1";
    reed.growTime = GROW_GFS / 20u;
    reed.plantSize = 2;
    desc.mapObjects.push_back(reed);

    WorkshopDesc plantation = makeWorkshop("Plantation");
    plantation.inputs = {InputDesc{{"Water"}}};
    plantation.plantObject = "ReedField";
    plantation.plantRadius = 3;
    plantation.outputs = {{"Reed"}};
    desc.workshops.push_back(plantation);
    WorkshopDesc press = makeWorkshop("Press");
    press.inputs = {InputDesc{{"Reed"}}};
    press.outputs = {{"Paper"}};
    desc.workshops.push_back(press);

    FertilizerDesc fertilizer;
    fertilizer.tags = {"Fertilizer"};
    fertilizer.amount = amount;
    fertilizer.growthSpeed = 150;
    fertilizer.storage = 2;
    desc.fertilizer = fertilizer;
    return desc;
}

bool loadLua(const std::string& content, WorldDescription& desc)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << content;
    }
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    return loader.Load();
}

struct FertilizerFixture : public WorldWithGCExecution1P
{
    void init(const WorldDescription& desc = makeDesc())
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
    }

    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned inInventory(const GoodType good) { return world.GetPlayer(0).GetInventory().goods[good]; }

    MapPoint placePlantation()
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
        BuildingFactory::CreateBuilding(world, PLANTATION, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }

    std::vector<const noDeposit*> findFields()
    {
        std::vector<const noDeposit*> result;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(const auto* field = world.GetSpecObj<noDeposit>(pt))
                result.push_back(field);
        }
        return result;
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(FertilizerFromLua)
{
    {
        // Alle Felder
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(
          "rttr:SetFertilizer{ tags = \"Fertilizer\", amount = 0.5, growthSpeed = 2.25, yield = 1.25, storage = 3 }",
          desc));
        BOOST_TEST_REQUIRE(desc.fertilizer.has_value());
        BOOST_TEST(desc.fertilizer->amount == 50u);
        BOOST_TEST(desc.fertilizer->growthSpeed == 225u);
        BOOST_TEST(desc.fertilizer->yield == 125u);
        BOOST_TEST(desc.fertilizer->storage == 3u);
    }
    {
        // Standardwerte
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua("rttr:SetFertilizer{ tags = \"Fertilizer\" }", desc));
        BOOST_TEST_REQUIRE(desc.fertilizer.has_value());
        BOOST_TEST(desc.fertilizer->amount == 100u);
        BOOST_TEST(desc.fertilizer->growthSpeed == 150u);
        BOOST_TEST(desc.fertilizer->yield == 100u);
        BOOST_TEST(desc.fertilizer->storage == 2u);
    }
    for(const std::string invalid :
        {"rttr:SetFertilizer{ growthSpeed = 1.5 }", "rttr:SetFertilizer{ tags = \"Fertilizer\", growthSpeed = 0.9 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\", growthSpeed = 10.5 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\", yield = 0.9 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\", amount = 3, storage = 2 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\", storage = 0 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\", speed = 2 }",
         "rttr:SetFertilizer{ tags = \"Fertilizer\" } rttr:SetFertilizer{ tags = \"Fertilizer\" }"})
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, desc));
    }
}

BOOST_AUTO_TEST_CASE(OnlyPlantationsHaveAnInputForIt)
{
    WorldDescription desc = makeDesc();
    {
        const civ::Content content(desc);
        BOOST_TEST(content.GetFertilizedGrowthSpeed() == 150u);
        const auto& inputs = content.GetBuilding(PLANTATION)->workDesc.inputs;
        BOOST_TEST_REQUIRE(inputs.size() == 2u);
        BOOST_TEST(!inputs[0].fertilizer);
        BOOST_TEST(inputs[1].fertilizer);
        BOOST_TEST_REQUIRE(inputs[1].wares.size() == 1u);
        BOOST_TEST((inputs[1].wares[0] == COMPOST));
        BOOST_TEST(inputs[1].storage == 2u);
        BOOST_TEST(content.GetBuilding(PRESS)->workDesc.inputs.size() == 1u);
    }
    // Eine Plantage, die die Ware schon zum Pflanzen braucht, bekommt keinen zweiten Eingang dafür
    desc.workshops[0].inputs = {InputDesc{{"Compost"}}};
    {
        const civ::Content content(desc);
        const auto& inputs = content.GetBuilding(PLANTATION)->workDesc.inputs;
        BOOST_TEST_REQUIRE(inputs.size() == 1u);
        BOOST_TEST(!inputs[0].fertilizer);
    }
    // Ohne rttr:SetFertilizer: kein Dünger
    desc = makeDesc();
    desc.fertilizer.reset();
    {
        const civ::Content content(desc);
        BOOST_TEST(content.GetBuilding(PLANTATION)->workDesc.inputs.size() == 1u);
        BOOST_TEST(content.GetFertilizedGrowthSpeed() == 100u);
    }
    // Ein Tag ohne Ware ist ein Fehler
    desc = makeDesc();
    desc.fertilizer->tags = {"Manure"};
    BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
}

BOOST_FIXTURE_TEST_CASE(GrowsWithTheSpeedOfLua, FertilizerFixture)
{
    init();
    const MapPoint normalPt = world.MakeMapPoint(hqPos + Position(4, 4));
    const MapPoint fastPt = world.MakeMapPoint(hqPos + Position(-4, 4));
    world.SetNO(normalPt, noDeposit::CreatePlanted(normalPt, 0));
    world.SetNO(fastPt, noDeposit::CreatePlanted(fastPt, 0, 150, true));
    const auto& normal = *world.GetSpecObj<noDeposit>(normalPt);
    const auto& fast = *world.GetSpecObj<noDeposit>(fastPt);
    BOOST_TEST(!normal.IsFertilized());
    BOOST_TEST(fast.IsFertilized());
    // 1,5-mal so schnell: 400 statt 600 GF
    RTTR_SKIP_GFS(GROW_GFS * 2u / 3u - 2u);
    BOOST_TEST(fast.IsGrowing());
    RTTR_SKIP_GFS(4);
    BOOST_TEST(!fast.IsGrowing());
    BOOST_TEST(fast.IsFertilized()); // Bis zur Ernte: Sie fällt größer aus
    BOOST_TEST(fast.GetSize() == 1u);
    BOOST_TEST(normal.IsGrowing());
    RTTR_SKIP_GFS(GROW_GFS / 3u - 4u);
    BOOST_TEST(normal.IsGrowing());
    RTTR_SKIP_GFS(4);
    BOOST_TEST(!normal.IsGrowing());
}

BOOST_FIXTURE_TEST_CASE(PlantingUsesTheFertilizer, FertilizerFixture)
{
    init();
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 3), true);
    hq().AddToInventory(GoodCounts::make(COMPOST, 1), true);
    const nobUsual& bld = *world.GetSpecObj<nobUsual>(placePlantation());
    RTTR_EXEC_TILL(4000, bld.HasWorker() && bld.GetNumWares(1) == 1u);
    // Eine Pflanzung verbraucht den Kompost
    RTTR_EXEC_TILL(20000, inInventory(GoodType::Water) == 0u);
    BOOST_TEST(inInventory(COMPOST) == 0u);
    BOOST_TEST(bld.GetNumWares(1) == 0u);
    // Die übrigen pflanzt er ohne Dünger, das Gebäude wartet nicht darauf
    BOOST_TEST(bld.InputSufficesForStep(1));
    BOOST_TEST(!bld.InputSufficesForStep(0));
    // Je Pflanzung 2 Stücke, wie ohne Dünger: Er ändert nur das Tempo
    RTTR_EXEC_TILL(20000, inInventory(REED) == 6u);
}

BOOST_FIXTURE_TEST_CASE(FertilizedFieldBringsMore, FertilizerFixture)
{
    // Ernte mit Dünger + 25 % (Nutzer 2026-12-26): 4 Pflanzungen zu 2 Schilf bringen 10 statt 8
    WorldDescription desc = makeDesc();
    desc.fertilizer->yield = 125;
    init(desc);
    BOOST_TEST(civ::getActiveContent().GetHarvestPercent(100, true) == 125u);
    BOOST_TEST(civ::getActiveContent().GetHarvestPercent(100, false) == 100u);
    hq().AddToInventory(GoodCounts::make(COMPOST, 4), true);
    const nobUsual& bld = *world.GetSpecObj<nobUsual>(placePlantation());
    RTTR_EXEC_TILL(4000, bld.HasWorker() && bld.GetNumWares(1) == 2u);
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 4), true);
    RTTR_EXEC_TILL(30000, inInventory(REED) == 10u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(REED) == 10u);
    BOOST_TEST(inInventory(COMPOST) == 0u);
}

BOOST_FIXTURE_TEST_CASE(OnlyWhatWasPlantedWithItGrowsFaster, FertilizerFixture)
{
    init();
    // Ohne Dünger im Lager: kein Gepflanztes wächst schneller
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 1), true);
    const nobUsual& bld = *world.GetSpecObj<nobUsual>(placePlantation());
    RTTR_EXEC_TILL(10000, findFields().size() == 1u);
    BOOST_TEST(!findFields()[0]->IsFertilized());
    // Jetzt mit Dünger: Der Kompost kommt zuerst, dann das Wasser
    hq().AddToInventory(GoodCounts::make(COMPOST, 1), true);
    RTTR_EXEC_TILL(4000, bld.GetNumWares(1) == 1u);
    RTTR_EXEC_TILL(4000, findFields().empty());
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 1), true);
    RTTR_EXEC_TILL(6000, findFields().size() == 1u);
    BOOST_TEST(findFields()[0]->IsFertilized());
    BOOST_TEST(bld.GetNumWares(1) == 0u);
}

BOOST_FIXTURE_TEST_CASE(OneFertilizerForSeveralPlantings, FertilizerFixture)
{
    // amount = 0.5: ein Kompost für 2 Pflanzungen
    init(makeDesc(50));
    hq().AddToInventory(GoodCounts::make(COMPOST, 1), true);
    const nobUsual& bld = *world.GetSpecObj<nobUsual>(placePlantation());
    RTTR_EXEC_TILL(4000, bld.GetNumWares(1) == 1u);
    for(const bool fertilized : {true, true, false})
    {
        hq().AddToInventory(GoodCounts::make(GoodType::Water, 1), true);
        RTTR_EXEC_TILL(6000, findFields().size() == 1u);
        BOOST_TEST(findFields()[0]->IsFertilized() == fertilized);
        BOOST_TEST(inInventory(COMPOST) == 0u);
        RTTR_EXEC_TILL(6000, findFields().empty());
    }
}

BOOST_FIXTURE_TEST_CASE(SerializeFertilizedField, FertilizerFixture)
{
    // Zwei Schritte zu 300 GF, mit Dünger zu 200: Auch der Schritt nach dem Laden geht schneller
    WorldDescription desc = makeDesc();
    desc.mapObjects[0].sizes = 3;
    desc.mapObjects[0].plantSize = 3;
    init(desc);
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(4, 4));
    world.SetNO(pt, noDeposit::CreatePlanted(pt, 0, 150, true));
    RTTR_SKIP_GFS(100);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    const auto& field = *world.GetSpecObj<noDeposit>(pt);
    BOOST_TEST(field.IsFertilized());
    BOOST_TEST(field.GetSize() == 0u);
    RTTR_SKIP_GFS(102);
    BOOST_TEST(field.GetSize() == 1u);
    BOOST_TEST(field.IsFertilized());
    RTTR_SKIP_GFS(200);
    BOOST_TEST(field.GetSize() == 2u);
    BOOST_TEST(!field.IsGrowing());
}

BOOST_FIXTURE_TEST_CASE(NoInputForTheAI, FertilizerFixture)
{
    // Für die KI ist der Dünger kein Eingang: Sie hält die Plantage nicht für wartend und plant keinen Hersteller nur
    // dafür
    init();
    const civai::EconomyGraph graph(world);
    bool found = false;
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        if(recipe.building != PLANTATION)
            continue;
        found = true;
        for(const auto& input : recipe.inputs)
            BOOST_TEST(!helpers::contains(input.wares, COMPOST));
    }
    BOOST_TEST(found);
}

BOOST_AUTO_TEST_SUITE_END()

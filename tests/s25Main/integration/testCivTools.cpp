// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/PlayerResearch.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/ToolBenefit.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

namespace bnw = boost::nowide;

// Tool reform of the civilization mode: Workers are recruited without tools, the tools are used in the buildings
BOOST_AUTO_TEST_SUITE(CivToolsSuite)

namespace {
WareDesc makeWare(const std::string& name, const std::string& kind, const std::string& look)
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    if(!kind.empty())
        desc.kind = {kind};
    desc.look = look;
    desc.transport = look;
    return desc;
}

ToolDesc makeTool(const std::string& ware, const std::string& material, unsigned durability, unsigned speed)
{
    ToolDesc desc;
    desc.ware = ware;
    desc.material = material;
    desc.durability = durability;
    desc.speed = speed;
    return desc;
}

/// Materials iron and copper.
/// The woodcutter uses an axe: the built-in one (iron) or the new copper axe (ware 0).
/// The sawmill works slowly without tools and uses the new test saw (ware 1, copper, 10 work steps).
/// Replacements are ordered at once (the carriers are busy with the wood, so they take some time)
WorldDescription makeDesc()
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("CopperAxe", "Axe", "Axe"));
    desc.wares.push_back(makeWare("TestSaw", "", "Saw"));
    ToolMaterialDesc iron, copper;
    iron.name = "Iron";
    iron.title = "Eisen";
    copper.name = "Copper";
    copper.title = "Kupfer";
    desc.toolMaterials = {iron, copper};
    desc.tools = {makeTool("Axe", "Iron", 4, 100), makeTool("CopperAxe", "Copper", 2, 50),
                  makeTool("TestSaw", "Copper", 10, 100)};
    BuildingToolsDesc woodcutter, sawmill;
    woodcutter.baseSpeed = 0;
    woodcutter.tools = {{"Axe"}};
    sawmill.baseSpeed = 25;
    sawmill.tools = {{"TestSaw"}};
    desc.buildingTools = {{"Woodcutter", woodcutter}, {"Sawmill", sawmill}};
    desc.toolReorderPercent = 100;
    return desc;
}

constexpr GoodType COPPER_AXE = GoodType::Custom0;
const GoodType TEST_SAW = getCustomGood(1);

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

struct ToolWorldFixture : public WorldWithGCExecution1P
{
    explicit ToolWorldFixture(const WorldDescription& desc = makeDesc())
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        // Some workers who came with their tools
        hq().AddToInventory(PeopleCounts::make(Job::Woodcutter, 2), true);
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 10), true);
        civ::startGame(world);
    }

    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    unsigned countInHQ(Job job) { return hq().GetNumRealFigures(job); }
    const Inventory& inventory() { return world.GetPlayer(0).GetInventory(); }

    /// Place a finished building connected to the HQ
    nobUsual& placeConnectedBuilding(BuildingType bld, Position offset = Position(4, 2))
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        auto* building = world.GetSpecObj<nobUsual>(pos);
        BOOST_TEST_REQUIRE(building);
        this->BuildRoadForBlds(pos, hqPos);
        return *building;
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(ToolsFromLua)
{
    const std::string base = R"(
rttr:AddWare{ name = "CopperScythe", kind = "Scythe", look = "Scythe", transport = "Scythe" }
rttr:AddWare{ name = "Plough", look = "Hammer", transport = "Hammer" }
rttr:AddToolMaterial{ name = "Iron", title = "Eisen" }
rttr:AddToolMaterial{ name = "Copper" }
rttr:AddTool{ ware = "Scythe", material = "Iron", durability = 100, speed = 100 }
rttr:AddTool{ ware = "CopperScythe", material = "Copper", durability = 40, speed = 60 }
rttr:AddTool{ ware = "Plough", material = "Iron", durability = 300, speed = 50 }
rttr:AddTool{ ware = "Saw", material = "Iron", durability = 80, speed = 100 }
rttr:SetToolReorder(20)
rttr:SetBuilding{ name = "Farm", tools = { baseSpeed = 10, tools = { "Scythe", "Plough" } } }
rttr:SetBuilding{ name = "Mill", tools = { baseSpeed = 70 } }
rttr:AddWorkshop{ name = "Joinery", size = "small", cost = { Boards = 2 }, look = "Sawmill",
    worker = { look = "Carpenter" }, inputs = { "Boards" }, outputs = { "Stones" }, workTime = 100,
    tools = { tools = { "Saw" } } }
rttr:AddWorkshop{ name = "Thresher", size = "small", cost = { Boards = 2 }, look = "Mill",
    worker = { look = "Miller" }, inputs = { "Grain" }, outputs = { "Flour" }, workTime = 100,
    tools = { baseSpeed = 20, tools = { "Plough" } } }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(base, desc));
    const civ::Content content(desc);
    BOOST_TEST_REQUIRE(content.HasToolReform());
    BOOST_TEST_REQUIRE(content.GetToolMaterials().size() == 2u);
    BOOST_TEST(content.GetToolMaterials()[0].title == "Eisen");
    BOOST_TEST(content.GetToolMaterials()[1].title == "Copper");

    const GoodType copperScythe = GoodType::Custom0;
    const GoodType plough = getCustomGood(1);
    BOOST_TEST_REQUIRE(content.GetTool(GoodType::Scythe));
    BOOST_TEST(content.GetTool(GoodType::Scythe)->material == 0u);
    BOOST_TEST(content.GetTool(GoodType::Scythe)->durability == 100u);
    BOOST_TEST_REQUIRE(content.GetTool(copperScythe));
    BOOST_TEST(content.GetTool(copperScythe)->material == 1u);
    BOOST_TEST(content.GetTool(copperScythe)->speed == 60u);
    BOOST_TEST(!content.GetTool(GoodType::Axe));
    // 20% of the durability, at least 1
    BOOST_TEST(content.GetToolReorderSteps(GoodType::Scythe) == 20u);
    BOOST_TEST(content.GetToolReorderSteps(copperScythe) == 8u);

    // Farm: 2 slots, all scythes fit to the first one
    const civ::BuildingTools& farm = content.GetBuildingTools(BuildingType::Farm);
    BOOST_TEST(farm.baseSpeed == 10u);
    BOOST_TEST_REQUIRE(farm.slots.size() == 2u);
    BOOST_TEST((farm.slots[0].wares == (std::vector<GoodType>{GoodType::Scythe, copperScythe})));
    BOOST_TEST((farm.slots[1].wares == std::vector<GoodType>{plough}));
    // No tools, only a speed
    BOOST_TEST(content.GetBuildingTools(BuildingType::Mill).baseSpeed == 70u);
    BOOST_TEST(content.GetBuildingTools(BuildingType::Mill).slots.empty());
    // Not listed: The tool of the worker if it is a tool of the reform, otherwise normal speed
    const civ::BuildingTools& sawmill = content.GetBuildingTools(BuildingType::Sawmill);
    BOOST_TEST(sawmill.baseSpeed == 0u);
    BOOST_TEST_REQUIRE(sawmill.slots.size() == 1u);
    BOOST_TEST((sawmill.slots[0].wares == std::vector<GoodType>{GoodType::Saw}));
    BOOST_TEST(content.GetBuildingTools(BuildingType::Woodcutter).baseSpeed == 100u);
    BOOST_TEST(content.GetBuildingTools(BuildingType::Woodcutter).slots.empty());
    BOOST_TEST(content.GetBuildingTools(BuildingType::Brewery).baseSpeed == 100u);
    BOOST_TEST(content.GetBuildingTools(BuildingType::Barracks).slots.empty());
    // Workshops: the tool of the worker or their own tools
    const civ::BuildingTools& joinery = content.GetBuildingTools(BuildingType::Custom0);
    BOOST_TEST(joinery.baseSpeed == 0u);
    BOOST_TEST_REQUIRE(joinery.slots.size() == 1u);
    BOOST_TEST((joinery.slots[0].wares == std::vector<GoodType>{GoodType::Saw}));
    const civ::BuildingTools& thresher = content.GetBuildingTools(getCustomBuilding(1));
    BOOST_TEST(thresher.baseSpeed == 20u);
    BOOST_TEST_REQUIRE(thresher.slots.size() == 1u);
    BOOST_TEST((thresher.slots[0].wares == std::vector<GoodType>{plough}));

    // Jobs of buildings need no tool anymore, the others do
    {
        auto contentPtr = std::make_shared<const civ::Content>(desc);
        civ::setActiveContent(contentPtr);
        BOOST_TEST(contentPtr->IsRecruitedWithoutTool(Job::Woodcutter));
        BOOST_TEST(contentPtr->IsRecruitedWithoutTool(Job::Miller));
        BOOST_TEST(contentPtr->IsRecruitedWithoutTool(getCustomJob(0)));
        for(const Job job : {Job::Builder, Job::Planer, Job::Geologist, Job::Scout, Job::Private, Job::PackDonkey})
            BOOST_TEST(!contentPtr->IsRecruitedWithoutTool(job));
        civ::resetActiveContent(contentPtr.get());
    }

    const auto replaced = [&base](const std::string& from, const std::string& to) {
        std::string result = base;
        const auto pos = result.find(from);
        BOOST_TEST_REQUIRE(pos != std::string::npos);
        return result.replace(pos, from.size(), to);
    };
    for(const std::string& invalid :
        {replaced("title = \"Eisen\" }", "title = \"Eisen\", priority = 7 }"),
         // Den Vorrang der Materialien gibt es nicht mehr (T90 „Werkzeuge nach Nutzen“)
         base + "\nrttr:SetToolMaterialPriorities{ Copper = 2 }", replaced("durability = 100", "durability = 0"),
         replaced("speed = 60", "speed = 2000"), replaced("rttr:SetToolReorder(20)", "rttr:SetToolReorder(101)"),
         replaced("tools = { baseSpeed = 70 }", "tools = { baseSpeed = 0 }"),
         replaced("tools = { baseSpeed = 70 }", "tools = { speed = 70 }"),
         replaced("tools = { \"Scythe\", \"Plough\" }",
                  "tools = { \"Scythe\", \"Plough\", \"Saw\", \"Saw\", \"Saw\" }"),
         base + "\nrttr:AddToolMaterial{ name = \"Iron\" }",
         base + "\nrttr:AddTool{ ware = \"Saw\", material = \"Copper\", durability = 1, speed = 1 }",
         base + "\nrttr:SetBuilding{ name = \"Farm\", tools = { baseSpeed = 50 } }",
         base + "\nrttr:SetBuildingTools{ Bakery = { baseSpeed = 50 } }"})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
    // Invalid content
    for(const std::string& invalid :
        {replaced("ware = \"Plough\"", "ware = \"Plow\""), replaced("material = \"Copper\"", "material = \"Bronze\""),
         replaced("tools = { \"Scythe\", \"Plough\" }", "tools = { \"Sickle\" }"),
         replaced("tools = { \"Scythe\", \"Plough\" }", "tools = { \"Scythe\", \"CopperScythe\" }"),
         replaced("name = \"Mill\"", "name = \"Barracks\""), replaced("name = \"Mill\"", "name = \"Joinery\""),
         replaced("rttr:AddToolMaterial{ name = \"Iron\", title = \"Eisen\" }\n"
                  "rttr:AddToolMaterial{ name = \"Copper\" }",
                  "")})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        // Either the description or the content is invalid
        if(loadLua(invalid, invalidDesc))
            BOOST_CHECK_THROW(civ::Content{invalidDesc}, GameDataError);
    }
}

BOOST_AUTO_TEST_CASE(AToolFitsIntoSeveralSlots)
{
    // Bone Wedge ist Hammer und Messer: Jeder der beiden Plätze nimmt es
    std::string lua;
    // Mehr als 8 Werkzeugmaterialien (Nutzer 2026-12-29)
    for(unsigned i = 0; i < 40; ++i)
        lua += "rttr:AddToolMaterial{ name = \"M" + std::to_string(i) + "\" }\n";
    lua += R"(
rttr:AddWare{ name = "Wedge", kind = { "Hammer", "Knife" }, look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "IronKnife", kind = "Knife", look = "Stones", transport = "Stones" }
rttr:AddTool{ ware = "Hammer", material = "M0", durability = 10, speed = 10 }
rttr:AddTool{ ware = "IronKnife", material = "M0", durability = 10, speed = 10 }
rttr:AddTool{ ware = "Wedge", material = "M39", durability = 10, speed = 10 }
rttr:AddWorkshop{ name = "Shop", size = "small", cost = { Boards = 2 }, look = "Bakery", worker = { look = "Baker" },
    inputs = { "Stones" }, outputs = { "Bread" }, workTime = 100, tools = { baseSpeed = 100, tools = { "Hammer", "Knife" } } }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(lua, desc));
    const civ::Content content(desc);
    const GoodType wedge = getCustomGood(0);
    const civ::BuildingTools& tools = content.GetBuildingTools(BuildingType::Custom0);
    BOOST_TEST_REQUIRE(tools.slots.size() == 2u);
    for(const civ::BuildingTools::Slot& slot : tools.slots)
        BOOST_TEST((std::find(slot.wares.begin(), slot.wares.end(), wedge) != slot.wares.end()));
    BOOST_TEST(content.GetToolMaterials()[content.GetTool(wedge)->material].name == "M39");
}

BOOST_AUTO_TEST_CASE(EmptyToolSlotIsNoTool)
{
    // GoodType::Nothing (leerer Werkzeugplatz) ist kein Werkzeug. Vorher las GetTool dafür Speicher hinter dem Feld der
    // Werkzeuge: Ein Gebäude mit leerem Werkzeugplatz bekam ein zufälliges Tempo (z. B. 1179123338 %)
    const civ::Content content;
    BOOST_TEST(!content.GetTool(GoodType::Nothing));
    BOOST_TEST(content.GetToolReorderSteps(GoodType::Nothing) == 0u);
}

BOOST_FIXTURE_TEST_CASE(WithoutMaterialsNothingChanges, WorldWithGCExecution1P)
{
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(WorldDescription()));
    civ::startGame(world);
    BOOST_TEST(!world.GetTechTree().GetContent().HasToolReform());
    nobBaseWarehouse& hq = *world.GetPlayer(0).GetHQ();
    hq.AddToInventory(PeopleCounts::make(Job::Woodcutter, 2), true);
    hq.AddToInventory(PeopleCounts::make(Job::Helper, 5), true);
    const unsigned numAxes = hq.GetNumRealWares(GoodType::Axe);
    civ::startNewGame(world);
    BOOST_TEST(hq.GetNumRealFigures(Job::Woodcutter) == 2u);
    BOOST_TEST(hq.GetNumRealWares(GoodType::Axe) == numAxes);
    BOOST_TEST(hq.CanRecruit(Job::Woodcutter) == (numAxes > 0u));
    BOOST_TEST(!hq.IsRecruitedWithoutTool(Job::Woodcutter));

    // Buildings have no tools and work at normal speed
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
    BuildingFactory::CreateBuilding(world, BuildingType::Sawmill, pos, 0, Nation::Romans);
    auto* bld = world.GetSpecObj<nobUsual>(pos);
    BOOST_TEST_REQUIRE(bld);
    BOOST_TEST(bld->GetToolSlots().empty());
    BOOST_TEST(bld->GetWorkSpeed() == 100u);
    BOOST_TEST(bld->BeginWorkStep());
    BOOST_TEST(bld->ScaleWorkDuration(96) == 96u);
}

BOOST_FIXTURE_TEST_CASE(StartWorkersBecomeHelpersAndTools, ToolWorldFixture)
{
    hq().AddToInventory(PeopleCounts::make(Job::Miller, 1), true);
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 2), true);
    hq().AddToInventory(PeopleCounts::make(Job::Geologist, 1), true);
    const unsigned numWoodcutters = countInHQ(Job::Woodcutter);
    const unsigned numFishers = countInHQ(Job::Fisher);
    const unsigned numMillers = countInHQ(Job::Miller);
    const unsigned numBuilders = countInHQ(Job::Builder);
    const unsigned numGeologists = countInHQ(Job::Geologist);
    const unsigned numSoldiers = countInHQ(Job::Private);
    const unsigned numHelpers = countInHQ(Job::Helper);
    const unsigned numAxes = countInHQ(GoodType::Axe);
    const unsigned numRods = countInHQ(GoodType::RodAndLine);
    const unsigned numHammers = countInHQ(GoodType::Hammer);
    BOOST_TEST_REQUIRE(numWoodcutters >= 2u);

    civ::startNewGame(world);
    // Workers of buildings: helper + tool (if they had one)
    BOOST_TEST(countInHQ(Job::Woodcutter) == 0u);
    BOOST_TEST(countInHQ(Job::Fisher) == 0u);
    BOOST_TEST(countInHQ(Job::Miller) == 0u);
    BOOST_TEST(countInHQ(GoodType::Axe) == numAxes + numWoodcutters);
    BOOST_TEST(countInHQ(GoodType::RodAndLine) == numRods + numFishers);
    BOOST_TEST(countInHQ(Job::Helper) >= numHelpers + numWoodcutters + numFishers + numMillers);
    BOOST_TEST(hq().GetNumVisualFigures(Job::Woodcutter) == 0u);
    BOOST_TEST(hq().GetNumVisualFigures(Job::Helper) == countInHQ(Job::Helper));
    BOOST_TEST(hq().GetNumVisualWares(GoodType::Axe) == countInHQ(GoodType::Axe));
    // The others stay
    BOOST_TEST(countInHQ(Job::Builder) == numBuilders);
    BOOST_TEST(countInHQ(Job::Geologist) == numGeologists);
    BOOST_TEST(countInHQ(Job::Private) == numSoldiers);
    BOOST_TEST(countInHQ(GoodType::Hammer) == numHammers);
    // Same for the inventory of the player
    BOOST_TEST(inventory()[Job::Woodcutter] == 0u);
    BOOST_TEST(inventory()[Job::Helper] == countInHQ(Job::Helper));
    BOOST_TEST(inventory()[GoodType::Axe] == countInHQ(GoodType::Axe));
}

BOOST_FIXTURE_TEST_CASE(WorkersNeedNoToolButBuildingsDo, ToolWorldFixture)
{
    civ::startNewGame(world);
    BOOST_TEST_REQUIRE(countInHQ(Job::Helper) > 0u);
    BOOST_TEST(hq().IsRecruitedWithoutTool(Job::Woodcutter));
    BOOST_TEST(hq().CanRecruit(Job::Woodcutter));
    BOOST_TEST(hq().CanRecruit(Job::Carpenter));
    // Builders and geologists still need their hammer
    BOOST_TEST(!hq().IsRecruitedWithoutTool(Job::Builder));
    BOOST_TEST(hq().CanRecruit(Job::Builder) == (countInHQ(GoodType::Hammer) > 0u));
    BOOST_TEST(hq().CanRecruit(Job::Geologist) == (countInHQ(GoodType::Hammer) > 0u));

    // The sawmill gets its carpenter although there is no saw at all
    BOOST_TEST_REQUIRE(countInHQ(TEST_SAW) == 0u);
    const unsigned numSaws = countInHQ(GoodType::Saw);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 5), true);
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    BOOST_TEST_REQUIRE(sawmill.GetToolSlots().size() == 1u);
    RTTR_EXEC_TILL(1000, sawmill.HasWorker());
    BOOST_TEST(countInHQ(GoodType::Saw) == numSaws);
    BOOST_TEST(inventory()[Job::Carpenter] == 1u);
    // Without its tool it works with its base speed (25%)
    BOOST_TEST((sawmill.GetToolSlots()[0].tool == GoodType::Nothing));
    BOOST_TEST(sawmill.GetWorkSpeed() == 25u);
    const unsigned numBoards = inventory()[GoodType::Boards];
    RTTR_EXEC_TILL(5000, inventory()[GoodType::Boards] > numBoards);
    BOOST_TEST(sawmill.ScaleWorkDuration(100) == 400u);

    // The woodcutter does not work at all without an axe (base speed 0)
    hq().TakeWares(GoodType::Axe, countInHQ(GoodType::Axe), WareUse::Lost);
    const nobUsual& woodcutter = placeConnectedBuilding(BuildingType::Woodcutter, Position(-5, 2));
    RTTR_EXEC_TILL(1000, woodcutter.HasWorker());
    RTTR_SKIP_GFS(500);
    BOOST_TEST(woodcutter.GetWorkSpeed() == 0u);
    BOOST_TEST((woodcutter.GetToolSlots()[0].tool == GoodType::Nothing));
    BOOST_TEST(!woodcutter.GetToolSlots()[0].ordered);
    BOOST_TEST(woodcutter.GetNumMissingTools(GoodType::Axe) == 1u);
    BOOST_TEST(woodcutter.GetNumMissingTools(COPPER_AXE) == 1u);
    BOOST_TEST(woodcutter.GetNumMissingTools(GoodType::Saw) == 0u);
    BOOST_TEST((woodcutter.GetWorker()->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped));
}

BOOST_FIXTURE_TEST_CASE(ToolsWearOutAndAreReplaced, ToolWorldFixture)
{
    civ::startNewGame(world);
    hq().AddToInventory(GoodCounts::make(TEST_SAW, 2), true);
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    const nobUsual::ToolSlot& slot = sawmill.GetToolSlots()[0];
    // The building orders its tool. In the building it is not part of the inventory anymore
    RTTR_EXEC_TILL(2000, slot.tool == TEST_SAW);
    BOOST_TEST(slot.stepsLeft == 10u);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 40), true);
    BOOST_TEST((slot.spare == GoodType::Nothing));
    BOOST_TEST(countInHQ(TEST_SAW) == 1u);
    BOOST_TEST(inventory()[TEST_SAW] == 1u);
    BOOST_TEST(sawmill.GetWorkSpeed() == 125u);
    RTTR_EXEC_TILL(1000, sawmill.HasWorker());

    // The replacement is ordered with the first work step and waits in the building
    RTTR_EXEC_TILL(6000, slot.spare == TEST_SAW);
    BOOST_TEST((slot.tool == TEST_SAW));
    BOOST_TEST(slot.stepsLeft < 10u);
    BOOST_TEST(slot.stepsLeft > 0u);
    BOOST_TEST(!slot.ordered);
    BOOST_TEST(countInHQ(TEST_SAW) == 0u);
    BOOST_TEST(inventory()[TEST_SAW] == 0u);
    BOOST_TEST(sawmill.GetWorkSpeed() == 125u);
    BOOST_TEST(sawmill.GetNumMissingTools(TEST_SAW) == 0u);
    // Steps are faster with the tool
    BOOST_TEST(sawmill.ScaleWorkDuration(100) == 80u);

    // The tool breaks: The replacement is used
    RTTR_EXEC_TILL(8000, slot.spare == GoodType::Nothing);
    BOOST_TEST((slot.tool == TEST_SAW));
    BOOST_TEST(slot.stepsLeft == 10u);
    // No more saws: After the last one the sawmill works with its base speed again
    RTTR_EXEC_TILL(12000, slot.tool == GoodType::Nothing);
    BOOST_TEST(sawmill.GetWorkSpeed() == 25u);
    BOOST_TEST(sawmill.GetNumMissingTools(TEST_SAW) == 1u);
    BOOST_TEST(!slot.ordered);
    // 2 saws with 10 steps each
    BOOST_TEST(inventory()[GoodType::Boards] >= 19u);

    // A new saw is fetched as soon as there is one
    hq().AddToInventory(GoodCounts::make(TEST_SAW, 1), true);
    RTTR_EXEC_TILL(6000, slot.tool == TEST_SAW);
    BOOST_TEST(sawmill.GetWorkSpeed() == 125u);
}

BOOST_FIXTURE_TEST_CASE(BuildingsOrderTheMostUsefulTool, ToolWorldFixture)
{
    // T90 „Werkzeuge nach Nutzen“ (Nutzer 2026-12-26): Axe +100 % Tempo, CopperAxe +50 %
    civ::startNewGame(world);
    BOOST_TEST_REQUIRE(countInHQ(GoodType::Axe) >= 1u);
    hq().AddToInventory(GoodCounts::make(COPPER_AXE, 2), true);
    const nobUsual& woodcutter1 = placeConnectedBuilding(BuildingType::Woodcutter);
    RTTR_EXEC_TILL(1000, woodcutter1.GetToolSlots()[0].tool != GoodType::Nothing);
    BOOST_TEST((woodcutter1.GetToolSlots()[0].tool == GoodType::Axe));
    BOOST_TEST(woodcutter1.GetWorkSpeed() == 100u);

    // Liegt keine bessere mehr im Lager, holt er die schwächere
    hq().TakeWares(GoodType::Axe, countInHQ(GoodType::Axe), WareUse::Lost);
    const nobUsual& woodcutter2 = placeConnectedBuilding(BuildingType::Woodcutter, Position(-5, 2));
    RTTR_EXEC_TILL(1000, woodcutter2.GetToolSlots()[0].tool != GoodType::Nothing);
    BOOST_TEST((woodcutter2.GetToolSlots()[0].tool == COPPER_AXE));
    BOOST_TEST(woodcutter2.GetWorkSpeed() == 50u);
}

namespace {
/// Vier Sägen: Fast (Tempo), Rich (Ertrag), Lasting (wie Fast, hält länger) und Weak
WorldDescription makeSawsDesc()
{
    WorldDescription desc = makeDesc();
    const auto addSaw = [&desc](const std::string& name, const unsigned speed, const int output,
                                const unsigned durability) {
        desc.wares.push_back(makeWare(name, "", "Saw"));
        ToolDesc tool = makeTool(name, "Copper", durability, speed);
        tool.outputRatio = output;
        desc.tools.push_back(tool);
    };
    addSaw("FastSaw", 100, 0, 10);
    addSaw("RichSaw", 25, 100, 10);
    addSaw("LastingSaw", 100, 0, 50);
    addSaw("WeakSaw", 10, 10, 200);
    // Zwei Sägen, in denen viel Arbeit steckt. Die eine hält 10 Schritte, die andere 5000
    addSaw("DearSaw", 100, 0, 10);
    addSaw("DearLastingSaw", 100, 0, 5000);
    for(const char* name : {"DearSaw", "DearLastingSaw"})
    {
        WorkshopDesc maker;
        maker.name = std::string(name) + "Maker";
        maker.title = maker.name;
        maker.size = "small";
        maker.cost = {{{"Boards"}, 2}};
        maker.look = "Quarry";
        maker.worker.title = maker.name + "Worker";
        maker.worker.look = "Stonemason";
        maker.outputs = {{std::string(name)}};
        maker.workTime = 12000;
        desc.workshops.push_back(maker);
    }
    return desc;
}
const GoodType FAST_SAW = getCustomGood(2), RICH_SAW = getCustomGood(3), LASTING_SAW = getCustomGood(4),
               WEAK_SAW = getCustomGood(5), DEAR_SAW = getCustomGood(6), DEAR_LASTING_SAW = getCustomGood(7);
struct SawsFixture : public ToolWorldFixture
{
    SawsFixture() : ToolWorldFixture(makeSawsDesc()) {}
    void setScarcity(const GoodType good, const uint16_t scarcity)
    {
        civ::WareSetting setting;
        setting.autoValue = false;
        setting.manualScarcity = scarcity;
        BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ToolBenefitIsTheWorthPerMinute, SawsFixture)
{
    // Sägewerk: 25 % Tempo ohne Werkzeug, 1 Board je Schritt
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    const std::vector<GoodType> saws{WEAK_SAW, FAST_SAW, RICH_SAW, LASTING_SAW};
    for(unsigned i = 0; i < 20; i++)
        civ::updateDistribution(world, 0);
    // Tempo × (Wert der Boards - Wert des Holzes): Der Nutzen steigt mit jedem Bonus
    const auto getWorth = [&](const std::vector<GoodType>& tools) {
        return civ::calcToolBenefit(world, sawmill, tools).worth;
    };
    setScarcity(GoodType::Boards, 10000);
    setScarcity(GoodType::Wood, 100);
    BOOST_TEST_REQUIRE(getWorth({}) > 0);
    // Doppeltes Tempo: doppelter Nutzen
    BOOST_TEST(getWorth({FAST_SAW}) == 5 * getWorth({}));
    // Bei gleichem Nutzen das haltbarere zuerst: LastingSaw hält 50 Schritte, FastSaw 10
    const std::vector<GoodType> sorted = civ::sortToolsByBenefit(world, sawmill, {}, saws);
    BOOST_TEST((sorted == std::vector<GoodType>{LASTING_SAW, FAST_SAW, RICH_SAW, WEAK_SAW}));
    // Sind Boards kaum mehr wert als das Holz, lohnt sich Ertrag mehr als Tempo: Er macht aus demselben Holz mehr
    setScarcity(GoodType::Boards, 1000);
    const civ::Worth board = civ::getChoiceWorth(world.GetPlayer(0).GetWareDistribution(), GoodType::Boards);
    const civ::Worth log = civ::calcInputsWorth(world, sawmill, 0, {}) / 100;
    BOOST_TEST_REQUIRE(board > log);
    BOOST_TEST(getWorth({RICH_SAW}) == 2 * 50 * (200 * board - 100 * log));
    // Ein Schritt ist aber mindestens so viel wert wie die Arbeit, die er kostet: So viel spart, wer ihn schneller
    // schafft (T109)
    BOOST_TEST(getWorth({FAST_SAW}) >= 2 * 125 * (100 * board - 100 * log));
    BOOST_TEST(getWorth({FAST_SAW}) == 5 * getWorth({}));
}

BOOST_FIXTURE_TEST_CASE(AToolMustSaveMoreThanItCosts, SawsFixture)
{
    // T109 „Worth neu aufbauen“: Der Verschleiß zählt. Beide Sägen machen das Sägewerk 5-mal so schnell und kosten
    // gleich viel. Die eine ist nach 10 Schritten verbraucht und kostet je Schritt mehr als die Arbeit, die sie spart
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    std::vector<civ::PlannedDemand> planned(2);
    planned[0].wares = {DEAR_SAW};
    planned[1].wares = {DEAR_LASTING_SAW};
    planned[0].amount = planned[1].amount = 5;
    this->SetPlannedDemand(planned);
    for(unsigned i = 0; i < 20; i++)
        civ::updateDistribution(world, 0);
    const civ::WareValues& worths = world.GetPlayer(0).GetWareDistribution().GetWorths();
    BOOST_TEST(worths.GetWorth(DEAR_SAW) == worths.GetWorth(DEAR_LASTING_SAW));
    BOOST_TEST(worths.GetWorth(DEAR_SAW) >= 10 * civ::WORTH_UNIT);
    const std::vector<GoodType> saws = civ::sortToolsByBenefit(world, sawmill, {}, {DEAR_SAW, DEAR_LASTING_SAW});
    BOOST_TEST((saws == std::vector<GoodType>{DEAR_LASTING_SAW}));
    BOOST_TEST(civ::sortToolsByBenefit(world, sawmill, {}, {DEAR_SAW}).empty());
}

namespace {
/// CheapSaw: +25 % Tempo, hält 20 Schritte, 10 Sekunden Arbeit. GoodSaw: +100 %, hält 200 Schritte, 1 Minute Arbeit und
/// 2 Coal. DearSaw: +100 %, hält 1 Schritt, 10 Minuten Arbeit. Jede hat ihre eigene Werkstatt
WorldDescription makeSawMakersDesc()
{
    WorldDescription desc = makeDesc();
    const auto add = [&desc](const std::string& name, const unsigned speed, const unsigned durability,
                             const unsigned workTime, const bool needsCoal) {
        desc.wares.push_back(makeWare(name, "AnySaw", "Saw"));
        desc.tools.push_back(makeTool(name, "Copper", durability, speed));
        WorkshopDesc maker;
        maker.name = name + "Maker";
        maker.title = maker.name;
        maker.size = "small";
        maker.cost = {{{"Boards"}, 2}};
        maker.look = "Quarry";
        maker.worker.title = maker.name + "Worker";
        maker.worker.look = "Stonemason";
        if(needsCoal)
        {
            InputDesc coal{{"Coal"}};
            coal.amount = 200;
            maker.inputs = {coal};
        }
        maker.outputs = {{name}};
        maker.workTime = workTime;
        desc.workshops.push_back(maker);
    };
    desc.toolReorderPercent = 10;
    // Das Sägewerk nimmt jede Säge
    desc.buildingTools["Sawmill"].tools = {{"AnySaw"}};
    add("CheapSaw", 25, 20, 200, false);
    add("GoodSaw", 100, 200, 1200, true);
    add("DearSaw", 100, 1, 12000, false);
    return desc;
}
const GoodType CHEAP_SAW = getCustomGood(2), GOOD_SAW = getCustomGood(3), VERY_DEAR_SAW = getCustomGood(4);
const BuildingType CHEAP_MAKER = getCustomBuilding(0), GOOD_MAKER = getCustomBuilding(1),
                   DEAR_MAKER = getCustomBuilding(2);

struct SawMakersFixture : public ToolWorldFixture
{
    explicit SawMakersFixture(const WorldDescription& desc = makeSawMakersDesc()) : ToolWorldFixture(desc) {}
    void updateAll()
    {
        for(unsigned i = 0; i < 20; i++)
            civ::updateDistribution(world, 0);
    }
    const civ::WareDistribution& distribution() { return world.GetPlayer(0).GetWareDistribution(); }
    const civ::WareValues& worths() { return distribution().GetWorths(); }
    GoodType choose(const nobUsual& building) { return civ::ToolChooser(world.GetPlayer(0)).Choose(building, 0); }
    /// So viele Coal fragt jemand an
    void planCoal(const unsigned amount)
    {
        std::vector<civ::PlannedDemand> planned(1);
        planned[0].wares = {GoodType::Coal};
        planned[0].amount = static_cast<uint16_t>(amount);
        this->SetPlannedDemand(planned);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(TheMostProfitableToolIsMade, SawMakersFixture)
{
    // T119 „Nur herstellen, was sich lohnt“ (Nutzer 2026-12-31): „Schlechteres billiges Werkzeug kann auch gutes teures
    // Werkzeug verdrängen. Es kommt ganz drauf an, was sich mehr lohnt.“
    const nobUsual& cheapMaker = placeConnectedBuilding(CHEAP_MAKER, Position(-5, 2));
    const nobUsual& goodMaker = placeConnectedBuilding(GOOD_MAKER, Position(-3, -3));
    hq().AddToInventory(GoodCounts::make(GoodType::Coal, 300), true);
    updateAll();
    // Kein Gebäude hat einen Platz für eine Säge: Niemand macht eine
    BOOST_TEST(distribution().IsUnwanted(CHEAP_SAW));
    BOOST_TEST(distribution().IsUnwanted(GOOD_SAW));

    // Ein Sägewerk mit leerem Platz: Die GoodSaw lohnt sich mehr, nur sie entsteht
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    updateAll();
    BOOST_TEST_REQUIRE(worths().CanBeMadeNow(CHEAP_SAW));
    BOOST_TEST_REQUIRE(worths().CanBeMadeNow(GOOD_SAW));
    BOOST_TEST((choose(sawmill) == GOOD_SAW));
    BOOST_TEST(!distribution().IsUnwanted(GOOD_SAW));
    BOOST_TEST(distribution().IsUnwanted(CHEAP_SAW));
    BOOST_TEST((distribution().GetState(CHEAP_SAW) == civ::WareDistState::NotNeeded));
    BOOST_TEST(!goodMaker.IsProductionStopped());
    BOOST_TEST(cheapMaker.IsProductionStopped());

    // Es gibt keine Coal mehr: Eine GoodSaw kann jetzt niemand machen, also die billige
    const unsigned numCoal = countInHQ(GoodType::Coal);
    hq().TakeWares(GoodType::Coal, numCoal, WareUse::Lost);
    updateAll();
    BOOST_TEST_REQUIRE(!worths().CanBeMadeNow(GOOD_SAW));
    BOOST_TEST((choose(sawmill) == CHEAP_SAW));
    BOOST_TEST(!distribution().IsUnwanted(CHEAP_SAW));
    BOOST_TEST(distribution().IsUnwanted(GOOD_SAW));

    // Liegt eine GoodSaw im Lager, zählt ihr Preis dort: Das Sägewerk nimmt sie, und niemand macht eine
    hq().AddToInventory(GoodCounts::make(GOOD_SAW, 1), true);
    updateAll();
    BOOST_TEST((choose(sawmill) == GOOD_SAW));
    BOOST_TEST(distribution().IsUnwanted(CHEAP_SAW));
    BOOST_TEST(distribution().IsUnwanted(GOOD_SAW));
}

BOOST_FIXTURE_TEST_CASE(AToolThatDoesNotPayIsNotMade, SawMakersFixture)
{
    // Regel 4 und 7: Eine DearSaw kostet je Arbeitsschritt mehr, als sie bringt. Der Platz bleibt leer, auch wenn es
    // kein anderes Werkzeug gibt
    const nobUsual& dearMaker = placeConnectedBuilding(DEAR_MAKER, Position(-5, 2));
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    updateAll();
    BOOST_TEST_REQUIRE(worths().CanBeMadeNow(VERY_DEAR_SAW));
    BOOST_TEST((choose(sawmill) == GoodType::Nothing));
    BOOST_TEST(distribution().IsUnwanted(VERY_DEAR_SAW));
    BOOST_TEST(dearMaker.IsProductionStopped());
    // Bestellt der Spieler sie, entsteht sie trotzdem
    this->ChangeWareOrders(VERY_DEAR_SAW, 1);
    updateAll();
    BOOST_TEST(!dearMaker.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(PlacesDoNotWaitForWhatIsTooScarce, SawMakersFixture)
{
    // Eine GoodSaw braucht 2 Coal, es gibt nur 2: Ein Sägewerk bekommt die GoodSaw, das andere eine CheapSaw. Fragten
    // beide die GoodSaw an, bliebe ein Platz leer, bis es wieder Coal gibt
    placeConnectedBuilding(CHEAP_MAKER, Position(-5, 2));
    placeConnectedBuilding(GOOD_MAKER, Position(-3, -3));
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    placeConnectedBuilding(BuildingType::Sawmill, Position(5, 3));
    hq().TakeWares(GoodType::Coal, countInHQ(GoodType::Coal), WareUse::Lost);
    hq().AddToInventory(GoodCounts::make(GoodType::Coal, 2), true);
    updateAll();
    civ::ToolChooser chooser(world.GetPlayer(0));
    BOOST_TEST((chooser.Choose(sawmill, 0) == GOOD_SAW));
    chooser.Take(GOOD_SAW);
    BOOST_TEST((chooser.Choose(sawmill, 0) == CHEAP_SAW));
    BOOST_TEST(!distribution().IsUnwanted(GOOD_SAW));
    BOOST_TEST(!distribution().IsUnwanted(CHEAP_SAW));
    // Mit genug Coal wollen beide die GoodSaw
    hq().AddToInventory(GoodCounts::make(GoodType::Coal, 100), true);
    updateAll();
    BOOST_TEST(!distribution().IsUnwanted(GOOD_SAW));
    BOOST_TEST(distribution().IsUnwanted(CHEAP_SAW));
}

namespace {
/// Dazu ein CoalMaker: 1 Wood wird 1 Coal
WorldDescription makeCoalMakerDesc()
{
    WorldDescription desc = makeSawMakersDesc();
    WorkshopDesc maker = desc.workshops.front();
    maker.name = maker.title = "CoalMaker";
    maker.worker.title = "CoalWorker";
    maker.inputs = {InputDesc{{"Wood"}}};
    maker.outputs = {{"Coal"}};
    desc.workshops.push_back(maker);
    return desc;
}
struct CoalMakerFixture : public SawMakersFixture
{
    CoalMakerFixture() : SawMakersFixture(makeCoalMakerDesc()) {}
};
} // namespace

BOOST_FIXTURE_TEST_CASE(InputsCountIfABuildingCanMakeThem, CoalMakerFixture)
{
    // Es liegt keine Coal da, und in den letzten 10 Minuten entstand keine, aber ein Gebäude kann sie herstellen. Dann
    // gilt auch eine GoodSaw als herstellbar. Sonst bestellte nie jemand eine, Coal wäre nichts wert, und das Gebäude
    // hielte wegen Verlust für immer an
    placeConnectedBuilding(GOOD_MAKER, Position(-3, -3));
    hq().TakeWares(GoodType::Coal, countInHQ(GoodType::Coal), WareUse::Lost);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 20), true);
    updateAll();
    BOOST_TEST_REQUIRE(!worths().CanBeMadeNow(GOOD_SAW));
    placeConnectedBuilding(getCustomBuilding(3), Position(-5, 2));
    updateAll();
    BOOST_TEST(countInHQ(GoodType::Coal) == 0u);
    BOOST_TEST(worths().CanBeMadeNow(GOOD_SAW));
}

BOOST_FIXTURE_TEST_CASE(TheCheapestToolForAJobIsMade, SawMakersFixture)
{
    // Wer mit einem Werkzeug Bauarbeiter oder Planierer wird, dem nützt jedes gleich viel: Es entsteht das billigste.
    // Liegt eins im Lager, nimmt er das, auch wenn es wertvoller ist
    placeConnectedBuilding(CHEAP_MAKER, Position(-5, 2));
    placeConnectedBuilding(GOOD_MAKER, Position(-3, -3));
    hq().AddToInventory(GoodCounts::make(GoodType::Coal, 300), true);
    updateAll();
    BOOST_TEST_REQUIRE(worths().GetCostNow(CHEAP_SAW) < worths().GetCostNow(GOOD_SAW));
    const std::vector<GoodType> tools = {GOOD_SAW, CHEAP_SAW};
    BOOST_TEST((civ::ToolChooser(world.GetPlayer(0)).ChooseForJob(tools) == CHEAP_SAW));
    hq().AddToInventory(GoodCounts::make(GOOD_SAW, 1), true);
    BOOST_TEST((civ::ToolChooser(world.GetPlayer(0)).ChooseForJob(tools) == GOOD_SAW));
}

BOOST_FIXTURE_TEST_CASE(ToolsAreReplacedInTime, SawMakersFixture)
{
    // Regel 3: Eine Säge, für die das Sägewerk in den nächsten 10 Minuten Ersatz bestellt, wird schon jetzt angefragt
    const nobUsual& cheapMaker = placeConnectedBuilding(CHEAP_MAKER, Position(-5, 2));
    hq().AddToInventory(GoodCounts::make(GOOD_SAW, 1), true);
    const nobUsual& sawmill = placeConnectedBuilding(BuildingType::Sawmill);
    RTTR_EXEC_TILL(1000, sawmill.GetToolSlots()[0].tool == GOOD_SAW);
    updateAll();
    const nobUsual::ToolSlot& slot = sawmill.GetToolSlots()[0];
    const unsigned atOrder = civ::getActiveContent().GetToolReorderSteps(GOOD_SAW);
    const unsigned minutes = (slot.stepsLeft - atOrder) * sawmill.GetStepGFs() / 1200u;
    BOOST_TEST_REQUIRE(!slot.ordered);
    BOOST_TEST(!sawmill.NeedsToolOrderIn(slot, minutes - 1u));
    BOOST_TEST(sawmill.NeedsToolOrderIn(slot, minutes + 1u));
    // Sie hält noch lange: Niemand macht eine neue
    BOOST_TEST_REQUIRE(minutes > civ::BALANCE_MINUTES);
    BOOST_TEST(distribution().IsUnwanted(CHEAP_SAW));
    BOOST_TEST(cheapMaker.IsProductionStopped());
}

namespace {
/// Die Copperworks (Werkstatt 0) macht TestSaw aus Coal, der Smelter (Werkstatt 1) verbraucht auch Coal
WorldDescription makeToolMakerDesc()
{
    WorldDescription desc = makeDesc();
    // Sie hält so lange, dass sie sich auch mit sehr teurer Coal lohnt
    desc.tools[2].durability = 1000;
    WorkshopDesc copperworks;
    copperworks.name = "Copperworks";
    copperworks.title = "CopperworksTitle";
    copperworks.size = "small";
    copperworks.cost = {{{"Boards"}, 2}};
    copperworks.look = "Metalworks";
    copperworks.worker.title = "CopperworksWorker";
    copperworks.worker.look = "Metalworker";
    copperworks.inputs = {InputDesc{{"Coal"}}};
    copperworks.outputs = {{"TestSaw"}};
    copperworks.workTime = 200;
    desc.workshops.push_back(copperworks);
    WorkshopDesc smelter = copperworks;
    smelter.name = "Smelter";
    smelter.title = "SmelterTitle";
    smelter.outputs = {{"Iron"}};
    desc.workshops.push_back(smelter);
    return desc;
}
const BuildingType COPPERWORKS = getCustomBuilding(0);
const BuildingType SMELTER = getCustomBuilding(1);

struct ToolMakerFixture : public ToolWorldFixture
{
    nobUsual* copperworks;

    ToolMakerFixture() : ToolWorldFixture(makeToolMakerDesc())
    {
        copperworks = &placeConnectedBuilding(COPPERWORKS);
        placeConnectedBuilding(SMELTER, Position(-5, 2));
        hq().AddToInventory(GoodCounts::make(TEST_SAW, 3), true);
        BOOST_TEST_REQUIRE(countInHQ(GoodType::Coal) == 0u);
    }
    /// Die Knappheit ist ein Mittel über mehrere Rechnungen
    void updateAll()
    {
        for(unsigned i = 0; i < 20; i++)
            civ::updateDistribution(world, 0);
    }
    const civ::WareDistribution& distribution() { return world.GetPlayer(0).GetWareDistribution(); }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ToolsNobodyNeedsAreNotMade, ToolMakerFixture)
{
    // Nutzer 2026-12-31: 3 Sägen liegen im Lager, kein Gebäude braucht eine. Die Copperworks hält an, auch wenn genug
    // Coal da ist. Bis dahin machte sie einen Vorrat von 16
    hq().AddToInventory(GoodCounts::make(GoodType::Coal, 100), true);
    updateAll();
    BOOST_TEST(distribution().IsUnwanted(TEST_SAW));
    BOOST_TEST((distribution().GetState(TEST_SAW) == civ::WareDistState::NotNeeded));
    BOOST_TEST(copperworks->IsProductionStopped());
    // Eine Bestellung des Spielers geht vor
    this->ChangeWareOrders(TEST_SAW, 1);
    updateAll();
    BOOST_TEST(!copperworks->IsProductionStopped());
    this->ChangeWareOrders(TEST_SAW, -1);
    updateAll();
    BOOST_TEST(copperworks->IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(NeededToolIsMadeFromLackingInputs, ToolMakerFixture)
{
    // Gegenprobe: Ein Sägewerk fragt eine Säge an, im Lager liegt keine. Die Copperworks arbeitet, auch wenn Coal knapp
    // ist
    hq().TakeWares(TEST_SAW, 3, WareUse::Lost);
    updateAll();
    BOOST_TEST_REQUIRE(copperworks->IsProductionStopped());
    MapPoint pos = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadius(hqPos, 7))
    {
        if(world.GetBQ(pt, 0) >= BuildingQuality::House && world.GetNode(pt).owner == 1u)
            pos = pt;
    }
    BOOST_TEST_REQUIRE(pos.isValid());
    BuildingFactory::CreateBuilding(world, BuildingType::Sawmill, pos, 0, Nation::Romans);
    this->BuildRoadForBlds(pos, hqPos);
    RTTR_SKIP_GFS(400);
    updateAll();
    BOOST_TEST_REQUIRE(distribution().GetScarcity(GoodType::Coal) > civ::SCARCITY_UNIT);
    BOOST_TEST(countInHQ(TEST_SAW) == 0u);
    BOOST_TEST(!distribution().IsUnwanted(TEST_SAW));
    BOOST_TEST(!copperworks->IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(WorkerBringsToolsBackFromDemolishedBuilding, ToolWorldFixture)
{
    civ::startNewGame(world);
    const unsigned numAxes = countInHQ(GoodType::Axe);
    BOOST_TEST_REQUIRE(numAxes >= 1u);
    const nobUsual& woodcutter = placeConnectedBuilding(BuildingType::Woodcutter);
    const MapPoint bldPos = woodcutter.GetPos();
    RTTR_EXEC_TILL(1000, woodcutter.HasWorker() && woodcutter.GetToolSlots()[0].tool == GoodType::Axe);
    // Tools in buildings are not part of the inventory (the replacement was ordered at once, too)
    BOOST_TEST(countInHQ(GoodType::Axe) < numAxes);
    BOOST_TEST(inventory()[GoodType::Axe] < numAxes);
    BOOST_TEST(inventory()[Job::Woodcutter] == 1u);
    const unsigned numHelpers = inventory()[Job::Helper];

    // The axe is still good (at least half of its durability): The worker takes it and the replacement home and is a
    // helper again
    BOOST_TEST_REQUIRE(woodcutter.GetToolSlots()[0].stepsLeft >= 2u);
    this->DestroyBuilding(bldPos);
    RTTR_EXEC_TILL(2000, countInHQ(GoodType::Axe) == numAxes);
    BOOST_TEST(inventory()[GoodType::Axe] == numAxes);
    BOOST_TEST(hq().GetNumVisualWares(GoodType::Axe) == numAxes);
    BOOST_TEST(inventory()[Job::Woodcutter] == 0u);
    BOOST_TEST(countInHQ(Job::Woodcutter) == 0u);
    BOOST_TEST(hq().GetNumVisualFigures(Job::Woodcutter) == 0u);
    BOOST_TEST(inventory()[Job::Helper] > numHelpers);
}

BOOST_FIXTURE_TEST_CASE(SerializeTools, ToolWorldFixture)
{
    civ::startNewGame(world);
    hq().AddToInventory(GoodCounts::make(TEST_SAW, 3), true);
    const MapPoint bldPos = placeConnectedBuilding(BuildingType::Sawmill).GetPos();
    RTTR_EXEC_TILL(2000, world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0].tool == TEST_SAW);
    hq().AddToInventory(GoodCounts::make(GoodType::Wood, 40), true);
    // Save while the replacement is on its way
    RTTR_EXEC_TILL(8000, world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0].tool == TEST_SAW
                           && world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0].ordered);
    const nobUsual::ToolSlot slotBefore = world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0];
    const unsigned speedBefore = world.GetSpecObj<nobUsual>(bldPos)->ScaleWorkDuration(100);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    const nobUsual* sawmill = world.GetSpecObj<nobUsual>(bldPos);
    BOOST_TEST_REQUIRE(sawmill);
    BOOST_TEST_REQUIRE(sawmill->GetToolSlots().size() == 1u);
    const nobUsual::ToolSlot& slot = sawmill->GetToolSlots()[0];
    BOOST_TEST((slot.tool == slotBefore.tool));
    BOOST_TEST(slot.stepsLeft == slotBefore.stepsLeft);
    BOOST_TEST((slot.spare == slotBefore.spare));
    BOOST_TEST_REQUIRE(slot.ordered);
    BOOST_TEST((slot.ordered->type == TEST_SAW));
    BOOST_TEST(sawmill->ScaleWorkDuration(100) == speedBefore);
    // It goes on: The replacement arrives and all 3 saws are used up
    RTTR_EXEC_TILL(6000, world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0].spare == TEST_SAW);
    RTTR_EXEC_TILL(30000, world.GetSpecObj<nobUsual>(bldPos)->GetToolSlots()[0].tool == GoodType::Nothing);
    BOOST_TEST(world.GetPlayer(0).GetInventory()[TEST_SAW] == 0u);
}

BOOST_AUTO_TEST_SUITE_END()

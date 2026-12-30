// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "TerrainBQOutput.h"
#include "files.h"
#include "helpers/Range.h"
#include "helpers/containerUtils.h"
#include "legacy/TerrainData.h"
#include "lua/GameDataLoader.h"
#include "gameData/CivContentDesc.h"
#include "gameData/EdgeDesc.h"
#include "gameData/TechnologyDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/ConfigOverride.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <sstream>

namespace bfs = boost::filesystem;
namespace bnw = boost::nowide;

BOOST_AUTO_TEST_SUITE(GameData)

BOOST_AUTO_TEST_CASE(BQ_Output)
{
    std::stringstream s;
    s << TerrainBQ::Nothing;
    BOOST_TEST(s.str() == "Nothing");
    s.str("");
    s << TerrainBQ::Mine;
    BOOST_TEST(s.str() == "Mine");
}

template<class Container, class Predicate>
static std::vector<std::string> getNames(const Container& items, Predicate&& predicate)
{
    std::vector<std::string> result;
    for(const auto& item : items)
    {
        if(predicate(item))
            result.push_back(item.name);
    }
    return result;
}

BOOST_AUTO_TEST_CASE(IndexingToDescriptionVector)
{
    struct name_t
    {};
    using idx_t = DescIdx<name_t>;
    {
        // Default construct index is false-ish
        idx_t idx;
        BOOST_TEST(!idx);
        // With a value it is true-ish
        idx = idx_t(5);
        BOOST_TEST(!!idx);
    }

    DescriptionVector<std::string, idx_t::index_type> vec;
    vec.push_back("0");
    vec.push_back("1");
    vec.push_back("2");
    BOOST_TEST(vec[idx_t(0)] == "0");
    BOOST_TEST(vec[idx_t(1)] == "1");
    BOOST_TEST(vec[idx_t(2)] == "2");

    std::vector<idx_t> indices;
    for(const auto i : vec.indices())
        indices.push_back(i);
    BOOST_TEST((indices == std::vector<idx_t>{idx_t(0), idx_t(1), idx_t(2)}));
}

BOOST_AUTO_TEST_CASE(LoadGameData)
{
    WorldDescription worldDesc;
    loadGameData(worldDesc);
    // The original edges (3 landscapes with 5 edges, one less in winter) and those of the new soils (world.lua)
    BOOST_TEST(worldDesc.edges.size() >= 3u * 5u - 1u);
    BOOST_TEST(worldDesc.terrain.size() >= 3u * NUM_TTS);
    for(unsigned l = 0; l < NUM_LTS; l++)
    {
        // indexOf(name) in these arrays should be the original RTTR index as in TerrainData
        const std::vector<std::string> tNames = getNames(
          worldDesc.terrain, [l, &worldDesc](const TerrainDesc& t) { return worldDesc.get(t.landscape).s2Id == l; });
        const std::vector<std::string> eNames = getNames(
          worldDesc.edges, [l, &worldDesc](const EdgeDesc& e) { return worldDesc.get(e.landscape).s2Id == l; });
        const auto lt = Landscape(l);
        for(const unsigned i : helpers::range(NUM_TTS))
        {
            const auto t = TerrainType(i);
            const TerrainDesc& desc = worldDesc.terrain.get(worldDesc.terrain.getIndex(tNames[i]));
            BOOST_TEST(desc.s2Id == TerrainData::GetTextureIdentifier(t));
            const EdgeType newEdge =
              !desc.edgeType ? ET_NONE : EdgeType((helpers::indexOf(eNames, worldDesc.get(desc.edgeType).name) + 1));
            BOOST_TEST(newEdge == TerrainData::GetEdgeType(lt, t));
            BOOST_TEST(desc.GetBQ() == TerrainData::GetBuildingQuality(t));
            BOOST_TEST(!desc.Is(ETerrain::Walkable)
                       == (TerrainData::GetBuildingQuality(t) == TerrainBQ::Nothing
                           || TerrainData::GetBuildingQuality(t) == TerrainBQ::Danger));
            BOOST_TEST(desc.Is(ETerrain::Mineable) == (TerrainData::GetBuildingQuality(t) == TerrainBQ::Mine));
            BOOST_TEST(desc.Is(ETerrain::Buildable) == (TerrainData::GetBuildingQuality(t) == TerrainBQ::Castle));
            BOOST_TEST(desc.Is(ETerrain::Shippable) == TerrainData::IsUsableByShip(t));
            BOOST_TEST((desc.kind == TerrainKind::Snow) == TerrainData::IsSnow(lt, t));

            BOOST_TEST((desc.IsUsableByAnimals() || desc.kind == TerrainKind::Snow)
                       == (TerrainData::IsUsableByAnimals(t) || TerrainData::IsSnow(lt, t)));
            BOOST_TEST(desc.IsVital() == TerrainData::IsVital(t));
            BOOST_TEST(desc.minimapColor == TerrainData::GetColor(lt, t));
        }
    }
    // TerrainData::PrintEdgePrios();
}

BOOST_AUTO_TEST_CASE(DetectError)
{
    rttr::test::TmpFolder tmp;
    rttr::test::ConfigOverride _("RTTR", tmp);
    auto worldPath = RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "world";
    create_directories(worldPath);
    {
        bnw::ofstream file(worldPath / "default.lua");
        BOOST_TEST_REQUIRE(!!(file << "empty = true"));
    }
    WorldDescription desc;
    BOOST_REQUIRE_NO_THROW(loadGameData(desc));

    {
        bnw::ofstream file(worldPath / "default.lua");
        BOOST_TEST_REQUIRE(!!(file << "syntax{-error"));
    }
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    BOOST_CHECK_THROW(loadGameData(desc), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(LoadTechnologies)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << R"(
rttr:AddTechnology{ name = "a", title = "A", era = 0, cost = { Boards = 2, Stones = 1 },
                    knowledge = { LWP = 3, MWP = 1 }, unlocks = { buildings = { "Farm" } } }
rttr:AddTechnology{ name = "b", title = "B", description = "Desc", era = 2, requires = { "a" }, time = 30,
                    exclusive = true, addon = "WINE", aiPriority = 5 }
rttr:AddTechnology{ name = "x" }
rttr:AddTechnology{ name = "c", requires = { "b", { "a", "x" } } }
rttr:SetBuilding{ name = "Headquarters", knowledge = { LWP = 5, IWP = 5, MWP = 5 } }
rttr:SetBuilding{ name = "Catapult", knowledge = { MWP = -5 } }
rttr:SetBuilding{ name = "Woodcutter", knowledge = { IWP = 2 } }
)";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    BOOST_TEST_REQUIRE(desc.technologies.size() == 4u);
    const TechnologyDesc& a = *desc.technologies.tryGet("a");
    BOOST_TEST(a.title == "A");
    BOOST_TEST(a.cost.size() == 2u);
    // Alphabetisch, jeder Eintrag eine Tag-Abfrage
    BOOST_TEST((a.cost[0].tags == TagQuery{"Boards"}));
    BOOST_TEST(a.cost[0].amount == 2u);
    BOOST_TEST((a.cost[1].tags == TagQuery{"Stones"}));
    BOOST_TEST(a.cost[1].amount == 1u);
    BOOST_TEST((a.unlockedBuildings == std::vector<std::string>{"Farm"}));
    BOOST_TEST(!a.exclusive);
    BOOST_TEST((a.knowledge == KnowledgeValues{3, 0, 1}));
    const TechnologyDesc& b = *desc.technologies.tryGet("b");
    BOOST_TEST(b.description == "Desc");
    BOOST_TEST(b.era == 2u);
    BOOST_TEST((b.requirements == std::vector<std::vector<std::string>>{{"a"}}));
    BOOST_TEST(b.time == 30u);
    BOOST_TEST(b.exclusive);
    BOOST_TEST(b.requiredAddon == "WINE");
    BOOST_TEST(b.aiPriority == 5);
    BOOST_TEST((b.knowledge == KnowledgeValues{0, 0, 0}));
    // b and (a or x)
    const TechnologyDesc& c = *desc.technologies.tryGet("c");
    BOOST_TEST((c.requirements == std::vector<std::vector<std::string>>{{"b"}, {"a", "x"}}));

    BOOST_TEST_REQUIRE(desc.buildingKnowledge.size() == 3u);
    BOOST_TEST((desc.buildingKnowledge.at("Headquarters") == KnowledgeValues{5, 5, 5}));
    BOOST_TEST((desc.buildingKnowledge.at("Catapult") == KnowledgeValues{0, 0, -5}));
    BOOST_TEST((desc.buildingKnowledge.at("Woodcutter") == KnowledgeValues{0, 2, 0}));
}

BOOST_AUTO_TEST_CASE(DetectInvalidTechnologies)
{
    const auto expectLoadFailure = [](const std::string& content) {
        rttr::test::TmpFolder tmp;
        {
            bnw::ofstream file(tmp / "default.lua");
            file << content;
        }
        WorldDescription desc;
        GameDataLoader loader(desc, tmp);
        rttr::test::LogAccessor logAcc;
        BOOST_TEST(!loader.Load());
    };
    // A list of alternatives needs at least two, every technology only once, only names
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a" }
rttr:AddTechnology{ name = "b", requires = { { "a" } } })");
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a" }
rttr:AddTechnology{ name = "x" }
rttr:AddTechnology{ name = "b", requires = { "a", { "a", "x" } } })");
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a" }
rttr:AddTechnology{ name = "b", requires = { { "a", 3 } } })");
    // Prerequisite defined after use (would allow cycles)
    expectLoadFailure(R"(rttr:AddTechnology{ name = "b", requires = { "a" } }
rttr:AddTechnology{ name = "a" })");
    // Duplicate name
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a" }
rttr:AddTechnology{ name = "a" })");
    // Unknown key (typo)
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a", cots = { Boards = 1 } })");
    // Zero cost
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a", cost = { Boards = 0 } })");
    // Invalid era
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a", era = 7 })");
    // Unknown kind of knowledge
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a", knowledge = { XWP = 1 } })");
    // Negative knowledge costs
    expectLoadFailure(R"(rttr:AddTechnology{ name = "a", knowledge = { LWP = -1 } })");
    // Building knowledge must be a table
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", knowledge = 2 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", knowledge = { Iwp = 2 } })");
    // Building set twice
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", knowledge = { IWP = 2 } }
rttr:SetBuilding{ name = "Woodcutter", knowledge = { IWP = 3 } })");
    // The former functions name their replacement
    expectLoadFailure(R"(rttr:SetBuildingKnowledge{ Woodcutter = { IWP = 2 } })");
}

BOOST_AUTO_TEST_CASE(LoadBuiltinBuildings)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << R"(
rttr:SetBuilding{ name = "Woodcutter", title = "Holzfaeller", size = "medium", cost = { Boards = 3 },
    look = "Sawmill", worker = { title = "Faeller", look = "Carpenter" }, collect = { radius = 9 },
    outputRatio = 1.5, tools = { baseSpeed = 25, tools = { "Axe" } }, workTime = 100, waitTime = 200,
    aiNearBorder = false, knowledge = { IWP = 2 } }
rttr:SetBuilding{ name = "Sawmill", storage = 4, waitAfterTime = 0, inputs = { "Wood", { tags = "Coal", amount = 0.5 } },
    outputs = { "Boards", { "Planks", steps = 2 } }, inheritProperties = true }
rttr:SetBuilding{ name = "IronMine", mine = { resource = "Gold" } }
rttr:SetBuilding{ name = "Barracks", military = { soldiers = 4, radius = 9, coins = 0 } }
rttr:SetBuilding{ name = "Storehouse", warehouse = { capacity = 300 } }
)";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    BOOST_TEST_REQUIRE(desc.builtinBuildings.size() == 5u);
    const BuiltinBuildingDesc& woodcutter = desc.builtinBuildings[0];
    BOOST_TEST(woodcutter.name == "Woodcutter");
    BOOST_TEST(*woodcutter.title == "Holzfaeller");
    BOOST_TEST(*woodcutter.size == "medium");
    BOOST_TEST(*woodcutter.look == "Sawmill");
    BOOST_TEST(*woodcutter.workerTitle == "Faeller");
    BOOST_TEST(*woodcutter.workerLook == "Carpenter");
    BOOST_TEST(*woodcutter.collectRadius == 9u);
    BOOST_TEST(!woodcutter.plantRadius);
    BOOST_TEST(*woodcutter.workTime == 100u);
    BOOST_TEST(*woodcutter.waitTime == 200u);
    BOOST_TEST(!woodcutter.waitAfterTime);
    BOOST_TEST(*woodcutter.aiNearBorder == false);
    BOOST_TEST(woodcutter.fields.size() == 12u);
    const BuiltinBuildingDesc& sawmill = desc.builtinBuildings[1];
    BOOST_TEST(*sawmill.storage == 4u);
    BOOST_TEST(*sawmill.waitAfterTime == 0u);
    BOOST_TEST(!sawmill.title);
    BOOST_TEST_REQUIRE(sawmill.inputs->size() == 2u);
    BOOST_TEST(((*sawmill.inputs)[1].tags == TagQuery{"Coal"}));
    BOOST_TEST((*sawmill.inputs)[1].amount == 50u);
    BOOST_TEST_REQUIRE(sawmill.outputs->size() == 2u);
    BOOST_TEST(((*sawmill.outputs)[1] == TagQuery{"Planks"}));
    BOOST_TEST((sawmill.outputSteps == std::vector<unsigned>{100u, 200u}));
    BOOST_TEST(*sawmill.inheritProperties);
    BOOST_TEST(!woodcutter.inputs);
    BOOST_TEST(!woodcutter.outputs);
    BOOST_TEST(*desc.builtinBuildings[2].mineResource == "Gold");
    const MilitaryDesc& military = *desc.builtinBuildings[3].military;
    BOOST_TEST(military.soldiers == 4u);
    BOOST_TEST(military.radius == 9u);
    BOOST_TEST(!military.vision);
    BOOST_TEST(military.coins == 0u);
    // Values of the former tables
    BOOST_TEST((desc.buildingKnowledge.at("Woodcutter") == KnowledgeValues{0, 2, 0}));
    BOOST_TEST(desc.buildingOutputRatios.at("Woodcutter") == 150u);
    BOOST_TEST(desc.buildingTools.at("Woodcutter").baseSpeed == 25u);
    BOOST_TEST(desc.buildingCosts.count("Woodcutter") == 1u);
    BOOST_TEST(desc.warehouseCapacity.at("Storehouse") == 300u);
}

BOOST_AUTO_TEST_CASE(DetectInvalidBuiltinBuildings)
{
    const auto expectLoadFailure = [](const std::string& content) {
        rttr::test::TmpFolder tmp;
        {
            bnw::ofstream file(tmp / "default.lua");
            file << content;
        }
        WorldDescription desc;
        GameDataLoader loader(desc, tmp);
        rttr::test::LogAccessor logAcc;
        BOOST_TEST_INFO(content);
        BOOST_TEST(!loader.Load());
    };
    // Unknown field, invalid values
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", wokTime = 100 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", size = "huge" })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", workTime = 0 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", workTime = 1.5 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", waitTime = 0 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", waitTime = 65536 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", collect = { radius = 21 } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", collect = { radius = 0 } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Woodcutter", worker = { } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Sawmill", storage = 0 })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "IronMine", mine = { } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Storehouse", warehouse = { capacity = 0 } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Barracks", military = { soldiers = 0, radius = 9, coins = 1 } })");
    // Eingänge und Produkte
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", outputs = { } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", inheritProperties = true })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", outputChoice = "knowledge" })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", inputs = { { tags = "Grain", amount = -1 } } })");
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", outputs = { { "Flour", steps = 0 } } })");
    // Set twice
    expectLoadFailure(R"(rttr:SetBuilding{ name = "Mill", workTime = 100 }
rttr:SetBuilding{ name = "Mill", waitTime = 100 })");
    // The former functions name their replacement
    expectLoadFailure(R"(rttr:SetBuildingCost{ Woodcutter = { Boards = 1 } })");
    expectLoadFailure(R"(rttr:SetBuildingTools{ Woodcutter = { baseSpeed = 25 } })");
    expectLoadFailure(R"(rttr:SetBuildingOutputRatio{ Woodcutter = 2 })");
    expectLoadFailure(R"(rttr:SetWarehouseCapacity{ Storehouse = 100 })");
}

BOOST_AUTO_TEST_CASE(LoadWaresAndWorkshops)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << R"(
rttr:AddWare{ name = "Raw", title = "Rohstoff", kind = "RawKind", properties = { "A", "B" }, look = "Stones",
              transport = "Stones", knowledge = { LWP = 1 } }
rttr:AddWare{ name = "Product", kind = { "KindA", "KindB" }, look = "Boards", transport = "Boards" }
rttr:SetWare{ Boards = { kind = "Bretter", properties = { "Nadelholz" } } }
rttr:SetWare{ Stones = { kind = { "Wall", "Roof" } }, Wood = { name = "PineLog", kind = { "Wood" } } }
rttr:AddWorkshop{ name = "Shop", title = "Werkstatt", description = "Desc", size = "medium",
                  cost = { Boards = 2, Stones = 1 }, look = "Sawmill",
                  worker = { title = "Arbeiter", look = "Carpenter" },
                  inputs = { "Raw", { "Bretter", "Nadelholz" }, { tags = "RawKind", amount = 2.5, storage = 3 } },
                  outputs = { "Product" },
                  inheritProperties = true, storage = 4, workTime = 20, waitTime = 5 }
rttr:AddWorkshop{ name = "Shop2", size = "small", look = "Woodcutter", outputs = { "Product" }, workTime = 1,
                  worker = { look = "Helper" } }
)";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    BOOST_TEST_REQUIRE(desc.wares.size() == 2u);
    const WareDesc& raw = desc.wares[0];
    BOOST_TEST(raw.name == "Raw");
    BOOST_TEST(raw.title == "Rohstoff");
    BOOST_TEST((raw.kind == std::vector<std::string>{"RawKind"}));
    BOOST_TEST((raw.properties == std::vector<std::string>{"A", "B"}));
    BOOST_TEST(raw.look == "Stones");
    BOOST_TEST(raw.transport == "Stones");
    BOOST_TEST((raw.knowledge == KnowledgeValues{1, 0, 0}));
    BOOST_TEST(desc.wares[1].title == "Product"); // Default: name
    BOOST_TEST((desc.wares[1].kind == std::vector<std::string>{"KindA", "KindB"}));
    BOOST_TEST((desc.builtinWares.at("Stones").kind == std::vector<std::string>{"Wall", "Roof"}));
    BOOST_TEST(desc.builtinWares.at("Stones").name.empty());
    BOOST_TEST(desc.builtinWares.at("Wood").name == "PineLog");
    BOOST_TEST_REQUIRE(desc.builtinWares.count("Boards") == 1u);
    BOOST_TEST((desc.builtinWares.at("Boards").kind == std::vector<std::string>{"Bretter"}));
    BOOST_TEST((desc.builtinWares.at("Boards").properties == std::vector<std::string>{"Nadelholz"}));

    BOOST_TEST_REQUIRE(desc.workshops.size() == 2u);
    const WorkshopDesc& shop = desc.workshops[0];
    BOOST_TEST(shop.name == "Shop");
    BOOST_TEST(shop.title == "Werkstatt");
    BOOST_TEST(shop.description == "Desc");
    BOOST_TEST(shop.size == "medium");
    // Short form: alphabetical
    BOOST_TEST_REQUIRE(shop.cost.size() == 2u);
    BOOST_TEST((shop.cost[0].tags == TagQuery{"Boards"}));
    BOOST_TEST(shop.cost[0].amount == 2u);
    BOOST_TEST((shop.cost[1].tags == TagQuery{"Stones"}));
    BOOST_TEST(shop.cost[1].amount == 1u);
    BOOST_TEST(shop.look == "Sawmill");
    BOOST_TEST(shop.worker.title == "Arbeiter");
    BOOST_TEST(shop.worker.look == "Carpenter");
    BOOST_TEST_REQUIRE(shop.inputs.size() == 3u);
    BOOST_TEST((shop.inputs[0].tags == TagQuery{"Raw"}));
    BOOST_TEST(shop.inputs[0].amount == 100u);
    BOOST_TEST(shop.inputs[0].storage == 0u);
    BOOST_TEST((shop.inputs[1].tags == TagQuery{"Bretter", "Nadelholz"}));
    BOOST_TEST((shop.inputs[2].tags == TagQuery{"RawKind"}));
    BOOST_TEST(shop.inputs[2].amount == 250u);
    BOOST_TEST(shop.inputs[2].storage == 3u);
    BOOST_TEST((shop.outputs == std::vector<TagQuery>{{"Product"}}));
    BOOST_TEST(shop.inheritProperties);
    BOOST_TEST(shop.storage == 4u);
    BOOST_TEST(shop.workTime == 20u);
    BOOST_TEST(shop.waitTime == 5u);
    const WorkshopDesc& shop2 = desc.workshops[1];
    BOOST_TEST(shop2.inputs.empty());
    BOOST_TEST(shop2.worker.title == "Shop2");
    BOOST_TEST(shop2.storage == 6u);
}

BOOST_AUTO_TEST_CASE(DetectInvalidWaresAndWorkshops)
{
    const auto expectLoadFailure = [](const std::string& content) {
        rttr::test::TmpFolder tmp;
        {
            bnw::ofstream file(tmp / "default.lua");
            file << content;
        }
        WorldDescription desc;
        GameDataLoader loader(desc, tmp);
        rttr::test::LogAccessor logAcc;
        BOOST_TEST(!loader.Load());
    };
    const std::string worker = R"(worker = { look = "Helper" })";
    // Invalid characters in the name
    expectLoadFailure(R"(rttr:AddWare{ name = "Kno chen", look = "Stones", transport = "Stones" })");
    expectLoadFailure(R"(rttr:AddWare{ name = "Bäume", look = "Stones", transport = "Stones" })");
    // Missing look or transport
    expectLoadFailure(R"(rttr:AddWare{ name = "Bones", transport = "Stones" })");
    expectLoadFailure(R"(rttr:AddWare{ name = "Bones", look = "Stones" })");
    // Typo
    expectLoadFailure(R"(rttr:AddWare{ name = "Bones", look = "Stones", transport = "Stones", kinf = "X" })");
    // Tags must be tables
    expectLoadFailure(R"(rttr:SetWare{ Boards = "Bretter" })");
    expectLoadFailure(R"(rttr:SetWare{ Boards = { kind = { } } })");
    expectLoadFailure(R"(rttr:SetWare{ Boards = { name = "Kiefern bretter" } })");
    expectLoadFailure(R"(rttr:SetWare{ Boards = { title = "Bretter" } })");
    expectLoadFailure(R"(rttr:SetWare{ Boards = { kind = "A" } }
rttr:SetWare{ Boards = { kind = "B" } })");
    expectLoadFailure(R"(rttr:SetWareTags{ Boards = { kind = "Bretter" } })");
    expectLoadFailure(R"(rttr:AddWare{ name = "Bones", kind = { "A", 2 }, look = "Stones", transport = "Stones" })");
    // The worker has no tool any more (tools of a workshop: tools = { ... })
    expectLoadFailure(R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { "Boards" },
                      workTime = 1, worker = { tool = "Saw", look = "Helper" } })");
    // Workshops
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "huge", look = "Sawmill", outputs = { "Boards" }, workTime = 1, )"
      + worker + " }");
    expectLoadFailure(R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", workTime = 1, )" + worker
                      + " }");
    expectLoadFailure(R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { "Boards" }, )"
                      + worker + " }");
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { "Boards" }, workTime = 1 })");
    std::string tooManyInputs;
    for(unsigned i = 0; i <= MAX_WORKSHOP_INPUTS; ++i)
        tooManyInputs += "\"A\", ";
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { "Boards" }, workTime = 1,
                      inputs = { )"
      + tooManyInputs + "}, " + worker + " }");
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { "Boards" }, workTime = 1,
                      consume = "any", )"
      + worker + " }");
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", outputs = { 1 }, workTime = 1, )" + worker
      + " }");
    // output does not exist anymore (outputs has all products)
    expectLoadFailure(
      R"(rttr:AddWorkshop{ name = "W", size = "small", look = "Sawmill", output = "Boards", workTime = 1, )" + worker
      + " }");
}

BOOST_AUTO_TEST_CASE(LoadMapGenerator)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << R"(
rttr:SetMapClimate{ heightCooling = 25, nearWaterDistance = 3, lakeMaxSize = 250, waterHumidity = 7,
                    waterHumidityFalloff = 3, waterHumidityStep = 2,
                    previewImages = false, temperatureSpread = 12, humiditySpread = 20.5, riverMinHeight = 40,
                    riverMinLength = 20, mountainBuildSpacing = 8,
                    mountainExceptions = { { temperature = {60, 100}, humidity = {70, 100}, factor = 0.25 } } }
rttr:AddMapZone{ name = "Afrika", title = "Afrika", color = 0xC08040, packages = {
    { name = "regenwald", temperature = {65, 100}, humidity = {60, 100}, height = {0, 40},
      trees = { Palm1 = 2, Palm2 = 1 }, animals = { Deer = 1, Duck = 3 } },
    { trees = { Oak = 1 } }
} }
rttr:AddMapZone{ name = "Europa" }
rttr:AddMapResource{ name = "Wald", object = "trees", amount = "forest", terrain = { "land", "mountain" },
                     cluster = 6, density = 80, zones = { "Afrika" },
                     exceptions = { { temperature = {70, 100}, humidity = {0, 30}, factor = 0.3 } } }
rttr:AddMapResource{ name = "Lehmprobe", object = "stones", amount = 4.5, terrain = { "near_river", "shore_fresh" },
                     temperature = {50, 100}, hqDistance = {0, 20} }
)";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    const MapGenDesc& mapGen = desc.mapGen;
    BOOST_TEST(mapGen.climateSet);
    BOOST_TEST(mapGen.climate.heightCooling == 25u);
    BOOST_TEST(mapGen.climate.nearWaterDistance == 3u);
    BOOST_TEST(mapGen.climate.lakeMaxSize == 250u);
    BOOST_TEST(mapGen.climate.waterHumidity == 7u);
    BOOST_TEST(mapGen.climate.waterHumidityFalloff == 3u);
    BOOST_TEST(mapGen.climate.waterHumidityStep == 2u);
    BOOST_TEST(!mapGen.climate.previewImages);
    BOOST_TEST(mapGen.climate.temperatureSpread == 12.);
    BOOST_TEST(mapGen.climate.humiditySpread == 20.5);
    BOOST_TEST(mapGen.climate.riverMinHeight == 40u);
    BOOST_TEST(mapGen.climate.riverMinLength == 20u);
    BOOST_TEST(mapGen.climate.mountainBuildSpacing == 8u);
    BOOST_TEST(mapGen.climate.mountainFactor.get(65, 75, 0) == 0.25);
    BOOST_TEST(mapGen.climate.mountainFactor.get(65, 65, 0) == 1.);

    BOOST_TEST_REQUIRE(mapGen.zones.size() == 2u);
    const MapZoneDesc& africa = mapGen.zones[0];
    BOOST_TEST(africa.name == "Afrika");
    BOOST_TEST(africa.color == 0xC08040u);
    BOOST_TEST_REQUIRE(africa.packages.size() == 2u);
    const MapZonePackageDesc& rainforest = africa.packages[0];
    BOOST_TEST(rainforest.name == "regenwald");
    BOOST_TEST(rainforest.climate.temperature.minimum == 65u);
    BOOST_TEST(rainforest.climate.height.maximum == 40u);
    BOOST_TEST(rainforest.climate.matches(80, 70, 10));
    BOOST_TEST(!rainforest.climate.matches(80, 70, 50));
    // Sorted by name
    BOOST_TEST_REQUIRE(rainforest.trees.size() == 2u);
    BOOST_TEST(rainforest.trees[0].first == "Palm1");
    BOOST_TEST(rainforest.trees[0].second == 2u);
    BOOST_TEST_REQUIRE(rainforest.animals.size() == 2u);
    BOOST_TEST(rainforest.animals[1].first == "Duck");
    // Without ranges: matches everything
    BOOST_TEST(africa.packages[1].climate.matches(0, 100, 100));
    BOOST_TEST(mapGen.zones[1].title == "Europa");
    BOOST_TEST(mapGen.getZoneIndex("Europa") == 1);
    BOOST_TEST(mapGen.getZoneIndex("Asien") == -1);

    BOOST_TEST_REQUIRE(mapGen.resources.size() == 2u);
    const MapResourceDesc& forest = mapGen.resources[0];
    BOOST_TEST(forest.object == "trees");
    BOOST_TEST(forest.amountSlider == "forest");
    BOOST_TEST(forest.terrain == (toFlag(MapGenTerrain::Land) | toFlag(MapGenTerrain::Mountain)));
    BOOST_TEST(forest.cluster == 6u);
    BOOST_TEST(forest.density == 80u);
    BOOST_TEST((forest.zones == std::vector<std::string>{"Afrika"}));
    BOOST_TEST(forest.factor.get(80, 10, 0) == 0.3);
    BOOST_TEST(forest.factor.get(50, 10, 0) == 1.);
    const MapResourceDesc& sample = mapGen.resources[1];
    BOOST_TEST(sample.amount == 4.5);
    BOOST_TEST(sample.amountSlider.empty());
    BOOST_TEST(sample.terrain == (toFlag(MapGenTerrain::NearRiver) | toFlag(MapGenTerrain::ShoreFresh)));
    BOOST_TEST(sample.climate.temperature.minimum == 50u);
    BOOST_TEST_REQUIRE(sample.hqDistance.has_value());
    BOOST_TEST(sample.hqDistance->second == 20u);
    BOOST_TEST(sample.density == 100u);
    BOOST_TEST(sample.cluster == 0u);
}

BOOST_AUTO_TEST_CASE(CurvesAreLinearBetweenTheirPoints)
{
    // Das Beispiel des Nutzers vom 27.12.2026
    const Curve curve({{70, 1000}, {20, 0}, {100, 500}});
    for(const auto& [x, y] : std::vector<std::pair<int, int>>{
          {0, 0}, {20, 0}, {21, 20}, {45, 500}, {70, 1000}, {85, 750}, {100, 500}, {150, 500}})
        BOOST_TEST(curve.Get(x) == y);
    // Harter Sprung und Werte unter 0
    const Curve step({{20, 2000}, {21, 1000}});
    BOOST_TEST(step.Get(20) == 2000);
    BOOST_TEST(step.Get(21) == 1000);
    const Curve negative({{0, -1000}, {3, 0}});
    BOOST_TEST(negative.Get(1) == -667);
    BOOST_TEST(negative.Get(2) == -333);
    BOOST_TEST(Curve().Get(50) == 1000);
    BOOST_TEST(Curve(300).Get(50) == 300);
}

BOOST_AUTO_TEST_CASE(ClimateFactorsAreMultiplied)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << R"(
rttr:SetMapClimate{ mountainFactor = { humidity = { [40] = 1, [60] = 0.5 }, temperature = { [40] = 1, [60] = 0.5 } } }
rttr:AddMapResource{ name = "Schilf", object = "stones", amount = 20, terrain = { "land" },
    factor = { humidity = { [50] = 0.4, [90] = 1 }, temperature = { [20] = 0, [70] = 1, [100] = 0.5 },
               height = { [40] = 1, [60] = 0 } },
    exceptions = { { temperature = {80, 100}, humidity = {95, 100}, factor = 0 },
                   { temperature = {90, 100}, humidity = {90, 100}, factor = 2 } } }
rttr:AddMapResource{ name = "Stein", object = "stones", amount = 20, terrain = { "land" }, factor = 0.5 }
)";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    const MapClimateFactor& reed = desc.mapGen.resources.at(0).factor;
    // Temperatur 45 (0,5) x Feuchtigkeit 70 (0,7) x Höhe 50 (0,5)
    BOOST_TEST(reed.get(45, 70, 50) == 0.5 * 0.7 * 0.5, boost::test_tools::tolerance(1e-9));
    BOOST_TEST(reed.get(70, 100, 0) == 1., boost::test_tools::tolerance(1e-9));
    BOOST_TEST(reed.get(20, 100, 0) == 0.);
    // Ausnahmen: Die erste passende ersetzt das Ergebnis der Kurven
    BOOST_TEST(reed.get(80, 95, 0) == 0.);
    BOOST_TEST(reed.get(95, 92, 100) == 2.);
    BOOST_TEST(desc.mapGen.resources.at(1).factor.get(10, 20, 30) == 0.5, boost::test_tools::tolerance(1e-9));
    const MapClimateFactor& mountain = desc.mapGen.climate.mountainFactor;
    BOOST_TEST(!mountain.isOne());
    BOOST_TEST(mountain.get(70, 70, 0) == 0.25, boost::test_tools::tolerance(1e-9));
    BOOST_TEST(mountain.get(50, 40, 0) == 0.75, boost::test_tools::tolerance(1e-9));
    BOOST_TEST(MapClimateDesc().mountainFactor.isOne());
}

BOOST_AUTO_TEST_CASE(DetectInvalidMapGenerator)
{
    const auto expectLoadFailure = [](const std::string& content) {
        rttr::test::TmpFolder tmp;
        {
            bnw::ofstream file(tmp / "default.lua");
            file << content;
        }
        WorldDescription desc;
        GameDataLoader loader(desc, tmp);
        rttr::test::LogAccessor logAcc;
        BOOST_TEST(!loader.Load(), content);
    };
    const std::string res = R"(rttr:AddMapResource{ name = "R", object = "stones", amount = 5, terrain = { "land" })";
    // Valid
    {
        rttr::test::TmpFolder tmp;
        {
            bnw::ofstream file(tmp / "default.lua");
            file << res << " }";
        }
        WorldDescription desc;
        GameDataLoader loader(desc, tmp);
        BOOST_TEST(loader.Load());
    }
    // Climate
    expectLoadFailure(R"(rttr:SetMapClimate{ heightCooling = 101 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ nearWaterDistance = 0 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ heightCoolin = 10 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ } rttr:SetMapClimate{ })");
    expectLoadFailure(R"(rttr:SetMapClimate{ temperatureSpread = -1 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ riverMinHeight = 101 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ waterHumidity = 101 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ waterHumidityStep = 0 })");
    // Without a decrease the humidity of the water would reach the whole map
    expectLoadFailure(R"(rttr:SetMapClimate{ waterHumidity = 10, waterHumidityFalloff = 0 })");
    expectLoadFailure(R"(rttr:SetMapClimate{ mountainExceptions = { { height = {0, 50}, factor = 0.5 } } })");
    expectLoadFailure(R"(rttr:SetMapClimate{ mountainFactor = { height = 1 } })");
    // Gibt es seit den Kurven nicht mehr
    expectLoadFailure(R"(rttr:SetMapClimate{ mountainWeights = { { factor = 1 } } })");
    expectLoadFailure(R"(rttr:SetMapClimate{ mountainExceptions = { { factor = -1 } } })");
    expectLoadFailure(R"(rttr:SetMapClimate{ mountainBuildSpacing = 1 })");
    // Zones
    expectLoadFailure(R"(rttr:AddMapZone{ name = "Süd" })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A" } rttr:AddMapZone{ name = "A" })");
    // Baum- und Tierarten: jeder Name (die neuen Arten aus rttr:AddTree und rttr:AddAnimal kennt erst der
    // Kartengenerator), nur das Gewicht zählt
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { { trees = { Mahagoni = "many" } } } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { { animals = { Elephant = "many" } } } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { { temperature = {50, 20} } } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { { temperature = {50, 120} } } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { { humidity = {50} } } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", packages = { "B" } })");
    expectLoadFailure(R"(rttr:AddMapZone{ name = "A", color = 0x1000000 })");
    // Resources
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "no object!", amount = 5, terrain = { "land" } })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", terrain = { "land" } })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", amount = 101, terrain = { "land" } })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", amount = "wood", terrain = { "land" } })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", amount = 5 })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", amount = 5, terrain = { } })");
    expectLoadFailure(R"(rttr:AddMapResource{ name = "R", object = "stones", amount = 5, terrain = { "lake" } })");
    expectLoadFailure(res + R"(, density = 0 })");
    expectLoadFailure(res + R"(, cluster = 500 })");
    expectLoadFailure(res + R"(, hqDistance = {10, 5} })");
    expectLoadFailure(res + R"(, weights = { { factor = 1 } } })");
    expectLoadFailure(res + R"(, factor = -1 })");
    expectLoadFailure(res + R"(, factor = { temperature = { } } })");
    expectLoadFailure(res + R"(, factor = { temperature = { [101] = 1 } } })");
    expectLoadFailure(res + R"(, factor = { temperature = { [10] = "a" } } })");
    expectLoadFailure(res + R"(, factor = { warmth = 1 } })");
    expectLoadFailure(res + R"(, exceptions = { { temperature = {0, 10} } } })");
    expectLoadFailure(res + R"(, zones = { "Atlantis" } })");
    expectLoadFailure(res + R"( } )" + res + " }");
}

BOOST_AUTO_TEST_CASE(DetectRecursion)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << "include(\"foo.lua\")\n";
        bnw::ofstream file2(tmp / "foo.lua");
        file2 << "include(\"default.lua\")\n";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("Maximum include depth", false);
}

BOOST_AUTO_TEST_CASE(DetectInvalidFilenames)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << "include(\"foo(=.lua\")\n";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("disallowed chars", false);
}

BOOST_AUTO_TEST_CASE(DetectNonexistingFile)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << "include(\"foo.lua\")\n";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("File not found", false);
}

BOOST_AUTO_TEST_CASE(DetectWrongExtension)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << "include(\"foo.txt\")\n";
        bnw::ofstream file2(tmp / "foo.txt");
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("File must have .lua as the extension", false);
}

BOOST_AUTO_TEST_CASE(DetectFolderEscape)
{
    rttr::test::TmpFolder tmp;
    bfs::path basePath(tmp / "gameData");
    create_directories(basePath);
    {
        bnw::ofstream file(basePath / "default.lua");
        file << "include(\"../foo.lua\")\n";
        bnw::ofstream file2(tmp / "foo.lua");
    }
    WorldDescription desc;
    GameDataLoader loader(desc, basePath);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("outside the lua data directory", false);
}

#ifndef BOOST_WINDOWS_API
BOOST_AUTO_TEST_CASE(DetectAbsolute)
{
    rttr::test::TmpFolder tmp;
    bfs::path basePath(tmp / "gameData");
    create_directories(basePath);
    {
        bnw::ofstream file(basePath / "default.lua");
        file << "include(\"/tmp/foo.lua\")\n";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, basePath);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST(!loader.Load());
    RTTR_REQUIRE_LOG_CONTAINS("relative", false);
}
#endif

BOOST_AUTO_TEST_CASE(TextureCoords)
{
    rttr::test::TmpFolder tmp;
    {
        bnw::ofstream file(tmp / "default.lua");
        file << "rttr:AddLandscape{\
            name = \"testland\",\
            mapGfx = \"<RTTR_GAME>/DATA/MAP_0_Z.LST\",\
            roads = {\
                normal = { texture = \"<RTTR_GAME>/foo\"},\
                upgraded = { texture = \"<RTTR_GAME>/foo\"},\
                boat = { texture = \"<RTTR_GAME>/foo\"},\
                mountain = { texture = \"<RTTR_GAME>/foo\"}\
            }}";
        file << "rttr:AddTerrainEdge{ name = \"edge\", landscape = \"testland\", texture = \"<RTTR_GAME>/foo\" }";
        file << "rttr:AddTerrain{\
            name = \"terrain1\",\
            landscape = \"testland\", edgeType = \"edge\", texture = \"<RTTR_GAME>/foo\", color = 0, \
            pos = { 10, 20, 32, 31 }, texType = \"overlapped\" }";
        file << "rttr:AddTerrain{\
            name = \"terrain2\",\
            landscape = \"testland\", edgeType = \"edge\", texture = \"<RTTR_GAME>/foo\", color = 0, \
            pos = { 10, 20, 32, 31 }, texType = \"stacked\" }";
        file << "rttr:AddTerrain{\
            name = \"terrain3\",\
            landscape = \"testland\", edgeType = \"edge\", texture = \"<RTTR_GAME>/foo\", color = 0, \
            pos = { 10, 20, 32, 31 }, texType = \"rotated\" }";
    }
    WorldDescription desc;
    GameDataLoader loader(desc, tmp);
    BOOST_TEST_REQUIRE(loader.Load());
    // Border points are inset by half a pixel for OpenGL (sample middle of pixel!)
    // Overlapped uses the full rectangle
    const TerrainDesc::Triangle rsuO = desc.terrain.tryGet("terrain1")->GetRSUTriangle();
    BOOST_TEST(rsuO.tip == PointF(10 + 32 / 2.f, 20 + 0.5f));
    BOOST_TEST(rsuO.left == PointF(10 + 0.5f, 20 + 31 - 0.5f));
    BOOST_TEST(rsuO.right == PointF(10 + 32 - 0.5f, 20 + 31 - 0.5f));
    const TerrainDesc::Triangle usdO = desc.terrain.tryGet("terrain1")->GetUSDTriangle();
    BOOST_TEST(usdO.tip == PointF(10 + 32 / 2.f, 20 + 31 - 0.5f));
    BOOST_TEST(usdO.left == PointF(10 + 0.5f, 20 + 0.5f));
    BOOST_TEST(usdO.right == PointF(10 + 32 - 0.5f, 20 + 0.5f));

    // Stacked has RSU over USD
    const TerrainDesc::Triangle rsuS = desc.terrain.tryGet("terrain2")->GetRSUTriangle();
    BOOST_TEST(rsuS.tip == rsuO.tip);
    BOOST_TEST(rsuS.left == PointF(10 + 0.5f, 20 + 31 / 2.f));
    BOOST_TEST(rsuS.right == PointF(10 + 32 - 0.5f, 20 + 31 / 2.f));
    const TerrainDesc::Triangle usdS = desc.terrain.tryGet("terrain2")->GetUSDTriangle();
    BOOST_TEST(usdS.tip == usdO.tip);
    BOOST_TEST(usdS.left == PointF(10 + 0.5f, 20 + 31 / 2.f));
    BOOST_TEST(usdS.right == PointF(10 + 32 - 0.5f, 20 + 31 / 2.f));

    // Rotated is stacked sideways (note that order stays the same)
    const TerrainDesc::Triangle rsuR = desc.terrain.tryGet("terrain3")->GetRSUTriangle();
    BOOST_TEST(rsuR.tip == rsuS.left);
    BOOST_TEST(rsuR.left == rsuS.right);
    BOOST_TEST(rsuR.right == rsuS.tip);
    const TerrainDesc::Triangle usdR = desc.terrain.tryGet("terrain3")->GetUSDTriangle();
    BOOST_TEST(usdR.tip == usdS.right);
    BOOST_TEST(usdR.left == usdS.tip);
    BOOST_TEST(usdR.right == usdS.left);
}

BOOST_AUTO_TEST_SUITE_END()

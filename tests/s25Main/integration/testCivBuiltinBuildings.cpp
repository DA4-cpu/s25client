// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrForeachPt.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
#include "civ/Looks.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noGrainfield.h"
#include "nodeObjs/noGranite.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <map>
#include <memory>

// Civilization mode: built-in buildings set in lua (rttr:SetBuilding)
BOOST_AUTO_TEST_SUITE(CivBuiltinBuildingsSuite)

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

/// Sets the content as active for the lifetime of this object
struct ActiveContent
{
    std::shared_ptr<const civ::Content> content;
    explicit ActiveContent(const WorldDescription& desc) : content(std::make_shared<const civ::Content>(desc))
    {
        civ::setActiveContent(content);
    }
    ~ActiveContent() { civ::resetActiveContent(content.get()); }
};

bool sameTimes(const civ::WorkTimes& lhs, const civ::WorkTimes& rhs)
{
    return lhs.work == rhs.work && lhs.wait == rhs.wait && lhs.waitAfter == rhs.waitAfter;
}

bool sameMilitary(const civ::MilitaryValues& lhs, const civ::MilitaryValues& rhs)
{
    return lhs.soldiers == rhs.soldiers && lhs.radius == rhs.radius && lhs.vision == rhs.vision
           && lhs.coins == rhs.coins && lhs.armor == rhs.armor && lhs.look == rhs.look;
}
} // namespace

BOOST_AUTO_TEST_CASE(ShippedBuildingsKeepTheOriginalValues)
{
    // Names of the original game (no content of the civilization mode is active here)
    std::map<BuildingType, std::string> originalNames;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!isCustomBuilding(bld) && BuildingProperties::IsValid(bld))
            originalNames[bld] = BUILDING_NAMES[bld];
    }
    std::map<Job, std::string> originalJobNames;
    for(unsigned i = 0; i < NUM_BUILTIN_JOBS; ++i)
        originalJobNames[Job(i)] = JOB_NAMES[Job(i)];

    const civ::TechTree tree = civ::loadDefaultTechTree();
    const civ::Content& content = tree.GetContent();
    const civ::Content original;
    // Radius of the original game (addons for the reach off)
    const std::map<BuildingType, unsigned> radius = {{BuildingType::Woodcutter, 6u}, {BuildingType::Forester, 6u},
                                                     {BuildingType::Quarry, 8u},     {BuildingType::Fishery, 7u},
                                                     {BuildingType::Hunter, 19u},    {BuildingType::Farm, 2u},
                                                     {BuildingType::Vineyard, 2u},   {BuildingType::Charburner, 3u}};
    for(const auto& entry : originalNames)
    {
        const BuildingType bld = entry.first;
        BOOST_TEST_INFO(civ::getIdentifier(bld));
        // Every built-in building has an entry in workshops.lua with the current values
        BOOST_TEST(content.GetBuiltinTitle(bld).empty()
                   == (bld == BuildingType::Headquarters || bld == BuildingType::HarborBuilding
                       || helpers::contains(std::vector<BuildingType>{BuildingType::DonkeyBreeder,
                                                                      BuildingType::Shipyard, BuildingType::Catapult,
                                                                      BuildingType::LookoutTower, BuildingType::Temple},
                                            bld)));
        if(!content.GetBuiltinTitle(bld).empty())
            BOOST_TEST(content.GetBuiltinTitle(bld) == entry.second);
        BOOST_TEST(content.GetBuiltinDescription(bld).empty());
        BOOST_TEST((content.GetBuiltinSize(bld) == original.GetBuiltinSize(bld)));
        BOOST_TEST((content.GetBuiltinLook(bld) == bld));
        BOOST_TEST(sameTimes(content.GetWorkTimes(bld), original.GetWorkTimes(bld)));
        BOOST_TEST((content.GetMineResource(bld) == original.GetMineResource(bld)));
        BOOST_TEST(content.IsAINearBorder(bld) == original.IsAINearBorder(bld));
        BOOST_TEST(sameMilitary(content.GetMilitaryValues(bld, Nation::Romans),
                                original.GetMilitaryValues(bld, Nation::Romans)));
        const BldWorkDescription& workDesc = content.GetBuiltinWorkDesc(bld);
        const BldWorkDescription& originalWorkDesc = original.GetBuiltinWorkDesc(bld);
        if(BuildingProperties::IsMine(bld))
        {
            // Entscheidung des Nutzers (25.11.): Die Nahrung der Minen ist ein gemischter Platz mit 6 Plätzen, jeder
            // Arbeitsschritt braucht 1 beliebige Nahrung
            BOOST_TEST_REQUIRE(workDesc.inputs.size() == 1u);
            BOOST_TEST(workDesc.inputs[0].storage == 6u);
            BOOST_TEST(workDesc.inputs[0].amount == 100u);
            for(const GoodType food : {GoodType::Fish, GoodType::Meat, GoodType::Bread})
                BOOST_TEST(helpers::contains(workDesc.inputs[0].wares, food));
            BOOST_TEST(workDesc.useOneWareEach);
        } else
        {
            BOOST_TEST(workDesc.numSpacesPerWare == originalWorkDesc.numSpacesPerWare);
            BOOST_TEST_REQUIRE(workDesc.inputs.size() == originalWorkDesc.inputs.size());
            for(unsigned i = 0; i < workDesc.inputs.size(); ++i)
            {
                BOOST_TEST(workDesc.inputs[i].storage == originalWorkDesc.inputs[i].storage);
                BOOST_TEST((workDesc.inputs[i].wares == originalWorkDesc.inputs[i].wares));
                BOOST_TEST(workDesc.inputs[i].amount == originalWorkDesc.inputs[i].amount);
            }
        }
        // Produkte wie im Originalspiel (mit den umbenannten Waren)
        const civ::Products* products = content.GetProducts(bld);
        const civ::Products* originalProducts = original.GetProducts(bld);
        BOOST_TEST_REQUIRE((products == nullptr) == (originalProducts == nullptr));
        if(products)
        {
            BOOST_TEST((products->GetAllProducts() == originalProducts->GetAllProducts()));
            BOOST_TEST((products->productChoice == originalProducts->productChoice));
            BOOST_TEST(products->productSteps.empty());
        }
        // In the civilization mode the collectors and plantations have the original radius, the others none
        const auto itRadius = radius.find(bld);
        if(itRadius == radius.end())
            BOOST_TEST(!content.GetWorkRadius(bld));
        else
            BOOST_TEST(content.GetWorkRadius(bld).value_or(0u) == itRadius->second);
        BOOST_TEST(!original.GetWorkRadius(bld));
    }
    // Wares per step 1, the capacity of the warehouses
    BOOST_TEST(content.GetOutputRatio(BuildingType::Woodcutter) == 100u);
    BOOST_TEST(content.GetWarehouseCapacity(BuildingType::Headquarters) == 700u);
    // The jobs keep their original names and graphics
    for(const auto& entry : originalJobNames)
    {
        BOOST_TEST_INFO(civ::getIdentifier(entry.first));
        const std::string& title = content.GetBuiltinJobTitle(entry.first);
        BOOST_TEST((title.empty() || title == entry.second));
        BOOST_TEST((content.GetBuiltinJobLook(entry.first) == entry.first));
    }
    BOOST_TEST(content.GetBuiltinJobTitle(Job::Miner) == "Miner");
}

BOOST_AUTO_TEST_CASE(ValuesFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:SetBuilding{ name = "Woodcutter", title = "Holzfaeller", description = "Faellt Baeume", size = "medium",
    look = "Sawmill", worker = { title = "Faeller", look = "Carpenter" }, collect = { radius = 9 },
    workTime = 100, waitTime = 200, aiNearBorder = false }
rttr:SetBuilding{ name = "Sawmill", storage = 4, waitAfterTime = 0 }
rttr:SetBuilding{ name = "Farm", plant = { radius = 3 } }
rttr:SetBuilding{ name = "CoalMine", worker = { title = "Bergmann" }, mine = { resource = "Iron" } }
rttr:SetBuilding{ name = "IronMine", worker = { title = "Bergmann", look = "Miner" } }
rttr:SetBuilding{ name = "Barracks", look = "Fortress", military = { soldiers = 4, radius = 9, coins = 0 } }
rttr:SetBuilding{ name = "Mill", aiNearBorder = true }
rttr:SetBuilding{ name = "Quarry", aiNearBorder = false }
)",
                               desc));
    const ActiveContent active(desc);
    const civ::Content& content = *active.content;
    BOOST_TEST(content.GetBuiltinTitle(BuildingType::Woodcutter) == "Holzfaeller");
    BOOST_TEST(std::string(BUILDING_NAMES[BuildingType::Woodcutter]) == "Holzfaeller");
    BOOST_TEST(std::string(BUILDING_HELP_STRINGS[BuildingType::Woodcutter]) == "Faellt Baeume");
    BOOST_TEST((BUILDING_SIZE[BuildingType::Woodcutter] == BuildingQuality::House));
    BOOST_TEST((civ::getLook(BuildingType::Woodcutter) == BuildingType::Sawmill));
    // The job: same in all buildings
    BOOST_TEST(JOB_NAMES[Job::Woodcutter] == "Faeller");
    BOOST_TEST((civ::getLook(Job::Woodcutter) == Job::Carpenter));
    BOOST_TEST(JOB_NAMES[Job::Miner] == "Bergmann");
    BOOST_TEST((civ::getLook(Job::Miner) == Job::Miner));
    // Times in frames, not set: the original ones
    BOOST_TEST(sameTimes(content.GetWorkTimes(BuildingType::Woodcutter), civ::WorkTimes{100, 200, 5}));
    BOOST_TEST(sameTimes(content.GetWorkTimes(BuildingType::Sawmill), civ::WorkTimes{479, 600, 0}));
    // Radius of collectors and plantations
    BOOST_TEST(nofFarmhand::GetWorkRadius(BuildingType::Woodcutter) == 9u);
    BOOST_TEST(nofFarmhand::GetWorkRadius(BuildingType::Farm) == 3u);
    BOOST_TEST(nofFarmhand::GetWorkRadius(BuildingType::Quarry) == 8u);
    // Storage of every input
    const BldWorkDescription& sawmill = BLD_WORK_DESC[BuildingType::Sawmill];
    BOOST_TEST(sawmill.numSpacesPerWare == 4u);
    BOOST_TEST_REQUIRE(sawmill.inputs.size() == 1u);
    BOOST_TEST(sawmill.inputs[0].storage == 4u);
    // Ore of the mine
    BOOST_TEST((content.GetMineResource(BuildingType::CoalMine) == ResourceType::Iron));
    BOOST_TEST((content.GetMineResource(BuildingType::IronMine) == ResourceType::Iron));
    // Military values and the look (flags) of another military building
    const civ::MilitaryValues barracks = content.GetMilitaryValues(BuildingType::Barracks, Nation::Romans);
    BOOST_TEST(barracks.soldiers == 4u);
    BOOST_TEST(barracks.radius == 9u);
    BOOST_TEST(barracks.vision == 14u);
    BOOST_TEST(barracks.coins == 0u);
    BOOST_TEST(barracks.armor == 0u);
    BOOST_TEST(barracks.look == 3u);
    // Near the border
    BOOST_TEST(!content.IsAINearBorder(BuildingType::Woodcutter));
    BOOST_TEST(content.IsAINearBorder(BuildingType::Mill));
    BOOST_TEST(!content.IsAINearBorder(BuildingType::Quarry));
    BOOST_TEST(content.IsAINearBorder(BuildingType::Fishery));
    BOOST_TEST(content.IsAINearBorder(BuildingType::Guardhouse));
}

BOOST_AUTO_TEST_CASE(InputsAndOutputsFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:AddWare{ name = "Raw", kind = "Material", properties = { "Soft" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "HardRaw", kind = "Material", properties = { "Hard" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "SoftPlank", kind = "Plank", properties = { "Soft" }, look = "Boards", transport = "Boards" }
rttr:AddWare{ name = "HardPlank", kind = "Plank", properties = { "Hard" }, look = "Boards", transport = "Boards" }
rttr:AddWare{ name = "CopperAxe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:SetWare{ Axe = { name = "IronAxe", kind = { "Axe" } } }
rttr:SetWare{ Shield = { name = "IronShield", kind = { "Shield" } } }
rttr:SetBuilding{ name = "Sawmill", inputs = { { tags = "Material", amounts = { HardRaw = 0.5 } } },
    outputs = { "Plank" }, inheritProperties = true }
rttr:SetBuilding{ name = "Metalworks", inputs = { "Iron", { tags = "Coal", amount = 2, storage = 4 } },
    outputs = { "IronAxe", { "CopperAxe", steps = 2 } } }
rttr:SetBuilding{ name = "Armory", outputs = { "IronShield" } }
rttr:SetBuilding{ name = "Well", inputs = { "Raw" }, outputs = { "Fish" } }
rttr:SetBuilding{ name = "Bakery", inputs = { } }
rttr:SetBuilding{ name = "CoalMine", inputs = { { tags = "Fish", storage = 3 } }, outputs = { "Gold" } }
rttr:SetBuilding{ name = "Farm", inputs = { "Water" }, outputs = { "Raw" } }
rttr:SetBuilding{ name = "Woodcutter", outputs = { "HardRaw" } }
)",
                               desc));
    const ActiveContent active(desc);
    const civ::Content& content = *active.content;
    const GoodType raw = GoodType::Custom0;
    const GoodType hardRaw = getCustomGood(1);
    const GoodType softPlank = getCustomGood(2);
    const GoodType hardPlank = getCustomGood(3);
    const GoodType copperAxe = getCustomGood(4);
    // Sägewerk: Eingang nach Tag, Produkt nach den Eigenschaften der verbrauchten Ware
    const BldWorkDescription& sawmill = BLD_WORK_DESC[BuildingType::Sawmill];
    BOOST_TEST_REQUIRE(sawmill.inputs.size() == 1u);
    BOOST_TEST((sawmill.inputs[0].wares == std::vector<GoodType>{raw, hardRaw}));
    BOOST_TEST(sawmill.inputs[0].storage == 6u);
    // Menge je Tag (amounts) auch bei eingebauten Gebäuden: HardRaw 0.5, Raw wie amount
    BOOST_TEST((sawmill.inputs[0].amounts == std::vector<uint16_t>{100, 50}));
    const civ::Products& sawmillProducts = *content.GetProducts(BuildingType::Sawmill);
    BOOST_TEST((sawmillProducts.GetProduct(raw) == softPlank));
    BOOST_TEST((sawmillProducts.GetProduct(hardRaw) == hardPlank));
    BOOST_TEST((boost::variant2::get<GoodType>(sawmill.producedWare) == softPlank));
    // Schlosserei: nur die beiden Äxte (der Tag "Axe" träfe beide, der Name nur die eingebaute), mit steps
    const BldWorkDescription& metalworks = BLD_WORK_DESC[BuildingType::Metalworks];
    BOOST_TEST_REQUIRE(metalworks.inputs.size() == 2u);
    BOOST_TEST(metalworks.inputs[1].amount == 200u);
    BOOST_TEST(metalworks.inputs[1].storage == 4u);
    const civ::Products& metalworksProducts = *content.GetProducts(BuildingType::Metalworks);
    BOOST_TEST((metalworksProducts.GetAllProducts() == std::vector<GoodType>{GoodType::Axe, copperAxe}));
    BOOST_TEST((metalworksProducts.productChoice == civ::ProductChoice::Distribution));
    BOOST_TEST(metalworksProducts.GetProductSteps(copperAxe) == 200u);
    BOOST_TEST(metalworksProducts.GetProductSteps(GoodType::Axe) == 100u);
    // Waffenschmiede nur noch Schilde: ein Produkt, keine Wahl
    const civ::Products& armoryProducts = *content.GetProducts(BuildingType::Armory);
    BOOST_TEST((armoryProducts.GetAllProducts() == std::vector<GoodType>{GoodType::ShieldRomans}));
    BOOST_TEST((armoryProducts.productChoice == civ::ProductChoice::None));
    // Alle Schilde heißen wie das umbenannte Schild der Römer
    BOOST_TEST(WARE_NAMES[GoodType::ShieldVikings] == "IronShield");
    // Brunnen mit Eingang, Bäckerei ohne Eingänge
    BOOST_TEST(BLD_WORK_DESC[BuildingType::Well].inputs.size() == 1u);
    BOOST_TEST((content.GetProducts(BuildingType::Well)->product == GoodType::Fish));
    BOOST_TEST(BLD_WORK_DESC[BuildingType::Bakery].inputs.empty());
    BOOST_TEST((content.GetProducts(BuildingType::Bakery)->product == GoodType::Bread));
    // Mine: der Eingang aus Lua, jeder Schritt braucht ihn (nicht mehr "eine beliebige Nahrung" aus 3 Plätzen)
    const BldWorkDescription& coalMine = BLD_WORK_DESC[BuildingType::CoalMine];
    BOOST_TEST_REQUIRE(coalMine.inputs.size() == 1u);
    BOOST_TEST((coalMine.inputs[0].wares == std::vector<GoodType>{GoodType::Fish}));
    BOOST_TEST(coalMine.inputs[0].storage == 3u);
    BOOST_TEST(coalMine.useOneWareEach);
    BOOST_TEST((content.GetProducts(BuildingType::CoalMine)->product == GoodType::Gold));
    BOOST_TEST((content.GetMineResource(BuildingType::CoalMine) == ResourceType::Coal));
    // Bauernhof mit Eingang, Holzfäller mit anderem Produkt
    BOOST_TEST(BLD_WORK_DESC[BuildingType::Farm].inputs.size() == 1u);
    BOOST_TEST((content.GetProducts(BuildingType::Farm)->product == raw));
    BOOST_TEST((content.GetProducts(BuildingType::Woodcutter)->product == hardRaw));
    // Nicht gesetzt: die Produkte des Originalspiels; Tempel, Eselzucht und Militär ohne Produkte aus dem Inhalt
    BOOST_TEST((content.GetProducts(BuildingType::Mill)->product == GoodType::Flour));
    BOOST_TEST(!content.GetProducts(BuildingType::Forester)->HasProduct());
    BOOST_TEST(!content.GetProducts(BuildingType::Temple));
    BOOST_TEST(!content.GetProducts(BuildingType::DonkeyBreeder));
    BOOST_TEST(!content.GetProducts(BuildingType::Barracks));
}

BOOST_AUTO_TEST_CASE(InvalidBuildings)
{
    for(const std::string& invalid :
        {// Fields the building does not have
         std::string(R"(rttr:SetBuilding{ name = "Hunter", workTime = 100 })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", waitAfterTime = 10 })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", storage = 3 })"),
         std::string(R"(rttr:SetBuilding{ name = "Well", worker = { title = "Wasserholer" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", collect = { radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", plant = { radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", mine = { resource = "Coal" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Headquarters", cost = { Boards = 1 } })"),
         std::string(R"(rttr:SetBuilding{ name = "HarborBuilding", cost = { Boards = 1 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Barracks", worker = { title = "Soldat" } })"),
         std::string(R"(rttr:SetBuilding{ name = "DonkeyBreeder", workTime = 100 })"),
         std::string(R"(rttr:SetBuilding{ name = "Storehouse", military = { soldiers = 1, radius = 5, coins = 0 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", warehouse = { capacity = 5 } })"),
         // Eingänge und Produkte
         std::string(R"(rttr:SetBuilding{ name = "Quarry", inputs = { "Wood" }, outputs = { "Stones" },
             inheritProperties = true })"),
         std::string(R"(rttr:SetBuilding{ name = "Forester", outputs = { "Wood" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Temple", outputs = { "Gold" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Temple", inputs = { "Wine" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Barracks", inputs = { "Coins" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Quarry", outputs = { "Stones", "Wood" } })"),
         std::string(R"(rttr:SetBuilding{ name = "IronMine", outputs = { "IronOre", "Coal" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Farm", outputs = { "Grain", "Wood" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", outputs = { "Flour" }, outputChoice = "tools" })"),
         std::string(
           R"(rttr:SetBuilding{ name = "Mill", outputs = { "Flour", "Bread" }, outputChoice = "knowledge" })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", outputs = { "Flour", "Flour" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", outputs = { "Nothing2" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", inputs = { "Nothing2" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", inputs = { { tags = "Grain", amount = 7 } } })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", outputs = { "Flour", "Bread" }, inheritProperties = true })"),
         // Size and look
         std::string(R"(rttr:SetBuilding{ name = "Mill", size = "mine" })"),
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", size = "small" })"),
         std::string(R"(rttr:SetBuilding{ name = "Barracks", look = "Woodcutter" })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", look = "Palisade" })"),
         // One job, different titles
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", worker = { title = "Bergmann" } }
rttr:SetBuilding{ name = "IronMine", worker = { title = "Kumpel" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", worker = { look = "Cook" } })"),
         // Unknown ore, unknown building
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", mine = { resource = "Tin" } })"),
         std::string(R"(rttr:SetBuilding{ name = "Shop", workTime = 100 })"),
         std::string(R"(rttr:SetBuilding{ name = "Nothing9", workTime = 100 })")})
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST_REQUIRE(loadLua(invalid, desc));
        BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
    }
}

namespace {
struct BuiltinWorldFixture : public WorldWithGCExecution1P
{
    explicit BuiltinWorldFixture(const std::string& lua)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(lua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    MapPoint placeConnectedBuilding(BuildingType bld, Position offset = Position(4, 2))
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
};

struct MineFixture : public BuiltinWorldFixture
{
    // A coal mine digging iron, fast
    MineFixture()
        : BuiltinWorldFixture(
          R"(rttr:SetBuilding{ name = "CoalMine", mine = { resource = "Iron" }, workTime = 20, waitTime = 20 })")
    {}
};
} // namespace

BOOST_FIXTURE_TEST_CASE(MineDigsTheOreOfLua, MineFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 1), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Fish, 10), true);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(4, 2));
    const MapPoint ironPt = world.MakeMapPoint(bldPos + Position(1, 0));
    const MapPoint coalPt = world.MakeMapPoint(bldPos + Position(0, 1));
    world.SetResource(ironPt, Resource(ResourceType::Iron, 3));
    world.SetResource(coalPt, Resource(ResourceType::Coal, 5));
    const unsigned coalBefore = countInHQ(GoodType::Coal);
    placeConnectedBuilding(BuildingType::CoalMine);
    const auto& bld = *world.GetSpecObj<nobUsual>(bldPos);
    RTTR_EXEC_TILL(4000, bld.HasWorker());
    // The product stays coal, the ore is iron
    RTTR_EXEC_TILL(4000, countInHQ(GoodType::Coal) >= coalBefore + 3u);
    BOOST_TEST(world.GetNode(ironPt).resources.getAmount() == 0u);
    BOOST_TEST(world.GetNode(coalPt).resources.getAmount() == 5u);
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(countInHQ(GoodType::Coal) == coalBefore + 3u);
}

namespace {
const std::string otherProductsLua = R"(
rttr:AddWare{ name = "Raw", look = "Wood", transport = "Wood" }
rttr:SetBuilding{ name = "Quarry", outputs = { "Raw" }, waitTime = 20 }
rttr:SetBuilding{ name = "Mill", inputs = { "Raw" }, outputs = { "Fish" }, workTime = 20, waitTime = 20 }
rttr:SetBuilding{ name = "Farm", inputs = { "Raw" }, waitTime = 20 }
)";
const GoodType RAW = GoodType::Custom0;

struct OtherProductsFixture : public BuiltinWorldFixture
{
    OtherProductsFixture() : BuiltinWorldFixture(otherProductsLua) {}
    unsigned numGrainfields()
    {
        unsigned result = 0;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNO(pt)->GetType() == NodalObjectType::Grainfield)
                ++result;
        }
        return result;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(CollectorBringsTheProductOfLua, OtherProductsFixture)
{
    // Der Steinmetz nimmt je Gang ein Stück vom Steinhaufen und bringt die Ware aus outputs statt Steinen
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 1), true);
    const MapPoint pilePos = world.MakeMapPoint(hqPos + Position(8, 0));
    world.DestroyNO(pilePos, false);
    world.SetNO(pilePos, new noGranite(GraniteType::One, 1));
    const unsigned numStones = countInHQ(GoodType::Stones);
    placeConnectedBuilding(BuildingType::Quarry, Position(6, 2));
    RTTR_EXEC_TILL(30000, world.GetNO(pilePos)->GetType() != NodalObjectType::Granite);
    RTTR_EXEC_TILL(3000, countInHQ(RAW) == 2u);
    BOOST_TEST(countInHQ(GoodType::Stones) == numStones);
}

namespace {
struct CollectorInputsFixture : public BuiltinWorldFixture
{
    CollectorInputsFixture()
        : BuiltinWorldFixture(R"(rttr:SetBuilding{ name = "Quarry", inputs = { "Water" }, waitTime = 20 })")
    {}
};
} // namespace

BOOST_FIXTURE_TEST_CASE(CollectorsOfTheOriginalWithInputs, CollectorInputsFixture)
{
    // Der Steinmetz arbeitet wie im Original, braucht aber je Stein 1 Wasser. 3 Stücke im Steinhaufen, 2 Wasser
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 1), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 2), true);
    const MapPoint pilePos = world.MakeMapPoint(hqPos + Position(8, 0));
    world.DestroyNO(pilePos, false);
    world.SetNO(pilePos, new noGranite(GraniteType::One, 2));
    placeConnectedBuilding(BuildingType::Quarry, Position(6, 2));
    const auto numWater = [&]() { return world.GetPlayer(0).GetInventory().goods[GoodType::Water]; };
    RTTR_EXEC_TILL(30000, numWater() == 0u);
    RTTR_SKIP_GFS(6000);
    BOOST_TEST_REQUIRE((world.GetNO(pilePos)->GetType() == NodalObjectType::Granite));
    BOOST_TEST(world.GetSpecObj<noGranite>(pilePos)->IsSmall());
}

BOOST_FIXTURE_TEST_CASE(WorkerUsesTheInputsOfLua, OtherProductsFixture)
{
    // Die Mühle braucht je Schritt 1 Raw statt Getreide und bringt Fisch statt Mehl
    hq().AddToInventory(GoodCounts::make(RAW, 2), true);
    const unsigned numFish = countInHQ(GoodType::Fish);
    placeConnectedBuilding(BuildingType::Mill);
    RTTR_EXEC_TILL(8000, countInHQ(GoodType::Fish) == numFish + 2u);
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(GoodType::Fish) == numFish + 2u);
    BOOST_TEST(world.GetPlayer(0).GetInventory().goods[RAW] == 0u);
}

BOOST_FIXTURE_TEST_CASE(FarmerPlantsOnlyWithItsInputs, OtherProductsFixture)
{
    // Jedes Säen verbraucht 1 Raw: mit 2 Raw entstehen höchstens 2 Felder
    hq().AddToInventory(GoodCounts::make(GoodType::Scythe, 1), true);
    hq().AddToInventory(GoodCounts::make(RAW, 2), true);
    const unsigned numFieldsBefore = numGrainfields();
    placeConnectedBuilding(BuildingType::Farm, Position(6, 2));
    RTTR_EXEC_TILL(20000, world.GetPlayer(0).GetInventory().goods[RAW] == 0u);
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(numGrainfields() == numFieldsBefore + 2u);
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(numGrainfields() <= numFieldsBefore + 2u);
}

namespace {
struct FoodMineFixture : public BuiltinWorldFixture
{
    // Eine Kohlemine mit der Nahrung als gemischtem Platz (wie in workshops.lua)
    FoodMineFixture()
        : BuiltinWorldFixture(R"(rttr:SetWare{ Bread = { kind = { "Food" } } }
rttr:SetWare{ Fish = { kind = { "Food" } } }
rttr:SetBuilding{ name = "CoalMine", inputs = { { tags = "Food", storage = 6 } }, workTime = 20, waitTime = 20 })")
    {}
};
} // namespace

BOOST_FIXTURE_TEST_CASE(MineTakesAnyFoodOfItsInput, FoodMineFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 1), true);
    // Nur Brot und Fisch, kein Fleisch
    GamePlayer& owner = world.GetPlayer(0);
    hq().AddToInventory(GoodCounts::make(GoodType::Bread, 2), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Fish, 1), true);
    const unsigned numBread = owner.GetInventory().goods[GoodType::Bread];
    const unsigned numFish = owner.GetInventory().goods[GoodType::Fish];
    // 3 Einheiten Kohle: genau 3 Arbeitsschritte
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(4, 2));
    world.SetResource(world.MakeMapPoint(bldPos + Position(1, 0)), Resource(ResourceType::Coal, 3));
    const unsigned coalBefore = countInHQ(GoodType::Coal);
    placeConnectedBuilding(BuildingType::CoalMine);
    RTTR_EXEC_TILL(8000, countInHQ(GoodType::Coal) == coalBefore + 3u);
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(GoodType::Coal) == coalBefore + 3u);
    // Jeder Arbeitsschritt hat genau eine Nahrung verbraucht, egal welche
    const unsigned usedFood =
      (numBread - owner.GetInventory().goods[GoodType::Bread]) + (numFish - owner.GetInventory().goods[GoodType::Fish]);
    BOOST_TEST(usedFood == 3u);
}

// ---------------------------------------------------------------------------------------------------------------------
// C1 Teil 3: Arbeitsweise der eingebauten Gebäude (collect/plant mit object, ... = false, mine)

namespace {
/// Waren und Kartenobjekte für die Arbeitsweisen aus Lua
const std::string luaWorkBase = R"(
rttr:AddWare{ name = "Loam", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "WheatSeed", look = "Grain", transport = "Grain" }
rttr:AddMapObject{ name = "LoamDeposit", title = "Lehmvorkommen", sizes = 2, look = "Granite1" }
rttr:AddMapObject{ name = "WheatDeposit", title = "WheatDeposit", sizes = 2, look = "Granite1", growTime = 10, plantSize = 2 }
)";
/// Steinbruch sammelt Lehm, Fischer als Werkstatt, Bauernhof pflanzt WheatDeposit, Holzfäller als Granitmine
const std::string luaWorkLua = luaWorkBase + R"(
rttr:SetBuilding{ name = "Quarry", collect = { object = "LoamDeposit", radius = 8 }, outputs = { "Loam" },
    workTime = 20, waitTime = 20 }
rttr:SetBuilding{ name = "Fishery", collect = false, inputs = { "Water" }, outputs = { "Fish" }, workTime = 20,
    waitTime = 20 }
rttr:SetBuilding{ name = "Farm", plant = { object = "WheatDeposit", radius = 2 }, inputs = { "WheatSeed" },
    workTime = 20, waitTime = 20 }
rttr:SetBuilding{ name = "Woodcutter", size = "mine", look = "GraniteMine", mine = { resource = "Granite" },
    outputs = { "Stones" }, workTime = 20, waitTime = 20 }
rttr:SetBuilding{ name = "Forester", plant = { object = "WheatDeposit", radius = 4 } }
rttr:SetBuilding{ name = "CoalMine", size = "small", collect = { object = "LoamDeposit", radius = 3 } }
)";
} // namespace

BOOST_AUTO_TEST_CASE(WaysOfWorkingFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(luaWorkLua, desc));
    ActiveContent active(desc);
    const civ::Content& content = *active.content;
    // Ohne Änderung: die Arbeitsweise des Originals
    BOOST_TEST(!content.GetLuaWork(BuildingType::Sawmill));
    BOOST_TEST(!content.GetLuaWork(BuildingType::Hunter));
    BOOST_TEST(content.GetWorkRadius(BuildingType::Hunter).has_value());
    // Sammler: Objekt, Umkreis, keine Eingänge
    const civ::LuaWork* quarry = content.GetLuaWork(BuildingType::Quarry);
    BOOST_TEST_REQUIRE(quarry);
    BOOST_TEST(quarry->IsCollector());
    BOOST_TEST(quarry->GetCollectObject(0) == 0u);
    BOOST_TEST((content.GetWorkRadius(BuildingType::Quarry) == 8u));
    BOOST_TEST(BLD_WORK_DESC[BuildingType::Quarry].inputs.empty());
    // Werkstatt: kein Sammler, keine Plantage, kein Umkreis
    const civ::LuaWork* fishery = content.GetLuaWork(BuildingType::Fishery);
    BOOST_TEST_REQUIRE(fishery);
    BOOST_TEST((!fishery->IsCollector() && !fishery->IsPlanter() && !fishery->IsMine()));
    BOOST_TEST(!content.GetWorkRadius(BuildingType::Fishery).has_value());
    BOOST_TEST(BLD_WORK_DESC[BuildingType::Fishery].inputs.size() == 1u);
    // Plantage mit Produkt (erntet selbst) und ohne (der Förster pflanzt nur)
    const civ::LuaWork* farm = content.GetLuaWork(BuildingType::Farm);
    BOOST_TEST_REQUIRE(farm);
    BOOST_TEST(farm->IsPlanter());
    BOOST_TEST(farm->GetPlantObject(0) == 1u);
    BOOST_TEST(content.HarvestsPlants(BuildingType::Farm));
    BOOST_TEST(content.GetLuaWork(BuildingType::Forester)->IsPlanter());
    BOOST_TEST(!content.HarvestsPlants(BuildingType::Forester));
    // Mine nach der Größe: der Holzfäller wird eine, die Kohlemine ist keine mehr
    BOOST_TEST(BuildingProperties::IsMine(BuildingType::Woodcutter));
    BOOST_TEST((content.GetLuaWork(BuildingType::Woodcutter)->GetMineResource(0) == ResourceType::Granite));
    BOOST_TEST(!content.GetWorkRadius(BuildingType::Woodcutter).has_value());
    BOOST_TEST(!BuildingProperties::IsMine(BuildingType::CoalMine));
    BOOST_TEST((content.GetMineResource(BuildingType::CoalMine) == ResourceType::Nothing));
    BOOST_TEST(content.GetLuaWork(BuildingType::CoalMine)->IsCollector());
    // Ohne inputs braucht sie nichts mehr (die Nahrung der Mine entfällt)
    BOOST_TEST(BLD_WORK_DESC[BuildingType::CoalMine].inputs.empty());
    BOOST_TEST(BLD_WORK_DESC[BuildingType::CoalMine].useOneWareEach);
    BOOST_TEST(BuildingProperties::IsMine(BuildingType::IronMine));
}

BOOST_AUTO_TEST_CASE(InvalidWaysOfWorking)
{
    for(const std::string& invalid :
        {// ... = false nur, wo das Original so arbeitet; true gibt es nicht
         std::string(R"(rttr:SetBuilding{ name = "Mill", collect = false })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", plant = false })"),
         std::string(R"(rttr:SetBuilding{ name = "Mill", mine = false })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", collect = true })"),
         std::string(R"(rttr:SetBuilding{ name = "Woodcutter", collect = 3 })"),
         // Höchstens eine Arbeitsweise
         std::string(R"(rttr:SetBuilding{ name = "Quarry", collect = { object = "LoamDeposit", radius = 8 },
             plant = { object = "WheatDeposit", radius = 2 } })"),
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", size = "small", mine = false,
             collect = { object = "LoamDeposit", radius = 3 } })"),
         // Unbekanntes Objekt, Objekt ohne growTime zum Pflanzen, leeres Objekt
         std::string(R"(rttr:SetBuilding{ name = "Quarry", collect = { object = "SandDeposit", radius = 8 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Farm", plant = { object = "LoamDeposit", radius = 2 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Quarry", collect = { object = "", radius = 8 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Quarry", collect = { object = "LoamDeposit" } })"),
         // Felder, die die Arbeitsweise nicht hat
         std::string(R"(rttr:SetBuilding{ name = "Mill", collect = { object = "LoamDeposit", radius = 8 },
             waitAfterTime = 5 })"),
         std::string(R"(rttr:SetBuilding{ name = "Farm", plant = { object = "WheatDeposit", radius = 2 },
             waitAfterTime = 5 })"),
         // Der Jäger braucht workTime, wenn er anders arbeitet
         std::string(R"(rttr:SetBuilding{ name = "Hunter", collect = { object = "LoamDeposit", radius = 8 } })"),
         // Mine nur mit size = "mine", eine andere Arbeitsweise nicht mit size = "mine"
         std::string(R"(rttr:SetBuilding{ name = "Quarry", mine = { resource = "Granite" } })"),
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", collect = { object = "LoamDeposit", radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "CoalMine", size = "mine", mine = false })"),
         // Genau ein Produkt (Schlosserei hat mehrere), ein Produkt überhaupt (Förster hat keins)
         std::string(R"(rttr:SetBuilding{ name = "Metalworks", collect = { object = "LoamDeposit", radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Forester", collect = { object = "LoamDeposit", radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Farm", plant = { object = "WheatDeposit", radius = 2 },
             outputs = { "Grain", "Flour" } })"),
         // Die Gebäude, die vorerst bleiben, und Lager bekommen keine andere Arbeitsweise
         std::string(R"(rttr:SetBuilding{ name = "Temple", collect = { object = "LoamDeposit", radius = 3 } })"),
         std::string(R"(rttr:SetBuilding{ name = "Storehouse", plant = { object = "WheatDeposit", radius = 3 } })")})
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        if(!loadLua(luaWorkBase + invalid, desc))
            continue; // Schon der Lader meldet den Fehler
        BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
    }
    // Gültig: eine Werkstatt mit mehreren Produkten
    WorldDescription desc;
    BOOST_TEST_REQUIRE(
      loadLua(luaWorkBase + R"(rttr:SetBuilding{ name = "Farm", plant = false, outputs = { "Grain", "Flour" },
          waitAfterTime = 5 })",
              desc));
    BOOST_CHECK_NO_THROW(civ::Content{desc});
    // Gültig: ein Sammler mit Eingängen, sie ersetzen die des Originals (Mühle: Getreide)
    {
        WorldDescription withInputs;
        BOOST_TEST_REQUIRE(loadLua(luaWorkBase + R"(rttr:SetBuilding{ name = "Mill",
            collect = { object = "LoamDeposit", radius = 8 }, inputs = { "Water" }, storage = 3 })",
                                   withInputs));
        const civ::Content content(withInputs);
        BOOST_TEST(content.GetLuaWork(BuildingType::Mill)->IsCollector());
        const auto& inputs = content.GetBuiltinWorkDesc(BuildingType::Mill).inputs;
        BOOST_TEST_REQUIRE(inputs.size() == 1u);
        BOOST_TEST((inputs[0].wares == std::vector<GoodType>{GoodType::Water}));
        BOOST_TEST(inputs[0].storage == 3u);
    }
}

namespace {
struct LuaWorkFixture : public BuiltinWorldFixture
{
    LuaWorkFixture() : BuiltinWorldFixture(luaWorkLua) {}
    unsigned countObjects(NodalObjectType type)
    {
        unsigned result = 0;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNO(pt)->GetType() == type)
                ++result;
        }
        return result;
    }
    GO_Type workerType(MapPoint bldPos)
    {
        const auto* worker = world.GetSpecObj<nobUsual>(bldPos)->GetWorker();
        return worker ? worker->GetGOT() : GO_Type::Nothing;
    }
};
const GoodType LOAM = GoodType::Custom0;
const auto WHEAT_SEED = GoodType(static_cast<unsigned>(GoodType::Custom0) + 1);
} // namespace

BOOST_FIXTURE_TEST_CASE(QuarryCollectsAMapObjectOfLua, LuaWorkFixture)
{
    // Der Steinmetz geht zum Lehmvorkommen statt zum Steinhaufen und bringt Lehm. Danach meldet der Steinbruch, dass
    // kein Lehm mehr da ist
    hq().AddToInventory(GoodCounts::make(GoodType::PickAxe, 1), true);
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint loamPt = world.MakeMapPoint(bldPos + Position(0, -2));
    const MapPoint pilePt = world.MakeMapPoint(bldPos + Position(2, -2));
    for(const MapPoint pt : {loamPt, pilePt})
        BOOST_TEST_REQUIRE((world.GetNO(pt)->GetType() == NodalObjectType::Nothing));
    world.SetNO(loamPt, new noDeposit(loamPt, 0, 1));
    world.SetNO(pilePt, new noGranite(GraniteType::One, 1));
    const unsigned numStones = countInHQ(GoodType::Stones);
    placeConnectedBuilding(BuildingType::Quarry, Position(6, 2));
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(bldPos)->HasWorker());
    BOOST_TEST((workerType(bldPos) == GO_Type::NofCustomCollector));
    postbox.Clear();
    RTTR_EXEC_TILL(10000, countInHQ(LOAM) == 2u);
    BOOST_TEST((world.GetNO(loamPt)->GetType() != NodalObjectType::Deposit));
    BOOST_TEST((world.GetNO(pilePt)->GetType() == NodalObjectType::Granite));
    BOOST_TEST(countInHQ(GoodType::Stones) == numStones);
    RTTR_EXEC_TILL(2000, postbox.GetNumMsgs() > 0u);
    BOOST_TEST(postbox.GetMsg(0)->GetText().find("Lehmvorkommen") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(FisheryWorksInTheBuilding, LuaWorkFixture)
{
    // Ohne Wasser in der Nähe: Der Fischer bleibt im Haus und macht aus jedem Wasser einen Fisch
    hq().AddToInventory(GoodCounts::make(GoodType::RodAndLine, 1), true);
    hq().AddToInventory(GoodCounts::make(GoodType::Water, 2), true);
    const unsigned numFish = countInHQ(GoodType::Fish);
    const MapPoint bldPos = placeConnectedBuilding(BuildingType::Fishery);
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(bldPos)->HasWorker());
    BOOST_TEST((workerType(bldPos) == GO_Type::NofCustomWorker));
    RTTR_EXEC_TILL(8000, countInHQ(GoodType::Fish) == numFish + 2u);
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(GoodType::Fish) == numFish + 2u);
    BOOST_TEST(world.GetPlayer(0).GetInventory().goods[GoodType::Water] == 0u);
}

BOOST_FIXTURE_TEST_CASE(FarmPlantsAndHarvestsAMapObjectOfLua, LuaWorkFixture)
{
    // Ohne WheatSeed erntet der Bauer das wilde WheatDeposit (2 Stück). Mit 1 WheatSeed pflanzt er genau eins, nach dem
    // Wachsen erntet er es. Getreidefelder legt er nie an
    hq().AddToInventory(GoodCounts::make(GoodType::Scythe, 1), true);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint wildPt = world.MakeMapPoint(bldPos + Position(0, -2));
    BOOST_TEST_REQUIRE((world.GetNO(wildPt)->GetType() == NodalObjectType::Nothing));
    world.SetNO(wildPt, new noDeposit(wildPt, 1, 1));
    const unsigned numGrain = countInHQ(GoodType::Grain);
    placeConnectedBuilding(BuildingType::Farm, Position(6, 2));
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(bldPos)->HasWorker());
    BOOST_TEST((workerType(bldPos) == GO_Type::NofCustomPlanter));
    RTTR_EXEC_TILL(10000, countInHQ(GoodType::Grain) == numGrain + 2u);
    BOOST_TEST(countObjects(NodalObjectType::Deposit) == 0u);
    hq().AddToInventory(GoodCounts::make(WHEAT_SEED, 1), true);
    RTTR_EXEC_TILL(10000, countObjects(NodalObjectType::Deposit) == 1u);
    BOOST_TEST(world.GetPlayer(0).GetInventory().goods[WHEAT_SEED] == 0u);
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Grain) == numGrain + 4u);
    BOOST_TEST(countObjects(NodalObjectType::Deposit) == 0u);
    BOOST_TEST(countObjects(NodalObjectType::Grainfield) == 0u);
}

BOOST_FIXTURE_TEST_CASE(WoodcutterBecomesAMine, LuaWorkFixture)
{
    // Der Holzfäller mit size = "mine" und mine = { resource = "Granite" } baut Granit ab und bringt Steine
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(4, 2));
    const MapPoint granitePt = world.MakeMapPoint(bldPos + Position(1, 0));
    world.SetResource(granitePt, Resource(ResourceType::Granite, 3));
    const unsigned numStones = countInHQ(GoodType::Stones);
    placeConnectedBuilding(BuildingType::Woodcutter);
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(bldPos)->HasWorker());
    BOOST_TEST((workerType(bldPos) == GO_Type::NofCustomWorker));
    RTTR_EXEC_TILL(8000, countInHQ(GoodType::Stones) == numStones + 3u);
    BOOST_TEST(world.GetNode(granitePt).resources.getAmount() == 0u);
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(countInHQ(GoodType::Stones) == numStones + 3u);
}

BOOST_FIXTURE_TEST_CASE(AIKnowsTheWaysOfWorking, LuaWorkFixture)
{
    // Die KI nimmt die Quelle aus der Arbeitsweise, wie bei den Werkstätten
    const civai::EconomyGraph graph(world);
    const auto findRecipe = [&](BuildingType bld) -> const civai::Recipe* {
        for(const civai::Recipe& recipe : graph.GetRecipes())
        {
            if(recipe.building == bld)
                return &recipe;
        }
        return nullptr;
    };
    const civai::Recipe* quarry = findRecipe(BuildingType::Quarry);
    BOOST_TEST_REQUIRE(quarry);
    BOOST_TEST((quarry->source.kind == civai::SourceKind::MapObject));
    BOOST_TEST(quarry->source.index == 0u);
    BOOST_TEST(quarry->reach == 8u);
    const civai::Recipe* farm = findRecipe(BuildingType::Farm);
    BOOST_TEST_REQUIRE(farm);
    BOOST_TEST((farm->source.kind == civai::SourceKind::Plantable));
    BOOST_TEST(farm->source.index == 1u);
    const civai::Recipe* fishery = findRecipe(BuildingType::Fishery);
    BOOST_TEST_REQUIRE(fishery);
    BOOST_TEST((fishery->source.kind == civai::SourceKind::None));
    const civai::Recipe* woodcutter = findRecipe(BuildingType::Woodcutter);
    BOOST_TEST_REQUIRE(woodcutter);
    BOOST_TEST((woodcutter->source.kind == civai::SourceKind::Ore));
    // Der Förster pflanzt WheatDeposit (ohne Produkt): er erneuert dieses Objekt, keine Bäume
    bool foresterRenewsTrees = false, foresterRenewsWheat = false;
    for(const civai::Renewer& renewer : graph.GetRenewers())
    {
        if(renewer.building != BuildingType::Forester)
            continue;
        foresterRenewsTrees |= renewer.source.kind == civai::SourceKind::Trees;
        foresterRenewsWheat |= renewer.source.kind == civai::SourceKind::MapObject && renewer.source.index == 1u;
    }
    BOOST_TEST(!foresterRenewsTrees);
    BOOST_TEST(foresterRenewsWheat);
}

BOOST_AUTO_TEST_SUITE_END()

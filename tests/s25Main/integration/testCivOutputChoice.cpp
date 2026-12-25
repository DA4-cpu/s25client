// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/AIPlayer.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostManager.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <iterator>
#include <memory>

namespace bnw = boost::nowide;

// Workshops with several products are steered by the distribution of all wares (Gesamtverteilung, DESIGN.md)
BOOST_AUTO_TEST_SUITE(CivOutputChoiceSuite)

namespace {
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

WorkshopDesc makeWorkshop(const std::string& name, const std::string& input, std::vector<TagQuery> outputs)
{
    WorkshopDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.size = "small";
    desc.cost = {{{"Boards"}, 2}};
    desc.look = "Metalworks";
    desc.worker.title = name + "Worker";
    desc.worker.look = "Metalworker";
    desc.inputs = {InputDesc{{input}}};
    desc.outputs = std::move(outputs);
    desc.workTime = 40;
    return desc;
}

WorldDescription makeDesc()
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("CopperAxe", "Axe", "Axe"));
    desc.wares.push_back(makeWare("CopperSaw", "Saw", "Saw"));
    desc.wares.push_back(makeWare("Jug", "Jug", "Water"));
    desc.wares.push_back(makeWare("Pot", "Pot", "Water"));
    desc.wares.push_back(makeWare("Brick", "Brick", "Stones"));
    desc.workshops.push_back(makeWorkshop("Copperworks", "Coal", {{"CopperAxe"}, {"CopperSaw"}}));
    desc.workshops.push_back(makeWorkshop("Pottery", "Stones", {{"Jug"}, {"Pot"}}));
    desc.workshops.push_back(makeWorkshop("Kiln", "Stones", {{"Brick"}}));
    return desc;
}

constexpr GoodType COPPER_AXE = GoodType::Custom0;
const GoodType COPPER_SAW = getCustomGood(1);
const GoodType JUG = getCustomGood(2);
const GoodType POT = getCustomGood(3);
const GoodType BRICK = getCustomGood(4);
constexpr BuildingType COPPERWORKS = BuildingType::Custom0;
const BuildingType POTTERY = getCustomBuilding(1);
const BuildingType KILN = getCustomBuilding(2);

struct OutputChoiceFixture : public WorldWithGCExecution1P
{
    OutputChoiceFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeDesc()));
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    const civ::WareDistribution& distribution() { return world.GetPlayer(0).GetWareDistribution(); }
    /// Place a finished building connected to the HQ
    MapPoint placeConnectedBuilding(BuildingType bld, Position offset = Position(4, 2))
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
    /// Bedarf ÷ Angebot der Ware vom Spieler festgelegt, in Tausendsteln (civ::MIN_SCARCITY bis MAX_SCARCITY)
    void setScarcity(GoodType good, uint16_t scarcity)
    {
        civ::WareSetting setting = distribution().GetSetting(good);
        setting.autoValue = false;
        setting.manualScarcity = scarcity;
        this->SetWareDistribution({{good, setting}});
    }
    void setPaused(GoodType good, bool autoPause, bool paused)
    {
        civ::WareSetting setting = distribution().GetSetting(good);
        setting.autoPause = autoPause;
        setting.paused = paused;
        this->SetWareDistribution({{good, setting}});
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(SeveralProductsFromLua)
{
    const std::string base = R"(
rttr:AddWare{ name = "CopperAxe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "CopperSaw", kind = "Saw", properties = { "Copper" }, look = "Saw", transport = "Saw" }
rttr:AddWorkshop{ name = "Copperworks", size = "medium", cost = { Boards = 2 }, look = "Metalworks",
    worker = { look = "Metalworker" }, inputs = { "IronOre", "Coal" },
    outputs = { "CopperAxe", { "Saw", "Copper" }, "Bow" }, workTime = 2400 }
rttr:AddWorkshop{ name = "Single", size = "small", cost = { Boards = 2 }, look = "Bakery",
    worker = { look = "Baker" }, inputs = { "Stones" }, outputs = { "CopperAxe" }, workTime = 800 }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(base, desc));
    BOOST_TEST_REQUIRE(desc.workshops.size() == 2u);
    BOOST_TEST((desc.workshops[0].outputs[1] == TagQuery{"Saw", "Copper"}));
    BOOST_TEST(desc.workshops[0].outputChoice.empty());

    const civ::Content content(desc);
    BOOST_TEST((content.GetToolTypeOf(COPPER_AXE) == Tool::Axe));
    const civ::CustomBuilding& copperworks = *content.GetBuilding(COPPERWORKS);
    BOOST_TEST((copperworks.productChoice == civ::ProductChoice::Distribution));
    BOOST_TEST((copperworks.productChoices == std::vector<GoodType>{COPPER_AXE, COPPER_SAW, GoodType::Bow}));
    const civ::CustomBuilding& single = *content.GetBuilding(getCustomBuilding(1));
    BOOST_TEST((single.productChoice == civ::ProductChoice::None));

    const auto replaced = [&base](const std::string& from, const std::string& to) {
        std::string result = base;
        const auto pos = result.find(from);
        BOOST_TEST_REQUIRE(pos != std::string::npos);
        return result.replace(pos, from.size(), to);
    };
    // Only "knowledge" is left as outputChoice, own regulators are gone
    for(const std::string& invalid :
        {replaced("\"Bow\" }, workTime = 2400", "\"Bow\" }, outputChoice = \"tools\", workTime = 2400"),
         replaced("\"Bow\" }, workTime = 2400", "\"Bow\" }, outputChoice = \"Pottery\", workTime = 2400"),
         base + "rttr:AddRegulator{ name = \"Pottery\", entries = { { tags = \"Jug\" } } }"})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
    // A ware twice
    WorldDescription twice;
    BOOST_TEST_REQUIRE(loadLua(replaced("\"Bow\" }, workTime", "\"CopperAxe\" }, workTime"), twice));
    BOOST_CHECK_THROW(civ::Content{twice}, GameDataError);
}

BOOST_AUTO_TEST_CASE(ShippedDistributionLuaIsValid)
{
    const auto civFolder = RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ";
    WorldDescription shipped;
    {
        GameDataLoader loader(shipped, civFolder);
        BOOST_TEST_REQUIRE(loader.Load());
    }
    const civ::TechTree tree(shipped);
    const civ::Content& shippedContent = tree.GetContent();
    BOOST_TEST_REQUIRE(shippedContent.HasToolReform());
    BOOST_TEST(shippedContent.GetToolMaterials()[0].defaultPriority == shipped.toolMaterialPriorities.at("Iron"));
    const auto copperworks = shippedContent.FindBuilding("Copperworks");
    BOOST_TEST_REQUIRE(copperworks.has_value());
    BOOST_TEST((shippedContent.GetBuilding(*copperworks)->productChoice == civ::ProductChoice::Distribution));
}

BOOST_AUTO_TEST_CASE(ScarcitySteps)
{
    // Die Stufen des Balkens im Fenster: vom kleinsten bis zum größten Wert, x1 (ausgeglichen) genau in der Mitte
    BOOST_TEST(civ::SCARCITY_STEPS.front() == civ::MIN_SCARCITY);
    BOOST_TEST(civ::SCARCITY_STEPS.back() == civ::MAX_SCARCITY);
    BOOST_TEST(civ::SCARCITY_STEPS[civ::SCARCITY_STEPS.size() / 2u] == civ::SCARCITY_UNIT);
    for(unsigned i = 0; i < civ::SCARCITY_STEPS.size(); ++i)
    {
        BOOST_TEST_INFO(i);
        BOOST_TEST(civ::getScarcityStep(civ::SCARCITY_STEPS[i]) == i);
        if(i > 0)
            BOOST_TEST(civ::SCARCITY_STEPS[i - 1] < civ::SCARCITY_STEPS[i]);
    }
}

BOOST_FIXTURE_TEST_CASE(ValueIsDemandComparedToSupply, OutputChoiceFixture)
{
    // Wert einer Ware: Bedarf ÷ Angebot in den nächsten 10 Minuten (F-204). Er vergleicht nicht mehr die Stückzahl
    // zweier Waren. Nach Jug fragt niemand, von Pot sind 600 eingeplant, mehr als der Töpfer in 10 Minuten schafft
    hq().AddToInventory(GoodCounts::make(JUG, 6), true);
    hq().AddToInventory(GoodCounts::make(POT, 2), true);
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {POT};
    planned[0].amount = 600;
    this->SetPlannedDemand(planned);
    placeConnectedBuilding(POTTERY);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(JUG) == civ::WareDistState::Valued));
    BOOST_TEST((distribution().GetState(POT) == civ::WareDistState::Valued));
    BOOST_TEST(distribution().GetNumber(JUG) == 6 * civ::AMOUNT_UNIT);
    BOOST_TEST(distribution().GetNumber(POT) == 2 * civ::AMOUNT_UNIT);
    BOOST_TEST(distribution().GetScarcity(POT) > civ::SCARCITY_UNIT);
    BOOST_TEST(distribution().GetScarcity(JUG) == civ::MIN_SCARCITY);
    BOOST_TEST(distribution().GetScarcity(POT) == distribution().GetWorths().GetScarcity(POT));
    // No building makes it: not valued
    BOOST_TEST((distribution().GetState(BRICK) == civ::WareDistState::NoBuilding));
    // Ein Wert des Spielers gilt statt des gerechneten
    setScarcity(JUG, 4000);
    BOOST_TEST(distribution().GetScarcity(JUG) == 4000u);
    setScarcity(JUG, 50);
    BOOST_TEST(distribution().GetScarcity(JUG) == civ::MIN_SCARCITY);
    // More than MIN_STOCK (no consumption): surplus
    hq().AddToInventory(GoodCounts::make(JUG, civ::MIN_STOCK - 5), true);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(JUG) == civ::WareDistState::Surplus));
    BOOST_TEST(distribution().IsUnwanted(JUG));
    BOOST_TEST(!distribution().IsUnwanted(POT));
}

BOOST_FIXTURE_TEST_CASE(BuildingChoosesByTheValues, OutputChoiceFixture)
{
    // Valued only once a finished building makes them
    placeConnectedBuilding(POTTERY);
    setScarcity(JUG, 10000);
    setScarcity(POT, 100);
    // 1 Stein mehr: Der letzte bleibt für Baustellen im Lager (Baumaterial, Spielregel)
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 5), true);
    // Highest value 100 %, lowest 0 %
    RTTR_EXEC_TILL(8000, countInHQ(JUG) == 4u);
    BOOST_TEST(countInHQ(POT) == 0u);
    setScarcity(JUG, 2000);
    setScarcity(POT, 9000);
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 3), true);
    RTTR_EXEC_TILL(8000, countInHQ(POT) == 3u);
    BOOST_TEST(countInHQ(JUG) == 4u);
    // All equal: equally distributed
    setScarcity(JUG, 5000);
    setScarcity(POT, 5000);
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 12), true);
    RTTR_EXEC_TILL(20000, countInHQ(JUG) + countInHQ(POT) == 4u + 3u + 12u);
    BOOST_TEST(countInHQ(JUG) > 4u);
    BOOST_TEST(countInHQ(POT) > 3u);
}

BOOST_FIXTURE_TEST_CASE(OrdersFirst, OutputChoiceFixture)
{
    placeConnectedBuilding(POTTERY);
    setScarcity(JUG, 10000);
    setScarcity(POT, 100);
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    postbox.Clear();
    this->ChangeWareOrders(POT, 2);
    BOOST_TEST(distribution().GetOrders(POT) == 2u);
    // 1 Stein mehr: Der letzte bleibt für Baustellen im Lager (Baumaterial, Spielregel)
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 5), true);
    RTTR_EXEC_TILL(8000, countInHQ(POT) == 2u);
    BOOST_TEST(distribution().GetOrders(POT) == 0u);
    BOOST_TEST_REQUIRE(postbox.GetNumMsgs() == 1u);
    BOOST_TEST((postbox.GetMsg(0)->GetCategory() == PostCategory::Economy));
    RTTR_EXEC_TILL(8000, countInHQ(JUG) == 2u);
    BOOST_TEST(countInHQ(POT) == 2u);
    // Orders below 0 are ignored
    this->ChangeWareOrders(POT, -5);
    BOOST_TEST(distribution().GetOrders(POT) == 0u);
}

BOOST_FIXTURE_TEST_CASE(SurplusStopsTheBuilding, OutputChoiceFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 10), true);
    constexpr unsigned enough = civ::MIN_STOCK + 1;
    hq().AddToInventory(GoodCounts::make(BRICK, enough), true);
    const MapPoint pos = placeConnectedBuilding(KILN);
    const nobUsual& kiln = *world.GetSpecObj<nobUsual>(pos);
    RTTR_EXEC_TILL(2000, kiln.HasWorker());
    // More than MIN_STOCK bricks, no consumption: surplus, the kiln stops and orders no stones
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(BRICK) == civ::WareDistState::Surplus));
    BOOST_TEST(kiln.IsProductionStopped());
    BOOST_TEST(kiln.IsPausedByDistribution());
    BOOST_TEST(!kiln.IsProductionDisabled());
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(countInHQ(BRICK) == enough);
    // An order lets it work: it starts at once, the order is processed when the step starts
    this->ChangeWareOrders(BRICK, 1);
    BOOST_TEST(distribution().GetOrders(BRICK) == 0u);
    RTTR_EXEC_TILL(4000, countInHQ(BRICK) == enough + 1);
    BOOST_TEST(kiln.IsProductionStopped());
    // Stopped by the player: no surplus needed, it stays stopped
    setPaused(BRICK, false, true);
    BOOST_TEST((distribution().GetState(BRICK) == civ::WareDistState::Paused));
    BOOST_TEST(kiln.IsProductionStopped());
    // By the player, running: it works again
    setPaused(BRICK, false, false);
    BOOST_TEST(!kiln.IsProductionStopped());
    RTTR_EXEC_TILL(4000, countInHQ(BRICK) == enough + 2);
}

BOOST_FIXTURE_TEST_CASE(BuildingChoosesByTheDemand, OutputChoiceFixture)
{
    // Ohne Werte des Spielers: Die KI plant 30 Pot ein, nach Jug fragt niemand. Der Töpfer macht nur Pot, obwohl es
    // von beiden gleich viele gibt (F-204)
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {POT};
    planned[0].amount = 30;
    this->SetPlannedDemand(planned);
    placeConnectedBuilding(POTTERY);
    // 1 Stein mehr: Der letzte bleibt für Baustellen im Lager (Baumaterial, Spielregel)
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 7), true);
    civ::updateDistribution(world, 0);
    RTTR_EXEC_TILL(12000, countInHQ(POT) + countInHQ(JUG) == 6u);
    BOOST_TEST(countInHQ(POT) == 6u);
}

BOOST_FIXTURE_TEST_CASE(SurplusByTheNumberOfWares, OutputChoiceFixture)
{
    // The values come from the forecast, the surplus from the number of wares (Nutzer, 2026-11-21). The new kiln counts
    // in the forecast with what it will make: 13 bricks and its production are more than MIN_STOCK, it still works
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 10), true);
    hq().AddToInventory(GoodCounts::make(BRICK, civ::MIN_STOCK - 3), true);
    const MapPoint pos = placeConnectedBuilding(KILN);
    const nobUsual& kiln = *world.GetSpecObj<nobUsual>(pos);
    RTTR_EXEC_TILL(2000, kiln.HasWorker());
    civ::updateDistribution(world, 0);
    BOOST_TEST(distribution().GetNumber(BRICK) == int(civ::MIN_STOCK - 3) * civ::AMOUNT_UNIT);
    BOOST_TEST((distribution().GetState(BRICK) == civ::WareDistState::Valued));
    BOOST_TEST(!kiln.IsProductionStopped());
    // More than MIN_STOCK bricks: surplus, the kiln stops
    hq().AddToInventory(GoodCounts::make(BRICK, 4), true);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(BRICK) == civ::WareDistState::Surplus));
    BOOST_TEST(kiln.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(InterchangeableWaresAreSurplusTogether, WorldWithGCExecution1P)
{
    // Austauschbare Waren (Nutzer 2026-12-23): Der Ofen nimmt jedes Holz. Reicht das Holz aller Arten, ist auch die Art
    // Überschuss, von der nichts daliegt. Der Bogenbauer nimmt nur Eibe: Eibe bleibt gebraucht
    WorldDescription desc;
    desc.wares.push_back(makeWare("Pine", "Timber", "Wood"));
    desc.wares.push_back(makeWare("Cherry", "Timber", "Wood"));
    desc.wares.push_back(makeWare("Yew", "Timber", "Wood"));
    desc.wares.push_back(makeWare("Ash", "", "Coal"));
    desc.wares.push_back(makeWare("Longbow", "", "Bow"));
    WorkshopDesc cutter = makeWorkshop("Cutter", "Coal", {{"Pine"}, {"Cherry"}, {"Yew"}});
    cutter.inputs.clear();
    desc.workshops.push_back(cutter);
    desc.workshops.push_back(makeWorkshop("Oven", "Timber", {{"Ash"}}));
    desc.workshops.push_back(makeWorkshop("Bowyer", "Yew", {{"Longbow"}}));
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(desc));
    civ::startGame(world);
    const GoodType pine = GoodType::Custom0;
    const GoodType cherry = getCustomGood(1);
    const GoodType yew = getCustomGood(2);
    const auto place = [&](const BuildingType bld, const Position offset) {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        return pos;
    };
    place(BuildingType::Custom0, Position(4, 2));
    place(getCustomBuilding(1), Position(-4, 2));
    place(getCustomBuilding(2), Position(0, 4));
    const civ::WareDistribution& distribution = world.GetPlayer(0).GetWareDistribution();
    civ::updateDistribution(world, 0);
    BOOST_TEST(!distribution.IsUnwanted(pine));
    BOOST_TEST(!distribution.IsUnwanted(cherry));
    BOOST_TEST(!distribution.IsUnwanted(yew));
    nobBaseWarehouse& hq = *world.GetPlayer(0).GetHQ();
    hq.AddToInventory(GoodCounts::make(pine, 200), true);
    civ::updateDistribution(world, 0);
    BOOST_TEST(distribution.IsUnwanted(pine));
    BOOST_TEST(distribution.IsUnwanted(cherry));
    BOOST_TEST(!distribution.IsUnwanted(yew));
    // Genug Eibe für den Bogenbauer: auch Eibe ist Überschuss
    hq.AddToInventory(GoodCounts::make(yew, 200), true);
    civ::updateDistribution(world, 0);
    BOOST_TEST(distribution.IsUnwanted(yew));
}

BOOST_FIXTURE_TEST_CASE(StoppedBuildingsCountWithTheirFullWork, OutputChoiceFixture)
{
    // A stopped building (here by the player; stopped by the distribution of all wares counts the same, Nutzer
    // 2026-11-22): its stopped minutes do not count for the measured value per building, and in the forecast it makes
    // in them what one makes per minute. Not what it would use. 5 stones: at most 5 bricks, no surplus
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 5), true);
    const MapPoint pos = placeConnectedBuilding(KILN);
    const nobUsual& kiln = *world.GetSpecObj<nobUsual>(pos);
    RTTR_EXEC_TILL(2000, kiln.HasWorker());
    // Bricks made by the kiln: measured
    RTTR_EXEC_TILL(4000, countInHQ(BRICK) >= 3u);
    this->SetProductionEnabled(pos, false);
    BOOST_TEST_REQUIRE(kiln.IsProductionStopped());
    // The stopped GFs are counted when the distribution is computed (every DISTRIBUTION_INTERVAL GFs)
    for(unsigned i = 0; i < 3000; ++i)
    {
        em.ExecuteNextGF();
        civ::runDistributions(world, em.GetCurrentGF());
    }
    const GamePlayer& player = world.GetPlayer(0);
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const unsigned gf = em.GetCurrentGF();
    civ::EconomyForecast forecast(world.GetDistributionData().graph);
    forecast.Compute(player, gf, takeEconomySnapshot(player), {});
    const civ::TypeMeasure& measure = forecast.GetMeasure(KILN);
    BOOST_TEST(measure.stoppedGFs >= 3000u - civ::DISTRIBUTION_INTERVAL);
    BOOST_TEST(measure.stoppedGFs <= 3000u + civ::DISTRIBUTION_INTERVAL);
    BOOST_TEST(measure.stoppedGFs < measure.buildingGFs);
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    const civ::Amount made = stats.GetProducedBy(KILN, BRICK, civ::BALANCE_MINUTES, gf);
    BOOST_TEST_REQUIRE(made >= 3);
    const civ::Amount perBuilding = forecast.ProducedPerBuilding(KILN, BRICK);
    BOOST_TEST(perBuilding == made * civ::AMOUNT_UNIT * gfsPerMinute / (measure.buildingGFs - measure.stoppedGFs));
    // Production: the measured one and the stopped minutes with the value per building
    const civ::Amount measured =
      made * civ::AMOUNT_UNIT * civ::BALANCE_MINUTES * gfsPerMinute / forecast.GetMeasuredGFs();
    const civ::Amount stopped =
      static_cast<civ::Amount>(measure.stoppedGFs) * perBuilding * civ::BALANCE_MINUTES / forecast.GetMeasuredGFs();
    BOOST_TEST(stopped > 0);
    // The kiln is younger than a balance length: the rest of it counts as a coming building
    const unsigned windowGFs = civ::BALANCE_MINUTES * gfsPerMinute;
    const unsigned age = gf - kiln.GetFinishedGF();
    BOOST_TEST_REQUIRE(age < windowGFs);
    const civ::Amount coming = civ::AMOUNT_UNIT - civ::AMOUNT_UNIT * age / windowGFs;
    BOOST_TEST(forecast.GetWare(BRICK).production
               == measured + stopped + coming * perBuilding * civ::BALANCE_MINUTES / civ::AMOUNT_UNIT);
    BOOST_TEST(forecast.GetRunningProduction(BRICK) == measured);
    // Das gilt für eine KI. Für einen Menschen zählen angehaltene Gebäude nicht (Nutzer, 2026-12-25): Es kommt nur, was
    // gemessen ist, denn der einzige Ofen steht. Eine Baustelle zählt auch bei ihm, aber nur für die Zeit, in der sie
    // voraussichtlich fertig ist
    BOOST_TEST_REQUIRE(player.HasStartedAsHuman());
    BOOST_TEST(!civ::countsStoppedBuildings(player));
    const auto computeForGame = [&]() {
        civ::EconomyForecast result(world.GetDistributionData().graph);
        result.Compute(player, gf, takeEconomySnapshot(player), civ::getForecastExtra(player));
        return result.GetWare(BRICK).production;
    };
    BOOST_TEST(computeForGame() == measured);
    const MapPoint sitePos = world.MakeMapPoint(hqPos + Position(-4, 2));
    world.SetBuildingSite(KILN, sitePos, 0);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(sitePos));
    // Noch kein Gebäude gebaut: 5 der 10 Minuten
    BOOST_TEST(computeForGame() == measured + perBuilding * civ::BALANCE_MINUTES / 2);
    // Das letzte Gebäude dauerte 4 Minuten: 6 der 10 Minuten
    world.GetPlayer(0).AddBuildTime(4 * gfsPerMinute);
    BOOST_TEST(computeForGame() == measured + perBuilding * civ::BALANCE_MINUTES * 6 / 10);
    // Dauert der Bau üblicherweise 10 Minuten oder länger, stellt sie in dieser Zeit noch nichts her
    for(unsigned i = 0; i < GamePlayer::NUM_BUILD_TIMES; ++i)
        world.GetPlayer(0).AddBuildTime(12 * gfsPerMinute);
    BOOST_TEST(computeForGame() == measured);
    // Bei einer KI zählt sie voll
    civ::EconomyForecast forAI(world.GetDistributionData().graph);
    forAI.Compute(player, gf, takeEconomySnapshot(player), {});
    BOOST_TEST(forAI.GetWare(BRICK).production
               == forecast.GetWare(BRICK).production + perBuilding * civ::BALANCE_MINUTES);
    world.DestroyNO(sitePos);
    BOOST_TEST(computeForGame() == measured);
    PlayerInfo aiInfo;
    aiInfo.ps = PlayerState::AI;
    BOOST_TEST(civ::countsStoppedBuildings(GamePlayer(0, aiInfo, world)));
    BOOST_TEST(civ::countsSitesFully(GamePlayer(0, aiInfo, world)));
    // Verlässt der Mensch die Partie, übernimmt eine KI. Die Rechner erfahren das zu verschiedenen Spielschritten, die
    // Rechnung bleibt deshalb dieselbe
    world.GetPlayer(0).ps = PlayerState::AI;
    BOOST_TEST(!civ::countsStoppedBuildings(player));
    BOOST_TEST(computeForGame() == measured);
    world.GetPlayer(0).ps = PlayerState::Occupied;
    // Running again: no more stopped GFs are counted
    this->SetProductionEnabled(pos, true);
    for(unsigned i = 0; i < 1000; ++i)
    {
        em.ExecuteNextGF();
        civ::runDistributions(world, em.GetCurrentGF());
    }
    BOOST_TEST(stats.GetStoppedBy(KILN, civ::BALANCE_MINUTES, em.GetCurrentGF()) == measure.stoppedGFs);
}

BOOST_FIXTURE_TEST_CASE(SitesKnowHowLongTheyTake, OutputChoiceFixture)
{
    GamePlayer& player = world.GetPlayer(0);
    // Vor dem ersten Gebäude gilt ein fester Wert
    BOOST_TEST(player.GetUsualBuildTime() == GamePlayer::DEFAULT_BUILD_TIME);
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 10), true);
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 1), true);
    const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
    world.SetBuildingSite(KILN, pos, 0);
    const unsigned start = em.GetCurrentGF();
    this->BuildRoadForBlds(pos, hqPos);
    const auto getSite = [&]() { return world.GetSpecObj<noBuildingSite>(pos); };
    BOOST_TEST_REQUIRE(getSite());
    BOOST_TEST(getSite()->GetExpectedRemainingGFs(start) == GamePlayer::DEFAULT_BUILD_TIME);
    // Mit jedem Baufortschritt bleibt weniger
    RTTR_EXEC_TILL(4000, getSite()->GetBuildProgress() >= 50);
    unsigned gf = em.GetCurrentGF();
    BOOST_TEST(getSite()->GetAge(gf) == gf - start);
    BOOST_TEST_REQUIRE(gf - start < GamePlayer::DEFAULT_BUILD_TIME);
    BOOST_TEST(getSite()->GetExpectedRemainingGFs(gf) == GamePlayer::DEFAULT_BUILD_TIME / 2);
    // Eine Baustelle, die schon länger dasteht als üblich, braucht für den Rest auch länger
    BOOST_TEST(getSite()->GetExpectedRemainingGFs(start + 20000) == 10000u);

    // Der Spielstand enthält, seit wann sie steht, und die Bauzeiten
    player.AddBuildTime(1234);
    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);
    GamePlayer& loaded = world.GetPlayer(0);
    BOOST_TEST_REQUIRE(getSite());
    BOOST_TEST(getSite()->GetAge(gf) == gf - start);
    BOOST_TEST(loaded.GetUsualBuildTime() == 1234u);

    // Ist das Gebäude fertig, zählt seine Bauzeit
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(pos));
    gf = world.GetSpecObj<nobUsual>(pos)->GetFinishedGF();
    BOOST_TEST(loaded.GetUsualBuildTime() == gf - start);
    // Der mittlere Wert der letzten Gebäude: Eine Baustelle, die eine Stunde gewartet hat, ändert ihn kaum
    for(unsigned i = 0; i < GamePlayer::NUM_BUILD_TIMES; ++i)
        loaded.AddBuildTime(4000 + i);
    loaded.AddBuildTime(72000);
    BOOST_TEST(loaded.GetUsualBuildTime() >= 4000u);
    BOOST_TEST(loaded.GetUsualBuildTime() < 4000u + GamePlayer::NUM_BUILD_TIMES);
}

BOOST_FIXTURE_TEST_CASE(PlannedDemandCountsInTheForecast, OutputChoiceFixture)
{
    // The planned demand of the AI ("geplant") counts for the value, not in the number of wares. Entries without an
    // amount are dropped
    placeConnectedBuilding(KILN);
    hq().AddToInventory(GoodCounts::make(BRICK, 6), true);
    std::vector<civ::PlannedDemand> planned(2);
    planned[0].wares = {BRICK};
    planned[0].amount = 40;
    planned[1].wares = {POT};
    planned[1].amount = 0;
    this->SetPlannedDemand(planned);
    BOOST_TEST_REQUIRE(distribution().GetPlanned().size() == 1u);
    civ::updateDistribution(world, 0);
    BOOST_TEST(distribution().GetNumber(BRICK) == 6 * civ::AMOUNT_UNIT);
    const unsigned withPlan = distribution().GetScarcity(BRICK);
    this->SetPlannedDemand({});
    // Der Wert gleitet über 5 Minuten zum neuen
    for(unsigned i = 0; i < 20; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(distribution().GetNumber(BRICK) == 6 * civ::AMOUNT_UNIT);
    BOOST_TEST(distribution().GetScarcity(BRICK) < withPlan);
}

BOOST_FIXTURE_TEST_CASE(NotWithoutCivMode, OutputChoiceFixture)
{
    ggs.setSelection(AddonId::CIVILIZATION, 0);
    setPaused(JUG, false, true);
    this->ChangeWareOrders(JUG, 3);
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {JUG};
    planned[0].amount = 2;
    this->SetPlannedDemand(planned);
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    BOOST_TEST(distribution().GetSetting(JUG).autoPause);
    BOOST_TEST(distribution().GetOrders(JUG) == 0u);
    BOOST_TEST(distribution().GetPlanned().empty());
}

BOOST_FIXTURE_TEST_CASE(SerializeTheDistribution, OutputChoiceFixture)
{
    setScarcity(POT, 7000);
    setPaused(JUG, false, true);
    this->ChangeWareOrders(POT, 3);
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {POT, JUG};
    planned[0].amount = 7;
    this->SetPlannedDemand(planned);
    hq().AddToInventory(GoodCounts::make(GoodType::Stones, 2), true);
    const MapPoint pos = placeConnectedBuilding(POTTERY);
    RTTR_EXEC_TILL(3000, world.GetSpecObj<nobUsual>(pos)->is_working);
    BOOST_TEST_REQUIRE(distribution().GetOrders(POT) == 2u);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    BOOST_TEST(!distribution().GetSetting(POT).autoValue);
    BOOST_TEST(distribution().GetSetting(POT).manualScarcity == 7000u);
    BOOST_TEST(!distribution().GetSetting(JUG).autoPause);
    BOOST_TEST(distribution().GetSetting(JUG).paused);
    BOOST_TEST(distribution().GetOrders(POT) == 2u);
    BOOST_TEST_REQUIRE(distribution().GetPlanned().size() == 1u);
    BOOST_TEST((distribution().GetPlanned()[0].wares == std::vector<GoodType>{JUG, POT}));
    BOOST_TEST(distribution().GetPlanned()[0].amount == 7u);
    // The pot being made comes out
    RTTR_EXEC_TILL(1000, countInHQ(POT) == 1u);
    const nobUsual& pottery = *world.GetSpecObj<nobUsual>(pos);
    BOOST_TEST(pottery.GetFinishedGF() < em.GetCurrentGF());
    BOOST_TEST(pottery.GetWorkerSinceGF() != nobUsual::NO_GF);
}

namespace {
using BiggerCivWorldFixture = WorldWithGCExecution<1, 24, 22>;
} // namespace

BOOST_FIXTURE_TEST_CASE(AIBuildsToolWorkshop, BiggerCivWorldFixture)
{
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    // The research costs a copper saw: the planner of the new AI wants the copperworks
    WorldDescription desc = makeDesc();
    TechnologyDesc tech;
    tech.name = "carpentry";
    tech.title = "Carpentry";
    tech.cost = {{{"CopperSaw"}, 1}};
    desc.technologies.add(tech);
    world.SetTechTree(std::make_unique<civ::TechTree>(desc));
    civ::startGame(world);
    addStartResources();
    // Sein Eingang liegt im Lager (er kann hier nicht hergestellt werden). Genug auch für den Iron smelter: Die Reserve
    // der Soldaten ist ein Bedarf (Nutzer, 2026-12-14), die Schwerter brauchen Eisen, der Iron smelter verbraucht auch
    // Kohle
    world.GetPlayer(curPlayer).GetHQ()->AddToInventory(GoodCounts::make(GoodType::Coal, 100), true);
    world.InitAfterLoad();
    const BuildingRegister& buildings = world.GetPlayer(curPlayer).GetBuildingRegister();
    const auto hasCopperworks = [&buildings]() {
        return !buildings.GetBuildings(COPPERWORKS).empty()
               || helpers::contains_if(buildings.GetBuildingSites(), [](const noBuildingSite* site) {
                      return site->GetBuildingType() == COPPERWORKS;
                  });
    };
    auto ai = AIFactory::Create(AI::Info(AI::Type::Default, AI::Level::Hard), curPlayer, world);
    for(unsigned gf = 0; gf < 12000 && !hasCopperworks();)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->FetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.ExecuteNextGF();
            ai->RunGF(em.GetCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->Execute(world, curPlayer);
    }
    BOOST_TEST(hasCopperworks());
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AddonHelperFunctions.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/PlayerResearch.h"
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
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Gleichartige Gebäude zusammengelegt (T52, Nutzer 2026-12-23): Die Gruppen eines Sammlers, einer Plantage oder einer
// Mine nehmen oder pflanzen Verschiedenes
BOOST_AUTO_TEST_SUITE(CivSeveralSourcesSuite)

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

const std::string waresLua = R"(
rttr:AddWare{ name = "CopperOre", look = "IronOre", transport = "IronOre" }
rttr:AddWare{ name = "TinOre", look = "IronOre", transport = "IronOre" }
rttr:AddWare{ name = "Rye", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Oat", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "RyeSeed", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "OatSeed", look = "Grain", transport = "Grain" }
rttr:AddMapObject{ name = "CopperDeposit", title = "Copper Deposit", sizes = 8, look = "Granite1" }
rttr:AddMapObject{ name = "TinDeposit", title = "Tin Deposit", sizes = 8, look = "Granite1" }
rttr:AddMapObject{ name = "RyeField", title = "Rye Field", sizes = 1, look = "Granite1", growTime = 5 }
rttr:AddMapObject{ name = "OatField", title = "Oat Field", sizes = 1, look = "Granite1", growTime = 5 }
rttr:AddOre{ name = "Copper", title = "Copper", look = "Iron", tint = 0xC07040 }
rttr:AddTechnology{ name = "tin", title = "Tin" }
)";
std::string shopLua(const std::string& name, const std::string& fields)
{
    return "rttr:AddWorkshop{ name = \"" + name
           + "\", cost = { Boards = 2 }, look = \"Quarry\", worker = { look = \"Planer\" }, workTime = 20, waitTime = "
             "20, "
           + fields + " }\n";
}
const std::string collectorLua = shopLua("OreCollector", R"(size = "small", collect = { radius = 5 }, recipes = {
    { object = "CopperDeposit", outputs = { "CopperOre" } },
    { object = "TinDeposit", outputs = { "TinOre" } } })");
const std::string farmLua = shopLua("GrainFarm", R"(size = "small", plant = { radius = 3 }, recipes = {
    { object = "RyeField", inputs = { "RyeSeed" }, outputs = { "Rye" } },
    { object = "OatField", inputs = { "OatSeed" }, outputs = { "Oat" } } })");
const std::string mineLua = shopLua("Mine", R"(size = "mine", mine = { }, recipes = {
    { resource = "Copper", outputs = { "CopperOre" } },
    { resource = "Coal", outputs = { "Coal" } } })");

constexpr GoodType COPPER_ORE = GoodType::Custom0;
const GoodType TIN_ORE = getCustomGood(1);
const GoodType RYE = getCustomGood(2);
const GoodType OAT = getCustomGood(3);
const GoodType RYE_SEED = getCustomGood(4);
const GoodType OAT_SEED = getCustomGood(5);
constexpr unsigned COPPER_DEPOSIT = 0, TIN_DEPOSIT = 1, RYE_FIELD = 2, OAT_FIELD = 3;
constexpr BuildingType SHOP = BuildingType::Custom0;

struct SeveralSourcesFixture : public WorldWithGCExecution1P
{
    void init(const std::string& buildings)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + buildings, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        civ::updateDistribution(world, 0);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    void add(GoodType good, unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    unsigned inInventory(GoodType good) { return world.GetPlayer(0).GetInventory()[good]; }
    MapPoint shopPos() const { return world.MakeMapPoint(hqPos + Position(4, 2)); }
    nobUsual& placeShop()
    {
        BuildingFactory::CreateBuilding(world, SHOP, shopPos(), 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(shopPos()));
        this->BuildRoadForBlds(shopPos(), hqPos);
        return *world.GetSpecObj<nobUsual>(shopPos());
    }
    MapPoint placeDeposit(const Position offset, unsigned objIdx, unsigned size)
    {
        const MapPoint pt = world.MakeMapPoint(Position(shopPos()) + offset);
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noDeposit(pt, objIdx, size));
        world.RecalcBQAroundPointBig(pt);
        return pt;
    }
    unsigned countDeposits(unsigned objIdx)
    {
        unsigned result = 0;
        for(const MapPoint pt : world.GetPointsInRadius(shopPos(), 5))
        {
            const auto* deposit = world.GetSpecObj<noDeposit>(pt);
            result += deposit && deposit->GetObjectIdx() == objIdx ? 1u : 0u;
        }
        return result;
    }
    /// Der Spieler hält die Ware an: Sie wird nicht gebraucht
    void setPaused(GoodType good, bool paused)
    {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = paused;
        this->SetWareDistribution(false, {{good, setting}});
        civ::updateDistribution(world, 0);
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(SourcesFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(waresLua + collectorLua + farmLua + mineLua, desc));
    const civ::Content content(desc);
    const civ::LuaWork& collector = *content.GetLuaWork(*content.FindBuilding("OreCollector"));
    BOOST_TEST(collector.IsCollector());
    BOOST_TEST(collector.HasSeveralSources());
    BOOST_TEST((collector.collectObjects == std::vector<unsigned>{COPPER_DEPOSIT, TIN_DEPOSIT}));
    const civ::LuaWork& farm = *content.GetLuaWork(*content.FindBuilding("GrainFarm"));
    BOOST_TEST(farm.IsPlanter());
    BOOST_TEST((farm.plantObjects == std::vector<unsigned>{RYE_FIELD, OAT_FIELD}));
    const civ::LuaWork& mine = *content.GetLuaWork(*content.FindBuilding("Mine"));
    BOOST_TEST(mine.IsMine());
    BOOST_TEST((mine.mineResources == std::vector<ResourceType>{getCustomOre(0), ResourceType::Coal}));
    // Fehler beim Lesen
    for(const std::string& fields : {
          // Weder collect noch die Gruppen nennen ein Objekt, oder nur eine Gruppe
          std::string(R"(size = "small", collect = { radius = 5 }, outputs = { "TinOre" })"),
          std::string(R"(size = "small", collect = { radius = 5 }, recipes = { { outputs = { "TinOre" } } })"),
          std::string(R"(size = "small", collect = { radius = 5 }, recipes = {
    { object = "TinDeposit", outputs = { "TinOre" } }, { outputs = { "CopperOre" } } })"),
          // Beide
          std::string(R"(size = "small", collect = { object = "TinDeposit", radius = 5 }, recipes = {
    { object = "TinDeposit", outputs = { "TinOre" } } })"),
          // object ohne collect und plant, resource ohne mine
          std::string(R"(size = "small", recipes = { { object = "TinDeposit", outputs = { "TinOre" } } })"),
          std::string(R"(size = "small", recipes = { { resource = "Coal", outputs = { "Coal" } } })"),
          std::string(R"(size = "mine", mine = { }, outputs = { "Coal" })"),
        })
    {
        WorldDescription invalid;
        BOOST_TEST_INFO(fields);
        BOOST_TEST(!loadLua(waresLua + shopLua("Shop", fields), invalid));
    }
    // Fehler im Inhalt: unbekanntes Objekt oder Erz, eine Pflanze in zwei Gruppen, ein Objekt, das nicht wächst
    for(const std::string& fields : {
          std::string(R"(size = "small", collect = { radius = 5 }, recipes = {
    { object = "Unknown", outputs = { "TinOre" } } })"),
          std::string(R"(size = "mine", mine = { }, recipes = { { resource = "Unknown", outputs = { "Coal" } } })"),
          std::string(R"(size = "small", plant = { radius = 3 }, recipes = {
    { object = "RyeField", outputs = { "Rye" } }, { object = "RyeField", outputs = { "Oat" } } })"),
          std::string(R"(size = "small", plant = { radius = 3 }, recipes = {
    { object = "TinDeposit", outputs = { "TinOre" } } })"),
        })
    {
        WorldDescription invalid;
        BOOST_TEST_INFO(fields);
        BOOST_TEST_REQUIRE(loadLua(waresLua + shopLua("Shop", fields), invalid));
        BOOST_CHECK_THROW(civ::Content{invalid}, GameDataError);
    }
    // Eingebaute Gebäude haben nur ein Objekt oder Erz
    WorldDescription builtin;
    BOOST_TEST(!loadLua(waresLua + R"(rttr:SetBuilding{ name = "Quarry", collect = { radius = 5 }, recipes = {
    { object = "TinDeposit", outputs = { "TinOre" } } } })",
                        builtin));
}

BOOST_FIXTURE_TEST_CASE(CollectorTakesTheWantedDeposit, SeveralSourcesFixture)
{
    init(collectorLua);
    // Zinn liegt näher. Gebraucht wird nur Kupfer
    placeDeposit(Position(2, 0), TIN_DEPOSIT, 7);
    placeDeposit(Position(4, 0), COPPER_DEPOSIT, 3); // 4 Einheiten
    setPaused(TIN_ORE, true);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(8000, countInHQ(COPPER_ORE) == 1u);
    BOOST_TEST_REQUIRE(shop.GetChosenRecipe().has_value());
    BOOST_TEST(*shop.GetChosenRecipe() == 0u);
    // Gespeichert und geladen, während er unterwegs ist
    RTTR_EXEC_TILL(4000, shop.HasWorker() && shop.GetWorker()->GetState() == nofBuildingWorker::State::Work);
    {
        SerializedGameData sgd;
        sgd.MakeSnapshot(*game);
        MockLocalGameState lgs;
        em.Clear();
        world.Unload();
        sgd.ReadSnapshot(*game, lgs);
        civ::startGame(world);
    }
    const nobUsual& loaded = *world.GetSpecObj<nobUsual>(shopPos());
    RTTR_EXEC_TILL(8000, countInHQ(COPPER_ORE) == 4u);
    // Das Kupfer ist zu Ende. Zinn wird nicht gebraucht: Er wartet
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(countInHQ(COPPER_ORE) == 4u);
    BOOST_TEST(countInHQ(TIN_ORE) == 0u);
    BOOST_TEST(!loaded.IsProductionStopped());
    // Jetzt wird Zinn gebraucht: dasselbe Gebäude holt es
    setPaused(TIN_ORE, false);
    RTTR_EXEC_TILL(4000, countInHQ(TIN_ORE) == 1u);
    BOOST_TEST(*loaded.GetChosenRecipe() == 1u);
    // Nichts davon wird gebraucht: angehalten
    setPaused(TIN_ORE, true);
    setPaused(COPPER_ORE, true);
    BOOST_TEST(loaded.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(FarmPlantsAndHarvestsTheWantedPlant, SeveralSourcesFixture)
{
    init(farmLua);
    // Nur Hafer wird gebraucht: Er bestellt nur Hafersaat und pflanzt nur Hafer
    setPaused(RYE, true);
    add(RYE_SEED, 10);
    add(OAT_SEED, 3);
    const nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(20000, countInHQ(OAT) == 3u);
    BOOST_TEST(countInHQ(RYE_SEED) == 10u);
    BOOST_TEST(countDeposits(RYE_FIELD) == 0u);
    BOOST_TEST(inInventory(OAT_SEED) == 0u);
    // Ohne Saat und Felder wartet er. Reifer Roggen steht da, wird aber nicht gebraucht: Nur weil er sonst nichts zu
    // tun hat, erntet er ihn (das macht Platz)
    placeDeposit(Position(2, 0), RYE_FIELD, 0);
    RTTR_EXEC_TILL(6000, countInHQ(RYE) == 1u);
    // Beides wird gebraucht: Er pflanzt beides, nicht nur die Art mit dem höheren Wert
    setPaused(RYE, false);
    add(OAT_SEED, 10);
    unsigned mostRye = 0, mostOat = 0;
    for(unsigned gf = 0; gf < 6000; gf += 50)
    {
        RTTR_SKIP_GFS(50);
        mostRye = std::max(mostRye, countDeposits(RYE_FIELD));
        mostOat = std::max(mostOat, countDeposits(OAT_FIELD));
    }
    BOOST_TEST(mostRye > 0u);
    BOOST_TEST(mostOat > 0u);
    BOOST_TEST(!shop.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(MineDigsTheWantedOre, SeveralSourcesFixture)
{
    init(mineLua);
    const MapPoint copperPt = world.MakeMapPoint(Position(shopPos()) + Position(1, 0));
    const MapPoint coalPt = world.MakeMapPoint(Position(shopPos()) + Position(-1, 0));
    world.SetResource(copperPt, Resource(getCustomOre(0), 2));
    world.SetResource(coalPt, Resource(ResourceType::Coal, 5));
    setPaused(GoodType::Coal, true);
    const unsigned coalBefore = countInHQ(GoodType::Coal);
    const nobUsual& mine = placeShop();
    BOOST_TEST(mine.HasSourceForRecipe(0));
    BOOST_TEST(mine.HasSourceForRecipe(1));
    RTTR_EXEC_TILL(8000, countInHQ(COPPER_ORE) == 2u);
    BOOST_TEST(world.GetNode(coalPt).resources.getAmount() == 5u);
    // Kein Kupfer mehr, Kohle wird nicht gebraucht: Die Mine hält an, sie ist nicht erschöpft
    civ::updateDistribution(world, 0);
    BOOST_TEST(!mine.HasSourceForRecipe(0));
    BOOST_TEST(mine.IsProductionStopped());
    setPaused(GoodType::Coal, false);
    BOOST_TEST(!mine.IsProductionStopped());
    RTTR_EXEC_TILL(8000, countInHQ(GoodType::Coal) == coalBefore + 5u);
    BOOST_TEST(world.GetNode(coalPt).resources.getAmount() == 0u);
    RTTR_SKIP_GFS(1000);
    BOOST_TEST(countInHQ(GoodType::Coal) == coalBefore + 5u);
    BOOST_TEST(countInHQ(COPPER_ORE) == 2u);
}

BOOST_FIXTURE_TEST_CASE(TechnologyOfARecipe, SeveralSourcesFixture)
{
    // technology in der Gruppe gilt für alle ihre Produkte: Zinn erst nach der Forschung
    init(shopLua("OreCollector", R"(size = "small", collect = { radius = 5 }, recipes = {
    { object = "CopperDeposit", outputs = { "CopperOre" } },
    { object = "TinDeposit", technology = "tin", outputs = { "TinOre", { "Coal", steps = 2 } } } })"));
    placeDeposit(Position(2, 0), TIN_DEPOSIT, 7);
    placeShop();
    RTTR_SKIP_GFS(6000);
    BOOST_TEST(countInHQ(TIN_ORE) == 0u);
    world.GetPlayer(0).GetResearch().SetResearched(0);
    civ::updateDistribution(world, 0);
    RTTR_EXEC_TILL(6000, countInHQ(TIN_ORE) == 2u);
}

BOOST_FIXTURE_TEST_CASE(SwitchedOffBuilding, SeveralSourcesFixture)
{
    // enabled = false: Das eingebaute Gebäude gibt es nicht (C2)
    init(collectorLua + R"(rttr:SetBuilding{ name = "Quarry", enabled = false })");
    const auto isUnused = makeIsUnusedBuilding(ggs);
    BOOST_TEST(isUnused(BuildingType::Quarry));
    BOOST_TEST(!isUnused(BuildingType::Fishery));
    BOOST_TEST(!world.GetPlayer(0).IsBuildingEnabled(BuildingType::Quarry));
    BOOST_TEST(world.GetPlayer(0).IsBuildingEnabled(SHOP));
    // Eine Technologie, die es freischaltet, ist ein Fehler
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(rttr:SetBuilding{ name = "Quarry", enabled = false }
rttr:AddTechnology{ name = "stone", title = "Stone", unlocks = { buildings = { "Quarry" } } })",
                               desc));
    BOOST_CHECK_THROW(civ::TechTree{desc}, GameDataError);
}

BOOST_FIXTURE_TEST_CASE(AIPlansEveryRecipeAlone, SeveralSourcesFixture)
{
    // Die KI plant mit jeder Quelle für sich: Ein OreCollector am Kupfer hilft nicht gegen einen Mangel an Zinn
    init(collectorLua + shopLua("Shop", R"(size = "small", outputs = { "Rye", "Oat" })"));
    const civai::EconomyGraph graph(world);
    BOOST_TEST(graph.HasSeveralSources(SHOP));
    BOOST_TEST(!graph.HasSeveralSources(getCustomBuilding(1)));
    std::vector<civai::Recipe> plan;
    for(const civai::Recipe& recipe : graph.GetPlanRecipes())
    {
        if(recipe.building == SHOP)
            plan.push_back(recipe);
    }
    BOOST_TEST_REQUIRE(plan.size() == 2u);
    BOOST_TEST((plan[0].source.kind == civai::SourceKind::MapObject));
    BOOST_TEST(plan[0].source.index == COPPER_DEPOSIT);
    BOOST_TEST(plan[1].source.index == TIN_DEPOSIT);
    BOOST_TEST((graph.GetPlanType(plan[1]) == civai::PlanType(SHOP, 1)));
    BOOST_TEST((graph.FindPlanRecipe(civai::PlanType(SHOP, 1))->outputs.front() == TIN_ORE));
    // Das ganze Gebäude: beide Quellen und beide Waren
    const civai::Recipe& all = *graph.FindBuildingRecipe(SHOP);
    BOOST_TEST(all.sources.size() == 2u);
    BOOST_TEST(all.outputs.size() == 2u);
    // Andere Gebäude plant sie wie bisher als Ganzes
    BOOST_TEST(graph.FindPlanRecipe(getCustomBuilding(1)) == graph.FindBuildingRecipe(getCustomBuilding(1)));
}

BOOST_AUTO_TEST_SUITE_END()

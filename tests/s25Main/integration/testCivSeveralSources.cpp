// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AddonHelperFunctions.h"
#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/AIPlayer.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/civ/CivAI.h"
#include "ai/civ/EconomyGraph.h"
#include "ai/civ/EconomyPlanner.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/NodeInfo.h"
#include "civ/PlayerResearch.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/SourcesAtPlace.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwWareDistribution.h"
#include "ingameWindows/iwWorkplace.h"
#include "lua/GameDataLoader.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostManager.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noGranite.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>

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
        this->SetWareDistribution({{good, setting}});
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
    RTTR_EXEC_TILL(8000, shop.GetChosenRecipe().has_value());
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

BOOST_FIXTURE_TEST_CASE(QuarryTakesStonePilesAndDeposits, SeveralSourcesFixture)
{
    // Wie der Quarryy: die Steinhaufen der Karte und Vorkommen aus Lua in einem Gebäude (Nutzer 2026-12-29)
    init(shopLua("Quarryy", R"(size = "small", collect = { radius = 5 }, recipes = {
    { object = "stones", outputs = { "Stones" } },
    { object = "TinDeposit", outputs = { "TinOre" } } })"));
    const civ::LuaWork& work = *civ::getActiveContent().GetLuaWork(SHOP);
    BOOST_TEST(work.HasSeveralSources());
    BOOST_TEST(work.GetCollectObject(0) == civ::STONE_PILES);
    const MapPoint stonePt = world.MakeMapPoint(Position(shopPos()) + Position(3, 0));
    world.DestroyNO(stonePt, false);
    world.SetNO(stonePt, new noGranite(GraniteType::One, 2)); // 3 Steine
    placeDeposit(Position(2, 2), TIN_DEPOSIT, 1);             // 2 Einheiten
    // Beide Quellen kennt auch die KI
    const civai::EconomyGraph graph(world);
    BOOST_TEST(graph.HasSeveralSources(SHOP));
    BOOST_TEST((graph.GetRecipes()[graph.GetRecipesOf(SHOP)[0]].source.kind == civai::SourceKind::StonePiles));
    const unsigned numStones = countInHQ(GoodType::Stones);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Stones) == numStones + 3u && countInHQ(TIN_ORE) == 2u);
    // Der Haufen ist ganz abgebaut, das Gebäude meldet sich ohne Rohstoffe
    BOOST_TEST(!world.GetSpecObj<noGranite>(stonePt));
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(GoodType::Stones) == numStones + 3u);
    BOOST_TEST(shop.HasWorker());
}

BOOST_AUTO_TEST_CASE(ManyRecipesInOneBuilding)
{
    // Mehr als 20 Gruppen (Nutzer 2026-12-29), auch mit verschiedenen Quellen: Jede hat ihr Bit (RecipeMask)
    std::string wares, recipes;
    for(unsigned i = 0; i < 70; ++i)
    {
        const std::string number = std::to_string(i);
        wares += "rttr:AddWare{ name = \"Ore" + number + "\", look = \"Stones\", transport = \"Stones\" }\n";
        wares += "rttr:AddMapObject{ name = \"Deposit" + number + "\", sizes = 8, look = \"Granite1\" }\n";
        recipes += "{ object = \"Deposit" + number + "\", outputs = { \"Ore" + number + "\" } }, ";
    }
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(
      wares + shopLua("Shop", "size = \"small\", collect = { radius = 5 }, recipes = { " + recipes + "}"), desc));
    BOOST_TEST(civ::Content(desc).GetProducts(SHOP)->recipes.size() == 70u);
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

// ---- F-203 "Saatgut und Unerreichbares" (Nutzer, 2026-12-24)

namespace {
/// Eine Farm wie im Spiel: Jede Pflanze gibt ihr Saatgut zurück, 6 je Pflanze passen in das Gebäude
const std::string seedFarmLua = shopLua("GrainFarm", R"(size = "small", plant = { radius = 3 }, recipes = {
    { object = "RyeField", inputs = { "RyeSeed" }, outputs = { "Rye", { "RyeSeed", amount = 1.5 } } },
    { object = "OatField", inputs = { "OatSeed" }, outputs = { "Oat", { "OatSeed", amount = 1.5 } } } })");

unsigned getNumSeeds(const nobUsual& farm)
{
    unsigned result = 0;
    for(unsigned i = 0; i < BLD_WORK_DESC[SHOP].inputs.size(); ++i)
        result += farm.GetNumWares(i) + farm.GetNumOrderedWares(i);
    return result;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(OwnSeedDoesNotKeepTheFarmRunning, SeveralSourcesFixture)
{
    init(seedFarmLua);
    BOOST_TEST(civ::getBuildingProducts(world, SHOP).IsOwnSeed(0, RYE_SEED));
    BOOST_TEST(!civ::getBuildingProducts(world, SHOP).IsOwnSeed(0, RYE));
    BOOST_TEST(!civ::getBuildingProducts(world, SHOP).IsOwnSeed(1, RYE_SEED));
    add(RYE_SEED, 6);
    add(OAT_SEED, 6);
    const nobUsual& farm = placeShop();
    civ::updateDistribution(world, 0);
    BOOST_TEST(!farm.IsProductionStopped());
    // Der Spieler hält Roggen an: Die Farm baut nur noch Hafer an, obwohl die Roggensaat selbst nicht im Überschuss ist
    setPaused(RYE, true);
    BOOST_TEST(!world.GetPlayer(0).GetWareDistribution().IsUnwanted(RYE_SEED));
    BOOST_TEST(!civ::isRecipeWanted(world, farm, 0));
    BOOST_TEST(civ::isRecipeWanted(world, farm, 1));
    BOOST_TEST(!farm.IsProductionStopped());
    RTTR_EXEC_TILL(20000, countInHQ(OAT) >= 2u);
    BOOST_TEST(countDeposits(RYE_FIELD) == 0u);
    BOOST_TEST(countInHQ(RYE) == 0u);
    // Beides angehalten: Die Farm steht
    setPaused(OAT, true);
    BOOST_TEST(farm.IsProductionStopped());
    BOOST_TEST(farm.IsPausedByDistribution());
    const unsigned oat = inInventory(OAT);
    RTTR_SKIP_GFS(6000);
    BOOST_TEST(inInventory(OAT) <= oat + 1u); // eine Ernte war schon unterwegs
    // Bestelltes Saatgut: Die Farm baut die Pflanze dafür an
    this->ChangeWareOrders(RYE_SEED, 2);
    BOOST_TEST(civ::isRecipeWanted(world, farm, 0));
    BOOST_TEST(!farm.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(SurplusStopsTheFarm, SeveralSourcesFixture)
{
    // Von allein: Roggen und Hafer sind Überschuss, vom Saatgut ist kaum etwas da
    init(seedFarmLua);
    add(RYE_SEED, 2);
    add(OAT_SEED, 2);
    const nobUsual& farm = placeShop();
    add(RYE, civ::MIN_STOCK + 1);
    civ::updateDistribution(world, 0);
    BOOST_TEST(!farm.IsProductionStopped());
    add(OAT, civ::MIN_STOCK + 1);
    civ::updateDistribution(world, 0);
    BOOST_TEST(!world.GetPlayer(0).GetWareDistribution().IsUnwanted(RYE_SEED));
    BOOST_TEST(farm.IsProductionStopped());
}

BOOST_FIXTURE_TEST_CASE(FarmAsksOnlyForSeedItCanGet, SeveralSourcesFixture)
{
    // Der Spieler hat nur Roggensaat. Hafer gibt es bei ihm nicht: kein Saatgut, keine Pflanze im Umkreis
    init(seedFarmLua);
    add(RYE_SEED, 1);
    nobUsual& farm = placeShop();
    civ::updateDistribution(world, 0);
    BOOST_TEST(farm.HasSourceForRecipe(0));
    BOOST_TEST(!farm.HasSourceForRecipe(1));
    BOOST_TEST(farm.IsInputNeeded(0));
    BOOST_TEST(!farm.IsInputNeeded(1));
    BOOST_TEST(!farm.CanTakeInput(1, OAT_SEED));
    // Hafer ist für ihn nicht möglich: kein Wert, die Farm kann ihn hier nicht herstellen
    const civ::WareDistribution& distribution = world.GetPlayer(0).GetWareDistribution();
    BOOST_TEST((distribution.GetState(OAT) == civ::WareDistState::NotPossible));
    BOOST_TEST((distribution.GetState(RYE) == civ::WareDistState::Valued));
    BOOST_TEST((distribution.GetState(TIN_ORE) == civ::WareDistState::NoBuilding));
    // Es werden 6 Saatgut angefragt, nicht 6 je Pflanze
    const auto countAsked = [&]() {
        unsigned asked = 0;
        for(const OpenDemand& demand : takeEconomySnapshot(world.GetPlayer(0)).openDemand)
        {
            if(helpers::contains(demand.wares, RYE_SEED) || helpers::contains(demand.wares, OAT_SEED))
                asked += demand.amount;
        }
        return asked;
    };
    BOOST_TEST(countAsked() == 6u - getNumSeeds(farm));
    // Wilder Hafer im Umkreis: Er kann ihn ernten und bekommt so Saatgut
    placeDeposit(Position(2, 0), OAT_FIELD, 0);
    civ::updateDistribution(world, 0);
    BOOST_TEST(farm.HasSourceForRecipe(1));
    BOOST_TEST(farm.IsInputNeeded(1));
    BOOST_TEST((distribution.GetState(OAT) == civ::WareDistState::Valued));
    BOOST_TEST(countAsked() == 6u - getNumSeeds(farm));
}

BOOST_FIXTURE_TEST_CASE(AINeedsSeedOfEachPlant, SeveralSourcesFixture)
{
    // Die Farm baut seit 5 Minuten Roggen an. Hafersaat gibt es nicht, also hat sie auch keine verbraucht: Ein leeres
    // Lager reicht trotzdem nicht. Vorher baute die KI Farmen für Hafer, auf denen nie Hafer wuchs
    init(seedFarmLua);
    add(RYE_SEED, 60);
    placeShop();
    RTTR_SKIP_GFS(6000);
    BOOST_TEST_REQUIRE(inInventory(RYE) > 0u);
    world.InitAfterLoad();
    const auto ai = AIFactory::Create(AI::Info(AI::Type::Default, AI::Level::Hard), 0, world);
    for(unsigned gf = 0; gf < 15; ++gf)
    {
        em.ExecuteNextGF();
        ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
    }
    auto& aijh = static_cast<AIJH::AIPlayerJH&>(*ai);
    BOOST_TEST_REQUIRE(aijh.GetEconomyPlanner());
    civai::EconomyPlanner& planner = *aijh.GetEconomyPlanner();
    planner.Step();
    const civai::EconomyGraph& graph = aijh.GetCivAI()->GetGraph();
    BOOST_TEST(!planner.NeedsPlantsToStart(*graph.FindPlanRecipe(civai::PlanType(SHOP, 0))));
    BOOST_TEST(planner.NeedsPlantsToStart(*graph.FindPlanRecipe(civai::PlanType(SHOP, 1))));
}

BOOST_FIXTURE_TEST_CASE(SeedsOfAllPlantsShareTheSpace, SeveralSourcesFixture)
{
    // Zusammen höchstens 6 Saatgut im Gebäude und unterwegs. Mit jeder Ernte kommt Saatgut zurück, der Vorrat füllt
    // sich also mit dem der Pflanze, die sie anbaut
    init(seedFarmLua);
    add(RYE_SEED, 20);
    add(OAT_SEED, 20);
    const nobUsual& farm = placeShop();
    const auto setNeeds = [&](const unsigned rye, const unsigned oat) {
        for(const auto& [good, scarcity] : {std::make_pair(RYE, rye), std::make_pair(OAT, oat)})
        {
            civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
            setting.autoValue = false;
            setting.manualScarcity = static_cast<uint16_t>(scarcity);
            setting.autoPause = false;
            BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
        }
        civ::updateDistribution(world, 0);
    };
    const auto run = [&](const unsigned gfs, const auto& check) {
        for(unsigned gf = 0; gf < gfs; ++gf)
        {
            em.ExecuteNextGF();
            civ::runDistributions(world, em.GetCurrentGF());
            check();
        }
    };
    setNeeds(1200, 1000);
    BOOST_TEST(farm.GetNumMissingSeeds() <= 6u);
    unsigned most = 0;
    run(8000, [&] { most = std::max(most, getNumSeeds(farm)); });
    BOOST_TEST(most == 6u);
    BOOST_TEST(countDeposits(RYE_FIELD) > 0u);
    BOOST_TEST(countDeposits(OAT_FIELD) == 0u);
    BOOST_TEST(farm.CountSeeds()[0] > 0u);

    // Die Wirtschaft braucht jetzt Hafer viel dringender, Roggen aber auch noch. Der Vorrat ist voll mit Roggen: Sie
    // holt trotzdem Hafer und sät ihn
    setNeeds(1000, 3000);
    run(4000, [] {});
    BOOST_TEST(countDeposits(OAT_FIELD) > 0u);
}

BOOST_FIXTURE_TEST_CASE(CollectorStopsWithOnlySurplusInReach, SeveralSourcesFixture)
{
    // Im Umkreis liegt nur Kupfer. Kupfererz ist Überschuss, Zinnerz fehlt: Er hält an, denn Zinn holt er hier nie
    init(collectorLua);
    placeDeposit(Position(2, 0), COPPER_DEPOSIT, 7);
    add(COPPER_ORE, civ::MIN_STOCK + 1);
    const nobUsual& collector = placeShop();
    civ::updateDistribution(world, 0);
    const civ::WareDistribution& distribution = world.GetPlayer(0).GetWareDistribution();
    BOOST_TEST(!distribution.IsUnwanted(TIN_ORE));
    BOOST_TEST((distribution.GetState(TIN_ORE) == civ::WareDistState::NotPossible));
    BOOST_TEST(collector.IsProductionStopped());
    BOOST_TEST(collector.IsPausedByDistribution());
    // Kupfer ist kein Überschuss mehr: Er arbeitet weiter
    BOOST_TEST_REQUIRE(hq().TakeWares(COPPER_ORE, 10, WareUse::Research) == 10u);
    civ::updateDistribution(world, 0);
    BOOST_TEST(!collector.IsProductionStopped());
    RTTR_EXEC_TILL(8000, countInHQ(COPPER_ORE) == civ::MIN_STOCK + 1u - 10u + 1u);
    BOOST_TEST(collector.GetWorkTotals().GetProductivity() > 50u);
    placeDeposit(Position(0, 3), COPPER_DEPOSIT, 7);
    placeDeposit(Position(-2, 0), COPPER_DEPOSIT, 7);
    // Lange angehalten: Die Anzeige bleibt nicht auf dem letzten Wert stehen (ResinTapper mit 100 %, Nutzer 2026-12-28)
    // Den Verbrauch für die Forschung zählt die Verteilung noch 10 Minuten lang, danach hält sie ihn an
    add(COPPER_ORE, 200);
    for(unsigned i = 0; i < 30; ++i)
    {
        RTTR_SKIP_GFS(1000);
        civ::updateDistribution(world, 0);
    }
    BOOST_TEST(collector.IsPausedByDistribution());
    BOOST_TEST(collector.GetWorkTotals().targetGFs == 0u);
    BOOST_TEST(collector.GetProductivity() == 0u);
}

BOOST_FIXTURE_TEST_CASE(EmptyCollectorTellsThePlayer, SeveralSourcesFixture)
{
    // Kein Kupfer und kein Zinn mehr im Umkreis: genau eine Nachricht, auch ohne dass der Arbeiter losgeht
    init(collectorLua);
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    const MapPoint copper = placeDeposit(Position(2, 0), COPPER_DEPOSIT, 0);
    const nobUsual& collector = placeShop();
    postbox.Clear();
    civ::updateDistribution(world, 0);
    BOOST_TEST(collector.HasAnySourceHere());
    BOOST_TEST(postbox.GetNumMsgs() == 0u);
    world.DestroyNO(copper);
    civ::updateDistribution(world, 0);
    civ::updateDistribution(world, 0);
    BOOST_TEST(!collector.HasAnySourceHere());
    BOOST_TEST(!collector.IsProductionStopped());
    BOOST_TEST(postbox.GetNumMsgs() == 1u);
}

BOOST_FIXTURE_TEST_CASE(SourcesAreSaved, SeveralSourcesFixture)
{
    init(collectorLua);
    placeDeposit(Position(2, 0), COPPER_DEPOSIT, 7);
    placeShop();
    civ::updateDistribution(world, 0);
    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);
    const nobUsual& loaded = *world.GetSpecObj<nobUsual>(shopPos());
    BOOST_TEST(loaded.HasSourceForRecipe(0));
    BOOST_TEST(!loaded.HasSourceForRecipe(1));
    BOOST_TEST((world.GetPlayer(0).GetWareDistribution().GetState(TIN_ORE) == civ::WareDistState::NotPossible));
}

BOOST_FIXTURE_TEST_CASE(WindowShowsTheNeedAsAFactor, SeveralSourcesFixture)
{
    // Das Fenster „Ware distribution“ zeigt den Bedarf als Faktor. Waren, die der Spieler mit seinen Gebäuden an keinem
    // Platz bekommt, haben keinen. Fehlt ihm nur das Gebäude, steht der Bedarf da
    init(collectorLua);
    placeDeposit(Position(2, 0), COPPER_DEPOSIT, 7);
    placeShop();
    civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(COPPER_ORE);
    setting.autoValue = false;
    setting.manualScarcity = 4000;
    this->SetWareDistribution({{COPPER_ORE, setting}});
    uiHelper::initGUITests();
    const GameWorldViewer gwv(0, world);
    // Text des Balkens und des Knopfs zum Anhalten in der Zeile der Ware
    using RowTexts = std::pair<std::string, std::string>;
    const auto findRow = [&](const GoodType good) -> RowTexts {
        iwWareDistribution window(gwv, *this);
        window.SetFilter(iwWareDistribution::Filter::All);
        BOOST_TEST(helpers::contains(window.GetShownWares(), good));
        const iwWareDistribution::RowTexts texts = window.GetRowTexts(good);
        // Sonst gälte das Fenster in den Einstellungen als offen, und das nächste Spiel öffnete es wieder
        window.Close();
        return {texts.need, texts.state};
    };
    BOOST_TEST((findRow(COPPER_ORE) == RowTexts("x4.0", "A: running")));
    BOOST_TEST((findRow(TIN_ORE) == RowTexts("-", "not here")));
    BOOST_TEST((findRow(GoodType::Coal) == RowTexts("x0.10", "no building")));
    // Wieder automatisch: Nach dem Erz fragt niemand
    setting.autoValue = true;
    this->SetWareDistribution({{COPPER_ORE, setting}});
    BOOST_TEST((findRow(COPPER_ORE) == RowTexts("x0.10", "A: running")));
    // Der Tooltip von „Needed“ nennt, wofür die Ware fehlt: 500 Kupfererz verplant, der Sammler bringt nur wenig
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {COPPER_ORE};
    planned[0].amount = 500;
    this->SetPlannedDemand(planned);
    iwWareDistribution window(gwv, *this);
    const std::string tooltip = window.GetNeedTooltip(COPPER_ORE);
    BOOST_TEST(tooltip.find(civ::getWareTitle(COPPER_ORE) + " x") == 0u);
    BOOST_TEST(tooltip.find("set the need yourself") != std::string::npos);
    window.Close();
}

// ---- Grundlagen der Werte: Prognose und Arbeitszeit der zusammengelegten Gebäude (F-204)

BOOST_FIXTURE_TEST_CASE(ForecastCountsWhatThePlaceOffers, SeveralSourcesFixture)
{
    // Ein fertiger Sammler und eine Baustelle, beide an einem Platz mit Kupfer und ohne Zinn: Die Prognose zählt
    // kommendes Kupfererz und kein Zinnerz
    init(collectorLua);
    placeDeposit(Position(2, 0), COPPER_DEPOSIT, 7);
    placeShop();
    civ::updateDistribution(world, 0);
    const auto compute = [&](const civ::EconomyForecast::Extra& extra = {}) {
        civ::EconomyForecast forecast(world.GetDistributionData().graph);
        forecast.Compute(world.GetPlayer(0), em.GetCurrentGF(), takeEconomySnapshot(world.GetPlayer(0)), extra);
        return forecast;
    };
    const civ::EconomyForecast one = compute();
    BOOST_TEST(one.GetWare(COPPER_ORE).production > 0);
    BOOST_TEST(one.GetWare(TIN_ORE).production == 0);
    const MapPoint sitePos = world.MakeMapPoint(Position(shopPos()) + Position(0, 3));
    world.SetBuildingSite(SHOP, sitePos, 0);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(sitePos));
    const civ::EconomyForecast two = compute();
    BOOST_TEST(two.GetWare(COPPER_ORE).production > one.GetWare(COPPER_ORE).production);
    BOOST_TEST(two.GetWare(TIN_ORE).production == 0);
    // Bei einem Menschen zählt die Baustelle nur mit der Zeit, in der sie voraussichtlich fertig ist (Nutzer,
    // 2026-12-25): die Hälfte, denn der Bau dauert üblicherweise 5 der 10 Minuten
    BOOST_TEST_REQUIRE(world.GetPlayer(0).GetUsualBuildTime() == 5u * EconomyStatistics::GetGFsPerMinute());
    const civ::EconomyForecast human = compute(civ::getForecastExtra(world.GetPlayer(0)));
    BOOST_TEST(human.GetWare(COPPER_ORE).production
               == (one.GetWare(COPPER_ORE).production + two.GetWare(COPPER_ORE).production) / 2);
    BOOST_TEST(human.GetWare(TIN_ORE).production == 0);
}

BOOST_FIXTURE_TEST_CASE(WorkTimeOfSeveralSourcesIsMeasured, SeveralSourcesFixture)
{
    // Der Grundwert rechnet mit der Zeit, die der Sammler wirklich je Stück braucht (mit Wegen), auch wenn er mehrere
    // Vorkommen holt
    init(collectorLua);
    const auto placeDeposits = [this] {
        for(const Position offset : {Position(2, 0), Position(-2, 0), Position(0, 3), Position(3, 2)})
            placeDeposit(offset, COPPER_DEPOSIT, 7);
        placeDeposit(Position(-3, 2), TIN_DEPOSIT, 7);
    };
    const auto run = [this](const unsigned gfs) {
        for(unsigned gf = 0; gf < gfs; ++gf)
        {
            em.ExecuteNextGF();
            civ::runDistributions(world, em.GetCurrentGF());
        }
    };
    placeDeposits();
    placeShop();
    // Bestellt: Er sammelt weiter, auch wenn schon viel da ist
    this->ChangeWareOrders(COPPER_ORE, 200);
    this->ChangeWareOrders(TIN_ORE, 200);
    // Was er in der Anlaufzeit tut, zählt in den Preisen nicht. Danach liegen wieder volle Vorkommen da
    run(civ::START_UP_MINUTES * EconomyStatistics::GetGFsPerMinute());
    placeDeposits();
    run(6000);
    const GamePlayer& player = world.GetPlayer(0);
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const unsigned gf = em.GetCurrentGF();
    civ::EconomyForecast forecast(world.GetDistributionData().graph);
    forecast.Compute(player, gf, takeEconomySnapshot(player), {});
    const unsigned copper = stats.GetProducedBy(SHOP, COPPER_ORE, civ::BALANCE_MINUTES, gf);
    const unsigned tin = stats.GetProducedBy(SHOP, TIN_ORE, civ::BALANCE_MINUTES, gf);
    BOOST_TEST_REQUIRE(copper >= 3u);
    BOOST_TEST_REQUIRE(tin >= 1u);
    // 1 Schritt je Stück, Ausbeute 1: so viele Schritte, wie er Stücke brachte
    BOOST_TEST(forecast.GetMadeSteps(SHOP, 100) == static_cast<civ::Amount>(copper + tin) * civ::AMOUNT_UNIT);
    // Zu wenig Arbeit: noch keine Messung, hier reicht sie. Der Grundwert folgt der Zeit, die seit der
    // Anlaufzeit gemessen ist
    const civ::TypeWork measured = civ::measureWork(player)[SHOP];
    BOOST_TEST_REQUIRE(measured.IsMeasured());
    const unsigned pieces = measured.GetMade(COPPER_ORE) + measured.GetMade(TIN_ORE);
    BOOST_TEST_REQUIRE(pieces >= 3u);
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    const civ::Worth work = worths.GetPriceParts(COPPER_ORE).work;
    const civ::Worth perPiece = static_cast<civ::Worth>(measured.workedGFs) * civ::WORTH_UNIT
                                / (static_cast<civ::Worth>(EconomyStatistics::GetGFsPerMinute()) * pieces);
    // Dazu kommt die Zeit, in der er Waren holt und Pause macht, und die Arbeit seiner Träger
    const civ::Worth expected = perPiece * static_cast<civ::Worth>(worths.GetCosts().GetLabour(SHOP)) / 1000;
    BOOST_TEST(work >= expected * 9 / 10);
    BOOST_TEST(work <= expected * 11 / 10);
}

// Wachstum nach Klima (T9, Nutzer 2026-12-26, claude/konzept-2026-12-26-pflanzenwachstum.md)
BOOST_AUTO_TEST_SUITE(CivPlantGrowthSuite)

namespace {
const std::string growthLua = shopLua("GrainFarm", R"(size = "small", plant = { radius = 3 }, recipes = {
    { object = "RyeField", inputs = { "RyeSeed" }, outputs = { "Rye", "RyeSeed" } },
    { object = "OatField", inputs = { "OatSeed" }, outputs = { "Oat", "OatSeed" } } })")
                              + "rttr:SetPlantGrowth{ minYield = 0.5, bestFields = 8 }\n";

/// Roggen wächst so gut, wie es warm ist: bei Temperatur 100 mit 100 %, bei 75, 60, 50 und 25 mit diesem Prozentsatz,
/// unter 10 gar nicht. Hafer wächst überall mit 100 %, wo er darf (Temperatur ab 10)
struct GrowthFixture : public WorldWithGCExecution<1, 40, 40>
{
    using TemperatureAt = std::function<unsigned(MapPoint)>;

    void init(const TemperatureAt& temperatureAt, const std::string& lua = growthLua)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + lua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        auto& rules = world.GetDescriptionWriteable().mapGen.resources;
        rules.clear();
        for(const std::string& object : {std::string("RyeField"), std::string("OatField")})
        {
            MapResourceDesc rule;
            rule.object = object;
            rule.terrain = toFlag(MapGenTerrain::Land);
            rule.climate.temperature = MapGenRange{10, 100};
            if(object == "RyeField")
                rule.factor.temperature = Curve({{0, 0}, {100, 1000}});
            rules.push_back(rule);
        }
        civ::startGame(world);
        setClimate(temperatureAt);
        civ::updateDistribution(world, 0);
    }
    void setClimate(const TemperatureAt& temperatureAt)
    {
        libsiedler2::ArchivItem_Map map;
        auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
        header->setWidth(world.GetWidth());
        header->setHeight(world.GetHeight());
        map.init(std::move(header));
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            map.setMapDataAt(libsiedler2::MapLayer::Unknown7, pt.x, pt.y,
                             static_cast<uint8_t>(civ::CLIMATE_MARKER | temperatureAt(pt)));
            map.setMapDataAt(libsiedler2::MapLayer::Unknown9, pt.x, pt.y, 50);
            map.setMapDataAt(libsiedler2::MapLayer::Unknown10, pt.x, pt.y, 0);
        }
        auto climate = std::make_unique<civ::ClimateMap>();
        climate->Init(world, &map);
        world.SetClimate(std::move(climate));
        BOOST_TEST_REQUIRE(world.GetClimate().HasClimate());
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    void add(GoodType good, unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    unsigned growthAt(MapPoint pt, unsigned objIdx = RYE_FIELD)
    {
        return nofCustomPlanter::GetGrowthAt(world, pt, objIdx);
    }
    /// Farm A östlich des HQs, Farm B westlich
    MapPoint posA() { return world.MakeMapPoint(hqPos + Position(6, 1)); }
    MapPoint posB() { return world.MakeMapPoint(hqPos + Position(-6, 1)); }
    /// Bei Farm A 100 %, bei Farm B temperatureB
    TemperatureAt twoHalves(unsigned temperatureB)
    {
        return [this, temperatureB](const MapPoint pt) { return pt.x >= hqPos.x ? 100u : temperatureB; };
    }
    nobUsual& placeFarm(MapPoint pos)
    {
        BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return *world.GetSpecObj<nobUsual>(pos);
    }
    /// Der Spieler hält die Ware an: Sie wird nicht gebraucht
    void setPaused(GoodType good)
    {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = true;
        this->SetWareDistribution({{good, setting}});
        civ::updateDistribution(world, 0);
    }
    std::vector<MapPoint> findFields(MapPoint pos, unsigned objIdx = RYE_FIELD)
    {
        std::vector<MapPoint> result;
        for(const MapPoint pt : world.GetPointsInRadius(pos, 3))
        {
            const auto* deposit = world.GetSpecObj<noDeposit>(pt);
            if(deposit && deposit->GetObjectIdx() == objIdx)
                result.push_back(pt);
        }
        return result;
    }
    /// Jeder Knoten im Umkreis der Farm außer diesen ist belegt: ein Lehmvorkommen aus Kupfer
    void blockAllBut(MapPoint pos, const std::vector<MapPoint>& free)
    {
        for(const MapPoint pt : world.GetPointsInRadius(pos, 3))
        {
            if(helpers::contains(free, pt) || !nofCustomPlanter::IsFreeForPlants(world, pt))
                continue;
            world.DestroyNO(pt, false);
            world.SetNO(pt, new noDeposit(pt, COPPER_DEPOSIT, 0));
        }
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
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(SettingsFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua("rttr:SetPlantGrowth{ minYield = 0.4, bestFields = 5 }", desc));
    BOOST_TEST_REQUIRE(desc.plantGrowth.has_value());
    const civ::Content content(desc);
    BOOST_TEST(content.GetNumBestFields() == 5u);
    BOOST_TEST(content.GetHarvestPercent(100, false) == 100u);
    BOOST_TEST(content.GetHarvestPercent(50, false) == 70u);
    // Ohne die Zeile ändert das Klima nur die Zeit
    const civ::Content standard{WorldDescription()};
    BOOST_TEST(standard.GetNumBestFields() == 8u);
    BOOST_TEST(standard.GetHarvestPercent(1, false) == 100u);
    for(const std::string invalid :
        {"rttr:SetPlantGrowth{ minYield = 1.1 }", "rttr:SetPlantGrowth{ minYield = -0.1 }",
         "rttr:SetPlantGrowth{ bestFields = 0 }", "rttr:SetPlantGrowth{ bestFields = 101 }",
         "rttr:SetPlantGrowth{ unknown = 1 }", "rttr:SetPlantGrowth{ }\nrttr:SetPlantGrowth{ }"})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
}

BOOST_AUTO_TEST_CASE(GrowthFollowsTheRulesOfTheMap)
{
    // Corn aus dem Konzept: Temperatur 50 (0,67) und Feuchtigkeit 70 (1) sind 67 %, Temperatur 30 (0,33) und
    // Feuchtigkeit 85 (0,75) sind 25 %
    MapResourceDesc rule;
    rule.terrain = toFlag(MapGenTerrain::Land);
    rule.factor.temperature = Curve({{10, 0}, {30, 330}, {50, 670}, {70, 1000}});
    rule.factor.humidity = Curve({{70, 1000}, {85, 750}});
    BOOST_TEST(std::lround(rule.factor.get(50, 70, 0) * 100) == 67);
    BOOST_TEST(std::lround(rule.factor.get(30, 85, 0) * 100) == 25);
    BOOST_TEST(std::lround(rule.factor.get(80, 60, 0) * 100) == 100);
}

BOOST_FIXTURE_TEST_CASE(GrowthOfANode, GrowthFixture)
{
    // Jede Spalte mit einer anderen Temperatur
    const std::vector<unsigned> temperatures{100, 75, 60, 50, 25, 5};
    init([&](const MapPoint pt) { return temperatures[pt.x % temperatures.size()]; });
    for(unsigned x = 0; x < temperatures.size(); ++x)
    {
        const MapPoint pt(x, 3);
        const unsigned expected = temperatures[x] < 10 ? 0u : temperatures[x];
        BOOST_TEST_INFO(temperatures[x]);
        BOOST_TEST(growthAt(pt) == expected);
        BOOST_TEST(growthAt(pt) == expected); // aus dem Zwischenspeicher
        BOOST_TEST(growthAt(pt, OAT_FIELD) == (expected ? 100u : 0u));
        BOOST_TEST(nofCustomPlanter::GrowsNaturallyAt(world, pt, RYE_FIELD) == (expected > 0));
    }
    // Karte ohne Klima (nicht erzeugt): überall 100 %
    world.SetClimate(nullptr);
    for(unsigned x = 0; x < temperatures.size(); ++x)
        BOOST_TEST(growthAt(MapPoint(x, 3)) == 100u);
}

BOOST_FIXTURE_TEST_CASE(FieldTakesLongerAndBringsLess, GrowthFixture)
{
    // Überall 25 %: Roggen braucht 400 statt 100 GF und bringt 63 % der Ernte. Das Saatgut kommt voll zurück
    init([](MapPoint) { return 25u; });
    const civ::Content& content = civ::getActiveContent();
    BOOST_TEST(content.GetHarvestPercent(100, false) == 100u);
    BOOST_TEST(content.GetHarvestPercent(50, false) == 75u);
    BOOST_TEST(content.GetHarvestPercent(25, false) == 63u);
    setPaused(OAT);
    add(RYE_SEED, 1);
    const nobUsual& farm = placeFarm(posA());
    RTTR_EXEC_TILL(4000, !findFields(posA()).empty());
    const MapPoint fieldPt = findFields(posA()).front();
    const auto& field = *world.GetSpecObj<noDeposit>(fieldPt);
    BOOST_TEST(field.IsPlanted());
    BOOST_TEST(!field.IsFertilized());
    RTTR_SKIP_GFS(395);
    BOOST_TEST(field.IsGrowing());
    RTTR_SKIP_GFS(10);
    BOOST_TEST(!field.IsGrowing());
    // Nach 8 Ernten: 8 × 63 % = 5,04 Roggen, und das eine Saatgut ist noch da
    unsigned numHarvests = 0;
    bool hadField = true;
    for(unsigned gf = 0; gf < 30000 && numHarvests < 8u; ++gf)
    {
        em.ExecuteNextGF();
        const bool hasField = !findFields(posA()).empty();
        numHarvests += hadField && !hasField;
        hadField = hasField;
    }
    BOOST_TEST_REQUIRE(numHarvests == 8u);
    RTTR_SKIP_GFS(300);
    BOOST_TEST(world.GetPlayer(0).GetInventory()[RYE] == 5u);
    BOOST_TEST(world.GetPlayer(0).GetInventory()[RYE_SEED] + findFields(posA()).size() == 1u);
    BOOST_TEST(farm.GetPlantGrowth(0) == 25u);
    BOOST_TEST(farm.GetPlantGrowth(1) == 100u);
    BOOST_TEST(civ::getHarvestAt(farm, 0) == 63u);
}

BOOST_FIXTURE_TEST_CASE(FarmSowsWhereAStepBringsMost, GrowthFixture)
{
    // Zwei freie Knoten: nah am Haus mit 50 %, 3 Knoten weiter weg mit farGrowth. Ein Arbeitsschritt dauert wie im
    // Spiel 1080 GF, der Weg hin und zurück 40 GF je Knoten (und 40 GF zwischen Haus und Fahne). Bei 75 % lohnt sich
    // der ferne
    unsigned farGrowth = 75;
    MapPoint nearPt, farPt;
    const std::string slowLua =
      R"(rttr:AddWorkshop{ name = "GrainFarm", cost = { Boards = 2 }, look = "Quarry", worker = { look = "Planer" },
    workTime = 120, waitTime = 960, size = "small", plant = { radius = 3 }, recipes = {
    { object = "RyeField", inputs = { "RyeSeed" }, outputs = { "Rye" } },
    { object = "OatField", inputs = { "OatSeed" }, outputs = { "Oat" } } } }
rttr:SetPlantGrowth{ minYield = 0.5, bestFields = 8 })";
    init([](MapPoint) { return 100u; }, slowLua);
    setPaused(OAT);
    add(RYE_SEED, 1);
    placeFarm(posA());
    for(const MapPoint pt : world.GetPointsInRadius(posA(), 3))
    {
        if(!nofCustomPlanter::IsFreeForPlants(world, pt))
            continue;
        const unsigned distance = world.CalcDistance(pt, posA());
        if(distance <= 2u && !nearPt.isValid())
            nearPt = pt;
        if(distance == 3u)
            farPt = pt;
    }
    BOOST_TEST_REQUIRE((nearPt.isValid() && farPt.isValid()));
    const unsigned nearDistance = world.CalcDistance(nearPt, posA());
    blockAllBut(posA(), {nearPt, farPt});
    const auto climateWithFar = [&](const MapPoint pt) { return pt == farPt ? farGrowth : 50u; };
    // Ernte ÷ Zeit, wie die Farm rechnet
    const auto worth = [&](unsigned growth, unsigned distance) {
        return civ::getActiveContent().GetHarvestPercent(growth, false) / (1080. + 40. * (distance + 1u));
    };
    BOOST_TEST_REQUIRE(worth(75, 3) > worth(50, nearDistance));
    setClimate(climateWithFar);
    RTTR_EXEC_TILL(8000, !findFields(posA()).empty());
    BOOST_TEST((findFields(posA()).front() == farPt));
    // Gleich gut: Der nahe Knoten gewinnt
    farGrowth = 50;
    world.DestroyNO(farPt);
    setClimate(climateWithFar);
    add(RYE_SEED, 1);
    BOOST_TEST_REQUIRE(worth(50, 3) < worth(50, nearDistance));
    RTTR_EXEC_TILL(8000, !findFields(posA()).empty());
    BOOST_TEST((findFields(posA()).front() == nearPt));
}

BOOST_FIXTURE_TEST_CASE(OnlyTheBestNodesCount, GrowthFixture)
{
    // Farm X hat viele Knoten mit 100 % und die meisten mit 0 %, Farm Y überall 50 %: X zählt 100, Y 50. Fehlen gute
    // Knoten, zählen sie 0: 4 Knoten mit 100 % und sonst nichts sind 4 ÷ 8 = 50 %
    init([](MapPoint) { return 50u; });
    placeFarm(posA());
    std::vector<MapPoint> nodes;
    for(const MapPoint pt : world.GetPointsInRadius(posA(), 3))
    {
        if(nofCustomPlanter::IsFreeForPlants(world, pt))
            nodes.push_back(pt);
    }
    BOOST_TEST_REQUIRE(nodes.size() > 12u);
    using Growth = std::vector<uint8_t>;
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{50, 100}));
    const auto setBest = [&](unsigned numBest) {
        setClimate([&](const MapPoint pt) {
            return std::find(nodes.begin(), nodes.begin() + numBest, pt) != nodes.begin() + numBest ? 100u : 5u;
        });
    };
    setBest(8);
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{100, 100}));
    setBest(4);
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{50, 50}));
    // Ein einziger brauchbarer Knoten genügt nicht mehr: ein Achtel, aufgerundet
    setBest(1);
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{13, 13}));
    // Ein Feld der Farm zählt weiter, ein wildes Vorkommen belegt den Knoten
    world.SetNO(nodes[0], noDeposit::CreatePlanted(nodes[0], RYE_FIELD), true);
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{13, 13}));
    world.DestroyNO(nodes[0]);
    world.SetNO(nodes[0], new noDeposit(nodes[0], COPPER_DEPOSIT, 0));
    BOOST_TEST((civ::findPlantGrowthAt(world, SHOP, posA(), true) == Growth{0, 0}));
    // Andere Gebäude: leer
    BOOST_TEST(civ::findPlantGrowthAt(world, BuildingType::Brewery, posA(), true).empty());
}

BOOST_FIXTURE_TEST_CASE(FarmSowsWhatTheEconomyNeeds, GrowthFixture)
{
    // Nutzer 2027-01-01: „Es sollte das gewählt werden, was am meisten für die Wirtschaft bringt unter Berücksichtigung
    // des Klimas. Das gilt auch für Pflanzenfarmen.“ Roggen wächst bei Farm A zu 100, bei Farm B zu 25 %, Hafer bei
    // beiden zu 100 %
    init(twoHalves(25));
    nobUsual& farmA = placeFarm(posA());
    nobUsual& farmB = placeFarm(posB());
    RTTR_EXEC_TILL(4000, farmA.HasWorker() && farmB.HasWorker());
    add(RYE_SEED, 1);
    add(OAT_SEED, 1);
    /// Der Spieler legt fest, wie sehr beide fehlen
    const auto setNeeds = [&](const unsigned rye, const unsigned oat) {
        for(const auto& [good, scarcity] : {std::make_pair(RYE, rye), std::make_pair(OAT, oat)})
        {
            civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
            setting.autoValue = false;
            setting.manualScarcity = static_cast<uint16_t>(scarcity);
            BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
        }
        civ::updateDistribution(world, 0);
    };
    const auto next = [&](const nobUsual& farm) {
        return civ::getSowingOrder(world, farm, civ::RecipeInputs::Any).front();
    };
    // Beide fehlen gleich sehr: Roggen wächst bei Farm A, Farm B macht aus Hafer mehr (63 % Ernte beim Roggen)
    setNeeds(1100, 1000);
    BOOST_TEST(farmB.GetPlantGrowth(0) == 25u);
    BOOST_TEST(civ::findBestPlantGrowth(world.GetPlayer(0), SHOP, 0) == 100u);
    BOOST_TEST(static_cast<double>(civ::calcSowingWorth(world, farmB, 0))
                   / static_cast<double>(civ::calcSowingWorth(world, farmA, 0))
                 == 0.63,
               boost::test_tools::tolerance(0.02));
    BOOST_TEST(next(farmA) == 0u);
    BOOST_TEST(next(farmB) == 1u);
    // Roggen fehlt doppelt so sehr: Auch Farm B sät ihn. Bis 2027-01-01 säte sie Hafer, weil Roggen bei Farm A besser
    // wächst
    setNeeds(2000, 1000);
    BOOST_TEST(next(farmA) == 0u);
    BOOST_TEST(next(farmB) == 0u);
    // Hafer fehlt viel mehr: Auch Farm A sät ihn
    setNeeds(1000, 2000);
    BOOST_TEST(next(farmA) == 1u);
    BOOST_TEST(next(farmB) == 1u);
}

BOOST_FIXTURE_TEST_CASE(FieldsOfAllFarmsCount, GrowthFixture)
{
    // Eine Mühle braucht Roggen, eine Presse Hafer, gleich viel. Steht im Reich schon viel Roggen, bringt Hafer der
    // Wirtschaft mehr, auch wenn der Roggen auf den Feldern einer anderen Farm steht
    init(twoHalves(100), growthLua + R"(
rttr:AddWare{ name = "RyeMeal", look = "Flour", transport = "Flour" }
rttr:AddWare{ name = "Oil", look = "Water", transport = "Water" }
rttr:AddWorkshop{ name = "RyeMill", size = "small", cost = { Boards = 1 }, look = "Sawmill", worker = { look = "Carpenter" },
    workTime = 6000, inputs = { "Rye" }, outputs = { "RyeMeal" } }
rttr:AddWorkshop{ name = "OatPress", size = "small", cost = { Boards = 1 }, look = "Sawmill", worker = { look = "Carpenter" },
    workTime = 6000, inputs = { "Oat" }, outputs = { "Oil" } })");
    nobUsual& farmA = placeFarm(posA());
    nobUsual& farmB = placeFarm(posB());
    RTTR_EXEC_TILL(4000, farmA.HasWorker() && farmB.HasWorker());
    for(const auto& [bld, offset] :
        {std::make_pair(getCustomBuilding(1), Position(0, 4)), std::make_pair(getCustomBuilding(2), Position(0, -4))})
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        this->BuildRoadForBlds(pos, hqPos);
    }
    add(RYE_SEED, 1);
    add(OAT_SEED, 1);
    const civ::WareValues& worths = world.GetPlayer(0).GetWareDistribution().GetWorths();
    const auto next = [&](const nobUsual& farm) {
        return civ::getSowingOrder(world, farm, civ::RecipeInputs::Any).front();
    };
    const auto update = [&]() {
        for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0);
    };
    update();
    // Die Prognose rechnet schon mit den Ernten der neuen Farmen. Auf den Feldern steht aber noch nichts: Für das
    // nächste Feld zählen beide mehr
    BOOST_TEST(worths.GetSowingShare(RYE) > civ::SCARCITY_UNIT);
    BOOST_TEST(worths.GetSowingShare(OAT) == worths.GetSowingShare(RYE));
    const unsigned before = next(farmA);
    const unsigned objIdx = before == 0u ? RYE_FIELD : OAT_FIELD;
    unsigned numFields = 0;
    for(const MapPoint pt : world.GetPointsInRadius(posB(), 3))
    {
        if(numFields < 6u && nofCustomPlanter::IsFreeForPlants(world, pt))
        {
            world.SetNO(pt, noDeposit::CreatePlanted(pt, objIdx));
            ++numFields;
        }
    }
    BOOST_TEST_REQUIRE(numFields == 6u);
    const civ::FieldStock fields = civ::countFieldStock(world.GetPlayer(0), SHOP);
    BOOST_TEST(fields.numPlantations == 2u);
    BOOST_TEST(fields.numHarvests[before] > 0u);
    BOOST_TEST(fields.harvestPercent[before] == fields.numHarvests[before] * 100u);
    BOOST_TEST(fields.numHarvests[1u - before] == 0u);
    const GoodType sown = before == 0u ? RYE : OAT;
    const unsigned shareBefore = worths.GetSowingShare(sown);
    update();
    BOOST_TEST(worths.GetSowingShare(sown) < shareBefore / 2);
    BOOST_TEST(next(farmA) == 1u - before);
    BOOST_TEST(next(farmB) == 1u - before);
    const unsigned share = worths.GetSowingShare(sown);
    saveAndLoad();
    BOOST_TEST(world.GetPlayer(0).GetWareDistribution().GetWorths().GetSowingShare(sown) == share);
}

BOOST_FIXTURE_TEST_CASE(SeedGoesToTheBetterFarm, GrowthFixture)
{
    init(twoHalves(25));
    setPaused(OAT);
    // Farm B steht zuerst und fragt zuerst
    nobUsual& farmB = placeFarm(posB());
    nobUsual& farmA = placeFarm(posA());
    RTTR_EXEC_TILL(4000, farmA.HasWorker() && farmB.HasWorker());
    add(RYE_SEED, 1);
    civ::updateDistribution(world, 0);
    BOOST_TEST(civ::isSeedForBetterPlace(world, farmB, 0));
    BOOST_TEST(!civ::isSeedForBetterPlace(world, farmA, 0));
    RTTR_EXEC_TILL(6000, !findFields(posA()).empty());
    BOOST_TEST(findFields(posB()).empty());
    // Genug für beide: Auch Farm B bekommt welches
    add(RYE_SEED, 20);
    BOOST_TEST(!civ::isSeedForBetterPlace(world, farmB, 0));
    RTTR_EXEC_TILL(6000, !findFields(posB()).empty());
}

BOOST_FIXTURE_TEST_CASE(OnlyFarmGrowsWhatIsNeeded, GrowthFixture)
{
    // Ohne Farm A baut Farm B Roggen an, auch wenn er dort schlecht wächst
    init(twoHalves(25));
    setPaused(OAT);
    const nobUsual& farmB = placeFarm(posB());
    add(RYE_SEED, 1);
    civ::updateDistribution(world, 0);
    RTTR_EXEC_TILL(6000, !findFields(posB()).empty());
    BOOST_TEST(farmB.GetPlantGrowth(0) == 25u);
    // Farm A steht, hat aber keinen Arbeiter: Sie zählt in keinem Vergleich
    BuildingFactory::CreateBuilding(world, SHOP, posA(), 0, Nation::Romans);
    civ::updateDistribution(world, 0);
    BOOST_TEST(civ::findBestPlantGrowth(world.GetPlayer(0), SHOP, 0) == 25u);
}

BOOST_FIXTURE_TEST_CASE(ForecastCountsTheHarvestOfThePlace, GrowthFixture)
{
    // Eine Farm mit 100 und eine mit 25 % Wachstum: Prognose für Roggen 100 und 63 % (Hafer angehalten)
    init(twoHalves(25));
    setPaused(OAT);
    const auto getProduction = [&]() {
        civ::EconomyForecast forecast(world.GetDistributionData().graph);
        forecast.Compute(world.GetPlayer(0), em.GetCurrentGF(), takeEconomySnapshot(world.GetPlayer(0)), {});
        return static_cast<double>(forecast.GetWare(RYE).production);
    };
    add(RYE_SEED, 20);
    placeFarm(posA());
    civ::updateDistribution(world, 0);
    const double one = getProduction();
    BOOST_TEST_REQUIRE(one > 0);
    placeFarm(posB());
    civ::updateDistribution(world, 0);
    BOOST_TEST(getProduction() / one == 1.63, boost::test_tools::tolerance(0.01));
}

BOOST_FIXTURE_TEST_CASE(WindowAndTooltipShowTheGrowth, GrowthFixture)
{
    init(twoHalves(25));
    nobUsual& farmA = placeFarm(posA());
    nobUsual& farmB = placeFarm(posB());
    RTTR_EXEC_TILL(4000, farmA.HasWorker() && farmB.HasWorker());
    civ::updateDistribution(world, 0);
    // Der Tooltip auf der Karte zeigt nur Pflanzen, für die der Spieler Saatgut hat
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(-6, 6));
    const auto getGrowthLine = [&]() -> std::string {
        for(const std::string& line : civ::describeNode(world, pt, 0u))
        {
            if(line.compare(0, 7, "Growth:") == 0)
                return line;
        }
        return "";
    };
    BOOST_TEST(getGrowthLine() == "");
    add(RYE_SEED, 1);
    BOOST_TEST(getGrowthLine() == "Growth: Rye 25%");
    add(OAT_SEED, 1);
    BOOST_TEST(getGrowthLine() == "Growth: Oat 100%, Rye 25%");
    civ::updateDistribution(world, 0);
    uiHelper::initGUITests();
    GameWorldViewer gwv(0, world);
    GameWorldView view(gwv, Position(0, 0), Extent(800, 600));
    iwWorkplace wnd(view, *this, &farmB);
    const std::vector<std::string> texts = wnd.GetTexts();
    const auto shows = [&](const std::string& seed, const std::string& growth) {
        return helpers::contains_if(texts, [&](const std::string& text) {
            return text.find(seed) != std::string::npos && text.find(growth) != std::string::npos;
        });
    };
    BOOST_TEST(shows("Rye Seed", "growth 25%"));
    BOOST_TEST(shows("Oat Seed", "growth 100%"));
    wnd.Close();
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

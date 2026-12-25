// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrConfig.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Graphics.h"
#include "civ/MapCodes.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "mapGenerator/RandomMap.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/MapLoader.h"
#include "nodeObjs/noTree.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Zivilisationsmodus: Baumarten aus Lua (rttr:SetTree, rttr:AddTree), Holz und Setzlinge je Art
BOOST_AUTO_TEST_SUITE(CivTreesSuite)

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

/// Birke mit Holz, Setzling und Rinde, die Linde als neue Art (Bilder der Eiche), der Förster pflanzt Setzlinge.
/// Holzfäller und Förster arbeiten schnell
const std::string treesLua = R"(
rttr:SetWare{ Wood = { name = "PineLog", kind = { "Wood" } } }
rttr:AddWare{ name = "BirchLog", title = "Birkenholz", kind = "Wood", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "LindenLog", title = "Lindenholz", kind = "Wood", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "BirchSapling", title = "Birkensetzling", kind = "Sapling", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "LindenSapling", title = "Lindensetzling", kind = "Sapling", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "BirchBark", title = "Birkenrinde", look = "Wood", transport = "Wood" }
rttr:SetTree{ Birch = { title = "Birke", wood = "BirchLog", sapling = "BirchSapling" } }
rttr:AddTree{ name = "Linden", title = "Linde", look = "Oak", tint = 0xC8F0A0, wood = "LindenLog",
    sapling = "LindenSapling" }
rttr:AddMapObject{ name = "Shrub", title = "Strauch", sizes = 4, look = "Linden" }
rttr:SetBuilding{ name = "Woodcutter", waitTime = 20, recipes = { { outputs = { "PineLog",
    { "BirchSapling", tree = "Birch" }, { "LindenSapling", tree = "Linden" }, { "BirchBark", tree = { "Birch" } } } } } }
rttr:SetBuilding{ name = "Forester", inputs = { "Sapling" }, waitTime = 20 }
)";
constexpr GoodType BIRCH_LOG = GoodType::Custom0;
const GoodType LINDEN_LOG = getCustomGood(1);
const GoodType BIRCH_SAPLING = getCustomGood(2);
const GoodType LINDEN_SAPLING = getCustomGood(3);
const GoodType BIRCH_BARK = getCustomGood(4);
constexpr unsigned BIRCH = 1;
constexpr unsigned PINEAPPLE = 5;
constexpr unsigned LINDEN = civ::NUM_BUILTIN_TREE_SPECIES;
} // namespace

BOOST_AUTO_TEST_CASE(TreeSpeciesFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(treesLua, desc));
    BOOST_TEST_REQUIRE(desc.trees.size() == 1u);
    BOOST_TEST(desc.trees[0].name == "Linden");
    BOOST_TEST(desc.trees[0].look == "Oak");
    BOOST_TEST(desc.trees[0].tint == 0xC8F0A0u);
    BOOST_TEST_REQUIRE(desc.builtinTrees.count("Birch") == 1u);
    BOOST_TEST(*desc.builtinTrees.at("Birch").title == "Birke");

    const civ::TechTree techTree(desc);
    const civ::Content& content = techTree.GetContent();
    const auto& trees = content.GetTreeSpecies();
    BOOST_TEST_REQUIRE(trees.size() == civ::NUM_BUILTIN_TREE_SPECIES + 1u);
    // Die eingebauten Arten mit den Nummern des Originals
    const std::vector<std::string> names = {"Pine",      "Birch",   "Oak",    "Palm1", "Palm2",
                                            "Pineapple", "Cypress", "Cherry", "Fir"};
    for(unsigned i = 0; i < names.size(); ++i)
    {
        BOOST_TEST(trees[i].name == names[i]);
        BOOST_TEST(trees[i].look == i);
        BOOST_TEST(trees[i].tint == 0xFFFFFFu);
        BOOST_TEST((content.FindTreeSpecies(names[i]) == i));
        // Die Ananas liefert wie im Original kein Holz
        BOOST_TEST(content.IsFellable(i) == (i != PINEAPPLE));
    }
    BOOST_TEST(trees[BIRCH].title == "Birke");
    BOOST_TEST((trees[BIRCH].wood == BIRCH_LOG));
    BOOST_TEST((trees[BIRCH].sapling == BIRCH_SAPLING));
    BOOST_TEST((trees[0].wood == GoodType::Nothing));
    BOOST_TEST((trees[0].sapling == GoodType::Nothing));
    // Die neue Art
    BOOST_TEST(trees[LINDEN].name == "Linden");
    BOOST_TEST(trees[LINDEN].title == "Linde");
    BOOST_TEST(trees[LINDEN].look == 2u);
    BOOST_TEST(trees[LINDEN].tint == 0xC8F0A0u);
    BOOST_TEST((trees[LINDEN].wood == LINDEN_LOG));
    BOOST_TEST(content.IsFellable(LINDEN));
    BOOST_TEST((content.FindTreeSpecies("Linden") == LINDEN));
    BOOST_TEST(!content.FindTreeSpecies("Maple"));
    BOOST_TEST(!content.IsFellable(LINDEN + 1u));
    // Setzlinge
    BOOST_TEST((content.GetTreeOfSapling(BIRCH_SAPLING) == BIRCH));
    BOOST_TEST((content.GetTreeOfSapling(LINDEN_SAPLING) == LINDEN));
    BOOST_TEST(!content.GetTreeOfSapling(BIRCH_LOG));
    BOOST_TEST(!content.GetTreeOfSapling(GoodType::Nothing));
    // Kartenobjekt mit dem Aussehen einer Baumart
    BOOST_TEST_REQUIRE(content.GetMapObject(0));
    BOOST_TEST(content.GetMapObject(0)->lookTree == static_cast<int>(LINDEN));
    // Neue Arten gehören zur Signatur (Karten und Spielstände speichern ihre Nummer)
    BOOST_TEST(helpers::contains(content.GetSignature(), std::string("T:Linden")));

    // Weitere Produkte des Holzfällers nur für bestimmte Arten (tree)
    const auto& recipes = content.GetProducts(BuildingType::Woodcutter)->recipes;
    BOOST_TEST_REQUIRE(recipes.size() == 1u);
    const auto& products = recipes.front().products;
    BOOST_TEST_REQUIRE(products.size() == 4u);
    BOOST_TEST((products[0].ware == GoodType::Wood));
    BOOST_TEST(products[0].AppliesTo(LINDEN));
    BOOST_TEST(products[1].trees == std::vector<unsigned>{BIRCH});
    BOOST_TEST(products[2].trees == std::vector<unsigned>{LINDEN});
    BOOST_TEST(products[1].AppliesTo(BIRCH));
    BOOST_TEST(!products[1].AppliesTo(LINDEN));
    BOOST_TEST(!products[1].AppliesTo(std::nullopt));
    BOOST_TEST((products[3].ware == BIRCH_BARK));

    // Ohne Holz bringt der Holzfäller sein Produkt, ohne Setzling pflanzt der Förster die Art nie: Felder optional
    WorldDescription minimal;
    BOOST_TEST_REQUIRE(loadLua(R"(rttr:AddTree{ name = "Linden", look = "Oak" })", minimal));
    const civ::Content minimalContent(minimal);
    BOOST_TEST(minimalContent.GetTreeSpecies()[LINDEN].title == "Linden");
    BOOST_TEST((minimalContent.GetTreeSpecies()[LINDEN].wood == GoodType::Nothing));
    BOOST_TEST(minimalContent.IsFellable(LINDEN));
    // Mit eigenem Holz fällt der Holzfäller auch die Ananas
    WorldDescription pineapple;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:AddWare{ name = "PineappleLog", look = "Wood", transport = "Wood" }
rttr:SetTree{ Pineapple = { wood = "PineappleLog" } })",
                               pineapple));
    BOOST_TEST(civ::Content(pineapple).IsFellable(PINEAPPLE));
}

BOOST_AUTO_TEST_CASE(ShippedTreeSpecies)
{
    // Die Daten des Spiels: Jede Baumart hat einen Setzling. Die fällbaren Arten (auch die Ananas, F-18) haben Holz,
    // und der Holzfäller bringt ihren Setzling. Den Setzling der anderen (Obstbäume, RubberTree, GrassTree) bringt ein
    // Sammler
    WorldDescription desc;
    GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree techTree(desc);
    const civ::Content& content = techTree.GetContent();
    const auto& trees = content.GetTreeSpecies();
    // Eingebaute, Linden, 9 Nutzhölzer, 16 Bäume mit Frucht, RubberTree und GrassTree
    BOOST_TEST_REQUIRE(trees.size() == civ::NUM_BUILTIN_TREE_SPECIES + 1u + 9u + 16u + 2u);
    BOOST_TEST(trees[LINDEN].name == "Linden");
    const std::vector<std::string> woods = {"PineLog",      "BirchLog",   "OakLog",    "PalmLog", "PalmLog",
                                            "PineappleLog", "CypressLog", "CherryLog", "FirLog",  "LindenLog"};
    const auto& products = content.GetProducts(BuildingType::Woodcutter)->recipes.at(0).products;
    unsigned numUnfellable = 0;
    for(unsigned i = 0; i < trees.size(); ++i)
    {
        BOOST_TEST_INFO(trees[i].name);
        BOOST_TEST_REQUIRE((trees[i].sapling != GoodType::Nothing));
        if(i < woods.size())
        {
            BOOST_TEST((content.FindWares({woods[i]}) == std::vector<GoodType>{trees[i].wood}));
            BOOST_TEST((content.FindWares({trees[i].name + "Sapling"}) == std::vector<GoodType>{trees[i].sapling}));
        }
        const bool fromWoodcutter = helpers::contains_if(products, [&](const civ::RecipeProduct& product) {
            return product.ware == trees[i].sapling && product.trees == std::vector<unsigned>{i};
        });
        BOOST_TEST(fromWoodcutter == content.IsFellable(i));
        if(content.IsFellable(i))
        {
            BOOST_TEST_REQUIRE((trees[i].wood != GoodType::Nothing));
            BOOST_TEST(helpers::contains(content.FindWares({"Wood"}), trees[i].wood));
            continue;
        }
        ++numUnfellable;
        BOOST_TEST((trees[i].wood == GoodType::Nothing));
        bool fromCollector = false;
        for(const std::string building : {"FruitPicker", "ResinTapper"})
        {
            const auto bld = content.FindBuilding(building);
            BOOST_TEST_REQUIRE(bld.has_value());
            fromCollector |= helpers::contains(content.GetProducts(*bld)->GetAllProducts(), trees[i].sapling);
        }
        BOOST_TEST(fromCollector);
    }
    BOOST_TEST(numUnfellable == 18u);
}

BOOST_AUTO_TEST_CASE(InvalidTreeSpecies)
{
    const std::string wares = R"(
rttr:AddWare{ name = "BirchLog", kind = "Wood", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "LindenLog", kind = "Wood", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "BirchSapling", look = "Grain", transport = "Grain" }
)";
    // Fehler beim Lesen der Lua-Dateien
    for(const std::string& invalid : {
          std::string(R"(rttr:AddTree{ name = "Lin den", look = "Oak" })"),
          std::string(R"(rttr:AddTree{ name = "Linden" })"),
          std::string(R"(rttr:AddTree{ name = "Linden", look = "Oak", tint = 0x1000000 })"),
          std::string(R"(rttr:AddTree{ name = "Linden", look = "Oak", typo = 1 })"),
          std::string(R"(rttr:SetTree{ Birch = "BirchLog" })"),
          std::string(R"(rttr:SetTree{ Birch = { typo = 1 } })"),
          std::string(R"(rttr:SetTree{ Birch = { wood = "Wood" } } rttr:SetTree{ Birch = { title = "Birke" } })"),
          std::string(
            R"(rttr:SetBuilding{ name = "Woodcutter", recipes = { { outputs = { { "Wood", tree = 5 } } } } })"),
          // tree nur in recipes
          std::string(R"(rttr:SetBuilding{ name = "Woodcutter", outputs = { { "Wood", tree = "Birch" } } })"),
        })
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, desc));
    }
    // Fehler im Inhalt (Waren, Arten und Gebäude erst bekannt, wenn alles gelesen ist)
    for(const std::string& invalid : {
          // Keine eingebaute Art
          std::string(R"(rttr:SetTree{ Maple = { wood = "BirchLog" } })"),
          // look ist keine eingebaute Art (auch keine neue)
          std::string(R"(rttr:AddTree{ name = "Linden", look = "Maple" })"),
          std::string(R"(rttr:AddTree{ name = "Linden", look = "Linden" })"),
          // Holz trifft 2 Waren bzw. keine
          std::string(R"(rttr:SetTree{ Birch = { wood = "Wood" } })"),
          std::string(R"(rttr:SetTree{ Birch = { wood = "Maple" } })"),
          // Zweimal dieselbe Art, Name einer eingebauten Art oder eines Kartenobjekts
          std::string(R"(rttr:AddTree{ name = "Linden", look = "Oak" } rttr:AddTree{ name = "Linden", look = "Oak" })"),
          std::string(R"(rttr:AddTree{ name = "Birch", look = "Oak" })"),
          std::string(R"(rttr:AddMapObject{ name = "Linden", sizes = 2, look = "Granite1" }
rttr:AddTree{ name = "Linden", look = "Oak" })"),
          // Ein Setzling gehört zu einer Art
          std::string(R"(rttr:SetTree{ Birch = { sapling = "BirchSapling" }, Oak = { sapling = "BirchSapling" } })"),
          // Kartenobjekt sieht aus wie eine unbekannte Art
          std::string(R"(rttr:AddMapObject{ name = "Shrub", sizes = 2, look = "Maple" })"),
        })
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST_REQUIRE(loadLua(wares + invalid, desc));
        BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
    }
    // Produkte mit tree
    for(const std::string& invalid : {
          // Unbekannte Art
          std::string(R"(rttr:SetBuilding{ name = "Woodcutter",
    recipes = { { outputs = { "PineLog", { "BirchSapling", tree = "Maple" } } } } })"),
          // Nur der Holzfäller fällt Bäume
          std::string(R"(rttr:SetBuilding{ name = "Quarry",
    recipes = { { outputs = { "Stones", { "BirchSapling", tree = "Birch" } } } } })"),
          std::string(R"(rttr:AddMapObject{ name = "Shrub", sizes = 2, look = "Granite1" }
rttr:SetBuilding{ name = "Woodcutter", collect = { object = "Shrub", radius = 4 },
    recipes = { { outputs = { "PineLog", { "BirchSapling", tree = "Birch" } } } } })"),
        })
    {
        WorldDescription desc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST_REQUIRE(loadLua(wares + R"(rttr:SetWare{ Wood = { name = "PineLog" } })" + invalid, desc));
        BOOST_CHECK_THROW(civ::TechTree{desc}, GameDataError);
    }
    // Mehrere Arten für ein Produkt
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(wares + R"(rttr:SetWare{ Wood = { name = "PineLog" } }
rttr:SetBuilding{ name = "Woodcutter",
    recipes = { { outputs = { "PineLog", { "BirchSapling", tree = { "Oak", "Fir" } } } } } })",
                                   desc));
        const civ::Content content(desc);
        BOOST_TEST(content.GetProducts(BuildingType::Woodcutter)->recipes.at(0).products.at(1).trees.size() == 2u);
    }
}

BOOST_AUTO_TEST_CASE(MapObjectLooksLikeATree)
{
    // Größte Größe: ausgewachsener Baum (Bild 0), die anderen: Wachstumsstufen 8..10, gleich verteilt
    BOOST_TEST(civ::getPlaceholderTreeImage(0, 1) == 0u);
    BOOST_TEST(civ::getPlaceholderTreeImage(0, 2) == 8u);
    BOOST_TEST(civ::getPlaceholderTreeImage(1, 2) == 0u);
    for(unsigned state = 0; state < 3; ++state)
        BOOST_TEST(civ::getPlaceholderTreeImage(state, 4) == 8u + state);
    BOOST_TEST(civ::getPlaceholderTreeImage(3, 4) == 0u);
    const std::vector<unsigned> tenSizes = {8, 8, 8, 9, 9, 9, 10, 10, 10, 0};
    for(unsigned state = 0; state < tenSizes.size(); ++state)
        BOOST_TEST(civ::getPlaceholderTreeImage(state, 10) == tenSizes[state]);

    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:AddMapObject{ name = "Shrub", sizes = 3, look = "Oak", tint = 0x80FF80 }
rttr:AddMapObject{ name = "Rock", sizes = 3, look = "Granite2" })",
                               desc));
    const civ::Content content(desc);
    BOOST_TEST(content.GetMapObject(0)->lookTree == 2);
    BOOST_TEST(content.GetMapObject(1)->lookTree == -1);
    BOOST_TEST(content.GetMapObject(1)->lookGranite == 1u);
}

namespace {
/// Groß genug, dass sich die Plätze der Tests nicht überschneiden (die Karte wiederholt sich an den Rändern)
struct TreeWorldFixture : public WorldWithGCExecution<1, 32, 32>
{
    TreeWorldFixture()
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(treesLua, desc));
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
    void placeTree(MapPoint pt, unsigned species)
    {
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noTree(pt, static_cast<unsigned char>(species), 3));
    }
    /// Bäume der Art auf der Karte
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

BOOST_FIXTURE_TEST_CASE(WoodcutterBringsTheWoodOfTheFelledSpecies, TreeWorldFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    const unsigned numWood = countInHQ(GoodType::Wood);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    // Nur eine Birke und eine Ananas in Reichweite (die Ananas fällt er nicht)
    const MapPoint birchPt = world.MakeMapPoint(bldPos + Position(2, 2));
    const MapPoint pineapplePt = world.MakeMapPoint(bldPos + Position(-2, 2));
    placeTree(birchPt, BIRCH);
    placeTree(pineapplePt, PINEAPPLE);
    placeConnectedBuilding(BuildingType::Woodcutter, Position(6, 2));
    const auto& woodcutter = *world.GetSpecObj<nobUsual>(bldPos);
    RTTR_EXEC_TILL(30000, countInHQ(BIRCH_LOG) == 1u);
    // Mit dem Holz der Birke kommen ihr Setzling und ihre Rinde, nicht die Nebenprodukte der Linde
    RTTR_EXEC_TILL(3000, countInHQ(BIRCH_SAPLING) == 1u && countInHQ(BIRCH_BARK) == 1u);
    BOOST_TEST(countInHQ(GoodType::Wood) == numWood);
    BOOST_TEST(countInHQ(LINDEN_SAPLING) == 0u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(pineapplePt));

    // Eine Linde (neue Art), gespeichert und geladen, während er sie fällt
    const MapPoint lindenPt = world.MakeMapPoint(bldPos + Position(1, 3));
    placeTree(lindenPt, LINDEN);
    RTTR_EXEC_TILL(30000,
                   woodcutter.GetWorker() && woodcutter.GetWorker()->GetState() == nofBuildingWorker::State::Work);
    saveAndLoad();
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(lindenPt));
    BOOST_TEST(world.GetSpecObj<noTree>(lindenPt)->GetSpecies() == LINDEN);
    RTTR_EXEC_TILL(30000, countInHQ(LINDEN_LOG) == 1u);
    RTTR_EXEC_TILL(3000, countInHQ(LINDEN_SAPLING) == 1u);
    BOOST_TEST(countInHQ(BIRCH_BARK) == 1u);
    // Eine Kiefer (ohne eigenes Holz): das Produkt des Holzfällers
    const MapPoint pinePt = world.MakeMapPoint(bldPos + Position(-1, 3));
    placeTree(pinePt, 0);
    RTTR_EXEC_TILL(30000, countInHQ(GoodType::Wood) == numWood + 1u);
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(BIRCH_LOG) == 1u);
    BOOST_TEST(countInHQ(LINDEN_LOG) == 1u);
    BOOST_TEST(countInHQ(BIRCH_SAPLING) == 1u);
    BOOST_TEST(countInHQ(LINDEN_SAPLING) == 1u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(pineapplePt));
}

BOOST_FIXTURE_TEST_CASE(ForesterPlantsTheSpeciesOfTheSapling, TreeWorldFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 1), true);
    hq().AddToInventory(GoodCounts::make(LINDEN_SAPLING, 1), true);
    const unsigned numLinden = countTrees(LINDEN);
    const unsigned numBirches = countTrees(BIRCH);
    placeConnectedBuilding(BuildingType::Forester);
    RTTR_EXEC_TILL(20000, countTrees(LINDEN) == numLinden + 1u);
    BOOST_TEST(world.GetPlayer(0).GetInventory().goods[LINDEN_SAPLING] == 0u);
    // Ohne Setzling pflanzt er nicht. Der nächste ist eine Birke; gespeichert und geladen, während er sie pflanzt
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(countTrees(LINDEN) == numLinden + 1u);
    BOOST_TEST(countTrees(BIRCH) == numBirches);
    hq().AddToInventory(GoodCounts::make(BIRCH_SAPLING, 1), true);
    RTTR_EXEC_TILL(10000, world.GetPlayer(0).GetInventory().goods[BIRCH_SAPLING] == 0u);
    saveAndLoad();
    RTTR_EXEC_TILL(20000, countTrees(BIRCH) == numBirches + 1u);
    BOOST_TEST(countTrees(LINDEN) == numLinden + 1u);
}

BOOST_FIXTURE_TEST_CASE(WoodcutterFellsOnlyWantedSpecies, TreeWorldFixture)
{
    // Holzfäller nach der Gesamtverteilung (Nutzer 2026-12-23): Birkenholz und Birkenrinde sind angehalten, Birken
    // bleiben stehen. Linden fällt er weiter
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    const auto setPaused = [&](const GoodType good, const bool paused) {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = paused;
        this->SetWareDistribution({{good, setting}});
        civ::updateDistribution(world, 0);
    };
    for(const GoodType good : {GoodType::Wood, BIRCH_LOG, BIRCH_BARK})
        setPaused(good, true);
    setPaused(LINDEN_LOG, false);
    BOOST_TEST(!civ::isTreeWanted(world, 0, 0));
    BOOST_TEST(!civ::isTreeWanted(world, 0, BIRCH));
    BOOST_TEST(civ::isTreeWanted(world, 0, LINDEN));
    BOOST_TEST(!civ::isSaplingWanted(world, 0, BIRCH_SAPLING));
    BOOST_TEST(civ::isSaplingWanted(world, 0, LINDEN_SAPLING));

    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint birchPt = world.MakeMapPoint(bldPos + Position(2, 2));
    placeTree(birchPt, BIRCH);
    placeTree(world.MakeMapPoint(bldPos + Position(1, 3)), LINDEN);
    placeConnectedBuilding(BuildingType::Woodcutter, Position(6, 2));
    const auto& woodcutter = *world.GetSpecObj<nobUsual>(bldPos);
    RTTR_EXEC_TILL(30000, countInHQ(LINDEN_LOG) == 1u);
    // Nur noch die Birke steht da: Er wartet
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(countInHQ(BIRCH_LOG) == 0u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(birchPt));
    BOOST_TEST(!woodcutter.IsProductionStopped());
    // Wird gar kein Holz mehr gebraucht, steht das Gebäude, auch wenn Setzlinge gebraucht werden
    setPaused(LINDEN_LOG, true);
    BOOST_TEST(woodcutter.IsProductionStopped());
    // Die Rinde der Birke wird gebraucht: Er fällt die Birke, obwohl ihr Holz angehalten ist
    setPaused(BIRCH_BARK, false);
    BOOST_TEST(civ::isTreeWanted(world, 0, BIRCH));
    BOOST_TEST(!woodcutter.IsProductionStopped());
    RTTR_EXEC_TILL(30000, countInHQ(BIRCH_BARK) == 1u);
    BOOST_TEST(!world.GetSpecObj<noTree>(birchPt));
}

BOOST_FIXTURE_TEST_CASE(ClearingWoodcutterFellsEveryTree, TreeWorldFixture)
{
    // Roden (F-205): Der Holzfäller macht Land frei. Er fällt auch die Birke, deren Holz und Rinde angehalten sind, und
    // hält nicht an. Ohne die Markierung bleibt sie stehen (WoodcutterFellsOnlyWantedSpecies)
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    for(const GoodType good : {GoodType::Wood, BIRCH_LOG, BIRCH_BARK, LINDEN_LOG})
    {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = true;
        this->SetWareDistribution({{good, setting}});
    }
    civ::updateDistribution(world, 0);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint birchPt = world.MakeMapPoint(bldPos + Position(2, 2));
    placeTree(birchPt, BIRCH);
    placeConnectedBuilding(BuildingType::Woodcutter, Position(6, 2));
    const auto& woodcutter = *world.GetSpecObj<nobUsual>(bldPos);
    civ::updateDistribution(world, 0);
    BOOST_TEST(woodcutter.IsProductionStopped());
    RTTR_SKIP_GFS(5000);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(birchPt));

    this->SetClearingWoodcutter(bldPos, true);
    civ::updateDistribution(world, 0);
    BOOST_TEST(!woodcutter.IsProductionStopped());
    RTTR_EXEC_TILL(30000, countInHQ(BIRCH_LOG) == 1u);
    BOOST_TEST(!world.GetSpecObj<noTree>(birchPt));
}

BOOST_FIXTURE_TEST_CASE(ForesterPlantsOnlyWantedSpecies, TreeWorldFixture)
{
    // Der Förster bestellt nur Setzlinge der Arten, deren Holz gebraucht wird (Nutzer 2026-12-23)
    const auto setPaused = [&](const GoodType good, const bool paused) {
        civ::WareSetting setting = world.GetPlayer(0).GetWareDistribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = paused;
        this->SetWareDistribution({{good, setting}});
        civ::updateDistribution(world, 0);
    };
    setPaused(BIRCH_LOG, true);
    setPaused(BIRCH_BARK, true);
    setPaused(LINDEN_LOG, false);
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 1), true);
    hq().AddToInventory(GoodCounts::make(BIRCH_SAPLING, 5), true);
    hq().AddToInventory(GoodCounts::make(LINDEN_SAPLING, 1), true);
    const unsigned numLinden = countTrees(LINDEN);
    const unsigned numBirches = countTrees(BIRCH);
    const nobUsual& forester = *world.GetSpecObj<nobUsual>(placeConnectedBuilding(BuildingType::Forester));
    RTTR_EXEC_TILL(20000, countTrees(LINDEN) == numLinden + 1u);
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(countTrees(BIRCH) == numBirches);
    BOOST_TEST(countInHQ(BIRCH_SAPLING) == 5u);
    // Keine Art wird gebraucht: Er steht. Mit gebrauchtem Birkenholz pflanzt er Birken
    setPaused(LINDEN_LOG, true);
    BOOST_TEST(forester.IsProductionStopped());
    setPaused(BIRCH_LOG, false);
    BOOST_TEST(!forester.IsProductionStopped());
    RTTR_EXEC_TILL(20000, countTrees(BIRCH) > numBirches);
}

BOOST_FIXTURE_TEST_CASE(AIKnowsTheWoodOfAllSpecies, TreeWorldFixture)
{
    // Das Rezept des Holzfällers hat das Holz jeder Art, die er fällt, als Produkt (gleich viele Arbeitsschritte)
    const civai::EconomyGraph graph(world);
    const civai::Recipe* woodcutter = nullptr;
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        if(recipe.building == BuildingType::Woodcutter)
            woodcutter = &recipe;
    }
    BOOST_TEST_REQUIRE(woodcutter);
    BOOST_TEST(woodcutter->outputs.size() == 3u);
    BOOST_TEST(helpers::contains(woodcutter->outputs, GoodType::Wood));
    BOOST_TEST(helpers::contains(woodcutter->outputs, BIRCH_LOG));
    BOOST_TEST(helpers::contains(woodcutter->outputs, LINDEN_LOG));
    BOOST_TEST_REQUIRE(woodcutter->outputSteps.size() == 3u);
    BOOST_TEST(woodcutter->outputSteps[1] == woodcutter->outputSteps[0]);
    BOOST_TEST(helpers::contains(woodcutter->byproducts, BIRCH_SAPLING));
    BOOST_TEST(
      helpers::contains(graph.GetProducers(LINDEN_LOG), static_cast<unsigned>(woodcutter - graph.GetRecipes().data())));
}

namespace {
struct NoWorldCreator
{
    explicit NoWorldCreator(const MapExtent&) {}
    bool operator()(GameWorldBase&) { return true; }
};
using UninitializedWorldFixture = WorldFixture<NoWorldCreator, 2>;
} // namespace

BOOST_FIXTURE_TEST_CASE(GeneratedMapHasTheNewSpecies, UninitializedWorldFixture)
{
    using namespace rttr::mapGenerator;
    WorldDescription treesDesc;
    BOOST_TEST_REQUIRE(loadLua(treesLua, treesDesc));
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(treesDesc));

    WorldDescription worldDesc;
    loadGameData(worldDesc);
    // Alle Zonen: nur Linden
    for(MapZoneDesc& zone : worldDesc.mapGen.zones)
    {
        for(MapZonePackageDesc& package : zone.packages)
            package.trees = {{"Linden", 1}};
    }
    MapSettings settings;
    settings.size = MapExtent(64, 64);
    settings.numPlayers = 2;
    RandomUtility rnd(3);
    libsiedler2::Archiv archive;
    {
        const Map map =
          GenerateRandomMap(rnd, worldDesc, settings, {{"Shrub", 4, false, false}, {"Linden", 1, false, true}});
        unsigned numLinden = 0;
        RTTR_FOREACH_PT(MapPoint, map.size)
        {
            if(map.objectTypes[pt] == civ::CUSTOM_TREE_MAP_TYPE)
            {
                BOOST_TEST_REQUIRE(map.objectInfos[pt] == 0u);
                ++numLinden;
            }
            BOOST_TEST_REQUIRE(!(map.objectTypes[pt] >= 0xC4 && map.objectTypes[pt] <= 0xC6));
        }
        BOOST_TEST(numLinden > 50u);
        archive = map.CreateArchiv();
    }
    MapLoader loader(world);
    BOOST_TEST_REQUIRE(
      loader.Load(*static_cast<const libsiedler2::ArchivItem_Map*>(archive[0]), Exploration::Disabled));
    unsigned numTrees = 0;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        if(const auto* tree = world.GetSpecObj<noTree>(pt))
        {
            BOOST_TEST_REQUIRE(tree->GetSpecies() == LINDEN);
            BOOST_TEST_REQUIRE(tree->IsFullyGrown());
            ++numTrees;
        }
    }
    BOOST_TEST(numTrees > 50u);

    // Ohne die Daten des Zivilisationsmodus kennt der Generator die Linde nicht: keine Bäume, eine Meldung im Log
    rttr::test::LogAccessor logAcc;
    const Map withoutCiv = GenerateRandomMap(rnd, worldDesc, settings, {{"Shrub", 4, false, false}});
    RTTR_REQUIRE_LOG_CONTAINS("unknown tree species 'Linden'", false);
    BOOST_TEST(helpers::count_if(
                 withoutCiv.objectTypes,
                 [](uint8_t type) { return type == civ::CUSTOM_TREE_MAP_TYPE || (type >= 0xC4 && type <= 0xC6); })
               == 0);
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
#include "civ/PlayerResearch.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civRecipeHelpers.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cstdlib>
#include <memory>

// Gruppen aus Eingängen und Produkten (recipes in workshops.lua, Nutzer 2026-12-22)
BOOST_AUTO_TEST_SUITE(CivRecipesSuite)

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

/// Ein Stall wie die CowFarm des Nutzers: Gruppe 1 macht aus Feed Cattle, Gruppe 2 aus Feed und 0,2 Pail Milk und jeden
/// 3. Schritt Cattle. FeedMaker und PailMaker stellen die Eingänge her (sie haben damit einen Warenwert)
const std::string waresLua = R"(
rttr:AddWare{ name = "Feed", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Pail", kind = "Vessel", look = "Water", transport = "Water" }
rttr:AddWare{ name = "Cattle", kind = "Beast", look = "Ham", transport = "Ham" }
rttr:AddWare{ name = "Milk", look = "Water", transport = "Water" }
rttr:AddWare{ name = "Hide", look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "Goat", kind = "Beast", look = "Ham", transport = "Ham" }
rttr:AddWare{ name = "ScrollL", kind = "Scroll", look = "Skins", transport = "Skins", knowledge = { LWP = 1 } }
rttr:AddWare{ name = "ScrollI", kind = "Scroll", look = "Skins", transport = "Skins", knowledge = { IWP = 1 } }
rttr:AddTechnology{ name = "tech", title = "Tech" }
)";
const std::string barnRecipes = R"(recipes = {
    { inputs = { "Feed" }, outputs = { "Cattle" } },
    { inputs = { "Feed", { tags = "Vessel", amount = 0.2 } }, outputs = { "Milk", { "Cattle", steps = 3 } } },
})";
std::string shopLua(const std::string& name, const std::string& fields)
{
    return "rttr:AddWorkshop{ name = \"" + name
           + "\", size = \"small\", cost = { Boards = 2 }, look = \"Sawmill\", worker = { look = \"Carpenter\" }, "
             "workTime = 40, "
           + fields + " }\n";
}

constexpr GoodType FEED = GoodType::Custom0;
const GoodType PAIL = getCustomGood(1);
const GoodType CATTLE = getCustomGood(2);
const GoodType MILK = getCustomGood(3);
const GoodType HIDE = getCustomGood(4);
const GoodType GOAT = getCustomGood(5);
const GoodType SCROLL_L = getCustomGood(6);
const GoodType SCROLL_I = getCustomGood(7);
constexpr BuildingType SHOP = BuildingType::Custom0;

struct RecipeFixture : public WorldWithGCExecution1P
{
    /// Die erste Werkstatt ist SHOP mit den Feldern, dazu FeedMaker und PailMaker (und was in more steht)
    void init(const std::string& fields, const std::string& more = "")
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + shopLua("Shop", fields) + shopLua("FeedMaker", "outputs = { \"Feed\" }")
                                     + shopLua("PailMaker", "outputs = { \"Pail\" }") + more,
                                   desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        civ::updateDistribution(world, 0);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    void add(GoodType good, unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }
    unsigned inInventory(GoodType good) { return world.GetPlayer(0).GetInventory()[good]; }
    const civ::WareDistribution& distribution() { return world.GetPlayer(0).GetWareDistribution(); }
    nobUsual& placeShop()
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
        BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return *world.GetSpecObj<nobUsual>(pos);
    }
    void connect(const MapPoint pos) { this->BuildRoadForBlds(pos, hqPos); }
    static bool isWaiting(const nobUsual& shop)
    {
        return shop.HasWorker()
               && shop.GetWorker()->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped;
    }
    /// Der Spieler stellt Bedarf ÷ Angebot der Ware ein, in Tausendsteln
    void setScarcity(GoodType good, uint16_t scarcity)
    {
        civ::WareSetting setting = distribution().GetSetting(good);
        setting.autoValue = false;
        setting.manualScarcity = scarcity;
        BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
    }
    /// Der Spieler hält die Ware an
    void setPaused(GoodType good, bool paused)
    {
        civ::WareSetting setting = distribution().GetSetting(good);
        setting.autoPause = false;
        setting.paused = paused;
        BOOST_TEST_REQUIRE(this->SetWareDistribution({{good, setting}}));
        civ::updateDistribution(world, 0);
    }
};

/// Rezepte des Gebäudes im Produktionsgraphen
std::vector<civai::Recipe> getRecipes(const civai::EconomyGraph& graph, const BuildingType bld)
{
    std::vector<civai::Recipe> result;
    for(const unsigned idx : graph.GetRecipesOf(bld))
        result.push_back(graph.GetRecipes()[idx]);
    return result;
}
} // namespace

BOOST_AUTO_TEST_CASE(RecipesFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(waresLua + shopLua("Shop", barnRecipes), desc));
    const WorkshopDesc& shop = desc.workshops.at(0);
    BOOST_TEST(shop.inputs.empty());
    BOOST_TEST(shop.outputs.empty());
    BOOST_TEST_REQUIRE(shop.recipes.size() == 2u);
    BOOST_TEST(shop.recipes[1].inputs.at(1).amount == 20u);
    BOOST_TEST(shop.recipes[1].outputs.at(0).steps == 100u);
    BOOST_TEST(shop.recipes[1].outputs.at(1).steps == 300u);

    const civ::Content content(desc);
    const civ::CustomBuilding& barn = *content.GetBuilding(SHOP);
    BOOST_TEST_REQUIRE(barn.recipes.size() == 2u);
    BOOST_TEST((barn.product == CATTLE));
    BOOST_TEST((barn.GetAllProducts() == std::vector<GoodType>{CATTLE, MILK}));
    // Feed ist ein gemeinsamer Platz beider Gruppen, Pail nutzt nur die zweite
    const auto& inputs = barn.workDesc.inputs;
    BOOST_TEST_REQUIRE(inputs.size() == 2u);
    BOOST_TEST((inputs[0].wares == std::vector<GoodType>{FEED}));
    BOOST_TEST(inputs[0].IsUsedBy(0));
    BOOST_TEST(inputs[0].IsUsedBy(1));
    BOOST_TEST((inputs[1].wares == std::vector<GoodType>{PAIL}));
    BOOST_TEST(!inputs[1].IsUsedBy(0));
    BOOST_TEST(inputs[1].IsUsedBy(1));
    BOOST_TEST(inputs[1].GetAmount(0, 0) == 0u);
    BOOST_TEST(inputs[1].GetAmount(0, 1) == 20u);
}

BOOST_AUTO_TEST_CASE(OverlappingInputsBelongToTheFirstRecipe)
{
    // Erst Cattle, dann alle Tiere: Die zweite Gruppe nimmt die anderen Tiere
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(waresLua + shopLua("Shop", R"(recipes = {
    { inputs = { "Cattle" }, outputs = { "Meat", { "Hide", amount = 0.3 } } },
    { inputs = { { tags = "Beast", amounts = { Goat = 0.5 } } }, outputs = { "Meat" } },
})"),
                               desc));
    const civ::Content content(desc);
    const auto& inputs = content.GetBuilding(SHOP)->workDesc.inputs;
    BOOST_TEST_REQUIRE(inputs.size() == 2u);
    BOOST_TEST((inputs[0].wares == std::vector<GoodType>{CATTLE}));
    BOOST_TEST((inputs[1].wares == std::vector<GoodType>{GOAT}));
    BOOST_TEST(inputs[1].GetAmount(0, 1) == 50u);

    // Umgekehrt bliebe für die zweite Gruppe nichts übrig
    WorldDescription wrongOrder;
    BOOST_TEST_REQUIRE(loadLua(waresLua + shopLua("Shop", R"(recipes = {
    { inputs = { "Beast" }, outputs = { "Meat" } },
    { inputs = { "Cattle" }, outputs = { "Hide" } },
})"),
                               wrongOrder));
    BOOST_CHECK_THROW(civ::Content{wrongOrder}, GameDataError);
}

BOOST_FIXTURE_TEST_CASE(SeparateInputTakesWaresOfOtherRecipes, RecipeFixture)
{
    // Eigener Platz (separate): Die zweite Gruppe nimmt alle Tiere, auch Cattle der ersten. Die dritte bekommt davon
    // unabhängig Goat und teilt keinen Platz mit der zweiten. Wie die Fackel der WoodWorkshop: Harz ist Klebstoff für
    // Werkzeuge und Brennstoff für die Fackel
    init(R"(recipes = {
    { inputs = { "Cattle" }, outputs = { "Hide" } },
    { inputs = { { tags = "Beast", separate = true } }, outputs = { "Milk" } },
    { inputs = { "Goat" }, outputs = { "Feed" } },
})");
    const auto& inputs = civ::getActiveContent().GetBuilding(SHOP)->workDesc.inputs;
    BOOST_TEST_REQUIRE(inputs.size() == 3u);
    BOOST_TEST((inputs[0].wares == std::vector<GoodType>{CATTLE}));
    BOOST_TEST((inputs[1].wares == std::vector<GoodType>{CATTLE, GOAT}));
    BOOST_TEST((inputs[2].wares == std::vector<GoodType>{GOAT}));
    // Nur Milk wird gebraucht: Das Gebäude macht sie aus Cattle, die im Platz der zweiten Gruppe liegen
    setPaused(HIDE, true);
    setPaused(FEED, true);
    add(CATTLE, 4);
    placeShop();
    RTTR_EXEC_TILL(20000, inInventory(MILK) == 4u);
    BOOST_TEST(inInventory(CATTLE) == 0u);
    BOOST_TEST(inInventory(HIDE) == 0u);
}

BOOST_FIXTURE_TEST_CASE(SurplusGroupIsNoWayToItsProduct, RecipeFixture)
{
    // Wie das Slaughterhouse (Nutzer, 2027-01-01): Cattle ist Schlachtvieh, Goat ein Arbeitstier, das nur aus
    // Überschuss geschlachtet wird. Die KI plant damit keine Milk, sonst hielte sie sie für kostenlos
    init("recipes = { { inputs = { \"Cattle\" }, outputs = { \"Milk\" } }, "
         "{ inputs = { { tags = \"Goat\", surplusOnly = true } }, outputs = { \"Milk\" } } }",
         shopLua("OnlySurplus", "inputs = { { tags = \"Feed\", surplusOnly = true } }, outputs = { \"Hide\" }"));
    const civai::EconomyGraph& graph = world.GetDistributionData().graph;
    const std::vector<civai::Recipe> recipes = getRecipes(graph, SHOP);
    BOOST_TEST_REQUIRE(recipes.size() == 1u);
    BOOST_TEST(recipes[0].group == 0u);
    BOOST_TEST((recipes[0].inputWares == std::vector<GoodType>{CATTLE}));
    // Ein Gebäude, das nur Überschuss nimmt, behält seine Gruppe (Composter)
    BOOST_TEST(getRecipes(graph, getCustomBuilding(3)).size() == 1u);

    // Goat ist Überschuss: Der Shop verwertet sie
    nobUsual& shop = placeShop();
    add(GOAT, 3);
    setPaused(GOAT, true);
    RTTR_EXEC_TILL(10000, inInventory(MILK) == 1u);
    // Braucht niemand Milk, hält er an, obwohl noch Goats da sind
    setPaused(MILK, true);
    BOOST_TEST(shop.IsProductionStopped());
}

BOOST_AUTO_TEST_CASE(EveryShippedRecipeCanBeMade)
{
    // Die Daten des Spiels: Jedes Gebäude macht in jeder seiner Gruppen alle Produkte, wenn es Arbeiter, Werkzeuge und
    // nur die Waren und Vorkommen dieser Gruppe hat. Nicht dabei sind Minen, Steinhaufen und Gäste auf Bäumen. Ein Hof
    // bekommt seine ersten Tiere aus dem Lager
    WorldDescription desc;
    {
        GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
        BOOST_TEST_REQUIRE(loader.Load());
    }
    // Kurze Arbeitsschritte: Ein Yak braucht hier 30 davon, und bis dahin soll niemand verhungern
    for(WorkshopDesc& workshop : desc.workshops)
    {
        workshop.waitTime = 20;
        workshop.workTime = 50;
    }
    const civ::TechTree shipped(desc);
    const civ::Content& content = shipped.GetContent();
    const auto nameOf = [&content](const GoodType good) {
        const civ::CustomWare* ware = content.GetWare(good);
        return ware ? ware->name : civ::getIdentifier(good);
    };
    unsigned numRecipes = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const civ::Products* const made = content.IsUsed(bld) ? content.GetProducts(bld) : nullptr;
        const civ::LuaWork* const work = made ? content.GetLuaWork(bld) : nullptr;
        // Köhler und Brunnen brauchen Gelände und Wasser
        if(!made || !made->HasProduct() || bld == BuildingType::Charburner || bld == BuildingType::Well
           || (work && work->IsMine()))
            continue;
        const auto numGroups = std::max<std::size_t>(1u, made->recipes.size());
        for(unsigned recipe = 0; recipe < numGroups; ++recipe)
        {
            // Je Produkt: diese Ware, oder bei Wissensmedien eine von mehreren
            std::vector<std::vector<GoodType>> products;
            if(made->recipes.empty())
                products = {{made->GetAllProducts().front()}};
            else
            {
                for(const civ::RecipeProduct& product : made->recipes[recipe].products)
                    products.push_back(product.media.empty() ? std::vector<GoodType>{product.ware} : product.media);
            }
            // Vorkommen dieser Gruppe
            const bool takesObject = work && (work->IsCollector() || work->IsPlanter());
            const unsigned object = !takesObject        ? 0u :
                                    work->IsCollector() ? work->GetCollectObject(recipe) :
                                                          work->GetPlantObject(recipe);
            if(takesObject && (object == civ::STONE_PILES || content.GetMapObjects()[object].guest))
                continue;
            RecipeFixture game;
            game.ggs.setSelection(AddonId::CIVILIZATION, 1);
            game.ggs.setSelection(AddonId::LEATHER, 1);
            GameWorld& world = game.world;
            world.SetTechTree(std::make_unique<civ::TechTree>(desc));
            // Ohne Eingänge oder nur aus Überschuss (Composter)
            const auto& inputs = BLD_WORK_DESC[bld].inputs;
            if(!takesObject
               && std::all_of(inputs.begin(), inputs.end(), [](const InputSlot& slot) { return slot.surplusOnly; }))
                break;
            BOOST_TEST_CONTEXT(civ::getIdentifier(bld)
                               << ", group " << recipe + 1u << ": " << nameOf(products.front().front()))
            {
                civ::startGame(world);
                for(unsigned tech = 0; tech < world.GetTechTree().GetTechs().size(); ++tech)
                    civ::completeResearch(world, 0, tech);
                // Alle anderen Produkte sind angehalten, auch die übrigen dieser Gruppe: Sie entstehen trotzdem mit
                std::vector<std::pair<GoodType, civ::WareSetting>> settings;
                for(const GoodType good : made->GetAllProducts())
                {
                    civ::WareSetting setting = game.distribution().GetSetting(good);
                    setting.autoPause = false;
                    setting.paused = !helpers::contains(products.front(), good);
                    settings.emplace_back(good, setting);
                }
                BOOST_TEST_REQUIRE(game.SetWareDistribution(settings));
                PeopleCounts people;
                people[Job::Helper] = 5;
                game.hq().AddToInventory(people, true);
                for(const auto& slot : content.GetBuildingTools(bld).slots)
                    game.add(slot.wares.back(), 2);
                for(const InputSlot& slot : BLD_WORK_DESC[bld].inputs)
                {
                    // Zuchttiere nur von der Art dieser Gruppe
                    if(slot.breeding ? slot.breed == work->GetBreedOf(recipe) : slot.IsUsedBy(recipe))
                        game.add(slot.wares.front(), 100);
                }
                civ::updateDistribution(world, 0);
                const MapPoint pos = world.MakeMapPoint(game.hqPos + Position(4, 2));
                for(unsigned i = 0; takesObject && i < 4u; ++i)
                {
                    const MapPoint pt = world.MakeMapPoint(pos + Position(static_cast<int>(i) - 2, 3));
                    if(world.GetNO(pt)->GetType() == NodalObjectType::Nothing)
                        world.SetNO(pt, new noDeposit(pt, object, content.GetMapObjects()[object].sizes - 1u));
                }
                BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
                BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
                game.connect(pos);
                const auto count = [&game](const std::vector<GoodType>& wares) {
                    unsigned result = 0;
                    for(const GoodType good : wares)
                        result += game.inInventory(good);
                    return result;
                };
                std::vector<unsigned> before;
                for(const auto& wares : products)
                    before.push_back(count(wares));
                const auto isMade = [&](const unsigned i) { return count(products[i]) > before[i]; };
                rttr_exec_till_ct_gf(game.em, 40000, [&]() {
                    for(unsigned i = 0; i < products.size(); ++i)
                    {
                        if(!isMade(i))
                            return false;
                    }
                    return true;
                });
                for(unsigned i = 0; i < products.size(); ++i)
                {
                    BOOST_TEST_INFO(nameOf(products[i].front()));
                    BOOST_TEST(isMade(i));
                }
                ++numRecipes;
            }
        }
    }
    BOOST_TEST(numRecipes > 100u);
}

BOOST_AUTO_TEST_CASE(InvalidRecipes)
{
    // Fehler beim Lesen
    for(const std::string& fields : {
          std::string(R"(recipes = { })"),
          std::string(R"(recipes = { "Feed" })"),
          std::string(R"(recipes = { { inputs = { "Feed" } } })"),
          std::string(R"(recipes = { { outputs = { } } })"),
          std::string(R"(recipes = { { outputs = { "Milk" }, typo = 1 } })"),
          // recipes ersetzt inputs, outputs und inheritProperties
          std::string(R"(inputs = { "Feed" }, recipes = { { outputs = { "Milk" } } })"),
          std::string(R"(outputs = { "Milk" }, recipes = { { outputs = { "Milk" } } })"),
          std::string(R"(inheritProperties = true, recipes = { { outputs = { "Milk" } } })"),
          // steps oder amount, Grenzen, unbekanntes Feld
          std::string(R"(recipes = { { outputs = { { "Milk", steps = 2, amount = 0.5 } } } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", amount = 0 } } } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", amount = 8.1 } } } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", per = "Cattle" } } } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", technology = 5 } } } })"),
          // Eine feste Menge gibt es nur in einer Gruppe
          std::string(R"(outputs = { "Milk", { "Pail", amount = 0.9 } })"),
          // Nebenprodukte: nur in einer Gruppe und nie als erstes Produkt
          std::string(R"(outputs = { "Milk", { "Pail", byproduct = true } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", byproduct = true }, "Cattle" } } })"),
          std::string(R"(recipes = { { outputs = { "Milk", { "Cattle", byproduct = 1 } } } })"),
          // wildOnly: nur Plantagen, mit eigenem Objekt und ohne Eingänge
          std::string(R"(recipes = { { wildOnly = true, outputs = { "Milk" } } })"),
          std::string(
            R"(collect = { radius = 3 }, recipes = { { object = "Bush", wildOnly = true, outputs = { "Milk" } } })"),
          std::string(R"(plant = { radius = 3 }, recipes = { { object = "Bush", wildOnly = true, inputs = { "Feed" },
    outputs = { "Milk" } } })"),
        })
    {
        WorldDescription desc;
        BOOST_TEST_INFO(fields);
        BOOST_TEST(!loadLua(waresLua + shopLua("Shop", fields), desc));
    }
    // Fehler im Inhalt
    const std::string mapObject = R"(rttr:AddMapObject{ name = "Bush", sizes = 2, look = "Granite1", growTime = 10 })";
    for(const std::string& fields : {
          std::string(R"(recipes = { { outputs = { "Unknown" } } })"),
          std::string(R"(recipes = { { inputs = { "Unknown" }, outputs = { "Milk" } } })"),
          // Ein Produkt ist genau eine Ware, jede nur einmal
          std::string(R"(recipes = { { outputs = { "Beast" } } })"),
          std::string(R"(recipes = { { outputs = { "Milk", { "Milk", steps = 2 } } } })"),
          std::string(R"(recipes = { { outputs = { { "Milk", technology = "unknown" } } } })"),
          std::string(R"(outputs = { { "Milk", technology = "unknown" } })"),
          // Sammler und Plantagen haben genau eine Gruppe
          std::string(R"(plant = { object = "Bush", radius = 3 },
    recipes = { { outputs = { "Milk" } }, { outputs = { "Cattle" } } })"),
        })
    {
        WorldDescription desc;
        BOOST_TEST_INFO(fields);
        BOOST_TEST_REQUIRE(loadLua(waresLua + mapObject + shopLua("Shop", fields), desc));
        BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
    }
    // Auch die Gruppe eines Sammlers darf Eingänge haben (Nutzer, 2026-12-23), aber es gibt nur eine Gruppe
    WorldDescription builtin;
    BOOST_TEST_REQUIRE(loadLua(waresLua + R"(rttr:SetBuilding{ name = "Quarry",
    recipes = { { inputs = { "Feed" }, outputs = { "Stones" } } } })",
                               builtin));
    BOOST_CHECK_NO_THROW(civ::Content{builtin});
    WorldDescription twoGroups;
    BOOST_TEST_REQUIRE(loadLua(waresLua + R"(rttr:SetBuilding{ name = "Quarry",
    recipes = { { inputs = { "Feed" }, outputs = { "Stones" } }, { outputs = { "Stones" } } } })",
                               twoGroups));
    BOOST_CHECK_THROW(civ::Content{twoGroups}, GameDataError);
}

BOOST_FIXTURE_TEST_CASE(EveryStepMakesAllProducts, RecipeFixture)
{
    // Nur die Milch-Gruppe: 6 Schritte machen 6 Milk und 2 Cattle und brauchen 6 Feed und 2 Pail (0,2 je Schritt)
    init(R"(recipes = { { inputs = { "Feed", { tags = "Vessel", amount = 0.2 } },
        outputs = { "Milk", { "Cattle", steps = 3 } } } })");
    add(FEED, 6);
    add(PAIL, 2);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 6u);
    BOOST_TEST(inInventory(CATTLE) == 2u);
    BOOST_TEST(inInventory(PAIL) == 0u);
}

BOOST_FIXTURE_TEST_CASE(FixedAmountIgnoresTheOutputRatio, RecipeFixture)
{
    // Wie die Küche: 3 Mahlzeiten je Schritt, aber nur 0,9 Eimer je Schritt (F-126). 10 Schritte: 30 und 9
    init(R"(outputRatio = 3, recipes = { { inputs = { "Feed" }, outputs = { "Milk", { "Pail", amount = 0.9 } } } })");
    add(FEED, 10);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(30000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 30u);
    BOOST_TEST(inInventory(PAIL) == 9u);
}

BOOST_FIXTURE_TEST_CASE(TheRecipeWithTheHighestWorthIsChosen, RecipeFixture)
{
    init(barnRecipes);
    add(FEED, 5);
    add(PAIL, 5);
    // Milch ist viel wert, Vieh nichts: die zweite Gruppe
    setScarcity(MILK, 10000);
    setScarcity(CATTLE, 100);
    nobUsual& shop = placeShop();
    BOOST_TEST(shop.GetNumRecipes() == 2u);
    BOOST_TEST(civ::calcRecipeWorth(world, shop, 1) > civ::calcRecipeWorth(world, shop, 0));
    // Er holt für den nächsten Schritt auch einen Eimer
    RTTR_EXEC_TILL(4000, shop.GetNumWares(0) + inInventory(MILK) >= 1u && shop.GetNumWares(1) > 0u);
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) >= 4u);
    const unsigned numMilk = inInventory(MILK), numCattle = inInventory(CATTLE);

    // Umgekehrt: die erste Gruppe, auch wenn Eimer da sind
    setScarcity(MILK, 100);
    setScarcity(CATTLE, 10000);
    BOOST_TEST(civ::calcRecipeWorth(world, shop, 0) > civ::calcRecipeWorth(world, shop, 1));
    add(PAIL, 5);
    add(FEED, 4);
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == numMilk);
    BOOST_TEST(inInventory(CATTLE) == numCattle + 4u);
}

BOOST_FIXTURE_TEST_CASE(OnlyRecipesWithTheirInputs, RecipeFixture)
{
    // Milch ist mehr wert, aber es gibt keine Eimer: Das Gebäude wartet nicht, es macht die erste Gruppe
    init(barnRecipes);
    setScarcity(MILK, 10000);
    setScarcity(CATTLE, 1000);
    add(FEED, 4);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 0u);
    BOOST_TEST(inInventory(CATTLE) == 4u);
}

BOOST_FIXTURE_TEST_CASE(OrderedProductsFirst, RecipeFixture)
{
    // Vieh ist mehr wert, bestellt sind 2 Milch: erst die zweite Gruppe, bis die Bestellung fertig ist
    init(barnRecipes);
    setScarcity(MILK, 100);
    setScarcity(CATTLE, 10000);
    add(PAIL, 3);
    nobUsual& shop = placeShop();
    civ::updateDistribution(world, 0);
    this->ChangeWareOrders(MILK, 2);
    BOOST_TEST_REQUIRE(distribution().GetOrders(MILK) == 2u);
    RTTR_EXEC_TILL(4000, shop.HasWorker());
    add(FEED, 5);
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(distribution().GetOrders(MILK) == 0u);
    BOOST_TEST(inInventory(MILK) == 2u);
    // 3 Schritte der ersten Gruppe, aus der zweiten 2/3 eines Stücks (jede Gruppe spart für sich)
    BOOST_TEST(inInventory(CATTLE) == 3u);
}

BOOST_FIXTURE_TEST_CASE(NoInputsForUnwantedRecipes, RecipeFixture)
{
    // Milch und Vieh angehalten: Das Gebäude steht. Nur Milch angehalten: Es arbeitet mit der ersten Gruppe und
    // bestellt keine Eimer (die zweite Gruppe ist wegen des Viehs noch gewollt)
    init(R"(recipes = {
    { inputs = { "Feed" }, outputs = { "Cattle" } },
    { inputs = { "Vessel" }, outputs = { "Milk" } },
})");
    add(FEED, 3);
    add(PAIL, 6);
    setPaused(MILK, true);
    nobUsual& shop = placeShop();
    BOOST_TEST(civ::isRecipeWanted(world, shop, 0));
    BOOST_TEST(!civ::isRecipeWanted(world, shop, 1));
    BOOST_TEST(!shop.IsInputNeeded(1));
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(CATTLE) == 3u);
    BOOST_TEST(shop.GetNumWares(1) == 0u);
    BOOST_TEST(inInventory(PAIL) == 6u);
    BOOST_TEST(!shop.IsProductionStopped());
    setPaused(CATTLE, true);
    BOOST_TEST(shop.IsProductionStopped());
    // Milch wieder gewollt: Es holt Eimer und arbeitet mit der zweiten Gruppe
    setPaused(MILK, false);
    BOOST_TEST(!shop.IsProductionStopped());
    RTTR_EXEC_TILL(20000, inInventory(PAIL) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 6u);
}

BOOST_FIXTURE_TEST_CASE(MediumOfTheRegulatorAndTheOtherProducts, RecipeFixture)
{
    // Wie die PapyrusPress: je Schritt eins der Medien nach dem Regler "Wissen", dazu 0,5 Eimer
    init(R"(recipes = { { inputs = { "Feed" }, outputs = { "Scroll", { "Pail", amount = 0.5 } } } })");
    add(FEED, 12);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(30000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(SCROLL_L) + inInventory(SCROLL_I) == 12u);
    BOOST_TEST(inInventory(SCROLL_L) > 0u);
    BOOST_TEST(inInventory(SCROLL_I) > 0u);
    BOOST_TEST(inInventory(PAIL) == 6u);
}

BOOST_FIXTURE_TEST_CASE(MediaStopWhenAllTechnologiesAreCovered, RecipeFixture)
{
    // F-152 „Wissensmedien als Überschuss“ (Nutzer 2026-12-23): Die einzige offene Technologie kostet 3 IWP. Medien mit
    // LWP braucht niemand, Medien mit IWP nur, bis die Punkte reichen. Ein Medium zählt im Hauptquartier halb
    init(R"(recipes = { { inputs = { "Feed" }, outputs = { "Scroll" } } })",
         "rttr:AddTechnology{ name = \"writing\", title = \"Writing\", knowledge = { IWP = 3 } }\n");
    const civ::KnowledgePoints open = civ::getOpenKnowledge(world, 0);
    BOOST_TEST(open[civ::KnowledgeType::Industry] == 30);
    BOOST_TEST(open[civ::KnowledgeType::Agriculture] == 0);
    BOOST_TEST(distribution().IsUnwanted(SCROLL_L));
    BOOST_TEST(!distribution().IsUnwanted(SCROLL_I));
    add(FEED, 20);
    nobUsual& shop = placeShop();
    // Im Spiel rechnet die Gesamtverteilung alle DISTRIBUTION_INTERVAL neu, hier der Test
    const auto runGame = [&](const unsigned numGFs) {
        for(unsigned gf = 0; gf < numGFs; gf += civ::DISTRIBUTION_INTERVAL)
        {
            RTTR_SKIP_GFS(civ::DISTRIBUTION_INTERVAL);
            civ::updateDistribution(world, 0);
        }
    };
    runGame(10000);
    BOOST_TEST(shop.IsProductionStopped());
    BOOST_TEST(inInventory(SCROLL_I) >= 6u);
    BOOST_TEST(inInventory(SCROLL_L) == 0u);
    // Reichen die Punkte, steht das Gebäude. Der Schritt, der schon lief, kommt noch dazu
    BOOST_TEST(inInventory(SCROLL_I) <= 9u);
    BOOST_TEST(inInventory(FEED) >= 11u);
    BOOST_TEST(distribution().IsUnwanted(SCROLL_I));
}

BOOST_FIXTURE_TEST_CASE(MediaAreWorthMoreWhileKnowledgeIsMissing, RecipeFixture)
{
    // F-157 „Wert der Wissensmedien“ (Nutzer 2026-12-23): Die Werkstatt macht aus Feed Hide oder ein Medium. Solange
    // der laufenden Forschung IWP fehlen, ist das Medium knapp und viel wert, sonst fast nichts
    init(
      R"(recipes = { { inputs = { "Feed" }, outputs = { "Hide" } }, { inputs = { "Feed" }, outputs = { "Scroll" } } })",
      "rttr:AddTechnology{ name = \"writing\", title = \"Writing\", knowledge = { IWP = 12 } }\n");
    const auto update = [&]() {
        // Die Knappheit ist das Mittel der letzten Rechnungen
        for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0);
    };
    const civ::WareValues& worths = distribution().GetWorths();
    nobUsual& shop = placeShop();
    // Keine laufende Forschung: der niedrigste Wert, die Werkstatt macht lieber Hide
    setScarcity(HIDE, 1000);
    update();
    BOOST_TEST(worths.GetScarcity(SCROLL_I) == civ::MIN_SCARCITY);
    BOOST_TEST(worths.GetScarcity(SCROLL_L) == civ::MIN_SCARCITY);
    BOOST_TEST(civ::calcRecipeWorth(world, shop, 0) > civ::calcRecipeWorth(world, shop, 1));

    // Forschung ohne Wissenspunkte: 12 IWP fehlen, LWP nicht. 6 Baustellen wären zu viel, hier kommt nur, was die
    // Werkstatt nach ihrer Arbeitszeit macht
    const auto writing = world.GetTechTree().find("writing");
    BOOST_TEST_REQUIRE(writing.has_value());
    world.GetPlayer(0).GetResearch().SetCurrent(*writing);
    update();
    const unsigned scarcity = worths.GetScarcity(SCROLL_I);
    BOOST_TEST(scarcity > civ::MIN_SCARCITY);
    BOOST_TEST(worths.GetScarcity(SCROLL_L) == civ::MIN_SCARCITY);

    // 12 Medien im Lager bringen 6 Punkte: Es fehlt noch die Hälfte, die Knappheit ist halb so groß
    add(SCROLL_I, 12);
    update();
    BOOST_TEST(worths.GetScarcity(SCROLL_I) >= scarcity / 2 - 2);
    BOOST_TEST(worths.GetScarcity(SCROLL_I) <= scarcity / 2 + 2);
    // Nichts fehlt mehr
    add(SCROLL_I, 12);
    update();
    BOOST_TEST(worths.GetScarcity(SCROLL_I) == civ::MIN_SCARCITY);
}

BOOST_FIXTURE_TEST_CASE(ScarcityOfKnowledgePoints, RecipeFixture)
{
    // Punkte der Baustellen kommen dazu: 12 IWP fehlen, 1 Baustelle bringt 4 → 3
    init(R"(knowledge = { IWP = 4 }, outputs = { "Scroll" }, inputs = { "Feed" })",
         "rttr:AddTechnology{ name = \"writing\", title = \"Writing\", knowledge = { IWP = 12 } }\n"
           + shopLua("House", "knowledge = { IWP = 4 }, outputs = { \"Goat\" }"));
    world.GetPlayer(0).GetResearch().SetCurrent(*world.GetTechTree().find("writing"));
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    const civ::WareValues& worths = distribution().GetWorths();
    // Nichts kommt dazu: die höchste Knappheit
    BOOST_TEST(worths.GetScarcity(SCROLL_I) == civ::MAX_SCARCITY);
    world.SetBuildingSite(getCustomBuilding(3), world.MakeMapPoint(hqPos + Position(4, 2)), 0);
    BOOST_TEST_REQUIRE(world.GetPlayer(0).GetBuildingRegister().GetBuildingSites().size() == 1u);
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(worths.GetScarcity(SCROLL_I) == 3000u);
}

BOOST_FIXTURE_TEST_CASE(MediaFollowTheMissingPoints, RecipeFixture)
{
    // T90 „Wissensmedien nach Bedarf“ (Nutzer 2026-12-26): Der laufenden Forschung fehlen nur IWP
    init(
      R"(recipes = { { inputs = { "Feed" }, outputs = { "Scroll" } }, { inputs = { "Feed" }, outputs = { "Hide" } } })",
      "rttr:AddTechnology{ name = \"writing\", title = \"Writing\", knowledge = { IWP = 12 } }\n"
      "rttr:AddTechnology{ name = \"farming\", title = \"Farming\", knowledge = { LWP = 36 } }\n");
    nobUsual& shop = placeShop();
    const auto updateAll = [this]() {
        for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0);
    };
    using Type = civ::KnowledgeType;
    const auto getWeights = [this]() {
        const std::vector<unsigned> weights = civ::getMediaWeights(
          world, 0, {SCROLL_L, SCROLL_I}, {Type::Agriculture, Type::Industry}, [](GoodType) { return true; });
        BOOST_TEST_REQUIRE(weights.size() == 2u);
        return std::make_pair(weights[0], weights[1]);
    };
    // Ohne Forschung fehlt nichts: beide, nach den Punkten für alle offenen Technologien (36 LWP und 12 IWP)
    updateAll();
    BOOST_TEST(distribution().GetScarcity(SCROLL_L) == civ::MIN_SCARCITY);
    BOOST_TEST(getWeights().first == 3u * getWeights().second);
    BOOST_TEST(getWeights().second > 0u);

    world.GetPlayer(0).GetResearch().SetCurrent(*world.GetTechTree().find("writing"));
    updateAll();
    // Die Werkstatt könnte in 10 Minuten mehr als 12 Schriftrollen machen: „Needed“ liegt unter x1, aber über dem der
    // anderen Schriftrolle, die niemand braucht
    BOOST_TEST(distribution().GetScarcity(SCROLL_L) == civ::MIN_SCARCITY);
    BOOST_TEST(distribution().GetScarcity(SCROLL_I) > 2u * civ::MIN_SCARCITY);
    BOOST_TEST((distribution().GetState(SCROLL_I) == civ::WareDistState::Valued));
    BOOST_TEST(getWeights().first == 0u);
    BOOST_TEST(getWeights().second > 0u);
    // Die Gruppe mit der Schriftrolle ist mehr wert als die andere. Vom Feed bleibt ihr nicht mehr als vorher: Ihn
    // braucht nur diese Werkstatt, sein Preis steigt mit
    const civ::WareValues& worths = distribution().GetWorths();
    BOOST_TEST(worths.GetWorth(SCROLL_I) > 2 * worths.GetWorth(SCROLL_L));
    BOOST_TEST(civ::calcRecipeWorth(world, shop, 0) > civ::calcRecipeWorth(world, shop, 1));

    // Der Spieler kann ein Medium bestellen oder anhalten wie jede Ware
    BOOST_TEST_REQUIRE(this->ChangeWareOrders(SCROLL_L, 1));
    BOOST_TEST(getWeights().first > 0u);
    BOOST_TEST(getWeights().second == 0u);
    BOOST_TEST_REQUIRE(this->ChangeWareOrders(SCROLL_L, -1));
    setPaused(SCROLL_I, true);
    updateAll();
    BOOST_TEST(getWeights().first > 0u);
    BOOST_TEST(getWeights().second == 0u);
}

BOOST_FIXTURE_TEST_CASE(MediaOnlyFromSpareInputs, RecipeFixture)
{
    // T90: Fehlen der Forschung keine Punkte, entsteht ein Medium nur aus Eingängen, die niemand anderem fehlen, wie
    // der Werkzeugvorrat (F-210). Hier fehlt dem Eater Feed
    init(R"(outputs = { "Scroll" }, inputs = { "Feed" })",
         "rttr:AddTechnology{ name = \"writing\", title = \"Writing\", knowledge = { IWP = 12, LWP = 12 } }\n"
           + shopLua("Eater", "inputs = { \"Feed\" }, outputs = { \"Goat\" }"));
    placeShop();
    BuildingFactory::CreateBuilding(world, getCustomBuilding(3), world.MakeMapPoint(hqPos + Position(-4, 2)), 0,
                                    Nation::Romans);
    const auto updateAll = [this]() {
        for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0);
    };
    updateAll();
    BOOST_TEST_REQUIRE(distribution().GetScarcity(FEED) > civ::SCARCITY_UNIT);
    BOOST_TEST((distribution().GetState(SCROLL_I) == civ::WareDistState::SavesInputs));
    // Die Forschung braucht IWP und LWP: Beide werden gemacht
    world.GetPlayer(0).GetResearch().SetCurrent(*world.GetTechTree().find("writing"));
    updateAll();
    BOOST_TEST((distribution().GetState(SCROLL_I) == civ::WareDistState::Valued));
    BOOST_TEST((distribution().GetState(SCROLL_L) == civ::WareDistState::Valued));
}

BOOST_FIXTURE_TEST_CASE(OutputsAfterATechnology, RecipeFixture)
{
    // outputs ohne Gruppen: Milk erst nach der Technologie. Vorher macht die Werkstatt nur Cattle
    init(R"(inputs = { "Feed" }, outputs = { "Cattle", { "Milk", technology = "tech" } })");
    BOOST_TEST(
      (world.GetTechTree().get(0).unlockedProducts == std::vector<std::pair<BuildingType, GoodType>>{{SHOP, MILK}}));
    setScarcity(MILK, 10000);
    setScarcity(CATTLE, 100);
    add(FEED, 4);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 0u);
    BOOST_TEST(inInventory(CATTLE) == 4u);
    BOOST_TEST((distribution().GetState(MILK) == civ::WareDistState::NoBuilding));
    civ::completeResearch(world, 0, 0);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(MILK) != civ::WareDistState::NoBuilding));
    add(FEED, 4);
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(shop));
    BOOST_TEST(inInventory(MILK) == 4u);
}

BOOST_FIXTURE_TEST_CASE(StoppedWithoutAnyResearchedProduct, RecipeFixture)
{
    // Das einzige Produkt braucht eine Technologie: Das Gebäude steht und verbraucht nichts, bis sie erforscht ist
    init(R"(inputs = { "Feed" }, outputs = { { "Milk", technology = "tech" } })");
    add(FEED, 3);
    nobUsual& shop = placeShop();
    BOOST_TEST(shop.IsProductionStopped());
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(inInventory(FEED) == 3u);
    BOOST_TEST(inInventory(MILK) == 0u);
    civ::completeResearch(world, 0, 0);
    BOOST_TEST(!shop.IsProductionStopped());
    RTTR_EXEC_TILL(20000, inInventory(MILK) == 3u);
}

BOOST_FIXTURE_TEST_CASE(SerializeRecipes, RecipeFixture)
{
    // Während eines Schritts: die Gruppe, das Gesparte und die vorausbezahlten Eimer bleiben
    init(barnRecipes);
    setScarcity(MILK, 10000);
    setScarcity(CATTLE, 100);
    add(PAIL, 1);
    nobUsual& shop = placeShop();
    RTTR_EXEC_TILL(4000, shop.HasWorker() && shop.GetNumWares(1) == 1u);
    add(FEED, 3);
    RTTR_EXEC_TILL(8000, inInventory(MILK) == 1u && shop.is_working);
    BOOST_TEST_REQUIRE(shop.GetChosenRecipe().has_value());
    BOOST_TEST(*shop.GetChosenRecipe() == 1u);
    const MapPoint shopPos = shop.GetPos();

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    nobUsual& loaded = *world.GetSpecObj<nobUsual>(shopPos);
    BOOST_TEST_REQUIRE(loaded.GetChosenRecipe().has_value());
    BOOST_TEST(*loaded.GetChosenRecipe() == 1u);
    RTTR_EXEC_TILL(20000, inInventory(FEED) == 0u && isWaiting(loaded));
    // 3 Schritte mit einem Eimer: 3 Milch und das Vieh, für das alle 3 gespart haben
    BOOST_TEST(inInventory(MILK) == 3u);
    BOOST_TEST(inInventory(CATTLE) == 1u);
    BOOST_TEST(inInventory(PAIL) == 0u);
}

BOOST_FIXTURE_TEST_CASE(GraphHasOneRecipePerGroup, RecipeFixture)
{
    // So rechnet die KI: je Gruppe ein Rezept mit ihren Eingängen und Mengen, und eins für das ganze Gebäude
    init(barnRecipes);
    const civai::EconomyGraph graph(world);
    const std::vector<civai::Recipe> recipes = getRecipes(graph, SHOP);
    BOOST_TEST_REQUIRE(recipes.size() == 2u);
    BOOST_TEST((recipes[0].inputWares == std::vector<GoodType>{FEED}));
    BOOST_TEST((recipes[0].outputs == std::vector<GoodType>{CATTLE}));
    BOOST_TEST(recipes[0].byproducts.empty());
    BOOST_TEST((recipes[1].inputWares == std::vector<GoodType>{FEED, PAIL}));
    BOOST_TEST(recipes[1].inputs.at(1).amount == 20u);
    BOOST_TEST((recipes[1].outputs == std::vector<GoodType>{MILK}));
    BOOST_TEST((recipes[1].byproducts == std::vector<GoodType>{CATTLE}));
    BOOST_TEST((recipes[1].byproductAmounts == std::vector<unsigned>{33}));
    BOOST_TEST(graph.GetProducers(CATTLE).size() == 2u);
    BOOST_TEST(graph.GetProducers(MILK).size() == 1u);

    // Im Mittel beider Gruppen je Schritt: 1 Feed, 0,1 Pail, 0,5 Milk, 2/3 Cattle
    const civai::Recipe* building = graph.FindBuildingRecipe(SHOP);
    BOOST_TEST_REQUIRE(building);
    BOOST_TEST_REQUIRE(building->inputs.size() == 2u);
    BOOST_TEST(building->inputs[0].AmountOf(FEED) == 100u);
    BOOST_TEST(building->inputs[1].AmountOf(PAIL) == 10u);
    BOOST_TEST_REQUIRE((building->outputs == std::vector<GoodType>{CATTLE, MILK}));
    // Jedes der 2 Produkte bekommt die Hälfte der Schritte: Cattle kostet dann 0,75 davon, Milk 1
    BOOST_TEST(building->outputSteps[0] == 75u);
    BOOST_TEST(building->outputSteps[1] == 100u);
    unsigned numOfShop = 0;
    for(const civai::Recipe& recipe : graph.GetBuildingRecipes())
        numOfShop += recipe.building == SHOP ? 1u : 0u;
    BOOST_TEST(numOfShop == 1u);
}

BOOST_FIXTURE_TEST_CASE(GraphKnowsFixedAmounts, RecipeFixture)
{
    // Je Hauptprodukt: Bei 3 Milk je Schritt und 0,9 Pail je Schritt sind es 0,3 Pail je Milk
    init(R"(outputRatio = 3, recipes = { { inputs = { "Feed" },
    outputs = { "Milk", { "Pail", amount = 0.9 }, { "Hide", technology = "tech" } } } })");
    const civai::EconomyGraph graph(world);
    const std::vector<civai::Recipe> recipes = getRecipes(graph, SHOP);
    BOOST_TEST_REQUIRE(recipes.size() == 1u);
    BOOST_TEST((recipes[0].byproducts == std::vector<GoodType>{PAIL, HIDE}));
    BOOST_TEST((recipes[0].byproductAmounts == std::vector<unsigned>{30, 100}));
    BOOST_TEST((recipes[0].byproductTechs == std::vector<int>{-1, 0}));
}

BOOST_FIXTURE_TEST_CASE(ReturnedWaresDoNotKeepItRunning, RecipeFixture)
{
    // F-131 (Nutzer, 2026-12-22): Milk wird mit einem Pail gemacht, der Shop gibt den Pail zurück. Er entsteht nicht
    // neu, also hält er den Shop nicht am Laufen. Hide steckt in keinem Eingang: Sie hält ihn am Laufen
    init("recipes = { { inputs = { \"Feed\", \"Milk\" }, outputs = { \"Cattle\", { \"Pail\", amount = 0.9 }, "
         "{ \"Hide\", amount = 0.3 } } } }",
         shopLua("MilkMaker", "inputs = { \"Pail\" }, outputs = { \"Milk\" }"));
    const civ::BuildingProducts& products = civ::getBuildingProducts(world, SHOP);
    BOOST_TEST(products.IsOnlyReturned(PAIL));
    BOOST_TEST(products.IsReturned(0, PAIL));
    BOOST_TEST(!products.IsOnlyReturned(HIDE));
    BOOST_TEST(!products.IsOnlyReturned(CATTLE));
    const nobUsual& shop = placeShop();
    setPaused(CATTLE, true);
    BOOST_TEST(!shop.IsPausedByDistribution());
    setPaused(HIDE, true);
    BOOST_TEST(!distribution().IsUnwanted(PAIL));
    BOOST_TEST(shop.IsPausedByDistribution());
    // Auch eine Bestellung an Pail lässt ihn nicht arbeiten, eine an Hide schon
    BOOST_TEST(!civ::isRecipeWanted(world, shop, 0));
    this->ChangeWareOrders(PAIL, 5);
    BOOST_TEST(shop.IsPausedByDistribution());
    this->ChangeWareOrders(HIDE, 1);
    BOOST_TEST(!shop.IsPausedByDistribution());
    BOOST_TEST(civ::isRecipeWanted(world, shop, 0));
}

BOOST_FIXTURE_TEST_CASE(ByproductsDoNotKeepItRunning, RecipeFixture)
{
    // F-195 (Nutzer, 2027-01-01): Hide ist ein Nebenprodukt wie der Mist einer CowFarm. Es entsteht mit, aber nur
    // seinetwegen arbeitet der Shop nicht. Bestellt der Spieler es, arbeitet er weiter
    init(
      "recipes = { { inputs = { \"Feed\" }, outputs = { \"Cattle\", { \"Hide\", amount = 1, byproduct = true } } } }");
    const civ::BuildingProducts& products = civ::getBuildingProducts(world, SHOP);
    BOOST_TEST(products.IsOnlySideProduct(HIDE));
    BOOST_TEST(!products.IsOnlySideProduct(CATTLE));
    const nobUsual& shop = placeShop();
    BOOST_TEST(!shop.IsPausedByDistribution());
    add(FEED, 5);
    RTTR_EXEC_TILL(5000, inInventory(HIDE) == 3u && inInventory(CATTLE) == 3u);
    setPaused(CATTLE, true);
    BOOST_TEST(!distribution().IsUnwanted(HIDE));
    BOOST_TEST(shop.IsPausedByDistribution());
    BOOST_TEST(!civ::isRecipeWanted(world, shop, 0));
    this->ChangeWareOrders(HIDE, 1);
    BOOST_TEST(!shop.IsPausedByDistribution());
    BOOST_TEST(civ::isRecipeWanted(world, shop, 0));
    // Die KI sucht sich für Hide kein solches Gebäude
    const std::vector<civai::Recipe> recipes = getRecipes(world.GetDistributionData().graph, SHOP);
    BOOST_TEST_REQUIRE(recipes.size() == 1u);
    BOOST_TEST((recipes[0].sideProducts == std::vector<GoodType>{HIDE}));
}

BOOST_FIXTURE_TEST_CASE(ReturnedWareOfTheKindInUse, RecipeFixture)
{
    // Milk entsteht mit einem Gefäß (Vessel): Pail oder Gourd. Der Shop gibt laut Lua einen Pail zurück. Benutzt der
    // Spieler nur Gourds, kommen Gourds zurück, sonst entstünden aus ihnen Pails (Nutzer, 2027-01-01)
    init("recipes = { { inputs = { \"Milk\" }, outputs = { \"Cattle\", { \"Pail\", amount = 1 } } } }",
         "rttr:AddWare{ name = \"Gourd\", kind = \"Vessel\", look = \"Water\", transport = \"Water\" }\n"
           + shopLua("MilkMaker", "inputs = { \"Vessel\" }, outputs = { \"Milk\" }"));
    const GoodType gourd = getCustomGood(8);
    const BuildingType milkMaker = getCustomBuilding(3);
    BOOST_TEST_REQUIRE((world.GetTechTree().GetContent().FindGood("Gourd") == gourd));
    BOOST_TEST((civ::getReturnedWare(world, 0, PAIL, 1) == PAIL));
    GamePlayer& player = world.GetPlayer(0);
    player.CountUsedBy(milkMaker, gourd);
    BOOST_TEST((civ::getReturnedWare(world, 0, PAIL, 1) == gourd));
    placeShop();
    add(MILK, 3);
    RTTR_EXEC_TILL(5000, inInventory(CATTLE) == 3u);
    BOOST_TEST(inInventory(gourd) == 3u);
    BOOST_TEST(inInventory(PAIL) == 0u);
    // Beide in Gebrauch: nach ihrem Anteil gewürfelt. 1 zu 9: ungefähr jeder zehnte
    for(unsigned i = 0; i < 9; ++i)
        player.CountUsedBy(milkMaker, PAIL);
    unsigned numGourds = 0;
    for(unsigned i = 0; i < 1000; ++i)
        numGourds += civ::getReturnedWare(world, 0, PAIL, 1) == gourd ? 1u : 0u;
    BOOST_TEST(numGourds > 50u);
    BOOST_TEST(numGourds < 150u);
}

BOOST_FIXTURE_TEST_CASE(WildPlantsAreOnlyHarvested, RecipeFixture)
{
    // Wie das Grasland der GrainFarm (Nutzer, 2027-01-01): Meadow erntet der Shop, wo sie wild steht, pflanzt sie aber
    // nie, obwohl sie keinen Eingang hat. Crop pflanzt er mit Feed
    init("plant = { radius = 4 }, recipes = { { object = \"Meadow\", wildOnly = true, outputs = { \"Hide\" } }, "
         "{ object = \"Crop\", inputs = { \"Feed\" }, outputs = { \"Cattle\" } } }",
         "rttr:AddMapObject{ name = \"Meadow\", sizes = 2, look = \"Granite1\", growTime = 100, regrow = 3000 }\n"
         "rttr:AddMapObject{ name = \"Crop\", sizes = 2, look = \"Granite1\", growTime = 100 }\n");
    nobUsual& shop = placeShop();
    const auto countDeposits = [&](const unsigned objIdx) {
        unsigned result = 0;
        for(const MapPoint pt : world.GetPointsInRadius(shop.GetPos(), 4))
        {
            const auto* deposit = world.GetSpecObj<noDeposit>(pt);
            if(deposit && deposit->GetObjectIdx() == objIdx)
                ++result;
        }
        return result;
    };
    // Ohne Meadow im Umkreis gibt es diese Quelle hier nicht
    shop.UpdateSources();
    BOOST_TEST(!shop.HasSourceForRecipe(0));
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(countDeposits(0) == 0u);
    const MapPoint meadowPt = world.MakeMapPoint(shop.GetPos() + Position(3, 1));
    BOOST_TEST_REQUIRE((world.GetNO(meadowPt)->GetType() == NodalObjectType::Nothing));
    world.SetNO(meadowPt, new noDeposit(meadowPt, 0, 1));
    RTTR_EXEC_TILL(10000, inInventory(HIDE) == 2u);
    // Gemäht: Sie wächst nach und bleibt eine Quelle
    BOOST_TEST_REQUIRE(world.GetSpecObj<noDeposit>(meadowPt));
    BOOST_TEST(world.GetSpecObj<noDeposit>(meadowPt)->IsEmpty());
    shop.UpdateSources();
    BOOST_TEST(shop.HasSourceForRecipe(0));
    add(FEED, 4);
    RTTR_EXEC_TILL(10000, countDeposits(1) >= 2u);
    BOOST_TEST(countDeposits(0) == 1u);
    // Für die KI ist sie ein Vorkommen wie bei einem Sammler, kein Feld
    const std::vector<civai::Recipe> recipes = getRecipes(world.GetDistributionData().graph, SHOP);
    BOOST_TEST_REQUIRE(recipes.size() == 2u);
    BOOST_TEST((recipes[0].source.kind == civai::SourceKind::MapObject));
    BOOST_TEST((recipes[1].source.kind == civai::SourceKind::Plantable));
}

BOOST_AUTO_TEST_CASE(ShippedRecipes)
{
    // Die Daten des Spiels: Was bis 2026-12-22 in byproducts.lua stand, steht in recipes
    WorldDescription desc;
    GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::TechTree techTree(desc);
    const civ::Content& content = techTree.GetContent();
    const auto makes = [&](const std::string& building, const std::string& ware) {
        const auto bld = content.FindBuilding(building);
        const auto good = content.FindGood(ware);
        BOOST_TEST_REQUIRE((bld && good));
        const civ::Products* products = content.GetProducts(*bld);
        return products && !products->recipes.empty() && helpers::contains(products->GetAllProducts(), *good);
    };
    for(const auto& [building, ware] :
        std::vector<std::pair<std::string, std::string>>{{"Hunter", "Bones"},
                                                         {"Slaughterhouse", "Bones"},
                                                         {"Slaughterhouse", "Hide"},
                                                         {"Slaughterhouse", "Pelt"},
                                                         {"Slaughterhouse", "Tallow"},
                                                         {"CowFarm", "Manure"},
                                                         {"GoatFarm", "CowMilk"},
                                                         {"SheepFarm", "RichMilk"},
                                                         {"GrainFarm", "Hay"},
                                                         {"FiberFarm", "Ichu"},
                                                         {"VegetableFarm", "Calabash"},
                                                         {"GrainFarm", "Thatch"},
                                                         {"GrainFarm", "WheatSeed"},
                                                         {"GrainFarm", "CornSeed"},
                                                         {"VegetableFarm", "WarrigalGreensSeed"},
                                                         {"SheepFarm", "SheepWool"},
                                                         {"CowFarm", "CowMilk"},
                                                         {"FiberFarm", "HempSeed"},
                                                         {"Quarryy", "Obsidian"},
                                                         {"DiggingPit", "Loam"},
                                                         {"Mine", "Gold"},
                                                         {"SealHunter", "Meat"},
                                                         {"Kitchen", "WoodenBucket"},
                                                         {"Bakery", "WoodenBucket"},
                                                         {"PapyrusPress", "WoodenBucket"},
                                                         {"HoneyCollector", "Beeswax"},
                                                         {"WoodWorkshop", "Torch"},
                                                         {"WoodWorkshop", "Bellows"},
                                                         {"Pottery", "ClayTabletLWP"},
                                                         {"PitchBoiler", "BoneGlue"},
                                                         {"Tannery", "ParchmentIWP"},
                                                         {"Kitchen", "Cheese"},
                                                         {"CordageShop", "QuipuMWP"},
                                                         {"Woodcutter", "BirchBark"},
                                                         {"Woodcutter", "Sago"},
                                                         {"Hunter", "WolfSkin"},
                                                         {"Hunter", "Ivory"},
                                                         {"FruitPicker", "KolaNut"},
                                                         {"FruitPicker", "Acorn"},
                                                         {"ResinTapper", "Latex"},
                                                         {"GrainFarm", "Rye"},
                                                         {"VegetableFarm", "TeaLeaves"},
                                                         {"FiberFarm", "Bamboo"},
                                                         {"PoultryFarm", "Feathers"},
                                                         {"WoodWorkshop", "WoodenArrow"}})
    {
        BOOST_TEST_INFO(building << " " << ware);
        BOOST_TEST(makes(building, ware));
    }
    // Die CowFarm nach dem Beispiel des Nutzers
    const auto cowFarm = content.FindBuilding("CowFarm");
    BOOST_TEST_REQUIRE(cowFarm.has_value());
    // 5 Rinderarten: Fleisch, Milch (außer beim Fleischrind) und Ochsen
    BOOST_TEST(content.GetProducts(*cowFarm)->recipes.size() == 14u);
    // Futter, Eimer, Wasser der Büffel und je Art ein Platz für 2 Zuchttiere (capture)
    const auto& cowInputs = content.GetBuilding(*cowFarm)->workDesc.inputs;
    BOOST_TEST(cowInputs.size() == 8u);
    BOOST_TEST(std::count_if(cowInputs.begin(), cowInputs.end(), [](const InputSlot& slot) { return slot.breeding; })
               == 5);
    BOOST_TEST(std::count_if(cowInputs.begin(), cowInputs.end(), [](const InputSlot& slot) { return slot.graze; })
               == 1);
    // Zusammengelegte Gebäude (T52): Die eingebauten, die sie ersetzen, gibt es nicht mehr
    for(const BuildingType bld : {BuildingType::Farm, BuildingType::GraniteMine, BuildingType::CoalMine,
                                  BuildingType::IronMine, BuildingType::GoldMine})
        BOOST_TEST(!content.IsUsed(bld));
    for(const std::string building : {"OreCollector", "DiggingPit", "Mine", "GrainFarm", "VegetableFarm", "FiberFarm"})
    {
        BOOST_TEST_INFO(building);
        const auto bld = content.FindBuilding(building);
        BOOST_TEST_REQUIRE(bld.has_value());
        BOOST_TEST(content.GetLuaWork(*bld)->HasSeveralSources());
    }
    // Die Fackel nimmt jeden brennbaren Stoff, auch Harz, das die Werkzeuge der WoodWorkshop als Klebstoff nehmen
    const auto woodWorkshop = content.FindBuilding("WoodWorkshop");
    BOOST_TEST_REQUIRE(woodWorkshop.has_value());
    for(const std::string ware : {"Resin", "Pitch", "Tar", "Bitumen", "BirchBark", "Beeswax"})
    {
        BOOST_TEST_INFO(ware);
        const auto good = content.FindGood(ware);
        BOOST_TEST_REQUIRE(good.has_value());
        BOOST_TEST(
          helpers::contains_if(content.GetBuilding(*woodWorkshop)->workDesc.inputs, [&](const InputSlot& slot) {
              return helpers::contains(slot.wares, *good) && slot.GetAmount(0, 10) == 50u;
          }));
    }
    // RodAndLine und Bow brauchen Rope, für die anderen Werkzeuge bleibt es trotzdem einer von mehreren "fastener"
    const auto rope = content.FindGood("Rope"), resin = content.FindGood("Resin");
    BOOST_TEST_REQUIRE((rope && resin));
    const auto takes = [&](const std::string& product, const GoodType ware) {
        const auto good = content.FindGood(product);
        BOOST_TEST_REQUIRE(good.has_value());
        const auto& recipes = content.GetProducts(*woodWorkshop)->recipes;
        for(unsigned r = 0; r < recipes.size(); ++r)
        {
            if(recipes[r].products.front().ware != *good)
                continue;
            return helpers::contains_if(
              content.GetBuilding(*woodWorkshop)->workDesc.inputs,
              [&](const InputSlot& slot) { return slot.IsUsedBy(r) && helpers::contains(slot.wares, ware); });
        }
        return false;
    };
    for(const std::string product : {"RodAndLine", "Bow"})
    {
        BOOST_TEST_INFO(product);
        BOOST_TEST((takes(product, *rope) && !takes(product, *resin)));
    }
    for(const std::string product : {"WoodenSpindle", "WoodenHammer", "WoodenPress", "CarryingFrame", "Handcart"})
    {
        BOOST_TEST_INFO(product);
        BOOST_TEST((takes(product, *rope) && takes(product, *resin)));
    }
}

BOOST_AUTO_TEST_SUITE_END()

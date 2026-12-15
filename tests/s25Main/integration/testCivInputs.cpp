// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

namespace bnw = boost::nowide;

// Inputs of workshops (civilization mode, rttr:AddWorkshop{ inputs }): a place for every ware of a tag query, also
// mixed, with an amount per work step and own places (storage)
BOOST_AUTO_TEST_SUITE(CivInputsSuite)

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

WareDesc makeWare(const std::string& name, const std::string& kind = "")
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    if(!kind.empty())
        desc.kind = {kind};
    desc.look = "Boards";
    desc.transport = "Boards";
    return desc;
}

/// Wares: Raw (0), Product (1), Fish2 and Meat2 (2, 3, both with the tag "Food2"). The shop makes Product from the
/// given inputs
WorldDescription makeDesc(std::vector<InputDesc> inputs, unsigned storage = 6)
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("Raw"));
    desc.wares.push_back(makeWare("Product"));
    desc.wares.push_back(makeWare("Fish2", "Food2"));
    desc.wares.push_back(makeWare("Meat2", "Food2"));
    WorkshopDesc shop;
    shop.name = "Shop";
    shop.title = "ShopTitle";
    shop.size = "small";
    shop.cost = {{{"Boards"}, 2}};
    shop.look = "Sawmill";
    shop.worker.title = "ShopWorker";
    shop.worker.look = "Carpenter";
    shop.inputs = std::move(inputs);
    shop.storage = storage;
    shop.outputs = {{"Product"}};
    shop.workTime = 40;
    desc.workshops.push_back(shop);
    return desc;
}

constexpr GoodType RAW = GoodType::Custom0;
const GoodType PRODUCT = getCustomGood(1);
const GoodType FISH2 = getCustomGood(2);
const GoodType MEAT2 = getCustomGood(3);
constexpr BuildingType SHOP = BuildingType::Custom0;

struct InputFixture : public WorldWithGCExecution1P
{
    void init(const WorldDescription& desc)
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
    }

    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned inInventory(GoodType good) { return world.GetPlayer(0).GetInventory()[good]; }

    MapPoint placeConnectedBuilding()
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + Position(4, 2));
        BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
    const nobUsual& shop(const MapPoint pos) { return *world.GetSpecObj<nobUsual>(pos); }
    bool isWaiting(const MapPoint pos)
    {
        const nobUsual& bld = shop(pos);
        return !bld.is_working && bld.GetWorker()
               && bld.GetWorker()->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped;
    }

    /// Give the wares, let the shop work until it used all of them and waits, and return the number of products
    unsigned produce(const std::vector<std::pair<GoodType, unsigned>>& wares)
    {
        for(const auto& [good, num] : wares)
            hq().AddToInventory(GoodCounts::make(good, num), true);
        const MapPoint bldPos = placeConnectedBuilding();
        RTTR_EXEC_TILL(4000, shop(bldPos).HasWorker());
        // The inventory counts the wares until they are used (also in the building and on their way)
        RTTR_EXEC_TILL(30000, numInInventory(wares) == 0u && isWaiting(bldPos));
        RTTR_SKIP_GFS(1000);
        return inInventory(PRODUCT);
    }
    unsigned numInInventory(const std::vector<std::pair<GoodType, unsigned>>& wares)
    {
        unsigned result = 0;
        for(const auto& entry : wares)
            result += inInventory(entry.first);
        return result;
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(InputsFromLua)
{
    const std::string base = R"(
rttr:AddWare{ name = "Raw", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Product", look = "Boards", transport = "Boards" }
rttr:AddWare{ name = "Fish2", kind = "Food2", look = "Fish", transport = "Fish" }
rttr:AddWare{ name = "Meat2", kind = "Food2", look = "Meat", transport = "Meat" }
rttr:AddWorkshop{ name = "Shop", size = "small", cost = { Boards = 2 }, look = "Sawmill",
    worker = { look = "Carpenter" }, inputs = { "Raw", { tags = "Food2", amount = 0.5, storage = 4 } },
    storage = 3, outputs = { "Product" }, workTime = 100 }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(base, desc));
    BOOST_TEST_REQUIRE(desc.workshops[0].inputs.size() == 2u);
    BOOST_TEST((desc.workshops[0].inputs[0].tags == TagQuery{"Raw"}));
    BOOST_TEST(desc.workshops[0].inputs[0].amount == 100u);
    BOOST_TEST(desc.workshops[0].inputs[0].storage == 0u);
    BOOST_TEST((desc.workshops[0].inputs[1].tags == TagQuery{"Food2"}));
    BOOST_TEST(desc.workshops[0].inputs[1].amount == 50u);
    BOOST_TEST(desc.workshops[0].inputs[1].storage == 4u);
    const civ::Content content(desc);
    const auto& inputs = content.GetBuilding(SHOP)->workDesc.inputs;
    BOOST_TEST_REQUIRE(inputs.size() == 2u);
    BOOST_TEST((inputs[0].wares == std::vector<GoodType>{RAW}));
    BOOST_TEST(inputs[0].amount == 100u);
    BOOST_TEST(inputs[0].storage == 3u); // The storage of the workshop
    BOOST_TEST((inputs[1].wares == std::vector<GoodType>{FISH2, MEAT2}));
    BOOST_TEST(inputs[1].amount == 50u);
    BOOST_TEST(inputs[1].storage == 4u);

    const auto replaced = [&base](const std::string& from, const std::string& to) {
        std::string result = base;
        const auto pos = result.find(from);
        BOOST_TEST_REQUIRE(pos != std::string::npos);
        return result.replace(pos, from.size(), to);
    };
    std::string elevenInputs = "inputs = { ";
    for(unsigned i = 0; i < 11; ++i)
        elevenInputs += "\"Raw\", ";
    elevenInputs += "}";
    for(const std::string& invalid :
        {replaced("outputs = { \"Product\" }", "consume = \"any\", outputs = { \"Product\" }"),
         replaced("amount = 0.5", "amount = 0"), replaced("amount = 0.5", "amount = -1"),
         replaced("amount = 0.5", "amount = 100"), replaced("storage = 4", "storage = 0"),
         replaced("storage = 4", "storage = 100"), replaced("amount = 0.5", "amount = 0.5, typo = 1"),
         replaced("inputs = { \"Raw\", { tags = \"Food2\", amount = 0.5, storage = 4 } }", elevenInputs)})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
    // 10 inputs are fine, overlapping inputs too
    std::string tenInputs = "inputs = { ";
    for(unsigned i = 0; i < 10; ++i)
        tenInputs += "\"Raw\", ";
    tenInputs += "}";
    {
        WorldDescription tenDesc;
        BOOST_TEST_REQUIRE(loadLua(
          replaced("inputs = { \"Raw\", { tags = \"Food2\", amount = 0.5, storage = 4 } }", tenInputs), tenDesc));
        BOOST_TEST(civ::Content(tenDesc).GetBuilding(SHOP)->workDesc.inputs.size() == 10u);
    }
    // More wares per step than the input holds
    {
        WorldDescription invalidDesc;
        BOOST_TEST_REQUIRE(loadLua(replaced("amount = 0.5", "amount = 5"), invalidDesc));
        BOOST_CHECK_THROW(civ::Content{invalidDesc}, GameDataError);
    }
}

BOOST_AUTO_TEST_CASE(AmountsPerTagFromLua)
{
    // Meat2 hat zusätzlich den Tag "Red"
    const std::string base = R"(
rttr:AddWare{ name = "Raw", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Product", look = "Boards", transport = "Boards" }
rttr:AddWare{ name = "Fish2", kind = "Food2", look = "Fish", transport = "Fish" }
rttr:AddWare{ name = "Meat2", kind = { "Food2", "Red" }, look = "Meat", transport = "Meat" }
rttr:AddWorkshop{ name = "Shop", size = "small", cost = { Boards = 2 }, look = "Sawmill",
    worker = { look = "Carpenter" }, inputs = { "Raw", { tags = "Food2", amount = 2, amounts = { Red = 0.5 } } },
    outputs = { "Product" }, workTime = 100 }
)";
    const auto replaced = [&base](const std::string& from, const std::string& to) {
        std::string result = base;
        const auto pos = result.find(from);
        BOOST_TEST_REQUIRE(pos != std::string::npos);
        return result.replace(pos, from.size(), to);
    };
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(base, desc));
        const auto& inputs = desc.workshops[0].inputs;
        BOOST_TEST_REQUIRE(inputs.size() == 2u);
        BOOST_TEST(inputs[0].amounts.empty());
        BOOST_TEST((inputs[1].amounts == std::vector<std::pair<std::string, unsigned>>{{"Red", 50u}}));
        const civ::Content content(desc);
        const auto& slots = content.GetBuilding(SHOP)->workDesc.inputs;
        BOOST_TEST_REQUIRE(slots.size() == 2u);
        // Ohne amounts bleibt die Liste leer, jede Ware verbraucht amount
        BOOST_TEST(slots[0].amounts.empty());
        BOOST_TEST(slots[0].GetAmount(0) == 100u);
        // Fish2 wie amount (2 je Schritt), Meat2 mit dem Tag Red 0.5
        BOOST_TEST((slots[1].wares == std::vector<GoodType>{FISH2, MEAT2}));
        BOOST_TEST(slots[1].amount == 200u);
        BOOST_TEST((slots[1].amounts == std::vector<uint16_t>{200, 50}));
        BOOST_TEST(slots[1].GetAmount(0) == 200u);
        BOOST_TEST(slots[1].GetAmount(1) == 50u);
    }
    {
        // Der Name einer Ware ist auch ein Tag; mehrere Einträge
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(replaced("amounts = { Red = 0.5 }", "amounts = { Fish2 = 0.25, Red = 1.5 }"), desc));
        BOOST_TEST((desc.workshops[0].inputs[1].amounts
                    == std::vector<std::pair<std::string, unsigned>>{{"Fish2", 25u}, {"Red", 150u}}));
        const civ::Content content(desc);
        BOOST_TEST((content.GetBuilding(SHOP)->workDesc.inputs[1].amounts == std::vector<uint16_t>{25, 150}));
    }
    // Fehler beim Lesen: keine Tabelle, leer, Schlüssel kein Tag, Menge 0, negativ, über 99, kein Zahlenwert
    for(const std::string& invalid :
        {replaced("amounts = { Red = 0.5 }", "amounts = 0.5"), replaced("amounts = { Red = 0.5 }", "amounts = { }"),
         replaced("amounts = { Red = 0.5 }", "amounts = { 0.5 }"),
         replaced("amounts = { Red = 0.5 }", "amounts = { Red = 0 }"),
         replaced("amounts = { Red = 0.5 }", "amounts = { Red = -1 }"),
         replaced("amounts = { Red = 0.5 }", "amounts = { Red = 100 }"),
         replaced("amounts = { Red = 0.5 }", "amounts = { Red = \"half\" }")})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
    // Fehler beim Auflösen der Tags: Tag trifft keine Ware des Eingangs, eine Ware mit zwei Tags aus amounts, mehr als
    // der Eingang hält (storage 6)
    for(const std::string& invalid : {replaced("amounts = { Red = 0.5 }", "amounts = { Blue = 0.5 }"),
                                      replaced("amounts = { Red = 0.5 }", "amounts = { Raw = 0.5 }"),
                                      replaced("amounts = { Red = 0.5 }", "amounts = { Red = 0.5, Meat2 = 0.25 }"),
                                      replaced("amounts = { Red = 0.5 }", "amounts = { Red = 7 }")})
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST_REQUIRE(loadLua(invalid, invalidDesc));
        BOOST_CHECK_THROW(civ::Content{invalidDesc}, GameDataError);
    }
}

BOOST_FIXTURE_TEST_CASE(OneWarePerStepByDefault, InputFixture)
{
    init(makeDesc({InputDesc{{"Raw"}}}));
    BOOST_TEST(produce({{RAW, 5}}) == 5u);
}

BOOST_FIXTURE_TEST_CASE(SeveralWaresPerStep, InputFixture)
{
    // 2 per step: 6 wares are 3 steps
    init(makeDesc({InputDesc{{"Raw"}, 200}}));
    BOOST_TEST(produce({{RAW, 6}}) == 3u);
}

BOOST_FIXTURE_TEST_CASE(PartOfAWarePerStep, InputFixture)
{
    // 0.5 per step: 1 ware in every 2nd step, taken in the first one. 3 wares are 6 steps
    init(makeDesc({InputDesc{{"Raw"}, 50}}));
    BOOST_TEST(produce({{RAW, 3}}) == 6u);
}

BOOST_FIXTURE_TEST_CASE(OneAndAHalfPerStep, InputFixture)
{
    // 1.5 per step: 2, 1, 2, 1 -> 6 wares are 4 steps
    init(makeDesc({InputDesc{{"Raw"}, 150}}));
    BOOST_TEST(produce({{RAW, 6}}) == 4u);
}

BOOST_FIXTURE_TEST_CASE(MixedInputTakesAnyOfItsWares, InputFixture)
{
    // One input for both foods: both are delivered into it and used, one per step
    init(makeDesc({InputDesc{{"Food2"}}}));
    BOOST_TEST(produce({{FISH2, 3}, {MEAT2, 3}}) == 6u);
}

BOOST_FIXTURE_TEST_CASE(EveryInputIsNeeded, InputFixture)
{
    // Raw and a food each step: 2 foods for 5 raw are 2 steps
    init(makeDesc({InputDesc{{"Raw"}}, InputDesc{{"Food2"}}}));
    hq().AddToInventory(GoodCounts::make(FISH2, 2), true);
    const MapPoint bldPos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(bldPos).HasWorker());
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(PRODUCT) == 0u);
    hq().AddToInventory(GoodCounts::make(RAW, 5), true);
    RTTR_EXEC_TILL(30000, inInventory(PRODUCT) == 2u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(PRODUCT) == 2u);
    BOOST_TEST(inInventory(RAW) == 3u);
}

BOOST_FIXTURE_TEST_CASE(AmountPerTagForOneWare, InputFixture)
{
    // Meat2 0.5 je Schritt, Fish2 wie amount 1: 2 Fische sind 2 Schritte, 2 Fleisch 4 Schritte
    init(makeDesc({InputDesc{{"Food2"}, 100, 0, {{"Meat2", 50}}}}));
    BOOST_TEST(produce({{FISH2, 2}, {MEAT2, 2}}) == 6u);
}

BOOST_FIXTURE_TEST_CASE(AmountPerTagBelowAndAboveOne, InputFixture)
{
    // Fish2 0.25 (1 Fisch deckt 4 Schritte), Meat2 2 (2 Fleisch je Schritt): 1 Fisch und 4 Fleisch sind 4 + 2 Schritte
    init(makeDesc({InputDesc{{"Food2"}, 100, 0, {{"Fish2", 25}, {"Meat2", 200}}}}));
    BOOST_TEST(produce({{FISH2, 1}, {MEAT2, 4}}) == 6u);
}

BOOST_FIXTURE_TEST_CASE(RestOfAWareCountsForAnyWare, InputFixture)
{
    // amount 2, Meat2 1: ein Fisch deckt einen halben Schritt, ein Fleisch einen ganzen. 1 Fisch und 2 Fleisch sind
    // 2.5 Schritte: Es entstehen 2 Produkte, der halbe Schritt bleibt vorausbezahlt
    init(makeDesc({InputDesc{{"Food2"}, 200, 0, {{"Meat2", 100}}}}));
    BOOST_TEST(produce({{FISH2, 1}, {MEAT2, 2}}) == 2u);
}

BOOST_FIXTURE_TEST_CASE(PartsOfAStepAreExact, InputFixture)
{
    // 0.3 je Schritt: 3 Waren decken genau 10 Schritte (keine Rundung, 720720 Teile je Schritt)
    BOOST_TEST(nobUsual::GetStepPartsOfWare(30) * 3u == 10u * nobUsual::INPUT_STEP_PARTS);
    // 1.5 je Schritt: 3 Waren decken genau 2 Schritte
    BOOST_TEST(nobUsual::GetStepPartsOfWare(150) * 3u == 2u * nobUsual::INPUT_STEP_PARTS);
    BOOST_TEST(nobUsual::GetStepPartsOfWare(50) == 2u * nobUsual::INPUT_STEP_PARTS);
    BOOST_TEST(nobUsual::GetStepPartsOfWare(100) == nobUsual::INPUT_STEP_PARTS);
    // Geht es nicht auf (0.17), wird aufgerundet: die Ware deckt nie weniger als ihren Anteil
    BOOST_TEST(nobUsual::GetStepPartsOfWare(17) * 17u >= 100u * nobUsual::INPUT_STEP_PARTS);
    init(makeDesc({InputDesc{{"Raw"}, 30}}));
    BOOST_TEST(produce({{RAW, 3}}) == 10u);
}

BOOST_FIXTURE_TEST_CASE(InputAmountShowsTheNextWare, InputFixture)
{
    // Ein Eingang mit Meat2 0.5: Fenster und Bestellung sehen die Menge der Ware, die der nächste Schritt nimmt
    init(makeDesc({InputDesc{{"Food2"}, 100, 0, {{"Meat2", 50}}}}));
    const MapPoint bldPos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(bldPos).HasWorker());
    // Leer: amount
    BOOST_TEST(shop(bldPos).GetInputAmount(0) == 100u);
    BOOST_TEST(!shop(bldPos).InputSufficesForStep(0));
    // 2 Fleisch: Der erste Schritt nimmt eines (deckt 2 Schritte), eines bleibt eine Weile im Gebäude
    hq().AddToInventory(GoodCounts::make(MEAT2, 2), true);
    RTTR_EXEC_TILL(4000, shop(bldPos).GetNumWares(0) == 1u);
    BOOST_TEST(shop(bldPos).GetInputAmount(0) == 50u);
    BOOST_TEST(shop(bldPos).InputSufficesForStep(0));
}

BOOST_FIXTURE_TEST_CASE(InputsAreSaved, InputFixture)
{
    // 0.5 per step: saved after the first step (1 ware taken for 2 steps), the second step needs no ware
    init(makeDesc({InputDesc{{"Raw"}, 50}}));
    hq().AddToInventory(GoodCounts::make(RAW, 1), true);
    const MapPoint bldPos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(bldPos).HasWorker());
    RTTR_EXEC_TILL(10000, inInventory(PRODUCT) == 1u);
    BOOST_TEST(inInventory(RAW) == 0u);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    // The second step uses what was taken in advance
    RTTR_EXEC_TILL(10000, inInventory(PRODUCT) == 2u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(PRODUCT) == 2u);
}

BOOST_FIXTURE_TEST_CASE(PartsOfAStepAreSavedWithAmounts, InputFixture)
{
    // Meat2 0.5: 1 Fleisch deckt 2 Schritte. Nach dem ersten Schritt gespeichert, der zweite braucht keine Ware
    init(makeDesc({InputDesc{{"Food2"}, 100, 0, {{"Meat2", 50}}}}));
    hq().AddToInventory(GoodCounts::make(MEAT2, 1), true);
    const MapPoint bldPos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(bldPos).HasWorker());
    RTTR_EXEC_TILL(10000, inInventory(PRODUCT) == 1u);
    BOOST_TEST(inInventory(MEAT2) == 0u);

    SerializedGameData sgd;
    sgd.MakeSnapshot(*game);
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    civ::startGame(world);

    RTTR_EXEC_TILL(10000, inInventory(PRODUCT) == 2u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(PRODUCT) == 2u);
}

namespace {
/// Die Ware in der Gesamtverteilung anhalten (vom Spieler): nicht gewollt
void pauseWare(InputFixture& fixture, const GoodType good)
{
    const civ::WareDistribution& distribution = fixture.world.GetPlayer(0).GetWareDistribution();
    civ::WareSetting setting = distribution.GetSetting(good);
    setting.autoPause = false;
    setting.paused = true;
    BOOST_TEST_REQUIRE(fixture.SetWareDistribution(distribution.UsesForecast(), {{good, setting}}));
    civ::updateDistribution(fixture.world, 0);
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SurplusOnlyInputTakesOnlySurplus, InputFixture)
{
    // Ein Eingang „nur Überschuss“ (surplusOnly) bestellt nur Waren, die die Gesamtverteilung nicht will. Raw liegt im
    // Lager und ist gewollt: Es kommt nichts. Raw vom Spieler angehalten (nicht gewollt): Raw wird geliefert und
    // verbraucht. Die Werkstatt hält die Gesamtverteilung nie an, auch wenn ihr Produkt nicht gewollt ist
    InputDesc input{{"Raw"}};
    input.surplusOnly = true;
    init(makeDesc({input}));
    BOOST_TEST(BLD_WORK_DESC[SHOP].inputs.at(0).surplusOnly);
    hq().AddToInventory(GoodCounts::make(RAW, 4), true);
    const MapPoint pos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(pos).HasWorker());
    RTTR_SKIP_GFS(1500);
    BOOST_TEST(shop(pos).GetNumWares(0) == 0u);
    BOOST_TEST(hq().GetNumRealWares(RAW) == 4u);
    pauseWare(*this, RAW);
    pauseWare(*this, PRODUCT);
    BOOST_TEST(!shop(pos).IsProductionStopped());
    RTTR_EXEC_TILL(20000, inInventory(RAW) == 0u && inInventory(PRODUCT) == 4u);
}

BOOST_AUTO_TEST_CASE(SurplusOnlyIsReadFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(rttr:AddWare{ name = "Raw", look = "Boards", transport = "Boards" }
rttr:AddWare{ name = "Product", look = "Boards", transport = "Boards" }
rttr:AddWorkshop{ name = "Shop", size = "small", cost = { Boards = 2 }, look = "Sawmill",
  worker = { look = "Carpenter" }, inputs = { { tags = "Raw", surplusOnly = true } }, outputs = { "Product" },
  workTime = 40 })",
                               desc));
    BOOST_TEST_REQUIRE(desc.workshops.size() == 1u);
    BOOST_TEST_REQUIRE(desc.workshops[0].inputs.size() == 1u);
    BOOST_TEST(desc.workshops[0].inputs[0].surplusOnly);
}

BOOST_FIXTURE_TEST_CASE(WorkerWakesWhenTheDistributionReleasesTheBuilding, InputFixture)
{
    // Die Gesamtverteilung hält die Werkstatt an: Ihr Produkt ist vom Spieler angehalten, ihr Nebenprodukt zählt vor
    // seiner Forschung nicht. Die Forschung schaltet das Nebenprodukt frei, das noch gewollt ist: Die Werkstatt ist
    // frei, ohne dass ihr Arbeiter eine Nachricht bekommt. Er hat noch Waren im Eingang, und es kommen keine neuen.
    // Er fängt trotzdem wieder an (nobUsual prüft das alle 400 GF). Vorher wartete er für immer (Bauernhof mit
    // WheatSeed als Nebenprodukt nach "agriculture": Eingang voll, Gebäude steht)
    WorldDescription desc = makeDesc({InputDesc{{"Raw"}}});
    TechnologyDesc tech;
    tech.name = "byproducts";
    tech.title = "Byproducts";
    desc.technologies.add(tech);
    ByproductDesc byproduct;
    byproduct.building = "Shop";
    byproduct.ware = {"Fish2"};
    byproduct.technology = "byproducts";
    desc.byproducts.push_back(byproduct);
    desc.workshops[0].workTime = 400;
    init(desc);
    hq().AddToInventory(GoodCounts::make(RAW, 6), true);
    const MapPoint pos = placeConnectedBuilding();
    RTTR_EXEC_TILL(4000, shop(pos).HasWorker() && shop(pos).GetNumWares(0) >= 3u && inInventory(RAW) <= 6u);
    RTTR_EXEC_TILL(4000, hq().GetNumRealWares(RAW) == 0u);
    pauseWare(*this, PRODUCT);
    BOOST_TEST_REQUIRE(shop(pos).IsProductionStopped());
    RTTR_EXEC_TILL(4000, isWaiting(pos));
    BOOST_TEST_REQUIRE(shop(pos).GetNumWares(0) > 0u);
    const auto techIdx = world.GetTechTree().find("byproducts");
    BOOST_TEST_REQUIRE(techIdx.has_value());
    civ::completeResearch(world, 0, *techIdx);
    BOOST_TEST_REQUIRE(!shop(pos).IsProductionStopped());
    BOOST_TEST(isWaiting(pos));
    RTTR_EXEC_TILL(600, !isWaiting(pos));
}

BOOST_AUTO_TEST_SUITE_END()

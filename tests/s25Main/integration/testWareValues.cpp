// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomySnapshot.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareValues.h"
#include "civRecipeHelpers.h"
#include "factories/BuildingFactory.h"
#include "files.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <memory>

// Warenwerte der Gesamtverteilung (Konzept 2026-12-17, DESIGN.md „Warenwerte“)
BOOST_AUTO_TEST_SUITE(CivWareValuesSuite)

namespace {
WareDesc makeWare(const std::string& name, const std::string& kind = "")
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    if(!kind.empty())
        desc.kind = {kind};
    desc.look = "Stones";
    desc.transport = "Stones";
    return desc;
}

WorkshopDesc makeWorkshop(const std::string& name, std::vector<InputDesc> inputs, const std::string& output,
                          unsigned workTime)
{
    WorkshopDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.size = "small";
    desc.cost = {{{"Boards"}, 2}};
    desc.look = "Quarry";
    desc.worker.title = name + "Worker";
    desc.worker.look = "Stonemason";
    desc.inputs = std::move(inputs);
    desc.outputs = {{output}};
    desc.workTime = workTime;
    return desc;
}

/// Raw (Ware 0) macht die Werkstatt Digger ohne Eingang in 1200 GFs (1 Minute), Part (Ware 1) macht Maker aus 2 Raw in
/// 600 GFs (eine halbe Minute). Ash (Ware 2) kommt nur zusammen mit Part aus dem Maker. FoodA und FoodB (Waren
/// 3 und 4) isst der Eater, eins davon je Schritt, und macht Meals (Ware 5). Locked (Ware 6) macht eine Werkstatt, die
/// erst die Technologie „tech“ freischaltet, aus Part. SlowEater macht Meals wie der Eater, braucht aber viel länger
WorldDescription makeDesc()
{
    WorldDescription desc;
    for(const char* name : {"Raw", "Part", "Ash"})
        desc.wares.push_back(makeWare(name));
    desc.wares.push_back(makeWare("FoodA", "TestFood"));
    desc.wares.push_back(makeWare("FoodB", "TestFood"));
    desc.wares.push_back(makeWare("Meals"));
    desc.wares.push_back(makeWare("Locked"));
    desc.workshops.push_back(makeWorkshop("Digger", {}, "Raw", 1200));
    InputDesc rawInput{{"Raw"}};
    rawInput.amount = 200;
    desc.workshops.push_back(makeWorkshop("Maker", {rawInput}, "Part", 600));
    desc.workshops.push_back(makeWorkshop("CookA", {}, "FoodA", 1200));
    desc.workshops.push_back(makeWorkshop("CookB", {}, "FoodB", 1200));
    desc.workshops.push_back(makeWorkshop("Eater", {InputDesc{{"TestFood"}}}, "Meals", 235));
    desc.workshops.push_back(makeWorkshop("LockedShop", {InputDesc{{"Part"}}}, "Locked", 1200));
    desc.workshops.push_back(makeWorkshop("SlowEater", {InputDesc{{"TestFood"}}}, "Meals", 2400));
    civTest::addProducts(desc.workshops[1], {civTest::makeOutput({"Ash"})});
    TechnologyDesc tech;
    tech.name = "tech";
    tech.title = "Tech";
    tech.unlockedBuildings = {"LockedShop"};
    desc.technologies.add(tech);
    return desc;
}

const GoodType RAW = getCustomGood(0), PART = getCustomGood(1), ASH = getCustomGood(2), FOOD_A = getCustomGood(3),
               FOOD_B = getCustomGood(4), MEALS = getCustomGood(5), LOCKED = getCustomGood(6);
const BuildingType DIGGER = getCustomBuilding(0), MAKER = getCustomBuilding(1), COOK_A = getCustomBuilding(2),
                   EATER = getCustomBuilding(4), LOCKED_SHOP = getCustomBuilding(5), SLOW_EATER = getCustomBuilding(6);

struct WareValuesFixture : public WorldWithGCExecution1P
{
    WareValuesFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeDesc()));
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    const civ::WareDistribution& distribution() { return world.GetPlayer(0).GetWareDistribution(); }
    const civ::WareValues& worths() { return distribution().GetWorths(); }
    /// Die KI plant mit so vielen dieser Waren
    void plan(const std::vector<std::pair<GoodType, unsigned>>& amounts)
    {
        std::vector<civ::PlannedDemand> planned;
        for(const auto& [good, amount] : amounts)
        {
            planned.emplace_back();
            planned.back().wares = {good};
            planned.back().amount = static_cast<uint16_t>(amount);
        }
        this->SetPlannedDemand(planned);
    }
    /// So viele Rechnungen, dass das Mittel der Knappheit nur noch die jetzige Lage enthält
    void update()
    {
        for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
            civ::updateDistribution(world, 0);
    }
    MapPoint placeConnectedBuilding(BuildingType bld, Position offset)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(ScarcityIsDemandDividedBySupply)
{
    using namespace civ;
    // Ausgeglichen 1, doppelter Bedarf 2, Grenzen 0,1 und 10 (F-119)
    BOOST_TEST(calcScarcity(500, 500) == SCARCITY_UNIT);
    BOOST_TEST(calcScarcity(1000, 500) == 2u * SCARCITY_UNIT);
    BOOST_TEST(calcScarcity(0, 500) == MIN_SCARCITY);
    BOOST_TEST(calcScarcity(1, 500) == MIN_SCARCITY);
    BOOST_TEST(calcScarcity(100000, 500) == MAX_SCARCITY);
    BOOST_TEST(calcScarcity(1, 0) == MAX_SCARCITY);
    BOOST_TEST(calcScarcity(0, 0) == MIN_SCARCITY);
    // Beispiele aus dem Konzept: viel Holz 30 ÷ 250 = 0,12, Holz knapp 60 ÷ 22 = 2,7
    BOOST_TEST(calcScarcity(30, 250) == 120u);
    BOOST_TEST(calcScarcity(60, 22) == 2727u);
    // Mittel der letzten SCARCITY_SAMPLES Rechnungen
    ScarcityMean mean;
    BOOST_TEST(mean.Get() == MIN_SCARCITY);
    mean.Add(1000);
    BOOST_TEST(mean.Get() == 1000u);
    mean.Add(2000);
    BOOST_TEST(mean.Get() == 1500u);
    for(unsigned i = 0; i < SCARCITY_SAMPLES; ++i)
        mean.Add(4000);
    BOOST_TEST(mean.Get() == 4000u);
}

BOOST_AUTO_TEST_CASE(PricesOfVitalWaresRiseFaster)
{
    using namespace civ;
    // Es fehlt die Hälfte. Hoch 1: doppelter Preis. Hoch 2,5 (Food, Water, Warmth): 5,7-facher
    BOOST_TEST(calcPriceRise(2000, 2) == 2000u);
    BOOST_TEST(calcPriceRise(2000, 4) == 4000u);
    BOOST_TEST(calcPriceRise(2000, 5) == 5656u);
    // Es fehlt ein Zehntel: 1,11 hoch 2,5 = 1,3
    BOOST_TEST(calcPriceRise(1111, 5) == 1300u);
    // Ausgeglichen und Überschuss: die Knappheit selbst. Höchstens das Zehnfache
    BOOST_TEST(calcPriceRise(1000, 5) == 1000u);
    BOOST_TEST(calcPriceRise(500, 5) == 500u);
    BOOST_TEST(calcPriceRise(MAX_SCARCITY, 5) == MAX_SCARCITY);
}

namespace {
civ::Worth sumOf(const civ::PriceParts& parts)
{
    return parts.wares + parts.work + parts.building + parts.transport;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(NormalPriceIsWhatItCosts, WareValuesFixture)
{
    BOOST_TEST(!worths().IsComputed());
    update();
    BOOST_TEST(worths().IsComputed());
    // Ohne Bevölkerung gibt es keinen Arbeitsmarkt: 1 Arbeitsminute ist 1 wert, Gebäude bringen keinen Ertrag
    const civ::ProductionCosts& costs = worths().GetCosts();
    BOOST_TEST(costs.GetWage() == civ::WORTH_UNIT);
    BOOST_TEST(costs.GetYield() == 0);
    // Raw: 1 Minute Arbeit für jeden, der dort arbeitet, mit Holen und Pausen, und der Weg ins Lager
    const civ::PriceParts& raw = worths().GetPriceParts(RAW);
    BOOST_TEST(raw.wares == 0);
    BOOST_TEST(raw.work == static_cast<civ::Worth>(costs.GetLabour(DIGGER)));
    BOOST_TEST(raw.work >= 1000);
    BOOST_TEST(raw.building == 0);
    BOOST_TEST(raw.transport == costs.GetTransportCost(RAW, DIGGER));
    BOOST_TEST(raw.transport > 0);
    BOOST_TEST(worths().GetBase(RAW) == sumOf(raw));
    // Ein Schritt des Makers: 2 Raw und eine halbe Minute Arbeit. Er bringt 1 Part und 1 Ash. Beide werden gleich
    // gebraucht (gar nicht): Jede trägt die Hälfte
    const civ::PriceParts& part = worths().GetPriceParts(PART);
    BOOST_TEST(std::abs(part.wares - worths().GetBase(RAW)) <= 1);
    BOOST_TEST(std::abs(part.work - static_cast<civ::Worth>(costs.GetLabour(MAKER)) / 4) <= 1);
    BOOST_TEST(std::abs(worths().GetBase(PART) - sumOf(part)) <= 3);
    BOOST_TEST(worths().GetBase(ASH) == worths().GetBase(PART));
    // Auch was noch niemand herstellt oder herstellen darf, hat einen Preis
    BOOST_TEST(worths().GetBase(LOCKED) > worths().GetBase(PART) + 1000);
    BOOST_TEST(worths().GetWorth(LOCKED) > 0);
    BOOST_TEST(!worths().IsObtainable(LOCKED));
    BOOST_TEST(worths().IsObtainable(PART));
    // Ein Abnehmer, der jede von beiden nimmt: die billigste, die der Spieler bekommen kann
    const civ::Worth rawBase = worths().GetBase(RAW), partBase = worths().GetBase(PART);
    BOOST_TEST(worths().GetGroupBase({RAW, PART}) == std::min(rawBase, partBase));
    BOOST_TEST(worths().GetGroupBase({PART, LOCKED}) == partBase);
    BOOST_TEST(worths().GetGroupBase({LOCKED}) == worths().GetBase(LOCKED));
    // Baumaterial: Menge × Wert. Ein fertiges Gebäude kostet auch die Arbeit daran, die Wege und den Bauplatz
    BOOST_TEST(worths().GetCostWorth(MAKER) == 2 * worths().GetWorth(GoodType::Boards));
    BOOST_TEST(worths().GetConstructionWorth(MAKER, false) > worths().GetCostWorth(MAKER));
    BOOST_TEST(worths().GetBuildingWorth(MAKER, false)
               == worths().GetConstructionWorth(MAKER, false) + worths().GetPlace(civ::PlaceSize::Small).GetWorth());
}

BOOST_FIXTURE_TEST_CASE(TheMoreNeededWareBearsMoreOfTheCosts, WareValuesFixture)
{
    // Part und Ash kommen aus demselben Arbeitsschritt. Jede Ware hat ihren eigenen Preis (Nutzer 2026-12-30): Fehlt
    // Part und will niemand Ash, trägt Part fast alle Kosten
    update();
    const civ::Worth before = worths().GetBase(PART);
    const civ::Worth step = worths().GetBase(PART) + worths().GetBase(ASH);
    plan({{PART, 40}});
    // Der Anteil ändert sich langsam (Mittel über 10 Minuten)
    update();
    BOOST_TEST(worths().GetBase(PART) > before);
    BOOST_TEST(worths().GetBase(PART) < step * 95 / 100);
    for(unsigned i = 0; i < 100; ++i)
        update();
    const civ::Worth transport = worths().GetPriceParts(ASH).transport;
    BOOST_TEST(worths().GetBase(PART) > 10 * (worths().GetBase(ASH) - transport));
    BOOST_TEST(worths().GetBase(ASH) > transport);
    // Zusammen kosten sie so viel wie vorher
    BOOST_TEST(std::abs(worths().GetBase(PART) + worths().GetBase(ASH) - step) <= 5);
}

BOOST_FIXTURE_TEST_CASE(ADearInputMakesItsProductDear, WareValuesFixture)
{
    // Part ist ausgeglichen (20 geplant, 20 im Lager). Raw fehlt völlig: Wer Part herstellt, bezahlt es teuer
    hq().AddToInventory(GoodCounts::make(PART, 20), true);
    plan({{PART, 20}});
    update();
    BOOST_TEST(worths().GetScarcity(PART) == civ::SCARCITY_UNIT);
    const civ::Worth before = worths().GetWorth(PART);
    BOOST_TEST(std::abs(before - worths().GetBase(PART)) <= 5);
    plan({{PART, 20}, {RAW, 40}});
    update();
    BOOST_TEST(worths().GetScarcity(RAW) == civ::MAX_SCARCITY);
    BOOST_TEST(worths().GetWorth(RAW) == 10 * worths().GetBase(RAW));
    BOOST_TEST(worths().GetScarcity(PART) == civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetWorth(PART) > 4 * before);
    // Der normale Preis bleibt
    BOOST_TEST(worths().GetBase(PART) < 2 * before);
}

namespace {
/// Fiber sammelt Gatherer in 600 GFs aus einem Vorkommen, Wool macht Shepherd ohne Eingang in 2400 GFs. Weaver macht
/// aus einem von beiden in 1200 GFs Thread
WorldDescription makeFiberDesc()
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("Fiber2", "TestFibers"));
    desc.wares.push_back(makeWare("Wool2", "TestFibers"));
    desc.wares.push_back(makeWare("Thread2"));
    MapObjectDesc deposit;
    deposit.name = "FiberDeposit";
    deposit.title = "FiberDepositTitle";
    deposit.sizes = 2;
    deposit.look = "Granite1";
    desc.mapObjects.push_back(deposit);
    WorkshopDesc gatherer = makeWorkshop("Gatherer", {}, "Fiber2", 600);
    gatherer.collectObject = "FiberDeposit";
    gatherer.collectRadius = 6;
    desc.workshops.push_back(gatherer);
    desc.workshops.push_back(makeWorkshop("Shepherd", {}, "Wool2", 2400));
    desc.workshops.push_back(makeWorkshop("Weaver", {InputDesc{{"TestFibers"}}}, "Thread2", 1200));
    return desc;
}
const GoodType FIBER = getCustomGood(0), WOOL = getCustomGood(1), THREAD = getCustomGood(2);
const BuildingType WEAVER = getCustomBuilding(2);

struct FiberFixture : public WorldWithGCExecution1P
{
    FiberFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeFiberDesc()));
        civ::startGame(world);
    }
    const civ::WareValues& worths() { return world.GetPlayer(0).GetWareDistribution().GetWorths(); }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(OnlyWaysThePlayerCanGoCount, FiberFixture)
{
    // W2 (Nutzer 2026-12-24): Im Land gibt es kein Vorkommen. Thread wird aus Wool gemacht, obwohl Fiber billiger wäre.
    // Fiber hat trotzdem einen Preis
    civ::updateDistribution(world, 0);
    BOOST_TEST(worths().GetPriceParts(THREAD).wares == worths().GetBase(WOOL));
    BOOST_TEST(!worths().IsObtainable(FIBER));
    BOOST_TEST(worths().GetBase(FIBER) > 0);
    BOOST_TEST(worths().GetBase(FIBER) < worths().GetBase(WOOL));
    // Mit einem Vorkommen im eigenen Land zählt der billigere Weg
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(3, 3));
    BOOST_TEST_REQUIRE(world.GetNode(pt).owner == 1u);
    world.DestroyNO(pt, false);
    world.SetNO(pt, new noDeposit(pt, 0, 1));
    civ::countPlaces(world);
    civ::updateDistribution(world, 0);
    BOOST_TEST(worths().IsObtainable(FIBER));
    BOOST_TEST(worths().GetPriceParts(THREAD).wares == worths().GetBase(FIBER));
}

BOOST_FIXTURE_TEST_CASE(TheWaresReallyUsedCount, FiberFixture)
{
    // W3 (Nutzer 2026-12-24): Der Weaver hat 3 Wool und 1 Fiber verbraucht: Thread kostet das Mittel, nicht die
    // billigste
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(3, 3));
    world.DestroyNO(pt, false);
    world.SetNO(pt, new noDeposit(pt, 0, 1));
    civ::updateDistribution(world, 0);
    const civ::Worth cheapest = worths().GetBase(THREAD);
    BOOST_TEST(worths().GetPriceParts(THREAD).wares == worths().GetBase(FIBER));
    for(const GoodType good : {WOOL, WOOL, WOOL, FIBER})
        world.GetPlayer(0).CountUsedBy(WEAVER, good);
    civ::updateDistribution(world, 0);
    const civ::PriceParts& parts = worths().GetPriceParts(THREAD);
    const civ::Worth mean = (3 * worths().GetBase(WOOL) + worths().GetBase(FIBER)) / 4;
    BOOST_TEST(worths().GetBase(THREAD) >= std::min(mean + sumOf(parts) - parts.wares, 3 * cheapest) - 3);
    BOOST_TEST(worths().GetBase(THREAD) <= std::min(mean + sumOf(parts) - parts.wares, 3 * cheapest) + 3);
    BOOST_TEST(worths().GetBase(THREAD) > cheapest);
}

BOOST_FIXTURE_TEST_CASE(TheDearestNeededProducerSetsThePrice, WareValuesFixture)
{
    // Meals macht der Eater in 235 GFs, der SlowEater in 2400 GFs. Beide haben 10 hergestellt. Werden alle 20
    // gebraucht, kostet Meals so viel wie beim SlowEater: Billiger bliebe er stehen, und die Hälfte fehlte. Wird nur
    // die Hälfte gebraucht, reicht der billige
    GamePlayer& player = world.GetPlayer(0);
    update();
    // Arbeit in 1 Stück
    const civ::Worth cheap = worths().GetPriceParts(MEALS).work;
    for(unsigned i = 0; i < 10; ++i)
    {
        player.CountProducedBy(EATER, MEALS);
        player.CountProducedBy(SLOW_EATER, MEALS);
    }
    hq().AddToInventory(GoodCounts::make(MEALS, 20), true);
    plan({{MEALS, 40}});
    update();
    BOOST_TEST(worths().GetScarcity(MEALS) >= civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetPriceParts(MEALS).work > 4 * cheap);
    plan({{MEALS, 8}});
    // Das Mittel der Knappheit und danach der Preis
    update();
    update();
    BOOST_TEST(worths().GetScarcity(MEALS) < civ::SCARCITY_UNIT / 2u);
    BOOST_TEST(worths().GetPriceParts(MEALS).work == cheap);
}

BOOST_FIXTURE_TEST_CASE(AnInputIsWorthWhatItsBestBuyerMakesOfIt, WareValuesFixture)
{
    // Raw nimmt nur der Maker. Er ist gebaut, aber niemand will Part oder Ash: Dann ist auch Raw fast nichts wert, so
    // sehr es ihm fehlt
    placeConnectedBuilding(MAKER, Position(4, 2));
    update();
    BOOST_TEST(worths().GetScarcity(RAW) > civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetScarcity(PART) == civ::MIN_SCARCITY);
    BOOST_TEST(worths().GetWorth(RAW) < worths().GetBase(RAW));
    BOOST_TEST(2 * worths().GetWorth(RAW)
               <= std::max(worths().GetWorth(PART) + worths().GetWorth(ASH), worths().GetBase(RAW) / 5));
    // Wird Part gebraucht, steigt auch Raw
    const civ::Worth before = worths().GetWorth(RAW);
    plan({{PART, 40}});
    update();
    BOOST_TEST(worths().GetWorth(RAW) > 5 * before);
}

BOOST_FIXTURE_TEST_CASE(ALongerWayCostsMore, WareValuesFixture)
{
    // Der Weg vom Gebäude ins Lager gehört zum Preis, nach Volumen mal Entfernung. Die Köchin steht weiter weg
    placeConnectedBuilding(DIGGER, Position(4, 2));
    placeConnectedBuilding(COOK_A, Position(-7, 0));
    update();
    const civ::ProductionCosts& costs = worths().GetCosts();
    const unsigned shortWay = costs.GetDistance(DIGGER), longWay = costs.GetDistance(COOK_A);
    BOOST_TEST(shortWay > 0u);
    BOOST_TEST(longWay > shortWay);
    BOOST_TEST(worths().GetPriceParts(RAW).transport == costs.GetTransportCost(RAW, shortWay));
    BOOST_TEST(worths().GetPriceParts(FOOD_A).transport == costs.GetTransportCost(FOOD_A, longWay));
    BOOST_TEST(worths().GetPriceParts(FOOD_A).transport > worths().GetPriceParts(RAW).transport);
    // Zehnmal so weit kostet zehnmal so viel
    BOOST_TEST(std::abs(costs.GetTransportCost(RAW, 10 * shortWay) - 10 * costs.GetTransportCost(RAW, shortWay)) <= 10);
}

BOOST_FIXTURE_TEST_CASE(EveryWareOfTheGameHasABase, WorldWithGCExecution1P)
{
    // Die Daten des Spiels: Jede Ware, die ein Gebäude herstellt, hat ihren eigenen Preis, auch wenn sie immer nur
    // zusammen mit einer anderen kommt (SheepWool, Bones). Nur Saatgut und Setzlinge tragen keine Kosten
    WorldDescription shipped;
    GameDataLoader loader(shipped, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    ggs.setSelection(AddonId::LEATHER, 1); // Ohne Tannery gibt es kein Leather und damit keine Bellows
    world.SetTechTree(std::make_unique<civ::TechTree>(shipped));
    civ::startGame(world);
    civ::updateDistribution(world, 0);
    const civ::WareValues& worths = world.GetPlayer(0).GetWareDistribution().GetWorths();
    const civ::Content& content = world.GetTechTree().GetContent();
    unsigned numChecked = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const GoodType good : civ::getBuildingProducts(world, bld).products)
        {
            const bool isOwnSeed = helpers::contains_if(
              BLD_WORK_DESC[bld].inputs, [good](const InputSlot& slot) { return helpers::contains(slot.wares, good); });
            if(good == GoodType::Nothing || isOwnSeed || content.GetTreeOfSapling(good))
                continue;
            // Für die Angel braucht es einen Haken (Tag Hook), den noch kein Gebäude herstellt (Stand 2026-12-28)
            if(content.FindGood("RodAndLine") == good)
                continue;
            BOOST_TEST_INFO(WARE_NAMES[good]);
            BOOST_TEST(worths.GetBase(good) > 0);
            const civ::PriceParts& parts = worths.GetPriceParts(good);
            if(worths.IsObtainable(good) && worths.GetScarcity(good) > 0 && sumOf(parts) > 0)
                BOOST_TEST(std::abs(sumOf(parts) - worths.GetBase(good)) <= 4);
            ++numChecked;
        }
    }
    BOOST_TEST(numChecked > 100u);
    const auto baseOf = [&](const std::string& name) {
        const auto good = content.FindGood(name);
        BOOST_TEST_REQUIRE(good.has_value());
        return worths.GetBase(*good);
    };
    // Sheep und SheepWool kommen gleich oft aus demselben Schritt: Ohne Bedarf trägt jede gleich viel davon
    const auto getShare = [&](const std::string& name) {
        const civ::PriceParts& parts = worths.GetPriceParts(*content.FindGood(name));
        return parts.wares + parts.work + parts.building;
    };
    BOOST_TEST(std::abs(getShare("Sheep") - getShare("SheepWool")) <= 3);
    BOOST_TEST(baseOf("Sheep") > 0);
    BOOST_TEST(baseOf("SheepWool") > 0);
    BOOST_TEST(baseOf("Bones") > 0);
    BOOST_TEST(baseOf("Thatch") > 0);
}

BOOST_FIXTURE_TEST_CASE(ScarcityFollowsTheDemand, WareValuesFixture)
{
    // Ohne Bedarf fast nichts wert, aber nicht 0
    hq().AddToInventory(GoodCounts::make(PART, 20), true);
    update();
    BOOST_TEST(worths().GetScarcity(PART) == civ::MIN_SCARCITY);
    BOOST_TEST(worths().GetWorth(PART) == worths().GetBase(PART) / 10);
    // Die KI verplant 40 Part, 20 sind da und niemand stellt welche her: Bedarf ÷ Angebot = 2
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {PART};
    planned[0].amount = 40;
    this->SetPlannedDemand(planned);
    update();
    BOOST_TEST(worths().GetScarcity(PART) == 2u * civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetWorth(PART) == 2 * worths().GetBase(PART));
    // Eine Gruppe, die ein Abnehmer genau so anfragt: Jede ihrer Waren ist so knapp wie die Gruppe
    planned[0].wares = {FOOD_A, FOOD_B};
    planned[0].amount = 30;
    this->SetPlannedDemand(planned);
    hq().AddToInventory(GoodCounts::make(FOOD_A, 10), true);
    update();
    BOOST_TEST(worths().GetScarcity(FOOD_A) == 3u * civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetScarcity(FOOD_B) == 3u * civ::SCARCITY_UNIT);
}

BOOST_FIXTURE_TEST_CASE(ASubstituteInStockMeansNoNeed, WareValuesFixture)
{
    // Beobachtung des Nutzers (2026-12-25): Cobblestones stand hoch, obwohl LoamBrick und Limestone dalagen, denn auf
    // den Baustellen waren zuletzt Cobblestones verbaut worden. Hier: 20 FoodB wurden gerade verbraucht, keins ist mehr
    // da, aber 40 FoodA. Wer FoodB nimmt, nimmt auch FoodA: Bedarf 20 ÷ Angebot 40 = 0,5 für beide (vorher FoodB x10)
    GamePlayer& player = world.GetPlayer(0);
    hq().AddToInventory(GoodCounts::make(FOOD_A, 40), true);
    player.IncreaseInventoryWare(FOOD_B, 20, WareSource::Added);
    player.DecreaseInventoryWare(FOOD_B, 20, WareUse::Construction);
    update();
    // In der ersten Spielminute zählt der Verbrauch einer Minute für 10 (EconomyForecast): 200 ÷ 40 = 5
    const unsigned factor = civ::BALANCE_MINUTES;
    BOOST_TEST(worths().GetScarcity(FOOD_A) == factor * civ::SCARCITY_UNIT / 2u);
    BOOST_TEST(worths().GetScarcity(FOOD_B) == worths().GetScarcity(FOOD_A));
    // Mit genug FoodA fehlt auch kein FoodB
    hq().AddToInventory(GoodCounts::make(FOOD_A, 360), true);
    update();
    BOOST_TEST(worths().GetScarcity(FOOD_A) == civ::SCARCITY_UNIT / 2u);
    BOOST_TEST(worths().GetScarcity(FOOD_B) == civ::SCARCITY_UNIT / 2u);
    // Verlangt jemand genau FoodB, fehlt es, auch wenn 400 FoodA daliegen
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {FOOD_B};
    planned[0].amount = 5;
    this->SetPlannedDemand(planned);
    update();
    BOOST_TEST(worths().GetScarcity(FOOD_B) == civ::MAX_SCARCITY);
    BOOST_TEST(worths().GetScarcity(FOOD_A) < civ::SCARCITY_UNIT);
    // Eine Ware, die niemand gegen andere tauscht, zählt weiter mit allem, was von ihr verbraucht wurde
    hq().AddToInventory(GoodCounts::make(PART, 100), true);
    player.IncreaseInventoryWare(PART, 20, WareSource::Added);
    player.DecreaseInventoryWare(PART, 20, WareUse::Construction);
    update();
    BOOST_TEST(worths().GetScarcity(PART) == 2u * civ::SCARCITY_UNIT);
}

BOOST_FIXTURE_TEST_CASE(ConsumersOfOneWareCountAlone, WareValuesFixture)
{
    // Der Eater nimmt FoodA oder FoodB: Was er verbraucht hat, zählt für die Gruppe, nicht für FoodB allein. Der
    // LockedShop nimmt nur Part: Das zählt für Part allein
    GamePlayer& player = world.GetPlayer(0);
    for(unsigned i = 0; i < 6; ++i)
    {
        player.CountUsedBy(EATER, FOOD_B);
        player.CountUsedBy(LOCKED_SHOP, PART);
    }
    civ::EconomyForecast forecast(world.GetDistributionData().graph);
    forecast.Compute(player, em.GetCurrentGF(), takeEconomySnapshot(player), civ::getForecastExtra(player));
    BOOST_TEST(forecast.GetDemandAlone(FOOD_B) == 0);
    BOOST_TEST(forecast.GetDemandAlone(PART) == 6 * civ::AMOUNT_UNIT * static_cast<civ::Amount>(civ::BALANCE_MINUTES));
    BOOST_TEST_REQUIRE(forecast.GetUsedGroups().size() == 1u);
    BOOST_TEST((forecast.GetUsedGroups().front() == std::vector<GoodType>{FOOD_A, FOOD_B}));
}

BOOST_FIXTURE_TEST_CASE(EveryWareOfAStepHasABuilding, WareValuesFixture)
{
    // E5: Ash kommt nur zusammen mit Part aus dem Maker. Steht er, wird Ash hergestellt (vorher „kein Gebäude“)
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(ASH) == civ::WareDistState::NoBuilding));
    placeConnectedBuilding(MAKER, Position(4, 2));
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(PART) == civ::WareDistState::Valued));
    BOOST_TEST((distribution().GetState(ASH) == civ::WareDistState::Valued));
}

BOOST_FIXTURE_TEST_CASE(AGroupIsInSurplusByItsOwnConsumption, WareValuesFixture)
{
    // E7: Der Eater isst FoodA oder FoodB. Es liegen gerade so viele FoodA im Lager, dass sie Überschuss sind (mehr als
    // 16 nach dem, was der Eater angefragt hat). Dann werden 4 FoodB in der ersten Minute gegessen: Die Gruppe braucht
    // 10 × 4 = 40 Nahrung, FoodA ist kein Überschuss mehr, obwohl von FoodA selbst keins gegessen wurde
    placeConnectedBuilding(COOK_A, Position(4, 2));
    placeConnectedBuilding(EATER, Position(-4, 2));
    GamePlayer& player = world.GetPlayer(0);
    unsigned numFood = 0;
    do
    {
        hq().AddToInventory(GoodCounts::make(FOOD_A, 1), true);
        ++numFood;
        civ::updateDistribution(world, 0);
    } while(!distribution().IsUnwanted(FOOD_A) && numFood < 60u);
    BOOST_TEST((distribution().GetState(FOOD_A) == civ::WareDistState::Surplus));
    BOOST_TEST(numFood > 16u);
    BOOST_TEST(numFood < 40u);
    player.IncreaseInventoryWare(FOOD_B, 4, WareSource::Production);
    player.DecreaseInventoryWare(FOOD_B, 4, WareUse::Production);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(FOOD_A) == civ::WareDistState::Valued));
    BOOST_TEST(!distribution().IsUnwanted(FOOD_A));
    // Mehr als 40 übrig: wieder Überschuss
    hq().AddToInventory(GoodCounts::make(FOOD_A, 60), true);
    civ::updateDistribution(world, 0);
    BOOST_TEST((distribution().GetState(FOOD_A) == civ::WareDistState::Surplus));
}

BOOST_FIXTURE_TEST_CASE(PlacesWorkersAndSoldiersHaveAWorth, WareValuesFixture)
{
    // F-120: Auf dem Land des Spielers sind Bauplätze gezählt. Ein Bauplatz kostet Ausdehnung (Militärgebäude und
    // Soldaten), ein größerer ist mindestens so viel wert wie ein kleiner
    update();
    BOOST_TEST_REQUIRE(worths().ArePlacesCounted());
    const unsigned small = worths().GetFreePlaces(civ::PlaceSize::Small);
    const unsigned medium = worths().GetFreePlaces(civ::PlaceSize::Medium);
    const unsigned large = worths().GetFreePlaces(civ::PlaceSize::Large);
    BOOST_TEST(small > 0u);
    BOOST_TEST(small >= medium);
    BOOST_TEST(medium >= large);
    const auto worthOf = [&](const civ::PlaceSize size) { return worths().GetPlace(size).GetWorth(); };
    BOOST_TEST(worthOf(civ::PlaceSize::Small) > 0);
    BOOST_TEST(worthOf(civ::PlaceSize::Medium) >= worthOf(civ::PlaceSize::Small));
    BOOST_TEST(worthOf(civ::PlaceSize::Large) >= worthOf(civ::PlaceSize::Medium));
    BOOST_TEST(worths().GetWorker().GetWorth() > 0);
    // Soldat: Gehilfe, Bier, Schwert und Schild
    civ::Worth equipment = worths().GetWorker().base;
    for(const GoodType good : SOLDIER_RECRUIT_WARES)
        equipment += worths().GetBase(good);
    BOOST_TEST(worths().GetSoldier().base == equipment);
    BOOST_TEST(equipment > worths().GetBase(GoodType::Beer));
}

BOOST_FIXTURE_TEST_CASE(BuildingPlacesAreCountedAsTheyFit, WareValuesFixture)
{
    // „Man sieht viel mehr Bauplätze, als in der Warenverteilung stehen“ (Nutzer 2026-12-27)
    update();
    const auto countNodes = [&](const std::initializer_list<BuildingQuality> qualities) {
        unsigned num = 0;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            const MapNode& node = world.GetNode(pt);
            num += node.owner == 1u && helpers::contains(qualities, world.AdjustBQ(pt, 0, node.bq)) ? 1u : 0u;
        }
        return num;
    };
    using BQ = BuildingQuality;
    // So viele Symbole zeigt die Bauhilfe
    BOOST_TEST(worths().GetPlaceNodes(civ::PlaceSize::Small)
               == countNodes({BQ::Hut, BQ::House, BQ::Castle, BQ::Harbor}));
    BOOST_TEST(worths().GetPlaceNodes(civ::PlaceSize::Medium) == countNodes({BQ::House, BQ::Castle, BQ::Harbor}));
    BOOST_TEST(worths().GetPlaceNodes(civ::PlaceSize::Large) == countNodes({BQ::Castle, BQ::Harbor}));
    BOOST_TEST(worths().GetPlaceNodes(civ::PlaceSize::Mine) == countNodes({BQ::Mine}));
    // So viele passen gleichzeitig: Wer die Hütten nacheinander wirklich baut, bekommt mindestens fast so viele unter
    const unsigned counted = worths().GetFreePlaces(civ::PlaceSize::Small);
    unsigned built = 0;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        const MapNode& node = world.GetNode(pt);
        const BuildingQuality quality = node.owner == 1u ? world.AdjustBQ(pt, 0, node.bq) : BQ::Nothing;
        if(quality != BQ::Hut && quality != BQ::House && quality != BQ::Castle)
            continue;
        world.SetBuildingSite(MAKER, pt, 0);
        ++built;
    }
    BOOST_TEST(built > 10u);
    BOOST_TEST(counted <= built * 6u / 5u);
    BOOST_TEST(counted >= built * 4u / 5u);
    // Jetzt ist kein Platz mehr
    civ::countPlaces(world);
    BOOST_TEST(worths().GetFreePlaces(civ::PlaceSize::Small) == 0u);
}

BOOST_FIXTURE_TEST_CASE(AGroupIsNeededAsMuchAsItsNeediestWareAtMost, WareValuesFixture)
{
    // Gruppe TestFood: FoodA oder FoodB. Der Eater fragt sie an, nichts ist da
    const civ::DistributionData& data = world.GetDistributionData();
    const std::optional<unsigned> group = data.FindGroup({FOOD_A, FOOD_B});
    BOOST_TEST_REQUIRE(group.has_value());
    BOOST_TEST(data.groups[*group].tag == "TestFood");
    BOOST_TEST(!data.FindGroup({FOOD_A}).has_value());
    placeConnectedBuilding(EATER, Position(-4, 2));
    // Der Bedarf entsteht gerade erst: Das Mittel steigt mit jeder Rechnung, bei Waren und Gruppe gleich (vorher zeigte
    // die Gruppe sofort x10, die Waren x2.6)
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES + 2u; ++i)
    {
        civ::updateDistribution(world, 0);
        const unsigned scarcity = distribution().GetGroupScarcity(data, *group);
        BOOST_TEST(scarcity == distribution().GetScarcity(FOOD_A));
        BOOST_TEST(scarcity == distribution().GetScarcity(FOOD_B));
    }
    BOOST_TEST(distribution().GetGroupScarcity(data, *group) == civ::MAX_SCARCITY);
    // Es fehlt so viel, wie angefragt ist, nicht je Ware noch einmal
    BOOST_TEST_REQUIRE(distribution().GetNumber(FOOD_A) < 0);
    BOOST_TEST(distribution().GetGroupNumber(*group) == distribution().GetNumber(FOOD_A));
    BOOST_TEST(distribution().GetGroupNumber(*group) == distribution().GetNumber(FOOD_B));
    // Von Hand festgelegt gilt auch für die Gruppe
    civ::WareSetting setting;
    setting.autoValue = false;
    setting.manualScarcity = 500;
    this->SetWareDistribution({{FOOD_A, setting}, {FOOD_B, setting}});
    BOOST_TEST(distribution().GetGroupScarcity(data, *group) == 500u);
    // Es wird gespeichert
    SerializedGameData sgd;
    distribution().Serialize(sgd);
    civ::WareDistribution loaded;
    loaded.Deserialize(sgd);
    BOOST_TEST(loaded.GetGroupNumber(*group) == distribution().GetGroupNumber(*group));
    BOOST_TEST(loaded.GetWorths().GetGroupScarcity(*group) == worths().GetGroupScarcity(*group));
}

BOOST_FIXTURE_TEST_CASE(WorthsAreSaved, WareValuesFixture)
{
    hq().AddToInventory(GoodCounts::make(PART, 20), true);
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {PART};
    planned[0].amount = 40;
    this->SetPlannedDemand(planned);
    civ::updateDistribution(world, 0);
    SerializedGameData sgd;
    worths().Serialize(sgd);
    civ::WareValues loaded;
    loaded.Deserialize(sgd);
    BOOST_TEST(loaded.IsComputed());
    BOOST_TEST(loaded.ArePlacesCounted());
    for(const GoodType good : {RAW, PART, ASH, FOOD_A, LOCKED, GoodType::Boards, GoodType::Beer})
    {
        BOOST_TEST(loaded.GetWorth(good) == worths().GetWorth(good));
        BOOST_TEST(loaded.GetScarcity(good) == worths().GetScarcity(good));
        BOOST_TEST(loaded.IsObtainable(good) == worths().IsObtainable(good));
        BOOST_TEST(loaded.GetBase(good) == worths().GetBase(good));
        BOOST_TEST(loaded.GetUseWorth(good) == worths().GetUseWorth(good));
        BOOST_TEST(sumOf(loaded.GetPriceParts(good)) == sumOf(worths().GetPriceParts(good)));
    }
    BOOST_TEST(loaded.GetFreePlaces(civ::PlaceSize::Small) == worths().GetFreePlaces(civ::PlaceSize::Small));
    BOOST_TEST(loaded.GetPlace(civ::PlaceSize::Large).GetWorth()
               == worths().GetPlace(civ::PlaceSize::Large).GetWorth());
    BOOST_TEST(loaded.GetSoldier().GetWorth() == worths().GetSoldier().GetWorth());
    BOOST_TEST(loaded.GetCosts().GetWage() == worths().GetCosts().GetWage());
    BOOST_TEST(loaded.GetCosts().GetYield() == worths().GetCosts().GetYield());
    BOOST_TEST(loaded.GetCosts().GetLabour(MAKER) == worths().GetCosts().GetLabour(MAKER));
    BOOST_TEST(loaded.GetCosts().GetTransportCost(PART, 10) == worths().GetCosts().GetTransportCost(PART, 10));
}

BOOST_AUTO_TEST_SUITE_END()

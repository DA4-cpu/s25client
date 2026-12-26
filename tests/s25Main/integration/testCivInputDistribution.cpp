// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/InputPlan.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civRecipeHelpers.h"
#include "factories/BuildingFactory.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>

// Inputverteilung (Konzept 2026-12-24, DESIGN.md „Inputverteilung“): die Rechnung allein
BOOST_AUTO_TEST_SUITE(CivInputPlanSuite)

namespace {
using civ::InputPlan;

InputPlan::Product makeFixedProduct(const int64_t worth)
{
    InputPlan::Product result;
    result.fixedWorth = worth;
    return result;
}

/// Das Beispiel des Nutzers (24.12.): Lin 0,5, Reed 0,4, SheepWool 0,7, Leather 1,6 (je 100 Stück, SheepWool nach
/// Angabe). Die SpinningMill macht aus 1 Lin, 1 Reed oder 0,5 SheepWool 1 Yarn (0,9), der Schneider aus 1 SheepWool
/// oder 1 Leather Kleidung (1,9). Beide schaffen 10 Schritte
struct TailorExample
{
    enum Resource : unsigned
    {
        Lin,
        Reed,
        SheepWool,
        Leather,
        SpinningTime,
        TailorTime
    };
    InputPlan plan;
    explicit TailorExample(const int64_t numWool)
    {
        plan.resources = {{10000, 500}, {10000, 400}, {numWool * 100, 700}, {10000, 1600}, {1000, 0}, {1000, 0}};
        plan.products = {makeFixedProduct(900), makeFixedProduct(1900)};
        InputPlan::Consumer spinningMill;
        spinningMill.workTime = SpinningTime;
        spinningMill.slots = {{{Lin, 100}, {Reed, 100}, {SheepWool, 50}}};
        spinningMill.outputs = {{0, 100}};
        InputPlan::Consumer tailor;
        tailor.workTime = TailorTime;
        tailor.slots = {{{SheepWool, 100}, {Leather, 100}}};
        tailor.outputs = {{1, 100}};
        plan.consumers = {spinningMill, tailor};
        plan.Compute();
    }
    /// Stück, auf Zehntel gerundet
    double spinning(const unsigned alternative) const { return toTenths(plan.GetAmountWith(0, 0, alternative)); }
    double tailor(const unsigned alternative) const { return toTenths(plan.GetAmountWith(1, 0, alternative)); }
    static double toTenths(const int64_t amount) { return static_cast<double>((amount + 5) / 10) / 10.; }
};
} // namespace

BOOST_AUTO_TEST_CASE(ExampleOfTheUser)
{
    // 4 SheepWool: alle an den Schneider, denn dort erspart 1 Stück 1 Leather (1,6), der SpinningMill nur 2 Reed (0,8)
    {
        const TailorExample example(4);
        BOOST_TEST(example.tailor(0) == 4.0);
        BOOST_TEST(example.tailor(1) == 6.0);
        BOOST_TEST(example.spinning(0) == 0.0);
        BOOST_TEST(example.spinning(1) == 10.0);
        BOOST_TEST(example.spinning(2) == 0.0);
        BOOST_TEST(example.plan.GetCost(TailorExample::SheepWool).value() == 1600);
    }
    // 10: Der Schneider braucht kein Leather mehr
    {
        const TailorExample example(10);
        BOOST_TEST(example.tailor(0) == 10.0);
        BOOST_TEST(example.tailor(1) == 0.0);
        BOOST_TEST(example.spinning(1) == 10.0);
        BOOST_TEST(example.plan.GetWorthFor(1, 0, 0) == 1600);
    }
    // 14: Er ist voll, der Rest geht an die SpinningMill. Ein Stück erspart ihr 2 Reed
    {
        const TailorExample example(14);
        BOOST_TEST(example.tailor(0) == 10.0);
        BOOST_TEST(example.spinning(2) == 4.0);
        BOOST_TEST(example.spinning(1) == 2.1, boost::test_tools::tolerance(0.06));
        BOOST_TEST(example.plan.GetCost(TailorExample::SheepWool).value() == 800);
    }
    // 20: Beide sind voll, 5 bleiben übrig und kosten nur ihren Restwert
    {
        const TailorExample example(20);
        BOOST_TEST(example.tailor(0) == 10.0);
        BOOST_TEST(example.spinning(2) == 5.0);
        BOOST_TEST(example.spinning(1) == 0.0);
        BOOST_TEST(example.plan.GetCost(TailorExample::SheepWool).value() == 700);
        BOOST_TEST(example.plan.GetLeft(TailorExample::SheepWool) >= 490);
    }
}

BOOST_AUTO_TEST_CASE(ASecondInputLimitsTheFirst)
{
    // Der Abnehmer A braucht Holz und Eisen, aber es gibt nur 3 Eisen: Er bekommt nur 3 Holz. B macht aus dem Rest
    // etwas weniger Wertvolles
    InputPlan plan;
    plan.resources = {{1000, 100}, {300, 100}, {1000, 0}, {1000, 0}};
    plan.products = {makeFixedProduct(5000), makeFixedProduct(1000)};
    InputPlan::Consumer a;
    a.workTime = 2;
    a.slots = {{{0, 100}}, {{1, 100}}};
    a.outputs = {{0, 100}};
    InputPlan::Consumer b;
    b.workTime = 3;
    b.slots = {{{0, 100}}};
    b.outputs = {{1, 100}};
    plan.consumers = {a, b};
    plan.Compute();
    BOOST_TEST(plan.GetAmountWith(0, 0, 0) <= 300);
    BOOST_TEST(plan.GetAmountWith(0, 0, 0) >= 290);
    BOOST_TEST(plan.GetAmountWith(0, 1, 0) == plan.GetAmountWith(0, 0, 0));
    BOOST_TEST(plan.GetAmountWith(1, 0, 0) >= 690);
}

BOOST_AUTO_TEST_CASE(NobodyIsIdleWhileWaresAreLeft)
{
    // Das Produkt ist weniger wert als sein Eingang. Es bekommt ihn trotzdem, weil ihn sonst niemand will: Anhalten
    // darf nur die Gesamtverteilung
    InputPlan plan;
    plan.resources = {{500, 1000}, {1000, 0}};
    plan.products = {makeFixedProduct(300)};
    InputPlan::Consumer consumer;
    consumer.workTime = 1;
    consumer.slots = {{{0, 100}}};
    consumer.outputs = {{0, 100}};
    plan.consumers = {consumer};
    plan.Compute();
    BOOST_TEST(plan.GetSteps(0) >= 490);
    // Aber er verdrängt niemanden: Ein Abnehmer mit einem wertvollen Produkt bekommt alles
    InputPlan::Consumer valuable = consumer;
    valuable.workTime = 2;
    valuable.outputs = {{1, 100}};
    plan.resources.push_back({1000, 0});
    plan.products.push_back(makeFixedProduct(5000));
    plan.consumers = {consumer, valuable};
    plan.Compute();
    BOOST_TEST(plan.GetSteps(0) <= 10);
    BOOST_TEST(plan.GetSteps(1) >= 490);
}

BOOST_AUTO_TEST_CASE(TheWholeChainCounts)
{
    // 10 Corn. Die Mine isst Corn oder Meal, die Kitchen macht aus 2 Corn 3 Meal und schafft 3 Schritte. Mit den
    // Geboten der ersten Rechnung ist Meal der Mine so viel wert wie Corn, also geht Corn zuerst in die Kitchen
    enum Resource : unsigned
    {
        Corn,
        Meal,
        KitchenTime,
        MineTime
    };
    InputPlan plan;
    plan.resources = {{1000, 1000}, {0, 700}, {300, 0}, {2000, 0}};
    plan.resources[Meal].wantsBids = true;
    InputPlan::Product meal;
    meal.base = 700;
    meal.isIntermediate = true;
    plan.products = {meal, makeFixedProduct(3000)};
    InputPlan::Consumer kitchen;
    kitchen.workTime = KitchenTime;
    kitchen.slots = {{{Corn, 200}}};
    kitchen.outputs = {{0, 300}};
    InputPlan::Consumer mine;
    mine.workTime = MineTime;
    mine.slots = {{{Corn, 100}, {Meal, 100}}};
    mine.outputs = {{1, 100}};
    plan.consumers = {kitchen, mine};
    plan.Compute();
    // Ohne Gebote ist Meal fast nichts wert
    BOOST_TEST(plan.GetSteps(0) <= 10);
    for(unsigned i = 0; i < 3; ++i)
    {
        plan.products[0].bids = plan.CalcBids()[Meal];
        BOOST_TEST_REQUIRE(!plan.products[0].bids.empty());
        // Was die Kitchen macht, ist beim nächsten Mal da
        plan.resources[Meal].supply = plan.GetSteps(0) * 3;
        plan.Compute();
    }
    BOOST_TEST(plan.GetSteps(0) >= 290);
    BOOST_TEST(plan.GetAmountWith(1, 0, 0) <= 420);
    BOOST_TEST(plan.GetAmountWith(1, 0, 1) >= 850);
}

BOOST_AUTO_TEST_CASE(OnlyTheOneWhoNeedsItGetsAScarceWare)
{
    // PapyrusPlant ist auch eine Faser, aber nur die PapyrusPress macht daraus Schriftrollen. Andere Fasern sind da
    InputPlan plan;
    plan.resources = {{600, 1900}, {5000, 1900}, {1000, 0}, {1000, 0}};
    plan.products = {makeFixedProduct(3000), makeFixedProduct(4000)};
    InputPlan::Consumer spinningMill;
    spinningMill.workTime = 2;
    spinningMill.slots = {{{0, 100}, {1, 100}}};
    spinningMill.outputs = {{0, 100}};
    InputPlan::Consumer press;
    press.workTime = 3;
    press.slots = {{{0, 100}}};
    press.outputs = {{1, 100}};
    plan.consumers = {spinningMill, press};
    plan.Compute();
    BOOST_TEST(plan.GetAmountWith(0, 0, 0) == 0);
    BOOST_TEST(plan.GetAmountWith(1, 0, 0) >= 590);
    BOOST_TEST(plan.GetSteps(0) >= 990);
}

BOOST_AUTO_TEST_CASE(EndProductsLoseWorthWithEveryPiece)
{
    // Zwei Werkstätten machen aus demselben Eisen verschiedene Produkte, gleich wertvoll, beide mit einem Bedarf
    // von 10. Vom ersten liegen schon 9 da: Das zweite bekommt mehr
    InputPlan plan;
    plan.resources = {{1000, 100}, {2000, 0}, {2000, 0}};
    plan.demands = {{1000, 900}, {1000, 0}};
    InputPlan::Product first, second;
    first.base = second.base = 1000;
    first.demands = {0};
    first.have = 900;
    second.demands = {1};
    plan.products = {first, second};
    for(unsigned i = 0; i < 2; ++i)
    {
        InputPlan::Consumer consumer;
        consumer.workTime = 1u + i;
        consumer.slots = {{{0, 100}}};
        consumer.outputs = {{i, 100}};
        plan.consumers.push_back(consumer);
    }
    plan.Compute();
    BOOST_TEST(plan.GetSteps(1) > plan.GetSteps(0) * 4);
    BOOST_TEST(plan.GetSteps(0) + plan.GetSteps(1) >= 980);
}

BOOST_AUTO_TEST_CASE(BidsAreSorted)
{
    std::vector<InputPlan::Bid> bids{{100, 5}, {300, 2}, {100, 3}, {200, 4}};
    bids = InputPlan::SortBids(bids);
    BOOST_TEST_REQUIRE(bids.size() == 3u);
    BOOST_TEST((bids[0] == InputPlan::Bid{300, 2}));
    BOOST_TEST((bids[1] == InputPlan::Bid{200, 4}));
    BOOST_TEST((bids[2] == InputPlan::Bid{100, 8}));
    // Zu viele werden zusammengefasst, die Menge bleibt
    bids.clear();
    for(int64_t i = 0; i < 500; ++i)
        bids.push_back({1000 + i, 10});
    bids = InputPlan::SortBids(bids);
    BOOST_TEST(bids.size() <= InputPlan::MAX_BIDS);
    int64_t total = 0;
    for(unsigned i = 0; i < bids.size(); ++i)
    {
        total += bids[i].amount;
        if(i > 0)
            BOOST_TEST(bids[i].worth < bids[i - 1].worth);
    }
    BOOST_TEST(total == 5000);
}

BOOST_AUTO_TEST_SUITE_END()

// Die Inputverteilung im Spiel
BOOST_AUTO_TEST_SUITE(CivInputDistributionSuite)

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
                          const unsigned workTime)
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

/// Der Spinner macht aus jeder Faser (Reed2, Plant2) Yarn2, die Press nur aus Plant2 Paper2. Der Composter2 nimmt nur
/// Überschuss. Alle brauchen je Schritt eine halbe Minute. Reed2 und Plant2 stellen zwei Werkstätten ohne Eingang her
/// (1 Minute je Stück)
WorldDescription makeDesc()
{
    WorldDescription desc;
    desc.wares.push_back(makeWare("Plant2", "Fibers2"));
    desc.wares.push_back(makeWare("Reed2", "Fibers2"));
    desc.wares.push_back(makeWare("Yarn2"));
    desc.wares.push_back(makeWare("Paper2"));
    desc.wares.push_back(makeWare("Compost2"));
    desc.workshops.push_back(makeWorkshop("Spinner", {InputDesc{{"Fibers2"}}}, "Yarn2", 600));
    desc.workshops.push_back(makeWorkshop("Press", {InputDesc{{"Plant2"}}}, "Paper2", 600));
    InputDesc surplus{{"Fibers2"}};
    surplus.surplusOnly = true;
    desc.workshops.push_back(makeWorkshop("Composter2", {surplus}, "Compost2", 600));
    desc.workshops.push_back(makeWorkshop("PlantMaker", {}, "Plant2", 1200));
    desc.workshops.push_back(makeWorkshop("ReedMaker", {}, "Reed2", 1200));
    return desc;
}

const GoodType PLANT = getCustomGood(0), REED = getCustomGood(1), YARN = getCustomGood(2), PAPER = getCustomGood(3);
const BuildingType SPINNER = getCustomBuilding(0), PRESS = getCustomBuilding(1), COMPOSTER = getCustomBuilding(2);

struct InputDistributionFixture : public WorldWithGCExecution1P
{
    InputDistributionFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeDesc()));
        civ::startGame(world);
    }
    GamePlayer& player() { return world.GetPlayer(0); }
    nobBaseWarehouse& hq() { return *player().GetHQ(); }
    civ::InputDistribution& inputs() { return player().GetWareDistribution().GetInputs(); }

    nobUsual& placeBuilding(const BuildingType bld, const Position offset, const bool connected = true)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        auto* building = world.GetSpecObj<nobUsual>(pos);
        BOOST_TEST_REQUIRE(building);
        if(connected)
        {
            this->BuildRoadForBlds(pos, hqPos);
            RTTR_EXEC_TILL(4000, building->HasWorker());
        }
        return *building;
    }
    void plan() { civ::updateDistribution(world, 0, true); }
    /// So viele Rechnungen, dass die geglätteten Mengen der Lage entsprechen
    void planUntilStable()
    {
        for(unsigned i = 0; i < 30; ++i)
            plan();
    }
    /// So viel ist für das Gebäude im Lager und unterwegs
    static unsigned numIncoming(const nobUsual& building, const unsigned input = 0)
    {
        return building.GetNumWares(input) + building.GetNumOrderedWares(input);
    }
    /// Von dieser Ware (Nummer im ersten Eingang) sind so viele im Gebäude oder unterwegs dorthin
    unsigned numOf(const nobUsual& building, const GoodType good)
    {
        const auto& wares = BLD_WORK_DESC[building.GetBuildingType()].inputs[0].wares;
        const auto idx = static_cast<unsigned>(std::find(wares.begin(), wares.end(), good) - wares.begin());
        unsigned result = building.GetInputCounts(0)[idx];
        for(const Ware* ware : player().GetWares())
            result += ware->GetGoal() == &building && ware->type == good ? 1u : 0u;
        return result;
    }
    /// Eine neue Ware an der Fahne des Gebäudes: Wohin geht sie?
    noBaseBuilding* findClient(const GoodType good, noBaseBuilding& at)
    {
        Ware ware(good, nullptr, at.GetFlag());
        noBaseBuilding* client = player().FindClientForWare(ware);
        player().RemoveWare(ware);
        return client;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(BuildingsOrderThemselvesUntilThereIsAPlan, InputDistributionFixture)
{
    BOOST_TEST(civ::isManagedInput(world, SPINNER, 0));
    BOOST_TEST(civ::isManagedInput(world, PRESS, 0));
    BOOST_TEST(!civ::isManagedInput(world, COMPOSTER, 0)); // Nur Überschuss: bestellt selbst
    hq().AddToInventory(GoodCounts::make(REED, 20), true);
    const nobUsual& spinner = placeBuilding(SPINNER, Position(4, 2));
    BOOST_TEST(!inputs().IsActive());
    BOOST_TEST(civ::ordersItself(world, spinner, 0));
    // Der Arbeiter holt selbst eine Ware für den nächsten Arbeitsschritt
    RTTR_EXEC_TILL(1000, numIncoming(spinner) == 1u);
    BOOST_TEST(spinner.GetFetchingCraftsman());
    // Mit einem Plan bestellt es nichts mehr selbst
    plan();
    BOOST_TEST(inputs().IsActive());
    BOOST_TEST(!civ::ordersItself(world, spinner, 0));
}

BOOST_FIXTURE_TEST_CASE(TheScarceFiberGoesToThePress, InputDistributionFixture)
{
    const nobUsual& spinner = placeBuilding(SPINNER, Position(4, 2));
    const nobUsual& press = placeBuilding(PRESS, Position(-4, 2));
    hq().AddToInventory(GoodCounts::make(REED, 60), true);
    hq().AddToInventory(GoodCounts::make(PLANT, 5), true);
    plan();
    // Ohne Plan nimmt der Spinner die Ware, die zuerst definiert ist: Plant2
    BOOST_TEST(inputs().GetAmount(PLANT, PRESS) > 0);
    BOOST_TEST(inputs().GetAmount(PLANT, SPINNER) == 0);
    BOOST_TEST(inputs().GetAmount(REED, SPINNER) > 0);
    BOOST_TEST(inputs().GetPercent(PLANT, PRESS) == 100u);
    BOOST_TEST(inputs().GetWorthFor(PLANT, PRESS) > 0);
    for(unsigned i = 0; i < 10; ++i)
    {
        inputs().Deliver(world, 0);
        RTTR_SKIP_GFS(200);
    }
    BOOST_TEST(numOf(spinner, PLANT) == 0u);
    BOOST_TEST(numIncoming(spinner) > 0u);
    BOOST_TEST(player().GetInventory()[PLANT] + numIncoming(press) > 0u);
    // Alle 5 Plant2 wurden Paper2 oder werden es noch, keins wurde Yarn2
    BOOST_TEST(player().GetInventory()[PAPER] > 0u);
    BOOST_TEST(player().GetInventory()[PAPER] + player().GetInventory()[PLANT] >= 4u);
}

BOOST_FIXTURE_TEST_CASE(WaresAtAFlagGoToWhoHasAShare, InputDistributionFixture)
{
    nobUsual& spinner = placeBuilding(SPINNER, Position(4, 2));
    nobUsual& press = placeBuilding(PRESS, Position(-4, 2));
    hq().AddToInventory(GoodCounts::make(REED, 60), true);
    hq().AddToInventory(GoodCounts::make(PLANT, 5), true);
    planUntilStable();
    BOOST_TEST(findClient(PLANT, spinner) == &press);
    // Von ihrer eigenen Fahne kommt keine Ware in die Press. Der Spinner hat keinen Anteil: ins Lager
    BOOST_TEST(findClient(PLANT, press) == &hq());
    // Eine Ware, die niemand braucht
    BOOST_TEST(findClient(YARN, press) == &hq());
}

BOOST_FIXTURE_TEST_CASE(ShareOfThePlayer, InputDistributionFixture)
{
    placeBuilding(SPINNER, Position(4, 2));
    placeBuilding(PRESS, Position(-4, 2));
    hq().AddToInventory(GoodCounts::make(PLANT, 10), true);
    hq().AddToInventory(GoodCounts::make(REED, 60), true);
    // Der Spinner soll 40 % von Plant2 bekommen, obwohl genug Reed2 da ist
    BOOST_TEST(!inputs().GetManualPercent(PLANT, SPINNER));
    this->SetInputShare(PLANT, SPINNER, 40);
    BOOST_TEST(inputs().GetManualPercent(PLANT, SPINNER).value() == 40u);
    plan();
    BOOST_TEST(inputs().GetPercent(PLANT, SPINNER) >= 38u);
    BOOST_TEST(inputs().GetPercent(PLANT, SPINNER) <= 42u);
    // 0 %: gar nichts, auch wenn es übrig ist
    hq().AddToInventory(GoodCounts::make(PLANT, 100), true);
    this->SetInputShare(PLANT, SPINNER, 0);
    for(unsigned i = 0; i < 80; ++i) // Die geglättete Menge läuft aus
        plan();
    BOOST_TEST(inputs().GetPercent(PLANT, SPINNER) == 0u);
    // Wieder automatisch
    this->SetInputShare(PLANT, SPINNER, std::nullopt);
    BOOST_TEST(!inputs().GetManualPercent(PLANT, SPINNER));
}

BOOST_FIXTURE_TEST_CASE(NobodyStandsStillWhileWaresAreLeft, InputDistributionFixture)
{
    // Nur Plant2, und viel mehr, als die Press verarbeiten kann: Der Spinner bekommt sie auch
    const nobUsual& spinner = placeBuilding(SPINNER, Position(4, 2));
    placeBuilding(PRESS, Position(-4, 2));
    hq().AddToInventory(GoodCounts::make(PLANT, 100), true);
    plan();
    RTTR_EXEC_TILL(1000, spinner.HasWorker() && numIncoming(spinner) >= 1u);
}

BOOST_FIXTURE_TEST_CASE(BuildingSitesGetTheirMaterialAtOnce, InputDistributionFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Boards, 20), true);
    placeBuilding(SPINNER, Position(4, 2));
    plan();
    const MapPoint sitePos = world.MakeMapPoint(hqPos + Position(-4, 2));
    this->SetBuildingSite(sitePos, PRESS);
    const auto* site = world.GetSpecObj<noBuildingSite>(sitePos);
    BOOST_TEST_REQUIRE(site);
    this->BuildRoadForBlds(sitePos, hqPos);
    // Alles, was fehlt, ist unterwegs: Die Bretter sind übrig, die Baustelle wartet nicht auf den nächsten Plan
    BOOST_TEST(site->GetNumMissing(0) == 0u);
}

BOOST_FIXTURE_TEST_CASE(WaresAreNotKeptForSomeoneOutOfReach, InputDistributionFixture)
{
    // Ein zweites Lager hat eigene Straßen und 5 Plant2. Die Press will sie, kann sie aber nicht bekommen. Der Spinner
    // an diesem Lager bekommt sie, obwohl der Plan sie für die Press vorsieht
    const nobUsual& spinner = placeBuilding(SPINNER, Position(4, 2));
    const nobUsual& press = placeBuilding(PRESS, Position(-4, 2));
    // Den Spinner vom Hauptquartier trennen und mit dem Lager verbinden
    const MapPoint flagPos = spinner.GetFlagPos();
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(dir != Direction::NorthWest && world.GetPointRoad(flagPos, dir) == PointRoad::Normal)
            this->DestroyRoad(flagPos, dir);
    }
    const MapPoint storePos = world.MakeMapPoint(spinner.GetPos() + Position(0, 4));
    BuildingFactory::CreateBuilding(world, BuildingType::Storehouse, storePos, 0, Nation::Romans);
    auto* store = world.GetSpecObj<nobBaseWarehouse>(storePos);
    BOOST_TEST_REQUIRE(store);
    this->BuildRoadForBlds(storePos, spinner.GetPos());
    BOOST_TEST_REQUIRE(world.FindPathForWareOnRoads(*store, spinner) != RoadPathDirection::None);
    BOOST_TEST_REQUIRE((world.FindPathForWareOnRoads(*store, press) == RoadPathDirection::None));
    store->AddToInventory(GoodCounts::make(PLANT, 5), true);
    // Reed2 gibt es genug, aber nur beim Hauptquartier: Der Plan kennt nur Mengen, nicht die Straßen
    hq().AddToInventory(GoodCounts::make(REED, 60), true);
    planUntilStable();
    BOOST_TEST(inputs().GetAmount(PLANT, PRESS) > inputs().GetAmount(PLANT, SPINNER));
    const unsigned before = numOf(spinner, PLANT);
    inputs().Deliver(world, 0);
    BOOST_TEST(numOf(spinner, PLANT) > before);
}

BOOST_FIXTURE_TEST_CASE(PlanIsSaved, InputDistributionFixture)
{
    placeBuilding(SPINNER, Position(4, 2));
    placeBuilding(PRESS, Position(-4, 2));
    hq().AddToInventory(GoodCounts::make(REED, 30), true);
    hq().AddToInventory(GoodCounts::make(PLANT, 5), true);
    this->SetInputShare(REED, SPINNER, 70);
    plan();
    inputs().Deliver(world, 0);
    SerializedGameData sgd;
    inputs().Serialize(sgd);
    civ::InputDistribution loaded;
    loaded.Deserialize(sgd);
    BOOST_TEST(loaded.IsActive());
    BOOST_TEST(loaded.GetManualPercent(REED, SPINNER).value() == 70u);
    BOOST_TEST_REQUIRE(loaded.GetShares().size() == inputs().GetShares().size());
    BOOST_TEST(!loaded.GetShares().empty());
    for(unsigned i = 0; i < loaded.GetShares().size(); ++i)
    {
        const civ::InputShare &a = loaded.GetShares()[i], &b = inputs().GetShares()[i];
        BOOST_TEST((a.target == b.target));
        BOOST_TEST((a.good == b.good));
        BOOST_TEST(a.amount == b.amount);
        BOOST_TEST(a.credit == b.credit);
        BOOST_TEST(a.worth == b.worth);
    }
    for(const GoodType good : {REED, PLANT, YARN, GoodType::Boards})
    {
        BOOST_TEST((loaded.GetBids(good) == inputs().GetBids(good)));
        BOOST_TEST((loaded.GetCost(good) == inputs().GetCost(good)));
        BOOST_TEST(loaded.GetLeft(good) == inputs().GetLeft(good));
    }
}

BOOST_AUTO_TEST_SUITE_END()

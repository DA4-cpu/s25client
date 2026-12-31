// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Zivilisationsmodus, T109 „Worth neu aufbauen“: Lohn und Ertrag der Gebäude entstehen in der Partie

#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHouse.h"
#include "buildings/nobUsual.h"
#include "civ/Population.h"
#include "civ/ProductionCosts.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareValues.h"
#include "factories/BuildingFactory.h"
#include "helpers/EnumRange.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameData/SettingTypeConv.h"
#include "gameData/ShieldConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>

BOOST_AUTO_TEST_SUITE(ProductionCostsSuite)

namespace {
/// Der Baker macht aus nichts Bread, der Carver Toys, der Potter in der 5-fachen Zeit Dolls. Jeder Siedler isst in 10
/// Minuten 2 Bread. Im Hut wohnen 8. Das Hauptquartier hat 1 Träger, sonst blieben die Toys liegen, und der Carver
/// hörte bei voller Fahne auf
const char* const testLua = R"(
rttr:SetWare{ Bread = { kind = { "Food" } } }
rttr:AddWare{ name = "Toys", title = "Toys", kind = "Plaything", look = "Stones", transport = "Stones" }
rttr:AddEffect{ name = "popgrowth", title = "Growth", kind = "population" }
rttr:AddNeed{ name = "Food", wares = { "Food" }, amount = 2, weight = 1, priceRise = 2.5, deathText = "died of hunger",
    effects = { popgrowth = { fulfilment = { [0] = 0.75, [50] = 1, [100] = 1.01 } } } }
rttr:AddEstate{ name = "Folk", rank = "lower", needs = { "Food" }, jobs = "all" }
rttr:SetPopulation{ urgency = 3, workMinutes = 10, restTime = 60, maxErrands = 3, fetchDistance = 40,
    homeMinutes = 5, drinkTime = 5, start = { verylow = 30, low = 40, normal = 50, alot = 70 } }
rttr:SetBuilding{ name = "Headquarters", porters = 1, dwelling = { estate = "Folk" } }
rttr:AddWorkshop{ name = "Baker", title = "Baker", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "BakerWorker", look = "Carpenter" }, porters = 0, outputs = { "Bread" }, workTime = 600 }
rttr:AddWorkshop{ name = "Carver", title = "Carver", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "CarverWorker", look = "Carpenter" }, porters = 0, outputs = { "Toys" }, workTime = 600 }
rttr:AddWorkshop{ name = "Hut", title = "Hut", size = "small", cost = { Boards = 20 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Folk" } }
rttr:AddWare{ name = "Dolls", title = "Dolls", kind = "Plaything", look = "Stones", transport = "Stones" }
rttr:AddWorkshop{ name = "Potter", title = "Potter", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "PotterWorker", look = "Carpenter" }, porters = 0, outputs = { "Dolls" }, workTime = 3000 }
rttr:AddWorkshop{ name = "Playground", title = "Playground", size = "small", cost = { Plaything = 5 }, look = "Woodcutter",
    dwelling = { beds = 1, estate = "Folk" } }
)";

const GoodType TOYS = getCustomGood(0), DOLLS = getCustomGood(1);
const BuildingType CARVER = getCustomBuilding(1), HUT = getCustomBuilding(2), POTTER = getCustomBuilding(3);

struct CostsFixture : public WorldWithGCExecution<1, 64, 40>
{
    CostsFixture()
    {
        WorldDescription desc;
        {
            rttr::test::TmpFolder tmp;
            {
                boost::nowide::ofstream file(tmp / "default.lua");
                file << testLua;
            }
            GameDataLoader loader(desc, tmp);
            BOOST_TEST_REQUIRE(loader.Load());
        }
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
                world.SetOwner(pt, 1);
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        // Keine Leute außer denen des Tests
        for(const auto job : helpers::enumRange<Job>())
        {
            const unsigned count = hq().GetNumRealFigures(job);
            hq().RemoveSettlers(job, count);
            player().DecreaseInventoryJob(job, count);
        }
        hq().AddToInventory(GoodCounts::make(GoodType::Bread, 200), true, WareSource::Added);
    }
    GamePlayer& player() { return world.GetPlayer(0); }
    nobBaseWarehouse& hq() { return *player().GetHQ(); }
    const civ::WareValues& worths() { return player().GetWareDistribution().GetWorths(); }
    const civ::ProductionCosts& costs() { return worths().GetCosts(); }
    void addSettlers(const unsigned count)
    {
        hq().AddSettlers(Job::Helper, count);
        player().IncreaseInventoryJob(Job::Helper, count);
    }
    noBaseBuilding& place(const BuildingType bld, const Position offset)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        auto* building = world.GetSpecObj<noBaseBuilding>(pos);
        BOOST_TEST_REQUIRE(building);
        this->BuildRoadForBlds(pos, hqPos);
        return *building;
    }
    /// Spielzeit, in der auch die Gesamtverteilung rechnet
    void run(const unsigned minutes)
    {
        for(unsigned i = 0; i < minutes * 1200u / civ::DISTRIBUTION_INTERVAL; ++i)
        {
            RTTR_SKIP_GFS(civ::DISTRIBUTION_INTERVAL);
            civ::updateDistribution(world, 0);
        }
    }
    void planToys(const unsigned amount)
    {
        std::vector<civ::PlannedDemand> planned(1);
        planned[0].wares = {TOYS};
        planned[0].amount = static_cast<uint16_t>(amount);
        this->SetPlannedDemand(planned);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(IdleSettlersWorkForTheirLiving, CostsFixture)
{
    // Gibt es Siedler ohne Arbeit, ist der Lohn genau das, was ein Siedler zum Leben braucht: Nahrung und Bett
    addSettlers(20);
    place(HUT, Position(6, 0));
    place(CARVER, Position(-6, 0));
    civ::updateDistribution(world, 0);
    BOOST_TEST(std::abs(costs().GetWage() - costs().GetLivingCosts()) <= 2);
    // Weniger als der Wert der Arbeit: Der Rest ist der Ertrag der Gebäude
    BOOST_TEST(costs().GetWage() < civ::WORTH_UNIT);
    BOOST_TEST(costs().GetYield() > 0);
    // Lohn und Preis des Betts hängen voneinander ab: Nach einigen Rechnungen passt es zusammen
    for(unsigned i = 0; i < 20; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(costs().GetGoodsPerSettler() > 0);
    // In 10 Minuten 2 Bread, also je Minute ein Fünftel davon, zum Preis von heute: Es liegt viel zu viel da
    BOOST_TEST(worths().GetWorth(GoodType::Bread) < worths().GetBase(GoodType::Bread));
    BOOST_TEST(std::abs(costs().GetGoodsPerSettler() - worths().GetWorth(GoodType::Bread) / 5) <= 2);
    BOOST_TEST(std::abs(costs().GetNormalGoodsPerSettler() - worths().GetBase(GoodType::Bread) / 5) <= 2);
    // Ein Bett kostet seinen Teil des Huts, je Minute den Ertrag, den jedes Gebäude bringen muss
    BOOST_TEST(costs().GetLivingCosts() > costs().GetGoodsPerSettler());
    BOOST_TEST(std::abs(costs().GetLivingCosts() - costs().GetGoodsPerSettler()
                        - costs().GetYieldOf(worths().GetBed().GetWorth()))
               <= 2);
}

BOOST_FIXTURE_TEST_CASE(HungerRaisesTheWage, CostsFixture)
{
    // Nutzer 2026-12-31: „Ist das nicht genau der realistischste Effekt“. Brot wird knapp und teuer: Wer arbeitet, muss
    // mehr verdienen, auch wenn es Siedler ohne Arbeit gibt
    addSettlers(20);
    place(HUT, Position(6, 0));
    place(CARVER, Position(-6, 0));
    for(unsigned i = 0; i < 20; ++i)
        civ::updateDistribution(world, 0);
    const civ::Worth wage = costs().GetWage(), living = costs().GetLivingCosts();
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {GoodType::Bread};
    planned[0].amount = 2000;
    this->SetPlannedDemand(planned);
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(worths().GetWorth(GoodType::Bread) > worths().GetBase(GoodType::Bread));
    BOOST_TEST(costs().GetLivingCosts() > living);
    // Der Lohn folgt in 10 Minuten
    const civ::Worth soon = costs().GetWage();
    BOOST_TEST(soon < costs().GetLivingCosts());
    for(unsigned i = 0; i < 60; ++i)
        civ::updateDistribution(world, 0);
    BOOST_TEST(costs().GetWage() > soon);
    BOOST_TEST(costs().GetWage() > wage);
    BOOST_TEST(costs().GetWage() <= civ::WORTH_UNIT);
}

BOOST_FIXTURE_TEST_CASE(BuildingsHaveAStartUpTime, CostsFixture)
{
    // Nutzer 2026-12-31: „Lieber sollten die Gebäude eine Anlaufzeit bekommen.“ Bis dahin zählt nichts, was das Gebäude
    // tut
    addSettlers(20);
    const auto& carver = static_cast<const nobUsual&>(place(CARVER, Position(-6, 0)));
    planToys(500);
    RTTR_SKIP_GFS(civ::START_UP_MINUTES * 1200u - 200u);
    BOOST_TEST_REQUIRE(carver.GetWorkTotals().workedGFs > 1200u);
    BOOST_TEST(civ::measureWork(player())[CARVER].workedGFs == 0u);
    BOOST_TEST(civ::measureWork(player())[CARVER].made.empty());
    civ::updateDistribution(world, 0);
    BOOST_TEST(costs().GetYield() > 0);
    // Danach zählt es nur mit der Zeit, die es seitdem gearbeitet hat
    constexpr unsigned skippedGFs = 9000;
    RTTR_SKIP_GFS(skippedGFs);
    const civ::TypeWork work = civ::measureWork(player())[CARVER];
    BOOST_TEST_REQUIRE(work.IsMeasured());
    BOOST_TEST(work.workedGFs < carver.GetWorkTotals().workedGFs);
    BOOST_TEST(work.workedGFs <= skippedGFs);
    BOOST_TEST(work.GetMade(TOYS) > 0u);
    // Der Ertrag ist genau das, was die Leute nach ihrem Lohn übrig lassen, durch den Wert der Gebäude. Kein weiteres
    // Gebäude zählt mit
    for(unsigned i = 0; i < 20; ++i)
        civ::updateDistribution(world, 0);
    // Dazu die Zeit des Lagerträgers mit seinen Pausen
    const double porter = player().GetEconomyStatistics().GetPorterGFs(civ::BALANCE_MINUTES, em.GetCurrentGF())
                          * (1. + static_cast<double>(work.breakGFs) / static_cast<double>(work.targetGFs));
    const double workers = static_cast<double>(work.workedGFs) * costs().GetLabour(CARVER) / 1000. + porter;
    // Gemessen wird über die laufende Minute und die 9 davor
    const double window = em.GetCurrentGF() % 1200u + 9u * 1200u;
    const double value = static_cast<double>(work.workedGFs * worths().GetBuildingWorth(CARVER, true))
                         + window * static_cast<double>(worths().GetBuildingWorth(BuildingType::Headquarters, true));
    const double rest = workers * static_cast<double>(civ::WORTH_UNIT - costs().GetWage());
    BOOST_TEST(static_cast<double>(costs().GetYield()) == rest * 1000000. / value, boost::test_tools::tolerance(0.1));
}

BOOST_FIXTURE_TEST_CASE(WaresPayTheWorkAndTheBuilding, CostsFixture)
{
    // Der Preis der Toys enthält den Lohn der Arbeitszeit und für dieselbe Zeit den Ertrag des Carvers
    addSettlers(20);
    place(CARVER, Position(-6, 0));
    civ::updateDistribution(world, 0);
    civ::updateDistribution(world, 0);
    const civ::PriceParts& toys = worths().GetPriceParts(TOYS);
    BOOST_TEST(toys.wares == 0);
    BOOST_TEST(toys.work > 0);
    BOOST_TEST(toys.building > 0);
    BOOST_TEST(toys.transport > 0);
    const auto wage = static_cast<double>(costs().GetMinuteWage(CARVER));
    const auto yield = static_cast<double>(costs().GetYieldOf(worths().GetBuildingWorth(CARVER, true)));
    BOOST_TEST(static_cast<double>(toys.building) / static_cast<double>(toys.work) == yield / wage,
               boost::test_tools::tolerance(0.2));
}

BOOST_FIXTURE_TEST_CASE(WagesRiseWhenSettlersAreMissing, CostsFixture)
{
    // 4 Carver, aber nur 2 Siedler dafür, und die Toys werden gebraucht
    addSettlers(2);
    for(const Position offset : {Position(-6, 0), Position(6, 0), Position(-6, 6), Position(6, 6)})
        place(CARVER, offset);
    planToys(500);
    // Bestellt: Auch wenn schon viele da sind, machen die Carver weiter
    this->ChangeWareOrders(TOYS, 100);
    // Solange die Carver anlaufen, ist nicht gemessen, was ihre Arbeit einbringt: Es gilt, was die Siedler zum Leben
    // brauchen. Der dritte Siedler wird Träger, denn an den Fahnen liegen schon Toys
    run(2);
    addSettlers(1);
    run(civ::START_UP_MINUTES - 2u);
    const civ::Worth firstWage = costs().GetWage();
    const int64_t firstYield = costs().GetYield();
    // Danach steigt der Lohn nach und nach
    run(7);
    const civ::Worth middleWage = costs().GetWage();
    BOOST_TEST(middleWage > firstWage);
    BOOST_TEST(middleWage > costs().GetLivingCosts());
    run(5);
    const civ::Worth highWage = costs().GetWage();
    BOOST_TEST(highWage > middleWage);
    BOOST_TEST(highWage <= civ::WORTH_UNIT);
    // Je teurer die Arbeit, desto weniger bleibt für die Gebäude: Sie sind im Vergleich billig
    BOOST_TEST(costs().GetYield() < firstYield);
    // Kommen genug Siedler dazu, sinkt er wieder
    addSettlers(20);
    run(5);
    BOOST_TEST(costs().GetWage() < highWage);
}

BOOST_FIXTURE_TEST_CASE(ABuildingStopsAfterTenMinutesOfLoss, CostsFixture)
{
    // T109, Regel 9: Niemand will Toys. Sie sind fast nichts wert, die Arbeit daran kostet trotzdem
    addSettlers(20);
    const auto& carver = static_cast<const nobUsual&>(place(CARVER, Position(-6, 0)));
    const civ::WareDistribution& distribution = player().GetWareDistribution();
    const auto updateFor = [&](const unsigned rounds) {
        for(unsigned i = 0; i < rounds; ++i)
            civ::updateDistribution(world, 0);
    };
    // In der Anlaufzeit zählt kein Verlust
    updateFor(civ::LOSS_ROUNDS);
    BOOST_TEST(!carver.IsPausedByDistribution());
    // Sie beginnt, wenn der Arbeiter da ist
    RTTR_SKIP_GFS((civ::START_UP_MINUTES + 1u) * 1200u);
    updateFor(civ::LOSS_ROUNDS - 1u);
    BOOST_TEST(!carver.IsPausedByDistribution());
    BOOST_TEST((distribution.GetState(TOYS) == civ::WareDistState::Valued));
    updateFor(1);
    BOOST_TEST(carver.IsPausedByDistribution());
    BOOST_TEST((distribution.GetState(TOYS) == civ::WareDistState::MakesLoss));
    // Nach dem Laden gilt dasselbe
    SerializedGameData sgd;
    worths().Serialize(sgd);
    civ::WareValues loaded;
    loaded.Deserialize(sgd);
    BOOST_TEST(loaded.IsMakingLoss(world.GetDistributionData().graph.GetRecipesOf(CARVER).front()));
    // Werden Toys gebraucht, arbeitet er sofort weiter, denn jetzt bezahlt jemand, was sie kosten
    planToys(40);
    updateFor(civ::SCARCITY_SAMPLES);
    BOOST_TEST(!carver.IsPausedByDistribution());
    BOOST_TEST((distribution.GetState(TOYS) == civ::WareDistState::Valued));
    // Bestellt der Spieler Toys, arbeitet er auch mit Verlust
    planToys(0);
    updateFor(civ::LOSS_ROUNDS + civ::SCARCITY_SAMPLES);
    BOOST_TEST(carver.IsPausedByDistribution());
    this->ChangeWareOrders(TOYS, 1);
    BOOST_TEST(!carver.IsPausedByDistribution());
}

BOOST_FIXTURE_TEST_CASE(NobodyPaysMoreThanForTheCheapestSubstitute, CostsFixture)
{
    // T119, Regel 6 (Nutzer 2026-12-31): Ein Abnehmer nimmt Toys oder Dolls. An einer Doll arbeitet der Potter 5-mal so
    // lange. Der Abnehmer bezahlt für beide nur, was Toys kosten, also macht der Potter Verlust
    addSettlers(20);
    const auto& carver = static_cast<const nobUsual&>(place(CARVER, Position(-6, 0)));
    const auto& potter = static_cast<const nobUsual&>(place(POTTER, Position(6, 0)));
    const auto plan = [&](const unsigned amount) {
        std::vector<civ::PlannedDemand> planned(1);
        planned[0].wares = {TOYS, DOLLS};
        planned[0].amount = static_cast<uint16_t>(amount);
        this->SetPlannedDemand(planned);
    };
    const auto updateFor = [&](const unsigned rounds) {
        for(unsigned i = 0; i < rounds; ++i)
            civ::updateDistribution(world, 0);
    };
    RTTR_SKIP_GFS((civ::START_UP_MINUTES + 2u) * 1200u);
    // So viele, dass Toys etwas knapp sind
    const auto getSupply = [&]() {
        return hq().GetNumRealWares(TOYS) + hq().GetNumRealWares(DOLLS)
               + player().GetEconomyStatistics().GetProduced(TOYS, 10, em.GetCurrentGF()) * 2u;
    };
    plan(getSupply() + 12u);
    updateFor(civ::LOSS_ROUNDS + civ::SCARCITY_SAMPLES);
    const unsigned scarcity = worths().GetScarcity(DOLLS);
    BOOST_TEST_REQUIRE(scarcity >= civ::SCARCITY_UNIT);
    BOOST_TEST_REQUIRE(scarcity < 3u * civ::SCARCITY_UNIT);
    BOOST_TEST_REQUIRE(worths().GetWorth(DOLLS) > 3 * worths().GetWorth(TOYS));
    BOOST_TEST(worths().GetUseWorth(DOLLS) == worths().GetWorth(TOYS));
    BOOST_TEST(worths().GetUseWorth(TOYS) == worths().GetWorth(TOYS));
    BOOST_TEST(!carver.IsPausedByDistribution());
    BOOST_TEST(potter.IsPausedByDistribution());
    BOOST_TEST((player().GetWareDistribution().GetState(DOLLS) == civ::WareDistState::MakesLoss));
    // Fehlt viel mehr, steigt der Preis für beide, bis sich auch Dolls lohnen
    plan(2000);
    updateFor(civ::SCARCITY_SAMPLES);
    BOOST_TEST(worths().GetScarcity(DOLLS) == civ::MAX_SCARCITY);
    BOOST_TEST(!potter.IsPausedByDistribution());
}

BOOST_FIXTURE_TEST_CASE(CountsBuiltBuildingsAndPorters, CostsFixture)
{
    // Woraus der Bedarf an Bauplätzen und die Kosten der Wege entstehen
    GamePlayer& owner = player();
    const EconomyStatistics& stats = owner.GetEconomyStatistics();
    const unsigned gf = em.GetCurrentGF();
    BOOST_TEST(stats.GetBuilt(HUT, civ::BALANCE_MINUTES, gf) == 0u);
    owner.CountBuilt(HUT);
    owner.CountBuilt(HUT);
    const unsigned porterGFs = stats.GetPorterGFs(civ::BALANCE_MINUTES, gf);
    owner.CountPorterGFs(700);
    BOOST_TEST(stats.GetBuilt(HUT, civ::BALANCE_MINUTES, gf) == 2u);
    BOOST_TEST(stats.GetBuilt(CARVER, civ::BALANCE_MINUTES, gf) == 0u);
    BOOST_TEST(stats.GetPorterGFs(civ::BALANCE_MINUTES, gf) == porterGFs + 700u);
}

BOOST_AUTO_TEST_SUITE_END()

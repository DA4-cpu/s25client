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
/// Der Baker macht aus nichts Bread, der Carver Toys. Jeder Siedler isst in 10 Minuten 0,2 Bread. Im Hut wohnen 8
const char* const testLua = R"(
rttr:SetWare{ Bread = { kind = { "Food" } } }
rttr:AddWare{ name = "Toys", title = "Toys", look = "Stones", transport = "Stones" }
rttr:AddEffect{ name = "popgrowth", title = "Growth", kind = "population" }
rttr:AddNeed{ name = "Food", wares = { "Food" }, amount = 0.2, weight = 1, priceRise = 2.5, deathText = "died of hunger",
    effects = { popgrowth = { fulfilment = { [0] = 0.75, [50] = 1, [100] = 1.01 } } } }
rttr:AddEstate{ name = "Folk", rank = "lower", needs = { "Food" }, jobs = "all" }
rttr:SetPopulation{ urgency = 3, workMinutes = 10, restTime = 60, maxErrands = 3, fetchDistance = 40,
    homeMinutes = 5, drinkTime = 5, start = { verylow = 30, low = 40, normal = 50, alot = 70 } }
rttr:SetBuilding{ name = "Headquarters", porters = 0, dwelling = { estate = "Folk" } }
rttr:AddWorkshop{ name = "Baker", title = "Baker", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "BakerWorker", look = "Carpenter" }, porters = 0, outputs = { "Bread" }, workTime = 600 }
rttr:AddWorkshop{ name = "Carver", title = "Carver", size = "small", cost = { Boards = 1 }, look = "Sawmill",
    worker = { title = "CarverWorker", look = "Carpenter" }, porters = 0, outputs = { "Toys" }, workTime = 600 }
rttr:AddWorkshop{ name = "Hut", title = "Hut", size = "small", cost = { Boards = 2 }, look = "Woodcutter",
    dwelling = { beds = 8, estate = "Folk" } }
)";

const GoodType TOYS = getCustomGood(0);
const BuildingType CARVER = getCustomBuilding(1), HUT = getCustomBuilding(2);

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
    // In 10 Minuten 0,2 Bread, also je Minute ein Fünfzigstel davon
    BOOST_TEST(std::abs(costs().GetGoodsPerSettler() - worths().GetBase(GoodType::Bread) / 50) <= 2);
    // Ein Bett kostet seinen Teil des Huts, je Minute den Ertrag, den jedes Gebäude bringen muss
    BOOST_TEST(costs().GetLivingCosts() > costs().GetGoodsPerSettler());
    BOOST_TEST(
      std::abs(costs().GetLivingCosts() - costs().GetGoodsPerSettler() - costs().GetYieldOf(worths().GetBed().base))
      <= 2);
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
    // 4 Carver, aber nur 2 Siedler, und die Toys werden gebraucht
    addSettlers(2);
    for(const Position offset : {Position(-6, 0), Position(6, 0), Position(-6, 6), Position(6, 6)})
        place(CARVER, offset);
    planToys(200);
    civ::updateDistribution(world, 0);
    const civ::Worth firstWage = costs().GetWage();
    const int64_t firstYield = costs().GetYield();
    BOOST_TEST(std::abs(firstWage - costs().GetLivingCosts()) <= 2);
    // Der Lohn steigt nach und nach, sobald gemessen ist, was die Arbeit einbringt
    run(5);
    const civ::Worth middleWage = costs().GetWage();
    BOOST_TEST(middleWage > 2 * costs().GetLivingCosts());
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
    // In der ersten Rechnung rechnet er zweimal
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
    // Werden Toys gebraucht, arbeitet er sofort weiter, denn sonst stellt sie niemand her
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

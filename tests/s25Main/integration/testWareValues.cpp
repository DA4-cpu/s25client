// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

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
#include "civ/EconomyForecast.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareValues.h"
#include "factories/BuildingFactory.h"
#include "worldFixtures/WorldWithGCExecution.h"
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
/// 600 GFs (eine halbe Minute). Ash (Ware 2) ist nur Nebenprodukt des Makers. FoodA und FoodB (Waren
/// 3 und 4) isst der Eater, eins davon je Schritt, und macht Meals (Ware 5). Locked (Ware 6) macht eine Werkstatt, die
/// erst die Technologie „tech“ freischaltet, aus Part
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
    ByproductDesc ash;
    ash.building = "Maker";
    ash.ware = {"Ash"};
    ash.amount = 100;
    desc.byproducts.push_back(ash);
    TechnologyDesc tech;
    tech.name = "tech";
    tech.title = "Tech";
    tech.unlockedBuildings = {"LockedShop"};
    desc.technologies.add(tech);
    return desc;
}

const GoodType RAW = getCustomGood(0), PART = getCustomGood(1), ASH = getCustomGood(2), FOOD_A = getCustomGood(3),
               FOOD_B = getCustomGood(4), LOCKED = getCustomGood(6);
const BuildingType MAKER = getCustomBuilding(1), COOK_A = getCustomBuilding(2), EATER = getCustomBuilding(4);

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

BOOST_FIXTURE_TEST_CASE(BaseIsTheWorkInTheWare, WareValuesFixture)
{
    BOOST_TEST(!worths().IsComputed());
    update();
    BOOST_TEST(worths().IsComputed());
    // Raw: 1 Arbeitsminute. Part: 2 Raw und eine halbe Minute eigene Arbeit (die Prognose rechnet die Schritte je
    // Minute in Hundertsteln, deshalb kleine Rundungen)
    BOOST_TEST(worths().GetBase(RAW) == 1000);
    BOOST_TEST(worths().GetBase(PART) == 2500);
    // Eine Ware, die es nur als Nebenprodukt gibt, entsteht ohne eigene Arbeit
    BOOST_TEST(worths().GetBase(ASH) == 0);
    // Auch was noch niemand herstellt oder herstellen darf, hat einen Wert (E3)
    BOOST_TEST(worths().GetBase(LOCKED) == 3500);
    BOOST_TEST(worths().GetWorth(LOCKED) > 0);
    BOOST_TEST(!worths().IsObtainable(LOCKED));
    BOOST_TEST(worths().IsObtainable(PART));
    // Ein Abnehmer, der jede von beiden nimmt: die billigste, die der Spieler bekommen kann
    BOOST_TEST(worths().GetGroupBase({RAW, PART}) == 1000);
    BOOST_TEST(worths().GetGroupBase({PART, LOCKED}) == 2500);
    BOOST_TEST(worths().GetGroupBase({LOCKED}) == 3500);
    // Baukosten: Menge × Wert
    BOOST_TEST(worths().GetCostWorth(MAKER) == 2 * worths().GetWorth(GoodType::Boards));
}

BOOST_FIXTURE_TEST_CASE(ScarcityFollowsTheDemand, WareValuesFixture)
{
    // Ohne Bedarf fast nichts wert, aber nicht 0
    hq().AddToInventory(GoodCounts::make(PART, 20), true);
    update();
    BOOST_TEST(worths().GetScarcity(PART) == civ::MIN_SCARCITY);
    BOOST_TEST(worths().GetWorth(PART) == 250);
    // Die KI verplant 40 Part, 20 sind da und niemand stellt welche her: Bedarf ÷ Angebot = 2
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = {PART};
    planned[0].amount = 40;
    this->SetPlannedDemand(planned);
    update();
    BOOST_TEST(worths().GetScarcity(PART) == 2u * civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetWorth(PART) == 5000);
    // Eine Gruppe, die ein Abnehmer genau so anfragt: Jede ihrer Waren ist so knapp wie die Gruppe
    planned[0].wares = {FOOD_A, FOOD_B};
    planned[0].amount = 30;
    this->SetPlannedDemand(planned);
    hq().AddToInventory(GoodCounts::make(FOOD_A, 10), true);
    update();
    BOOST_TEST(worths().GetScarcity(FOOD_A) == 3u * civ::SCARCITY_UNIT);
    BOOST_TEST(worths().GetScarcity(FOOD_B) == 3u * civ::SCARCITY_UNIT);
}

BOOST_FIXTURE_TEST_CASE(ByproductsHaveABuilding, WareValuesFixture)
{
    // E5: Ash entsteht nur als Nebenprodukt des Makers. Steht er, wird Ash hergestellt (vorher „kein Gebäude“)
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
    }
    BOOST_TEST(loaded.GetFreePlaces(civ::PlaceSize::Small) == worths().GetFreePlaces(civ::PlaceSize::Small));
    BOOST_TEST(loaded.GetPlace(civ::PlaceSize::Large).GetWorth()
               == worths().GetPlace(civ::PlaceSize::Large).GetWorth());
    BOOST_TEST(loaded.GetSoldier().GetWorth() == worths().GetSoldier().GetWorth());
}

BOOST_AUTO_TEST_SUITE_END()

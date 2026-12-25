// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrForeachPt.h"
#include "addons/const_addons.h"
#include "ai/AIPlayer.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/civ/EconomyPlanner.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "helpers/containerUtils.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/Inventory.h"
#include "gameData/BuildingProperties.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <functional>
#include <memory>
#include <vector>

// F-124 „Kein Bauplatz an der Grenze": Die KI findet jeden erlaubten Platz für ein Militärgebäude, der neues Land
// bringt und sich an das Straßennetz anschließen lässt (EconomyPlanner::SearchMilitaryPlace, SearchAllMilitaryPlaces)
BOOST_AUTO_TEST_SUITE(MilitaryPlacesSuite)

namespace {

/// Das Hauptquartier (Radius 10) und 9 Knoten östlich davon eine besetzte Festung (Radius 16), durch eine Straße
/// verbunden. Das Land reicht 25 Knoten nach Osten. Auf allen freien Knoten stehen Bäume, außer dort, wo der Test es
/// will
struct MilitaryPlacesFixture : public WorldWithGCExecution<1, 96, 96>
{
    std::unique_ptr<AIPlayer> ai;
    const MapPoint fortressPos;

    MilitaryPlacesFixture() : fortressPos(at(9, 0))
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(WorldDescription{}));
        civ::startGame(world);
        hq().AddToInventory(GoodCounts::make(GoodType::Boards, 60), true);
        hq().AddToInventory(GoodCounts::make(GoodType::Stones, 60), true);
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 30), true);
        hq().AddToInventory(PeopleCounts::make(Job::Builder, 5), true);
        hq().AddToInventory(PeopleCounts::make(Job::Private, 20), true);

        auto* fortress = dynamic_cast<nobMilitary*>(
          BuildingFactory::CreateBuilding(world, BuildingType::Fortress, fortressPos, curPlayer, Nation::Romans));
        BOOST_TEST_REQUIRE(fortress);
        auto& soldier = world.AddFigure(
          fortressPos, std::make_unique<nofPassiveSoldier>(fortressPos, curPlayer, fortress, fortress, 0));
        world.GetPlayer(curPlayer).IncreaseInventoryJob(Job::Private, 1);
        soldier.WalkToGoal();
        BOOST_TEST_REQUIRE(world.GetNode(at(24, 0)).owner == curPlayer + 1u);
        this->BuildRoad(world.GetNeighbour(hqPos, Direction::SouthEast), false,
                        std::vector<Direction>(9, Direction::East));
        BOOST_TEST_REQUIRE(fortress->GetFlag()->GetRoute(Direction::West));
    }

    MapPoint at(int x, int y) const { return world.MakeMapPoint(Position(hqPos) + Position(x, y)); }
    nobBaseWarehouse& hq() { return *world.GetPlayer(curPlayer).GetHQ(); }

    /// Bäume auf alle freien Knoten des eigenen Landes, für die `isFree` nicht gilt. Bäume verhindern Gebäude und
    /// Straßen, zu Fuß kommt man hindurch
    void plantTrees(const std::function<bool(MapPoint)>& isFree)
    {
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != curPlayer + 1u || world.GetNode(pt).obj || world.IsOnRoad(pt) || isFree(pt))
                continue;
            world.SetNO(pt, new noTree(pt, 0, 3));
        }
        recalcBQ();
    }
    void removeTree(const MapPoint pt)
    {
        BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(pt));
        world.DestroyNO(pt);
        recalcBQ();
    }
    void recalcBQ()
    {
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
            world.RecalcBQ(pt);
    }
    /// Freier Streifen (3 Knoten hoch) von der Fahne der Festung nach Osten, von `from` bis `to` Knoten östlich des HQ
    bool isInStrip(const MapPoint pt, int from, int to) const
    {
        for(int y = 0; y <= 2; ++y)
        {
            for(int x = from; x <= to; ++x)
            {
                if(pt == at(x, y))
                    return true;
            }
        }
        return false;
    }

    AIJH::AIPlayerJH& aijh() { return static_cast<AIJH::AIPlayerJH&>(*ai); }
    civai::EconomyPlanner& planner() { return *aijh().GetEconomyPlanner(); }
    void executeCommands()
    {
        for(gc::GameCommandPtr& gc : ai->FetchGameCommands())
            gc->Execute(world, curPlayer);
    }
    void startAI()
    {
        world.InitAfterLoad();
        ai = AIFactory::Create(AI::Info(AI::Type::Default, AI::Level::Hard), curPlayer, world);
        for(unsigned gf = 0; gf < 15; gf++)
        {
            em.ExecuteNextGF();
            ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
        }
        BOOST_TEST_REQUIRE(aijh().GetEconomyPlanner());
        executeCommands();
    }
    void step()
    {
        planner().Step();
        executeCommands();
    }
    /// Militärbaustelle, nullptr wenn es keine gibt
    const noBuildingSite* findMilitarySite()
    {
        for(const noBuildingSite* site : world.GetPlayer(curPlayer).GetBuildingRegister().GetBuildingSites())
        {
            if(BuildingProperties::IsMilitary(site->GetBuildingType()))
                return site;
        }
        return nullptr;
    }
    /// Der Auftrag für die Ausdehnung hat keinen Bauplatz
    bool isExpansionWithoutPlace()
    {
        for(const civai::Order* order : planner().GetList())
        {
            if(order->cause == civai::OrderCause::Territory && order->territory == civai::TerritoryNeed::Expansion)
                return order->state == civai::OrderState::Blocked
                       && order->reason.find("kein Bauplatz an der Grenze") == 0u;
        }
        return false;
    }
};

} // namespace

BOOST_FIXTURE_TEST_CASE(PlaceFarFromTheBestRegions, MilitaryPlacesFixture)
{
    // Die besten Regionen liegen rund um das HQ, dort stehen nur Bäume. Der einzige Bauplatz liegt ganz im Osten.
    // Früher suchte die KI nur zu den 4 besten Regionen und meldete dann für immer „kein Bauplatz an der Grenze"
    const auto isFree = [&](const MapPoint pt) { return isInStrip(pt, 10, 25); };
    plantTrees(isFree);
    startAI();
    step();
    BOOST_TEST_INFO(planner().GetReport());
    const noBuildingSite* site = findMilitarySite();
    BOOST_TEST_REQUIRE(site);
    BOOST_TEST(isFree(site->GetPos()));
    BOOST_TEST(world.CalcDistance(site->GetPos(), fortressPos) > 4u);

    // Die nächste Fahne gehört der Festung, eine andere erreicht der Streifen nicht: Dort wird die Straße
    // angeschlossen. Früher schloss die KI nie an der Fahne eines Militärgebäudes an und riss die Baustelle wieder ab
    const MapPoint sitePos = site->GetPos();
    for(unsigned gf = 0; gf < 200; gf++)
    {
        em.ExecuteNextGF();
        ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
        if(gf % 5 == 4)
            executeCommands();
    }
    site = world.GetSpecObj<noBuildingSite>(sitePos);
    BOOST_TEST_REQUIRE(site);
    BOOST_TEST(site->IsConnected());
}

BOOST_FIXTURE_TEST_CASE(FreedPlaceIsFoundWithoutNewLand, MilitaryPlacesFixture)
{
    // Überall Bäume bis auf den Weg zur Festung: kein Bauplatz. Dann werden im Osten Bäume gefällt. Land und Gebäude
    // bleiben gleich, die KI sucht trotzdem nach MILITARY_RETRY_GFS wieder
    plantTrees([&](const MapPoint pt) { return isInStrip(pt, 10, 13); });
    startAI();
    step();
    BOOST_TEST_INFO(planner().GetReport());
    BOOST_TEST(!findMilitarySite());
    BOOST_TEST_REQUIRE(isExpansionWithoutPlace());
    for(int y = 0; y <= 2; ++y)
    {
        for(int x = 14; x <= 23; ++x)
            removeTree(at(x, y));
    }
    // Nicht in jedem Schritt: Die Suche kostet Rechenzeit
    step();
    BOOST_TEST(!findMilitarySite());
    for(unsigned gf = 0; gf < civai::EconomyPlanner::MILITARY_RETRY_GFS; gf++)
        em.ExecuteNextGF();
    step();
    BOOST_TEST_INFO(planner().GetReport());
    BOOST_TEST(findMilitarySite());
}

BOOST_FIXTURE_TEST_CASE(NoSiteWithoutRoadConnection, MilitaryPlacesFixture)
{
    // Der Bauplatz im Osten ist erlaubt, aber Bäume trennen ihn von allen Straßen: Die KI setzt dort keine Baustelle
    plantTrees([&](const MapPoint pt) { return isInStrip(pt, 17, 23); });
    startAI();
    const MapPoint place = at(20, 1);
    BOOST_TEST_REQUIRE((world.GetBQ(place, curPlayer) >= BuildingQuality::Hut));
    BOOST_TEST_REQUIRE(!world.IsMilitaryBuildingNearNode(place, curPlayer));
    BOOST_TEST(!aijh().GetConstruction().CanConnectBuilding(place));
    // Je Schritt wird nur eine begrenzte Zahl von Plätzen auf ihren Anschluss geprüft
    for(unsigned i = 0; i < 5; i++)
        step();
    BOOST_TEST_INFO(planner().GetReport());
    BOOST_TEST(!findMilitarySite());
    BOOST_TEST(isExpansionWithoutPlace());

    // Ein Weg wird frei: Anschluss an der Fahne der Festung
    for(int y = 0; y <= 2; ++y)
    {
        for(int x = 10; x <= 16; ++x)
        {
            if(world.GetSpecObj<noTree>(at(x, y)))
                removeTree(at(x, y));
        }
    }
    BOOST_TEST(aijh().GetConstruction().CanConnectBuilding(place));
}

BOOST_FIXTURE_TEST_CASE(BiggerBuildingWhereASmallOneBringsNoLand, MilitaryPlacesFixture)
{
    // Der einzige Bauplatz liegt 5 Knoten östlich der Festung, 11 vor der Grenze: Eine Baracke (Radius 10) brächte dort
    // kein Land. Ein Gebäude mit größerem Radius schon
    plantTrees([&](const MapPoint pt) { return isInStrip(pt, 10, 12) || world.CalcDistance(pt, at(14, 0)) <= 2; });
    startAI();
    BOOST_TEST_REQUIRE((world.GetBQ(at(14, 0), curPlayer) >= BuildingQuality::House));
    step();
    BOOST_TEST_INFO(planner().GetReport());
    const noBuildingSite* site = findMilitarySite();
    BOOST_TEST_REQUIRE(site);
    BOOST_TEST(civ::getActiveContent().GetMilitaryValues(site->GetBuildingType()).radius >= 12u);
}

BOOST_FIXTURE_TEST_CASE(PlacesNearAMilitaryBuildingAreSkipped, MilitaryPlacesFixture)
{
    // Eine Militärbaustelle an der Grenze im Osten. Um sie herum liegen viele freie Knoten mit viel Grenzland, dort ist
    // kein zweites Militärgebäude erlaubt. Etwas weiter weg, mit weniger Grenzland, schon. Früher gab die Suche nach 8
    // Plätzen auf
    const MapPoint sitePos = at(22, 0);
    const MapPoint otherPlace = at(18, 6);
    const std::vector<MapPoint> wayToOtherPlace{at(18, 3), at(19, 3), at(18, 4), at(19, 4), at(18, 5), at(19, 5)};
    plantTrees([&](const MapPoint pt) {
        return world.CalcDistance(pt, sitePos) <= 4 || world.CalcDistance(pt, otherPlace) <= 1 || isInStrip(pt, 10, 22)
               || helpers::contains(wayToOtherPlace, pt);
    });
    world.SetBuildingSite(BuildingType::Barracks, sitePos, curPlayer);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(sitePos));
    startAI();
    aijh().UpdateNodesAround(sitePos, 15);
    const MapPoint result = aijh().FindPositionForBuildingAround(BuildingType::Barracks, sitePos);
    BOOST_TEST_REQUIRE(result.isValid());
    BOOST_TEST(!world.IsMilitaryBuildingNearNode(result, curPlayer));
}

BOOST_FIXTURE_TEST_CASE(ForestAtTheBorderIsCleared, MilitaryPlacesFixture)
{
    // F-205: Dichter Wald an der Grenze versperrt jeden Platz für ein Militärgebäude, und Holz wird nicht gebraucht
    // (die Säge ist gesperrt). Rodende Holzfäller fällen ihn, danach findet die KI einen Platz und wächst weiter
    world.GetPlayer(curPlayer).DisableBuilding(BuildingType::Sawmill);
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 10), true);
    plantTrees([&](const MapPoint pt) { return isInStrip(pt, 10, 13); });
    startAI();
    step();
    BOOST_TEST_INFO(planner().GetReport());
    BOOST_TEST_REQUIRE(!findMilitarySite());
    BOOST_TEST_REQUIRE(isExpansionWithoutPlace());
    bool hasClearing = false;
    for(unsigned gf = 0; gf < 40000 && !findMilitarySite(); gf++)
    {
        em.ExecuteNextGF();
        ai->RunGF(em.GetCurrentGF(), gf % 5 == 0);
        if(gf % 5 == 4)
            executeCommands();
        hasClearing |= !world.GetPlayer(curPlayer).GetClearingWoodcutters().empty();
    }
    BOOST_TEST_INFO(planner().GetReport());
    BOOST_TEST(hasClearing);
    BOOST_TEST(findMilitarySite());
}

BOOST_AUTO_TEST_SUITE_END()

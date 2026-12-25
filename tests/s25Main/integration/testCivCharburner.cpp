// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "addons/const_addons.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/BuildingFactory.h"
#include "figures/nofCharburner.h"
#include "helpers/EnumRange.h"
#include "notifications/BuildingNote.h"
#include "notifications/NotificationManager.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostManager.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noCharburnerPile.h"
#include "nodeObjs/noTree.h"
#include "gameData/WorldDescription.h"
#include <boost/test/unit_test.hpp>
#include <memory>

// Köhler im Zivilisationsmodus: Ohne Platz für einen Meiler meldet er es (F-209 „Platz für Meiler“)
BOOST_AUTO_TEST_SUITE(CivCharburnerSuite)

namespace {
struct CharburnerFixture : public WorldWithGCExecution1P
{
    MapPoint pos;
    unsigned numNotes = 0;
    Subscription subscription;

    explicit CharburnerFixture(const bool civMode = true)
    {
        ggs.setSelection(AddonId::CHARBURNER, 1);
        ggs.setSelection(AddonId::CIVILIZATION, civMode ? 1 : 0);
        world.SetTechTree(std::make_unique<civ::TechTree>(WorldDescription()));
        if(civMode)
            civ::startGame(world);
        world.GetPostMgr().AddPostBox(curPlayer);
        subscription = world.GetNotifications().subscribe<BuildingNote>([this](const BuildingNote& note) {
            if(note.type == BuildingNote::NoRessources && note.bld == BuildingType::Charburner)
                ++numNotes;
        });
        nobBaseWarehouse& hq = *world.GetPlayer(curPlayer).GetHQ();
        hq.AddToInventory(PeopleCounts::make(Job::Helper, 10), true);
        hq.AddToInventory(PeopleCounts::make(Job::CharBurner, 1), true);
        pos = world.MakeMapPoint(hqPos + Position(4, 4));
        BuildingFactory::CreateBuilding(world, BuildingType::Charburner, pos, curPlayer, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
    }
    void addWares()
    {
        nobBaseWarehouse& hq = *world.GetPlayer(curPlayer).GetHQ();
        hq.AddToInventory(GoodCounts::make(GoodType::Wood, 40), true);
        hq.AddToInventory(GoodCounts::make(GoodType::Grain, 40), true);
    }
    /// Bäume auf jeden Platz für einen Meiler im Umkreis, bis auf `numFree` davon
    void blockPiles(unsigned numFree)
    {
        for(const MapPoint pt : world.GetPointsInRadius(pos, nofFarmhand::GetWorkRadius(BuildingType::Charburner)))
        {
            if(!nofCharburner::CanPlacePileAt(world, pt))
                continue;
            if(numFree > 0)
            {
                // Seine Nachbarn bleiben frei
                --numFree;
                free = pt;
                continue;
            }
            if(free.isValid() && world.CalcDistance(pt, free) <= 1u)
                continue;
            world.SetNO(pt, new noTree(pt, 0, 3), true);
        }
    }
    MapPoint free = MapPoint::Invalid();

    unsigned countPiles()
    {
        unsigned result = 0;
        for(const MapPoint pt : world.GetPointsInRadius(pos, 3))
            result += world.GetNO(pt)->GetGOT() == GO_Type::Charburnerpile ? 1u : 0u;
        return result;
    }
    unsigned countMessages()
    {
        const PostBox& box = *world.GetPostMgr().GetPostBox(curPlayer);
        unsigned result = 0;
        for(unsigned i = 0; i < box.GetNumMsgs(); i++)
            result += box.GetMsg(i)->GetText().find("charcoal pile") != std::string::npos ? 1u : 0u;
        return result;
    }
};
struct CharburnerFixtureWithoutCiv : public CharburnerFixture
{
    CharburnerFixtureWithoutCiv() : CharburnerFixture(false) {}
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ReportsNoSpaceForAPile, CharburnerFixture)
{
    // Jeder Platz im Umkreis ist belegt. Ohne Eingänge meldet er nichts, mit Eingängen einmal
    blockPiles(0);
    RTTR_SKIP_GFS(4000);
    BOOST_TEST(countMessages() == 0u);
    addWares();
    RTTR_EXEC_TILL(5000, countMessages() > 0u);
    BOOST_TEST(numNotes == 1u);
    RTTR_SKIP_GFS(5000);
    BOOST_TEST(countMessages() == 1u);
    BOOST_TEST(numNotes == 1u);
    BOOST_TEST(countPiles() == 0u);
}

BOOST_FIXTURE_TEST_CASE(NoReportWhileAPileSmolders, CharburnerFixture)
{
    // Platz für genau einen Meiler: Während er schwelt, wartet der Köhler. Das ist keine Meldung wert
    addWares();
    blockPiles(1);
    RTTR_EXEC_TILL(5000, countPiles() == 1u);
    const auto isSmoldering = [&] {
        const auto* pile = world.GetSpecObj<noCharburnerPile>(free);
        return pile && pile->GetState() == noCharburnerPile::State::Smoldering;
    };
    RTTR_EXEC_TILL(30000, isSmoldering());
    RTTR_SKIP_GFS(2000);
    BOOST_TEST_REQUIRE(isSmoldering());
    BOOST_TEST(world.GetSpecObj<nobUsual>(pos)->WaresAvailable());
    BOOST_TEST(countMessages() == 0u);
    BOOST_TEST(numNotes == 0u);
}

BOOST_FIXTURE_TEST_CASE(NoReportWithoutCivMode, CharburnerFixtureWithoutCiv)
{
    // Das Original meldet nichts
    addWares();
    blockPiles(0);
    RTTR_SKIP_GFS(8000);
    BOOST_TEST(countMessages() == 0u);
    BOOST_TEST(numNotes == 0u);
}

BOOST_AUTO_TEST_SUITE_END()

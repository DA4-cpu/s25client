// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "ai/AIInterface.h"
#include "ai/civ/EconomyGraph.h"
#include "ai/civ/MapProfile.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/NodeInfo.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCharburner.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "notifications/NodeNote.h"
#include "notifications/NotificationManager.h"
#include "notifications/Subscription.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "worldFixtures/terrainHelpers.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>

// Zivilisationsmodus: nachwachsende Vorkommen (regrow in rttr:AddMapObject) und Fischgründe (rttr:SetFishGrounds), T11
BOOST_AUTO_TEST_SUITE(CivRegrowSuite)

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

/// Schilf wächst nach (1 Ware in 100 Sekunden = 2000 GF), Lehm nicht. Der Schilfschneider sammelt wildes Schilf, die
/// Plantage pflanzt und erntet es ohne Eingänge
const std::string regrowLua = R"(
rttr:AddWare{ name = "Reed", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Loam", look = "Stones", transport = "Stones" }
rttr:AddMapObject{ name = "ReedDeposit", title = "Reed", sizes = 3, look = "Granite1", growTime = 100, plantSize = 2,
    regrow = 100 }
rttr:AddMapObject{ name = "LoamDeposit", title = "Loam", sizes = 2, look = "Granite1" }
rttr:AddWorkshop{ name = "ReedCutter", size = "small", cost = { Boards = 2 }, look = "Woodcutter",
    worker = { title = "ReedCutter", look = "Woodcutter" }, collect = { object = "ReedDeposit", radius = 6 },
    outputs = { "Reed" }, workTime = 20, waitTime = 20 }
rttr:AddWorkshop{ name = "ReedFarm", size = "small", cost = { Boards = 2 }, look = "Farm",
    worker = { title = "ReedFarmer", look = "Farmer" }, plant = { object = "ReedDeposit", radius = 3 },
    outputs = { "Reed" }, workTime = 20, waitTime = 20 }
rttr:AddWorkshop{ name = "LoamPit", size = "small", cost = { Boards = 2 }, look = "Quarry",
    worker = { title = "LoamDigger", look = "Planer" }, collect = { object = "LoamDeposit", radius = 6 },
    outputs = { "Loam" }, workTime = 20, waitTime = 20 }
rttr:SetFishGrounds{ regrow = 25 }
)";
constexpr unsigned REED = 0, LOAM = 1;
constexpr unsigned REGROW_GFS = 2000, FISH_REGROW_GFS = 500;
const GoodType REED_WARE = GoodType::Custom0;
const GoodType LOAM_WARE = getCustomGood(1);
const BuildingType REED_CUTTER = getCustomBuilding(0);
const BuildingType REED_FARM = getCustomBuilding(1);
const BuildingType LOAM_PIT = getCustomBuilding(2);
} // namespace

BOOST_AUTO_TEST_CASE(RegrowFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(regrowLua, desc));
    BOOST_TEST(desc.mapObjects[REED].regrow == 100u);
    BOOST_TEST(desc.mapObjects[LOAM].regrow == 0u);
    BOOST_TEST_REQUIRE(desc.fishGrounds.has_value());
    BOOST_TEST(desc.fishGrounds->regrow == 25u);
    const civ::TechTree techTree(desc);
    BOOST_TEST(techTree.GetContent().GetMapObject(REED)->regrowGFs == REGROW_GFS);
    BOOST_TEST(techTree.GetContent().GetMapObject(LOAM)->regrowGFs == 0u);
    BOOST_TEST(techTree.GetContent().GetFishRegrowGFs() == FISH_REGROW_GFS);
    // Ohne rttr:SetFishGrounds wachsen keine Fische nach
    BOOST_TEST(civ::TechTree(WorldDescription()).GetContent().GetFishRegrowGFs() == 0u);

    const std::string obj = R"(rttr:AddMapObject{ name = "ReedDeposit", sizes = 2, look = "Granite1", )";
    for(const std::string& invalid : {
          obj + "regrow = 0 }",                            // zu kurz
          obj + "regrow = 3601 }",                         // zu lang
          obj + "guest = true, refill = 10, regrow = 5 }", // Gäste haben refill
          std::string("rttr:SetFishGrounds{ }"),
          std::string("rttr:SetFishGrounds{ regrow = 0 }"),
          std::string("rttr:SetFishGrounds{ regrow = 3601 }"),
          std::string("rttr:SetFishGrounds{ regrow = 25 }\nrttr:SetFishGrounds{ regrow = 25 }"),
        })
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
}

namespace {
struct RegrowWorldFixture : public WorldWithGCExecution<1, 32, 32>
{
    WorldDescription desc;
    RegrowWorldFixture()
    {
        BOOST_TEST_REQUIRE(loadLua(regrowLua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        // Ohne die Regeln aus world/mapgen.lua: Schilf wächst auf jedem Land
        world.GetDescriptionWriteable().mapGen.resources.clear();
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    MapPoint placeConnectedBuilding(BuildingType bld, Position offset)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
    /// Natürliches Vorkommen mit so vielen Waren
    noDeposit& placeDeposit(MapPoint pt, unsigned objIdx, unsigned amount)
    {
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noDeposit(pt, objIdx, amount - 1u));
        world.RecalcBQAroundPoint(pt);
        return *world.GetSpecObj<noDeposit>(pt);
    }
    /// Leeres Schilf, das mit einer Ware begonnen hat
    noDeposit& placeEmptyReed(MapPoint pt)
    {
        noDeposit& result = placeDeposit(pt, REED, 1);
        result.Collect();
        BOOST_TEST_REQUIRE(result.IsEmpty());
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
    std::string describe(const MapPoint pt, const std::string& start)
    {
        for(const std::string& line : civ::describeNode(world, pt))
        {
            if(line.compare(0, start.size(), start) == 0)
                return line;
        }
        return "";
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(DepositGetsEmptyAndRegrows, RegrowWorldFixture)
{
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint nbPt = world.GetNeighbour(pt, Direction::East);
    const BuildingQuality freeBQ = world.GetBQ(pt, 0);
    const BuildingQuality freeNbBQ = world.GetBQ(nbPt, 0);
    BOOST_TEST_REQUIRE((freeBQ >= BuildingQuality::Hut));
    noDeposit& reed = placeDeposit(pt, REED, 3);
    BOOST_TEST(reed.Regrows());
    BOOST_TEST(reed.GetAmount() == 3u);
    BOOST_TEST(reed.GetFullAmount() == 3u);
    BOOST_TEST((reed.GetBM() == BlockingManner::FlagsAround));
    BOOST_TEST((world.GetBQ(pt, 0) == BuildingQuality::Nothing));
    BOOST_TEST((world.GetBQ(nbPt, 0) <= BuildingQuality::Flag));
    BOOST_TEST(describe(pt, "Surface") == "Surface: Reed 3/3");
    // Voll wächst nichts nach
    RTTR_SKIP_GFS(2 * REGROW_GFS);
    BOOST_TEST(reed.GetAmount() == 3u);

    // Die Zeit beginnt mit dem ersten Ernten und läuft beim weiteren Ernten weiter
    reed.Collect();
    BOOST_TEST(describe(pt, "Surface") == "Surface: Reed 2/3 (regrowing)");
    RTTR_SKIP_GFS(REGROW_GFS / 2);
    reed.Collect();
    BOOST_TEST(!reed.DisappearsWithNextWare());
    reed.Collect();
    BOOST_TEST(reed.IsEmpty());
    BOOST_TEST(reed.GetAmount() == 0u);
    BOOST_TEST(reed.GetLastingAmount() == 3u);
    BOOST_TEST(!reed.CanBeCollected());
    BOOST_TEST(describe(pt, "Surface") == "Surface: Reed 0/3 (empty, regrowing)");
    // Leer versperrt es nichts: Bauplätze wie ohne Vorkommen
    BOOST_TEST((reed.GetBM() == BlockingManner::None));
    BOOST_TEST(reed.CanBeReplaced());
    BOOST_TEST((world.GetBQ(pt, 0) == freeBQ));
    BOOST_TEST((world.GetBQ(nbPt, 0) == freeNbBQ));

    // Gespeichert und geladen, während es leer ist
    saveAndLoad();
    noDeposit& loaded = *world.GetSpecObj<noDeposit>(pt);
    BOOST_TEST(loaded.IsEmpty());
    BOOST_TEST(loaded.GetFullAmount() == 3u);
    RTTR_SKIP_GFS(REGROW_GFS / 2 - 1);
    BOOST_TEST(loaded.IsEmpty());
    RTTR_SKIP_GFS(1);
    BOOST_TEST(loaded.GetAmount() == 1u);
    BOOST_TEST(loaded.CanBeCollected());
    // Mit der ersten Ware ist es wieder ein Hindernis
    BOOST_TEST((world.GetBQ(pt, 0) == BuildingQuality::Nothing));
    BOOST_TEST(!loaded.CanBeReplaced());
    RTTR_SKIP_GFS(REGROW_GFS);
    BOOST_TEST(loaded.GetAmount() == 2u);
    RTTR_SKIP_GFS(REGROW_GFS);
    BOOST_TEST(loaded.GetAmount() == 3u);
    // Nicht mehr als am Anfang
    RTTR_SKIP_GFS(3 * REGROW_GFS);
    BOOST_TEST(loaded.GetAmount() == 3u);

    // Zerstört, während es nachwächst: Das Event ist weg
    loaded.Collect();
    world.DestroyNO(pt);
    RTTR_SKIP_GFS(2 * REGROW_GFS);
    BOOST_TEST(!world.GetSpecObj<noDeposit>(pt));
}

BOOST_FIXTURE_TEST_CASE(OnlyNaturalDepositsWithRegrowStay, RegrowWorldFixture)
{
    const MapPoint loamPt = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint fieldPt = world.MakeMapPoint(hqPos + Position(6, 4));
    const noDeposit& loam = placeDeposit(loamPt, LOAM, 1);
    BOOST_TEST(!loam.Regrows());
    BOOST_TEST(loam.DisappearsWithNextWare());
    world.SetNO(fieldPt, noDeposit::CreatePlanted(fieldPt, REED));
    RTTR_EXEC_TILL(2100, !world.GetSpecObj<noDeposit>(fieldPt)->IsGrowing());
    noDeposit& field = *world.GetSpecObj<noDeposit>(fieldPt);
    BOOST_TEST(!field.Regrows());
    BOOST_TEST(field.GetAmount() == 2u);
    BOOST_TEST(!field.DisappearsWithNextWare());
    field.Collect();
    BOOST_TEST(field.DisappearsWithNextWare());
    RTTR_SKIP_GFS(2 * REGROW_GFS);
    BOOST_TEST(field.GetAmount() == 1u);
}

BOOST_FIXTURE_TEST_CASE(CollectorWaitsForRegrowth, RegrowWorldFixture)
{
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint reedPt = world.MakeMapPoint(bldPos + Position(2, 2));
    placeDeposit(reedPt, REED, 2);
    placeConnectedBuilding(REED_CUTTER, Position(6, 2));
    postbox.Clear();
    RTTR_EXEC_TILL(1900, countInHQ(REED_WARE) == 2u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noDeposit>(reedPt));
    BOOST_TEST(world.GetSpecObj<noDeposit>(reedPt)->IsEmpty());
    // Leer: Er wartet, bis wieder eine Ware da ist (keine Meldung, kein Abriss)
    RTTR_EXEC_TILL(3000, countInHQ(REED_WARE) == 3u);
    RTTR_EXEC_TILL(3000, countInHQ(REED_WARE) == 4u);
    BOOST_TEST(postbox.GetNumMsgs() == 0u);
    // Überbaut: Es gibt keine Rohstoffe mehr
    world.DestroyNO(reedPt);
    RTTR_EXEC_TILL(3000, postbox.GetNumMsgs() > 0u);
    BOOST_TEST(postbox.GetMsg(0)->GetText().find("Reed") != std::string::npos);

    // Lehm wächst nicht nach: Nach der letzten Ware ist das Vorkommen weg
    const MapPoint loamPt = world.MakeMapPoint(hqPos + Position(-4, 4));
    placeDeposit(loamPt, LOAM, 2);
    placeConnectedBuilding(LOAM_PIT, Position(-4, 2));
    RTTR_EXEC_TILL(4000, countInHQ(LOAM_WARE) == 2u);
    BOOST_TEST(!world.GetSpecObj<noDeposit>(loamPt));
}

BOOST_FIXTURE_TEST_CASE(EmptyDepositsAreOverbuilt, RegrowWorldFixture)
{
    // Eine Baustelle, eine Fahne und eine Straße auf leeren Vorkommen
    const MapPoint sitePt = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint flagPt = world.MakeMapPoint(hqPos + Position(-4, 4));
    const MapPoint roadPt = world.GetNeighbour(world.GetNeighbour(hqPos, Direction::SouthEast), Direction::East);
    const MapPoint fullPt = world.MakeMapPoint(hqPos + Position(2, 6));
    for(const MapPoint pt : {sitePt, flagPt, roadPt})
        placeEmptyReed(pt);
    placeDeposit(fullPt, REED, 1);

    world.SetBuildingSite(REED_CUTTER, sitePt, 0);
    BOOST_TEST((world.GetNO(sitePt)->GetType() == NodalObjectType::Buildingsite));
    world.SetFlag(flagPt, 0);
    BOOST_TEST((world.GetNO(flagPt)->GetType() == NodalObjectType::Flag));
    world.BuildRoad(0, false, world.GetNeighbour(hqPos, Direction::SouthEast), {Direction::East, Direction::East});
    BOOST_TEST(world.IsOnRoad(roadPt));
    BOOST_TEST(!world.GetSpecObj<noDeposit>(roadPt));
    // Auf einem Vorkommen mit Waren geht das nicht
    world.SetBuildingSite(REED_CUTTER, fullPt, 0);
    world.SetFlag(fullPt, 0);
    BOOST_TEST(world.GetSpecObj<noDeposit>(fullPt));
    // Die überbauten wachsen nicht nach
    RTTR_SKIP_GFS(2 * REGROW_GFS);
    BOOST_TEST(!world.GetSpecObj<noDeposit>(roadPt));
    BOOST_TEST((world.GetNO(flagPt)->GetType() == NodalObjectType::Flag));
}

namespace {
/// Wie RegrowWorldFixture, aber das Schilf darf überbaut werden (T58, Nutzer 2026-12-26)
struct OverbuildWorldFixture : public RegrowWorldFixture
{
    OverbuildWorldFixture()
    {
        desc.mapObjects[REED].overbuild = true;
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(WildPlantsAreOverbuilt, OverbuildWorldFixture)
{
    // Auf und neben vollen wilden Pflanzen ist der Bauplatz so gut wie ohne sie
    const MapPoint sitePt = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint flagPt = world.MakeMapPoint(hqPos + Position(-4, 4));
    const MapPoint roadPt = world.GetNeighbour(world.GetNeighbour(hqPos, Direction::SouthEast), Direction::East);
    const MapPoint fieldPt = world.MakeMapPoint(hqPos + Position(2, 6));
    const MapPoint loamPt = world.MakeMapPoint(hqPos + Position(-4, -4));
    const auto getQualities = [&](const MapPoint pt) {
        std::vector<BuildingQuality> result;
        for(const MapPoint cur : world.GetPointsInRadiusWithCenter(pt, 1))
            result.push_back(world.GetBQ(cur, 0));
        return result;
    };
    const std::vector<BuildingQuality> free = getQualities(sitePt);
    for(const MapPoint pt : {sitePt, flagPt, roadPt})
        placeDeposit(pt, REED, 3);
    BOOST_TEST((getQualities(sitePt) == free));
    BOOST_TEST(!world.GetNO(sitePt)->CanBeReplaced());

    world.SetBuildingSite(REED_CUTTER, sitePt, 0);
    BOOST_TEST((world.GetNO(sitePt)->GetType() == NodalObjectType::Buildingsite));
    world.SetFlag(flagPt, 0);
    BOOST_TEST((world.GetNO(flagPt)->GetType() == NodalObjectType::Flag));
    world.BuildRoad(0, false, world.GetNeighbour(hqPos, Direction::SouthEast), {Direction::East, Direction::East});
    BOOST_TEST(world.IsOnRoad(roadPt));
    BOOST_TEST(!world.GetSpecObj<noDeposit>(roadPt));

    // Gesäte Felder und andere Vorkommen sind geschützt, auch die Knoten daneben (nur Fahnen)
    world.DestroyNO(fieldPt, false);
    world.SetNO(fieldPt, noDeposit::CreatePlanted(fieldPt, REED));
    world.RecalcBQAroundPoint(fieldPt);
    placeDeposit(loamPt, LOAM, 1);
    for(const MapPoint pt : {fieldPt, loamPt})
    {
        BOOST_TEST((world.GetBQ(pt, 0) == BuildingQuality::Nothing));
        BOOST_TEST((world.GetBQ(world.GetNeighbour(pt, Direction::West), 0) == BuildingQuality::Flag));
        world.SetBuildingSite(REED_CUTTER, pt, 0);
        world.SetFlag(pt, 0);
        BOOST_TEST(world.GetSpecObj<noDeposit>(pt));
    }
    // Was überbaut ist, kommt nicht wieder
    RTTR_SKIP_GFS(2 * REGROW_GFS);
    BOOST_TEST(!world.GetSpecObj<noDeposit>(roadPt));
}

BOOST_FIXTURE_TEST_CASE(OnlyBuildingsReplaceWildPlants, OverbuildWorldFixture)
{
    // Die Plantage, der Förster und der Köhler lassen volle wilde Pflanzen stehen
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(6, 2));
    placeDeposit(pt, REED, 3);
    BOOST_TEST(!nofCustomPlanter::CanPlantAt(world, pt, REED));
    BOOST_TEST(!nofCharburner::CanPlacePileAt(world, pt));
    BOOST_TEST(nofCharburner::CanPlacePileAt(world, world.GetNeighbour(pt, Direction::East)));
    // Förster: Überall sonst stehen Lehmvorkommen, er hat keinen Platz
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 1), true);
    const MapPoint bldPos = placeConnectedBuilding(BuildingType::Forester, Position(-6, 2));
    const unsigned radius = nofFarmhand::GetWorkRadius(BuildingType::Forester);
    unsigned numReed = 0;
    for(const MapPoint cur : world.GetPointsInRadius(bldPos, radius))
    {
        if(world.GetNO(cur)->GetType() != NodalObjectType::Nothing || world.IsOnRoad(cur))
            continue;
        const bool isReed = world.CalcDistance(cur, bldPos) == 2u;
        numReed += isReed;
        placeDeposit(cur, isReed ? REED : LOAM, 1);
    }
    BOOST_TEST_REQUIRE(numReed > 3u);
    RTTR_SKIP_GFS(3000);
    unsigned numLeft = 0;
    for(const MapPoint cur : world.GetPointsInRadius(bldPos, radius))
    {
        const auto* deposit = world.GetSpecObj<noDeposit>(cur);
        numLeft += deposit && deposit->GetObjectIdx() == REED;
        BOOST_TEST(!world.GetSpecObj<noTree>(cur));
    }
    BOOST_TEST(numLeft == numReed);
}

BOOST_FIXTURE_TEST_CASE(AIKeepsWildPlants, OverbuildWorldFixture)
{
    // Für den Spieler ist der Knoten frei, die KI baut weder darauf noch mit der Fahne, dem Anbau oder einer Straße
    std::vector<gc::GameCommandPtr> commands;
    const AIInterface aii(world, commands, 0);
    const auto isAllFree = [&](const MapPoint cur) {
        const std::vector<MapPoint> pts = world.GetPointsInRadiusWithCenter(cur, 1);
        return std::all_of(pts.begin(), pts.end(),
                           [&](const MapPoint p) { return aii.GetBuildingQuality(p) == BuildingQuality::Castle; });
    };
    const std::vector<MapPoint> pts = world.GetPointsInRadius(hqPos, 8);
    const auto it = std::find_if(pts.begin(), pts.end(), isAllFree);
    BOOST_TEST_REQUIRE((it != pts.end()));
    const MapPoint pt = *it;
    const MapPoint flagOf = world.GetNeighbour(pt, Direction::NorthWest);
    const MapPoint extensionOf = world.GetNeighbour(pt, Direction::East);
    const MapPoint other = world.GetNeighbour(pt, Direction::West);
    noDeposit& reed = placeDeposit(pt, REED, 1);
    BOOST_TEST((world.GetBQ(pt, 0) == BuildingQuality::Castle));
    BOOST_TEST((aii.GetBuildingQuality(pt) == BuildingQuality::Nothing));
    BOOST_TEST((aii.GetBuildingQuality(flagOf) == BuildingQuality::Flag));
    BOOST_TEST((aii.GetBuildingQuality(extensionOf) == BuildingQuality::House));
    BOOST_TEST((aii.GetBuildingQuality(other) == BuildingQuality::Castle));
    BOOST_TEST(world.IsRoadAvailable(false, pt));
    BOOST_TEST(!AIInterface::IsRoadNodeOk(world, pt));
    // Ist die Pflanze leer, darf auch die KI darauf bauen. Sie erfährt es, obwohl sich der Bauplatz nicht ändert
    unsigned numNotes = 0;
    const Subscription sub = world.GetNotifications().subscribe<NodeNote>(
      [&](const NodeNote& note) { numNotes += note.type == NodeNote::BQ && note.pos == pt; });
    reed.Collect();
    BOOST_TEST_REQUIRE(reed.IsEmpty());
    BOOST_TEST(numNotes == 1u);
    BOOST_TEST((aii.GetBuildingQuality(pt) == BuildingQuality::Castle));
    BOOST_TEST(AIInterface::IsRoadNodeOk(world, pt));
    RTTR_SKIP_GFS(REGROW_GFS);
    BOOST_TEST(numNotes == 2u);
    BOOST_TEST((aii.GetBuildingQuality(pt) == BuildingQuality::Nothing));
}

BOOST_FIXTURE_TEST_CASE(PlantersPreferOtherPlaces, RegrowWorldFixture)
{
    // Im Umkreis der Plantage (3) ist nur ganz außen ein freier Platz, näher liegen nur leere Vorkommen. Überall sonst
    // stehen Lehmvorkommen
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    placeConnectedBuilding(REED_FARM, Position(6, 2));
    MapPoint freePt = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadius(bldPos, 3))
    {
        if(world.CalcDistance(bldPos, pt) == 3u && nofCustomPlanter::CanPlantAt(world, pt, REED))
            freePt = pt;
    }
    BOOST_TEST_REQUIRE(freePt.isValid());
    std::vector<MapPoint> emptyPts;
    for(const MapPoint pt : world.GetPointsInRadius(bldPos, 3))
    {
        if(pt == freePt || !nofCustomPlanter::CanPlantAt(world, pt, REED))
            continue;
        if(emptyPts.size() < 2u)
        {
            emptyPts.push_back(pt);
            placeEmptyReed(pt);
        } else
            placeDeposit(pt, LOAM, 1);
    }
    BOOST_TEST_REQUIRE(emptyPts.size() == 2u);
    for(const MapPoint pt : emptyPts)
    {
        BOOST_TEST_REQUIRE(world.CalcDistance(bldPos, pt) < 3u);
        BOOST_TEST_REQUIRE(nofCustomPlanter::CanPlantAt(world, pt, REED));
    }
    // Zuerst der freie Platz
    RTTR_EXEC_TILL(1500, world.GetSpecObj<noDeposit>(freePt));
    BOOST_TEST(world.GetSpecObj<noDeposit>(freePt)->IsGrowing());
    for(const MapPoint pt : emptyPts)
    {
        BOOST_TEST_REQUIRE(world.GetSpecObj<noDeposit>(pt));
        BOOST_TEST(world.GetSpecObj<noDeposit>(pt)->IsEmpty());
    }
    // Danach, weil es keinen anderen Platz mehr gibt, ein leeres Vorkommen: Es ist jetzt ein gepflanztes Feld
    const auto isPlanted = [&](const MapPoint pt) {
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        return deposit && deposit->IsGrowing();
    };
    RTTR_EXEC_TILL(490, isPlanted(emptyPts[0]) || isPlanted(emptyPts[1]));
}

BOOST_FIXTURE_TEST_CASE(ForesterPlantsOnEmptyDeposits, RegrowWorldFixture)
{
    // Der Förster hat nur leere Vorkommen, überall sonst stehen Lehmvorkommen
    hq().AddToInventory(GoodCounts::make(GoodType::Shovel, 1), true);
    const MapPoint bldPos = placeConnectedBuilding(BuildingType::Forester, Position(6, 2));
    const unsigned radius = nofFarmhand::GetWorkRadius(BuildingType::Forester);
    unsigned numEmpty = 0;
    for(const MapPoint pt : world.GetPointsInRadius(bldPos, radius))
    {
        if(world.GetNO(pt)->GetType() != NodalObjectType::Nothing || world.IsOnRoad(pt))
            continue;
        if(world.CalcDistance(pt, bldPos) == 2u)
        {
            placeEmptyReed(pt);
            ++numEmpty;
        } else
            placeDeposit(pt, LOAM, 1);
    }
    BOOST_TEST_REQUIRE(numEmpty > 3u);
    const auto findTree = [&]() {
        return helpers::contains_if(world.GetPointsInRadius(bldPos, radius),
                                    [&](const MapPoint pt) { return world.GetSpecObj<noTree>(pt) != nullptr; });
    };
    RTTR_EXEC_TILL(1900, findTree());
}

BOOST_FIXTURE_TEST_CASE(ReservedEmptyDepositStaysEmpty, RegrowWorldFixture)
{
    // Ein Arbeiter ist unterwegs, um hier zu pflanzen (Knoten reserviert): Es wächst erst einen Zeitraum später nach
    const MapPoint pt = world.MakeMapPoint(hqPos + Position(6, 2));
    noDeposit& reed = placeEmptyReed(pt);
    world.SetReserved(pt, true);
    RTTR_SKIP_GFS(REGROW_GFS);
    BOOST_TEST(reed.IsEmpty());
    world.SetReserved(pt, false);
    RTTR_SKIP_GFS(REGROW_GFS - 1);
    BOOST_TEST(reed.IsEmpty());
    RTTR_SKIP_GFS(1);
    BOOST_TEST(reed.GetAmount() == 1u);
}

BOOST_FIXTURE_TEST_CASE(AICountsRegrowingDeposits, RegrowWorldFixture)
{
    const MapPoint center = world.MakeMapPoint(hqPos + Position(6, 4));
    placeEmptyReed(center);
    placeDeposit(world.MakeMapPoint(center + Position(2, 0)), REED, 3).Collect();
    const civai::Source reed{civai::SourceKind::MapObject, REED};
    const civai::Source area{civai::SourceKind::Plantable, REED};
    BOOST_TEST(civai::MapProfile::CountSourceNodes(world, center, 3, reed) == 2u);
    // Beide mit ihrer vollen Menge (1 und 3)
    BOOST_TEST(civai::MapProfile(world, 0).GetTotal().GetAmount(reed) == 4u);
    // Ein leeres Vorkommen zählt als Anbaufläche und als Land wie ein freier Knoten
    const unsigned numArea = civai::MapProfile(world, 0).GetTotal().GetAmount(area);
    const unsigned numLand = civai::MapProfile(world, 0).GetTotal().GetAmount({civai::SourceKind::Land, 0});
    world.DestroyNO(center);
    BOOST_TEST(civai::MapProfile(world, 0).GetTotal().GetAmount(area) == numArea);
    BOOST_TEST(civai::MapProfile(world, 0).GetTotal().GetAmount({civai::SourceKind::Land, 0}) == numLand);
}

namespace {
struct FishWorldFixture : public RegrowWorldFixture
{
    MapPoint fishPt;
    FishWorldFixture()
    {
        fishPt = world.MakeMapPoint(hqPos + Position(9, 2));
        const DescIdx<TerrainDesc> water = GetWaterTerrain(world.GetDescription());
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(fishPt, 1))
        {
            MapNode& node = world.GetNodeWriteable(pt);
            node.t1 = node.t2 = water;
        }
        world.SetClimate(nullptr); // Neu berechnen
        // Am Wasser gibt es andere Bauplätze
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
            world.RecalcBQ(pt);
    }
    void setFish(const unsigned amount)
    {
        world.SetResource(fishPt, Resource(ResourceType::Fish, static_cast<uint8_t>(amount)));
    }
    /// Das Spiel ausführen (RTTR_SKIP_GFS führt nur die Events aus, nicht Game::RunGF)
    void runGame(const unsigned numGFs)
    {
        for(unsigned i = 0; i < numGFs; ++i)
            game->RunGF();
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(FishGroundsRegrow, FishWorldFixture)
{
    BOOST_TEST(civ::doFishGroundsRegrow(world));
    setFish(4);
    BOOST_TEST(describe(fishPt, "Underground") == "Underground: Fish 4/4");
    runGame(2 * FISH_REGROW_GFS);
    BOOST_TEST(civ::getFish(world, fishPt) == 4u);
    for(unsigned i = 0; i < 4u; ++i)
        world.ReduceResource(fishPt);
    BOOST_TEST(civ::isEmptyFishGround(world, fishPt));
    BOOST_TEST(civ::getLastingFish(world, fishPt) == 4u);
    BOOST_TEST(describe(fishPt, "Underground") == "Underground: Fish 0/4 (empty, regrowing)");
    // In jedem Zeitraum genau ein Fisch
    for(unsigned fish = 1; fish <= 4u; ++fish)
    {
        runGame(FISH_REGROW_GFS);
        BOOST_TEST(civ::getFish(world, fishPt) == fish);
        if(fish == 2u)
            BOOST_TEST(describe(fishPt, "Underground") == "Underground: Fish 2/4 (regrowing)");
    }
    runGame(FISH_REGROW_GFS);
    BOOST_TEST(civ::getFish(world, fishPt) == 4u);
    // Nur Fischgründe: Bodenschätze und Wasser ohne Fische bleiben, wie sie sind
    const MapPoint orePt = world.MakeMapPoint(hqPos + Position(-4, 4));
    world.SetResource(orePt, Resource(ResourceType::Coal, 1));
    world.ReduceResource(orePt);
    world.SetResource(fishPt, Resource());
    runGame(FISH_REGROW_GFS);
    BOOST_TEST(world.GetNode(orePt).resources.getAmount() == 0u);
    BOOST_TEST(world.GetNode(fishPt).resources.getAmount() == 0u);
    BOOST_TEST(!civ::isEmptyFishGround(world, fishPt));

    // Die KI zählt einen leeren Fischgrund mit seiner vollen Menge
    setFish(0);
    const civai::Source fish{civai::SourceKind::Fish, 0};
    BOOST_TEST(civai::MapProfile::CountSourceNodes(world, fishPt, 2, fish) == 1u);
    BOOST_TEST(civai::MapProfile(world, 0).GetTotal().GetAmount(fish) == 4u);
    // Ohne den Zivilisationsmodus wächst nichts nach
    ggs.setSelection(AddonId::CIVILIZATION, 0);
    BOOST_TEST(!civ::doFishGroundsRegrow(world));
    runGame(FISH_REGROW_GFS);
    BOOST_TEST(civ::getFish(world, fishPt) == 0u);
    BOOST_TEST(civ::getLastingFish(world, fishPt) == 0u);
}

BOOST_FIXTURE_TEST_CASE(FisherWaitsForFish, FishWorldFixture)
{
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    hq().AddToInventory(GoodCounts::make(GoodType::RodAndLine, 1), true);
    setFish(1);
    const unsigned numFish = countInHQ(GoodType::Fish);
    const MapPoint bldPos = placeConnectedBuilding(BuildingType::Fishery, Position(6, 2));
    postbox.Clear();
    // Es gibt immer wieder Fische: 3 sind mehr als der eine vom Anfang
    for(unsigned gf = 0; gf < 20000u && countInHQ(GoodType::Fish) < numFish + 3u; ++gf)
        game->RunGF();
    BOOST_TEST(countInHQ(GoodType::Fish) == numFish + 3u);
    BOOST_TEST(postbox.GetNumMsgs() == 0u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(bldPos));
    // Ohne Fischgrund: keine Rohstoffe mehr
    world.SetResource(fishPt, Resource());
    for(unsigned gf = 0; gf < 5000u && postbox.GetNumMsgs() == 0u; ++gf)
        game->RunGF();
    BOOST_TEST(postbox.GetNumMsgs() > 0u);
}

BOOST_AUTO_TEST_SUITE_END()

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
#include "ai/civ/EconomyGraph.h"
#include "ai/civ/MapProfile.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Guests.h"
#include "civ/MapCodes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "lua/GameDataLoader.h"
#include "mapGenerator/RandomMap.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Zivilisationsmodus: Gäste auf Wirten (Harz an Kiefern, Bienenstöcke in Eichen)
BOOST_AUTO_TEST_SUITE(CivGuestsSuite)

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

/// Harz (2 Einheiten, nach 10 s wieder voll) an Kiefern und am Lehmvorkommen, ein Bienenstock in jeder Eiche. Der
/// Holzfäller verschont Bäume mit Bienenstock
const std::string guestsLua = R"(
rttr:AddWare{ name = "Resin", look = "Gold", transport = "Gold" }
rttr:AddWare{ name = "Loam", look = "Stones", transport = "Stones" }
rttr:AddMapObject{ name = "LoamDeposit", sizes = 2, look = "Granite1" }
rttr:AddMapObject{ name = "ResinDeposit", title = "Harz", sizes = 2, look = "Granite1", tint = 0xD09030, guest = true,
    refill = 10 }
rttr:AddMapObject{ name = "Beehive", sizes = 3, look = "Granite2", guest = true, refill = 600 }
rttr:AddWorkshop{ name = "ResinTapper", size = "small", cost = { Boards = 2 }, look = "Woodcutter",
    worker = { title = "ResinTapper", look = "Woodcutter" }, collect = { object = "ResinDeposit", radius = 6 },
    outputs = { "Resin" }, workTime = 20, waitTime = 20 }
rttr:AddWorkshop{ name = "LoamPit", size = "small", cost = { Boards = 2 }, look = "Quarry",
    worker = { title = "LoamDigger", look = "Planer" },
    collect = { object = "LoamDeposit", radius = 6, spare = { "ResinDeposit" } }, outputs = { "Loam" },
    workTime = 20, waitTime = 20 }
rttr:SetBuilding{ name = "Woodcutter", collect = { radius = 6, spare = { "Beehive" } }, waitTime = 20 }
rttr:AddMapResource{ name = "Harz", object = "ResinDeposit", host = { "Pine", "LoamDeposit" }, amount = 100 }
rttr:AddMapResource{ name = "Bienen", object = "Beehive", host = "Oak", amount = 100 }
)";
constexpr unsigned LOAM_DEPOSIT = 0, RESIN = 1, BEEHIVE = 2;
constexpr unsigned PINE = 0, BIRCH = 1, OAK = 2;
const GoodType RESIN_WARE = GoodType::Custom0;
const GoodType LOAM = getCustomGood(1);
} // namespace

BOOST_AUTO_TEST_CASE(GuestsFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(guestsLua, desc));
    BOOST_TEST_REQUIRE(desc.mapObjects.size() == 3u);
    BOOST_TEST(!desc.mapObjects[LOAM_DEPOSIT].guest);
    BOOST_TEST(desc.mapObjects[RESIN].guest);
    BOOST_TEST(desc.mapObjects[RESIN].refill == 10u);
    BOOST_TEST_REQUIRE(desc.mapGen.resources.size() == 2u);
    const MapResourceDesc& resinRule = desc.mapGen.resources[0];
    BOOST_TEST(resinRule.hosts == (std::vector<std::string>{"Pine", "LoamDeposit"}));
    BOOST_TEST(resinRule.amount == 100.);
    // Ohne terrain: jedes Gelände
    BOOST_TEST(resinRule.terrain == (1u << getMapGenTerrainNames().size()) - 1u);
    BOOST_TEST(desc.mapGen.resources[1].hosts == std::vector<std::string>{"Oak"});

    const civ::TechTree techTree(desc);
    const civ::Content& content = techTree.GetContent();
    BOOST_TEST(!content.GetMapObject(LOAM_DEPOSIT)->guest);
    BOOST_TEST(content.GetMapObject(RESIN)->guest);
    BOOST_TEST(content.GetMapObject(RESIN)->refillGFs == 200u);
    BOOST_TEST(content.GetSpare(BuildingType::Woodcutter) == std::vector<unsigned>{BEEHIVE});
    BOOST_TEST(content.GetSpare(getCustomBuilding(1)) == std::vector<unsigned>{RESIN});
    BOOST_TEST(content.GetSpare(getCustomBuilding(0)).empty());
    BOOST_TEST(content.GetSpare(BuildingType::Quarry).empty());

    // Mit zones nur auf Wirten in diesen Zonen (GuestsOnlyInTheirZones)
    WorldDescription zoneDesc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:AddMapZone{ name = "East", packages = { { trees = { Oak = 1 } } } }
rttr:AddMapObject{ name = "Beehive", sizes = 3, look = "Granite2", guest = true, refill = 600 }
rttr:AddMapResource{ name = "Bienen", object = "Beehive", host = "Oak", amount = 100, zones = { "East" } }
)",
                               zoneDesc));
    BOOST_TEST_REQUIRE(zoneDesc.mapGen.resources.size() == 1u);
    BOOST_TEST(zoneDesc.mapGen.resources[0].zones == std::vector<std::string>{"East"});

    // Fehler beim Lesen der Lua-Dateien
    const std::string obj = R"(rttr:AddMapObject{ name = "ResinDeposit", sizes = 2, look = "Granite1", )";
    const std::string rule =
      R"(rttr:AddMapResource{ name = "Harz", object = "ResinDeposit", host = "Pine", amount = 50, )";
    for(const std::string& invalid : {
          obj + "guest = true }",                             // Gast ohne refill
          obj + "guest = true, refill = 3601 }",              // refill zu lang
          obj + "refill = 10 }",                              // refill ohne Gast
          obj + "guest = true, refill = 10, growTime = 20 }", // Gäste werden nicht gepflanzt
          rule + "zones = { \"A\" } }",                       // unbekannte Zone
          rule + "cluster = 3 }",
          rule + "density = 50 }",
          rule + "hqDistance = {0, 10} }",
          std::string(
            R"(rttr:AddMapResource{ name = "Harz", object = "ResinDeposit", host = "Pine", amount = "forest" })"),
          std::string(R"(rttr:AddMapResource{ name = "Harz", object = "stones", host = "Pine", amount = 50 })"),
          std::string(R"(rttr:AddMapResource{ name = "Harz", object = "ResinDeposit", host = 5, amount = 50 })"),
          std::string(R"(rttr:SetBuilding{ name = "Fishery", collect = { radius = 6, spare = 5 } })"),
        })
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
    // Fehler im Inhalt
    const std::string objects = R"(
rttr:AddWare{ name = "Resin", look = "Gold", transport = "Gold" }
rttr:AddMapObject{ name = "LoamDeposit", sizes = 2, look = "Granite1" }
rttr:AddMapObject{ name = "ResinDeposit", sizes = 2, look = "Granite1", guest = true, refill = 10 }
)";
    const std::string tapper =
      R"(rttr:AddWorkshop{ name = "ResinTapper", size = "small", cost = { Boards = 2 }, look = "Woodcutter",
    worker = { title = "ResinTapper", look = "Woodcutter" }, outputs = { "Resin" }, workTime = 20, )";
    for(const std::string& invalid : {
          // Wer Gäste sammelt, nimmt keine Wirte weg
          tapper + R"(collect = { object = "ResinDeposit", radius = 6, spare = { "ResinDeposit" } } })",
          // Nur Gäste werden verschont
          tapper + R"(collect = { object = "LoamDeposit", radius = 6, spare = { "LoamDeposit" } } })",
          tapper + R"(collect = { object = "LoamDeposit", radius = 6, spare = { "Beehive" } } })",
          // Steinmetz, Fischer und Jäger nehmen keine Wirte weg
          std::string(R"(rttr:SetBuilding{ name = "Quarry", collect = { radius = 6, spare = { "ResinDeposit" } } })"),
          // Gäste werden nicht gepflanzt
          std::string(R"(rttr:AddWorkshop{ name = "Grower", size = "small", cost = { Boards = 2 }, look = "Farm",
    worker = { title = "Grower", look = "Farmer" }, plant = { object = "ResinDeposit", radius = 2 }, workTime = 20 })"),
        })
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST_REQUIRE(loadLua(objects + invalid, invalidDesc));
        BOOST_CHECK_THROW(civ::TechTree{invalidDesc}, GameDataError);
    }
}

namespace {
/// Groß genug, dass sich die Plätze der Tests nicht überschneiden (die Karte wiederholt sich an den Rändern)
struct GuestWorldFixture : public WorldWithGCExecution<1, 32, 32>
{
    WorldDescription desc;
    GuestWorldFixture()
    {
        BOOST_TEST_REQUIRE(loadLua(guestsLua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        // Nur die Regeln dieses Tests (die Welt hat die Regeln aus world/mapgen.lua)
        world.GetDescriptionWriteable().mapGen.resources = desc.mapGen.resources;
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    unsigned countInHQ(GoodType good) { return hq().GetNumRealWares(good); }
    unsigned currentGF() { return em.GetCurrentGF(); }
    MapPoint placeConnectedBuilding(BuildingType bld, Position offset)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(pos));
        this->BuildRoadForBlds(pos, hqPos);
        return pos;
    }
    noTree& placeTree(MapPoint pt, unsigned species, unsigned char size = 3)
    {
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noTree(pt, static_cast<unsigned char>(species), size));
        return *world.GetSpecObj<noTree>(pt);
    }
    noDeposit& placeDeposit(MapPoint pt)
    {
        world.DestroyNO(pt, false);
        world.SetNO(pt, new noDeposit(pt, LOAM_DEPOSIT, 1));
        return *world.GetSpecObj<noDeposit>(pt);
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
};
} // namespace

BOOST_FIXTURE_TEST_CASE(GuestListCountsAndRefills, GuestWorldFixture)
{
    civ::GuestList guests;
    BOOST_TEST(guests.empty());
    guests.Add(RESIN);
    guests.Add(RESIN);
    guests.Add(BEEHIVE);
    // Von jeder Art höchstens einer, voll
    BOOST_TEST_REQUIRE(guests.Get().size() == 2u);
    BOOST_TEST(guests.Has(RESIN));
    BOOST_TEST(!guests.Has(LOAM_DEPOSIT));
    BOOST_TEST(guests.HasAny({LOAM_DEPOSIT, BEEHIVE}));
    BOOST_TEST(!guests.HasAny({LOAM_DEPOSIT}));
    BOOST_TEST(guests.GetAmount(RESIN, 1000) == 2u);
    BOOST_TEST(guests.GetAmount(BEEHIVE, 1000) == 3u);
    BOOST_TEST(guests.GetAmount(LOAM_DEPOSIT, 1000) == 0u);
    // Sammeln: eine Einheit weniger, 200 GF (10 s) nach dem letzten Sammeln wieder voll
    BOOST_TEST(guests.Take(RESIN, 1000));
    BOOST_TEST(guests.GetAmount(RESIN, 1000) == 1u);
    BOOST_TEST(guests.Take(RESIN, 1100));
    BOOST_TEST(guests.GetAmount(RESIN, 1100) == 0u);
    BOOST_TEST(!guests.Take(RESIN, 1200));
    BOOST_TEST(guests.GetAmount(RESIN, 1299) == 0u);
    BOOST_TEST(guests.GetAmount(RESIN, 1300) == 2u);
    BOOST_TEST(guests.Has(RESIN));
    BOOST_TEST(!guests.Take(LOAM_DEPOSIT, 1300));
    guests.Clear();
    BOOST_TEST(guests.empty());
}

BOOST_FIXTURE_TEST_CASE(GuestsSitOnTheirHosts, GuestWorldFixture)
{
    const MapPoint pinePt = world.MakeMapPoint(hqPos + Position(4, 4));
    const MapPoint oakPt = world.MakeMapPoint(hqPos + Position(6, 4));
    const MapPoint birchPt = world.MakeMapPoint(hqPos + Position(8, 4));
    const MapPoint loamPt = world.MakeMapPoint(hqPos + Position(4, 6));
    const MapPoint youngPt = world.MakeMapPoint(hqPos + Position(6, 6));
    const MapPoint plantedPt = world.MakeMapPoint(hqPos + Position(8, 6));
    noTree& pine = placeTree(pinePt, PINE);
    noTree& oak = placeTree(oakPt, OAK);
    noTree& birch = placeTree(birchPt, BIRCH);
    noDeposit& loam = placeDeposit(loamPt);
    noTree& young = placeTree(youngPt, PINE, 0);
    world.DestroyNO(plantedPt, false);
    world.SetNO(plantedPt, noDeposit::CreatePlanted(plantedPt, LOAM_DEPOSIT));

    // Start eines neuen Spiels: Gäste auf alle passenden Wirte (amount 100 %)
    civ::startNewGame(world);
    BOOST_TEST(pine.GetGuests().Has(RESIN));
    BOOST_TEST(!pine.GetGuests().Has(BEEHIVE));
    BOOST_TEST(oak.GetGuests().Has(BEEHIVE));
    BOOST_TEST(!oak.GetGuests().Has(RESIN));
    BOOST_TEST(birch.GetGuests().empty());
    BOOST_TEST(loam.GetGuests().Has(RESIN));
    // Junge Bäume und wachsende Objekte sind noch keine Wirte
    BOOST_TEST(young.GetGuests().empty());
    BOOST_TEST(world.GetSpecObj<noDeposit>(plantedPt)->GetGuests().empty());
    BOOST_TEST(civ::getHostGuests(world, pinePt) == &pine.GetGuests());
    BOOST_TEST(!civ::getHostGuests(world, youngPt));
    BOOST_TEST(!civ::getHostGuests(world, plantedPt));
    BOOST_TEST(!civ::getHostGuests(world, hqPos));
    // Noch einmal: kein zweiter Gast derselben Art
    civ::addGuestsOnMap(world);
    BOOST_TEST(pine.GetGuests().Get().size() == 1u);

    // Neue Wirte: Der junge Baum wächst aus, das gepflanzte Objekt wächst
    RTTR_EXEC_TILL(4000, young.IsStanding() && !world.GetSpecObj<noDeposit>(plantedPt)->IsGrowing());
    BOOST_TEST(young.GetGuests().Has(RESIN));
    BOOST_TEST(world.GetSpecObj<noDeposit>(plantedPt)->GetGuests().Has(RESIN));

    // Gespeichert und geladen: die Gäste mit ihrer Menge
    BOOST_TEST_REQUIRE(pine.GetGuests().Take(RESIN, currentGF()));
    saveAndLoad();
    BOOST_TEST(world.GetSpecObj<noTree>(pinePt)->GetGuests().GetAmount(RESIN, currentGF()) == 1u);
    BOOST_TEST(world.GetSpecObj<noTree>(oakPt)->GetGuests().Has(BEEHIVE));
    BOOST_TEST(world.GetSpecObj<noDeposit>(loamPt)->GetGuests().Has(RESIN));
    RTTR_SKIP_GFS(200);
    BOOST_TEST(world.GetSpecObj<noTree>(pinePt)->GetGuests().GetAmount(RESIN, currentGF()) == 2u);
}

BOOST_FIXTURE_TEST_CASE(GuestsOnlyInTheirZones, GuestWorldFixture)
{
    // Bienen nur in der ersten Zone. Harz (ohne zones) überall
    auto& mapGen = world.GetDescriptionWriteable().mapGen;
    BOOST_TEST_REQUIRE(mapGen.zones.size() > 1u);
    BOOST_TEST_REQUIRE(mapGen.resources[1].object == "Beehive");
    mapGen.resources[1].zones = {mapGen.zones[0].name};

    // Je eine Eiche und eine Kiefer links (erste Zone) und rechts (zweite Zone) des Hauptquartiers
    const auto placeTrees = [&](const int x) {
        const MapPoint oakPt = world.MakeMapPoint(hqPos + Position(x, 4));
        const MapPoint pinePt = world.MakeMapPoint(hqPos + Position(x, 6));
        placeTree(oakPt, OAK);
        placeTree(pinePt, PINE);
        return std::make_pair(oakPt, pinePt);
    };
    const auto has = [&](const MapPoint pt, const unsigned guest) {
        return world.GetSpecObj<noTree>(pt)->GetGuests().Has(guest);
    };

    // Karte ohne Zonen (nicht erzeugt): Die Zonen der Regel zählen nicht
    auto left = placeTrees(-6), right = placeTrees(6);
    civ::addGuestsOnMap(world);
    BOOST_TEST(has(left.first, BEEHIVE));
    BOOST_TEST(has(right.first, BEEHIVE));

    // Erzeugte Karte mit zwei Zonen
    libsiedler2::ArchivItem_Map map;
    auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
    header->setWidth(world.GetWidth());
    header->setHeight(world.GetHeight());
    map.init(std::move(header));
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        map.setMapDataAt(libsiedler2::MapLayer::Unknown7, pt.x, pt.y, civ::CLIMATE_MARKER | 50);
        map.setMapDataAt(libsiedler2::MapLayer::Unknown9, pt.x, pt.y, 50);
        map.setMapDataAt(libsiedler2::MapLayer::Unknown10, pt.x, pt.y, civ::encodeZone(pt.x < hqPos.x ? 0 : 1));
    }
    auto climate = std::make_unique<civ::ClimateMap>();
    climate->Init(world, &map);
    world.SetClimate(std::move(climate));
    left = placeTrees(-6);
    right = placeTrees(6);
    BOOST_TEST_REQUIRE(world.GetClimate().GetZone(left.first) == 0);
    BOOST_TEST_REQUIRE(world.GetClimate().GetZone(right.first) == 1);
    civ::addGuestsOnMap(world);
    BOOST_TEST(has(left.first, BEEHIVE));
    BOOST_TEST(!has(right.first, BEEHIVE));
    BOOST_TEST(has(left.second, RESIN));
    BOOST_TEST(has(right.second, RESIN));

    // Auch auf einer später gepflanzten Eiche nur in der Zone der Bienen
    noTree& youngLeft = placeTree(left.first, OAK, 0);
    noTree& youngRight = placeTree(right.first, OAK, 0);
    RTTR_EXEC_TILL(4000, youngLeft.IsStanding() && youngRight.IsStanding());
    BOOST_TEST(youngLeft.GetGuests().Has(BEEHIVE));
    BOOST_TEST(youngRight.GetGuests().empty());
}

BOOST_FIXTURE_TEST_CASE(TapperCollectsWithoutTakingTheHost, GuestWorldFixture)
{
    // Die Meldung "keine Rohstoffe" (mit dem Addon "Gebäude ohne Rohstoffe abreißen" folgt der Abriss)
    PostBox& postbox = world.GetPostMgr().AddPostBox(0);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint pinePt = world.MakeMapPoint(bldPos + Position(2, 2));
    const MapPoint birchPt = world.MakeMapPoint(bldPos + Position(-2, 2));
    noTree& pine = placeTree(pinePt, PINE);
    placeTree(birchPt, BIRCH);
    civ::startNewGame(world);
    BOOST_TEST_REQUIRE(pine.GetGuests().GetAmount(RESIN, currentGF()) == 2u);
    placeConnectedBuilding(getCustomBuilding(0), Position(6, 2));
    const auto& tapper = *world.GetSpecObj<nobUsual>(bldPos);
    postbox.Clear();
    // 2 Einheiten Harz, die Kiefer bleibt stehen
    RTTR_EXEC_TILL(6000, countInHQ(RESIN_WARE) == 2u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(pinePt));
    BOOST_TEST(world.GetSpecObj<noTree>(pinePt)->IsStanding());
    // Leer: Er wartet, bis sich das Harz wieder gefüllt hat (keine Meldung, kein Abriss)
    RTTR_EXEC_TILL(3000, countInHQ(RESIN_WARE) == 3u);
    BOOST_TEST(postbox.GetNumMsgs() == 0u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<nobUsual>(bldPos));
    // Gespeichert und geladen, während er arbeitet
    RTTR_EXEC_TILL(3000, tapper.GetWorker() && tapper.GetWorker()->GetState() == nofBuildingWorker::State::Work);
    saveAndLoad();
    RTTR_EXEC_TILL(3000, countInHQ(RESIN_WARE) == 4u);
    BOOST_TEST(postbox.GetNumMsgs() == 0u);

    // Ohne Wirt mit Gast im Umkreis: keine Rohstoffe mehr (die Birke trägt kein Harz)
    world.DestroyNO(pinePt);
    RTTR_EXEC_TILL(3000, postbox.GetNumMsgs() > 0u);
    BOOST_TEST(postbox.GetMsg(0)->GetText().find("Harz") != std::string::npos);
}

BOOST_FIXTURE_TEST_CASE(WorkersSpareHostsOfSomeGuests, GuestWorldFixture)
{
    hq().AddToInventory(GoodCounts::make(GoodType::Axe, 1), true);
    const MapPoint bldPos = world.MakeMapPoint(hqPos + Position(6, 2));
    const MapPoint oakPt = world.MakeMapPoint(bldPos + Position(2, 2));
    const MapPoint pinePt = world.MakeMapPoint(bldPos + Position(-2, 2));
    const MapPoint loamPt = world.MakeMapPoint(hqPos + Position(-4, 4));
    noTree& oak = placeTree(oakPt, OAK);
    placeTree(pinePt, PINE);
    placeDeposit(loamPt);
    civ::startNewGame(world);
    BOOST_TEST_REQUIRE(oak.GetGuests().Has(BEEHIVE));
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(pinePt)->GetGuests().Has(RESIN));
    const unsigned numWood = countInHQ(GoodType::Wood);
    placeConnectedBuilding(BuildingType::Woodcutter, Position(6, 2));
    // Der Holzfäller fällt die Kiefer (ihr Harz ist mit ihr weg), die Eiche mit dem Bienenstock lässt er stehen
    RTTR_EXEC_TILL(20000, countInHQ(GoodType::Wood) == numWood + 1u);
    BOOST_TEST(!civ::getHostGuests(world, pinePt));
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(countInHQ(GoodType::Wood) == numWood + 1u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noTree>(oakPt));
    BOOST_TEST(world.GetSpecObj<noTree>(oakPt)->IsStanding());
    // Die KI zählt die Eiche nicht als Baum für den Holzfäller
    BOOST_TEST(!civai::isTreeForWoodcutter(world.GetNO(oakPt)));
    BOOST_TEST(civai::isGuest(BEEHIVE));
    BOOST_TEST(!civai::isGuest(LOAM_DEPOSIT));

    // Die Lehmgrube verschont das Lehmvorkommen mit Harz
    const MapPoint pitPos = placeConnectedBuilding(getCustomBuilding(1), Position(-4, 2));
    RTTR_EXEC_TILL(4000, world.GetSpecObj<nobUsual>(pitPos)->HasWorker());
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(countInHQ(LOAM) == 0u);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noDeposit>(loamPt));
    BOOST_TEST(world.GetSpecObj<noDeposit>(loamPt)->GetSize() == 1u);
    // Ohne den Gast sammelt sie es
    world.GetSpecObj<noDeposit>(loamPt)->GetGuests().Clear();
    RTTR_EXEC_TILL(4000, countInHQ(LOAM) == 2u);
}

BOOST_FIXTURE_TEST_CASE(AICountsGuestsAsSources, GuestWorldFixture)
{
    const MapPoint center = world.MakeMapPoint(hqPos + Position(6, 4));
    placeTree(world.MakeMapPoint(center + Position(2, 0)), PINE);
    placeTree(world.MakeMapPoint(center + Position(-2, 0)), PINE);
    placeTree(world.MakeMapPoint(center + Position(0, 2)), OAK);
    placeTree(world.MakeMapPoint(center + Position(1, -2)), BIRCH);
    civ::startNewGame(world);
    // Harz: die beiden Kiefern; Bienenstock: die Eiche; Bäume für den Holzfäller: die Kiefern und die Birke
    const civai::Source resin{civai::SourceKind::MapObject, RESIN};
    const civai::Source beehive{civai::SourceKind::MapObject, BEEHIVE};
    const civai::Source trees{civai::SourceKind::Trees, 0};
    BOOST_TEST(civai::MapProfile::CountSourceNodes(world, center, 3, resin) == 2u);
    BOOST_TEST(civai::MapProfile::CountSourceNodes(world, center, 3, beehive) == 1u);
    BOOST_TEST(civai::MapProfile::CountSourceNodes(world, center, 3, trees) == 3u);
}

BOOST_AUTO_TEST_CASE(GeneratorLeavesGuestsToTheGame)
{
    using namespace rttr::mapGenerator;
    WorldDescription worldDesc;
    loadGameData(worldDesc);
    // Eine Regel mit host (verteilt das Spiel) und eine ohne (ein Gast braucht host: übersprungen)
    MapResourceDesc withHost;
    withHost.name = "Harz";
    withHost.object = "ResinDeposit";
    withHost.amount = 100;
    withHost.hosts = {"Pine"};
    withHost.terrain = 0xFFFF;
    MapResourceDesc withoutHost = withHost;
    withoutHost.name = "HarzOhneWirt";
    withoutHost.hosts.clear();
    worldDesc.mapGen.resources = {withHost, withoutHost};
    MapSettings settings;
    settings.size = MapExtent(64, 64);
    settings.numPlayers = 2;
    RandomUtility rnd(5);
    rttr::test::LogAccessor logAcc;
    const Map map = GenerateRandomMap(
      rnd, worldDesc, settings, {{"LoamDeposit", 2, false, false, false}, {"ResinDeposit", 1, false, false, true}});
    BOOST_TEST(logAcc.getLog().find("the guest 'ResinDeposit' needs host") != std::string::npos);
    // Kein Objekt des Zivilisationsmodus auf der Karte
    BOOST_TEST(helpers::count_if(map.objectTypes, [](uint8_t type) { return type >= 0xD0 && type <= 0xEF; }) == 0);
}

BOOST_AUTO_TEST_SUITE_END()

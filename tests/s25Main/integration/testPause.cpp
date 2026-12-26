// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Befehle in der Pause. Die Tests spielen eine echte Partie: Server und Client laufen wie beim Spielen allein im selben
// Programm und schicken sich die Befehle über eine Netzwerkverbindung

#include "AsyncChecksum.h"
#include "Game.h"
#include "GameLobby.h"
#include "GameLobbyController.h"
#include "GameManager.h"
#include "GamePlayer.h"
#include "JoinPlayerInfo.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "addons/const_addons.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "civ/WareDistribution.h"
#include "drivers/AudioDriverWrapper.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "network/ClientInterface.h"
#include "network/CreateServerInfo.h"
#include "network/GameClient.h"
#include "network/GameMessages.h"
#include "network/GameServer.h"
#include "pathfinding/FindPathForRoad.h"
#include "uiHelper/uiHelpers.hpp"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/MapDescription.h"
#include "test/testConfig.h"
#include "rttr/test/ConfigOverride.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include "rttr/test/random.hpp"
#include "s25util/Log.h"
#include "s25util/Socket.h"
#include <boost/filesystem.hpp>
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <functional>

namespace bfs = boost::filesystem;

namespace {
/// Startet eine Partie mit einem Menschen und einer KI und lässt sie Schritt für Schritt laufen
struct LocalGameFixture : uiHelper::Fixture, ClientInterface
{
    rttr::test::TmpFolder userData;
    rttr::test::ConfigOverride userDataOverride{"USERDATA", userData};
    /// Meldungen des Servers und des Clients gehören nicht in die Ausgabe der Tests
    rttr::test::LogAccessor logAccessor;
    GameManager gameManager{LOG, SETTINGS, VIDEODRIVER, AUDIODRIVER, WINDOWMANAGER};
    std::shared_ptr<Game> game;
    std::string error;
    std::string replayAsync;
    bool replayEnded = false;

    LocalGameFixture()
    {
        uiHelper::initGUITests();
        Socket::Initialize();
        for(const char* folder : {s25::folders::mapsPlayed, s25::folders::replays, s25::folders::save})
            bfs::create_directories(RTTRCONFIG.ExpandPath(folder));
        SETTINGS.interface.autosaveInterval = 0;
        SETTINGS.addons.configuration[static_cast<unsigned>(AddonId::CIVILIZATION)] = 1;
        setGlobalGameManager(&gameManager);
        GAMECLIENT.SetInterface(this);
    }
    ~LocalGameFixture() override
    {
        game.reset();
        GAMECLIENT.Stop();
        GAMESERVER.Stop();
        GAMECLIENT.RemoveInterface(this);
        setGlobalGameManager(nullptr);
        SETTINGS.addons.configuration.erase(static_cast<unsigned>(AddonId::CIVILIZATION));
        Socket::Shutdown();
        logAccessor.clearLog();
    }

    void CI_GameLoading(std::shared_ptr<Game> newGame) override { game = std::move(newGame); }
    void CI_Error(ClientError ce) override { error = ClientErrorToStr(ce); }
    void CI_ReplayAsync(const std::string& msg) override { replayAsync = msg; }
    void CI_ReplayEndReached(const std::string&) override { replayEnded = true; }

    /// Ein Durchgang der Hauptschleife des Spiels
    static void runOnce()
    {
        GAMECLIENT.Run();
        GAMESERVER.Run();
    }
    /// Durchgänge, bis die Bedingung gilt
    void runUntil(const std::function<bool()>& isDone)
    {
        const auto start = std::chrono::steady_clock::now();
        while(!isDone())
        {
            runOnce();
            BOOST_TEST_REQUIRE(error == "");
            BOOST_TEST_REQUIRE((std::chrono::steady_clock::now() - start < std::chrono::minutes(2)));
        }
    }
    /// Einige Durchgänge, z. B. mehrere Bilder in der Pause. Dabei kommen auch alle Netzwerknachrichten an
    void runSomeFrames()
    {
        for(unsigned i = 0; i < 50; i++)
            runOnce();
        BOOST_TEST_REQUIRE(error == "");
    }
    /// So schnell wie möglich bis zu diesem Spielschritt
    void runToGF(const unsigned gf)
    {
        BOOST_TEST_REQUIRE(!GAMECLIENT.IsPaused());
        GAMECLIENT.GetMainPlayer().sendMsgAsync(new GameMessage_SkipToGF(gf));
        runUntil([gf] { return GAMECLIENT.GetGFNumber() >= gf; });
    }
    void pause()
    {
        GAMECLIENT.SetPause(true);
        BOOST_TEST_REQUIRE(GAMECLIENT.IsPaused());
    }
    void resume()
    {
        GAMECLIENT.SetPause(false);
        runUntil([] { return !GAMECLIENT.IsPaused(); });
    }

    void hostGame(const MapDescription& map)
    {
        bool isHosted = false;
        for(unsigned i = 0; i < 10 && !isHosted; i++)
        {
            const CreateServerInfo csi(ServerType::Local, rttr::test::randomValue<uint16_t>(1024, 49151), "Pause");
            isHosted = GAMECLIENT.HostGame(csi, map);
        }
        BOOST_TEST_REQUIRE(isHosted);
        runUntil([] { return GAMECLIENT.GetState() == ClientState::Config; });
        GameLobbyController lobby(GAMECLIENT.GetGameLobby(), GAMECLIENT.GetMainPlayer());
        lobby.SetPlayerState(1, PlayerState::AI, AI::Info(AI::Type::Default, AI::Level::Hard));
        GAMECLIENT.Command_SetReady(true);
        lobby.StartCountdown(0);
        startLoadedGame();
    }
    void startLoadedGame()
    {
        runUntil([] { return GAMECLIENT.GetState() == ClientState::Loading; });
        GAMECLIENT.GameLoaded();
        runUntil([] { return GAMECLIENT.GetState() == ClientState::Game; });
        // Das zweite Mal, wenn die Oberfläche bereit ist
        GAMECLIENT.OnGameStart();
        BOOST_TEST_REQUIRE(game);
        BOOST_TEST_REQUIRE(game->IsStarted());
    }
    void hostNewGame()
    {
        hostGame({rttr::test::rttrBaseDir / "data/RTTR/MAPS/OTHER/AUG.SWD", MapType::OldMap});
        BOOST_TEST_REQUIRE(GAMECLIENT.GetPlayerId() == 0u);
        BOOST_TEST_REQUIRE(game->world_.IsSinglePlayer());
    }
    /// Beendet die Partie und spielt ihre Aufzeichnung bis zum Ende ab
    void playReplay()
    {
        const bfs::path replayPath = RTTRCONFIG.ExpandPath(s25::folders::replays) / GAMECLIENT.GetReplayFilename();
        game.reset();
        GAMECLIENT.Stop();
        GAMESERVER.Stop();
        BOOST_TEST_REQUIRE(GAMECLIENT.StartReplay(replayPath));
        BOOST_TEST_REQUIRE((GAMECLIENT.GetState() == ClientState::Loading));
        GAMECLIENT.GameLoaded();
        GAMECLIENT.OnGameStart();
        BOOST_TEST_REQUIRE(game->IsStarted());
        GAMECLIENT.SetPause(false);
        GAMECLIENT.skiptogf = GAMECLIENT.GetLastReplayGF() + 1;
        runUntil([this] { return replayEnded || GAMECLIENT.IsPaused(); });
        BOOST_TEST(replayAsync == "");
        BOOST_TEST(replayEnded);
    }

    GamePlayer& getPlayer() { return game->world_.GetPlayer(0); }
    /// Der erste Regler des Fensters "Militär" (Stärke der Verteidiger)
    unsigned getMilitarySetting() { return getPlayer().GetMilitarySetting(0); }
    bool sendMilitarySetting(const uint8_t value)
    {
        MilitarySettings settings;
        for(unsigned i = 0; i < settings.size(); i++)
            settings[i] = getPlayer().GetMilitarySetting(i);
        settings[0] = value;
        return GAMECLIENT.ChangeMilitary(settings);
    }
    /// Der nächste Bauplatz neben dem Hauptquartier, zu dem man eine Straße bauen kann
    MapPoint findBuildingPlace(std::vector<Direction>& route)
    {
        const GameWorld& world = game->world_;
        const MapPoint hqFlag = world.GetNeighbour(getPlayer().GetHQPos(), Direction::SouthEast);
        for(const MapPoint pt : world.GetPointsInRadius(hqFlag, 8))
        {
            const MapPoint flag = world.GetNeighbour(pt, Direction::SouthEast);
            if(!canUseBq(world.GetBQ(pt, 0), BuildingQuality::Hut) || world.CalcDistance(flag, hqFlag) < 3)
                continue;
            route = FindPathForRoad(world, flag, hqFlag, false, 20);
            if(!route.empty())
                return pt;
        }
        return MapPoint::Invalid();
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(PauseSuite, LocalGameFixture)

BOOST_AUTO_TEST_CASE(CommandsTakeEffectAtOnceAndAreReplayed)
{
    hostNewGame();
    GameWorld& world = game->world_;
    runToGF(60);
    pause();
    runSomeFrames();
    const unsigned pauseGF = GAMECLIENT.GetGFNumber();
    BOOST_TEST_REQUIRE(GAMECLIENT.AreCommandsExecutedInPause());

    // Bauen: Baustelle und Straße stehen sofort da
    std::vector<Direction> route;
    const MapPoint pt = findBuildingPlace(route);
    BOOST_TEST_REQUIRE(pt.isValid());
    const MapPoint flagPt = world.GetNeighbour(pt, Direction::SouthEast);
    const MapPoint hqPos = getPlayer().GetHQPos();
    BOOST_TEST_REQUIRE(GAMECLIENT.SetBuildingSite(pt, BuildingType::Woodcutter));
    runSomeFrames();
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(pt));
    BOOST_TEST_REQUIRE(GAMECLIENT.BuildRoad(flagPt, false, route));
    runSomeFrames();
    BOOST_TEST_REQUIRE(world.GetSpecObj<noFlag>(flagPt)->GetRoute(route.front()));
    // Abreißen und wieder aufbauen
    BOOST_TEST_REQUIRE(GAMECLIENT.DestroyBuilding(pt));
    runSomeFrames();
    BOOST_TEST_REQUIRE(!world.GetSpecObj<noBuildingSite>(pt));
    BOOST_TEST_REQUIRE(GAMECLIENT.SetBuildingSite(pt, BuildingType::Woodcutter));
    // Regler: gilt sofort
    BOOST_TEST_REQUIRE(GAMECLIENT.ChangeWareOrders(GoodType::Boards, 3));
    const uint8_t military = getMilitarySetting() == 5 ? uint8_t(4) : uint8_t(5);
    BOOST_TEST_REQUIRE(sendMilitarySetting(military));
    runSomeFrames();
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(pt));
    BOOST_TEST(getPlayer().GetWareDistribution().GetOrders(GoodType::Boards) == 3u);
    BOOST_TEST(getMilitarySetting() == military);
    // Die Zeit steht dabei still
    BOOST_TEST(GAMECLIENT.GetGFNumber() == pauseGF);

    // Nach der Pause läuft die Partie weiter, die Baustelle wird beliefert
    resume();
    runToGF(1500);
    BOOST_TEST_REQUIRE((world.GetNO(pt)->GetType() != NodalObjectType::Nothing));
    // Ein Lagerträger bringt das Baumaterial, auf der Straße steht niemand
    const auto* site = world.GetSpecObj<noBuildingSite>(pt);
    BOOST_TEST((!site || !site->GetMaterials()[0].delivered.empty() || site->GetMaterials()[0].used > 0u));
    BOOST_TEST(!world.GetSpecObj<noFlag>(flagPt)->GetRoute(route.front())->hasCarrier(0));

    // Noch eine Pause: Alles abreißen, Waren und Figuren unterwegs verlieren ihr Ziel
    pause();
    BOOST_TEST_REQUIRE(GAMECLIENT.DestroyAll());
    runSomeFrames();
    BOOST_TEST(!world.GetSpecObj<nobBaseWarehouse>(hqPos));
    BOOST_TEST(getPlayer().IsDefeated());
    // Wer besiegt ist, gibt keine Befehle mehr
    BOOST_TEST(!GAMECLIENT.SetFlag(flagPt));
    resume();
    runToGF(2000);

    playReplay();
}

BOOST_AUTO_TEST_CASE(SaveInPauseAfterCommands)
{
    hostNewGame();
    runToGF(400);
    pause();
    std::vector<Direction> route;
    const MapPoint pt = findBuildingPlace(route);
    BOOST_TEST_REQUIRE(pt.isValid());
    const MapPoint flagPt = game->world_.GetNeighbour(pt, Direction::SouthEast);
    BOOST_TEST_REQUIRE(GAMECLIENT.SetBuildingSite(pt, BuildingType::Woodcutter));
    BOOST_TEST_REQUIRE(GAMECLIENT.BuildRoad(flagPt, false, route));
    runSomeFrames();
    // Abreißen, solange der Bauarbeiter noch im Hauptquartier bereitsteht: Er wird zurückgenommen und vernichtet. Seine
    // Figur darf nicht mehr vorgemerkt sein, sonst lässt sich die Partie nicht speichern
    BOOST_TEST_REQUIRE(GAMECLIENT.DestroyBuilding(pt));
    runSomeFrames();
    const bfs::path savePath = RTTRCONFIG.ExpandPath(s25::folders::save) / "pause.sav";
    BOOST_TEST_REQUIRE(GAMECLIENT.SaveToFile(savePath));
    // Noch einmal bauen und denselben Spielstand überschreiben
    BOOST_TEST_REQUIRE(GAMECLIENT.SetBuildingSite(pt, BuildingType::Woodcutter));
    runSomeFrames();
    const unsigned pauseGF = GAMECLIENT.GetGFNumber();
    BOOST_TEST_REQUIRE(GAMECLIENT.SaveToFile(savePath));
    game.reset();
    GAMECLIENT.Stop();
    GAMESERVER.Stop();
    // Aufzeichnungen heißen nach der Sekunde, in der sie beginnen, und werden nie überschrieben
    for(const bfs::path& replay : bfs::directory_iterator(RTTRCONFIG.ExpandPath(s25::folders::replays)))
        bfs::remove(replay);

    // Der Spielstand enthält die Befehle der Pause und läuft weiter
    hostGame({savePath, MapType::Savegame});
    BOOST_TEST(GAMECLIENT.GetGFNumber() >= pauseGF);
    BOOST_TEST_REQUIRE(game->world_.GetSpecObj<noBuildingSite>(pt));
    BOOST_TEST(game->world_.GetSpecObj<noFlag>(flagPt)->GetRoute(route.front()));
    runToGF(pauseGF + 200);
    // Alles abreißen und sofort speichern
    pause();
    BOOST_TEST_REQUIRE(GAMECLIENT.DestroyAll());
    runSomeFrames();
    BOOST_TEST(GAMECLIENT.SaveToFile(RTTRCONFIG.ExpandPath(s25::folders::save) / "pause2.sav"));
    resume();
    runToGF(pauseGF + 400);

    playReplay();
}

BOOST_AUTO_TEST_CASE(OlderCommandsComeFirst)
{
    hostNewGame();
    runToGF(60);
    constexpr uint8_t older = 1, newer = 4;

    // Kurz vor der Pause gegeben: noch nicht ausgeführt, nur auf dem Weg
    BOOST_TEST_REQUIRE(sendMilitarySetting(older));
    BOOST_TEST_REQUIRE(GAMECLIENT.ChangeWareOrders(GoodType::Boards, 1));
    // Der Befehl wird beim nächsten Netzwerkschritt verschickt und wartet dann auf den übernächsten
    const unsigned sendGF = GAMECLIENT.GetGFNumber() + GAMECLIENT.GetNWFLength();
    runUntil([sendGF] { return GAMECLIENT.GetGFNumber() >= sendGF; });
    pause();
    BOOST_TEST_REQUIRE(sendMilitarySetting(newer));
    runSomeFrames();
    BOOST_TEST(getMilitarySetting() == newer);
    BOOST_TEST(getPlayer().GetWareDistribution().GetOrders(GoodType::Boards) == 1u);

    // Der ältere Befehl kommt nach der Pause nicht noch einmal
    resume();
    runToGF(GAMECLIENT.GetGFNumber() + 200);
    BOOST_TEST(getMilitarySetting() == newer);
    playReplay();
}

BOOST_AUTO_TEST_CASE(SeveralHumansWaitForTheEndOfThePause)
{
    hostNewGame();
    runToGF(60);
    pause();
    runSomeFrames();
    // Der zweite Spieler gilt für die Partie als Mensch, die KI gibt weiter seine Befehle
    game->world_.GetPlayer(1).ps = PlayerState::Occupied;
    BOOST_TEST_REQUIRE(!GAMECLIENT.AreCommandsExecutedInPause());

    const unsigned before = getMilitarySetting();
    const uint8_t first = before == 1 ? uint8_t(2) : uint8_t(1);
    const uint8_t second = before == 4 ? uint8_t(3) : uint8_t(4);
    // Befehle werden angenommen, wirken aber erst nach der Pause, in ihrer Reihenfolge
    BOOST_TEST_REQUIRE(sendMilitarySetting(first));
    BOOST_TEST_REQUIRE(GAMECLIENT.ChangeWareOrders(GoodType::Boards, 2));
    BOOST_TEST_REQUIRE(sendMilitarySetting(second));
    runSomeFrames();
    BOOST_TEST(getMilitarySetting() == before);
    BOOST_TEST(getPlayer().GetWareDistribution().GetOrders(GoodType::Boards) == 0u);

    resume();
    runToGF(GAMECLIENT.GetGFNumber() + 100);
    BOOST_TEST(getMilitarySetting() == second);
    BOOST_TEST(getPlayer().GetWareDistribution().GetOrders(GoodType::Boards) == 2u);
}

BOOST_AUTO_TEST_CASE(NoCommandsWithoutAGame)
{
    // Nach einem Verbindungsabbruch sind die Fenster noch offen, die Partie im Client ist aber schon weg
    hostNewGame();
    runToGF(60);
    game.reset();
    GAMECLIENT.Stop();
    GAMECLIENT.SetPause(true);
    BOOST_TEST(!GAMECLIENT.AreCommandsExecutedInPause());
    BOOST_TEST(!GAMECLIENT.SetFlag(MapPoint(10, 10)));
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Game.h"
#include "ILocalGameState.h"
#include "Replay.h"
#include "ai/AIPlayer.h"
#include "gameTypes/AIInfo.h"
#include "gameTypes/BuildingType.h"
#include <boost/filesystem.hpp>
#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

class GameWorld;
class GlobalGameSettings;
namespace civ {
class WareGuide;
} // namespace civ
class EventManager;

/// Zivilisationsmodus: prüft jede Spielminute, ob sich Zahlen widersprechen, die der Spieler sieht
/// (civ::WareGuide::FindContradictions), und schreibt jeden Widerspruch als „WIDERSPRUCH“ in die Ausgabe
class NumberCheck
{
public:
    explicit NumberCheck(const GameWorld& world);
    ~NumberCheck();
    void RunGF(unsigned gf);
    /// Zum Schluss: wie viele es waren
    void PrintSummary() const;

private:
    const GameWorld& world_;
    std::unique_ptr<civ::WareGuide> guide_;
    /// Je Spieler: so oft hatte seine Gesamtverteilung beim letzten Mal schon gerechnet
    std::vector<unsigned> numUpdates_;
    unsigned numChecks_ = 0, numContradictions_ = 0;
};

/// Zivilisationsmodus: merkt sich, welche Gebäude nichts leisten, und warum. Zum Schluss eine Tabelle: Gebäude, die auf
/// Eingänge warten oder nie etwas hergestellt haben. So fallen Regeln auf, die für sich richtig gerechnet sind, aber im
/// Spiel keinen Sinn ergeben (Nutzer 2026-12-29). Beispiel: ein AdobeProducer ohne Fibers
class IdleCheck
{
public:
    explicit IdleCheck(const GameWorld& world);
    void RunGF(unsigned gf);
    void PrintSummary() const;

private:
    /// Ein Gebäude: Spieler, Ort, Zeit der Fertigstellung
    using Key = std::tuple<unsigned, unsigned, unsigned>;
    struct Building
    {
        BuildingType type;
        /// Minuten mit Arbeiter und nicht angehalten, davon ohne einen vollständigen Satz Eingänge
        unsigned minutes = 0, waiting = 0;
        /// Alter in Minuten bei der ersten Ware
        std::optional<unsigned> firstWare;
        /// Je Eingang: Minuten, in denen er leer war, während es wartete
        std::map<std::string, unsigned> missing;
    };
    /// Bewohner je Minute: alle, und wer von zu Hause über die Straßen kein Lager erreicht (er bekommt keine Waren)
    uint64_t residentMinutes_ = 0, residentMinutesWithoutStore_ = 0;
    const GameWorld& world_;
    std::map<Key, Building> buildings_;
};

/// Speichert das Spiel ohne Nebel des Krieges
void saveGame(const Game& game, const boost::filesystem::path& path, const std::string& mapName);

/// Run an ai-only game without user-interface.
class HeadlessGame
{
public:
    HeadlessGame(const GlobalGameSettings& ggs, const boost::filesystem::path& map, const std::vector<AI::Info>& ais,
                 const boost::filesystem::path& luaPath = {});
    ~HeadlessGame();

    void Run(unsigned maxGF = std::numeric_limits<unsigned>::max());
    void Close();

    void RecordReplay(const boost::filesystem::path& path, unsigned random_init);
    void SaveGame(const boost::filesystem::path& path) const;

private:
    void PrintState();
    /// Civilization mode: Workshops and custom wares per player
    void PrintCivSummary();

    struct LocalState : ILocalGameState
    {
        unsigned GetPlayerId() const override { return 0; }
        bool IsHost() const override { return true; }
        std::string FormatGFTime(unsigned) const override { return ""; }
        void SystemChat(const std::string&) override {}
    };

    LocalState localState_;
    boost::filesystem::path map_;
    Game game_;
    GameWorld& world_;
    EventManager& em_;
    std::vector<std::unique_ptr<AIPlayer>> players_;

    Replay replay_;
    boost::filesystem::path replayPath_;
    boost::filesystem::path luaPath_;

    unsigned lastReportGf_ = 0;
    std::chrono::steady_clock::time_point gameStartTime_;
};

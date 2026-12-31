// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HeadlessGame.h"
#include "BuildingRegister.h"
#include "EconomyStatistics.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PlayerInfo.h"
#include "RttrForeachPt.h"
#include "Savegame.h"
#include "SenseCheck.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/Identifiers.h"
#include "civ/Knowledge.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareGuide.h"
#include "factories/AIFactory.h"
#include "helpers/EnumRange.h"
#include "network/PlayerGameCommands.h"
#include "world/GameWorld.h"
#include "world/MapLoader.h"
#include "nodeObjs/noDeposit.h"
#include "gameTypes/BuildingCount.h"
#include "gameTypes/MapInfo.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "s25util/colors.h"
#include <boost/nowide/iostream.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sstream>
#ifdef WIN32
#    include "Windows.h"
#endif

std::vector<PlayerInfo> GeneratePlayerInfo(const std::vector<AI::Info>& ais);
std::string ToString(const std::chrono::milliseconds& time);
std::string HumanReadableNumber(unsigned num);

namespace bfs = boost::filesystem;
namespace bnw = boost::nowide;

using bfs::canonical;

#ifdef WIN32
HANDLE setupStdOut();
#endif

#if defined(__MINGW32__) && !defined(__clang__)
void printConsole(const char* fmt, ...) __attribute__((format(gnu_printf, 1, 2)));
#elif defined __GNUC__
void printConsole(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#else
void printConsole(const char* fmt, ...);
#endif

HeadlessGame::HeadlessGame(const GlobalGameSettings& ggs, const bfs::path& map, const std::vector<AI::Info>& ais,
                           const bfs::path& luaPath)
    : map_(map), game_(ggs, std::make_unique<EventManager>(0), GeneratePlayerInfo(ais)), world_(game_.world_),
      em_(*static_cast<EventManager*>(game_.em_.get()))
{
    MapLoader loader(world_);
    if(!loader.Load(map))
        throw std::runtime_error("Could not load " + map.string());
    MapLoader::SetupResources(world_);

    if(!luaPath.empty())
    {
        if(!loader.LoadLuaScript(game_, localState_, luaPath))
            throw std::runtime_error("Failed to load Lua script: " + luaPath.string());
        world_.GetLua().setSuppressStdout(true);
        luaPath_ = luaPath;
        bnw::cout << "Lua script loaded: " << luaPath << '\n';
    }

    players_.clear();
    for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
        players_.push_back(AIFactory::Create(world_.GetPlayer(playerId).aiInfo, playerId, world_));

    world_.InitAfterLoad();
}

HeadlessGame::~HeadlessGame()
{
    Close();
}

void HeadlessGame::Run(unsigned maxGF)
{
    AsyncChecksum checksum;
    gameStartTime_ = std::chrono::steady_clock::now();
    auto nextReport = gameStartTime_ + std::chrono::seconds(1);

    game_.Start(false);
    NumberCheck numberCheck(world_);
    IdleCheck idleCheck(world_);
    SenseCheck senseCheck(world_);
    senseCheck.PrintMap();

    while(em_.GetCurrentGF() < maxGF && !game_.IsGameFinished())
    {
        // In the actual game, the network frame intervall is based on ping (highest_ping < NFW-length < 20*gf_length).
        bool isnfw = em_.GetCurrentGF() % 20 == 0;

        if(isnfw)
        {
            if(replay_.IsRecording())
                checksum = AsyncChecksum::create(game_);
            for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
            {
                world_.GetPlayer(playerId);
                AIPlayer* player = players_[playerId].get();
                PlayerGameCommands cmds;
                cmds.gcs = player->FetchGameCommands();

                if(replay_.IsRecording() && !cmds.gcs.empty())
                {
                    cmds.checksum = checksum;
                    replay_.AddGameCommand(em_.GetCurrentGF(), playerId, cmds);
                }

                for(const gc::GameCommandPtr& gc : cmds.gcs)
                    gc->Execute(world_, player->GetPlayerId());
            }
        }

        for(auto& player : players_)
            player->RunGF(em_.GetCurrentGF(), isnfw);

        game_.RunGF();
        numberCheck.RunGF(em_.GetCurrentGF());
        idleCheck.RunGF(em_.GetCurrentGF());
        senseCheck.RunGF(em_.GetCurrentGF());

        if(replay_.IsRecording())
            replay_.UpdateLastGF(em_.GetCurrentGF());

        if(std::chrono::steady_clock::now() > nextReport)
        {
            nextReport += std::chrono::seconds(1);
            PrintState();
        }
    }
    PrintState();
    PrintCivSummary();
    numberCheck.PrintSummary();
    idleCheck.PrintSummary();
    senseCheck.PrintSummary();
}

void HeadlessGame::PrintCivSummary()
{
    if(!civ::isEnabled(world_))
        return;
    // Workshops (built/sites) and wares in the inventory per player, e.g. to check new workshops of the lua files
    const civ::Content& content = world_.GetTechTree().GetContent();
    printConsole("Werkstaetten (fertig/Baustellen) und Waren des Zivilisationsmodus:\n");
    for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
    {
        const GamePlayer& player = world_.GetPlayer(playerId);
        const BuildingCount count = player.GetBuildingRegister().GetBuildingNums();
        std::string line;
        for(unsigned i = 0; i < content.GetNumBuildings(); ++i)
        {
            const BuildingType bld = getCustomBuilding(i);
            line += " " + content.GetBuilding(bld)->name + " " + std::to_string(count.buildings[bld]) + "/"
                    + std::to_string(count.buildingSites[bld]);
        }
        line += " |";
        for(unsigned i = 0; i < content.GetNumWares(); ++i)
        {
            const GoodType good = getCustomGood(i);
            line += " " + content.GetWare(good)->name + " " + std::to_string(player.GetInventory()[good]);
        }
        // Nicht über printConsole: Sein Puffer hat 512 Zeichen, längere Zeilen fielen weg
        std::string name = player.name;
        name.resize(std::max<size_t>(name.size(), 22u), ' ');
        bnw::cout << "  " << name << line << '\n';
    }

    // Nachwachsende Vorkommen (regrow in mapobjects.lua) und Fischgründe der ganzen Karte
    struct RegrowCount
    {
        unsigned full = 0, partly = 0, empty = 0;
        void Add(const unsigned amount, const unsigned fullAmount)
        {
            ++(amount == 0 ? empty : amount < fullAmount ? partly : full);
        }
    };
    std::vector<RegrowCount> deposits(content.GetMapObjects().size());
    RegrowCount fishGrounds;
    RTTR_FOREACH_PT(MapPoint, world_.GetSize())
    {
        const auto* deposit = world_.GetSpecObj<noDeposit>(pt);
        if(deposit && deposit->Regrows())
            deposits[deposit->GetObjectIdx()].Add(deposit->GetAmount(), deposit->GetFullAmount());
        if(world_.GetNode(pt).resources.getType() == ResourceType::Fish)
            fishGrounds.Add(civ::getFish(world_, pt), civ::FISH_PER_NODE);
    }
    const auto print = [](const std::string& name, const RegrowCount& count) {
        bnw::cout << " " << name << " " << count.full << "/" << count.partly << "/" << count.empty;
    };
    bnw::cout << "Nachwachsende Vorkommen der Karte (voll/teilweise geerntet/leer):\n ";
    print("Fischgruende", fishGrounds);
    for(unsigned i = 0; i < deposits.size(); ++i)
    {
        if(deposits[i].full + deposits[i].partly + deposits[i].empty > 0)
            print(content.GetMapObject(i)->name, deposits[i]);
    }
    bnw::cout << '\n';
}

void HeadlessGame::Close()
{
    bnw::cout << '\n';

    if(replay_.IsRecording())
    {
        replay_.StopRecording();
        bnw::cout << "Replay written to " << canonical(replayPath_) << '\n';
    }

    replay_.Close();
}

void HeadlessGame::RecordReplay(const bfs::path& path, unsigned random_init)
{
    // Remove old replay
    bfs::remove(path);

    replayPath_ = path;

    MapInfo mapInfo;
    mapInfo.filepath = map_;
    mapInfo.mapData.CompressFromFile(mapInfo.filepath, &mapInfo.mapChecksum);
    mapInfo.type = MapType::OldMap;

    if(!luaPath_.empty() && bfs::exists(luaPath_))
    {
        mapInfo.luaFilepath = luaPath_;
        mapInfo.luaData.CompressFromFile(luaPath_, &mapInfo.luaChecksum);
    }

    for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
        replay_.AddPlayer(world_.GetPlayer(playerId));
    replay_.ggs = game_.ggs_;
    if(!replay_.StartRecording(path, mapInfo, random_init))
        throw std::runtime_error("Replayfile could not be opened!");
}

void saveGame(const Game& game, const bfs::path& path, const std::string& mapName)
{
    // Remove old savegame
    bfs::remove(path);

    Savegame save;
    for(unsigned playerId = 0; playerId < game.world_.GetNumPlayers(); ++playerId)
        save.AddPlayer(game.world_.GetPlayer(playerId));
    save.ggs = game.ggs_;
    save.ggs.exploration = Exploration::Disabled; // no FOW
    save.start_gf = game.em_->GetCurrentGF();
    save.sgd.MakeSnapshot(game);
    save.Save(path, mapName);

    bnw::cout << "Savegame written to " << canonical(path) << '\n';
}

void HeadlessGame::SaveGame(const bfs::path& path) const
{
    saveGame(game_, path, "AI Battle");
}

NumberCheck::NumberCheck(const GameWorld& world) : world_(world)
{
    if(civ::isEnabled(world))
        guide_ = std::make_unique<civ::WareGuide>(world);
}
NumberCheck::~NumberCheck() = default;

void NumberCheck::RunGF(const unsigned gf)
{
    if(!guide_)
        return;
    // Jede sechste Rechnung der Gesamtverteilung (einmal je Minute), gleich danach: Dann sind alle Zahlen aus demselben
    // Augenblick, und schon ein kleiner Unterschied ist ein Fehler
    constexpr unsigned CHECK_EVERY = 6;
    numUpdates_.resize(world_.GetNumPlayers());
    for(unsigned i = 0; i < world_.GetNumPlayers(); ++i)
    {
        const GamePlayer& player = world_.GetPlayer(i);
        if(!player.isUsed())
            continue;
        const unsigned numUpdates = player.GetWareDistribution().GetNumUpdates();
        if(numUpdates == numUpdates_[i])
            continue;
        numUpdates_[i] = numUpdates;
        if(numUpdates % CHECK_EVERY != 0)
            continue;
        ++numChecks_;
        for(const std::string& text : guide_->FindContradictions(player))
        {
            ++numContradictions_;
            bnw::cout << "WIDERSPRUCH player " << i << ", GF " << gf << ": " << text << '\n';
        }
    }
}

void NumberCheck::PrintSummary() const
{
    if(guide_)
        bnw::cout << "Selbstprüfung der Zahlen: " << numChecks_ << " Prüfungen, " << numContradictions_
                  << " Widersprüche\n";
}

IdleCheck::IdleCheck(const GameWorld& world) : world_(world) {}

void IdleCheck::RunGF(const unsigned gf)
{
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    if(!civ::isEnabled(world_) || gf % gfsPerMinute != 0)
        return;
    for(unsigned i = 0; i < world_.GetNumPlayers(); ++i)
    {
        const GamePlayer& player = world_.GetPlayer(i);
        if(!player.isUsed())
            continue;
        const civ::Population& population = player.GetPopulation();
        for(const auto& dwelling : population.GetDwellings())
        {
            residentMinutes_ += dwelling->GetNumResidents();
            if(!population.GetStoreDistance(*dwelling))
                residentMinutesWithoutStore_ += dwelling->GetNumResidents();
        }
        for(const auto type : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(type))
                continue;
            for(const nobUsual* bld : player.GetBuildingRegister().GetBuildings(type))
            {
                Building& entry =
                  buildings_.try_emplace({i, world_.GetIdx(bld->GetPos()), bld->GetFinishedGF()}, Building{type})
                    .first->second;
                if(!bld->HasWorker() || bld->IsProductionStopped())
                    continue;
                ++entry.minutes;
                if(!entry.firstWare && bld->GetWorkTotals().produced > 0)
                    entry.firstWare = (gf - bld->GetFinishedGF()) / gfsPerMinute;
                if(bld->GetWorkMode() != WorkTimeMeasure::Mode::WaitingForInputs)
                    continue;
                ++entry.waiting;
                const auto& inputs = BLD_WORK_DESC[type].inputs;
                for(unsigned k = 0; k < inputs.size(); ++k)
                {
                    if(!inputs[k].wares.empty() && bld->GetNumWares(k) == 0 && !inputs[k].fertilizer
                       && !inputs[k].surplusOnly)
                        ++entry.missing[civ::getIdentifier(inputs[k].wares.front())];
                }
            }
        }
    }
}

void IdleCheck::PrintSummary() const
{
    if(buildings_.empty())
        return;
    struct Sum
    {
        unsigned number = 0, minutes = 0, waiting = 0, never = 0, mostlyWaiting = 0, late = 0;
        std::map<std::string, unsigned> missing;
        /// Je Spieler: Gebäude, die nie etwas hergestellt haben
        std::map<unsigned, unsigned> neverOf;
    };
    // „Nie“ und „meistens“ zählen nur Gebäude, die mindestens so lange arbeiten sollten
    constexpr unsigned MIN_MINUTES = 20;
    std::map<BuildingType, Sum> sums;
    for(const auto& [key, bld] : buildings_)
    {
        Sum& sum = sums[bld.type];
        ++sum.number;
        sum.minutes += bld.minutes;
        sum.waiting += bld.waiting;
        if(bld.minutes >= MIN_MINUTES)
        {
            if(!bld.firstWare)
            {
                ++sum.never;
                ++sum.neverOf[std::get<0>(key)];
            }
            sum.mostlyWaiting += bld.waiting * 2u > bld.minutes ? 1u : 0u;
            sum.late += bld.firstWare && *bld.firstWare >= MIN_MINUTES ? 1u : 0u;
        }
        for(const auto& [name, count] : bld.missing)
            sum.missing[name] += count;
    }
    bnw::cout << "Bewohner ohne Lager in Reichweite: "
              << residentMinutesWithoutStore_ * 100u / std::max<uint64_t>(1u, residentMinutes_) << "% der Zeit\n";
    std::vector<std::pair<BuildingType, Sum>> sorted(sums.begin(), sums.end());
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.second.waiting > rhs.second.waiting; });
    bnw::cout << "Leerlauf (Gebäude; Soll-Minuten; davon auf Eingänge gewartet; ab " << MIN_MINUTES
              << " Soll-Minuten: nie etwas hergestellt, erste Ware erst nach " << MIN_MINUTES
              << " Minuten, über die Hälfte gewartet; Minuten je fehlendem Eingang):\n";
    for(const auto& [type, sum] : sorted)
    {
        if(sum.waiting == 0 && sum.never == 0)
            continue;
        bnw::cout << "  LEERLAUF " << civ::getIdentifier(type) << ": " << sum.number << "; " << sum.minutes << "; "
                  << sum.waiting * 100u / std::max(1u, sum.minutes) << "%; nie " << sum.never << ", spaet " << sum.late
                  << ", meist " << sum.mostlyWaiting << ";";
        for(const auto& [player, count] : sum.neverOf)
            bnw::cout << " player " << player << ": " << count << " nie;";
        for(const auto& [name, count] : sum.missing)
            bnw::cout << " " << name << " " << count;
        bnw::cout << "\n";
    }
}

std::string ToString(const std::chrono::milliseconds& time)
{
    char buffer[90];
    const auto hours = std::chrono::duration_cast<std::chrono::hours>(time);
    const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(time % std::chrono::hours(1));
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(time % std::chrono::minutes(1));
    snprintf(buffer, std::size(buffer), "%03ld:%02ld:%02ld", static_cast<long int>(hours.count()),
             static_cast<long int>(minutes.count()), static_cast<long int>(seconds.count()));
    return std::string(buffer);
}

std::string HumanReadableNumber(unsigned num)
{
    std::stringstream ss;
    ss.imbue(std::locale(""));
    ss << std::fixed << num;
    return ss.str();
}

void HeadlessGame::PrintState()
{
    static bool first_run = true;
    if(first_run)
        first_run = false;
    else
    {
        const unsigned numCivLines = civ::isEnabled(world_) ? 1 + world_.GetNumPlayers() : 0;
        printConsole("\x1b[%dA", 8 + world_.GetNumPlayers() + numCivLines); // Move cursor back up
    }

    printConsole("┌───────────────┬───────────────────────┬───────────────────────┬────────────────┐\n");
    printConsole(
      "│ GF %10s │ Game Clock  %s │ Wall Clock  %s │ %7s GF/sec │\n", HumanReadableNumber(em_.GetCurrentGF()).c_str(),
      ToString(SPEED_GF_LENGTHS[GameSpeed::Normal] * em_.GetCurrentGF()).c_str(), // elapsed time
      ToString(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - gameStartTime_))
        .c_str(),                                                       // wall clock
      HumanReadableNumber(em_.GetCurrentGF() - lastReportGf_).c_str()); // GF per second
    printConsole("└───────────────┴───────────────────────┴───────────────────────┴────────────────┘\n");
    printConsole("\n");
    printConsole("┌────────────────────────┬─────────────────┬─────────────┬───────────┬───────────┐\n");
    printConsole("│ Player                 │ Country         │ Buildings   │ Military  │ Gold      │\n");
    printConsole("├────────────────────────┼─────────────────┼─────────────┼───────────┼───────────┤\n");
    for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
    {
        const GamePlayer& player = world_.GetPlayer(playerId);
        printConsole("│ %s%-22s%s │ %15s │ %11s │ %9s │ %9s │\n", player.IsDefeated() ? "\x1b[9m" : "",
                     player.name.c_str(), player.IsDefeated() ? "\x1b[29m" : "",
                     HumanReadableNumber(player.GetStatisticCurrentValue(StatisticType::Country)).c_str(),
                     HumanReadableNumber(player.GetStatisticCurrentValue(StatisticType::Buildings)).c_str(),
                     HumanReadableNumber(player.GetStatisticCurrentValue(StatisticType::Military)).c_str(),
                     HumanReadableNumber(player.GetStatisticCurrentValue(StatisticType::Gold)).c_str());
    }
    printConsole("└────────────────────────┴─────────────────┴─────────────┴───────────┴───────────┘\n");

    // Civilization mode: Research state
    if(civ::isEnabled(world_))
    {
        printConsole("Forschung (von %u Technologien):\x1b[K\n", world_.GetTechTree().size());
        for(unsigned playerId = 0; playerId < world_.GetNumPlayers(); ++playerId)
        {
            const GamePlayer& player = world_.GetPlayer(playerId);
            const civ::PlayerResearch& research = player.GetResearch();
            const auto& current = research.GetCurrent();
            // Knowledge points: available/total per kind
            const civ::KnowledgePoints total = civ::calcTotalKnowledge(player);
            const civ::KnowledgePoints available = civ::calcAvailableKnowledge(player);
            std::string knowledge;
            for(const auto type : helpers::enumRange<civ::KnowledgeType>())
            {
                knowledge += " " + std::string(civ::getShortName(type)) + " " + civ::formatKnowledge(available[type])
                             + "/" + civ::formatKnowledge(total[type]);
            }
            printConsole("  %-22s %3u erforscht, aktuell: %-16s WP:%s\x1b[K\n", player.name.c_str(),
                         research.GetNumResearched(), current ? world_.GetTechTree().get(*current).name.c_str() : "-",
                         knowledge.c_str());
        }
    }

    lastReportGf_ = em_.GetCurrentGF();
}

std::vector<PlayerInfo> GeneratePlayerInfo(const std::vector<AI::Info>& ais)
{
    std::vector<PlayerInfo> ret;
    for(const AI::Info& ai : ais)
    {
        PlayerInfo pi;
        pi.ps = PlayerState::Occupied;
        pi.aiInfo = ai;
        switch(ai.type)
        {
            case AI::Type::Default: pi.name = "AIJH " + std::to_string(ret.size()); break;
            case AI::Type::Dummy:
            default: pi.name = "Dummy " + std::to_string(ret.size()); break;
        }
        pi.nation = Nation::Romans;
        pi.team = Team::None;
        pi.color = PLAYER_COLORS[ret.size() % PLAYER_COLORS.size()];
        ret.push_back(pi);
    }
    return ret;
}

#ifdef WIN32
HANDLE setupStdOut()
{
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleMode(h, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    SetConsoleOutputCP(65001);
    return h;
}
#endif

void printConsole(const char* fmt, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    const int len = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if(len > 0 && (size_t)len < sizeof(buffer))
    {
#ifdef WIN32
        static auto h = setupStdOut();
        WriteConsoleA(h, buffer, len, 0, 0);
#else
        bnw::cout << buffer;
#endif
    }
}

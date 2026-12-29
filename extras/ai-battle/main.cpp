// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlobalGameSettings.h"
#include "HeadlessGame.h"
#include "PlayerInfo.h"
#include "QuickStartGame.h"
#include "ReplayPlayer.h"
#include "RTTR_Version.h"
#include "Replay.h"
#include "RttrConfig.h"
#include "addons/Addon.h"
#include "addons/AddonBool.h"
#include "addons/AddonList.h"
#include "addons/const_addons.h"
#include "ai/random.h"
#include "files.h"
#include "mapGenerator/MapSettings.h"
#include "mapGenerator/RandomMap.h"
#include "random/Random.h"
#include "gameTypes/MapInfo.h"
#include "s25util/StringConversion.h"
#include "s25util/System.h"

#include <boost/filesystem.hpp>
#include <boost/nowide/args.hpp>
#include <boost/nowide/filesystem.hpp>
#include <boost/nowide/iostream.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/ini_parser.hpp>
#include <iomanip>
#if BOOST_VERSION >= 109000
#    include <optional>
using std::optional;
#else
#    include <boost/optional.hpp>
using boost::optional;
#endif

namespace bnw = boost::nowide;
namespace bfs = boost::filesystem;
namespace po = boost::program_options;

static void loadAddonsFromIni(GlobalGameSettings& ggs, const bfs::path& iniPath)
{
    if(!bfs::exists(iniPath))
        throw std::runtime_error("Settings file not found: " + iniPath.string());

    boost::property_tree::ptree tree;
    boost::property_tree::read_ini(iniPath.string(), tree);

    const auto addons = tree.get_child_optional("addons");
    if(!addons)
    {
        bnw::cout << "Note: no [addons] section in " << iniPath << ", using defaults.\n";
        return;
    }

    unsigned loaded = 0;
    for(const auto& entry : *addons)
    {
        try
        {
            const auto id = static_cast<AddonId>(s25util::fromStringClassic<unsigned>(entry.first));
            const auto v = entry.second.get_value<unsigned>();
            ggs.setSelection(id, v);
            ++loaded;
        } catch(const std::exception&)
        {
            // Unknown or invalid entry - skip silently
        }
    }
    bnw::cout << "Loaded " << loaded << " addon settings from " << iniPath << '\n';
}

int main(int argc, char** argv)
{
    bnw::nowide_filesystem();
    bnw::args _(argc, argv);

    optional<std::string> replay_path;
    optional<std::string> savegame_path;
    optional<std::string> lua_path;
    optional<std::string> settings_path;
    optional<std::string> from_replay;
    unsigned random_init = static_cast<unsigned>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    unsigned random_ai_init = random_init;

    po::options_description desc("Allowed options");
    // clang-format off
    desc.add_options()
        ("help,h", "Show help")
        ("map,m", po::value<std::string>(),"Map to load")
        ("random-map", po::value<unsigned>(),"Generate a random map of this size (e.g. 512) for the AI players instead of --map")
        ("map-seed", po::value<uint32_t>()->default_value(1),"Seed of the random map (--random-map)")
        ("from-replay", po::value(&from_replay),"Replay to take the map and the game settings (addons, objective, wares) from instead of --map")
        ("play-replay", po::value<std::string>(),"Play the recorded commands of a replay (no AI game, --ai not needed), e.g. to find a crash")
        ("replay-ais", "With --play-replay: the AI players of the replay run as in the game (their commands are not used)")
        ("ignore-checksums", "With --play-replay: go on when the game differs from the recorded one (changed rules)")
        ("ai", po::value<std::vector<std::string>>()->required(),"AI player(s) to add (aijh | dummy)")
        ("objective", po::value<std::string>()->default_value("domination"),"domination(default) | conquer")
        ("wares", po::value<std::string>()->default_value("normal"),"Starting wares: vlow | low | normal (default) | alot")
        ("settings", po::value(&settings_path),"INI file with an [addons] section to configure addon settings (optional)")
        ("replay", po::value(&replay_path),"Filename to write replay to (optional)")
        ("save", po::value(&savegame_path),"Filename to write savegame to (optional)")
        ("lua", po::value(&lua_path),"Lua script to execute during the game (optional)")
        ("random_init", po::value(&random_init),"Seed value for the random number generator (optional)")
        ("random_ai_init", po::value(&random_ai_init),"Seed value for the AI random number generator (optional)")
        ("maxGF", po::value<unsigned>()->default_value(std::numeric_limits<unsigned>::max()),"Maximum number of game frames to run (optional)")
        ("version", "Show version information and exit")
        ;
    // clang-format on

    const auto printHelp = [&](std::ostream& os) {
        os << desc
           << "\nNote: path arguments support the <RTTR_USERDATA> placeholder "
              "(game data folder: SAVES, REPLAYS, MAPS, PRESETS)."
           << std::endl;
    };

    if(argc == 1)
    {
        printHelp(bnw::cerr);
        return 1;
    }

    po::variables_map options;
    try
    {
        po::store(po::command_line_parser(argc, argv).options(desc).run(), options);

        if(options.count("help"))
        {
            printHelp(bnw::cout);
            return 0;
        }
        if(options.count("version"))
        {
            bnw::cout << rttr::version::GetTitle() << " v" << rttr::version::GetVersion() << "-"
                      << rttr::version::GetRevision() << std::endl
                      << "Compiled with " << System::getCompilerName() << " for " << System::getOSName() << std::endl;
            return 0;
        }

        if(options.count("play-replay"))
        {
            RTTRCONFIG.Init();
            return playReplay(
              RTTRCONFIG.ExpandPath(options["play-replay"].as<std::string>()), options["maxGF"].as<unsigned>(),
              options.count("replay-ais") > 0,
              options.count("save") ? RTTRCONFIG.ExpandPath(*options["save"].as<optional<std::string>>()) : bfs::path(),
              options.count("ignore-checksums") > 0);
        }
        po::notify(options);
    } catch(const std::exception& e)
    {
        bnw::cerr << "Error: " << e.what() << std::endl;
        printHelp(bnw::cerr);
        return 1;
    }

    try
    {
        // We print arguments and seed in order to be able to reproduce crashes.
        for(int i = 0; i < argc; ++i)
            bnw::cout << argv[i] << " ";
        bnw::cout << std::endl;
        bnw::cout << "random_init: " << random_init << std::endl;
        bnw::cout << "random_ai_init: " << random_ai_init << std::endl;
        bnw::cout << std::endl;

        RTTRCONFIG.Init();
        RANDOM.Init(random_init);
        AI::getRandomGenerator().seed(random_ai_init);

        const std::vector<AI::Info> ais = ParseAIOptions(options["ai"].as<std::vector<std::string>>());

        GlobalGameSettings ggs;
        bfs::path mapPath;
        if(from_replay)
        {
            // The map and the settings of a recorded game: the same game with AI players only
            const bfs::path replayPath = RTTRCONFIG.ExpandPath(*from_replay);
            Replay replay;
            if(!replay.LoadHeader(replayPath))
                throw std::runtime_error("Could not read the replay " + replayPath.string() + ": "
                                         + replay.GetLastErrorMsg());
            MapInfo mapInfo;
            if(!replay.LoadGameData(mapInfo))
                throw std::runtime_error("Could not read the game data of the replay: " + replay.GetLastErrorMsg());
            if(mapInfo.savegame)
                throw std::runtime_error("The replay starts from a savegame, not from a map");
            mapPath = bfs::temp_directory_path() / ("ai-battle-" + replayPath.stem().string() + ".map");
            if(!mapInfo.mapData.DecompressToFile(mapPath))
                throw std::runtime_error("Could not write the map of the replay to " + mapPath.string());
            ggs = replay.ggs;
            bnw::cout << "Map and settings from replay " << replayPath << " (map " << replay.GetMapName()
                      << "), players there:" << std::endl;
            for(unsigned i = 0; i < replay.GetNumPlayers(); ++i)
                bnw::cout << "  " << i << ": " << replay.GetPlayer(i).name << std::endl;
        } else if(options.count("random-map"))
        {
            // A map of the map generator (climate, zones) with a HQ for every AI player
            rttr::mapGenerator::MapSettings mapSettings;
            mapSettings.numPlayers = static_cast<unsigned>(ais.size());
            mapSettings.size = MapExtent::all(static_cast<MapCoord>(options["random-map"].as<unsigned>()));
            mapSettings.seed = options["map-seed"].as<uint32_t>();
            mapSettings.MakeValid();
            mapPath = bfs::temp_directory_path()
                      / ("ai-battle-random-" + std::to_string(mapSettings.seed) + "-"
                         + std::to_string(options["random-map"].as<unsigned>()) + ".swd");
            const uint32_t seed = rttr::mapGenerator::CreateRandomMap(mapPath, mapSettings);
            bnw::cout << "Random map " << mapPath << " (seed " << seed << ")" << std::endl;
        } else if(options.count("map"))
            mapPath = RTTRCONFIG.ExpandPath(options["map"].as<std::string>());
        else
        {
            bnw::cerr << "Error: --map, --random-map or --from-replay is required" << std::endl;
            return 1;
        }

        const auto objective = options["objective"].as<std::string>();
        if(from_replay && options["objective"].defaulted())
        {
            // From the replay
        } else if(objective == "domination")
            ggs.objective = GameObjective::TotalDomination;
        else if(objective == "conquer")
            ggs.objective = GameObjective::Conquer3_4;
        else
        {
            bnw::cerr << "unknown objective: " << objective << std::endl;
            return 1;
        }

        const auto wares = options["wares"].as<std::string>();
        if(from_replay && options["wares"].defaulted())
        {
            // From the replay
        } else if(wares == "vlow")
            ggs.startWares = StartWares::VLow;
        else if(wares == "low")
            ggs.startWares = StartWares::Low;
        else if(wares == "normal")
            ggs.startWares = StartWares::Normal;
        else if(wares == "alot")
            ggs.startWares = StartWares::ALot;
        else
        {
            bnw::cerr << "Unknown wares value: " << wares << std::endl;
            return 1;
        }

        if(settings_path)
        {
            loadAddonsFromIni(ggs, RTTRCONFIG.ExpandPath(*settings_path));

            bnw::cout << "settings: " << RTTRCONFIG.ExpandPath(*settings_path) << std::endl;
            bnw::cout << "addon selections (non-default only):" << std::endl;
            for(unsigned i = 0; i < ggs.getNumAddons(); ++i)
            {
                unsigned status = 0;
                const Addon* addon = ggs.getAddon(i, status);
                if(addon && status != addon->getDefaultStatus())
                {
                    bnw::cout << "  [0x" << std::hex << std::setw(8) << std::setfill('0')
                              << static_cast<unsigned>(addon->getId()) << std::dec << "] " << addon->getName() << " = ";
                    if(const auto* listAddon = dynamic_cast<const AddonList*>(addon))
                        bnw::cout << listAddon->getOptionName(status);
                    else if(dynamic_cast<const AddonBool*>(addon))
                        bnw::cout << (status ? "True" : "False");
                    else
                        bnw::cout << status;
                    bnw::cout << std::endl;
                }
            }
        }

        // The addon tears down buildings of the local player of the game client, which does not exist here (all
        // players are AI players, the AI tears down its own buildings)
        if(ggs.isEnabled(AddonId::DEMOLISH_BLD_WO_RES))
        {
            ggs.setSelection(AddonId::DEMOLISH_BLD_WO_RES, 0);
            bnw::cout << "Addon \"demolish buildings without resources\" switched off (only for the local player)"
                      << std::endl;
        }
        HeadlessGame game(ggs, mapPath, ais, lua_path ? RTTRCONFIG.ExpandPath(*lua_path) : bfs::path{});
        if(replay_path)
            game.RecordReplay(RTTRCONFIG.ExpandPath(*replay_path), random_init);

        game.Run(options["maxGF"].as<unsigned>());
        game.Close();
        if(savegame_path)
            game.SaveGame(RTTRCONFIG.ExpandPath(*savegame_path));
    } catch(const std::exception& e)
    {
        bnw::cerr << e.what() << std::endl;
        return 1;
    }

    return 0;
}

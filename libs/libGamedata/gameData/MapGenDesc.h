// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Curve.h"
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kaguya {
class LuaTable;
} // namespace kaguya

/// Data of the random map generator ("Welt"): climate, zones with plants and animals, resource rules.
/// Read from lua (data/RTTR/gamedata/world/mapgen.lua), used by rttr::mapGenerator.

/// Inclusive range [minimum, maximum] of a value in percent (0..100)
struct MapGenRange
{
    uint8_t minimum = 0;
    uint8_t maximum = 100;
    bool contains(unsigned value) const { return value >= minimum && value <= maximum; }
};

/// Climate condition. All values are percentages:
/// temperature 0 = coldest, 100 = hottest; humidity 0 = driest, 100 = wettest;
/// height 0 = sea level, 100 = highest point of the map
struct MapGenClimate
{
    MapGenRange temperature, humidity, height;
    bool matches(unsigned temperatureValue, unsigned humidityValue, unsigned heightValue) const
    {
        return temperature.contains(temperatureValue) && humidity.contains(humidityValue)
               && height.contains(heightValue);
    }
};

/// Weighted list of names (tree species or animal species)
using MapGenWeights = std::vector<std::pair<std::string, unsigned>>;

/// Plants and animals of a zone for one climate
struct MapZonePackageDesc
{
    std::string name;
    MapGenClimate climate;
    MapGenWeights trees;
    MapGenWeights animals;
};

/// Geographic zone ("Nordamerika", "Afrika" ...) as read from lua (rttr:AddMapZone)
struct MapZoneDesc
{
    /// Identifier
    std::string name;
    /// Displayed name
    std::string title;
    /// Color in the preview image (0xRRGGBB)
    uint32_t color = 0;
    /// Packages in order of definition. The first package whose climate matches is used
    std::vector<MapZonePackageDesc> packages;

    MapZoneDesc() = default;
    explicit MapZoneDesc(const kaguya::LuaTable& luaData);
};

/// Terrain types a resource rule can be restricted to (combined as bit flags)
enum class MapGenTerrain : uint16_t
{
    Land = 1 << 0,
    Mountain = 1 << 1,
    Freshwater = 1 << 2,
    Saltwater = 1 << 3,
    River = 1 << 4,
    ShoreFresh = 1 << 5,
    ShoreSalt = 1 << 6,
    ShoreRiver = 1 << 7,
    NearFresh = 1 << 8,
    NearSalt = 1 << 9,
    NearRiver = 1 << 10,
};
using MapGenTerrainFlags = uint16_t;
constexpr MapGenTerrainFlags toFlag(MapGenTerrain terrain)
{
    return static_cast<MapGenTerrainFlags>(terrain);
}

/// Lua names of the terrain types in the order of the flags
const std::vector<std::string>& getMapGenTerrainNames();
/// Objects a resource rule can place
const std::vector<std::string>& getMapGenObjectNames();
/// Sliders of the map generator window a resource rule can take its amount from
const std::vector<std::string>& getMapGenSliderNames();
/// Names of the tree species usable in zone packages
const std::vector<std::string>& getMapGenTreeNames();
/// Names of the built-in animal species usable in zone packages (dazu die Arten aus rttr:AddAnimal)
const std::vector<std::string>& getMapGenAnimalNames();

/// Ausnahme von den Kurven (exceptions): In diesem Teil des Klimas gilt dieser Faktor
struct MapClimateException
{
    MapGenClimate climate;
    double factor = 1.;
};

/// Faktor je nach Klima (T94 „Kurven“, Nutzer 2026-12-27, ersetzt weights): je Klimawert eine Kurve, die Ergebnisse
/// werden malgenommen. Beispiel: temperature = { [20] = 0, [70] = 1 }, humidity = { [30] = 0.5, [50] = 1 }: Temperatur
/// 45 und Feuchtigkeit 40 ergeben 0,5 * 0,75 = 0,375. Zwei Bedingungen zugleich („heiß und feucht“) können Kurven nicht
/// ausdrücken: Dafür gibt es exceptions, der erste passende Eintrag ersetzt das Ergebnis der Kurven
struct MapClimateFactor
{
    Curve temperature, humidity, height;
    std::vector<MapClimateException> exceptions;

    double get(unsigned temperatureValue, unsigned humidityValue, unsigned heightValue) const;
    /// Überall 1
    bool isOne() const;
};

/// Rule for distributing a resource on generated maps as read from lua (rttr:AddMapResource)
struct MapResourceDesc
{
    std::string name;
    /// What is placed, see getMapGenObjectNames(). Other names are map objects of the civilization mode
    /// (rttr:AddMapObject)
    std::string object;
    /// Percentage of the matching nodes that get the object
    double amount = 0.;
    /// Instead of amount: take the amount from a slider of the map generator window (see getMapGenSliderNames())
    std::string amountSlider;
    /// Hard climate limits
    MapGenClimate climate;
    /// Zones (identifiers) the rule applies to. Empty: all zones. Mit Wirten (hosts): Zonen, in denen der Gast auf
    /// seine Wirte kommt; auf Karten ohne Zonen zählt die Angabe nicht
    std::vector<std::string> zones;
    /// Allowed terrain (bit flags of MapGenTerrain)
    MapGenTerrainFlags terrain = 0;
    /// Approximate size of a cluster in nodes. 0: scattered randomly
    unsigned cluster = 0;
    /// Percentage of the nodes inside a cluster that get the object
    unsigned density = 100;
    /// Vervielfacht amount je nach Klima am Knoten (factor und exceptions)
    MapClimateFactor factor;
    /// Allowed distance to the nearest headquarters in nodes [minimum, maximum]
    std::optional<std::pair<unsigned, unsigned>> hqDistance;
    /// Wirte (host): Baumarten (eingebaut oder rttr:AddTree) und Kartenobjekte, auf die das Spiel den Gast (object, ein
    /// Kartenobjekt mit guest = true) setzt. Leer: eine normale Regel des Kartengenerators. Mit Wirten verteilt nicht
    /// der Generator, sondern das Spiel beim Start und auf neue Wirte (civ::addGuests); amount ist dann der Anteil
    /// der passenden Wirte in Prozent
    std::vector<std::string> hosts;

    MapResourceDesc() = default;
    explicit MapResourceDesc(const kaguya::LuaTable& luaData);
};

/// General climate settings as read from lua (rttr:SetMapClimate)
struct MapClimateDesc
{
    /// Temperature points subtracted at the highest point of the map (linear with height)
    unsigned heightCooling = 0;
    /// Maximum distance in nodes for the terrain types "near_fresh", "near_salt" and "near_river"
    unsigned nearWaterDistance = 4;
    /// Bodies of water up to this size (nodes) are lakes (fresh water), larger ones are the sea (salt water)
    unsigned lakeMaxSize = 500;
    /// Percent of what the humidity lacks to 100 added directly at lakes and rivers ...
    unsigned waterHumidity = 10;
    /// ... decreasing by this many percent every waterHumidityStep nodes, as far as something is left (must be > 0 if
    /// waterHumidity is set)
    unsigned waterHumidityFalloff = 2;
    unsigned waterHumidityStep = 1;
    /// Save preview images (zones, climate) next to the generated map
    bool previewImages = true;
    /// Standard deviation of temperature and humidity around the mean of the preset (about 68 % of the map within
    /// mean +- spread)
    double temperatureSpread = 15.;
    double humiditySpread = 15.;
    /// Rivers start at nodes with at least this height in percent of the highest point
    unsigned riverMinHeight = 30;
    /// Shorter rivers are not created (steps along the edges of the map)
    unsigned riverMinLength = 15;
    /// Distance in nodes between the small building sites in the mountains, 0 = none
    unsigned mountainBuildSpacing = 6;
    /// Faktor für den Anteil der Berge nach Temperatur und Feuchtigkeit (mountainFactor und mountainExceptions). 0,5:
    /// halb so viele Berge
    MapClimateFactor mountainFactor;

    MapClimateDesc() = default;
    explicit MapClimateDesc(const kaguya::LuaTable& luaData);
};

struct MapGenDesc
{
    MapClimateDesc climate;
    bool climateSet = false;
    std::vector<MapZoneDesc> zones;
    std::vector<MapResourceDesc> resources;

    /// Index of the zone with the given identifier or -1
    int getZoneIndex(const std::string& name) const;
};

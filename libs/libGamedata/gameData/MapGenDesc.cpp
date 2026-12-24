// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MapGenDesc.h"
#include "CivContentDesc.h"
#include "WorldDescription.h"
#include "helpers/containerUtils.h"
#include "lua/CheckedLuaTable.h"
#include <kaguya/kaguya.hpp>
#include <algorithm>
#include <map>

namespace {
bool isValidIdentifier(const std::string& name)
{
    if(name.empty())
        return false;
    for(const char c : name)
    {
        const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if(!valid)
            return false;
    }
    return true;
}

std::string readName(CheckedLuaTable& luaData, const std::string& what)
{
    const auto name = luaData.getOrThrow<std::string>("name");
    if(!isValidIdentifier(name))
    {
        throw GameDataError(what + " '" + name
                            + "': name may only contain letters A-Z, digits and underscores (no umlauts or spaces)");
    }
    return name;
}

MapGenRange readRange(CheckedLuaTable& luaData, const std::string& field, const std::string& context)
{
    MapGenRange result;
    const auto values = luaData.getOptional<std::vector<unsigned>>(field);
    if(!values)
        return result;
    if(values->size() != 2)
        throw GameDataError(context + ": " + field + " must be a range like {20, 80}");
    if((*values)[0] > 100 || (*values)[1] > 100 || (*values)[0] > (*values)[1])
        throw GameDataError(context + ": " + field + " must be a range in [0, 100] with the smaller value first");
    result.minimum = static_cast<uint8_t>((*values)[0]);
    result.maximum = static_cast<uint8_t>((*values)[1]);
    return result;
}

MapGenClimate readClimate(CheckedLuaTable& luaData, const std::string& context)
{
    MapGenClimate result;
    result.temperature = readRange(luaData, "temperature", context);
    result.humidity = readRange(luaData, "humidity", context);
    result.height = readRange(luaData, "height", context);
    return result;
}

/// Read a table like { Oak = 3, Birch = 1 }. Sorted by name, so the result does not depend on the lua table order
MapGenWeights readWeights(CheckedLuaTable& luaData, const std::string& field, const std::vector<std::string>& valid,
                          const std::string& context)
{
    MapGenWeights result;
    const auto values = luaData.getOrDefault(field, std::map<std::string, unsigned>());
    for(const auto& entry : values)
    {
        // Leere Liste: jeder Name. Die Baumarten aus rttr:AddTree und die Tierarten aus rttr:AddAnimal (Daten des
        // Zivilisationsmodus) kennt erst der Kartengenerator, unbekannte Namen überspringt er mit einer Meldung im Log
        if(!valid.empty() && !helpers::contains(valid, entry.first))
        {
            std::string validNames;
            for(const std::string& name : valid)
                validNames += (validNames.empty() ? "" : ", ") + name;
            throw GameDataError(context + ": unknown entry '" + entry.first + "' in " + field
                                + ". Possible: " + validNames);
        }
        if(entry.second > 0)
            result.emplace_back(entry.first, entry.second);
    }
    return result;
}

std::string sliderList()
{
    std::string result;
    for(const std::string& name : getMapGenSliderNames())
        result += (result.empty() ? "\"" : ", \"") + name + "\"";
    return result;
}

/// Iterate over the entries of a lua list ({ {...}, {...} }) in order
template<class T_Func>
void forEachListEntry(const kaguya::LuaTable& list, const std::string& context, T_Func&& func)
{
    const size_t numEntries = list.size();
    for(size_t i = 1; i <= numEntries; ++i)
    {
        const kaguya::LuaRef entry = list[i];
        if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
            throw GameDataError(context + ": entry " + std::to_string(i) + " must be a table { ... }");
        func(entry.get<kaguya::LuaTable>());
    }
}

/// Read a list like { { temperature = {60, 100}, humidity = {60, 100}, factor = 0.5 }, ... }
std::vector<MapResourceWeight> readWeightList(CheckedLuaTable& luaData, const std::string& field,
                                              const std::string& context, bool allowHeight)
{
    std::vector<MapResourceWeight> result;
    const auto weightList = luaData.getOptional<kaguya::LuaTable>(field);
    if(!weightList)
        return result;
    const std::string listContext = context + ", " + field;
    forEachListEntry(*weightList, listContext, [&](const kaguya::LuaTable& entry) {
        CheckedLuaTable weightData(entry);
        MapResourceWeight weight;
        // Welche Klimawerte der Eintrag nennt, bestimmt seine Gruppe (getClimateFactor)
        if(weightData.getOptional<kaguya::LuaRef>("temperature"))
            weight.values = static_cast<uint8_t>(weight.values | MAPGEN_TEMPERATURE);
        if(weightData.getOptional<kaguya::LuaRef>("humidity"))
            weight.values = static_cast<uint8_t>(weight.values | MAPGEN_HUMIDITY);
        if(weightData.getOptional<kaguya::LuaRef>("height"))
            weight.values = static_cast<uint8_t>(weight.values | MAPGEN_HEIGHT);
        weight.climate = readClimate(weightData, listContext);
        if(!allowHeight && (weight.climate.height.minimum != 0 || weight.climate.height.maximum != 100))
            throw GameDataError(listContext + ": only temperature and humidity are possible here");
        weightData.getOrThrow(weight.factor, "factor");
        if(weight.factor < 0 || weight.factor > 100)
            throw GameDataError(listContext + ": factor must be in [0, 100]");
        weightData.checkUnused();
        result.push_back(weight);
    });
    return result;
}

} // namespace

const std::vector<std::string>& getMapGenTerrainNames()
{
    static const std::vector<std::string> names{"land",        "mountain",   "freshwater",  "saltwater",
                                                "river",       "shore_fresh", "shore_salt", "shore_river",
                                                "near_fresh",  "near_salt",  "near_river"};
    return names;
}

const std::vector<std::string>& getMapGenObjectNames()
{
    static const std::vector<std::string> names{"trees", "stones", "animals", "decoration", "fish",
                                                "groundwater", "coal", "iron", "gold", "granite"};
    return names;
}

const std::vector<std::string>& getMapGenSliderNames()
{
    static const std::vector<std::string> names{"forest", "stonePiles", "coal", "iron", "gold", "granite"};
    return names;
}

const std::vector<std::string>& getMapGenTreeNames()
{
    static const std::vector<std::string> names{"Pine",      "Birch",   "Oak",    "Palm1", "Palm2",
                                                "Pineapple", "Cypress", "Cherry", "Fir"};
    return names;
}

const std::vector<std::string>& getMapGenAnimalNames()
{
    static const std::vector<std::string> names{"Rabbit", "Fox", "Stag", "Deer", "Duck", "Sheep"};
    return names;
}

MapZoneDesc::MapZoneDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readName(luaData, "Map zone");
    const std::string context = "Map zone '" + name + "'";
    title = luaData.getOrDefault("title", name);
    const unsigned colorValue = luaData.getOrDefault("color", 0u);
    if(colorValue > 0xFFFFFF)
        throw GameDataError(context + ": color must be 0xRRGGBB");
    color = colorValue;
    if(const auto packageList = luaData.getOptional<kaguya::LuaTable>("packages"))
    {
        forEachListEntry(*packageList, context + ", packages", [&](const kaguya::LuaTable& entry) {
            CheckedLuaTable packageData(entry);
            MapZonePackageDesc package;
            package.name = packageData.getOrDefault("name", std::string());
            const std::string packageContext =
              context + ", package " + (package.name.empty() ? std::to_string(packages.size() + 1) : package.name);
            package.climate = readClimate(packageData, packageContext);
            package.trees = readWeights(packageData, "trees", {}, packageContext);
            package.animals = readWeights(packageData, "animals", {}, packageContext);
            packageData.checkUnused();
            packages.push_back(package);
        });
    }
    luaData.checkUnused();
}

MapResourceDesc::MapResourceDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readName(luaData, "Map resource");
    const std::string context = "Map resource '" + name + "'";
    luaData.getOrThrow(object, "object");
    // Other identifiers are objects defined in the civilization mode (rttr:AddMapObject, checked when generating)
    if(!helpers::contains(getMapGenObjectNames(), object) && !isValidIdentifier(object))
    {
        std::string validNames;
        for(const std::string& curName : getMapGenObjectNames())
            validNames += (validNames.empty() ? "" : ", ") + curName;
        throw GameDataError(context + ": unknown object '" + object + "'. Possible: " + validNames
                            + " or the name of a map object of the civilization mode (rttr:AddMapObject)");
    }

    const auto amountValue = luaData.getOptional<kaguya::LuaRef>("amount");
    if(!amountValue)
        throw GameDataError(context + ": amount is missing");
    if(amountValue->type() == kaguya::LuaRef::TYPE_STRING)
    {
        amountSlider = amountValue->get<std::string>();
        if(!helpers::contains(getMapGenSliderNames(), amountSlider))
            throw GameDataError(context + ": amount must be a number (percent) or the name of a slider: " + sliderList());
    } else if(amountValue->type() == kaguya::LuaRef::TYPE_NUMBER)
    {
        amount = amountValue->get<double>();
        if(amount < 0 || amount > 100)
            throw GameDataError(context + ": amount must be in [0, 100] (percent)");
    } else
        throw GameDataError(context + ": amount must be a number (percent) or the name of a slider: " + sliderList());

    if(const auto hostValue = luaData.getOptional<kaguya::LuaRef>("host"))
    {
        // Ein Wirt oder eine Liste von Wirten
        hosts = parseTagQuery(*hostValue, context + ", host");
        if(helpers::contains(getMapGenObjectNames(), object))
            throw GameDataError(context + ": a rule with host needs a guest as object (rttr:AddMapObject with guest)");
        // Das Spiel verteilt die Gäste beim Start auf jeder Karte: Die Lage der Hauptquartiere kennt es dabei nicht,
        // die Wirte stehen schon (keine Haufen). zones geht, die Zonen stehen in der erzeugten Karte
        for(const char* field : {"cluster", "density", "hqDistance"})
        {
            if(luaData.getOptional<kaguya::LuaRef>(field))
                throw GameDataError(context + ": " + field + " is not possible with host");
        }
        if(!amountSlider.empty())
            throw GameDataError(context + ": amount must be a number (percent of the hosts) with host");
    }

    climate = readClimate(luaData, context);
    zones = luaData.getOrDefault("zones", std::vector<std::string>());

    // Mit Wirten ist terrain optional (Standard: alle Geländearten)
    if(!hosts.empty() && !luaData.getOptional<kaguya::LuaRef>("terrain"))
        terrain = static_cast<MapGenTerrainFlags>((1u << getMapGenTerrainNames().size()) - 1u);
    else
    {
        const auto terrainNames = luaData.getOrThrow<std::vector<std::string>>("terrain");
        if(terrainNames.empty())
            throw GameDataError(context + ": terrain must contain at least one entry");
        const auto& validTerrains = getMapGenTerrainNames();
        for(const std::string& terrainName : terrainNames)
        {
            const auto it = std::find(validTerrains.begin(), validTerrains.end(), terrainName);
            if(it == validTerrains.end())
            {
                std::string validNames;
                for(const std::string& curName : validTerrains)
                    validNames += (validNames.empty() ? "" : ", ") + curName;
                throw GameDataError(context + ": unknown terrain '" + terrainName + "'. Possible: " + validNames);
            }
            terrain |= static_cast<MapGenTerrainFlags>(1u << (it - validTerrains.begin()));
        }
    }

    cluster = luaData.getOrDefault("cluster", 0u);
    if(cluster > 100)
        throw GameDataError(context + ": cluster must be in [0, 100] (nodes)");
    density = luaData.getOrDefault("density", 100u);
    if(density == 0 || density > 100)
        throw GameDataError(context + ": density must be in [1, 100] (percent)");

    weights = readWeightList(luaData, "weights", context, true);

    if(const auto hqValues = luaData.getOptional<std::vector<unsigned>>("hqDistance"))
    {
        if(hqValues->size() != 2 || (*hqValues)[0] > (*hqValues)[1])
            throw GameDataError(context + ": hqDistance must be a range like {0, 15} (nodes, smaller value first)");
        hqDistance = std::make_pair((*hqValues)[0], (*hqValues)[1]);
    }
    luaData.checkUnused();
}

double getClimateFactor(const std::vector<MapResourceWeight>& weights, unsigned temperature, unsigned humidity,
                        unsigned height)
{
    // Je Gruppe (Einträge, die dieselben Klimawerte nennen) zählt der erste passende Eintrag. values hat 3 Bits, also
    // gibt es höchstens 8 Gruppen; Bit g von groupsDone: Gruppe g hat ihren Faktor schon
    unsigned groupsDone = 0;
    double result = 1.;
    for(const MapResourceWeight& weight : weights)
    {
        const unsigned groupBit = 1u << weight.values;
        if((groupsDone & groupBit) != 0u || !weight.climate.matches(temperature, humidity, height))
            continue;
        groupsDone |= groupBit;
        result *= weight.factor;
    }
    return result;
}

double MapResourceDesc::getWeight(unsigned temperature, unsigned humidity, unsigned height) const
{
    return getClimateFactor(weights, temperature, humidity, height);
}

double MapClimateDesc::getMountainFactor(unsigned temperature, unsigned humidity) const
{
    // Die Einträge nennen keine Höhe (Ladefehler), ihr Bereich ist also 0 bis 100
    return getClimateFactor(mountainWeights, temperature, humidity, 0);
}

MapClimateDesc::MapClimateDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    const std::string context = "Map climate (rttr:SetMapClimate)";
    heightCooling = luaData.getOrDefault("heightCooling", heightCooling);
    if(heightCooling > 100)
        throw GameDataError(context + ": heightCooling must be in [0, 100]");
    nearWaterDistance = luaData.getOrDefault("nearWaterDistance", nearWaterDistance);
    if(nearWaterDistance == 0 || nearWaterDistance > 30)
        throw GameDataError(context + ": nearWaterDistance must be in [1, 30] (nodes)");
    lakeMaxSize = luaData.getOrDefault("lakeMaxSize", lakeMaxSize);
    if(lakeMaxSize > 1000000)
        throw GameDataError(context + ": lakeMaxSize must be in [0, 1000000] (nodes)");
    waterHumidity = luaData.getOrDefault("waterHumidity", waterHumidity);
    if(waterHumidity > 100)
        throw GameDataError(context + ": waterHumidity must be in [0, 100]");
    waterHumidityFalloff = luaData.getOrDefault("waterHumidityFalloff", waterHumidityFalloff);
    if(waterHumidityFalloff > 100)
        throw GameDataError(context + ": waterHumidityFalloff must be in [0, 100]");
    if(waterHumidity > 0 && waterHumidityFalloff == 0)
    {
        throw GameDataError(context
                            + ": waterHumidityFalloff must be > 0 if waterHumidity is set (the humidity of lakes and "
                              "rivers reaches as far as something is left, without a decrease the whole map)");
    }
    waterHumidityStep = luaData.getOrDefault("waterHumidityStep", waterHumidityStep);
    if(waterHumidityStep == 0 || waterHumidityStep > 30)
        throw GameDataError(context + ": waterHumidityStep must be in [1, 30] (nodes)");
    previewImages = luaData.getOrDefault("previewImages", previewImages);
    temperatureSpread = luaData.getOrDefault("temperatureSpread", temperatureSpread);
    humiditySpread = luaData.getOrDefault("humiditySpread", humiditySpread);
    if(temperatureSpread < 0 || temperatureSpread > 100 || humiditySpread < 0 || humiditySpread > 100)
        throw GameDataError(context + ": temperatureSpread and humiditySpread must be in [0, 100]");
    riverMinHeight = luaData.getOrDefault("riverMinHeight", riverMinHeight);
    if(riverMinHeight > 100)
        throw GameDataError(context + ": riverMinHeight must be in [0, 100] (percent)");
    riverMinLength = luaData.getOrDefault("riverMinLength", riverMinLength);
    if(riverMinLength > 500)
        throw GameDataError(context + ": riverMinLength must be in [0, 500] (steps)");
    mountainBuildSpacing = luaData.getOrDefault("mountainBuildSpacing", mountainBuildSpacing);
    if(mountainBuildSpacing == 1 || mountainBuildSpacing > 50)
        throw GameDataError(context + ": mountainBuildSpacing must be 0 (none) or in [2, 50] (nodes)");
    mountainWeights = readWeightList(luaData, "mountainWeights", context, false);
    luaData.checkUnused();
}

int MapGenDesc::getZoneIndex(const std::string& name) const
{
    for(unsigned i = 0; i < zones.size(); i++)
    {
        if(zones[i].name == name)
            return static_cast<int>(i);
    }
    return -1;
}

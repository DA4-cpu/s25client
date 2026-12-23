// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mapGenerator/RandomMap.h"
#include "RttrForeachPt.h"
#include "civ/Content.h"
#include "civ/TechTree.h"
#include "mapGenerator/Climate.h"
#include "mapGenerator/Harbors.h"
#include "mapGenerator/HeadQuarters.h"
#include "mapGenerator/Landscape.h"
#include "mapGenerator/Preview.h"
#include "mapGenerator/Resources.h"
#include "mapGenerator/Terrain.h"
#include "mapGenerator/TextureHelper.h"
#include "mapGenerator/Textures.h"
#include "mapGenerator/Zones.h"

#include "lua/GameDataLoader.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"

#include <random>
#include <stdexcept>
#include <string>

namespace rttr::mapGenerator {

unsigned GetMaximumHeight(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 64 * 64)
        return 32;
    else if(combinedSize <= 128 * 128)
        return 64;
    else if(combinedSize <= 256 * 256)
        return 128;
    else if(combinedSize <= 512 * 512)
        return 150;
    else if(combinedSize <= 1024 * 1024)
        return 200;
    else
        return 60;
}

unsigned GetBeachWidth(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 128 * 128)
        return 1;
    else if(combinedSize <= 512 * 512)
        return 2;
    else if(combinedSize <= 1024 * 1024)
        return 3;
    else
        return 4;
}

unsigned GetIslandRadius(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 128 * 128)
        return 2;
    else if(combinedSize <= 256 * 256)
        return 3;
    else if(combinedSize <= 512 * 512)
        return 4;
    else if(combinedSize <= 1024 * 1024)
        return 5;
    else
        return 6;
}

unsigned GetIslandSize(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 64 * 64)
        return 200;
    else if(combinedSize <= 128 * 128)
        return 400;
    else if(combinedSize <= 256 * 256)
        return 600;
    else if(combinedSize <= 512 * 512)
        return 900;
    else
        return 1200;
}

unsigned GetSmoothRadius(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 128 * 128)
        return 2;
    else if(combinedSize <= 256 * 256)
        return 3;
    else if(combinedSize <= 512 * 512)
        return 4;
    else if(combinedSize <= 1024 * 1024)
        return 6;
    else
        return 7;
}

unsigned GetSmoothIterations(const MapExtent& size)
{
    const unsigned combinedSize = size.x * size.y;
    if(combinedSize <= 64 * 64)
        return 10;
    else if(combinedSize <= 128 * 128)
        return 11;
    else if(combinedSize <= 256 * 256)
        return 9;
    else if(combinedSize <= 512 * 512)
        return 12;
    else if(combinedSize <= 1024 * 1024)
        return 15;
    else
        return 13;
}

void SmoothHeightMap(NodeMapBase<uint8_t>& z, const ValueRange<uint8_t>& range)
{
    int radius = GetSmoothRadius(z.GetSize());
    int iterations = GetSmoothIterations(z.GetSize());

    Smooth(iterations, radius, z);
    Scale(z, range.minimum, range.maximum);
}

RandomMap::RandomMap(RandomUtility& rnd, Map& map, const MapGenDesc& desc,
                     std::vector<CustomMapObjectInfo> customObjects)
    : rnd_(rnd), map_(map), desc_(desc), customObjects_(std::move(customObjects))
{}

void RandomMap::Create(const MapSettings& settings)
{
    settings_ = settings;
    const MapExtent size = settings.size;
    map_.z.Resize(size, map_.height.minimum);

    // 1) Climate: humidity and temperature mostly around the mean of the preset. It decides where mountains are
    // rarer (MapClimateDesc::mountainWeights), later it gets colder further up and more humid at lakes and rivers
    map_.climate = GenerateClimateMap(rnd_, size, settings_.climateZoneSize, GetHumidityMean(settings_.climateHumidity),
                                      desc_.climate.humiditySpread);
    map_.temperature =
      GenerateClimateMap(rnd_, size, settings_.climateZoneSize, GetTemperatureMean(settings_.climateTemperature),
                         desc_.climate.temperatureSpread);

    // 2) Water, land and mountains like the online generator, heights, then rivers from the high land to the water
    CreateLandMasses(map_, rnd_, settings_, GetMountainFactors(map_, desc_.climate));
    CreateHeights(map_, rnd_, settings_);
    MarkLakes(map_, desc_.climate.lakeMaxSize);
    RiverSettings riverSettings;
    riverSettings.amount = settings_.rivers;
    riverSettings.minHeight = desc_.climate.riverMinHeight;
    riverSettings.minLength = desc_.climate.riverMinLength;
    const auto rivers = CreateRivers(map_, rnd_, riverSettings);
    ComputeHeightPercent(map_);
    ApplyWaterHumidity(map_, desc_.climate.waterHumidity, desc_.climate.waterHumidityFalloff,
                       desc_.climate.waterHumidityStep);
    ApplyHeightCooling(map_, desc_.climate.heightCooling);

    // 3) Textures by kind of node, mountain height and climate. Sand beaches only at the sea: Rivers have grass banks
    // (and no swamp), lakes no beach
    constexpr uint8_t mountainLevel = 2;
    auto textureLevels = GetTextureLevels(map_, mountainLevel);
    NodeMapBase<uint8_t> shoreExclusion;
    shoreExclusion.Resize(size, 0);
    RTTR_FOREACH_PT(MapPoint, size)
    {
        uint8_t exclusion = 0;
        if(map_.riverCourse[pt])
            exclusion = static_cast<uint8_t>(ShoreExclusion::NoBeach | ShoreExclusion::NoSwamp);
        else if(map_.lakes[pt])
            exclusion = ShoreExclusion::NoBeach;
        if(!exclusion)
            continue;
        shoreExclusion[pt] |= exclusion;
        for(const MapPoint& neighbor : shoreExclusion.GetNeighbours(pt))
            shoreExclusion[neighbor] |= exclusion;
    }
    Texturizer texturizer(textureLevels, map_.climate, map_.temperature, map_.getTextures(), map_.textureMap);
    texturizer.SetCoastExclusion(&shoreExclusion);
    texturizer.AddTextures(mountainLevel, GetBeachWidth(size));

    // 4) Building sites in the mountains, harbors and HQs
    PlaceMountainBuildingSites(map_, desc_.climate.mountainBuildSpacing);
    PlaceHarbors(map_, rivers);
    PlaceHeadquartersOnLandmasses(map_, rnd_, map_.players, settings_.mountainDistance);
    // Heights changed a bit around the HQs and building sites
    ComputeHeightPercent(map_);

    // 5) Zones (each exactly once, connected), terrain types and then everything on the map according to lua
    map_.zones = GenerateZones(rnd_, size, std::max<unsigned>(1u, static_cast<unsigned>(desc_.zones.size())));
    ComputeTerrainFlags(map_, desc_.climate.nearWaterDistance);
    PlaceResources(map_, rnd_, settings_, desc_, customObjects_);
}

Map GenerateRandomMap(RandomUtility& rnd, const WorldDescription& worldDesc, const MapSettings& settings,
                      const std::vector<CustomMapObjectInfo>& customObjects)
{
    constexpr unsigned maxAttempts = 5;
    const auto height = GetMaximumHeight(settings.size);
    for(unsigned attempt = 1;; ++attempt)
    {
        Map map(settings.size, settings.numPlayers, worldDesc, settings.type, height);
        RandomMap randomMap(rnd, map, worldDesc.mapGen, customObjects.empty() ? LoadCivMapObjects() : customObjects);
        try
        {
            randomMap.Create(settings);
            return map;
        } catch(const std::runtime_error&)
        {
            // E.g. no space for all HQs: Try again with other random numbers
            if(attempt >= maxAttempts)
                throw;
        }
    }
}

std::vector<CustomMapObjectInfo> LoadCivMapObjects()
{
    std::vector<CustomMapObjectInfo> result;
    try
    {
        const civ::TechTree techTree = civ::loadDefaultTechTree();
        for(const civ::CustomMapObject& obj : techTree.GetContent().GetMapObjects())
            result.push_back(CustomMapObjectInfo{obj.name, obj.sizes, false, false, obj.guest});
        for(const civ::CustomOre& ore : techTree.GetContent().GetOres())
            result.push_back(CustomMapObjectInfo{ore.name, 0, true, false});
        // Baumarten aus rttr:AddTree (die eingebauten kennt der Generator selbst)
        const auto& trees = techTree.GetContent().GetTreeSpecies();
        for(unsigned i = civ::NUM_BUILTIN_TREE_SPECIES; i < trees.size(); ++i)
            result.push_back(CustomMapObjectInfo{trees[i].name, 1, false, true});
        // Tierarten aus rttr:AddAnimal
        const auto& animals = techTree.GetContent().GetAnimalKinds();
        for(unsigned i = civ::NUM_BUILTIN_ANIMAL_KINDS; i < animals.size(); ++i)
        {
            result.push_back(
              CustomMapObjectInfo{animals[i].name, 1, false, false, false, true, animals[i].look == Species::Duck});
        }
    } catch(const std::exception& e)
    {
        LOG.write("Map generator: could not load the map objects of the civilization mode: %1%\n") % e.what();
    }
    return result;
}

boost::filesystem::path GetPreviewImagePath(const boost::filesystem::path& mapPath)
{
    return mapPath.parent_path() / (mapPath.stem().string() + "_Vorschau.bmp");
}

uint32_t CreateRandomMap(const boost::filesystem::path& filePath, const MapSettings& settings)
{
    WorldDescription worldDesc;
    loadGameData(worldDesc);

    uint32_t seed = settings.seed;
    while(seed == 0)
        seed = std::random_device{}();
    RandomUtility rnd(seed);

    Map map = GenerateRandomMap(rnd, worldDesc, settings);
    map.name = "Zufall " + std::to_string(seed);
    if(libsiedler2::Write(filePath, map.CreateArchiv()) != 0)
        throw std::runtime_error("Could not write the map file " + filePath.string());
    if(worldDesc.mapGen.climate.previewImages)
        WritePreviewImage(map, worldDesc.mapGen, GetPreviewImagePath(filePath));
    return seed;
}

} // namespace rttr::mapGenerator

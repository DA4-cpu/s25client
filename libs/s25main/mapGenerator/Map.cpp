// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mapGenerator/Map.h"
#include "civ/MapCodes.h"
#include "helpers/containerUtils.h"
#include "mapGenerator/Zones.h"
#include "gameData/MaxPlayers.h"
#include "libsiedler2/enumTypes.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace rttr::mapGenerator {

Map::Map(const MapExtent& size, uint8_t players, const WorldDescription& worldDesc, DescIdx<LandscapeDesc> landscape,
         uint8_t maxHeight)
    : textureMap(TextureMap(worldDesc, landscape, size)), name("Random"), author("Auto"), height(0, maxHeight),
      players(players), size(size)
{
    z.Resize(size);
    climate.Resize(size, 50);
    temperature.Resize(size, 50);
    nodeKind.Resize(size, NodeKind::Land);
    mountainLift.Resize(size, 0);
    heightPercent.Resize(size, 0);
    zones.Resize(size, 0);
    terrainFlags.Resize(size, 0);
    riverCourse.Resize(size, 0);
    lakes.Resize(size, 0);
    objectTypes.Resize(size, libsiedler2::OT_Empty);
    objectInfos.Resize(size, libsiedler2::OI_Empty);
    resources.Resize(size, libsiedler2::R_None);
    animals.Resize(size, libsiedler2::Animal::None);
}

libsiedler2::Archiv Map::CreateArchiv() const
{
    // create header information for the archiv
    auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
    header->setName(name);
    header->setAuthor(author);
    header->setWidth(size.x);
    header->setHeight(size.y);
    header->setNumPlayers(players);
    header->setGfxSet(textureMap.GetLandscapeId());

    if(players != hqPositions.size())
        throw std::logic_error("Not all players have an HQ set");
    RTTR_Assert(!helpers::contains(hqPositions, MapPoint::Invalid()));
    // First players go into the header
    const unsigned numPlayersInHeader =
      std::min(static_cast<unsigned>(header->maxPlayers), static_cast<unsigned>(hqPositions.size()));
    for(unsigned i = 0; i < numPlayersInHeader; i++)
    {
        header->setPlayerHQ(i, hqPositions[i].x, hqPositions[i].y);
    }

    auto map = std::make_unique<libsiedler2::ArchivItem_Map>();
    map->init(std::move(header));

    using libsiedler2::MapLayer;
    auto& z = map->getLayer(MapLayer::Altitude);
    auto& rsu = map->getLayer(MapLayer::Terrain1);
    auto& lsd = map->getLayer(MapLayer::Terrain2);
    auto& objectType = map->getLayer(MapLayer::ObjectType);
    auto& objectInfo = map->getLayer(MapLayer::ObjectIndex);
    auto& animal = map->getLayer(MapLayer::Animals);
    auto& resource = map->getLayer(MapLayer::Resources);

    z.assign(this->z.begin(), this->z.end());
    objectType.assign(this->objectTypes.begin(), this->objectTypes.end());
    objectInfo.assign(this->objectInfos.begin(), this->objectInfos.end());
    resource.assign(this->resources.begin(), this->resources.end());

    const unsigned numNodes = size.x * size.y;
    const auto& textureTriangles = getTextures();
    for(unsigned i = 0; i < numNodes; i++)
    {
        rsu[i] = textureMap.GetTextureId(textureTriangles[i].rsu);
        lsd[i] = textureMap.GetTextureId(textureTriangles[i].lsd);
        animal[i] = static_cast<uint8_t>(this->animals[i]);
    }

    for(unsigned i = 0; i < hqPositions.size(); i++)
    {
        if(hqPositions[i].isValid())
        {
            objectType[this->objectTypes.GetIdx(hqPositions[i])] = libsiedler2::OT_HeadquarterMask;
            objectInfo[this->objectInfos.GetIdx(hqPositions[i])] = i;
        }
    }

    // Climate for the civilization mode (where plantations can plant), see civ/MapCodes.h
    {
        auto& temperatureLayer = map->getLayer(MapLayer::Unknown7);
        auto& humidityLayer = map->getLayer(MapLayer::Unknown9);
        auto& waterLayer = map->getLayer(MapLayer::Unknown10);
        const auto info = GetTerrainInfo(*this);
        for(unsigned i = 0; i < numNodes; i++)
        {
            temperatureLayer[i] = static_cast<uint8_t>(civ::CLIMATE_MARKER | std::min<uint8_t>(temperature[i], 100));
            humidityLayer[i] = std::min<uint8_t>(climate[i], 100);
            uint8_t water = 0;
            if(info[i] & TERRAIN_INFO_FRESH)
                water |= civ::WATER_FRESH;
            if(info[i] & TERRAIN_INFO_RIVER)
                water |= civ::WATER_RIVER;
            // Die Zone für das Spiel (Tooltip am Mauszeiger)
            waterLayer[i] = static_cast<uint8_t>(water | civ::encodeZone(zones[i]));
        }
    }

    for(const Triangle& t : harbors)
    {
        if(t.rsu)
            rsu[t.position.x + t.position.y * size.x] |= libsiedler2::HARBOR_MASK;
        else
            lsd[t.position.x + t.position.y * size.x] |= libsiedler2::HARBOR_MASK;
    }

    libsiedler2::Archiv info;
    info.push(std::move(map));

    return info;
}

} // namespace rttr::mapGenerator

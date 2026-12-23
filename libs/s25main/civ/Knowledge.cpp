// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Knowledge.h"
#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/PlayerResearch.h"
#include "civ/TechTree.h"
#include "helpers/EnumRange.h"
#include "world/GameWorld.h"
#include "gameTypes/BuildingCount.h"
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace civ {

namespace {
    const helpers::EnumArray<const char*, KnowledgeType> shortNames = {{"LWP", "IWP", "MWP"}};
} // namespace

const char* getShortName(KnowledgeType type)
{
    return shortNames[type];
}

std::optional<KnowledgeType> knowledgeTypeFromShortName(const std::string& name)
{
    for(const auto type : helpers::enumRange<KnowledgeType>())
    {
        if(name == shortNames[type])
            return type;
    }
    return std::nullopt;
}

KnowledgePoints toTenths(const KnowledgePoints& points)
{
    KnowledgePoints result;
    for(const auto type : helpers::enumRange<KnowledgeType>())
        result[type] = points[type] * KNOWLEDGE_SCALE;
    return result;
}

std::string formatKnowledge(int tenths)
{
    const int absTenths = std::abs(tenths);
    std::string result = (tenths < 0) ? "-" : "";
    result += std::to_string(absTenths / KNOWLEDGE_SCALE);
    if(absTenths % KNOWLEDGE_SCALE != 0)
        result += "," + std::to_string(absTenths % KNOWLEDGE_SCALE);
    return result;
}

KnowledgePoints calcTotalKnowledge(const GamePlayer& player)
{
    KnowledgePoints result{};
    const TechTree& techTree = player.GetGameWorld().GetTechTree();
    const BuildingCount buildingNums = player.GetBuildingRegister().GetBuildingNums();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const unsigned numBuildings = buildingNums.buildings[bld];
        if(numBuildings == 0)
            continue;
        const KnowledgePoints& bldKnowledge = techTree.GetBuildingKnowledge(bld);
        for(const auto type : helpers::enumRange<KnowledgeType>())
            result[type] += static_cast<int>(numBuildings) * bldKnowledge[type] * KNOWLEDGE_SCALE;
    }

    // Knowledge media: their points times the factor of the building (KNOWLEDGE_SCALE tenths = 1 point)
    const Content& content = techTree.GetContent();
    const auto addMedia = [&result, &content](const GoodType medium, const unsigned count, const BuildingType bld) {
        const KnowledgePoints mediumKnowledge = content.GetKnowledgeOf(medium);
        const int tenthsPerPoint = static_cast<int>(content.GetMediaFactor(medium, bld));
        for(const auto type : helpers::enumRange<KnowledgeType>())
            result[type] += static_cast<int>(count) * mediumKnowledge[type] * tenthsPerPoint;
    };
    for(const GoodType medium : content.GetKnowledgeMedia())
    {
        for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
            addMedia(medium, wh->GetNumRealWares(medium), wh->GetBuildingType());
    }
    for(unsigned bldIdx = 0; bldIdx < content.GetNumBuildings(); ++bldIdx)
    {
        const BuildingType bld = getCustomBuilding(bldIdx);
        if(!content.GetBuilding(bld)->IsLibrary())
            continue;
        for(const nobUsual* library : player.GetBuildingRegister().GetBuildings(bld))
        {
            for(const auto& entry : library->GetLibraryMedia())
                addMedia(entry.first, entry.second, bld);
        }
    }
    return result;
}

KnowledgePoints calcAvailableKnowledge(const GamePlayer& player)
{
    KnowledgePoints result = calcTotalKnowledge(player);
    const KnowledgePoints& spent = player.GetResearch().GetSpentKnowledge();
    for(const auto type : helpers::enumRange<KnowledgeType>())
        result[type] -= spent[type];
    return result;
}

int64_t getTenthsOfNewMedia(const GamePlayer& player, const GoodType medium, const KnowledgeType type, int64_t pieces,
                            const int64_t piecesPerPlace)
{
    const Content& content = player.GetGameWorld().GetTechTree().GetContent();
    const int points = content.GetKnowledgeOf(medium)[type];
    if(points == 0 || pieces <= 0)
        return 0;
    unsigned warehouseFactor = 0;
    for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        if(content.WarehouseStores(wh->GetBuildingType(), medium))
            warehouseFactor = std::max(warehouseFactor, content.GetMediaFactor(medium, wh->GetBuildingType()));
    }
    // Faktor und freie Plätze der Bibliotheken, in denen es mehr zählt
    std::vector<std::pair<unsigned, int64_t>> libraries;
    for(unsigned bldIdx = 0; bldIdx < content.GetNumBuildings(); ++bldIdx)
    {
        const BuildingType bld = getCustomBuilding(bldIdx);
        const unsigned factor = content.GetMediaFactor(medium, bld);
        if(!content.GetBuilding(bld)->IsLibrary() || factor <= warehouseFactor)
            continue;
        for(const nobUsual* library : player.GetBuildingRegister().GetBuildings(bld))
        {
            if(library->TakesMedium(medium))
            {
                const unsigned used = library->GetNumLibraryMedia() + library->GetNumOrderedLibraryMedia();
                libraries.emplace_back(factor, static_cast<int64_t>(library->GetLibraryCapacity() - used));
            }
        }
    }
    std::stable_sort(libraries.begin(), libraries.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });
    int64_t result = 0;
    for(const auto& [factor, places] : libraries)
    {
        const int64_t taken = std::min(pieces, places * piecesPerPlace);
        result += taken * factor;
        pieces -= taken;
    }
    return (result + pieces * warehouseFactor) * points;
}

} // namespace civ

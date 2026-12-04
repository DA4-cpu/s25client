// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "addons/const_addons.h"
#include "civ/Content.h"
#include "civ/Knowledge.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <boost/filesystem/path.hpp>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct WorldDescription;

namespace civ {

/// Index of a technology in the TechTree
using TechIdx = unsigned;

struct TechCost
{
    GoodType good;
    unsigned amount;
};

/// A technology with all identifiers resolved to game types
struct Technology
{
    std::string name, title, description;
    unsigned era = 0;
    /// At least one technology of every group must be researched first (a group with one entry: exactly this one)
    std::vector<std::vector<TechIdx>> requirements;
    /// Costs, sorted by good type
    std::vector<TechCost> cost;
    /// Knowledge points (whole points) required and spent on completion
    KnowledgePoints knowledgeCost{};
    /// Minimum research time in game frames
    unsigned minResearchGFs = 0;
    std::vector<BuildingType> unlockedBuildings;
    bool exclusive = false;
    /// Addon which must be enabled for this technology to be available at all
    std::optional<AddonId> requiredAddon;
    int aiPriority = 0;

    unsigned GetTotalCost() const;
    /// Sum of all knowledge costs (whole points)
    unsigned GetTotalKnowledgeCost() const;
    bool HasKnowledgeCost() const { return GetTotalKnowledgeCost() > 0u; }
    /// Index of the cost entry for the good or nullopt if the technology doesn't cost this good
    std::optional<unsigned> GetCostIdx(GoodType good) const;
};

/// Byproduct of a building (rttr:AddByproduct) with all identifiers resolved
struct Byproduct
{
    GoodType ware;
    /// Number of byproducts per product
    unsigned amount = 1;
    /// Only for these products of the building. Empty: for every product
    std::vector<GoodType> perProducts;
    /// Produced only after this technology was researched. Empty: always
    std::optional<TechIdx> technology;
    /// Nur wenn der Arbeiter einen Baum einer dieser Arten gefällt hat (Nummern der Baumarten). Leer: immer
    std::vector<unsigned> trees;

    /// True if a product of this type yields the byproduct
    bool AppliesTo(GoodType product) const;
    /// Wie oben, dazu die gefällte Baumart (nichts: kein Baum, dann nur die Nebenprodukte ohne trees)
    bool AppliesTo(GoodType product, std::optional<unsigned> felledTree) const;
};

/// The tech tree of the civilization mode. Created from the WorldDescription (Lua game data)
class TechTree
{
public:
    /// Resolve the raw descriptions. Throws GameDataError for unknown buildings or goods
    explicit TechTree(const WorldDescription& desc);

    unsigned size() const { return static_cast<unsigned>(techs_.size()); }
    bool empty() const { return techs_.empty(); }
    const Technology& get(TechIdx idx) const { return techs_.at(idx); }
    const std::vector<Technology>& GetTechs() const { return techs_; }
    std::optional<TechIdx> find(const std::string& name) const;

    /// True if the building is unlocked by any technology and hence not available at the start
    bool IsLockedAtStart(BuildingType bld) const { return lockedAtStart_[bld]; }
    /// Technologies which unlock the given building
    std::vector<TechIdx> GetTechsUnlocking(BuildingType bld) const;
    /// Knowledge points (whole points) of a finished building of this type
    const KnowledgePoints& GetBuildingKnowledge(BuildingType bld) const { return buildingKnowledge_[bld]; }
    /// AI: The building may be built to make the economy bigger (ai.lua). Others only when the economy needs them
    bool IsAIExpanding(BuildingType bld) const { return aiExpanding_[bld]; }
    /// AI: level of the building in the basic economy (ai.lua), 1 most important. 0: not part of it
    unsigned GetAIBasicEconomyLevel(BuildingType bld) const { return aiBasicLevel_[bld]; }
    /// AI: the start stock of the ware is no surplus (ai.lua)
    bool IsAIStartStockNoSurplus(GoodType good) const { return aiStartStockNoSurplus_[good]; }
    /// AI: at most GetAIBuildingLimitBase() + GetAIBuildingLimitPerArea() * (land / GetAIBuildingLimitAreaSize())
    /// buildings of a type (ai.lua)
    unsigned GetAIBuildingLimitBase() const { return aiBuildingLimitBase_; }
    unsigned GetAIBuildingLimitPerArea() const { return aiBuildingLimitPerArea_; }
    /// Size of an area in nodes (at least 1)
    unsigned GetAIBuildingLimitAreaSize() const { return aiBuildingLimitAreaSize_; }
    /// AI: the storage counts as full at this percentage of its capacity (ai.lua)
    unsigned GetAIStorageFullPercent() const { return aiStorageFullPercent_; }
    /// Byproducts of the building (in order of definition)
    const std::vector<Byproduct>& GetByproducts(BuildingType bld) const { return byproducts_[bld]; }
    /// Wares, workshops and tags defined in lua
    const Content& GetContent() const { return *content_; }
    const std::shared_ptr<const Content>& GetContentPtr() const { return content_; }

private:
    std::shared_ptr<const Content> content_;
    std::vector<Technology> techs_;
    helpers::EnumArray<bool, BuildingType> lockedAtStart_;
    helpers::EnumArray<KnowledgePoints, BuildingType> buildingKnowledge_;
    helpers::EnumArray<bool, BuildingType> aiExpanding_;
    helpers::EnumArray<unsigned, BuildingType> aiBasicLevel_;
    helpers::EnumArray<bool, GoodType> aiStartStockNoSurplus_;
    unsigned aiBuildingLimitBase_, aiBuildingLimitPerArea_, aiBuildingLimitAreaSize_, aiStorageFullPercent_;
    helpers::EnumArray<std::vector<Byproduct>, BuildingType> byproducts_;
};

/// Load the tech tree from the Lua file `default.lua` in the given folder. Throws on error
TechTree loadTechTree(const boost::filesystem::path& folder);
/// Load the tech tree from the game data folder (RTTR/gamedata/civ). Throws on error
TechTree loadDefaultTechTree();

} // namespace civ

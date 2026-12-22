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

/// Ein Eintrag der Warenkosten einer Technologie: `amount` Waren, jede davon irgendeine aus `wares` (alle Waren, die zu
/// den Tags des Eintrags passen, auch gemischt). Beispiel: Stones = 4 nimmt 3 Cobblestones und 1 LoamBrick
struct TechCost
{
    /// Tags des Eintrags, so angezeigt ("Stones")
    std::vector<std::string> tags;
    /// Waren, die zählen, nie leer
    std::vector<GoodType> wares;
    unsigned amount = 0;

    /// Anzeigename: die Tags ("Stones", "Boards/Pine")
    std::string GetName() const;
};

/// A technology with all identifiers resolved to game types
struct Technology
{
    std::string name, title, description;
    unsigned era = 0;
    /// At least one technology of every group must be researched first (a group with one entry: exactly this one)
    std::vector<std::vector<TechIdx>> requirements;
    /// Warenkosten. Einträge mit weniger passenden Waren zuerst: Was nur eine Ware sein kann, wird vor dem bezahlt, was
    /// viele sein können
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
    /// Index des Kosteneintrags mit genau diesen Tags (nullopt: keiner)
    std::optional<unsigned> GetCostIdx(const std::vector<std::string>& tags) const;
};

/// Byproduct of a building (rttr:AddByproduct) with all identifiers resolved
struct Byproduct
{
    GoodType ware;
    /// Nebenprodukte je Produkt in Hundertsteln (100 = 1 je Produkt, 90 = 9 von 10 Produkten). Der Anteil unter 1 wird
    /// je Gebäude angespart (nobUsual::TakeByproducts)
    unsigned amount = 100;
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
    /// AI: the start stock of the ware is no surplus (ai.lua)
    bool IsAIStartStockNoSurplus(GoodType good) const { return aiStartStockNoSurplus_[good]; }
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
    helpers::EnumArray<bool, GoodType> aiStartStockNoSurplus_;
    unsigned aiStorageFullPercent_;
    helpers::EnumArray<std::vector<Byproduct>, BuildingType> byproducts_;
};

/// Load the tech tree from the Lua file `default.lua` in the given folder. Throws on error
TechTree loadTechTree(const boost::filesystem::path& folder);
/// Load the tech tree from the game data folder (RTTR/gamedata/civ). Throws on error
TechTree loadDefaultTechTree();

} // namespace civ

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/TechTree.h"
#include "RttrConfig.h"
#include "civ/Identifiers.h"
#include "files.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "gameData/WorldDescription.h"
#include <algorithm>
#include <chrono>

namespace civ {

unsigned Technology::GetTotalCost() const
{
    unsigned result = 0;
    for(const TechCost& c : cost)
        result += c.amount;
    return result;
}

unsigned Technology::GetTotalKnowledgeCost() const
{
    unsigned result = 0;
    for(const int points : knowledgeCost)
        result += static_cast<unsigned>(points);
    return result;
}

std::optional<unsigned> Technology::GetCostIdx(GoodType good) const
{
    for(unsigned i = 0; i < cost.size(); ++i)
    {
        if(cost[i].good == good)
            return i;
    }
    return std::nullopt;
}

bool Byproduct::AppliesTo(GoodType product) const
{
    // A byproduct is never produced for itself (e.g. when the worker carries a waiting byproduct out)
    if(product == ware)
        return false;
    return perProducts.empty() || helpers::contains(perProducts, product);
}

bool Byproduct::AppliesTo(GoodType product, const std::optional<unsigned> felledTree) const
{
    if(!AppliesTo(product))
        return false;
    return trees.empty() || (felledTree && helpers::contains(trees, *felledTree));
}

TechTree::TechTree(const WorldDescription& desc)
{
    content_ = std::make_shared<const Content>(desc);
    std::fill(lockedAtStart_.begin(), lockedAtStart_.end(), false);
    std::fill(buildingKnowledge_.begin(), buildingKnowledge_.end(), KnowledgePoints{});
    for(const auto& entry : desc.buildingKnowledge)
    {
        const auto bld = content_->FindBuilding(entry.first, true);
        if(!bld)
            throw GameDataError("Knowledge points defined for an invalid building '" + entry.first + "'");
        for(const auto type : helpers::enumRange<KnowledgeType>())
            buildingKnowledge_[*bld][type] = entry.second[static_cast<unsigned>(type)];
    }
    std::fill(aiExpanding_.begin(), aiExpanding_.end(), false);
    for(const std::string& name : desc.aiExpandingBuildings)
    {
        const auto bld = content_->FindBuilding(name, true);
        if(!bld)
            throw GameDataError("Expanding building of the AI is an invalid building '" + name + "'");
        aiExpanding_[*bld] = true;
    }
    std::fill(aiBasicLevel_.begin(), aiBasicLevel_.end(), 0u);
    for(unsigned level = 0; level < desc.aiBasicEconomy.size(); ++level)
    {
        for(const std::string& name : desc.aiBasicEconomy[level])
        {
            const auto bld = content_->FindBuilding(name, true);
            if(!bld)
                throw GameDataError("Basic economy of the AI contains an invalid building '" + name + "'");
            aiBasicLevel_[*bld] = level + 1;
        }
    }
    aiStorageFullPercent_ = desc.aiStorageFullPercent;
    aiBuildingLimitBase_ = desc.aiBuildingLimitBase;
    aiBuildingLimitPerArea_ = desc.aiBuildingLimitPerArea;
    aiBuildingLimitAreaSize_ = std::max(1u, desc.aiBuildingLimitAreaSize);
    std::fill(aiStartStockNoSurplus_.begin(), aiStartStockNoSurplus_.end(), false);
    for(const TagQuery& query : desc.aiStartStockNoSurplus)
    {
        const std::vector<GoodType> wares = content_->FindWares(query);
        if(wares.empty())
        {
            std::string tags;
            for(const std::string& tag : query)
                tags += (tags.empty() ? "" : ", ") + tag;
            throw GameDataError("Start stock of the AI that is no surplus: '" + tags + "' matches no ware");
        }
        for(const GoodType good : wares)
            aiStartStockNoSurplus_[good] = true;
    }
    techs_.reserve(desc.technologies.size());
    for(const TechnologyDesc& techDesc : desc.technologies)
    {
        Technology tech;
        tech.name = techDesc.name;
        tech.title = techDesc.title;
        tech.description = techDesc.description;
        tech.era = techDesc.era;
        for(const auto& reqGroup : techDesc.requirements)
        {
            std::vector<TechIdx> group;
            for(const std::string& req : reqGroup)
            {
                const auto reqIdx = find(req);
                // Checked by the loader already
                if(!reqIdx)
                    throw GameDataError("Technology '" + tech.name + "' requires unknown technology '" + req + "'");
                group.push_back(*reqIdx);
            }
            if(group.empty())
                throw GameDataError("Technology '" + tech.name + "' has an empty group of requirements");
            tech.requirements.push_back(std::move(group));
        }
        for(const auto& entry : techDesc.cost)
        {
            const auto good = content_->FindGood(entry.first);
            if(!good)
                throw GameDataError("Technology '" + tech.name + "' has an invalid cost good '" + entry.first + "'");
            tech.cost.push_back(TechCost{*good, entry.second});
        }
        for(const auto type : helpers::enumRange<KnowledgeType>())
            tech.knowledgeCost[type] = techDesc.knowledge[static_cast<unsigned>(type)];
        std::sort(tech.cost.begin(), tech.cost.end(),
                  [](const TechCost& lhs, const TechCost& rhs) { return lhs.good < rhs.good; });
        tech.minResearchGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(techDesc.time)));
        for(const std::string& bldName : techDesc.unlockedBuildings)
        {
            const auto bld = content_->FindBuilding(bldName);
            if(!bld)
                throw GameDataError("Technology '" + tech.name + "' unlocks an invalid building '" + bldName + "'");
            if(!helpers::contains(tech.unlockedBuildings, *bld))
                tech.unlockedBuildings.push_back(*bld);
            lockedAtStart_[*bld] = true;
        }
        tech.exclusive = techDesc.exclusive;
        if(!techDesc.requiredAddon.empty())
        {
            for(const AddonId id : rttrEnum::values<AddonId>)
            {
                if(rttrEnum::toString(id) == techDesc.requiredAddon)
                    tech.requiredAddon = id;
            }
            if(!tech.requiredAddon)
                throw GameDataError("Technology '" + tech.name + "' requires an invalid addon '"
                                    + techDesc.requiredAddon + "'");
        }
        tech.aiPriority = techDesc.aiPriority;
        techs_.push_back(std::move(tech));
    }

    // Byproducts (after the technologies, as they refer to them)
    for(const ByproductDesc& bpDesc : desc.byproducts)
    {
        const std::string context = "Byproduct of '" + bpDesc.building + "'";
        const auto bld = content_->FindBuilding(bpDesc.building);
        if(!bld)
            throw GameDataError(context + ": not a building");
        if((!BuildingProperties::IsUsual(*bld) && !isCustomBuilding(*bld)) || content_->IsCustomMilitary(*bld))
            throw GameDataError(context + ": only production buildings can have byproducts");
        Byproduct byproduct;
        const std::vector<GoodType> wares = content_->FindWares(bpDesc.ware);
        if(wares.size() != 1u)
        {
            throw GameDataError(context + ": the ware must match exactly 1 ware, but matches "
                                + std::to_string(wares.size()));
        }
        byproduct.ware = wares.front();
        byproduct.amount = bpDesc.amount;
        if(!bpDesc.per.empty())
        {
            byproduct.perProducts = content_->FindWares(bpDesc.per);
            if(byproduct.perProducts.empty())
                throw GameDataError(context + ": 'per' matches no ware");
        }
        if(!bpDesc.technology.empty())
        {
            byproduct.technology = find(bpDesc.technology);
            if(!byproduct.technology)
                throw GameDataError(context + ": unknown technology '" + bpDesc.technology + "'");
        }
        // Nur der Holzfäller in der Arbeitsweise des Originals fällt Bäume
        if(!bpDesc.trees.empty() && (*bld != BuildingType::Woodcutter || content_->GetLuaWork(*bld)))
            throw GameDataError(context
                                + ": tree is only possible for the woodcutter felling trees (no collect object)");
        for(const std::string& treeName : bpDesc.trees)
        {
            const auto tree = content_->FindTreeSpecies(treeName);
            if(!tree)
                throw GameDataError(context + ": unknown tree species '" + treeName + "'");
            byproduct.trees.push_back(*tree);
        }
        byproducts_[*bld].push_back(std::move(byproduct));
        // Höchstens 7 Nebenprodukte auf einmal (eine Fahne fasst 8 Waren): die ohne Baumart und die der Baumart mit den
        // meisten. Nebenprodukte verschiedener Baumarten fallen nie zusammen an
        unsigned withoutTree = 0, mostForTree = 0;
        for(const Byproduct& other : byproducts_[*bld])
        {
            if(other.trees.empty())
                withoutTree += other.amount;
        }
        for(unsigned species = 0; species < content_->GetTreeSpecies().size(); ++species)
        {
            unsigned forTree = 0;
            for(const Byproduct& other : byproducts_[*bld])
            {
                if(helpers::contains(other.trees, species))
                    forTree += other.amount;
            }
            mostForTree = std::max(mostForTree, forTree);
        }
        if(withoutTree + mostForTree > 7u)
            throw GameDataError(context + ": at most 7 byproducts per building (a flag holds at most 8 wares)");
    }
}

std::optional<TechIdx> TechTree::find(const std::string& name) const
{
    for(TechIdx i = 0; i < techs_.size(); ++i)
    {
        if(techs_[i].name == name)
            return i;
    }
    return std::nullopt;
}

std::vector<TechIdx> TechTree::GetTechsUnlocking(BuildingType bld) const
{
    std::vector<TechIdx> result;
    for(TechIdx i = 0; i < techs_.size(); ++i)
    {
        if(helpers::contains(techs_[i].unlockedBuildings, bld))
            result.push_back(i);
    }
    return result;
}

TechTree loadTechTree(const boost::filesystem::path& folder)
{
    WorldDescription desc;
    GameDataLoader loader(desc, folder);
    if(!loader.Load())
        throw GameDataLoadError("Could not load the tech tree from " + folder.string());
    return TechTree(desc);
}

TechTree loadDefaultTechTree()
{
    return loadTechTree(RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
}

} // namespace civ

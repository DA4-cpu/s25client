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

std::string TechCost::GetName() const
{
    std::string result;
    for(const std::string& tag : tags)
        result += (result.empty() ? "" : "/") + tag;
    return result;
}

std::optional<unsigned> Technology::GetCostIdx(const std::vector<std::string>& tags) const
{
    for(unsigned i = 0; i < cost.size(); ++i)
    {
        if(cost[i].tags == tags)
            return i;
    }
    return std::nullopt;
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
    aiStorageFullPercent_ = desc.aiStorageFullPercent;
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
        // Warenkosten: jeder Eintrag eine Tag-Abfrage wie bei den Baukosten (Nutzer, 2026-12-22)
        for(const CostDesc& entry : techDesc.cost)
        {
            TechCost techCost{entry.tags, content_->FindWares(entry.tags), entry.amount};
            if(techCost.wares.empty())
            {
                throw GameDataError("Technology '" + tech.name + "': cost '" + techCost.GetName()
                                    + "' matches no ware");
            }
            if(tech.GetCostIdx(entry.tags))
                throw GameDataError("Technology '" + tech.name + "': cost '" + techCost.GetName() + "' is there twice");
            tech.cost.push_back(std::move(techCost));
        }
        for(const auto type : helpers::enumRange<KnowledgeType>())
            tech.knowledgeCost[type] = techDesc.knowledge[static_cast<unsigned>(type)];
        std::stable_sort(tech.cost.begin(), tech.cost.end(),
                         [](const TechCost& lhs, const TechCost& rhs) { return lhs.wares.size() < rhs.wares.size(); });
        tech.minResearchGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(techDesc.time)));
        for(const std::string& bldName : techDesc.unlockedBuildings)
        {
            const auto bld = content_->FindBuilding(bldName);
            if(!bld)
                throw GameDataError("Technology '" + tech.name + "' unlocks an invalid building '" + bldName + "'");
            if(!content_->IsUsed(*bld))
            {
                throw GameDataError("Technology '" + tech.name + "' unlocks the building '" + bldName
                                    + "' switched off with enabled = false (rttr:SetBuilding)");
            }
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
        tech.transportCapacity = techDesc.transportCapacity;
        if(tech.transportCapacity > 0)
            transportTechs_.emplace_back(static_cast<TechIdx>(techs_.size()), tech.transportCapacity);
        techs_.push_back(std::move(tech));
    }

    // Produkte mit technology (die Nummern in Content sind die Reihenfolge in techtree.lua, also die von techs_)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const Products* products = content_->GetProducts(bld);
        if(!products)
            continue;
        const auto add = [&](const int technology, const GoodType good) {
            if(technology < 0)
                return;
            auto& unlocked = techs_.at(static_cast<unsigned>(technology)).unlockedProducts;
            if(!helpers::contains(unlocked, std::make_pair(bld, good)))
                unlocked.emplace_back(bld, good);
        };
        for(const auto& [good, technology] : products->productTechs)
            add(technology, good);
        for(const ProductionRecipe& recipe : products->recipes)
        {
            for(const RecipeProduct& product : recipe.products)
            {
                for(const GoodType good : product.GetWares())
                    add(product.technology, good);
            }
        }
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

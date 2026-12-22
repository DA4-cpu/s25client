// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/PlayerResearch.h"
#include "SerializedGameData.h"
#include "civ/Content.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "s25util/Log.h"
#include <algorithm>

namespace civ {

unsigned PlayerResearch::GetNumResearched() const
{
    return static_cast<unsigned>(std::count(researched_.begin(), researched_.end(), true));
}

const PlayerResearch::Progress* PlayerResearch::GetProgress(TechIdx tech) const
{
    const auto it = progress_.find(tech);
    return it == progress_.end() ? nullptr : &it->second;
}

PlayerResearch::Progress& PlayerResearch::GetOrCreateProgress(const TechTree& techTree, TechIdx tech)
{
    Progress& progress = progress_[tech];
    progress.paid.resize(techTree.get(tech).cost.size(), 0u);
    return progress;
}

std::optional<PlayerResearch::Progress> PlayerResearch::RemoveProgress(TechIdx tech)
{
    const auto it = progress_.find(tech);
    if(it == progress_.end())
        return std::nullopt;
    Progress result = std::move(it->second);
    progress_.erase(it);
    return result;
}

void PlayerResearch::SetResearched(TechIdx tech)
{
    if(researched_.size() <= tech)
        researched_.resize(tech + 1, false);
    researched_[tech] = true;
    progress_.erase(tech);
    if(current_ == tech)
        current_.reset();
}

void PlayerResearch::AddSpentKnowledge(const KnowledgePoints& tenths)
{
    for(const auto type : helpers::enumRange<KnowledgeType>())
        spentKnowledge_[type] += tenths[type];
}

PlayerResearch::KnowledgeDistribution PlayerResearch::GetKnowledgeDistribution(const TechTree& techTree) const
{
    return knowledgeDistribution_ ? *knowledgeDistribution_ : techTree.GetContent().GetDefaultKnowledgeDistribution();
}

void PlayerResearch::SetKnowledgeDistribution(const KnowledgeDistribution& distribution)
{
    KnowledgeDistribution clamped = distribution;
    for(uint8_t& value : clamped)
        value = std::min(value, static_cast<uint8_t>(10));
    knowledgeDistribution_ = clamped;
}

PlayerResearch::ToolMaterialPriorities PlayerResearch::GetToolMaterialPriorities(const Content& content) const
{
    const auto& materials = content.GetToolMaterials();
    ToolMaterialPriorities result(materials.size());
    for(unsigned i = 0; i < materials.size(); ++i)
    {
        // Materials added to the lua files after the player changed the setting get their default
        if(toolMaterialPriorities_ && i < toolMaterialPriorities_->size())
            result[i] = (*toolMaterialPriorities_)[i];
        else
            result[i] = materials[i].defaultPriority;
    }
    return result;
}

void PlayerResearch::SetToolMaterialPriorities(const ToolMaterialPriorities& priorities)
{
    ToolMaterialPriorities clamped = priorities;
    for(uint8_t& value : clamped)
        value = std::min(value, static_cast<uint8_t>(10));
    toolMaterialPriorities_ = clamped;
}

// Technologies are stored by name and costs by their tags so that changes of the (Lua) tech tree
// don't break existing savegames. Unknown technologies are dropped when loading.
void PlayerResearch::Serialize(SerializedGameData& sgd, const TechTree& techTree) const
{
    std::vector<TechIdx> researchedTechs;
    for(TechIdx i = 0; i < researched_.size(); ++i)
    {
        if(researched_[i])
            researchedTechs.push_back(i);
    }
    sgd.PushUnsignedInt(static_cast<unsigned>(researchedTechs.size()));
    for(const TechIdx tech : researchedTechs)
        sgd.PushString(techTree.get(tech).name);

    sgd.PushString(current_ ? techTree.get(*current_).name : std::string());

    sgd.PushUnsignedInt(static_cast<unsigned>(progress_.size()));
    for(const auto& entry : progress_)
    {
        const Technology& tech = techTree.get(entry.first);
        sgd.PushString(tech.name);
        sgd.PushUnsignedInt(entry.second.researchedGFs);
        sgd.PushUnsignedInt(static_cast<unsigned>(tech.cost.size()));
        for(unsigned i = 0; i < tech.cost.size(); ++i)
        {
            sgd.PushUnsignedInt(static_cast<unsigned>(tech.cost[i].tags.size()));
            for(const std::string& tag : tech.cost[i].tags)
                sgd.PushString(tag);
            sgd.PushUnsignedInt(entry.second.paid.at(i));
        }
        sgd.PushUnsignedInt(static_cast<unsigned>(entry.second.paidWares.size()));
        for(const auto& [good, amount] : entry.second.paidWares)
        {
            helpers::pushEnum<uint16_t>(sgd, good);
            sgd.PushUnsignedInt(amount);
        }
    }

    for(const int spent : spentKnowledge_)
        sgd.PushSignedInt(spent);

    sgd.PushBool(knowledgeDistribution_.has_value());
    if(knowledgeDistribution_)
    {
        for(const uint8_t value : *knowledgeDistribution_)
            sgd.PushUnsignedChar(value);
    }

    sgd.PushBool(toolMaterialPriorities_.has_value());
    if(toolMaterialPriorities_)
    {
        sgd.PushUnsignedInt(static_cast<unsigned>(toolMaterialPriorities_->size()));
        for(const uint8_t value : *toolMaterialPriorities_)
            sgd.PushUnsignedChar(value);
    }
}

void PlayerResearch::Deserialize(SerializedGameData& sgd, const TechTree& techTree)
{
    researched_.clear();
    current_.reset();
    progress_.clear();
    spentKnowledge_ = KnowledgePoints{};
    knowledgeDistribution_.reset();
    toolMaterialPriorities_.reset();

    const unsigned numResearched = sgd.PopUnsignedInt();
    for(unsigned i = 0; i < numResearched; ++i)
    {
        const std::string name = sgd.PopString();
        if(const auto tech = techTree.find(name))
            SetResearched(*tech);
        else
            LOG.write("Savegame: Ignoring unknown researched technology '%1%'\n") % name;
    }

    const std::string currentName = sgd.PopString();
    if(!currentName.empty())
        current_ = techTree.find(currentName);

    const unsigned numProgress = sgd.PopUnsignedInt();
    for(unsigned i = 0; i < numProgress; ++i)
    {
        const std::string name = sgd.PopString();
        const unsigned researchedGFs = sgd.PopUnsignedInt();
        const unsigned numCosts = sgd.PopUnsignedInt();
        const auto tech = techTree.find(name);
        Progress* progress = nullptr;
        if(tech && !IsResearched(*tech))
        {
            progress = &GetOrCreateProgress(techTree, *tech);
            progress->researchedGFs = researchedGFs;
        }
        for(unsigned j = 0; j < numCosts; ++j)
        {
            std::vector<std::string> tags(sgd.PopUnsignedInt());
            for(std::string& tag : tags)
                tag = sgd.PopString();
            const unsigned paid = sgd.PopUnsignedInt();
            if(!progress)
                continue;
            // Cost entries may have changed -> match by tags and never store more than needed
            if(const auto costIdx = techTree.get(*tech).GetCostIdx(tags))
                progress->paid[*costIdx] = std::min(paid, techTree.get(*tech).cost[*costIdx].amount);
        }
        const unsigned numPaidWares = sgd.PopUnsignedInt();
        for(unsigned j = 0; j < numPaidWares; ++j)
        {
            const auto good = helpers::popEnum<GoodType>(sgd);
            const unsigned amount = sgd.PopUnsignedInt();
            if(progress)
                progress->paidWares[good] = amount;
        }
    }
    if(current_ && IsResearched(*current_))
        current_.reset();

    if(sgd.GetGameDataVersion() >= 17)
    {
        for(int& spent : spentKnowledge_)
            spent = sgd.PopSignedInt();
    } else
    {
        // Savegames from before knowledge points: Act as if the current costs were paid
        for(TechIdx tech = 0; tech < researched_.size(); ++tech)
        {
            if(researched_[tech])
                AddSpentKnowledge(toTenths(techTree.get(tech).knowledgeCost));
        }
    }

    // Regulator "Wissen" (older savegames: default)
    if(sgd.GetGameDataVersion() >= 19 && sgd.PopBool())
    {
        KnowledgeDistribution distribution;
        for(uint8_t& value : distribution)
            value = sgd.PopUnsignedChar();
        SetKnowledgeDistribution(distribution);
    }

    // Regulator "Werkzeuge" (older savegames: default)
    if(sgd.GetGameDataVersion() >= 22 && sgd.PopBool())
    {
        ToolMaterialPriorities priorities(sgd.PopUnsignedInt());
        for(uint8_t& value : priorities)
            value = sgd.PopUnsignedChar();
        SetToolMaterialPriorities(priorities);
    }

    // Own regulators of older savegames (removed: the distribution of all wares steers the workshops)
    if(sgd.GetGameDataVersion() >= 23 && sgd.GetGameDataVersion() < 30)
    {
        const unsigned numRegulators = sgd.PopUnsignedInt();
        for(unsigned i = 0; i < numRegulators; ++i)
        {
            sgd.PopString();
            const unsigned numValues = sgd.PopUnsignedInt();
            for(unsigned v = 0; v < numValues; ++v)
                sgd.PopUnsignedChar();
        }
    }
}

} // namespace civ

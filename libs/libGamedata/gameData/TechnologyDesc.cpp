// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TechnologyDesc.h"
#include "WorldDescription.h"
#include "helpers/containerUtils.h"
#include "lua/CheckedLuaTable.h"
#include <set>

const std::array<const char*, 3> KNOWLEDGE_LUA_NAMES = {"LWP", "IWP", "MWP"};

KnowledgeValues parseKnowledge(const kaguya::LuaTable& table, bool allowNegative, const std::string& context)
{
    for(const std::string& key : table.keys<std::string>())
    {
        if(!helpers::contains(KNOWLEDGE_LUA_NAMES, key))
            throw GameDataError(context + ": unknown kind of knowledge '" + key + "' (allowed: LWP, IWP, MWP)");
    }
    KnowledgeValues result{};
    for(unsigned i = 0; i < result.size(); ++i)
    {
        const kaguya::LuaRef value = table[KNOWLEDGE_LUA_NAMES[i]];
        if(value.isNilref())
            continue;
        if(!value.isType<int>())
            throw GameDataError(context + ": " + KNOWLEDGE_LUA_NAMES[i] + " must be a whole number");
        result[i] = value.get<int>();
        if(!allowNegative && result[i] < 0)
            throw GameDataError(context + ": " + KNOWLEDGE_LUA_NAMES[i] + " must not be negative");
    }
    return result;
}

TechnologyDesc::TechnologyDesc(CheckedLuaTable luaData, const WorldDescription& worldDesc)
{
    luaData.getOrThrow(name, "name");
    if(name.empty())
        throw GameDataError("Technology without name");
    title = luaData.getOrDefault("title", name);
    description = luaData.getOrDefault("description", std::string());
    era = luaData.getOrDefault("era", 0u);
    if(era > 6)
        throw GameDataError("Technology '" + name + "': era must be in [0, 6]");

    // requires = { "a", { "b", "c" } }: a and (b or c)
    if(const auto requiresTable = luaData.getOptional<kaguya::LuaTable>("requires"))
    {
        const std::string context = "Technology '" + name + "', requires";
        for(const kaguya::LuaRef& entry : requiresTable->values())
        {
            std::vector<std::string> group;
            if(entry.type() == kaguya::LuaRef::TYPE_STRING)
                group.push_back(entry.get<std::string>());
            else if(entry.type() == kaguya::LuaRef::TYPE_TABLE)
            {
                for(const kaguya::LuaRef& alternative : entry.get<kaguya::LuaTable>().values())
                {
                    if(alternative.type() != kaguya::LuaRef::TYPE_STRING)
                        throw GameDataError(context + ": a list of alternatives may only contain names");
                    group.push_back(alternative.get<std::string>());
                }
                if(group.size() < 2u)
                {
                    throw GameDataError(context
                                        + ": a list inside requires needs at least 2 technologies (one of them is "
                                          "required)");
                }
            } else
                throw GameDataError(context + ": expected names or lists of names");
            requirements.push_back(std::move(group));
        }
    }
    std::set<std::string> seenRequirements;
    for(const auto& group : requirements)
    {
        for(const std::string& req : group)
        {
            // Requiring earlier definition guarantees that there are no cycles
            if(!worldDesc.technologies.getIndex(req))
                throw GameDataError("Technology '" + name + "' requires unknown technology '" + req
                                    + "'. Prerequisites must be defined before the technology using them.");
            if(!seenRequirements.insert(req).second)
                throw GameDataError("Technology '" + name + "' requires '" + req + "' twice");
        }
    }

    if(const auto costValue = luaData.getOptional<kaguya::LuaRef>("cost"))
        cost = parseTechnologyCost(*costValue, "Technology '" + name + "', cost");
    if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
        knowledge = parseKnowledge(*knowledgeTable, false, "Technology '" + name + "'");
    time = luaData.getOrDefault("time", 0u);

    if(auto unlocks = luaData.getOptional<CheckedLuaTable>("unlocks"))
    {
        unlockedBuildings = unlocks->getOrDefault("buildings", std::vector<std::string>());
        if(auto transport = unlocks->getOptional<CheckedLuaTable>("transport"))
        {
            transport->getOrThrow(transportCapacity, "capacity");
            if(transportCapacity < 1 || transportCapacity > 8)
                throw GameDataError("Technology '" + name + "': the capacity of the transport must be in [1, 8]");
            transport->checkUnused();
        }
        unlocks->checkUnused();
    }
    exclusive = luaData.getOrDefault("exclusive", false);
    requiredAddon = luaData.getOrDefault("addon", std::string());
    aiPriority = luaData.getOrDefault("aiPriority", 0);
    luaData.checkUnused();
}

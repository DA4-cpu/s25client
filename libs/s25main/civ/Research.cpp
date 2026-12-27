// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Research.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "civ/Guests.h"
#include "civ/PlayerResearch.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "postSystem/PostMsg.h"
#include "world/GameWorld.h"
#include "gameTypes/Inventory.h"
#include "s25util/Log.h"
#include <algorithm>
#include <limits>
#include <map>
#include <memory>

namespace civ {

bool isEnabled(const GameWorldBase& world)
{
    return world.GetGGS().isEnabled(AddonId::CIVILIZATION);
}

std::optional<unsigned> getExclusiveOwner(const GameWorldBase& world, TechIdx tech)
{
    if(!world.GetTechTree().get(tech).exclusive)
        return std::nullopt;
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        if(world.GetPlayer(i).GetResearch().IsResearched(tech))
            return i;
    }
    return std::nullopt;
}

TechState getTechState(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    const PlayerResearch& research = world.GetPlayer(playerId).GetResearch();
    if(research.IsResearched(tech))
        return TechState::Researched;
    const Technology& technology = world.GetTechTree().get(tech);
    if(technology.requiredAddon && !world.GetGGS().isEnabled(*technology.requiredAddon))
        return TechState::Unavailable;
    if(getExclusiveOwner(world, tech))
        return TechState::TakenByOther;
    for(const std::vector<TechIdx>& group : technology.requirements)
    {
        if(!helpers::contains_if(group, [&research](const TechIdx req) { return research.IsResearched(req); }))
            return TechState::MissingRequirements;
    }
    if(research.GetCurrent() == tech)
        return TechState::InProgress;
    return TechState::Available;
}

bool canResearch(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    const TechState state = getTechState(world, playerId, tech);
    return state == TechState::Available || state == TechState::InProgress;
}

void applyBuildingAvailability(GamePlayer& player)
{
    const TechTree& techTree = player.GetGameWorld().GetTechTree();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(techTree.IsLockedAtStart(bld))
            player.DisableBuilding(bld);
    }
    const PlayerResearch& research = player.GetResearch();
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        if(!research.IsResearched(tech))
            continue;
        for(const BuildingType bld : techTree.get(tech).unlockedBuildings)
            player.EnableBuilding(bld);
    }
}

void startGame(GameWorld& world)
{
    if(!isEnabled(world))
        return;
    const Content& content = world.GetTechTree().GetContent();
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        GamePlayer& player = world.GetPlayer(i);
        applyBuildingAvailability(player);
        // Träger in den Lagern statt auf den Straßen (T84)
        for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
            wh->StartPorterEvent();
        // Ein Hauptquartier, das vor den Spieldaten auf der Karte stand (nur in Tests), ist noch keine Behausung
        for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
        {
            if(!player.GetPopulation().GetDwelling(*wh))
                player.GetPopulation().AddBuilding(*wh);
        }
        // Workshops defined in lua consume their input wares, libraries take all knowledge media
        for(unsigned bldIdx = 0; bldIdx < content.GetNumBuildings(); ++bldIdx)
        {
            const BuildingType bld = getCustomBuilding(bldIdx);
            const CustomBuilding& building = *content.GetBuilding(bld);
            for(const InputSlot& input : building.workDesc.inputs)
            {
                for(const GoodType good : input.wares)
                    player.AddWareClient(good, bld);
            }
            if(building.IsLibrary())
            {
                for(const GoodType medium : content.GetKnowledgeMedia())
                    player.AddWareClient(medium, bld);
            }
        }
    }
}

void startNewGame(GameWorld& world)
{
    if(!isEnabled(world))
        return;
    // Gäste auf die Wirte der Karte (rttr:AddMapResource mit host)
    addGuestsOnMap(world);
    const bool hasToolReform = world.GetTechTree().GetContent().HasToolReform();
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        GamePlayer& player = world.GetPlayer(i);
        if(hasToolReform)
        {
            for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
                wh->ConvertWorkersForToolReform();
        }
        // Erst danach stehen Berufe und Siedler ohne Beruf fest, die zu Beginn da sind (T18 „Wohnhäuser“)
        player.GetPopulation().StartGame(static_cast<unsigned>(world.GetGGS().startWares));
    }
}

bool setResearch(GameWorld& world, unsigned playerId, std::optional<TechIdx> tech)
{
    if(!isEnabled(world))
        return false;
    PlayerResearch& research = world.GetPlayer(playerId).GetResearch();
    if(!tech)
    {
        research.SetCurrent(std::nullopt);
        return true;
    }
    if(*tech >= world.GetTechTree().size() || !canResearch(world, playerId, *tech))
        return false;
    research.SetCurrent(tech);
    return true;
}

namespace {
    /// Take up to `amount` wares from the warehouses of the player. Returns the number of wares taken
    unsigned takeWaresFromWarehouses(GamePlayer& player, GoodType good, unsigned amount)
    {
        unsigned taken = 0;
        for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
        {
            if(taken >= amount)
                break;
            taken += wh->TakeWares(good, amount - taken, WareUse::Research);
        }
        return taken;
    }

    /// Waren dieser Art in allen Lagern des Spielers
    unsigned countInWarehouses(const GamePlayer& player, const GoodType good)
    {
        unsigned result = 0;
        for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
            result += wh->GetNumRealWares(good);
        return result;
    }

    /// Bezahlt bis zu `amount` Waren eines Kosteneintrags aus den Lagern. Passen mehrere Waren, geht immer eine der
    /// Ware weg, von der gerade am meisten liegt (gleich viele: die zuerst definierte). Gibt zurück, wie viele bezahlt
    /// wurden
    unsigned payCost(GamePlayer& player, const TechCost& cost, const unsigned amount,
                     PlayerResearch::Progress& progress)
    {
        std::vector<unsigned> stocks;
        for(const GoodType good : cost.wares)
            stocks.push_back(countInWarehouses(player, good));
        std::vector<unsigned> take(cost.wares.size(), 0u);
        for(unsigned i = 0; i < amount; ++i)
        {
            const auto most = std::max_element(stocks.begin(), stocks.end());
            if(*most == 0)
                break;
            --*most;
            ++take[static_cast<unsigned>(most - stocks.begin())];
        }
        unsigned paid = 0;
        for(unsigned w = 0; w < cost.wares.size(); ++w)
        {
            if(take[w] == 0)
                continue;
            const unsigned taken = takeWaresFromWarehouses(player, cost.wares[w], take[w]);
            if(taken > 0)
                progress.paidWares[cost.wares[w]] += taken;
            paid += taken;
        }
        return paid;
    }

    /// Return the paid costs to the first warehouse of the player (if any)
    void refund(GamePlayer& player, const PlayerResearch::Progress& progress)
    {
        nobBaseWarehouse* wh = player.GetFirstWH();
        if(!wh)
            return;
        GoodCounts goods;
        for(const auto& [good, amount] : progress.paidWares)
            goods[good] += amount;
        wh->AddToInventory(goods, true, WareSource::Refund);
    }

    void sendMessage(GameWorld& world, unsigned playerId, const std::string& text)
    {
        world.GetPlayer(playerId).SendPostMessage(
          std::make_unique<PostMsg>(world.GetEvMgr().GetCurrentGF(), text, PostCategory::Economy));
    }
} // namespace

void completeResearch(GameWorld& world, unsigned playerId, TechIdx tech)
{
    const TechTree& techTree = world.GetTechTree();
    const Technology& technology = techTree.get(tech);
    GamePlayer& player = world.GetPlayer(playerId);
    PlayerResearch& research = player.GetResearch();
    if(research.IsResearched(tech))
        return;
    research.AddSpentKnowledge(toTenths(technology.knowledgeCost));
    research.SetResearched(tech);
    for(const BuildingType bld : technology.unlockedBuildings)
        player.EnableBuilding(bld);
    sendMessage(world, playerId, helpers::format(_("Forschung abgeschlossen: %1%"), _(technology.title)));

    if(!technology.exclusive)
        return;
    // Nobody else can get this technology anymore
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        if(i == playerId)
            continue;
        GamePlayer& otherPlayer = world.GetPlayer(i);
        PlayerResearch& otherResearch = otherPlayer.GetResearch();
        const bool wasResearching = otherResearch.GetCurrent() == tech;
        if(wasResearching)
            otherResearch.SetCurrent(std::nullopt);
        if(const auto progress = otherResearch.RemoveProgress(tech))
            refund(otherPlayer, *progress);
        if(wasResearching)
        {
            sendMessage(world, i,
                        helpers::format(_("%1% hat \"%2%\" zuerst erforscht. Bereits bezahlte Waren wurden erstattet."),
                                        player.name, _(technology.title)));
        }
    }
}

void update(GameWorld& world, unsigned numGFs)
{
    if(!isEnabled(world))
        return;
    const TechTree& techTree = world.GetTechTree();
    for(unsigned playerId = 0; playerId < world.GetNumPlayers(); ++playerId)
    {
        GamePlayer& player = world.GetPlayer(playerId);
        if(!player.isUsed() || player.IsDefeated())
            continue;
        PlayerResearch& research = player.GetResearch();
        const std::optional<TechIdx> current = research.GetCurrent();
        if(!current)
            continue;
        if(!canResearch(world, playerId, *current))
        {
            // Should not happen (exclusive techs are handled on completion) but be safe
            research.SetCurrent(std::nullopt);
            continue;
        }
        const Technology& tech = techTree.get(*current);
        PlayerResearch::Progress& progress = research.GetOrCreateProgress(techTree, *current);
        progress.researchedGFs += numGFs;
        bool allPaid = true;
        for(unsigned i = 0; i < tech.cost.size(); ++i)
        {
            unsigned& paid = progress.paid[i];
            if(paid < tech.cost[i].amount)
                paid += payCost(player, tech.cost[i], tech.cost[i].amount - paid, progress);
            if(paid < tech.cost[i].amount)
                allPaid = false;
        }
        // Knowledge points are only checked (and spent) when everything else is done
        if(allPaid && progress.researchedGFs >= tech.minResearchGFs && hasEnoughKnowledge(world, playerId, *current))
            completeResearch(world, playerId, *current);
    }
}

KnowledgePoints getMissingKnowledge(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    const KnowledgePoints cost = toTenths(world.GetTechTree().get(tech).knowledgeCost);
    KnowledgePoints missing{};
    if(std::all_of(cost.begin(), cost.end(), [](int points) { return points <= 0; }))
        return missing;
    const KnowledgePoints available = calcAvailableKnowledge(world.GetPlayer(playerId));
    for(const auto type : helpers::enumRange<KnowledgeType>())
    {
        if(cost[type] > 0 && available[type] < cost[type])
            missing[type] = cost[type] - available[type];
    }
    return missing;
}

KnowledgePoints getOpenKnowledge(const GameWorldBase& world, const unsigned playerId)
{
    const TechTree& techTree = world.GetTechTree();
    std::vector<TechState> states;
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
        states.push_back(getTechState(world, playerId, tech));
    // Erreichbar: jede Gruppe der Voraussetzungen hat eine erforschte oder erreichbare Technologie. Durchgänge, bis
    // keine mehr dazukommt
    std::vector<bool> reachable(techTree.size(), false);
    for(bool changed = true; changed;)
    {
        changed = false;
        for(TechIdx tech = 0; tech < techTree.size(); ++tech)
        {
            if(reachable[tech] || states[tech] == TechState::Unavailable || states[tech] == TechState::TakenByOther)
                continue;
            const auto& requirements = techTree.get(tech).requirements;
            const bool isReachable =
              states[tech] == TechState::Researched
              || std::all_of(requirements.begin(), requirements.end(), [&](const std::vector<TechIdx>& group) {
                     return helpers::contains_if(group, [&](const TechIdx req) { return reachable[req]; });
                 });
            if(isReachable)
                reachable[tech] = changed = true;
        }
    }
    KnowledgePoints result{};
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        if(!reachable[tech] || states[tech] == TechState::Researched)
            continue;
        const KnowledgePoints cost = toTenths(techTree.get(tech).knowledgeCost);
        for(const auto type : helpers::enumRange<KnowledgeType>())
            result[type] += std::max(0, cost[type]);
    }
    return result;
}

bool hasEnoughKnowledge(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    const KnowledgePoints missing = getMissingKnowledge(world, playerId, tech);
    return std::all_of(missing.begin(), missing.end(), [](int points) { return points == 0; });
}

bool isAffordable(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    if(!hasEnoughKnowledge(world, playerId, tech))
        return false;
    const Technology& technology = world.GetTechTree().get(tech);
    const GamePlayer& player = world.GetPlayer(playerId);
    const PlayerResearch::Progress* progress = player.GetResearch().GetProgress(tech);
    // Was die Einträge vor diesem schon von jeder Ware nehmen (eine Ware kann zu mehreren Einträgen passen)
    std::map<GoodType, unsigned> reserved;
    for(unsigned i = 0; i < technology.cost.size(); ++i)
    {
        const unsigned paid = progress ? progress->paid.at(i) : 0u;
        if(paid >= technology.cost[i].amount)
            continue;
        unsigned missing = technology.cost[i].amount - paid;
        for(const GoodType good : technology.cost[i].wares)
        {
            unsigned stock = 0;
            for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
                stock += wh->GetNumRealWares(good);
            stock -= std::min(stock, reserved[good]);
            const unsigned taken = std::min(stock, missing);
            reserved[good] += taken;
            missing -= taken;
        }
        if(missing > 0)
            return false;
    }
    return true;
}

unsigned getAmountPaid(const GameWorldBase& world, unsigned playerId, TechIdx tech)
{
    const PlayerResearch::Progress* progress = world.GetPlayer(playerId).GetResearch().GetProgress(tech);
    unsigned result = 0;
    if(progress)
    {
        for(const unsigned paid : progress->paid)
            result += paid;
    }
    return result;
}

std::optional<TechIdx> chooseResearchForAI(const GameWorldBase& world, unsigned playerId,
                                           std::optional<TechIdx> exclude)
{
    const TechTree& techTree = world.GetTechTree();
    std::optional<TechIdx> best;
    bool bestAffordable = false;
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        if(tech == exclude)
            continue;
        const TechState state = getTechState(world, playerId, tech);
        if(state != TechState::Available && state != TechState::InProgress)
            continue;
        const bool affordable = isAffordable(world, playerId, tech);
        if(!best)
        {
            best = tech;
            bestAffordable = affordable;
            continue;
        }
        const Technology& cur = techTree.get(tech);
        const Technology& bestTech = techTree.get(*best);
        bool isBetter;
        if(affordable != bestAffordable)
            isBetter = affordable;
        else if(cur.aiPriority != bestTech.aiPriority)
            isBetter = cur.aiPriority > bestTech.aiPriority;
        else if(cur.GetTotalCost() + cur.GetTotalKnowledgeCost()
                != bestTech.GetTotalCost() + bestTech.GetTotalKnowledgeCost())
            isBetter = cur.GetTotalCost() + cur.GetTotalKnowledgeCost()
                       < bestTech.GetTotalCost() + bestTech.GetTotalKnowledgeCost();
        else
            isBetter = cur.era < bestTech.era;
        if(isBetter)
        {
            best = tech;
            bestAffordable = affordable;
        }
    }
    return best;
}

} // namespace civ

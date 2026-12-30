// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/ToolBenefit.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <optional>

namespace civ {

namespace {
    /// Wert eines Arbeitsschritts in Hundertsteln: das wertvollste Produkt oder die wertvollste Gruppe
    Worth calcStepWorth(const GameWorldBase& world, const nobUsual& building, const std::vector<GoodType>& tools)
    {
        const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
        const WareDistribution& distribution = owner.GetWareDistribution();
        const Products* products = getActiveContent().GetProducts(building.GetBuildingType());
        // Zuerst das, was gebraucht wird. Ist es nichts, alles
        std::optional<Worth> wanted, any;
        const auto add = [&](const bool isWanted, const Worth worth) {
            if(isWanted && (!wanted || worth > *wanted))
                wanted = worth;
            if(!any || worth > *any)
                any = worth;
        };
        if(products && !products->recipes.empty())
        {
            for(unsigned r = 0; r < building.GetNumRecipes(); ++r)
                add(isRecipeWanted(world, building, r), calcRecipeWorth(world, building, r, tools));
            return wanted ? *wanted : any.value_or(0);
        }
        const BuildingProducts& all = getBuildingProducts(world, building.GetBuildingType());
        const Worth inputs = calcInputsWorth(world, building, 0, tools);
        for(unsigned i = 0; i < all.products.size(); ++i)
        {
            const GoodType good = all.products[i];
            if(!all.IsUnlocked(owner, i) || all.IsOnlyReturned(good))
                continue;
            const Worth perStep = static_cast<Worth>(building.CalcOutputRatio(tools, good)) * 100
                                  / std::max(1u, products ? products->GetProductSteps(good) : 100u);
            add(!distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0,
                perStep * getChoiceWorth(distribution, good) - inputs);
        }
        return wanted ? *wanted : any.value_or(0);
    }

    /// Was ein Arbeitsschritt ohne Werkzeug an Lohn und Ertrag des Gebäudes kostet, in Hundertsteln. So viel spart
    /// mindestens, wer ihn nicht mehr braucht: Ein Werkzeug lohnt sich auch dann, wenn niemand mehr von der Ware will,
    /// solange es mehr Arbeit spart, als es kostet
    Worth calcStepCost(const Content& content, const WareValues& worths, const BuildingType bld)
    {
        const WorkTimes times = content.GetWorkTimes(bld);
        const unsigned baseSpeed = content.GetBuildingTools(bld).baseSpeed;
        const Worth stepGFs = static_cast<Worth>(times.work + times.wait + times.waitAfter) * 100
                              / static_cast<Worth>(baseSpeed > 0 ? baseSpeed : 100u);
        const ProductionCosts& costs = worths.GetCosts();
        const Worth perMinute = costs.GetMinuteWage(bld) + costs.GetYieldOf(worths.GetBuildingWorth(bld, true));
        return perMinute * 100 * stepGFs / static_cast<Worth>(EconomyStatistics::GetGFsPerMinute());
    }

    /// Der billigste Treibstoff der Art, den der Spieler bekommen kann, für einen Arbeitsschritt in Hundertsteln.
    /// Nichts: Er bekommt keinen
    std::optional<Worth> calcFuelWorth(const WareDistribution& distribution, const Fuel& fuel)
    {
        std::optional<Worth> cheapest;
        for(const GoodType good : getActiveContent().GetFuelKinds()[fuel.kind])
        {
            if(!distribution.GetWorths().IsObtainable(good))
                continue;
            const Worth worth = getChoiceWorth(distribution, good) * static_cast<Worth>(fuel.amount) / fuel.per;
            if(!cheapest || worth < *cheapest)
                cheapest = worth;
        }
        return cheapest;
    }
} // namespace

ToolBenefit calcToolBenefit(const GameWorldBase& world, const nobUsual& building, const std::vector<GoodType>& tools)
{
    const Content& content = getActiveContent();
    const WareDistribution& distribution = world.GetPlayer(building.GetPlayer()).GetWareDistribution();
    // Ein Werkzeug, dessen Treibstoff der Spieler nicht bekommt, wirkt nicht
    std::vector<GoodType> working;
    // Treibstoff und Verschleiß je Arbeitsschritt
    Worth toolCosts = 0, toolSpeed = 0;
    for(const GoodType good : tools)
    {
        const ToolInfo* info = content.GetTool(good);
        if(!info)
            continue;
        if(info->fuel.IsNeeded())
        {
            const auto worth = calcFuelWorth(distribution, info->fuel);
            if(!worth)
                continue;
            toolCosts += *worth;
        }
        working.push_back(good);
        toolSpeed += info->speed;
        if(info->durability > 0)
            toolCosts += distribution.GetWorths().GetWorth(good) * 100 / static_cast<Worth>(info->durability);
    }
    // Der Weg nach draußen wird mit einem Werkzeug nicht kürzer, nur die Arbeit dort: Sein Tempo zählt halb. Deshalb
    // hier alles mal 2
    const bool isOutside = world.GetDistributionData().worksOutside[building.GetBuildingType()];
    const Worth speed = 2 * static_cast<Worth>(content.GetBuildingTools(building.GetBuildingType()).baseSpeed)
                        + (isOutside ? 1 : 2) * toolSpeed;
    ToolBenefit result;
    const Worth stepWorth = std::max(calcStepWorth(world, building, working),
                                     calcStepCost(content, distribution.GetWorths(), building.GetBuildingType()));
    result.worth = speed * (stepWorth - toolCosts);
    result.output = speed * static_cast<Worth>(building.CalcOutputRatio(working, {}));
    return result;
}

std::vector<GoodType> sortToolsByBenefit(const GameWorldBase& world, const nobUsual& building,
                                         const std::vector<GoodType>& others, std::vector<GoodType> tools)
{
    struct Entry
    {
        GoodType tool;
        unsigned durability;
        ToolBenefit benefit;
    };
    std::vector<Entry> entries;
    for(const GoodType tool : tools)
    {
        std::vector<GoodType> inUse = others;
        inUse.push_back(tool);
        const ToolInfo* info = getActiveContent().GetTool(tool);
        entries.push_back({tool, info ? info->durability : 0u, calcToolBenefit(world, building, inUse)});
    }
    // Ein Werkzeug, das mehr kostet, als es bringt, bleibt im Lager. Braucht das Gebäude eins, um arbeiten zu können,
    // nimmt es trotzdem das beste
    const bool worksWithout = getActiveContent().GetBuildingTools(building.GetBuildingType()).baseSpeed > 0
                              || helpers::contains_if(others, [](const GoodType tool) {
                                     const ToolInfo* info = getActiveContent().GetTool(tool);
                                     return info && info->speed > 0;
                                 });
    const Worth without = worksWithout ? calcToolBenefit(world, building, others).worth : 0;
    if(without > 0)
        helpers::erase_if(entries, [without](const Entry& entry) { return entry.benefit.worth <= without; });
    const bool useWorth =
      std::all_of(entries.begin(), entries.end(), [](const Entry& entry) { return entry.benefit.worth > 0; });
    std::stable_sort(entries.begin(), entries.end(), [&](const Entry& lhs, const Entry& rhs) {
        const Worth lhsWorth = useWorth ? lhs.benefit.worth : lhs.benefit.output;
        const Worth rhsWorth = useWorth ? rhs.benefit.worth : rhs.benefit.output;
        return lhsWorth != rhsWorth ? lhsWorth > rhsWorth : lhs.durability > rhs.durability;
    });
    tools.clear();
    for(const Entry& entry : entries)
        tools.push_back(entry.tool);
    return tools;
}

} // namespace civ

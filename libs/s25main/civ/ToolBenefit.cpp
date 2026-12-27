// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/ToolBenefit.h"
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

    /// Der billigste Treibstoff der Art, den der Spieler bekommen kann, für einen Arbeitsschritt in Hundertsteln.
    /// Nichts: Er bekommt keinen
    std::optional<Worth> calcFuelWorth(const WareDistribution& distribution, const Fuel& fuel)
    {
        std::optional<Worth> cheapest;
        for(const GoodType good : getActiveContent().GetFuelKinds()[fuel.kind])
        {
            if(!distribution.GetWorths().IsObtainable(good))
                continue;
            const Worth worth = getInputPrice(distribution, good) * static_cast<Worth>(fuel.amount) / fuel.per;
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
    Worth fuelWorth = 0, toolSpeed = 0;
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
            fuelWorth += *worth;
        }
        working.push_back(good);
        toolSpeed += info->speed;
    }
    // Der Weg nach draußen wird mit einem Werkzeug nicht kürzer, nur die Arbeit dort: Sein Tempo zählt halb. Deshalb
    // hier alles mal 2
    const bool isOutside = world.GetDistributionData().worksOutside[building.GetBuildingType()];
    const Worth speed = 2 * static_cast<Worth>(content.GetBuildingTools(building.GetBuildingType()).baseSpeed)
                        + (isOutside ? 1 : 2) * toolSpeed;
    ToolBenefit result;
    result.worth = speed * (calcStepWorth(world, building, working) - fuelWorth);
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
    const bool useWorth =
      std::all_of(entries.begin(), entries.end(), [](const Entry& entry) { return entry.benefit.worth > 0; });
    std::stable_sort(entries.begin(), entries.end(), [&](const Entry& lhs, const Entry& rhs) {
        const Worth lhsWorth = useWorth ? lhs.benefit.worth : lhs.benefit.output;
        const Worth rhsWorth = useWorth ? rhs.benefit.worth : rhs.benefit.output;
        return lhsWorth != rhsWorth ? lhsWorth > rhsWorth : lhs.durability > rhs.durability;
    });
    std::transform(entries.begin(), entries.end(), tools.begin(), [](const Entry& entry) { return entry.tool; });
    return tools;
}

} // namespace civ

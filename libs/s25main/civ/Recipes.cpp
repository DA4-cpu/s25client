// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Recipes.h"
#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/PlayerResearch.h"
#include "civ/WareDistribution.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include <algorithm>

namespace civ {

namespace {
    const ProductionRecipe* getRecipe(const nobUsual& building, const unsigned recipe)
    {
        const Products* products = getActiveContent().GetProducts(building.GetBuildingType());
        return products && recipe < products->recipes.size() ? &products->recipes[recipe] : nullptr;
    }

    const GamePlayer& getOwner(const GameWorldBase& world, const nobUsual& building)
    {
        return world.GetPlayer(building.GetPlayer());
    }
} // namespace

bool isProductUnlocked(const GamePlayer& player, const int technology)
{
    return technology < 0 || player.GetResearch().IsResearched(static_cast<TechIdx>(technology));
}

bool isRecipeWanted(const GameWorldBase& world, const nobUsual& building, const unsigned recipe)
{
    const ProductionRecipe* desc = getRecipe(building, recipe);
    if(!desc)
        return true;
    for(const InputSlot& slot : BLD_WORK_DESC[building.GetBuildingType()].inputs)
    {
        if(slot.surplusOnly && slot.IsUsedBy(recipe))
            return true;
    }
    const GamePlayer& owner = getOwner(world, building);
    const WareDistribution& distribution = owner.GetWareDistribution();
    const BuildingProducts& all = getBuildingProducts(world, building.GetBuildingType());
    return helpers::contains_if(desc->products, [&](const RecipeProduct& product) {
        return isProductUnlocked(owner, product.technology) && !all.IsReturned(recipe, product.ware)
               && helpers::contains_if(product.GetWares(), [&](const GoodType good) {
                      return !distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0;
                  });
    });
}

Worth getChoiceWorth(const WareDistribution& distribution, const GoodType good)
{
    const WareValues& worths = distribution.GetWorths();
    const WareSetting& setting = distribution.GetSetting(good);
    if(setting.autoValue)
        return worths.GetWorth(good);
    return worths.GetBase(good) * static_cast<Worth>(setting.manualValue) * (MAX_SCARCITY / DISTRIBUTION_SHOWN)
           / SCARCITY_UNIT;
}

Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, const unsigned recipe)
{
    const ProductionRecipe* desc = getRecipe(building, recipe);
    if(!desc)
        return 0;
    const GamePlayer& owner = getOwner(world, building);
    const WareDistribution& distribution = owner.GetWareDistribution();
    // In Hundertsteln der Warenwerte gerechnet
    Worth result = 0;
    for(const RecipeProduct& product : desc->products)
    {
        if(!isProductUnlocked(owner, product.technology))
            continue;
        const Worth perStep = product.fixedAmount > 0 ?
                                static_cast<Worth>(product.fixedAmount) :
                                static_cast<Worth>(building.GetOutputRatio(product.ware)) * 100 / product.steps;
        result += perStep * getChoiceWorth(distribution, product.ware);
    }
    const auto& slots = BLD_WORK_DESC[building.GetBuildingType()].inputs;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        const InputSlot& slot = slots[i];
        if(!slot.IsUsedBy(recipe) || slot.surplusOnly || slot.fertilizer)
            continue;
        // Die billigste Ware des Eingangs, die der Spieler bekommen kann (nach ihrer Menge je Schritt)
        std::optional<Worth> cheapest, cheapestOfAll;
        for(unsigned w = 0; w < slot.wares.size(); ++w)
        {
            const Worth worth =
              static_cast<Worth>(slot.GetAmount(w, recipe)) * getChoiceWorth(distribution, slot.wares[w]);
            if(!cheapestOfAll || worth < *cheapestOfAll)
                cheapestOfAll = worth;
            if(distribution.GetWorths().IsObtainable(slot.wares[w]) && (!cheapest || worth < *cheapest))
                cheapest = worth;
        }
        result -= cheapest ? *cheapest : cheapestOfAll.value_or(0);
    }
    return result;
}

std::optional<unsigned> chooseRecipe(const GameWorldBase& world, const nobUsual& building, const RecipeInputs inputs)
{
    const unsigned numRecipes = building.GetNumRecipes();
    if(numRecipes == 1u)
    {
        if(inputs == RecipeInputs::Any || building.HasWaresForRecipe(0, inputs == RecipeInputs::InBuildingForStep))
            return 0u;
        return std::nullopt;
    }
    const GamePlayer& owner = getOwner(world, building);
    const WareDistribution& distribution = owner.GetWareDistribution();
    const BuildingProducts& all = getBuildingProducts(world, building.GetBuildingType());
    std::optional<unsigned> best;
    bool bestOrdered = false;
    Worth bestWorth = 0;
    for(unsigned r = 0; r < numRecipes; ++r)
    {
        if(!isRecipeWanted(world, building, r)
           || (inputs != RecipeInputs::Any
               && !building.HasWaresForRecipe(r, inputs == RecipeInputs::InBuildingForStep)))
            continue;
        const ProductionRecipe* desc = getRecipe(building, r);
        const bool ordered = desc && helpers::contains_if(desc->products, [&](const RecipeProduct& product) {
                                 return isProductUnlocked(owner, product.technology) && !all.IsReturned(r, product.ware)
                                        && distribution.GetOrders(product.ware) > 0;
                             });
        const Worth worth = calcRecipeWorth(world, building, r);
        if(!best || (ordered && !bestOrdered) || (ordered == bestOrdered && worth > bestWorth))
        {
            best = r;
            bestOrdered = ordered;
            bestWorth = worth;
        }
    }
    return best;
}

bool isTreeWanted(const GameWorldBase& world, const unsigned playerId, const unsigned species)
{
    const Content& content = getActiveContent();
    const TreeSpecies* tree = content.GetTreeSpecies(species);
    if(!isDistributionActive(world) || !tree)
        return true;
    const GamePlayer& owner = world.GetPlayer(playerId);
    const WareDistribution& distribution = owner.GetWareDistribution();
    const auto isWanted = [&](const GoodType good) {
        return good != GoodType::Nothing && !content.GetTreeOfSapling(good)
               && (!distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0);
    };
    const Products* products = content.GetProducts(BuildingType::Woodcutter);
    // Das Holz der Art, ohne eigenes Holz das Produkt des Holzfällers
    if(isWanted(tree->wood != GoodType::Nothing ? tree->wood : products ? products->product : GoodType::Wood))
        return true;
    if(!products || products->recipes.empty())
        return false;
    // Produkte nur dieser Art (trees). Das erste Produkt ist das Holz
    const std::vector<RecipeProduct>& entries = products->recipes.front().products;
    return std::any_of(entries.begin() + 1, entries.end(), [&](const RecipeProduct& entry) {
        return isProductUnlocked(owner, entry.technology) && entry.AppliesTo(species)
               && helpers::contains_if(entry.GetWares(), isWanted);
    });
}

bool isSaplingWanted(const GameWorldBase& world, const unsigned playerId, const GoodType sapling)
{
    const auto species = getActiveContent().GetTreeOfSapling(sapling);
    return !species || isTreeWanted(world, playerId, *species);
}

} // namespace civ

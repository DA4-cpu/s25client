// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Recipes.h"
#include "BuildingRegister.h"
#include "EconomyStatistics.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/PlayerResearch.h"
#include "civ/WareDistribution.h"
#include "helpers/containerUtils.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noTree.h"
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
    if(!building.HasSourceForRecipe(recipe))
        return false;
    for(const InputSlot& slot : BLD_WORK_DESC[building.GetBuildingType()].inputs)
    {
        if(slot.surplusOnly && slot.IsUsedBy(recipe))
            return true;
    }
    return areRecipeProductsWanted(world, building.GetPlayer(), building.GetBuildingType(), recipe);
}

bool areRecipeProductsWanted(const GameWorldBase& world, const unsigned playerId, const BuildingType bld,
                             const unsigned recipe)
{
    const Products* products = getActiveContent().GetProducts(bld);
    if(!products || recipe >= products->recipes.size())
        return true;
    const GamePlayer& owner = world.GetPlayer(playerId);
    const WareDistribution& distribution = owner.GetWareDistribution();
    const BuildingProducts& all = getBuildingProducts(world, bld);
    if(isMakingLoss(world, playerId, bld, recipe))
        return false;
    return helpers::contains_if(products->recipes[recipe].products, [&](const RecipeProduct& product) {
        return isProductUnlocked(owner, product.technology) && !all.IsReturned(recipe, product.ware)
               && helpers::contains_if(product.GetWares(), [&](const GoodType good) {
                      // Ein Nebenprodukt (F-195) nur, wenn der Spieler es bestellt hat
                      return (!distribution.IsUnwanted(good) && !all.IsOwnSeed(recipe, good) && !product.byproduct)
                             || distribution.GetOrders(good) > 0;
                  });
    });
}

GoodType getReturnedWare(const GameWorldBase& world, const unsigned playerId, const GoodType good, const unsigned objId)
{
    constexpr unsigned RETURN_MINUTES = 10;
    const auto& kinds = world.GetDistributionData().returnedKinds[good];
    const EconomyStatistics& statistics = world.GetPlayer(playerId).GetEconomyStatistics();
    const unsigned gf = world.GetEvMgr().GetCurrentGF();
    std::vector<std::pair<GoodType, unsigned>> used;
    unsigned total = 0;
    for(const auto& [bld, kind] : kinds)
    {
        if(const unsigned num = statistics.GetUsedBy(bld, kind, RETURN_MINUTES, gf))
        {
            used.emplace_back(kind, num);
            total += num;
        }
    }
    if(used.empty())
        return good;
    if(used.size() == 1u)
        return used.front().first;
    unsigned pick = RANDOM.Rand(RANDOM_CONTEXT2(objId), total);
    for(const auto& [kind, num] : used)
    {
        if(pick < num)
            return kind;
        pick -= num;
    }
    return good;
}

Worth getChoiceWorth(const WareDistribution& distribution, const GoodType good)
{
    const WareValues& worths = distribution.GetWorths();
    const WareSetting& setting = distribution.GetSetting(good);
    if(setting.autoValue)
        return worths.GetUseWorth(good);
    return worths.GetBase(good) * static_cast<Worth>(setting.manualScarcity) / SCARCITY_UNIT;
}

namespace {
    /// Der Spieler hat die Ware bestellt, ihren Bedarf festgelegt oder lässt sie von Hand laufen
    bool isWantedByPlayer(const WareDistribution& distribution, const GoodType good)
    {
        const WareSetting& setting = distribution.GetSetting(good);
        return distribution.GetOrders(good) > 0 || !setting.autoValue || !setting.autoPause;
    }
} // namespace

bool isMakingLoss(const GameWorldBase& world, const unsigned playerId, const BuildingType bld, const unsigned recipe)
{
    if(!isDistributionActive(world))
        return false;
    const WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    const civai::EconomyGraph& graph = world.GetDistributionData().graph;
    for(const unsigned i : graph.GetRecipesOf(bld))
    {
        const civai::Recipe& entry = graph.GetRecipes()[i];
        if(entry.group != recipe || !distribution.GetWorths().IsMakingLoss(i))
            continue;
        const auto isWanted = [&](const GoodType good) { return isWantedByPlayer(distribution, good); };
        return !helpers::contains_if(entry.outputs, isWanted) && !helpers::contains_if(entry.byproducts, isWanted);
    }
    return false;
}

bool isLossProduct(const GameWorldBase& world, const unsigned playerId, const BuildingType bld, const GoodType good)
{
    if(!isDistributionActive(world))
        return false;
    const WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    if(isWantedByPlayer(distribution, good))
        return false;
    // Ein Rezept ohne Verlust genügt
    const civai::EconomyGraph& graph = world.GetDistributionData().graph;
    bool isLoss = false;
    for(const unsigned i : graph.GetRecipesOf(bld))
    {
        const std::vector<GoodType>& outputs = graph.GetRecipes()[i].outputs;
        const auto it = std::find(outputs.begin(), outputs.end(), good);
        if(it == outputs.end())
            continue;
        isLoss = distribution.GetWorths().IsMakingLoss(i, static_cast<unsigned>(it - outputs.begin()));
        if(!isLoss)
            return false;
    }
    return isLoss;
}

std::vector<unsigned> getMediaWeights(const GameWorldBase& world, const unsigned playerId,
                                      const std::vector<GoodType>& media, const std::vector<KnowledgeType>& types,
                                      const std::function<bool(GoodType)>& canMake)
{
    const WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    // Wie bei jeder Ware: zuerst bestellte, dann gebrauchte. Gibt es keine davon, alle, die das Gebäude machen kann
    std::vector<unsigned> candidates;
    const auto select = [&](const auto& isCandidate) {
        for(unsigned i = 0; i < media.size(); ++i)
        {
            if(isCandidate(media[i]))
                candidates.push_back(i);
        }
        return !candidates.empty();
    };
    const bool isOrdered =
      select([&](const GoodType good) { return canMake(good) && distribution.GetOrders(good) > 0; });
    if(!isOrdered && !select([&](const GoodType good) { return canMake(good) && !distribution.IsUnwanted(good); })
       && !select(canMake))
        select([](const GoodType) { return true; });
    // Davon gewichtet nach dem Bedarf, wie eine Werkstatt mit mehreren Produkten (getScarcityWeights)
    std::vector<GoodType> wares;
    for(const unsigned i : candidates)
        wares.push_back(media[i]);
    std::vector<unsigned> weights = getScarcityWeights(distribution, wares, isOrdered ? 1u : 0u);
    // Fehlen alle gleich sehr (z. B. keins, weil nichts erforscht wird): nach den Punkten, die für alle Technologien
    // fehlen, die der Spieler noch erforschen kann. Fehlen auch davon keine, zählen sie gleich
    if(std::all_of(weights.begin(), weights.end(), [&](const unsigned weight) { return weight == weights.front(); }))
    {
        std::vector<unsigned> open;
        for(const unsigned i : candidates)
            open.push_back(static_cast<unsigned>(std::max(0, distribution.GetOpenKnowledge()[types[i]])));
        if(helpers::contains_if(open, [](const unsigned weight) { return weight > 0; }))
            weights = open;
    }
    std::vector<unsigned> result(media.size(), 0u);
    for(unsigned i = 0; i < candidates.size(); ++i)
        result[candidates[i]] = weights[i];
    return result;
}

Worth calcInputsWorth(const GameWorldBase& world, const nobUsual& building, const unsigned recipe,
                      const std::vector<GoodType>& tools)
{
    const WareDistribution& distribution = getOwner(world, building).GetWareDistribution();
    Worth result = 0;
    const auto& slots = BLD_WORK_DESC[building.GetBuildingType()].inputs;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        const InputSlot& slot = slots[i];
        if(!slot.IsUsedBy(recipe) || slot.surplusOnly || slot.fertilizer || slot.breeding)
            continue;
        // Die billigste Ware des Eingangs, die der Spieler bekommen kann (nach ihrer Menge je Schritt)
        std::optional<Worth> cheapest, cheapestOfAll;
        for(unsigned w = 0; w < slot.wares.size(); ++w)
        {
            const Worth worth = static_cast<Worth>(building.CalcWareAmount(i, w, tools, recipe))
                                * getChoiceWorth(distribution, slot.wares[w]);
            if(!cheapestOfAll || worth < *cheapestOfAll)
                cheapestOfAll = worth;
            if(distribution.GetWorths().IsObtainable(slot.wares[w]) && (!cheapest || worth < *cheapest))
                cheapest = worth;
        }
        Worth worth = cheapest ? *cheapest : cheapestOfAll.value_or(0);
        // Was die Herde auf der Weide findet, kostet nichts
        if(slot.graze)
            worth = worth * static_cast<Worth>(100u - building.GetPastureShare(recipe)) / 100;
        result += worth;
    }
    return result;
}

Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, const unsigned recipe)
{
    return calcRecipeWorth(world, building, recipe, building.GetToolsInUse());
}

namespace {
    /// getPrice: was 1 Stück eines Produkts wert ist
    Worth calcWorthOfStep(const GameWorldBase& world, const nobUsual& building, const unsigned recipe,
                          const std::vector<GoodType>& tools, const std::function<Worth(GoodType)>& getPrice)
    {
        const ProductionRecipe* desc = getRecipe(building, recipe);
        if(!desc)
            return 0;
        const GamePlayer& owner = getOwner(world, building);
        const BuildingProducts& all = getBuildingProducts(world, building.GetBuildingType());
        const auto harvest = static_cast<Worth>(getHarvestAt(building, recipe));
        // In Hundertsteln der Warenwerte gerechnet
        Worth result = 0;
        for(const RecipeProduct& product : desc->products)
        {
            if(!isProductUnlocked(owner, product.technology))
                continue;
            const auto worthOf = [&](const GoodType good) {
                Worth perStep = product.fixedAmount > 0 ?
                                  static_cast<Worth>(product.fixedAmount) :
                                  static_cast<Worth>(building.CalcOutputRatio(tools, good)) * 100 / product.steps;
                if(harvest != 100 && product.fixedAmount == 0 && !all.IsOwnSeed(recipe, good))
                    perStep = perStep * harvest / 100;
                return perStep * getPrice(good);
            };
            if(product.media.empty())
            {
                result += worthOf(product.ware);
                continue;
            }
            const std::vector<unsigned> weights =
              getMediaWeights(world, building.GetPlayer(), product.media, product.mediaTypes,
                              [&](const GoodType good) { return building.CalcOutputRatio(tools, good) > 0; });
            Worth sum = 0, total = 0;
            for(unsigned i = 0; i < product.media.size(); ++i)
            {
                sum += static_cast<Worth>(weights[i]) * worthOf(product.media[i]);
                total += weights[i];
            }
            result += sum / std::max<Worth>(1, total);
        }
        return result - calcInputsWorth(world, building, recipe, tools);
    }
} // namespace

Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, const unsigned recipe,
                      const std::vector<GoodType>& tools)
{
    const WareDistribution& distribution = getOwner(world, building).GetWareDistribution();
    return calcWorthOfStep(world, building, recipe, tools,
                           [&](const GoodType good) { return getChoiceWorth(distribution, good); });
}

Worth calcSowingWorth(const GameWorldBase& world, const nobUsual& building, const unsigned recipe)
{
    const WareDistribution& distribution = getOwner(world, building).GetWareDistribution();
    const Worth perHarvest =
      calcWorthOfStep(world, building, recipe, building.GetToolsInUse(), [&](const GoodType good) {
          return getChoiceWorth(distribution, good) * static_cast<Worth>(distribution.GetWorths().GetSowingShare(good))
                 / SCARCITY_UNIT;
      });
    const Content& content = getActiveContent();
    const LuaWork* work = content.GetLuaWork(building.GetBuildingType());
    const CustomMapObject* plant =
      work && work->IsPlanter() ? content.GetMapObject(work->GetPlantObject(recipe)) : nullptr;
    const auto numHarvests = static_cast<Worth>(std::max(1u, plant ? plant->plantSize : 1u));
    return perHarvest * numHarvests / (numHarvests + 1);
}

unsigned getHarvestAt(const nobUsual& building, const unsigned recipe)
{
    const Content& content = getActiveContent();
    const LuaWork* work = content.GetLuaWork(building.GetBuildingType());
    // Hof: So viel bringt die Tierart dieser Gruppe im Klima hier
    if(work && work->capture)
        return building.GetBreedYield(recipe);
    return work && work->IsPlanter() ? content.GetHarvestPercent(building.GetPlantGrowth(recipe), false) : 100u;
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
    const std::vector<unsigned> order = getRecipeOrder(world, building, inputs);
    return order.empty() ? std::nullopt : std::make_optional(order.front());
}

namespace {
    std::vector<unsigned> orderRecipes(const GameWorldBase& world, const nobUsual& building, const RecipeInputs inputs,
                                       const std::function<Worth(unsigned)>& calcWorth)
    {
        const GamePlayer& owner = getOwner(world, building);
        const WareDistribution& distribution = owner.GetWareDistribution();
        const BuildingProducts& all = getBuildingProducts(world, building.GetBuildingType());
        struct Entry
        {
            unsigned recipe;
            bool ordered;
            Worth worth;
        };
        std::vector<Entry> entries;
        for(unsigned r = 0; r < building.GetNumRecipes(); ++r)
        {
            if(!isRecipeWanted(world, building, r)
               || (inputs != RecipeInputs::Any
                   && !building.HasWaresForRecipe(r, inputs == RecipeInputs::InBuildingForStep)))
                continue;
            const ProductionRecipe* desc = getRecipe(building, r);
            const bool ordered =
              desc && helpers::contains_if(desc->products, [&](const RecipeProduct& product) {
                  return isProductUnlocked(owner, product.technology) && !all.IsReturned(r, product.ware)
                         && helpers::contains_if(product.GetWares(),
                                                 [&](const GoodType good) { return distribution.GetOrders(good) > 0; });
              });
            entries.push_back({r, ordered, calcWorth(r)});
        }
        // Gleich gut: die erste
        std::stable_sort(entries.begin(), entries.end(), [](const Entry& lhs, const Entry& rhs) {
            return lhs.ordered != rhs.ordered ? lhs.ordered : lhs.worth > rhs.worth;
        });
        std::vector<unsigned> result;
        for(const Entry& entry : entries)
            result.push_back(entry.recipe);
        return result;
    }
} // namespace

std::vector<unsigned> getRecipeOrder(const GameWorldBase& world, const nobUsual& building, const RecipeInputs inputs)
{
    return orderRecipes(world, building, inputs,
                        [&](const unsigned recipe) { return calcRecipeWorth(world, building, recipe); });
}

std::vector<unsigned> getSowingOrder(const GameWorldBase& world, const nobUsual& building, const RecipeInputs inputs,
                                     const std::vector<unsigned>& seeds)
{
    return orderRecipes(world, building, inputs, [&](const unsigned recipe) {
        const Worth worth = calcSowingWorth(world, building, recipe);
        return recipe < seeds.size() && worth > 0 ? worth / (static_cast<Worth>(seeds[recipe]) + 1) : worth;
    });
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
    if(!tree->fellable)
    {
        // Niemand fällt ihn: Es zählen die Produkte der Sammler, die Gäste dieser Art holen
        for(const auto& [bld, recipe] : world.GetDistributionData().collectorsOfTree[species])
        {
            const Products* products = content.GetProducts(bld);
            if(!products)
                continue;
            if(products->recipes.empty())
            {
                if(isWanted(products->product))
                    return true;
                continue;
            }
            if(helpers::contains_if(products->recipes[recipe].products, [&](const RecipeProduct& entry) {
                   return isProductUnlocked(owner, entry.technology)
                          && helpers::contains_if(entry.GetWares(), isWanted);
               }))
                return true;
        }
        return false;
    }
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

bool isSaplingWantedBy(const GameWorldBase& world, const nobUsual& forester, const GoodType sapling)
{
    const Content& content = getActiveContent();
    const auto species = content.GetTreeOfSapling(sapling);
    if(!species || content.IsFellable(*species))
        return isSaplingWanted(world, forester.GetPlayer(), sapling);
    if(!isDistributionActive(world))
        return true;
    // Ein eigener Sammler in der Nähe
    const BuildingRegister& buildings = world.GetPlayer(forester.GetPlayer()).GetBuildingRegister();
    const bool hasCollector =
      helpers::contains_if(world.GetDistributionData().collectorsOfTree[*species], [&](const auto& entry) {
          const unsigned radius = content.GetWorkRadius(entry.first).value_or(0u);
          return helpers::contains_if(buildings.GetBuildings(entry.first), [&](const nobUsual* building) {
              return world.CalcDistance(building->GetPos(), forester.GetPos()) <= radius;
          });
      });
    if(!hasCollector || !isTreeWanted(world, forester.GetPlayer(), *species))
        return false;
    unsigned numTrees = 0;
    world.CheckPointsInRadius(
      forester.GetPos(), content.GetWorkRadius(forester.GetBuildingType()).value_or(0u),
      [&](const MapPoint pt, unsigned) {
          const auto* tree = world.GetSpecObj<noTree>(pt);
          if(tree && !content.IsFellable(tree->GetSpecies()))
              ++numTrees;
          return numTrees >= MAX_ORCHARD_TREES;
      },
      false);
    return numTrees < MAX_ORCHARD_TREES;
}

bool isAnimalWanted(const GameWorldBase& world, const unsigned playerId, const unsigned kind)
{
    if(!isDistributionActive(world))
        return true;
    const Products* products = getActiveContent().GetProducts(BuildingType::Hunter);
    const GamePlayer& owner = world.GetPlayer(playerId);
    const WareDistribution& distribution = owner.GetWareDistribution();
    const auto isWanted = [&](const GoodType good) {
        return !distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0;
    };
    if(!products || products->recipes.empty())
        return !products || isWanted(products->product);
    return helpers::contains_if(products->recipes.front().products, [&](const RecipeProduct& entry) {
        return isProductUnlocked(owner, entry.technology) && entry.AppliesTo(std::nullopt, kind)
               && helpers::contains_if(entry.GetWares(), isWanted);
    });
}

} // namespace civ

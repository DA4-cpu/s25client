// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Herds.h"
#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Recipes.h"
#include "civ/TechTree.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include <algorithm>

namespace civ {

unsigned countCatchable(const GameWorldBase& world, const MapPoint pos, const unsigned radius, const Breed& breed)
{
    unsigned result = 0;
    world.CheckPointsInRadius(
      pos, radius,
      [&](const MapPoint pt, unsigned) {
          for(const noBase& figure : world.GetFigures(pt))
          {
              if(figure.GetType() != NodalObjectType::Animal)
                  continue;
              const auto& animal = static_cast<const noAnimal&>(figure);
              if(animal.CanBeCaught() && helpers::contains(breed.animals, animal.GetKind()))
                  ++result;
          }
          return false;
      },
      true);
    return result;
}

unsigned countInStock(const GamePlayer& player, const Breed& breed)
{
    unsigned result = 0;
    for(const nobBaseWarehouse* warehouse : player.GetBuildingRegister().GetStorehouses())
        result += warehouse->GetNumRealWares(breed.ware);
    return result;
}

bool canStartBreed(const GameWorldBase& world, const unsigned playerId, const MapPoint pos, const Capture& capture,
                   const Breed& breed)
{
    const unsigned inStock = countInStock(world.GetPlayer(playerId), breed);
    return inStock >= capture.count || inStock + countCatchable(world, pos, capture.radius, breed) >= capture.count;
}

unsigned getBreedYield(const GameWorldBase& world, const BuildingType bld, const MapPoint pos, const unsigned recipe)
{
    const Content& content = world.GetTechTree().GetContent();
    const LuaWork* work = content.GetLuaWork(bld);
    if(!work || !work->capture)
        return 100;
    return content.GetAnimalYield(work->capture->breeds[work->GetBreedOf(recipe)].care, world.GetClimate(), pos);
}

std::optional<unsigned> chooseBreed(const GameWorldBase& world, const nobUsual& farm, const bool onlyStock)
{
    const LuaWork* work = getActiveContent().GetLuaWork(farm.GetBuildingType());
    if(!work || !work->capture)
        return std::nullopt;
    const Capture& capture = *work->capture;
    const GamePlayer& owner = world.GetPlayer(farm.GetPlayer());
    std::optional<unsigned> best;
    Worth bestWorth = 0;
    for(unsigned breed = 0; breed < capture.breeds.size(); ++breed)
    {
        // Zuerst die Waren: Die Tiere im Umkreis zu zählen kostet mehr Rechenzeit
        std::optional<Worth> worth;
        for(unsigned recipe = 0; recipe < farm.GetNumRecipes(); ++recipe)
        {
            if(work->GetBreedOf(recipe) != breed
               || !areRecipeProductsWanted(world, farm.GetPlayer(), farm.GetBuildingType(), recipe))
                continue;
            const Worth ofRecipe = calcRecipeWorth(world, farm, recipe);
            if(!worth || ofRecipe > *worth)
                worth = ofRecipe;
        }
        if(!worth || (best && *worth <= bestWorth))
            continue;
        const bool isPossible = onlyStock ?
                                  countInStock(owner, capture.breeds[breed]) >= capture.count :
                                  canStartBreed(world, farm.GetPlayer(), farm.GetPos(), capture, capture.breeds[breed]);
        if(!isPossible)
            continue;
        best = breed;
        bestWorth = *worth;
    }
    return best;
}

MapPoint findPasture(const GameWorldBase& world, const MapPoint pos, const unsigned radius, const Breed& breed)
{
    constexpr unsigned MAX_DETOUR = 2;
    // GetPointsInRadius: die nächsten zuerst
    for(const MapPoint pt : world.GetPointsInRadius(pos, radius))
    {
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        if(!deposit || !deposit->CanBeCollected() || world.GetNode(pt).reserved
           || !helpers::contains(breed.care.grazes, deposit->GetObjectIdx()))
            continue;
        if(world.FindHumanPath(pos, pt, (radius + 1u) * MAX_DETOUR))
            return pt;
    }
    return MapPoint::Invalid();
}

unsigned countPastures(const GameWorldBase& world, const MapPoint pos, const unsigned radius, const Breed& breed)
{
    unsigned result = 0;
    for(const MapPoint pt : world.GetPointsInRadius(pos, radius))
    {
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        if(deposit && helpers::contains(breed.care.grazes, deposit->GetObjectIdx()))
            ++result;
    }
    return result;
}

} // namespace civ

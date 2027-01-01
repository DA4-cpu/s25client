// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Herds.h"
#include "BuildingRegister.h"
#include "EconomyStatistics.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Recipes.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include <algorithm>

namespace civ {

namespace {
    /// So lange muss eine andere Tierart mehr bringen, bis ein Hof wechselt
    constexpr unsigned BREED_CHANGE_MINUTES = 10;
    /// So viel Prozent mehr muss sie bringen: Der Wechsel kostet Zeit, und Preise schwanken
    constexpr unsigned MIN_BREED_GAIN = 25;
} // namespace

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

std::optional<Worth> calcBreedWorth(const GameWorldBase& world, const nobUsual& farm, const unsigned breed)
{
    const LuaWork* work = getActiveContent().GetLuaWork(farm.GetBuildingType());
    std::optional<Worth> result;
    if(!work || !work->capture)
        return result;
    for(unsigned recipe = 0; recipe < farm.GetNumRecipes(); ++recipe)
    {
        if(work->GetBreedOf(recipe) != breed
           || !areRecipeProductsWanted(world, farm.GetPlayer(), farm.GetBuildingType(), recipe))
            continue;
        const Worth worth = calcRecipeWorth(world, farm, recipe);
        if(!result || worth > *result)
            result = worth;
    }
    return result;
}

std::optional<BreedChoice> chooseBreed(const GameWorldBase& world, const nobUsual& farm)
{
    const LuaWork* work = getActiveContent().GetLuaWork(farm.GetBuildingType());
    if(!work || !work->capture)
        return std::nullopt;
    const Capture& capture = *work->capture;
    std::optional<BreedChoice> best;
    for(unsigned breed = 0; breed < capture.breeds.size(); ++breed)
    {
        // Zuerst die Waren: Die Tiere im Umkreis zu zählen kostet mehr Rechenzeit
        const std::optional<Worth> worth = calcBreedWorth(world, farm, breed);
        if(!worth || (best && *worth <= best->worth)
           || !canStartBreed(world, farm.GetPlayer(), farm.GetPos(), capture, capture.breeds[breed]))
            continue;
        best = BreedChoice{breed, *worth};
    }
    return best;
}

void updateBreeds(GamePlayer& player)
{
    const GameWorldBase& world = player.GetGameWorld();
    if(!isDistributionActive(world))
        return;
    const unsigned gf = std::max(1u, world.GetEvMgr().GetCurrentGF());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const LuaWork* work = getActiveContent().GetLuaWork(bld);
        if(!work || !work->HasSeveralBreeds())
            continue;
        const auto& farms = player.GetBuildingRegister().GetBuildings(bld);
        nobUsual* bestFarm = nullptr;
        unsigned bestBreed = 0;
        Worth bestGain = 0;
        for(nobUsual* farm : farms)
        {
            // Ohne Tiere wählt der Züchter selbst (nobUsual::ChooseBreed)
            const std::optional<unsigned> breed = farm->GetBreed();
            if(!breed || !farm->HasBreeders())
            {
                farm->SetBetterBreedSince(0);
                continue;
            }
            // Fehlt ihm ein Zuchttier, stellt er nichts her
            const Worth worth = farm->GetNumMissingBreeders() > 0 ?
                                  0 :
                                  std::max<Worth>(0, calcBreedWorth(world, *farm, *breed).value_or(0));
            const std::optional<BreedChoice> other = chooseBreed(world, *farm);
            if(!other || other->breed == *breed || other->worth <= worth
               || other->worth * 100 < worth * static_cast<Worth>(100u + MIN_BREED_GAIN))
            {
                farm->SetBetterBreedSince(0);
                continue;
            }
            if(farm->GetBetterBreedSince() == 0)
                farm->SetBetterBreedSince(gf);
            if(gf >= farm->GetBetterBreedSince() + BREED_CHANGE_MINUTES * EconomyStatistics::GetGFsPerMinute()
               && other->worth - worth > bestGain)
            {
                bestFarm = farm;
                bestBreed = other->breed;
                bestGain = other->worth - worth;
            }
        }
        if(!bestFarm || !bestFarm->ChangeBreed(bestBreed))
            continue;
        for(nobUsual* farm : farms)
        {
            if(farm->GetBetterBreedSince() != 0)
                farm->SetBetterBreedSince(gf);
        }
    }
}

std::vector<uint8_t> findPastureShares(const GameWorldBase& world, const nobUsual& farm)
{
    const LuaWork* work = getActiveContent().GetLuaWork(farm.GetBuildingType());
    if(!work || !work->capture || work->capture->grazeRadius == 0)
        return {};
    const std::vector<Breed>& breeds = work->capture->breeds;
    // In jedem Arbeitsschritt frisst die Herde 1 Einheit
    const unsigned stepGFs = farm.GetStepGFs();
    std::vector<unsigned> shares(breeds.size(), 0u);
    for(const MapPoint pt : world.GetPointsInRadius(farm.GetPos(), work->capture->grazeRadius))
    {
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        if(!deposit || !deposit->Regrows())
            continue;
        const unsigned share = std::min(100u, 100u * stepGFs / deposit->GetRegrowGFs());
        for(unsigned i = 0; i < breeds.size(); ++i)
        {
            if(helpers::contains(breeds[i].care.grazes, deposit->GetObjectIdx()))
                shares[i] += share;
        }
    }
    std::vector<uint8_t> result;
    for(const unsigned share : shares)
        result.push_back(static_cast<uint8_t>(std::min(100u, share)));
    return result;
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

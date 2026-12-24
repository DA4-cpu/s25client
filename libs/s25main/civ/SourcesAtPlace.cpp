// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/SourcesAtPlace.h"
#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Guests.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "figures/noFigure.h"
#include "figures/nofCustomPlanter.h"
#include "figures/nofFarmhand.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include <algorithm>

namespace civ {

namespace {
    /// Die Kartenobjekte im Umkreis (Vorkommen und, für Sammler, Gäste), jedes einmal
    std::vector<unsigned> findObjectsAround(const GameWorldBase& world, const MapPoint pos, const unsigned radius,
                                            const bool withGuests)
    {
        std::vector<unsigned> result;
        const auto add = [&result](const unsigned objIdx) {
            if(!helpers::contains(result, objIdx))
                result.push_back(objIdx);
        };
        world.CheckPointsInRadius(
          pos, radius,
          [&](const MapPoint pt, unsigned) {
              if(const auto* deposit = world.GetSpecObj<noDeposit>(pt))
              {
                  // Einer Plantage nützt ein leeres wildes Vorkommen nichts: Sie braucht das Saatgut einer Ernte
                  if(withGuests || !deposit->IsEmpty())
                      add(deposit->GetObjectIdx());
              }
              if(withGuests)
              {
                  if(const GuestList* guests = getHostGuests(world, pt))
                  {
                      for(const GuestList::Guest& guest : guests->Get())
                          add(guest.objIdx);
                  }
              }
              return false;
          },
          false);
        return result;
    }

    std::vector<bool> findPlants(const GameWorldBase& world, const unsigned playerId, const BuildingType bld,
                                 const MapPoint pos, const LuaWork& work)
    {
        const std::vector<unsigned> objects = findObjectsAround(world, pos, work.plantRadius, false);
        const BuildingProducts& products = getBuildingProducts(world, bld);
        const Inventory& inventory = world.GetPlayer(playerId).GetInventory();
        std::vector<bool> result;
        for(unsigned recipe = 0; recipe < work.plantObjects.size(); ++recipe)
        {
            const unsigned plant = work.GetPlantObject(recipe);
            const std::vector<GoodType>& seeds = products.GetOwnSeeds(recipe);
            const bool hasPlant = helpers::contains(objects, plant);
            const bool hasSeed =
              seeds.empty() || helpers::contains_if(seeds, [&](const GoodType seed) { return inventory[seed] > 0; });
            result.push_back((hasPlant || hasSeed) && canPlantGrowAt(world, bld, pos, recipe));
        }
        return result;
    }

    std::vector<bool> findAnimals(const GameWorldBase& world, const BuildingType bld, const MapPoint pos)
    {
        // Dasselbe Gebiet wie nofHunter::TryStartHunting
        const Content& content = getActiveContent();
        const int size = static_cast<int>(content.GetWorkRadius(bld).value_or(HUNTER_RADIUS));
        std::vector<bool> result(content.GetAnimalKinds().size(), false);
        for(int y = pos.y - size; y <= pos.y + size; ++y)
        {
            for(int x = pos.x - size; x <= pos.x + size; ++x)
            {
                for(const noBase& figure : world.GetFigures(world.MakeMapPoint(Position(x, y))))
                {
                    if(figure.GetType() != NodalObjectType::Animal)
                        continue;
                    const auto& animal = static_cast<const noAnimal&>(figure);
                    if(animal.GetKind() < result.size() && animal.CanHunted())
                        result[animal.GetKind()] = true;
                }
            }
        }
        return result;
    }
} // namespace

bool canPlantGrowAt(const GameWorldBase& world, const BuildingType bld, const MapPoint pos, const unsigned recipe)
{
    const LuaWork* work = getActiveContent().GetLuaWork(bld);
    if(!work || !work->IsPlanter())
        return false;
    const unsigned plant = work->GetPlantObject(recipe);
    return world.CheckPointsInRadius(
      pos, work->plantRadius,
      [&](const MapPoint pt, unsigned) { return nofCustomPlanter::GrowsNaturallyAt(world, pt, plant); }, false);
}

std::vector<bool> findSourcesAt(const GameWorldBase& world, const unsigned playerId, const BuildingType bld,
                                const MapPoint pos)
{
    const Content& content = getActiveContent();
    const LuaWork* work = content.GetLuaWork(bld);
    if(work && work->HasSeveralSources())
    {
        if(work->IsPlanter())
            return findPlants(world, playerId, bld, pos, *work);
        std::vector<bool> result;
        if(work->IsMine())
        {
            for(unsigned recipe = 0; recipe < work->mineResources.size(); ++recipe)
            {
                const ResourceType ore = work->GetMineResource(recipe);
                result.push_back(world.CheckPointsInRadius(
                  pos, MINER_RADIUS, [&](const MapPoint pt, unsigned) { return world.GetNode(pt).resources.has(ore); },
                  true));
            }
            return result;
        }
        const std::vector<unsigned> objects = findObjectsAround(world, pos, work->collectRadius, true);
        for(unsigned recipe = 0; recipe < work->collectObjects.size(); ++recipe)
            result.push_back(helpers::contains(objects, work->GetCollectObject(recipe)));
        return result;
    }
    if(work)
        return {};
    if(bld == BuildingType::Hunter)
        return findAnimals(world, bld, pos);
    if(bld == BuildingType::Woodcutter)
    {
        std::vector<bool> result(content.GetTreeSpecies().size(), false);
        world.CheckPointsInRadius(
          pos, nofFarmhand::GetWorkRadius(bld),
          [&](const MapPoint pt, unsigned) {
              const auto* tree = world.GetSpecObj<noTree>(pt);
              if(tree && tree->GetSpecies() < result.size() && content.IsFellable(tree->GetSpecies()))
                  result[tree->GetSpecies()] = true;
              return false;
          },
          false);
        return result;
    }
    return {};
}

void forEachPossibleProduct(const GameWorldBase& world, const nobUsual& building,
                            const std::function<void(GoodType)>& use)
{
    const Content& content = getActiveContent();
    const BuildingType bld = building.GetBuildingType();
    const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
    const BuildingProducts& all = getBuildingProducts(world, bld);
    const LuaWork* work = content.GetLuaWork(bld);
    const Products* products = content.GetProducts(bld);
    const bool hasRecipes = products && !products->recipes.empty();
    if(work && work->HasSeveralSources() && hasRecipes)
    {
        for(unsigned recipe = 0; recipe < products->recipes.size(); ++recipe)
        {
            if(!building.HasSourceForRecipe(recipe))
                continue;
            for(const RecipeProduct& product : products->recipes[recipe].products)
            {
                if(!isProductUnlocked(owner, product.technology) || all.IsReturned(recipe, product.ware))
                    continue;
                for(const GoodType good : product.GetWares())
                    use(good);
            }
        }
        return;
    }
    const bool isWoodcutter = bld == BuildingType::Woodcutter && !work;
    const bool isHunter = bld == BuildingType::Hunter && !work;
    // Holz, Setzling, Rinde oder Haut gibt es nur von Arten, die hier stehen oder leben. Eine Baumart ohne eigenes Holz
    // bringt das Hauptprodukt des Holzfällers
    const GoodType mainWood = products ? products->product : GoodType::Wood;
    const auto isOfSpeciesHere = [&](const GoodType good) {
        if(!isWoodcutter)
            return true;
        bool isOfTree = false;
        for(unsigned species = 0; species < content.GetTreeSpecies().size(); ++species)
        {
            const TreeSpecies& tree = content.GetTreeSpecies()[species];
            const GoodType wood = tree.wood != GoodType::Nothing ? tree.wood : mainWood;
            if(!tree.fellable || (wood != good && tree.sapling != good))
                continue;
            if(building.IsSourceHere(species))
                return true;
            isOfTree = true;
        }
        return !isOfTree;
    };
    for(unsigned i = 0; i < all.products.size(); ++i)
    {
        const GoodType good = all.products[i];
        if(!all.IsUnlocked(owner, i) || all.IsOnlyReturned(good) || !isOfSpeciesHere(good))
            continue;
        if((isWoodcutter || isHunter) && hasRecipes)
        {
            const std::vector<RecipeProduct>& entries = products->recipes.front().products;
            const auto isHere = [&](const RecipeProduct& entry) {
                const std::vector<unsigned>& kinds = isWoodcutter ? entry.trees : entry.animals;
                return helpers::contains(entry.GetWares(), good)
                       && (kinds.empty() || helpers::contains_if(kinds, [&](const unsigned kind) {
                               return building.IsSourceHere(kind);
                           }));
            };
            const bool isListed = helpers::contains_if(
              entries, [&](const RecipeProduct& entry) { return helpers::contains(entry.GetWares(), good); });
            if(isListed && !helpers::contains_if(entries, isHere))
                continue;
        }
        use(good);
    }
}

std::vector<unsigned> countFieldsOfRecipes(const GameWorldBase& world, const nobUsual& building)
{
    std::vector<unsigned> fields(building.GetNumRecipes(), 0u);
    const LuaWork* work = getActiveContent().GetLuaWork(building.GetBuildingType());
    if(!work || !work->IsPlanter() || !work->HasSeveralSources())
        return fields;
    for(const MapPoint pt : world.GetPointsInRadius(building.GetPos(), work->plantRadius))
    {
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        for(unsigned recipe = 0; deposit && recipe < fields.size(); ++recipe)
        {
            if(deposit->GetObjectIdx() == work->GetPlantObject(recipe) && !deposit->IsEmpty())
                ++fields[recipe];
        }
    }
    return fields;
}

} // namespace civ

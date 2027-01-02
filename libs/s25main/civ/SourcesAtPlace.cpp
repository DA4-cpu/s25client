// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/SourcesAtPlace.h"
#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Guests.h"
#include "civ/Herds.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "figures/noFigure.h"
#include "figures/nofCustomPlanter.h"
#include "figures/nofFarmhand.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include <algorithm>
#include <array>

namespace civ {

namespace {
    /// Die Kartenobjekte im Umkreis (Vorkommen und, für Sammler, Gäste und Steinhaufen), jedes einmal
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
                  if(world.GetNO(pt)->GetType() == NodalObjectType::Granite)
                      add(STONE_PILES);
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

    /// Steht die Pflanze im Umkreis, abgeerntet oder nicht?
    bool hasWildPlantAround(const GameWorldBase& world, const MapPoint pos, const unsigned radius, const unsigned plant)
    {
        return world.CheckPointsInRadius(
          pos, radius,
          [&](const MapPoint pt, unsigned) {
              const auto* deposit = world.GetSpecObj<noDeposit>(pt);
              return deposit && deposit->GetObjectIdx() == plant;
          },
          false);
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
            if(work.IsWildOnly(recipe))
            {
                // Es wächst nach: Auch wenn gerade alles gemäht ist, bleibt es eine Quelle
                result.push_back(hasWildPlantAround(world, pos, work.plantRadius, plant));
                continue;
            }
            const std::vector<GoodType>& seeds = products.GetOwnSeeds(recipe);
            const bool hasPlant = helpers::contains(objects, plant);
            const bool hasSeed =
              seeds.empty() || helpers::contains_if(seeds, [&](const GoodType seed) { return inventory[seed] > 0; });
            result.push_back((hasPlant || hasSeed) && canPlantGrowAt(world, bld, pos, recipe));
        }
        return result;
    }

    /// Je Gruppe eines Hofs: Er hält ihre Tierart oder kann hier mit ihr anfangen
    std::vector<bool> findBreeds(const GameWorldBase& world, const unsigned playerId, const MapPoint pos,
                                 const LuaWork& work)
    {
        const Capture& capture = *work.capture;
        const auto* farm = world.GetSpecObj<nobUsual>(pos);
        const std::optional<unsigned> own = farm ? farm->GetBreed() : std::nullopt;
        std::vector<bool> isPossible;
        for(unsigned breed = 0; breed < capture.breeds.size(); ++breed)
        {
            isPossible.push_back(own ? *own == breed :
                                       canStartBreed(world, playerId, pos, capture, capture.breeds[breed]));
        }
        std::vector<bool> result;
        for(unsigned recipe = 0; recipe < work.recipeBreeds.size(); ++recipe)
            result.push_back(isPossible[work.GetBreedOf(recipe)]);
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

std::vector<uint8_t> findPlantGrowthAt(const GameWorldBase& world, const BuildingType bld, const MapPoint pos,
                                       const bool placed)
{
    const Content& content = getActiveContent();
    const LuaWork* work = content.GetLuaWork(bld);
    if(!work || !work->IsPlanter())
        return {};
    const auto numPlants = static_cast<unsigned>(work->plantObjects.size());
    // Was er nur wild erntet (wildOnly): das Mittel der Knoten, auf denen es steht
    std::vector<unsigned> wildGrowth(numPlants, 0u), numWild(numPlants, 0u);
    // Je Pflanze: So viele Knoten haben diesen Wachstumswert
    using Histogram = std::array<uint16_t, MAX_GROWTH + 1u>;
    std::vector<Histogram> nodes(numPlants, Histogram{});
    const MapPoint flagPt = world.GetNeighbour(pos, Direction::SouthEast);
    for(const MapPoint pt : world.GetPointsInRadius(pos, work->plantRadius))
    {
        if(!placed && (world.CalcDistance(pt, pos) <= 1u || world.CalcDistance(pt, flagPt) <= 1u))
            continue;
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        for(unsigned i = 0; deposit && i < numPlants; ++i)
        {
            if(work->IsWildOnly(i) && deposit->GetObjectIdx() == work->plantObjects[i])
            {
                wildGrowth[i] += std::max(1u, nofCustomPlanter::GetGrowthAt(world, pt, work->plantObjects[i]));
                ++numWild[i];
            }
        }
        const bool isField =
          deposit && deposit->IsPlanted() && helpers::contains(work->plantObjects, deposit->GetObjectIdx());
        if(!isField && !nofCustomPlanter::IsFreeForPlants(world, pt))
            continue;
        for(unsigned i = 0; i < numPlants; ++i)
            ++nodes[i][nofCustomPlanter::GetGrowthAt(world, pt, work->plantObjects[i])];
    }
    // Ein kleiner Umkreis hat weniger Knoten, als eine große Plantage nutzt
    const unsigned area = 3u * work->plantRadius * (work->plantRadius + 1u);
    const unsigned numBest = std::max(1u, std::min(content.GetNumBestFields(), area));
    std::vector<uint8_t> result;
    for(unsigned i = 0; i < numPlants; ++i)
    {
        if(work->IsWildOnly(i))
        {
            result.push_back(static_cast<uint8_t>(numWild[i] > 0 ? wildGrowth[i] / numWild[i] : 0u));
            continue;
        }
        const Histogram& histogram = nodes[i];
        unsigned sum = 0, left = numBest;
        for(unsigned growth = MAX_GROWTH; growth > 0 && left > 0; --growth)
        {
            const unsigned used = std::min<unsigned>(left, histogram[growth]);
            sum += used * growth;
            left -= used;
        }
        // Wächst sie irgendwo ein wenig, ist es mindestens 1
        result.push_back(static_cast<uint8_t>((sum + numBest - 1u) / numBest));
    }
    return result;
}

namespace {
    bool isPlantationWorking(const nobUsual& plantation)
    {
        return plantation.HasWorker() && !plantation.IsProductionDisabled();
    }
} // namespace

unsigned findBestPlantGrowth(const GamePlayer& player, const BuildingType bld, const unsigned recipe)
{
    unsigned best = 0;
    for(const nobUsual* plantation : player.GetBuildingRegister().GetBuildings(bld))
    {
        if(isPlantationWorking(*plantation))
            best = std::max(best, plantation->GetPlantGrowth(recipe));
    }
    return best;
}

FieldStock countFieldStock(const GamePlayer& player, const BuildingType bld)
{
    const GameWorldBase& world = player.GetGameWorld();
    const Content& content = getActiveContent();
    const LuaWork* work = content.GetLuaWork(bld);
    FieldStock result;
    if(!work || !work->IsPlanter())
        return result;
    const auto numPlants = static_cast<unsigned>(work->plantObjects.size());
    result.numHarvests.resize(numPlants, 0u);
    result.harvestPercent.resize(numPlants, 0u);
    std::vector<bool> isCounted(static_cast<std::size_t>(world.GetWidth()) * world.GetHeight(), false);
    for(const nobUsual* plantation : player.GetBuildingRegister().GetBuildings(bld))
    {
        if(!isPlantationWorking(*plantation))
            continue;
        ++result.numPlantations;
        for(const MapPoint pt : world.GetPointsInRadius(plantation->GetPos(), work->plantRadius))
        {
            const auto* deposit = world.GetSpecObj<noDeposit>(pt);
            if(!deposit || deposit->IsEmpty() || isCounted[world.GetIdx(pt)])
                continue;
            isCounted[world.GetIdx(pt)] = true;
            for(unsigned i = 0; i < numPlants; ++i)
            {
                if(work->IsWildOnly(i) || deposit->GetObjectIdx() != work->plantObjects[i])
                    continue;
                const unsigned num = deposit->IsGrowing() ? deposit->GetFullAmount() : deposit->GetAmount();
                result.numHarvests[i] += num;
                result.harvestPercent[i] +=
                  num
                  * content.GetHarvestPercent(nofCustomPlanter::GetGrowthAt(world, pt, work->plantObjects[i]),
                                              deposit->IsFertilized());
                break;
            }
        }
        const std::vector<unsigned> seeds = plantation->CountSeeds();
        for(unsigned i = 0; i < numPlants && i < seeds.size(); ++i)
        {
            if(seeds[i] == 0 || work->IsWildOnly(i))
                continue;
            const CustomMapObject* plant = content.GetMapObject(work->plantObjects[i]);
            const unsigned num = seeds[i] * std::max(1u, plant ? plant->plantSize : 1u);
            result.numHarvests[i] += num;
            result.harvestPercent[i] += num * content.GetHarvestPercent(plantation->GetPlantGrowth(i), false);
        }
    }
    return result;
}

bool isSeedForBetterPlace(const GameWorldBase& world, const nobUsual& plantation, const unsigned recipe)
{
    const BuildingType bld = plantation.GetBuildingType();
    const std::vector<GoodType>& seeds = getBuildingProducts(world, bld).GetOwnSeeds(recipe);
    if(seeds.empty())
        return false;
    const BuildingRegister& buildings = world.GetPlayer(plantation.GetPlayer()).GetBuildingRegister();
    unsigned numSeeds = 0;
    for(const nobBaseWarehouse* wh : buildings.GetStorehouses())
    {
        for(const GoodType seed : seeds)
            numSeeds += wh->GetNumRealWares(seed);
    }
    const auto getWorth = [&](const nobUsual& other) {
        const std::vector<unsigned> own = other.CountSeeds();
        return calcSowingWorth(world, other, recipe)
               / static_cast<Worth>((recipe < own.size() ? own[recipe] : 0u) + 1u);
    };
    const Worth worth = getWorth(plantation);
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bld].inputs;
    // Sie holt es jetzt: Sie arbeitet, will die Pflanze, hat Anschluss an eine Straße und entweder noch gar kein
    // Saatgut (sonst sät ihr Arbeiter erst das) oder gerade jemanden frei
    const auto wouldFetch = [&](const nobUsual& other) {
        if(!other.HasWorker() || other.IsProductionStopped() || !other.IsConnected()
           || !isRecipeWanted(world, other, recipe))
            return false;
        bool hasSeeds = false, hasSpace = false, hasHands = false;
        for(unsigned i = 0; i < slots.size(); ++i)
        {
            if(!other.IsSharedSeedInput(i))
                continue;
            hasSeeds |= other.GetNumStoredAndOrdered(i) > 0;
            if(slots[i].IsUsedBy(recipe) && other.HasSpaceInInput(i))
            {
                hasSpace = true;
                hasHands |= other.HasHandsForInput(i);
            }
        }
        return hasSpace && (!hasSeeds || hasHands);
    };
    unsigned numBetter = 0;
    for(const nobUsual* other : buildings.GetBuildings(bld))
    {
        // Gleich gut: wer zuerst fragt
        if(other == &plantation || other->GetPlantGrowth(recipe) <= plantation.GetPlantGrowth(recipe)
           || !wouldFetch(*other) || getWorth(*other) <= worth)
            continue;
        if(++numBetter >= numSeeds)
            return true;
    }
    return false;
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
        if(work->HasSeveralBreeds())
            return findBreeds(world, playerId, pos, *work);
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
    // bringt das Holz des Holzfällers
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

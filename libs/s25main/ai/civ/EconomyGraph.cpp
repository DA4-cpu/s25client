// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ai/civ/EconomyGraph.h"
#include "AddonHelperFunctions.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
#include "civ/Population.h"
#include "civ/TechTree.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace civai {

unsigned RecipeInput::AmountOf(const GoodType good) const
{
    if(wareAmounts.empty())
        return amount;
    const auto it = std::find(wares.begin(), wares.end(), good);
    return it == wares.end() ? amount : wareAmounts[static_cast<unsigned>(it - wares.begin())];
}

unsigned RecipeInput::AverageAmount() const
{
    if(wareAmounts.empty())
        return amount;
    unsigned sum = 0;
    for(const unsigned value : wareAmounts)
        sum += value;
    return sum / static_cast<unsigned>(wareAmounts.size());
}

namespace {
    /// The inputs of a building for the AI: one per input slot. Built-in mines (any of their inputs): one with all.
    /// Plätze „nur Überschuss“ (surplusOnly) sind keine Eingänge: ihre Waren kommen nach surplusInputs
    /// Mit Gruppen: nur die Eingänge der Gruppe des Rezepts mit ihren Mengen
    /// Anteil des Futters in Prozent, den die KI für Herden auf der Weide einplant. Wie viel Gras am Platz wächst, weiß
    /// sie erst dort. Steht der Hof, zählt sein gemessener Verbrauch
    constexpr unsigned GRAZING_FODDER_PERCENT = 40;

    void setRecipeInputs(Recipe& recipe, const BldWorkDescription& workDesc)
    {
        recipe.inputs.clear();
        recipe.surplusInputs.clear();
        if(!workDesc.useOneWareEach)
        {
            RecipeInput anyOf;
            for(const InputSlot& slot : workDesc.inputs)
                anyOf.wares.insert(anyOf.wares.end(), slot.wares.begin(), slot.wares.end());
            if(!anyOf.wares.empty())
                recipe.inputs.push_back(std::move(anyOf));
            return;
        }
        for(const InputSlot& slot : workDesc.inputs)
        {
            // Dünger ist freiwillig: Keine Plantage wartet darauf, für die KI ist er kein Eingang
            // Zuchttiere braucht ein Gebäude nur einmal, am Anfang (EconomyPlanner::NeedsBreedersToStart)
            if(!slot.IsUsedBy(recipe.group) || slot.fertilizer || slot.breeding)
                continue;
            if(slot.surplusOnly)
            {
                for(const GoodType good : slot.wares)
                {
                    if(good != GoodType::Nothing && !helpers::contains(recipe.surplusInputs, good))
                        recipe.surplusInputs.push_back(good);
                }
            } else if(slot.recipeAmounts.empty())
            {
                recipe.inputs.push_back(
                  RecipeInput{slot.wares, slot.amount, {slot.amounts.begin(), slot.amounts.end()}});
            } else
            {
                const std::vector<uint16_t>& amounts = slot.recipeAmounts[recipe.group];
                RecipeInput input{slot.wares, *std::max_element(amounts.begin(), amounts.end()), {}};
                if(std::any_of(amounts.begin(), amounts.end(), [&](const uint16_t a) { return a != input.amount; }))
                    input.wareAmounts.assign(amounts.begin(), amounts.end());
                if(slot.graze)
                {
                    const auto reduce = [](const unsigned amount) {
                        return std::max(1u, amount * GRAZING_FODDER_PERCENT / 100u);
                    };
                    input.amount = reduce(input.amount);
                    for(unsigned& amount : input.wareAmounts)
                        amount = reduce(amount);
                }
                recipe.inputs.push_back(std::move(input));
            }
        }
    }

    /// Das Holz der Baumarten (rttr:SetTree, rttr:AddTree) sind weitere Produkte des Holzfällers: Er bringt das der
    /// gefällten Art
    void addTreeWood(const civ::Content& content, Recipe& recipe)
    {
        if(recipe.source.kind != SourceKind::Trees || recipe.outputs.empty())
            return;
        for(const civ::TreeSpecies& species : content.GetTreeSpecies())
        {
            if(species.fellable && species.wood != GoodType::Nothing
               && !helpers::contains(recipe.outputs, species.wood))
            {
                recipe.outputs.push_back(species.wood);
                // Es kostet so viele Arbeitsschritte wie das Produkt des Holzfällers
                recipe.outputSteps.push_back(recipe.outputSteps.front());
                recipe.outputTechs.push_back(recipe.outputTechs.front());
            }
        }
    }

    /// Produkte einer Gruppe: die erste Ware (outputs), die anderen desselben Arbeitsschritts (byproducts) mit ihrer
    /// Menge je Stück der ersten
    void setGroupProducts(const civ::Content& content, Recipe& recipe, const civ::ProductionRecipe& group,
                          const unsigned outputRatio)
    {
        const auto numTrees = std::count_if(content.GetTreeSpecies().begin(), content.GetTreeSpecies().end(),
                                            [](const civ::TreeSpecies& species) { return species.fellable; });
        const auto numAnimals = std::count_if(content.GetAnimalKinds().begin(), content.GetAnimalKinds().end(),
                                              [](const civ::AnimalKind& kind) { return kind.huntable; });
        const auto getShare = [&](const civ::RecipeProduct& product) {
            std::size_t share = 100;
            if(!product.trees.empty())
                share = share * product.trees.size() / static_cast<std::size_t>(std::max<std::ptrdiff_t>(1, numTrees));
            if(!product.animals.empty())
            {
                share =
                  share * product.animals.size() / static_cast<std::size_t>(std::max<std::ptrdiff_t>(1, numAnimals));
            }
            return std::clamp<unsigned>(static_cast<unsigned>(share), 1u, 100u);
        };
        const unsigned ratio = std::max(1u, outputRatio);
        const civ::RecipeProduct& main = group.products.front();
        // Eine feste Menge der ersten Ware als Arbeitsschritte: Mit outputRatio 1 und amount 0.5 kostet es 2 Schritte
        const unsigned mainSteps = std::max(1u, main.fixedAmount > 0 ? ratio * 100u / main.fixedAmount : main.steps);
        for(const GoodType good : main.GetWares())
        {
            recipe.outputs.push_back(good);
            recipe.outputSteps.push_back(mainSteps);
            recipe.outputTechs.push_back(main.technology);
        }
        for(unsigned k = 1; k < group.products.size(); ++k)
        {
            const civ::RecipeProduct& product = group.products[k];
            const std::vector<GoodType> wares = product.GetWares();
            const unsigned perMain =
              product.fixedAmount > 0 ? product.fixedAmount * mainSteps / ratio : mainSteps * 100u / product.steps;
            for(const GoodType good : wares)
            {
                recipe.byproducts.push_back(good);
                recipe.byproductAmounts.push_back(std::max(1u, perMain / static_cast<unsigned>(wares.size())));
                recipe.byproductTechs.push_back(product.technology);
                recipe.byproductShares.push_back(getShare(product));
                if(product.fixedAmount > 0)
                    recipe.fixedByproducts.push_back(good);
                if(product.byproduct)
                    recipe.sideProducts.push_back(good);
            }
        }
    }

    /// Das Mittel aller Gruppen eines Gebäudes, jede gleich oft (für GetBuildingRecipes)
    Recipe combineGroups(const std::vector<Recipe>& groups)
    {
        const auto num = static_cast<double>(groups.size());
        const double ratio = std::max(1u, groups.front().outputRatio);
        Recipe result = groups.front();
        // Eingänge: die gleichen Waren zusammen, die Menge je Ware im Mittel
        result.inputs.clear();
        std::vector<std::vector<double>> amounts;
        for(const Recipe& group : groups)
        {
            for(const RecipeInput& input : group.inputs)
            {
                auto it = std::find_if(result.inputs.begin(), result.inputs.end(),
                                       [&](const RecipeInput& other) { return other.wares == input.wares; });
                if(it == result.inputs.end())
                {
                    result.inputs.push_back(RecipeInput{input.wares, 0, {}});
                    amounts.emplace_back(input.wares.size(), 0.);
                    it = result.inputs.end() - 1;
                }
                std::vector<double>& sums = amounts[static_cast<unsigned>(it - result.inputs.begin())];
                for(unsigned w = 0; w < input.wares.size(); ++w)
                    sums[w] += input.AmountOf(input.wares[w]) / num;
            }
            for(const GoodType good : group.inputWares)
            {
                if(!helpers::contains(result.inputWares, good))
                    result.inputWares.push_back(good);
            }
            for(const GoodType good : group.surplusInputs)
            {
                if(!helpers::contains(result.surplusInputs, good))
                    result.surplusInputs.push_back(good);
            }
        }
        for(unsigned i = 0; i < result.inputs.size(); ++i)
        {
            RecipeInput& input = result.inputs[i];
            for(const double sum : amounts[i])
                input.wareAmounts.push_back(std::max(1u, static_cast<unsigned>(std::lround(sum))));
            input.amount = *std::max_element(input.wareAmounts.begin(), input.wareAmounts.end());
        }
        // Produkte: Stück je Arbeitsschritt im Mittel. Die ersten Waren aller Gruppen bleiben outputs, die Steps so,
        // dass ein gleicher Teil der Schritte für jede davon genau dieses Mittel ergibt
        std::vector<std::pair<GoodType, double>> perStep;
        std::vector<int> techs;
        const auto add = [&](const GoodType good, const double pieces, const int tech) {
            const auto it =
              std::find_if(perStep.begin(), perStep.end(), [good](const auto& entry) { return entry.first == good; });
            if(it == perStep.end())
            {
                perStep.emplace_back(good, pieces / num);
                techs.push_back(tech);
            } else
            {
                it->second += pieces / num;
                if(tech < 0)
                    techs[static_cast<unsigned>(it - perStep.begin())] = -1;
            }
        };
        std::vector<GoodType> mains;
        for(const Recipe& group : groups)
        {
            double products = 0;
            for(unsigned k = 0; k < group.outputs.size(); ++k)
            {
                const double pieces = ratio / group.outputSteps[k] / static_cast<double>(group.outputs.size());
                products += pieces;
                add(group.outputs[k], pieces, group.outputTechs[k]);
                if(!helpers::contains(mains, group.outputs[k]))
                    mains.push_back(group.outputs[k]);
            }
            for(unsigned k = 0; k < group.byproducts.size(); ++k)
                add(group.byproducts[k], products * group.byproductAmounts[k] / 100., group.byproductTechs[k]);
        }
        result.outputs.clear();
        result.outputSteps.clear();
        result.outputTechs.clear();
        result.byproducts.clear();
        result.byproductAmounts.clear();
        result.byproductTechs.clear();
        result.byproductShares.clear();
        double allMains = 0;
        for(unsigned i = 0; i < perStep.size(); ++i)
        {
            if(!helpers::contains(mains, perStep[i].first))
                continue;
            allMains += perStep[i].second;
            result.outputs.push_back(perStep[i].first);
            result.outputSteps.push_back(std::max(
              1u, static_cast<unsigned>(std::lround(ratio / (perStep[i].second * static_cast<double>(mains.size()))))));
            result.outputTechs.push_back(techs[i]);
        }
        for(unsigned i = 0; i < perStep.size(); ++i)
        {
            if(helpers::contains(mains, perStep[i].first))
                continue;
            result.byproducts.push_back(perStep[i].first);
            result.byproductAmounts.push_back(
              std::max(1u, static_cast<unsigned>(std::lround(perStep[i].second * 100. / allMains))));
            result.byproductTechs.push_back(techs[i]);
            // Nur Holzfäller und Jäger haben Anteile, und sie haben eine einzige Gruppe
            result.byproductShares.push_back(100u);
        }
        result.group = 0;
        return result;
    }

    /// What the built-in buildings take from the map. These buildings have their own figures in the code, so this is
    /// the only place where the AI knows them by name
    Source getBuiltinSource(const BuildingType bld)
    {
        switch(bld)
        {
            case BuildingType::Woodcutter: return {SourceKind::Trees, 0};
            case BuildingType::Quarry: return {SourceKind::StonePiles, 0};
            case BuildingType::Fishery: return {SourceKind::Fish, 0};
            case BuildingType::Hunter: return {SourceKind::Animals, 0};
            case BuildingType::Well: return {SourceKind::Water, 0};
            case BuildingType::Farm:
            case BuildingType::Vineyard:
            case BuildingType::Charburner: return {SourceKind::Land, 0};
            // The ore of the mine (original or mine = { resource } of rttr:SetBuilding)
            case BuildingType::GraniteMine:
            case BuildingType::CoalMine:
            case BuildingType::IronMine:
            case BuildingType::GoldMine:
                return {SourceKind::Ore, static_cast<unsigned>(civ::getActiveContent().GetMineResource(bld))};
            default: return {};
        }
    }

    /// Was ein Gebäude mit einer Arbeitsweise aus Lua von der Karte nimmt (Werkstätten und eingebaute Gebäude, denen
    /// rttr:SetBuilding eine andere Arbeitsweise gibt). Werkstatt im Gebäude: nichts
    Source getLuaWorkSource(const civ::LuaWork& work, const unsigned recipe)
    {
        if(work.IsCollector())
        {
            const unsigned object = work.GetCollectObject(recipe);
            return object == civ::STONE_PILES ? Source{SourceKind::StonePiles, 0} :
                                                Source{SourceKind::MapObject, object};
        }
        // Was die Plantage nur wild erntet, nimmt sie wie ein Sammler
        if(work.IsPlanter())
        {
            return {work.IsWildOnly(recipe) ? SourceKind::MapObject : SourceKind::Plantable,
                    work.GetPlantObject(recipe)};
        }
        if(work.IsMine())
            return {SourceKind::Ore, static_cast<unsigned>(work.GetMineResource(recipe))};
        return {};
    }

    /// Radius in which the worker takes the source, if it can be counted on the map around the building
    unsigned getReach(const Source& source, const BuildingType bld)
    {
        switch(source.kind)
        {
            case SourceKind::Ore: return MINER_RADIUS;
            case SourceKind::Trees:
            case SourceKind::StonePiles:
            case SourceKind::Fish:
            case SourceKind::MapObject: return nofFarmhand::GetWorkRadius(bld);
            // Animals move, land and plants are counted by the work of the building itself, water is under the well
            case SourceKind::None:
            case SourceKind::Water:
            case SourceKind::Animals:
            case SourceKind::Land:
            case SourceKind::Plantable:
            case SourceKind::Breeders: return 0;
        }
        return 0;
    }

    /// Produkte der eingebauten Gebäude: die aus dem Inhalt (outputs in rttr:SetBuilding, sonst die des
    /// Originalspiels). Der Tempel bleibt vorerst wie im Originalspiel
    std::vector<GoodType> getBuiltinOutputs(const civ::Content& content, const BuildingType bld)
    {
        if(bld == BuildingType::Temple)
            return {GoodType::Gold, GoodType::IronOre, GoodType::Coal, GoodType::Stones};
        if(const civ::Products* products = content.GetProducts(bld))
            return products->GetAllProducts();
        std::vector<GoodType> result;
        if(const auto* good = boost::variant2::get_if<GoodType>(&BLD_WORK_DESC[bld].producedWare))
            result.push_back(*good);
        return result;
    }
} // namespace

bool makesOwnInput(const Recipe& recipe, const GoodType good, const std::function<bool(unsigned)>& isResearched)
{
    if(recipe.source.kind != SourceKind::Plantable || !helpers::contains(recipe.inputWares, good))
        return false;
    if(helpers::contains(recipe.outputs, good))
        return true;
    for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
    {
        const int tech = recipe.byproductTechs[i];
        if(recipe.byproducts[i] == good && (tech < 0 || isResearched(static_cast<unsigned>(tech))))
            return true;
    }
    return false;
}

EconomyGraph::EconomyGraph(const GameWorldBase& world)
{
    const civ::Content& content = world.GetTechTree().GetContent();
    for(const civ::CustomMapObject& obj : content.GetMapObjects())
        mapObjectNames_.push_back(obj.title);
    for(const civ::CustomOre& ore : content.GetOres())
        oreNames_.push_back(ore.title);
    AddBuiltinRecipes(world);
    AddCustomRecipes(world);
    AddRenewers(world);
    FindReturnedProducts();
}

void EconomyGraph::FindReturnedProducts()
{
    // Eine Ware, die als Eingang eines Erzeugers von `input` verbraucht wird, steckt in `input`
    const auto isMadeWith = [this](const GoodType input, const GoodType good) {
        return helpers::contains_if(producers_[input], [&](const unsigned idx) {
            return helpers::contains(recipes_[idx].outputs, input) && helpers::contains(recipes_[idx].inputWares, good);
        });
    };
    for(Recipe& recipe : recipes_)
    {
        for(const GoodType good : recipe.fixedByproducts)
        {
            if(helpers::contains_if(recipe.inputWares, [&](const GoodType input) { return isMadeWith(input, good); }))
                recipe.returned.push_back(good);
        }
    }
    // Ein Rezept aus mehreren Gruppen: Die Ware kommt in jeder, die sie bringt, nur zurück. Ebenso die Nebenprodukte
    const auto setReturned = [this](Recipe& recipe, const std::vector<unsigned>& groups) {
        recipe.returned.clear();
        recipe.sideProducts.clear();
        for(const GoodType good : recipe.byproducts)
        {
            const auto isInAll = [&](std::vector<GoodType> Recipe::*const list) {
                return std::all_of(groups.begin(), groups.end(), [&](const unsigned idx) {
                    return !helpers::contains(recipes_[idx].byproducts, good)
                           || helpers::contains(recipes_[idx].*list, good);
                });
            };
            if(isInAll(&Recipe::returned))
                recipe.returned.push_back(good);
            if(isInAll(&Recipe::sideProducts))
                recipe.sideProducts.push_back(good);
        }
    };
    for(Recipe& recipe : buildingRecipes_)
        setReturned(recipe, recipesOf_[recipe.building]);
    // Die Rezepte, mit denen die KI plant
    for(const Recipe& recipe : buildingRecipes_)
    {
        if(!HasSeveralSources(recipe.building))
        {
            planRecipes_.push_back(recipe);
            continue;
        }
        for(const unsigned first : recipesOf_[recipe.building])
        {
            if(recipes_[first].planGroup != recipes_[first].group)
                continue;
            std::vector<unsigned> groups;
            std::vector<Recipe> list;
            for(const unsigned idx : recipesOf_[recipe.building])
            {
                if(recipes_[idx].planGroup == recipes_[first].group)
                {
                    groups.push_back(idx);
                    list.push_back(recipes_[idx]);
                }
            }
            if(list.size() == 1u)
            {
                planRecipes_.push_back(list.front());
                continue;
            }
            // Hof mit mehreren Arten: alles, was diese Art bringt, zu gleichen Teilen
            Recipe combined = combineGroups(list);
            combined.group = combined.planGroup = recipes_[first].group;
            setReturned(combined, groups);
            planRecipes_.push_back(std::move(combined));
        }
    }
}

void EconomyGraph::AddBuiltinRecipes(const GameWorldBase& world)
{
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        // Die Werft stellt Boote her (Ware Boat, ein Werkzeug des Fischers). Schiffe baut sie nur, wenn der Spieler sie
        // umstellt (nobShipYard::Mode)
        if(isCustomBuilding(bld) || !BuildingProperties::IsUsual(bld) || BuildingProperties::IsMilitary(bld))
            continue;
        const BldWorkDescription& workDesc = BLD_WORK_DESC[bld];
        if(!workDesc.job)
            continue;
        Recipe recipe;
        recipe.building = bld;
        // Mit einer Arbeitsweise aus Lua (rttr:SetBuilding) wie eine Werkstatt mit derselben Arbeitsweise
        const civ::LuaWork* luaWork = civ::getActiveContent().GetLuaWork(bld);
        recipe.source = luaWork ? getLuaWorkSource(*luaWork, 0) : getBuiltinSource(bld);
        // Frames of the worker (original or rttr:SetBuilding)
        const civ::WorkTimes times = civ::getActiveContent().GetWorkTimes(bld);
        AddBuilding(world, recipe, workDesc, getBuiltinOutputs(world.GetTechTree().GetContent(), bld),
                    times.wait + times.work + times.waitAfter);
    }
}

void EconomyGraph::AddCustomRecipes(const GameWorldBase& world)
{
    const civ::Content& content = world.GetTechTree().GetContent();
    for(unsigned i = 0; i < content.GetNumBuildings(); ++i)
    {
        const BuildingType bld = getCustomBuilding(i);
        const civ::CustomBuilding& building = *content.GetBuilding(bld);
        if(building.IsLibrary() || building.IsWarehouse() || building.IsMilitary())
            continue;
        Recipe recipe;
        recipe.building = bld;
        recipe.source = getLuaWorkSource(building, 0);
        AddBuilding(world, recipe, building.workDesc, building.GetAllProducts(), building.workGFs + building.waitGFs);
    }
}

void EconomyGraph::AddBuilding(const GameWorldBase& world, const Recipe& base, const BldWorkDescription& workDesc,
                               std::vector<GoodType> outputs, const unsigned cycleGFs)
{
    // Buildings of disabled addons (wine, leather ...) do not exist in this game
    if(makeIsUnusedBuilding(world.GetGGS())(base.building))
        return;
    const civ::Content& content = world.GetTechTree().GetContent();
    const civ::Products* products = content.GetProducts(base.building);
    std::vector<Recipe> groups;
    if(products && !products->recipes.empty())
    {
        for(unsigned r = 0; r < products->recipes.size(); ++r)
        {
            Recipe recipe = base;
            recipe.group = r;
            recipe.numGroups = static_cast<unsigned>(products->recipes.size());
            recipe.planGroup = r;
            if(const civ::LuaWork* luaWork = content.GetLuaWork(base.building))
            {
                recipe.source = getLuaWorkSource(*luaWork, r);
                recipe.breed = luaWork->GetBreedOf(r);
                if(luaWork->HasSeveralBreeds())
                {
                    const std::vector<unsigned>& breeds = luaWork->recipeBreeds;
                    recipe.planGroup =
                      static_cast<unsigned>(std::find(breeds.begin(), breeds.end(), recipe.breed) - breeds.begin());
                }
            }
            setRecipeInputs(recipe, workDesc);
            setGroupProducts(content, recipe, products->recipes[r], content.GetOutputRatio(base.building));
            addTreeWood(content, recipe);
            groups.push_back(std::move(recipe));
        }
    } else
    {
        Recipe recipe = base;
        setRecipeInputs(recipe, workDesc);
        // GoodType::Nothing is no ware (some buildings use it for "no product")
        helpers::erase(outputs, GoodType::Nothing);
        for(const GoodType good : outputs)
        {
            recipe.outputs.push_back(good);
            recipe.outputSteps.push_back(products ? products->GetProductSteps(good) : 100u);
            recipe.outputTechs.push_back(products ? products->GetProductTechnology(good) : -1);
        }
        addTreeWood(content, recipe);
        groups.push_back(std::move(recipe));
    }
    for(Recipe& recipe : groups)
        FinishRecipe(world, recipe, cycleGFs);
    helpers::erase_if(groups, [](const Recipe& recipe) { return recipe.outputs.empty(); });
    // Gruppen, die nur Überschuss verwerten, sind kein Weg zu ihren Produkten, wenn das Gebäude noch andere hat. Sonst
    // hielte die KI sie für kostenlos. Beispiel Slaughterhouse: Esel, die niemand zum Tragen braucht, werden Fleisch.
    // Ein Slaughterhouse ohne Schlachtvieh stünde trotzdem still
    const auto takesOnlySurplus = [](const Recipe& recipe) {
        return recipe.inputs.empty() && !recipe.surplusInputs.empty();
    };
    if(!std::all_of(groups.begin(), groups.end(), takesOnlySurplus))
        helpers::erase_if(groups, takesOnlySurplus);
    if(groups.empty())
        return; // Makes no wares (forester, donkey breeder ...)
    buildingRecipes_.push_back(groups.size() == 1u ? groups.front() : combineGroups(groups));
    Recipe& all = buildingRecipes_.back();
    all.sources.clear();
    for(const Recipe& recipe : groups)
    {
        if(recipe.source.kind != SourceKind::None && !helpers::contains_if(all.sources, [&](const Source& source) {
               return sameSource(source, recipe.source);
           }))
            all.sources.push_back(recipe.source);
    }
    const civ::LuaWork* luaWorkOfAll = content.GetLuaWork(base.building);
    hasSeveralSources_[base.building] = all.sources.size() > 1u || (luaWorkOfAll && luaWorkOfAll->HasSeveralBreeds());
    for(Recipe& recipe : groups)
    {
        const auto idx = static_cast<unsigned>(recipes_.size());
        for(const std::vector<GoodType>* wares : {&recipe.outputs, &recipe.byproducts})
        {
            for(const GoodType good : *wares)
            {
                if(!helpers::contains(producers_[good], idx))
                    producers_[good].push_back(idx);
            }
        }
        recipesOf_[recipe.building].push_back(idx);
        recipes_.push_back(std::move(recipe));
    }
}

void EconomyGraph::FinishRecipe(const GameWorldBase& world, Recipe& recipe, const unsigned cycleGFs) const
{
    for(RecipeInput& input : recipe.inputs)
        helpers::erase(input.wares, GoodType::Nothing);
    helpers::erase_if(recipe.inputs, [](const RecipeInput& input) { return input.wares.empty(); });
    for(const RecipeInput& input : recipe.inputs)
    {
        for(const GoodType good : input.wares)
        {
            if(!helpers::contains(recipe.inputWares, good))
                recipe.inputWares.push_back(good);
        }
    }
    const civ::Content& content = world.GetTechTree().GetContent();
    recipe.outputRatio = content.GetOutputRatio(recipe.building);
    recipe.requiredTools = GetWorkTools(content, recipe.building);
    recipe.lockedAtStart = world.GetTechTree().IsLockedAtStart(recipe.building);
    recipe.reach = getReach(recipe.source, recipe.building);
    recipe.sources.clear();
    if(recipe.source.kind != SourceKind::None)
        recipe.sources.push_back(recipe.source);
    const double gfsPerMinute = static_cast<double>(duration_to_gfs(std::chrono::minutes(1)));
    // Die Zeit zu Hause (T107 „Pendeln“) fehlt bei der Arbeit
    const unsigned workShare = civ::usesPopulation(world) ? content.GetPopulation()->GetWorkShare() : 100u;
    recipe.nominalStepsPerMinute = gfsPerMinute / std::max(1u, cycleGFs) * workShare / 100.;
}

const Recipe* EconomyGraph::FindPlanRecipe(const PlanType& type) const
{
    if(type.group < 0 || !HasSeveralSources(type.building))
        return FindBuildingRecipe(type.building);
    const auto it = std::find_if(planRecipes_.begin(), planRecipes_.end(), [&](const Recipe& recipe) {
        return recipe.building == type.building && static_cast<int>(recipe.planGroup) == type.group;
    });
    return it == planRecipes_.end() ? nullptr : &*it;
}

const Recipe* EconomyGraph::FindBuildingRecipe(const BuildingType bld) const
{
    const auto it = std::find_if(buildingRecipes_.begin(), buildingRecipes_.end(),
                                 [bld](const Recipe& r) { return r.building == bld; });
    return it == buildingRecipes_.end() ? nullptr : &*it;
}

void EconomyGraph::AddRenewers(const GameWorldBase& world)
{
    // Buildings which only make a source grow: the forester, and the plantations of lua without a product (they plant
    // the map object which collectors take). Plantations with a product harvest themselves and are recipes
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    const civ::Content& content = world.GetTechTree().GetContent();
    // Der Förster pflanzt Bäume nur in der Arbeitsweise des Originals
    if(!isUnused(BuildingType::Forester) && !content.GetLuaWork(BuildingType::Forester))
    {
        const unsigned reach = nofFarmhand::GetWorkRadius(BuildingType::Forester);
        renewers_.push_back({BuildingType::Forester, {SourceKind::Trees, 0}, reach});
    }
    // Plantagen aus Lua ohne Produkt: Werkstätten und eingebaute Gebäude mit plant = { object = ... } (z.B. ein
    // Förster, der ein Kartenobjekt pflanzt)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const civ::LuaWork* work = content.GetLuaWork(bld);
        const civ::Products* products = content.GetProducts(bld);
        if(!work || !work->IsPlanter() || isUnused(bld)
           || (products
               && (products->product != GoodType::Nothing || !products->productChoices.empty()
                   || !products->productByInput.empty())))
            continue;
        renewers_.push_back({bld, {SourceKind::MapObject, work->plantObjects.front()}, work->plantRadius});
    }
}

std::vector<std::vector<GoodType>> EconomyGraph::GetWorkTools(const civ::Content& content, const BuildingType bld)
{
    std::vector<std::vector<GoodType>> result;
    if(!content.HasToolReform())
        return result;
    const civ::BuildingTools& tools = content.GetBuildingTools(bld);
    if(tools.baseSpeed > 0)
        return result;
    for(const civ::BuildingTools::Slot& slot : tools.slots)
    {
        std::vector<GoodType> wares;
        for(const GoodType good : slot.wares)
        {
            if(const civ::ToolInfo* info = content.GetTool(good); info && info->speed > 0)
                wares.push_back(good);
        }
        if(!wares.empty())
            result.push_back(std::move(wares));
    }
    return result;
}

std::string EconomyGraph::GetSourceName(const Source& source) const
{
    switch(source.kind)
    {
        case SourceKind::None: return "-";
        case SourceKind::Trees: return "Bäume";
        case SourceKind::StonePiles: return "Steinhaufen";
        case SourceKind::Fish: return "Fisch";
        case SourceKind::Water: return "Wasser";
        case SourceKind::Animals: return "Tiere";
        case SourceKind::Land: return "Ackerland";
        case SourceKind::Ore:
        {
            const auto type = static_cast<ResourceType>(source.index);
            if(isCustomOre(type))
            {
                const unsigned idx = static_cast<unsigned>(type) - static_cast<unsigned>(ResourceType::Custom0);
                return "Erz " + (idx < oreNames_.size() ? oreNames_[idx] : std::to_string(idx));
            }
            switch(type)
            {
                case ResourceType::Iron: return "Eisenerz";
                case ResourceType::Gold: return "Gold";
                case ResourceType::Coal: return "Kohle";
                case ResourceType::Granite: return "Granit";
                default: return "Erz";
            }
        }
        case SourceKind::MapObject:
            return source.index < mapObjectNames_.size() ? mapObjectNames_[source.index] : "Objekt";
        case SourceKind::Plantable:
            return "Anbaufläche " + (source.index < mapObjectNames_.size() ? mapObjectNames_[source.index] : "");
        case SourceKind::Breeders:
            return "Wildtiere für " + civ::getIdentifier(static_cast<BuildingType>(source.index));
    }
    return "-";
}

} // namespace civai

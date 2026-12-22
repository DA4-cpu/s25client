// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ai/civ/EconomyGraph.h"
#include "AddonHelperFunctions.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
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
            if(slot.surplusOnly)
            {
                for(const GoodType good : slot.wares)
                {
                    if(good != GoodType::Nothing && !helpers::contains(recipe.surplusInputs, good))
                        recipe.surplusInputs.push_back(good);
                }
            } else
                recipe.inputs.push_back(
                  RecipeInput{slot.wares, slot.amount, {slot.amounts.begin(), slot.amounts.end()}});
        }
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
    Source getLuaWorkSource(const civ::LuaWork& work)
    {
        if(work.IsCollector())
            return {SourceKind::MapObject, static_cast<unsigned>(work.collectObject)};
        if(work.IsPlanter())
            return {SourceKind::Plantable, static_cast<unsigned>(work.plantObject)};
        if(work.IsMine())
            return {SourceKind::Ore, static_cast<unsigned>(work.mineResource)};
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
            case SourceKind::Plantable: return 0;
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
        setRecipeInputs(recipe, workDesc);
        recipe.outputs = getBuiltinOutputs(world.GetTechTree().GetContent(), bld);
        // Mit einer Arbeitsweise aus Lua (rttr:SetBuilding) wie eine Werkstatt mit derselben Arbeitsweise
        const civ::LuaWork* luaWork = civ::getActiveContent().GetLuaWork(bld);
        recipe.source = luaWork ? getLuaWorkSource(*luaWork) : getBuiltinSource(bld);
        // Der Holzfäller bringt das Holz der gefällten Art (rttr:SetTree, rttr:AddTree): jedes ist ein Produkt
        if(recipe.source.kind == SourceKind::Trees)
        {
            for(const civ::TreeSpecies& species : world.GetTechTree().GetContent().GetTreeSpecies())
            {
                if(species.fellable && species.wood != GoodType::Nothing
                   && !helpers::contains(recipe.outputs, species.wood))
                    recipe.outputs.push_back(species.wood);
            }
        }
        // Frames of the worker (original or rttr:SetBuilding)
        const civ::WorkTimes times = civ::getActiveContent().GetWorkTimes(bld);
        AddRecipe(world, std::move(recipe), times.wait + times.work + times.waitAfter);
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
        setRecipeInputs(recipe, building.workDesc);
        recipe.outputs = building.GetAllProducts();
        recipe.source = getLuaWorkSource(building);
        AddRecipe(world, std::move(recipe), building.workGFs + building.waitGFs);
    }
}

void EconomyGraph::AddRecipe(const GameWorldBase& world, Recipe recipe, const unsigned cycleGFs)
{
    // Buildings of disabled addons (wine, leather ...) do not exist in this game
    if(makeIsUnusedBuilding(world.GetGGS())(recipe.building))
        return;
    for(const civ::Byproduct& byproduct : world.GetTechTree().GetByproducts(recipe.building))
    {
        if(byproduct.ware == GoodType::Nothing)
            continue;
        recipe.byproducts.push_back(byproduct.ware);
        recipe.byproductAmounts.push_back(byproduct.amount);
        recipe.byproductTechs.push_back(byproduct.technology ? static_cast<int>(*byproduct.technology) : -1);
    }
    // GoodType::Nothing is no ware (some buildings use it for "no product")
    const auto isNothing = [](const GoodType good) { return good == GoodType::Nothing; };
    helpers::erase_if(recipe.outputs, isNothing);
    for(RecipeInput& input : recipe.inputs)
        helpers::erase_if(input.wares, isNothing);
    helpers::erase_if(recipe.inputs, [](const RecipeInput& input) { return input.wares.empty(); });
    for(const RecipeInput& input : recipe.inputs)
    {
        for(const GoodType good : input.wares)
        {
            if(!helpers::contains(recipe.inputWares, good))
                recipe.inputWares.push_back(good);
        }
    }
    if(recipe.outputs.empty() && recipe.byproducts.empty())
        return; // Makes no wares (forester, donkey breeder ...)
    const civ::Content& content = world.GetTechTree().GetContent();
    recipe.outputRatio = content.GetOutputRatio(recipe.building);
    const civ::Products* products = content.GetProducts(recipe.building);
    for(const GoodType good : recipe.outputs)
    {
        // Das Holz der Baumarten kostet so viele Arbeitsschritte wie das Produkt des Holzfällers
        if(recipe.source.kind == SourceKind::Trees && !recipe.outputSteps.empty())
            recipe.outputSteps.push_back(recipe.outputSteps.front());
        else
            recipe.outputSteps.push_back(products ? products->GetProductSteps(good) : 100u);
    }
    recipe.requiredTools = GetWorkTools(content, recipe.building);
    recipe.lockedAtStart = world.GetTechTree().IsLockedAtStart(recipe.building);
    recipe.reach = getReach(recipe.source, recipe.building);
    const double gfsPerMinute = static_cast<double>(duration_to_gfs(std::chrono::minutes(1)));
    recipe.nominalStepsPerMinute = gfsPerMinute / std::max(1u, cycleGFs);

    const auto idx = static_cast<unsigned>(recipes_.size());
    for(const GoodType good : recipe.outputs)
        producers_[good].push_back(idx);
    for(const GoodType good : recipe.byproducts)
    {
        if(!helpers::contains(producers_[good], idx))
            producers_[good].push_back(idx);
    }
    recipes_.push_back(std::move(recipe));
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
        renewers_.push_back(
          {bld, {SourceKind::MapObject, static_cast<unsigned>(work->plantObject)}, work->plantRadius});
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
    }
    return "-";
}

} // namespace civai

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/ToolBenefit.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "gameData/CivContentDesc.h"
#include <algorithm>
#include <optional>

namespace civ {

namespace {
    /// Wert eines Arbeitsschritts: das wertvollste Produkt oder die wertvollste Gruppe von dem, was gebraucht wird. Ist
    /// es nichts, von allem
    class BestStep
    {
    public:
        void Add(const bool isWanted, const Worth worth)
        {
            if(isWanted && (!wanted_ || worth > *wanted_))
                wanted_ = worth;
            if(!any_ || worth > *any_)
                any_ = worth;
        }
        Worth Get() const { return wanted_ ? *wanted_ : any_.value_or(0); }

    private:
        std::optional<Worth> wanted_, any_;
    };

    unsigned calcOutputRatio(const BuildingType bld, const std::vector<GoodType>& tools,
                             const helpers::OptionalEnum<GoodType> product)
    {
        const Content& content = getActiveContent();
        int ratio = static_cast<int>(content.GetOutputRatio(bld));
        for(const GoodType tool : tools)
        {
            if(const ToolInfo* info = content.GetTool(tool))
                ratio += info->GetOutputBonus(product);
        }
        return static_cast<unsigned>(std::clamp(ratio, 0, static_cast<int>(MAX_OUTPUT_RATIO)));
    }

    /// Wert eines Arbeitsschritts in Hundertsteln
    Worth calcStepWorth(const GameWorldBase& world, const nobUsual& building, const std::vector<GoodType>& tools)
    {
        const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
        const WareDistribution& distribution = owner.GetWareDistribution();
        const Products* products = getActiveContent().GetProducts(building.GetBuildingType());
        BestStep best;
        if(products && !products->recipes.empty())
        {
            for(unsigned r = 0; r < building.GetNumRecipes(); ++r)
                best.Add(isRecipeWanted(world, building, r), calcRecipeWorth(world, building, r, tools));
            return best.Get();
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
            best.Add(!distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0,
                     perStep * getChoiceWorth(distribution, good) - inputs);
        }
        return best.Get();
    }

    /// Dasselbe für ein Gebäude, das es noch nicht gibt: nach den Spieldaten seines Typs
    Worth calcStepWorth(const GamePlayer& owner, const BuildingType bld, const std::vector<GoodType>& tools)
    {
        const Content& content = getActiveContent();
        const WareDistribution& distribution = owner.GetWareDistribution();
        const civai::EconomyGraph& graph = owner.GetGameWorld().GetDistributionData().graph;
        BestStep best;
        for(const unsigned i : graph.GetRecipesOf(bld))
        {
            const civai::Recipe& recipe = graph.GetRecipes()[i];
            Worth inputs = 0;
            for(const civai::RecipeInput& input : recipe.inputs)
            {
                int bonus = 0;
                for(const GoodType tool : tools)
                {
                    if(const ToolInfo* info = content.GetTool(tool))
                        bonus += info->GetInputBonus(input.wares);
                }
                // Die billigste Ware des Eingangs, die der Spieler bekommen kann
                std::optional<Worth> cheapest, cheapestOfAll;
                for(const GoodType good : input.wares)
                {
                    const Worth worth = std::max<Worth>(0, static_cast<Worth>(input.AmountOf(good)) + bonus)
                                        * getChoiceWorth(distribution, good);
                    if(!cheapestOfAll || worth < *cheapestOfAll)
                        cheapestOfAll = worth;
                    if(distribution.GetWorths().IsObtainable(good) && (!cheapest || worth < *cheapest))
                        cheapest = worth;
                }
                inputs += cheapest ? *cheapest : cheapestOfAll.value_or(0);
            }
            for(unsigned k = 0; k < recipe.outputs.size(); ++k)
            {
                const GoodType first = recipe.outputs[k];
                if(!isProductUnlocked(owner, recipe.outputTechs[k]))
                    continue;
                const Worth pieces =
                  static_cast<Worth>(calcOutputRatio(bld, tools, first)) * 100 / std::max(1u, recipe.outputSteps[k]);
                Worth perPiece = getChoiceWorth(distribution, first);
                bool isWanted = !distribution.IsUnwanted(first) || distribution.GetOrders(first) > 0;
                for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
                {
                    const GoodType good = recipe.byproducts[j];
                    if(!isProductUnlocked(owner, recipe.byproductTechs[j]))
                        continue;
                    perPiece += getChoiceWorth(distribution, good) * static_cast<Worth>(recipe.byproductAmounts[j])
                                * static_cast<Worth>(recipe.byproductShares[j]) / 10000;
                    isWanted |= !helpers::contains(recipe.returned, good)
                                && !helpers::contains(recipe.sideProducts, good) && !distribution.IsUnwanted(good);
                }
                best.Add(isWanted, pieces * perPiece - inputs);
            }
        }
        return best.Get();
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

    /// Der billigste Treibstoff der Art, den der Spieler bekommen kann, für einen Arbeitsschritt oder Knoten in
    /// Hundertsteln. Nichts: Er bekommt keinen
    std::optional<Worth> calcFuelWorth(const WareDistribution& distribution, const Fuel& fuel, const Worth steps = 1)
    {
        std::optional<Worth> cheapest;
        for(const GoodType good : getActiveContent().GetFuelKinds()[fuel.kind])
        {
            if(!distribution.GetWorths().IsObtainable(good))
                continue;
            const Worth worth = getChoiceWorth(distribution, good) * static_cast<Worth>(fuel.amount) * steps
                                / static_cast<Worth>(fuel.per);
            if(!cheapest || worth < *cheapest)
                cheapest = worth;
        }
        return cheapest;
    }

    /// Verschleiß je Arbeitsschritt in Hundertsteln
    Worth calcWear(const Worth price, const unsigned durability)
    {
        return durability > 0 ? price * 100 / static_cast<Worth>(durability) : 0;
    }

    /// Tempo und Wert eines Arbeitsschritts mit diesen Werkzeugen
    struct StepWithTools
    {
        /// Werkzeuge, die wirken: Eins, dessen Treibstoff der Spieler nicht bekommt, wirkt nicht
        std::vector<GoodType> working;
        Worth speed = 0;
        /// Ohne den Treibstoff und den Verschleiß der Werkzeuge
        Worth worth = 0;
    };
    /// unworn: Ihr Verschleiß zählt nicht
    StepWithTools calcStep(const GamePlayer& owner, const BuildingType bld, const nobUsual* building,
                           const std::vector<GoodType>& tools, const GoodType unworn)
    {
        const Content& content = getActiveContent();
        const WareDistribution& distribution = owner.GetWareDistribution();
        StepWithTools result;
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
            result.working.push_back(good);
            toolSpeed += info->speed;
            if(good != unworn)
                toolCosts += calcWear(distribution.GetWorths().GetWorth(good), info->durability);
        }
        // Der Weg nach draußen wird mit einem Werkzeug nicht kürzer, nur die Arbeit dort: Sein Tempo zählt halb.
        // Deshalb hier alles mal 2
        const GameWorldBase& world = owner.GetGameWorld();
        const bool isOutside = world.GetDistributionData().worksOutside[bld];
        result.speed =
          2 * static_cast<Worth>(content.GetBuildingTools(bld).baseSpeed) + (isOutside ? 1 : 2) * toolSpeed;
        const Worth worth =
          building ? calcStepWorth(world, *building, result.working) : calcStepWorth(owner, bld, result.working);
        result.worth = std::max(worth, calcStepCost(content, distribution.GetWorths(), bld)) - toolCosts;
        return result;
    }

    /// Kann das Gebäude mit den Werkzeugen an seinen anderen Plätzen arbeiten?
    bool worksWithout(const BuildingType bld, const std::vector<GoodType>& others)
    {
        const Content& content = getActiveContent();
        return content.GetBuildingTools(bld).baseSpeed > 0
               || helpers::contains_if(others, [&content](const GoodType tool) {
                      const ToolInfo* info = content.GetTool(tool);
                      return info && info->speed > 0;
                  });
    }
} // namespace

ToolBenefit calcToolBenefit(const GameWorldBase& world, const nobUsual& building, const std::vector<GoodType>& tools)
{
    const StepWithTools step =
      calcStep(world.GetPlayer(building.GetPlayer()), building.GetBuildingType(), &building, tools, GoodType::Nothing);
    ToolBenefit result;
    result.worth = step.speed * step.worth;
    result.output = step.speed * static_cast<Worth>(building.CalcOutputRatio(step.working, {}));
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
    const bool useWorth = world.GetPlayer(building.GetPlayer()).GetWareDistribution().GetWorths().IsComputed();
    if(useWorth)
    {
        // Ein Werkzeug, das mehr kostet, als es bringt, bleibt im Lager
        const Worth without = worksWithout(building.GetBuildingType(), others) ?
                                std::max<Worth>(0, calcToolBenefit(world, building, others).worth) :
                                0;
        helpers::erase_if(entries, [without](const Entry& entry) { return entry.benefit.worth <= without; });
    }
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

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

ToolChooser::ToolChooser(const GamePlayer& player) : player_(player), worths_(player.GetWareDistribution().GetWorths())
{
    for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        for(const GoodType good : getActiveContent().GetGoods())
        {
            if(good != GoodType::Nothing && getActiveContent().IsEquipment(good))
                stock_[good] += wh->GetNumRealWares(good);
        }
    }
}

ToolChooser::ToolChooser(const GamePlayer& player, const helpers::EnumArray<unsigned, GoodType>& inWarehouses)
    : player_(player), worths_(player.GetWareDistribution().GetWorths()), stock_(inWarehouses)
{}

void ToolChooser::Take(const GoodType good)
{
    if(stock_[good] > 0)
    {
        --stock_[good];
        return;
    }
    const std::optional<unsigned> maker = FindMaker(good);
    if(!maker)
        return;
    const civai::Recipe& recipe = player_.GetGameWorld().GetDistributionData().graph.GetRecipes()[*maker];
    const auto it = helpers::find(recipe.outputs, good);
    const Worth steps =
      it == recipe.outputs.end() ?
        100 :
        std::max<Worth>(1, static_cast<Worth>(recipe.outputSteps[static_cast<unsigned>(it - recipe.outputs.begin())])
                             * 100 / std::max(1u, recipe.outputRatio));
    GetStepsLeft(recipe.building) -= steps;
    for(const civai::RecipeInput& input : recipe.inputs)
    {
        // Von der Ware, von der noch am meisten da ist
        const auto ware =
          std::max_element(input.wares.begin(), input.wares.end(),
                           [this](const auto lhs, const auto rhs) { return GetInputLeft(lhs) < GetInputLeft(rhs); });
        GetInputLeft(*ware) -= static_cast<Worth>(input.AmountOf(*ware)) * steps / 100;
    }
}

Worth& ToolChooser::GetStepsLeft(const BuildingType bld)
{
    const auto it = stepsLeft_.find(bld);
    if(it != stepsLeft_.end())
        return it->second;
    const Worth windowGFs = static_cast<Worth>(BALANCE_MINUTES) * EconomyStatistics::GetGFsPerMinute();
    Worth steps = 0;
    for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
    {
        if(!building->IsProductionDisabled())
            steps += windowGFs * 100 / std::max(1u, building->GetStepGFs());
    }
    return stepsLeft_.emplace(bld, steps).first->second;
}

Worth& ToolChooser::GetInputLeft(const GoodType good)
{
    return inputsLeft_.emplace(good, worths_.GetAvailableSoon(good)).first->second;
}

std::optional<unsigned> ToolChooser::FindMaker(const GoodType good)
{
    const civai::EconomyGraph& graph = player_.GetGameWorld().GetDistributionData().graph;
    for(const unsigned i : graph.GetProducers(good))
    {
        const civai::Recipe& recipe = graph.GetRecipes()[i];
        if(helpers::contains(recipe.returned, good) || GetStepsLeft(recipe.building) <= 0)
            continue;
        if(std::all_of(recipe.inputs.begin(), recipe.inputs.end(), [this](const civai::RecipeInput& input) {
               return helpers::contains_if(input.wares, [this](const GoodType ware) { return GetInputLeft(ware) > 0; });
           }))
            return i;
    }
    return std::nullopt;
}

std::optional<Worth> ToolChooser::GetPrice(const GoodType good)
{
    const bool canMake = worths_.CanBeMadeNow(good) && FindMaker(good);
    if(stock_[good] > 0)
        return canMake ? std::min(worths_.GetWorth(good), worths_.GetCostNow(good)) : worths_.GetWorth(good);
    return canMake ? std::make_optional(worths_.GetCostNow(good)) : std::nullopt;
}

const ToolChooser::Effect& ToolChooser::GetEffect(const BuildingType bld, const nobUsual* const building,
                                                  const std::vector<GoodType>& others, const GoodType tool)
{
    // Gebäude desselben Typs mit denselben Gruppen und Werkzeugen haben denselben Nutzen. Nur bei Plantagen kommt es
    // auf den Platz an: Wie viel dort wächst, ist überall anders
    const LuaWork* work = getActiveContent().GetLuaWork(bld);
    const Key key(bld, work && work->IsPlanter() ? building : nullptr,
                  building ? building->GetSourcesMask().to_string() : std::string(), others, tool);
    const auto it = effects_.find(key);
    if(it != effects_.end())
        return it->second;
    std::vector<GoodType> tools = others;
    if(tool != GoodType::Nothing)
        tools.push_back(tool);
    const StepWithTools step = calcStep(player_, bld, building, tools, tool);
    return effects_.emplace(key, Effect{step.speed, step.worth}).first->second;
}

GoodType ToolChooser::Choose(const BuildingType bld, const nobUsual* const building, const unsigned slot,
                             const std::vector<GoodType>& others)
{
    const Content& content = getActiveContent();
    const std::vector<GoodType>& tools = content.GetBuildingTools(bld).slots[slot].wares;
    // Vor der ersten Rechnung ist nichts etwas wert: das beste
    if(!worths_.IsComputed())
    {
        const auto it = std::max_element(tools.begin(), tools.end(), [](const GoodType lhs, const GoodType rhs) {
            return getToolQuality(lhs) < getToolQuality(rhs);
        });
        return it == tools.end() ? GoodType::Nothing : *it;
    }
    Worth without = 0;
    if(worksWithout(bld, others))
    {
        const Effect& effect = GetEffect(bld, building, others, GoodType::Nothing);
        without = std::max<Worth>(0, effect.speed * effect.stepWorth);
    }
    GoodType best = GoodType::Nothing;
    Worth bestWorth = without;
    unsigned bestDurability = 0;
    const auto check = [&](const GoodType tool, const Worth price) {
        const ToolInfo* info = content.GetTool(tool);
        if(!info)
            return;
        const Effect& effect = GetEffect(bld, building, others, tool);
        const Worth worth = effect.speed * (effect.stepWorth - calcWear(price, info->durability));
        // Gleich gut: das haltbarere
        if(worth > bestWorth || (worth == bestWorth && best != GoodType::Nothing && info->durability > bestDurability))
        {
            best = tool;
            bestWorth = worth;
            bestDurability = info->durability;
        }
    };
    bool isAvailable = false;
    for(const GoodType tool : tools)
    {
        if(const std::optional<Worth> price = GetPrice(tool))
        {
            isAvailable = true;
            check(tool, *price);
        }
    }
    if(isAvailable)
        return best;
    // Der Spieler hat keins und kann keins herstellen: das beste, für das er etwas bauen darf, sonst das beste von
    // allen. So sieht er, was fehlt, und die KI weiß, was sie bauen soll
    const bool isAnyObtainable =
      helpers::contains_if(tools, [this](const GoodType tool) { return worths_.IsObtainable(tool); });
    for(const GoodType tool : tools)
    {
        if(worths_.IsObtainable(tool) || (!isAnyObtainable && worths_.GetBase(tool) > 0))
            check(tool, worths_.GetCostNow(tool));
    }
    return best;
}

GoodType ToolChooser::Choose(const nobUsual& building, const unsigned slot)
{
    return Choose(building.GetBuildingType(), &building, slot, building.GetToolsOfOtherSlots(slot));
}

GoodType ToolChooser::Choose(const BuildingType bld, const unsigned slot)
{
    return Choose(bld, nullptr, slot, {});
}

GoodType ToolChooser::ChooseGear(const std::vector<GoodType>& gears, const bool isNeeded)
{
    /// Gerechnet wird für 1000 Knoten
    constexpr Worth NODES = 1000;
    const Content& content = getActiveContent();
    // Vor der ersten Rechnung ist nichts etwas wert: das mit der größten Tragkraft
    if(!worths_.IsComputed())
    {
        const auto getCapacity = [&content](const GoodType good) {
            const TransportGear* gear = content.GetTransportGear(good);
            return gear ? gear->GetCapacity() : 0u;
        };
        const auto it = std::max_element(gears.begin(), gears.end(), [&](const GoodType lhs, const GoodType rhs) {
            return getCapacity(lhs) < getCapacity(rhs);
        });
        return it == gears.end() ? GoodType::Nothing : *it;
    }
    const WareDistribution& distribution = player_.GetWareDistribution();
    const Worth hands = std::max(1u, content.GetTransport().capacity);
    const Worth way = worths_.GetCosts().GetWage() * NODES * static_cast<Worth>(GFS_PER_NODE)
                      / static_cast<Worth>(EconomyStatistics::GetGFsPerMinute());
    // Zuerst, was der Spieler hat oder jetzt herstellen kann. Sonst wie bei den Werkzeugen: wofür er etwas bauen darf,
    // dann alle
    enum class Source
    {
        Available,
        Obtainable,
        All
    };
    for(const Source source : {Source::Available, Source::Obtainable, Source::All})
    {
        GoodType best = GoodType::Nothing;
        Worth bestGain = 0;
        bool isAny = false;
        for(const GoodType good : gears)
        {
            const TransportGear* gear = content.GetTransportGear(good);
            std::optional<Worth> price;
            if(source == Source::Available)
                price = GetPrice(good);
            else if(source == Source::Obtainable ? worths_.IsObtainable(good) : worths_.GetBase(good) > 0)
                price = worths_.GetCostNow(good);
            if(!gear || !price)
                continue;
            isAny = true;
            // Was es auf den 1000 Knoten spart: So lange bräuchte jemand ohne Transportmittel für dieselbe Ladung,
            // minus so lange braucht er damit. Dazu kommen Futter und Wagen. Von seinen Arten (modes) zählt die beste,
            // für die er alles bekommt. Beispiel Esel: 6 Volumen trägt er auf 1 Gang statt auf 3, das spart 2000 Knoten
            // Weg
            std::optional<Worth> saved;
            for(const bool withAll : {true, false})
            {
                for(const GearMode& mode : gear->modes)
                {
                    Worth value = way * (hands + static_cast<Worth>(mode.capacity)) / hands
                                  - way * 100 / static_cast<Worth>(mode.speed);
                    bool isComplete = true;
                    for(const Fuel& fuel : mode.fuels)
                    {
                        const std::optional<Worth> fuelWorth = calcFuelWorth(distribution, fuel, NODES);
                        isComplete &= fuelWorth.has_value();
                        value -= fuelWorth.value_or(0) / 100;
                    }
                    if((isComplete || !withAll) && (!saved || value > *saved))
                        saved = value;
                }
                if(saved)
                    break;
            }
            const Worth gain = saved.value_or(0) - *price * NODES / static_cast<Worth>(std::max(1u, gear->durability));
            if(best == GoodType::Nothing ? isNeeded || gain > 0 : gain > bestGain)
            {
                best = good;
                bestGain = gain;
            }
        }
        if(isAny)
            return best;
    }
    // Keins davon stellt irgendein Gebäude her
    return GoodType::Nothing;
}

GoodType ToolChooser::ChooseForJob(const std::vector<GoodType>& tools)
{
    for(const GoodType tool : tools)
    {
        if(stock_[tool] > 0)
            return tool;
    }
    // Zuerst, was er jetzt herstellen kann, dann, wofür er etwas bauen darf
    for(const bool isNow : {true, false})
    {
        GoodType cheapest = GoodType::Nothing;
        for(const GoodType tool : tools)
        {
            if((isNow ? worths_.CanBeMadeNow(tool) && FindMaker(tool) : worths_.IsObtainable(tool))
               && (cheapest == GoodType::Nothing || worths_.GetCostNow(tool) < worths_.GetCostNow(cheapest)))
                cheapest = tool;
        }
        if(cheapest != GoodType::Nothing)
            return cheapest;
    }
    return GoodType::Nothing;
}

} // namespace civ

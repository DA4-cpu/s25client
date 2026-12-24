// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/WareDistribution.h"
#include "AddonHelperFunctions.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "buildings/nobShipYard.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/Knowledge.h"
#include "civ/PlayerResearch.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "mygettext/mygettext.h"
#include "postSystem/PostMsg.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include <algorithm>
#include <memory>

namespace civ {

DistributionData::DistributionData(const GameWorldBase& world) : graph(world)
{
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        // Mehrere Gruppen: ein Rezept je Gruppe, hier alle Waren zusammen. Gibt es eine Ware in einer Gruppe von Anfang
        // an, zählt das
        BuildingProducts& entry = products[recipe.building];
        const auto add = [&entry](const GoodType good, const int tech) {
            const auto it = std::find(entry.products.begin(), entry.products.end(), good);
            if(it == entry.products.end())
            {
                entry.products.push_back(good);
                entry.techs.push_back(tech);
            } else if(tech < 0)
                entry.techs[static_cast<unsigned>(it - entry.products.begin())] = -1;
        };
        for(unsigned i = 0; i < recipe.outputs.size(); ++i)
            add(recipe.outputs[i], recipe.outputTechs[i]);
        for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
            add(recipe.byproducts[i], recipe.byproductTechs[i]);
        entry.returned.resize(std::max<std::size_t>(entry.returned.size(), recipe.group + 1u));
        entry.returned[recipe.group] = recipe.returned;
    }
    for(const civai::Recipe& recipe : graph.GetBuildingRecipes())
        products[recipe.building].onlyReturned = recipe.returned;

    // Die Abnehmer: Wer nimmt welche Waren gleich gern?
    const auto addConsumer = [this](std::vector<GoodType> wares) {
        helpers::erase(wares, GoodType::Nothing);
        std::sort(wares.begin(), wares.end());
        wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
        if(!wares.empty() && !helpers::contains(consumers, wares))
            consumers.push_back(std::move(wares));
    };
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld))
            continue;
        for(const CostEntry& entry : BUILDING_COSTS[bld])
            addConsumer({entry.wares.begin(), entry.wares.end()});
        for(const InputSlot& slot : BLD_WORK_DESC[bld].inputs)
        {
            // Ein Eingang „nur Überschuss“ (Composter) macht keine Ware knapp. Zuchttiere (capture) braucht ein Gebäude
            // nur einmal
            if(!slot.surplusOnly && !slot.breeding)
                addConsumer({slot.wares.begin(), slot.wares.end()});
        }
    }
    const TechTree& techTree = world.GetTechTree();
    for(const std::vector<GoodType>& wares : techTree.GetContent().GetRecruitmentWares())
        addConsumer(wares);
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        for(const TechCost& cost : techTree.get(tech).cost)
            addConsumer(cost.wares);
    }
    for(unsigned i = 0; i < consumers.size(); ++i)
    {
        for(const GoodType good : consumers[i])
            consumersOf[good].push_back(i);
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld))
            continue;
        for(const CostEntry& entry : BUILDING_COSTS[bld])
        {
            std::vector<GoodType> wares(entry.wares.begin(), entry.wares.end());
            helpers::erase(wares, GoodType::Nothing);
            std::sort(wares.begin(), wares.end());
            wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
            const auto it = std::find(consumers.begin(), consumers.end(), wares);
            const auto idx = static_cast<unsigned>(it - consumers.begin());
            if(it != consumers.end() && !helpers::contains(costEntries, idx))
                costEntries.push_back(idx);
        }
    }
    FindReplacingTools(world);
    FindCollectorsOfTrees(world);
    FindManagedInputs(world);
    FindPlants(world);
}

void DistributionData::FindManagedInputs(const GameWorldBase& world)
{
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld) || !BuildingProperties::IsUsual(bld))
            continue;
        const BldWorkDescription& workDesc = BLD_WORK_DESC[bld];
        for(unsigned i = 0; i < workDesc.inputs.size(); ++i)
        {
            const InputSlot& slot = workDesc.inputs[i];
            // Das eigene Saatgut einer Plantage: Jede Ware des Eingangs stellt das Gebäude selbst her
            const bool makesItself = std::all_of(slot.wares.begin(), slot.wares.end(), [&](const GoodType good) {
                return helpers::contains(products[bld].products, good) && !products[bld].IsOnlyReturned(good);
            });
            const bool managed = workDesc.useOneWareEach && !slot.surplusOnly && !slot.fertilizer && !slot.breeding
                                 && bld != BuildingType::Forester && !makesItself;
            managedInputs[bld].push_back(managed);
            for(const GoodType good : slot.wares)
            {
                if(good != GoodType::Nothing)
                    (managed ? managedTakers : unmanagedTakers)[good].emplace_back(bld, i);
            }
        }
    }
}

void DistributionData::FindPlants(const GameWorldBase& world)
{
    constexpr unsigned MAX_PLANTS = 64;
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        if(recipe.source.kind == civai::SourceKind::Plantable && !helpers::contains(plants, recipe.source.index)
           && plants.size() < MAX_PLANTS)
            plants.push_back(recipe.source.index);
    }
    const MapExtent size = world.GetSize();
    constexpr unsigned MAX_NODES_ALL_CHECKED = 65536;
    plantStride_ = static_cast<unsigned>(size.x) * size.y <= MAX_NODES_ALL_CHECKED ? 1u : 4u;
    plantFieldsX_ = (size.x + plantStride_ - 1u) / plantStride_;
    std::vector<std::vector<const MapResourceDesc*>> rules;
    for(const unsigned plant : plants)
        rules.push_back(nofCustomPlanter::GetGrowRules(world, plant));
    for(unsigned y = 0; y < size.y; y += plantStride_)
    {
        for(unsigned x = 0; x < size.x; x += plantStride_)
        {
            const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
            uint64_t growing = 0;
            for(unsigned i = 0; i < plants.size(); ++i)
            {
                if(nofCustomPlanter::GrowsNaturallyAt(world, pt, rules[i]))
                    growing |= uint64_t(1) << i;
            }
            plantsAt_.push_back(growing);
        }
    }
}

void DistributionData::FindCollectorsOfTrees(const GameWorldBase& world)
{
    const Content& content = world.GetTechTree().GetContent();
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    collectorsOfTree.assign(content.GetTreeSpecies().size(), {});
    for(const MapResourceDesc& rule : world.GetDescription().mapGen.resources)
    {
        const auto guest = rule.hosts.empty() ? std::nullopt : content.FindMapObject(rule.object);
        if(!guest)
            continue;
        for(const std::string& host : rule.hosts)
        {
            const auto species = content.FindTreeSpecies(host);
            if(!species)
                continue;
            for(const auto bld : helpers::enumRange<BuildingType>())
            {
                const LuaWork* work = isUnused(bld) ? nullptr : content.GetLuaWork(bld);
                if(!work)
                    continue;
                for(unsigned recipe = 0; recipe < work->collectObjects.size(); ++recipe)
                {
                    const auto entry = std::make_pair(bld, recipe);
                    if(work->collectObjects[recipe] == *guest && !helpers::contains(collectorsOfTree[*species], entry))
                        collectorsOfTree[*species].push_back(entry);
                }
            }
        }
    }
}

void DistributionData::FindReplacingTools(const GameWorldBase& world)
{
    const Content& content = world.GetTechTree().GetContent();
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    // Je Werkzeug die verschiedenen Werkzeugplätze, die es nehmen
    std::vector<std::vector<GoodType>> slots;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld))
            continue;
        for(const BuildingTools::Slot& slot : content.GetBuildingTools(bld).slots)
        {
            std::vector<GoodType> wares(slot.wares.begin(), slot.wares.end());
            std::sort(wares.begin(), wares.end());
            if(!helpers::contains(slots, wares))
                slots.push_back(std::move(wares));
        }
    }
    helpers::EnumArray<std::vector<unsigned>, GoodType> slotsOf;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        for(const GoodType good : slots[i])
            slotsOf[good].push_back(i);
    }
    const auto isNeededByJob = [&](const GoodType good) {
        return helpers::contains_if(helpers::enumRange<Job>(), [&](const Job job) {
            return !isCustomJob(job) && !content.IsRecruitedWithoutTool(job) && JOB_CONSTS[job].tool == good;
        });
    };
    for(const GoodType good : content.GetGoods())
    {
        if(good == GoodType::Nothing || !content.GetTool(good) || slotsOf[good].empty() || isNeededByJob(good))
            continue;
        const auto takesAll = [](const std::vector<unsigned>& taking, const std::vector<unsigned>& needed) {
            return std::includes(taking.begin(), taking.end(), needed.begin(), needed.end());
        };
        for(const GoodType other : content.GetGoods())
        {
            if(other != GoodType::Nothing && content.GetTool(other) && getToolQuality(other) >= getToolQuality(good)
               && takesAll(slotsOf[other], slotsOf[good]) && takesAll(consumersOf[other], consumersOf[good]))
                replacingTools[good].push_back(other);
        }
        std::sort(replacingTools[good].begin(), replacingTools[good].end());
    }
}

bool BuildingProducts::IsReturned(const unsigned group, const GoodType good) const
{
    return group < returned.size() && helpers::contains(returned[group], good);
}

bool BuildingProducts::IsUnlocked(const GamePlayer& player, const unsigned idx) const
{
    return isProductUnlocked(player, techs[idx]);
}

} // namespace civ

const civ::DistributionData& GameWorldBase::GetDistributionData() const
{
    // The game data does not change during the game: built once
    if(!distributionData_)
        distributionData_ = std::make_unique<civ::DistributionData>(*this);
    return *distributionData_;
}

namespace civ {

WareDistribution::WareDistribution() : inputs_(std::make_unique<InputDistribution>()) {}
WareDistribution::~WareDistribution() = default;
WareDistribution::WareDistribution(const WareDistribution& other)
    : usesForecast_(other.usesForecast_), settings_(other.settings_), orders_(other.orders_), values_(other.values_),
      numbers_(other.numbers_), states_(other.states_), unwanted_(other.unwanted_), planned_(other.planned_),
      worths_(other.worths_), inputs_(std::make_unique<InputDistribution>(*other.inputs_))
{}
WareDistribution& WareDistribution::operator=(const WareDistribution& other)
{
    if(this != &other)
        *this = WareDistribution(other);
    return *this;
}
WareDistribution::WareDistribution(WareDistribution&&) noexcept = default;
WareDistribution& WareDistribution::operator=(WareDistribution&&) noexcept = default;

void WareDistribution::SetSetting(const GoodType good, const WareSetting& setting)
{
    WareSetting& own = settings_[good];
    own = setting;
    own.manualValue = std::min(own.manualValue, DISTRIBUTION_SHOWN);
}

void WareDistribution::ChangeOrders(const GoodType good, const int change)
{
    const int result = std::clamp(static_cast<int>(orders_[good]) + change, 0, static_cast<int>(MAX_WARE_ORDERS));
    orders_[good] = static_cast<uint16_t>(result);
}

bool WareDistribution::OrderProcessed(const GoodType good)
{
    if(orders_[good] > 0)
        --orders_[good];
    return std::all_of(orders_.begin(), orders_.end(), [](const uint16_t orders) { return orders == 0; });
}

void WareDistribution::Update(const GameWorldBase& world, const unsigned playerId, const unsigned gf,
                              const bool planInputs)
{
    const GamePlayer& player = world.GetPlayer(playerId);
    const DistributionData& data = world.GetDistributionData();
    // On the heap: the forecast has a table per ware slot (too big for the stack)
    const auto forecastPtr = std::make_unique<EconomyForecast>(data.graph);
    EconomyForecast& forecast = *forecastPtr;
    const EconomySnapshot snapshot = takeEconomySnapshot(player);
    // What only the AI knows counts fully, as in its planner (Nutzer, 2026-11-21)
    EconomyForecast::Extra extra;
    for(const PlannedDemand& demand : planned_)
        extra.planned.push_back({demand.wares, static_cast<Amount>(demand.amount) * AMOUNT_UNIT, true});
    forecast.Compute(player, gf, snapshot, extra);
    worths_.Update(player, forecast, snapshot, gf);
    UpdateValues(world, playerId, forecast);
    if(planInputs)
        inputs_->Update(world, playerId, forecast, snapshot);
}

void WareDistribution::UpdateValues(const GameWorldBase& world, const unsigned playerId,
                                    const EconomyForecast& forecast)
{
    const GamePlayer& player = world.GetPlayer(playerId);
    const DistributionData& data = world.GetDistributionData();
    // Made by a finished building of the player: jedes Produkt, dessen Technologie erforscht ist (E5, Nutzer
    // 2026-12-22: Saatgut, Setzlinge und Knochen galten als „kein Gebäude“, obwohl sie hergestellt werden)
    helpers::EnumArray<bool, GoodType> made{};
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld) || player.GetBuildingRegister().GetBuildings(bld).empty())
            continue;
        const BuildingProducts& entry = data.products[bld];
        for(unsigned i = 0; i < entry.products.size(); ++i)
        {
            if(entry.IsUnlocked(player, i) && !entry.IsOnlyReturned(entry.products[i]))
                made[entry.products[i]] = true;
        }
    }
    // The number of a ware: its own, or the lower one of a group with it a consumer asks for exactly (what none of the
    // wares of the group has left is missing for each of them). Values: the number of the mode set. Surplus: always the
    // number of wares (in the forecast mode a building would stop for its own production, Nutzer 2026-11-21)
    const auto numberOf = [this](const ForecastStatus& status) {
        return usesForecast_ ? status.forecast : status.count;
    };
    // Surplus: the number of wares is above SURPLUS_FACTOR x consumption per minute, at least MIN_STOCK (the start
    // stock counts, Nutzer 2026-11-21)
    const auto isSurplus = [](const ForecastStatus& status) {
        return status.count > std::max<Amount>(static_cast<Amount>(MIN_STOCK) * AMOUNT_UNIT,
                                               SURPLUS_FACTOR * status.consumptionPerMinute);
    };
    helpers::EnumArray<Amount, GoodType> numbers{};
    helpers::EnumArray<bool, GoodType> surplus{};
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        const ForecastStatus& status = forecast.GetWare(good);
        numbers[good] = numberOf(status);
        // Werkzeuge (F-158, Nutzer 2026-12-23): Alle, die es ersetzen, zählen mit. Beispiel: 20 IronAxe, 0 CopperAxe:
        // CopperAxe ist Überschuss. 20 CopperAxe, 0 IronAxe: IronAxe wird weiter gemacht
        const std::vector<GoodType>& tools = data.replacingTools[good];
        surplus[good] = isSurplus(tools.size() > 1u ? forecast.GetGroup(tools) : status);
    }
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(wares.size() < 2u)
            continue;
        const ForecastStatus group = forecast.GetGroup(wares);
        for(const GoodType good : wares)
        {
            numbers[good] = std::min(numbers[good], numberOf(group));
        }
        // E7 (Nutzer 2026-12-22): Eine Gruppe hat ihre eigene Schwelle aus dem Verbrauch aller ihrer Waren. Beispiel:
        // Die Minen essen 5 Nahrung je Minute, fast nur Brot. 17 Fische sind mehr als die Schwelle 16 der Fische, aber
        // 19 Nahrung sind viel weniger als die Schwelle 50 der Nahrung: Fisch ist kein Überschuss
        if(!isSurplus(group))
        {
            for(const GoodType good : wares)
                surplus[good] = false;
        }
    }
    // Austauschbare Waren (Nutzer 2026-12-23): Nimmt jeder Abnehmer einer Ware auch andere Waren und hat von allen
    // zusammen genug, ist sie Überschuss, auch wenn von ihr selbst wenig oder nichts daliegt. Beispiel: 400 PineLog, 0
    // CherryLog, und jede Baustelle nimmt jedes Holz: CherryLog fehlt niemandem. Vorher galt CherryLog als gebraucht,
    // weil weniger als MIN_STOCK davon dalag, und die Holzfäller hörten nie auf. Umgekehrt ist eine Ware kein
    // Überschuss, solange ein Abnehmer zu wenig von dem hat, was er nimmt. Werkzeuge nicht: Eine Eisenaxt ist besser
    // als eine Kupferaxt, für sie zählen nur die mindestens gleich guten (replacingTools)
    std::vector<bool> hasEnough;
    for(const std::vector<GoodType>& wares : data.consumers)
        hasEnough.push_back(isSurplus(forecast.GetGroup(wares)));
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing || data.consumersOf[good].empty() || getActiveContent().GetTool(good))
            continue;
        const std::vector<unsigned>& consumers = data.consumersOf[good];
        surplus[good] = std::all_of(consumers.begin(), consumers.end(), [&](const unsigned i) { return hasEnough[i]; });
    }
    // Reichen die freien Wissenspunkte einer Art für alle Technologien, die der Spieler noch erforschen kann?
    const KnowledgePoints openKnowledge = getOpenKnowledge(world, playerId);
    const KnowledgePoints availableKnowledge = calcAvailableKnowledge(player);
    const auto isKnowledgeCovered = [&](const KnowledgePoints& points) {
        for(const auto type : helpers::enumRange<KnowledgeType>())
        {
            if(points[type] > 0 && availableKnowledge[type] < openKnowledge[type])
                return false;
        }
        return true;
    };
    std::vector<GoodType> valued;
    for(const auto good : helpers::enumRange<GoodType>())
    {
        values_[good] = 0;
        numbers_[good] = numbers[good];
        if(good == GoodType::Nothing || !isInDistribution(good))
        {
            states_[good] = WareDistState::NoBuilding;
            // Wissensmedien (F-152, Nutzer 2026-12-23): Überschuss, wenn ihre Punkte für keine Technologie mehr fehlen
            unwanted_[good] = good != GoodType::Nothing && isKnowledgeCovered(getActiveContent().GetKnowledgeOf(good));
            continue;
        }
        const WareSetting& setting = settings_[good];
        unwanted_[good] = setting.autoPause ? surplus[good] : setting.paused;
        if(!made[good])
            states_[good] = WareDistState::NoBuilding;
        else if(unwanted_[good])
            states_[good] = setting.autoPause ? WareDistState::Surplus : WareDistState::Paused;
        else
        {
            states_[good] = WareDistState::Valued;
            valued.push_back(good);
        }
    }
    if(valued.empty())
        return;
    // The lowest number (largest shortage) gets the highest value, the highest number 0. Values set by the player stay
    Amount lowest = numbers[valued.front()], highest = lowest;
    for(const GoodType good : valued)
    {
        lowest = std::min(lowest, numbers[good]);
        highest = std::max(highest, numbers[good]);
    }
    for(const GoodType good : valued)
    {
        const WareSetting& setting = settings_[good];
        if(!setting.autoValue)
            values_[good] = static_cast<uint32_t>(setting.manualValue) * (DISTRIBUTION_SCALE / DISTRIBUTION_SHOWN);
        else if(highest == lowest)
            values_[good] = DISTRIBUTION_SCALE;
        else
        {
            values_[good] = static_cast<uint32_t>(static_cast<Amount>(DISTRIBUTION_SCALE) * (highest - numbers[good])
                                                  / (highest - lowest));
        }
    }
}

void WareDistribution::Serialize(SerializedGameData& sgd) const
{
    sgd.PushBool(usesForecast_);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const WareSetting& setting = settings_[good];
        sgd.PushBool(setting.autoValue);
        sgd.PushUnsignedShort(setting.manualValue);
        sgd.PushBool(setting.autoPause);
        sgd.PushBool(setting.paused);
        sgd.PushUnsignedShort(orders_[good]);
        sgd.PushUnsignedInt(values_[good]);
        sgd.PushSignedInt(static_cast<int32_t>(std::clamp<Amount>(numbers_[good], INT32_MIN, INT32_MAX)));
        helpers::pushEnum<uint8_t>(sgd, states_[good]);
        sgd.PushBool(unwanted_[good]);
    }
    sgd.PushUnsignedInt(static_cast<uint32_t>(planned_.size()));
    for(const PlannedDemand& demand : planned_)
    {
        sgd.PushVarSize(static_cast<unsigned>(demand.wares.size()));
        for(const GoodType good : demand.wares)
            helpers::pushEnum<uint16_t>(sgd, good);
        sgd.PushUnsignedShort(demand.amount);
    }
    worths_.Serialize(sgd);
    inputs_->Serialize(sgd);
}

void WareDistribution::Deserialize(SerializedGameData& sgd)
{
    usesForecast_ = sgd.PopBool();
    for(const auto good : helpers::enumRange<GoodType>())
    {
        WareSetting& setting = settings_[good];
        setting.autoValue = sgd.PopBool();
        setting.manualValue = std::min(sgd.PopUnsignedShort(), DISTRIBUTION_SHOWN);
        setting.autoPause = sgd.PopBool();
        setting.paused = sgd.PopBool();
        orders_[good] = sgd.PopUnsignedShort();
        values_[good] = sgd.PopUnsignedInt();
        numbers_[good] = sgd.PopSignedInt();
        states_[good] = helpers::popEnum<WareDistState>(sgd);
        unwanted_[good] = sgd.PopBool();
    }
    planned_.resize(sgd.PopUnsignedInt());
    for(PlannedDemand& demand : planned_)
    {
        demand.wares.resize(sgd.PopVarSize());
        for(GoodType& good : demand.wares)
            good = helpers::popEnum<GoodType>(sgd);
        demand.amount = sgd.PopUnsignedShort();
    }
    worths_.Deserialize(sgd);
    inputs_->Deserialize(sgd);
}

bool isInDistribution(const GoodType good)
{
    return good != GoodType::Nothing && !helpers::contains(getActiveContent().GetKnowledgeMedia(), good);
}

bool isDistributionActive(const GameWorldBase& world)
{
    return isEnabled(world);
}

const BuildingProducts& getBuildingProducts(const GameWorldBase& world, const BuildingType bld)
{
    return world.GetDistributionData().products[bld];
}

bool isPausedByDistribution(const GameWorldBase& world, const nobUsual& building)
{
    if(!isDistributionActive(world))
        return false;
    // Eine Werft, die Schiffe baut, stellt keine Boote her: Überschuss an Booten hält sie nicht an
    if(building.GetBuildingType() == BuildingType::Shipyard
       && static_cast<const nobShipYard&>(building).GetMode() == nobShipYard::Mode::Ships)
        return false;
    // Ein Gebäude mit einem Eingang „nur Überschuss“ (surplusOnly, z. B. der Composter) verwertet Überschuss: Es wird
    // nie angehalten, auch wenn sein Produkt nicht gebraucht wird. Es arbeitet ohnehin nur, wenn Überschuss da ist
    for(const InputSlot& slot : BLD_WORK_DESC[building.GetBuildingType()].inputs)
    {
        if(slot.surplusOnly)
            return false;
    }
    // Holzfäller und Förster des Originals: Es zählt, ob es eine Baumart gibt, die gefällt oder gepflanzt werden soll
    const Content& content = getActiveContent();
    const BuildingType bld = building.GetBuildingType();
    if((bld == BuildingType::Woodcutter || bld == BuildingType::Forester) && !content.GetLuaWork(bld))
    {
        const std::vector<InputSlot>& inputs = BLD_WORK_DESC[bld].inputs;
        for(unsigned species = 0; species < content.GetTreeSpecies().size(); ++species)
        {
            const TreeSpecies& tree = content.GetTreeSpecies()[species];
            // Ein Förster ohne Eingänge pflanzt wie im Original eine zufällige Art, mit Setzlingen nur diese Arten
            const bool possible = bld == BuildingType::Woodcutter ?
                                    tree.fellable :
                                    inputs.empty() || helpers::contains_if(inputs, [&](const InputSlot& slot) {
                                        return helpers::contains(slot.wares, tree.sapling);
                                    });
            // Setzlinge von Obstbäumen: nur, wenn dieser Förster sie pflanzen soll (isSaplingWantedBy)
            if(possible
               && (bld == BuildingType::Woodcutter || tree.fellable ?
                     isTreeWanted(world, building.GetPlayer(), species) :
                     isSaplingWantedBy(world, building, tree.sapling)))
                return false;
        }
        return !content.GetTreeSpecies().empty();
    }
    // Mine und Plantage mit mehreren Erzen oder Pflanzen: Es zählen nur die Gruppen, die an diesem Platz möglich sind.
    // Ist keine möglich (Mine erschöpft), hält sie nicht an, dann meldet der Arbeiter es
    const LuaWork* work = content.GetLuaWork(bld);
    if(work && work->HasSeveralSources())
    {
        bool possible = false;
        for(unsigned recipe = 0; recipe < building.GetNumRecipes(); ++recipe)
        {
            if(isRecipeWanted(world, building, recipe))
                return false;
            possible |= building.HasSourceForRecipe(recipe);
        }
        return possible;
    }
    // Jäger des Originals: Es zählt, ob es eine Tierart gibt, von der etwas gebraucht wird
    if(bld == BuildingType::Hunter && !work)
    {
        for(unsigned kind = 0; kind < content.GetAnimalKinds().size(); ++kind)
        {
            if(content.GetAnimalKinds()[kind].huntable && isAnimalWanted(world, building.GetPlayer(), kind))
                return false;
        }
        return true;
    }
    const BuildingProducts& products = getBuildingProducts(world, bld);
    if(products.products.empty())
        return false;
    const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
    const WareDistribution& distribution = owner.GetWareDistribution();
    // Jedes Produkt, das noch gebraucht wird, hält es am Laufen: Alle müssen Überschuss sein (Nutzer 2026-11-21). Eine
    // Ware, die nur zurückkommt, zählt nicht: Die Kitchen gibt den WoodenBucket des Wassers zurück, stellt aber keinen
    // neuen her (F-131, Nutzer 2026-12-22)
    for(unsigned i = 0; i < products.products.size(); ++i)
    {
        const GoodType good = products.products[i];
        if(products.IsUnlocked(owner, i) && !products.IsOnlyReturned(good)
           && (!distribution.IsUnwanted(good) || distribution.GetOrders(good) > 0))
            return false;
    }
    return true;
}

namespace {
    std::vector<std::pair<nobUsual*, bool>> getPauseStates(const GameWorld& world, const unsigned playerId)
    {
        std::vector<std::pair<nobUsual*, bool>> result;
        const BuildingRegister& buildings = world.GetPlayer(playerId).GetBuildingRegister();
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld))
                continue;
            for(nobUsual* building : buildings.GetBuildings(bld))
                result.emplace_back(building, building->IsProductionStopped());
        }
        return result;
    }

    void notifyChanged(const std::vector<std::pair<nobUsual*, bool>>& before)
    {
        for(const auto& [building, wasStopped] : before)
        {
            nofBuildingWorker* worker = building->GetWorkerToNotify();
            if(!worker || building->IsProductionStopped() == wasStopped)
                continue;
            if(wasStopped)
                worker->GotWareOrProductionAllowed();
            else
                worker->ProductionStopped();
        }
    }
} // namespace

void updateDistribution(GameWorld& world, const unsigned playerId, const bool planInputs)
{
    // Beim ersten Mal: die Bauplätze zählen (Warenwerte), danach alle PLACES_INTERVAL GFs (runDistributions)
    if(!world.GetPlayer(playerId).GetWareDistribution().GetWorths().ArePlacesCounted())
        countPlaces(world);
    const auto before = getPauseStates(world, playerId);
    world.GetPlayer(playerId).GetWareDistribution().Update(world, playerId, world.GetEvMgr().GetCurrentGF(),
                                                           planInputs);
    notifyChanged(before);
}

void recordStoppedBuildings(GameWorld& world, const unsigned playerId, const unsigned gf)
{
    // The state now counts for the interval since the last computation (exact to DISTRIBUTION_INTERVAL GFs), a building
    // finished in it only from its finish
    GamePlayer& player = world.GetPlayer(playerId);
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        unsigned stopped = 0;
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
        {
            if(!building->IsProductionStopped())
                continue;
            const unsigned age = gf > building->GetFinishedGF() ? gf - building->GetFinishedGF() : 0u;
            stopped += std::min(DISTRIBUTION_INTERVAL, age);
        }
        player.CountStoppedBy(bld, stopped);
    }
}

void runDistributions(GameWorld& world, const unsigned gf)
{
    if(!isDistributionActive(world))
        return;
    if(gf % PLACES_INTERVAL == 0)
        countPlaces(world);
    const unsigned numPlayers = world.GetNumPlayers();
    for(unsigned i = 0; i < numPlayers; ++i)
    {
        if(world.GetPlayer(i).isUsed() && gf % DISTRIBUTION_INTERVAL == i * DISTRIBUTION_INTERVAL / numPlayers)
        {
            // The stopped buildings of the interval before, then the new values (they may stop or wake buildings)
            recordStoppedBuildings(world, i, gf);
            // Die Inputverteilung rechnet jedes 3. Mal neu und verteilt jedes Mal die Waren der Lager
            constexpr unsigned PLAN_EVERY = INPUT_PLAN_INTERVAL / DISTRIBUTION_INTERVAL;
            InputDistribution& inputs = world.GetPlayer(i).GetWareDistribution().GetInputs();
            const bool planInputs = !inputs.IsActive() || gf / DISTRIBUTION_INTERVAL % PLAN_EVERY == i % PLAN_EVERY;
            updateDistribution(world, i, planInputs);
            inputs.Deliver(world, i);
        }
    }
}

void wakeBuildingsFor(GameWorld& world, const unsigned playerId, const GoodType good)
{
    const BuildingRegister& buildings = world.GetPlayer(playerId).GetBuildingRegister();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld) || !helpers::contains(getBuildingProducts(world, bld).products, good))
            continue;
        for(nobUsual* building : buildings.GetBuildings(bld))
        {
            if(building->GetWorkerToNotify() && !building->IsProductionStopped())
                building->GetWorkerToNotify()->GotWareOrProductionAllowed();
        }
    }
}

namespace {
    void orderProcessed(GameWorld& world, const unsigned playerId, const GoodType good)
    {
        if(world.GetPlayer(playerId).GetWareDistribution().OrderProcessed(good))
        {
            world.GetPlayer(playerId).SendPostMessage(std::make_unique<PostMsg>(
              world.GetEvMgr().GetCurrentGF(), _("Completed the ordered amount of wares."), PostCategory::Economy));
        }
    }
} // namespace

void processOrders(GameWorld& world, const unsigned playerId, const GoodType good, const unsigned numMade)
{
    if(!isDistributionActive(world))
        return;
    const WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    for(unsigned i = 0; i < numMade && distribution.GetOrders(good) > 0; ++i)
        orderProcessed(world, playerId, good);
}

void startedWorkStep(GameWorld& world, const nobUsual& building)
{
    if(!isDistributionActive(world))
        return;
    const BuildingProducts& products = getBuildingProducts(world, building.GetBuildingType());
    // Several products or recipes: the orders are processed when the product is chosen (chooseProduct,
    // nofBuildingWorker::ChooseRecipe)
    const Products* desc = getActiveContent().GetProducts(building.GetBuildingType());
    if(products.products.size() != 1u || (desc && !desc->recipes.empty()))
        return;
    const GoodType good = products.products.front();
    processOrders(world, building.GetPlayer(), good, building.GetNumMadeInStep(good));
}

GoodType chooseProduct(GameWorld& world, const unsigned playerId, const std::vector<GoodType>& products,
                       const unsigned objId, const std::function<unsigned(GoodType)>& numMadeOf)
{
    RTTR_Assert(!products.empty());
    WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    // Weights for the building: its highest value 1000 (100 %), its lowest 0 (0 %). All equal: equal weights.
    // `minWeight` 1: ordered products, each one possible
    const auto pick = [&](const std::vector<GoodType>& candidates, const uint32_t minWeight) {
        uint32_t lowest = DISTRIBUTION_SCALE, highest = 0;
        for(const GoodType good : candidates)
        {
            lowest = std::min(lowest, distribution.GetValue(good));
            highest = std::max(highest, distribution.GetValue(good));
        }
        std::vector<uint32_t> weights;
        uint32_t total = 0;
        for(const GoodType good : candidates)
        {
            uint32_t weight = 1;
            if(highest > lowest)
            {
                weight =
                  std::max(minWeight, static_cast<uint32_t>(static_cast<uint64_t>(distribution.GetValue(good) - lowest)
                                                            * 1000u / (highest - lowest)));
            }
            weights.push_back(weight);
            total += weight;
        }
        if(total == 0)
            return candidates.front();
        uint32_t value = static_cast<uint32_t>(RANDOM.Rand(RANDOM_CONTEXT2(objId), static_cast<int>(total)));
        for(unsigned i = 0; i < candidates.size(); ++i)
        {
            if(value < weights[i])
                return candidates[i];
            value -= weights[i];
        }
        return candidates.back();
    };
    // Orders first (shared by all buildings: whoever makes it first fulfills it). A step that only saves for the ware
    // leaves the order open
    std::vector<GoodType> candidates;
    for(const GoodType good : products)
    {
        if(distribution.GetOrders(good) > 0)
            candidates.push_back(good);
    }
    if(!candidates.empty())
    {
        const GoodType good = pick(candidates, 1u);
        processOrders(world, playerId, good, numMadeOf(good));
        return good;
    }
    // The wanted ones. None (they became surplus since the step began): all, equally
    for(const GoodType good : products)
    {
        if(!distribution.IsUnwanted(good))
            candidates.push_back(good);
    }
    if(candidates.empty())
        return products[RANDOM.Rand(RANDOM_CONTEXT2(objId), static_cast<int>(products.size()))];
    return pick(candidates, 0u);
}

} // namespace civ

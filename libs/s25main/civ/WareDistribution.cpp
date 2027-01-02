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
#include "Ware.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobShipYard.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Herds.h"
#include "civ/InputDistribution.h"
#include "civ/Knowledge.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/SourcesAtPlace.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "mygettext/mygettext.h"
#include "postSystem/PostMsg.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <memory>
#include <numeric>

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
    {
        products[recipe.building].onlyReturned = recipe.returned;
        products[recipe.building].onlySideProducts = recipe.sideProducts;
        switch(recipe.source.kind)
        {
            case civai::SourceKind::None:
            case civai::SourceKind::Ore:
            case civai::SourceKind::Water:
            case civai::SourceKind::Breeders: break;
            default: worksOutside[recipe.building] = true; break;
        }
    }
    FindOwnSeeds();
    FindReturnedKinds(world);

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
    for(const std::vector<GoodType>& wares : techTree.GetContent().GetFuelKinds())
        addConsumer(wares);
    // Haushalte (T18 „Wohnhäuser“)
    if(usesPopulation(world))
    {
        for(const Need& need : techTree.GetContent().GetNeeds())
            addConsumer(need.wares);
    }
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
    FindGroups(world);
    FindOtherUses(world);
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
    FindCollectorsOfTrees(world);
    FindManagedInputs(world);
    FindPlants(world);
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!isUnused(bld))
            usefulGear[bld] = calcUsefulGear(techTree.GetContent(), bld, products[bld]);
    }
}

void DistributionData::FindOtherUses(const GameWorldBase& world)
{
    const auto addUse = [this](const auto& wares) {
        for(const GoodType good : wares)
            isUsedOutsideInputs[good] = true;
    };
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld))
            continue;
        for(const CostEntry& entry : BUILDING_COSTS[bld])
            addUse(entry.wares);
    }
    const TechTree& techTree = world.GetTechTree();
    for(const std::vector<GoodType>& wares : techTree.GetContent().GetRecruitmentWares())
        addUse(wares);
    for(const std::vector<GoodType>& wares : techTree.GetContent().GetFuelKinds())
        addUse(wares);
    if(usesPopulation(world))
    {
        for(const Need& need : techTree.GetContent().GetNeeds())
            addUse(need.wares);
    }
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        for(const TechCost& cost : techTree.get(tech).cost)
            addUse(cost.wares);
    }
    isUsedOutsideInputs[GoodType::Nothing] = false;
}

void DistributionData::FindOwnSeeds()
{
    helpers::EnumArray<std::vector<GoodType>, BuildingType> alsoOtherwise;
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        BuildingProducts& entry = products[recipe.building];
        entry.ownSeeds.resize(std::max<std::size_t>(entry.ownSeeds.size(), recipe.group + 1u));
        const auto addProduct = [&](const GoodType good) {
            // Recipe::inputs enthält weder Zuchttiere noch Dünger noch Eingänge „nur Überschuss“
            const bool isInput = helpers::contains_if(
              recipe.inputs, [&](const civai::RecipeInput& input) { return helpers::contains(input.wares, good); });
            std::vector<GoodType>& list = isInput ? entry.ownSeeds[recipe.group] : alsoOtherwise[recipe.building];
            if(!helpers::contains(recipe.returned, good) && !helpers::contains(list, good))
                list.push_back(good);
        };
        for(const GoodType good : recipe.outputs)
            addProduct(good);
        for(const GoodType good : recipe.byproducts)
            addProduct(good);
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const std::vector<GoodType>& seeds : products[bld].ownSeeds)
        {
            for(const GoodType good : seeds)
            {
                if(!helpers::contains(alsoOtherwise[bld], good) && !products[bld].IsOnlyOwnSeed(good))
                    products[bld].onlyOwnSeeds.push_back(good);
            }
        }
    }
}

void DistributionData::FindReturnedKinds(const GameWorldBase& world)
{
    // `made` wird mit `good` gemacht: Die Waren des Eingangs, der good nimmt, tun dort dasselbe
    const auto add = [this](const GoodType good, const GoodType made) {
        for(const unsigned idx : graph.GetProducers(made))
        {
            const civai::Recipe& producer = graph.GetRecipes()[idx];
            if(!helpers::contains(producer.outputs, made))
                continue;
            for(const civai::RecipeInput& input : producer.inputs)
            {
                if(!helpers::contains(input.wares, good))
                    continue;
                for(const GoodType kind : input.wares)
                {
                    const auto entry = std::make_pair(producer.building, kind);
                    if(!helpers::contains(returnedKinds[good], entry))
                        returnedKinds[good].push_back(entry);
                }
            }
        }
    };
    for(const civai::Recipe& recipe : graph.GetRecipes())
    {
        for(const GoodType good : recipe.returned)
        {
            for(const GoodType input : recipe.inputWares)
                add(good, input);
        }
    }
    if(!usesPopulation(world))
        return;
    for(const Need& need : world.GetTechTree().GetContent().GetNeeds())
    {
        if(need.returns == GoodType::Nothing)
            continue;
        for(const GoodType good : need.wares)
            add(need.returns, good);
    }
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

bool BuildingProducts::IsReturned(const unsigned group, const GoodType good) const
{
    return group < returned.size() && helpers::contains(returned[group], good);
}

const std::vector<GoodType>& BuildingProducts::GetOwnSeeds(const unsigned group) const
{
    static const std::vector<GoodType> none;
    return group < ownSeeds.size() ? ownSeeds[group] : none;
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

namespace {
    /// Sind das die Waffen der Rekrutierung (rttr:SetRecruitment)? Beer und Schilde sind es nicht
    bool isWeaponEntry(const std::vector<GoodType>& wares)
    {
        const Content& content = getActiveContent();
        return helpers::contains(content.GetRecruitmentWares(), wares)
               && helpers::contains_if(wares, [&content](const GoodType good) {
                      return good == GoodType::Sword || helpers::contains(content.GetTags(good), "Weapon");
                  });
    }

    uint16_t limitScarcity(const unsigned scarcity)
    {
        return static_cast<uint16_t>(std::clamp(scarcity, MIN_SCARCITY, MAX_SCARCITY));
    }
} // namespace

unsigned getScarcityStep(const unsigned scarcity)
{
    // Nach dem Verhältnis, nicht nach dem Abstand: 1450 liegt näher an 1600 als an 1250
    unsigned step = 0;
    while(step + 1u < SCARCITY_STEPS.size()
          && scarcity * scarcity >= static_cast<unsigned>(SCARCITY_STEPS[step]) * SCARCITY_STEPS[step + 1u])
        ++step;
    return step;
}

std::string findGroupTag(const std::vector<GoodType>& wares)
{
    if(wares.empty())
        return "";
    const Content& content = getActiveContent();
    std::string best;
    std::size_t numBest = 0;
    for(const std::string& tag : content.GetTags(wares.front()))
    {
        if(!std::all_of(wares.begin(), wares.end(),
                        [&](const GoodType good) { return helpers::contains(content.GetTags(good), tag); }))
            continue;
        const std::size_t num = content.FindWares({tag}).size();
        if(best.empty() || num < numBest)
        {
            best = tag;
            numBest = num;
        }
    }
    return best;
}

void DistributionData::FindGroups(const GameWorldBase& world)
{
    std::vector<std::vector<GoodType>> sets = consumers;
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isUnused(bld))
            continue;
        for(const BuildingTools::Slot& slot : getActiveContent().GetBuildingTools(bld).slots)
        {
            std::vector<GoodType> wares(slot.wares.begin(), slot.wares.end());
            helpers::erase(wares, GoodType::Nothing);
            std::sort(wares.begin(), wares.end());
            wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
            sets.push_back(std::move(wares));
        }
    }
    for(const std::vector<GoodType>& wares : sets)
    {
        if(wares.size() < 2u || groupOf_.count(wares))
            continue;
        const std::string tag = findGroupTag(wares);
        // Mit demselben Tag dieselbe Gruppe, auch wenn einer nicht alle ihre Waren nimmt
        auto it = groups.end();
        if(!tag.empty())
            it = helpers::find_if(groups, [&tag](const WareGroup& group) { return group.tag == tag; });
        if(it == groups.end())
            it = groups.insert(groups.end(), WareGroup{tag, {}});
        for(const GoodType good : wares)
        {
            const auto pos = std::lower_bound(it->wares.begin(), it->wares.end(), good);
            if(pos == it->wares.end() || *pos != good)
                it->wares.insert(pos, good);
        }
        groupOf_[wares] = static_cast<unsigned>(it - groups.begin());
    }
}

std::optional<unsigned> DistributionData::FindGroup(const std::vector<GoodType>& wares) const
{
    if(wares.size() < 2u)
        return std::nullopt;
    const auto known = groupOf_.find(wares);
    if(known != groupOf_.end())
        return known->second;
    const std::string tag = findGroupTag(wares);
    const auto it = helpers::find_if(
      groups, [&](const WareGroup& group) { return tag.empty() ? group.wares == wares : group.tag == tag; });
    std::optional<unsigned> result;
    if(it != groups.end())
        result = static_cast<unsigned>(it - groups.begin());
    groupOf_[wares] = result;
    return result;
}

std::vector<ForecastStatus> getGroupStatuses(const DistributionData& data, const EconomyForecast& forecast)
{
    std::vector<std::vector<std::vector<GoodType>>> askedFor(data.groups.size());
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(const std::optional<unsigned> group = data.FindGroup(wares))
            askedFor[*group].push_back(wares);
    }
    std::vector<ForecastStatus> result;
    for(unsigned i = 0; i < data.groups.size(); ++i)
        result.push_back(forecast.GetGroup(data.groups[i].wares, askedFor[i]));
    return result;
}

unsigned WareDistribution::GetGroupScarcity(const DistributionData& data, const unsigned group) const
{
    // Legt der Spieler den Bedarf ihrer Waren selbst fest, gilt das auch für die Gruppe
    unsigned highest = MIN_SCARCITY;
    for(const GoodType good : data.groups[group].wares)
        highest = std::max(highest, GetScarcity(good));
    return std::min(highest, worths_.GetGroupScarcity(group));
}

WareDistribution::WareDistribution() : inputs_(std::make_unique<InputDistribution>()) {}
WareDistribution::~WareDistribution() = default;
WareDistribution::WareDistribution(const WareDistribution& other)
    : settings_(other.settings_), orders_(other.orders_), numbers_(other.numbers_), groupNumbers_(other.groupNumbers_),
      numUpdates_(other.numUpdates_), states_(other.states_), unwanted_(other.unwanted_), planned_(other.planned_),
      openKnowledge_(other.openKnowledge_), worths_(other.worths_),
      inputs_(std::make_unique<InputDistribution>(*other.inputs_))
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
    own.manualScarcity = limitScarcity(own.manualScarcity);
}

namespace {
    /// So lange dauert es höchstens, bis eine Ware nach dem Beginn ihres Arbeitsschritts an der Fahne liegt (3 Minuten)
    constexpr unsigned IN_WORK_GFS = 3600;
} // namespace

void WareDistribution::ChangeOrders(const GoodType good, const int change)
{
    const int result = std::clamp(static_cast<int>(orders_[good]) + change, 0, static_cast<int>(MAX_WARE_ORDERS));
    orders_[good] = static_cast<uint16_t>(result);
    ordersForSoldiers_[good] = std::min(ordersForSoldiers_[good], orders_[good]);
}

void WareDistribution::ChangeSoldierOrders(const int change)
{
    soldierOrders_ = static_cast<uint16_t>(
      std::clamp(static_cast<int>(soldierOrders_) + change, 0, static_cast<int>(MAX_WARE_ORDERS)));
}

bool WareDistribution::SoldiersRecruited(const unsigned num)
{
    if(soldierOrders_ == 0)
        return false;
    soldierOrders_ = static_cast<uint16_t>(soldierOrders_ - std::min<unsigned>(soldierOrders_, num));
    return soldierOrders_ == 0;
}

std::vector<GoodType> WareDistribution::OrderForSoldiers(const GamePlayer& player, const unsigned gf)
{
    std::vector<GoodType> result;
    helpers::erase_if(inWork_, [gf](const auto& entry) { return entry.second + IN_WORK_GFS < gf; });
    if(soldierOrders_ == 0)
        inWork_.clear();
    if(soldierOrders_ == 0
       && std::all_of(ordersForSoldiers_.begin(), ordersForSoldiers_.end(), [](const uint16_t n) { return n == 0; }))
        return result;
    // Was da ist, unterwegs ist oder schon bestellt
    helpers::EnumArray<int, GoodType> available{};
    for(const nobBaseWarehouse* warehouse : player.GetBuildingRegister().GetStorehouses())
    {
        for(const std::vector<GoodType>& wares : getActiveContent().GetRecruitmentWares())
        {
            for(const GoodType good : wares)
                available[good] += static_cast<int>(warehouse->GetNumRealWares(good));
        }
    }
    for(const Ware* ware : player.GetWares())
    {
        if(!ware->GetGoal() || dynamic_cast<const nobBaseWarehouse*>(ware->GetGoal()))
            ++available[ConvertShields(ware->type)];
    }
    for(const auto& entry : inWork_)
        ++available[entry.first];
    for(const std::vector<GoodType>& wares : getActiveContent().GetRecruitmentWares())
    {
        int missing = soldierOrders_;
        for(const GoodType good : wares)
            missing -= available[good] + orders_[good];
        for(const GoodType good : wares)
        {
            // Zu viel mitbestellt, weil der Spieler weniger Soldaten will oder andere Waffen ins Lager kamen
            const int back = std::clamp(-missing, 0, static_cast<int>(ordersForSoldiers_[good]));
            orders_[good] = static_cast<uint16_t>(orders_[good] - back);
            ordersForSoldiers_[good] = static_cast<uint16_t>(ordersForSoldiers_[good] - back);
            missing += back;
        }
        if(missing <= 0)
            continue;
        // Zuerst eine Ware, die ein Gebäude hier herstellen kann, dann eine, für die der Spieler eins bauen darf
        const auto getRank = [&](const GoodType good) {
            const bool canMake =
              states_[good] != WareDistState::NoBuilding && states_[good] != WareDistState::NotPossible;
            return std::make_pair(canMake ? 0 : (worths_.IsObtainable(good) ? 1 : 2), worths_.GetWorth(good));
        };
        const auto best = std::min_element(wares.begin(), wares.end(), [&](const GoodType lhs, const GoodType rhs) {
            return getRank(lhs) < getRank(rhs);
        });
        if(best == wares.end())
            continue;
        const auto more = static_cast<uint16_t>(
          std::min(missing, static_cast<int>(MAX_WARE_ORDERS) - static_cast<int>(orders_[*best])));
        orders_[*best] = static_cast<uint16_t>(orders_[*best] + more);
        ordersForSoldiers_[*best] = static_cast<uint16_t>(ordersForSoldiers_[*best] + more);
        if(more > 0)
            result.push_back(*best);
    }
    return result;
}

bool WareDistribution::OrderProcessed(const GoodType good, const unsigned gf)
{
    if(orders_[good] > 0)
        --orders_[good];
    ordersForSoldiers_[good] = std::min(ordersForSoldiers_[good], orders_[good]);
    if(soldierOrders_ > 0)
        inWork_.emplace_back(good, gf);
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
    forecast.Compute(player, gf, snapshot, getForecastExtra(player));
    worths_.Update(player, forecast, snapshot, gf);
    UpdateValues(world, playerId, forecast);
    if(planInputs)
        inputs_->Update(world, playerId, forecast, snapshot);
    OrderForSoldiers(player, gf);
}

void WareDistribution::UpdateValues(const GameWorldBase& world, const unsigned playerId,
                                    const EconomyForecast& forecast)
{
    ++numUpdates_;
    const GamePlayer& player = world.GetPlayer(playerId);
    const DistributionData& data = world.GetDistributionData();
    // Was die fertigen Gebäude herstellen könnten (jedes Produkt, dessen Technologie erforscht ist, E5, Nutzer
    // 2026-12-22), und was sie davon an ihren Plätzen wirklich können (F-203, Nutzer 2026-12-24)
    helpers::EnumArray<bool, GoodType> hasBuilding{}, isPossible{};
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld) || player.GetBuildingRegister().GetBuildings(bld).empty())
            continue;
        const BuildingProducts& entry = data.products[bld];
        for(unsigned i = 0; i < entry.products.size(); ++i)
        {
            if(entry.IsUnlocked(player, i) && !entry.IsOnlyReturned(entry.products[i]))
                hasBuilding[entry.products[i]] = true;
        }
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
            forEachPossibleProduct(world, *building, [&](const GoodType good) { isPossible[good] = true; });
    }
    // Die Warenzahl: die eigene, oder die niedrigere einer Gruppe mit ihr, die ein Abnehmer genau so anfragt (was keine
    // Ware der Gruppe hat, fehlt jeder von ihnen)
    // Surplus: the number of wares is above SURPLUS_FACTOR x consumption per minute, at least MIN_STOCK (the start
    // stock counts, Nutzer 2026-11-21). Und sie reicht für alles, was angefragt und geplant ist: Sonst hielte ein
    // Gebäude an, obwohl das Fenster „Ware distribution“ seine Ware als fehlend zeigt. Beispiel (Testpartie
    // 2026-12-31): Für 60 freie Soldatenplätze fehlt Beer, 17 liegen da. Die Brewery stand 2 Stunden, weil 17 mehr als
    // 16 ist
    const auto isSurplus = [](const ForecastStatus& status) {
        return status.free >= 0
               && status.count > std::max<Amount>(static_cast<Amount>(MIN_STOCK) * AMOUNT_UNIT,
                                                  SURPLUS_FACTOR * status.consumptionPerMinute);
    };
    // Waffen haben keinen Vorrat (F-293, Nutzer 2027-01-01): Es reicht 1 Waffe je freiem Soldatenplatz und bestelltem
    // Soldaten (getForecastExtra). Beispiel: 5 freie Plätze, 2 BoneSpear und 3 BronzeSword im Lager: Es entsteht keine
    // Waffe mehr. Bis dahin kamen 16 Stück dazu, die niemand brauchte
    const auto hasEnoughOf = [&isSurplus](const std::vector<GoodType>& wares, const ForecastStatus& status) {
        return isWeaponEntry(wares) ? status.free >= 0 : isSurplus(status);
    };
    helpers::EnumArray<Amount, GoodType> numbers{};
    helpers::EnumArray<bool, GoodType> surplus{};
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        const ForecastStatus& status = forecast.GetWare(good);
        numbers[good] = status.count;
        surplus[good] = isSurplus(status);
    }
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(wares.size() < 2u)
            continue;
        const ForecastStatus group = forecast.GetGroup(wares);
        for(const GoodType good : wares)
        {
            numbers[good] = std::min(numbers[good], group.count);
        }
        // E7 (Nutzer 2026-12-22): Eine Gruppe hat ihre eigene Schwelle aus dem Verbrauch aller ihrer Waren. Beispiel:
        // Die Minen essen 5 Nahrung je Minute, fast nur Brot. 17 Fische sind mehr als die Schwelle 16 der Fische, aber
        // 19 Nahrung sind viel weniger als die Schwelle 50 der Nahrung: Fisch ist kein Überschuss
        if(!hasEnoughOf(wares, group))
        {
            for(const GoodType good : wares)
                surplus[good] = false;
        }
    }
    groupNumbers_.clear();
    for(const ForecastStatus& status : getGroupStatuses(data, forecast))
        groupNumbers_.push_back(status.count);
    // Austauschbare Waren (Nutzer 2026-12-23): Nimmt jeder Abnehmer einer Ware auch andere Waren und hat von allen
    // zusammen genug, ist sie Überschuss, auch wenn von ihr selbst wenig oder nichts daliegt. Beispiel: 400 PineLog, 0
    // CherryLog, und jede Baustelle nimmt jedes Holz: CherryLog fehlt niemandem. Vorher galt CherryLog als gebraucht,
    // weil weniger als MIN_STOCK davon dalag, und die Holzfäller hörten nie auf. Umgekehrt ist eine Ware kein
    // Überschuss, solange ein Abnehmer zu wenig von dem hat, was er nimmt. Werkzeuge haben keinen Vorrat (unten)
    std::vector<bool> hasEnough;
    for(const std::vector<GoodType>& wares : data.consumers)
        hasEnough.push_back(hasEnoughOf(wares, forecast.GetGroup(wares)));
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing || data.consumersOf[good].empty() || getActiveContent().IsEquipment(good))
            continue;
        const std::vector<unsigned>& consumers = data.consumersOf[good];
        // Haushalte nehmen andere Waren nur, soweit deren Plätze reichen (T94)
        surplus[good] = std::all_of(consumers.begin(), consumers.end(), [&](const unsigned i) { return hasEnough[i]; })
                        && forecast.DoHouseholdsHaveEnough(good);
    }
    // Wissensmedien (F-152, Nutzer 2026-12-23): Überschuss, wenn ihre Punkte für keine Technologie mehr fehlen, die der
    // Spieler noch erforschen kann
    const KnowledgePoints openKnowledge = getOpenKnowledge(world, playerId);
    const KnowledgePoints availableKnowledge = calcAvailableKnowledge(player);
    for(const auto type : helpers::enumRange<KnowledgeType>())
        openKnowledge_[type] = openKnowledge[type] - availableKnowledge[type];
    for(const GoodType medium : getActiveContent().GetKnowledgeMedia())
    {
        const KnowledgePoints points = getActiveContent().GetKnowledgeOf(medium);
        surplus[medium] = !helpers::contains_if(helpers::enumRange<KnowledgeType>(), [&](const KnowledgeType type) {
            return points[type] > 0 && openKnowledge_[type] > 0;
        });
    }
    // Werkzeuge und Transportmittel nur, wenn jemand sie braucht (Nutzer 2026-12-31). Bis dahin entstand ein Vorrat von
    // 16 Stück. Womit Soldaten rekrutiert werden (Speere), ist nicht nur ein Werkzeug: Es entsteht auch, solange für
    // freie Soldatenplätze Waffen fehlen, alle Arten zusammengezählt (hasEnoughOf)
    helpers::EnumArray<bool, GoodType> unused{};
    for(const GoodType good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing || !getActiveContent().IsEquipment(good))
            continue;
        const std::vector<std::vector<GoodType>>& recruitment = getActiveContent().GetRecruitmentWares();
        const auto weapons = helpers::find_if(
          recruitment, [good](const std::vector<GoodType>& wares) { return helpers::contains(wares, good); });
        const bool isForSoldiers = weapons != recruitment.end() && !hasEnoughOf(*weapons, forecast.GetGroup(*weapons));
        unused[good] = !worths_.IsEquipmentNeeded(good) && !isForSoldiers;
        surplus[good] = false;
    }
    // Vorrat an Wissensmedien nur aus übrigen Eingängen (F-210, Nutzer 2026-12-25)
    const helpers::EnumArray<bool, GoodType> waiting = GetMediaWaitingForInputs(world, playerId);
    // Waren, die ein Gebäude ohne Verlust herstellt (T109, Regel 9)
    helpers::EnumArray<bool, GoodType> paysOff{};
    for(const civai::Recipe& recipe : data.graph.GetRecipes())
    {
        if(!BuildingProperties::IsUsual(recipe.building)
           || player.GetBuildingRegister().GetBuildings(recipe.building).empty()
           || isMakingLoss(world, playerId, recipe.building, recipe.group))
            continue;
        for(const GoodType good : recipe.outputs)
            paysOff[good] = paysOff[good] || !isLossProduct(world, playerId, recipe.building, good);
        for(const GoodType good : recipe.byproducts)
            paysOff[good] = true;
    }
    for(const auto good : helpers::enumRange<GoodType>())
    {
        numbers_[good] = numbers[good];
        if(good == GoodType::Nothing)
            continue;
        const WareSetting& setting = settings_[good];
        unwanted_[good] = setting.autoPause ? surplus[good] || unused[good] || waiting[good] : setting.paused;
        if(!hasBuilding[good])
            states_[good] = WareDistState::NoBuilding;
        else if(!isPossible[good])
            states_[good] = WareDistState::NotPossible;
        else if(unwanted_[good])
        {
            states_[good] = !setting.autoPause ? WareDistState::Paused :
                            surplus[good]      ? WareDistState::Surplus :
                            unused[good]       ? WareDistState::NotNeeded :
                                                 WareDistState::SavesInputs;
        } else
            states_[good] = paysOff[good] ? WareDistState::Valued : WareDistState::MakesLoss;
    }
}

helpers::EnumArray<bool, GoodType> WareDistribution::GetMediaWaitingForInputs(const GameWorldBase& world,
                                                                              const unsigned playerId) const
{
    // Ein Wissensmedium, dessen Punkte der laufenden Forschung nicht fehlen (T90), entsteht nur aus Eingängen, die
    // niemand anderem fehlen. Beispiel: Der Forschung fehlt kein LWP, und den Haushalten fehlt Water: Kein Gebäude
    // macht aus Water LWP-Medien für spätere Technologien
    const GamePlayer& player = world.GetPlayer(playerId);
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const DistributionData& data = world.GetDistributionData();
    const Content& content = getActiveContent();
    // Gebraucht: Der laufenden Forschung fehlen Punkte ihrer Art
    helpers::EnumArray<bool, GoodType> needed{};
    if(const std::optional<TechIdx> current = player.GetResearch().GetCurrent())
    {
        const KnowledgePoints missing = getMissingKnowledge(world, playerId, *current);
        for(const GoodType medium : content.GetKnowledgeMedia())
        {
            const KnowledgePoints points = content.GetKnowledgeOf(medium);
            for(const auto type : helpers::enumRange<KnowledgeType>())
                needed[medium] = needed[medium] || (points[type] > 0 && missing[type] > 0);
        }
    }
    // Eine Ware fehlt anderen, wenn sie knapp ist und außer den Gebäuden der Art bld noch jemand sie nimmt. Beispiel:
    // Clay nimmt nur die Pottery: Dass er knapp ist, hält sie nicht von der ClayTablet ab
    const auto isUsedByOthers = [&](const GoodType good, const BuildingType bld) {
        const auto isOther = [&](const std::pair<BuildingType, unsigned>& taker) {
            return taker.first != bld && !buildings.GetBuildings(taker.first).empty();
        };
        return data.isUsedOutsideInputs[good] || helpers::contains_if(data.managedTakers[good], isOther)
               || helpers::contains_if(data.unmanagedTakers[good], isOther);
    };
    // Ein Eingang fehlt anderen, wenn das für jede seiner Waren gilt
    const auto isLacking = [&](const civai::RecipeInput& input, const BuildingType bld) {
        return !input.wares.empty() && std::all_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
            return worths_.GetScarcity(good) > SCARCITY_UNIT && isUsedByOthers(good, bld);
        });
    };
    helpers::EnumArray<bool, GoodType> result{};
    for(const GoodType good : content.GetKnowledgeMedia())
    {
        if(needed[good])
            continue;
        // Es reicht ein Gebäude des Spielers, dem dafür nichts fehlt
        bool isMade = false, canMake = false;
        for(const civai::Recipe& recipe : data.graph.GetRecipes())
        {
            if(!BuildingProperties::IsUsual(recipe.building) || !helpers::contains(recipe.outputs, good)
               || buildings.GetBuildings(recipe.building).empty())
                continue;
            isMade = true;
            canMake |= std::none_of(recipe.inputs.begin(), recipe.inputs.end(),
                                    [&](const civai::RecipeInput& input) { return isLacking(input, recipe.building); });
        }
        result[good] = isMade && !canMake;
    }
    return result;
}

void WareDistribution::Serialize(SerializedGameData& sgd) const
{
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const WareSetting& setting = settings_[good];
        sgd.PushBool(setting.autoValue);
        sgd.PushUnsignedShort(setting.manualScarcity);
        sgd.PushBool(setting.autoPause);
        sgd.PushBool(setting.paused);
        sgd.PushUnsignedShort(orders_[good]);
        sgd.PushUnsignedShort(ordersForSoldiers_[good]);
        sgd.PushSignedInt(static_cast<int32_t>(std::clamp<Amount>(numbers_[good], INT32_MIN, INT32_MAX)));
        helpers::pushEnum<uint8_t>(sgd, states_[good]);
        sgd.PushBool(unwanted_[good]);
    }
    sgd.PushUnsignedShort(soldierOrders_);
    sgd.PushVarSize(static_cast<unsigned>(inWork_.size()));
    for(const auto& [good, gf] : inWork_)
    {
        helpers::pushEnum<uint16_t>(sgd, good);
        sgd.PushUnsignedInt(gf);
    }
    sgd.PushVarSize(static_cast<unsigned>(groupNumbers_.size()));
    for(const Amount number : groupNumbers_)
        sgd.PushSignedInt(static_cast<int32_t>(std::clamp<Amount>(number, INT32_MIN, INT32_MAX)));
    sgd.PushUnsignedInt(static_cast<uint32_t>(planned_.size()));
    for(const PlannedDemand& demand : planned_)
    {
        sgd.PushVarSize(static_cast<unsigned>(demand.wares.size()));
        for(const GoodType good : demand.wares)
            helpers::pushEnum<uint16_t>(sgd, good);
        sgd.PushUnsignedShort(demand.amount);
    }
    for(const int points : openKnowledge_)
        sgd.PushSignedInt(points);
    worths_.Serialize(sgd);
    inputs_->Serialize(sgd);
}

void WareDistribution::Deserialize(SerializedGameData& sgd)
{
    for(const auto good : helpers::enumRange<GoodType>())
    {
        WareSetting& setting = settings_[good];
        setting.autoValue = sgd.PopBool();
        setting.manualScarcity = limitScarcity(sgd.PopUnsignedShort());
        setting.autoPause = sgd.PopBool();
        setting.paused = sgd.PopBool();
        orders_[good] = sgd.PopUnsignedShort();
        ordersForSoldiers_[good] = sgd.PopUnsignedShort();
        numbers_[good] = sgd.PopSignedInt();
        states_[good] = helpers::popEnum<WareDistState>(sgd);
        unwanted_[good] = sgd.PopBool();
    }
    soldierOrders_ = sgd.PopUnsignedShort();
    inWork_.resize(sgd.PopVarSize());
    for(auto& [good, gf] : inWork_)
    {
        good = helpers::popEnum<GoodType>(sgd);
        gf = sgd.PopUnsignedInt();
    }
    groupNumbers_.resize(sgd.PopVarSize());
    for(Amount& number : groupNumbers_)
        number = sgd.PopSignedInt();
    planned_.resize(sgd.PopUnsignedInt());
    for(PlannedDemand& demand : planned_)
    {
        demand.wares.resize(sgd.PopVarSize());
        for(GoodType& good : demand.wares)
            good = helpers::popEnum<GoodType>(sgd);
        demand.amount = sgd.PopUnsignedShort();
    }
    for(int& points : openKnowledge_)
        points = sgd.PopSignedInt();
    worths_.Deserialize(sgd);
    inputs_->Deserialize(sgd);
}

namespace {
    /// So viele Soldaten soll der Spieler noch bekommen: für die freien Plätze seiner Militärgebäude, solange er
    /// rekrutiert (Regler der Rekrutierung über 0), mindestens die bestellten
    unsigned getNumMissingSoldiers(const GamePlayer& player)
    {
        const unsigned ordered = player.GetWareDistribution().GetSoldierOrders();
        if(player.GetMilitarySetting(0) == 0 || !usesPopulation(player.GetGameWorld()))
            return ordered;
        const unsigned places = player.GetPopulation().GetNumSoldierPlaces();
        return std::max(ordered, places - std::min(places, player.GetPopulation().GetNumSoldiers()));
    }
} // namespace

EconomyForecast::Extra getForecastExtra(const GamePlayer& player)
{
    EconomyForecast::Extra extra;
    // What only the AI knows counts fully, as in its planner (Nutzer, 2026-11-21)
    for(const PlannedDemand& demand : player.GetWareDistribution().GetPlanned())
        extra.planned.push_back({demand.wares, static_cast<Amount>(demand.amount) * AMOUNT_UNIT, true});
    // Soldaten: Ihnen fehlt je Eintrag der Rekrutierung eine Ware (Beer, eine Waffe, ein Schild). Die Rekrutierung
    // fragt nichts an, und bis 2026-12-31 zählte nur, was sie in den letzten 10 Minuten verbraucht hatte. Fehlten
    // Schilde, wurde niemand Soldat, also verbrauchte sie nichts, also galten Schilde als unnötig (x0.10), und kein
    // Gebäude machte welche. Beispiel (Testpartien): 8 KI hatten 3 Stunden lang 36 Soldaten für 108 Plätze, dazu 8 Beer
    // und 40 Speere im Lager, aber kein Schild
    if(const unsigned missing = getNumMissingSoldiers(player); missing > 0)
    {
        for(const std::vector<GoodType>& wares : getActiveContent().GetRecruitmentWares())
            extra.planned.push_back({wares, static_cast<Amount>(missing) * AMOUNT_UNIT, true});
    }
    // Was angehaltene Gebäude herstellen könnten, ist kein Angebot, auch nicht bei einer KI: Sonst gälte ihre Ware als
    // reichlich da, solange sie stehen, sie wäre nichts wert, und die Gebäude blieben wegen Verlust für immer
    // angehalten. Beispiel (Partie des Nutzers, 2026-12-31): Wärme zu 5 % erfüllt, alle Splitter angehalten, Firewood
    // x0.58. Der Bauplaner der KI zählt sie weiter mit, damit er keine neuen baut (EconomyPlanner)
    extra.countStopped = false;
    extra.countSitesFully = countsSitesFully(player);
    return extra;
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
    // Ein Gebäude, das nur Überschuss nimmt (surplusOnly, z. B. der Composter), wird nie angehalten, auch wenn sein
    // Produkt nicht gebraucht wird. Es arbeitet ohnehin nur, wenn Überschuss da ist. Das Slaughterhouse nimmt auch
    // Schlachtvieh und hält an wie jedes andere
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[building.GetBuildingType()].inputs;
    if(!slots.empty()
       && std::all_of(slots.begin(), slots.end(), [](const InputSlot& slot) { return slot.surplusOnly; }))
        return false;
    const Content& content = getActiveContent();
    const BuildingType bld = building.GetBuildingType();
    // Es kostet mehr, als es einbringt (T109, Regel 9). Mehrere Gruppen: areRecipeProductsWanted. Ein rodender
    // Holzfäller macht Land frei, dafür arbeitet er auch mit Verlust
    if(building.GetNumRecipes() == 1u && isMakingLoss(world, building.GetPlayer(), bld, 0)
       && !(bld == BuildingType::Woodcutter
            && world.GetPlayer(building.GetPlayer()).IsClearingWoodcutter(building.GetPos())))
        return true;
    // Holzfäller und Förster des Originals: Es zählt, ob es eine Baumart gibt, die gefällt oder gepflanzt werden soll
    if((bld == BuildingType::Woodcutter || bld == BuildingType::Forester) && !content.GetLuaWork(bld))
    {
        // Ein rodender Holzfäller macht Land frei: Er hält nie an, auch wenn das Holz Überschuss ist (F-205)
        if(bld == BuildingType::Woodcutter
           && world.GetPlayer(building.GetPlayer()).IsClearingWoodcutter(building.GetPos()))
            return false;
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
            // Holzfäller: nur Arten, von denen ein Baum im Umkreis steht (F-203). Stehen dort gar keine Bäume, meldet
            // er es
            if(bld == BuildingType::Woodcutter && building.HasAnySourceHere() && !building.IsSourceHere(species))
                continue;
            if(possible
               && (bld == BuildingType::Woodcutter || tree.fellable ?
                     isTreeWanted(world, building.GetPlayer(), species) :
                     isSaplingWantedBy(world, building, tree.sapling)))
                return false;
        }
        return !content.GetTreeSpecies().empty();
    }
    // Sammler, Mine und Plantage mit mehreren Vorkommen, Erzen oder Pflanzen: Es zählen nur die Gruppen, die an diesem
    // Platz möglich sind (HasSourceForRecipe). Beispiel: Beim OreCollector liegt nur noch Kupfer im Umkreis, und
    // CopperOre ist Überschuss: Er hält an, auch wenn TinOre fehlt. Ist keine möglich (Mine erschöpft), hält das
    // Gebäude nicht an, dann meldet der Arbeiter es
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
    // Jäger des Originals: Es zählt, ob in seinem Gebiet ein Tier lebt, von dem etwas gebraucht wird. Ist gar keins da,
    // zählt jede Art
    if(bld == BuildingType::Hunter && !work)
    {
        for(unsigned kind = 0; kind < content.GetAnimalKinds().size(); ++kind)
        {
            if(content.GetAnimalKinds()[kind].huntable && (!building.HasAnySourceHere() || building.IsSourceHere(kind))
               && isAnimalWanted(world, building.GetPlayer(), kind))
                return false;
        }
        return true;
    }
    const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
    // Esel tragen im Zivilisationsmodus nichts (T84 „Transport und Träger“): Die Eselzucht verbraucht kein Getreide
    if(bld == BuildingType::DonkeyBreeder)
        return true;
    const BuildingProducts& products = getBuildingProducts(world, bld);
    if(products.products.empty())
        return false;
    const WareDistribution& distribution = owner.GetWareDistribution();
    // Jedes Produkt, das noch gebraucht wird, hält es am Laufen: Alle müssen Überschuss sein (Nutzer 2026-11-21). Eine
    // Ware, die nur zurückkommt, zählt nicht: Die Kitchen gibt den WoodenBucket des Wassers zurück, stellt aber keinen
    // neuen her (F-131, Nutzer 2026-12-22). Eigenes Saatgut (F-203) und Nebenprodukte (F-195) zählen auch nicht
    bool isWanted = false;
    for(unsigned i = 0; i < products.products.size() && !isWanted; ++i)
    {
        const GoodType good = products.products[i];
        isWanted = products.IsUnlocked(owner, i) && !products.IsOnlyReturned(good)
                   && ((!distribution.IsUnwanted(good) && !products.IsOnlyOwnSeed(good)
                        && !products.IsOnlySideProduct(good) && !isLossProduct(world, building.GetPlayer(), bld, good))
                       || distribution.GetOrders(good) > 0);
    }
    if(!isWanted)
        return true;
    // Mehrere Gruppen: Mindestens eine muss sich lohnen
    const unsigned numRecipes = building.GetNumRecipes();
    if(numRecipes == 1u)
        return false;
    for(unsigned recipe = 0; recipe < numRecipes; ++recipe)
    {
        if(areRecipeProductsWanted(world, building.GetPlayer(), bld, recipe))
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
            if(!worker)
                continue;
            if(building->IsProductionStopped() == wasStopped)
            {
                // Mehrere Gruppen: Das Gebäude war nicht angehalten, aber dem, was gebraucht wurde, fehlte etwas. Jetzt
                // kann eine andere Gruppe gebraucht oder möglich sein, für die alles da ist
                if(!wasStopped && building->GetNumRecipes() > 1u)
                    worker->GotWareOrProductionAllowed();
                continue;
            }
            if(wasStopped)
                worker->GotWareOrProductionAllowed();
            else
                worker->ProductionStopped();
        }
    }
} // namespace

/// Mittlerer Weg der Gebäude eines Typs über Straßen zum nächsten Lager: Je weiter, desto teurer sind ihre Waren
static WarehouseDistances calcWarehouseDistances(GameWorld& world, const unsigned playerId)
{
    WarehouseDistances result{};
    if(!usesPorters(world))
        return result;
    GamePlayer& player = world.GetPlayer(playerId);
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        unsigned sum = 0, num = 0;
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
        {
            if(const auto distance = player.GetHaulage().GetWarehouseDistance(player, *building->GetFlag()))
            {
                sum += *distance;
                ++num;
            }
        }
        if(num > 0)
            result[bld] = static_cast<uint16_t>(std::clamp(sum / num, 1u, 0xFFFFu));
    }
    return result;
}

void updateDistribution(GameWorld& world, const unsigned playerId, const bool planInputs)
{
    // Beim ersten Mal: die Bauplätze zählen (Warenwerte), danach alle PLACES_INTERVAL GFs (runDistributions)
    if(!world.GetPlayer(playerId).GetWareDistribution().GetWorths().ArePlacesCounted())
        countPlaces(world);
    const auto before = getPauseStates(world, playerId);
    updateBreeds(world.GetPlayer(playerId));
    // Was es an den Plätzen der Gebäude gibt, kann sich geändert haben: Vorkommen leer, erstes Saatgut gefunden
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(nobUsual* building : world.GetPlayer(playerId).GetBuildingRegister().GetBuildings(bld))
        {
            building->UpdateSources();
            // Ein Sammler oder eine Mine, an deren Platz nichts mehr liegt: Der Arbeiter geht nicht mehr los, um das
            // selbst zu merken. Der Spieler bekommt einmal eine Nachricht, die KI reißt das Gebäude ab
            const LuaWork* work = getActiveContent().GetLuaWork(bld);
            // Ein Hof ohne Tiere meldet sich selbst (nofBreeder)
            if(work && work->HasSeveralSources() && !work->IsPlanter() && !work->capture
               && !building->HasAnySourceHere())
                building->OnOutOfResources();
        }
    }
    world.GetPlayer(playerId).GetWareDistribution().SetDistances(calcWarehouseDistances(world, playerId));
    world.GetPlayer(playerId).GetWareDistribution().Update(world, playerId, world.GetEvMgr().GetCurrentGF(),
                                                           planInputs);
    // Mit den neuen Preisen: Fehlt einer Plantage das Saatgut, das die Wirtschaft am meisten braucht?
    for(const BuildingType bld : getActiveContent().GetPlantations())
    {
        for(nobUsual* plantation : world.GetPlayer(playerId).GetBuildingRegister().GetBuildings(bld))
            plantation->UpdateBetterSeed();
    }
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
        if(world.GetPlayer(playerId).GetWareDistribution().OrderProcessed(good, world.GetEvMgr().GetCurrentGF()))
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

std::vector<unsigned> getScarcityWeights(const WareDistribution& distribution, const std::vector<GoodType>& wares,
                                         const unsigned minWeight)
{
    unsigned lowest = MAX_SCARCITY, highest = 0;
    for(const GoodType good : wares)
    {
        lowest = std::min(lowest, distribution.GetScarcity(good));
        highest = std::max(highest, distribution.GetScarcity(good));
    }
    std::vector<unsigned> weights;
    for(const GoodType good : wares)
    {
        weights.push_back(highest > lowest ? std::max(minWeight, (distribution.GetScarcity(good) - lowest) * 1000u
                                                                   / (highest - lowest)) :
                                             1u);
    }
    return weights;
}

GoodType chooseProduct(GameWorld& world, const unsigned playerId, const BuildingType bld,
                       const std::vector<GoodType>& products, const unsigned objId,
                       const std::function<unsigned(GoodType)>& numMadeOf)
{
    RTTR_Assert(!products.empty());
    WareDistribution& distribution = world.GetPlayer(playerId).GetWareDistribution();
    // Weights for the building: its highest value 1000 (100 %), its lowest 0 (0 %). All equal: equal weights.
    // `minWeight` 1: ordered products, each one possible
    const auto pick = [&](const std::vector<GoodType>& candidates, const unsigned minWeight) {
        const std::vector<unsigned> weights = getScarcityWeights(distribution, candidates, minWeight);
        const unsigned total = std::accumulate(weights.begin(), weights.end(), 0u);
        unsigned value = static_cast<unsigned>(RANDOM.Rand(RANDOM_CONTEXT2(objId), static_cast<int>(total)));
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
        if(!distribution.IsUnwanted(good) && !isLossProduct(world, playerId, bld, good))
            candidates.push_back(good);
    }
    if(candidates.empty())
        return products[RANDOM.Rand(RANDOM_CONTEXT2(objId), static_cast<int>(products.size()))];
    return pick(candidates, 0u);
}

} // namespace civ

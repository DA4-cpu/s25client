// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/EconomyForecast.h"
#include "BuildingRegister.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "Ware.h"
#include "ai/civ/MapProfile.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/SourcesAtPlace.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCustomPlanter.h"
#include "figures/nofFarmer.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/ToolConsts.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace civ {

// Die Messung der Arbeitszeit eines Gebäudes läuft über die Bilanzlänge
static_assert(WorkTimeMeasure::NUM_MINUTES == BALANCE_MINUTES, "WorkTimeMeasure must measure the balance length");

namespace {
    std::vector<GoodType> sorted(std::vector<GoodType> wares)
    {
        helpers::erase(wares, GoodType::Nothing);
        std::sort(wares.begin(), wares.end());
        wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
        return wares;
    }

    helpers::OptionalEnum<Job> getJob(const BuildingType bld)
    {
        if(isCustomBuilding(bld))
            return getCustomJob(getCustomBuildingIdx(bld));
        if(const auto& job = BLD_WORK_DESC[bld].job)
            return *job;
        return std::nullopt;
    }

    /// GFs of [from, to) in the window starting at windowStart
    unsigned gfsIn(const unsigned from, const unsigned to, const unsigned windowStart)
    {
        const unsigned start = std::max(from, windowStart);
        return to > start ? to - start : 0u;
    }
    /// What `steps` work steps take with this amount per step (hundredths)
    Amount amountOf(const Amount steps, const unsigned amountPerStep)
    {
        return steps * static_cast<Amount>(amountPerStep) / 100;
    }
} // namespace

bool walksToSource(const civai::Recipe& recipe)
{
    switch(recipe.source.kind)
    {
        case civai::SourceKind::None:
        case civai::SourceKind::Ore:
        case civai::SourceKind::Water: return false;
        case civai::SourceKind::Trees:
        case civai::SourceKind::StonePiles:
        case civai::SourceKind::Fish:
        case civai::SourceKind::Animals:
        case civai::SourceKind::Land:
        case civai::SourceKind::MapObject:
        case civai::SourceKind::Plantable:
        case civai::SourceKind::Breeders: return true;
    }
    return false;
}

bool needsFields(const BuildingType bld)
{
    // Plantagen aus Lua (Werkstätten und eingebaute Gebäude mit plant = { object = ... }), sonst der Bauernhof in der
    // Arbeitsweise des Originals
    if(const LuaWork* work = getActiveContent().GetLuaWork(bld))
        return work->IsPlanter();
    return bld == BuildingType::Farm;
}

unsigned countFieldNodes(const GameWorld& world, const BuildingType bld, const MapPoint pt, const bool placed,
                         const int recipe)
{
    const MapPoint flagPt = world.GetNeighbour(pt, Direction::SouthEast);
    const auto nextToBuilding = [&](const MapPoint node) {
        return node == pt || node == flagPt || world.CalcDistance(node, pt) <= 1
               || world.CalcDistance(node, flagPt) <= 1;
    };
    unsigned radius = 0;
    std::function<bool(MapPoint)> isField;
    const LuaWork* custom = getActiveContent().GetLuaWork(bld);
    if(bld == BuildingType::Farm && !custom)
    {
        radius = nofFarmhand::GetWorkRadius(BuildingType::Farm);
        isField = [&](const MapPoint node) {
            if(world.GetNO(node)->GetType() == NodalObjectType::Grainfield)
                return true;
            return nofFarmer::GetNewFieldPointQuality(world, node) != nofFarmhand::PointQuality::NotPossible;
        };
    } else if(custom && custom->IsPlanter())
    {
        radius = custom->plantRadius;
        isField = [&](const MapPoint node) {
            const auto* deposit = world.GetSpecObj<noDeposit>(node);
            if(recipe >= 0)
            {
                const unsigned plant = custom->GetPlantObject(static_cast<unsigned>(recipe));
                return (deposit && deposit->GetObjectIdx() == plant)
                       || (!custom->IsWildOnly(static_cast<unsigned>(recipe))
                           && nofCustomPlanter::CanPlantAt(world, node, plant));
            }
            return (deposit && helpers::contains(custom->plantObjects, deposit->GetObjectIdx()))
                   || nofCustomPlanter::CanPlantAnyAt(world, node, *custom);
        };
    } else
        return 0;
    unsigned result = 0;
    world.CheckPointsInRadius(
      pt, radius,
      [&](const MapPoint node, unsigned) {
          if(node == pt || node == flagPt || (!placed && nextToBuilding(node)))
              return false;
          if(isField(node))
              ++result;
          return false;
      },
      false);
    return result;
}

SourceInfo countSources(const GameWorld& world, const MapPoint pt, const civai::Recipe& recipe, const bool placed)
{
    SourceInfo info;
    info.inReach = recipe.reach > 0 ? civai::MapProfile::CountSourceNodes(world, pt, recipe.reach, recipe.sources) : 0u;
    info.nearby = recipe.reach >= 2 ? civai::MapProfile::CountSourceNodes(world, pt, recipe.reach / 2, recipe.sources) :
                                      info.inReach;
    info.fields = needsFields(recipe.building) ? countFieldNodes(world, recipe.building, pt, placed) : 0u;
    return info;
}

Diagnosis diagnose(const GamePlayer& player, const nobUsual& building, const civai::Recipe& recipe,
                   std::vector<GoodType>& missingInputs, const std::function<SourceInfo()>& getSources)
{
    using civai::SourceKind;
    // Every building, whatever its productivity: the first problem found
    missingInputs.clear();
    if(building.IsProductionStopped())
        return Diagnosis::Stopped; // The player or the distribution stopped it: not examined
    // No road at its flag besides the one to the building
    bool road = false;
    for(const auto dir : helpers::EnumRange<Direction>{})
        road |= dir != Direction::NorthWest && building.GetFlag()->GetRoute(dir) != nullptr;
    if(!road)
        return Diagnosis::NoRoad;
    if(!building.HasWorker())
        return player.IsJobWanted(building) ? Diagnosis::NoWorker : Diagnosis::WorkerComing;
    // Tool reform: it does not work without tools (base speed 0) and has none giving work speed. An empty slot of a
    // building that works without that tool (slowly) is no reason to wait (Nutzer, 2026-11-18): reported below
    const auto& slots = building.GetToolSlots();
    if(!slots.empty() && building.GetWorkSpeed() == 0)
        return Diagnosis::NoTool;
    const nofBuildingWorker* worker = building.GetWorker();
    if(worker && worker->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped)
    {
        const BldWorkDescription& workDesc = BLD_WORK_DESC[building.GetBuildingType()];
        // Inputs without the wares of a step (built-in mines: without any ware)
        bool anyThere = false;
        for(unsigned i = 0; i < workDesc.inputs.size(); ++i)
        {
            const unsigned have = building.GetNumWares(i);
            if(have != 0)
                anyThere = true;
            // Ein Platz „nur Überschuss“ ist kein fehlender Eingang: Das Gebäude wartet auf Überschuss. Mit mehreren
            // Gruppen zählen die Eingänge der, die es als Nächstes machen will (InputSufficesForStep). Zuchttiere sind
            // auch keiner: Der Züchter fängt sie
            if(workDesc.inputs[i].surplusOnly || workDesc.inputs[i].breeding)
                continue;
            if(workDesc.useOneWareEach ? !building.InputSufficesForStep(i) : have == 0)
            {
                for(const GoodType good : workDesc.inputs[i].wares)
                {
                    if(good != GoodType::Nothing)
                        missingInputs.push_back(good);
                }
            }
        }
        const bool canWork = workDesc.useOneWareEach ? missingInputs.empty() : anyThere;
        if(!canWork && !missingInputs.empty())
            return Diagnosis::NoInput;
        missingInputs.clear();
    }
    if(worker && worker->GetState() == nofBuildingWorker::State::WaitForWareSpace)
        return Diagnosis::FlagFull;
    const bool countable = recipe.reach > 0
                           && (recipe.source.kind == SourceKind::Trees || recipe.source.kind == SourceKind::StonePiles
                               || recipe.source.kind == SourceKind::MapObject || recipe.source.kind == SourceKind::Ore
                               || recipe.source.kind == SourceKind::Fish || recipe.source.kind == SourceKind::Water);
    const bool fields = needsFields(recipe.building);
    if(countable || fields)
    {
        const SourceInfo info = getSources();
        if(countable && info.inReach == 0)
            return Diagnosis::Exhausted;
        if(fields && info.fields < MIN_FIELD_NODES)
            return Diagnosis::FewFields;
        // Harvesters walking to their source (miners and wells do not walk)
        if(countable && recipe.reach >= 2 && recipe.source.kind != SourceKind::Ore
           && recipe.source.kind != SourceKind::Water && info.nearby == 0)
            return Diagnosis::SourceFar;
    }
    if(helpers::contains_if(slots, [](const nobUsual::ToolSlot& slot) { return slot.tool == GoodType::Nothing; }))
        return Diagnosis::MissingTool;
    // A tool in use worse than the best one of its slot
    const auto& slotDescs = getActiveContent().GetBuildingTools(building.GetBuildingType()).slots;
    for(unsigned i = 0; i < slots.size() && i < slotDescs.size(); ++i)
    {
        unsigned best = 0;
        for(const GoodType good : slotDescs[i].wares)
            best = std::max(best, getToolQuality(good));
        if(getToolQuality(slots[i].tool) < best)
            return Diagnosis::BadTool;
    }
    return Diagnosis::Working;
}

helpers::OptionalEnum<Tool> getToolKindOf(const GoodType good)
{
    for(const auto tool : helpers::enumRange<Tool>())
    {
        if(TOOL_TO_GOOD[tool] == good)
            return tool;
    }
    if(const auto kind = getActiveContent().GetToolTypeOf(good))
        return *kind;
    return std::nullopt;
}

unsigned getToolQuality(const GoodType good)
{
    const ToolInfo* info = getActiveContent().GetTool(good);
    if(!info)
        return 0;
    const int bonus = std::max(0, static_cast<int>(info->speed) + info->GetBestOutputBonus());
    return static_cast<unsigned>(bonus) * 1000u + std::min(info->durability, 999u);
}

GoodType getRecruitTool(const EconomySnapshot& snapshot, const BuildingType bld)
{
    const Content& content = getActiveContent();
    const auto job = getJob(bld);
    if(!job || snapshot.inWarehousesPeople[*job] > snapshot.jobsWanted[*job] || content.IsRecruitedWithoutTool(*job))
        return GoodType::Nothing;
    // Workers of workshops need no tool
    if(isCustomJob(*job))
        return GoodType::Nothing;
    return JOB_CONSTS[*job].tool.value_or(GoodType::Nothing);
}

void addToolDemand(const EconomySnapshot& snapshot, std::vector<OpenDemand>& demand, const BuildingType bld)
{
    if(!BuildingProperties::IsUsual(bld))
        return;
    if(const GoodType tool = getRecruitTool(snapshot, bld); tool != GoodType::Nothing)
        demand.push_back({{tool}, 1, WareUse::Tool});
    // Je Werkzeugplatz das Werkzeug, das sich dort am meisten lohnt (T119)
    for(const GoodType tool : snapshot.toolsOfNewBuilding[bld])
    {
        if(tool != GoodType::Nothing)
            demand.push_back({{tool}, 1, WareUse::Tool});
    }
}

bool countsSitesFully(const GamePlayer& player)
{
    return !player.HasStartedAsHuman();
}

EconomyForecast::EconomyForecast(const civai::EconomyGraph& graph) : graph_(graph)
{
    for(const civai::Recipe& recipe : graph_.GetBuildingRecipes())
    {
        const auto steps = static_cast<Amount>(std::llround(recipe.nominalStepsPerMinute * AMOUNT_UNIT));
        nominalSteps_.push_back(steps);
        // Products per minute (all together): every product is chosen for an equal part of the work steps, each step
        // saves the output ratio for its product, a product costs its work steps (ProducedPerBuilding)
        Amount products = steps * static_cast<Amount>(recipe.outputRatio) / 100;
        if(!recipe.outputs.empty())
        {
            double perStep = 0;
            for(const unsigned productSteps : recipe.outputSteps)
                perStep += static_cast<double>(recipe.outputRatio) / std::max(1u, productSteps);
            products = static_cast<Amount>(
              std::llround(static_cast<double>(steps) * perStep / static_cast<double>(recipe.outputs.size())));
        }
        nominalProducts_.push_back(products);
    }
}

const civai::Recipe* EconomyForecast::FindRecipe(const BuildingType bld) const
{
    return graph_.FindBuildingRecipe(bld);
}

Amount EconomyForecast::GetNominalSteps(const BuildingType bld) const
{
    const auto& recipes = graph_.GetBuildingRecipes();
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        if(recipes[i].building == bld)
            return nominalSteps_[i];
    }
    return 0;
}

Amount EconomyForecast::GetStepsPerWorkingMinute(const BuildingType bld) const
{
    const Amount nominal = GetNominalSteps(bld);
    const civai::Recipe* recipe = FindRecipe(bld);
    if(!recipe)
    {
        // Es stellt keine Ware her (Eselzucht, Katapult): nach den Arbeitszeiten
        const WorkTimes times = getActiveContent().GetWorkTimes(bld);
        const unsigned cycle = times.wait + times.work + times.waitAfter;
        // Das Katapult hat keine: 1 Schuss je Minute
        return cycle <= 1u ? AMOUNT_UNIT :
                             static_cast<Amount>(EconomyStatistics::GetGFsPerMinute()) * AMOUNT_UNIT / cycle;
    }
    if(!walksToSource(*recipe))
        return nominal;
    const Amount products = nominalProducts_[static_cast<size_t>(recipe - graph_.GetBuildingRecipes().data())];
    const Amount measured = OutputPerWorkingMinute(bld);
    // Noch nichts gemessen: die Zahl der Spieldaten
    if(products <= 0 || measured == products)
        return nominal / WALK_FACTOR;
    return std::clamp<Amount>(nominal * measured / products, std::max<Amount>(1, nominal / MAX_SLOWER),
                              std::max<Amount>(1, nominal * MAX_FASTER));
}

void EconomyForecast::Compute(const GamePlayer& player, const unsigned gf, const EconomySnapshot& snapshot,
                              const Extra& extra)
{
    gf_ = gf;
    player_ = &player;
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    coveredGFs_ = std::max(1u, stats.GetCoveredGFs(BALANCE_MINUTES, gf_));
    // Less than a minute at the start counts as one minute: a burst in the first seconds is no rate per minute
    measuredGFs_ = std::max(EconomyStatistics::GetGFsPerMinute(), coveredGFs_);
    windowStart_ = gf_ + 1 > coveredGFs_ ? gf_ + 1 - coveredGFs_ : 0u;
    ComputeMeasures(player);
    ComputeFlows(player, snapshot, extra);
    ComputeStatuses(player, snapshot, extra);
}

void EconomyForecast::RecomputeStatuses(const GamePlayer& player, const EconomySnapshot& snapshot, const Extra& extra)
{
    RTTR_Assert(player_ == &player);
    ComputeStatuses(player, snapshot, extra);
}

void EconomyForecast::ComputeMeasures(const GamePlayer& player)
{
    measures_ = {};
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const unsigned now = gf_ + 1;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        TypeMeasure& measure = measures_[bld];
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
        {
            measure.buildingGFs += gfsIn(building->GetFinishedGF(), now, windowStart_);
            if(building->GetWorkerSinceGF() == nobUsual::NO_GF)
                continue;
            measure.worked = true;
            // Gemessene Ist-Arbeitszeit der Bilanzlänge (WorkTimeMeasure, Nutzer 2026-12-15, F-111)
            measure.workedGFs += building->GetWorkTotals().workedGFs;
        }
    }
    // Buildings gone: their minutes count until they are older than the balance length
    for(const GamePlayer::GoneBuilding& gone : player.GetGoneBuildings())
        measures_[gone.type].buildingGFs += gfsIn(gone.finished, std::min(gone.gone, now), windowStart_);
    // Stopped (by the player or the distribution of all wares, Nutzer 2026-11-22): these minutes say nothing about what
    // a building makes. Counted every DISTRIBUTION_INTERVAL GFs: at most the minutes they stood finished
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        TypeMeasure& measure = measures_[bld];
        measure.stoppedGFs = std::min(measure.buildingGFs, stats.GetStoppedBy(bld, BALANCE_MINUTES, gf_));
    }
    // A type whose buildings made anything in the window has worked (also if they are gone now)
    for(const civai::Recipe& recipe : graph_.GetBuildingRecipes())
    {
        TypeMeasure& measure = measures_[recipe.building];
        for(const GoodType good : recipe.outputs)
        {
            if(!measure.worked && stats.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf_) > 0)
                measure.worked = true;
        }
    }
}

Amount EconomyForecast::ProducedPerBuilding(const BuildingType bld, const GoodType good) const
{
    // Per minute the buildings of the type stood finished and not stopped (Nutzer, 2026-11-22)
    const TypeMeasure& measure = measures_[bld];
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    const unsigned runningGFs = measure.buildingGFs - measure.stoppedGFs;
    if(player_ && measure.worked && runningGFs >= gfsPerMinute)
    {
        const Amount made = player_->GetEconomyStatistics().GetProducedBy(bld, good, BALANCE_MINUTES, gf_);
        return made * AMOUNT_UNIT * gfsPerMinute / runningGFs;
    }
    // No building of the type worked yet, or they stood stopped (almost) all the time: by the work time
    const auto& recipes = graph_.GetBuildingRecipes();
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        if(recipe.building != bld)
            continue;
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            // An equal part of the work steps, the output ratio saved for it, divided by its work steps
            if(recipe.outputs[k] == good)
            {
                return nominalSteps_[i] * static_cast<Amount>(recipe.outputRatio)
                       / (static_cast<Amount>(recipe.outputs.size())
                          * static_cast<Amount>(std::max(1u, recipe.outputSteps[k])));
            }
        }
        for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
        {
            if(recipe.byproducts[j] == good)
            {
                // Hundertstel, und nur bei dem Teil der Bäume oder Tiere, die es bringen
                return nominalProducts_[i] * static_cast<Amount>(recipe.byproductAmounts[j] * recipe.byproductShares[j])
                       / 10000;
            }
        }
        return 0;
    }
    return 0;
}

Amount EconomyForecast::UsedPerBuilding(const BuildingType bld, const GoodType good) const
{
    // Per minute the buildings of the type stood finished and not stopped (Nutzer, 2026-11-22)
    const TypeMeasure& measure = measures_[bld];
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    const unsigned runningGFs = measure.buildingGFs - measure.stoppedGFs;
    if(player_ && measure.worked && runningGFs >= gfsPerMinute)
    {
        const Amount used = player_->GetEconomyStatistics().GetUsedBy(bld, good, BALANCE_MINUTES, gf_);
        return used * AMOUNT_UNIT * gfsPerMinute / runningGFs;
    }
    // By the work time: the amount of each input per work step, an input with several wares shared out among them
    const auto& recipes = graph_.GetBuildingRecipes();
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        if(recipe.building != bld)
            continue;
        Amount used = 0;
        for(const civai::RecipeInput& input : recipe.inputs)
        {
            if(helpers::contains(input.wares, good))
                used += amountOf(nominalSteps_[i], input.AmountOf(good)) / static_cast<Amount>(input.wares.size());
        }
        return used;
    }
    return 0;
}

Amount EconomyForecast::OutputPerWorkingMinute(const BuildingType bld) const
{
    // Wares (all products together) a building makes per minute while its worker is there
    const civai::Recipe* recipe = FindRecipe(bld);
    if(!recipe)
        return 0;
    const TypeMeasure& measure = measures_[bld];
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    // At least half a minute worked
    if(player_ && measure.workedGFs * 2 >= static_cast<uint64_t>(gfsPerMinute))
    {
        Amount made = 0;
        for(const GoodType good : recipe->outputs)
            made += player_->GetEconomyStatistics().GetProducedBy(bld, good, BALANCE_MINUTES, gf_);
        if(made > 0)
            return made * AMOUNT_UNIT * gfsPerMinute / static_cast<Amount>(measure.workedGFs);
    }
    const auto& recipes = graph_.GetBuildingRecipes();
    return nominalProducts_[static_cast<size_t>(recipe - recipes.data())];
}

void EconomyForecast::ComputeFlows(const GamePlayer& player, const EconomySnapshot& snapshot, const Extra& extra)
{
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const Amount length = BALANCE_MINUTES;
    const Amount gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    // Measured: what was made and used in the last balance length, extrapolated to the balance length
    const auto perLength = [&](const Amount count) {
        return count * AMOUNT_UNIT * length * gfsPerMinute / measuredGFs_;
    };
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        production_[good] = perLength(stats.GetProduced(good, BALANCE_MINUTES, gf_));
        // Used as input of buildings. What is used for construction, tools, soldiers, research ... is asked for
        // before it is used: it is part of "requested" (counting it here too would count it twice)
        consumption_[good] = perLength(stats.GetUsed(good, WareUse::Production, BALANCE_MINUTES, gf_));
    }
    groupConsumption_.clear();
    householdSupplies_.clear();
    stoppedProduction_ = {};
    openProduction_ = {};
    fieldChanges_ = {};
    ComputeUsedAlone(player);
    AddHouseholds(player, snapshot);
    // Coming: building sites, sites ordered, and buildings finished less than a balance length ago (the part of their
    // work not in the statistic yet), by the measured value per building of their type. Standing: buildings with a
    // problem (input, tool, worker, road, fields ...) make only what is measured, but what they would use by their
    // work time counts always (nicht bei voller Fahne)
    const unsigned windowGFs = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    helpers::EnumArray<Amount, BuildingType> sites{}, openSites{};
    for(const noBuildingSite* site : player.GetBuildingRegister().GetBuildingSites())
    {
        const Amount share = GetSiteShare(*site, extra);
        sites[site->GetBuildingType()] += share;
        if(player.IsJobWanted(*site))
            openSites[site->GetBuildingType()] += share;
    }
    const auto& recipes = graph_.GetBuildingRecipes();
    std::vector<BuildingType> counted;
    for(unsigned idx = 0; idx < recipes.size(); ++idx)
    {
        const civai::Recipe& recipe = recipes[idx];
        if((extra.counts && !extra.counts(recipe.building)) || helpers::contains(counted, recipe.building))
            continue;
        counted.push_back(recipe.building);
        if(graph_.HasSeveralSources(recipe.building))
        {
            ComputeFlowsByPlace(player, snapshot, extra, idx);
            continue;
        }
        // In hundredths of buildings
        Amount coming = sites[recipe.building] + extra.pendingSites[recipe.building] * AMOUNT_UNIT;
        // Davon warten so viele auf ihre Leute
        Amount open = openSites[recipe.building] + extra.pendingSites[recipe.building] * AMOUNT_UNIT;
        Amount standing = 0;
        // Junge Gebäude, die gerade angehalten sind: Sie zählen wie die anderen angehaltenen (unten)
        Amount comingStopped = 0;
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(recipe.building))
        {
            const unsigned age = gf_ > building->GetFinishedGF() ? gf_ - building->GetFinishedGF() : 0u;
            if(age < windowGFs)
            {
                const Amount share = AMOUNT_UNIT - AMOUNT_UNIT * age / windowGFs;
                (building->IsProductionStopped() ? comingStopped : coming) += share;
                if(!building->IsProductionStopped() && player.IsJobWanted(*building))
                    open += share;
                continue;
            }
            standing += GetStandingShare(player, *building, recipe, extra);
        }
        // Stopped buildings (by the player or the distribution of all wares, also those gone since) count with their
        // full work (Nutzer, 2026-11-22): in the minutes they stood stopped what one makes per minute, extrapolated
        // like the measured production. Not what they would use: they take their inputs once they work again
        // In der Gesamtverteilung zählen sie nicht (getForecastExtra)
        const Amount stoppedGFs = measures_[recipe.building].stoppedGFs;
        if(extra.countStopped && (stoppedGFs > 0 || comingStopped > 0))
        {
            const auto addStopped = [&](const GoodType good) {
                const Amount perBuilding = ProducedPerBuilding(recipe.building, good) * length;
                const Amount amount =
                  stoppedGFs * perBuilding / measuredGFs_ + comingStopped * perBuilding / AMOUNT_UNIT;
                production_[good] += amount;
                stoppedProduction_[good] += amount;
            };
            for(unsigned i = 0; i < recipe.outputs.size(); ++i)
            {
                if(isProductUnlocked(player, recipe.outputTechs[i]))
                    addStopped(recipe.outputs[i]);
            }
            for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
            {
                if(isProductUnlocked(player, recipe.byproductTechs[i]))
                    addStopped(recipe.byproducts[i]);
            }
        }
        if(coming > 0)
        {
            for(unsigned i = 0; i < recipe.outputs.size(); ++i)
            {
                const GoodType good = recipe.outputs[i];
                if(!isProductUnlocked(player, recipe.outputTechs[i]))
                    continue;
                const Amount perBuilding = ProducedPerBuilding(recipe.building, good) * length;
                production_[good] += coming * perBuilding / AMOUNT_UNIT;
                openProduction_[good] += open * perBuilding / AMOUNT_UNIT;
            }
            for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
            {
                if(isProductUnlocked(player, recipe.byproductTechs[i]))
                {
                    production_[recipe.byproducts[i]] +=
                      coming * ProducedPerBuilding(recipe.building, recipe.byproducts[i]) * length / AMOUNT_UNIT;
                }
            }
            for(const civai::RecipeInput& input : recipe.inputs)
            {
                // Any of the wares of the input
                Amount used = 0;
                for(const GoodType good : input.wares)
                    used += UsedPerBuilding(recipe.building, good);
                AddConsumption(input.wares, coming * used * length / AMOUNT_UNIT);
            }
        }
        if(standing > 0)
        {
            const Amount steps = nominalSteps_[idx] * standing * length / AMOUNT_UNIT;
            for(const civai::RecipeInput& input : recipe.inputs)
            {
                AddConsumption(input.wares,
                               amountOf(steps, input.wares.size() == 1u ? input.AmountOf(input.wares.front()) :
                                                                          input.AverageAmount()));
            }
        }
    }
}

void EconomyForecast::AddHouseholds(const GamePlayer& player, const EconomySnapshot& snapshot)
{
    if(!usesPopulation(player.GetGameWorld()))
        return;
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(const Population::Demand& demand : player.GetPopulation().GetDemand())
    {
        const Need& need = needs[demand.need];
        const auto getSupply = [&](const GoodType good) {
            return static_cast<Amount>(snapshot.inWarehouses[good]) * AMOUNT_UNIT + production_[good];
        };
        // Jede Ware deckt höchstens ihre Plätze (T94). Gibt es von einer mehr, hilft das den Haushalten nicht: Sie
        // brauchen dann genau so viel von ihr und für den Rest eine der anderen. Beispiel: 40 Nahrung nötig, 200 Meat
        // da, Meat füllt den halben Platz: 20 Einheiten Meat und 20 Einheiten einer anderen Ware. Ohne diese Teilung
        // gälte Fish als Überschuss, die Fisheries hielten an, und die Siedler hätten nur die Hälfte
        std::vector<std::pair<const Need::Satisfier*, Amount>> full;
        std::vector<GoodType> others;
        Amount covered = 0;
        HouseholdSupply household;
        household.need = demand.need;
        household.demand = demand.amount;
        for(const Need::Satisfier& entry : need.satisfiers)
        {
            const Amount most =
              std::min<Amount>(demand.amount, static_cast<Amount>(demand.perSlot) * entry.slots / Curve::ONE);
            const Amount supply = getSupply(entry.ware) * static_cast<Amount>(entry.gives) / 100;
            household.usable += std::min(supply, most);
            household.most.push_back(most);
            if(supply >= most)
            {
                full.emplace_back(&entry, most);
                covered += most;
            } else
                others.push_back(entry.ware);
        }
        householdSupplies_.push_back(std::move(household));
        for(const auto& [entry, most] : full)
        {
            // Mehrere zusammen decken mehr als nötig: Sie teilen sich den Bedarf
            const Amount units = covered > demand.amount ? most * demand.amount / covered : most;
            AddConsumption({entry->ware}, units * 100 / static_cast<Amount>(entry->gives));
        }
        const Amount rest = static_cast<Amount>(demand.amount) - covered;
        // In Einheiten: Erst die Zuteilung (ComputeStatuses) weiß, wie viele Stück welcher Ware das sind. Bis
        // 2026-12-31 stand hier der Mittelwert aller Waren. Ohne Felle und ohne Firewood im Lager galt 1 Stück als 4,7
        // Wärme (13 Felle mit 5, Firewood mit 1): Firewood sah wie Überschuss aus, und die Siedler froren
        if(rest > 0 && !others.empty())
            AddConsumption(others, rest, &need);
    }
}

bool EconomyForecast::DoHouseholdsHaveEnough(const GoodType good) const
{
    for(const HouseholdSupply& household : householdSupplies_)
    {
        const std::vector<Need::Satisfier>& satisfiers = getActiveContent().GetNeeds()[household.need].satisfiers;
        const auto it =
          helpers::find_if(satisfiers, [good](const Need::Satisfier& entry) { return entry.ware == good; });
        if(it == satisfiers.end())
            continue;
        const auto getUnits = [&](const Need::Satisfier& entry) {
            return std::max<Amount>(0, wares_[entry.ware].count) * static_cast<Amount>(entry.gives) / 100;
        };
        if(getUnits(*it) >= household.most[static_cast<std::size_t>(it - satisfiers.begin())])
            continue;
        Amount covered = 0;
        for(unsigned i = 0; i < satisfiers.size(); ++i)
            covered += std::min(getUnits(satisfiers[i]), household.most[i]);
        if(covered < household.demand)
            return false;
    }
    return true;
}

void EconomyForecast::AddConsumption(const std::vector<GoodType>& wares, const Amount amount, const Need* const need)
{
    if(wares.size() == 1u)
    {
        const Amount pieces = need ? amount * 100 / static_cast<Amount>(need->GetGives(wares.front())) : amount;
        consumption_[wares.front()] += pieces;
        consumptionAlone_[wares.front()] += pieces;
    } else
        groupConsumption_.push_back({sorted(wares), amount, need});
}

void EconomyForecast::ComputeUsedAlone(const GamePlayer& player)
{
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    const auto perLength = [&](const Amount count) {
        return count * AMOUNT_UNIT * static_cast<Amount>(BALANCE_MINUTES) * EconomyStatistics::GetGFsPerMinute()
               / measuredGFs_;
    };
    consumptionAlone_ = {};
    usedGroups_.clear();
    // Die Statistik zählt je Gebäudetyp und Ware, nicht je Eingang. Nimmt ein Gebäude die Ware auch in einem Eingang
    // mit mehreren Waren, zählt sein Verbrauch dort
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        std::vector<std::vector<GoodType>> inputs;
        for(const InputSlot& slot : BLD_WORK_DESC[bld].inputs)
        {
            // Ein Eingang „nur Überschuss“ macht keine Ware knapp, Zuchttiere braucht ein Gebäude nur einmal
            if(slot.surplusOnly || slot.breeding)
                continue;
            std::vector<GoodType> wares = sorted({slot.wares.begin(), slot.wares.end()});
            if(!wares.empty() && !helpers::contains(inputs, wares))
                inputs.push_back(std::move(wares));
        }
        const auto getUsed = [&](const GoodType good) { return stats.GetUsedBy(bld, good, BALANCE_MINUTES, gf_); };
        for(const std::vector<GoodType>& wares : inputs)
        {
            if(wares.size() > 1u)
            {
                if(!helpers::contains(usedGroups_, wares)
                   && helpers::contains_if(wares, [&](const GoodType good) { return getUsed(good) > 0; }))
                    usedGroups_.push_back(wares);
                continue;
            }
            const GoodType good = wares.front();
            const bool alsoInGroup = helpers::contains_if(inputs, [&](const std::vector<GoodType>& other) {
                return other.size() > 1u && helpers::contains(other, good);
            });
            if(!alsoInGroup)
                consumptionAlone_[good] += perLength(getUsed(good));
        }
    }
    // Baustellen und Rekrutierung genauso: Was verbraucht wurde, zählt nur, wenn dort jeder, der die Ware nimmt, nur
    // sie nimmt. Beispiel: Rope in den Baukosten. Was Baustellen gerade anfragen, steht in den offenen Anfragen
    const auto takeOnly = [](const std::vector<std::vector<GoodType>>& consumers, const GoodType good) {
        bool alone = false;
        for(const std::vector<GoodType>& wares : consumers)
        {
            if(!helpers::contains(wares, good))
                continue;
            if(wares.size() > 1u)
                return false;
            alone = true;
        }
        return alone;
    };
    std::vector<std::vector<GoodType>> costs;
    for(const unsigned idx : data.costEntries)
        costs.push_back(data.consumers[idx]);
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        if(takeOnly(costs, good))
            consumptionAlone_[good] += perLength(stats.GetUsed(good, WareUse::Construction, BALANCE_MINUTES, gf_));
        if(takeOnly(getActiveContent().GetRecruitmentWares(), good))
            consumptionAlone_[good] += perLength(stats.GetUsed(good, WareUse::Soldiers, BALANCE_MINUTES, gf_));
        consumptionAlone_[good] += perLength(stats.GetUsed(good, WareUse::Military, BALANCE_MINUTES, gf_));
    }
}

Amount EconomyForecast::GetSiteShare(const noBuildingSite& site, const Extra& extra) const
{
    if(extra.countSitesFully)
        return AMOUNT_UNIT;
    const unsigned windowGFs = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    const unsigned remaining = std::min(site.GetExpectedRemainingGFs(gf_), windowGFs);
    return AMOUNT_UNIT * static_cast<Amount>(windowGFs - remaining) / static_cast<Amount>(windowGFs);
}

Amount EconomyForecast::GetStandingShare(const GamePlayer& player, const nobUsual& building,
                                         const civai::Recipe& recipe, const Extra& extra) const
{
    std::vector<GoodType> missing;
    const Diagnosis diagnosis =
      extra.diagnose ? extra.diagnose(building, recipe) : diagnose(player, building, recipe, missing, [&]() {
          return countSources(player.GetGameWorld(), building.GetPos(), recipe, true);
      });
    // Eine volle Fahne: Das Gebäude kann nichts abgeben und würde auch mit mehr Eingängen nichts verbrauchen
    // (Nutzer, 2026-12-05). Sein Verbrauch nach Arbeitszeit zählt nicht
    if(diagnosis == Diagnosis::Working || diagnosis == Diagnosis::Stopped || diagnosis == Diagnosis::Exhausted
       || diagnosis == Diagnosis::FlagFull)
        return 0;
    return building.HasWorker() ?
             AMOUNT_UNIT - std::min<Amount>(AMOUNT_UNIT, building.GetWorkTotals().GetWorkedPercent()) :
             AMOUNT_UNIT;
}

Amount EconomyForecast::GetMadeSteps(const BuildingType bld, const Amount outputRatio) const
{
    if(!player_)
        return 0;
    const EconomyStatistics& stats = player_->GetEconomyStatistics();
    return GetMadeSteps(bld, outputRatio, [&](const GoodType good) -> Amount {
        return stats.GetProducedBy(bld, good, BALANCE_MINUTES, gf_);
    });
}

Amount EconomyForecast::GetMadeSteps(const BuildingType bld, const Amount outputRatio,
                                     const std::function<Amount(GoodType)>& getMade) const
{
    const std::vector<unsigned>& indices = graph_.GetRecipesOf(bld);
    Amount steps = 0;
    for(const unsigned idx : indices)
    {
        const civai::Recipe& recipe = graph_.GetRecipes()[idx];
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            const GoodType good = recipe.outputs[k];
            // Die Statistik zählt je Gebäudetyp, nicht je Gruppe. Was andere Gruppen nebenbei davon bringen, gehört zu
            // deren Schritten (Meat der Robben beim SealHunter). Ist sie in mehreren Gruppen die erste Ware (Cotton
            // beider Arten), zählt sie für jede zum gleichen Teil
            Amount made = getMade(good) * AMOUNT_UNIT;
            Amount numMain = 0;
            for(const unsigned otherIdx : indices)
            {
                const civai::Recipe& other = graph_.GetRecipes()[otherIdx];
                if(helpers::contains(other.outputs, good))
                    ++numMain;
                for(unsigned j = 0; j < other.byproducts.size(); ++j)
                {
                    if(other.byproducts[j] == good && !other.outputs.empty())
                        made -=
                          getMade(other.outputs.front()) * other.byproductAmounts[j] * other.byproductShares[j] / 100;
                }
            }
            if(made > 0)
                steps +=
                  made * recipe.outputSteps[k] / (std::max<Amount>(1, outputRatio) * std::max<Amount>(1, numMain));
        }
    }
    return steps;
}

void EconomyForecast::ComputeFlowsByPlace(const GamePlayer& player, const EconomySnapshot& snapshot, const Extra& extra,
                                          const unsigned idx)
{
    const civai::Recipe& all = graph_.GetBuildingRecipes()[idx];
    const BuildingType bld = all.building;
    const GameWorld& world = player.GetGameWorld();
    const std::vector<unsigned>& indices = graph_.GetRecipesOf(bld);
    const unsigned numGroups = std::max(1u, all.numGroups);
    const Amount length = BALANCE_MINUTES;
    const unsigned windowGFs = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    // Ein Gebäude, verteilt auf die Gruppen, in Zehntausendsteln
    constexpr Amount BUILDING = 10000;
    using PerGroup = std::vector<Amount>;
    // Plantage: Ein Feld bringt an diesem Platz so viel Prozent der üblichen Ernte (Klima, T9), je Gruppe. Andere
    // Gebäude: leer, also 100
    const LuaWork* work = getActiveContent().GetLuaWork(bld);
    const bool isPlantation = work && work->IsPlanter();
    const auto getHarvest = [&](const std::vector<uint8_t>& growth, const unsigned group) -> Amount {
        return group < growth.size() ? getActiveContent().GetHarvestPercent(growth[group], false) : 100u;
    };
    // Rückgabe: Wird dort etwas davon gebraucht?
    const auto addBuilding = [&](PerGroup& list, const std::vector<bool>& sources, const Amount amount,
                                 const std::vector<uint8_t>& growth = {}) {
        // Was es hier gibt und gebraucht wird, zu gleichen Teilen. Wird nichts davon gebraucht, alles, was es gibt
        std::vector<unsigned> groups, wanted;
        for(unsigned group = 0; group < numGroups; ++group)
        {
            if(group < sources.size() && !sources[group])
                continue;
            groups.push_back(group);
            if(areRecipeProductsWanted(world, player.GetPlayerId(), bld, group))
                wanted.push_back(group);
        }
        const std::vector<unsigned>& used = wanted.empty() ? groups : wanted;
        for(const unsigned group : used)
            list[group] += amount * getHarvest(growth, group) / (100 * static_cast<Amount>(used.size()));
        return !wanted.empty();
    };
    const auto getSources = [&](const nobUsual& building) {
        std::vector<bool> sources;
        for(unsigned group = 0; group < numGroups; ++group)
            sources.push_back(building.HasSourceForRecipe(group));
        return sources;
    };
    const auto getGrowth = [&](const nobUsual& building) {
        std::vector<uint8_t> growth;
        for(unsigned group = 0; isPlantation && group < numGroups; ++group)
            growth.push_back(static_cast<uint8_t>(building.GetPlantGrowth(group)));
        return growth;
    };

    PerGroup coming(numGroups, 0), standing(numGroups, 0), stopped(numGroups, 0), anyState(numGroups, 0);
    // Von coming die, die noch auf ihre Leute warten
    PerGroup open(numGroups, 0);
    // Kommende, die gerade angehalten sind, und Baustellen, an deren Platz nichts gebraucht wird: Sie zählen wie
    // angehaltene mit dem, was sie herstellen könnten, aber nicht mit dem, was sie brauchen. Angehaltene zählen in
    // der Gesamtverteilung gar nicht (getForecastExtra), Baustellen schon
    PerGroup comingStopped(numGroups, 0), unwantedSites(numGroups, 0);
    // Wie anyState, aber mit voller Ernte überall: Beide zusammen ergeben die mittlere Ernte der Plantagen
    PerGroup allFields(numGroups, 0);
    const auto isAnyWanted = [&](const std::vector<bool>& sources) {
        PerGroup unused(numGroups, 0);
        return addBuilding(unused, sources, 0);
    };
    // In Hundertsteln eines Gebäudes, für Eingänge, die alle Gruppen brauchen (Nahrung der Mine)
    Amount numComing = 0, numStanding = 0;
    Amount numStopped = 0, numAll = 0;
    if(snapshot.buildings[bld].numSites > 0)
    {
        for(const noBuildingSite* site : player.GetBuildingRegister().GetBuildingSites())
        {
            if(site->GetBuildingType() != bld)
                continue;
            const std::vector<bool> sources = findSourcesAt(world, player.GetPlayerId(), bld, site->GetPos());
            const bool isWanted = isAnyWanted(sources);
            const Amount share = GetSiteShare(*site, extra);
            const std::vector<uint8_t> growth = findPlantGrowthAt(world, bld, site->GetPos(), true);
            addBuilding(isWanted ? coming : unwantedSites, sources, BUILDING * share / AMOUNT_UNIT, growth);
            if(isWanted)
                numComing += share;
            if(isWanted && player.IsJobWanted(*site))
                addBuilding(open, sources, BUILDING * share / AMOUNT_UNIT, growth);
        }
    }
    // Bestellte Baustellen der KI, deren Platz die Prognose nicht kennt: jede Gruppe gleich
    if(extra.pendingSites[bld] > 0)
    {
        addBuilding(coming, {}, extra.pendingSites[bld] * BUILDING);
        addBuilding(open, {}, extra.pendingSites[bld] * BUILDING);
        numComing += extra.pendingSites[bld] * AMOUNT_UNIT;
    }
    for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
    {
        const std::vector<bool> sources = getSources(*building);
        const std::vector<uint8_t> growth = getGrowth(*building);
        ++numAll;
        addBuilding(anyState, sources, BUILDING, growth);
        addBuilding(allFields, sources, BUILDING);
        if(building->IsProductionStopped())
        {
            ++numStopped;
            addBuilding(stopped, sources, BUILDING, growth);
        }
        const unsigned age = gf_ > building->GetFinishedGF() ? gf_ - building->GetFinishedGF() : 0u;
        if(age < windowGFs)
        {
            const Amount share = BUILDING - BUILDING * age / windowGFs;
            addBuilding(building->IsProductionStopped() ? comingStopped : coming, sources, share, growth);
            if(!building->IsProductionStopped())
                numComing += share * AMOUNT_UNIT / BUILDING;
            if(!building->IsProductionStopped() && player.IsJobWanted(*building))
                addBuilding(open, sources, share, growth);
            continue;
        }
        const Amount share = GetStandingShare(player, *building, all, extra);
        if(share > 0)
        {
            addBuilding(standing, sources, share * BUILDING / AMOUNT_UNIT);
            numStanding += share;
        }
    }

    // Arbeitsschritte eines Gebäudes je Minute in Hundertsteln, gemessen in den Minuten, in denen es nicht angehalten
    // war (Nutzer, 2026-11-22), ohne Messung nach den Spieldaten
    const TypeMeasure& measure = measures_[bld];
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    const unsigned runningGFs = measure.buildingGFs - measure.stoppedGFs;
    Amount steps = nominalSteps_[idx];
    if(measure.worked && runningGFs >= gfsPerMinute)
    {
        steps = GetMadeSteps(bld, all.outputRatio) * gfsPerMinute / runningGFs;
        // Bei Plantagen steckt die mittlere Ernte ihrer Plätze schon in dem, was sie hergestellt haben.
        // Herausgerechnet, denn unten zählt jede mit der Ernte ihres eigenen Platzes. Beispiel: Zwei GrainFarms mit 100
        // % Ernte sind gemessen, eine dritte mit 60 % wird gebaut: Sie zählt mit 60 % der anderen
        const Amount harvested = std::accumulate(anyState.begin(), anyState.end(), Amount(0));
        const Amount full = std::accumulate(allFields.begin(), allFields.end(), Amount(0));
        if(harvested > 0)
            steps = steps * full / harvested;
    }
    // Schritte (Hundertstel) der Gruppe: alle ihre Produkte. part: Sie zählen auch zu diesem Teil der Herstellung
    using Part = helpers::EnumArray<Amount, GoodType>;
    const auto addProducts = [&](const civai::Recipe& recipe, const Amount groupSteps, const bool isInProduction,
                                 Part* const part) {
        const auto add = [&](const GoodType good, const Amount amount) {
            if(isInProduction)
                production_[good] += amount;
            if(part)
                (*part)[good] += amount;
        };
        Amount mainPieces = 0;
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            const Amount pieces =
              groupSteps * static_cast<Amount>(recipe.outputRatio)
              / (static_cast<Amount>(std::max(1u, recipe.outputSteps[k])) * static_cast<Amount>(recipe.outputs.size()));
            mainPieces += pieces;
            if(isProductUnlocked(player, recipe.outputTechs[k]))
                add(recipe.outputs[k], pieces);
        }
        for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
        {
            if(isProductUnlocked(player, recipe.byproductTechs[j]))
                add(recipe.byproducts[j],
                    mainPieces * static_cast<Amount>(recipe.byproductAmounts[j] * recipe.byproductShares[j]) / 10000);
        }
    };
    const auto isCommonInput = [&](const civai::RecipeInput& input) {
        return std::all_of(indices.begin(), indices.end(), [&](const unsigned other) {
            return helpers::contains_if(graph_.GetRecipes()[other].inputs,
                                        [&](const civai::RecipeInput& entry) { return entry.wares == input.wares; });
        });
    };
    // Was neue Gebäude und Baustellen herstellen (für die Felder der Plantagen, unten)
    Part ofPlantations{};
    for(const unsigned recipeIdx : indices)
    {
        const civai::Recipe& recipe = graph_.GetRecipes()[recipeIdx];
        const unsigned group = recipe.group;
        if(group >= numGroups)
            continue;
        const Amount comingSteps = coming[group] * steps * length / BUILDING;
        const Amount standingSteps = standing[group] * nominalSteps_[idx] * length / BUILDING;
        addProducts(recipe, comingSteps, true, &ofPlantations);
        // Sie stecken schon in comingSteps
        addProducts(recipe, open[group] * steps * length / BUILDING, false, &openProduction_);
        // Angehaltene Gebäude zählen mit ihrer vollen Arbeitskraft (Nutzer, 2026-11-22): was die, die gerade stehen, an
        // ihren Plätzen herstellen würden
        const Amount stoppedShare = numStopped > 0 ? stopped[group] / numStopped :
                                    numAll > 0     ? anyState[group] / numAll :
                                                     0;
        if(extra.countStopped)
        {
            const Amount stoppedSteps =
              static_cast<Amount>(measure.stoppedGFs) * steps * length / measuredGFs_ * stoppedShare / BUILDING
              + comingStopped[group] * steps * length / BUILDING;
            addProducts(recipe, stoppedSteps, true, &stoppedProduction_);
        }
        addProducts(recipe, unwantedSites[group] * steps * length / BUILDING, true, &stoppedProduction_);
        addProducts(recipe, unwantedSites[group] * steps * length / BUILDING, false, &ofPlantations);
        for(const civai::RecipeInput& input : recipe.inputs)
        {
            if(!isCommonInput(input))
                AddConsumption(input.wares, amountOf(comingSteps + standingSteps, input.AverageAmount()));
        }
    }
    // Eingänge, die alle Gruppen brauchen (die Nahrung und das Holz der Mine): wie bei einem Gebäude mit einer Gruppe
    for(const civai::RecipeInput& input : all.inputs)
    {
        if(!isCommonInput(input))
            continue;
        Amount used = 0;
        for(const GoodType good : input.wares)
            used += UsedPerBuilding(bld, good);
        AddConsumption(input.wares,
                       numComing * used * length / AMOUNT_UNIT
                         + amountOf(nominalSteps_[idx] * numStanding * length / AMOUNT_UNIT, input.AverageAmount()));
    }
    // Was die Felder der Plantagen bringen (GetSowingShare). Der Bauplaner der KI braucht es nicht
    if(!isPlantation || extra.countStopped)
        return;
    const FieldStock fields = countFieldStock(player, bld);
    if(fields.numPlantations == 0)
        return;
    std::vector<bool> isWanted(numGroups, false);
    Amount numHarvests = 0;
    for(unsigned group = 0; group < numGroups && group < fields.numHarvests.size(); ++group)
    {
        // Felder, die niemand braucht, erntet der Bauer zuletzt
        isWanted[group] = areRecipeProductsWanted(world, player.GetPlayerId(), bld, group);
        if(isWanted[group])
            numHarvests += static_cast<Amount>(fields.numHarvests[group]) * AMOUNT_UNIT;
    }
    // Mehr, als ihre Bauern in der Bilanzlänge ernten können, bringen sie nicht. Beispiel: 3 GrainFarms ernten in 10
    // Minuten 21-mal. Auf ihren Feldern stehen 30 Ernten Corn und 12 Rye: Es kommen 15 und 6
    const Amount capacity = std::max<Amount>(1, static_cast<Amount>(fields.numPlantations) * steps * length);
    const Amount reaped = std::min(numHarvests, capacity);
    Part ofFields{};
    for(const unsigned recipeIdx : indices)
    {
        const civai::Recipe& recipe = graph_.GetRecipes()[recipeIdx];
        if(recipe.group < numGroups && isWanted[recipe.group] && numHarvests > 0)
        {
            addProducts(recipe, static_cast<Amount>(fields.harvestPercent[recipe.group]) * reaped / numHarvests, false,
                        &ofFields);
        }
    }
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    for(const GoodType good : getBuildingProducts(world, bld).products)
    {
        // Was production_ für die Plantagen zählt: ihre letzten Ernten und die neuer Plantagen
        const Amount harvested = static_cast<Amount>(stats.GetProducedBy(bld, good, BALANCE_MINUTES, gf_)) * AMOUNT_UNIT
                                 * length * gfsPerMinute / measuredGFs_;
        fieldChanges_[good] += ofFields[good] - harvested - ofPlantations[good];
    }
}

void EconomyForecast::ComputeStatuses(const GamePlayer& player, const EconomySnapshot& snapshot, const Extra& extra)
{
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const TechTree& techTree = player.GetGameWorld().GetTechTree();
    const Amount gfsPerMinute = EconomyStatistics::GetGFsPerMinute();

    // "Reserviert": the wares on their way, without those on their way to a consumer (their request is not open any
    // more, otherwise they would count twice)
    helpers::EnumArray<unsigned, GoodType> onTheWay{};
    for(const Ware* ware : player.GetWares())
    {
        if(ware->type != GoodType::Nothing)
            ++onTheWay[ware->type];
    }
    for(const auto good : getActiveContent().GetGoods())
    {
        ForecastStatus status;
        if(good != GoodType::Nothing)
        {
            status.stock = snapshot.inWarehouses[good];
            status.inTransit = snapshot.inTransit[good];
            status.onTheWay =
              static_cast<Amount>(onTheWay[good] > status.inTransit ? onTheWay[good] - status.inTransit : 0u)
              * AMOUNT_UNIT;
            status.balance = stats.GetBalance(good, BALANCE_MINUTES, gf_);
            // In der ersten Spielminute gilt sie als ganze Minute (measuredGFs_): 4 Waren in den ersten Sekunden sind
            // kein Verbrauch von Hunderten je Minute
            status.consumptionPerMinute = static_cast<Amount>(stats.GetConsumed(good, BALANCE_MINUTES, gf_))
                                          * AMOUNT_UNIT * gfsPerMinute / measuredGFs_;
            if(techTree.IsAIStartStockNoSurplus(good))
            {
                uint32_t used = 0;
                for(const auto use : helpers::enumRange<WareUse>())
                    used += stats.GetTotalUsed(good, use);
                const uint32_t added = stats.GetTotalGained(good, WareSource::Added);
                status.startStockLeft = added > used ? added - used : 0u;
            }
            status.production = production_[good];
            status.openProduction = openProduction_[good];
            status.fieldChange = fieldChanges_[good];
        }
        wares_[good] = status;
    }

    // Every request is an entry: some wares (one of them will do) and an amount. Open: what the game asks for now.
    // Consumption: what the buildings will use in the balance length (alone or "any of"). Planned: what the building
    // sites and the AI will ask for, and the tools kept in stock.
    // The entries are shared out among the wares, so that no ware is counted twice (Nutzer, 2026-11-17). What a ware
    // has: its stock, the wares on their way and what will be made in the balance length. The entries with fewest wares
    // first (a ware asked for alone can come from nowhere else); equal: open before consumption before planned, planned
    // in the order given. In an entry the wares fewer other entries take first, equal: the one with more left. What
    // none of its wares has left is missing for exactly the wares of the entry
    enum class Part : uint8_t
    {
        Open,
        Consumption,
        Planned
    };
    struct Entry
    {
        std::vector<GoodType> wares;
        Amount amount;
        Part part;
        bool byOrder;
        /// amount sind Einheiten dieses Bedürfnisses (GroupConsumption::need)
        const Need* need = nullptr;

        /// Stück dieser Ware für so viele Einheiten, aufgerundet
        Amount GetPieces(const GoodType good, const Amount units) const
        {
            const Amount gives = need ? static_cast<Amount>(need->GetGives(good)) : 100;
            return (units * 100 + gives - 1) / gives;
        }
        Amount GetUnits(const GoodType good, const Amount pieces) const
        {
            return need ? pieces * static_cast<Amount>(need->GetGives(good)) / 100 : pieces;
        }
    };
    std::vector<Entry> entries;
    const auto addEntry = [&entries](std::vector<GoodType> wares, const Amount amount, const Part part,
                                     const bool byOrder) {
        wares = sorted(std::move(wares));
        if(wares.empty() || amount <= 0)
            return;
        entries.push_back({std::move(wares), amount, part, byOrder});
    };
    // Construction costs: with the share given (the AI evaluates its shortages with less, the game counts them fully)
    const auto constructionPart = [&extra](const Amount amount) {
        return amount * static_cast<Amount>(extra.constructionShare) / static_cast<Amount>(CONSTRUCTION_SHARE_FULL);
    };
    for(const OpenDemand& demand : snapshot.openDemand)
    {
        const Amount amount = static_cast<Amount>(demand.amount) * AMOUNT_UNIT;
        addEntry(demand.wares, demand.purpose == WareUse::Construction ? constructionPart(amount) : amount, Part::Open,
                 false);
    }
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good != GoodType::Nothing)
            addEntry({good}, consumption_[good], Part::Consumption, false);
    }
    for(const GroupConsumption& entry : groupConsumption_)
    {
        if(entry.amount <= 0 || entry.wares.empty())
            continue;
        addEntry(entry.wares, entry.amount, Part::Consumption, false);
        entries.back().need = entry.need;
    }
    // Building sites: the tools they will ask for (their construction costs the game asks for: open)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(unsigned i = snapshot.buildings[bld].numSites; i > 0; --i)
        {
            std::vector<OpenDemand> demand;
            addToolDemand(snapshot, demand, bld);
            for(const OpenDemand& entry : demand)
                addEntry(entry.wares, static_cast<Amount>(entry.amount) * AMOUNT_UNIT, Part::Planned, false);
        }
    }
    for(const OpenDemand& demand : snapshot.soonDemand)
        addEntry(demand.wares, static_cast<Amount>(demand.amount) * AMOUNT_UNIT, Part::Planned, false);
    for(const PlannedEntry& entry : extra.planned)
        addEntry(entry.wares, entry.construction ? constructionPart(entry.amount) : entry.amount, Part::Planned,
                 entry.byOrder);
    requestedAlone_ = {};
    for(const Entry& entry : entries)
    {
        if(entry.wares.size() == 1u && entry.part != Part::Consumption)
            requestedAlone_[entry.wares.front()] += entry.amount;
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& lhs, const Entry& rhs) {
        if(lhs.wares.size() != rhs.wares.size())
            return lhs.wares.size() < rhs.wares.size();
        return lhs.part < rhs.part;
    });
    // How many different entries (by their wares) take each ware
    helpers::EnumArray<unsigned, GoodType> numTaking{};
    entrySets_.clear();
    for(const Entry& entry : entries)
    {
        if(helpers::contains(entrySets_, entry.wares))
            continue;
        entrySets_.push_back(entry.wares);
        for(const GoodType good : entry.wares)
            ++numTaking[good];
    }
    // Die Rekrutierung nimmt je Eintrag eine seiner Waren (rttr:SetRecruitment, z. B. jede Waffe). Sie fragt nichts an:
    // Was sie braucht, steht in den Aufträgen für freie Soldatenplätze (getForecastExtra), dazu ihr gemessener
    // Verbrauch. Die Waren eines Eintrags sind auch ohne beides eine Gruppe: Zusammen sind sie knapp oder Überschuss.
    // Beispiel: Werden je Minute 2 Eisenschwerter verbraucht und nur noch 5 liegen da, ist auch das Bronzeschwert
    // knapp, obwohl bisher keins verbraucht wurde
    for(const std::vector<GoodType>& wares : getActiveContent().GetRecruitmentWares())
    {
        if(wares.size() > 1u && !helpers::contains(entrySets_, wares))
            entrySets_.push_back(wares);
    }
    // Share out a list of entries among the wares (`left`: what each ware has), returns per ware what it got
    // In welcher Ware zählt, was einem Haushalt fehlt? In der, von der es am meisten gibt oder die am meisten kommt.
    // Gibt es keine davon, in der, die am wenigsten bringt: Lieber zu viel herstellen als zu wenig
    const auto getLackingWare = [this](const Entry& entry) {
        return *std::min_element(entry.wares.begin(), entry.wares.end(), [&](const GoodType lhs, const GoodType rhs) {
            const Amount left = entry.GetUnits(lhs, available_[lhs]), right = entry.GetUnits(rhs, available_[rhs]);
            return left != right ? left > right : entry.need->GetGives(lhs) < entry.need->GetGives(rhs);
        });
    };
    const auto shareOut = [&](const std::vector<const Entry*>& list, helpers::EnumArray<Amount, GoodType> left,
                              const auto& give, const auto& lack) {
        std::vector<GoodType> order;
        for(const Entry* entry : list)
        {
            order = entry->wares;
            std::stable_sort(order.begin(), order.end(), [&](const GoodType lhs, const GoodType rhs) {
                if(numTaking[lhs] != numTaking[rhs])
                    return numTaking[lhs] < numTaking[rhs];
                return left[lhs] > left[rhs];
            });
            Amount need = entry->amount;
            for(const GoodType good : order)
            {
                if(need <= 0)
                    break;
                const Amount taken = std::min(entry->GetPieces(good, need), std::max<Amount>(0, left[good]));
                if(taken <= 0)
                    continue;
                left[good] -= taken;
                give(*entry, good, taken);
                need -= entry->GetUnits(good, taken);
            }
            if(need > 0)
                lack(*entry, entry->need ? entry->GetPieces(getLackingWare(*entry), need) : need);
        }
    };
    const auto addShare = [](Shares& shares, const Entry& entry, const Amount amount) {
        switch(entry.part)
        {
            case Part::Open: shares.open += amount; break;
            case Part::Consumption: shares.consumption += amount; break;
            case Part::Planned:
                shares.planned += amount;
                if(entry.byOrder)
                    shares.plannedByOrders += amount;
                break;
        }
    };
    // Forecast: all entries, what a ware has = stock + on the way + production
    given_ = {};
    missing_.clear();
    available_ = {};
    availableCount_ = {};
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        availableCount_[good] = static_cast<Amount>(wares_[good].stock) * AMOUNT_UNIT + wares_[good].onTheWay;
        available_[good] = availableCount_[good] + production_[good];
    }
    std::vector<const Entry*> all, open;
    for(const Entry& entry : entries)
    {
        all.push_back(&entry);
        if(entry.part == Part::Open)
            open.push_back(&entry);
    }
    shareOut(
      all, available_,
      [&](const Entry& entry, const GoodType good, const Amount amount) { addShare(given_[good], entry, amount); },
      [&](const Entry& entry, const Amount amount) { addShare(missing_[entry.wares], entry, amount); });
    // Number of wares: only the open requests, what a ware has = stock + on the way
    givenCount_ = {};
    missingCount_.clear();
    shareOut(
      open, availableCount_,
      [&](const Entry&, const GoodType good, const Amount amount) { givenCount_[good] += amount; },
      [&](const Entry& entry, const Amount amount) { missingCount_[entry.wares] += amount; });

    for(const auto good : getActiveContent().GetGoods())
    {
        if(good != GoodType::Nothing)
            wares_[good] = GetGroup({good});
    }
}

ForecastStatus EconomyForecast::GetGroup(const std::vector<GoodType>& wares,
                                         const std::vector<std::vector<GoodType>>& askedFor) const
{
    ForecastStatus status;
    Shares shares;
    Amount countGiven = 0, countAvailable = 0;
    for(const GoodType good : wares)
    {
        const ForecastStatus& ware = wares_[good];
        status.stock += ware.stock;
        status.onTheWay += ware.onTheWay;
        status.inTransit += ware.inTransit;
        status.balance += ware.balance;
        status.consumptionPerMinute += ware.consumptionPerMinute;
        status.startStockLeft += ware.startStockLeft;
        status.production += production_[good];
        status.openProduction += openProduction_[good];
        status.fieldChange += fieldChanges_[good];
        shares.open += given_[good].open;
        shares.consumption += given_[good].consumption;
        shares.planned += given_[good].planned;
        shares.plannedByOrders += given_[good].plannedByOrders;
        countGiven += givenCount_[good];
        countAvailable += availableCount_[good];
    }
    for(const std::vector<GoodType>& asked : askedFor)
    {
        const auto lackingCount = missingCount_.find(asked);
        if(lackingCount != missingCount_.end())
            status.countMissing += lackingCount->second;
        const auto lacking = missing_.find(asked);
        if(lacking == missing_.end())
            continue;
        const Shares& lack = lacking->second;
        shares.open += lack.open;
        shares.consumption += lack.consumption;
        shares.planned += lack.planned;
        shares.plannedByOrders += lack.plannedByOrders;
        status.missing += lack.open + lack.consumption + lack.planned;
    }
    status.openDemand = shares.open;
    status.planned = shares.planned;
    status.plannedByOrders = shares.plannedByOrders;
    status.consumption = shares.consumption;
    status.free =
      static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay - status.openDemand - status.planned;
    status.forecast = status.free + status.production - status.consumption;
    status.count = countAvailable - countGiven - status.countMissing;
    return status;
}

} // namespace civ

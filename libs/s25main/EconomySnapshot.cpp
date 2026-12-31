// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomySnapshot.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "LeatherLoader.h"
#include "Ware.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/Haulage.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "figures/nofBuildingWorker.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include <algorithm>

unsigned BuildingTypeState::GetNumWaitingForInput() const
{
    unsigned result = 0;
    for(const WaitingForInput& entry : waitingForInput)
        result += entry.numBuildings;
    return result;
}

unsigned BuildingTypeState::GetProductivity() const
{
    const unsigned numWithWorker = numBuildings - withoutWorker;
    return numWithWorker ? productivitySum / numWithWorker : 0u;
}

unsigned EconomySnapshot::GetOpenDemand(const GoodType good) const
{
    unsigned result = 0;
    for(const OpenDemand& entry : openDemand)
    {
        if(helpers::contains(entry.wares, good))
            result += entry.amount;
    }
    return result;
}

namespace {
void addDemand(EconomySnapshot& snapshot, std::vector<GoodType> wares, const unsigned amount, const WareUse purpose)
{
    if(amount > 0 && !wares.empty())
        snapshot.openDemand.push_back({std::move(wares), amount, purpose});
}
} // namespace

namespace {
void addWaiting(BuildingTypeState& state, std::vector<GoodType> wares)
{
    for(WaitingForInput& entry : state.waitingForInput)
    {
        if(entry.wares == wares)
        {
            ++entry.numBuildings;
            return;
        }
    }
    state.waitingForInput.push_back({std::move(wares), 1});
}

/// Werkzeuge, mit denen jemand diesen Beruf ergreifen kann, eines genügt. Leer: Er braucht keines
std::vector<GoodType> getRecruitTools(const GameWorld& world, const Job job)
{
    if(civ::isEnabled(world))
        return civ::getActiveContent().GetJobTools(job);
    // Workers of workshops need no tool
    const GoodType tool = isCustomJob(job) ? GoodType::Nothing : JOB_CONSTS[job].tool.value_or(GoodType::Nothing);
    return tool == GoodType::Nothing ? std::vector<GoodType>{} : std::vector<GoodType>{tool};
}

void addUsualBuilding(EconomySnapshot& snapshot, const nobUsual& building)
{
    const BuildingType bld = building.GetBuildingType();
    BuildingTypeState& state = snapshot.buildings[bld];
    ++state.numBuildings;
    const bool stopped = building.IsProductionStopped();
    if(stopped)
        ++state.stopped;

    // Inputs not yet ordered (a warehouse would have sent them if it had any)
    const BldWorkDescription& workDesc = BLD_WORK_DESC[bld];
    if(!stopped && !building.IsLibrary())
    {
        // Built-in mines (any of their inputs): one demand for all of them
        std::vector<GoodType> anyOf;
        unsigned anyOfMissing = 0;
        // Saatgut einer Plantage mit mehreren Pflanzen: ein gemeinsamer Vorrat, jedes Saatgut der Pflanzen, die sie
        // anbauen will, deckt ihn (F-203)
        std::vector<GoodType> seeds;
        for(unsigned i = 0; i < workDesc.inputs.size(); ++i)
        {
            const InputSlot& slot = workDesc.inputs[i];
            // Ein Platz „nur Überschuss“ fragt nichts an: Er nimmt nur, was übrig ist. Zuchttiere (capture) braucht ein
            // Gebäude nur einmal, und der Züchter fängt sie auch selbst
            if(slot.surplusOnly || slot.breeding)
                continue;
            // Mit mehreren Gruppen (recipes): nur Eingänge von Gruppen, die gerade etwas Gewolltes herstellen
            if(!building.IsInputNeeded(i))
                continue;
            if(building.IsSharedSeedInput(i))
            {
                seeds.insert(seeds.end(), slot.wares.begin(), slot.wares.end());
                continue;
            }
            const unsigned have = building.GetNumWares(i) + building.GetNumOrderedWares(i);
            const unsigned missing = slot.storage > have ? slot.storage - have : 0u;
            if(missing == 0)
                continue;
            if(workDesc.useOneWareEach)
                addDemand(snapshot, slot.wares, missing, WareUse::Production);
            else
            {
                anyOf.insert(anyOf.end(), slot.wares.begin(), slot.wares.end());
                anyOfMissing = std::max(anyOfMissing, missing);
            }
        }
        addDemand(snapshot, anyOf, anyOfMissing, WareUse::Production);
        addDemand(snapshot, seeds, seeds.empty() ? 0u : building.GetNumMissingSeeds(), WareUse::Production);
    }

    // Tool reform: tools for empty slots and replacements that are due
    const auto& toolSlots = building.GetToolSlots();
    if(!toolSlots.empty() && !stopped)
    {
        const auto& slotDescs = civ::getActiveContent().GetBuildingTools(bld).slots;
        for(unsigned i = 0; i < toolSlots.size() && i < slotDescs.size(); ++i)
        {
            if(building.NeedsToolOrder(toolSlots[i]))
                addDemand(snapshot, slotDescs[i].wares, 1, WareUse::Tool);
        }
    }

    // Transportmittel für die Leute des Gebäudes (T85)
    if(const unsigned missing = building.GetNumMissingGear(); missing > 0)
        addDemand(snapshot, building.GetUsableGear(), missing, WareUse::Tool);
    // Futter und Treibstoff für Werkzeuge und Transportmittel
    if(!stopped)
    {
        for(const nobUsual::FuelNeed& need : building.GetFuelNeeds())
            addDemand(snapshot, civ::getActiveContent().GetFuelKinds()[need.kind], building.GetNumMissingFuel(need),
                      WareUse::Fuel);
    }

    if(!building.HasWorker())
    {
        ++state.withoutWorker;
        return;
    }
    state.productivitySum += building.GetProductivity();
    if(!toolSlots.empty() && building.GetWorkSpeed() == 0)
        ++state.withoutTool;
    else if(!stopped && building.GetWorker()
            && building.GetWorker()->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped)
    {
        // Waiting for wares: which ones are missing
        std::vector<GoodType> missing;
        bool anyThere = false;
        for(unsigned i = 0; i < workDesc.inputs.size(); ++i)
        {
            const unsigned have = building.GetNumWares(i);
            if(have != 0)
                anyThere = true;
            // Ein Platz „nur Überschuss“ ist kein fehlender Eingang (es gibt gerade keinen Überschuss)
            if(workDesc.inputs[i].surplusOnly || workDesc.inputs[i].breeding)
                continue;
            if(workDesc.useOneWareEach ? !building.InputSufficesForStep(i) : have == 0)
            {
                const auto& wares = workDesc.inputs[i].wares;
                missing.insert(missing.end(), wares.begin(), wares.end());
            }
        }
        const bool canWork = workDesc.useOneWareEach ? missing.empty() : anyThere;
        if(!canWork && !missing.empty())
            addWaiting(state, std::move(missing));
    }
}
} // namespace

std::vector<GoodType> getMilitaryWares()
{
    return {GoodType::Coins, GoodType::Armor};
}

EconomySnapshot takeEconomySnapshot(const GamePlayer& player)
{
    EconomySnapshot snapshot;
    const GameWorld& world = player.GetGameWorld();
    const BuildingRegister& buildings = player.GetBuildingRegister();

    // Building sites: material not yet ordered
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        const BuildingType bld = site->GetBuildingType();
        ++snapshot.buildings[bld].numSites;
        const BuildingCosts& costs = BUILDING_COSTS[bld];
        const auto& materials = site->GetMaterials();
        for(unsigned i = 0; i < costs.size() && i < materials.size(); ++i)
        {
            const noBuildingSite::Material& material = materials[i];
            const unsigned have = material.used + material.delivered.size() + material.ordered.size();
            if(costs[i].amount > have)
                addDemand(snapshot, costs[i].wares, costs[i].amount - have, WareUse::Construction);
        }
    }

    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const nobUsual* building : buildings.GetBuildings(bld))
            addUsualBuilding(snapshot, *building);
    }

    // Transportmittel für die Lagerträger: jede Art hilft (civ::Haulage::SupplyGear)
    if(civ::usesPorters(world))
    {
        std::vector<GoodType> gears;
        for(const civ::TransportGear& gear : civ::getActiveContent().GetTransportGear())
        {
            // Ein Esel ohne Futter nützt nichts
            if(civ::Haulage::HasFuelFor(player, gear))
                gears.push_back(gear.ware);
        }
        unsigned missing = 0;
        for(nobBaseWarehouse* wh : buildings.GetStorehouses())
        {
            const PorterCrew& crew = *wh->GetPorterCrew();
            unsigned missingHere = crew.GetNumMissingGear(crew.GetNumHired(), world.GetEvMgr().GetCurrentGF());
            for(const GoodType good : gears)
                missingHere -= std::min(missingHere, wh->CountWaresOnTheWay(good));
            missing += missingHere;
        }
        addDemand(snapshot, gears, missing, WareUse::Tool);

        // Futter und Treibstoff: Die Lager nehmen es aus ihrem Bestand (civ::Haulage::SupplyFuel). Für die nächsten 10
        // Minuten soll so viel da sein, wie in den letzten verbraucht wurde, dazu, was jetzt fehlt
        const auto& kinds = civ::getActiveContent().GetFuelKinds();
        for(unsigned kind = 0; kind < kinds.size(); ++kind)
        {
            unsigned needed = 0;
            for(const GoodType good : kinds[kind])
                needed += player.GetEconomyStatistics().GetUsed(good, WareUse::Fuel, civ::BALANCE_MINUTES,
                                                                world.GetEvMgr().GetCurrentGF());
            for(nobBaseWarehouse* wh : buildings.GetStorehouses())
            {
                const PorterCrew& crew = *wh->GetPorterCrew();
                if(helpers::contains_if(crew.GetGear(), [&](const GearItem& item) {
                       const civ::Fuel& fuel = civ::getActiveContent().GetTransportGear(item.ware)->fuel;
                       return fuel.IsNeeded() && fuel.kind == kind && !crew.IsReady(item);
                   }))
                    ++needed;
            }
            addDemand(snapshot, kinds[kind], needed, WareUse::Fuel);
        }
    }

    // Workers no warehouse could send yet: the tool to recruit them
    snapshot.jobsWanted = player.GetNumJobsWanted();
    for(const auto job : helpers::enumRange<Job>())
    {
        if(snapshot.jobsWanted[job] == 0)
            continue;
        const std::vector<GoodType> tools = getRecruitTools(world, job);
        if(!tools.empty())
            addDemand(snapshot, tools, snapshot.jobsWanted[job], WareUse::Tool);
    }

    // Military buildings: coins (only where they are allowed), armor, soldiers
    const bool armorActive = leatheraddon::isAddonActive(world);
    for(const nobMilitary* building : buildings.GetMilitaryBuildings())
    {
        const unsigned present =
          building->GetNumTroops() + building->GetNumOrderedTroops() + building->GetNumTroopsOnMission();
        const unsigned required = building->CalcRequiredNumTroops();
        if(required > present)
            snapshot.openSoldiers += required - present;
        if(building->IsNewBuilt())
            continue;
        const unsigned coins = building->GetNumCoins() + building->GetNumOrderedCoins();
        if(!building->IsGoldDisabled() && building->GetMaxCoinCt() > coins)
            addDemand(snapshot, {GoodType::Coins}, building->GetMaxCoinCt() - coins, WareUse::Military);
        const unsigned armor = building->GetNumArmor() + building->GetNumOrderedArmor();
        if(armorActive && building->IsArmorAllowed() && building->GetMaxArmorCt() > armor)
            addDemand(snapshot, {GoodType::Armor}, building->GetMaxArmorCt() - armor, WareUse::Military);
    }

    // Expeditions being prepared in harbors
    for(const nobHarborBuilding* harbor : buildings.GetHarbors())
    {
        addDemand(snapshot, {GoodType::Boards}, harbor->GetExpeditionBoardsMissing(), WareUse::Construction);
        addDemand(snapshot, {GoodType::Stones}, harbor->GetExpeditionStonesMissing(), WareUse::Construction);
    }

    // Current research (civilization mode): costs not paid yet
    if(civ::isEnabled(world))
    {
        const civ::PlayerResearch& research = player.GetResearch();
        if(const auto current = research.GetCurrent())
        {
            const civ::Technology& tech = world.GetTechTree().get(*current);
            const civ::PlayerResearch::Progress* progress = research.GetProgress(*current);
            for(unsigned i = 0; i < tech.cost.size(); ++i)
            {
                const unsigned paid = progress && i < progress->paid.size() ? progress->paid[i] : 0u;
                if(tech.cost[i].amount > paid)
                    addDemand(snapshot, tech.cost[i].wares, tech.cost[i].amount - paid, WareUse::Research);
            }
        }
    }

    // Wares on their way to a consumer
    for(const Ware* ware : player.GetWares())
    {
        const noBaseBuilding* goal = ware->GetGoal();
        if(goal && !BuildingProperties::IsWareHouse(goal->GetBuildingType()) && ware->type != GoodType::Nothing)
            ++snapshot.inTransit[ware->type];
    }

    bool unlimited = false;
    for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
    {
        unlimited |= warehouse->GetCapacity() == 0;
        snapshot.storageCapacity += warehouse->GetCapacity();
        snapshot.storageLoad += warehouse->GetLoad();
        for(const auto good : civ::getActiveContent().GetGoods())
            snapshot.inWarehouses[good] += warehouse->GetNumRealWares(good);
        for(const auto job : helpers::enumRange<Job>())
            snapshot.inWarehousesPeople[job] += warehouse->GetNumRealFigures(job);
    }
    // Bevölkerung: Wer keine Arbeit hat, wartet zu Hause (im Hauptquartier steht er schon im Inventar)
    for(const auto& dwelling : player.GetPopulation().GetDwellings())
    {
        if(!dwelling->GetWarehouse())
        {
            for(const auto& entry : dwelling->idle)
                snapshot.inWarehousesPeople[entry.first] += entry.second;
        }
    }
    snapshot.freeSettlers =
      civ::usesPopulation(world) ? player.GetPopulation().GetNumFree() : snapshot.inWarehousesPeople[Job::Helper];
    if(unlimited)
        snapshot.storageCapacity = 0;
    return snapshot;
}

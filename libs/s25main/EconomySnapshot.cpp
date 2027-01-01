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
#include "civ/ToolBenefit.h"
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

/// Darf der Spieler etwas bauen, das eine dieser Waren herstellt? Verzichtbarer Treibstoff wie der Wagen eines Esels
/// wird erst verlangt, wenn es ihn geben kann
bool isObtainable(const GamePlayer& player, const std::vector<GoodType>& wares)
{
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    return helpers::contains_if(wares, [&worths](const GoodType good) { return worths.IsObtainable(good); });
}

void addUsualBuilding(EconomySnapshot& snapshot, const GamePlayer& player, const nobUsual& building)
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

    // Futter und Treibstoff für Werkzeuge und Transportmittel
    if(!stopped)
    {
        for(const nobUsual::FuelNeed& need : building.GetFuelNeeds())
        {
            const std::vector<GoodType>& wares = civ::getActiveContent().GetFuelKinds()[need.kind];
            if(!need.isOptional || isObtainable(player, wares))
                addDemand(snapshot, wares, building.GetNumMissingFuel(need), WareUse::Fuel);
        }
    }

    if(!building.HasWorker())
    {
        ++state.withoutWorker;
        return;
    }
    state.productivitySum += building.GetProductivity();
    if(!building.GetToolSlots().empty() && building.GetWorkSpeed() == 0)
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

/// Werkzeuge und Transportmittel (T119 „Nur herstellen, was sich lohnt“): Jeder Platz fragt genau das an, was sich dort
/// am meisten lohnt. Lohnt sich keins, fragt er nichts an, und es entsteht keins. Bis 2026-12-31 fragte er alle an, die
/// hineinpassen, und jedes davon entstand
void addEquipment(EconomySnapshot& snapshot, const GamePlayer& player)
{
    const GameWorld& world = player.GetGameWorld();
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const civ::Content& content = civ::getActiveContent();
    civ::ToolChooser chooser(player, snapshot.inWarehouses);
    // Zuerst Leute, die damit einen Beruf ergreifen: Sie nehmen es sofort. Können sie keins bekommen, fragen sie nach
    // allen, damit der Spieler sieht, was fehlt
    const auto addForJob = [&](const Job job, const unsigned num, std::vector<OpenDemand>& demand) {
        const std::vector<GoodType> tools = content.GetJobTools(job);
        for(unsigned i = 0; i < num && !tools.empty(); ++i)
        {
            const GoodType tool = chooser.ChooseForJob(tools);
            if(tool != GoodType::Nothing)
                chooser.Take(tool);
            demand.push_back({tool == GoodType::Nothing ? tools : std::vector<GoodType>{tool}, 1, WareUse::Tool});
        }
    };
    for(const auto job : helpers::enumRange<Job>())
        addForJob(job, snapshot.jobsWanted[job], snapshot.openDemand);
    // Geologen und Späher ruft der Spieler zu einer Fahne. Ist keiner im Lager und auch kein Werkzeug für einen, geht
    // niemand los, und niemand fragt danach. Deshalb wird das Werkzeug für den nächsten geplant
    for(const Job job : {Job::Geologist, Job::Scout})
        addForJob(job, snapshot.inWarehousesPeople[job] == 0 ? 1u : 0u, snapshot.soonDemand);
    // Zuerst die Plätze, die jetzt eins brauchen: Sie bekommen, was im Lager liegt
    for(const bool isSoon : {false, true})
    {
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld) || content.GetBuildingTools(bld).slots.empty())
                continue;
            for(const nobUsual* building : buildings.GetBuildings(bld))
            {
                if(building->IsProductionStopped())
                    continue;
                const auto& slots = building->GetToolSlots();
                for(unsigned i = 0; i < slots.size(); ++i)
                {
                    const bool needsNow = building->NeedsToolOrder(slots[i]);
                    if(isSoon ? needsNow || !building->NeedsToolOrderIn(slots[i], civ::BALANCE_MINUTES) : !needsNow)
                        continue;
                    const GoodType tool = chooser.Choose(*building, i);
                    if(tool == GoodType::Nothing)
                        continue;
                    chooser.Take(tool);
                    if(isSoon)
                        snapshot.soonDemand.push_back({{tool}, 1, WareUse::Tool});
                    else
                        addDemand(snapshot, {tool}, 1, WareUse::Tool);
                }
            }
        }
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        const unsigned numSlots = static_cast<unsigned>(content.GetBuildingTools(bld).slots.size());
        for(unsigned i = 0; i < numSlots; ++i)
            snapshot.toolsOfNewBuilding[bld].push_back(chooser.Choose(bld, i));
    }

    // Transportmittel für die Leute der Gebäude (T85)
    // Der erste Ochse braucht einen Wagen, sonst holt ihn niemand aus dem Lager (civ::Haulage::CanGetFuelFor). Einmal
    // je Art reicht: Steht er im Gebäude, fragt es selbst
    std::vector<unsigned> missingFuel;
    const auto addMissingFuel = [&](const GoodType good) {
        const civ::TransportGear& gear = *content.GetTransportGear(good);
        if(civ::Haulage::HasFuelFor(player, gear))
            return;
        for(const civ::TransportGear::FuelUse& use : gear.GetFuels())
        {
            const std::vector<GoodType>& wares = content.GetFuelKinds()[use.fuel.kind];
            if(use.isOptional || helpers::contains(missingFuel, use.fuel.kind)
               || helpers::contains_if(wares, [&](const GoodType ware) { return snapshot.inWarehouses[ware] > 0; }))
                continue;
            missingFuel.push_back(use.fuel.kind);
            addDemand(snapshot, wares, 1, WareUse::Fuel);
        }
    };
    const auto addGear = [&](const std::vector<GoodType>& gears, const unsigned missing, const bool isNeeded,
                             const bool isSoon) {
        for(unsigned i = 0; i < missing; ++i)
        {
            const GoodType gear = chooser.ChooseGear(gears, isNeeded);
            if(gear == GoodType::Nothing)
                return;
            chooser.Take(gear);
            if(isSoon)
                snapshot.soonDemand.push_back({{gear}, 1, WareUse::Tool});
            else
                addDemand(snapshot, {gear}, 1, WareUse::Tool);
            addMissingFuel(gear);
        }
    };
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const nobUsual* building : buildings.GetBuildings(bld))
        {
            const unsigned missing = building->GetNumMissingGear();
            if(missing == 0)
                continue;
            std::vector<GoodType> gears = building->GetUsableGear();
            for(const GoodType good : civ::getUsefulGear(world, bld))
            {
                if(!helpers::contains(gears, good)
                   && civ::Haulage::CanGetFuelFor(player, *content.GetTransportGear(good)))
                    gears.push_back(good);
            }
            addGear(gears, missing, false, false);
        }
    }
    if(!civ::usesPorters(world) || content.GetTransportGear().empty())
        return;
    // Für die Lagerträger: jede Art hilft (civ::Haulage::SupplyGear)
    std::vector<GoodType> gears;
    unsigned used = 0;
    for(const civ::TransportGear& gear : content.GetTransportGear())
    {
        // Ein Esel ohne Futter nützt nichts
        if(civ::Haulage::CanGetFuelFor(player, gear))
            gears.push_back(gear.ware);
        used += player.GetEconomyStatistics().GetUsed(gear.ware, WareUse::Tool, civ::BALANCE_MINUTES,
                                                      world.GetEvMgr().GetCurrentGF());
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
    const bool isNeeded = player.GetHaulage().HasTooHeavyWares();
    addGear(gears, missing, isNeeded, false);
    // In der nächsten Bilanzlänge gehen etwa so viele kaputt, wie in der letzten in Gebrauch kamen
    addGear(gears, used, isNeeded, true);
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
            addUsualBuilding(snapshot, player, *building);
    }

    if(civ::usesPorters(world))
    {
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
                const unsigned longest = civ::getActiveContent().GetLongestTrip(true);
                if(helpers::contains_if(crew.GetGear(), [&](const GearItem& item) {
                       return helpers::contains_if(civ::getActiveContent().GetTransportGear(item.ware)->GetFuels(),
                                                   [&](const civ::TransportGear::FuelUse& use) {
                                                       return use.fuel.kind == kind
                                                              && !crew.GetFuel().HasEnough(use.fuel, longest)
                                                              && (!use.isOptional || isObtainable(player, kinds[kind]));
                                                   });
                   }))
                    ++needed;
            }
            addDemand(snapshot, kinds[kind], needed, WareUse::Fuel);
        }
    }

    // Workers no warehouse could send yet: the tool to recruit them. Im Zivilisationsmodus zählt, welches sich lohnt
    // (addEquipment)
    snapshot.jobsWanted = player.GetNumJobsWanted();
    for(const auto job : helpers::enumRange<Job>())
    {
        if(snapshot.jobsWanted[job] > 0 && !civ::isEnabled(world) && !isCustomJob(job) && JOB_CONSTS[job].tool)
            addDemand(snapshot, {*JOB_CONSTS[job].tool}, snapshot.jobsWanted[job], WareUse::Tool);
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
        else if(ware->IsLostWare() && ware->IsWaitingAtFlag() && ware->type != GoodType::Nothing)
            ++snapshot.withoutGoal[ware->type];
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
    if(civ::isEnabled(world))
        addEquipment(snapshot, player);
    return snapshot;
}

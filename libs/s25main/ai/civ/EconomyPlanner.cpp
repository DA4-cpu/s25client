// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ai/civ/EconomyPlanner.h"
#include "EconomyStatistics.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrForeachPt.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "ai/AIInterface.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/civ/CivAI.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobShipYard.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/Guests.h"
#include "civ/Haulage.h"
#include "civ/Herds.h"
#include "civ/InputDistribution.h"
#include "civ/PlaceSurvey.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/SourcesAtPlace.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCharburner.h"
#include "figures/nofCustomPlanter.h"
#include "figures/nofFarmer.h"
#include "figures/nofFarmhand.h"
#include "figures/nofHunter.h"
#include "figures/nofPassiveSoldier.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "pathfinding/PathConditionHuman.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/BQCalculator.h"
#include "world/GameWorld.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/TerrainDesc.h"
#include "gameData/ToolConsts.h"
#include "s25util/Log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <list>
#include <numeric>
#include <set>
#include <sstream>

namespace civai {

namespace {
    using Clock = std::chrono::steady_clock;

    /// Start of the reason when the forecast of the helpers does not allow a building
    constexpr const char* HELPERS_MISSING = "keine Gehilfen";

    /// The report is written to the log every this many GFs (1 game minute)
    constexpr unsigned REPORT_GFS = 1200;

    /// Zielplanung: Dringlichkeit der Aufträge (niedriger steht weiter oben). Je Ziel ein Abschnitt (PlanGoal), darin
    /// je Stufe der Kette 1000 weiter oben (Zulieferer vor Abnehmer). Förster (0,2) und Militärgebäude (0,5) stehen
    /// zwischen dem Baumaterial und den Werkzeugen
    constexpr double GOAL_URGENCY_BASE = -1e9;
    constexpr double GOAL_URGENCY_STEP = 1e6;
    /// Dringlichkeit des Ziels Baumaterial: Vor ihm steht nur die Versorgung der Siedler
    constexpr double MATERIAL_URGENCY = GOAL_URGENCY_BASE + static_cast<double>(PlanGoal::Material) * GOAL_URGENCY_STEP;
    /// So viele Waren, die zu lange an Fahnen warten, zeigen, dass die Träger der Lager nicht nachkommen (2 volle
    /// Fahnen)
    constexpr unsigned OVERLOADED_WAITING_WARES = 16;
    /// Ein Lager lohnt sich nur so weit vom nächsten entfernt (Knoten, wie AIPlayerJH::FindPositionForBuildingAround)
    constexpr unsigned MIN_WAREHOUSE_DISTANCE = 15;
    /// So oft wird neu berechnet, wo ein Ufer zu Fuß erreichbar ist (5 Minuten): Gebäude und Wald versperren Wege
    constexpr unsigned SHORE_MAP_GFS = 6000;
    /// Ab so viel Prozent Füllung erforscht die KI das erste Lagerhaus, wenn sie noch keins bauen darf
    constexpr unsigned STORAGE_RESEARCH_PERCENT = 70;
    /// So lange gilt: Ein guter Platz liegt nur außerhalb der Reichweite der Lagerträger (10 Minuten)
    constexpr unsigned FAR_PLACE_GFS = 12000;
    /// So lange darf eine Baustelle außer Reichweite der Lagerträger stehen (3 Minuten, z. B. nach einem Straßenumbau)
    constexpr unsigned OUT_OF_REACH_GFS = 3600;
    /// Ein Förster deckt einen Holzfäller, wenn er höchstens so weit weg steht (seine Reichweite und etwas mehr)
    constexpr unsigned FORESTER_COVER_DISTANCE = 8;
    /// Walddichte (Stand 2026-12-16), Bäume in der Reichweite eines Holzfällers: Ein neuer Holzfäller mit mindestens so
    /// vielen ist rodend (er fällt den Wald und wird abgerissen, wenn nichts mehr da ist). Darunter „wird der Wald
    /// knapp“: Ein dauerhafter bekommt dann einen Förster, ein rodender kann dauerhaft werden
    constexpr unsigned WOOD_LOW_TREES = 12;
    /// Ein neuer Förster kommt nur an einen Platz mit weniger als so vielen Bäumen in seiner Reichweite
    constexpr unsigned FORESTER_MAX_TREES = 20;
    /// Der Aufstieg rodender Holzfäller wird alle so viele GF geprüft (Bäume wachsen langsam)
    constexpr unsigned PROMOTION_CHECK_GFS = 400;
    /// Höchstens so viele Förster-Aufträge warten gleichzeitig auf ihren Platz
    constexpr unsigned MAX_OPEN_FORESTERS = 2;
    /// Platz des Rodens in der Liste zwischen den Zielen (GetUrgency): nach dem Baumaterial und den Förstern (0,2), vor
    /// der Ausdehnung (0,5)
    constexpr double CLEARING_URGENCY = 0.3;
    /// Ein Förster braucht so viele Setzlinge im Lager, wenn kein Holzfäller neue bringt: Bis sein erster Baum groß ist
    /// und gefällt wird, kommt keiner nach
    constexpr unsigned MIN_SAPLINGS = 6;
    /// Ausdehnung: höchstens so viele Militärbaustellen gleichzeitig (alle Anlässe zusammen)
    constexpr unsigned MAX_EXPANSION_SITES = 2;
    /// Schneller wachsen, wenn Baumaterial übrig ist (F-125, Nutzer 2026-12-22). Der Rest ist gemessen in
    /// Militärgebäuden, für die er reicht (ComputeSpareMilitaryBuildings). Je so viele davon kommt eine
    /// Militärbaustelle mehr dazu, höchstens so viele mehr
    constexpr double SPARE_PER_GROWTH_SITE = 3.;
    constexpr unsigned MAX_GROWTH_SITES = 6;
    /// Die zusätzlichen stehen mindestens so weit von jeder anderen Militärbaustelle weg
    constexpr unsigned GROWTH_SITE_DISTANCE = 12;
    /// Ab so vielen will die KI auch mehr Soldaten: je SPARE_PER_SOLDIER_GOAL das Soldatenziel einmal mehr, höchstens
    /// das MAX_SOLDIER_GROWTH-fache. Beispiel: Rest für 20 Militärgebäude: 1 + 20 ÷ 20 = 2, also 1 statt 0,5 Soldaten
    /// je Minute
    constexpr double SPARE_FOR_SOLDIERS = 10.;
    constexpr double SPARE_PER_SOLDIER_GOAL = 20.;
    constexpr double MAX_SOLDIER_GROWTH = 3.;
    /// Ein Förster ohne Platz für einen Holzfäller wird nach so vielen GF wieder versucht (5 Minuten)
    constexpr unsigned RENEWER_RETRY_GFS = 6000;
    /// Prüfungen von Wegen (CheckWay ohne gemerktes Ergebnis) je Planungsschritt, ab denen auch Ergebnisse mit einem
    /// Kreis gemerkt werden
    constexpr unsigned MAX_WAY_CHECKS = 3000;
    /// Rücklage je Baumaterial ohne Erzeuger (PlanGoals, CheckRules)
    constexpr unsigned MATERIAL_RESERVE = 3;

    std::string wareName(const GoodType good)
    {
        return good == GoodType::Nothing ? std::string("-") : WARE_NAMES[good];
    }

    /// A number of wares for the report: whole numbers without decimals, shares of entries with one
    std::string num(const double value)
    {
        const double rounded = std::round(value * 10.) / 10.;
        std::ostringstream out;
        // Less than 0.05 but not 0 (e.g. a shortage of 0.04): two decimals, it must not look like 0
        if(rounded == 0 && std::abs(value) >= 0.005)
        {
            out.setf(std::ios::fixed);
            out.precision(2);
            out << value;
        } else if(std::abs(rounded - std::round(rounded)) < 1e-9)
            out << std::llround(rounded);
        else
        {
            out.setf(std::ios::fixed);
            out.precision(1);
            out << rounded;
        }
        return out.str();
    }

    std::string wareNames(const std::vector<GoodType>& wares)
    {
        std::string result;
        for(const GoodType good : wares)
            result += (result.empty() ? "" : "/") + wareName(good);
        return result;
    }

    std::string buildingName(const BuildingType bld)
    {
        if(isCustomBuilding(bld))
        {
            if(const civ::CustomBuilding* building = civ::getActiveContent().GetBuilding(bld))
                return building->name;
        }
        return BUILDING_NAMES[bld];
    }

    std::string pointName(const MapPoint pt)
    {
        return "(" + std::to_string(pt.x) + "," + std::to_string(pt.y) + ")";
    }

    unsigned getTotalCost(const BuildingType bld)
    {
        unsigned result = 0;
        for(const CostEntry& entry : BUILDING_COSTS[bld])
            result += entry.amount;
        return result;
    }

    /// Job of the building's worker
    std::optional<Job> getJob(const BuildingType bld)
    {
        if(isCustomBuilding(bld))
            return getCustomJob(getCustomBuildingIdx(bld));
        if(const auto& job = BLD_WORK_DESC[bld].job)
            return *job;
        return std::nullopt;
    }

    /// Take the construction material of the building from `free` (any ware of an entry). Returns false if there is
    /// not enough. `taken` gets what was really there
    bool takeMaterial(AIJH::ConstructionMaterial& free, const BuildingType bld, AIJH::ConstructionMaterial& taken)
    {
        bool enough = true;
        const BuildingCosts costs = AIJH::getMaterialOrder(bld);
        for(const unsigned i : AIJH::getEntryOrder(costs))
        {
            const CostEntry& entry = costs[i];
            int amount = entry.amount;
            for(const GoodType good : entry.wares)
            {
                const int part = std::min(std::max(free[good], 0), amount);
                free[good] -= part;
                taken[good] += part;
                amount -= part;
            }
            enough &= amount <= 0;
        }
        return enough;
    }

    /// Tool kind of the ware (also copper tools ...), nullopt if it is no tool
    std::optional<Tool> getToolOf(const GoodType good)
    {
        for(const auto tool : helpers::enumRange<Tool>())
        {
            if(TOOL_TO_GOOD[tool] == good)
                return tool;
        }
        return civ::getActiveContent().GetToolTypeOf(good);
    }

    std::vector<GoodType> sorted(std::vector<GoodType> wares)
    {
        std::sort(wares.begin(), wares.end());
        wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
        return wares;
    }

    /// Sources harvested from the surface of the map which are used up (trees, stone piles, map objects of lua)
    bool isDeposit(const Source& source)
    {
        return source.kind == SourceKind::Trees || source.kind == SourceKind::StonePiles
               || source.kind == SourceKind::MapObject;
    }

    /// Resources on the map a harvester takes (Nutzer, 2026-11-18: the limit per amount holds for all of them)
    bool isMapResource(const Source& source)
    {
        return isDeposit(source) || source.kind == SourceKind::Ore || source.kind == SourceKind::Fish;
    }

    /// Zeitraum, für den der Planer mit dem Nachwuchs nachwachsender Vorkommen und Fischgründe rechnet: 30 Minuten
    constexpr unsigned REGROW_HORIZON_GFS = 36000;
    /// Einheiten, die in diesem Zeitraum an einem Knoten nachwachsen (regrowGFs je Einheit, 0: keine)
    unsigned getRegrownUnits(const unsigned regrowGFs)
    {
        return regrowGFs > 0 ? REGROW_HORIZON_GFS / regrowGFs : 0u;
    }

    /// Units of the source at the node: a tree 1, a stone pile its stones, a map object of lua its wares, ore and fish
    /// their amount in the ground. Nachwachsende Vorkommen und Fischgründe: ihre volle Menge und dazu, was in
    /// REGROW_HORIZON_GFS nachwächst
    unsigned getSourceUnits(const GameWorldBase& world, const MapPoint pt, const Source& source)
    {
        switch(source.kind)
        {
            // Nur Bäume, die der Holzfäller fällt (nicht die Ananas ohne eigenes Holz, nicht mit verschontem Gast)
            case SourceKind::Trees: return isTreeForWoodcutter(world.GetNO(pt)) ? 1u : 0u;
            case SourceKind::StonePiles:
            {
                const auto* granite = world.GetSpecObj<noGranite>(pt);
                return granite ? granite->GetSize() + 1u : 0u;
            }
            case SourceKind::MapObject:
            {
                // Ein Gast: seine volle Menge auf jedem Wirt, der ihn trägt (er füllt sich wieder)
                if(isGuest(source.index))
                {
                    const civ::GuestList* guests = civ::getHostGuests(world, pt);
                    const civ::CustomMapObject* guest = civ::getActiveContent().GetMapObject(source.index);
                    return guests && guest && guests->Has(source.index) ? guest->sizes : 0u;
                }
                const auto* deposit = world.GetSpecObj<noDeposit>(pt);
                if(!deposit || deposit->GetObjectIdx() != source.index)
                    return 0;
                return deposit->GetLastingAmount() + getRegrownUnits(deposit->GetRegrowGFs());
            }
            case SourceKind::Ore:
            {
                const Resource resources = world.GetNode(pt).resources;
                return resources.getType() == static_cast<ResourceType>(source.index) ? resources.getAmount() : 0u;
            }
            case SourceKind::Fish:
            {
                const unsigned fish = civ::getLastingFish(world, pt);
                const bool regrows = fish > 0 && civ::doFishGroundsRegrow(world);
                return fish + getRegrownUnits(regrows ? civ::getActiveContent().GetFishRegrowGFs() : 0u);
            }
            case SourceKind::None:
            case SourceKind::Water:
            case SourceKind::Animals:
            case SourceKind::Land:
            case SourceKind::Plantable:
            case SourceKind::Breeders: return 0;
        }
        return 0;
    }

    /// Der Anteil eines weiteren Sammlers an den Einheiten eines Knotens, den schon numOthers andere erreichen. Fisch:
    /// Teilen sich mehrere einen Fischgrund, sind die 4 Fische jedes Knotens bald gefangen, und es bleibt, was
    /// nachwächst (Nutzer: „Die KI baut 8 Fischer nebeneinander an kleines Vorkommen“). Beispiel: 14 Knoten, je 1 Fisch
    /// in 5 Minuten, also 84 in 30 Minuten. Eine Fishery fängt in dieser Zeit bis 28: Es reicht für 3, nicht für 7
    double getUnitsShare(const GameWorldBase& world, const Source& source, const unsigned units,
                         const unsigned numOthers)
    {
        const bool regrows = source.kind == SourceKind::Fish && numOthers > 0 && civ::doFishGroundsRegrow(world);
        const unsigned lasting =
          regrows ? std::min(units, getRegrownUnits(civ::getActiveContent().GetFishRegrowGFs())) : units;
        return static_cast<double>(lasting) / (numOthers + 1u);
    }

    const char* causeName(const OrderCause cause)
    {
        switch(cause)
        {
            case OrderCause::Territory: return "Gebiet";
            case OrderCause::Helpers: return "für Gehilfen";
            case OrderCause::Storage: return "Lager voll oder Träger überlastet";
            case OrderCause::Renewal: return "erneuert";
            case OrderCause::Clearing: return "Roden";
            case OrderCause::Goal: return "Ziel";
            case OrderCause::Housing: return "Betten für Siedler";
        }
        return "-";
    }
} // namespace

EconomyPlanner::EconomyPlanner(AIJH::AIPlayerJH& aijh, const CivAI& civAI)
    : aijh_(aijh), player_(aijh.player), civAI_(civAI)
{
    // Reaction time after the level of the AI (the only difference between the levels)
    switch(aijh.GetLevel())
    {
        case AI::Level::Easy: reactionGFs_ = 400; break;
        case AI::Level::Medium: reactionGFs_ = 100; break;
        case AI::Level::Hard: reactionGFs_ = 20; break;
    }
    const EconomyGraph& graph = civAI_.GetGraph();
    forecast_ = std::make_unique<civ::EconomyForecast>(graph);
    const std::vector<Recipe>& recipes = graph.GetRecipes();
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const Recipe& recipe = recipes[i];
        managed_[recipe.building] = true;
        for(const GoodType input : recipe.inputWares)
        {
            consumers_[input].push_back(i);
            hasUse_[input] = true;
        }
    }
    for(const Renewer& renewer : graph.GetRenewers())
        managed_[renewer.building] = true;
    // Gebäudetypen, die pflanzen (für IsFieldPlace; die Spieldaten ändern sich im Spiel nicht)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bld);
        if(work && work->IsPlanter())
            planterTypes_.push_back(bld);
    }

    // Uses besides the input of a building: construction, tools, soldiers, military, research, knowledge media
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    const civ::Content& content = techTree.GetContent();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const CostEntry& entry : BUILDING_COSTS[bld])
        {
            // Die Waren eines Eintrags sind mit GoodType::Nothing aufgefüllt: Nothing liegt hinter dem Feld (vorher
            // wurde dort in den Speicher des nächsten Felds geschrieben)
            for(const GoodType good : entry.wares)
            {
                if(good != GoodType::Nothing)
                    hasUse_[good] = true;
            }
        }
    }
    for(const auto good : civ::getActiveContent().GetGoods())
    {
        if(IsTool(good) || content.GetTransportGear(good))
            hasUse_[good] = true;
    }
    for(const std::vector<GoodType>& wares : civ::getActiveContent().GetRecruitmentWares())
    {
        for(const GoodType good : wares)
            hasUse_[good] = true;
    }
    for(const GoodType good : getMilitaryWares())
        hasUse_[good] = true;
    if(civ::usesPopulation(player_.GetGameWorld()))
    {
        for(const civ::Need& need : content.GetNeeds())
        {
            for(const GoodType good : need.wares)
                hasUse_[good] = true;
        }
    }
    for(unsigned i = 0; i < techTree.size(); ++i)
    {
        for(const civ::TechCost& cost : techTree.get(i).cost)
        {
            for(const GoodType good : cost.wares)
                hasUse_[good] = true;
        }
    }
    for(const GoodType medium : content.GetKnowledgeMedia())
        hasUse_[medium] = true;
    // Dünger der Plantagen (rttr:SetFertilizer)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const InputSlot& slot : BLD_WORK_DESC[bld].inputs)
        {
            if(!slot.fertilizer)
                continue;
            for(const GoodType good : slot.wares)
                hasUse_[good] = true;
        }
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const CostEntry& entry : BUILDING_COSTS[bld])
        {
            for(const GoodType good : entry.wares)
            {
                if(good != GoodType::Nothing)
                    isMaterial_[good] = true;
            }
        }
    }
    RegisterGroups();
}

void EconomyPlanner::RunGF(const unsigned gf)
{
    const unsigned offset = gf + player_.GetPlayerId() * 7;
    // While an order waits for the building site of an order placed for it: checked more often than the reaction time
    if(offset % reactionGFs_ != 0 && !(followUp_ && offset % FOLLOW_UP_GFS == 0))
        return;
    Step();
    if(gf / REPORT_GFS != lastReportMinute_)
    {
        lastReportMinute_ = gf / REPORT_GFS;
        LOG.write("ECONOMY player %u, GF %u:\n%s") % player_.GetPlayerId() % gf % GetReport();
        decisions_.clear();
    }
}

void EconomyPlanner::Step()
{
    const auto start = Clock::now();
    currentGF_ = player_.GetGameWorld().GetEvMgr().GetCurrentGF();
    snapshot_ = takeEconomySnapshot(player_);
    wayCache_.clear();
    maxWayChecks_ = std::max(maxWayChecks_, wayChecks_);
    wayChecks_ = 0;
    chainCache_.clear();
    diagnosisCache_.clear();
    followUp_ = false;
    freeSourceCache_.clear();
    longSourceCache_.clear();
    payOffCache_.clear();
    researchNeeds_.clear();
    haveCache_.clear();
    fixedCostCache_.clear();
    knowledgePriceCache_.clear();
    outputMinutesCache_.clear();
    growthCache_.clear();
    fullProduction_.reset();
    lackingOnSites_.reset();
    ownWorths_.reset();
    earlyPlaced_.clear();
    porterWays_.clear();
    cancelledThisStep_ = false;
    // Ways without a place are tried again when the territory changed or something was researched
    situation_ = ComputeSituation();
    const Situation situation = situation_;
    helpers::erase_if(failedWays_, [&](const FailedWay& way) {
        return situation.HasNewPlaces(way.situation) || way.situation.researched != situation.researched;
    });
    UpdateWorkingBuildings();
    UpdatePlacedOrders();
    UpdatePlanned();
    RecomputeForecast();
    // Zielplanung (2026-12-15): Die Aufträge kommen aus der Zielwirtschaft (PlanGoals). Herstellbar: für die Rücklage
    // an Baumaterial ohne Erzeuger
    UpdateProducible();
    CreateOrders();
    freeMaterial_ = aijh_.GetConstruction().GetFreeConstructionMaterial();
    stepFreeMaterial_ = freeMaterial_;
    reservedMaterial_ = {};
    MarkSelfSolving();
    ProcessList();
    TearDownStarvedWorkshops();
    RemoveSitesOutOfReach();
    // Orders blocked in this step count for nothing from now on, orders no longer blocked count: the forecast of the
    // states the list has now (the report shows both)
    UpdatePlanned();
    RecomputeForecast();
    SendPlannedDemand();
    // Material needed orders wait for: no other building takes it (also not the military buildings of the old AI)
    aijh_.GetConstruction().SetPlannerReservation(reservedMaterial_);
    ++numSteps_;
    lastStepUs_ = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    maxStepUs_ = std::max(maxStepUs_, lastStepUs_);
}

// ---------------------------------------------------------------------------------------------------------------------
// What the AI knows: groups of wares, their state and the state of the buildings

bool EconomyPlanner::IsTool(const GoodType good)
{
    return good != GoodType::Nothing && getToolOf(good).has_value();
}

unsigned EconomyPlanner::GetGroupIdx(std::vector<GoodType> wares, const bool demanded)
{
    wares = sorted(std::move(wares));
    helpers::erase(wares, GoodType::Nothing);
    RTTR_Assert(!wares.empty());
    const auto it = groupIndex_.find(wares);
    if(it != groupIndex_.end())
    {
        groups_[it->second].demanded |= demanded;
        return it->second;
    }
    WareGroup group;
    group.wares = wares;
    group.demanded = demanded;
    const auto idx = static_cast<unsigned>(groups_.size());
    for(const GoodType good : wares)
        groupsOf_[good].push_back(idx);
    groupIndex_.emplace(std::move(wares), idx);
    groups_.push_back(std::move(group));
    return idx;
}

void EconomyPlanner::RegisterGroups()
{
    // Every ware alone (shown in the log, used for its own consumers)
    for(const auto good : civ::getActiveContent().GetGoods())
    {
        if(good != GoodType::Nothing)
            singleGroup_[good] = GetGroupIdx({good}, false);
    }
    // What the consumers take: inputs (each one with all its wares), construction costs, tools of a slot and of a
    // kind, soldier equipment, the wares of the military buildings, research costs, knowledge media
    for(const Recipe& recipe : civAI_.GetGraph().GetRecipes())
    {
        for(const RecipeInput& input : recipe.inputs)
            GetGroupIdx(input.wares, true);
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const CostEntry& entry : BUILDING_COSTS[bld])
            GetGroupIdx(entry.wares, true);
    }
    const civ::Content& content = civ::getActiveContent();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const civ::BuildingTools::Slot& slot : content.GetBuildingTools(bld).slots)
        {
            if(!slot.wares.empty())
                GetGroupIdx(slot.wares, true);
        }
        // The tools of a slot giving work speed (CheckToolsAndHelpers)
        for(const std::vector<GoodType>& wares : EconomyGraph::GetWorkTools(content, bld))
            GetGroupIdx(wares, true);
    }
    helpers::EnumArray<std::vector<GoodType>, Tool> toolKinds;
    for(const auto good : civ::getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        if(const auto kind = getToolOf(good))
            toolKinds[*kind].push_back(good);
    }
    for(const auto tool : helpers::enumRange<Tool>())
    {
        toolKindGroup_[tool] = toolKinds[tool].empty() ? NO_GROUP : GetGroupIdx(toolKinds[tool], true);
    }
    for(const std::vector<GoodType>& wares : content.GetRecruitmentWares())
        GetGroupIdx(wares, true);
    // Transportmittel: für die Lagerträger jedes, für die Gebäude die nützlichen
    if(!content.GetTransportGear().empty())
    {
        // Ohne Futter fragt niemand nach einem Esel (nobUsual::GetUsableGear): beide Gruppen
        const auto addGroups = [&](std::vector<GoodType> gears) {
            if(!gears.empty())
                GetGroupIdx(gears, true);
            helpers::erase_if(gears,
                              [&](const GoodType good) { return !content.GetTransportGear(good)->GetFuels().empty(); });
            if(!gears.empty())
                GetGroupIdx(gears, true);
        };
        std::vector<GoodType> all;
        for(const civ::TransportGear& gear : content.GetTransportGear())
            all.push_back(gear.ware);
        addGroups(all);
        for(const auto bld : helpers::enumRange<BuildingType>())
            addGroups(civ::getUsefulGear(player_.GetGameWorld(), bld));
    }
    for(const std::vector<GoodType>& wares : content.GetFuelKinds())
        GetGroupIdx(wares, true);
    if(civ::usesPopulation(player_.GetGameWorld()))
    {
        for(const civ::Need& need : content.GetNeeds())
        {
            GetGroupIdx(need.wares, true);
            // PlanNeed plant jede Ware einzeln
            for(const GoodType good : need.wares)
                GetGroupIdx({good}, true);
        }
    }
    for(const GoodType good : getMilitaryWares())
        GetGroupIdx({good}, true);
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    for(unsigned i = 0; i < techTree.size(); ++i)
    {
        for(const civ::TechCost& cost : techTree.get(i).cost)
            GetGroupIdx(cost.wares, true);
    }
    for(const GoodType medium : content.GetKnowledgeMedia())
        GetGroupIdx({medium}, true);
}

const WareStatus& EconomyPlanner::GetWareStatus(const GoodType good) const
{
    // Unused ware slots have no group
    static const WareStatus unusedSlot{};
    if(!civ::getActiveContent().IsUsed(good))
        return unusedSlot;
    return groups_[singleGroup_[good]].status;
}

const WareGroup* EconomyPlanner::FindGroup(std::vector<GoodType> wares) const
{
    const auto it = groupIndex_.find(sorted(std::move(wares)));
    return it == groupIndex_.end() ? nullptr : &groups_[it->second];
}

bool EconomyPlanner::WaitsForResources(const Order& order)
{
    // Built as soon as the resources are there: construction material, a builder, a tool, helpers, soldiers. The
    // forecast must see what it asks for (otherwise nothing would make it)
    if(order.state != OrderState::Blocked)
        return false;
    switch(order.retry.kind)
    {
        case RetryCondition::Kind::Material:
        case RetryCondition::Kind::Builder:
        case RetryCondition::Kind::Helpers:
        case RetryCondition::Kind::Tool:
        case RetryCondition::Kind::Soldiers: return true;
        case RetryCondition::Kind::Now:
        case RetryCondition::Kind::Research:
        case RetryCondition::Kind::NoWay:
        case RetryCondition::Kind::NoPlace:
        case RetryCondition::Kind::Input: return false;
    }
    return false;
}

bool EconomyPlanner::IsPlanned(const Order& order)
{
    // Needed and expanding orders ask for their construction material, tools and worker before they are placed. A
    // blocked order exists for no calculation (Nutzer, 2026-11-17): it cannot be built until the situation changes
    // (not researched, no way, no place, limit of its type, storage full, its input missing or kept for another
    // order). An order waiting for resources (material, builder, tool, helpers, soldiers) counts: shown as "wartet".
    // The state is the one of the last step (computed again at the end of a step). Ein Auftrag, der nicht vorankommt
    // (Sackgassen-Analyse), fragt weiter an: Sein Bedarf an Baumaterial, Werkzeug und Gehilfen bestellt deren Erzeuger.
    // Er hält nur nichts fest (ProcessOrder)
    if(order.state == OrderState::Placed)
        return false;
    return order.state != OrderState::Blocked || WaitsForResources(order);
}

void EconomyPlanner::AddPlannedEntry(const OpenDemand& entry, const unsigned orderId)
{
    OpenDemand planned = entry;
    planned.wares = sorted(std::move(planned.wares));
    planned_.push_back(std::move(planned));
    plannedFor_.push_back(orderId);
}

void EconomyPlanner::AddPlanned(const BuildingType bld, const bool withCosts, const bool withTools,
                                const unsigned orderId)
{
    std::vector<OpenDemand> demand;
    if(withCosts)
    {
        for(const CostEntry& entry : BUILDING_COSTS[bld])
            demand.push_back({entry.wares, entry.amount, WareUse::Construction});
    }
    if(withTools && BuildingProperties::IsUsual(bld))
    {
        AddToolDemand(demand, bld);
        AddPlannedWorker(bld, orderId);
    }
    for(const OpenDemand& entry : demand)
        AddPlannedEntry(entry, orderId);
}

void EconomyPlanner::AddPlannedWorker(const BuildingType bld, const unsigned orderId)
{
    // Its worker: one of the job free in a warehouse, otherwise a helper
    if(!BuildingProperties::IsUsual(bld))
        return;
    if(const auto job = getJob(bld))
    {
        if(NeedsHelper(bld))
            plannedHelpers_.push_back(orderId);
        else
            ++workersPlanned_[*job];
    }
}

GoodType EconomyPlanner::GetRecruitTool(const BuildingType bld) const
{
    return civ::getRecruitTool(snapshot_, bld);
}

void EconomyPlanner::AddToolDemand(std::vector<OpenDemand>& demand, const BuildingType bld) const
{
    civ::addToolDemand(snapshot_, demand, bld);
}

void EconomyPlanner::UpdatePlanned()
{
    planned_.clear();
    plannedFor_.clear();
    plannedOrderIds_.clear();
    plannedHelpers_.clear();
    workersPlanned_ = {};
    // No input spaces (Nutzer, 2026-11-17): what a building will use counts as its consumption in the forecast (the
    // coming buildings by the measured value per building of their type, otherwise by the work time).
    // Building sites: the tools and the worker they will ask for. Their construction costs the game asks for (open)
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(unsigned i = snapshot_.buildings[bld].numSites; i > 0; --i)
            AddPlannedWorker(bld, 0);
    }
    // Building sites ordered whose commands are on their way and not on the map yet (also those of the old AI): their
    // construction costs, tools and worker
    const AIJH::AIConstruction& construction = aijh_.GetConstruction();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(unsigned i = construction.GetNumPendingSites(bld); i > 0; --i)
            AddPlanned(bld, true, true, 0);
    }
    // Orders of the list not placed and not blocked, needed and expanding ones: their construction material, tools and
    // worker, in the order of the list. Their inputs count once they are placed (as the consumption of a coming
    // building)
    for(const Order* order : GetList())
    {
        if(!IsPlanned(*order))
            continue;
        AddPlanned(order->building, true, true, order->id);
        plannedOrderIds_.push_back(order->id);
    }
}

void EconomyPlanner::SendPlannedDemand()
{
    // "geplant" for the distribution of all wares, fully (Nutzer, 2026-11-21): the construction costs and tools of the
    // orders of the list not placed, in the order of the list. The game counts the tools of the building sites and the
    // tools in stock itself. Building sites ordered whose commands are on their way are on the map when this command is
    // executed (it is sent with them): then the game asks for their construction costs
    std::vector<civ::PlannedDemand> planned;
    for(unsigned i = 0; i < planned_.size(); ++i)
    {
        const Order* order = plannedFor_[i] != 0 ? Find(plannedFor_[i]) : nullptr;
        if(!order || order->state == OrderState::Placed)
            continue;
        civ::PlannedDemand demand;
        demand.wares = planned_[i].wares;
        helpers::erase(demand.wares, GoodType::Nothing);
        demand.amount = static_cast<uint16_t>(std::min<unsigned>(planned_[i].amount, UINT16_MAX));
        if(!demand.wares.empty() && demand.amount > 0)
            planned.push_back(std::move(demand));
    }
    if(planned != sentPlanned_ && aijh_.GetInterface().SetPlannedDemand(planned))
        sentPlanned_ = std::move(planned);
}

void EconomyPlanner::FinishStatus(WareStatus& status, const std::optional<double> evaluated) const
{
    status.forecast = status.free + status.forecastProduction - status.forecastConsumption;
    // The shares of the entries are no whole numbers, the production of a balance length neither: rounding errors are
    // no shortage (e.g. -30 + 29.99999). Below what the report shows (num: 0.005) it is 0
    if(std::abs(status.forecast) < 0.005)
        status.forecast = 0;
    const double threshold = std::max(static_cast<double>(MIN_STOCK), SURPLUS_FACTOR * status.consumptionPerMinute);
    if(status.forecast < 0)
        status.state = SupplyState::Shortage;
    else if(status.forecast - static_cast<int>(status.startStockLeft) > threshold)
        status.state = SupplyState::Surplus;
    else
        status.state = SupplyState::Normal;
    status.missingPerMinute =
      status.state == SupplyState::Shortage ? -status.forecast / static_cast<double>(BALANCE_MINUTES) : 0.;
    status.evaluated = evaluated.value_or(status.forecast);
    if(std::abs(status.evaluated) < 0.005)
        status.evaluated = 0;
    status.evaluatedShortage = status.evaluated < 0;
    status.evaluatedMissingPerMinute =
      status.evaluatedShortage ? -status.evaluated / static_cast<double>(BALANCE_MINUTES) : 0.;
}

void EconomyPlanner::RecomputeForecast()
{
    // Ways and chains depend on the forecast
    wayCache_.clear();
    chainCache_.clear();
    // What the game asks for and what is planned: every entry is a group a consumer takes (registered if it is new).
    // Tools asked for by workers and tool slots count for the tools of their kind
    const auto isWare = [](const GoodType good) { return good != GoodType::Nothing; };
    for(const std::vector<OpenDemand>* entries : {&snapshot_.openDemand, &planned_})
    {
        for(const OpenDemand& demand : *entries)
        {
            if(demand.purpose != WareUse::Tool && std::any_of(demand.wares.begin(), demand.wares.end(), isWare))
                GetGroupIdx(demand.wares, true);
        }
    }
    ComputeForecast();
    UpdateSoldierStatus();
    UpdateHelperStatus();
}

EconomyPlanner::Diagnosis EconomyPlanner::GetDiagnosis(const nobUsual& building, const Recipe& recipe,
                                                       std::vector<GoodType>& missingInputs) const
{
    const auto cached = diagnosisCache_.find(building.GetPos());
    if(cached != diagnosisCache_.end())
    {
        missingInputs = cached->second.second;
        return cached->second.first;
    }
    // Ein Gebäude mit mehreren Quellen ist erst am Ende, wenn von keiner mehr etwas in Reichweite ist: das Rezept des
    // ganzen Gebäudes
    const Recipe* all = civAI_.GetGraph().FindBuildingRecipe(building.GetBuildingType());
    const Diagnosis result = Diagnose(building, all ? *all : recipe, missingInputs);
    diagnosisCache_[building.GetPos()] = {result, missingInputs};
    return result;
}

double EconomyPlanner::GetMeasuredMinutes() const
{
    // The measured counts are extrapolated to the balance length. Less than a minute at the start of the game counts as
    // one minute: a burst in the first seconds (carriers for the first roads) is no rate per minute
    return std::max(1., player_.GetEconomyStatistics().GetCoveredMinutes(BALANCE_MINUTES, currentGF_));
}

void EconomyPlanner::ComputeForecast()
{
    // The calculation of the game (civ::EconomyForecast, also for the distribution of all wares) with what only the AI
    // knows: its building sites ordered whose commands are on their way and the orders of its list
    civ::EconomyForecast::Extra extra;
    const AIJH::AIConstruction& construction = aijh_.GetConstruction();
    for(const auto bld : helpers::enumRange<BuildingType>())
        extra.pendingSites[bld] = construction.GetNumPendingSites(bld);
    for(unsigned i = 0; i < planned_.size(); ++i)
    {
        const Order* order = plannedFor_[i] != 0 ? Find(plannedFor_[i]) : nullptr;
        extra.planned.push_back({planned_[i].wares, static_cast<civ::Amount>(planned_[i].amount) * civ::AMOUNT_UNIT,
                                 order && order->state != OrderState::Placed,
                                 planned_[i].purpose == WareUse::Construction});
    }
    extra.diagnose = [this](const nobUsual& building, const Recipe& recipe) {
        std::vector<GoodType> missing;
        return GetDiagnosis(building, recipe, missing);
    };
    extra.counts = [this](const BuildingType bld) { return managed_[bld]; };
    const auto toDouble = [](const civ::Amount amount) { return static_cast<double>(amount) / civ::AMOUNT_UNIT; };
    // The evaluation of shortages: all construction costs (open and planned) x BUILDING_MATERIAL_FACTOR. Then the
    // forecast with everything counted fully (the state of forecast_ afterwards)
    static_assert(BUILDING_MATERIAL_FACTOR >= 0. && BUILDING_MATERIAL_FACTOR <= 1.);
    const auto share = static_cast<uint32_t>(std::lround(BUILDING_MATERIAL_FACTOR * civ::CONSTRUCTION_SHARE_FULL));
    extra.constructionShare = share;
    forecast_->Compute(player_, currentGF_, snapshot_, extra);
    std::vector<double> evaluated(groups_.size());
    for(unsigned i = 0; i < groups_.size(); ++i)
        evaluated[i] = toDouble(forecast_->GetGroup(groups_[i].wares).forecast);
    if(share != civ::CONSTRUCTION_SHARE_FULL)
    {
        extra.constructionShare = civ::CONSTRUCTION_SHARE_FULL;
        forecast_->RecomputeStatuses(player_, snapshot_, extra);
    }
    for(unsigned i = 0; i < groups_.size(); ++i)
    {
        WareGroup& group = groups_[i];
        const civ::ForecastStatus core = forecast_->GetGroup(group.wares);
        WareStatus status;
        status.stock = core.stock;
        status.balance = core.balance;
        status.consumptionPerMinute = toDouble(core.consumptionPerMinute);
        status.openDemand = toDouble(core.openDemand);
        status.inTransit = core.inTransit;
        status.onTheWay = toDouble(core.onTheWay);
        status.planned = toDouble(core.planned);
        status.plannedByOrders = toDouble(core.plannedByOrders);
        status.free = toDouble(core.free);
        status.missing = toDouble(core.missing);
        status.startStockLeft = core.startStockLeft;
        status.forecastProduction = toDouble(core.production);
        status.forecastConsumption = toDouble(core.consumption);
        FinishStatus(status, evaluated[i]);
        group.status = status;
    }
}

void EconomyPlanner::UpdateSoldierStatus()
{
    // Soldiers count like a ware: the stock in the warehouses, made by recruiting, used when they leave for a military
    // building, asked for by the military buildings
    const EconomyStatistics& stats = player_.GetEconomyStatistics();
    const double coveredMinutes = GetMeasuredMinutes();
    WareStatus status;
    for(const Job job : SOLDIER_JOBS)
        status.stock += snapshot_.inWarehousesPeople[job];
    const unsigned created = stats.GetSoldiersCreated(BALANCE_MINUTES, currentGF_);
    const unsigned used = stats.GetSoldiersUsed(BALANCE_MINUTES, currentGF_);
    status.balance = static_cast<int>(created) - static_cast<int>(used);
    status.consumptionPerMinute = used / coveredMinutes;
    status.forecastProduction = created / coveredMinutes * BALANCE_MINUTES;
    status.forecastConsumption = used / coveredMinutes * BALANCE_MINUTES;
    status.openDemand = snapshot_.openSoldiers;
    status.free = static_cast<double>(status.stock) - status.openDemand;
    FinishStatus(status);
    soldiers_ = status;
}

void EconomyPlanner::UpdateHelperStatus()
{
    // Helpers like a ware: in the warehouses, requested by the workers no warehouse could send yet and by the coming
    // buildings and orders whose worker must be recruited, created by the warehouses, used for soldiers and carriers
    // (workers are requested before)
    const EconomyStatistics& stats = player_.GetEconomyStatistics();
    const double coveredMinutes = GetMeasuredMinutes();
    WareStatus status;
    status.stock = snapshot_.freeSettlers;
    for(const auto job : helpers::enumRange<Job>())
        status.openDemand += snapshot_.jobsWanted[job];
    for(const unsigned orderId : plannedHelpers_)
    {
        ++status.planned;
        if(orderId != 0)
        {
            const Order* order = Find(orderId);
            if(order && order->state != OrderState::Placed)
                ++status.plannedByOrders;
        }
    }
    const unsigned created = stats.GetHelpersCreated(BALANCE_MINUTES, currentGF_);
    const unsigned used = stats.GetHelpersUsed(BALANCE_MINUTES, currentGF_);
    const unsigned forJobs = stats.GetHelpersForJobs(BALANCE_MINUTES, currentGF_);
    const unsigned usedOther = used > forJobs ? used - forJobs : 0u;
    status.balance = static_cast<int>(created) - static_cast<int>(used);
    status.consumptionPerMinute = usedOther / coveredMinutes;
    status.forecastProduction = created / coveredMinutes * BALANCE_MINUTES;
    status.forecastConsumption = usedOther / coveredMinutes * BALANCE_MINUTES;
    status.free = static_cast<double>(status.stock) - status.openDemand - status.planned;
    FinishStatus(status);
    helpers_ = status;
}

void EconomyPlanner::UpdateWorkingBuildings()
{
    // Finished and working buildings are measured by the game (civ::EconomyForecast, finish and worker GF of the
    // buildings)
    // Clearing woodcutters: marked in the game (savegame). Marks of woodcutters that are gone are removed
    const GameWorldBase& world = player_.GetGameWorld();
    const AIJH::AIConstruction& construction = aijh_.GetConstruction();
    const auto isWoodcutter = [&](const MapPoint pt) {
        const auto* building = world.GetSpecObj<noBaseBuilding>(pt);
        return building && building->GetPlayer() == player_.GetPlayerId()
               && building->GetBuildingType() == BuildingType::Woodcutter;
    };
    for(const MapPoint pt : player_.GetClearingWoodcutters())
    {
        if(!isWoodcutter(pt) && !construction.IsSitePending(pt))
            aijh_.GetInterface().SetClearingWoodcutter(pt, false);
    }
    // Made woodcutters for good: until the mark is removed in the game or the woodcutter is gone
    helpers::erase_if(unclearingPending_,
                      [&](const MapPoint pt) { return !player_.IsClearingWoodcutter(pt) || !isWoodcutter(pt); });
    // Neu rodend: bis die Markierung im Spiel steht oder die Baustelle nicht mehr kommt
    helpers::erase_if(clearingPending_, [&](const MapPoint pt) {
        return player_.IsClearingWoodcutter(pt) || (!isWoodcutter(pt) && !construction.IsSitePending(pt));
    });
    // Sites placed by the planner: forgotten when the building or site is gone
    for(auto it = placements_.begin(); it != placements_.end();)
    {
        const auto* building = world.GetSpecObj<noBaseBuilding>(it->first);
        const bool there = building && building->GetPlayer() == player_.GetPlayerId()
                           && building->GetBuildingType() == it->second.building;
        it = (there || construction.IsSitePending(it->first)) ? std::next(it) : placements_.erase(it);
    }
}

double EconomyPlanner::ProducedPerBuilding(const BuildingType bld, const GoodType good) const
{
    return static_cast<double>(forecast_->ProducedPerBuilding(bld, good)) / civ::AMOUNT_UNIT;
}

double EconomyPlanner::UsedPerBuilding(const BuildingType bld, const GoodType good) const
{
    return static_cast<double>(forecast_->UsedPerBuilding(bld, good)) / civ::AMOUNT_UNIT;
}

double EconomyPlanner::OutputPerWorkingMinute(const BuildingType bld) const
{
    return static_cast<double>(forecast_->OutputPerWorkingMinute(bld)) / civ::AMOUNT_UNIT;
}

namespace {
    /// Does the status suffice for one more consumer which uses `perMinute` of it?
    bool statusSuffices(const WareStatus& status, const double perMinute)
    {
        // A surplus lies there because consumers are missing: it suffices for one more. Otherwise the forecast must
        // cover what the new building uses in one balance length by its work time
        if(status.state == SupplyState::Surplus)
            return true;
        return status.forecast - perMinute * EconomyPlanner::BALANCE_MINUTES >= 0;
    }
} // namespace

bool EconomyPlanner::InputSuffices(const GoodType input, const Recipe& consumer) const
{
    // What one more building of the type uses: the measured value per building, as it counts in the forecast once the
    // building is placed. Ein Selbstversorger braucht die Ware nicht aus den Lagern: Er stellt sie selbst her und kann
    // ohne sie anfangen (wo, prüfen CheckWay und IsPlaceValid mit NeedsPlantsToStart)
    return statusSuffices(GetWareStatus(input), UsedPerBuilding(consumer.building, input))
           || MakesOwnInput(consumer, input);
}

bool EconomyPlanner::MakesOwnInput(const Recipe& recipe, const GoodType good) const
{
    return makesOwnInput(recipe, good, [this](const unsigned tech) {
        return player_.GetResearch().IsResearched(static_cast<civ::TechIdx>(tech));
    });
}

bool EconomyPlanner::NeedsPlantsToStart(const Recipe& recipe) const
{
    // Ein Eingang mit einer Ware, die das Gebäude selbst herstellt, und keine Ware dieses Eingangs reicht aus den
    // Lagern. Beispiel: Die Papyrusfarm braucht PapyrusSeed, die Lager haben keines: Sie muss erst eine Papyruspflanze
    // ernten.
    // Mindestens 1 Stück muss daliegen: Eine Farm mit mehreren Pflanzen, die nur KangarooGrass anbaut, verbraucht kein
    // WheatSeed, und ein leeres Lager reichte dann für „0 je Minute“. Die KI baute deshalb GrainFarms für Wheat und
    // eine Eselzucht dazu, und nie kam Weizen an
    for(const RecipeInput& input : recipe.inputs)
    {
        const bool own = std::any_of(input.wares.begin(), input.wares.end(),
                                     [&](const GoodType good) { return MakesOwnInput(recipe, good); });
        if(!own)
            continue;
        const bool inStock = std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
            return snapshot_.inWarehouses[good] > 0
                   && statusSuffices(GetWareStatus(good), UsedPerBuilding(recipe.building, good));
        });
        if(!inStock)
            return true;
    }
    return false;
}

bool EconomyPlanner::NeedsBreedersToStart(const Recipe& recipe) const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(recipe.building);
    return work && work->capture
           && snapshot_.inWarehouses[work->capture->breeds[recipe.breed].ware] < work->capture->count;
}

Source EconomyPlanner::GetNeededSource(const Recipe& recipe) const
{
    if(NeedsBreedersToStart(recipe))
        return {SourceKind::Breeders, makeBreederIndex(recipe.building, recipe.breed)};
    // Index der Anbaufläche = Index des Kartenobjekts
    if(NeedsPlantsToStart(recipe))
        return {SourceKind::MapObject, recipe.source.index};
    return recipe.source;
}

bool EconomyPlanner::IsToolMaker(const Recipe& recipe)
{
    return !recipe.outputs.empty() && std::all_of(recipe.outputs.begin(), recipe.outputs.end(), IsTool);
}

bool EconomyPlanner::IsMultiProduct(const Recipe& recipe)
{
    // Several products chosen by the distribution of all wares (not knowledge media: they follow the research). Der
    // Holzfäller hat seit den Baumarten ein Produkt je Holzart, wählt es aber nicht: Er bringt das Holz des Baums, den
    // er fällt. Ihn begrenzen die Bäume, nicht die Wahl der Gesamtverteilung, also gilt Regel A für ihn nicht (L1)
    return recipe.outputs.size() > 1u && !civ::getActiveContent().IsKnowledgeMedium(recipe.outputs.front())
           && recipe.source.kind != SourceKind::Trees;
}

bool EconomyPlanner::InputSlotSuffices(const RecipeInput& input, const Recipe& recipe, const GoodType given) const
{
    if(helpers::contains(input.wares, given))
        return true;
    if(input.wares.size() == 1u)
        return InputSuffices(input.wares.front(), recipe);
    if(std::any_of(input.wares.begin(), input.wares.end(),
                   [&](const GoodType good) { return MakesOwnInput(recipe, good); }))
        return true;
    // Several wares: the group of all of them
    const WareGroup* group = FindGroup(input.wares);
    double used = 0;
    for(const GoodType good : input.wares)
        used += UsedPerBuilding(recipe.building, good);
    return group && statusSuffices(group->status, used);
}

bool EconomyPlanner::InputsSuffice(const Recipe& recipe, const GoodType given) const
{
    return std::all_of(recipe.inputs.begin(), recipe.inputs.end(),
                       [&](const RecipeInput& input) { return InputSlotSuffices(input, recipe, given); });
}

PlanType EconomyPlanner::TypeOf(const Recipe& recipe) const
{
    return civAI_.GetGraph().GetPlanType(recipe);
}

bool EconomyPlanner::HasSourceAt(const Recipe& recipe, const MapPoint pt) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    if(const civ::LuaWork* farm = civ::getActiveContent().GetLuaWork(recipe.building); farm && farm->HasSeveralBreeds())
    {
        // Hof: Er hält die Art schon oder kann hier mit ihr anfangen
        const auto* building = world.GetSpecObj<nobUsual>(pt);
        const std::optional<unsigned> breed = building ? building->GetBreed() : std::nullopt;
        return breed ? *breed == recipe.breed :
                       civ::canStartBreed(world, player_.GetPlayerId(), pt, *farm->capture,
                                          farm->capture->breeds[recipe.breed]);
    }
    if(recipe.source.kind != SourceKind::Plantable)
        return recipe.reach == 0 || MapProfile::CountSourceNodes(world, pt, recipe.reach, recipe.source) > 0;
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(recipe.building);
    return !work
           || world.CheckPointsInRadius(
             pt, work->plantRadius,
             [&](const MapPoint node, unsigned) {
                 return nofCustomPlanter::GrowsNaturallyAt(world, node, recipe.source.index);
             },
             false);
}

int EconomyPlanner::GetGroupAt(const BuildingType bld, const MapPoint pt) const
{
    const EconomyGraph& graph = civAI_.GetGraph();
    if(!graph.HasSeveralSources(bld))
        return -1;
    // Hof: die Art, die er hält. Ohne Tiere zählt er für die, für die er gebaut wurde
    if(const auto* farm = player_.GetGameWorld().GetSpecObj<nobUsual>(pt); farm && farm->GetBuildingType() == bld)
    {
        const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bld);
        const std::optional<unsigned> breed = farm->GetBreed();
        for(const unsigned idx : graph.GetRecipesOf(bld))
        {
            const Recipe& group = graph.GetRecipes()[idx];
            if(work && work->HasSeveralBreeds() && breed && group.breed == *breed)
                return static_cast<int>(group.planGroup);
        }
    }
    GroupAt& entry = groupAt_[pt];
    if(entry.gf != 0 && entry.building == bld && entry.gf + SOURCE_CHECK_GFS > currentGF_)
        return entry.group;
    entry.gf = std::max(1u, currentGF_);
    entry.building = bld;
    const auto placed = placedGroups_.find(pt);
    const int wanted = placed != placedGroups_.end() && placed->second.building == bld ? placed->second.group : -1;
    const Recipe* recipe = graph.FindPlanRecipe(PlanType(bld, wanted));
    if(wanted >= 0 && recipe && HasSourceAt(*recipe, pt))
        entry.group = wanted;
    else
    {
        // Die Quelle, für die es gebaut wurde, ist zu Ende (oder das Spiel ist geladen): die, von der am meisten da
        // ist. Pflanzen: die, die dort am besten wächst
        entry.group = std::max(wanted, 0);
        unsigned most = 0;
        const std::vector<uint8_t> growth = civ::findPlantGrowthAt(player_.GetGameWorld(), bld, pt, true);
        for(const unsigned idx : graph.GetRecipesOf(bld))
        {
            const Recipe& group = graph.GetRecipes()[idx];
            if(group.planGroup != group.group)
                continue;
            unsigned amount;
            if(group.reach > 0)
                amount = MapProfile::CountSourceNodes(player_.GetGameWorld(), pt, group.reach, group.source);
            else if(group.source.kind == SourceKind::Plantable && group.group < growth.size())
                amount = growth[group.group];
            else
                amount = HasSourceAt(group, pt) ? 1u : 0u;
            if(amount > most)
            {
                most = amount;
                entry.group = static_cast<int>(group.group);
            }
        }
    }
    return entry.group;
}

unsigned EconomyPlanner::CountComing(const PlanType& type) const
{
    if(type.group < 0)
        return snapshot_.buildings[type.building].numSites + aijh_.GetConstruction().GetNumPendingSites(type.building);
    unsigned result = 0;
    for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
    {
        if(site->GetBuildingType() == type.building && GetGroupAt(type.building, site->GetPos()) == type.group)
            ++result;
    }
    // Bestellt: Der Befehl ist unterwegs, die Baustelle steht noch nicht
    const GameWorldBase& world = player_.GetGameWorld();
    for(const Order& order : orders_)
    {
        if(order.state == OrderState::Placed && order.Type() == type
           && aijh_.GetConstruction().IsSitePending(order.placedAt)
           && !world.GetSpecObj<noBaseBuilding>(order.placedAt))
            ++result;
    }
    return result;
}

unsigned EconomyPlanner::GetNumBuildings(const PlanType& type) const
{
    const auto& buildings = player_.GetBuildingRegister().GetBuildings(type.building);
    if(type.group < 0)
        return static_cast<unsigned>(buildings.size()) + CountComing(type);
    return static_cast<unsigned>(std::count_if(
             buildings.begin(), buildings.end(),
             [&](const nobUsual* building) { return GetGroupAt(type.building, building->GetPos()) == type.group; }))
           + CountComing(type);
}

Situation EconomyPlanner::GetSituation() const
{
    return situation_;
}

Situation EconomyPlanner::ComputeSituation() const
{
    Situation result;
    result.land = player_.GetStatisticCurrentValue(StatisticType::Country);
    result.researched = player_.GetResearch().GetNumResearched();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    result.warehouses = static_cast<unsigned>(buildings.GetStorehouses().size());
    result.buildings = static_cast<unsigned>(buildings.GetBuildingSites().size())
                       + static_cast<unsigned>(buildings.GetMilitaryBuildings().size());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(BuildingProperties::IsUsual(bld))
            result.buildings += static_cast<unsigned>(buildings.GetBuildings(bld).size());
    }
    return result;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ways to a ware and the choice between them

namespace {
    /// Order of the ways: not blocked, more producers can be placed, no missing construction material, fewest new
    /// buildings, uses a surplus, highest measured output per building, lowest construction costs
    template<class T_Way>
    bool isBetterWay(const T_Way& lhs, const T_Way& rhs)
    {
        if(lhs.blocked != rhs.blocked)
            return !lhs.blocked;
        if(lhs.canAdd != rhs.canAdd)
            return lhs.canAdd;
        if(lhs.lacksMaterial != rhs.lacksMaterial)
            return !lhs.lacksMaterial;
        if(lhs.numNew != rhs.numNew)
            return lhs.numNew < rhs.numNew;
        if(lhs.usesSurplus != rhs.usesSurplus)
            return lhs.usesSurplus;
        if(lhs.output != rhs.output)
            return lhs.output > rhs.output;
        return lhs.cost < rhs.cost;
    }
} // namespace

EconomyPlanner::WayCheck EconomyPlanner::CheckWay(const unsigned recipeIdx, const GoodType good, const unsigned depth,
                                                  const GoodType given)
{
    const auto key = std::make_tuple(recipeIdx, good, given);
    const auto cached = wayCache_.find(key);
    if(cached != wayCache_.end())
        return cached->second;

    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[recipeIdx];
    WayCheck result;
    result.recipe = recipeIdx;
    result.cost = getTotalCost(recipe.building);
    // Mehrere Gruppen: Wie oft das Gebäude diese Gruppe bisher gewählt hat, sagt nichts darüber, was sie schafft
    result.output = recipe.numGroups > 1u  ? PlanOutputPerBuilding(recipe, good, {good}) :
                    IsMultiProduct(recipe) ? OutputPerWorkingMinute(recipe.building) :
                                             ProducedPerBuilding(recipe.building, good);

    // Ein Gebäude, das die Ware selbst als Eingang nimmt, ist kein Weg zu ihr. Beispiel: Die Papyrusfarm sät je Pflanze
    // ein PapyrusSeed und bekommt bei der Ernte eines zurück. Eine weitere Papyrusfarm deckt ihren eigenen Bedarf, aber
    // keinen Mangel an PapyrusSeed. Was die stehenden darüber hinaus herstellen (Ernte wilder Pflanzen), bekommen
    // andere Verbraucher: ein Weg ohne neues Gebäude, wenn sie in der Bilanzzeit davon hergestellt haben
    if(helpers::contains(recipe.inputWares, good))
    {
        result.reason = buildingName(recipe.building) + " verbraucht " + wareName(good) + " selbst";
        if(player_.GetEconomyStatistics().GetProducedBy(recipe.building, good, BALANCE_MINUTES, currentGF_) > 0)
        {
            result.blocked = false;
            result.canAdd = false;
            result.numNew = 0;
        }
        wayCache_[key] = result;
        return result;
    }
    const bool failed = helpers::contains_if(failedWays_, [&](const FailedWay& way) {
        return !way.longSource && way.ware == good && way.type == TypeOf(recipe);
    });
    // Ein Selbstversorger ohne Vorrat seines Eingangs braucht die Pflanzen seiner Art im Gebiet, nicht nur Anbaufläche
    const Source source = GetNeededSource(recipe);
    const bool sourceThere = source.kind == SourceKind::None || civAI_.GetMap().GetTotalOwned().GetAmount(source) > 0;
    // A loop (the ware is needed to make one of its own inputs) is no way
    if(helpers::contains(checking_, good))
    {
        ++numLoops_;
        result.reason = wareName(good) + " im Kreis";
        return result; // Depends on the wares being checked: not cached
    }
    if(failed && GetNumBuildings(TypeOf(recipe)) > 0)
    {
        // No place for another one, but the existing ones make the ware: a way, only no new building
        result.blocked = false;
        result.canAdd = false;
        result.numNew = 0;
        result.reason = buildingName(recipe.building) + ": kein Bauplatz";
        wayCache_[key] = result;
        return result;
    }
    if(failed || !sourceThere || !player_.IsBuildingEnabled(recipe.building))
    {
        result.reason = failed       ? buildingName(recipe.building) + ": kein Bauplatz" :
                        !sourceThere ? "nicht im Gebiet: " + civAI_.GetGraph().GetSourceName(source) :
                                       buildingName(recipe.building) + " nicht erforscht";
        // The source is on the map, only outside the territory: a military building can get it
        if(!failed && !sourceThere && player_.IsBuildingEnabled(recipe.building)
           && civAI_.GetMap().GetTotal().GetAmount(source) > 0)
        {
            result.outside = true;
            result.outsideBuilding = recipe.building;
            result.outsideWare = good;
            result.outsideSource = source;
            result.outsideAll.push_back({recipe.building, good, source});
        }
        wayCache_[key] = result;
        return result;
    }
    // L2: Ein weiterer Sammler ist nur ein Weg, wenn er im Gebiet etwas von seiner Quelle bekommen kann (dieselbe Regel
    // wie die Platzsuche, UNITS_PER_HARVESTER). Sonst wie „kein Bauplatz": Die vorhandenen stellen weiter her, es kommt
    // keiner dazu. Beispiel: Das einzige Torfvorkommen liegt in Reichweite eines DiggingPit, ein zweiter bekäme 8 ÷
    // 2 = 4 von 28 Einheiten
    if(UsesFreeSource(recipe))
    {
        const FreeSourceInfo& info = GetFreeSource(recipe);
        if(!info.free)
        {
            if(info.freeNodes > 0 || info.sharedUnits >= UNITS_PER_HARVESTER)
            {
                result.reason = buildingName(recipe.building) + ": kein " + civAI_.GetGraph().GetSourceName(source)
                                + ", das seine Kosten einbringt (nötig " + num(info.payOff)
                                + " Einheiten, beieinander höchstens " + num(info.bestUnits) + ")";
            } else
            {
                result.reason = buildingName(recipe.building) + ": kein freies "
                                + civAI_.GetGraph().GetSourceName(source) + " (" + std::to_string(info.nodes)
                                + " Knoten im Gebiet, " + std::to_string(info.harvesters) + " Sammler erreichen sie)";
            }
            // Mehr davon liegt außerhalb des Gebiets: ein Militärgebäude kann es holen
            if(civAI_.GetMap().GetTotal().GetAmount(source) > civAI_.GetMap().GetTotalOwned().GetAmount(source))
            {
                result.outside = true;
                result.outsideBuilding = recipe.building;
                result.outsideWare = good;
                result.outsideSource = source;
                result.outsideAll.push_back({recipe.building, good, source});
            }
            if(GetNumBuildings(TypeOf(recipe)) > 0)
            {
                result.blocked = false;
                result.canAdd = false;
                result.numNew = 0;
            }
            wayCache_[key] = result;
            return result;
        }
    }
    result.blocked = false;
    result.numNew = 1;
    const unsigned loopsBefore = numLoops_;
    // Ein Ergebnis mit einem Kreis hängt davon ab, welche Waren gerade geprüft werden. Merken darf man es trotzdem,
    // wenn es ein Weg ohne fehlendes Baumaterial ist: Ein Kreis streicht nur Möglichkeiten, er erfindet keine.
    // Gesperrte Wege mit Kreis werden neu geprüft, bis im Schritt MAX_WAY_CHECKS Prüfungen erreicht sind; danach werden
    // auch sie gemerkt. Sonst wächst die Zahl der Prüfungen ohne Grenze (2026-12-22: Fehlt alles Baumaterial, führte
    // jedes der 14 Baumaterialien wieder zu allen anderen, und ein Planungsschritt dauerte Sekunden)
    ++wayChecks_;
    const auto canCache = [&]() {
        return numLoops_ == loopsBefore || (!result.blocked && !result.lacksMaterial) || wayChecks_ > MAX_WAY_CHECKS;
    };
    checking_.push_back(good);
    // Zielplanung: Das Gebäude kann nur gebaut werden, wenn es jedes Baumaterial gibt: im Lager, von einem Gebäude, das
    // es herstellt, oder auf einem Weg, der ohne dieses Gebäude auskommt. Beispiel: Der Brunnen kostet Rope; gibt es
    // keins, stellt keiner welches her und führt jeder Weg zu Rope über Wasser, ist der Brunnen kein Weg zu Wasser
    // (der Kreis: Rope ← Fasern ← Wolle ← Wasser ← Brunnen ← Rope)
    for(const CostEntry& entry : BUILDING_COSTS[recipe.building])
    {
        unsigned stock = 0;
        bool made = false;
        for(const GoodType ware : entry.wares)
        {
            if(ware == GoodType::Nothing)
                continue;
            stock += snapshot_.inWarehouses[ware];
            made |= producible_[ware];
        }
        if(stock >= entry.amount || made)
            continue;
        result.lacksMaterial = true;
        bool possible = false;
        for(const GoodType ware : entry.wares)
        {
            if(ware == GoodType::Nothing || possible)
                continue;
            const std::vector<WayCheck> ways = RankProducers(ware, depth + 1);
            possible = !ways.empty() && !ways.front().blocked;
        }
        if(possible)
            continue;
        std::vector<GoodType> wares = entry.wares;
        helpers::erase(wares, GoodType::Nothing);
        result.blocked = true;
        result.reason = buildingName(recipe.building) + ": Baumaterial " + wareNames(wares)
                        + " fehlt, und es gibt keinen Weg dazu ohne dieses Gebäude";
        // Die vorhandenen stellen die Ware weiter her: ein Weg, nur kein neues Gebäude
        if(GetNumBuildings(TypeOf(recipe)) > 0)
        {
            result.blocked = false;
            result.canAdd = false;
            result.numNew = 0;
        }
        checking_.pop_back();
        if(canCache())
            wayCache_[key] = result;
        return result;
    }
    std::string inputReason;
    // Ergebnis: möglich, neue Gebäude, braucht fehlendes Baumaterial
    const auto inputCost = [&](const GoodType input) -> std::tuple<bool, unsigned, bool> {
        if(input == given || InputSuffices(input, recipe))
            return {true, 0u, false};
        const std::vector<WayCheck> ways = RankProducers(input, depth + 1);
        if(ways.empty() || ways.front().blocked)
        {
            // Jede Quelle außerhalb, über die ein Erzeuger des Eingangs möglich würde
            for(const WayCheck& way : ways)
            {
                for(const WayCheck::OutsideSource& entry : way.outsideAll)
                {
                    if(!helpers::contains_if(result.outsideAll, [&](const WayCheck::OutsideSource& other) {
                           return sameSource(other.source, entry.source);
                       }))
                        result.outsideAll.push_back(entry);
                }
            }
            if(inputReason.empty())
            {
                inputReason = "kein Weg zu " + wareName(input);
                if(!ways.empty())
                    inputReason += " (" + ways.front().reason + ")";
                if(!ways.empty() && ways.front().outside)
                {
                    result.outside = true;
                    result.outsideBuilding = ways.front().outsideBuilding;
                    result.outsideWare = ways.front().outsideWare;
                    result.outsideSource = ways.front().outsideSource;
                }
            }
            result.missingInputs.push_back(input);
            return {false, 0u, false};
        }
        return {true, ways.front().numNew, ways.front().lacksMaterial};
    };
    for(const GoodType input : recipe.inputWares)
    {
        // Ein Eingang, den das Gebäude selbst herstellt, wird durch es nicht weniger (L9: die ReedFarm bekommt ihr
        // ReedSeed bei der Ernte zurück)
        if(input != given && GetWareStatus(input).state == SupplyState::Surplus && !ProducesWare(recipe, input))
            result.usesSurplus = true;
    }
    for(const RecipeInput& input : recipe.inputs)
    {
        if(input.wares.size() == 1u)
        {
            const auto [possible, numNew, lacks] = inputCost(input.wares.front());
            if(!possible)
                result.blocked = true;
            result.numNew += numNew;
            result.lacksMaterial |= possible && lacks;
        } else if(!InputSlotSuffices(input, recipe, given))
        {
            // Several wares: the cheapest
            const std::size_t numMissingBefore = result.missingInputs.size();
            const std::size_t numOutsideBefore = result.outsideAll.size();
            const std::string reasonBefore = inputReason;
            // Die beste Ware des Platzes: ohne fehlendes Baumaterial, dann die wenigsten neuen Gebäude
            unsigned best = std::numeric_limits<unsigned>::max();
            bool bestLacks = true;
            for(const GoodType good : input.wares)
            {
                const auto [possible, numNew, lacks] = inputCost(good);
                if(possible
                   && (best == std::numeric_limits<unsigned>::max() || (bestLacks && !lacks)
                       || (bestLacks == lacks && numNew < best)))
                {
                    best = numNew;
                    bestLacks = lacks;
                }
            }
            if(best == std::numeric_limits<unsigned>::max())
                result.blocked = true;
            else
            {
                result.lacksMaterial |= bestLacks;
                result.numNew += best;
                result.missingInputs.resize(numMissingBefore);
                result.outsideAll.resize(numOutsideBefore);
                inputReason = reasonBefore;
            }
        }
    }
    if(result.blocked)
        result.reason = inputReason;
    checking_.pop_back();
    if(canCache())
        wayCache_[key] = result;
    return result;
}

std::vector<EconomyPlanner::WayCheck> EconomyPlanner::RankProducers(const GoodType good, const unsigned depth)
{
    const EconomyGraph& graph = civAI_.GetGraph();
    std::vector<WayCheck> result;
    for(const unsigned idx : graph.GetProducers(good))
    {
        const Recipe& recipe = graph.GetRecipes()[idx];
        if(!managed_[recipe.building])
            continue;
        // A product is only a way once its technology is researched (technology in outputs)
        // Eine Ware, die nur zurückkommt, stellt das Gebäude nicht her (F-131). Wegen eines Nebenprodukts baut sie es
        // nicht (F-195)
        if(!ProducesWare(recipe, good) || helpers::contains(recipe.returned, good)
           || helpers::contains(recipe.sideProducts, good))
            continue;
        result.push_back(CheckWay(idx, good, depth));
    }
    std::stable_sort(result.begin(), result.end(), isBetterWay<WayCheck>);
    return result;
}

GoodType EconomyPlanner::ChooseWare(const std::vector<GoodType>& wares)
{
    // The ware of the list whose best way is best (better tools first)
    GoodType best = GoodType::Nothing;
    WayCheck bestWay;
    for(const GoodType good : wares)
    {
        const std::vector<WayCheck> ways = RankProducers(good, 0);
        if(ways.empty() || ways.front().blocked)
            continue;
        if(best == GoodType::Nothing || isBetterWay(ways.front(), bestWay))
        {
            best = good;
            bestWay = ways.front();
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------------------------------
// The existing buildings: why they do not work, what they will add

EconomyPlanner::Diagnosis EconomyPlanner::Diagnose(const nobUsual& building, const Recipe& recipe,
                                                   std::vector<GoodType>& missingInputs) const
{
    // The rule of the game (civ::diagnose), the sources cached for SOURCE_CHECK_GFS
    return civ::diagnose(player_, building, recipe, missingInputs, [&]() {
        const SourceInfo& info = GetSourceInfo(building.GetPos(), recipe.building, recipe, true);
        civ::SourceInfo result;
        result.inReach = info.inReach;
        result.nearby = info.nearby;
        result.fields = info.fields;
        return result;
    });
}

const EconomyPlanner::SourceInfo& EconomyPlanner::GetSourceInfo(const MapPoint pt, const BuildingType bld,
                                                                const Recipe& recipe, const bool placed) const
{
    SourceInfo& info = sourceCache_[std::make_tuple(pt.x, pt.y, bld)];
    if(info.gf != 0 && info.gf + SOURCE_CHECK_GFS > currentGF_)
        return info;
    const GameWorldBase& world = player_.GetGameWorld();
    info.gf = std::max(1u, currentGF_);
    info.inReach = recipe.reach > 0 ? MapProfile::CountSourceNodes(world, pt, recipe.reach, recipe.sources) : 0u;
    info.nearby =
      recipe.reach >= 2 ? MapProfile::CountSourceNodes(world, pt, recipe.reach / 2, recipe.sources) : info.inReach;
    info.fields = NeedsFields(bld) ? CountFieldNodes(bld, pt, placed) : 0u;
    return info;
}

bool EconomyPlanner::NeedsFields(const BuildingType bld) const
{
    return civ::needsFields(bld);
}

unsigned EconomyPlanner::CountFieldNodes(const PlanType& type, const MapPoint pt, const bool placed) const
{
    return civ::countFieldNodes(player_.GetGameWorld(), type.building, pt, placed, type.group);
}

bool EconomyPlanner::CanWorkWhenBuilt(const BuildingType bld, std::string* reason) const
{
    const std::string why = CheckToolsAndHelpers(nullptr, bld, false);
    if(reason)
        *reason = why;
    return why.empty();
}

unsigned EconomyPlanner::CountWaitingBuildings(const BuildingType bld)
{
    const Recipe* recipe = FindRecipe(bld);
    if(!recipe)
        return 0;
    unsigned result = 0;
    for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
    {
        std::vector<GoodType> missing;
        const Diagnosis diagnosis = GetDiagnosis(*building, *recipe, missing);
        if(diagnosis == Diagnosis::NoTool || diagnosis == Diagnosis::NoWorker || WaitsForInput(*building, diagnosis))
            ++result;
    }
    return result;
}

bool EconomyPlanner::WaitsForInput(const nobUsual& building, const Diagnosis diagnosis) const
{
    // Angehalten (vom Spieler oder der Gesamtverteilung): Es soll nicht arbeiten, es wartet auf nichts
    if(diagnosis == Diagnosis::Stopped || !building.HasWorker())
        return false;
    const WorkTimeMeasure::Totals totals = building.GetWorkTotals();
    if(totals.targetGFs < MIN_MEASURED_MINUTES * EconomyStatistics::GetGFsPerMinute())
        return diagnosis == Diagnosis::NoInput;
    if(totals.GetWorkedPercent() >= WAITING_BELOW_PRODUCTIVITY)
        return false;
    const uint32_t lostGFs = totals.targetGFs - std::min(totals.workedGFs, totals.targetGFs);
    return lostGFs > 0 && totals.inputWaitGFs * 100u >= lostGFs * WAITING_INPUT_SHARE;
}

bool EconomyPlanner::MakesWare(const BuildingType bld, const GoodType good) const
{
    const Recipe* recipe = FindRecipe(bld);
    return recipe && helpers::contains(recipe->outputs, good);
}

// ---------------------------------------------------------------------------------------------------------------------
// The list

Order* EconomyPlanner::Find(const unsigned id)
{
    for(Order& order : orders_)
    {
        if(order.id == id)
            return &order;
    }
    return nullptr;
}

const Order* EconomyPlanner::Find(const unsigned id) const
{
    for(const Order& order : orders_)
    {
        if(order.id == id)
            return &order;
    }
    return nullptr;
}

Order* EconomyPlanner::AddOrder(Order order)
{
    // Alle Aufträge sind benötigt (Zielplanung). Wie viele es je Gebäudetyp gibt, gleicht PlanGoals ab. Not more than
    // MAX_ORDERS_PER_TYPE of a building type at the same time. Roden hat keine Höchstzahl (Nutzer, 2026-12-24)
    if(order.cause != OrderCause::Clearing && BuildingProperties::IsUsual(order.building)
       && CountOrders(order.building) >= MAX_ORDERS_PER_TYPE)
        return nullptr;
    order.id = nextId_++;
    order.sequence = nextSequence_++;
    order.reason = "neu, im nächsten Schritt";
    orders_.push_back(std::move(order));
    return &orders_.back();
}

unsigned EconomyPlanner::CountOrders(const BuildingType bld) const
{
    // Ohne die Aufträge zum Roden: Sie nehmen den anderen Holzfällern keinen Platz in der Liste
    return static_cast<unsigned>(std::count_if(orders_.begin(), orders_.end(), [bld](const Order& order) {
        return order.building == bld && order.cause != OrderCause::Clearing;
    }));
}

void EconomyPlanner::Remove(const unsigned id)
{
    // With the orders created for it (unless they are placed already: their buildings are watched until finished)
    std::vector<unsigned> toRemove{id};
    for(unsigned i = 0; i < toRemove.size(); ++i)
    {
        for(const Order& order : orders_)
        {
            if(order.parent == toRemove[i] && order.state != OrderState::Placed)
                toRemove.push_back(order.id);
        }
    }
    helpers::erase_if(orders_, [&](const Order& order) { return helpers::contains(toRemove, order.id); });
    for(Order& order : orders_)
    {
        if(helpers::contains(toRemove, order.parent))
            order.parent = 0;
    }
}

bool EconomyPlanner::HasPlacedChild(const unsigned id) const
{
    std::vector<unsigned> todo{id};
    for(unsigned i = 0; i < todo.size(); ++i)
    {
        for(const Order& order : orders_)
        {
            if(order.parent != todo[i])
                continue;
            if(order.state == OrderState::Placed)
                return true;
            todo.push_back(order.id);
        }
    }
    return false;
}

bool EconomyPlanner::IsInChain(unsigned orderId, const GoodType good, const BuildingType bld) const
{
    while(const Order* order = Find(orderId))
    {
        if((good != GoodType::Nothing && order->forWare == good) || order->building == bld)
            return true;
        orderId = order->parent;
    }
    return false;
}

bool EconomyPlanner::IsClearingWoodcutter(const MapPoint pt) const
{
    // Made one for good (command not executed yet): not clearing anymore
    if(helpers::contains(unclearingPending_, pt))
        return false;
    // Neu als rodend platziert (Befehl noch unterwegs)
    if(helpers::contains(clearingPending_, pt))
        return true;
    return player_.IsClearingWoodcutter(pt);
}

bool EconomyPlanner::IsPermanentWoodcutter(const MapPoint pt) const
{
    const auto* building = player_.GetGameWorld().GetSpecObj<noBaseBuilding>(pt);
    return building && building->GetPlayer() == player_.GetPlayerId()
           && building->GetBuildingType() == BuildingType::Woodcutter && !IsClearingWoodcutter(pt);
}

double EconomyPlanner::GetUrgency(const Order& root) const
{
    switch(root.cause)
    {
        // Ohne sie arbeitet kein anderes Gebäude (Gehilfen als Arbeiter, Platz für die Waren): ganz oben
        case OrderCause::Helpers:
        case OrderCause::Storage: return -1e12;
        // Förster gehören zum Baumaterial: nach den Holzfällern des Ziels, vor der Ausdehnung
        case OrderCause::Renewal: return MATERIAL_URGENCY + 0.2 * GOAL_URGENCY_STEP;
        // Roden bringt schnell Baumaterial und Bauplätze: vor der Ausdehnung
        case OrderCause::Clearing: return MATERIAL_URGENCY + CLEARING_URGENCY * GOAL_URGENCY_STEP;
        // Betten: Ohne sie arbeiten die Siedler nur langsamer. Nach dem Baumaterial, vor der Ausdehnung
        case OrderCause::Housing: return MATERIAL_URGENCY + 0.4 * GOAL_URGENCY_STEP;
        // Ausdehnung und Vorkommen außerhalb: nach dem Baumaterial, vor den anderen Zielen
        case OrderCause::Territory: return MATERIAL_URGENCY + 0.5 * GOAL_URGENCY_STEP;
        // Zielplanung: das wichtigere Ziel zuerst, in einer Kette der Zulieferer vor dem Abnehmer
        case OrderCause::Goal:
            return GOAL_URGENCY_BASE + static_cast<double>(root.goal) * GOAL_URGENCY_STEP - root.goalDepth * 1000.;
    }
    return 0;
}

EconomyPlanner::SortKey EconomyPlanner::GetSortKey(const Order& order) const
{
    // Ein Auftrag für einen anderen (Militärgebäude für dessen Bauplatz, Förster für dessen Holzfäller) steht direkt
    // über ihm: die Dringlichkeit des obersten, eine Stufe tiefer
    SortKey key{1u, 0., 0u, 0u, order.sequence};
    const Order* root = &order;
    for(const Order* current = &order; current; current = current->parent ? Find(current->parent) : nullptr)
    {
        // 0: löst seinen eigenen Mangel an Baumaterial (MarkSelfSolving), 1: alle anderen
        if(current->selfSolving)
            key.group = 0u;
        if(current != &order)
            ++key.depth;
        root = current;
    }
    key.urgency = GetUrgency(*root);
    key.rootSequence = root->sequence;
    return key;
}

bool EconomyPlanner::IsAbove(const SortKey& lhs, const SortKey& rhs)
{
    if(lhs.group != rhs.group)
        return lhs.group < rhs.group;
    if(lhs.urgency != rhs.urgency)
        return lhs.urgency < rhs.urgency;
    if(lhs.rootSequence != rhs.rootSequence)
        return lhs.rootSequence < rhs.rootSequence;
    if(lhs.depth != rhs.depth)
        return lhs.depth > rhs.depth;
    return lhs.sequence < rhs.sequence;
}

std::vector<const Order*> EconomyPlanner::GetList() const
{
    // 1. Aufträge, die ihren eigenen Mangel an Baumaterial lösen (sie bekommen das Material vor allen anderen).
    // 2. Nach Dringlichkeit (GetUrgency): Lager, Baumaterial, Förster, Militär, Werkzeuge, Soldaten, Forschung, Wissen;
    //    in einer Kette der Zulieferer vor dem Abnehmer.
    // 3. In der Reihenfolge, in der sie angelegt wurden.
    // Ein Auftrag für einen anderen steht direkt über ihm
    std::vector<std::pair<SortKey, const Order*>> entries;
    entries.reserve(orders_.size());
    for(const Order& order : orders_)
        entries.emplace_back(GetSortKey(order), &order);
    std::stable_sort(entries.begin(), entries.end(),
                     [](const auto& lhs, const auto& rhs) { return IsAbove(lhs.first, rhs.first); });
    std::vector<const Order*> result;
    result.reserve(entries.size());
    for(const auto& entry : entries)
        result.push_back(entry.second);
    return result;
}

bool EconomyPlanner::IsChainBlocked(unsigned id) const
{
    // A military building for an order without a place is built because that one is blocked
    const Order* first = Find(id);
    if(first && first->cause == OrderCause::Territory)
        return first->state == OrderState::Blocked
               && (first->retry.kind == RetryCondition::Kind::Research
                   || first->retry.kind == RetryCondition::Kind::NoPlace);
    for(const Order* order = first; order; order = order->parent ? Find(order->parent) : nullptr)
    {
        if(order->state != OrderState::Blocked)
            continue;
        const RetryCondition::Kind kind = order->retry.kind;
        if(kind == RetryCondition::Kind::Research || kind == RetryCondition::Kind::NoWay
           || kind == RetryCondition::Kind::NoPlace)
            return true;
    }
    return false;
}

void EconomyPlanner::RemoveUnplacedChildren(const unsigned id)
{
    std::vector<unsigned> children;
    for(const Order& order : orders_)
    {
        if(order.parent == id && order.state != OrderState::Placed)
            children.push_back(order.id);
    }
    for(const unsigned child : children)
        Remove(child);
}

const Recipe* EconomyPlanner::FindRecipe(const PlanType& type) const
{
    return civAI_.GetGraph().FindPlanRecipe(type);
}

std::vector<unsigned> EconomyPlanner::GetRecipesOf(const PlanType& type) const
{
    const EconomyGraph& graph = civAI_.GetGraph();
    std::vector<unsigned> result;
    for(const unsigned idx : graph.GetRecipesOf(type.building))
    {
        if(type.group < 0 || static_cast<int>(graph.GetRecipes()[idx].planGroup) == type.group)
            result.push_back(idx);
    }
    return result;
}

bool EconomyPlanner::AnyRecipeOf(const PlanType& type, const std::function<bool(const Recipe&)>& predicate) const
{
    return helpers::contains_if(GetRecipesOf(type),
                                [&](const unsigned idx) { return predicate(civAI_.GetGraph().GetRecipes()[idx]); });
}

bool EconomyPlanner::IsRenewable(const Source& source) const
{
    return helpers::contains_if(civAI_.GetGraph().GetRenewers(),
                                [&](const Renewer& renewer) { return sameSource(renewer.source, source); });
}

const Renewer* EconomyPlanner::FindRenewer(const Source& source) const
{
    for(const Renewer& renewer : civAI_.GetGraph().GetRenewers())
    {
        if(sameSource(renewer.source, source) && managed_[renewer.building]
           && player_.IsBuildingEnabled(renewer.building))
            return &renewer;
    }
    return nullptr;
}

unsigned EconomyPlanner::GetMinSourceInReach(const Recipe& recipe) const
{
    if(IsRenewable(recipe.source))
        return RENEW_BELOW;
    if(isDeposit(recipe.source))
        return MIN_DEPOSITS_IN_REACH;
    return 1;
}

BuildingType EconomyPlanner::ChooseWarehouse() const
{
    // The cheapest warehouse the player may build which needs no harbor place and stores people (helpers) and all
    // wares (storage full). Warehouses of lua store only some wares and no people: not for these two
    const civ::Content& content = civ::getActiveContent();
    BuildingType result = BuildingType::Headquarters;
    unsigned bestCost = std::numeric_limits<unsigned>::max();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsWareHouse(bld) || BUILDING_COSTS[bld].empty()
           || BUILDING_SIZE[bld] == BuildingQuality::Harbor || !player_.IsBuildingEnabled(bld))
            continue;
        if(content.IsCustomWarehouse(bld))
            continue;
        if(getTotalCost(bld) < bestCost)
        {
            bestCost = getTotalCost(bld);
            result = bld;
        }
    }
    return result;
}

// ---------------------------------------------------------------------------------------------------------------------
// Creating orders from the statistic

void EconomyPlanner::UpdatePlacedOrders()
{
    const unsigned startupGFs = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    const GameWorldBase& world = player_.GetGameWorld();
    std::vector<unsigned> done;
    for(Order& order : orders_)
    {
        if(order.state != OrderState::Placed)
            continue;
        const auto* building = world.GetSpecObj<noBaseBuilding>(order.placedAt);
        if(!building || building->GetPlayer() != player_.GetPlayerId() || building->GetBuildingType() != order.building)
        {
            // Not there: the command is still on its way, or it failed (place taken meanwhile) or the site was
            // destroyed. Then the order is done and a new one is made if it is still needed
            if(!aijh_.GetConstruction().IsSitePending(order.placedAt))
                done.push_back(order.id);
            continue;
        }
        if(building->GetGOT() == GO_Type::Buildingsite)
            continue;
        // Finished: from now on it counts in the statistic (its productivity after one balance length). A renewer
        // stays until it worked one balance length: the source grows slowly, so the next one comes after that
        if(order.cause != OrderCause::Renewal)
        {
            done.push_back(order.id);
            continue;
        }
        const auto* renewer = player_.GetGameWorld().GetSpecObj<nobUsual>(order.placedAt);
        if(!renewer || renewer->GetWorkerSinceGF() == nobUsual::NO_GF)
            continue;
        order.startupEndGF = renewer->GetWorkerSinceGF() + startupGFs;
        if(currentGF_ >= order.startupEndGF)
            done.push_back(order.id);
    }
    for(const unsigned id : done)
    {
        if(Order* order = Find(id))
        {
            // Placed orders have no unplaced children (they were done before), remove only this one. The renewer of a
            // harvester renews around it from now on (it belongs to no other order)
            const unsigned parent = order->parent;
            helpers::erase_if(orders_, [id](const Order& other) { return other.id == id; });
            for(Order& other : orders_)
            {
                if(other.parent == id)
                    other.parent = other.cause == OrderCause::Renewal ? 0u : parent;
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Bedarf (Nutzer, 2026-12-14, DESIGN.md „Bedarf"): Ein Bedarf entsteht, wenn etwas verbraucht oder verplant wird und
// nicht herstellbar ist. Er beantwortet „Läuft es überhaupt?" und erzeugt die benötigten Aufträge. Wie gut es läuft,
// regeln Verbrauch und Produktion (Prognose, Mangel, Überschuss): daraus entstehen nur expandierende Aufträge

void EconomyPlanner::UpdateProducible()
{
    // Herstellbar (Nutzer, 2026-12-14): Ein fertiges Gebäude, das die Ware herstellen kann, arbeitet oder ist nur von
    // der Gesamtverteilung angehalten (vom Spieler angehalten zählt nicht). Es arbeitet auch mit einem Problem, das es
    // nicht aufhält (Werkzeugplatz leer, schlechtes Werkzeug, Vorkommen weit, wenige Felder) oder bei voller Fahne
    // (seine Waren liegen dort). „Arbeitet" heißt (Nutzer, 2026-12-15, F-111): arbeitet gerade, oder hat in der
    // Bilanzlänge mindestens eine Ware hergestellt (an die Fahne gelegt; ein Gebäude, das zwischendurch auf Eingänge
    // wartet, bleibt so herstellbar). Nicht bei nichts mehr in Reichweite: Es kann nichts mehr herstellen. Eine
    // Ware, die mit einer anderen zusammen entsteht, ist herstellbar, wenn ihr Gebäude so Waren herstellen kann und
    // ihre Technologie erforscht ist
    producible_ = {};
    for(const Recipe& recipe : civAI_.GetGraph().GetPlanRecipes())
    {
        if(!managed_[recipe.building])
            continue;
        const PlanType type = TypeOf(recipe);
        bool works = false;
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
        {
            // Mehrere Quellen: Es kann die Ware herstellen, wenn die Quelle dieser Gruppe in Reichweite ist
            if(type.group >= 0 && !HasSourceAt(recipe, building->GetPos()))
                continue;
            std::vector<GoodType> missing;
            switch(GetDiagnosis(*building, recipe, missing))
            {
                case Diagnosis::Stopped:
                    works = building->IsPausedByDistribution() && !building->IsProductionDisabled();
                    break;
                case Diagnosis::Working:
                case Diagnosis::MissingTool:
                case Diagnosis::BadTool:
                case Diagnosis::SourceFar:
                case Diagnosis::FewFields:
                case Diagnosis::FlagFull: works = true; break;
                case Diagnosis::NoRoad:
                case Diagnosis::NoWorker:
                case Diagnosis::WorkerComing:
                case Diagnosis::NoTool:
                case Diagnosis::NoInput: works = building->GetWorkTotals().produced > 0; break;
                case Diagnosis::Exhausted: break;
            }
            if(works)
                break;
        }
        if(!works)
            continue;
        for(const std::vector<GoodType>* wares : {&recipe.outputs, &recipe.byproducts})
        {
            for(const GoodType good : *wares)
            {
                // Eine Ware, die nur zurückkommt (der WoodenBucket des Wassers), stellt es nicht her (F-131)
                if(!ProducesWare(recipe, good) || helpers::contains(recipe.returned, good))
                    continue;
                // Mehrere Gruppen: Das Gebäude arbeitet vielleicht nur mit einer davon. Herstellbar ist eine Ware, die
                // es in der Bilanzlänge hergestellt hat oder für deren Gruppe jeder Eingang im Lager liegt
                if(recipe.numGroups > 1u && type.group < 0
                   && player_.GetEconomyStatistics().GetProducedBy(recipe.building, good, BALANCE_MINUTES, currentGF_)
                        == 0
                   && !AnyRecipeOf(recipe.building, [&](const Recipe& group) {
                          return ProducesWare(group, good)
                                 && std::all_of(group.inputs.begin(), group.inputs.end(),
                                                [&](const RecipeInput& input) {
                                                    return helpers::contains_if(input.wares, [&](const GoodType ware) {
                                                        return snapshot_.inWarehouses[ware] > 0;
                                                    });
                                                });
                      }))
                    continue;
                producible_[good] = true;
            }
        }
    }
}

bool EconomyPlanner::IsCauseValid(const Order& order)
{
    switch(order.cause)
    {
        case OrderCause::Territory: return IsTerritoryNeeded(order);
        // The forecast of the helpers leaves none for one more building
        // Mit Behausungen kommen neue Siedler nur durch Nahrung
        case OrderCause::Helpers: return helpers_.forecast < 1 && !civ::usesPopulation(player_.GetGameWorld());
        case OrderCause::Housing: return GetNumMissingBeds() > 0;
        case OrderCause::Storage: return IsStorageFull() || IsTransportOverloaded() || HasFarPlace();
        // Bei vollem Lager nur, wenn der Wald die Grenze versperrt
        case OrderCause::Clearing: return !IsStorageFull() || noMilitaryPlace_;
        case OrderCause::Renewal:
        {
            // For a harvester without a place (it is placed beside this one): as long as that order is there
            if(order.parent != 0 && !order.near.isValid())
                return Find(order.parent) != nullptr;
            // Solange der Sammler (fertig oder Baustelle) dort steht und dauerhaft ist. Ein Förster für einen
            // Holzfäller, um den inzwischen genug Wald steht (WOOD_LOW_TREES), entfällt, solange er nicht platziert ist
            const auto* harvester = player_.GetGameWorld().GetSpecObj<noBaseBuilding>(order.near);
            if(!harvester || harvester->GetPlayer() != player_.GetPlayerId()
               || harvester->GetBuildingType() != order.forBuilding || IsClearingWoodcutter(order.near))
                return false;
            if(order.forBuilding == BuildingType::Woodcutter && order.parent == 0
               && CountTrees(player_, order.near, nofFarmhand::GetWorkRadius(BuildingType::Woodcutter))
                    >= WOOD_LOW_TREES)
                return false;
            return true;
        }
        // Das Gebäude steht noch in der Zielwirtschaft (PlanGoals gleicht die Zahl der Aufträge ab)
        case OrderCause::Goal:
            return helpers::contains_if(
              plan_, [&](const PlanLine& line) { return line.Type() == order.Type() && line.target > line.have; });
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Zielplanung (2026-12-15, DESIGN.md „Zielplanung"). Die KI baut nur, was einem Ziel dient. Ziele sind Waren je Minute:
// Baumaterial (Baustellen, Aufträge, Ausdehnung), Werkzeuge (für Gebäude, die ohne sie nicht arbeiten, und
// Bauarbeiter), Soldaten (Waffen und Bier für die Rekrutierung), die Warenkosten der Forschung und fehlende
// Wissenspunkte. Aus jedem Ziel folgt über die Rezepte, welche Gebäude wie oft gebraucht werden, mit allen Zulieferern
// bis zu den Rohstoffen (die Zielwirtschaft). Fehlt ein Gebäude der Zielwirtschaft, wird es ein Auftrag
// (OrderCause::Goal). Ist ein Erzeuger nicht erforscht, wird die Forschung dahin vorgemerkt; liegt seine Quelle nur
// außerhalb des Gebiets, kommt ein Militärgebäude dafür

namespace {
    /// Wirkungsgrad: Anteil der Arbeitsschritte aus den Spieldaten, den ein Gebäude im Spiel im Mittel schafft.
    /// Sammler und Plantagen laufen zu ihrer Quelle (die Wege sind in den Spieldaten nicht enthalten), Werkstätten
    /// warten auf Träger
    constexpr double HARVESTER_EFFICIENCY = 0.5;
    constexpr double WORKSHOP_EFFICIENCY = 0.8;
    /// Ausdehnung: alle so viele Minuten ein Militärgebäude, sein Baumaterial zählt zum Baumaterial-Ziel
    constexpr double EXPANSION_MINUTES = 3.;
    /// Baumaterial: Was Baustellen und Aufträge noch brauchen, soll in so vielen Minuten hergestellt sein
    constexpr double MATERIAL_HORIZON_MINUTES = 10.;
    /// Soldaten, Werkzeuge und Forschung: so viel mehr wird geplant, als das Ziel verlangt. Ketten laufen selten voll
    /// (Wege, Träger, Gebäude mit mehreren Produkten teilen ihre Zeit), und was zu viel ist, hält die Gesamtverteilung
    /// an
    constexpr double PLAN_SAFETY = 1.0;
    /// Versorgung (T18 „Wohnhäuser“): Nahrung für so viele Siedler, wie Arbeit haben oder gebraucht werden, mal
    /// SUPPLY_RESERVE_FACTOR und SUPPLY_RESERVE mehr, höchstens das SUPPLY_GROWTH-Fache der heutigen, mindestens für
    /// alle, die da sind
    constexpr double SUPPLY_RESERVE_FACTOR = 1.2, SUPPLY_RESERVE = 12, SUPPLY_GROWTH = 1.5;
    /// Wohnhäuser: So viele Knoten weiter ist ein Platz wert, dessen Klima um 1 leichter ist (getClimateHardship)
    constexpr double PLACE_NODES_PER_HARDSHIP = 4.;
    /// Der Vorrat im Lager zählt für den Bedarf so vieler Minuten: Bis dahin stehen neue Erzeuger
    constexpr double SUPPLY_STOCK_MINUTES = 20.;
    /// So viele freie Siedler bleiben den Gebäuden der Versorgung
    constexpr double SUPPLY_WORKER_RESERVE = 3.;
    /// Betten für so viel Mal die heutigen Siedler, höchstens so viele Aufträge für Wohnhäuser gleichzeitig
    constexpr double HOUSING_RESERVE = 1.1;
    constexpr unsigned MAX_HOUSING_ORDERS = 2;
    /// So viele Gebäude hat eine Kette für Baumaterial ohne Holz: Lehmgrube, Faserfarm, AdobeProducer. Ihr Baumaterial
    /// bekommen Gebäude nur für Wissen nicht, solange die eigene Herstellung die Ausdehnung nicht deckt
    constexpr unsigned MATERIAL_CHAIN_BUILDINGS = 3;
    /// Baumaterial: Dieser Anteil des freien Lagers zählt gegen das, was Baustellen und Aufträge noch brauchen
    /// (Konzept 2026-12-17: einmalige Mengen kommen zuerst aus dem Lager, also voll)
    constexpr double MATERIAL_STOCK_SHARE = 1.0;
    /// Werkzeuge und Warenkosten der Forschung: in so vielen Minuten hergestellt
    constexpr double TOOL_HORIZON_MINUTES = 5.;
    /// Höchstens so viele neue Aufträge je Gebäudetyp und Planungsschritt
    constexpr unsigned MAX_NEW_GOAL_ORDERS = 2;
    /// Wissensziel: höchstens so viele zusätzliche Gebäude je Art auf einmal
    constexpr unsigned MAX_KNOWLEDGE_BUILDINGS = 3;
    /// Wissensziel: Ein Gebäude mit Eingängen kommt in Frage, wenn von jedem Eingang so viel im Lager liegt (oder ein
    /// Gebäude ihn herstellt)
    constexpr unsigned KNOWLEDGE_INPUT_STOCK = 20;
    /// Gebäude nur für Wissen (F-129): Was von einem Eingang frei im Lager liegt, muss so viele Minuten reichen
    constexpr double KNOWLEDGE_STOCK_MINUTES = 60.;
    /// Sammler nur für Wissen (F-211, Nutzer 2026-12-25): So viele Minuten muss sein Vorkommen reichen. Die Punkte
    /// verschwinden mit dem Gebäude, und ohne Vorkommen reißt die KI es ab
    constexpr double KNOWLEDGE_SOURCE_MINUTES = 60.;
    /// Wissensmedien (F-156, Nutzer 2026-12-23): Die KI rechnet bei einem Gebäude so viele Minuten voraus
    constexpr double MEDIA_MINUTES = 30.;
    /// So viele Punkte müssen seine Wissensmedien in dieser Zeit mindestens bringen, damit es nur dafür in Frage kommt
    constexpr double MIN_MEDIA_POINTS = 1.;
    /// Ein Gebäude nur für Wissen und seine neuen Zulieferer sind zusammen höchstens so viele Gebäude, die Zulieferer
    /// haben höchstens so viele Stufen
    constexpr unsigned MAX_KNOWLEDGE_BUNDLE = 4;
    constexpr unsigned MAX_KNOWLEDGE_SUPPLY_DEPTH = 2;
    /// Kette im Bericht: höchstens so viele Stufen
    constexpr unsigned MAX_WHY_LEVELS = 3;
    /// Soldatenziel: je so viele Landknoten ein Soldat je Minute (mindestens SOLDIER_GOAL_PER_MINUTE)
    constexpr double SOLDIER_GOAL_LAND = 6000.;
    /// Überschuss verwerten: ab so vielen Waren über der Schwelle eines Überschusses (alle Waren eines Verwerters
    /// zusammen), in so vielen Minuten verwertet, höchstens so viele Verwerter je Typ
    constexpr double DISPOSAL_MIN_EXCESS = 32.;
    constexpr double DISPOSAL_MINUTES = 20.;
    constexpr unsigned MAX_DISPOSAL_BUILDINGS = 3;
    /// Leistung je Gebäude: gemessen erst ab so vielen Minuten Arbeitszeit (alle Gebäude des Typs zusammen)
    constexpr double MIN_OUTPUT_MINUTES = 10.;
    /// Ein angefangenes Gebäude zählt erst ab diesem Anteil: 1,2 Gebäude sind 1, 1,3 sind 2
    constexpr double PLAN_TOLERANCE = 0.25;
    /// Amortisationszeit: Vom Wert einer Ware bleibt mindestens dieser Anteil als Nettowert (ein Ziel muss gedeckt
    /// werden, auch wenn die Eingänge gerade so viel wert sind)
    constexpr double MIN_NET_SHARE = 0.05;
    /// Ein Typ mit einem Auftrag in der Liste (oder das Werkzeugmaterial, das schon Vorrang hat) bleibt die Wahl, bis
    /// ein anderer so viel besser ist
    constexpr double ORDERED_PREFERENCE = 0.8;
    /// Fixkosten einer Zulieferkette, die es nicht geben kann (Arbeitsminuten)
    constexpr double NO_SUPPLY_COST = 100000.;
    /// F-256 „KI-Regeln“ (Nutzer 2026-12-29). Ein Eingang ohne möglichen Zulieferer: Das Lager muss so viele Minuten
    /// reichen
    constexpr double SUPPLY_FROM_STOCK_MINUTES = 10.;
    /// So viele Bäume der richtigen Art braucht ein Holzfäller in Reichweite, damit seine Ware zählt (LindenBast)
    constexpr unsigned MIN_TREES_FOR_WARE = 6;
    /// Ein Arbeitsschritt, der weniger als diesen Teil des Preises seiner Eingänge wert ist: Die Inputverteilung gibt
    /// sie anderen
    constexpr double OUTBID_SHARE = 0.75;
    /// Eine Werkstatt, die so viele Minuten wegen fehlender Eingänge nichts hergestellt hat, wird abgerissen
    constexpr unsigned STARVED_MINUTES = 20;
    /// Zulieferer bis zu so vielen Stufen
    constexpr unsigned MAX_SUPPLY_DEPTH = 7;
    /// Höchstens so viele Möglichkeiten decken zusammen einen Bedarf
    constexpr unsigned MAX_PLAN_ROUNDS = 8;
    /// Felder einer Farm, eines Weinbauern oder Köhlers (sie stehen allein auf ihrem Platz)
    constexpr double LAND_FIELD_NODES = 12.;
    /// So viele Lagerträger muss die KI haben, bevor sie Transportmittel plant (das Hauptquartier und ein Lagerhaus
    /// voll besetzt). Ihre Kette (BasketWeaver, WoodWorkshop und ein Klebstoff) braucht Baumaterial. Fing die KI früher
    /// an, hatte sie nach 1 Stunde 13 % weniger Land (4 Karten mit je 4 KI, 2026-12-26)
    constexpr unsigned MIN_PORTERS_FOR_GEAR = 45;
    /// Leere Werkzeugplätze: in so vielen Minuten gefüllt
    constexpr double TOOL_FILL_MINUTES = 30.;
    /// Forschung nach Wert: Ein gesperrter Erzeuger muss sich mit den Kosten seiner Forschung in weniger als diesem
    /// Anteil der Zeit des besten baubaren bezahlt machen
    constexpr double RESEARCH_ADVANTAGE = 0.8;
    /// Dringlichkeit der Forschung innerhalb eines Ziels: zuerst Waren, die gar nichts deckt, dann solche, die zum Teil
    /// gedeckt sind, dann Forschung nach Wert
    constexpr double PARTLY_COVERED_URGENCY = 2.5e5;
    constexpr double VALUE_RESEARCH_URGENCY = 5e5;
    /// Soldatenziel: Es gilt weiter, bis die Soldaten im Lager für so viel mehr als SOLDIER_LEAD_MINUTES reichen
    constexpr double SOLDIER_GOAL_HYSTERESIS = 1.5;
    /// Förster: Die Bäume, die sie für einen dauerhaften Holzfäller pflanzen, müssen mindestens diesen Anteil seiner
    /// Fällrate decken (2 Förster reichen für 3 Holzfäller)
    constexpr double FORESTER_COVERAGE = 0.9;

    /// Warenwert in Arbeitsminuten
    double toMinutes(const civ::Worth worth)
    {
        return static_cast<double>(worth) / static_cast<double>(civ::WORTH_UNIT);
    }

    const char* goalName(const PlanGoal goal)
    {
        switch(goal)
        {
            case PlanGoal::Supply: return "Versorgung";
            case PlanGoal::Material: return "Baumaterial";
            case PlanGoal::Tools: return "Werkzeuge";
            case PlanGoal::Soldiers: return "Soldaten";
            case PlanGoal::Promotion: return "Beförderung";
            case PlanGoal::Transport: return "Transport";
            case PlanGoal::Research: return "Forschung";
            case PlanGoal::Knowledge: return "Wissen";
            case PlanGoal::Disposal: return "Überschuss verwerten";
        }
        return "-";
    }

    /// Waren einer Gruppe kurz: mehr als 3 Waren als "a/b/… (n Waren)"
    std::string shortWares(const std::vector<GoodType>& wares)
    {
        if(wares.size() <= 3u)
            return wareNames(wares);
        return wareName(wares[0]) + "/" + wareName(wares[1]) + "/… (" + std::to_string(wares.size()) + " Waren)";
    }

    /// Die Kette kürzen: höchstens MAX_WHY_LEVELS Stufen ("a ← b ← c ← …")
    std::string shortenWhy(const std::string& why)
    {
        static const std::string arrow = " ← ";
        std::size_t pos = 0;
        for(unsigned level = 0; level < MAX_WHY_LEVELS; ++level)
        {
            pos = why.find(arrow, pos);
            if(pos == std::string::npos)
                return why;
            pos += arrow.size();
        }
        // Das Ziel steht am Ende: es bleibt
        const std::size_t last = why.rfind(arrow);
        return why.substr(0, pos) + "… ← " + why.substr(last + arrow.size());
    }
} // namespace

void EconomyPlanner::LogDecision(const std::string& text) const
{
    const unsigned seconds = currentGF_ * 50u / 1000u;
    char clock[32];
    snprintf(clock, sizeof(clock), "%u:%02u:%02u", seconds / 3600u, (seconds / 60u) % 60u, seconds % 60u);
    LOG.write("ENTSCHEIDUNG player %u, GF %u (%s): %s\n") % player_.GetPlayerId() % currentGF_ % clock % text;
}

double EconomyPlanner::PlanStepsPerBuilding(const Recipe& recipe)
{
    const double efficiency = recipe.source.kind == SourceKind::None ? WORKSHOP_EFFICIENCY : HARVESTER_EFFICIENCY;
    return std::max(0.01, recipe.nominalStepsPerMinute * efficiency);
}

double EconomyPlanner::GetPiecesPerStep(const Recipe& recipe, const GoodType good)
{
    // Ein Produkt: Ausbeute je Schritt (outputRatio / outputSteps)
    const double ratio = std::max(1u, recipe.outputRatio);
    const auto out = std::find(recipe.outputs.begin(), recipe.outputs.end(), good);
    if(out != recipe.outputs.end())
        return ratio / std::max(1u, recipe.outputSteps[static_cast<std::size_t>(out - recipe.outputs.begin())]);
    // Eine andere Ware der Gruppe: byproductAmounts je Stück der ersten (in Hundertsteln). Der Holzfäller hat je
    // Holzart ein Produkt mit denselben steps, eine Gruppe mit Wissensmedien auch
    const double main = recipe.outputs.empty() ? 1. : ratio / std::max(1u, recipe.outputSteps.front());
    for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
    {
        if(recipe.byproducts[i] == good)
            return main * std::max(1u, recipe.byproductAmounts[i]) / 100.;
    }
    return main;
}

bool EconomyPlanner::DependsOnTheTree(const Recipe& recipe, const std::vector<GoodType>& wares)
{
    if(recipe.source.kind == SourceKind::Animals)
    {
        // Jäger: Jede seiner Waren in diesem Bedarf bringt nur ein Teil der Tiere (byproductShares)
        const auto isAlwaysMade = [&](const GoodType good) {
            if(helpers::contains(recipe.outputs, good))
                return true;
            const auto it = std::find(recipe.byproducts.begin(), recipe.byproducts.end(), good);
            return it != recipe.byproducts.end()
                   && recipe.byproductShares[static_cast<std::size_t>(it - recipe.byproducts.begin())] >= 100u;
        };
        return std::none_of(wares.begin(), wares.end(), isAlwaysMade);
    }
    return recipe.source.kind == SourceKind::Trees
           && !std::all_of(recipe.outputs.begin(), recipe.outputs.end(),
                           [&](const GoodType good) { return helpers::contains(wares, good); });
}

double EconomyPlanner::PlanOutputPerBuilding(const Recipe& recipe, const GoodType good,
                                             const std::vector<GoodType>& wares) const
{
    // Nach den Spieldaten: Schritte je Minute mal Stück je Schritt (GetPiecesPerStep)
    const double nominal =
      std::max(0.01, PlanStepsPerBuilding(recipe) * GetPiecesPerStep(recipe, good) * GetHarvestFactor(recipe, good));
    // Ein Gebäude, das zwischen Produkten oder Gruppen wählt, teilt seine Zeit auf: nach den Spieldaten. Der Holzfäller
    // wählt nicht, er bringt das Holz des gefällten Baums
    if((recipe.outputs.size() > 1u && recipe.source.kind != SourceKind::Trees) || recipe.numGroups > 1u
       || !BuildingProperties::IsUsual(recipe.building))
        return nominal;
    // Gemessen: nur die Zeit, in der die Gebäude arbeiten sollten und Eingänge hatten. Pausen (Überschuss) und Warten
    // auf Eingänge sagen nichts darüber, was sie schaffen. Ein Sammler, bei dem nichts mehr in Reichweite ist, zählt
    // nur mit der Zeit, in der er gearbeitet hat: Ein neuer kommt dorthin, wo etwas steht (F-206: 3 Holzfäller ohne
    // Bäume halbierten die erwartete Leistung jedes neuen, die KI baute keinen, obwohl 500 Bäume in ihrem Land standen)
    const auto cached = outputMinutesCache_.find(recipe.building);
    double minutes = 0;
    if(cached != outputMinutesCache_.end())
        minutes = cached->second;
    else
    {
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
        {
            const WorkTimeMeasure::Totals totals = building->GetWorkTotals();
            std::vector<GoodType> missing;
            const bool exhausted = recipe.reach > 0 && GetDiagnosis(*building, recipe, missing) == Diagnosis::Exhausted;
            const unsigned gfs =
              exhausted ? totals.workedGFs : totals.targetGFs - std::min(totals.inputWaitGFs, totals.targetGFs);
            minutes += static_cast<double>(gfs) / EconomyStatistics::GetGFsPerMinute();
        }
        outputMinutesCache_.emplace(recipe.building, minutes);
    }
    if(minutes < MIN_OUTPUT_MINUTES)
        return nominal;
    // Alle Waren des Bedarfs, die das Gebäude herstellt (ein Holzfäller für "Holz": Kiefer, Eiche, Birke ...)
    unsigned produced = 0;
    for(const GoodType ware : wares)
        produced += player_.GetEconomyStatistics().GetProducedBy(recipe.building, ware, BALANCE_MINUTES, currentGF_);
    // Kommt die Ware nur von einzelnen Baumarten, zählt, was die Holzfäller wirklich brachten, auch nichts. Sonst
    // rechnete die KI mit LindenBast aus einem Wald ohne Linden, und niemand stellte die Fasern her
    const double lowest = DependsOnTheTree(recipe, wares) ? 0. : 0.5 * nominal;
    return std::clamp(produced / minutes, lowest, 3. * nominal);
}

unsigned EconomyPlanner::CountPlanHave(const PlanType& type)
{
    const BuildingType bld = type.building;
    unsigned result = CountComing(type);
    if(!BuildingProperties::IsUsual(bld))
        return result;
    const Recipe* recipe = FindRecipe(type);
    for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
    {
        // Mehrere Quellen: Jedes Gebäude zählt für eine Gruppe
        if(type.group >= 0 && GetGroupAt(bld, building->GetPos()) != type.group)
            continue;
        // Ein Gebäude, bei dem nichts mehr in Reichweite ist, stellt nichts mehr her
        std::vector<GoodType> missing;
        const Diagnosis diagnosis = recipe ? GetDiagnosis(*building, *recipe, missing) : Diagnosis::Working;
        if(diagnosis == Diagnosis::Exhausted)
            continue;
        // Eine Werft, die Schiffe baut, stellt keine Boote her
        if(bld == BuildingType::Shipyard
           && static_cast<const nobShipYard*>(building)->GetMode() == nobShipYard::Mode::Ships)
            continue;
        // Seine Fahne ist voll, und es hat in der Messzeit nichts hergestellt: Es liefert nichts (die Straße dort ist
        // verstopft). Es zählt nicht, ein weiteres kommt an einen anderen Platz
        if(diagnosis == Diagnosis::FlagFull)
        {
            const WorkTimeMeasure::Totals totals = building->GetWorkTotals();
            if(totals.targetGFs > 0 && totals.produced == 0)
                continue;
        }
        ++result;
    }
    return result;
}

unsigned EconomyPlanner::GetPlanHave(const PlanType& type)
{
    const auto it = haveCache_.find(type);
    if(it != haveCache_.end())
        return it->second;
    const unsigned result = CountPlanHave(type);
    haveCache_.emplace(type, result);
    return result;
}

const PlanLine* EconomyPlanner::FindPlanLine(const PlanType& type) const
{
    const auto it = std::find_if(plan_.begin(), plan_.end(), [&](const PlanLine& line) { return line.Type() == type; });
    return it != plan_.end() ? &*it : nullptr;
}

unsigned EconomyPlanner::GetPlanTarget(const double buildings)
{
    return buildings > 1e-6 ? std::max(1u, static_cast<unsigned>(std::ceil(buildings - PLAN_TOLERANCE))) : 0u;
}

PlanLine& EconomyPlanner::GetPlanLine(const PlanType& type, const PlanGoal goal, const unsigned depth)
{
    for(PlanLine& line : plan_)
    {
        if(line.Type() != type)
            continue;
        // Das wichtigere Ziel bestimmt den Platz in der Liste
        if(goal < line.goal || (goal == line.goal && depth > line.depth))
        {
            line.goal = goal;
            line.depth = depth;
        }
        return line;
    }
    PlanLine line;
    line.building = type.building;
    line.group = type.group;
    line.goal = goal;
    line.depth = depth;
    plan_.push_back(std::move(line));
    return plan_.back();
}

std::vector<civ::TechIdx> EconomyPlanner::GetTechsFor(const ResearchTarget& target) const
{
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    std::vector<civ::TechIdx> result;
    for(civ::TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        const civ::Technology& technology = techTree.get(tech);
        if(target.product == GoodType::Nothing ?
             helpers::contains(technology.unlockedBuildings, target.building) :
             helpers::contains(technology.unlockedProducts, std::make_pair(target.building, target.product)))
            result.push_back(tech);
    }
    return result;
}

std::optional<ResearchTarget> EconomyPlanner::GetLockedTarget(const Recipe& recipe, const GoodType good) const
{
    if(!player_.IsBuildingEnabled(recipe.building))
        return ResearchTarget(recipe.building);
    if(!ProducesWare(recipe, good))
        return ResearchTarget(recipe.building, good);
    return std::nullopt;
}

std::string EconomyPlanner::GetTargetName(const ResearchTarget& target)
{
    return buildingName(target.building)
           + (target.product == GoodType::Nothing ? std::string() : " (" + wareName(target.product) + ")");
}

int EconomyPlanner::GetResearchDistance(const ResearchTarget& target) const
{
    // Summe der Wissenspunkte aller noch nicht erforschten Technologien bis zum Gebäude oder Produkt (je Oder-Gruppe
    // die billigste)
    const GameWorldBase& world = player_.GetGameWorld();
    const civ::TechTree& techTree = world.GetTechTree();
    const unsigned playerId = player_.GetPlayerId();
    constexpr int unreachable = 1000000;
    std::function<int(civ::TechIdx, unsigned)> cost = [&](const civ::TechIdx tech, const unsigned depth) -> int {
        if(depth > 10)
            return unreachable;
        switch(civ::getTechState(world, playerId, tech))
        {
            case civ::TechState::Researched: return 0;
            case civ::TechState::Unavailable:
            case civ::TechState::TakenByOther: return unreachable;
            case civ::TechState::Available:
            case civ::TechState::InProgress:
            case civ::TechState::MissingRequirements: break;
        }
        int result = static_cast<int>(techTree.get(tech).GetTotalKnowledgeCost());
        for(const std::vector<civ::TechIdx>& group : techTree.get(tech).requirements)
        {
            int best = unreachable;
            for(const civ::TechIdx req : group)
                best = std::min(best, cost(req, depth + 1));
            result = std::min(unreachable, result + best);
        }
        return result;
    };
    int best = unreachable;
    for(const civ::TechIdx tech : GetTechsFor(target))
        best = std::min(best, cost(tech, 0));
    return best;
}

unsigned EconomyPlanner::GetMaterialForKnowledge(const BuildingType bld) const
{
    // F-117 (Nutzer, 2026-12-17): Gebäude nur für Wissen kommen erst nach den Gebäuden mit gebrauchtem Produkt. Solange
    // die eigene Herstellung die Ausdehnung nicht deckt, lebt die KI vom Vorrat. Dann bleibt davon liegen, was die
    // Baustellen, die anderen Aufträge und die Ausdehnung der nächsten MATERIAL_HORIZON_MINUTES Minuten brauchen, und
    // genug für eine Kette, die Baumaterial herstellt (MATERIAL_CHAIN_BUILDINGS).
    // Beispiel (Seed 9, 2026-12-22): Ohne Bäume im Gebiet verbaute die KI ihre 136 Baumaterialien in 8 Minuten, davon
    // 84 für 14 Gebäude nur für Wissen. Für das Militärgebäude zu den nächsten Bäumen blieb nichts, sie stand für immer
    // still
    const EconomyStatistics& statistics = player_.GetEconomyStatistics();
    std::map<std::vector<GoodType>, double> expansion;
    if(const auto mil = aijh_.GetConstruction().GetSmallestAllowedMilBuilding())
    {
        for(const CostEntry& entry : BUILDING_COSTS[*mil])
            expansion[sorted(entry.wares)] += entry.amount * MATERIAL_HORIZON_MINUTES / EXPANSION_MINUTES;
    }
    const auto shares = [](const std::vector<GoodType>& lhs, const std::vector<GoodType>& rhs) {
        return std::any_of(lhs.begin(), lhs.end(), [&](const GoodType good) {
            return good != GoodType::Nothing && helpers::contains(rhs, good);
        });
    };
    unsigned result = std::numeric_limits<unsigned>::max();
    for(const CostEntry& entry : BUILDING_COSTS[bld])
    {
        // Mehrere Einträge können dieselben Waren nehmen (Holz für Wände und Dach): Sie teilen sich den Vorrat
        double stock = 0, made = 0, claimed = 0, grow = 0;
        unsigned cost = 0;
        for(const GoodType good : entry.wares)
        {
            if(good == GoodType::Nothing)
                continue;
            stock += snapshot_.inWarehouses[good];
            made += statistics.GetProduced(good, BALANCE_MINUTES, currentGF_);
        }
        for(const CostEntry& other : BUILDING_COSTS[bld])
        {
            if(shares(entry.wares, other.wares))
                cost += other.amount;
        }
        for(const OpenDemand& demand : snapshot_.openDemand)
        {
            if(demand.purpose == WareUse::Construction && shares(entry.wares, demand.wares))
                claimed += demand.amount;
        }
        for(unsigned i = 0; i < planned_.size(); ++i)
        {
            if(planned_[i].purpose != WareUse::Construction || !shares(entry.wares, planned_[i].wares))
                continue;
            // Die Aufträge für Wissen selbst zählen nicht: Um sie geht es
            const Order* order = plannedFor_[i] ? Find(plannedFor_[i]) : nullptr;
            if(!order || order->cause != OrderCause::Goal || order->goal != PlanGoal::Knowledge)
                claimed += planned_[i].amount;
        }
        for(const auto& need : expansion)
        {
            if(shares(entry.wares, need.first))
                grow += need.second;
        }
        if(cost == 0 || made >= grow)
            continue;
        const double reserve = grow - made + MATERIAL_CHAIN_BUILDINGS * cost;
        result = std::min(result, static_cast<unsigned>(std::max(0., stock - claimed - reserve) / cost));
    }
    return result;
}

double EconomyPlanner::ComputeSpareMilitaryBuildings() const
{
    // Beispiel: Barracks kosten 4 BasicBuildingMaterial und 2 BasicRoofMaterial. Im Lager liegen 150 Stück, die für
    // beides gehen, Baustellen und Aufträge brauchen 30, die Ausdehnung der nächsten 10 Minuten 6 × 10 ÷ 3 = 20. Übrig
    // sind 100, das reicht für 16,7 weitere Barracks
    const auto mil = aijh_.GetConstruction().GetSmallestAllowedMilBuilding();
    if(!mil)
        return 0;
    const EconomyStatistics& statistics = player_.GetEconomyStatistics();
    const auto shares = [](const std::vector<GoodType>& lhs, const std::vector<GoodType>& rhs) {
        return std::any_of(lhs.begin(), lhs.end(), [&](const GoodType good) {
            return good != GoodType::Nothing && helpers::contains(rhs, good);
        });
    };
    double result = std::numeric_limits<double>::max();
    for(const CostEntry& entry : BUILDING_COSTS[*mil])
    {
        double stock = 0, made = 0, claimed = 0;
        for(const GoodType good : entry.wares)
        {
            if(good == GoodType::Nothing)
                continue;
            // Der Startvorrat ist kein Überschuss: Am Anfang ist noch kein Ziel erfüllt
            const unsigned startStock = GetWareStatus(good).startStockLeft;
            stock += snapshot_.inWarehouses[good] - std::min(startStock, snapshot_.inWarehouses[good]);
            made += statistics.GetProduced(good, BALANCE_MINUTES, currentGF_);
        }
        // Mehrere Einträge können dieselben Waren nehmen (Holz für Wände und Dach): Sie teilen sich den Vorrat
        unsigned cost = 0;
        for(const CostEntry& other : BUILDING_COSTS[*mil])
        {
            if(shares(entry.wares, other.wares))
                cost += other.amount;
        }
        for(const OpenDemand& demand : snapshot_.openDemand)
        {
            if(demand.purpose == WareUse::Construction && shares(entry.wares, demand.wares))
                claimed += demand.amount;
        }
        for(const OpenDemand& demand : planned_)
        {
            if(demand.purpose == WareUse::Construction && shares(entry.wares, demand.wares))
                claimed += demand.amount;
        }
        if(cost == 0)
            continue;
        // Die eigene Herstellung muss die normale Ausdehnung decken, sonst lebt die KI vom Vorrat
        const double grow = cost * MATERIAL_HORIZON_MINUTES / EXPANSION_MINUTES;
        if(made < grow)
            return 0;
        result = std::min(result, (stock - claimed - grow) / cost);
    }
    return result == std::numeric_limits<double>::max() ? 0. : std::max(0., result);
}

civ::KnowledgePoints EconomyPlanner::GetPathKnowledge(const ResearchTarget& target) const
{
    // Alle noch nicht erforschten Technologien bis zum Gebäude, je Oder-Gruppe die billigste (wie GetResearchDistance),
    // jede einmal
    const GameWorldBase& world = player_.GetGameWorld();
    const civ::TechTree& techTree = world.GetTechTree();
    const unsigned playerId = player_.GetPlayerId();
    constexpr int unreachable = 1000000;
    std::function<int(civ::TechIdx, unsigned)> cost = [&](const civ::TechIdx tech, const unsigned depth) -> int {
        const civ::TechState state = civ::getTechState(world, playerId, tech);
        if(state == civ::TechState::Researched)
            return 0;
        if(depth > 10 || state == civ::TechState::Unavailable || state == civ::TechState::TakenByOther)
            return unreachable;
        int result = static_cast<int>(techTree.get(tech).GetTotalKnowledgeCost());
        for(const std::vector<civ::TechIdx>& group : techTree.get(tech).requirements)
        {
            int best = unreachable;
            for(const civ::TechIdx req : group)
                best = std::min(best, cost(req, depth + 1));
            result = std::min(unreachable, result + best);
        }
        return result;
    };
    std::vector<civ::TechIdx> path;
    std::function<void(civ::TechIdx, unsigned)> collect = [&](const civ::TechIdx tech, const unsigned depth) {
        if(depth > 10 || helpers::contains(path, tech)
           || civ::getTechState(world, playerId, tech) == civ::TechState::Researched)
            return;
        path.push_back(tech);
        for(const std::vector<civ::TechIdx>& group : techTree.get(tech).requirements)
        {
            const auto best =
              std::min_element(group.begin(), group.end(), [&](const civ::TechIdx lhs, const civ::TechIdx rhs) {
                  return cost(lhs, depth + 1) < cost(rhs, depth + 1);
              });
            if(best != group.end())
                collect(*best, depth + 1);
        }
    };
    std::optional<civ::TechIdx> first;
    int firstCost = unreachable;
    for(const civ::TechIdx tech : GetTechsFor(target))
    {
        const int techCost = cost(tech, 0);
        if(techCost < firstCost)
        {
            first = tech;
            firstCost = techCost;
        }
    }
    civ::KnowledgePoints result{};
    if(!first)
        return result;
    collect(*first, 0);
    for(const civ::TechIdx tech : path)
    {
        for(const auto type : helpers::enumRange<civ::KnowledgeType>())
            result[type] += techTree.get(tech).knowledgeCost[type] * civ::KNOWLEDGE_SCALE;
    }
    return result;
}

std::vector<std::pair<std::vector<GoodType>, double>> EconomyPlanner::GetMaterialGoal(std::string& note)
{
    // Je Kostengruppe (die Waren eines Eintrags der Baukosten, z. B. alle Waren mit dem Tag BasicBuildingMaterial):
    // was die Baustellen noch brauchen und die Aufträge der Liste kosten werden, abzüglich eines Teils des freien
    // Lagers, verteilt auf MATERIAL_HORIZON_MINUTES Minuten; dazu die Ausdehnung (das billigste Militärgebäude alle
    // EXPANSION_MINUTES Minuten)
    std::map<std::vector<GoodType>, double> backlog;
    const auto add = [&](std::vector<GoodType> wares, const double amount) {
        wares = sorted(std::move(wares));
        helpers::erase(wares, GoodType::Nothing);
        if(!wares.empty() && amount > 0)
            backlog[wares] += amount;
    };
    for(const OpenDemand& demand : snapshot_.openDemand)
    {
        if(demand.purpose == WareUse::Construction)
            add(demand.wares, demand.amount);
    }
    for(const OpenDemand& entry : planned_)
    {
        if(entry.purpose == WareUse::Construction)
            add(entry.wares, entry.amount);
    }
    std::map<std::vector<GoodType>, double> expansion;
    if(const auto mil = aijh_.GetConstruction().GetSmallestAllowedMilBuilding())
    {
        for(const CostEntry& entry : BUILDING_COSTS[*mil])
        {
            std::vector<GoodType> wares = sorted(entry.wares);
            helpers::erase(wares, GoodType::Nothing);
            if(!wares.empty())
                expansion[wares] += entry.amount / EXPANSION_MINUTES;
        }
    }
    std::vector<std::vector<GoodType>> groups;
    for(const auto& entry : backlog)
        groups.push_back(entry.first);
    for(const auto& entry : expansion)
    {
        if(!helpers::contains(groups, entry.first))
            groups.push_back(entry.first);
    }
    // Was die Baustellen in der letzten Bilanzlänge verbraucht haben, je Minute, höchstens was in ihr hergestellt
    // wurde. Fehlt trotzdem noch Material, reicht die heutige Herstellung nicht: Sie wird weiter ganz verbaut, und dazu
    // kommt, was fehlt. Beispiel: 6 je Minute werden hergestellt und verbaut, 24 fehlen noch: gebraucht werden 6 + 24 ÷
    // 10 = 8,4 je Minute (nicht 2,4). Was die ersten Gebäude aus dem Startvorrat verbrauchen, ist kein laufender
    // Verbrauch. Eine Ware kann zu mehreren Kostengruppen gehören: Der Verbrauch wird nach dem aufgeteilt, was die
    // Gruppen brauchen
    double used = 0, made = 0, weights = 0;
    std::vector<GoodType> counted;
    for(const std::vector<GoodType>& wares : groups)
    {
        weights += (backlog.count(wares) ? backlog.at(wares) : 0.)
                   + (expansion.count(wares) ? expansion.at(wares) * MATERIAL_HORIZON_MINUTES : 0.);
        for(const GoodType good : wares)
        {
            if(helpers::contains(counted, good))
                continue;
            counted.push_back(good);
            used += player_.GetEconomyStatistics().GetUsed(good, WareUse::Construction, BALANCE_MINUTES, currentGF_);
            made += player_.GetEconomyStatistics().GetProduced(good, BALANCE_MINUTES, currentGF_);
        }
    }
    used = std::min(used, made) / GetMeasuredMinutes();
    std::vector<std::pair<std::vector<GoodType>, double>> result;
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    materialLacking_ = false;
    for(const std::vector<GoodType>& wares : groups)
    {
        unsigned stock = 0;
        for(const GoodType good : wares)
            stock += snapshot_.inWarehouses[good];
        const double open = backlog.count(wares) ? backlog.at(wares) : 0.;
        const double grow = expansion.count(wares) ? expansion.at(wares) : 0.;
        const double lacking = std::max(0., open - MATERIAL_STOCK_SHARE * stock);
        materialLacking_ |= lacking > 0;
        const double running =
          lacking > 0 && weights > 0 ? used * (open + grow * MATERIAL_HORIZON_MINUTES) / weights : 0.;
        const double perMinute = lacking / MATERIAL_HORIZON_MINUTES + std::max(grow, running);
        if(perMinute <= 0)
            continue;
        result.emplace_back(wares, perMinute);
        out << (out.tellp() > 0 ? "; " : "") << shortWares(wares) << " " << perMinute
            << "/min (Baustellen und Aufträge " << open << ", Lager " << stock << ", Verbrauch " << running
            << "/min, Ausdehnung " << grow << "/min)";
    }
    note = out.str();
    return result;
}

void EconomyPlanner::CollectChainBuildings(const BuildingType bld, std::vector<BuildingType>& result,
                                           const unsigned depth) const
{
    if(depth > MAX_SUPPLY_DEPTH || helpers::contains(result, bld))
        return;
    result.push_back(bld);
    const Recipe* recipe = FindRecipe(bld);
    if(!recipe)
        return;
    const EconomyGraph& graph = civAI_.GetGraph();
    for(const RecipeInput& input : recipe->inputs)
    {
        // Je Eingang der billigste Erzeuger, den die KI jetzt bauen kann. Steht schon einer, ist der Eingang versorgt
        const Recipe* cheapest = nullptr;
        bool supplied = false;
        for(const GoodType good : input.wares)
        {
            supplied |= producible_[good] || ProducesWare(*recipe, good);
            for(const unsigned idx : graph.GetProducers(good))
            {
                const Recipe& producer = graph.GetRecipes()[idx];
                if(helpers::contains(producer.outputs, good) && ProducesWare(producer, good) && CanAddBuilding(producer)
                   && (!cheapest || GetFixedCost(TypeOf(producer)) < GetFixedCost(TypeOf(*cheapest))))
                    cheapest = &producer;
            }
        }
        if(cheapest && !supplied)
            CollectChainBuildings(cheapest->building, result, depth + 1);
    }
}

std::string EconomyPlanner::typeName(const PlanType& type) const
{
    const Recipe* recipe = type.group >= 0 ? FindRecipe(type) : nullptr;
    return buildingName(type.building)
           + (recipe ? " (" + civAI_.GetGraph().GetSourceName(recipe->source) + ")" : std::string());
}

double EconomyPlanner::GetFullSteps(const Recipe& recipe)
{
    // Werkstatt: ohne den Abzug für Wege der Träger (WORKSHOP_EFFICIENCY). Sammler und Plantagen laufen immer
    return recipe.source.kind == SourceKind::None ? std::max(0.01, recipe.nominalStepsPerMinute) :
                                                    PlanStepsPerBuilding(recipe);
}

const helpers::EnumArray<double, GoodType>& EconomyPlanner::GetFullProduction()
{
    if(fullProduction_)
        return *fullProduction_;
    fullProduction_ = std::make_unique<helpers::EnumArray<double, GoodType>>();
    helpers::EnumArray<double, GoodType>& result = *fullProduction_;
    const EconomyStatistics& statistics = player_.GetEconomyStatistics();
    const EconomyGraph& graph = civAI_.GetGraph();
    for(const Recipe& recipe : graph.GetRecipes())
    {
        if(!managed_[recipe.building] || recipe.outputs.empty())
            continue;
        const unsigned have = GetPlanHave(TypeOf(recipe));
        if(have == 0)
            continue;
        // Die ersten Waren aller Gruppen: Ein Gebäude mit mehreren teilt seine Zeit so auf wie in der Bilanzlänge, ohne
        // Messung gleichmäßig
        double all = 0;
        unsigned numAll = 0;
        for(const unsigned idx : GetRecipesOf(TypeOf(recipe)))
        {
            for(const GoodType good : graph.GetRecipes()[idx].outputs)
            {
                all += statistics.GetProducedBy(recipe.building, good, BALANCE_MINUTES, currentGF_);
                ++numAll;
            }
        }
        double products = 0;
        for(const GoodType good : recipe.outputs)
        {
            if(!ProducesWare(recipe, good))
                continue;
            const double part = all > 0 ?
                                  statistics.GetProducedBy(recipe.building, good, BALANCE_MINUTES, currentGF_) / all :
                                  1. / numAll;
            const double rate = have * PlanOutputPerBuilding(recipe, good, recipe.outputs) * part;
            result[good] += rate;
            products += rate;
        }
        for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
        {
            const GoodType good = recipe.byproducts[i];
            if(ProducesWare(recipe, good) && !helpers::contains(recipe.returned, good))
                result[good] += products * recipe.byproductAmounts[i] * recipe.byproductShares[i] / 10000.;
        }
    }
    return result;
}

double EconomyPlanner::GetFreeRate(const std::vector<GoodType>& waresIn, const double stockMinutes)
{
    const std::vector<GoodType> wares = sorted(waresIn);
    const helpers::EnumArray<double, GoodType>& production = GetFullProduction();
    double result = 0;
    for(const GoodType good : wares)
        result += production[good];
    // Was im Lager frei ist, versorgt ein Gebäude eine Zeit lang
    const WareGroup* group = FindGroup(wares);
    double stock = group ? group->status.free : 0.;
    if(!group)
    {
        for(const GoodType good : wares)
            stock += std::max(0., GetWareStatus(good).free);
    }
    result += std::max(0., stock) / (stockMinutes > 0 ? stockMinutes : KNOWLEDGE_STOCK_MINUTES);
    // Der volle Verbrauch aller Abnehmer: fertige Gebäude, Baustellen und Aufträge (ohne die Aufträge nur für Wissen,
    // über die gerade entschieden wird)
    for(const Recipe& recipe : civAI_.GetGraph().GetPlanRecipes())
    {
        if(std::none_of(wares.begin(), wares.end(),
                        [&](const GoodType good) { return helpers::contains(recipe.inputWares, good); }))
            continue;
        const PlanLine* line = FindPlanLine(TypeOf(recipe));
        const auto unplaced =
          static_cast<unsigned>(std::count_if(orders_.begin(), orders_.end(), [&](const Order& order) {
              return order.Type() == TypeOf(recipe) && order.state != OrderState::Placed
                     && (order.cause != OrderCause::Goal || order.goal != PlanGoal::Knowledge);
          }));
        const unsigned buildings =
          std::max(GetPlanHave(TypeOf(recipe)) + unplaced, line ? GetPlanTarget(line->buildings) : 0u);
        if(buildings == 0)
            continue;
        for(const RecipeInput& input : recipe.inputs)
        {
            // Was es selbst herstellt (Saatgut der Plantagen), nimmt es niemandem weg
            if(std::any_of(input.wares.begin(), input.wares.end(),
                           [&](const GoodType good) { return ProducesWare(recipe, good); }))
                continue;
            // Der Eingang nimmt auch andere Waren: Er nimmt sie im Verhältnis ihrer Herstellung
            double all = 0, shared = 0;
            unsigned numShared = 0;
            for(const GoodType good : input.wares)
            {
                all += production[good];
                if(helpers::contains(wares, good))
                {
                    shared += production[good];
                    ++numShared;
                }
            }
            if(numShared == 0)
                continue;
            const double part = all > 0 ? shared / all : static_cast<double>(numShared) / input.wares.size();
            const unsigned amount =
              input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount();
            result -= buildings * GetFullSteps(recipe) * amount / 100. * part;
        }
    }
    return result;
}

const helpers::EnumArray<bool, GoodType>& EconomyPlanner::GetLackingOnSites()
{
    if(lackingOnSites_)
        return *lackingOnSites_;
    lackingOnSites_ = std::make_unique<helpers::EnumArray<bool, GoodType>>();
    std::map<std::vector<GoodType>, double> demands;
    for(const OpenDemand& demand : snapshot_.openDemand)
    {
        if(demand.purpose == WareUse::Construction)
            demands[sorted(demand.wares)] += demand.amount;
    }
    for(const auto& [wares, amount] : demands)
    {
        double stock = 0;
        for(const GoodType good : wares)
            stock += good == GoodType::Nothing ? 0u : snapshot_.inWarehouses[good];
        if(amount <= stock)
            continue;
        for(const GoodType good : wares)
        {
            if(good != GoodType::Nothing)
                (*lackingOnSites_)[good] = true;
        }
    }
    return *lackingOnSites_;
}

bool EconomyPlanner::TakesLackingMaterial(const Recipe& recipe)
{
    const helpers::EnumArray<bool, GoodType>& lacking = GetLackingOnSites();
    // Ein Gebäude, das aus dem Baumaterial mehr Baumaterial macht (Sägewerk: 1 Stamm, 2 Bretter), hilft den Baustellen
    double given = 0;
    for(const GoodType good : recipe.outputs)
    {
        if(lacking[good] && ProducesWare(recipe, good))
            given = std::max(given, GetPiecesPerStep(recipe, good));
    }
    return helpers::contains_if(recipe.inputs, [&](const RecipeInput& input) {
        const unsigned amount = input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount();
        if(given * 100. > amount)
            return false;
        // Die Waren, die der Eingang jetzt bekommen kann. Bekommt er eine, die auf keiner Baustelle fehlt, reicht das
        std::vector<GoodType> available;
        for(const GoodType good : input.wares)
        {
            if(IsMadeOrComing(good) || snapshot_.inWarehouses[good] > 0)
                available.push_back(good);
        }
        const std::vector<GoodType>& wares = available.empty() ? input.wares : available;
        return std::all_of(wares.begin(), wares.end(), [&](const GoodType good) { return lacking[good]; });
    });
}

bool EconomyPlanner::MakesMedia(const PlanType& type) const
{
    const std::vector<GoodType>& media = civ::getActiveContent().GetKnowledgeMedia();
    return !media.empty() && AnyRecipeOf(type, [&](const Recipe& recipe) {
        return helpers::contains_if(recipe.outputs, [&](const GoodType good) {
            return helpers::contains(media, good) && ProducesWare(recipe, good);
        });
    });
}

double EconomyPlanner::GetMissingShare(const civ::KnowledgeType type,
                                       const std::vector<civ::KnowledgeType>& types) const
{
    double all = 0;
    for(const civ::KnowledgeType other : types)
        all += std::max(0, missingKnowledge_[other]);
    return all > 0 && helpers::contains(types, type) ? std::max(0, missingKnowledge_[type]) / all : 0.;
}

double EconomyPlanner::GetMediaPoints(const PlanType& type, const civ::KnowledgeType knowledge, const unsigned numOwn,
                                      const std::optional<unsigned> suppliedRecipe)
{
    const EconomyGraph& graph = civAI_.GetGraph();
    const civ::Content& content = civ::getActiveContent();
    const civ::WareDistribution& distribution = player_.GetWareDistribution();
    struct Group
    {
        /// Anteil der Arbeitszeit, für den die Eingänge reichen
        double inputShare;
        /// Bei voller Arbeitszeit in MEDIA_MINUTES Minuten: Stück je Medium der Art und Punkte zusammen
        std::vector<std::pair<GoodType, double>> pieces;
        double points;
    };
    std::vector<Group> groups;
    unsigned numOther = 0;
    for(const unsigned idx : GetRecipesOf(type))
    {
        const Recipe& recipe = graph.GetRecipes()[idx];
        // So viel der Arbeitszeit reichen die Eingänge, die sonst niemand braucht
        double inputShare = 1;
        if(suppliedRecipe != idx)
        {
            for(const RecipeInput& input : recipe.inputs)
            {
                const double needed =
                  GetFullSteps(recipe)
                  * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount()) / 100.;
                if(needed <= 0 || std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                       return ProducesWare(recipe, good);
                   }))
                    continue;
                const double all = GetFreeRate(input.wares, MEDIA_MINUTES) + numOwn * needed;
                inputShare = std::min(inputShare, std::max(0., all) / (std::max(1u, numOwn) * needed));
            }
            if(inputShare <= 0 || TakesLackingMaterial(recipe))
                continue;
        }
        std::vector<GoodType> media;
        std::vector<civ::KnowledgeType> types;
        bool makesOther = false;
        for(const GoodType good : recipe.outputs)
        {
            if(!ProducesWare(recipe, good) || distribution.IsUnwanted(good))
                continue;
            if(!helpers::contains(content.GetKnowledgeMedia(), good))
            {
                makesOther = true;
                continue;
            }
            const civ::KnowledgePoints points = content.GetKnowledgeOf(good);
            for(const auto kind : helpers::enumRange<civ::KnowledgeType>())
            {
                if(points[kind] > 0 && !helpers::contains(types, kind))
                    types.push_back(kind);
            }
            if(points[knowledge] > 0)
                media.push_back(good);
        }
        if(types.empty())
        {
            numOther += makesOther ? 1u : 0u;
            continue;
        }
        Group group{inputShare, {}, 0.};
        const double share = GetMissingShare(knowledge, types);
        for(const GoodType medium : media)
        {
            const double pieces =
              GetFullSteps(recipe) * GetPiecesPerStep(recipe, medium) * MEDIA_MINUTES * share / media.size();
            group.pieces.emplace_back(medium, pieces);
            group.points += pieces * content.GetKnowledgeOf(medium)[knowledge];
        }
        groups.push_back(std::move(group));
    }
    if(groups.empty())
        return 0;
    double time = static_cast<double>(groups.size()) / (groups.size() + numOther);
    std::stable_sort(groups.begin(), groups.end(),
                     [](const Group& lhs, const Group& rhs) { return lhs.points > rhs.points; });
    double result = 0;
    for(const Group& group : groups)
    {
        const double part = std::min(time, group.inputShare);
        time -= part;
        for(const auto& [medium, pieces] : group.pieces)
        {
            constexpr int64_t unit = 1000;
            result += static_cast<double>(
                        civ::getTenthsOfNewMedia(player_, medium, knowledge, std::llround(pieces * part * unit), unit))
                      / (unit * civ::KNOWLEDGE_SCALE);
        }
    }
    return result;
}

int EconomyPlanner::GetComingMedia(const civ::KnowledgeType type)
{
    const civ::Content& content = civ::getActiveContent();
    if(content.GetKnowledgeMedia().empty())
        return 0;
    // Gemessen: alle Medien der Bilanzlänge, gleich welcher Art. In Zukunft machen die Werkstätten die Art, von der der
    // Forschung am meisten fehlt (civ::getMediaWeights)
    const EconomyStatistics& statistics = player_.GetEconomyStatistics();
    std::vector<civ::KnowledgeType> types;
    double points = 0;
    constexpr int64_t unit = 1000;
    for(const GoodType medium : content.GetKnowledgeMedia())
    {
        const double pieces =
          statistics.GetProduced(medium, BALANCE_MINUTES, currentGF_) * MEDIA_MINUTES / BALANCE_MINUTES;
        for(const auto kind : helpers::enumRange<civ::KnowledgeType>())
        {
            if(content.GetKnowledgeOf(medium)[kind] <= 0)
                continue;
            if(!helpers::contains(types, kind))
                types.push_back(kind);
            points +=
              static_cast<double>(civ::getTenthsOfNewMedia(player_, medium, kind, std::llround(pieces * unit), unit))
              / unit;
        }
    }
    double result = points * GetMissingShare(type, types);
    // Baustellen, und Gebäude für den Teil der Bilanzlänge, in dem sie noch nicht standen
    const unsigned windowGFs = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    for(const Recipe& recipe : civAI_.GetGraph().GetPlanRecipes())
    {
        const PlanType planType = TypeOf(recipe);
        if(!MakesMedia(planType))
            continue;
        double numNew = CountComing(planType);
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
        {
            const unsigned age = currentGF_ > building->GetFinishedGF() ? currentGF_ - building->GetFinishedGF() : 0u;
            if(age < windowGFs
               && (planType.group < 0 || GetGroupAt(recipe.building, building->GetPos()) == planType.group))
                numNew += 1. - static_cast<double>(age) / windowGFs;
        }
        if(numNew > 0)
            result += numNew * GetMediaPoints(planType, type, GetPlanHave(planType)) * civ::KNOWLEDGE_SCALE;
    }
    return static_cast<int>(std::lround(result));
}

bool EconomyPlanner::AddKnowledgeInputs(const Recipe& recipe, const unsigned count, const civ::KnowledgeType type,
                                        KnowledgeOption& option, const unsigned depth)
{
    if(TakesLackingMaterial(recipe))
        return false;
    const EconomyGraph& graph = civAI_.GetGraph();
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    for(const RecipeInput& input : recipe.inputs)
    {
        if(std::any_of(input.wares.begin(), input.wares.end(),
                       [&](const GoodType good) { return ProducesWare(recipe, good); }))
            continue;
        const double perBuilding =
          GetFullSteps(recipe)
          * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount()) / 100.;
        const double free = GetFreeRate(input.wares);
        if(perBuilding <= 0)
            continue;
        const double enoughFor = std::floor(free / perBuilding + 1e-6);
        if(enoughFor >= count)
        {
            if(depth == 0)
                option.maxCount = std::min(option.maxCount, static_cast<unsigned>(std::min(enoughFor, 1000.)));
            continue;
        }
        // Zu wenig frei: die billigsten Zulieferer, die für den Rest reichen
        const double lacking = count * perBuilding - free;
        std::optional<KnowledgeOption> best;
        if(depth < MAX_KNOWLEDGE_SUPPLY_DEPTH)
        {
            std::vector<BuildingType> seen;
            for(const GoodType ware : input.wares)
            {
                for(const unsigned idx : graph.GetProducers(ware))
                {
                    const Recipe& producer = graph.GetRecipes()[idx];
                    // Holzfäller verbrauchen Wald und Fläche: nie nur für Wissen
                    if(helpers::contains(seen, producer.building) || !helpers::contains(producer.outputs, ware)
                       || !ProducesWare(producer, ware) || helpers::contains(producer.inputWares, ware)
                       || producer.source.kind == SourceKind::Trees || producer.building == option.building
                       || !CanAddBuilding(producer) || !HasLongSource(producer))
                        continue;
                    seen.push_back(producer.building);
                    const auto num = static_cast<unsigned>(
                      std::ceil(std::min(lacking / PlanOutputPerBuilding(producer, ware, input.wares), 1000.) - 1e-6));
                    if(option.GetNumBuildings() + num > MAX_KNOWLEDGE_BUNDLE)
                        continue;
                    KnowledgeOption candidate = option;
                    candidate.suppliers.push_back({TypeOf(producer), num, ware});
                    candidate.cost += num * GetFixedCost(TypeOf(producer));
                    candidate.points +=
                      static_cast<int>(num) * std::max(0, techTree.GetBuildingKnowledge(producer.building)[type]);
                    if(!AddKnowledgeInputs(producer, num, type, candidate, depth + 1))
                        continue;
                    if(!best || candidate.cost < best->cost)
                        best = std::move(candidate);
                }
            }
        }
        if(!best)
            return false;
        option = std::move(*best);
        // Mit neuen Zulieferern immer nur ein Gebäude auf einmal
        option.maxCount = 1;
    }
    return true;
}

std::optional<EconomyPlanner::KnowledgeOption> EconomyPlanner::ChooseKnowledgeBuilding(const civ::KnowledgeType type)
{
    // Reihenfolge (F-117, Nutzer 2026-12-17): 1. Gebäude, die die Zielwirtschaft ohnehin baut, zählen vorher schon
    // (PlanGoals). 2. Gebäude, deren Produkt die Wirtschaft bald braucht: das erste jedes Typs in der Kette eines
    // Gebäudes, für das geforscht wird. 3. Gebäude nur für Wissen. In jeder Stufe das mit
    // den geringsten Fixkosten je Punkt. Immer muss es arbeiten können (Eingänge gibt es) und einen gültigen Bauplatz
    // bekommen können: Jäger nur mit genug eigenen Tieren, Sammler nur mit eigenem Vorkommen (CanAddBuilding; die
    // Platzsuche prüft es und meldet einen Fehlschlag in failedWays_)
    // Gebäude nur für Wissen (F-129, Nutzer 2026-12-22): Von jedem Eingang ist genug für vollen Betrieb frei, fehlende
    // Zulieferer kommen mit und zählen mit ihren Kosten und Punkten (AddKnowledgeInputs), und keins verbraucht
    // Baumaterial, das auf Baustellen fehlt (TakesLackingMaterial)
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    const civ::WareDistribution& distribution = player_.GetWareDistribution();
    const EconomyGraph& graph = civAI_.GetGraph();
    std::vector<BuildingType> chain;
    for(const auto& need : researchNeeds_)
        CollectChainBuildings(need.first.building, chain, 0);
    std::optional<KnowledgeOption> best;
    double bestPrice = 0;
    for(const Recipe& recipe : graph.GetPlanRecipes())
    {
        const BuildingType bld = recipe.building;
        const PlanType planType = TypeOf(recipe);
        if(recipe.outputs.empty() || !recipe.surplusInputs.empty() || !CanAddBuilding(recipe))
            continue;
        // Punkte beim Bau und die der Wissensmedien der nächsten 30 Minuten (F-156). Militärpunkte beim Bau zählen hier
        // nicht: Dafür dehnt sich die KI aus
        const bool makesMedia = MakesMedia(planType);
        const double built = std::max(0, techTree.GetBuildingKnowledge(bld)[type]);
        const double media = makesMedia ? GetMediaPoints(planType, type) : 0.;
        if(!makesMedia && (built <= 0 || type == civ::KnowledgeType::Military))
            continue;
        const PlanLine* line = FindPlanLine(planType);
        if(line && !line->canAdd)
            continue;
        const bool surplus = std::all_of(recipe.outputs.begin(), recipe.outputs.end(),
                                         [&](const GoodType good) { return distribution.IsUnwanted(good); });
        KnowledgeOption option;
        option.building = bld;
        option.group = planType.group;
        option.cost = GetFixedCost(planType);
        option.points = option.ownPoints = built + media;
        option.mediaPoints = media;
        option.onlyKnowledge = surplus || GetNumBuildings(planType) > 0 || !helpers::contains(chain, bld);
        if(option.onlyKnowledge)
        {
            // Holzfäller verbrauchen Wald und Fläche: nie nur für Wissen
            if(recipe.source.kind == SourceKind::Trees || !hasUse_[recipe.outputs.front()])
                continue;
            // Wartet schon ein Gebäude des Typs auf Eingänge, stünde ein weiteres auch still (CheckInputs)
            if(!recipe.inputs.empty() && CountWaitingForInput(planType) > 0)
                continue;
            // F-211 (Nutzer 2026-12-25): Eine Fishery nur für Wissen stünde still, solange Fisch Überschuss ist, und
            // ein Sammler, dessen Vorkommen bald leer ist, wird mit seinen Punkten abgerissen
            if((recipe.source.kind == SourceKind::Fish && surplus) || !HasLongSource(recipe))
                continue;
            // Ein Jäger stünde ebenso still, wenn von seinen Waren genug da ist: nur, wenn es kein anderes Gebäude
            // gibt. Sonst kämen statt der Fisheries gleich viele Jäger
            option.standsStill =
              recipe.source.kind == SourceKind::Animals && surplus
              && std::all_of(recipe.byproducts.begin(), recipe.byproducts.end(), [&](const GoodType good) {
                     return distribution.IsUnwanted(good) || !ProducesWare(recipe, good);
                 });
            // Bei mehreren Gruppen reicht eine: die mit den geringsten Kosten je Punkt
            std::optional<KnowledgeOption> bestGroup;
            const auto consider = [&bestGroup](KnowledgeOption group) {
                if(group.ownPoints > 0
                   && (!bestGroup || group.cost / group.points < bestGroup->cost / bestGroup->points))
                    bestGroup = std::move(group);
            };
            for(const unsigned idx : GetRecipesOf(planType))
            {
                KnowledgeOption group = option;
                // Mit den Zulieferern reichen die Eingänge dieser Gruppe für vollen Betrieb
                if(makesMedia)
                {
                    group.mediaPoints = GetMediaPoints(planType, type, 0, idx);
                    group.points = group.ownPoints = built + group.mediaPoints;
                }
                if(AddKnowledgeInputs(graph.GetRecipes()[idx], 1, type, group, 0))
                    consider(std::move(group));
            }
            // Wissensmedien auch ohne vollen Betrieb und ohne neue Zulieferer: so viele Punkte, wie die Eingänge
            // reichen
            if(media >= MIN_MEDIA_POINTS)
            {
                KnowledgeOption group = option;
                group.maxCount = 1;
                consider(std::move(group));
            }
            if(!bestGroup)
                continue;
            option = std::move(*bestGroup);
        } else
        {
            // Bei mehreren Gruppen reicht eine, deren Eingänge es gibt
            const bool inputsThere = AnyRecipeOf(planType, [&](const Recipe& group) {
                return std::all_of(group.inputs.begin(), group.inputs.end(), [&](const RecipeInput& input) {
                    return std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                        return producible_[good] || snapshot_.inWarehouses[good] >= KNOWLEDGE_INPUT_STOCK
                               || ProducesWare(group, good);
                    });
                });
            });
            // Dieselbe Regel wie für jeden Auftrag (CheckInputs): Wartet schon ein Gebäude des Typs auf Eingänge, würde
            // der Auftrag blockiert, und die Wissenspunkte kämen nie
            Order probe;
            probe.building = bld;
            probe.group = planType.group;
            if(option.points <= 0 || !inputsThere || !CheckInputs(probe).empty())
                continue;
        }
        double price = option.cost / option.points;
        // Gegen Hin und Her: Wofür schon ein Auftrag in der Liste steht, bleibt die Wahl, bis etwas deutlich besser ist
        if(helpers::contains_if(orders_, [&](const Order& order) {
               return order.Type() == planType && order.cause == OrderCause::Goal && order.goal == PlanGoal::Knowledge
                      && order.state != OrderState::Placed;
           }))
            price *= ORDERED_PREFERENCE;
        const auto rankOf = [](const KnowledgeOption& other) {
            return (other.onlyKnowledge ? 1u : 0u) + (other.standsStill ? 1u : 0u);
        };
        if(best && (rankOf(option) != rankOf(*best) ? rankOf(option) > rankOf(*best) : price >= bestPrice))
            continue;
        best = std::move(option);
        bestPrice = price;
    }
    return best;
}

// ---------------------------------------------------------------------------------------------------------------------
// Warenwerte und Amortisationszeit (Nutzer, 2026-12-17 und 2026-12-22, DESIGN.md „KI plant nach Warenwerten“). Jede
// Möglichkeit, mehr von einer Ware herzustellen, hat Fixkosten (Baukosten, Bauplatz, allein genutzte Fläche,
// fehlende Zulieferer) und einen Nettowert je Minute (Wert der Waren minus Eingänge, Verschleiß, Lohn und Weg ins
// Lager). Die Fixkosten geteilt durch den Nettowert sind die Amortisationszeit in Minuten: Die kleinste gewinnt.
// Beispiel für 1 Baumaterial je Minute mehr: dauerhafte Holzfäller mit Förstern 33 Minuten, Sägewerke für vorhandenes
// Holz 9 Minuten

const civ::WareValues& EconomyPlanner::GetWorths() const
{
    const civ::WareValues& worths = player_.GetWareDistribution().GetWorths();
    if(worths.IsComputed())
        return worths;
    // Vor der ersten Rechnung der Gesamtverteilung (GF 0 bis 200): dieselbe Rechnung mit der Prognose des Planers
    if(!ownWorths_)
    {
        ownWorths_ = std::make_unique<civ::WareValues>();
        ownWorths_->Update(player_, *forecast_, snapshot_, currentGF_);
    }
    return *ownWorths_;
}

double EconomyPlanner::GetDemandValue(const std::vector<GoodType>& wares) const
{
    const civ::WareValues& worths = GetWorths();
    return std::max(0.01, toMinutes(std::max(worths.GetGroupBase(wares), worths.GetGroupWorth(wares))));
}

double EconomyPlanner::GetInputPrice(const std::vector<GoodType>& wares) const
{
    // Ist der Eingang knapp, kommen seine Erzeuger mit ihren Fixkosten dazu (GetChainCost): Danach kostet er nicht mehr
    // als seinen Grundwert
    const civ::WareValues& worths = GetWorths();
    return toMinutes(std::min(worths.GetGroupBase(wares), worths.GetGroupWorth(wares)));
}

double EconomyPlanner::GetWearPerStep(const BuildingType bld) const
{
    if(!BuildingProperties::IsUsual(bld))
        return 0;
    const civ::Content& content = civ::getActiveContent();
    double wear = 0;
    unsigned num = 0;
    for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
    {
        ++num;
        for(const nobUsual::ToolSlot& slot : building->GetToolSlots())
        {
            const civ::ToolInfo* info = content.GetTool(slot.tool);
            if(info && info->durability > 0)
                wear += GetInputPrice({slot.tool}) / info->durability;
        }
    }
    return num > 0 ? wear / num : 0.;
}

double EconomyPlanner::GetLabourPerStep(const Recipe& recipe) const
{
    // Ohne Bevölkerung kostet niemand etwas: Lagerhäuser stellen so viele Gehilfen bereit, wie gebraucht werden
    if(!civ::usesPopulation(player_.GetGameWorld()))
        return 0;
    return toMinutes(GetWorths().GetCosts().GetMinuteWage(recipe.building)) / PlanStepsPerBuilding(recipe);
}

bool EconomyPlanner::IsForestFree(const Recipe& recipe) const
{
    return recipe.source.kind == SourceKind::Trees && GetFreeSource(recipe).freeNodes >= UNITS_PER_HARVESTER;
}

double EconomyPlanner::GetExclusivePlaces(const Recipe& recipe) const
{
    const auto area = [](const unsigned radius) { return 3. * radius * (radius + 1u); };
    double nodes = 0;
    if(recipe.source.kind == SourceKind::Trees)
        nodes = area(recipe.reach);
    else if(recipe.source.kind == SourceKind::Plantable)
    {
        // Felder, die gleichzeitig wachsen: gepflanzte je Minute × Minuten bis zur Ernte (bei schlechtem Klima mehr),
        // höchstens die Fläche im Umkreis
        const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(recipe.building);
        const civ::CustomMapObject* plant = civ::getActiveContent().GetMapObject(recipe.source.index);
        if(work && plant)
        {
            const double growMinutes =
              plant->growGFs / GetExpectedGrowth(recipe) / EconomyStatistics::GetGFsPerMinute();
            nodes = std::min(area(work->plantRadius), PlanStepsPerBuilding(recipe) * growMinutes);
        }
    } else if(recipe.source.kind == SourceKind::Land)
        nodes = LAND_FIELD_NODES;
    return nodes * GetWorths().GetPlaceDensity() / 1000.;
}

double EconomyPlanner::GetExpectedBreedYield(const Recipe& recipe) const
{
    const PlanType type = TypeOf(recipe);
    const auto cached = growthCache_.find(type);
    if(cached != growthCache_.end())
        return cached->second;
    // Das Mittel an den Orten, um die herum er bauen kann: Lager und Militärgebäude
    const GameWorldBase& world = player_.GetGameWorld();
    unsigned sum = 0, num = 0;
    const auto add = [&](const MapPoint pt) {
        sum += civ::getBreedYield(world, recipe.building, pt, recipe.group);
        ++num;
    };
    for(const nobBaseWarehouse* building : player_.GetBuildingRegister().GetStorehouses())
        add(building->GetPos());
    for(const nobMilitary* building : player_.GetBuildingRegister().GetMilitaryBuildings())
        add(building->GetPos());
    const double result = num > 0 ? sum / (100. * num) : 1.;
    growthCache_.emplace(type, result);
    return result;
}

double EconomyPlanner::GetExpectedGrowth(const Recipe& recipe) const
{
    if(recipe.source.kind != SourceKind::Plantable)
        return 1;
    const PlanType type = TypeOf(recipe);
    const auto cached = growthCache_.find(type);
    if(cached != growthCache_.end())
        return cached->second;
    const ResourceProfile& land = civAI_.GetMap().GetTotalOwned();
    const unsigned plant = recipe.source.index;
    double result = 0;
    if(plant < land.plantable.size() && land.plantable[plant] > 0)
        result = static_cast<double>(land.plantGrowth[plant]) / land.plantable[plant];
    unsigned sum = 0, num = 0;
    for(const nobUsual* plantation : player_.GetBuildingRegister().GetBuildings(recipe.building))
    {
        if(type.group >= 0 && GetGroupAt(recipe.building, plantation->GetPos()) != type.group)
            continue;
        sum += plantation->GetPlantGrowth(recipe.group);
        ++num;
    }
    if(num > 0)
        result = std::max(result, static_cast<double>(sum) / num);
    // Sie wächst noch nirgends im eigenen Land: Für einen Ort außerhalb gilt das übliche Tempo
    result = result > 0 ? std::clamp(result / civ::MAX_GROWTH, 0.01, 1.) : 1.;
    growthCache_.emplace(type, result);
    return result;
}

double EconomyPlanner::GetHarvestFactor(const Recipe& recipe, const GoodType good) const
{
    // Hof: Die Menge hängt am Klima (Mist und Eimer nicht, sie haben eine feste Menge)
    if(const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(recipe.building); work && work->capture)
        return helpers::contains(recipe.fixedByproducts, good) ? 1. : GetExpectedBreedYield(recipe);
    if(recipe.source.kind != SourceKind::Plantable
       || civ::getBuildingProducts(player_.GetGameWorld(), recipe.building).IsOwnSeed(recipe.group, good))
        return 1;
    const auto growth = static_cast<unsigned>(std::lround(GetExpectedGrowth(recipe) * civ::MAX_GROWTH));
    return civ::getActiveContent().GetHarvestPercent(growth, false) / 100.;
}

double EconomyPlanner::GetFixedCost(const PlanType& type) const
{
    const BuildingType bld = type.building;
    const auto cached = fixedCostCache_.find(type);
    if(cached != fixedCostCache_.end())
        return cached->second;
    const civ::WareValues& worths = GetWorths();
    // Was seine Leute kosten, steht im Lohn jeder Arbeitsminute (GetLabourPerStep)
    double result = toMinutes(worths.GetBuildingWorth(bld, false));
    if(const Recipe* recipe = FindRecipe(type))
    {
        const double place = toMinutes(worths.GetPlace(civ::PlaceSize::Small).GetWorth());
        if(recipe->source.kind == SourceKind::Trees)
        {
            // Rodend (freier Wald): Er fällt Bäume, die schon da sind, und wird danach abgerissen. Dauerhaft: Er
            // braucht seinen eigenen Wald und so viel von einem Förster, wie er fällt
            if(!IsForestFree(*recipe))
            {
                result += GetExclusivePlaces(*recipe) * place;
                if(const Renewer* renewer = FindRenewer(recipe->source))
                {
                    result +=
                      PlanStepsPerBuilding(*recipe) / GetPlantRate(renewer->building) * GetFixedCost(renewer->building);
                }
            }
        } else
            result += GetExclusivePlaces(*recipe) * place;
    }
    result = std::max(0.01, result);
    fixedCostCache_.emplace(type, result);
    return result;
}

bool EconomyPlanner::CanAddBuilding(const Recipe& recipe) const
{
    if(!managed_[recipe.building] || !player_.IsBuildingEnabled(recipe.building))
        return false;
    if(helpers::contains_if(failedWays_,
                            [&](const FailedWay& way) { return !way.longSource && way.type == TypeOf(recipe); }))
        return false;
    const Source source = GetNeededSource(recipe);
    if(source.kind != SourceKind::None && civAI_.GetMap().GetTotalOwned().GetAmount(source) == 0)
        return false;
    return !UsesFreeSource(recipe) || GetFreeSource(recipe).free;
}

double EconomyPlanner::GetKnowledgePrice(const civ::KnowledgeType type) const
{
    const auto cached = knowledgePriceCache_.find(type);
    if(cached != knowledgePriceCache_.end())
        return cached->second;
    const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
    double best = 0;
    for(const Recipe& recipe : civAI_.GetGraph().GetPlanRecipes())
    {
        const int points = techTree.GetBuildingKnowledge(recipe.building)[type];
        if(points <= 0 || !CanAddBuilding(recipe))
            continue;
        const double price = GetFixedCost(TypeOf(recipe)) / points;
        if(best == 0 || price < best)
            best = price;
    }
    knowledgePriceCache_.emplace(type, best);
    return best;
}

bool EconomyPlanner::IsOwnUse(const RecipeInput& input, const std::vector<GoodType>& wares)
{
    return !input.wares.empty() && std::all_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
        return helpers::contains(wares, good);
    });
}

std::optional<EconomyPlanner::PlanOption> EconomyPlanner::MakePlanOption(const Recipe& recipe, const GoodType good,
                                                                         const std::vector<GoodType>& wares) const
{
    const civ::WareValues& worths = GetWorths();
    PlanOption option;
    option.good = good;
    option.wares = wares;
    const auto out = std::find(recipe.outputs.begin(), recipe.outputs.end(), good);
    const bool isFirst = out != recipe.outputs.end();
    for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
    {
        if(!isFirst && recipe.byproducts[i] == good)
            option.everyStep = recipe.byproductShares[i] >= 100;
    }
    // Baumaterial für Baumaterial (die Kostengruppe hat nur Baumaterial) zählt nicht als weggenommen
    const bool forMaterial =
      std::all_of(wares.begin(), wares.end(), [this](const GoodType w) { return isMaterial_[w]; });
    option.takenBySites = !forMaterial && isMaterial_[good];
    // Arbeitsschritte je Ware, und was dabei an anderen Waren herauskommt
    double steps = 0, credit = 0;
    // Plantage: Schlechtes Klima verkleinert die Ernte, nicht das Saatgut, das zurückkommt. Je Stück der ersten Ware
    // kommt dann mehr Saatgut zurück
    const double harvest = recipe.outputs.empty() ? 1. : GetHarvestFactor(recipe, recipe.outputs.front());
    const auto byproductsPerProduct = [&](const GoodType without) {
        double sum = 0;
        for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
        {
            const GoodType byproduct = recipe.byproducts[i];
            if(byproduct != without && ProducesWare(recipe, byproduct))
            {
                sum += recipe.byproductAmounts[i] * recipe.byproductShares[i] / 10000.
                       * GetHarvestFactor(recipe, byproduct) / harvest * toMinutes(worths.GetWorth(byproduct));
            }
        }
        return sum;
    };
    if(isFirst)
    {
        steps = 1. / (GetPiecesPerStep(recipe, good) * GetHarvestFactor(recipe, good));
        credit = byproductsPerProduct(GoodType::Nothing);
    } else
    {
        // Eine andere Ware der Gruppe: Je Stück entsteht die erste mit
        double amount = 1;
        for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
        {
            if(recipe.byproducts[i] == good)
                amount = std::max(1u, recipe.byproductAmounts[i]) / 100. * GetHarvestFactor(recipe, good) / harvest;
        }
        steps = 1. / (GetPiecesPerStep(recipe, good) * GetHarvestFactor(recipe, good));
        double product = 0;
        for(const GoodType output : recipe.outputs)
            product += ProducesWare(recipe, output) ? toMinutes(worths.GetWorth(output)) / recipe.outputs.size() : 0.;
        credit = (product + byproductsPerProduct(good)) / amount;
    }
    double cost = GetWearPerStep(recipe.building) + GetLabourPerStep(recipe), used = 0;
    for(const RecipeInput& input : recipe.inputs)
    {
        const double amount =
          (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount()) / 100.;
        if(IsOwnUse(input, wares))
            used += amount * steps;
        else if(std::none_of(input.wares.begin(), input.wares.end(),
                             [&](const GoodType ware) { return ProducesWare(recipe, ware); }))
            cost += amount * GetInputPrice(input.wares);
    }
    // Ein Umwandler gibt dem Bedarf nur, was er mehr herstellt, als er verbraucht
    if(used > 0.99)
        return std::nullopt;
    const double net = 1. - used;
    option.ownUse = used / net;
    option.steps = steps / net;
    option.unitCost =
      (cost * steps + toMinutes(worths.GetCosts().GetTransportCost(good, recipe.building)) - credit) / net;
    option.output = PlanOutputPerBuilding(recipe, good, wares) * net;
    return option;
}

std::vector<EconomyPlanner::PlanOption> EconomyPlanner::GetPlanOptions(const std::vector<GoodType>& wares)
{
    const std::vector<Recipe>& recipes = civAI_.GetGraph().GetRecipes();
    std::vector<PlanOption> result;
    const auto isBetter = [](const PlanOption& lhs, const PlanOption& rhs) {
        if(lhs.way.blocked != rhs.way.blocked)
            return !lhs.way.blocked;
        if(lhs.way.canAdd != rhs.way.canAdd)
            return lhs.way.canAdd;
        if(lhs.way.lacksMaterial != rhs.way.lacksMaterial)
            return !lhs.way.lacksMaterial;
        if(lhs.everyStep != rhs.everyStep)
            return lhs.everyStep;
        if(lhs.takenBySites != rhs.takenBySites)
            return !lhs.takenBySites;
        return lhs.unitCost < rhs.unitCost;
    };
    for(const GoodType ware : wares)
    {
        for(const WayCheck& way : RankProducers(ware, 0))
        {
            const Recipe& recipe = recipes[way.recipe];
            // Ein Gebäude, das die Ware selbst verbraucht, ist kein Weg (CheckWay: kein neues Gebäude)
            if(helpers::contains(recipe.inputWares, ware))
                continue;
            std::optional<PlanOption> option = MakePlanOption(recipe, ware, wares);
            if(!option)
                continue;
            option->way = way;
            if(DependsOnTheTree(recipe, wares))
            {
                // Was die vorhandenen Holzfäller davon bringen, zählt. Neue Holzfäller sind kein Weg dazu, wenn der
                // Wald es kaum gibt (weniger als die Hälfte der Bäume)
                if(option->output <= 0)
                    continue;
                if(option->output < 0.5 * PlanStepsPerBuilding(recipe) * GetPiecesPerStep(recipe, ware))
                    option->way.canAdd = false;
            }
            // Je Gebäudetyp eine Möglichkeit: mit der besten seiner Waren (der Holzfäller bringt jede Holzart)
            const auto existing = std::find_if(result.begin(), result.end(), [&](const PlanOption& other) {
                return TypeOf(recipes[other.way.recipe]) == TypeOf(recipe);
            });
            if(existing == result.end())
                result.push_back(std::move(*option));
            else if(isBetter(*option, *existing))
                *existing = std::move(*option);
        }
    }
    return result;
}

double EconomyPlanner::GetSpareBuildings(const PlanType& type)
{
    const PlanLine* line = FindPlanLine(type);
    const double planned = line ? line->buildings : 0.;
    const unsigned capacity = std::max(GetPlanHave(type), GetPlanTarget(planned));
    return capacity > 0 ? std::max(0., capacity + PLAN_TOLERANCE - planned) : 0.;
}

double EconomyPlanner::GetSpareOutput(const std::vector<GoodType>& wares)
{
    const EconomyGraph& graph = civAI_.GetGraph();
    std::vector<PlanType> counted;
    double result = 0;
    for(const GoodType ware : wares)
    {
        for(const unsigned idx : graph.GetProducers(ware))
        {
            const Recipe& recipe = graph.GetRecipes()[idx];
            if(!managed_[recipe.building] || !helpers::contains(recipe.outputs, ware) || !ProducesWare(recipe, ware)
               || helpers::contains(recipe.inputWares, ware) || helpers::contains(counted, TypeOf(recipe)))
                continue;
            counted.push_back(TypeOf(recipe));
            if(GetPlanHave(TypeOf(recipe)) == 0 && !FindPlanLine(TypeOf(recipe)))
                continue;
            result += GetSpareBuildings(TypeOf(recipe)) * PlanOutputPerBuilding(recipe, ware, wares);
        }
    }
    return result;
}

EconomyPlanner::SupplyCost EconomyPlanner::GetSupplyCost(const std::vector<GoodType>& waresIn, const unsigned depth)
{
    const std::vector<GoodType> wares = sorted(waresIn);
    const auto cached = supplyCache_.find(wares);
    if(cached != supplyCache_.end())
        return cached->second;
    SupplyCost best;
    best.possible = false;
    if(depth > MAX_SUPPLY_DEPTH || helpers::contains(supplying_, wares))
    {
        ++supplyLoops_;
        return best;
    }
    const unsigned loopsBefore = supplyLoops_;
    supplying_.push_back(wares);
    const EconomyGraph& graph = civAI_.GetGraph();
    std::vector<BuildingType> seen;
    for(const GoodType ware : wares)
    {
        for(const unsigned idx : graph.GetProducers(ware))
        {
            const Recipe& recipe = graph.GetRecipes()[idx];
            if(helpers::contains(seen, recipe.building) || !helpers::contains(recipe.outputs, ware)
               || !ProducesWare(recipe, ware) || helpers::contains(recipe.inputWares, ware) || !CanAddBuilding(recipe))
                continue;
            seen.push_back(recipe.building);
            const std::optional<PlanOption> option = MakePlanOption(recipe, ware, wares);
            if(!option || option->ownUse > 0)
                continue;
            SupplyCost cost;
            cost.lump = GetFixedCost(TypeOf(recipe));
            cost.perRate = cost.lump / option->output;
            for(const RecipeInput& input : recipe.inputs)
            {
                if(std::any_of(input.wares.begin(), input.wares.end(),
                               [&](const GoodType good) { return ProducesWare(recipe, good); }))
                    continue;
                const double perWare =
                  option->steps
                  * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount()) / 100.;
                const bool covered =
                  std::any_of(input.wares.begin(), input.wares.end(),
                              [this](const GoodType good) { return GetWareStatus(good).state == SupplyState::Surplus; })
                  || GetSpareOutput(input.wares) >= perWare * option->output;
                const SupplyCost sub = GetSupplyCost(input.wares, depth + 1);
                if(sub.possible)
                {
                    cost.perRate += sub.perRate * perWare;
                    if(!covered)
                        cost.lump += sub.lump;
                } else if(!covered)
                    cost.possible = false;
            }
            if(!cost.possible)
                continue;
            if(!best.possible || cost.lump < best.lump || (cost.lump == best.lump && cost.perRate < best.perRate))
                best = cost;
        }
    }
    supplying_.pop_back();
    // Ein Kreis weiter oben kann das Ergebnis verfälschen: nur ohne Kreis merken
    if(supplyLoops_ == loopsBefore || depth == 0)
        supplyCache_[wares] = best;
    return best;
}

double EconomyPlanner::GetChainCost(const std::vector<GoodType>& wares, const double rate)
{
    if(rate <= 1e-6 || std::any_of(wares.begin(), wares.end(), [this](const GoodType good) {
           return GetWareStatus(good).state == SupplyState::Surplus;
       }))
        return 0;
    const double rest = rate - GetSpareOutput(wares);
    if(rest <= 0.05 * rate)
        return 0;
    const SupplyCost cost = GetSupplyCost(wares, 0);
    return cost.possible ? std::max(cost.lump, cost.perRate * rest) : NO_SUPPLY_COST;
}

bool EconomyPlanner::IsOutOfReach(const std::vector<GoodType>& wares, const double rate)
{
    if(GetChainCost(wares, rate) < NO_SUPPLY_COST)
        return false;
    double stock = 0;
    for(const GoodType good : wares)
        stock += snapshot_.inWarehouses[good];
    return stock < rate * SUPPLY_FROM_STOCK_MINUTES;
}

std::vector<std::pair<const RecipeInput*, double>> EconomyPlanner::FindInputsOutOfReach(const PlanOption& option,
                                                                                        const double amount)
{
    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[option.way.recipe];
    std::vector<std::pair<const RecipeInput*, double>> result;
    for(const RecipeInput& input : recipe.inputs)
    {
        if((option.ownUse > 0 && IsOwnUse(input, option.wares))
           || std::any_of(input.wares.begin(), input.wares.end(),
                          [&](const GoodType good) { return ProducesWare(recipe, good); }))
            continue;
        const double perWare =
          option.steps * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount())
          / 100.;
        if(IsOutOfReach(input.wares, amount * perWare))
            result.emplace_back(&input, amount * perWare);
    }
    return result;
}

double EconomyPlanner::GetSuppliedAmount(const PlanOption& option)
{
    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[option.way.recipe];
    double result = std::numeric_limits<double>::max();
    for(const RecipeInput& input : recipe.inputs)
    {
        if((option.ownUse > 0 && IsOwnUse(input, option.wares))
           || std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                  return ProducesWare(recipe, good) || GetWareStatus(good).state == SupplyState::Surplus;
              }))
            continue;
        const double perWare =
          option.steps * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount())
          / 100.;
        if(perWare > 0)
            result = std::min(result, GetSpareOutput(input.wares) / perWare);
    }
    return result;
}

double EconomyPlanner::GetPayback(const PlanOption& option, const double amount, const double value,
                                  const bool existing)
{
    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[option.way.recipe];
    // Vorhandene Gebäude mit freier Leistung: keine eigenen Fixkosten, nur die der Zulieferer, die ihnen fehlen
    const double buildings = existing ? 0. : std::max(1., std::ceil(amount / option.output - PLAN_TOLERANCE));
    const double own = buildings * GetFixedCost(TypeOf(recipe));
    double fixed = own;
    // Zulieferer, die für diese Menge fehlen
    for(const RecipeInput& input : recipe.inputs)
    {
        // Der Verbrauch eines Umwandlers kommt aus dem Bedarf selbst; Saatgut bringt die Plantage mit
        if((option.ownUse > 0 && IsOwnUse(input, option.wares))
           || std::any_of(input.wares.begin(), input.wares.end(),
                          [&](const GoodType good) { return ProducesWare(recipe, good); }))
            continue;
        const double perWare =
          option.steps * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount())
          / 100.;
        fixed += GetChainCost(input.wares, amount * perWare);
    }
    // Wissenspunkte, die der gewünschten Forschung fehlen und die es mitbringt, muss kein anderes Gebäude geben
    const civ::KnowledgePoints& points = player_.GetGameWorld().GetTechTree().GetBuildingKnowledge(recipe.building);
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
    {
        if(lastMissingKnowledge_[type] > 0 && points[type] > 0)
        {
            fixed -= std::min(buildings * points[type],
                              static_cast<double>(lastMissingKnowledge_[type]) / civ::KNOWLEDGE_SCALE)
                     * GetKnowledgePrice(type);
        }
    }
    fixed = std::max(fixed, 0.1 * own);
    // Ein Bedarf muss gedeckt werden, auch wenn die Eingänge so viel wert sind wie das Produkt: mindestens ein Rest
    const double net = std::max(MIN_NET_SHARE * value, value - option.unitCost);
    double payback = fixed / (net * amount);
    // Gegen Hin und Her: Ein Typ, für den schon ein Auftrag in der Liste steht, bleibt die Wahl, bis ein anderer
    // deutlich besser ist
    if(helpers::contains_if(orders_, [&](const Order& order) {
           return order.cause == OrderCause::Goal && order.building == recipe.building
                  && order.state != OrderState::Placed;
       }))
        payback *= ORDERED_PREFERENCE;
    return payback;
}

double EconomyPlanner::GetToolGain(const Recipe& recipe, const GoodType tool) const
{
    const civ::Content& content = civ::getActiveContent();
    const civ::ToolInfo* info = content.GetTool(tool);
    const unsigned baseSpeed = content.GetBuildingTools(recipe.building).baseSpeed;
    if(!info || baseSpeed == 0)
        return 0;
    double speed = static_cast<double>(info->speed) / baseSpeed;
    switch(recipe.source.kind)
    {
        case SourceKind::None:
        case SourceKind::Ore:
        case SourceKind::Water: break;
        // Der Weg zur Quelle wird nicht kürzer (nofBuildingWorker::TryToWork)
        default: speed *= 0.5; break;
    }
    double bonus = 0;
    for(const GoodType good : recipe.outputs)
        bonus += info->GetOutputBonus(good) / static_cast<double>(recipe.outputs.size());
    return (1. + speed) * (1. + bonus / std::max(1u, recipe.outputRatio)) - 1.;
}

void EconomyPlanner::UpdateToolOptions()
{
    // Je Gebäudetyp mit leeren Werkzeugplätzen das Werkzeug, das sich am schnellsten bezahlt macht. Der Werkzeugmacher
    // füllt alle leeren Plätze, für die er ein Werkzeug hat: Seine Fixkosten (0, wenn er schon steht und Zeit hat) und
    // die seiner Zulieferer teilen sich auf den Nutzen aller dieser Plätze auf. Beispiel: Copperworks für 1 Holzfäller
    // lohnen sich nicht, für 3 Holzfäller, 2 Steinbrüche und 4 Farmen schon
    toolOptions_.clear();
    toolsPlanned_.clear();
    const civ::Content& content = civ::getActiveContent();
    if(!content.HasToolReform())
        return;
    const EconomyGraph& graph = civAI_.GetGraph();
    const civ::WareValues& worths = GetWorths();
    const civ::WareDistribution& distribution = player_.GetWareDistribution();
    struct Place
    {
        BuildingType building;
        unsigned empties;
        GoodType tool;
        double gain, benefit;
        unsigned maker;
    };
    std::vector<Place> places;
    std::map<GoodType, std::optional<unsigned>> makers;
    const auto getMaker = [&](const GoodType tool) {
        const auto it = makers.find(tool);
        if(it != makers.end())
            return it->second;
        std::optional<unsigned> maker;
        for(const WayCheck& way : RankProducers(tool, 0))
        {
            const Recipe& recipe = graph.GetRecipes()[way.recipe];
            if(!way.blocked && (way.canAdd || GetPlanHave(TypeOf(recipe)) > 0)
               && helpers::contains(recipe.outputs, tool))
            {
                maker = way.recipe;
                break;
            }
        }
        makers.emplace(tool, maker);
        return maker;
    };
    for(const Recipe& recipe : graph.GetBuildingRecipes())
    {
        if(!managed_[recipe.building] || !BuildingProperties::IsUsual(recipe.building) || recipe.outputs.empty())
            continue;
        const civ::BuildingTools& tools = content.GetBuildingTools(recipe.building);
        // Ohne Grundtempo arbeitet es ohne Werkzeug gar nicht: Das ist das Werkzeug-Ziel, kein Bonus
        if(tools.slots.empty() || tools.baseSpeed == 0)
            continue;
        // Mehr von etwas, das Überschuss ist, bringt nichts
        if(std::all_of(recipe.outputs.begin(), recipe.outputs.end(),
                       [&](const GoodType good) { return distribution.IsUnwanted(good); }))
            continue;
        double valuePerStep = 0;
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            const unsigned outSteps = k < recipe.outputSteps.size() ? std::max(1u, recipe.outputSteps[k]) : 100u;
            valuePerStep += toMinutes(worths.GetWorth(recipe.outputs[k])) * recipe.outputRatio / outSteps
                            / static_cast<double>(recipe.outputs.size());
        }
        const double steps = PlanStepsPerBuilding(recipe);
        for(unsigned i = 0; i < tools.slots.size(); ++i)
        {
            unsigned empties = 0;
            for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
            {
                const std::vector<nobUsual::ToolSlot>& slots = building->GetToolSlots();
                if(building->HasWorker() && i < slots.size() && slots[i].tool == GoodType::Nothing
                   && slots[i].spare == GoodType::Nothing && !slots[i].ordered)
                    ++empties;
            }
            if(empties == 0)
                continue;
            // Je Werkzeugmacher das beste seiner Werkzeuge für diesen Platz
            std::map<unsigned, Place> bestOfMaker;
            for(const GoodType tool : tools.slots[i].wares)
            {
                const civ::ToolInfo* info = content.GetTool(tool);
                const std::optional<unsigned> maker = getMaker(tool);
                if(!info || info->durability == 0 || !maker)
                    continue;
                const double gain = GetToolGain(recipe, tool);
                const double benefit = steps * (valuePerStep * gain - GetInputPrice({tool}) / info->durability);
                if(gain <= 0 || benefit <= 0)
                    continue;
                const auto it = bestOfMaker.find(*maker);
                if(it == bestOfMaker.end() || benefit > it->second.benefit)
                    bestOfMaker[*maker] = {recipe.building, empties, tool, gain, benefit, *maker};
            }
            for(const auto& entry : bestOfMaker)
                places.push_back(entry.second);
        }
    }
    // Je Werkzeugmacher: seine Fixkosten und die seiner Zulieferer, geteilt durch den Nutzen aller Plätze. -1: Ein
    // Eingang ist nicht zu bekommen
    std::map<unsigned, double> paybacks;
    for(const Place& place : places)
    {
        if(paybacks.count(place.maker))
            continue;
        const Recipe& maker = graph.GetRecipes()[place.maker];
        double benefit = 0, toolsPerMinute = 0;
        for(const Place& other : places)
        {
            if(other.maker != place.maker)
                continue;
            benefit += other.empties * other.benefit;
            toolsPerMinute += other.empties / TOOL_FILL_MINUTES;
        }
        double fixed = GetSpareBuildings(TypeOf(maker)) > 0 ? 0. : GetFixedCost(TypeOf(maker));
        if(const std::optional<PlanOption> option = MakePlanOption(maker, place.tool, {place.tool}))
        {
            for(const RecipeInput& input : maker.inputs)
            {
                const double rate =
                  toolsPerMinute * option->steps
                  * (input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount()) / 100.;
                if(IsOutOfReach(input.wares, rate))
                {
                    paybacks[place.maker] = -1.;
                    break;
                }
                fixed += GetChainCost(input.wares, rate);
            }
        }
        paybacks.emplace(place.maker, fixed / std::max(1e-6, benefit));
    }
    for(const Place& place : places)
    {
        const double payback = paybacks[place.maker];
        if(payback < 0)
            continue;
        const auto it = toolOptions_.find(place.building);
        // Bei gleicher Amortisationszeit (beide Werkzeugmacher stehen): das mit dem größeren Nutzen
        if(it != toolOptions_.end()
           && (it->second.payback < payback || (it->second.payback == payback && it->second.gain >= place.gain)))
            continue;
        const Recipe& maker = graph.GetRecipes()[place.maker];
        ToolOption option;
        option.tool = place.tool;
        option.empties = place.empties;
        option.gain = place.gain;
        option.payback = payback;
        const unsigned window = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
        const auto& finished = player_.GetBuildingRegister().GetBuildings(maker.building);
        option.stalled =
          snapshot_.inWarehouses[place.tool] == 0
          && std::any_of(finished.begin(), finished.end(),
                         [&](const nobUsual* building) { return building->GetFinishedGF() + window <= currentGF_; })
          && player_.GetEconomyStatistics().GetProducedBy(maker.building, place.tool, BALANCE_MINUTES, currentGF_) == 0;
        toolOptions_[place.building] = option;
    }
}

void EconomyPlanner::PlanDemand(const std::vector<GoodType>& waresIn, const double demanded, const PlanGoal goal,
                                const std::string& why, const unsigned depth, const GoodType root)
{
    if(demanded <= 1e-6 || depth > 10)
        return;
    std::vector<GoodType> wares = waresIn;
    helpers::erase(wares, GoodType::Nothing);
    if(wares.empty())
        return;
    // Ein Kreis: eine der Waren wird weiter oben in dieser Kette schon geplant
    if(std::any_of(wares.begin(), wares.end(),
                   [this](const GoodType good) { return helpers::contains(planning_, good); }))
        return;
    // Was die Abnehmer weiter oben in der Kette zurückgeben, muss niemand neu herstellen (F-131). Beispiel: Die Kitchen
    // braucht 1 Water je Schritt, der Well dafür 1 WoodenBucket, und die Kitchen gibt 0,9 zurück: Die WoodWorkshop muss
    // nur 0,1 Eimer je Schritt herstellen
    double perMinute = demanded;
    for(const GoodType good : wares)
    {
        const auto it = returning_.find(good);
        if(it == returning_.end())
            continue;
        const double part = std::min(perMinute, it->second);
        perMinute -= part;
        it->second -= part;
    }
    if(perMinute <= 1e-6)
        return;
    const std::vector<Recipe>& recipes = civAI_.GetGraph().GetRecipes();
    const double value = GetDemandValue(wares);
    const std::vector<PlanOption> options = GetPlanOptions(wares);
    // Vorrang vor der Amortisationszeit: kein fehlendes Baumaterial (der Kreis um Rope), eine Ware, die bei jedem
    // Arbeitsschritt kommt, kein Baumaterial für einen anderen Zweck
    const auto rankOf = [](const PlanOption& option) {
        return (option.way.lacksMaterial ? 4u : 0u) + (option.everyStep ? 0u : 2u) + (option.takenBySites ? 1u : 0u);
    };
    std::vector<const PlanOption*> usable;
    for(const PlanOption& option : options)
    {
        if(!option.way.blocked)
            usable.push_back(&option);
    }
    // Umwandler nach den anderen: Sie verarbeiten, was die anderen herstellen
    std::stable_sort(usable.begin(), usable.end(), [&](const PlanOption* lhs, const PlanOption* rhs) {
        if((lhs->ownUse > 0) != (rhs->ownUse > 0))
            return rhs->ownUse > 0;
        const unsigned lhsRank = rankOf(*lhs) & 3u, rhsRank = rankOf(*rhs) & 3u;
        return lhsRank != rhsRank ? lhsRank < rhsRank : lhs->unitCost < rhs->unitCost;
    });
    struct Share
    {
        /// Nullptr: ein Werkzeug für vorhandene Gebäude
        const PlanOption* option;
        double amount;
        std::string compare;
        GoodType tool = GoodType::Nothing;
        BuildingType toolFor = BuildingType::Headquarters;
        double toolRate = 0;
    };
    std::vector<Share> shares;
    const double tiny = perMinute * 1e-3;
    // rest: noch nicht gedeckt. flow: was die anderen Erzeuger für diesen Bedarf herstellen und noch kein Umwandler
    // nimmt
    double rest = perMinute, flow = 0;
    // 1. Freie Leistung: vorhandene Gebäude (auch pausierte), Baustellen und was schon im Plan steht, so weit auch ihre
    // Eingänge schon frei sind. Beispiel: 11 AdobeProducer stehen, es gibt aber nur 1 DiggingPit: Nur der Teil, für den
    // der Lehm reicht, ist umsonst; mehr kostet neue DiggingPits (Möglichkeit in 2.)
    std::map<const PlanOption*, double> remaining;
    for(const PlanOption* option : usable)
    {
        const double capacity = GetSpareBuildings(TypeOf(recipes[option->way.recipe])) * option->output;
        remaining[option] = capacity;
        double can = std::min(capacity, GetSuppliedAmount(*option));
        if(option->ownUse > 0)
            can = std::min(can, flow / option->ownUse);
        const double take = std::min(rest, can);
        if(take <= tiny)
            continue;
        shares.push_back({option, take, std::string()});
        remaining[option] -= take;
        flow += option->ownUse > 0 ? -take * option->ownUse : take;
        rest -= take;
        if(rest <= tiny)
            break;
    }
    // 2. Die Möglichkeit mit der kleinsten Amortisationszeit für die nächste Menge, bis der Bedarf gedeckt ist
    // Neue Gebäude eines Typs, dessen vorhandene noch frei sind, gibt es nicht: erst sie, dann neue
    // Eine Möglichkeit, der ein Eingang fehlt und deren Zulieferer es nicht geben kann, zählt nicht (F-256, Regel 2).
    // Die beste davon merken: Gibt es sonst keine, sucht die KI nach dem Eingang (Land, Forschung)
    const PlanOption* unsupplied = nullptr;
    const auto isSupplied = [&](const PlanOption* option, const double amount) {
        if(FindInputsOutOfReach(*option, amount).empty())
            return true;
        if(!unsupplied || rankOf(*option) < rankOf(*unsupplied)
           || (rankOf(*option) == rankOf(*unsupplied) && option->unitCost < unsupplied->unitCost))
            unsupplied = option;
        return false;
    };
    for(unsigned round = 0; round < MAX_PLAN_ROUNDS && rest > tiny; ++round)
    {
        struct Candidate
        {
            std::string name;
            double payback;
        };
        std::vector<Candidate> candidates;
        const PlanOption *primary = nullptr, *converter = nullptr;
        double primaryPayback = 0, converterPayback = 0, converterAmount = 0;
        const auto consider = [&](const PlanOption* option, const double amount, const PlanOption*& best,
                                  double& bestPayback) {
            if(!isSupplied(option, amount))
                return false;
            const double payback = GetPayback(*option, amount, value);
            candidates.push_back({buildingName(recipes[option->way.recipe].building), payback});
            const unsigned rank = rankOf(*option), bestRank = best ? rankOf(*best) : 0u;
            if(best && (rank > bestRank || (rank == bestRank && payback >= bestPayback)))
                return false;
            best = option;
            bestPayback = payback;
            return true;
        };
        for(const PlanOption* option : usable)
        {
            if(option->way.canAdd && option->ownUse <= 0 && remaining[option] <= tiny)
                consider(option, rest, primary, primaryPayback);
        }
        for(const PlanOption* option : usable)
        {
            if(!option->way.canAdd || option->ownUse <= 0 || remaining[option] > tiny)
                continue;
            // So viel, wie es zu verarbeiten gibt; ist alles verarbeitet, so viel wie mit neuen Erzeugern dazu käme
            const double amount = flow > tiny ? std::min(rest, flow / option->ownUse) :
                                  primary     ? rest / (1. + option->ownUse) :
                                                0.;
            if(amount > tiny && consider(option, amount, converter, converterPayback))
                converterAmount = amount;
        }
        // Ein Umwandler, dem Baumaterial fehlt, verdrängt keinen Erzeuger ohne dieses Problem
        if(converter && primary && rankOf(*converter) > rankOf(*primary))
            converter = nullptr;
        // Werkzeuge für vorhandene Gebäude, die die Ware herstellen
        const PlanOption* toolOption = nullptr;
        ToolOption tool;
        double toolAmount = 0;
        for(const PlanOption* option : usable)
        {
            const BuildingType bld = recipes[option->way.recipe].building;
            const auto it = toolOptions_.find(bld);
            if(option->ownUse > 0 || it == toolOptions_.end() || helpers::contains(toolsPlanned_, bld))
                continue;
            candidates.push_back({wareName(it->second.tool) + " für " + buildingName(bld), it->second.payback});
            if(toolOption && it->second.payback >= tool.payback)
                continue;
            toolOption = option;
            tool = it->second;
            toolAmount = tool.empties * option->output * tool.gain;
        }
        // Freie Leistung vorhandener Gebäude, denen Zulieferer fehlen: Es kostet nur die Zulieferer
        const PlanOption* idle = nullptr;
        double idlePayback = 0, idleAmount = 0;
        for(const PlanOption* option : usable)
        {
            double amount = std::min(rest, remaining[option]);
            if(option->ownUse > 0)
                amount = std::min(amount, flow / option->ownUse);
            if(amount <= tiny || !isSupplied(option, amount))
                continue;
            const double payback = GetPayback(*option, amount, value, true);
            candidates.push_back({"vorhandene " + buildingName(recipes[option->way.recipe].building), payback});
            if(idle && payback >= idlePayback)
                continue;
            idle = option;
            idlePayback = payback;
            idleAmount = amount;
        }
        if(!primary && !toolOption && !idle && !(converter && flow > tiny))
            break;
        // Forschung nach Wert: ein gesperrter Erzeuger, der sich mit seiner Forschung schneller bezahlt macht
        if(round == 0 && primary)
        {
            const double best = converter ? std::min(primaryPayback, converterPayback) : primaryPayback;
            PlanResearchByValue(wares, rest, value, best, goal);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const Candidate& lhs, const Candidate& rhs) { return lhs.payback < rhs.payback; });
        const auto compareText = [&](const std::string& name, const double payback) {
            std::string text = "Amortisation " + num(payback) + " min";
            unsigned shown = 0;
            for(const Candidate& candidate : candidates)
            {
                if(candidate.name == name || shown >= 2u)
                    continue;
                text += (shown == 0 ? " gegen " : ", ") + candidate.name + " " + num(candidate.payback) + " min";
                ++shown;
            }
            return text;
        };
        if(idle && (!primary || idlePayback <= primaryPayback) && (!converter || idlePayback <= converterPayback)
           && (!toolOption || idlePayback <= tool.payback))
        {
            shares.push_back(
              {idle, idleAmount,
               compareText("vorhandene " + buildingName(recipes[idle->way.recipe].building), idlePayback)});
            remaining[idle] -= idleAmount;
            flow += idle->ownUse > 0 ? -idleAmount * idle->ownUse : idleAmount;
            rest -= idleAmount;
            continue;
        }
        const bool useTool = toolOption && (!primary || tool.payback <= primaryPayback)
                             && (!converter || tool.payback <= converterPayback);
        if(useTool)
        {
            const BuildingType bld = recipes[toolOption->way.recipe].building;
            toolsPlanned_.push_back(bld);
            Share share{nullptr, toolAmount,
                        compareText(wareName(tool.tool) + " für " + buildingName(bld), tool.payback)};
            share.tool = tool.tool;
            share.toolFor = bld;
            // Was im Lager liegt, holen sich die Gebäude selbst. Der Rest in TOOL_FILL_MINUTES, danach der Verschleiß
            const civ::ToolInfo* info = civ::getActiveContent().GetTool(tool.tool);
            const unsigned stock = snapshot_.inWarehouses[tool.tool];
            share.toolRate = (tool.empties > stock ? tool.empties - stock : 0u) / TOOL_FILL_MINUTES
                             + tool.empties * PlanStepsPerBuilding(recipes[toolOption->way.recipe])
                                 / std::max(1u, info ? info->durability : 1u);
            shares.push_back(std::move(share));
            // Der Werkzeugmacher steht, macht aber keines: Die Menge ist nicht sicher, die nächste Möglichkeit kommt
            // dazu
            if(!tool.stalled)
            {
                flow += std::min(rest, toolAmount);
                rest -= std::min(rest, toolAmount);
            }
            continue;
        }
        if(converter && (flow > tiny || primary) && (!primary || converterPayback < primaryPayback))
        {
            if(flow > tiny)
            {
                shares.push_back(
                  {converter, converterAmount,
                   compareText(buildingName(recipes[converter->way.recipe].building), converterPayback)});
                flow -= converterAmount * converter->ownUse;
                rest -= converterAmount;
                continue;
            }
            // Alles Vorhandene wird schon verarbeitet: neue Erzeuger nur für den Teil, den der Umwandler danach braucht
            const double amount = rest * converter->ownUse / (1. + converter->ownUse);
            shares.push_back({primary, amount,
                              compareText(buildingName(recipes[primary->way.recipe].building), primaryPayback)
                                + ", der Rest aus " + buildingName(recipes[converter->way.recipe].building)});
            flow += amount;
            rest -= amount;
            continue;
        }
        shares.push_back(
          {primary, rest, compareText(buildingName(recipes[primary->way.recipe].building), primaryPayback)});
        rest = 0;
    }
    // 3. Eintragen und die Eingänge weitergeben
    for(const Share& share : shares)
    {
        if(share.option)
            AddToPlan(*share.option, wares, share.amount, goal, why, depth, root, share.compare);
        else
        {
            goalNotes_.push_back("Werkzeug statt neuem Gebäude: " + wareName(share.tool) + " für "
                                 + buildingName(share.toolFor) + " (" + share.compare + ")");
            PlanDemand({share.tool}, share.toolRate, goal,
                       wareName(share.tool) + " für " + buildingName(share.toolFor) + " ← " + why, depth + 1, root);
        }
    }
    if(rest > std::max(tiny, 0.02 * perMinute))
    {
        if(unsupplied)
        {
            // Nur der Weg zum fehlenden Eingang: Seine Erzeuger brauchen Land oder Forschung. Das Gebäude selbst kommt
            // erst, wenn der Eingang möglich ist
            const Recipe& recipe = recipes[unsupplied->way.recipe];
            const auto missing = FindInputsOutOfReach(*unsupplied, rest);
            std::string names;
            for(const auto& entry : missing)
                names += (names.empty() ? "" : ", ") + shortWares(entry.first->wares);
            if(!planBlocked_.count(unsupplied->good))
            {
                planBlocked_[unsupplied->good] =
                  buildingName(recipe.building) + ": " + names + " ist nicht zu bekommen – für " + shortenWhy(why);
            }
            planning_.push_back(unsupplied->good);
            for(const auto& [input, rate] : missing)
            {
                PlanDemand(input->wares, rate, goal,
                           shortWares(input->wares) + " für " + buildingName(recipe.building) + " ← " + why, depth + 1,
                           root);
            }
            planning_.pop_back();
        }
        PlanBlockedDemand(wares, options, !shares.empty(), goal, why);
    }
}

void EconomyPlanner::AddToPlan(const PlanOption& option, const std::vector<GoodType>& wares, const double amount,
                               const PlanGoal goal, const std::string& why, const unsigned depth, GoodType root,
                               const std::string& compare)
{
    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[option.way.recipe];
    if(goal == PlanGoal::Material && root == GoodType::Nothing)
        root = option.good;
    const double steps = amount * option.steps;
    PlanLine& line = GetPlanLine(TypeOf(recipe), goal, depth);
    if(line.ware == GoodType::Nothing || (goal <= line.goal && line.why.empty()))
    {
        line.ware = option.good;
        line.why = shortenWhy(why);
    }
    // Hergestellt wird auch, was ein Umwandler selbst verbraucht
    if(line.ware == option.good)
        line.perMinute += amount * (1. + option.ownUse);
    line.steps += steps;
    line.buildings += amount / option.output;
    if(!option.way.canAdd)
        line.canAdd = false;
    if(line.compare.empty())
        line.compare = compare;
    if(root != GoodType::Nothing && !helpers::contains(line.forMaterial, root))
        line.forMaterial.push_back(root);
    // Die Eingänge: so viel, wie diese Schritte verbrauchen. Einen Eingang, den das Gebäude selbst herstellt (Saatgut
    // der Plantagen), bringt es selbst mit; was ein Umwandler aus dem Bedarf selbst nimmt, ist schon eingeplant
    for(const GoodType good : recipe.returned)
    {
        if(ProducesWare(recipe, good))
            returning_[good] += steps * GetPiecesPerStep(recipe, good);
    }
    planning_.push_back(option.good);
    for(const RecipeInput& input : recipe.inputs)
    {
        if((option.ownUse > 0 && IsOwnUse(input, wares))
           || std::any_of(input.wares.begin(), input.wares.end(),
                          [&](const GoodType ware) { return ProducesWare(recipe, ware); }))
            continue;
        const unsigned perStep = input.wares.size() == 1u ? input.AmountOf(input.wares.front()) : input.AverageAmount();
        PlanDemand(input.wares, steps * perStep / 100., goal,
                   shortWares(input.wares) + " für " + buildingName(recipe.building) + " ← " + why, depth + 1, root);
    }
    planning_.pop_back();
}

void EconomyPlanner::PlanBlockedDemand(const std::vector<GoodType>& wares, const std::vector<PlanOption>& options,
                                       const bool someCovered, const PlanGoal goal, const std::string& why)
{
    // Kein Erzeuger kann jetzt gebaut werden (oder keiner mehr). Ist einer nur nicht erforscht: die Forschung dahin
    // vormerken (die billigste zuerst, das wichtigere Ziel vor dem weniger wichtigen; deckt etwas schon einen Teil des
    // Bedarfs, nach den Waren desselben Ziels, die gar nichts deckt)
    bool research = false;
    const std::vector<Recipe>& recipes = civAI_.GetGraph().GetRecipes();
    for(const GoodType ware : wares)
    {
        for(const unsigned idx : civAI_.GetGraph().GetProducers(ware))
        {
            const Recipe& recipe = recipes[idx];
            const std::optional<ResearchTarget> target = GetLockedTarget(recipe, ware);
            if(!managed_[recipe.building] || !helpers::contains(recipe.outputs, ware))
                continue;
            if(!target)
            {
                // Das Gebäude selbst ist erforscht, vielleicht fehlt die Forschung für einen Zulieferer. Beispiel: Die
                // Brauerei ist erforscht, der Brunnen für ihr Wasser nicht
                std::vector<GoodType> checked{ware};
                research |= AddResearchForInputs(
                  recipe, static_cast<double>(goal) * GOAL_URGENCY_STEP + (someCovered ? PARTLY_COVERED_URGENCY : 0.),
                  checked);
                continue;
            }
            // Ein Umwandler nützt nichts ohne seinen Eingang. Beispiel: Ohne Bäume im Gebiet und ohne Holzfäller deckt
            // ein Sägewerk kein Baumaterial, seine Forschung kostet nur Gebäude für Wissenspunkte
            const bool noInput = std::any_of(recipe.inputs.begin(), recipe.inputs.end(), [&](const RecipeInput& input) {
                return IsOwnUse(input, wares)
                       && std::none_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                              const std::vector<WayCheck> ways = RankProducers(good, 0);
                              return producible_[good] || (!ways.empty() && !ways.front().blocked);
                          });
            });
            if(noInput)
                continue;
            const int distance = GetResearchDistance(*target);
            if(distance >= 1000000)
                continue;
            AddResearchNeed(*target, static_cast<double>(goal) * GOAL_URGENCY_STEP
                                       + (someCovered ? PARTLY_COVERED_URGENCY : 0.) + distance);
            research = true;
        }
    }
    // Der beste gesperrte Weg (oder der, von dem nur kein weiteres Gebäude Platz hat) nennt den Grund
    const PlanOption* best = nullptr;
    for(const PlanOption& option : options)
    {
        if(option.way.blocked || !option.way.canAdd)
        {
            if(!best || (best->way.blocked && !option.way.blocked)
               || (best->way.blocked == option.way.blocked && best->way.numNew > option.way.numNew))
                best = &option;
        }
    }
    // Die Quelle liegt nur außerhalb des Gebiets: ein Militärgebäude dafür. Gibt es mehrere Quellen (jede Ware eines
    // Eingangs mit Auswahl), zieht die Ausdehnung zu allen; ein Militärgebäude kommt für die erste Quelle, für die
    // nicht schon eines ohne Bauplatz an der Grenze wartet. Decken vorhandene Gebäude einen Teil, zieht nur die
    // Ausdehnung dorthin
    std::vector<WayCheck::OutsideSource> outside;
    if(best)
    {
        outside = best->way.outsideAll;
        if(best->way.outside && outside.empty())
            outside.push_back({best->way.outsideBuilding, best->way.outsideWare, best->way.outsideSource});
    }
    bool territoryOrdered = someCovered;
    for(const WayCheck::OutsideSource& entry : outside)
    {
        if(!helpers::contains_if(outsideSources_,
                                 [&](const auto& other) { return sameSource(other.first, entry.source); }))
            outsideSources_.emplace_back(entry.source, entry.ware);
        if(territoryOrdered)
            continue;
        const auto existing = std::find_if(orders_.begin(), orders_.end(), [&](const Order& order) {
            return order.cause == OrderCause::Territory && order.territory == TerritoryNeed::Source
                   && sameSource(order.territorySource, entry.source);
        });
        if(existing != orders_.end() && existing->state == OrderState::Blocked
           && existing->retry.kind == RetryCondition::Kind::NoPlace)
            continue;
        AddTerritoryOrder(TerritoryNeed::Source, 0, entry.ware, entry.building, entry.source);
        territoryOrdered = true;
    }
    std::string text = !best || best->way.reason.empty() ? std::string("kein Erzeuger") : best->way.reason;
    if(someCovered)
        text = "nur zum Teil gedeckt, " + text;
    if(research)
        text += "; Forschung vorgemerkt";
    if(best && best->way.outside)
        text += (someCovered ? "; die Ausdehnung zieht zu " : "; Militärgebäude für ")
                + civAI_.GetGraph().GetSourceName(best->way.outsideSource);
    const GoodType good = best ? best->good : wares.front();
    if(!planBlocked_.count(good))
        planBlocked_[good] = text + " – für " + shortenWhy(why);
}

bool EconomyPlanner::AddResearchForInputs(const Recipe& recipe, const double urgency, std::vector<GoodType>& checked)
{
    const EconomyGraph& graph = civAI_.GetGraph();
    bool result = false;
    for(const RecipeInput& input : recipe.inputs)
    {
        // Zu einer der Waren gibt es einen Weg, oder das Gebäude stellt sie selbst her: Dieser Eingang ist nicht der
        // Grund
        const bool possible = std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
            const std::vector<WayCheck> ways = RankProducers(good, 0);
            return producible_[good] || ProducesWare(recipe, good) || (!ways.empty() && !ways.front().blocked);
        });
        if(possible)
            continue;
        for(const GoodType good : input.wares)
        {
            if(helpers::contains(checked, good))
                continue;
            checked.push_back(good);
            for(const unsigned idx : graph.GetProducers(good))
            {
                const Recipe& producer = graph.GetRecipes()[idx];
                if(!managed_[producer.building] || !helpers::contains(producer.outputs, good))
                    continue;
                const std::optional<ResearchTarget> target = GetLockedTarget(producer, good);
                if(!target)
                {
                    result |= AddResearchForInputs(producer, urgency, checked);
                    continue;
                }
                // Seine Quelle muss es im Gebiet geben, sonst hilft die Forschung nicht
                const Source source = GetNeededSource(producer);
                const int distance = GetResearchDistance(*target);
                if(distance >= 1000000
                   || (source.kind != SourceKind::None && civAI_.GetMap().GetTotalOwned().GetAmount(source) == 0))
                    continue;
                AddResearchNeed(*target, urgency + distance);
                result = true;
            }
        }
    }
    return result;
}

void EconomyPlanner::AddResearchNeed(const ResearchTarget& target, const double urgency)
{
    const auto it = researchNeeds_.find(target);
    if(it == researchNeeds_.end())
        researchNeeds_.emplace(target, urgency);
    else
        it->second = std::min(it->second, urgency);
}

void EconomyPlanner::PlanResearchByValue(const std::vector<GoodType>& wares, const double amount, const double value,
                                         const double bestPayback, const PlanGoal goal)
{
    // Beispiel: Das Sägewerk kostet 6 Industrie-Wissenspunkte und macht Baumaterial viel billiger als neue Holzfäller:
    // Es wird erforscht, sobald mehr Baumaterial gebraucht wird, als die vorhandenen Gebäude herstellen
    const std::vector<Recipe>& recipes = civAI_.GetGraph().GetRecipes();
    // Freie Wissenspunkte sind schon da: Nur was fehlt, müssen neue Gebäude geben
    const civ::KnowledgePoints available = civ::calcAvailableKnowledge(player_);
    double freePoints = 0, price = 0;
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
    {
        if(type == civ::KnowledgeType::Military)
            continue;
        freePoints += std::max(0, available[type]) / static_cast<double>(civ::KNOWLEDGE_SCALE);
        price = std::max(price, GetKnowledgePrice(type));
    }
    for(unsigned idx = 0; idx < recipes.size(); ++idx)
    {
        const Recipe& recipe = recipes[idx];
        if(!managed_[recipe.building])
            continue;
        const auto good = std::find_if(recipe.outputs.begin(), recipe.outputs.end(), [&](const GoodType output) {
            return helpers::contains(wares, output) && !helpers::contains(recipe.inputWares, output)
                   && GetLockedTarget(recipe, output);
        });
        if(good == recipe.outputs.end())
            continue;
        const ResearchTarget target = *GetLockedTarget(recipe, *good);
        const int distance = GetResearchDistance(target);
        if(distance >= 1000000)
            continue;
        const Source source = GetNeededSource(recipe);
        if(source.kind != SourceKind::None && civAI_.GetMap().GetTotalOwned().GetAmount(source) == 0)
            continue;
        std::optional<PlanOption> option = MakePlanOption(recipe, *good, wares);
        if(!option)
            continue;
        option->way.recipe = idx;
        // Ein Umwandler deckt höchstens den Teil, zu dem die anderen Erzeuger ihm den Eingang geben
        const double part = option->ownUse > 0 ? amount / (1. + option->ownUse) : amount;
        const double net = std::max(MIN_NET_SHARE * value, value - option->unitCost);
        const double payback =
          GetPayback(*option, part, value) + std::max(0., distance - freePoints) * price / (net * part);
        if(payback < RESEARCH_ADVANTAGE * bestPayback)
        {
            AddResearchNeed(target, static_cast<double>(goal) * GOAL_URGENCY_STEP + VALUE_RESEARCH_URGENCY + distance);
            goalNotes_.push_back("Forschung nach Wert: " + GetTargetName(target) + " für " + shortWares(wares)
                                 + ", Amortisation mit Forschung " + num(payback) + " min gegen " + num(bestPayback)
                                 + " min ohne");
        }
    }
}

void EconomyPlanner::PlanGoals()
{
    plan_.clear();
    goalNotes_.clear();
    planBlocked_.clear();
    planning_.clear();
    returning_.clear();
    researchNeeds_.clear();
    outsideSources_.clear();
    lastMissingKnowledge_ = missingKnowledge_;
    missingKnowledge_ = {};
    supplyCache_.clear();
    UpdateToolOptions();
    const civ::Content& content = civ::getActiveContent();

    // Versorgung der Siedler (T18 „Wohnhäuser“): vor allem anderen
    PlanSupply();
    supplyCache_.clear();

    // 1. Baumaterial
    {
        std::string note;
        const auto material = GetMaterialGoal(note);
        goalNotes_.push_back(std::string("Baumaterial: ") + (note.empty() ? "nichts nötig" : note));
        for(const auto& [wares, perMinute] : material)
            PlanDemand(wares, perMinute, PlanGoal::Material, shortWares(wares) + " für Baumaterial", 0);
    }

    // 2. Werkzeuge: für Aufträge, die auf ein Werkzeug warten, für stehende Gebäude ohne Werkzeug (sie arbeiten ohne
    //    es nicht) und für fehlende Bauarbeiter (sie werden aus einem Gehilfen und ihrem Werkzeug). Werkzeuge, die ein
    //    Gebäude nur schneller machen, sind kein Ziel, sondern eine Möglichkeit, mehr herzustellen (PlanDemand)
    supplyCache_.clear();
    {
        std::map<std::vector<GoodType>, unsigned> lacking;
        for(const Order& order : orders_)
        {
            if(order.state == OrderState::Blocked && order.retry.kind == RetryCondition::Kind::Tool)
            {
                for(const std::vector<GoodType>& entry : order.waitEntries)
                    ++lacking[sorted(entry)];
            }
        }
        // Jedes fertige Gebäude der verwalteten Typen wird angesehen (die Diagnosen dieses Schritts sind hier noch
        // nicht alle berechnet)
        for(const Recipe& recipe : civAI_.GetGraph().GetBuildingRecipes())
        {
            if(!managed_[recipe.building] || !BuildingProperties::IsUsual(recipe.building))
                continue;
            for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
            {
                std::vector<GoodType> missing;
                const Diagnosis diagnosis = GetDiagnosis(*building, recipe, missing);
                if(diagnosis != Diagnosis::NoTool)
                    continue;
                // Die Werkzeuge seiner Plätze
                std::vector<GoodType> anyOf;
                if(content.HasToolReform())
                {
                    for(const civ::BuildingTools::Slot& slot : content.GetBuildingTools(recipe.building).slots)
                    {
                        for(const GoodType good : slot.wares)
                        {
                            const civ::ToolInfo* info = content.GetTool(good);
                            if(info && info->speed > 0 && !helpers::contains(anyOf, good))
                                anyOf.push_back(good);
                        }
                    }
                }
                if(!anyOf.empty())
                    ++lacking[sorted(anyOf)];
            }
        }
        unsigned buildersMissing = snapshot_.jobsWanted[Job::Builder];
        buildersMissing += static_cast<unsigned>(std::count_if(orders_.begin(), orders_.end(), [](const Order& order) {
            return order.state == OrderState::Blocked && order.retry.kind == RetryCondition::Kind::Builder;
        }));
        const std::vector<GoodType> builderTools = content.GetJobTools(Job::Builder);
        if(buildersMissing > 0 && !builderTools.empty() && GetBuilderToolStock() == 0)
            lacking[sorted(builderTools)] += buildersMissing;
        std::ostringstream out;
        for(const auto& [wares, count] : lacking)
        {
            PlanDemand(wares, PLAN_SAFETY * count / TOOL_HORIZON_MINUTES, PlanGoal::Tools,
                       shortWares(wares) + " für Werkzeuge", 0);
            out << (out.tellp() > 0 ? "; " : "") << shortWares(wares) << " " << count << " fehlen";
        }
        goalNotes_.push_back("Werkzeuge: " + (out.tellp() > 0 ? out.str() : std::string("keine fehlen")));
    }

    // 3. Soldaten (F-114, Nutzer 2026-12-17): kein Ziel von Beginn an. Es gilt, sobald die Soldaten im Lager über der
    //    Reserve nicht mehr für die Vorlaufzeit der eigenen Kette reichen (SOLDIER_LEAD_MINUTES). Verbrauch: Soldaten,
    //    die in den letzten 10 Minuten in Militärgebäude gingen, mindestens was die geplante Ausdehnung braucht (das
    //    kleinste Militärgebäude alle EXPANSION_MINUTES). Jeder Soldat braucht je eine Ware der Rekrutierung
    supplyCache_.clear();
    {
        double expansion = 0;
        if(const auto military = aijh_.GetConstruction().GetSmallestAllowedMilBuilding())
            expansion = content.GetMilitaryValues(*military).soldiers / EXPANSION_MINUTES;
        const double consumption = std::max(0.01, std::max(soldiers_.consumptionPerMinute, expansion));
        const double stock = static_cast<double>(soldiers_.stock) - soldiers_.openDemand;
        const double minutes = std::max(0., stock - civ::SOLDIER_RESERVE) / consumption;
        // F-125 (Nutzer, 2026-12-22): Ist mehr Baumaterial übrig, als alle Ziele brauchen, will die KI mehr Soldaten,
        // auch wenn die im Lager noch reichen
        spareMilitaryBuildings_ = ComputeSpareMilitaryBuildings();
        const double growth = GetSoldierGrowth(spareMilitaryBuildings_);
        soldierGoalActive_ =
          minutes <= SOLDIER_LEAD_MINUTES * (soldierGoalActive_ ? SOLDIER_GOAL_HYSTERESIS : 1.) || growth > 1;
        std::ostringstream out;
        out.setf(std::ios::fixed);
        out.precision(1);
        if(soldierGoalActive_)
        {
            // Mit dem Land wächst die Soldatenproduktion: mindestens SOLDIER_GOAL_PER_MINUTE, und je SOLDIER_GOAL_LAND
            // Landknoten ein Soldat je Minute (bei 6000 Land 1 je Minute)
            const double land = player_.GetStatisticCurrentValue(StatisticType::Country);
            const double perMinute =
              std::max({SOLDIER_GOAL_PER_MINUTE, land / SOLDIER_GOAL_LAND, consumption}) * growth;
            // Je Eintrag der Rekrutierung (rttr:SetRecruitment) reicht eine seiner Waren (T37): Eine Waffe ist ein
            // Schwert oder Speer aus Eisen, Bronze oder Obsidian
            struct RecruitEntry
            {
                const std::vector<GoodType>* wares;
                unsigned stock = 0;
                /// Ein Gebäude stellt eine der Waren her oder kann dafür gebaut werden
                bool hasWay = false;
            };
            std::vector<RecruitEntry> entries;
            // Ein Soldat braucht jeden Eintrag. Gibt es zu einem noch keinen Weg (Brauerei nicht erforscht, Getreide
            // nur außerhalb des Gebiets), reicht dessen Lager für so viele Soldaten, wie davon daliegt: Von den anderen
            // Waren braucht die KI bis dahin nicht mehr, ihre Ketten warten. Forschung und Ausdehnung für den Eintrag
            // ohne Weg laufen weiter. Beispiel: 6 Bier im Startvorrat, keine Brauerei, dazu 6 Schwerter: keine
            // Waffenkette
            const RecruitEntry* missing = nullptr;
            for(const std::vector<GoodType>& wares : content.GetRecruitmentWares())
            {
                RecruitEntry entry{&wares};
                for(const GoodType good : wares)
                {
                    entry.stock += snapshot_.inWarehouses[good];
                    const std::vector<WayCheck> ways = RankProducers(good, 0);
                    entry.hasWay |= producible_[good] || (!ways.empty() && !ways.front().blocked);
                }
                entries.push_back(entry);
            }
            for(const RecruitEntry& entry : entries)
            {
                if(!entry.hasWay && (!missing || entry.stock < missing->stock))
                    missing = &entry;
            }
            out << "Soldaten: " << perMinute << "/min";
            for(const RecruitEntry& entry : entries)
            {
                // Was im Lager liegt, deckt den Bedarf der nächsten Bilanzlänge zuerst
                const double lacking = perMinute - static_cast<double>(entry.stock) / BALANCE_MINUTES;
                if(lacking <= 0 || (missing && entry.hasWay && entry.stock >= missing->stock))
                    continue;
                PlanDemand(*entry.wares, PLAN_SAFETY * lacking, PlanGoal::Soldiers,
                           shortWares(*entry.wares) + " für Soldaten", 0);
            }
            if(missing)
                out << ", zu " << shortWares(*missing->wares) << " gibt es noch keinen Weg (im Lager " << missing->stock
                    << "): Von den anderen Waren der Rekrutierung reichen so viele";
        } else
            out << "Soldaten: kein Ziel";
        out << " (im Lager " << soldiers_.stock << ", Reserve " << civ::SOLDIER_RESERVE << ", Verbrauch " << consumption
            << "/min, reicht " << minutes << " min, Ziel ab " << SOLDIER_LEAD_MINUTES << " min; in 10 min erzeugt "
            << player_.GetEconomyStatistics().GetSoldiersCreated(BALANCE_MINUTES, currentGF_) << ")";
        if(spareMilitaryBuildings_ > 0)
        {
            out << "; Baumaterial übrig für " << spareMilitaryBuildings_ << " Militärgebäude: bis zu "
                << GetMaxExpansionSites(spareMilitaryBuildings_) << " Militärbaustellen, Soldatenziel × " << growth;
        }
        goalNotes_.push_back(out.str());
    }

    // Goldmünzen: Sie machen die vorhandenen Soldaten stärker
    supplyCache_.clear();
    PlanPromotion();

    // Es gibt noch kein Lager, das man bauen darf: Forschung dahin. Ohne Bevölkerung erzeugen Lager Gehilfen. Sonst
    // früh genug, bevor das Hauptquartier voll ist, oder wenn das Land weiter reicht als die Lagerträger. Beispiel
    // (Testpartie 2026-12-30): Hauptquartier voll, alle Baustellen 41 bis 55 Knoten weit weg. Nichts kam mehr an, die
    // Siedler verhungerten neben Fahnen voller Fish
    const bool needsWarehouse = IsStorageFilling() || IsTransportOverloaded() || HasFarPlace();
    if((needsWarehouse || (helpers_.forecast < 1 && !civ::usesPopulation(player_.GetGameWorld())))
       && ChooseWarehouse() == BuildingType::Headquarters)
    {
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(BuildingProperties::IsWareHouse(bld) && !BUILDING_COSTS[bld].empty()
               && BUILDING_SIZE[bld] != BuildingQuality::Harbor && !content.IsCustomWarehouse(bld)
               && !player_.IsBuildingEnabled(bld))
                researchNeeds_.emplace(bld, -1.);
        }
    }

    // Transportmittel: mehr Waren je Gang
    supplyCache_.clear();
    PlanTransport();

    // 4. Forschung: die Warenkosten der gewünschten Technologie, die noch nicht bezahlt sind
    supplyCache_.clear();
    const std::vector<civ::TechIdx> wanted = GetResearchWanted();
    const GameWorldBase& world = player_.GetGameWorld();
    const unsigned playerId = player_.GetPlayerId();
    // Braucht die Zielwirtschaft keine Forschung, ist es die laufende (die KI wählt sie dann nach aiPriority). Auch sie
    // bekommt ihre Warenkosten und Wissenspunkte (2026-12-23). Vorher bekam sie keine Wissenspunkte: Hatte die KI
    // Soldaten für mehr als eine Stunde und keinen Platz mehr zum Ausdehnen, war kein Ziel mehr offen, sie forschte
    // nicht weiter und blieb für den Rest der Partie stehen (3 von 16 KI in 6 Stunden, mit 11 von 39 Technologien)
    std::optional<civ::TechIdx> target = player_.GetResearch().GetCurrent();
    if(!wanted.empty())
        target = wanted.front();
    if(target)
    {
        const civ::Technology& tech = world.GetTechTree().get(*target);
        const civ::PlayerResearch::Progress* progress = player_.GetResearch().GetProgress(*target);
        std::ostringstream out;
        out << "Forschung: " << tech.name;
        for(unsigned i = 0; i < tech.cost.size(); ++i)
        {
            const unsigned paid = progress && i < progress->paid.size() ? progress->paid[i] : 0u;
            if(paid >= tech.cost[i].amount)
                continue;
            const unsigned missing = tech.cost[i].amount - paid;
            // Jede Ware des Eintrags zählt, auch gemischt
            unsigned stock = 0;
            for(const GoodType good : tech.cost[i].wares)
                stock += snapshot_.inWarehouses[good];
            if(stock >= missing)
                continue;
            PlanDemand(tech.cost[i].wares, PLAN_SAFETY * missing / TOOL_HORIZON_MINUTES, PlanGoal::Research,
                       tech.cost[i].GetName() + " für Forschung " + tech.name, 0);
            out << ", fehlt " << missing << " " << tech.cost[i].GetName();
        }
        // 5. Wissen: fehlende Wissenspunkte der Art geben Gebäude, die etwas Nützliches herstellen. Militärische Punkte
        //    kommen von Militärgebäuden: dafür dehnt sich die KI schneller aus (AddExpandingTerritoryOrder)
        missingKnowledge_ = civ::getMissingKnowledge(world, playerId, *target);
        // Forschung belegt Wissenspunkte dauerhaft, und der ganze Weg bis zum gebrauchten Gebäude ist bekannt. Liegt
        // genug Baumaterial im Lager (kein Auftrag und keine Baustelle wartet darauf), kommen die Gebäude für den
        // ganzen Weg gleich, nicht erst für jede Technologie nacheinander. Beispiel: Zur Armory fehlen metallurgy (14
        // IWP) und weaponsmithing (9 IWP): 23 IWP auf einmal statt 14 und nach deren Forschung 9
        if(!materialLacking_ && !researchNeeds_.empty())
        {
            const auto first =
              std::min_element(researchNeeds_.begin(), researchNeeds_.end(),
                               [](const auto& lhs, const auto& rhs) { return lhs.second < rhs.second; });
            const civ::KnowledgePoints path = GetPathKnowledge(first->first);
            const civ::KnowledgePoints available = civ::calcAvailableKnowledge(player_);
            for(const auto type : helpers::enumRange<civ::KnowledgeType>())
            {
                if(type != civ::KnowledgeType::Military)
                    missingKnowledge_[type] = std::max(missingKnowledge_[type], path[type] - available[type]);
            }
        }
        // Was die Baustellen bringen, wenn sie fertig sind, fehlt nicht mehr
        civ::KnowledgePoints coming{};
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            const unsigned sites = snapshot_.buildings[bld].numSites + aijh_.GetConstruction().GetNumPendingSites(bld);
            for(const auto type : helpers::enumRange<civ::KnowledgeType>())
                coming[type] +=
                  static_cast<int>(sites) * world.GetTechTree().GetBuildingKnowledge(bld)[type] * civ::KNOWLEDGE_SCALE;
        }
        // Und was die Zielwirtschaft ohnehin noch baut
        for(const PlanLine& line : plan_)
        {
            const unsigned have = GetPlanHave(line.Type()), planned = GetPlanTarget(line.buildings);
            if(!line.canAdd || planned <= have)
                continue;
            for(const auto type : helpers::enumRange<civ::KnowledgeType>())
                coming[type] += static_cast<int>(planned - have)
                                * world.GetTechTree().GetBuildingKnowledge(line.building)[type] * civ::KNOWLEDGE_SCALE;
        }
        // Und die Wissensmedien der nächsten 30 Minuten (F-156)
        helpers::EnumArray<int, civ::KnowledgeType> comingMedia{};
        for(const auto type : helpers::enumRange<civ::KnowledgeType>())
        {
            comingMedia[type] = missingKnowledge_[type] > 0 ? GetComingMedia(type) : 0;
            coming[type] += comingMedia[type];
        }
        for(const auto type : helpers::enumRange<civ::KnowledgeType>())
        {
            if(missingKnowledge_[type] <= 0)
                continue;
            if(missingKnowledge_[type] <= coming[type])
            {
                out << ", fehlen " << civ::formatKnowledge(missingKnowledge_[type]) << " " << civ::getShortName(type)
                    << " (kommen mit den Baustellen und der Zielwirtschaft, " << civ::formatKnowledge(comingMedia[type])
                    << " aus Wissensmedien)";
                continue;
            }
            out << ", fehlen " << civ::formatKnowledge(missingKnowledge_[type]) << " " << civ::getShortName(type);
            // Militärpunkte: mehr Militärgebäude, dazu ein Gebäude mit Wissensmedien
            if(type == civ::KnowledgeType::Military)
                out << " (mehr Militärgebäude)";
            const std::optional<KnowledgeOption> option = ChooseKnowledgeBuilding(type);
            if(!option)
            {
                if(type != civ::KnowledgeType::Military)
                    out << " (kein Gebäude dafür, das genug Eingänge und Platz hätte)";
                continue;
            }
            const BuildingType bld = option->building;
            unsigned count = 1;
            if(option->onlyKnowledge)
            {
                // Das Baumaterial muss für das Gebäude und seine neuen Zulieferer reichen
                unsigned material = GetMaterialForKnowledge(bld);
                for(const KnowledgeSupplier& supplier : option->suppliers)
                    material = std::min(material, GetMaterialForKnowledge(supplier.type.building));
                const unsigned missingBuildings = static_cast<unsigned>(
                  std::ceil((missingKnowledge_[type] - coming[type]) / (option->ownPoints * civ::KNOWLEDGE_SCALE)));
                count = option->suppliers.empty() ?
                          std::min({MAX_KNOWLEDGE_BUILDINGS, missingBuildings, material, option->maxCount}) :
                          (material >= option->GetNumBuildings() ? 1u : 0u);
                if(count == 0)
                {
                    out << " (" << buildingName(bld) << " nur für Wissen wartet: Das Baumaterial im Lager ist für die "
                        << "Ausdehnung und die Herstellung von Baumaterial)";
                    continue;
                }
            }
            const std::string why = std::string(civ::getShortName(type)) + " für Forschung " + tech.name
                                    + (option->onlyKnowledge ? " (nur für Wissen)" : "");
            const std::string compare = num(option->cost / option->points) + " Arbeitsminuten je Punkt";
            out << " (+" << count << " " << buildingName(bld);
            if(option->mediaPoints > 0)
                out << " mit " << num(option->mediaPoints) << " Punkten aus Wissensmedien in 30 min";
            // Ein Sammler nur für Wissen braucht ein Vorkommen, das lange genug reicht (F-211)
            const auto needsLongSource = [this](const PlanType& type) {
                const Recipe* recipe = FindRecipe(type);
                return recipe && GetLongSourceUnits(*recipe) > 0;
            };
            // Zuerst die Zulieferer (Stufe 1): Sie stehen über dem Gebäude in der Liste
            for(const KnowledgeSupplier& supplier : option->suppliers)
            {
                PlanLine& line = GetPlanLine(supplier.type, PlanGoal::Knowledge, 1);
                line.extra += supplier.count;
                line.longSource = needsLongSource(supplier.type);
                if(line.why.empty())
                {
                    line.why = wareName(supplier.ware) + " für " + buildingName(bld) + " ← " + why;
                    line.compare = compare;
                    line.ware = supplier.ware;
                }
                out << ", dafür +" << supplier.count << " " << buildingName(supplier.type.building);
            }
            out << ")";
            const PlanType planType(bld, option->group);
            PlanLine& line = GetPlanLine(planType, PlanGoal::Knowledge, 0);
            // Der Platz in der Zielwirtschaft: über das, was der Plan für Waren schon braucht, hinaus
            line.extra += count;
            line.longSource |= option->onlyKnowledge && needsLongSource(planType);
            if(line.why.empty())
            {
                line.why = why;
                line.compare = compare;
                const Recipe* recipe = FindRecipe(planType);
                if(recipe && !recipe->outputs.empty())
                    line.ware = recipe->outputs.front();
            }
        }
        goalNotes_.push_back(out.str());
    }

    // 6. Überschuss verwerten (Composter für gestaute Saat und Setzlinge)
    PlanDisposal();

    // Zielwirtschaft: Gebäude je Typ aus den Arbeitsschritten, und die Aufträge dafür
    for(PlanLine& line : plan_)
    {
        line.target = GetPlanTarget(line.buildings);
        line.have = GetPlanHave(line.Type());
        // Fehlt schon für die Waren eines, darf es auch an ein kleines Vorkommen
        line.longSource &= line.target <= line.have;
        // Wissen: so viele zusätzlich zu den vorhandenen (ihre Punkte zählen schon)
        if(line.extra > 0)
        {
            line.buildings += line.extra;
            line.target = std::max(line.target, line.have + static_cast<unsigned>(line.extra));
        }
    }
    std::stable_sort(plan_.begin(), plan_.end(), [](const PlanLine& lhs, const PlanLine& rhs) {
        if(lhs.goal != rhs.goal)
            return lhs.goal < rhs.goal;
        return lhs.depth > rhs.depth;
    });
    // Rücklage an Baumaterial, das kein fertiges Gebäude herstellt (nur aus dem Startvorrat): MATERIAL_RESERVE davon
    // bekommen nur Aufträge der Kette, die es herstellt (CheckRules). Beispiel: Der Brunnen kostet Rope, und Rope
    // kommt über Wolle, die Wasser braucht. Nähmen die Minen das letzte Rope, käme nie wieder welches
    materialReserve_.clear();
    {
        std::ostringstream out;
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(good == GoodType::Nothing || !isMaterial_[good] || producible_[good]
               || snapshot_.inWarehouses[good] == 0)
                continue;
            const unsigned reserve = std::min(MATERIAL_RESERVE, snapshot_.inWarehouses[good]);
            materialReserve_[good] = reserve;
            out << (out.tellp() > 0 ? ", " : "") << reserve << " " << wareName(good);
        }
        if(out.tellp() > 0)
            goalNotes_.push_back("Rücklage (Baumaterial ohne Erzeuger, nur für seine eigene Kette): " + out.str());
    }
    for(PlanLine& line : plan_)
    {
        std::vector<unsigned> unplaced;
        for(const Order& order : orders_)
        {
            if(order.cause == OrderCause::Goal && order.Type() == line.Type() && order.state != OrderState::Placed)
                unplaced.push_back(order.id);
        }
        int want = static_cast<int>(line.target) - static_cast<int>(line.have);
        // Kein freies Vorkommen im Gebiet: nur die vorhandenen arbeiten (ein Militärgebäude holt mehr, PlanDemand)
        if(!line.canAdd)
            want = std::min(want, 0);
        want = std::max(want, 0);
        // Zu viele: die neuesten fallen weg
        while(static_cast<int>(unplaced.size()) > want)
        {
            Remove(unplaced.back());
            unplaced.pop_back();
        }
        for(unsigned added = 0; static_cast<int>(unplaced.size()) < want && added < MAX_NEW_GOAL_ORDERS; ++added)
        {
            Order order;
            order.building = line.building;
            order.group = line.group;
            order.cause = OrderCause::Goal;
            order.forWare = line.ware;
            order.goal = line.goal;
            order.goalDepth = line.depth;
            order.goalWhy = line.why;
            order.longSource = line.longSource;
            Order* added_ = AddOrder(std::move(order));
            if(!added_)
                break;
            unplaced.push_back(added_->id);
        }
        line.ordered = static_cast<unsigned>(unplaced.size());
        // Die Aufträge bekommen das aktuelle Ziel (es kann sich ändern)
        for(Order& order : orders_)
        {
            if(order.cause == OrderCause::Goal && order.Type() == line.Type())
            {
                order.goal = line.goal;
                order.goalDepth = line.depth;
                order.goalWhy = line.why;
                order.forWare = line.ware;
                order.longSource = line.longSource;
            }
        }
    }
}

double EconomyPlanner::GetGearCostPerNode(const civ::TransportGear& gear) const
{
    const civ::WareValues& worths = GetWorths();
    const double wear = toMinutes(worths.GetBase(gear.ware)) / std::max(1u, gear.durability);
    const unsigned hands = civ::getActiveContent().GetTransport().capacity;
    double best = std::numeric_limits<double>::max();
    for(const civ::GearMode& mode : gear.modes)
    {
        double cost = wear;
        bool isComplete = true;
        for(const civ::Fuel& fuel : mode.fuels)
        {
            // Das billigste Futter
            double cheapest = std::numeric_limits<double>::max();
            for(const GoodType good : civ::getActiveContent().GetFuelKinds()[fuel.kind])
            {
                if(worths.IsObtainable(good))
                    cheapest = std::min(cheapest, toMinutes(worths.GetBase(good)));
            }
            isComplete &= cheapest != std::numeric_limits<double>::max();
            if(isComplete)
                cost += cheapest * fuel.amount / 100. / fuel.per;
        }
        if(!isComplete)
            continue;
        // Je Volumen, das jemand damit in derselben Zeit mehr schafft
        const unsigned power = mode.GetPower(hands);
        best = std::min(best, cost * 100. / std::max(1u, power > hands ? power - hands : 0u));
    }
    return best;
}

bool EconomyPlanner::CanGetFuelFor(const civ::TransportGear& gear) const
{
    const civ::WareValues& worths = GetWorths();
    return helpers::contains_if(gear.modes, [&](const civ::GearMode& mode) {
        return std::all_of(mode.fuels.begin(), mode.fuels.end(), [&](const civ::Fuel& fuel) {
            return helpers::contains_if(civ::getActiveContent().GetFuelKinds()[fuel.kind], [&](const GoodType good) {
                return worths.IsObtainable(good) || snapshot_.inWarehouses[good] > 0;
            });
        });
    });
}

void EconomyPlanner::PlanTransport()
{
    // Transportmittel lohnen sich, wenn mindestens die Hälfte der Stellen für Lagerträger besetzt ist und genug Träger
    // sie benutzen (MIN_PORTERS_FOR_GEAR): Dann bringt jeder Gang mehr, und auch die Arbeitsgebäude verlieren weniger
    // Zeit mit dem Holen
    const civ::Content& content = civ::getActiveContent();
    if(content.GetTransportGear().empty())
        return;
    unsigned hired = 0, places = 0;
    for(nobBaseWarehouse* wh : player_.GetBuildingRegister().GetStorehouses())
    {
        hired += wh->GetPorterCrew()->GetNumHired();
        places += civ::getNumPorterPlaces(player_.GetGameWorld(), wh->GetBuildingType());
    }
    std::string note = "Transport: " + std::to_string(hired) + " von " + std::to_string(places) + " Lagerträgern";
    if(hired >= MIN_PORTERS_FOR_GEAR && hired * 2u >= places)
    {
        // Was fehlt, soll in TOOL_FILL_MINUTES da sein. Ein gesperrtes Transportmittel (Handcart) wird dadurch
        // erforscht
        unsigned amount = 0;
        for(const OpenDemand& demand : snapshot_.openDemand)
        {
            if(demand.purpose == WareUse::Tool && !demand.wares.empty()
               && std::all_of(demand.wares.begin(), demand.wares.end(),
                              [&](const GoodType good) { return content.GetTransportGear(good) != nullptr; }))
                amount += demand.amount;
        }
        // Das Spiel fragt das an, was sich von dem am meisten lohnt, was die Gebäude jetzt herstellen können
        // (civ::ToolChooser). Welches die KI künftig herstellen will, entscheidet sie hier
        std::vector<GoodType> wares;
        unsigned stock = 0;
        for(const civ::TransportGear& gear : content.GetTransportGear())
        {
            if(!CanGetFuelFor(gear))
                continue;
            wares.push_back(gear.ware);
            if(civ::Haulage::HasFuelFor(player_, gear))
                stock += snapshot_.inWarehouses[gear.ware];
        }
        wares = sorted(std::move(wares));
        if(amount > stock && !wares.empty())
        {
            note += "; " + std::to_string(amount - stock) + " " + shortWares(wares) + " fehlen";
            // Das mit den kleinsten Kosten je Volumen und Knoten, wenn die KI es herstellen kann. Beispiel: Ein
            // Handcart trägt 2 Volumen über 4000 Knoten, ein Donkey 4 über 60 000, frisst dabei aber 100 Getreide
            std::vector<std::pair<double, GoodType>> ranked;
            for(const GoodType good : wares)
            {
                const double cost = GetGearCostPerNode(*content.GetTransportGear(good));
                const std::vector<PlanOption> options = GetPlanOptions({good});
                if(std::any_of(options.begin(), options.end(),
                               [](const PlanOption& option) { return !option.way.blocked && option.way.canAdd; }))
                    ranked.emplace_back(cost, good);
            }
            std::stable_sort(ranked.begin(), ranked.end(),
                             [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
            const std::vector<GoodType> planned = ranked.empty() ? wares : std::vector<GoodType>{ranked.front().second};
            PlanDemand(planned, (amount - stock) / TOOL_FILL_MINUTES, PlanGoal::Transport,
                       shortWares(planned) + " für den Transport", 0);
            // Ein Ochse ohne Wagen nützt nichts: auch ihn herstellen, für jeden einen
            for(const GoodType good : planned)
            {
                const civ::TransportGear& gear = *content.GetTransportGear(good);
                if(civ::Haulage::HasFuelFor(player_, gear))
                    continue;
                for(const civ::TransportGear::FuelUse& use : gear.GetFuels())
                {
                    const std::vector<GoodType>& fuels = content.GetFuelKinds()[use.fuel.kind];
                    if(!use.isOptional && std::all_of(fuels.begin(), fuels.end(), [this](const GoodType fuel) {
                           return snapshot_.inWarehouses[fuel] == 0;
                       }))
                        PlanDemand(fuels, (amount - stock) / TOOL_FILL_MINUTES, PlanGoal::Transport,
                                   shortWares(fuels) + " für " + wareName(good), 0);
                }
            }
        }
        // Der Verschleiß: was in den letzten 10 Minuten in Gebrauch kam
        for(const civ::TransportGear& gear : content.GetTransportGear())
        {
            const double perMinute = GetWareStatus(gear.ware).consumptionPerMinute;
            if(perMinute <= 0 || snapshot_.inWarehouses[gear.ware] >= perMinute * BALANCE_MINUTES)
                continue;
            PlanDemand({gear.ware}, perMinute, PlanGoal::Transport, wareName(gear.ware) + " als Ersatz", 0);
        }
        // Futter und Treibstoff: so viel wie in den letzten 10 Minuten
        for(const std::vector<GoodType>& wares : content.GetFuelKinds())
        {
            unsigned used = 0;
            for(const GoodType good : wares)
                used += player_.GetEconomyStatistics().GetUsed(good, WareUse::Fuel, BALANCE_MINUTES, currentGF_);
            PlanDemand(wares, static_cast<double>(used) / BALANCE_MINUTES, PlanGoal::Transport,
                       shortWares(wares) + " als Futter oder Treibstoff", 0);
        }
    }
    goalNotes_.push_back(note);
}

void EconomyPlanner::PlanPromotion()
{
    // Nutzer 2026-12-31: „Warum baut die KI keine Münzpräge? (...) Lohnen tun sich die Gebäude eigentlich.“ Münzen
    // brauchen keine Haushalte und keine Werkstatt, und kein Ziel verlangte sie: Mint, Goldgrube und die Technologie
    // „Coinage“ kamen deshalb nie. Beispiel: Das Militärgebäude, in dem die KI ihre Soldaten ausbildet
    // (AIPlayerJH::MilUpgradeOptim), hat 6 Plätze für Münzen, 1 liegt darin, 0 im Lager: 5 fehlen, sie sollen in
    // TOOL_FILL_MINUTES da sein
    if(!managed_[BuildingType::Mint])
        return;
    const unsigned maxRank = player_.GetGameWorld().GetGGS().GetMaxMilitaryRank();
    unsigned promotable = 0, wanted = 0;
    for(const nobMilitary* building : player_.GetBuildingRegister().GetMilitaryBuildings())
    {
        const auto troops = building->GetTroops();
        const auto num = static_cast<unsigned>(std::count_if(
          troops.begin(), troops.end(), [maxRank](const auto& soldier) { return soldier.GetRank() < maxRank; }));
        if(num == 0 || building->IsGoldDisabled())
            continue;
        promotable += num;
        const unsigned present = building->GetNumCoins() + building->GetNumOrderedCoins();
        wanted += building->GetMaxCoinCt() - std::min(building->GetMaxCoinCt(), present);
    }
    const unsigned stock = snapshot_.inWarehouses[GoodType::Coins];
    const unsigned missing = wanted - std::min(wanted, stock);
    goalNotes_.push_back("Beförderung: " + std::to_string(promotable) + " Soldaten können im Rang steigen, "
                         + std::to_string(missing) + " Münzen fehlen");
    // Was in den letzten 10 Minuten verbraucht wurde, fehlt auch in den nächsten
    const double perMinute = std::max(missing / TOOL_FILL_MINUTES, GetWareStatus(GoodType::Coins).consumptionPerMinute);
    if(promotable == 0 || missing == 0 || perMinute <= 0)
        return;
    PlanDemand({GoodType::Coins}, perMinute, PlanGoal::Promotion,
               wareName(GoodType::Coins) + " für die Beförderung von Soldaten", 0);
}

void EconomyPlanner::PlanDisposal()
{
    // Ein Gebäude mit einem Eingang „nur Überschuss“ (Composter) verwertet Waren, die die Gesamtverteilung nicht will
    // (wie sein Eingang: nobUsual::AcceptsWare). Gebraucht, wenn davon zusammen mindestens DISPOSAL_MIN_EXCESS über der
    // Schwelle eines Überschusses im Lager liegen. Menge je Minute: der Überschuss in DISPOSAL_MINUTES verwertet, dazu
    // was netto hinzukommt (Bilanz der letzten Bilanzlänge, wenn sie positiv ist)
    const civ::WareDistribution& distribution = player_.GetWareDistribution();
    std::ostringstream out;
    for(const Recipe& recipe : civAI_.GetGraph().GetBuildingRecipes())
    {
        if(recipe.surplusInputs.empty() || !managed_[recipe.building] || !player_.IsBuildingEnabled(recipe.building))
            continue;
        // Kein Bauplatz gefunden: erst wieder, wenn sich Land oder Forschung ändern
        if(helpers::contains_if(failedWays_, [&](const FailedWay& way) { return way.type == TypeOf(recipe); }))
            continue;
        // Seine anderen Eingänge müssen reichen (der Composter hat keine)
        if(!InputsSuffice(recipe))
            continue;
        double excess = 0, inflow = 0;
        std::vector<GoodType> jammed;
        for(const GoodType good : recipe.surplusInputs)
        {
            if(helpers::contains(recipe.outputs, good) || helpers::contains(recipe.byproducts, good)
               || !distribution.IsUnwanted(good))
                continue;
            const WareStatus& status = GetWareStatus(good);
            const double threshold =
              std::max(static_cast<double>(MIN_STOCK), SURPLUS_FACTOR * status.consumptionPerMinute);
            const double over = static_cast<double>(status.stock) - threshold;
            if(over <= 0)
                continue;
            excess += over;
            inflow += std::max(0., static_cast<double>(status.balance) / BALANCE_MINUTES);
            jammed.push_back(good);
        }
        if(jammed.empty() || excess < DISPOSAL_MIN_EXCESS)
            continue;
        // Je Gebäude: Arbeitsschritte je Minute, je Schritt eine Ware
        const double perBuilding = PlanStepsPerBuilding(recipe);
        const double perMinute = excess / DISPOSAL_MINUTES + inflow;
        PlanLine& line = GetPlanLine(recipe.building, PlanGoal::Disposal, 0);
        line.buildings += std::min(static_cast<double>(MAX_DISPOSAL_BUILDINGS), perMinute / perBuilding);
        if(line.why.empty())
        {
            line.why = "Überschuss " + shortWares(jammed) + " verwerten";
            if(!recipe.outputs.empty())
                line.ware = recipe.outputs.front();
        }
        out << (out.tellp() > 0 ? "; " : "") << buildingName(recipe.building) << " für " << num(excess) << " "
            << shortWares(jammed) << " (" << num(perMinute) << "/min)";
    }
    goalNotes_.push_back("Überschuss verwerten: " + (out.tellp() > 0 ? out.str() : std::string("nichts staut sich")));
}

void EconomyPlanner::CreateOrders()
{
    // 1. Orders whose cause is gone. Not those of which a building was placed already (the chain was started)
    std::vector<unsigned> obsolete;
    for(const Order& order : orders_)
    {
        if(order.state != OrderState::Placed && !IsCauseValid(order) && !HasPlacedChild(order.id))
            obsolete.push_back(order.id);
    }
    for(const unsigned id : obsolete)
    {
        if(Find(id))
            Remove(id);
    }
    // 2. Zielplanung: die Zielwirtschaft und ihre Aufträge, die Forschung dafür
    PlanGoals();
    // 3. Gehilfen: Die Prognose lässt keinen für ein weiteres Gebäude übrig: ein Lager (es erzeugt Gehilfen)
    if(helpers_.forecast < 1)
        AddHelpersOrder(0);
    // 4. Förster für die Holzfäller, Roden, Lager voll, Ausdehnung des Landes
    AddRenewalOrders();
    AddClearingOrder();
    AddStorageOrder();
    AddHousingOrder();
    AddExpandingTerritoryOrder();
}

double EconomyPlanner::GetNeededSettlers() const
{
    // Alle mit Arbeit, die, die gebraucht werden, und eine Reserve für neue Gebäude, Träger und Soldaten
    const civ::Population& population = player_.GetPopulation();
    double needed = population.GetNumSettlers() - population.GetNumIdle();
    for(const auto job : helpers::enumRange<Job>())
        needed += snapshot_.jobsWanted[job];
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(BuildingProperties::IsUsual(bld))
            needed += snapshot_.buildings[bld].numSites;
    }
    return needed * SUPPLY_RESERVE_FACTOR + SUPPLY_RESERVE;
}

unsigned EconomyPlanner::GetPlannedSettlers() const
{
    // So viele Siedler sollen versorgt werden: alle, die da sind, auch die ohne Arbeit. Bis 2026-12-31 plante die KI
    // für Überzählige nur 80 % und gab den Haushalten nur so viel Nahrung, dass keine neuen dazukamen, auch bei vollen
    // Lagern. Die Soldaten aßen aus demselben Anteil und verhungerten (Nutzer 2026-12-31: „massenweise Soldaten
    // sterben“, „Bei vollem Lager bekommt trotzdem kaum jemand etwas“)
    const double settlers = player_.GetPopulation().GetNumSettlers();
    return static_cast<unsigned>(
      std::ceil(std::max(settlers, std::min(GetNeededSettlers(), settlers * SUPPLY_GROWTH))));
}

void EconomyPlanner::PlanSupply()
{
    const GameWorldBase& world = player_.GetGameWorld();
    if(!civ::usesPopulation(world))
        return;
    const civ::Population& population = player_.GetPopulation();
    const unsigned settlers = population.GetNumSettlers();
    if(settlers == 0)
        return;
    const unsigned planned = GetPlannedSettlers();
    const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    out << "Versorgung: " << settlers << " Siedler, " << population.GetNumIdle() << " ohne Arbeit, Nahrung für "
        << planned;
    std::vector<double> units(needs.size(), 0.), perSlot(needs.size(), 0.);
    for(const civ::Population::Demand& demand : population.GetDemand())
    {
        units[demand.need] += demand.amount / 100.;
        perSlot[demand.need] += demand.perSlot / 100.;
    }
    for(unsigned i = 0; i < needs.size(); ++i)
    {
        const civ::Need& need = needs[i];
        if(units[i] <= 0)
            continue;
        const double factor = static_cast<double>(planned) / settlers / BALANCE_MINUTES;
        double stock = 0;
        for(const civ::Need::Satisfier& entry : need.satisfiers)
            stock += snapshot_.inWarehouses[entry.ware] * entry.gives / 100.;
        out << ", " << need.name << " " << units[i] * factor << "/min (Vorrat " << stock << ")";
        const std::string wares = PlanNeed(need, units[i] * factor, perSlot[i] * factor);
        if(!wares.empty())
            out << " mit " << wares;
    }
    const unsigned missingBeds = GetNumMissingBeds();
    if(missingBeds > 0)
        out << "; " << missingBeds << " Betten fehlen";
    goalNotes_.push_back(out.str());
}

std::string EconomyPlanner::PlanNeed(const civ::Need& need, const double perMinute, const double perSlot)
{
    // Jede Ware füllt nur ihre eigenen Plätze, deckt also höchstens ihren Teil des Bedarfs (T94). Beispiel: 6 Nahrung
    // je Minute, 1 Platz nötig: Fish mit 0,5 Plätzen deckt höchstens 3. Für den Rest plant die KI eine zweite Ware
    struct Plan
    {
        const civ::Need::Satisfier* entry;
        /// Alles in Einheiten je Minute: höchstens möglich, schon da (Vorrat und Herstellung), aus dem Vorrat, geplant
        double most, supply, stock, planned = 0;
    };
    std::vector<Plan> plans;
    for(const civ::Need::Satisfier& entry : need.satisfiers)
    {
        const double gives = entry.gives / 100.;
        Plan plan{&entry, std::min(perMinute, perSlot * entry.slots / Curve::ONE), 0, 0};
        // Was im Lager liegt, deckt den Bedarf der nächsten SUPPLY_STOCK_MINUTES zuerst
        plan.stock = std::min(plan.most, snapshot_.inWarehouses[entry.ware] * gives / SUPPLY_STOCK_MINUTES);
        plan.supply = plan.stock
                      + static_cast<double>(forecast_->GetRunningProduction(entry.ware)) / civ::AMOUNT_UNIT
                          / BALANCE_MINUTES * gives;
        plans.push_back(plan);
    }
    double rest = perMinute;
    // Zuerst, was es schon gibt
    std::stable_sort(plans.begin(), plans.end(),
                     [](const Plan& lhs, const Plan& rhs) { return lhs.supply > rhs.supply; });
    for(Plan& plan : plans)
    {
        plan.planned = std::min({rest, plan.most, plan.supply});
        rest -= plan.planned;
    }
    // Dann mehr von der Ware, die je Einheit am wenigsten kostet
    const double tiny = perMinute * 1e-3;
    std::vector<std::pair<double, Plan*>> byCost;
    for(Plan& plan : plans)
    {
        const double more = std::min(rest, plan.most - plan.planned);
        if(more <= tiny)
            continue;
        const double pieces = (plan.planned - plan.stock + more) * 100. / plan.entry->gives;
        const double cost = GetChainCost({plan.entry->ware}, pieces);
        if(cost < NO_SUPPLY_COST)
            byCost.emplace_back(cost / more, &plan);
    }
    std::stable_sort(byCost.begin(), byCost.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    for(const auto& entry : byCost)
    {
        const double more = std::min(rest, entry.second->most - entry.second->planned);
        entry.second->planned += more;
        rest -= more;
    }
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    const std::string why = need.name + " für Siedler";
    std::vector<GoodType> others;
    for(const Plan& plan : plans)
    {
        if(plan.most - plan.planned > tiny)
            others.push_back(plan.entry->ware);
        if(plan.planned <= tiny)
            continue;
        out << (out.tellp() > 0 ? " + " : "") << plan.planned << " " << wareName(plan.entry->ware);
        PlanDemand({plan.entry->ware}, (plan.planned - plan.stock) * 100. / plan.entry->gives, PlanGoal::Supply, why,
                   0);
    }
    // Was niemand herstellen kann: alle übrigen Waren zusammen, damit die KI nach einem Weg sucht (Forschung, Land)
    if(rest > tiny && !others.empty())
        PlanDemand(others, rest * 100. / civ::getMeanGives(need, [](GoodType) { return 0; }), PlanGoal::Supply, why, 0);
    return out.str();
}

unsigned EconomyPlanner::GetNumMissingBeds() const
{
    if(!civ::usesPopulation(player_.GetGameWorld()))
        return 0;
    const civ::Population& population = player_.GetPopulation();
    const civ::Content& content = civ::getActiveContent();
    unsigned beds = population.GetNumBeds();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const auto& dwelling = content.GetDwelling(bld);
        if(dwelling)
        {
            beds +=
              dwelling->beds * (snapshot_.buildings[bld].numSites + aijh_.GetConstruction().GetNumPendingSites(bld));
        }
    }
    // Auch für Siedler ohne Arbeit: Zu wenige Betten halten das Wachstum nicht auf, sie machen nur alle langsamer
    const auto wanted = static_cast<unsigned>(population.GetNumSettlers() * HOUSING_RESERVE);
    return wanted > beds ? wanted - beds : 0u;
}

void EconomyPlanner::AddHousingOrder()
{
    const unsigned missing = GetNumMissingBeds();
    if(missing == 0)
        return;
    // Das Wohnhaus mit den kleinsten Kosten je Bett
    const civ::Content& content = civ::getActiveContent();
    BuildingType best = BuildingType::Headquarters;
    double bestCost = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsHouse(bld) || !player_.IsBuildingEnabled(bld))
            continue;
        const double cost = static_cast<double>(getTotalCost(bld)) / content.GetDwelling(bld)->beds;
        if(best == BuildingType::Headquarters || cost < bestCost)
        {
            best = bld;
            bestCost = cost;
        }
    }
    if(best == BuildingType::Headquarters)
        return;
    const unsigned beds = content.GetDwelling(best)->beds;
    const auto unplaced = static_cast<unsigned>(std::count_if(orders_.begin(), orders_.end(), [](const Order& order) {
        return order.cause == OrderCause::Housing && order.state != OrderState::Placed;
    }));
    if(unplaced >= MAX_HOUSING_ORDERS || unplaced * beds >= missing)
        return;
    Order order;
    order.building = best;
    order.cause = OrderCause::Housing;
    AddOrder(std::move(order));
}

void EconomyPlanner::AddHelpersOrder(const unsigned parent)
{
    if(civ::usesPopulation(player_.GetGameWorld()))
        return;
    const BuildingType bld = ChooseWarehouse();
    if(bld == BuildingType::Headquarters || IsInChain(parent, GoodType::Nothing, bld)
       || helpers::contains_if(orders_, [](const Order& order) { return order.cause == OrderCause::Helpers; }))
        return;
    Order order;
    order.building = bld;
    order.cause = OrderCause::Helpers;
    order.parent = parent;
    AddOrder(std::move(order));
}

bool EconomyPlanner::IsStorageFull() const
{
    const unsigned percent = player_.GetGameWorld().GetTechTree().GetAIStorageFullPercent();
    return snapshot_.storageCapacity > 0 && snapshot_.storageLoad * 100u >= snapshot_.storageCapacity * percent;
}

bool EconomyPlanner::IsStorageFilling() const
{
    return snapshot_.storageCapacity > 0
           && snapshot_.storageLoad * 100u >= snapshot_.storageCapacity * STORAGE_RESEARCH_PERCENT;
}

void EconomyPlanner::ComputePorterWays() const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const unsigned maxDistance = civ::getActiveContent().GetTransport().porterDistance;
    const auto tooFar = static_cast<uint16_t>(maxDistance + 1u);
    porterWays_.assign(static_cast<std::size_t>(world.GetWidth()) * world.GetHeight(), tooFar);
    std::vector<const noRoadNode*> starts;
    for(const nobBaseWarehouse* warehouse : player_.GetBuildingRegister().GetStorehouses())
        starts.push_back(warehouse);
    if(starts.empty())
        return;
    // Alle Knoten mit demselben Weg nacheinander: zuerst die Fahnen, dann von ihnen aus über Land
    std::vector<std::vector<MapPoint>> byWay(tooFar);
    world.GetRoadPathFinder().Explore(starts, tooFar - 1u, [&](const noRoadNode& node, const unsigned length) {
        byWay[length].push_back(node.GetPos());
        return false;
    });
    for(unsigned way = 0; way < byWay.size(); ++way)
    {
        for(unsigned i = 0; i < byWay[way].size(); ++i)
        {
            const MapPoint pt = byWay[way][i];
            uint16_t& known = porterWays_[world.GetIdx(pt)];
            if(known <= way)
                continue;
            known = static_cast<uint16_t>(way);
            if(way + 1u >= byWay.size())
                continue;
            for(const MapPoint nb : world.GetNeighbours(pt))
            {
                if(porterWays_[world.GetIdx(nb)] > way + 1u)
                    byWay[way + 1u].push_back(nb);
            }
        }
    }
}

bool EconomyPlanner::IsTooFarForPorters(const MapPoint pt, const BuildingType bld) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    if(!civ::usesPorters(world))
        return false;
    if(porterWays_.empty())
        ComputePorterWays();
    const civ::TransportRules& rules = civ::getActiveContent().GetTransport();
    const bool isSupplied = BuildingProperties::IsMilitary(bld) || BuildingProperties::IsWareHouse(bld);
    return porterWays_[world.GetIdx(pt)] > (isSupplied ? rules.porterDistance : rules.maxDistance);
}

bool EconomyPlanner::HasFarPlace() const
{
    // Ein neues Lager: Die nächste Suche zeigt, ob der Platz jetzt in Reichweite liegt
    return farPlace_.isValid() && currentGF_ < farPlaceUntilGF_ && farPlaceWarehouses_ == situation_.warehouses;
}

void EconomyPlanner::SetFarPlace(const MapPoint pt)
{
    farPlace_ = pt;
    farPlaceUntilGF_ = currentGF_ + FAR_PLACE_GFS;
    farPlaceWarehouses_ = situation_.warehouses;
}

void EconomyPlanner::OnOnlyFarPlace()
{
    if(rejectedFar_.isValid())
        SetFarPlace(rejectedFar_);
    rejectedFar_ = MapPoint::Invalid();
}

void EconomyPlanner::RemoveSitesOutOfReach()
{
    const GameWorldBase& world = player_.GetGameWorld();
    if(!civ::usesPorters(world))
        return;
    std::map<MapPoint, unsigned, MapPointLess> outOfReach;
    std::vector<const noBuildingSite*> toRemove;
    const std::list<noBuildingSite*>& sites = player_.GetBuildingRegister().GetBuildingSites();
    std::set<const noRoadNode*> reached;
    std::vector<const noRoadNode*> starts;
    for(const nobBaseWarehouse* warehouse : player_.GetBuildingRegister().GetStorehouses())
        starts.push_back(warehouse);
    if(!starts.empty())
    {
        world.GetRoadPathFinder().Explore(starts, civ::getActiveContent().GetTransport().porterDistance,
                                          [&](const noRoadNode& node, unsigned) {
                                              reached.insert(&node);
                                              return false;
                                          });
    }
    const auto isReached = [&](const noBuildingSite& site) {
        return reached.count(world.GetSpecObj<noRoadNode>(site.GetFlagPos())) != 0;
    };
    for(const noBuildingSite* site : sites)
    {
        if(!site->IsConnected() || isReached(*site))
            continue;
        const bool isWarehouseComing = helpers::contains_if(sites, [&](const noBuildingSite* other) {
            return other != site && BuildingProperties::IsWareHouse(other->GetBuildingType()) && isReached(*other)
                   && world.CalcDistance(other->GetPos(), site->GetPos())
                        <= civ::getActiveContent().GetTransport().maxDistance * 3u / 4u;
        });
        const auto known = outOfReachSince_.find(site->GetPos());
        const unsigned since = known == outOfReachSince_.end() ? currentGF_ : known->second;
        outOfReach.emplace(site->GetPos(), since);
        if(!isWarehouseComing && currentGF_ >= since + OUT_OF_REACH_GFS)
            toRemove.push_back(site);
    }
    outOfReachSince_ = std::move(outOfReach);
    for(const noBuildingSite* site : toRemove)
    {
        OnTornDown(site->GetPos(), site->GetBuildingType(), "kein Lagerträger kommt bis hierher");
        aijh_.GetInterface().DestroyBuilding(site->GetPos());
        outOfReachSince_.erase(site->GetPos());
        // Der Weg auf den Straßen war länger als gedacht: Den Platz sperren, dorthin soll ein Lager
        noRoadPlaces_.emplace_back(site->GetPos(), currentGF_ + NO_ROAD_GFS);
        SetFarPlace(site->GetPos());
    }
}

bool EconomyPlanner::IsTransportOverloaded() const
{
    const civ::TransportRules& rules = civ::getActiveContent().GetTransport();
    bool isAnyCrewComplete = false;
    for(nobBaseWarehouse* wh : player_.GetBuildingRegister().GetStorehouses())
    {
        const PorterCrew& crew = *wh->GetPorterCrew();
        if(crew.GetNumHired() < civ::getNumPorterPlaces(player_.GetGameWorld(), wh->GetBuildingType()))
            continue;
        if(crew.GetAverageWait() >= rules.assistDelay)
            return true;
        isAnyCrewComplete = true;
    }
    if(!isAnyCrewComplete)
        return false;
    unsigned waitingLong = 0;
    for(const Ware* ware : player_.GetWares())
    {
        // Zu schwer für die Hände: Ihr fehlt ein Transportmittel, kein Lager
        if(!ware->GetHauler() && ware->IsWaitingAtFlag()
           && civ::getActiveContent().GetVolume(ware->type) <= rules.capacity
           && ware->GetWaitingGFs() > rules.collectDelay + rules.assistDelay)
            ++waitingLong;
    }
    return waitingLong >= OVERLOADED_WAITING_WARES;
}

MapPoint EconomyPlanner::FindPlaceForWarehouse() const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const auto toWarehouse = [&](const MapPoint pt) {
        unsigned result = std::numeric_limits<unsigned>::max();
        for(const nobBaseWarehouse* warehouse : player_.GetBuildingRegister().GetStorehouses())
            result = std::min(result, world.CalcDistance(pt, warehouse->GetPos()));
        return result;
    };
    // Fahnen mit wartenden Waren: Zahl der Waren und Entfernung zum nächsten Lager
    struct Waiting
    {
        MapPoint pos;
        unsigned num, distance;
    };
    std::vector<Waiting> flags;
    for(const Ware* ware : player_.GetWares())
    {
        if(ware->GetHauler() || !ware->IsWaitingAtFlag())
            continue;
        const MapPoint pos = ware->GetLocation()->GetPos();
        const auto it =
          std::find_if(flags.begin(), flags.end(), [pos](const Waiting& flag) { return flag.pos == pos; });
        if(it != flags.end())
            ++it->num;
        else
            flags.push_back({pos, 1u, toWarehouse(pos)});
    }
    MapPoint best = MapPoint::Invalid();
    unsigned bestSaved = 0;
    for(const Waiting& candidate : flags)
    {
        if(candidate.distance < MIN_WAREHOUSE_DISTANCE)
            continue;
        unsigned saved = 0;
        for(const Waiting& flag : flags)
        {
            const unsigned distance = world.CalcDistance(flag.pos, candidate.pos);
            if(distance < flag.distance)
                saved += flag.num * (flag.distance - distance);
        }
        if(saved > bestSaved)
        {
            bestSaved = saved;
            best = candidate.pos;
        }
    }
    return best;
}

MapPoint EconomyPlanner::FindPlaceTowardsFarPlace() const
{
    // Nicht ganz am Rand: Auch das Lager selbst braucht Material
    const GameWorldBase& world = player_.GetGameWorld();
    const unsigned maxWay = civ::getActiveContent().GetTransport().porterDistance * 4u / 5u;
    MapPoint best = MapPoint::Invalid();
    unsigned bestDistance = world.CalcDistance(farPlace_, player_.GetHQPos());
    std::vector<const noRoadNode*> starts;
    for(const nobBaseWarehouse* warehouse : player_.GetBuildingRegister().GetStorehouses())
        starts.push_back(warehouse);
    if(starts.empty())
        return best;
    world.GetRoadPathFinder().Explore(starts, maxWay, [&](const noRoadNode& node, const unsigned length) {
        const unsigned distance = world.CalcDistance(node.GetPos(), farPlace_);
        if(length >= MIN_WAREHOUSE_DISTANCE && distance < bestDistance)
        {
            best = node.GetPos();
            bestDistance = distance;
        }
        return false;
    });
    return best;
}

void EconomyPlanner::AddStorageOrder()
{
    const bool isFull = IsStorageFull(), hasFarPlace = HasFarPlace();
    if(!isFull && !hasFarPlace && !IsTransportOverloaded())
        return; // An order that is there is removed with its cause
    // Reichen die Lagerträger nicht weit genug: an die Grenze ihrer Reichweite. Träger überlastet: dorthin, wo die
    // Waren warten. Lohnt sich kein Platz, hilft ein weiteres Lager nicht
    const MapPoint near = hasFarPlace ? FindPlaceTowardsFarPlace() : FindPlaceForWarehouse();
    if(!isFull && !near.isValid())
        return;
    const BuildingType bld = ChooseWarehouse();
    if(bld == BuildingType::Headquarters)
        return;
    // One at a time: the next one when this one is finished and the storage is still full
    if(helpers::contains_if(orders_, [](const Order& order) { return order.cause == OrderCause::Storage; })
       || snapshot_.buildings[bld].numSites > 0 || aijh_.GetConstruction().GetNumPendingSites(bld) > 0)
        return;
    Order order;
    order.building = bld;
    order.cause = OrderCause::Storage;
    order.near = near;
    AddOrder(std::move(order));
}

void EconomyPlanner::AddRenewalOrders()
{
    // Walddichte (Stand 2026-12-16): Nur dauerhafte Holzfäller bekommen Förster, und erst, wenn in ihrer Reichweite
    // weniger als WOOD_LOW_TREES Bäume stehen. Rodende Holzfäller bekommen keinen; sie werden dauerhaft, wenn die
    // Zielwirtschaft mehr dauerhafte braucht (PromoteClearingWoodcutters), sonst abgerissen, wenn ihr Wald gefällt ist.
    // Förster nach Raten (Nutzer, 2026-12-17): Die Förster einer Gruppe dauerhafter Holzfäller müssen zusammen so viel
    // pflanzen, wie die Holzfäller fällen. Ein Förster versorgt die Holzfäller in FORESTER_COVER_DISTANCE; was einer
    // nicht braucht, bekommt der nächste (ShareRenewers). Ein weiterer Förster kommt, wenn ein Holzfäller danach
    // weniger als FORESTER_COVERAGE seiner Fällrate bekommt. Beispiel nach den Spieldaten: Holzfäller 0,53 Bäume je
    // Minute, Förster 0,78: 2 Förster reichen für 3 Holzfäller. Förster werden nie angehalten: Ist ihr Gebiet voll,
    // finden sie keinen Platz und pflanzen nichts. Höchstens MAX_OPEN_FORESTERS Aufträge warten gleichzeitig
    const EconomyGraph& graph = civAI_.GetGraph();
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    PromoteClearingWoodcutters();
    for(const Renewer& renewer : graph.GetRenewers())
    {
        if(!managed_[renewer.building] || !player_.IsBuildingEnabled(renewer.building))
            continue;
        // Wo Erneuerer stehen oder hinkommen
        std::vector<MapPoint> renewers;
        for(const nobUsual* building : buildings.GetBuildings(renewer.building))
            renewers.push_back(building->GetPos());
        for(const noBuildingSite* site : buildings.GetBuildingSites())
        {
            if(site->GetBuildingType() == renewer.building)
                renewers.push_back(site->GetPos());
        }
        for(const auto& [pos, placement] : placements_)
        {
            if(placement.building == renewer.building && !world.GetSpecObj<noBaseBuilding>(pos))
                renewers.push_back(pos);
        }
        unsigned open = 0;
        for(const Order& order : orders_)
        {
            if(order.cause != OrderCause::Renewal || order.building != renewer.building)
                continue;
            if(order.state == OrderState::Placed)
                renewers.push_back(order.placedAt);
            else
            {
                ++open;
                if(order.near.isValid())
                    renewers.push_back(order.near);
            }
        }
        const auto covered = [&](const MapPoint pos) {
            return helpers::contains_if(renewers, [&](const MapPoint other) {
                return other.isValid() && world.CalcDistance(pos, other) <= FORESTER_COVER_DISTANCE;
            });
        };
        const unsigned maxOpen = CanWorkWhenBuilt(renewer.building) ? MAX_OPEN_FORESTERS : 1u;
        std::vector<BuildingType> harvesters;
        for(const Recipe& recipe : graph.GetRecipes())
        {
            if(!sameSource(recipe.source, renewer.source) || recipe.reach == 0
               || helpers::contains(harvesters, recipe.building))
                continue;
            harvesters.push_back(recipe.building);
            std::vector<MapPoint> positions;
            for(const nobUsual* building : buildings.GetBuildings(recipe.building))
                positions.push_back(building->GetPos());
            for(const noBuildingSite* site : buildings.GetBuildingSites())
            {
                if(site->GetBuildingType() == recipe.building)
                    positions.push_back(site->GetPos());
            }
            // Rodende Holzfäller bekommen keinen Förster
            helpers::erase_if(positions, [this](const MapPoint pos) { return IsClearingWoodcutter(pos); });
            // Die Bäume, die ein Holzfäller je Minute von den Förstern in seiner Nähe bekommt
            const bool byRate = recipe.source.kind == SourceKind::Trees;
            const double plantRate = byRate ? GetPlantRate(renewer.building) : 0.,
                         fellRate = PlanStepsPerBuilding(recipe);
            const auto shareTrees = [&]() {
                std::vector<std::vector<unsigned>> inReach(positions.size());
                for(unsigned i = 0; i < positions.size(); ++i)
                {
                    for(unsigned k = 0; k < renewers.size(); ++k)
                    {
                        if(renewers[k].isValid()
                           && world.CalcDistance(positions[i], renewers[k]) <= FORESTER_COVER_DISTANCE)
                            inReach[i].push_back(k);
                    }
                }
                return EconomyPlanner::ShareRenewers(inReach, static_cast<unsigned>(renewers.size()), fellRate,
                                                     plantRate);
            };
            std::vector<double> planted;
            if(byRate)
                planted = shareTrees();
            for(unsigned i = 0; i < positions.size(); ++i)
            {
                const MapPoint pos = positions[i];
                if(open >= maxOpen)
                    break;
                if(byRate ? planted[i] >= FORESTER_COVERAGE * fellRate : covered(pos))
                    continue;
                // Genug Wald in seiner Reichweite: noch kein Förster (Bäume des Originals, Förster des Originals)
                if(recipe.source.kind == SourceKind::Trees
                   && MapProfile::CountSourceNodes(world, pos, recipe.reach, recipe.source) >= WOOD_LOW_TREES)
                    continue;
                const auto tried = noRenewerPlace_.find(pos);
                if(tried != noRenewerPlace_.end() && currentGF_ < tried->second + RENEWER_RETRY_GFS)
                    continue;
                // Ohne Setzlinge arbeitet er nicht (F-206)
                if(recipe.source.kind == SourceKind::Trees && !HasSaplings())
                    continue;
                Order order;
                order.building = renewer.building;
                order.cause = OrderCause::Renewal;
                order.forBuilding = recipe.building;
                order.near = pos;
                if(AddOrder(std::move(order)))
                {
                    ++open;
                    renewers.push_back(pos);
                    // Der neue Förster gibt auch den anderen Holzfällern der Gruppe Bäume
                    if(byRate)
                        planted = shareTrees();
                }
            }
        }
    }
}

std::vector<double> EconomyPlanner::ShareRenewers(const std::vector<std::vector<unsigned>>& inReach,
                                                  const unsigned numRenewers, const double fellRate,
                                                  const double plantRate)
{
    constexpr double tiny = 1e-6;
    const auto numHarvesters = static_cast<unsigned>(inReach.size());
    std::vector<double> result(numHarvesters, 0.), left(numRenewers, plantRate);
    // Bäume je Minute, die Förster k dem Holzfäller i gibt
    std::vector<std::vector<double>> given(numRenewers, std::vector<double>(numHarvesters, 0.));
    for(unsigned first = 0; first < numHarvesters; ++first)
    {
        while(fellRate - result[first] > tiny)
        {
            // Ein Förster mit freien Bäumen, direkt oder über Holzfäller, die ihren Anteil von einem anderen Förster
            // bekommen können: viaRenewer[k] ist der Holzfäller, der Förster k erreicht hat, viaHarvester[i] der
            // Förster, der seine Bäume von Holzfäller i zurückbekäme
            constexpr unsigned none = std::numeric_limits<unsigned>::max();
            std::vector<unsigned> viaRenewer(numRenewers, none), viaHarvester(numHarvesters, none), queue{first};
            unsigned found = none;
            for(unsigned pos = 0; pos < queue.size() && found == none; ++pos)
            {
                const unsigned harvester = queue[pos];
                for(const unsigned renewer : inReach[harvester])
                {
                    if(viaRenewer[renewer] != none)
                        continue;
                    viaRenewer[renewer] = harvester;
                    if(left[renewer] > tiny)
                    {
                        found = renewer;
                        break;
                    }
                    for(unsigned other = 0; other < numHarvesters; ++other)
                    {
                        if(other != first && viaHarvester[other] == none && given[renewer][other] > tiny)
                        {
                            viaHarvester[other] = renewer;
                            queue.push_back(other);
                        }
                    }
                }
            }
            if(found == none)
                break;
            // So viel, wie auf dem ganzen Weg möglich ist
            double amount = std::min(fellRate - result[first], left[found]);
            for(unsigned harvester = viaRenewer[found]; harvester != first;
                harvester = viaRenewer[viaHarvester[harvester]])
                amount = std::min(amount, given[viaHarvester[harvester]][harvester]);
            left[found] -= amount;
            unsigned renewer = found;
            for(unsigned harvester = viaRenewer[found];; harvester = viaRenewer[renewer])
            {
                given[renewer][harvester] += amount;
                if(harvester == first)
                    break;
                renewer = viaHarvester[harvester];
                given[renewer][harvester] -= amount;
            }
            result[first] += amount;
        }
    }
    return result;
}

void EconomyPlanner::PromoteClearingWoodcutters()
{
    // Aufstieg (Stand 2026-12-25): Ein fertiger rodender Holzfäller wird dauerhaft, wenn
    // 1. in seiner Reichweite weniger als WOOD_LOW_TREES Bäume stehen (sein Wald ist bald gefällt),
    // 2. die Zielwirtschaft mehr Holzfäller braucht, als dauerhafte da sind (fertig, Baustelle, bestellt),
    // 3. kein anderer rodender Holzfäller in seinem Umkreis steht (GetClearingForesterDistance; Nutzer, 2026-12-25):
    //    Neben einem rodenden darf kein Förster stehen, der dauerhafte bekäme also nie einen, und
    // 4. ein Förster für ihn da ist (in FORESTER_COVER_DISTANCE) oder in seine Reichweite passt.
    // Der nächste an einem Lager zuerst (kurze Wege). Sonst bleibt er rodend und wird abgerissen, wenn nichts mehr da
    // ist
    const civ::Content& content = civ::getActiveContent();
    if(content.GetLuaWork(BuildingType::Woodcutter) || content.GetLuaWork(BuildingType::Forester)
       || !managed_[BuildingType::Forester] || !player_.IsBuildingEnabled(BuildingType::Forester))
        return;
    // Alle PROMOTION_CHECK_GFS (Bäume wachsen und fallen langsam)
    if(lastPromotionCheckGF_ != 0 && currentGF_ < lastPromotionCheckGF_ + PROMOTION_CHECK_GFS)
        return;
    lastPromotionCheckGF_ = std::max(1u, currentGF_);
    const auto line = std::find_if(plan_.begin(), plan_.end(),
                                   [](const PlanLine& l) { return l.building == BuildingType::Woodcutter; });
    const unsigned wanted = line != plan_.end() ? line->target : 0u;
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    const unsigned reach = nofFarmhand::GetWorkRadius(BuildingType::Woodcutter);
    unsigned permanent = 0;
    std::vector<MapPoint> candidates;
    for(const nobUsual* building : buildings.GetBuildings(BuildingType::Woodcutter))
    {
        const MapPoint pos = building->GetPos();
        if(!IsClearingWoodcutter(pos))
            ++permanent;
        else if(CountTrees(player_, pos, reach) < WOOD_LOW_TREES)
            candidates.push_back(pos);
    }
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(site->GetBuildingType() == BuildingType::Woodcutter && !IsClearingWoodcutter(site->GetPos()))
            ++permanent;
    }
    for(const auto& [pos, placement] : placements_)
    {
        if(placement.building == BuildingType::Woodcutter && !world.GetSpecObj<noBaseBuilding>(pos)
           && !IsClearingWoodcutter(pos))
            ++permanent;
    }
    const std::vector<MapPoint> clearing = GetClearingPositions();
    helpers::erase_if(candidates, [&](const MapPoint pos) {
        return helpers::contains_if(clearing, [&](const MapPoint other) {
            return other != pos && world.CalcDistance(pos, other) <= GetClearingForesterDistance();
        });
    });
    if(permanent >= wanted || candidates.empty())
        return;
    const auto toWarehouse = [&](const MapPoint pt) {
        unsigned result = std::numeric_limits<unsigned>::max();
        for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
            result = std::min(result, world.CalcDistance(pt, warehouse->GetPos()));
        return result;
    };
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](const MapPoint lhs, const MapPoint rhs) { return toWarehouse(lhs) < toWarehouse(rhs); });
    // Wo Förster stehen oder hinkommen
    std::vector<MapPoint> foresters;
    for(const nobUsual* forester : buildings.GetBuildings(BuildingType::Forester))
        foresters.push_back(forester->GetPos());
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(site->GetBuildingType() == BuildingType::Forester)
            foresters.push_back(site->GetPos());
    }
    for(const Order& order : orders_)
    {
        if(order.building == BuildingType::Forester && order.state == OrderState::Placed)
            foresters.push_back(order.placedAt);
    }
    // Förster meiden die Reichweite der Köhler (ihre Meiler brauchen den Platz)
    std::vector<std::pair<MapPoint, unsigned>> avoid;
    if(!content.GetLuaWork(BuildingType::Charburner))
    {
        const unsigned distance =
          nofFarmhand::GetWorkRadius(BuildingType::Charburner) + nofFarmhand::GetWorkRadius(BuildingType::Forester);
        for(const nobUsual* charburner : buildings.GetBuildings(BuildingType::Charburner))
            avoid.emplace_back(charburner->GetPos(), distance);
    }
    // Und die der rodenden Holzfäller
    const auto avoidClearing = [&](const MapPoint except) {
        std::vector<std::pair<MapPoint, unsigned>> result = avoid;
        for(const MapPoint other : clearing)
        {
            if(other != except)
                result.emplace_back(other, GetClearingForesterDistance());
        }
        return result;
    };
    // Höchstens 2 Platzsuchen je Schritt
    unsigned searches = 2;
    for(const MapPoint pos : candidates)
    {
        if(permanent >= wanted || searches == 0)
            break;
        const bool covered = helpers::contains_if(foresters, [&](const MapPoint other) {
            return other.isValid() && world.CalcDistance(pos, other) <= FORESTER_COVER_DISTANCE;
        });
        if(!covered)
        {
            --searches;
            aijh_.UpdateNodesAround(pos, reach + 2u);
            const MapPoint place = aijh_.FindForesterPosition(pos, avoidClearing(pos), 0u);
            if(!place.isValid() || IsFieldPlace(place)
               || CountTrees(player_, place, nofFarmhand::GetWorkRadius(BuildingType::Forester)) >= FORESTER_MAX_TREES)
                continue;
        }
        aijh_.GetInterface().SetClearingWoodcutter(pos, false);
        unclearingPending_.push_back(pos);
        ++permanent;
        const std::string text = "AUFSTIEG rodender Holzfäller bei " + pointName(pos) + " wird dauerhaft: "
                                 + std::to_string(CountTrees(player_, pos, reach)) + " Bäume in Reichweite, "
                                 + "die Zielwirtschaft braucht " + std::to_string(wanted) + " Holzfäller, dauerhaft "
                                 + std::to_string(permanent) + (covered ? ", ein Förster steht schon" : "");
        LogDecision(text);
        decisions_.push_back(text);
    }
}

double EconomyPlanner::GetPlantRate(const BuildingType renewer)
{
    const civ::WorkTimes times = civ::getActiveContent().GetWorkTimes(renewer);
    const unsigned cycle = std::max(1u, times.wait + times.work + times.waitAfter);
    return std::max(0.01, static_cast<double>(EconomyStatistics::GetGFsPerMinute()) / cycle * HARVESTER_EFFICIENCY);
}

// ---------------------------------------------------------------------------------------------------------------------
// Working on the list

void EconomyPlanner::ProcessList()
{
    unsigned searchBudget = SEARCHES_PER_STEP;
    toolsClaimed_.assign(groups_.size(), 0u);
    helpersClaimed_ = 0;
    // The orders made while the list is worked on (e.g. the producer of a missing input) are worked on in the same
    // step: every order has its state (blocked or not) when the forecast is computed again at the end of the step
    std::vector<unsigned> done;
    for(unsigned pass = 0; pass < MAX_LIST_PASSES; ++pass)
    {
        std::vector<unsigned> ids;
        for(const Order* order : GetList())
        {
            if(!helpers::contains(done, order->id))
                ids.push_back(order->id);
        }
        if(ids.empty())
            break;
        for(const unsigned id : ids)
        {
            ProcessOrder(id, searchBudget);
            done.push_back(id);
        }
    }
}

void EconomyPlanner::KeepMaterial(const Order& order)
{
    takeMaterial(freeMaterial_, order.building, reservedMaterial_);
}

void EconomyPlanner::ProcessOrder(const unsigned id, unsigned& searchBudget)
{
    Order* order = Find(id);
    if(!order || order->state == OrderState::Placed)
        return;
    // Created for an order that cannot be built until the situation changes: of no use (e.g. the well for a brewery
    // without grain)
    if(order->parent != 0 && order->cause != OrderCause::Territory && IsChainBlocked(order->parent))
    {
        Remove(id);
        return;
    }
    const BuildingType bld = order->building;
    // Blocked: tried again when its condition is met (material there, situation changed ...). A self-solving order and
    // an order without a way are checked every step
    if(order->state == OrderState::Blocked && !order->selfSolving && !IsRetryMet(order->retry, *order))
    {
        // An order works on its unmet rule in every step: a needed one keeps the material that is there, and the
        // solution is ordered again if it is gone (e.g. no place for the sawmill ordered for it). A needed one keeps
        // its tools and helper too
        const RetryCondition::Kind kind = order->retry.kind;
        ClaimToolsAndHelpers(*order);
        if(kind == RetryCondition::Kind::Material || kind == RetryCondition::Kind::Builder
           || kind == RetryCondition::Kind::Helpers)
        {
            if(kind == RetryCondition::Kind::Material)
            {
                std::vector<GoodType> missing;
                order->reason = DescribeMissingMaterial(bld, missing);
            }
            SolveRule(id, order->retry);
            return;
        }
        return;
    }
    // A harvester without a place with enough of its source waits for the renewer ordered for it and is placed beside
    // its site. No place for the renewer either: no place for this way (tried again when the situation changed)
    const auto renewer = std::find_if(orders_.begin(), orders_.end(), [id, bld](const Order& other) {
        return other.parent == id && other.cause == OrderCause::Renewal && other.forBuilding == bld;
    });
    if(renewer != orders_.end())
    {
        if(renewer->state == OrderState::Blocked && renewer->retry.kind == RetryCondition::Kind::NoPlace)
        {
            if(order->forWare != GoodType::Nothing)
                failedWays_.push_back({order->forWare, order->Type(), GetSituation()});
            Remove(id);
            return;
        }
        if(renewer->state != OrderState::Placed)
        {
            order->state = OrderState::Waiting;
            order->reason = "wartet auf " + buildingName(renewer->building);
            return;
        }
        if(!order->besideRenewer)
        {
            const auto* site = player_.GetGameWorld().GetSpecObj<noBaseBuilding>(renewer->placedAt);
            if(!site || site->GetPlayer() != player_.GetPlayerId())
            {
                followUp_ = true;
                order->state = OrderState::Waiting;
                order->reason = "wartet auf die Baustelle von " + buildingName(renewer->building);
                return;
            }
            order->near = renewer->placedAt;
            order->besideRenewer = true;
        }
    }
    // Waits for the orders created for it. A self-solving order is the solution itself and does not wait
    if(!order->selfSolving)
    {
        const auto child = std::find_if(orders_.begin(), orders_.end(), [id](const Order& other) {
            return other.parent == id && other.state != OrderState::Placed;
        });
        if(child != orders_.end())
        {
            order->state = OrderState::Waiting;
            order->reason = "wartet auf " + buildingName(child->building);
            return;
        }
    }

    // Zielplanung (2026-12-16): Ein Auftrag wartet auf seine Eingänge, bis jeder verfügbar ist (CheckInputs). Seine
    // Zulieferer stehen selbst in der Zielwirtschaft, weiter oben in der Liste; sobald ihre Baustellen stehen, kommt
    // er. Solange er wartet, fragt er kein Baumaterial an (Blocked, nicht WaitsForResources)
    {
        const std::string inputs = CheckInputs(*order);
        if(!inputs.empty())
        {
            order->state = OrderState::Blocked;
            order->reason = inputs;
            order->retry = {RetryCondition::Kind::Input, GetSituation()};
            return;
        }
    }
    RetryCondition retry;
    const std::string rule = CheckRules(*order, retry);
    if(!rule.empty())
    {
        order->waitEntries.clear();
        // Werkzeug: welche fehlen (das Werkzeug-Ziel der Zielplanung bestellt sie; Baumaterial setzt SolveRule)
        if(retry.kind == RetryCondition::Kind::Tool)
            CheckToolsAndHelpers(order, bld, true, &order->waitEntries);
        order->state = order->selfSolving ? OrderState::Waiting : OrderState::Blocked;
        order->reason = rule;
        order->retry = retry;
        ClaimToolsAndHelpers(*order);
        SolveRule(id, retry);
        return;
    }

    bool searchedAll = false;
    const MapPoint pos = SearchPlace(*order, searchBudget, searchedAll);
    if(pos.isValid())
    {
        // A military building gets its type at the place
        const BuildingType bld = order->building;
        // Ohne das ganze Material (MayPlaceBeforeMaterial): die fehlenden Waren für diesen Schritt merken
        std::vector<GoodType> earlyWares;
        if(!HasMaterial(bld))
            DescribeMissingMaterial(bld, earlyWares);
        if(!aijh_.PlaceBuilding(bld, pos))
            return;
        earlyPlaced_.insert(earlyPlaced_.end(), earlyWares.begin(), earlyWares.end());
        // Ein neuer Holzfäller im Wald (mindestens WOOD_LOW_TREES Bäume in Reichweite) ist rodend: Er bekommt keinen
        // Förster. Neben einem Förster oder mit weniger Bäumen ist er dauerhaft: Der Förster pflanzt nach, dort würde
        // er nie fertig
        if(bld == BuildingType::Woodcutter && !civ::getActiveContent().GetLuaWork(bld) && !order->besideRenewer
           && (order->cause == OrderCause::Clearing
               || (CountTrees(player_, pos, nofFarmhand::GetWorkRadius(bld)) >= WOOD_LOW_TREES
                   && !IsNearAny(GetForesterPositions(), pos, GetClearingForesterDistance()))))
        {
            aijh_.GetInterface().SetClearingWoodcutter(pos, true);
            clearingPending_.push_back(pos);
        }
        AIJH::ConstructionMaterial taken{};
        takeMaterial(freeMaterial_, bld, taken);
        double payOff = 0;
        {
            const Recipe* placedRecipe = FindRecipe(order->Type());
            payOff = placedRecipe ? GetUnitsToPayOff(*placedRecipe) : 0.;
            const int inReach = placedRecipe && placedRecipe->reach > 0 ?
                                  static_cast<int>(MapProfile::CountSourceNodes(
                                    player_.GetGameWorld(), pos, placedRecipe->reach, placedRecipe->source)) :
                                  -1;
            placements_[pos] = Placement{currentGF_, bld, order->cause, inReach};
            // Mehrere Quellen: Für welche es gebaut wird, bestimmt, für welche Gruppe es zählt (GetGroupAt)
            groupAt_.erase(pos);
            placedGroups_.erase(pos);
            if(order->group >= 0)
                placedGroups_.emplace(pos, order->Type());
        }
        // Ein neuer Sammler teilt sich die Quelle: das freie Vorkommen neu zählen (L2). Er ist nicht mehr der erste
        // Erzeuger seiner Ware (GetUnitsToPayOff)
        freeSourceCache_.clear();
        longSourceCache_.clear();
        payOffCache_.clear();
        // Placed: its costs, tools and worker are planned if it was not counted at the start of the step. What it will
        // make and use is part of the forecast from now on (a site ordered)
        const bool counted = helpers::contains(plannedOrderIds_, id);
        if(!counted)
            AddPlanned(bld, true, true, 0);
        order = Find(id);
        {
            std::string text = "PLATZIERT " + buildingName(bld) + " bei " + pointName(pos) + " – ";
            if(order->cause == OrderCause::Goal)
            {
                const PlanType type = order->Type();
                const auto line =
                  std::find_if(plan_.begin(), plan_.end(), [&](const PlanLine& l) { return l.Type() == type; });
                text += std::string("Ziel ") + goalName(order->goal) + ": " + order->goalWhy;
                if(line != plan_.end())
                {
                    text += " (Soll " + std::to_string(line->target) + ", vorher " + std::to_string(line->have) + ")";
                    if(!line->compare.empty())
                        text += "; " + line->compare;
                }
                if(payOff > 0)
                    text += "; das Vorkommen lohnt sich ab " + num(payOff) + " Einheiten";
                if(!earlyWares.empty())
                    text += "; ohne " + wareNames(earlyWares) + " (wird hergestellt, die Baustelle fragt es an)";
            } else if(order->cause == OrderCause::Territory)
            {
                text += "Militär: ";
                switch(order->territory)
                {
                    case TerritoryNeed::Place: text += "Bauplatz für " + buildingName(order->forBuilding); break;
                    case TerritoryNeed::Source:
                        text += civAI_.GetGraph().GetSourceName(order->territorySource) + " für "
                                + buildingName(order->forBuilding);
                        break;
                    case TerritoryNeed::Expansion: text += "Ausdehnung"; break;
                    case TerritoryNeed::None: text += "-"; break;
                }
            } else if(order->cause == OrderCause::Clearing)
            {
                text += "Roden: " + std::to_string(CountTrees(player_, pos, nofFarmhand::GetWorkRadius(bld)))
                        + " Bäume in Reichweite" + (noMilitaryPlace_ ? ", der Wald versperrt die Grenze" : "");
            } else if(order->cause == OrderCause::Renewal)
            {
                text += "Förster für " + buildingName(order->forBuilding)
                        + (order->near.isValid() ? " bei " + pointName(order->near) : std::string(" ohne Bauplatz"));
            } else
                text += causeName(order->cause) + (order->reason.empty() ? std::string() : ": " + order->reason);
            LogDecision(text);
            decisions_.push_back(text);
        }
        order->state = OrderState::Placed;
        RecomputeForecast();
        // Stays in the list until the building is finished (renewers: until they worked one balance length)
        order = Find(id);
        order->placedAt = pos;
        order->reason.clear();
        // The renewer ordered for it renews around it from now on (no other one for it while it starts up)
        for(Order& other : orders_)
        {
            if(other.parent == id && other.cause == OrderCause::Renewal)
                other.near = pos;
        }
        return;
    }
    if(!searchedAll)
    {
        order->state = OrderState::Open;
        order->reason = "suche Bauplatz";
        return;
    }
    const RetryCondition noPlace{RetryCondition::Kind::NoPlace, GetSituation(), currentGF_};
    const Recipe* noPlaceRecipe = FindRecipe(order->Type());
    const Source noPlaceSource = noPlaceRecipe && noPlaceRecipe->reach > 0 ? noPlaceRecipe->source : Source{};
    if(order->cause == OrderCause::Territory)
    {
        order->state = OrderState::Blocked;
        order->reason = "kein Bauplatz an der Grenze";
        order->retry = noPlace;
        return;
    }
    // Roden: kein Wald, der sich lohnt. AddClearingOrder sucht nach CLEARING_RETRY_GFS wieder
    if(order->cause == OrderCause::Clearing)
    {
        noClearingPlaceGF_ = currentGF_;
        Remove(id);
        return;
    }
    // Lager: kein Platz bei den wartenden Waren, dann irgendwo im eigenen Land
    if(order->cause == OrderCause::Storage && order->near.isValid())
    {
        order->near = MapPoint::Invalid();
        order->state = OrderState::Open;
        order->reason = "kein Bauplatz bei den wartenden Waren";
        return;
    }
    // Zielplanung: Ein Förster für einen vorhandenen Holzfäller ohne Platz bekommt kein Militärgebäude. Bäume werden
    // gefällt, dann wird Platz frei: AddRenewalOrders versucht es nach RENEWER_RETRY_GFS wieder
    if(order->cause == OrderCause::Renewal && order->parent == 0 && order->near.isValid())
    {
        noRenewerPlace_[order->near] = currentGF_;
        Remove(id);
        return;
    }
    // A harvester for good without a place with enough of its source in reach: a renewer is ordered for it, the
    // harvester is placed beside its site (the source in reach does not count there)
    if(!order->besideRenewer && order->cause != OrderCause::Renewal)
    {
        const Recipe* recipe = FindRecipe(order->Type());
        const Renewer* renewerOfSource = recipe && recipe->reach > 0 ? FindRenewer(recipe->source) : nullptr;
        // Bäume: nur mit Setzlingen, sonst arbeitete keiner von beiden je (F-206)
        if(renewerOfSource && (recipe->source.kind != SourceKind::Trees || HasSaplings()))
        {
            const std::string reason = "kein Bauplatz mit " + std::to_string(GetMinSourceInReach(*recipe)) + " "
                                       + civAI_.GetGraph().GetSourceName(recipe->source)
                                       + " in Reichweite: kommt neben " + buildingName(renewerOfSource->building);
            Order planter;
            planter.building = renewerOfSource->building;
            planter.cause = OrderCause::Renewal;
            planter.parent = id;
            planter.forBuilding = bld;
            AddOrder(std::move(planter));
            order = Find(id);
            order->state = OrderState::Waiting;
            order->reason = reason;
            return;
        }
    }
    // Zielplanung: kein Bauplatz für diesen Weg. Die Zielwirtschaft wählt einen anderen Erzeuger, dieser gilt wieder,
    // sobald sich Land oder Forschung ändern. Ein Militärgebäude holt Land für ihn (der Auftrag entfällt)
    if(order->forWare != GoodType::Nothing && order->cause == OrderCause::Goal)
    {
        failedWays_.push_back({order->forWare, order->Type(), GetSituation(), order->longSource});
        // Kein Militärgebäude für einen Verwerter von Überschuss und für einen Sammler nur für Wissen: Für die
        // Wissenspunkte kommt ein anderes Gebäude
        if(order->goal != PlanGoal::Disposal && !order->longSource)
            AddTerritoryOrder(TerritoryNeed::Place, 0, order->forWare, bld, noPlaceSource);
        Remove(id);
        return;
    }
    order->state = OrderState::Blocked;
    order->reason = "kein Bauplatz";
    order->retry = noPlace;
    // Removing the children moves the orders in the list: `order` is not valid anymore
    const GoodType forWare = order->forWare;
    RemoveUnplacedChildren(id);
    AddTerritoryOrder(TerritoryNeed::Place, id, forWare, bld, noPlaceSource);
}

unsigned EconomyPlanner::CountWaitingForInput(const PlanType& type) const
{
    const BuildingType bld = type.building;
    const Recipe* recipe = FindRecipe(type);
    if(!recipe || !BuildingProperties::IsUsual(bld))
        return 0;
    unsigned result = 0;
    for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
    {
        if(type.group >= 0 && GetGroupAt(bld, building->GetPos()) != type.group)
            continue;
        std::vector<GoodType> missing;
        if(WaitsForInput(*building, GetDiagnosis(*building, *recipe, missing)))
            ++result;
    }
    return result;
}

std::string EconomyPlanner::CheckInputs(const Order& order) const
{
    const Recipe* recipe = FindRecipe(order.Type());
    if(!recipe || recipe->inputs.empty() || order.cause == OrderCause::Territory)
        return std::string();
    const EconomyGraph& graph = civAI_.GetGraph();
    // Ein Gebäude dieses Typs wartet schon auf Eingänge (gemessen über die Bilanzlänge)
    const bool typeWaits = CountWaitingForInput(order.Type()) > 0;
    const auto checkRecipe = [&](const Recipe& group) -> std::string {
        for(const RecipeInput& input : group.inputs)
        {
            // Ein Eingang, den es selbst herstellt (Saatgut der Plantagen): es fängt mit den Pflanzen auf der Karte an
            if(std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                   return MakesOwnInput(group, good) || ProducesWare(group, good);
               }))
                continue;
            const bool surplus = std::any_of(input.wares.begin(), input.wares.end(), [&](const GoodType good) {
                return GetWareStatus(good).state == SupplyState::Surplus;
            });
            if(typeWaits && !surplus)
            {
                return "Eingang " + shortWares(input.wares) + ": ein " + buildingName(order.building)
                       + " wartet schon auf Eingänge";
            }
            const bool made = std::any_of(input.wares.begin(), input.wares.end(),
                                          [&](const GoodType good) { return producible_[good]; });
            if(made || surplus || InputSlotSuffices(input, group))
                continue;
            if(std::any_of(input.wares.begin(), input.wares.end(),
                           [this](const GoodType good) { return WillBeMadeSoon(good); }))
                continue;
            return "Eingang " + shortWares(input.wares)
                   + " fehlt: nicht im Lager, kein Gebäude stellt ihn her, kein "
                     "Erzeuger im Bau, der ihn bald liefert";
        }
        // Ein Gebäude nur für Wissen bringt seine Punkte auch ohne Arbeit (F-117). Nahrung, Wasser und Wärme der
        // Siedler gehen vor jedem Preis: Ein Well wartet nicht, bis Eimer billig sind
        const bool ignoresPrices =
          order.cause == OrderCause::Goal && (order.goal == PlanGoal::Knowledge || order.goal == PlanGoal::Supply);
        if(!ignoresPrices && IsOutbid(group))
        {
            return "Eingänge woanders mehr wert: Ein " + buildingName(order.building)
                   + " bekäme nach der Inputverteilung nichts";
        }
        return std::string();
    };
    // Mehrere Gruppen: Es reicht, wenn eine arbeiten kann. Sonst der Grund der ersten
    std::string reason;
    for(const unsigned idx : GetRecipesOf(order.Type()))
    {
        const std::string groupReason = checkRecipe(graph.GetRecipes()[idx]);
        if(groupReason.empty())
            return std::string();
        if(reason.empty())
            reason = groupReason;
    }
    return reason;
}

std::string EconomyPlanner::CheckRules(const Order& order, RetryCondition& retry) const
{
    const BuildingType bld = order.building;
    if(!player_.IsBuildingEnabled(bld))
    {
        retry = {RetryCondition::Kind::Research, GetSituation()};
        return "nicht erforscht";
    }
    // Rücklage (PlanGoals): Baumaterial ohne Erzeuger bekommen bis auf MATERIAL_RESERVE nur Aufträge der Kette, die
    // es herstellt
    if(!materialReserve_.empty())
    {
        const auto line =
          std::find_if(plan_.begin(), plan_.end(), [&](const PlanLine& l) { return l.Type() == order.Type(); });
        for(const CostEntry& entry : BUILDING_COSTS[bld])
        {
            std::vector<GoodType> wares = entry.wares;
            helpers::erase(wares, GoodType::Nothing);
            if(wares.empty() || !std::all_of(wares.begin(), wares.end(), [&](const GoodType good) {
                   return materialReserve_.count(good);
               }))
                continue;
            const bool inChain =
              line != plan_.end() && std::any_of(wares.begin(), wares.end(), [&](const GoodType good) {
                  return helpers::contains(line->forMaterial, good);
              });
            if(inChain)
                continue;
            int available = 0;
            for(const GoodType good : wares)
                available += std::max(0, freeMaterial_[good] - static_cast<int>(materialReserve_.at(good)));
            if(available < static_cast<int>(entry.amount))
            {
                retry = {RetryCondition::Kind::Material, GetSituation()};
                return wareNames(wares) + ": die Rücklage ist für die Kette, die es herstellt";
            }
        }
    }
    std::vector<GoodType> missingMaterial;
    std::string material = DescribeMissingMaterial(bld, missingMaterial);
    if(!material.empty() && !MayPlaceBeforeMaterial(bld))
    {
        retry = {RetryCondition::Kind::Material, GetSituation()};
        return material;
    }
    if(!HasBuilderFor(order))
    {
        retry = {RetryCondition::Kind::Builder, GetSituation()};
        return "kein Bauarbeiter";
    }
    // Military building: a soldier free in the warehouses for every military building site and this one (rule of
    // the old AI, without its limit of building sites)
    if(BuildingProperties::IsMilitary(bld) && !aijh_.GetConstruction().HasSoldiersForMilitarySite())
    {
        retry = {RetryCondition::Kind::Soldiers, GetSituation()};
        return "keine Soldaten frei";
    }
    // The forecast of its tools and of the helpers allows it (the building sites and the orders above it count)
    const std::string toolsAndHelpers = CheckToolsAndHelpers(&order, bld, true);
    if(!toolsAndHelpers.empty())
    {
        retry = {toolsAndHelpers.rfind(HELPERS_MISSING, 0) == 0 ? RetryCondition::Kind::Helpers :
                                                                  RetryCondition::Kind::Tool,
                 GetSituation()};
        return toolsAndHelpers;
    }
    return std::string();
}

bool EconomyPlanner::MayWaitForPeople(const Order& order) const
{
    return order.cause == OrderCause::Goal && order.goal == PlanGoal::Supply
           && civ::usesPopulation(player_.GetGameWorld());
}

bool EconomyPlanner::HasBuilderFor(const Order& order) const
{
    if(aijh_.GetConstruction().HasEnoughBuildersAvailable())
        return true;
    if(!MayWaitForPeople(order))
        return false;
    // Es fehlen nur Leute, nicht der Hammer: Ein Bauarbeiter arbeitet noch, oder für den nächsten liegt einer bereit
    return player_.GetInventory()[Job::Builder] > 0 || civ::getActiveContent().GetJobTools(Job::Builder).empty()
           || GetBuilderToolStock() > 0;
}

unsigned EconomyPlanner::GetAvailableBuilders() const
{
    // Builders in the warehouses and the free helpers who can become builders (with the tool of the builder, if he
    // needs one)
    const int freeHelpers = std::max(0, GetFreeHelpers());
    const unsigned recruitable = civ::getActiveContent().GetJobTools(Job::Builder).empty() ?
                                   freeHelpers :
                                   std::min<unsigned>(freeHelpers, GetBuilderToolStock());
    return snapshot_.inWarehousesPeople[Job::Builder] + recruitable;
}

int EconomyPlanner::GetFreeHelpers() const
{
    // Helpers in the warehouses minus those already promised: workers asked for and building sites which will need
    // a worker
    int promised = 0;
    for(const auto job : helpers::enumRange<Job>())
        promised += snapshot_.jobsWanted[job];
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(BuildingProperties::IsUsual(bld))
            promised += snapshot_.buildings[bld].numSites;
    }
    return static_cast<int>(snapshot_.freeSettlers) - promised;
}

bool EconomyPlanner::NeedsHelper(const BuildingType bld) const
{
    const auto job = getJob(bld);
    if(!job || !BuildingProperties::IsUsual(bld))
        return false;
    // Workers of the job free in the warehouses (not wanted elsewhere, not planned for other buildings yet)
    return snapshot_.inWarehousesPeople[*job] <= snapshot_.jobsWanted[*job] + workersPlanned_[*job];
}

unsigned EconomyPlanner::GetBuilderToolStock() const
{
    unsigned result = 0;
    for(const GoodType tool : civ::getActiveContent().GetJobTools(Job::Builder))
        result += snapshot_.inWarehouses[tool];
    return result;
}

std::string EconomyPlanner::CheckToolsAndHelpers(const Order* order, const BuildingType bld, const bool withList,
                                                 std::vector<std::vector<GoodType>>* lacking) const
{
    if(!BuildingProperties::IsUsual(bld))
        return std::string();
    // Rules of the list: the forecast without the orders not placed yet, minus what the orders above keep for
    // themselves, must leave what this one needs. Otherwise (one more building of the type): the forecast with all
    // planned ones
    const bool counted = order && helpers::contains(plannedOrderIds_, order->id);
    // What the forecast of the tools leaves for this building, text if it does not leave enough
    const auto checkTools = [&](const std::vector<GoodType>& wares, const unsigned amount) {
        const auto it = groupIndex_.find(sorted(wares));
        if(it == groupIndex_.end())
            return std::string();
        const WareStatus& status = groups_[it->second].status;
        // Ein Hersteller des Werkzeugs rechnet nicht mit, was er selbst machen würde: Er wartet hier nur auf Werkzeuge,
        // ohne die er gar nicht arbeitet, also auch keine herstellt (Kreis, Konzept „Problemlösung" vom 05.12.,
        // Beispiel 4: die Metalworks ohne Zange). Kommt das Werkzeug nicht, erkennt die Sackgassen-Analyse den Kreis,
        // und der Mangel weicht auf ein Werkzeug aus einem anderen Material aus
        const double byOrders = withList ? status.plannedByOrders : 0.;
        const unsigned claimed = withList && it->second < toolsClaimed_.size() ? toolsClaimed_[it->second] : 0u;
        const double available = status.forecast + byOrders - claimed;
        // Its own tools are in the forecast if it is planned (all planned ones) or added back (rules of the list)
        const double own = (counted && !withList) ? 0. : static_cast<double>(amount);
        if(available - own >= 0)
            return std::string();
        std::ostringstream out;
        out << wareNames(groups_[it->second].wares) << " (Prognose " << num(status.forecast);
        if(withList)
            out << ", für Aufträge " << num(byOrders) << ", davon darüber " << claimed;
        out << ")";
        return out.str();
    };
    // The tool to recruit its worker (jobs recruited with a tool): without it there is no worker
    if(const GoodType tool = GetRecruitTool(bld); tool != GoodType::Nothing)
    {
        const std::string missing = checkTools({tool}, 1);
        if(!missing.empty())
        {
            if(lacking)
                *lacking = {{tool}};
            return "Werkzeug fehlt: " + missing;
        }
    }
    // Tool reform: only a building that does not work without tools (base speed 0) waits, for a tool of any of its
    // slots giving work speed. Its other tools, and all tools of a building working slowly without them, are a bonus:
    // they are asked for (planned) and their makers come by the forecast, but the building does not wait for them
    // (Nutzer, 2026-11-18)
    const std::vector<std::vector<GoodType>> workTools = EconomyGraph::GetWorkTools(civ::getActiveContent(), bld);
    if(!workTools.empty())
    {
        std::string missing;
        std::vector<GoodType> anyOf;
        for(const std::vector<GoodType>& wares : workTools)
        {
            const std::string slotMissing = checkTools(wares, 1);
            if(slotMissing.empty())
                return CheckHelpers(order, bld, withList, counted);
            missing += (missing.empty() ? "" : " oder ") + slotMissing;
            anyOf.insert(anyOf.end(), wares.begin(), wares.end());
        }
        // Ein Werkzeug irgendeines Platzes reicht: ein Eintrag
        if(lacking)
            *lacking = {anyOf};
        return "Werkzeug fehlt: " + missing;
    }
    return CheckHelpers(order, bld, withList, counted);
}

std::string EconomyPlanner::CheckHelpers(const Order* order, const BuildingType bld, const bool withList,
                                         const bool counted) const
{
    if(order && MayWaitForPeople(*order))
        return std::string();
    const bool needsHelper = counted ? helpers::contains(plannedHelpers_, order->id) : NeedsHelper(bld);
    if(needsHelper)
    {
        double available = helpers_.forecast;
        if(withList)
            available += static_cast<double>(helpers_.plannedByOrders) - helpersClaimed_;
        // Bevölkerung: Die letzten freien Siedler bleiben für Gebäude, die Nahrung, Wasser und Wärme liefern. Ohne
        // Nahrung kommen keine neuen Siedler
        if(order && civ::usesPopulation(player_.GetGameWorld()))
            available -= SUPPLY_WORKER_RESERVE;
        const double own = (counted && !withList) ? 0. : 1.;
        if(available - own < 0)
        {
            std::ostringstream out;
            out << HELPERS_MISSING << " (Prognose " << num(helpers_.forecast);
            if(withList)
                out << ", für Aufträge " << num(helpers_.plannedByOrders) << ", davon darüber " << helpersClaimed_;
            out << ")";
            return out.str();
        }
    }
    return std::string();
}

void EconomyPlanner::ClaimToolsAndHelpers(const Order& order)
{
    // Only what is planned for it (orders not planned do not count in the forecast)
    if(!BuildingProperties::IsUsual(order.building) || !helpers::contains(plannedOrderIds_, order.id))
        return;
    std::vector<OpenDemand> demand;
    AddToolDemand(demand, order.building);
    for(const OpenDemand& entry : demand)
    {
        const auto it = groupIndex_.find(sorted(entry.wares));
        if(it == groupIndex_.end())
            continue;
        if(toolsClaimed_.size() <= it->second)
            toolsClaimed_.resize(groups_.size(), 0u);
        toolsClaimed_[it->second] += entry.amount;
    }
    if(helpers::contains(plannedHelpers_, order.id))
        ++helpersClaimed_;
}

void EconomyPlanner::SolveRule(const unsigned id, const RetryCondition& retry)
{
    Order* order = Find(id);
    if(!order)
        return;
    const BuildingType bld = order->building;
    switch(retry.kind)
    {
        case RetryCondition::Kind::Material:
        {
            // The order keeps the material that is there (orders below and other buildings must not take it). The
            // producers of construction material come from the goal "Baumaterial" of the Zielplanung
            AIJH::ConstructionMaterial free = freeMaterial_;
            KeepMaterial(*order);
            std::vector<std::pair<GoodType, unsigned>> lacking;
            // The wares of each entry lacking (any of them would do)
            std::vector<std::vector<GoodType>> lackingWares;
            const BuildingCosts costs = AIJH::getMaterialOrder(bld);
            for(const unsigned i : AIJH::getEntryOrder(costs))
            {
                const CostEntry& entry = costs[i];
                int amount = entry.amount;
                for(const GoodType good : entry.wares)
                {
                    const int part = std::min(std::max(free[good], 0), amount);
                    free[good] -= part;
                    amount -= part;
                }
                if(amount <= 0)
                    continue;
                GoodType good = entry.wares.size() == 1u ? entry.wares.front() : ChooseWare(entry.wares);
                if(good == GoodType::Nothing)
                    good = entry.wares.front();
                lacking.emplace_back(good, static_cast<unsigned>(amount));
                lackingWares.push_back(entry.wares);
            }
            // Was fehlt, für die Sackgassen-Analyse
            order->waitEntries = lackingWares;
            if(lacking.empty())
                break;
            // Why it is missing, e.g. "Bretter: frei -4, Prognose -3; Sägewerk: ... -> Holz: ..."
            const std::string why = ExplainWare(lacking.front().first, 2);
            // Material made by a chain the building is part of (a woodcutter lacking boards): it is the solution
            // itself. It gets what comes back to the warehouses before everybody else, building sites outside the chain
            // whose material is not built in yet are cancelled
            std::vector<std::pair<GoodType, unsigned>> selfSolved;
            if(order->selfSolving)
            {
                for(unsigned i = 0; i < lacking.size(); ++i)
                {
                    // The ware of the entry its chain makes (a quarry lacking "walls" of wood, boards or stones)
                    const auto ware =
                      std::find_if(lackingWares[i].begin(), lackingWares[i].end(),
                                   [&](const GoodType good) { return helpers::contains(GetChain(good), bld); });
                    if(ware == lackingWares[i].end())
                        continue;
                    selfSolved.emplace_back(*ware, lacking[i].second);
                    reservedMaterial_[*ware] += lacking[i].second;
                }
            }
            const std::string cancelled = selfSolved.empty() ? std::string() : CancelSitesFor(selfSolved);
            order = Find(id);
            if(!order)
                break;
            if(!selfSolved.empty())
                order->reason = "Vorrang (löst den Mangel selbst): " + order->reason;
            order->reason += " – " + why;
            if(!cancelled.empty())
                order->reason += "; abgebrochen: " + cancelled;
            break;
        }
        case RetryCondition::Kind::Helpers: AddHelpersOrder(id); break;
        case RetryCondition::Kind::Builder:
            // A builder is recruited from a helper and his tool (kept in stock by the tool orders)
            if(helpers_.forecast < 1)
                AddHelpersOrder(id);
            break;
        case RetryCondition::Kind::Now:
        case RetryCondition::Kind::Tool:
        case RetryCondition::Kind::Research:
        case RetryCondition::Kind::NoWay:
        case RetryCondition::Kind::Soldiers:
        case RetryCondition::Kind::NoPlace:
        case RetryCondition::Kind::Input:
            // Tools: ordered (OrderTools), their makers come with ResolveTools. Research or territory needed. Eingang:
            // seine Erzeuger stehen selbst in der Zielwirtschaft, weiter oben in der Liste
            break;
    }
}

std::string EconomyPlanner::DescribeMissingMaterial(const BuildingType bld, std::vector<GoodType>& missing) const
{
    // The entries take their wares one after another from the free material (the wares fewer other entries take first,
    // the entries with fewest alternatives first): entries sharing wares (wood for walls and roof) cannot both count
    // the same wares. "frei" is what is left for the entry
    AIJH::ConstructionMaterial free = freeMaterial_;
    const BuildingCosts costs = AIJH::getMaterialOrder(bld);
    std::string result;
    for(const unsigned i : AIJH::getEntryOrder(costs))
    {
        const CostEntry& entry = costs[i];
        int available = 0, stock = 0, atFlags = 0, forSites = 0, forOrdersAbove = 0;
        for(const GoodType good : entry.wares)
        {
            available += std::max(0, free[good]);
            stock += static_cast<int>(snapshot_.inWarehouses[good]);
            atFlags += static_cast<int>(snapshot_.withoutGoal[good]);
            forSites +=
              static_cast<int>(snapshot_.inWarehouses[good] + snapshot_.withoutGoal[good]) - stepFreeMaterial_[good];
            forOrdersAbove += std::max(0, stepFreeMaterial_[good]) - std::max(0, freeMaterial_[good]);
        }
        int amount = entry.amount;
        for(const GoodType good : entry.wares)
        {
            const int part = std::min(std::max(free[good], 0), amount);
            free[good] -= part;
            amount -= part;
        }
        if(available >= static_cast<int>(entry.amount))
            continue;
        // Any ware of the entry would do
        for(const GoodType good : entry.wares)
        {
            if(!helpers::contains(missing, good))
                missing.push_back(good);
        }
        std::ostringstream out;
        out << wareNames(BUILDING_COSTS[bld][i].wares) << " fehlt: " << static_cast<unsigned>(entry.amount)
            << " nötig, " << available << " frei (Lager " << stock << ", ohne Ziel an Fahnen " << atFlags
            << ", Baustellen brauchen noch " << forSites << ", für Aufträge darüber " << forOrdersAbove << ")";
        result += (result.empty() ? "" : "; ") + out.str();
    }
    return result;
}

std::string EconomyPlanner::ExplainWare(const GoodType good, const unsigned depth)
{
    const WareStatus& status = GetWareStatus(good);
    std::ostringstream out;
    out << wareName(good) << ": frei " << num(status.free) << ", Prognose " << num(status.forecast);
    const std::vector<WayCheck> ways = RankProducers(good, 0);
    if(ways.empty())
        return out.str() + ", kein Erzeuger";
    if(ways.front().blocked)
        return out.str() + ", " + ways.front().reason;
    const Recipe& recipe = civAI_.GetGraph().GetRecipes()[ways.front().recipe];
    const BuildingTypeState& state = snapshot_.buildings[recipe.building];
    const unsigned working = state.numBuildings - state.withoutWorker;
    out << "; " << buildingName(recipe.building) << ": " << working << " arbeiten";
    if(working > 0)
        out << " (Produktivität " << state.GetProductivity() << " %)";
    if(state.numSites > 0)
        out << ", " << state.numSites << " Baustellen";
    if(state.withoutWorker > 0)
        out << ", " << state.withoutWorker << " ohne Arbeiter";
    if(depth > 0)
    {
        for(const GoodType input : recipe.inputWares)
        {
            if(!InputSuffices(input, recipe))
                return out.str() + " -> " + ExplainWare(input, depth - 1);
        }
    }
    return out.str();
}

std::vector<BuildingType> EconomyPlanner::GetChain(const GoodType good)
{
    const auto cached = chainCache_.find(good);
    if(cached != chainCache_.end())
        return cached->second;
    // The best producer of the ware, and for each of its inputs that does not suffice the best producer of that input
    // and so on. Example boards: sawmill; wood does not suffice: woodcutter. Renewers do not make wares now
    const std::vector<Recipe>& recipes = civAI_.GetGraph().GetRecipes();
    std::vector<BuildingType> chain;
    std::vector<GoodType> todo{good}, seen;
    while(!todo.empty())
    {
        const GoodType current = todo.back();
        todo.pop_back();
        if(helpers::contains(seen, current))
            continue;
        seen.push_back(current);
        const std::vector<WayCheck> ways = RankProducers(current, 0);
        if(ways.empty() || ways.front().blocked)
            continue;
        const Recipe& recipe = recipes[ways.front().recipe];
        if(!helpers::contains(chain, recipe.building))
            chain.push_back(recipe.building);
        for(const GoodType input : recipe.inputWares)
        {
            if(!InputSuffices(input, recipe))
                todo.push_back(input);
        }
    }
    chainCache_[good] = chain;
    return chain;
}

void EconomyPlanner::MarkSelfSolving()
{
    // Self-solving: its building is part of the chain making the construction
    // material it lacks, and it can work (its inputs suffice), e.g. a woodcutter lacking boards when the sawmills lack
    // wood. A sawmill lacking boards and wood solves nothing
    for(Order& order : orders_)
        order.selfSolving = false;
    for(Order& order : orders_)
    {
        if(order.state == OrderState::Placed)
            continue;
        std::vector<GoodType> missing;
        if(DescribeMissingMaterial(order.building, missing).empty())
            continue;
        const Recipe* recipe = FindRecipe(order.Type());
        if(!recipe || !AnyRecipeOf(order.Type(), [this](const Recipe& group) { return InputsSuffice(group); }))
            continue;
        for(const GoodType good : missing)
        {
            if(helpers::contains(GetChain(good), order.building))
                order.selfSolving = true;
        }
    }
}

std::string EconomyPlanner::CancelSitesFor(const std::vector<std::pair<GoodType, unsigned>>& lacking)
{
    // Once per step: the cancelled sites need some time to give their material back
    if(cancelledThisStep_)
        return std::string();
    cancelledThisStep_ = true;
    std::ostringstream result;
    const EconomyStatistics& stats = player_.GetEconomyStatistics();
    // Sites of orders of the list are the solution of a problem too: they stay
    std::vector<MapPoint> neededSites;
    for(const Order& order : orders_)
    {
        if(order.state == OrderState::Placed)
            neededSites.push_back(order.placedAt);
    }
    for(const auto& [good, amount] : lacking)
    {
        // Only when stuck: nothing of it made in STUCK_MINUTES and not enough in the warehouses. Otherwise the material
        // comes by itself and the other sites keep theirs
        if(stats.GetProduced(good, STUCK_MINUTES, currentGF_) > 0 || snapshot_.inWarehouses[good] >= amount)
            continue;
        const std::vector<BuildingType> chain = GetChain(good);
        // Sites outside the chain whose builder has not built in anything yet. What comes back: the wares on the way
        // there and those not ordered yet (wares already lying at the site are lost)
        std::vector<std::pair<unsigned, const noBuildingSite*>> candidates;
        for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            const BuildingType bld = site->GetBuildingType();
            if(helpers::contains(chain, bld) || site->IsHarborBuildingSiteFromSea()
               || helpers::contains(neededSites, site->GetPos()))
                continue;
            const std::vector<noBuildingSite::Material>& materials = site->GetMaterials();
            const BuildingCosts& costs = BUILDING_COSTS[bld];
            bool builtIn = false;
            unsigned comesBack = 0;
            for(unsigned i = 0; i < materials.size() && i < costs.size(); ++i)
            {
                builtIn |= materials[i].used > 0;
                if(helpers::contains(costs[i].wares, good))
                    comesBack += costs[i].amount - std::min<unsigned>(costs[i].amount, materials[i].delivered.size());
            }
            if(!builtIn && comesBack > 0)
                candidates.emplace_back(comesBack, site);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });
        unsigned freed = 0;
        for(const auto& [comesBack, site] : candidates)
        {
            if(freed >= amount)
                break;
            aijh_.GetInterface().DestroyBuilding(site->GetPos());
            freed += comesBack;
            result << (result.tellp() > 0 ? ", " : "") << buildingName(site->GetBuildingType()) << " (" << comesBack
                   << " " << wareName(good) << ")";
        }
    }
    return result.str();
}

bool EconomyPlanner::HasMaterial(const BuildingType bld) const
{
    AIJH::ConstructionMaterial free = freeMaterial_;
    AIJH::ConstructionMaterial taken{};
    return takeMaterial(free, bld, taken);
}

bool EconomyPlanner::MayPlaceBeforeMaterial(const BuildingType bld) const
{
    AIJH::ConstructionMaterial free = freeMaterial_;
    const BuildingCosts costs = AIJH::getMaterialOrder(bld);
    bool lacking = false;
    for(const unsigned i : AIJH::getEntryOrder(costs))
    {
        const CostEntry& entry = costs[i];
        int amount = entry.amount;
        for(const GoodType good : entry.wares)
        {
            const int part = std::min(std::max(free[good], 0), amount);
            free[good] -= part;
            amount -= part;
        }
        if(amount <= 0)
            continue;
        lacking = true;
        // Ein Gebäude stellt eine Ware der Gruppe her
        if(std::none_of(entry.wares.begin(), entry.wares.end(),
                        [this](const GoodType good) { return good != GoodType::Nothing && producible_[good]; }))
            return false;
        // Keine Baustelle wartet schon auf eine Ware der Gruppe
        for(const OpenDemand& demand : snapshot_.openDemand)
        {
            if(demand.purpose != WareUse::Construction || demand.amount <= 0)
                continue;
            for(const GoodType good : demand.wares)
            {
                if(good != GoodType::Nothing && helpers::contains(entry.wares, good))
                    return false;
            }
        }
        // In diesem Schritt wurde noch kein Auftrag dafür früh platziert
        for(const GoodType good : entry.wares)
        {
            if(good != GoodType::Nothing && helpers::contains(earlyPlaced_, good))
                return false;
        }
    }
    return lacking;
}

bool EconomyPlanner::IsRetryMet(const RetryCondition& retry, const Order& order) const
{
    const Situation situation = GetSituation();
    const BuildingType bld = order.building;
    switch(retry.kind)
    {
        case RetryCondition::Kind::Now: return true;
        case RetryCondition::Kind::Material: return HasMaterial(bld);
        case RetryCondition::Kind::Builder: return HasBuilderFor(order);
        // The forecasts change every step: checked again
        case RetryCondition::Kind::Helpers:
        case RetryCondition::Kind::Tool: return CheckToolsAndHelpers(&order, bld, true).empty();
        case RetryCondition::Kind::Research: return situation.researched != retry.situation.researched;
        case RetryCondition::Kind::NoWay: return false; // Checked every step anyway
        case RetryCondition::Kind::Input: return CheckInputs(order).empty();
        case RetryCondition::Kind::Soldiers: return aijh_.GetConstruction().HasSoldiersForMilitarySite();
        case RetryCondition::Kind::NoPlace:
            // Militärgebäude: auch nach einer Minute
            if(order.cause == OrderCause::Territory && currentGF_ >= retry.gf + MILITARY_RETRY_GFS)
                return true;
            // More land, or buildings removed (their places are free)
            return situation.HasNewPlaces(retry.situation) || situation.buildings < retry.situation.buildings;
    }
    return true;
}

bool EconomyPlanner::IsFieldPlace(const MapPoint pt) const
{
    // Plantations of lua plant only where their object grows: these places (and those with a plant on them) stay
    // free, also for the flag of a building. The fields of farms and charburners in their original way of working are
    // kept free by the old AI (AIPlayerJH::SetFarmedNodes, SetCharburnerNodes)
    return IsFieldNode(pt) || IsFieldNode(player_.GetGameWorld().GetNeighbour(pt, Direction::SouthEast));
}

bool EconomyPlanner::IsFieldNode(const MapPoint node) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const civ::Content& content = civ::getActiveContent();
    const auto isField = [&](const MapPoint center, const civ::LuaWork& building) {
        if(world.CalcDistance(node, center) > building.plantRadius)
            return false;
        const auto* deposit = world.GetSpecObj<noDeposit>(node);
        return (deposit && helpers::contains(building.plantObjects, deposit->GetObjectIdx()))
               || nofCustomPlanter::CanPlantAnyAt(world, node, building);
    };
    // Werkstätten und eingebaute Gebäude mit plant = { object = ... } (rttr:SetBuilding), einmal bestimmt
    for(const BuildingType bld : planterTypes_)
    {
        const civ::LuaWork* building = content.GetLuaWork(bld);
        for(const nobUsual* plantation : player_.GetBuildingRegister().GetBuildings(bld))
        {
            if(isField(plantation->GetPos(), *building))
                return true;
        }
        if(snapshot_.buildings[bld].numSites == 0)
            continue;
        for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            if(site->GetBuildingType() == bld && isField(site->GetPos(), *building))
                return true;
        }
    }
    return false;
}

MapPoint EconomyPlanner::SearchPlace(Order& order, unsigned& searchBudget, bool& searchedAll)
{
    searchedAll = false;
    if(order.cause == OrderCause::Territory)
    {
        if(searchBudget == 0)
            return MapPoint::Invalid();
        --searchBudget;
        return SearchMilitaryPlace(order, searchedAll);
    }
    if(order.cause == OrderCause::Clearing)
    {
        if(searchBudget == 0)
            return MapPoint::Invalid();
        --searchBudget;
        return SearchClearingPlace(searchedAll);
    }
    const Recipe* recipe = FindRecipe(order.Type());
    const bool renewal = order.cause == OrderCause::Renewal;
    const bool warehouse = BuildingProperties::IsWareHouse(order.building);
    const bool harvester = recipe && recipe->reach > 0 && recipe->source.kind != SourceKind::None;
    const bool material = recipe
                          && std::any_of(recipe->outputs.begin(), recipe->outputs.end(),
                                         [this](const GoodType good) { return isMaterial_[good]; });
    // Anchors with their search radius (Nutzer, 2026-11-17: the rules of the placement of 15.11., implemented better).
    // First, in this order: the point given (renewer at its harvester, harvester beside its renewer), the site of an
    // input placed for it, for a processing building the partners (producers of its inputs, users of its product).
    // Then in turn the buildings holding territory (headquarters, harbors, military buildings), each in its military
    // radius: together they cover the whole territory (Nutzer, 2026-11-18; before: the warehouses in radius 15)
    std::vector<std::pair<MapPoint, unsigned>> anchors;
    std::vector<MapPoint> partners;
    if(order.near.isValid())
        anchors.emplace_back(order.near, SEARCH_RADIUS);
    else
    {
        if(recipe && !harvester && !warehouse)
        {
            partners = GetPartners(*recipe, 30);
            if(!material)
            {
                for(unsigned i = 0; i < partners.size() && i < 3u; ++i)
                    anchors.emplace_back(partners[i], SEARCH_RADIUS);
            }
        }
    }
    const unsigned first = static_cast<unsigned>(anchors.size());
    if(!order.near.isValid())
    {
        const BuildingRegister& buildings = player_.GetBuildingRegister();
        for(const nobBaseWarehouse* building : buildings.GetStorehouses())
        {
            if(building->GetMilitaryRadius() > 0)
                anchors.emplace_back(building->GetPos(), building->GetMilitaryRadius());
        }
        for(const nobMilitary* military : buildings.GetMilitaryBuildings())
            anchors.emplace_back(military->GetPos(), military->GetMilitaryRadius());
        // The nearest to a warehouse first: short ways for the wares, the whole territory if needed
        const GameWorldBase& world = player_.GetGameWorld();
        const auto toWarehouse = [&](const MapPoint pt) {
            unsigned result = std::numeric_limits<unsigned>::max();
            for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
                result = std::min(result, world.CalcDistance(pt, warehouse->GetPos()));
            return result;
        };
        std::stable_sort(anchors.begin() + first, anchors.end(), [&](const auto& lhs, const auto& rhs) {
            return toWarehouse(lhs.first) < toWarehouse(rhs.first);
        });
    }
    if(anchors.empty())
    {
        searchedAll = true;
        return MapPoint::Invalid();
    }
    std::vector<std::pair<MapPoint, unsigned>> avoid;
    // Förster und Köhler in der Arbeitsweise des Originals (Bäume, Meiler). Mit einer Arbeitsweise aus Lua gelten die
    // Regeln der Werkstätten
    const civ::Content& content = civ::getActiveContent();
    const bool originalForester =
      order.building == BuildingType::Forester && !content.GetLuaWork(BuildingType::Forester);
    const bool originalCharburner = !content.GetLuaWork(BuildingType::Charburner);
    if(renewal && originalForester)
    {
        // A forester never where its reach overlaps that of a charburner (its piles need the space) or of a clearing
        // woodcutter (he would fell what the forester plants and never be finished)
        for(const MapPoint pos : GetClearingPositions())
            avoid.emplace_back(pos, GetClearingForesterDistance());
        const unsigned foresterReach = nofFarmhand::GetWorkRadius(BuildingType::Forester);
        const BuildingRegister& buildings = player_.GetBuildingRegister();
        if(originalCharburner)
        {
            for(const nobUsual* charburner : buildings.GetBuildings(BuildingType::Charburner))
                avoid.emplace_back(charburner->GetPos(),
                                   nofFarmhand::GetWorkRadius(BuildingType::Charburner) + foresterReach);
            for(const noBuildingSite* site : buildings.GetBuildingSites())
            {
                if(site->GetBuildingType() == BuildingType::Charburner)
                    avoid.emplace_back(site->GetPos(),
                                       nofFarmhand::GetWorkRadius(BuildingType::Charburner) + foresterReach);
            }
        }
    }
    while(searchBudget > 0)
    {
        if(order.centersTried >= anchors.size())
        {
            order.centersTried = 0;
            if(NeedsShore(order))
            {
                order.withoutShore = true;
                continue;
            }
            searchedAll = true;
            OnOnlyFarPlace();
            return MapPoint::Invalid();
        }
        if(order.centersTried == 0)
            rejectedFar_ = MapPoint::Invalid();
        const unsigned idx = order.centersTried;
        const auto [anchor, radius] = anchors[idx];
        ++order.centersTried;
        --searchBudget;
        aijh_.UpdateNodesAround(anchor, radius);
        MapPoint pos;
        if(order.besideRenewer)
        {
            // Beside the renewer planted for it (the source in its reach does not count)
            const Renewer* renewer = recipe ? FindRenewer(recipe->source) : nullptr;
            pos = aijh_.FindHarvesterPositionBeside(order.building, anchor, renewer ? renewer->reach : 2u);
            if(pos.isValid() && !IsPlaceValid(order, recipe, pos))
                pos = MapPoint::Invalid();
        } else if(renewal && originalForester)
        {
            // In reach of its woodcutter
            pos = aijh_.FindForesterPosition(anchor, avoid, order.near.isValid() ? 0u : radius);
            if(pos.isValid() && (IsFieldPlace(pos) || IsNoRoadPlace(pos) || IsTooFarForPorters(pos, order.building)))
                pos = MapPoint::Invalid();
            // Walddichte: kein Förster in einen Wald, der schon dicht genug ist (er würde gleich angehalten)
            if(pos.isValid()
               && CountTrees(player_, pos, nofFarmhand::GetWorkRadius(BuildingType::Forester)) >= FORESTER_MAX_TREES)
                pos = MapPoint::Invalid();
        } else
            pos = FindPlaceNear(order, recipe, anchor, radius, partners);
        if(pos.isValid())
        {
            order.centersTried = 0;
            return pos;
        }
    }
    return MapPoint::Invalid();
}

std::vector<MapPoint> EconomyPlanner::GetPartners(const Recipe& recipe, const unsigned max) const
{
    // Producers of an input, users of the product (buildings and sites)
    std::vector<BuildingType> types;
    for(const Recipe& other : civAI_.GetGraph().GetRecipes())
    {
        if(other.building == recipe.building || helpers::contains(types, other.building))
            continue;
        const bool makesInput = std::any_of(other.outputs.begin(), other.outputs.end(), [&](const GoodType good) {
            return helpers::contains(recipe.inputWares, good);
        });
        const bool usesProduct =
          std::any_of(other.inputWares.begin(), other.inputWares.end(),
                      [&](const GoodType good) { return helpers::contains(recipe.outputs, good); });
        if(makesInput || usesProduct)
            types.push_back(other.building);
    }
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    std::vector<std::pair<unsigned, MapPoint>> found;
    const auto add = [&](const MapPoint pos) {
        unsigned distance = std::numeric_limits<unsigned>::max();
        for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
            distance = std::min(distance, world.CalcDistance(pos, warehouse->GetPos()));
        found.emplace_back(distance, pos);
    };
    for(const BuildingType bld : types)
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const nobUsual* building : buildings.GetBuildings(bld))
            add(building->GetPos());
    }
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(helpers::contains(types, site->GetBuildingType()))
            add(site->GetPos());
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    std::vector<MapPoint> result;
    for(unsigned i = 0; i < found.size() && i < max; ++i)
        result.push_back(found[i].second);
    return result;
}

bool EconomyPlanner::NeedsShore(const Order& order) const
{
    return !order.withoutShore && BuildingProperties::IsHouse(order.building)
           && civ::usesPopulation(player_.GetGameWorld())
           && helpers::contains_if(civ::getActiveContent().GetNeeds(),
                                   [](const civ::Need& need) { return need.drink > 0; });
}

bool EconomyPlanner::IsPlaceValid(const Order& order, const Recipe* recipe, const MapPoint pt)
{
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingType bld = order.building;
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    // Never on the fields of plantations
    if(IsFieldPlace(pt))
        return false;
    // Nicht neben einer Baustelle, die eben keinen Anschluss an das Straßennetz fand
    if(IsNoRoadPlace(pt))
        return false;
    // Nur, wohin ein Lagerträger Baumaterial bringt und von wo die Leute zum nächsten Lager gehen
    if(IsTooFarForPorters(pt, bld))
    {
        rejectedFar_ = pt;
        return false;
    }
    // Wohnhäuser zuerst dorthin, wo die Bewohner am Ufer trinken können. Sonst hängen sie allein an den Brunnen, und
    // die versorgen auch Kitchen und Brewery. Testpartie 2026-12-31: In solchen Häusern verdursteten die meisten der
    // 169 verdursteten Leute einer KI, während ihr Land im Mittel zu 87 % mit Water versorgt war
    if(NeedsShore(order))
    {
        const unsigned gf = world.GetEvMgr().GetCurrentGF();
        if(shoreDistances_.empty() || gf >= shoreGF_ + SHORE_MAP_GFS)
        {
            shoreDistances_ = civ::getShoreDistances(world, civ::getActiveContent().GetPopulation()->fetchDistance);
            shoreGF_ = gf;
        }
        if(shoreDistances_[world.GetIdx(world.GetNeighbour(pt, Direction::SouthEast))] == civ::NO_SHORE)
            return false;
    }
    // The reach of a charburner never overlaps that of a forester (Nutzer, both ways)
    // Nur Förster in der Arbeitsweise des Originals pflanzen Bäume
    const civ::Content& content = civ::getActiveContent();
    const bool foresterPlantsTrees = !content.GetLuaWork(BuildingType::Forester);
    const auto nearForester = [&](const unsigned distance) {
        if(!foresterPlantsTrees)
            return false;
        for(const nobUsual* building : buildings.GetBuildings(BuildingType::Forester))
        {
            if(world.CalcDistance(pt, building->GetPos()) <= distance)
                return true;
        }
        for(const noBuildingSite* site : buildings.GetBuildingSites())
        {
            if(site->GetBuildingType() == BuildingType::Forester && world.CalcDistance(pt, site->GetPos()) <= distance)
                return true;
        }
        return false;
    };
    const unsigned foresterReach = nofFarmhand::GetWorkRadius(BuildingType::Forester);
    if(bld == BuildingType::Charburner && !content.GetLuaWork(bld)
       && nearForester(nofFarmhand::GetWorkRadius(BuildingType::Charburner) + foresterReach))
        return false;
    // Enough of its source in reach (not beside its renewer: it plants it)
    if(recipe && recipe->reach > 0 && !order.besideRenewer
       && MapProfile::CountSourceNodes(world, pt, recipe->reach, recipe->source) < GetMinSourceInReach(*recipe))
        return false;
    // Farms and plantations with enough nodes for fields
    if(NeedsFields(bld) && !order.besideRenewer && CountFieldNodes(order.Type(), pt, false) < MIN_FIELD_NODES)
        return false;
    // Ein Selbstversorger ohne Vorrat seines Eingangs fängt mit den Pflanzen seiner Art an: mindestens eine in seiner
    // Reichweite (wild oder von einer anderen Plantage gepflanzt)
    if(recipe && NeedsPlantsToStart(*recipe))
    {
        const civ::LuaWork* building = content.GetLuaWork(bld);
        const Source plants{SourceKind::MapObject, recipe->source.index};
        if(!building || MapProfile::CountSourceNodes(world, pt, building->plantRadius, plants) == 0)
            return false;
    }
    // Eine Zucht ohne Zuchttiere im Lager: genug Wildtiere in Reichweite des Züchters
    if(recipe && NeedsBreedersToStart(*recipe)
       && !civ::canStartBreed(world, player_.GetPlayerId(), pt, *content.GetLuaWork(bld)->capture,
                              content.GetLuaWork(bld)->capture->breeds[recipe->breed]))
        return false;
    // Jäger teilen sich die Tiere (Nutzer, 2026-12-17): So viele, wie einer allein braucht, auch nach dem Teilen
    if(bld == BuildingType::Hunter && !content.GetLuaWork(bld) && GetAnimalsForHunter(pt) < ANIMALS_PER_HUNTER)
        return false;
    // Plantagen und Köhler nehmen einander nicht den Platz: keine Felder im Umkreis eines Köhlers (F-209)
    if(const civ::LuaWork* work = content.GetLuaWork(bld);
       work && work->IsPlanter()
       && aijh_.GetInterface().IsNearCharburner(pt, work->plantRadius + AIInterface::GetCharburnerRadius()))
        return false;
    // The rules of the old AI that stay (hunter, quarry, fishery, storehouse, farm, charburner)
    if(!aijh_.IsPlaceAllowed(bld, pt))
        return false;
    // Köhler nur, wo genug Meiler gleichzeitig stehen können (F-209, Nutzer 2026-12-25)
    if(bld == BuildingType::Charburner && !content.GetLuaWork(bld) && CountPilePlaces(pt) < MIN_PILE_PLACES)
        return false;
    // Enough units of the source for one more harvester (Nutzer, 2026-11-18): the nodes its worker can walk to, shared
    // with the other harvesters reaching them, at least UNITS_PER_HARVESTER, 1 if no other one reaches them. Not beside
    // its renewer (it plants the source)
    // Nur für Wissen (longSource): so viele, dass das Vorkommen lange genug reicht
    if(recipe && recipe->reach > 0 && !order.besideRenewer && isMapResource(recipe->source)
       && !HasUnitsForHarvester(*recipe, pt, order.longSource ? GetLongSourceUnits(*recipe) : 0.))
        return false;
    return true;
}

unsigned EconomyPlanner::CountPilePlaces(const MapPoint pt) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    return civ::countPilePlaces(
      world, player_.GetPlayerId(), pt, [this](const MapPoint node) { return IsFieldNode(node); },
      [&world](const MapPoint node) { return AIInterface::IsRoadNodeOk(world, node); });
}

double EconomyPlanner::GetAnimalsForHunter(const MapPoint pt) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    const unsigned reach = civ::getActiveContent().GetWorkRadius(BuildingType::Hunter).value_or(HUNTER_RADIUS);
    std::vector<MapPoint> hunters;
    for(const nobUsual* building : buildings.GetBuildings(BuildingType::Hunter))
        hunters.push_back(building->GetPos());
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(site->GetBuildingType() == BuildingType::Hunter)
            hunters.push_back(site->GetPos());
    }
    for(const auto& [pos, placement] : placements_)
    {
        if(placement.building == BuildingType::Hunter && !world.GetSpecObj<noBaseBuilding>(pos))
            hunters.push_back(pos);
    }
    // Der Jäger sucht in einem Quadrat um seine Hütte (nofHunter::TryStartHunting)
    const auto reaches = [&](const MapPoint hunter, const MapPoint animal) {
        const unsigned dx = absDiff(hunter.x, animal.x), dy = absDiff(hunter.y, animal.y);
        return std::min(dx, world.GetWidth() - dx) <= reach && std::min(dy, world.GetHeight() - dy) <= reach;
    };
    double result = 0;
    const int radius = static_cast<int>(reach);
    for(int y = -radius; y <= radius; ++y)
    {
        for(int x = -radius; x <= radius; ++x)
        {
            const MapPoint curPt = world.MakeMapPoint(Position(pt) + Position(x, y));
            for(const noBase& figure : world.GetFigures(curPt))
            {
                if(figure.GetType() != NodalObjectType::Animal || !static_cast<const noAnimal&>(figure).CanHunted())
                    continue;
                const auto others = std::count_if(hunters.begin(), hunters.end(), [&](const MapPoint hunter) {
                    return hunter != pt && reaches(hunter, curPt);
                });
                result += 1. / static_cast<double>(others + 1);
            }
        }
    }
    return result;
}

std::vector<std::pair<MapPoint, unsigned>> EconomyPlanner::GetHarvesters(const Source& source) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    // The harvesters of the source and their reach: buildings, building sites and sites ordered by the planner
    std::vector<std::pair<MapPoint, unsigned>> result;
    std::vector<BuildingType> types;
    for(const Recipe& other : civAI_.GetGraph().GetRecipes())
    {
        if(other.reach == 0 || !sameSource(other.source, source) || helpers::contains(types, other.building))
            continue;
        types.push_back(other.building);
        for(const nobUsual* building : buildings.GetBuildings(other.building))
            result.emplace_back(building->GetPos(), other.reach);
        for(const noBuildingSite* site : buildings.GetBuildingSites())
        {
            if(site->GetBuildingType() == other.building)
                result.emplace_back(site->GetPos(), other.reach);
        }
        for(const auto& [pos, placement] : placements_)
        {
            if(placement.building == other.building && !world.GetSpecObj<noBaseBuilding>(pos))
                result.emplace_back(pos, other.reach);
        }
    }
    return result;
}

bool EconomyPlanner::UsesFreeSource(const Recipe& recipe)
{
    return recipe.reach > 0 && isMapResource(recipe.source);
}

bool EconomyPlanner::IsProducerComing(const GoodType good) const
{
    const EconomyGraph& graph = civAI_.GetGraph();
    return helpers::contains_if(graph.GetProducers(good), [&](const unsigned idx) {
        const Recipe& recipe = graph.GetRecipes()[idx];
        if(!ProducesWare(recipe, good) || helpers::contains(recipe.returned, good))
            return false;
        const PlanType type = TypeOf(recipe);
        return CountComing(type) > 0 || helpers::contains_if(orders_, [&](const Order& other) {
                   return other.Type() == type && other.state == OrderState::Placed;
               });
    });
}

bool EconomyPlanner::CanMakeAt(const Recipe& recipe, const GoodType good, const MapPoint pt) const
{
    const bool isTrees = recipe.source.kind == SourceKind::Trees;
    const civ::Content& content = civ::getActiveContent();
    if((!isTrees && recipe.source.kind != SourceKind::Animals) || content.GetLuaWork(recipe.building))
        return true;
    // Baumarten oder Tierarten, die die Ware bringen
    std::vector<unsigned> kinds;
    const civ::Products* products = content.GetProducts(recipe.building);
    if(isTrees)
    {
        const GoodType mainWood = products ? products->product : GoodType::Wood;
        for(unsigned i = 0; i < content.GetTreeSpecies().size(); ++i)
        {
            const civ::TreeSpecies& species = content.GetTreeSpecies()[i];
            const GoodType wood = species.wood != GoodType::Nothing ? species.wood : mainWood;
            if(species.fellable && (wood == good || species.sapling == good))
                kinds.push_back(i);
        }
    }
    if(products && !products->recipes.empty())
    {
        for(const civ::RecipeProduct& product : products->recipes.front().products)
        {
            const std::vector<unsigned>& own = isTrees ? product.trees : product.animals;
            // Die erste Ware ohne eigene Bäume ist Holz: Das bestimmen die Baumarten oben
            if(helpers::contains(product.GetWares(), good) && (!own.empty() || kinds.empty()))
            {
                if(own.empty())
                    return true;
                kinds.insert(kinds.end(), own.begin(), own.end());
            }
        }
    }
    if(kinds.empty())
        return true;
    const GameWorldBase& world = player_.GetGameWorld();
    if(!isTrees)
    {
        const std::vector<bool> animals = civ::findSourcesAt(world, player_.GetPlayerId(), recipe.building, pt);
        return helpers::contains_if(kinds, [&](const unsigned kind) { return kind < animals.size() && animals[kind]; });
    }
    unsigned numTrees = 0;
    return world.CheckPointsInRadius(
      pt, nofFarmhand::GetWorkRadius(recipe.building),
      [&](const MapPoint node, unsigned) {
          const auto* tree = world.GetSpecObj<noTree>(node);
          return tree && helpers::contains(kinds, tree->GetSpecies()) && ++numTrees >= MIN_TREES_FOR_WARE;
      },
      false);
}

bool EconomyPlanner::WillBeMadeSoon(const GoodType good) const
{
    const EconomyGraph& graph = civAI_.GetGraph();
    const civ::Content& content = civ::getActiveContent();
    return helpers::contains_if(graph.GetProducers(good), [&](const unsigned idx) {
        const Recipe& recipe = graph.GetRecipes()[idx];
        if(!ProducesWare(recipe, good) || helpers::contains(recipe.returned, good))
            return false;
        // Felder müssen erst wachsen, Zuchttiere erst gefangen werden
        const civ::LuaWork* work = content.GetLuaWork(recipe.building);
        if(recipe.source.kind == SourceKind::Plantable || recipe.source.kind == SourceKind::Land
           || (work && work->capture))
            return false;
        const bool hasInputs = std::all_of(recipe.inputs.begin(), recipe.inputs.end(), [&](const RecipeInput& input) {
            return InputSlotSuffices(input, recipe) || helpers::contains_if(input.wares, [&](const GoodType ware) {
                       return producible_[ware] || ProducesWare(recipe, ware)
                              || GetWareStatus(ware).state == SupplyState::Surplus;
                   });
        });
        if(!hasInputs)
            return false;
        const PlanType type = TypeOf(recipe);
        for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            if(site->GetBuildingType() == type.building
               && (type.group < 0 || GetGroupAt(type.building, site->GetPos()) == type.group)
               && CanMakeAt(recipe, good, site->GetPos()))
                return true;
        }
        return helpers::contains_if(orders_, [&](const Order& other) {
            return other.Type() == type && other.state == OrderState::Placed && other.placedAt.isValid()
                   && CanMakeAt(recipe, good, other.placedAt);
        });
    });
}

bool EconomyPlanner::IsOutbid(const Recipe& recipe) const
{
    const civ::InputDistribution& distribution = player_.GetWareDistribution().GetInputs();
    if(!distribution.IsActive() || recipe.inputs.empty() || recipe.outputs.empty())
        return false;
    // Den Gebäuden dieses Typs teilt sie schon von jedem Eingang etwas zu
    if(std::all_of(recipe.inputs.begin(), recipe.inputs.end(), [&](const RecipeInput& input) {
           return helpers::contains_if(
             input.wares, [&](const GoodType good) { return distribution.GetAmount(good, recipe.building) > 0; });
       }))
        return false;
    const civ::WareValues& worths = GetWorths();
    // Was ein Arbeitsschritt wert ist. Von mehreren Produkten macht es eins, höchstens das wertvollste
    double worth = 0;
    for(const GoodType good : recipe.outputs)
    {
        if(ProducesWare(recipe, good))
            worth = std::max(worth, GetPiecesPerStep(recipe, good) * toMinutes(worths.GetWorth(good)));
    }
    for(const GoodType good : recipe.byproducts)
    {
        if(ProducesWare(recipe, good))
            worth += GetPiecesPerStep(recipe, good) * toMinutes(worths.GetWorth(good));
    }
    // Was seine Eingänge kosten: was verloren geht, wenn sie dem Abnehmer fehlen, der sie jetzt bekommt
    double cost = 0;
    for(const RecipeInput& input : recipe.inputs)
    {
        double lowest = std::numeric_limits<double>::max();
        for(const GoodType good : input.wares)
        {
            const std::optional<civ::Worth> price = distribution.GetCost(good);
            const bool isLeft = distribution.GetLeft(good) >= civ::AMOUNT_UNIT;
            lowest = std::min(lowest, !price || isLeft ? 0. : toMinutes(*price) * input.AmountOf(good) / 100.);
        }
        if(!input.wares.empty())
            cost += lowest;
    }
    // Der Preis ist das Gebot dessen, der gerade noch etwas bekommt: Wer etwa genauso viel daraus macht, bekommt auch
    // etwas
    return worth < OUTBID_SHARE * cost;
}

bool EconomyPlanner::IsWithoutHope(const Recipe& recipe) const
{
    const EconomyGraph& graph = civAI_.GetGraph();
    const auto isComing = [&](const GoodType good) {
        return producible_[good] || GetWareStatus(good).state == SupplyState::Surplus || IsProducerComing(good)
               || helpers::contains_if(graph.GetProducers(good), [&](const unsigned idx) {
                      const Recipe& producer = graph.GetRecipes()[idx];
                      return ProducesWare(producer, good) && helpers::contains_if(orders_, [&](const Order& order) {
                                 return order.Type() == TypeOf(producer);
                             });
                  });
    };
    return !AnyRecipeOf(recipe.building, [&](const Recipe& group) {
        return std::all_of(group.inputs.begin(), group.inputs.end(), [&](const RecipeInput& input) {
            double steps = 0;
            for(const GoodType good : input.wares)
                steps += 100. * snapshot_.inWarehouses[good] / std::max(1u, input.AmountOf(good));
            return steps >= 1. || helpers::contains_if(input.wares, [&](const GoodType good) {
                       return ProducesWare(group, good) || isComing(good);
                   });
        });
    });
}

bool EconomyPlanner::IsNeededForKnowledge(const BuildingType bld) const
{
    const civ::KnowledgePoints& points = player_.GetGameWorld().GetTechTree().GetBuildingKnowledge(bld);
    const civ::KnowledgePoints available = civ::calcAvailableKnowledge(player_);
    return helpers::contains_if(helpers::enumRange<civ::KnowledgeType>(), [&](const civ::KnowledgeType type) {
        return points[type] > 0
               && (missingKnowledge_[type] > 0 || available[type] < points[type] * civ::KNOWLEDGE_SCALE);
    });
}

void EconomyPlanner::TearDownStarvedWorkshops()
{
    const unsigned window = STARVED_MINUTES * EconomyStatistics::GetGFsPerMinute();
    // Die Messung des Gebäudes reicht BALANCE_MINUTES zurück: Hat es darin nichts hergestellt, fehlen nur noch die
    // übrigen Minuten
    constexpr unsigned measured = std::min(BALANCE_MINUTES, STARVED_MINUTES);
    const unsigned waiting = window - measured * EconomyStatistics::GetGFsPerMinute();
    std::map<MapPoint, unsigned, MapPointLess> starved;
    std::vector<const nobUsual*> hopeless;
    for(const Recipe& recipe : civAI_.GetGraph().GetBuildingRecipes())
    {
        if(!managed_[recipe.building] || !BuildingProperties::IsUsual(recipe.building) || recipe.inputs.empty()
           || recipe.source.kind != SourceKind::None)
            continue;
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
        {
            const WorkTimeMeasure::Totals totals = building->GetWorkTotals();
            std::vector<GoodType> missing;
            if(totals.produced > 0 || !WaitsForInput(*building, GetDiagnosis(*building, recipe, missing)))
                continue;
            const auto it = starvedSince_.find(building->GetPos());
            const unsigned since = it != starvedSince_.end() ? it->second : currentGF_;
            starved[building->GetPos()] = since;
            if(since + waiting <= currentGF_ && building->GetFinishedGF() + window <= currentGF_
               && IsWithoutHope(recipe) && !IsNeededForKnowledge(recipe.building))
                hopeless.push_back(building);
        }
    }
    starvedSince_ = std::move(starved);
    for(const nobUsual* building : hopeless)
    {
        starvedSince_.erase(building->GetPos());
        OnTornDown(building->GetPos(), building->GetBuildingType(), "ohne Eingänge");
        aijh_.GetInterface().DestroyBuilding(building->GetPos());
    }
}

bool EconomyPlanner::IsMadeOrComing(const GoodType good) const
{
    return producible_[good] || IsProducerComing(good);
}

double EconomyPlanner::GetUnitsToPayOff(const BuildingType bld) const
{
    const Recipe* recipe = FindRecipe(bld);
    return recipe ? GetUnitsToPayOff(*recipe) : 0.;
}

double EconomyPlanner::GetUnitsToPayOff(const Recipe& recipe) const
{
    // Nachwachsende Quellen gehen nicht zu Ende: Bäume mit Förstern, Gäste (Harz, Bienenstöcke) füllen sich wieder
    if(!UsesFreeSource(recipe) || IsRenewable(recipe.source)
       || (recipe.source.kind == SourceKind::MapObject && isGuest(recipe.source.index)))
        return 0;
    const auto cached = payOffCache_.find(TypeOf(recipe));
    if(cached != payOffCache_.end())
        return cached->second;
    double result = 0;
    for(const GoodType good : recipe.outputs)
    {
        if(!ProducesWare(recipe, good))
            continue;
        // Der erste Erzeuger einer Ware, die sonst niemand herstellt, darf auch an ein kleines Vorkommen
        if(!IsMadeOrComing(good))
        {
            result = 0;
            break;
        }
        const std::optional<PlanOption> option = MakePlanOption(recipe, good, {good});
        if(!option)
            continue;
        // 1 Einheit der Quelle gibt 1 Ware (outputRatio ändert nur, wie viele je Arbeitsschritt)
        const double value = GetDemandValue({good});
        const double net = std::max(MIN_NET_SHARE * value, value - option->unitCost);
        const double units = std::ceil(GetFixedCost(TypeOf(recipe)) / net);
        result = result > 0 ? std::min(result, units) : units;
    }
    payOffCache_.emplace(TypeOf(recipe), result);
    return result;
}

const EconomyPlanner::FreeSourceInfo& EconomyPlanner::GetFreeSource(const Recipe& recipe) const
{
    const auto key = std::make_tuple(recipe.source.kind, recipe.source.index, recipe.building);
    const auto cached = freeSourceCache_.find(key);
    if(cached != freeSourceCache_.end())
        return cached->second;
    const double payOff = GetUnitsToPayOff(recipe);
    FreeSourceInfo& info = freeSourceCache_[key];
    info.payOff = payOff;
    const GameWorldBase& world = player_.GetGameWorld();
    const std::vector<std::pair<MapPoint, unsigned>> harvesters = GetHarvesters(recipe.source);
    info.harvesters = static_cast<unsigned>(harvesters.size());
    // Nur die Regionen, in denen die Quelle auf dem Land des Spielers liegt; dort jeder Knoten des Spielers mit der
    // Quelle: wie viele Sammler ihn erreichen. Ein Knoten, den keiner erreicht, reicht (1 Einheit genügt dort, wie in
    // HasUnitsForHarvester); sonst zählen die geteilten Anteile. Muss das Vorkommen die Kosten einbringen (payOff),
    // reicht eine Region mit so vielen Einheiten; sonst entscheiden nach der Zählung die Regionen nebeneinander
    // Bei Bäumen wird weitergezählt, bis es für einen ganzen Holzfäller reicht (IsForestFree: rodend oder dauerhaft)
    const unsigned enough = recipe.source.kind == SourceKind::Trees ? UNITS_PER_HARVESTER : 1u;
    const MapProfile& map = civAI_.GetMap();
    const unsigned owner = player_.GetPlayerId() + 1u;
    const auto isDone = [&]() {
        return payOff > 0 ? info.bestUnits >= std::max<double>(payOff, UNITS_PER_HARVESTER) : info.freeNodes >= enough;
    };
    std::map<unsigned, double> unitsOfRegion;
    for(unsigned idx = 0; idx < map.GetNumRegions() && !isDone(); ++idx)
    {
        if(map.GetRegionOwned(idx).GetAmount(recipe.source) == 0)
            continue;
        const MapPoint origin = map.GetRegionOrigin(idx);
        const unsigned x1 = std::min<unsigned>(origin.x + MapProfile::REGION_SIZE, world.GetWidth());
        const unsigned y1 = std::min<unsigned>(origin.y + MapProfile::REGION_SIZE, world.GetHeight());
        double regionUnits = 0;
        for(unsigned y = origin.y; y < y1 && !isDone(); ++y)
        {
            for(unsigned x = origin.x; x < x1; ++x)
            {
                const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
                if(world.GetNode(pt).owner != owner)
                    continue;
                const unsigned units = getSourceUnits(world, pt, recipe.source);
                if(units == 0)
                    continue;
                ++info.nodes;
                unsigned reachedBy = 0;
                for(const auto& [pos, reach] : harvesters)
                {
                    if(world.CalcDistance(pos, pt) <= reach)
                        ++reachedBy;
                }
                const double share = getUnitsShare(world, recipe.source, units, reachedBy);
                regionUnits += share;
                if(reachedBy == 0)
                {
                    ++info.freeNodes;
                    if(payOff <= 0 && info.freeNodes >= enough)
                        break;
                    continue;
                }
                info.sharedUnits += share;
            }
        }
        info.bestUnits = std::max(info.bestUnits, regionUnits);
        unitsOfRegion.emplace(idx, regionUnits);
    }
    info.free = info.freeNodes > 0 || info.sharedUnits >= UNITS_PER_HARVESTER;
    if(payOff <= 0 || !info.free)
        return info;
    if(!isDone())
    {
        info.bestUnits = std::max(info.bestUnits, GetBestUnitsInReach(recipe, unitsOfRegion));
    }
    info.free = info.bestUnits >= payOff;
    return info;
}

bool EconomyPlanner::ProducesWare(const Recipe& recipe, const GoodType good) const
{
    for(unsigned i = 0; i < recipe.outputs.size(); ++i)
    {
        if(recipe.outputs[i] == good && civ::isProductUnlocked(player_, recipe.outputTechs[i]))
            return true;
    }
    for(unsigned i = 0; i < recipe.byproducts.size(); ++i)
    {
        if(recipe.byproducts[i] == good && civ::isProductUnlocked(player_, recipe.byproductTechs[i]))
            return true;
    }
    return false;
}

std::vector<civ::TechIdx> EconomyPlanner::GetResearchWanted() const
{
    // L6: Für jedes vorgemerkte Gebäude (das dringendste zuerst) die Technologien, die es freischalten, bzw. deren
    // erste erforschbare Voraussetzung (CollectTechsToward)
    std::vector<std::pair<double, ResearchTarget>> needs;
    for(const auto& [target, urgency] : researchNeeds_)
        needs.emplace_back(urgency, target);
    std::stable_sort(needs.begin(), needs.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    std::vector<civ::TechIdx> result;
    for(const auto& [urgency, target] : needs)
        CollectTechsToward(target, result);
    return result;
}

void EconomyPlanner::CollectTechsToward(const ResearchTarget& target, std::vector<civ::TechIdx>& result) const
{
    // Die Technologien, die das Gebäude oder sein Produkt freischalten. Kann der Spieler eine davon jetzt erforschen,
    // kommt sie in die Liste; fehlt ihr eine Voraussetzung, deren erste, die er erforschen kann (auch über mehrere
    // Stufen). Nicht verfügbare (Addon aus, exklusiv bei einem anderen Spieler) fallen weg
    const GameWorldBase& world = player_.GetGameWorld();
    const civ::TechTree& techTree = world.GetTechTree();
    const unsigned playerId = player_.GetPlayerId();
    std::function<bool(civ::TechIdx, unsigned)> addResearchable = [&](const civ::TechIdx tech, const unsigned depth) {
        if(depth > 8)
            return false;
        switch(civ::getTechState(world, playerId, tech))
        {
            case civ::TechState::Available:
            case civ::TechState::InProgress:
                if(!helpers::contains(result, tech))
                    result.push_back(tech);
                return true;
            case civ::TechState::MissingRequirements:
            {
                bool found = false;
                for(const std::vector<civ::TechIdx>& group : techTree.get(tech).requirements)
                {
                    // Eine Gruppe ist erfüllt, wenn eine ihrer Technologien erforscht ist; sonst die erste, die geht
                    if(helpers::contains_if(
                         group, [&](const civ::TechIdx req) { return player_.GetResearch().IsResearched(req); }))
                        continue;
                    for(const civ::TechIdx req : group)
                    {
                        if(addResearchable(req, depth + 1))
                        {
                            found = true;
                            break;
                        }
                    }
                }
                return found;
            }
            case civ::TechState::Researched:
            case civ::TechState::Unavailable:
            case civ::TechState::TakenByOther: return false;
        }
        return false;
    };
    for(const civ::TechIdx tech : GetTechsFor(target))
        addResearchable(tech, 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Sackgassen erkennen und ausweichen (Konzept „Problemlösung" vom 2026-12-05, DESIGN.md „Sackgassen")

double EconomyPlanner::GetLongSourceUnits(const Recipe& recipe)
{
    // Je Arbeitsschritt nimmt der Sammler eine Einheit. Beispiel Quarry: 60 Minuten mal seine Schritte je Minute
    const auto isFinite = [&recipe]() {
        switch(recipe.source.kind)
        {
            case SourceKind::StonePiles:
            case SourceKind::Ore: return true;
            case SourceKind::MapObject:
            {
                // Gäste und nachwachsende Vorkommen füllen sich wieder
                const civ::CustomMapObject* object = civ::getActiveContent().GetMapObject(recipe.source.index);
                return object && !object->guest && object->regrowGFs == 0;
            }
            default: return false;
        }
    };
    return isFinite() ? KNOWLEDGE_SOURCE_MINUTES * PlanStepsPerBuilding(recipe) : 0.;
}

bool EconomyPlanner::HasLongSource(const Recipe& recipe) const
{
    const double needed = GetLongSourceUnits(recipe);
    if(needed <= 0)
        return true;
    // Die Platzsuche fand keinen (gilt, bis sich Land oder Forschung ändern)
    if(helpers::contains_if(failedWays_,
                            [&](const FailedWay& way) { return way.longSource && way.type == TypeOf(recipe); }))
        return false;
    const PlanType type = TypeOf(recipe);
    const auto cached = longSourceCache_.find(type);
    if(cached != longSourceCache_.end())
        return cached->second;
    // Obere Grenze ohne Platzsuche: die Anteile je Region, zusammengezählt über die Regionen, die ein Umkreis berührt
    const GameWorldBase& world = player_.GetGameWorld();
    const MapProfile& map = civAI_.GetMap();
    const std::vector<std::pair<MapPoint, unsigned>> harvesters = GetHarvesters(recipe.source);
    std::map<unsigned, double> unitsOfRegion;
    for(unsigned idx = 0; idx < map.GetNumRegions(); ++idx)
    {
        if(map.GetRegionOwned(idx).GetAmount(recipe.source) == 0)
            continue;
        const MapPoint origin = map.GetRegionOrigin(idx);
        const unsigned x1 = std::min<unsigned>(origin.x + MapProfile::REGION_SIZE, world.GetWidth());
        const unsigned y1 = std::min<unsigned>(origin.y + MapProfile::REGION_SIZE, world.GetHeight());
        double units = 0;
        for(unsigned y = origin.y; y < y1; ++y)
        {
            for(unsigned x = origin.x; x < x1; ++x)
            {
                const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
                const unsigned amount = getSourceUnits(world, pt, recipe.source);
                if(amount == 0)
                    continue;
                const auto reachedBy = std::count_if(harvesters.begin(), harvesters.end(), [&](const auto& harvester) {
                    return world.CalcDistance(harvester.first, pt) <= harvester.second;
                });
                units += getUnitsShare(world, recipe.source, amount, static_cast<unsigned>(reachedBy));
            }
        }
        unitsOfRegion.emplace(idx, units);
    }
    const bool result = GetBestUnitsInReach(recipe, unitsOfRegion) >= needed;
    longSourceCache_.emplace(type, result);
    return result;
}

double EconomyPlanner::GetBestUnitsInReach(const Recipe& recipe, const std::map<unsigned, double>& unitsOfRegion) const
{
    // Der Umkreis eines Sammlers berührt höchstens die Regionen, die so weit nebeneinander liegen
    const GameWorldBase& world = player_.GetGameWorld();
    const MapProfile& map = civAI_.GetMap();
    const int steps = static_cast<int>((recipe.reach + MapProfile::REGION_SIZE - 1u) / MapProfile::REGION_SIZE);
    double best = 0;
    for(const auto& entry : unitsOfRegion)
    {
        const Position origin(map.GetRegionOrigin(entry.first));
        std::vector<unsigned> counted;
        double sum = 0;
        for(int dy = -steps; dy <= steps; ++dy)
        {
            for(int dx = -steps; dx <= steps; ++dx)
            {
                const unsigned idx = map.GetRegionIdx(
                  world.MakeMapPoint(origin + Position(dx, dy) * static_cast<int>(MapProfile::REGION_SIZE)));
                const auto it = unitsOfRegion.find(idx);
                if(it == unitsOfRegion.end() || helpers::contains(counted, idx))
                    continue;
                counted.push_back(idx);
                sum += it->second;
            }
        }
        best = std::max(best, sum);
    }
    return best;
}

bool EconomyPlanner::HasUnitsForHarvester(const Recipe& recipe, const MapPoint pt, const double minUnits) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    // The other harvesters of the source and their reach: buildings, building sites and sites ordered by the planner
    const std::vector<std::pair<MapPoint, unsigned>> others = GetHarvesters(recipe.source);
    // The nodes with the source (nearest first) and their share: the units divided by the harvesters reaching them
    std::vector<std::pair<MapPoint, double>> nodes;
    double upperBound = 0;
    bool shared = false;
    world.CheckPointsInRadius(
      pt, recipe.reach,
      [&](const MapPoint curPt, unsigned) {
          const unsigned amount = getSourceUnits(world, curPt, recipe.source);
          if(amount == 0)
              return false;
          unsigned numOthers = 0;
          for(const auto& [pos, reach] : others)
          {
              if(pos != pt && world.CalcDistance(pos, curPt) <= reach)
                  ++numOthers;
          }
          shared |= numOthers > 0;
          nodes.emplace_back(curPt, getUnitsShare(world, recipe.source, amount, numOthers));
          upperBound += nodes.back().second;
          return false;
      },
      true);
    // No other harvester reaches them: 1 unit suffices, otherwise UNITS_PER_HARVESTER. In jedem Fall so viele, dass sie
    // die Kosten einbringen (F-122, Nutzer 2026-12-22)
    const double needed = std::max({shared ? UNITS_PER_HARVESTER : 1e-9, GetUnitsToPayOff(recipe), minUnits});
    if(upperBound < needed)
        return false;
    // Workers walk to trees, stone piles and map objects (at most 20 steps like nofFarmhand): only those count. Fish
    // and ore: no path. Paths only as long as the result is open
    if(!isDeposit(recipe.source))
        return true;
    double units = 0;
    for(const auto& [curPt, share] : nodes)
    {
        upperBound -= share;
        if(curPt == pt || world.FindHumanPath(pt, curPt, 20))
        {
            units += share;
            if(units >= needed)
                return true;
        }
        if(units + upperBound < needed)
            return false;
    }
    return false;
}

namespace {
    /// So viel mehr brauchen die Bewohner eines Hauses an diesem Ort wegen des Klimas, und so leicht sterben sie dort
    /// (T94). 0: wie an einem milden. Beispiel: Wärme doppelt so viel (1) und ohne Wärme nur die Hälfte der Bewohner
    /// (0,5): 1,5
    double getClimateHardship(const GameWorldBase& world, const BuildingType house, const MapPoint pt)
    {
        const civ::Content& content = civ::getActiveContent();
        MeasureValues values = civ::getMeasuresAt(world, pt);
        double result = 0;
        for(const unsigned idx : content.GetEstates()[content.GetDwelling(house)->estate].needs)
        {
            const civ::Need& need = content.GetNeeds()[idx];
            values[Measure::Fulfilment] = 100;
            result +=
              civ::combineEffects(need.effects, EffectKind::Consumption, values) / static_cast<double>(Curve::ONE) - 1.;
            values[Measure::Fulfilment] = 0;
            result -=
              civ::combineEffects(need.effects, EffectKind::Population, values) / static_cast<double>(Curve::ONE) - 1.;
        }
        return result;
    }
} // namespace

MapPoint EconomyPlanner::FindPlaceNear(const Order& order, const Recipe* recipe, const MapPoint anchor,
                                       const unsigned radius, const std::vector<MapPoint>& partners)
{
    const GameWorldBase& world = player_.GetGameWorld();
    const BuildingType bld = order.building;
    const bool harvester = recipe && recipe->reach > 0 && recipe->source.kind != SourceKind::None;
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    // Buildings of the same type nearby: harvesters within twice their reach (they share the source), others within 8
    const unsigned sameTypeRadius = harvester ? 2 * recipe->reach : 8u;
    std::vector<MapPoint> sameType;
    if(BuildingProperties::IsUsual(bld))
    {
        for(const nobUsual* building : buildings.GetBuildings(bld))
            sameType.push_back(building->GetPos());
    } else if(!BuildingProperties::IsHouse(bld)) // Wohnhäuser gehören ans Lager, dort holen die Bewohner ihre Waren
    {
        for(const nobBaseWarehouse* building : buildings.GetStorehouses())
            sameType.push_back(building->GetPos());
    }
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(site->GetBuildingType() == bld && !BuildingProperties::IsHouse(bld))
            sameType.push_back(site->GetPos());
    }
    // The nearest place meeting all rules, and those up to PLACE_BAND further compete by the preferences of the user
    // (15.11.): more of the source (up to 40), fewer buildings of the same type nearby, nearer to the partners. Equal:
    // the nearest to the anchor
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bld);
    const bool plantation = work && work->IsPlanter() && !order.besideRenewer;
    MapPoint best = MapPoint::Invalid();
    double bestScore = 0;
    unsigned bandEnd = std::numeric_limits<unsigned>::max();
    for(const MapPoint pt : aijh_.GetPlacesAround(bld, anchor, radius))
    {
        const unsigned distance = world.CalcDistance(pt, anchor);
        if(distance > bandEnd)
            break;
        if(!IsPlaceValid(order, recipe, pt))
            continue;
        if(bandEnd == std::numeric_limits<unsigned>::max())
            bandEnd = distance + (plantation || (work && work->capture) ? PLANTATION_PLACE_BAND : PLACE_BAND);
        double score = 0;
        if(plantation)
        {
            // Wo ihre Pflanze am meisten Ernte bringt, aber nicht zu weit weg (T9)
            const std::vector<uint8_t> growth = civ::findPlantGrowthAt(world, bld, pt, false);
            const auto plant = static_cast<unsigned>(std::max(order.Type().group, 0));
            if(plant < growth.size())
                score += PLACE_NODES_PER_HARVEST * civ::getActiveContent().GetHarvestPercent(growth[plant], false);
            score -= distance;
        }
        if(work && work->capture && recipe)
        {
            // Hof: wo seine Tierart gedeiht und wo Gras für sie wächst
            constexpr unsigned ENOUGH_PASTURES = 6;
            const civ::Breed& breed = work->capture->breeds[recipe->breed];
            score += PLACE_NODES_PER_HARVEST * civ::getBreedYield(world, bld, pt, recipe->group);
            if(work->capture->grazeRadius > 0 && !breed.care.grazes.empty())
            {
                score += PLACE_NODES_PER_PASTURE
                         * std::min(ENOUGH_PASTURES, civ::countPastures(world, pt, work->capture->grazeRadius, breed));
            }
            score -= distance;
        }
        if(harvester)
            score += std::min(40u, MapProfile::CountSourceNodes(world, pt, recipe->reach, recipe->source));
        for(const MapPoint other : sameType)
        {
            if(world.CalcDistance(pt, other) <= sameTypeRadius)
                score -= 10;
        }
        if(!partners.empty())
        {
            unsigned nearest = std::numeric_limits<unsigned>::max();
            for(const MapPoint partner : partners)
                nearest = std::min(nearest, world.CalcDistance(pt, partner));
            score -= 0.5 * nearest;
        }
        if(BuildingProperties::IsHouse(bld) && civ::usesPopulation(world))
            score -= PLACE_NODES_PER_HARDSHIP * getClimateHardship(world, bld, pt);
        if(!best.isValid() || score > bestScore)
        {
            best = pt;
            bestScore = score;
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------------------------------
// Military buildings (Schritt 3, Nutzer 2026-11-17): the planner decides when, where and which military buildings are
// built. Troops, attacks, coins and demolition stay with the old AI

void EconomyPlanner::AddTerritoryOrder(const TerritoryNeed need, const unsigned parent, const GoodType ware,
                                       const BuildingType bld, const Source& source)
{
    // One for each need: the same one is still asked for. Zielplanung: auch eins, das platziert und noch nicht fertig
    // ist (sonst käme in jedem Schritt ein weiteres Militärgebäude für denselben Bedarf)
    for(Order& order : orders_)
    {
        if(order.cause == OrderCause::Territory && order.territory == need && order.forBuilding == bld
           && (order.parent == parent || (order.state == OrderState::Placed && need != TerritoryNeed::Place))
           && (order.forWare == ware || order.state == OrderState::Placed))
        {
            order.territoryStep = numSteps_;
            return;
        }
    }
    const auto type = aijh_.GetConstruction().GetSmallestAllowedMilBuilding();
    if(!type)
        return;
    Order order;
    order.building = *type;
    order.cause = OrderCause::Territory;
    order.parent = parent;
    order.forWare = ware;
    order.forBuilding = bld;
    order.territory = need;
    order.territorySource = source;
    order.territoryStep = numSteps_;
    AddOrder(std::move(order));
}

unsigned EconomyPlanner::CountMilitarySites() const
{
    unsigned result = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(BuildingProperties::IsMilitary(bld))
            result += snapshot_.buildings[bld].numSites + aijh_.GetConstruction().GetNumPendingSites(bld);
    }
    return result;
}

unsigned EconomyPlanner::GetMaxExpansionSites(const double spareBuildings)
{
    return MAX_EXPANSION_SITES
           + std::min(MAX_GROWTH_SITES, static_cast<unsigned>(std::max(0., spareBuildings) / SPARE_PER_GROWTH_SITE));
}

double EconomyPlanner::GetSoldierGrowth(const double spareBuildings)
{
    // Unter SPARE_FOR_SOLDIERS bleibt das Ziel, wie es ist: Kleine Mengen verbraucht schon die Ausdehnung
    if(spareBuildings < SPARE_FOR_SOLDIERS)
        return 1;
    return std::min(MAX_SOLDIER_GROWTH, 1. + spareBuildings / SPARE_PER_SOLDIER_GOAL);
}

void EconomyPlanner::AddExpandingTerritoryOrder()
{
    if(helpers::contains_if(orders_, [](const Order& order) {
           return order.cause == OrderCause::Territory && order.territory == TerritoryNeed::Expansion
                  && order.state != OrderState::Placed;
       }))
        return;
    // Zielplanung: höchstens MAX_EXPANSION_SITES Militärbaustellen gleichzeitig (eine mehr, wenn militärische
    // Wissenspunkte fehlen). Sonst nähme die Ausdehnung das ganze Baumaterial
    const unsigned militarySites = CountMilitarySites();
    // Ist Baumaterial übrig (F-125, Nutzer 2026-12-22), wächst die KI schneller: mehr Baustellen gleichzeitig
    const unsigned maxSites =
      GetMaxExpansionSites(spareMilitaryBuildings_) + (missingKnowledge_[civ::KnowledgeType::Military] > 0 ? 1u : 0u);
    if(militarySites >= maxSites)
        return;
    const auto type = aijh_.GetConstruction().GetSmallestAllowedMilBuilding();
    if(!type)
        return;
    Order order;
    order.building = *type;
    order.cause = OrderCause::Territory;
    order.territory = TerritoryNeed::Expansion;
    order.territoryStep = numSteps_;
    // The ware the best region is for (expanding orders are sorted by its forecast)
    GoodType ware = GoodType::Nothing;
    if(ChooseTargetRegion(order, &ware) < 0)
        return;
    order.forWare = ware;
    AddOrder(std::move(order));
}

bool EconomyPlanner::IsTerritoryNeeded(const Order& order) const
{
    switch(order.territory)
    {
        case TerritoryNeed::Place:
            // For an order without a place: while it waits for one. For a way without a place: while it failed
            if(order.parent != 0)
            {
                const Order* parent = Find(order.parent);
                return parent && parent->state == OrderState::Blocked
                       && parent->retry.kind == RetryCondition::Kind::NoPlace;
            }
            return helpers::contains_if(failedWays_, [&](const FailedWay& way) {
                return way.ware == order.forWare && way.type.building == order.forBuilding;
            });
        case TerritoryNeed::Source:
        {
            // Asked for in the last step and the source is still not in the territory, oder ein weiterer Sammler bekäme
            // im Gebiet nichts davon (L2)
            if(order.territoryStep + 1 < numSteps_)
                return false;
            if(civAI_.GetMap().GetTotalOwned().GetAmount(order.territorySource) == 0)
                return true;
            return helpers::contains_if(civAI_.GetGraph().GetPlanRecipes(), [&](const Recipe& recipe) {
                return recipe.building == order.forBuilding && UsesFreeSource(recipe)
                       && sameSource(recipe.source, order.territorySource) && !GetFreeSource(recipe).free;
            });
        }
        case TerritoryNeed::Expansion: return true;
        case TerritoryNeed::None: break;
    }
    return false;
}

std::vector<EconomyPlanner::ScarceSource> EconomyPlanner::GetScarceSources() const
{
    // Low forecast = high scarcity (Nutzer): 0 from MIN_STOCK on, 1 at 0, more below
    const auto scarcity = [this](const GoodType good) {
        return std::max(0., static_cast<double>(MIN_STOCK) - GetWareStatus(good).forecast) / MIN_STOCK;
    };
    std::vector<ScarceSource> result;
    for(const Recipe& recipe : civAI_.GetGraph().GetRecipes())
    {
        if(!managed_[recipe.building] || recipe.source.kind == SourceKind::None
           || !player_.IsBuildingEnabled(recipe.building))
            continue;
        for(const GoodType good : recipe.outputs)
        {
            if(!hasUse_[good])
                continue;
            const double value = scarcity(good);
            const auto it = std::find_if(result.begin(), result.end(), [&](const ScarceSource& entry) {
                return sameSource(entry.source, recipe.source);
            });
            if(it == result.end())
                result.push_back({recipe.source, good, value});
            else if(value > it->scarcity)
            {
                it->scarcity = value;
                it->ware = good;
            }
        }
    }
    // Zielplanung: Eine Quelle, die die Zielwirtschaft braucht und die nur außerhalb liegt (z. B. wilde Pflanzen, mit
    // denen eine Plantage anfängt), ist sehr knapp: Die Ausdehnung zieht dorthin
    constexpr double neededOutside = 3.;
    for(const auto& [source, ware] : outsideSources_)
    {
        const auto it = std::find_if(result.begin(), result.end(),
                                     [&](const ScarceSource& entry) { return sameSource(entry.source, source); });
        if(it == result.end())
            result.push_back({source, ware, neededOutside});
        else
        {
            it->scarcity = std::max(it->scarcity, neededOutside);
            it->ware = ware;
        }
    }
    return result;
}

int EconomyPlanner::ChooseTargetRegion(const Order& order, GoodType* ware) const
{
    std::vector<GoodType> wares;
    const std::vector<unsigned> regions = RankTargetRegions(order, &wares);
    if(regions.empty())
        return -1;
    if(ware)
        *ware = wares.front();
    return static_cast<int>(regions.front());
}

std::vector<unsigned> EconomyPlanner::RankTargetRegions(const Order& order, std::vector<GoodType>* wares) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const MapProfile& map = civAI_.GetMap();
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    // What the region is for: the source of the need (land to build on without one), or all sources by their scarcity
    std::vector<ScarceSource> sources;
    bool land = false;
    if(order.territory == TerritoryNeed::Expansion)
        sources = GetScarceSources();
    else if(order.territorySource.kind != SourceKind::None)
        sources.push_back({order.territorySource, order.forWare, 1.});
    else
        land = true;
    // Zielplanung: Eine Quelle, die die Zielwirtschaft braucht, wird auch weiter weg gesucht
    const bool farSource = order.territory == TerritoryNeed::Source
                           || (order.territory == TerritoryNeed::Expansion && !outsideSources_.empty());
    const unsigned maxDistance = farSource ? MAX_SOURCE_DISTANCE : MAX_TERRITORY_DISTANCE;
    // Own buildings the territory grows from
    std::vector<MapPoint> own;
    for(const nobMilitary* military : buildings.GetMilitaryBuildings())
        own.push_back(military->GetPos());
    for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
        own.push_back(warehouse->GetPos());
    if(own.empty())
        return {};
    // Candidate regions: center near an own building, not owned by another player, something outside the territory
    struct Candidate
    {
        unsigned idx, distance, danger, land;
        std::vector<unsigned> amounts;
    };
    std::vector<Candidate> candidates;
    std::vector<unsigned> maxAmount(sources.size(), 0u);
    unsigned maxLand = 0;
    const unsigned playerId = player_.GetPlayerId();
    for(unsigned idx = 0; idx < map.GetNumRegions(); ++idx)
    {
        const MapPoint center = map.GetRegionCenter(idx);
        const unsigned owner = world.GetNode(center).owner;
        if(owner != 0 && owner != playerId + 1u)
            continue;
        unsigned distance = std::numeric_limits<unsigned>::max();
        for(const MapPoint pos : own)
            distance = std::min(distance, world.CalcDistance(center, pos));
        if(distance > maxDistance)
            continue;
        const ResourceProfile& region = map.GetRegion(idx);
        const ResourceProfile& owned = map.GetRegionOwned(idx);
        Candidate candidate{idx, distance, 0u, region.land > owned.land ? region.land - owned.land : 0u, {}};
        bool any = candidate.land > 0;
        for(unsigned i = 0; i < sources.size(); ++i)
        {
            const unsigned all = region.GetAmount(sources[i].source);
            const unsigned inside = owned.GetAmount(sources[i].source);
            candidate.amounts.push_back(all > inside ? all - inside : 0u);
            maxAmount[i] = std::max(maxAmount[i], candidate.amounts.back());
            any |= candidate.amounts.back() > 0;
        }
        if(!land && order.territory != TerritoryNeed::Expansion
           && std::all_of(candidate.amounts.begin(), candidate.amounts.end(), [](const unsigned a) { return a == 0; }))
            continue;
        if(!any)
            continue;
        // Weiter als MAX_TERRITORY_DISTANCE nur für eine gebrauchte Quelle außerhalb, nicht für Land allein
        if(distance > MAX_TERRITORY_DISTANCE)
        {
            bool needed = false;
            for(unsigned i = 0; i < sources.size(); ++i)
            {
                needed |= candidate.amounts[i] > 0
                          && (order.territory == TerritoryNeed::Source
                              || helpers::contains_if(outsideSources_, [&](const auto& entry) {
                                     return sameSource(entry.first, sources[i].source);
                                 }));
            }
            if(!needed)
                continue;
        }
        // Danger: enemy military buildings near the region
        for(const nobBaseMilitary* military : world.LookForMilitaryBuildings(center, 2))
        {
            if(military->GetPlayer() != playerId && !player_.IsAlly(military->GetPlayer())
               && world.CalcDistance(center, military->GetPos()) <= MAX_TERRITORY_DISTANCE)
                ++candidate.danger;
        }
        maxLand = std::max(maxLand, candidate.land);
        candidates.push_back(std::move(candidate));
    }
    // Value = scarcity × amount (each normalized to the largest amount) − distance − danger. Land counts with 1 for a
    // building without a place and a quarter for expanding (more land is always of some use)
    std::vector<std::tuple<double, unsigned, GoodType>> ranked;
    for(const Candidate& candidate : candidates)
    {
        double value = 0, strongest = 0;
        GoodType strongestWare = GoodType::Nothing;
        for(unsigned i = 0; i < sources.size(); ++i)
        {
            if(maxAmount[i] == 0)
                continue;
            const double part = sources[i].scarcity * candidate.amounts[i] / maxAmount[i];
            value += part;
            if(part > strongest)
            {
                strongest = part;
                strongestWare = sources[i].ware;
            }
        }
        if(maxLand > 0)
            value += (land ? 1. : 0.25) * candidate.land / maxLand;
        value -= 0.5 * candidate.distance / MAX_TERRITORY_DISTANCE;
        value -= 1. * candidate.danger;
        ranked.emplace_back(value, candidate.idx,
                            order.territory == TerritoryNeed::Expansion ? strongestWare : order.forWare);
    }
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const auto& lhs, const auto& rhs) { return std::get<0>(lhs) > std::get<0>(rhs); });
    std::vector<unsigned> result;
    for(const auto& [value, idx, ware] : ranked)
    {
        result.push_back(idx);
        if(wares)
            wares->push_back(ware);
    }
    return result;
}

MapPoint EconomyPlanner::SearchMilitaryPlace(Order& order, bool& searchedAll)
{
    // The best regions in turn (at most a few per step): reachable over land from the territory, a place for the type
    // the old AI chooses there (or the smallest one) at the border nearest to the region
    constexpr unsigned MAX_REGIONS_PER_SEARCH = 4;
    searchedAll = true;
    if(noMilitaryPlace_ && !IsRetryMet(*noMilitaryPlace_, order))
        return MapPoint::Invalid();
    noMilitaryPlace_.reset();
    const GameWorldBase& world = player_.GetGameWorld();
    const std::vector<unsigned> regions = RankTargetRegions(order, nullptr);
    AIJH::AIConstruction& construction = aijh_.GetConstruction();
    // Schneller wachsen (F-125): Eine zusätzliche Militärbaustelle kommt nur abseits der anderen. Direkt daneben
    // brächte sie fast dasselbe Land und nähme den nächsten den Platz an der Grenze
    std::vector<MapPoint> otherSites;
    if(order.territory == TerritoryNeed::Expansion && CountMilitarySites() >= MAX_EXPANSION_SITES)
    {
        for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            if(BuildingProperties::IsMilitary(site->GetBuildingType()))
                otherSites.push_back(site->GetPos());
        }
        for(const Order& other : orders_)
        {
            if(other.state == OrderState::Placed && other.placedAt.isValid()
               && BuildingProperties::IsMilitary(other.building))
                otherSites.push_back(other.placedAt);
        }
    }
    const auto isNearOtherSite = [&](const MapPoint pt) {
        return helpers::contains_if(
          otherSites, [&](const MapPoint other) { return world.CalcDistance(pt, other) < GROWTH_SITE_DISTANCE; });
    };
    // Bedingungen des Planers an den Platz. Erfüllt der beste sie nicht, kommt der nächstbeste dran (F-124: vorher war
    // damit die ganze Umgebung erledigt)
    const auto isAllowed = [&](const MapPoint pt) {
        if(IsNoRoadPlace(pt) || isNearOtherSite(pt) || IsKnownUnconnected(pt))
            return false;
        if(!IsTooFarForPorters(pt, order.building))
            return true;
        // Der erste zählt: Die besten Gebiete kommen zuerst
        if(!rejectedFar_.isValid())
            rejectedFar_ = pt;
        return false;
    };
    rejectedFar_ = MapPoint::Invalid();
    unsigned tried = 0;
    for(const unsigned region : regions)
    {
        if(tried++ >= MAX_REGIONS_PER_SEARCH)
            break;
        const MapPoint target = civAI_.GetMap().GetRegionCenter(region);
        // Das eigene Gebiet nächst der Region: bis zu MAX_ANCHORS Ankerpunkte, je mindestens ANCHOR_SPACING
        // auseinander, der nächste zuerst. Am nächsten Punkt ist oft kein Bauplatz (Berg, Wasser, ein anderes
        // Militärgebäude in 4 Feldern), ein paar Felder daneben schon
        constexpr unsigned MAX_ANCHORS = 5;
        constexpr unsigned ANCHOR_SPACING = 5;
        std::vector<std::pair<unsigned, MapPoint>> owned;
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(target, MAX_SOURCE_DISTANCE + 2))
        {
            if(world.GetNode(pt).owner == player_.GetPlayerId() + 1u)
                owned.emplace_back(world.CalcDistance(pt, target), pt);
        }
        if(owned.empty())
            continue;
        std::stable_sort(owned.begin(), owned.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
        const MapPoint anchor = owned.front().second;
        const unsigned anchorDistance = owned.front().first;
        if(isNearOtherSite(anchor))
        {
            // Zählt nicht als Versuch: Die nächste Region liegt vielleicht weit genug weg
            --tried;
            continue;
        }
        // Reachable over land (not across water): a way to the region center or a node beside it
        bool reachable = anchorDistance == 0;
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(target, 1))
        {
            if(reachable)
                break;
            reachable = anchor == pt || world.FindHumanPath(anchor, pt, 3 * MAX_SOURCE_DISTANCE).has_value();
        }
        if(!reachable)
            continue;
        std::vector<MapPoint> anchors;
        for(const auto& entry : owned)
        {
            if(anchors.size() >= MAX_ANCHORS || entry.first > anchorDistance + 2 * ANCHOR_SPACING)
                break;
            if(std::none_of(anchors.begin(), anchors.end(), [&](const MapPoint other) {
                   return world.CalcDistance(other, entry.second) < ANCHOR_SPACING;
               }))
                anchors.push_back(entry.second);
        }
        for(const MapPoint start : anchors)
        {
            aijh_.UpdateNodesAround(start, SEARCH_RADIUS);
            std::vector<BuildingType> types;
            if(const auto chosen = construction.ChooseMilitaryBuilding(start))
                types.push_back(*chosen);
            if(!helpers::contains(types, order.building))
                types.push_back(order.building);
            for(const BuildingType type : types)
            {
                if(type != order.building && !HasMaterial(type))
                    continue;
                constexpr unsigned MAX_CONNECT_TRIES = 3;
                for(unsigned i = 0; i < MAX_CONNECT_TRIES; ++i)
                {
                    const MapPoint pos = aijh_.FindMilitaryPosition(type, start, isAllowed);
                    if(!pos.isValid())
                        break;
                    if(!CanConnect(pos))
                        continue;
                    order.building = type;
                    order.near = target;
                    return pos;
                }
            }
        }
    }
    const MapPoint result = SearchAllMilitaryPlaces(order, regions, isAllowed, searchedAll);
    if(!result.isValid() && searchedAll)
        OnOnlyFarPlace();
    // Gab es nur abseits der anderen Militärbaustellen keinen Platz, gilt das nicht für die übrigen Aufträge
    if(!otherSites.empty())
        noMilitaryPlace_.reset();
    return result;
}

bool EconomyPlanner::IsKnownUnconnected(const MapPoint pt) const
{
    const auto it = unconnectedPlaces_.find(pt);
    return it != unconnectedPlaces_.end() && it->second > currentGF_;
}

bool EconomyPlanner::CanConnect(const MapPoint pt)
{
    if(aijh_.GetConstruction().CanConnectBuilding(pt))
        return true;
    // Beim nächsten Mal kommt ein anderer Platz dran. Straßen und Bäume ändern sich, deshalb nicht für immer
    constexpr unsigned UNCONNECTED_GFS = 6000;
    unconnectedPlaces_[pt] = currentGF_ + UNCONNECTED_GFS;
    return false;
}

std::vector<uint16_t> EconomyPlanner::GetDistancesToFreeLand(const unsigned maxDistance,
                                                             std::vector<MapPoint>* const border) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const uint8_t owner = player_.GetPlayerId() + 1u;
    std::vector<uint16_t> result(prodOfComponents(world.GetSize()), 0u);
    std::vector<MapPoint> ring;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        if(world.GetNode(pt).owner != owner)
            continue;
        const auto neighbours = world.GetNeighbours(pt);
        if(std::any_of(neighbours.begin(), neighbours.end(),
                       [&](const MapPoint nb) { return world.GetNode(nb).owner == 0; }))
        {
            result[world.GetIdx(pt)] = 1;
            ring.push_back(pt);
        }
    }
    if(border)
        *border = ring;
    for(unsigned distance = 2; distance <= maxDistance && !ring.empty(); ++distance)
    {
        std::vector<MapPoint> next;
        for(const MapPoint pt : ring)
        {
            for(const MapPoint nb : world.GetNeighbours(pt))
            {
                uint16_t& value = result[world.GetIdx(nb)];
                if(value != 0 || world.GetNode(nb).owner != owner)
                    continue;
                value = static_cast<uint16_t>(distance);
                next.push_back(nb);
            }
        }
        ring = std::move(next);
    }
    return result;
}

MapPoint EconomyPlanner::SearchAllMilitaryPlaces(Order& order, const std::vector<unsigned>& regions,
                                                 const std::function<bool(MapPoint)>& condition, bool& searchedAll)
{
    // „Kein Bauplatz an der Grenze“ heißt damit: Im ganzen Land gibt es keinen erlaubten Platz, der neues Land bringt
    // und sich anschließen lässt. Vorher endete die Suche nach den 4 besten Regionen, und weil sich ohne neues Land an
    // der Rangfolge nichts ändert, waren es immer dieselben (F-124: 6 von 32 KI blieben so für immer stehen)
    for(auto it = unconnectedPlaces_.begin(); it != unconnectedPlaces_.end();)
        it = it->second <= currentGF_ ? unconnectedPlaces_.erase(it) : std::next(it);
    // Höchstens so viele Plätze je Suche auf Straßenanschluss prüfen, der Rest folgt im nächsten Schritt
    constexpr unsigned MAX_CONNECT_CHECKS = 20;
    const GameWorldBase& world = player_.GetGameWorld();
    const AIInterface& aii = aijh_.GetInterface();
    const AIJH::AIConstruction& construction = aijh_.GetConstruction();
    const MapProfile& map = civAI_.GetMap();

    std::vector<BuildingType> types;
    unsigned maxRadius = 0;
    for(const BuildingType type : BuildingProperties::GetMilitaryBuildings())
    {
        if(type != order.building && (!aii.CanBuildBuildingtype(type) || !HasMaterial(type)))
            continue;
        types.push_back(type);
        maxRadius = std::max(maxRadius, civ::getActiveContent().GetMilitaryValues(type).radius);
    }
    std::stable_sort(types.begin(), types.end(), [](const BuildingType lhs, const BuildingType rhs) {
        return civ::getActiveContent().GetMilitaryValues(lhs).radius
               < civ::getActiveContent().GetMilitaryValues(rhs).radius;
    });

    std::vector<MapPoint> border;
    const std::vector<uint16_t> toFreeLand = GetDistancesToFreeLand(maxRadius, &border);

    // Alle Plätze, auf denen das Spiel ein Militärgebäude erlaubt
    const std::vector<MapPoint> pendingSites = construction.GetPendingSitePositions();
    std::vector<MapPoint> places;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        if(toFreeLand[world.GetIdx(pt)] == 0 || !canUseBq(aii.GetBuildingQuality(pt), BuildingQuality::Hut)
           || world.IsMilitaryBuildingNearNode(pt, player_.GetPlayerId()) || world.IsInsideComputerBarrier(pt)
           || aijh_.GetAINode(pt).farmed || aii.isHarborPosClose(pt, 2, true)
           || helpers::contains_if(pendingSites, [&](const MapPoint site) { return world.CalcDistance(site, pt) <= 4; })
           || !condition(pt))
            continue;
        places.push_back(pt);
    }

    struct Candidate
    {
        MapPoint pos;
        /// Neue Knoten Land, zu Fuß erreichbar
        unsigned newLand;
        /// Regionen, in denen sie liegen
        std::vector<unsigned> regions;
    };
    unsigned connectChecks = 0;
    std::vector<unsigned> visited(prodOfComponents(world.GetSize()), 0u);
    unsigned visit = 0;
    const PathConditionHuman walkable(world);
    bool placesLeft = false;
    for(const BuildingType type : types)
    {
        const unsigned radius = civ::getActiveContent().GetMilitaryValues(type).radius;
        std::vector<Candidate> candidates;
        for(const MapPoint pt : places)
        {
            if(toFreeLand[world.GetIdx(pt)] > radius || !canUseBq(aii.GetBuildingQuality(pt), BUILDING_SIZE[type]))
                continue;
            Candidate candidate{pt, 0u, {}};
            ++visit;
            visited[world.GetIdx(pt)] = visit;
            std::vector<MapPoint> todo{pt};
            while(!todo.empty())
            {
                const MapPoint cur = todo.back();
                todo.pop_back();
                for(const auto dir : helpers::EnumRange<Direction>{})
                {
                    const MapPoint nb = world.GetNeighbour(cur, dir);
                    unsigned& lastVisit = visited[world.GetIdx(nb)];
                    if(lastVisit == visit || world.CalcDistance(nb, pt) > radius || !walkable.IsEdgeOk(cur, dir)
                       || !walkable.IsNodeOk(nb))
                        continue;
                    lastVisit = visit;
                    todo.push_back(nb);
                    if(world.GetNode(nb).owner != 0)
                        continue;
                    ++candidate.newLand;
                    const unsigned region = map.GetRegionIdx(nb);
                    if(!helpers::contains(candidate.regions, region))
                        candidate.regions.push_back(region);
                }
            }
            if(candidate.newLand >= MIN_NEW_LAND)
                candidates.push_back(std::move(candidate));
        }
        // Der Platz mit Anschluss an das Straßennetz, sonst der nächste. false: Grenze der Prüfungen erreicht
        const auto useCandidate = [&](const std::vector<Candidate>::iterator it, MapPoint& result) {
            if(connectChecks++ >= MAX_CONNECT_CHECKS)
                return false;
            if(CanConnect(it->pos))
                result = it->pos;
            else
                candidates.erase(it);
            return true;
        };
        // Die Regionen in ihrer Rangfolge: der Platz, der ihr am nächsten liegt, unter denen, die dort Land bringen
        // oder das Gebiet näher an sie heranbringen
        for(const unsigned region : regions)
        {
            const MapPoint center = map.GetRegionCenter(region);
            unsigned borderDistance = std::numeric_limits<unsigned>::max();
            for(const MapPoint pt : border)
                borderDistance = std::min(borderDistance, world.CalcDistance(pt, center));
            while(true)
            {
                auto best = candidates.end();
                std::pair<unsigned, unsigned> bestValue;
                for(auto it = candidates.begin(); it != candidates.end(); ++it)
                {
                    const unsigned distance = world.CalcDistance(it->pos, center);
                    if(!helpers::contains(it->regions, region) && distance >= borderDistance + radius)
                        continue;
                    // Bei gleichem Abstand der Platz mit mehr neuem Land
                    const std::pair<unsigned, unsigned> value{distance,
                                                              std::numeric_limits<unsigned>::max() - it->newLand};
                    if(best == candidates.end() || value < bestValue)
                    {
                        best = it;
                        bestValue = value;
                    }
                }
                if(best == candidates.end())
                    break;
                MapPoint result = MapPoint::Invalid();
                if(!useCandidate(best, result))
                {
                    searchedAll = false;
                    return MapPoint::Invalid();
                }
                if(result.isValid())
                {
                    order.building = type;
                    order.near = center;
                    return result;
                }
            }
        }
        // Keine Region passt (z. B. nur Gebirge hinter der Grenze): der Platz mit dem meisten neuen Land. Nicht, wenn
        // das Gebäude eine bestimmte Quelle holen soll
        while(order.territorySource.kind == SourceKind::None && !candidates.empty())
        {
            const auto best =
              std::max_element(candidates.begin(), candidates.end(),
                               [](const Candidate& lhs, const Candidate& rhs) { return lhs.newLand < rhs.newLand; });
            MapPoint result = MapPoint::Invalid();
            if(!useCandidate(best, result))
            {
                searchedAll = false;
                return MapPoint::Invalid();
            }
            if(result.isValid())
            {
                order.building = type;
                order.near = result;
                return result;
            }
        }
        placesLeft |= !candidates.empty();
    }
    if(!placesLeft)
        noMilitaryPlace_ = RetryCondition{RetryCondition::Kind::NoPlace, GetSituation(), currentGF_};
    return MapPoint::Invalid();
}

// ---------------------------------------------------------------------------------------------------------------------
// Roden (F-205, Nutzer 2026-12-25): Jeder Wald im eigenen Land wird gefällt. Er versperrt Bauplätze und die Grenze, und
// sein Holz ist das schnellste Baumaterial. Bis 2026-12-15 war das ein eigener Auftrag, die Zielplanung baute danach
// nur noch Holzfäller, wenn Holz fehlte

unsigned EconomyPlanner::GetClearingForesterDistance()
{
    return nofFarmhand::GetWorkRadius(BuildingType::Woodcutter) + nofFarmhand::GetWorkRadius(BuildingType::Forester);
}

std::vector<MapPoint> EconomyPlanner::GetClearingPositions() const
{
    std::vector<MapPoint> result;
    if(civ::getActiveContent().GetLuaWork(BuildingType::Woodcutter))
        return result;
    for(const auto& harvester : GetHarvesters(Source{SourceKind::Trees, 0}))
    {
        if(IsClearingWoodcutter(harvester.first))
            result.push_back(harvester.first);
    }
    return result;
}

std::vector<MapPoint> EconomyPlanner::GetForesterPositions() const
{
    std::vector<MapPoint> result;
    if(civ::getActiveContent().GetLuaWork(BuildingType::Forester))
        return result;
    const BuildingRegister& buildings = player_.GetBuildingRegister();
    for(const nobUsual* forester : buildings.GetBuildings(BuildingType::Forester))
        result.push_back(forester->GetPos());
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(site->GetBuildingType() == BuildingType::Forester)
            result.push_back(site->GetPos());
    }
    for(const auto& [pos, placement] : placements_)
    {
        if(placement.building == BuildingType::Forester && !player_.GetGameWorld().GetSpecObj<noBaseBuilding>(pos))
            result.push_back(pos);
    }
    return result;
}

bool EconomyPlanner::IsNearAny(const std::vector<MapPoint>& positions, const MapPoint pt, const unsigned distance) const
{
    return helpers::contains_if(
      positions, [&](const MapPoint other) { return player_.GetGameWorld().CalcDistance(pt, other) <= distance; });
}

bool EconomyPlanner::HasSaplings() const
{
    const std::vector<InputSlot>& inputs = BLD_WORK_DESC[BuildingType::Forester].inputs;
    // Wie im Original: Er pflanzt ohne Eingänge
    if(inputs.empty())
        return true;
    unsigned saplings = 0;
    for(const InputSlot& slot : inputs)
    {
        for(const GoodType good : slot.wares)
            saplings += snapshot_.inWarehouses[good];
    }
    if(saplings >= MIN_SAPLINGS)
        return true;
    return helpers::contains_if(GetHarvesters(Source{SourceKind::Trees, 0}), [this](const auto& harvester) {
        return CountTrees(player_, harvester.first, harvester.second) > 0;
    });
}

void EconomyPlanner::AddClearingOrder()
{
    const BuildingType bld = BuildingType::Woodcutter;
    // Nur in der Arbeitsweise des Originals fällt er Bäume
    if(civ::getActiveContent().GetLuaWork(bld) || !managed_[bld] || !player_.IsBuildingEnabled(bld))
        return;
    // Einer nach dem anderen: Der nächste kommt, sobald dieser platziert ist, also im nächsten Schritt
    if(helpers::contains_if(orders_, [](const Order& order) {
           return order.cause == OrderCause::Clearing && order.state != OrderState::Placed;
       }))
        return;
    if(noClearingPlaceGF_ && currentGF_ < *noClearingPlaceGF_ + CLEARING_RETRY_GFS)
        return;
    noClearingPlaceGF_.reset();
    Order order;
    order.building = bld;
    order.cause = OrderCause::Clearing;
    if(IsCauseValid(order))
        AddOrder(std::move(order));
}

std::vector<MapPoint> EconomyPlanner::GetMilitaryPlacesUnderTrees() const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const unsigned player = player_.GetPlayerId();
    std::vector<MapPoint> result;
    const auto type = aijh_.GetConstruction().GetSmallestAllowedMilBuilding();
    if(!type)
        return result;
    const unsigned radius = civ::getActiveContent().GetMilitaryValues(*type).radius;
    const std::vector<uint16_t> toFreeLand = GetDistancesToFreeLand(radius);
    const BQCalculator calcBQ(world, true);
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        const unsigned distance = toFreeLand[world.GetIdx(pt)];
        if(distance == 0 || distance > radius || canUseBq(world.GetBQ(pt, player), BuildingQuality::Hut)
           || world.IsOnRoad(pt) || world.IsMilitaryBuildingNearNode(pt, player))
            continue;
        const BuildingQuality bq = calcBQ(pt, [&world](const MapPoint other) { return world.IsOnRoad(other); });
        if(!canUseBq(world.AdjustBQ(pt, player, bq), BuildingQuality::Hut))
            continue;
        unsigned newLand = 0;
        for(const MapPoint other : world.GetPointsInRadius(pt, radius))
        {
            if(world.GetNode(other).owner == 0
               && world.IsOfTerrain(other, [](const TerrainDesc& desc) { return desc.Is(ETerrain::Walkable); }))
                ++newLand;
        }
        if(newLand >= MIN_NEW_LAND)
            result.push_back(pt);
    }
    return result;
}

MapPoint EconomyPlanner::SearchClearingPlace(bool& searchedAll)
{
    searchedAll = true;
    const GameWorldBase& world = player_.GetGameWorld();
    const AIInterface& aii = aijh_.GetInterface();
    const unsigned reach = nofFarmhand::GetWorkRadius(BuildingType::Woodcutter);
    for(auto it = noTreesOnFoot_.begin(); it != noTreesOnFoot_.end();)
        it = it->second <= currentGF_ ? noTreesOnFoot_.erase(it) : std::next(it);
    // Bäume, die schon ein Holzfäller erreicht, zählen nicht
    std::vector<bool> reached(prodOfComponents(world.GetSize()), false);
    const std::vector<std::pair<MapPoint, unsigned>> woodcutters = GetHarvesters(Source{SourceKind::Trees, 0});
    for(const auto& [pos, radius] : woodcutters)
    {
        for(const MapPoint pt : world.GetPointsInRadiusWithCenter(pos, radius))
            reached[world.GetIdx(pt)] = true;
    }
    // Nicht in den Umkreis eines Försters. Auch nicht neben einen dauerhaften Holzfäller, der einen braucht: Er bekäme
    // keinen, solange hier gerodet wird
    std::vector<MapPoint> keepAway = GetForesterPositions();
    for(const auto& harvester : woodcutters)
    {
        const MapPoint pos = harvester.first;
        if(!IsClearingWoodcutter(pos) && CountTrees(player_, pos, reach) < WOOD_LOW_TREES)
            keepAway.push_back(pos);
    }
    const std::vector<MapPoint> militaryPlaces =
      noMilitaryPlace_ ? GetMilitaryPlacesUnderTrees() : std::vector<MapPoint>{};

    struct Candidate
    {
        MapPoint pos;
        unsigned trees;
        /// Militärplätze, deren Bäume er erreicht, und der Abstand zum nächsten
        unsigned freed = 0, toMilitaryPlace = 0;
    };
    std::vector<Candidate> candidates;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        if(!aii.IsOwnTerritory(pt) || !canUseBq(aii.GetBuildingQuality(pt), BuildingQuality::Hut)
           || aijh_.GetAINode(pt).farmed || aijh_.GetAINode(pt).siteOrdered || aii.isHarborPosClose(pt, 2, true))
            continue;
        Candidate candidate{pt, 0u};
        for(const MapPoint other : world.GetPointsInRadius(pt, reach))
        {
            if(!reached[world.GetIdx(other)] && isTreeForWoodcutter(world.GetNO(other)))
                ++candidate.trees;
        }
        if(candidate.trees < CLEARING_MIN_TREES || IsNearAny(keepAway, pt, GetClearingForesterDistance())
           || IsKnownUnconnected(pt) || IsNoRoadPlace(pt) || IsTooFarForPorters(pt, BuildingType::Woodcutter)
           || IsFieldPlace(pt) || noTreesOnFoot_.find(pt) != noTreesOnFoot_.end())
            continue;
        candidate.toMilitaryPlace = std::numeric_limits<unsigned>::max();
        for(const MapPoint place : militaryPlaces)
        {
            const unsigned distance = world.CalcDistance(pt, place);
            candidate.toMilitaryPlace = std::min(candidate.toMilitaryPlace, distance);
            if(distance <= reach)
                ++candidate.freed;
        }
        candidates.push_back(candidate);
    }
    // Versperrt der Wald die Grenze: zuerst, wer die meisten Militärplätze freimacht. Erreicht keiner einen (der Wald
    // ist dicht, darin ist kein Bauplatz), der nächste: Die Holzfäller arbeiten sich vom Rand vor. Sonst die meisten
    // Bäume
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& lhs, const Candidate& rhs) {
        if(lhs.freed != rhs.freed)
            return lhs.freed > rhs.freed;
        if(lhs.freed == 0 && lhs.toMilitaryPlace != rhs.toMilitaryPlace)
            return lhs.toMilitaryPlace < rhs.toMilitaryPlace;
        return lhs.trees > rhs.trees;
    });
    // Höchstens so viele Plätze je Suche auf Straßenanschluss und Fußwege prüfen, der Rest folgt im nächsten Schritt
    constexpr unsigned MAX_CONNECT_CHECKS = 5;
    constexpr unsigned NO_TREES_ON_FOOT_GFS = 6000;
    unsigned checks = 0;
    for(const Candidate& candidate : candidates)
    {
        if(checks++ >= MAX_CONNECT_CHECKS)
        {
            searchedAll = false;
            return MapPoint::Invalid();
        }
        // Er geht zu Fuß zu den Bäumen, höchstens 20 Schritte (nofFarmhand). Jenseits von Wasser erreicht er sie nicht
        unsigned trees = 0;
        for(const MapPoint pt : world.GetPointsInRadius(candidate.pos, reach))
        {
            if(!reached[world.GetIdx(pt)] && isTreeForWoodcutter(world.GetNO(pt))
               && world.FindHumanPath(candidate.pos, pt, 20) && ++trees >= CLEARING_MIN_TREES)
                break;
        }
        if(trees < CLEARING_MIN_TREES)
        {
            // Beim nächsten Mal kommt ein anderer Platz dran, sonst prüfte jede Suche dieselben
            noTreesOnFoot_[candidate.pos] = currentGF_ + NO_TREES_ON_FOOT_GFS;
            continue;
        }
        if(CanConnect(candidate.pos))
            return candidate.pos;
    }
    return MapPoint::Invalid();
}

// ---------------------------------------------------------------------------------------------------------------------
// Tools: only orders

// ---------------------------------------------------------------------------------------------------------------------

unsigned EconomyPlanner::CountStonePiles(const GamePlayer& player, const MapPoint pt, const unsigned radius)
{
    return MapProfile::CountSourceNodes(player.GetGameWorld(), pt, radius, Source{SourceKind::StonePiles, 0});
}

unsigned EconomyPlanner::CountTrees(const GamePlayer& player, const MapPoint pt, const unsigned radius)
{
    return MapProfile::CountSourceNodes(player.GetGameWorld(), pt, radius, Source{SourceKind::Trees, 0});
}

void EconomyPlanner::OnTornDown(const MapPoint pt, const BuildingType bld, const std::string& reason)
{
    const unsigned gf = player_.GetGameWorld().GetEvMgr().GetCurrentGF();
    std::ostringstream out;
    out << buildingName(bld) << " (" << pt.x << "," << pt.y << "), " << reason << ", GF " << gf;
    const auto placed = placements_.find(pt);
    if(placed != placements_.end() && placed->second.building == bld)
    {
        out << ", platziert GF " << placed->second.gf << " (" << causeName(placed->second.cause) << ")";
        if(placed->second.sourceInReach >= 0)
            out << " mit " << placed->second.sourceInReach << " Vorkommen in Reichweite";
    } else
        out << ", nicht vom Planer platziert";
    const auto* building = player_.GetGameWorld().GetSpecObj<nobUsual>(pt);
    if(building && building->GetWorkerSinceGF() != nobUsual::NO_GF)
        out << ", Arbeiter seit GF " << building->GetWorkerSinceGF();
    tornDown_.push_back(out.str());
    if(tornDown_.size() > 5u)
        tornDown_.erase(tornDown_.begin());
    LOG.write("ECONOMY player %u: abgerissen: %s\n") % player_.GetPlayerId() % out.str();
}

void EconomyPlanner::OnSiteNotConnected(const BuildingType bld, const MapPoint pt)
{
    const unsigned gf = player_.GetGameWorld().GetEvMgr().GetCurrentGF();
    helpers::erase_if(noRoadPlaces_, [gf](const auto& entry) { return entry.second <= gf; });
    noRoadPlaces_.emplace_back(pt, gf + NO_ROAD_GFS);
    LOG.write("ENTSCHEIDUNG player %u, GF %u: KEIN ANSCHLUSS %s bei %s: Baustelle ohne Anschluss an das Straßennetz "
              "abgerissen, Plätze im Umkreis %u für %u GF gesperrt\n")
      % player_.GetPlayerId() % gf % buildingName(bld) % pointName(pt) % NO_ROAD_RADIUS % NO_ROAD_GFS;
}

bool EconomyPlanner::IsNoRoadPlace(const MapPoint pt) const
{
    const GameWorldBase& world = player_.GetGameWorld();
    const unsigned gf = world.GetEvMgr().GetCurrentGF();
    return std::any_of(noRoadPlaces_.begin(), noRoadPlaces_.end(), [&](const auto& entry) {
        return entry.second > gf && world.CalcDistance(pt, entry.first) <= NO_ROAD_RADIUS;
    });
}

std::string EconomyPlanner::GetReport() const
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    const auto writeStatus = [&out](const std::string& name, const WareStatus& status, const bool group) {
        out << " " << name << " (Prognose " << num(status.forecast) << " = frei " << num(status.free)
            << " + Herstellung " << status.forecastProduction << " - Verbrauch " << status.forecastConsumption
            << "; Bestand " << status.stock << ", angefragt: offen " << num(status.openDemand) << ", geplant "
            << num(status.planned);
        if(group && status.missing > 1e-9)
            out << ", davon bekommt keine Ware " << num(status.missing);
        out << "; unterwegs zum Abnehmer " << status.inTransit;
        // The evaluation of shortages (construction costs x BUILDING_MATERIAL_FACTOR): it makes the orders
        if(std::abs(status.evaluated - status.forecast) > 0.005)
            out << "; bewertet " << num(status.evaluated);
        out << ");";
    };
    // Stand: die Zahlen, an denen man sieht, ob die KI vorankommt (eine Zeile, zum Vergleichen mehrerer Partien)
    {
        const BuildingRegister& buildings = player_.GetBuildingRegister();
        unsigned numEconomy = 0;
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(BuildingProperties::IsUsual(bld))
                numEconomy += static_cast<unsigned>(buildings.GetBuildings(bld).size());
        }
        const civ::KnowledgePoints total = civ::calcTotalKnowledge(player_);
        const civ::KnowledgePoints available = civ::calcAvailableKnowledge(player_);
        out << "  STAND: Land " << player_.GetStatisticCurrentValue(StatisticType::Country) << ", Gebäude "
            << numEconomy << ", Militärgebäude " << buildings.GetMilitaryBuildings().size() << ", Baustellen "
            << buildings.GetBuildingSites().size() << ", Militärstärke "
            << player_.GetStatisticCurrentValue(StatisticType::Military) << ", Soldaten im Lager " << soldiers_.stock
            << ", Soldaten erzeugt (10 min) "
            << player_.GetEconomyStatistics().GetSoldiersCreated(BALANCE_MINUTES, currentGF_) << ", Gehilfen im Lager "
            << snapshot_.freeSettlers << ", erforscht " << player_.GetResearch().GetNumResearched()
            << ", WP frei/gesamt";
        for(const auto type : helpers::enumRange<civ::KnowledgeType>())
        {
            out << " " << civ::getShortName(type) << " " << civ::formatKnowledge(available[type]) << "/"
                << civ::formatKnowledge(total[type]);
        }
        for(const BuildingType bld : {BuildingType::Armory, BuildingType::Brewery, BuildingType::Ironsmelter})
            out << ", " << buildingName(bld) << " " << buildings.GetBuildings(bld).size();
        out << "\n";
    }
    // Bevölkerung (T18 „Wohnhäuser“): eine Zeile, zum Vergleichen mehrerer Partien
    if(civ::usesPopulation(player_.GetGameWorld()))
    {
        const civ::Population& population = player_.GetPopulation();
        const auto percent = [](const std::optional<unsigned> value) {
            return value ? std::to_string(*value) + "%" : std::string("-");
        };
        out << "  BEVÖLKERUNG: Siedler " << population.GetNumSettlers() << ", Betten " << population.GetNumBeds()
            << ", ohne Arbeit " << population.GetNumIdle() << ", ohne Zuhause " << population.GetNumHomeless()
            << ", Zufriedenheit " << percent(population.GetSatisfaction(std::nullopt));
        const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
        for(unsigned i = 0; i < needs.size(); ++i)
        {
            out << ", " << needs[i].name << " " << percent(population.GetFulfilment(i, std::nullopt)) << " (tot "
                << population.GetNumDead(i) << ")";
        }
        const auto& militaryBuildings = player_.GetBuildingRegister().GetMilitaryBuildings();
        out << ", neu " << population.GetNumBorn() << ", Soldaten " << population.GetNumSoldiers() << "/"
            << population.GetNumSoldierPlaces() << " (tot " << population.GetNumDeadSoldiers() << ", "
            << helpers::count_if(militaryBuildings,
                                 [](const nobMilitary* bld) { return !bld->IsNewBuilt() && bld->GetNumTroops() == 0; })
            << " Gebäude leer)";
        const std::string mismatch = population.CheckConsistency();
        if(!mismatch.empty())
            out << ", ABWEICHUNG " << mismatch;
        out << "\n";
        // Stellen (T100): was eine Arbeitsminute je Gebäudetyp einbringt, die beste zuerst. Danach verteilt das Spiel
        // die freien Siedler. Dahinter besetzte und fertige Gebäude, freigegebene und Baustellen
        const civ::WareValues& worths = player_.GetWareDistribution().GetWorths();
        std::vector<BuildingType> types;
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(BuildingProperties::IsUsual(bld)
               && snapshot_.buildings[bld].numBuildings + snapshot_.buildings[bld].numSites > 0)
                types.push_back(bld);
        }
        std::stable_sort(types.begin(), types.end(), [&worths](const BuildingType lhs, const BuildingType rhs) {
            return worths.GetJobIncome(lhs) > worths.GetJobIncome(rhs);
        });
        out << "  STELLEN: Lohn " << worths.GetCosts().GetWage() / 1000. << ", offen "
            << std::accumulate(snapshot_.jobsWanted.begin(), snapshot_.jobsWanted.end(), 0u);
        for(const BuildingType bld : types)
        {
            const auto& buildings = player_.GetBuildingRegister().GetBuildings(bld);
            const auto released =
              helpers::count_if(buildings, [](const nobUsual* building) { return building->IsStaffReleased(); });
            const BuildingTypeState& state = snapshot_.buildings[bld];
            out << ", " << buildingName(bld) << " " << worths.GetJobIncome(bld) / 1000. << " ("
                << state.numBuildings - state.withoutWorker << "/" << state.numBuildings << ", frei " << released
                << ", Bau " << state.numSites << ")";
        }
        out << "\n";
    }
    // Zielplanung: die Ziele, die Zielwirtschaft (Soll: so viele Gebäude braucht der Plan; Ist: vorhanden, also fertig
    // außer erschöpften, Baustellen und bestellte Baustellen; Aufträge: in der Liste, noch nicht platziert) und was
    // keinen Erzeuger hat
    out << "  Ziele:";
    for(const std::string& note : goalNotes_)
        out << "\n    " << note;
    out << "\n  Zielwirtschaft (Soll / Ist / Aufträge):";
    for(const PlanLine& line : plan_)
    {
        out << "\n    " << typeName(line.Type()) << " " << line.target << " / " << line.have << " / " << line.ordered
            << " (" << goalName(line.goal) << ", Stufe " << line.depth << ", " << num(line.buildings) << " Gebäude";
        if(const Recipe* recipe = FindRecipe(line.Type()))
            out << " zu je " << num(PlanStepsPerBuilding(*recipe)) << " Schritten/min";
        if(line.ware != GoodType::Nothing && line.perMinute > 0)
            out << ", " << wareName(line.ware) << " " << num(line.perMinute) << "/min";
        if(!line.canAdd)
            out << ", kein freies Vorkommen";
        out << "): " << line.why;
        if(!line.compare.empty())
            out << " – " << line.compare;
    }
    if(!planBlocked_.empty())
    {
        out << "\n  Ohne Erzeuger:";
        for(const auto& [good, note] : planBlocked_)
            out << "\n    " << wareName(good) << ": " << note;
    }
    if(!decisions_.empty())
    {
        out << "\n  Platziert seit dem letzten Bericht:";
        for(const std::string& text : decisions_)
            out << "\n    " << text;
    }
    // Distribution of all wares (rule of the game): Bedarf ÷ Angebot, Warenzahl, Zustand
    if(civ::isDistributionActive(player_.GetGameWorld()))
    {
        const civ::WareDistribution& distribution = player_.GetWareDistribution();
        out << "\n  Gesamtverteilung (Bedarf ÷ Angebot, Warenzahl):";
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(good == GoodType::Nothing)
                continue;
            const char* state = "";
            switch(distribution.GetState(good))
            {
                case civ::WareDistState::NoBuilding:
                case civ::WareDistState::NotPossible: continue;
                case civ::WareDistState::Valued: state = ""; break;
                case civ::WareDistState::Surplus: state = " Überschuss"; break;
                case civ::WareDistState::Paused: state = " angehalten"; break;
                case civ::WareDistState::SavesInputs: state = " wartet auf übrige Eingänge"; break;
                case civ::WareDistState::MakesLoss: state = " Verlust"; break;
                case civ::WareDistState::NotNeeded: state = " nicht gebraucht"; break;
            }
            out << " " << wareName(good) << " "
                << num(static_cast<double>(distribution.GetScarcity(good)) / civ::SCARCITY_UNIT) << " ("
                << num(static_cast<double>(distribution.GetNumber(good)) / civ::AMOUNT_UNIT) << state;
            if(distribution.GetOrders(good) > 0)
                out << ", bestellt " << distribution.GetOrders(good);
            out << ");";
        }
    }
    // Warenwerte in Arbeitsminuten (Grundwert × Knappheit): Bauplatz, Arbeiter, Soldat und alle Waren, die gebraucht
    // werden oder da sind. Danach die pausierten Gebäude je Typ (pausiert von der Gesamtverteilung / alle)
    {
        const civ::WareValues& worths = GetWorths();
        const auto writeValue = [&](const std::string& name, const civ::ValueEntry& entry) {
            out << " " << name << " " << num(toMinutes(entry.GetWorth())) << " (" << num(toMinutes(entry.base)) << " × "
                << num(static_cast<double>(entry.scarcity.Get()) / civ::SCARCITY_UNIT) << ");";
        };
        out << "\n  Warenwerte in Arbeitsminuten (Grundwert × Knappheit):";
        writeValue("Bauplatz klein", worths.GetPlace(civ::PlaceSize::Small));
        writeValue("mittel", worths.GetPlace(civ::PlaceSize::Medium));
        writeValue("groß", worths.GetPlace(civ::PlaceSize::Large));
        writeValue("Mine", worths.GetPlace(civ::PlaceSize::Mine));
        writeValue("Siedler", worths.GetWorker());
        writeValue("Soldat", worths.GetSoldier());
        const civ::ProductionCosts& costs = worths.GetCosts();
        out << " Lohn je Minute " << num(toMinutes(costs.GetWage())) << " (Lebenskosten "
            << num(toMinutes(costs.GetLivingCosts())) << "); Ertrag der Gebäude "
            << num(static_cast<double>(costs.GetYield()) / 10000.) << " % je Minute;";
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(good == GoodType::Nothing || worths.GetBase(good) == 0
               || (worths.GetScarcity(good) <= civ::MIN_SCARCITY && snapshot_.inWarehouses[good] == 0))
                continue;
            out << " " << wareName(good) << " " << num(toMinutes(worths.GetWorth(good))) << " ("
                << num(toMinutes(worths.GetBase(good))) << " × "
                << num(static_cast<double>(worths.GetScarcity(good)) / civ::SCARCITY_UNIT) << ");";
        }
        out << "\n  Freie Bauplätze: klein " << worths.GetFreePlaces(civ::PlaceSize::Small) << ", mittel "
            << worths.GetFreePlaces(civ::PlaceSize::Medium) << ", groß " << worths.GetFreePlaces(civ::PlaceSize::Large)
            << ", Mine " << worths.GetFreePlaces(civ::PlaceSize::Mine) << "; Neuland je Militärgebäude "
            << worths.GetNewLandPerMilitaryBuilding() << " Knoten";
        unsigned numAll = 0, numPaused = 0, numDisabled = 0;
        std::ostringstream types;
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld))
                continue;
            unsigned all = 0, paused = 0;
            for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
            {
                ++all;
                if(building->IsProductionDisabled())
                    ++numDisabled;
                else if(building->IsPausedByDistribution())
                    ++paused;
            }
            numAll += all;
            numPaused += paused;
            if(paused > 0)
                types << " " << buildingName(bld) << " " << paused << "/" << all << ";";
        }
        out << "\n  Pausiert (Überschuss): " << numPaused << " von " << numAll << " Gebäuden, manuell angehalten "
            << numDisabled << ":" << types.str();
    }
    // Forschung für die Zielwirtschaft: Gebäude, die nur nicht erforscht sind (Wissenspunkte bis dahin), und die
    // Technologien, die als nächste erforscht werden
    {
        const civ::TechTree& techTree = player_.GetGameWorld().GetTechTree();
        const std::optional<unsigned> current = player_.GetResearch().GetCurrent();
        out << "\n  Forschung: aktuell " << (current ? techTree.get(*current).name : std::string("-"));
        if(!researchNeeds_.empty())
        {
            std::vector<std::pair<double, ResearchTarget>> sortedNeeds;
            for(const auto& [target, urgency] : researchNeeds_)
                sortedNeeds.emplace_back(urgency, target);
            std::sort(sortedNeeds.begin(), sortedNeeds.end());
            out << "; gebraucht:";
            for(const auto& [urgency, target] : sortedNeeds)
                out << " " << GetTargetName(target) << " (noch " << GetResearchDistance(target) << " WP);";
            out << " als nächstes:";
            for(const civ::TechIdx tech : GetResearchWanted())
                out << " " << techTree.get(tech).name;
        }
    }
    out << "\n  Soldaten:";
    writeStatus(soldiers_.state == SupplyState::Shortage ? "Mangel" : "kein Mangel", soldiers_, false);
    out << "\n  Gehilfen:";
    writeStatus(helpers_.state == SupplyState::Shortage ? "Mangel" : "kein Mangel", helpers_, false);
    // Problems of the buildings (diagnosis of every building in this step), per type
    static const char* const problemNames[] = {"",
                                               "gestoppt",
                                               "keine Straße",
                                               "kein Arbeiter",
                                               "Arbeiter unterwegs",
                                               "kein Werkzeug",
                                               "Werkzeugplatz leer",
                                               "Eingang fehlt",
                                               "Fahne voll",
                                               "nichts mehr in Reichweite",
                                               "Felder fehlen",
                                               "Vorkommen weit entfernt",
                                               "schlechtes Werkzeug"};
    std::map<BuildingType, std::map<unsigned, unsigned>> problems;
    for(const auto& [pos, entry] : diagnosisCache_)
    {
        const auto* building = player_.GetGameWorld().GetSpecObj<nobUsual>(pos);
        if(entry.first != Diagnosis::Working && building)
            ++problems[building->GetBuildingType()][static_cast<unsigned>(entry.first)];
    }
    out << "\n  Probleme:";
    for(const auto& [bld, counts] : problems)
    {
        out << " " << buildingName(bld) << ":";
        bool first = true;
        for(const auto& [problem, num] : counts)
        {
            out << (first ? " " : ", ") << num << " " << problemNames[problem];
            first = false;
        }
        out << ";";
    }
    // Auslastung je Gebäudetyp, gemessen über die Bilanzlänge (WorkTimeMeasure, Nutzer 2026-12-15, F-111):
    // Produktivität (Ist- / Soll-Arbeitszeit), Wartezeit auf Eingänge in Prozent der Soll-Arbeitszeit und wie oft,
    // hergestellte Waren, und wie viele Gebäude nach WaitsForInput auf Eingang warten
    out << "\n  Auslastung (" << BALANCE_MINUTES << " min):";
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!managed_[bld] || !BuildingProperties::IsUsual(bld))
            continue;
        WorkTimeMeasure::Totals sum;
        unsigned numMeasured = 0, numWaiting = 0;
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
        {
            const WorkTimeMeasure::Totals totals = building->GetWorkTotals();
            if(totals.targetGFs == 0)
                continue;
            ++numMeasured;
            sum.targetGFs += totals.targetGFs;
            sum.workedGFs += totals.workedGFs;
            sum.vainGFs += totals.vainGFs;
            sum.inputWaitGFs += totals.inputWaitGFs;
            sum.fetchGFs += totals.fetchGFs;
            sum.inputMissingCount += totals.inputMissingCount;
            sum.produced += totals.produced;
            const auto cached = diagnosisCache_.find(building->GetPos());
            if(WaitsForInput(*building, cached != diagnosisCache_.end() ? cached->second.first : Diagnosis::Working))
                ++numWaiting;
        }
        if(numMeasured == 0)
            continue;
        const double gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
        out << " " << buildingName(bld) << " (" << numMeasured << "): " << sum.GetProductivity() << " % (Soll "
            << num(sum.targetGFs / gfsPerMinute) << " min, Ist " << num(sum.workedGFs / gfsPerMinute)
            << " min), Eingänge fehlten " << sum.GetInputWaitPercent() << " % (" << sum.inputMissingCount << "-mal), "
            << sum.produced << " Waren";
        if(sum.fetchGFs > 0)
            out << ", Holen " << sum.GetFetchPercent() << " %";
        if(numWaiting > 0)
            out << ", " << numWaiting << " wartet auf Eingang";
        out << ";";
    }
    // Building sites: military (old AI) and economy, without road, waiting for material (none on the way, the
    // warehouses have none of it) and the material they still need
    {
        unsigned numMilitary = 0, numEconomy = 0, noRoad = 0, waiting = 0, needMilitary = 0, needEconomy = 0;
        for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            const bool military = BuildingProperties::IsMilitary(site->GetBuildingType());
            (military ? numMilitary : numEconomy)++;
            if(!site->IsConnected())
                ++noRoad;
            const BuildingCosts& costs = BUILDING_COSTS[site->GetBuildingType()];
            const auto& materials = site->GetMaterials();
            unsigned need = 0;
            bool onTheWay = false;
            for(unsigned i = 0; i < costs.size() && i < materials.size(); ++i)
            {
                const unsigned have = materials[i].used + materials[i].delivered.size();
                need += costs[i].amount > have ? costs[i].amount - have : 0u;
                onTheWay |= !materials[i].ordered.empty();
            }
            (military ? needMilitary : needEconomy) += need;
            if(need > 0 && !onTheWay && site->IsConnected())
                ++waiting;
        }
        out << "\n  Baustellen: Militär " << numMilitary << " (braucht noch " << needMilitary << "), Wirtschaft "
            << numEconomy << " (braucht noch " << needEconomy << "), ohne Straße " << noRoad
            << ", ohne Material unterwegs " << waiting;
    }
    if(snapshot_.storageCapacity > 0)
    {
        out << "\n  Lager: " << snapshot_.storageLoad << " von " << snapshot_.storageCapacity
            << (IsStorageFull() ? " (voll: ein Lagerhaus wird bestellt)" : "");
    }
    // Transport: Träger in Lagern und Arbeitsgebäuden, was gerade auf sie wartet
    {
        unsigned inWarehouses = 0, warehousePlaces = 0, inBuildings = 0, buildingPlaces = 0, ownerless = 0, waiting = 0,
                 longest = 0;
        for(nobBaseWarehouse* wh : player_.GetBuildingRegister().GetStorehouses())
        {
            inWarehouses += wh->GetPorterCrew()->GetNumHired();
            warehousePlaces += civ::getNumPorterPlaces(player_.GetGameWorld(), wh->GetBuildingType());
        }
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld))
                continue;
            const auto& buildings = player_.GetBuildingRegister().GetBuildings(bld);
            for(nobUsual* building : buildings)
                inBuildings += building->GetPorterCrew()->GetNumHired();
            if(!buildings.empty())
            {
                buildingPlaces +=
                  civ::getNumPorterPlaces(player_.GetGameWorld(), bld) * static_cast<unsigned>(buildings.size());
            }
        }
        for(const Ware* ware : player_.GetWares())
        {
            if(ware->GetHauler() || (!ware->IsWaitingAtFlag() && !ware->IsWaitingInWarehouse()))
                continue;
            ++(ware->GetGoal() ? waiting : ownerless);
            longest = std::max(longest, ware->GetWaitingGFs());
        }
        out << "\n  Transport: " << inWarehouses << " von " << warehousePlaces << " Lagerträgern, " << inBuildings
            << " von " << buildingPlaces << " Trägern in Gebäuden, " << ownerless << " Waren ohne Ziel an Fahnen, "
            << waiting << " Aufträge warten, am längsten "
            << num(static_cast<double>(longest) / EconomyStatistics::GetGFsPerMinute()) << " min";
    }
    // Gänge seit Beginn: wie viele Waren je Gang, wie oft mit Transportmittel
    {
        out << "\n  Gänge:";
        using civ::Carrier;
        for(const auto& [carrier, name] :
            {std::make_pair(Carrier::Warehouse, "Lagerträger"), std::make_pair(Carrier::Building, "Träger in Gebäuden"),
             std::make_pair(Carrier::Craftsman, "Arbeiter")})
        {
            const civ::Haulage::TripStatistic& trips = player_.GetHaulage().GetTripStatistic(carrier);
            const double count = std::max(1u, trips.trips);
            out << (carrier == Carrier::Warehouse ? " " : ", ") << name << " " << trips.trips << " zu "
                << num(trips.wares / count) << " Waren und " << num(trips.nodes / count) << " Knoten, "
                << num(trips.tripsWithGear * 100. / count) << "% mit Transportmittel";
        }
    }
    // Transportmittel in Gebrauch, je Art, und wie viele fehlen
    if(!civ::getActiveContent().GetTransportGear().empty())
    {
        std::map<GoodType, unsigned> gears;
        unsigned missing = 0;
        const auto addCrew = [&gears](const PorterCrew& crew) {
            for(const GearItem& item : crew.GetAllGear())
                ++gears[item.ware];
        };
        for(nobBaseWarehouse* wh : player_.GetBuildingRegister().GetStorehouses())
        {
            const PorterCrew& crew = *wh->GetPorterCrew();
            addCrew(crew);
            missing += crew.GetNumMissingGear(crew.GetNumHired(), currentGF_);
        }
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld))
                continue;
            for(nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
            {
                addCrew(*building->GetPorterCrew());
                missing += building->GetNumMissingGear();
            }
        }
        out << "\n  Transportmittel in Gebrauch:";
        for(const auto& [good, count] : gears)
            out << " " << count << " " << wareName(good) << ",";
        out << " " << missing << " fehlen; verbraucht seit Beginn:";
        for(const civ::TransportGear& gear : civ::getActiveContent().GetTransportGear())
        {
            out << " " << player_.GetEconomyStatistics().GetTotalUsed(gear.ware, WareUse::Tool) << " "
                << wareName(gear.ware);
        }
    }
    out << "\n  Liste:\n";
    unsigned pos = 0;
    static const char* const stateNames[] = {"offen", "wartet", "blockiert", "platziert"};
    for(const Order* order : GetList())
    {
        out << "    " << ++pos << ". " << buildingName(order->building) << " (" << causeName(order->cause);
        if(order->cause == OrderCause::Goal)
            out << " " << goalName(order->goal);
        if(order->forWare != GoodType::Nothing)
            out << ", für " << wareName(order->forWare);
        // What it is for: "Water für Brewery"
        if(const Order* parent = order->parent ? Find(order->parent) : nullptr)
            out << " für " << buildingName(parent->building);
        if(order->cause == OrderCause::Renewal && !order->parent)
            out << " für " << buildingName(order->forBuilding);
        if(order->cause == OrderCause::Territory)
        {
            if(order->territory == TerritoryNeed::Place)
                out << (order->parent ? "" : " für " + buildingName(order->forBuilding)) << ", kein Bauplatz";
            else if(order->territory == TerritoryNeed::Source)
                out << " für " << buildingName(order->forBuilding) << ", "
                    << civAI_.GetGraph().GetSourceName(order->territorySource) << " nur außerhalb";
            if(order->near.isValid())
                out << ", Ziel " << pointName(order->near);
        }
        if(order->besideRenewer)
            out << ", neben " << pointName(order->near);
        if(order->cause == OrderCause::Goal && !order->goalWhy.empty())
            out << ": " << order->goalWhy;
        // Waiting for resources: it counts in the forecast like an open or waiting order, it is not blocked
        out << ") " << (WaitsForResources(*order) ? "wartet" : stateNames[static_cast<unsigned>(order->state)]);
        if(!order->reason.empty())
            out << ": " << order->reason;
        out << "\n";
    }
    if(!tornDown_.empty())
    {
        out << "  Zuletzt abgerissen:";
        for(const std::string& entry : tornDown_)
            out << "\n    " << entry;
        out << "\n";
    }
    out << "  Zeit: " << static_cast<unsigned>(lastStepUs_) << " us (max " << static_cast<unsigned>(maxStepUs_)
        << " us), Prüfungen von Wegen je Schritt höchstens " << maxWayChecks_ << "\n";
    return out.str();
}

} // namespace civai

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Population.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "buildings/BurnedWarehouse.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/WareDistribution.h"
#include "factories/JobFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPassiveWorker.h"
#include "figures/nofPorter.h"
#include "figures/nofVillager.h"
#include "figures/nofWarehouseWorker.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "pathfinding/PathConditionHuman.h"
#include "pathfinding/RoadPathFinder.h"
#include "postSystem/PostMsg.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noShip.h"
#include "gameTypes/GO_Type.h"
#include "gameTypes/JobTypes.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/MapGenDesc.h"
#include "s25util/warningSuppression.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace civ {

namespace {
    /// GFs je Knoten
    constexpr unsigned WALK_GFS = 20;
    /// Kein Wasser in Reichweite oder der Weg war versperrt: nach so vielen GFs wieder suchen (2 Minuten)
    constexpr unsigned WATER_SEARCH_GFS = 2400;
    /// Meldungen über Tote höchstens alle 5 Minuten
    constexpr unsigned REPORT_GFS = 6000;
    /// So viel Prozent der Zeit der Abholer kann zum Trinken dienen, der Rest geht für die anderen Waren weg
    constexpr unsigned DRINK_TIME_PERCENT = 75;
    /// Höchstens so viele Stück holt der Haushalt eines Hauptquartiers je Rechnung und Bedürfnis aus dem Lager
    constexpr unsigned MAX_FROM_OWN_STORE = 50;
    /// Ab dieser Erfüllung in Prozent geht es einem Haushalt gut
    constexpr unsigned WELL_SUPPLIED = 75;
    /// Bald stirbt jemand, wenn die Erfüllung höchstens so viele Prozentpunkte über dem Wert liegt, ab dem Leute
    /// sterben
    constexpr int DYING_MARGIN = 10;
    /// Haben mehr Waren Vorrat, sucht chooseSlotWares nur unter so vielen die beste Auswahl
    constexpr unsigned MAX_SLOT_CHOICES = 10;
    /// Hundertstel einer Einheit
    constexpr uint32_t PARTS_PER_HUNDREDTH = Population::UNIT / 100u;

    bool isSettler(const noFigure& figure)
    {
        return !figure.IsSoldier() && figure.GetJobType() != Job::PackDonkey;
    }

    const std::string& getJobGroup(const Job job, const noRoadNode& goal)
    {
        static const std::string labour = JOB_GROUP_LABOUR, learning = JOB_GROUP_LEARNING;
        if(job == Job::Porter || job == Job::Builder || job == Job::Planer)
            return labour;
        if(goal.GetGOT() != GO_Type::Flag)
        {
            const BuildingType bld = static_cast<const noBaseBuilding&>(goal).GetBuildingType();
            if(BuildingProperties::IsUsual(bld))
                return getActiveContent().GetJobGroup(bld);
        }
        return learning;
    }

    /// Werkzeug, das ein Siedler ohne Beruf für diesen Beruf mitnehmen muss. Nichts: Er kann ihn nicht ergreifen
    /// Kann ein Siedler ohne Beruf diesen Beruf ergreifen, wenn er eines seiner Werkzeuge bekommt (GetJobTools)?
    bool canLearnJob(const Job job)
    {
        return job == Job::Helper || job == Job::Porter || JOB_CONSTS[job].tool.has_value();
    }

    std::vector<GoodType> getJobTools(const Job job)
    {
        return job == Job::Helper || job == Job::Porter ? std::vector<GoodType>{} : getActiveContent().GetJobTools(job);
    }

    /// So viele Leute mit diesem Beruf behalten ihn, auch wenn sie gerade nichts zu tun haben
    unsigned getJobReserve(const Job job)
    {
        return job == Job::Builder ? 3u : job == Job::Planer ? 1u : 0u;
    }

    bool hasFreshWater(const GameWorldBase& world, const MapPoint pt)
    {
        return (world.GetClimate().GetTerrain(pt) & static_cast<uint16_t>(MapGenTerrain::ShoreFresh)) != 0;
    }

    /// So viele Stück dieser Ware kann ein Haushalt hier nehmen: im Lager alle, an einer Fahne die ohne Besitzer
    unsigned getNumFreeWares(const noRoadNode& source, const GoodType ware)
    {
        if(source.GetGOT() != GO_Type::Flag)
            return static_cast<const nobBaseWarehouse&>(source).GetNumRealWares(ware);
        const auto& wares = static_cast<const noFlag&>(source).GetWares();
        return static_cast<unsigned>(
          helpers::count_if(wares, [ware](const auto& entry) { return entry->type == ware && entry->IsLostWare(); }));
    }

    /// Eine Ware dieser Art, die ein Bewohner von der Fahne holen will (Ware::IsForHome)
    Ware* findWareForHome(const noFlag& flag, const GoodType ware)
    {
        for(const auto& entry : flag.GetWares())
        {
            if(entry->type == ware && entry->IsForHome())
                return entry.get();
        }
        return nullptr;
    }

    /// Ein Beruf, dessen Leute zur Bevölkerung gehören
    bool isSettlerJob(const Job job)
    {
        return !isSoldierJob(job) && job != Job::PackDonkey;
    }
} // namespace

bool usesPopulation(const GameWorldBase& world)
{
    return isEnabled(world) && getActiveContent().GetPopulation();
}

MeasureValues getMeasuresAt(const GameWorldBase& world, const MapPoint pt)
{
    MeasureValues values = makeGoodMeasures();
    const ClimateMap& climate = world.GetClimate();
    if(climate.HasClimate())
    {
        values[Measure::Temperature] = static_cast<int>(climate.GetTemperature(pt));
        values[Measure::Humidity] = static_cast<int>(climate.GetHumidity(pt));
        values[Measure::Height] = static_cast<int>(climate.GetHeight(pt));
    }
    return values;
}

unsigned NeedState::GetFulfilment() const
{
    const uint64_t sumNeeded = std::accumulate(needed.begin(), needed.end(), uint64_t(0));
    const uint64_t sumUsed = std::accumulate(used.begin(), used.end(), uint64_t(0));
    return sumNeeded == 0 ? 100u : static_cast<unsigned>(sumUsed * 100u / sumNeeded);
}

uint32_t NeedState::GetStock() const
{
    return std::accumulate(wares.begin(), wares.end(), uint32_t(0),
                           [](const uint32_t sum, const WareStock& entry) { return sum + entry.stock; });
}

uint32_t NeedState::GetIncoming() const
{
    return std::accumulate(wares.begin(), wares.end(), uint32_t(0),
                           [](const uint32_t sum, const WareStock& entry) { return sum + entry.incoming; });
}

NeedState::WareStock& NeedState::GetWare(const GoodType ware)
{
    const auto it = helpers::find_if(wares, [ware](const WareStock& entry) { return entry.ware == ware; });
    if(it != wares.end())
        return *it;
    wares.push_back({ware, 0, 0});
    return wares.back();
}

const NeedState::WareStock* NeedState::FindWare(const GoodType ware) const
{
    const auto it = helpers::find_if(wares, [ware](const WareStock& entry) { return entry.ware == ware; });
    return it == wares.end() ? nullptr : &*it;
}

std::vector<uint8_t> getShoreDistances(const GameWorldBase& world, const unsigned maxDistance)
{
    // Breitensuche von allen Ufern zugleich, mit denselben Regeln wie Population::UpdateWater
    const PathConditionHuman condition(world);
    std::vector<uint8_t> result(world.GetWidth() * static_cast<std::size_t>(world.GetHeight()),
                                static_cast<uint8_t>(NO_SHORE));
    std::vector<MapPoint> nodes;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        if(hasFreshWater(world, pt))
        {
            result[world.GetIdx(pt)] = 0;
            nodes.push_back(pt);
        }
    }
    const unsigned limit = std::min(maxDistance, NO_SHORE - 1u);
    for(std::size_t i = 0; i < nodes.size(); ++i)
    {
        const MapPoint cur = nodes[i];
        const unsigned distance = result[world.GetIdx(cur)];
        if(distance >= limit)
            continue;
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint next = world.GetNeighbour(cur, dir);
            uint8_t& entry = result[world.GetIdx(next)];
            if(entry != NO_SHORE || !condition.IsEdgeOk(cur, dir) || !condition.IsNodeOk(next))
                continue;
            entry = static_cast<uint8_t>(distance + 1u);
            nodes.push_back(next);
        }
    }
    return result;
}

std::vector<unsigned> chooseSlotWares(const std::vector<int>& filled, const int neededSlots)
{
    std::vector<unsigned> all(filled.size());
    std::iota(all.begin(), all.end(), 0u);
    if(std::accumulate(filled.begin(), filled.end(), int64_t(0)) <= neededSlots)
        return all;
    const auto num = static_cast<unsigned>(std::min<std::size_t>(filled.size(), MAX_SLOT_CHOICES));
    uint32_t best = 0;
    int64_t bestSum = std::numeric_limits<int64_t>::max();
    for(uint32_t choice = 1; choice < (uint32_t(1) << num); ++choice)
    {
        int64_t sum = 0;
        for(unsigned i = 0; i < num; ++i)
            sum += (choice >> i) & 1u ? filled[i] : 0;
        if(sum >= neededSlots && sum < bestSum)
        {
            best = choice;
            bestSum = sum;
        }
    }
    // Die ersten Waren reichen allein nicht: alle nehmen
    if(best == 0)
        return all;
    std::vector<unsigned> result;
    for(unsigned i = 0; i < num; ++i)
    {
        if((best >> i) & 1u)
            result.push_back(i);
    }
    return result;
}

nobBaseWarehouse* Dwelling::GetWarehouse() const
{
    return nobBaseWarehouse::isStorehouseGOT(building->GetGOT()) ? static_cast<nobBaseWarehouse*>(building) : nullptr;
}

nobMilitary* Dwelling::GetMilitary() const
{
    return building->GetGOT() == GO_Type::NobMilitary ? static_cast<nobMilitary*>(building) : nullptr;
}

bool Dwelling::HasBeds() const
{
    return getActiveContent().GetDwelling(building->GetBuildingType()).has_value();
}

unsigned Dwelling::GetNumSoldiers() const
{
    if(const nobMilitary* military = GetMilitary())
        return static_cast<unsigned>(military->GetTotalSoldiers());
    const nobBaseWarehouse* wh = GetWarehouse();
    return wh && getActiveContent().GetPopulation()->soldierEstate ? wh->CountOwnSoldiers() : 0u;
}

uint64_t Dwelling::GetConsumers() const
{
    return uint64_t(GetNumResidents()) * 100u
           + uint64_t(GetNumSoldiers()) * getActiveContent().GetPopulation()->soldierShare;
}

unsigned Dwelling::GetNumIdle(const Job job) const
{
    if(const nobBaseWarehouse* wh = GetWarehouse())
        return isSettlerJob(job) && HasBeds() ? wh->GetNumRealFigures(job) : 0u;
    const auto it = helpers::find_if(idle, [job](const auto& entry) { return entry.first == job; });
    return it == idle.end() ? 0u : it->second;
}

unsigned Dwelling::GetNumIdle() const
{
    unsigned result = 0;
    if(GetWarehouse())
    {
        for(const auto job : helpers::enumRange<Job>())
            result += GetNumIdle(job);
    } else
    {
        for(const auto& entry : idle)
            result += entry.second;
    }
    return result;
}

Population::Population(GameWorld& world, const unsigned playerId) : world_(world), playerId_(playerId) {}
Population::Population(const Population& other) : world_(other.world_), playerId_(other.playerId_)
{
    RTTR_Assert(other.dwellings_.empty());
}
Population::~Population() = default;

GamePlayer& Population::GetPlayer() const
{
    return world_.GetPlayer(playerId_);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Wer wohnt wo

const Dwelling* Population::FindDwelling(const noBaseBuilding* building) const
{
    const auto it = helpers::find_if(dwellings_, [building](const auto& entry) { return entry->building == building; });
    return it == dwellings_.end() ? nullptr : it->get();
}

Dwelling* Population::FindDwelling(const noBaseBuilding* building)
{
    return const_cast<Dwelling*>(static_cast<const Population&>(*this).FindDwelling(building));
}

const Dwelling* Population::GetDwelling(const noBaseBuilding& building) const
{
    return FindDwelling(&building);
}

const std::vector<unsigned>& Population::GetNeedsOf(const Dwelling& dwelling) const
{
    return getActiveContent().GetEstates()[dwelling.estate].needs;
}

void Population::AddBuilding(noBaseBuilding& building)
{
    const Content& content = getActiveContent();
    const auto& info = content.GetDwelling(building.GetBuildingType());
    if(!info || !usesPopulation(world_))
        return;
    RTTR_Assert(!FindDwelling(&building));
    numDead_.resize(content.GetNeeds().size());
    newDead_.resize(numDead_.size());
    newDeadSoldiers_.resize(numDead_.size());
    savedReturns_.resize(numDead_.size());
    deathPlace_.resize(numDead_.size(), MapPoint::Invalid());
    fairLimit_.resize(numDead_.size(), 100u);
    claims_.resize(numDead_.size());
    missingForDying_.resize(numDead_.size());
    auto dwelling = std::make_unique<Dwelling>();
    dwelling->building = &building;
    dwelling->estate = info->estate;
    dwelling->needs.resize(content.GetEstates()[info->estate].needs.size());
    // Wer einzieht, bringt etwas mit: von jedem Bedürfnis 1 Einheit
    for(NeedState& need : dwelling->needs)
        need.wares.push_back({GoodType::Nothing, UNIT, 0});
    UpdateNeeds(*dwelling);
    dwellings_.push_back(std::move(dwelling));
}

void Population::RemoveBuilding(noBaseBuilding& building)
{
    RemoveGarrison(building);
    const auto it =
      helpers::find_if(dwellings_, [&building](const auto& entry) { return entry->building == &building; });
    if(it == dwellings_.end())
        return;
    const std::unique_ptr<Dwelling> dwelling = std::move(*it);
    dwellings_.erase(it);
    GameWorld& world = world_;
    for(nofVillager* villager : dwelling->fetchers)
        villager->HomeLost();
    // Wer zu Hause war, flieht (das Lager kümmert sich selbst um die Leute in seinem Inventar)
    if(!dwelling->GetWarehouse() && !dwelling->idle.empty())
    {
        PeopleCounts people;
        for(const auto& entry : dwelling->idle)
            people[entry.first] += entry.second;
        world.AddFigure(building.GetPos(), std::make_unique<BurnedWarehouse>(
                                             building.GetPos(), static_cast<unsigned char>(playerId_), people));
    }
    // Alle anderen bekommen sofort ein neues Zuhause: ein freies Bett, sonst die nächste Behausung
    std::vector<noFigure*> goingHome;
    for(noFigure* figure : dwelling->away)
    {
        figure->SetHome(nullptr);
        homeless_.push_back(figure);
        if(figure->GetGoal() == &building && figure->IsGoingHome())
            goingHome.push_back(figure);
    }
    for(noFigure* figure : dwelling->away)
    {
        if(!GiveHome(*figure, dwelling->estate) && !dwellings_.empty())
            SetHome(*figure, *dwellings_.front()->building);
    }
    // Das Lager schickt die, die zu ihm unterwegs sind, selbst weiter
    if(!dwelling->GetWarehouse())
    {
        for(noFigure* figure : goingHome)
            figure->HomeDestroyed(building.GetPos());
    }
}

unsigned Population::GetNumBeds(const Dwelling& dwelling) const
{
    const unsigned beds = getActiveContent().GetDwelling(dwelling.building->GetBuildingType())->beds;
    return beds > 0 ? beds : std::max(1u, startSettlers_.value_or(dwelling.GetNumResidents()));
}

unsigned Population::GetReservedBeds(const Dwelling& dwelling) const
{
    // Ein Arbeitsgebäude hält ein Bett für seinen eigenen Arbeiter frei
    if(!BuildingProperties::IsUsual(dwelling.building->GetBuildingType()))
        return 0;
    const bool livesHere = helpers::contains_if(dwelling.away, [&dwelling](const noFigure* figure) {
        const auto* worker = dynamic_cast<const nofBuildingWorker*>(figure);
        return worker && worker->GetWorkplace() == dwelling.building;
    });
    return livesHere ? 0 : 1;
}

unsigned Population::GetNumFreeBeds(const Dwelling& dwelling) const
{
    const unsigned beds = GetNumBeds(dwelling);
    const unsigned taken = dwelling.GetNumResidents() + GetReservedBeds(dwelling);
    return beds > taken ? beds - taken : 0u;
}

unsigned Population::GetNumBeds() const
{
    unsigned result = 0;
    for(const auto& dwelling : dwellings_)
        result += GetNumBeds(*dwelling);
    return result;
}

unsigned Population::GetNumSettlers() const
{
    unsigned result = static_cast<unsigned>(homeless_.size());
    for(const auto& dwelling : dwellings_)
        result += dwelling->GetNumResidents();
    return result;
}

unsigned Population::GetNumIdle() const
{
    unsigned result = 0;
    for(const auto& dwelling : dwellings_)
        result += dwelling->GetNumIdle();
    return result;
}

unsigned Population::GetNumIdle(const Job job) const
{
    unsigned result = 0;
    for(const auto& dwelling : dwellings_)
        result += dwelling->GetNumIdle(job);
    return result;
}

unsigned Population::GetNumAvailable(const Job job) const
{
    unsigned result = 0;
    for(const auto& dwelling : dwellings_)
        result += GetNumAvailable(*dwelling, job);
    return result;
}

unsigned Population::GetNumFree() const
{
    unsigned result = GetNumIdle(Job::Helper);
    for(const auto job : helpers::enumRange<Job>())
    {
        const unsigned count = job == Job::Helper ? 0u : GetNumIdle(job);
        result += count - std::min(count, getJobReserve(job));
    }
    return result;
}

std::optional<std::pair<Dwelling*, GoodType>> Population::GiveUpJob(const Job except)
{
    // Der Beruf, von dem am meisten Leute über der Reserve nichts zu tun haben
    Job best = Job::Helper;
    int bestSurplus = 0;
    for(const auto job : helpers::enumRange<Job>())
    {
        if(job == Job::Helper || job == except || !isSettlerJob(job))
            continue;
        const unsigned count = GetNumAvailable(job);
        const int surplus = static_cast<int>(count) - static_cast<int>(getJobReserve(job));
        if(count > 0 && (best == Job::Helper || surplus > bestSurplus))
        {
            best = job;
            bestSurplus = surplus;
        }
    }
    if(best == Job::Helper)
        return std::nullopt;
    const auto it =
      helpers::find_if(dwellings_, [&](const auto& dwelling) { return GetNumAvailable(*dwelling, best) > 0; });
    Dwelling& dwelling = **it;
    RemoveIdle(dwelling, best, 1);
    GetPlayer().DecreaseInventoryJob(best, 1);
    GetPlayer().IncreaseInventoryJob(Job::Helper, 1);
    AddIdle(dwelling, Job::Helper, 1);
    return std::make_pair(&dwelling, TakeJobTool(best));
}

void Population::AddJobTool(const Job job, const GoodType tool)
{
    const auto it =
      helpers::find_if(jobTools_, [&](const JobTool& entry) { return entry.job == job && entry.tool == tool; });
    if(it == jobTools_.end())
        jobTools_.push_back({job, tool, 1u});
    else
        ++it->count;
}

GoodType Population::TakeJobTool(const Job job)
{
    // Wer schon zu Beginn der Partie den Beruf hatte, hat das einfachste Werkzeug dafür
    const std::vector<GoodType> tools = getJobTools(job);
    if(tools.empty())
        return GoodType::Nothing;
    for(const GoodType tool : tools)
    {
        const auto it =
          helpers::find_if(jobTools_, [&](const JobTool& entry) { return entry.job == job && entry.tool == tool; });
        if(it == jobTools_.end())
            continue;
        if(--it->count == 0)
            jobTools_.erase(it);
        return tool;
    }
    return tools.front();
}

void Population::AddIdle(Dwelling& dwelling, const Job job, const unsigned count)
{
    if(nobBaseWarehouse* wh = dwelling.GetWarehouse())
    {
        wh->AddSettlers(job, count);
        return;
    }
    const auto it = helpers::find_if(dwelling.idle, [job](const auto& entry) { return entry.first == job; });
    if(it == dwelling.idle.end())
        dwelling.idle.emplace_back(job, count);
    else
        it->second += count;
}

void Population::RemoveIdle(Dwelling& dwelling, const Job job, const unsigned count)
{
    RTTR_Assert(dwelling.GetNumIdle(job) >= count);
    if(nobBaseWarehouse* wh = dwelling.GetWarehouse())
    {
        wh->RemoveSettlers(job, count);
        TrimFetchers(dwelling);
        return;
    }
    const auto it = helpers::find_if(dwelling.idle, [job](const auto& entry) { return entry.first == job; });
    it->second -= count;
    if(it->second == 0)
        dwelling.idle.erase(it);
    TrimFetchers(dwelling);
}

unsigned Population::GetNumAvailable(const Dwelling& dwelling, const Job job) const
{
    const auto numOut = static_cast<unsigned>(helpers::count_if(dwelling.fetchers, [job](const nofVillager* villager) {
        return !villager->GetWorker() && villager->GetJobType() == job;
    }));
    const unsigned numIdle = dwelling.GetNumIdle(job);
    return numIdle - std::min(numIdle, numOut);
}

unsigned Population::GetNumAvailable(const Dwelling& dwelling) const
{
    const auto numOut = static_cast<unsigned>(
      helpers::count_if(dwelling.fetchers, [](const nofVillager* villager) { return !villager->GetWorker(); }));
    const unsigned numIdle = dwelling.GetNumIdle();
    return numIdle - std::min(numIdle, numOut);
}

void Population::TrimFetchers(Dwelling& dwelling)
{
    for(nofVillager* villager : std::vector<nofVillager*>(dwelling.fetchers))
    {
        if(villager->GetWorker())
            continue;
        const Job job = villager->GetJobType();
        const auto numOut = static_cast<unsigned>(helpers::count_if(dwelling.fetchers, [job](const nofVillager* other) {
            return !other->GetWorker() && other->GetJobType() == job;
        }));
        if(numOut > dwelling.GetNumIdle(job))
            villager->Dissolve();
    }
}

void Population::RemoveAway(noFigure& figure)
{
    if(Dwelling* home = figure.GetHome() ? FindDwelling(figure.GetHome()) : nullptr)
        helpers::erase(home->away, &figure);
    else
        helpers::erase(homeless_, &figure);
}

void Population::SetHome(noFigure& figure, const noBaseBuilding& building)
{
    RTTR_Assert(isSettler(figure));
    Dwelling* dwelling = FindDwelling(&building);
    if(!dwelling)
    {
        AddHomeless(figure);
        return;
    }
    RemoveAway(figure);
    dwelling->away.push_back(&figure);
    figure.SetHome(dwelling->building);
}

void Population::AddHomeless(noFigure& figure)
{
    RemoveAway(figure);
    figure.SetHome(nullptr);
    homeless_.push_back(&figure);
}

void Population::SettlerGone(noFigure& figure)
{
    RemoveAway(figure);
    figure.SetHome(nullptr);
}

void Population::ReplaceFigure(noFigure& oldFigure, noFigure& newFigure)
{
    noBaseBuilding* home = oldFigure.GetHome();
    SettlerGone(oldFigure);
    if(home)
        SetHome(newFigure, *home);
    else
        AddHomeless(newFigure);
}

const noRoadNode* Population::FindStartOf(const noFigure& figure) const
{
    if(const noBaseBuilding* work = figure.GetWorkBuilding())
        return work;
    if(!figure.GetPos().isValid())
        return nullptr;
    if(const auto* node = world_.GetSpecObj<noRoadNode>(figure.GetPos()))
        return node;
    if(const RoadSegment* road = figure.GetCurrentRoad(); road && road->GetF1())
        return road->GetF1();
    return nullptr;
}

bool Population::HasFreeBeds() const
{
    return helpers::contains_if(dwellings_, [this](const auto& entry) { return GetNumFreeBeds(*entry) > 0; });
}

Dwelling* Population::FindBedFor(const noFigure& figure, const unsigned estate, const Dwelling* except) const
{
    const noRoadNode* start = FindStartOf(figure);
    if(!start || !HasFreeBeds())
        return nullptr;
    for(const bool sameEstate : {true, false})
    {
        Dwelling* dwelling = FindNearest(*start, [&](const Dwelling& entry) {
            return &entry != except && (entry.estate == estate) == sameEstate && GetNumFreeBeds(entry) > 0;
        });
        if(dwelling)
            return dwelling;
    }
    return nullptr;
}

bool Population::GiveHome(noFigure& figure, const unsigned estate)
{
    Dwelling* target = FindBedFor(figure, estate, nullptr);
    if(!target)
    {
        const noRoadNode* start = FindStartOf(figure);
        target = start ? FindNearest(*start, [](const Dwelling&) { return true; }) : nullptr;
    }
    if(!target)
        return false;
    SetHome(figure, *target->building);
    return true;
}

nobBaseWarehouse* Population::FindNearestStore(const noRoadNode& start, const GoodType tool) const
{
    nobBaseWarehouse* result = nullptr;
    GameWorld& world = world_;
    world.GetRoadPathFinder().Explore(
      {&start}, std::numeric_limits<unsigned>::max(), [&](const noRoadNode& node, unsigned) {
          if(!nobBaseWarehouse::isStorehouseGOT(node.GetGOT()) || node.GetPlayer() != playerId_)
              return false;
          const auto& store = static_cast<const nobBaseWarehouse&>(node);
          if(tool != GoodType::Nothing && store.GetNumRealWares(tool) == 0)
              return false;
          result = const_cast<nobBaseWarehouse*>(&store);
          return true;
      });
    return result;
}

Dwelling* Population::FindNearest(const noRoadNode& start, const std::function<bool(const Dwelling&)>& condition) const
{
    GameWorld& world = world_;
    // Kandidaten nach ihrer Fahne: Durch Gebäude führt kein Weg, besucht werden Fahnen und Lager
    std::unordered_map<const noRoadNode*, Dwelling*> candidates;
    for(const auto& dwelling : dwellings_)
    {
        if(!condition(*dwelling))
            continue;
        if(dwelling->building == &start)
            return dwelling.get();
        candidates[dwelling->building->GetFlag()] = dwelling.get();
    }
    if(candidates.empty())
        return nullptr;
    Dwelling* result = nullptr;
    world.GetRoadPathFinder().Explore({&start}, std::numeric_limits<unsigned>::max(),
                                      [&](const noRoadNode& node, unsigned) {
                                          const auto it = candidates.find(&node);
                                          if(it == candidates.end())
                                              return false;
                                          result = it->second;
                                          return true;
                                      });
    if(result || GetPlayer().GetBuildingRegister().GetHarbors().size() < 2u)
        return result;
    // Übers Meer
    std::vector<std::pair<unsigned, Dwelling*>> overseas;
    for(const auto& dwelling : dwellings_)
    {
        if(condition(*dwelling))
            overseas.emplace_back(world.CalcDistance(start.GetPos(), dwelling->building->GetPos()), dwelling.get());
    }
    std::stable_sort(overseas.begin(), overseas.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    for(const auto& entry : overseas)
    {
        if(world.FindHumanPathOnRoads(*entry.second->building, start) != RoadPathDirection::None)
            return entry.second;
    }
    return nullptr;
}

noBaseBuilding* Population::FindHomeFor(const noFigure& figure, const noRoadNode& start) const
{
    GameWorld& world = world_;
    noBaseBuilding* home = figure.GetHome();
    if(home && (home == &start || world.FindHumanPathOnRoads(start, *home) != RoadPathDirection::None))
        return home;
    const Dwelling* old = home ? FindDwelling(home) : nullptr;
    const unsigned estate = old ? old->estate : 0u;
    for(const bool onlyFree : {true, false})
    {
        for(const bool sameEstate : {true, false})
        {
            const Dwelling* dwelling = FindNearest(start, [&](const Dwelling& entry) {
                return (entry.estate == estate) == sameEstate && (!onlyFree || GetNumFreeBeds(entry) > 0);
            });
            if(dwelling)
                return dwelling->building;
        }
    }
    return nullptr;
}

void Population::ComesHome(noBaseBuilding& building, std::unique_ptr<noFigure> figure)
{
    // Unterwegs kam er an keinem Lager vorbei (noFigure::GetStoreOnTheWay)
    const std::vector<GoodType> tools = figure->ReleaseTools();
    Job job = figure->GetJobType();
    SettlerGone(*figure);
    if(Dwelling* dwelling = FindDwelling(&building))
    {
        // Mit der Werkzeugreform kann danach jeder jeden Beruf in einem Gebäude ergreifen
        if(job == Job::Porter || (job != Job::Helper && getActiveContent().IsRecruitedWithoutTool(job)))
        {
            GetPlayer().DecreaseInventoryJob(job, 1);
            GetPlayer().IncreaseInventoryJob(Job::Helper, 1);
            job = Job::Helper;
        }
        AddIdle(*dwelling, job, 1);
    } else
    {
        RTTR_Assert(false);
        GetPlayer().DecreaseInventoryJob(job, 1);
    }
    ReturnTools(building, tools);
    world_.GetEvMgr().AddToKillList(std::move(figure));
}

void Population::ReturnTools(const noBaseBuilding& home, const std::vector<GoodType>& tools)
{
    if(tools.empty())
        return;
    nobBaseWarehouse* best = nullptr;
    unsigned bestDistance = 0;
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        const unsigned distance = world_.CalcDistance(home.GetPos(), wh->GetPos());
        if(!best || distance < bestDistance)
        {
            best = wh;
            bestDistance = distance;
        }
    }
    if(!best)
        return;
    GoodCounts goods;
    for(const GoodType tool : tools)
        ++goods[tool];
    best->AddToInventory(goods, true, WareSource::Returned);
}

void Population::Rehouse()
{
    // Jeder Obdachlose und jedes zu volle Haus kommt einmal je Minute dran
    const auto isItsTurn = [this](const unsigned idx) {
        return idx % (STEPS_PER_10_MINUTES / NeedState::NUM_SLICES) + 1u == stepsInSlice_;
    };
    // Obdachlose: Wer umherirrt, sucht selbst eine Fahne und geht von dort nach Hause
    const std::vector<noFigure*> homeless = homeless_;
    for(unsigned i = 0; i < homeless.size(); ++i)
    {
        noFigure& figure = *homeless[i];
        if(dwellings_.empty() || figure.IsWandering() || GiveHome(figure, 0) || !isItsTurn(i))
            continue;
        // Er ist auf einem Schiff oder von allen Straßen abgeschnitten
        SetHome(figure, *dwellings_.front()->building);
    }
    if(!HasFreeBeds())
        return;
    for(unsigned i = 0; i < dwellings_.size(); ++i)
    {
        Dwelling& dwelling = *dwellings_[i];
        if(!isItsTurn(i) || dwelling.GetNumResidents() <= GetNumBeds(dwelling))
            continue;
        // Zuerst Arbeiter: Sie gehen nach der nächsten Pause in das neue Haus
        for(noFigure* figure : std::vector<noFigure*>(dwelling.away))
        {
            if(dwelling.GetNumResidents() <= GetNumBeds(dwelling))
                break;
            if(figure->IsGoingHome() || figure->GetWorkBuilding() == dwelling.building)
                continue;
            Dwelling* target = FindBedFor(*figure, dwelling.estate, &dwelling);
            if(!target)
                break;
            SetHome(*figure, *target->building);
        }
        while(dwelling.GetNumResidents() > GetNumBeds(dwelling) && GetNumAvailable(dwelling, Job::Helper) > 0)
        {
            Dwelling* target = FindNearest(*dwelling.building, [&](const Dwelling& entry) {
                return &entry != &dwelling && entry.estate == dwelling.estate && GetNumFreeBeds(entry) > 0;
            });
            if(!target)
                break;
            MoveIdle(dwelling, Job::Helper, *target);
        }
    }
}

void Population::ImproveBeds()
{
    /// Weniger lohnt sich nicht
    constexpr int64_t MIN_GAIN = 2;
    /// Dafür muss auch jemand ohne Arbeit einmal in das andere Haus laufen
    constexpr int64_t MIN_GAIN_WITH_IDLE = 6;
    /// Kein Weg über Straßen
    constexpr int64_t NO_ROAD = 1000000;
    constexpr unsigned MAX_ROUNDS = 5;
    struct Worker
    {
        noFigure* figure;
        const noBaseBuilding* work;
        unsigned flag, home;
    };
    std::vector<Worker> workers;
    std::unordered_map<const noRoadNode*, unsigned> flags;
    const auto getFlag = [&flags](const noBaseBuilding& building) {
        return flags.emplace(building.GetFlag(), static_cast<unsigned>(flags.size())).first->second;
    };
    const auto num = static_cast<unsigned>(dwellings_.size());
    std::vector<unsigned> homeFlags(num);
    // Freie Betten ohne die Plätze, die der eigene Arbeiter noch braucht
    std::vector<int64_t> free(num);
    std::vector<unsigned> idle(num);
    std::vector<bool> isReserved(num);
    std::vector<std::vector<unsigned>> workersOf(num);
    for(unsigned d = 0; d < num; ++d)
    {
        const Dwelling& dwelling = *dwellings_[d];
        homeFlags[d] = getFlag(*dwelling.building);
        isReserved[d] = GetReservedBeds(dwelling) > 0;
        free[d] = int64_t(GetNumBeds(dwelling)) - dwelling.GetNumResidents() - GetReservedBeds(dwelling);
        idle[d] = GetNumAvailable(dwelling, Job::Helper);
        for(noFigure* figure : dwelling.away)
        {
            const noBaseBuilding* work = figure->GetWorkBuilding();
            // Der eigene Arbeiter eines Gebäudes mit Betten wohnt dort immer
            if(!work || figure->IsGoingHome()
               || (work == dwelling.building && dynamic_cast<nofBuildingWorker*>(figure)))
                continue;
            workersOf[d].push_back(static_cast<unsigned>(workers.size()));
            workers.push_back({figure, work, getFlag(*work), d});
        }
    }
    if(workers.empty() || num < 2u)
        return;
    // Wege von jedem Haus zu allen Fahnen, an denen jemand wohnt oder arbeitet. Von Tür zu Tür sind es 2 Knoten mehr,
    // das ist überall gleich
    GameWorld& world = world_;
    std::vector<std::vector<int64_t>> distance(num, std::vector<int64_t>(flags.size(), NO_ROAD));
    for(unsigned d = 0; d < num; ++d)
    {
        std::size_t left = flags.size();
        world.GetRoadPathFinder().Explore({dwellings_[d]->building->GetFlag()}, std::numeric_limits<unsigned>::max(),
                                          [&](const noRoadNode& node, const unsigned length) {
                                              const auto it = flags.find(&node);
                                              if(it != flags.end())
                                              {
                                                  distance[d][it->second] = length;
                                                  --left;
                                              }
                                              return left == 0;
                                          });
    }
    const auto getWay = [&](const Worker& worker, const unsigned d) {
        return worker.work == dwellings_[d]->building ? int64_t(-2) : distance[d][worker.flag];
    };
    std::vector<std::pair<unsigned, unsigned>> idleMoves;
    const auto moveTo = [&](const unsigned w, const unsigned d) {
        helpers::erase(workersOf[workers[w].home], w);
        workersOf[d].push_back(w);
        workers[w].home = d;
    };
    for(unsigned round = 0; round < MAX_ROUNDS; ++round)
    {
        bool hasChanged = false;
        for(unsigned w = 0; w < workers.size(); ++w)
        {
            const unsigned home = workers[w].home;
            const int64_t way = getWay(workers[w], home);
            int64_t best = 0;
            unsigned target = 0;
            enum class Kind
            {
                Move,
                Idle,
                Swap
            } kind = Kind::Move;
            unsigned partner = 0;
            for(unsigned d = 0; d < num; ++d)
            {
                if(d == home || dwellings_[d]->estate != dwellings_[home]->estate)
                    continue;
                const int64_t gain = way - getWay(workers[w], d);
                // Sein eigener Arbeitsplatz hält ihm ein Bett frei
                const bool isOwnBed = isReserved[d] && workers[w].work == dwellings_[d]->building
                                      && dynamic_cast<nofBuildingWorker*>(workers[w].figure);
                if(gain < MIN_GAIN || gain <= best)
                    continue;
                if(free[d] > 0 || isOwnBed)
                {
                    best = gain;
                    target = d;
                    kind = Kind::Move;
                    continue;
                }
                if(idle[d] > 0 && gain >= MIN_GAIN_WITH_IDLE && distance[home][homeFlags[d]] < NO_ROAD)
                {
                    best = gain;
                    target = d;
                    kind = Kind::Idle;
                }
                for(const unsigned other : workersOf[d])
                {
                    const int64_t both = gain + getWay(workers[other], d) - getWay(workers[other], home);
                    if(both < MIN_GAIN || both <= best)
                        continue;
                    best = both;
                    target = d;
                    kind = Kind::Swap;
                    partner = other;
                }
            }
            if(best == 0)
                continue;
            hasChanged = true;
            if(kind == Kind::Swap)
                moveTo(partner, home);
            else if(kind == Kind::Idle)
            {
                --idle[target];
                idleMoves.emplace_back(target, home);
            } else
            {
                ++free[home];
                if(isReserved[target] && workers[w].work == dwellings_[target]->building)
                    isReserved[target] = false;
                else
                    --free[target];
            }
            moveTo(w, target);
        }
        if(!hasChanged)
            break;
    }
    for(const Worker& worker : workers)
    {
        noBaseBuilding* home = dwellings_[worker.home]->building;
        if(worker.figure->GetHome() != home)
            SetHome(*worker.figure, *home);
    }
    for(const auto& [from, to] : idleMoves)
        MoveIdle(*dwellings_[from], Job::Helper, *dwellings_[to]);
}

void Population::MoveIdle(Dwelling& from, const Job job, Dwelling& to)
{
    RemoveIdle(from, job, 1);
    GameWorld& world = world_;
    const MapPoint pt = from.building->GetPos();
    noFigure& figure =
      world.AddFigure(pt, std::make_unique<nofPassiveWorker>(job, pt, static_cast<unsigned char>(playerId_), nullptr));
    SetHome(figure, *to.building);
    figure.GoHome(to.building);
    figure.ActAtFirst();
}

void Population::SendStrandedHome()
{
    GameWorld& world = world_;
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        if(FindDwelling(wh))
            continue;
        for(const auto job : helpers::enumRange<Job>())
        {
            if(!isSettlerJob(job) || wh->GetNumRealFigures(job) == 0)
                continue;
            const MapPoint pt = wh->GetPos();
            auto figure = std::make_unique<nofPassiveWorker>(job, pt, static_cast<unsigned char>(playerId_), nullptr);
            noBaseBuilding* home = FindHomeFor(*figure, *wh);
            if(!home)
            {
                figure->Destroy();
                continue;
            }
            wh->RemoveSettlers(job, 1);
            noFigure& settler = world.AddFigure(pt, std::move(figure));
            SetHome(settler, *home);
            settler.GoHome(home);
            settler.ActAtFirst();
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Pendeln (T107)

nofVillager* Population::StartBreak(noFigure& worker, noBaseBuilding& workplace)
{
    Dwelling* home = FindDwelling(worker.GetHome());
    if(!home)
        return nullptr;
    if(home->building != &workplace)
    {
        std::vector<Direction> route;
        if(!world_.GetRoadPathFinder().FindWalkingRoute(workplace, *home->building, route))
            return nullptr;
    }
    nofVillager& villager =
      world_.AddFigure(workplace.GetPos(), std::make_unique<nofVillager>(worker, workplace, *home->building));
    home->fetchers.push_back(&villager);
    return &villager;
}

void Population::BreakOver(nofVillager& villager)
{
    if(Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding()))
        helpers::erase(dwelling->fetchers, &villager);
}

void Population::SendOnBreak()
{
    // Wer arbeitet, merkt selbst, dass es Zeit ist. Wer wartet, wird hier gefragt
    std::vector<noFigure*> workers;
    for(const auto& dwelling : dwellings_)
        workers.insert(workers.end(), dwelling->away.begin(), dwelling->away.end());
    for(noFigure* worker : workers)
        worker->TakeBreakWhileWaiting();
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Arbeit

noFigure& Population::SendOut(Dwelling& dwelling, std::unique_ptr<noFigure> figure, noRoadNode* goal)
{
    noBaseBuilding& building = *dwelling.building;
    noFigure& settler = world_.AddFigure(building.GetPos(), std::move(figure));
    SetHome(settler, building);
    if(goal && goal->GetGOT() != GO_Type::Flag)
        static_cast<noBaseBuilding&>(*goal).GotWorker(settler.GetJobType(), settler);
    if(settler.IsWalkingOnRoad())
        settler.InitializeRoadWalking(building.GetRoute(Direction::SouthEast), 0, true);
    settler.ActAtFirst();
    return settler;
}

bool Population::SendWorker(const Job job, noRoadNode& goal)
{
    if(GetNumIdle() == 0)
        return false;
    const Content& content = getActiveContent();
    const std::string& group = getJobGroup(job, goal);
    // Wer den Beruf noch nicht hat, braucht vielleicht ein Werkzeug aus einem Lager
    const std::vector<GoodType> tools = getJobTools(job);
    // Das einfachste, das da ist: Die besseren bleiben für die Werkstätten
    GoodType tool = GoodType::Nothing;
    nobBaseWarehouse* toolSource = nullptr;
    for(unsigned i = 0; i < tools.size() && !toolSource; ++i)
    {
        tool = tools[i];
        const auto& storehouses = GetPlayer().GetBuildingRegister().GetStorehouses();
        const auto it =
          helpers::find_if(storehouses, [tool](const nobBaseWarehouse* wh) { return wh->GetNumRealWares(tool) > 0; });
        toolSource = it == storehouses.end() ? nullptr : *it;
    }
    const bool canLearn = canLearnJob(job) && (tools.empty() || toolSource);
    // Niemand ohne Beruf mehr da: Wer einen anderen hat und nichts tut, legt sein Werkzeug weg
    std::optional<std::pair<Dwelling*, GoodType>> givenUp;
    if(GetNumAvailable(Job::Helper) == 0 && GetNumAvailable(job) == 0)
    {
        if(canLearn)
            givenUp = GiveUpJob(job);
        if(!givenUp)
            return false;
    }
    // Das Werkzeug seines alten Berufs bringt er auf dem Weg zur Arbeit in ein Lager
    std::vector<GoodType> oldTools;
    if(givenUp && givenUp->second != GoodType::Nothing)
        oldTools.push_back(givenUp->second);
    const auto mayDoIt = [&](const Dwelling& dwelling) { return content.GetEstates()[dwelling.estate].Allows(group); };

    // Zuerst, wer den Beruf schon hat
    Dwelling* home =
      FindNearest(goal, [&](const Dwelling& entry) { return GetNumAvailable(entry, job) > 0 && mayDoIt(entry); });
    bool learns = false;
    Dwelling* newHome = nullptr;
    if(!home && canLearn && job != Job::Helper)
    {
        home = FindNearest(
          goal, [&](const Dwelling& entry) { return GetNumAvailable(entry, Job::Helper) > 0 && mayDoIt(entry); });
        learns = home != nullptr;
    }
    if(!home && content.GetEstates().size() > 1u)
    {
        // Aufstieg: Er zieht in ein freies Bett eines Hauses, dessen Stand den Beruf ausüben darf
        for(const auto& entry : dwellings_)
        {
            if(mayDoIt(*entry) && GetNumFreeBeds(*entry) > 0)
            {
                newHome = entry.get();
                break;
            }
        }
        if(!newHome)
        {
            if(givenUp)
                ReturnTools(*givenUp->first->building, oldTools);
            return false;
        }
        home = FindNearest(goal, [&](const Dwelling& entry) { return GetNumAvailable(entry, job) > 0; });
        if(!home && canLearn)
        {
            home = FindNearest(goal, [&](const Dwelling& entry) { return GetNumAvailable(entry, Job::Helper) > 0; });
            learns = home && job != Job::Helper;
        }
    }
    if(!home || (!oldTools.empty() && home != givenUp->first))
    {
        // Ein anderer geht
        if(givenUp)
            ReturnTools(*givenUp->first->building, oldTools);
        oldTools.clear();
    }
    if(!home)
        return false;

    // Wer mit Werkzeug arbeitet, holt es zu Fuß aus dem nächsten Lager (T107, Nutzer 2026-12-30)
    const nobBaseWarehouse* firstStop = nullptr;
    if(learns)
    {
        if(toolSource)
        {
            nobBaseWarehouse* const nearest = FindNearestStore(*home->building, tool);
            firstStop = nearest;
            (nearest ? nearest : toolSource)->TakeWares(tool, 1, WareUse::Tool);
            AddJobTool(job, tool);
        }
        RemoveIdle(*home, Job::Helper, 1);
        GetPlayer().DecreaseInventoryJob(Job::Helper, 1);
        GetPlayer().CountHelperRecruited();
        GetPlayer().IncreaseInventoryJob(job, 1);
    } else
        RemoveIdle(*home, job, 1);
    std::unique_ptr<noFigure> figure =
      JobFactory::CreateJob(job, home->building->GetPos(), static_cast<unsigned char>(playerId_), goal);
    noFigure& settler = *figure;
    if(!oldTools.empty())
    {
        if(!firstStop)
            firstStop = FindNearestStore(*home->building, GoodType::Nothing);
        if(firstStop && firstStop != home->building)
            settler.TakeTools(oldTools);
        else
            ReturnTools(*home->building, oldTools);
    }
    if(firstStop && firstStop != home->building)
        settler.VisitStoreFirst(*firstStop);
    SendOut(*home, std::move(figure), &goal);
    if(newHome)
        SetHome(settler, *newHome->building);
    // Wer in einem Gebäude mit Betten arbeitet, zieht dort ein: zuerst der eigene Arbeiter, dann Träger
    if(goal.GetGOT() != GO_Type::Flag)
    {
        const auto* workplace = FindDwelling(static_cast<const noBaseBuilding*>(&goal));
        if(workplace && workplace != FindDwelling(settler.GetHome()) && !workplace->GetWarehouse()
           && mayDoIt(*workplace)
           && workplace->GetNumResidents() + (job == Job::Porter ? GetReservedBeds(*workplace) : 0u)
                < GetNumBeds(*workplace))
            SetHome(settler, *workplace->building);
    }
    return true;
}

unsigned Population::SendRecruits(nobBaseWarehouse& warehouse, const unsigned count)
{
    const auto mayFight = [](const Dwelling& dwelling) {
        return getActiveContent().GetEstates()[dwelling.estate].Allows(JOB_GROUP_ARMS);
    };
    unsigned result = 0;
    const Dwelling* own = FindDwelling(&warehouse);
    if(own && mayFight(*own))
        result = std::min(count, GetNumAvailable(*own, Job::Helper));
    while(result < count)
    {
        Dwelling* home = FindNearest(warehouse, [&](const Dwelling& entry) {
            return &entry != own && GetNumAvailable(entry, Job::Helper) > 0 && mayFight(entry);
        });
        if(!home)
            break;
        RemoveIdle(*home, Job::Helper, 1);
        auto figure = std::make_unique<nofPassiveWorker>(Job::Helper, home->building->GetPos(),
                                                         static_cast<unsigned char>(playerId_), &warehouse);
        warehouse.AddDependentFigure(*figure);
        SendOut(*home, std::move(figure), nullptr);
        ++result;
    }
    return result;
}

bool Population::PrepareRecruit()
{
    if(GetNumAvailable(Job::Helper) > 0)
        return true;
    // Die Reserve an Bauarbeitern usw. bleibt
    if(GetNumFree() == 0)
        return false;
    const auto givenUp = GiveUpJob(Job::Helper);
    if(!givenUp)
        return false;
    if(givenUp->second != GoodType::Nothing)
        ReturnTools(*givenUp->first->building, {givenUp->second});
    return true;
}

unsigned Population::CountRecruitsComing(const nobBaseWarehouse& warehouse) const
{
    unsigned result = 0;
    for(const auto& dwelling : dwellings_)
    {
        if(dwelling->building == &warehouse)
            continue;
        result += helpers::count_if(dwelling->away, [&warehouse](const noFigure* figure) {
            return figure->GetGoal() == &warehouse && figure->IsGoingHome() && figure->GetJobType() == Job::Helper;
        });
    }
    return result;
}

unsigned Population::GetNumSoldierPlaces() const
{
    unsigned result = GetPlayer().GetHQ() ? startSoldiers_.value_or(GetNumSoldiers()) : 0u;
    for(const nobMilitary* building : GetPlayer().GetBuildingRegister().GetMilitaryBuildings())
    {
        if(!building->IsNewBuilt())
            result += building->GetMaxTroopsCt();
    }
    return result;
}

unsigned Population::GetNumSoldiers() const
{
    unsigned result = 0;
    for(const Job job : SOLDIER_JOBS)
        result += GetPlayer().GetInventory()[job];
    return result;
}

unsigned Population::GetWorkSpeed(const noFigure& worker) const
{
    const Dwelling* home = worker.GetHome() ? FindDwelling(worker.GetHome()) : nullptr;
    return home ? home->workSpeed : getActiveContent().GetPopulation()->GetWorkSpeed(0);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Bedürfnisse

unsigned Population::GetTemperature(const noBaseBuilding& building) const
{
    return static_cast<unsigned>(getMeasuresAt(world_, building.GetPos())[Measure::Temperature]);
}

MeasureValues Population::GetMeasures(const Dwelling& dwelling, const std::optional<unsigned> needIdx) const
{
    MeasureValues values = getMeasuresAt(world_, dwelling.building->GetPos());
    if(needIdx)
        values[Measure::Fulfilment] = static_cast<int>(dwelling.needs[*needIdx].GetFulfilment());
    values[Measure::Satisfaction] = static_cast<int>(dwelling.satisfaction);
    if(dwelling.HasBeds())
        values[Measure::Crowding] = static_cast<int>(dwelling.GetNumResidents() * 100u / GetNumBeds(dwelling));
    values[Measure::Unemployed] = static_cast<int>(unemployed_);
    values[Measure::Homeless] = static_cast<int>(withoutBed_);
    return values;
}

void Population::UpdateNeeds(Dwelling& dwelling)
{
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[i]];
        const MeasureValues values = GetMeasures(dwelling, i);
        dwelling.needs[i].amount = need.GetAmountAt(values);
        dwelling.needs[i].slots = need.GetNeededSlots(values);
    }
}

unsigned Population::GetAmountPerSettler(const Dwelling& dwelling, const unsigned needIdx) const
{
    return dwelling.needs[needIdx].amount;
}

int Population::GetNeededSlots(const Dwelling& dwelling, const unsigned needIdx) const
{
    return dwelling.needs[needIdx].slots;
}

int Population::GetPopulationFactor(const Dwelling& dwelling) const
{
    const Content& content = getActiveContent();
    const std::vector<Effect>& common = content.GetPopulation()->effects;
    const MeasureValues land = GetMeasures(dwelling);
    int64_t factor = combineEffects(common, EffectKind::Population, land);
    int64_t brake = combineEffects(common, EffectKind::GrowthBrake, land);
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[i]];
        const MeasureValues values = GetMeasures(dwelling, i);
        factor = (factor * combineEffects(need.effects, EffectKind::Population, values) + Curve::ONE / 2) / Curve::ONE;
        brake = (brake * combineEffects(need.effects, EffectKind::GrowthBrake, values) + Curve::ONE / 2) / Curve::ONE;
    }
    // Die Bremse nimmt nur vom Wachstum etwas weg. Beispiel: 1,25 mit 0,8 ist 1,2, noch einmal mit 0,8 ist 1,16
    if(factor > Curve::ONE)
        factor = Curve::ONE + ((factor - Curve::ONE) * brake + Curve::ONE / 2) / Curve::ONE;
    return static_cast<int>(factor);
}

std::vector<Population::FactorPart> Population::GetFactorParts(const Dwelling& dwelling) const
{
    const Content& content = getActiveContent();
    std::vector<FactorPart> result;
    const auto add = [&result](const std::string& title, const int factor, const bool isBrake) {
        if(factor != Curve::ONE)
            result.push_back({title, factor, isBrake});
    };
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[i]];
        const MeasureValues values = GetMeasures(dwelling, i);
        add(need.title, combineEffects(need.effects, EffectKind::Population, values), false);
        add(need.title, combineEffects(need.effects, EffectKind::GrowthBrake, values), true);
    }
    const MeasureValues land = GetMeasures(dwelling);
    for(const Effect& effect : content.GetPopulation()->effects)
    {
        if(effect.kind == EffectKind::Population || effect.kind == EffectKind::GrowthBrake)
            add(effect.title, effect.Get(land), effect.kind == EffectKind::GrowthBrake);
    }
    return result;
}

void Population::StartGame(const unsigned startWares)
{
    if(!usesPopulation(world_))
        return;
    nobHQ* hq = GetPlayer().GetHQ();
    Dwelling* home = hq ? FindDwelling(hq) : nullptr;
    if(!home)
        return;
    // Bauarbeiter und andere Berufe aus dem Startvorrat zählen mit, den Rest machen Siedler ohne Beruf aus
    const std::array<unsigned, 4>& start = getActiveContent().GetPopulation()->start;
    const unsigned wanted = start[std::min<std::size_t>(startWares, start.size() - 1u)];
    const unsigned have = home->GetNumIdle();
    if(have < wanted)
    {
        AddIdle(*home, Job::Helper, wanted - have);
        GetPlayer().IncreaseInventoryJob(Job::Helper, wanted - have);
    } else if(have > wanted)
    {
        const unsigned tooMany = std::min(have - wanted, home->GetNumIdle(Job::Helper));
        RemoveIdle(*home, Job::Helper, tooMany);
        GetPlayer().DecreaseInventoryJob(Job::Helper, tooMany);
    }
    startSettlers_ = home->GetNumResidents();
    startSoldiers_ = GetNumSoldiers();
}

void Population::Run(const unsigned gf)
{
    if(gf < nextRunGF_ || !usesPopulation(world_))
        return;
    nextRunGF_ = gf + INTERVAL;
    if(!startSettlers_)
    {
        startSettlers_ = GetNumSettlers();
        startSoldiers_ = GetNumSoldiers();
    }
    // Bei jedem Spieler zu einer anderen Zeit, damit nicht alle im selben GF rechnen (Nutzer 2026-12-30)
    constexpr unsigned BEDS_INTERVAL = INTERVAL * STEPS_PER_10_MINUTES;
    if(nextBedsGF_ == 0)
        nextBedsGF_ = gf + BEDS_INTERVAL * (playerId_ + 1u) / world_.GetNumPlayers();
    if(gf >= nextBedsGF_)
    {
        nextBedsGF_ += BEDS_INTERVAL;
        ImproveBeds();
    }
    const bool isNewSlice = stepsInSlice_ == STEPS_PER_10_MINUTES / NeedState::NUM_SLICES;
    stepsInSlice_ = isNewSlice ? 1u : stepsInSlice_ + 1u;

    SendStrandedHome();
    Rehouse();
    // Lager geben Siedler auch ohne diese Klasse her (Rekruten)
    for(const auto& dwelling : dwellings_)
        TrimFetchers(*dwelling);
    SendOnBreak();
    CountUnemployed(isNewSlice);
    unemployed_ = GetUnemployment();
    withoutBed_ = GetHomelessPercent();
    for(const auto& dwelling : dwellings_)
    {
        UpdateNeeds(*dwelling);
        Consume(*dwelling, isNewSlice);
        UpdateSatisfaction(*dwelling);
        ChangePopulation(*dwelling);
    }
    AddGarrisons();
    for(const auto& garrison : garrisons_)
    {
        UpdateNeeds(*garrison);
        Consume(*garrison, isNewSlice);
        UpdateSatisfaction(*garrison);
        KillSoldiers(*garrison);
    }
    ReportDeaths(gf);
    UpdateClaims();
    UpdateFairLimits();
    Supply();
    UpdateStaff();
    if(GetNumIdle() > 0)
        GetPlayer().FindWarehouseForAllJobs();
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
        wh->CheckRecruiting();
}

void Population::UpdateStaff()
{
    const unsigned releaseAfter = getActiveContent().GetPopulation()->releaseGFs;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(nobUsual* building : GetPlayer().GetBuildingRegister().GetBuildings(bld))
            building->UpdateStaff(releaseAfter);
    }
}

void Population::CountUnemployed(const bool isNewSlice)
{
    if(isNewSlice)
    {
        std::copy_backward(idleSum_.begin(), idleSum_.end() - 1, idleSum_.end());
        std::copy_backward(settlerSum_.begin(), settlerSum_.end() - 1, settlerSum_.end());
        idleSum_.front() = settlerSum_.front() = 0;
    }
    idleSum_.front() += GetNumIdle();
    settlerSum_.front() += GetNumSettlers();
}

unsigned Population::GetUnemployment() const
{
    // Je Minute der Anteil, davon das Mittel: Minuten, die es noch nicht gab, zählen mit 0 %
    uint64_t sum = 0;
    for(unsigned i = 0; i < idleSum_.size(); ++i)
        sum += settlerSum_[i] == 0 ? 0u : static_cast<uint64_t>(idleSum_[i]) * 10000u / settlerSum_[i];
    return static_cast<unsigned>((sum / idleSum_.size() + 50u) / 100u);
}

unsigned Population::GetHomelessPercent() const
{
    unsigned withoutBed = GetNumHomeless(), settlers = GetNumHomeless();
    for(const auto& dwelling : dwellings_)
    {
        const unsigned beds = GetNumBeds(*dwelling), residents = dwelling->GetNumResidents();
        settlers += residents;
        withoutBed += residents > beds ? residents - beds : 0u;
    }
    return settlers == 0 ? 0u : (withoutBed * 100u + settlers / 2u) / settlers;
}

MeasureValues Population::GetLandMeasures() const
{
    MeasureValues values = makeGoodMeasures();
    values[Measure::Unemployed] = static_cast<int>(unemployed_);
    values[Measure::Homeless] = static_cast<int>(withoutBed_);
    return values;
}

unsigned Population::GetSatisfactionPenalty() const
{
    return static_cast<unsigned>(std::max(
      0, -combineEffects(getActiveContent().GetPopulation()->effects, EffectKind::Satisfaction, GetLandMeasures())));
}

PopulationBalance Population::CalcBalance(const EconomySnapshot& snapshot) const
{
    const Content& content = getActiveContent();
    const GamePlayer& player = GetPlayer();
    const BuildingRegister& buildings = player.GetBuildingRegister();
    PopulationBalance result;
    result.freeSettlers = snapshot.freeSettlers;
    for(const auto job : helpers::enumRange<Job>())
        result.openJobs += snapshot.jobsWanted[job];
    for(const noBuildingSite* site : buildings.GetBuildingSites())
    {
        if(BuildingProperties::IsUsual(site->GetBuildingType()))
            ++result.siteJobs;
        if(const auto& dwelling = content.GetDwelling(site->GetBuildingType()))
            result.siteBeds += dwelling->beds;
    }
    // Rekruten: So viele, wie Plätze frei sind und wie die Waffen in den Lagern reichen
    unsigned soldiers = GetNumSoldiers();
    for(const nobBaseWarehouse* wh : buildings.GetStorehouses())
        soldiers += CountRecruitsComing(*wh);
    const unsigned places = GetNumSoldierPlaces();
    result.recruits = places > soldiers ? places - soldiers : 0u;
    for(const std::vector<GoodType>& wares : content.GetRecruitmentWares())
    {
        unsigned stock = 0;
        for(const GoodType good : wares)
            stock += snapshot.inWarehouses[good];
        result.recruits = std::min(result.recruits, stock);
    }
    result.withoutBed = GetNumHomeless();
    for(const auto& dwelling : dwellings_)
    {
        const unsigned beds = GetNumBeds(*dwelling);
        const unsigned residents = dwelling->GetNumResidents();
        result.freeBeds += GetNumFreeBeds(*dwelling);
        result.withoutBed += residents > beds ? residents - beds : 0u;
        // Neue Siedler bei dieser Versorgung: 8 Bewohner mal 1,25 sind 2 mehr
        result.births +=
          residents * static_cast<unsigned>(std::max(0, GetPopulationFactor(*dwelling) - Curve::ONE)) / 10u;
    }
    return result;
}

void Population::Consume(Dwelling& dwelling, const bool isNewSlice)
{
    const uint64_t consumers = dwelling.GetConsumers();
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        NeedState& state = dwelling.needs[i];
        const Need& need = needs[GetNeedsOf(dwelling)[i]];
        if(isNewSlice)
        {
            std::copy_backward(state.needed.begin(), state.needed.end() - 1, state.needed.end());
            std::copy_backward(state.used.begin(), state.used.end() - 1, state.used.end());
            state.needed.front() = state.used.front() = 0;
        }
        const auto needed = static_cast<uint32_t>(consumers * GetAmountPerSettler(dwelling, i) / 100u);
        if(needed == 0)
            continue;
        // Der Bedarf verteilt sich gleichmäßig auf die nötigen Plätze. Jede Ware verbraucht so viel, wie ihre Plätze
        // kosten. Reicht ihr Vorrat nur für die Hälfte, füllt sie nur die Hälfte ihrer Plätze
        const int slots = GetNeededSlots(dwelling, i);
        std::vector<uint32_t> parts(state.wares.size());
        std::vector<int> filled(state.wares.size());
        for(unsigned w = 0; w < state.wares.size(); ++w)
        {
            const NeedState::WareStock& entry = state.wares[w];
            const int wareSlots = entry.ware == GoodType::Nothing ? slots : need.GetSlots(entry.ware);
            const auto cost = static_cast<uint32_t>(std::max<uint64_t>(
              1, static_cast<uint64_t>(needed) * static_cast<unsigned>(wareSlots) / static_cast<unsigned>(slots)));
            parts[w] = std::min(cost, entry.stock);
            filled[w] = static_cast<int>(static_cast<uint64_t>(wareSlots) * parts[w] / cost);
        }
        int64_t sum = 0;
        for(const unsigned w : chooseSlotWares(filled, slots))
        {
            state.wares[w].stock -= parts[w];
            sum += filled[w];
        }
        helpers::erase_if(state.wares,
                          [](const NeedState::WareStock& entry) { return entry.stock == 0 && entry.incoming == 0; });
        state.needed.front() += needed;
        state.used.front() +=
          static_cast<uint32_t>(static_cast<uint64_t>(needed) * static_cast<uint64_t>(std::min<int64_t>(sum, slots))
                                / static_cast<unsigned>(slots));
    }
}

void Population::UpdateSatisfaction(Dwelling& dwelling)
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    uint64_t sum = 0, weights = 0;
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const unsigned weight = needs[GetNeedsOf(dwelling)[i]].weight;
        sum += static_cast<uint64_t>(weight) * dwelling.needs[i].GetFulfilment();
        weights += weight;
    }
    unsigned result = weights == 0 ? 100u : static_cast<unsigned>((sum + weights / 2u) / weights);
    // Überbelegung
    const unsigned residents = dwelling.GetNumResidents(), beds = dwelling.HasBeds() ? GetNumBeds(dwelling) : 0u;
    if(residents > beds)
        result = result * beds / residents;
    // Zuschläge und Abzüge, zum Beispiel Luxus oder Arbeitslose im ganzen Land
    const PopulationRules& rules = *getActiveContent().GetPopulation();
    int points = combineEffects(rules.effects, EffectKind::Satisfaction, GetMeasures(dwelling));
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
        points +=
          combineEffects(needs[GetNeedsOf(dwelling)[i]].effects, EffectKind::Satisfaction, GetMeasures(dwelling, i));
    dwelling.satisfaction = static_cast<unsigned>(std::clamp(static_cast<int>(result) + points, 0, 100));
    int64_t speed = combineEffects(rules.effects, EffectKind::WorkSpeed, GetMeasures(dwelling));
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        speed =
          speed
          * combineEffects(needs[GetNeedsOf(dwelling)[i]].effects, EffectKind::WorkSpeed, GetMeasures(dwelling, i))
          / Curve::ONE;
    }
    dwelling.workSpeed = static_cast<unsigned>((std::max<int64_t>(0, speed) + 5) / 10);
}

void Population::ChangePopulation(Dwelling& dwelling)
{
    static constexpr auto SETTLER = static_cast<int32_t>(UNIT);
    // Aus N Bewohnern werden in 10 Minuten N mal Faktor: je Rechnung ein 120stel des Unterschieds. Neue Siedler bringen
    // nur Siedler, sterben kann jeder, der hier isst, auch die Soldaten im Hauptquartier
    const int factor = GetPopulationFactor(dwelling);
    const unsigned people = dwelling.GetNumResidents() + (factor < Curve::ONE ? dwelling.GetNumSoldiers() : 0u);
    if(people == 0)
    {
        dwelling.change = 0;
        return;
    }
    const int perPerson = (factor - Curve::ONE) * (SETTLER / Curve::ONE / static_cast<int>(STEPS_PER_10_MINUTES));
    dwelling.change += static_cast<int32_t>(people) * perPerson;
    while(dwelling.change >= SETTLER)
    {
        dwelling.change -= SETTLER;
        AddNewSettler(dwelling);
    }
    while(dwelling.change <= -SETTLER)
    {
        if(!KillOne(dwelling, GetDeadliestNeed(dwelling)))
        {
            // Beim nächsten Mal
            dwelling.change = -SETTLER;
            break;
        }
        dwelling.change += SETTLER;
    }
}

void Population::AddNewSettler(Dwelling& dwelling)
{
    ++numBorn_;
    GetPlayer().IncreaseInventoryJob(Job::Helper, 1);
    GetPlayer().CountHelpersCreated(1);
    AddIdle(dwelling, Job::Helper, 1);
    // Ist hier kein Bett mehr frei, zieht er in das nächste freie. Gibt es keins, bleibt er
    if(dwelling.GetNumResidents() + GetReservedBeds(dwelling) <= GetNumBeds(dwelling) || !HasFreeBeds())
        return;
    Dwelling* target = FindNearest(*dwelling.building, [&](const Dwelling& entry) {
        return &entry != &dwelling && entry.estate == dwelling.estate && GetNumFreeBeds(entry) > 0;
    });
    if(target)
        MoveIdle(dwelling, Job::Helper, *target);
}

unsigned Population::GetDeadliestNeed(const Dwelling& dwelling) const
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = GetNeedsOf(dwelling);
    unsigned result = needIds.front();
    int lowest = std::numeric_limits<int>::max();
    for(unsigned i = 0; i < needIds.size(); ++i)
    {
        const int factor = combineEffects(needs[needIds[i]].effects, EffectKind::Population, GetMeasures(dwelling, i));
        if(factor < lowest)
        {
            lowest = factor;
            result = needIds[i];
        }
    }
    return result;
}

std::optional<unsigned> Population::GetGFsToNextSettler(const Dwelling& dwelling) const
{
    const int64_t perStep = static_cast<int64_t>(dwelling.GetNumResidents())
                            * (GetPopulationFactor(dwelling) - Curve::ONE) * (UNIT / Curve::ONE / STEPS_PER_10_MINUTES);
    if(perStep <= 0)
        return std::nullopt;
    const int64_t missing = std::max<int64_t>(0, static_cast<int64_t>(UNIT) - dwelling.change);
    return static_cast<unsigned>((missing + perStep - 1) / perStep) * INTERVAL;
}

std::optional<unsigned> Population::GetGFsToNextDeath(const Dwelling& dwelling) const
{
    const int64_t perStep = static_cast<int64_t>(dwelling.GetNumResidents() + dwelling.GetNumSoldiers())
                            * (Curve::ONE - GetPopulationFactor(dwelling)) * (UNIT / Curve::ONE / STEPS_PER_10_MINUTES);
    if(perStep <= 0)
        return std::nullopt;
    const int64_t missing = std::max<int64_t>(0, static_cast<int64_t>(UNIT) + dwelling.change);
    return static_cast<unsigned>((missing + perStep - 1) / perStep) * INTERVAL;
}

bool Population::KillOne(Dwelling& dwelling, const unsigned need)
{
    // Zuerst, wer keine Arbeit hat (Kinder, Alte), dann die Soldaten im Hauptquartier, dann Träger, zuletzt die anderen
    // Arbeiter (Nutzer 2027-01-01: „erst Arbeitslose, dann Soldaten und dann der Rest“). Vom 2026-12-30 bis dahin
    // starben Soldaten vor allen Siedlern
    std::optional<Job> victim;
    if(dwelling.GetNumIdle(Job::Helper) > 0)
        victim = Job::Helper;
    else if(dwelling.GetNumIdle() > 0)
    {
        for(const auto job : helpers::enumRange<Job>())
        {
            if(dwelling.GetNumIdle(job) > 0)
            {
                victim = job;
                break;
            }
        }
    }
    if(victim)
    {
        RemoveIdle(dwelling, *victim, 1);
        GetPlayer().DecreaseInventoryJob(*victim, 1);
        // Sein Werkzeug geht mit ihm verloren
        TakeJobTool(*victim);
    } else
    {
        nobBaseWarehouse* const warehouse = dwelling.GetWarehouse();
        if(warehouse && dwelling.GetNumSoldiers() > 0 && warehouse->LoseSoldier())
        {
            CountDead(dwelling, need, true);
            return true;
        }
        bool found = false;
        for(noFigure* figure : std::vector<noFigure*>(dwelling.away))
        {
            if(auto* porter = dynamic_cast<nofPorter*>(figure); porter && porter->DieAtWork())
            {
                found = true;
                break;
            }
        }
        for(noFigure* figure : std::vector<noFigure*>(dwelling.away))
        {
            if(found)
                break;
            if(auto* worker = dynamic_cast<nofBuildingWorker*>(figure))
                found = worker->DieAtWork();
        }
        // Alle sind gerade unterwegs oder mitten in der Arbeit: beim nächsten Mal
        if(!found)
            return false;
    }
    CountDead(dwelling, need, false);
    return true;
}

void Population::CountDead(const Dwelling& dwelling, const unsigned need, const bool isSoldier)
{
    ++numDead_[need];
    if(isSoldier)
    {
        ++numDeadSoldiers_;
        ++newDeadSoldiers_[need];
    } else
        ++newDead_[need];
    deathPlace_[need] = dwelling.building->GetPos();
}

void Population::ReportDeaths(const unsigned gf)
{
    if(lastReportGF_ > 0 && gf < lastReportGF_ + REPORT_GFS)
        return;
    for(unsigned need = 0; need < newDead_.size(); ++need)
    {
        // „2 settlers and 1 soldier died of hunger.“
        std::string dead;
        const auto add = [&dead](const unsigned num, const std::string& who) {
            if(num > 0)
                dead += (dead.empty() ? "" : " and ") + std::to_string(num) + " " + who + (num == 1 ? "" : "s");
        };
        add(newDead_[need], "settler");
        add(newDeadSoldiers_[need], "soldier");
        if(dead.empty())
            continue;
        const std::string text = dead + " " + getActiveContent().GetNeeds()[need].deathText + ".";
        GetPlayer().SendPostMessage(std::make_unique<PostMsg>(gf, text, PostCategory::Economy, deathPlace_[need]));
        newDead_[need] = newDeadSoldiers_[need] = 0;
        lastReportGF_ = gf;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Versorgung

unsigned Population::GetMaxFetchers(const Dwelling& dwelling) const
{
    return (dwelling.GetNumIdle() + 1u) / 2u;
}

std::optional<unsigned> Population::GetWaterDistance(const Dwelling& dwelling) const
{
    if(dwelling.waterRoute.empty())
        return std::nullopt;
    return static_cast<unsigned>(dwelling.waterRoute.size());
}

std::optional<unsigned> Population::GetStoreDistance(const Dwelling& dwelling) const
{
    if(dwelling.GetWarehouse())
        return 0u;
    const noFlag* flag = dwelling.building->GetFlag();
    const auto distance = flag ? GetPlayer().GetHaulage().GetWarehouseDistance(GetPlayer(), *flag) : std::nullopt;
    // Von der Tür zur Fahne ist es 1 Knoten mehr
    if(!distance || *distance + 1u > getActiveContent().GetPopulation()->fetchDistance)
        return std::nullopt;
    return *distance + 1u;
}

uint32_t Population::GetPartsOf(const Need& need, const GoodType ware)
{
    return need.GetGives(ware) * PARTS_PER_HUNDREDTH;
}

uint64_t Population::GetWantedStock(const Dwelling& dwelling, const unsigned needIdx) const
{
    const uint64_t steps =
      getActiveContent().GetPopulation()->homeMinutes * STEPS_PER_10_MINUTES / NeedState::NUM_SLICES;
    return dwelling.GetConsumers() * GetAmountPerSettler(dwelling, needIdx) * steps / 100u;
}

uint64_t Population::GetMissingStock(const Dwelling& dwelling, const unsigned needIdx) const
{
    const int slots = GetNeededSlots(dwelling, needIdx);
    const int missingSlots = slots - GetCoveredSlots(dwelling, needIdx);
    if(missingSlots <= 0)
        return 0;
    uint64_t result =
      GetWantedStock(dwelling, needIdx) * static_cast<unsigned>(missingSlots) / static_cast<unsigned>(slots);
    for(const NeedState::WareStock& entry : dwelling.needs[needIdx].wares)
    {
        if(!HasEnoughOf(dwelling, needIdx, entry.ware))
            result -= std::min(result, static_cast<uint64_t>(entry.stock) + entry.incoming);
    }
    return result;
}

bool Population::HasEnoughOf(const Dwelling& dwelling, const unsigned needIdx, const GoodType ware) const
{
    const NeedState::WareStock* entry = dwelling.needs[needIdx].FindWare(ware);
    if(!entry)
        return false;
    const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    const uint64_t needed = GetWantedStock(dwelling, needIdx);
    // So viel verbrauchen allein die Plätze dieser Ware
    const auto slots = static_cast<unsigned>(GetNeededSlots(dwelling, needIdx));
    const unsigned wareSlots = ware == GoodType::Nothing ? slots : static_cast<unsigned>(need.GetSlots(ware));
    return static_cast<uint64_t>(entry->stock) + entry->incoming > needed * wareSlots / slots;
}

int Population::GetCoveredSlots(const Dwelling& dwelling, const unsigned needIdx) const
{
    const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    int result = 0;
    for(const NeedState::WareStock& entry : dwelling.needs[needIdx].wares)
    {
        if(HasEnoughOf(dwelling, needIdx, entry.ware))
            result += entry.ware == GoodType::Nothing ? GetNeededSlots(dwelling, needIdx) : need.GetSlots(entry.ware);
    }
    return result;
}

bool Population::NeedsMore(const Dwelling& dwelling, const unsigned needIdx) const
{
    return dwelling.GetConsumers() > 0 && GetAmountPerSettler(dwelling, needIdx) > 0
           && GetCoveredSlots(dwelling, needIdx) < GetNeededSlots(dwelling, needIdx);
}

bool Population::MayTake(const Dwelling& dwelling, const unsigned needIdx, const GoodType ware, const bool take)
{
    // Ohne Guthaben nur, wo sonst bald jemand stirbt. Testpartie 2027-01-01: Im Hauptquartier lagen 4 Nahrung, und
    // seine 69 Siedler verhungerten, weil besser versorgte Häuser anderswo das Guthaben aller Haushalte verbrauchten
    InputDistribution& inputs = GetPlayer().GetWareDistribution().GetInputs();
    const unsigned need = GetNeedsOf(dwelling)[needIdx];
    return inputs.TakeForHousehold(world_, dwelling.estate, need, ware, take, false)
           || (GetRank(dwelling, needIdx).isDying
               && inputs.TakeForHousehold(world_, dwelling.estate, need, ware, take, true));
}

void Population::AddToStock(Dwelling& dwelling, const GoodType ware)
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        if(const uint32_t parts = GetPartsOf(needs[GetNeedsOf(dwelling)[i]], ware))
            dwelling.needs[i].GetWare(ware).stock += parts;
    }
}

void Population::ReturnEmpties(const Dwelling& dwelling, const Need& need, nobBaseWarehouse* const warehouse)
{
    if(need.returns == GoodType::Nothing)
        return;
    const auto idx = static_cast<unsigned>(&need - getActiveContent().GetNeeds().data());
    savedReturns_[idx] += need.returnAmount;
    if(savedReturns_[idx] >= 100u)
    {
        savedReturns_[idx] -= 100u;
        // In der Art, die die Brunnen des Spielers benutzen (WoodenBucket oder Calabash)
        const GoodType ware =
          getReturnedWare(world_, dwelling.building->GetPlayer(), need.returns, dwelling.building->GetObjId());
        if(warehouse)
            warehouse->AddToInventory(GoodCounts::make(ware, 1), true, WareSource::Returned);
        else
            ReturnTools(*dwelling.building, {ware});
    }
}

void Population::SupplyFromOwnStore(Dwelling& dwelling, const unsigned needIdx)
{
    nobBaseWarehouse& wh = *dwelling.GetWarehouse();
    const unsigned needId = GetNeedsOf(dwelling)[needIdx];
    const Need& need = getActiveContent().GetNeeds()[needId];
    for(unsigned i = 0; i < MAX_FROM_OWN_STORE; ++i)
    {
        const GoodType ware = FindWareFor(dwelling, needIdx, wh, std::numeric_limits<unsigned>::max());
        if(ware == GoodType::Nothing)
            return;
        MayTake(dwelling, needIdx, ware, true);
        wh.TakeWares(ware, 1, WareUse::Household);
        AddToStock(dwelling, ware);
        ReturnEmpties(dwelling, need, &wh);
    }
}

bool Population::KeepOwnProduct(const noBaseBuilding& building, const GoodType good)
{
    Dwelling* dwelling = FindDwelling(&building);
    if(!dwelling || dwelling->GetNumResidents() == 0)
        return false;
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    for(unsigned i = 0; i < needIds.size(); ++i)
    {
        const Need& need = getActiveContent().GetNeeds()[needIds[i]];
        if(need.GetGives(good) == 0 || !NeedsMore(*dwelling, i) || HasMoreThanOthers(*dwelling, i)
           || HasEnoughOf(*dwelling, i, good) || !MayTake(*dwelling, i, good, false))
            continue;
        MayTake(*dwelling, i, good, true);
        AddToStock(*dwelling, good);
        ReturnEmpties(*dwelling, need, nullptr);
        return true;
    }
    return false;
}

GoodType Population::FindWareFor(const Dwelling& dwelling, const unsigned needIdx, const noRoadNode& source,
                                 const unsigned maxVolume)
{
    if(!NeedsMore(dwelling, needIdx) || HasMoreThanOthers(dwelling, needIdx))
        return GoodType::Nothing;
    const Content& content = getActiveContent();
    const unsigned need = GetNeedsOf(dwelling)[needIdx];
    const int missing = GetNeededSlots(dwelling, needIdx) - GetCoveredSlots(dwelling, needIdx);
    GoodType best = GoodType::Nothing;
    std::pair<int, int> bestRank;
    for(const Need::Satisfier& entry : content.GetNeeds()[need].satisfiers)
    {
        // Zuerst, was die fehlenden Plätze ganz füllt, dann mit den wenigsten überzähligen
        const std::pair<int, int> rank(std::max(0, missing - entry.slots), std::max(0, entry.slots - missing));
        if((best != GoodType::Nothing && rank >= bestRank) || getNumFreeWares(source, entry.ware) == 0
           || content.GetVolume(entry.ware) > maxVolume || HasEnoughOf(dwelling, needIdx, entry.ware)
           || !MayTake(dwelling, needIdx, entry.ware, false))
            continue;
        best = entry.ware;
        bestRank = rank;
    }
    return best != GoodType::Nothing && IsKeptForOthers(dwelling, needIdx, source) ? GoodType::Nothing : best;
}

void Population::UpdateFairLimits()
{
    /// So viel darf ein Haushalt über dem Mittel liegen
    constexpr unsigned MAX_DIFFERENCE = 20;
    /// Wer weniger hat, bekommt offenbar nichts
    constexpr unsigned MIN_FULFILMENT = 10;
    std::vector<uint64_t> needed(fairLimit_.size()), used(fairLimit_.size());
    for(const auto* dwellings : {&dwellings_, &garrisons_})
    {
        for(const auto& dwelling : *dwellings)
        {
            for(unsigned i = 0; i < dwelling->needs.size(); ++i)
            {
                const NeedState& state = dwelling->needs[i];
                if(state.GetFulfilment() < MIN_FULFILMENT)
                    continue;
                const unsigned need = GetNeedsOf(*dwelling)[i];
                needed[need] = std::accumulate(state.needed.begin(), state.needed.end(), needed[need]);
                used[need] = std::accumulate(state.used.begin(), state.used.end(), used[need]);
            }
        }
    }
    for(unsigned need = 0; need < fairLimit_.size(); ++need)
    {
        const uint64_t average = needed[need] > 0 ? used[need] * 100u / needed[need] : 100u;
        fairLimit_[need] = static_cast<unsigned>(average) + MAX_DIFFERENCE;
        if(missingForDying_[need] > 0)
            fairLimit_[need] = std::min(fairLimit_[need], WELL_SUPPLIED);
    }
}

bool Population::HasMoreThanOthers(const Dwelling& dwelling, const unsigned needIdx) const
{
    return dwelling.needs[needIdx].GetFulfilment() > fairLimit_[GetNeedsOf(dwelling)[needIdx]];
}

bool Population::Rank::ComesBefore(const Rank& rhs) const
{
    if(isDying != rhs.isDying)
        return isDying;
    if(isDying && victim != rhs.victim)
        return victim < rhs.victim;
    return supply < rhs.supply;
}

std::pair<uint64_t, uint64_t> Population::GetNextStock(const Dwelling& dwelling, const unsigned needIdx) const
{
    const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    const uint64_t needed =
      dwelling.GetConsumers() * GetAmountPerSettler(dwelling, needIdx) * STEPS_PER_10_MINUTES / 100u;
    const auto slots = static_cast<unsigned>(GetNeededSlots(dwelling, needIdx));
    uint64_t have = 0;
    for(const NeedState::WareStock& entry : dwelling.needs[needIdx].wares)
    {
        const unsigned wareSlots =
          entry.ware == GoodType::Nothing ? slots : static_cast<unsigned>(need.GetSlots(entry.ware));
        have += std::min(static_cast<uint64_t>(entry.stock) + entry.incoming, needed * wareSlots / slots);
    }
    return {std::min(have, needed), needed};
}

Population::Rank Population::GetRank(const Dwelling& dwelling, const unsigned needIdx) const
{
    const auto [have, needed] = GetNextStock(dwelling, needIdx);
    const unsigned next = needed == 0 ? 100u : static_cast<unsigned>(have * 100u / needed);
    Rank result;
    result.supply = static_cast<uint8_t>((std::min(100u, dwelling.needs[needIdx].GetFulfilment()) + next) / 2u);
    // Unter 50 % sterben Leute (popgrowth in population.lua), und bis eine Ware da ist, sinkt die Erfüllung weiter
    MeasureValues values = GetMeasures(dwelling, needIdx);
    values[Measure::Fulfilment] = std::max(0, values[Measure::Fulfilment] - DYING_MARGIN);
    const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    result.isDying = have < needed && combineEffects(need.effects, EffectKind::Population, values) < Curve::ONE;
    result.victim = dwelling.GetNumIdle() > 0     ? Rank::Victim::Unemployed :
                    dwelling.GetNumSoldiers() > 0 ? Rank::Victim::Soldier :
                                                    Rank::Victim::Worker;
    return result;
}

void Population::UpdateClaims()
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(auto& claims : claims_)
        claims.clear();
    for(const auto* list : {&dwellings_, &garrisons_})
    {
        for(const auto& dwelling : *list)
        {
            if(dwelling->GetConsumers() == 0)
                continue;
            const nobBaseWarehouse* store = dwelling->GetWarehouse();
            // Lagerträger bringen den Soldaten ihre Waren, Siedler gehen nur fetchDistance weit
            if(!store && (dwelling->GetMilitary() || GetStoreDistance(*dwelling)))
                store = GetPlayer().GetHaulage().GetWarehouseNear(GetPlayer(), *dwelling->building->GetFlag());
            if(!store)
                continue;
            for(unsigned i = 0; i < dwelling->needs.size(); ++i)
            {
                const unsigned needId = GetNeedsOf(*dwelling)[i];
                if(needs[needId].drink > 0 && dwelling->isWaterKnown)
                    continue;
                const auto [have, needed] = GetNextStock(*dwelling, i);
                if(have >= needed)
                    continue;
                claims_[needId].push_back({dwelling->building->GetPos(), store->GetPos(),
                                           static_cast<uint32_t>(needed - have), GetRank(*dwelling, i)});
            }
        }
    }
    for(unsigned needId = 0; needId < needs.size(); ++needId)
    {
        uint64_t dying = 0;
        for(const Claim& claim : claims_[needId])
        {
            // Abgeschnittenen kann niemand etwas bringen: Für sie muss auch niemand sparen
            if(claim.rank.isDying && IsConnectedToOthers(*world_.GetSpecObj<nobBaseWarehouse>(claim.store)))
                dying += claim.amount;
        }
        missingForDying_[needId] = 0;
        if(dying == 0)
            continue;
        uint64_t available = 0;
        for(const Need::Satisfier& entry : needs[needId].satisfiers)
        {
            for(const nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
                available +=
                  static_cast<uint64_t>(wh->GetNumRealWares(entry.ware)) * GetPartsOf(needs[needId], entry.ware);
        }
        for(const Ware* ware : GetPlayer().GetWares())
        {
            if(needs[needId].GetGives(ware->type) > 0 && ware->GetGoal()
               && nobBaseWarehouse::isStorehouseGOT(ware->GetGoal()->GetGOT())
               && (!ware->GetOrderedFor().isValid() || IsForDyingHome(*ware)))
                available += GetPartsOf(needs[needId], ware->type);
        }
        if(dying > available)
            missingForDying_[needId] =
              static_cast<uint32_t>(std::min<uint64_t>(dying - available, std::numeric_limits<uint32_t>::max()));
    }
}

bool Population::IsConnectedToOthers(const nobBaseWarehouse& store) const
{
    return GetPlayer().FindWarehouse(
             store, WarehouseFilter([&store](const nobBaseWarehouse& other) { return &other != &store; }), false, true)
           != nullptr;
}

bool Population::IsInNeed(const Dwelling& dwelling, const unsigned needIdx) const
{
    return dwelling.needs[needIdx].GetFulfilment() < WELL_SUPPLIED;
}

bool Population::IsKeptForOthers(const Dwelling& dwelling, const unsigned needIdx, const noRoadNode& source) const
{
    const unsigned needId = GetNeedsOf(dwelling)[needIdx];
    const bool isFlag = source.GetGOT() == GO_Type::Flag;
    const nobBaseWarehouse* store = isFlag ? GetPlayer().GetHaulage().GetWarehouseNear(GetPlayer(), source) :
                                             static_cast<const nobBaseWarehouse*>(&source);
    if(!store)
        return false;
    const Rank rank = GetRank(dwelling, needIdx);
    uint64_t claimed = 0;
    for(const Claim& claim : claims_[needId])
    {
        if(claim.home != dwelling.building->GetPos() && claim.store == store->GetPos() && claim.rank.ComesBefore(rank))
            claimed += claim.amount;
    }
    if(claimed == 0)
        return false;
    const Need& need = getActiveContent().GetNeeds()[needId];
    uint64_t available = 0;
    for(const Need::Satisfier& entry : need.satisfiers)
    {
        const unsigned num = getNumFreeWares(*store, entry.ware) + (isFlag ? getNumFreeWares(source, entry.ware) : 0u);
        available += static_cast<uint64_t>(num) * GetPartsOf(need, entry.ware);
    }
    // Nimmt er ein Stück, reicht der Rest noch für sie
    return available < claimed + UNIT;
}

std::vector<const noFlag*> Population::FindFlagsWithWares() const
{
    std::vector<const noFlag*> result;
    std::unordered_set<const noRoadNode*> known;
    for(const Ware* ware : GetPlayer().GetWares())
    {
        if(ware->IsLostWare() && ware->IsWaitingAtFlag() && known.insert(ware->GetLocation()).second)
            result.push_back(static_cast<const noFlag*>(ware->GetLocation()));
    }
    return result;
}

std::pair<noRoadNode*, unsigned> Population::FindSource(const Dwelling& dwelling, const unsigned needIdx,
                                                        const std::vector<const noFlag*>& flags)
{
    const unsigned capacity = getActiveContent().GetTransport().capacity;
    const unsigned maxDistance = getActiveContent().GetPopulation()->fetchDistance;
    std::unordered_set<const noRoadNode*> sources;
    const auto add = [&](const noRoadNode& node) {
        // Der Weg über die Straßen ist nie kürzer als die Luftlinie
        if(world_.CalcDistance(dwelling.building->GetPos(), node.GetPos()) <= maxDistance
           && FindWareFor(dwelling, needIdx, node, capacity) != GoodType::Nothing)
            sources.insert(&node);
    };
    for(const nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        if(wh != dwelling.building)
            add(*wh);
    }
    for(const noFlag* flag : flags)
        add(*flag);
    std::pair<noRoadNode*, unsigned> result(nullptr, 0u);
    if(sources.empty())
        return result;
    GameWorld& world = world_;
    world.GetRoadPathFinder().Explore({dwelling.building}, maxDistance,
                                      [&](const noRoadNode& node, const unsigned length) {
                                          if(sources.count(&node) == 0)
                                              return false;
                                          result = {const_cast<noRoadNode*>(&node), length};
                                          return true;
                                      });
    return result;
}

Errand Population::PlanWares(Dwelling& dwelling, const unsigned needIdx, noRoadNode& source)
{
    const Content& content = getActiveContent();
    const std::vector<unsigned>& needIds = GetNeedsOf(dwelling);
    const unsigned capacity = content.GetTransport().capacity;
    // Seine Ladung: zuerst dieses Bedürfnis, dann die anderen
    Errand errand;
    errand.need = needIds[needIdx];
    errand.source = source.GetPos();
    unsigned volume = 0;
    for(unsigned n = 0; n < dwelling.needs.size(); ++n)
    {
        const unsigned idx = n == 0 ? needIdx : n <= needIdx ? n - 1u : n;
        while(true)
        {
            const GoodType ware = FindWareFor(dwelling, idx, source, capacity - volume);
            if(ware == GoodType::Nothing)
                break;
            MayTake(dwelling, idx, ware, true);
            if(source.GetGOT() == GO_Type::Flag)
            {
                const auto& wares = static_cast<const noFlag&>(source).GetWares();
                const auto it = helpers::find_if(
                  wares, [ware](const auto& entry) { return entry->type == ware && entry->IsLostWare(); });
                (*it)->SetForHome(true);
            } else
                static_cast<nobBaseWarehouse&>(source).TakeWares(ware, 1, WareUse::Household);
            volume += content.GetVolume(ware);
            errand.wares.push_back(ware);
            for(unsigned i = 0; i < dwelling.needs.size(); ++i)
            {
                if(const uint32_t parts = GetPartsOf(content.GetNeeds()[needIds[i]], ware))
                    dwelling.needs[i].GetWare(ware).incoming += parts;
            }
        }
    }
    RTTR_Assert(!errand.wares.empty());
    return errand;
}

Errand Population::PlanDrinking(Dwelling& dwelling, const unsigned needIdx)
{
    Errand errand;
    errand.need = GetNeedsOf(dwelling)[needIdx];
    errand.isDrinking = true;
    errand.waterRoute = dwelling.waterRoute;
    dwelling.needs[needIdx].GetWare(GoodType::Nothing).incoming +=
      getActiveContent().GetNeeds()[errand.need].drink * PARTS_PER_HUNDREDTH;
    return errand;
}

std::optional<Errand> Population::ChooseErrand(Dwelling& dwelling, const unsigned needIdx,
                                               const std::vector<const noFlag*>& flags)
{
    if(!NeedsMore(dwelling, needIdx))
        return std::nullopt;
    const Content& content = getActiveContent();
    const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    // Er geht auf Straßen, also zählt der Weg über die Straßen (Nutzer 2026-12-28). Auch wer im Hauptquartier wohnt,
    // geht los, wenn in seinem Lager nichts mehr liegt (SupplyFromOwnStore)
    const auto [source, distance] = FindSource(dwelling, needIdx, flags);
    bool drinks = need.drink > 0 && dwelling.isWaterKnown;
    if(drinks && source)
    {
        // Was bringt mehr je Zeit: ein Gang zu den Waren oder ans Ufer?
        const auto getCost = [](const uint64_t gfs, const unsigned gives) { return gfs * 100u / gives; };
        const uint64_t drinkCost =
          getCost(2u * dwelling.waterRoute.size() * WALK_GFS + content.GetPopulation()->drinkGFs, need.drink);
        drinks = getCost(2u * distance * WALK_GFS, need.satisfiers.front().gives) >= drinkCost;
    }
    if(drinks)
        return PlanDrinking(dwelling, needIdx);
    if(source)
        return PlanWares(dwelling, needIdx, *source);
    return std::nullopt;
}

void Population::SendFetcher(Dwelling& dwelling, Errand errand)
{
    // Zuerst jemand ohne Beruf
    Job job = Job::Helper;
    if(GetNumAvailable(dwelling, job) == 0)
    {
        for(const auto other : helpers::enumRange<Job>())
        {
            if(GetNumAvailable(dwelling, other) > 0)
            {
                job = other;
                break;
            }
        }
    }
    auto& villager =
      world_.AddFigure(dwelling.building->GetPos(),
                       std::make_unique<nofVillager>(job, static_cast<unsigned char>(playerId_), *dwelling.building));
    dwelling.fetchers.push_back(&villager);
    villager.StartErrand(std::move(errand));
}

std::optional<Errand> Population::TakeErrand(const nofVillager& villager)
{
    /// Reicht der Vorrat mit allem, was unterwegs ist, nicht so viele Minuten, schaffen es die ohne Arbeit nicht allein
    constexpr unsigned HELP_MINUTES = 5;
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return std::nullopt;
    const bool hasIdle = dwelling->GetNumIdle() > 0;
    std::vector<unsigned> needIdxs(dwelling->needs.size());
    std::iota(needIdxs.begin(), needIdxs.end(), 0u);
    helpers::erase_if(needIdxs, [&](const unsigned idx) {
        return !NeedsMore(*dwelling, idx) || (hasIdle && GetUrgency(*dwelling, idx).first >= HELP_MINUTES);
    });
    std::stable_sort(needIdxs.begin(), needIdxs.end(), [&](const unsigned lhs, const unsigned rhs) {
        return GetUrgency(*dwelling, lhs) < GetUrgency(*dwelling, rhs);
    });
    const std::vector<const noFlag*> flags = FindFlagsWithWares();
    for(const unsigned idx : needIdxs)
    {
        if(auto errand = ChooseErrand(*dwelling, idx, flags))
            return errand;
    }
    // Seinem Haus fehlt nichts, was er holen könnte
    return hasIdle ? std::nullopt : ChooseDelivery(*dwelling);
}

void Population::OrderFromFar(const Dwelling& dwelling, const unsigned needIdx, const unsigned maxOrders)
{
    if(!NeedsMore(dwelling, needIdx) || HasMoreThanOthers(dwelling, needIdx))
        return;
    const unsigned needId = GetNeedsOf(dwelling)[needIdx];
    const Need& need = getActiveContent().GetNeeds()[needId];
    Haulage& haulage = GetPlayer().GetHaulage();
    // Nur so viel, wie ihm fehlt (T121, F-294, Nutzer 2027-01-01). Beispiel: 8 Bewohner brauchen 3,6 Nahrung für 15
    // Minuten und haben noch 1. Sind 3 Fish auf dem Weg in das Lager daneben, bestellt es keinen weiteren
    const uint64_t missing = GetMissingStock(dwelling, needIdx);
    uint64_t coming = 0;
    for(const GoodType ware : haulage.GetWaresForHome(GetPlayer(), *dwelling.building))
        coming += GetPartsOf(need, ware);
    std::vector<GoodType> wares;
    for(const Need::Satisfier& entry : need.satisfiers)
    {
        if(!HasEnoughOf(dwelling, needIdx, entry.ware) && MayTake(dwelling, needIdx, entry.ware, false))
            wares.push_back(entry.ware);
    }
    // Was dort für andere liegen bleibt, schickt ein Lager nicht weg
    OrderLimits limits;
    limits.isWarehouseAllowed = [&](const nobBaseWarehouse& wh) { return !IsKeptForOthers(dwelling, needIdx, wh); };
    for(unsigned num = 0; num < maxOrders && coming < missing; ++num)
    {
        const std::optional<GoodType> ware = haulage.SupplyHome(GetPlayer(), wares, *dwelling.building, limits);
        if(!ware)
            return;
        coming += GetPartsOf(need, *ware);
    }
}

void Population::UpdateWater(Dwelling& dwelling)
{
    GameWorld& world = world_;
    const unsigned gf = world.GetEvMgr().GetCurrentGF();
    if(dwelling.isWaterKnown || gf < dwelling.nextWaterSearchGF)
        return;
    dwelling.nextWaterSearchGF = gf + WATER_SEARCH_GFS;
    dwelling.waterRoute.clear();
    // Breitensuche von der Fahne aus: der nächste Uferknoten, zu dem man laufen kann
    const PathConditionHuman condition(world);
    const MapPoint start = dwelling.building->GetFlagPos();
    const unsigned maxDistance = getActiveContent().GetPopulation()->fetchDistance;
    struct Step
    {
        MapPoint pt;
        unsigned previous;
        Direction dir;
        unsigned distance;
    };
    std::vector<Step> steps = {{start, 0, Direction::SouthEast, 0}};
    std::vector<bool> visited(world.GetWidth() * static_cast<std::size_t>(world.GetHeight()), false);
    visited[world.GetIdx(start)] = true;
    for(unsigned i = 0; i < steps.size(); ++i)
    {
        const Step cur = steps[i];
        if(hasFreshWater(world, cur.pt))
        {
            for(unsigned j = i; j != 0; j = steps[j].previous)
                dwelling.waterRoute.push_back(steps[j].dir);
            dwelling.waterRoute.push_back(Direction::SouthEast);
            std::reverse(dwelling.waterRoute.begin(), dwelling.waterRoute.end());
            dwelling.isWaterKnown = true;
            return;
        }
        if(cur.distance >= maxDistance)
            continue;
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint next = world.GetNeighbour(cur.pt, dir);
            if(visited[world.GetIdx(next)] || !condition.IsEdgeOk(cur.pt, dir) || !condition.IsNodeOk(next))
                continue;
            visited[world.GetIdx(next)] = true;
            steps.push_back({next, i, dir, cur.distance + 1u});
        }
    }
}

std::pair<uint64_t, unsigned> Population::GetUrgency(const Dwelling& dwelling, const unsigned needIdx) const
{
    const NeedState& state = dwelling.needs[needIdx];
    const uint64_t have = static_cast<uint64_t>(state.GetStock()) + state.GetIncoming();
    const uint64_t perStep = dwelling.GetConsumers() * GetAmountPerSettler(dwelling, needIdx) / 100u;
    // Unter dem Bedarf einer Minute gilt der Vorrat als leer
    return {have / std::max<uint64_t>(1u, perStep) / (STEPS_PER_10_MINUTES / NeedState::NUM_SLICES),
            state.GetFulfilment()};
}

void Population::Supply()
{
    const Content& content = getActiveContent();
    struct Entry
    {
        Rank rank;
        unsigned dwelling, need;
        bool operator<(const Entry& rhs) const
        {
            if(rank.ComesBefore(rhs.rank) || rhs.rank.ComesBefore(rank))
                return rank.ComesBefore(rhs.rank);
            return std::tie(dwelling, need) < std::tie(rhs.dwelling, rhs.need);
        }
    };
    std::vector<Entry> entries;
    for(unsigned d = 0; d < dwellings_.size(); ++d)
    {
        Dwelling& dwelling = *dwellings_[d];
        if(dwelling.GetConsumers() == 0)
            continue;
        for(unsigned n = 0; n < dwelling.needs.size(); ++n)
        {
            if(NeedsMore(dwelling, n))
                entries.push_back({GetRank(dwelling, n), d, n});
        }
        if(helpers::contains_if(GetNeedsOf(dwelling),
                                [&](const unsigned need) { return content.GetNeeds()[need].drink > 0; }))
            UpdateWater(dwelling);
    }
    std::sort(entries.begin(), entries.end());
    const std::vector<const noFlag*> flags = FindFlagsWithWares();
    // Soldaten: jedes Militärgebäude und Lager einmal je Minute. Wer in Not ist, bei jeder Rechnung
    for(unsigned i = 0; i < garrisons_.size(); ++i)
    {
        Dwelling& garrison = *garrisons_[i];
        bool isInNeed = false;
        for(unsigned n = 0; n < garrison.needs.size() && !isInNeed; ++n)
            isInNeed = IsInNeed(garrison, n);
        if(isInNeed || i % (STEPS_PER_10_MINUTES / NeedState::NUM_SLICES) + 1u == stepsInSlice_)
            SupplyGarrison(garrison);
    }
    for(const Entry& entry : entries)
    {
        Dwelling& dwelling = *dwellings_[entry.dwelling];
        if(dwelling.GetWarehouse())
            SupplyFromOwnStore(dwelling, entry.need);
        // Wer keine Arbeit hat, geht jetzt. Sonst holt es, wer gerade Pause macht (TakeErrand)
        const auto getNumOut = [&dwelling]() {
            return static_cast<unsigned>(
              helpers::count_if(dwelling.fetchers, [](const nofVillager* villager) { return !villager->GetWorker(); }));
        };
        bool isFound = true;
        while(isFound && getNumOut() < GetMaxFetchers(dwelling) && GetNumAvailable(dwelling) > 0)
        {
            std::optional<Errand> errand = ChooseErrand(dwelling, entry.need, flags);
            isFound = errand.has_value();
            if(errand)
                SendFetcher(dwelling, std::move(*errand));
        }
        // Wo alle Arbeit haben, sieht einmal je Minute jemand nach, ob es die Waren in der Nähe gibt
        if(dwelling.GetNumIdle() == 0
           && entry.dwelling % (STEPS_PER_10_MINUTES / NeedState::NUM_SLICES) + 1u == stepsInSlice_)
        {
            const bool canDrink =
              content.GetNeeds()[GetNeedsOf(dwelling)[entry.need]].drink > 0 && dwelling.isWaterKnown;
            isFound = canDrink || FindSource(dwelling, entry.need, flags).first;
        }
        if(!isFound)
            OrderFromFar(dwelling, entry.need, 1);
    }
}

void Population::FetcherTakesWares(const nofVillager& villager, std::vector<GoodType>& wares)
{
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    auto* source = world_.GetSpecObj<noRoadNode>(villager.GetPos());
    RTTR_Assert(source);
    nobBaseWarehouse* const warehouse =
      nobBaseWarehouse::isStorehouseGOT(source->GetGOT()) ? static_cast<nobBaseWarehouse*>(source) : nullptr;
    if(!warehouse)
    {
        std::vector<GoodType> taken, missing;
        auto& flag = static_cast<noFlag&>(*source);
        for(const GoodType good : wares)
        {
            Ware* ware = source->GetGOT() == GO_Type::Flag ? findWareForHome(flag, good) : nullptr;
            if(!ware)
            {
                missing.push_back(good);
                continue;
            }
            std::unique_ptr<Ware> own = flag.TakeWare(*ware);
            GetPlayer().RemoveWare(*own);
            GetPlayer().DecreaseInventoryWare(good, 1, WareUse::Household);
            taken.push_back(good);
        }
        LoseIncoming(*dwelling, missing);
        wares = std::move(taken);
    }
    for(const GoodType ware : wares)
    {
        for(const unsigned need : GetNeedsOf(*dwelling))
        {
            if(getActiveContent().GetNeeds()[need].GetGives(ware) > 0)
                ReturnEmpties(*dwelling, getActiveContent().GetNeeds()[need], warehouse);
        }
    }
}

void Population::LoseIncoming(Dwelling& dwelling, const std::vector<GoodType>& wares)
{
    const std::vector<unsigned>& needIds = GetNeedsOf(dwelling);
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        for(const GoodType ware : wares)
        {
            if(const uint32_t parts = GetPartsOf(getActiveContent().GetNeeds()[needIds[i]], ware))
            {
                uint32_t& incoming = dwelling.needs[i].GetWare(ware).incoming;
                incoming -= std::min(incoming, parts);
            }
        }
    }
}

void Population::FetcherWithoutWares(const nofVillager& villager, const Errand& errand)
{
    if(Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding()))
        LoseIncoming(*dwelling, errand.wares);
    auto* source = world_.GetSpecObj<noRoadNode>(errand.source);
    if(!source || source->GetPlayer() != playerId_)
        return;
    if(source->GetGOT() == GO_Type::Flag)
    {
        for(const GoodType good : errand.wares)
        {
            if(Ware* ware = findWareForHome(static_cast<const noFlag&>(*source), good))
                ware->SetForHome(false);
        }
    } else if(nobBaseWarehouse::isStorehouseGOT(source->GetGOT()))
    {
        GoodCounts goods;
        for(const GoodType ware : errand.wares)
            ++goods[ware];
        static_cast<nobBaseWarehouse&>(*source).AddToInventory(goods, true, WareSource::Returned);
    }
}

void Population::FetcherBack(nofVillager& villager)
{
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    // Ein Arbeiter hat noch Pause
    if(!villager.GetWorker())
        helpers::erase(dwelling->fetchers, &villager);
    // Für das Gebäudefenster: was die Bewohner in den letzten 10 Minuten verbraucht haben (T75)
    if(auto* building = dynamic_cast<nobUsual*>(dwelling->building); building && !villager.IsDrinking())
    {
        for(const GoodType ware : villager.GetWares())
            building->CountWare(WorkTimeMeasure::WareFlow::Residents, ware);
    }
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    const auto arrive = [](NeedState& state, const GoodType ware, const uint32_t amount) {
        if(amount == 0)
            return;
        NeedState::WareStock& entry = state.GetWare(ware);
        entry.incoming -= std::min(entry.incoming, amount);
        entry.stock += amount;
    };
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        if(villager.IsDrinking())
        {
            if(needIds[i] == villager.GetNeed())
                arrive(dwelling->needs[i], GoodType::Nothing, needs[needIds[i]].drink * PARTS_PER_HUNDREDTH);
            continue;
        }
        for(const GoodType ware : villager.GetWares())
            arrive(dwelling->needs[i], ware, GetPartsOf(needs[needIds[i]], ware));
    }
}

void Population::FetcherLost(nofVillager& villager)
{
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    helpers::erase(dwelling->fetchers, &villager);
    if(!villager.IsDrinking())
    {
        LoseIncoming(*dwelling, villager.GetWares());
        return;
    }
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        if(needIds[i] != villager.GetNeed())
            continue;
        uint32_t& incoming = dwelling->needs[i].GetWare(GoodType::Nothing).incoming;
        incoming -= std::min(incoming, needs[needIds[i]].drink * PARTS_PER_HUNDREDTH);
    }
    // Ein Haus versperrt den Weg zum Wasser: neu suchen
    dwelling->isWaterKnown = false;
    dwelling->nextWaterSearchGF = 0;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Soldaten

const Dwelling* Population::GetGarrison(const noBaseBuilding& building) const
{
    const auto it =
      helpers::find_if(garrisons_, [&building](const auto& entry) { return entry->building == &building; });
    return it == garrisons_.end() ? nullptr : it->get();
}

Dwelling* Population::FindGarrison(const noBaseBuilding* const building)
{
    return building ? const_cast<Dwelling*>(GetGarrison(*building)) : nullptr;
}

void Population::AddGarrisons()
{
    const std::optional<unsigned>& estate = getActiveContent().GetPopulation()->soldierEstate;
    if(!estate)
        return;
    const auto add = [&](noBaseBuilding& building) {
        auto garrison = std::make_unique<Dwelling>();
        garrison->building = &building;
        garrison->estate = *estate;
        garrison->needs.resize(GetNeedsOf(*garrison).size());
        // Wer einzieht, bringt etwas mit: von jedem Bedürfnis 1 Einheit
        for(NeedState& need : garrison->needs)
            need.wares.push_back({GoodType::Nothing, UNIT, 0});
        UpdateNeeds(*garrison);
        garrisons_.push_back(std::move(garrison));
    };
    // Auch wenn die ersten Soldaten noch auf dem Weg sind: Sie essen schon aus dem Vorrat dieses Gebäudes
    for(nobMilitary* military : GetPlayer().GetBuildingRegister().GetMilitaryBuildings())
    {
        if(military->GetTotalSoldiers() > 0 && !GetGarrison(*military))
            add(*military);
    }
    // Im Hauptquartier gehören sie zum Haushalt, andere Lager haben keine Betten
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        if(!GetDwelling(*wh) && wh->CountOwnSoldiers() > 0 && !GetGarrison(*wh))
            add(*wh);
    }
}

void Population::RemoveGarrison(const noBaseBuilding& building)
{
    helpers::erase_if(garrisons_, [&building](const auto& entry) { return entry->building == &building; });
}

bool Population::OrderForGarrison(Dwelling& garrison, const unsigned needIdx)
{
    const unsigned needId = GetNeedsOf(garrison)[needIdx];
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    if(HasMoreThanOthers(garrison, needIdx))
        return false;
    const int missing = GetNeededSlots(garrison, needIdx) - GetCoveredSlots(garrison, needIdx);
    // Zuerst, was die fehlenden Plätze am besten füllt (wie FindWareFor)
    std::vector<std::pair<std::pair<int, int>, GoodType>> ranked;
    for(const Need::Satisfier& entry : needs[needId].satisfiers)
    {
        if(!HasEnoughOf(garrison, needIdx, entry.ware) && MayTake(garrison, needIdx, entry.ware, false))
            ranked.push_back({{std::max(0, missing - entry.slots), std::max(0, entry.slots - missing)}, entry.ware});
    }
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    std::vector<GoodType> wares;
    for(const auto& entry : ranked)
        wares.push_back(entry.second);
    // Was es nur weit weg gibt, bestellt OrderFromFar
    OrderLimits limits;
    limits.restocks = false;
    limits.isWarehouseAllowed = [&](const nobBaseWarehouse& wh) { return !IsKeptForOthers(garrison, needIdx, wh); };
    limits.isFlagAllowed = [&](const noFlag& flag) { return !IsKeptForOthers(garrison, needIdx, flag); };
    const Ware* ware =
      wares.empty() ? nullptr : GetPlayer().GetHaulage().Order(GetPlayer(), wares, *garrison.building, limits);
    if(!ware)
        return false;
    MayTake(garrison, needIdx, ware->type, true);
    for(unsigned i = 0; i < garrison.needs.size(); ++i)
    {
        if(const uint32_t parts = GetPartsOf(needs[GetNeedsOf(garrison)[i]], ware->type))
            garrison.needs[i].GetWare(ware->type).incoming += parts;
    }
    return true;
}

void Population::SupplyGarrison(Dwelling& garrison)
{
    /// Höchstens so viele Stück bestellt ein Gebäude je Bedürfnis auf einmal
    constexpr unsigned MAX_ORDERS = 6;
    nobBaseWarehouse* const warehouse = garrison.GetWarehouse();
    for(unsigned i = 0; i < garrison.needs.size(); ++i)
    {
        // In einem Lager essen sie zuerst dessen Waren. Was fehlt, bestellt es wie ein Militärgebäude: aus anderen
        // Lagern und von den Fahnen, z. B. am Well. Bis 2026-12-31 kam höchstens 1 Stück je Minute und nur aus anderen
        // Lagern. Ist Water knapp, liegt dort nie welches: 60 Soldaten in einem Lager verdursteten, während die
        // Militärgebäude daneben genug hatten
        if(warehouse && NeedsMore(garrison, i))
            SupplyFromOwnStore(garrison, i);
        for(unsigned num = 0; num < MAX_ORDERS && NeedsMore(garrison, i) && OrderForGarrison(garrison, i); ++num)
        {}
        // Weiter weg als ein Lagerträger geht: von Lager zu Lager
        OrderFromFar(garrison, i, MAX_ORDERS);
    }
    // Vom Ufer: das nächste Haus am Wasser, in dem jemand ohne Arbeit wohnt. Je Minute so viele Siedler, wie Water
    // fehlt
    const unsigned maxDistance = getActiveContent().GetPopulation()->fetchDistance;
    for(unsigned num = 0; num < MAX_ORDERS; ++num)
    {
        const std::optional<unsigned> needIdx = FindMissingWater(garrison);
        if(!needIdx)
            return;
        Dwelling* const home = FindNearest(*garrison.building->GetFlag(), [&](const Dwelling& entry) {
            if(!entry.isWaterKnown || GetNumAvailable(entry) == 0
               || world_.CalcDistance(entry.building->GetPos(), garrison.building->GetPos()) > maxDistance)
                return false;
            const auto numOut =
              helpers::count_if(entry.fetchers, [](const nofVillager* villager) { return !villager->GetWorker(); });
            return static_cast<unsigned>(numOut) < GetMaxFetchers(entry);
        });
        if(!home)
            return;
        SendFetcher(*home, PlanDelivery(*home, garrison, *needIdx));
    }
}

std::optional<unsigned> Population::FindMissingWater(const Dwelling& garrison) const
{
    for(unsigned i = 0; i < garrison.needs.size(); ++i)
    {
        if(getActiveContent().GetNeeds()[GetNeedsOf(garrison)[i]].bring > 0 && NeedsMore(garrison, i))
            return i;
    }
    return std::nullopt;
}

Errand Population::PlanDelivery(const Dwelling& dwelling, Dwelling& garrison, const unsigned needIdx)
{
    Errand errand;
    errand.need = GetNeedsOf(garrison)[needIdx];
    errand.isDrinking = errand.isDelivery = true;
    errand.waterRoute = dwelling.waterRoute;
    errand.deliverTo = garrison.building->GetPos();
    garrison.needs[needIdx].GetWare(GoodType::Nothing).incoming +=
      getActiveContent().GetNeeds()[errand.need].bring * PARTS_PER_HUNDREDTH;
    return errand;
}

std::optional<Errand> Population::ChooseDelivery(const Dwelling& dwelling)
{
    if(!dwelling.isWaterKnown)
        return std::nullopt;
    const unsigned maxDistance = getActiveContent().GetPopulation()->fetchDistance;
    std::unordered_map<const noRoadNode*, Dwelling*> candidates;
    for(const auto& garrison : garrisons_)
    {
        if(world_.CalcDistance(dwelling.building->GetPos(), garrison->building->GetPos()) <= maxDistance
           && FindMissingWater(*garrison))
            candidates.emplace(garrison->building->GetFlag(), garrison.get());
    }
    if(candidates.empty())
        return std::nullopt;
    Dwelling* nearest = nullptr;
    GameWorld& world = world_;
    world.GetRoadPathFinder().Explore({dwelling.building}, maxDistance, [&](const noRoadNode& node, unsigned) {
        const auto it = candidates.find(&node);
        nearest = it == candidates.end() ? nullptr : it->second;
        return nearest != nullptr;
    });
    if(!nearest)
        return std::nullopt;
    return PlanDelivery(dwelling, *nearest, *FindMissingWater(*nearest));
}

void Population::GarrisonGotWare(const noBaseBuilding& building, const GoodType ware)
{
    Dwelling* garrison = FindGarrison(&building);
    if(!garrison)
        return;
    LoseIncoming(*garrison, {ware});
    AddToStock(*garrison, ware);
    for(const unsigned need : GetNeedsOf(*garrison))
    {
        if(getActiveContent().GetNeeds()[need].GetGives(ware) > 0)
            ReturnEmpties(*garrison, getActiveContent().GetNeeds()[need], garrison->GetWarehouse());
    }
}

bool Population::IsWareForGarrison(const nobBaseWarehouse& warehouse, const GoodType ware) const
{
    const Dwelling* garrison = GetGarrison(warehouse);
    return garrison && garrison->GetNumSoldiers() > 0
           && helpers::contains_if(garrison->needs, [ware](const NeedState& need) {
                  const NeedState::WareStock* entry = need.FindWare(ware);
                  return entry && entry->incoming > 0;
              });
}

bool Population::IsForSoldiersInNeed(const noBaseBuilding& building, const GoodType ware) const
{
    const Dwelling* garrison = GetGarrison(building);
    if(!garrison || garrison->GetNumSoldiers() == 0)
        return false;
    for(unsigned i = 0; i < garrison->needs.size(); ++i)
    {
        const NeedState::WareStock* entry = garrison->needs[i].FindWare(ware);
        if(entry && entry->incoming > 0 && IsInNeed(*garrison, i))
            return true;
    }
    return false;
}

bool Population::IsForDyingHome(const Ware& ware) const
{
    const auto* building =
      ware.GetOrderedFor().isValid() ? world_.GetSpecObj<noBaseBuilding>(ware.GetOrderedFor()) : nullptr;
    const Dwelling* dwelling = building ? GetDwelling(*building) : nullptr;
    if(building && !dwelling)
        dwelling = GetGarrison(*building);
    if(!dwelling)
        return false;
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        if(getActiveContent().GetNeeds()[GetNeedsOf(*dwelling)[i]].GetGives(ware.type) > 0
           && GetRank(*dwelling, i).isDying)
            return true;
    }
    return false;
}

bool Population::IsNeededByDying(const nobBaseWarehouse& store, const GoodType ware) const
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(unsigned needId = 0; needId < claims_.size(); ++needId)
    {
        if(needs[needId].GetGives(ware) == 0)
            continue;
        if(missingForDying_[needId] > 0)
            return true;
        uint64_t claimed = 0;
        for(const Claim& claim : claims_[needId])
            claimed += claim.rank.isDying && claim.store == store.GetPos() ? claim.amount : 0u;
        if(claimed == 0)
            continue;
        uint64_t available = 0;
        for(const Need::Satisfier& entry : needs[needId].satisfiers)
            available +=
              static_cast<uint64_t>(store.GetNumRealWares(entry.ware)) * GetPartsOf(needs[needId], entry.ware);
        for(const GoodType coming : store.GetWaresOnTheWayFor(MapPoint::Invalid()))
            available += GetPartsOf(needs[needId], coming);
        if(available < claimed)
            return true;
    }
    return false;
}

void Population::GarrisonWareLost(const noBaseBuilding& building, const GoodType ware)
{
    if(Dwelling* garrison = FindGarrison(&building))
        LoseIncoming(*garrison, {ware});
}

void Population::GarrisonGotWater(const MapPoint pos, const unsigned need)
{
    DeliveryLost(pos, need);
    Dwelling* garrison = FindGarrison(world_.GetSpecObj<noBaseBuilding>(pos));
    if(!garrison)
        return;
    const std::vector<unsigned>& needIds = GetNeedsOf(*garrison);
    const auto idx = static_cast<unsigned>(std::find(needIds.begin(), needIds.end(), need) - needIds.begin());
    if(idx < needIds.size())
    {
        garrison->needs[idx].GetWare(GoodType::Nothing).stock +=
          getActiveContent().GetNeeds()[need].bring * PARTS_PER_HUNDREDTH;
    }
}

void Population::DeliveryLost(const MapPoint pos, const unsigned need)
{
    Dwelling* garrison = FindGarrison(world_.GetSpecObj<noBaseBuilding>(pos));
    if(!garrison)
        return;
    const std::vector<unsigned>& needIds = GetNeedsOf(*garrison);
    const auto idx = static_cast<unsigned>(std::find(needIds.begin(), needIds.end(), need) - needIds.begin());
    if(idx >= needIds.size())
        return;
    uint32_t& incoming = garrison->needs[idx].GetWare(GoodType::Nothing).incoming;
    incoming -= std::min(incoming, getActiveContent().GetNeeds()[need].bring * PARTS_PER_HUNDREDTH);
}

void Population::KillSoldiers(Dwelling& garrison)
{
    static constexpr auto SOLDIER = static_cast<int32_t>(UNIT);
    const int factor = GetPopulationFactor(garrison);
    if(factor >= Curve::ONE || garrison.GetNumSoldiers() == 0)
    {
        // Sie vermehren sich nicht: Neue Soldaten sind Rekruten
        garrison.change = 0;
        return;
    }
    const int perSoldier = (factor - Curve::ONE) * (SOLDIER / Curve::ONE / static_cast<int>(STEPS_PER_10_MINUTES));
    garrison.change += static_cast<int32_t>(garrison.GetNumSoldiers()) * perSoldier;
    if(garrison.change > -SOLDIER)
        return;
    nobMilitary* const military = garrison.GetMilitary();
    if(!(military ? military->LoseSoldier() : garrison.GetWarehouse()->LoseSoldier()))
    {
        // Alle sind unterwegs: sobald einer da ist
        garrison.change = -SOLDIER;
        return;
    }
    garrison.change = 0;
    CountDead(garrison, GetDeadliestNeed(garrison), true);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Bedarf und Anzeige

uint64_t Population::GetDrinkable(const Dwelling& dwelling, const Need& need) const
{
    const PopulationRules& rules = *getActiveContent().GetPopulation();
    const uint64_t tripGFs = std::max<uint64_t>(1u, 2u * dwelling.waterRoute.size() * WALK_GFS + rules.drinkGFs);
    constexpr uint64_t PERIOD = INTERVAL * STEPS_PER_10_MINUTES;
    // Wer keine Arbeit hat, geht einen Gang nach dem anderen. Alle anderen gehen in ihren Pausen
    uint64_t trips = GetMaxFetchers(dwelling) * PERIOD / tripGFs;
    if(trips == 0)
    {
        trips = static_cast<uint64_t>(dwelling.away.size()) * rules.maxErrands * PERIOD
                / (rules.workGFs + rules.restGFs + rules.maxErrands * tripGFs);
    }
    return trips * need.drink * 100u * DRINK_TIME_PERCENT / 100u;
}

std::vector<Population::Demand> Population::GetDemand() const
{
    const Content& content = getActiveContent();
    std::vector<Demand> result;
    for(unsigned estate = 0; estate < content.GetEstates().size(); ++estate)
    {
        const std::vector<unsigned>& needIds = content.GetEstates()[estate].needs;
        for(unsigned i = 0; i < needIds.size(); ++i)
        {
            const Need& need = content.GetNeeds()[needIds[i]];
            // In Zehntausendsteln, ausgegeben in Hundertsteln
            uint64_t sum = 0, perSlot = 0;
            unsigned residents = 0;
            const auto add = [&](const Dwelling* dwelling) {
                if(dwelling->estate != estate)
                    return;
                residents += dwelling->GetNumResidents() + dwelling->GetNumSoldiers();
                uint64_t needed = dwelling->GetConsumers() * GetAmountPerSettler(*dwelling, i) / 100u;
                if(need.drink > 0 && dwelling->isWaterKnown)
                {
                    const uint64_t drinkable = GetDrinkable(*dwelling, need);
                    // Mindestens das, was dort in den letzten 10 Minuten gefehlt hat: Tragen die Abholer viele andere
                    // Waren heim, kommen sie seltener zum Trinken als gedacht. Beispiel: 80 % erfüllt: 20 % des Bedarfs
                    // sollen Brunnen liefern
                    const NeedState& state = dwelling->needs[i];
                    const uint64_t wanted = std::accumulate(state.needed.begin(), state.needed.end(), uint64_t(0));
                    const uint64_t used = std::accumulate(state.used.begin(), state.used.end(), uint64_t(0));
                    const uint64_t missing = wanted > used ? needed * ((wanted - used) * 100u / wanted) / 100u : 0u;
                    needed = std::max(needed - std::min(needed, drinkable), missing);
                }
                sum += needed;
                perSlot += needed * Curve::ONE / static_cast<unsigned>(GetNeededSlots(*dwelling, i));
            };
            for(const auto& dwelling : dwellings_)
                add(dwelling.get());
            // Was Siedler den Soldaten vom Ufer bringen, zählt nicht: Brunnen sollen sie auf Dauer versorgen
            for(const auto& garrison : garrisons_)
                add(garrison.get());
            if(sum > 0)
            {
                result.push_back({estate, needIds[i], static_cast<unsigned>((sum + 99u) / 100u),
                                  static_cast<unsigned>((perSlot + 99u) / 100u), residents});
            }
        }
    }
    return result;
}

std::optional<unsigned> Population::GetFulfilment(const unsigned need, const std::optional<unsigned> estate) const
{
    uint64_t needed = 0, used = 0;
    for(const auto& dwelling : dwellings_)
    {
        if(estate && dwelling->estate != *estate)
            continue;
        const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
        for(unsigned i = 0; i < needIds.size(); ++i)
        {
            if(needIds[i] != need)
                continue;
            const NeedState& state = dwelling->needs[i];
            needed = std::accumulate(state.needed.begin(), state.needed.end(), needed);
            used = std::accumulate(state.used.begin(), state.used.end(), used);
        }
    }
    return needed == 0 ? std::nullopt : std::make_optional(static_cast<unsigned>(used * 100u / needed));
}

std::optional<unsigned> Population::GetSatisfaction(const std::optional<unsigned> estate) const
{
    uint64_t sum = 0, residents = 0;
    for(const auto& dwelling : dwellings_)
    {
        if(estate && dwelling->estate != *estate)
            continue;
        sum += static_cast<uint64_t>(dwelling->satisfaction) * dwelling->GetNumResidents();
        residents += dwelling->GetNumResidents();
    }
    return residents == 0 ? std::nullopt :
                            std::make_optional(static_cast<unsigned>((sum + residents / 2u) / residents));
}

std::string Population::CheckConsistency() const
{
    // Nicht mitgezählt: Siedler im Inventar von Lagern, in denen niemand wohnt
    unsigned settlers = GetNumSettlers(), inventory = 0;
    for(const nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        for(const auto job : helpers::enumRange<Job>())
        {
            if(isSettlerJob(job) && !FindDwelling(wh))
                settlers += wh->GetNumRealFigures(job);
        }
    }
    for(const auto job : helpers::enumRange<Job>())
    {
        if(isSettlerJob(job))
            inventory += GetPlayer().GetInventory()[job];
    }
    // Bauarbeiter und Späher, die zu einer Expedition gehören, stehen in keinem Lager
    for(const nobHarborBuilding* harbor : GetPlayer().GetBuildingRegister().GetHarbors())
    {
        settlers += harbor->IsExpeditionActive() && harbor->HasExpeditionBuilder() ? 1u : 0u;
        settlers += harbor->IsExplorationExpeditionActive() ? harbor->GetNumExplorationScouts() : 0u;
    }
    for(unsigned i = 0; i < GetPlayer().GetNumShips(); ++i)
    {
        const noShip& ship = *GetPlayer().GetShipByID(i);
        if(ship.IsOnExpedition())
            ++settlers;
        else if(ship.IsOnExplorationExpedition())
            settlers += world_.GetGGS().GetNumScoutsExpedition();
    }
    // Lagerarbeiter bringen nur Waren vor die Tür und kommen zur Inventur dazu, solange sie unterwegs sind. Flüchtlinge
    // kommen erst nach und nach aus dem zerstörten Haus
    for(unsigned idx = 0; idx < prodOfComponents(world_.GetSize()); ++idx)
    {
        const MapPoint pt(static_cast<MapCoord>(idx % world_.GetWidth()),
                          static_cast<MapCoord>(idx / world_.GetWidth()));
        for(const noBase& figure : world_.GetFigures(pt))
        {
            const auto* worker = dynamic_cast<const nofWarehouseWorker*>(&figure);
            if(worker && worker->GetPlayer() == playerId_)
                --inventory;
            const auto* burned = dynamic_cast<const BurnedWarehouse*>(&figure);
            if(burned && burned->GetPlayer() == playerId_)
            {
                for(const auto job : helpers::enumRange<Job>())
                    settlers += isSettlerJob(job) ? burned->GetPeople()[job] : 0u;
            }
        }
    }
    if(settlers != inventory)
        return "residents " + std::to_string(settlers) + ", inventory " + std::to_string(inventory);
    return "";
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

void Population::SerializeDwelling(SerializedGameData& sgd, const Dwelling& dwelling)
{
    sgd.PushObject(dwelling.building);
    sgd.PushUnsignedChar(static_cast<uint8_t>(dwelling.estate));
    sgd.PushVarSize(static_cast<unsigned>(dwelling.idle.size()));
    for(const auto& entry : dwelling.idle)
    {
        helpers::pushEnum<uint8_t>(sgd, entry.first);
        sgd.PushUnsignedInt(entry.second);
    }
    sgd.PushObjectContainer(dwelling.away);
    sgd.PushObjectContainer(dwelling.fetchers, true);
    sgd.PushUnsignedChar(static_cast<uint8_t>(dwelling.needs.size()));
    for(const NeedState& need : dwelling.needs)
    {
        sgd.PushVarSize(static_cast<unsigned>(need.wares.size()));
        for(const NeedState::WareStock& entry : need.wares)
        {
            // Getrunkenes (Nothing) ist keine Ware
            sgd.PushBool(entry.ware != GoodType::Nothing);
            if(entry.ware != GoodType::Nothing)
                helpers::pushEnum<uint16_t>(sgd, entry.ware);
            sgd.PushUnsignedInt(entry.stock);
            sgd.PushUnsignedInt(entry.incoming);
        }
        sgd.PushUnsignedInt(need.amount);
        sgd.PushSignedInt(need.slots);
        helpers::pushContainer(sgd, need.needed);
        helpers::pushContainer(sgd, need.used);
    }
    sgd.PushSignedInt(dwelling.change);
    sgd.PushUnsignedInt(dwelling.satisfaction);
    sgd.PushUnsignedInt(dwelling.workSpeed);
    helpers::pushContainer(sgd, dwelling.waterRoute);
    sgd.PushUnsignedInt(dwelling.nextWaterSearchGF);
    sgd.PushBool(dwelling.isWaterKnown);
}

void Population::Serialize(SerializedGameData& sgd) const
{
    for(const auto* dwellings : {&dwellings_, &garrisons_})
    {
        sgd.PushVarSize(static_cast<unsigned>(dwellings->size()));
        for(const auto& dwelling : *dwellings)
            SerializeDwelling(sgd, *dwelling);
    }
    sgd.PushObjectContainer(homeless_);
    sgd.PushUnsignedInt(nextRunGF_);
    sgd.PushUnsignedInt(nextBedsGF_);
    sgd.PushUnsignedInt(stepsInSlice_);
    sgd.PushBool(startSettlers_.has_value());
    if(startSettlers_)
    {
        sgd.PushUnsignedInt(*startSettlers_);
        sgd.PushUnsignedInt(*startSoldiers_);
    }
    sgd.PushUnsignedInt(numDeadSoldiers_);
    sgd.PushVarSize(static_cast<unsigned>(jobTools_.size()));
    for(const JobTool& entry : jobTools_)
    {
        helpers::pushEnum<uint8_t>(sgd, entry.job);
        helpers::pushEnum<uint16_t>(sgd, entry.tool);
        sgd.PushUnsignedInt(entry.count);
    }
    sgd.PushUnsignedInt(numBorn_);
    sgd.PushUnsignedInt(unemployed_);
    sgd.PushUnsignedInt(withoutBed_);
    helpers::pushContainer(sgd, idleSum_);
    helpers::pushContainer(sgd, settlerSum_);
    sgd.PushUnsignedInt(lastReportGF_);
    sgd.PushVarSize(static_cast<unsigned>(numDead_.size()));
    for(unsigned i = 0; i < numDead_.size(); ++i)
    {
        sgd.PushUnsignedInt(numDead_[i]);
        sgd.PushUnsignedInt(newDead_[i]);
        sgd.PushUnsignedInt(newDeadSoldiers_[i]);
        sgd.PushUnsignedInt(savedReturns_[i]);
        sgd.PushUnsignedInt(fairLimit_[i]);
        sgd.PushUnsignedInt(missingForDying_[i]);
        sgd.PushVarSize(static_cast<unsigned>(claims_[i].size()));
        for(const Claim& claim : claims_[i])
        {
            helpers::pushPoint(sgd, claim.home);
            helpers::pushPoint(sgd, claim.store);
            sgd.PushUnsignedInt(claim.amount);
            sgd.PushBool(claim.rank.isDying);
            sgd.PushUnsignedChar(static_cast<uint8_t>(claim.rank.victim));
            sgd.PushUnsignedChar(claim.rank.supply);
        }
        helpers::pushPoint(sgd, deathPlace_[i]);
    }
}

std::unique_ptr<Dwelling> Population::DeserializeDwelling(SerializedGameData& sgd)
{
    const Content& content = getActiveContent();
    auto dwelling = std::make_unique<Dwelling>();
    dwelling->building = sgd.PopObject<noBaseBuilding>();
    dwelling->estate = sgd.PopUnsignedChar();
    dwelling->idle.resize(sgd.PopVarSize());
    for(auto& entry : dwelling->idle)
    {
        entry.first = helpers::popEnum<Job>(sgd);
        entry.second = sgd.PopUnsignedInt();
    }
    sgd.PopObjectContainer(dwelling->away);
    sgd.PopObjectContainer(dwelling->fetchers, GO_Type::NofVillager);
    dwelling->needs.resize(sgd.PopUnsignedChar());
    if(dwelling->estate >= content.GetEstates().size()
       || dwelling->needs.size() != content.GetEstates()[dwelling->estate].needs.size())
        throw SerializedGameData::Error("Needs of the settlers in the savegame do not fit the lua files");
    for(NeedState& need : dwelling->needs)
    {
        need.wares.resize(sgd.PopVarSize());
        for(NeedState::WareStock& entry : need.wares)
        {
            entry.ware = sgd.PopBool() ? helpers::popEnum<GoodType>(sgd) : GoodType::Nothing;
            entry.stock = sgd.PopUnsignedInt();
            entry.incoming = sgd.PopUnsignedInt();
        }
        need.amount = sgd.PopUnsignedInt();
        need.slots = sgd.PopSignedInt();
        helpers::popContainer(sgd, need.needed);
        helpers::popContainer(sgd, need.used);
    }
    dwelling->change = sgd.PopSignedInt();
    dwelling->satisfaction = sgd.PopUnsignedInt();
    dwelling->workSpeed = sgd.PopUnsignedInt();
    helpers::popContainer(sgd, dwelling->waterRoute);
    dwelling->nextWaterSearchGF = sgd.PopUnsignedInt();
    dwelling->isWaterKnown = sgd.PopBool();
    return dwelling;
}

void Population::Deserialize(SerializedGameData& sgd)
{
    for(auto* dwellings : {&dwellings_, &garrisons_})
    {
        dwellings->clear();
        dwellings->resize(sgd.PopVarSize());
        for(auto& dwelling : *dwellings)
            dwelling = DeserializeDwelling(sgd);
    }
    sgd.PopObjectContainer(homeless_);
    nextRunGF_ = sgd.PopUnsignedInt();
    nextBedsGF_ = sgd.PopUnsignedInt();
    stepsInSlice_ = sgd.PopUnsignedInt();
    if(sgd.PopBool())
    {
        startSettlers_ = sgd.PopUnsignedInt();
        startSoldiers_ = sgd.PopUnsignedInt();
    }
    numDeadSoldiers_ = sgd.PopUnsignedInt();
    jobTools_.clear();
    jobTools_.resize(sgd.GetGameDataVersion() >= 68 ? sgd.PopVarSize() : 0u);
    for(JobTool& entry : jobTools_)
    {
        entry.job = helpers::popEnum<Job>(sgd);
        entry.tool = helpers::popEnum<GoodType>(sgd);
        entry.count = sgd.PopUnsignedInt();
    }
    numBorn_ = sgd.PopUnsignedInt();
    unemployed_ = sgd.PopUnsignedInt();
    withoutBed_ = sgd.PopUnsignedInt();
    helpers::popContainer(sgd, idleSum_);
    helpers::popContainer(sgd, settlerSum_);
    lastReportGF_ = sgd.PopUnsignedInt();
    numDead_.resize(sgd.PopVarSize());
    newDead_.resize(numDead_.size());
    newDeadSoldiers_.resize(numDead_.size());
    savedReturns_.resize(numDead_.size());
    fairLimit_.resize(numDead_.size());
    claims_.resize(numDead_.size());
    missingForDying_.resize(numDead_.size());
    deathPlace_.resize(numDead_.size());
    for(unsigned i = 0; i < numDead_.size(); ++i)
    {
        numDead_[i] = sgd.PopUnsignedInt();
        newDead_[i] = sgd.PopUnsignedInt();
        newDeadSoldiers_[i] = sgd.PopUnsignedInt();
        savedReturns_[i] = sgd.PopUnsignedInt();
        fairLimit_[i] = sgd.PopUnsignedInt();
        missingForDying_[i] = sgd.PopUnsignedInt();
        claims_[i].resize(sgd.PopVarSize());
        for(Claim& claim : claims_[i])
        {
            claim.home = sgd.PopMapPoint();
            claim.store = sgd.PopMapPoint();
            claim.amount = sgd.PopUnsignedInt();
            claim.rank.isDying = sgd.PopBool();
            claim.rank.victim = static_cast<Rank::Victim>(sgd.PopUnsignedChar());
            claim.rank.supply = sgd.PopUnsignedChar();
        }
        deathPlace_[i] = sgd.PopMapPoint();
    }
}

} // namespace civ

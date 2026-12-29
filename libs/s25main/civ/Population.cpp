// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Population.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "SerializedGameData.h"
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
    /// Ab dieser Zufriedenheit und Temperatur ohne Klima wird gerechnet
    constexpr unsigned DEFAULT_TEMPERATURE = 50;
    constexpr unsigned MILLI = 1000;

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
    std::optional<GoodType> getNeededTool(const Job job)
    {
        if(job == Job::Helper || job == Job::Porter)
            return GoodType::Nothing;
        const auto& tool = JOB_CONSTS[job].tool;
        if(!tool)
            return std::nullopt;
        return getActiveContent().IsRecruitedWithoutTool(job) ? GoodType::Nothing : *tool;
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

unsigned NeedState::GetFulfilment() const
{
    const uint64_t sumNeeded = std::accumulate(needed.begin(), needed.end(), uint64_t(0));
    const uint64_t sumUsed = std::accumulate(used.begin(), used.end(), uint64_t(0));
    return sumNeeded == 0 ? 100u : static_cast<unsigned>(sumUsed * 100u / sumNeeded);
}

nobBaseWarehouse* Dwelling::GetWarehouse() const
{
    return nobBaseWarehouse::isStorehouseGOT(building->GetGOT()) ? static_cast<nobBaseWarehouse*>(building) : nullptr;
}

unsigned Dwelling::GetNumIdle(const Job job) const
{
    if(const nobBaseWarehouse* wh = GetWarehouse())
        return isSettlerJob(job) ? wh->GetNumRealFigures(job) : 0u;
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
    savedReturns_.resize(numDead_.size());
    deathPlace_.resize(numDead_.size(), MapPoint::Invalid());
    auto dwelling = std::make_unique<Dwelling>();
    dwelling->building = &building;
    dwelling->estate = info->estate;
    dwelling->needs.resize(content.GetEstates()[info->estate].needs.size());
    // Wer einzieht, bringt etwas mit: von jedem Bedürfnis 1 Einheit
    for(NeedState& need : dwelling->needs)
        need.stock = UNIT;
    dwellings_.push_back(std::move(dwelling));
}

void Population::RemoveBuilding(noBaseBuilding& building)
{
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
        Dwelling* target = FindFreeBed(building.GetPos(), dwelling->estate, nullptr);
        if(!target)
        {
            unsigned best = std::numeric_limits<unsigned>::max();
            for(const auto& entry : dwellings_)
            {
                const unsigned distance = world.CalcDistance(building.GetPos(), entry->building->GetPos());
                if(distance < best)
                {
                    best = distance;
                    target = entry.get();
                }
            }
        }
        if(target)
            SetHome(*figure, *target->building);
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

bool Population::GiveUpJob(const Job except)
{
    // Der Beruf, von dem am meisten Leute über der Reserve nichts zu tun haben
    Job best = Job::Helper;
    int bestSurplus = 0;
    for(const auto job : helpers::enumRange<Job>())
    {
        if(job == Job::Helper || job == except || !isSettlerJob(job))
            continue;
        const unsigned count = GetNumIdle(job);
        const int surplus = static_cast<int>(count) - static_cast<int>(getJobReserve(job));
        if(count > 0 && (best == Job::Helper || surplus > bestSurplus))
        {
            best = job;
            bestSurplus = surplus;
        }
    }
    if(best == Job::Helper)
        return false;
    const auto it =
      helpers::find_if(dwellings_, [best](const auto& dwelling) { return dwelling->GetNumIdle(best) > 0; });
    Dwelling& dwelling = **it;
    RemoveIdle(dwelling, best, 1);
    GetPlayer().DecreaseInventoryJob(best, 1);
    GetPlayer().IncreaseInventoryJob(Job::Helper, 1);
    AddIdle(dwelling, Job::Helper, 1);
    const auto tool = getNeededTool(best);
    if(tool && *tool != GoodType::Nothing)
        ReturnTools(*dwelling.building, {*tool});
    return true;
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
        return;
    }
    const auto it = helpers::find_if(dwelling.idle, [job](const auto& entry) { return entry.first == job; });
    it->second -= count;
    if(it->second == 0)
        dwelling.idle.erase(it);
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

Dwelling* Population::FindFreeBed(const MapPoint pt, const unsigned estate, const Dwelling* except) const
{
    Dwelling* best = nullptr;
    std::pair<bool, unsigned> bestRank;
    for(const auto& dwelling : dwellings_)
    {
        if(dwelling.get() == except)
            continue;
        const std::pair<bool, unsigned> rank(dwelling->estate != estate,
                                             world_.CalcDistance(pt, dwelling->building->GetPos()));
        if((!best || rank < bestRank) && GetNumFreeBeds(*dwelling) > 0)
        {
            best = dwelling.get();
            bestRank = rank;
        }
    }
    return best;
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
    std::vector<GoodType> tools;
    if(auto* worker = dynamic_cast<nofBuildingWorker*>(figure.get()))
        tools = worker->ReleaseTools();
    else if(auto* porter = dynamic_cast<nofPorter*>(figure.get()))
        tools = porter->ReleaseTools();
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
    // Obdachlose: Wer umherirrt, sucht selbst eine Fahne und geht von dort nach Hause
    for(noFigure* figure : std::vector<noFigure*>(homeless_))
    {
        if(dwellings_.empty() || figure->IsWandering())
            continue;
        const MapPoint pt = figure->GetPos().isValid() ? figure->GetPos() : dwellings_.front()->building->GetPos();
        Dwelling* target = FindFreeBed(pt, 0, nullptr);
        SetHome(*figure, target ? *target->building : *dwellings_.front()->building);
    }
    // Aus zu vollen Häusern zieht je Rechnung einer um, sobald anderswo ein Bett frei ist
    const RoadPathFinder& pathFinder = world_.GetRoadPathFinder();
    for(const auto& dwelling : dwellings_)
    {
        if(dwelling->GetNumResidents() <= GetNumBeds(*dwelling))
            continue;
        Dwelling* target = FindFreeBed(dwelling->building->GetPos(), dwelling->estate, dwelling.get());
        if(!target)
            continue;
        const auto it = helpers::find_if(dwelling->away, [&dwelling](const noFigure* figure) {
            const auto* worker = dynamic_cast<const nofBuildingWorker*>(figure);
            return !figure->IsGoingHome() && !(worker && worker->GetWorkplace() == dwelling->building);
        });
        if(it != dwelling->away.end())
            SetHome(**it, *target->building);
        else if(dwelling->GetNumIdle(Job::Helper) > 0
                && const_cast<RoadPathFinder&>(pathFinder).PathExists(*dwelling->building, *target->building, false))
            MoveIdle(*dwelling, Job::Helper, *target);
    }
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
// Arbeit

void Population::SendOut(Dwelling& dwelling, std::unique_ptr<noFigure> figure, noRoadNode* goal)
{
    noBaseBuilding& building = *dwelling.building;
    noFigure& settler = world_.AddFigure(building.GetPos(), std::move(figure));
    SetHome(settler, building);
    if(goal && goal->GetGOT() != GO_Type::Flag)
        static_cast<noBaseBuilding&>(*goal).GotWorker(settler.GetJobType(), settler);
    if(settler.IsWalkingOnRoad())
        settler.InitializeRoadWalking(building.GetRoute(Direction::SouthEast), 0, true);
    settler.ActAtFirst();
}

bool Population::SendWorker(const Job job, noRoadNode& goal)
{
    if(GetNumIdle() == 0)
        return false;
    const Content& content = getActiveContent();
    const std::string& group = getJobGroup(job, goal);
    // Wer den Beruf noch nicht hat, braucht vielleicht ein Werkzeug aus einem Lager
    const std::optional<GoodType> tool = getNeededTool(job);
    nobBaseWarehouse* toolSource = nullptr;
    if(tool && *tool != GoodType::Nothing)
    {
        const auto& storehouses = GetPlayer().GetBuildingRegister().GetStorehouses();
        const auto it =
          helpers::find_if(storehouses, [&tool](const nobBaseWarehouse* wh) { return wh->GetNumRealWares(*tool) > 0; });
        toolSource = it == storehouses.end() ? nullptr : *it;
    }
    const bool canLearn = tool && (*tool == GoodType::Nothing || toolSource);
    // Niemand ohne Beruf mehr da: Wer einen anderen hat und nichts tut, legt sein Werkzeug weg
    if(GetNumIdle(Job::Helper) == 0 && GetNumIdle(job) == 0 && (!canLearn || !GiveUpJob(job)))
        return false;
    const auto mayDoIt = [&](const Dwelling& dwelling) { return content.GetEstates()[dwelling.estate].Allows(group); };

    // Zuerst, wer den Beruf schon hat
    Dwelling* home =
      FindNearest(goal, [&](const Dwelling& entry) { return entry.GetNumIdle(job) > 0 && mayDoIt(entry); });
    bool learns = false;
    Dwelling* newHome = nullptr;
    if(!home && canLearn && job != Job::Helper)
    {
        home =
          FindNearest(goal, [&](const Dwelling& entry) { return entry.GetNumIdle(Job::Helper) > 0 && mayDoIt(entry); });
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
            return false;
        home = FindNearest(goal, [&](const Dwelling& entry) { return entry.GetNumIdle(job) > 0; });
        if(!home && canLearn)
        {
            home = FindNearest(goal, [&](const Dwelling& entry) { return entry.GetNumIdle(Job::Helper) > 0; });
            learns = home && job != Job::Helper;
        }
    }
    if(!home)
        return false;

    if(learns)
    {
        if(toolSource)
            toolSource->TakeWares(*tool, 1, WareUse::Tool);
        RemoveIdle(*home, Job::Helper, 1);
        GetPlayer().DecreaseInventoryJob(Job::Helper, 1);
        GetPlayer().CountHelperRecruited();
        GetPlayer().IncreaseInventoryJob(job, 1);
    } else
        RemoveIdle(*home, job, 1);
    std::unique_ptr<noFigure> figure =
      JobFactory::CreateJob(job, home->building->GetPos(), static_cast<unsigned char>(playerId_), goal);
    noFigure& settler = *figure;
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
        result = std::min(count, own->GetNumIdle(Job::Helper));
    while(result < count)
    {
        Dwelling* home = FindNearest(warehouse, [&](const Dwelling& entry) {
            return &entry != own && entry.GetNumIdle(Job::Helper) > 0 && mayFight(entry);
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
    const PopulationRules& rules = *getActiveContent().GetPopulation();
    const Dwelling* home = worker.GetHome() ? FindDwelling(worker.GetHome()) : nullptr;
    return rules.GetWorkSpeed(home ? home->satisfaction : 0u);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Bedürfnisse

unsigned Population::GetTemperature(const noBaseBuilding& building) const
{
    const ClimateMap& climate = world_.GetClimate();
    return climate.HasClimate() ? climate.GetTemperature(building.GetPos()) : DEFAULT_TEMPERATURE;
}

unsigned Population::GetAmountPerSettler(const Dwelling& dwelling, const unsigned needIdx) const
{
    return getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]].GetAmountAt(GetTemperature(*dwelling.building));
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
    const bool isNewSlice = stepsInSlice_ == STEPS_PER_10_MINUTES / NeedState::NUM_SLICES;
    stepsInSlice_ = isNewSlice ? 1u : stepsInSlice_ + 1u;

    SendStrandedHome();
    Rehouse();
    CountUnemployed(isNewSlice);
    for(const auto& dwelling : dwellings_)
    {
        Consume(*dwelling, isNewSlice);
        UpdateSatisfaction(*dwelling);
        Starve(*dwelling);
        Grow(*dwelling);
    }
    ReportDeaths(gf);
    Supply();
    if(GetNumIdle() > 0)
        GetPlayer().FindWarehouseForAllJobs();
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
        wh->CheckRecruiting();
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

unsigned Population::GetUnemploymentPenalty() const
{
    return getActiveContent().GetPopulation()->GetUnemploymentPenalty(GetUnemployment());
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
        // Kommt es bei dieser Versorgung zu neuen Siedlern?
        if(GetGFsToNextSettler(*dwelling))
            result.births += residents * content.GetPopulation()->growth;
    }
    return result;
}

void Population::Consume(Dwelling& dwelling, const bool isNewSlice)
{
    const unsigned residents = dwelling.GetNumResidents();
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const unsigned temperature = GetTemperature(*dwelling.building);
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
        const uint32_t needed = residents * need.GetAmountAt(temperature);
        const uint32_t used = std::min(needed, state.stock);
        state.stock -= used;
        state.needed.front() += needed;
        state.used.front() += used;
        // Zeit ohne: ganz ohne wächst sie mit der Zeit, mit der Hälfte bleibt sie gleich, sonst sinkt sie
        if(need.deadlyGFs == 0 || temperature >= need.deadlyBelow || needed == 0)
            state.shortage = 0;
        else
        {
            const int64_t missing = static_cast<int64_t>(needed) - used;
            const int64_t change =
              static_cast<int64_t>(INTERVAL) * MILLI * (missing - static_cast<int64_t>(used)) / needed;
            state.shortage = static_cast<uint32_t>(std::clamp<int64_t>(static_cast<int64_t>(state.shortage) + change, 0,
                                                                       static_cast<int64_t>(need.deadlyGFs) * MILLI));
        }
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
    const unsigned residents = dwelling.GetNumResidents(), beds = GetNumBeds(dwelling);
    if(residents > beds)
        result = result * beds / residents;
    // Arbeitslose im ganzen Land
    const unsigned penalty = GetUnemploymentPenalty();
    dwelling.satisfaction = result - std::min(result, penalty);
}

void Population::Grow(Dwelling& dwelling)
{
    const Content& content = getActiveContent();
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[i]];
        if(need.growthFrom > 0 && dwelling.needs[i].GetFulfilment() < need.growthFrom)
            return;
    }
    dwelling.growth += dwelling.GetNumResidents() * content.GetPopulation()->growth;
    while(dwelling.growth >= UNIT)
    {
        dwelling.growth -= UNIT;
        ++numBorn_;
        GetPlayer().IncreaseInventoryJob(Job::Helper, 1);
        GetPlayer().CountHelpersCreated(1);
        AddIdle(dwelling, Job::Helper, 1);
        // Ist hier kein Bett mehr frei, zieht er in das nächste freie. Gibt es keins, bleibt er
        if(dwelling.GetNumResidents() + GetReservedBeds(dwelling) <= GetNumBeds(dwelling))
            continue;
        Dwelling* target = FindFreeBed(dwelling.building->GetPos(), dwelling.estate, &dwelling);
        if(target && world_.GetRoadPathFinder().PathExists(*dwelling.building, *target->building, false))
            MoveIdle(dwelling, Job::Helper, *target);
    }
}

std::optional<unsigned> Population::GetGFsToNextSettler(const Dwelling& dwelling) const
{
    const Content& content = getActiveContent();
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
    {
        const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[i]];
        if(need.growthFrom > 0 && dwelling.needs[i].GetFulfilment() < need.growthFrom)
            return std::nullopt;
    }
    const unsigned perStep = dwelling.GetNumResidents() * content.GetPopulation()->growth;
    if(perStep == 0)
        return std::nullopt;
    return (UNIT - std::min(UNIT, dwelling.growth) + perStep - 1u) / perStep * INTERVAL;
}

void Population::Starve(Dwelling& dwelling)
{
    const Content& content = getActiveContent();
    std::optional<unsigned> cause;
    for(unsigned i = 0; i < dwelling.needs.size() && !cause; ++i)
    {
        const unsigned need = GetNeedsOf(dwelling)[i];
        const unsigned deadlyGFs = content.GetNeeds()[need].deadlyGFs;
        if(deadlyGFs > 0 && dwelling.needs[i].shortage >= deadlyGFs * MILLI)
            cause = need;
    }
    if(!cause || dwelling.GetNumResidents() == 0)
    {
        dwelling.dying = 0;
        return;
    }
    // Der erste stirbt sofort, danach einer nach dem anderen
    if(dwelling.dying == 0)
        dwelling.dying = UNIT;
    else
        dwelling.dying += dwelling.GetNumResidents() * content.GetPopulation()->dying;
    while(dwelling.dying >= UNIT)
    {
        if(!KillOne(dwelling, *cause))
        {
            dwelling.dying = UNIT;
            return;
        }
        dwelling.dying = std::max(1u, dwelling.dying - UNIT);
    }
}

bool Population::KillOne(Dwelling& dwelling, const unsigned need)
{
    // Zuerst, wer keine Arbeit hat (Kinder, Alte), dann Träger, zuletzt die anderen Arbeiter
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
    } else
    {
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
    ++numDead_[need];
    ++newDead_[need];
    deathPlace_[need] = dwelling.building->GetPos();
    return true;
}

void Population::ReportDeaths(const unsigned gf)
{
    if(lastReportGF_ > 0 && gf < lastReportGF_ + REPORT_GFS)
        return;
    for(unsigned need = 0; need < newDead_.size(); ++need)
    {
        if(newDead_[need] == 0)
            continue;
        const unsigned num = newDead_[need];
        const std::string text = std::to_string(num) + (num == 1 ? " settler " : " settlers ")
                                 + getActiveContent().GetNeeds()[need].deadlyText + ".";
        GetPlayer().SendPostMessage(std::make_unique<PostMsg>(gf, text, PostCategory::Economy, deathPlace_[need]));
        newDead_[need] = 0;
        lastReportGF_ = gf;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Versorgung

unsigned Population::GetNumFetchers(const Dwelling& dwelling) const
{
    const unsigned perFetcher = getActiveContent().GetPopulation()->residentsPerFetcher;
    return (dwelling.GetNumResidents() + perFetcher - 1u) / perFetcher;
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
    if(!distance || *distance + 1u > getActiveContent().GetTransport().maxDistance)
        return std::nullopt;
    return *distance + 1u;
}

bool Population::NeedsMore(const Dwelling& dwelling, const unsigned needIdx) const
{
    const uint32_t perStep = dwelling.GetNumResidents() * GetAmountPerSettler(dwelling, needIdx);
    const uint32_t steps =
      getActiveContent().GetPopulation()->homeMinutes * STEPS_PER_10_MINUTES / NeedState::NUM_SLICES;
    const NeedState& state = dwelling.needs[needIdx];
    return perStep > 0 && state.stock + state.incoming <= perStep * steps;
}

bool Population::MayTake(const unsigned estate, const unsigned need, const GoodType ware, const bool take)
{
    return GetPlayer().GetWareDistribution().GetInputs().TakeForHousehold(estate, need, ware, take);
}

void Population::AddToStock(Dwelling& dwelling, const GoodType ware)
{
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    for(unsigned i = 0; i < dwelling.needs.size(); ++i)
        dwelling.needs[i].stock += needs[GetNeedsOf(dwelling)[i]].GetGives(ware) * (UNIT / 100u);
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
        if(warehouse)
            warehouse->AddToInventory(GoodCounts::make(need.returns, 1), true, WareSource::Returned);
        else
            ReturnTools(*dwelling.building, {need.returns});
    }
}

void Population::SupplyFromOwnStore(Dwelling& dwelling, const unsigned needIdx)
{
    nobBaseWarehouse& wh = *dwelling.GetWarehouse();
    const unsigned needId = GetNeedsOf(dwelling)[needIdx];
    const Need& need = getActiveContent().GetNeeds()[needId];
    for(unsigned i = 0; i < MAX_FROM_OWN_STORE && NeedsMore(dwelling, needIdx); ++i)
    {
        const auto it = helpers::find_if(need.satisfiers, [&](const Need::Satisfier& entry) {
            return wh.GetNumRealWares(entry.ware) > 0 && MayTake(dwelling.estate, needId, entry.ware, false);
        });
        if(it == need.satisfiers.end())
            return;
        MayTake(dwelling.estate, needId, it->ware, true);
        wh.TakeWares(it->ware, 1, WareUse::Household);
        AddToStock(dwelling, it->ware);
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
        if(need.GetGives(good) == 0 || !NeedsMore(*dwelling, i) || !MayTake(dwelling->estate, needIds[i], good, false))
            continue;
        MayTake(dwelling->estate, needIds[i], good, true);
        AddToStock(*dwelling, good);
        ReturnEmpties(*dwelling, need, nullptr);
        return true;
    }
    return false;
}

GoodType Population::FindWareFor(const Dwelling& dwelling, const unsigned needIdx, const nobBaseWarehouse& warehouse,
                                 const unsigned maxVolume)
{
    if(!NeedsMore(dwelling, needIdx))
        return GoodType::Nothing;
    const Content& content = getActiveContent();
    const unsigned need = GetNeedsOf(dwelling)[needIdx];
    for(const Need::Satisfier& entry : content.GetNeeds()[need].satisfiers)
    {
        if(content.GetVolume(entry.ware) <= maxVolume && warehouse.GetNumRealWares(entry.ware) > 0
           && MayTake(dwelling.estate, need, entry.ware, false))
            return entry.ware;
    }
    return GoodType::Nothing;
}

std::pair<nobBaseWarehouse*, unsigned> Population::FindSource(const Dwelling& dwelling, const unsigned needIdx)
{
    const TransportRules& transport = getActiveContent().GetTransport();
    std::vector<nobBaseWarehouse*> sources;
    for(nobBaseWarehouse* wh : GetPlayer().GetBuildingRegister().GetStorehouses())
    {
        // Der Weg über die Straßen ist nie kürzer als die Luftlinie
        if(world_.CalcDistance(dwelling.building->GetPos(), wh->GetPos()) <= transport.maxDistance
           && FindWareFor(dwelling, needIdx, *wh, transport.capacity) != GoodType::Nothing)
            sources.push_back(wh);
    }
    std::pair<nobBaseWarehouse*, unsigned> result(nullptr, 0u);
    if(sources.empty())
        return result;
    GameWorld& world = world_;
    world.GetRoadPathFinder().Explore(
      {dwelling.building}, transport.maxDistance, [&](const noRoadNode& node, const unsigned length) {
          const auto it = helpers::find_if(
            sources, [&node](const nobBaseWarehouse* wh) { return static_cast<const noRoadNode*>(wh) == &node; });
          if(it == sources.end())
              return false;
          result = {*it, length};
          return true;
      });
    return result;
}

bool Population::SendForWares(Dwelling& dwelling, const unsigned needIdx)
{
    // Er geht auf Straßen, also zählt der Weg über die Straßen (Nutzer 2026-12-28)
    nobBaseWarehouse* const warehouse = FindSource(dwelling, needIdx).first;
    if(!warehouse)
        return false;
    const Content& content = getActiveContent();
    const std::vector<unsigned>& needIds = GetNeedsOf(dwelling);
    const unsigned capacity = content.GetTransport().capacity;
    // Seine Ladung: zuerst dieses Bedürfnis, dann die anderen
    std::vector<GoodType> wares;
    unsigned volume = 0;
    for(unsigned n = 0; n < dwelling.needs.size(); ++n)
    {
        const unsigned idx = n == 0 ? needIdx : n <= needIdx ? n - 1u : n;
        while(true)
        {
            const GoodType ware = FindWareFor(dwelling, idx, *warehouse, capacity - volume);
            if(ware == GoodType::Nothing)
                break;
            MayTake(dwelling.estate, needIds[idx], ware, true);
            warehouse->TakeWares(ware, 1, WareUse::Household);
            volume += content.GetVolume(ware);
            wares.push_back(ware);
            for(unsigned i = 0; i < dwelling.needs.size(); ++i)
                dwelling.needs[i].incoming += content.GetNeeds()[needIds[i]].GetGives(ware) * (UNIT / 100u);
        }
    }
    RTTR_Assert(!wares.empty());
    const MapPoint home = dwelling.building->GetPos();
    auto& villager = world_.AddFigure(home, std::make_unique<nofVillager>(home, static_cast<unsigned char>(playerId_),
                                                                          *dwelling.building, *warehouse,
                                                                          std::move(wares), needIds[needIdx]));
    dwelling.fetchers.push_back(&villager);
    villager.Start();
    return true;
}

void Population::OrderFromFar(const Dwelling& dwelling, const unsigned needIdx)
{
    if(!NeedsMore(dwelling, needIdx))
        return;
    const unsigned needId = GetNeedsOf(dwelling)[needIdx];
    std::vector<GoodType> wares;
    for(const Need::Satisfier& entry : getActiveContent().GetNeeds()[needId].satisfiers)
    {
        if(MayTake(dwelling.estate, needId, entry.ware, false))
            wares.push_back(entry.ware);
    }
    GetPlayer().GetHaulage().SupplyHome(GetPlayer(), wares, *dwelling.building);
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
    const unsigned maxDistance = getActiveContent().GetTransport().maxDistance;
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

bool Population::SendToWater(Dwelling& dwelling, const unsigned needIdx)
{
    const Need& need = getActiveContent().GetNeeds()[GetNeedsOf(dwelling)[needIdx]];
    NeedState& state = dwelling.needs[needIdx];
    const uint32_t portion = need.drink * (UNIT / 100u);
    if(!dwelling.isWaterKnown || !NeedsMore(dwelling, needIdx))
        return false;
    state.incoming += portion;
    const MapPoint home = dwelling.building->GetPos();
    auto& villager = world_.AddFigure(home, std::make_unique<nofVillager>(home, static_cast<unsigned char>(playerId_),
                                                                          *dwelling.building, dwelling.waterRoute,
                                                                          GetNeedsOf(dwelling)[needIdx]));
    dwelling.fetchers.push_back(&villager);
    villager.Start();
    return true;
}

void Population::Supply()
{
    const Content& content = getActiveContent();
    GameWorld& world = world_;
    // Wessen Vorrat am kürzesten reicht, kommt zuerst dran. Bei Mangel haben viele Häuser gar nichts: Dann das, dem es
    // in den letzten 10 Minuten am schlechtesten ging. So hungern alle gleich, nicht immer dieselben Häuser
    struct Entry
    {
        uint64_t left;
        unsigned fulfilment, dwelling, need;
        bool operator<(const Entry& rhs) const
        {
            return std::tie(left, fulfilment, dwelling, need)
                   < std::tie(rhs.left, rhs.fulfilment, rhs.dwelling, rhs.need);
        }
    };
    std::vector<Entry> entries;
    for(unsigned d = 0; d < dwellings_.size(); ++d)
    {
        Dwelling& dwelling = *dwellings_[d];
        if(dwelling.GetNumResidents() == 0)
            continue;
        for(unsigned n = 0; n < dwelling.needs.size(); ++n)
        {
            const uint32_t have = dwelling.needs[n].stock + dwelling.needs[n].incoming;
            const uint32_t perStep = dwelling.GetNumResidents() * GetAmountPerSettler(dwelling, n);
            if(NeedsMore(dwelling, n))
            {
                // Unter dem Bedarf einer Minute gilt der Vorrat als leer
                const uint64_t left =
                  static_cast<uint64_t>(have) / perStep / (STEPS_PER_10_MINUTES / NeedState::NUM_SLICES);
                entries.push_back({left, dwelling.needs[n].GetFulfilment(), d, n});
            }
        }
        if(helpers::contains_if(GetNeedsOf(dwelling),
                                [&](const unsigned need) { return content.GetNeeds()[need].drink > 0; }))
            UpdateWater(dwelling);
    }
    std::sort(entries.begin(), entries.end());
    for(const Entry& entry : entries)
    {
        Dwelling& dwelling = *dwellings_[entry.dwelling];
        const Need& need = content.GetNeeds()[GetNeedsOf(dwelling)[entry.need]];
        const bool ownsStore = dwelling.GetWarehouse() != nullptr;
        if(ownsStore)
            SupplyFromOwnStore(dwelling, entry.need);
        while(dwelling.fetchers.size() < GetNumFetchers(dwelling))
        {
            bool waresFirst = true;
            if(need.drink > 0 && dwelling.isWaterKnown)
            {
                // Was bringt mehr je Zeit: ein Gang ins Lager oder ans Ufer?
                const auto getCost = [](const uint64_t gfs, const unsigned gives) { return gfs * 100u / gives; };
                const uint64_t drinkCost =
                  getCost(2u * dwelling.waterRoute.size() * WALK_GFS + content.GetPopulation()->drinkGFs, need.drink);
                const auto [source, distance] = FindSource(dwelling, entry.need);
                waresFirst = source && getCost(2u * distance * WALK_GFS, need.satisfiers.front().gives) < drinkCost;
            }
            if(!(waresFirst && !ownsStore && SendForWares(dwelling, entry.need))
               && !(need.drink > 0 && SendToWater(dwelling, entry.need))
               && !(!waresFirst && !ownsStore && !dwelling.isWaterKnown && SendForWares(dwelling, entry.need)))
            {
                OrderFromFar(dwelling, entry.need);
                break;
            }
        }
    }
}

void Population::FetcherTakesWares(const nofVillager& villager, nobBaseWarehouse& warehouse)
{
    const Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    for(const GoodType ware : villager.GetWares())
    {
        for(const unsigned need : GetNeedsOf(*dwelling))
        {
            if(getActiveContent().GetNeeds()[need].GetGives(ware) > 0)
                ReturnEmpties(*dwelling, getActiveContent().GetNeeds()[need], &warehouse);
        }
    }
}

void Population::FetcherWithoutWares(const nofVillager& villager)
{
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        uint32_t lost = 0;
        for(const GoodType ware : villager.GetWares())
            lost += getActiveContent().GetNeeds()[needIds[i]].GetGives(ware) * (UNIT / 100u);
        dwelling->needs[i].incoming -= std::min(dwelling->needs[i].incoming, lost);
    }
}

void Population::FetcherBack(nofVillager& villager)
{
    Dwelling* dwelling = FindDwelling(villager.GetHomeBuilding());
    if(!dwelling)
        return;
    helpers::erase(dwelling->fetchers, &villager);
    // Für das Gebäudefenster: was die Bewohner in den letzten 10 Minuten verbraucht haben (T75)
    if(auto* building = dynamic_cast<nobUsual*>(dwelling->building); building && !villager.IsDrinking())
    {
        for(const GoodType ware : villager.GetWares())
            building->CountWare(WorkTimeMeasure::WareFlow::Residents, ware);
    }
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    const auto arrive = [](NeedState& state, const uint32_t amount) {
        state.incoming -= std::min(state.incoming, amount);
        state.stock += amount;
    };
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        if(villager.IsDrinking())
        {
            if(needIds[i] == villager.GetNeed())
                arrive(dwelling->needs[i], needs[needIds[i]].drink * (UNIT / 100u));
            continue;
        }
        for(const GoodType ware : villager.GetWares())
            arrive(dwelling->needs[i], needs[needIds[i]].GetGives(ware) * (UNIT / 100u));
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
        FetcherWithoutWares(villager);
        return;
    }
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = GetNeedsOf(*dwelling);
    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        const uint32_t lost = needIds[i] == villager.GetNeed() ? needs[needIds[i]].drink * (UNIT / 100u) : 0u;
        dwelling->needs[i].incoming -= std::min(dwelling->needs[i].incoming, lost);
    }
    // Ein Haus versperrt den Weg zum Wasser: neu suchen
    dwelling->isWaterKnown = false;
    dwelling->nextWaterSearchGF = 0;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Bedarf und Anzeige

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
            uint64_t sum = 0;
            unsigned residents = 0;
            for(const auto& dwelling : dwellings_)
            {
                if(dwelling->estate != estate)
                    continue;
                residents += dwelling->GetNumResidents();
                uint64_t needed =
                  static_cast<uint64_t>(dwelling->GetNumResidents()) * GetAmountPerSettler(*dwelling, i);
                if(need.drink > 0 && dwelling->isWaterKnown)
                {
                    // So viel schaffen die Abholer am Ufer
                    const uint64_t tripGFs =
                      2u * dwelling->waterRoute.size() * WALK_GFS + content.GetPopulation()->drinkGFs;
                    const uint64_t drinkable = static_cast<uint64_t>(GetNumFetchers(*dwelling)) * need.drink * INTERVAL
                                               * STEPS_PER_10_MINUTES * DRINK_TIME_PERCENT / 100u / tripGFs;
                    needed -= std::min(needed, drinkable);
                }
                sum += needed;
            }
            if(sum > 0)
                result.push_back({estate, needIds[i], static_cast<unsigned>(sum), residents});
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

void Population::Serialize(SerializedGameData& sgd) const
{
    sgd.PushVarSize(static_cast<unsigned>(dwellings_.size()));
    for(const auto& dwelling : dwellings_)
    {
        sgd.PushObject(dwelling->building);
        sgd.PushUnsignedChar(static_cast<uint8_t>(dwelling->estate));
        sgd.PushVarSize(static_cast<unsigned>(dwelling->idle.size()));
        for(const auto& entry : dwelling->idle)
        {
            helpers::pushEnum<uint8_t>(sgd, entry.first);
            sgd.PushUnsignedInt(entry.second);
        }
        sgd.PushObjectContainer(dwelling->away);
        sgd.PushObjectContainer(dwelling->fetchers, true);
        sgd.PushUnsignedChar(static_cast<uint8_t>(dwelling->needs.size()));
        for(const NeedState& need : dwelling->needs)
        {
            sgd.PushUnsignedInt(need.stock);
            sgd.PushUnsignedInt(need.incoming);
            helpers::pushContainer(sgd, need.needed);
            helpers::pushContainer(sgd, need.used);
            sgd.PushUnsignedInt(need.shortage);
        }
        sgd.PushUnsignedInt(dwelling->growth);
        sgd.PushUnsignedInt(dwelling->dying);
        sgd.PushUnsignedInt(dwelling->satisfaction);
        helpers::pushContainer(sgd, dwelling->waterRoute);
        sgd.PushUnsignedInt(dwelling->nextWaterSearchGF);
        sgd.PushBool(dwelling->isWaterKnown);
    }
    sgd.PushObjectContainer(homeless_);
    sgd.PushUnsignedInt(nextRunGF_);
    sgd.PushUnsignedInt(stepsInSlice_);
    sgd.PushBool(startSettlers_.has_value());
    if(startSettlers_)
    {
        sgd.PushUnsignedInt(*startSettlers_);
        sgd.PushUnsignedInt(*startSoldiers_);
    }
    sgd.PushUnsignedInt(numBorn_);
    helpers::pushContainer(sgd, idleSum_);
    helpers::pushContainer(sgd, settlerSum_);
    sgd.PushUnsignedInt(lastReportGF_);
    sgd.PushVarSize(static_cast<unsigned>(numDead_.size()));
    for(unsigned i = 0; i < numDead_.size(); ++i)
    {
        sgd.PushUnsignedInt(numDead_[i]);
        sgd.PushUnsignedInt(newDead_[i]);
        sgd.PushUnsignedInt(savedReturns_[i]);
        helpers::pushPoint(sgd, deathPlace_[i]);
    }
}

void Population::Deserialize(SerializedGameData& sgd)
{
    const Content& content = getActiveContent();
    dwellings_.clear();
    dwellings_.resize(sgd.PopVarSize());
    for(auto& dwelling : dwellings_)
    {
        dwelling = std::make_unique<Dwelling>();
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
            need.stock = sgd.PopUnsignedInt();
            need.incoming = sgd.PopUnsignedInt();
            helpers::popContainer(sgd, need.needed);
            helpers::popContainer(sgd, need.used);
            need.shortage = sgd.PopUnsignedInt();
        }
        dwelling->growth = sgd.PopUnsignedInt();
        dwelling->dying = sgd.PopUnsignedInt();
        dwelling->satisfaction = sgd.PopUnsignedInt();
        helpers::popContainer(sgd, dwelling->waterRoute);
        dwelling->nextWaterSearchGF = sgd.PopUnsignedInt();
        dwelling->isWaterKnown = sgd.PopBool();
    }
    sgd.PopObjectContainer(homeless_);
    nextRunGF_ = sgd.PopUnsignedInt();
    stepsInSlice_ = sgd.PopUnsignedInt();
    if(sgd.PopBool())
    {
        startSettlers_ = sgd.PopUnsignedInt();
        startSoldiers_ = sgd.PopUnsignedInt();
    }
    numBorn_ = sgd.PopUnsignedInt();
    helpers::popContainer(sgd, idleSum_);
    helpers::popContainer(sgd, settlerSum_);
    lastReportGF_ = sgd.PopUnsignedInt();
    numDead_.resize(sgd.PopVarSize());
    newDead_.resize(numDead_.size());
    savedReturns_.resize(numDead_.size());
    deathPlace_.resize(numDead_.size());
    for(unsigned i = 0; i < numDead_.size(); ++i)
    {
        numDead_[i] = sgd.PopUnsignedInt();
        newDead_[i] = sgd.PopUnsignedInt();
        savedReturns_[i] = sgd.PopUnsignedInt();
        deathPlace_[i] = sgd.PopMapPoint();
    }
}

} // namespace civ

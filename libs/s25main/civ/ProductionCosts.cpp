// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/ProductionCosts.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "civ/WareValues.h"
#include "helpers/EnumRange.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include <algorithm>

namespace civ {

namespace {
    /// So lange müssen die Gebäude eines Typs zusammen gearbeitet haben, damit ihre Messung gilt (Spielminuten)
    constexpr unsigned MIN_MEASURED_MINUTES = 3;
    /// Solange nichts gemessen ist: So viele Tausendstel seiner Arbeitszeit ist jemand beschäftigt (mit Pausen)
    constexpr uint64_t USUAL_LABOUR = 1150;
    /// Höchstens so viele Mal so lange wie die Arbeit zählt das Holen der Waren. Ein Gebäude, das fast nie arbeitet,
    /// sagt nichts über den normalen Aufwand
    constexpr uint64_t MAX_FETCHING = 3;
    /// Weg zum nächsten Lager, solange es keine Gebäude gibt (Knoten, wie in Haulage.cpp für die Zahl der Träger)
    constexpr unsigned USUAL_DISTANCE = 18;
    /// Ein Knoten Weg dauert auf ebener Straße so viele GFs
    constexpr unsigned GFS_PER_NODE = 20;
    /// Der Bauarbeiter baut jede Ware in 8 Schritten ein (nofBuilder: 40 GFs Arbeit und 17 GFs Weg)
    constexpr Worth BUILDING_GFS_PER_WARE = 8 * (40 + 17);
    /// Solange die Lagerträger in der Bilanzlänge weniger gelaufen sind als so viele Gänge über den üblichen Weg, ist
    /// der Preis der Wege noch nicht zu messen. Bis dahin gelten diese Gänge
    constexpr int64_t USUAL_TRIPS = 20;
    /// Der Lohn nähert sich dem Markt in so vielen Rechnungen: 60 mal 200 GFs sind 10 Spielminuten
    constexpr Worth WAGE_STEPS = 60;
    /// Höchster Ertrag je Minute: Das Gebäude ist nach 1 Minute bezahlt
    constexpr int64_t MAX_YIELD = 1000000;
    /// Felder eines Bauern, Winzers oder Köhlers
    constexpr int64_t FIELD_NODES = 12;

    int64_t getNodesInRadius(const unsigned radius)
    {
        return 3 * static_cast<int64_t>(radius) * (radius + 1);
    }

    /// Fläche in Knoten, die ein Gebäude mit diesem Rezept für sich allein braucht: der Wald des Holzfällers mit seinem
    /// Förster, die Felder einer Farm
    int64_t calcOwnNodes(const civai::Recipe& recipe, const std::list<nobUsual*>& buildings, const Worth stepsPerMinute,
                         const unsigned foresterPercent)
    {
        switch(recipe.source.kind)
        {
            // Ohne Förster fällt er Bäume, die schon da sind, und der Platz ist danach frei
            case civai::SourceKind::Trees: return getNodesInRadius(recipe.reach) * foresterPercent / 100;
            case civai::SourceKind::Land: return FIELD_NODES;
            case civai::SourceKind::Plantable: break;
            default: return 0;
        }
        const LuaWork* work = getActiveContent().GetLuaWork(recipe.building);
        const CustomMapObject* plant = getActiveContent().GetMapObject(recipe.source.index);
        if(!work || !plant)
            return 0;
        // Felder, die gleichzeitig wachsen: gesäte je Minute mal Minuten bis zur Ernte
        unsigned growth = 0, num = 0;
        for(const nobUsual* building : buildings)
        {
            if(const unsigned here = building->GetPlantGrowth(recipe.group))
            {
                growth += here;
                ++num;
            }
        }
        growth = num > 0 ? std::max(1u, growth / num) : MAX_GROWTH;
        const int64_t growing = stepsPerMinute * static_cast<int64_t>(plant->growGFs) * MAX_GROWTH
                                / (static_cast<int64_t>(growth) * EconomyStatistics::GetGFsPerMinute() * AMOUNT_UNIT);
        return std::min(getNodesInRadius(work->plantRadius), growing);
    }
} // namespace

unsigned getStartUpEnd(const nobUsual& building)
{
    const unsigned started = building.GetStartedGF();
    return started == nobUsual::NO_GF ? started : started + START_UP_MINUTES * EconomyStatistics::GetGFsPerMinute();
}

bool TypeWork::IsMeasured() const
{
    return workedGFs >= MIN_MEASURED_MINUTES * EconomyStatistics::GetGFsPerMinute();
}

unsigned TypeWork::GetNum(const std::vector<std::pair<GoodType, unsigned>>& wares, const GoodType good)
{
    const auto it = helpers::find_if(wares, [good](const auto& entry) { return entry.first == good; });
    return it == wares.end() ? 0u : it->second;
}

WorkOfTypes measureWork(const GamePlayer& player)
{
    WorkOfTypes result;
    const auto addWares = [](std::vector<std::pair<GoodType, unsigned>>& sums,
                             const std::vector<std::pair<GoodType, unsigned>>& wares) {
        for(const auto& [good, num] : wares)
        {
            const GoodType cur = good;
            const auto it = helpers::find_if(sums, [cur](const auto& entry) { return entry.first == cur; });
            if(it == sums.end())
                sums.emplace_back(good, num);
            else
                it->second += num;
        }
    };
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        TypeWork& work = result[bld];
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
        {
            const unsigned since = getStartUpEnd(*building);
            if(since == nobUsual::NO_GF)
                continue;
            const WorkTimeMeasure::Totals totals = building->GetWorkTotals(since);
            work.workedGFs += totals.workedGFs;
            work.fetchGFs += totals.fetchGFs;
            work.breakGFs += totals.breakGFs;
            work.targetGFs += totals.targetGFs;
            addWares(work.made, building->GetRecentWares(WorkTimeMeasure::WareFlow::Made, since));
            addWares(work.used, building->GetRecentWares(WorkTimeMeasure::WareFlow::Used, since));
        }
    }
    return result;
}

struct ProductionCosts::Activity
{
    /// Stellen je Gebäude (der Arbeiter und seine Träger)
    unsigned people = 1;
    unsigned numBuildings = 0;
    /// Gebäude, die weder der Spieler noch die Gesamtverteilung angehalten hat
    unsigned numRunning = 0;
    /// Zeit, in der seine Leute für die Herstellung da waren: Arbeit, Holen und der Teil der Pausen, der dazugehört
    uint64_t activeGFs = 0;
    /// Wert des Gebäudes mit Bauplatz und eigener Fläche
    Worth value = 0;
};

Worth ProductionCosts::GetTransportCost(const GoodType good, const unsigned distance) const
{
    return static_cast<Worth>(getActiveContent().GetVolume(good)) * static_cast<Worth>(distance) * transportRate_
           / YIELD_UNIT;
}

Worth ProductionCosts::GetBuildingWork(const std::vector<std::pair<GoodType, unsigned>>& wares) const
{
    const Worth perWare = GetWage() * BUILDING_GFS_PER_WARE / static_cast<Worth>(EconomyStatistics::GetGFsPerMinute());
    Worth result = 0;
    for(const auto& [good, amount] : wares)
        result += static_cast<Worth>(amount) * (perWare + GetTransportCost(good, typicalDistance_));
    return result;
}

Worth ProductionCosts::CalcGoodsPerSettler(const GamePlayer& player, const WareValues& values,
                                           const bool atNormalPrices, const unsigned gf) const
{
    const auto getPrice = [&](const GoodType good) {
        return atNormalPrices ? values.GetBase(good) : values.GetWorth(good);
    };
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const std::vector<Need>& needs = getActiveContent().GetNeeds();
    // Was die Haushalte in 10 Minuten brauchen, in Hundertsteln einer Einheit je Siedler, mal 1000. Kalte Orte brauchen
    // mehr Brennholz, heiße mehr Wasser, und was jemand am Ufer trinkt, kostet nichts
    std::vector<Worth> amounts(needs.size(), 0);
    unsigned residents = 0;
    for(const Population::Demand& demand : player.GetPopulation().GetDemand())
    {
        amounts[demand.need] += static_cast<Worth>(demand.amount) * 1000;
        residents = std::max(residents, demand.residents);
    }
    for(unsigned i = 0; i < needs.size(); ++i)
        amounts[i] = residents > 0 ? amounts[i] / residents : static_cast<Worth>(needs[i].amount) * 1000;
    // Zu den Preisen von heute zählt nur, was es zu kaufen gibt: Fehlt die Hälfte, isst jeder nur halb so viel.
    // Beispiel: Die Hälfte der Nahrung fehlt, sie kostet das 5,7-Fache. Ein Siedler gibt für sein halbes Essen 2,8-mal
    // so viel aus wie sonst. Fehlt noch mehr, endet der Preis beim Zehnfachen. Dann sinkt auch die Menge hier nicht
    // weiter: Sonst kostete das Leben bei großem Hunger wieder weniger als bei kleinem
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    const auto getBought = [&](const Need& need, const Worth amount) {
        const std::optional<unsigned> group = data.FindGroup(need.wares);
        const unsigned scarcity = need.wares.size() == 1u ? values.GetScarcity(need.wares.front()) :
                                  group                   ? values.GetGroupScarcity(*group) :
                                                            SCARCITY_UNIT;
        if(atNormalPrices || scarcity <= SCARCITY_UNIT)
            return amount;
        constexpr unsigned step = SCARCITY_UNIT / 100;
        unsigned counted = SCARCITY_UNIT;
        while(counted < scarcity && calcPriceRise(counted, need.priceRise) < MAX_SCARCITY)
            counted += step;
        return amount * SCARCITY_UNIT / counted;
    };
    Worth result = 0;
    for(unsigned i = 0; i < needs.size(); ++i)
    {
        const Need& need = needs[i];
        // Preis einer Einheit in Tausendsteln, mal 100: nach den Waren, die sie zuletzt verbraucht haben. Noch keine:
        // die billigste, die der Spieler bekommen kann
        Worth spent = 0, units = 0, cheapest = -1;
        // Der leere Eimer kommt zurück und zählt nicht als verbraucht
        const Worth returned =
          need.returns != GoodType::Nothing ? getPrice(need.returns) * static_cast<Worth>(need.returnAmount) / 100 : 0;
        for(const Need::Satisfier& entry : need.satisfiers)
        {
            if(values.GetBase(entry.ware) <= 0 || entry.gives == 0)
                continue;
            const Worth price = std::max<Worth>(0, getPrice(entry.ware) - returned);
            const auto used = static_cast<Worth>(stats.GetUsed(entry.ware, WareUse::Household, BALANCE_MINUTES, gf));
            spent += used * price * 100;
            units += used * static_cast<Worth>(entry.gives);
            const Worth perUnit = price * 100 / static_cast<Worth>(entry.gives);
            if(values.IsObtainable(entry.ware) && (cheapest < 0 || perUnit < cheapest))
                cheapest = perUnit;
        }
        const Worth perUnit = units > 0 ? spent / units : std::max<Worth>(0, cheapest);
        // Hundertstel mal 1000 in 10 Minuten: durch 100 * 1000 * 10
        result += getBought(need, amounts[i]) * perUnit / 1000000;
    }
    return result;
}

Worth ProductionCosts::FindMarketWage(const GamePlayer& player, const EconomySnapshot& snapshot,
                                      const WareValues& values, const WorkOfTypes& work,
                                      const helpers::EnumArray<Activity, BuildingType>& activities) const
{
    const PopulationBalance balance = player.GetPopulation().CalcBalance(snapshot);
    int64_t missing = balance.GetSettlersNeeded() - balance.GetSettlersAvailable();
    if(missing <= 0)
        return living_;
    // Was eine Minute in jedem Gebäudetyp einbringt: seine Waren minus die verbrauchten, durch die Arbeitszeit
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    struct Jobs
    {
        Worth perMinute;
        int64_t num;
    };
    std::vector<Jobs> jobs;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const Activity& activity = activities[bld];
        if(!work[bld].IsMeasured() || activity.numRunning == 0 || data.products[bld].products.empty())
            continue;
        Worth income = 0;
        std::vector<GoodType> counted;
        for(const GoodType good : data.products[bld].products)
        {
            if(helpers::contains(counted, good))
                continue;
            counted.push_back(good);
            income += static_cast<Worth>(work[bld].GetMade(good)) * values.GetWorth(good);
        }
        counted.clear();
        for(const InputSlot& slot : BLD_WORK_DESC[bld].inputs)
        {
            for(const GoodType good : slot.wares)
            {
                if(helpers::contains(counted, good))
                    continue;
                counted.push_back(good);
                income -= static_cast<Worth>(work[bld].GetUsed(good)) * values.GetWorth(good);
            }
        }
        const auto minutes = static_cast<Worth>(activity.activeGFs * activity.people);
        jobs.push_back({income * static_cast<Worth>(EconomyStatistics::GetGFsPerMinute()) / std::max<Worth>(1, minutes),
                        static_cast<int64_t>(activity.numRunning) * activity.people * 100});
    }
    std::sort(jobs.begin(), jobs.end(), [](const Jobs& lhs, const Jobs& rhs) { return lhs.perMinute < rhs.perMinute; });
    // So viele Stellen bleiben leer, die am wenigsten einbringenden zuerst
    for(const Jobs& entry : jobs)
    {
        missing -= entry.num;
        if(missing < 0)
            return std::clamp(entry.perMinute, std::min(living_, WORTH_UNIT), WORTH_UNIT);
    }
    return jobs.empty() ? living_ : std::max(living_, WORTH_UNIT);
}

void ProductionCosts::Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                             const WareValues& values, const WorkOfTypes& work, const WarehouseDistances& distances,
                             const unsigned gf, const unsigned round, const unsigned numFirst)
{
    const GameWorldBase& world = player.GetGameWorld();
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const std::vector<civai::Recipe>& recipes = forecast.GetGraph().GetRecipes();
    const auto gfsPerMinute = static_cast<int64_t>(EconomyStatistics::GetGFsPerMinute());
    const auto windowGFs = static_cast<int64_t>(forecast.GetMeasuredGFs());

    // 1. Was die Gebäude getan haben und wie viel Arbeit in jeder Minute steckt, in der sie herstellen
    helpers::EnumArray<Activity, BuildingType> activities;
    uint64_t allWorked = 0, allActive = 0, allTargets = 0, allBreaks = 0;
    uint64_t distanceSum = 0, numDistances = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        Activity& activity = activities[bld];
        activity.people = 1u + getNumPorterPlaces(world, bld);
        for(const nobUsual* building : buildings.GetBuildings(bld))
        {
            ++activity.numBuildings;
            activity.numRunning += building->IsProductionStopped() ? 0u : 1u;
        }
        const TypeWork& own = work[bld];
        const uint64_t active = own.workedGFs + std::min(own.fetchGFs, MAX_FETCHING * own.workedGFs);
        activity.activeGFs = active + own.breakGFs * active / std::max({own.targetGFs, active, uint64_t(1)});
        allWorked += own.workedGFs;
        allActive += activity.activeGFs;
        allTargets += own.targetGFs;
        allBreaks += own.breakGFs;
        distances_[bld] = distances[bld];
        if(distances[bld] > 0)
        {
            distanceSum += static_cast<uint64_t>(distances[bld]) * activity.numBuildings;
            numDistances += activity.numBuildings;
        }
    }
    typicalDistance_ = static_cast<uint16_t>(numDistances > 0 ? std::max<uint64_t>(1, distanceSum / numDistances) :
                                                                uint64_t(USUAL_DISTANCE));
    const bool isMeasured = allWorked >= static_cast<uint64_t>(MIN_MEASURED_MINUTES * gfsPerMinute);
    const uint64_t usualLabour = isMeasured ? allActive * 1000 / allWorked : USUAL_LABOUR;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const Activity& activity = activities[bld];
        labour_[bld] = static_cast<uint32_t>(
          !BuildingProperties::IsUsual(bld) ?
            0u :
            activity.people * (work[bld].IsMeasured() ? activity.activeGFs * 1000 / work[bld].workedGFs : usualLabour));
    }

    // 2. Der Lohn. Ohne Bevölkerung gibt es keinen Arbeitsmarkt: Es zählt nur die Arbeit
    const bool hasWages = usesPopulation(world) && round > 0;
    if(hasWages)
    {
        // Alles zu den Preisen von heute: Wer hungert, muss für sein Essen mehr verdienen
        goodsPerSettler_ = CalcGoodsPerSettler(player, values, false, gf);
        normalGoodsPerSettler_ = CalcGoodsPerSettler(player, values, true, gf);
        // Ebenso die Miete. Wer kein Bett bekommt, zahlt keine. Beispiel: Halb so viele Betten wie Siedler, jedes
        // kostet das Doppelte: Im Mittel zahlt ein Siedler so viel wie sonst
        const ValueEntry& bed = values.GetBed();
        const Worth rent = GetYieldOf(bed.GetWorth()) * SCARCITY_UNIT / std::max(SCARCITY_UNIT, bed.scarcity.Get());
        living_ = std::max<Worth>(1, goodsPerSettler_ + rent);
        // Mehr, als die Arbeit im Mittel einbringt, kann im Mittel niemand bekommen
        const Worth market =
          std::min(WORTH_UNIT, FindMarketWage(player, snapshot, values, work, activities)) * WAGE_SCALE;
        const Worth step = (market - wage_) / WAGE_STEPS;
        wage_ = round < numFirst || step == 0 ? market : wage_ + step;
    } else
    {
        goodsPerSettler_ = normalGoodsPerSettler_ = living_ = 0;
        wage_ = WORTH_UNIT * WAGE_SCALE;
    }

    // 3. Der Wert der Gebäude: Baukosten, Bauplatz und die Fläche, die sie allein nutzen
    unsigned numForesters = 0, numWoodcutters = 0;
    for(const civai::Renewer& renewer : forecast.GetGraph().GetRenewers())
    {
        if(renewer.source.kind == civai::SourceKind::Trees)
            numForesters += activities[renewer.building].numBuildings;
    }
    for(const civai::Recipe& recipe : recipes)
    {
        if(recipe.source.kind == civai::SourceKind::Trees && recipe.group == 0)
            numWoodcutters += activities[recipe.building].numBuildings;
    }
    const unsigned foresterPercent = numWoodcutters > 0 ? std::min(100u, numForesters * 100u / numWoodcutters) : 0u;
    const Worth smallPlace = values.GetPlace(PlaceSize::Small).GetWorth();
    const auto density = static_cast<Worth>(values.GetPlaceDensity());
    std::vector<Worth> ownLand(recipes.size(), 0);
    helpers::EnumArray<Worth, BuildingType> landSum{};
    helpers::EnumArray<unsigned, BuildingType> numRecipes{};
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        if(!BuildingProperties::IsUsual(recipe.building))
            continue;
        const Worth steps = forecast.GetStepsPerWorkingMinute(recipe.building);
        ownLand[i] = calcOwnNodes(recipe, buildings.GetBuildings(recipe.building), steps, foresterPercent) * density
                     * smallPlace / 1000;
        landSum[recipe.building] += ownLand[i];
        ++numRecipes[recipe.building];
    }
    Worth usualValue = 0, usualPeople = 0, numUsual = 0;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld) || (activities[bld].numBuildings == 0 && !player.IsBuildingEnabled(bld)))
            continue;
        Activity& activity = activities[bld];
        activity.value =
          values.GetBuildingWorth(bld, true) + (numRecipes[bld] > 0 ? landSum[bld] / numRecipes[bld] : 0);
        usualValue += activity.value;
        usualPeople += activity.people;
        ++numUsual;
    }

    // 4. Der Ertrag der Gebäude: was von der Arbeit nach dem Lohn bleibt, durch den Wert aller arbeitenden Gebäude.
    // Jedes zählt nach seiner Anlaufzeit mit der Zeit, die es gearbeitet hat. Hat zu Beginn der Partie noch keins seine
    // Anlaufzeit hinter sich, ist nichts zu messen: Dann gilt ein durchschnittliches Gebäude nach den Spieldaten, das
    // die ganze Zeit arbeitet
    const Worth breaks = allTargets > 0 ? static_cast<Worth>(allBreaks * 1000 / allTargets) : 0;
    const Worth porterGFs = static_cast<Worth>(stats.GetPorterGFs(BALANCE_MINUTES, gf)) * (1000 + breaks) / 1000;
    Worth warehouses = 0;
    for(const nobBaseWarehouse* warehouse : buildings.GetStorehouses())
        warehouses += values.GetBuildingWorth(warehouse->GetBuildingType(), true);
    yield_ = 0;
    if(hasWages && numUsual > 0)
    {
        // Leute, die im Mittel gleichzeitig arbeiten, in Tausendsteln, und der Wert der Gebäude, in denen sie es tun
        Worth workers = porterGFs * 1000 / windowGFs;
        Worth value = warehouses;
        if(!isMeasured)
        {
            workers += usualPeople * static_cast<Worth>(usualLabour) / numUsual;
            value += usualValue / numUsual;
        } else
        {
            for(const auto bld : helpers::enumRange<BuildingType>())
            {
                const auto worked = static_cast<Worth>(work[bld].workedGFs);
                workers += worked * static_cast<Worth>(labour_[bld]) / windowGFs;
                value += activities[bld].value * worked / windowGFs;
            }
        }
        const Worth rest = (WORTH_UNIT - std::min(WORTH_UNIT, GetWage())) * workers / 1000;
        yield_ = std::min<int64_t>(MAX_YIELD, rest * YIELD_UNIT / std::max<Worth>(1, value));
    }

    // 5. Die Förster arbeiten für die Holzfäller
    Worth forestry = 0;
    uint64_t harvestGFs = 0;
    for(const civai::Renewer& renewer : forecast.GetGraph().GetRenewers())
    {
        if(renewer.source.kind == civai::SourceKind::Trees)
        {
            forestry += static_cast<Worth>(work[renewer.building].workedGFs)
                        * (GetMinuteWage(renewer.building) + GetYieldOf(activities[renewer.building].value));
        }
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(numRecipes[bld] > 0 && helpers::contains_if(recipes, [bld](const civai::Recipe& recipe) {
               return recipe.building == bld && recipe.source.kind == civai::SourceKind::Trees;
           }))
            harvestGFs += work[bld].workedGFs;
    }
    const Worth forestryPerMinute = harvestGFs >= static_cast<uint64_t>(MIN_MEASURED_MINUTES * gfsPerMinute) ?
                                      forestry / static_cast<Worth>(harvestGFs) :
                                      0;

    // 6. Was eine Minute kostet, in der ein Gebäude herstellt
    minuteCosts_.assign(recipes.size(), 0);
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        const Worth value = values.GetBuildingWorth(recipe.building, true) + ownLand[i];
        minuteCosts_[i] =
          std::max<Worth>(1, GetMinuteWage(recipe.building) + GetYieldOf(value)
                               + (recipe.source.kind == civai::SourceKind::Trees ? forestryPerMinute : 0));
    }

    // 7. Die Wege: Arbeitszeit der Lagerträger und Ertrag der Lagerhäuser, verteilt nach Volumen mal Weg
    int64_t hauled = 0;
    const DistributionData& data = world.GetDistributionData();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        std::vector<GoodType> counted;
        for(const GoodType good : data.products[bld].products)
        {
            if(helpers::contains(counted, good))
                continue;
            counted.push_back(good);
            hauled += static_cast<int64_t>(stats.GetProducedBy(bld, good, BALANCE_MINUTES, gf))
                      * getActiveContent().GetVolume(good) * GetDistance(bld);
        }
    }
    // Zu Beginn der Partie waren erst wenige unterwegs: Dann gelten die üblichen Gänge
    constexpr Worth usualGFs = USUAL_TRIPS * 2 * USUAL_DISTANCE * GFS_PER_NODE;
    const int64_t usualHauled =
      USUAL_TRIPS * static_cast<int64_t>(getActiveContent().GetTransport().capacity) * USUAL_DISTANCE;
    const bool isHaulageMeasured = porterGFs >= usualGFs && hauled >= usualHauled;
    const Worth haulage = GetWage() * (isHaulageMeasured ? porterGFs : usualGFs) / gfsPerMinute
                          + (isHaulageMeasured ? GetYieldOf(warehouses) * windowGFs / gfsPerMinute : 0);
    transportRate_ =
      usesPorters(world) ? haulage * YIELD_UNIT / std::max<int64_t>(1, isHaulageMeasured ? hauled : usualHauled) : 0;
}

void ProductionCosts::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedInt(static_cast<uint32_t>(wage_));
    sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(living_, 0, UINT32_MAX)));
    sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(goodsPerSettler_, 0, UINT32_MAX)));
    sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(normalGoodsPerSettler_, 0, UINT32_MAX)));
    sgd.PushUnsignedInt(static_cast<uint32_t>(yield_));
    sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<int64_t>(transportRate_, 0, UINT32_MAX)));
    sgd.PushUnsignedShort(typicalDistance_);
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        sgd.PushUnsignedInt(labour_[bld]);
        sgd.PushUnsignedShort(distances_[bld]);
    }
}

void ProductionCosts::Deserialize(SerializedGameData& sgd)
{
    wage_ = sgd.PopUnsignedInt();
    living_ = sgd.PopUnsignedInt();
    goodsPerSettler_ = sgd.PopUnsignedInt();
    normalGoodsPerSettler_ = sgd.PopUnsignedInt();
    yield_ = sgd.PopUnsignedInt();
    transportRate_ = sgd.PopUnsignedInt();
    typicalDistance_ = sgd.PopUnsignedShort();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        labour_[bld] = sgd.PopUnsignedInt();
        distances_[bld] = sgd.PopUnsignedShort();
    }
}

} // namespace civ

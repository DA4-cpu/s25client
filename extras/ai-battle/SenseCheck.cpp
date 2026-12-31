// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SenseCheck.h"
#include "BuildingRegister.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "buildings/noBuildingSite.h"
#include "nodeObjs/noFlag.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/BQCalculator.h"
#include "world/GameWorld.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "gameData/TerrainDesc.h"
#include <boost/nowide/iostream.hpp>
#include <algorithm>
#include <array>
#include <functional>
#include <numeric>
#include <sstream>

namespace bnw = boost::nowide;

namespace {
/// Warum die Gesamtverteilung eine Ware gerade so bewertet, für die Zeilen über angehaltene Gebäude
std::string getStateText(const civ::WareDistState state)
{
    switch(state)
    {
        case civ::WareDistState::NoBuilding: return "ohne Gebäude";
        case civ::WareDistState::NotPossible: return "hier nicht möglich";
        case civ::WareDistState::Valued: return "gebraucht";
        case civ::WareDistState::Surplus: return "Überschuss";
        case civ::WareDistState::Paused: return "von Hand angehalten";
        case civ::WareDistState::SavesInputs: return "spart Eingänge";
        case civ::WareDistState::MakesLoss: return "Verlust";
        case civ::WareDistState::NotNeeded: return "nicht gebraucht";
    }
    return "";
}
/// Unter dieser Erfüllung in Prozent fehlt einem Haushalt etwas
constexpr unsigned LACKING = 50;
/// Unter dieser mittleren Erfüllung in Prozent ist ein Bedürfnis im ganzen Land knapp
constexpr unsigned SHORT = 75;
constexpr unsigned REPORT_MINUTES = 30;
/// An einem Fischgrund wächst in 5 Minuten 1 Fisch nach. Eine Fishery braucht 3 für 6 Fische in 10 Minuten
constexpr unsigned MIN_FISH_NODES = 3;

/// Einheiten des Bedürfnisses, die in den Lagern liegen
double getStock(const GamePlayer& player, const civ::Need& need)
{
    double units = 0;
    for(const nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        for(const civ::Need::Satisfier& entry : need.satisfiers)
            units += wh->GetNumRealWares(entry.ware) * entry.gives / 100.;
    }
    return units;
}
} // namespace

SenseCheck::SenseCheck(const GameWorld& world) : world_(world) {}

void SenseCheck::PrintMap() const
{
    const civ::ClimateMap& climate = world_.GetClimate();
    if(!climate.HasClimate())
        return;
    const std::array<std::pair<const char*, std::function<unsigned(MapPoint)>>, 3> values{
      {{"Temperatur", [&](const MapPoint pt) { return climate.GetTemperature(pt); }},
       {"Feuchtigkeit", [&](const MapPoint pt) { return climate.GetHumidity(pt); }},
       {"Höhe", [&](const MapPoint pt) { return climate.GetHeight(pt); }}}};
    const auto isLand = [&](const MapPoint pt) {
        return !world_.HasTerrain(pt, [](const TerrainDesc& desc) { return desc.kind == TerrainKind::Water; });
    };
    // Bauplätze: Je steiler das Land, desto weniger große
    std::map<BuildingQuality, unsigned> qualities;
    const BQCalculator calcBQ(world_);
    RTTR_FOREACH_PT(MapPoint, world_.GetSize())
    {
        if(isLand(pt))
            ++qualities[calcBQ(pt, [](const MapPoint) { return false; })];
    }
    bnw::cout << "SINN Karte Bauplätze: Hütte " << qualities[BuildingQuality::Hut] << ", Haus "
              << qualities[BuildingQuality::House] << ", Burg " << qualities[BuildingQuality::Castle] << ", Mine "
              << qualities[BuildingQuality::Mine] << std::endl;
    constexpr unsigned STEP = 8;
    for(const auto& [name, get] : values)
    {
        std::array<unsigned, 10> bands{};
        unsigned land = 0;
        std::vector<unsigned> changes;
        RTTR_FOREACH_PT(MapPoint, world_.GetSize())
        {
            if(!isLand(pt))
                continue;
            ++land;
            ++bands[std::min(get(pt) / 10u, 9u)];
            const MapPoint other = world_.MakeMapPoint(Position(pt) + Position(STEP, 0));
            if(isLand(other))
                changes.push_back(std::max(get(pt), get(other)) - std::min(get(pt), get(other)));
        }
        if(land == 0 || changes.empty())
            continue;
        std::sort(changes.begin(), changes.end());
        bnw::cout << "SINN Karte " << name << ": Anteil des Lands je Zehnerschritt (0-9, 10-19, ...)";
        for(const unsigned band : bands)
            bnw::cout << " " << band * 100u / land << "%";
        bnw::cout << "; Unterschied über " << STEP << " Knoten: Hälfte der Orte bis " << changes[changes.size() / 2u]
                  << ", 90% bis " << changes[changes.size() * 9u / 10u] << ", höchstens " << changes.back()
                  << std::endl;
    }
}

void SenseCheck::RunGF(const unsigned gf)
{
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    if(gf == 0 || gf % gfsPerMinute != 0 || !civ::usesPopulation(world_))
        return;
    players_.resize(world_.GetNumPlayers());
    for(unsigned i = 0; i < world_.GetNumPlayers(); ++i)
    {
        const GamePlayer& player = world_.GetPlayer(i);
        if(!player.isUsed())
            continue;
        PlayerSum& sum = players_[i];
        CheckNeeds(player, sum);
        CheckSites(player, sum, gf);
        CheckStopped(player, sum);
        const unsigned minute = gf / gfsPerMinute;
        if(minute % REPORT_MINUTES == 0)
        {
            CheckFisheries(player, sum);
            PrintLine(player, sum, minute);
        }
    }
}

void SenseCheck::CheckNeeds(const GamePlayer& player, PlayerSum& sum) const
{
    const civ::Content& content = civ::getActiveContent();
    const civ::Population& population = player.GetPopulation();
    const std::vector<civ::Need>& needs = content.GetNeeds();
    sum.needs.resize(needs.size());
    std::vector<double> stocks, demands(needs.size(), 0.);
    for(const civ::Need& need : needs)
        stocks.push_back(getStock(player, need));
    for(const civ::Population::Demand& demand : population.GetDemand())
        demands[demand.need] += demand.amount / 100.;
    for(const auto* dwellings : {&population.GetDwellings(), &population.GetGarrisons()})
    {
        for(const auto& dwelling : *dwellings)
        {
            const uint64_t consumers = dwelling->GetConsumers() / 100u;
            const std::vector<unsigned>& ids = content.GetEstates()[dwelling->estate].needs;
            for(unsigned n = 0; n < ids.size() && consumers > 0; ++n)
            {
                NeedSum& entry = sum.needs[ids[n]];
                const bool isLacking = dwelling->needs[n].GetFulfilment() < LACKING;
                const bool hasStock = stocks[ids[n]] >= std::max(1., demands[ids[n]]);
                entry.consumers += consumers;
                entry.lacking += isLacking ? consumers : 0u;
                if(isLacking)
                {
                    const noBaseBuilding& building = *dwelling->building;
                    std::ostringstream name, text;
                    name << civ::getIdentifier(building.GetBuildingType()) << " (" << building.GetX() << ", "
                         << building.GetY() << ")";
                    const auto print = [&text](const char* title, const std::optional<unsigned> distance) {
                        text << title;
                        if(distance)
                            text << *distance << " Knoten";
                        else
                            text << "nicht erreichbar";
                    };
                    print(", Ufer ", population.GetWaterDistance(*dwelling));
                    print(", Lager ", population.GetStoreDistance(*dwelling));
                    text << ", zuletzt " << dwelling->GetNumIdle() << " ohne Arbeit, " << dwelling->GetNumSoldiers()
                         << " Soldaten, " << dwelling->GetNumResidents() << " Bewohner";
                    NeedSum::Place& place = entry.places[name.str()];
                    place.lacking += consumers;
                    place.mostConsumers = std::max(place.mostConsumers, consumers);
                    place.text = text.str();
                }
                entry.lackingWithStock += isLacking && hasStock ? consumers : 0u;
                if(!dwelling->HasBeds())
                {
                    entry.soldiers += consumers;
                    entry.soldiersLacking += isLacking ? consumers : 0u;
                    entry.soldiersLackingWithStock += isLacking && hasStock ? consumers : 0u;
                }
            }
        }
    }
    for(unsigned n = 0; n < needs.size(); ++n)
    {
        NeedSum& entry = sum.needs[n];
        const unsigned dead = population.GetNumDead(n);
        if(stocks[n] >= std::max(1., demands[n]))
            entry.deadWithStock += dead - entry.dead;
        entry.dead = dead;
        const std::optional<unsigned> fulfilment = population.GetFulfilment(n, std::nullopt);
        if(!fulfilment)
            continue;
        entry.fulfilment += *fulfilment;
        ++entry.minutes;
        if(*fulfilment >= SHORT)
            continue;
        ++entry.short_;
        unsigned number = 0, stopped = 0;
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld))
                continue;
            const std::vector<GoodType>& products = civ::getBuildingProducts(world_, bld).products;
            if(!helpers::contains_if(needs[n].wares,
                                     [&](const GoodType good) { return helpers::contains(products, good); }))
                continue;
            for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
            {
                ++number;
                stopped += building->IsProductionStopped() ? 1u : 0u;
            }
        }
        entry.allStopped += number > 0 && stopped * 2u >= number ? 1u : 0u;
    }
    sum.deadSoldiers = population.GetNumDeadSoldiers();
}

void SenseCheck::CheckSites(const GamePlayer& player, PlayerSum& sum, const unsigned gf) const
{
    const unsigned limit = 5u * EconomyStatistics::GetGFsPerMinute();
    const civ::Content& content = civ::getActiveContent();
    const auto hasTool = [&](const std::vector<GoodType>& tools) {
        return helpers::contains_if(player.GetBuildingRegister().GetStorehouses(), [&](const nobBaseWarehouse* wh) {
            return helpers::contains_if(tools, [wh](const GoodType tool) { return wh->GetNumRealWares(tool) > 0; });
        });
    };
    for(const noBuildingSite* site : player.GetBuildingRegister().GetBuildingSites())
    {
        if(site->GetAge(gf) < limit || site->HasBuilder())
            continue;
        // Ohne Straße kommt nie jemand
        if(!site->IsConnected())
        {
            if(site->GetAge(gf) < limit + EconomyStatistics::GetGFsPerMinute())
            {
                const auto roads = helpers::count_if(helpers::enumRange<Direction>(), [site](const Direction dir) {
                    return dir != Direction::NorthWest && site->GetFlag()->GetRoute(dir) != nullptr;
                });
                bnw::cout << "AUFFÄLLIG player " << player.GetPlayerId() << ": Baustelle "
                          << civ::getIdentifier(site->GetBuildingType()) << " (" << site->GetPos().x << ","
                          << site->GetPos().y << ") nach 5 Minuten ohne Weg zum Lager, " << roads
                          << " Straßen an ihrer Fahne\n";
            }
            ++sum.sitesWithoutPeople["kein Weg zum Lager"];
            continue;
        }
        const auto& materials = site->GetMaterials();
        const bool hasMaterial = helpers::contains_if(
          materials, [](const noBuildingSite::Material& entry) { return entry.used > 0 || !entry.delivered.empty(); });
        if(!player.IsJobWanted(*site))
            sum.sitesPeopleOnTheWay += hasMaterial ? 0u : 1u;
        else if(player.GetPopulation().GetNumFree() > 3u)
        {
            const Job job = site->IsPlaning() ? Job::Planer : Job::Builder;
            const std::vector<GoodType> tools = content.GetJobTools(job);
            const std::string reason = tools.empty() || hasTool(tools) ? "Werkzeug ist da" : "kein Werkzeug";
            ++sum.sitesWithoutPeople[std::string(JOB_NAMES[job]) + ", " + reason];
        }
    }
    // Soldaten
    const unsigned soldiers = player.GetPopulation().GetNumSoldiers();
    sum.minutesWithoutRecruits = soldiers > sum.lastSoldiers ? 0u : sum.minutesWithoutRecruits + 1u;
    sum.longestWithoutRecruits = std::max(sum.longestWithoutRecruits, sum.minutesWithoutRecruits);
    sum.lastSoldiers = soldiers;
}

void SenseCheck::CheckStopped(const GamePlayer& player, PlayerSum& sum) const
{
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const auto& inputs = BLD_WORK_DESC[bld].inputs;
        if(!BuildingProperties::IsUsual(bld) || inputs.empty())
            continue;
        const civ::BuildingProducts& products = civ::getBuildingProducts(world_, bld);
        std::vector<GoodType> neededWares;
        for(unsigned i = 0; i < products.products.size(); ++i)
        {
            const GoodType good = products.products[i];
            if(products.IsUnlocked(player, i) && !products.IsOnlyReturned(good) && !products.IsOnlyOwnSeed(good)
               && distribution.GetScarcity(good) >= 2u * civ::SCARCITY_UNIT)
                neededWares.push_back(good);
        }
        if(neededWares.empty())
            continue;
        for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
        {
            // Nur, was dieses Gebäude an seinem Platz machen kann. Beispiel: Coal fehlt, aber diese Mine steht auf Kupfer
            const auto canMake = [&](const GoodType good) {
                const auto& graph = world_.GetDistributionData().graph;
                return helpers::contains_if(graph.GetRecipesOf(bld), [&](const unsigned idx) {
                    const auto& recipe = graph.GetRecipes()[idx];
                    return (helpers::contains(recipe.outputs, good) || helpers::contains(recipe.byproducts, good))
                           && building->HasSourceForRecipe(recipe.group);
                });
            };
            const auto itNeeded = helpers::find_if(neededWares, canMake);
            if(itNeeded == neededWares.end())
                continue;
            const std::string needed =
              civ::getIdentifier(*itNeeded) + " " + getStateText(distribution.GetState(*itNeeded));
            bool hasInputs = building->IsPausedByDistribution();
            for(unsigned k = 0; k < inputs.size() && hasInputs; ++k)
                hasInputs = inputs[k].surplusOnly || inputs[k].fertilizer || building->GetNumWares(k) > 0;
            if(hasInputs)
            {
                bool isLoss = true;
                for(unsigned recipe = 0; recipe < building->GetNumRecipes(); ++recipe)
                    isLoss &= civ::isMakingLoss(world_, player.GetPlayerId(), bld, recipe);
                ++sum.stoppedButNeeded[civ::getIdentifier(bld) + " (" + needed + (isLoss ? ", Verlust)" : ")")];
            }
        }
    }
}

void SenseCheck::CheckFisheries(const GamePlayer& player, PlayerSum& sum) const
{
    // Jeder Fischgrund geteilt durch die Fisheries, die ihn erreichen: So viele hat jede für sich
    const unsigned radius = civ::getActiveContent().GetWorkRadius(BuildingType::Fishery).value_or(7u);
    const auto& fisheries = player.GetBuildingRegister().GetBuildings(BuildingType::Fishery);
    for(const nobUsual* fishery : fisheries)
    {
        double share = 0;
        for(const MapPoint pt : world_.GetPointsInRadius(fishery->GetPos(), radius))
        {
            if(world_.GetNode(pt).resources.getType() != ResourceType::Fish)
                continue;
            share += 1. / static_cast<double>(helpers::count_if(fisheries, [&](const nobUsual* other) {
                         return world_.CalcDistance(pt, other->GetPos()) <= radius;
                     }));
        }
        ++sum.numFisheries;
        sum.crowdedFisheries += share < MIN_FISH_NODES ? 1u : 0u;
    }
}

void SenseCheck::PrintLine(const GamePlayer& player, const PlayerSum& sum, const unsigned minute) const
{
    const civ::Population& population = player.GetPopulation();
    const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
    bnw::cout << "SINN player " << player.GetPlayerId() << " Minute " << minute << ": Siedler "
              << population.GetNumSettlers() << ", ohne Arbeit " << population.GetNumIdle() << ", Betten "
              << population.GetNumBeds() << ", Soldaten " << population.GetNumSoldiers();
    for(unsigned n = 0; n < needs.size(); ++n)
    {
        bnw::cout << ", " << needs[n].name << " " << population.GetFulfilment(n, std::nullopt).value_or(0) << "% (Lager "
                  << static_cast<unsigned>(getStock(player, needs[n])) << ")";
    }
    bnw::cout << ", Tote "
              << std::accumulate(sum.needs.begin(), sum.needs.end(), 0u,
                                 [](const unsigned dead, const NeedSum& entry) { return dead + entry.dead; })
              << ", davon Soldaten " << sum.deadSoldiers << '\n';
}

void SenseCheck::PrintSummary() const
{
    const std::vector<civ::Need>* needs = players_.empty() ? nullptr : &civ::getActiveContent().GetNeeds();
    const auto percent = [](const uint64_t part, const uint64_t all) { return part * 100u / std::max<uint64_t>(1, all); };
    for(unsigned i = 0; i < players_.size(); ++i)
    {
        const PlayerSum& sum = players_[i];
        for(unsigned n = 0; n < sum.needs.size(); ++n)
        {
            const NeedSum& entry = sum.needs[n];
            bnw::cout << "SINN player " << i << " " << (*needs)[n].name << ": im Mittel "
                      << entry.fulfilment / std::max(1u, entry.minutes) << "%, unter " << LACKING << "% "
                      << percent(entry.lacking, entry.consumers) << "% der Leute (Soldaten "
                      << percent(entry.soldiersLacking, entry.soldiers) << "%), Tote " << entry.dead << '\n';
            if(entry.lackingWithStock * 20u > entry.consumers || entry.soldiersLackingWithStock * 20u > entry.soldiers)
            {
                bnw::cout << "AUFFÄLLIG player " << i << ": Es fehlt " << (*needs)[n].name
                          << ", obwohl die Lager genug haben: " << percent(entry.lackingWithStock, entry.consumers)
                          << "% der Leute, " << percent(entry.soldiersLackingWithStock, entry.soldiers)
                          << "% der Soldaten\n";
            }
            // Wo am meisten fehlte: Der Durchschnitt des Reichs verdeckt einzelne Orte ohne Versorgung
            if(entry.dead >= 10u)
            {
                std::vector<const std::pair<const std::string, NeedSum::Place>*> places;
                for(const auto& place : entry.places)
                    places.push_back(&place);
                std::sort(places.begin(), places.end(),
                          [](const auto* a, const auto* b) { return a->second.lacking > b->second.lacking; });
                for(unsigned p = 0; p < std::min<size_t>(3, places.size()); ++p)
                {
                    bnw::cout << "AUFFÄLLIG player " << i << ": " << (*needs)[n].name << " fehlte am meisten in "
                              << places[p]->first << ": " << percent(places[p]->second.lacking, entry.lacking)
                              << "% des Mangels, bis zu " << places[p]->second.mostConsumers << " Verbraucher"
                              << places[p]->second.text << '\n';
                }
            }
            if(entry.deadWithStock > 0)
                bnw::cout << "AUFFÄLLIG player " << i << ": " << entry.deadWithStock << " Tote ohne "
                          << (*needs)[n].name << ", während die Lager genug hatten\n";
            if(entry.allStopped * 10u > entry.minutes)
            {
                bnw::cout << "AUFFÄLLIG player " << i << ": " << (*needs)[n].name << " unter " << SHORT << "% in "
                          << entry.short_ << " Minuten, in " << entry.allStopped
                          << " davon war mindestens die Hälfte der Gebäude dafür angehalten\n";
            }
        }
        if(needs)
        {
            unsigned houses = 0, dry = 0;
            const civ::Population& population = world_.GetPlayer(i).GetPopulation();
            for(const auto& dwelling : population.GetDwellings())
            {
                if(!BuildingProperties::IsHouse(dwelling->building->GetBuildingType()))
                    continue;
                ++houses;
                dry += population.GetWaterDistance(*dwelling) ? 0u : 1u;
            }
            bnw::cout << "SINN player " << i << " Wohnhäuser: " << houses << ", davon ohne Ufer in Reichweite " << dry
                      << '\n';
        }
        for(const auto& [reason, minutes] : sum.sitesWithoutPeople)
        {
            if(minutes >= 30u)
                bnw::cout << "AUFFÄLLIG player " << i << ": Baustellen warten zusammen " << minutes
                          << " Minuten auf Leute, obwohl Siedler frei sind (" << reason << ")\n";
        }
        if(sum.sitesPeopleOnTheWay >= 30u)
            bnw::cout << "AUFFÄLLIG player " << i << ": Baustellen warten zusammen " << sum.sitesPeopleOnTheWay
                      << " Minuten auf jemanden, der über 5 Minuten unterwegs ist\n";
        if(sum.longestWithoutRecruits >= 60u)
            bnw::cout << "AUFFÄLLIG player " << i << ": " << sum.longestWithoutRecruits
                      << " Minuten am Stück kein neuer Soldat\n";
        for(const auto& [name, minutes] : sum.stoppedButNeeded)
        {
            if(minutes >= 10u)
                bnw::cout << "AUFFÄLLIG player " << i << ": " << name << " war " << minutes
                          << " Minuten angehalten, obwohl es gebraucht wird und alle Eingänge da sind\n";
        }
        if(sum.crowdedFisheries * 5u > sum.numFisheries)
        {
            bnw::cout << "AUFFÄLLIG player " << i << ": " << percent(sum.crowdedFisheries, sum.numFisheries)
                      << "% der Fisheries haben weniger als " << MIN_FISH_NODES << " Fischgründe für sich\n";
        }
    }
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dwellingRows.h"
#include "GamePlayer.h"
#include "buildings/noBaseBuilding.h"
#include "civ/Content.h"
#include "civ/Population.h"
#include "civ/WareGuide.h"
#include "controls/flatStyle.h"
#include "helpers/toString.h"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "s25util/colors.h"
#include <algorithm>
#include <limits>

namespace {
constexpr unsigned GFS_PER_SECOND = 20;

/// Teile einer Einheit als Zahl mit höchstens 2 Nachkommastellen
std::string formatUnits(const uint64_t parts)
{
    // Auf eine Nachkommastelle, mehr hilft niemandem
    return civ::formatHundredths(static_cast<int64_t>(parts * 10u / civ::Population::UNIT * 10u));
}
} // namespace

std::string formatGFs(const unsigned gfs)
{
    const unsigned seconds = gfs / GFS_PER_SECOND;
    return helpers::toString(seconds / 60u) + (seconds % 60u < 10u ? ":0" : ":") + helpers::toString(seconds % 60u);
}

unsigned getFulfilmentColor(const unsigned percent)
{
    return percent >= 80u ? flat::GOOD : percent >= 50u ? flat::WARN : flat::BAD;
}

std::string formatFactor(const int thousandths)
{
    return "x" + civ::formatHundredths((thousandths + 5) / 10);
}

std::string formatSlots(const int thousandths)
{
    return civ::formatHundredths((thousandths + 5) / 10);
}

std::string describePopulationFactor(const civ::Population& population, const civ::Dwelling& dwelling)
{
    std::string text = _("Settlers in 10 minutes:");
    for(const civ::Population::FactorPart& part : population.GetFactorParts(dwelling))
    {
        text += "\n" + std::string(_(part.title)) + " " + formatFactor(part.factor);
        if(part.isBrake)
            text += " " + std::string(_("(only slows the growth)"));
    }
    return text + "\n" + _("Together:") + " " + formatFactor(population.GetPopulationFactor(dwelling));
}

std::string describeNeed(const civ::Need& need)
{
    std::string text = std::string(_("Weight in the satisfaction:")) + " " + civ::formatHundredths(need.weight);
    // Neue Siedler und Tote bei keiner, halber und voller Erfüllung. Hängt es vom Klima ab: dort, wo es am kältesten
    // ist
    const auto describeFactors = [&](const int temperature) {
        std::string factors;
        for(const unsigned percent : {0u, 50u, 100u})
        {
            MeasureValues values = civ::makeGoodMeasures();
            values[Measure::Fulfilment] = static_cast<int>(percent);
            values[Measure::Temperature] = temperature;
            factors += (factors.empty() ? "" : ", ") + helpers::toString(percent) + "% "
                       + formatFactor(civ::combineEffects(need.effects, EffectKind::Population, values));
        }
        return factors;
    };
    const std::string mild = describeFactors(50), cold = describeFactors(0);
    if(need.MakesGrowth() || need.IsDeadly())
    {
        text += "\n" + std::string(_("Settlers in 10 minutes, by how well it is met:")) + " ";
        text += mild == cold ? mild : cold + " " + _("(temperature 0),") + " " + mild + " " + _("(temperature 50)");
    }
    if(need.drink > 0)
        text += "\n" + std::string(_("They also drink at the nearest river or lake"));
    // Bedarf und Plätze je nach Klima: das Wenigste und das Meiste
    int least = std::numeric_limits<int>::max(), most = 0, mostSlots = 0;
    for(int temperature = 0; temperature <= 100; temperature += 10)
    {
        for(int humidity = 0; humidity <= 100; humidity += 10)
        {
            MeasureValues values = civ::makeGoodMeasures();
            values[Measure::Temperature] = temperature;
            values[Measure::Humidity] = humidity;
            const int factor = civ::combineEffects(need.effects, EffectKind::Consumption, values);
            least = std::min(least, factor);
            most = std::max(most, factor);
            mostSlots = std::max(mostSlots, need.GetNeededSlots(values));
        }
    }
    if(least != most)
        text += "\n" + std::string(_("Consumption depends on the climate:")) + " " + formatFactor(least) + " " + _("to")
                + " " + formatFactor(most);
    if(mostSlots > Curve::ONE)
    {
        text += "\n" + std::string(_("Needs up to")) + " " + formatSlots(mostSlots) + " "
                + _("slots. Every ware fills only its own slots, so several kinds are needed there");
    }
    return text;
}

std::string getNextDeathText(const civ::Dwelling& dwelling)
{
    return dwelling.GetNumSoldiers() > 0 && dwelling.GetNumIdle() == 0 ? _("Next soldier dies in") :
                                                                         _("Next settler dies in");
}

std::vector<DwellingRow> getDwellingRows(const GameWorldBase& world, const noBaseBuilding& building)
{
    std::vector<DwellingRow> rows;
    const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
    const civ::Population& population = owner.GetPopulation();
    // Ein Lager ohne Betten, in dem nur Soldaten sind, zeigt deren Bedürfnisse
    const civ::Dwelling* dwelling = population.GetDwelling(building);
    if(!dwelling)
        dwelling = population.GetGarrison(building);
    if(!dwelling)
        return rows;
    const civ::Content& content = civ::getActiveContent();
    const civ::Estate& estate = content.GetEstates()[dwelling->estate];
    const bool hasBeds = dwelling->HasBeds();
    const unsigned residents = dwelling->GetNumResidents(), beds = hasBeds ? population.GetNumBeds(*dwelling) : 0u;

    DwellingRow heading;
    heading.text = std::string(hasBeds ? _("Residents") : _("Soldiers")) + " (" + _(estate.title) + ")";
    heading.isHeading = true;
    heading.color = flat::TEXT_HEAD;
    rows.push_back(heading);

    DwellingRow people;
    people.text = _("Settlers / beds");
    people.color = flat::TEXT;
    people.barPart = std::min(residents, beds);
    people.barWhole = std::max(1u, beds);
    people.barColor = residents > beds ? flat::BAD : flat::GOOD;
    people.barText = helpers::toString(residents) + "/" + helpers::toString(beds);
    people.note = helpers::toString(dwelling->GetNumIdle()) + " " + _("without work");
    people.tooltip = _("Settlers without work wait at home until somebody needs them.");
    if(residents > beds)
        people.tooltip += "\n" + std::string(_("Too many residents: The satisfaction drops. Build more huts."));
    if(hasBeds)
        rows.push_back(people);

    if(const unsigned soldiers = dwelling->GetNumSoldiers(); soldiers > 0)
    {
        DwellingRow row;
        row.text = _("Soldiers");
        row.color = flat::TEXT;
        row.barPart = row.barWhole = 1;
        row.barColor = flat::GOOD;
        row.barText = helpers::toString(soldiers);
        row.tooltip =
          _("Soldiers need as much as settlers, also on their way. If something is missing, they die first.");
        rows.push_back(row);
    }

    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        const civ::NeedState& state = dwelling->needs[i];
        const civ::Need& need = content.GetNeeds()[estate.needs[i]];
        const unsigned percent = state.GetFulfilment();
        const uint64_t needed = dwelling->GetConsumers() * population.GetAmountPerSettler(*dwelling, i)
                                * civ::Population::STEPS_PER_10_MINUTES / 100u;
        DwellingRow row;
        row.text = _(need.title);
        row.color = flat::TEXT;
        row.good = need.satisfiers.front().ware;
        row.barPart = percent;
        row.barWhole = 100;
        row.barColor = getFulfilmentColor(percent);
        row.barText = helpers::toString(percent) + "%";
        const int slots = population.GetNeededSlots(*dwelling, i);
        row.note = formatUnits(state.GetStock()) + " " + _("at home");
        if(slots != Curve::ONE)
            row.note += ", " + formatSlots(slots) + " " + _("slots");
        row.tooltip = std::string(_("Met in the last 10 minutes:")) + " " + helpers::toString(percent) + "%\n"
                      + _("Needed in 10 minutes:") + " " + formatUnits(needed) + ", " + _("slots to fill:") + " "
                      + formatSlots(slots);
        // Jede Ware einzeln: Sie füllt nur ihre eigenen Plätze
        for(const civ::NeedState::WareStock& entry : state.wares)
        {
            row.tooltip +=
              "\n"
              + (entry.ware == GoodType::Nothing ? std::string(_("Brought or drunk")) :
                                                   civ::getWareTitle(entry.ware) + " ("
                                                     + formatSlots(need.GetSlots(entry.ware)) + " " + _("slots") + ")")
              + ": " + formatUnits(entry.stock) + " " + _("at home");
            if(entry.incoming > 0)
                row.tooltip += ", " + formatUnits(entry.incoming) + " " + _("on the way");
        }
        row.tooltip += "\n" + describeNeed(need);
        if(percent < 50u && state.GetStock() == 0)
        {
            row.note = _("nothing at home");
            row.color = flat::BAD;
        }
        const auto storeDistance = population.GetStoreDistance(*dwelling);
        row.tooltip += "\n"
                       + (storeDistance ? std::string(_("Way to the next storehouse by road:")) + " "
                                            + helpers::toString(*storeDistance) + " " + _("nodes") :
                                          std::string(_("No road to a storehouse in reach")));
        if(!storeDistance && need.drink == 0)
            row.color = flat::BAD;
        if(need.drink > 0)
        {
            const auto distance = population.GetWaterDistance(*dwelling);
            row.tooltip += "\n"
                           + (distance ? std::string(_("Way to the river or lake:")) + " "
                                           + helpers::toString(*distance) + " " + _("nodes") :
                                         std::string(_("No river or lake in reach")));
        }
        rows.push_back(row);
    }

    const unsigned speed = dwelling->workSpeed;
    DwellingRow satisfaction;
    satisfaction.text = _("Satisfaction");
    satisfaction.color = flat::TEXT;
    satisfaction.barPart = dwelling->satisfaction;
    satisfaction.barWhole = 100;
    satisfaction.barColor = getFulfilmentColor(dwelling->satisfaction);
    satisfaction.barText = helpers::toString(dwelling->satisfaction) + "%";
    satisfaction.note = std::string(_("work")) + " " + helpers::toString(speed) + "%";
    satisfaction.tooltip =
      std::string(_("Average of all needs by their weight, less with too many residents.\nThe residents work with"))
      + " " + helpers::toString(speed) + "% " + _("speed");
    if(const unsigned penalty = population.GetSatisfactionPenalty(); penalty > 0)
    {
        satisfaction.tooltip += "\n" + std::string(_("Too many settlers in the land are without work:")) + " -"
                                + helpers::toString(penalty) + "%";
    }
    if(hasBeds)
        rows.push_back(satisfaction);

    DwellingRow next;
    next.color = flat::TEXT;
    if(const auto gfs = population.GetGFsToNextSettler(*dwelling))
        next.text = std::string(_("Next new settler in")) + " " + formatGFs(*gfs);
    else if(const auto deathGFs = population.GetGFsToNextDeath(*dwelling))
    {
        next.text = getNextDeathText(*dwelling) + " " + formatGFs(*deathGFs);
        next.color = flat::BAD;
    } else
    {
        next.text = _("No new settlers");
        next.color = flat::WARN;
    }
    next.tooltip = std::string(_("New settlers need enough food. They move to the nearest free bed.")) + "\n"
                   + describePopulationFactor(population, *dwelling);
    // Soldaten vermehren sich nicht: Ohne Betten zählt nur, wann einer stirbt
    if(hasBeds || next.color == flat::BAD)
        rows.push_back(next);
    return rows;
}

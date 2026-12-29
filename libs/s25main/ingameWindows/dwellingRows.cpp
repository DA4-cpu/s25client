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

std::string describeNeed(const civ::Need& need)
{
    std::string text = std::string(_("Weight in the satisfaction:")) + " " + civ::formatHundredths(need.weight);
    if(need.growthFrom > 0)
    {
        text += "\n" + std::string(_("New settlers come only where it is met to at least")) + " "
                + helpers::toString(need.growthFrom) + "%";
    }
    if(need.drink > 0)
        text += "\n" + std::string(_("They also drink at the nearest river or lake"));
    if(need.coldFactor > 100u)
        text += "\n" + std::string(_("They need more of it where it is cold"));
    if(need.deadlyGFs > 0)
    {
        text += "\n" + std::string(_("Without any, settlers die after")) + " " + formatGFs(need.deadlyGFs) + " min";
        if(need.deadlyBelow <= 100u)
            text += " " + std::string(_("(only below temperature")) + " " + helpers::toString(need.deadlyBelow) + ")";
    }
    return text;
}

std::vector<DwellingRow> getDwellingRows(const GameWorldBase& world, const noBaseBuilding& building)
{
    std::vector<DwellingRow> rows;
    const GamePlayer& owner = world.GetPlayer(building.GetPlayer());
    const civ::Population& population = owner.GetPopulation();
    const civ::Dwelling* dwelling = population.GetDwelling(building);
    if(!dwelling)
        return rows;
    const civ::Content& content = civ::getActiveContent();
    const civ::Estate& estate = content.GetEstates()[dwelling->estate];
    const unsigned residents = dwelling->GetNumResidents(), beds = population.GetNumBeds(*dwelling);

    DwellingRow heading;
    heading.text = std::string(_("Residents")) + " (" + _(estate.title) + ")";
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
    rows.push_back(people);

    for(unsigned i = 0; i < dwelling->needs.size(); ++i)
    {
        const civ::NeedState& state = dwelling->needs[i];
        const civ::Need& need = content.GetNeeds()[estate.needs[i]];
        const unsigned percent = state.GetFulfilment();
        const uint64_t needed = static_cast<uint64_t>(residents) * population.GetAmountPerSettler(*dwelling, i)
                                * civ::Population::STEPS_PER_10_MINUTES;
        DwellingRow row;
        row.text = _(need.title);
        row.color = flat::TEXT;
        row.good = need.satisfiers.front().ware;
        row.barPart = percent;
        row.barWhole = 100;
        row.barColor = getFulfilmentColor(percent);
        row.barText = helpers::toString(percent) + "%";
        row.note = formatUnits(state.stock) + " " + _("at home");
        row.tooltip = std::string(_("Met in the last 10 minutes:")) + " " + helpers::toString(percent) + "%\n"
                      + _("Needed in 10 minutes:") + " " + formatUnits(needed) + ", " + _("at home:") + " "
                      + formatUnits(state.stock) + ", " + _("on the way:") + " " + formatUnits(state.incoming) + "\n"
                      + describeNeed(need);
        if(state.shortage > 0 && state.stock == 0)
        {
            row.note = std::string(_("missing for")) + " " + formatGFs(state.shortage / 1000u);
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

    const unsigned speed = content.GetPopulation()->GetWorkSpeed(dwelling->satisfaction);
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
    if(const unsigned penalty = population.GetUnemploymentPenalty(); penalty > 0)
    {
        satisfaction.tooltip += "\n" + std::string(_("Too many settlers in the land are without work:")) + " -"
                                + helpers::toString(penalty) + "%";
    }
    rows.push_back(satisfaction);

    DwellingRow next;
    next.color = flat::TEXT;
    if(const auto gfs = population.GetGFsToNextSettler(*dwelling))
        next.text = std::string(_("Next new settler in")) + " " + formatGFs(*gfs);
    else
    {
        next.text = _("No new settlers");
        next.color = flat::WARN;
        for(unsigned i = 0; i < dwelling->needs.size(); ++i)
        {
            const civ::Need& need = content.GetNeeds()[estate.needs[i]];
            if(need.growthFrom > 0 && dwelling->needs[i].GetFulfilment() < need.growthFrom)
                next.text += ": " + std::string(_(need.title)) + " < " + helpers::toString(need.growthFrom) + "%";
        }
    }
    next.tooltip = _("New settlers need enough food. They move to the nearest free bed.");
    rows.push_back(next);
    return rows;
}

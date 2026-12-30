// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwPopulation.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/noBaseBuilding.h"
#include "civ/Content.h"
#include "civ/Population.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "drivers/VideoDriverWrapper.h"
#include "dwellingRows.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <numeric>
#include <utility>

namespace {
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned LIST_WIDTH = 560 + 12;
constexpr unsigned WIDE_ROW_HEIGHT = 20;
constexpr unsigned WIDE_LIST_Y = MARGIN + 50;
/// Schmale Fassung, so breit wie die Warenverteilung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 268;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned UPDATE_INTERVAL = 500;
/// Behausungen, für die das Fenster von selbst hoch genug ist
constexpr unsigned MAX_AUTO_HOMES = 12;

enum
{
    ID_Search = 1,
    ID_List,
    ID_Player,
    ID_Filter = 10,
    ID_Header = 20
};

/// Teile einer Einheit (civ::Population::UNIT) als Zahl mit einer Nachkommastelle
std::string formatUnits(const uint64_t parts)
{
    return civ::formatHundredths(static_cast<int64_t>(parts * 10u / civ::Population::UNIT * 10u));
}
/// Was das Wachstum im ganzen Land bremst (Arbeitslose, kein Wohnraum), eine Zeile je Effekt
std::string describeBrakes(const civ::PopulationRules& rules, const civ::Population& population)
{
    std::string text;
    const MeasureValues land = population.GetLandMeasures();
    for(const civ::Effect& effect : rules.effects)
    {
        if(effect.kind == EffectKind::GrowthBrake)
            text += "\n" + std::string(_("Growth of the population:")) + " " + _(effect.title) + " "
                    + formatFactor(effect.Get(land));
    }
    return text;
}
/// Hundertstel als Zahl mit einer Nachkommastelle
std::string formatTenths(const int64_t hundredths)
{
    return civ::formatHundredths(hundredths / 10 * 10);
}
/// Ganze Stück aus Hundertsteln, gerundet
std::string formatPieces(const civ::Amount amount)
{
    return std::to_string((amount + civ::AMOUNT_UNIT / 2) / civ::AMOUNT_UNIT);
}
} // namespace

iwPopulation::iwPopulation(GameWorldView& gwv)
    : iwFlat(CGI_POPULATION, FlatWidths{LIST_WIDTH + 2u * MARGIN, NARROW_WIDTH}, _("Population")), gwv_(gwv),
      guide_(getWareGuide(gwv.GetWorld()))
{
    AddSearch(ID_Search, DrawPoint(0, 0), 150);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("All"), gettext_noop("People, needs and homes")},
       {gettext_noop("Needs"), gettext_noop("What the settlers need, with stock, use and production")},
       {gettext_noop("Homes"), gettext_noop("All homes")},
       {gettext_noop("Missing"), gettext_noop("Needs and homes where something is missing")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(60, 20), _(filters[i].first), _(filters[i].second));
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), 150, gwv.GetViewer());
    const std::array<std::pair<const char*, const char*>, NUM_COLUMNS> headers = {
      {{gettext_noop("Name"), gettext_noop("Click: sort by name")},
       {gettext_noop("Number"),
        gettext_noop("People: how many. Needs: wares in stock. Homes: residents / beds. Click: sort")},
       {gettext_noop("Used"),
        gettext_noop("Needs: wares used in the next 10 minutes, by the homes and by everybody else. Click: sort")},
       {gettext_noop("Made"), gettext_noop("Needs: wares made in the next 10 minutes. Click: sort")},
       {gettext_noop("Met"),
        gettext_noop(
          "Needs: how much of it the settlers got in the last 10 minutes. Homes: satisfaction. Click: sort")}}};
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        AddFlatButton(ID_Header + i, DrawPoint(0, 0), Extent(50, 20), _(headers[i].first), _(headers[i].second));
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);
    UpdateRows();
    StartLayout();
}

unsigned iwPopulation::GetWideHeight() const
{
    // Leute und Bedürfnisse ganz, von den Behausungen höchstens ein paar
    const auto numHomes =
      static_cast<unsigned>(helpers::count_if(rows_, [](const Row& row) { return row.building && row.pos.isValid(); }));
    const auto numOthers = static_cast<unsigned>(rows_.size()) - numHomes;
    return WIDE_LIST_Y + (numOthers + std::min(numHomes, MAX_AUTO_HOMES)) * WIDE_ROW_HEIGHT + MARGIN;
}

void iwPopulation::Layout(const Extent& size)
{
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    columns_ = Columns();
    int listX, headerY;
    unsigned headerHeight;
    if(IsNarrow())
    {
        constexpr int x = NARROW_MARGIN;
        const unsigned width = size.x - 2u * NARROW_MARGIN;
        int y = NARROW_MARGIN;
        if(HasPlayerSelector())
        {
            PlacePlayerSelector(DrawPoint(x, y), width);
            y += 23;
        }
        Place(ID_Search, DrawPoint(x, y), Extent(width, 20));
        y += 22;
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(x, y), width, 18);
        y += 20;
        listX = x;
        headerY = y;
        headerHeight = 16;
        const int listY = headerY + static_cast<int>(headerHeight) + 2;
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        Place(ID_List, DrawPoint(x, listY),
              Extent(width, static_cast<unsigned>(
                              std::max(0, static_cast<int>(size.y) - listY - static_cast<int>(NARROW_MARGIN)))));
        // Von rechts: Erfüllung und Zahl, der Name bekommt den Rest. Breiter gezogen kommen Verbrauch und Herstellung
        // dazu
        const auto right = static_cast<int>(list->GetRowWidth());
        const auto extra = static_cast<unsigned>(std::max(0, right - static_cast<int>(NARROW_WIDTH)));
        const bool showUsed = extra >= 50u, showMade = extra >= 110u;
        const unsigned metWidth = 56u + (showMade ? std::min(80u, extra - 110u) / 2u : 0u);
        columns_.met = {right - static_cast<int>(metWidth) - 1, metWidth};
        int numberX = columns_.met.x;
        if(showMade)
        {
            numberX -= 49;
            columns_.made = {numberX, 46};
        }
        if(showUsed)
        {
            numberX -= 49;
            columns_.used = {numberX, 46};
        }
        columns_.number = {numberX - 55, 52};
        columns_.icon = {2, 18};
        columns_.name = {23, static_cast<unsigned>(columns_.number.x - 25)};
    } else
    {
        listX = MARGIN;
        const unsigned listWidth = size.x - 2u * MARGIN;
        const unsigned extra = listWidth - std::min(listWidth, LIST_WIDTH);
        const unsigned extraName = extra / 2u;
        const auto shift = static_cast<int>(extraName);
        const unsigned selectorWidth = HasPlayerSelector() ? 136u : 0u;
        const unsigned searchWidth = 150u + extraName;
        Place(ID_Search, DrawPoint(MARGIN, MARGIN), Extent(searchWidth, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(static_cast<int>(MARGIN + searchWidth) + 6, MARGIN),
                 listWidth - searchWidth - 6u - selectorWidth, 22);
        PlacePlayerSelector(DrawPoint(static_cast<int>(MARGIN + listWidth) - 130, MARGIN + 1), 130);
        headerY = MARGIN + 28;
        headerHeight = 20;
        list->SetRowHeight(WIDE_ROW_HEIGHT);
        Place(ID_List, DrawPoint(MARGIN, WIDE_LIST_Y),
              Extent(listWidth, size.y - std::min(size.y, WIDE_LIST_Y + MARGIN)));
        columns_.icon = {4, 22};
        columns_.name = {30, 184u + extraName};
        columns_.number = {218 + shift, 70};
        columns_.used = {292 + shift, 60};
        columns_.made = {356 + shift, 60};
        columns_.met = {420 + shift, 138u + extra - extraName};
    }
    const std::array<flat::Column, NUM_COLUMNS> headers = {
      {{0, static_cast<unsigned>(columns_.name.x) + columns_.name.width},
       columns_.number,
       columns_.used,
       columns_.made,
       columns_.met}};
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
    {
        if(headers[i].width == 0)
        {
            Hide(ID_Header + i);
            continue;
        }
        Place(ID_Header + i, DrawPoint(listX + headers[i].x, headerY), Extent(headers[i].width, headerHeight));
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetFont(IsNarrow() ? SmallFont : NormalFont);
    }
}

void iwPopulation::SetFilter(const Filter filter)
{
    filter_ = filter;
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwPopulation::SortBy(const Column column)
{
    // Noch einmal dieselbe Spalte: umgekehrt. Zahlen fangen mit der höchsten an, die Erfüllung mit der niedrigsten
    if(column == sortColumn_)
        sortDescending_ = !sortDescending_;
    else
        sortDescending_ = column != Column::Name && column != Column::Met;
    sortColumn_ = column;
    UpdateRows();
}

std::vector<iwPopulation::Row> iwPopulation::MakePeople() const
{
    const GamePlayer& player = gwv_.GetViewer().GetShownPlayer();
    const civ::Population& population = player.GetPopulation();
    const civ::PopulationBalance& balance = guide_->GetPopulationBalance(player);
    const civ::PopulationRules& rules = *civ::getActiveContent().GetPopulation();
    const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    std::vector<Row> rows;
    const auto add = [&](const std::string& text, const std::string& number, const std::string& tooltip) -> Row& {
        Row row;
        row.text = text;
        row.number = number;
        row.tooltip = text + "\n" + tooltip;
        rows.push_back(std::move(row));
        return rows.back();
    };
    const auto line = [](const std::string& text, const std::string& number) { return text + " " + number + "\n"; };
    const unsigned numSettlers = population.GetNumSettlers(), numIdle = population.GetNumIdle();
    const std::string births = formatTenths(balance.births);

    // So sehr werden sie gebraucht: dieselbe Zahl wie in der Warenverteilung
    add(_("Settlers"), helpers::toString(numSettlers),
        line(_("Everybody except soldiers:"), helpers::toString(numSettlers))
          + line(_("With work:"), helpers::toString(numSettlers - std::min(numIdle, numSettlers)))
          + line(_("New settlers in the next 10 minutes:"), births)
          + line(_("New since the start:"), helpers::toString(population.GetNumBorn())) + _("Needed:") + " "
          + civ::formatScarcity(worths.GetWorker().scarcity.Get()))
      .job = Job::Helper;
    Row& beds =
      add(_("Living space"), helpers::toString(numSettlers) + "/" + helpers::toString(population.GetNumBeds()),
          line(_("Beds in all homes:"), helpers::toString(population.GetNumBeds()))
            + line(_("Free beds:"), helpers::toString(balance.freeBeds))
            + line(_("Beds in homes being built:"), helpers::toString(balance.siteBeds))
            + line(_("Settlers without a bed:"), helpers::toString(balance.withoutBed)) + _("Needed:") + " "
            + civ::formatScarcity(worths.GetBed().scarcity.Get()) + "\n"
            + _("With more residents than beds the satisfaction drops"));
    beds.building = guide_->GetHouse();
    if(balance.withoutBed > 0)
        beds.color = flat::BAD;

    // Die Zeile zeigt, wie viele es jetzt sind. Auf die Zufriedenheit wirkt das Mittel, das nennt der Tooltip
    const unsigned unemployment = population.GetUnemployment(), penalty = population.GetSatisfactionPenalty();
    const std::string percentIdle = helpers::toString(numSettlers ? numIdle * 100u / numSettlers : 0u) + "%";
    Row& idle =
      add(_("Without work"), helpers::toString(numIdle),
          line(_("They wait at home until somebody needs them:"), helpers::toString(numIdle) + " (" + percentIdle + ")")
            + line(_("Average of the last 10 minutes:"), helpers::toString(unemployment) + "%")
            + _("Satisfaction of all homes:") + " -" + helpers::toString(penalty) + "%"
            + describeBrakes(rules, population));
    idle.met = percentIdle;
    if(penalty > 0)
        idle.color = flat::WARN;
    add(_("Open jobs"), helpers::toString(balance.openJobs + balance.siteJobs),
        line(_("Buildings and sites looking for somebody now:"), helpers::toString(balance.openJobs))
          + line(_("Jobs in buildings being built:"), helpers::toString(balance.siteJobs))
          + _("Soldiers to recruit now:") + " " + helpers::toString(balance.recruits));
    const civ::ProductionCosts& costs = worths.GetCosts();
    const civ::Worth goods = costs.GetGoodsPerSettler(), living = costs.GetLivingCosts();
    add(_("Wage"), civ::formatWorth(costs.GetWage()),
        line(_("What a minute of work costs:"), civ::formatWorth(costs.GetWage()))
          + line(_("What a settler needs to live per minute:"), civ::formatWorth(living))
          + line(_("- food, water and warmth:"), civ::formatWorth(goods))
          + line(_("- his bed:"), civ::formatWorth(living - std::min(goods, living)))
          + line(_("What buildings yield per minute:"),
                 civ::formatHundredths(static_cast<unsigned>(costs.GetYield() / 100)) + "% " + _("of their worth"))
          + _("With settlers without work the wage is what they need to live. When settlers are missing, it rises. "
              "Expensive work makes tools and machines pay off"));
    if(const unsigned homeless = population.GetNumHomeless(); homeless > 0)
    {
        add(_("Without a home"), helpers::toString(homeless),
            _("Their home is gone. They move to the nearest free bed"))
          .color = flat::BAD;
    }
    std::string deaths;
    unsigned numDead = 0;
    for(unsigned i = 0; i < needs.size(); ++i)
    {
        // Ohne eine einzige Behausung seit Beginn gibt es noch keine Zählung
        const unsigned num = population.GetDwellings().empty() ? 0u : population.GetNumDead(i);
        numDead += num;
        if(needs[i].IsDeadly())
            deaths += (deaths.empty() ? "" : "\n") + helpers::toString(num) + " " + needs[i].deathText;
    }
    if(population.GetNumDeadSoldiers() > 0)
        deaths +=
          "\n" + std::string(_("Soldiers among them:")) + " " + helpers::toString(population.GetNumDeadSoldiers());
    add(_("Deaths"), helpers::toString(numDead), deaths).color = numDead > 0 ? flat::WARN : flat::TEXT;
    add(_("Soldiers"),
        helpers::toString(population.GetNumSoldiers()) + "/" + helpers::toString(population.GetNumSoldierPlaces()),
        std::string(_("Soldiers and places for them. New soldiers are recruited only while there are places. "
                      "Every occupied military building brings places. Soldiers need as much food, water and warmth "
                      "as settlers")))
      .job = Job::Private;

    const std::optional<unsigned> satisfaction = population.GetSatisfaction(std::nullopt);
    Row& mean = add(_("Satisfaction"), "",
                    std::string(_("Average of all needs by their weight, less with too many residents and many "
                                  "settlers without work"))
                      + "\n" + _("Settlers work faster the more satisfied they are"));
    mean.percent = satisfaction;
    mean.met = satisfaction ? helpers::toString(*satisfaction) + "%" : "-";
    if(satisfaction)
    {
        const std::string speed = helpers::toString(rules.GetWorkSpeed(*satisfaction)) + "%";
        mean.tooltip += "\n" + std::string(_("Work speed now:")) + " " + speed;
        add(_("Work speed"), speed,
            std::string(_("So fast do the settlers work, depending on their satisfaction:"))
              + "\n0%: " + helpers::toString(rules.GetWorkSpeed(0))
              + "%, 100%: " + helpers::toString(rules.GetWorkSpeed(100)) + "%");
    }
    return rows;
}

std::vector<iwPopulation::Row> iwPopulation::MakeNeeds(const unsigned estate) const
{
    const GamePlayer& player = gwv_.GetViewer().GetShownPlayer();
    const civ::Population& population = player.GetPopulation();
    const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
    const std::vector<unsigned>& needIds = civ::getActiveContent().GetEstates()[estate].needs;
    const std::vector<civ::Population::Demand> demands = population.GetDemand();
    std::vector<Row> rows;
    for(unsigned i = 0; i < needIds.size(); ++i)
    {
        const civ::Need& need = needs[needIds[i]];
        // Was die Behausungen in den letzten 10 Minuten brauchten, bekamen und zu Hause haben
        uint64_t needed = 0, used = 0, atHome = 0, coming = 0;
        for(const auto& dwelling : population.GetDwellings())
        {
            if(dwelling->estate != estate)
                continue;
            const civ::NeedState& state = dwelling->needs[i];
            needed += std::accumulate(state.needed.begin(), state.needed.end(), uint64_t(0));
            used += std::accumulate(state.used.begin(), state.used.end(), uint64_t(0));
            atHome += state.GetStock();
            coming += state.GetIncoming();
        }
        // Die Waren, die es erfüllen: dieselben Zahlen wie in der Warenverteilung
        const std::optional<unsigned> group = guide_->FindGroup(need.wares);
        const civ::WareNumbers numbers =
          group ? guide_->CalcGroupValues(player, *group) : guide_->CalcValues(player, need.wares.front());
        const auto demand = helpers::find_if(demands, [&](const civ::Population::Demand& entry) {
            return entry.estate == estate && entry.need == needIds[i];
        });

        Row row;
        row.text = _(need.title);
        row.good = numbers.mostStocked;
        row.need = needIds[i];
        // Dieselbe Zahl wie in der Warenleiste und in „Stock“
        row.number = std::to_string(numbers.stock);
        row.numberValue = numbers.stock;
        row.used = formatPieces(numbers.consumption);
        row.usedValue = numbers.consumption;
        row.made = formatPieces(numbers.production);
        row.madeValue = numbers.production;
        const std::optional<unsigned> percent = population.GetFulfilment(needIds[i], estate);
        row.percent = percent;
        row.metValue = percent.value_or(100u);
        row.met = percent ? helpers::toString(*percent) + "%" : "-";
        if(percent && *percent < 90u)
            row.color = *percent < 50u ? flat::BAD : flat::WARN;

        const std::string wares = group ? guide_->GetGroups()[*group].title : civ::getWareTitle(need.wares.front());
        row.tooltip = row.text + "\n" + _("Met in the last 10 minutes:") + " " + row.met + " (" + formatUnits(used)
                      + " " + _("of") + " " + formatUnits(needed) + ")\n" + _("At home:") + " " + formatUnits(atHome)
                      + ", " + _("on the way:") + " " + formatUnits(coming) + "\n\n"
                      + (wares == row.text ? "" : wares + "\n") + civ::WareGuide::DescribeNumbers(numbers) + "\n"
                      + _("Needed by the homes in 10 minutes:") + " "
                      + formatTenths(demand == demands.end() ? 0 : demand->amount);
        // So lange reicht der Vorrat der Lager, wenn mehr verbraucht als hergestellt wird
        if(numbers.consumption > numbers.production)
        {
            const civ::Amount perMinute = std::max<civ::Amount>(1, (numbers.consumption - numbers.production)
                                                                     / static_cast<civ::Amount>(civ::BALANCE_MINUTES));
            const civ::Amount minutes = static_cast<civ::Amount>(numbers.inWarehouses) * civ::AMOUNT_UNIT / perMinute;
            row.tooltip += "\n" + std::string(_("The stock lasts for")) + " " + std::to_string(minutes) + " min";
        } else
            row.tooltip += "\n" + std::string(_("Enough is made, the stock does not shrink"));
        row.tooltip += "\n\n" + describeNeed(need) + "\n" + _("Click: all wares for it, who makes and needs them");
        rows.push_back(std::move(row));
    }
    return rows;
}

std::vector<iwPopulation::Row> iwPopulation::MakeHomes() const
{
    const civ::Population& population = gwv_.GetViewer().GetShownPlayer().GetPopulation();
    const std::vector<civ::Estate>& estates = civ::getActiveContent().GetEstates();
    const std::vector<civ::Need>& needs = civ::getActiveContent().GetNeeds();
    std::vector<Row> rows;
    for(const auto& dwelling : population.GetDwellings())
    {
        const unsigned residents = dwelling->GetNumResidents(), beds = population.GetNumBeds(*dwelling);
        Row row;
        row.building = dwelling->building->GetBuildingType();
        row.text = civ::getBuildingTitle(*row.building);
        row.pos = dwelling->building->GetPos();
        row.number = helpers::toString(residents) + "/" + helpers::toString(beds);
        row.numberValue = residents;
        row.percent = dwelling->satisfaction;
        row.metValue = dwelling->satisfaction;
        row.met = helpers::toString(dwelling->satisfaction) + "%";
        row.tooltip = row.text + "\n" + _("Residents / beds:") + " " + row.number + ", " + _("without work:") + " "
                      + helpers::toString(dwelling->GetNumIdle()) + "\n" + _("Satisfaction:") + " " + row.met;
        for(unsigned i = 0; i < dwelling->needs.size(); ++i)
        {
            const unsigned percent = dwelling->needs[i].GetFulfilment();
            row.tooltip += "\n" + std::string(_(needs[estates[dwelling->estate].needs[i]].title)) + " "
                           + helpers::toString(percent) + "%";
            if(residents > 0 && percent < 90u)
                row.color = flat::WARN;
        }
        // Was die Zufriedenheit unter den Durchschnitt der Bedürfnisse drückt
        if(residents > beds)
        {
            row.color = flat::BAD;
            row.tooltip += "\n" + std::string(_("Too few beds: satisfaction only")) + " " + helpers::toString(beds)
                           + "/" + helpers::toString(residents);
        }
        if(const unsigned penalty = population.GetSatisfactionPenalty(); penalty > 0)
        {
            row.tooltip += "\n" + std::string(_("Too many settlers in the land are without work:")) + " -"
                           + helpers::toString(penalty) + "%";
        }
        if(const auto gfs = population.GetGFsToNextSettler(*dwelling))
        {
            row.tooltip += "\n" + std::string(_("Next new settler in")) + " " + formatGFs(*gfs);
        } else if(const auto deathGFs = population.GetGFsToNextDeath(*dwelling))
        {
            row.color = flat::BAD;
            row.tooltip += "\n" + getNextDeathText(*dwelling) + " " + formatGFs(*deathGFs);
        }
        row.tooltip += "\n" + describePopulationFactor(population, *dwelling);
        row.tooltip += "\n" + std::string(_("Click: go there"));
        rows.push_back(std::move(row));
    }
    return rows;
}

void iwPopulation::AddSection(const std::string& title, std::vector<Row> rows, const bool isSorted)
{
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    helpers::erase_if(rows, [&](const Row& row) {
        // Ein Bedürfnis findet die Suche auch nach seinen Waren
        const bool isFound =
          civ::matchesSearch(row.text, search)
          || (row.need
              && helpers::contains_if(civ::getActiveContent().GetNeeds()[*row.need].wares,
                                      [&](const GoodType good) { return guide_->Matches(good, search); }));
        const bool isMissing = row.color == flat::WARN || row.color == flat::BAD;
        return !isFound || (filter_ == Filter::Missing && !isMissing);
    });
    if(rows.empty())
        return;
    if(isSorted)
    {
        const auto getValue = [this](const Row& row) -> int64_t {
            switch(sortColumn_)
            {
                case Column::Number: return row.numberValue;
                case Column::Used: return row.usedValue;
                case Column::Made: return row.madeValue;
                case Column::Met: return row.metValue;
                default: return 0;
            }
        };
        std::stable_sort(rows.begin(), rows.end(), [&](const Row& lhs, const Row& rhs) {
            const int64_t lhsValue = getValue(lhs), rhsValue = getValue(rhs);
            if(lhsValue != rhsValue)
                return sortDescending_ ? lhsValue > rhsValue : lhsValue < rhsValue;
            if(sortColumn_ == Column::Name && sortDescending_)
                return lhs.text > rhs.text;
            return lhs.text < rhs.text;
        });
    }
    Row heading;
    heading.isHeading = true;
    heading.text = title;
    rows_.push_back(std::move(heading));
    std::move(rows.begin(), rows.end(), std::back_inserter(rows_));
}

void iwPopulation::UpdateRows()
{
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    CheckButton(ID_Header, NUM_COLUMNS, static_cast<unsigned>(sortColumn_));
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetSortArrow(i == static_cast<unsigned>(sortColumn_), sortDescending_);
    rows_.clear();
    if(filter_ == Filter::All || filter_ == Filter::Missing)
        AddSection(_("People"), MakePeople(), false);
    if(filter_ != Filter::Homes)
    {
        const std::vector<civ::Estate>& estates = civ::getActiveContent().GetEstates();
        for(unsigned i = 0; i < estates.size(); ++i)
        {
            AddSection(std::string(_("Needs")) + (estates.size() > 1u ? ": " + std::string(_(estates[i].title)) : ""),
                       MakeNeeds(i), true);
        }
    }
    if(filter_ != Filter::Needs)
    {
        const std::size_t numBefore = rows_.size();
        AddSection(_("Homes"), MakeHomes(), true);
        if(rows_.size() > numBefore)
            rows_[numBefore].text += " (" + helpers::toString(rows_.size() - numBefore - 1u) + ")";
    }
    if(rows_.empty() && filter_ == Filter::Missing)
    {
        Row row;
        row.text = _("Nothing is missing");
        rows_.push_back(std::move(row));
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

std::vector<std::string> iwPopulation::GetTexts() const
{
    std::vector<std::string> result;
    for(const Row& row : rows_)
    {
        std::string text = row.text;
        for(const std::string& cell : {row.number, row.used, row.made, row.met})
            text += cell.empty() ? "" : " " + cell;
        result.push_back(std::move(text));
    }
    return result;
}

std::vector<std::string> iwPopulation::GetTooltips() const
{
    std::vector<std::string> result;
    for(const Row& row : rows_)
        result.push_back(row.tooltip);
    return result;
}

void iwPopulation::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                           const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(entry.isHeading)
    {
        DrawHeading(area, entry.text);
        return;
    }
    const bool isLink = entry.pos.isValid() || entry.need;
    DrawRectangle(area, isLink && mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    const Rect iconArea = flat::getColumn(area, columns_.icon, 1);
    if(entry.building)
        flat::drawBuilding(gwv_.GetViewer().GetShownPlayer().nation, *entry.building, iconArea);
    else if(entry.job)
        flat::drawJob(*entry.job, iconArea);
    else if(entry.good != GoodType::Nothing)
        flat::drawWare(entry.good, iconArea);
    flat::drawText(flat::getColumn(area, columns_.name), entry.text, entry.color);
    const auto drawNumber = [&area](const flat::Column& column, const std::string& text, const unsigned color) {
        flat::drawText(flat::getColumn(area, column), text, color, NormalFont, FontStyle::AlignH::RIGHT);
    };
    drawNumber(columns_.number, entry.number, flat::TEXT_HEAD);
    drawNumber(columns_.used, entry.used, flat::TEXT_DIM);
    drawNumber(columns_.made, entry.made, flat::TEXT_DIM);
    const Rect metArea = flat::getColumn(area, columns_.met, IsNarrow() ? 1 : 2);
    if(entry.percent)
        flat::drawBar(metArea, std::min(100u, *entry.percent), 100, getFulfilmentColor(*entry.percent), entry.met);
    else
        flat::drawText(metArea, entry.met, entry.color, NormalFont, FontStyle::AlignH::CENTER);
}

void iwPopulation::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/, const bool isDrag)
{
    if(isDrag || row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(entry.pos.isValid())
        gwv_.MoveToMapPt(entry.pos);
    else if(entry.need)
    {
        // Die Gruppe seiner Waren, z. B. Food mit allen Speisen. Gibt es nur eine Ware, ihre Seite
        const std::vector<GoodType>& wares = civ::getActiveContent().GetNeeds()[*entry.need].wares;
        if(const std::optional<unsigned> group = guide_->FindGroup(wares))
            iwGuide::Open(gwv_.GetViewer(), iwGuide::GroupEntry{*group});
        else
            iwGuide::Open(gwv_.GetViewer(), wares.front());
    }
}

std::string iwPopulation::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    return row < rows_.size() ? rows_[row].tooltip : "";
}

void iwPopulation::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
    else if(ctrl_id >= ID_Header && ctrl_id < ID_Header + NUM_COLUMNS)
        SortBy(static_cast<Column>(ctrl_id - ID_Header));
}

void iwPopulation::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwPopulation::OnShownPlayerChanged()
{
    UpdateRows();
}

void iwPopulation::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdatePlayerSelector(gwv_.GetViewer());
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL)
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

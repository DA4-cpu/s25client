// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwPopulation.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/noBaseBuilding.h"
#include "civ/Content.h"
#include "civ/Population.h"
#include "civ/WareGuide.h"
#include "drivers/VideoDriverWrapper.h"
#include "dwellingRows.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>

namespace {
constexpr unsigned MARGIN = 6;
constexpr unsigned ROW_HEIGHT = 19;
constexpr unsigned NAME_WIDTH = 150;
constexpr unsigned CELL_WIDTH = 92;
/// Behausungen mit Mangel, die höchstens in der Liste stehen
constexpr unsigned MAX_HOMES = 8;
/// Ab dieser Zufriedenheit gehört eine Behausung nicht mehr dazu
constexpr unsigned GOOD_SATISFACTION = 80;
constexpr unsigned UPDATE_INTERVAL = 500;
enum
{
    ID_List = 1,
    ID_Player
};

/// Spalten: je Stand eine und eine für alle. Gibt es nur einen Stand, reicht die für ihn
unsigned getNumColumns()
{
    const auto numEstates = static_cast<unsigned>(civ::getActiveContent().GetEstates().size());
    return numEstates > 1u ? numEstates + 1u : 1u;
}
/// Zeilen, die immer da sind, ohne die Behausungen mit Mangel
unsigned getNumFixedRows()
{
    // Überschrift, Bewohner, Zufriedenheit, Tempo; Überschrift und 5 Zeilen über die Leute, Tote je Bedürfnis,
    // Überschrift der Behausungen
    const auto numNeeds = static_cast<unsigned>(civ::getActiveContent().GetNeeds().size());
    return 4u + numNeeds + 6u + 1u + 1u;
}
unsigned getWidth()
{
    return 2u * MARGIN + NAME_WIDTH + std::max(2u, getNumColumns()) * CELL_WIDTH;
}
} // namespace

iwPopulation::iwPopulation(GameWorldView& gwv)
    : iwFlat(CGI_POPULATION, IngameWindow::posLastOrCenter,
             Extent(getWidth(), 2u * MARGIN + (getNumFixedRows() + MAX_HOMES) * ROW_HEIGHT + 24u), _("Population")),
      gwv_(gwv)
{
    AddPlayerSelector(ID_Player, DrawPoint(MARGIN, MARGIN), getWidth() - 2u * MARGIN, gwv.GetViewer());
    const int listY = HasPlayerSelector() ? static_cast<int>(MARGIN) + 24 : static_cast<int>(MARGIN);
    const unsigned listHeight = (getNumFixedRows() + MAX_HOMES) * ROW_HEIGHT;
    AddRowList(ID_List, DrawPoint(MARGIN, listY), Extent(getWidth() - 2u * MARGIN, listHeight), ROW_HEIGHT);
    SetIwSize(Extent(getWidth(), static_cast<unsigned>(listY) + listHeight + MARGIN));
    UpdateRows();
}

void iwPopulation::UpdateRows()
{
    const GamePlayer& player = GetSelectedPlayer(gwv_.GetViewer());
    const civ::Population& population = player.GetPopulation();
    const civ::Content& content = civ::getActiveContent();
    const std::vector<civ::Estate>& estates = content.GetEstates();
    const std::vector<civ::Need>& needs = content.GetNeeds();
    rows_.clear();

    // Je Stand und für alle
    std::vector<std::optional<unsigned>> columns;
    for(unsigned i = 0; i < estates.size(); ++i)
        columns.emplace_back(i);
    if(estates.size() > 1u)
        columns.emplace_back();
    const auto addPercentRow = [&](const std::string& text, const auto& getPercent) -> Row& {
        Row row;
        row.text = text;
        for(const auto& estate : columns)
        {
            const std::optional<unsigned> percent = getPercent(estate);
            row.cells.push_back({percent ? helpers::toString(*percent) + "%" : "-", percent});
        }
        rows_.push_back(std::move(row));
        return rows_.back();
    };

    Row heading;
    heading.isHeading = true;
    heading.text = _("Needs, last 10 minutes");
    for(const auto& estate : columns)
        heading.cells.push_back({estate ? _(estates[*estate].title) : _("All"), std::nullopt});
    rows_.push_back(heading);
    Row residents;
    residents.text = _("Residents / beds");
    for(const auto& estate : columns)
    {
        unsigned numResidents = 0, numBeds = 0;
        for(const auto& dwelling : population.GetDwellings())
        {
            if(estate && dwelling->estate != *estate)
                continue;
            numResidents += dwelling->GetNumResidents();
            numBeds += population.GetNumBeds(*dwelling);
        }
        residents.cells.push_back({helpers::toString(numResidents) + "/" + helpers::toString(numBeds), std::nullopt});
    }
    residents.tooltip = _("With more residents than beds the satisfaction drops");
    rows_.push_back(residents);
    for(unsigned i = 0; i < needs.size(); ++i)
    {
        Row& row = addPercentRow(
          _(needs[i].title), [&](const std::optional<unsigned> estate) { return population.GetFulfilment(i, estate); });
        row.good = needs[i].satisfiers.front().ware;
        row.tooltip = describeNeed(needs[i]);
    }
    addPercentRow(_("Satisfaction"), [&](const std::optional<unsigned> estate) {
        return population.GetSatisfaction(estate);
    }).tooltip = _("Average of all needs by their weight, less with too many residents");
    Row speed;
    speed.text = _("Work speed");
    for(const auto& estate : columns)
    {
        const auto satisfaction = population.GetSatisfaction(estate);
        speed.cells.push_back(
          {satisfaction ? helpers::toString(content.GetPopulation()->GetWorkSpeed(*satisfaction)) + "%" : "-",
           std::nullopt});
    }
    speed.tooltip = _("Settlers work faster the more satisfied they are");
    rows_.push_back(speed);

    const auto addHeading = [&](const std::string& text) {
        Row row;
        row.isHeading = true;
        row.text = text;
        rows_.push_back(std::move(row));
    };
    const auto addNumber = [&](const std::string& text, const std::string& number, const std::string& tooltip) {
        Row row;
        row.text = text;
        row.cells.push_back({number, std::nullopt});
        row.tooltip = tooltip;
        rows_.push_back(std::move(row));
    };
    addHeading(_("People"));
    addNumber(_("Settlers"), helpers::toString(population.GetNumSettlers()), _("Everybody except soldiers"));
    addNumber(_("Without work"), helpers::toString(population.GetNumIdle()),
              _("They wait at home until somebody needs them"));
    addNumber(_("Without a home"), helpers::toString(population.GetNumHomeless()),
              _("Their home is gone. They move to the nearest free bed"));
    addNumber(_("New since the start"), helpers::toString(population.GetNumBorn()),
              _("New settlers come only to homes with enough food"));
    std::string deaths;
    unsigned numDead = 0;
    for(unsigned i = 0; i < needs.size(); ++i)
    {
        // Ohne eine einzige Behausung seit Beginn gibt es noch keine Zählung
        const unsigned num = population.GetDwellings().empty() ? 0u : population.GetNumDead(i);
        numDead += num;
        if(needs[i].deadlyGFs > 0)
            deaths += (deaths.empty() ? "" : "\n") + helpers::toString(num) + " " + needs[i].deadlyText;
    }
    addNumber(_("Died of shortages"), helpers::toString(numDead), deaths);
    addNumber(_("Soldiers / places"),
              helpers::toString(population.GetNumSoldiers()) + "/"
                + helpers::toString(population.GetNumSoldierPlaces()),
              _("New soldiers are recruited only while there are places for them. "
                "Every occupied military building brings places"));

    // Behausungen mit der niedrigsten Zufriedenheit zuerst
    std::vector<const civ::Dwelling*> homes;
    for(const auto& dwelling : population.GetDwellings())
    {
        if(dwelling->GetNumResidents() > 0 && dwelling->satisfaction < GOOD_SATISFACTION)
            homes.push_back(dwelling.get());
    }
    std::stable_sort(homes.begin(), homes.end(), [](const civ::Dwelling* lhs, const civ::Dwelling* rhs) {
        return lhs->satisfaction < rhs->satisfaction;
    });
    addHeading(homes.empty() ? _("All homes are well supplied") : _("Homes where something is missing"));
    for(unsigned i = 0; i < homes.size() && i < MAX_HOMES; ++i)
    {
        const civ::Dwelling& home = *homes[i];
        Row row;
        row.text = civ::getBuildingTitle(home.building->GetBuildingType());
        row.pos = home.building->GetPos();
        row.cells.push_back({helpers::toString(home.satisfaction) + "%", home.satisfaction});
        // Was am meisten fehlt
        std::string missing;
        unsigned lowest = 100;
        for(unsigned n = 0; n < home.needs.size(); ++n)
        {
            const unsigned percent = home.needs[n].GetFulfilment();
            const std::string title = _(needs[estates[home.estate].needs[n]].title);
            row.tooltip += title + " " + helpers::toString(percent) + "%\n";
            if(percent < lowest)
            {
                lowest = percent;
                missing = title;
            }
        }
        const unsigned numResidents = home.GetNumResidents(), numBeds = population.GetNumBeds(home);
        row.tooltip += helpers::toString(numResidents) + "/" + helpers::toString(numBeds) + " " + _("beds") + "\n"
                       + _("Click: go there");
        row.cells.push_back({lowest < 90u || numResidents <= numBeds ? missing : std::string(_("beds")), std::nullopt});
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
        for(const Cell& cell : row.cells)
            text += " " + cell.text;
        result.push_back(std::move(text));
    }
    return result;
}

void iwPopulation::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                           const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    const auto getCell = [&](const unsigned i) {
        return Rect(pos + DrawPoint(static_cast<int>(NAME_WIDTH + i * CELL_WIDTH), 1),
                    Extent(CELL_WIDTH - 6u, size.y - 2u));
    };
    if(entry.isHeading)
        DrawHeading(area, entry.text);
    else
    {
        const bool isLink = entry.pos.isValid() || entry.good != GoodType::Nothing;
        DrawRectangle(area, isLink && mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
        flat::drawWare(entry.good, Rect(pos + DrawPoint(3, 1), Extent(21, size.y - 2u)));
        flat::drawText(Rect(pos + DrawPoint(27, 0), Extent(NAME_WIDTH - 31u, size.y)), entry.text);
    }
    for(unsigned i = 0; i < entry.cells.size(); ++i)
    {
        const Cell& cell = entry.cells[i];
        if(cell.percent)
            flat::drawBar(getCell(i), std::min(100u, *cell.percent), 100, getFulfilmentColor(*cell.percent), cell.text);
        else
            flat::drawText(getCell(i), cell.text, entry.isHeading ? flat::TEXT_HEAD : flat::TEXT, NormalFont,
                           FontStyle::AlignH::CENTER);
    }
}

void iwPopulation::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/, const bool isDrag)
{
    if(isDrag || row >= rows_.size())
        return;
    if(rows_[row].pos.isValid())
        gwv_.MoveToMapPt(rows_[row].pos);
    else if(rows_[row].good != GoodType::Nothing)
        iwGuide::Open(gwv_.GetViewer(), rows_[row].good);
}

std::string iwPopulation::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    return row < rows_.size() ? rows_[row].tooltip : "";
}

void iwPopulation::Msg_ComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    iwFlat::Msg_ComboSelectItem(ctrl_id, selection);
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

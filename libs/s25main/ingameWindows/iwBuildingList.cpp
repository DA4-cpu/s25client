// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwBuildingList.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/BuildingCount.h"
#include "gameData/BuildingProperties.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr unsigned MARGIN = 8;
constexpr unsigned CONTENT_HEIGHT = 480;
constexpr unsigned ROW_HEIGHT = 26;
constexpr unsigned UPDATE_INTERVAL = 500;

/// Spalten: linker Rand und Breite in der Zeile
struct ColumnArea
{
    int x;
    unsigned width;
};
constexpr ColumnArea COL_ICON{4, 30};
constexpr ColumnArea COL_NAME{40, 180};
constexpr ColumnArea COL_NUMBER{224, 64};
constexpr ColumnArea COL_SITES{292, 64};
constexpr ColumnArea COL_PRODUCTIVITY{362, 150};
constexpr ColumnArea COL_GO{518, 56};
constexpr unsigned LIST_WIDTH = 578 + 14;

enum
{
    ID_Search = 1,
    ID_List,
    ID_Player,
    ID_Filter = 10,
    ID_Header = 20
};

Rect getColumn(const Rect& row, const ColumnArea& column, const int padding = 0)
{
    return Rect(row.getOrigin() + DrawPoint(column.x, padding),
                Extent(column.width, row.getSize().y - 2u * static_cast<unsigned>(padding)));
}

bool isInColumn(const DrawPoint& pos, const ColumnArea& column)
{
    return pos.x >= column.x && pos.x < column.x + static_cast<int>(column.width);
}
} // namespace

iwBuildingList::iwBuildingList(GameWorldView& gwv)
    : iwFlat(CGI_BUILDINGS, IngameWindow::posLastOrCenter, Extent(LIST_WIDTH + 2u * MARGIN, CONTENT_HEIGHT),
             _("Buildings")),
      gwv_(gwv), guide_(getWareGuide(gwv.GetWorld()))
{
    AddSearch(ID_Search, DrawPoint(MARGIN, MARGIN), 214);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("Built"), gettext_noop("Buildings you have or are building")},
       {gettext_noop("All"), gettext_noop("All buildings of the game")},
       {gettext_noop("Slow"), gettext_noop("Productivity of 50% or less")}}};
    constexpr unsigned filterWidth = 80;
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(MARGIN + 224 + i * (filterWidth + 4u), MARGIN), Extent(filterWidth, 22),
                      _(filters[i].first), _(filters[i].second));
    AddPlayerSelector(ID_Player, DrawPoint(MARGIN + 224 + NUM_FILTERS * (filterWidth + 4u), MARGIN + 1), 110,
                      gwv.GetViewer());
    const std::array<std::pair<ColumnArea, const char*>, NUM_COLUMNS> headers = {
      {{ColumnArea{0, 220}, gettext_noop("Building")},
       {COL_NUMBER, gettext_noop("Built")},
       {COL_SITES, gettext_noop("Sites")},
       {COL_PRODUCTIVITY, gettext_noop("Productivity")}}};
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        AddFlatButton(ID_Header + i, DrawPoint(MARGIN + headers[i].first.x, MARGIN + 28),
                      Extent(headers[i].first.width, 20), _(headers[i].second), _("Click: sort"));
    AddRowList(ID_List, DrawPoint(MARGIN, MARGIN + 50), Extent(LIST_WIDTH, CONTENT_HEIGHT - 2u * MARGIN - 50u),
               ROW_HEIGHT);
    UpdateRows();
}

void iwBuildingList::UpdateRows()
{
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    CheckButton(ID_Header, NUM_COLUMNS, static_cast<unsigned>(sortColumn_));
    const BuildingRegister& reg = GetSelectedPlayer(gwv_.GetViewer()).GetBuildingRegister();
    const BuildingCount count = reg.GetBuildingNums();
    const auto productivities = reg.CalcProductivities();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    rows_.clear();
    for(const BuildingType bld : guide_->GetBuildings())
    {
        if(!guide_->Matches(bld, search))
            continue;
        Row row{bld};
        row.number = count.buildings[bld];
        row.sites = count.buildingSites[bld];
        const bool works = BuildingProperties::IsUsual(bld) && guide_->GetBuilding(bld).stepGFs > 0;
        if(works && row.number > 0)
            row.productivity = productivities[bld];
        const bool isShown = filter_ == Filter::All || (filter_ == Filter::Built && (row.number > 0 || row.sites > 0))
                             || (filter_ == Filter::Slow && row.productivity && *row.productivity <= 50u);
        if(isShown)
            rows_.push_back(row);
    }
    const auto getValue = [this](const Row& row) -> int {
        switch(sortColumn_)
        {
            case Column::Number: return static_cast<int>(row.number);
            case Column::Sites: return static_cast<int>(row.sites);
            case Column::Productivity: return row.productivity ? static_cast<int>(*row.productivity) : -1;
            default: return 0;
        }
    };
    std::sort(rows_.begin(), rows_.end(), [&](const Row& lhs, const Row& rhs) {
        const int lhsValue = getValue(lhs), rhsValue = getValue(rhs);
        if(lhsValue != rhsValue)
            return sortDescending_ ? lhsValue > rhsValue : lhsValue < rhsValue;
        const bool isLess = civ::getBuildingTitle(lhs.bld) < civ::getBuildingTitle(rhs.bld);
        return sortColumn_ == Column::Name && sortDescending_ ? !isLess && lhs.bld != rhs.bld : isLess;
    });
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

void iwBuildingList::SetFilter(const Filter filter)
{
    filter_ = filter;
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwBuildingList::SortBy(const Column column)
{
    // Noch einmal dieselbe Spalte: umgekehrt. Zahlen fangen mit der höchsten an
    sortDescending_ = column == sortColumn_ ? !sortDescending_ : column != Column::Name;
    sortColumn_ = column;
    UpdateRows();
}

std::vector<BuildingType> iwBuildingList::GetShown() const
{
    std::vector<BuildingType> result;
    for(const Row& row : rows_)
        result.push_back(row.bld);
    return result;
}

void iwBuildingList::GoToNext(const BuildingType bld)
{
    const BuildingRegister& reg = GetSelectedPlayer(gwv_.GetViewer()).GetBuildingRegister();
    std::vector<MapPoint> places;
    const auto addPlaces = [&](const auto& buildings) {
        for(const auto* building : buildings)
        {
            if(building->GetBuildingType() == bld)
                places.push_back(building->GetPos());
        }
    };
    if(BuildingProperties::IsMilitary(bld))
        addPlaces(reg.GetMilitaryBuildings());
    else if(BuildingProperties::IsWareHouse(bld))
        addPlaces(reg.GetStorehouses());
    else
        addPlaces(reg.GetBuildings(bld));
    if(places.empty())
        addPlaces(reg.GetBuildingSites());
    if(places.empty())
        return;
    if(lastBuilding_ != bld)
        nextIdx_ = 0;
    lastBuilding_ = bld;
    gwv_.MoveToMapPt(places[nextIdx_ % places.size()]);
    nextIdx_ = (nextIdx_ + 1u) % static_cast<unsigned>(places.size());
}

void iwBuildingList::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                             const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    const bool exists = entry.number > 0 || entry.sites > 0;
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    flat::drawBuilding(GetSelectedPlayer(gwv_.GetViewer()).nation, entry.bld, getColumn(area, COL_ICON, 1), !exists);
    flat::drawText(getColumn(area, COL_NAME), civ::getBuildingTitle(entry.bld), exists ? flat::TEXT : flat::TEXT_DIM);
    flat::drawText(getColumn(area, COL_NUMBER), helpers::toString(entry.number),
                   entry.number > 0 ? flat::TEXT_HEAD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    flat::drawText(getColumn(area, COL_SITES), entry.sites > 0 ? helpers::toString(entry.sites) : "-",
                   entry.sites > 0 ? flat::MANUAL : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    if(entry.productivity)
    {
        const unsigned value = *entry.productivity;
        flat::drawBar(getColumn(area, COL_PRODUCTIVITY, 4), value, 100,
                      value > 50 ? flat::GOOD : (value > 20 ? flat::WARN : flat::BAD), helpers::toString(value) + "%");
    }
    if(exists)
        flat::drawButton(getColumn(area, COL_GO, 3), _("Go to"), mousePos && isInColumn(*mousePos, COL_GO));
}

void iwBuildingList::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(isDrag || row >= rows_.size())
        return;
    if(isInColumn(pos, COL_GO))
        GoToNext(rows_[row].bld);
    else
        iwGuide::Open(gwv_.GetViewer(), rows_[row].bld);
}

std::string iwBuildingList::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    if(row >= rows_.size())
        return "";
    if(isInColumn(pos, COL_GO))
        return _("Click again: the next building of this type");
    return guide_->DescribeBuilding(rows_[row].bld);
}

void iwBuildingList::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
    else if(ctrl_id >= ID_Header && ctrl_id < ID_Header + NUM_COLUMNS)
        SortBy(static_cast<Column>(ctrl_id - ID_Header));
}

void iwBuildingList::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwBuildingList::Msg_ComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    iwFlat::Msg_ComboSelectItem(ctrl_id, selection);
    UpdateRows();
}

void iwBuildingList::Msg_PaintBefore()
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

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwBuildingList.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHouse.h"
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
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned LIST_WIDTH = 578 + 12;
constexpr unsigned WIDE_ROW_HEIGHT = 22;
constexpr unsigned WIDE_LIST_Y = MARGIN + 50;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 276;
constexpr unsigned NARROW_ROW_HEIGHT = 18;
constexpr unsigned UPDATE_INTERVAL = 500;

enum
{
    ID_Search = 1,
    ID_List,
    ID_Player,
    ID_Filter = 10,
    ID_Header = 20
};
} // namespace

iwBuildingList::iwBuildingList(GameWorldView& gwv)
    : iwFlat(CGI_BUILDINGS, FlatWidths{LIST_WIDTH + 2u * MARGIN, NARROW_WIDTH}, _("Buildings")), gwv_(gwv),
      guide_(getWareGuide(gwv.GetWorld()))
{
    AddSearch(ID_Search, DrawPoint(0, 0), 214);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("Built"), gettext_noop("Buildings you have or are building")},
       {gettext_noop("All"), gettext_noop("All buildings of the game")},
       {gettext_noop("Slow"), gettext_noop("Productivity of 50% or less")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(80, 22), _(filters[i].first), _(filters[i].second));
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), 110, gwv.GetViewer());
    const std::array<std::pair<const char*, const char*>, NUM_COLUMNS> headers = {
      {{gettext_noop("Building"), gettext_noop("Click: sort")},
       {gettext_noop("Built"), gettext_noop("How many you have. Click: sort")},
       {gettext_noop("Sites"), gettext_noop("Building sites. Click: sort")},
       {gettext_noop("Productivity"),
        gettext_noop("Productivity: how much of the last 10 minutes they worked with success. Paused buildings do not "
                     "count. Click: sort")}}};
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        AddFlatButton(ID_Header + i, DrawPoint(0, 0), Extent(60, 20), _(headers[i].first), _(headers[i].second));
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);
    UpdateRows();
    StartLayout();
}

unsigned iwBuildingList::GetWideHeight() const
{
    // Zwei Zeilen mehr für Gebäude, die dazukommen
    return WIDE_LIST_Y + (static_cast<unsigned>(rows_.size()) + 2u) * WIDE_ROW_HEIGHT + 4u + WIDE_ROW_HEIGHT + MARGIN;
}

void iwBuildingList::Layout(const Extent& size)
{
    auto* list = GetCtrl<ctrlRowList>(ID_List);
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
        const int totalY = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN + NARROW_ROW_HEIGHT);
        Place(ID_List, DrawPoint(x, listY), Extent(width, static_cast<unsigned>(std::max(0, totalY - 4 - listY))));
        totalArea_ = Rect(DrawPoint(x, totalY), Extent(width, NARROW_ROW_HEIGHT));
        const auto right = static_cast<int>(list->GetRowWidth());
        columns_.go = {right - 19, 18};
        // Breiter gezogen: ein längerer Balken, sonst bekommt der Name den Rest
        const unsigned extra = size.x - std::min(size.x, NARROW_WIDTH);
        const unsigned barWidth = 42u + std::min(60u, extra / 3u);
        columns_.productivity = {columns_.go.x - 2 - static_cast<int>(barWidth), barWidth};
        columns_.sites = {columns_.productivity.x - 24, 22};
        columns_.number = {columns_.sites.x - 26, 24};
        columns_.icon = {1, 25};
        columns_.name = {29, static_cast<unsigned>(columns_.number.x - 31)};
    } else
    {
        listX = MARGIN;
        const unsigned listWidth = size.x - 2u * MARGIN;
        const unsigned extra = listWidth - std::min(listWidth, LIST_WIDTH);
        const unsigned extraName = extra / 2u;
        const auto left = static_cast<int>(MARGIN + extraName);
        Place(ID_Search, DrawPoint(MARGIN, MARGIN), Extent(214u + extraName, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(left + 224, MARGIN), 248u, 22);
        PlacePlayerSelector(DrawPoint(left + 476, MARGIN + 1), 110u + extra - extraName);
        headerY = MARGIN + 28;
        headerHeight = 20;
        list->SetRowHeight(WIDE_ROW_HEIGHT);
        const int totalY = static_cast<int>(size.y) - static_cast<int>(MARGIN + WIDE_ROW_HEIGHT);
        Place(ID_List, DrawPoint(MARGIN, WIDE_LIST_Y),
              Extent(listWidth, static_cast<unsigned>(std::max(0, totalY - 4 - static_cast<int>(WIDE_LIST_Y)))));
        totalArea_ = Rect(DrawPoint(MARGIN, totalY), Extent(listWidth, WIDE_ROW_HEIGHT));
        const auto shift = static_cast<int>(extraName);
        columns_.icon = {4, 30};
        columns_.name = {40, 180u + extraName};
        columns_.number = {224 + shift, 64};
        columns_.sites = {292 + shift, 64};
        columns_.productivity = {362 + shift, 150u + extra - extraName};
        columns_.go = {518 + static_cast<int>(extra), 56};
    }
    const std::array<flat::Column, NUM_COLUMNS> headers = {
      {{0, static_cast<unsigned>(columns_.name.x) + columns_.name.width},
       columns_.number,
       columns_.sites,
       columns_.productivity}};
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
    {
        Place(ID_Header + i, DrawPoint(listX + headers[i].x, headerY), Extent(headers[i].width, headerHeight));
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetFont(IsNarrow() ? SmallFont : NormalFont);
    }
    // Schmal passen die Wörter nicht über ihre Spalten, der Tooltip nennt sie
    const auto setTitle = [this](const Column column, const char* wide, const char* narrow) {
        // "this->" ist in Lambdas nötig: Visual Studio meldet sonst C2668 (mehrdeutiger Aufruf)
        this->GetCtrl<ctrlFlatButton>(ID_Header + static_cast<unsigned>(column))->SetText(IsNarrow() ? narrow : wide);
    };
    setTitle(Column::Number, _("Built"), "#");
    setTitle(Column::Sites, _("Sites"), "+");
    setTitle(Column::Productivity, _("Productivity"), "%");
}

void iwBuildingList::UpdateRows()
{
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    CheckButton(ID_Header, NUM_COLUMNS, static_cast<unsigned>(sortColumn_));
    for(unsigned i = 0; i < NUM_COLUMNS; ++i)
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetSortArrow(i == static_cast<unsigned>(sortColumn_), sortDescending_);
    const BuildingRegister& reg = gwv_.GetViewer().GetShownPlayer().GetBuildingRegister();
    const BuildingCount count = reg.GetBuildingNums();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    rows_.clear();
    total_ = Row{BuildingType::Headquarters};
    unsigned numWorking = 0, productivitySum = 0;
    for(const BuildingType bld : guide_->GetBuildings())
    {
        Row row{bld};
        row.number = count.buildings[bld];
        row.sites = count.buildingSites[bld];
        const bool works = BuildingProperties::IsUsual(bld) && guide_->GetBuilding(bld).stepGFs > 0;
        if(works && row.number > 0)
        {
            unsigned sum = 0;
            for(const nobUsual* building : reg.GetBuildings(bld))
            {
                if(building->IsProductionStopped())
                    continue;
                ++row.numRunning;
                sum += building->GetProductivity();
            }
            row.productivity = row.numRunning > 0 ? (sum + row.numRunning / 2u) / row.numRunning : 0u;
        }
        // Die Summe zählt alle Gebäude, auch die, die Suche und Filter gerade nicht zeigen
        total_.number += row.number;
        total_.sites += row.sites;
        if(row.productivity)
        {
            numWorking += row.numRunning;
            productivitySum += *row.productivity * row.numRunning;
        }
        if(!guide_->Matches(bld, search))
            continue;
        const bool isShown = filter_ == Filter::All || (filter_ == Filter::Built && (row.number > 0 || row.sites > 0))
                             || (filter_ == Filter::Slow && row.numRunning > 0 && *row.productivity <= 50u);
        if(isShown)
            rows_.push_back(row);
    }
    if(numWorking > 0)
    {
        total_.productivity = (productivitySum + numWorking / 2u) / numWorking;
        total_.numRunning = numWorking;
    }
    const auto getValue = [this](const Row& row) -> int {
        switch(sortColumn_)
        {
            case Column::Number: return static_cast<int>(row.number);
            case Column::Sites: return static_cast<int>(row.sites);
            case Column::Productivity: return row.numRunning > 0 ? static_cast<int>(*row.productivity) : -1;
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
    const BuildingRegister& reg = gwv_.GetViewer().GetShownPlayer().GetBuildingRegister();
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
    else if(BuildingProperties::IsHouse(bld))
        addPlaces(reg.GetHouses());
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

void iwBuildingList::DrawNumbers(const Row& entry, const Rect& area) const
{
    flat::drawText(flat::getColumn(area, columns_.number), helpers::toString(entry.number),
                   entry.number > 0 ? flat::TEXT_HEAD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    flat::drawText(flat::getColumn(area, columns_.sites),
                   entry.sites > 0 ? (IsNarrow() ? "+" : "") + helpers::toString(entry.sites) : (IsNarrow() ? "" : "-"),
                   entry.sites > 0 ? flat::MANUAL : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    if(entry.productivity && entry.numRunning == 0)
    {
        flat::drawText(flat::getColumn(area, columns_.productivity), IsNarrow() ? _("off") : _("paused"),
                       flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    } else if(entry.productivity)
    {
        const unsigned value = *entry.productivity;
        flat::drawBar(flat::getColumn(area, columns_.productivity, IsNarrow() ? 2 : 3), value, 100,
                      value > 50 ? flat::GOOD : (value > 20 ? flat::WARN : flat::BAD), helpers::toString(value) + "%");
    }
}

void iwBuildingList::DrawContent()
{
    // Summe aller Gebäude (Nutzer 2026-12-27)
    const Rect area(GetContentPos(totalArea_.getOrigin()), totalArea_.getSize());
    flat::drawBox(area, flat::HEADING);
    flat::drawText(Rect(area.getOrigin() + DrawPoint(6, 0),
                        Extent(static_cast<unsigned>(columns_.name.x) + columns_.name.width - 6u, area.getSize().y)),
                   _("All buildings"), flat::TEXT_HEAD);
    DrawNumbers(total_, area);
}

void iwBuildingList::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                             const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    const bool exists = entry.number > 0 || entry.sites > 0;
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    flat::drawBuilding(gwv_.GetViewer().GetShownPlayer().nation, entry.bld, flat::getColumn(area, columns_.icon, 1),
                       !exists);
    flat::drawText(flat::getColumn(area, columns_.name), civ::getBuildingTitle(entry.bld),
                   exists ? flat::TEXT : flat::TEXT_DIM);
    DrawNumbers(entry, area);
    if(!exists)
        return;
    const bool isHovered = mousePos && flat::isInColumn(*mousePos, columns_.go);
    const Rect go = flat::getColumn(area, columns_.go, 2);
    flat::drawButton(go, IsNarrow() ? "" : _("Go to"), isHovered);
    if(IsNarrow())
        flat::drawArrow(go);
}

void iwBuildingList::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(isDrag || row >= rows_.size())
        return;
    if(flat::isInColumn(pos, columns_.go))
        GoToNext(rows_[row].bld);
    else
        iwGuide::Open(gwv_.GetViewer(), rows_[row].bld);
}

std::string iwBuildingList::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    if(row >= rows_.size())
        return "";
    if(flat::isInColumn(pos, columns_.go))
        return _("Go to this building. Click again: the next one of this type");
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

void iwBuildingList::OnShownPlayerChanged()
{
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

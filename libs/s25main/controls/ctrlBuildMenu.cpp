// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlBuildMenu.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/toString.h"
#include "ingameWindows/iwFlat.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/BuildingCount.h"
#include "gameData/BuildingConsts.h"
#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr unsigned ROW_HEIGHT = 22;
constexpr unsigned COLUMN_WIDTH = (ctrlBuildMenu::WIDTH - ctrlRowList::SCROLL_WIDTH - 2) / ctrlBuildMenu::NUM_COLUMNS;
constexpr unsigned FILTER_WIDTH = 74;
constexpr unsigned FILTER_GAP = 4;
constexpr unsigned SEARCH_WIDTH = ctrlBuildMenu::WIDTH - ctrlBuildMenu::NUM_FILTERS * (FILTER_WIDTH + FILTER_GAP);
constexpr unsigned HEADER_HEIGHT = 26;
/// Platz des Bildschirms für das übrige Fenster: Titelleiste, Reiter und Rand, dazu die Warenleiste
constexpr unsigned OTHER_HEIGHT = 150;
enum
{
    ID_Search,
    ID_List,
    ID_Filter
};
} // namespace

ctrlBuildMenu::ctrlBuildMenu(Window* parent, const unsigned id, const DrawPoint& pos, const GameWorldViewer& gwv,
                             std::vector<BuildingType> buildings, std::function<void(BuildingType)> onBuild)
    : ctrlGroup(parent, id), gwv_(gwv), guide_(getWareGuide(gwv.GetWorld())), buildings_(std::move(buildings)),
      onBuild_(std::move(onBuild))
{
    SetPos(pos);
    std::sort(buildings_.begin(), buildings_.end(), [](const BuildingType lhs, const BuildingType rhs) {
        return civ::getBuildingTitle(lhs) < civ::getBuildingTitle(rhs);
    });
    AddCtrl(std::make_unique<ctrlSearch>(this, ID_Search, DrawPoint(0, 0), Extent(SEARCH_WIDTH, 22)));
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("All"), gettext_noop("Everything that fits here")},
       {gettext_noop("Needed"), gettext_noop("Buildings that make something you have too little of")},
       {gettext_noop("Small"), gettext_noop("Small buildings")},
       {gettext_noop("Medium"), gettext_noop("Medium buildings")},
       {gettext_noop("Large"), gettext_noop("Large buildings")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
    {
        AddCtrl(std::make_unique<ctrlFlatButton>(
          this, ID_Filter + i, DrawPoint(SEARCH_WIDTH + FILTER_GAP + i * (FILTER_WIDTH + FILTER_GAP), 0),
          Extent(FILTER_WIDTH, 22), _(filters[i].first), _(filters[i].second), NormalFont));
    }
    for(const BuildingType bld : buildings_)
        scarcities_.push_back(CalcScarcity(bld));
    numRows_ = std::max(1u, (static_cast<unsigned>(buildings_.size()) + NUM_COLUMNS - 1u) / NUM_COLUMNS);
    const unsigned screenHeight = VIDEODRIVER.GetRenderSize().y;
    const unsigned maxHeight = screenHeight - std::min(screenHeight, OTHER_HEIGHT + HEADER_HEIGHT);
    const unsigned listHeight = std::min(numRows_, std::max(1u, maxHeight / ROW_HEIGHT)) * ROW_HEIGHT;
    height_ = HEADER_HEIGHT + listHeight;
    AddCtrl(std::make_unique<ctrlRowList>(this, ID_List, DrawPoint(0, HEADER_HEIGHT), Extent(WIDTH, listHeight),
                                          ROW_HEIGHT, *this))
      ->SetNumRows(numRows_);
    UpdateMatches();
}

std::vector<BuildingType> ctrlBuildMenu::GetShown() const
{
    std::vector<BuildingType> result;
    for(unsigned i = 0; i < buildings_.size(); ++i)
    {
        if(matches_[i])
            result.push_back(buildings_[i]);
    }
    return result;
}

std::optional<BuildingType> ctrlBuildMenu::GetBuildingAt(const unsigned row, const unsigned column) const
{
    const unsigned idx = column * numRows_ + row;
    if(row >= numRows_ || column >= NUM_COLUMNS || idx >= buildings_.size())
        return std::nullopt;
    return buildings_[idx];
}

std::optional<unsigned> ctrlBuildMenu::GetIndexAt(const unsigned row, const DrawPoint& pos) const
{
    if(pos.x < 0)
        return std::nullopt;
    const unsigned column = static_cast<unsigned>(pos.x) / COLUMN_WIDTH;
    if(!GetBuildingAt(row, column))
        return std::nullopt;
    return column * numRows_ + row;
}

void ctrlBuildMenu::SetFilter(const Filter filter)
{
    filter_ = filter;
    UpdateMatches();
}

void ctrlBuildMenu::SetSearch(const std::string& search)
{
    GetCtrl<ctrlSearch>(ID_Search)->SetText(search);
    UpdateMatches();
}

std::optional<unsigned> ctrlBuildMenu::CalcScarcity(const BuildingType bld) const
{
    const civ::WareDistribution& distribution = gwv_.GetPlayer().GetWareDistribution();
    std::optional<unsigned> result;
    for(const GoodType good : civ::getBuildingProducts(gwv_.GetWorld(), bld).products)
    {
        if(civ::isInDistribution(good))
            result = std::max(result.value_or(0u), distribution.GetScarcity(good));
    }
    return result;
}

void ctrlBuildMenu::UpdateMatches()
{
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    const auto passesFilter = [this](const unsigned idx) {
        const BuildingType bld = buildings_[idx];
        switch(filter_)
        {
            case Filter::All: return true;
            case Filter::Needed:
                return scarcities_[idx] && civ::getNeedLevel(*scarcities_[idx]) == civ::NeedLevel::High;
            case Filter::Small: return BUILDING_SIZE[bld] == BuildingQuality::Hut;
            case Filter::Medium: return BUILDING_SIZE[bld] == BuildingQuality::House;
            case Filter::Large:
                return BUILDING_SIZE[bld] == BuildingQuality::Castle || BUILDING_SIZE[bld] == BuildingQuality::Harbor;
        }
        return true;
    };
    matches_.clear();
    for(unsigned i = 0; i < buildings_.size(); ++i)
        matches_.push_back(passesFilter(i) && guide_->Matches(buildings_[i], search));
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        GetCtrl<ctrlFlatButton>(ID_Filter + i)->SetChecked(i == static_cast<unsigned>(filter_));
}

void ctrlBuildMenu::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
}

void ctrlBuildMenu::Msg_EditChange(const unsigned ctrl_id)
{
    if(ctrl_id == ID_Search)
        UpdateMatches();
}

void ctrlBuildMenu::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                            const std::optional<DrawPoint>& mousePos)
{
    const GamePlayer& player = gwv_.GetPlayer();
    const BuildingCount count = player.GetBuildingRegister().GetBuildingNums();
    const std::optional<unsigned> hovered = mousePos ? GetIndexAt(row, *mousePos) : std::nullopt;
    const bool isFiltered = filter_ != Filter::All || !GetCtrl<ctrlSearch>(ID_Search)->GetText().empty();
    const unsigned height = area.getSize().y;
    DrawRectangle(area, row % 2 ? flat::ROW_ALT : flat::ROW);
    for(unsigned column = 0; column < NUM_COLUMNS; ++column)
    {
        const auto building = GetBuildingAt(row, column);
        if(!building)
            continue;
        const BuildingType bld = *building;
        const unsigned idx = column * numRows_ + row;
        const bool matches = matches_[idx];
        const DrawPoint pos = area.getOrigin() + DrawPoint(static_cast<int>(column * COLUMN_WIDTH), 0);
        const Rect cell(pos, Extent(COLUMN_WIDTH - 2u, height));
        if(hovered == idx)
            DrawRectangle(cell, flat::SELECTED);
        else if(isFiltered && matches)
            DrawRectangle(cell, flat::HOVER);
        // Strich links: Wie sehr fehlt, was es herstellt?
        if(scarcities_[idx])
            DrawRectangle(Rect(pos + DrawPoint(0, 1), Extent(3, height - 2u)), flat::getNeedColor(*scarcities_[idx]));
        flat::drawBuilding(player.nation, bld, Rect(pos + DrawPoint(5, 1), Extent(28, height - 2u)), !matches);
        // Rechts, wie viele der Spieler hat. Ohne Zahl bekommt der Name den Platz
        const unsigned num = count.buildings[bld] + count.buildingSites[bld];
        const std::string number = num > 0 ? helpers::toString(num) : "";
        const Rect text(pos + DrawPoint(36, 0), Extent(COLUMN_WIDTH - 41u, height));
        const unsigned numberWidth = num > 0 ? NormalFont->getWidth(number) + 4u : 0u;
        flat::drawText(text, number, flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
        flat::drawText(Rect(text.getOrigin(), Extent(text.getSize().x - numberWidth, height)),
                       civ::getBuildingTitle(bld), matches ? flat::TEXT : flat::TEXT_DIM);
    }
}

void ctrlBuildMenu::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    const auto idx = GetIndexAt(row, pos);
    if(!isDrag && idx)
        onBuild_(buildings_[*idx]);
}

std::string ctrlBuildMenu::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    const auto idx = GetIndexAt(row, pos);
    return idx ? guide_->DescribeBuilding(buildings_[*idx]) : "";
}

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
#include "helpers/toString.h"
#include "ingameWindows/iwFlat.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/BuildingCount.h"
#include "gameData/BuildingConsts.h"
#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr unsigned ROW_HEIGHT = 38;
constexpr unsigned FILTER_WIDTH = 62;
constexpr unsigned FILTER_GAP = 4;
constexpr unsigned SEARCH_WIDTH = ctrlBuildMenu::WIDTH - ctrlBuildMenu::NUM_FILTERS * (FILTER_WIDTH + FILTER_GAP);
constexpr unsigned HEADER_HEIGHT = 28;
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
    AddCtrl(std::make_unique<ctrlRowList>(this, ID_List, DrawPoint(0, HEADER_HEIGHT),
                                          Extent(WIDTH, HEIGHT - HEADER_HEIGHT), ROW_HEIGHT, *this));
    UpdateRows();
}

void ctrlBuildMenu::SetFilter(const Filter filter)
{
    filter_ = filter;
    UpdateRows();
}

void ctrlBuildMenu::SetSearch(const std::string& search)
{
    GetCtrl<ctrlSearch>(ID_Search)->SetText(search);
    UpdateRows();
}

std::optional<unsigned> ctrlBuildMenu::GetScarcity(const BuildingType bld) const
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

void ctrlBuildMenu::UpdateRows()
{
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    shown_.clear();
    for(const BuildingType bld : buildings_)
    {
        if(!guide_->Matches(bld, search))
            continue;
        bool isShown = true;
        switch(filter_)
        {
            case Filter::All: break;
            case Filter::Needed:
            {
                const auto scarcity = GetScarcity(bld);
                isShown = scarcity && civ::getNeedLevel(*scarcity) == civ::NeedLevel::High;
                break;
            }
            case Filter::Small: isShown = BUILDING_SIZE[bld] == BuildingQuality::Hut; break;
            case Filter::Medium: isShown = BUILDING_SIZE[bld] == BuildingQuality::House; break;
            case Filter::Large:
                isShown =
                  BUILDING_SIZE[bld] == BuildingQuality::Castle || BUILDING_SIZE[bld] == BuildingQuality::Harbor;
                break;
        }
        if(isShown)
            shown_.push_back(bld);
    }
    // Was am meisten fehlt, zuerst
    if(filter_ == Filter::Needed)
    {
        std::stable_sort(shown_.begin(), shown_.end(), [this](const BuildingType lhs, const BuildingType rhs) {
            return GetScarcity(lhs) > GetScarcity(rhs);
        });
    }
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        GetCtrl<ctrlFlatButton>(ID_Filter + i)->SetChecked(i == static_cast<unsigned>(filter_));
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    list->SetNumRows(static_cast<unsigned>(shown_.size()));
    list->SetFirstRow(0);
}

void ctrlBuildMenu::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
}

void ctrlBuildMenu::Msg_EditChange(const unsigned ctrl_id)
{
    if(ctrl_id == ID_Search)
        UpdateRows();
}

void ctrlBuildMenu::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                            const std::optional<DrawPoint>& mousePos)
{
    if(row >= shown_.size())
        return;
    const BuildingType bld = shown_[row];
    const GamePlayer& player = gwv_.GetPlayer();
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    // Strich links: Wie sehr fehlt, was es herstellt?
    if(const auto scarcity = GetScarcity(bld))
        DrawRectangle(Rect(pos, Extent(3, size.y)), flat::getNeedColor(*scarcity));
    flat::drawBuilding(player.nation, bld, Rect(pos + DrawPoint(6, 1), Extent(40, size.y - 2u)));
    constexpr int textX = 52;
    constexpr unsigned numWidth = 34;
    const unsigned textWidth = size.x - static_cast<unsigned>(textX) - 6u;
    flat::drawText(Rect(pos + DrawPoint(textX, 3), Extent(textWidth - numWidth, 16)), civ::getBuildingTitle(bld),
                   flat::TEXT_HEAD);
    flat::drawText(Rect(pos + DrawPoint(textX, 20), Extent(textWidth, 14)), guide_->DescribeShort(bld), flat::TEXT);
    const BuildingCount count = player.GetBuildingRegister().GetBuildingNums();
    const unsigned num = count.buildings[bld] + count.buildingSites[bld];
    if(num > 0)
    {
        flat::drawText(Rect(pos + DrawPoint(textX, 3), Extent(textWidth, 16)), helpers::toString(num), flat::TEXT_DIM,
                       NormalFont, FontStyle::AlignH::RIGHT);
    }
}

void ctrlBuildMenu::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/, const bool isDrag)
{
    if(!isDrag && row < shown_.size())
        onBuild_(shown_[row]);
}

std::string ctrlBuildMenu::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    return row < shown_.size() ? guide_->DescribeBuilding(shown_[row]) : "";
}

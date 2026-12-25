// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlWareBar.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "civ/Content.h"
#include "civ/Identifiers.h"
#include "civ/WareDistribution.h"
#include "controls/flatStyle.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "ingameWindows/iwGuide.h"
#include "ingameWindows/iwWareBarFilter.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/ShieldConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

namespace {
constexpr unsigned FILTER_WIDTH = 130;
constexpr unsigned ARROW_WIDTH = 18;
constexpr unsigned CELL_WIDTH = 148;
constexpr unsigned UPDATE_INTERVAL = 1000;
constexpr unsigned NUM_WARE_CATEGORIES = helpers::NumEnumValues_v<civ::WareCategory>;
/// Die Filter vor den Kategorien
enum : unsigned
{
    FILTER_NEEDED,
    FILTER_SURPLUS,
    FILTER_PINNED,
    FILTER_IN_STOCK,
    FILTER_FIRST_CATEGORY
};

/// Bezeichner der angehefteten Waren
std::vector<std::string> getPinnedNames()
{
    std::vector<std::string> result;
    std::istringstream names(SETTINGS.wareBar.pinned);
    std::string name;
    while(std::getline(names, name, ','))
    {
        if(!name.empty())
            result.push_back(name);
    }
    return result;
}

/// Stück aus Hundertsteln, aufgerundet
unsigned toPieces(const civ::Amount amount)
{
    return amount <= 0 ? 0u : static_cast<unsigned>((amount + civ::AMOUNT_UNIT - 1) / civ::AMOUNT_UNIT);
}
} // namespace

ctrlWareBar::ctrlWareBar(Window* parent, const unsigned id, const DrawPoint& pos, const unsigned width,
                         const GameWorldViewer& gwv)
    : Window(parent, id, pos, Extent(width, HEIGHT)), gwv_(gwv)
{}

const std::vector<ctrlWareBar::Filter>& ctrlWareBar::GetFilters()
{
    static const std::vector<Filter> filters = []() {
        std::vector<Filter> result{
          {"needed", _("Most needed"),
           _("What is missing most, first what somebody is waiting for right now. Wares a consumer takes equally count "
             "as one, for example all logs, boards and stones as Basic Building Material")},
          {"surplus", _("Surplus"), _("Wares of which there is more than enough")},
          {"pinned", _("My selection"), _("Wares you pinned on their page in the window Wares and buildings")},
          {"stock", _("Most in stock"), _("Everything you have, the biggest stock first")}};
        const std::array<const char*, NUM_WARE_CATEGORIES> keys = {"building", "food",    "raw",   "processed", "tools",
                                                                   "military", "animals", "seeds", "knowledge"};
        for(unsigned i = 0; i < NUM_WARE_CATEGORIES; ++i)
            result.push_back({keys[i], _(civ::getCategoryTitle(static_cast<civ::WareCategory>(i))), ""});
        return result;
    }();
    return filters;
}

unsigned ctrlWareBar::GetFilter()
{
    const auto& filters = GetFilters();
    const auto it =
      helpers::find_if(filters, [](const Filter& filter) { return filter.key == SETTINGS.wareBar.filter; });
    return it == filters.end() ? FILTER_NEEDED : static_cast<unsigned>(it - filters.begin());
}

void ctrlWareBar::SetFilter(const unsigned filter)
{
    if(filter < GetFilters().size())
        SETTINGS.wareBar.filter = GetFilters()[filter].key;
}

bool ctrlWareBar::IsPinned(const GoodType good)
{
    return helpers::contains(getPinnedNames(), civ::getIdentifier(good));
}

void ctrlWareBar::TogglePinned(const GoodType good)
{
    std::vector<std::string> names = getPinnedNames();
    const std::string name = civ::getIdentifier(good);
    if(helpers::contains(names, name))
        helpers::erase(names, name);
    else
        names.push_back(name);
    SETTINGS.wareBar.pinned.clear();
    for(const std::string& cur : names)
        SETTINGS.wareBar.pinned += (SETTINGS.wareBar.pinned.empty() ? "" : ",") + cur;
}

void ctrlWareBar::Update()
{
    if(!guide_)
        guide_ = getWareGuide(gwv_.GetWorld());
    const GamePlayer& player = gwv_.GetPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const unsigned filter = GetFilter();
    if(filter != lastFilter_)
        first_ = 0;
    lastFilter_ = filter;
    cells_.clear();

    const auto addWare = [&](const GoodType good) {
        Cell cell;
        cell.wares = {good};
        cell.title = civ::getWareTitle(good);
        cell.stock = player.GetInventory()[good];
        cell.missing = toPieces(-distribution.GetNumber(good));
        cell.scarcity = distribution.GetScarcity(good);
        cell.tooltip = cell.title + "\n" + _("In stock:") + " " + helpers::toString(cell.stock) + "\n" + _("Needed:")
                       + " " + civ::formatScarcity(cell.scarcity);
        if(cell.missing > 0)
            cell.tooltip += "\n" + std::string(_("Missing right now:")) + " " + helpers::toString(cell.missing);
        cells_.push_back(std::move(cell));
    };

    if(filter == FILTER_NEEDED)
    {
        for(const civ::WareNeed& need : guide_->FindNeeds(player))
        {
            Cell cell;
            cell.wares = need.wares;
            cell.title = need.title;
            for(const GoodType good : need.wares)
                cell.stock += player.GetInventory()[good];
            cell.missing = toPieces(std::max(need.demand - need.supply, need.waiting));
            cell.scarcity = need.scarcity;
            cell.tooltip = need.title + "\n" + _("In stock:") + " " + helpers::toString(cell.stock) + "\n"
                           + _("Needed in the next 10 minutes:") + " " + helpers::toString(toPieces(need.demand)) + "\n"
                           + _("Available in this time:") + " " + helpers::toString(need.supply / civ::AMOUNT_UNIT);
            if(need.waiting > 0)
                cell.tooltip +=
                  "\n" + std::string(_("Somebody is waiting for:")) + " " + helpers::toString(toPieces(need.waiting));
            if(need.wares.size() > 1u)
            {
                constexpr unsigned MAX_NAMES = 8;
                std::string names;
                for(unsigned i = 0; i < need.wares.size() && i < MAX_NAMES; ++i)
                    names += (i ? ", " : "") + civ::getWareTitle(need.wares[i]);
                cell.tooltip +=
                  "\n" + std::string(_("Any of:")) + " " + names + (need.wares.size() > MAX_NAMES ? ", ..." : "");
            }
            cells_.push_back(std::move(cell));
        }
    } else if(filter == FILTER_PINNED)
    {
        for(const std::string& name : getPinnedNames())
        {
            if(const auto good = civ::getActiveContent().FindGood(name))
                addWare(*good);
        }
    } else
    {
        std::vector<GoodType> wares;
        for(const GoodType good : guide_->GetWares())
        {
            const unsigned stock = player.GetInventory()[good];
            const bool isShown =
              filter == FILTER_IN_STOCK ?
                stock > 0 :
                (filter == FILTER_SURPLUS ?
                   stock > 0 && distribution.GetState(good) == civ::WareDistState::Surplus :
                   guide_->IsIn(good, static_cast<civ::WareCategory>(filter - FILTER_FIRST_CATEGORY)));
            if(isShown)
                wares.push_back(good);
        }
        // Eine Kategorie: zuerst, was da ist oder fehlt. Der Rest dahinter, damit er die Leiste nicht füllt
        const auto getRank = [&](const GoodType good) {
            return player.GetInventory()[good] > 0 || distribution.GetNumber(good) < 0 ? 0 : 1;
        };
        std::stable_sort(wares.begin(), wares.end(), [&](const GoodType lhs, const GoodType rhs) {
            if(filter < FILTER_FIRST_CATEGORY)
                return player.GetInventory()[lhs] > player.GetInventory()[rhs];
            return getRank(lhs) < getRank(rhs);
        });
        for(const GoodType good : wares)
            addWare(good);
    }
    const unsigned numVisible = GetNumVisibleCells();
    first_ =
      std::min<unsigned>(first_, cells_.size() > numVisible ? static_cast<unsigned>(cells_.size()) - numVisible : 0u);
    lastUpdate_ = VIDEODRIVER.GetTickCount();
}

Rect ctrlWareBar::GetFilterRect() const
{
    return Rect(GetDrawPos() + DrawPoint(4, 5), Extent(FILTER_WIDTH, HEIGHT - 10u));
}

Rect ctrlWareBar::GetArrowRect(const bool right) const
{
    const int x = right ? static_cast<int>(GetSize().x - ARROW_WIDTH) - 4 : static_cast<int>(FILTER_WIDTH) + 8;
    return Rect(GetDrawPos() + DrawPoint(x, 5), Extent(ARROW_WIDTH, HEIGHT - 10u));
}

unsigned ctrlWareBar::GetNumVisibleCells() const
{
    const int left = static_cast<int>(FILTER_WIDTH + ARROW_WIDTH) + 12;
    const int width = static_cast<int>(GetSize().x - ARROW_WIDTH) - 8 - left;
    return width > 0 ? static_cast<unsigned>(width) / CELL_WIDTH : 0u;
}

Rect ctrlWareBar::GetCellRect(const unsigned visibleIdx) const
{
    return Rect(GetDrawPos()
                  + DrawPoint(static_cast<int>(FILTER_WIDTH + ARROW_WIDTH + 12u + visibleIdx * CELL_WIDTH), 2),
                Extent(CELL_WIDTH - 2u, HEIGHT - 4u));
}

std::optional<unsigned> ctrlWareBar::GetCellAt(const Position& pos) const
{
    for(unsigned i = 0; i < GetNumVisibleCells() && first_ + i < cells_.size(); ++i)
    {
        if(IsPointInRect(pos, GetCellRect(i)))
            return first_ + i;
    }
    return std::nullopt;
}

void ctrlWareBar::Scroll(const int cells)
{
    const int maxFirst = std::max(0, static_cast<int>(cells_.size()) - static_cast<int>(GetNumVisibleCells()));
    first_ = static_cast<unsigned>(std::clamp(static_cast<int>(first_) + cells, 0, maxFirst));
}

bool ctrlWareBar::Msg_LeftDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    if(IsPointInRect(mc.pos, GetFilterRect()))
        WINDOWMANAGER.ToggleWindow(
          std::make_unique<iwWareBarFilter>(DrawPoint(GetFilterRect().left, GetDrawRect().bottom)));
    else if(IsPointInRect(mc.pos, GetArrowRect(false)))
        Scroll(-static_cast<int>(GetNumVisibleCells()));
    else if(IsPointInRect(mc.pos, GetArrowRect(true)))
        Scroll(static_cast<int>(GetNumVisibleCells()));
    else if(const auto idx = GetCellAt(mc.pos))
    {
        // Von einer Warengruppe die Ware, von der am meisten da ist, sonst eine, die der Spieler bekommen kann
        const std::vector<GoodType>& wares = cells_[*idx].wares;
        const Inventory& inventory = gwv_.GetPlayer().GetInventory();
        const civ::WareValues& worths = gwv_.GetPlayer().GetWareDistribution().GetWorths();
        const auto best = std::max_element(wares.begin(), wares.end(), [&](const GoodType lhs, const GoodType rhs) {
            return std::make_pair(inventory[lhs], worths.IsObtainable(lhs))
                   < std::make_pair(inventory[rhs], worths.IsObtainable(rhs));
        });
        if(best != wares.end())
            iwGuide::Open(gwv_, *best);
    }
    return true;
}

bool ctrlWareBar::Msg_LeftUp(const MouseCoords& mc)
{
    return IsPointInRect(mc.pos, GetDrawRect());
}

bool ctrlWareBar::Msg_WheelUp(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    Scroll(-2);
    return true;
}

bool ctrlWareBar::Msg_WheelDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    Scroll(2);
    return true;
}

void ctrlWareBar::Draw_()
{
    if(!lastUpdate_ || VIDEODRIVER.GetTickCount() - *lastUpdate_ >= UPDATE_INTERVAL || GetFilter() != lastFilter_)
        Update();

    DrawRectangle(GetDrawRect(), flat::PANEL);
    DrawRectangle(Rect(GetDrawPos() + DrawPoint(0, HEIGHT - 1), Extent(GetSize().x, 1)), COLOR_BLACK);

    // Der Mauszeiger zählt nur, wenn kein Fenster darüber liegt. Die Leiste fragt ihn selbst ab: Ist ein Fenster offen,
    // bekommt der Hintergrund keine Mausbewegungen
    const Position mousePos = VIDEODRIVER.GetMousePos();
    const bool isMouseHere =
      IsPointInRect(mousePos, GetDrawRect()) && WINDOWMANAGER.FindWindowAtPos(mousePos) == nullptr;
    const auto isHovered = [&](const Rect& area) { return isMouseHere && IsPointInRect(mousePos, area); };

    const Rect filterRect = GetFilterRect();
    const Filter& filter = GetFilters()[GetFilter()];
    flat::drawBox(filterRect, isHovered(filterRect) ? flat::HOVER : flat::HEADING);
    flat::drawText(Rect(filterRect.getOrigin() + DrawPoint(6, 0), Extent(FILTER_WIDTH - 24u, filterRect.getSize().y)),
                   filter.title, flat::TEXT_HEAD);
    // Kleines Dreieck nach unten: Hier klappt eine Auswahl auf
    for(int i = 0; i < 4; ++i)
    {
        const DrawPoint pos(filterRect.right - 16 + i,
                            filterRect.top + static_cast<int>(filterRect.getSize().y) / 2 - 2 + i);
        DrawRectangle(Rect(pos, Extent(static_cast<unsigned>(8 - 2 * i), 1)), flat::TEXT_HEAD);
    }

    const unsigned numVisible = GetNumVisibleCells();
    if(cells_.size() > numVisible)
    {
        flat::drawButton(GetArrowRect(false), "<", isHovered(GetArrowRect(false)),
                         first_ > 0 ? flat::TEXT : flat::TEXT_DIM);
        flat::drawButton(GetArrowRect(true), ">", isHovered(GetArrowRect(true)),
                         first_ + numVisible < cells_.size() ? flat::TEXT : flat::TEXT_DIM);
    }
    if(cells_.empty())
    {
        const std::string text =
          GetFilter() == FILTER_NEEDED ?
            _("Nothing is missing") :
            GetFilter() == FILTER_PINNED ? _("Click a ware, then \"Pin to bar\" on its page") : _("No wares");
        flat::drawText(Rect(GetCellRect(0).getOrigin(), Extent(400, HEIGHT - 4u)), text, flat::TEXT_DIM);
    }

    std::string tooltip;
    const Nation nation = gwv_.GetPlayer().nation;
    for(unsigned i = 0; i < numVisible && first_ + i < cells_.size(); ++i)
    {
        const Cell& cell = cells_[first_ + i];
        const Rect area = GetCellRect(i);
        const DrawPoint pos = area.getOrigin();
        if(isHovered(area))
        {
            DrawRectangle(area, flat::HOVER);
            tooltip = cell.tooltip;
        }
        flat::drawWare(convertShieldToNation(cell.wares.front(), nation), Rect(pos + DrawPoint(2, 2), Extent(26, 26)));
        const unsigned textWidth = area.getSize().x - 34u;
        flat::drawText(Rect(pos + DrawPoint(32, 1), Extent(textWidth, 14)), cell.title, flat::TEXT);
        const std::string stock = helpers::toString(cell.stock);
        flat::drawText(Rect(pos + DrawPoint(32, 16), Extent(textWidth, 14)), stock,
                       cell.stock > 0 ? flat::TEXT_HEAD : flat::TEXT_DIM);
        if(cell.missing > 0)
        {
            flat::drawText(Rect(pos + DrawPoint(32, 16), Extent(textWidth, 14)), "-" + helpers::toString(cell.missing),
                           flat::BAD, NormalFont, FontStyle::AlignH::RIGHT);
        }
        DrawRectangle(
          Rect(pos + DrawPoint(2, static_cast<int>(area.getSize().y) - 4), Extent(area.getSize().x - 4u, 3)),
          flat::getNeedColor(cell.scarcity));
    }
    if(isHovered(filterRect))
        tooltip = _("Choose what the bar shows. W: show or hide the bar");
    if(!tooltip.empty())
        ShowTooltip(tooltip);
    else
        HideTooltip();
}

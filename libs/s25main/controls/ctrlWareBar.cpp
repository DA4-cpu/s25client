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
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/ShieldConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

namespace {
constexpr unsigned FILTER_WIDTH = 126;
constexpr unsigned SORT_WIDTH = 104;
constexpr unsigned REVERSE_WIDTH = 20;
constexpr unsigned GROUP_WIDTH = 40;
constexpr unsigned ARROW_WIDTH = 18;
/// Linker Rand der Zellen, davor stehen Filter, Sortierung, „Tags“ und der Pfeil zurück
constexpr unsigned CELLS_X = 4 + FILTER_WIDTH + 4 + SORT_WIDTH + 4 + GROUP_WIDTH + 4 + ARROW_WIDTH + 4;
/// Breite der Zellen in den drei Größen, mindestens
constexpr unsigned LARGE_CELL_WIDTH = 148;
constexpr unsigned SMALL_CELL_WIDTH = 116;
constexpr unsigned TINY_CELL_WIDTH = 50;
constexpr unsigned UPDATE_INTERVAL = 1000;
constexpr unsigned NUM_WARE_CATEGORIES = helpers::NumEnumValues_v<civ::WareCategory>;
/// Die Filter vor den Kategorien
enum : unsigned
{
    FILTER_NEEDED,
    FILTER_SURPLUS,
    FILTER_PINNED,
    FILTER_IN_STOCK,
    FILTER_ALL,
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
          {"stock", _("Most in stock"), _("Everything you have, the biggest stock first")},
          {"all", _("All wares"), _("Every ware of the game, first those you have or that are missing")}};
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

const std::vector<ctrlWareBar::Filter>& ctrlWareBar::GetSortings()
{
    static const std::vector<Filter> sortings = {
      {"auto", _("Automatic"), _("The order of the filter, for example what is missing most first")},
      {"name", _("Name"), _("Sort by name")},
      {"stock", _("Stock"), _("Sort by how many you have")},
      {"free", _("Free"), _("Sort by what is left after all requests. Negative: so many are missing right now")},
      {"worth", _("Worth"), _("Sort by what one piece is worth now")},
      {"need", _("Needed"), _("Sort by how much is needed compared to what is available in the next 10 minutes")}};
    return sortings;
}

ctrlWareBar::Sorting ctrlWareBar::GetSorting()
{
    const auto& sortings = GetSortings();
    const auto it = helpers::find_if(sortings, [](const Filter& cur) { return cur.key == SETTINGS.wareBar.sort; });
    return it == sortings.end() ? Sorting::Auto : static_cast<Sorting>(it - sortings.begin());
}

bool ctrlWareBar::IsSortDescending()
{
    return SETTINGS.wareBar.sortDescending;
}

void ctrlWareBar::SortBy(const Sorting sorting)
{
    if(sorting == GetSorting())
    {
        ReverseSorting();
        return;
    }
    SETTINGS.wareBar.sort = GetSortings()[static_cast<unsigned>(sorting)].key;
    SETTINGS.wareBar.sortDescending =
      sorting == Sorting::Stock || sorting == Sorting::Worth || sorting == Sorting::Need;
}

void ctrlWareBar::ReverseSorting()
{
    SETTINGS.wareBar.sortDescending = !SETTINGS.wareBar.sortDescending;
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
        cell.free = distribution.GetNumber(good);
        cell.worth = distribution.GetWorths().GetWorth(good);
        cell.tooltip = cell.title + "\n" + _("In stock:") + " " + helpers::toString(cell.stock) + "\n" + _("Needed:")
                       + " " + civ::formatScarcity(cell.scarcity);
        if(cell.missing > 0)
            cell.tooltip += "\n" + std::string(_("Missing right now:")) + " " + helpers::toString(cell.missing);
        cells_.push_back(std::move(cell));
    };

    const auto addGroup = [&](const unsigned idx) {
        const civ::WareGroup& group = guide_->GetGroups()[idx];
        const civ::WareGroupValues values = guide_->CalcGroupValues(player, idx);
        Cell cell;
        cell.wares = group.wares;
        // Das Symbol der Zelle ist die erste
        std::rotate(cell.wares.begin(), std::find(cell.wares.begin(), cell.wares.end(), values.mostStocked),
                    cell.wares.end());
        cell.title = group.title;
        cell.stock = values.stock;
        cell.missing = toPieces(-values.free);
        cell.scarcity = values.scarcity;
        cell.free = values.free;
        cell.worth = values.worth;
        cell.tooltip = cell.title + "\n" + _("In stock:") + " " + helpers::toString(cell.stock) + "\n" + _("Needed:")
                       + " " + civ::formatScarcity(cell.scarcity);
        if(cell.missing > 0)
            cell.tooltip += "\n" + std::string(_("Missing right now:")) + " " + helpers::toString(cell.missing);
        cell.tooltip += "\n\n" + guide_->DescribeGroup(player, idx);
        cells_.push_back(std::move(cell));
    };
    // Eingeschaltet: zuerst die Gruppen dieser Waren, dann die ohne Gruppe
    const auto addWares = [&](const std::vector<GoodType>& wares) {
        const bool isGrouped = SETTINGS.groupWares.wareBar;
        if(isGrouped)
        {
            const std::size_t first = cells_.size();
            for(const unsigned group : guide_->FindGroupsOf(wares))
                addGroup(group);
            // Wie ohne Gruppen: das Meiste zuerst
            std::stable_sort(cells_.begin() + first, cells_.end(),
                             [](const Cell& lhs, const Cell& rhs) { return lhs.stock > rhs.stock; });
        }
        for(const GoodType good : wares)
        {
            if(!isGrouped || !guide_->IsInGroup(good))
                addWare(good);
        }
    };

    if(filter == FILTER_NEEDED)
    {
        for(const civ::WareNeed& need : guide_->FindNeeds(player))
        {
            Cell cell;
            cell.wares = need.wares;
            cell.title = need.title;
            for(const GoodType good : need.wares)
            {
                cell.stock += player.GetInventory()[good];
                cell.free += distribution.GetNumber(good);
                cell.worth = std::max<int64_t>(cell.worth, distribution.GetWorths().GetWorth(good));
            }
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
        std::vector<GoodType> wares;
        for(const std::string& name : getPinnedNames())
        {
            if(const auto good = civ::getActiveContent().FindGood(name))
                wares.push_back(*good);
        }
        addWares(wares);
    } else
    {
        std::vector<GoodType> wares;
        for(const GoodType good : guide_->GetWares())
        {
            const unsigned stock = player.GetInventory()[good];
            const bool isShown =
              filter == FILTER_IN_STOCK || filter == FILTER_ALL ?
                stock > 0 || filter == FILTER_ALL :
                (filter == FILTER_SURPLUS ?
                   stock > 0 && distribution.GetState(good) == civ::WareDistState::Surplus :
                   guide_->IsIn(good, static_cast<civ::WareCategory>(filter - FILTER_FIRST_CATEGORY)));
            if(isShown)
                wares.push_back(good);
        }
        // Eine Kategorie oder alle: zuerst, was da ist oder fehlt. Der Rest dahinter, damit er die Leiste nicht füllt
        const auto getRank = [&](const GoodType good) {
            return player.GetInventory()[good] > 0 || distribution.GetNumber(good) < 0 ? 0 : 1;
        };
        std::stable_sort(wares.begin(), wares.end(), [&](const GoodType lhs, const GoodType rhs) {
            if(filter < FILTER_ALL)
                return player.GetInventory()[lhs] > player.GetInventory()[rhs];
            return getRank(lhs) < getRank(rhs);
        });
        addWares(wares);
    }
    wasGrouped_ = SETTINGS.groupWares.wareBar;
    SortCells();
    lastSorting_ = SETTINGS.wareBar.sort + (SETTINGS.wareBar.sortDescending ? "-" : "+");
    ChooseCellSize();
    const unsigned numVisible = GetNumVisibleCells();
    first_ =
      std::min<unsigned>(first_, cells_.size() > numVisible ? static_cast<unsigned>(cells_.size()) - numVisible : 0u);
    lastUpdate_ = VIDEODRIVER.GetTickCount();
}

void ctrlWareBar::SortCells()
{
    const Sorting sorting = GetSorting();
    const bool isDescending = IsSortDescending();
    if(sorting == Sorting::Auto)
    {
        if(isDescending)
            std::reverse(cells_.begin(), cells_.end());
        return;
    }
    if(sorting == Sorting::Name)
    {
        std::stable_sort(cells_.begin(), cells_.end(), [isDescending](const Cell& lhs, const Cell& rhs) {
            return isDescending ? lhs.title > rhs.title : lhs.title < rhs.title;
        });
        return;
    }
    const auto getValue = [sorting](const Cell& cell) -> int64_t {
        switch(sorting)
        {
            case Sorting::Stock: return cell.stock;
            case Sorting::Free: return cell.free;
            case Sorting::Worth: return cell.worth;
            default: return cell.scarcity;
        }
    };
    std::stable_sort(cells_.begin(), cells_.end(), [&](const Cell& lhs, const Cell& rhs) {
        return isDescending ? getValue(lhs) > getValue(rhs) : getValue(lhs) < getValue(rhs);
    });
}

Rect ctrlWareBar::GetFilterRect() const
{
    return Rect(GetDrawPos() + DrawPoint(4, 5), Extent(FILTER_WIDTH, HEIGHT - 10u));
}

Rect ctrlWareBar::GetSortRect() const
{
    return Rect(GetDrawPos() + DrawPoint(8 + static_cast<int>(FILTER_WIDTH), 5), Extent(SORT_WIDTH, HEIGHT - 10u));
}

Rect ctrlWareBar::GetReverseRect() const
{
    const Rect sort = GetSortRect();
    return Rect(DrawPoint(sort.right - static_cast<int>(REVERSE_WIDTH), sort.top),
                Extent(REVERSE_WIDTH, sort.getSize().y));
}

Rect ctrlWareBar::GetGroupRect() const
{
    return Rect(DrawPoint(GetSortRect().right + 4, GetSortRect().top), Extent(GROUP_WIDTH, GetSortRect().getSize().y));
}

Rect ctrlWareBar::GetArrowRect(const bool right) const
{
    const int x = static_cast<int>(right ? GetSize().x - 4u : CELLS_X - 4u) - static_cast<int>(ARROW_WIDTH);
    return Rect(GetDrawPos() + DrawPoint(x, 5), Extent(ARROW_WIDTH, HEIGHT - 10u));
}

unsigned ctrlWareBar::GetCellsWidth() const
{
    constexpr unsigned others = CELLS_X + ARROW_WIDTH + 8u;
    return GetSize().x > others ? GetSize().x - others : 0u;
}

void ctrlWareBar::ChooseCellSize()
{
    const unsigned width = std::max(1u, GetCellsWidth());
    const auto numCells = static_cast<unsigned>(cells_.size());
    const unsigned numColumns = std::max(1u, (numCells + 1u) / 2u);
    if(numCells <= width / LARGE_CELL_WIDTH)
    {
        cellSize_ = CellSize::Large;
        cellWidth_ = LARGE_CELL_WIDTH;
    } else if(numColumns <= width / SMALL_CELL_WIDTH)
    {
        cellSize_ = CellSize::Small;
        cellWidth_ = std::min(LARGE_CELL_WIDTH, width / numColumns);
    } else
    {
        cellSize_ = CellSize::Tiny;
        cellWidth_ = std::clamp(width / numColumns, TINY_CELL_WIDTH, SMALL_CELL_WIDTH);
    }
}

unsigned ctrlWareBar::GetNumVisibleCells() const
{
    return GetCellsWidth() / cellWidth_ * GetNumRows();
}

Rect ctrlWareBar::GetCellRect(const unsigned visibleIdx) const
{
    // In zwei Reihen erst nach unten, dann nach rechts: So laufen die sortierten Waren von links nach rechts
    const unsigned numRows = GetNumRows();
    const unsigned height = (HEIGHT - 4u) / numRows;
    const DrawPoint pos(static_cast<int>(CELLS_X + visibleIdx / numRows * cellWidth_),
                        static_cast<int>(2u + visibleIdx % numRows * height));
    return Rect(GetDrawPos() + pos, Extent(cellWidth_ - 2u, height));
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
    // In zwei Reihen immer um ganze Spalten
    const auto numRows = static_cast<int>(GetNumRows());
    const int hidden = std::max(0, static_cast<int>(cells_.size()) - static_cast<int>(GetNumVisibleCells()));
    const int maxFirst = (hidden + numRows - 1) / numRows * numRows;
    first_ = static_cast<unsigned>(std::clamp((static_cast<int>(first_) + cells) / numRows * numRows, 0, maxFirst));
}

bool ctrlWareBar::Msg_LeftDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    if(IsPointInRect(mc.pos, GetFilterRect()))
        iwWareBarFilter::Toggle(iwWareBarFilter::Kind::Filter, DrawPoint(GetFilterRect().left, GetDrawRect().bottom));
    else if(IsPointInRect(mc.pos, GetReverseRect()))
        ReverseSorting();
    else if(IsPointInRect(mc.pos, GetSortRect()))
        iwWareBarFilter::Toggle(iwWareBarFilter::Kind::Sorting, DrawPoint(GetSortRect().left, GetDrawRect().bottom));
    else if(IsPointInRect(mc.pos, GetGroupRect()))
        SETTINGS.groupWares.wareBar = !SETTINGS.groupWares.wareBar;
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
    Scroll(-2 * static_cast<int>(GetNumRows()));
    return true;
}

bool ctrlWareBar::Msg_WheelDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    Scroll(2 * static_cast<int>(GetNumRows()));
    return true;
}

void ctrlWareBar::Draw_()
{
    if(!lastUpdate_ || VIDEODRIVER.GetTickCount() - *lastUpdate_ >= UPDATE_INTERVAL || GetFilter() != lastFilter_
       || SETTINGS.groupWares.wareBar != wasGrouped_
       || SETTINGS.wareBar.sort + (SETTINGS.wareBar.sortDescending ? "-" : "+") != lastSorting_)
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
    flat::drawTriangle(DrawPoint(filterRect.right - 12, filterRect.top + static_cast<int>(filterRect.getSize().y) / 2),
                       true);

    const Rect sortRect = GetSortRect();
    const Rect reverseRect = GetReverseRect();
    const Filter& sorting = GetSortings()[static_cast<unsigned>(GetSorting())];
    const bool isReverseHovered = isHovered(reverseRect);
    flat::drawBox(sortRect, isHovered(sortRect) && !isReverseHovered ? flat::HOVER : flat::HEADING);
    flat::drawText(
      Rect(sortRect.getOrigin() + DrawPoint(6, 0), Extent(SORT_WIDTH - REVERSE_WIDTH - 8u, sortRect.getSize().y)),
      sorting.title, flat::TEXT);
    flat::drawBox(reverseRect, isReverseHovered ? flat::SELECTED : flat::HEADING);
    flat::drawTriangle(reverseRect.getOrigin() + DrawPoint(reverseRect.getSize()) / 2, IsSortDescending());

    const Rect groupRect = GetGroupRect();
    const bool isGrouped = SETTINGS.groupWares.wareBar;
    flat::drawBox(groupRect, isHovered(groupRect) ? flat::HOVER : (isGrouped ? flat::SELECTED : flat::HEADING));
    flat::drawText(groupRect, _("Tags"), isGrouped ? flat::TEXT_HEAD : flat::TEXT, NormalFont,
                   FontStyle::AlignH::CENTER);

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
    for(unsigned i = 0; i < numVisible && first_ + i < cells_.size(); ++i)
    {
        const Cell& cell = cells_[first_ + i];
        const Rect area = GetCellRect(i);
        if(isHovered(area))
        {
            DrawRectangle(area, flat::HOVER);
            tooltip = cell.tooltip;
        }
        DrawCell(cell, area);
    }
    if(isHovered(filterRect))
        tooltip = _("Choose what the bar shows. W: show or hide the bar");
    else if(isReverseHovered)
        tooltip = _("Reverse the order");
    else if(isHovered(sortRect))
        tooltip = _("Choose the order of the wares");
    else if(isHovered(groupRect))
        tooltip = _("Group by tag: wares that replace each other are shown as one, for example Fibers");
    if(!tooltip.empty())
        ShowTooltip(tooltip);
    else
        HideTooltip();
}

void ctrlWareBar::DrawCell(const Cell& cell, const Rect& area) const
{
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    const GoodType good = convertShieldToNation(cell.wares.front(), gwv_.GetPlayer().nation);
    const std::string stock = helpers::toString(cell.stock);
    const std::string missing = cell.missing > 0 ? "-" + helpers::toString(cell.missing) : "";
    const unsigned stockColor = cell.stock > 0 ? flat::TEXT_HEAD : flat::TEXT_DIM;
    const unsigned needColor = flat::getNeedColor(cell.scarcity);
    if(cellSize_ == CellSize::Large)
    {
        flat::drawWare(good, Rect(pos + DrawPoint(2, 2), Extent(26, 26)));
        const unsigned textWidth = size.x - 34u;
        flat::drawText(Rect(pos + DrawPoint(32, 1), Extent(textWidth, 14)), cell.title, flat::TEXT);
        const Rect numbers(pos + DrawPoint(32, 16), Extent(textWidth, 14));
        flat::drawText(numbers, stock, stockColor);
        flat::drawText(numbers, missing, flat::BAD, NormalFont, FontStyle::AlignH::RIGHT);
        DrawRectangle(Rect(pos + DrawPoint(2, static_cast<int>(size.y) - 4), Extent(size.x - 4u, 3)), needColor);
        return;
    }
    // Zwei Reihen: Strich links statt unten
    DrawRectangle(Rect(pos + DrawPoint(0, 2), Extent(2, size.y - 4u)), needColor);
    flat::drawWare(good, Rect(pos + DrawPoint(4, 0), Extent(18, size.y)));
    const Rect text(pos + DrawPoint(25, 0), Extent(size.x - 27u, size.y));
    if(cellSize_ == CellSize::Tiny)
    {
        // Nur die Zahl. Rot: Davon fehlt etwas, wie viel, steht im Tooltip
        flat::drawText(text, stock, missing.empty() ? stockColor : flat::BAD, NormalFont);
        return;
    }
    // Rechts die Zahlen, der Name bekommt den Rest
    unsigned right = text.getSize().x;
    const auto drawNumber = [&](const std::string& number, const unsigned color) {
        if(number.empty())
            return;
        flat::drawText(Rect(text.getOrigin(), Extent(right, size.y)), number, color, NormalFont,
                       FontStyle::AlignH::RIGHT);
        right -= std::min<unsigned>(right, NormalFont->getWidth(number) + 4u);
    };
    drawNumber(missing, flat::BAD);
    drawNumber(stock, stockColor);
    flat::drawText(Rect(text.getOrigin(), Extent(right, size.y)), cell.title, flat::TEXT, SmallFont);
}

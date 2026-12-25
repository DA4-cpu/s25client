// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwStock.h"
#include "AddonHelperFunctions.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "civ/Content.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "world/GameWorld.h"
#include "world/GameWorldViewer.h"
#include "gameData/JobConsts.h"
#include "gameData/ShieldConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <utility>

namespace {
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned SIDE_WIDTH = 190;
constexpr unsigned WIDE_COLUMNS = 3;
constexpr unsigned WIDE_COLUMN_WIDTH = 190;
constexpr unsigned LIST_WIDTH = WIDE_COLUMNS * WIDE_COLUMN_WIDTH + 12;
constexpr unsigned WIDE_ROW_HEIGHT = 22;
constexpr unsigned WIDE_LIST_Y = MARGIN + 28;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 206;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned NUM_WARE_CATEGORIES = helpers::NumEnumValues_v<civ::WareCategory>;
/// Alle, die Kategorien, die Leute
constexpr unsigned NUM_CATEGORIES = NUM_WARE_CATEGORIES + 2;
constexpr unsigned PEOPLE = NUM_CATEGORIES - 1;
constexpr unsigned UPDATE_INTERVAL = 500;

enum
{
    ID_Search = 1,
    ID_HideEmpty,
    ID_SortByNumber,
    ID_List,
    ID_Player,
    ID_Category
};
} // namespace

iwStock::iwStock(const GameWorldViewer& gwv)
    : iwFlat(CGI_INVENTORY, FlatWidths{SIDE_WIDTH + LIST_WIDTH + 3u * MARGIN, NARROW_WIDTH}, _("Stock")), gwv_(gwv),
      guide_(getWareGuide(gwv.GetWorld()))
{
    AddSearch(ID_Search, DrawPoint(0, 0), 230);
    AddFlatButton(ID_HideEmpty, DrawPoint(0, 0), Extent(150, 22), _("Hide empty"),
                  _("Hide wares you have none of. A search always shows them"));
    AddFlatButton(ID_SortByNumber, DrawPoint(0, 0), Extent(150, 22), _("Most first"),
                  _("Sort by number instead of name"));

    std::vector<std::string> categories{_("All wares")};
    for(const auto category : helpers::enumRange<civ::WareCategory>())
        categories.push_back(_(civ::getCategoryTitle(category)));
    categories.push_back(_("People"));
    AddButtonColumn(ID_Category, DrawPoint(0, 0), SIDE_WIDTH, categories);
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), SIDE_WIDTH, gwv);
    StartLayout();
}

unsigned iwStock::GetNumColumns() const
{
    return IsNarrow() ? 1u : WIDE_COLUMNS;
}

unsigned iwStock::GetColumnWidth() const
{
    return IsNarrow() ? GetCtrl<ctrlRowList>(ID_List)->GetRowWidth() : WIDE_COLUMN_WIDTH;
}

unsigned iwStock::GetWideHeight() const
{
    // Je Kategorie eine Überschrift und die Waren zu dritt
    std::array<unsigned, NUM_WARE_CATEGORIES> numbers{};
    for(const GoodType good : guide_->GetWares())
    {
        if(!hideEmpty_ || GetNumber(good) > 0)
            ++numbers[static_cast<unsigned>(guide_->GetCategory(good))];
    }
    unsigned numRows = 0;
    for(const unsigned number : numbers)
        numRows += number > 0 ? 1u + (number + WIDE_COLUMNS - 1u) / WIDE_COLUMNS : 0u;
    // Zwei Zeilen mehr für Waren, die dazukommen
    return WIDE_LIST_Y + (numRows + 2u) * WIDE_ROW_HEIGHT + MARGIN;
}

void iwStock::Layout(const Extent& size)
{
    std::vector<std::string> tooltips{_("All wares")};
    for(const auto category : helpers::enumRange<civ::WareCategory>())
        tooltips.push_back(_(civ::getCategoryTitle(category)));
    tooltips.push_back(_("People"));
    auto* list = GetCtrl<ctrlRowList>(ID_List);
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
        PlaceRow(ID_HideEmpty, 2, DrawPoint(x, y), width, 18);
        y += 20;
        // Elf Bilder passen nicht nebeneinander, deshalb zwei Reihen
        constexpr unsigned firstRow = (NUM_CATEGORIES + 1u) / 2u;
        PlaceCategories(ID_Category, firstRow, DrawPoint(x, y), width, tooltips);
        y += 24;
        PlaceCategories(ID_Category + firstRow, NUM_CATEGORIES - firstRow, DrawPoint(x, y), width,
                        std::vector<std::string>(tooltips.begin() + firstRow, tooltips.end()));
        y += 24;
        for(const auto category : helpers::enumRange<civ::WareCategory>())
        {
            GetCtrl<ctrlFlatButton>(ID_Category + static_cast<unsigned>(category) + 1u)
              ->SetPicture([this, category](const Rect& area) { DrawCategoryPicture(*guide_, category, area); });
        }
        GetCtrl<ctrlFlatButton>(ID_Category + PEOPLE)->SetPicture([](const Rect& area) {
            flat::drawJob(Job::Helper, area);
        });
        GetCtrl<ctrlFlatButton>(ID_Category)->SetPicture([](const Rect& area) {
            flat::drawText(area, _("All"), flat::TEXT, NormalFont, FontStyle::AlignH::CENTER);
        });
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        Place(ID_List, DrawPoint(x, y), Extent(width, size.y - static_cast<unsigned>(y) - NARROW_MARGIN));
    } else
    {
        constexpr int listX = SIDE_WIDTH + 2 * MARGIN;
        Place(ID_Search, DrawPoint(listX, MARGIN), Extent(230, 22));
        Place(ID_HideEmpty, DrawPoint(listX + 240, MARGIN), Extent(150, 22));
        Place(ID_SortByNumber, DrawPoint(listX + 396, MARGIN), Extent(150, 22));
        PlaceCategories(ID_Category, NUM_CATEGORIES, DrawPoint(MARGIN, MARGIN), SIDE_WIDTH, tooltips);
        list->SetRowHeight(WIDE_ROW_HEIGHT);
        Place(ID_List, DrawPoint(listX, WIDE_LIST_Y), Extent(LIST_WIDTH, size.y - WIDE_LIST_Y - MARGIN));
        PlacePlayerSelector(DrawPoint(MARGIN, static_cast<int>(size.y) - 30), SIDE_WIDTH);
    }
    UpdateRows();
}

unsigned iwStock::GetNumber(const Item& item) const
{
    const Inventory& inventory = GetSelectedPlayer(gwv_).GetInventory();
    if(const GoodType* good = std::get_if<GoodType>(&item))
        return inventory[*good];
    return inventory[std::get<Job>(item)];
}

void iwStock::UpdateRows()
{
    CheckButton(ID_Category, NUM_CATEGORIES, category_);
    GetCtrl<ctrlFlatButton>(ID_HideEmpty)->SetChecked(hideEmpty_);
    GetCtrl<ctrlFlatButton>(ID_SortByNumber)->SetChecked(sortByNumber_);

    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    const bool hideEmpty = hideEmpty_ && search.empty();
    const civ::Content& content = civ::getActiveContent();
    // Auch Waren ohne Hersteller, wenn welche da sind (Startvorrat)
    std::vector<GoodType> wares = guide_->GetWares();
    for(const GoodType good : content.GetGoods())
    {
        if(good != GoodType::Nothing && GetNumber(good) > 0 && !helpers::contains(wares, good))
            wares.push_back(good);
    }

    std::array<unsigned, NUM_CATEGORIES> sums{};
    std::vector<std::pair<std::string, std::vector<Item>>> groups;
    const auto addGroup = [&](const std::string& title, std::vector<Item> items) {
        if(items.empty())
            return;
        if(sortByNumber_)
        {
            std::stable_sort(items.begin(), items.end(),
                             [this](const Item& lhs, const Item& rhs) { return GetNumber(lhs) > GetNumber(rhs); });
        }
        groups.emplace_back(title, std::move(items));
    };
    for(const auto category : helpers::enumRange<civ::WareCategory>())
    {
        const unsigned idx = static_cast<unsigned>(category) + 1u;
        std::vector<Item> items;
        for(const GoodType good : wares)
        {
            if(guide_->IsIn(good, category))
                sums[idx] += GetNumber(good);
            // Unter „All wares“ steht jede Ware einmal, unter ihrer Hauptkategorie
            const bool belongsHere =
              category_ == 0 ? guide_->GetCategory(good) == category : guide_->IsIn(good, category);
            if(belongsHere && guide_->Matches(good, search) && (!hideEmpty || GetNumber(good) > 0))
                items.emplace_back(good);
        }
        if(category_ == 0 || category_ == idx)
            addGroup(_(civ::getCategoryTitle(category)), std::move(items));
    }
    for(const GoodType good : wares)
        sums[0] += GetNumber(good);

    const auto isUnusedJob = makeIsUnusedJob(gwv_.GetWorld().GetGGS());
    std::vector<Item> jobs;
    for(const auto job : helpers::enumRange<Job>())
    {
        if(!content.IsUsed(job) || isUnusedJob(job) || job == Job::BoatCarrier || JOB_NAMES[job].empty())
            continue;
        sums[PEOPLE] += GetNumber(job);
        const bool isShown = category_ == PEOPLE || (category_ == 0 && !search.empty());
        if(isShown && civ::matchesSearch(civ::splitName(_(JOB_NAMES[job])), search)
           && (!hideEmpty || GetNumber(job) > 0))
            jobs.emplace_back(job);
    }
    std::sort(jobs.begin(), jobs.end(), [](const Item& lhs, const Item& rhs) {
        return std::string(_(JOB_NAMES[std::get<Job>(lhs)])) < std::string(_(JOB_NAMES[std::get<Job>(rhs)]));
    });
    addGroup(_("People"), std::move(jobs));

    for(unsigned i = 0; i < NUM_CATEGORIES; ++i)
        GetCtrl<ctrlFlatButton>(ID_Category + i)->SetNumber(helpers::toString(sums[i]));

    rows_.clear();
    for(const auto& [title, items] : groups)
    {
        Row heading;
        heading.heading = title;
        for(const Item& item : items)
            heading.sum += GetNumber(item);
        rows_.push_back(std::move(heading));
        // Spaltenweise von oben nach unten läse man über den Bildrand hinaus, deshalb zeilenweise
        for(unsigned i = 0; i < items.size(); ++i)
        {
            if(i % GetNumColumns() == 0)
                rows_.emplace_back();
            rows_.back().items.push_back(items[i]);
        }
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

std::vector<GoodType> iwStock::GetShownWares() const
{
    std::vector<GoodType> result;
    for(const Row& row : rows_)
    {
        for(const Item& item : row.items)
        {
            if(std::holds_alternative<GoodType>(item))
                result.push_back(std::get<GoodType>(item));
        }
    }
    return result;
}

std::vector<Job> iwStock::GetShownJobs() const
{
    std::vector<Job> result;
    for(const Row& row : rows_)
    {
        for(const Item& item : row.items)
        {
            if(std::holds_alternative<Job>(item))
                result.push_back(std::get<Job>(item));
        }
    }
    return result;
}

const iwStock::Item* iwStock::GetItemAt(const unsigned row, const DrawPoint& pos) const
{
    if(row >= rows_.size() || pos.x < 0)
        return nullptr;
    const unsigned column = static_cast<unsigned>(pos.x) / GetColumnWidth();
    return column < rows_[row].items.size() ? &rows_[row].items[column] : nullptr;
}

void iwStock::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                      const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(!entry.heading.empty())
    {
        DrawHeading(area, entry.heading);
        return;
    }
    DrawRectangle(area, row % 2 ? flat::ROW_ALT : flat::ROW);
    const Item* hovered = mousePos ? GetItemAt(row, *mousePos) : nullptr;
    const GamePlayer& player = GetSelectedPlayer(gwv_);
    const unsigned columnWidth = GetColumnWidth();
    const unsigned rowHeight = area.getSize().y;
    for(unsigned column = 0; column < entry.items.size(); ++column)
    {
        const Item& item = entry.items[column];
        const DrawPoint pos = area.getOrigin() + DrawPoint(static_cast<int>(column * columnWidth), 0);
        if(&item == hovered)
            DrawRectangle(Rect(pos, Extent(columnWidth - 2u, rowHeight)), flat::HOVER);
        const unsigned number = GetNumber(item);
        const Rect iconArea(pos + DrawPoint(6, 1), Extent(20, rowHeight - 2u));
        std::string title;
        if(const GoodType* good = std::get_if<GoodType>(&item))
        {
            DrawRectangle(Rect(pos + DrawPoint(1, 2), Extent(3, rowHeight - 4u)),
                          flat::getNeedColor(player.GetWareDistribution().GetScarcity(*good)));
            flat::drawWare(convertShieldToNation(*good, player.nation), iconArea, number == 0);
            title = civ::getWareTitle(*good);
        } else
        {
            const Job job = std::get<Job>(item);
            flat::drawJob(job, iconArea, number == 0);
            title = civ::splitName(_(JOB_NAMES[job]));
        }
        constexpr unsigned numberWidth = 34;
        flat::drawText(Rect(pos + DrawPoint(30, 0), Extent(columnWidth - 36u - numberWidth, rowHeight)), title,
                       number == 0 ? flat::TEXT_DIM : flat::TEXT);
        flat::drawText(Rect(pos, Extent(columnWidth - 6u, rowHeight)), helpers::toString(number),
                       number == 0 ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    }
}

void iwStock::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    const Item* item = isDrag ? nullptr : GetItemAt(row, pos);
    if(item && std::holds_alternative<GoodType>(*item))
        iwGuide::Open(gwv_, std::get<GoodType>(*item));
}

std::string iwStock::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    const Item* item = GetItemAt(row, pos);
    if(!item || !std::holds_alternative<GoodType>(*item))
        return "";
    const GoodType good = std::get<GoodType>(*item);
    const unsigned scarcity = GetSelectedPlayer(gwv_).GetWareDistribution().GetScarcity(good);
    return civ::getWareTitle(good) + "\n" + _("In stock:") + " " + helpers::toString(GetNumber(*item)) + "\n"
           + _("Needed:") + " " + civ::formatScarcity(scarcity) + "\n" + _("Click: who makes and needs it");
}

void iwStock::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwStock::Msg_ComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    iwFlat::Msg_ComboSelectItem(ctrl_id, selection);
    UpdateRows();
}

void iwStock::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_HideEmpty)
        hideEmpty_ = !hideEmpty_;
    else if(ctrl_id == ID_SortByNumber)
        sortByNumber_ = !sortByNumber_;
    else if(ctrl_id >= ID_Category && ctrl_id < ID_Category + NUM_CATEGORIES)
    {
        category_ = ctrl_id - ID_Category;
        GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
    }
    UpdateRows();
}

void iwStock::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdatePlayerSelector(gwv_);
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL)
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

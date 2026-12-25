// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWareDistribution.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "civ/WareValues.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "iwHelp.h"
#include "network/GameClient.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/ShieldConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <tuple>
#include <utility>

namespace {
constexpr unsigned MARGIN = 8;
constexpr unsigned SIDE_WIDTH = 160;
constexpr unsigned CONTENT_HEIGHT = 480;
constexpr unsigned ROW_HEIGHT = 24;
constexpr unsigned UPDATE_INTERVAL = 500;
/// Alle, 8 Kategorien (ohne Wissensmedien, sie gehören nicht zur Gesamtverteilung), Land und Leute
constexpr unsigned NUM_WARE_CATEGORIES = static_cast<unsigned>(civ::WareCategory::Knowledge);
constexpr unsigned NUM_CATEGORIES = NUM_WARE_CATEGORIES + 2;
constexpr unsigned LAND_AND_PEOPLE = NUM_CATEGORIES - 1;

/// Spalten: linker Rand und Breite in der Zeile
struct ColumnArea
{
    int x;
    unsigned width;
};
constexpr ColumnArea COL_ICON{4, 22};
constexpr ColumnArea COL_NAME{30, 150};
constexpr ColumnArea COL_STOCK{182, 48};
constexpr ColumnArea COL_FREE{232, 52};
constexpr ColumnArea COL_WORTH{286, 50};
constexpr ColumnArea COL_NEED{342, 130};
constexpr ColumnArea COL_MODE{475, 24};
constexpr ColumnArea COL_ORDER_MINUS{508, 18};
constexpr ColumnArea COL_ORDERS{527, 30};
constexpr ColumnArea COL_ORDER_PLUS{558, 18};
constexpr ColumnArea COL_STATE{584, 124};
constexpr unsigned LIST_WIDTH = 710 + 14;

enum
{
    ID_Search = 1,
    ID_Help,
    ID_List,
    ID_Filter = 10,
    ID_Header = 20,
    ID_Category = 40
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

/// Worth in minutes of work with one decimal, e.g. "5.3" (two decimals below 1)
std::string formatWorth(const civ::Worth worth)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(worth < civ::WORTH_UNIT ? 2 : 1);
    out << static_cast<double>(worth) / civ::WORTH_UNIT;
    return out.str();
}
} // namespace

iwWareDistribution::iwWareDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    : iwFlat(CGI_TOOLS, IngameWindow::posLastOrCenter, Extent(SIDE_WIDTH + LIST_WIDTH + 3u * MARGIN, CONTENT_HEIGHT),
             _("Ware distribution")),
      gwv_(gwv), gcFactory_(gcFactory), guide_(getWareGuide(gwv.GetWorld())), isReplay_(GAMECLIENT.IsReplayModeOn())
{
    // Every ware a building of the game data makes
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const GoodType good : civ::getBuildingProducts(gwv.GetWorld(), bld).products)
        {
            if(civ::isInDistribution(good) && !helpers::contains(wares_, good))
                wares_.push_back(good);
        }
    }
    // In der Reihenfolge des Nachschlagewerks: nach Kategorie, darin nach Name (Werkzeuge nach Art)
    const std::vector<GoodType>& order = guide_->GetWares();
    std::sort(wares_.begin(), wares_.end(), [&order](const GoodType lhs, const GoodType rhs) {
        return std::find(order.begin(), order.end(), lhs) < std::find(order.begin(), order.end(), rhs);
    });

    constexpr int listX = SIDE_WIDTH + 2 * MARGIN;
    AddSearch(ID_Search, DrawPoint(listX, MARGIN), 150);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("Available"), gettext_noop("Wares you have or one of your buildings can make")},
       {gettext_noop("All"), gettext_noop("All wares, also those nobody can make here")},
       {gettext_noop("Needed"), gettext_noop("At least twice as much is needed as there is")},
       {gettext_noop("Surplus"), gettext_noop("More than enough, buildings stop making it")},
       {gettext_noop("Set by me"), gettext_noop("Need or stop set by you, or ordered by you")},
       {gettext_noop("Not made"), gettext_noop("None of your buildings can make it")}}};
    constexpr unsigned filterWidth = 86;
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(listX + 156 + i * (filterWidth + 3u), MARGIN), Extent(filterWidth, 22),
                      _(filters[i].first), _(filters[i].second));
    AddFlatButton(ID_Help, DrawPoint(listX + LIST_WIDTH - 24, MARGIN), Extent(24, 22), "?", _("Help"));

    std::vector<std::string> categories{_("All wares")};
    for(unsigned i = 0; i < NUM_WARE_CATEGORIES; ++i)
        categories.push_back(_(civ::getCategoryTitle(static_cast<civ::WareCategory>(i))));
    categories.push_back(_("Land and people"));
    AddButtonColumn(ID_Category, DrawPoint(MARGIN, MARGIN), SIDE_WIDTH, categories);

    // Spaltenüberschriften, die ersten sortieren
    const std::array<std::tuple<ColumnArea, const char*, const char*>, NUM_SORT_COLUMNS> headers = {
      {{ColumnArea{0, 180}, gettext_noop("Ware"), gettext_noop("Sort by name")},
       {COL_STOCK, gettext_noop("Stock"), gettext_noop("How many you have. Click: sort")},
       {COL_FREE, gettext_noop("Free"),
        gettext_noop("In the warehouses and on the way there, minus what is already requested. Negative: so many are "
                     "missing right now. Click: sort")},
       {COL_WORTH, gettext_noop("Worth"),
        gettext_noop("What one piece is worth now, in minutes of work of one building. Click: sort")},
       {COL_NEED, gettext_noop("Needed"),
        gettext_noop("Needed compared to available in the next 10 minutes. x1: balanced, x4: four times as much is "
                     "needed, x0.10: nobody needs it. Click: sort")}}};
    const int headerY = MARGIN + 28;
    for(unsigned i = 0; i < NUM_SORT_COLUMNS; ++i)
    {
        const auto& [area, title, tooltip] = headers[i];
        AddFlatButton(ID_Header + i, DrawPoint(listX + area.x, headerY), Extent(area.width, 20), _(title), _(tooltip));
    }
    AddFlatButton(ID_Header + NUM_SORT_COLUMNS, DrawPoint(listX + COL_MODE.x, headerY), Extent(COL_MODE.width, 20),
                  "A/M", _("Need automatic (A) or set by you (M)"))
      ->SetEnabled(false);
    AddFlatButton(ID_Header + NUM_SORT_COLUMNS + 1, DrawPoint(listX + COL_ORDER_MINUS.x, headerY),
                  Extent(COL_ORDER_PLUS.x + COL_ORDER_PLUS.width - COL_ORDER_MINUS.x, 20), _("Order"),
                  _("Ordered wares are made first"))
      ->SetEnabled(false);
    AddFlatButton(ID_Header + NUM_SORT_COLUMNS + 2, DrawPoint(listX + COL_STATE.x, headerY),
                  Extent(COL_STATE.width, 20), _("Production"))
      ->SetEnabled(false);
    AddRowList(ID_List, DrawPoint(listX, headerY + 22),
               Extent(LIST_WIDTH, CONTENT_HEIGHT - static_cast<unsigned>(headerY) - 22u - MARGIN), ROW_HEIGHT);
    UpdateRows();
}

bool iwWareDistribution::IsShown(const GoodType good) const
{
    if(!guide_->Matches(good, GetCtrl<ctrlSearch>(ID_Search)->GetText()))
        return false;
    if(category_ > 0 && !guide_->IsIn(good, static_cast<civ::WareCategory>(category_ - 1u)))
        return false;
    const civ::WareDistribution& distribution = gwv_.GetPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    const civ::WareDistState state = distribution.GetState(good);
    switch(filter_)
    {
        case Filter::Available:
            return gwv_.GetPlayer().GetInventory()[good] > 0
                   || (state != civ::WareDistState::NoBuilding && state != civ::WareDistState::NotPossible);
        case Filter::All: return true;
        case Filter::Needed: return civ::getNeedLevel(distribution.GetScarcity(good)) == civ::NeedLevel::High;
        case Filter::Surplus: return state == civ::WareDistState::Surplus;
        case Filter::SetByPlayer: return !setting.autoValue || !setting.autoPause || distribution.GetOrders(good) > 0;
        case Filter::NotMade:
            return state == civ::WareDistState::NoBuilding || state == civ::WareDistState::NotPossible;
    }
    return true;
}

void iwWareDistribution::UpdateRows()
{
    CheckButton(ID_Category, NUM_CATEGORIES, category_);
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    for(unsigned i = 0; i < NUM_SORT_COLUMNS; ++i)
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetChecked(i == static_cast<unsigned>(sortColumn_));

    const GamePlayer& player = gwv_.GetPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    rows_.clear();
    if(category_ == LAND_AND_PEOPLE)
    {
        for(unsigned i = 0; i < NUM_SPECIALS; ++i)
            rows_.push_back({"", GoodType::Nothing, static_cast<Special>(i)});
    } else
    {
        std::vector<GoodType> shown;
        for(const GoodType good : wares_)
        {
            if(IsShown(good))
                shown.push_back(good);
        }
        if(sortColumn_ == Column::Name && !sortDescending_)
        {
            // Unter Überschriften, außer in einer einzelnen Kategorie
            std::optional<civ::WareCategory> last;
            for(const GoodType good : shown)
            {
                if(category_ == 0 && last != guide_->GetCategory(good))
                {
                    last = guide_->GetCategory(good);
                    rows_.push_back({_(civ::getCategoryTitle(*last))});
                }
                rows_.push_back({"", good});
            }
        } else
        {
            if(sortColumn_ == Column::Name)
            {
                std::sort(shown.begin(), shown.end(), [](const GoodType lhs, const GoodType rhs) {
                    return civ::getWareTitle(lhs) > civ::getWareTitle(rhs);
                });
            } else
            {
                const auto getValue = [&](const GoodType good) -> int64_t {
                    switch(sortColumn_)
                    {
                        case Column::Stock: return player.GetInventory()[good];
                        case Column::Free: return distribution.GetNumber(good);
                        case Column::Worth: return distribution.GetWorths().GetWorth(good);
                        default: return distribution.GetScarcity(good);
                    }
                };
                std::stable_sort(shown.begin(), shown.end(), [&](const GoodType lhs, const GoodType rhs) {
                    return sortDescending_ ? getValue(lhs) > getValue(rhs) : getValue(lhs) < getValue(rhs);
                });
            }
            for(const GoodType good : shown)
                rows_.push_back({"", good});
        }
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

std::vector<GoodType> iwWareDistribution::GetShownWares() const
{
    std::vector<GoodType> result;
    for(const Row& row : rows_)
    {
        if(row.good != GoodType::Nothing)
            result.push_back(row.good);
    }
    return result;
}

void iwWareDistribution::SetFilter(const Filter filter)
{
    filter_ = filter;
    if(category_ == LAND_AND_PEOPLE)
        category_ = 0;
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
    UpdateRows();
}

void iwWareDistribution::SortBy(const Column column)
{
    // Noch einmal dieselbe Spalte: umgekehrt. Zahlen fangen mit der höchsten an, „Free“ mit dem, was am meisten fehlt
    if(sortColumn_ == column)
        sortDescending_ = !sortDescending_;
    else
        sortDescending_ = column != Column::Name && column != Column::Free;
    sortColumn_ = column;
    UpdateRows();
}

iwWareDistribution::RowTexts iwWareDistribution::GetRowTexts(const GoodType good) const
{
    const GamePlayer& player = gwv_.GetPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    RowTexts result;
    result.stock = helpers::toString(player.GetInventory()[good]);
    result.free = helpers::toString(distribution.GetNumber(good) / civ::AMOUNT_UNIT);
    result.worth = formatWorth(distribution.GetWorths().GetWorth(good));
    // An keinem Platz seiner Gebäude möglich: kein Wert (F-204 „Wert nach Bedarf“). Ohne Gebäude steht der Bedarf
    // trotzdem da: Der Spieler sieht, wofür er eins braucht
    const bool hasNeed = !setting.autoValue || distribution.GetState(good) != civ::WareDistState::NotPossible;
    result.need = hasNeed ? civ::formatScarcity(distribution.GetScarcity(good)) : "-";
    result.mode = setting.autoValue ? "A" : "M";
    result.orders = helpers::toString(distribution.GetOrders(good));
    if(!setting.autoPause)
    {
        result.state = setting.paused ? _("M: stopped") : _("M: running");
        result.stateColor = flat::MANUAL;
        return result;
    }
    switch(distribution.GetState(good))
    {
        case civ::WareDistState::Surplus:
            result.state = _("A: surplus");
            result.stateColor = flat::GOOD;
            break;
        case civ::WareDistState::SavesInputs:
            result.state = _("A: saves input");
            result.stateColor = flat::TEXT_DIM;
            break;
        case civ::WareDistState::NoBuilding:
            result.state = _("no building");
            result.stateColor = flat::TEXT_DIM;
            break;
        case civ::WareDistState::NotPossible:
            result.state = _("not here");
            result.stateColor = flat::TEXT_DIM;
            break;
        default:
            result.state = _("A: running");
            result.stateColor = flat::TEXT;
            break;
    }
    return result;
}

void iwWareDistribution::DrawSpecialRow(const Row& row, const Rect& area) const
{
    const GamePlayer& player = gwv_.GetPlayer();
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    std::string title;
    civ::Worth worth = 0;
    unsigned num = 0;
    const Rect iconArea = getColumn(area, COL_ICON, 1);
    const auto showPlace = [&](const civ::PlaceSize size, const char* name, const unsigned iconId) {
        title = name;
        worth = worths.GetPlace(size).GetWorth();
        num = worths.GetFreePlaces(size);
        flat::drawMapImage(iconId, iconArea);
    };
    // Symbole der Bauhilfe
    switch(*row.special)
    {
        case Special::PlaceSmall: showPlace(civ::PlaceSize::Small, _("Building places, small"), 51); break;
        case Special::PlaceMedium: showPlace(civ::PlaceSize::Medium, _("Building places, medium"), 52); break;
        case Special::PlaceLarge: showPlace(civ::PlaceSize::Large, _("Building places, large"), 53); break;
        case Special::PlaceMine: showPlace(civ::PlaceSize::Mine, _("Building places, mine"), 54); break;
        case Special::Worker:
            title = _("Helpers without work");
            worth = worths.GetWorker().GetWorth();
            num = player.GetInventory()[Job::Helper];
            flat::drawJob(Job::Helper, iconArea);
            break;
        case Special::Soldier:
            title = _("Soldiers");
            worth = worths.GetSoldier().GetWorth();
            for(const Job job : SOLDIER_JOBS)
                num += player.GetInventory()[job];
            flat::drawJob(Job::Private, iconArea);
            break;
    }
    flat::drawText(getColumn(area, COL_NAME), title);
    flat::drawText(getColumn(area, COL_STOCK), helpers::toString(num), flat::TEXT_HEAD, NormalFont,
                   FontStyle::AlignH::RIGHT);
    flat::drawText(getColumn(area, COL_WORTH), formatWorth(worth), flat::TEXT_DIM, NormalFont,
                   FontStyle::AlignH::RIGHT);
}

void iwWareDistribution::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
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
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    if(entry.special)
    {
        DrawSpecialRow(entry, area);
        return;
    }
    const GoodType good = entry.good;
    const GamePlayer& player = gwv_.GetPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    const RowTexts texts = GetRowTexts(good);
    const auto isHovered = [&](const ColumnArea& column) { return mousePos && isInColumn(*mousePos, column); };

    flat::drawWare(convertShieldToNation(good, player.nation), getColumn(area, COL_ICON, 1));
    flat::drawText(getColumn(area, COL_NAME), civ::getWareTitle(good),
                   isHovered(COL_NAME) ? flat::TEXT_HEAD : flat::TEXT);
    flat::drawText(getColumn(area, COL_STOCK), texts.stock, texts.stock == "0" ? flat::TEXT_DIM : flat::TEXT_HEAD,
                   NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(getColumn(area, COL_FREE), texts.free, distribution.GetNumber(good) < 0 ? flat::BAD : flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(getColumn(area, COL_WORTH), texts.worth, flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    const unsigned scarcity = distribution.GetScarcity(good);
    flat::drawBar(getColumn(area, COL_NEED, 3), texts.need == "-" ? 0u : civ::getScarcityStep(scarcity) + 1u,
                  static_cast<unsigned>(civ::SCARCITY_STEPS.size()), flat::getNeedColor(scarcity), texts.need);
    flat::drawButton(getColumn(area, COL_MODE, 3), texts.mode, isHovered(COL_MODE),
                     setting.autoValue ? flat::TEXT_DIM : flat::MANUAL);
    const unsigned orders = distribution.GetOrders(good);
    flat::drawButton(getColumn(area, COL_ORDER_MINUS, 3), "-", isHovered(COL_ORDER_MINUS),
                     orders > 0 ? flat::TEXT : flat::TEXT_DIM);
    flat::drawText(getColumn(area, COL_ORDERS), texts.orders, orders > 0 ? flat::MANUAL : flat::TEXT_DIM, NormalFont,
                   FontStyle::AlignH::CENTER);
    flat::drawButton(getColumn(area, COL_ORDER_PLUS, 3), "+", isHovered(COL_ORDER_PLUS));
    flat::drawButton(getColumn(area, COL_STATE, 3), texts.state, isHovered(COL_STATE), texts.stateColor);
}

std::string iwWareDistribution::GetNeedTooltip(const GoodType good) const
{
    // Wofür die Ware gebraucht wird, das Knappste zuerst. Der Wert ist das Mittel der letzten Minute, deshalb kann er
    // etwas von der ersten Zeile abweichen. Neu gerechnet wird nur, wenn auch die Gesamtverteilung neu rechnet
    const unsigned gf = gwv_.GetWorld().GetEvMgr().GetCurrentGF();
    const unsigned player = gwv_.GetPlayerId();
    if(needTooltip_.good != good || needTooltip_.player != player || gf < needTooltip_.gf
       || gf - needTooltip_.gf >= civ::DISTRIBUTION_INTERVAL)
    {
        constexpr std::size_t MAX_LINES = 5;
        std::string text;
        const std::vector<civ::WareNeed> demands = guide_->FindDemandsOf(gwv_.GetPlayer(), good);
        for(std::size_t i = 0; i < std::min(demands.size(), MAX_LINES); ++i)
            text += demands[i].title + " " + civ::formatScarcity(demands[i].scarcity) + "\n";
        needTooltip_ = {good, player, gf, text};
    }
    return needTooltip_.text + _("Click or drag: set the need yourself");
}

std::string iwWareDistribution::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    if(row >= rows_.size() || rows_[row].good == GoodType::Nothing)
        return "";
    if(isInColumn(pos, COL_NAME) || isInColumn(pos, COL_ICON))
        return civ::getWareTitle(rows_[row].good) + "\n" + _("Click: who makes and needs it");
    if(isInColumn(pos, COL_NEED))
        return GetNeedTooltip(rows_[row].good);
    if(isInColumn(pos, COL_MODE))
        return _("Need automatic (A) or set by you (M)");
    if(isInColumn(pos, COL_ORDER_MINUS) || isInColumn(pos, COL_ORDER_PLUS))
        return _("Order wares. They are made first");
    if(!isInColumn(pos, COL_STATE))
        return "";
    switch(gwv_.GetPlayer().GetWareDistribution().GetState(rows_[row].good))
    {
        case civ::WareDistState::SavesInputs:
            return _("No building needs this tool now, and its inputs are missing for other wares. Click: set by you");
        case civ::WareDistState::NoBuilding: return _("None of your buildings makes it. Click: set by you");
        case civ::WareDistState::NotPossible:
            return _("You have a building for it, but none can make it at its place, for example because the deposit "
                     "is missing in range. Click: set by you");
        default: return _("A: stops by itself when there is a surplus. M: set by you. Click: change");
    }
}

void iwWareDistribution::SendSetting(const GoodType good, const bool autoValue, const uint16_t manualScarcity,
                                     const bool autoPause, const bool paused)
{
    if(isReplay_)
        return;
    civ::WareSetting setting;
    setting.autoValue = autoValue;
    setting.manualScarcity = manualScarcity;
    setting.autoPause = autoPause;
    setting.paused = paused;
    gcFactory_.SetWareDistribution({{good, setting}});
}

void iwWareDistribution::SetNeedByPlayer(const GoodType good, const unsigned scarcity)
{
    const civ::WareSetting& setting = gwv_.GetPlayer().GetWareDistribution().GetSetting(good);
    const uint16_t step = civ::SCARCITY_STEPS[civ::getScarcityStep(scarcity)];
    // Beim Ziehen nur senden, wenn sich etwas ändert
    if(setting.autoValue || setting.manualScarcity != step)
        SendSetting(good, false, step, setting.autoPause, setting.paused);
}

void iwWareDistribution::ToggleNeedMode(const GoodType good)
{
    const civ::WareDistribution& distribution = gwv_.GetPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    // To manual: the need shown now stays
    const uint16_t shown = civ::SCARCITY_STEPS[civ::getScarcityStep(distribution.GetScarcity(good))];
    SendSetting(good, !setting.autoValue, setting.autoValue ? shown : setting.manualScarcity, setting.autoPause,
                setting.paused);
}

void iwWareDistribution::NextStopMode(const GoodType good)
{
    // Automatic -> running by the player -> stopped by the player -> automatic
    const civ::WareSetting& setting = gwv_.GetPlayer().GetWareDistribution().GetSetting(good);
    if(setting.autoPause)
        SendSetting(good, setting.autoValue, setting.manualScarcity, false, false);
    else if(!setting.paused)
        SendSetting(good, setting.autoValue, setting.manualScarcity, false, true);
    else
        SendSetting(good, setting.autoValue, setting.manualScarcity, true, false);
}

void iwWareDistribution::ChangeOrders(const GoodType good, const int change)
{
    if(isReplay_ || (change < 0 && gwv_.GetPlayer().GetWareDistribution().GetOrders(good) == 0))
        return;
    gcFactory_.ChangeWareOrders(good, change);
}

void iwWareDistribution::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos,
                                  const bool isDrag)
{
    if(row >= rows_.size() || rows_[row].good == GoodType::Nothing)
        return;
    const GoodType good = rows_[row].good;
    if(isInColumn(pos, COL_NEED))
    {
        const unsigned step = static_cast<unsigned>(pos.x - COL_NEED.x)
                              * static_cast<unsigned>(civ::SCARCITY_STEPS.size()) / COL_NEED.width;
        SetNeedByPlayer(good, civ::SCARCITY_STEPS[std::min<std::size_t>(step, civ::SCARCITY_STEPS.size() - 1u)]);
        return;
    }
    if(isDrag)
        return;
    if(isInColumn(pos, COL_NAME) || isInColumn(pos, COL_ICON))
        iwGuide::Open(gwv_, good);
    else if(isInColumn(pos, COL_MODE))
        ToggleNeedMode(good);
    else if(isInColumn(pos, COL_ORDER_MINUS))
        ChangeOrders(good, -1);
    else if(isInColumn(pos, COL_ORDER_PLUS))
        ChangeOrders(good, 1);
    else if(isInColumn(pos, COL_STATE))
        NextStopMode(good);
}

void iwWareDistribution::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    if(category_ == LAND_AND_PEOPLE)
        category_ = 0;
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
    UpdateRows();
}

void iwWareDistribution::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_Help)
    {
        WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHelp>(_(
          "Needed: how much of a ware is needed compared to what is available in the next 10 minutes. x1: balanced. "
          "x4: "
          "four times as much is needed as there is. x0.10: nobody needs it. Buildings with several products choose by "
          "it, ordered wares first. Buildings stop when all their wares are in surplus (more than ten times the "
          "consumption per minute, at least 16; wares that replace each other count together). Seed never keeps a farm "
          "running. Click or drag the bar to set the need yourself.\n\n"
          "Free: in the warehouses and on the way to them, minus what is already requested.\n\n"
          "Worth: what one unit is worth now, in minutes of work of one building. It is the work in the ware (raw "
          "material, own work, wear of the tools) times its need. Building places, workers and soldiers are valued on "
          "the same scale: a place by the cost of the military building that gets new land, a worker by his part of a "
          "storehouse, a soldier by his weapons and beer.")));
        return;
    }
    if(ctrl_id >= ID_Category && ctrl_id < ID_Category + NUM_CATEGORIES)
    {
        category_ = ctrl_id - ID_Category;
        GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
        UpdateRows();
    } else if(ctrl_id >= ID_Header && ctrl_id < ID_Header + NUM_SORT_COLUMNS)
        SortBy(static_cast<Column>(ctrl_id - ID_Header));
    else if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
}

void iwWareDistribution::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    // Die Werte ändern sich von selbst: zweimal je Sekunde neu. Nicht, solange der Spieler einen Balken zieht, sonst
    // könnte die Zeile unter dem Mauszeiger wegsortiert werden
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL && !VIDEODRIVER.IsLeftDown())
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

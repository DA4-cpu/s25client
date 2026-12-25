// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWarehouse.h"
#include "AddonHelperFunctions.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/nobHarborBuilding.h"
#include "civ/Content.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwDemolishBuilding.h"
#include "iwGuide.h"
#include "network/GameClient.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/JobConsts.h"
#include "gameData/ShieldConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <list>
#include <type_traits>
#include <utility>

namespace {
constexpr unsigned MARGIN = 8;
constexpr unsigned SIDE_WIDTH = 170;
constexpr unsigned ROW_HEIGHT = 24;
constexpr unsigned CONTENT_HEIGHT = 470;
constexpr unsigned BUTTON_HEIGHT = 26;
constexpr unsigned UPDATE_INTERVAL = 300;
constexpr unsigned NUM_WARE_CATEGORIES = helpers::NumEnumValues_v<civ::WareCategory>;
/// Knöpfe links: alle Waren, die Kategorien, die Leute, die Reserve, die Expeditionen
constexpr unsigned PEOPLE = NUM_WARE_CATEGORIES + 1;
constexpr unsigned RESERVE = PEOPLE + 1;
constexpr unsigned EXPEDITIONS = RESERVE + 1;
constexpr unsigned NUM_CATEGORIES = EXPEDITIONS + 1;

/// Spalten: linker Rand und Breite in der Zeile
struct ColumnArea
{
    int x;
    unsigned width;
};
constexpr ColumnArea COL_ICON{4, 22};
constexpr ColumnArea COL_NAME{32, 160};
constexpr ColumnArea COL_NUMBER{194, 52};
constexpr unsigned SETTING_WIDTH = 74;
constexpr std::array<ColumnArea, 3> COL_SETTINGS = {
  {ColumnArea{256, SETTING_WIDTH}, ColumnArea{334, SETTING_WIDTH}, ColumnArea{412, SETTING_WIDTH}}};
constexpr unsigned LIST_WIDTH = 490 + 14;
constexpr std::array<EInventorySetting, 3> SETTINGS_ORDER = {EInventorySetting::Collect, EInventorySetting::Send,
                                                             EInventorySetting::Stop};
/// Zeilen der Reserve und der Expeditionen
constexpr ColumnArea COL_MINUS{256, 24};
constexpr ColumnArea COL_RESERVE{284, 60};
constexpr ColumnArea COL_PLUS{348, 24};
constexpr ColumnArea COL_EXPEDITION{334, 152};

enum
{
    ID_Search = 1,
    ID_HideEmpty,
    ID_OnlySet,
    ID_List,
    ID_Details,
    ID_GoTo,
    ID_Next,
    ID_Demolish,
    ID_AllSettings = 20,
    ID_Category = 40
};

const char* getSettingName(const EInventorySetting setting)
{
    switch(setting)
    {
        case EInventorySetting::Collect: return gettext_noop("Collect");
        case EInventorySetting::Send: return gettext_noop("Send out");
        default: return gettext_noop("No entry");
    }
}

const char* getSettingTooltip(const EInventorySetting setting)
{
    switch(setting)
    {
        case EInventorySetting::Collect: return gettext_noop("Collect here: other warehouses send theirs to this one");
        case EInventorySetting::Send: return gettext_noop("Send out: everything here goes to other warehouses");
        default: return gettext_noop("No entry: nothing more is stored here");
    }
}

unsigned getSettingColor(const EInventorySetting setting)
{
    switch(setting)
    {
        case EInventorySetting::Collect: return flat::GOOD;
        case EInventorySetting::Send: return flat::WARN;
        default: return flat::BAD;
    }
}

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

iwWarehouse::iwWarehouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobBaseWarehouse* const warehouse)
    : iwFlat(CGI_BUILDING + MapBase::CreateGUIID(warehouse->GetPos()), IngameWindow::posAtMouse,
             Extent(SIDE_WIDTH + LIST_WIDTH + 3u * MARGIN, CONTENT_HEIGHT),
             civ::getBuildingTitle(warehouse->GetBuildingType())),
      gwv_(gwv), gcFactory_(gcFactory), warehouse_(warehouse), guide_(getWareGuide(gwv.GetWorld())),
      hasReserve_(warehouse->GetBuildingType() == BuildingType::Headquarters
                  || warehouse->GetBuildingType() == BuildingType::HarborBuilding),
      hasExpeditions_(warehouse->GetBuildingType() == BuildingType::HarborBuilding)
{
    std::vector<std::string> categories{_("All wares")};
    for(const auto category : helpers::enumRange<civ::WareCategory>())
        categories.push_back(_(civ::getCategoryTitle(category)));
    categories.push_back(_("People"));
    categories.push_back(_("Soldiers in reserve"));
    categories.push_back(_("Expeditions"));
    AddButtonColumn(ID_Category, DrawPoint(MARGIN, MARGIN), SIDE_WIDTH, categories);
    GetCtrl<Window>(ID_Category + RESERVE)->SetVisible(hasReserve_);
    GetCtrl<Window>(ID_Category + EXPEDITIONS)->SetVisible(hasExpeditions_);

    constexpr int listX = SIDE_WIDTH + 2 * MARGIN;
    AddSearch(ID_Search, DrawPoint(listX, MARGIN), 246);
    AddFlatButton(ID_HideEmpty, DrawPoint(listX + 256, MARGIN), Extent(113, 22), _("Hide empty"),
                  _("Hide what is not here. A search and a setting always show it"));
    AddFlatButton(ID_OnlySet, DrawPoint(listX + 373, MARGIN), Extent(113, 22), _("With setting"),
                  _("Only what you set to collect, send out or no entry"));
    // Kopf der Spalten mit den Einstellungen: schaltet sie für alles in der Liste um
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        AddFlatButton(ID_AllSettings + i, DrawPoint(listX + COL_SETTINGS[i].x, MARGIN + 26),
                      Extent(COL_SETTINGS[i].width, 20), _("All"),
                      std::string(_("For everything in the list.")) + "\n" + _(getSettingTooltip(SETTINGS_ORDER[i])));
    }
    constexpr int listY = MARGIN + 48;
    constexpr int buttonY = CONTENT_HEIGHT - MARGIN - BUTTON_HEIGHT;
    AddRowList(ID_List, DrawPoint(listX, listY), Extent(LIST_WIDTH, buttonY - MARGIN - listY), ROW_HEIGHT);
    AddFlatButton(ID_Details, DrawPoint(listX, buttonY), Extent(80, BUTTON_HEIGHT), _("Details"),
                  _("Costs, inputs, outputs, tools and duration"));
    AddFlatButton(ID_GoTo, DrawPoint(listX + 84, buttonY), Extent(80, BUTTON_HEIGHT), _("Go to"), _("Go to place"));
    AddFlatButton(ID_Next, DrawPoint(listX + 168, buttonY), Extent(80, BUTTON_HEIGHT), _("Next"),
                  _("Go to next warehouse"));
    AddFlatButton(ID_Demolish, DrawPoint(listX + static_cast<int>(LIST_WIDTH) - 90, buttonY), Extent(90, BUTTON_HEIGHT),
                  _("Demolish"), _("Demolish house"))
      ->SetVisible(warehouse->GetBuildingType() != BuildingType::Headquarters);
    UpdateTitle();
    UpdateRows();
}

void iwWarehouse::UpdateTitle()
{
    std::string title = civ::getBuildingTitle(warehouse_->GetBuildingType());
    if(warehouse_->GetCapacity() > 0)
        title += " " + helpers::toString(warehouse_->GetLoad()) + "/" + helpers::toString(warehouse_->GetCapacity());
    SetTitle(title);
}

InventorySetting iwWarehouse::GetSetting(const Row& row) const
{
    return row.type == RowType::Person ? warehouse_->GetInventorySettingVisual(row.job) :
                                         warehouse_->GetInventorySettingVisual(row.good);
}

void iwWarehouse::UpdateRows()
{
    CheckButton(ID_Category, NUM_CATEGORIES, category_);
    GetCtrl<ctrlFlatButton>(ID_HideEmpty)->SetChecked(hideEmpty_);
    GetCtrl<ctrlFlatButton>(ID_OnlySet)->SetChecked(onlySet_);
    const bool hasSettings = category_ <= PEOPLE;
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
        GetCtrl<Window>(ID_AllSettings + i)->SetVisible(hasSettings);

    rows_.clear();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    const Inventory& inventory = warehouse_->GetInventory();
    const auto isShown = [&](const Row& row, const unsigned number) {
        const bool isSet = !(GetSetting(row) == InventorySetting());
        return onlySet_ ? isSet : (number > 0 || isSet || !hideEmpty_ || !search.empty());
    };
    const civ::Content& content = civ::getActiveContent();
    if(category_ < PEOPLE)
    {
        // Auch Waren ohne Hersteller, wenn welche da sind (Startvorrat)
        std::vector<GoodType> wares = guide_->GetWares();
        for(const GoodType good : content.GetGoods())
        {
            if(good != GoodType::Nothing && inventory[good] > 0 && !helpers::contains(wares, good))
                wares.push_back(good);
        }
        for(const auto category : helpers::enumRange<civ::WareCategory>())
        {
            if(category_ != 0 && category_ != static_cast<unsigned>(category) + 1u)
                continue;
            bool hasHeading = false;
            for(const GoodType good : wares)
            {
                const bool belongsHere =
                  category_ == 0 ? guide_->GetCategory(good) == category : guide_->IsIn(good, category);
                Row row{RowType::Ware, "", good};
                if(!belongsHere || !guide_->Matches(good, search) || !isShown(row, inventory[good]))
                    continue;
                if(!hasHeading)
                    rows_.push_back({RowType::Heading, _(civ::getCategoryTitle(category))});
                hasHeading = true;
                rows_.push_back(std::move(row));
            }
        }
    } else if(category_ == PEOPLE)
    {
        const auto isUnusedJob = makeIsUnusedJob(gwv_.GetWorld().GetGGS());
        for(const auto job : helpers::enumRange<Job>())
        {
            Row row{RowType::Person, "", GoodType::Nothing, job};
            if(!content.IsUsed(job) || isUnusedJob(job) || job == Job::BoatCarrier || JOB_NAMES[job].empty()
               || !civ::matchesSearch(civ::splitName(_(JOB_NAMES[job])), search) || !isShown(row, inventory[job]))
                continue;
            rows_.push_back(std::move(row));
        }
        std::sort(rows_.begin(), rows_.end(), [](const Row& lhs, const Row& rhs) {
            return std::string(_(JOB_NAMES[lhs.job])) < std::string(_(JOB_NAMES[rhs.job]));
        });
    } else if(category_ == RESERVE)
    {
        rows_.push_back({RowType::Heading, _("These soldiers stay here to defend the building")});
        for(unsigned rank = 0; rank < NUM_SOLDIER_RANKS; ++rank)
            rows_.push_back({RowType::Reserve, "", GoodType::Nothing, SOLDIER_JOBS[rank], rank});
    } else
    {
        rows_.push_back({RowType::Heading, _("Wares and people for an expedition are collected here first")});
        rows_.push_back({RowType::Expedition, _("Expedition")});
        rows_.push_back({RowType::ExplorationExpedition, _("Exploration expedition")});
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

std::vector<GoodType> iwWarehouse::GetShownWares() const
{
    std::vector<GoodType> result;
    for(const Row& row : rows_)
    {
        if(row.type == RowType::Ware)
            result.push_back(row.good);
    }
    return result;
}

void iwWarehouse::ToggleSetting(const boost_variant2<GoodType, Job>& what, const EInventorySetting setting)
{
    if(GAMECLIENT.IsReplayModeOn())
        return;
    InventorySetting state =
      visit([this](const auto value) { return warehouse_->GetInventorySettingVisual(value); }, what);
    state.Toggle(setting);
    // Gleich anzeigen, der Befehl kommt erst etwas später an
    if(gcFactory_.SetInventorySetting(warehouse_->GetPos(), what, state))
        warehouse_->SetInventorySettingVisual(what, state);
}

void iwWarehouse::ToggleAll(const EInventorySetting setting)
{
    if(GAMECLIENT.IsReplayModeOn())
        return;
    const auto isItem = [](const Row& row) { return row.type == RowType::Ware || row.type == RowType::Person; };
    // Fehlt sie irgendwo, bekommen alle die Einstellung, sonst verlieren alle sie
    const bool enable =
      helpers::contains_if(rows_, [&](const Row& row) { return isItem(row) && !GetSetting(row).IsSet(setting); });
    // Ein Befehl für alles: Er nennt den Zustand jeder Ware oder jedes Berufs
    const auto send = [&](const auto& range, const bool isJob, const auto& isAffected) {
        std::vector<InventorySetting> states;
        for(auto value : range)
        {
            // Leere Eimer lagern als Wasser, siehe nobBaseWarehouse
            if constexpr(std::is_same_v<decltype(value), GoodType>)
                value = value == GoodType::WaterEmpty ? GoodType::Water : value;
            InventorySetting state = warehouse_->GetInventorySettingVisual(value);
            if(isAffected(value) && state.IsSet(setting) != enable)
                state.Toggle(setting);
            states.push_back(state);
        }
        if(!gcFactory_.SetAllInventorySettings(warehouse_->GetPos(), isJob, states))
            return;
        unsigned i = 0;
        for(const auto value : range)
            warehouse_->SetInventorySettingVisual(value, states[i++]);
    };
    if(category_ == PEOPLE)
    {
        send(helpers::enumRange<Job>(), true, [&](const Job job) {
            return helpers::contains_if(rows_,
                                        [&](const Row& row) { return row.type == RowType::Person && row.job == job; });
        });
    } else if(category_ < PEOPLE)
    {
        const std::vector<GoodType> shown = GetShownWares();
        send(helpers::enumRange<GoodType>(), false,
             [&](const GoodType good) { return helpers::contains(shown, good); });
    }
}

void iwWarehouse::ChangeReserve(const unsigned rank, const bool more)
{
    if(GAMECLIENT.IsReplayModeOn())
        return;
    const unsigned reserve = *warehouse_->GetReserveClaimedVisualPointer(rank);
    if(!more && reserve == 0)
        return;
    const unsigned newReserve = more ? reserve + 1u : reserve - 1u;
    if(gcFactory_.ChangeReserve(warehouse_->GetPos(), static_cast<unsigned char>(rank), newReserve))
        warehouse_->SetReserveVisual(rank, newReserve);
}

bool iwWarehouse::IsExpeditionActive(const RowType type) const
{
    if(!hasExpeditions_)
        return false;
    const auto* harbor = static_cast<const nobHarborBuilding*>(warehouse_);
    const bool isActive =
      type == RowType::Expedition ? harbor->IsExpeditionActive() : harbor->IsExplorationExpeditionActive();
    return pendingExpedition_ == type ? pendingActive_ : isActive;
}

void iwWarehouse::ToggleExpedition(const RowType type)
{
    if(GAMECLIENT.IsReplayModeOn() || !hasExpeditions_)
        return;
    const bool start = !IsExpeditionActive(type);
    const bool isSent = type == RowType::Expedition ?
                          gcFactory_.StartStopExpedition(warehouse_->GetPos(), start) :
                          gcFactory_.StartStopExplorationExpedition(warehouse_->GetPos(), start);
    if(isSent)
    {
        pendingExpedition_ = type;
        pendingActive_ = start;
    }
}

void iwWarehouse::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                          const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(entry.type == RowType::Heading)
    {
        DrawHeading(area, entry.heading);
        return;
    }
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    const auto isHovered = [&](const ColumnArea& column) { return mousePos && isInColumn(*mousePos, column); };
    if(entry.type == RowType::Expedition || entry.type == RowType::ExplorationExpedition)
    {
        const bool isActive = IsExpeditionActive(entry.type);
        flat::drawText(getColumn(area, ColumnArea{8, 200}), entry.heading);
        flat::drawText(getColumn(area, ColumnArea{212, 118}), isActive ? _("in preparation") : _("not started"),
                       isActive ? flat::GOOD : flat::TEXT_DIM);
        flat::drawButton(getColumn(area, COL_EXPEDITION, 2), isActive ? _("Cancel") : _("Start"),
                         isHovered(COL_EXPEDITION));
        return;
    }
    if(entry.type == RowType::Reserve)
    {
        const unsigned claimed = *warehouse_->GetReserveClaimedVisualPointer(entry.rank);
        const unsigned here = *warehouse_->GetReserveAvailablePointer(entry.rank);
        flat::drawJob(entry.job, getColumn(area, COL_ICON, 1));
        flat::drawText(getColumn(area, COL_NAME), _(JOB_NAMES[entry.job]));
        flat::drawButton(getColumn(area, COL_MINUS, 2), "-", isHovered(COL_MINUS),
                         claimed > 0 ? flat::TEXT : flat::TEXT_DIM);
        flat::drawText(getColumn(area, COL_RESERVE), helpers::toString(here) + "/" + helpers::toString(claimed),
                       here < claimed ? flat::WARN : flat::TEXT, NormalFont, FontStyle::AlignH::CENTER);
        flat::drawButton(getColumn(area, COL_PLUS, 2), "+", isHovered(COL_PLUS));
        return;
    }
    const bool isWare = entry.type == RowType::Ware;
    const Inventory& inventory = warehouse_->GetInventory();
    const unsigned number = isWare ? inventory[entry.good] : inventory[entry.job];
    const Nation nation = gwv_.GetWorld().GetPlayer(warehouse_->GetPlayer()).nation;
    if(isWare)
        flat::drawWare(convertShieldToNation(entry.good, nation), getColumn(area, COL_ICON, 1), number == 0);
    else
        flat::drawJob(entry.job, getColumn(area, COL_ICON, 1), number == 0);
    flat::drawText(getColumn(area, COL_NAME),
                   isWare ? civ::getWareTitle(entry.good) : civ::splitName(_(JOB_NAMES[entry.job])),
                   number == 0 ? flat::TEXT_DIM : flat::TEXT);
    flat::drawText(getColumn(area, COL_NUMBER), helpers::toString(number),
                   number == 0 ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    const InventorySetting state = GetSetting(entry);
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        const bool isSet = state.IsSet(SETTINGS_ORDER[i]);
        const Rect button = getColumn(area, COL_SETTINGS[i], 2);
        flat::drawButton(button, _(getSettingName(SETTINGS_ORDER[i])), isHovered(COL_SETTINGS[i]),
                         isSet ? flat::TEXT : flat::TEXT_DIM);
        // Gesetzt: farbiger Strich unten am Knopf
        if(isSet)
        {
            const Extent size = button.getSize();
            DrawRectangle(Rect(button.getOrigin() + DrawPoint(1, static_cast<int>(size.y) - 4), Extent(size.x - 2u, 3)),
                          getSettingColor(SETTINGS_ORDER[i]));
        }
    }
}

void iwWarehouse::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(isDrag || row >= rows_.size())
        return;
    const Row entry = rows_[row];
    switch(entry.type)
    {
        case RowType::Heading: break;
        case RowType::Reserve:
            if(isInColumn(pos, COL_MINUS))
                ChangeReserve(entry.rank, false);
            else if(isInColumn(pos, COL_PLUS))
                ChangeReserve(entry.rank, true);
            break;
        case RowType::Expedition:
        case RowType::ExplorationExpedition:
            if(isInColumn(pos, COL_EXPEDITION))
                ToggleExpedition(entry.type);
            break;
        case RowType::Ware:
        case RowType::Person:
            for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
            {
                if(!isInColumn(pos, COL_SETTINGS[i]))
                    continue;
                if(entry.type == RowType::Ware)
                    ToggleSetting(entry.good, SETTINGS_ORDER[i]);
                else
                    ToggleSetting(entry.job, SETTINGS_ORDER[i]);
                return;
            }
            if(entry.type == RowType::Ware && pos.x < COL_NUMBER.x)
                iwGuide::Open(gwv_.GetViewer(), entry.good);
            break;
    }
}

std::string iwWarehouse::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    if(row >= rows_.size())
        return "";
    const Row& entry = rows_[row];
    if(entry.type == RowType::Reserve)
        return isInColumn(pos, COL_RESERVE) ? _("Here now / shall stay here") : "";
    if(entry.type != RowType::Ware && entry.type != RowType::Person)
        return "";
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        if(isInColumn(pos, COL_SETTINGS[i]))
            return _(getSettingTooltip(SETTINGS_ORDER[i]));
    }
    if(entry.type == RowType::Ware && pos.x < COL_NUMBER.x)
        return civ::getWareTitle(entry.good) + "\n" + _("Click: who makes and needs it");
    return "";
}

void iwWarehouse::OpenNext()
{
    const std::list<nobBaseWarehouse*>& warehouses =
      gwv_.GetWorld().GetPlayer(warehouse_->GetPlayer()).GetBuildingRegister().GetStorehouses();
    auto it = helpers::find(warehouses, warehouse_);
    if(it == warehouses.end())
        return;
    ++it;
    nobBaseWarehouse* next = it == warehouses.end() ? warehouses.front() : *it;
    const DrawPoint pos = GetPos();
    Close();
    gwv_.MoveToMapPt(next->GetPos());
    WINDOWMANAGER.ReplaceWindow(std::make_unique<iwWarehouse>(gwv_, gcFactory_, next)).SetPos(pos);
}

void iwWarehouse::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_HideEmpty: hideEmpty_ = !hideEmpty_; break;
        case ID_OnlySet: onlySet_ = !onlySet_; break;
        case ID_Details: showBuildingHelp(gwv_.GetViewer(), warehouse_->GetBuildingType()); return;
        case ID_GoTo: gwv_.MoveToMapPt(warehouse_->GetPos()); return;
        case ID_Next: OpenNext(); return;
        case ID_Demolish:
            Close();
            WINDOWMANAGER.Show(std::make_unique<iwDemolishBuilding>(gwv_, warehouse_));
            return;
        default:
            if(ctrl_id >= ID_AllSettings && ctrl_id < ID_AllSettings + SETTINGS_ORDER.size())
                ToggleAll(SETTINGS_ORDER[ctrl_id - ID_AllSettings]);
            else if(ctrl_id >= ID_Category && ctrl_id < ID_Category + NUM_CATEGORIES)
            {
                category_ = ctrl_id - ID_Category;
                GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
            }
            break;
    }
    UpdateRows();
}

void iwWarehouse::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwWarehouse::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ < UPDATE_INTERVAL)
        return;
    lastUpdate_ = now;
    UpdateTitle();
    UpdateRows();
    // Der Befehl ist angekommen: wieder der Zustand des Spiels
    if(pendingExpedition_)
    {
        const RowType type = *pendingExpedition_;
        const auto* harbor = static_cast<const nobHarborBuilding*>(warehouse_);
        const bool isActive =
          type == RowType::Expedition ? harbor->IsExpeditionActive() : harbor->IsExplorationExpeditionActive();
        if(isActive == pendingActive_)
            pendingExpedition_.reset();
    }
}

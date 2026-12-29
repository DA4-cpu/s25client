// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWarehouse.h"
#include "AddonHelperFunctions.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobHarborBuilding.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "dwellingRows.h"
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
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned SIDE_WIDTH = 170;
constexpr unsigned LIST_WIDTH = 490 + 12;
constexpr unsigned WIDE_ROW_HEIGHT = 22;
constexpr unsigned WIDE_LIST_Y = MARGIN + 48;
constexpr unsigned BUTTON_HEIGHT = 26;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 248;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned NARROW_LIST_Y = NARROW_MARGIN + 108;
constexpr unsigned NARROW_BUTTON_HEIGHT = 20;
constexpr unsigned MIN_ROWS = 12;
constexpr unsigned UPDATE_INTERVAL = 300;
constexpr unsigned NUM_WARE_CATEGORIES = helpers::NumEnumValues_v<civ::WareCategory>;
/// Knöpfe links: alle Waren, die Kategorien, die Leute, die Reserve, die Expeditionen
constexpr unsigned PEOPLE = NUM_WARE_CATEGORIES + 1;
constexpr unsigned RESERVE = PEOPLE + 1;
constexpr unsigned EXPEDITIONS = RESERVE + 1;
constexpr unsigned NUM_CATEGORIES = EXPEDITIONS + 1;

constexpr std::array<EInventorySetting, 3> SETTINGS_ORDER = {EInventorySetting::Collect, EInventorySetting::Send,
                                                             EInventorySetting::Stop};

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
} // namespace

iwWarehouse::iwWarehouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobBaseWarehouse* const warehouse)
    : iwFlat(CGI_BUILDING + MapBase::CreateGUIID(warehouse->GetPos()), IngameWindow::posAtMouse,
             FlatWidths{SIDE_WIDTH + LIST_WIDTH + 3u * MARGIN, NARROW_WIDTH},
             civ::getBuildingTitle(warehouse->GetBuildingType()), CGI_WAREHOUSE),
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
    AddButtonColumn(ID_Category, DrawPoint(0, 0), SIDE_WIDTH, categories);

    AddSearch(ID_Search, DrawPoint(0, 0), 246);
    AddFlatButton(ID_HideEmpty, DrawPoint(0, 0), Extent(113, 22), _("Hide empty"),
                  _("Hide what is not here. A search and a setting always show it"));
    AddFlatButton(ID_OnlySet, DrawPoint(0, 0), Extent(113, 22), _("With setting"),
                  _("Only what you set to collect, send out or no entry"));
    // Kopf der Spalten mit den Einstellungen: schaltet sie für alles in der Liste um
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
        AddFlatButton(ID_AllSettings + i, DrawPoint(0, 0), Extent(74, 20), _("All"),
                      std::string(_("For everything in the list.")) + "\n" + _(getSettingTooltip(SETTINGS_ORDER[i])));
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);
    AddFlatButton(ID_Details, DrawPoint(0, 0), Extent(80, BUTTON_HEIGHT), _("Details"),
                  _("Costs, inputs, outputs, tools and duration"));
    AddFlatButton(ID_GoTo, DrawPoint(0, 0), Extent(80, BUTTON_HEIGHT), _("Go to"), _("Go to place"));
    AddFlatButton(ID_Next, DrawPoint(0, 0), Extent(80, BUTTON_HEIGHT), _("Next"), _("Go to next warehouse"));
    AddFlatButton(ID_Demolish, DrawPoint(0, 0), Extent(90, BUTTON_HEIGHT), _("Demolish"), _("Demolish house"));
    UpdateTitle();
    UpdateRows();
    StartLayout();
}

unsigned iwWarehouse::GetNumCategories() const
{
    return hasExpeditions_ ? EXPEDITIONS + 1u : (hasReserve_ ? RESERVE + 1u : PEOPLE + 1u);
}

unsigned iwWarehouse::GetWideHeight() const
{
    // Zwei Zeilen mehr für Waren, die dazukommen
    return WIDE_LIST_Y + (static_cast<unsigned>(rows_.size()) + 2u) * WIDE_ROW_HEIGHT + BUTTON_HEIGHT + 2u * MARGIN;
}

std::optional<unsigned> iwWarehouse::GetNarrowHeight() const
{
    const unsigned numRows = std::max(MIN_ROWS, static_cast<unsigned>(rows_.size()) + 2u);
    return NARROW_LIST_Y + numRows * NARROW_ROW_HEIGHT + 4u + NARROW_BUTTON_HEIGHT + NARROW_MARGIN;
}

void iwWarehouse::Layout(const Extent& size)
{
    std::vector<std::string> tooltips{_("All wares")};
    for(const auto category : helpers::enumRange<civ::WareCategory>())
        tooltips.push_back(_(civ::getCategoryTitle(category)));
    tooltips.push_back(_("People"));
    tooltips.push_back(_("Soldiers in reserve"));
    tooltips.push_back(_("Expeditions"));
    const bool hasDemolish = warehouse_->GetBuildingType() != BuildingType::Headquarters;
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    int listX, headerY;
    unsigned headerHeight;
    if(IsNarrow())
    {
        constexpr int x = NARROW_MARGIN;
        const unsigned width = size.x - 2u * NARROW_MARGIN;
        int y = NARROW_MARGIN;
        Place(ID_Search, DrawPoint(x, y), Extent(width, 20));
        y += 22;
        PlaceRow(ID_HideEmpty, 2, DrawPoint(x, y), width, 18);
        y += 20;
        const unsigned firstRow = (GetNumCategories() + 1u) / 2u;
        PlaceCategories(ID_Category, firstRow, DrawPoint(x, y), width, tooltips);
        y += 24;
        PlaceCategories(ID_Category + firstRow, GetNumCategories() - firstRow, DrawPoint(x, y), width,
                        std::vector<std::string>(tooltips.begin() + firstRow, tooltips.end()));
        y += 24;
        for(const auto category : helpers::enumRange<civ::WareCategory>())
        {
            GetCtrl<ctrlFlatButton>(ID_Category + static_cast<unsigned>(category) + 1u)
              ->SetPicture([this, category](const Rect& area) { DrawCategoryPicture(*guide_, category, area); });
        }
        GetCtrl<ctrlFlatButton>(ID_Category)->SetPicture([](const Rect& area) {
            flat::drawText(area, _("All"), flat::TEXT, NormalFont, FontStyle::AlignH::CENTER);
        });
        const auto setJobPicture = [this](const unsigned category, const Job job) {
            // "this->" ist in Lambdas nötig: Visual Studio meldet sonst C2668 (mehrdeutiger Aufruf)
            this->GetCtrl<ctrlFlatButton>(ID_Category + category)->SetPicture([job](const Rect& area) {
                flat::drawJob(job, area);
            });
        };
        setJobPicture(PEOPLE, Job::Helper);
        setJobPicture(RESERVE, Job::Private);
        GetCtrl<ctrlFlatButton>(ID_Category + EXPEDITIONS)->SetPicture([](const Rect& area) {
            flat::drawWare(GoodType::Boat, area);
        });
        listX = x;
        headerY = y;
        headerHeight = 16;
        const int buttonY = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN + NARROW_BUTTON_HEIGHT);
        // Details, Go to, Next, Demolish
        const unsigned demolishWidth = hasDemolish ? 76u : 0u;
        PlaceRow(ID_Details, 3, DrawPoint(x, buttonY), width - demolishWidth, NARROW_BUTTON_HEIGHT);
        Place(ID_Demolish, DrawPoint(x + static_cast<int>(width - demolishWidth) + 2, buttonY),
              Extent(std::max(2u, demolishWidth) - 2u, NARROW_BUTTON_HEIGHT));
        constexpr int listY = NARROW_LIST_Y;
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        Place(ID_List, DrawPoint(x, listY), Extent(width, static_cast<unsigned>(std::max(0, buttonY - 4 - listY))));
        const auto right = static_cast<int>(list->GetRowWidth());
        for(unsigned i = 0; i < columns_.settings.size(); ++i)
            columns_.settings[i] = {right - static_cast<int>(columns_.settings.size() - i) * 18, 17};
        columns_.number = {columns_.settings.front().x - 40, 36};
        columns_.icon = {2, 18};
        columns_.name = {23, static_cast<unsigned>(columns_.number.x - 25)};
        columns_.plus = {right - 20, 18};
        columns_.reserve = {right - 72, 50};
        columns_.minus = {right - 92, 18};
        columns_.expedition = {right - 56, 54};
        columns_.expeditionState = {0, 0};
    } else
    {
        listX = SIDE_WIDTH + 2 * MARGIN;
        // Breiter gezogen: Der Name bekommt den Platz
        const unsigned listWidth = size.x - SIDE_WIDTH - 3u * MARGIN;
        const unsigned extra = listWidth - std::min(listWidth, LIST_WIDTH);
        const auto shift = static_cast<int>(extra);
        PlaceCategories(ID_Category, NUM_CATEGORIES, DrawPoint(MARGIN, MARGIN), SIDE_WIDTH, tooltips);
        Place(ID_Search, DrawPoint(listX, MARGIN), Extent(246u + extra, 22));
        Place(ID_HideEmpty, DrawPoint(listX + 256 + shift, MARGIN), Extent(113, 22));
        Place(ID_OnlySet, DrawPoint(listX + 373 + shift, MARGIN), Extent(113, 22));
        headerY = MARGIN + 26;
        headerHeight = 20;
        const int buttonY = static_cast<int>(size.y - MARGIN - BUTTON_HEIGHT);
        list->SetRowHeight(WIDE_ROW_HEIGHT);
        Place(ID_List, DrawPoint(listX, WIDE_LIST_Y),
              Extent(listWidth, static_cast<unsigned>(std::max(0, buttonY - static_cast<int>(MARGIN + WIDE_LIST_Y)))));
        const Extent buttonSize(80, BUTTON_HEIGHT);
        Place(ID_Details, DrawPoint(listX, buttonY), buttonSize);
        Place(ID_GoTo, DrawPoint(listX + 84, buttonY), buttonSize);
        Place(ID_Next, DrawPoint(listX + 168, buttonY), buttonSize);
        Place(ID_Demolish, DrawPoint(listX + static_cast<int>(listWidth) - 90, buttonY), Extent(90, BUTTON_HEIGHT));
        columns_.icon = {4, 22};
        columns_.name = {32, 160u + extra};
        columns_.number = {194 + shift, 52};
        columns_.settings = {{{256 + shift, 74}, {334 + shift, 74}, {412 + shift, 74}}};
        columns_.minus = {256 + shift, 24};
        columns_.reserve = {284 + shift, 60};
        columns_.plus = {348 + shift, 24};
        columns_.expeditionState = {212 + shift, 118};
        columns_.expedition = {334 + shift, 152};
    }
    GetCtrl<Window>(ID_Demolish)->SetVisible(hasDemolish);
    for(unsigned i = 0; i < NUM_CATEGORIES; ++i)
        GetCtrl<Window>(ID_Category + i)->SetVisible(i < GetNumCategories());
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        auto* button = GetCtrl<ctrlFlatButton>(ID_AllSettings + i);
        Place(ID_AllSettings + i, DrawPoint(listX + columns_.settings[i].x, headerY),
              Extent(columns_.settings[i].width, headerHeight));
        button->SetFont(IsNarrow() ? SmallFont : NormalFont);
        button->SetText(IsNarrow() ? std::string(_(getSettingName(SETTINGS_ORDER[i]))).substr(0, 1) : _("All"));
    }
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

std::string iwWarehouse::GetPorterText() const
{
    const GameWorldBase& world = gwv_.GetWorld();
    std::string text = std::string(_("Porters")) + " " + helpers::toString(warehouse_->GetPorterCrew()->GetNumHired())
                       + "/" + helpers::toString(civ::getNumPorterPlaces(world, warehouse_->GetBuildingType()));
    const auto waiting = world.GetPlayer(warehouse_->GetPlayer()).GetHaulage().GetWaitingJobs(*warehouse_);
    if(waiting.num > 0)
    {
        const unsigned seconds = waiting.longest / 20u;
        text += ", " + helpers::toString(waiting.num) + " " + _("jobs wait") + " (" + helpers::toString(seconds / 60u)
                + (seconds % 60u < 10u ? ":0" : ":") + helpers::toString(seconds % 60u) + ")";
    }
    return text;
}

std::string iwWarehouse::GetGearText() const
{
    const PorterCrew& crew = *warehouse_->GetPorterCrew();
    const std::vector<GearItem> gear = crew.GetAllGear();
    std::string text = std::string(_("Transport gear")) + " " + helpers::toString(gear.size()) + "/"
                       + helpers::toString(crew.GetNumHired());
    bool isFirst = true;
    for(const civ::TransportGear& kind : civ::getActiveContent().GetTransportGear())
    {
        const auto num =
          std::count_if(gear.begin(), gear.end(), [&kind](const GearItem& item) { return item.ware == kind.ware; });
        if(num == 0)
            continue;
        text += (isFirst ? ": " : ", ") + helpers::toString(num) + " " + civ::getWareTitle(kind.ware);
        isFirst = false;
    }
    // Esel, die im Stall bleiben, weil das Futter fehlt
    const auto numWithout = std::count_if(crew.GetGear().begin(), crew.GetGear().end(),
                                          [&crew](const GearItem& item) { return !crew.IsReady(item); });
    if(numWithout > 0)
        text += " (" + helpers::toString(numWithout) + " " + _("without feed or fuel") + ")";
    return text;
}

bool iwWarehouse::HasSettings(const Row& row) const
{
    return row.type == RowType::Ware
           || (row.type == RowType::Person
               && (isSoldier(row.job) || row.job == Job::PackDonkey || !civ::usesPopulation(gwv_.GetWorld())));
}

void iwWarehouse::AddResidents()
{
    const std::vector<DwellingRow> residents = getDwellingRows(gwv_.GetWorld(), *warehouse_);
    if(residents.empty())
        return;
    // Erst Bewohner und Zufriedenheit, dann die Bedürfnisse
    std::string people, needs, tooltip;
    for(const DwellingRow& row : residents)
    {
        if(row.isHeading)
            continue;
        const std::string text = row.text + (row.barText.empty() ? "" : " " + row.barText);
        std::string& line = row.good != GoodType::Nothing ? needs : people;
        if(row.barWhole > 0)
            line += (line.empty() ? "" : ", ") + text;
        tooltip += (tooltip.empty() ? "" : "\n") + text + (row.note.empty() ? "" : " (" + row.note + ")");
    }
    rows_.push_back({RowType::Heading, people, GoodType::Nothing, Job::Helper, 0u, tooltip});
    rows_.push_back({RowType::Heading, needs, GoodType::Nothing, Job::Helper, 0u, tooltip});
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
    if(category_ == 0 || category_ == PEOPLE)
    {
        AddResidents();
        rows_.push_back({RowType::Heading, GetPorterText()});
        if(!civ::getActiveContent().GetTransportGear().empty())
            rows_.push_back({RowType::Heading, GetGearText()});
    }
    const auto numHeadings = static_cast<int>(rows_.size());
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
            if(!content.IsUsed(job) || isUnusedJob(job) || job == Job::BoatCarrier || job == Job::Porter
               || JOB_NAMES[job].empty() || !civ::matchesSearch(civ::splitName(_(JOB_NAMES[job])), search)
               || !isShown(row, inventory[job]))
                continue;
            rows_.push_back(std::move(row));
        }
        std::sort(rows_.begin() + numHeadings, rows_.end(), [](const Row& lhs, const Row& rhs) {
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
    const auto isItem = [this](const Row& row) { return HasSettings(row); };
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
            return helpers::contains_if(rows_, [&](const Row& row) { return HasSettings(row) && row.job == job; });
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
    const auto isHovered = [&](const flat::Column& column) { return mousePos && flat::isInColumn(*mousePos, column); };
    if(entry.type == RowType::Expedition || entry.type == RowType::ExplorationExpedition)
    {
        const bool isActive = IsExpeditionActive(entry.type);
        const flat::Column& next = columns_.expeditionState.width > 0 ? columns_.expeditionState : columns_.expedition;
        flat::drawText(flat::getColumn(area, {8, static_cast<unsigned>(next.x) - 12u}), entry.heading);
        flat::drawText(flat::getColumn(area, columns_.expeditionState),
                       isActive ? _("in preparation") : _("not started"), isActive ? flat::GOOD : flat::TEXT_DIM);
        flat::drawButton(flat::getColumn(area, columns_.expedition, 2), isActive ? _("Cancel") : _("Start"),
                         isHovered(columns_.expedition));
        return;
    }
    if(entry.type == RowType::Reserve)
    {
        const unsigned claimed = *warehouse_->GetReserveClaimedVisualPointer(entry.rank);
        const unsigned here = *warehouse_->GetReserveAvailablePointer(entry.rank);
        flat::drawJob(entry.job, flat::getColumn(area, columns_.icon, 1));
        flat::drawText(flat::getColumn(area, columns_.name), _(JOB_NAMES[entry.job]));
        flat::drawButton(flat::getColumn(area, columns_.minus, 2), "-", isHovered(columns_.minus),
                         claimed > 0 ? flat::TEXT : flat::TEXT_DIM);
        flat::drawText(flat::getColumn(area, columns_.reserve),
                       helpers::toString(here) + "/" + helpers::toString(claimed),
                       here < claimed ? flat::WARN : flat::TEXT, NormalFont, FontStyle::AlignH::CENTER);
        flat::drawButton(flat::getColumn(area, columns_.plus, 2), "+", isHovered(columns_.plus));
        return;
    }
    const bool isWare = entry.type == RowType::Ware;
    const Inventory& inventory = warehouse_->GetInventory();
    const unsigned number = isWare ? inventory[entry.good] : inventory[entry.job];
    const Nation nation = gwv_.GetWorld().GetPlayer(warehouse_->GetPlayer()).nation;
    if(isWare)
        flat::drawWare(convertShieldToNation(entry.good, nation), flat::getColumn(area, columns_.icon, 1), number == 0);
    else
        flat::drawJob(entry.job, flat::getColumn(area, columns_.icon, 1), number == 0);
    flat::drawText(flat::getColumn(area, columns_.name),
                   isWare ? civ::getWareTitle(entry.good) : civ::splitName(_(JOB_NAMES[entry.job])),
                   number == 0 ? flat::TEXT_DIM : flat::TEXT);
    flat::drawText(flat::getColumn(area, columns_.number), helpers::toString(number),
                   number == 0 ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    if(!HasSettings(entry))
        return;
    const InventorySetting state = GetSetting(entry);
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        const bool isSet = state.IsSet(SETTINGS_ORDER[i]);
        if(IsNarrow())
        {
            // Ein Buchstabe, gesetzt auf farbigem Grund
            const Rect button = flat::getColumn(area, columns_.settings[i], 1);
            const std::string letter = std::string(_(getSettingName(SETTINGS_ORDER[i]))).substr(0, 1);
            flat::drawButton(button, isSet ? "" : letter, isHovered(columns_.settings[i]), flat::TEXT_DIM);
            if(isSet)
                flat::drawBar(button, 1, 1, getSettingColor(SETTINGS_ORDER[i]), letter);
            continue;
        }
        const Rect button = flat::getColumn(area, columns_.settings[i], 2);
        flat::drawButton(button, _(getSettingName(SETTINGS_ORDER[i])), isHovered(columns_.settings[i]),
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
            if(flat::isInColumn(pos, columns_.minus))
                ChangeReserve(entry.rank, false);
            else if(flat::isInColumn(pos, columns_.plus))
                ChangeReserve(entry.rank, true);
            break;
        case RowType::Expedition:
        case RowType::ExplorationExpedition:
            if(flat::isInColumn(pos, columns_.expedition))
                ToggleExpedition(entry.type);
            break;
        case RowType::Ware:
        case RowType::Person:
            for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
            {
                if(!flat::isInColumn(pos, columns_.settings[i]) || !HasSettings(entry))
                    continue;
                if(entry.type == RowType::Ware)
                    ToggleSetting(entry.good, SETTINGS_ORDER[i]);
                else
                    ToggleSetting(entry.job, SETTINGS_ORDER[i]);
                return;
            }
            if(entry.type == RowType::Ware && pos.x < columns_.number.x)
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
        return flat::isInColumn(pos, columns_.reserve) ? _("Here now / shall stay here") : "";
    if(entry.type == RowType::Heading)
        return entry.tooltip;
    if(!HasSettings(entry))
        return "";
    for(unsigned i = 0; i < SETTINGS_ORDER.size(); ++i)
    {
        if(flat::isInColumn(pos, columns_.settings[i]))
            return _(getSettingTooltip(SETTINGS_ORDER[i]));
    }
    if(entry.type == RowType::Ware && pos.x < columns_.number.x)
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
    UpdateLayout();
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
    // Es kamen Waren dazu, für die der Platz nicht reicht
    if(rows_.size() > GetCtrl<ctrlRowList>(ID_List)->GetNumVisibleRows())
        UpdateLayout();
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

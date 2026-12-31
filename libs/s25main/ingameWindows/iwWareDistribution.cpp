// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWareDistribution.h"
#include "EconomySnapshot.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "civ/Population.h"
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
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned SIDE_WIDTH = 160;
constexpr unsigned WIDE_ROW_HEIGHT = 20;
constexpr unsigned WIDE_LIST_Y = MARGIN + 50;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 268;
/// Breite einer Zeile darin: ohne Ränder und Bildlaufleiste
constexpr int NARROW_ROW_WIDTH = 248;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned DETAIL_HEIGHT = 88;
constexpr unsigned UPDATE_INTERVAL = 500;
/// Alle, 8 Kategorien (ohne Wissensmedien, sie gehören nicht zur Gesamtverteilung), Land und Leute
constexpr unsigned NUM_WARE_CATEGORIES = static_cast<unsigned>(civ::WareCategory::Knowledge);
constexpr unsigned NUM_CATEGORIES = NUM_WARE_CATEGORIES + 2;
constexpr unsigned LAND_AND_PEOPLE = NUM_CATEGORIES - 1;

/// Breite der Liste in der breiten Fassung: alle Spalten und die Bildlaufleiste
constexpr unsigned LIST_WIDTH = 752 + 12;

enum
{
    ID_Search = 1,
    ID_Help,
    ID_List,
    /// Knöpfe der Einzelheiten in der schmalen Fassung
    ID_DetailGuide,
    ID_DetailMode,
    ID_DetailMinus,
    ID_DetailPlus,
    ID_DetailState,
    ID_Group,
    ID_Player,
    ID_Filter = 12,
    ID_Header = 24,
    ID_HeaderMode = ID_Header + iwWareDistribution::NUM_SORT_COLUMNS,
    ID_HeaderOrder,
    ID_HeaderState,
    ID_Category = 40
};

using civ::formatWorth;
} // namespace

iwWareDistribution::iwWareDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    : iwFlat(CGI_TOOLS, FlatWidths{SIDE_WIDTH + LIST_WIDTH + 3u * MARGIN, NARROW_WIDTH}, _("Ware distribution")),
      gwv_(gwv), gcFactory_(gcFactory), guide_(getWareGuide(gwv.GetWorld())), isReplay_(GAMECLIENT.IsReplayModeOn())
{
    // Every ware a building of the game data makes
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const GoodType good : civ::getBuildingProducts(gwv.GetWorld(), bld).products)
        {
            if(good != GoodType::Nothing && !helpers::contains(wares_, good))
                wares_.push_back(good);
        }
    }
    // In der Reihenfolge des Nachschlagewerks: nach Kategorie, darin nach Name (Werkzeuge nach Art)
    const std::vector<GoodType>& order = guide_->GetWares();
    std::sort(wares_.begin(), wares_.end(), [&order](const GoodType lhs, const GoodType rhs) {
        return std::find(order.begin(), order.end(), lhs) < std::find(order.begin(), order.end(), rhs);
    });

    AddSearch(ID_Search, DrawPoint(0, 0), 150);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("Available"), gettext_noop("Wares you have or one of your buildings can make")},
       {gettext_noop("All"), gettext_noop("All wares, also those nobody can make here")},
       {gettext_noop("Needed"), gettext_noop("At least twice as much is needed as there is")},
       {gettext_noop("Surplus"), gettext_noop("More than enough, buildings stop making it")},
       {gettext_noop("Set by me"), gettext_noop("Need or stop set by you, or ordered by you")},
       {gettext_noop("Not made"), gettext_noop("None of your buildings can make it")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(86, 22), _(filters[i].first), _(filters[i].second));
    AddFlatButton(ID_Help, DrawPoint(0, 0), Extent(24, 22), "?", _("Help"));
    AddFlatButton(ID_Group, DrawPoint(0, 0), Extent(46, 22), _("Tags"),
                  _("Wares that replace each other are shown as one row, for example Fibers. Click the row to see its "
                    "wares"));

    std::vector<std::string> categories{_("All wares")};
    for(unsigned i = 0; i < NUM_WARE_CATEGORIES; ++i)
        categories.push_back(_(civ::getCategoryTitle(static_cast<civ::WareCategory>(i))));
    categories.push_back(_("Land and people"));
    AddButtonColumn(ID_Category, DrawPoint(0, 0), SIDE_WIDTH, categories);
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), SIDE_WIDTH, gwv);

    // Spaltenüberschriften, die ersten sortieren
    const std::array<std::pair<const char*, const char*>, NUM_SORT_COLUMNS> headers = {
      {{gettext_noop("Ware"), gettext_noop("Sort by name")},
       {gettext_noop("Stock"), gettext_noop("How many you have. Click: sort")},
       {gettext_noop("Free"),
        gettext_noop("In the warehouses and on the way there, minus what is already requested. Negative: so many are "
                     "missing right now. Click: sort")},
       {gettext_noop("Worth"),
        gettext_noop("What one piece is worth now, in minutes of work. Point at a ware to see why. Click: sort")},
       {gettext_noop("Needed"),
        gettext_noop("Needed compared to available in the next 10 minutes. x1: balanced, x4: four times as much is "
                     "needed, x0.10: nobody needs it. Click: sort")},
       {gettext_noop("Shortage"),
        gettext_noop("What everything is worth that is missing in the next 10 minutes: missing pieces x worth of one "
                     "piece. The highest number is the most expensive gap in your economy. Click: sort")}}};
    for(unsigned i = 0; i < NUM_SORT_COLUMNS; ++i)
        AddFlatButton(ID_Header + i, DrawPoint(0, 0), Extent(50, 20), _(headers[i].first), _(headers[i].second));
    AddFlatButton(ID_HeaderMode, DrawPoint(0, 0), Extent(24, 20), "A/M", _("Need automatic (A) or set by you (M)"))
      ->SetEnabled(false);
    AddFlatButton(ID_HeaderOrder, DrawPoint(0, 0), Extent(50, 20), _("Order"), _("Ordered wares are made first"))
      ->SetEnabled(false);
    AddFlatButton(ID_HeaderState, DrawPoint(0, 0), Extent(50, 20), _("Production"))->SetEnabled(false);
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);

    AddFlatButton(ID_DetailGuide, DrawPoint(0, 0), Extent(60, 18), _("Details"), _("Who makes and needs it"));
    AddFlatButton(
      ID_DetailMode, DrawPoint(0, 0), Extent(60, 18), "",
      _("Need: how much is needed compared to what there is. Automatic, or set by you. Click or drag the bar "
        "in the list to set it"));
    AddFlatButton(ID_DetailMinus, DrawPoint(0, 0), Extent(18, 18), "-", _("Order wares. They are made first"));
    AddFlatButton(ID_DetailPlus, DrawPoint(0, 0), Extent(18, 18), "+", _("Order wares. They are made first"));
    AddFlatButton(ID_DetailState, DrawPoint(0, 0), Extent(60, 18), "",
                  _("A: stops by itself when there is a surplus. M: set by you. Click: change"));
    StartLayout();
}

unsigned iwWareDistribution::GetWideHeight() const
{
    // Alle Waren des Filters mit ihren Überschriften, Land und Leute, dazu zwei Zeilen für Waren, die dazukommen
    unsigned numRows = 2u + 1u + NUM_SPECIALS;
    std::optional<civ::WareCategory> last;
    for(const GoodType good : wares_)
    {
        if(!IsShown(good))
            continue;
        numRows += last != guide_->GetCategory(good) ? 2u : 1u;
        last = guide_->GetCategory(good);
    }
    return WIDE_LIST_Y + numRows * WIDE_ROW_HEIGHT + MARGIN;
}

void iwWareDistribution::Layout(const Extent& size)
{
    std::vector<std::string> tooltips{_("All wares")};
    for(unsigned i = 0; i < NUM_WARE_CATEGORIES; ++i)
        tooltips.push_back(_(civ::getCategoryTitle(static_cast<civ::WareCategory>(i))));
    tooltips.push_back(_("Land and people"));
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    columns_ = Columns();
    detailArea_.reset();
    int listX, headerY;
    unsigned headerHeight;
    const glFont* headerFont;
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
        Place(ID_Search, DrawPoint(x, y), Extent(width - 66u, 20));
        Place(ID_Group, DrawPoint(x + static_cast<int>(width) - 64, y), Extent(42, 20));
        Place(ID_Help, DrawPoint(x + static_cast<int>(width) - 20, y), Extent(20, 20));
        y += 22;
        constexpr unsigned filtersPerRow = NUM_FILTERS / 2u;
        PlaceRow(ID_Filter, filtersPerRow, DrawPoint(x, y), width, 18);
        y += 20;
        PlaceRow(ID_Filter + filtersPerRow, NUM_FILTERS - filtersPerRow, DrawPoint(x, y), width, 18);
        y += 20;
        y += static_cast<int>(PlaceCategories(ID_Category, NUM_CATEGORIES, DrawPoint(x, y), width, tooltips)) + 2;
        for(unsigned i = 0; i < NUM_WARE_CATEGORIES; ++i)
        {
            GetCtrl<ctrlFlatButton>(ID_Category + i + 1u)->SetPicture([this, i](const Rect& area) {
                DrawCategoryPicture(*guide_, static_cast<civ::WareCategory>(i), area);
            });
        }
        GetCtrl<ctrlFlatButton>(ID_Category)->SetPicture([](const Rect& area) {
            // Etwas breiter als das Bild, sonst würde der Text gekürzt
            flat::drawText(Rect(area.getOrigin() - DrawPoint(4, 0), area.getSize() + Extent(8, 0)), _("All"),
                           flat::TEXT, NormalFont, FontStyle::AlignH::CENTER);
        });
        // Das Symbol der Bauhilfe für einen großen Bauplatz
        GetCtrl<ctrlFlatButton>(ID_Category + LAND_AND_PEOPLE)->SetPicture([](const Rect& area) {
            flat::drawMapImage(53, area);
        });
        listX = x;
        headerY = y;
        headerHeight = 16;
        headerFont = SmallFont;
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        const int bottom = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN)
                           - (HasDetails() ? static_cast<int>(DETAIL_HEIGHT) + 4 : 0);
        const int listY = headerY + static_cast<int>(headerHeight) + 2;
        Place(ID_List, DrawPoint(x, listY), Extent(width, static_cast<unsigned>(std::max(0, bottom - listY))));
        // Von rechts: Produktion, Bedarf, Bestand. Der Name bekommt den Rest. Zieht der Spieler das Fenster breiter,
        // kommen erst „Shortage“, dann „Free“ und „Worth“ dazu, und der Balken wird länger
        const auto right = static_cast<int>(list->GetRowWidth());
        const int extra = std::max(0, right - NARROW_ROW_WIDTH);
        const bool showShortage = extra >= 40, showFree = extra >= 105, showWorth = extra >= 165;
        columns_.state = {right - 18, 17};
        int needRight = columns_.state.x - 4;
        if(showShortage)
        {
            needRight -= 50;
            columns_.shortage = {needRight + 3, 47};
        }
        const unsigned needWidth = 50u + (showWorth ? std::min(80u, static_cast<unsigned>(extra) - 165u) / 2u : 0u);
        columns_.need = {needRight - static_cast<int>(needWidth), needWidth};
        int numberX = columns_.need.x;
        if(showWorth)
        {
            numberX -= 45;
            columns_.worth = {numberX, 42};
        }
        if(showFree)
        {
            numberX -= 45;
            columns_.free = {numberX, 42};
        }
        columns_.stock = {numberX - 43, 40};
        columns_.icon = {2, 18};
        columns_.name = {23, static_cast<unsigned>(columns_.stock.x - 25)};
        if(HasDetails())
        {
            const int top = bottom + 4;
            detailArea_ = Rect(DrawPoint(x, top), Extent(width, DETAIL_HEIGHT));
            const int detailRight = x + static_cast<int>(width) - 4;
            Place(ID_DetailGuide, DrawPoint(detailRight - 58, top + 4), Extent(58, 18));
            Place(ID_DetailMode, DrawPoint(x + 58, top + 44), Extent(static_cast<unsigned>(detailRight - x) - 58u, 18));
            Place(ID_DetailMinus, DrawPoint(x + 58, top + 65), Extent(18, 18));
            Place(ID_DetailPlus, DrawPoint(x + 108, top + 65), Extent(18, 18));
            Place(ID_DetailState, DrawPoint(x + 132, top + 65),
                  Extent(static_cast<unsigned>(detailRight - x) - 132u, 18));
        }
    } else
    {
        listX = SIDE_WIDTH + 2 * MARGIN;
        const unsigned listWidth = size.x - SIDE_WIDTH - 3u * MARGIN;
        // Zusätzliche Breite: erst Name und Balken, dann die Spalte der Produktion
        const unsigned extra = listWidth - std::min(listWidth, LIST_WIDTH);
        const unsigned extraName = extra * 2u / 5u, extraNeed = extra * 2u / 5u;
        const unsigned searchWidth = 130u + extra / 4u;
        Place(ID_Search, DrawPoint(listX, MARGIN), Extent(searchWidth, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(listX + static_cast<int>(searchWidth) + 6, MARGIN),
                 listWidth - searchWidth - 6u - 78u, 22);
        Place(ID_Group, DrawPoint(listX + static_cast<int>(listWidth) - 74, MARGIN), Extent(46, 22));
        Place(ID_Help, DrawPoint(listX + static_cast<int>(listWidth) - 24, MARGIN), Extent(24, 22));
        PlaceCategories(ID_Category, NUM_CATEGORIES, DrawPoint(MARGIN, MARGIN), SIDE_WIDTH, tooltips);
        PlacePlayerSelector(DrawPoint(MARGIN, static_cast<int>(size.y) - 30), SIDE_WIDTH);
        headerY = MARGIN + 28;
        headerHeight = 20;
        headerFont = NormalFont;
        list->SetRowHeight(WIDE_ROW_HEIGHT);
        Place(ID_List, DrawPoint(listX, WIDE_LIST_Y),
              Extent(listWidth, size.y - std::min(size.y, WIDE_LIST_Y + MARGIN)));
        const auto afterName = static_cast<int>(extraName);
        const int afterNeed = afterName + static_cast<int>(extraNeed);
        columns_.icon = {4, 22};
        columns_.name = {30, 150u + extraName};
        columns_.stock = {182 + afterName, 48};
        columns_.free = {232 + afterName, 52};
        columns_.worth = {286 + afterName, 50};
        columns_.need = {342 + afterName, 110u + extraNeed};
        columns_.shortage = {456 + afterNeed, 58};
        columns_.mode = {520 + afterNeed, 24};
        columns_.orderMinus = {551 + afterNeed, 18};
        columns_.orders = {570 + afterNeed, 30};
        columns_.orderPlus = {601 + afterNeed, 18};
        columns_.state = {626 + afterNeed, 124u + (extra - extraName - extraNeed)};
    }
    if(!detailArea_)
    {
        for(const unsigned id : {ID_DetailGuide, ID_DetailMode, ID_DetailMinus, ID_DetailPlus, ID_DetailState})
            Hide(id);
    } else if(areSoldiersSelected_)
    {
        // Soldaten lassen sich nur bestellen
        for(const unsigned id : {ID_DetailGuide, ID_DetailMode, ID_DetailState})
            Hide(id);
    }
    // Überschriften über ihren Spalten
    const auto placeHeader = [&](const unsigned id, const flat::Column& column) {
        if(column.width == 0)
        {
            Hide(id);
            return;
        }
        Place(id, DrawPoint(listX + column.x, headerY), Extent(column.width, headerHeight));
        // "this->" ist in Lambdas nötig: Visual Studio meldet sonst C2668 (mehrdeutiger Aufruf)
        this->GetCtrl<ctrlFlatButton>(id)->SetFont(headerFont);
    };
    placeHeader(ID_Header, {0, static_cast<unsigned>(columns_.name.x) + columns_.name.width});
    placeHeader(ID_Header + 1, columns_.stock);
    placeHeader(ID_Header + 2, columns_.free);
    placeHeader(ID_Header + 3, columns_.worth);
    placeHeader(ID_Header + 4, columns_.need);
    placeHeader(ID_Header + 5, columns_.shortage);
    placeHeader(ID_HeaderMode, columns_.mode);
    placeHeader(ID_HeaderOrder,
                {columns_.orderMinus.x, columns_.orderPlus.width == 0 ?
                                          0u :
                                          static_cast<unsigned>(columns_.orderPlus.x) + columns_.orderPlus.width
                                            - static_cast<unsigned>(columns_.orderMinus.x)});
    placeHeader(ID_HeaderState, IsNarrow() ? flat::Column() : columns_.state);
    UpdateRows();
}

void iwWareDistribution::SelectWare(const GoodType good)
{
    if(good == selected_ && !areSoldiersSelected_)
        return;
    selected_ = good;
    areSoldiersSelected_ = false;
    if(IsNarrow())
        Layout(GetIwSize());
}

void iwWareDistribution::SelectSoldiers(const bool select)
{
    selected_ = GoodType::Nothing;
    areSoldiersSelected_ = select && CanOrderSoldiers();
    if(IsNarrow())
        Layout(GetIwSize());
}

bool iwWareDistribution::CanOrderSoldiers() const
{
    return civ::usesPopulation(gwv_.GetWorld());
}

std::string iwWareDistribution::DescribeSoldierOrders() const
{
    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const unsigned orders = distribution.GetSoldierOrders();
    if(orders == 0)
        return "";
    std::string text = std::string(_("Ordered:")) + " " + helpers::toString(orders);
    // Mitbestellt, je Ware
    std::string wares;
    bool isMissing = false;
    const EconomySnapshot& snapshot = guide_->GetSnapshot(player);
    for(const std::vector<GoodType>& entry : civ::getActiveContent().GetRecruitmentWares())
    {
        unsigned stock = 0;
        for(const GoodType good : entry)
        {
            stock += snapshot.inWarehouses[good];
            if(const unsigned num = distribution.GetOrdersForSoldiers(good))
                wares += (wares.empty() ? "" : ", ") + helpers::toString(num) + " " + civ::getWareTitle(good);
        }
        isMissing |= stock == 0;
    }
    if(!wares.empty())
        text += "\n" + std::string(_("Ordered with them:")) + " " + wares;
    const civ::Population& population = player.GetPopulation();
    if(population.GetNumSoldiers() >= population.GetNumSoldierPlaces())
        text += std::string("\n") + _("They wait for a free place. A new military building brings more places");
    else if(isMissing)
        text += std::string("\n") + _("They wait for their weapons and beer");
    else
        text += std::string("\n") + _("They wait for a settler without work");
    return text;
}

bool iwWareDistribution::IsShown(const GoodType good) const
{
    if(!guide_->Matches(good, GetCtrl<ctrlSearch>(ID_Search)->GetText()))
        return false;
    if(category_ == LAND_AND_PEOPLE)
        return false;
    if(category_ > 0 && !guide_->IsIn(good, static_cast<civ::WareCategory>(category_ - 1u)))
        return false;
    const civ::WareDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    const civ::WareDistState state = distribution.GetState(good);
    switch(filter_)
    {
        case Filter::Available:
            return gwv_.GetShownPlayer().GetInventory()[good] > 0
                   || (state != civ::WareDistState::NoBuilding && state != civ::WareDistState::NotPossible);
        case Filter::All: return true;
        case Filter::Needed: return civ::getNeedLevel(distribution.GetScarcity(good)) == civ::NeedLevel::High;
        case Filter::Surplus:
            return state == civ::WareDistState::Surplus
                   || (state == civ::WareDistState::NotNeeded && gwv_.GetShownPlayer().GetInventory()[good] > 0);
        case Filter::SetByPlayer: return !setting.autoValue || !setting.autoPause || distribution.GetOrders(good) > 0;
        case Filter::NotMade:
            return state == civ::WareDistState::NoBuilding || state == civ::WareDistState::NotPossible;
    }
    return true;
}

bool iwWareDistribution::IsEditable() const
{
    return !isReplay_ && gwv_.GetShownPlayerId() == gwv_.GetPlayerId();
}

void iwWareDistribution::OnShownPlayerChanged()
{
    UpdateRows();
}

iwWareDistribution::SpecialValues iwWareDistribution::GetSpecialValues(const Special special) const
{
    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    SpecialValues result;
    const auto setValue = [&result](const civ::ValueEntry& value) {
        result.worth = value.GetWorth();
        result.scarcity = value.scarcity.Get();
    };
    const auto addLine = [&result](const std::string& text, const std::string& number) {
        result.tooltip += "\n" + text + " " + number;
    };
    const auto setPlace = [&](const civ::PlaceSize size, const char* name) {
        result.title = name;
        setValue(worths.GetPlace(size));
        result.stock = result.free = worths.GetFreePlaces(size);
        result.missing = static_cast<civ::Amount>(worths.GetMissingPlaces(size)) * civ::AMOUNT_UNIT;
        addLine(_("So many fit into your land at the same time:"), helpers::toString(result.stock));
        // Die Bauhilfe des Spiels zeigt mehr Symbole: Ein Gebäude nimmt den Knoten daneben den Platz
        addLine(_("Points where you can build one now:"), helpers::toString(worths.GetPlaceNodes(size)));
    };
    const bool hasPopulation = civ::usesPopulation(gwv_.GetWorld());
    const civ::PopulationBalance& balance = guide_->GetPopulationBalance(player);
    const civ::Population& population = player.GetPopulation();
    switch(special)
    {
        case Special::Settler:
            setValue(worths.GetWorker());
            if(!hasPopulation)
            {
                result.title = _("Helpers without work");
                result.stock = result.free = player.GetInventory()[Job::Helper];
                break;
            }
            result.title = _("Settlers");
            result.stock = population.GetNumSettlers();
            result.free = static_cast<int64_t>(balance.freeSettlers) - balance.openJobs;
            result.missing = balance.GetSettlersNeeded() - balance.GetSettlersAvailable();
            result.comes = balance.births > 0;
            result.production = "+" + civ::formatHundredths(balance.births / 10u * 10u) + " " + _("in 10 min");
            addLine(_("All settlers except soldiers:"), helpers::toString(result.stock));
            addLine(_("Without work, for any job:"), helpers::toString(balance.freeSettlers));
            addLine(_("Open jobs now:"), helpers::toString(balance.openJobs));
            addLine(_("Jobs at the building sites:"), helpers::toString(balance.siteJobs));
            addLine(_("Soldiers to recruit now:"), helpers::toString(balance.recruits));
            addLine(_("New settlers in the next 10 minutes:"), civ::formatHundredths(balance.births / 10u * 10u));
            break;
        case Special::Bed:
            setValue(worths.GetBed());
            result.title = _("Living space");
            result.stock = population.GetNumBeds();
            result.free = static_cast<int64_t>(balance.freeBeds) - balance.withoutBed;
            result.missing = balance.GetBedsNeeded() - balance.GetBedsAvailable();
            result.comes = balance.siteBeds > 0;
            result.production = "+" + helpers::toString(balance.siteBeds) + " " + _("being built");
            addLine(_("Beds in all homes:"), helpers::toString(result.stock));
            addLine(_("Free beds:"), helpers::toString(balance.freeBeds));
            addLine(_("Beds in homes being built:"), helpers::toString(balance.siteBeds));
            addLine(_("Settlers without a bed:"), helpers::toString(balance.withoutBed));
            addLine(_("New settlers in the next 10 minutes:"), civ::formatHundredths(balance.births / 10u * 10u));
            break;
        case Special::Soldier:
        {
            setValue(worths.GetSoldier());
            result.title = _("Soldiers");
            const EconomySnapshot& snapshot = guide_->GetSnapshot(player);
            unsigned inWarehouses = 0;
            for(const Job job : SOLDIER_JOBS)
            {
                result.stock += player.GetInventory()[job];
                inWarehouses += snapshot.inWarehousesPeople[job];
            }
            result.free = static_cast<int64_t>(inWarehouses) - snapshot.openSoldiers;
            result.missing = (static_cast<civ::Amount>(snapshot.openSoldiers) + civ::SOLDIER_RESERVE - inWarehouses)
                             * civ::AMOUNT_UNIT;
            addLine(_("All soldiers:"), helpers::toString(result.stock));
            addLine(_("In warehouses:"), helpers::toString(inWarehouses));
            addLine(_("Requested by military buildings:"), helpers::toString(snapshot.openSoldiers));
            if(hasPopulation)
            {
                result.comes = balance.recruits > 0;
                result.production = "+" + helpers::toString(balance.recruits) + " " + _("to recruit");
                addLine(_("Places for soldiers:"), helpers::toString(population.GetNumSoldierPlaces()));
                addLine(_("Can be recruited now:"), helpers::toString(balance.recruits));
                if(const std::string orders = DescribeSoldierOrders(); !orders.empty())
                    result.tooltip += "\n" + orders;
            }
            break;
        }
        case Special::PlaceSmall: setPlace(civ::PlaceSize::Small, _("Small plots")); break;
        case Special::PlaceMedium: setPlace(civ::PlaceSize::Medium, _("Medium plots")); break;
        case Special::PlaceLarge: setPlace(civ::PlaceSize::Large, _("Large plots")); break;
        case Special::PlaceMine: setPlace(civ::PlaceSize::Mine, _("Mine plots")); break;
    }
    result.tooltip = result.title + result.tooltip + "\n" + _("Needed:") + " " + civ::formatScarcity(result.scarcity)
                     + "\n" + _("Worth:") + " " + formatWorth(result.worth);
    switch(special)
    {
        case Special::Settler:
            if(hasPopulation)
                result.tooltip += " (" + std::string(_("food of a new settler and a bed")) + ")";
            break;
        case Special::Bed: result.tooltip += " (" + std::string(_("part of the cheapest house")) + ")"; break;
        case Special::Soldier:
            result.tooltip += " (" + std::string(_("food of a settler and his weapons")) + ")";
            break;
        default: result.tooltip += " (" + std::string(_("part of a military building that gets new land")) + ")"; break;
    }
    if(result.missing > 0)
    {
        result.tooltip += "\n" + std::string(_("Missing in the next 10 min:")) + " "
                          + civ::formatHundredths(static_cast<unsigned>(result.missing / 10 * 10)) + " x "
                          + formatWorth(result.worth) + " = " + civ::formatShortage(result.GetShortage()) + " "
                          + _("worth");
    }
    return result;
}

bool iwWareDistribution::IsShown(const Special special) const
{
    if(category_ != 0 && category_ != LAND_AND_PEOPLE)
        return false;
    if(special == Special::Bed && !civ::usesPopulation(gwv_.GetWorld()))
        return false;
    const SpecialValues values = GetSpecialValues(special);
    if(!civ::matchesSearch(values.title + " " + _("Land and people") + " settlers workers helpers beds homes houses",
                           GetCtrl<ctrlSearch>(ID_Search)->GetText()))
        return false;
    switch(filter_)
    {
        case Filter::Available:
        case Filter::All: return true;
        case Filter::Needed: return civ::getNeedLevel(values.scarcity) == civ::NeedLevel::High;
        case Filter::Surplus: return civ::getNeedLevel(values.scarcity) == civ::NeedLevel::Low;
        case Filter::SetByPlayer:
            return special == Special::Soldier && gwv_.GetShownPlayer().GetWareDistribution().GetSoldierOrders() > 0;
        case Filter::NotMade: return false;
    }
    return true;
}

void iwWareDistribution::UpdateRows()
{
    CheckButton(ID_Category, NUM_CATEGORIES, category_);
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    for(unsigned i = 0; i < NUM_SORT_COLUMNS; ++i)
    {
        const bool isSorted = i == static_cast<unsigned>(sortColumn_);
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetChecked(isSorted);
        GetCtrl<ctrlFlatButton>(ID_Header + i)->SetSortArrow(isSorted, sortDescending_);
    }

    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const bool isGrouped = SETTINGS.groupWares.wareDistribution;
    GetCtrl<ctrlFlatButton>(ID_Group)->SetChecked(isGrouped);
    rows_.clear();
    {
        std::vector<Special> specials;
        for(unsigned i = 0; i < NUM_SPECIALS; ++i)
        {
            if(IsShown(static_cast<Special>(i)))
                specials.push_back(static_cast<Special>(i));
        }
        std::vector<GoodType> shown;
        for(const GoodType good : wares_)
        {
            if(IsShown(good))
                shown.push_back(good);
        }
        // Die Gruppen dieser Waren, dahinter die aufgeklappten Waren. Die übrigen Zeilen zeigen dann nur den Rest
        const std::vector<unsigned> groups = isGrouped ? guide_->FindGroupsOf(shown) : std::vector<unsigned>();
        const auto addGroupRows = [this, shown](const unsigned group) {
            rows_.push_back({"", GoodType::Nothing, std::nullopt, group});
            if(!helpers::contains(expandedGroups_, group))
                return;
            for(const GoodType good : guide_->GetGroups()[group].wares)
            {
                if(helpers::contains(shown, good))
                    rows_.push_back({"", good, std::nullopt, std::nullopt, true});
            }
        };
        if(isGrouped)
        {
            helpers::erase_if(shown, [&](const GoodType good) { return guide_->IsCoveredByGroup(player, good); });
        }
        if(sortColumn_ == Column::Name && !sortDescending_)
        {
            if(!specials.empty() && category_ == 0)
                rows_.push_back({_("Land and people")});
            for(const Special special : specials)
                rows_.push_back({"", GoodType::Nothing, special});
            if(!groups.empty())
                rows_.push_back({_("Groups")});
            for(const unsigned group : groups)
                addGroupRows(group);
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
            // Gruppen und einzelne Waren gemischt
            struct Entry
            {
                std::string title;
                int64_t value;
                std::optional<unsigned> group;
                GoodType good;
                std::optional<Special> special = std::nullopt;
            };
            std::vector<Entry> entries;
            for(const unsigned group : groups)
            {
                const civ::WareNumbers values = guide_->CalcGroupValues(player, group);
                const int64_t value = sortColumn_ == Column::Stock    ? values.stock :
                                      sortColumn_ == Column::Free     ? values.free :
                                      sortColumn_ == Column::Worth    ? values.worth :
                                      sortColumn_ == Column::Shortage ? values.GetShortage() :
                                                                        values.scarcity;
                entries.push_back({guide_->GetGroups()[group].title, value, group, GoodType::Nothing});
            }
            for(const Special special : specials)
            {
                const SpecialValues values = GetSpecialValues(special);
                const int64_t value = sortColumn_ == Column::Stock    ? values.stock :
                                      sortColumn_ == Column::Free     ? values.free * civ::AMOUNT_UNIT :
                                      sortColumn_ == Column::Worth    ? values.worth :
                                      sortColumn_ == Column::Shortage ? values.GetShortage() :
                                                                        values.scarcity;
                entries.push_back({values.title, value, std::nullopt, GoodType::Nothing, special});
            }
            for(const GoodType good : shown)
            {
                const int64_t value = sortColumn_ == Column::Stock    ? player.GetInventory()[good] :
                                      sortColumn_ == Column::Free     ? distribution.GetNumber(good) :
                                      sortColumn_ == Column::Worth    ? distribution.GetWorths().GetWorth(good) :
                                      sortColumn_ == Column::Shortage ? guide_->CalcValues(player, good).GetShortage() :
                                                                        distribution.GetScarcity(good);
                entries.push_back({civ::getWareTitle(good), value, std::nullopt, good});
            }
            std::stable_sort(entries.begin(), entries.end(), [&](const Entry& lhs, const Entry& rhs) {
                if(sortColumn_ == Column::Name)
                    return sortDescending_ ? lhs.title > rhs.title : lhs.title < rhs.title;
                return sortDescending_ ? lhs.value > rhs.value : lhs.value < rhs.value;
            });
            for(const Entry& entry : entries)
            {
                if(entry.group)
                    addGroupRows(*entry.group);
                else if(entry.special)
                    rows_.push_back({"", GoodType::Nothing, entry.special});
                else
                    rows_.push_back({"", entry.good});
            }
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

std::vector<std::string> iwWareDistribution::GetSpecialTexts() const
{
    std::vector<std::string> result;
    for(const Row& row : rows_)
    {
        if(!row.special)
            continue;
        const SpecialValues values = GetSpecialValues(*row.special);
        result.push_back(values.title + " " + std::to_string(values.stock) + " " + std::to_string(values.free) + " "
                         + civ::formatScarcity(values.scarcity) + " " + values.production);
    }
    return result;
}

std::vector<std::string> iwWareDistribution::GetShownGroups() const
{
    std::vector<std::string> result;
    for(const Row& row : rows_)
    {
        if(row.group)
            result.push_back(guide_->GetGroups()[*row.group].title);
    }
    return result;
}

void iwWareDistribution::ToggleGroup(const std::string& title)
{
    for(unsigned i = 0; i < guide_->GetGroups().size(); ++i)
    {
        if(guide_->GetGroups()[i].title == title)
            ToggleGroup(i);
    }
}

void iwWareDistribution::ToggleGroup(const unsigned group)
{
    if(helpers::contains(expandedGroups_, group))
        helpers::erase(expandedGroups_, group);
    else
        expandedGroups_.push_back(group);
    UpdateRows();
}

void iwWareDistribution::SetFilter(const Filter filter)
{
    filter_ = filter;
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
    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    RowTexts result;
    result.stock = helpers::toString(player.GetInventory()[good]);
    result.free = std::to_string(civ::toWholePieces(distribution.GetNumber(good)));
    result.worth = formatWorth(distribution.GetWorths().GetWorth(good));
    // An keinem Platz seiner Gebäude möglich: kein Wert (F-204 „Wert nach Bedarf“). Ohne Gebäude steht der Bedarf
    // trotzdem da: Der Spieler sieht, wofür er eins braucht
    const bool hasNeed = !setting.autoValue || distribution.GetState(good) != civ::WareDistState::NotPossible;
    result.need = hasNeed ? civ::formatScarcity(distribution.GetScarcity(good)) : "-";
    result.shortage = hasNeed ? civ::formatShortage(guide_->CalcValues(player, good).GetShortage()) : "-";
    result.mode = setting.autoValue ? "A" : "M";
    result.orders = helpers::toString(distribution.GetOrders(good));
    if(!setting.autoPause)
    {
        result.state = setting.paused ? _("M: stopped") : _("M: running");
        result.stateText = setting.paused ? _("stopped by you") : _("runs, set by you");
        result.stateColor = flat::MANUAL;
        return result;
    }
    switch(distribution.GetState(good))
    {
        case civ::WareDistState::Surplus:
            result.state = _("A: surplus");
            result.stateText = _("stopped by itself, there is a surplus");
            result.stateColor = flat::GOOD;
            break;
        case civ::WareDistState::SavesInputs:
            result.state = _("A: saves input");
            result.stateText = _("stopped by itself, saves its inputs");
            result.stateColor = flat::TEXT_DIM;
            break;
        case civ::WareDistState::NotNeeded:
            result.state = _("A: not needed");
            result.stateText = _("stopped by itself, no building needs more of this tool");
            result.stateColor = flat::GOOD;
            break;
        case civ::WareDistState::MakesLoss:
            result.state = _("A: no profit");
            result.stateText = _("stopped by itself, costs more than it earns");
            result.stateColor = flat::TEXT_DIM;
            break;
        case civ::WareDistState::NoBuilding:
            result.state = _("no building");
            result.stateText = _("no building makes it");
            result.stateColor = flat::TEXT_DIM;
            break;
        case civ::WareDistState::NotPossible:
            result.state = _("not here");
            result.stateText = _("not possible where your buildings are");
            result.stateColor = flat::TEXT_DIM;
            break;
        default:
            result.state = _("A: running");
            result.stateText = _("running");
            result.stateColor = flat::TEXT;
            break;
    }
    return result;
}

void iwWareDistribution::DrawNeedBar(const Rect& area, const unsigned scarcity, const std::string& text) const
{
    flat::drawBar(flat::getColumn(area, columns_.need, IsNarrow() ? 1 : 2),
                  text == "-" ? 0u : civ::getScarcityStep(scarcity) + 1u,
                  static_cast<unsigned>(civ::SCARCITY_STEPS.size()), flat::getNeedColor(scarcity), text);
}

void iwWareDistribution::DrawOrders(const Rect& area, const unsigned orders,
                                    const std::optional<DrawPoint>& mousePos) const
{
    constexpr int padding = 2;
    const auto isHovered = [&](const flat::Column& column) { return mousePos && flat::isInColumn(*mousePos, column); };
    flat::drawButton(flat::getColumn(area, columns_.orderMinus, padding), "-", isHovered(columns_.orderMinus),
                     orders > 0 ? flat::TEXT : flat::TEXT_DIM);
    flat::drawText(flat::getColumn(area, columns_.orders), helpers::toString(orders),
                   orders > 0 ? flat::MANUAL : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    flat::drawButton(flat::getColumn(area, columns_.orderPlus, padding), "+", isHovered(columns_.orderPlus));
}

void iwWareDistribution::DrawShortage(const Rect& area, const std::string& text) const
{
    flat::drawText(flat::getColumn(area, columns_.shortage), text, text == "-" ? flat::TEXT_DIM : flat::BAD, NormalFont,
                   FontStyle::AlignH::RIGHT);
}

void iwWareDistribution::DrawSpecialRow(const Row& row, const Rect& area,
                                        const std::optional<DrawPoint>& mousePos) const
{
    const SpecialValues values = GetSpecialValues(*row.special);
    const Rect iconArea = flat::getColumn(area, columns_.icon, 1);
    // Bauplätze: Symbole der Bauhilfe
    switch(*row.special)
    {
        case Special::Settler: flat::drawJob(Job::Helper, iconArea); break;
        case Special::Bed:
            flat::drawBuilding(gwv_.GetShownPlayer().nation, guide_->GetHouse().value_or(BuildingType::Headquarters),
                               iconArea);
            break;
        case Special::Soldier: flat::drawJob(Job::Private, iconArea); break;
        case Special::PlaceSmall: flat::drawMapImage(51, iconArea); break;
        case Special::PlaceMedium: flat::drawMapImage(52, iconArea); break;
        case Special::PlaceLarge: flat::drawMapImage(53, iconArea); break;
        case Special::PlaceMine: flat::drawMapImage(54, iconArea); break;
    }
    flat::drawText(flat::getColumn(area, columns_.name), values.title);
    flat::drawText(flat::getColumn(area, columns_.stock), std::to_string(values.stock),
                   values.stock == 0 ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.free), std::to_string(values.free),
                   values.free < 0 ? flat::BAD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.worth), formatWorth(values.worth), flat::TEXT_DIM, NormalFont,
                   FontStyle::AlignH::RIGHT);
    DrawNeedBar(area, values.scarcity, civ::formatScarcity(values.scarcity));
    DrawShortage(area, civ::formatShortage(values.GetShortage()));
    if(*row.special == Special::Soldier && !IsNarrow() && CanOrderSoldiers())
        DrawOrders(area, gwv_.GetShownPlayer().GetWareDistribution().GetSoldierOrders(), mousePos);
    const Rect stateArea = flat::getColumn(area, columns_.state);
    if(!IsNarrow())
        flat::drawText(stateArea, values.production, values.comes ? flat::TEXT : flat::TEXT_DIM, NormalFont,
                       FontStyle::AlignH::CENTER);
    else if(values.comes)
        flat::drawArrow(stateArea, flat::TEXT);
    else
        flat::drawText(stateArea, "-", flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
}

void iwWareDistribution::DrawGroupRow(const unsigned group, const Rect& area, const bool isHovered) const
{
    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareNumbers values = guide_->CalcGroupValues(player, group);
    flat::drawWare(convertShieldToNation(values.mostStocked, player.nation), flat::getColumn(area, columns_.icon, 1));
    // Dreieck hinter dem Namen: Hier klappt etwas auf
    const Rect nameArea = flat::getColumn(area, columns_.name);
    flat::drawText(Rect(nameArea.getOrigin(), Extent(nameArea.getSize().x - 14u, nameArea.getSize().y)),
                   guide_->GetGroups()[group].title, flat::TEXT_HEAD);
    flat::drawTriangle(DrawPoint(nameArea.right - 7, nameArea.top + static_cast<int>(nameArea.getSize().y) / 2),
                       !helpers::contains(expandedGroups_, group));
    flat::drawText(flat::getColumn(area, columns_.stock), helpers::toString(values.stock),
                   values.stock == 0 ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.free), std::to_string(civ::toWholePieces(values.free)),
                   values.free < 0 ? flat::BAD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.worth), formatWorth(values.worth), flat::TEXT_DIM, NormalFont,
                   FontStyle::AlignH::RIGHT);
    DrawNeedBar(area, values.scarcity, civ::formatScarcity(values.scarcity));
    DrawShortage(area, civ::formatShortage(values.GetShortage()));
    if(!IsNarrow())
    {
        flat::drawText(Rect(area.getOrigin() + DrawPoint(columns_.mode.x, 0),
                            Extent(area.getSize().x - static_cast<unsigned>(columns_.mode.x), area.getSize().y)),
                       isHovered ? _("Click: show or hide its wares") : "", flat::TEXT_DIM);
    }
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
    const bool isSelected = detailArea_
                            && ((entry.good != GoodType::Nothing && entry.good == selected_)
                                || (areSoldiersSelected_ && entry.special == Special::Soldier));
    DrawRectangle(area, isSelected ? flat::SELECTED : (mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW)));
    if(entry.special)
    {
        DrawSpecialRow(entry, area, mousePos);
        return;
    }
    if(entry.group)
    {
        DrawGroupRow(*entry.group, area, mousePos.has_value());
        return;
    }
    const GoodType good = entry.good;
    const GamePlayer& player = gwv_.GetShownPlayer();
    const civ::WareDistribution& distribution = player.GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    const RowTexts texts = GetRowTexts(good);
    const auto isHovered = [&](const flat::Column& column) { return mousePos && flat::isInColumn(*mousePos, column); };

    // Waren einer aufgeklappten Gruppe eingerückt
    const int indent = entry.isInGroup ? 10 : 0;
    flat::drawWare(convertShieldToNation(good, player.nation),
                   flat::getColumn(area, {columns_.icon.x + indent, columns_.icon.width}, 1));
    flat::drawText(flat::getColumn(area, {columns_.name.x + indent, columns_.name.width - indent}),
                   civ::getWareTitle(good), isHovered(columns_.name) ? flat::TEXT_HEAD : flat::TEXT);
    flat::drawText(flat::getColumn(area, columns_.stock), texts.stock,
                   texts.stock == "0" ? flat::TEXT_DIM : flat::TEXT_HEAD, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.free), texts.free,
                   distribution.GetNumber(good) < 0 ? flat::BAD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.worth), texts.worth, flat::TEXT_DIM, NormalFont,
                   FontStyle::AlignH::RIGHT);
    const unsigned scarcity = distribution.GetScarcity(good);
    const int padding = IsNarrow() ? 1 : 2;
    DrawNeedBar(area, scarcity, texts.need);
    DrawShortage(area, texts.shortage);
    if(IsNarrow())
    {
        DrawStateSign(good, flat::getColumn(area, columns_.state), isHovered(columns_.state));
        return;
    }
    flat::drawButton(flat::getColumn(area, columns_.mode, padding), texts.mode, isHovered(columns_.mode),
                     setting.autoValue ? flat::TEXT_DIM : flat::MANUAL);
    DrawOrders(area, distribution.GetOrders(good), mousePos);
    flat::drawButton(flat::getColumn(area, columns_.state, padding), texts.state, isHovered(columns_.state),
                     texts.stateColor);
}

void iwWareDistribution::DrawStateSign(const GoodType good, const Rect& area, const bool isHovered) const
{
    if(isHovered)
        DrawRectangle(area, flat::SELECTED);
    const civ::WareDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    if(!setting.autoPause)
    {
        if(setting.paused)
            flat::drawStop(area, flat::MANUAL);
        else
            flat::drawArrow(area, flat::MANUAL);
        return;
    }
    switch(distribution.GetState(good))
    {
        case civ::WareDistState::Surplus:
        case civ::WareDistState::NotNeeded: flat::drawPause(area, flat::GOOD); break;
        case civ::WareDistState::SavesInputs:
        case civ::WareDistState::MakesLoss: flat::drawPause(area, flat::TEXT_DIM); break;
        case civ::WareDistState::NoBuilding:
        case civ::WareDistState::NotPossible:
            flat::drawText(area, "-", flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
            break;
        default: flat::drawArrow(area, flat::TEXT); break;
    }
}

void iwWareDistribution::DrawBackground()
{
    iwFlat::DrawBackground();
    if(!detailArea_)
        return;
    // Einzelheiten der gewählten Ware
    const Rect area(GetContentPos(detailArea_->getOrigin()), detailArea_->getSize());
    const DrawPoint pos = area.getOrigin();
    const unsigned width = area.getSize().x;
    flat::drawBox(area, flat::PANEL_DARK);
    if(areSoldiersSelected_)
    {
        const SpecialValues values = GetSpecialValues(Special::Soldier);
        const unsigned orders = gwv_.GetShownPlayer().GetWareDistribution().GetSoldierOrders();
        flat::drawJob(Job::Private, Rect(pos + DrawPoint(4, 3), Extent(22, 20)));
        flat::drawText(Rect(pos + DrawPoint(30, 3), Extent(width - 36u, 20)), values.title, flat::TEXT_HEAD);
        flat::drawText(Rect(pos + DrawPoint(6, 25), Extent(width - 12u, 16)),
                       std::string(_("Free")) + " " + std::to_string(values.free) + "     " + _("Worth") + " "
                         + formatWorth(values.worth),
                       flat::TEXT);
        flat::drawText(Rect(pos + DrawPoint(6, 44), Extent(width - 12u, 18)), values.production,
                       values.comes ? flat::TEXT : flat::TEXT_DIM);
        flat::drawText(Rect(pos + DrawPoint(6, 65), Extent(50, 18)), _("Order"), flat::TEXT_DIM);
        flat::drawText(Rect(pos + DrawPoint(77, 65), Extent(30, 18)), helpers::toString(orders),
                       orders > 0 ? flat::MANUAL : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
        return;
    }
    const RowTexts texts = GetRowTexts(selected_);
    flat::drawWare(convertShieldToNation(selected_, gwv_.GetShownPlayer().nation),
                   Rect(pos + DrawPoint(4, 3), Extent(22, 20)));
    flat::drawText(Rect(pos + DrawPoint(30, 3), Extent(width - 96u, 20)), civ::getWareTitle(selected_),
                   flat::TEXT_HEAD);
    flat::drawText(Rect(pos + DrawPoint(6, 25), Extent(width - 12u, 16)),
                   std::string(_("Free")) + " " + texts.free + "     " + _("Worth") + " " + texts.worth, flat::TEXT);
    flat::drawText(Rect(pos + DrawPoint(6, 44), Extent(50, 18)), _("Need"), flat::TEXT_DIM);
    flat::drawText(Rect(pos + DrawPoint(6, 65), Extent(50, 18)), _("Order"), flat::TEXT_DIM);
    const bool hasOrders = gwv_.GetShownPlayer().GetWareDistribution().GetOrders(selected_) > 0;
    flat::drawText(Rect(pos + DrawPoint(77, 65), Extent(30, 18)), texts.orders,
                   hasOrders ? flat::MANUAL : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
}

std::string iwWareDistribution::GetNeedTooltip(const GoodType good) const
{
    // Wofür die Ware gebraucht wird, das Knappste zuerst. Der Wert ist das Mittel der letzten Minute, deshalb kann er
    // etwas von der ersten Zeile abweichen. Neu gerechnet wird nur, wenn auch die Gesamtverteilung neu rechnet
    const unsigned gf = gwv_.GetWorld().GetEvMgr().GetCurrentGF();
    const unsigned player = gwv_.GetShownPlayerId();
    if(needTooltip_.good != good || needTooltip_.player != player || gf < needTooltip_.gf
       || gf - needTooltip_.gf >= civ::DISTRIBUTION_INTERVAL)
    {
        constexpr std::size_t MAX_LINES = 5;
        std::string text;
        const std::vector<civ::WareNeed> demands = guide_->FindDemandsOf(gwv_.GetShownPlayer(), good);
        for(std::size_t i = 0; i < std::min(demands.size(), MAX_LINES); ++i)
            text += demands[i].title + " " + civ::formatScarcity(demands[i].scarcity) + "\n";
        needTooltip_ = {good, player, gf, text};
    }
    return needTooltip_.text + _("Click or drag: set the need yourself");
}

std::string iwWareDistribution::GetStateTooltip(const GoodType good) const
{
    switch(gwv_.GetShownPlayer().GetWareDistribution().GetState(good))
    {
        case civ::WareDistState::SavesInputs:
            return _("Nobody needs this ware now, and its inputs are missing for other wares. Click: set by you");
        case civ::WareDistState::NotNeeded:
            return _("Every place for a tool asks for the one that earns its building the most after its costs. No "
                     "place asks for more of this one, also not for tools that wear out in the next 10 minutes. Click: "
                     "set by you");
        case civ::WareDistState::MakesLoss:
            return _("For the last 10 minutes buyers paid less for it than the wares, the work and the way it costs, "
                     "for example because a cheaper ware does the same. Click: set by you");
        case civ::WareDistState::NoBuilding: return _("None of your buildings makes it. Click: set by you");
        case civ::WareDistState::NotPossible:
            return _("You have a building for it, but none can make it at its place, for example because the deposit "
                     "is missing in range. Click: set by you");
        default: return _("A: stops by itself when there is a surplus. M: set by you. Click: change");
    }
}

std::string iwWareDistribution::GetWareTooltip(const GoodType good) const
{
    const RowTexts texts = GetRowTexts(good);
    return civ::getWareTitle(good) + "\n"
           + civ::WareGuide::DescribeNumbers(guide_->CalcValues(gwv_.GetShownPlayer(), good)) + "\n"
           + civ::WareGuide::DescribePrice(guide_->CalcValues(gwv_.GetShownPlayer(), good)) + "\n" + _("Production:")
           + " " + texts.stateText + (texts.orders == "0" ? "" : "\n" + std::string(_("Ordered:")) + " " + texts.orders)
           + "\n" + _("Click: order, stop and more");
}

std::string iwWareDistribution::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos)
{
    if(row < rows_.size() && rows_[row].group)
    {
        const unsigned group = *rows_[row].group;
        const GamePlayer& player = gwv_.GetShownPlayer();
        return guide_->GetGroups()[group].title + "\n"
               + civ::WareGuide::DescribeNumbers(guide_->CalcGroupValues(player, group)) + "\n\n"
               + guide_->DescribeGroup(player, group) + "\n\n" + _("Click: show or hide its wares");
    }
    if(row < rows_.size() && rows_[row].special)
    {
        const bool canOrder = *rows_[row].special == Special::Soldier && CanOrderSoldiers();
        if(canOrder && !IsNarrow()
           && (flat::isInColumn(pos, columns_.orderMinus) || flat::isInColumn(pos, columns_.orderPlus)))
        {
            const std::string orders = DescribeSoldierOrders();
            return std::string(_("Order soldiers. Missing weapons, shields and beer are ordered with them. A settler "
                                 "without work becomes a soldier as soon as all is there and there is a place for him"))
                   + (orders.empty() ? "" : "\n\n" + orders);
        }
        return GetSpecialValues(*rows_[row].special).tooltip
               + (canOrder && IsNarrow() ? std::string("\n") + _("Click: order soldiers") : "");
    }
    if(row >= rows_.size() || rows_[row].good == GoodType::Nothing)
        return "";
    const GoodType good = rows_[row].good;
    if(flat::isInColumn(pos, columns_.need))
        return GetNeedTooltip(good);
    if(flat::isInColumn(pos, columns_.state))
        return (IsNarrow() ? GetRowTexts(good).stateText + "\n" : "") + GetStateTooltip(good);
    if(IsNarrow())
        return GetWareTooltip(good);
    if(flat::isInColumn(pos, columns_.name) || flat::isInColumn(pos, columns_.icon)
       || flat::isInColumn(pos, columns_.shortage))
    {
        return civ::getWareTitle(good) + "\n"
               + civ::WareGuide::DescribeNumbers(guide_->CalcValues(gwv_.GetShownPlayer(), good)) + "\n"
               + _("Click: who makes and needs it");
    }
    if(flat::isInColumn(pos, columns_.mode))
        return _("Need automatic (A) or set by you (M)");
    if(flat::isInColumn(pos, columns_.orderMinus) || flat::isInColumn(pos, columns_.orderPlus))
    {
        const unsigned forSoldiers = gwv_.GetShownPlayer().GetWareDistribution().GetOrdersForSoldiers(good);
        return std::string(_("Order wares. They are made first"))
               + (forSoldiers == 0 ?
                    "" :
                    "\n" + helpers::toString(forSoldiers) + " " + _("of them are for the soldiers you ordered"));
    }
    return "";
}

void iwWareDistribution::SendSetting(const GoodType good, const bool autoValue, const uint16_t manualScarcity,
                                     const bool autoPause, const bool paused)
{
    if(!IsEditable())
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
    const civ::WareSetting& setting = gwv_.GetShownPlayer().GetWareDistribution().GetSetting(good);
    const uint16_t step = civ::SCARCITY_STEPS[civ::getScarcityStep(scarcity)];
    // Beim Ziehen nur senden, wenn sich etwas ändert
    if(setting.autoValue || setting.manualScarcity != step)
        SendSetting(good, false, step, setting.autoPause, setting.paused);
}

void iwWareDistribution::ToggleNeedMode(const GoodType good)
{
    const civ::WareDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    // To manual: the need shown now stays
    const uint16_t shown = civ::SCARCITY_STEPS[civ::getScarcityStep(distribution.GetScarcity(good))];
    SendSetting(good, !setting.autoValue, setting.autoValue ? shown : setting.manualScarcity, setting.autoPause,
                setting.paused);
}

void iwWareDistribution::NextStopMode(const GoodType good)
{
    // Automatic -> running by the player -> stopped by the player -> automatic
    const civ::WareSetting& setting = gwv_.GetShownPlayer().GetWareDistribution().GetSetting(good);
    if(setting.autoPause)
        SendSetting(good, setting.autoValue, setting.manualScarcity, false, false);
    else if(!setting.paused)
        SendSetting(good, setting.autoValue, setting.manualScarcity, false, true);
    else
        SendSetting(good, setting.autoValue, setting.manualScarcity, true, false);
}

void iwWareDistribution::ChangeOrders(const GoodType good, const int change)
{
    if(!IsEditable() || (change < 0 && gwv_.GetShownPlayer().GetWareDistribution().GetOrders(good) == 0))
        return;
    gcFactory_.ChangeWareOrders(good, change);
}

void iwWareDistribution::ChangeSoldierOrders(const int change)
{
    if(!IsEditable() || !CanOrderSoldiers()
       || (change < 0 && gwv_.GetShownPlayer().GetWareDistribution().GetSoldierOrders() == 0))
        return;
    gcFactory_.ChangeSoldierOrders(change);
}

void iwWareDistribution::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& pos,
                                  const bool isDrag)
{
    if(row < rows_.size() && rows_[row].special == Special::Soldier && !isDrag && CanOrderSoldiers())
    {
        if(IsNarrow())
            SelectSoldiers(!areSoldiersSelected_);
        else if(flat::isInColumn(pos, columns_.orderMinus))
            ChangeSoldierOrders(-1);
        else if(flat::isInColumn(pos, columns_.orderPlus))
            ChangeSoldierOrders(1);
        return;
    }
    if(row < rows_.size() && rows_[row].group && !isDrag)
    {
        const unsigned group = *rows_[row].group;
        ToggleGroup(group);
        return;
    }
    if(row >= rows_.size() || rows_[row].good == GoodType::Nothing)
        return;
    const GoodType good = rows_[row].good;
    if(flat::isInColumn(pos, columns_.need))
    {
        const unsigned step = static_cast<unsigned>(pos.x - columns_.need.x)
                              * static_cast<unsigned>(civ::SCARCITY_STEPS.size()) / columns_.need.width;
        SetNeedByPlayer(good, civ::SCARCITY_STEPS[std::min<std::size_t>(step, civ::SCARCITY_STEPS.size() - 1u)]);
        return;
    }
    if(isDrag)
        return;
    if(flat::isInColumn(pos, columns_.state))
        NextStopMode(good);
    else if(IsNarrow())
        SelectWare(good == selected_ ? GoodType::Nothing : good);
    else if(flat::isInColumn(pos, columns_.name) || flat::isInColumn(pos, columns_.icon))
        iwGuide::Open(gwv_, good);
    else if(flat::isInColumn(pos, columns_.mode))
        ToggleNeedMode(good);
    else if(flat::isInColumn(pos, columns_.orderMinus))
        ChangeOrders(good, -1);
    else if(flat::isInColumn(pos, columns_.orderPlus))
        ChangeOrders(good, 1);
}

void iwWareDistribution::Msg_EditChange(const unsigned /*ctrl_id*/)
{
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
          "running. Knowledge media are needed as long as the current research lacks their points. Click or drag the "
          "bar to set the need yourself.\n\n"
          "Free: in the warehouses and on the way to them, minus what is already requested.\n\n"
          "Worth: what one unit is worth now, in minutes of work. Its normal price is what it costs to make: the used "
          "wares and tools, the wages of everybody in the building, a share of the building and its land, and the way "
          "to the warehouse. If a ware or what it is made of is missing, it is worth more, with a surplus less. Food, "
          "water and firewood get expensive fastest. If a building makes several wares at once, the ware that is "
          "needed more bears more of the costs. If the wares of a building are worth less than the wares, the work and "
          "the way they cost for 10 minutes, it stops until this changes. Ordered wares and knowledge media are made "
          "anyway. A buyer who can use several wares pays no more than for the cheapest of them, unless there is not "
          "enough cheap food, water or firewood.\n\n"
          "Tools: every place asks for the tool that earns its building the most after its costs. If none earns more "
          "than it costs, the place stays empty and no tool is made.\n\n"
          "Wages: as long as there are settlers without work, a minute of work costs what a settler needs to live. "
          "When settlers are missing, wages rise. Cheap work makes buildings and machines expensive in comparison, "
          "expensive work makes them cheap.\n\n"
          "Land and people have the same columns. Settlers: how many there are, how many are left after all open jobs, "
          "and the jobs of the next 10 minutes compared to settlers without work and new settlers. They are worth "
          "what it takes to raise a new settler and a bed. Living space: all beds, the free ones, and settlers without "
          "a bed and new "
          "settlers compared to free beds and beds being built. A bed is worth its part of the cheapest house. "
          "Soldiers are worth a settler and their weapons, building places their part of the military "
          "building that gets new land.\n\n"
          "You can order soldiers like wares. Missing weapons, shields and beer are ordered with them. A settler "
          "without work becomes a soldier as soon as all is there and there is a place for him, whatever the "
          "recruiting slider says.\n\n"
          "Tags: one row for all wares that can be used for the same thing, e.g. Fibers. Click it to see its "
          "wares.")));
        return;
    }
    if(ctrl_id == ID_Group)
    {
        SETTINGS.groupWares.wareDistribution = !SETTINGS.groupWares.wareDistribution;
        GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
        UpdateRows();
    } else if(ctrl_id == ID_DetailGuide)
        iwGuide::Open(gwv_, selected_);
    else if(ctrl_id == ID_DetailMode)
        ToggleNeedMode(selected_);
    else if(ctrl_id == ID_DetailMinus || ctrl_id == ID_DetailPlus)
    {
        const int change = ctrl_id == ID_DetailMinus ? -1 : 1;
        if(areSoldiersSelected_)
            ChangeSoldierOrders(change);
        else
            ChangeOrders(selected_, change);
    } else if(ctrl_id == ID_DetailState)
        NextStopMode(selected_);
    else if(ctrl_id >= ID_Category && ctrl_id < ID_Category + NUM_CATEGORIES)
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
    UpdatePlayerSelector(gwv_);
    if(detailArea_ && !areSoldiersSelected_)
    {
        const RowTexts texts = GetRowTexts(selected_);
        GetCtrl<ctrlFlatButton>(ID_DetailMode)->SetText(texts.mode == "A" ? _("automatic") : _("set by you"));
        GetCtrl<ctrlFlatButton>(ID_DetailState)->SetText(texts.state);
    }
    // Die Werte ändern sich von selbst: zweimal je Sekunde neu. Nicht, solange der Spieler einen Balken zieht, sonst
    // könnte die Zeile unter dem Mauszeiger wegsortiert werden
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL && !VIDEODRIVER.IsLeftDown())
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

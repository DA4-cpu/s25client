// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwInputDistribution.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/Population.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwGuide.h"
#include "iwHelp.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

namespace {
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned LIST_WIDTH = 240;
constexpr unsigned PAGE_WIDTH = 540;
constexpr unsigned WIDE_LIST_ROW_HEIGHT = 20;
constexpr unsigned WIDE_PAGE_ROW_HEIGHT = 26;
constexpr int PAGE_X = LIST_WIDTH + 2 * MARGIN;
constexpr int TOP = MARGIN;
constexpr unsigned WIDE_LIST_Y = TOP + 50;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 276;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
/// Überschriften der Spalten über der Liste
constexpr unsigned NARROW_HEAD_HEIGHT = 16;
constexpr unsigned UPDATE_INTERVAL = 500;

enum
{
    ID_Search = 1,
    ID_Help,
    ID_Default,
    ID_List,
    ID_Page,
    ID_Group,
    ID_Player,
    ID_Filter = 20
};

std::string withOneDecimal(const int64_t value, const int64_t unit)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    out << static_cast<double>(value) / static_cast<double>(unit);
    return out.str();
}
} // namespace

iwInputDistribution::iwInputDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    : iwFlat(CGI_DISTRIBUTION, FlatWidths{LIST_WIDTH + PAGE_WIDTH + 3u * MARGIN, NARROW_WIDTH},
             _("Input distribution")),
      gwv_(gwv), gcFactory_(gcFactory), guide_(getWareGuide(gwv.GetWorld())), isReplay_(GAMECLIENT.IsReplayModeOn())
{
    AddFlatButton(ID_Default, DrawPoint(0, 0), Extent(90, 24), _("Default"), _("All shares automatic"));
    AddFlatButton(ID_Help, DrawPoint(0, 0), Extent(24, 24), "?", _("Help"));
    AddFlatButton(ID_Group, DrawPoint(0, 0), Extent(42, 20), _("Tags"),
                  _("Group by tag: wares that replace each other are shown as one, for example Fibers. Click it to see "
                    "its wares"));

    AddSearch(ID_Search, DrawPoint(0, 0), LIST_WIDTH);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("In use"), gettext_noop("Wares your buildings share in the next 10 minutes")},
       {gettext_noop("All"), gettext_noop("All wares at least two kinds of buildings need")},
       {gettext_noop("Set by me"), gettext_noop("Wares with a share set by you")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(70, 20), _(filters[i].first), _(filters[i].second));
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_LIST_ROW_HEIGHT);
    AddRowList(ID_Page, DrawPoint(0, 0), Extent(PAGE_WIDTH, 100), WIDE_PAGE_ROW_HEIGHT);
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), LIST_WIDTH, gwv);
    FindWares();
    UpdateList();
    StartLayout();
    const std::vector<GoodType> shown = GetShownWares();
    if(!shown.empty())
        SelectWare(shown.front());
    else if(!wares_.empty())
    {
        // Leer, oder es sind nur zugeklappte Gruppen da
        if(listRows_.empty())
            SetFilter(Filter::All);
        SelectWare(wares_.front().good);
    }
    Layout(GetIwSize());
}

unsigned iwInputDistribution::GetWideHeight() const
{
    // Alle Waren der Liste, mindestens aber die Abnehmer der Ware mit den meisten
    std::size_t maxConsumers = 0;
    for(const WareEntry& ware : wares_)
        maxConsumers = std::max(maxConsumers, ware.consumers.size());
    return WIDE_LIST_Y + MARGIN
           + std::max(static_cast<unsigned>(listRows_.size()) * WIDE_LIST_ROW_HEIGHT,
                      static_cast<unsigned>(maxConsumers) * WIDE_PAGE_ROW_HEIGHT);
}

void iwInputDistribution::Layout(const Extent& size)
{
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    auto* page = GetCtrl<ctrlRowList>(ID_Page);
    columns_ = Columns();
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
        const unsigned searchWidth = width - 134u;
        Place(ID_Search, DrawPoint(x, y), Extent(searchWidth, 20));
        Place(ID_Group, DrawPoint(x + static_cast<int>(searchWidth) + 2, y), Extent(42, 20));
        Place(ID_Default, DrawPoint(x + static_cast<int>(searchWidth) + 46, y), Extent(66, 20));
        Place(ID_Help, DrawPoint(x + static_cast<int>(width) - 20, y), Extent(20, 20));
        y += 22;
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(x, y), width, 18);
        y += 20;
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        page->SetRowHeight(NARROW_ROW_HEIGHT);
        const int bottom = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN);
        pageHeadPos_ = DrawPoint(x, y);
        y += static_cast<int>(NARROW_HEAD_HEIGHT);
        Place(ID_Page, DrawPoint(x, y), Extent(width, static_cast<unsigned>(std::max(0, bottom - y))));
        pageWidth_ = width;
        const auto right = static_cast<int>(page->GetRowWidth());
        columns_.amount = {right - 38, 36};
        columns_.mode = {columns_.amount.x - 18, 16};
        // Breiter gezogen: Der Balken bekommt die Hälfte davon, der Name den Rest
        const unsigned shareWidth = 58u + (width - std::min(width, NARROW_WIDTH - 2u * NARROW_MARGIN)) / 2u;
        columns_.share = {columns_.mode.x - 4 - static_cast<int>(shareWidth), shareWidth};
        // Die Abnehmer stehen eingerückt unter ihrer Ware
        columns_.icon = {10, 20};
        columns_.name = {33, static_cast<unsigned>(columns_.share.x - 35)};
    } else
    {
        Place(ID_Search, DrawPoint(MARGIN, TOP), Extent(LIST_WIDTH - 144u, 22));
        Place(ID_Group, DrawPoint(MARGIN + static_cast<int>(LIST_WIDTH) - 140, TOP), Extent(42, 22));
        Place(ID_Default, DrawPoint(MARGIN + static_cast<int>(LIST_WIDTH) - 94, TOP), Extent(68, 22));
        Place(ID_Help, DrawPoint(MARGIN + static_cast<int>(LIST_WIDTH) - 22, TOP), Extent(22, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(MARGIN, TOP + 26), LIST_WIDTH, 20);
        list->SetRowHeight(WIDE_LIST_ROW_HEIGHT);
        page->SetRowHeight(WIDE_PAGE_ROW_HEIGHT);
        const unsigned height = size.y - std::min(size.y, WIDE_LIST_Y + MARGIN);
        unsigned listHeight = height;
        if(HasPlayerSelector())
        {
            listHeight -= std::min(listHeight, 26u);
            PlacePlayerSelector(DrawPoint(MARGIN, static_cast<int>(size.y - MARGIN) - 20), LIST_WIDTH);
        }
        // Die Liste behält ihre Breite, die Abnehmer bekommen den Rest: je zur Hälfte Name und Balken
        const unsigned pageWidth = size.x - LIST_WIDTH - 3u * MARGIN;
        const unsigned extra = pageWidth - std::min(pageWidth, PAGE_WIDTH);
        const auto afterName = static_cast<int>(extra / 2u), afterShare = static_cast<int>(extra);
        Place(ID_List, DrawPoint(MARGIN, WIDE_LIST_Y), Extent(LIST_WIDTH, listHeight));
        Place(ID_Page, DrawPoint(PAGE_X, WIDE_LIST_Y), Extent(pageWidth, height));
        pageHeadPos_ = DrawPoint(PAGE_X, TOP);
        pageWidth_ = pageWidth;
        columns_.icon = {4, 28};
        columns_.name = {36, 150u + extra / 2u};
        columns_.share = {190 + afterName, 170u + extra - extra / 2u};
        columns_.mode = {364 + afterShare, 24};
        columns_.amount = {394 + afterShare, 60};
        columns_.worth = {460 + afterShare, 60};
    }
    list->SetVisible(!IsNarrow());
    if(IsNarrow())
        UpdateShareRows();
    else
        page->SetNumRows(static_cast<unsigned>(GetConsumers().size()));
}

void iwInputDistribution::UpdateShareRows()
{
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    shareRows_.clear();
    for(const ListRow& listRow : listRows_)
    {
        if(listRow.group)
            shareRows_.push_back({GoodType::Nothing, std::nullopt, 0, listRow.group});
        const GoodType good = listRow.good;
        if(good == GoodType::Nothing)
            continue;
        const auto it = helpers::find_if(wares_, [good](const WareEntry& ware) { return ware.good == good; });
        const std::size_t wareRow = shareRows_.size();
        shareRows_.push_back({good, std::nullopt});
        // Wer am meisten bekommt, zuerst
        std::vector<BuildingType> consumers = it->consumers;
        std::stable_sort(consumers.begin(), consumers.end(), [&](const BuildingType lhs, const BuildingType rhs) {
            return distribution.GetAmount(good, lhs) > distribution.GetAmount(good, rhs);
        });
        for(const BuildingType consumer : consumers)
        {
            // Eine Suche nach dem Abnehmer zeigt ihn auch dann, wenn er nichts bekommt
            const bool isShown = expanded_ == good || distribution.GetAmount(good, consumer) > 0
                                 || distribution.GetManualPercent(good, consumer)
                                 || (!search.empty() && civ::matchesSearch(GetConsumerTitle(consumer), search));
            if(isShown)
                shareRows_.push_back({good, consumer});
            else
                ++shareRows_[wareRow].numHidden;
        }
    }
    GetCtrl<ctrlRowList>(ID_Page)->SetNumRows(static_cast<unsigned>(shareRows_.size()));
}

std::vector<std::string> iwInputDistribution::GetNarrowTexts() const
{
    std::vector<std::string> result;
    for(const ShareRow& row : shareRows_)
    {
        result.push_back(row.group ? guide_->GetGroups()[*row.group].title :
                                     row.consumer ? GetConsumerTitle(*row.consumer) : civ::getWareTitle(row.good));
    }
    return result;
}

void iwInputDistribution::FindWares()
{
    const civ::DistributionData& data = gwv_.GetWorld().GetDistributionData();
    for(const GoodType good : civ::getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        WareEntry ware{good, {}};
        for(const auto& [building, input] : data.managedTakers[good])
        {
            if(!helpers::contains(ware.consumers, building))
                ware.consumers.push_back(building);
        }
        std::sort(ware.consumers.begin(), ware.consumers.end(), [](const BuildingType lhs, const BuildingType rhs) {
            return civ::getBuildingTitle(lhs) < civ::getBuildingTitle(rhs);
        });
        // Haushalte der Siedler (T18 „Wohnhäuser“)
        if(civ::usesPopulation(gwv_.GetWorld())
           && helpers::contains_if(civ::getActiveContent().GetNeeds(),
                                   [&](const civ::Need& need) { return helpers::contains(need.wares, good); }))
            ware.consumers.insert(ware.consumers.begin(), civ::InputTarget::HOUSEHOLDS);
        // Baustellen (Headquarters) zuerst
        if(helpers::contains_if(data.costEntries,
                                [&](const unsigned entry) { return helpers::contains(data.consumers[entry], good); }))
            ware.consumers.insert(ware.consumers.begin(), BuildingType::Headquarters);
        if(ware.consumers.size() >= 2u)
            wares_.push_back(std::move(ware));
    }
    std::sort(wares_.begin(), wares_.end(), [this](const WareEntry& lhs, const WareEntry& rhs) {
        return std::make_pair(guide_->GetCategory(lhs.good), civ::getWareTitle(lhs.good))
               < std::make_pair(guide_->GetCategory(rhs.good), civ::getWareTitle(rhs.good));
    });
}

void iwInputDistribution::UpdateList()
{
    CheckButton(ID_Filter, NUM_FILTERS, static_cast<unsigned>(filter_));
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    std::vector<GoodType> shown;
    for(const WareEntry& ware : wares_)
    {
        // Die Suche trifft auch die Abnehmer: „bakery“ zeigt alles, was die Bakery sich mit anderen teilt
        const bool matches =
          guide_->Matches(ware.good, search) || helpers::contains_if(ware.consumers, [&](const BuildingType consumer) {
              return civ::matchesSearch(GetConsumerTitle(consumer), search);
          });
        if(!matches)
            continue;
        const bool isShown = helpers::contains_if(ware.consumers, [&](const BuildingType consumer) {
            switch(filter_)
            {
                case Filter::InUse: return distribution.GetAmount(ware.good, consumer) > 0;
                case Filter::SetByPlayer: return distribution.GetManualPercent(ware.good, consumer).has_value();
                default: return true;
            }
        });
        if(!isShown)
            continue;
        shown.push_back(ware.good);
    }
    listRows_.clear();
    const bool isGrouped = SETTINGS.groupWares.inputDistribution;
    GetCtrl<ctrlFlatButton>(ID_Group)->SetChecked(isGrouped);
    if(isGrouped)
    {
        // Zuerst die Gruppen, darunter die aufgeklappten Waren. Danach nur noch Waren ohne Gruppe
        const std::vector<unsigned> groups = guide_->FindGroupsOf(shown);
        if(!groups.empty())
            listRows_.push_back({_("Groups")});
        for(const unsigned group : groups)
        {
            listRows_.push_back({"", GoodType::Nothing, group});
            if(!helpers::contains(expandedGroups_, group))
                continue;
            for(const GoodType good : guide_->GetGroups()[group].wares)
            {
                if(helpers::contains(shown, good))
                    listRows_.push_back({"", good, std::nullopt, true});
            }
        }
        helpers::erase_if(shown, [this](const GoodType good) { return guide_->IsInGroup(good); });
    }
    std::optional<civ::WareCategory> last;
    for(const GoodType good : shown)
    {
        const civ::WareCategory category = guide_->GetCategory(good);
        if(last != category)
            listRows_.push_back({_(civ::getCategoryTitle(category))});
        last = category;
        listRows_.push_back({"", good});
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(listRows_.size()));
    if(IsNarrow())
        UpdateShareRows();
}

void iwInputDistribution::SetFilter(const Filter filter)
{
    filter_ = filter;
    UpdateList();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

std::vector<GoodType> iwInputDistribution::GetShownWares() const
{
    std::vector<GoodType> result;
    for(const ListRow& row : listRows_)
    {
        if(row.good != GoodType::Nothing)
            result.push_back(row.good);
    }
    return result;
}

std::vector<std::string> iwInputDistribution::GetShownGroups() const
{
    std::vector<std::string> result;
    for(const ListRow& row : listRows_)
    {
        if(row.group)
            result.push_back(guide_->GetGroups()[*row.group].title);
    }
    return result;
}

void iwInputDistribution::ToggleGroup(const unsigned group)
{
    if(helpers::contains(expandedGroups_, group))
        helpers::erase(expandedGroups_, group);
    else
        expandedGroups_.push_back(group);
    UpdateList();
}

int64_t iwInputDistribution::GetTotalAmount(const GoodType good) const
{
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    const auto it = helpers::find_if(wares_, [good](const WareEntry& ware) { return ware.good == good; });
    int64_t total = 0;
    if(it != wares_.end())
    {
        for(const BuildingType consumer : it->consumers)
            total += distribution.GetAmount(good, consumer);
    }
    return total;
}

std::string iwInputDistribution::GetGroupTooltip(const unsigned group) const
{
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    std::vector<std::pair<BuildingType, int64_t>> amounts;
    int64_t total = 0;
    for(const GoodType good : guide_->GetGroups()[group].wares)
    {
        const auto it = helpers::find_if(wares_, [good](const WareEntry& ware) { return ware.good == good; });
        if(it == wares_.end())
            continue;
        for(const BuildingType consumer : it->consumers)
        {
            const int64_t amount = distribution.GetAmount(good, consumer);
            total += amount;
            const auto entry = helpers::find_if(amounts, [&](const auto& cur) { return cur.first == consumer; });
            if(entry == amounts.end())
                amounts.emplace_back(consumer, amount);
            else
                entry->second += amount;
        }
    }
    std::stable_sort(amounts.begin(), amounts.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });
    std::string text = guide_->GetGroups()[group].title + "\n"
                       + civ::WareGuide::DescribeNumbers(guide_->CalcGroupValues(gwv_.GetShownPlayer(), group)) + "\n\n"
                       + withOneDecimal(total, civ::AMOUNT_UNIT) + " " + _("pieces in 10 minutes");
    for(const auto& [consumer, amount] : amounts)
    {
        if(amount > 0)
            text += "\n" + withOneDecimal(amount, civ::AMOUNT_UNIT) + " " + GetConsumerTitle(consumer);
    }
    return text + "\n\n" + _("Click: show or hide its wares");
}

const std::vector<BuildingType>& iwInputDistribution::GetConsumers() const
{
    static const std::vector<BuildingType> none;
    const auto it = helpers::find_if(wares_, [this](const WareEntry& ware) { return ware.good == selected_; });
    return it == wares_.end() ? none : it->consumers;
}

std::string iwInputDistribution::GetConsumerTitle(const BuildingType consumer) const
{
    if(consumer == civ::InputTarget::HOUSEHOLDS)
        return _("Settlers at home");
    return consumer == BuildingType::Headquarters ? _("Construction sites") : civ::getBuildingTitle(consumer);
}

bool iwInputDistribution::IsEditable() const
{
    return !isReplay_ && gwv_.GetShownPlayerId() == gwv_.GetPlayerId();
}

void iwInputDistribution::OnShownPlayerChanged()
{
    UpdateList();
}

void iwInputDistribution::SelectWare(const GoodType good)
{
    selected_ = good;
    if(!IsNarrow())
    {
        auto* page = GetCtrl<ctrlRowList>(ID_Page);
        page->SetNumRows(static_cast<unsigned>(GetConsumers().size()));
        page->SetFirstRow(0);
    }
}

void iwInputDistribution::SetShare(const BuildingType consumer, const unsigned percent)
{
    if(!IsEditable() || selected_ == GoodType::Nothing)
        return;
    const auto manual = gwv_.GetShownPlayer().GetWareDistribution().GetInputs().GetManualPercent(selected_, consumer);
    if(!manual || *manual != percent)
        gcFactory_.SetInputShare(selected_, consumer, static_cast<uint8_t>(std::min(percent, 100u)));
}

void iwInputDistribution::ToggleShareMode(const BuildingType consumer)
{
    if(!IsEditable() || selected_ == GoodType::Nothing)
        return;
    // Automatisch: der Anteil, der gerade gezeigt wird, bleibt. Von Hand: wieder automatisch
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    if(distribution.GetManualPercent(selected_, consumer))
        gcFactory_.SetInputShare(selected_, consumer, std::nullopt);
    else
        gcFactory_.SetInputShare(selected_, consumer,
                                 static_cast<uint8_t>(distribution.GetPercent(selected_, consumer)));
}

void iwInputDistribution::SetDefaults()
{
    if(!IsEditable())
        return;
    // Alle Anteile wieder automatisch
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    for(const WareEntry& ware : wares_)
    {
        for(const BuildingType consumer : ware.consumers)
        {
            if(distribution.GetManualPercent(ware.good, consumer))
                gcFactory_.SetInputShare(ware.good, consumer, std::nullopt);
        }
    }
}

void iwInputDistribution::DrawContent()
{
    // Kopf der Abnehmer: die Ware mit ihrer Menge, darunter die Spalten
    const DrawPoint pos = GetContentPos(pageHeadPos_);
    if(!IsNarrow())
    {
        if(selected_ == GoodType::Nothing)
            return;
        const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
        civ::Amount total = 0;
        for(const BuildingType consumer : GetConsumers())
            total += distribution.GetAmount(selected_, consumer);
        flat::drawWare(selected_, Rect(pos, Extent(26, 26)));
        flat::drawText(Rect(pos + DrawPoint(34, 0), Extent(240, 26)), civ::getWareTitle(selected_), flat::TEXT_HEAD,
                       LargeFont);
        flat::drawText(Rect(pos + DrawPoint(280, 0), Extent(pageWidth_ - 280u, 26)),
                       distribution.IsActive() ?
                         withOneDecimal(total, civ::AMOUNT_UNIT) + " " + _("pieces in 10 minutes") :
                         std::string(_("Not computed yet")),
                       flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    }
    const Rect header(pos + DrawPoint(0, IsNarrow() ? 0 : 30), Extent(pageWidth_ - 12u, IsNarrow() ? 14 : 18));
    const auto drawHeader = [&](const flat::Column& column, const char* title, const FontStyle::AlignH align) {
        flat::drawText(flat::getColumn(header, column), title, flat::TEXT_DIM, IsNarrow() ? SmallFont : NormalFont,
                       align);
    };
    drawHeader(columns_.name, _("Goes to"), FontStyle::AlignH::LEFT);
    drawHeader(columns_.share, _("Share"), FontStyle::AlignH::CENTER);
    // Schmal reicht der Platz nicht für beide. Was A und M heißt, sagt der Tooltip des Knopfs
    if(!IsNarrow())
        drawHeader({columns_.mode.x - 4, columns_.mode.width + 8u}, "A/M", FontStyle::AlignH::CENTER);
    const int amountX = IsNarrow() ? columns_.mode.x : columns_.amount.x;
    drawHeader({amountX, static_cast<unsigned>(columns_.amount.x - amountX) + columns_.amount.width}, _("Pieces"),
               FontStyle::AlignH::RIGHT);
    drawHeader(columns_.worth, _("Worth"), FontStyle::AlignH::RIGHT);
}

void iwInputDistribution::DrawGroup(const unsigned group, const Rect& area) const
{
    // Links das Symbol der Ware mit dem größten Vorrat, rechts die Menge aller Waren und das Dreieck zum Aufklappen
    const civ::WareNumbers values = guide_->CalcGroupValues(gwv_.GetShownPlayer(), group);
    int64_t total = 0;
    for(const GoodType good : guide_->GetGroups()[group].wares)
        total += GetTotalAmount(good);
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    flat::drawWare(values.mostStocked, Rect(pos + DrawPoint(3, 1), Extent(20, size.y - 2u)));
    flat::drawText(Rect(pos + DrawPoint(28, 0), Extent(size.x - 92u, size.y)), guide_->GetGroups()[group].title,
                   flat::TEXT_HEAD);
    flat::drawText(Rect(pos, Extent(size.x - 18u, size.y)), withOneDecimal(total, civ::AMOUNT_UNIT), flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawTriangle(pos + DrawPoint(static_cast<int>(size.x) - 8, static_cast<int>(size.y) / 2),
                       !helpers::contains(expandedGroups_, group));
}

void iwInputDistribution::DrawRow(const unsigned listId, const unsigned row, const Rect& area,
                                  const std::optional<DrawPoint>& mousePos)
{
    const unsigned background = mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW);
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    if(listId == ID_List)
    {
        if(row >= listRows_.size())
            return;
        if(!listRows_[row].heading.empty())
        {
            DrawHeading(area, listRows_[row].heading);
            return;
        }
        if(listRows_[row].group)
        {
            DrawRectangle(area, background);
            DrawGroup(*listRows_[row].group, area);
            return;
        }
        const GoodType good = listRows_[row].good;
        const int indent = listRows_[row].isInGroup ? 12 : 0;
        DrawRectangle(area, good == selected_ ? flat::SELECTED : background);
        flat::drawWare(good, Rect(area.getOrigin() + DrawPoint(3 + indent, 1), Extent(20, area.getSize().y - 2u)));
        flat::drawText(Rect(area.getOrigin() + DrawPoint(28 + indent, 0),
                            Extent(area.getSize().x - 32u - static_cast<unsigned>(indent), area.getSize().y)),
                       civ::getWareTitle(good));
        return;
    }
    DrawRectangle(area, background);
    if(IsNarrow())
    {
        if(row >= shareRows_.size())
            return;
        const ShareRow& entry = shareRows_[row];
        if(entry.group)
        {
            DrawRectangle(area, mousePos ? flat::SELECTED : flat::HEADING);
            DrawGroup(*entry.group, area);
            return;
        }
        if(entry.consumer)
        {
            DrawConsumer(entry.good, *entry.consumer, area, mousePos);
            return;
        }
        // Die Ware als Überschrift, rechts ihre Menge
        DrawRectangle(area, mousePos ? flat::SELECTED : flat::HEADING);
        flat::drawWare(entry.good, Rect(area.getOrigin() + DrawPoint(2, 1), Extent(18, area.getSize().y - 2u)));
        const std::string more = entry.numHidden > 0 ? "  +" + helpers::toString(entry.numHidden) : "";
        flat::drawText(Rect(area.getOrigin() + DrawPoint(23, 0),
                            Extent(static_cast<unsigned>(columns_.amount.x) - 25u, area.getSize().y)),
                       civ::getWareTitle(entry.good) + more, flat::TEXT_HEAD);
        flat::drawText(flat::getColumn(area, columns_.amount),
                       withOneDecimal(GetTotalAmount(entry.good), civ::AMOUNT_UNIT), flat::TEXT_HEAD, NormalFont,
                       FontStyle::AlignH::RIGHT);
        return;
    }
    const std::vector<BuildingType>& consumers = GetConsumers();
    if(row < consumers.size())
        DrawConsumer(selected_, consumers[row], area, mousePos);
}

void iwInputDistribution::DrawConsumer(const GoodType good, const BuildingType consumer, const Rect& area,
                                       const std::optional<DrawPoint>& mousePos) const
{
    const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
    const int padding = IsNarrow() ? 1 : 4;
    const auto manual = distribution.GetManualPercent(good, consumer);
    const unsigned percent = manual ? *manual : distribution.GetPercent(good, consumer);
    if(consumer == BuildingType::Headquarters)
        flat::drawTexture(LOADER.GetImageN("io", 83), flat::getColumn(area, columns_.icon, 1));
    else if(consumer == civ::InputTarget::HOUSEHOLDS)
        flat::drawJob(Job::Helper, flat::getColumn(area, columns_.icon, 1));
    else
        flat::drawBuilding(gwv_.GetShownPlayer().nation, consumer, flat::getColumn(area, columns_.icon, 1));
    flat::drawText(flat::getColumn(area, columns_.name), GetConsumerTitle(consumer), flat::TEXT);
    flat::drawBar(flat::getColumn(area, columns_.share, padding), percent, 100, manual ? flat::MANUAL : flat::GOOD,
                  helpers::toString(percent) + "%");
    flat::drawButton(flat::getColumn(area, columns_.mode, padding), manual ? "M" : "A",
                     mousePos && flat::isInColumn(*mousePos, columns_.mode), manual ? flat::MANUAL : flat::TEXT_DIM);
    flat::drawText(flat::getColumn(area, columns_.amount),
                   withOneDecimal(distribution.GetAmount(good, consumer), civ::AMOUNT_UNIT), flat::TEXT, NormalFont,
                   FontStyle::AlignH::RIGHT);
    flat::drawText(flat::getColumn(area, columns_.worth),
                   withOneDecimal(distribution.GetWorthFor(good, consumer), civ::WORTH_UNIT), flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::RIGHT);
}

void iwInputDistribution::ClickRow(const unsigned listId, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(listId == ID_List)
    {
        if(isDrag || row >= listRows_.size())
            return;
        if(const auto group = listRows_[row].group)
            ToggleGroup(*group);
        else if(listRows_[row].good != GoodType::Nothing)
            SelectWare(listRows_[row].good);
        return;
    }
    // Wert unter dem Mauszeiger: am linken Rand 0, am rechten 100 Prozent
    const auto getPercent = [&]() {
        const int offset = std::clamp(pos.x - columns_.share.x, 0, static_cast<int>(columns_.share.width) - 1);
        return std::min(
          (static_cast<unsigned>(offset) * 100u + columns_.share.width / 2u) / (columns_.share.width - 1u), 100u);
    };
    if(IsNarrow())
    {
        if(row >= shareRows_.size())
            return;
        const ShareRow entry = shareRows_[row];
        if(entry.group)
        {
            if(!isDrag)
                ToggleGroup(*entry.group);
            return;
        }
        if(!entry.consumer)
        {
            if(!isDrag)
            {
                expanded_ = expanded_ == entry.good ? GoodType::Nothing : entry.good;
                UpdateShareRows();
            }
            return;
        }
        selected_ = entry.good;
    } else if(row >= GetConsumers().size())
        return;
    const BuildingType consumer = IsNarrow() ? *shareRows_[row].consumer : GetConsumers()[row];
    if(flat::isInColumn(pos, columns_.share))
        SetShare(consumer, getPercent());
    else if(isDrag)
        return;
    else if(flat::isInColumn(pos, columns_.mode))
        ToggleShareMode(consumer);
    else if((flat::isInColumn(pos, columns_.name) || flat::isInColumn(pos, columns_.icon))
            && consumer != BuildingType::Headquarters && consumer != civ::InputTarget::HOUSEHOLDS)
        iwGuide::Open(gwv_, consumer);
}

std::string iwInputDistribution::GetRowTooltip(const unsigned listId, const unsigned row, const DrawPoint& pos)
{
    if(listId == ID_List)
    {
        // Wer wie viel bekommt, ohne die Ware anzuklicken
        if(row < listRows_.size() && listRows_[row].group)
            return GetGroupTooltip(*listRows_[row].group);
        if(row >= listRows_.size() || listRows_[row].good == GoodType::Nothing)
            return "";
        const GoodType good = listRows_[row].good;
        const civ::InputDistribution& distribution = gwv_.GetShownPlayer().GetWareDistribution().GetInputs();
        std::string text = civ::getWareTitle(good) + "\n"
                           + civ::WareGuide::DescribeNumbers(guide_->CalcValues(gwv_.GetShownPlayer(), good)) + "\n";
        const auto it = helpers::find_if(wares_, [good](const WareEntry& ware) { return ware.good == good; });
        for(const BuildingType consumer : it->consumers)
        {
            const unsigned percent = distribution.GetPercent(good, consumer);
            if(percent > 0)
                text += "\n" + helpers::toString(percent) + "% " + GetConsumerTitle(consumer);
        }
        return text;
    }
    if(IsNarrow() ? row >= shareRows_.size() : row >= GetConsumers().size())
        return "";
    if(IsNarrow() && shareRows_[row].group)
        return GetGroupTooltip(*shareRows_[row].group);
    if(IsNarrow() && !shareRows_[row].consumer)
        return civ::getWareTitle(shareRows_[row].good) + "\n"
               + civ::WareGuide::DescribeNumbers(guide_->CalcValues(gwv_.GetShownPlayer(), shareRows_[row].good)) + "\n"
               + (shareRows_[row].numHidden > 0 ? _("Click: show also those who get nothing now") :
                                                  _("Click: show only those who get something"));
    const GoodType good = IsNarrow() ? shareRows_[row].good : selected_;
    if(flat::isInColumn(pos, columns_.share))
        return _("Click or drag: set the share yourself");
    if(flat::isInColumn(pos, columns_.mode))
        return _("Share automatic (A) or set by you (M)");
    if(flat::isInColumn(pos, columns_.amount))
        return _("Pieces in the next 10 minutes");
    if(flat::isInColumn(pos, columns_.worth))
        return _("What one piece is worth here, in minutes of work");
    const BuildingType consumer = IsNarrow() ? *shareRows_[row].consumer : GetConsumers()[row];
    // Schmal gibt es keine Spalte für den Wert
    const std::string worth =
      IsNarrow() ?
        std::string(_("One piece is worth here:")) + " "
          + withOneDecimal(gwv_.GetShownPlayer().GetWareDistribution().GetInputs().GetWorthFor(good, consumer),
                           civ::WORTH_UNIT)
          + "\n" :
        "";
    return worth
           + (consumer == BuildingType::Headquarters || consumer == civ::InputTarget::HOUSEHOLDS ?
                GetConsumerTitle(consumer) :
                guide_->DescribeBuilding(consumer));
}

void iwInputDistribution::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateList();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwInputDistribution::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
    else if(ctrl_id == ID_Default)
        SetDefaults();
    else if(ctrl_id == ID_Group)
    {
        SETTINGS.groupWares.inputDistribution = !SETTINGS.groupWares.inputDistribution;
        UpdateList();
        GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
        GetCtrl<ctrlRowList>(ID_Page)->SetFirstRow(0);
    } else if(ctrl_id == ID_Help)
    {
        WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHelp>(
          _("Input distribution: who gets how much of a ware. It sets itself so that all buildings together make the "
            "highest value from the wares there are. A ware goes where the most would be lost without it. Buildings "
            "that can use a cheaper ware instead get that one.\n\nThe bar shows the share of the consumer, next to it "
            "the pieces in 10 minutes and what one piece is worth to him in minutes of work. Click or drag the bar to "
            "set a share yourself (M), the button switches back to automatic (A). What a consumer with a share set by "
            "you cannot use goes to the others.")));
    }
}

void iwInputDistribution::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdatePlayerSelector(gwv_);
    // Mengen und Abnehmer ändern sich von selbst. Nicht, solange der Spieler einen Balken zieht
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL && !VIDEODRIVER.IsLeftDown())
    {
        lastUpdate_ = now;
        UpdateList();
    }
}

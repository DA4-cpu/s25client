// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwInputDistribution.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/TechTree.h"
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
constexpr int TOP = MARGIN + 30;
constexpr unsigned WIDE_LIST_Y = TOP + 50;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 276;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
/// Überschriften der Spalten über der Liste
constexpr unsigned NARROW_HEAD_HEIGHT = 16;
constexpr unsigned UPDATE_INTERVAL = 500;
constexpr unsigned MAX_REGULATOR = 10;
/// So lange nach einer Änderung zeigt das Fenster den Wert des Spielers statt den des Spiels (Millisekunden)
constexpr unsigned COMMAND_DELAY = 3000;

enum
{
    ID_Search = 1,
    ID_Help,
    ID_Default,
    ID_List,
    ID_Page,
    ID_Tab = 10,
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
    for(unsigned i = 0; i < NUM_TABS; ++i)
        AddFlatButton(ID_Tab + i, DrawPoint(0, 0), Extent(130, 24), "");
    AddFlatButton(ID_Default, DrawPoint(0, 0), Extent(90, 24), _("Default"),
                  _("Everything on this page automatic or as at the start of the game"));
    AddFlatButton(ID_Help, DrawPoint(0, 0), Extent(24, 24), "?", _("Help"));

    AddSearch(ID_Search, DrawPoint(0, 0), LIST_WIDTH);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("In use"), gettext_noop("Wares your buildings share in the next 10 minutes")},
       {gettext_noop("All"), gettext_noop("All wares at least two kinds of buildings need")},
       {gettext_noop("Set by me"), gettext_noop("Wares with a share set by you")}}};
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(70, 20), _(filters[i].first), _(filters[i].second));
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_LIST_ROW_HEIGHT);
    AddRowList(ID_Page, DrawPoint(0, 0), Extent(PAGE_WIDTH, 100), WIDE_PAGE_ROW_HEIGHT);
    FindWares();
    UpdateList();
    StartLayout();
    const std::vector<GoodType> shown = GetShownWares();
    if(!shown.empty())
        SelectWare(shown.front());
    else if(!wares_.empty())
    {
        SetFilter(Filter::All);
        SelectWare(wares_.front().good);
    }
    SetTab(Tab::Wares);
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
    const bool isWares = tab_ == Tab::Wares;
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    auto* page = GetCtrl<ctrlRowList>(ID_Page);
    const std::array<const char*, NUM_TABS> tabs = {gettext_noop("Wares"), gettext_noop("Knowledge"),
                                                    gettext_noop("Tool materials")};
    columns_ = Columns();
    if(IsNarrow())
    {
        constexpr int x = NARROW_MARGIN;
        const unsigned width = size.x - 2u * NARROW_MARGIN;
        int y = NARROW_MARGIN;
        PlaceRow(ID_Tab, NUM_TABS, DrawPoint(x, y), width, 20);
        y += 22;
        const unsigned searchWidth = width - 90u;
        Place(ID_Search, DrawPoint(x, y), Extent(searchWidth, 20));
        Place(ID_Default, DrawPoint(x + static_cast<int>(searchWidth) + 2, y), Extent(66, 20));
        Place(ID_Help, DrawPoint(x + static_cast<int>(width) - 20, y), Extent(20, 20));
        y += 22;
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(x, y), width, 18);
        y += 20;
        list->SetRowHeight(NARROW_ROW_HEIGHT);
        page->SetRowHeight(NARROW_ROW_HEIGHT);
        const int bottom = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN);
        if(isWares)
        {
            pageHeadPos_ = DrawPoint(x, y);
            y += static_cast<int>(NARROW_HEAD_HEIGHT);
            Place(ID_Page, DrawPoint(x, y), Extent(width, static_cast<unsigned>(std::max(0, bottom - y))));
        } else
        {
            // Zwei Zeilen Erklärung über den Reglern
            pageHeadPos_ = DrawPoint(x, y);
            Place(ID_Page, DrawPoint(x, y + 38), Extent(width, static_cast<unsigned>(std::max(0, bottom - y - 38))));
        }
        pageWidth_ = width;
        const auto right = static_cast<int>(page->GetRowWidth());
        columns_.amount = {right - 38, 36};
        columns_.mode = {columns_.amount.x - 18, 16};
        columns_.share = {columns_.mode.x - 62, 58};
        // Die Abnehmer stehen eingerückt unter ihrer Ware
        columns_.icon = {10, 20};
        columns_.name = {33, static_cast<unsigned>(columns_.share.x - 35)};
    } else
    {
        for(unsigned i = 0; i < NUM_TABS; ++i)
        {
            Place(ID_Tab + i, DrawPoint(MARGIN + static_cast<int>(i) * 134, MARGIN), Extent(130, 24));
            GetCtrl<ctrlFlatButton>(ID_Tab + i)->SetFont(NormalFont);
        }
        Place(ID_Default, DrawPoint(PAGE_X + static_cast<int>(PAGE_WIDTH) - 118, MARGIN), Extent(90, 24));
        Place(ID_Help, DrawPoint(PAGE_X + static_cast<int>(PAGE_WIDTH) - 24, MARGIN), Extent(24, 24));
        Place(ID_Search, DrawPoint(MARGIN, TOP), Extent(LIST_WIDTH, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(MARGIN, TOP + 26), LIST_WIDTH, 20);
        list->SetRowHeight(WIDE_LIST_ROW_HEIGHT);
        page->SetRowHeight(WIDE_PAGE_ROW_HEIGHT);
        const unsigned height = size.y - WIDE_LIST_Y - MARGIN;
        Place(ID_List, DrawPoint(MARGIN, WIDE_LIST_Y), Extent(LIST_WIDTH, height));
        Place(ID_Page, DrawPoint(PAGE_X, WIDE_LIST_Y), Extent(PAGE_WIDTH, height));
        pageHeadPos_ = DrawPoint(PAGE_X, TOP);
        pageWidth_ = PAGE_WIDTH;
        columns_.icon = {4, 28};
        columns_.name = {36, 150};
        columns_.share = {190, 170};
        columns_.mode = {364, 24};
        columns_.amount = {394, 60};
        columns_.worth = {460, 60};
    }
    for(unsigned i = 0; i < NUM_TABS; ++i)
    {
        auto* button = GetCtrl<ctrlFlatButton>(ID_Tab + i);
        // Schmal passt nur ein Wort auf den Knopf
        const bool isShort = IsNarrow() && static_cast<Tab>(i) == Tab::ToolMaterials;
        button->SetText(isShort ? _("Tools") : _(tabs[i]));
        button->SetTooltip(isShort ? _(tabs[i]) : "");
        button->SetVisible(HasTab(static_cast<Tab>(i)));
    }
    GetCtrl<Window>(ID_Search)->SetVisible(isWares);
    list->SetVisible(isWares && !IsNarrow());
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        GetCtrl<Window>(ID_Filter + i)->SetVisible(isWares);
    if(ShowsShareRows())
        UpdateShareRows();
    else
        page->SetNumRows(static_cast<unsigned>(isWares ? GetConsumers().size() : regulatorNames_.size()));
}

void iwInputDistribution::UpdateShareRows()
{
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    shareRows_.clear();
    for(const ListRow& listRow : listRows_)
    {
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
        result.push_back(row.consumer ? GetConsumerTitle(*row.consumer) : civ::getWareTitle(row.good));
    return result;
}

bool iwInputDistribution::HasTab(const Tab tab) const
{
    const civ::Content& content = civ::getActiveContent();
    switch(tab)
    {
        case Tab::Wares: return true;
        case Tab::Knowledge: return !content.GetKnowledgeMedia().empty();
        case Tab::ToolMaterials: return content.HasToolReform();
    }
    return false;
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
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    listRows_.clear();
    std::optional<civ::WareCategory> last;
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
        const civ::WareCategory category = guide_->GetCategory(ware.good);
        if(last != category)
            listRows_.push_back({_(civ::getCategoryTitle(category))});
        last = category;
        listRows_.push_back({"", ware.good});
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(listRows_.size()));
    if(ShowsShareRows())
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

void iwInputDistribution::SelectWare(const GoodType good)
{
    selected_ = good;
    if(tab_ == Tab::Wares && !IsNarrow())
    {
        auto* page = GetCtrl<ctrlRowList>(ID_Page);
        page->SetNumRows(static_cast<unsigned>(GetConsumers().size()));
        page->SetFirstRow(0);
    }
}

void iwInputDistribution::SetTab(const Tab tab)
{
    if(!HasTab(tab))
        return;
    tab_ = tab;
    CheckButton(ID_Tab, NUM_TABS, static_cast<unsigned>(tab));
    regulatorChanged_ = false;
    regulatorNames_.clear();
    if(tab == Tab::Knowledge)
        regulatorNames_ = {_("Agriculture (LWP)"), _("Industry (IWP)"), _("Military (MWP)")};
    else if(tab == Tab::ToolMaterials)
    {
        for(const civ::ToolMaterial& material : civ::getActiveContent().GetToolMaterials())
            regulatorNames_.push_back(civ::splitName(material.title));
    }
    ReadRegulators();
    Layout(GetIwSize());
    GetCtrl<ctrlRowList>(ID_Page)->SetFirstRow(0);
}

void iwInputDistribution::ReadRegulators()
{
    if(tab_ == Tab::Wares)
        return;
    const civ::PlayerResearch& research = gwv_.GetPlayer().GetResearch();
    if(tab_ == Tab::Knowledge)
    {
        const auto values = research.GetKnowledgeDistribution(gwv_.GetWorld().GetTechTree());
        regulators_ = {values[civ::KnowledgeType::Agriculture], values[civ::KnowledgeType::Industry],
                       values[civ::KnowledgeType::Military]};
    } else
        regulators_ = research.GetToolMaterialPriorities(civ::getActiveContent());
}

void iwInputDistribution::SetRegulator(const unsigned idx, const unsigned value)
{
    if(isReplay_ || idx >= regulators_.size() || regulators_[idx] == value || value > MAX_REGULATOR)
        return;
    regulators_[idx] = static_cast<uint8_t>(value);
    regulatorChanged_ = true;
    regulatorChangedTime_ = VIDEODRIVER.GetTickCount();
    if(tab_ == Tab::Knowledge)
        gcFactory_.SetKnowledgeDistribution({regulators_[0], regulators_[1], regulators_[2]});
    else if(tab_ == Tab::ToolMaterials)
        gcFactory_.SetToolMaterialPriorities(regulators_);
}

void iwInputDistribution::SetShare(const BuildingType consumer, const unsigned percent)
{
    if(isReplay_ || selected_ == GoodType::Nothing)
        return;
    const auto manual = gwv_.GetPlayer().GetWareDistribution().GetInputs().GetManualPercent(selected_, consumer);
    if(!manual || *manual != percent)
        gcFactory_.SetInputShare(selected_, consumer, static_cast<uint8_t>(std::min(percent, 100u)));
}

void iwInputDistribution::ToggleShareMode(const BuildingType consumer)
{
    if(isReplay_ || selected_ == GoodType::Nothing)
        return;
    // Automatisch: der Anteil, der gerade gezeigt wird, bleibt. Von Hand: wieder automatisch
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    if(distribution.GetManualPercent(selected_, consumer))
        gcFactory_.SetInputShare(selected_, consumer, std::nullopt);
    else
        gcFactory_.SetInputShare(selected_, consumer,
                                 static_cast<uint8_t>(distribution.GetPercent(selected_, consumer)));
}

void iwInputDistribution::SetDefaults()
{
    if(isReplay_)
        return;
    const civ::Content& content = civ::getActiveContent();
    if(tab_ == Tab::Wares)
    {
        // Alle Anteile wieder automatisch
        const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
        for(const WareEntry& ware : wares_)
        {
            for(const BuildingType consumer : ware.consumers)
            {
                if(distribution.GetManualPercent(ware.good, consumer))
                    gcFactory_.SetInputShare(ware.good, consumer, std::nullopt);
            }
        }
        return;
    }
    if(tab_ == Tab::Knowledge)
    {
        const auto& defaults = content.GetDefaultKnowledgeDistribution();
        regulators_ = {defaults[civ::KnowledgeType::Agriculture], defaults[civ::KnowledgeType::Industry],
                       defaults[civ::KnowledgeType::Military]};
        gcFactory_.SetKnowledgeDistribution({regulators_[0], regulators_[1], regulators_[2]});
    } else
    {
        regulators_.clear();
        for(const civ::ToolMaterial& material : content.GetToolMaterials())
            regulators_.push_back(material.defaultPriority);
        gcFactory_.SetToolMaterialPriorities(regulators_);
    }
    regulatorChanged_ = true;
    regulatorChangedTime_ = VIDEODRIVER.GetTickCount();
}

void iwInputDistribution::DrawContent()
{
    // Kopf der Abnehmer: die Ware mit ihrer Menge, darunter die Spalten
    const DrawPoint pos = GetContentPos(pageHeadPos_);
    if(tab_ != Tab::Wares)
    {
        const std::string text = tab_ == Tab::Knowledge ?
                                   _("Which knowledge media workshops make. Higher: more of them, 0: none") :
                                   _("Which tool buildings order first. Higher: preferred, 0: never");
        int y = 0;
        for(const std::string& line : flat::wrapText(text, pageWidth_))
        {
            flat::drawText(Rect(pos + DrawPoint(0, y), Extent(pageWidth_, 18)), line, flat::TEXT);
            y += 18;
        }
        return;
    }
    if(!IsNarrow())
    {
        if(selected_ == GoodType::Nothing)
            return;
        const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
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

void iwInputDistribution::DrawRow(const unsigned listId, const unsigned row, const Rect& area,
                                  const std::optional<DrawPoint>& mousePos)
{
    const unsigned background = mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW);
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    if(listId == ID_List)
    {
        if(row >= listRows_.size())
            return;
        if(!listRows_[row].heading.empty())
        {
            DrawHeading(area, listRows_[row].heading);
            return;
        }
        const GoodType good = listRows_[row].good;
        DrawRectangle(area, good == selected_ ? flat::SELECTED : background);
        flat::drawWare(good, Rect(area.getOrigin() + DrawPoint(3, 1), Extent(20, area.getSize().y - 2u)));
        flat::drawText(Rect(area.getOrigin() + DrawPoint(28, 0), Extent(area.getSize().x - 32u, area.getSize().y)),
                       civ::getWareTitle(good));
        return;
    }
    DrawRectangle(area, background);
    const int padding = IsNarrow() ? 1 : 4;
    if(tab_ != Tab::Wares)
    {
        if(row >= regulatorNames_.size() || row >= regulators_.size())
            return;
        flat::drawText(Rect(area.getOrigin() + DrawPoint(4, 0),
                            Extent(static_cast<unsigned>(columns_.share.x) - 8u, area.getSize().y)),
                       regulatorNames_[row]);
        flat::drawBar(flat::getColumn(area, columns_.share, padding), regulators_[row], MAX_REGULATOR, flat::SELECTED,
                      helpers::toString(regulators_[row]));
        return;
    }
    if(ShowsShareRows())
    {
        if(row >= shareRows_.size())
            return;
        const ShareRow& entry = shareRows_[row];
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
        civ::Amount total = 0;
        const auto it = helpers::find_if(wares_, [&](const WareEntry& ware) { return ware.good == entry.good; });
        for(const BuildingType consumer : it->consumers)
            total += distribution.GetAmount(entry.good, consumer);
        flat::drawText(flat::getColumn(area, columns_.amount), withOneDecimal(total, civ::AMOUNT_UNIT), flat::TEXT_HEAD,
                       NormalFont, FontStyle::AlignH::RIGHT);
        return;
    }
    const std::vector<BuildingType>& consumers = GetConsumers();
    if(row < consumers.size())
        DrawConsumer(selected_, consumers[row], area, mousePos);
}

void iwInputDistribution::DrawConsumer(const GoodType good, const BuildingType consumer, const Rect& area,
                                       const std::optional<DrawPoint>& mousePos) const
{
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    const int padding = IsNarrow() ? 1 : 4;
    const auto manual = distribution.GetManualPercent(good, consumer);
    const unsigned percent = manual ? *manual : distribution.GetPercent(good, consumer);
    if(consumer == BuildingType::Headquarters)
        flat::drawTexture(LOADER.GetImageN("io", 83), flat::getColumn(area, columns_.icon, 1));
    else if(consumer == civ::InputTarget::HOUSEHOLDS)
        flat::drawJob(Job::Helper, flat::getColumn(area, columns_.icon, 1));
    else
        flat::drawBuilding(gwv_.GetPlayer().nation, consumer, flat::getColumn(area, columns_.icon, 1));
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
        if(!isDrag && row < listRows_.size() && listRows_[row].good != GoodType::Nothing)
            SelectWare(listRows_[row].good);
        return;
    }
    // Wert unter dem Mauszeiger: am linken Rand 0, am rechten der höchste
    const auto getValue = [&](const unsigned maximum) {
        const int offset = std::clamp(pos.x - columns_.share.x, 0, static_cast<int>(columns_.share.width) - 1);
        return (static_cast<unsigned>(offset) * maximum + columns_.share.width / 2u) / (columns_.share.width - 1u);
    };
    const bool isOnBar = flat::isInColumn(pos, columns_.share) || isDrag;
    if(tab_ != Tab::Wares)
    {
        if(isOnBar)
            SetRegulator(row, std::min(getValue(MAX_REGULATOR), MAX_REGULATOR));
        return;
    }
    if(ShowsShareRows())
    {
        if(row >= shareRows_.size())
            return;
        const ShareRow entry = shareRows_[row];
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
    const BuildingType consumer = ShowsShareRows() ? *shareRows_[row].consumer : GetConsumers()[row];
    if(flat::isInColumn(pos, columns_.share))
        SetShare(consumer, std::min(getValue(100), 100u));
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
        if(row >= listRows_.size() || listRows_[row].good == GoodType::Nothing)
            return "";
        const GoodType good = listRows_[row].good;
        const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
        std::string text = civ::getWareTitle(good);
        const auto it = helpers::find_if(wares_, [good](const WareEntry& ware) { return ware.good == good; });
        for(const BuildingType consumer : it->consumers)
        {
            const unsigned percent = distribution.GetPercent(good, consumer);
            if(percent > 0)
                text += "\n" + helpers::toString(percent) + "% " + GetConsumerTitle(consumer);
        }
        return text;
    }
    if(tab_ != Tab::Wares)
        return flat::isInColumn(pos, columns_.share) ? _("Click or drag to change") : "";
    if(ShowsShareRows() ? row >= shareRows_.size() : row >= GetConsumers().size())
        return "";
    if(ShowsShareRows() && !shareRows_[row].consumer)
        return civ::getWareTitle(shareRows_[row].good) + "\n"
               + (shareRows_[row].numHidden > 0 ? _("Click: show also those who get nothing now") :
                                                  _("Click: show only those who get something"));
    const GoodType good = ShowsShareRows() ? shareRows_[row].good : selected_;
    if(flat::isInColumn(pos, columns_.share))
        return _("Click or drag: set the share yourself");
    if(flat::isInColumn(pos, columns_.mode))
        return _("Share automatic (A) or set by you (M)");
    if(flat::isInColumn(pos, columns_.amount))
        return _("Pieces in the next 10 minutes");
    if(flat::isInColumn(pos, columns_.worth))
        return _("What one piece is worth here, in minutes of work");
    const BuildingType consumer = ShowsShareRows() ? *shareRows_[row].consumer : GetConsumers()[row];
    // Schmal gibt es keine Spalte für den Wert
    const std::string worth =
      IsNarrow() ? std::string(_("One piece is worth here:")) + " "
                     + withOneDecimal(gwv_.GetPlayer().GetWareDistribution().GetInputs().GetWorthFor(good, consumer),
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
    if(ctrl_id >= ID_Tab && ctrl_id < ID_Tab + NUM_TABS)
        SetTab(static_cast<Tab>(ctrl_id - ID_Tab));
    else if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
        SetFilter(static_cast<Filter>(ctrl_id - ID_Filter));
    else if(ctrl_id == ID_Default)
        SetDefaults();
    else if(ctrl_id == ID_Help)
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
    if(tab_ == Tab::Wares)
    {
        // Mengen und Abnehmer ändern sich von selbst. Nicht, solange der Spieler einen Balken zieht
        const unsigned now = VIDEODRIVER.GetTickCount();
        if(now - lastUpdate_ >= UPDATE_INTERVAL && !VIDEODRIVER.IsLeftDown())
        {
            lastUpdate_ = now;
            UpdateList();
        }
        return;
    }
    if(regulatorChanged_ && VIDEODRIVER.GetTickCount() - regulatorChangedTime_ < COMMAND_DELAY)
        return;
    regulatorChanged_ = false;
    ReadRegulators();
}

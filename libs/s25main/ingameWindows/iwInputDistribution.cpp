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
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

namespace {
constexpr unsigned MARGIN = 8;
constexpr unsigned LIST_WIDTH = 240;
constexpr unsigned PAGE_WIDTH = 540;
constexpr unsigned CONTENT_HEIGHT = 460;
constexpr unsigned LIST_ROW_HEIGHT = 22;
constexpr unsigned PAGE_ROW_HEIGHT = 30;
constexpr int PAGE_X = LIST_WIDTH + 2 * MARGIN;
constexpr int TOP = MARGIN + 30;
constexpr unsigned MAX_REGULATOR = 10;
/// So lange nach einer Änderung zeigt das Fenster den Wert des Spielers statt den des Spiels (Millisekunden)
constexpr unsigned COMMAND_DELAY = 3000;

struct ColumnArea
{
    int x;
    unsigned width;
};
constexpr ColumnArea COL_ICON{4, 28};
constexpr ColumnArea COL_NAME{36, 150};
constexpr ColumnArea COL_SHARE{190, 170};
constexpr ColumnArea COL_MODE{364, 24};
constexpr ColumnArea COL_AMOUNT{394, 60};
constexpr ColumnArea COL_WORTH{460, 60};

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

Rect getColumn(const Rect& row, const ColumnArea& column, const int padding = 0)
{
    return Rect(row.getOrigin() + DrawPoint(column.x, padding),
                Extent(column.width, row.getSize().y - 2u * static_cast<unsigned>(padding)));
}

bool isInColumn(const DrawPoint& pos, const ColumnArea& column)
{
    return pos.x >= column.x && pos.x < column.x + static_cast<int>(column.width);
}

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
    : iwFlat(CGI_DISTRIBUTION, IngameWindow::posLastOrCenter,
             Extent(LIST_WIDTH + PAGE_WIDTH + 3u * MARGIN, CONTENT_HEIGHT), _("Input distribution")),
      gwv_(gwv), gcFactory_(gcFactory), guide_(getWareGuide(gwv.GetWorld())), isReplay_(GAMECLIENT.IsReplayModeOn())
{
    const std::array<const char*, NUM_TABS> tabs = {gettext_noop("Wares"), gettext_noop("Knowledge"),
                                                    gettext_noop("Tool materials")};
    for(unsigned i = 0; i < NUM_TABS; ++i)
        AddFlatButton(ID_Tab + i, DrawPoint(MARGIN + i * 134, MARGIN), Extent(130, 24), _(tabs[i]))
          ->SetVisible(HasTab(static_cast<Tab>(i)));
    AddFlatButton(ID_Default, DrawPoint(PAGE_X + PAGE_WIDTH - 118, MARGIN), Extent(90, 24), _("Default"),
                  _("Everything on this page automatic or as at the start of the game"));
    AddFlatButton(ID_Help, DrawPoint(PAGE_X + PAGE_WIDTH - 24, MARGIN), Extent(24, 24), "?", _("Help"));

    AddSearch(ID_Search, DrawPoint(MARGIN, TOP), LIST_WIDTH);
    const std::array<std::pair<const char*, const char*>, NUM_FILTERS> filters = {
      {{gettext_noop("In use"), gettext_noop("Wares your buildings share in the next 10 minutes")},
       {gettext_noop("All"), gettext_noop("All wares at least two kinds of buildings need")},
       {gettext_noop("Set by me"), gettext_noop("Wares with a share set by you")}}};
    constexpr unsigned filterWidth = (LIST_WIDTH - 2u * (NUM_FILTERS - 1u)) / NUM_FILTERS;
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(MARGIN + i * (filterWidth + 2u), TOP + 26), Extent(filterWidth, 20),
                      _(filters[i].first), _(filters[i].second));
    AddRowList(ID_List, DrawPoint(MARGIN, TOP + 50), Extent(LIST_WIDTH, CONTENT_HEIGHT - TOP - 50u - MARGIN),
               LIST_ROW_HEIGHT);
    AddRowList(ID_Page, DrawPoint(PAGE_X, TOP + 50), Extent(PAGE_WIDTH, CONTENT_HEIGHT - TOP - 50u - MARGIN),
               PAGE_ROW_HEIGHT);
    FindWares();
    UpdateList();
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
    return consumer == BuildingType::Headquarters ? _("Construction sites") : civ::getBuildingTitle(consumer);
}

void iwInputDistribution::SelectWare(const GoodType good)
{
    selected_ = good;
    if(tab_ == Tab::Wares)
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
    const bool isWares = tab == Tab::Wares;
    for(const unsigned id : {ID_Search, ID_List})
        GetCtrl<Window>(id)->SetVisible(isWares);
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        GetCtrl<Window>(ID_Filter + i)->SetVisible(isWares);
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
    auto* page = GetCtrl<ctrlRowList>(ID_Page);
    page->SetNumRows(static_cast<unsigned>(isWares ? GetConsumers().size() : regulatorNames_.size()));
    page->SetFirstRow(0);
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
    // Kopf der rechten Seite: die Ware mit ihrer Menge, darunter die Spalten
    const DrawPoint pos = GetContentPos(DrawPoint(PAGE_X, TOP));
    if(tab_ != Tab::Wares)
    {
        const std::string text = tab_ == Tab::Knowledge ?
                                   _("Which knowledge media workshops make. Higher: more of them, 0: none") :
                                   _("Which tool buildings order first. Higher: preferred, 0: never");
        flat::drawText(Rect(pos, Extent(PAGE_WIDTH, 24)), text, flat::TEXT);
        return;
    }
    if(selected_ == GoodType::Nothing)
        return;
    const civ::InputDistribution& distribution = gwv_.GetPlayer().GetWareDistribution().GetInputs();
    civ::Amount total = 0;
    for(const BuildingType consumer : GetConsumers())
        total += distribution.GetAmount(selected_, consumer);
    flat::drawWare(selected_, Rect(pos, Extent(26, 26)));
    flat::drawText(Rect(pos + DrawPoint(34, 0), Extent(240, 26)), civ::getWareTitle(selected_), flat::TEXT_HEAD,
                   LargeFont);
    flat::drawText(Rect(pos + DrawPoint(280, 0), Extent(PAGE_WIDTH - 280u, 26)),
                   distribution.IsActive() ? withOneDecimal(total, civ::AMOUNT_UNIT) + " " + _("pieces in 10 minutes") :
                                             std::string(_("Not computed yet")),
                   flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    const Rect header(pos + DrawPoint(0, 30), Extent(PAGE_WIDTH - 14u, 18));
    flat::drawText(getColumn(header, COL_NAME), _("Goes to"), flat::TEXT_DIM, NormalFont);
    flat::drawText(getColumn(header, COL_SHARE), _("Share"), flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    flat::drawText(getColumn(header, ColumnArea{COL_MODE.x - 4, COL_MODE.width + 8u}), "A/M", flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::CENTER);
    flat::drawText(getColumn(header, COL_AMOUNT), _("Pieces"), flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(getColumn(header, COL_WORTH), _("Worth"), flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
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
        flat::drawWare(good, Rect(area.getOrigin() + DrawPoint(3, 1), Extent(20, 20)));
        flat::drawText(Rect(area.getOrigin() + DrawPoint(28, 0), Extent(area.getSize().x - 32u, area.getSize().y)),
                       civ::getWareTitle(good));
        return;
    }
    DrawRectangle(area, background);
    if(tab_ != Tab::Wares)
    {
        if(row >= regulatorNames_.size() || row >= regulators_.size())
            return;
        flat::drawText(Rect(area.getOrigin() + DrawPoint(8, 0), Extent(178, area.getSize().y)), regulatorNames_[row]);
        flat::drawBar(getColumn(area, COL_SHARE, 5), regulators_[row], MAX_REGULATOR, flat::SELECTED,
                      helpers::toString(regulators_[row]));
        return;
    }
    const std::vector<BuildingType>& consumers = GetConsumers();
    if(row >= consumers.size())
        return;
    const BuildingType consumer = consumers[row];
    const auto manual = distribution.GetManualPercent(selected_, consumer);
    const unsigned percent = manual ? *manual : distribution.GetPercent(selected_, consumer);
    if(consumer == BuildingType::Headquarters)
        flat::drawTexture(LOADER.GetImageN("io", 83), getColumn(area, COL_ICON, 1));
    else
        flat::drawBuilding(gwv_.GetPlayer().nation, consumer, getColumn(area, COL_ICON, 1));
    flat::drawText(getColumn(area, COL_NAME), GetConsumerTitle(consumer), flat::TEXT);
    flat::drawBar(getColumn(area, COL_SHARE, 5), percent, 100, manual ? flat::MANUAL : flat::GOOD,
                  helpers::toString(percent) + "%");
    flat::drawButton(getColumn(area, COL_MODE, 5), manual ? "M" : "A", mousePos && isInColumn(*mousePos, COL_MODE),
                     manual ? flat::MANUAL : flat::TEXT_DIM);
    flat::drawText(getColumn(area, COL_AMOUNT),
                   withOneDecimal(distribution.GetAmount(selected_, consumer), civ::AMOUNT_UNIT), flat::TEXT,
                   NormalFont, FontStyle::AlignH::RIGHT);
    flat::drawText(getColumn(area, COL_WORTH),
                   withOneDecimal(distribution.GetWorthFor(selected_, consumer), civ::WORTH_UNIT), flat::TEXT_DIM,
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
        const int offset = std::clamp(pos.x - COL_SHARE.x, 0, static_cast<int>(COL_SHARE.width) - 1);
        return (static_cast<unsigned>(offset) * maximum + COL_SHARE.width / 2u) / (COL_SHARE.width - 1u);
    };
    const bool isOnBar = isInColumn(pos, COL_SHARE) || isDrag;
    if(tab_ != Tab::Wares)
    {
        if(isOnBar)
            SetRegulator(row, std::min(getValue(MAX_REGULATOR), MAX_REGULATOR));
        return;
    }
    if(row >= GetConsumers().size())
        return;
    const BuildingType consumer = GetConsumers()[row];
    if(isInColumn(pos, COL_SHARE))
        SetShare(consumer, std::min(getValue(100), 100u));
    else if(isDrag)
        return;
    else if(isInColumn(pos, COL_MODE))
        ToggleShareMode(consumer);
    else if((isInColumn(pos, COL_NAME) || isInColumn(pos, COL_ICON)) && consumer != BuildingType::Headquarters)
        iwGuide::Open(gwv_, consumer);
}

std::string iwInputDistribution::GetRowTooltip(const unsigned listId, const unsigned row, const DrawPoint& pos)
{
    if(listId == ID_List)
        return "";
    if(tab_ != Tab::Wares)
        return isInColumn(pos, COL_SHARE) ? _("Click or drag to change") : "";
    if(row >= GetConsumers().size())
        return "";
    if(isInColumn(pos, COL_SHARE))
        return _("Click or drag: set the share yourself");
    if(isInColumn(pos, COL_MODE))
        return _("Share automatic (A) or set by you (M)");
    if(isInColumn(pos, COL_AMOUNT))
        return _("Pieces in the next 10 minutes");
    if(isInColumn(pos, COL_WORTH))
        return _("What one piece is worth here, in minutes of work");
    const BuildingType consumer = GetConsumers()[row];
    return consumer == BuildingType::Headquarters ? "" : guide_->DescribeBuilding(consumer);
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
        return;
    if(regulatorChanged_ && VIDEODRIVER.GetTickCount() - regulatorChangedTime_ < COMMAND_DELAY)
        return;
    regulatorChanged_ = false;
    ReadRegulators();
}

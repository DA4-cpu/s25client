// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwGuide.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/ctrlWareBar.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "dwellingRows.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwHelp.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <sstream>
#include <utility>

namespace {
constexpr unsigned LIST_WIDTH = 240;
constexpr unsigned PAGE_WIDTH = 520;
constexpr unsigned MARGIN = 8;
constexpr unsigned WIDE_ROW_HEIGHT = 20;
constexpr unsigned WIDE_LIST_Y = MARGIN + 78;
constexpr unsigned NUM_TABS = 3;
/// So oft liest die Seite ihre Zahlen neu (ms)
constexpr unsigned UPDATE_INTERVAL = 1000;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 268;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned ICON_SIZE = 20;
constexpr unsigned HEADER_HEIGHT = 46;
constexpr unsigned NUM_FILTERS = 3;
constexpr unsigned INDENT = 12;
/// Platz zwischen zwei Stücken einer Zeile
constexpr unsigned GAP = 6;
/// 20 GFs sind bei normaler Geschwindigkeit 1 Sekunde
constexpr unsigned GFS_PER_SECOND = 20;

enum
{
    ID_Buildings = 1,
    ID_Wares,
    ID_Tags,
    ID_Player,
    ID_Search,
    ID_Filter,
    ID_List = ID_Filter + NUM_FILTERS,
    ID_Page,
    ID_Back,
    ID_Pin
};

/// Die zuletzt gezeigte Seite: Das Fenster öffnet sich wieder mit ihr
iwGuide::Entry lastEntry = BuildingType::Woodcutter;

BuildingType getBuildingOf(const iwGuide::Entry& entry)
{
    return std::get<BuildingType>(entry);
}
bool isBuilding(const iwGuide::Entry& entry)
{
    return std::holds_alternative<BuildingType>(entry);
}
bool isWare(const iwGuide::Entry& entry)
{
    return std::holds_alternative<GoodType>(entry);
}
GoodType getWareOf(const iwGuide::Entry& entry)
{
    return std::get<GoodType>(entry);
}
unsigned getGroupOf(const iwGuide::Entry& entry)
{
    return std::get<iwGuide::GroupEntry>(entry).group;
}
iwGuide::Tab getTabOf(const iwGuide::Entry& entry)
{
    return isBuilding(entry) ? iwGuide::Tab::Buildings : (isWare(entry) ? iwGuide::Tab::Wares : iwGuide::Tab::Tags);
}

std::string getSizeText(const BuildingType bld)
{
    switch(BUILDING_SIZE[bld])
    {
        case BuildingQuality::Hut: return _("Small building");
        case BuildingQuality::House: return _("Medium building");
        case BuildingQuality::Castle: return _("Large building");
        case BuildingQuality::Mine: return _("Mine, on a mountain");
        case BuildingQuality::Harbor: return _("Large building at a harbor place");
        default: return "";
    }
}
} // namespace

iwGuide::iwGuide(const GameWorldViewer& gwv, const Entry& entry)
    : iwFlat(CGI_GUIDE, FlatWidths{LIST_WIDTH + PAGE_WIDTH + 3u * MARGIN, NARROW_WIDTH}, _("Wares and buildings")),
      gwv_(gwv), guide_(getWareGuide(gwv.GetWorld())), entry_(entry),
      buildingNums_(gwv.GetShownPlayer().GetBuildingRegister().GetBuildingNums())
{
    AddFlatButton(ID_Buildings, DrawPoint(0, 0), Extent(100, 24), _("Buildings"));
    AddFlatButton(ID_Wares, DrawPoint(0, 0), Extent(100, 24), _("Wares"));
    AddFlatButton(ID_Tags, DrawPoint(0, 0), Extent(100, 24), _("Tags"),
                  _("Groups of wares that replace each other, for example Fibers, with all their wares"));
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), LIST_WIDTH, gwv);
    AddSearch(ID_Search, DrawPoint(0, 0), LIST_WIDTH);
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
        AddFlatButton(ID_Filter + i, DrawPoint(0, 0), Extent(70, 20), "");
    AddRowList(ID_List, DrawPoint(0, 0), Extent(LIST_WIDTH, 100), WIDE_ROW_HEIGHT);
    AddFlatButton(ID_Back, DrawPoint(0, 0), Extent(60, 22), _("Back"), _("Back to the page before"));
    AddFlatButton(ID_Pin, DrawPoint(0, 0), Extent(100, 20), "",
                  _("The ware bar at the top shows your pinned wares with the filter \"My selection\""));
    AddRowList(ID_Page, DrawPoint(0, 0), Extent(PAGE_WIDTH, 100), WIDE_ROW_HEIGHT);
    SetTab(getTabOf(entry));
    StartLayout();
    UpdatePage();
}

unsigned iwGuide::GetWideHeight() const
{
    // Alle Gebäude auf einmal
    return WIDE_LIST_Y + static_cast<unsigned>(guide_->GetBuildings().size()) * WIDE_ROW_HEIGHT + MARGIN;
}

void iwGuide::Layout(const Extent& size)
{
    auto* list = GetCtrl<ctrlRowList>(ID_List);
    auto* page = GetCtrl<ctrlRowList>(ID_Page);
    const unsigned rowHeight = IsNarrow() ? NARROW_ROW_HEIGHT : WIDE_ROW_HEIGHT;
    list->SetRowHeight(rowHeight);
    page->SetRowHeight(rowHeight);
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
        PlaceRow(ID_Buildings, NUM_TABS, DrawPoint(x, y), width, 20);
        y += 22;
        Place(ID_Search, DrawPoint(x, y), Extent(width, 20));
        y += 22;
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(x, y), width, 18);
        y += 20;
        // Die Seite ist so hoch wie ihr Text, höchstens zwei Drittel. Den Rest bekommt die Liste
        page->Resize(Extent(width, rowHeight));
        MakeLines();
        const int bottom = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN);
        const int available = std::max(0, bottom - y - static_cast<int>(HEADER_HEIGHT) - 4);
        const int maxRows = available * 2 / 3 / static_cast<int>(rowHeight);
        const int pageHeight = std::min(static_cast<int>(lines_.size()), maxRows) * static_cast<int>(rowHeight);
        Place(ID_List, DrawPoint(x, y), Extent(width, static_cast<unsigned>(available - pageHeight)));
        Place(ID_Page, DrawPoint(x, bottom - pageHeight), Extent(width, static_cast<unsigned>(pageHeight)));
        pageHeadPos_ = DrawPoint(x, bottom - pageHeight - static_cast<int>(HEADER_HEIGHT));
        pageWidth_ = width;
    } else
    {
        // Die Liste behält ihre Breite, die Seite bekommt den Rest
        constexpr int pageX = LIST_WIDTH + 2 * MARGIN;
        const unsigned pageWidth = size.x - LIST_WIDTH - 3u * MARGIN;
        PlaceRow(ID_Buildings, NUM_TABS, DrawPoint(MARGIN, MARGIN), LIST_WIDTH, 24);
        Place(ID_Search, DrawPoint(MARGIN, MARGIN + 28), Extent(LIST_WIDTH, 22));
        PlaceRow(ID_Filter, NUM_FILTERS, DrawPoint(MARGIN, MARGIN + 54), LIST_WIDTH, 20);
        unsigned listY = WIDE_LIST_Y;
        if(HasPlayerSelector())
        {
            PlacePlayerSelector(DrawPoint(MARGIN, static_cast<int>(listY)), LIST_WIDTH);
            listY += 24;
        }
        Place(ID_List, DrawPoint(MARGIN, static_cast<int>(listY)),
              Extent(LIST_WIDTH, size.y - std::min(size.y, listY + MARGIN)));
        Place(ID_Page, DrawPoint(pageX, MARGIN + HEADER_HEIGHT),
              Extent(pageWidth, size.y - std::min(size.y, HEADER_HEIGHT + 2u * MARGIN)));
        MakeLines();
        pageHeadPos_ = DrawPoint(pageX, MARGIN);
        pageWidth_ = pageWidth;
    }
    const int right = pageHeadPos_.x + static_cast<int>(pageWidth_);
    if(IsNarrow())
    {
        // Neben dem Namen ist kein Platz für zwei Knöpfe, sie stehen übereinander
        Place(ID_Back, DrawPoint(right - 44, pageHeadPos_.y + 2), Extent(44, 18));
        Place(ID_Pin, DrawPoint(right - 44, pageHeadPos_.y + 22), Extent(44, 18));
    } else
    {
        Place(ID_Back, DrawPoint(right - 60, pageHeadPos_.y), Extent(60, 22));
        Place(ID_Pin, DrawPoint(right - 100, pageHeadPos_.y + 23), Extent(100, 20));
    }
    page->SetNumRows(static_cast<unsigned>(lines_.size()));
    GetCtrl<ctrlFlatButton>(ID_Back)->SetVisible(!history_.empty());
    UpdatePinButton();
}

void showBuildingHelp(const GameWorldViewer& gwv, const BuildingType bld)
{
    // Das Headquarters steht nicht im Nachschlagefenster: Niemand kann es bauen
    if(civ::isEnabled(gwv.GetWorld()) && helpers::contains(getWareGuide(gwv.GetWorld())->GetBuildings(), bld))
        iwGuide::Open(gwv, bld);
    else
        WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHelp>(_(BUILDING_HELP_STRINGS[bld])));
}

std::unique_ptr<iwGuide> iwGuide::Create(const GameWorldViewer& gwv)
{
    // Eine andere Partie kann andere Gebäude und Waren haben
    const auto guide = getWareGuide(gwv.GetWorld());
    const bool isKnown = isBuilding(lastEntry) ?
                           helpers::contains(guide->GetBuildings(), getBuildingOf(lastEntry)) :
                           (isWare(lastEntry) ? helpers::contains(guide->GetWares(), getWareOf(lastEntry)) :
                                                getGroupOf(lastEntry) < guide->GetGroups().size());
    return std::make_unique<iwGuide>(gwv, isKnown ? lastEntry : Entry(guide->GetBuildings().front()));
}

void iwGuide::Open(const GameWorldViewer& gwv, const Entry& entry)
{
    if(auto* wnd = dynamic_cast<iwGuide*>(WINDOWMANAGER.FindNonModalWindow(CGI_GUIDE)))
    {
        wnd->ShowEntry(entry);
        WINDOWMANAGER.SetActiveWindow(*wnd);
    } else
        WINDOWMANAGER.Show(std::make_unique<iwGuide>(gwv, entry));
}

void iwGuide::Toggle(const GameWorldViewer& gwv)
{
    WINDOWMANAGER.ToggleWindow(Create(gwv));
}

void iwGuide::ShowEntry(const Entry& entry)
{
    if(entry == entry_)
        return;
    history_.push_back(entry_);
    entry_ = entry;
    UpdatePage();
}

std::string iwGuide::GetTitleOf(const Entry& entry) const
{
    if(isBuilding(entry))
        return civ::getBuildingTitle(getBuildingOf(entry));
    return isWare(entry) ? civ::getWareTitle(getWareOf(entry)) : guide_->GetGroups()[getGroupOf(entry)].title;
}

bool iwGuide::IsLocked(const BuildingType bld) const
{
    return !gwv_.GetShownPlayer().IsBuildingEnabled(bld);
}

void iwGuide::SetTab(const Tab tab)
{
    tab_ = tab;
    filter_ = 0;
    CheckButton(ID_Buildings, NUM_TABS, static_cast<unsigned>(tab));
    using Filters = std::array<std::pair<std::string, std::string>, NUM_FILTERS>;
    Filters filters = {std::make_pair(_("All"), _("All buildings")),
                       std::make_pair(_("Can build"), _("Buildings you may build now")),
                       std::make_pair(_("Built"), _("Buildings you have"))};
    if(tab != Tab::Buildings)
    {
        filters = {std::make_pair(_("All"), tab == Tab::Wares ? _("All wares") : _("All groups")),
                   std::make_pair(_("In stock"), _("Wares you have")),
                   std::make_pair(_("Needed"), _("Wares of which at least twice as much is needed as there is"))};
    }
    for(unsigned i = 0; i < NUM_FILTERS; ++i)
    {
        auto* button = GetCtrl<ctrlFlatButton>(ID_Filter + i);
        button->SetText(filters[i].first);
        button->SetTooltip(filters[i].second);
    }
    UpdateList();
}

void iwGuide::UpdateList()
{
    CheckButton(ID_Filter, NUM_FILTERS, filter_);
    const GamePlayer& player = gwv_.GetShownPlayer();
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    listRows_.clear();
    const auto isShown = [this](const civ::WareNumbers& numbers) {
        return filter_ == 0
               || (filter_ == 1 ? numbers.stock > 0 : civ::getNeedLevel(numbers.scarcity) == civ::NeedLevel::High);
    };
    switch(tab_)
    {
        case Tab::Wares:
        {
            std::optional<civ::WareCategory> lastCategory;
            for(const GoodType good : guide_->GetWares())
            {
                if(!guide_->Matches(good, search) || !isShown(guide_->CalcValues(player, good)))
                    continue;
                const civ::WareCategory category = guide_->GetCategory(good);
                if(lastCategory != category)
                    listRows_.push_back({_(civ::getCategoryTitle(category)), std::nullopt});
                lastCategory = category;
                listRows_.push_back({"", good});
            }
            break;
        }
        case Tab::Tags:
            for(unsigned i = 0; i < guide_->GetGroups().size(); ++i)
            {
                // Die Suche trifft den Namen der Gruppe oder eine ihrer Waren
                const civ::WareGroup& group = guide_->GetGroups()[i];
                if(!civ::matchesSearch(group.title, search)
                   && !helpers::contains_if(group.wares,
                                            [&](const GoodType good) { return guide_->Matches(good, search); }))
                    continue;
                if(isShown(guide_->CalcGroupValues(player, i)))
                    listRows_.push_back({"", GroupEntry{i}});
            }
            break;
        case Tab::Buildings:
            for(const BuildingType bld : guide_->GetBuildings())
            {
                if(!guide_->Matches(bld, search))
                    continue;
                if((filter_ == 1 && IsLocked(bld)) || (filter_ == 2 && buildingNums_.buildings[bld] == 0))
                    continue;
                listRows_.push_back({"", bld});
            }
            break;
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(listRows_.size()));
}

unsigned iwGuide::GetNumListEntries() const
{
    return static_cast<unsigned>(
      helpers::count_if(listRows_, [](const ListRow& row) { return row.entry.has_value(); }));
}

void iwGuide::UpdatePage()
{
    lastEntry = entry_;
    // Die Liste zeigt den Eintrag, auch wenn der Klick von der anderen Art kam
    if(tab_ != getTabOf(entry_))
    {
        GetCtrl<ctrlSearch>(ID_Search)->SetText("");
        SetTab(getTabOf(entry_));
    }
    Layout(GetIwSize());
    GetCtrl<ctrlRowList>(ID_Page)->SetFirstRow(0);
    const auto it = helpers::find_if(listRows_, [this](const ListRow& row) { return row.entry == entry_; });
    if(it != listRows_.end())
        GetCtrl<ctrlRowList>(ID_List)->ShowRow(static_cast<unsigned>(it - listRows_.begin()));
}

void iwGuide::MakeLines()
{
    lines_.clear();
    lineIndent_ = 0;
    if(isBuilding(entry_))
        MakeBuildingPage(getBuildingOf(entry_));
    else if(isWare(entry_))
        MakeWarePage(getWareOf(entry_));
    else
        MakeGroupPage(getGroupOf(entry_));
}

void iwGuide::UpdatePinButton()
{
    auto* button = GetCtrl<ctrlFlatButton>(ID_Pin);
    button->SetVisible(isWare(entry_));
    if(isWare(entry_))
    {
        const bool isPinned = ctrlWareBar::IsPinned(getWareOf(entry_));
        button->SetText(IsNarrow() ? (isPinned ? _("Unpin") : _("Pin")) :
                                     (isPinned ? _("Unpin from bar") : _("Pin to bar")));
    }
}

void iwGuide::AddHeading(const std::string& title)
{
    Line line;
    line.isHeading = true;
    line.segments.push_back({title, flat::TEXT_HEAD});
    lines_.push_back(std::move(line));
}

void iwGuide::NewLine(const unsigned indent)
{
    lines_.emplace_back();
    lineIndent_ = indent;
}

void iwGuide::AddSegment(Segment segment, const unsigned indent)
{
    const unsigned maxWidth = GetCtrl<ctrlRowList>(ID_Page)->GetRowWidth() - 6u;
    segment.width = segment.isArrow ? 14u : 0u;
    if(segment.icon)
        segment.width += ICON_SIZE + (segment.text.empty() ? 0u : 3u);
    if(!segment.text.empty())
        segment.width += NormalFont->getWidth(segment.text);
    if(lines_.empty() || lines_.back().isHeading)
        NewLine(indent);
    unsigned x = lineIndent_;
    if(!lines_.back().segments.empty())
        x = lines_.back().segments.back().x + lines_.back().segments.back().width + GAP;
    if(x + segment.width > maxWidth && !lines_.back().segments.empty())
    {
        NewLine(indent);
        x = lineIndent_;
    }
    segment.x = x;
    segment.width = std::min(segment.width, maxWidth - std::min(x, maxWidth));
    lines_.back().segments.push_back(std::move(segment));
}

void iwGuide::AddText(const std::string& text, const unsigned color, const unsigned indent)
{
    if(!text.empty())
        AddSegment({text, color}, indent);
}

void iwGuide::AddWare(const GoodType good, const unsigned indent)
{
    Segment segment{civ::getWareTitle(good), flat::TEXT};
    segment.icon = segment.link = good;
    AddSegment(std::move(segment), indent);
}

void iwGuide::AddBuildingLink(const BuildingType bld, const unsigned indent)
{
    Segment segment{civ::getBuildingTitle(bld), IsLocked(bld) ? flat::TEXT_DIM : flat::TEXT};
    segment.icon = segment.link = bld;
    AddSegment(std::move(segment), indent);
}

void iwGuide::AddAmount(const civ::GuideAmount& amount, const unsigned indent)
{
    Segment segment{(amount.amount > 0 ? civ::formatHundredths(amount.amount) + " " : "") + amount.title, flat::TEXT};
    if(!amount.wares.empty())
        segment.icon = amount.wares.front();
    if(amount.wares.size() == 1u)
        segment.link = amount.wares.front();
    else if(const auto group = guide_->FindGroup(amount.wares))
        segment.link = GroupEntry{*group};
    AddSegment(std::move(segment), indent);
    if(!amount.note.empty())
        AddText("(" + amount.note + ")", flat::TEXT_DIM, indent);
}

void iwGuide::AddRecipe(const civ::GuideRecipe& recipe, const unsigned indent)
{
    if(!recipe.source.empty())
        AddText(recipe.source, flat::GOOD, indent);
    bool isFirst = recipe.source.empty();
    for(const civ::GuideAmount& input : recipe.inputs)
    {
        if(!isFirst)
            AddText("+", flat::TEXT_DIM, indent);
        isFirst = false;
        AddAmount(input, indent);
    }
    if(recipe.outputs.empty())
        return;
    Segment arrow{"", flat::TEXT_HEAD};
    arrow.isArrow = true;
    AddSegment(std::move(arrow), indent);
    for(unsigned i = 0; i < recipe.outputs.size(); ++i)
    {
        if(i > 0)
            AddText(recipe.isChoice ? "/" : "+", flat::TEXT_DIM, indent);
        AddAmount(recipe.outputs[i], indent);
    }
}

void iwGuide::AddGroups(const BuildingType bld)
{
    const civ::GuideBuilding& building = guide_->GetBuilding(bld);
    std::vector<const civ::GuideAmount*> groups;
    const auto add = [&groups](const std::vector<civ::GuideAmount>& amounts) {
        for(const civ::GuideAmount& amount : amounts)
        {
            if(amount.wares.size() > 1u
               && !helpers::contains_if(groups, [&](const auto* other) { return other->title == amount.title; }))
                groups.push_back(&amount);
        }
    };
    add(building.costs);
    for(const civ::GuideRecipe& recipe : building.recipes)
    {
        add(recipe.inputs);
        add(recipe.outputs);
    }
    if(groups.empty())
        return;
    AddHeading(_("What belongs to it"));
    for(const civ::GuideAmount* group : groups)
    {
        NewLine(INDENT);
        Segment title{group->title + ":", flat::TEXT_HEAD};
        if(const auto idx = guide_->FindGroup(group->wares))
            title.link = GroupEntry{*idx};
        AddSegment(std::move(title), INDENT);
        for(const GoodType good : group->wares)
            AddWare(good, 2u * INDENT);
    }
}

void iwGuide::AddNumbers(const civ::WareNumbers& numbers)
{
    AddHeading(_("Now"));
    std::istringstream text(civ::WareGuide::DescribeNumbers(numbers) + "\n" + civ::WareGuide::DescribePrice(numbers));
    std::string line;
    while(std::getline(text, line))
    {
        NewLine(INDENT);
        AddText(line, flat::TEXT, INDENT);
    }
}

void iwGuide::AddBuildingState(const BuildingType bld)
{
    const unsigned num = buildingNums_.buildings[bld];
    if(num > 0)
        AddText("(" + std::string(_("you have")) + " " + helpers::toString(num) + ")", flat::GOOD, 3u * INDENT);
    else if(IsLocked(bld))
        AddText(_("(not researched)"), flat::BAD, 3u * INDENT);
}

bool iwGuide::AddNeeds(const std::vector<GoodType>& wares)
{
    if(!civ::usesPopulation(gwv_.GetWorld()))
        return false;
    bool isNeed = false;
    for(const civ::Need& need : civ::getActiveContent().GetNeeds())
    {
        // Eine Gruppe nur, wenn sie das Bedürfnis erfüllt, nicht schon, wenn eine ihrer Waren es kann
        const unsigned gives = need.GetGives(wares.front());
        if(!std::all_of(wares.begin(), wares.end(), [&need](const GoodType good) { return need.GetGives(good) > 0; }))
            continue;
        NewLine(INDENT);
        AddText(isNeed ? _("and at the same time:") : _("Settlers at home:"), flat::TEXT_HEAD, INDENT);
        isNeed = true;
        AddText(wares.size() == 1u ? civ::formatHundredths(gives) + " " + _(need.title) : std::string(_(need.title)),
                flat::TEXT, 2u * INDENT);
        if(wares.size() == 1u)
        {
            AddText(std::string(_("per piece, fills")) + " " + formatSlots(need.GetSlots(wares.front())) + " "
                      + _("slots"),
                    flat::TEXT, 2u * INDENT);
        }
        AddText("(" + std::string(_("one settler needs")) + " " + civ::formatHundredths(need.amount) + " "
                  + _("in 10 minutes") + ")",
                flat::TEXT_DIM, 2u * INDENT);
    }
    return isNeed;
}

void iwGuide::AddOutputs(const civ::GuideRecipe& recipe)
{
    if(recipe.outputs.empty())
        return;
    Segment arrow{"", flat::TEXT_HEAD};
    arrow.isArrow = true;
    AddSegment(std::move(arrow), 3u * INDENT);
    constexpr unsigned MAX_OUTPUTS = 4;
    for(unsigned i = 0; i < recipe.outputs.size() && i < MAX_OUTPUTS; ++i)
        AddText(recipe.outputs[i].title
                  + (i + 1u < std::min<std::size_t>(recipe.outputs.size(), MAX_OUTPUTS) ? "," : ""),
                flat::TEXT_DIM, 3u * INDENT);
    if(recipe.outputs.size() > MAX_OUTPUTS)
        AddText("...", flat::TEXT_DIM, 3u * INDENT);
}

void iwGuide::MakeGroupPage(const unsigned group)
{
    const GamePlayer& player = gwv_.GetShownPlayer();
    const std::vector<GoodType>& wares = guide_->GetGroups()[group].wares;
    const auto isThis = [&](const std::vector<GoodType>& other) { return guide_->FindGroup(other) == group; };
    AddNumbers(guide_->CalcGroupValues(player, group));

    AddHeading(std::string(_("Its wares")) + " (" + helpers::toString(wares.size()) + ")");
    for(const GoodType good : wares)
    {
        const civ::WareNumbers numbers = guide_->CalcValues(player, good);
        NewLine(INDENT);
        AddWare(good, 3u * INDENT);
        AddText(helpers::toString(numbers.stock) + " " + _("in stock") + ",",
                numbers.stock > 0 ? flat::TEXT_HEAD : flat::TEXT_DIM, 3u * INDENT);
        AddText(civ::formatScarcity(numbers.scarcity), flat::getNeedColor(numbers.scarcity), 3u * INDENT);
    }

    AddHeading(_("Needed by"));
    const auto numBefore = lines_.size();
    AddNeeds(wares);
    std::vector<BuildingType> tools, costs;
    for(const BuildingType bld : guide_->GetBuildings())
    {
        const civ::GuideBuilding& building = guide_->GetBuilding(bld);
        bool isFirst = true;
        for(const civ::GuideRecipe& recipe : building.recipes)
        {
            const auto input =
              helpers::find_if(recipe.inputs, [&](const civ::GuideAmount& amount) { return isThis(amount.wares); });
            if(input == recipe.inputs.end())
                continue;
            NewLine(isFirst ? INDENT : 3u * INDENT);
            if(isFirst)
            {
                AddBuildingLink(bld, INDENT);
                AddBuildingState(bld);
            }
            isFirst = false;
            if(input->amount > 0)
                AddText(civ::formatHundredths(input->amount), flat::TEXT, 3u * INDENT);
            AddOutputs(recipe);
        }
        const auto toolWares = [](const civ::GuideTool& tool) {
            std::vector<GoodType> result;
            for(const civ::GuideTool::Entry& entry : tool.tools)
                result.push_back(entry.ware);
            return result;
        };
        if(helpers::contains_if(building.tools, [&](const civ::GuideTool& tool) { return isThis(toolWares(tool)); }))
            tools.push_back(bld);
        if(helpers::contains_if(building.costs, [&](const civ::GuideAmount& cost) { return isThis(cost.wares); }))
            costs.push_back(bld);
    }
    const auto addBuildings = [&](const std::string& title, const std::vector<BuildingType>& buildings,
                                  const bool withAmount) {
        if(buildings.empty())
            return;
        NewLine(INDENT);
        AddText(title, flat::TEXT_HEAD, INDENT);
        for(const BuildingType bld : buildings)
        {
            AddBuildingLink(bld, 2u * INDENT);
            if(!withAmount)
                continue;
            unsigned amount = 0;
            for(const civ::GuideAmount& cost : guide_->GetBuilding(bld).costs)
                amount += isThis(cost.wares) ? cost.amount : 0u;
            AddText("(" + civ::formatHundredths(amount) + ")", flat::TEXT_DIM, 2u * INDENT);
        }
    };
    addBuildings(_("Tool in:"), tools, false);
    addBuildings(_("Building material for:"), costs, true);
    // Technologien
    const civ::TechTree& techTree = gwv_.GetWorld().GetTechTree();
    bool isFirst = true;
    for(civ::TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        for(const civ::TechCost& cost : techTree.get(tech).cost)
        {
            if(!isThis(cost.wares))
                continue;
            if(isFirst)
            {
                NewLine(INDENT);
                AddText(_("Research:"), flat::TEXT_HEAD, INDENT);
            }
            isFirst = false;
            AddText(std::string(_(techTree.get(tech).title)) + " (" + helpers::toString(cost.amount) + ")", flat::TEXT,
                    2u * INDENT);
        }
    }
    if(helpers::contains_if(civ::getActiveContent().GetRecruitmentWares(), isThis))
    {
        NewLine(INDENT);
        AddText(_("Recruiting soldiers"), flat::TEXT_HEAD, INDENT);
    }
    const std::vector<std::vector<GoodType>>& fuels = civ::getActiveContent().GetFuelKinds();
    for(unsigned kind = 0; kind < fuels.size(); ++kind)
    {
        if(isThis(fuels[kind]))
            AddFuelUsers({kind});
    }
    if(lines_.size() == numBefore)
    {
        NewLine(INDENT);
        AddText(_("Nobody needs it"), flat::TEXT_DIM, INDENT);
    }
}

void iwGuide::MakeBuildingPage(const BuildingType bld)
{
    const civ::GuideBuilding& building = guide_->GetBuilding(bld);
    if(IsLocked(bld))
    {
        const civ::TechTree& techTree = gwv_.GetWorld().GetTechTree();
        NewLine(INDENT);
        AddText(_("Needs research:"), flat::BAD, INDENT);
        bool isFirst = true;
        for(const civ::TechIdx tech : techTree.GetTechsUnlocking(bld))
        {
            if(!isFirst)
                AddText("/", flat::TEXT_DIM, INDENT);
            isFirst = false;
            AddText(_(techTree.get(tech).title), flat::TEXT, INDENT);
        }
    }
    AddHeading(_("Construction costs"));
    for(const civ::GuideAmount& cost : building.costs)
        AddAmount(cost, INDENT);
    if(!building.people.empty())
    {
        NewLine(INDENT);
        AddText(_("Settlers:"), flat::TEXT_DIM, INDENT);
        AddText(building.people, flat::TEXT, INDENT);
    }

    // Wer hier wohnt und was er braucht (T18 „Wohnhäuser“)
    if(building.beds > 0)
    {
        AddHeading(_("Residents"));
        NewLine(INDENT);
        AddText(helpers::toString(building.beds) + " " + _("beds for") + " " + building.estate + ",", flat::TEXT,
                INDENT);
        AddText(_("each needs in 10 minutes:"), flat::TEXT_DIM, INDENT);
        const civ::Content& content = civ::getActiveContent();
        for(const unsigned idx : content.GetEstates()[content.GetDwelling(bld)->estate].needs)
        {
            const civ::Need& need = content.GetNeeds()[idx];
            AddText(civ::formatHundredths(need.amount) + " " + _(need.title), flat::TEXT, 2u * INDENT);
        }
    }

    if(building.recipes.size() == 1u)
    {
        const civ::GuideRecipe& recipe = building.recipes.front();
        const bool hasWork = building.stepGFs > 0;
        AddHeading(hasWork ? _("Inputs per work step") : _("Inputs"));
        if(!recipe.source.empty())
        {
            NewLine(INDENT);
            AddText(_("On the map:"), flat::TEXT_DIM, INDENT);
            AddText(recipe.source, flat::GOOD, INDENT);
        }
        for(const civ::GuideAmount& input : recipe.inputs)
        {
            NewLine(INDENT);
            AddAmount(input, 2u * INDENT);
        }
        if(recipe.source.empty() && recipe.inputs.empty())
        {
            NewLine(INDENT);
            AddText(_("None"), flat::TEXT_DIM, INDENT);
        }
        if(!recipe.outputs.empty())
        {
            AddHeading(recipe.isChoice ? _("Outputs, one of them per work step") : _("Outputs per work step"));
            for(const civ::GuideAmount& output : recipe.outputs)
            {
                NewLine(INDENT);
                AddAmount(output, 2u * INDENT);
            }
        }
    } else if(!building.recipes.empty())
    {
        AddHeading(_("Inputs and outputs, one line per work step"));
        for(const civ::GuideRecipe& recipe : building.recipes)
        {
            NewLine(INDENT);
            AddRecipe(recipe, 3u * INDENT);
        }
    }

    if(!building.tools.empty())
    {
        AddHeading(_("Tool places") + (" (" + helpers::toString(building.tools.size()) + ")"));
        for(const civ::GuideTool& tool : building.tools)
        {
            NewLine(INDENT);
            AddText(tool.title + ":", flat::TEXT_HEAD, INDENT);
            for(const civ::GuideTool::Entry& entry : tool.tools)
            {
                AddWare(entry.ware, 2u * INDENT);
                const std::vector<std::string> values = GetToolValues(entry.ware);
                for(const std::string& value : values)
                {
                    AddText((&value == &values.front() ? "(" : "") + value + (&value == &values.back() ? ")" : ","),
                            flat::TEXT_DIM, 2u * INDENT);
                }
            }
        }
    }

    // Transportmittel, die dem Gebäude nützen (T85)
    if(const std::vector<GoodType>& gear = civ::getUsefulGear(gwv_.GetWorld(), bld); !gear.empty())
    {
        AddHeading(_("Transport gear, the best one first"));
        NewLine(INDENT);
        for(const GoodType good : gear)
            AddWare(good, 2u * INDENT);
    }

    if(building.stepGFs > 0)
    {
        AddHeading(_("Duration of a work step"));
        NewLine(INDENT);
        AddText(civ::formatHundredths(static_cast<int64_t>(building.stepGFs) * 100 / GFS_PER_SECOND / 10 * 10) + " s",
                flat::TEXT, INDENT);
        AddText(building.walks ? _("plus the way of the worker, without tools") : _("without tools"), flat::TEXT_DIM,
                INDENT);
    }
    AddGroups(bld);
}

std::vector<std::string> iwGuide::GetToolValues(const GoodType tool) const
{
    std::vector<std::string> result;
    const civ::ToolInfo* info = civ::getActiveContent().GetTool(tool);
    if(!info)
        return result;
    const auto signedNumber = [](const int hundredths) {
        return std::string(hundredths > 0 ? "+" : "") + civ::formatHundredths(hundredths);
    };
    if(info->speed > 0)
        result.push_back("+" + helpers::toString(info->speed) + "% " + _("speed"));
    if(info->outputRatio != 0)
        result.push_back(signedNumber(info->outputRatio) + " " + _("output"));
    for(const civ::ToolInfo::TagBonus& bonus : info->outputRatioByTag)
        result.push_back(signedNumber(bonus.bonus) + " " + _("output of") + " " + guide_->GetGroupTitle(bonus.wares));
    if(info->inputRatio != 0)
        result.push_back(signedNumber(info->inputRatio) + " " + _("of each input"));
    for(const civ::ToolInfo::TagBonus& bonus : info->inputRatioByTag)
        result.push_back(signedNumber(bonus.bonus) + " " + guide_->GetGroupTitle(bonus.wares) + " " + _("needed"));
    result.push_back(std::string(_("lasts")) + " " + helpers::toString(info->durability) + " " + _("work steps"));
    return result;
}

void iwGuide::AddToolValues(const GoodType good)
{
    const civ::Content& content = civ::getActiveContent();
    if(!content.GetTool(good))
        return;
    std::vector<GoodType> tools{good};
    for(const BuildingType bld : guide_->GetBuildings())
    {
        for(const civ::GuideTool& place : guide_->GetBuilding(bld).tools)
        {
            const auto isTool = [good](const civ::GuideTool::Entry& entry) { return entry.ware == good; };
            if(!helpers::contains_if(place.tools, isTool))
                continue;
            for(const civ::GuideTool::Entry& entry : place.tools)
            {
                if(!helpers::contains(tools, entry.ware))
                    tools.push_back(entry.ware);
            }
        }
    }
    // Welches einem Gebäude am meisten nützt, hängt auch von seinen Waren ab (civ::sortToolsByBenefit). Hier: Tempo mal
    // Ertrag, bei Gleichstand das haltbarere
    const auto getUse = [&content](const GoodType tool) {
        const civ::ToolInfo& info = *content.GetTool(tool);
        return std::make_pair((100 + static_cast<int>(info.speed)) * (100 + info.GetBestOutputBonus()),
                              info.durability);
    };
    std::stable_sort(tools.begin(), tools.end(),
                     [&](const GoodType lhs, const GoodType rhs) { return getUse(lhs) > getUse(rhs); });
    AddHeading(tools.size() > 1u ? _("Tools of this kind") : _("As a tool"));
    const std::vector<civ::ToolMaterial>& materials = content.GetToolMaterials();
    for(const GoodType tool : tools)
    {
        const unsigned material = content.GetTool(tool)->material;
        NewLine(INDENT);
        AddWare(tool, 3u * INDENT);
        std::vector<std::string> values = GetToolValues(tool);
        if(material < materials.size())
            values.insert(values.begin(), civ::splitName(materials[material].title));
        for(const std::string& value : values)
            AddText(value + (&value == &values.back() ? "" : ","), tool == good ? flat::GOOD : flat::TEXT_DIM,
                    3u * INDENT);
    }
}

void iwGuide::AddFuel(const GoodType good)
{
    const civ::Content& content = civ::getActiveContent();
    const auto add = [&](const civ::Fuel& fuel, const std::string& unit) {
        if(!fuel.IsNeeded())
            return;
        NewLine(INDENT);
        AddText(std::string(_("Uses")) + " " + civ::formatHundredths(fuel.amount) + " "
                  + guide_->GetGroupTitle(content.GetFuelKinds()[fuel.kind]) + " " + _("per") + " "
                  + helpers::toString(fuel.per) + " " + unit,
                flat::TEXT, INDENT);
    };
    if(const civ::TransportGear* gear = content.GetTransportGear(good))
    {
        for(const civ::TransportGear::FuelUse& use : gear->GetFuels())
            add(use.fuel, _("nodes"));
    }
    if(const civ::ToolInfo* tool = content.GetTool(good); tool && tool->fuel.IsNeeded())
    {
        AddHeading(_("Fuel"));
        add(tool->fuel, _("work steps"));
    }
}

bool iwGuide::AddFuelUsers(const std::vector<unsigned>& kinds)
{
    const civ::Content& content = civ::getActiveContent();
    std::vector<GoodType> users;
    for(const GoodType user : content.GetGoods())
    {
        if(user == GoodType::Nothing)
            continue;
        const civ::TransportGear* gear = content.GetTransportGear(user);
        const civ::ToolInfo* tool = content.GetTool(user);
        bool isUser = tool && tool->fuel.IsNeeded() && helpers::contains(kinds, tool->fuel.kind);
        if(gear)
        {
            isUser |= helpers::contains_if(gear->GetFuels(), [&kinds](const civ::TransportGear::FuelUse& use) {
                return helpers::contains(kinds, use.fuel.kind);
            });
        }
        if(isUser)
            users.push_back(user);
    }
    if(users.empty())
        return false;
    NewLine(INDENT);
    AddText(_("Feed or fuel for:"), flat::TEXT_HEAD, INDENT);
    for(const GoodType user : users)
        AddWare(user, 2u * INDENT);
    return true;
}

void iwGuide::AddTransport(const GoodType good)
{
    const civ::Content& content = civ::getActiveContent();
    const unsigned hands = content.GetTransport().capacity;
    AddHeading(_("Transport"));
    if(const civ::TransportGear* gear = content.GetTransportGear(good))
    {
        for(const civ::GearMode& mode : gear->modes)
        {
            NewLine(INDENT);
            std::string text = _("With it a person carries");
            // Der Wagen ist das, was zum Futter dazukommt
            if(mode.pulls && !mode.fuels.empty())
                text = std::string(_("With it and")) + " "
                       + guide_->GetGroupTitle(content.GetFuelKinds()[mode.fuels.back().kind]) + " "
                       + _("a person carries");
            text += " " + civ::formatHundredths(hands + mode.capacity) + " " + _("instead of") + " "
                    + civ::formatHundredths(hands);
            if(mode.speed != 100u)
                text += " " + std::string(_("at")) + " " + helpers::toString(mode.speed) + "% " + _("speed");
            AddText(text
                      + (&mode == &gear->modes.back() ? ", " + std::string(_("lasts")) + " "
                                                          + helpers::toString(gear->durability) + " " + _("nodes") :
                                                        std::string(",")),
                    flat::TEXT, INDENT);
        }
    }
    AddFuel(good);
    NewLine(INDENT);
    if(content.IsWalking(good))
    {
        AddText(_("Walks along on a rope, one per person"), flat::TEXT, INDENT);
        return;
    }
    const unsigned volume = content.GetVolume(good);
    AddText(std::string(_("Volume")) + " " + civ::formatHundredths(volume) + ",", flat::TEXT, INDENT);
    AddText(_("carried at once:"), flat::TEXT_DIM, INDENT);
    const std::vector<civ::TransportGear>& gears = content.GetTransportGear();
    const auto addNumber = [&](const std::string& title, const unsigned capacity, const bool isLast) {
        const unsigned num = capacity / volume;
        AddText(title + " " + helpers::toString(num) + (isLast ? "" : ","), num > 0 ? flat::TEXT : flat::BAD,
                2u * INDENT);
    };
    addNumber(_("by hand"), hands, gears.empty());
    for(const civ::TransportGear& gear : gears)
        addNumber(civ::getWareTitle(gear.ware), hands + gear.GetCapacity(), &gear == &gears.back());
}

void iwGuide::MakeWarePage(const GoodType good)
{
    AddNumbers(guide_->CalcValues(gwv_.GetShownPlayer(), good));
    const std::vector<unsigned> groups = guide_->FindGroupsOf({good});
    if(!groups.empty())
    {
        NewLine(INDENT);
        AddText(_("Belongs to:"), flat::TEXT_DIM, INDENT);
        for(const unsigned group : groups)
        {
            Segment segment{guide_->GetGroups()[group].title + (group == groups.back() ? "" : ","), flat::TEXT_HEAD};
            segment.link = GroupEntry{group};
            AddSegment(std::move(segment), 2u * INDENT);
        }
    }

    AddHeading(_("Made by"));
    const std::vector<civ::GuideUse>& producers = guide_->GetProducers(good);
    if(producers.empty())
    {
        NewLine(INDENT);
        AddText(_("No building makes it"), flat::BAD, INDENT);
    }
    for(const civ::GuideUse& use : producers)
    {
        NewLine(INDENT);
        AddBuildingLink(use.building, INDENT);
        AddBuildingState(use.building);
        NewLine(3u * INDENT);
        // Nur dieses Produkt: Die anderen stehen auf der Seite des Gebäudes
        civ::GuideRecipe recipe = guide_->GetBuilding(use.building).recipes[use.recipe];
        helpers::erase_if(recipe.outputs,
                          [good](const civ::GuideAmount& output) { return !helpers::contains(output.wares, good); });
        AddRecipe(recipe, 3u * INDENT);
    }

    const civ::Content& content = civ::getActiveContent();
    const civ::TransportGear* gear = content.GetTransportGear(good);
    AddToolValues(good);
    if(civ::usesPorters(gwv_.GetWorld()))
        AddTransport(good);

    const std::vector<civ::GuideUse>& consumers = guide_->GetConsumers(good);
    AddHeading(_("Needed by"));
    if(gear)
    {
        NewLine(INDENT);
        AddText(_("Transport gear for the porters of all warehouses and for:"), flat::TEXT_HEAD, INDENT);
        for(const BuildingType bld : guide_->GetBuildings())
        {
            if(helpers::contains(civ::getUsefulGear(gwv_.GetWorld(), bld), good))
                AddBuildingLink(bld, 2u * INDENT);
        }
    }
    // Futter und Treibstoff
    std::vector<unsigned> fuelKinds;
    for(unsigned kind = 0; kind < content.GetFuelKinds().size(); ++kind)
    {
        if(helpers::contains(content.GetFuelKinds()[kind], good))
            fuelKinds.push_back(kind);
    }
    const bool isFuel = AddFuelUsers(fuelKinds);
    const bool isNeed = AddNeeds({good});
    if(consumers.empty() && !gear && !isFuel && !isNeed)
    {
        NewLine(INDENT);
        AddText(_("Nobody needs it"), flat::TEXT_DIM, INDENT);
    }
    // Eingänge: je Gebäude eine Zeile mit der Menge und dem, was es daraus macht
    for(const civ::GuideUse& use : consumers)
    {
        if(use.kind != civ::GuideUse::Kind::Input)
            continue;
        NewLine(INDENT);
        AddBuildingLink(use.building, INDENT);
        AddBuildingState(use.building);
        const civ::GuideRecipe& recipe = guide_->GetBuilding(use.building).recipes[use.recipe];
        const auto input = helpers::find_if(
          recipe.inputs, [good](const civ::GuideAmount& amount) { return helpers::contains(amount.wares, good); });
        AddText(civ::formatHundredths(use.amount)
                  + (input != recipe.inputs.end() && input->wares.size() > 1u ?
                       " " + std::string(_("as")) + " " + input->title :
                       std::string()),
                flat::TEXT, 3u * INDENT);
        AddOutputs(recipe);
    }
    // Alles andere je Art in einem Absatz
    const auto addGroup = [&](const civ::GuideUse::Kind kind, const std::string& title) {
        bool isFirst = true;
        for(const civ::GuideUse& use : consumers)
        {
            if(use.kind != kind)
                continue;
            if(isFirst)
            {
                NewLine(INDENT);
                AddText(title, flat::TEXT_HEAD, INDENT);
            }
            isFirst = false;
            if(kind == civ::GuideUse::Kind::Research)
            {
                AddText(gwv_.GetWorld().GetTechTree().get(use.tech).title + " (" + civ::formatHundredths(use.amount)
                          + ")",
                        flat::TEXT, 2u * INDENT);
            } else if(kind != civ::GuideUse::Kind::Recruitment)
            {
                AddBuildingLink(use.building, 2u * INDENT);
                if(kind == civ::GuideUse::Kind::Construction)
                    AddText("(" + civ::formatHundredths(use.amount) + ")", flat::TEXT_DIM, 2u * INDENT);
            }
        }
    };
    addGroup(civ::GuideUse::Kind::Tool, _("Tool in:"));
    addGroup(civ::GuideUse::Kind::Construction, _("Building material for:"));
    addGroup(civ::GuideUse::Kind::Research, _("Research:"));
    addGroup(civ::GuideUse::Kind::Recruitment, _("Recruiting soldiers"));
}

std::vector<std::string> iwGuide::GetPageTexts() const
{
    std::vector<std::string> result;
    for(const Line& line : lines_)
    {
        std::string text;
        for(const Segment& segment : line.segments)
            text += (text.empty() ? "" : " ") + (segment.isArrow ? std::string("->") : segment.text);
        result.push_back(std::move(text));
    }
    return result;
}

void iwGuide::DrawIcon(const Entry& icon, const Rect& area, const bool dim) const
{
    if(isBuilding(icon))
        flat::drawBuilding(gwv_.GetShownPlayer().nation, getBuildingOf(icon), area, dim);
    else if(isWare(icon))
        flat::drawWare(getWareOf(icon), area, dim);
    else // Von einer Gruppe die Ware, von der am meisten da ist
        flat::drawWare(guide_->CalcGroupValues(gwv_.GetShownPlayer(), getGroupOf(icon)).mostStocked, area, dim);
}

void iwGuide::DrawContent()
{
    // Kopf der Seite: Symbol, Name, darunter Größe oder Bestand
    const DrawPoint pos = GetContentPos(pageHeadPos_);
    DrawIcon(entry_, Rect(pos, IsNarrow() ? Extent(30, 40) : Extent(40, 40)));
    const DrawPoint textPos = pos + DrawPoint(IsNarrow() ? 34 : 48, 0);
    flat::drawText(Rect(textPos, Extent(pageWidth_ - (IsNarrow() ? 82u : 120u), 22)), GetTitleOf(entry_),
                   flat::TEXT_HEAD, IsNarrow() ? NormalFont : LargeFont);
    std::string text;
    unsigned color = flat::TEXT_DIM;
    const GamePlayer& player = gwv_.GetShownPlayer();
    if(isBuilding(entry_))
    {
        const BuildingType bld = getBuildingOf(entry_);
        text = getSizeText(bld);
        if(IsLocked(bld))
        {
            text += ", " + std::string(_("not researched"));
            color = flat::BAD;
        }
    } else
    {
        const civ::WareNumbers numbers = isWare(entry_) ? guide_->CalcValues(player, getWareOf(entry_)) :
                                                          guide_->CalcGroupValues(player, getGroupOf(entry_));
        const std::string kind =
          isWare(entry_) ? _(civ::getCategoryTitle(guide_->GetCategory(getWareOf(entry_)))) : _("Group of wares");
        // Schmal ohne die Kategorie: Sie steht in der Liste darüber
        text = (IsNarrow() ? "" : kind + ", ") + _("in stock:") + " " + helpers::toString(numbers.stock) + ", "
               + _("needed:") + " " + civ::formatScarcity(numbers.scarcity);
        color = flat::getNeedColor(numbers.scarcity);
    }
    flat::drawText(Rect(textPos + DrawPoint(0, 22), Extent(pageWidth_ - (IsNarrow() ? 82u : 150u), 18)), text, color);
}

void iwGuide::DrawRow(const unsigned listId, const unsigned row, const Rect& area,
                      const std::optional<DrawPoint>& mousePos)
{
    if(listId == ID_List)
    {
        if(row >= listRows_.size())
            return;
        const ListRow& entry = listRows_[row];
        if(!entry.entry)
        {
            DrawHeading(area, entry.heading);
            return;
        }
        const bool isSelected = *entry.entry == entry_;
        DrawRectangle(area,
                      isSelected ? flat::SELECTED : (mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW)));
        unsigned num = 0;
        bool isLocked = false;
        if(isBuilding(*entry.entry))
        {
            num = buildingNums_.buildings[getBuildingOf(*entry.entry)];
            isLocked = IsLocked(getBuildingOf(*entry.entry));
        } else if(isWare(*entry.entry))
            num = gwv_.GetShownPlayer().GetInventory()[getWareOf(*entry.entry)];
        else
            num = guide_->CalcGroupValues(gwv_.GetShownPlayer(), getGroupOf(*entry.entry)).stock;
        DrawIcon(*entry.entry, Rect(area.getOrigin() + DrawPoint(3, 1), Extent(ICON_SIZE, area.getSize().y - 2u)),
                 isLocked);
        constexpr unsigned numWidth = 34;
        const Extent size = area.getSize();
        flat::drawText(Rect(area.getOrigin() + DrawPoint(28, 0), Extent(size.x - 32u - numWidth, size.y)),
                       GetTitleOf(*entry.entry), isLocked ? flat::TEXT_DIM : flat::TEXT);
        if(num > 0)
        {
            flat::drawText(Rect(area.getOrigin(), Extent(size.x - 4u, size.y)), helpers::toString(num), flat::TEXT_DIM,
                           NormalFont, FontStyle::AlignH::RIGHT);
        }
        return;
    }

    if(row >= lines_.size())
        return;
    const Line& line = lines_[row];
    if(line.isHeading)
    {
        DrawHeading(area, line.segments.front().text);
        return;
    }
    for(const Segment& segment : line.segments)
    {
        DrawPoint pos = area.getOrigin() + DrawPoint(static_cast<int>(segment.x), 0);
        const unsigned height = area.getSize().y;
        const bool isHovered = segment.link && mousePos && mousePos->x >= static_cast<int>(segment.x)
                               && mousePos->x < static_cast<int>(segment.x + segment.width);
        if(isHovered)
            DrawRectangle(Rect(pos, Extent(segment.width, height)), flat::HOVER);
        if(segment.isArrow)
        {
            flat::drawArrow(Rect(pos, Extent(segment.width, height)), segment.color);
            continue;
        }
        unsigned width = segment.width;
        if(segment.icon)
        {
            DrawIcon(*segment.icon, Rect(pos + DrawPoint(0, 1), Extent(ICON_SIZE, area.getSize().y - 2u)));
            pos.x += ICON_SIZE + 3;
            width -= std::min(width, ICON_SIZE + 3u);
        }
        flat::drawText(Rect(pos, Extent(width, height)), segment.text, isHovered ? flat::TEXT_HEAD : segment.color);
    }
}

void iwGuide::ClickRow(const unsigned listId, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(isDrag)
        return;
    if(listId == ID_List)
    {
        if(row < listRows_.size() && listRows_[row].entry)
            ShowEntry(Entry(*listRows_[row].entry));
        return;
    }
    if(row >= lines_.size())
        return;
    for(const Segment& segment : lines_[row].segments)
    {
        if(segment.link && pos.x >= static_cast<int>(segment.x) && pos.x < static_cast<int>(segment.x + segment.width))
        {
            // Kopie: Die Seite wird neu gemacht
            const Entry link = *segment.link;
            ShowEntry(link);
            return;
        }
    }
}

std::string iwGuide::GetRowTooltip(const unsigned listId, const unsigned row, const DrawPoint& pos)
{
    // Ein Klick in der Liste zeigt die Seite direkt daneben, ein Tooltip würde sie nur verdecken
    std::optional<Entry> entry;
    if(listId == ID_Page && row < lines_.size())
    {
        for(const Segment& segment : lines_[row].segments)
        {
            if(pos.x >= static_cast<int>(segment.x) && pos.x < static_cast<int>(segment.x + segment.width))
                entry = segment.link;
        }
    }
    if(!entry || !isBuilding(*entry))
        return "";
    return guide_->DescribeBuilding(getBuildingOf(*entry));
}

void iwGuide::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdatePlayerSelector(gwv_);
    buildingNums_ = gwv_.GetShownPlayer().GetBuildingRegister().GetBuildingNums();
    // Die Zahlen der Seite ändern sich im Lauf der Partie
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(!isBuilding(entry_) && now - lastUpdate_ >= UPDATE_INTERVAL)
    {
        lastUpdate_ = now;
        const std::size_t numBefore = lines_.size();
        MakeLines();
        // Schmal hängt die Höhe der Seite von ihren Zeilen ab
        if(lines_.size() != numBefore)
            Layout(GetIwSize());
    }
}

void iwGuide::OnShownPlayerChanged()
{
    buildingNums_ = gwv_.GetShownPlayer().GetBuildingRegister().GetBuildingNums();
    UpdateList();
    Layout(GetIwSize());
}

void iwGuide::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateList();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

void iwGuide::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id >= ID_Buildings && ctrl_id < ID_Buildings + NUM_TABS)
        SetTab(static_cast<Tab>(ctrl_id - ID_Buildings));
    else if(ctrl_id == ID_Back)
    {
        if(history_.empty())
            return;
        entry_ = history_.back();
        history_.pop_back();
        UpdatePage();
    } else if(ctrl_id == ID_Pin)
    {
        if(!isWare(entry_))
            return;
        ctrlWareBar::TogglePinned(getWareOf(entry_));
        UpdatePinButton();
    } else if(ctrl_id >= ID_Filter && ctrl_id < ID_Filter + NUM_FILTERS)
    {
        filter_ = ctrl_id - ID_Filter;
        UpdateList();
    }
}

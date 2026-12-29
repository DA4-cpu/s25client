// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwResearch.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/toString.h"
#include "network/GameClient.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace {
constexpr unsigned UPDATE_INTERVAL = 250;
constexpr unsigned NUM_KNOWLEDGE_TYPES = helpers::NumEnumValues_v<civ::KnowledgeType>;
/// Höhe der Anzeige der laufenden Forschung: Name, Balken, worauf sie wartet
constexpr unsigned CURRENT_HEIGHT = 54;
/// Breite Fassung
constexpr unsigned MARGIN = 8;
constexpr unsigned WIDE_WIDTH = 1290, MIN_WIDE_WIDTH = 800;
constexpr unsigned NODE_HEIGHT = 24;
constexpr unsigned NODE_ROW_HEIGHT = 30, MAX_NODE_ROW_HEIGHT = 48;
/// Platz für die Linien zwischen zwei Spalten
constexpr unsigned NODE_GAP = 30;
constexpr unsigned WIDE_TREE_Y = MARGIN + CURRENT_HEIGHT + 8;
constexpr unsigned WIDE_LEGEND_HEIGHT = 22;
constexpr unsigned WIDE_DETAIL_HEIGHT = 122;
/// Schmale Fassung
constexpr unsigned NARROW_MARGIN = 4;
constexpr unsigned NARROW_WIDTH = 252;
constexpr unsigned NARROW_ROW_HEIGHT = 17;
constexpr unsigned NARROW_LINE_HEIGHT = 15;
constexpr unsigned MAX_NARROW_LINES = 16;
/// Knopf am Ende einer Zeile: erforscht sie sofort
constexpr unsigned START_WIDTH = 18;

/// Flächen im Baum
constexpr unsigned NODE_RESEARCHED = 0xFF2B4230;
constexpr unsigned NODE_LOCKED = 0xFF1A2027;
constexpr unsigned EDGE_OPEN = 0xFF4A5663;
constexpr unsigned EDGE_DONE = 0xFF4E7D4A;

enum
{
    ID_Search = 1,
    ID_List,
    ID_Player,
    ID_Research,
    ID_Stop,
    ID_Knowledge = 10
};

const std::array<const char*, 7> ERA_NAMES = {gettext_noop("Neolithic"),        gettext_noop("Antiquity"),
                                              gettext_noop("Classical era"),    gettext_noop("Middle Ages"),
                                              gettext_noop("Early modern era"), gettext_noop("Industrial age"),
                                              gettext_noop("Modern age")};

std::string getEraName(const unsigned era)
{
    return era < ERA_NAMES.size() ? _(ERA_NAMES[era]) : helpers::toString(era);
}

const char* getKnowledgeTitle(const civ::KnowledgeType type)
{
    switch(type)
    {
        case civ::KnowledgeType::Agriculture: return gettext_noop("Agriculture");
        case civ::KnowledgeType::Industry: return gettext_noop("Industry");
        default: return gettext_noop("Military");
    }
}

/// Wissenspunkte, z. B. "4 LWP, 2 IWP". missing: dazu, wie viele davon noch fehlen
std::string getKnowledgeCostText(const civ::Technology& tech, const civ::KnowledgePoints* missing = nullptr)
{
    std::string result;
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
    {
        if(tech.knowledgeCost[type] <= 0)
            continue;
        result +=
          (result.empty() ? "" : ", ") + helpers::format("%1% %2%", tech.knowledgeCost[type], civ::getShortName(type));
        if(missing && (*missing)[type] > 0)
            result += helpers::format(_(" (%1% missing)"), civ::formatKnowledge((*missing)[type]));
    }
    return result;
}

bool hasMissingKnowledge(const civ::KnowledgePoints& missing)
{
    return helpers::contains_if(missing, [](const int points) { return points > 0; });
}

/// Waren, z. B. "4 Stones". progress: dazu, wie viele schon bezahlt sind
std::string getWareCostText(const civ::Technology& tech, const civ::PlayerResearch::Progress* progress)
{
    std::string result;
    for(unsigned i = 0; i < tech.cost.size(); ++i)
    {
        const civ::TechCost& cost = tech.cost[i];
        const std::string title =
          cost.wares.size() == 1u ? civ::getWareTitle(cost.wares.front()) : civ::splitName(cost.GetName());
        result += (result.empty() ? "" : ", ")
                  + (progress ? helpers::format("%1%/%2% %3%", progress->paid.at(i), cost.amount, title) :
                                helpers::format("%1% %2%", cost.amount, title));
    }
    return result;
}
} // namespace

iwResearch::iwResearch(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    // Auf kleinen Bildschirmen werden die Technologien im Baum schmaler
    : iwFlat(CGI_RESEARCH, FlatWidths{std::min(WIDE_WIDTH, VIDEODRIVER.GetRenderSize().x - 24u), NARROW_WIDTH},
             _("Research")),
      gwv_(gwv), gcFactory_(gcFactory)
{
    AddSearch(ID_Search, DrawPoint(0, 0), 150);
    AddRowList(ID_List, DrawPoint(0, 0), Extent(150, 100), NARROW_ROW_HEIGHT);
    AddFlatButton(ID_Research, DrawPoint(0, 0), Extent(90, 20), _("Research"), _("Research this technology now"));
    AddFlatButton(ID_Stop, DrawPoint(0, 0), Extent(50, 18), _("Stop"), _("Stop the research. What is paid stays paid"));
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
        AddFlatButton(ID_Knowledge + static_cast<unsigned>(type), DrawPoint(0, 0), Extent(70, 20), "");
    AddPlayerSelector(ID_Player, DrawPoint(0, 0), 150, gwv);
    MakeTree();
    UpdateRows();
    StartLayout();
}

bool iwResearch::IsViewingOwnPlayer() const
{
    return &GetViewedPlayer() == &gwv_.GetPlayer();
}

bool iwResearch::IsVisibleTech(const civ::TechIdx tech) const
{
    // Technologien abgeschalteter Erweiterungen gibt es in dieser Partie nicht
    return civ::getTechState(gwv_.GetWorld(), gwv_.GetPlayerId(), tech) != civ::TechState::Unavailable;
}

std::vector<civ::TechIdx> iwResearch::GetRequirements(const civ::TechIdx tech) const
{
    std::vector<civ::TechIdx> result;
    for(const std::vector<civ::TechIdx>& group : gwv_.GetWorld().GetTechTree().get(tech).requirements)
    {
        for(const civ::TechIdx requirement : group)
        {
            if(IsVisibleTech(requirement) && !helpers::contains(result, requirement))
                result.push_back(requirement);
        }
    }
    return result;
}

void iwResearch::MakeTree()
{
    const civ::TechTree& techTree = gwv_.GetWorld().GetTechTree();
    // Spalte: eine weiter rechts als die letzte Voraussetzung. Voraussetzungen stehen im Baum immer davor
    std::vector<unsigned> columnOf(techTree.size(), 0u);
    std::vector<std::vector<civ::TechIdx>> columns;
    for(civ::TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        if(!IsVisibleTech(tech))
            continue;
        for(const civ::TechIdx requirement : GetRequirements(tech))
            columnOf[tech] = std::max(columnOf[tech], columnOf[requirement] + 1u);
        if(columnOf[tech] >= columns.size())
            columns.resize(columnOf[tech] + 1u);
        columns[columnOf[tech]].push_back(tech);
    }
    numColumns_ = static_cast<unsigned>(columns.size());
    numRows_ = 0;
    for(const auto& column : columns)
        numRows_ = std::max(numRows_, static_cast<unsigned>(column.size()));

    std::vector<std::vector<civ::TechIdx>> successors(techTree.size());
    for(const auto& column : columns)
    {
        for(const civ::TechIdx tech : column)
        {
            for(const civ::TechIdx requirement : GetRequirements(tech))
                successors[requirement].push_back(tech);
        }
    }
    // Zeilen: Jede Technologie rückt in die Nähe der Technologien, mit denen sie verbunden ist, abwechselnd von links
    // und von rechts. Es bleibt die Anordnung mit den kürzesten Verbindungen
    std::vector<double> rowOf(techTree.size(), 0.);
    const auto assignRows = [&](const std::vector<civ::TechIdx>& column) {
        const unsigned first = (numRows_ - static_cast<unsigned>(column.size())) / 2u;
        for(unsigned i = 0; i < column.size(); ++i)
            rowOf[column[i]] = first + i;
    };
    for(const auto& column : columns)
        assignRows(column);
    const auto sortColumn = [&](std::vector<civ::TechIdx>& column, const auto& getNeighbours) {
        std::vector<std::pair<double, civ::TechIdx>> wishes;
        for(const civ::TechIdx tech : column)
        {
            const std::vector<civ::TechIdx> neighbours = getNeighbours(tech);
            double sum = 0.;
            for(const civ::TechIdx neighbour : neighbours)
                sum += rowOf[neighbour];
            wishes.emplace_back(neighbours.empty() ? rowOf[tech] : sum / static_cast<double>(neighbours.size()), tech);
        }
        std::stable_sort(wishes.begin(), wishes.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
        for(unsigned i = 0; i < column.size(); ++i)
            column[i] = wishes[i].second;
        assignRows(column);
    };
    const auto getLength = [&]() {
        double length = 0.;
        for(const auto& column : columns)
        {
            for(const civ::TechIdx tech : column)
            {
                for(const civ::TechIdx requirement : GetRequirements(tech))
                    length += std::abs(rowOf[tech] - rowOf[requirement]);
            }
        }
        return length;
    };
    auto best = columns;
    double bestLength = getLength();
    constexpr unsigned NUM_SWEEPS = 12;
    for(unsigned sweep = 0; sweep < NUM_SWEEPS; ++sweep)
    {
        if(sweep % 2 == 0)
        {
            for(auto it = columns.rbegin(); it != columns.rend(); ++it)
                sortColumn(*it, [&](const civ::TechIdx tech) { return successors[tech]; });
        } else
        {
            for(auto& column : columns)
                sortColumn(column, [&](const civ::TechIdx tech) { return GetRequirements(tech); });
        }
        const double length = getLength();
        if(length < bestLength)
        {
            bestLength = length;
            best = columns;
        }
    }
    nodes_.clear();
    for(unsigned column = 0; column < best.size(); ++column)
    {
        const unsigned first = (numRows_ - static_cast<unsigned>(best[column].size())) / 2u;
        for(unsigned i = 0; i < best[column].size(); ++i)
            nodes_.push_back({best[column][i], column, first + i});
    }
}

unsigned iwResearch::GetWideHeight() const
{
    return WIDE_TREE_Y + numRows_ * NODE_ROW_HEIGHT + WIDE_LEGEND_HEIGHT + WIDE_DETAIL_HEIGHT + 2u * MARGIN;
}

void iwResearch::Layout(const Extent& size)
{
    treeArea_.reset();
    detailArea_.reset();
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
        PlaceRow(ID_Knowledge, NUM_KNOWLEDGE_TYPES, DrawPoint(x, y), width, 18);
        y += 21;
        currentArea_ = Rect(DrawPoint(x, y), Extent(width, CURRENT_HEIGHT));
        y += static_cast<int>(CURRENT_HEIGHT) + 2;
        Place(ID_Search, DrawPoint(x, y), Extent(width, 20));
        y += 22;
        int bottom = static_cast<int>(size.y) - static_cast<int>(NARROW_MARGIN);
        if(selected_)
        {
            // Die Einzelheiten sind so hoch wie ihr Text
            unsigned numLines = 0;
            for(const TextLine& line : GetDetailLines(*selected_))
                numLines += static_cast<unsigned>(flat::wrapText(line.text, width - 10u).size());
            const unsigned height = std::min(numLines, MAX_NARROW_LINES) * NARROW_LINE_HEIGHT + 32u;
            bottom -= static_cast<int>(height);
            detailArea_ = Rect(DrawPoint(x, bottom), Extent(width, height));
            Place(ID_Research, DrawPoint(x + 4, bottom + static_cast<int>(height) - 24), Extent(width - 8u, 20));
            bottom -= 4;
        }
        Place(ID_List, DrawPoint(x, y), Extent(width, static_cast<unsigned>(std::max(0, bottom - y))));
    } else
    {
        const auto width = static_cast<int>(size.x);
        // Oben links die Wissenspunkte und die Suche, rechts die laufende Forschung
        PlaceRow(ID_Knowledge, NUM_KNOWLEDGE_TYPES, DrawPoint(MARGIN, MARGIN), 360, 24);
        Place(ID_Search, DrawPoint(MARGIN, MARGIN + 30), Extent(200, 22));
        PlacePlayerSelector(DrawPoint(MARGIN + 208, MARGIN + 31), 152);
        currentArea_ = Rect(DrawPoint(MARGIN + 376, MARGIN),
                            Extent(static_cast<unsigned>(width) - 376u - 2u * MARGIN, CURRENT_HEIGHT));
        Hide(ID_List);
        const int detailY = static_cast<int>(size.y - MARGIN - WIDE_DETAIL_HEIGHT);
        const int treeBottom = detailY - static_cast<int>(WIDE_LEGEND_HEIGHT);
        treeArea_ = Rect(
          DrawPoint(MARGIN, WIDE_TREE_Y),
          Extent(size.x - 2u * MARGIN, static_cast<unsigned>(std::max(0, treeBottom - static_cast<int>(WIDE_TREE_Y)))));
        detailArea_ = Rect(DrawPoint(MARGIN, detailY), Extent(size.x - 2u * MARGIN, WIDE_DETAIL_HEIGHT));
        Place(ID_Research, DrawPoint(width - static_cast<int>(MARGIN) - 126, detailY + 6), Extent(120, 24));
    }
    // Neben dem Namen der laufenden Forschung
    Place(ID_Stop, DrawPoint(currentArea_.right - 50, currentArea_.top), Extent(46, 18));
    GetCtrl<Window>(ID_Research)->SetVisible(selected_.has_value());
    UpdateRows();
}

bool iwResearch::MatchesSearch(const civ::TechIdx tech) const
{
    const std::string search = GetCtrl<ctrlSearch>(ID_Search)->GetText();
    if(search.empty())
        return true;
    // Auch was sie freischaltet: „mill“ findet Milling and Baking
    const civ::Technology& technology = gwv_.GetWorld().GetTechTree().get(tech);
    std::string text = std::string(_(technology.title)) + " " + technology.name;
    for(const BuildingType bld : technology.unlockedBuildings)
        text += " " + civ::getBuildingTitle(bld);
    for(const auto& [bld, good] : technology.unlockedProducts)
        text += " " + civ::getWareTitle(good);
    return civ::matchesSearch(text, search);
}

bool iwResearch::CanResearch(const civ::TechIdx tech) const
{
    return IsViewingOwnPlayer() && !GAMECLIENT.IsReplayModeOn()
           && civ::getTechState(gwv_.GetWorld(), GetViewedPlayer().GetPlayerId(), tech) == civ::TechState::Available;
}

void iwResearch::UpdateRows()
{
    const GameWorldBase& world = gwv_.GetWorld();
    const unsigned playerId = GetViewedPlayer().GetPlayerId();
    // Zuerst, was sofort fertig werden kann, dann, wofür noch Wissenspunkte fehlen
    std::array<std::vector<civ::TechIdx>, 4> groups;
    for(civ::TechIdx tech = 0; tech < world.GetTechTree().size(); ++tech)
    {
        if(!IsVisibleTech(tech) || !MatchesSearch(tech))
            continue;
        switch(civ::getTechState(world, playerId, tech))
        {
            case civ::TechState::Available:
            case civ::TechState::InProgress:
                groups[civ::hasEnoughKnowledge(world, playerId, tech) ? 0 : 1].push_back(tech);
                break;
            case civ::TechState::Researched: groups[3].push_back(tech); break;
            default: groups[2].push_back(tech); break;
        }
    }
    const std::array<const char*, 4> titles = {gettext_noop("Available"), gettext_noop("Points missing"),
                                               gettext_noop("Locked"), gettext_noop("Researched")};
    rows_.clear();
    for(unsigned i = 0; i < groups.size(); ++i)
    {
        if(groups[i].empty())
            continue;
        rows_.push_back({_(titles[i]) + (" (" + helpers::toString(groups[i].size()) + ")"), std::nullopt});
        for(const civ::TechIdx tech : groups[i])
            rows_.push_back({"", tech});
    }
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));

    const civ::KnowledgePoints total = civ::calcTotalKnowledge(GetViewedPlayer());
    const civ::KnowledgePoints available = civ::calcAvailableKnowledge(GetViewedPlayer());
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
    {
        auto* button = GetCtrl<ctrlFlatButton>(ID_Knowledge + static_cast<unsigned>(type));
        button->SetText(helpers::format("%1% %2%/%3%", civ::getShortName(type), civ::formatKnowledge(available[type]),
                                        civ::formatKnowledge(total[type])));
        button->SetTooltip(helpers::format(
          _("%1%: %2% knowledge points are free, %3% in total. Buildings and knowledge media bring them, finished "
            "research keeps them"),
          _(getKnowledgeTitle(type)), civ::formatKnowledge(available[type]), civ::formatKnowledge(total[type])));
    }
    GetCtrl<Window>(ID_Stop)->SetVisible(GetViewedPlayer().GetResearch().GetCurrent() && IsViewingOwnPlayer()
                                         && !GAMECLIENT.IsReplayModeOn());
    GetCtrl<ctrlFlatButton>(ID_Research)->SetEnabled(selected_ && CanResearch(*selected_));
}

std::vector<civ::TechIdx> iwResearch::GetShownTechs() const
{
    std::vector<civ::TechIdx> result;
    if(treeArea_)
    {
        for(const Node& node : nodes_)
        {
            if(MatchesSearch(node.tech))
                result.push_back(node.tech);
        }
        return result;
    }
    for(const Row& row : rows_)
    {
        if(row.tech)
            result.push_back(*row.tech);
    }
    return result;
}

void iwResearch::SelectTech(const std::optional<civ::TechIdx> tech)
{
    if(tech == selected_)
        return;
    selected_ = tech;
    Layout(GetIwSize());
    // Die Liste ist jetzt kürzer: Die gewählte Zeile soll zu sehen bleiben
    const auto it = helpers::find_if(rows_, [&](const Row& row) { return row.tech && row.tech == tech; });
    if(IsNarrow() && it != rows_.end())
        GetCtrl<ctrlRowList>(ID_List)->ShowRow(static_cast<unsigned>(it - rows_.begin()));
}

void iwResearch::Research(const civ::TechIdx tech)
{
    if(CanResearch(tech))
        gcFactory_.SetResearch(tech);
}

std::vector<iwResearch::TextLine> iwResearch::GetDetailLines(const civ::TechIdx tech) const
{
    const GameWorldBase& world = gwv_.GetWorld();
    const civ::TechTree& techTree = world.GetTechTree();
    const civ::Technology& technology = techTree.get(tech);
    const unsigned playerId = GetViewedPlayer().GetPlayerId();
    const civ::PlayerResearch& research = GetViewedPlayer().GetResearch();
    const bool isResearched = research.IsResearched(tech);
    std::vector<TextLine> lines;
    lines.push_back({helpers::format("%1% (%2%)", _(technology.title), getEraName(technology.era)), flat::TEXT_HEAD});
    if(!technology.description.empty())
        lines.push_back({_(technology.description), flat::TEXT});
    std::string unlocks;
    for(const BuildingType bld : technology.unlockedBuildings)
        unlocks += (unlocks.empty() ? "" : ", ") + civ::getBuildingTitle(bld);
    // Produkte, die ein Gebäude erst danach herstellt (technology in outputs und recipes, workshops.lua)
    for(const auto& [bld, good] : technology.unlockedProducts)
        unlocks += (unlocks.empty() ? "" : ", ") + civ::getWareTitle(good) + " (" + civ::getBuildingTitle(bld) + ")";
    if(!unlocks.empty())
        lines.push_back({std::string(_("Unlocks:")) + " " + unlocks, flat::GOOD});
    if(!technology.requirements.empty())
    {
        std::string text;
        bool hasAll = true;
        for(const std::vector<civ::TechIdx>& group : technology.requirements)
        {
            text += text.empty() ? "" : ", ";
            // Eine Gruppe braucht nur eine ihrer Technologien
            bool isDone = false;
            for(unsigned i = 0; i < group.size(); ++i)
            {
                text += (i > 0 ? std::string(" ") + _("or") + " " : "") + _(techTree.get(group[i]).title);
                isDone |= research.IsResearched(group[i]);
            }
            text += isDone ? "" : std::string(" ") + _("(missing)");
            hasAll &= isDone;
        }
        lines.push_back({std::string(_("Requires:")) + " " + text, hasAll ? flat::TEXT_DIM : flat::BAD});
    }
    if(technology.HasKnowledgeCost())
    {
        const civ::KnowledgePoints missing = civ::getMissingKnowledge(world, playerId, tech);
        const bool isMissing = !isResearched && hasMissingKnowledge(missing);
        lines.push_back(
          {std::string(_("Knowledge points:")) + " " + getKnowledgeCostText(technology, isMissing ? &missing : nullptr),
           isMissing ? flat::WARN : flat::TEXT_DIM});
    }
    const std::string wares = getWareCostText(technology, isResearched ? nullptr : research.GetProgress(tech));
    if(!wares.empty())
        lines.push_back({std::string(_("Wares:")) + " " + wares, flat::TEXT_DIM});
    if(technology.exclusive)
        lines.push_back({_("Only the player who researches it first gets it"), flat::WARN});
    if(const auto owner = civ::getExclusiveOwner(world, tech); owner && *owner != playerId)
        lines.push_back({helpers::format(_("Already researched by %1%"), world.GetPlayer(*owner).name), flat::BAD});
    return lines;
}

std::vector<std::string> iwResearch::GetDetails(const civ::TechIdx tech) const
{
    std::vector<std::string> result;
    for(const TextLine& line : GetDetailLines(tech))
        result.push_back(line.text);
    return result;
}

unsigned iwResearch::GetProgress(std::string& waitsFor) const
{
    const GameWorldBase& world = gwv_.GetWorld();
    const civ::PlayerResearch& research = GetViewedPlayer().GetResearch();
    const auto current = research.GetCurrent();
    if(!current)
        return 0;
    const civ::Technology& tech = world.GetTechTree().get(*current);
    const civ::PlayerResearch::Progress* progress = research.GetProgress(*current);
    // Zeit, Waren und Wissenspunkte müssen alle erfüllt sein. Der Balken zeigt, was am weitesten zurückliegt
    const unsigned researched = progress ? progress->researchedGFs : 0u;
    unsigned percent = tech.minResearchGFs > 0 ? std::min(100u, researched * 100u / tech.minResearchGFs) : 100u;
    if(const unsigned totalWares = tech.GetTotalCost())
    {
        unsigned paid = 0;
        for(unsigned i = 0; progress && i < tech.cost.size(); ++i)
            paid += progress->paid.at(i);
        percent = std::min(percent, paid * 100u / totalWares);
        if(paid < totalWares)
            waitsFor = std::string(_("Needs wares:")) + " " + getWareCostText(tech, progress);
    }
    const civ::KnowledgePoints missing = civ::getMissingKnowledge(world, GetViewedPlayer().GetPlayerId(), *current);
    std::string points;
    for(const auto type : helpers::enumRange<civ::KnowledgeType>())
    {
        if(missing[type] <= 0)
            continue;
        const int needed = tech.knowledgeCost[type] * civ::KNOWLEDGE_SCALE;
        percent = std::min(percent, static_cast<unsigned>(std::max(0, needed - missing[type]) * 100 / needed));
        points += (points.empty() ? "" : ", ") + civ::formatKnowledge(missing[type]) + " " + civ::getShortName(type);
    }
    if(!points.empty())
        waitsFor = std::string(_("Needs more points:")) + " " + points;
    if(waitsFor.empty() && researched < tech.minResearchGFs)
    {
        // 20 Spielschritte sind bei normaler Geschwindigkeit eine Sekunde
        waitsFor = helpers::format(_("%1% s left"), (tech.minResearchGFs - researched + 19u) / 20u);
    }
    return percent;
}

std::string iwResearch::GetCurrentText() const
{
    const auto current = GetViewedPlayer().GetResearch().GetCurrent();
    return current ? std::string(_(gwv_.GetWorld().GetTechTree().get(*current).title)) : _("No research");
}

unsigned iwResearch::GetStateColor(const civ::TechIdx tech) const
{
    const GameWorldBase& world = gwv_.GetWorld();
    const unsigned playerId = GetViewedPlayer().GetPlayerId();
    switch(civ::getTechState(world, playerId, tech))
    {
        case civ::TechState::Researched: return flat::GOOD;
        case civ::TechState::InProgress: return flat::MANUAL;
        case civ::TechState::Available:
            return civ::hasEnoughKnowledge(world, playerId, tech) ? flat::TEXT_HEAD : 0xFF9C7A32;
        case civ::TechState::TakenByOther: return flat::BAD;
        default: return flat::LINE;
    }
}

Rect iwResearch::GetNodeRect(const Node& node) const
{
    if(!treeArea_ || numColumns_ == 0)
        return Rect();
    // Die Spalten füllen die Breite, die Zeilen rücken enger zusammen, wenn der Bildschirm nicht reicht, und
    // auseinander, wenn der Spieler das Fenster höher zieht
    const unsigned columnWidth = (treeArea_->getSize().x + NODE_GAP) / numColumns_;
    const unsigned width = columnWidth > NODE_GAP + 20u ? columnWidth - NODE_GAP : 20u;
    const unsigned rowHeight = std::min(MAX_NODE_ROW_HEIGHT, treeArea_->getSize().y / std::max(1u, numRows_));
    const unsigned height = std::min(NODE_HEIGHT, rowHeight > 4u ? rowHeight - 4u : 1u);
    return Rect(treeArea_->getOrigin()
                  + DrawPoint(static_cast<int>(node.column * columnWidth),
                              static_cast<int>(node.row * rowHeight + (rowHeight - height) / 2u)),
                Extent(width, height));
}

std::optional<civ::TechIdx> iwResearch::GetTechAt(const Position& pos) const
{
    if(!treeArea_)
        return std::nullopt;
    const DrawPoint inContent = pos - GetContentPos();
    for(const Node& node : nodes_)
    {
        if(IsPointInRect(inContent, GetNodeRect(node)))
            return node.tech;
    }
    return std::nullopt;
}

void iwResearch::DrawEdges(const bool highlighted) const
{
    const std::optional<civ::TechIdx> focus = hovered_ ? hovered_ : selected_;
    const civ::PlayerResearch& research = GetViewedPlayer().GetResearch();
    const DrawPoint origin = GetContentPos();
    for(const Node& node : nodes_)
    {
        const Rect target = GetNodeRect(node);
        const DrawPoint end = origin + DrawPoint(target.left, target.top + static_cast<int>(target.getSize().y) / 2);
        for(const civ::TechIdx requirement : GetRequirements(node.tech))
        {
            const bool isFocused = focus && (*focus == node.tech || *focus == requirement);
            if(isFocused != highlighted)
                continue;
            const auto it = helpers::find_if(nodes_, [&](const Node& other) { return other.tech == requirement; });
            const Rect source = GetNodeRect(*it);
            const DrawPoint start =
              origin + DrawPoint(source.right, source.top + static_cast<int>(source.getSize().y) / 2);
            const unsigned color =
              isFocused ? flat::TEXT_HEAD : (research.IsResearched(requirement) ? EDGE_DONE : EDGE_OPEN);
            const unsigned thickness = isFocused ? 2u : 1u;
            // Senkrecht in der Lücke hinter der Voraussetzung, je Zeile etwas versetzt, damit sich die Linien
            // verschiedener Technologien unterscheiden lassen
            const int channel = start.x + 5 + static_cast<int>(it->row % 6u) * 4;
            flat::drawLine(start, DrawPoint(channel, start.y), color, thickness);
            if(node.column == it->column + 1u)
            {
                flat::drawLine(DrawPoint(channel, start.y), DrawPoint(channel, end.y), color, thickness);
                flat::drawLine(DrawPoint(channel, end.y), end, color, thickness);
                continue;
            }
            // Über mehrere Spalten: zwischen zwei Zeilen hindurch, nie hinter einer anderen Technologie
            const int lane = origin.y + target.top - 4 + static_cast<int>(it->row % 2u) * 2;
            const int lastChannel = end.x - 6;
            flat::drawLine(DrawPoint(channel, start.y), DrawPoint(channel, lane), color, thickness);
            flat::drawLine(DrawPoint(channel, lane), DrawPoint(lastChannel, lane), color, thickness);
            flat::drawLine(DrawPoint(lastChannel, lane), DrawPoint(lastChannel, end.y), color, thickness);
            flat::drawLine(DrawPoint(lastChannel, end.y), end, color, thickness);
        }
    }
}

void iwResearch::DrawNode(const Node& node) const
{
    const Rect inContent = GetNodeRect(node);
    const Rect area(GetContentPos(inContent.getOrigin()), inContent.getSize());
    const civ::TechState state = civ::getTechState(gwv_.GetWorld(), GetViewedPlayer().GetPlayerId(), node.tech);
    const bool matches = MatchesSearch(node.tech);
    unsigned color = NODE_LOCKED;
    if(state == civ::TechState::Researched)
        color = NODE_RESEARCHED;
    else if(state == civ::TechState::InProgress)
        color = flat::SELECTED;
    else if(state == civ::TechState::Available)
        color = flat::HEADING;
    const bool isFocused = hovered_ == node.tech || selected_ == node.tech;
    flat::drawBox(area, matches ? color : NODE_LOCKED, isFocused ? flat::TEXT : GetStateColor(node.tech));
    // Strich links in der Farbe des Zustands
    DrawRectangle(Rect(area.getOrigin(), Extent(4, area.getSize().y)), GetStateColor(node.tech));
    const bool isDim =
      !matches || state == civ::TechState::MissingRequirements || state == civ::TechState::TakenByOther;
    flat::drawText(Rect(area.getOrigin() + DrawPoint(9, 0), Extent(area.getSize().x - 12u, area.getSize().y)),
                   _(gwv_.GetWorld().GetTechTree().get(node.tech).title), isDim ? flat::TEXT_DIM : flat::TEXT);
}

void iwResearch::DrawTree() const
{
    DrawEdges(false);
    DrawEdges(true);
    for(const Node& node : nodes_)
        DrawNode(node);
    // Was die Farben bedeuten
    const std::array<std::pair<const char*, unsigned>, 5> legend = {{{gettext_noop("Researched"), flat::GOOD},
                                                                     {gettext_noop("In progress"), flat::MANUAL},
                                                                     {gettext_noop("Available"), flat::TEXT_HEAD},
                                                                     {gettext_noop("Points missing"), 0xFF9C7A32},
                                                                     {gettext_noop("Locked"), flat::LINE}}};
    DrawPoint pos = GetContentPos(DrawPoint(static_cast<int>(MARGIN), treeArea_->bottom + 2));
    for(const auto& [title, color] : legend)
    {
        DrawRectangle(Rect(pos + DrawPoint(0, 4), Extent(10, 10)), color);
        const unsigned width = NormalFont->getWidth(_(title));
        flat::drawText(Rect(pos + DrawPoint(15, 0), Extent(width + 2u, 18)), _(title), flat::TEXT_DIM);
        pos.x += static_cast<int>(width) + 34;
    }
}

void iwResearch::DrawBackground()
{
    iwFlat::DrawBackground();
    // Die laufende Forschung
    const DrawPoint pos = GetContentPos(currentArea_.getOrigin());
    const unsigned width = currentArea_.getSize().x;
    const bool isResearching = GetViewedPlayer().GetResearch().GetCurrent().has_value();
    flat::drawText(Rect(pos, Extent(width - 54u, 18)), GetCurrentText(), isResearching ? flat::TEXT : flat::WARN);
    std::string waitsFor;
    const unsigned percent = GetProgress(waitsFor);
    flat::drawBar(Rect(pos + DrawPoint(0, 20), Extent(width, 16)), percent, 100, flat::MANUAL,
                  isResearching ? helpers::toString(percent) + "%" : "");
    if(!isResearching)
        waitsFor = IsNarrow() ? _("Choose one below") : _("Choose a technology below and click \"Research\"");
    flat::drawText(Rect(pos + DrawPoint(0, 38), Extent(width, 16)), waitsFor, flat::TEXT_DIM);

    if(treeArea_)
        DrawTree();
    if(!detailArea_)
        return;
    const Rect area(GetContentPos(detailArea_->getOrigin()), detailArea_->getSize());
    flat::drawBox(area, flat::PANEL_DARK);
    if(!selected_)
    {
        flat::drawText(Rect(area.getOrigin() + DrawPoint(8, 6), Extent(area.getSize().x - 16u, 16)),
                       _("Click a technology for its details, or hold the mouse over it"), flat::TEXT_DIM);
        return;
    }
    const unsigned lineHeight = IsNarrow() ? NARROW_LINE_HEIGHT : 16u;
    const unsigned textWidth = area.getSize().x - (IsNarrow() ? 10u : 150u);
    const int bottom = area.bottom - (IsNarrow() ? 26 : 2);
    int y = area.top + 4;
    for(const TextLine& line : GetDetailLines(*selected_))
    {
        for(const std::string& part : flat::wrapText(line.text, textWidth))
        {
            if(y + static_cast<int>(lineHeight) > bottom)
                return;
            flat::drawText(Rect(DrawPoint(area.left + (IsNarrow() ? 5 : 8), y), Extent(textWidth, lineHeight)), part,
                           line.color);
            y += static_cast<int>(lineHeight);
        }
    }
}

void iwResearch::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                         const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(!entry.tech)
    {
        DrawHeading(area, entry.heading);
        return;
    }
    const civ::TechIdx tech = *entry.tech;
    DrawRectangle(area, selected_ == tech ? flat::SELECTED :
                                            (mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW)));
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    DrawRectangle(Rect(pos + DrawPoint(1, 1), Extent(4, size.y - 2u)), GetStateColor(tech));
    const civ::TechState state = civ::getTechState(gwv_.GetWorld(), GetViewedPlayer().GetPlayerId(), tech);
    const bool isDim = state != civ::TechState::Available && state != civ::TechState::InProgress;
    flat::drawText(Rect(pos + DrawPoint(10, 0), Extent(size.x - 14u - START_WIDTH, size.y)),
                   _(gwv_.GetWorld().GetTechTree().get(tech).title), isDim ? flat::TEXT_DIM : flat::TEXT);
    if(!CanResearch(tech))
        return;
    const flat::Column start{static_cast<int>(size.x - START_WIDTH), START_WIDTH - 1u};
    const Rect button = flat::getColumn(area, start, 1);
    flat::drawButton(button, "", mousePos && flat::isInColumn(*mousePos, start));
    flat::drawArrow(button);
}

void iwResearch::ClickRow(const unsigned listId, const unsigned row, const DrawPoint& pos, const bool isDrag)
{
    if(isDrag || row >= rows_.size() || !rows_[row].tech)
        return;
    const civ::TechIdx tech = *rows_[row].tech;
    const unsigned rowWidth = GetCtrl<ctrlRowList>(listId)->GetRowWidth();
    if(CanResearch(tech) && pos.x >= static_cast<int>(rowWidth - START_WIDTH))
        Research(tech);
    else
        SelectTech(selected_ == tech ? std::nullopt : std::optional<civ::TechIdx>(tech));
}

std::string iwResearch::GetRowTooltip(const unsigned listId, const unsigned row, const DrawPoint& pos)
{
    if(row >= rows_.size() || !rows_[row].tech)
        return "";
    const civ::TechIdx tech = *rows_[row].tech;
    const unsigned rowWidth = GetCtrl<ctrlRowList>(listId)->GetRowWidth();
    if(CanResearch(tech) && pos.x >= static_cast<int>(rowWidth - START_WIDTH))
        return _("Research this technology now");
    std::string text;
    for(const std::string& line : GetDetails(tech))
        text += (text.empty() ? "" : "\n") + line;
    return text;
}

bool iwResearch::Msg_LeftDown(const MouseCoords& mc)
{
    if(const auto tech = GetTechAt(mc.pos))
    {
        SelectTech(tech);
        return true;
    }
    return iwFlat::Msg_LeftDown(mc);
}

void iwResearch::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_Research && selected_)
        Research(*selected_);
    else if(ctrl_id == ID_Stop && IsViewingOwnPlayer())
        gcFactory_.SetResearch(std::nullopt);
}

void iwResearch::Msg_EditChange(const unsigned /*ctrl_id*/)
{
    UpdateRows();
    GetCtrl<ctrlRowList>(ID_List)->SetFirstRow(0);
}

const GamePlayer& iwResearch::GetViewedPlayer() const
{
    return gwv_.GetShownPlayer();
}

void iwResearch::OnShownPlayerChanged()
{
    UpdateRows();
}

unsigned iwResearch::GetMinWideWidth() const
{
    return std::min(iwFlat::GetMinWideWidth(), MIN_WIDE_WIDTH);
}

void iwResearch::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdatePlayerSelector(gwv_);
    // Im Baum gibt es keine Steuerelemente je Technologie: Der Mauszeiger wird hier abgefragt
    const Position mousePos = VIDEODRIVER.GetMousePos();
    std::optional<civ::TechIdx> hovered;
    if(treeArea_ && WINDOWMANAGER.FindWindowAtPos(mousePos) == this)
        hovered = GetTechAt(mousePos);
    if(hovered != hovered_)
    {
        hovered_ = hovered;
        std::string text;
        if(hovered)
        {
            for(const std::string& line : GetDetails(*hovered))
                text += (text.empty() ? "" : "\n") + line;
        }
        treeTooltip_.Show(text);
    }
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= UPDATE_INTERVAL)
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

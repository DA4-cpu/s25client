// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwConstruction.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/noBuildingSite.h"
#include "civ/WareGuide.h"
#include "controls/flatStyle.h"
#include "helpers/toString.h"
#include "iwDemolishBuilding.h"
#include "iwGuide.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>

namespace {
constexpr unsigned WIDTH = 384;
constexpr unsigned MARGIN = 6;
constexpr unsigned HEADER_HEIGHT = 60;
constexpr unsigned PICTURE_WIDTH = 76;
constexpr unsigned ROW_HEIGHT = 19;
constexpr unsigned MAX_ROWS = 15;
constexpr unsigned BUTTON_HEIGHT = 22;
enum
{
    ID_List = 1,
    ID_Details,
    ID_GoTo,
    ID_Demolish
};
} // namespace

iwConstruction::iwConstruction(GameWorldView& gwv, const noBuildingSite* const site)
    : iwFlat(CGI_BUILDING + MapBase::CreateGUIID(site->GetPos()), IngameWindow::posAtMouse, Extent(WIDTH, 200),
             std::string(_("Building site:")) + " " + civ::getBuildingTitle(site->GetBuildingType())),
      gwv_(gwv), site_(site), guide_(getWareGuide(gwv.GetWorld()))
{
    const auto numCosts = static_cast<unsigned>(BUILDING_COSTS[site->GetBuildingType()].size());
    const unsigned listHeight = std::clamp(numCosts, 1u, MAX_ROWS) * ROW_HEIGHT;
    AddRowList(ID_List, DrawPoint(0, 0), Extent(WIDTH - 2u * MARGIN, listHeight), ROW_HEIGHT)->SetNumRows(numCosts);
    AddFlatButton(ID_Details, DrawPoint(0, 0), Extent(80, BUTTON_HEIGHT), _("Details"),
                  _("Costs, inputs, outputs, tools and duration"));
    AddFlatButton(ID_GoTo, DrawPoint(0, 0), Extent(80, BUTTON_HEIGHT), _("Go to"), _("Go to place"));
    AddFlatButton(ID_Demolish, DrawPoint(0, 0), Extent(86, BUTTON_HEIGHT), _("Demolish"), _("Demolish house"));
    SetAutoSize(Extent(WIDTH, HEADER_HEIGHT + listHeight + BUTTON_HEIGHT + 3u * MARGIN));
    MoveNextToMouse();
}

void iwConstruction::Layout(const Extent& size)
{
    const int buttonY = static_cast<int>(size.y) - static_cast<int>(MARGIN + BUTTON_HEIGHT);
    constexpr int listY = MARGIN + HEADER_HEIGHT;
    Place(ID_List, DrawPoint(MARGIN, listY),
          Extent(size.x - 2u * MARGIN, static_cast<unsigned>(std::max(0, buttonY - static_cast<int>(MARGIN) - listY))));
    Place(ID_Details, DrawPoint(MARGIN, buttonY), Extent(80, BUTTON_HEIGHT));
    Place(ID_GoTo, DrawPoint(MARGIN + 84, buttonY), Extent(80, BUTTON_HEIGHT));
    Place(ID_Demolish, DrawPoint(static_cast<int>(size.x - MARGIN) - 86, buttonY), Extent(86, BUTTON_HEIGHT));
}

std::string iwConstruction::GetNote(const unsigned row) const
{
    const std::vector<noBuildingSite::Material>& materials = site_->GetMaterials();
    if(row >= materials.size())
        return "";
    const unsigned needed = BUILDING_COSTS[site_->GetBuildingType()][row].amount;
    const unsigned here = materials[row].used + static_cast<unsigned>(materials[row].delivered.size());
    if(here >= needed)
        return _("complete");
    const auto ordered = static_cast<unsigned>(materials[row].ordered.size());
    const unsigned missing = needed - here;
    if(ordered >= missing)
        return helpers::toString(ordered) + " " + _("coming");
    return helpers::toString(missing - ordered) + " " + _("missing");
}

std::vector<std::string> iwConstruction::GetTexts() const
{
    std::vector<std::string> result;
    const BuildingCosts& costs = BUILDING_COSTS[site_->GetBuildingType()];
    for(unsigned i = 0; i < costs.size(); ++i)
        result.push_back(guide_->GetGroupTitle(costs[i].wares) + " " + GetNote(i));
    return result;
}

void iwConstruction::DrawContent()
{
    const DrawPoint pos = GetContentPos(DrawPoint(MARGIN, MARGIN));
    const Rect picture(pos, Extent(PICTURE_WIDTH, HEADER_HEIGHT - 6u));
    flat::drawBox(picture, flat::PANEL_DARK);
    flat::drawTexture(&site_->GetBuildingImage(), Rect(pos + DrawPoint(3, 3), picture.getSize() - Extent(6, 6)));
    const DrawPoint textPos = pos + DrawPoint(PICTURE_WIDTH + 8, 0);
    const unsigned textWidth = GetIwSize().x - 2u * MARGIN - PICTURE_WIDTH - 8u;
    flat::drawText(Rect(textPos, Extent(textWidth, 18)),
                   site_->HasBuilder() ? _("Under construction") : _("Waits for its builder"),
                   site_->HasBuilder() ? flat::TEXT : flat::WARN);
    const unsigned progress = site_->GetBuildProgress();
    flat::drawBar(Rect(textPos + DrawPoint(0, 20), Extent(textWidth, 18)), progress, 100, flat::GOOD,
                  std::string(_("Built")) + " " + helpers::toString(progress) + "%");
}

void iwConstruction::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                             const std::optional<DrawPoint>& mousePos)
{
    const BuildingCosts& costs = BUILDING_COSTS[site_->GetBuildingType()];
    const std::vector<noBuildingSite::Material>& materials = site_->GetMaterials();
    if(row >= costs.size() || row >= materials.size())
        return;
    const noBuildingSite::Material& material = materials[row];
    const unsigned needed = costs[row].amount;
    const unsigned here = material.used + static_cast<unsigned>(material.delivered.size());
    DrawRectangle(area, mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    // Breiter gezogen: Der Name bekommt den Platz
    constexpr int nameX = 27;
    const int shift = static_cast<int>(size.x) - static_cast<int>(WIDTH - 2u * MARGIN);
    const int barX = 222 + std::max(0, shift), noteX = barX + 52;
    const GoodType icon = material.delivered.empty() ? costs[row].wares.front() : material.delivered.front();
    flat::drawWare(icon, Rect(pos + DrawPoint(3, 1), Extent(21, size.y - 2u)), here == 0);
    flat::drawText(Rect(pos + DrawPoint(nameX, 0), Extent(barX - nameX - 4, size.y)),
                   guide_->GetGroupTitle(costs[row].wares));
    flat::drawBar(Rect(pos + DrawPoint(barX, 1), Extent(noteX - barX - 6, size.y - 2u)), here, needed,
                  here >= needed ? flat::GOOD : (here > 0 ? flat::WARN : flat::BAD),
                  helpers::toString(here) + "/" + helpers::toString(needed));
    flat::drawText(Rect(pos + DrawPoint(noteX, 0), Extent(size.x - noteX - 6u, size.y)), GetNote(row),
                   here >= needed ? flat::GOOD : flat::TEXT_DIM, NormalFont, FontStyle::AlignH::RIGHT);
}

void iwConstruction::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/,
                              const bool isDrag)
{
    const BuildingCosts& costs = BUILDING_COSTS[site_->GetBuildingType()];
    if(!isDrag && row < costs.size())
        iwGuide::Open(gwv_.GetViewer(), costs[row].wares.front());
}

std::string iwConstruction::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    const BuildingCosts& costs = BUILDING_COSTS[site_->GetBuildingType()];
    if(row >= costs.size())
        return "";
    const std::vector<GoodType>& wares = costs[row].wares;
    if(wares.size() == 1u)
        return civ::getWareTitle(wares.front());
    constexpr unsigned MAX_NAMES = 12;
    std::string names;
    for(unsigned i = 0; i < wares.size() && i < MAX_NAMES; ++i)
        names += (i ? ", " : "") + civ::getWareTitle(wares[i]);
    return std::string(_("Any of:")) + " " + names + (wares.size() > MAX_NAMES ? ", ..." : "");
}

void iwConstruction::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_Details: showBuildingHelp(gwv_.GetViewer(), site_->GetBuildingType()); break;
        case ID_GoTo: gwv_.MoveToMapPt(site_->GetPos()); break;
        case ID_Demolish:
            Close();
            WINDOWMANAGER.Show(std::make_unique<iwDemolishBuilding>(gwv_, site_));
            break;
        default: break;
    }
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwHouse.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/nobHouse.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/flatStyle.h"
#include "helpers/containerUtils.h"
#include "iwDemolishBuilding.h"
#include "iwGuide.h"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <list>
#include <memory>

namespace {
constexpr unsigned WIDTH = 356;
constexpr unsigned MARGIN = 6;
constexpr unsigned HEADER_HEIGHT = 60;
constexpr unsigned PICTURE_WIDTH = 76;
constexpr unsigned ROW_HEIGHT = 19;
constexpr unsigned BUTTON_HEIGHT = 22;
enum
{
    ID_List = 1,
    ID_Details,
    ID_GoTo,
    ID_Next,
    ID_Demolish
};
} // namespace

iwHouse::iwHouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobHouse* const building)
    : iwFlat(CGI_BUILDING + MapBase::CreateGUIID(building->GetPos()), IngameWindow::posAtMouse, Extent(WIDTH, 200),
             civ::getBuildingTitle(building->GetBuildingType())),
      gwv_(gwv), gcFactory_(gcFactory), building_(building), rows_(getDwellingRows(gwv.GetWorld(), *building))
{
    const unsigned listHeight = static_cast<unsigned>(rows_.size()) * ROW_HEIGHT;
    AddRowList(ID_List, DrawPoint(0, 0), Extent(WIDTH - 2u * MARGIN, listHeight), ROW_HEIGHT)
      ->SetNumRows(static_cast<unsigned>(rows_.size()));
    AddFlatButton(ID_Details, DrawPoint(0, 0), Extent(60, BUTTON_HEIGHT), _("Details"), _("Costs and beds"));
    AddFlatButton(ID_GoTo, DrawPoint(0, 0), Extent(52, BUTTON_HEIGHT), _("Go to"), _("Go to place"));
    AddFlatButton(ID_Next, DrawPoint(0, 0), Extent(46, BUTTON_HEIGHT), _("Next"),
                  _("Go to next building of same type"));
    AddFlatButton(ID_Demolish, DrawPoint(0, 0), Extent(78, BUTTON_HEIGHT), _("Demolish"), _("Demolish house"));
    SetAutoSize(Extent(WIDTH, HEADER_HEIGHT + listHeight + BUTTON_HEIGHT + 3u * MARGIN));
    MoveNextToMouse();
}

void iwHouse::Layout(const Extent& size)
{
    const int buttonY = static_cast<int>(size.y) - static_cast<int>(MARGIN + BUTTON_HEIGHT);
    constexpr int listY = MARGIN + HEADER_HEIGHT;
    Place(ID_List, DrawPoint(MARGIN, listY),
          Extent(size.x - 2u * MARGIN, static_cast<unsigned>(std::max(0, buttonY - static_cast<int>(MARGIN) - listY))));
    Place(ID_Details, DrawPoint(MARGIN, buttonY), Extent(60, BUTTON_HEIGHT));
    Place(ID_GoTo, DrawPoint(MARGIN + 64, buttonY), Extent(52, BUTTON_HEIGHT));
    Place(ID_Next, DrawPoint(MARGIN + 120, buttonY), Extent(46, BUTTON_HEIGHT));
    Place(ID_Demolish, DrawPoint(static_cast<int>(size.x - MARGIN) - 78, buttonY), Extent(78, BUTTON_HEIGHT));
}

std::vector<std::string> iwHouse::GetTexts() const
{
    std::vector<std::string> result;
    for(const DwellingRow& row : rows_)
        result.push_back(row.text + (row.barText.empty() ? "" : " " + row.barText)
                         + (row.note.empty() ? "" : " " + row.note));
    return result;
}

void iwHouse::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    rows_ = getDwellingRows(gwv_.GetWorld(), *building_);
    GetCtrl<ctrlRowList>(ID_List)->SetNumRows(static_cast<unsigned>(rows_.size()));
}

void iwHouse::DrawContent()
{
    const DrawPoint pos = GetContentPos(DrawPoint(MARGIN, MARGIN));
    const Rect picture(pos, Extent(PICTURE_WIDTH, HEADER_HEIGHT - 6u));
    flat::drawBox(picture, flat::PANEL_DARK);
    flat::drawTexture(&building_->GetBuildingImage(), Rect(pos + DrawPoint(3, 3), picture.getSize() - Extent(6, 6)));
    const DrawPoint textPos = pos + DrawPoint(PICTURE_WIDTH + 8, 0);
    const unsigned textWidth = GetIwSize().x - 2u * MARGIN - PICTURE_WIDTH - 8u;
    const std::vector<std::string> lines =
      flat::wrapText(_("The residents fetch food, water and firewood from the nearest warehouse. "
                       "They work where they are needed."),
                     textWidth);
    for(unsigned i = 0; i < lines.size() && i < 3u; ++i)
        flat::drawText(Rect(textPos + DrawPoint(0, static_cast<int>(i) * 18), Extent(textWidth, 18)), lines[i],
                       flat::TEXT_DIM);
}

void iwHouse::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                      const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const DwellingRow& entry = rows_[row];
    if(entry.isHeading)
    {
        DrawHeading(area, entry.text);
        return;
    }
    DrawRectangle(area,
                  entry.good != GoodType::Nothing && mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    if(entry.barWhole == 0)
    {
        flat::drawText(Rect(pos + DrawPoint(6, 0), Extent(size.x - 12u, size.y)), entry.text, entry.color);
        return;
    }
    // Breiter gezogen: Name, Balken und Bemerkung teilen sich den Platz
    const int extra = std::max(0, static_cast<int>(size.x) - static_cast<int>(WIDTH - 2u * MARGIN));
    constexpr int nameX = 27;
    const int barX = 130 + extra / 3, noteX = 226 + extra * 2 / 3;
    flat::drawWare(entry.good, Rect(pos + DrawPoint(3, 1), Extent(21, size.y - 2u)));
    flat::drawText(Rect(pos + DrawPoint(nameX, 0), Extent(barX - nameX - 4, size.y)), entry.text, entry.color);
    flat::drawBar(Rect(pos + DrawPoint(barX, 1), Extent(noteX - barX - 6, size.y - 2u)), entry.barPart, entry.barWhole,
                  entry.barColor, entry.barText);
    flat::drawText(Rect(pos + DrawPoint(noteX, 0), Extent(size.x - noteX - 6u, size.y)), entry.note, flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::RIGHT);
}

void iwHouse::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/, const bool isDrag)
{
    if(!isDrag && row < rows_.size() && rows_[row].good != GoodType::Nothing)
        iwGuide::Open(gwv_.GetViewer(), rows_[row].good);
}

std::string iwHouse::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    return row < rows_.size() ? rows_[row].tooltip : "";
}

void iwHouse::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_Details: showBuildingHelp(gwv_.GetViewer(), building_->GetBuildingType()); break;
        case ID_GoTo: gwv_.MoveToMapPt(building_->GetPos()); break;
        case ID_Demolish:
            Close();
            WINDOWMANAGER.Show(std::make_unique<iwDemolishBuilding>(gwv_, building_));
            break;
        case ID_Next:
        {
            std::vector<nobHouse*> houses;
            for(nobHouse* house : gwv_.GetWorld().GetPlayer(building_->GetPlayer()).GetBuildingRegister().GetHouses())
            {
                if(house->GetBuildingType() == building_->GetBuildingType())
                    houses.push_back(house);
            }
            const auto it = helpers::find(houses, building_);
            if(it == houses.end())
                break;
            nobHouse* next = it + 1 == houses.end() ? houses.front() : *(it + 1);
            Close();
            gwv_.MoveToMapPt(next->GetPos());
            WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHouse>(gwv_, gcFactory_, next)).SetPos(GetPos());
            break;
        }
    }
}

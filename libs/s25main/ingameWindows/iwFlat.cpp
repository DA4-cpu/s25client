// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwFlat.h"
#include "Cheats.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "civ/TechTree.h"
#include "civ/WareGuide.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/flatStyle.h"
#include "world/GameWorld.h"
#include "world/GameWorldViewer.h"

namespace {
constexpr unsigned BUTTON_HEIGHT = 22;
constexpr unsigned SEARCH_HEIGHT = 22;
} // namespace

std::shared_ptr<const civ::WareGuide> getWareGuide(const GameWorldBase& world)
{
    // Der Inhalt aus Lua gehört zur Partie. Eine neue Partie hat einen neuen
    static std::weak_ptr<const civ::Content> guideContent;
    static const GameWorldBase* guideWorld = nullptr;
    static std::shared_ptr<const civ::WareGuide> guide;
    const std::shared_ptr<const civ::Content>& content = world.GetTechTree().GetContentPtr();
    if(!guide || guideWorld != &world || guideContent.lock() != content)
    {
        guide = std::make_shared<const civ::WareGuide>(world);
        guideWorld = &world;
        guideContent = content;
    }
    return guide;
}

iwFlat::iwFlat(const unsigned id, const DrawPoint& pos, const Extent& contentSize, const std::string& title)
    : IngameWindow(id, pos, contentSize, title, nullptr)
{
    SetIwSize(contentSize);
}

void iwFlat::DrawBackground()
{
    DrawRectangle(Rect(GetPos() + DrawPoint(contentOffset), GetIwSize()), flat::PANEL);
}

DrawPoint iwFlat::GetContentPos(const DrawPoint& pos) const
{
    return GetDrawPos() + DrawPoint(contentOffset) + pos;
}

ctrlFlatButton* iwFlat::AddFlatButton(const unsigned id, const DrawPoint& pos, const Extent& size,
                                      const std::string& text, const std::string& tooltip, const glFont* font)
{
    return AddCtrl(std::make_unique<ctrlFlatButton>(this, id, DrawPoint(contentOffset) + pos, size, text, tooltip,
                                                    font ? font : NormalFont));
}

ctrlSearch* iwFlat::AddSearch(const unsigned id, const DrawPoint& pos, const unsigned width)
{
    return AddCtrl(
      std::make_unique<ctrlSearch>(this, id, DrawPoint(contentOffset) + pos, Extent(width, SEARCH_HEIGHT)));
}

ctrlRowList* iwFlat::AddRowList(const unsigned id, const DrawPoint& pos, const Extent& size, const unsigned rowHeight)
{
    return AddCtrl(std::make_unique<ctrlRowList>(this, id, DrawPoint(contentOffset) + pos, size, rowHeight, *this));
}

void iwFlat::AddButtonColumn(const unsigned firstId, const DrawPoint& pos, const unsigned width,
                             const std::vector<std::string>& texts)
{
    for(unsigned i = 0; i < texts.size(); ++i)
    {
        // Mit Zahl steht der Text links
        AddFlatButton(firstId + i, pos + DrawPoint(0, static_cast<int>(i * (BUTTON_HEIGHT + 2u))),
                      Extent(width, BUTTON_HEIGHT), texts[i])
          ->SetNumber(" ");
    }
}

void iwFlat::CheckButton(const unsigned firstId, const unsigned numButtons, const unsigned checked)
{
    for(unsigned i = 0; i < numButtons; ++i)
        GetCtrl<ctrlFlatButton>(firstId + i)->SetChecked(i == checked);
}

void iwFlat::AddPlayerSelector(const unsigned id, const DrawPoint& pos, const unsigned width,
                               const GameWorldViewer& gwv)
{
    playerSelectorId_ = id;
    ctrlComboBox* players =
      AddComboBox(id, DrawPoint(contentOffset) + pos, Extent(width, 20), TextureColor::Grey, SmallFont, 100);
    players->SetVisible(false);
    unsigned own = 0;
    const GameWorldBase& world = gwv.GetWorld();
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        const GamePlayer& player = world.GetPlayer(i);
        if(!player.isUsed())
            continue;
        if(i == gwv.GetPlayerId())
            own = static_cast<unsigned>(selectablePlayers_.size());
        players->AddItem(player.isHuman() ? player.name : player.name + " (" + _("AI") + ")");
        selectablePlayers_.push_back(i);
    }
    players->SetSelection(static_cast<unsigned short>(own));
}

void iwFlat::UpdatePlayerSelector(const GameWorldViewer& gwv)
{
    if(!playerSelectorId_)
        return;
    const GameInterface* gi = gwv.GetWorld().GetGameInterface();
    const bool showPlayers = gi && gi->GI_GetCheats().isCheatModeOn();
    auto* players = GetCtrl<ctrlComboBox>(*playerSelectorId_);
    if(players->IsVisible() != showPlayers)
    {
        players->SetVisible(showPlayers);
        otherPlayer_.reset();
    }
}

const GamePlayer& iwFlat::GetSelectedPlayer(const GameWorldViewer& gwv) const
{
    return otherPlayer_ ? gwv.GetWorld().GetPlayer(*otherPlayer_) : gwv.GetPlayer();
}

void iwFlat::Msg_ComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    if(playerSelectorId_ == ctrl_id && selection < selectablePlayers_.size())
        otherPlayer_ = selectablePlayers_[selection];
}

void iwFlat::DrawHeading(const Rect& area, const std::string& title, const std::string& number)
{
    DrawRectangle(area, flat::HEADING);
    const Rect textArea(area.getOrigin() + DrawPoint(6, 0), Extent(area.getSize().x - 12u, area.getSize().y));
    flat::drawText(textArea, title, flat::TEXT_HEAD);
    flat::drawText(textArea, number, flat::TEXT_DIM, SmallFont, FontStyle::AlignH::RIGHT);
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwFlat.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "civ/TechTree.h"
#include "civ/WareGuide.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/ctrlWareBar.h"
#include "controls/flatStyle.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>

namespace {
constexpr unsigned BUTTON_HEIGHT = 22;
constexpr unsigned SEARCH_HEIGHT = 22;
/// Höher als die IDs aller anderen Steuerelemente
constexpr unsigned ID_WIDTH_TOGGLE = 0xFFFFFF;
constexpr Extent TOGGLE_SIZE(20, 14);
/// Die Ecke der Titelleiste mit dem Knopf zum Verkleinern
constexpr unsigned TITLE_CORNER = 34;
/// Fenster, die in ihrer schmalen Fassung nebeneinander stehen sollen
constexpr std::array<GUI_ID, 7> NARROW_WINDOWS = {CGI_INVENTORY, CGI_TOOLS,    CGI_DISTRIBUTION, CGI_BUILDINGS,
                                                  CGI_GUIDE,     CGI_RESEARCH, CGI_POPULATION};

/// Oberster Rand der Fenster: unter der Warenleiste
unsigned getTopBorder()
{
    return SETTINGS.wareBar.show ? ctrlWareBar::HEIGHT : 0u;
}

unsigned getAvailableHeight()
{
    const unsigned screenHeight = VIDEODRIVER.GetRenderSize().y;
    return screenHeight - std::min(screenHeight, getTopBorder());
}

const PersistentWindowSettings* findSettings(const unsigned id)
{
    const auto it = SETTINGS.windows.persistentSettings.find(static_cast<GUI_ID>(id));
    return it == SETTINGS.windows.persistentSettings.end() ? nullptr : &it->second;
}

bool hasSavedPosition(const unsigned id)
{
    const PersistentWindowSettings* settings = findSettings(id);
    return settings && settings->lastPos.isValid();
}

bool isSavedNarrow(const unsigned id)
{
    const PersistentWindowSettings* settings = findSettings(id);
    return settings && settings->isNarrow;
}

/// Knopf in der Titelleiste: wechselt zwischen breiter und schmaler Fassung. Er zeigt die Form, die das Fenster danach
/// hat
class ctrlWidthToggle final : public ctrlButton
{
public:
    ctrlWidthToggle(iwFlat& owner, const DrawPoint& pos)
        : ctrlButton(&owner, ID_WIDTH_TOGGLE, pos, TOGGLE_SIZE, TextureColor::Invisible, ""), owner_(owner)
    {}

    bool Msg_LeftUp(const MouseCoords& mc) override
    {
        const bool isClicked = state == ButtonState::Pressed && IsMouseOver(mc);
        if(state == ButtonState::Pressed)
            state = ButtonState::Up;
        if(isClicked)
            owner_.SetNarrow(!owner_.IsNarrow());
        return isClicked;
    }

protected:
    void Draw_() override
    {
        const bool isHovered = state != ButtonState::Up;
        flat::drawBox(GetDrawRect(), isHovered ? flat::SELECTED : flat::HEADING);
        DrawContent();
    }
    void DrawContent() const override
    {
        // Umriss eines breiten oder eines schmalen Fensters mit Titelleiste
        const Extent size = owner_.IsNarrow() ? Extent(12, 8) : Extent(5, 10);
        const DrawPoint pos = GetDrawPos() + DrawPoint(GetSize() - size) / 2;
        flat::drawBox(Rect(pos, size), flat::PANEL_DARK, flat::TEXT_HEAD);
        DrawRectangle(Rect(pos, Extent(size.x, 3)), flat::TEXT_HEAD);
    }

private:
    iwFlat& owner_;
};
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
    autoSize_ = contentSize;
    SetIwSize(contentSize);
}

iwFlat::iwFlat(const unsigned id, const FlatWidths& widths, const std::string& title)
    : iwFlat(id, widths, title, hasSavedPosition(id))
{}

iwFlat::iwFlat(const unsigned id, const FlatWidths& widths, const std::string& title, const bool hasSavedPos)
    : IngameWindow(id, IngameWindow::posLastOrCenter, Extent(isSavedNarrow(id) ? widths.narrow : widths.wide, 100),
                   title, nullptr),
      widths_(widths), settingsId_(id), isNarrow_(isSavedNarrow(id)), hasSavedPos_(hasSavedPos)
{
    LoadSizes();
    AddWidthToggle();
}

iwFlat::iwFlat(const unsigned id, const DrawPoint& pos, const FlatWidths& widths, const std::string& title,
               const unsigned settingsId)
    : IngameWindow(id, pos, Extent(isSavedNarrow(settingsId) ? widths.narrow : widths.wide, 200), title, nullptr),
      widths_(widths), settingsId_(settingsId), isNarrow_(isSavedNarrow(settingsId))
{
    LoadSizes();
    AddWidthToggle();
}

void iwFlat::AddWidthToggle()
{
    AddCtrl(std::make_unique<ctrlWidthToggle>(*this, DrawPoint(0, 1)));
}

void iwFlat::LoadSizes()
{
    if(const PersistentWindowSettings* settings = findSettings(settingsId_))
    {
        narrowSize_ = settings->narrowSize;
        wideSize_ = settings->wideSize;
    }
}

void iwFlat::SaveForm() const
{
    const auto it = SETTINGS.windows.persistentSettings.find(static_cast<GUI_ID>(settingsId_));
    if(it == SETTINGS.windows.persistentSettings.end())
        return;
    it->second.isNarrow = isNarrow_;
    it->second.narrowSize = narrowSize_;
    it->second.wideSize = wideSize_;
}

Extent iwFlat::CalcContentSize() const
{
    const Extent border = contentOffset + contentOffsetEnd;
    const unsigned available = getAvailableHeight();
    const unsigned maxHeight = available > border.y ? available - border.y : 0u;
    const unsigned screenWidth = VIDEODRIVER.GetRenderSize().x;
    const unsigned maxWidth = screenWidth > border.x ? screenWidth - border.x : 0u;
    // Vom Spieler gezogen, sonst von selbst
    const Extent chosen = dragSize_.value_or(isNarrow_ ? narrowSize_ : wideSize_);
    Extent size;
    if(isNarrow_)
        size = Extent(widths_->narrow, GetNarrowHeight().value_or(maxHeight));
    else
        size = Extent(widths_->wide, std::max(MIN_WIDE_HEIGHT, GetWideHeight()));
    if(chosen.x > 0)
    {
        const unsigned minWidth = isNarrow_ ? GetMinNarrowWidth() : GetMinWideWidth();
        const unsigned maxOfForm = isNarrow_ ? std::min(maxWidth, GetMinWideWidth() - 1u) : maxWidth;
        size.x = std::max(minWidth, std::min(chosen.x, maxOfForm));
    }
    if(chosen.y > 0)
        size.y = std::max(GetMinHeight(), chosen.y);
    size.y = std::min(maxHeight, size.y);
    return size;
}

Extent iwFlat::GetMinContentSize() const
{
    if(!widths_)
        return Extent(autoSize_.x, std::min(autoSize_.y, GetMinHeight()));
    return Extent(GetMinNarrowWidth(), GetMinHeight());
}

void iwFlat::SetAutoSize(const Extent& contentSize)
{
    autoSize_ = contentSize;
    SetIwSize(contentSize);
    Layout(contentSize);
}

void iwFlat::ResizeByUser(const Extent& contentSize)
{
    if(!widths_)
    {
        SetIwSize(contentSize);
        Layout(contentSize);
        return;
    }
    if(!dragSize_)
        wasNarrow_ = isNarrow_;
    dragSize_ = contentSize;
    // Sobald alle Spalten Platz haben, zeigt das Fenster sie
    isNarrow_ = contentSize.x < GetMinWideWidth();
    UpdateLayout();
}

void iwFlat::FinishResize()
{
    if(!dragSize_)
        return;
    // Was der Spieler nicht gezogen hat, bestimmt weiter das Fenster selbst. Beispiel: Er zieht nur die Breite, dann
    // bleibt die schmale Fassung so hoch wie der Bildschirm, auch wenn der einmal größer wird
    const bool hasChangedForm = isNarrow_ != wasNarrow_;
    const WindowEdges& edges = GetDraggedEdges();
    Extent& size = isNarrow_ ? narrowSize_ : wideSize_;
    if(edges.left || edges.right || hasChangedForm)
        size.x = dragSize_->x;
    if(edges.top || edges.bottom || hasChangedForm)
        size.y = dragSize_->y;
    dragSize_.reset();
    SaveForm();
}

void iwFlat::ResetSize()
{
    if(!widths_)
    {
        SetAutoSize(autoSize_);
        SetPos(GetPos());
        return;
    }
    const int right = GetPos().x + static_cast<int>(GetSize().x);
    const auto screenWidth = static_cast<int>(VIDEODRIVER.GetRenderSize().x);
    (isNarrow_ ? narrowSize_ : wideSize_) = Extent(0, 0);
    SaveForm();
    UpdateLayout();
    // Am rechten Rand bleibt es dort. SetPos holt es außerdem ganz auf den Bildschirm
    SetPos(DrawPoint(right >= screenWidth ? right - static_cast<int>(GetSize().x) : GetPos().x, GetPos().y));
}

void iwFlat::OnOpen()
{
    const std::vector<ctrlSearch*> searches = GetCtrls<ctrlSearch>();
    if(!searches.empty())
        searches.front()->SetFocus();
}

void iwFlat::SetActive(const bool activate)
{
    IngameWindow::SetActive(activate);
    if(activate)
        return;
    for(ctrlSearch* search : GetCtrls<ctrlSearch>())
        search->SetFocus(false);
}

void iwFlat::Msg_EditEnter(const unsigned ctrl_id)
{
    if(auto* search = GetCtrl<ctrlSearch>(ctrl_id))
        search->SetFocus(false);
}

void iwFlat::UpdateLayout()
{
    layoutHeight_ = getAvailableHeight();
    SetMinPosY(static_cast<int>(getTopBorder()));
    const Extent size = CalcContentSize();
    SetIwSize(size);
    auto* toggle = GetCtrl<ctrlWidthToggle>(ID_WIDTH_TOGGLE);
    toggle->SetPos(DrawPoint(static_cast<int>(GetSize().x - TITLE_CORNER - TOGGLE_SIZE.x), 1));
    toggle->SetTooltip(isNarrow_ ? _("Wide window with all columns") :
                                   _("Narrow window beside the map, as high as the screen"));
    Layout(size);
}

void iwFlat::StartLayout()
{
    UpdateLayout();
    if(settingsId_ != GetID())
        return;
    if(isNarrow_)
        needsSlot_ = true;
    else if(!hasSavedPos_)
        MoveToCenter();
}

void iwFlat::SetNarrow(const bool isNarrow)
{
    if(!widths_ || isNarrow == isNarrow_)
        return;
    const auto screenWidth = static_cast<int>(VIDEODRIVER.GetRenderSize().x);
    const bool isRight = GetPos().x + static_cast<int>(GetSize().x) / 2 > screenWidth / 2;
    const int right = GetPos().x + static_cast<int>(GetSize().x);
    isNarrow_ = isNarrow;
    SaveForm();
    UpdateLayout();
    if(settingsId_ != GetID())
        return; // Fenster eines Gebäudes bleiben, wo sie sind
    if(isNarrow)
        MoveToFreeSlot(isRight);
    else if(isRight)
        SetPos(DrawPoint(right - static_cast<int>(GetSize().x), GetPos().y));
}

std::vector<Rect> iwFlat::GetTakenSlots() const
{
    std::vector<Rect> taken;
    for(const GUI_ID id : NARROW_WINDOWS)
    {
        const auto* wnd = dynamic_cast<const iwFlat*>(WINDOWMANAGER.FindNonModalWindow(id));
        if(wnd && wnd != this && wnd->IsNarrow() && !wnd->IsMinimized() && !wnd->needsSlot_)
            taken.push_back(wnd->GetDrawRect());
    }
    return taken;
}

void iwFlat::MoveToFreeSlot(const bool preferRight)
{
    const auto screenWidth = static_cast<int>(VIDEODRIVER.GetRenderSize().x);
    const auto width = static_cast<int>(GetSize().x);
    const std::vector<Rect> taken = GetTakenSlots();
    // Vom Rand aus so weit wie nötig zur Mitte
    const auto findSlot = [&](const bool fromRight) -> std::optional<int> {
        int x = fromRight ? screenWidth - width : 0;
        while(x >= 0 && x + width <= screenWidth)
        {
            const auto it =
              helpers::find_if(taken, [&](const Rect& rect) { return rect.left < x + width && rect.right > x; });
            if(it == taken.end())
                return x;
            x = fromRight ? it->left - width : it->right;
        }
        return std::nullopt;
    };
    std::optional<int> x = findSlot(preferRight);
    if(!x)
        x = findSlot(!preferRight);
    SetPos(DrawPoint(x.value_or(preferRight ? screenWidth - width : 0), 0));
}

void iwFlat::Place(const unsigned id, const DrawPoint& pos, const Extent& size)
{
    auto* ctrl = GetCtrl<Window>(id);
    ctrl->SetPos(DrawPoint(contentOffset) + pos);
    ctrl->Resize(size);
    ctrl->SetVisible(true);
}

void iwFlat::Hide(const unsigned id)
{
    GetCtrl<Window>(id)->SetVisible(false);
}

void iwFlat::PlaceRow(const unsigned firstId, const unsigned numButtons, const DrawPoint& pos, const unsigned width,
                      const unsigned height, const glFont* font)
{
    constexpr unsigned gap = 2;
    int x = pos.x;
    for(unsigned i = 0; i < numButtons; ++i)
    {
        // Der Rest der Division verteilt sich, damit die Reihe genau so breit ist wie die Liste darunter
        const int end = pos.x + static_cast<int>((width + gap) * (i + 1u) / numButtons);
        Place(firstId + i, DrawPoint(x, pos.y), Extent(static_cast<unsigned>(end - x) - gap, height));
        GetCtrl<ctrlFlatButton>(firstId + i)->SetFont(font ? font : NormalFont);
        x = end;
    }
}

unsigned iwFlat::PlaceCategories(const unsigned firstId, const unsigned numButtons, const DrawPoint& pos,
                                 const unsigned width, const std::vector<std::string>& tooltips)
{
    if(isNarrow_)
    {
        PlaceRow(firstId, numButtons, pos, width, BUTTON_HEIGHT);
        for(unsigned i = 0; i < numButtons && i < tooltips.size(); ++i)
            GetCtrl<ctrlFlatButton>(firstId + i)->SetTooltip(tooltips[i]);
        return BUTTON_HEIGHT;
    }
    for(unsigned i = 0; i < numButtons; ++i)
    {
        Place(firstId + i, pos + DrawPoint(0, static_cast<int>(i * (BUTTON_HEIGHT + 2u))),
              Extent(width, BUTTON_HEIGHT));
        GetCtrl<ctrlFlatButton>(firstId + i)->SetPicture(nullptr);
        GetCtrl<ctrlFlatButton>(firstId + i)->SetTooltip("");
    }
    return numButtons * (BUTTON_HEIGHT + 2u) - 2u;
}

void iwFlat::DrawCategoryPicture(const civ::WareGuide& guide, const civ::WareCategory category, const Rect& area)
{
    GoodType good = GoodType::Nothing;
    switch(category)
    {
        case civ::WareCategory::BuildingMaterial: good = GoodType::Boards; break;
        case civ::WareCategory::Food: good = GoodType::Bread; break;
        case civ::WareCategory::RawMaterial: good = GoodType::Gold; break;
        case civ::WareCategory::Processed: good = GoodType::Iron; break;
        case civ::WareCategory::Tool: good = GoodType::Hammer; break;
        case civ::WareCategory::Military: good = GoodType::Sword; break;
        default:
        {
            // Die erste Ware, die dazugehört
            const auto it = helpers::find_if(guide.GetWares(),
                                             [&](const GoodType cur) { return guide.GetCategory(cur) == category; });
            if(it != guide.GetWares().end())
                good = *it;
        }
    }
    flat::drawWare(good, area);
}

void iwFlat::HoverWhileInactive()
{
    if(IsActive())
    {
        lastHoverPos_.reset();
        return;
    }
    Position pos = VIDEODRIVER.GetMousePos();
    // Ein anderes Fenster liegt darüber, oder die Karte wird gerade gezogen: Der Mauszeiger gilt als woanders
    if(VIDEODRIVER.IsLeftDown() || WINDOWMANAGER.FindWindowAtPos(pos) != this)
        pos = Position(-1, -1);
    if(lastHoverPos_ == pos)
        return;
    lastHoverPos_ = pos;
    const MouseCoords mc(pos);
    for(Window* ctrl : GetCtrls<Window>())
    {
        if(ctrl->IsVisible())
            ctrl->Msg_MouseMove(mc);
    }
}

void iwFlat::Msg_PaintBefore()
{
    IngameWindow::Msg_PaintBefore();
    // Der Bildschirm hat eine andere Größe, oder die Warenleiste ist ein- oder ausgeblendet
    if(widths_ && layoutHeight_ != getAvailableHeight())
        UpdateLayout();
    if(needsSlot_)
    {
        needsSlot_ = false;
        const Rect rect = GetDrawRect();
        // Wo es zuletzt stand, steht inzwischen vielleicht ein anderes schmales Fenster
        const bool isTaken = helpers::contains_if(
          GetTakenSlots(), [&](const Rect& other) { return other.left < rect.right && other.right > rect.left; });
        const auto screenWidth = static_cast<int>(VIDEODRIVER.GetRenderSize().x);
        if(!hasSavedPos_ || isTaken)
            MoveToFreeSlot(hasSavedPos_ && (rect.left + rect.right) / 2 > screenWidth / 2);
    }
    HoverWhileInactive();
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
    playerViewer_ = &gwv;
    ctrlComboBox* players =
      AddComboBox(id, DrawPoint(contentOffset) + pos, Extent(width, 20), TextureColor::Grey, SmallFont, 100);
    players->SetVisible(gwv.CanChooseShownPlayer());
    lastShownPlayer_ = gwv.GetShownPlayerId();
    const GameWorldBase& world = gwv.GetWorld();
    for(unsigned i = 0; i < world.GetNumPlayers(); ++i)
    {
        const GamePlayer& player = world.GetPlayer(i);
        if(!player.isUsed())
            continue;
        players->AddItem(player.isHuman() ? player.name : player.name + " (" + _("AI") + ")");
        selectablePlayers_.push_back(i);
    }
    SelectShownPlayer();
}

void iwFlat::SelectShownPlayer()
{
    const auto it = helpers::find(selectablePlayers_, lastShownPlayer_);
    if(it != selectablePlayers_.end())
        GetCtrl<ctrlComboBox>(*playerSelectorId_)
          ->SetSelection(static_cast<unsigned>(std::distance(selectablePlayers_.begin(), it)));
}

bool iwFlat::HasPlayerSelector() const
{
    return playerSelectorId_ && GetCtrl<ctrlComboBox>(*playerSelectorId_)->IsVisible();
}

void iwFlat::PlacePlayerSelector(const DrawPoint& pos, const unsigned width)
{
    // Ob er zu sehen ist, entscheidet UpdatePlayerSelector
    auto* players = GetCtrl<ctrlComboBox>(*playerSelectorId_);
    players->SetPos(DrawPoint(contentOffset) + pos);
    players->Resize(Extent(width, 20));
}

void iwFlat::UpdatePlayerSelector(const GameWorldViewer& gwv)
{
    if(!playerSelectorId_)
        return;
    const bool showPlayers = gwv.CanChooseShownPlayer();
    auto* players = GetCtrl<ctrlComboBox>(*playerSelectorId_);
    if(players->IsVisible() != showPlayers)
    {
        players->SetVisible(showPlayers);
        // Sie bekommt eine eigene Zeile
        if(widths_)
            UpdateLayout();
    }
    if(lastShownPlayer_ != gwv.GetShownPlayerId())
    {
        lastShownPlayer_ = gwv.GetShownPlayerId();
        SelectShownPlayer();
        OnShownPlayerChanged();
    }
}

void iwFlat::Msg_ComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    if(playerSelectorId_ == ctrl_id && selection < selectablePlayers_.size())
        playerViewer_->SetShownPlayer(selectablePlayers_[selection]);
}

void iwFlat::DrawHeading(const Rect& area, const std::string& title, const std::string& number)
{
    DrawRectangle(area, flat::HEADING);
    const Rect textArea(area.getOrigin() + DrawPoint(6, 0), Extent(area.getSize().x - 12u, area.getSize().y));
    flat::drawText(textArea, title, flat::TEXT_HEAD);
    flat::drawText(textArea, number, flat::TEXT_DIM, SmallFont, FontStyle::AlignH::RIGHT);
}

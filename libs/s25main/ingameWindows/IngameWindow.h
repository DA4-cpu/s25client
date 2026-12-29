// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "SnapOffset.h"
#include "Window.h"
#include "helpers/EnumArray.h"
#include "gameData/const_gui_ids.h"
#include <array>
#include <vector>

class glArchivItem_Bitmap;
struct MouseCoords;
struct PersistentWindowSettings;
template<typename T>
struct Point;

enum CloseBehavior
{
    /// Closeable via right-click, button, keyboard (ESC, ALT+W)
    Regular,
    /// Close behavior is managed by window, e.g. explicit button
    Custom,
    /// Same as Regular, but doesn't (auto-)close on right-click
    NoRightClick,
};

enum class IwButton
{
    Close,
    Title, /// Pseudo-button to respond to double-clicks on the title bar
    PinOrMinimize
};
constexpr auto maxEnumValue(IwButton)
{
    return IwButton::PinOrMinimize;
}

/// Ränder eines Fensters, die der Spieler gerade zieht oder über denen der Mauszeiger steht. Zwei auf einmal: eine Ecke
struct WindowEdges
{
    bool left = false, right = false, top = false, bottom = false;
    bool Any() const { return left || right || top || bottom; }
};

class IngameWindow : public Window
{
public:
    /// Special position that gets translated to the last know position or screen center when passed to the ctor
    static const DrawPoint posLastOrCenter;
    /// Special position that gets translated to the screen center when passed to the ctor
    static const DrawPoint posCenter;
    /// Special position that gets translated to the mouse position when passed to the ctor
    static const DrawPoint posAtMouse;

    static const Extent borderSize;

    IngameWindow(unsigned id, const DrawPoint& pos, const Extent& size, std::string title,
                 glArchivItem_Bitmap* background, bool modal = false,
                 CloseBehavior closeBehavior = CloseBehavior::Regular, Window* parent = nullptr);

    /// Set background image
    void SetBackground(glArchivItem_Bitmap* background) { this->background = background; }
    /// Get background image
    glArchivItem_Bitmap* GetBackground() const { return background; }

    /// Set window title
    void SetTitle(const std::string& title) { this->title_ = title; }
    /// Get window title
    const std::string& GetTitle() const { return title_; }

    void Resize(const Extent& newSize) override;
    /// Set the size of the (expanded) content area
    void SetIwSize(const Extent& newSize);
    /// Get the size of the (expanded) content area
    Extent GetIwSize() const;
    /// Get the full size of the window, even when minimized
    Extent GetFullSize() const;
    /// Kleinste Größe, bei der sich der Rahmen noch zeichnen lässt: die Ecken der Titelleiste und der unteren Leiste
    Extent GetMinSize() const;
    /// Get the current lower right corner of the content area
    DrawPoint GetRightBottomBoundary();

    /// Set the position for the window after adjusting newPos so the window is in the visible area
    void SetPos(DrawPoint newPos, bool saveRestorePos = true);

    /// Höher als bis hierher lässt sich das Fenster nicht schieben, z. B. um die Warenleiste frei zu lassen. Ist das
    /// Fenster zu hoch, um darunter zu passen, ragt es nach oben darüber
    void SetMinPosY(int minPosY) { minPosY_ = minPosY; }

    /// Queue the window for closing, will be done in next draw cycle
    virtual void Close();
    /// Return if the window will be closes
    bool ShouldBeClosed() const { return closeme; }

    /// Minimize window (only title bar and bottom border remains)
    void SetMinimized(bool minimized = true);
    /// Return whether the window is minimized
    bool IsMinimized() const { return isMinimized_; }

    void SetPinned(bool pinned = true);
    bool IsPinned() const { return isPinned_; }

    CloseBehavior getCloseBehavior() const { return closeBehavior_; }

    /// Der Spieler kann die Größe ändern, indem er einen Rand oder eine Ecke zieht (Nutzer 2026-12-27: „Wie bei
    /// Windows“)
    virtual bool IsResizable() const { return false; }
    /// Rand oder Ecke unter diesem Punkt des Bildschirms, an dem sich die Größe ändern lässt
    WindowEdges GetEdgesAt(const Position& pos) const;
    /// Die Ränder, die der Spieler gerade zieht
    const WindowEdges& GetDraggedEdges() const { return draggedEdges_; }

    /// Der Spieler hat das Fenster gerade geöffnet. Nicht für Fenster, die beim Start einer Partie wieder erscheinen
    virtual void OnOpen() {}

    /// Modal windows cannot be minimized, are always active and stay on top of non-modal ones
    bool IsModal() const { return isModal_; }

    GUI_ID GetGUIID() const { return static_cast<GUI_ID>(Window::GetID()); }

    bool Msg_LeftDown(const MouseCoords&) override;
    bool Msg_LeftUp(const MouseCoords&) override;
    bool Msg_MiddleDown(const MouseCoords&) override;
    bool Msg_MiddleUp(const MouseCoords&) override;
    bool Msg_MouseMove(const MouseCoords&) override;

protected:
    void Draw_() final;
    /// Called when not minimized before drawing the frame
    virtual void DrawBackground();
    /// Called when not minimized after the frame and background have been drawn
    virtual void DrawContent() {}

    /// Move window to center of screen
    void MoveToCenter();
    /// Move window next to current cursor position
    void MoveNextToMouse();

    /// Kleinste Größe des Inhalts, die der Spieler einstellen kann
    virtual Extent GetMinContentSize() const { return Extent(1, 1); }
    /// Der Spieler zieht den Inhalt auf diese Größe. Das Fenster ordnet seine Steuerelemente neu an
    virtual void ResizeByUser(const Extent& contentSize) { SetIwSize(contentSize); }
    /// Der Spieler hat den Rand losgelassen
    virtual void FinishResize() {}
    /// Doppelklick auf einen Rand: wieder die Größe, die das Fenster von selbst hätte
    virtual void ResetSize() {}

    /// Return if events (mouse move...) should be passed to controls of the window
    bool IsMessageRelayAllowed() const override;

    void SaveOpenStatus(bool isOpen) const;

    void StartDragging(const Position& pos);

    // Return true if dragging stopped
    bool StopDragging();

    unsigned short iwHeight;
    std::string title_;
    glArchivItem_Bitmap* background;
    DrawPoint lastMousePos;

    /// Offset from left and top to actual content
    Extent contentOffset;
    /// Offset from content to right and bottom boundary
    Extent contentOffsetEnd;
    CloseBehavior closeBehavior_;

private:
    /// Get bounds of given button
    Rect GetButtonBounds(IwButton btn) const;
    /// Der Mauszeiger steht jetzt hier, während der Spieler einen Rand zieht
    void DragEdges(const Position& pos);
    void StopDraggingEdges();

    int minPosY_ = 0;
    bool isModal_;
    bool closeme;
    bool isPinned_;
    bool isMinimized_;
    bool isMoving;
    SnapOffset snapOffset_;
    WindowEdges draggedEdges_;
    /// Fenster und Mauszeiger, als der Spieler anfing, den Rand zu ziehen
    Rect dragStartRect_;
    Position dragStartPos_;
    helpers::EnumArray<ButtonState, IwButton> buttonStates_;
    PersistentWindowSettings* windowSettings_;
    DrawPoint restorePos_;
};

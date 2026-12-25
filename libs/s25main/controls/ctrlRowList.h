// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "controls/ctrlBaseTooltip.h"
#include <optional>
#include <string>

/// Wer eine ctrlRowList benutzt, zeichnet ihre Zeilen selbst und bekommt die Klicks darauf. So kann jede Zeile Symbole,
/// Balken und kleine Knöpfe haben, ohne dass es dafür Steuerelemente je Zeile gibt
class RowListOwner
{
public:
    virtual ~RowListOwner() = default;
    /// Zeichnet die Zeile in die Fläche. mousePos: Mauszeiger in der Zeile (relativ zu ihr), nichts: woanders
    virtual void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) = 0;
    /// Linke Maustaste gedrückt (isDrag = false) oder mit gedrückter Taste bewegt (isDrag = true, immer die Zeile, in
    /// der sie gedrückt wurde)
    virtual void ClickRow(unsigned /*listId*/, unsigned /*row*/, const DrawPoint& /*pos*/, bool /*isDrag*/) {}
    virtual std::string GetRowTooltip(unsigned /*listId*/, unsigned /*row*/, const DrawPoint& /*pos*/) { return ""; }
};

/// Liste gleich hoher Zeilen mit Bildlaufleiste und Mausrad
class ctrlRowList : public Window, public ctrlBaseTooltip
{
public:
    /// Breite der Bildlaufleiste. Eine Zeile ist um 2 Pixel mehr schmaler als die Liste
    static constexpr unsigned SCROLL_WIDTH = 10;

    /// owner muss so lange leben wie die Liste
    ctrlRowList(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, unsigned rowHeight,
                RowListOwner& owner);

    void SetNumRows(unsigned numRows);
    unsigned GetNumRows() const { return numRows_; }
    unsigned GetNumVisibleRows() const { return GetSize().y / rowHeight_; }
    /// Erste sichtbare Zeile
    unsigned GetFirstRow() const { return first_; }
    void SetFirstRow(unsigned row);
    /// Blättert so weit, dass die Zeile zu sehen ist
    void ShowRow(unsigned row);
    unsigned GetRowHeight() const { return rowHeight_; }
    void SetRowHeight(unsigned rowHeight);
    /// Breite einer Zeile (ohne Bildlaufleiste)
    unsigned GetRowWidth() const;

    void Resize(const Extent& newSize) override;
    bool Msg_LeftDown(const MouseCoords& mc) override;
    bool Msg_LeftUp(const MouseCoords& mc) override;
    bool Msg_MouseMove(const MouseCoords& mc) override;
    bool Msg_WheelUp(const MouseCoords& mc) override;
    bool Msg_WheelDown(const MouseCoords& mc) override;

protected:
    void Draw_() override;

private:
    unsigned GetMaxFirstRow() const;
    /// Zeile unter diesem Punkt des Bildschirms
    std::optional<unsigned> GetRowAt(const Position& pos) const;
    DrawPoint GetPosInRow(const Position& pos, unsigned row) const;
    /// Bildlaufleiste und ihr Schieber
    Rect GetScrollRect() const;
    Rect GetThumbRect() const;
    void ScrollBy(int rows);

    unsigned rowHeight_;
    RowListOwner& owner_;
    unsigned numRows_ = 0, first_ = 0;
    /// Zeile, in der die Maustaste gedrückt wurde
    std::optional<unsigned> pressedRow_;
    /// Der Schieber wird gezogen: Abstand des Mauszeigers von seinem oberen Rand
    std::optional<int> thumbOffset_;
    /// Mauszeiger bei der letzten Bewegung
    std::optional<Position> mousePos_;
};

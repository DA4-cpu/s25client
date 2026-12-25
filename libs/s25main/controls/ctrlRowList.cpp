// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlRowList.h"
#include "CollisionDetection.h"
#include "controls/flatStyle.h"
#include "driver/MouseCoords.h"
#include <algorithm>

namespace {
constexpr unsigned MIN_THUMB_HEIGHT = 20;
constexpr int ROWS_PER_WHEEL = 3;
} // namespace

ctrlRowList::ctrlRowList(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                         const unsigned rowHeight, RowListOwner& owner)
    : Window(parent, id, pos, size), rowHeight_(std::max(1u, rowHeight)), owner_(owner)
{}

void ctrlRowList::SetNumRows(const unsigned numRows)
{
    numRows_ = numRows;
    first_ = std::min(first_, GetMaxFirstRow());
}

unsigned ctrlRowList::GetMaxFirstRow() const
{
    const unsigned numVisible = GetNumVisibleRows();
    return numRows_ > numVisible ? numRows_ - numVisible : 0u;
}

void ctrlRowList::SetFirstRow(const unsigned row)
{
    first_ = std::min(row, GetMaxFirstRow());
}

void ctrlRowList::SetRowHeight(const unsigned rowHeight)
{
    rowHeight_ = std::max(1u, rowHeight);
    first_ = std::min(first_, GetMaxFirstRow());
}

void ctrlRowList::ShowRow(const unsigned row)
{
    if(row < first_)
        SetFirstRow(row);
    else if(GetNumVisibleRows() > 0 && row >= first_ + GetNumVisibleRows())
        SetFirstRow(row + 1u - GetNumVisibleRows());
}

unsigned ctrlRowList::GetRowWidth() const
{
    return GetSize().x > SCROLL_WIDTH + 2u ? GetSize().x - SCROLL_WIDTH - 2u : 0u;
}

void ctrlRowList::Resize(const Extent& newSize)
{
    Window::Resize(newSize);
    first_ = std::min(first_, GetMaxFirstRow());
}

std::optional<unsigned> ctrlRowList::GetRowAt(const Position& pos) const
{
    const Extent size(GetRowWidth(), GetNumVisibleRows() * rowHeight_);
    if(!IsPointInRect(pos, Rect(GetDrawPos(), size)))
        return std::nullopt;
    const unsigned row = first_ + static_cast<unsigned>(pos.y - GetDrawPos().y) / rowHeight_;
    return row < numRows_ ? std::optional<unsigned>(row) : std::nullopt;
}

DrawPoint ctrlRowList::GetPosInRow(const Position& pos, const unsigned row) const
{
    return pos - GetDrawPos()
           - DrawPoint(0, (static_cast<int>(row) - static_cast<int>(first_)) * static_cast<int>(rowHeight_));
}

Rect ctrlRowList::GetScrollRect() const
{
    return Rect(GetDrawPos() + DrawPoint(static_cast<int>(GetSize().x - SCROLL_WIDTH), 0),
                Extent(SCROLL_WIDTH, GetSize().y));
}

Rect ctrlRowList::GetThumbRect() const
{
    const Rect scroll = GetScrollRect();
    const unsigned height = scroll.getSize().y;
    if(numRows_ == 0 || GetMaxFirstRow() == 0)
        return scroll;
    const unsigned thumbHeight = std::min(height, std::max(MIN_THUMB_HEIGHT, height * GetNumVisibleRows() / numRows_));
    const unsigned offset = (height - thumbHeight) * first_ / GetMaxFirstRow();
    return Rect(scroll.getOrigin() + DrawPoint(0, static_cast<int>(offset)), Extent(SCROLL_WIDTH, thumbHeight));
}

void ctrlRowList::ScrollBy(const int rows)
{
    SetFirstRow(static_cast<unsigned>(std::max(0, static_cast<int>(first_) + rows)));
}

bool ctrlRowList::Msg_LeftDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    if(IsPointInRect(mc.pos, GetScrollRect()))
    {
        const Rect thumb = GetThumbRect();
        // Neben dem Schieber: Er springt mit der Mitte unter den Mauszeiger
        thumbOffset_ = IsPointInRect(mc.pos, thumb) ? mc.pos.y - thumb.top : static_cast<int>(thumb.getSize().y) / 2;
        Msg_MouseMove(mc);
        return true;
    }
    pressedRow_ = GetRowAt(mc.pos);
    if(pressedRow_)
        owner_.ClickRow(GetID(), *pressedRow_, GetPosInRow(mc.pos, *pressedRow_), false);
    return true;
}

bool ctrlRowList::Msg_LeftUp(const MouseCoords&)
{
    const bool wasPressed = pressedRow_ || thumbOffset_;
    pressedRow_.reset();
    thumbOffset_.reset();
    return wasPressed;
}

bool ctrlRowList::Msg_MouseMove(const MouseCoords& mc)
{
    mousePos_ = mc.pos;
    if(!mc.ldown && !thumbOffset_)
        pressedRow_.reset();
    if(thumbOffset_)
    {
        const Rect scroll = GetScrollRect();
        const int range = static_cast<int>(scroll.getSize().y - GetThumbRect().getSize().y);
        if(range > 0)
        {
            const int offset = std::clamp(mc.pos.y - *thumbOffset_ - scroll.top, 0, range);
            SetFirstRow((static_cast<unsigned>(offset) * GetMaxFirstRow() + static_cast<unsigned>(range) / 2u)
                        / static_cast<unsigned>(range));
        }
        return true;
    }
    if(pressedRow_ && *pressedRow_ < numRows_)
    {
        owner_.ClickRow(GetID(), *pressedRow_, GetPosInRow(mc.pos, *pressedRow_), true);
        return true;
    }
    const auto row = GetRowAt(mc.pos);
    const std::string tooltip = row ? owner_.GetRowTooltip(GetID(), *row, GetPosInRow(mc.pos, *row)) : "";
    if(tooltip.empty())
        HideTooltip();
    else
        ShowTooltip(tooltip);
    return row.has_value();
}

bool ctrlRowList::Msg_WheelUp(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    ScrollBy(-ROWS_PER_WHEEL);
    return true;
}

bool ctrlRowList::Msg_WheelDown(const MouseCoords& mc)
{
    if(!IsPointInRect(mc.pos, GetDrawRect()))
        return false;
    ScrollBy(ROWS_PER_WHEEL);
    return true;
}

void ctrlRowList::Draw_()
{
    DrawRectangle(GetDrawRect(), flat::PANEL_DARK);
    const Extent rowSize(GetRowWidth(), rowHeight_);
    std::optional<unsigned> hovered;
    if(mousePos_)
        hovered = GetRowAt(*mousePos_);
    const unsigned end = std::min(numRows_, first_ + GetNumVisibleRows());
    for(unsigned row = first_; row < end; ++row)
    {
        const Rect area(GetDrawPos() + DrawPoint(0, static_cast<int>((row - first_) * rowHeight_)), rowSize);
        owner_.DrawRow(GetID(), row, area,
                       hovered == row ? std::optional<DrawPoint>(GetPosInRow(*mousePos_, row)) : std::nullopt);
    }
    if(GetMaxFirstRow() > 0)
    {
        DrawRectangle(GetScrollRect(), flat::BAR_BACK);
        flat::drawBox(GetThumbRect(), thumbOffset_ ? flat::SELECTED : flat::HEADING);
    }
}

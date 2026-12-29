// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlSearch.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "controls/flatStyle.h"
#include "driver/MouseCoords.h"
#include "s25util/colors.h"
#include <mygettext/mygettext.h>

namespace {
constexpr unsigned MAX_LENGTH = 30;
constexpr unsigned CLEAR_WIDTH = 18;
} // namespace

ctrlSearch::ctrlSearch(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size)
    : ctrlEdit(parent, id, pos, size, TextureColor::Invisible, NormalFont, MAX_LENGTH, false, false, true)
{}

Rect ctrlSearch::GetClearRect() const
{
    return Rect(GetDrawPos() + DrawPoint(static_cast<int>(GetSize().x - CLEAR_WIDTH), 0),
                Extent(CLEAR_WIDTH, GetSize().y));
}

bool ctrlSearch::Msg_LeftDown(const MouseCoords& mc)
{
    if(!GetText().empty() && IsPointInRect(mc.pos, GetClearRect()))
        SetText("");
    return ctrlEdit::Msg_LeftDown(mc);
}

void ctrlSearch::Draw_()
{
    flat::drawBox(GetDrawRect(), flat::PANEL_DARK, HasFocus() ? flat::TEXT_HEAD : flat::LINE);
    ctrlEdit::Draw_();
    if(!GetText().empty())
        flat::drawText(GetClearRect(), "x", flat::TEXT_DIM, NormalFont, FontStyle::AlignH::CENTER);
    else
    {
        // Auch mit Fokus: Ein Fenster öffnet sich mit dem Fokus auf dem Suchfeld, und der Hinweis soll zu sehen sein
        flat::drawText(Rect(GetDrawPos() + DrawPoint(6, 0), Extent(GetSize().x - 12u, GetSize().y)), _("Search..."),
                       flat::TEXT_DIM);
    }
}

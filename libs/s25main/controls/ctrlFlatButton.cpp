// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlFlatButton.h"
#include "Loader.h"
#include "controls/flatStyle.h"
#include <algorithm>
#include <utility>

ctrlFlatButton::ctrlFlatButton(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                               std::string text, const std::string& tooltip, const glFont* font)
    : ctrlButton(parent, id, pos, size, TextureColor::Invisible, tooltip), text_(std::move(text)), font_(font)
{}

void ctrlFlatButton::Draw_()
{
    const bool isPressed = state == ButtonState::Pressed;
    const bool isHovered = state == ButtonState::Hover;
    flat::drawBox(GetDrawRect(), isChecked || isPressed ? flat::SELECTED : (isHovered ? flat::HOVER : flat::HEADING),
                  isChecked ? flat::TEXT_HEAD : flat::LINE);
    DrawContent();
}

void ctrlFlatButton::DrawContent() const
{
    const unsigned color = isEnabled ? flat::TEXT : flat::TEXT_DIM;
    const int padding = icon_ || !number_.empty() ? 5 : 2;
    const Rect area(GetDrawPos() + DrawPoint(padding, 0),
                    Extent(std::max(0, static_cast<int>(GetSize().x) - 2 * padding), GetSize().y));
    if(icon_)
    {
        constexpr unsigned iconWidth = 40;
        flat::drawTexture(icon_, Rect(area.getOrigin() + DrawPoint(0, 2), Extent(iconWidth, area.getSize().y - 4u)),
                          !isEnabled);
        flat::drawText(Rect(area.getOrigin() + DrawPoint(iconWidth + 8, 0),
                            Extent(area.getSize().x - iconWidth - 8u, area.getSize().y)),
                       text_, color, font_);
        return;
    }
    if(number_.empty())
    {
        flat::drawText(area, text_, color, font_, FontStyle::AlignH::CENTER);
        return;
    }
    const unsigned numberWidth = number_ == " " ? 0u : 28u;
    flat::drawText(Rect(area.getOrigin(), Extent(area.getSize().x - numberWidth, area.getSize().y)), text_, color,
                   font_);
    flat::drawText(area, number_, flat::TEXT_DIM, SmallFont, FontStyle::AlignH::RIGHT);
}

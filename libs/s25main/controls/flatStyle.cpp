// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/flatStyle.h"
#include "Loader.h"
#include "Window.h"
#include "civ/WareGuide.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cstdlib>

namespace flat {

Rect getColumn(const Rect& row, const Column& column, const int padding)
{
    return Rect(row.getOrigin() + DrawPoint(column.x, padding),
                Extent(column.width, row.getSize().y - 2u * static_cast<unsigned>(padding)));
}

bool isInColumn(const DrawPoint& pos, const Column& column)
{
    return pos.x >= column.x && pos.x < column.x + static_cast<int>(column.width);
}

unsigned getNeedColor(const unsigned scarcity)
{
    switch(civ::getNeedLevel(scarcity))
    {
        case civ::NeedLevel::High: return BAD;
        case civ::NeedLevel::Balanced: return WARN;
        case civ::NeedLevel::Low: return GOOD;
    }
    return TEXT_DIM;
}

void drawBox(const Rect& area, const unsigned color, const unsigned borderColor)
{
    const Extent size = area.getSize();
    if(size.x < 2 || size.y < 2)
        return;
    Window::DrawRectangle(area, borderColor);
    Window::DrawRectangle(Rect(area.getOrigin() + DrawPoint(1, 1), size - Extent(2, 2)), color);
}

void drawTexture(ITexture* texture, const Rect& area, const bool dim)
{
    if(!texture)
        return;
    const Extent texSize = texture->GetSize();
    const Extent areaSize = area.getSize();
    if(texSize.x == 0 || texSize.y == 0 || areaSize.x == 0 || areaSize.y == 0)
        return;
    // Verkleinern, bis es hineinpasst, nie vergrößern
    Extent size = texSize;
    if(size.x > areaSize.x)
        size = Extent(areaSize.x, std::max(1u, size.y * areaSize.x / size.x));
    if(size.y > areaSize.y)
        size = Extent(std::max(1u, size.x * areaSize.y / size.y), areaSize.y);
    const DrawPoint pos = area.getOrigin() + DrawPoint(areaSize - size) / 2;
    // Draw() verschiebt um den Ursprung des Bildes
    texture->Draw(Rect(pos + texture->GetOrigin(), size), Rect(DrawPoint(0, 0), texSize),
                  dim ? 0xFF606060 : 0xFFFFFFFF);
}

void drawWare(const GoodType good, const Rect& area, const bool dim)
{
    if(good != GoodType::Nothing && LOADER.HasMapGraphics())
        drawTexture(LOADER.GetWareTex(good), area, dim);
}

void drawJob(const Job job, const Rect& area, const bool dim)
{
    if(LOADER.HasMapGraphics())
        drawTexture(LOADER.GetJobTex(job), area, dim);
}

void drawMapImage(const unsigned nr, const Rect& area)
{
    if(LOADER.HasMapGraphics())
        drawTexture(LOADER.GetMapTexture(nr), area);
}

void drawBuilding(const Nation nation, const BuildingType bld, const Rect& area, const bool dim)
{
    if(!LOADER.HasMapGraphics())
        return;
    // Fehlt das kleine Bild, das von der Karte, verkleinert
    ITexture* texture = LOADER.GetNationIcon(nation, bld);
    if(!texture)
        texture = &LOADER.getBuildingSprites(nation, bld).building;
    drawTexture(texture, area, dim);
}

void drawText(const Rect& area, const std::string& text, const unsigned color, const glFont* font,
              const FontStyle::AlignH align)
{
    if(!font)
        font = NormalFont;
    const Extent size = area.getSize();
    if(size.x == 0 || text.empty())
        return;
    DrawPoint pos = area.getOrigin() + DrawPoint(0, static_cast<int>(size.y) / 2);
    if(align == FontStyle::AlignH::RIGHT)
        pos.x += static_cast<int>(size.x);
    else if(align == FontStyle::AlignH::CENTER)
        pos.x += static_cast<int>(size.x) / 2;
    font->Draw(pos, text, FontStyle(align) | FontStyle::VCENTER, color, static_cast<unsigned short>(size.x));
}

/// Zwei Drittel der Helligkeit, damit weiße Schrift darauf lesbar ist
static unsigned darken(const unsigned color)
{
    const auto part = [color](const unsigned shift) { return ((color >> shift) & 0xFFu) * 2u / 3u << shift; };
    return (color & 0xFF000000) | part(16) | part(8) | part(0);
}

void drawBar(const Rect& area, const unsigned part, const unsigned whole, const unsigned color, const std::string& text,
             const glFont* font)
{
    drawBox(area, BAR_BACK);
    const Extent size = area.getSize();
    if(size.x < 3 || size.y < 3)
        return;
    const unsigned width = whole == 0 ? 0u : (size.x - 2u) * std::min(part, whole) / whole;
    if(width > 0)
        Window::DrawRectangle(Rect(area.getOrigin() + DrawPoint(1, 1), Extent(width, size.y - 2u)), darken(color));
    drawText(area, text, TEXT, font, FontStyle::AlignH::CENTER);
}

void drawButton(const Rect& area, const std::string& text, const bool isHovered, const unsigned textColor)
{
    drawBox(area, isHovered ? SELECTED : HEADING);
    drawText(area, text, textColor, NormalFont, FontStyle::AlignH::CENTER);
}

void drawArrow(const Rect& area, const unsigned color)
{
    // Aus senkrechten Strichen, die nach rechts kürzer werden
    const Extent size = area.getSize();
    const int half = static_cast<int>(std::min(size.y, size.x)) / 2;
    const DrawPoint center = area.getOrigin() + DrawPoint(size) / 2;
    for(int i = 0; i < half; ++i)
    {
        const int height = half - i;
        Window::DrawRectangle(Rect(center.x - half / 2 + i, center.y - height, 1u, static_cast<unsigned>(2 * height)),
                              color);
    }
}

void drawTriangle(const DrawPoint& center, const bool down, const unsigned color)
{
    for(int i = 0; i < 4; ++i)
    {
        Window::DrawRectangle(
          Rect(center + DrawPoint(-4 + i, down ? -2 + i : 1 - i), Extent(static_cast<unsigned>(8 - 2 * i), 1)), color);
    }
}

void drawPause(const Rect& area, const unsigned color)
{
    const DrawPoint center = area.getOrigin() + DrawPoint(area.getSize()) / 2;
    Window::DrawRectangle(Rect(center + DrawPoint(-4, -4), Extent(3, 8)), color);
    Window::DrawRectangle(Rect(center + DrawPoint(1, -4), Extent(3, 8)), color);
}

void drawStop(const Rect& area, const unsigned color)
{
    const DrawPoint center = area.getOrigin() + DrawPoint(area.getSize()) / 2;
    Window::DrawRectangle(Rect(center + DrawPoint(-4, -4), Extent(8, 8)), color);
}

void drawLine(const DrawPoint& from, const DrawPoint& to, const unsigned color, const unsigned thickness)
{
    const DrawPoint origin(std::min(from.x, to.x), std::min(from.y, to.y));
    Window::DrawRectangle(Rect(origin, Extent(static_cast<unsigned>(std::abs(to.x - from.x)) + thickness,
                                              static_cast<unsigned>(std::abs(to.y - from.y)) + thickness)),
                          color);
}

std::vector<std::string> wrapText(const std::string& text, const unsigned width, const glFont* font)
{
    if(text.empty())
        return {};
    if(!font)
        font = NormalFont;
    const auto maxWidth = static_cast<unsigned short>(width);
    return font->GetWrapInfo(text, maxWidth, maxWidth).CreateSingleStrings(text);
}

} // namespace flat

// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FOWObjects.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/noBuildingSite.h"
#include "civ/Content.h"
#include "civ/Graphics.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "gameData/BuildingConsts.h"
#include "s25util/colors.h"
#include <algorithm>

/// Berechnet die dunklere Spielerfarbe zum Zeichnen
unsigned CalcPlayerFOWDrawColor(const unsigned color)
{
    // Farbkomponenten extrahieren
    unsigned red = GetRed(color), green = GetGreen(color), blue = GetBlue(color);

    // "Skalieren"
    red = red * FOW_DRAW_COLOR_BRIGHTNESS / 0xFF;
    green = green * FOW_DRAW_COLOR_BRIGHTNESS / 0xFF;
    blue = blue * FOW_DRAW_COLOR_BRIGHTNESS / 0xFF;

    // Fertige Farbe zurückgeben
    return MakeColor(0xFF, red, green, blue);
}

////////////////////////////////////////////////////////////////////////////////////
// fowBuilding

fowBuilding::fowBuilding(const BuildingType type, const Nation nation) : type(type), nation(nation) {}

fowBuilding::fowBuilding(SerializedGameData& sgd) : type(sgd.Pop<BuildingType>()), nation(sgd.Pop<Nation>()) {}

void fowBuilding::Serialize(SerializedGameData& sgd) const
{
    sgd.PushEnum<uint8_t>(type);
    sgd.PushEnum<uint8_t>(nation);
}

void fowBuilding::Draw(DrawPoint drawPt) const
{
    noBaseBuilding::GetBuildingImage(type, nation).DrawFull(drawPt, FOW_DRAW_COLOR);
}

////////////////////////////////////////////////////////////////////////////////////
// fowBuildingSite

fowBuildingSite::fowBuildingSite(const bool planing, const BuildingType type, const Nation nation,
                                 const unsigned char build_progress)
    : planing(planing), type(type), nation(nation), build_progress(build_progress)
{}

fowBuildingSite::fowBuildingSite(SerializedGameData& sgd)
    : planing(sgd.PopBool()), type(sgd.Pop<BuildingType>()), nation(sgd.Pop<Nation>()),
      build_progress(sgd.PopUnsignedChar())
{}

void fowBuildingSite::Serialize(SerializedGameData& sgd) const
{
    sgd.PushBool(planing);
    sgd.PushEnum<uint8_t>(type);
    sgd.PushEnum<uint8_t>(nation);
    sgd.PushUnsignedChar(build_progress);
}

void fowBuildingSite::Draw(DrawPoint drawPt) const
{
    if(planing)
    {
        // Baustellenschild mit Schatten zeichnen
        LOADER.GetNationImage(nation, 450)->DrawFull(drawPt, FOW_DRAW_COLOR);
        LOADER.GetNationImage(nation, 451)->DrawFull(drawPt, COLOR_SHADOW);
    } else
    {
        // Baustellenstein und -schatten zeichnen
        LOADER.GetNationImage(nation, 455)->DrawFull(drawPt, FOW_DRAW_COLOR);
        LOADER.GetNationImage(nation, 456)->DrawFull(drawPt, COLOR_SHADOW);

        // bis dahin gebautes Haus zeichnen

        // ausrechnen, wie weit er ist
        const auto maxProgress = noBuildingSite::GetMaxProgress(type);
        const unsigned maxProgressRaw = std::max(1u, maxProgress.first);
        const unsigned maxProgressBld = std::max(1u, maxProgress.second - maxProgress.first);
        const unsigned progressRaw = std::min<unsigned>(build_progress, maxProgressRaw);
        const unsigned progressBld = ((build_progress > maxProgressRaw) ? (build_progress - maxProgressRaw) : 0);

        LOADER.getBuildingSprites(nation, type)
          .skeleton.drawPercent(drawPt, progressRaw * 100 / maxProgressRaw, FOW_DRAW_COLOR);
        LOADER.getBuildingSprites(nation, type)
          .building.drawPercent(drawPt, progressBld * 100 / maxProgressBld, FOW_DRAW_COLOR);
    }
}

////////////////////////////////////////////////////////////////////////////////////
// fowFlag

fowFlag::fowFlag(const unsigned playerColor, const Nation nation, const FlagType flag_type)
    : color(CalcPlayerFOWDrawColor(playerColor)), nation(nation), flag_type(flag_type)
{}

fowFlag::fowFlag(SerializedGameData& sgd)
    : color(sgd.PopUnsignedInt()), nation(sgd.Pop<Nation>()), flag_type(sgd.Pop<FlagType>())
{}

void fowFlag::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedInt(color);
    sgd.PushEnum<uint8_t>(nation);
    sgd.PushEnum<uint8_t>(flag_type);
}

void fowFlag::Draw(DrawPoint drawPt) const
{
    LOADER.flag_cache[nation][flag_type][0].draw(drawPt, FOW_DRAW_COLOR, color);
}

////////////////////////////////////////////////////////////////////////////////////
// fowTree

fowTree::fowTree(const unsigned char type, const unsigned char size) : type(type), size(size) {}

fowTree::fowTree(SerializedGameData& sgd) : type(sgd.PopUnsignedChar()), size(sgd.PopUnsignedChar()) {}

void fowTree::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(type);
    sgd.PushUnsignedChar(size);
}

void fowTree::Draw(DrawPoint drawPt) const
{
    // Neue Baumarten (rttr:AddTree): die Bilder ihrer eingebauten Art, eingefärbt
    const civ::TreeSpecies* species = civ::getActiveContent().GetTreeSpecies(type);
    const unsigned look = species ? species->look : std::min<unsigned>(type, civ::NUM_BUILTIN_TREE_SPECIES - 1u);
    const unsigned color = species ? civ::multiplyColors(0xFF000000u | species->tint, FOW_DRAW_COLOR) : FOW_DRAW_COLOR;
    if(size == 3)
    {
        // Ausgewachsen
        LOADER.GetMapTexture(200 + look * 15)->DrawFull(drawPt, color);
        LOADER.GetMapTexture(350 + look * 15)->DrawFull(drawPt, COLOR_SHADOW);
    } else
    {
        LOADER.GetMapTexture(208 + look * 15 + size)->DrawFull(drawPt, color);
        LOADER.GetMapTexture(358 + look * 15 + size)->DrawFull(drawPt, COLOR_SHADOW);
    }
}

////////////////////////////////////////////////////////////////////////////////////
// fowDeposit

fowDeposit::fowDeposit(const unsigned objIdx, const unsigned state, const bool empty)
    : objIdx(static_cast<uint8_t>(objIdx)), state(static_cast<uint8_t>(state)), empty(empty)
{}

fowDeposit::fowDeposit(SerializedGameData& sgd)
    : objIdx(sgd.PopUnsignedChar()), state(sgd.PopUnsignedChar()), empty(sgd.PopBool())
{}

void fowDeposit::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(objIdx);
    sgd.PushUnsignedChar(state);
    sgd.PushBool(empty);
}

void fowDeposit::Draw(DrawPoint drawPt) const
{
    if(empty)
        civ::drawEmptyMapObject(objIdx, drawPt, FOW_DRAW_COLOR);
    else
        civ::drawMapObject(objIdx, state, drawPt, FOW_DRAW_COLOR);
}

// fowGranite

fowGranite::fowGranite(const GraniteType type, const unsigned char state) : type(type), state(state) {}

fowGranite::fowGranite(SerializedGameData& sgd) : type(sgd.Pop<GraniteType>()), state(sgd.PopUnsignedChar()) {}

void fowGranite::Serialize(SerializedGameData& sgd) const
{
    sgd.PushEnum<uint8_t>(type);
    sgd.PushUnsignedChar(state);
}

void fowGranite::Draw(DrawPoint drawPt) const
{
    LOADER.granite_cache[type][state].DrawFull(drawPt, FOW_DRAW_COLOR);
}

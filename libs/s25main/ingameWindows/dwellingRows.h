// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/GoodTypes.h"
#include <string>
#include <vector>

class GameWorldBase;
class noBaseBuilding;

namespace civ {
struct Need;
} // namespace civ

/// Eine Zeile über eine Behausung (T18 „Wohnhäuser“), für das Fenster des Hauses, eines Arbeitsgebäudes mit Betten und
/// des Hauptquartiers
struct DwellingRow
{
    std::string text;
    bool isHeading = false;
    /// Symbol: eine Ware, die das Bedürfnis erfüllt
    GoodType good = GoodType::Nothing;
    /// Balken: gefüllter Teil, ganze Länge (0: kein Balken), Farbe und Text
    unsigned barPart = 0, barWhole = 0, barColor = 0;
    std::string barText;
    std::string note;
    std::string tooltip;
    unsigned color = 0;
};

/// Bewohner, Bedürfnisse, Zufriedenheit und wann der nächste Siedler kommt. Leer: Hier wohnt niemand
std::vector<DwellingRow> getDwellingRows(const GameWorldBase& world, const noBaseBuilding& building);
/// Zeit als Minuten und Sekunden, z. B. "3:05"
std::string formatGFs(unsigned gfs);
/// Was das Bedürfnis bewirkt: Gewicht, neue Siedler, Kälte, Tod
std::string describeNeed(const civ::Need& need);
/// Farbe einer Erfüllung oder Zufriedenheit in Prozent
unsigned getFulfilmentColor(unsigned percent);

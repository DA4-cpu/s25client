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
struct Dwelling;
struct Need;
class Population;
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
/// „Next settler dies in“. Wo auch Soldaten essen, sterben sie nach den Siedlern ohne Arbeit und vor allen anderen
std::string getNextDeathText(const civ::Dwelling& dwelling);
/// Zeit als Minuten und Sekunden, z. B. "3:05"
std::string formatGFs(unsigned gfs);
/// Tausendstel als Faktor ("x1.25") und als Zahl der Plätze ("0.5")
std::string formatFactor(int thousandths);
std::string formatSlots(int thousandths);
/// Woraus sich ergibt, ob in dieser Behausung neue Siedler kommen oder welche sterben, eine Zeile je Bedürfnis und
/// Effekt
std::string describePopulationFactor(const civ::Population& population, const civ::Dwelling& dwelling);
/// Was das Bedürfnis bewirkt: Gewicht, neue Siedler, Tod, Verbrauch und Plätze nach dem Klima
std::string describeNeed(const civ::Need& need);
/// Farbe einer Erfüllung oder Zufriedenheit in Prozent
unsigned getFulfilmentColor(unsigned percent);

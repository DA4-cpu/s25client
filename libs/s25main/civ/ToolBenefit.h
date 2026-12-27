// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/WareValues.h"
#include "gameTypes/GoodTypes.h"
#include <vector>

class GameWorldBase;
class nobUsual;

namespace civ {

/// Der Nutzen von Werkzeugen (T90 „Werkzeuge nach Nutzen“, F-246, Nutzer 2026-12-27): der Warenwert, den das Gebäude
/// mit ihnen je Minute herstellt. Er ist das Arbeitstempo mal den Wert eines Arbeitsschritts (die Produkte minus die
/// Eingänge und den Treibstoff der Werkzeuge). Mehrere Produkte oder Gruppen: Es zählt das wertvollste, das gebraucht
/// wird.
/// Beispiel Sägewerk (Tempo 25 % ohne Werkzeug, Ausbeute 1): 1 Pole ist 3 wert, 1 Log kostet 1.
///   CopperSaw (Tempo +20, Ausbeute +0,20): 45 % × (1,2 × 3 - 1) = 1,17
///   IronSaw   (Tempo +30, Ausbeute +0,30): 55 % × (1,3 × 3 - 1) = 1,60
struct ToolBenefit
{
    /// Tempo × Wert eines Arbeitsschritts. Nur zum Vergleich zwischen Werkzeugen desselben Gebäudes
    Worth worth = 0;
    /// Tempo × Ausbeute. Zählt, wenn die Waren nichts wert sind
    Worth output = 0;
};
/// tools: alle Werkzeuge, die das Gebäude in Gebrauch hätte
ToolBenefit calcToolBenefit(const GameWorldBase& world, const nobUsual& building, const std::vector<GoodType>& tools);

/// Werkzeuge für einen Platz, das nützlichste zuerst (calcToolBenefit). others: die Werkzeuge an den anderen Plätzen
/// des Gebäudes. Gleicher Nutzen: das haltbarere zuerst (IronAxe hält 200 Schritte, ObsidianAxe 50). Ist mit einem
/// davon der Wert eines Schritts nicht positiv, zählt bei allen Tempo × Ausbeute
std::vector<GoodType> sortToolsByBenefit(const GameWorldBase& world, const nobUsual& building,
                                         const std::vector<GoodType>& others, std::vector<GoodType> tools);

} // namespace civ

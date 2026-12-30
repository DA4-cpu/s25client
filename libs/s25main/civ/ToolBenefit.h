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

/// Der Nutzen von Werkzeugen (T90 „Werkzeuge nach Nutzen“, F-246, Nutzer 2026-12-27, und T109 „Worth neu aufbauen“,
/// Nutzer 2026-12-30): was das Gebäude mit ihnen je Minute einbringt. Das ist sein Arbeitstempo mal den Wert eines
/// Arbeitsschritts: die Waren minus die Eingänge, den Treibstoff und den Verschleiß der Werkzeuge. Mehrere Waren oder
/// Gruppen: Es zählt die wertvollste, die gebraucht wird.
/// Beispiel Sägewerk (Tempo 25 % ohne Werkzeug, Ausbeute 1): 1 Pole ist 3 wert, 1 Log kostet 1.
///   CopperSaw (Tempo +20, Ausbeute +0,20, Verschleiß 0,1): 45 % × (1,2 × 3 - 1 - 0,1) = 1,13
///   IronSaw   (Tempo +30, Ausbeute +0,30, Verschleiß 0,2): 55 % × (1,3 × 3 - 1 - 0,2) = 1,49
/// Der Arbeitsschritt ist mindestens so viel wert wie die Zeit, die er kostet (Lohn und Ertrag des Gebäudes). Beispiel
/// Maschine, die das Tempo verdoppelt und 0,2 Coal verbrennt, für einen Schritt von 1 Minute:
///   Arbeit billig, Coal teuer: Die Minute kostet 0,4, Coal 4: 2 × (0,4 - 0,8) ist weniger als 1 × 0,4. Lohnt nicht
///   Arbeit teuer, Coal billig: Die Minute kostet 1,5, Coal 1: 2 × (1,5 - 0,2) = 2,6 ist mehr als 1,5. Lohnt sich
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
/// davon der Wert eines Schritts nicht positiv, zählt bei allen Tempo × Ausbeute. Ein Werkzeug, das mehr kostet, als es
/// bringt, fehlt in der Liste: Das Gebäude arbeitet dann ohne
std::vector<GoodType> sortToolsByBenefit(const GameWorldBase& world, const nobUsual& building,
                                         const std::vector<GoodType>& others, std::vector<GoodType> tools);

} // namespace civ

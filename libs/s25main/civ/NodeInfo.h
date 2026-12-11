// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include <string>
#include <vector>

class GameWorldBase;

namespace civ {

/// Text des Tooltips am Mauszeiger (Taste O im Spiel), eine Zeile je Eintrag, Texte auf Englisch:
///   Position: 123, 45
///   Temperature: 62  Humidity: 71  Height: 18 %
///   Zone: Africa
///   Surface: Oak (grown)
///   Guests: Beehive 2/3            (nur wenn der Knoten ein Wirt mit Gästen ist)
///   Animals: Deer                  (nur wenn Tiere auf dem Knoten stehen)
///   Underground: Coal 7
/// Fehlt ein Wert, steht "-" (Karte ohne Klima, Zone unbekannt, keine Ressource). Gezeigt wird alles, auch was der
/// Spieler nicht sieht (Nebel, unerforschtes Land, Bodenschätze ohne Geologen).
std::vector<std::string> describeNode(const GameWorldBase& world, MapPoint pt);

} // namespace civ

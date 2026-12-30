// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include <optional>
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
///   Growth: Corn 75%, Rye 40%      (T9: so gut wachsen hier die Pflanze, die da steht, und alle, für die der Spieler
///                                  Saatgut hat, beste zuerst; "-": keine davon. Ohne solche Pflanzen fehlt die Zeile)
///   Living here: Warmth x2.5 (2 slots, deadly without), Water x1.2     (T94: was Bewohner hier mehr oder weniger
///   brauchen) Underground: Coal 7
/// Fehlt ein Wert, steht "-" (Karte ohne Klima, Zone unbekannt, keine Ressource). Gezeigt wird alles, auch was der
/// Spieler nicht sieht (Nebel, unerforschtes Land, Bodenschätze ohne Geologen).
std::vector<std::string> describeNode(const GameWorldBase& world, MapPoint pt,
                                      std::optional<unsigned> playerId = std::nullopt);

/// Was Bewohner eines Hauses an diesem Ort wegen des Klimas anders brauchen als an einem milden, z. B. "Warmth x2.5 (2
/// slots, deadly without)". Leer: nichts
std::string describeLiving(const GameWorldBase& world, MapPoint pt, unsigned estate);

} // namespace civ

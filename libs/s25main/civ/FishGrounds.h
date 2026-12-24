// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"

class GameWorld;
class GameWorldBase;

namespace civ {

/// Fische an einem Fischgrund (Knoten im Wasser) am Anfang des Spiels (MapLoader). Mehr werden es auch durch
/// Nachwachsen nicht
constexpr unsigned FISH_PER_NODE = 4;

/// Erholen sich die Fischgründe (Zivilisationsmodus mit rttr:SetFishGrounds)?
bool doFishGroundsRegrow(const GameWorldBase& world);
/// Ein GF des Nachwachsens (rttr:SetFishGrounds, regrow): Alle regrow Sekunden bekommt jeder Fischgrund mit weniger als
/// FISH_PER_NODE Fischen einen dazu, auch ein leergefischter. In jedem GF ist ein anderer Teil der Knoten dran, jeder
/// Knoten immer im gleichen Abstand. So muss nichts gespeichert werden
void regrowFish(GameWorld& world, unsigned currentGF);
/// Fische am Knoten jetzt (0: leer oder kein Fischgrund)
unsigned getFish(const GameWorldBase& world, MapPoint pt);
/// Leergefischter Fischgrund, der sich erholt
bool isEmptyFishGround(const GameWorldBase& world, MapPoint pt);
/// Fische, mit denen die KI am Knoten auf Dauer rechnet: Erholen sie sich, die volle Menge, sonst die von jetzt
unsigned getLastingFish(const GameWorldBase& world, MapPoint pt);

} // namespace civ

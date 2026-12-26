// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <functional>
#include <vector>

class GamePlayer;
class GameWorldBase;
class nobUsual;

namespace civ {

/// Was ein Gebäude an seinem Platz wirklich bekommen kann (F-203, Nutzer 2026-12-24). Es gibt 0 bis viele Quellen, je
/// Eintrag eine:
/// - Gebäude, dessen Gruppen Verschiedenes nehmen oder pflanzen (LuaWork::HasSeveralSources): je Gruppe
///   - Sammler: Ihr Vorkommen liegt im Umkreis (auch ein leeres, das nachwächst, oder ein leerer Gast)
///   - Plantage: Ihre Pflanze kann im Umkreis wachsen, und der Spieler besitzt Saatgut davon oder sie steht dort schon.
///     Beispiel: OldWorldCotton könnte im Klima wachsen, aber der Spieler hat kein OldWorldCottonSeed, und keine dieser
///     Pflanzen steht hier: nein
///   - Mine: Ihr Erz liegt im Umkreis
/// - Holzfäller des Originals: je Baumart, ob ein Baum davon im Umkreis steht (auch ein junger)
/// - Jäger des Originals: je Tierart, ob gerade ein Tier davon in seinem Gebiet ist
/// Andere Gebäude: leer
std::vector<bool> findSourcesAt(const GameWorldBase& world, unsigned playerId, BuildingType bld, MapPoint pos);

/// Kann die Pflanze der Gruppe im Umkreis dieser Plantage wachsen (Klima und Gelände)? Ob es Saatgut gibt, zählt nicht
bool canPlantGrowAt(const GameWorldBase& world, BuildingType bld, MapPoint pos, unsigned recipe);

/// Wie gut jede Pflanze (Gruppe) bei einer Plantage an diesem Platz wächst, in Prozent (T9, Nutzer 2026-12-26): das
/// Mittel der besten Knoten im Umkreis (Content::GetNumBestFields), auf denen gepflanzt werden kann oder schon etwas
/// Gepflanztes steht. Fehlen welche, zählen sie 0. Nicht alle Knoten: Eine Plantage nutzt nur wenige gleichzeitig.
/// Beispiel mit 8 Knoten: Farm X hat 10 Knoten mit 100 % und 40 mit 0 %, Farm Y 50 mit 50 %. X zählt 100, Y 50.
/// placed: Das Gebäude (oder seine Baustelle) steht schon. Sonst zählen die Knoten neben Haus und Fahne nicht, dort
/// wird man nicht pflanzen können. Andere Gebäude: leer
std::vector<uint8_t> findPlantGrowthAt(const GameWorldBase& world, BuildingType bld, MapPoint pos, bool placed);

/// Vergleicht die Plantagen des Spielers (nobUsual::GetPlantShare): je Typ und Pflanze das Wachstum hier ÷ das beste
/// aller, die gerade einen Arbeiter haben und nicht vom Spieler angehalten sind
void updatePlantShares(GamePlayer& player);

/// Soll diese Plantage das Saatgut der Gruppe einer anderen lassen (T9)? Ja, wenn in den Lagern höchstens so viel davon
/// liegt, wie es eigene Plantagen gibt, die mehr daraus machen (Wert der Pflanze dort ÷ (Felder + Saatgut + 1)) und die
/// es jetzt holen würden. Beispiel: 1 CornSeed im Lager. Bei Farm A wächst Corn zu 100 %, bei Farm B zu 25 %. Farm B
/// fragt zuerst, lässt es aber liegen, Farm A holt es
bool isSeedForBetterPlace(const GameWorldBase& world, const nobUsual& plantation, unsigned recipe);

/// Ruft use(Ware) für jedes erforschte Produkt auf, das das Gebäude mit dem, was es an seinem Platz gibt, herstellen
/// kann. Waren, die nur zurückkommen, zählen nicht. Dieselbe Ware kann mehrmals kommen
void forEachPossibleProduct(const GameWorldBase& world, const nobUsual& building,
                            const std::function<void(GoodType)>& use);

/// Felder je Gruppe einer Plantage mit mehreren Pflanzen im Umkreis (wachsend und reif)
std::vector<unsigned> countFieldsOfRecipes(const GameWorldBase& world, const nobUsual& building);

} // namespace civ

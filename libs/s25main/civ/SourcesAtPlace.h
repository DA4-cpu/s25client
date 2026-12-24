// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <functional>
#include <vector>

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

/// Ruft use(Ware) für jedes erforschte Produkt auf, das das Gebäude mit dem, was es an seinem Platz gibt, herstellen
/// kann. Waren, die nur zurückkommen, zählen nicht. Dieselbe Ware kann mehrmals kommen
void forEachPossibleProduct(const GameWorldBase& world, const nobUsual& building,
                            const std::function<void(GoodType)>& use);

/// Felder je Gruppe einer Plantage mit mehreren Pflanzen im Umkreis (wachsend und reif)
std::vector<unsigned> countFieldsOfRecipes(const GameWorldBase& world, const nobUsual& building);

} // namespace civ

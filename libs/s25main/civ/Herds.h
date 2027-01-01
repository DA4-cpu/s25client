// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>
#include <vector>

class GameWorldBase;
class GamePlayer;
class nobUsual;

/// Höfe (capture, T122 „Inhaltsupdate Nutztiere“, Nutzer 2027-01-01): Welche Tierart hält ein Hof, wie gut gedeiht sie
/// an seinem Platz, und wo weidet seine Herde?
namespace civ {

struct Breed;
struct Capture;
struct LuaWork;

/// Wildtiere dieser Art im Umkreis, die der Züchter fangen kann
unsigned countCatchable(const GameWorldBase& world, MapPoint pos, unsigned radius, const Breed& breed);
/// Zuchttiere dieser Art in den Lagern des Spielers
unsigned countInStock(const GamePlayer& player, const Breed& breed);
/// Kann ein Hof an diesem Ort mit der Art anfangen? Lager und Wildtiere zusammen haben genug Zuchttiere
bool canStartBreed(const GameWorldBase& world, unsigned playerId, MapPoint pos, const Capture& capture,
                   const Breed& breed);
/// Menge in Prozent, die der Hof an seinem Platz mit der Art dieser Gruppe bringt (Content::GetAnimalYield). Kein Hof:
/// 100
unsigned getBreedYield(const GameWorldBase& world, BuildingType bld, MapPoint pos, unsigned recipe);

/// Die Tierart, deren Produkte an diesem Platz am meisten wert sind (calcRecipeWorth mit der Menge nach dem Klima).
/// Zur Wahl stehen Arten, mit denen er anfangen kann und von deren Produkten mindestens eins gebraucht wird. Gleich
/// gut: die zuerst genannte. onlyStock: nur Arten, deren Zuchttiere alle im Lager liegen. Nichts: keine
std::optional<unsigned> chooseBreed(const GameWorldBase& world, const nobUsual& farm, bool onlyStock = false);

/// Weideplatz: das nächste Vorkommen, das die Art abweidet, mit etwas darauf und einem Weg dorthin. Ungültig: keins
MapPoint findPasture(const GameWorldBase& world, MapPoint pos, unsigned radius, const Breed& breed);
/// So viele Weideplätze der Art gibt es im Umkreis, abgeweidete mitgezählt (sie wachsen nach)
unsigned countPastures(const GameWorldBase& world, MapPoint pos, unsigned radius, const Breed& breed);

} // namespace civ

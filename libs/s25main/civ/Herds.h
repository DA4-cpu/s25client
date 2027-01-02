// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/ProductionCosts.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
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

/// Was ein Arbeitsschritt des Hofs mit dieser Tierart der Wirtschaft bringt: die beste ihrer Gruppen (calcRecipeWorth).
/// Ihre Produkte zählen mit dem Preis, den sie gerade haben (Bedarf ÷ Angebot im ganzen Reich), und der Menge, die das
/// Klima hier zulässt, minus Futter. Nichts: Niemand braucht etwas von ihr
std::optional<Worth> calcBreedWorth(const GameWorldBase& world, const nobUsual& farm, unsigned breed);
struct BreedChoice
{
    unsigned breed;
    Worth worth;
};
/// Die Tierart, die der Wirtschaft am meisten bringt (calcBreedWorth, Nutzer 2027-01-01: „Es sollte das gewählt werden,
/// was am meisten für die Wirtschaft bringt unter Berücksichtigung des Klimas.“). Zur Wahl stehen Arten, mit denen er
/// anfangen kann. Gleich gut: die zuerst genannte. Nichts: keine.
/// Beispiel in der Wüste (Temperatur 85): Kühe geben dort je Schritt 0,58 Milk statt 1, von den Fleischrindern kommt
/// wie üblich 1 in 4 Schritten dazu. Fehlt Milk (1 Milk ist 6 wert, 1 Fleischrind 10), hält er Kühe (3,5 gegen 2,5),
/// obwohl Fleischrinder dort besser gedeihen
std::optional<BreedChoice> chooseBreed(const GameWorldBase& world, const nobUsual& farm);
/// Höfe mit mehreren Arten, vor jeder Rechnung der Gesamtverteilung: Brächte eine andere Art 10 Minuten lang
/// ununterbrochen mindestens ein Viertel mehr als die, die er hält, wechselt er (nobUsual::ChangeBreed). Je Typ
/// wechselt in 10 Minuten höchstens ein Hof, zuerst der mit dem größten Gewinn: Seine neuen Waren ändern die Preise,
/// und die anderen müssen danach neu vergleichen. Sonst stellten alle auf einmal um, und dann fehlte, was sie vorher
/// machten
void updateBreeds(GamePlayer& player);

/// Hof mit Weide: je Tierart, wie viel Prozent ihres Futters im Umkreis nachwächst (höchstens 100). Beispiel: Ein
/// Schritt dauert 1140 GF, und auf 2 Graslandfeldern wächst je 2280 GF eine Einheit: 100. Auf einem: 50. Andere
/// Gebäude: leer
std::vector<uint8_t> findPastureShares(const GameWorldBase& world, const nobUsual& farm);

/// Weideplatz: das nächste Vorkommen, das die Art abweidet, mit etwas darauf und einem Weg dorthin. Ungültig: keins
MapPoint findPasture(const GameWorldBase& world, MapPoint pos, unsigned radius, const Breed& breed);
/// So viele Weideplätze der Art gibt es im Umkreis, abgeweidete mitgezählt (sie wachsen nach)
unsigned countPastures(const GameWorldBase& world, MapPoint pos, unsigned radius, const Breed& breed);

} // namespace civ

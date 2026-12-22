// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/WareValues.h"
#include "gameTypes/GoodTypes.h"
#include <optional>

class GamePlayer;
class GameWorldBase;
class nobUsual;

namespace civ {

class WareDistribution;

/// Gruppen aus Eingängen und Produkten (recipes in workshops.lua, Nutzer 2026-12-22): Ein Gebäude mit mehreren Gruppen
/// wählt zu Beginn jedes Arbeitsschritts eine. Ein Schritt verbraucht die Eingänge seiner Gruppe und bringt jedes
/// Produkt der Gruppe einen Schritt weiter. Regel des Spiels: nur ganze Zahlen, auf jedem Rechner gleich

/// Das Produkt gibt es für den Spieler (technology in outputs). -1: von Anfang an
bool isProductUnlocked(const GamePlayer& player, int technology);

/// Ein erforschtes Produkt der Gruppe ist gewollt (kein Überschuss, nicht vom Spieler angehalten), bestellt oder kein
/// Teil der Gesamtverteilung (Wissensmedien). Gruppen mit einem Eingang „nur Überschuss“ (surplusOnly): immer. Waren,
/// die nur zurückkommen (BuildingProducts::IsReturned, z. B. der WoodenBucket des Wassers), zählen nicht
bool isRecipeWanted(const GameWorldBase& world, const nobUsual& building, unsigned recipe);

/// Wert einer Ware für die Wahl der Gruppe: der Warenwert (Grundwert mal Knappheit). Hat der Spieler im Fenster
/// „Gesamtverteilung“ einen Wert eingestellt, ersetzt er die Knappheit (0 = 0, 500 = 5, 1000 = die höchste, 10)
Worth getChoiceWorth(const WareDistribution& distribution, GoodType good);

/// Wert eines Arbeitsschritts der Gruppe: alle Produkte, die er bringt, minus alle Eingänge, die er verbraucht.
/// Beispiel CowFarm: 1 CowMilk und 1/3 Cow minus 1 Grain und 0,2 Bucket
Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, unsigned recipe);

enum class RecipeInputs
{
    /// Nur Gruppen, deren Waren für den nächsten Schritt im Gebäude liegen
    InBuilding,
    /// Dasselbe mit den Werkzeugen des laufenden Schritts (nach nobUsual::BeginWorkStep)
    InBuildingForStep,
    /// Jede Gruppe
    Any
};
/// Die Gruppe für den nächsten Arbeitsschritt (F-128): zuerst Gruppen mit einem bestellten Produkt, dann die gewollten
/// (isRecipeWanted), davon die mit dem höchsten Wert (calcRecipeWorth), bei gleichem Wert die zuerst genannte. Nichts:
/// Keine gewollte Gruppe hat ihre Waren
std::optional<unsigned> chooseRecipe(const GameWorldBase& world, const nobUsual& building, RecipeInputs inputs);

} // namespace civ

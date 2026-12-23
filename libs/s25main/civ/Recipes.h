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

/// Ein erforschtes Produkt der Gruppe ist gewollt (kein Überschuss, nicht vom Spieler angehalten) oder bestellt. Ein
/// Wissensmedium ist Überschuss, wenn seine Punkte für keine Technologie mehr fehlen (F-152). Gruppen mit einem Eingang
/// „nur Überschuss“ (surplusOnly): immer. Waren, die nur zurückkommen (BuildingProducts::IsReturned, z. B. der
/// WoodenBucket des Wassers), zählen nicht
/// Nehmen die Gruppen Verschiedenes (OreCollector, Mine, GrainFarm), zählt nur, was es an diesem Platz geben kann
/// (nobUsual::HasSourceForRecipe)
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
/// Gebäude, dessen Arbeiter hinausgeht und je Gruppe Verschiedenes nimmt oder pflanzt (OreCollector, GrainFarm): alle
/// gewollten Gruppen, die beste zuerst (wie chooseRecipe: Bestelltes vor allem anderen, dann der höchste Wert). fields:
/// leer oder je Gruppe die Felder ihrer Pflanze im Umkreis. Der Wert zählt dann geteilt durch (Felder + 1), sonst
/// stünde bis zur ersten Ernte nur eine Pflanze da. Beispiel: Wheat ist 6 wert, Corn 3. Auf 2 Felder Wheat kommt 1 Feld
/// Corn
std::vector<unsigned> getRecipeOrder(const GameWorldBase& world, const nobUsual& building, RecipeInputs inputs,
                                     const std::vector<unsigned>& fields = {});

/// Soll ein Baum dieser Art gefällt oder gepflanzt werden (Nutzer 2026-12-23)? Ja, wenn sein Holz oder ein anderes
/// Produkt, das der Holzfäller nur von ihm bekommt (LindenBast, BirchBark), gewollt oder bestellt ist. Sein Setzling
/// zählt nicht: Er dient nur dazu, wieder Holz zu bekommen. Beispiel: 400 PineLog im Lager, jede Baustelle nimmt jedes
/// Holz, aber LindenBast fehlt der SpinningMill: Nur Linden werden gefällt und gepflanzt
bool isTreeWanted(const GameWorldBase& world, unsigned playerId, unsigned species);
/// Soll der Förster diesen Setzling pflanzen (isTreeWanted für seine Baumart)? Andere Waren: ja
bool isSaplingWanted(const GameWorldBase& world, unsigned playerId, GoodType sapling);

} // namespace civ

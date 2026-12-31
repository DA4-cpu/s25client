// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/WareValues.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

class GamePlayer;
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
/// des Gebäudes. Gleicher Nutzen: das haltbarere zuerst (IronAxe hält 200 Schritte, ObsidianAxe 50). Ein Werkzeug, das
/// mehr kostet, als es bringt, fehlt in der Liste: Der Platz bleibt leer (T119, Regel 4). Vor der ersten Rechnung der
/// Warenwerte zählt bei allen Tempo × Ausbeute
std::vector<GoodType> sortToolsByBenefit(const GameWorldBase& world, const nobUsual& building,
                                         const std::vector<GoodType>& others, std::vector<GoodType> tools);

/// Welches Werkzeug sich für einen Platz am meisten lohnt (T119 „Nur herstellen, was sich lohnt“, Nutzer 2026-12-31).
/// Danach richtet sich, welche Werkzeuge entstehen.
/// - Es gewinnt das Werkzeug mit dem höchsten Gewinn: was das Gebäude damit mehr einbringt, minus Preis ÷ Haltbarkeit.
/// - Liegt es im Lager, zählt sein Preis jetzt, höchstens, was ein neues kostet. Sonst zählen die Kosten der
///   Herstellung von heute, und nur, wenn ein Gebäude des Spielers es gerade herstellen kann.
/// - Ein Werkzeug, das erst hergestellt werden muss, zählt nur für so viele Plätze, wie die Gebäude in 10 Minuten davon
///   schaffen. Die übrigen Plätze bekommen das nächstbeste. Beispiel: 14 Hunter brauchen Pfeile. BronzeArrow bringen am
///   meisten, aber der Ingot reicht für 5: 5 Plätze fragen BronzeArrow an, 9 BoneArrow. Ohne diese Regel warteten alle
///   14 auf Bronze, und niemand machte BoneArrow
/// - Bringt keins mehr, als es kostet, bleibt der Platz leer, und es entsteht keins.
/// Beispiel Woodcutter, 1 Stamm ist 3,8 wert: CopperAxe (kostet 18,4, hält 100 Schritte) bringt 4,81, IronAxe (23,9 und
/// 200 Schritte) 5,54, ohne Axt sind es 3,80. Die IronAxe gewinnt. Wird Eisen so knapp, dass sie das Zehnfache kostet,
/// gewinnt die CopperAxe
class ToolChooser
{
public:
    explicit ToolChooser(const GamePlayer& player);
    /// inWarehouses: der Bestand aller Lager
    ToolChooser(const GamePlayer& player, const helpers::EnumArray<unsigned, GoodType>& inWarehouses);

    /// Für einen Werkzeugplatz dieses Gebäudes. Nothing: keins lohnt sich
    GoodType Choose(const nobUsual& building, unsigned slot);
    /// Für einen Werkzeugplatz eines neuen Gebäudes dieses Typs
    GoodType Choose(BuildingType bld, unsigned slot);
    /// Von diesen Transportmitteln das mit dem höchsten Gewinn: der Weg, den es einem Träger spart, minus Preis ÷
    /// Haltbarkeit und Futter. isNeeded: Es gibt eine Ware, die niemand mit bloßen Händen tragen kann, dann auch eins,
    /// das sich nicht lohnt. Beispiel: Mit einem Basket trägt er doppelt so viel und spart je Knoten einen Knoten Weg
    GoodType ChooseGear(const std::vector<GoodType>& gears, bool isNeeded);
    /// Für jemanden, der damit einen Beruf ergreift (Content::GetJobTools, das einfachste zuerst). Ihm nützt jedes
    /// gleich viel: Liegt eins im Lager, nimmt er das einfachste davon. Sonst gewinnt das billigste, das der Spieler
    /// jetzt herstellen kann. Beispiel: Ein Bauarbeiter fehlt, 1 RockWedge kostet 3, 1 BronzeHammer 20: Es entsteht ein
    /// RockWedge. Nothing: Er kann keins davon bekommen
    GoodType ChooseForJob(const std::vector<GoodType>& tools);
    /// Dieses Stück aus dem Lager ist vergeben, der nächste Platz bekommt es nicht mehr. Liegt keins da, sind Arbeit
    /// und Waren für ein neues vergeben
    void Take(GoodType good);

private:
    /// Nutzen ohne den Verschleiß des Werkzeugs, um das es geht
    struct Effect
    {
        Worth speed = 0, stepWorth = 0;
    };
    /// Gebäudetyp, Gebäude (nur bei Plantagen), mögliche Gruppen an seinem Platz (leer: neues Gebäude), Werkzeuge der
    /// anderen Plätze, Werkzeug
    using Key = std::tuple<BuildingType, const nobUsual*, std::string, std::vector<GoodType>, GoodType>;
    const Effect& GetEffect(BuildingType bld, const nobUsual* building, const std::vector<GoodType>& others,
                            GoodType tool);
    GoodType Choose(BuildingType bld, const nobUsual* building, unsigned slot, const std::vector<GoodType>& others);
    /// Was ein Stück jetzt kostet. Nichts: Keins liegt im Lager, und niemand kann eins herstellen
    std::optional<Worth> GetPrice(GoodType good);
    /// Rezept (Nummer in EconomyGraph::GetRecipes), mit dem die Gebäude in den nächsten 10 Minuten noch eins herstellen
    /// können, neben denen, die schon vergeben sind (Take)
    std::optional<unsigned> FindMaker(GoodType good);
    /// Arbeitsschritte (Hundertstel), die alle Gebäude dieses Typs in den nächsten 10 Minuten noch schaffen
    Worth& GetStepsLeft(BuildingType bld);
    /// Stück (Hundertstel) dieses Eingangs, die es in den nächsten 10 Minuten noch gibt
    Worth& GetInputLeft(GoodType good);

    const GamePlayer& player_;
    const WareValues& worths_;
    helpers::EnumArray<unsigned, GoodType> stock_{};
    std::map<Key, Effect> effects_;
    std::map<BuildingType, Worth> stepsLeft_;
    std::map<GoodType, Worth> inputsLeft_;
};

} // namespace civ

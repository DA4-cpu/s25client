// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

class GamePlayer;
class SerializedGameData;
class nobUsual;
struct EconomySnapshot;

namespace civ {

class EconomyForecast;
class WareValues;

/// Ein Wert in Tausendstel Arbeitsminuten (WareValues.h)
using Worth = int64_t;
/// Mittlerer Weg zwischen den Gebäuden eines Typs und ihrem nächsten Lager in Knoten, 0: unbekannt
using WarehouseDistances = helpers::EnumArray<uint16_t, BuildingType>;

/// Anlaufzeit (Nutzer 2026-12-31: „Lieber sollten die Gebäude eine Anlaufzeit bekommen“): Was ein Gebäude in den ersten
/// Minuten seiner Arbeit tut, sagt nichts darüber, was es auf Dauer kostet und einbringt. Der Arbeiter muss die ersten
/// Waren holen, und ein Feld muss wachsen. Diese Minuten zählen in keinem Preis mit. Sie beginnen, wenn sein erster
/// Arbeiter kommt: Seit T100 wartet ein fertiges Gebäude oft noch auf einen.
/// Gemessen am 31.12.2026 in 2 Partien mit 8 KI (rund 840 neue Gebäude): Ein neues Gebäude stellt in seiner 1. Minute
/// 0,1 Waren her, in der 2. 0,6, in der 3. 1,0, in der 4. 1,2, ab der 5. 1,5. Danach bleibt es im Mittel dabei
constexpr unsigned START_UP_MINUTES = 5;
/// Ein Knoten Weg dauert auf ebener Straße so viele GFs
constexpr unsigned GFS_PER_NODE = 20;
/// Der GF, ab dem das Gebäude in den Preisen zählt (nobUsual::NO_GF: Es hatte noch keinen Arbeiter)
unsigned getStartUpEnd(const nobUsual& building);

/// Was alle Gebäude eines Typs in der letzten Bilanzlänge getan haben, jedes nach seiner Anlaufzeit
struct TypeWork
{
    uint64_t workedGFs = 0, fetchGFs = 0, breakGFs = 0, targetGFs = 0;
    /// Stück je Ware
    std::vector<std::pair<GoodType, unsigned>> made, used;

    /// Sie haben zusammen lange genug gearbeitet, damit die Messung gilt
    bool IsMeasured() const;
    unsigned GetMade(GoodType good) const { return GetNum(made, good); }
    unsigned GetUsed(GoodType good) const { return GetNum(used, good); }

private:
    static unsigned GetNum(const std::vector<std::pair<GoodType, unsigned>>& wares, GoodType good);
};
using WorkOfTypes = helpers::EnumArray<TypeWork, BuildingType>;
WorkOfTypes measureWork(const GamePlayer& player);

/// Was Arbeit, Gebäude, Boden und Wege in einem Reich kosten (T109 „Worth neu aufbauen“, Nutzer 2026-12-30: „Es sollte
/// halt so wie in der echten Welt berechnet werden“). Daraus rechnet WareValues den normalen Preis jeder Ware. Nichts
/// davon ist eine gesetzte Zahl, alles kommt aus der laufenden Partie:
///
/// Lohn: der Wert einer Arbeitsminute.
/// - Untergrenze sind die Lebenskosten: was ein Siedler in einer Minute an Nahrung, Wasser und Wärme braucht und
///   bekommt, und die Miete für sein Bett, beides zu den Preisen von heute. Gibt es Arbeitslose, gilt genau das (so
///   auch das Modell von W. Arthur Lewis, 1954). Wird Nahrung knapp und teuer, steigt also der Lohn (Nutzer 2026-12-31:
///   „Ist das nicht genau der realistischste Effekt“; so auch David Ricardo, 1817).
/// - Fehlen Siedler, können nicht alle Stellen besetzt sein. Der Lohn steigt auf das, was die am wenigsten
///   einträgliche noch besetzte Stelle einbringt: Wer weniger einbringt, bekommt bei diesem Lohn niemanden.
///   Beispiel: 100 Stellen, 95 Siedler. Die 5 schlechtesten Stellen bringen 0,1 bis 0,3 je Minute, die nächste 0,35:
///   Der Lohn ist 0,35.
/// - Obergrenze ist 1, der ganze Ertrag der Arbeit: 1 Arbeitsminute stellt im Mittel 1 Arbeitsminute Wert her.
///
/// Ertrag der Gebäude: Von dem, was die Arbeit einbringt, bleibt nach dem Lohn ein Rest. Er ist der Ertrag aller
/// Gebäude und Bauplätze und verteilt sich nach ihrem Wert. So tragen die Waren ihre Baukosten, ohne dass jemand
/// festlegt, wie lange ein Gebäude steht.
/// Beispiel: 100 Leute arbeiten, der Lohn ist 0,2. Je Minute bleiben 80 übrig. Alle arbeitenden Gebäude sind zusammen
/// 1600 wert: Der Ertrag ist 5 % je Minute. Ein Gebäude im Wert von 12 trägt je Minute 0,6 zu seinen Waren bei.
/// Daraus folgt: Ist Arbeit billig, sind Gebäude und Maschinen im Vergleich teuer. Ist Arbeit teuer, sind sie billig,
/// und es lohnt sich, Arbeit durch Maschinen zu ersetzen.
///
/// Wege: Die Arbeitszeit der Lagerträger und der Ertrag der Lagerhäuser verteilen sich auf alle hergestellten Waren,
/// nach Volumen mal Weg vom Gebäude zum nächsten Lager. Ein Stamm (Volumen 2) aus einem weit entfernten Wald trägt mehr
/// als ein Fisch aus der Fischerei nebenan
class ProductionCosts
{
public:
    /// Lohn je Arbeitsminute. Ohne Bevölkerung (rttr:SetPopulation) immer 1: Dann zählt nur die Arbeit
    Worth GetWage() const { return wage_ / WAGE_SCALE; }
    /// Lebenskosten eines Siedlers je Minute: die Untergrenze des Lohns
    Worth GetLivingCosts() const { return living_; }
    /// Davon nur die Waren (Nahrung, Wasser, Wärme), ohne das Bett: so viel, wie es davon zu kaufen gibt
    Worth GetGoodsPerSettler() const { return goodsPerSettler_; }
    /// Was ein Siedler je Minute braucht, zum normalen Preis
    Worth GetNormalGoodsPerSettler() const { return normalGoodsPerSettler_; }
    /// Ertrag der Gebäude je Minute in Millionsteln ihres Werts
    int64_t GetYield() const { return yield_; }
    /// Was ein Gebäude mit diesem Wert je Minute einbringen muss
    Worth GetYieldOf(Worth value) const { return value * yield_ / YIELD_UNIT; }

    /// Arbeitszeit aller Leute eines Gebäudes für jede Minute, in der es herstellt, in Tausendsteln: der Arbeiter und
    /// seine Träger, mit dem Holen der Waren und den Pausen. Beispiel: 1 Arbeiter und 1 Träger, auf 10 Minuten Arbeit
    /// kommen 1 Minute Holen und 1,5 Minuten Pause: 2500
    unsigned GetLabour(BuildingType bld) const { return labour_[bld]; }
    /// Was eine Minute kostet, in der ein Gebäude nach diesem Rezept herstellt (Nummer in EconomyGraph::GetRecipes):
    /// Lohn, Ertrag des Gebäudes und seines Bodens, bei Holzfällern auch die Förster
    Worth GetMinuteCost(unsigned recipe) const { return recipe < minuteCosts_.size() ? minuteCosts_[recipe] : 0; }
    /// Davon der Lohn
    Worth GetMinuteWage(const BuildingType bld) const { return GetWage() * static_cast<Worth>(labour_[bld]) / 1000; }

    /// Weg vom Gebäudetyp zum nächsten Lager in Knoten (ohne Gebäude: der Weg der anderen)
    unsigned GetDistance(BuildingType bld) const { return distances_[bld] > 0 ? distances_[bld] : typicalDistance_; }
    /// Was es kostet, 1 Stück der Ware vom Gebäudetyp ins Lager zu bringen
    Worth GetTransportCost(GoodType good, BuildingType from) const { return GetTransportCost(good, GetDistance(from)); }
    Worth GetTransportCost(GoodType good, unsigned distance) const;
    /// Arbeit des Bauarbeiters für so viele Waren und der Weg der Waren zur Baustelle
    Worth GetBuildingWork(const std::vector<std::pair<GoodType, unsigned>>& wares) const;

    /// Neu rechnen, mit den Preisen und Bauplätzen der letzten Rechnung. Zu Beginn gibt es noch keine: Dann läuft es
    /// numFirst-mal hintereinander (round 0 bis numFirst - 1), das erste Mal zählt nur die Arbeit. Ab numFirst nähert
    /// sich der Lohn dem Markt langsam
    void Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                const WareValues& values, const WorkOfTypes& work, const WarehouseDistances& distances, unsigned gf,
                unsigned round, unsigned numFirst);

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    /// Millionstel
    static constexpr int64_t YIELD_UNIT = 1000000;
    /// Der Lohn wird genauer gespeichert, damit er sich langsam ändern kann
    static constexpr Worth WAGE_SCALE = 1000;

    /// Leute, die ein Gebäudetyp beschäftigt, und was er in der Bilanzlänge getan hat
    struct Activity;

    Worth CalcGoodsPerSettler(const GamePlayer& player, const WareValues& values, bool atNormalPrices,
                              unsigned gf) const;
    /// Der Lohn, zu dem es genau so viele besetzte Stellen wie Siedler gibt
    Worth FindMarketWage(const GamePlayer& player, const EconomySnapshot& snapshot, const WareValues& values,
                         const WorkOfTypes& work, const helpers::EnumArray<Activity, BuildingType>& activities) const;

    Worth wage_ = 0, living_ = 0, goodsPerSettler_ = 0, normalGoodsPerSettler_ = 0;
    int64_t yield_ = 0;
    /// Kosten für Volumen 0,01 und 1 Knoten Weg zum Lager, in Millionsteln
    int64_t transportRate_ = 0;
    uint16_t typicalDistance_ = 0;
    helpers::EnumArray<uint32_t, BuildingType> labour_{};
    WarehouseDistances distances_{};
    /// Je Rezept, bei jeder Rechnung neu (nicht gespeichert)
    std::vector<Worth> minuteCosts_;
};

} // namespace civ

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/civ/EconomyGraph.h"
#include "civ/Knowledge.h"
#include "civ/ProductionCosts.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class GamePlayer;
class GameWorldBase;
class SerializedGameData;
struct EconomySnapshot;

namespace civ {

class EconomyForecast;

/// Warenwerte (DESIGN.md „Warenwerte“, Nutzer 2026-12-17, 2026-12-22 und 2026-12-30): Was eine Einheit einer Ware
/// gerade wert ist, auf einer gemeinsamen Skala für alle Waren, Bauplätze, Siedler und Soldaten. Teil der
/// Gesamtverteilung (WareDistribution), also Spielzustand: nur ganze Zahlen, auf jedem Rechner gleich.
///
/// Jede Ware hat ihren eigenen Preis (T109 „Worth neu aufbauen“). Er entsteht wie in der echten Welt in zwei Schritten:
///
/// 1. Normaler Preis (base): alles, was es kostet, 1 Stück herzustellen und ins Lager zu bringen.
///    Verbrauchte Waren und Werkzeuge + Arbeit × Lohn + Ertrag des Gebäudes und seines Bodens + Weg (ProductionCosts)
///    - Mehrere Gebäudetypen stellen sie her: Es zählt der teuerste, der für den Bedarf noch gebraucht wird.
///    - Ein Arbeitsschritt bringt mehrere Waren: Seine Kosten verteilen sich danach, wie sehr jede gebraucht wird.
///      Beispiel: Ein Schaf kostet 3 und bringt 1 Meat und 1 Wool. Meat fehlt (x2), Wool liegt herum (x0.5): Meat
///      trägt 2,4, Wool 0,6. Werden beide gleich gebraucht, trägt jede 1,5.
/// 2. Preis jetzt (price): der normale Preis und die Knappheit.
///    - Fehlt die Ware, zählt das Größere aus „ihre Eingänge sind gerade teuer“ und „sie selbst fehlt“. Beispiel: Iron
///      kostet normal 5, davon 2 für Coal. Coal kostet gerade 10: Iron kostet 13.
///    - Gibt es zu viel davon, sinkt der Preis unter die Kosten.
///    - Nahrung, Wasser und Wärme steigen steiler als andere Waren (Need::priceRise), denn auf sie kann niemand warten.
///    - Ein Eingang ist nie mehr wert, als sein bester Käufer daraus macht.
/// In Tausendstel Arbeitsminuten: 1900 heißt, so viel wert wie 1,9 Minuten durchschnittlicher Arbeit
constexpr Worth WORTH_UNIT = 1000;

/// Knappheit in Tausendsteln (1000: ausgeglichen) und ihre Grenzen (Nutzer, F-119): Ohne Bedarf ist eine Ware fast
/// nichts wert (0,1), aber nicht 0. Gibt es Bedarf und nichts davon, höchstens 10
constexpr unsigned SCARCITY_UNIT = 1000;
constexpr unsigned MIN_SCARCITY = 100;
constexpr unsigned MAX_SCARCITY = 10000;
/// Die Knappheit ist das Mittel der letzten Rechnungen der Gesamtverteilung (6 × 200 GF = 1 Spielminute), damit sie
/// nicht springt
constexpr unsigned SCARCITY_SAMPLES = 6;
/// Das Neuland je Militärgebäude ist das Mittel der letzten so vielen Messungen
constexpr unsigned NEW_LAND_SAMPLES = 5;
/// Abstand der Zählungen der freien Bauplätze in GFs (1 Spielminute)
constexpr unsigned PLACES_INTERVAL = 1200;
/// So viele Soldaten im Lager sind die Reserve (Nutzer, F-97). Sie zählen als Bedarf an Soldaten
constexpr unsigned SOLDIER_RESERVE = 16;
/// Ein Lagerhaus stellt bis zu so vielen Gehilfen bereit: Ein Arbeiter ist diesen Teil eines Lagerhauses wert
constexpr unsigned HELPERS_PER_WAREHOUSE = 100;

/// Ein Gebäude hält an, wenn es so viele Rechnungen hintereinander Verlust macht (60 × 200 GF = 10 Spielminuten)
constexpr unsigned LOSS_ROUNDS = 60;

/// Größe eines Bauplatzes. Ein größerer Bauplatz trägt auch ein kleineres Gebäude (außer der Mine)
enum class PlaceSize : uint8_t
{
    Mine,
    Small,
    Medium,
    Large
};
constexpr auto maxEnumValue(PlaceSize)
{
    return PlaceSize::Large;
}
/// Der Bauplatz, den ein Gebäude mit dieser Bauqualität braucht
PlaceSize getPlaceSize(BuildingQuality quality);

/// Mittel der letzten SCARCITY_SAMPLES Knappheiten
class ScarcityMean
{
public:
    void Add(unsigned scarcity);
    /// Mittel (SCARCITY_UNIT = ausgeglichen). Ohne Messung MIN_SCARCITY
    unsigned Get() const;
    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    std::array<uint16_t, SCARCITY_SAMPLES> samples_{};
    uint8_t num_ = 0, next_ = 0;
};

/// Bedarf ÷ Angebot in Tausendsteln, in den Grenzen MIN_SCARCITY und MAX_SCARCITY. Ohne Bedarf: MIN_SCARCITY
unsigned calcScarcity(int64_t demand, int64_t supply);

/// Um wie viel der Preis bei dieser Knappheit steigt, in Tausendsteln. halfSteps: Hochzahl in halben Schritten.
/// Beispiel: Es fehlt die Hälfte (2000). Mit 2 (hoch 1) kostet eine Ware doppelt so viel, mit 5 (hoch 2,5) 5,7-mal so
/// viel. Unter 1000 (Überschuss) bleibt es bei der Knappheit
unsigned calcPriceRise(unsigned scarcity, unsigned halfSteps);

/// Ein Wert: Grundwert, Knappheit, und beide zusammen
struct ValueEntry
{
    Worth base = 0;
    ScarcityMean scarcity;
    Worth GetWorth() const { return base * scarcity.Get() / SCARCITY_UNIT; }
};

/// Woraus der normale Preis einer Ware besteht
struct PriceParts
{
    /// Verbrauchte Waren und Werkzeuge
    Worth wares = 0;
    /// Arbeit aller Leute des Gebäudes mal Lohn
    Worth work = 0;
    /// Ertrag des Gebäudes und seines Bodens, bei Holz auch die Förster
    Worth building = 0;
    /// Weg ins Lager
    Worth transport = 0;
};

/// Bauplätze je Größe und alle Knoten in einem Gebiet
struct PlaceNodes
{
    /// So viele Gebäude dieser Größe passen gleichzeitig hinein (countPlaces). Ein großer Bauplatz trägt auch ein
    /// kleines Gebäude, er zählt also bei allen drei Größen
    helpers::EnumArray<uint32_t, PlaceSize> places{};
    /// Knoten, auf denen jetzt ein Gebäude dieser Größe stehen kann: So viele Symbole zeigt das Spiel mit der Bauhilfe.
    /// Es sind mehr als places, denn ein Gebäude nimmt seinen Nachbarknoten den Platz
    helpers::EnumArray<uint32_t, PlaceSize> nodes{};
    uint32_t land = 0;
    /// Nur im eigenen Land: Vorkommen, Erze und Plätze für Pflanzen, die es dort gibt (makeSourceCode), sortiert
    std::vector<uint32_t> sources;
};

/// Die Warenwerte eines Spielers
class WareValues
{
public:
    /// Normaler Preis, 0: Es gibt kein Rezept. Auch Saatgut und Setzlinge haben 0: Sie dienen nur dazu, dieselbe
    /// Pflanze wieder zu bekommen
    Worth GetBase(GoodType good) const { return wares_[good].base; }
    /// Knappheit in Tausendsteln (SCARCITY_UNIT = ausgeglichen)
    unsigned GetScarcity(GoodType good) const { return wares_[good].scarcity.Get(); }
    /// Preis jetzt
    Worth GetWorth(GoodType good) const { return prices_[good]; }
    /// Was ein Abnehmer jetzt für 1 Stück bezahlt (T119, Regel 6, Nutzer 2026-12-31). Nimmt er auch andere Waren, ist
    /// sie ihm nur so viel wert wie die billigste davon. Bei mehreren Abnehmern zählt der, der am meisten bezahlt.
    /// Beispiel: 1 Reed kostet 1,9 und 1 Cotton 0,9. Der SpinningMill ist es gleich, was sie bekommt: Für beide bezahlt
    /// sie 0,9. Fehlt ihr die Hälfte, bezahlt sie 1,8, fehlen zwei Drittel, 2,7. Erst dann lohnt sich auch Reed.
    /// Nahrung: für denselben Nutzen. 1 Bread macht so satt wie 2 Fish und ist so viel wert wie 2 Fish. Reicht die
    /// billige Nahrung nicht für alle, bezahlen die Haushalte auch die teurere, die für den Rest nötig ist, denn darauf
    /// kann niemand warten. Dasselbe gilt für Wasser und Wärme
    Worth GetUseWorth(GoodType good) const { return usePrices_[good]; }
    /// Was es heute kostet, 1 Stück herzustellen, mit den Preisen von jetzt. Anders als der Preis jetzt hängt es nicht
    /// davon ab, wie sehr die Ware selbst fehlt. Kein Rezept: 0
    Worth GetCostNow(GoodType good) const { return costsNow_[good]; }
    /// Fertige Gebäude des Spielers können die Ware in den nächsten 10 Minuten herstellen: Sie ist erforscht, und von
    /// jedem Eingang gibt es etwas im Lager oder unterwegs, oder andere fertige Gebäude können es herstellen. Auch
    /// Gebäude, die nur angehalten sind, weil ihre Ware gerade niemand braucht
    bool CanBeMadeNow(GoodType good) const { return canBeMadeNow_[good]; }
    /// So viele Stück (Hundertstel) gibt es in den nächsten 10 Minuten höchstens: im Lager, unterwegs und was die
    /// fertigen Gebäude herstellen könnten, wenn sie nur daran arbeiten
    Worth GetAvailableSoon(GoodType good) const { return availableSoon_[good]; }
    /// Woraus der normale Preis besteht
    const PriceParts& GetPriceParts(GoodType good) const { return parts_[good]; }
    /// Lohn, Ertrag der Gebäude und Kosten der Wege
    const ProductionCosts& GetCosts() const { return costs_; }
    /// Verlust (T109, Regel 9): In den letzten 10 Minuten waren die Waren dieses Rezepts (Nummer in
    /// EconomyGraph::GetRecipes) ununterbrochen weniger wert als die verbrauchten Waren, die Arbeit und der Weg ins
    /// Lager. Beispiel Brewery: 1 Beer ist gerade 1,5 wert, Grain und Water dafür kosten 3. Lohnt es sich wieder, ist
    /// es sofort vorbei. Es zählt, was ein Abnehmer bezahlt (GetUseWorth): Machen andere für denselben Nutzen etwas
    /// Billigeres, lohnt sich die teure Ware nicht. Das gilt auch, wenn sie fehlt und niemand sonst sie herstellt
    /// (T119, Regel 7: „Kein Gewinn, keine Herstellung“). Nie Verlust: Wissensmedien, Gebäude in ihrer Anlaufzeit, und
    /// Werkzeuge und Transportmittel, die jemand braucht: Er spart damit mehr, als sie kosten (ToolChooser).
    /// Ein Gebäude, das zwischen mehreren Waren wählt: Hier machen alle Verlust
    bool IsMakingLoss(unsigned recipe) const
    {
        return recipe < lossRounds_.size() && lossRounds_[recipe] >= LOSS_ROUNDS;
    }
    /// Dasselbe für eine der Waren, zwischen denen das Gebäude wählt (Nummer in civai::Recipe::outputs)
    bool IsMakingLoss(unsigned recipe, unsigned output) const
    {
        return recipe < outputLossRounds_.size() && output < outputLossRounds_[recipe].size()
               && outputLossRounds_[recipe][output] >= LOSS_ROUNDS;
    }
    /// Was eine Stelle in diesem Gebäudetyp je Arbeitsminute einbringt (T100, F-284): der Wert der hergestellten Waren
    /// zum heutigen Preis minus die verbrauchten, durch die Arbeitszeit seiner Leute. Kann das Gebäude mehrere Waren
    /// herstellen, zählt die beste. Was Gebäude herstellen würden, die selbst noch auf ihre Leute warten, zählt dabei
    /// nicht als Angebot: Sonst machte eine neue Fishery den Fisch schon billig, bevor dort jemand arbeitet, und bekäme
    /// deshalb niemanden. Beispiel: Eine Fishery fängt je Minute 0,5 Fish, 1 Fish ist gerade 8 wert: Die Stelle bringt
    /// 4 ein. Gebäude, die nichts herstellen (Wohnhaus, Lager, Militärgebäude, Forester), zählen WORTH_UNIT, so viel
    /// wie der Durchschnitt. Vor der ersten Rechnung alle
    Worth GetJobIncome(BuildingType bld) const { return computed_ ? jobIncomes_[bld] : WORTH_UNIT; }
    /// Plantagen: So viele Tausendstel des Preises zählen für ein weiteres Feld (calcSowingWorth, Nutzer 2027-01-01).
    /// Statt dessen, was die Plantagen in den letzten 10 Minuten geerntet haben, zählt als Angebot, was auf ihren
    /// Feldern steht. Beispiel: Corn fehlt zur Hälfte (x2), aber auf den Feldern steht schon genug für x1: 500. Die
    /// Felder sind abgeerntet und niemand hat neue gesät, es fehlt also bald ganz (x10): 5000
    unsigned GetSowingShare(GoodType good) const { return computed_ ? sowingShares_[good] : SCARCITY_UNIT; }
    /// Werkzeuge und Transportmittel: Jemand braucht sie (findNeededEquipment)
    bool IsEquipmentNeeded(GoodType good) const { return neededEquipment_[good]; }
    /// Der Spieler hat die Ware im Lager oder darf ein Gebäude bauen, das sie herstellt
    bool IsObtainable(GoodType good) const { return obtainable_[good]; }
    /// Wert einer Einheit für einen Abnehmer, der jede der Waren nimmt: die billigste, die der Spieler gezielt
    /// herstellen kann. Beispiel: Auf der Baustelle ist 1 Brett so viel wert wie 1 Stamm. Waren, die kein Gebäude
    /// gezielt herstellt (Thatch kommt immer mit Wheat), zählen erst, wenn es keine andere gibt: Wer mehr davon
    /// braucht, bekommt nicht gleich mehr. Bekommt er keine: die billigste aller
    Worth GetGroupWorth(const std::vector<GoodType>& wares) const;
    /// Dasselbe ohne Knappheit
    Worth GetGroupBase(const std::vector<GoodType>& wares) const;
    /// Baumaterial des Gebäudetyps in Warenwerten: je Eintrag Menge × Wert der Gruppe
    Worth GetCostWorth(BuildingType bld) const;
    /// Was ein fertiges Gebäude gekostet hat: Baumaterial, Arbeit des Bauarbeiters, Weg der Waren und Bauplatz.
    /// atNormalPrices: Das Material zählt mit seinem normalen Preis, sonst mit dem jetzigen
    Worth GetBuildingWorth(BuildingType bld, bool atNormalPrices) const;
    /// Dasselbe ohne Bauplatz
    Worth GetConstructionWorth(BuildingType bld, bool atNormalPrices) const;

    /// Bauplatz: Mehr Bauplätze gibt es nur durch Ausdehnung. Grundwert = Kosten des billigsten erlaubten
    /// Militärgebäudes mit seinen Soldaten ÷ Bauplätze, die sein Neuland im Mittel bringt
    const ValueEntry& GetPlace(PlaceSize size) const { return places_[size]; }
    /// Siedler (Nutzer 2026-12-27: „vergleichbar mit Waren“): was ein neuer Siedler kostet. Was seine Arbeit kostet,
    /// steht im Lohn (GetCosts). Mit Bevölkerung (rttr:SetPopulation): Grundwert = was seine Eltern verbrauchen, bis er
    /// da ist (Nahrung, Wasser, Wärme), und ein Bett. Knappheit = Bedarf ÷ Angebot der nächsten 10 Minuten
    /// (PopulationBalance): offene Stellen ÷ Siedler ohne Arbeit und neue Siedler. Ohne Bevölkerung stellen Lagerhäuser
    /// Gehilfen ohne Waren her: Grundwert = Kosten eines Lagerhauses ÷ HELPERS_PER_WAREHOUSE
    const ValueEntry& GetWorker() const { return worker_; }
    /// Bett, der Wohnraum für einen Siedler (Nutzer 2026-12-27). Grundwert = Baukosten und Bauplatz des billigsten
    /// Wohnhauses, das der Spieler bauen darf, ÷ seine Betten. Knappheit = Siedler ohne Bett und neue Siedler der
    /// nächsten 10 Minuten ÷ freie Betten und Betten im Bau. Ohne Bevölkerung 0
    const ValueEntry& GetBed() const { return bed_; }
    /// Soldat: 1 Siedler (nur seine Nahrung: Soldaten brauchen kein Bett) und die Waren der Rekrutierung
    const ValueEntry& GetSoldier() const { return soldier_; }
    /// So viele Gebäude dieser Größe passen gleichzeitig ins eigene Land
    unsigned GetFreePlaces(PlaceSize size) const { return own_.places[size]; }
    /// So viele Gebäude dieser Größe sollen gebaut werden und passen nicht ins eigene Land: Baustellen und so viele,
    /// wie in den letzten 10 Minuten fertig wurden, minus GetFreePlaces
    unsigned GetMissingPlaces(PlaceSize size) const
    {
        return placesNeeded_[size] > own_.places[size] ? placesNeeded_[size] - own_.places[size] : 0u;
    }
    /// Knoten des eigenen Landes, auf denen jetzt ein Gebäude dieser Größe stehen kann (die Symbole der Bauhilfe)
    unsigned GetPlaceNodes(PlaceSize size) const { return own_.nodes[size]; }
    /// Kleine Bauplätze je 1000 Knoten des eigenen Landes
    unsigned GetPlaceDensity() const;
    /// Knoten Neuland, die ein Militärgebäude im Mittel bringt (gemessen, vorher aus seinem Radius)
    unsigned GetNewLandPerMilitaryBuilding() const { return newLand_; }
    bool ArePlacesCounted() const { return placesCounted_; }
    /// Die Werte wurden mindestens einmal gerechnet (vorher sind alle 0)
    bool IsComputed() const { return computed_; }
    /// Bedarf ÷ Angebot einer Gruppe (Nummer in DistributionData::groups) in Tausendsteln, gemittelt wie bei den Waren:
    /// der Abnehmer, dem von der Gruppe am meisten fehlt. Nimmt gerade niemand die Gruppe: wie die Ware der Gruppe, von
    /// der am wenigsten fehlt. Beispiel: 20 CopperAxe liegen im Lager: Axe fehlt niemandem, auch ohne IronAxe
    unsigned GetGroupScarcity(unsigned group) const
    {
        return group < groups_.size() ? groups_[group].Get() : MIN_SCARCITY;
    }

    /// Neue Zählung der Bauplätze: im eigenen Land und im Land ohne Besitzer
    void SetPlaces(const GamePlayer& player, const PlaceNodes& own, const PlaceNodes& unowned);
    /// Mittlere Wege der Gebäudetypen zum nächsten Lager
    void SetDistances(const WarehouseDistances& distances) { distances_ = distances; }
    /// Alle Werte neu rechnen (mit jeder Rechnung der Gesamtverteilung)
    void Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                unsigned gf);

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    /// Die billigste Ware nach GetGroupWorth
    template<class T_GetValue>
    Worth GetCheapestOf(const std::vector<GoodType>& wares, const T_GetValue& getValue) const;
    /// Normale Preise und Preise jetzt. Sie hängen über ihre Eingänge voneinander ab (WareValues.cpp)
    class PriceCalculation;
    void UpdateScarcities(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot);
    void UpdatePlacesAndPeople(const GamePlayer& player, const EconomySnapshot& snapshot, unsigned gf);

    ProductionCosts costs_;
    /// Vor jeder Rechnung neu bestimmt (nicht gespeichert)
    WarehouseDistances distances_{};
    helpers::EnumArray<ValueEntry, GoodType> wares_;
    /// Preis jetzt, für die Ware selbst und für den Abnehmer, der am meisten bezahlt
    helpers::EnumArray<Worth, GoodType> prices_{}, usePrices_{};
    helpers::EnumArray<Worth, GoodType> costsNow_{};
    helpers::EnumArray<bool, GoodType> canBeMadeNow_{};
    helpers::EnumArray<Worth, GoodType> availableSoon_{};
    helpers::EnumArray<PriceParts, GoodType> parts_{};
    /// So viele Mal so viel wie normal ist sie wegen ihrer Knappheit wert. Bei Waren, ohne die jemand stirbt, mehr als
    /// die Knappheit
    helpers::EnumArray<ScarcityMean, GoodType> urgencies_;
    /// Mittel der Knappheit über 10 Minuten in Tausendsteln: Danach verteilen sich die Kosten eines Arbeitsschritts auf
    /// seine Waren. Langsamer als die Knappheit selbst, damit die normalen Preise nicht springen
    helpers::EnumArray<uint16_t, GoodType> costShares_{};
    /// So viele Tausendstel des Preises zählen für die Stellen: mehr als 1000, wenn ein Teil des Angebots aus Gebäuden
    /// kommt, die noch auf ihre Leute warten (bei jeder Rechnung neu, nicht gespeichert)
    helpers::EnumArray<unsigned, GoodType> openPriceRise_{};
    helpers::EnumArray<uint32_t, GoodType> sowingShares_{};
    /// Ein Abnehmer, der jede dieser Waren nimmt, und wie sehr sie ihm fehlen, in Tausendsteln der Knappheit der Ware:
    /// 1000 beim Abnehmer, dem sie am meisten fehlt
    struct Buyer
    {
        std::vector<GoodType> wares;
        unsigned share = 0;
    };
    /// Bei jeder Rechnung neu (nicht gespeichert)
    helpers::EnumArray<std::vector<Buyer>, GoodType> buyers_;
    helpers::EnumArray<bool, GoodType> obtainable_{};
    /// Ein Gebäude stellt die Ware gezielt her. Die anderen kommen immer nur zusammen mit einer solchen
    helpers::EnumArray<bool, GoodType> canBeOrdered_{};
    /// Bei jeder Rechnung neu (nicht gespeichert)
    helpers::EnumArray<bool, GoodType> neededEquipment_{};
    /// Je Rezept: Rechnungen hintereinander mit Verlust, höchstens LOSS_ROUNDS. Dasselbe je Ware in outputs
    std::vector<uint8_t> lossRounds_;
    std::vector<std::vector<uint8_t>> outputLossRounds_;
    /// Je Gebäudetyp, was eine Stelle dort je Arbeitsminute einbringt
    helpers::EnumArray<Worth, BuildingType> jobIncomes_{};
    helpers::EnumArray<ValueEntry, PlaceSize> places_;
    ValueEntry worker_, bed_, soldier_;
    /// Je Gruppe (DistributionData::groups)
    std::vector<ScarcityMean> groups_;

    PlaceNodes own_, unowned_;
    helpers::EnumArray<uint32_t, PlaceSize> placesNeeded_{};
    bool placesCounted_ = false, computed_ = false;
    /// Besetzte Militärgebäude bei der letzten Zählung und die Messungen des Neulands je Militärgebäude
    uint32_t numMilitary_ = 0;
    std::vector<uint32_t> newLandSamples_;
    uint32_t newLand_ = 0;
};

/// Waren, nach deren Bedarf und Angebot in der Bilanzlänge sich die Knappheit richtet, in Hundertsteln
struct DemandGroup
{
    std::vector<GoodType> wares;
    int64_t demand = 0, supply = 0;
    /// Von supply der Teil aus Gebäuden, die noch auf ihre Leute warten (ForecastStatus::openProduction)
    int64_t openSupply = 0;
    /// Um so viel ändert sich supply, wenn die Felder der Plantagen zählen statt ihrer letzten Ernten
    /// (ForecastStatus::fieldChange)
    int64_t fieldChange = 0;
    unsigned GetScarcity() const { return calcScarcity(demand, supply); }
    /// So knapp ist es mit dem, was auf den Feldern steht
    unsigned GetScarcityWithFields() const { return calcScarcity(demand, supply + fieldChange); }
    /// So knapp bliebe es, wenn dort niemand anfinge
    unsigned GetScarcityWithoutOpen() const { return calcScarcity(demand, supply - openSupply); }
};
/// Bedarf und Angebot nach Abnehmern, zuerst Waren allein, dann Gruppen. Eine Ware ist so knapp wie die knappste davon,
/// zu der sie gehört:
/// - Waren, die ein Abnehmer gleich gern nimmt und gerade anfragt, sind eine Gruppe. Fragt niemand eine Ware an, die in
///   der letzten Bilanzlänge verbraucht wurde, zählt die Gruppe dessen, der sie verbraucht hat.
/// - Eine Ware allein zählt nur mit dem Bedarf der Abnehmer, die genau sie nehmen (Nutzer, 2026-12-25). Beispiel:
///   Baustellen haben 29 Cobblestones verbaut, 2 liegen noch da, dazu 43 Limestone. Die Baustellen hätten auch
///   Limestone genommen: Cobblestones fehlt nicht. Vorher zählten die 29 für Cobblestones allein, der Wert stand auf
///   x1.7
/// - Waren, die niemand gegen andere tauscht, zählen allein mit ihrem ganzen Bedarf. Ein Werkzeug fragt nur der
///   Platz an, an dem es sich am meisten lohnt (ToolChooser)
/// - Waren der Rekrutierung (Beer, Waffen, Schilde): Was die freien Soldatenplätze brauchen, steht im geplanten Bedarf
///   (getForecastExtra)
std::vector<DemandGroup> calcDemandGroups(const GamePlayer& player, const EconomyForecast& forecast,
                                          const EconomySnapshot& snapshot);

/// Werkzeuge und Transportmittel, die jemand braucht (Nutzer 2026-12-31: „Wenn Werkzeuge nicht gebraucht werden, dann
/// müssen sie nicht produziert werden.“ und „Es muss sich lohnen das Werkzeug herzustellen.“): An so vielen Plätzen
/// lohnt sich genau dieses am meisten (ToolChooser), und so viele liegen nicht im Lager und sind nicht auf dem Weg
/// dorthin. Es zählen leere Plätze, Plätze neuer Gebäude und die, die in den nächsten 10 Minuten Ersatz bestellen.
/// Beispiel: In 10 Minuten gehen 5 ClayMold kaputt, 1 liegt im Lager: ClayMold ist gebraucht. Liegen 5 da, nicht mehr
helpers::EnumArray<bool, GoodType> findNeededEquipment(const EconomyForecast& forecast);

/// Bedarf und Angebot an Wissenspunkten je Art (F-157, Nutzer 2026-12-23), in Hundertsteln eines Zehntelpunkts: was der
/// laufenden Forschung fehlt, und was in der Bilanzlänge dazukommt (neue und beförderte Medien, Baustellen).
/// Danach richtet sich die Knappheit der Wissensmedien. Beispiel: 12 LWP fehlen, 4 kommen in 10 Minuten: x3. Nichts
/// fehlt oder keine Forschung: kein Bedarf
struct KnowledgeDemand
{
    int64_t demand = 0, supply = 0;
};
helpers::EnumArray<KnowledgeDemand, KnowledgeType>
calcKnowledgeDemand(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot);

/// Nummer einer Quelle auf der Karte (Vorkommen, Erz oder Pflanze) für PlaceNodes::sources
uint32_t makeSourceCode(const civai::Source& source);
/// Zählt die freien Bauplätze aller Spieler und gibt sie an ihre Gesamtverteilung. Dazu, welche Vorkommen, Erze und
/// Pflanzen es im Land jedes Spielers gibt.
/// Wie viele Gebäude gleichzeitig passen (Fehler bis 2026-12-27: Knoten ÷ 7, das waren viel zu wenige): Es geht Knoten
/// für Knoten durch das Land und stellt überall in Gedanken ein Gebäude hin, wo eines stehen kann und keins der schon
/// gedachten zu nah ist. Nach den Regeln des Spiels liegt zwischen zwei kleinen oder mittleren Gebäuden mindestens ein
/// freier Knoten, zwischen zwei großen mindestens zwei
void countPlaces(GameWorldBase& world);
/// Das billigste Militärgebäude, das der Spieler bauen darf (nach Warenwerten)
std::optional<BuildingType> getCheapestMilitaryBuilding(const GamePlayer& player, const WareValues& values);

} // namespace civ

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/civ/EconomyGraph.h"
#include "civ/Knowledge.h"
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

/// Warenwerte (DESIGN.md „Warenwerte“, Nutzer 2026-12-17 und 2026-12-22): Was eine Einheit einer Ware gerade wert ist,
/// auf einer gemeinsamen Skala für alle Waren, Bauplätze, Arbeiter und Soldaten. Teil der Gesamtverteilung
/// (WareDistribution), also Spielzustand: nur ganze Zahlen, auf jedem Rechner gleich.
///
///   Warenwert = Grundwert × Knappheit
///
/// Grundwert: die Arbeitszeit, die in einer Einheit steckt. Rohstoff: Arbeitszeit eines Gebäudes für 1 Stück.
/// Hergestellte Ware: die Grundwerte der Eingänge, die eigene Arbeitszeit und der Verschleiß der Werkzeuge. Bringt ein
/// Arbeitsschritt mehrere Produkte, verteilen sich seine Kosten gleich auf alle Stücke (F-176, Nutzer 2026-12-24).
/// Beispiel SheepFarm: 1 Schritt kostet 1,15 und bringt ein halbes Sheep und eine halbe SheepWool: beide sind 1,15 wert
/// Knappheit: Bedarf ÷ Angebot in der Bilanzlänge. 1 heißt ausgeglichen, 2 doppelt so viel Bedarf wie Angebot.
/// In Tausendstel Arbeitsminuten: 1900 heißt, ein Gebäude arbeitet 1,9 Minuten für 1 Stück
using Worth = int64_t;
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

/// Ein Wert: Grundwert, Knappheit, und beide zusammen
struct ValueEntry
{
    Worth base = 0;
    ScarcityMean scarcity;
    Worth GetWorth() const { return base * scarcity.Get() / SCARCITY_UNIT; }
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
    /// Grundwert, 0: Es gibt kein Rezept. Auch Saatgut und Setzlinge haben 0: Sie dienen nur dazu, dieselbe Pflanze
    /// wieder zu bekommen
    Worth GetBase(GoodType good) const { return wares_[good].base; }
    /// Knappheit in Tausendsteln (SCARCITY_UNIT = ausgeglichen)
    unsigned GetScarcity(GoodType good) const { return wares_[good].scarcity.Get(); }
    Worth GetWorth(GoodType good) const { return wares_[good].GetWorth(); }
    /// Grundwert für den, der sie braucht: Nimmt der Abnehmer, dem sie am meisten fehlt, auch andere Waren, ist sie ihm
    /// nur so viel wert wie die billigste davon (GetGroupBase), höchstens ihr eigener Grundwert. Beispiel: 1 Reed
    /// kostet 1,9 und 1 Cotton 0,9 Arbeitsminuten. Der SpinningMill ist es gleich, was sie bekommt: Beide sind ihr 0,9
    /// wert. Mit ihren eigenen Grundwerten wählte eine Farm die teurere Pflanze. Werkzeuge: ihr eigener, denn eine
    /// Eisenaxt ist besser als eine Kupferaxt
    Worth GetUseBase(GoodType good) const { return useBase_[good]; }
    /// Dasselbe mal Knappheit
    Worth GetUseWorth(GoodType good) const { return useBase_[good] * GetScarcity(good) / SCARCITY_UNIT; }
    /// Der Spieler hat die Ware im Lager oder darf ein Gebäude bauen, das sie herstellt
    bool IsObtainable(GoodType good) const { return obtainable_[good]; }
    /// Wert einer Einheit für einen Abnehmer, der jede der Waren nimmt: die billigste, die der Spieler gezielt
    /// herstellen kann. Beispiel: Auf der Baustelle ist 1 Brett so viel wert wie 1 Stamm. Waren, die nur nebenbei
    /// entstehen (Thatch beim Weizen), zählen erst, wenn es keine andere gibt: Von ihnen kommt nicht mehr, wenn mehr
    /// gebraucht werden. Bekommt er keine: die billigste aller
    Worth GetGroupWorth(const std::vector<GoodType>& wares) const;
    /// Dasselbe ohne Knappheit
    Worth GetGroupBase(const std::vector<GoodType>& wares) const;
    /// Baukosten des Gebäudetyps in Warenwerten: je Eintrag Menge × Wert der Gruppe
    Worth GetCostWorth(BuildingType bld) const;

    /// Bauplatz: Mehr Bauplätze gibt es nur durch Ausdehnung. Grundwert = Kosten des billigsten erlaubten
    /// Militärgebäudes mit seinen Soldaten ÷ Bauplätze, die sein Neuland im Mittel bringt
    const ValueEntry& GetPlace(PlaceSize size) const { return places_[size]; }
    /// Siedler (Nutzer 2026-12-27: „vergleichbar mit Waren“). Mit Bevölkerung (rttr:SetPopulation): Grundwert = die
    /// Nahrung, die ein neuer Siedler kostet, und ein Bett. Knappheit = Bedarf ÷ Angebot der nächsten 10 Minuten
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
    /// Alle Werte neu rechnen (mit jeder Rechnung der Gesamtverteilung)
    void Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                unsigned gf);

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    /// Die billigste Ware nach GetGroupWorth
    template<class T_GetValue>
    Worth GetCheapestOf(const std::vector<GoodType>& wares, const T_GetValue& getValue) const;
    void UpdateBases(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                     unsigned gf);
    void UpdateScarcities(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot);
    void UpdatePlacesAndPeople(const GamePlayer& player, const EconomySnapshot& snapshot, unsigned gf);

    helpers::EnumArray<ValueEntry, GoodType> wares_;
    helpers::EnumArray<Worth, GoodType> useBase_{};
    helpers::EnumArray<bool, GoodType> obtainable_{};
    /// Ein Gebäude stellt die Ware als erstes Produkt her (nicht nur nebenbei)
    helpers::EnumArray<bool, GoodType> isMainProduct_{};
    helpers::EnumArray<ValueEntry, PlaceSize> places_;
    ValueEntry worker_, bed_, soldier_;
    /// Je Gruppe (DistributionData::groups)
    std::vector<ScarcityMean> groups_;

    PlaceNodes own_, unowned_;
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
    unsigned GetScarcity() const { return calcScarcity(demand, supply); }
};
/// Bedarf und Angebot nach Abnehmern, zuerst Waren allein, dann Gruppen. Eine Ware ist so knapp wie die knappste davon,
/// zu der sie gehört:
/// - Waren, die ein Abnehmer gleich gern nimmt und gerade anfragt, sind eine Gruppe. Fragt niemand eine Ware an, die in
///   der letzten Bilanzlänge verbraucht wurde, zählt die Gruppe dessen, der sie verbraucht hat.
/// - Eine Ware allein zählt nur mit dem Bedarf der Abnehmer, die genau sie nehmen (Nutzer, 2026-12-25). Beispiel:
///   Baustellen haben 29 Cobblestones verbaut, 2 liegen noch da, dazu 43 Limestone. Die Baustellen hätten auch
///   Limestone genommen: Cobblestones fehlt nicht. Vorher zählten die 29 für Cobblestones allein, der Wert stand auf
///   x1.7
/// - Werkzeuge und Waren, die niemand gegen andere tauscht, zählen allein mit ihrem ganzen Bedarf. Eine Eisenaxt ist
///   besser als eine Kupferaxt und fehlt auch dann, wenn genug Kupferäxte daliegen
std::vector<DemandGroup> calcDemandGroups(const GamePlayer& player, const EconomyForecast& forecast);

/// Knappheit der Wissensmedien je Art der Wissenspunkte in Tausendsteln (F-157, Nutzer 2026-12-23): Punkte, die der
/// laufenden Forschung fehlen ÷ Punkte, die in der Bilanzlänge dazukommen (neue und beförderte Medien, Baustellen).
/// Beispiel: 12 LWP fehlen, 4 kommen in 10 Minuten: 3000. Nichts fehlt oder keine Forschung: MIN_SCARCITY
helpers::EnumArray<unsigned, KnowledgeType>
calcKnowledgeScarcities(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot);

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

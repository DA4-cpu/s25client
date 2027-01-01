// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Errand.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
#include "gameData/EffectDesc.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class GamePlayer;
class GameWorld;
class GameWorldBase;
class SerializedGameData;
class Ware;
struct EconomySnapshot;
class noBaseBuilding;
class noFigure;
class noRoadNode;
class nobBaseWarehouse;
class nofVillager;
class noFlag;
class nobMilitary;

namespace civ {

struct Need;

/// Bedarf und Angebot an Siedlern und Betten in den nächsten 10 Minuten, vergleichbar mit einer Ware (Nutzer
/// 2026-12-27: „Siedler sollten richtig in die Verteilung integriert werden“). Die Gesamtverteilung rechnet daraus, wie
/// sehr sie gebraucht werden (WareValues::GetWorker, GetBed), das Fenster zeigt die einzelnen Zahlen
struct PopulationBalance
{
    /// Siedler ohne Arbeit, die jede Arbeit annehmen können
    unsigned freeSettlers = 0;
    /// Offene Stellen: Gebäude und Baustellen, die jetzt jemanden suchen
    unsigned openJobs = 0;
    /// Stellen der Gebäude, die gerade gebaut werden: Dort braucht es jemanden, sobald sie fertig sind
    unsigned siteJobs = 0;
    /// Soldaten, die jetzt rekrutiert werden könnten: Es gibt Plätze für sie und Waffen in den Lagern
    unsigned recruits = 0;
    /// Neue Siedler in den nächsten 10 Minuten, in Hundertsteln: je Behausung mit genug Nahrung die Bewohner mal growth
    unsigned births = 0;
    /// Freie Betten, und Betten der Behausungen, die gerade gebaut werden
    unsigned freeBeds = 0, siteBeds = 0;
    /// Siedler ohne Zuhause und solche, für die es in ihrem Haus kein Bett gibt
    unsigned withoutBed = 0;

    /// Alles in Hundertsteln. Beispiel: 6 offene Stellen, 2 auf Baustellen, 3 Siedler ohne Arbeit und 1 neuer:
    /// 8 ÷ 4, Siedler werden doppelt so sehr gebraucht, wie es sie gibt (x2.0)
    int64_t GetSettlersNeeded() const { return (int64_t(openJobs) + siteJobs + recruits) * 100; }
    int64_t GetSettlersAvailable() const { return int64_t(freeSettlers) * 100 + births; }
    /// Jeder neue Siedler braucht ein Bett
    int64_t GetBedsNeeded() const { return int64_t(withoutBed) * 100 + births; }
    int64_t GetBedsAvailable() const { return (int64_t(freeBeds) + siteBeds) * 100; }
};

/// Zivilisationsmodus mit rttr:SetPopulation (T18 „Wohnhäuser“): Siedler wohnen in Behausungen und haben Bedürfnisse.
/// Ohne den Modus oder ohne rttr:SetPopulation leben sie wie im Original in den Lagern
bool usesPopulation(const GameWorldBase& world);

/// Klima an diesem Ort, alles andere ist erfüllt: Was brauchte ein Haus hier? Karten ohne Klima: Temperatur und
/// Feuchtigkeit 50, Höhe 0
MeasureValues getMeasuresAt(const GameWorldBase& world, MapPoint pt);

/// Ein Bedürfnis einer Behausung. Mengen in Teilen einer Einheit (Population::UNIT)
struct NeedState
{
    static constexpr unsigned NUM_SLICES = 10;

    /// Vorrat einer Ware zu Hause und was die Abholer gerade davon bringen. Jede Ware zählt einzeln, weil sie nur ihre
    /// eigenen Plätze füllt (Nutzer 2026-12-27). GoodType::Nothing: am Ufer getrunken oder beim Einzug mitgebracht, das
    /// füllt alle Plätze
    struct WareStock
    {
        GoodType ware = GoodType::Nothing;
        uint32_t stock = 0, incoming = 0;
    };
    std::vector<WareStock> wares;
    /// Bedarf je Siedler in 10 Minuten (Zehntausendstel) und nötige Plätze (Tausendstel) an diesem Ort, bei der letzten
    /// Rechnung aus den Kurven gelesen
    unsigned amount = 0;
    int slots = 1000;
    /// Gebraucht und erfüllt in jeder der letzten 10 Minuten
    std::array<uint32_t, NUM_SLICES> needed{}, used{};

    /// Erfüllung in den letzten 10 Minuten: erfüllt ÷ gebraucht in Prozent. Noch nichts gemessen: 100
    unsigned GetFulfilment() const;
    uint32_t GetStock() const;
    uint32_t GetIncoming() const;
    WareStock& GetWare(GoodType ware);
    /// Nichts, wenn es davon nichts gibt und nichts kommt
    const WareStock* FindWare(GoodType ware) const;
};

/// Welche Waren nimmt ein Haushalt, der so viele Plätze füllen muss? filled: Plätze, die jede füllen würde. Er nimmt so
/// viele, dass alle gefüllt sind, und davon die Auswahl mit den wenigsten überzähligen. Beispiel: 2 Plätze nötig, Waren
/// mit 1,5, 1 und 1: die beiden mit 1. Zurück kommen ihre Nummern
std::vector<unsigned> chooseSlotWares(const std::vector<int>& filled, int neededSlots);

/// Fußweg von jedem Knoten der Karte zum nächsten Süßwasserufer, höchstens maxDistance. NO_SHORE: keins so nah
constexpr unsigned NO_SHORE = 255;
std::vector<uint8_t> getShoreDistances(const GameWorldBase& world, unsigned maxDistance);

/// Behausung: ein Gebäude mit Betten (Wohnhaus, Arbeitsgebäude, Hauptquartier) und alle, die dort wohnen. Auch ein
/// Militärgebäude oder Lager ohne Betten mit seinen Soldaten (Population::GetGarrisons): Sie sind keine Siedler, haben
/// aber dieselben Bedürfnisse. Die Soldaten des Hauptquartiers gehören zu dessen Haushalt
struct Dwelling
{
    noBaseBuilding* building = nullptr;
    /// Nummern in Content::GetEstates
    unsigned estate = 0;
    /// Bewohner ohne Arbeit, je Beruf. Beim Hauptquartier stehen sie in seinem Inventar. Wer gerade etwas für den
    /// Haushalt holt, zählt mit (Population::GetNumAvailable)
    std::vector<std::pair<Job, unsigned>> idle;
    /// Bewohner als Figur: Sie arbeiten oder sind unterwegs
    std::vector<noFigure*> away;
    /// In der Reihenfolge von Estate::needs
    std::vector<NeedState> needs;
    /// Wer gerade etwas für den Haushalt holt oder hier seine Pause macht (T107 „Pendeln“). Diese Figuren zählen nicht
    /// als eigene Siedler: Sie stehen schon in idle oder als Arbeiter in away
    std::vector<nofVillager*> fetchers;
    /// Neue Siedler (über 0) oder Tote (unter 0), angespart in Teilen eines Siedlers (Population::UNIT)
    int32_t change = 0;
    /// Zufriedenheit und Arbeitstempo der Bewohner in Prozent bei der letzten Rechnung
    unsigned satisfaction = 100, workSpeed = 100;

    /// Weg vom Gebäude zum nächsten Süßwasser und zurück (der erste Schritt führt zur Fahne)
    std::vector<Direction> waterRoute;
    /// Ab diesem GF wird wieder nach Wasser gesucht (keins in Reichweite oder Weg versperrt)
    unsigned nextWaterSearchGF = 0;
    bool isWaterKnown = false;

    nobBaseWarehouse* GetWarehouse() const;
    nobMilitary* GetMilitary() const;
    /// Hier wohnen Siedler. False: Nur Soldaten (Population::GetGarrisons)
    bool HasBeds() const;
    /// Bewohner ohne Arbeit mit diesem Beruf
    unsigned GetNumIdle(Job job) const;
    unsigned GetNumIdle() const;
    unsigned GetNumResidents() const { return GetNumIdle() + static_cast<unsigned>(away.size()); }
    /// Alle Soldaten, die zu diesem Militärgebäude oder Lager gehören, auch auf dem Weg dorthin und im Angriff: Jeder
    /// Soldat braucht Nahrung, egal wo er ist, und isst aus dem Vorrat seines Gebäudes (Nutzer 2026-12-30)
    unsigned GetNumSoldiers() const;
    /// Verbraucher in Hundertsteln eines Siedlers: Jeder Bewohner zählt 100, ein Soldat soldierShare. Beispiel: 6
    /// Soldaten mit 1: 600
    uint64_t GetConsumers() const;
};

/// Die Bevölkerung eines Spielers (T18 „Wohnhäuser“, Konzept des Nutzers vom 24. bis 26.12.2026):
/// - Jeder Siedler (alle außer Soldaten) wohnt in einer Behausung. Ohne Arbeit wartet er dort, nicht im Lager.
/// - Die Behausung bestimmt den Stand, der Stand Bedürfnisse, erlaubte Berufe und Anteil bei der Verteilung.
/// - Die Erfüllung der Bedürfnisse ergibt nach ihrem Gewicht die Zufriedenheit, sie bestimmt das Arbeitstempo.
/// - Ein Bedürfnis hat Effekte (rttr:AddEffect), wie stark sie wirken, sagen Kurven (T94, Nutzer 2026-12-27).
/// - Der Effekt „population“ ist ein Faktor: Aus N Bewohnern werden in 10 Minuten N mal Faktor. Über 1 kommen neue
///   Siedler, unter 1 sterben welche. Die Faktoren aller Bedürfnisse werden malgenommen (Nutzer 2026-12-30).
/// - Arbeitslose und Siedler ohne Bett bremsen nur das Wachstum über 1 und töten nie (Nutzer 2026-12-30).
/// - Pendeln (T107, Nutzer 2026-12-30): Arbeiter gehen regelmäßig nach Hause (nofVillager). Die Betten werden alle 10
///   Minuten so verteilt, dass alle zusammen möglichst wenig laufen, bei jedem Spieler zu einer anderen Zeit.
/// - Soldaten wohnen in ihrem Militärgebäude und dürfen es nicht verlassen. Sie haben die Bedürfnisse ihres Standes
///   (rttr:SetPopulation, soldiers). Lagerträger bringen ihnen die Waren, gibt es kein Water, bringen Siedler es vom
///   Ufer. Sie vermehren sich nicht und sterben wie Siedler, auch der letzte eines Gebäudes. Soldaten in einem Lager
///   essen aus dessen Waren. Reicht es im Hauptquartier nicht, sterben zuerst Siedler ohne Arbeit, dann Soldaten, dann
///   alle anderen (Nutzer 2027-01-01).
/// Wer eine Ware bekommt, entscheidet die Inputverteilung: Die Haushalte eines Standes sind je Bedürfnis ein Abnehmer
class Population
{
public:
    /// Abstand zweier Rechnungen in GFs (120-mal in 10 Minuten)
    static constexpr unsigned INTERVAL = 100;
    static constexpr unsigned STEPS_PER_10_MINUTES = 120;
    /// Eine Einheit eines Bedürfnisses und ein Siedler in Teilen: Je Rechnung braucht ein Siedler genau so viele
    /// Teile, wie er Zehntausendstel in 10 Minuten braucht
    static constexpr uint32_t UNIT = 10000 * STEPS_PER_10_MINUTES;

    Population(GameWorld& world, unsigned playerId);
    /// Nur beim Anlegen der Spieler, solange noch niemand irgendwo wohnt
    Population(const Population& other);
    Population& operator=(const Population&) = delete;
    ~Population();

    /// Eine Rechnung, wenn sie fällig ist. Jedes Lager ruft es regelmäßig auf
    void Run(unsigned gf);
    /// Neues Spiel: Zahl der ersten Siedler (0: sehr wenige Startwaren ... 3: viele)
    void StartGame(unsigned startWares);

    void AddBuilding(noBaseBuilding& building);
    /// Die Behausung ist zerstört: Wer zu Hause war, flieht. Alle anderen bekommen ein neues Zuhause
    void RemoveBuilding(noBaseBuilding& building);

    const std::vector<std::unique_ptr<Dwelling>>& GetDwellings() const { return dwellings_; }
    const Dwelling* GetDwelling(const noBaseBuilding& building) const;
    /// Militärgebäude und Lager ohne Betten mit Soldaten, die Bedürfnisse haben
    const std::vector<std::unique_ptr<Dwelling>>& GetGarrisons() const { return garrisons_; }
    const Dwelling* GetGarrison(const noBaseBuilding& building) const;
    unsigned GetNumBeds(const Dwelling& dwelling) const;
    unsigned GetNumFreeBeds(const Dwelling& dwelling) const;
    /// Summe aller Betten
    unsigned GetNumBeds() const;
    /// Siedler mit einem Zuhause und solche ohne
    unsigned GetNumSettlers() const;
    unsigned GetNumHomeless() const { return static_cast<unsigned>(homeless_.size()); }
    /// Siedler ohne Arbeit
    unsigned GetNumIdle() const;
    unsigned GetNumIdle(Job job) const;
    /// Siedler ohne Arbeit, die jeden anderen Beruf ergreifen können: alle ohne Beruf und wer als Bauarbeiter,
    /// Planierer usw. nicht gebraucht wird (ein paar davon zählen nicht)
    unsigned GetNumFree() const;

    /// Schickt einen Siedler zur Arbeit an das Ziel (Gebäude oder Fahne): zuerst einen mit diesem Beruf, sonst einen
    /// ohne Beruf, sonst jemanden mit einem anderen Beruf, der gerade nichts zu tun hat (sein altes Werkzeug kommt ins
    /// nächste Lager), dazu das nötige Werkzeug aus einem Lager. Nur wessen Stand den Beruf erlaubt; gibt es keinen,
    /// zieht einer in ein freies Bett eines Hauses, dessen Stand ihn erlaubt. False: Es gibt niemanden
    bool SendWorker(Job job, noRoadNode& goal);
    /// Schickt so viele Rekruten in dieses Lager. Zurück kommt, wie viele es gab. Wer im Lager selbst wohnt, zählt mit
    /// und ist sofort da
    unsigned SendRecruits(nobBaseWarehouse& warehouse, unsigned count);
    /// Jemand kann Rekrut werden: ein Siedler ohne Beruf und Arbeit. Gibt es keinen, legt jemand sein Werkzeug weg, der
    /// als Bauarbeiter, Planierer usw. nicht gebraucht wird. False: Niemand ist frei
    bool PrepareRecruit();
    /// So viele Rekruten sind auf dem Weg in dieses Lager
    unsigned CountRecruitsComing(const nobBaseWarehouse& warehouse) const;
    /// Entschieden (Nutzer 24.12.): Soldaten gibt es nur so viele wie Plätze: in jedem besetzten Militärgebäude so
    /// viele, wie hineinpassen, im Hauptquartier so viele, wie dort zu Beginn waren
    unsigned GetNumSoldierPlaces() const;
    /// Soldaten des Spielers
    unsigned GetNumSoldiers() const;

    /// Wohin geht dieser Siedler von diesem Knoten aus? Nach Hause, sonst in die nächste Behausung mit einem freien
    /// Bett, sonst in die nächste überhaupt. nullptr: Es führt kein Weg zu einer
    noBaseBuilding* FindHomeFor(const noFigure& figure, const noRoadNode& start) const;
    /// Dieser Siedler wohnt ab jetzt hier
    void SetHome(noFigure& figure, const noBaseBuilding& building);
    /// Pendeln (T107, Nutzer 2026-12-30): Der Arbeiter geht für eine Pause nach Hause. Zurück kommt die Figur, die für
    /// ihn unterwegs ist. nullptr: Er hat kein Zuhause, oder keine Straße führt dorthin
    nofVillager* StartBreak(noFigure& worker, noBaseBuilding& workplace);
    /// Er ist zurück an der Arbeit oder kommt nicht zurück
    void BreakOver(nofVillager& villager);
    /// Ein Arbeiter hat sich zu Hause ausgeruht: Was holt er für den Haushalt? Nichts: Es fehlt nichts, es gibt nichts,
    /// oder die Bewohner ohne Arbeit schaffen es allein. Beispiel: Im Hauptquartier wohnen 68 mit und 2 ohne Arbeit,
    /// die 2 können nicht für 70 Wasser holen: Reicht es keine 5 Minuten mehr, geht er auch
    std::optional<Errand> TakeErrand(const nofVillager& villager);
    /// Bewohner ohne Arbeit, die zu Hause sind und nicht gerade etwas holen
    unsigned GetNumAvailable(const Dwelling& dwelling, Job job) const;
    unsigned GetNumAvailable(const Dwelling& dwelling) const;
    unsigned GetNumAvailable(Job job) const;
    /// Ein Siedler kommt nach Hause und hat keine Arbeit (nicht beim Hauptquartier, dort kommt er ins Inventar)
    void ComesHome(noBaseBuilding& building, std::unique_ptr<noFigure> figure);
    /// Diese Figur gibt es nicht mehr oder sie steht ab jetzt für niemanden mehr
    void SettlerGone(noFigure& figure);
    /// Ein Siedler, der noch kein Zuhause hat (Flüchtling, Bauarbeiter einer Expedition)
    void AddHomeless(noFigure& figure);
    /// Der Siedler ist ab jetzt diese Figur
    void ReplaceFigure(noFigure& oldFigure, noFigure& newFigure);

    /// Tempo seiner Arbeit in Prozent nach der Zufriedenheit in seinem Zuhause
    unsigned GetWorkSpeed(const noFigure& worker) const;

    /// Bedarf der Haushalte eines Standes an den Waren eines Bedürfnisses
    struct Demand
    {
        /// Nummern in Content::GetEstates und Content::GetNeeds
        unsigned estate = 0, need = 0;
        /// Einheiten des Bedürfnisses in den nächsten 10 Minuten (Hundertstel)
        unsigned amount = 0;
        /// So viele davon kann eine Ware decken, die 1 Platz füllt. Beispiel: 10 Einheiten, überall 2 Plätze: 5
        unsigned perSlot = 0;
        /// Bewohner aller Behausungen des Standes
        unsigned residents = 0;
    };
    /// Je Stand und Bedürfnis. Was die Bewohner am Ufer trinken können, zählt nicht
    std::vector<Demand> GetDemand() const;
    /// Siedler und Betten der nächsten 10 Minuten
    PopulationBalance CalcBalance(const EconomySnapshot& snapshot) const;
    /// Anteil der Siedler ohne Arbeit in Prozent, Mittel der letzten 10 Minuten. Zu Beginn zählen die Minuten vor dem
    /// Spiel mit 0 %, damit nicht alle unzufrieden sind, bevor es überhaupt Arbeit gibt
    unsigned GetUnemployment() const;
    /// Siedler ohne Bett in Prozent aller Siedler: ohne Zuhause oder in einem zu vollen Haus
    unsigned GetHomelessPercent() const;
    /// Effekte, die in allen Behausungen gelten (rttr:SetPopulation): So viele Prozentpunkte Zufriedenheit kosten sie
    /// gerade jede, zum Beispiel wegen der Arbeitslosen
    unsigned GetSatisfactionPenalty() const;
    /// Mittel über alle Behausungen des Standes (nichts: aller Stände), nach Bewohnern gewichtet. Nichts: niemand
    std::optional<unsigned> GetFulfilment(unsigned need, std::optional<unsigned> estate) const;
    std::optional<unsigned> GetSatisfaction(std::optional<unsigned> estate) const;
    /// Seit Beginn: neue Siedler und Tote je Bedürfnis
    unsigned GetNumBorn() const { return numBorn_; }
    unsigned GetNumDead(unsigned need) const { return numDead_[need]; }
    /// Davon Soldaten, alle Bedürfnisse zusammen
    unsigned GetNumDeadSoldiers() const { return numDeadSoldiers_; }

    /// Temperatur am Gebäude (0 bis 100). Karte ohne Klima: 50
    unsigned GetTemperature(const noBaseBuilding& building) const;
    /// Bedarf je Siedler in 10 Minuten an diesem Ort (Zehntausendstel), nötige Plätze (Tausendstel)
    unsigned GetAmountPerSettler(const Dwelling& dwelling, unsigned needIdx) const;
    int GetNeededSlots(const Dwelling& dwelling, unsigned needIdx) const;
    /// Messwerte dieser Behausung für die Kurven. needIdx: Nummer in Dwelling::needs für die Erfüllung
    MeasureValues GetMeasures(const Dwelling& dwelling, std::optional<unsigned> needIdx = std::nullopt) const;
    /// Was im ganzen Land gleich ist: Arbeitslose und Siedler ohne Bett, alles andere ist erfüllt
    MeasureValues GetLandMeasures() const;
    /// Aus N Bewohnern werden in 10 Minuten N mal so viele (Tausendstel). Beispiel: Nahrung 1,2 und Wärme 0,5 ergeben
    /// 0,6
    int GetPopulationFactor(const Dwelling& dwelling) const;
    /// Woraus sich der Faktor zusammensetzt: Name und Tausendstel je Bedürfnis und je Effekt, nur was nicht 1 ist
    struct FactorPart
    {
        std::string title;
        int factor = 1000;
        /// Wirkt nur auf das Wachstum über 1
        bool isBrake = false;
    };
    std::vector<FactorPart> GetFactorParts(const Dwelling& dwelling) const;
    /// Weg zum Wasser in Knoten. Nichts: keins in Reichweite (oder noch nicht gesucht)
    std::optional<unsigned> GetWaterDistance(const Dwelling& dwelling) const;
    /// Weg über Straßen zum nächsten Lager in Knoten. Nichts: keins in Reichweite. Von dort holt der Haushalt Waren
    std::optional<unsigned> GetStoreDistance(const Dwelling& dwelling) const;
    /// So viele Bewohner ohne Arbeit gehen zugleich los: die Hälfte. Die anderen sind da, wenn es Arbeit gibt
    unsigned GetMaxFetchers(const Dwelling& dwelling) const;
    /// GFs bis zum nächsten neuen Siedler und bis zum nächsten Toten. Nichts: Es kommt keiner, es stirbt keiner
    std::optional<unsigned> GetGFsToNextSettler(const Dwelling& dwelling) const;
    std::optional<unsigned> GetGFsToNextDeath(const Dwelling& dwelling) const;

    /// Eigene Ware zuerst: Wohnt in diesem Gebäude jemand, der sein neues Produkt braucht und nehmen darf, bleibt es
    /// gleich zu Hause. Beispiel: Der Fisch der Fishery. True: Es ist verbraucht und kommt nicht an die Fahne
    bool KeepOwnProduct(const noBaseBuilding& building, GoodType good);
    /// Der Abholer ist im Lager oder an der Fahne und nimmt die Waren (was es dort nicht mehr gibt, fällt aus der
    /// Liste). Die leeren Eimer gibt er im Lager zurück
    void FetcherTakesWares(const nofVillager& villager, std::vector<GoodType>& wares);
    /// Der Abholer kommt nicht zu den Waren und geht ohne sie heim: Andere dürfen sie wieder nehmen
    void FetcherWithoutWares(const nofVillager& villager, const Errand& errand);
    /// Der Abholer ist zurück und bringt das mit
    void FetcherBack(nofVillager& villager);
    /// Der Abholer kommt nicht zurück
    void FetcherLost(nofVillager& villager);

    /// Im Militärgebäude oder bei den Soldaten eines Lagers kommt eine Ware an, oder sie kommt doch nicht
    void GarrisonGotWare(const noBaseBuilding& building, GoodType ware);
    void GarrisonWareLost(const noBaseBuilding& building, GoodType ware);
    /// Die Soldaten dieses Lagers haben diese Ware bestellt: Das erste Stück, das ankommt, ist für sie und kommt nicht
    /// in den Bestand, aus dem Werkstätten bestellen
    bool IsWareForGarrison(const nobBaseWarehouse& warehouse, GoodType ware) const;
    /// Soldaten dort haben diese Ware bestellt, und ihnen fehlt sie (IsInNeed): Lagerträger bringen sie zuerst
    bool IsForSoldiersInNeed(const noBaseBuilding& building, GoodType ware) const;
    /// Die Ware wird für die Leute in diesem Gebäude in ihr Lager gebracht (Ware::GetOrderedFor), und ohne sie stirbt
    /// dort bald jemand: Lagerträger bringen sie zuerst
    bool IsForDyingHome(const Ware& ware) const;
    /// Leute, die sonst bald sterben, warten auf diese Ware, und in ihrem Lager oder im ganzen Land liegt nicht genug
    /// davon: Lagerträger sammeln sie zuerst ein
    bool IsNeededByDying(const nobBaseWarehouse& store, GoodType ware) const;
    /// Ein Siedler bringt den Soldaten dort Wasser vom Ufer, oder er kommt doch nicht
    void GarrisonGotWater(MapPoint pos, unsigned need);
    void DeliveryLost(MapPoint pos, unsigned need);

    /// Werkzeuge, die jemand nach Hause mitbringt, kommen in das nächste Lager
    void ReturnTools(const noBaseBuilding& home, const std::vector<GoodType>& tools);
    /// Stimmen Bewohner und Inventur des Spielers überein? Leer: ja, sonst was nicht stimmt (für Tests)
    std::string CheckConsistency() const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    Dwelling* FindDwelling(const noBaseBuilding* building);
    const Dwelling* FindDwelling(const noBaseBuilding* building) const;
    /// Die nächste Behausung über Straßen, für die die Bedingung gilt
    Dwelling* FindNearest(const noRoadNode& start, const std::function<bool(const Dwelling&)>& condition) const;
    /// Bett für diesen Siedler: das über Straßen nächste freie von seinem Arbeitsplatz oder dem Ort aus, an dem er ist,
    /// zuerst im selben Stand. nullptr: Keins ist frei, oder keine Straße führt dorthin
    Dwelling* FindBedFor(const noFigure& figure, unsigned estate, const Dwelling* except) const;
    /// Von hier aus sucht er sein Zuhause. nullptr: Er ist an keinem Straßenknoten
    const noRoadNode* FindStartOf(const noFigure& figure) const;
    bool HasFreeBeds() const;
    /// Er bekommt das nächste freie Bett, sonst zieht er in die nächste Behausung. False: Keine Straße führt zu einer
    bool GiveHome(noFigure& figure, unsigned estate);
    /// Verteilt die Betten neu, wenn alle Arbeiter zusammen dann weniger laufen, auch durch Tauschen (T107). Wer
    /// umzieht, geht nach seiner nächsten Pause in das neue Haus
    void ImproveBeds();
    /// Nächstes Lager über Straßen, das dieses Werkzeug hat (GoodType::Nothing: irgendein Lager)
    nobBaseWarehouse* FindNearestStore(const noRoadNode& start, GoodType tool) const;
    /// Plätze, die der eigene Arbeiter noch braucht (Arbeitsgebäude: Er bekommt das erste Bett)
    unsigned GetReservedBeds(const Dwelling& dwelling) const;
    void AddIdle(Dwelling& dwelling, Job job, unsigned count);
    void RemoveIdle(Dwelling& dwelling, Job job, unsigned count);
    void RemoveAway(noFigure& figure);
    /// Ein Siedler ohne Arbeit verlässt die Behausung als diese Figur
    noFigure& SendOut(Dwelling& dwelling, std::unique_ptr<noFigure> figure, noRoadNode* goal);
    /// Ein Siedler ohne Arbeit zieht um: Er läuft hin
    void MoveIdle(Dwelling& from, Job job, Dwelling& to);
    /// Gibt es niemanden ohne Beruf mehr, gibt jemand einen anderen Beruf auf und hat dann keinen. Zurück kommt, wo er
    /// wohnt und welches Werkzeug er noch hat (GoodType::Nothing: keins). Nichts: Alle haben Arbeit
    std::optional<std::pair<Dwelling*, GoodType>> GiveUpJob(Job except);
    /// Merkt sich, mit welchem Werkzeug jemand diesen Beruf ergriffen hat
    void AddJobTool(Job job, GoodType tool);
    /// Das Werkzeug, das einer mit diesem Beruf zurückgibt: das einfachste von denen, die in Gebrauch sind
    GoodType TakeJobTool(Job job);

    /// Wer auf Waren, einen Auftrag oder Platz an der Fahne wartet, kann seine Pause jetzt machen
    void SendOnBreak();
    void CountUnemployed(bool isNewSlice);
    /// Angehaltene Gebäude geben ihre Leute frei (T100)
    void UpdateStaff();
    void Consume(Dwelling& dwelling, bool isNewSlice);
    void UpdateSatisfaction(Dwelling& dwelling);
    /// Bedarf und Plätze nach den Kurven
    void UpdateNeeds(Dwelling& dwelling);
    /// Neue Siedler und Tote nach dem Faktor der Behausung
    void ChangePopulation(Dwelling& dwelling);
    void AddNewSettler(Dwelling& dwelling);
    /// Das Bedürfnis mit dem kleinsten Faktor (Nummer in Content::GetNeeds)
    unsigned GetDeadliestNeed(const Dwelling& dwelling) const;
    /// Teile, die 1 Stück dieser Ware dem Bedürfnis bringt
    static uint32_t GetPartsOf(const Need& need, GoodType ware);
    bool KillOne(Dwelling& dwelling, unsigned need);
    void ReportDeaths(unsigned gf);
    /// Obdachlose und zu volle Häuser
    void Rehouse();
    /// Siedler in Lagern, in denen niemand wohnt, gehen nach Hause
    void SendStrandedHome();
    void Supply();
    /// Plätze, für die der Haushalt mit dem, was unterwegs ist, länger als homeMinutes genug hat (Tausendstel)
    int GetCoveredSlots(const Dwelling& dwelling, unsigned needIdx) const;
    /// Von dieser Ware ist genug da: Mehr davon füllt keinen weiteren Platz
    bool HasEnoughOf(const Dwelling& dwelling, unsigned needIdx, GoodType ware) const;
    /// So viel Vorrat reicht dem Haushalt homeMinutes lang, in Teilen (UNIT)
    uint64_t GetWantedStock(const Dwelling& dwelling, unsigned needIdx) const;
    /// So viel fehlt ihm daran für die Plätze, die noch keine Ware füllt, mit dem, was er schon hat oder was unterwegs
    /// ist
    uint64_t GetMissingStock(const Dwelling& dwelling, unsigned needIdx) const;
    /// Der Haushalt holt nach: Es sind nicht alle Plätze gedeckt
    bool NeedsMore(const Dwelling& dwelling, unsigned needIdx) const;
    /// So lange reicht der Vorrat noch (Minuten, unter einer Minute 0), dann die Erfüllung der letzten 10 Minuten. Der
    /// kleinste Wert kommt zuerst dran: Bei Mangel haben viele Häuser gar nichts, dann das, dem es am schlechtesten
    /// ging. So hungern alle gleich, nicht immer dieselben Häuser
    std::pair<uint64_t, unsigned> GetUrgency(const Dwelling& dwelling, unsigned needIdx) const;
    void SupplyFromOwnStore(Dwelling& dwelling, unsigned needIdx);
    /// Kein Lager in Reichweite hat, was dem Haushalt fehlt: Sein Lager bestellt es bei einem anderen
    void OrderFromFar(const Dwelling& dwelling, unsigned needIdx, unsigned maxOrders);
    /// Was holt jemand aus diesem Haus für das Bedürfnis? Er bekommt den kürzeren Gang: Waren oder ans Ufer
    std::optional<Errand> ChooseErrand(Dwelling& dwelling, unsigned needIdx, const std::vector<const noFlag*>& flags);
    /// Reserviert die Waren, die er von dort mitnimmt
    Errand PlanWares(Dwelling& dwelling, unsigned needIdx, noRoadNode& source);
    Errand PlanDrinking(Dwelling& dwelling, unsigned needIdx);
    /// Ein Bewohner ohne Arbeit geht los
    void SendFetcher(Dwelling& dwelling, Errand errand);
    /// Es sind mehr unterwegs, als es Bewohner ohne Arbeit gibt (jemand starb oder wurde Soldat): Einer verschwindet
    void TrimFetchers(Dwelling& dwelling);
    /// Soldaten: Behausungen für neue Militärgebäude
    void AddGarrisons();
    void RemoveGarrison(const noBaseBuilding& building);
    Dwelling* FindGarrison(const noBaseBuilding* building);
    /// Bestellt, was den Soldaten fehlt. Gibt es kein Water, geht jemand ohne Arbeit zum Ufer
    void SupplyGarrison(Dwelling& garrison);
    bool OrderForGarrison(Dwelling& garrison, unsigned needIdx);
    /// Jemand aus diesem Haus bringt Wasser vom Ufer zu den nächsten Soldaten, denen es fehlt. Nichts: Keine in
    /// Reichweite
    std::optional<Errand> ChooseDelivery(const Dwelling& dwelling);
    Errand PlanDelivery(const Dwelling& dwelling, Dwelling& garrison, unsigned needIdx);
    /// Nummer eines Bedürfnisses in Dwelling::needs, das die Soldaten vom Ufer decken können und das ihnen fehlt
    std::optional<unsigned> FindMissingWater(const Dwelling& garrison) const;
    /// Soldaten sterben, wenn der Faktor unter 1 ist
    void KillSoldiers(Dwelling& garrison);
    /// Zählt einen Toten für die Meldung und die Statistik
    void CountDead(const Dwelling& dwelling, unsigned need, bool isSoldier);
    static void SerializeDwelling(SerializedGameData& sgd, const Dwelling& dwelling);
    static std::unique_ptr<Dwelling> DeserializeDwelling(SerializedGameData& sgd);
    /// Alles, was der Abholer bringen sollte, kommt nicht mehr
    void LoseIncoming(Dwelling& dwelling, const std::vector<GoodType>& wares);
    void UpdateWater(Dwelling& dwelling);
    /// Diese Ware darf der Haushalt nehmen (Anteil der Inputverteilung). Wo sonst bald jemand stirbt, auch im Voraus.
    /// take: Das Stück ist vergeben
    bool MayTake(const Dwelling& dwelling, unsigned needIdx, GoodType ware, bool take);
    /// 1 Stück dieser Ware kommt in den Vorrat aller Bedürfnisse, die es erfüllt
    void AddToStock(Dwelling& dwelling, GoodType ware);
    /// So viele leere Behälter (Eimer) bringt 1 verbrauchtes Stück für dieses Bedürfnis zurück. In dieses Lager,
    /// nullptr: in das nächste
    void ReturnEmpties(const Dwelling& dwelling, const Need& need, nobBaseWarehouse* warehouse);
    /// 1 Stück, das dieser Haushalt für das Bedürfnis aus dem Lager oder von der Fahne nehmen kann und das so schwer
    /// sein darf. Zuerst, was die fehlenden Plätze am besten füllt: möglichst alle, möglichst keine überzähligen
    GoodType FindWareFor(const Dwelling& dwelling, unsigned needIdx, const noRoadNode& source, unsigned maxVolume);
    /// Bei Mangel bekommen alle etwa gleich viel (Testpartie 2026-12-30: 77 Häuser hatten 100 % Nahrung und das
    /// Hauptquartier 7 %): Ein Haushalt holt nichts, wenn das Bedürfnis bei ihm um mehr als 20 Prozentpunkte besser
    /// erfüllt ist als im Mittel aller. Wer gar nichts bekommt (unter 10 %), zählt im Mittel nicht mit: Von ihm käme
    /// die Ware auch so nicht an. Beispiel: Im Mittel 60 %: Über 80 % lässt er das Brot für die anderen liegen.
    /// Stirbt irgendwo sonst bald jemand, weil in den Lagern nicht genug liegt (missingForDying_), ist die Grenze
    /// höchstens 75 %: Dann bleibt etwas übrig, das Lagerträger dorthin bringen. Testpartie 2027-01-01: Die Nahrung war
    /// im Mittel zu 88 % erfüllt, und in einer Siedlung weitab verhungerten 30 Siedler, weil alle anderen sich satt
    /// aßen
    bool HasMoreThanOthers(const Dwelling& dwelling, unsigned needIdx) const;
    /// Rechnet das Mittel je Bedürfnis neu aus
    void UpdateFairLimits();
    /// Wer bei Mangel vor wem drankommt (F-295, Nutzer 2027-01-01: „erst Arbeitslose, dann Soldaten und dann der Rest“
    /// sterben). Zuerst alle, bei denen sonst bald jemand stirbt, unter ihnen nach dem, wen es träfe: einen Siedler mit
    /// Arbeit, einen Soldaten oder einen Siedler ohne Arbeit. Danach kommt zuerst, wer schlechter versorgt ist
    struct Rank
    {
        enum class Victim : uint8_t
        {
            Worker,
            Soldier,
            Unemployed
        };
        /// Die Erfüllung liegt unter 60 % (ab unter 50 % sterben Leute), und der Vorrat reicht keine 10 Minuten
        bool isDying = false;
        /// Wer hier als Nächster stirbt (KillOne)
        Victim victim = Victim::Worker;
        /// Erfüllung der letzten 10 Minuten und der nächsten 10 mit dem, was da und unterwegs ist, im Mittel, in
        /// Prozent. Beispiel: zuletzt 80 %, der Vorrat reicht noch 5 Minuten (50 %): 65
        uint8_t supply = 100;
        bool ComesBefore(const Rank& rhs) const;
    };
    Rank GetRank(const Dwelling& dwelling, unsigned needIdx) const;
    /// Davon reicht der Vorrat mit dem, was unterwegs ist, für die nächsten 10 Minuten, und der Bedarf dieser Zeit, in
    /// Teilen (UNIT). Jede Ware zählt nur für ihre eigenen Plätze
    std::pair<uint64_t, uint64_t> GetNextStock(const Dwelling& dwelling, unsigned needIdx) const;
    /// So viel fehlt einem Haushalt oder Soldaten für die nächsten 10 Minuten. So viel bleibt im Lager für ihn liegen
    struct Claim
    {
        /// Das Gebäude, dessen Leuten es fehlt. Es selbst hält die Reihe nicht auf, wenn es ein Stück bekommen hat und
        /// dadurch weiter hinten steht
        MapPoint home;
        MapPoint store;
        uint32_t amount;
        Rank rank;
    };
    /// Die Waren hier sind für andere, die vor diesem Haushalt drankommen. Häuser, in denen alle Arbeit haben, holen
    /// nur in ihrer Pause. Bis 2027-01-01 hatten Bewohner ohne Arbeit aus anderen Häusern bis dahin jedes neue Stück
    /// geholt: In Testpartien war Nahrung im Mittel zu 80 bis 98 % erfüllt, in einzelnen Häusern zu 0 %, und fast jeder
    /// Verhungerte hatte Arbeit. Eine Fahne zählt zum nächsten Lager. Beispiel: Haus A (alle arbeiten) ist zu 30 %
    /// versorgt, ihm fehlen 2 Nahrung. Im Lager liegen 2 Bread: Haus B mit 60 % lässt sie liegen, ein drittes dürfte es
    /// nehmen
    bool IsKeptForOthers(const Dwelling& dwelling, unsigned needIdx, const noRoadNode& source) const;
    /// Wem fehlt was (claims_)? Wer am Ufer trinken kann, zählt für Water nicht mit. Dazu, was die Lager nicht für die
    /// decken, bei denen sonst bald jemand stirbt (missingForDying_)
    void UpdateClaims();
    /// Von diesem Lager führt ein Weg zu einem anderen
    bool IsConnectedToOthers(const nobBaseWarehouse& store) const;
    /// Sie bekamen in den letzten 10 Minuten weniger als drei Viertel von dem, was sie brauchen. Unter der Hälfte
    /// sterben Leute (popgrowth in population.lua)
    bool IsInNeed(const Dwelling& dwelling, unsigned needIdx) const;
    /// Fahnen mit Waren, die niemandem gehören (F-269 „Volles Lager“)
    std::vector<const noFlag*> FindFlagsWithWares() const;
    /// Das über die Straßen nächste Lager oder die nächste Fahne in erlaubter Entfernung mit etwas für das Bedürfnis,
    /// und der Weg dorthin
    std::pair<noRoadNode*, unsigned> FindSource(const Dwelling& dwelling, unsigned needIdx,
                                                const std::vector<const noFlag*>& flags);
    /// So viel können die Bewohner in 10 Minuten am Ufer trinken, in Zehntausendsteln
    uint64_t GetDrinkable(const Dwelling& dwelling, const Need& need) const;
    const std::vector<unsigned>& GetNeedsOf(const Dwelling& dwelling) const;

    GamePlayer& GetPlayer() const;

    GameWorld& world_;
    unsigned playerId_;
    std::vector<std::unique_ptr<Dwelling>> dwellings_, garrisons_;
    std::vector<noFigure*> homeless_;
    unsigned nextRunGF_ = 0;
    /// Ab diesem GF werden die Betten neu verteilt (ImproveBeds). 0: noch nicht festgelegt
    unsigned nextBedsGF_ = 0;
    /// Rechnungen in der laufenden Minute
    unsigned stepsInSlice_ = 0;
    /// Siedler und Soldaten zu Beginn: Betten und Soldatenplätze des Hauptquartiers. Nichts: noch nicht gezählt
    std::optional<unsigned> startSettlers_, startSoldiers_;
    unsigned numBorn_ = 0;
    /// Siedler ohne Arbeit und ohne Bett in Prozent bei der letzten Rechnung
    unsigned unemployed_ = 0, withoutBed_ = 0;
    /// Siedler ohne Arbeit und alle Siedler, je Minute der letzten 10 aufsummiert über die Rechnungen
    std::array<uint32_t, NeedState::NUM_SLICES> idleSum_{}, settlerSum_{};
    /// Je Bedürfnis: Tote seit Beginn und seit der letzten Meldung, Ort des letzten, Hundertstel zurückkommender Waren
    std::vector<unsigned> numDead_, newDead_, savedReturns_;
    /// Soldaten unter den Toten: für die nächste Meldung je Bedürfnis und alle seit Beginn
    std::vector<unsigned> newDeadSoldiers_;
    unsigned numDeadSoldiers_ = 0;
    /// Werkzeuge, mit denen Siedler einen Beruf ergriffen haben (Bauarbeiter, Planierer, Geologen, Späher)
    struct JobTool
    {
        Job job;
        GoodType tool;
        unsigned count;
    };
    std::vector<JobTool> jobTools_;
    /// Je Bedürfnis: Ab dieser Erfüllung in Prozent holt ein Haushalt nichts mehr (HasMoreThanOthers)
    std::vector<unsigned> fairLimit_;
    /// Je Bedürfnis: was wem fehlt (UpdateClaims)
    std::vector<std::vector<Claim>> claims_;
    /// Je Bedürfnis in Teilen (UNIT): So viel fehlt Leuten, die sonst bald sterben, mehr, als in allen Lagern liegt
    /// oder dorthin unterwegs ist
    std::vector<uint32_t> missingForDying_;
    std::vector<MapPoint> deathPlace_;
    unsigned lastReportGF_ = 0;
};

} // namespace civ

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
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
struct EconomySnapshot;
class noBaseBuilding;
class noFigure;
class noRoadNode;
class nobBaseWarehouse;
class nofVillager;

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

/// Ein Bedürfnis einer Behausung. Mengen in Teilen einer Einheit (Population::UNIT)
struct NeedState
{
    static constexpr unsigned NUM_SLICES = 10;

    /// Vorrat zu Hause und was die Abholer gerade bringen
    uint32_t stock = 0, incoming = 0;
    /// Gebraucht und verbraucht in jeder der letzten 10 Minuten
    std::array<uint32_t, NUM_SLICES> needed{}, used{};
    /// So lange herrscht Mangel, in Tausendstel GFs: Ganz ohne wächst es mit der Zeit, mit einem Viertel des Bedarfs
    /// halb so schnell, ab der Hälfte sinkt es wieder
    uint32_t shortage = 0;

    /// Erfüllung in den letzten 10 Minuten: verbraucht ÷ gebraucht in Prozent. Noch nichts gemessen: 100
    unsigned GetFulfilment() const;
};

/// Behausung: ein Gebäude mit Betten (Wohnhaus, Arbeitsgebäude, Hauptquartier) und alle, die dort wohnen
struct Dwelling
{
    noBaseBuilding* building = nullptr;
    /// Nummern in Content::GetEstates
    unsigned estate = 0;
    /// Bewohner ohne Arbeit, die zu Hause sind, je Beruf. Beim Hauptquartier stehen sie in seinem Inventar
    std::vector<std::pair<Job, unsigned>> idle;
    /// Bewohner als Figur: Sie arbeiten oder sind unterwegs
    std::vector<noFigure*> away;
    /// In der Reihenfolge von Estate::needs
    std::vector<NeedState> needs;
    /// Abholer unterwegs. Sie gehören zur Familie und zählen nicht als eigene Siedler
    std::vector<nofVillager*> fetchers;
    /// Neue Siedler und Tote, angespart in Teilen eines Siedlers (Population::UNIT)
    uint32_t growth = 0, dying = 0;
    /// Zufriedenheit in Prozent bei der letzten Rechnung
    unsigned satisfaction = 100;

    /// Weg vom Gebäude zum nächsten Süßwasser und zurück (der erste Schritt führt zur Fahne)
    std::vector<Direction> waterRoute;
    /// Ab diesem GF wird wieder nach Wasser gesucht (keins in Reichweite oder Weg versperrt)
    unsigned nextWaterSearchGF = 0;
    bool isWaterKnown = false;

    nobBaseWarehouse* GetWarehouse() const;
    /// Bewohner ohne Arbeit mit diesem Beruf, die zu Hause sind
    unsigned GetNumIdle(Job job) const;
    unsigned GetNumIdle() const;
    unsigned GetNumResidents() const { return GetNumIdle() + static_cast<unsigned>(away.size()); }
};

/// Die Bevölkerung eines Spielers (T18 „Wohnhäuser“, Konzept des Nutzers vom 24. bis 26.12.2026):
/// - Jeder Siedler (alle außer Soldaten) wohnt in einer Behausung. Ohne Arbeit wartet er dort, nicht im Lager.
/// - Die Behausung bestimmt den Stand, der Stand Bedürfnisse, erlaubte Berufe und Anteil bei der Verteilung.
/// - Die Erfüllung der Bedürfnisse ergibt nach ihrem Gewicht die Zufriedenheit, sie bestimmt das Arbeitstempo.
/// - Viele Siedler ohne Arbeit machen alle unzufriedener (Nutzer 2026-12-27).
/// - Neue Siedler kommen nur, wo die Nahrung zu mindestens 90 % erfüllt ist.
/// - Wer zu lange ohne Nahrung, Wasser oder in der Kälte ohne Wärme ist, stirbt (Nutzer 2026-12-26).
/// Wer eine Ware bekommt, entscheidet die Inputverteilung: Die Haushalte eines Standes sind je Bedürfnis ein Abnehmer
class Population
{
public:
    /// Abstand zweier Rechnungen in GFs (120-mal in 10 Minuten)
    static constexpr unsigned INTERVAL = 100;
    static constexpr unsigned STEPS_PER_10_MINUTES = 120;
    /// Eine Einheit eines Bedürfnisses und ein Siedler in Teilen: Je Rechnung braucht ein Siedler genau so viele
    /// Teile, wie er Hundertstel in 10 Minuten braucht
    static constexpr uint32_t UNIT = 100 * STEPS_PER_10_MINUTES;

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
    /// So viele Prozentpunkte Zufriedenheit kostet das jede Behausung (PopulationRules::GetUnemploymentPenalty)
    unsigned GetUnemploymentPenalty() const;
    /// Mittel über alle Behausungen des Standes (nichts: aller Stände), nach Bewohnern gewichtet. Nichts: niemand
    std::optional<unsigned> GetFulfilment(unsigned need, std::optional<unsigned> estate) const;
    std::optional<unsigned> GetSatisfaction(std::optional<unsigned> estate) const;
    /// Seit Beginn: neue Siedler und Tote je Bedürfnis
    unsigned GetNumBorn() const { return numBorn_; }
    unsigned GetNumDead(unsigned need) const { return numDead_[need]; }

    /// Temperatur am Gebäude (0 bis 100). Karte ohne Klima: 50
    unsigned GetTemperature(const noBaseBuilding& building) const;
    /// Bedarf je Siedler in 10 Minuten an diesem Ort (Hundertstel)
    unsigned GetAmountPerSettler(const Dwelling& dwelling, unsigned needIdx) const;
    /// Weg zum Wasser in Knoten. Nichts: keins in Reichweite (oder noch nicht gesucht)
    std::optional<unsigned> GetWaterDistance(const Dwelling& dwelling) const;
    /// Weg über Straßen zum nächsten Lager in Knoten. Nichts: keins in Reichweite. Von dort holt der Haushalt Waren
    std::optional<unsigned> GetStoreDistance(const Dwelling& dwelling) const;
    unsigned GetNumFetchers(const Dwelling& dwelling) const;
    /// GFs bis zum nächsten neuen Siedler. Nichts: Es kommt keiner
    std::optional<unsigned> GetGFsToNextSettler(const Dwelling& dwelling) const;

    /// Eigene Ware zuerst: Wohnt in diesem Gebäude jemand, der sein neues Produkt braucht und nehmen darf, bleibt es
    /// gleich zu Hause. Beispiel: Der Fisch der Fishery. True: Es ist verbraucht und kommt nicht an die Fahne
    bool KeepOwnProduct(const noBaseBuilding& building, GoodType good);
    /// Der Abholer ist im Lager, bekommt die Waren und gibt die leeren Eimer zurück
    void FetcherTakesWares(const nofVillager& villager, nobBaseWarehouse& warehouse);
    /// Der Abholer kommt nicht zum Lager und geht ohne die Waren heim
    void FetcherWithoutWares(const nofVillager& villager);
    /// Der Abholer ist zurück und bringt das mit
    void FetcherBack(nofVillager& villager);
    /// Der Abholer kommt nicht zurück
    void FetcherLost(nofVillager& villager);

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
    /// Beste Behausung für jemanden, der von hier kommt, nach Luftlinie: gleicher Stand mit freiem Bett, anderer Stand
    /// mit freiem Bett. nullptr: Nirgends ist ein Bett frei
    Dwelling* FindFreeBed(MapPoint pt, unsigned estate, const Dwelling* except) const;
    /// Plätze, die der eigene Arbeiter noch braucht (Arbeitsgebäude: Er bekommt das erste Bett)
    unsigned GetReservedBeds(const Dwelling& dwelling) const;
    void AddIdle(Dwelling& dwelling, Job job, unsigned count);
    void RemoveIdle(Dwelling& dwelling, Job job, unsigned count);
    void RemoveAway(noFigure& figure);
    /// Ein Siedler ohne Arbeit verlässt die Behausung als diese Figur
    void SendOut(Dwelling& dwelling, std::unique_ptr<noFigure> figure, noRoadNode* goal);
    /// Ein Siedler ohne Arbeit zieht um: Er läuft hin
    void MoveIdle(Dwelling& from, Job job, Dwelling& to);
    /// Gibt es niemanden ohne Beruf mehr, legt jemand mit einem anderen Beruf sein Werkzeug weg und hat dann keinen.
    /// False: Alle haben Arbeit
    bool GiveUpJob(Job except);

    void CountUnemployed(bool isNewSlice);
    void Consume(Dwelling& dwelling, bool isNewSlice);
    void UpdateSatisfaction(Dwelling& dwelling);
    void Grow(Dwelling& dwelling);
    void Starve(Dwelling& dwelling);
    bool KillOne(Dwelling& dwelling, unsigned need);
    void ReportDeaths(unsigned gf);
    /// Obdachlose und zu volle Häuser
    void Rehouse();
    /// Siedler in Lagern, in denen niemand wohnt, gehen nach Hause
    void SendStrandedHome();
    void Supply();
    /// Der Haushalt holt nach: Sein Vorrat reicht mit dem, was unterwegs ist, für höchstens homeMinutes
    bool NeedsMore(const Dwelling& dwelling, unsigned needIdx) const;
    void SupplyFromOwnStore(Dwelling& dwelling, unsigned needIdx);
    /// Kein Lager in Reichweite hat, was dem Haushalt fehlt: Sein Lager bestellt es bei einem anderen
    void OrderFromFar(const Dwelling& dwelling, unsigned needIdx);
    bool SendForWares(Dwelling& dwelling, unsigned needIdx);
    bool SendToWater(Dwelling& dwelling, unsigned needIdx);
    void UpdateWater(Dwelling& dwelling);
    /// Diese Ware darf der Haushalt nehmen (Anteil der Inputverteilung). take: Das Stück ist vergeben
    bool MayTake(unsigned estate, unsigned need, GoodType ware, bool take);
    /// 1 Stück dieser Ware kommt in den Vorrat aller Bedürfnisse, die es erfüllt
    void AddToStock(Dwelling& dwelling, GoodType ware);
    /// So viele leere Behälter (Eimer) bringt 1 verbrauchtes Stück für dieses Bedürfnis zurück. In dieses Lager,
    /// nullptr: in das nächste
    void ReturnEmpties(const Dwelling& dwelling, const Need& need, nobBaseWarehouse* warehouse);
    /// 1 Stück, das dieser Haushalt für das Bedürfnis aus dem Lager nehmen kann und das so schwer sein darf
    GoodType FindWareFor(const Dwelling& dwelling, unsigned needIdx, const nobBaseWarehouse& warehouse,
                         unsigned maxVolume);
    /// Das über die Straßen nächste Lager in erlaubter Entfernung, das etwas für das Bedürfnis hat, und der Weg dorthin
    std::pair<nobBaseWarehouse*, unsigned> FindSource(const Dwelling& dwelling, unsigned needIdx);
    const std::vector<unsigned>& GetNeedsOf(const Dwelling& dwelling) const;

    GamePlayer& GetPlayer() const;

    GameWorld& world_;
    unsigned playerId_;
    std::vector<std::unique_ptr<Dwelling>> dwellings_;
    std::vector<noFigure*> homeless_;
    unsigned nextRunGF_ = 0;
    /// Rechnungen in der laufenden Minute
    unsigned stepsInSlice_ = 0;
    /// Siedler und Soldaten zu Beginn: Betten und Soldatenplätze des Hauptquartiers. Nichts: noch nicht gezählt
    std::optional<unsigned> startSettlers_, startSoldiers_;
    unsigned numBorn_ = 0;
    /// Siedler ohne Arbeit und alle Siedler, je Minute der letzten 10 aufsummiert über die Rechnungen
    std::array<uint32_t, NeedState::NUM_SLICES> idleSum_{}, settlerSum_{};
    /// Je Bedürfnis: Tote seit Beginn und seit der letzten Meldung, Ort des letzten, Hundertstel zurückkommender Waren
    std::vector<unsigned> numDead_, newDead_, savedReturns_;
    std::vector<MapPoint> deathPlace_;
    unsigned lastReportGF_ = 0;
};

} // namespace civ

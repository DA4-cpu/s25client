// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PorterCrew.h"
#include "WorkTimeMeasure.h"
#include "civ/RecipeMask.h"
#include "helpers/OptionalEnum.h"
#include "noBuilding.h"
#include "gameTypes/GoodTypes.h"
#include <array>
#include <list>
#include <map>
#include <optional>
#include <vector>

class Ware;
class nofBuildingWorker;
class nofPorter;
namespace civ {
struct BuildingTools;
struct Products;
struct RecipeProduct;
} // namespace civ
class SerializedGameData;
class noFigure;
class noRoadNode;
class GameEvent;

// Gewöhnliches Gebäude mit einem Arbeiter und Waren
class nobUsual : public noBuilding
{
public:
    /// Wofür der Arbeiter selbst gehen darf
    enum class WorkerFetches
    {
        /// Nichts (er beginnt gerade einen Arbeitsschritt)
        Nothing,
        /// Nur ein Werkzeug (er kann auch ohne Waren arbeiten, z. B. ernten)
        Tools,
        /// Was der nächste Arbeitsschritt braucht
        NextStep,
        /// Alles, was Platz hat (er hat gerade nichts zu tun, z. B. Dünger holen, solange kein Feld reif ist)
        Everything
    };
    /// Civilization mode, tool reform: One tool of the building (see civ::BuildingTools)
    struct ToolSlot
    {
        /// Tool in use or Nothing
        GoodType tool = GoodType::Nothing;
        /// Work steps until the tool in use is broken
        uint16_t stepsLeft = 0;
        /// Replacement waiting in the building or Nothing
        GoodType spare = GoodType::Nothing;
        /// Tool on its way to the building or nullptr
        Ware* ordered = nullptr;
    };
    /// Wares of an input (see InputSlot in BldWorkDescription::inputs)
    struct InputStock
    {
        /// Wares in the building per ware of the input (same order as InputSlot::wares)
        std::vector<uint8_t> counts;
        /// Wares on their way to this input
        std::list<Ware*> ordered;
        /// Vorausbezahlte Arbeitsschritte in Teilen (INPUT_STEP_PARTS = ein Schritt): Ein Schritt, der einen Teil
        /// einer Ware braucht, nimmt sie ganz, der Rest zählt für die nächsten Schritte (Menge 0.5: Schritt 1 nimmt
        /// eine Ware, Schritt 2 nichts). Gezählt in Schritten, nicht in Waren, damit Waren mit verschiedenen Mengen
        /// (amounts) in einem Platz zusammen rechnen. Je Gruppe des Gebäudes (recipes) ein eigener Wert, ohne Gruppen
        /// einer
        std::vector<uint32_t> prepaid;
    };
    /// Angespartes eines Produkts in Hundertsteln: Arbeitsschritte (steps) oder Teile einer Ware (feste Menge). Je
    /// Gruppe des Gebäudes getrennt, denn eine Ware kann in jeder Gruppe andere steps haben (ohne Gruppen: Gruppe 0)
    struct ProductSaving
    {
        uint8_t recipe = 0;
        GoodType good = GoodType::Nothing;
        uint16_t saved = 0;
    };
    /// Teile eines Arbeitsschritts für InputStock::prepaid. 720720 ist durch alle Zahlen von 1 bis 16 teilbar, damit
    /// gehen die üblichen Mengen ohne Rundung auf (eine Ware mit Menge 0.3 deckt genau 100/30 Schritte)
    static constexpr uint32_t INPUT_STEP_PARTS = 720720;
    /// Teile eines Arbeitsschritts, die eine Ware mit dieser Menge (Hundertstel je Schritt, mehr als 0) deckt.
    /// Geht es nicht auf, wird aufgerundet (die Ware deckt nie weniger als ihren Anteil)
    static uint32_t GetStepPartsOfWare(unsigned amount);

protected:
    /// Der Typ, der hier arbeitet
    nofBuildingWorker* worker;
    /// Produktivität
    unsigned short productivity;
    /// Produktion eingestellt? (letzteres nur visuell, um Netzwerk-Latenzen zu verstecken)
    bool disableProduction, disableProductionVirtual;
    /// Input (or library: knowledge medium) ordered last by the order event
    unsigned char lastOrderedWare;
    /// Wares of the inputs (same order as BldWorkDescription::inputs)
    std::vector<InputStock> inputs_;
    /// Zivilisationsmodus: die hier angestellten Träger und der Arbeiter, während er selbst etwas holt
    /// (PorterCrew::GetCraftsman)
    PorterCrew porters_;
    /// Wofür der Arbeiter gerade gehen darf (nur während einer Bestellung geändert, nicht gespeichert)
    WorkerFetches workerFetches_ = WorkerFetches::NextStep;
    /// Messung der Arbeitszeit, die das Holen kostet: Beginn der Messung, GFs seitdem, Beginn des laufenden Holens
    unsigned lossSince_ = 0, lossGFs_ = 0, fetchSince_ = 0;
    /// Mittel des Tempos durch helfende Träger, in Sechzehnteln Prozent
    unsigned averageHelp_ = 0;
    /// Input a ware is ordered for right now (not serialized), -1: none
    int orderingInput_ = -1;
    /// Eingang, für den die nächste Ware dieser Art bestimmt ist (ExpectInput, not serialized)
    std::pair<GoodType, int> expectedInput_{GoodType::Nothing, -1};
    /// Bestell-Ware-Event
    const GameEvent* orderware_ev;
    /// Rechne-Produktivität-aus-Event
    const GameEvent* productivity_ev;
    /// Messung der Arbeitszeit für die Produktivität (Soll- und Ist-Arbeitszeit, Wartezeit auf Eingänge, hergestellte
    /// Waren der letzten Bilanzlänge; Nutzer 2026-12-15, F-111)
    WorkTimeMeasure workMeasure_;
    /// Did we notify the player that we are out of resources?
    bool outOfRessourcesMsgSent;
    /// Ware consumed last from the first input (built-in mines: the ware consumed last). Decides the product of a
    /// workshop with inheritProperties
    helpers::OptionalEnum<GoodType> lastConsumedWare_;
    /// Civilization mode, library: stored knowledge media (count per ware) and ordered media
    std::map<GoodType, unsigned> libraryMedia_;
    std::list<Ware*> libraryOrderedMedia_;
    /// Tool reform: Tools of the building (same order as civ::BuildingTools::slots). Empty without the tool reform
    std::vector<ToolSlot> toolSlots_;
    /// Tool reform: Event to order tools
    const GameEvent* ordertool_ev;
    /// Tool reform: Work speed in percent of the current work step
    uint16_t stepSpeed_;
    /// Civilization mode: Tools in use when the current work step began (they count for the whole step, also if one
    /// broke at its beginning)
    std::vector<GoodType> stepTools_;
    /// Civilization mode: Saved work steps of each product in hundredths (output ratio of the past steps on it not yet
    /// spent on the product). Each product has its own (Nutzer, 2026-11-25). Products without saved steps are missing
    std::vector<ProductSaving> productSavings_;
    /// Civilization mode, workshops from lua: Product of the current work step, chosen anew when every step starts
    /// (Nutzer, 2026-11-25). Nothing: no step running. Mit Gruppen: das Wissensmedium des Schritts, sonst nichts
    helpers::OptionalEnum<GoodType> chosenProduct_;
    /// Gruppe des laufenden Arbeitsschritts (recipes). Nichts: kein Schritt oder noch nicht gewählt
    std::optional<unsigned> chosenRecipe_;
    /// Was es an diesem Platz gibt (civ::findSourcesAt): je Gruppe, Baumart oder Tierart. Neu bestimmt vor jeder
    /// Rechnung der Gesamtverteilung (UpdateSources). Leer: Dieses Gebäude unterscheidet nichts
    std::vector<bool> sourcesHere_;
    /// Hof mit mehreren Tierarten: die Art, die er hält (Nummer in civ::Capture::breeds). Nichts: noch keine gewählt
    std::optional<uint8_t> breed_;
    /// Seit wann eine andere Tierart der Wirtschaft deutlich mehr brächte (GF, civ::updateBreeds). 0: Er hält die
    /// richtige
    unsigned betterBreedSince_ = 0;
    /// Plantage: je Gruppe GetPlantGrowth in Prozent, neu bestimmt wie sourcesHere_. Sonst leer
    std::vector<uint8_t> plantGrowth_;
    /// Plantage mit mehreren Pflanzen: der Eingang mit dem Saatgut, das ihr fehlt, obwohl die Wirtschaft diese Pflanze
    /// deutlich dringender braucht als alle, deren Saatgut hier liegt (UpdateBetterSeed). Nichts: keins
    std::optional<uint8_t> betterSeed_;
    /// Ihr fehlt das bessere Saatgut (betterSeed_), und es ist auch nicht unterwegs
    bool IsBetterSeedMissing(unsigned input) const;
    /// Hof mit Weide: je Tierart GetPastureShare in Prozent, neu bestimmt wie sourcesHere_. Sonst leer
    std::vector<uint8_t> pastureShare_;
    /// Nummer des Eingangs mit den Zuchttieren seiner Art oder nichts
    std::optional<unsigned> GetBreedingInput() const;
    /// Die Gruppen des Gebäudes (recipes) oder nullptr, wenn es keine hat
    const civ::Products* GetRecipes() const;
    /// Gespartes für das Produkt in dieser Gruppe setzen (0: Eintrag entfernen)
    void SetSaving(unsigned recipe, GoodType good, unsigned saved);
    unsigned GetSaving(unsigned recipe, GoodType good) const;
    /// So viele Hundertstel bringt der laufende Schritt dieser Ware (ohne feste Menge): outputRatio und Werkzeuge mal
    /// Ertrag des Tiers mal Ernte des Felds (nicht beim eigenen Saatgut)
    unsigned GetStepRatioOf(unsigned recipe, GoodType ware, std::optional<unsigned> huntedAnimal,
                            unsigned harvestPercent) const;
    /// Änderung der Menge je Schritt durch diese Werkzeuge (inputRatio) für den Eingang, in Hundertsteln
    int CalcInputBonus(unsigned input, const std::vector<GoodType>& tools) const;
    /// Die Ware des Eingangs, die ein Schritt als Nächstes nimmt (Index in InputSlot::wares): die, von der am meisten
    /// im Gebäude liegt, bei Gleichstand die zuerst definierte. Nur aufrufen, wenn der Eingang Waren hat
    unsigned GetNextWareOfInput(unsigned input) const;
    /// True, wenn ein Schritt mit diesen Werkzeugen aus dem Eingang nichts braucht: Die Menge jeder seiner Waren ist
    /// 0, oder im Gebäude liegt eine Ware mit Menge 0 (sie wird nicht verbraucht)
    bool CalcStepNeedsNothing(unsigned input, const std::vector<GoodType>& tools, unsigned recipe) const;
    /// True, wenn die Waren im Eingang (mit den vorausbezahlten Teilen) für einen Schritt mit diesen Werkzeugen
    /// reichen. Dünger (InputSlot::fertilizer) fehlt nie: Er ist freiwillig
    bool CalcInputSuffices(unsigned input, const std::vector<GoodType>& tools, unsigned recipe) const;
    /// Dasselbe für jeden Eingang, auch für Dünger. withOrdered: mit den Waren, die schon unterwegs sind
    bool CalcCoversStep(unsigned input, const std::vector<GoodType>& tools, unsigned recipe,
                        bool withOrdered = false) const;
    /// Work steps the product costs in hundredths (workshops from lua: steps in outputs, otherwise 100)
    unsigned GetProductSteps(GoodType product) const;
    /// False if no product of the building yields a ware with the tools of the work step (output ratio 0)
    bool CanYieldProducts() const;
    /// Tool reform: Slot a tool is ordered for right now (not serialized), -1: none
    int orderingToolSlot_ = -1;
    /// Bestellt gerade ein Transportmittel (not serialized)
    bool orderingGear_ = false;
    /// Bestellt gerade Futter oder Treibstoff dieser Art (not serialized), -1: nein
    int orderingFuel_ = -1;
    /// So viel Platz hält jemand, der gerade losgeht, noch für Futter oder Treibstoff frei (OrderAll, Hundertstel, not
    /// serialized)
    unsigned heldForFuel_ = 0;
    /// Bestellt gerade nur, was jemand mitnimmt, der schon losgeht (FillTrip, not serialized)
    bool isFillingTrip_ = false;
    /// Eingänge und Waren, für die sich in diesem GF ein Gang lohnt (UpdateTripCheck, not serialized: Es ergibt sich
    /// aus dem Stand des Spiels und gilt nur für diesen GF und diesen Vorrat)
    struct TripCheck
    {
        unsigned gf = 0xFFFFFFFF;
        unsigned stock = 0;
        std::vector<std::pair<unsigned, GoodType>> worthwhile;
    };
    mutable TripCheck tripCheck_;
    /// GF the building was finished and since which its worker is there (NO_GF: none). For the measured values per
    /// building of the forecast (civ::EconomyForecast)
    unsigned finishedGF_ = 0, workerSinceGF_ = 0xFFFFFFFF;
    /// Seit wann es arbeitet: als sein erster Arbeiter kam (NO_GF: noch keiner)
    unsigned startedGF_ = 0xFFFFFFFF;
    /// Seit wann es angehalten ist (NO_GF: gar nicht)
    unsigned stoppedSinceGF_ = 0xFFFFFFFF;
    bool isStaffReleased_ = false;

    friend class SerializedGameData;
    friend class BuildingFactory;
    nobUsual(BuildingType type, MapPoint pos, unsigned char player, Nation nation);
    nobUsual(SerializedGameData& sgd, unsigned obj_id);

    void DestroyBuilding() override;

public:
    /// Wird gerade gearbeitet oder nicht?
    bool is_working;

    ~nobUsual() override;

    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const override { return GO_Type::NobUsual; }
    unsigned GetMilitaryRadius() const override { return 0; }

    void Draw(DrawPoint drawPt) override;

    bool HasWorker() const;

    /// Event-Handler
    void HandleEvent(unsigned id) override;
    /// Legt eine Ware am Objekt ab (an allen Straßenknoten (Gebäude, Baustellen und Flaggen) kann man Waren ablegen
    void AddWare(std::unique_ptr<Ware> ware) override;
    /// Wird aufgerufen, wenn von der Fahne vor dem Gebäude ein Rohstoff aufgenommen wurde
    bool FreePlaceAtFlag() override;
    /// Eine bestellte Ware konnte doch nicht kommen
    void WareLost(Ware& ware) override;
    /// Wird aufgerufen, wenn ein Arbeiter für das Gebäude gefunden werden konnte
    void GotWorker(Job job, noFigure& worker) override;
    /// Wird vom Arbeiter aufgerufen, wenn er im Gebäude angekommen ist
    void WorkerArrived();
    /// Wird vom Arbeiter aufgerufen, wenn er nicht (mehr) zur Arbeit kommen kann
    void WorkerLost();
    /// Ein angehaltenes Gebäude gibt nach so vielen GFs seinen Arbeiter und seine Träger frei. Darf es wieder arbeiten,
    /// ruft es einen neuen Arbeiter (T100, Konzept des Nutzers vom 2026-12-28)
    void UpdateStaff(unsigned releaseAfter);
    /// Seine Leute sind weg, weil es angehalten ist
    bool IsStaffReleased() const { return isStaffReleased_; }

    /// Number of wares in the building of the input (all its wares together)
    unsigned GetNumWares(unsigned input) const;
    /// Wares in the building of the input, per ware of the input (same order as InputSlot::wares)
    const std::vector<uint8_t>& GetInputCounts(unsigned input) const { return inputs_[input].counts; }
    /// True, wenn die Waren im Eingang für den nächsten Arbeitsschritt reichen (mit den Werkzeugen in Gebrauch). Mit
    /// mehreren Gruppen: für einen Schritt der Gruppe GetNextRecipe, wenn sie den Eingang nutzt
    bool InputSufficesForStep(unsigned input) const;
    /// Zahl der Gruppen aus Eingängen und Produkten (recipes), 1 ohne Gruppen
    unsigned GetNumRecipes() const;
    /// Die Waren für einen Arbeitsschritt der Gruppe liegen im Gebäude. `inStep`: mit den Werkzeugen des laufenden
    /// Schritts, sonst mit denen in Gebrauch
    bool HasWaresForRecipe(unsigned recipe, bool inStep = false) const;
    /// Die Gruppe, die das Gebäude als Nächstes machen will: die des laufenden Schritts, sonst die beste, deren Waren
    /// da sind, sonst die beste gewollte (civ::chooseRecipe). Ohne Gruppen 0
    unsigned GetNextRecipe() const;
    /// Der Eingang wird gebraucht: Eine Gruppe, die gerade etwas Gewolltes herstellt, nutzt ihn (ohne Gruppen immer).
    /// Nur dann bestellt und nimmt er Waren
    bool IsInputNeeded(unsigned input) const;
    /// Wares per work step of the input in hundredths with the tools in use: amount of the input plus the change of
    /// the tools (inputRatio), at least 0 and at most what the input holds. Mit amounts: die Menge der Ware, die der
    /// nächste Schritt nimmt (GetNextWareOfInput), bei leerem Eingang amount
    unsigned GetInputAmount(unsigned input) const;
    /// True if the wares for a work step are there
    bool WaresAvailable() const;
    /// Use the wares of a work step. Returns the wares used (the forester plants the species of a sapling among them).
    /// fertilized: Eine Plantage hatte Dünger für diese Pflanzung
    std::vector<GoodType> ConsumeWares(bool* fertilized = nullptr);
    /// Ware consumed last from the first input (built-in mines: the ware consumed last), nothing if none yet
    helpers::OptionalEnum<GoodType> GetLastConsumedWare() const { return lastConsumedWare_; }

    /// Inputverteilung: Die Gruppen, die an diesem Platz möglich sind (HasSourceForRecipe), je Gruppe ein Bit. Gebäude,
    /// deren Gruppen alle dasselbe nehmen: keine
    civ::RecipeMask GetSourcesMask() const;
    /// Waren je Arbeitsschritt der Gruppe in Hundertsteln für die Ware des Eingangs (Index in InputSlot::wares) mit den
    /// Werkzeugen in Gebrauch
    unsigned GetWareAmount(unsigned input, unsigned wareIdx, unsigned recipe) const;
    /// Für so viele Arbeitsschritte (Hundertstel) reichen die Waren im Eingang und unterwegs
    unsigned GetStepsInStock(unsigned input) const;
    /// Der Eingang hat Platz für diese Ware und nimmt sie gerade
    bool CanTakeInput(unsigned input, GoodType good) const;
    /// Bestellt 1 Stück dieser Ware für den Eingang aus einem Lager
    Ware* OrderInputWare(unsigned input, GoodType good);
    /// Input a ware of this type goes to: the first one taking it with space left, -1 if none. Inputverteilung: zuerst
    /// Eingänge mit einem Anteil an der Ware, der leerste davon
    int FindInputFor(GoodType good) const;

    /// Zivilisationsmodus (T84 „Transport und Träger“): Die Leute des Gebäudes holen seine Waren selbst.
    /// Träger holen, was Platz hat. Der Arbeiter geht nur nach einem Arbeitsschritt und nur, wenn für den nächsten
    /// etwas fehlt, das niemand gerade bringt
    PorterCrew* GetPorterCrew() override { return &porters_; }
    /// Bestellt das Gebäude gerade diese Ware: Kann jemand losgehen, der sie tragen kann?
    bool HasHandsForOrder(GoodType good) const;
    /// Dasselbe ohne die Lagerträger (IsSuppliedByPorters)
    bool HasOwnHandsForOrder(GoodType good) const;
    /// Kann diese Ware nur jemand mitnehmen, der gerade losgehen will: der Ort, an den er geht. Sonst nullptr
    const noRoadNode* GetStopOfStartingTrip(GoodType good) const;
    /// Wer diese Ware holt, die das Gebäude gerade an diesem Ort bestellt (nur wenn HasHandsForOrder). Geht der
    /// Arbeiter selbst, ist er danach unterwegs (State::Fetching)
    nofPorter& ChooseHauler(const noRoadNode& source, GoodType good);
    /// Plätze für Transportmittel (T85): 1 je Person, die zum Holen losgehen kann, also 1 für den Arbeiter und 1 je
    /// Stelle für Träger. 0: Dem Gebäude nützt keins (civ::getUsefulGear)
    unsigned GetNumGearPlaces() const;
    /// Die nützlichen Transportmittel (civ::getUsefulGear), für die es Futter oder Treibstoff gibt oder die keins
    /// brauchen, das liebste zuerst
    std::vector<GoodType> GetUsableGear() const;
    /// Futter oder Treibstoff, den die Werkzeuge und Transportmittel des Gebäudes verbrauchen (fuel in Lua)
    struct FuelNeed
    {
        /// Art (civ::Fuel::kind)
        unsigned kind;
        /// So viel braucht der größte Verbraucher für einen Arbeitsschritt oder den längsten Gang, in Teilen
        /// (civ::Fuel::WARE_PARTS)
        uint64_t atOnce;
        /// So viele Waren fasst der Vorrat
        unsigned places;
        /// Es geht auch ohne: Jeder Verbraucher kann ohne diese Ware arbeiten, aber schlechter. Beispiel: der Wagen
        /// eines Esels (civ::TransportGear::FuelUse)
        bool isOptional;
    };
    std::vector<FuelNeed> GetFuelNeeds() const;
    /// Tools in use (the tools of the tool slots which have their fuel)
    std::vector<GoodType> GetToolsInUse() const;
    /// Output ratio with these tools in use (GetOutputRatio)
    unsigned CalcOutputRatio(const std::vector<GoodType>& tools, helpers::OptionalEnum<GoodType> product) const;
    /// Waren je Schritt in Hundertsteln einer Ware des Eingangs (Index in InputSlot::wares) mit diesen Werkzeugen:
    /// ihre Menge (amount bzw. amounts) plus inputRatio der Werkzeuge, mindestens 0, höchstens was der Eingang hält
    unsigned CalcWareAmount(unsigned input, unsigned wareIdx, const std::vector<GoodType>& tools,
                            unsigned recipe) const;
    /// Je Werkzeugplatz: Ist ein Werkzeug da, und reicht sein Treibstoff für einen Arbeitsschritt? Ohne wirkt es nicht
    std::vector<bool> GetReadyToolSlots() const;
    /// Werkzeuge in Gebrauch an allen anderen Plätzen als diesem
    std::vector<GoodType> GetToolsOfOtherSlots(unsigned slot) const;
    /// So viele Waren passen noch in den Vorrat dieser Art (mit denen unterwegs)
    unsigned GetNumMissingFuel(const FuelNeed& need) const;
    /// So viele Transportmittel fehlen: höchstens eins für jede Person, die da ist (der Arbeiter und die eingestellten
    /// Träger), und nur, wenn jemand mehr hätte tragen können (PorterCrew::GetNumMissingGear)
    unsigned GetNumMissingGear() const;
    /// Jemand aus dem Gebäude geht jetzt los und kann noch mehr tragen: Er nimmt mit, was fast auf seinem Weg liegt
    void FillTrip();
    /// Der Arbeiter ist mit einem Arbeitsschritt fertig: Fehlt etwas für den nächsten? Dann geht jemand los
    void FetchForNextStep(WorkerFetches workerFetches);
    /// Ein Träger ist wieder frei: Er holt, was Platz hat
    void PorterReady();
    /// Ein neuer Träger ist angekommen
    void PorterArrived();
    /// Der Arbeiter kommt vom Holen zurück
    void CraftsmanBack();
    /// Der Arbeiter kommt nicht zurück (die Straße unter ihm wurde abgerissen)
    void CraftsmanLost();
    /// Der Arbeiter auf dem Weg, um etwas zu holen (sonst nullptr)
    const nofPorter* GetFetchingCraftsman() const { return porters_.GetCraftsman(); }
    /// So viele GFs (10 Minuten) zählt GetFetchLoss
    static constexpr unsigned FETCH_LOSS_GFS = 12000;
    /// So viele GF Arbeitszeit hat das Holen in den letzten 10 Minuten gekostet (seit dem letzten neuen Träger)
    unsigned GetFetchLoss() const;
    void ResetFetchLoss();
    /// Zusätzliches Arbeitstempo in Prozent durch Träger, die im Haus helfen, im Mittel der letzten Arbeitsschritte
    unsigned GetAverageHelpSpeed() const { return averageHelp_ / 16u; }
    /// Ein Produkt, das die Plantage selbst als Saatgut braucht, kommt gleich in ihren Vorrat statt an die Fahne.
    /// False: Sie braucht es nicht oder hat keinen Platz
    bool KeepOwnSeed(GoodType good);
    /// Die nächste Ware dieser Art, die das Gebäude als Ziel bekommt, gehört in diesen Eingang (TakeWare)
    void ExpectInput(unsigned input, GoodType good) { expectedInput_ = {good, static_cast<int>(input)}; }

    /// Berechnet Punktewertung für Ware type
    unsigned CalcDistributionPoints(GoodType type);

    /// Wird aufgerufen, wenn eine neue Ware zum dem Gebäude geliefert wird (nicht wenn sie bestellt wurde vom Gebäude!)
    void TakeWare(Ware* ware) override;
    MissingWares GetMissingWares(const std::vector<GoodType>& ordering) const override;

    /// Bestellte Waren
    bool AreThereAnyOrderedWares() const;
    /// Number of wares of the input on the way to the building
    unsigned GetNumOrderedWares(unsigned input) const { return static_cast<unsigned>(inputs_[input].ordered.size()); }

    /// Civilization mode: True if this is a library (workshop from lua storing knowledge media)
    bool IsLibrary() const;
    /// Library: Maximum number of stored media (0 if no library)
    unsigned GetLibraryCapacity() const;
    /// Library: Stored media per ware
    const std::map<GoodType, unsigned>& GetLibraryMedia() const { return libraryMedia_; }
    /// Library: Number of stored media
    unsigned GetNumLibraryMedia() const;
    /// Library: Nimmt sie jetzt noch ein Stück dieses Mediums? Sie arbeitet, hat Platz, und ihr Wissenspunktefaktor für
    /// das Medium ist über 0 (civ::Content::GetMediaFactor)
    bool TakesMedium(GoodType medium) const;
    /// Library: Number of media on the way to the library
    unsigned GetNumOrderedLibraryMedia() const { return static_cast<unsigned>(libraryOrderedMedia_.size()); }

    /// Tool reform: Tools of the building (empty without the tool reform)
    const std::vector<ToolSlot>& GetToolSlots() const { return toolSlots_; }
    /// Work speed in percent of the normal speed with the tools in the building. Always 100 without the tool reform
    unsigned GetWorkSpeed() const;
    /// Bevölkerung: Faktor in Prozent nach der Zufriedenheit im Zuhause des Arbeiters. Sonst 100
    unsigned GetSatisfactionSpeed() const;
    /// Called by the worker when he wants to start a work step. Returns false if the building can not work with its
    /// tools (speed 0). Otherwise the tools wear out and the speed of this step is set
    bool BeginWorkStep();
    /// Duration of a part of the current work step at its work speed
    unsigned ScaleWorkDuration(unsigned gfs) const;
    /// Civilization mode: Wares per work step in hundredths: ratio of the building plus the bonus of its tools in use
    /// (with their bonus for the product if given), at least 0 and at most MAX_OUTPUT_RATIO (8 wares). Always 100
    /// outside the civilization mode
    unsigned GetOutputRatio(helpers::OptionalEnum<GoodType> product = std::nullopt) const;
    /// The same with the tools in use when the current work step began
    unsigned GetStepOutputRatio(helpers::OptionalEnum<GoodType> product) const;
    /// Called by the worker when the current work step was done on the product: The output ratio of the step is
    /// saved for this product. Returns how many of it are made (saved steps / work steps of the product, 0 if they do
    /// not suffice yet), the rest stays saved for the product. harvestPercent: siehe TakeRecipeProducts
    unsigned TakeNumProducts(GoodType product, unsigned harvestPercent = 100);
    /// Gruppen (recipes): Der Arbeitsschritt der gewählten Gruppe ist fertig. Jedes ihrer Produkte (erforscht, bei
    /// tree nur mit der gefällten Baumart) kommt einen Schritt weiter; zurück kommen die fertigen Waren in der
    /// Reihenfolge der Spieldaten. mainWare: die erste davon (Holzfäller: das Holz der gefällten Art). Danach ist
    /// keine Gruppe mehr gewählt
    /// huntedAnimal: Tierart, die der Jäger erlegt hat. Produkte mit animal gibt es nur bei ihren Arten, und ihr
    /// Ertrag (yield) vervielfacht alle Produkte ohne feste Menge
    /// harvestPercent: So viel Prozent der üblichen Menge bringt das geerntete Feld (Klima und Dünger, T9). Das eigene
    /// Saatgut kommt immer voll zurück, sonst stürbe eine Pflanze an einem schlechten Ort aus. Bruchteile werden
    /// angespart wie bei outputRatio
    std::vector<GoodType> TakeRecipeProducts(GoodType mainWare, std::optional<unsigned> felledTree,
                                             std::optional<unsigned> huntedAnimal = std::nullopt,
                                             unsigned harvestPercent = 100);
    /// So viele Stück dieses Produkts der Gruppe macht der laufende Arbeitsschritt
    unsigned GetNumMadeInStep(unsigned recipe, const civ::RecipeProduct& product, GoodType ware,
                              std::optional<unsigned> huntedAnimal = std::nullopt, unsigned harvestPercent = 100) const;
    /// Zucht: die Tierart, die er hält (Nummer in civ::Capture::breeds). Ein Hof mit nur einer Art: 0. Nichts: kein Hof
    /// oder noch keine gewählt
    std::optional<unsigned> GetBreed() const;
    /// Hof: So viel Prozent der üblichen Menge bringt die Tierart dieser Gruppe im Klima hier (civ::getBreedYield)
    unsigned GetBreedYield(unsigned recipe) const;
    /// Hof mit mehreren Arten ohne ein einziges Tier (auch keins unterwegs): wählt die beste, mit der er hier anfangen
    /// kann (civ::chooseBreed). Gibt es keine, hat er danach keine. Mit Tieren bleibt es bei seiner Art
    void ChooseBreed();
    /// Hof mit mehreren Arten (civ::updateBreeds): Er hält ab jetzt diese Art. Die alten Tiere kommen als Ware an die
    /// Fahne. False: gerade nicht möglich (er arbeitet, Tiere sind unterwegs, oder die Fahne ist voll)
    bool ChangeBreed(unsigned breed);
    /// Hof mit mehreren Arten: Er hat mindestens ein Zuchttier, oder es ist unterwegs
    bool HasBreeders() const;
    unsigned GetBetterBreedSince() const { return betterBreedSince_; }
    void SetBetterBreedSince(unsigned gf) { betterBreedSince_ = gf; }
    /// Hof: So viel Prozent ihres Futters findet die Tierart dieser Gruppe auf der Weide (civ::findPastureShares)
    unsigned GetPastureShare(unsigned recipe) const;
    /// Zucht (capture): so viele Zuchttiere fehlen noch im Gebäude. Andere Gebäude: 0
    unsigned GetNumMissingBreeders() const;
    /// Zucht: so viele fehlen noch und sind auch nicht als Ware unterwegs
    unsigned GetNumBreedersToCatch() const;
    /// Zucht: bestellt die fehlenden Zuchttiere sofort, soweit sie in einem Lager liegen. Sonst käme die Bestellung
    /// erst, wenn ihr Eingang an der Reihe ist, und der Züchter finge ein Wildtier, obwohl Tiere im Lager liegen
    void OrderBreeders();
    /// Zucht: Der Züchter bringt ein gefangenes Tier. False: Es gibt keinen Platz mehr dafür
    bool AddBreeder(GoodType good);
    /// Weide (graze an einem Eingang): Die Herde hat eine Einheit gefressen. Sie zählt wie eine Ware dieses Eingangs
    /// mit der üblichen Menge (amount), auch für spätere Schritte
    void AddGrazed(unsigned recipe);
    /// Die Gruppe, für die die Herde auf die Weide geht: die beste gewollte, der nur noch Futter fehlt, das auf der
    /// Weide wächst. Nichts: Es fehlt etwas anderes, oder das schon gefressene Gras reicht noch für den nächsten
    /// Schritt
    std::optional<unsigned> GetRecipeToGraze() const;
    std::optional<unsigned> GetChosenRecipe() const { return chosenRecipe_; }
    /// Gebäude, dessen Gruppen Verschiedenes nehmen oder pflanzen (LuaWork::HasSeveralSources): Kommt die Gruppe an
    /// diesem Platz infrage (F-203, Nutzer 2026-12-24)? Plantage: Ihre Pflanze kann im Umkreis wachsen, und der Spieler
    /// hat Saatgut davon oder sie steht im Umkreis. Mine und Sammler: Ihr Erz oder Vorkommen liegt im Umkreis. Andere
    /// Gebäude: ja
    bool HasSourceForRecipe(unsigned recipe) const;
    /// Kann die Pflanze der Gruppe hier wachsen (civ::canPlantGrowAt)? Ob es Saatgut gibt, zählt nicht
    bool CanPlantGrowHere(unsigned recipe) const;
    /// Bestimmt neu, was es an diesem Platz gibt (civ::findSourcesAt) und wie gut die Pflanzen hier wachsen
    void UpdateSources();
    /// Plantage: So gut wächst die Pflanze der Gruppe hier, in Prozent (civ::findPlantGrowthAt). Andere Gebäude: 100
    unsigned GetPlantGrowth(unsigned recipe) const
    {
        return recipe < plantGrowth_.size() ? plantGrowth_[recipe] : 100u;
    }
    /// Gibt es hier die Quelle mit dieser Nummer (Gruppe, beim Holzfäller Baumart, beim Jäger Tierart)? Gebäude, die
    /// nichts unterscheiden: ja
    bool IsSourceHere(unsigned idx) const { return idx >= sourcesHere_.size() || sourcesHere_[idx]; }
    /// Gibt es hier überhaupt eine? Gebäude, die nichts unterscheiden: ja
    bool HasAnySourceHere() const;
    /// Plantage mit mehreren Pflanzen: Der Eingang nimmt Saatgut, das die Plantage selbst wieder liefert. Alle diese
    /// Eingänge teilen sich einen Vorrat (GetNumMissingSeeds)
    bool IsSharedSeedInput(unsigned input) const;
    /// So viel Saatgut fehlt der Plantage noch: Von allen Pflanzen, die sie gerade anbauen will, soll zusammen so viel
    /// da sein, wie ein Eingang fasst (Nutzer, F-203). Beispiel: 6 NewWorldCottonSeed im Gebäude: Es fehlt keins, auch
    /// wenn sie Lin anbauen würde
    unsigned GetNumMissingSeeds() const;
    /// Plantage mit mehreren Pflanzen: je Gruppe ihr Saatgut im Gebäude und unterwegs. Andere Gebäude: überall 0
    std::vector<unsigned> CountSeeds() const;
    /// Plantage mit mehreren Pflanzen, nach jeder Rechnung der Gesamtverteilung (Nutzer 2027-01-01): Bringt eine
    /// Pflanze der Wirtschaft mindestens ein Viertel mehr (civ::calcSowingWorth) als alle, deren Saatgut hier liegt,
    /// und gibt es ihr Saatgut, holt die Plantage es, auch wenn ihr Vorrat mit anderem voll ist. Beispiel: Hier liegen
    /// 6 RyeSeed, und die Brewery braucht dringend Barley. Ohne diese Regel säte sie weiter Rye, solange davon
    /// irgendetwas gebraucht wird
    void UpdateBetterSeed();
    /// Kann der Arbeiter oder ein Träger gerade eine Ware des Eingangs holen?
    bool HasHandsForInput(unsigned input) const;
    /// Der Eingang hat noch Platz für eine Ware (mit denen unterwegs)
    bool HasSpaceInInput(unsigned input) const;
    /// Wares of the input in the building and on their way
    unsigned GetNumStoredAndOrdered(unsigned input) const;
    /// So viele GF dauert ein Arbeitsschritt mit den Werkzeugen des Gebäudes
    unsigned GetStepGFs() const;
    void SetChosenRecipe(std::optional<unsigned> recipe) { chosenRecipe_ = recipe; }
    /// Saved work steps of the product in hundredths (productSavings_)
    unsigned GetSavedSteps(GoodType product) const;
    /// Number of the product the current work step makes if it is done on it (by its saved steps and the output ratio
    /// with the tools of the step)
    unsigned GetNumMadeInStep(GoodType product) const;
    /// Workshops from lua: product of the current work step (chosenProduct_)
    helpers::OptionalEnum<GoodType> GetChosenProduct() const { return chosenProduct_; }
    void SetChosenProduct(helpers::OptionalEnum<GoodType> product) { chosenProduct_ = product; }
    /// Number of tools of this ware the building is missing (nothing in use or ordered)
    unsigned GetNumMissingTools(GoodType tool) const;
    /// Tool reform: True if a tool should be ordered for the slot (empty, or a replacement is due)
    bool NeedsToolOrder(const ToolSlot& slot) const;
    /// In den nächsten Minuten bestellt der Platz Ersatz (NeedsToolOrder), wenn das Gebäude durcharbeitet
    bool NeedsToolOrderIn(const ToolSlot& slot, unsigned minutes) const;

    /// Gibt Pointer auf Produktivität zurück
    const unsigned short* GetProductivityPointer() const { return &productivity; }
    /// Produktivität in Prozent: erfolgreiche Arbeitszeit / Soll-Arbeitszeit der letzten Bilanzlänge (WorkTimeMeasure),
    /// alle numProductivityGFs neu berechnet. 0, wenn nichts mehr in Reichweite ist oder es in dieser Zeit gar nicht
    /// arbeiten sollte. Bis 2026-12-29 blieb dann der letzte Wert stehen: Ein ResinTapper, den die Gesamtverteilung
    /// wegen genug Harz angehalten hatte, stand für immer auf 100 %
    unsigned short GetProductivity() const { return productivity; }
    /// Die Messung der Arbeitszeit bis jetzt (Soll, Ist, Wartezeit auf Eingänge, hergestellte Waren). since: nur die
    /// Minuten, die nicht vor diesem GF beginnen
    WorkTimeMeasure::Totals GetWorkTotals(unsigned since = 0) const;
    /// Was es in der letzten Bilanzlänge verbraucht oder hergestellt hat, je Ware, die meisten zuerst (T75)
    std::vector<std::pair<GoodType, unsigned>> GetRecentWares(WorkTimeMeasure::WareFlow flow, unsigned since = 0) const;
    /// Was das Gebäude laut Messung gerade tut
    WorkTimeMeasure::Mode GetWorkMode() const { return workMeasure_.GetMode(); }
    const nofBuildingWorker* GetWorker() const { return worker; }
    /// The worker, to tell him the production is allowed or stopped (distribution of all wares)
    nofBuildingWorker* GetWorkerToNotify() { return worker; }

    /// Stoppt/Erlaubt Produktion (visuell)
    void ToggleProductionVirtual() { disableProductionVirtual = !disableProductionVirtual; }
    /// Stoppt/Erlaubt Produktion (real)
    void SetProductionEnabled(bool enabled);
    /// Fragt ab, ob Produktion ausgeschaltet ist (visuell)
    bool IsProductionDisabledVirtual() const { return disableProductionVirtual; }
    /// Fragt ab, ob Produktion ausgeschaltet ist (real)
    bool IsProductionDisabled() const { return disableProduction; }
    /// Stopped by the player or, in the civilization mode, by the distribution of all wares (all its products and
    /// byproducts are not wanted, civ::WareDistribution). It does not work and orders no inputs and tools then
    bool IsProductionStopped() const;
    /// Civilization mode: stopped by the distribution of all wares (not by the player)
    bool IsPausedByDistribution() const;
    static constexpr unsigned NO_GF = 0xFFFFFFFF;
    unsigned GetFinishedGF() const { return finishedGF_; }
    unsigned GetWorkerSinceGF() const { return workerSinceGF_; }
    /// Als sein erster Arbeiter kam. Geht er später und kommt ein anderer, ändert sich das nicht (NO_GF: noch keiner)
    unsigned GetStartedGF() const { return startedGF_; }
    /// Called when there are no more resources
    void OnOutOfResources();
    /// Fängt an NICHT zu arbeiten (wird gemessen fürs Ausrechnen der Produktivität). Der Grund wird hier bestimmt:
    /// angehalten (zählt nicht zur Soll-Arbeitszeit), Eingänge fehlen, oder ein anderer (`flagFull`: die Fahne ist
    /// voll)
    void StartNotWorking(bool flagFull = false);
    /// Hört auf, nicht zu arbeiten, sprich fängt an zu arbeiten (fürs Ausrechnen der Produktivität)
    void StopNotWorking();
    /// Ein neuer Arbeitsschritt beginnt
    void BeginMeasuredStep();
    /// Der Arbeitsschritt hat nichts gebracht (der Fischer hat nichts gefangen, das Tier ist weg): Seine Zeit zählt
    /// nicht zur Produktivität
    void FailMeasuredStep(WorkTimeMeasure::Failure reason);
    /// Der Arbeiter geht hinaus zu seinem Ziel
    void CountTrip();
    /// Bestimmt den Grund, warum das Gebäude nicht arbeitet, neu (das Anhalten durch die Gesamtverteilung oder ein
    /// fehlender Eingang kann sich ändern, ohne dass der Arbeiter etwas tut). Ändert nichts, solange es arbeitet
    void RefreshWorkMode();
    /// Ein Arbeitsschritt läuft: Sein Arbeiter wartet auf nichts
    bool IsWorkStepRunning() const;
    /// Das Gebäude oder seine Bewohner haben 1 Stück verbraucht oder hergestellt (für die Messung)
    void CountWare(WorkTimeMeasure::WareFlow flow, GoodType good);

private:
    /// Warum das Gebäude jetzt nicht arbeitet (Zustand der Messung): angehalten, Eingänge fehlen, oder ein anderer
    /// Grund
    WorkTimeMeasure::Mode GetNotWorkingMode(bool flagFull) const;
    /// Library: Order a knowledge medium from a warehouse if there is space left
    void OrderLibraryMedium();
    /// Zivilisationsmodus: Jemand kann für diesen Eingang oder diesen Werkzeugplatz (-1: keiner davon) losgehen und
    /// diese Ware tragen
    bool HasHandsFor(int input, int toolSlot, GoodType good) const;
    /// Dasselbe nur für die eigenen Leute des Gebäudes
    bool HasOwnHandsFor(int input, int toolSlot, GoodType good) const;
    /// Das nächste Lager ist für die eigenen Leute zu weit: Was sie nicht selbst finden, bringt ein Lagerträger
    bool IsSuppliedByPorters() const;
    /// Lohnt es sich, dass ein Träger jetzt für diesen Eingang oder Werkzeugplatz (-1: keiner davon) losgeht und diese
    /// Ware holt (F-237 „Gänge bündeln“)? Ja, wenn
    /// - an der nächsten Quelle dieser Ware so viel für das Gebäude bereitliegt, dass seine Ladung voll wird, oder
    /// - der Vorrat des Eingangs nicht länger reicht als der Gang, oder
    /// - ein Werkzeug fehlt oder vor dem Ende eines langen Gangs kaputt ist.
    /// Sonst wartet er im Haus und hilft. Für Transportmittel, Zuchttiere und Wissensmedien geht er immer.
    /// Beispiel: Die Mill hat Getreide für 5 Minuten, der Gang dauert 1 Minute. Er geht erst, wenn 3 Getreide fehlen,
    /// denn so viele passen in zwei Hände
    bool IsWorthATrip(int input, int toolSlot, GoodType good) const;
    /// Berechnet, für welche Waren welcher Eingänge es sich gerade lohnt (tripCheck_)
    void UpdateTripCheck() const;
    /// Ein freier Träger, der diese Ware jetzt holen kann und für den sich der Gang lohnt, sonst nullptr
    nofPorter* FindFreePorterFor(int input, int toolSlot, GoodType good) const;
    /// Der Arbeiter wartet im Gebäude und dürfte für diesen Eingang oder Werkzeugplatz gehen, weil der nächste
    /// Arbeitsschritt ihn braucht. Er kann diese Ware tragen
    bool CanWorkerFetch(int input, int toolSlot, GoodType good) const;
    /// Ohne weitere Waren in diesem Eingang (auch auf dem Weg) kann der nächste Arbeitsschritt nicht beginnen. Mehrere
    /// Gruppen (recipes): der nächste Schritt der besten Gruppe, deren Waren es gibt. Beispiel: Milk ist mehr wert als
    /// Cattle und braucht einen Bucket, im Lager liegt einer: Er holt ihn, obwohl das Futter für Cattle schon da ist
    bool IsInputMissing(unsigned input) const;
    /// Eine Ware dieses Eingangs liegt in einem Lager oder ohne Ziel an einer Fahne
    bool IsInputAvailable(unsigned input) const;
    /// Alles, was für den nächsten Arbeitsschritt fehlt, ist auf dem Weg (Werkzeug oder Waren)
    bool IsMissingOnTheWay() const;
    /// Alle Waren, die für den nächsten Arbeitsschritt fehlen, sind auf dem Weg (mit Gruppen: für eine gewollte Gruppe)
    bool AreMissingWaresComing() const;
    /// Bestellt alles, wofür jemand gehen kann: Werkzeuge, Transportmittel, dann Eingänge
    void OrderAll();
    /// Bestellt, was die Eingänge brauchen und jemand holen kann
    void OrderInputs();
    /// Eingänge, die das Gebäude selbst bestellt: immer den, der für die wenigsten Arbeitsschritte reicht. optional:
    /// nur die, ohne die es auch arbeitet (Dünger, nur Überschuss), sonst nur die anderen
    void OrderOwnInputs(bool optional);
    /// Bestellt fehlende Transportmittel und Ersatz für fast abgenutzte
    void OrderGear();
    /// Bestellt Futter und Treibstoff. Nur dafür geht ein Träger erst los, wenn der Vorrat für den nächsten
    /// Arbeitsschritt oder Gang nicht mehr reicht, sonst nimmt er es mit, wenn er ohnehin geht
    void OrderFuel();
    /// Reicht der Vorrat dieser Art, mit dem unterwegs, nicht mehr für den nächsten Arbeitsschritt oder Gang?
    bool IsFuelLow(unsigned kind) const;
    /// Kein Träger ist angestellt, und jedes Transportmittel im Gebäude steht still, eins davon wegen dieser Art
    /// Futter. Dann geht der Arbeiter dafür los. Sonst käme es nie, wenn seine Waren die Hände immer füllen. Beispiel:
    /// Ein Sägewerk ohne Träger holt je Gang 1 Stamm, daneben passt kein Futter. Mit dem Esel trägt er danach 3 Stämme
    bool NeedsFuelForGear(unsigned kind) const;
    /// Geht gerade jemand los, der mit einem Transportmittel noch mehr für die Eingänge holen könnte, und keins ist
    /// frei? Dann fehlt eins (PorterCrew::GearWasMissing)
    void CheckIfGearIsMissing();
    /// Der, der gerade losgehen will und diese Ware für diesen Eingang (-1: keiner) noch mitnehmen kann. Zuerst einer,
    /// der schon an diesen Ort geht. Hält er Platz für Futter frei (heldForFuel_), gilt das für alle Waren, die der
    /// nächste Arbeitsschritt nicht braucht
    nofPorter* FindStarting(const noRoadNode* location, int input, GoodType good) const;
    void SetWorkMode(WorkTimeMeasure::Mode mode);
    /// Tempo eines Arbeitsschritts mit den Trägern, die beim Beginn im Haus sind und helfen
    unsigned AddHelp(unsigned speed);
    /// Eingang einer Plantage, in den diese Ware als eigenes Saatgut gehört und der Platz hat. -1: keiner
    int FindOwnSeedInput(GoodType good) const;
    /// Library: True if the ware is a knowledge medium
    static bool IsKnowledgeMedium(GoodType good);
    /// Tool reform: Tools of this building type (none without the tool reform)
    const civ::BuildingTools& GetToolsDesc() const;
    /// Tool reform: Order missing tools and replacements for tools which are nearly broken
    void OrderTools();
    /// Tool reform: Start the event which orders tools if there are tools and it is not running
    void StartToolOrderEvent();
    /// Order one ware for the input from the next warehouse having any of its wares
    Ware* OrderInput(unsigned input);
    /// Plantage: bestellt 1 Saatgut, wenn welches fehlt: von der Pflanze, die sie als Nächstes am liebsten hätte und
    /// von der Saatgut in einem Lager liegt. Reicht es nicht für alle, lässt sie es der Plantage, die am meisten daraus
    /// macht (civ::isSeedForBetterPlace)
    Ware* OrderSeed();
    /// Nimmt der Eingang diese Ware? Ein Platz „nur Überschuss“ (InputSlot::surplusOnly) nur Waren, die die
    /// Gesamtverteilung des Spielers gerade nicht will, und nie ein Produkt dieses Gebäudes
    bool AcceptsWare(unsigned input, GoodType good) const;
};

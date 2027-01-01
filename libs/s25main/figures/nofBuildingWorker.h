// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "buildings/nobUsual.h"
#include "civ/Knowledge.h"
#include "figures/noFigure.h"
#include "gameTypes/GoodTypes.h"
#include <optional>
#include <vector>

class nobUsual;
class nobBaseWarehouse;
class SerializedGameData;
namespace civ {
struct Products;
}

/// Repräsentiert einen Arbeiter in einem Gebäude
class nofBuildingWorker : public noFigure
{
public:
    /// Was der gerade so schönes macht
    enum class State : uint8_t
    {
        FigureWork,                         /// Arbeiten der noFigure (Laufen zum Arbeitsplatz, Rumirren usw)
        EnterBuilding,                      /// Betreten des Gebäudes
        Waiting1,                           /// Warten, bis man anfängt zu produzieren
        Waiting2,                           /// Warten nach dem Produzieren, bis man Ware rausträgt (nur Handwerker)
        CarryoutWare,                       /// Raustragen der Ware
        Work,                               /// Arbeiten
        WaitingForWaresOrProductionStopped, /// Warten auf Waren oder weil Produktion eingetellt wurde
        WalkToWorkpoint,                    /// Zum "Arbeitspunkt" laufen (nur Landarbeiter)
        WalkingHome,                        /// vom Arbeitspunkt zurück nach Hause laufen (nur Landarbeiter)
        WaitForWareSpace,                   /// auf einen freien Platz an der Flagge vor dem Gebäude warten
        HunterChasing,                      /// Jäger: verfolgt das Tier bis auf eine gewisse Distanz
        HunterFindingShootingpoint,  /// Jäger: sucht einen Punkt rund um das Tier, von dem er es abschießen kann
        HunterShooting,              /// Jäger: Tier erschießen
        HunterWalkingToCadaver,      /// Jäger: Zum Kadaver laufen
        HunterEviscerating,          /// Jäger: Tier ausnehmen
        CatapultTargetBuilding,      /// Katapult: Dreht den Katapult oben auf das Ziel zu und schießt
        CatapultBackoff,             /// Katapult: beendet schießen und dreht Katapult in die Ausgangsstellung zurück
        HunterWaitingForAnimalReady, /// Hunter: Arrived at shooting pos and waiting for animal to be ready to
                                     /// be shot
        SkinnerWalkingToCarcass,     /// Skinner: walk to carcass
        SkinnerSkinningCarcass,      /// Skinner: get skin from carcass
        /// Zivilisationsmodus: Er holt selbst eine Ware. Unterwegs ist dafür eine eigene Figur (nofPorter), diese hier
        /// wartet unsichtbar im Gebäude
        Fetching,
        /// Zivilisationsmodus: Er macht Pause. Unterwegs ist dafür eine eigene Figur (nofVillager), diese hier wartet
        /// unsichtbar im Gebäude
        OnBreak,
        /// Züchter: geht mit der Herde auf die Weide
        WalkToPasture,
        /// Züchter: Die Herde frisst
        Grazing,
    };
    friend constexpr auto maxEnumValue(State) { return State::Grazing; }

protected:
    State state;

    /// Arbeitsplatz (Haus, in dem er arbeitet)
    nobUsual* workplace;

    // Ware, die er evtl gerade trägt
    helpers::OptionalEnum<GoodType> ware;

    /// Hat der Bauarbeiter bei seiner Arbeit Sounds von sich gegeben (zu Optimeriungszwecken)
    bool was_sounding;
    /// Civilization mode: All wares still to put at the flag (front = `ware`): all wares the work step made (several of
    /// one product by the output ratio, all products of a recipe). Empty while `ware` is set: only `ware`
    std::vector<GoodType> carryList_;

    /// To be called by derived classes right after a work step was done on `ware` (or produced nothing).
    /// Civilization mode: The output ratio of the step is saved for this ware (nobUsual::TakeNumProducts). Clears
    /// `ware` if its saved steps do not suffice yet, otherwise the step yields this many of `ware` (all the same ware,
    /// Nutzer, 2026-11-25). Mit Gruppen (recipes) bringt der Schritt jedes Produkt der gewählten Gruppe weiter
    /// (nobUsual::TakeRecipeProducts), `ware` ist dann die erste fertige Ware. Mines and harvesters take exactly one
    /// unit of their resource per work step, whatever the output ratio (Nutzer, 2026-11-24)
    void ProducedWare();

    /// wird von abgeleiteten Klassen aufgerufen, wenn sie die Ware an der Fahne vorm Gebäude ablegen wollen (oder auch
    /// nicht) also fertig mit Arbeiten sind
    void WorkingReady();
    /// wenn man beim Arbeitsplatz "kündigen" soll, man das Laufen zum Ziel unterbrechen muss (warum auch immer)
    void AbrogateWorkplace() override;
    /// Tries to start working.
    /// Checks preconditions (production enabled, wares available...) and starts the pre-Work-Waiting period if ok
    virtual void TryToWork();
    /// Zivilisationsmodus: Fehlt etwas für den nächsten Arbeitsschritt, das niemand gerade bringt, holt er es selbst.
    /// Nur zwischen zwei Arbeitsschritten im Gebäude aufrufen. True: Er ist jetzt unterwegs (State::Fetching). Sonst
    /// wartet er (State::WaitingForWaresOrProductionStopped)
    bool TryToFetch(nobUsual::WorkerFetches fetches = nobUsual::WorkerFetches::NextStep);
    /// Zivilisationsmodus (T107 „Pendeln“): Ist es Zeit für eine Pause, geht er jetzt nach Hause (State::OnBreak). Nur
    /// zwischen zwei Arbeitsschritten im Gebäude aufrufen. Eine Ware, die er nicht ablegen konnte, bleibt so lange im
    /// Gebäude
    bool TryToRest();
    /// Returns true, when there are enough wares available for working.
    /// Note: On false, we will wait for the next ware or production change till checking again
    virtual bool AreWaresAvailable() const;
    /// Duration of the work outside of the building which is not changed by the work speed of the building (tool
    /// reform). The waiting time before is changed for it instead. 0: the worker works in the building
    virtual unsigned GetOutsideWorkLength() const { return 0; }

    /// Zivilisationsmodus: Produkte des Arbeitsplatzes (Werkstatt oder eingebautes Produktionsgebäude, outputs).
    /// nullptr außerhalb des Modus und bei Gebäuden, deren Produkt der Code festlegt (Tempel, Eselzucht ...)
    const civ::Products* GetCivProducts() const;
    /// Produkt des Arbeitsschritts nach outputChoice: nach der Gesamtverteilung (auch Wissensmedien) oder das eine
    /// Produkt (mit inheritProperties nach der zuletzt aus dem ersten Eingang verbrauchten Ware). Bei einer Wahl nur
    /// Produkte, die mit den Werkzeugen des Schritts eine Ware ergeben (wenn es solche gibt)
    GoodType ChooseProduct(const civ::Products& products);
    /// outputChoice = "knowledge": eins der Medien, gewichtet nach dem Bedarf (civ::getMediaWeights). types: ihre
    /// Wissensarten in derselben Reihenfolge
    GoodType ChooseKnowledgeProduct(const std::vector<GoodType>& media,
                                    const std::vector<civ::KnowledgeType>& types) const;
    /// Gruppen (recipes): wählt die Gruppe des Arbeitsschritts (civ::chooseRecipe) und ihr Wissensmedium und hakt die
    /// Bestellungen ihrer Produkte ab. needsInputs: nur Gruppen, deren Waren im Gebäude liegen (Arbeiter im Gebäude).
    /// Ohne: Er hat draußen gearbeitet und nichts verbraucht (Sammler, Ernte, Kadaver beim Abdecker)
    void ChooseRecipe(const civ::Products& products, bool needsInputs);
    /// Trägt die Gruppe als die des Arbeitsschritts ein, wählt ihr Wissensmedium und hakt die Bestellungen ihrer
    /// Produkte ab
    void StartRecipe(const civ::Products& products, unsigned recipe);
    /// Wählt das Produkt beim Beginn der Arbeit im Gebäude (nofWorkman::StartWorking): Bei einer Wahl
    /// (outputChoice, mehrere Produkte) vor dem Verbrauch der Eingänge (beforeConsume), sonst danach (dann entscheidet
    /// die verbrauchte Ware über das Produkt). Ohne Produkte aus dem Inhalt geschieht nichts
    void ChooseStepProduct(bool beforeConsume);
    /// Der Arbeiter geht hinaus und hat die Gruppe schon beim Losgehen gewählt (LuaWork::HasSeveralSources)
    virtual bool ChoosesRecipeOutside() const { return false; }
    /// Produkt des fertigen Arbeitsschritts: im Zivilisationsmodus das gewählte bzw. das nach den Produkten des
    /// Gebäudes (outputs), sonst `original` (das Produkt des Originalspiels). Ein Schild wird das Schild des Volkes
    helpers::OptionalEnum<GoodType> TakeStepProduct(helpers::OptionalEnum<GoodType> original);
    /// Der Arbeiter hat eine eigene Grafik, um diese Ware zu tragen (GetCarryID). Sonst trägt er sie wie ein Träger
    /// (z.B. ein Holzfäller, der eine andere Ware als Holz bringt)
    virtual bool HasCarryGraphic(GoodType good) const;
    /// Zeichnet den Arbeiter mit einer Ware ohne eigene Grafik wie einen Träger. false: die Ware hat eine eigene
    /// Grafik (oder er trägt nichts), es wurde nichts gezeichnet
    bool DrawCarryingOtherWare(DrawPoint drawPt);

private:
    /// Wares to put at the flag when carrying out `ware`: carryList_ or only the ware itself
    std::vector<GoodType> GetWaresToCarryOut() const;
    /// True if the flag has space for the wares put there together (GetNumWaresToPutNow)
    bool HasSpaceForWaresAtFlag() const;
    /// Number of wares put at the flag together: all of them, but at most as many as may lie there
    /// (rttr:SetFlagWorkLimit, a full flag without it)
    static unsigned GetNumWaresToPutNow(std::size_t numWares);
    /// Create the ware at the flag in front of the workplace and send it on its way
    void PutWareAtFlag(GoodType good);

    /// von noFigure aufgerufen
    void Walked() override;      // wenn man gelaufen ist
    void GoalReached() override; // wenn das Ziel erreicht wurde
    void BreakOver() override;
    /// Er ist mit einer Ware im Gebäude: Er trägt sie hinaus, sobald an der Fahne Platz ist
    void WaitForSpaceAtFlag();

protected:
    /// Malt den Arbeiter beim Arbeiten
    virtual void DrawWorking(DrawPoint drawPt) = 0;
    static constexpr unsigned short CARRY_ID_CARRIER_OFFSET = 100;
    /// Ask derived class for an ID into JOBS.BOB when the figure is carrying a ware
    /// Use GD_* + CARRY_ID_CARRIER_OFFSET for using carrier graphics
    virtual unsigned short GetCarryID() const = 0;
    /// Laufen an abgeleitete Klassen weiterleiten
    virtual void WalkedDerived() = 0;
    /// Arbeit musste wegen Arbeitsplatzverlust abgebrochen werden
    virtual void WorkAborted();
    /// Arbeitsplatz wurde erreicht
    virtual void WorkplaceReached();
    /// Baumart, die der Arbeiter für das jetzige Produkt gefällt hat (Holzfäller), für Produkte mit tree
    virtual std::optional<unsigned> GetFelledTree() const { return std::nullopt; }
    /// Tierart, die der Arbeiter für das jetzige Produkt erlegt hat (Jäger), für Produkte mit animal und den Ertrag
    /// des Tiers (yield in rttr:AddAnimal)
    virtual std::optional<unsigned> GetHuntedAnimal() const { return std::nullopt; }
    /// So viel Prozent der üblichen Menge bringt der jetzige Arbeitsschritt (Plantage: Klima und Dünger des geernteten
    /// Felds, T9). Eigenes Saatgut kommt immer voll zurück
    virtual unsigned GetHarvestPercent() const { return 100; }
    /// Er kommt mit einer Ware ins Gebäude. True: Er lässt sie dort (Züchter mit einem Zuchttier). Sonst wartet er
    /// auf Platz an der Flagge, um sie hinauszutragen
    virtual bool LeaveWareInBuilding() { return false; }

    /// Draws the figure while returning home / entering the building (often carrying wares)
    virtual void DrawWalkingWithWare(DrawPoint drawPt);
    /// Zeichnen der Figur in sonstigen Arbeitslagen
    virtual void DrawOtherStates(DrawPoint drawPt);

public:
    State GetState() const { return state; }
    const nobUsual* GetWorkplace() const { return workplace; }
    noBaseBuilding* GetWorkBuilding() const override { return workplace; }
    void TakeBreakWhileWaiting() override;
    /// Bevölkerung: Er stirbt an seinem Arbeitsplatz, das Gebäude ruft einen neuen Arbeiter. False: Das geht gerade
    /// nicht (er arbeitet oder ist unterwegs)
    bool DieAtWork();
    /// Sein Gebäude ist angehalten: Er gibt die Stelle auf und geht nach Hause (T100). False: Er ist noch beschäftigt
    bool LeaveStoppedWork();
    /// Das Tier, das er jagt oder fangen will, ist weg (von noAnimal aufgerufen)
    virtual void AnimalLost() {}

    nofBuildingWorker(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofBuildingWorker(SerializedGameData& sgd, unsigned obj_id);
    nofBuildingWorker(const nofBuildingWorker&) = delete;

    void Destroy() override
    {
        RTTR_Assert(!workplace);
        noFigure::Destroy();
    }
    void Serialize(SerializedGameData& sgd) const override;

    void Draw(DrawPoint drawPt) override;

    /// Wenn eine neue Ware kommt oder die Produktion wieder erlaubt wurde, wird das aufgerufen
    void GotWareOrProductionAllowed();
    /// Wenn wieder Platz an der Flagge ist und eine Ware wieder rausgetragen werden kann
    bool FreePlaceAtFlag();
    /// Er geht selbst etwas holen
    void StartFetching();
    /// Er ist vom Holen zurück im Gebäude
    void BackFromFetching();
    /// Er kommt vom Holen nicht zurück: Die Figur im Gebäude verschwindet, die auf der Straße ist er
    void VanishWhileFetching();
    /// Wenn das Haus des Arbeiters abbrennt
    void LostWork();
    /// Wird aufgerufen, nachdem die Produktion in dem Gebäude, wo er arbeitet, verboten wurde
    void ProductionStopped();
};

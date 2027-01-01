// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/OptionalEnum.h"
#include "nodeObjs/noMovable.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/RoadPathDirection.h"
#include <cstdint>
#include <utility>
#include <vector>

class noBaseBuilding;
class ResourceId;
class RoadSegment;
class noRoadNode;
class nobBaseWarehouse;
class glArchivItem_Bob;
class nofVillager;
enum class Job : uint8_t;
enum class GoodType : uint16_t;

enum class FigureState : uint8_t
{
    GotToGoal,
    GoHome,
    Wander,
    Job
};
constexpr auto maxEnumValue(FigureState)
{
    return FigureState::Job;
}

class SerializedGameData;

// Stellt einen Menschen dar
class noFigure : public noMovable
{
protected:
    FigureState fs; // aktueller Status
    Job job_;       // Beruf(sart)
    unsigned char player;

    // Straßenlaufzeug: (nur genutzt beim Laufen im Straßennetz!)

    const RoadSegment* cur_rs; /// Straße, auf der er gerade läuft
    unsigned short rs_pos;     /// Position auf der aktuellen Straße (Wegstück)
    bool rs_dir;               /// von welcher Seite er auf die Straße läuft

    // Befindet sich die Figur gerade auf einem Schiff?
    bool on_ship;

    /// zu welcher Flagge er laufen soll
    noRoadNode* goal_;
    /// ist der Platz davor besetzt (z.B. durch Kampf), muss er warten (Stehen bleiben), sowohl genau auf einem
    /// Wegpunkt, also auch beliebig dazwischen!
    bool waiting_for_free_node;

    // nur bei FigureState::Wander von Bedeutung:
    /// Restlicher Weg für das Rumirren (0xFFFF wenn schon auf dem Weg zu einer Flagge!)
    unsigned short wander_way;
    /// Wieviel (erfolglose) Rumirr-Flaggensuch-Versuche hat es schon gegeben (nach bestimmter Zahl Figur sterben
    /// lassen)
    unsigned short wander_tryings;
    /// Falls eine Flagge gefunden wurde, Zielpunkt, der Flagge
    MapPoint flagPos_;
    /// Obj-ID der (damaligen) Flagge, (evtl wurde sie zwischendurch abgerissen)
    unsigned flag_obj_id;
    /// Wenn der Typ aus einem Lagerhaus geflohen ist, Obj-ID des abbrennenden Lagerhauses zur
    /// Kommunikation mit anderen Kollegen, die ebenfalls flüchten --> "Kollektivwegfindung", ansonsten ist das
    /// 0xFFFFFFFF
    unsigned burned_wh_id;

    static const RoadSegment emulated_wanderroad;

    /// Speichert letzten Animationsframes (zum Abspielen von Sounds)
    unsigned last_id;

    /*
       The armor variable must be a member of noFigure. Otherwise a circular dependency
       between objects during object deserialization exists. If a soldier is sent to a military building from a
       warehouse, the soldier is inserted into the ordered_troops list of the military building. This soldier is also in
       the leave queue of the warehouse after some time. When the game is stored in this state a circular dependency
       exists.

       What happens during deserialization?

       The warehouse is deserialized first. And therefore deserialization of the soldier in the leave queue will start.
       The deserialization is done by going up the class hierarchy. In the top base class GameObject the new object is
       inserted into the líst of already deserialized objects. But at this time the object is not yet fully constructed.
       In the base class noFigure the goal for the soldier is deserialized. The goal is a military building and holds
       the ordered_troops list. When this list is deserialized we try to deserialize the soldier, we are currently
       creating, again. Because the soldier is in the líst of already deserialized objects we get back a reference to
       this instance from the list instead of creating it new. The soldier is inserted into the ordered_troops list.
       Because this list is a sorted list a comparator is called to do the insertion. The comparator in this case is the
       ComparatorSoldiersByRank. This comparator uses the rank of the soldier, the objectId and the armor for
       comparison. But at this time the armor variable in a subclass of noFigure is not yet deserialized
       and has a random value. This leads to wrong insertion into the sorted list. And later on to a wrong application
       state. Because after loading, when in the game the ordered soldier reaches the building the removing from the
       ordered_troops list will fail. This problem does not exist for the rank of the soldier. Because the rank of a
       soldier depends on the job id, which is deserialized in noFigure before the goal is deserialized.
    */
    bool hasArmor_;
    /// Zivilisationsmodus: Behausung, in der dieser Siedler wohnt (civ::Population). nullptr: Soldat, kein Zuhause oder
    /// Spiel ohne Behausungen
    noBaseBuilding* home_ = nullptr;
    /// Pendeln (T107): Ab diesem GF geht er für eine Pause nach Hause, sobald er mit dem fertig ist, was er gerade tut.
    /// 0: Er hat noch nicht angefangen zu arbeiten
    unsigned nextBreakGF_ = 0;
    /// Er macht Pause: Diese Figur ist er unterwegs, er selbst wartet so lange unsichtbar am Arbeitsplatz
    nofVillager* onBreak_ = nullptr;
    /// Zivilisationsmodus: Werkzeuge, die er noch in ein Lager bringt: aus seinem zerstörten Gebäude oder das seines
    /// alten Berufs
    std::vector<GoodType> carriedTools_;
    /// Er geht zuerst in dieses Lager, holt dort sein Werkzeug und gibt carriedTools_ ab, dann an sein Ziel (T107,
    /// Nutzer 2026-12-30). Ungültig: Er geht gleich an sein Ziel
    MapPoint toolStore_ = MapPoint::Invalid();

    explicit noFigure(const noFigure&) = default;

    /// Er geht ab jetzt über die Straßen nach Hause: in ein Lager oder eine Behausung (GamePlayer::FindHomeFor)
    void SetGoalHome(noBaseBuilding& home);

    /// Er steht an seinem Arbeitsplatz und kann gehen: Ist es Zeit für eine Pause? Dann zurück kommt die Figur, die für
    /// ihn nach Hause geht (nofVillager::StartBreak). Vorher muss er seinen Zustand ändern. nullptr: keine Pause
    nofVillager* TakeBreak(noBaseBuilding& workplace);
    /// Er verliert in der Pause seine Arbeit: Ab jetzt steht er selbst da, wo er unterwegs war, und irrt von dort
    /// umher. Zu Hause bleibt er gleich dort. Vorher darf er keinen Arbeitsplatz mehr haben
    void LoseWorkOnBreak();

private:
    /// abgeleitete Klassen informieren, wenn ...
    virtual void GoalReached() = 0; // das Ziel erreicht wurde
    virtual void Walked() = 0;      // man gelaufen ist

    /// Die Pause ist vorbei, er ist wieder an seinem Arbeitsplatz
    virtual void BreakOver() {}

    /// Für alle restlichen Events, die nicht von noFigure behandelt werden
    virtual void HandleDerivedEvent(unsigned id) = 0;

    /// Gibt den Sichtradius dieser Figur zurück (0, falls nicht-spähend)
    virtual unsigned GetVisualRange() const;

    /// Lager, in das er vor seinem Ziel geht. Steht er darin, gibt er dort seine Werkzeuge ab. nullptr: keins
    nobBaseWarehouse* GetStoreOnTheWay();

    /// Unterfunktion von Wander --> zur Flagge irren
    void WanderToFlag();
    /// Unterfunktion von Wander --> zur Flagge irren
    // void WanderToFlagFailedTrade();

    /// Sichtbarkeiten berechnen für Figuren mit Sichtradius (Soldaten, Erkunder) vor dem Laufen
    void CalcVisibilities(MapPoint pt);

protected:
    /// In aktueller Richtung ein Stück zurcklegen
    void WalkFigure();
    /// Schatten der Figur malen
    void DrawShadow(DrawPoint drawPt, unsigned char anistep, Direction dir);

    /// Herumirren
    void Wander();

    /// Herumirren after failed traderoute
    void WanderFailedTrade();

    virtual void AbrogateWorkplace() = 0;

public:
    /// Konstruktor für Figuren, die auf dem Wegenetz starten
    noFigure(Job job, MapPoint pos, unsigned char player, noRoadNode* goal);
    /// Konstruktor für Figuren, die im Job-Modus starten
    noFigure(Job job, MapPoint pos, unsigned char player);

    noFigure(SerializedGameData& sgd, unsigned obj_id);

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;

    void HandleEvent(unsigned id) override;

    /// Ziel setzen
    void SetGoalTonullptr() { goal_ = nullptr; }
    /// Ziel zurückgeben
    noRoadNode* GetGoal() const { return goal_; }

    bool HasArmor() const { return hasArmor_; };
    void SetArmor(bool armor) { hasArmor_ = armor; };

    /// Diese Werkzeuge bringt er in ein Lager
    void TakeTools(std::vector<GoodType> tools) { carriedTools_ = std::move(tools); }
    /// Er gibt alle Werkzeuge ab, die er bei sich hat
    virtual std::vector<GoodType> ReleaseTools();
    virtual bool HasToolsToReturn() const { return !carriedTools_.empty(); }
    /// Er holt sein Werkzeug aus diesem Lager, bevor er zu seinem Arbeitsplatz geht. Es ist schon für ihn reserviert:
    /// Das Lager hat es nicht mehr im Bestand
    void VisitStoreFirst(const nobBaseWarehouse& store);
    bool IsVisitingStore() const { return toolStore_.isValid(); }

    /// Getter
    bool GetRoadDir() const { return rs_dir; }
    const RoadSegment* GetCurrentRoad() const { return cur_rs; }
    bool IsWandering() const { return fs == FigureState::Wander; }
    /// Tut was, nachdem er rausgehen soll
    void ActAtFirst();
    /// Legt die Anfangsdaten für das Laufen auf Wegen fest
    void InitializeRoadWalking(const RoadSegment* road, unsigned short rs_pos, bool rs_dir);
    /// Gibt Job-Typ zurück
    Job GetJobType() const { return job_; }
    /// Returns true if this is a soldier (they get some special handling at some points)
    bool IsSoldier() const;

    unsigned CalcWalkAnimationFrame() const;
    DrawPoint InterpolateWalkDrawPos(DrawPoint drawPt) const;

    /// Draw the current walk animation frame from "carrier.bob"
    void DrawWalkingCarrier(DrawPoint drawPt, helpers::OptionalEnum<GoodType> ware, bool fat);
    /// Draw the current walk animation frame from "jobs.bob"
    void DrawWalkingBobJobs(DrawPoint drawPt, Job job);
    /// Draw the current walk animation frame using the start index into the given file
    void DrawWalking(DrawPoint drawPt, glArchivItem_Bob* file, unsigned id, bool fat);
    /// Draw the current walk animation frame using the start index into the given LST archive
    /// See @ref calcWalkFrameIndex
    void DrawWalking(DrawPoint drawPt, const ResourceId& file, unsigned id);
    /// Draw the current walk animation for this figure
    void DrawWalking(DrawPoint drawPt);
    void DrawArmor(DrawPoint drawPt);
    /// Interpoliert die Positon zwischen zwei Knotenpunkten
    DrawPoint CalcFigurRelative() const;
    /// Anfangen zu laufen (Event anmelden, Tür aufmachen ggf)
    void StartWalking(Direction dir);
    /// Starts walking in a random dir and returns whether this was possible
    bool WalkInRandomDir();
    /// Umherirren starten (frei rumlaufen)
    void StartWandering(unsigned burned_wh_id = 0xFFFFFFFF);
    /// Zuhause des Siedlers. Nur civ::Population ändert es
    noBaseBuilding* GetHome() const { return home_; }
    void SetHome(noBaseBuilding* home) { home_ = home; }
    /// Gebäude oder Baustelle, wo er arbeitet oder arbeiten wird. nullptr: keins
    virtual noBaseBuilding* GetWorkBuilding() const { return nullptr; }
    /// Er wartet an seinem Arbeitsplatz auf etwas: Ist es Zeit für eine Pause, geht er jetzt
    virtual void TakeBreakWhileWaiting() {}
    /// Von nofVillager aufgerufen, wenn er zurück ist
    void EndBreak();
    /// Die Figur, die gerade für ihn Pause macht (sonst nullptr)
    const nofVillager* GetBreakFigure() const { return onBreak_; }
    /// Er ist auf dem Weg in ein Lager oder nach Hause, um dort zu bleiben
    bool IsGoingHome() const { return fs == FigureState::GoHome; }
    /// Die Behausung an diesem Punkt, zu der er unterwegs war, gibt es nicht mehr
    void HomeDestroyed(MapPoint homePos);
    /// Auf Straßen(!) nach Hause laufen
    void GoHome(noRoadNode* goal = nullptr);
    /// Aktuellen Weg, auf dem er läuft, fr ungültig erklären
    void CutCurrentRoad() { cur_rs = nullptr; }
    /// Auf Straßen zur Zielflagge laufen
    void WalkToGoal();
    /// Gibt die Straße zurück, auf der man gerade läuft
    const RoadSegment* GetCurrentRoad() { return cur_rs; }
    /// Wird aufgerufen, wenn die Straße unter der Figur geteilt wurde, setzt vorraus, dass die Figur auf der geteilten
    /// Straße läuft!
    void CorrectSplitData(const RoadSegment* rs2);
    /// Wird aufgerufen, wenn die Straße unter der Figur geteilt wurde (für abgeleitete Klassen)
    virtual void CorrectSplitData_Derived();
    /// Lässt die Figur sterben (löst sich auf und hinterlässt ggf. Leiche)
    void Die();
    /// Removes the figure from the players inventory (e.g. when it does not exist anymore)
    void RemoveFromInventory();

    /// Lässt die Figur sterben (löst sich auf und hinterlässt ggf. Leiche) - does not reduce good counts because for
    /// trade routes they have been reduced already.
    void DieFailedTrade();
    /// Mitglied von nem Lagerhaus(Lagerhausarbeiter, die die Träger-Bestände nicht beeinflussen?)
    /// Kann außer bei WarehouseWorker die Default-Definition gelassen werden
    virtual bool MemberOfWarehouse() const { return false; }

    /// Ein Punkt neben der Figur wurde freigegeben --> wenn sie deswegen angehalten ist, kann sie weiterlaufen
    void NodeFreed(MapPoint pt);

    /// Wartet sie auf einen freien Platz?
    bool IsWaitingForFreeNode() const { return waiting_for_free_node; }
    /// Stoppt, wenn er auf diesen Punkt zuläuft
    void StopIfNecessary(MapPoint pt);

    unsigned char GetPlayer() const { return player; }

    bool IsDoingJobWorks() const { return fs == FigureState::Job; }

    void Abrogate(); // beim Arbeitsplatz "kündigen" soll, man das Laufen zum Ziel unterbrechen muss (warum auch immer)

    /// Informiert die Figur, dass für sie eine Schiffsreise beginnt
    void StartShipJourney();
    /// Tells the figure it arrived at a harbor at the given position
    void ArrivedByShip(MapPoint harborPos);
    /// Gibt zurück, ob die Figur auf Straßen läuft zu ihrem Arbeitsplatz o.Ä.
    bool IsWalkingOnRoad() const
    {
        // Nur Träger arbeiten richtig auf Straßen
        if(fs == FigureState::Job)
            return (GetGOT() == GO_Type::NofCarrier);
        else if(fs == FigureState::GoHome || fs == FigureState::GotToGoal)
            return true;
        else
            return false;
    }

    /// Examines the route (maybe harbor, road destroyed?) before start shipping
    /// Returns (maybe new) destination harbor ((0,0) if he doesn't go by ship)
    /// and also the new direction it wants to travel which can be the (otherwise invalid) SHIP_DIR if the figure stays
    /// on board
    MapPoint ExamineRouteBeforeShipping(RoadPathDirection& newDir);

protected:
    /// So viele GF dauert ein Schritt zum nächsten Knoten in der Ebene
    virtual unsigned GetWalkGFs() const { return 20; }

private:
    /// Calculate the index of the current frame for a figure walking in the given direction
    /// The sprites start at `imgSetIndex` and contain 8 images per direction, starting at EAST going clockwise.
    /// Some of the 48 indices might be empty entries in the archive if only specific directions can ever be drawn
    static unsigned calcWalkFrameIndex(unsigned imgSetIndex, Direction dir, unsigned animationStep);
};

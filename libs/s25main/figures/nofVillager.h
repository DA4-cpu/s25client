// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Errand.h"
#include "noFigure.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include <vector>

class noBaseBuilding;
class noFlag;
class noRoadNode;

/// Ein Siedler in seiner freien Zeit (T18 „Wohnhäuser“, T107 „Pendeln“, Nutzer 2026-12-30):
/// - Ein Bewohner ohne Arbeit holt Waren für seinen Haushalt oder trinkt am Ufer. Solange er unterwegs ist, steht er
///   weiter in Dwelling::idle, kann aber keine Arbeit annehmen.
/// - Ein Arbeiter macht Pause: Er geht auf der Straße nach Hause, ruht sich aus, holt, was dem Haushalt fehlt, und geht
///   zurück an die Arbeit. Seine eigentliche Figur (worker_) wartet so lange unsichtbar am Arbeitsplatz, und diese hier
///   ist er unterwegs (wie nofPorter für den Facharbeiter, der Waren holt).
///
/// - Waren: aus einem Lager oder ohne Ziel an einer Fahne (F-269 „Volles Lager“). Er geht hin und zurück nur auf
/// Straßen
///   (Nutzer 2026-12-28). Ändert sich das Straßennetz, sucht er an der nächsten Fahne einen neuen Weg. Führt keiner
///   mehr dorthin, kehrt er um, und die Waren bleiben dort. Wird die Straße unter ihm abgerissen oder führt keine mehr
///   zu seinem Ziel, geht er querfeldein.
/// - Soldaten dürfen ihr Gebäude nicht verlassen (Nutzer 2026-12-30). Gibt es kein Water im Lager, bringt er es ihnen
/// vom
///   Ufer: vom Haus zum Ufer und zurück, dann auf der Straße zu ihnen und heim.
/// - Trinken: Zum Ufer führt keine Straße. Er läuft quer übers Land wie ein Jäger, den Weg bekommt er beim Losgehen
///   und geht ihn genauso zurück.
/// Die Waren sind schon beim Losgehen für ihn reserviert: aus dem Bestand des Lagers genommen oder an der Fahne
/// vorgemerkt (Ware::IsForHome)
class nofVillager : public noFigure
{
public:
    enum class State : uint8_t
    {
        /// Pause: auf dem Weg nach Hause
        ToHome,
        /// Pause: Er ruht sich zu Hause aus (nicht zu sehen)
        Resting,
        /// Er holt etwas für den Haushalt
        Errand,
        /// Pause: auf dem Weg zurück an die Arbeit
        ToWork
    };
    friend constexpr auto maxEnumValue(State) { return State::ToWork; }

    /// Ein Bewohner ohne Arbeit
    nofVillager(Job job, unsigned char player, noBaseBuilding& home);
    /// Der Arbeiter macht Pause. workplace: Hier arbeitet er gerade
    nofVillager(noFigure& worker, noBaseBuilding& workplace, noBaseBuilding& home);
    nofVillager(SerializedGameData& sgd, unsigned obj_id);

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;
    GO_Type GetGOT() const final { return GO_Type::NofVillager; }
    void Draw(DrawPoint drawPt) override;

    /// Der Arbeiter geht in die Pause
    void StartBreak();
    /// Er geht von zu Hause los
    void StartErrand(civ::Errand errand);

    State GetState() const { return state_; }
    noBaseBuilding* GetHomeBuilding() const { return building_; }
    /// Sein Zuhause ist zerstört. Ein Arbeiter geht zurück an die Arbeit, wer keine Arbeit hat, verschwindet beim
    /// nächsten Schritt (er floh schon mit den anderen)
    void HomeLost();
    /// Die Figur, für die er unterwegs ist. nullptr: ein Bewohner ohne Arbeit
    noFigure* GetWorker() const { return worker_; }
    /// Der Arbeiter hat seine Arbeit verloren und steht ab jetzt selbst da, wo dieser hier ist. Er verschwindet
    void WorkerGone();
    /// Ein Bewohner ohne Arbeit wird unterwegs abberufen (gestorben). Er verschwindet beim nächsten Schritt
    void Dissolve();
    /// Er ist zu Hause im Gebäude
    bool IsAtHome() const { return state_ == State::Resting; }

    const std::vector<GoodType>& GetWares() const { return errand_.wares; }
    /// Dafür geht er (Nummer in Content::GetNeeds)
    unsigned GetNeed() const { return errand_.need; }
    bool IsDrinking() const { return state_ == State::Errand && errand_.isDrinking && !errand_.isDelivery; }
    /// Er geht gerade auf Straßen (sonst querfeldein)
    bool IsOnRoads() const { return isOnRoads_; }
    /// Die Straße, auf der er geht, wird abgerissen
    void RoadLost();

private:
    void GoalReached() override {}
    void Walked() override;
    void HandleDerivedEvent(unsigned id) override;
    void AbrogateWorkplace() override {}
    /// Das Gebäude, zu dem er geht oder von dem er zum Ufer ging: Arbeitsplatz oder Zuhause
    noBaseBuilding* GetTargetBuilding() const { return state_ == State::ToWork ? workplace_ : building_; }
    /// Querfeldein zum Gebäude (sonst zum Ufer)
    bool IsWalkingToBuilding() const { return state_ != State::Errand || isGoingHome_; }
    void GoOn();
    /// Auf Straßen: Er steht an einer Fahne oder in einem Gebäude
    void GoOnByRoad();
    /// Auf Straßen: Er ist am Ziel
    void ArrivedByRoad();
    /// Er ist in seinem Zuhause oder am Arbeitsplatz
    void ArrivedInBuilding();
    /// Pause: Er ist zu Hause und fertig mit Ruhen oder mit einem Gang. Noch ein Gang oder zurück an die Arbeit
    void ChooseNextTask();
    void GoToWork();
    /// Die Pause ist vorbei, der Arbeiter arbeitet weiter
    void BackAtWork();
    /// Er kommt nicht zu den Soldaten: Sie warten nicht mehr auf dieses Wasser
    void CancelDelivery();
    /// Er kommt nicht zu den Waren: Sie gehen in den Bestand des Lagers zurück oder bleiben an der Fahne
    void ReturnWares();
    /// Er verlässt die Straßen und geht querfeldein zu seinem Gebäude
    void WalkCrossCountry();
    /// Kann er in diese Richtung gehen? Der letzte Schritt führt in ein Gebäude
    bool CanWalk(Direction dir) const;
    /// Ein Haus steht im Weg: neuer Weg zur Fahne am Ende. False: Es gibt keinen
    bool FindWayAround();
    /// Er kommt nicht weiter. Ein Arbeiter ist sofort wieder an der Arbeit
    void GiveUp();
    /// Er ruht sich gerade aus, und sein Zuhause oder seine Arbeit gibt es nicht mehr: Ab jetzt ist er in diesem
    /// Zustand
    void LeaveRest(State state);
    void Vanish();

    State state_;
    noBaseBuilding* building_;
    noFigure* worker_ = nullptr;
    noBaseBuilding* workplace_ = nullptr;
    civ::Errand errand_;
    /// So viele Gänge hat er in dieser Pause schon gemacht
    unsigned numErrands_ = 0;
    /// Querfeldein: jeder Schritt vom Gebäude zum Ziel. Auf Straßen: an jeder Fahne die Richtung der nächsten Straße
    std::vector<Direction> route_;
    unsigned routePos_ = 0;
    bool isOnRoads_ = true;
    /// Auf Straßen: Ziel und Stand des Straßennetzes beim Berechnen des Wegs
    MapPoint target_ = MapPoint::Invalid();
    unsigned networkVersion_ = 0;
    /// Gang: Er ist auf dem Rückweg
    bool isGoingHome_ = false;
    /// Gang: Er trägt die Waren
    bool carries_ = false;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "noFigure.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include <memory>
#include <vector>

class noBaseBuilding;
class noRoadNode;
class nobUsual;
class Ware;

/// Jemand, der im Zivilisationsmodus Waren über die Straßen trägt (T84 „Transport und Träger“):
/// - ein Träger (Job::Porter), angestellt in einem Lager oder Arbeitsgebäude (PorterCrew), oder
/// - der Facharbeiter eines Arbeitsgebäudes, der selbst etwas holt. Dann bleibt seine eigentliche Figur
///   (nofBuildingWorker) im Zustand Fetching im Gebäude, und diese Figur ist er auf dem Weg. Kommt er zurück,
///   verschwindet sie wieder.
///
/// Ein Gang: Er geht zu den Waren, die für ihn vorgemerkt sind (planned_), nimmt sie auf (cargo_), bringt sie zu ihrem
/// Ziel und kehrt in sein Gebäude zurück. Beispiel: Der Träger der Bakery geht zur Fahne der Mill, nimmt dort 1 Flour
/// und trägt es in die Bakery. Den Weg berechnet er einmal je Teilstrecke; ändert sich das Straßennetz, an der nächsten
/// Fahne neu
class nofPorter : public noFigure
{
public:
    enum class State : uint8_t
    {
        /// Auf dem Weg zu seinem neuen Arbeitsplatz (oder als Entlassener unterwegs, siehe noFigure)
        FigureWork,
        /// Im Gebäude, ohne Auftrag
        Inside,
        /// Im Gebäude, hat einen Auftrag und geht im nächsten GF los (bis dahin können Waren dazukommen)
        Starting,
        /// Unterwegs
        OnTrip
    };
    friend constexpr auto maxEnumValue(State) { return State::OnTrip; }

    /// Ein neuer Träger, der zu seinem Arbeitsplatz läuft
    nofPorter(MapPoint pos, unsigned char player, noBaseBuilding& workplace);
    /// Der Facharbeiter geht selbst (er steht im Gebäude)
    nofPorter(Job job, nobUsual& workplace);
    nofPorter(SerializedGameData& sgd, unsigned obj_id);
    ~nofPorter() override;

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;
    GO_Type GetGOT() const final { return GO_Type::NofPorter; }
    void Draw(DrawPoint drawPt) override;

    State GetState() const { return state_; }
    /// Er ist im Gebäude und hat nichts zu tun
    bool IsFree() const { return state_ == State::Inside; }
    /// Er ist im Gebäude (und hilft dort bei der Arbeit)
    bool IsInside() const { return state_ == State::Inside || state_ == State::Starting; }
    /// Er ist noch nicht losgegangen und kann auf diesem Gang noch eine Ware mitnehmen
    bool CanTakeMore() const;
    /// Der Facharbeiter selbst
    bool IsCraftsman() const { return isCraftsman_; }
    noBaseBuilding* GetWorkplace() const { return workplace_; }
    const std::vector<Ware*>& GetPlanned() const { return planned_; }
    const std::vector<std::unique_ptr<Ware>>& GetCargo() const { return cargo_; }
    /// So viel seiner Zeit war er in den letzten 10 Minuten unterwegs, in Prozent
    unsigned GetBusyPercent() const;
    /// Er arbeitet lange genug hier, dass GetBusyPercent etwas aussagt (mindestens 5 Minuten)
    bool IsMeasured() const;

    /// Diese Ware (an einer Fahne oder in einem Lager, mit Ziel) holt er und bringt sie zu ihrem Ziel
    void Assign(Ware& ware);
    /// Unterwegs: Diese Waren holt er vor den schon vorgemerkten
    void PlanBefore(const std::vector<Ware*>& wares);
    /// Ein Träger, der in seinem eigenen Lager eingestellt wird, ist sofort da
    void StartInside();
    /// Eine vorgemerkte Ware gibt es nicht mehr oder sie wird nicht mehr gebraucht
    void PlanRemoved(const Ware& ware);
    /// Das Ziel einer Ware, die er trägt, gibt es nicht mehr. An der nächsten Fahne sucht er ein neues
    void NeedsNewGoal() { replan_ = true; }
    /// Sein Gebäude ist zerstört
    void LostWork();
    /// Er wird entlassen (nur ein Träger ohne Auftrag im Gebäude)
    void Dismiss();
    /// Werkzeuge des zerstörten Gebäudes, die der Facharbeiter mitnimmt
    void TakeTools(std::vector<GoodType> tools) { carriedTools_ = std::move(tools); }
    std::vector<GoodType> ReleaseTools();

private:
    void GoalReached() override;
    void Walked() override;
    void HandleDerivedEvent(unsigned id) override;
    void AbrogateWorkplace() override;

    noRoadNode& GetCurrentNode() const;
    /// Er steht an einer Fahne oder in einem Gebäude und geht den berechneten Weg weiter
    void GoOn();
    /// Wählt die nächste Station: vorgemerkte Ware, Ziel der Ladung oder nach Hause. Berechnet den Weg und läuft los
    void ChooseNextStop();
    /// Er ist an der gewählten Station: ablegen, aufnehmen, weiter
    void ArrivedAtStop();
    /// Der Gang ist zu Ende, er ist wieder in seinem Gebäude
    void TripDone();
    /// Läuft auf der Straße in diese Richtung los
    void StartOnRoad(noRoadNode& node, Direction dir);
    /// Waren in der Hand ohne Ziel bekommen das nächste Lager, das sie nimmt. Gibt es keins, legt er sie ab
    void FindGoalsForCargo(noRoadNode& here);
    /// Legt die Ware an der Fahne ab, an der er steht. Ist er nicht an einer Fahne oder ist sie voll, geht sie verloren
    void DropWare(std::unique_ptr<Ware> ware, noRoadNode& here);
    /// Gibt alle vorgemerkten Waren frei und verliert die Ladung (die Straße unter ihm oder sein Gebäude ist weg)
    void GiveUpWares();
    /// Er hat keinen Arbeitsplatz mehr und steht an einem Knoten: ins nächste Lager oder umherirren
    void LeaveForWarehouse();
    void AddBusyTime(unsigned gfs);

    State state_;
    noBaseBuilding* workplace_;
    bool isCraftsman_;
    /// Muss an der nächsten Fahne neu entscheiden
    bool replan_ = false;
    /// Vorgemerkte Waren, noch an ihrem Platz
    std::vector<Ware*> planned_;
    /// Was er trägt
    std::vector<std::unique_ptr<Ware>> cargo_;
    /// Weg zur nächsten Station: an jeder Fahne die Richtung der nächsten Straße
    std::vector<Direction> route_;
    unsigned routePos_ = 0;
    MapPoint target_;
    /// Stand des Straßennetzes, mit dem der Weg berechnet wurde (civ::Haulage::GetNetworkVersion)
    unsigned networkVersion_ = 0;
    std::vector<GoodType> carriedTools_;
    /// Beginn des Gangs
    unsigned tripStart_ = 0;
    /// Messung, wie viel er unterwegs ist: Beginn der Messung und Zeit unterwegs seitdem
    unsigned measureSince_ = 0, busyGFs_ = 0;
};

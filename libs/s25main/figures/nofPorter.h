// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "buildings/PorterCrew.h"
#include "civ/Haulage.h"
#include "noFigure.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include <memory>
#include <optional>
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
/// Fahne neu.
/// Passt seine Ladung nicht in die Hände, nimmt er ein Transportmittel seines Gebäudes mit (GearItem), z. B. einen Korb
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
        OnTrip,
        /// Er macht Pause (T107 „Pendeln“). Unterwegs ist dafür eine eigene Figur (nofVillager), diese hier wartet
        /// unsichtbar im Gebäude
        OnBreak
    };
    friend constexpr auto maxEnumValue(State) { return State::OnBreak; }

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
    /// Er ist noch nicht losgegangen und kann auf diesem Gang noch diese Ware mitnehmen: Das Volumen aller vorgemerkten
    /// Waren passt in seine Tragkraft, notfalls mit einem Transportmittel, das gerade im Gebäude ist. Ein Tier am
    /// Strick führt er allein. isOwnGear: ein Transportmittel für sein eigenes Gebäude. Darin trägt er schon auf diesem
    /// Weg die anderen Waren. heldVolume: So viel Platz soll danach noch frei bleiben (Hundertstel)
    bool CanTake(GoodType good, bool isOwnGear = false, unsigned heldVolume = 0) const;
    /// Er kann diese Ware nicht mehr mitnehmen (CanTake), hat kein Transportmittel, und im Gebäude ist keins frei: Mit
    /// einem dieser Transportmittel ginge sie noch mit
    bool LacksGearFor(GoodType good, const std::vector<GoodType>& gears) const;
    /// So viel Volumen kann er mit dem tragen, was er in der Hand hat (Hundertstel)
    unsigned GetCapacity() const;
    /// Sein Transportmittel auf diesem Gang (ware ist GoodType::Nothing: keins)
    const GearItem& GetGear() const { return gear_; }
    /// Sein Gebäude ist zerstört, er rettet dieses Transportmittel
    void GiveGear(const GearItem& item) { gear_ = item; }
    /// Der Facharbeiter selbst
    bool IsCraftsman() const { return isCraftsman_; }
    noBaseBuilding* GetWorkplace() const { return workplace_; }
    noBaseBuilding* GetWorkBuilding() const override { return workplace_; }
    void TakeBreakWhileWaiting() override { TryToRest(); }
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
    /// Beim Losgehen: So viel Volumen könnte er höchstens tragen, wenn er das beste freie Transportmittel nimmt
    unsigned GetMaxCapacity() const;
    /// Beim Losgehen: Er nimmt ein Transportmittel mit, mit dem er so viel Volumen tragen kann (höchstens
    /// GetMaxCapacity)
    void PrepareFor(unsigned volume);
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
    /// Bevölkerung: Er stirbt an seinem Arbeitsplatz. False: Das geht gerade nicht (er ist unterwegs)
    bool DieAtWork();
    /// Seine Werkzeuge und sein Transportmittel, wenn es noch mindestens die Hälfte seiner Haltbarkeit hat
    std::vector<GoodType> ReleaseTools() override;
    bool HasToolsToReturn() const override;

private:
    void DrawWithDonkey(DrawPoint drawPt);
    /// Je nach Transportmittel (civ::GearMode::speed)
    unsigned GetWalkGFs() const override;
    void GoalReached() override;
    void Walked() override;
    void HandleDerivedEvent(unsigned id) override;
    void AbrogateWorkplace() override;
    void BreakOver() override;
    /// Er hat nichts zu tragen: Ist es Zeit für eine Pause, geht er jetzt nach Hause
    bool TryToRest();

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
    /// So viel Tragkraft fehlt ihm ohne Transportmittel für die vorgemerkten Waren und diese (GoodType::Nothing: keine
    /// weitere), in Hundertsteln. Nichts: Sie gehen nicht zusammen, weil ein Tier am Strick dabei ist
    std::optional<unsigned> GetMissingCapacity(GoodType additional, bool isOwnGear, unsigned heldVolume = 0) const;
    /// Legt sein Transportmittel zurück und nimmt das kleinste, das so viel mehr tragen lässt (0: keins)
    void ChangeGear(unsigned minCapacity);
    PorterCrew* GetCrew() const;
    civ::Haulage::TripStatistic& GetStatistic() const;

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
    /// Transportmittel, das er auf diesem Gang benutzt
    GearItem gear_;
    /// Beginn des Gangs
    unsigned tripStart_ = 0;
    /// Messung, wie viel er unterwegs ist: Beginn der Messung und Zeit unterwegs seitdem
    unsigned measureSince_ = 0, busyGFs_ = 0;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofCustomWorker.h"

class SerializedGameData;
class nobUsual;
class noAnimal;
namespace civ {
struct Capture;
}

/// Züchter: Arbeiter eines Gebäudes mit capture = { ... } (rttr:AddWorkshop, rttr:SetBuilding), z. B. der PigFarm.
/// Nutzer: „Der PigBreeder muss erstmal 2 Wildschweine einfangen, um sie dann züchten zu können.“
/// 1. Solange Zuchttiere fehlen, stellt das Gebäude nichts her. Es bestellt sie als Ware (z. B. Pig aus dem Lager).
///    Für jedes, das nicht unterwegs ist, geht er hinaus, wartet, bis das Wildtier stillhält, und bringt es ins
///    Gebäude.
/// 2. Sind alle da, arbeitet er im Gebäude wie jeder andere Werkstatt-Arbeiter (nofCustomWorker). Die Tiere bleiben.
/// Beim Laufen und Fangen nutzt er die Zustände des Jägers
class nofBreeder : public nofCustomWorker
{
    /// Tier, das er fangen will
    noAnimal* animal_ = nullptr;
    /// Er wartet (Waiting1), um danach ein Tier zu fangen, nicht auf einen Arbeitsschritt im Gebäude
    bool waitsForCatching_ = false;
    /// Versuche ohne ein Tier im Umkreis hintereinander
    uint8_t failedTries_ = 0;

    const civ::Capture& GetCapture() const;
    void WalkedDerived() override;
    void DrawWorking(DrawPoint drawPt) override;
    void TryToWork() override;
    bool LeaveWareInBuilding() override;
    void WorkAborted() override;

    /// Sucht ein Tier im Umkreis und geht los. Gibt es keins, versucht er es später wieder
    void TryStartCatching();
    /// Bis in die Nähe des Tiers, dann hält es an
    void HandleStateChasing();
    /// Zu dem Knoten, auf dem es stehen bleibt
    void HandleStateWalkingToAnimal();
    /// Wartet, bis es stillhält, dann fängt er es
    void HandleStateWaitingForAnimal();
    /// Das Tier ist gefangen: Er trägt es nach Hause
    void HandleStateCaught();
    void StartWalkingHome();
    void HandleStateWalkingHome();

public:
    nofBreeder(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofBreeder(SerializedGameData& sgd, unsigned obj_id);

    void Serialize(SerializedGameData& sgd) const override;
    void Destroy() override
    {
        RTTR_Assert(!animal_);
        nofCustomWorker::Destroy();
    }

    GO_Type GetGOT() const final { return GO_Type::NofBreeder; }

    void HandleDerivedEvent(unsigned id) override;
    void AnimalLost() override;
};

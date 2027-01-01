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
/// 3. Weidetiere (graze in Lua, T122, Nutzer 2027-01-01): In der Wartezeit vor dem Arbeitsschritt geht er mit der Herde
///    zum nächsten Gras im Umkreis. Dort frisst sie, was der Schritt an Futter kostet. Das dauert nicht länger als
///    das Warten im Gebäude. Nur wenn dort nichts wächst, nimmt er das Futter aus dem Gebäude.
/// Ein Hof mit mehreren Tierarten (breeds) wählt seine Art vor dem ersten Tier (nobUsual::ChooseBreed).
/// Beim Laufen und Fangen nutzt er die Zustände des Jägers
class nofBreeder : public nofCustomWorker
{
    /// Tier, das er fangen will
    noAnimal* animal_ = nullptr;
    /// Er wartet (Waiting1), um danach ein Tier zu fangen, nicht auf einen Arbeitsschritt im Gebäude
    bool waitsForCatching_ = false;
    /// Versuche ohne ein Tier im Umkreis hintereinander
    uint8_t failedTries_ = 0;
    /// Auf der Weide: Dann endet die Wartezeit, und der Arbeitsschritt beginnt (GF). 0: nicht auf der Weide
    unsigned grazeEnd_ = 0;
    /// Weideplatz und die Gruppe, für die die Herde frisst
    MapPoint pasture_ = MapPoint::Invalid();
    unsigned grazedRecipe_ = 0;

    const civ::Capture& GetCapture() const;
    void WalkedDerived() override;
    void DrawWorking(DrawPoint drawPt) override;
    void TryToWork() override;
    bool LeaveWareInBuilding() override;
    void WorkAborted() override;
    bool StartWorking() override;
    /// Auch ohne Futter im Gebäude, wenn die Herde weiden kann
    bool AreWaresAvailable() const override;
    /// Menge nach dem Klima (nobUsual::GetBreedYield)
    unsigned GetHarvestPercent() const override;

    /// Der nächste Weideplatz, wenn die Herde jetzt fressen soll (nobUsual::GetRecipeToGraze). Ungültig: keiner
    MapPoint FindPasture(unsigned& recipe) const;
    /// Die Wartezeit hat begonnen: Er geht mit der Herde hinaus, wenn es eine Weide gibt
    void TryStartGrazing();
    void HandleStateWalkToPasture();
    /// Die Herde hat gefressen: zurück zum Hof
    void HandleStateGrazing();
    void LeavePasture();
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

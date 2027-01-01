// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/OptionalEnum.h"
#include "nofWorkman.h"
#include "gameTypes/Resource.h"

class SerializedGameData;
class nobUsual;
/// Worker of a workshop defined in lua (civilization mode, see civ/Content.h).
/// Works inside the building: consumes the input wares and produces the ware of the workshop definition.
/// Auch der Arbeiter eines eingebauten Gebäudes, das mit collect, plant oder mine = false im Gebäude arbeitet oder mit
/// mine = { resource = ... } zur Mine wird (rttr:SetBuilding), dann mit dessen Beruf
/// Zuchten (capture) haben den Züchter (nofBreeder)
class nofCustomWorker : public nofWorkman
{
    void DrawWorking(DrawPoint drawPt) override;
    unsigned short GetCarryID() const override;
    /// The product chosen for this work step (nobUsual::GetChosenProduct)
    helpers::OptionalEnum<GoodType> ProduceWare() override;
    /// Ore of the mine of the worker or Nothing if the workshop is no mine. Mine mit mehreren Erzen: das der Gruppe des
    /// Arbeitsschritts
    ResourceType GetMineResource() const;
    /// Mine, deren Gruppen verschiedene Erze abbauen (T52). Vor jedem Schritt wählt sie die gewollte Gruppe mit dem
    /// höchsten Wert, deren Erz im Umkreis liegt
    bool MinesSeveralOres() const;
    /// Baut eine Einheit des Erzes im Umkreis ab. Falsch, wenn es keins mehr gibt
    bool Dig(ResourceType ore);

protected:
    bool StartWorking() override;
    /// A librarian never "works": the library only stores media. A miner needs the ore in range, too
    bool AreWaresAvailable() const override;

public:
    nofCustomWorker(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofCustomWorker(SerializedGameData& sgd, unsigned obj_id);

    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const override { return GO_Type::NofCustomWorker; }
};

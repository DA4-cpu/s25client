// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofFarmhand.h"
#include <cstdint>
class SerializedGameData;
class noTree;
class nobUsual;

class nofWoodcutter : public nofFarmhand
{
private:
    /// Baumart, die er zuletzt gefällt hat (für das Holz der Art und die Nebenprodukte mit tree). 0xFF: keine
    uint8_t felledTree_ = 0xFF;

    /// Malt den Arbeiter beim Arbeiten
    void DrawWorking(DrawPoint drawPt) override;
    /// Id in jobs.bob or carrier.bob when carrying a ware
    unsigned short GetCarryID() const override;

    /// Abgeleitete Klasse informieren, wenn sie anfängt zu arbeiten (Vorbereitungen)
    void WorkStarted() override;
    /// Abgeleitete Klasse informieren, wenn fertig ist mit Arbeiten
    void WorkFinished() override;

    /// Returns the quality of this working point or determines if the worker can work here at all
    PointQuality GetPointQuality(MapPoint pt, bool isBeforeWork) const override;
    /// Ausgewachsen, bringt Holz und trägt keinen verschonten Gast
    bool CanFell(const noTree& tree) const;
    /// Ein Baum, dessen Holz gerade nicht gebraucht wird: Er wartet, das Gebäude gilt nicht als erschöpft
    bool WaitsFor(MapPoint pt) const override;

    /// wird aufgerufen, wenn die Arbeit abgebrochen wird (von nofBuildingWorker aufgerufen)
    void WorkAborted() override;

    std::optional<unsigned> GetFelledTree() const override;

public:
    nofWoodcutter(MapPoint pos, unsigned char player, nobUsual* workplace);
    nofWoodcutter(SerializedGameData& sgd, unsigned obj_id);

    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const final { return GO_Type::NofWoodcutter; }
};

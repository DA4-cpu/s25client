// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofFarmhand.h"
#include <cstdint>
class GameWorldBase;
class SerializedGameData;
class nobUsual;

class nofForester : public nofFarmhand
{
private:
    /// Baumart des Setzlings, den er beim Pflanzen verbraucht hat (Zivilisationsmodus). 0xFF: keiner, dann wie im
    /// Original eine zufällige Art der Landschaft
    uint8_t plantSpecies_ = 0xFF;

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
    /// Zivilisationsmodus: Jedes Pflanzen verbraucht die Eingänge (inputs in rttr:SetBuilding), erst beim Pflanzen
    void WalkingStarted() override;
    /// Verbraucht beim Pflanzen die Eingänge und merkt sich die Art des Setzlings. False, wenn das Gebäude Eingänge hat
    /// und ihre Waren für einen Schritt nicht mehr da sind (dann wird nicht gepflanzt)
    bool ConsumePlantWares();

public:
    nofForester(MapPoint pos, unsigned char player, nobUsual* workplace);
    nofForester(SerializedGameData& sgd, unsigned obj_id);

    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const final { return GO_Type::NofForester; }

    /// Ist dort Platz für einen Baum (frei, keine Straße, kein Gebäude daneben, fruchtbar)?
    static bool CanPlantTreeAt(const GameWorldBase& world, MapPoint pt);
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "noBuilding.h"

/// Reines Wohnhaus aus Lua (rttr:AddWorkshop mit dwelling, ohne worker, T18 „Wohnhäuser“). Wer darin wohnt und was die
/// Bewohner brauchen, weiß civ::Population
class nobHouse : public noBuilding
{
    friend class SerializedGameData;
    friend class BuildingFactory;
    nobHouse(BuildingType type, MapPoint pos, unsigned char player, Nation nation);
    nobHouse(SerializedGameData& sgd, unsigned obj_id);

public:
    GO_Type GetGOT() const final { return GO_Type::NobHouse; }
    unsigned GetMilitaryRadius() const override { return 0; }

    void Draw(DrawPoint drawPt) override { DrawBaseBuilding(drawPt); }
    bool FreePlaceAtFlag() override { return false; }
    /// Waren kommen nur mit den Abholern der Bewohner, niemand bestellt welche hierher
    void AddWare(std::unique_ptr<Ware> ware) override;
    void TakeWare(Ware* ware) override;
    void WareLost(Ware& ware) override;

protected:
    void DestroyBuilding() override {}
};

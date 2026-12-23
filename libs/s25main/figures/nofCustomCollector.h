// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofFarmhand.h"
class SerializedGameData;
class nobUsual;
namespace civ {
struct LuaWork;
}

/// Worker of a workshop defined in lua that collects map objects (rttr:AddWorkshop with collect, e.g. the loam pit):
/// Walks to a map object (noDeposit) of the right kind in range like the stonemason, works there, makes the object
/// smaller (it disappears after the last ware) and carries the product home.
/// Auch der Arbeiter eines eingebauten Gebäudes mit collect = { object = ... } (rttr:SetBuilding), dann mit dessen
/// Beruf (z.B. der Steinmetz eines Steinbruchs, der Lehm sammelt).
/// Ist das Objekt ein Gast (guest = true, z.B. Harz), geht er zu einem Wirt mit diesem Gast, nimmt eine Einheit und
/// lässt den Wirt stehen (civ::GuestList)
class nofCustomCollector : public nofFarmhand
{
    /// Arbeitsweise des Arbeitsplatzes (Content::GetLuaWork)
    const civ::LuaWork& GetWork() const;
    /// Das Produkt des Arbeitsplatzes
    GoodType GetProduct() const;

    void DrawWorking(DrawPoint drawPt) override;
    unsigned short GetCarryID() const override;
    void WorkStarted() override {}
    void WorkFinished() override;
    /// Take a piece of the object at the current position (it disappears after the last one). False if there is none
    bool CollectPiece();
    PointQuality GetPointQuality(MapPoint pt, bool isBeforeWork) const override;
    /// Ein leerer Gast füllt sich wieder: warten statt ohne Rohstoffe
    bool WaitsFor(MapPoint pt) const override;
    /// Mehrere Vorkommen (OreCollector): das der besten gewollten Gruppe, von der etwas im Umkreis liegt
    MapPoint FindWorkPoint(bool& wait) override;
    bool ChoosesRecipeOutside() const override;
    /// Kartenobjekt, das er auf diesem Gang holt. Nicht GetObject: windows.h macht daraus per Makro GetObjectW
    unsigned GetObjectIdx() const;
    /// Sammelt einen Gast (guest = true): nimmt eine Einheit vom Wirt, der Wirt bleibt
    bool CollectsGuest() const;

public:
    nofCustomCollector(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofCustomCollector(SerializedGameData& sgd, unsigned obj_id);

    GO_Type GetGOT() const final { return GO_Type::NofCustomCollector; }
};

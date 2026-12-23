// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofFarmhand.h"
#include <vector>
class GameWorldBase;
struct MapResourceDesc;
class SerializedGameData;
class nobUsual;
namespace civ {
struct LuaWork;
}

/// Worker of a plantation defined in lua (rttr:AddWorkshop with plant, like the farmer, forester or charburner):
/// Plants map objects (noDeposit) of his workshop where they grow naturally (rules of the map generator without the
/// zones). Each planting consumes the inputs of the workshop (e.g. water). If the workshop has an output, he also
/// harvests grown objects of this kind in range (one ware per trip, like the collector) and prefers that to planting.
/// Auch der Arbeiter eines eingebauten Gebäudes mit plant = { object = ... } (rttr:SetBuilding), dann mit dessen Beruf
/// (z.B. der Bauer eines Bauernhofs, der WheatDeposit pflanzt und erntet)
class nofCustomPlanter : public nofFarmhand
{
    /// Current trip: Harvest (true) or plant (false)
    bool harvest_;
    /// Mehrere Pflanzen: Die laufende Suche nimmt nur reife Felder (true) oder nur Plätze zum Pflanzen (false)
    std::optional<bool> searchHarvest_;

    /// Arbeitsweise des Arbeitsplatzes (Content::GetLuaWork)
    const civ::LuaWork& GetWork() const;
    /// Das Produkt des Arbeitsplatzes. Nothing: Er pflanzt nur
    GoodType GetProduct() const;
    /// Der Arbeitsplatz hat Eingänge (sie werden beim Pflanzen verbraucht)
    bool HasInputs() const;

    void DrawWorking(DrawPoint drawPt) override;
    unsigned short GetCarryID() const override;
    void WalkingStarted() override;
    void WorkStarted() override {}
    void WorkFinished() override;
    /// Harvest a piece of the grown object at the current position (it disappears after the last one). False if there
    /// is none
    bool HarvestPiece();
    PointQuality GetPointQuality(MapPoint pt, bool isBeforeWork) const override;
    /// Mehrere Pflanzen (GrainFarm, T52): 1. reife Felder gewollter Gruppen, 2. Pflanzen für die gewollte Gruppe mit
    /// dem höchsten Wert je Feld (civ::getRecipeOrder), deren Eingänge da sind und die hier irgendwo wachsen kann, 3.
    /// reife Felder der anderen: Sie machen Platz
    MapPoint FindWorkPoint(bool& wait) override;
    bool ChoosesRecipeOutside() const override;
    /// Kartenobjekt, das er auf diesem Gang pflanzt oder erntet. Nicht GetObject: windows.h macht daraus per Makro
    /// GetObjectW
    unsigned GetObjectIdx() const;
    /// Harvesting needs no wares, they are checked for planting in GetPointQuality
    bool AreWaresAvailable() const override;
    /// True if the inputs for planting are there (or none are needed)
    bool HasWaresToPlant() const;

public:
    nofCustomPlanter(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofCustomPlanter(SerializedGameData& sgd, unsigned obj_id);

    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const final { return GO_Type::NofCustomPlanter; }

    /// True if the map object (index) grows naturally at the point: According to the rules of the map generator for
    /// this object (world/mapgen.lua) without the zones. Objects without a rule grow on land
    static bool GrowsNaturallyAt(const GameWorldBase& world, MapPoint pt, unsigned objIdx);
    /// Die Regeln des Kartengenerators für das Kartenobjekt (Index). Für viele Punkte nacheinander: einmal suchen, dann
    /// GrowsNaturallyAt mit den Regeln fragen
    static std::vector<const MapResourceDesc*> GetGrowRules(const GameWorldBase& world, unsigned objIdx);
    /// Wie oben, mit den Regeln aus GetGrowRules
    static bool GrowsNaturallyAt(const GameWorldBase& world, MapPoint pt,
                                 const std::vector<const MapResourceDesc*>& rules);
    /// True if the plantation can plant its map object at the point: The point is free (or has only decoration), no
    /// road, no buildings or other fields/objects next to it (flags are allowed) and the object grows naturally there
    static bool CanPlantAt(const GameWorldBase& world, MapPoint pt, unsigned objIdx);
    /// Dasselbe für irgendeine Pflanze der Plantage. Keine Plantage: nein
    static bool CanPlantAnyAt(const GameWorldBase& world, MapPoint pt, const civ::LuaWork& work);
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "noFigure.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include <optional>
#include <vector>

class noBaseBuilding;
class nobBaseWarehouse;

/// Abholer eines Haushalts (T18 „Wohnhäuser“): jemand aus der Familie, der Waren aus einem Lager holt oder am Ufer
/// eines Flusses oder Sees trinkt. Er fehlt nicht bei der Arbeit und zählt nicht als eigener Siedler.
/// - Waren aus dem Lager: Er geht hin und zurück nur auf Straßen, wie jeder, der etwas aus einem Gebäude holt (Nutzer
///   2026-12-28). Ändert sich das Straßennetz, sucht er an der nächsten Fahne einen neuen Weg. Führt keiner mehr zum
///   Lager, kehrt er um, und die Waren bleiben dort. Wird die Straße unter ihm abgerissen oder führt keine mehr nach
///   Hause, geht er querfeldein heim.
/// - Trinken: Zum Ufer führt keine Straße. Er läuft quer übers Land wie ein Jäger, den Weg bekommt er beim Losgehen
///   und geht ihn genauso zurück.
/// Die Waren sind schon beim Losgehen für ihn reserviert (nicht mehr im Bestand des Lagers)
class nofVillager : public noFigure
{
public:
    /// Er trinkt am Ufer. route: vom Gebäude dorthin, der erste Schritt zur Fahne. need: Dafür geht er (Nummer in
    /// Content::GetNeeds)
    nofVillager(MapPoint pos, unsigned char player, noBaseBuilding& home, std::vector<Direction> route, unsigned need);
    /// Er holt diese Waren aus dem Lager
    nofVillager(MapPoint pos, unsigned char player, noBaseBuilding& home, const nobBaseWarehouse& warehouse,
                std::vector<GoodType> wares, unsigned need);
    nofVillager(SerializedGameData& sgd, unsigned obj_id);

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;
    GO_Type GetGOT() const final { return GO_Type::NofVillager; }
    void Draw(DrawPoint drawPt) override;

    /// Er geht los
    void Start();
    const noBaseBuilding* GetHomeBuilding() const { return building_; }
    /// Sein Zuhause ist zerstört. Er verschwindet beim nächsten Schritt
    void HomeLost() { building_ = nullptr; }
    const std::vector<GoodType>& GetWares() const { return wares_; }
    unsigned GetNeed() const { return need_; }
    bool IsDrinking() const { return isDrinking_; }
    /// Er geht gerade auf Straßen (sonst querfeldein)
    bool IsOnRoads() const { return isOnRoads_; }
    /// Die Straße, auf der er geht, wird abgerissen
    void RoadLost();

private:
    void GoalReached() override;
    void Walked() override;
    void HandleDerivedEvent(unsigned id) override;
    void AbrogateWorkplace() override;
    void GoOn();
    /// Auf Straßen: Er steht an einer Fahne oder in einem Gebäude
    void GoOnByRoad();
    /// Er kommt nicht zum Lager: Die Waren gehen in dessen Bestand zurück, wenn es noch steht
    void ReturnWares();
    /// Er verlässt die Straßen und geht querfeldein heim
    void WalkHomeCrossCountry();
    /// Kann er in diese Richtung gehen? Der letzte Schritt führt in ein Gebäude
    bool CanWalk(Direction dir) const;
    /// Ein Haus steht im Weg: neuer Weg zur Fahne am Ende. False: Es gibt keinen
    bool FindWayAround();
    void Vanish();

    noBaseBuilding* building_;
    std::vector<GoodType> wares_;
    unsigned need_;
    /// Querfeldein: jeder Schritt vom Gebäude zum Ziel. Auf Straßen: an jeder Fahne die Richtung der nächsten Straße
    std::vector<Direction> route_;
    unsigned routePos_ = 0;
    bool isDrinking_, isOnRoads_;
    /// Auf Straßen: das Lager oder sein Zuhause, und der Stand des Straßennetzes beim Berechnen des Wegs
    MapPoint target_ = MapPoint::Invalid();
    unsigned networkVersion_ = 0;
    bool isGoingHome_ = false;
    /// Er war am Ziel und trägt die Waren
    bool carries_ = false;
};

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

/// Abholer eines Haushalts (T18 „Wohnhäuser“): jemand aus der Familie, der Waren aus einem Lager holt oder am Ufer
/// eines Flusses oder Sees trinkt. Er fehlt nicht bei der Arbeit und zählt nicht als eigener Siedler. Er läuft quer
/// übers Land wie ein Jäger, den Weg bekommt er beim Losgehen und geht ihn genauso zurück.
/// Die Waren hat das Lager schon beim Losgehen abgegeben. Kommt er nicht zurück, sind sie verloren
class nofVillager : public noFigure
{
public:
    /// route: vom Gebäude zum Ziel, der erste Schritt zur Fahne. wares: was er im Lager holt. Leer: Er trinkt.
    /// need: Dafür geht er (Nummer in Content::GetNeeds)
    nofVillager(MapPoint pos, unsigned char player, noBaseBuilding& home, std::vector<Direction> route,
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
    bool IsDrinking() const { return wares_.empty(); }

private:
    void GoalReached() override;
    void Walked() override;
    void HandleDerivedEvent(unsigned id) override;
    void AbrogateWorkplace() override;
    void GoOn();
    /// Kann er in diese Richtung gehen? Der letzte Schritt führt in ein Gebäude
    bool CanWalk(Direction dir) const;
    /// Ein Haus steht im Weg: neuer Weg zur Fahne am Ende. False: Es gibt keinen
    bool FindWayAround();
    void Vanish();

    noBaseBuilding* building_;
    std::vector<GoodType> wares_;
    unsigned need_;
    std::vector<Direction> route_;
    unsigned routePos_ = 0;
    bool isGoingHome_ = false;
    /// Er war am Ziel und trägt die Waren
    bool carries_ = false;
};

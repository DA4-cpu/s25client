// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <vector>

namespace civ {

/// Ein Gang für den Haushalt: Waren holen oder am Ufer trinken
struct Errand
{
    /// Dafür geht er (Nummer in Content::GetNeeds)
    unsigned need = 0;
    bool isDrinking = false;
    /// Trinken: jeder Schritt vom Gebäude zum Ufer, der erste zur Fahne
    std::vector<Direction> waterRoute;
    /// Er trinkt nicht selbst, sondern bringt das Wasser vom Ufer zu Soldaten in dieses Militärgebäude
    /// (Population::ChooseDelivery). Ungültig, sobald er es abgegeben hat oder es das Gebäude nicht mehr gibt
    bool isDelivery = false;
    MapPoint deliverTo = MapPoint::Invalid();
    /// Waren: Lager oder Fahne, wo sie liegen, und was er holt
    MapPoint source = MapPoint::Invalid();
    std::vector<GoodType> wares;
};

} // namespace civ

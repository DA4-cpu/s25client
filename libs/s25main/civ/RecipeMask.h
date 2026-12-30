// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameData/CivContentDesc.h"
#include <bitset>

namespace civ {

/// Eine Auswahl der Gruppen (recipes) eines Gebäudes, je Gruppe ein Bit. Beispiel OreCollector mit Kupfer (0), Zinn (1)
/// und Eisen (2): Liegen in seinem Umkreis Kupfer und Eisen, sind die Bits 0 und 2 gesetzt
using RecipeMask = std::bitset<MAX_RECIPES>;

} // namespace civ

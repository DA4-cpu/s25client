// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace kaguya {
class LuaRef;
} // namespace kaguya

/// A list of tags. A ware matches if it has all of them
using TagQuery = std::vector<std::string>;

/// Ein Kosteneintrag (Baukosten eines Gebäudes, Warenkosten einer Technologie): `amount` Waren, jede davon irgendeine,
/// die zu den Tags passt
struct CostDesc
{
    TagQuery tags;
    unsigned amount = 0;
};

/// Liest die Warenkosten einer Technologie aus Lua: { Stones = 4, Boards = 2 } (je Eintrag ein Tag, alphabetisch
/// sortiert) oder { { tags = { "Boards", "Pine" }, amount = 2 }, ... }. Eine leere Tabelle: keine Warenkosten
std::vector<CostDesc> parseTechnologyCost(const kaguya::LuaRef& value, const std::string& context);
/// Höchste Menge eines Eintrags der Warenkosten einer Technologie
constexpr unsigned MAX_TECHNOLOGY_COST = 10000;

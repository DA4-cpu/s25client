// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace kaguya {
class LuaRef;
}

/// Eine Kurve aus festen Punkten, dazwischen linear gerechnet (T94 „Kurven“, Nutzer 2026-12-27). Unter dem ersten Punkt
/// gilt dessen Wert, über dem letzten der des letzten. In Lua { [20] = 0, [70] = 1, [100] = 0.5 }: links der Messwert,
/// rechts das Ergebnis. Beispiel: 45 ergibt 0,5, 21 ergibt 0,02, 85 ergibt 0,75 und 10 ergibt 0. Statt einer Kurve darf
/// eine feste Zahl stehen. Das Spiel rechnet nur mit ganzen Zahlen (Tausendstel), damit alle Rechner im Mehrspieler
/// dasselbe Ergebnis haben
class Curve
{
public:
    /// 1 in Tausendsteln
    static constexpr int ONE = 1000;

    /// Überall 1
    Curve() = default;
    /// Überall derselbe Wert (Tausendstel)
    explicit Curve(int value) : points_{{0, value}} {}
    /// Punkte (Messwert, Tausendstel) in beliebiger Reihenfolge, mindestens einer
    explicit Curve(std::vector<std::pair<int, int>> points);
    /// Aus Lua: eine Zahl oder eine Tabelle. Die Messwerte liegen in [0, maxX], die Ergebnisse in [minValue, maxValue]
    Curve(const kaguya::LuaRef& value, double minValue, double maxValue, const std::string& context, int maxX = 100);

    /// Ergebnis in Tausendsteln
    int Get(int x) const;
    /// Kleinster und größter Wert
    int GetMin() const;
    int GetMax() const;
    const std::vector<std::pair<int, int>>& GetPoints() const { return points_; }

private:
    /// Nach dem Messwert sortiert
    std::vector<std::pair<int, int>> points_{{0, ONE}};
};

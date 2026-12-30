// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Curve.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kaguya {
class LuaRef;
class LuaTable;
} // namespace kaguya
class CheckedLuaTable;

/// Was ein Effekt der Bevölkerung macht (T94 „Bedürfnisse und Effekte“, Nutzer 2026-12-27 und 2026-12-30)
enum class EffectKind : uint8_t
{
    /// "population": Faktor für die Zahl der Bewohner in 10 Minuten. 1,25: aus 8 werden 10, 0,6: aus 8 werden 5
    Population,
    /// "consumption": Faktor für den Verbrauch des Bedürfnisses
    Consumption,
    /// "slots": So viele Plätze müssen für 100 % gefüllt sein
    Slots,
    /// "satisfaction": Zuschlag auf die Zufriedenheit, mal bonus (Prozentpunkte)
    Satisfaction,
    /// "workSpeed": Faktor für das Arbeitstempo der Bewohner
    WorkSpeed,
    /// "growthBrake": Faktor nur für das Wachstum über 1, tötet nie. 0,8: aus 1,25 wird 1,2
    GrowthBrake
};

/// Messwerte, aus denen eine Kurve abliest
enum class Measure : uint8_t
{
    /// Erfüllung des Bedürfnisses, das den Effekt nutzt, in Prozent
    Fulfilment,
    /// Klima am Gebäude (0 bis 100)
    Temperature,
    Humidity,
    Height,
    /// Zufriedenheit der Behausung in Prozent
    Satisfaction,
    /// Bewohner ÷ Betten in Prozent
    Crowding,
    /// Siedler ohne Arbeit und Siedler ohne Bett in Prozent aller Siedler des Spielers
    Unemployed,
    Homeless
};
constexpr unsigned NUM_MEASURES = 8;

/// Die Messwerte einer Behausung
struct MeasureValues
{
    std::array<int, NUM_MEASURES> values{};
    int& operator[](Measure measure) { return values[static_cast<unsigned>(measure)]; }
    int operator[](Measure measure) const { return values[static_cast<unsigned>(measure)]; }
};

/// Ein Effekt (rttr:AddEffect): was er macht. Wann er wirkt, sagt das Bedürfnis, das ihn nutzt
struct EffectDesc
{
    std::string name, title;
    EffectKind kind = EffectKind::Population;
    /// Wert für Bedürfnisse, die ihn nicht nennen (Tausendstel). Nicht gesetzt: Er wirkt dort nicht
    std::optional<int> defaultValue;
    /// satisfaction: So viele Prozentpunkte bringt der Wert 1
    unsigned bonus = 100;

    EffectDesc() = default;
    explicit EffectDesc(const kaguya::LuaTable& luaData);

    /// Wert ohne Wirkung (Tausendstel)
    static int GetNeutral(EffectKind kind) { return kind == EffectKind::Satisfaction ? 0 : Curve::ONE; }
    /// Erlaubte Ergebnisse der Kurven
    static std::pair<double, double> GetRange(EffectKind kind);
};

/// So nutzt ein Bedürfnis (rttr:AddNeed) oder die Bevölkerung (rttr:SetPopulation) einen Effekt: eine oder mehrere
/// Kurven, die Ergebnisse werden malgenommen. strength (Standard 1) sagt, wie stark er zählt: neutral + (Wert -
/// neutral) * strength. Beispiel Wärme: Faktor 0,5 ganz ohne Wärme, strength bei Temperatur 0 = 1 und ab 33 = 0. Bei
/// 16,5 Grad gilt 0,75
struct EffectUse
{
    using Curves = std::vector<std::pair<Measure, Curve>>;

    /// Name in rttr:AddEffect
    std::string effect;
    Curves curves, strength;

    /// Tausendstel
    int Get(const MeasureValues& values, int neutral) const;
};

/// Liest effects = { popgrowth = { fulfilment = { [0] = 0.5, [50] = 1 }, strength = { temperature = { [0] = 1, [33] = 0
/// } } } }. Statt der Kurven darf eine Zahl stehen (slots = 2). Nach Namen sortiert
std::vector<EffectUse> readEffectUses(CheckedLuaTable& luaData, const std::string& context);

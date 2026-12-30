// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EffectDesc.h"
#include "WorldDescription.h"
#include "lua/CheckedLuaTable.h"
#include <kaguya/kaguya.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
constexpr std::array<const char*, NUM_MEASURES> MEASURE_NAMES = {
  "fulfilment", "temperature", "humidity", "height", "satisfaction", "crowding", "unemployed", "homeless"};
constexpr std::array<const char*, 6> KIND_NAMES = {"population",   "consumption", "slots",
                                                   "satisfaction", "workSpeed",   "growthBrake"};

template<std::size_t T_size>
std::string joinNames(const std::array<const char*, T_size>& names)
{
    std::string result;
    for(const char* name : names)
        result += (result.empty() ? "" : ", ") + std::string(name);
    return result;
}

/// a * b, beide in Tausendsteln, kaufmännisch gerundet
int multiply(const int a, const int b)
{
    const int64_t product = static_cast<int64_t>(a) * b;
    return static_cast<int>((product + (product >= 0 ? Curve::ONE / 2 : -Curve::ONE / 2)) / Curve::ONE);
}

/// Name -> Kurve. strength in derselben Tabelle liest der Aufrufer selbst
EffectUse::Curves readCurves(const kaguya::LuaTable& table, const double minValue, const double maxValue,
                             const std::string& context)
{
    EffectUse::Curves result;
    for(const std::string& name : table.keys<std::string>())
    {
        if(name == "strength")
            continue;
        const auto it = std::find_if(MEASURE_NAMES.begin(), MEASURE_NAMES.end(),
                                     [&name](const char* other) { return name == other; });
        if(it == MEASURE_NAMES.end())
            throw GameDataError(context + ": unknown measure '" + name + "' (" + joinNames(MEASURE_NAMES) + ")");
        const auto measure = static_cast<Measure>(it - MEASURE_NAMES.begin());
        // 8 Bewohner in 2 Betten sind 400 %
        const int maxX = measure == Measure::Crowding ? 1000 : 100;
        result.emplace_back(measure, Curve(table[name], minValue, maxValue, context + ", " + name, maxX));
    }
    // Die Reihenfolge der Schlüssel in Lua ist zufällig
    std::sort(result.begin(), result.end(), [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    return result;
}
} // namespace

std::pair<double, double> EffectDesc::GetRange(const EffectKind kind)
{
    switch(kind)
    {
        case EffectKind::Population: return {0., 10.};
        case EffectKind::Consumption: return {0., 100.};
        case EffectKind::Slots: return {0.1, 20.};
        case EffectKind::Satisfaction: return {-10., 10.};
        case EffectKind::WorkSpeed: return {0., 10.};
        case EffectKind::GrowthBrake: return {0., 1.};
    }
    return {0., 1.};
}

EffectDesc::EffectDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    luaData.getOrThrow(name, "name");
    const std::string context = "Effect '" + name + "'";
    if(name.empty())
        throw GameDataError("Effect (rttr:AddEffect): name is empty");
    title = luaData.getOrDefault("title", name);
    const auto kindName = luaData.getOrThrow<std::string>("kind");
    const auto it =
      std::find_if(KIND_NAMES.begin(), KIND_NAMES.end(), [&kindName](const char* other) { return kindName == other; });
    if(it == KIND_NAMES.end())
        throw GameDataError(context + ": unknown kind '" + kindName + "' (" + joinNames(KIND_NAMES) + ")");
    kind = static_cast<EffectKind>(it - KIND_NAMES.begin());
    if(const auto value = luaData.getOptional<double>("default"))
    {
        const auto [minValue, maxValue] = GetRange(kind);
        if(!(*value >= minValue && *value <= maxValue))
        {
            throw GameDataError(context + ": default must be in [" + std::to_string(minValue) + ", "
                                + std::to_string(maxValue) + "]");
        }
        defaultValue = static_cast<int>(std::lround(*value * Curve::ONE));
    }
    if(const auto value = luaData.getOptional<double>("bonus"))
    {
        if(kind != EffectKind::Satisfaction)
            throw GameDataError(context + ": only effects with kind = \"satisfaction\" have a bonus");
        if(!(*value >= 1 && *value <= 100) || *value != std::floor(*value))
            throw GameDataError(context + ": bonus must be a whole number in [1, 100] (percentage points)");
        bonus = static_cast<unsigned>(*value);
    }
    luaData.checkUnused();
}

int EffectUse::Get(const MeasureValues& values, const int neutral) const
{
    int result = Curve::ONE;
    bool isNegative = false;
    for(const auto& [measure, curve] : curves)
    {
        const int value = curve.Get(values[measure]);
        isNegative |= value < 0;
        result = multiply(result, std::abs(value));
    }
    // Ist mindestens eine Zahl negativ, ist es auch das Ergebnis: Zwei Kurven, die beide etwas verschlechtern, machen
    // zusammen nichts besser
    if(isNegative)
        result = -result;
    for(const auto& [measure, curve] : strength)
        result = neutral + multiply(result - neutral, curve.Get(values[measure]));
    return result;
}

std::vector<EffectUse> readEffectUses(CheckedLuaTable& luaData, const std::string& context)
{
    std::vector<EffectUse> result;
    const auto table = luaData.getOptional<kaguya::LuaTable>("effects");
    if(!table)
        return result;
    for(const std::string& name : table->keys<std::string>())
    {
        const kaguya::LuaRef value = (*table)[name];
        const std::string effectContext = context + ", effect '" + name + "'";
        // Welche Werte erlaubt sind, prüft Content, wenn die Art des Effekts bekannt ist
        constexpr double MAX_VALUE = 1000;
        EffectUse use;
        use.effect = name;
        if(value.type() == kaguya::LuaRef::TYPE_NUMBER)
            use.curves.emplace_back(Measure::Fulfilment, Curve(value, -MAX_VALUE, MAX_VALUE, effectContext));
        else if(value.type() == kaguya::LuaRef::TYPE_TABLE)
        {
            const auto data = value.get<kaguya::LuaTable>();
            use.curves = readCurves(data, -MAX_VALUE, MAX_VALUE, effectContext);
            const kaguya::LuaRef strengthValue = data["strength"];
            if(strengthValue.type() == kaguya::LuaRef::TYPE_TABLE)
                use.strength = readCurves(strengthValue.get<kaguya::LuaTable>(), 0, 1, effectContext + ", strength");
            else if(!strengthValue.isNilref())
            {
                throw GameDataError(
                  effectContext
                  + ": strength needs a measure, e.g. strength = { temperature = { [0] = 1, [33] = 0 } }");
            }
        }
        if(use.curves.empty())
            throw GameDataError(effectContext
                                + ": needs a number or a curve, e.g. { fulfilment = { [0] = 0.5, [50] = 1 } }");
        result.push_back(std::move(use));
    }
    std::sort(result.begin(), result.end(),
              [](const EffectUse& lhs, const EffectUse& rhs) { return lhs.effect < rhs.effect; });
    return result;
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Curve.h"
#include "WorldDescription.h"
#include "s25util/warningSuppression.h"
#include <kaguya/kaguya.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace {
int toThousandths(const kaguya::LuaRef& value, const double minValue, const double maxValue, const std::string& context)
{
    const double number = value.type() == kaguya::LuaRef::TYPE_NUMBER ? value.get<double>() : std::nan("");
    // NaN fällt hier auch durch
    if(!(number >= minValue && number <= maxValue))
    {
        throw GameDataError(context + ": the results of a curve must be numbers in [" + std::to_string(minValue) + ", "
                            + std::to_string(maxValue) + "]");
    }
    return static_cast<int>(std::lround(number * Curve::ONE));
}
} // namespace

Curve::Curve(std::vector<std::pair<int, int>> points) : points_(std::move(points))
{
    if(points_.empty())
        throw GameDataError("A curve needs at least one point");
    std::sort(points_.begin(), points_.end());
}

Curve::Curve(const kaguya::LuaRef& value, const double minValue, const double maxValue, const std::string& context,
             const int maxX)
{
    points_.clear();
    if(value.type() == kaguya::LuaRef::TYPE_NUMBER)
    {
        points_.emplace_back(0, toThousandths(value, minValue, maxValue, context));
        return;
    }
    if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        throw GameDataError(context + ": a curve is a number or points like { [20] = 0, [70] = 1 }");
    const auto table = value.get<kaguya::LuaTable>();
    for(const kaguya::LuaRef& key : table.keys())
    {
        const double x = key.type() == kaguya::LuaRef::TYPE_NUMBER ? key.get<double>() : -1.;
        if(!(x >= 0 && x <= maxX) || x != std::floor(x))
        {
            throw GameDataError(context + ": the points of a curve are whole numbers from 0 to " + std::to_string(maxX)
                                + " in square brackets, e.g. "
                                  "{ [20] = 0, [70] = 1 }");
        }
        points_.emplace_back(static_cast<int>(x), toThousandths(table[key], minValue, maxValue, context));
    }
    if(points_.empty())
        throw GameDataError(context + ": a curve needs at least one point");
    std::sort(points_.begin(), points_.end());
}

int Curve::Get(const int x) const
{
    if(x <= points_.front().first)
        return points_.front().second;
    if(x >= points_.back().first)
        return points_.back().second;
    const auto next = std::upper_bound(points_.begin(), points_.end(), x,
                                       [](const int lhs, const std::pair<int, int>& rhs) { return lhs < rhs.first; });
    const auto& [x1, y1] = *next;
    const auto& [x0, y0] = *(next - 1);
    const int64_t width = x1 - x0;
    // Kaufmännisch gerundet, auch unter 0
    const int64_t part = int64_t(y1 - y0) * (x - x0) * 2;
    return y0 + static_cast<int>((part + (part >= 0 ? width : -width)) / (width * 2));
}

int Curve::GetMin() const
{
    return std::min_element(points_.begin(), points_.end(),
                            [](const auto& lhs, const auto& rhs) { return lhs.second < rhs.second; })
      ->second;
}

int Curve::GetMax() const
{
    return std::max_element(points_.begin(), points_.end(),
                            [](const auto& lhs, const auto& rhs) { return lhs.second < rhs.second; })
      ->second;
}

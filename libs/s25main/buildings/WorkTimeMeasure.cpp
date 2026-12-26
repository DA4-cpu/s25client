// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorkTimeMeasure.h"
#include "EconomyStatistics.h"
#include "SerializedGameData.h"
#include <algorithm>
#include <limits>

namespace {
/// Erste Minute der Messung, wenn `minute` die laufende ist
unsigned firstMinuteOf(const unsigned minute)
{
    return minute + 1 > WorkTimeMeasure::NUM_MINUTES ? minute + 1 - WorkTimeMeasure::NUM_MINUTES : 0u;
}

/// Ruft `func(minute, gfs)` für jede Minute auf, in die die Zeit von `from` bis `to` (ohne `to`) fällt, ab der Minute
/// `first`
template<class T_Func>
void forEachMinute(unsigned from, const unsigned to, const unsigned first, const T_Func& func)
{
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    from = std::max(from, first * gfsPerMinute);
    while(from < to)
    {
        const unsigned minute = from / gfsPerMinute;
        const unsigned end = std::min(to, (minute + 1) * gfsPerMinute);
        func(minute, end - from);
        from = end;
    }
}

uint16_t addCapped(const uint16_t value, const unsigned add)
{
    return static_cast<uint16_t>(std::min<unsigned>(value + add, std::numeric_limits<uint16_t>::max()));
}
} // namespace

unsigned WorkTimeMeasure::Totals::GetProductivity() const
{
    if(targetGFs == 0)
        return 0;
    return static_cast<unsigned>(static_cast<uint64_t>(std::min(workedGFs, targetGFs)) * 100u / targetGFs);
}

unsigned WorkTimeMeasure::Totals::GetInputWaitPercent() const
{
    if(targetGFs == 0)
        return 0;
    return static_cast<unsigned>(static_cast<uint64_t>(std::min(inputWaitGFs, targetGFs)) * 100u / targetGFs);
}

unsigned WorkTimeMeasure::Totals::GetFetchPercent() const
{
    if(targetGFs == 0)
        return 0;
    return static_cast<unsigned>(static_cast<uint64_t>(std::min(fetchGFs, targetGFs)) * 100u / targetGFs);
}

WorkTimeMeasure::Minute& WorkTimeMeasure::At(const unsigned minute)
{
    Minute& entry = minutes_[minute % NUM_MINUTES];
    if(entry.minute != minute)
    {
        entry = Minute();
        entry.minute = minute;
    }
    return entry;
}

void WorkTimeMeasure::AddSpan(const Mode mode, const unsigned from, const unsigned to)
{
    if(mode == Mode::Off || to <= from)
        return;
    // Nur die Minuten, die bei `to` noch zur Messung gehören (ältere sind verworfen)
    const unsigned first = firstMinuteOf(to / EconomyStatistics::GetGFsPerMinute());
    forEachMinute(from, to, first, [&](const unsigned minute, const unsigned gfs) {
        Minute& entry = At(minute);
        entry.targetGFs += gfs;
        if(mode == Mode::Working)
            entry.workedGFs += gfs;
        else if(mode == Mode::WaitingForInputs)
            entry.inputWaitGFs += gfs;
        else if(mode == Mode::Fetching)
            entry.fetchGFs += gfs;
    });
}

void WorkTimeMeasure::SetMode(const Mode mode, const unsigned gf)
{
    if(mode == mode_)
        return;
    AddSpan(mode_, since_, gf);
    mode_ = mode;
    since_ = gf;
    if(mode == Mode::WaitingForInputs)
    {
        Minute& entry = At(gf / EconomyStatistics::GetGFsPerMinute());
        entry.inputMissingCount = addCapped(entry.inputMissingCount, 1);
    }
}

void WorkTimeMeasure::AddProduced(const unsigned count, const unsigned gf)
{
    Minute& entry = At(gf / EconomyStatistics::GetGFsPerMinute());
    entry.produced = addCapped(entry.produced, count);
}

WorkTimeMeasure::Totals WorkTimeMeasure::Get(const unsigned gf) const
{
    Totals result;
    const unsigned current = gf / EconomyStatistics::GetGFsPerMinute();
    const unsigned first = firstMinuteOf(current);
    for(const Minute& entry : minutes_)
    {
        if(entry.minute == NO_MINUTE || entry.minute < first || entry.minute > current)
            continue;
        result.targetGFs += entry.targetGFs;
        result.workedGFs += entry.workedGFs;
        result.inputWaitGFs += entry.inputWaitGFs;
        result.fetchGFs += entry.fetchGFs;
        result.inputMissingCount += entry.inputMissingCount;
        result.produced += entry.produced;
    }
    // Die laufende Zeit des aktuellen Zustands
    if(mode_ != Mode::Off)
    {
        forEachMinute(since_, gf, first, [&](unsigned, const unsigned gfs) {
            result.targetGFs += gfs;
            if(mode_ == Mode::Working)
                result.workedGFs += gfs;
            else if(mode_ == Mode::WaitingForInputs)
                result.inputWaitGFs += gfs;
            else if(mode_ == Mode::Fetching)
                result.fetchGFs += gfs;
        });
    }
    return result;
}

void WorkTimeMeasure::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(static_cast<uint8_t>(mode_));
    sgd.PushUnsignedInt(since_);
    for(const Minute& entry : minutes_)
    {
        sgd.PushUnsignedInt(entry.minute);
        sgd.PushUnsignedInt(entry.targetGFs);
        sgd.PushUnsignedInt(entry.workedGFs);
        sgd.PushUnsignedInt(entry.inputWaitGFs);
        sgd.PushUnsignedInt(entry.fetchGFs);
        sgd.PushUnsignedShort(entry.inputMissingCount);
        sgd.PushUnsignedShort(entry.produced);
    }
}

void WorkTimeMeasure::Deserialize(SerializedGameData& sgd)
{
    const uint8_t mode = sgd.PopUnsignedChar();
    if(mode > static_cast<uint8_t>(Mode::WaitingOther))
        throw SerializedGameData::Error("Invalid work mode of a building");
    mode_ = static_cast<Mode>(mode);
    since_ = sgd.PopUnsignedInt();
    for(Minute& entry : minutes_)
    {
        entry.minute = sgd.PopUnsignedInt();
        entry.targetGFs = sgd.PopUnsignedInt();
        entry.workedGFs = sgd.PopUnsignedInt();
        entry.inputWaitGFs = sgd.PopUnsignedInt();
        entry.fetchGFs = sgd.PopUnsignedInt();
        entry.inputMissingCount = sgd.PopUnsignedShort();
        entry.produced = sgd.PopUnsignedShort();
    }
}

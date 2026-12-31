// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorkTimeMeasure.h"
#include "EconomyStatistics.h"
#include "SerializedGameData.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include <algorithm>
#include <limits>
#include <map>

namespace {
/// Erste Minute der Messung, wenn `minute` die laufende ist
unsigned firstMinuteOf(const unsigned minute)
{
    return minute + 1 > WorkTimeMeasure::NUM_MINUTES ? minute + 1 - WorkTimeMeasure::NUM_MINUTES : 0u;
}
/// Dasselbe, aber keine Minute, die vor dem GF `since` beginnt
unsigned firstMinuteOf(const unsigned minute, const unsigned since)
{
    const unsigned gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    return std::max(firstMinuteOf(minute), (since + gfsPerMinute - 1u) / gfsPerMinute);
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
    const uint32_t successGFs = workedGFs - std::min(vainGFs, workedGFs);
    return static_cast<unsigned>(static_cast<uint64_t>(std::min(successGFs, targetGFs)) * 100u / targetGFs);
}

unsigned WorkTimeMeasure::Totals::GetWorkedPercent() const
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
        if(mode == Mode::OnBreak)
        {
            entry.breakGFs += gfs;
            return;
        }
        entry.targetGFs += gfs;
        if(mode == Mode::Working || mode == Mode::WorkingInVain)
            entry.workedGFs += gfs;
        else if(mode == Mode::WaitingForInputs)
            entry.inputWaitGFs += gfs;
        else if(mode == Mode::Fetching)
            entry.fetchGFs += gfs;
        else if(mode == Mode::FlagFull)
            entry.flagFullGFs += gfs;
        if(mode == Mode::WorkingInVain)
            entry.vainGFs += gfs;
    });
}

void WorkTimeMeasure::SetMode(const Mode mode, const unsigned gf)
{
    if(mode == mode_)
        return;
    AddSpan(mode_, since_, gf);
    if(mode == Mode::Working)
        stepSince_ = gf;
    mode_ = mode;
    since_ = gf;
    if(mode == Mode::WaitingForInputs)
    {
        Minute& entry = At(gf / EconomyStatistics::GetGFsPerMinute());
        entry.inputMissingCount = addCapped(entry.inputMissingCount, 1);
    }
}

void WorkTimeMeasure::BeginStep(const unsigned gf)
{
    SetMode(Mode::Working, gf);
    stepSince_ = gf;
}

void WorkTimeMeasure::CountTrip(const unsigned gf)
{
    Minute& entry = At(gf / EconomyStatistics::GetGFsPerMinute());
    entry.trips = addCapped(entry.trips, 1);
}

void WorkTimeMeasure::FailStep(const Failure reason, const unsigned gf)
{
    if(mode_ != Mode::Working)
        return;
    SetMode(Mode::WorkingInVain, gf);
    uint16_t& count = At(gf / EconomyStatistics::GetGFsPerMinute()).failures[static_cast<unsigned>(reason)];
    count = addCapped(count, 1);
    // Seit dem Beginn des Schritts lief die Zeit ohne Unterbrechung im Zustand Working, sie ist schon gezählt
    const unsigned first = firstMinuteOf(gf / EconomyStatistics::GetGFsPerMinute());
    forEachMinute(stepSince_, gf, first, [&](const unsigned minute, const unsigned gfs) { At(minute).vainGFs += gfs; });
}

void WorkTimeMeasure::AddWare(const WareFlow flow, const GoodType good, const unsigned gf)
{
    std::vector<WareCount>& wares = At(gf / EconomyStatistics::GetGFsPerMinute()).wares;
    const auto it =
      helpers::find_if(wares, [&](const WareCount& entry) { return entry.flow == flow && entry.good == good; });
    if(it == wares.end())
        wares.push_back({flow, good, 1});
    else
        it->count = addCapped(it->count, 1);
}

std::vector<std::pair<GoodType, unsigned>> WorkTimeMeasure::GetWares(const WareFlow flow, const unsigned gf,
                                                                     const unsigned since) const
{
    const unsigned current = gf / EconomyStatistics::GetGFsPerMinute();
    const unsigned first = firstMinuteOf(current, since);
    std::map<GoodType, unsigned> sums;
    for(const Minute& entry : minutes_)
    {
        if(entry.minute == NO_MINUTE || entry.minute < first || entry.minute > current)
            continue;
        for(const WareCount& ware : entry.wares)
        {
            if(ware.flow == flow)
                sums[ware.good] += ware.count;
        }
    }
    std::vector<std::pair<GoodType, unsigned>> result(sums.begin(), sums.end());
    std::stable_sort(result.begin(), result.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });
    return result;
}

WorkTimeMeasure::Totals WorkTimeMeasure::Get(const unsigned gf, const unsigned since) const
{
    Totals result;
    const unsigned current = gf / EconomyStatistics::GetGFsPerMinute();
    const unsigned first = firstMinuteOf(current, since);
    for(const Minute& entry : minutes_)
    {
        if(entry.minute == NO_MINUTE || entry.minute < first || entry.minute > current)
            continue;
        result.targetGFs += entry.targetGFs;
        result.workedGFs += entry.workedGFs;
        result.vainGFs += entry.vainGFs;
        result.inputWaitGFs += entry.inputWaitGFs;
        result.fetchGFs += entry.fetchGFs;
        result.flagFullGFs += entry.flagFullGFs;
        result.breakGFs += entry.breakGFs;
        result.trips += entry.trips;
        for(unsigned i = 0; i < NUM_FAILURES; ++i)
            result.failures[i] += entry.failures[i];
        result.inputMissingCount += entry.inputMissingCount;
        for(const WareCount& ware : entry.wares)
        {
            if(ware.flow == WareFlow::Made)
                result.produced += ware.count;
        }
    }
    // Die laufende Zeit des aktuellen Zustands
    if(mode_ != Mode::Off)
    {
        forEachMinute(since_, gf, first, [&](unsigned, const unsigned gfs) {
            if(mode_ == Mode::OnBreak)
            {
                result.breakGFs += gfs;
                return;
            }
            result.targetGFs += gfs;
            if(mode_ == Mode::Working || mode_ == Mode::WorkingInVain)
                result.workedGFs += gfs;
            else if(mode_ == Mode::WaitingForInputs)
                result.inputWaitGFs += gfs;
            else if(mode_ == Mode::Fetching)
                result.fetchGFs += gfs;
            else if(mode_ == Mode::FlagFull)
                result.flagFullGFs += gfs;
            if(mode_ == Mode::WorkingInVain)
                result.vainGFs += gfs;
        });
    }
    return result;
}

void WorkTimeMeasure::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(static_cast<uint8_t>(mode_));
    sgd.PushUnsignedInt(since_);
    sgd.PushUnsignedInt(stepSince_);
    for(const Minute& entry : minutes_)
    {
        sgd.PushUnsignedInt(entry.minute);
        sgd.PushUnsignedInt(entry.targetGFs);
        sgd.PushUnsignedInt(entry.workedGFs);
        sgd.PushUnsignedInt(entry.vainGFs);
        sgd.PushUnsignedInt(entry.inputWaitGFs);
        sgd.PushUnsignedInt(entry.fetchGFs);
        sgd.PushUnsignedInt(entry.flagFullGFs);
        sgd.PushUnsignedInt(entry.breakGFs);
        sgd.PushUnsignedShort(entry.trips);
        for(const uint16_t count : entry.failures)
            sgd.PushUnsignedShort(count);
        sgd.PushUnsignedShort(entry.inputMissingCount);
        sgd.PushVarSize(static_cast<unsigned>(entry.wares.size()));
        for(const WareCount& ware : entry.wares)
        {
            sgd.PushUnsignedChar(static_cast<uint8_t>(ware.flow));
            helpers::pushEnum<uint16_t>(sgd, ware.good);
            sgd.PushUnsignedShort(ware.count);
        }
    }
}

void WorkTimeMeasure::Deserialize(SerializedGameData& sgd)
{
    const uint8_t mode = sgd.PopUnsignedChar();
    if(mode > static_cast<uint8_t>(Mode::OnBreak))
        throw SerializedGameData::Error("Invalid work mode of a building");
    mode_ = static_cast<Mode>(mode);
    since_ = sgd.PopUnsignedInt();
    stepSince_ = sgd.PopUnsignedInt();
    for(Minute& entry : minutes_)
    {
        entry.minute = sgd.PopUnsignedInt();
        entry.targetGFs = sgd.PopUnsignedInt();
        entry.workedGFs = sgd.PopUnsignedInt();
        entry.vainGFs = sgd.PopUnsignedInt();
        entry.inputWaitGFs = sgd.PopUnsignedInt();
        entry.fetchGFs = sgd.PopUnsignedInt();
        entry.flagFullGFs = sgd.PopUnsignedInt();
        entry.breakGFs = sgd.PopUnsignedInt();
        entry.trips = sgd.PopUnsignedShort();
        for(uint16_t& count : entry.failures)
            count = sgd.PopUnsignedShort();
        entry.inputMissingCount = sgd.PopUnsignedShort();
        entry.wares.resize(sgd.PopVarSize());
        for(WareCount& ware : entry.wares)
        {
            const uint8_t flow = sgd.PopUnsignedChar();
            if(flow > static_cast<uint8_t>(WareFlow::Residents))
                throw SerializedGameData::Error("Invalid ware count of a building");
            ware.flow = static_cast<WareFlow>(flow);
            ware.good = helpers::popEnum<GoodType>(sgd);
            ware.count = sgd.PopUnsignedShort();
        }
    }
}

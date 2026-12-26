// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PorterCrew.h"
#include "SerializedGameData.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "gameTypes/GO_Type.h"
#include <algorithm>

unsigned PorterCrew::GetNumFree() const
{
    return static_cast<unsigned>(
      std::count_if(porters_.begin(), porters_.end(), [](const nofPorter* porter) { return porter->IsFree(); }));
}

nofPorter* PorterCrew::FindFree() const
{
    const auto it =
      std::find_if(porters_.begin(), porters_.end(), [](const nofPorter* porter) { return porter->IsFree(); });
    return it == porters_.end() ? nullptr : *it;
}

void PorterCrew::Remove(const nofPorter& porter)
{
    helpers::erase_if(porters_, [&porter](const nofPorter* entry) { return entry == &porter; });
}

void PorterCrew::Dissolve()
{
    std::vector<nofPorter*> porters;
    porters.swap(porters_);
    for(nofPorter* porter : porters)
        porter->LostWork();
}

void PorterCrew::AddWait(const unsigned gfs, const unsigned gf)
{
    constexpr unsigned MEASURE_GFS = 12000;
    if(gf - waitSince_ > MEASURE_GFS)
    {
        // Ältere Aufträge zählen nur noch zur Hälfte
        numWaits_ /= 2;
        waitGFs_ /= 2;
        waitSince_ = gf - MEASURE_GFS / 2;
    }
    ++numWaits_;
    waitGFs_ += gfs;
}

void PorterCrew::Serialize(SerializedGameData& sgd) const
{
    sgd.PushObjectContainer(porters_, true);
    sgd.PushUnsignedInt(lastHireGF_);
    sgd.PushUnsignedInt(waitSince_);
    sgd.PushUnsignedInt(numWaits_);
    sgd.PushUnsignedInt(waitGFs_);
}

void PorterCrew::Deserialize(SerializedGameData& sgd)
{
    sgd.PopObjectContainer(porters_, GO_Type::NofPorter);
    lastHireGF_ = sgd.PopUnsignedInt();
    waitSince_ = sgd.PopUnsignedInt();
    numWaits_ = sgd.PopUnsignedInt();
    waitGFs_ = sgd.PopUnsignedInt();
}

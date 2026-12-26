// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PorterCrew.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "civ/Content.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "gameTypes/GO_Type.h"
#include <algorithm>

namespace {
/// So lange gilt ein fehlendes Transportmittel als gebraucht (10 Minuten)
constexpr unsigned GEAR_MEMORY_GFS = 12000;
} // namespace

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

nofPorter* PorterCrew::FindFreeFor(const GoodType good) const
{
    const auto it = std::find_if(porters_.begin(), porters_.end(),
                                 [good](const nofPorter* porter) { return porter->IsFree() && porter->CanTake(good); });
    return it == porters_.end() ? nullptr : *it;
}

void PorterCrew::AddNewGear(const GoodType ware)
{
    const civ::TransportGear* info = civ::getActiveContent().GetTransportGear(ware);
    RTTR_Assert(info);
    if(info)
        gear_.push_back({ware, info->durability});
    gearMissingGF_ = NEVER;
}

void PorterCrew::PutGear(const GearItem& item)
{
    if(item.nodesLeft > 0)
        gear_.push_back(item);
}

GearItem PorterCrew::TakeGear(const unsigned minCapacity)
{
    const civ::Content& content = civ::getActiveContent();
    auto best = gear_.end();
    unsigned bestCapacity = 0;
    for(auto it = gear_.begin(); it != gear_.end(); ++it)
    {
        const unsigned capacity = content.GetTransportGear(it->ware)->capacity;
        if(capacity < minCapacity)
            continue;
        if(best == gear_.end() || capacity < bestCapacity
           || (capacity == bestCapacity && it->nodesLeft < best->nodesLeft))
        {
            best = it;
            bestCapacity = capacity;
        }
    }
    if(best == gear_.end())
        return {};
    const GearItem result = *best;
    gear_.erase(best);
    return result;
}

unsigned PorterCrew::GetBestFreeGear() const
{
    const civ::Content& content = civ::getActiveContent();
    unsigned result = 0;
    for(const GearItem& item : gear_)
        result = std::max(result, content.GetTransportGear(item.ware)->capacity);
    return result;
}

std::vector<GearItem> PorterCrew::GetAllGear() const
{
    std::vector<GearItem> result = gear_;
    for(const nofPorter* porter : porters_)
    {
        if(porter->GetGear().ware != GoodType::Nothing)
            result.push_back(porter->GetGear());
    }
    if(craftsman_ && craftsman_->GetGear().ware != GoodType::Nothing)
        result.push_back(craftsman_->GetGear());
    return result;
}

unsigned PorterCrew::GetNumMissingGear(const unsigned places, const unsigned gf) const
{
    const civ::Content& content = civ::getActiveContent();
    const std::vector<GearItem> all = GetAllGear();
    const auto numWorn = static_cast<unsigned>(std::count_if(all.begin(), all.end(), [&](const GearItem& item) {
        return item.nodesLeft <= content.GetGearReorderNodes(item.ware);
    }));
    const auto numGood = static_cast<unsigned>(all.size()) - numWorn;
    const bool isOneMoreNeeded = gearMissingGF_ != NEVER && gf - gearMissingGF_ <= GEAR_MEMORY_GFS;
    const unsigned wanted = std::min(places, numGood + numWorn + (isOneMoreNeeded ? 1u : 0u));
    const unsigned have = numGood + static_cast<unsigned>(orderedGear_.size());
    return wanted > have ? wanted - have : 0u;
}

bool PorterCrew::CanCarry(const GoodType good) const
{
    const civ::Content& content = civ::getActiveContent();
    const unsigned hands = content.GetTransport().capacity;
    const unsigned volume = content.GetVolume(good);
    return volume <= hands || content.IsWalking(good) || helpers::contains_if(GetAllGear(), [&](const GearItem& item) {
               return volume <= hands + content.GetTransportGear(item.ware)->capacity;
           });
}

bool PorterCrew::IsOrderedGear(const Ware& ware) const
{
    return helpers::contains(orderedGear_, &ware);
}

bool PorterCrew::RemoveOrderedGear(const Ware& ware)
{
    const auto it = std::find(orderedGear_.begin(), orderedGear_.end(), &ware);
    if(it == orderedGear_.end())
        return false;
    orderedGear_.erase(it);
    return true;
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
    {
        // Wer im Gebäude ist, rettet ein Transportmittel: zuerst das mit der größten Tragkraft
        if(porter->IsInside() && porter->GetGear().ware == GoodType::Nothing && !gear_.empty())
            porter->GiveGear(TakeGear(GetBestFreeGear()));
        porter->LostWork();
    }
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
    sgd.PushObject(craftsman_, true);
    sgd.PushVarSize(static_cast<unsigned>(gear_.size()));
    for(const GearItem& item : gear_)
    {
        helpers::pushEnum<uint16_t>(sgd, item.ware);
        sgd.PushUnsignedInt(item.nodesLeft);
    }
    sgd.PushObjectContainer(orderedGear_, true);
    sgd.PushUnsignedInt(gearMissingGF_);
    sgd.PushUnsignedInt(lastHireGF_);
    sgd.PushUnsignedInt(waitSince_);
    sgd.PushUnsignedInt(numWaits_);
    sgd.PushUnsignedInt(waitGFs_);
}

void PorterCrew::Deserialize(SerializedGameData& sgd)
{
    sgd.PopObjectContainer(porters_, GO_Type::NofPorter);
    craftsman_ = sgd.PopObject<nofPorter>(GO_Type::NofPorter);
    gear_.resize(sgd.PopVarSize());
    for(GearItem& item : gear_)
    {
        item.ware = helpers::popEnum<GoodType>(sgd);
        item.nodesLeft = sgd.PopUnsignedInt();
    }
    sgd.PopObjectContainer(orderedGear_, GO_Type::Ware);
    gearMissingGF_ = sgd.PopUnsignedInt();
    lastHireGF_ = sgd.PopUnsignedInt();
    waitSince_ = sgd.PopUnsignedInt();
    numWaits_ = sgd.PopUnsignedInt();
    waitGFs_ = sgd.PopUnsignedInt();
}

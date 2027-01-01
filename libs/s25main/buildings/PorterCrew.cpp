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
#include <tuple>

namespace {
/// So lange gilt ein fehlendes Transportmittel als gebraucht (10 Minuten)
constexpr unsigned GEAR_MEMORY_GFS = 12000;
} // namespace

const civ::GearMode& GearItem::GetMode() const
{
    const civ::TransportGear& gear = *civ::getActiveContent().GetTransportGear(ware);
    return gear.modes[std::min<std::size_t>(mode, gear.modes.size() - 1u)];
}

const FuelStore::Tank* FuelStore::Find(const unsigned kind) const
{
    const auto it = helpers::find_if(tanks_, [kind](const Tank& tank) { return tank.kind == kind; });
    return it == tanks_.end() ? nullptr : &*it;
}

FuelStore::Tank& FuelStore::Get(const unsigned kind)
{
    const auto it = helpers::find_if(tanks_, [kind](const Tank& tank) { return tank.kind == kind; });
    if(it != tanks_.end())
        return *it;
    tanks_.emplace_back();
    tanks_.back().kind = kind;
    return tanks_.back();
}

unsigned FuelStore::GetParts(const unsigned kind) const
{
    const Tank* tank = Find(kind);
    return tank ? tank->parts : 0u;
}

void FuelStore::AddWare(const unsigned kind)
{
    Get(kind).parts += civ::Fuel::WARE_PARTS;
}

bool FuelStore::HasEnough(const civ::Fuel& fuel, const unsigned num) const
{
    return !fuel.IsNeeded() || GetParts(fuel.kind) >= fuel.GetParts(num);
}

bool FuelStore::Take(const civ::Fuel& fuel, const unsigned num)
{
    if(!HasEnough(fuel, num))
        return false;
    if(fuel.IsNeeded())
        Get(fuel.kind).parts -= static_cast<unsigned>(fuel.GetParts(num));
    return true;
}

void FuelStore::Return(const civ::Fuel& fuel, const unsigned num)
{
    if(fuel.IsNeeded() && num > 0)
        Get(fuel.kind).parts += static_cast<unsigned>(fuel.GetParts(num));
}

std::vector<Ware*> FuelStore::GetOrdered(const unsigned kind) const
{
    const Tank* tank = Find(kind);
    return tank ? tank->ordered : std::vector<Ware*>();
}

std::vector<Ware*> FuelStore::GetAllOrdered() const
{
    std::vector<Ware*> result;
    for(const Tank& tank : tanks_)
        result.insert(result.end(), tank.ordered.begin(), tank.ordered.end());
    return result;
}

void FuelStore::AddOrdered(const unsigned kind, Ware& ware)
{
    Get(kind).ordered.push_back(&ware);
}

std::optional<unsigned> FuelStore::RemoveOrdered(const Ware& ware)
{
    for(Tank& tank : tanks_)
    {
        const auto it = std::find(tank.ordered.begin(), tank.ordered.end(), &ware);
        if(it == tank.ordered.end())
            continue;
        tank.ordered.erase(it);
        return tank.kind;
    }
    return std::nullopt;
}

unsigned FuelStore::GetNumStoredAndOrdered(const unsigned kind) const
{
    const Tank* tank = Find(kind);
    if(!tank)
        return 0;
    return (tank->parts + civ::Fuel::WARE_PARTS - 1u) / civ::Fuel::WARE_PARTS
           + static_cast<unsigned>(tank->ordered.size());
}

void FuelStore::Serialize(SerializedGameData& sgd) const
{
    sgd.PushVarSize(static_cast<unsigned>(tanks_.size()));
    for(const Tank& tank : tanks_)
    {
        sgd.PushVarSize(tank.kind);
        sgd.PushUnsignedInt(tank.parts);
        sgd.PushObjectContainer(tank.ordered, true);
    }
}

void FuelStore::Deserialize(SerializedGameData& sgd)
{
    tanks_.resize(sgd.PopVarSize());
    for(Tank& tank : tanks_)
    {
        tank.kind = sgd.PopVarSize();
        if(tank.kind >= civ::getActiveContent().GetFuelKinds().size())
            throw SerializedGameData::Error("Fuel of a building in the savegame does not fit the lua files");
        tank.parts = sgd.PopUnsignedInt();
        sgd.PopObjectContainer(tank.ordered, GO_Type::Ware);
    }
}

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
    if(item.ware == GoodType::Nothing)
        return;
    for(const civ::Fuel& fuel : item.GetMode().fuels)
        fuel_.Return(fuel, item.fuelNodes);
    if(item.nodesLeft > 0)
        gear_.push_back({item.ware, item.nodesLeft});
}

bool PorterCrew::IsReady(const civ::GearMode& mode) const
{
    const unsigned longest = civ::getActiveContent().GetLongestTrip(isWarehouse_);
    return std::all_of(mode.fuels.begin(), mode.fuels.end(),
                       [&](const civ::Fuel& fuel) { return fuel_.HasEnough(fuel, longest); });
}

bool PorterCrew::IsReady(const GearItem& item) const
{
    return helpers::contains_if(civ::getActiveContent().GetTransportGear(item.ware)->modes,
                                [this](const civ::GearMode& mode) { return IsReady(mode); });
}

GearItem PorterCrew::TakeGear(const unsigned minCapacity)
{
    const civ::Content& content = civ::getActiveContent();
    auto best = gear_.end();
    const civ::GearMode* bestMode = nullptr;
    unsigned bestIdx = 0;
    for(auto it = gear_.begin(); it != gear_.end(); ++it)
    {
        const std::vector<civ::GearMode>& modes = content.GetTransportGear(it->ware)->modes;
        for(unsigned i = 0; i < modes.size(); ++i)
        {
            const civ::GearMode& mode = modes[i];
            if(mode.capacity < minCapacity || !IsReady(mode))
                continue;
            const auto rank = [](const civ::GearMode& entry, const GearItem& item) {
                return std::make_tuple(300u - std::min(300u, entry.speed), entry.capacity, item.nodesLeft);
            };
            if(!bestMode || rank(mode, *it) < rank(*bestMode, *best))
            {
                best = it;
                bestMode = &mode;
                bestIdx = i;
            }
        }
    }
    if(!bestMode)
        return {};
    GearItem result = *best;
    gear_.erase(best);
    result.mode = static_cast<uint8_t>(bestIdx);
    // Das Futter für den ganzen Gang kommt mit, was übrig bleibt, kommt zurück (PutGear)
    const unsigned longest = content.GetLongestTrip(isWarehouse_);
    for(const civ::Fuel& fuel : bestMode->fuels)
    {
        if(fuel_.Take(fuel, longest))
            result.fuelNodes = longest;
    }
    return result;
}

unsigned PorterCrew::GetBestFreeGear() const
{
    const civ::Content& content = civ::getActiveContent();
    unsigned result = 0;
    for(const GearItem& item : gear_)
    {
        for(const civ::GearMode& mode : content.GetTransportGear(item.ware)->modes)
        {
            if(mode.capacity > result && IsReady(mode))
                result = mode.capacity;
        }
    }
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
    if(volume <= hands || content.IsWalking(good))
        return true;
    return helpers::contains_if(GetAllGear(), [&](const GearItem& item) {
        if(item.fuelNodes > 0 && volume <= hands + item.GetMode().capacity)
            return true;
        return helpers::contains_if(content.GetTransportGear(item.ware)->modes, [&](const civ::GearMode& mode) {
            return volume <= hands + mode.capacity && IsReady(mode);
        });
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
    fuel_.Serialize(sgd);
    sgd.PushObjectContainer(orderedGear_, true);
    sgd.PushUnsignedInt(gearMissingGF_);
    sgd.PushUnsignedInt(lastHireGF_);
    sgd.PushBool(needsFirst_);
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
    fuel_.Deserialize(sgd);
    sgd.PopObjectContainer(orderedGear_, GO_Type::Ware);
    gearMissingGF_ = sgd.PopUnsignedInt();
    lastHireGF_ = sgd.PopUnsignedInt();
    needsFirst_ = sgd.PopBool();
    waitSince_ = sgd.PopUnsignedInt();
    numWaits_ = sgd.PopUnsignedInt();
    waitGFs_ = sgd.PopUnsignedInt();
}

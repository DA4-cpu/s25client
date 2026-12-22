// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "noDeposit.h"
#include "EventManager.h"
#include "FOWObjects.h"
#include "SerializedGameData.h"
#include "civ/Content.h"
#include "civ/Graphics.h"
#include <algorithm>

noDeposit::noDeposit(const MapPoint pos, const unsigned objIdx, const unsigned state)
    : noCoordBase(NodalObjectType::Deposit, pos), objIdx(static_cast<uint8_t>(objIdx)),
      state(static_cast<uint8_t>(state)), grownState(static_cast<uint8_t>(state)), growthSpeed_(100), growEvent(nullptr)
{}

noDeposit::noDeposit(SerializedGameData& sgd, const unsigned obj_id)
    : noCoordBase(sgd, obj_id), objIdx(sgd.PopUnsignedChar()), state(sgd.PopUnsignedChar()), grownState(state),
      growthSpeed_(100), growEvent(nullptr)
{
    grownState = sgd.PopUnsignedChar();
    growthSpeed_ = sgd.PopUnsignedShort();
    growEvent = sgd.PopEvent();
    guests_.Deserialize(sgd);
}

namespace {
/// GFs per growth step of a planted object. growthSpeed: Wachstumstempo in Prozent
unsigned getGrowStepGFs(unsigned objIdx, unsigned grownState, unsigned growthSpeed)
{
    const civ::CustomMapObject* obj = civ::getActiveContent().GetMapObject(objIdx);
    const unsigned growGFs = obj ? obj->growGFs : 1u;
    return std::max(1u, growGFs * 100u / (std::max(1u, grownState) * std::max(1u, growthSpeed)));
}
} // namespace

noDeposit* noDeposit::CreatePlanted(const MapPoint pos, const unsigned objIdx, const unsigned growthSpeed)
{
    const civ::CustomMapObject* obj = civ::getActiveContent().GetMapObject(objIdx);
    const unsigned plantSize = obj ? std::max(1u, obj->plantSize) : 1u;
    auto* deposit = new noDeposit(pos, objIdx, 0);
    deposit->grownState = static_cast<uint8_t>(plantSize - 1u);
    deposit->growthSpeed_ = static_cast<uint16_t>(growthSpeed);
    deposit->growEvent = GetEvMgr().AddEvent(deposit, getGrowStepGFs(objIdx, deposit->grownState, growthSpeed));
    return deposit;
}

void noDeposit::Destroy()
{
    GetEvMgr().RemoveEvent(growEvent);
    noCoordBase::Destroy();
}

void noDeposit::Serialize(SerializedGameData& sgd) const
{
    noCoordBase::Serialize(sgd);
    sgd.PushUnsignedChar(objIdx);
    sgd.PushUnsignedChar(state);
    sgd.PushUnsignedChar(grownState);
    sgd.PushUnsignedShort(growthSpeed_);
    sgd.PushEvent(growEvent);
    guests_.Serialize(sgd);
}

void noDeposit::HandleEvent(const unsigned /*id*/)
{
    growEvent = nullptr;
    if(state < grownState)
        ++state;
    if(state < grownState)
        growEvent = GetEvMgr().AddEvent(this, getGrowStepGFs(objIdx, grownState, growthSpeed_));
    else
    {
        // Gewachsen: ein neuer Wirt, er kann Gäste bekommen (rttr:AddMapResource mit host)
        civ::addGuests(*world, pos);
    }
}

void noDeposit::Draw(DrawPoint drawPt)
{
    civ::drawMapObject(objIdx, state, drawPt);
    if(!guests_.empty())
        guests_.Draw(drawPt, GetEvMgr().GetCurrentGF());
}

std::unique_ptr<FOWObject> noDeposit::CreateFOWObject() const
{
    return std::make_unique<fowDeposit>(objIdx, state);
}

void noDeposit::Collect()
{
    if(state)
        --state;
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "noDeposit.h"
#include "EventManager.h"
#include "FOWObjects.h"
#include "GameInterface.h"
#include "SerializedGameData.h"
#include "civ/Content.h"
#include "civ/Graphics.h"
#include "world/GameWorld.h"
#include <algorithm>

namespace {
/// Nummern der Events (HandleEvent)
constexpr unsigned EVENT_GROW = 0;
constexpr unsigned EVENT_REGROW = 1;
} // namespace

noDeposit::noDeposit(const MapPoint pos, const unsigned objIdx, const unsigned state)
    : noCoordBase(NodalObjectType::Deposit, pos), objIdx(static_cast<uint8_t>(objIdx)),
      state(static_cast<uint8_t>(state)), grownState(static_cast<uint8_t>(state)), planted_(false), empty_(false),
      growthSpeed_(100), growEvent(nullptr), regrowEvent_(nullptr)
{}

noDeposit::noDeposit(SerializedGameData& sgd, const unsigned obj_id)
    : noCoordBase(sgd, obj_id), objIdx(sgd.PopUnsignedChar()), state(sgd.PopUnsignedChar()), grownState(state),
      planted_(false), empty_(false), growthSpeed_(100), growEvent(nullptr), regrowEvent_(nullptr)
{
    grownState = sgd.PopUnsignedChar();
    planted_ = sgd.PopBool();
    empty_ = sgd.PopBool();
    growthSpeed_ = sgd.PopUnsignedShort();
    growEvent = sgd.PopEvent();
    regrowEvent_ = sgd.PopEvent();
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
    deposit->planted_ = true;
    deposit->grownState = static_cast<uint8_t>(plantSize - 1u);
    deposit->growthSpeed_ = static_cast<uint16_t>(growthSpeed);
    deposit->growEvent =
      GetEvMgr().AddEvent(deposit, getGrowStepGFs(objIdx, deposit->grownState, growthSpeed), EVENT_GROW);
    return deposit;
}

void noDeposit::Destroy()
{
    GetEvMgr().RemoveEvent(growEvent);
    GetEvMgr().RemoveEvent(regrowEvent_);
    noCoordBase::Destroy();
}

void noDeposit::Serialize(SerializedGameData& sgd) const
{
    noCoordBase::Serialize(sgd);
    sgd.PushUnsignedChar(objIdx);
    sgd.PushUnsignedChar(state);
    sgd.PushUnsignedChar(grownState);
    sgd.PushBool(planted_);
    sgd.PushBool(empty_);
    sgd.PushUnsignedShort(growthSpeed_);
    sgd.PushEvent(growEvent);
    sgd.PushEvent(regrowEvent_);
    guests_.Serialize(sgd);
}

void noDeposit::HandleEvent(const unsigned id)
{
    if(id == EVENT_REGROW)
    {
        HandleRegrowEvent();
        return;
    }
    growEvent = nullptr;
    if(state < grownState)
        ++state;
    if(state < grownState)
        growEvent = GetEvMgr().AddEvent(this, getGrowStepGFs(objIdx, grownState, growthSpeed_), EVENT_GROW);
    else
    {
        // Gewachsen: ein neuer Wirt, er kann Gäste bekommen (rttr:AddMapResource mit host)
        civ::addGuests(*world, pos);
    }
}

unsigned noDeposit::GetRegrowGFs() const
{
    if(planted_)
        return 0;
    const civ::CustomMapObject* obj = civ::getActiveContent().GetMapObject(objIdx);
    return obj ? obj->regrowGFs : 0u;
}

void noDeposit::HandleRegrowEvent()
{
    regrowEvent_ = nullptr;
    if(!empty_)
    {
        if(state < grownState)
            ++state;
    } else if(!world->GetNode(pos).reserved)
    {
        empty_ = false;
        EmptyStateChanged();
    }
    // Reserviert: Ein Arbeiter ist unterwegs, um auf dem leeren Vorkommen zu pflanzen. Erst einen Zeitraum später
    // wieder versuchen, sonst wäre sein Weg umsonst
    const unsigned regrowGFs = GetRegrowGFs();
    if((empty_ || state < grownState) && regrowGFs > 0)
        regrowEvent_ = GetEvMgr().AddEvent(this, regrowGFs, EVENT_REGROW);
}

void noDeposit::EmptyStateChanged()
{
    world->RecalcBQAroundPoint(pos);
    if(world->GetGameInterface())
        world->GetGameInterface()->GI_UpdateMinimap(pos);
}

void noDeposit::Draw(DrawPoint drawPt)
{
    if(empty_)
        civ::drawEmptyMapObject(objIdx, drawPt);
    else
        civ::drawMapObject(objIdx, state, drawPt);
    if(!guests_.empty())
        guests_.Draw(drawPt, GetEvMgr().GetCurrentGF());
}

std::unique_ptr<FOWObject> noDeposit::CreateFOWObject() const
{
    return std::make_unique<fowDeposit>(objIdx, state, empty_);
}

void noDeposit::Collect()
{
    if(empty_)
        return;
    const unsigned regrowGFs = GetRegrowGFs();
    if(state)
        --state;
    else if(regrowGFs > 0)
    {
        empty_ = true;
        EmptyStateChanged();
    }
    // Der Zeitraum läuft weiter, wenn schon eine Ware nachwächst
    if(regrowGFs > 0 && !regrowEvent_)
        regrowEvent_ = GetEvMgr().AddEvent(this, regrowGFs, EVENT_REGROW);
}

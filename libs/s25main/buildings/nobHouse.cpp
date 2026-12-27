// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nobHouse.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Ware.h"
#include "world/GameWorld.h"

nobHouse::nobHouse(const BuildingType type, const MapPoint pos, const unsigned char player, const Nation nation)
    : noBuilding(type, pos, player, nation)
{}

nobHouse::nobHouse(SerializedGameData& sgd, const unsigned obj_id) : noBuilding(sgd, obj_id) {}

void nobHouse::AddWare(std::unique_ptr<Ware> ware)
{
    RTTR_Assert(false);
    ware->WareLost(player);
    ware->Destroy();
}

void nobHouse::TakeWare(Ware* /*ware*/)
{
    RTTR_Assert(false);
}

void nobHouse::WareLost(Ware& /*ware*/)
{
    RTTR_Assert(false);
}

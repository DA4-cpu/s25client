// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/FishGrounds.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "world/GameWorld.h"
#include "gameTypes/Resource.h"
#include <algorithm>

namespace civ {

bool doFishGroundsRegrow(const GameWorldBase& world)
{
    return isEnabled(world) && getActiveContent().GetFishRegrowGFs() > 0;
}

void regrowFish(GameWorld& world, const unsigned currentGF)
{
    if(!doFishGroundsRegrow(world))
        return;
    const unsigned regrowGFs = getActiveContent().GetFishRegrowGFs();
    const unsigned width = world.GetWidth();
    const unsigned numNodes = width * world.GetHeight();
    for(unsigned idx = currentGF % regrowGFs; idx < numNodes; idx += regrowGFs)
    {
        const MapPoint pt(static_cast<MapCoord>(idx % width), static_cast<MapCoord>(idx / width));
        Resource resources = world.GetNode(pt).resources;
        if(resources.getType() != ResourceType::Fish || resources.getAmount() >= FISH_PER_NODE)
            continue;
        resources.setAmount(static_cast<uint8_t>(resources.getAmount() + 1u));
        world.SetResource(pt, resources);
    }
}

unsigned getFish(const GameWorldBase& world, const MapPoint pt)
{
    const Resource resources = world.GetNode(pt).resources;
    return resources.has(ResourceType::Fish) ? resources.getAmount() : 0u;
}

bool isEmptyFishGround(const GameWorldBase& world, const MapPoint pt)
{
    const Resource resources = world.GetNode(pt).resources;
    return resources.getType() == ResourceType::Fish && resources.getAmount() == 0u && doFishGroundsRegrow(world);
}

unsigned getLastingFish(const GameWorldBase& world, const MapPoint pt)
{
    if(world.GetNode(pt).resources.getType() != ResourceType::Fish)
        return 0;
    const unsigned fish = getFish(world, pt);
    return doFishGroundsRegrow(world) ? std::max(fish, FISH_PER_NODE) : fish;
}

} // namespace civ

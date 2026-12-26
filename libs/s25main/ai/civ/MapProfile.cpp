// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ai/civ/MapProfile.h"
#include "RttrForeachPt.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/Guests.h"
#include "civ/TechTree.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapNode.h"
#include "gameData/TerrainDesc.h"
#include <algorithm>

namespace civai {

bool isTreeForWoodcutter(const noBase* obj)
{
    if(obj->GetType() != NodalObjectType::Tree)
        return false;
    const auto* tree = static_cast<const noTree*>(obj);
    return tree->ProducesWood()
           && !tree->GetGuests().HasAny(civ::getActiveContent().GetSpare(BuildingType::Woodcutter));
}

bool isGuest(const unsigned mapObject)
{
    const civ::CustomMapObject* obj = civ::getActiveContent().GetMapObject(mapObject);
    return obj && obj->guest;
}

unsigned ResourceProfile::GetAmount(const Source& source) const
{
    switch(source.kind)
    {
        case SourceKind::None: return 1;
        case SourceKind::Trees: return trees;
        case SourceKind::StonePiles: return stones;
        case SourceKind::Animals: return animals;
        case SourceKind::Land: return land;
        case SourceKind::Ore: return resources[static_cast<ResourceType>(source.index)];
        case SourceKind::Fish: return resources[ResourceType::Fish];
        case SourceKind::Water: return resources[ResourceType::Water];
        case SourceKind::MapObject: return source.index < mapObjects.size() ? mapObjects[source.index] : 0u;
        case SourceKind::Plantable: return source.index < plantable.size() ? plantable[source.index] : 0u;
        case SourceKind::Breeders:
        {
            const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(static_cast<BuildingType>(source.index));
            unsigned result = 0;
            if(work && work->capture)
            {
                for(const unsigned kind : work->capture->animals)
                    result += kind < animalsOfKind.size() ? animalsOfKind[kind] : 0u;
            }
            return result;
        }
    }
    return 0;
}

void ResourceProfile::Subtract(const ResourceProfile& other)
{
    // `other` war mit Add dabei: kein Wert wird negativ
    trees -= std::min(trees, other.trees);
    stones -= std::min(stones, other.stones);
    animals -= std::min(animals, other.animals);
    for(unsigned i = 0; i < other.animalsOfKind.size() && i < animalsOfKind.size(); ++i)
        animalsOfKind[i] -= std::min(animalsOfKind[i], other.animalsOfKind[i]);
    land -= std::min(land, other.land);
    for(const auto type : helpers::enumRange<ResourceType>())
        resources[type] -= std::min(resources[type], other.resources[type]);
    for(unsigned i = 0; i < other.mapObjects.size() && i < mapObjects.size(); ++i)
        mapObjects[i] -= std::min(mapObjects[i], other.mapObjects[i]);
    for(unsigned i = 0; i < other.plantable.size() && i < plantable.size(); ++i)
        plantable[i] -= std::min(plantable[i], other.plantable[i]);
    for(unsigned i = 0; i < other.plantGrowth.size() && i < plantGrowth.size(); ++i)
        plantGrowth[i] -= std::min(plantGrowth[i], other.plantGrowth[i]);
}

void ResourceProfile::Add(const ResourceProfile& other)
{
    trees += other.trees;
    stones += other.stones;
    animals += other.animals;
    animalsOfKind.resize(std::max(animalsOfKind.size(), other.animalsOfKind.size()), 0u);
    for(unsigned i = 0; i < other.animalsOfKind.size(); ++i)
        animalsOfKind[i] += other.animalsOfKind[i];
    land += other.land;
    for(const auto type : helpers::enumRange<ResourceType>())
        resources[type] += other.resources[type];
    mapObjects.resize(std::max(mapObjects.size(), other.mapObjects.size()), 0u);
    for(unsigned i = 0; i < other.mapObjects.size(); ++i)
        mapObjects[i] += other.mapObjects[i];
    plantable.resize(std::max(plantable.size(), other.plantable.size()), 0u);
    for(unsigned i = 0; i < other.plantable.size(); ++i)
        plantable[i] += other.plantable[i];
    plantGrowth.resize(std::max(plantGrowth.size(), other.plantGrowth.size()), 0u);
    for(unsigned i = 0; i < other.plantGrowth.size(); ++i)
        plantGrowth[i] += other.plantGrowth[i];
}

MapProfile::MapProfile(const GameWorldBase& world, const unsigned playerId)
    : world_(world), numRegionsX_((world.GetWidth() + REGION_SIZE - 1) / REGION_SIZE),
      numRegionsY_((world.GetHeight() + REGION_SIZE - 1) / REGION_SIZE), playerId_(playerId),
      regions_(numRegionsX_ * numRegionsY_), ownedRegions_(regions_.size())
{
    const civ::Content& content = world.GetTechTree().GetContent();
    for(unsigned i = 0; i < content.GetMapObjects().size() && plantableObjects_.size() < MAX_PLANTABLE; ++i)
    {
        if(content.GetMapObjects()[i].CanBePlanted())
            plantableObjects_.push_back(i);
    }
    std::vector<std::vector<const MapResourceDesc*>> growRules;
    for(const unsigned objIdx : plantableObjects_)
        growRules.push_back(nofCustomPlanter::GetGrowRules(world, objIdx));
    staticInfo_.resize(static_cast<size_t>(world.GetWidth()) * world.GetHeight(), 0u);
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        uint64_t info = 0u;
        if(world.IsOfTerrain(pt, [](const TerrainDesc& t) { return t.Is(ETerrain::Buildable); }))
            info |= 1u;
        // Wo das Objekt wächst, entscheiden allein die Regeln (wie beim Pflanzen im Spiel), nicht das Bauland:
        // Papyrus wächst am Ufer ("shore_fresh"), diese Knoten grenzen an Wasser und sind nie ganz Bauland
        for(unsigned i = 0; i < plantableObjects_.size(); ++i)
        {
            if(nofCustomPlanter::GrowsNaturallyAt(world, pt, growRules[i]))
                info |= uint64_t(1) << (i + 1u);
        }
        staticInfo_[world.GetIdx(pt)] = info;
    }
    for(unsigned i = 0; i < regions_.size(); ++i)
        ScanRegion(i);
}

void MapProfile::Update(const unsigned numRegions)
{
    for(unsigned i = 0; i < numRegions && !regions_.empty(); ++i)
    {
        ScanRegion(nextRegion_);
        nextRegion_ = (nextRegion_ + 1) % regions_.size();
    }
}

unsigned MapProfile::CountSourceNodes(const GameWorldBase& world, const MapPoint pt, const unsigned radius,
                                      const Source& source)
{
    return CountSourceNodes(world, pt, radius, std::vector<Source>{source});
}

unsigned MapProfile::CountSourceNodes(const GameWorldBase& world, const MapPoint pt, const unsigned radius,
                                      const std::vector<Source>& sources)
{
    const auto hasSource = [&](const MapPoint curPt, const Source& source) {
        const noBase* obj = world.GetNO(curPt);
        const Resource resources = world.GetNode(curPt).resources;
        switch(source.kind)
        {
            // Nur Bäume, die der Holzfäller fällt (nicht die Ananas ohne eigenes Holz, nicht mit verschontem Gast)
            case SourceKind::Trees: return isTreeForWoodcutter(obj);
            case SourceKind::StonePiles: return obj->GetType() == NodalObjectType::Granite;
            case SourceKind::MapObject:
            {
                // Ein Gast (guest = true): die Wirte, auf denen er sitzt
                if(isGuest(source.index))
                {
                    const civ::GuestList* guests = civ::getHostGuests(world, curPt);
                    return guests && guests->Has(source.index);
                }
                return obj->GetType() == NodalObjectType::Deposit
                       && static_cast<const noDeposit*>(obj)->GetObjectIdx() == source.index;
            }
            case SourceKind::Ore:
                return resources.getAmount() > 0 && resources.getType() == static_cast<ResourceType>(source.index);
            // Leere Fischgründe zählen mit, wenn sie sich erholen
            case SourceKind::Fish: return civ::getLastingFish(world, curPt) > 0;
            case SourceKind::Water: return resources.getAmount() > 0 && resources.getType() == ResourceType::Water;
            case SourceKind::None:
            case SourceKind::Animals:
            case SourceKind::Land:
            case SourceKind::Plantable:
            case SourceKind::Breeders: return false;
        }
        return false;
    };
    unsigned result = 0;
    world.CheckPointsInRadius(
      pt, radius,
      [&](const MapPoint curPt, unsigned) {
          if(helpers::contains_if(sources, [&](const Source& source) { return hasSource(curPt, source); }))
              ++result;
          return false;
      },
      true);
    return result;
}

unsigned MapProfile::CountBreeders(const GameWorldBase& world, const MapPoint pt, const BuildingType bld)
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bld);
    if(!work || !work->capture)
        return 0;
    unsigned result = 0;
    world.CheckPointsInRadius(
      pt, work->capture->radius,
      [&](const MapPoint curPt, unsigned) {
          for(const noBase& figure : world.GetFigures(curPt))
          {
              if(figure.GetType() != NodalObjectType::Animal)
                  continue;
              const auto& animal = static_cast<const noAnimal&>(figure);
              if(animal.CanBeCaught() && helpers::contains(work->capture->animals, animal.GetKind()))
                  ++result;
          }
          return false;
      },
      true);
    return result;
}

unsigned MapProfile::GetRegionIdx(const MapPoint pt) const
{
    return (pt.y / REGION_SIZE) * numRegionsX_ + pt.x / REGION_SIZE;
}

MapPoint MapProfile::GetRegionCenter(const unsigned idx) const
{
    const unsigned x = std::min<unsigned>((idx % numRegionsX_) * REGION_SIZE + REGION_SIZE / 2, world_.GetWidth() - 1u);
    const unsigned y =
      std::min<unsigned>((idx / numRegionsX_) * REGION_SIZE + REGION_SIZE / 2, world_.GetHeight() - 1u);
    return MapPoint(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
}

MapPoint MapProfile::GetRegionOrigin(const unsigned idx) const
{
    return MapPoint(static_cast<MapCoord>((idx % numRegionsX_) * REGION_SIZE),
                    static_cast<MapCoord>((idx / numRegionsX_) * REGION_SIZE));
}

void MapProfile::ScanRegion(const unsigned idx)
{
    const auto numMapObjects = static_cast<unsigned>(world_.GetTechTree().GetContent().GetMapObjects().size());

    ResourceProfile& region = regions_[idx];
    ResourceProfile& owned = ownedRegions_[idx];
    // Die laufenden Summen: die alte Zählung der Region heraus, die neue am Ende hinein
    total_.Subtract(region);
    totalOwned_.Subtract(owned);
    region = ResourceProfile();
    owned = ResourceProfile();
    region.mapObjects.assign(numMapObjects, 0u);
    region.plantable.assign(numMapObjects, 0u);
    region.plantGrowth.assign(numMapObjects, 0u);
    owned.mapObjects.assign(numMapObjects, 0u);
    owned.plantable.assign(numMapObjects, 0u);
    owned.plantGrowth.assign(numMapObjects, 0u);

    const unsigned x0 = (idx % numRegionsX_) * REGION_SIZE, y0 = (idx / numRegionsX_) * REGION_SIZE;
    const unsigned x1 = std::min<unsigned>(x0 + REGION_SIZE, world_.GetWidth());
    const unsigned y1 = std::min<unsigned>(y0 + REGION_SIZE, world_.GetHeight());
    for(unsigned y = y0; y < y1; ++y)
    {
        for(unsigned x = x0; x < x1; ++x)
        {
            const MapPoint pt(x, y);
            const MapNode& node = world_.GetNode(pt);
            const bool isOwned = node.owner == playerId_ + 1;
            const auto add = [&](auto&& addTo) {
                addTo(region);
                if(isOwned)
                    addTo(owned);
            };
            const auto addPlantable = [&](const unsigned objIdx) {
                const unsigned growth = nofCustomPlanter::GetGrowthAt(world_, pt, objIdx);
                add([objIdx, growth](ResourceProfile& p) {
                    ++p.plantable[objIdx];
                    p.plantGrowth[objIdx] += growth;
                });
            };

            const ResourceType type = node.resources.getType();
            const unsigned amount =
              type == ResourceType::Fish ? civ::getLastingFish(world_, pt) : node.resources.getAmount();
            if(amount > 0)
            {
                add([&](ResourceProfile& p) { p.resources[type] += amount; });
            }
            for(const auto& figure : node.figures)
            {
                if(figure->GetType() != NodalObjectType::Animal)
                    continue;
                const unsigned kind = static_cast<const noAnimal&>(*figure).GetKind();
                add([kind](ResourceProfile& p) {
                    ++p.animals;
                    if(p.animalsOfKind.size() <= kind)
                        p.animalsOfKind.resize(kind + 1u, 0u);
                    ++p.animalsOfKind[kind];
                });
            }
            const noBase* obj = world_.GetNO(pt);
            // Freies Land: Zierobjekte, Schilder und leere nachwachsende Vorkommen dürfen verschwinden
            if(obj->CanBeReplaced())
            {
                const uint64_t info = staticInfo_[world_.GetIdx(pt)];
                if(info & 1u)
                    add([](ResourceProfile& p) { ++p.land; });
                for(unsigned i = 0; i < plantableObjects_.size(); ++i)
                {
                    if(info & (uint64_t(1) << (i + 1u)))
                        addPlantable(plantableObjects_[i]);
                }
            }
            // Gäste auf dem Wirt (Baum oder Kartenobjekt): je Gast seine volle Menge
            if(const civ::GuestList* guests = civ::getHostGuests(world_, pt))
            {
                for(const civ::GuestList::Guest& guest : guests->Get())
                {
                    const unsigned guestIdx = guest.objIdx;
                    const civ::CustomMapObject* guestObj = world_.GetTechTree().GetContent().GetMapObject(guestIdx);
                    if(guestIdx < numMapObjects && guestObj)
                    {
                        const unsigned units = guestObj->sizes;
                        add([guestIdx, units](ResourceProfile& p) { p.mapObjects[guestIdx] += units; });
                    }
                }
            }
            switch(obj->GetType())
            {
                case NodalObjectType::Tree:
                    if(isTreeForWoodcutter(obj))
                        add([](ResourceProfile& p) { ++p.trees; });
                    break;
                case NodalObjectType::Granite:
                {
                    const unsigned stones = static_cast<const noGranite*>(obj)->GetSize() + 1u;
                    add([stones](ResourceProfile& p) { p.stones += stones; });
                    break;
                }
                case NodalObjectType::Deposit:
                {
                    const auto* deposit = static_cast<const noDeposit*>(obj);
                    const unsigned objIdx = deposit->GetObjectIdx();
                    if(objIdx < numMapObjects)
                    {
                        const unsigned pieces = deposit->GetLastingAmount();
                        add([objIdx, pieces](ResourceProfile& p) { p.mapObjects[objIdx] += pieces; });
                        // Eine Pflanze ihrer Art erntet die Plantage (auch eine wilde): Teil ihrer Anbaufläche. Ein
                        // leeres Vorkommen ist oben schon als freies Land gezählt
                        if(!deposit->IsEmpty() && helpers::contains(plantableObjects_, objIdx))
                            addPlantable(objIdx);
                    }
                    break;
                }
                default: break;
            }
        }
    }
    total_.Add(region);
    totalOwned_.Add(owned);
}

} // namespace civai

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Guests.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Graphics.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "helpers/containerUtils.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace civ {

namespace {
    /// Volle Menge des Gastes (sizes)
    unsigned getFullAmount(const unsigned objIdx)
    {
        const CustomMapObject* obj = getActiveContent().GetMapObject(objIdx);
        return obj ? obj->sizes : 1u;
    }
} // namespace

bool GuestList::Has(const unsigned objIdx) const
{
    return helpers::contains_if(guests_, [objIdx](const Guest& guest) { return guest.objIdx == objIdx; });
}

bool GuestList::HasAny(const std::vector<unsigned>& objIndices) const
{
    return helpers::contains_if(
      guests_, [&objIndices](const Guest& guest) { return helpers::contains(objIndices, guest.objIdx); });
}

void GuestList::Add(const unsigned objIdx)
{
    if(Has(objIdx))
        return;
    Guest guest;
    guest.objIdx = static_cast<uint8_t>(objIdx);
    guest.amount = static_cast<uint8_t>(getFullAmount(objIdx));
    guest.refillAt = 0;
    guests_.push_back(guest);
}

unsigned GuestList::GetAmount(const unsigned objIdx, const unsigned currentGF) const
{
    for(const Guest& guest : guests_)
    {
        if(guest.objIdx != objIdx)
            continue;
        if(guest.refillAt != 0 && currentGF >= guest.refillAt)
            return getFullAmount(objIdx);
        return guest.amount;
    }
    return 0;
}

bool GuestList::Take(const unsigned objIdx, const unsigned currentGF)
{
    const unsigned amount = GetAmount(objIdx, currentGF);
    if(amount == 0)
        return false;
    for(Guest& guest : guests_)
    {
        if(guest.objIdx != objIdx)
            continue;
        guest.amount = static_cast<uint8_t>(amount - 1u);
        // refill Sekunden nach dem letzten Sammeln wieder voll
        const CustomMapObject* obj = getActiveContent().GetMapObject(objIdx);
        guest.refillAt = currentGF + std::max(1u, obj ? obj->refillGFs : 1u);
        return true;
    }
    return false;
}

void GuestList::Draw(const DrawPoint drawPt, const unsigned currentGF) const
{
    // Neben dem Fuß des Wirts, jeder Gast an einer anderen Stelle
    static const std::array<DrawPoint, 4> offsets = {DrawPoint(9, 3), DrawPoint(-9, 3), DrawPoint(0, 8),
                                                     DrawPoint(12, 9)};
    for(unsigned i = 0; i < guests_.size(); ++i)
    {
        const unsigned amount = GetAmount(guests_[i].objIdx, currentGF);
        if(amount > 0)
            drawMapObject(guests_[i].objIdx, amount - 1u, drawPt + offsets[i % offsets.size()]);
    }
}

void GuestList::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(static_cast<uint8_t>(guests_.size()));
    for(const Guest& guest : guests_)
    {
        sgd.PushUnsignedChar(guest.objIdx);
        sgd.PushUnsignedChar(guest.amount);
        sgd.PushUnsignedInt(guest.refillAt);
    }
}

void GuestList::Deserialize(SerializedGameData& sgd)
{
    guests_.resize(sgd.PopUnsignedChar());
    for(Guest& guest : guests_)
    {
        guest.objIdx = sgd.PopUnsignedChar();
        guest.amount = sgd.PopUnsignedChar();
        guest.refillAt = sgd.PopUnsignedInt();
    }
}

GuestList* getHostGuests(GameWorldBase& world, const MapPoint pt)
{
    noBase* obj = world.GetNO(pt);
    if(obj->GetGOT() == GO_Type::Tree)
    {
        auto* tree = static_cast<noTree*>(obj);
        return tree->IsStanding() ? &tree->GetGuests() : nullptr;
    }
    if(obj->GetGOT() == GO_Type::Deposit)
    {
        auto* deposit = static_cast<noDeposit*>(obj);
        return deposit->IsGrowing() ? nullptr : &deposit->GetGuests();
    }
    return nullptr;
}

const GuestList* getHostGuests(const GameWorldBase& world, const MapPoint pt)
{
    return getHostGuests(const_cast<GameWorldBase&>(world), pt);
}

namespace {
    /// Eine Regel mit host, aufgelöst
    struct GuestRule
    {
        const MapResourceDesc* desc;
        unsigned guest;
        /// Baumarten und Kartenobjekte, die Wirte sind
        std::vector<unsigned> trees, objects;
        /// Nummern der Zonen, in denen der Gast vorkommt (zones). Leer: in allen
        std::vector<int> zones;

        /// Kommt der Gast an diesem Knoten vor? Auf Karten ohne Zonen (nicht erzeugt) überall
        bool IsInZone(const ClimateMap& climate, const MapPoint pt) const
        {
            if(zones.empty() || !climate.HasClimate())
                return true;
            const int zone = climate.GetZone(pt);
            return zone < 0 || helpers::contains(zones, zone);
        }
    };

    /// Die Regeln mit host aus world/mapgen.lua. log: unbekannte Gäste und Wirte melden
    std::vector<GuestRule> getGuestRules(const GameWorldBase& world, const bool log)
    {
        std::vector<GuestRule> result;
        const Content& content = world.GetTechTree().GetContent();
        for(const MapResourceDesc& rule : world.GetDescription().mapGen.resources)
        {
            if(rule.hosts.empty())
                continue;
            const auto guest = content.FindMapObject(rule.object);
            if(!guest || !content.GetMapObject(*guest)->guest)
            {
                if(log)
                {
                    LOG.write("Map resource '%1%': '%2%' is no guest (rttr:AddMapObject with guest = true), skipped\n")
                      % rule.name % rule.object;
                }
                continue;
            }
            GuestRule resolved{&rule, *guest, {}, {}, {}};
            // Unbekannte Zonen meldet schon der Loader (GameDataLoader::CheckMapGen)
            for(const std::string& zone : rule.zones)
                resolved.zones.push_back(world.GetDescription().mapGen.getZoneIndex(zone));
            for(const std::string& host : rule.hosts)
            {
                if(const auto tree = content.FindTreeSpecies(host))
                    resolved.trees.push_back(*tree);
                else if(const auto obj = content.FindMapObject(host); obj && !content.GetMapObject(*obj)->guest)
                    resolved.objects.push_back(*obj);
                else if(log)
                {
                    LOG.write("Map resource '%1%': unknown host '%2%' (a tree species or a map object), skipped\n")
                      % rule.name % host;
                }
            }
            if(!resolved.trees.empty() || !resolved.objects.empty())
                result.push_back(std::move(resolved));
        }
        return result;
    }

    void addGuests(GameWorld& world, const MapPoint pt, const std::vector<GuestRule>& rules)
    {
        GuestList* guests = getHostGuests(world, pt);
        if(!guests)
            return;
        const noBase* host = world.GetNO(pt);
        const bool isTree = host->GetGOT() == GO_Type::Tree;
        const unsigned hostIdx =
          isTree ? static_cast<const noTree*>(host)->GetSpecies() : static_cast<const noDeposit*>(host)->GetObjectIdx();
        const ClimateMap& climate = world.GetClimate();
        for(const GuestRule& rule : rules)
        {
            if(!helpers::contains(isTree ? rule.trees : rule.objects, hostIdx) || guests->Has(rule.guest))
                continue;
            if(!rule.IsInZone(climate, pt) || !climate.AllowsNaturally(pt, *rule.desc))
                continue;
            double chance = rule.desc->amount;
            if(climate.HasClimate())
                chance *=
                  rule.desc->factor.get(climate.GetTemperature(pt), climate.GetHumidity(pt), climate.GetHeight(pt));
            // In Hundertstel Prozent
            const auto threshold = static_cast<unsigned>(std::lround(std::min(chance, 100.) * 100.));
            if(threshold == 0)
                continue;
            if(threshold >= 10000u
               || static_cast<unsigned>(RANDOM.Rand(RANDOM_CONTEXT2(host->GetObjId()), 10000)) < threshold)
                guests->Add(rule.guest);
        }
    }
} // namespace

void addGuests(GameWorld& world, const MapPoint pt)
{
    if(!isEnabled(world))
        return;
    const std::vector<GuestRule> rules = getGuestRules(world, false);
    if(!rules.empty())
        addGuests(world, pt, rules);
}

void addGuestsOnMap(GameWorld& world)
{
    if(!isEnabled(world))
        return;
    const std::vector<GuestRule> rules = getGuestRules(world, true);
    if(rules.empty())
        return;
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
        addGuests(world, pt, rules);
}

} // namespace civ

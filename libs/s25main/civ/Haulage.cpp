// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Haulage.h"
#include "EventManager.h"
#include "FindWhConditions.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/WareDistribution.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <limits>

namespace civ {

namespace {
    /// Einstellen und Entlassen in Arbeitsgebäuden alle so viele GFs
    constexpr unsigned HIRE_INTERVAL = 200;
    /// Dauer eines Gangs zu einer 18 Knoten entfernten Quelle und zurück (Nutzer: Stellen für volle Leistung bei der
    /// gemessenen mittleren Entfernung zum Lager nach 1 Stunde)
    constexpr unsigned REFERENCE_TRIP_GFS = 760;
    constexpr unsigned MAX_PORTERS_IN_WORKSHOP = 3;
    /// Bei so vielen Fahnen prüft ein Lagerträger auf dem Rückweg den genauen Umweg
    constexpr unsigned MAX_FREIGHT_CHECKS = 4;
    /// Ein Träger, der weniger als diesen Teil seiner Zeit unterwegs ist, kann entlassen werden
    constexpr unsigned DISMISS_BUSY_PERCENT = 10;

    bool isWarehouse(const noRoadNode& node)
    {
        return nobBaseWarehouse::isStorehouseGOT(node.GetGOT());
    }

    std::optional<unsigned> getWalkingLength(GameWorld& world, const noRoadNode& start, const noRoadNode& goal,
                                             const unsigned max = std::numeric_limits<unsigned>::max())
    {
        if(&start == &goal)
            return 0u;
        std::vector<Direction> route;
        unsigned length;
        if(!world.GetRoadPathFinder().FindWalkingRoute(start, goal, route, max, &length))
            return std::nullopt;
        return length;
    }

    /// Die erste Ware ohne Ziel an der Fahne, die eine der gesuchten ist (in deren Reihenfolge)
    Ware* findOwnerless(const noFlag& flag, const std::vector<GoodType>& wares)
    {
        for(const GoodType good : wares)
        {
            for(const auto& ware : flag.GetWares())
            {
                if(ware->IsLostWare() && ConvertShields(ware->type) == ConvertShields(good))
                    return ware.get();
            }
        }
        return nullptr;
    }

    bool isAllowed(const OrderLimits& limits, const nobBaseWarehouse& warehouse)
    {
        return !limits.isWarehouseAllowed || limits.isWarehouseAllowed(warehouse);
    }

    bool isOwnerlessAtFlag(const Ware& ware)
    {
        return ware.IsLostWare() && ware.IsWaitingAtFlag();
    }

    /// Waren, die jemand mit dieser Tragkraft zusätzlich mitnimmt
    struct Freight
    {
        explicit Freight(const unsigned capacity) : capacity(capacity) {}
        bool HasSpaceFor(const GoodType good) const
        {
            const Content& content = getActiveContent();
            // Ein Tier am Strick führt man allein
            if(content.IsWalking(good))
                return wares.empty();
            return !walks && volume + content.GetVolume(good) <= capacity;
        }
        void Add(Ware& ware)
        {
            wares.push_back(&ware);
            walks = getActiveContent().IsWalking(ware.type);
            volume += getActiveContent().GetVolume(ware.type);
        }
        unsigned GetNeededCapacity() const { return walks ? 0u : volume; }

        std::vector<Ware*> wares;
        unsigned capacity, volume = 0;
        bool walks = false;
    };

    /// Ein Gang in der Einheit von Trips: Zehntausendstel, damit alle Computer mit ganzen Zahlen rechnen
    constexpr unsigned TRIP_UNIT = 10000;

    /// Gänge, die ein Arbeitsgebäude je Arbeitsschritt für seine Eingänge braucht, wenn jede Ladung so voll wie möglich
    /// ist und nur eine Ware enthält. Beispiel: 1 Schritt braucht 2 Grain (Volumen 0,6). Mit Tragkraft 2 passen 3 in
    /// einen Gang, das sind 0,67 Gänge je Schritt
    class Trips
    {
    public:
        /// withSurplus: Eingänge nur für Überschuss zählen mit
        Trips(const Content& content, const BuildingType bld, const BuildingProducts& products, const bool withSurplus)
            : content_(content), inputs_(BLD_WORK_DESC[bld].inputs), products_(products), withSurplus_(withSurplus)
        {
            for(const InputSlot& slot : inputs_)
                numRecipes_ = std::max<unsigned>(numRecipes_, static_cast<unsigned>(slot.recipeAmounts.size()));
        }
        /// Die Gruppe (recipes) mit den meisten Gängen
        uint64_t GetMax(const unsigned capacity) const
        {
            uint64_t result = 0;
            for(unsigned recipe = 0; recipe < numRecipes_; ++recipe)
                result = std::max(result, GetTrips(recipe, capacity));
            return result;
        }
        /// Je ein Arbeitsschritt jeder Gruppe
        uint64_t GetSum(const unsigned capacity) const
        {
            uint64_t result = 0;
            for(unsigned recipe = 0; recipe < numRecipes_; ++recipe)
                result += GetTrips(recipe, capacity);
            return result;
        }

    private:
        uint64_t GetTrips(const unsigned recipe, const unsigned capacity) const
        {
            uint64_t result = 0;
            for(const InputSlot& slot : inputs_)
            {
                if(!slot.IsUsedBy(recipe) || slot.fertilizer || slot.breeding || slot.wares.empty()
                   || (slot.surplusOnly && !withSurplus_) || products_.IsOwnSeed(recipe, slot.wares.front()))
                    continue;
                uint64_t sum = 0;
                for(unsigned w = 0; w < slot.wares.size(); ++w)
                {
                    const GoodType good = slot.wares[w];
                    // Mehr als der Eingang fasst, trägt niemand auf einmal
                    const unsigned pieces = content_.IsWalking(good) ?
                                              1u :
                                              std::clamp<unsigned>(capacity / content_.GetVolume(good), 1u,
                                                                   std::max<unsigned>(1u, slot.storage));
                    sum += static_cast<uint64_t>(slot.GetAmount(w, recipe)) * (TRIP_UNIT / 100u) / pieces;
                }
                result += sum / slot.wares.size();
            }
            return result;
        }

        const Content& content_;
        const std::vector<InputSlot>& inputs_;
        const BuildingProducts& products_;
        bool withSurplus_;
        unsigned numRecipes_ = 1;
    };
} // namespace

bool usesPorters(const GameWorldBase& world)
{
    return isEnabled(world);
}

unsigned getNumPorterPlaces(const GameWorldBase& world, const BuildingType bld)
{
    if(!usesPorters(world))
        return 0;
    const Content& content = getActiveContent();
    if(const std::optional<unsigned> fixed = content.GetNumPorters(bld))
        return *fixed;
    if(BuildingProperties::IsWareHouse(bld))
        return bld == BuildingType::Headquarters ? 12u : 6u;
    if(!BuildingProperties::IsUsual(bld))
        return 0;
    const Trips trips(content, bld, getBuildingProducts(world, bld), false);
    const WorkTimes times = content.GetWorkTimes(bld);
    const uint64_t stepGFs = std::max(1u, times.work + times.wait + times.waitAfter);
    const uint64_t needed = trips.GetMax(content.GetTransport().capacity) * REFERENCE_TRIP_GFS;
    return static_cast<unsigned>(
      std::min<uint64_t>(MAX_PORTERS_IN_WORKSHOP, (needed + stepGFs * TRIP_UNIT - 1u) / (stepGFs * TRIP_UNIT)));
}

std::vector<GoodType> calcUsefulGear(const Content& content, const BuildingType bld, const BuildingProducts& products)
{
    if(!BuildingProperties::IsUsual(bld) || BLD_WORK_DESC[bld].inputs.empty())
        return {};
    const Trips trips(content, bld, products, true);
    const unsigned hands = content.GetTransport().capacity;
    const uint64_t withoutGear = trips.GetSum(hands);
    struct Useful
    {
        GoodType ware;
        /// Gänge mal 100 durch das Tempo
        uint64_t time;
    };
    std::vector<Useful> useful;
    // Das kleinste zuerst
    for(const TransportGear& gear : content.GetTransportGear())
    {
        // Zeit statt Gänge: Mit halbem Tempo zählt jeder Gang doppelt
        uint64_t withGear = std::numeric_limits<uint64_t>::max();
        for(const GearMode& mode : gear.modes)
            withGear = std::min(withGear, trips.GetSum(hands + mode.capacity) * 100u / mode.speed);
        if(withGear * 10u <= withoutGear * 9u)
            useful.push_back({gear.ware, withGear});
    }
    // Das liebste zuerst: das kleinste, es sei denn, ein größeres oder schnelleres spart noch einmal ein Fünftel der
    // Zeit. Dann genauso unter den übrigen. So nimmt ein Gebäude auch ohne Futter für ein Packtier das richtige.
    // Beispiel Mühle: Pferd, sonst Korb. Der Handkarren trägt nur 6 statt 5 Getreide
    std::vector<GoodType> result;
    while(!useful.empty())
    {
        unsigned best = 0;
        for(unsigned i = 1; i < useful.size(); ++i)
        {
            if(useful[i].time * 10u <= useful[best].time * 8u)
                best = i;
        }
        result.push_back(useful[best].ware);
        useful.erase(useful.begin() + best);
    }
    return result;
}

const std::vector<GoodType>& getUsefulGear(const GameWorldBase& world, const BuildingType bld)
{
    static const std::vector<GoodType> none;
    return usesPorters(world) ? world.GetDistributionData().usefulGear[bld] : none;
}

/// Ein Auftrag für Lagerträger
struct Haulage::Job
{
    enum class Kind : uint8_t
    {
        /// Baustelle, Militärgebäude oder die Soldaten eines Lagers beliefern
        Deliver,
        /// Ware ohne Ziel einsammeln
        Collect,
        /// In ein anderes Lager bringen
        Transfer
    };
    Ware* ware;
    Kind kind;
    /// Lager, dessen Träger zuständig sind
    nobBaseWarehouse* responsible;
    /// Einsammeln: An der Fahne liegen viele Waren, oder diese wartet schon sehr lange. Beliefern: für Soldaten in Not
    bool isUrgent;
    /// Ohne sie stirbt bald jemand (Population::IsForDyingHome, IsNeededByDying): vor allem anderen
    bool isForDying;
    /// So lange ist er überfällig (ohne die Zeit, die eine Ware für Käufer liegen bleibt)
    unsigned overdue;
    bool assigned = false;
    /// Kein Transportmittel des zuständigen Lagers reicht für diese Ware
    bool isTooHeavy = false;

    bool operator<(const Job& rhs) const
    {
        if(isForDying != rhs.isForDying)
            return isForDying;
        if(kind != rhs.kind)
            return kind < rhs.kind;
        if(isUrgent != rhs.isUrgent)
            return isUrgent;
        if(overdue != rhs.overdue)
            return overdue > rhs.overdue;
        return ware->GetObjId() < rhs.ware->GetObjId();
    }
};

namespace {
    /// Hat ein Lager des Spielers Futter oder Treibstoff dieser Art?
    bool hasFuel(const GamePlayer& player, const Fuel& fuel)
    {
        const std::vector<GoodType>& wares = getActiveContent().GetFuelKinds()[fuel.kind];
        return helpers::contains_if(player.GetBuildingRegister().GetStorehouses(), [&](const nobBaseWarehouse* wh) {
            return helpers::contains_if(wares, [wh](const GoodType good) { return wh->GetNumRealWares(good) > 0; });
        });
    }
} // namespace

bool Haulage::HasFuelFor(const GamePlayer& player, const TransportGear& gear, const unsigned minCapacity)
{
    return helpers::contains_if(gear.modes, [&](const GearMode& mode) {
        return mode.capacity >= minCapacity && std::all_of(mode.fuels.begin(), mode.fuels.end(), [&](const Fuel& fuel) {
                   return hasFuel(player, fuel);
               });
    });
}

bool Haulage::CanGetFuelFor(const GamePlayer& player, const TransportGear& gear)
{
    const WareValues& worths = player.GetWareDistribution().GetWorths();
    return helpers::contains_if(gear.modes, [&](const GearMode& mode) {
        return std::all_of(mode.fuels.begin(), mode.fuels.end(), [&](const Fuel& fuel) {
            return hasFuel(player, fuel)
                   || helpers::contains_if(getActiveContent().GetFuelKinds()[fuel.kind],
                                           [&worths](const GoodType good) { return worths.CanBeMadeNow(good); });
        });
    });
}

unsigned Haulage::GetPowerWithStock(const GamePlayer& player, const TransportGear& gear)
{
    const unsigned hands = getActiveContent().GetTransport().capacity;
    unsigned result = 0;
    for(const GearMode& mode : gear.modes)
    {
        if(std::all_of(mode.fuels.begin(), mode.fuels.end(),
                       [&player](const Fuel& fuel) { return hasFuel(player, fuel); }))
            result = std::max(result, mode.GetPower(hands));
    }
    return result;
}

bool Haulage::HasGearFor(const GamePlayer& player, const GoodType good)
{
    const Content& content = getActiveContent();
    const unsigned hands = content.GetTransport().capacity;
    const unsigned volume = content.GetVolume(good);
    const unsigned needed = volume > hands ? volume - hands : 0u;
    return helpers::contains_if(player.GetBuildingRegister().GetStorehouses(), [&](nobBaseWarehouse* wh) {
        return wh->GetPorterCrew()->CanCarry(good)
               || helpers::contains_if(content.GetTransportGear(), [&](const TransportGear& gear) {
                      return wh->GetNumRealWares(gear.ware) > 0 && HasFuelFor(player, gear, needed);
                  });
    });
}

GoodType Haulage::GetMissingGearFor(const GamePlayer& player, const GoodType good) const
{
    const Content& content = getActiveContent();
    const unsigned hands = content.GetTransport().capacity;
    if(content.GetVolume(good) <= hands || content.IsWalking(good) || HasGearFor(player, good))
        return GoodType::Nothing;
    const auto& gears = content.GetTransportGear();
    const auto it = helpers::find_if(
      gears, [&](const TransportGear& gear) { return hands + gear.GetCapacity() >= content.GetVolume(good); });
    return it == gears.end() ? GoodType::Nothing : it->ware;
}

const Haulage::NearestWarehouse* Haulage::GetNearestWarehouse(GamePlayer& player, const noRoadNode& node)
{
    if(nearestVersion_ != networkVersion_)
    {
        nearest_.clear();
        nearestVersion_ = networkVersion_;
        std::vector<const noRoadNode*> starts;
        for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
        {
            starts.push_back(wh);
            nearest_[wh] = {wh, 0};
        }
        player.GetGameWorld().GetRoadPathFinder().Explore(starts, getActiveContent().GetTransport().porterDistance,
                                                          [this](const noRoadNode& cur, const unsigned length) {
                                                              if(cur.prev)
                                                                  nearest_[&cur] = {nearest_[cur.prev].warehouse,
                                                                                    length};
                                                              return false;
                                                          });
    }
    const auto it = nearest_.find(&node);
    return it == nearest_.end() ? nullptr : &it->second;
}

std::optional<unsigned> Haulage::GetWarehouseDistance(GamePlayer& player, const noRoadNode& node)
{
    const NearestWarehouse* nearest = GetNearestWarehouse(player, node);
    return nearest && nearest->warehouse ? std::make_optional(nearest->distance) : std::nullopt;
}

const nobBaseWarehouse* Haulage::GetWarehouseNear(GamePlayer& player, const noRoadNode& node)
{
    const NearestWarehouse* nearest = GetNearestWarehouse(player, node);
    return nearest ? nearest->warehouse : nullptr;
}

nobBaseWarehouse* Haulage::FindWarehouseForWare(GamePlayer& player, const noRoadNode& from, const GoodType good)
{
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    const auto nearest = [&](const auto& condition) { return player.FindWarehouse(from, condition, true, false); };
    const FW::CollectsWare collects(good);
    if(helpers::contains_if(warehouses, [&](const nobBaseWarehouse* wh) { return collects(*wh); }))
    {
        if(nobBaseWarehouse* wh = nearest(collects))
            return wh;
    }
    const FW::AcceptsWareButNoSend accepts(good);
    if(const NearestWarehouse* entry = GetNearestWarehouse(player, from))
    {
        if(entry->warehouse && accepts(*entry->warehouse))
            return entry->warehouse;
    }
    if(nobBaseWarehouse* wh = nearest(accepts))
        return wh;
    return nearest(FW::AcceptsWare(good));
}

nobBaseWarehouse* Haulage::FindCollector(GamePlayer& player, const noRoadNode& flag, const GoodType good)
{
    // Weiter als ein Gang erlaubt: niemand holt sie, bis dort ein Lager steht oder ein Käufer kommt
    if(!GetNearestWarehouse(player, flag))
        return nullptr;
    const bool isTaken = helpers::contains_if(
      player.GetBuildingRegister().GetStorehouses(),
      [accepts = FW::AcceptsWareButNoSend(good)](const nobBaseWarehouse* wh) { return accepts(*wh); });
    if(!isTaken)
        return nullptr;
    nobBaseWarehouse* wh = FindWarehouseForWare(player, flag, good);
    if(!wh || !FW::AcceptsWareButNoSend(good)(*wh))
        return nullptr;
    const NearestWarehouse* entry = GetNearestWarehouse(player, flag);
    if(entry->warehouse != wh
       && !getWalkingLength(player.GetGameWorld(), flag, *wh, getActiveContent().GetTransport().porterDistance))
        return nullptr;
    return wh;
}

noRoadNode* Haulage::FindNextStop(GamePlayer& player, noRoadNode& from, const Ware& ware) const
{
    return ware.GetGoal() ? FindNextStop(player, from, *ware.GetGoal()) : nullptr;
}

noRoadNode* Haulage::FindNextStop(GamePlayer& player, noRoadNode& from, noBaseBuilding& goal) const
{
    if(&goal == &from || !isWarehouse(goal))
        return &goal;
    GameWorld& world = player.GetGameWorld();
    const unsigned maxDistance = getActiveContent().GetTransport().porterDistance;
    // Zu Fuß erreichbar?
    noRoadNode* target = &goal;
    std::optional<unsigned> length = getWalkingLength(world, from, goal);
    if(!length)
    {
        // Nur mit dem Schiff: der Hafen, von dem aus der ganze Weg am kürzesten ist
        unsigned bestCost = std::numeric_limits<unsigned>::max();
        for(nobHarborBuilding* harbor : player.GetBuildingRegister().GetHarbors())
        {
            unsigned shipCost;
            if(harbor == &goal
               || world.FindPathForWareOnRoads(*harbor, goal, &shipCost, nullptr) != RoadPathDirection::Ship)
                continue;
            const auto way = getWalkingLength(world, from, *harbor);
            if(way && *way + shipCost < bestCost)
            {
                bestCost = *way + shipCost;
                target = harbor;
                length = way;
            }
        }
        if(!length)
            return nullptr;
    }
    if(*length <= maxDistance)
        return target;
    // Zu weit für einen Gang: das Lager in Reichweite, das dem Ziel am nächsten ist
    noRoadNode* best = nullptr;
    unsigned bestRest = *length;
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        if(wh == &from || wh == target || !getWalkingLength(world, from, *wh, maxDistance))
            continue;
        const auto rest = getWalkingLength(world, *wh, *target, bestRest);
        if(rest && *rest < bestRest)
        {
            bestRest = *rest;
            best = wh;
        }
    }
    return best;
}

void Haulage::CancelOrder(GamePlayer& player, Ware& ware)
{
    if(ware.IsWaitingInWarehouse())
    {
        auto* wh = static_cast<nobBaseWarehouse*>(ware.GetLocation());
        ware.NotifyGoalAboutLostWare();
        player.RemoveWare(ware);
        Ware* cancelled = &ware;
        wh->CancelWare(cancelled);
    } else
        ware.NotifyGoalAboutLostWare();
}

bool Haulage::IsSuppliedByPorters(GamePlayer& player, const noBaseBuilding& building)
{
    if(!building.IsConnected())
        return false;
    // Von der Tür zur Fahne ist es 1 Knoten mehr
    const auto distance = GetWarehouseDistance(player, *building.GetFlag());
    return distance && *distance + 1u > getActiveContent().GetTransport().maxDistance;
}

Ware* Haulage::Order(GamePlayer& player, const std::vector<GoodType>& candidates, noBaseBuilding& goal,
                     const OrderLimits& limits)
{
    if(!goal.IsConnected())
        return nullptr;
    auto* building = dynamic_cast<nobUsual*>(&goal);
    std::vector<GoodType> wares = candidates;
    helpers::erase(wares, GoodType::Nothing);
    if(building)
    {
        const PorterCrew& crew = *building->GetPorterCrew();
        if(helpers::contains_if(wares, [&crew](const GoodType good) { return crew.CanCarry(good); }))
        {
            // Nur, wofür gerade jemand losgehen kann, der es tragen kann
            helpers::erase_if(wares, [building](const GoodType good) { return !building->HasOwnHandsForOrder(good); });
        } else
        {
            // Zu schwer für jeden im Gebäude: Ein Lagerträger bringt die Ware wie zu einer Baustelle. Hat kein Lager
            // ein passendes Transportmittel, bliebe sie nur für das Gebäude reserviert liegen
            helpers::erase_if(wares, [&player](const GoodType good) { return !HasGearFor(player, good); });
            building = nullptr;
        }
    }
    if(building && IsSuppliedByPorters(player, goal))
    {
        // Was die eigenen Leute in der Nähe finden, holen sie. Alles andere bringt ein Lagerträger
        if(Ware* ware = OrderBy(player, wares, goal, building, limits))
            return ware;
        wares = candidates;
        helpers::erase_if(
          wares, [&player](const GoodType good) { return good == GoodType::Nothing || !HasGearFor(player, good); });
        building = nullptr;
    }
    return OrderBy(player, wares, goal, building, limits);
}

Ware* Haulage::OrderBy(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                       nobUsual* const building, const OrderLimits& limits)
{
    if(wares.empty())
        return nullptr;
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();

    // Was gibt es überhaupt?
    std::vector<GoodType> inWarehouses, atFlags;
    for(const GoodType good : wares)
    {
        const bool isInStock =
          helpers::contains_if(player.GetBuildingRegister().GetStorehouses(), [&](const nobBaseWarehouse* wh) {
              return wh != &goal && wh->GetNumRealWares(good) > 0 && isAllowed(limits, *wh);
          });
        if(isInStock && player.MayTakeFromWarehouses(good, goal))
            inWarehouses.push_back(good);
        if(helpers::contains_if(player.GetWares(), [good](const Ware* ware) {
               return isOwnerlessAtFlag(*ware) && ConvertShields(ware->type) == ConvertShields(good);
           }))
            atFlags.push_back(good);
    }
    if(inWarehouses.empty() && atFlags.empty())
        return nullptr;

    // Wer noch nicht losgegangen ist, nimmt eine weitere Ware nur mit, wenn sie fast auf seinem Weg liegt
    const auto isOnTheWay = [&](const noRoadNode& node, const GoodType good) {
        const noRoadNode* const firstStop = building ? building->GetStopOfStartingTrip(good) : nullptr;
        if(!firstStop || firstStop == &node)
            return true;
        return world.CalcDistance(firstStop->GetPos(), node.GetPos()) <= rules.detour / 2u
               && getWalkingLength(world, *firstStop, node, rules.detour / 2u).has_value();
    };
    // Eine Ware an einer Fahne bringt ein Lagerträger zu Baustellen und Militärgebäuden: Ein Lager muss in Reichweite
    // sein
    GetNearestWarehouse(player, goal);
    nobBaseWarehouse* warehouse = nullptr;
    Ware* ware = nullptr;
    GoodType found = GoodType::Nothing;
    const unsigned maxDistance = building ? rules.maxDistance : rules.porterDistance;
    world.GetRoadPathFinder().Explore({&goal}, maxDistance, [&](const noRoadNode& node, unsigned) {
        if(&node == &goal)
            return false;
        if(isWarehouse(node))
        {
            const auto& wh = static_cast<const nobBaseWarehouse&>(node);
            if(!isAllowed(limits, wh))
                return false;
            const auto it = std::find_if(inWarehouses.begin(), inWarehouses.end(),
                                         [&wh](const GoodType good) { return wh.GetNumRealWares(good) > 0; });
            if(it == inWarehouses.end())
                return false;
            found = *it;
            warehouse = const_cast<nobBaseWarehouse*>(&wh);
            return true;
        }
        if(node.GetGOT() != GO_Type::Flag || atFlags.empty() || (!building && nearest_.count(&node) == 0)
           || (limits.isFlagAllowed && !limits.isFlagAllowed(static_cast<const noFlag&>(node))))
            return false;
        ware = findOwnerless(static_cast<const noFlag&>(node), atFlags);
        return ware != nullptr;
    });
    if(!warehouse && !ware)
    {
        if(limits.restocks && (!building || !IsSuppliedByPorters(player, goal)))
            Restock(player, inWarehouses, goal, limits);
        return nullptr;
    }
    const noRoadNode& source = warehouse ? static_cast<const noRoadNode&>(*warehouse) : *ware->GetLocation();
    const GoodType taken = warehouse ? found : ware->type;
    if(!isOnTheWay(source, taken))
        return nullptr;
    // Wer geht, steht fest, bevor die Ware als bestellt zählt: Danach fehlt dem Gebäude nichts mehr
    nofPorter* const hauler = building ? &building->ChooseHauler(source, taken) : nullptr;
    if(warehouse)
        ware = warehouse->OrderWare(found, goal);
    else
        ware->SetGoal(&goal);
    RTTR_Assert(ware);
    if(hauler)
        hauler->Assign(*ware);
    return ware;
}

std::vector<Haulage::NearestSource> Haulage::FindSources(GamePlayer& player, const std::vector<GoodType>& wares,
                                                         const noBaseBuilding& goal)
{
    std::vector<GoodType> inWarehouses, atFlags;
    for(const GoodType good : wares)
    {
        if(helpers::contains_if(
             player.GetBuildingRegister().GetStorehouses(),
             [&](const nobBaseWarehouse* wh) { return wh != &goal && wh->GetNumRealWares(good) > 0; })
           && player.MayTakeFromWarehouses(good, goal))
            inWarehouses.push_back(good);
        if(helpers::contains_if(player.GetWares(), [good](const Ware* ware) {
               return isOwnerlessAtFlag(*ware) && ConvertShields(ware->type) == ConvertShields(good);
           }))
            atFlags.push_back(good);
    }
    std::vector<NearestSource> result;
    if((inWarehouses.empty() && atFlags.empty()) || !goal.IsConnected())
        return result;
    const auto add = [&](const GoodType good, const noRoadNode& node, const unsigned distance, const unsigned pieces) {
        result.push_back({good, &node, distance, pieces});
        helpers::erase(inWarehouses, good);
        helpers::erase(atFlags, good);
    };
    player.GetGameWorld().GetRoadPathFinder().Explore(
      {&goal}, getActiveContent().GetTransport().maxDistance, [&](const noRoadNode& node, const unsigned distance) {
          if(&node == &goal)
              return false;
          if(isWarehouse(node))
          {
              const auto& wh = static_cast<const nobBaseWarehouse&>(node);
              for(const GoodType good : std::vector<GoodType>(inWarehouses))
              {
                  if(const unsigned pieces = wh.GetNumRealWares(good); pieces > 0)
                      add(good, node, distance, pieces);
              }
          } else if(node.GetGOT() == GO_Type::Flag)
          {
              for(const GoodType good : std::vector<GoodType>(atFlags))
              {
                  const auto& flagWares = static_cast<const noFlag&>(node).GetWares();
                  const auto pieces = std::count_if(flagWares.begin(), flagWares.end(), [good](const auto& ware) {
                      return isOwnerlessAtFlag(*ware) && ConvertShields(ware->type) == ConvertShields(good);
                  });
                  if(pieces > 0)
                      add(good, node, distance, static_cast<unsigned>(pieces));
              }
          }
          return inWarehouses.empty() && atFlags.empty();
      });
    return result;
}

void Haulage::Restock(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                      const OrderLimits& limits)
{
    const NearestWarehouse* nearest = GetNearestWarehouse(player, *goal.GetFlag());
    if(!nearest || !nearest->warehouse || nearest->warehouse == &goal)
        return;
    // Nur so viele Stück, wie ihm fehlen (T121, F-294, Nutzer 2027-01-01). Was ohne Besteller in dasselbe Lager kommt,
    // zählt mit. Beispiel: Einem Hunter fehlt 1 Speer, der nächste liegt 250 Knoten weit weg: 1 Speer macht sich auf
    // den Weg. Bis dahin waren es bis zu 6 jeder Speerart, zusammen über 40. Sie warteten alle auf einen Träger, und so
    // lange konnte sie niemand nehmen
    const noBaseBuilding::MissingWares missing = goal.GetMissingWares(wares);
    unsigned coming = 0;
    for(const MapPoint customer : {goal.GetPos(), MapPoint::Invalid()})
    {
        for(const GoodType good : nearest->warehouse->GetWaresOnTheWayFor(customer))
            coming += helpers::contains(missing.wares, good) ? 1u : 0u;
    }
    if(coming < missing.num)
        RestockWarehouse(player, wares, *nearest->warehouse, goal, limits);
}

std::optional<GoodType> Haulage::SupplyHome(GamePlayer& player, const std::vector<GoodType>& wares,
                                            noBaseBuilding& home, const OrderLimits& limits)
{
    nobBaseWarehouse* const store = GetStoreOfHome(player, home);
    return store ? RestockWarehouse(player, wares, *store, home, limits) : std::nullopt;
}

std::vector<GoodType> Haulage::GetWaresForHome(GamePlayer& player, const noBaseBuilding& home)
{
    const nobBaseWarehouse* const store = GetStoreOfHome(player, home);
    if(!store)
        return {};
    std::vector<GoodType> result = store->GetWaresOnTheWayFor(home.GetPos());
    const std::vector<GoodType> forAnybody = store->GetWaresOnTheWayFor(MapPoint::Invalid());
    result.insert(result.end(), forAnybody.begin(), forAnybody.end());
    return result;
}

nobBaseWarehouse* Haulage::GetStoreOfHome(GamePlayer& player, const noBaseBuilding& home)
{
    // Wer im Hauptquartier wohnt, versorgt sich dort
    if(isWarehouse(home))
        return const_cast<nobBaseWarehouse*>(static_cast<const nobBaseWarehouse*>(&home));
    const NearestWarehouse* nearest = GetNearestWarehouse(player, *home.GetFlag());
    return nearest ? nearest->warehouse : nullptr;
}

std::optional<GoodType> Haulage::RestockWarehouse(GamePlayer& player, const std::vector<GoodType>& wares,
                                                  nobBaseWarehouse& wh, const noBaseBuilding& customer,
                                                  const OrderLimits& limits)
{
    for(const GoodType good : wares)
    {
        if(!FW::AcceptsWareButNoSend(good)(wh) || wh.GetNumRealWares(good) > 0)
            continue;
        const WarehouseFilter hasGood = [&](const nobBaseWarehouse& other) {
            return &other != &wh && other.GetNumRealWares(good) > 0 && isAllowed(limits, other);
        };
        nobBaseWarehouse* source = player.FindWarehouse(wh, hasGood, false, true);
        if(source && FindNextStop(player, *source, wh))
        {
            if(Ware* const ware = source->OrderWare(good, wh))
                ware->SetOrderedFor(customer.GetPos());
            return good;
        }
    }
    return std::nullopt;
}

std::vector<Haulage::Job> Haulage::FindJobs(GamePlayer& player)
{
    const TransportRules& rules = getActiveContent().GetTransport();
    std::vector<Job> jobs;
    for(Ware* ware : player.GetWares())
    {
        if(ware->GetHauler() || (!ware->IsWaitingAtFlag() && !ware->IsWaitingInWarehouse()))
            continue;
        const unsigned waited = ware->GetWaitingGFs();
        noBaseBuilding* goal = ware->GetGoal();
        if(!goal)
        {
            if(!ware->IsWaitingAtFlag() || ware->IsForHome() || waited < rules.collectDelay)
                continue;
            const auto& flag = static_cast<const noFlag&>(*ware->GetLocation());
            if(nobBaseWarehouse* wh = FindCollector(player, flag, ware->type))
            {
                // Wer sehr lange wartet, kommt so früh dran wie die Waren an vollen Fahnen, sonst blieben einzelne
                // Waren an abgelegenen Fahnen für immer liegen
                const unsigned overdue = waited - rules.collectDelay;
                const bool isUrgent = flag.GetNumWares() >= rules.fullFlag || overdue >= 2u * rules.assistDelay;
                // Nahrung, Wasser und Wärme für Leute in Not zuerst. Sind die Träger im Rückstand, lag sie sonst
                // minutenlang an der Fahne, und wer nicht so weit geht, verdurstete
                const bool isForDying = player.GetPopulation().IsNeededByDying(*wh, ware->type);
                jobs.push_back({ware, Job::Kind::Collect, wh, isUrgent, isForDying, overdue});
            }
            continue;
        }
        nobBaseWarehouse* responsible;
        if(ware->IsWaitingInWarehouse())
            responsible = static_cast<nobBaseWarehouse*>(ware->GetLocation());
        else
        {
            const NearestWarehouse* nearest = GetNearestWarehouse(player, *ware->GetLocation());
            responsible = nearest ? nearest->warehouse : nullptr;
        }
        if(!responsible)
        {
            // Kein Lager mehr in Reichweite der Fahne: Das Ziel bestellt neu
            CancelOrder(player, *ware);
        } else
        {
            // Was die Soldaten eines Lagers bestellt haben, ist eine Lieferung wie zu einem Militärgebäude, kein
            // Umlagern. Bis 2026-12-31 kam es zuletzt: Sind die Lagerträger im Rückstand, wartete Water dort über 10
            // Minuten. Soldaten in Not zuerst
            const Population& population = player.GetPopulation();
            const bool isTransfer =
              isWarehouse(*goal)
              && !population.IsWareForGarrison(static_cast<const nobBaseWarehouse&>(*goal), ware->type);
            jobs.push_back({ware, isTransfer ? Job::Kind::Transfer : Job::Kind::Deliver, responsible,
                            population.IsForSoldiersInNeed(*goal, ware->type), population.IsForDyingHome(*ware),
                            waited});
        }
    }
    std::sort(jobs.begin(), jobs.end());
    return jobs;
}

void Haulage::Give(nofPorter& porter, Job& job)
{
    if(!job.ware->GetGoal())
        job.ware->SetGoal(job.responsible);
    porter.Assign(*job.ware);
    job.assigned = true;
}

void Haulage::FillUp(GamePlayer& player, nofPorter& porter, const Job& first, std::vector<Job>& jobs) const
{
    GameWorld& world = player.GetGameWorld();
    const unsigned maxLength = getActiveContent().GetTransport().detour / 2u;
    const auto isNear = [&](const noRoadNode& lhs, const noRoadNode& rhs) {
        return &lhs == &rhs
               || (world.CalcDistance(lhs.GetPos(), rhs.GetPos()) <= maxLength
                   && getWalkingLength(world, lhs, rhs, maxLength).has_value());
    };
    std::vector<GoodType> gears;
    for(const TransportGear& gear : getActiveContent().GetTransportGear())
        gears.push_back(gear.ware);
    const bool isCollecting = first.kind == Job::Kind::Collect;
    const noRoadNode& firstFrom = *first.ware->GetLocation();
    // Genau derselbe Weg
    for(Job& job : jobs)
    {
        if(job.assigned || (job.kind == Job::Kind::Collect) != isCollecting || job.ware->GetLocation() != &firstFrom
           || (isCollecting ? job.responsible != first.responsible : job.ware->GetGoal() != first.ware->GetGoal()))
            continue;
        if(porter.CanTake(job.ware->type))
            Give(porter, job);
        else if(porter.LacksGearFor(job.ware->type, gears))
            porter.GetWorkplace()->GetPorterCrew()->GearWasMissing(world.GetEvMgr().GetCurrentGF());
    }
    // Dann ein Umweg von höchstens zweimal der Entfernung zwischen den Orten
    for(Job& job : jobs)
    {
        if(job.assigned || (job.kind == Job::Kind::Collect) != isCollecting || !porter.CanTake(job.ware->type)
           || (isCollecting ?
                 job.responsible != first.responsible || !isNear(*job.ware->GetLocation(), firstFrom) :
                 job.ware->GetLocation() != &firstFrom || !isNear(*job.ware->GetGoal(), *first.ware->GetGoal())))
            continue;
        Give(porter, job);
    }
}

void Haulage::AssignJobs(GamePlayer& player, std::vector<Job>& jobs)
{
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();
    const unsigned gf = world.GetEvMgr().GetCurrentGF();
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    // Lager, deren Träger alle beschäftigt sind, in der Reihenfolge ihres längsten Auftrags
    std::vector<std::pair<nobBaseWarehouse*, unsigned>> busy;
    tooHeavy_.clear();
    for(Job& job : jobs)
    {
        if(job.assigned)
            continue;
        const GoodType good = job.ware->type;
        PorterCrew& crew = *job.responsible->GetPorterCrew();
        nofPorter* porter = crew.FindFreeFor(good);
        if(!porter && job.overdue >= rules.assistDelay)
        {
            // Träger eines anderen Lagers helfen aus, der nächste zuerst
            unsigned bestLength = rules.porterDistance + 1u;
            for(nobBaseWarehouse* wh : warehouses)
            {
                nofPorter* free = wh == job.responsible ? nullptr : wh->GetPorterCrew()->FindFreeFor(good);
                if(!free || world.CalcDistance(wh->GetPos(), job.ware->GetLocation()->GetPos()) >= bestLength)
                    continue;
                const auto length = getWalkingLength(world, *wh, *job.ware->GetLocation(), bestLength - 1u);
                if(length && *length < bestLength)
                {
                    bestLength = *length;
                    porter = free;
                }
            }
        }
        if(porter)
        {
            // Eine schwere Ware wartet auf ein Transportmittel, nicht auf einen Träger
            if(getActiveContent().GetVolume(good) <= rules.capacity)
                crew.AddWait(job.overdue, gf);
            Give(*porter, job);
            FillUp(player, *porter, job, jobs);
        } else if(!crew.CanCarry(good))
        {
            // Ein weiterer Träger hilft nicht, das Lager braucht ein größeres Transportmittel (SupplyGear)
            job.isTooHeavy = true;
            const auto it =
              helpers::find_if(tooHeavy_, [&job](const auto& entry) { return entry.first == job.responsible; });
            if(it == tooHeavy_.end())
                tooHeavy_.emplace_back(job.responsible, good);
            else if(getActiveContent().GetVolume(good) > getActiveContent().GetVolume(it->second))
                it->second = good;
        } else if(!helpers::contains_if(busy, [&job](const auto& entry) { return entry.first == job.responsible; }))
            busy.emplace_back(job.responsible, job.overdue);
    }
    waiting_.clear();
    for(const Job& job : jobs)
    {
        if(job.assigned || job.isTooHeavy)
            continue;
        WaitingJobs& waiting = waiting_[job.responsible];
        ++waiting.num;
        waiting.longest = std::max(waiting.longest, job.overdue);
    }
    // Wer noch gar keinen Träger hat, stellt sofort einen ein. Ebenso, wessen Auftrag schon urgentDelay wartet (F-289,
    // Nutzer 2026-12-31). Ist niemand frei, bekommt er den nächsten freien Siedler (GamePlayer::FillBestJobs)
    for(nobBaseWarehouse* wh : warehouses)
        wh->GetPorterCrew()->SetNeedsFirst(false);
    for(const auto& entry : busy)
    {
        PorterCrew& crew = *entry.first->GetPorterCrew();
        const bool isUrgent = entry.second >= rules.urgentDelay && gf - crew.GetLastHireGF() >= HIRE_INTERVAL;
        crew.SetNeedsFirst((crew.GetNumHired() == 0 || isUrgent)
                           && crew.GetNumHired() < getNumPorterPlaces(world, entry.first->GetBuildingType()));
    }
    HireFirstPorters(player);
    // Sonst, wenn ein Auftrag lange wartet. Mit Bevölkerung zuletzt: Zuerst bekommt jede andere offene Stelle einen
    // Siedler (T100, F-286)
    bool areOthersServed = !usesPopulation(world);
    for(const auto& [wh, overdue] : busy)
    {
        PorterCrew& crew = *wh->GetPorterCrew();
        if(crew.GetNumHired() == 0 || crew.GetNumHired() >= getNumPorterPlaces(world, wh->GetBuildingType())
           || overdue < rules.hireDelay || gf - crew.GetLastHireGF() < HIRE_INTERVAL)
            continue;
        if(!areOthersServed)
        {
            player.FindWarehouseForAllJobs();
            areOthersServed = true;
        }
        if(Hire(player, *wh))
            crew.SetLastHireGF(gf);
    }
}

void Haulage::SupplyGear(GamePlayer& player, const unsigned gf, const bool fromOthers)
{
    const Content& content = getActiveContent();
    const std::vector<TransportGear>& gears = content.GetTransportGear();
    const unsigned hands = content.GetTransport().capacity;
    // Was einsatzbereit ist, das beste zuerst, von gleich guten das mit der größeren Tragkraft. Ein Esel ohne Futter
    // nützt nichts, ein Ochse ohne Wagen auch nicht
    std::vector<const TransportGear*> usable;
    std::vector<std::pair<unsigned, unsigned>> ranks;
    for(const TransportGear& gear : gears)
    {
        const std::pair<unsigned, unsigned> rank(GetPowerWithStock(player, gear), gear.GetCapacity());
        if(rank.first == 0)
            continue;
        const auto pos = std::find_if(ranks.begin(), ranks.end(), [&rank](const auto& other) { return rank >= other; });
        usable.insert(usable.begin() + (pos - ranks.begin()), &gear);
        ranks.insert(pos, rank);
    }
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        PorterCrew& crew = *wh->GetPorterCrew();
        const auto itHeavy = helpers::find_if(tooHeavy_, [wh](const auto& entry) { return entry.first == wh; });
        if(itHeavy != tooHeavy_.end())
        {
            // Für eine schwere Ware auch dann, wenn schon jeder Träger ein kleineres hat: das kleinste, das reicht
            const auto isEnough = [&](const TransportGear& gear) {
                const unsigned volume = content.GetVolume(itHeavy->second);
                return HasFuelFor(player, gear, volume > hands ? volume - hands : 0u);
            };
            const auto it = helpers::find_if(
              gears, [&](const TransportGear& gear) { return isEnough(gear) && wh->GetNumRealWares(gear.ware) > 0; });
            if(it != gears.end())
                wh->UseGear(it->ware);
            else if(fromOthers && !helpers::contains_if(gears, [&](const TransportGear& gear) {
                        return isEnough(gear) && wh->CountWaresOnTheWay(gear.ware) > 0;
                    }))
            {
                std::vector<GoodType> wares;
                for(const TransportGear& gear : gears)
                {
                    if(isEnough(gear))
                        wares.push_back(gear.ware);
                }
                TransferTo(player, wares, *wh);
            }
        }
        // Was sonst fehlt: das, mit dem jemand am meisten schafft, zuerst
        unsigned missing = crew.GetNumMissingGear(crew.GetNumHired(), gf);
        std::vector<GoodType> wares;
        for(const TransportGear* gear : usable)
        {
            for(; missing > 0 && wh->GetNumRealWares(gear->ware) > 0; --missing)
                wh->UseGear(gear->ware);
            missing -= std::min(missing, wh->CountWaresOnTheWay(gear->ware));
            wares.push_back(gear->ware);
        }
        for(; fromOthers && missing > 0; --missing)
        {
            if(!TransferTo(player, wares, *wh))
                break;
        }
    }
}

void Haulage::SupplyFuel(GamePlayer& player, const bool fromOthers)
{
    const Content& content = getActiveContent();
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        PorterCrew& crew = *wh->GetPorterCrew();
        for(unsigned kind = 0; kind < content.GetFuelKinds().size(); ++kind)
        {
            // Jedes Transportmittel im Lager soll losgehen können
            uint64_t needed = 0;
            for(const GearItem& item : crew.GetGear())
            {
                for(const TransportGear::FuelUse& use : content.GetTransportGear(item.ware)->GetFuels())
                {
                    if(use.fuel.kind == kind)
                        needed += use.fuel.GetParts(content.GetLongestTrip(true));
                }
            }
            const std::vector<GoodType>& wares = content.GetFuelKinds()[kind];
            while(crew.GetFuel().GetParts(kind) < needed)
            {
                // Von dem, wovon am meisten da ist
                const auto best =
                  std::max_element(wares.begin(), wares.end(), [wh](const GoodType lhs, const GoodType rhs) {
                      return wh->GetNumRealWares(lhs) < wh->GetNumRealWares(rhs);
                  });
                if(wh->GetNumRealWares(*best) == 0)
                    break;
                wh->UseFuel(*best, kind);
            }
            if(fromOthers && crew.GetFuel().GetParts(kind) < needed
               && !helpers::contains_if(wares, [wh](const GoodType good) { return wh->CountWaresOnTheWay(good) > 0; }))
                TransferTo(player, wares, *wh);
        }
    }
}

bool Haulage::TransferTo(GamePlayer& player, const std::vector<GoodType>& wares, nobBaseWarehouse& wh) const
{
    for(const GoodType good : wares)
    {
        if(!FW::AcceptsWareButNoSend(good)(wh))
            continue;
        const WarehouseFilter hasGood = [&](const nobBaseWarehouse& other) {
            return &other != &wh && other.GetNumRealWares(good) > 0;
        };
        nobBaseWarehouse* source = player.FindWarehouse(wh, hasGood, false, true);
        if(source && FindNextStop(player, *source, wh))
        {
            source->OrderWare(good, wh);
            return true;
        }
    }
    return false;
}

void Haulage::SupplyRecruits(GamePlayer& player) const
{
    const Population& population = player.GetPopulation();
    if(player.GetWareDistribution().GetSoldierOrders() == 0 || !usesPopulation(player.GetGameWorld())
       || population.GetNumSoldiers() >= population.GetNumSoldierPlaces())
        return;
    const std::vector<std::vector<GoodType>>& recruitWares = getActiveContent().GetRecruitmentWares();
    const auto isThere = [](const nobBaseWarehouse& wh, const std::vector<GoodType>& wares) {
        return helpers::contains_if(wares, [&wh](const GoodType good) { return wh.GetNumRealWares(good) > 0; });
    };
    const auto isComing = [](const nobBaseWarehouse& wh, const std::vector<GoodType>& wares) {
        return helpers::contains_if(wares, [&wh](const GoodType good) { return wh.CountWaresOnTheWay(good) > 0; });
    };
    nobBaseWarehouse* best = nullptr;
    unsigned most = 0;
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        if(!wh->StoresPeople())
            continue;
        const auto num = static_cast<unsigned>(
          std::count_if(recruitWares.begin(), recruitWares.end(), [&](const std::vector<GoodType>& wares) {
              return isThere(*wh, wares) || isComing(*wh, wares);
          }));
        if(!best || num > most)
        {
            best = wh;
            most = num;
        }
    }
    if(!best)
        return;
    for(const std::vector<GoodType>& wares : recruitWares)
    {
        if(!isThere(*best, wares) && !isComing(*best, wares))
            TransferTo(player, wares, *best);
    }
}

Haulage::WaitingJobs Haulage::GetWaitingJobs(const nobBaseWarehouse& warehouse) const
{
    const auto it = waiting_.find(&warehouse);
    return it == waiting_.end() ? WaitingJobs() : it->second;
}

bool Haulage::Hire(GamePlayer& player, noBaseBuilding& employer)
{
    // Bevölkerung: Der Träger kommt aus seiner Behausung. Wer im Hauptquartier wohnt, ist dort sofort da
    if(usesPopulation(player.GetGameWorld()))
    {
        auto* store = dynamic_cast<nobBaseWarehouse*>(&employer);
        if(store && player.GetPopulation().GetDwelling(employer) && store->GetNumRealFigures(::Job::Helper) > 0)
        {
            store->HireOwnPorter();
            return true;
        }
        return player.GetPopulation().SendWorker(::Job::Porter, employer);
    }
    nobBaseWarehouse* wh = player.FindWarehouse(employer, FW::HasFigure(::Job::Helper, false), false, false);
    if(!wh)
        return false;
    if(wh == &employer)
        wh->HireOwnPorter();
    else
        wh->OrderJob(::Job::Porter, employer, true);
    return true;
}

void Haulage::HireFirstPorters(GamePlayer& player)
{
    for(nobBaseWarehouse* wh : player.GetBuildingRegister().GetStorehouses())
    {
        PorterCrew& crew = *wh->GetPorterCrew();
        if(!crew.NeedsFirst() || !Hire(player, *wh))
            continue;
        crew.SetNeedsFirst(false);
        crew.SetLastHireGF(player.GetGameWorld().GetEvMgr().GetCurrentGF());
    }
}

bool Haulage::HireFor(GamePlayer& player, nobUsual& building)
{
    if(!Hire(player, building))
        return false;
    building.ResetFetchLoss();
    return true;
}

std::vector<std::pair<nobUsual*, unsigned>> Haulage::GetOpenPorterPlaces(GamePlayer& player)
{
    const GameWorld& world = player.GetGameWorld();
    const unsigned lossLimit = getActiveContent().GetTransport().lossLimit;
    std::vector<std::pair<nobUsual*, unsigned>> candidates;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        const auto& buildings = player.GetBuildingRegister().GetBuildings(bld);
        const unsigned places = buildings.empty() ? 0u : getNumPorterPlaces(world, bld);
        if(places == 0)
            continue;
        for(nobUsual* building : buildings)
        {
            const unsigned loss = building->GetFetchLoss();
            // Ein angehaltenes Gebäude gibt seine Leute bald frei (T100)
            if(loss >= lossLimit && building->GetPorterCrew()->GetNumHired() < places && building->HasWorker()
               && !building->IsProductionStopped())
                candidates.emplace_back(building, loss);
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });
    return candidates;
}

void Haulage::HireForBuildings(GamePlayer& player)
{
    // Mit Bevölkerung stehen sie mit allen anderen offenen Stellen in einer Reihe (T100)
    if(usesPopulation(player.GetGameWorld()))
    {
        player.FindWarehouseForAllJobs();
        return;
    }
    for(const auto& candidate : GetOpenPorterPlaces(player))
        HireFor(player, *candidate.first);
}

void Haulage::DismissIfNeeded(GamePlayer& player)
{
    if(!player.IsAnyJobWanted())
        return;
    const auto& warehouses = player.GetBuildingRegister().GetStorehouses();
    if(helpers::contains_if(warehouses,
                            [](const nobBaseWarehouse* wh) { return wh->GetNumRealFigures(::Job::Helper) > 0; })
       || player.GetPopulation().GetNumIdle(::Job::Helper) > 0)
        return;
    nofPorter* laziest = nullptr;
    unsigned lowest = DISMISS_BUSY_PERCENT;
    const auto check = [&](const PorterCrew& crew) {
        for(nofPorter* porter : crew.GetPorters())
        {
            if(porter->IsFree() && porter->IsMeasured() && porter->GetBusyPercent() < lowest)
            {
                laziest = porter;
                lowest = porter->GetBusyPercent();
            }
        }
    };
    for(nobBaseWarehouse* wh : warehouses)
        check(*wh->GetPorterCrew());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(nobUsual* building : player.GetBuildingRegister().GetBuildings(bld))
            check(*building->GetPorterCrew());
    }
    if(laziest)
        laziest->Dismiss();
}

void Haulage::Run(GamePlayer& player, const unsigned gf)
{
    if(gf < nextRunGF_)
        return;
    nextRunGF_ = gf + INTERVAL;
    std::vector<Job> jobs = FindJobs(player);
    AssignJobs(player, jobs);
    SupplyGear(player, gf, gf >= nextHireGF_);
    if(!getActiveContent().GetFuelKinds().empty())
        SupplyFuel(player, gf >= nextHireGF_);
    if(gf >= nextHireGF_)
    {
        nextHireGF_ = gf + HIRE_INTERVAL;
        SupplyRecruits(player);
        HireForBuildings(player);
        DismissIfNeeded(player);
    }
}

void Haulage::TakeOwnProducts(nofPorter& porter)
{
    auto* building = dynamic_cast<nobUsual*>(porter.GetWorkplace());
    if(!building)
        return;
    // Nur, wenn er geradewegs in ein Lager geht: Dort legt er die Produkte ab, bevor er die Waren aufnimmt
    const noRoadNode* target = porter.GetPlanned().front()->GetLocation();
    if(!isWarehouse(*target) || helpers::contains_if(porter.GetPlanned(), [target](const Ware* ware) {
           return ware->GetLocation() != target;
       }))
        return;
    auto* wh = const_cast<nobBaseWarehouse*>(static_cast<const nobBaseWarehouse*>(target));
    // Reichen die Hände nicht, nimmt er ein freies Transportmittel des Gebäudes mit
    Freight products(porter.GetMaxCapacity());
    for(const auto& ware : building->GetFlag()->GetWares())
    {
        // Was das Gebäude selbst braucht (eigenes Saatgut), bleibt liegen
        if(products.HasSpaceFor(ware->type) && ware->IsLostWare() && FW::AcceptsWareButNoSend(ware->type)(*wh)
           && building->FindInputFor(ware->type) < 0)
            products.Add(*ware);
    }
    for(Ware* ware : products.wares)
        ware->SetGoal(wh);
    porter.PrepareFor(products.GetNeededCapacity());
    porter.PlanBefore(products.wares);
}

void Haulage::TakeReturnFreight(GamePlayer& player, nofPorter& porter, noRoadNode& here)
{
    noBaseBuilding* home = porter.GetWorkplace();
    if(!home || !isWarehouse(*home))
        return;
    GameWorld& world = player.GetGameWorld();
    const TransportRules& rules = getActiveContent().GetTransport();
    auto& wh = static_cast<nobBaseWarehouse&>(*home);
    const auto takes = [&](const Ware& ware) {
        return isOwnerlessAtFlag(ware) && !ware.GetHauler() && ware.GetWaitingGFs() >= rules.collectDelay
               && FW::AcceptsWareButNoSend(ware.type)(wh);
    };
    std::optional<unsigned> direct;
    // Fahnen, nach der Entfernung durch die Luft auf dem Weg: die mit dem kleinsten Umweg zuerst
    std::vector<std::pair<unsigned, noFlag*>> flags;
    for(const Ware* ware : player.GetWares())
    {
        if(!takes(*ware))
            continue;
        auto* flag = static_cast<noFlag*>(const_cast<noRoadNode*>(ware->GetLocation()));
        if(helpers::contains_if(flags, [flag](const auto& entry) { return entry.second == flag; }))
            continue;
        if(!direct)
        {
            direct = getWalkingLength(world, here, wh);
            if(!direct)
                return;
        }
        const unsigned air =
          world.CalcDistance(here.GetPos(), flag->GetPos()) + world.CalcDistance(flag->GetPos(), wh.GetPos());
        if(air <= *direct + rules.detour)
            flags.emplace_back(air, flag);
    }
    std::stable_sort(flags.begin(), flags.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    if(flags.size() > MAX_FREIGHT_CHECKS)
        flags.resize(MAX_FREIGHT_CHECKS);
    for(const auto& [air, flag] : flags)
    {
        const auto toFlag = getWalkingLength(world, here, *flag, *direct + rules.detour);
        if(!toFlag)
            continue;
        const auto toHome = getWalkingLength(world, *flag, wh, *direct + rules.detour - *toFlag);
        if(!toHome)
            continue;
        Freight freight(porter.GetCapacity());
        for(const auto& ware : flag->GetWares())
        {
            if(freight.HasSpaceFor(ware->type) && takes(*ware))
                freight.Add(*ware);
        }
        // Alles zu groß für das, was er in der Hand hat
        if(freight.wares.empty())
            continue;
        for(Ware* ware : freight.wares)
            ware->SetGoal(&wh);
        porter.PlanBefore(freight.wares);
        return;
    }
}

void Haulage::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedInt(networkVersion_);
    sgd.PushUnsignedInt(nextRunGF_);
    sgd.PushUnsignedInt(nextHireGF_);
}

void Haulage::Deserialize(SerializedGameData& sgd)
{
    networkVersion_ = sgd.PopUnsignedInt();
    nextRunGF_ = sgd.PopUnsignedInt();
    nextHireGF_ = sgd.PopUnsignedInt();
}

} // namespace civ

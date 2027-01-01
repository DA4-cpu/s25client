// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/PlaceSurvey.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "ai/civ/MapProfile.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/Guests.h"
#include "civ/Herds.h"
#include "civ/SourcesAtPlace.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "figures/nofCharburner.h"
#include "figures/nofCustomPlanter.h"
#include "figures/nofFarmhand.h"
#include "figures/nofForester.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "mygettext/mygettext.h"
#include "pathfinding/PathConditionHuman.h"
#include "pathfinding/PathConditionRoad.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include <algorithm>

namespace civ {

namespace {
    /// So weit gehen Arbeiter höchstens zu ihrem Ziel (nofFarmhand)
    constexpr unsigned MAX_WALK = 20;

    std::string makeText(const unsigned count, const char* const unit)
    {
        return helpers::toString(count) + " " + unit;
    }

    /// Mengen mit Namen, die größte zuerst: "Copper Ore 28"
    std::vector<std::string> describeAmounts(std::vector<std::pair<std::string, unsigned>> amounts)
    {
        std::stable_sort(amounts.begin(), amounts.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });
        std::vector<std::string> result;
        for(const auto& [title, amount] : amounts)
        {
            if(amount > 0)
                result.push_back(title + " " + helpers::toString(amount));
        }
        return result;
    }

    /// Zählt die Tiere im Umkreis, je Art (Content::GetAnimalKinds)
    template<class T_IsCounted>
    std::vector<unsigned> countAnimals(const GameWorldBase& world, const std::vector<MapPoint>& nodes,
                                       const T_IsCounted& isCounted)
    {
        std::vector<unsigned> result(getActiveContent().GetAnimalKinds().size(), 0u);
        for(const MapPoint pt : nodes)
        {
            for(const noBase& figure : world.GetFigures(pt))
            {
                if(figure.GetType() != NodalObjectType::Animal)
                    continue;
                const auto& animal = static_cast<const noAnimal&>(figure);
                if(animal.GetKind() < result.size() && isCounted(animal))
                    ++result[animal.GetKind()];
            }
        }
        return result;
    }

    unsigned addAnimals(PlaceReport& report, const std::vector<unsigned>& counts)
    {
        unsigned total = 0;
        std::vector<std::pair<std::string, unsigned>> amounts;
        for(unsigned kind = 0; kind < counts.size(); ++kind)
        {
            total += counts[kind];
            amounts.emplace_back(getActiveContent().GetAnimalKinds()[kind].title, counts[kind]);
        }
        report.details = describeAmounts(std::move(amounts));
        return total;
    }

    std::string getOreTitle(const ResourceType type)
    {
        switch(type)
        {
            case ResourceType::Iron: return _("Iron ore");
            case ResourceType::Gold: return _("Gold");
            case ResourceType::Coal: return _("Coal");
            case ResourceType::Granite: return _("Granite");
            default:
            {
                const CustomOre* ore = getActiveContent().GetOre(type);
                return ore ? ore->title : _("Ore");
            }
        }
    }
} // namespace

PlaceSurvey::PlaceSurvey(const GameWorldBase& world, const unsigned playerId, const MapPoint pos)
    : world_(world), playerId_(playerId), pos_(pos), flagPos_(world.GetNeighbour(pos, Direction::SouthEast)),
      isReachable_(prodOfComponents(world.GetSize()), false)
{
    // Von der Fahne aus in jede Richtung, jeden Knoten einmal
    const PathConditionHuman condition(world);
    std::vector<MapPoint> current{flagPos_};
    isReachable_[world.GetIdx(flagPos_)] = true;
    for(unsigned step = 0; step < MAX_WALK && !current.empty(); ++step)
    {
        std::vector<MapPoint> next;
        for(const MapPoint pt : current)
        {
            for(const auto dir : helpers::EnumRange<Direction>{})
            {
                const MapPoint nb = world.GetNeighbour(pt, dir);
                const unsigned idx = world.GetIdx(nb);
                if(isReachable_[idx] || !condition.IsEdgeOk(pt, dir) || !condition.IsNodeOk(nb))
                    continue;
                isReachable_[idx] = true;
                next.push_back(nb);
            }
        }
        current = std::move(next);
    }
}

bool PlaceSurvey::IsInReach(const MapPoint pt) const
{
    if(isReachable_[world_.GetIdx(pt)])
        return true;
    return helpers::contains_if(world_.GetNeighbours(pt),
                                [this](const MapPoint nb) { return isReachable_[world_.GetIdx(nb)]; });
}

std::vector<MapPoint> PlaceSurvey::GetNodesInReach(const unsigned radius) const
{
    std::vector<MapPoint> result;
    for(const MapPoint pt : world_.GetPointsInRadius(pos_, radius))
    {
        if(IsInReach(pt))
            result.push_back(pt);
    }
    return result;
}

bool PlaceSurvey::IsNextToHouse(const MapPoint pt) const
{
    return world_.CalcDistance(pt, pos_) <= 1u || world_.CalcDistance(pt, flagPos_) <= 1u;
}

std::optional<PlaceReport> PlaceSurvey::Describe(const BuildingType bld) const
{
    if(const LuaWork* work = getActiveContent().GetLuaWork(bld))
    {
        if(work->IsPlanter())
            return DescribePlantation(bld);
        if(work->IsCollector())
            return DescribeCollector(bld);
        if(work->IsMine())
            return DescribeMine(bld);
        if(work->capture)
            return DescribeBreeder(bld);
        return std::nullopt;
    }
    switch(bld)
    {
        case BuildingType::Charburner: return DescribePiles();
        case BuildingType::Forester: return DescribeForester(bld);
        case BuildingType::Hunter: return DescribeHunter(bld);
        case BuildingType::Woodcutter: return DescribeWoodcutter(bld);
        case BuildingType::Quarry:
        {
            unsigned total = 0;
            for(const MapPoint pt : GetNodesInReach(nofFarmhand::GetWorkRadius(bld)))
            {
                if(const auto* granite = world_.GetSpecObj<noGranite>(pt))
                    total += granite->GetSize() + 1u;
            }
            return PlaceReport{makeText(total, _("stones")), {}, total > 0};
        }
        case BuildingType::Fishery:
        {
            unsigned total = 0, recovering = 0;
            // Der Fischer steht am Ufer: Der Fisch ist im Knoten daneben
            for(const MapPoint pt : GetNodesInReach(nofFarmhand::GetWorkRadius(bld) + 1u))
            {
                const Resource resource = world_.GetNode(pt).resources;
                if(resource.has(ResourceType::Fish))
                    total += resource.getAmount();
                else if(isEmptyFishGround(world_, pt))
                    ++recovering;
            }
            PlaceReport report{makeText(total, _("fish")), {}, total > 0 || recovering > 0};
            if(recovering > 0)
                report.details.push_back(helpers::toString(recovering) + " " + _("empty fishing grounds recover"));
            return report;
        }
        case BuildingType::Well:
        {
            unsigned total = 0;
            for(const MapPoint pt : world_.GetPointsInRadiusWithCenter(pos_, MINER_RADIUS))
            {
                const Resource resource = world_.GetNode(pt).resources;
                if(resource.has(ResourceType::Water))
                    total += resource.getAmount();
            }
            return PlaceReport{makeText(total, _("water")), {}, total > 0};
        }
        default: return std::nullopt;
    }
}

PlaceReport PlaceSurvey::DescribePiles() const
{
    const unsigned piles = countPilePlaces(
      world_, playerId_, pos_, [](const MapPoint) { return false; },
      [this](const MapPoint pt) { return makePathConditionRoad(world_, false).IsNodeOk(pt); });
    PlaceReport report{makeText(piles, _("piles")), {}, piles > 0};
    report.details.push_back(_("Charcoal piles that fit around it at the same time"));
    return report;
}

PlaceReport PlaceSurvey::DescribePlantation(const BuildingType bld) const
{
    const Content& content = getActiveContent();
    const LuaWork& work = *content.GetLuaWork(bld);
    const Products* products = content.GetProducts(bld);
    // Freie Knoten, auf denen mindestens eine seiner Pflanzen wächst
    unsigned fields = 0;
    for(const MapPoint pt : world_.GetPointsInRadius(pos_, work.plantRadius))
    {
        if(!IsNextToHouse(pt) && isReachable_[world_.GetIdx(pt)] && nofCustomPlanter::CanPlantAnyAt(world_, pt, work))
            ++fields;
    }
    // Je Pflanze ihr Wachstum hier und ob es Saatgut gibt
    struct Plant
    {
        std::string title;
        unsigned growth;
        bool hasSeeds;
    };
    std::vector<Plant> plants;
    const std::vector<uint8_t> growth = findPlantGrowthAt(world_, bld, pos_, false);
    const std::vector<bool> sources = findSourcesAt(world_, playerId_, bld, pos_);
    const BuildingProducts& all = getBuildingProducts(world_, bld);
    const Inventory& inventory = world_.GetPlayer(playerId_).GetInventory();
    for(unsigned i = 0; i < growth.size(); ++i)
    {
        const CustomMapObject* plant = content.GetMapObject(work.GetPlantObject(i));
        std::string title = plant ? plant->title : "";
        if(products && i < products->recipes.size() && !products->recipes[i].products.empty())
            title = getWareTitle(products->recipes[i].products.front().ware);
        else if(products && products->product != GoodType::Nothing)
            title = getWareTitle(products->product);
        const std::vector<GoodType>& seeds = all.GetOwnSeeds(i);
        const bool hasSeeds =
          sources.empty() ?
            seeds.empty() || helpers::contains_if(seeds, [&](const GoodType seed) { return inventory[seed] > 0; }) :
            sources[i];
        plants.push_back({title, growth[i], hasSeeds});
    }
    std::stable_sort(plants.begin(), plants.end(), [](const Plant& lhs, const Plant& rhs) {
        return lhs.hasSeeds != rhs.hasSeeds ? lhs.hasSeeds : lhs.growth > rhs.growth;
    });
    PlaceReport report{makeText(fields, _("fields")), {}, false, true};
    for(const Plant& plant : plants)
    {
        if(plant.growth == 0)
            continue;
        report.details.push_back(plant.title + " " + helpers::toString(plant.growth) + "%"
                                 + (plant.hasSeeds ? "" : std::string(", ") + _("no seeds")));
        report.canWork |= fields > 0;
        report.needsSeeds &= !plant.hasSeeds;
    }
    if(report.details.empty())
        report.details.push_back(_("None of its plants grows here"));
    else
        report.details.insert(report.details.begin(), _("How well its plants grow here:"));
    if(report.canWork && report.needsSeeds)
        report.details.push_back(_("You have no seeds yet of any plant that grows here"));
    return report;
}

PlaceReport PlaceSurvey::DescribeForester(const BuildingType bld) const
{
    unsigned places = 0;
    for(const MapPoint pt : world_.GetPointsInRadius(pos_, nofFarmhand::GetWorkRadius(bld)))
    {
        if(!IsNextToHouse(pt) && isReachable_[world_.GetIdx(pt)] && nofForester::CanPlantTreeAt(world_, pt))
            ++places;
    }
    PlaceReport report{makeText(places, _("fields")), {}, places > 0};
    report.details.push_back(_("Free places for trees"));
    return report;
}

PlaceReport PlaceSurvey::DescribeHunter(const BuildingType bld) const
{
    // Dasselbe Gebiet wie nofHunter::TryStartHunting
    const int size = static_cast<int>(getActiveContent().GetWorkRadius(bld).value_or(HUNTER_RADIUS));
    std::vector<MapPoint> nodes;
    for(int y = pos_.y - size; y <= pos_.y + size; ++y)
    {
        for(int x = pos_.x - size; x <= pos_.x + size; ++x)
            nodes.push_back(world_.MakeMapPoint(Position(x, y)));
    }
    PlaceReport report;
    const unsigned total =
      addAnimals(report, countAnimals(world_, nodes, [](const noAnimal& animal) { return animal.CanHunted(); }));
    report.text = makeText(total, _("animals"));
    report.canWork = total > 0;
    return report;
}

PlaceReport PlaceSurvey::DescribeBreeder(const BuildingType bld) const
{
    const Content& content = getActiveContent();
    const LuaWork& work = *content.GetLuaWork(bld);
    const Capture& capture = *work.capture;
    PlaceReport report;
    const unsigned total = addAnimals(
      report,
      countAnimals(world_, world_.GetPointsInRadiusWithCenter(pos_, capture.radius), [&](const noAnimal& animal) {
          return animal.CanBeCaught() && helpers::contains_if(capture.breeds, [&](const Breed& breed) {
                     return helpers::contains(breed.animals, animal.GetKind());
                 });
      }));
    report.details.insert(report.details.begin(),
                          std::string(_("Animals it needs to begin:")) + " " + helpers::toString(capture.count));
    // Je Tierart: Mit Zuchttieren aus dem Lager muss er keine fangen
    unsigned inStock = 0;
    for(const Breed& breed : capture.breeds)
    {
        const unsigned num = world_.GetPlayer(playerId_).GetInventory()[breed.ware];
        const unsigned wild = countCatchable(world_, pos_, capture.radius, breed);
        inStock += num;
        report.canWork |= wild + num >= capture.count;
        if(num > 0)
            report.details.push_back(getWareTitle(breed.ware) + " " + _("in stock:") + " " + helpers::toString(num));
        if(num + wild == 0)
            continue;
        // Nur Arten, die es hier gibt: So viel bringen sie in diesem Klima
        if(const unsigned yield = content.GetAnimalYield(breed.care, world_.GetClimate(), pos_); yield < 100u)
        {
            report.details.push_back(getWareTitle(breed.ware) + ": " + _("yield in this climate") + " "
                                     + helpers::toString(yield) + "%");
        }
        if(capture.grazeRadius > 0 && !breed.care.grazes.empty())
        {
            report.details.push_back(getWareTitle(breed.ware) + ": " + _("pastures in range") + " "
                                     + helpers::toString(countPastures(world_, pos_, capture.grazeRadius, breed)));
        }
    }
    report.text = total == 0 && inStock > 0 ? makeText(inStock, _("in stock")) : makeText(total, _("wild"));
    return report;
}

PlaceReport PlaceSurvey::DescribeCollector(const BuildingType bld) const
{
    const Content& content = getActiveContent();
    const LuaWork& work = *content.GetLuaWork(bld);
    std::vector<unsigned> objects;
    for(const unsigned object : work.collectObjects)
    {
        if(!helpers::contains(objects, object))
            objects.push_back(object);
    }
    std::vector<unsigned> amounts(objects.size(), 0u);
    bool recovers = false;
    for(const MapPoint pt : GetNodesInReach(work.collectRadius))
    {
        const auto* deposit = world_.GetSpecObj<noDeposit>(pt);
        const GuestList* guests = getHostGuests(world_, pt);
        const auto* granite = world_.GetSpecObj<noGranite>(pt);
        for(unsigned i = 0; i < objects.size(); ++i)
        {
            if(granite && objects[i] == STONE_PILES)
                amounts[i] += granite->GetSize() + 1u;
            if(deposit && deposit->GetObjectIdx() == objects[i])
            {
                amounts[i] += deposit->GetAmount();
                recovers |= deposit->Regrows();
            }
            if(guests && guests->Has(objects[i]))
            {
                amounts[i] += guests->GetAmount(objects[i], world_.GetEvMgr().GetCurrentGF());
                recovers = true;
            }
        }
    }
    unsigned total = 0;
    std::vector<std::pair<std::string, unsigned>> named;
    for(unsigned i = 0; i < objects.size(); ++i)
    {
        total += amounts[i];
        named.emplace_back(content.GetCollectableTitle(objects[i]), amounts[i]);
    }
    PlaceReport report{makeText(total, _("wares")), describeAmounts(std::move(named)), total > 0 || recovers};
    if(recovers)
        report.details.push_back(_("Grows back"));
    return report;
}

PlaceReport PlaceSurvey::DescribeMine(const BuildingType bld) const
{
    const LuaWork& work = *getActiveContent().GetLuaWork(bld);
    std::vector<ResourceType> ores;
    for(const ResourceType ore : work.mineResources)
    {
        if(!helpers::contains(ores, ore))
            ores.push_back(ore);
    }
    unsigned total = 0;
    std::vector<std::pair<std::string, unsigned>> amounts;
    const std::vector<MapPoint> nodes = world_.GetPointsInRadiusWithCenter(pos_, MINER_RADIUS);
    for(const ResourceType ore : ores)
    {
        unsigned amount = 0;
        for(const MapPoint pt : nodes)
        {
            const Resource resource = world_.GetNode(pt).resources;
            if(resource.has(ore))
                amount += resource.getAmount();
        }
        total += amount;
        amounts.emplace_back(getOreTitle(ore), amount);
    }
    return {makeText(total, _("ore")), describeAmounts(std::move(amounts)), total > 0};
}

PlaceReport PlaceSurvey::DescribeWoodcutter(const BuildingType bld) const
{
    const std::vector<TreeSpecies>& species = getActiveContent().GetTreeSpecies();
    std::vector<unsigned> counts(species.size(), 0u);
    unsigned total = 0, young = 0;
    for(const MapPoint pt : GetNodesInReach(nofFarmhand::GetWorkRadius(bld)))
    {
        const auto* tree = world_.GetSpecObj<noTree>(pt);
        if(!tree || !civai::isTreeForWoodcutter(tree))
            continue;
        ++total;
        if(!tree->IsFullyGrown())
            ++young;
        if(tree->GetSpecies() < counts.size())
            ++counts[tree->GetSpecies()];
    }
    std::vector<std::pair<std::string, unsigned>> named;
    for(unsigned i = 0; i < species.size(); ++i)
        named.emplace_back(species[i].title, counts[i]);
    PlaceReport report{makeText(total, _("trees")), describeAmounts(std::move(named)), total > 0};
    if(young > 0)
        report.details.push_back(std::string(_("Still growing:")) + " " + helpers::toString(young));
    return report;
}

unsigned countPilePlaces(const GameWorldBase& world, const unsigned playerId, const MapPoint pos,
                         const std::function<bool(MapPoint)>& isField, const std::function<bool(MapPoint)>& isRoadNode)
{
    const unsigned radius = nofFarmhand::GetWorkRadius(BuildingType::Charburner);
    const MapPoint flagPt = world.GetNeighbour(pos, Direction::SouthEast);
    // Was das Haus belegt
    std::vector<MapPoint> house{pos, flagPt};
    if(BUILDING_SIZE[BuildingType::Charburner] == BuildingQuality::Castle)
    {
        for(const Direction dir : {Direction::West, Direction::NorthWest, Direction::NorthEast})
            house.push_back(world.GetNeighbour(pos, dir));
    }
    // Knoten im Umkreis, auf denen jetzt ein Meiler stehen könnte: im eigenen Land, kein Feld einer Plantage, zu Fuß
    // erreichbar
    std::vector<MapPoint> nodes;
    for(const MapPoint node : world.GetPointsInRadius(pos, radius))
    {
        const bool nextToHouse =
          helpers::contains_if(house, [&](const MapPoint other) { return world.CalcDistance(node, other) <= 1u; });
        if(!nextToHouse && world.GetNode(node).owner == playerId + 1u && nofCharburner::CanPlacePileAt(world, node)
           && !isField(node) && world.FindHumanPath(flagPt, node, 20))
            nodes.push_back(node);
    }
    // Zwischen zwei Meilern und neben der Straße bleibt je ein Knoten frei
    const auto countPiles = [&](const std::vector<MapPoint>& road) {
        std::vector<MapPoint> piles;
        for(const MapPoint node : nodes)
        {
            const auto isNextTo = [&](const MapPoint other) { return world.CalcDistance(node, other) <= 1u; };
            if(!helpers::contains_if(road, isNextTo) && !helpers::contains_if(piles, isNextTo))
                piles.push_back(node);
        }
        return static_cast<unsigned>(piles.size());
    };
    if(world.GetSpecObj<noFlag>(flagPt) || world.IsOnRoad(flagPt))
        return countPiles({});
    // Die Straße, die ihn anschließt, führt durch seinen Umkreis hinaus. Wohin, steht erst mit ihr fest: die Richtung,
    // die am meisten Platz kostet
    std::optional<unsigned> result;
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(dir == Direction::NorthWest)
            continue;
        std::vector<MapPoint> road;
        MapPoint cur = flagPt;
        while(road.size() < radius && !(!road.empty() && world.GetSpecObj<noFlag>(cur)))
        {
            cur = world.GetNeighbour(cur, dir);
            if(!world.GetSpecObj<noFlag>(cur) && !isRoadNode(cur))
                break;
            road.push_back(cur);
        }
        if(road.empty() || (road.size() < radius && !world.GetSpecObj<noFlag>(road.back())))
            continue;
        const unsigned piles = countPiles(road);
        result = result ? std::min(*result, piles) : piles;
    }
    return result.value_or(0u);
}

} // namespace civ

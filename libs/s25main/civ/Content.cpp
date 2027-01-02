// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/Content.h"
#include "addons/AddonForesterReachRadius.h"
#include "addons/AddonStonemasonReachRadius.h"
#include "addons/AddonWoodcutterReachRadius.h"
#include "civ/Climate.h"
#include "civ/Identifiers.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/ShieldConsts.h"
#include "gameData/ToolConsts.h"
#include "gameData/WorldDescription.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

namespace civ {

namespace {
    std::shared_ptr<const Content>& activeContentPtr()
    {
        static std::shared_ptr<const Content> content;
        return content;
    }

    bool isUsableBuiltinGood(GoodType good)
    {
        return !isCustomGood(good) && good != GoodType::WaterEmpty && ConvertShields(good) == good;
    }

    std::string joinTags(const TagQuery& query)
    {
        std::string result;
        for(const std::string& tag : query)
        {
            if(!result.empty())
                result += ", ";
            result += tag;
        }
        return "{" + result + "}";
    }

    bool sameProperties(std::vector<std::string> lhs, std::vector<std::string> rhs)
    {
        std::sort(lhs.begin(), lhs.end());
        std::sort(rhs.begin(), rhs.end());
        return lhs == rhs;
    }

    /// The built-in military buildings in the order of the original tables (gameData/MilitaryConsts.h)
    constexpr std::array<BuildingType, NUM_MILITARY_BLDS> BUILTIN_MILITARY_BUILDINGS = {
      BuildingType::Barracks, BuildingType::Guardhouse, BuildingType::Watchtower, BuildingType::Fortress};
    /// Built-in buildings the AI may build near a land border (besides the military buildings)
    constexpr std::array<BuildingType, 9> BUILTIN_NEAR_BORDER = {
      BuildingType::Woodcutter,  BuildingType::Quarry,         BuildingType::Fishery,
      BuildingType::GoldMine,    BuildingType::CoalMine,       BuildingType::IronMine,
      BuildingType::GraniteMine, BuildingType::HarborBuilding, BuildingType::Catapult};
    /// Built-in collectors (collect = { radius }) and plantations (plant = { radius })
    constexpr std::array<BuildingType, 4> BUILTIN_COLLECTORS = {BuildingType::Woodcutter, BuildingType::Quarry,
                                                                BuildingType::Fishery, BuildingType::Hunter};
    constexpr std::array<BuildingType, 4> BUILTIN_PLANTATIONS = {BuildingType::Forester, BuildingType::Farm,
                                                                 BuildingType::Vineyard, BuildingType::Charburner};
    /// Built-in buildings whose way of working stays as it is for now (Nutzer 2026-11-25): only their construction
    /// costs, knowledge points, tools, output ratio and aiNearBorder are set in lua
    constexpr std::array<BuildingType, 5> KEPT_BUILDINGS = {BuildingType::DonkeyBreeder, BuildingType::Shipyard,
                                                            BuildingType::Catapult, BuildingType::LookoutTower,
                                                            BuildingType::Temple};

    /// Arbeitsweise eines eingebauten Produktionsgebäudes nach rttr:SetBuilding (C1 Teil 3)
    enum class BuiltinWork
    {
        /// Wie im Originalspiel (eigene Arbeiterklasse, z.B. nofWoodcutter)
        Original,
        /// Sammler eines Kartenobjekts aus mapobjects.lua (collect mit object)
        Collector,
        /// Plantage eines Kartenobjekts aus mapobjects.lua (plant mit object)
        Plantation,
        /// Arbeiter im Gebäude wie in einer Werkstatt (collect, plant oder mine = false)
        Workshop,
        /// Mine bei einem Gebäude, das im Original keine ist (mine = { resource = ... })
        Mine
    };

    /// Arbeitsweise aus den Feldern collect, plant und mine. origCollector, origPlantation, origMine: so arbeitet das
    /// Gebäude im Original
    BuiltinWork getBuiltinWork(const BuiltinBuildingDesc& desc, const bool origCollector, const bool origPlantation,
                               const bool origMine, const std::string& context)
    {
        const bool hasCollect = desc.collectRadius || desc.noCollect;
        const bool hasPlant = desc.plantRadius || desc.noPlant;
        const bool hasMine = desc.mineResource || desc.noMine;
        if(static_cast<int>(hasCollect) + static_cast<int>(hasPlant) + static_cast<int>(hasMine) > 1)
            throw GameDataError(context + ": only one way of working is possible (collect, plant or mine)");
        if(desc.noCollect || desc.noPlant || desc.noMine)
        {
            const bool fits =
              (desc.noCollect && origCollector) || (desc.noPlant && origPlantation) || (desc.noMine && origMine);
            if(!fits)
            {
                const std::string key = desc.noCollect ? "collect" : (desc.noPlant ? "plant" : "mine");
                throw GameDataError(context + ": " + key + " = false is only for buildings that "
                                    + (desc.noCollect ? "collect" : (desc.noPlant ? "plant" : "mine"))
                                    + " in the original game. This one works in the building anyway");
            }
            return BuiltinWork::Workshop;
        }
        if(desc.collectRadius)
        {
            if(desc.collectObject)
                return BuiltinWork::Collector;
            if(!origCollector)
            {
                throw GameDataError(context
                                    + ": collect needs object, a map object of mapobjects.lua (e.g. collect = { object "
                                      "= \"LoamDeposit\", radius = 8 }). Only the buildings that collect in the "
                                      "original game have own objects");
            }
            return BuiltinWork::Original;
        }
        if(desc.plantRadius)
        {
            if(desc.plantObject)
                return BuiltinWork::Plantation;
            if(!origPlantation)
            {
                throw GameDataError(context
                                    + ": plant needs object, a map object of mapobjects.lua (e.g. plant = { object = "
                                      "\"WheatDeposit\", radius = 2 }). Only the buildings that plant in the original "
                                      "game have own objects");
            }
            return BuiltinWork::Original;
        }
        if(desc.mineResource)
            return origMine ? BuiltinWork::Original : BuiltinWork::Mine;
        return BuiltinWork::Original;
    }

    /// Radius of the built-in collectors and plantations in the civilization mode: the original values (the addons
    /// for the reach have no effect there)
    unsigned getOriginalWorkRadius(const BuildingType bld)
    {
        switch(bld)
        {
            case BuildingType::Woodcutter: return woodcutterRadiusValues[0];
            case BuildingType::Forester: return foresterRadiusValues[0];
            case BuildingType::Quarry: return stonemasonRadiusValues[0];
            case BuildingType::Fishery: return FISHER_RADIUS;
            case BuildingType::Hunter: return HUNTER_RADIUS;
            case BuildingType::Farm: return FARMER_RADIUS;
            case BuildingType::Vineyard: return WINEGROWER_RADIUS;
            case BuildingType::Charburner: return CHARBURNER_RADIUS;
            default: return 0;
        }
    }

    BuildingQuality sizeFromName(const std::string& size)
    {
        if(size == "small")
            return BuildingQuality::Hut;
        if(size == "medium")
            return BuildingQuality::House;
        if(size == "mine")
            return BuildingQuality::Mine;
        return BuildingQuality::Castle;
    }

} // namespace

GoodType Products::GetProduct(std::optional<GoodType> consumedInput) const
{
    if(productByInput.empty())
        return product;
    if(consumedInput)
    {
        for(const auto& entry : productByInput)
        {
            if(entry.first == *consumedInput)
                return entry.second;
        }
    }
    return productByInput.front().second;
}

unsigned Products::GetProductSteps(const GoodType good) const
{
    for(const auto& entry : productSteps)
    {
        if(entry.first == good)
            return entry.second;
    }
    return 100;
}

int Products::GetProductTechnology(const GoodType good) const
{
    for(const auto& entry : productTechs)
    {
        if(entry.first == good)
            return entry.second;
    }
    return -1;
}

bool RecipeProduct::AppliesTo(const std::optional<unsigned> felledTree,
                              const std::optional<unsigned> huntedAnimal) const
{
    return (trees.empty() || (felledTree && helpers::contains(trees, *felledTree)))
           && (animals.empty() || (huntedAnimal && helpers::contains(animals, *huntedAnimal)));
}

std::vector<GoodType> Products::GetAllProducts() const
{
    if(!recipes.empty())
    {
        std::vector<GoodType> all;
        for(const ProductionRecipe& recipe : recipes)
        {
            for(const RecipeProduct& entry : recipe.products)
            {
                for(const GoodType good : entry.GetWares())
                {
                    if(!helpers::contains(all, good))
                        all.push_back(good);
                }
            }
        }
        return all;
    }
    if(!productChoices.empty())
        return productChoices;
    std::vector<GoodType> result;
    for(const auto& entry : productByInput)
    {
        if(!helpers::contains(result, entry.second))
            result.push_back(entry.second);
    }
    if(result.empty() && product != GoodType::Nothing)
        result.push_back(product);
    return result;
}

int ToolInfo::GetOutputBonus(const helpers::OptionalEnum<GoodType> product) const
{
    int result = outputRatio;
    if(product)
    {
        for(const TagBonus& entry : outputRatioByTag)
        {
            if(std::binary_search(entry.wares.begin(), entry.wares.end(), *product))
                result += entry.bonus;
        }
    }
    return result;
}

int ToolInfo::GetInputBonus(const std::vector<GoodType>& inputWares) const
{
    int result = inputRatio;
    for(const TagBonus& entry : inputRatioByTag)
    {
        if(!inputWares.empty() && std::all_of(inputWares.begin(), inputWares.end(), [&](const GoodType good) {
               return std::binary_search(entry.wares.begin(), entry.wares.end(), good);
           }))
            result += entry.bonus;
    }
    return result;
}

int ToolInfo::GetBestOutputBonus() const
{
    int best = 0;
    for(const TagBonus& entry : outputRatioByTag)
        best = std::max(best, entry.bonus);
    return outputRatio + best;
}

namespace {
    /// Jobs without a building of their own which are still recruited with their tool in the tool reform
    constexpr std::array<Job, 4> TOOL_RECRUITED_JOBS = {Job::Builder, Job::Planer, Job::Geologist, Job::Scout};
} // namespace

Content::Content()
{
    std::fill(outputRatios_.begin(), outputRatios_.end(), static_cast<uint16_t>(100));
    std::fill(volumes_.begin(), volumes_.end(), 100u);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        if(isUsableBuiltinGood(good))
            tags_[good] = {getIdentifier(good)};
    }
    // Original construction costs: boards and stones
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!isCustomBuilding(bld))
            costs_[bld] = makeBuiltinCost(bld);
    }
    // Rekrutierung wie im Original: von jeder Ware 1
    for(const GoodType good : SOLDIER_RECRUIT_WARES)
        recruitment_.push_back({good});
    initBuiltinBuildings();
    initBuiltinTrees();
    initMilitary();
}

Content::Content(const WorldDescription& desc) : Content()
{
    fromLua_ = true;
    // Wares
    if(desc.wares.size() > NUM_CUSTOM_GOODS)
        throw GameDataError("At most " + std::to_string(NUM_CUSTOM_GOODS) + " new wares can be defined");
    // Built-in wares changed by rttr:SetWare: new identifier (also the displayed name and the name tag) and tags. The
    // original identifiers stay reserved: look and transport of new wares refer to them
    std::set<std::string> wareNames;
    for(const auto& entry : desc.builtinWares)
    {
        const std::string context = "Built-in ware '" + entry.first + "' (rttr:SetWare)";
        const auto good = goodFromIdentifier(entry.first);
        if(!good || !isUsableBuiltinGood(*good))
            throw GameDataError(context + ": not a built-in ware (new wares get their tags in rttr:AddWare)");
        const BuiltinWareDesc& wareDesc = entry.second;
        if(!wareDesc.name.empty() && wareDesc.name != entry.first)
        {
            if(goodFromIdentifier(wareDesc.name) || wareDesc.name == "WaterEmpty"
               || !wareNames.insert(wareDesc.name).second)
            {
                throw GameDataError(context + ": the name '" + wareDesc.name + "' is already the name of another ware");
            }
            builtinNames_[*good] = wareDesc.name;
            tags_[*good] = {wareDesc.name};
        }
        SetTags(*good, wareDesc.kind, wareDesc.properties);
    }
    for(unsigned i = 0; i < desc.wares.size(); ++i)
    {
        const WareDesc& wareDesc = desc.wares[i];
        const std::string context = "Ware '" + wareDesc.name + "'";
        if(goodFromIdentifier(wareDesc.name) || wareDesc.name == "WaterEmpty"
           || !wareNames.insert(wareDesc.name).second)
            throw GameDataError(context + " is defined twice (or is the name of a built-in ware)");
        CustomWare ware;
        ware.name = wareDesc.name;
        ware.title = wareDesc.title;
        const auto look = goodFromIdentifier(wareDesc.look);
        if(!look)
            throw GameDataError(context + ": look must be a built-in ware, not '" + wareDesc.look + "'");
        ware.look = *look;
        const auto transport = goodFromIdentifier(wareDesc.transport);
        if(!transport)
            throw GameDataError(context + ": transport must be a built-in ware, not '" + wareDesc.transport + "'");
        ware.transportLike = *transport;
        for(const auto type : helpers::enumRange<KnowledgeType>())
            ware.knowledge[type] = wareDesc.knowledge[static_cast<unsigned>(type)];
        wares_.push_back(ware);
        tags_[getCustomGood(i)] = {ware.name};
        SetTags(getCustomGood(i), wareDesc.kind, wareDesc.properties);
    }
    for(unsigned i = 0; i < wares_.size(); ++i)
    {
        if(std::any_of(wares_[i].knowledge.begin(), wares_[i].knowledge.end(), [](int points) { return points != 0; }))
            knowledgeMedia_.push_back(getCustomGood(i));
    }

    // Baumarten (vor den Kartenobjekten: sie können wie Bäume aussehen)
    applyTrees(desc);
    applyAnimals(desc);

    // Map objects
    if(desc.mapObjects.size() > MAX_CUSTOM_MAP_OBJECTS)
        throw GameDataError("At most " + std::to_string(MAX_CUSTOM_MAP_OBJECTS) + " map objects can be defined");
    for(const MapObjectDesc& objDesc : desc.mapObjects)
    {
        if(FindMapObject(objDesc.name) || FindTreeSpecies(objDesc.name))
            throw GameDataError("Map object '" + objDesc.name
                                + "' is defined twice (or is the name of a tree species)");
        CustomMapObject obj;
        obj.name = objDesc.name;
        obj.title = objDesc.title;
        obj.sizes = std::min(objDesc.sizes, MAX_MAP_OBJECT_SIZES);
        if(objDesc.look == "Granite1" || objDesc.look == "Granite2")
            obj.lookGranite = objDesc.look == "Granite2" ? 1u : 0u;
        else if(const auto tree = FindTreeSpecies(objDesc.look))
            obj.lookTree = static_cast<int>(*tree);
        else
        {
            throw GameDataError("Map object '" + objDesc.name + "': look must be \"Granite1\", \"Granite2\" or a tree "
                                + "species (Pine, Birch, Oak, Palm1, Palm2, Pineapple, Cypress, Cherry, Fir or one of "
                                  "rttr:AddTree), not '"
                                + objDesc.look + "'");
        }
        obj.tint = objDesc.tint;
        obj.growGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(objDesc.growTime)));
        if(objDesc.growTime > 0 && obj.growGFs == 0)
            obj.growGFs = 1;
        obj.plantSize = objDesc.plantSize > 0 ? objDesc.plantSize : obj.sizes;
        obj.guest = objDesc.guest;
        obj.refillGFs = std::max(1u, static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(objDesc.refill))));
        if(!obj.guest)
            obj.refillGFs = 0;
        // CivContentDesc.cpp prüft regrow: mindestens 1 Sekunde, nicht bei Gästen
        obj.regrowGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(objDesc.regrow)));
        obj.overbuild = objDesc.overbuild;
        mapObjects_.push_back(obj);
    }
    applyAnimalCare(desc);

    // Ores
    if(desc.ores.size() > NUM_CUSTOM_ORES)
        throw GameDataError("At most " + std::to_string(NUM_CUSTOM_ORES) + " ores can be defined");
    for(const OreDesc& oreDesc : desc.ores)
    {
        const std::string context = "Ore '" + oreDesc.name + "'";
        if(FindOre(oreDesc.name) || FindMapObject(oreDesc.name)
           || helpers::contains(getMapGenObjectNames(), oreDesc.name))
            throw GameDataError(context + " is defined twice (or is the name of a map object)");
        CustomOre ore;
        ore.name = oreDesc.name;
        ore.title = oreDesc.title;
        if(oreDesc.look == "Gold")
            ore.look = ResourceType::Gold;
        else if(oreDesc.look == "Coal")
            ore.look = ResourceType::Coal;
        else if(oreDesc.look == "Granite")
            ore.look = ResourceType::Granite;
        else
            ore.look = ResourceType::Iron;
        ore.tint = oreDesc.tint;
        ores_.push_back(ore);
    }

    // Workshops
    if(desc.workshops.size() > NUM_CUSTOM_BUILDINGS)
        throw GameDataError("At most " + std::to_string(NUM_CUSTOM_BUILDINGS) + " workshops can be defined");
    std::set<std::string> buildingNames;
    for(unsigned i = 0; i < desc.workshops.size(); ++i)
    {
        const WorkshopDesc& wsDesc = desc.workshops[i];
        const std::string context = "Workshop '" + wsDesc.name + "'";
        if(buildingFromIdentifier(wsDesc.name, true) || wsDesc.name == "Nothing9"
           || !buildingNames.insert(wsDesc.name).second)
            throw GameDataError(context + " is defined twice (or is the name of a built-in building)");
        CustomBuilding bld;
        bld.name = wsDesc.name;
        bld.title = wsDesc.title;
        bld.description = wsDesc.description;
        if(wsDesc.size == "small")
            bld.size = BuildingQuality::Hut;
        else if(wsDesc.size == "medium")
            bld.size = BuildingQuality::House;
        else if(wsDesc.size == "mine")
            bld.size = BuildingQuality::Mine;
        else
            bld.size = BuildingQuality::Castle;

        costs_[getCustomBuilding(i)] = resolveCost(wsDesc.cost, context);

        const auto look = buildingFromIdentifier(wsDesc.look);
        if(!look)
            throw GameDataError(context + ": look must be a built-in building, not '" + wsDesc.look + "'");
        bld.look = *look;
        bld.aiNearBorder = wsDesc.aiNearBorder;

        if(wsDesc.military)
        {
            // Military building: soldiers hold the land around it, no worker (the slot of the worker stays empty)
            const auto itLook = helpers::find(BUILTIN_MILITARY_BUILDINGS, bld.look);
            if(itLook == BUILTIN_MILITARY_BUILDINGS.end())
            {
                throw GameDataError(context
                                    + ": the look of a military building must be a built-in military building "
                                      "(Barracks, Guardhouse, Watchtower or Fortress), not '"
                                    + wsDesc.look + "'");
            }
            const MilitaryDesc& milDesc = *wsDesc.military;
            MilitaryValues values;
            values.soldiers = milDesc.soldiers;
            values.radius = milDesc.radius;
            values.vision = milDesc.vision.value_or(milDesc.radius + VISUALRANGE_MILITARY);
            values.coins = milDesc.coins;
            values.armor = milDesc.armor.value_or(milDesc.coins);
            values.look = static_cast<unsigned>(itLook - BUILTIN_MILITARY_BUILDINGS.begin());
            bld.military = values;
            bld.aiNearBorder = true;
            bld.workDesc.job = std::nullopt;
            bld.workDesc.producedWare = std::nullopt;
            bld.workDesc.numSpacesPerWare = 0;
            buildings_.push_back(std::move(bld));
            CustomWorker noWorker;
            noWorker.name = wsDesc.name;
            noWorker.title = wsDesc.title;
            noWorker.look = Job::Helper;
            workers_.push_back(std::move(noWorker));
            continue;
        }

        if(wsDesc.isHouse)
        {
            // Wohnhaus: kein Arbeiter (sein Platz bleibt leer), keine Produktion
            bld.isHouse = true;
            bld.workDesc.job = std::nullopt;
            bld.workDesc.producedWare = std::nullopt;
            bld.workDesc.numSpacesPerWare = 0;
            buildings_.push_back(std::move(bld));
            CustomWorker noWorker;
            noWorker.name = wsDesc.name;
            noWorker.title = wsDesc.title;
            noWorker.look = Job::Helper;
            workers_.push_back(std::move(noWorker));
            continue;
        }

        if(wsDesc.warehouseCapacity > 0)
        {
            // Warehouse: stores the wares matching the queries, no worker (the slot of the worker stays empty)
            for(const TagQuery& query : wsDesc.warehouseWares)
            {
                const std::vector<GoodType> matching = FindWares(query);
                if(matching.empty())
                    throw GameDataError(context + ": warehouse wares " + joinTags(query) + " matches no ware");
                for(const GoodType good : matching)
                {
                    if(!helpers::contains(bld.warehouseWares, good))
                        bld.warehouseWares.push_back(good);
                }
            }
            warehouseCapacity_[getCustomBuilding(i)] = wsDesc.warehouseCapacity;
            bld.workDesc.job = std::nullopt;
            bld.workDesc.producedWare = std::nullopt;
            bld.workDesc.numSpacesPerWare = 0;
            buildings_.push_back(std::move(bld));
            CustomWorker noWorker;
            noWorker.name = wsDesc.name;
            noWorker.title = wsDesc.title;
            noWorker.look = Job::Helper;
            workers_.push_back(std::move(noWorker));
            continue;
        }

        // Worker
        CustomWorker worker;
        worker.name = wsDesc.name;
        worker.title = wsDesc.worker.title;
        const auto workerLook = jobFromIdentifier(wsDesc.worker.look);
        if(!workerLook)
            throw GameDataError(context + ": the look of the worker must be a built-in job (e.g. \"Carpenter\"), not '"
                                + wsDesc.worker.look + "'");
        worker.look = *workerLook;

        if(wsDesc.libraryCapacity > 0)
        {
            // Library: takes all knowledge media, produces nothing
            bld.libraryCapacity = wsDesc.libraryCapacity;
            if(knowledgeMedia_.empty())
                throw GameDataError(context + ": a library needs knowledge media (wares with knowledge in wares.lua)");
            bld.workDesc.job = getCustomJob(i);
            bld.workDesc.producedWare = std::nullopt;
            bld.workDesc.numSpacesPerWare = 0;
            buildings_.push_back(std::move(bld));
            workers_.push_back(std::move(worker));
            continue;
        }

        // Kartenobjekt oder Erz: eins für alle Gruppen oder je Gruppe ihr eigenes (WorkshopDesc prüft, dass es genau
        // eine der beiden Angaben gibt)
        const auto getSources = [&](const std::string& common, std::string RecipeDesc::*const own) {
            std::vector<std::string> names;
            for(const RecipeDesc& recipe : wsDesc.recipes)
                names.push_back(common.empty() ? recipe.*own : common);
            if(names.empty())
                names.push_back(common);
            return names;
        };
        const bool hasOwnSources =
          !wsDesc.recipes.empty()
          && (!wsDesc.recipes.front().object.empty() || !wsDesc.recipes.front().resource.empty());
        if(wsDesc.IsCollector())
        {
            bool takesHosts = false;
            for(const std::string& name : getSources(wsDesc.collectObject, &RecipeDesc::object))
            {
                const auto objIdx = FindCollectable(name);
                if(!objIdx)
                    throw GameDataError(context + ": unknown map object '" + name
                                        + "' to collect (\"stones\" or one of rttr:AddMapObject)");
                bld.collectObjects.push_back(*objIdx);
                const CustomMapObject* object = GetMapObject(*objIdx);
                takesHosts |= !object || !object->guest;
            }
            bld.collectRadius = wsDesc.collectRadius;
            // Wer Gäste sammelt, nimmt keine Wirte weg
            bld.spare = resolveSpare(wsDesc.collectSpare, takesHosts, context);
        }
        if(wsDesc.IsPlanter())
        {
            for(const std::string& name : getSources(wsDesc.plantObject, &RecipeDesc::object))
            {
                const auto objIdx = FindMapObject(name);
                if(!objIdx)
                    throw GameDataError(context + ": unknown map object '" + name
                                        + "' to plant (define it with rttr:AddMapObject)");
                if(!mapObjects_[*objIdx].CanBePlanted())
                    throw GameDataError(context + ": the map object '" + name
                                        + "' can not be planted (it needs growTime in rttr:AddMapObject)");
                // Beim Ernten sagt das Feld, zu welcher Gruppe es gehört
                if(hasOwnSources && helpers::contains(bld.plantObjects, *objIdx))
                    throw GameDataError(context + ": two recipes plant the map object '" + name + "'");
                bld.plantObjects.push_back(*objIdx);
            }
            bld.plantRadius = wsDesc.plantRadius;
            if(hasOwnSources)
            {
                for(const RecipeDesc& recipe : wsDesc.recipes)
                    bld.plantWildOnly.push_back(recipe.wildOnly);
            }
        }
        if(wsDesc.IsMine())
        {
            for(const std::string& name : getSources(wsDesc.mineResource, &RecipeDesc::resource))
            {
                const auto ore = FindMineResource(name);
                if(!ore)
                {
                    throw GameDataError(context + ": unknown ore '" + name
                                        + "' to mine (Granite, Coal, Iron, Gold or one of rttr:AddOre)");
                }
                bld.mineResources.push_back(*ore);
            }
        }

        // Ein Sammler hat genau ein Produkt, auch mit Eingängen (z.B. Eimer für den Asphaltsee)
        if(bld.IsCollector() && wsDesc.inheritProperties)
            throw GameDataError(context + ": a collector has exactly one product (no inheritProperties)");

        // Inputs: a place for all wares of the tag query each
        bld.workDesc.inputs = resolveInputs(wsDesc.inputs, wsDesc.storage, context);
        const bool hasOutput = !wsDesc.outputs.empty() || !wsDesc.recipes.empty();
        if(!wsDesc.recipes.empty())
        {
            resolveRecipes(bld, bld.workDesc.inputs, wsDesc.recipes, wsDesc.storage,
                           (bld.IsCollector() || bld.IsPlanter()) && !hasOwnSources, Prey::None, desc, context);
        } else if(!hasOutput)
        {
            // Plantation that only plants (like the forester)
            if(wsDesc.inheritProperties)
                throw GameDataError(context + ": inheritProperties needs outputs");
        } else
        {
            resolveProducts(bld, wsDesc.outputs, wsDesc.outputSteps, wsDesc.outputTechs, wsDesc.inheritProperties,
                            bld.workDesc.inputs, bld.IsCollector() || bld.IsPlanter() || bld.IsMine(), desc, context);
        }

        if(wsDesc.capture)
            applyCapture(bld, bld.workDesc, wsDesc.recipes, *wsDesc.capture, context);

        bld.workDesc.job = getCustomJob(i);
        if(!hasOutput)
            bld.workDesc.producedWare = std::nullopt;
        else
            bld.workDesc.producedWare = bld.GetProduct(std::nullopt);
        bld.workDesc.useOneWareEach = true;
        outputRatios_[getCustomBuilding(i)] = static_cast<uint16_t>(wsDesc.outputRatio);
        bld.workGFs = wsDesc.workTime;
        bld.waitGFs = wsDesc.waitTime;
        bld.waitAfterGFs = wsDesc.waitAfterTime;

        buildings_.push_back(std::move(bld));
        workers_.push_back(std::move(worker));
    }

    applyBuiltinBuildings(desc);
    applyFertilizer(desc);
    if(desc.fishGrounds)
        fishRegrowGFs_ = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(desc.fishGrounds->regrow)));
    applyRecruitment(desc);
    initMilitary();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(IsUsed(bld) && HarvestsPlants(bld))
            plantations_.push_back(bld);
        const LuaWork* work = GetLuaWork(bld);
        if(!work || !work->IsPlanter())
            continue;
        for(const unsigned plant : work->plantObjects)
            mapObjects_[plant].isFieldPlant = true;
    }
    if(desc.plantGrowth)
    {
        minPlantYield_ = desc.plantGrowth->minYield;
        numBestFields_ = desc.plantGrowth->bestFields;
    }

    // Construction costs of built-in buildings: boards and stones unless set in lua. The tags "Boards" and "Stones"
    // also match new wares with them as tag
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!isCustomBuilding(bld))
            costs_[bld] = makeBuiltinCost(bld);
    }
    for(const auto& entry : desc.buildingCosts)
    {
        const std::string context = "Construction costs of building '" + entry.first + "'";
        const auto bld = buildingFromIdentifier(entry.first);
        if(!bld || !BuildingProperties::IsValid(*bld) || *bld == BuildingType::Headquarters)
            throw GameDataError(context + ": not a built-in building (workshops get them in rttr:AddWorkshop)");
        if(*bld == BuildingType::HarborBuilding)
            throw GameDataError(context + ": the harbor always costs boards and stones (expeditions carry them)");
        costs_[*bld] = resolveCost(entry.second, context);
    }

    // Capacity of the warehouses
    for(const auto& entry : desc.warehouseCapacity)
    {
        const auto bld = FindBuilding(entry.first, true);
        if(!bld || !BuildingProperties::IsWareHouse(*bld))
            throw GameDataError("Capacity of the warehouses: '" + entry.first
                                + "' is no warehouse (Headquarters, Storehouse, HarborBuilding)");
        warehouseCapacity_[*bld] = entry.second;
    }
    resolveMediaFactors(desc);
    flagWorkLimit_ = desc.flagWorkLimit;
    const auto toGFs = [](const unsigned seconds) {
        return static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(seconds)));
    };
    transport_.capacity = desc.transport.capacity;
    transport_.maxDistance = desc.transport.maxDistance;
    transport_.porterDistance = desc.transport.porterDistance;
    transport_.fullFlag = desc.transport.fullFlag;
    transport_.detour = desc.transport.detour;
    transport_.helpSpeed = desc.transport.helpSpeed;
    transport_.collectDelay = toGFs(desc.transport.collectDelay);
    transport_.hireDelay = toGFs(desc.transport.hireDelay);
    transport_.lossLimit = toGFs(desc.transport.lossLimit);
    transport_.assistDelay = toGFs(desc.transport.assistDelay);
    transport_.urgentDelay = toGFs(desc.transport.urgentDelay);
    applyTransport(desc);
    applyPopulation(desc);
    applyStartWares(desc);
    for(unsigned i = 0; i < desc.workshops.size(); ++i)
        numPorters_[getCustomBuilding(i)] = desc.workshops[i].porters;
    for(const BuiltinBuildingDesc& bldDesc : desc.builtinBuildings)
    {
        if(!bldDesc.porters)
            continue;
        const auto bld = FindBuilding(bldDesc.name, true);
        if(!bld || !(BuildingProperties::IsWareHouse(*bld) || BuildingProperties::IsUsual(*bld)))
            throw GameDataError("Building '" + bldDesc.name + "': only warehouses and workshops have porters");
        numPorters_[*bld] = bldDesc.porters;
    }

    // Output ratio of built-in buildings (workshops have it in rttr:AddWorkshop)
    for(const auto& entry : desc.buildingOutputRatios)
    {
        const auto bld = buildingFromIdentifier(entry.first);
        if(!bld || !BuildingProperties::IsUsual(*bld) || !BUILTIN_BLD_WORK_DESC[static_cast<unsigned>(*bld)].job)
        {
            throw GameDataError("Output ratio of building '" + entry.first
                                + "': not a built-in building with a worker (workshops get it in rttr:AddWorkshop)");
        }
        outputRatios_[*bld] = static_cast<uint16_t>(entry.second);
    }

    toolReorderPercent_ = desc.toolReorderPercent;
    // Tool reform: materials, tools and the tools of the buildings
    if(desc.toolMaterials.empty())
    {
        if(!desc.tools.empty() || !desc.buildingTools.empty())
            throw GameDataError("Tools need tool materials (rttr:AddToolMaterial)");
        for(const WorkshopDesc& wsDesc : desc.workshops)
        {
            if(wsDesc.tools)
                throw GameDataError("Workshop '" + wsDesc.name + "': tools need tool materials (rttr:AddToolMaterial)");
        }
        return;
    }
    for(const ToolMaterialDesc& materialDesc : desc.toolMaterials)
    {
        ToolMaterial material;
        material.name = materialDesc.name;
        material.title = materialDesc.title;
        toolMaterials_.push_back(std::move(material));
    }
    for(const ToolDesc& toolDesc : desc.tools)
    {
        const std::string context = "Tool '" + toolDesc.ware + "'";
        const auto good = FindGood(toolDesc.ware);
        if(!good)
            throw GameDataError(context + ": unknown ware");
        const auto itMaterial =
          helpers::find_if(toolMaterials_, [&](const ToolMaterial& mat) { return mat.name == toolDesc.material; });
        if(itMaterial == toolMaterials_.end())
            throw GameDataError(context + ": unknown material '" + toolDesc.material
                                + "' (define it with rttr:AddToolMaterial)");
        ToolInfo tool;
        tool.material = static_cast<unsigned>(itMaterial - toolMaterials_.begin());
        tool.durability = toolDesc.durability;
        tool.speed = toolDesc.speed;
        tool.outputRatio = toolDesc.outputRatio;
        tool.inputRatio = toolDesc.inputRatio;
        if(toolDesc.fuel)
            tool.fuel = MakeFuel(*toolDesc.fuel, 1, context);
        const auto resolveTagBonuses = [&](const std::vector<std::pair<std::string, int>>& byTag,
                                           const std::string& field) {
            std::vector<ToolInfo::TagBonus> result;
            for(const auto& entry : byTag)
            {
                ToolInfo::TagBonus bonus;
                bonus.wares = FindWares(TagQuery{entry.first});
                if(bonus.wares.empty())
                    throw GameDataError(context + ", " + field + ": no ware has the tag '" + entry.first + "'");
                std::sort(bonus.wares.begin(), bonus.wares.end());
                bonus.bonus = entry.second;
                result.push_back(std::move(bonus));
            }
            return result;
        };
        tool.outputRatioByTag = resolveTagBonuses(toolDesc.outputRatioByTag, "outputRatio");
        tool.inputRatioByTag = resolveTagBonuses(toolDesc.inputRatioByTag, "inputRatio");
        tools_[*good] = tool;
    }
    const auto resolveTools = [this](const BuildingToolsDesc& toolsDesc, const std::string& context) {
        BuildingTools result;
        result.baseSpeed = toolsDesc.baseSpeed;
        for(const TagQuery& query : toolsDesc.tools)
        {
            BuildingTools::Slot slot;
            slot.query = query;
            for(const GoodType good : FindWares(query))
            {
                if(tools_[good])
                    slot.wares.push_back(good);
            }
            if(slot.wares.empty())
                throw GameDataError(context + ": no tool (rttr:AddTool) matches '" + query.front() + "'");
            // Ein Werkzeug darf in mehrere Plätze passen (Bone Wedge: Hammer und Knife), jeder Platz bekommt dann sein
            // eigenes Stück. Zwei Plätze für dieselbe Werkzeugart sind ein Fehler
            const auto isPartOf = [](const std::vector<GoodType>& part, const std::vector<GoodType>& whole) {
                return std::all_of(part.begin(), part.end(),
                                   [&](const GoodType good) { return helpers::contains(whole, good); });
            };
            for(const BuildingTools::Slot& other : result.slots)
            {
                if(isPartOf(slot.wares, other.wares) || isPartOf(other.wares, slot.wares))
                {
                    throw GameDataError(context + ": its tool entries '" + query.front() + "' and '"
                                        + other.query.front() + "' are for the same tools");
                }
            }
            result.slots.push_back(std::move(slot));
        }
        return result;
    };
    // Default of built-in buildings: The tool of the worker and no work without it. Workers without a tool and
    // workshops without tools work as before (full speed)
    const auto makeDefaultTools = [this](const GoodType workerTool) {
        BuildingToolsDesc toolsDesc;
        if(workerTool != GoodType::Nothing && tools_[workerTool])
            toolsDesc.tools.push_back(TagQuery{getIdentifierOf(workerTool)});
        else
            toolsDesc.baseSpeed = 100;
        return toolsDesc;
    };
    std::set<BuildingType> definedBuildings;
    for(const auto& entry : desc.buildingTools)
    {
        const std::string context = "Tools of building '" + entry.first + "'";
        const auto bld = buildingFromIdentifier(entry.first);
        if(!bld || !BuildingProperties::IsUsual(*bld) || !BUILTIN_BLD_WORK_DESC[static_cast<unsigned>(*bld)].job)
            throw GameDataError(context
                                + ": not a built-in building with a worker (workshops get their tools in "
                                  "rttr:AddWorkshop)");
        buildingTools_[*bld] = resolveTools(entry.second, context);
        definedBuildings.insert(*bld);
    }
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(isCustomBuilding(bld) || definedBuildings.count(bld) || !BuildingProperties::IsUsual(bld))
            continue;
        const auto job = BUILTIN_BLD_WORK_DESC[static_cast<unsigned>(bld)].job;
        if(!job || isCustomJob(*job))
            continue;
        const auto workerTool = JOB_CONSTS[*job].tool;
        // The scout of the lookout tower is still recruited with his tool
        const bool usesTool = workerTool && !helpers::contains(TOOL_RECRUITED_JOBS, *job);
        buildingTools_[bld] = resolveTools(makeDefaultTools(usesTool ? *workerTool : GoodType::Nothing),
                                           std::string("Tools of building '") + getIdentifier(bld) + "'");
    }
    for(unsigned i = 0; i < buildings_.size(); ++i)
    {
        const WorkshopDesc& wsDesc = desc.workshops[i];
        buildingTools_[getCustomBuilding(i)] = resolveTools(
          wsDesc.tools ? *wsDesc.tools : makeDefaultTools(GoodType::Nothing), "Workshop '" + wsDesc.name + "'");
    }
}

unsigned Need::GetGives(const GoodType ware) const
{
    const auto it = helpers::find_if(satisfiers, [ware](const Satisfier& entry) { return entry.ware == ware; });
    return it == satisfiers.end() ? 0u : it->gives;
}

int Need::GetSlots(const GoodType ware) const
{
    const auto it = helpers::find_if(satisfiers, [ware](const Satisfier& entry) { return entry.ware == ware; });
    return it == satisfiers.end() ? 0 : it->slots;
}

unsigned Need::GetAmountAt(const MeasureValues& values) const
{
    const int factor = combineEffects(effects, EffectKind::Consumption, values);
    return (amount * static_cast<unsigned>(std::max(0, factor)) + 5u) / 10u;
}

int Need::GetNeededSlots(const MeasureValues& values) const
{
    return std::max(Curve::ONE / 10, combineEffects(effects, EffectKind::Slots, values));
}

int Need::GetPopulationFactor(const unsigned fulfilment) const
{
    MeasureValues values = makeGoodMeasures();
    values[Measure::Fulfilment] = static_cast<int>(fulfilment);
    return combineEffects(effects, EffectKind::Population, values);
}

bool Need::IsDeadly() const
{
    MeasureValues values = makeGoodMeasures();
    values[Measure::Fulfilment] = 0;
    for(int temperature = 0; temperature <= 100; temperature += 10)
    {
        values[Measure::Temperature] = temperature;
        if(combineEffects(effects, EffectKind::Population, values) < Curve::ONE)
            return true;
    }
    return false;
}

unsigned getMeanGives(const Need& need, const std::function<int64_t(GoodType)>& supplyOf)
{
    int64_t sum = 0, supply = 0, simpleSum = 0;
    for(const Need::Satisfier& entry : need.satisfiers)
    {
        const int64_t amount = std::max<int64_t>(0, supplyOf(entry.ware));
        sum += amount * static_cast<int64_t>(entry.gives);
        supply += amount;
        simpleSum += static_cast<int64_t>(entry.gives);
    }
    const int64_t mean = supply > 0 ? sum / supply : simpleSum / static_cast<int64_t>(need.satisfiers.size());
    return static_cast<unsigned>(std::max<int64_t>(1, mean));
}

int Effect::GetPoints(const MeasureValues& values) const
{
    const int points = Get(values) * static_cast<int>(bonus);
    return (points + (points >= 0 ? Curve::ONE / 2 : -Curve::ONE / 2)) / Curve::ONE;
}

int combineEffects(const std::vector<Effect>& effects, const EffectKind kind, const MeasureValues& values)
{
    int64_t result = EffectDesc::GetNeutral(kind);
    for(const Effect& effect : effects)
    {
        if(effect.kind != kind)
            continue;
        if(kind == EffectKind::Satisfaction)
            result += effect.GetPoints(values);
        else
            result = (result * effect.Get(values) + Curve::ONE / 2) / Curve::ONE;
    }
    return static_cast<int>(result);
}

MeasureValues makeGoodMeasures()
{
    MeasureValues values;
    values[Measure::Fulfilment] = values[Measure::Satisfaction] = 100;
    values[Measure::Temperature] = values[Measure::Humidity] = 50;
    return values;
}

unsigned PopulationRules::GetWorkSpeed(const unsigned satisfaction) const
{
    MeasureValues values = makeGoodMeasures();
    values[Measure::Satisfaction] = static_cast<int>(satisfaction);
    return static_cast<unsigned>(std::max(0, combineEffects(effects, EffectKind::WorkSpeed, values) + 5)) / 10u;
}

unsigned PopulationRules::GetWorkShare() const
{
    /// So lange dauern die Wege einer Pause im Mittel: zusammen 60 Knoten
    constexpr unsigned WAY_GFS = 1200;
    return workGFs * 100u / (workGFs + restGFs + WAY_GFS);
}

bool Estate::Allows(const std::string& jobGroup) const
{
    return !jobs || jobGroup.empty() || helpers::contains(*jobs, jobGroup);
}

bool Content::IsHouse(const BuildingType bld) const
{
    const CustomBuilding* building = GetBuilding(bld);
    return building && building->isHouse;
}

void Content::applyPopulation(const WorldDescription& desc)
{
    const auto findIndex = [](const auto& list, const std::string& name) -> std::optional<unsigned> {
        for(unsigned i = 0; i < list.size(); ++i)
        {
            if(list[i].name == name)
                return i;
        }
        return std::nullopt;
    };
    // Effekte: Was der Wert bedeutet und welche Werte erlaubt sind, sagt rttr:AddEffect
    const auto makeEffect = [](const EffectDesc& effectDesc, EffectUse use, const std::string& context) {
        const auto [minValue, maxValue] = EffectDesc::GetRange(effectDesc.kind);
        for(const auto& [measure, curve] : use.curves)
        {
            // Mehrere Kurven werden malgenommen: Jede für sich muss passen
            if(curve.GetMin() < std::lround(minValue * Curve::ONE)
               || curve.GetMax() > std::lround(maxValue * Curve::ONE))
            {
                std::ostringstream msg;
                msg << context << ", effect '" << effectDesc.name << "': the results must be in [" << minValue << ", "
                    << maxValue << "]";
                throw GameDataError(msg.str());
            }
        }
        Effect effect;
        effect.kind = effectDesc.kind;
        effect.title = effectDesc.title;
        effect.bonus = effectDesc.bonus;
        effect.use = std::move(use);
        return effect;
    };
    const auto resolveEffects = [&](const std::vector<EffectUse>& uses, const std::string& context) {
        std::vector<Effect> result;
        for(const EffectUse& use : uses)
        {
            const auto idx = findIndex(desc.effects, use.effect);
            if(!idx)
                throw GameDataError(context + ": unknown effect '" + use.effect + "' (rttr:AddEffect)");
            result.push_back(makeEffect(desc.effects[*idx], use, context));
        }
        return result;
    };
    // Werte der Waren für die Bedürfnisse: Ware -> Tag -> Werte
    helpers::EnumArray<const std::map<std::string, NeedValue>*, GoodType> needValues{};
    for(const auto& entry : desc.builtinWares)
    {
        if(const auto good = goodFromIdentifier(entry.first))
            needValues[*good] = &entry.second.needValues;
    }
    for(unsigned i = 0; i < desc.wares.size(); ++i)
        needValues[getCustomGood(i)] = &desc.wares[i].needValues;
    std::set<std::string> usedTags;
    for(const NeedDesc& needDesc : desc.needs)
    {
        const std::string context = "Need '" + needDesc.name + "'";
        Need need;
        need.name = needDesc.name;
        need.title = needDesc.title;
        for(const TagQuery& tags : needDesc.wares)
        {
            const std::vector<GoodType> wares = FindWares(tags);
            if(wares.empty())
                throw GameDataError(context + ": wares " + joinTags(tags) + " matches no ware");
            usedTags.insert(tags.begin(), tags.end());
            for(const GoodType ware : wares)
            {
                // Der erste Eintrag, der zu ihr passt, gilt
                if(need.GetGives(ware) > 0)
                    continue;
                NeedValue value;
                for(const std::string& tag : tags)
                {
                    const auto* values = needValues[ware];
                    const auto it = values ? values->find(tag) : std::map<std::string, NeedValue>::const_iterator{};
                    if(values && it != values->end())
                    {
                        value = it->second;
                        break;
                    }
                }
                need.satisfiers.push_back({ware, value.gives, value.slots});
                need.wares.push_back(ware);
            }
        }
        std::sort(need.wares.begin(), need.wares.end());
        need.amount = needDesc.amount;
        need.weight = needDesc.weight;
        need.drink = needDesc.drink;
        need.bring = needDesc.bring > 0 ? needDesc.bring : needDesc.drink;
        if(!needDesc.returns.empty())
        {
            const auto good = FindGood(needDesc.returns);
            if(!good)
                throw GameDataError(context + ": unknown ware '" + needDesc.returns + "' in returns");
            need.returns = *good;
            need.returnAmount = needDesc.returnAmount;
        }
        need.priceRise = needDesc.priceRise;
        need.deathText = needDesc.deathText;
        need.effects = resolveEffects(needDesc.effects, context);
        // Effekte mit default gelten auch für Bedürfnisse, die sie nicht nennen
        for(const EffectDesc& effect : desc.effects)
        {
            if(effect.defaultValue && !helpers::contains_if(needDesc.effects, [&effect](const EffectUse& use) {
                   return use.effect == effect.name;
               }))
            {
                EffectUse use;
                use.effect = effect.name;
                use.curves.emplace_back(Measure::Fulfilment, Curve(*effect.defaultValue));
                need.effects.push_back(makeEffect(effect, std::move(use), context));
            }
        }
        needs_.push_back(std::move(need));
    }
    // Ein Wert an einem Tag, den kein Bedürfnis nutzt, ist meist ein Tippfehler
    if(!needs_.empty())
    {
        for(const auto good : helpers::enumRange<GoodType>())
        {
            for(const auto& entry : needValues[good] ? *needValues[good] : std::map<std::string, NeedValue>{})
            {
                if(!usedTags.count(entry.first))
                {
                    throw GameDataError("Ware '" + getIdentifier(good) + "': no need (rttr:AddNeed) uses the kind '"
                                        + entry.first + "', so gives and slots have no effect there");
                }
            }
        }
    }
    for(const EstateDesc& estateDesc : desc.estates)
    {
        Estate estate;
        estate.name = estateDesc.name;
        estate.title = estateDesc.title;
        estate.rank = estateDesc.rank == "upper"  ? Rank::Upper :
                      estateDesc.rank == "middle" ? Rank::Middle :
                                                    Rank::Lower;
        estate.share = estateDesc.share;
        for(const std::string& name : estateDesc.needs)
        {
            const auto need = findIndex(needs_, name);
            if(!need)
                throw GameDataError("Estate '" + estate.name + "': unknown need '" + name + "' (rttr:AddNeed)");
            estate.needs.push_back(*need);
        }
        if(!estateDesc.jobs.empty())
            estate.jobs = estateDesc.jobs;
        estates_.push_back(std::move(estate));
    }

    // Behausungen und Berufsgruppen der Gebäude
    const auto apply = [&](const BuildingType bld, const std::string& context,
                           const std::optional<DwellingDesc>& dwelling, const std::string& jobGroup) {
        jobGroups_[bld] = jobGroup;
        if(!dwelling)
            return;
        const auto estate = findIndex(estates_, dwelling->estate);
        if(!estate)
            throw GameDataError(context + ": unknown estate '" + dwelling->estate + "' in dwelling (rttr:AddEstate)");
        // Sonst könnte dort niemand arbeiten, der dort wohnt
        if(!estates_[*estate].Allows(jobGroup))
        {
            throw GameDataError(context + ": the estate '" + dwelling->estate + "' living here may not do the jobs '"
                                + jobGroup + "'");
        }
        dwellings_[bld] = DwellingInfo{dwelling->beds.value_or(0u), *estate};
    };
    for(unsigned i = 0; i < desc.workshops.size(); ++i)
    {
        const WorkshopDesc& workshop = desc.workshops[i];
        apply(getCustomBuilding(i), "Workshop '" + workshop.name + "'", workshop.dwelling, workshop.jobGroup);
    }
    for(const BuiltinBuildingDesc& bldDesc : desc.builtinBuildings)
    {
        if(const auto bld = FindBuilding(bldDesc.name, true))
            apply(*bld, "Building '" + bldDesc.name + "' (rttr:SetBuilding)", bldDesc.dwelling, bldDesc.jobGroup);
    }

    if(!desc.population)
    {
        if(!needs_.empty() || !estates_.empty())
            throw GameDataError("Needs and estates have no effect without rttr:SetPopulation");
        return;
    }
    if(estates_.empty())
        throw GameDataError("rttr:SetPopulation needs at least one estate (rttr:AddEstate)");
    if(!dwellings_[BuildingType::Headquarters])
    {
        throw GameDataError("rttr:SetPopulation: the first settlers live in the headquarters, it needs dwelling "
                            "(rttr:SetBuilding{ name = \"Headquarters\", dwelling = { estate = ... } })");
    }
    // Jede Berufsgruppe braucht jemanden, der sie ausüben darf
    std::vector<std::string> groups = {JOB_GROUP_LABOUR, JOB_GROUP_LEARNING, JOB_GROUP_ARMS};
    for(const auto bld : helpers::enumRange<BuildingType>())
        groups.push_back(jobGroups_[bld]);
    for(const std::string& group : groups)
    {
        if(!helpers::contains_if(estates_, [&group](const Estate& estate) { return estate.Allows(group); }))
            throw GameDataError("Job group '" + group + "': no estate may do these jobs (jobs in rttr:AddEstate)");
    }
    PopulationRules rules;
    rules.urgency = desc.population->urgency;
    rules.workGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::minutes(desc.population->workMinutes)));
    rules.restGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(desc.population->restTime)));
    rules.maxErrands = desc.population->maxErrands;
    rules.releaseGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(desc.population->releaseTime)));
    rules.homeMinutes = desc.population->homeMinutes;
    rules.fetchDistance = desc.population->fetchDistance;
    rules.drinkGFs = static_cast<unsigned>(duration_to_gfs(std::chrono::seconds(desc.population->drinkTime)));
    rules.start = desc.population->start;
    rules.soldierShare = desc.population->soldierShare;
    if(!desc.population->soldiers.empty())
    {
        rules.soldierEstate = findIndex(estates_, desc.population->soldiers);
        if(!rules.soldierEstate)
            throw GameDataError("Population (rttr:SetPopulation): unknown estate '" + desc.population->soldiers
                                + "' in soldiers (rttr:AddEstate)");
    }
    rules.effects = resolveEffects(desc.population->effects, "Population (rttr:SetPopulation)");
    for(const Effect& effect : rules.effects)
    {
        const auto usesFulfilment = [](const EffectUse::Curves& curves) {
            return helpers::contains_if(curves, [](const auto& entry) {
                return entry.first == Measure::Fulfilment && entry.second.GetMin() != entry.second.GetMax();
            });
        };
        if(effect.kind == EffectKind::Consumption || effect.kind == EffectKind::Slots
           || usesFulfilment(effect.use.curves) || usesFulfilment(effect.use.strength))
        {
            throw GameDataError("Population (rttr:SetPopulation), effect '" + effect.use.effect
                                + "': consumption, slots and fulfilment belong to a need (rttr:AddNeed)");
        }
    }
    population_ = rules;
}

void Content::applyStartWares(const WorldDescription& desc)
{
    if(!desc.startWares)
        return;
    const auto findJob = [this](const std::string& identifier) -> std::optional<Job> {
        for(const auto job : helpers::enumRange<Job>())
        {
            const CustomWorker* custom = isCustomJob(job) ? GetWorker(job) : nullptr;
            if(isCustomJob(job) ? custom && custom->name == identifier : getIdentifier(job) == identifier)
                return job;
        }
        return std::nullopt;
    };
    for(const auto level : helpers::enumRange<StartWares>())
    {
        const auto& levelDesc = desc.startWares->levels[static_cast<unsigned>(level)];
        if(!levelDesc)
            continue;
        GoodsAndPeopleCounts inventory;
        for(const auto& [name, amount] : levelDesc->wares)
        {
            const std::optional<GoodType> good = FindGood(name);
            if(!good || *good == GoodType::Nothing)
                throw GameDataError("Start wares (rttr:SetStartWares): there is no ware '" + name + "'");
            inventory[*good] = amount;
        }
        for(const auto& [name, amount] : levelDesc->people)
        {
            const std::optional<Job> job = findJob(name);
            if(!job)
                throw GameDataError("Start wares (rttr:SetStartWares): there is no job '" + name + "'");
            inventory[*job] = amount;
        }
        startInventories_[level] = inventory;
    }
}

void Content::applyTransport(const WorldDescription& desc)
{
    // Volumen: erst volume an der Ware, dann der erste passende Eintrag aus rttr:SetVolumes, dann der Wert für
    // Werkzeuge, sonst der Standard
    const WareVolumesDesc volumes = desc.wareVolumes ? *desc.wareVolumes : WareVolumesDesc();
    for(const auto& entry : volumes.entries)
    {
        if(FindWares(entry.first).empty())
            throw GameDataError("rttr:SetVolumes: no ware has the tags of the entry '" + entry.first.front() + "'");
    }
    const auto setVolume = [this](const GoodType good, const std::optional<unsigned>& volume, const bool walks) {
        if(volume)
            volumes_[good] = *volume;
        walks_[good] = walks;
    };
    std::fill(volumes_.begin(), volumes_.end(), volumes.defaultVolume);
    if(volumes.tools)
    {
        for(const ToolDesc& tool : desc.tools)
        {
            if(const auto good = FindGood(tool.ware))
                volumes_[*good] = *volumes.tools;
        }
    }
    for(const GoodType good : GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        const auto itEntry =
          helpers::find_if(volumes.entries, [&](const auto& entry) { return Matches(good, entry.first); });
        if(itEntry != volumes.entries.end())
            volumes_[good] = itEntry->second;
    }
    for(unsigned i = 0; i < desc.wares.size(); ++i)
        setVolume(getCustomGood(i), desc.wares[i].volume, desc.wares[i].walks);
    for(const auto& entry : desc.builtinWares)
    {
        const auto good = goodFromIdentifier(entry.first);
        RTTR_Assert(good);
        setVolume(*good, entry.second.volume, entry.second.walks);
    }

    for(const TransportGearDesc& gearDesc : desc.transportGear)
    {
        const std::string context = "Transport gear '" + gearDesc.ware + "'";
        const auto good = FindGood(gearDesc.ware);
        if(!good)
            throw GameDataError(context + ": unknown ware");
        // Sonst könnte niemand das erste Stück holen. Ein Esel läuft am Strick mit
        if(volumes_[*good] > transport_.capacity && !walks_[*good])
            throw GameDataError(context
                                + ": its volume must not be higher than the capacity of a person "
                                  "(rttr:SetTransport), otherwise nobody could fetch the first one");
        TransportGear gear;
        gear.ware = *good;
        gear.durability = gearDesc.durability;
        GearMode mode;
        mode.capacity = gearDesc.capacity;
        mode.speed = gearDesc.speed;
        if(gearDesc.fuel)
            mode.fuels.push_back(MakeFuel(*gearDesc.fuel, GetLongestTrip(true), context));
        if(mode.capacity > 0)
            gear.modes.push_back(mode);
        if(gearDesc.pull)
        {
            mode.capacity = gearDesc.pull->capacity;
            mode.speed = gearDesc.pull->speed;
            mode.pulls = true;
            if(gearDesc.pull->fuel)
                mode.fuels.push_back(MakeFuel(*gearDesc.pull->fuel, GetLongestTrip(true), context + ", pull"));
            if(mode.fuels.size() == 2u && mode.fuels[0].kind == mode.fuels[1].kind)
                throw GameDataError(context + ": fuel and the fuel of pull must be different wares");
            gear.modes.push_back(mode);
        }
        gear.isDonkey = gearDesc.animal == "Donkey";
        gear.tint = gearDesc.tint;
        transportGear_.push_back(gear);
    }
    std::stable_sort(
      transportGear_.begin(), transportGear_.end(),
      [](const TransportGear& lhs, const TransportGear& rhs) { return lhs.GetCapacity() < rhs.GetCapacity(); });
    // Baumaterial muss jeder ohne Transportmittel tragen können, sonst käme ein Spieler ohne sie nicht mehr weiter
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        for(const CostEntry& entry : costs_[bld])
        {
            for(const GoodType good : entry.wares)
            {
                if(good != GoodType::Nothing && volumes_[good] > transport_.capacity)
                    throw GameDataError("Construction material '" + getIdentifierOf(good)
                                        + "': its volume must not be higher than the capacity of a person "
                                          "(rttr:SetTransport)");
            }
        }
    }
}

Fuel Content::MakeFuel(const FuelDesc& desc, const unsigned longest, const std::string& context)
{
    /// Mehr Waren auf einmal passen in kein Gebäude
    constexpr unsigned MAX_WARES = 20;
    std::vector<GoodType> wares = FindWares(desc.tags);
    helpers::erase(wares, GoodType::Nothing);
    if(wares.empty())
        throw GameDataError(context + ", fuel: no ware has the tags");
    std::sort(wares.begin(), wares.end());
    Fuel result;
    result.amount = desc.amount;
    result.per = desc.per;
    if(result.GetParts(longest) > static_cast<uint64_t>(MAX_WARES) * Fuel::WARE_PARTS)
        throw GameDataError(context + ", fuel: it needs more than " + std::to_string(MAX_WARES) + " wares for "
                            + std::to_string(longest) + (longest == 1u ? " work step" : " nodes (the longest trip)"));
    const auto it = std::find(fuelKinds_.begin(), fuelKinds_.end(), wares);
    result.kind = static_cast<unsigned>(it - fuelKinds_.begin());
    if(it == fuelKinds_.end())
        fuelKinds_.push_back(std::move(wares));
    return result;
}

unsigned TransportGear::GetCapacity() const
{
    unsigned result = 0;
    for(const GearMode& mode : modes)
        result = std::max(result, mode.capacity);
    return result;
}

std::vector<TransportGear::FuelUse> TransportGear::GetFuels() const
{
    std::vector<FuelUse> result;
    for(const GearMode& mode : modes)
    {
        for(const Fuel& fuel : mode.fuels)
        {
            if(helpers::contains_if(result, [&fuel](const FuelUse& use) { return use.fuel.kind == fuel.kind; }))
                continue;
            const bool isOptional = helpers::contains_if(modes, [&fuel](const GearMode& other) {
                return !helpers::contains_if(other.fuels,
                                             [&fuel](const Fuel& entry) { return entry.kind == fuel.kind; });
            });
            result.push_back({fuel, isOptional});
        }
    }
    return result;
}

const TransportGear* Content::GetTransportGear(const GoodType good) const
{
    const auto it = helpers::find_if(transportGear_, [good](const TransportGear& gear) { return gear.ware == good; });
    return it == transportGear_.end() ? nullptr : &*it;
}

unsigned Content::GetGearReorderNodes(const GoodType gear) const
{
    const TransportGear* info = GetTransportGear(gear);
    return info ? info->durability * toolReorderPercent_ / 100u : 0u;
}

const std::vector<std::vector<GoodType>>& Content::GetCostEntriesWith(const GoodType good) const
{
    // Die Baukosten stehen nach dem Laden fest: einmal bestimmen
    if(!costEntriesWith_)
    {
        costEntriesWith_.emplace();
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            for(const CostEntry& entry : costs_[bld])
            {
                std::vector<GoodType> wares = entry.wares;
                std::sort(wares.begin(), wares.end());
                wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
                helpers::erase(wares, GoodType::Nothing);
                for(const GoodType ware : wares)
                {
                    std::vector<std::vector<GoodType>>& entries = (*costEntriesWith_)[ware];
                    if(!helpers::contains(entries, wares))
                        entries.push_back(wares);
                }
            }
        }
    }
    return (*costEntriesWith_)[good];
}

const ToolInfo* Content::GetTool(const GoodType good) const
{
    // GoodType::Nothing (leerer Werkzeugplatz) liegt hinter dem Feld: kein Werkzeug. Vorher wurde dort fremder Speicher
    // gelesen, und ein Gebäude mit leerem Werkzeugplatz bekam ein zufälliges, oft riesiges Tempo (z. B. 1179123338 %)
    if(good > GoodType::CustomLast)
        return nullptr;
    return tools_[good] ? &*tools_[good] : nullptr;
}

unsigned Content::GetToolReorderSteps(const GoodType tool) const
{
    const ToolInfo* info = GetTool(tool);
    if(!info)
        return 0;
    return std::max(1u, info->durability * toolReorderPercent_ / 100u);
}

bool Content::IsRecruitedWithoutTool(const Job job) const
{
    // Träger brauchen nie ein Werkzeug
    if(job == Job::Porter)
        return true;
    if(!HasToolReform() || helpers::contains(TOOL_RECRUITED_JOBS, job))
        return false;
    // Only jobs which are recruited from helpers at all
    return JOB_CONSTS[job].tool.has_value();
}

std::vector<GoodType> Content::GetJobTools(const Job job) const
{
    const GoodType original = isCustomJob(job) ? GoodType::Nothing : JOB_CONSTS[job].tool.value_or(GoodType::Nothing);
    if(original == GoodType::Nothing || IsRecruitedWithoutTool(job))
        return {};
    std::vector<GoodType> result{original};
    if(!HasToolReform() || !GetPopulation())
        return result;
    // Die Art heißt wie das Werkzeug des Originalspiels (Hammer, Shovel, Bow), auch wenn die Ware umbenannt ist
    const std::string kind = getIdentifier(original);
    for(const GoodType good : GetGoods())
    {
        if(good != GoodType::Nothing && good != original && GetTool(good) && helpers::contains(tags_[good], kind))
            result.push_back(good);
    }
    const auto getSpeed = [this](const GoodType good) {
        const ToolInfo* info = GetTool(good);
        return info ? static_cast<int>(info->speed) : 0;
    };
    std::stable_sort(result.begin(), result.end(),
                     [&](const GoodType lhs, const GoodType rhs) { return getSpeed(lhs) < getSpeed(rhs); });
    return result;
}

std::string Content::getIdentifierOf(GoodType good) const
{
    if(const CustomWare* ware = GetWare(good))
        return ware->name;
    if(!isCustomGood(good) && good != GoodType::Nothing && !builtinNames_[good].empty())
        return builtinNames_[good];
    return getIdentifier(good);
}

void Content::SetTags(GoodType good, const std::vector<std::string>& kinds, const std::vector<std::string>& properties)
{
    std::vector<std::string>& tags = tags_[good];
    for(const std::string& kind : kinds)
    {
        if(!helpers::contains(tags, kind))
            tags.push_back(kind);
    }
    for(const std::string& property : properties)
    {
        if(!helpers::contains(tags, property))
            tags.push_back(property);
        if(!helpers::contains(properties_[good], property))
            properties_[good].push_back(property);
    }
}

const CustomWare* Content::GetWare(GoodType good) const
{
    if(!isCustomGood(good))
        return nullptr;
    const unsigned idx = getCustomGoodIdx(good);
    return idx < wares_.size() ? &wares_[idx] : nullptr;
}

bool Content::IsCustomWarehouse(const BuildingType bld) const
{
    const CustomBuilding* building = GetBuilding(bld);
    return building && building->IsWarehouse();
}

bool Content::IsCustomMilitary(const BuildingType bld) const
{
    const CustomBuilding* building = GetBuilding(bld);
    return building && building->IsMilitary();
}

MilitaryValues Content::GetMilitaryValues(const BuildingType bld, const Nation nation) const
{
    if(const CustomBuilding* building = GetBuilding(bld))
        return building->military.value_or(MilitaryValues{});
    const auto itBuiltin = helpers::find(BUILTIN_MILITARY_BUILDINGS, bld);
    if(itBuiltin == BUILTIN_MILITARY_BUILDINGS.end())
        return MilitaryValues{};
    const auto idx = static_cast<unsigned>(itBuiltin - BUILTIN_MILITARY_BUILDINGS.begin());
    MilitaryValues values;
    if(const auto& military = builtin_[static_cast<unsigned>(bld)].military)
        values = *military;
    else
    {
        values.soldiers = static_cast<unsigned>(NUM_TROOPS[nation][idx]);
        values.radius = MILITARY_RADIUS[idx];
        values.vision = MILITARY_RADIUS[idx] + VISUALRANGE_MILITARY;
        values.coins = static_cast<unsigned>(NUM_GOLDS[nation][idx]);
        values.armor = static_cast<unsigned>(NUM_ARMOR[nation][idx]);
    }
    // Graphics and flags of the look (another built-in military building if set)
    const auto itLook = helpers::find(BUILTIN_MILITARY_BUILDINGS, GetBuiltinLook(bld));
    values.look = itLook != BUILTIN_MILITARY_BUILDINGS.end() ?
                    static_cast<unsigned>(itLook - BUILTIN_MILITARY_BUILDINGS.begin()) :
                    idx;
    return values;
}

std::vector<InputSlot> Content::resolveInputs(const std::vector<InputDesc>& inputs, const unsigned defaultStorage,
                                              const std::string& context) const
{
    std::vector<InputSlot> result;
    for(const InputDesc& input : inputs)
    {
        InputSlot slot;
        slot.wares = FindWares(input.tags);
        if(slot.wares.empty())
            throw GameDataError(context + ": input " + joinTags(input.tags) + " matches no ware");
        slot.amount = static_cast<uint16_t>(input.amount);
        slot.storage = static_cast<uint8_t>(input.storage != 0 ? input.storage : defaultStorage);
        slot.surplusOnly = input.surplusOnly;
        slot.graze = input.graze;
        if(slot.amount > slot.storage * 100u)
        {
            throw GameDataError(context + ": input " + joinTags(input.tags)
                                + " needs more wares per work step (amount) than it holds (storage)");
        }
        // Menge je Tag (amounts): jede Ware des Eingangs mit dem Tag bekommt diese Menge. Ein Tag, der keine Ware des
        // Eingangs trifft, ist ein Fehler (Tippfehler), ebenso eine Ware, die zwei Tags aus amounts hat (welche Menge
        // gälte, wäre nicht eindeutig)
        if(!input.amounts.empty())
        {
            slot.amounts.assign(slot.wares.size(), slot.amount);
            std::vector<const std::string*> matchedBy(slot.wares.size(), nullptr);
            for(const auto& [tag, amount] : input.amounts)
            {
                bool matchesAny = false;
                for(unsigned w = 0; w < slot.wares.size(); ++w)
                {
                    if(!Matches(slot.wares[w], TagQuery{tag}))
                        continue;
                    if(matchedBy[w])
                    {
                        throw GameDataError(context + ": input " + joinTags(input.tags) + ": the ware '"
                                            + getIdentifierOf(slot.wares[w]) + "' has the tags '" + *matchedBy[w]
                                            + "' and '" + tag + "' of amounts, only one is allowed");
                    }
                    matchedBy[w] = &tag;
                    slot.amounts[w] = static_cast<uint16_t>(amount);
                    matchesAny = true;
                }
                if(!matchesAny)
                {
                    throw GameDataError(context + ": input " + joinTags(input.tags) + ": the tag '" + tag
                                        + "' of amounts matches no ware of the input");
                }
                if(amount > slot.storage * 100u)
                {
                    throw GameDataError(context + ": input " + joinTags(input.tags) + ": amounts of '" + tag
                                        + "' is more than the input holds (storage)");
                }
            }
        }
        result.push_back(std::move(slot));
    }
    return result;
}

namespace {
    /// Nummer der Technologie (Reihenfolge in techtree.lua, dieselbe wie in TechTree). Leer: -1
    int resolveTechnology(const WorldDescription& desc, const std::string& name, const std::string& context)
    {
        if(name.empty())
            return -1;
        const auto idx = desc.technologies.getIndex(name);
        if(idx)
            return static_cast<int>(idx.value);
        throw GameDataError(context + ": unknown technology '" + name + "' (techtree.lua)");
    }
} // namespace

std::optional<std::vector<KnowledgeType>> Content::FindMediaTypes(const std::vector<GoodType>& wares) const
{
    std::vector<KnowledgeType> result;
    for(const GoodType good : wares)
    {
        const KnowledgePoints knowledge = GetKnowledgeOf(good);
        std::vector<KnowledgeType> types;
        for(const auto type : helpers::enumRange<KnowledgeType>())
        {
            if(knowledge[type] != 0)
                types.push_back(type);
        }
        if(types.size() != 1u)
            return std::nullopt;
        result.push_back(types.front());
    }
    return result;
}

void Content::resolveRecipes(Products& result, std::vector<InputSlot>& inputs, const std::vector<RecipeDesc>& recipes,
                             const unsigned defaultStorage, const bool singleRecipe, const Prey prey,
                             const WorldDescription& desc, const std::string& context) const
{
    result = Products{};
    inputs.clear();
    if(singleRecipe && recipes.size() != 1u)
    {
        throw GameDataError(context
                            + ": collectors and plantations have exactly one recipe, or every recipe has its own "
                              "object (recipes = { { object = \"LoamDeposit\", outputs = { ... } } })");
    }
    // Eingänge mit eigenem Platz (separate): Sie teilen ihn nur mit derselben Abfrage und nehmen keiner Gruppe Waren
    // weg
    std::vector<bool> isSeparate;
    for(unsigned r = 0; r < recipes.size(); ++r)
    {
        const std::string recipeContext = context + ", recipe " + std::to_string(r + 1);
        // Eingänge: Dieselben Waren wie bei einer früheren Gruppe sind derselbe Platz. Sonst gehört eine Ware, die
        // schon eine frühere Gruppe nimmt, nur dieser (erst Cow, dann Animal: die zweite Gruppe nimmt alle anderen
        // Tiere)
        const std::vector<InputSlot> own = resolveInputs(recipes[r].inputs, defaultStorage, recipeContext);
        const std::size_t numBefore = inputs.size();
        std::vector<bool> taken(numBefore, false);
        for(unsigned i = 0; i < own.size(); ++i)
        {
            InputSlot slot = own[i];
            std::vector<uint16_t> amounts;
            for(unsigned w = 0; w < slot.wares.size(); ++w)
                amounts.push_back(static_cast<uint16_t>(slot.GetAmount(w)));
            const auto findShared = [&]() {
                for(unsigned k = 0; k < numBefore; ++k)
                {
                    if(!taken[k] && inputs[k].wares == slot.wares && inputs[k].surplusOnly == slot.surplusOnly)
                        return static_cast<int>(k);
                }
                return -1;
            };
            int shared = findShared();
            const bool separate = recipes[r].inputs[i].separate;
            if(shared < 0 && !separate)
            {
                for(unsigned w = 0; w < slot.wares.size();)
                {
                    bool isTaken = false;
                    for(unsigned k = 0; k < numBefore && !isTaken; ++k)
                        isTaken = !isSeparate[k] && helpers::contains(inputs[k].wares, slot.wares[w]);
                    if(isTaken)
                    {
                        slot.wares.erase(slot.wares.begin() + w);
                        amounts.erase(amounts.begin() + w);
                    } else
                        ++w;
                }
                if(slot.wares.empty())
                {
                    throw GameDataError(recipeContext + ": all wares of the input "
                                        + joinTags(recipes[r].inputs[i].tags)
                                        + " are already used by an earlier recipe with other wares in the same input. "
                                          "Put the recipe with fewer wares first (e.g. Cow before Animal)");
                }
                // Eine dritte Gruppe mit derselben Abfrage wie die zweite: ihr Rest ist derselbe Platz
                shared = findShared();
            }
            const auto highest = *std::max_element(amounts.begin(), amounts.end());
            if(shared < 0)
            {
                slot.amount = highest;
                slot.amounts.clear();
                slot.recipeAmounts.assign(recipes.size(), {});
                slot.recipeAmounts[r] = std::move(amounts);
                inputs.push_back(std::move(slot));
                isSeparate.push_back(separate);
            } else
            {
                InputSlot& other = inputs[shared];
                taken[shared] = true;
                other.amount = std::max(other.amount, highest);
                other.storage = std::max(other.storage, slot.storage);
                other.graze |= slot.graze;
                other.recipeAmounts[r] = std::move(amounts);
            }
        }
        if(inputs.size() > MAX_WORKSHOP_INPUTS)
        {
            throw GameDataError(context + ": at most " + std::to_string(MAX_WORKSHOP_INPUTS)
                                + " inputs are possible in all recipes together");
        }
        // Produkte
        ProductionRecipe recipe;
        std::vector<GoodType> used;
        for(const OutputDesc& output : recipes[r].outputs)
        {
            const std::string outputContext = recipeContext + ", output " + joinTags(output.tags);
            const std::vector<GoodType> matches = FindWares(output.tags);
            if(matches.empty())
                throw GameDataError(outputContext + " matches no ware");
            RecipeProduct product;
            product.ware = matches.front();
            product.steps = output.steps;
            product.fixedAmount = output.fixedAmount;
            product.technology = resolveTechnology(desc, output.technology, outputContext);
            if(!output.trees.empty() && prey != Prey::Trees)
            {
                throw GameDataError(outputContext
                                    + ": tree is only possible for the woodcutter felling trees (no collect object)");
            }
            for(const std::string& treeName : output.trees)
            {
                const auto tree = FindTreeSpecies(treeName);
                if(!tree)
                    throw GameDataError(outputContext + ": unknown tree species '" + treeName + "'");
                product.trees.push_back(*tree);
            }
            if(!output.animals.empty() && prey != Prey::Animals)
            {
                throw GameDataError(outputContext
                                    + ": animal is only possible for the hunter hunting animals (no collect object)");
            }
            product.animals = resolveAnimals(output.animals, outputContext);
            product.byproduct = output.byproduct;
            if(matches.size() > 1u)
            {
                // Mehrere Waren: nur Wissensmedien. Der Arbeitsschritt macht das, das am meisten fehlt
                const auto types = FindMediaTypes(matches);
                if(!types)
                {
                    std::string names;
                    for(const GoodType good : matches)
                        names += (names.empty() ? "" : ", ") + getIdentifierOf(good);
                    throw GameDataError(outputContext + " must match exactly 1 ware, but matches " + names
                                        + ". A recipe makes all its outputs with every work step. Only knowledge media "
                                          "(knowledge in wares.lua, points of exactly one type each) may be several: "
                                          "then it makes the one the research lacks most");
                }
                product.media = matches;
                product.mediaTypes = *types;
                if(std::any_of(recipe.products.begin(), recipe.products.end(),
                               [](const RecipeProduct& other) { return !other.media.empty(); }))
                    throw GameDataError(outputContext + ": a recipe can choose only one knowledge medium");
            }
            for(const GoodType good : matches)
            {
                if(helpers::contains(used, good))
                    throw GameDataError(outputContext + ": the ware '" + getIdentifierOf(good) + "' is there twice");
                used.push_back(good);
            }
            recipe.products.push_back(std::move(product));
        }
        result.recipes.push_back(std::move(recipe));
    }
    result.product = result.recipes.front().products.front().ware;
}

void Content::resolveProducts(Products& result, const std::vector<TagQuery>& outputs,
                              const std::vector<unsigned>& outputSteps, const std::vector<std::string>& outputTechs,
                              const bool inheritProperties, const std::vector<InputSlot>& inputs,
                              const bool singleProduct, const WorldDescription& desc, const std::string& context) const
{
    result = Products{};
    // Products: every ware matching an entry of outputs (an entry may match several, e.g. all carved bones)
    std::vector<GoodType> outputMatches;
    for(unsigned k = 0; k < outputs.size(); ++k)
    {
        const TagQuery& query = outputs[k];
        const std::vector<GoodType> matches = FindWares(query);
        if(matches.empty())
            throw GameDataError(context + ": entry " + joinTags(query) + " of outputs matches no ware");
        const unsigned steps = k < outputSteps.size() ? outputSteps[k] : 100u;
        const int technology =
          k < outputTechs.size() ? resolveTechnology(desc, outputTechs[k], context + ", outputs") : -1;
        for(const GoodType good : matches)
        {
            if(helpers::contains(outputMatches, good))
            {
                throw GameDataError(context + ": the ware '" + getIdentifierOf(good) + "' is in outputs twice (entry "
                                    + joinTags(query) + ")");
            }
            outputMatches.push_back(good);
            if(steps != 100u)
                result.productSteps.emplace_back(good, steps);
            if(technology >= 0)
                result.productTechs.emplace_back(good, technology);
        }
    }
    if(inheritProperties)
    {
        // The ware used from the first input decides the product
        if(inputs.empty())
            throw GameDataError(context + ": inheritProperties requires inputs");
        for(const GoodType input : inputs.front().wares)
        {
            std::vector<GoodType> products;
            for(const GoodType candidate : outputMatches)
            {
                if(sameProperties(GetProperties(candidate), GetProperties(input)))
                    products.push_back(candidate);
            }
            if(products.size() != 1u)
            {
                throw GameDataError(context + ": for input '" + getIdentifierOf(input) + "' "
                                    + std::to_string(products.size())
                                    + " wares of outputs have the same properties (expected exactly 1)");
            }
            result.productByInput.emplace_back(input, products.front());
        }
    } else if(outputMatches.size() > 1u)
    {
        if(singleProduct)
            throw GameDataError(context + ": collectors, plantations and mines can not choose their product");
        result.productChoices = outputMatches;
        result.product = outputMatches.front();
        // Nur Wissensmedien, z.B. Carved Bone für LWP, IWP und MWP: Die Forschung bestimmt, welches entsteht
        if(auto types = FindMediaTypes(outputMatches))
        {
            result.productChoiceTypes = std::move(*types);
            result.productChoice = ProductChoice::Knowledge;
            return;
        }
        for(const GoodType candidate : outputMatches)
        {
            const KnowledgePoints knowledge = GetKnowledgeOf(candidate);
            if(std::any_of(knowledge.begin(), knowledge.end(), [](const auto points) { return points != 0; }))
            {
                throw GameDataError(context + ": the product '" + getIdentifierOf(candidate)
                                    + "' is a knowledge medium. outputs are either all knowledge media with points of "
                                      "exactly one type each, or none is one. For both use recipes");
            }
        }
        result.productChoice = ProductChoice::Distribution;
    } else if(!outputMatches.empty())
        result.product = outputMatches.front();
}

void Content::applyFertilizer(const WorldDescription& desc)
{
    if(!desc.fertilizer)
        return;
    const std::string context = "Fertilizer (rttr:SetFertilizer)";
    InputDesc input;
    input.tags = desc.fertilizer->tags;
    input.amount = desc.fertilizer->amount;
    InputSlot slot = resolveInputs({input}, desc.fertilizer->storage, context).front();
    slot.fertilizer = true;
    fertilizedGrowthSpeed_ = desc.fertilizer->growthSpeed;
    fertilizedYield_ = desc.fertilizer->yield;
    // Eine Plantage, die eine dieser Waren schon als Eingang nimmt, braucht sie zum Pflanzen: Dort ist sie kein Dünger
    const auto addTo = [&](BldWorkDescription& workDesc) {
        const bool isInput = helpers::contains_if(workDesc.inputs, [&](const InputSlot& other) {
            return helpers::contains_if(slot.wares,
                                        [&](const GoodType good) { return helpers::contains(other.wares, good); });
        });
        if(!isInput)
            workDesc.inputs.push_back(slot);
    };
    for(CustomBuilding& building : buildings_)
    {
        if(!building.IsPlanter())
            continue;
        const std::size_t numInputs = building.workDesc.inputs.size();
        addTo(building.workDesc);
        // Mit mehreren Gruppen düngt er jede Pflanze
        if(building.workDesc.inputs.size() > numInputs && building.recipes.size() > 1u)
        {
            InputSlot& added = building.workDesc.inputs.back();
            added.recipeAmounts.assign(building.recipes.size(),
                                       std::vector<uint16_t>(added.wares.size(), added.amount));
        }
    }
    for(BuiltinBuilding& building : builtin_)
    {
        if(building.hasLuaWork && building.luaWork.IsPlanter())
            addTo(building.workDesc);
    }
}

void Content::applyRecruitment(const WorldDescription& desc)
{
    if(desc.recruitment.empty())
        return;
    const std::string context = "Wares to recruit a soldier (rttr:SetRecruitment)";
    recruitment_.clear();
    std::vector<GoodType> all;
    for(const TagQuery& query : desc.recruitment)
    {
        std::vector<GoodType> wares = FindWares(query);
        std::sort(wares.begin(), wares.end());
        if(wares.empty())
            throw GameDataError(context + ": " + joinTags(query) + " matches no ware");
        for(const GoodType good : wares)
        {
            // Sonst wäre nicht eindeutig, für welchen Eintrag die Ware zählt
            if(helpers::contains(all, good))
                throw GameDataError(context + ": the ware '" + getIdentifierOf(good) + "' matches several entries");
            all.push_back(good);
        }
        recruitment_.push_back(std::move(wares));
    }
}

void Content::initBuiltinBuildings()
{
    for(unsigned i = 0; i < NUM_BUILTIN_BUILDINGS; ++i)
    {
        const auto bld = static_cast<BuildingType>(i);
        BuiltinBuilding& building = builtin_[i];
        building.size = BUILTIN_BUILDING_SIZE[i];
        building.look = bld;
        // One input per ware the building needs
        building.workDesc = BUILTIN_BLD_WORK_DESC[i];
        for(const GoodType good : building.workDesc.waresNeeded)
            building.workDesc.inputs.push_back(InputSlot{{good}, 100, building.workDesc.numSpacesPerWare});
        if(building.workDesc.job)
        {
            const JobConst jobConst = JOB_CONSTS[*building.workDesc.job];
            building.times = WorkTimes{jobConst.work_length, jobConst.wait1_length, jobConst.wait2_length};
        }
        building.aiNearBorder = helpers::contains(BUILTIN_NEAR_BORDER, bld);
        // Produkte des Originalspiels: die Produktionsgebäude mit Arbeiter außer denen, die vorerst bleiben, wie sie
        // sind (Eselzucht, Werft, Katapult, Spähturm, Tempel). Militärgebäude haben den Beruf "Private"
        const bool isProduction = building.workDesc.job && BuildingProperties::IsUsual(bld)
                                  && !helpers::contains(KEPT_BUILDINGS, bld)
                                  && !helpers::contains(BUILTIN_MILITARY_BUILDINGS, bld);
        if(isProduction)
        {
            building.hasProducts = true;
            if(const auto* good = boost::variant2::get_if<GoodType>(&building.workDesc.producedWare))
                building.products.product = *good;
        }
    }
    // Schlosserei und Waffenschmiede wählen ihr Produkt (im Zivilisationsmodus nach der Gesamtverteilung)
    Products& metalworks = builtin_[static_cast<unsigned>(BuildingType::Metalworks)].products;
    metalworks.productChoice = ProductChoice::Distribution;
    metalworks.productChoices.assign(TOOL_TO_GOOD.begin(), TOOL_TO_GOOD.end());
    Products& armory = builtin_[static_cast<unsigned>(BuildingType::Armory)].products;
    armory.productChoice = ProductChoice::Distribution;
    armory.productChoices = {GoodType::Sword, GoodType::ShieldRomans};
    builtin_[static_cast<unsigned>(BuildingType::GraniteMine)].mineResource = ResourceType::Granite;
    builtin_[static_cast<unsigned>(BuildingType::CoalMine)].mineResource = ResourceType::Coal;
    builtin_[static_cast<unsigned>(BuildingType::IronMine)].mineResource = ResourceType::Iron;
    builtin_[static_cast<unsigned>(BuildingType::GoldMine)].mineResource = ResourceType::Gold;
    for(unsigned i = 0; i < NUM_BUILTIN_JOBS; ++i)
        builtinJobLooks_[i] = static_cast<Job>(i);
}

void Content::applyBuiltinBuildings(const WorldDescription& desc)
{
    // Civilization mode: the collectors and plantations use their original radius (also if not set in lua)
    for(const BuildingType bld : BUILTIN_COLLECTORS)
        builtin_[static_cast<unsigned>(bld)].workRadius = getOriginalWorkRadius(bld);
    for(const BuildingType bld : BUILTIN_PLANTATIONS)
        builtin_[static_cast<unsigned>(bld)].workRadius = getOriginalWorkRadius(bld);

    // Name and graphics set for a job: job -> (title, look, building that set it)
    struct JobSetting
    {
        std::optional<std::string> title, look;
        std::string building;
    };
    std::map<Job, JobSetting> jobSettings;
    for(const BuiltinBuildingDesc& bldDesc : desc.builtinBuildings)
    {
        const std::string context = "Building '" + bldDesc.name + "' (rttr:SetBuilding)";
        const auto bld = buildingFromIdentifier(bldDesc.name, true);
        if(!bld || isCustomBuilding(*bld) || !BuildingProperties::IsValid(*bld))
            throw GameDataError(context + ": not a built-in building (workshops are defined with rttr:AddWorkshop)");
        BuiltinBuilding& building = builtin_[static_cast<unsigned>(*bld)];
        const bool isMilitary = helpers::contains(BUILTIN_MILITARY_BUILDINGS, *bld);
        const bool isMine = building.mineResource != ResourceType::Nothing;

        // Fields the building may have
        std::vector<std::string> allowed;
        std::string kind;
        // Arbeitsweise (C1 Teil 3). Nur Produktionsgebäude können eine andere als die des Originals bekommen
        BuiltinWork work = BuiltinWork::Original;
        const bool origCollector = helpers::contains(BUILTIN_COLLECTORS, *bld);
        const bool origPlantation = helpers::contains(BUILTIN_PLANTATIONS, *bld);
        if(*bld == BuildingType::Headquarters)
        {
            allowed = {"knowledge", "warehouse", "porters", "dwelling"};
            kind = "the headquarters";
        } else if(*bld == BuildingType::HarborBuilding)
        {
            allowed = {"knowledge", "warehouse", "aiNearBorder", "porters"};
            kind = "the harbor";
        } else if(*bld == BuildingType::Storehouse)
        {
            allowed = {"title",     "description",  "size",      "cost",   "look",
                       "knowledge", "aiNearBorder", "warehouse", "porters"};
            kind = "a warehouse";
        } else if(isMilitary)
        {
            allowed = {"title", "description", "size", "cost", "look", "knowledge", "military"};
            kind = "a military building";
        } else if(helpers::contains(KEPT_BUILDINGS, *bld))
        {
            allowed = {"cost",    "knowledge", "tools",    "outputRatio", "aiNearBorder",
                       "enabled", "porters",   "dwelling", "jobGroup"};
            kind = "a building whose way of working stays as it is for now";
        } else
        {
            work = getBuiltinWork(bldDesc, origCollector, origPlantation, isMine, context);
            if(bldDesc.capture)
            {
                // Eine Zucht: Ihr Arbeiter arbeitet im Gebäude, nachdem er seine Zuchttiere gefangen hat (nofBreeder)
                const bool worksInside =
                  work == BuiltinWork::Workshop
                  || (work == BuiltinWork::Original && !origCollector && !origPlantation && !isMine);
                if(!worksInside)
                {
                    throw GameDataError(context
                                        + ": capture is only possible for a building whose worker works in the "
                                          "building (not for collectors, plantations and mines)");
                }
                work = BuiltinWork::Workshop;
            }
            // Der Arbeiter geht hinaus (Sammler, Plantage) oder arbeitet im Gebäude
            const bool collects = work == BuiltinWork::Collector || (work == BuiltinWork::Original && origCollector);
            const bool plants = work == BuiltinWork::Plantation || (work == BuiltinWork::Original && origPlantation);
            allowed = {"title", "description", "size",     "cost",         "look",     "knowledge",
                       "tools", "outputRatio", "waitTime", "aiNearBorder", "collect",  "plant",
                       "mine",  "enabled",     "capture",  "porters",      "dwelling", "jobGroup"};
            if(*bld != BuildingType::Well) // its worker is the helper
                allowed.push_back("worker");
            // The hunter has no work time of his own in the original way of working (his work is the hunt: walking,
            // shooting, skinning)
            if(*bld != BuildingType::Hunter || work != BuiltinWork::Original)
                allowed.push_back("workTime");
            // Only workers who make their wares in the building wait after a work step (not collectors and
            // plantations, they go out again after waitTime)
            if(!collects && !plants)
                allowed.push_back("waitAfterTime");
            allowed.push_back("inputs");
            // Plätze gibt es nur für Eingänge: inputs aus Lua oder die des Originalspiels (die entfallen beim Sammler)
            if((!building.workDesc.inputs.empty() && !collects) || (bldDesc.inputs && !bldDesc.inputs->empty())
               || bldDesc.recipes)
                allowed.push_back("storage");
            // Der Förster pflanzt im Original nur, er hat kein Produkt
            if(*bld != BuildingType::Forester || work != BuiltinWork::Original)
            {
                allowed.push_back("outputs");
                allowed.push_back("recipes");
                // Ein Sammler hat genau ein Produkt, auch mit Eingängen
                if(!collects)
                    allowed.push_back("inheritProperties");
            }
            kind = "this building";
        }
        for(const std::string& field : bldDesc.fields)
        {
            if(!helpers::contains(allowed, field))
                throw GameDataError(context + ": " + kind + " has no '" + field + "'");
        }
        if(*bld == BuildingType::Hunter && work != BuiltinWork::Original && !bldDesc.workTime)
        {
            throw GameDataError(context
                                + ": the hunter needs workTime in this way of working (he has none in the original "
                                  "game: his work is the hunt)");
        }
        // Eine Mine ist ein Gebäude mit size = "mine": die eingebauten Minen in ihrer Arbeitsweise und Gebäude, die
        // mine = { resource = ... } bekommen
        const bool minesNow = isMine ? work == BuiltinWork::Original : work == BuiltinWork::Mine;

        building.enabled = bldDesc.enabled;
        if(bldDesc.title)
            building.title = *bldDesc.title;
        if(bldDesc.description)
            building.description = *bldDesc.description;
        if(bldDesc.size)
        {
            const BuildingQuality size = sizeFromName(*bldDesc.size);
            if((size == BuildingQuality::Mine) != minesNow)
            {
                throw GameDataError(context
                                    + (minesNow ? ": a mine needs size = \"mine\"" :
                                                  ": only a mine has size = \"mine\" (mine = { resource = ... })"));
            }
            building.size = size;
        } else if((building.size == BuildingQuality::Mine) != minesNow)
        {
            throw GameDataError(context
                                + (minesNow ? ": a mine needs size = \"mine\"" :
                                              ": this mine works differently now and needs size = \"small\", "
                                              "\"medium\" or \"large\""));
        }
        if(bldDesc.look)
        {
            const auto look = buildingFromIdentifier(*bldDesc.look);
            if(!look || isCustomBuilding(*look))
                throw GameDataError(context + ": look must be a built-in building, not '" + *bldDesc.look + "'");
            if(isMilitary && !helpers::contains(BUILTIN_MILITARY_BUILDINGS, *look))
            {
                throw GameDataError(context
                                    + ": the look of a military building must be a built-in military building "
                                      "(Barracks, Guardhouse, Watchtower or Fortress), not '"
                                    + *bldDesc.look + "'");
            }
            building.look = *look;
        }
        if(bldDesc.workerTitle || bldDesc.workerLook)
        {
            const Job job = *building.workDesc.job;
            JobSetting& setting = jobSettings[job];
            const auto differs = [](const std::optional<std::string>& lhs, const std::optional<std::string>& rhs) {
                return lhs && rhs && *lhs != *rhs;
            };
            if(differs(setting.title, bldDesc.workerTitle) || differs(setting.look, bldDesc.workerLook))
            {
                throw GameDataError(context + ": the worker (job '" + getIdentifier(job)
                                    + "') has another title or look at '" + setting.building
                                    + "'. A job is the same in all buildings that use it");
            }
            if(bldDesc.workerTitle)
            {
                setting.title = bldDesc.workerTitle;
                builtinJobTitles_[static_cast<unsigned>(job)] = *bldDesc.workerTitle;
            }
            if(bldDesc.workerLook)
            {
                const auto look = jobFromIdentifier(*bldDesc.workerLook);
                if(!look || isCustomJob(*look))
                {
                    throw GameDataError(context
                                        + ": the look of the worker must be a built-in job (e.g. \"Carpenter\"), not '"
                                        + *bldDesc.workerLook + "'");
                }
                setting.look = bldDesc.workerLook;
                builtinJobLooks_[static_cast<unsigned>(job)] = *look;
            }
            setting.building = bldDesc.name;
        }
        if(bldDesc.recipes)
        {
            // Gruppen aus Eingängen und Produkten (recipes) ersetzen Eingänge und Produkte des Originalspiels
            const unsigned defaultStorage = bldDesc.storage.value_or(building.workDesc.numSpacesPerWare);
            const Prey prey = work != BuiltinWork::Original    ? Prey::None :
                              *bld == BuildingType::Woodcutter ? Prey::Trees :
                              *bld == BuildingType::Hunter     ? Prey::Animals :
                                                                 Prey::None;
            const bool singleRecipe = work == BuiltinWork::Collector || work == BuiltinWork::Plantation
                                      || (work == BuiltinWork::Original && (origCollector || origPlantation));
            resolveRecipes(building.products, building.workDesc.inputs, *bldDesc.recipes, defaultStorage, singleRecipe,
                           prey, desc, context);
            building.workDesc.producedWare = building.products.GetProduct(std::nullopt);
            building.workDesc.numSpacesPerWare = static_cast<uint8_t>(defaultStorage);
            building.workDesc.useOneWareEach = true;
        } else if(work == BuiltinWork::Collector && !bldDesc.inputs)
        {
            // Ein Sammler ohne inputs braucht nichts: die Eingänge des Originals entfallen (z.B. Sägewerk als Sammler)
            building.workDesc.inputs.clear();
            building.workDesc.useOneWareEach = true;
        } else if(bldDesc.inputs)
        {
            // Eingänge aus Lua ersetzen die des Originalspiels. Jeder Arbeitsschritt braucht dann von jedem Eingang
            // seine Menge (auch bei den Minen: Nahrung als ein gemischter Platz, z.B. { tags = "Food", storage = 6 })
            const unsigned defaultStorage = bldDesc.storage.value_or(building.workDesc.numSpacesPerWare);
            building.workDesc.inputs = resolveInputs(*bldDesc.inputs, defaultStorage, context);
            building.workDesc.numSpacesPerWare = static_cast<uint8_t>(defaultStorage);
            building.workDesc.useOneWareEach = true;
        } else if(bldDesc.storage)
        {
            building.workDesc.numSpacesPerWare = static_cast<uint8_t>(*bldDesc.storage);
            for(InputSlot& input : building.workDesc.inputs)
                input.storage = static_cast<uint8_t>(*bldDesc.storage);
        }
        // Sammler, Plantagen und Minen haben genau ein Produkt, Werkstätten beliebig viele
        const bool singleProduct = minesNow || work == BuiltinWork::Collector || work == BuiltinWork::Plantation
                                   || (work == BuiltinWork::Original && (origCollector || origPlantation));
        if(bldDesc.outputs)
        {
            resolveProducts(building.products, *bldDesc.outputs, bldDesc.outputSteps, bldDesc.outputTechs,
                            bldDesc.inheritProperties.value_or(false), building.workDesc.inputs, singleProduct, desc,
                            context);
            building.workDesc.producedWare = building.products.GetProduct(std::nullopt);
        }
        if(work != BuiltinWork::Original)
        {
            const Products& products = building.products;
            if(singleProduct && (products.productChoice != ProductChoice::None || !products.productByInput.empty()))
            {
                throw GameDataError(context
                                    + ": collectors, plantations and mines have exactly one product, this building "
                                      "has several: set outputs");
            }
            // Nur eine Plantage kann ohne Produkt arbeiten (sie pflanzt dann nur, wie der Förster)
            if(work != BuiltinWork::Plantation && !products.HasProduct())
                throw GameDataError(context + ": this way of working needs a product (outputs)");
        }
        if(bldDesc.workTime)
            building.times.work = *bldDesc.workTime;
        if(bldDesc.waitTime)
            building.times.wait = *bldDesc.waitTime;
        if(bldDesc.waitAfterTime)
            building.times.waitAfter = *bldDesc.waitAfterTime;
        if(bldDesc.aiNearBorder)
            building.aiNearBorder = *bldDesc.aiNearBorder;
        if(bldDesc.collectRadius)
            building.workRadius = *bldDesc.collectRadius;
        // Der Holzfäller in der Arbeitsweise des Originals nimmt Bäume weg, die anderen Sammler des Originals keine
        // Wirte (Steine, Fische, Tiere)
        if(work == BuiltinWork::Original && !bldDesc.collectSpare.empty())
            building.spare = resolveSpare(bldDesc.collectSpare, *bld == BuildingType::Woodcutter, context);
        if(bldDesc.plantRadius)
            building.workRadius = *bldDesc.plantRadius;
        // Wer im Gebäude arbeitet, hat keinen Umkreis
        if(work == BuiltinWork::Workshop || work == BuiltinWork::Mine)
            building.workRadius = std::nullopt;
        if(bldDesc.mineResource)
        {
            const auto ore = FindMineResource(*bldDesc.mineResource);
            if(!ore)
            {
                throw GameDataError(context + ": mine resource '" + *bldDesc.mineResource
                                    + "' is no ore (Granite, Coal, Iron, Gold or one of rttr:AddOre)");
            }
            building.mineResource = *ore;
        }
        // Eine eingebaute Mine, die anders arbeitet, baut kein Erz mehr ab
        if(isMine && !minesNow)
            building.mineResource = ResourceType::Nothing;
        if(work != BuiltinWork::Original)
        {
            // Der Arbeiter ist einer der Werkstatt-Arbeiter (nofCustomCollector, nofCustomPlanter, nofCustomWorker)
            building.hasLuaWork = true;
            LuaWork& luaWork = building.luaWork;
            if(work == BuiltinWork::Collector)
            {
                const auto objIdx = FindCollectable(*bldDesc.collectObject);
                if(!objIdx)
                    throw GameDataError(context + ": unknown map object '" + *bldDesc.collectObject
                                        + "' to collect (\"stones\" or one of rttr:AddMapObject in mapobjects.lua)");
                luaWork.collectObjects = {*objIdx};
                luaWork.collectRadius = *bldDesc.collectRadius;
                const CustomMapObject* object = GetMapObject(*objIdx);
                luaWork.spare = resolveSpare(bldDesc.collectSpare, !object || !object->guest, context);
                building.spare = luaWork.spare;
            } else if(work == BuiltinWork::Plantation)
            {
                const auto objIdx = FindMapObject(*bldDesc.plantObject);
                if(!objIdx)
                    throw GameDataError(context + ": unknown map object '" + *bldDesc.plantObject
                                        + "' to plant (define it with rttr:AddMapObject in mapobjects.lua)");
                if(!mapObjects_[*objIdx].CanBePlanted())
                    throw GameDataError(context + ": the map object '" + *bldDesc.plantObject
                                        + "' can not be planted (it needs growTime in rttr:AddMapObject)");
                luaWork.plantObjects = {*objIdx};
                luaWork.plantRadius = *bldDesc.plantRadius;
            } else if(work == BuiltinWork::Mine)
            {
                // Mehrere Gruppen: alle für dasselbe Erz
                luaWork.mineResources.assign(std::max<std::size_t>(1u, building.products.recipes.size()),
                                             building.mineResource);
            }
            if(bldDesc.capture)
            {
                applyCapture(luaWork, building.workDesc, bldDesc.recipes.value_or(std::vector<RecipeDesc>{}),
                             *bldDesc.capture, context);
            }
        }
        if(bldDesc.military)
        {
            const MilitaryDesc& milDesc = *bldDesc.military;
            MilitaryValues values;
            values.soldiers = milDesc.soldiers;
            values.radius = milDesc.radius;
            values.vision = milDesc.vision.value_or(milDesc.radius + VISUALRANGE_MILITARY);
            values.coins = milDesc.coins;
            values.armor = milDesc.armor.value_or(milDesc.coins);
            building.military = values;
        }
    }
}

const std::string& Content::GetBuiltinTitle(const BuildingType bld) const
{
    return builtin_[static_cast<unsigned>(bld)].title;
}

const std::string& Content::GetBuiltinDescription(const BuildingType bld) const
{
    return builtin_[static_cast<unsigned>(bld)].description;
}

BuildingQuality Content::GetBuiltinSize(const BuildingType bld) const
{
    return builtin_[static_cast<unsigned>(bld)].size;
}

BuildingType Content::GetBuiltinLook(const BuildingType bld) const
{
    return isCustomBuilding(bld) ? bld : builtin_[static_cast<unsigned>(bld)].look;
}

const BldWorkDescription& Content::GetBuiltinWorkDesc(const BuildingType bld) const
{
    return builtin_[static_cast<unsigned>(bld)].workDesc;
}

WorkTimes Content::GetWorkTimes(const BuildingType bld) const
{
    if(isCustomBuilding(bld))
    {
        const CustomBuilding* building = GetBuilding(bld);
        if(!building)
            return WorkTimes{};
        return WorkTimes{std::max(building->workGFs, 1u), std::max(building->waitGFs, 1u), building->waitAfterGFs};
    }
    return builtin_[static_cast<unsigned>(bld)].times;
}

std::optional<unsigned> Content::GetWorkRadius(const BuildingType bld) const
{
    if(isCustomBuilding(bld))
    {
        const CustomBuilding* building = GetBuilding(bld);
        if(!building || (!building->IsCollector() && !building->IsPlanter()))
            return std::nullopt;
        return std::max(building->collectRadius, building->plantRadius);
    }
    return builtin_[static_cast<unsigned>(bld)].workRadius;
}

const Products* Content::GetProducts(const BuildingType bld) const
{
    if(isCustomBuilding(bld))
        return GetBuilding(bld);
    const BuiltinBuilding& building = builtin_[static_cast<unsigned>(bld)];
    return building.hasProducts ? &building.products : nullptr;
}

const std::string& Content::GetBuiltinName(const GoodType good) const
{
    static const std::string empty;
    if(isCustomGood(good) || good == GoodType::Nothing)
        return empty;
    // Alle Schilde heißen wie das Schild der Römer (nur dieses hat einen Bezeichner)
    return builtinNames_[ConvertShields(good)];
}

ResourceType Content::GetMineResource(const BuildingType bld) const
{
    return isCustomBuilding(bld) ? ResourceType::Nothing : builtin_[static_cast<unsigned>(bld)].mineResource;
}

std::optional<ResourceType> Content::FindMineResource(const std::string& name) const
{
    if(name == "Granite")
        return ResourceType::Granite;
    if(name == "Coal")
        return ResourceType::Coal;
    if(name == "Iron")
        return ResourceType::Iron;
    if(name == "Gold")
        return ResourceType::Gold;
    if(const auto ore = FindOre(name))
        return *ore;
    return std::nullopt;
}

std::vector<unsigned> Content::resolveSpare(const std::vector<std::string>& names, const bool takesHosts,
                                            const std::string& context) const
{
    std::vector<unsigned> result;
    if(names.empty())
        return result;
    if(!takesHosts)
    {
        throw GameDataError(context
                            + ": spare is only possible for a worker that takes away trees or map objects "
                              "(woodcutter, collector of a map object that is no guest)");
    }
    for(const std::string& name : names)
    {
        const auto objIdx = FindMapObject(name);
        if(!objIdx || !mapObjects_[*objIdx].guest)
            throw GameDataError(context + ", spare: '" + name + "' is no guest (rttr:AddMapObject with guest = true)");
        if(!helpers::contains(result, *objIdx))
            result.push_back(*objIdx);
    }
    return result;
}

const std::vector<unsigned>& Content::GetSpare(const BuildingType bld) const
{
    static const std::vector<unsigned> none;
    if(isCustomBuilding(bld))
    {
        const CustomBuilding* building = GetBuilding(bld);
        return building ? building->spare : none;
    }
    const auto idx = static_cast<unsigned>(bld);
    return idx < builtin_.size() ? builtin_[idx].spare : none;
}

const LuaWork* Content::GetLuaWork(const BuildingType bld) const
{
    if(isCustomBuilding(bld))
        return GetBuilding(bld);
    const BuiltinBuilding& building = builtin_[static_cast<unsigned>(bld)];
    return building.hasLuaWork ? &building.luaWork : nullptr;
}

unsigned Content::GetHarvestPercent(const unsigned growth, const bool fertilized) const
{
    const unsigned percent = minPlantYield_ + ((100u - minPlantYield_) * std::min(growth, 100u) + 50u) / 100u;
    return fertilized ? (percent * fertilizedYield_ + 50u) / 100u : percent;
}

unsigned AnimalCare::GetDistance(const unsigned temperatureHere, const unsigned humidityHere,
                                 const unsigned heightHere) const
{
    const auto getOutside = [](const std::optional<std::pair<unsigned, unsigned>>& range, const unsigned value) {
        if(!range)
            return 0u;
        return value < range->first ? range->first - value : value - std::min(value, range->second);
    };
    return getOutside(temperature, temperatureHere) + getOutside(humidity, humidityHere)
           + getOutside(height, heightHere);
}

unsigned Content::GetAnimalYield(const AnimalCare& care, const ClimateMap& climate, const MapPoint pt) const
{
    if(!care.HasClimate() || !climate.HasClimate())
        return 100;
    const unsigned distance =
      std::min(care.GetDistance(climate.GetTemperature(pt), climate.GetHumidity(pt), climate.GetHeight(pt)),
               ANIMAL_CLIMATE_TOLERANCE);
    return (100u * ANIMAL_CLIMATE_TOLERANCE - (100u - minPlantYield_) * distance) / ANIMAL_CLIMATE_TOLERANCE;
}

const AnimalCare& Content::GetAnimalCare(const GoodType good) const
{
    static const AnimalCare none;
    const auto it = animalCare_.find(good);
    return it == animalCare_.end() ? none : it->second;
}

void Content::applyAnimalCare(const WorldDescription& desc)
{
    const auto add = [&](const GoodType good, const AnimalCareDesc& careDesc, const std::string& context) {
        AnimalCare care;
        care.temperature = careDesc.temperature;
        care.humidity = careDesc.humidity;
        care.height = careDesc.height;
        for(const std::string& name : careDesc.grazes)
        {
            const auto objIdx = FindMapObject(name);
            if(!objIdx || mapObjects_[*objIdx].guest)
            {
                throw GameDataError(context + ", grazes: '" + name
                                    + "' is no map object standing on the ground (rttr:AddMapObject)");
            }
            care.grazes.push_back(*objIdx);
            // Es wächst nach seinem Klima nach wie eine Feldpflanze (noDeposit::GetRegrowGFs)
            mapObjects_[*objIdx].isFieldPlant = true;
        }
        if(care.HasClimate() || !care.grazes.empty())
            animalCare_[good] = std::move(care);
    };
    for(const auto& [name, wareDesc] : desc.builtinWares)
        add(*goodFromIdentifier(name), wareDesc.care, "Built-in ware '" + name + "' (rttr:SetWare)");
    for(unsigned i = 0; i < desc.wares.size(); ++i)
        add(getCustomGood(i), desc.wares[i].care, "Ware '" + desc.wares[i].name + "'");
}

bool Content::HarvestsPlants(const BuildingType bld) const
{
    const LuaWork* work = GetLuaWork(bld);
    const Products* products = GetProducts(bld);
    return work && work->IsPlanter() && products && products->product != GoodType::Nothing;
}

bool Content::IsAINearBorder(const BuildingType bld) const
{
    if(helpers::contains(BUILTIN_MILITARY_BUILDINGS, bld) || IsCustomMilitary(bld))
        return true;
    if(isCustomBuilding(bld))
    {
        const CustomBuilding* building = GetBuilding(bld);
        return building && building->aiNearBorder;
    }
    return builtin_[static_cast<unsigned>(bld)].aiNearBorder;
}

const std::string& Content::GetBuiltinJobTitle(const Job job) const
{
    static const std::string empty;
    return isCustomJob(job) ? empty : builtinJobTitles_[static_cast<unsigned>(job)];
}

Job Content::GetBuiltinJobLook(const Job job) const
{
    return isCustomJob(job) ? job : builtinJobLooks_[static_cast<unsigned>(job)];
}

void Content::initMilitary()
{
    militaryBuildings_.assign(BUILTIN_MILITARY_BUILDINGS.begin(), BUILTIN_MILITARY_BUILDINGS.end());
    for(unsigned i = 0; i < buildings_.size(); ++i)
    {
        if(buildings_[i].IsMilitary())
            militaryBuildings_.push_back(getCustomBuilding(i));
    }
    // By soldiers, then radius; equal ones stay in the order of definition (built-in ones first)
    std::stable_sort(militaryBuildings_.begin(), militaryBuildings_.end(),
                     [this](const BuildingType lhs, const BuildingType rhs) {
                         const MilitaryValues lhsValues = GetMilitaryValues(lhs);
                         const MilitaryValues rhsValues = GetMilitaryValues(rhs);
                         if(lhsValues.soldiers != rhsValues.soldiers)
                             return lhsValues.soldiers < rhsValues.soldiers;
                         return lhsValues.radius < rhsValues.radius;
                     });
    // Land around a building reaches radius + 2 (GameWorld::RecalcTerritory), the land of another building reaches
    // its radius: they can meet if the buildings are up to 2 * the biggest radius + 2 apart. The sight of a building
    // reaches its vision
    unsigned maxRadius = std::max(HQ_RADIUS, HARBOR_RADIUS), maxVision = 0;
    for(const BuildingType bld : militaryBuildings_)
    {
        const MilitaryValues values = GetMilitaryValues(bld);
        maxRadius = std::max(maxRadius, values.radius);
        maxVision = std::max(maxVision, values.vision);
    }
    const unsigned maxDistance = std::max(2 * maxRadius + 2, maxVision);
    militarySearchSquares_ = std::max(3u, (maxDistance + MILITARY_SQUARE_SIZE - 1) / MILITARY_SQUARE_SIZE);
}

bool Content::WarehouseStores(const BuildingType bld, const GoodType good) const
{
    const CustomBuilding* building = GetBuilding(bld);
    return !building || !building->IsWarehouse() || helpers::contains(building->warehouseWares, good);
}

const CustomBuilding* Content::GetBuilding(BuildingType bld) const
{
    if(!isCustomBuilding(bld))
        return nullptr;
    const unsigned idx = getCustomBuildingIdx(bld);
    return idx < buildings_.size() ? &buildings_[idx] : nullptr;
}

const CustomWorker* Content::GetWorker(Job job) const
{
    if(!isCustomJob(job))
        return nullptr;
    const unsigned idx = getCustomJobIdx(job);
    return idx < workers_.size() ? &workers_[idx] : nullptr;
}

bool Content::IsUsed(GoodType good) const
{
    return isCustomGood(good) ? GetWare(good) != nullptr : good != GoodType::Nothing;
}

bool Content::IsUsed(BuildingType bld) const
{
    if(isCustomBuilding(bld))
        return GetBuilding(bld) != nullptr;
    return bld != BuildingType::Nothing9 && builtin_[static_cast<unsigned>(bld)].enabled;
}

bool Content::IsUsed(Job job) const
{
    return !isCustomJob(job) || GetWorker(job) != nullptr;
}

bool Content::IsKnowledgeMedium(const GoodType good) const
{
    return helpers::contains(knowledgeMedia_, good);
}

KnowledgePoints Content::GetKnowledgeOf(GoodType good) const
{
    const CustomWare* ware = GetWare(good);
    return ware ? ware->knowledge : KnowledgePoints{};
}

unsigned Content::GetMediaFactor(const GoodType medium, const BuildingType bld) const
{
    const auto it = mediaFactorsOfWares_.find(std::make_pair(medium, bld));
    return it != mediaFactorsOfWares_.end() ? it->second : mediaFactors_[bld];
}

void Content::resolveMediaFactors(const WorldDescription& desc)
{
    // Gebäude: Lager 0,5 und Bibliotheken 1, wenn mediaFactor nichts anderes sagt
    for(const BuildingType bld : {BuildingType::Headquarters, BuildingType::Storehouse, BuildingType::HarborBuilding})
        mediaFactors_[bld] = DEFAULT_WAREHOUSE_MEDIA_FACTOR;
    for(const auto& entry : desc.warehouseMediaFactor)
    {
        const auto bld = FindBuilding(entry.first, true);
        if(!bld || !BuildingProperties::IsWareHouse(*bld))
            throw GameDataError("mediaFactor of building '" + entry.first
                                + "': it is no warehouse (Headquarters, Storehouse, HarborBuilding)");
        mediaFactors_[*bld] = entry.second;
    }
    for(unsigned i = 0; i < desc.workshops.size(); ++i)
    {
        const CustomBuilding& building = buildings_[i];
        if(building.IsLibrary() || building.IsWarehouse())
        {
            mediaFactors_[getCustomBuilding(i)] = desc.workshops[i].mediaFactor.value_or(
              building.IsLibrary() ? DEFAULT_LIBRARY_MEDIA_FACTOR : DEFAULT_WAREHOUSE_MEDIA_FACTOR);
        }
    }
    // Ausnahmen einzelner Waren
    for(unsigned i = 0; i < desc.wares.size(); ++i)
    {
        for(const auto& entry : desc.wares[i].mediaFactor)
        {
            const std::string context = "Ware '" + desc.wares[i].name + "': mediaFactor of '" + entry.first + "'";
            const auto bld = FindBuilding(entry.first, true);
            if(!bld)
                throw GameDataError(context + ": unknown building");
            const CustomBuilding* custom = GetBuilding(*bld);
            if(!BuildingProperties::IsWareHouse(*bld) && !(custom && (custom->IsLibrary() || custom->IsWarehouse())))
                throw GameDataError(context + ": only warehouses and libraries store knowledge media");
            mediaFactorsOfWares_[std::make_pair(getCustomGood(i), *bld)] = entry.second;
        }
    }
}

bool Content::Matches(GoodType good, const TagQuery& query) const
{
    const std::vector<std::string>& tags = tags_[good];
    if(tags.empty())
        return false;
    return std::all_of(query.begin(), query.end(),
                       [&tags](const std::string& tag) { return helpers::contains(tags, tag); });
}

std::vector<GoodType> Content::FindWares(const TagQuery& query) const
{
    std::vector<GoodType> result;
    for(const auto good : helpers::enumRange<GoodType>())
    {
        if(Matches(good, query))
            result.push_back(good);
    }
    return result;
}

BuildingCosts Content::makeBuiltinCost(const BuildingType bld) const
{
    BuildingCosts result;
    const BuildingCost cost = BUILTIN_BUILDING_COSTS[static_cast<unsigned>(bld)];
    const auto add = [&](const GoodType good, const uint8_t amount) {
        if(amount == 0)
            return;
        CostEntry entry;
        entry.tags = {getIdentifier(good)};
        entry.wares = FindWares(entry.tags);
        if(entry.wares.empty())
            entry.wares = {good};
        entry.amount = amount;
        result.push_back(std::move(entry));
    };
    add(GoodType::Boards, cost.boards);
    add(GoodType::Stones, cost.stones);
    return result;
}

BuildingCosts Content::resolveCost(const std::vector<CostDesc>& desc, const std::string& context) const
{
    BuildingCosts result;
    for(const CostDesc& entryDesc : desc)
    {
        CostEntry entry;
        entry.tags = entryDesc.tags;
        entry.wares = FindWares(entryDesc.tags);
        if(entry.wares.empty())
            throw GameDataError(context + ": " + joinTags(entryDesc.tags) + " matches no ware");
        entry.amount = static_cast<uint8_t>(entryDesc.amount);
        result.push_back(std::move(entry));
    }
    if(result.empty())
        throw GameDataError(context + ": construction costs are missing");
    return result;
}

std::optional<Tool> Content::GetToolTypeOf(const GoodType good) const
{
    std::optional<Tool> result;
    for(const auto tool : helpers::enumRange<Tool>())
    {
        // A built-in tool is always of its type, also when it was renamed (rttr:SetWare)
        if(TOOL_TO_GOOD[tool] == good)
            return tool;
    }
    if(tags_[good].empty())
        return result;
    // Identifiers of the built-in tools (the original ones, they are no custom wares), built only once
    static const helpers::EnumArray<std::string, Tool> toolIds = [] {
        helpers::EnumArray<std::string, Tool> ids;
        for(const auto tool : helpers::enumRange<Tool>())
            ids[tool] = getIdentifier(TOOL_TO_GOOD[tool]);
        return ids;
    }();
    for(const auto tool : helpers::enumRange<Tool>())
    {
        if(helpers::contains(tags_[good], toolIds[tool]))
        {
            if(result)
                return std::nullopt;
            result = tool;
        }
    }
    return result;
}

std::optional<GoodType> Content::FindGood(const std::string& identifier) const
{
    // Renamed built-in wares (rttr:SetWare) are only found by their new identifier
    for(const auto good : helpers::enumRange<GoodType>())
    {
        if(!identifier.empty() && builtinNames_[good] == identifier)
            return good;
    }
    if(const auto good = goodFromIdentifier(identifier))
    {
        if(!builtinNames_[*good].empty())
            return std::nullopt;
        return good;
    }
    for(unsigned i = 0; i < wares_.size(); ++i)
    {
        if(wares_[i].name == identifier)
            return getCustomGood(i);
    }
    return std::nullopt;
}

std::optional<BuildingType> Content::FindBuilding(const std::string& identifier, bool allowHeadquarters) const
{
    if(const auto bld = buildingFromIdentifier(identifier, allowHeadquarters))
        return bld;
    for(unsigned i = 0; i < buildings_.size(); ++i)
    {
        if(buildings_[i].name == identifier)
            return getCustomBuilding(i);
    }
    return std::nullopt;
}

std::optional<unsigned> Content::FindMapObject(const std::string& identifier) const
{
    for(unsigned i = 0; i < mapObjects_.size(); ++i)
    {
        if(mapObjects_[i].name == identifier)
            return i;
    }
    return std::nullopt;
}

std::optional<unsigned> Content::FindCollectable(const std::string& identifier) const
{
    const std::optional<unsigned> object = FindMapObject(identifier);
    return !object && identifier == "stones" ? std::optional<unsigned>(STONE_PILES) : object;
}

std::string Content::GetCollectableTitle(const unsigned objIdx) const
{
    if(objIdx == STONE_PILES)
        return _("Stone piles");
    const CustomMapObject* object = GetMapObject(objIdx);
    return object ? object->title : std::string(_("Map object"));
}

const CustomOre* Content::GetOre(ResourceType type) const
{
    if(!isCustomOre(type))
        return nullptr;
    const unsigned idx = getCustomOreIdx(type);
    return idx < ores_.size() ? &ores_[idx] : nullptr;
}

std::optional<ResourceType> Content::FindOre(const std::string& identifier) const
{
    for(unsigned i = 0; i < ores_.size(); ++i)
    {
        if(ores_[i].name == identifier)
            return getCustomOre(i);
    }
    return std::nullopt;
}

void Content::initBuiltinTrees()
{
    trees_.clear();
    const std::vector<std::string>& names = getMapGenTreeNames();
    for(unsigned i = 0; i < NUM_BUILTIN_TREE_SPECIES; ++i)
    {
        TreeSpecies species;
        species.name = species.title = names[i];
        species.look = i;
        // Die Ananas liefert im Original kein Holz
        species.fellable = species.name != "Pineapple";
        trees_.push_back(species);
    }
    // Die eingebauten Tierarten in der Reihenfolge von Species
    animals_.clear();
    static const std::array<const char*, NUM_BUILTIN_ANIMAL_KINDS> animalNames = {
      "PolarBear", "RabbitWhite", "RabbitGrey", "Fox", "Stag", "Deer", "Duck", "Sheep"};
    for(unsigned i = 0; i < NUM_BUILTIN_ANIMAL_KINDS; ++i)
    {
        AnimalKind kind;
        kind.name = kind.title = animalNames[i];
        kind.look = static_cast<Species>(i);
        kind.huntable = kind.look != Species::Duck;
        animals_.push_back(kind);
    }
}

GoodType Content::resolveTreeWare(const TagQuery& query, const std::string& context) const
{
    if(query.empty())
        return GoodType::Nothing;
    const std::vector<GoodType> wares = FindWares(query);
    if(wares.size() != 1u)
        throw GameDataError(context + " must match exactly 1 ware, but matches " + std::to_string(wares.size()));
    return wares.front();
}

void Content::applyTrees(const WorldDescription& desc)
{
    for(const auto& entry : desc.builtinTrees)
    {
        const std::string context = "Tree species '" + entry.first + "' (rttr:SetTree)";
        const auto idx = FindTreeSpecies(entry.first);
        if(!idx || *idx >= NUM_BUILTIN_TREE_SPECIES)
        {
            throw GameDataError(context
                                + ": not a built-in tree species (Pine, Birch, Oak, Palm1, Palm2, Pineapple, Cypress, "
                                  "Cherry, Fir; new ones with rttr:AddTree)");
        }
        TreeSpecies& species = trees_[*idx];
        if(entry.second.title)
            species.title = *entry.second.title;
        species.wood = resolveTreeWare(entry.second.wood, context + ", wood");
        species.sapling = resolveTreeWare(entry.second.sapling, context + ", sapling");
        // Mit eigenem Holz ist jede Art fällbar (auch die Ananas)
        if(species.wood != GoodType::Nothing)
            species.fellable = true;
    }
    if(NUM_BUILTIN_TREE_SPECIES + desc.trees.size() > MAX_TREE_SPECIES)
    {
        throw GameDataError("At most " + std::to_string(MAX_TREE_SPECIES - NUM_BUILTIN_TREE_SPECIES)
                            + " tree species can be defined with rttr:AddTree");
    }
    for(const TreeDesc& treeDesc : desc.trees)
    {
        const std::string context = "Tree species '" + treeDesc.name + "' (rttr:AddTree)";
        if(FindTreeSpecies(treeDesc.name) || FindMapObject(treeDesc.name))
            throw GameDataError(context + " is defined twice (or is the name of a map object)");
        const auto look = FindTreeSpecies(treeDesc.look);
        if(!look || *look >= NUM_BUILTIN_TREE_SPECIES)
        {
            throw GameDataError(context + ": look must be a built-in tree species (Pine, Birch, Oak, Palm1, Palm2, "
                                + "Pineapple, Cypress, Cherry, Fir), not '" + treeDesc.look + "'");
        }
        TreeSpecies species;
        species.name = treeDesc.name;
        species.title = treeDesc.title;
        species.look = *look;
        species.tint = treeDesc.tint;
        species.wood = resolveTreeWare(treeDesc.wood, context + ", wood");
        species.sapling = resolveTreeWare(treeDesc.sapling, context + ", sapling");
        species.fellable = treeDesc.fellable;
        trees_.push_back(species);
    }
    // Ein Setzling gehört zu genau einer Art (der Förster muss wissen, was er pflanzt)
    for(unsigned i = 0; i < trees_.size(); ++i)
    {
        for(unsigned j = i + 1; j < trees_.size(); ++j)
        {
            if(trees_[i].sapling != GoodType::Nothing && trees_[i].sapling == trees_[j].sapling)
            {
                throw GameDataError("Tree species '" + trees_[j].name + "': the sapling '"
                                    + getIdentifierOf(trees_[j].sapling) + "' is already the sapling of '"
                                    + trees_[i].name + "'");
            }
        }
    }
}

void Content::applyAnimals(const WorldDescription& desc)
{
    if(desc.animals.size() > MAX_CUSTOM_ANIMALS)
        throw GameDataError("At most " + std::to_string(MAX_CUSTOM_ANIMALS)
                            + " animals can be defined (rttr:AddAnimal)");
    for(const AnimalDesc& animalDesc : desc.animals)
    {
        const std::string context = "Animal '" + animalDesc.name + "' (rttr:AddAnimal)";
        if(!FindAnimalKinds(animalDesc.name).empty())
            throw GameDataError(context + " is defined twice (or is the name of a built-in animal)");
        const std::vector<unsigned> look = FindAnimalKinds(animalDesc.look);
        if(look.empty() || look.front() >= NUM_BUILTIN_ANIMAL_KINDS)
        {
            throw GameDataError(context + ": look must be a built-in animal (PolarBear, RabbitWhite, RabbitGrey, Fox, "
                                + "Stag, Deer, Duck, Sheep), not '" + animalDesc.look + "'");
        }
        AnimalKind kind;
        kind.name = animalDesc.name;
        kind.title = animalDesc.title;
        kind.look = static_cast<Species>(look.front());
        kind.tint = animalDesc.tint;
        kind.yield = animalDesc.yield;
        // Tiere auf dem Wasser erreicht der Jäger nicht
        kind.huntable = animalDesc.huntable && kind.look != Species::Duck;
        animals_.push_back(kind);
    }
}

std::vector<unsigned> Content::FindAnimalKinds(const std::string& identifier) const
{
    std::vector<unsigned> result;
    for(unsigned i = 0; i < animals_.size(); ++i)
    {
        // Rabbit heißt in den Zonenpaketen der Hase, das Spiel hat ihn in zwei Farben
        if(animals_[i].name == identifier
           || (identifier == "Rabbit" && i < NUM_BUILTIN_ANIMAL_KINDS
               && (animals_[i].look == Species::RabbitWhite || animals_[i].look == Species::RabbitGrey)))
            result.push_back(i);
    }
    return result;
}

std::vector<unsigned> Content::resolveAnimals(const std::vector<std::string>& names, const std::string& context) const
{
    std::vector<unsigned> result;
    for(const std::string& name : names)
    {
        const std::vector<unsigned> kinds = FindAnimalKinds(name);
        if(kinds.empty())
            throw GameDataError(context + ": unknown animal '" + name + "' (rttr:AddAnimal in mapobjects.lua)");
        result.insert(result.end(), kinds.begin(), kinds.end());
    }
    return result;
}

void Content::applyCapture(LuaWork& work, BldWorkDescription& workDesc, const std::vector<RecipeDesc>& recipes,
                           const CaptureDesc& desc, const std::string& context)
{
    Capture capture;
    capture.count = desc.count;
    capture.radius = desc.radius;
    capture.grazeRadius = desc.grazeRadius;
    for(const BreedDesc& breedDesc : desc.breeds)
    {
        Breed breed;
        breed.animals = resolveAnimals(breedDesc.animals, context + ", capture");
        for(const unsigned kind : breed.animals)
        {
            if(animals_[kind].look == Species::Duck)
                throw GameDataError(context + ", capture: '" + animals_[kind].name + "' lives on the water");
        }
        const std::vector<GoodType> wares = FindWares(breedDesc.ware);
        if(wares.size() != 1u)
        {
            throw GameDataError(context + ", capture: ware must match exactly 1 ware, but matches "
                                + std::to_string(wares.size()));
        }
        breed.ware = wares.front();
        if(helpers::contains_if(capture.breeds, [&](const Breed& other) { return other.ware == breed.ware; }))
        {
            throw GameDataError(context + ", capture: two breeds have the ware '" + getIdentifierOf(breed.ware) + "'");
        }
        if(helpers::contains_if(workDesc.inputs, [&](const InputSlot& slot) {
               return !slot.breeding && helpers::contains(slot.wares, breed.ware);
           }))
        {
            throw GameDataError(context + ", capture: the ware '" + getIdentifierOf(breed.ware)
                                + "' is already an input of the building");
        }
        breed.care = GetAnimalCare(breed.ware);
        capture.breeds.push_back(std::move(breed));
    }
    // Die Art jeder Gruppe
    for(const RecipeDesc& recipe : recipes)
    {
        unsigned breed = 0;
        if(!recipe.breed.empty())
        {
            const auto it = std::find_if(capture.breeds.begin(), capture.breeds.end(), [&](const Breed& other) {
                return getIdentifierOf(other.ware) == recipe.breed;
            });
            if(it == capture.breeds.end())
                throw GameDataError(context + ", breed '" + recipe.breed + "' of a recipe is not in capture (breeds)");
            breed = static_cast<unsigned>(it - capture.breeds.begin());
        } else if(capture.breeds.size() > 1u)
        {
            throw GameDataError(context
                                + ": with several breeds every recipe needs its breed, e.g. breed = \"Zebu\" (the ware "
                                  "of the breeding animal)");
        }
        work.recipeBreeds.push_back(breed);
    }
    if(recipes.empty() && capture.breeds.size() > 1u)
        throw GameDataError(context + ": several breeds need recipes with breed = ...");
    // Je Art der Eingang ihrer Zuchttiere: so viele Plätze wie Tiere. Kein Arbeitsschritt verbraucht sie
    for(unsigned b = 0; b < capture.breeds.size(); ++b)
    {
        if(!recipes.empty() && !helpers::contains(work.recipeBreeds, b))
        {
            throw GameDataError(context + ", capture: no recipe has the breed '"
                                + getIdentifierOf(capture.breeds[b].ware) + "'");
        }
        InputSlot slot;
        slot.wares = {capture.breeds[b].ware};
        slot.storage = static_cast<uint8_t>(capture.count);
        slot.breeding = true;
        slot.breed = static_cast<uint8_t>(b);
        for(const unsigned breed : work.recipeBreeds)
            slot.recipeAmounts.push_back(breed == b ? std::vector<uint16_t>(1u, slot.amount) : std::vector<uint16_t>{});
        workDesc.inputs.push_back(std::move(slot));
    }
    const bool grazes = capture.grazeRadius > 0 && helpers::contains_if(capture.breeds, [](const Breed& breed) {
                            return !breed.care.grazes.empty();
                        });
    if(grazes != helpers::contains_if(workDesc.inputs, [](const InputSlot& slot) { return slot.graze; }))
    {
        throw GameDataError(
          context
          + ": a herd needs all three: grazeRadius in capture, graze = true at its fodder (inputs) and "
            "grazes at the ware of the breeding animal");
    }
    work.capture = std::move(capture);
}

std::optional<unsigned> Content::FindTreeSpecies(const std::string& identifier) const
{
    for(unsigned i = 0; i < trees_.size(); ++i)
    {
        if(trees_[i].name == identifier)
            return i;
    }
    return std::nullopt;
}

std::optional<unsigned> Content::GetTreeOfSapling(const GoodType sapling) const
{
    if(sapling == GoodType::Nothing)
        return std::nullopt;
    for(unsigned i = 0; i < trees_.size(); ++i)
    {
        if(trees_[i].sapling == sapling)
            return i;
    }
    return std::nullopt;
}

std::vector<std::string> Content::GetSignature() const
{
    std::vector<std::string> result;
    for(const CustomWare& ware : wares_)
        result.push_back("W:" + ware.name);
    for(const CustomBuilding& bld : buildings_)
        result.push_back("B:" + bld.name);
    for(const CustomMapObject& obj : mapObjects_)
        result.push_back("O:" + obj.name);
    for(const CustomOre& ore : ores_)
        result.push_back("R:" + ore.name);
    for(unsigned i = NUM_BUILTIN_TREE_SPECIES; i < trees_.size(); ++i)
        result.push_back("T:" + trees_[i].name);
    for(unsigned i = NUM_BUILTIN_ANIMAL_KINDS; i < animals_.size(); ++i)
        result.push_back("A:" + animals_[i].name);
    return result;
}

bool Content::IsCompatibleTo(const std::vector<std::string>& savedSignature) const
{
    std::vector<std::string> savedWares, savedBuildings, savedObjects, savedOres, savedTrees, savedAnimals;
    for(const std::string& entry : savedSignature)
    {
        if(entry.compare(0, 2, "A:") == 0)
        {
            savedAnimals.push_back(entry.substr(2));
            continue;
        }
        if(entry.compare(0, 2, "T:") == 0)
        {
            savedTrees.push_back(entry.substr(2));
            continue;
        }
        if(entry.compare(0, 2, "W:") == 0)
            savedWares.push_back(entry.substr(2));
        else if(entry.compare(0, 2, "B:") == 0)
            savedBuildings.push_back(entry.substr(2));
        else if(entry.compare(0, 2, "O:") == 0)
            savedObjects.push_back(entry.substr(2));
        else if(entry.compare(0, 2, "R:") == 0)
            savedOres.push_back(entry.substr(2));
        else
            return false;
    }
    if(savedWares.size() > wares_.size() || savedBuildings.size() > buildings_.size()
       || savedObjects.size() > mapObjects_.size() || savedOres.size() > ores_.size()
       || NUM_BUILTIN_TREE_SPECIES + savedTrees.size() > trees_.size()
       || NUM_BUILTIN_ANIMAL_KINDS + savedAnimals.size() > animals_.size())
        return false;
    for(unsigned i = 0; i < savedAnimals.size(); ++i)
    {
        if(savedAnimals[i] != animals_[NUM_BUILTIN_ANIMAL_KINDS + i].name)
            return false;
    }
    for(unsigned i = 0; i < savedTrees.size(); ++i)
    {
        if(savedTrees[i] != trees_[NUM_BUILTIN_TREE_SPECIES + i].name)
            return false;
    }
    for(unsigned i = 0; i < savedOres.size(); ++i)
    {
        if(savedOres[i] != ores_[i].name)
            return false;
    }
    for(unsigned i = 0; i < savedObjects.size(); ++i)
    {
        if(savedObjects[i] != mapObjects_[i].name)
            return false;
    }
    for(unsigned i = 0; i < savedWares.size(); ++i)
    {
        if(savedWares[i] != wares_[i].name)
            return false;
    }
    for(unsigned i = 0; i < savedBuildings.size(); ++i)
    {
        if(savedBuildings[i] != buildings_[i].name)
            return false;
    }
    return true;
}

const Content& getActiveContent()
{
    static const Content emptyContent;
    const auto& content = activeContentPtr();
    return content ? *content : emptyContent;
}

void setActiveContent(std::shared_ptr<const Content> content)
{
    activeContentPtr() = std::move(content);
}

void resetActiveContent(const Content* content)
{
    if(activeContentPtr().get() == content)
        activeContentPtr().reset();
}

GoodType getTransportLike(GoodType good)
{
    if(!isCustomGood(good))
        return good;
    const CustomWare* ware = getActiveContent().GetWare(good);
    return ware ? ware->transportLike : GoodType::Stones;
}

GoodType getLook(GoodType good)
{
    if(!isCustomGood(good))
        return good;
    const CustomWare* ware = getActiveContent().GetWare(good);
    return ware ? ware->look : GoodType::Stones;
}

BuildingType getLook(BuildingType bld)
{
    if(!isCustomBuilding(bld))
        return getActiveContent().GetBuiltinLook(bld);
    const CustomBuilding* building = getActiveContent().GetBuilding(bld);
    return building ? building->look : BuildingType::Woodcutter;
}

Job getLook(Job job)
{
    if(!isCustomJob(job))
        return getActiveContent().GetBuiltinJobLook(job);
    const CustomWorker* worker = getActiveContent().GetWorker(job);
    return worker ? worker->look : Job::Helper;
}

} // namespace civ

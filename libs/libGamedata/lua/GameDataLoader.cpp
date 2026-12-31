// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameDataLoader.h"
#include "CheckedLuaTable.h"
#include "RttrConfig.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "gameData/EdgeDesc.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TechnologyDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "s25util/Log.h"
#include <kaguya/kaguya.hpp>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bfs = boost::filesystem;

GameDataLoader::GameDataLoader(WorldDescription& worldDesc, const boost::filesystem::path& basePath)
    : worldDesc_(worldDesc), basePath_(basePath.lexically_normal().make_preferred()), curIncludeDepth_(0)
{
    Register(lua);

    lua["rttr"] = this;
    lua["include"] = kaguya::function([this](const std::string& file) { Include(file); });
}

GameDataLoader::GameDataLoader(WorldDescription& worldDesc)
    : GameDataLoader(worldDesc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "world")
{}

GameDataLoader::~GameDataLoader() = default;

bool GameDataLoader::Load()
{
    curFile_ = basePath_ / "default.lua";
    curIncludeDepth_ = 0;
    return loadScript(curFile_) && CheckMapGen();
}

void GameDataLoader::Register(kaguya::State& state)
{
    state["RTTRGameData"].setClass(kaguya::UserdataMetatable<GameDataLoader, LuaInterfaceBase>()
                                     .addFunction("AddLandscape", &GameDataLoader::AddLandscape)
                                     .addFunction("AddTerrainEdge", &GameDataLoader::AddTerrainEdge)
                                     .addFunction("AddTerrain", &GameDataLoader::AddTerrain)
                                     .addFunction("AddTechnology", &GameDataLoader::AddTechnology)
                                     .addFunction("SetBuildingKnowledge", &GameDataLoader::SetBuildingKnowledge)
                                     .addFunction("SetAIExpandingBuildings", &GameDataLoader::SetAIExpandingBuildings)
                                     .addFunction("SetAIStartStockNoSurplus", &GameDataLoader::SetAIStartStockNoSurplus)
                                     .addFunction("SetAIStorageFull", &GameDataLoader::SetAIStorageFull)
                                     .addFunction("SetWarehouseCapacity", &GameDataLoader::SetWarehouseCapacity)
                                     .addFunction("SetFlagWorkLimit", &GameDataLoader::SetFlagWorkLimit)
                                     .addFunction("SetTransport", &GameDataLoader::SetTransport)
                                     .addFunction("SetVolumes", &GameDataLoader::SetVolumes)
                                     .addFunction("AddTransportGear", &GameDataLoader::AddTransportGear)
                                     .addFunction("AddEffect", &GameDataLoader::AddEffect)
                                     .addFunction("AddNeed", &GameDataLoader::AddNeed)
                                     .addFunction("AddEstate", &GameDataLoader::AddEstate)
                                     .addFunction("SetPopulation", &GameDataLoader::SetPopulation)
                                     .addFunction("SetStartWares", &GameDataLoader::SetStartWares)
                                     .addFunction("SetFertilizer", &GameDataLoader::SetFertilizer)
                                     .addFunction("SetPlantGrowth", &GameDataLoader::SetPlantGrowth)
                                     .addFunction("SetFishGrounds", &GameDataLoader::SetFishGrounds)
                                     .addFunction("SetRecruitment", &GameDataLoader::SetRecruitment)
                                     .addFunction("AddWare", &GameDataLoader::AddWare)
                                     .addFunction("SetWare", &GameDataLoader::SetWare)
                                     .addFunction("AddWorkshop", &GameDataLoader::AddWorkshop)
                                     .addFunction("SetBuilding", &GameDataLoader::SetBuilding)
                                     .addFunction("AddMapObject", &GameDataLoader::AddMapObject)
                                     .addFunction("AddTree", &GameDataLoader::AddTree)
                                     .addFunction("AddAnimal", &GameDataLoader::AddAnimal)
                                     .addFunction("SetTree", &GameDataLoader::SetTree)
                                     .addFunction("AddOre", &GameDataLoader::AddOre)
                                     .addFunction("AddToolMaterial", &GameDataLoader::AddToolMaterial)
                                     .addFunction("AddTool", &GameDataLoader::AddTool)
                                     .addFunction("SetBuildingTools", &GameDataLoader::SetBuildingTools)
                                     .addFunction("SetToolReorder", &GameDataLoader::SetToolReorder)
                                     .addFunction("SetBuildingOutputRatio", &GameDataLoader::SetBuildingOutputRatio)
                                     .addFunction("SetBuildingCost", &GameDataLoader::SetBuildingCost)
                                     .addFunction("SetMapClimate", &GameDataLoader::SetMapClimate)
                                     .addFunction("AddMapZone", &GameDataLoader::AddMapZone)
                                     .addFunction("AddMapResource", &GameDataLoader::AddMapResource));
}

class LuaIncludeError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

void GameDataLoader::Include(const std::string& filepath)
{
    try
    {
        constexpr int maxIncludeDepth = 10;
        // Protect against cycles and stack overflows
        if(curIncludeDepth_ >= maxIncludeDepth)
            throw LuaIncludeError(helpers::format("Maximum include depth of %1% is reached!", maxIncludeDepth));
        const auto isAllowedChar = [](const char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '/'
                   || c == '.';
        };
        if(helpers::contains_if(filepath, [isAllowedChar](const char c) { return !isAllowedChar(c); }))
            throw LuaIncludeError("It contains disallowed chars. Allowed: alpha-numeric, underscore, slash and dot.");
        if(bfs::path(filepath).is_absolute())
            throw LuaIncludeError("Path to file must be relative to current file");
        bfs::path absFilePath = bfs::absolute(filepath, curFile_.parent_path());
        if(!bfs::is_regular_file(absFilePath))
            throw LuaIncludeError("File not found!");

        // Normalize for below check against basePath
        absFilePath = absFilePath.lexically_normal().make_preferred();
        if(absFilePath.extension() != ".lua")
            throw LuaIncludeError("File must have .lua as the extension!");
        if(absFilePath.string().find(basePath_.string()) != 0)
            throw LuaIncludeError("File is outside the lua data directory!");
        const auto oldCurFile = curFile_;
        curFile_ = absFilePath;
        ++curIncludeDepth_;
        const bool fileLoaded = loadScript(absFilePath);
        curFile_ = oldCurFile;
        RTTR_Assert(curIncludeDepth_ > 0);
        --curIncludeDepth_;
        if(!fileLoaded)
            throw std::runtime_error(helpers::format("Include file '%1%' cannot be included", filepath));
    } catch(const LuaIncludeError& e)
    {
        throw std::runtime_error(helpers::format("Include file '%1%' cannot be included: %2%", filepath, e.what()));
    }
}

void GameDataLoader::AddLandscape(const kaguya::LuaTable& data)
{
    worldDesc_.landscapes.add(LandscapeDesc(data, worldDesc_));
}

void GameDataLoader::AddTerrainEdge(const kaguya::LuaTable& data)
{
    worldDesc_.edges.add(EdgeDesc(data, worldDesc_));
}

void GameDataLoader::AddTerrain(const kaguya::LuaTable& data)
{
    worldDesc_.terrain.add(TerrainDesc(data, worldDesc_));
}

void GameDataLoader::AddTechnology(const kaguya::LuaTable& data)
{
    worldDesc_.technologies.add(TechnologyDesc(data, worldDesc_));
}

void GameDataLoader::AddWare(const kaguya::LuaTable& data)
{
    worldDesc_.wares.emplace_back(data);
}

void GameDataLoader::SetWare(const kaguya::LuaTable& data)
{
    if(data.keys<std::string>().size() != data.keys<kaguya::LuaRef>().size())
        throw GameDataError("rttr:SetWare expects a table like { Wood = { name = \"PineLog\", kind = { \"Wood\" } } }");
    for(const std::string& ware : data.keys<std::string>())
    {
        const kaguya::LuaRef value = data[ware];
        if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        {
            throw GameDataError("Built-in ware '" + ware
                                + "' (rttr:SetWare) must be a table like { name = \"PineLog\", kind = { \"Wood\" } }");
        }
        if(!worldDesc_.builtinWares.emplace(ware, parseBuiltinWare(value.get<kaguya::LuaTable>(), ware)).second)
            throw GameDataError("Built-in ware '" + ware + "' (rttr:SetWare) is defined twice");
    }
}

void GameDataLoader::AddWorkshop(const kaguya::LuaTable& data)
{
    WorkshopDesc workshop(data);
    // Knowledge points of the workshop (built-in buildings: rttr:SetBuilding)
    if(workshop.knowledge && !worldDesc_.buildingKnowledge.emplace(workshop.name, *workshop.knowledge).second)
        throw GameDataError("Knowledge of building '" + workshop.name + "' is defined twice");
    worldDesc_.workshops.push_back(std::move(workshop));
}

void GameDataLoader::SetBuilding(const kaguya::LuaTable& data)
{
    BuiltinBuildingDesc building(data);
    const std::string context = "Building '" + building.name + "' (rttr:SetBuilding)";
    for(const BuiltinBuildingDesc& other : worldDesc_.builtinBuildings)
    {
        if(other.name == building.name)
            throw GameDataError(context + " is set twice");
    }
    // Values that existed before rttr:SetBuilding keep their tables (checked by the game)
    if(building.cost && !worldDesc_.buildingCosts.emplace(building.name, *building.cost).second)
        throw GameDataError(context + ": construction costs are defined twice");
    if(building.knowledge && !worldDesc_.buildingKnowledge.emplace(building.name, *building.knowledge).second)
        throw GameDataError(context + ": knowledge points are defined twice");
    if(building.tools && !worldDesc_.buildingTools.emplace(building.name, *building.tools).second)
        throw GameDataError(context + ": tools are defined twice");
    if(building.outputRatio && !worldDesc_.buildingOutputRatios.emplace(building.name, *building.outputRatio).second)
        throw GameDataError(context + ": the output ratio is defined twice");
    if(building.warehouseCapacity
       && !worldDesc_.warehouseCapacity.emplace(building.name, *building.warehouseCapacity).second)
        throw GameDataError(context + ": the warehouse capacity is defined twice");
    if(building.mediaFactor)
        worldDesc_.warehouseMediaFactor[building.name] = *building.mediaFactor;
    worldDesc_.builtinBuildings.push_back(std::move(building));
}

void GameDataLoader::AddMapObject(const kaguya::LuaTable& data)
{
    worldDesc_.mapObjects.emplace_back(data);
}

void GameDataLoader::AddOre(const kaguya::LuaTable& data)
{
    worldDesc_.ores.emplace_back(data);
}

void GameDataLoader::AddTree(const kaguya::LuaTable& data)
{
    worldDesc_.trees.emplace_back(data);
}

void GameDataLoader::AddAnimal(const kaguya::LuaTable& data)
{
    worldDesc_.animals.emplace_back(data);
}

void GameDataLoader::SetTree(const kaguya::LuaTable& data)
{
    if(data.keys<std::string>().size() != data.keys<kaguya::LuaRef>().size())
        throw GameDataError("rttr:SetTree expects a table like { Pine = { wood = \"PineLog\" } }");
    for(const std::string& species : data.keys<std::string>())
    {
        const kaguya::LuaRef value = data[species];
        if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        {
            throw GameDataError(
              "Tree species '" + species
              + "' (rttr:SetTree) must be a table like { wood = \"PineLog\", sapling = \"PineSapling\" }");
        }
        if(!worldDesc_.builtinTrees.emplace(species, parseBuiltinTree(value.get<kaguya::LuaTable>(), species)).second)
            throw GameDataError("Tree species '" + species + "' (rttr:SetTree) is set twice");
    }
}

void GameDataLoader::AddToolMaterial(const kaguya::LuaTable& data)
{
    ToolMaterialDesc material(data);
    for(const ToolMaterialDesc& other : worldDesc_.toolMaterials)
    {
        if(other.name == material.name)
            throw GameDataError("Tool material '" + material.name + "' is defined twice");
    }
    if(worldDesc_.toolMaterials.size() >= MAX_TOOL_MATERIALS)
        throw GameDataError("At most " + std::to_string(MAX_TOOL_MATERIALS) + " tool materials are possible");
    worldDesc_.toolMaterials.push_back(std::move(material));
}

void GameDataLoader::AddTool(const kaguya::LuaTable& data)
{
    ToolDesc tool(data);
    for(const ToolDesc& other : worldDesc_.tools)
    {
        if(other.ware == tool.ware)
            throw GameDataError("Tool '" + tool.ware + "' is defined twice");
    }
    worldDesc_.tools.push_back(std::move(tool));
}

void GameDataLoader::SetBuildingTools(const kaguya::LuaTable& /*data*/)
{
    throw GameDataError("rttr:SetBuildingTools does not exist anymore: tools are set in rttr:SetBuilding{ name = "
                        "\"...\", tools = { baseSpeed = 25, tools = { \"Axe\" } } } "
                        "(workshops.lua)");
}

void GameDataLoader::SetToolReorder(unsigned percent)
{
    if(percent > 100)
        throw GameDataError("rttr:SetToolReorder: the value must be in [0, 100] (percent of the durability)");
    worldDesc_.toolReorderPercent = percent;
}

void GameDataLoader::SetBuildingCost(const kaguya::LuaTable& /*data*/)
{
    throw GameDataError("rttr:SetBuildingCost does not exist anymore: construction costs are set in rttr:SetBuilding{ "
                        "name = \"...\", cost = { ... } } "
                        "(workshops.lua)");
}

void GameDataLoader::SetBuildingOutputRatio(const kaguya::LuaTable& /*data*/)
{
    throw GameDataError("rttr:SetBuildingOutputRatio does not exist anymore: output ratios are set in "
                        "rttr:SetBuilding{ name = \"...\", outputRatio = 1.5 } "
                        "(workshops.lua)");
}

void GameDataLoader::SetMapClimate(const kaguya::LuaTable& data)
{
    if(worldDesc_.mapGen.climateSet)
        throw GameDataError("Map climate (rttr:SetMapClimate) is defined twice");
    worldDesc_.mapGen.climate = MapClimateDesc(data);
    worldDesc_.mapGen.climateSet = true;
}

void GameDataLoader::AddMapZone(const kaguya::LuaTable& data)
{
    MapZoneDesc zone(data);
    if(worldDesc_.mapGen.getZoneIndex(zone.name) >= 0)
        throw GameDataError("Map zone '" + zone.name + "' is defined twice");
    if(worldDesc_.mapGen.zones.size() >= 32)
        throw GameDataError("At most 32 map zones are possible");
    worldDesc_.mapGen.zones.push_back(zone);
}

void GameDataLoader::AddMapResource(const kaguya::LuaTable& data)
{
    MapResourceDesc resource(data);
    for(const MapResourceDesc& other : worldDesc_.mapGen.resources)
    {
        if(other.name == resource.name)
            throw GameDataError("Map resource '" + resource.name + "' is defined twice");
    }
    worldDesc_.mapGen.resources.push_back(resource);
}

bool GameDataLoader::CheckMapGen()
{
    for(const MapResourceDesc& resource : worldDesc_.mapGen.resources)
    {
        for(const std::string& zone : resource.zones)
        {
            if(worldDesc_.mapGen.getZoneIndex(zone) < 0)
            {
                log("Invalid game data: Map resource '" + resource.name + "': unknown zone '" + zone
                    + "' (see rttr:AddMapZone)");
                return false;
            }
        }
    }
    return true;
}

void GameDataLoader::SetBuildingKnowledge(const kaguya::LuaTable& /*data*/)
{
    throw GameDataError("rttr:SetBuildingKnowledge does not exist anymore: knowledge points are set in "
                        "rttr:SetBuilding{ name = \"...\", knowledge = { IWP = 2 } } "
                        "(workshops.lua)");
}

void GameDataLoader::SetAIExpandingBuildings(const kaguya::LuaTable&)
{
    // Die Expansionsliste ist entfallen (Nutzer, 2026-12-14): Jedes Gebäude darf ein expandierender Auftrag sein. Ein
    // alter Aufruf ist ein Ladefehler mit Hinweis statt eines unbekannten Befehls
    throw GameDataError("rttr:SetAIExpandingBuildings was removed: the AI may build every building to make the economy "
                        "bigger. Delete the call (ai.lua)");
}

void GameDataLoader::SetAIStorageFull(const unsigned percent)
{
    if(percent < 1 || percent > 100)
        throw GameDataError("rttr:SetAIStorageFull: the value must be in [1, 100] (percent of the capacity)");
    worldDesc_.aiStorageFullPercent = percent;
}

void GameDataLoader::SetWarehouseCapacity(const kaguya::LuaTable& /*data*/)
{
    throw GameDataError("rttr:SetWarehouseCapacity does not exist anymore: warehouse capacities are set in "
                        "rttr:SetBuilding{ name = \"...\", warehouse = { capacity = 400 } } "
                        "(workshops.lua)");
}

void GameDataLoader::SetFertilizer(const kaguya::LuaTable& data)
{
    if(worldDesc_.fertilizer)
        throw GameDataError("Fertilizer (rttr:SetFertilizer) is defined twice");
    worldDesc_.fertilizer = FertilizerDesc(data);
}

void GameDataLoader::SetPlantGrowth(const kaguya::LuaTable& data)
{
    if(worldDesc_.plantGrowth)
        throw GameDataError("Plant growth (rttr:SetPlantGrowth) is defined twice");
    worldDesc_.plantGrowth = PlantGrowthDesc(data);
}

void GameDataLoader::SetFishGrounds(const kaguya::LuaTable& data)
{
    if(worldDesc_.fishGrounds)
        throw GameDataError("Fish grounds (rttr:SetFishGrounds) are defined twice");
    worldDesc_.fishGrounds = FishGroundsDesc(data);
}

void GameDataLoader::SetRecruitment(const kaguya::LuaTable& data)
{
    const std::string context = "Wares to recruit a soldier (rttr:SetRecruitment)";
    if(!worldDesc_.recruitment.empty())
        throw GameDataError(context + " are defined twice");
    // Jeder Eintrag ist eine Tag-Abfrage: "Weapon" oder { "Weapon", "Bronze" }
    for(const kaguya::LuaRef& entry : data.values())
        worldDesc_.recruitment.push_back(parseTagQuery(entry, context));
    if(worldDesc_.recruitment.empty())
        throw GameDataError(context + ": the list is empty");
}

void GameDataLoader::SetFlagWorkLimit(const unsigned numWares)
{
    if(numWares < 1 || numWares > 8)
        throw GameDataError("rttr:SetFlagWorkLimit: the value must be in [1, 8] (a flag holds 8 wares)");
    worldDesc_.flagWorkLimit = numWares;
}

void GameDataLoader::SetTransport(const kaguya::LuaTable& data)
{
    const std::string context = "Transport (rttr:SetTransport)";
    if(worldDesc_.isTransportSet)
        throw GameDataError(context + " is set twice");
    worldDesc_.isTransportSet = true;
    TransportDesc& desc = worldDesc_.transport;
    CheckedLuaTable luaData(data);
    const auto read = [&](unsigned& value, const char* key, const unsigned min, const unsigned max) {
        const auto newValue = luaData.getOptional<double>(key);
        if(!newValue)
            return;
        if(*newValue != std::floor(*newValue) || *newValue < min || *newValue > max)
        {
            throw GameDataError(context + ": " + key + " must be a whole number in [" + std::to_string(min) + ", "
                                + std::to_string(max) + "]");
        }
        value = static_cast<unsigned>(*newValue);
    };
    if(const auto capacity = luaData.getOptional<double>("capacity"))
        desc.capacity = parseHundredths(*capacity, 0.5, 100, context + ": capacity");
    read(desc.maxDistance, "maxDistance", 10, 1000);
    read(desc.porterDistance, "porterDistance", 10, 1000);
    if(desc.porterDistance < desc.maxDistance)
        throw GameDataError(context + ": porterDistance must not be smaller than maxDistance");
    read(desc.collectDelay, "collectDelay", 0, 3600);
    read(desc.fullFlag, "fullFlag", 1, 8);
    read(desc.hireDelay, "hireDelay", 0, 3600);
    read(desc.lossLimit, "lossLimit", 0, 600);
    read(desc.assistDelay, "assistDelay", 0, 3600);
    read(desc.urgentDelay, "urgentDelay", 0, 3600);
    read(desc.detour, "detour", 0, 100);
    read(desc.helpSpeed, "helpSpeed", 0, 1000);
    luaData.checkUnused();
}

void GameDataLoader::SetVolumes(const kaguya::LuaTable& data)
{
    if(worldDesc_.wareVolumes)
        throw GameDataError("Volumes of the wares (rttr:SetVolumes) are defined twice");
    worldDesc_.wareVolumes = WareVolumesDesc(data);
}

void GameDataLoader::AddTransportGear(const kaguya::LuaTable& data)
{
    TransportGearDesc gear(data);
    for(const TransportGearDesc& other : worldDesc_.transportGear)
    {
        if(other.ware == gear.ware)
            throw GameDataError("Transport gear '" + gear.ware + "' is defined twice");
    }
    worldDesc_.transportGear.push_back(std::move(gear));
}

void GameDataLoader::AddEffect(const kaguya::LuaTable& data)
{
    EffectDesc effect(data);
    for(const EffectDesc& other : worldDesc_.effects)
    {
        if(other.name == effect.name)
            throw GameDataError("Effect '" + effect.name + "' is defined twice");
    }
    if(worldDesc_.effects.size() >= MAX_EFFECTS)
        throw GameDataError("There can be at most " + std::to_string(MAX_EFFECTS) + " effects (rttr:AddEffect)");
    worldDesc_.effects.push_back(std::move(effect));
}

void GameDataLoader::AddNeed(const kaguya::LuaTable& data)
{
    NeedDesc need(data);
    for(const NeedDesc& other : worldDesc_.needs)
    {
        if(other.name == need.name)
            throw GameDataError("Need '" + need.name + "' is defined twice");
    }
    if(worldDesc_.needs.size() >= MAX_NEEDS)
        throw GameDataError("There can be at most " + std::to_string(MAX_NEEDS) + " needs (rttr:AddNeed)");
    worldDesc_.needs.push_back(std::move(need));
}

void GameDataLoader::AddEstate(const kaguya::LuaTable& data)
{
    EstateDesc estate(data);
    for(const EstateDesc& other : worldDesc_.estates)
    {
        if(other.name == estate.name)
            throw GameDataError("Estate '" + estate.name + "' is defined twice");
    }
    if(worldDesc_.estates.size() >= MAX_ESTATES)
        throw GameDataError("There can be at most " + std::to_string(MAX_ESTATES) + " estates (rttr:AddEstate)");
    worldDesc_.estates.push_back(std::move(estate));
}

void GameDataLoader::SetPopulation(const kaguya::LuaTable& data)
{
    if(worldDesc_.population)
        throw GameDataError("Population (rttr:SetPopulation) is defined twice");
    worldDesc_.population = PopulationDesc(data);
}

void GameDataLoader::SetStartWares(const kaguya::LuaTable& data)
{
    if(worldDesc_.startWares)
        throw GameDataError("Start wares (rttr:SetStartWares) are defined twice");
    worldDesc_.startWares = StartWaresDesc(data);
}

void GameDataLoader::SetAIStartStockNoSurplus(const kaguya::LuaTable& data)
{
    const std::string context = "Start stock of the AI that is no surplus (rttr:SetAIStartStockNoSurplus)";
    if(!worldDesc_.aiStartStockNoSurplus.empty())
        throw GameDataError(context + " is defined twice");
    // Every entry is a tag query: "BasicBuildingMaterial" or { "Bretter", "Nadelholz" }
    for(const kaguya::LuaRef& entry : data.values())
        worldDesc_.aiStartStockNoSurplus.push_back(parseTagQuery(entry, context));
    if(worldDesc_.aiStartStockNoSurplus.empty())
        throw GameDataError(context + ": the list is empty");
}

void loadGameData(WorldDescription& worldDesc)

{
    GameDataLoader gdLoader(worldDesc);
    if(!gdLoader.Load())
        throw std::runtime_error("Failed to load game data");
}

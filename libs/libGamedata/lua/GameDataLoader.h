// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "LuaInterfaceBase.h"
#include <boost/filesystem/path.hpp>

namespace kaguya {
class State;
class LuaTable;
} // namespace kaguya
struct WorldDescription;

class GameDataLoader : public LuaInterfaceBase
{
public:
    GameDataLoader(WorldDescription& worldDesc, const boost::filesystem::path& basePath);
    GameDataLoader(WorldDescription& worldDesc);
    ~GameDataLoader() override;

    bool Load();

    static void Register(kaguya::State& state);

private:
    void Include(const std::string& filepath);
    void AddLandscape(const kaguya::LuaTable& data);
    void AddTerrainEdge(const kaguya::LuaTable& data);
    void AddTerrain(const kaguya::LuaTable& data);
    void AddTechnology(const kaguya::LuaTable& data);
    /// Entfallen (2026-12-14): wirft einen Ladefehler mit Hinweis
    void SetAIExpandingBuildings(const kaguya::LuaTable& data);
    void SetAIStartStockNoSurplus(const kaguya::LuaTable& data);
    void SetAIStorageFull(unsigned percent);
    void SetFlagWorkLimit(unsigned numWares);
    void SetTransport(const kaguya::LuaTable& data);
    void SetVolumes(const kaguya::LuaTable& data);
    void AddTransportGear(const kaguya::LuaTable& data);
    void AddNeed(const kaguya::LuaTable& data);
    void AddEstate(const kaguya::LuaTable& data);
    void SetPopulation(const kaguya::LuaTable& data);
    void SetFertilizer(const kaguya::LuaTable& data);
    void SetPlantGrowth(const kaguya::LuaTable& data);
    void SetFishGrounds(const kaguya::LuaTable& data);
    void SetRecruitment(const kaguya::LuaTable& data);
    void AddWare(const kaguya::LuaTable& data);
    void SetWare(const kaguya::LuaTable& data);
    void AddWorkshop(const kaguya::LuaTable& data);
    void SetBuilding(const kaguya::LuaTable& data);
    /// Functions replaced by rttr:SetBuilding: they stop the loading with a hint
    [[noreturn]] void SetBuildingCost(const kaguya::LuaTable& data);
    [[noreturn]] void SetBuildingKnowledge(const kaguya::LuaTable& data);
    [[noreturn]] void SetBuildingTools(const kaguya::LuaTable& data);
    [[noreturn]] void SetBuildingOutputRatio(const kaguya::LuaTable& data);
    [[noreturn]] void SetWarehouseCapacity(const kaguya::LuaTable& data);
    void AddMapObject(const kaguya::LuaTable& data);
    void AddOre(const kaguya::LuaTable& data);
    void AddTree(const kaguya::LuaTable& data);
    void AddAnimal(const kaguya::LuaTable& data);
    void SetTree(const kaguya::LuaTable& data);
    void SetKnowledgeDistribution(const kaguya::LuaTable& data);
    void AddToolMaterial(const kaguya::LuaTable& data);
    void AddTool(const kaguya::LuaTable& data);
    void SetToolReorder(unsigned percent);
    void SetToolMaterialPriorities(const kaguya::LuaTable& data);
    void SetMapClimate(const kaguya::LuaTable& data);
    void AddMapZone(const kaguya::LuaTable& data);
    void AddMapResource(const kaguya::LuaTable& data);
    /// Check references between the loaded definitions. Logs and returns false on errors
    bool CheckMapGen();

    WorldDescription& worldDesc_;
    boost::filesystem::path basePath_, curFile_;
    int curIncludeDepth_;
};

void loadGameData(WorldDescription& worldDesc);

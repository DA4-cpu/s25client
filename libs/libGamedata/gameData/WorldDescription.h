// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CivContentDesc.h"
#include "DescriptionContainer.h"
#include "EdgeDesc.h"
#include "LandscapeDesc.h"
#include "MapGenDesc.h"
#include "TechnologyDesc.h"
#include "TerrainDesc.h"
#include <optional>
#include <stdexcept>

struct GameDataError : public std::runtime_error
{
    GameDataError(const std::string& desc) : std::runtime_error("Invalid game data: " + desc) {}
};

struct GameDataLoadError : public std::runtime_error
{
    GameDataLoadError(const std::string& desc) : std::runtime_error("Failed to load game data: " + desc) {}
};

/// Transport im Zivilisationsmodus (rttr:SetTransport). Entfernungen in Knoten, Zeiten in Sekunden
struct TransportDesc
{
    /// Tragkraft einer Person ohne Transportmittel in Hundertsteln: So viel Volumen trägt sie auf einem Gang
    unsigned capacity = 100;
    /// Weiter geht niemand aus einem Arbeitsgebäude für eine Ware (einfache Strecke)
    unsigned maxDistance = 100;
    /// Weiter geht kein Lagerträger (einfache Strecke, mindestens maxDistance)
    unsigned porterDistance = 200;
    /// So lange bleibt eine Ware ohne Ziel an der Fahne für Käufer liegen, dann sammeln Lagerträger sie ein
    unsigned collectDelay = 30;
    /// Ab so vielen Waren kommt eine Fahne beim Einsammeln zuerst dran
    unsigned fullFlag = 6;
    /// Wartet ein Auftrag so lange und ist kein Träger des Lagers frei, stellt es einen ein
    unsigned hireDelay = 30;
    /// Hat das Holen ein Arbeitsgebäude in 10 Minuten so viel Arbeitszeit gekostet, stellt es einen Träger ein
    unsigned lossLimit = 30;
    /// Wartet ein Auftrag so lange, helfen Träger anderer Lager aus
    unsigned assistDelay = 120;
    /// Wartet ein Auftrag so lange, bekommt das Lager den nächsten freien Siedler vor allen anderen Stellen
    unsigned urgentDelay = 120;
    /// Größter Umweg für eine zusätzliche Ware
    unsigned detour = 8;
    /// Prozent mehr Arbeitstempo je Träger, der beim Beginn eines Arbeitsschritts im Haus ist
    unsigned helpSpeed = 25;
};

struct WorldDescription
{
    WorldDescription();
    ~WorldDescription();
    DescriptionContainer<LandscapeDesc> landscapes;
    DescriptionContainer<EdgeDesc> edges;
    DescriptionContainer<TerrainDesc> terrain;
    /// Tech tree of the civilization mode
    DescriptionContainer<TechnologyDesc> technologies;
    /// Knowledge points of a finished building in the civilization mode: Building identifier -> points
    std::map<std::string, KnowledgeValues> buildingKnowledge;
    /// AI of the civilization mode: tag queries of the wares whose start stock is no surplus
    /// (rttr:SetAIStartStockNoSurplus)
    std::vector<TagQuery> aiStartStockNoSurplus;
    /// AI of the civilization mode: the storage counts as full at this percentage (rttr:SetAIStorageFull)
    unsigned aiStorageFullPercent = 90;
    /// Civilization mode: wares a warehouse holds at most: building identifier -> number (warehouse = { capacity }).
    /// Warehouses not listed hold any number
    std::map<std::string, unsigned> warehouseCapacity;
    /// Civilization mode: Wissenspunktefaktor der eingebauten Lager in Zehnteln (rttr:SetBuilding, warehouse = {
    /// mediaFactor = 0.5 })
    std::map<std::string, unsigned> warehouseMediaFactor;
    /// Civilization mode: a worker puts his product at the flag only if not more than this many wares lie there
    /// afterwards (rttr:SetFlagWorkLimit). 8: every place of the flag is used (like the original)
    unsigned flagWorkLimit = 8;
    /// Transport durch Träger in Gebäuden (rttr:SetTransport)
    TransportDesc transport;
    bool isTransportSet = false;
    /// Bevölkerung (T18 „Wohnhäuser“): Effekte (rttr:AddEffect), Bedürfnisse (rttr:AddNeed), Stände (rttr:AddEstate)
    /// und Regeln (rttr:SetPopulation). Ohne Regeln leben die Siedler wie im Original in den Lagern
    std::vector<EffectDesc> effects;
    std::vector<NeedDesc> needs;
    std::vector<EstateDesc> estates;
    std::optional<PopulationDesc> population;
    /// Startwaren (rttr:SetStartWares). Nichts: die des Originals
    std::optional<StartWaresDesc> startWares;
    /// Volumen der Waren ohne eigenes (rttr:SetVolumes)
    std::optional<WareVolumesDesc> wareVolumes;
    /// Transportmittel (rttr:AddTransportGear) in der Reihenfolge der Definition
    std::vector<TransportGearDesc> transportGear;
    /// New wares of the civilization mode in order of definition
    std::vector<WareDesc> wares;
    /// Waren der Rekrutierung (rttr:SetRecruitment): Ein Soldat braucht von jedem Eintrag 1 Ware, die zu seiner
    /// Tag-Abfrage passt. Leer: 1 Schwert, 1 Schild und 1 Bier wie im Original
    std::vector<TagQuery> recruitment;
    /// Additional tags of built-in wares: Ware identifier -> tags
    std::map<std::string, BuiltinWareDesc> builtinWares;
    /// Objects on the map that workshops can collect (civilization mode) in order of definition
    std::vector<MapObjectDesc> mapObjects;
    /// Fischgründe (rttr:SetFishGrounds). Nicht gesetzt: Gefangene Fische wachsen nicht nach (Original)
    std::optional<FishGroundsDesc> fishGrounds;
    /// Ores in the mountains (civilization mode) in order of definition
    std::vector<OreDesc> ores;
    /// Neue Baumarten (rttr:AddTree, Zivilisationsmodus) in der Reihenfolge der Definition
    std::vector<TreeDesc> trees;
    /// Neue Tierarten (rttr:AddAnimal, Zivilisationsmodus) in der Reihenfolge der Definition
    std::vector<AnimalDesc> animals;
    /// Einstellungen eingebauter Baumarten (rttr:SetTree): Bezeichner der Art -> Werte
    std::map<std::string, BuiltinTreeDesc> builtinTrees;
    /// Workshops (simple production buildings) of the civilization mode in order of definition
    std::vector<WorkshopDesc> workshops;
    /// Dünger der Plantagen (rttr:SetFertilizer). Nicht gesetzt: keiner
    std::optional<FertilizerDesc> fertilizer;
    /// Wachstum der Feldpflanzen nach dem Klima (rttr:SetPlantGrowth). Nicht gesetzt: Das Klima ändert nur das Tempo
    std::optional<PlantGrowthDesc> plantGrowth;
    /// Built-in buildings changed in lua (rttr:SetBuilding) in order of definition, at most one entry each
    std::vector<BuiltinBuildingDesc> builtinBuildings;
    /// Tool reform (civilization mode): materials and tools in order of definition
    std::vector<ToolMaterialDesc> toolMaterials;
    std::vector<ToolDesc> tools;
    /// Tools of built-in buildings (rttr:SetBuilding, tools): Building identifier -> tools
    std::map<std::string, BuildingToolsDesc> buildingTools;
    /// Construction costs of built-in buildings (rttr:SetBuilding, cost): Building identifier -> costs
    std::map<std::string, std::vector<CostDesc>> buildingCosts;
    /// Output ratio of built-in buildings in hundredths (rttr:SetBuilding, outputRatio): Building identifier -> ratio
    std::map<std::string, unsigned> buildingOutputRatios;
    /// A replacement is ordered when a tool has at most this many percent of its durability left
    unsigned toolReorderPercent = 10;
    /// Random map generator: climate, zones and resource rules (gamedata/world/mapgen.lua)
    MapGenDesc mapGen;
    // Convenience accessors
    template<class T>
    const T& get(DescIdx<T> idx) const
    {
        return getContainer<T>().get(idx);
    }
    template<class T>
    const DescriptionContainer<T>& getContainer() const;
};

template<>
inline const DescriptionContainer<LandscapeDesc>& WorldDescription::getContainer() const
{
    return landscapes;
}

template<>
inline const DescriptionContainer<EdgeDesc>& WorldDescription::getContainer() const
{
    return edges;
}

template<>
inline const DescriptionContainer<TerrainDesc>& WorldDescription::getContainer() const
{
    return terrain;
}

template<>
inline const DescriptionContainer<TechnologyDesc>& WorldDescription::getContainer() const
{
    return technologies;
}

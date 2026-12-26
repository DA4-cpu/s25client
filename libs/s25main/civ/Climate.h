// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/MapCodes.h"
#include "world/NodeMapBase.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <optional>
#include <vector>

class World;
class SerializedGameData;
struct MapResourceDesc;
struct MapZonePackageDesc;
class GameWorldBase;
namespace libsiedler2 {
class ArchivItem_Map;
}

namespace civ {

/// Bester Wachstumswert einer Pflanze an einem Knoten (Prozent)
constexpr unsigned MAX_GROWTH = 100;

/// Climate and terrain types of every node (civilization mode), e.g. to decide where a plantation can plant something:
/// only where it grows naturally according to the rules of the map generator (world/mapgen.lua).
/// Temperature and humidity exist only on generated maps (stored in the map file by the generator, see MapCodes.h).
/// The terrain types ("land", "shore_fresh", ...) are computed like in the generator for every map; on other maps
/// small bodies of water are lakes (fresh water) and there are no rivers.
class ClimateMap
{
public:
    /// Compute for the world. map: The map file or nullptr (then there is no climate)
    void Init(const World& world, const libsiedler2::ArchivItem_Map* map);

    /// True if temperature, humidity and height are known (generated map)
    bool HasClimate() const { return hasClimate_; }
    /// Climate values 0..100 (only if HasClimate())
    unsigned GetTemperature(MapPoint pt) const { return temperature_[pt]; }
    unsigned GetHumidity(MapPoint pt) const { return humidity_[pt]; }
    unsigned GetHeight(MapPoint pt) const { return height_[pt]; }
    /// Terrain types as bit flags of MapGenTerrain
    uint16_t GetTerrain(MapPoint pt) const { return terrain_[pt]; }
    /// Nummer der Zone (WorldDescription::mapGen.zones, Reihenfolge von rttr:AddMapZone) oder -1, wenn sie unbekannt
    /// ist (Karte ohne Klima, vor dem Speichern der Zonen erzeugt). Die Nummer gilt für die mapgen.lua, mit der die
    /// Karte erzeugt wurde
    int GetZone(MapPoint pt) const { return civ::decodeZone(zone_[pt]); }

    /// True if the rule of the map generator (rttr:AddMapResource) would allow its object at the node: Terrain type,
    /// climate limits and a weight > 0. Zones, amounts and the distance to the HQ do not count.
    /// Without climate only the terrain type counts.
    bool AllowsNaturally(MapPoint pt, const MapResourceDesc& rule) const;
    /// Wachstumswert in Prozent, 0 bis 100 (T9 „Wachstum nach Klima“, Nutzer 2026-12-26): das Produkt der Faktoren in
    /// weights der Regel an diesem Knoten. 0: Die Regel erlaubt das Objekt hier nicht (AllowsNaturally). Mindestens 1,
    /// wenn sie es erlaubt. Ohne Klima 100, wo das Gelände passt. Beispiel Corn: Temperatur 50 (Faktor 0,67) und
    /// Feuchtigkeit 70 (Faktor 1) ergeben 67
    unsigned GetGrowth(MapPoint pt, const MapResourceDesc& rule) const;

    /// Zwischenspeicher für nofCustomPlanter::GetGrowthAt (Leistung, Stand 2026-12-16): je Kartenobjekt und Knoten der
    /// Wachstumswert. Nichts: noch nicht berechnet. Klima und Gelände ändern sich im Spiel nicht, also gilt ein
    /// berechneter Wert für das ganze Spiel. Vorher wurde für jeden Knoten, den eine Plantage prüfte, die Liste aller
    /// Regeln des Kartengenerators nach Namen durchsucht
    std::optional<unsigned> GetGrowthCache(unsigned objIdx, MapPoint pt) const;
    void SetGrowthCache(unsigned objIdx, MapPoint pt, unsigned growth) const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd, const World& world);

private:
    /// Fresh water and rivers from the climate (generated maps) or lakes by their size (other maps), then the terrain
    /// types
    void ComputeTerrain(const World& world);

    bool hasClimate_ = false;
    NodeMapBase<uint8_t> temperature_, humidity_, height_;
    /// WaterBits per node (see MapCodes.h)
    NodeMapBase<uint8_t> water_;
    /// Zone je Knoten wie in Ebene 10 der Karte (encodeZone, MapCodes.h): 0 = unbekannt, sonst Nummer + 1
    NodeMapBase<uint8_t> zone_;
    NodeMapBase<uint16_t> terrain_;
    /// Je Kartenobjekt und Knoten: 0 = noch nicht berechnet, sonst Wachstumswert + 1
    mutable std::vector<NodeMapBase<uint8_t>> growthCache_;
};

/// Pflanzen und Tiere, die der Kartengenerator an diesem Knoten verteilt hat: das erste Paket der Zone, dessen Klima
/// passt (rttr:AddMapZone in world/mapgen.lua). nullptr: Die Karte hat keine Zonen (keine erzeugte Karte) oder kein
/// Paket passt
const MapZonePackageDesc* getZonePackage(const GameWorldBase& world, MapPoint pt);

} // namespace civ

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/civ/EconomyGraph.h"
#include "helpers/EnumArray.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Resource.h"
#include <cstdint>
#include <vector>

class GameWorldBase;

class noBase;

namespace civai {

/// Ein Baum, den der Holzfäller fällt: eine Art mit Holz und ohne einen Gast, den er verschont (collect = { spare })
bool isTreeForWoodcutter(const noBase* obj);
/// Das Kartenobjekt ist ein Gast (guest = true): Es sitzt auf Wirten und füllt sich wieder
bool isGuest(unsigned mapObject);

/// What there is in a part of the map
struct ResourceProfile
{
    /// Grown and growing trees
    unsigned trees = 0;
    /// Stones in stone piles (a pile of size n has n+1 stones)
    unsigned stones = 0;
    /// Wild animals
    unsigned animals = 0;
    /// Davon je Tierart (Nummer in civ::Content::GetAnimalKinds), für Zuchten (capture)
    std::vector<unsigned> animalsOfKind;
    /// Free buildable nodes (fields)
    unsigned land = 0;
    /// Amount of each resource in the ground (ores, water, fish)
    helpers::EnumArray<unsigned, ResourceType> resources{};
    /// Pieces of each map object defined in lua (collectors), per map object
    std::vector<unsigned> mapObjects;
    /// Anbaufläche je Kartenobjekt (Plantagen): freie Knoten, auf denen es von Natur aus wächst, und die Knoten, auf
    /// denen schon eines steht (wild oder gepflanzt, die Plantage erntet beide). Das Gelände zählt nur über die Regeln
    /// des Kartengenerators, wie beim Pflanzen im Spiel (nofCustomPlanter::CanPlantAt): Papyrus am Ufer steht auf
    /// Knoten, die an Wasser grenzen und deshalb kein Bauland sind
    std::vector<unsigned> plantable;
    /// Je Kartenobjekt: Wachstum auf den Knoten von plantable, in Prozent zusammengezählt (T9). Geteilt durch plantable
    /// ist es das Mittel
    std::vector<unsigned> plantGrowth;

    /// Amount of the source (0: not there)
    unsigned GetAmount(const Source& source) const;
    void Add(const ResourceProfile& other);
    /// Zieht einen Teil ab, der vorher mit Add dazukam (Summen der Regionen, MapProfile)
    void Subtract(const ResourceProfile& other);
};

/// The map in regions (squares of REGION_SIZE nodes) with the resources of each. The AI knows the whole map.
/// Built once, then a few regions per update are scanned again (round robin), so the costs per GF stay small
class MapProfile
{
public:
    static constexpr unsigned REGION_SIZE = 8;
    /// So viele Kartenobjekte, die man pflanzen kann, unterscheidet die KI (Bits in staticInfo_)
    static constexpr unsigned MAX_PLANTABLE = 63;

    MapProfile(const GameWorldBase& world, unsigned playerId);

    /// Scan the next `numRegions` regions again
    void Update(unsigned numRegions);

    /// Nodes in the radius around the point (with the point) which have the source: a tree, a stone pile, a deposit of
    /// the map object, ore of the type, fish or water in the ground. Only for these kinds (see Recipe::reach)
    static unsigned CountSourceNodes(const GameWorldBase& world, MapPoint pt, unsigned radius, const Source& source);
    /// Knoten mit irgendeiner dieser Quellen (Gebäude, dessen Gruppen Verschiedenes nehmen)
    static unsigned CountSourceNodes(const GameWorldBase& world, MapPoint pt, unsigned radius,
                                     const std::vector<Source>& sources);
    /// Wildtiere, die der Züchter des Gebäudes im Umkreis fangen kann (capture = { ... })
    static unsigned CountBreeders(const GameWorldBase& world, MapPoint pt, BuildingType bld, unsigned breed);

    unsigned GetNumRegions() const { return static_cast<unsigned>(regions_.size()); }
    const ResourceProfile& GetRegion(unsigned idx) const { return regions_[idx]; }
    unsigned GetRegionIdx(MapPoint pt) const;
    /// Node in the middle of the region (inside the map)
    MapPoint GetRegionCenter(unsigned idx) const;
    /// Erster Knoten der Region (links oben). Die Region reicht REGION_SIZE Knoten weit, am Kartenrand weniger
    MapPoint GetRegionOrigin(unsigned idx) const;
    /// Sum of all regions. Leistung (2026-12-16): als laufende Summe gehalten, die jede neu gezählte Region anpasst.
    /// Vorher wurde bei jedem Aufruf über alle Regionen summiert (4096 auf einer Karte 512 × 512), und der Planer ruft
    /// das für jeden geprüften Weg auf: über die Hälfte der Rechenzeit des Spiels
    const ResourceProfile& GetTotal() const { return total_; }
    /// Resources on the nodes owned by the player (counted while scanning, so as current as the regions)
    const ResourceProfile& GetTotalOwned() const { return totalOwned_; }
    const ResourceProfile& GetRegionOwned(unsigned idx) const { return ownedRegions_[idx]; }

private:
    void ScanRegion(unsigned idx);

    const GameWorldBase& world_;
    unsigned numRegionsX_, numRegionsY_;
    const unsigned playerId_;
    std::vector<ResourceProfile> regions_;
    /// Per region: resources on the nodes of the player
    std::vector<ResourceProfile> ownedRegions_;
    /// Summen aller Regionen (GetTotal, GetTotalOwned)
    ResourceProfile total_, totalOwned_;
    unsigned nextRegion_ = 0;
    /// What does not change during the game, per node (computed once, so a scan only looks at objects and resources):
    /// bit 0: buildable terrain, bit 1 + i: the i-th plantable map object grows naturally here (unabhängig von Bit 0)
    std::vector<uint64_t> staticInfo_;
    /// Map objects which can be planted (index into the map objects), at most MAX_PLANTABLE
    std::vector<unsigned> plantableObjects_;
};

} // namespace civai

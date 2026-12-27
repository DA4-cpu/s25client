// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class GameWorldBase;

namespace civ {

/// Was ein Gebäude an einem Bauplatz vorfände
struct PlaceReport
{
    /// Kurz für die Zeile im Baumenü, z. B. "4 piles" oder "23 fields"
    std::string text;
    /// Für den Tooltip, eine Angabe je Zeile, z. B. "Corn 80%"
    std::vector<std::string> details;
    /// Der Platz taugt für das Gebäude. Nein: Das Baumenü zeigt die Angabe rot
    bool canWork = true;
    /// Der Platz taugt, aber von keiner Pflanze, die hier wächst, hat der Spieler Saatgut: Die Angabe steht gelb da
    bool needsSeeds = false;
};

/// Der Umkreis eines Bauplatzes, bevor dort etwas steht (T91 „Umkreis vor dem Bauen“, Nutzer 2026-12-26): Platz für
/// Felder und Meiler, Tiere in Reichweite und die Mengen der Vorkommen. Erze unter der Erde zeigt er auch ohne
/// Geologen, wie der Tooltip der Taste O. Nur Anzeige: Er ändert nichts am Spiel.
/// Beispiel: Charburner im Wald: "0 piles", rot. Ein Charburner ohne Platz für einen Meiler meldet gleich nach dem Bau,
/// dass er nichts zu tun hat, und mit dem Addon „Gebäude ohne Rohstoffe abreißen“ wird er sofort abgerissen
class PlaceSurvey
{
public:
    PlaceSurvey(const GameWorldBase& world, unsigned playerId, MapPoint pos);
    /// Nichts: Das Gebäude braucht nichts aus seinem Umkreis (Werkstatt, Lager, Militär)
    std::optional<PlaceReport> Describe(BuildingType bld) const;

private:
    /// Der Arbeiter kann von der Fahne aus zu Fuß zu diesem Knoten oder direkt daneben gehen
    bool IsInReach(MapPoint pt) const;
    std::vector<MapPoint> GetNodesInReach(unsigned radius) const;
    /// Neben dem Haus und seiner Fahne kann nichts gepflanzt werden
    bool IsNextToHouse(MapPoint pt) const;

    PlaceReport DescribePiles() const;
    PlaceReport DescribePlantation(BuildingType bld) const;
    PlaceReport DescribeForester(BuildingType bld) const;
    PlaceReport DescribeHunter(BuildingType bld) const;
    PlaceReport DescribeBreeder(BuildingType bld) const;
    PlaceReport DescribeCollector(BuildingType bld) const;
    PlaceReport DescribeMine(BuildingType bld) const;
    PlaceReport DescribeWoodcutter(BuildingType bld) const;

    const GameWorldBase& world_;
    const unsigned playerId_;
    const MapPoint pos_, flagPos_;
    /// Nach MapBase::GetIdx: höchstens so viele Schritte von der Fahne, wie ein Arbeiter geht
    std::vector<bool> isReachable_;
};

/// So viele Meiler eines Charburners an diesem Platz können gleichzeitig stehen (F-209). Hat seine Fahne noch keine
/// Straße, zählt die Richtung, in der die Straße am meisten Platz kostet. isField: Diesen Knoten braucht eine Plantage.
/// isRoadNode: Hier könnte eine Straße gebaut werden
unsigned countPilePlaces(const GameWorldBase& world, unsigned playerId, MapPoint pos,
                         const std::function<bool(MapPoint)>& isField, const std::function<bool(MapPoint)>& isRoadNode);

} // namespace civ

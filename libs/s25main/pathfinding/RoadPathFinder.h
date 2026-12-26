// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/RoadPathDirection.h"
#include <functional>
#include <limits>
#include <vector>

class GameWorldBase;
class noRoadNode;
class RoadSegment;

class RoadPathFinder
{
    GameWorldBase& gwb_;
    unsigned currentVisit;

public:
    RoadPathFinder(GameWorldBase& gwb) : gwb_(gwb), currentVisit(0) {}

    /// Calculates the best path from start to goal
    /// Outputs are only valid if true is returned!
    /// Direction might additionally be std::nullopt_t or SHIP_DIR
    ///
    /// @param wareMode True when path will be used by a ware (Allow boat roads and check for faster roads when road
    /// points have already many wares)
    /// @param max Maximum costs allowed (Usually makes pathfinding faster)
    /// @param forbidden RoadSegment that will be ignored
    /// @param length If != nullptr will receive the final costs
    /// @param firstDir If != nullptr will receive the first direction to travel
    /// @param firstNodePos If != nullptr will receive the position of the first node
    bool FindPath(const noRoadNode& start, const noRoadNode& goal, bool wareMode,
                  unsigned max = std::numeric_limits<unsigned>::max(), const RoadSegment* forbidden = nullptr,
                  unsigned* length = nullptr, RoadPathDirection* firstDir = nullptr, MapPoint* firstNodePos = nullptr);

    /// Checks if there is ANY path from start to goal
    ///
    /// @param allowWaterRoads True to allow boat roads (mostly: Ware=true, Person=false)
    /// @param max Maximum costs allowed (Usually makes pathfinding faster)
    /// @param forbidden RoadSegment that will be ignored
    bool PathExists(const noRoadNode& start, const noRoadNode& goal, bool allowWaterRoads,
                    unsigned max = std::numeric_limits<unsigned>::max(), const RoadSegment* forbidden = nullptr);

    /// Weg zu Fuß über Straßen, nicht über Wasserstraßen und nicht mit dem Schiff.
    /// @param route An jedem Knoten des Weges die Richtung der nächsten Straße (leer, wenn es keinen Weg gibt)
    /// @param max So lang darf der Weg höchstens sein
    /// @param length If != nullptr will receive the length
    bool FindWalkingRoute(const noRoadNode& start, const noRoadNode& goal, std::vector<Direction>& route,
                          unsigned max = std::numeric_limits<unsigned>::max(), unsigned* length = nullptr);

    /// Geht von den Startknoten aus zu Fuß über alle Straßen, der nächste Knoten zuerst, und ruft für jeden
    /// visit(Knoten, Weglänge) auf, bis visit true zurückgibt oder alle bis zur Weglänge max besucht sind. Besucht
    /// werden Fahnen und Lager, durch Gebäude führt kein Weg. noRoadNode::prev ist der Knoten davor (Start: nullptr).
    /// visit darf keine andere Wegsuche aufrufen
    void Explore(const std::vector<const noRoadNode*>& starts, unsigned max,
                 const std::function<bool(const noRoadNode&, unsigned)>& visit);

private:
    void BeginVisit();
    template<class T_AdditionalCosts, class T_SegmentConstraints>
    bool FindPathImpl(const noRoadNode& start, const noRoadNode& goal, unsigned max, T_AdditionalCosts addCosts,
                      T_SegmentConstraints isSegmentAllowed, unsigned* length = nullptr,
                      RoadPathDirection* firstDir = nullptr, MapPoint* firstNodePos = nullptr, bool useShips = true);
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "EconomySnapshot.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/civ/EconomyGraph.h"
#include "civ/EconomyForecast.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace AIJH {
class AIPlayerJH;
}
class GamePlayer;
class nobUsual;

namespace civai {

class CivAI;
struct Recipe;
struct RecipeInput;
struct Renewer;
struct Source;

/// State of a ware, of a group of wares or of the soldiers, from the measured statistic (DESIGN.md, "Neufassung der
/// Planung")
enum class SupplyState : uint8_t
{
    /// Forecast negative: what is free and what will be made in the next balance length does not cover what will be
    /// used. More producers are needed
    Shortage,
    /// Forecast not negative and at most the threshold: the normal state of a working economy
    Normal,
    /// Forecast above the threshold: more consumers are needed to use it
    Surplus
};

/// What the AI knows about a ware, a group of wares or the soldiers in the current planning step
struct WareStatus
{
    /// In the warehouses
    unsigned stock = 0;
    /// Produced minus consumed in the last BALANCE_MINUTES minutes
    int balance = 0;
    /// Consumed per minute in the last BALANCE_MINUTES minutes
    double consumptionPerMinute = 0;
    /// Requested ("angefragt") in two parts, and what is on the way (only shown). An entry asking for any of several
    /// wares (a construction cost by tags, "any of" inputs, a tool slot) is shared out among its wares
    /// (ComputeStatuses): a ware counts the part given to it, a group the parts given to its wares and what is missing
    /// for the entries of exactly its wares (`missing`).
    /// open: asked for by the game but not sent yet (building sites, inputs of buildings, tool slots, coins, research
    /// ...),
    double openDemand = 0;
    /// in transit: on the way to the building that asked for it (left the stock already, only shown),
    unsigned inTransit = 0;
    /// "reserviert": on the way (roads, flags) to a warehouse or without a goal: counts as free
    double onTheWay = 0;
    /// planned: tools and worker of the building sites, construction costs, tools and worker of the building sites
    /// just ordered (commands on their way) and of the orders of the list that are not blocked, the tools kept in stock
    double planned = 0;
    /// Part of planned for the orders of the list not placed yet (their construction costs and tools, the worker of
    /// their building). The rules give these to the orders in the order of the list
    double plannedByOrders = 0;
    /// Stock minus open minus planned: what is really free. Negative: more is requested than there is
    double free = 0;
    /// Of open, planned and consumption: what the entries asking for exactly these wares get from none of them
    double missing = 0;
    /// Start stock not used yet (only for the wares of rttr:SetAIStartStockNoSurplus, otherwise 0): no surplus
    unsigned startStockLeft = 0;
    SupplyState state = SupplyState::Normal;
    /// Forecast for the next balance length: wares made and used. Measured in the last balance length, plus what the
    /// coming buildings (building sites, buildings starting up) make and use by the measured value per building of
    /// their type, plus what buildings standing still (any problem) would use. Tools: what their makers make of the
    /// tools ordered and can make beyond
    double forecastProduction = 0, forecastConsumption = 0;
    /// free + forecastProduction - forecastConsumption. Decides the state, the number of producers and the order of
    /// the list
    double forecast = 0;
    /// Shortage: wares per minute missing (the negative forecast over one balance length). 0 otherwise
    double missingPerMinute = 0;
    /// Evaluation of shortages (EconomyPlanner::BUILDING_MATERIAL_FACTOR): the forecast with all construction costs
    /// (open and planned) x the factor. Decides whether a group is short for the orders of producers (and whether
    /// such an order is still needed) and how much is missing per minute
    double evaluated = 0;
    bool evaluatedShortage = false;
    double evaluatedMissingPerMinute = 0;
};

/// Wares a consumer takes equally ("Bedarfsgruppe"): the wares of a construction cost entry, the food of a mine, all
/// tools of one kind (iron and copper axes) ... A ware taken alone is a group of one. The groups come from the game
/// data (inputs, costs, tools, recruiting, research) and from what the game asks for, nothing is named in the code
struct WareGroup
{
    /// Sorted
    std::vector<GoodType> wares;
    /// A consumer takes exactly these wares: only then the state of the group decides about needed orders
    bool demanded = false;
    WareStatus status;
};

/// Needed (benötigt): Der Auftrag löst einen Bedarf (DESIGN.md, „Bedarf"): Etwas wird verbraucht oder verplant und ist
/// nicht herstellbar. Er hat Vorrechte (vorn in der Liste, hält Material fest, keine Höchstzahl je Gebäudetyp nach
/// Fläche, auch bei vollem Lager). Expanding (expandierend): Alle anderen Aufträge (Mangel und Überschuss aus Verbrauch
/// und Produktion, Vorkommen, mehr Land ...). Sie haben keine Vorrechte; jedes Gebäude darf expandierend sein
enum class OrderKind : uint8_t
{
    Needed,
    Expanding
};

/// Why an order exists. It is removed when its cause is gone (not placed yet, no building of it placed)
enum class OrderCause : uint8_t
{
    /// Expandierend: makes a ware of a group in shortage (Order::group). May use a surplus (Order::usesWare)
    Shortage,
    /// Expandierend: makes an input the order above (Order::parent) lacks
    Input,
    /// Expandierend: a ware the warehouses need to recruit the soldiers that are missing
    Soldiers,
    /// Expandierend: a warehouse which creates helpers (none free)
    Helpers,
    /// Benötigt (Bedarf an Lagerplatz, Nutzer 2026-12-14): a warehouse, the storage is full
    Storage,
    /// Renews the source around a harvester for good (Order::near), e.g. a forester. Benötigt (Bedarf an Vorkommen) nur
    /// der erste, solange der Spieler keinen Erneuerer dieses Typs hat; alle weiteren expandierend (Nutzer, 2026-12-15,
    /// F-110). Für einen Sammler ohne Bauplatz (Order::parent): benötigt oder expandierend wie dieser
    Renewal,
    /// Needed or expanding (like the order it is for): a military building for more land (Schritt 3). For an order
    /// without a place, for a source only outside the territory, or (expanding) for the region the scarcest wares come
    /// from (Order::territory)
    Territory,
    /// Expanding: makes a ware in normal state
    Expansion,
    /// Expanding: harvests deposits on the map (trees, stone piles, map objects of lua), independent of the stock
    Deposits,
    /// Benötigt: Bedarf der Gruppe (Order::group): Ihre Waren werden verbraucht oder verplant, und keine ist
    /// herstellbar (DESIGN.md, „Bedarf"). Der erste Auftrag eines Bedarfs ist Pflicht (Order::mandatory)
    Need
};

enum class OrderState : uint8_t
{
    /// To be placed when its turn comes
    Open,
    /// Waits for the orders above it (e.g. the farm the brewery needs) or for its inputs
    Waiting,
    /// A rule is not met and could not be solved now. Tried again when its retry condition is met
    Blocked,
    /// Building site placed. Stays in the list until the building is finished (renewers: until they worked one
    /// balance length)
    Placed
};

/// What a military building (OrderCause::Territory) is for
enum class TerritoryNeed : uint8_t
{
    None,
    /// An order found no place (its building, ware and source in Order::forBuilding, forWare, territorySource)
    Place,
    /// A way to a ware is blocked because its source is only outside the territory
    Source,
    /// No problem: more land where the scarcest wares come from
    Expansion
};

/// Woran ein Auftrag nach seiner letzten Bearbeitung wartet (Sackgassen-Analyse, Konzept „Problemlösung" vom
/// 2026-12-05). Daraus folgt, ob er vorankommt
enum class WaitKind : uint8_t
{
    /// Kann gebaut werden (offen, die Bauplatzsuche läuft) oder ist platziert
    None,
    /// Wartet auf die Baustelle eines Auftrags, der für ihn platziert wurde (der Befehl ist unterwegs)
    Site,
    /// Ein Eingang ist einem Auftrag darüber vorbehalten. Kommt der nicht voran, hält er nichts fest und gibt den
    /// Eingang frei: kein Grund, der ihn aufhält
    Reserved,
    /// Wartet auf Aufträge, die für ihn bestellt sind (Erzeuger seiner Eingänge, Förster, Militärgebäude ...)
    Children,
    /// Eingang fehlt: wartet auf die Bedarfe seiner Eingänge
    Inputs,
    /// Eine Regel ist nicht erfüllt (retry.kind: Baumaterial, Bauarbeiter, Gehilfen, Werkzeug, Forschung, Soldaten)
    Rule,
    /// Kein Weg zu einem Eingang (inputsMissing) oder zur Ware selbst
    NoWay,
    /// Kein Bauplatz
    NoPlace
};

/// What changes when the territory grows or shrinks, a technology is researched or buildings are removed
struct Situation
{
    unsigned land = 0, researched = 0, buildings = 0;
};

/// When a blocked order is tried again (cheap to check every step, no timer)
struct RetryCondition
{
    enum class Kind : uint8_t
    {
        /// Immediately (not blocked)
        Now,
        /// Construction material for the building is there
        Material,
        /// A builder is free or can be recruited
        Builder,
        /// A helper is free in a warehouse
        Helpers,
        /// Fewer buildings of the type than the limit (expanding orders)
        Limit,
        /// The tool the building needs is in a warehouse
        Tool,
        /// A technology was researched
        Research,
        /// No way to a ware it needs: tried again every step (the ways are checked anyway)
        NoWay,
        /// Military building: a soldier is free in the warehouses for it (one for every military building site)
        Soldiers,
        /// No place: the territory changed or buildings were removed
        NoPlace
    };
    Kind kind = Kind::Now;
    /// Situation when the order was blocked
    Situation situation;
};

/// One entry of the priority list: one building to place
struct Order
{
    unsigned id = 0;
    BuildingType building = BuildingType::Headquarters;
    OrderCause cause = OrderCause::Shortage;
    /// From the cause: needed or expanding
    OrderKind kind = OrderKind::Needed;
    /// Ware the building is ordered to make. Nothing: warehouses, renewers
    GoodType forWare = GoodType::Nothing;
    /// Shortage: a surplus this producer uses (it was chosen for it). Nothing: none
    GoodType usesWare = GoodType::Nothing;
    /// Shortage: index of the group in shortage. Tools: the group of tools needing a maker
    unsigned group = 0;
    /// Renewal: the type of the harvester it renews for
    BuildingType forBuilding = BuildingType::Headquarters;
    /// Order this one was created for (Input, Tools, Helpers, Renewal for a harvester without a place). 0: none
    unsigned parent = 0;
    /// Other orders this one is the solution for too (the same building for the same ware, e.g. one sawmill for the
    /// boards of a farm and of a well). It stands above them as well
    std::vector<unsigned> alsoFor;
    OrderState state = OrderState::Open;
    /// Why it waits or is blocked, for the log, e.g. "Boards fehlt: ..."
    std::string reason;
    RetryCondition retry;
    /// Place it near this point (renewer near its harvester, harvester beside its renewer). Invalid: search near
    /// warehouses/military buildings
    MapPoint near = MapPoint::Invalid();
    /// Harvester for good without a place with enough of its source in reach: placed beside the site of the renewer
    /// ordered for it (at `near`), the source in reach does not count
    bool besideRenewer = false;
    /// Harvester of a renewable source which clears the land (no renewer, demolished when nothing is left)
    bool clearing = false;
    /// Needed order whose building is part of the chain making the construction material it lacks, and which can work
    /// (e.g. a woodcutter lacking boards). It gets the material before all other orders and buildings
    bool selfSolving = false;
    /// Inputs that are the reason it cannot be built (missing, no way). Orders below it in the list must not get a
    /// building that uses them (the wares are kept for this one)
    std::vector<GoodType> inputsMissing;
    /// How many anchors of the place search were searched in this round (the search is spread over several steps if the
    /// computing budget runs out)
    unsigned centersTried = 0;
    /// Where it was placed and when the start-up time ends (renewers)
    MapPoint placedAt = MapPoint::Invalid();
    unsigned startupEndGF = 0;
    /// Created (needed roots: sorted by urgency, expanding: by this number, blocked ones get a new one at the end)
    unsigned sequence = 0;
    /// Territory: what the military building is for, the source to reach (kind None: land to build on) and the last
    /// step a need asked for it (source outside)
    TerritoryNeed territory = TerritoryNeed::None;
    Source territorySource;
    unsigned territoryStep = 0;
    /// Woran er nach seiner letzten Bearbeitung wartet (Sackgassen-Analyse)
    WaitKind wait = WaitKind::None;
    /// Regel Baumaterial oder Werkzeug: was fehlt, je Eintrag die Waren, von denen eine reicht
    std::vector<std::vector<GoodType>> waitEntries;
    /// Kommt nicht voran (Sackgassen-Analyse des letzten Schritts): Er wartet, direkt oder über andere Aufträge, auf
    /// etwas, das sich ohne eine neue Entscheidung der KI nicht ändert. Er hält nichts fest (kein Baumaterial, keine
    /// Eingänge, keine Werkzeuge und Gehilfen) und zählt für keinen anderen Bedarf als Lösung. Seine Anfragen bleiben
    /// (sein Bedarf an Baumaterial bestellt dessen Erzeuger)
    bool deadEnd = false;
    /// Bedarf (OrderCause::Need): der Pflichtauftrag. Es gibt noch keinen Erzeuger der Gruppe (Gebäude, Baustelle,
    /// platzierter Auftrag), und er ist der erste Auftrag des Bedarfs. Für ihn tut die KI alles Nötige (Forschung,
    /// Militärgebäude für Land oder Vorkommen, Erneuerer). Die weiteren Aufträge des Bedarfs kommen ohne Zwang: Können
    /// sie jetzt nicht gebaut werden (nicht erforscht, kein Bauplatz, kein Weg zu einem Eingang), fallen sie weg
    bool mandatory = false;
};

/// Plans the production buildings of the civilization mode with a priority list (see DESIGN.md, "Neufassung der
/// Planung"). Natural limits only: construction material, builders, workers, tools, a place with something to work on
/// in reach. Everything it decides on is measured: EconomyStatistics and EconomySnapshot
class EconomyPlanner
{
public:
    /// Balance length, threshold of a surplus (SURPLUS_FACTOR x consumption per minute, at least MIN_STOCK) and the
    /// tools kept in stock: set in civ/EconomyForecast.h (the same calculation for the distribution of all wares)
    static constexpr unsigned BALANCE_MINUTES = civ::BALANCE_MINUTES;
    static constexpr unsigned SURPLUS_FACTOR = civ::SURPLUS_FACTOR;
    static constexpr unsigned MIN_STOCK = civ::MIN_STOCK;
    /// Harvesters clearing trees are placed where at least this many trees are in reach (independent of the stock)
    static constexpr unsigned CLEARING_MIN_TREES = 8;
    /// Harvesters of other deposits (stone piles, map objects of lua) are placed where at least this many deposits are
    /// in reach (independent of the stock); sollte nicht in Depos rechnen sondern in verfügbaren Ressourcen der Depots
    static constexpr unsigned MIN_DEPOSITS_IN_REACH = 1;
    /// A harvester for good gets a renewer (forester) when fewer than this many of its source (trees) are in its reach
    static constexpr unsigned RENEW_BELOW = 7;
    /// A new harvester of a source on the map (trees, stone piles, map objects of lua, fish, ore) needs this many units
    /// of it in its reach, each node shared with the other harvesters of the source reaching it (Nutzer, 2026-11-18,
    /// for all sources). None of them reaching its nodes: 1 unit suffices
    static constexpr unsigned UNITS_PER_HARVESTER = 28;
    /// A clearing woodcutter with fewer than this many trees in its reach becomes one for good when a needed forester
    /// is in the list: it gets that forester (Nutzer, 2026-11-18)
    static constexpr unsigned CLEARING_UPGRADE_BELOW = 7;
    static constexpr unsigned TOOLS_IN_STOCK = civ::TOOLS_IN_STOCK;
    /// Building material factor (Nutzer, 2026-11-21): in the evaluation of shortages all construction costs (open ones
    /// of the building sites, planned ones of the orders and of the sites ordered) count with this share: 0 not at all,
    /// 1 fully, 0.5 half. The evaluation decides whether a group is short for the orders of producers, how many come
    /// and whether such an order is still needed. A producer of building material uses building material before it
    /// makes some: counted fully, its costs make the shortage larger and more producers come (spiral). The forecast
    /// itself (report, order of the list, rules of the list, expanding orders, distribution of all wares) counts them
    /// fully
    static constexpr double BUILDING_MATERIAL_FACTOR = 0.5;
    /// A chain is stuck if nothing of its ware was made in this many minutes (and the warehouses do not have enough):
    /// then building sites may be cancelled for an order that solves it
    static constexpr unsigned STUCK_MINUTES = 5;
    /// Computing budget: place searches (around one warehouse or military building each) per planning step
    static constexpr unsigned SEARCHES_PER_STEP = 8;
    /// While an order waits for the building site of an order placed for it, the planner checks every this many GFs
    /// (independent of the level of the AI), so the building follows without delay
    static constexpr unsigned FOLLOW_UP_GFS = 20;
    /// At most this many orders of one building type at the same time in the list (also those placed and not finished)
    static constexpr unsigned MAX_ORDERS_PER_TYPE = 5;
    /// The list is worked on again for the orders made while working on it (producers of missing inputs ...), at most
    /// this many times per step
    static constexpr unsigned MAX_LIST_PASSES = 4;
    /// Farms and plantations: at least this many nodes for fields in their reach (fields there or free for new ones).
    /// Fewer at a building: diagnosis "Felder fehlen"; a new one is only placed where there are enough
    static constexpr unsigned MIN_FIELD_NODES = 4;
    /// The source and the fields around a building are counted again after this many GFs (they change slowly)
    static constexpr unsigned SOURCE_CHECK_GFS = 400;

    /// Radius around the anchors of a building (its renewer or harvester, an input placed for it, its partners) in
    /// which places are searched. Then the buildings holding territory are searched, each in its military radius
    static constexpr unsigned SEARCH_RADIUS = 15;
    /// Places up to this much further than the nearest place meeting all rules compete by the preferences
    static constexpr unsigned PLACE_BAND = 2;
    /// Military buildings: regions whose center is at most this far from an own military building or warehouse
    static constexpr unsigned MAX_TERRITORY_DISTANCE = 24;

    EconomyPlanner(AIJH::AIPlayerJH& aijh, const CivAI& civAI);

    /// Called every GF, plans every GetReactionGFs() GFs
    void RunGF(unsigned gf);
    /// One planning step (public for tests)
    void Step();

    /// GFs between two planning steps, after the level of the AI (reaction time: hard 1 s, medium 5 s, easy 20 s)
    unsigned GetReactionGFs() const { return reactionGFs_; }
    /// Orders in the order of the list (top first)
    std::vector<const Order*> GetList() const;
    /// Status of the ware alone (the group of one)
    const WareStatus& GetWareStatus(GoodType good) const;
    /// Status of the group with exactly these wares, nullptr if there is none
    const WareGroup* FindGroup(std::vector<GoodType> wares) const;
    const std::vector<WareGroup>& GetGroups() const { return groups_; }
    /// Soldiers in the warehouses, recruited and sent to military buildings, asked for by military buildings
    const WareStatus& GetSoldierStatus() const { return soldiers_; }
    /// The woodcutter (harvester of a renewable source) at the point clears land (no renewer, demolished when nothing
    /// is left)
    bool IsClearingWoodcutter(MapPoint pt) const;
    /// The planner decides about this building type (the old AI does not build it)
    bool IsManaged(BuildingType bld) const { return managed_[bld]; }
    /// Reserve an Soldaten (Nutzer, 2026-12-14): Sie zählt beim Bedarf als verplant, zusätzlich zu den freien Plätzen
    /// der Militärgebäude, Militärbaustellen und Militäraufträge
    static constexpr unsigned SOLDIER_RESERVE = 16;
    /// F-111 (Nutzer, 2026-12-15): Ein Gebäude wartet auf Eingang, wenn es in der Bilanzlänge weniger als diesen Anteil
    /// (Prozent) seiner Soll-Arbeitszeit gearbeitet hat und mindestens die Hälfte der fehlenden Zeit auf Eingänge
    /// gewartet hat (WaitsForInput)
    static constexpr unsigned WAITING_BELOW_PRODUCTIVITY = 50;
    /// Mit weniger Soll-Arbeitszeit (gerade erst besetzt) entscheidet der Augenblick (Diagnose „Eingang fehlt")
    static constexpr unsigned MIN_MEASURED_MINUTES = 1;

    /// Most buildings of one type for expanding orders: base + perArea * areas (ai.lua, rttr:SetAIBuildingLimit). The
    /// land is counted in whole areas of areaSize nodes
    unsigned GetBuildingLimit() const;
    /// Buildings, building sites and ordered sites of the type
    unsigned GetNumBuildings(BuildingType bld) const;
    /// The warehouses are full: their load reached the percentage of ai.lua (rttr:SetAIStorageFull) of their capacity.
    /// Then only needed orders are built and one more warehouse is ordered
    bool IsStorageFull() const;
    /// Text for the log: shortages, surpluses and the list with reasons
    std::string GetReport() const;
    /// The order is not placed and not blocked: its construction costs, tools and worker are requested ("angefragt").
    /// A blocked order counts in no calculation (Nutzer, 2026-11-17), needed and expanding ones alike. An order waiting
    /// for resources is not blocked (WaitsForResources)
    static bool IsPlanned(const Order& order);
    /// Waits for construction material, a builder, a tool, helpers or soldiers (state Blocked with that retry
    /// condition): it is built when they are there, it counts like a waiting order ("wartet" in the report)
    static bool WaitsForResources(const Order& order);
    /// The old AI tears down a building of the player with nothing left in reach (for the report)
    void OnTornDown(MapPoint pt, BuildingType bld);
    /// Duration of the last step and the maximum (microseconds)
    double GetLastStepUs() const { return lastStepUs_; }
    double GetMaxStepUs() const { return maxStepUs_; }
    /// L6, Forschung nach Bedarf: die Technologien, die einen benötigten Bedarf ohne Weg lösen würden (sie schalten
    /// einen Erzeuger frei, oder sie sind die fehlende Voraussetzung dafür), der dringendste Bedarf zuerst. Nur
    /// Technologien, die der Spieler jetzt erforschen kann. Leer: kein Forschungsbedarf
    std::vector<civ::TechIdx> GetResearchWanted() const;
    /// Bedarf der Gruppe mit genau diesen Waren in diesem Schritt, Waren je Minute (0: kein Bedarf, auch wenn es die
    /// Gruppe nicht gibt)
    double GetNeedPerMinute(std::vector<GoodType> wares) const;
    /// Herstellbar (Nutzer, 2026-12-14): Ein fertiges Gebäude, das die Ware herstellen kann, arbeitet oder ist nur von
    /// der Gesamtverteilung bzw. vom Spieler angehalten. Ein Nebenprodukt, wenn sein Gebäude so Waren herstellen kann
    bool IsProducible(GoodType good) const { return producible_[good]; }
    /// Sackgassen-Vermerke: wie viele es gibt, und ob der Weg (Gebäude, Ware) für einen Mangel der Gruppe einen hat
    unsigned GetNumDeadEnds() const { return static_cast<unsigned>(deadEnds_.size()); }
    bool HasDeadEndForShortage(const std::vector<GoodType>& groupWares, BuildingType bld, GoodType good) const;

    /// Trees (any size) in the radius around the point
    static unsigned CountTrees(const GamePlayer& player, MapPoint pt, unsigned radius);
    /// Stone piles in the radius around the point
    static unsigned CountStonePiles(const GamePlayer& player, MapPoint pt, unsigned radius);

private:
    /// How a way to a ware looks now (for the choice between alternatives)
    struct WayCheck
    {
        bool blocked = true;
        /// New buildings the way needs right now (the producer and producers of its missing inputs)
        unsigned numNew = 0;
        /// Measured output per building of the producer type (wares per minute), by the work time if none worked yet
        double output = 0;
        unsigned cost = 0;
        unsigned recipe = 0;
        /// Tools: how good the tool is (work speed and output bonus, durability), higher is better. 0 for other wares
        unsigned quality = 0;
        /// An input of the producer is in surplus (preferred among equal ways: the surplus is used)
        bool usesSurplus = false;
        /// Another producer can be placed (false: no place was found, the existing ones make the ware)
        bool canAdd = true;
        /// Blocked: why, for the list (e.g. "kein Lehmvorkommen im Gebiet")
        std::string reason;
        /// Blocked because of these inputs (no way to make them, not enough there)
        std::vector<GoodType> missingInputs;
        /// Der Weg hat für den Bedarf einen Sackgassen-Vermerk (er gilt dann als blockiert)
        bool deadEnd = false;
        /// Blocked because the source of a producer (this one or one of an input) is only outside the territory: that
        /// producer, its ware and source
        bool outside = false;
        BuildingType outsideBuilding = BuildingType::Headquarters;
        GoodType outsideWare = GoodType::Nothing;
        Source outsideSource;
    };
    /// A way to a ware for which no place was found. Not tried again before the situation changed
    struct FailedWay
    {
        GoodType ware;
        BuildingType building;
        Situation situation;
    };
    /// What a need for more of a ware is (ResolveShortage)
    struct Need
    {
        OrderCause cause = OrderCause::Shortage;
        /// Input, Helpers: the order it is for
        unsigned parent = 0;
        /// Shortage, Tools: the group
        unsigned group = 0;
        /// Wares per minute that are missing by the forecast (it counts the coming producers and consumers): as many
        /// producers as they need (the orders of other needs for the ware count)
        double perMinute = 0;
        /// For an expanding order: the orders made for it are expanding too, expanding orders for the ware count
        bool expanding = false;
        /// Input: alle Waren des Eingangsplatzes, wenn er mehrere hat (z. B. der Platz „Wood" des Köhlers: jedes Holz
        /// deckt ihn). Leer: nur die Ware selbst
        std::vector<GoodType> wares;
    };
    /// Ein Bedarf für die Anrechnung der Kapazität von Aufträgen (L3): Grund, Gruppe bzw. Auftrag darüber, Ware
    using NeedKey = std::tuple<OrderCause, unsigned, GoodType>;
    /// Was ein Sammler einer Quelle auf der Karte im Gebiet noch bekommen kann (L2, gleiche Regel wie
    /// HasUnitsForHarvester): Knoten der Quelle im Gebiet, davon von keinem Sammler erreicht, und die geteilten Anteile
    struct FreeSourceInfo
    {
        unsigned step = 0;
        bool free = false;
        unsigned nodes = 0, freeNodes = 0;
        double sharedUnits = 0;
        /// Sammler dieser Quelle (Gebäude, Baustellen, bestellte Baustellen)
        unsigned harvesters = 0;
    };
    /// Ein Bedarf in diesem Schritt, wie ResolveShortage ihn vorgefunden hat (für die Sackgassen-Analyse)
    struct NeedInfo
    {
        /// Die Waren des Bedarfs (eine davon reicht) und die Ware, für die bestellt wird
        std::vector<GoodType> wares;
        GoodType good = GoodType::Nothing;
        /// Aufträge, die für ihn zählen: die eigenen (auch platzierte) und die angerechneten anderer Bedarfe
        std::vector<unsigned> solutions;
        /// Es fehlt nichts (mehr), oder stehende Gebäude mit mehreren Produkten schaffen es (Regel A)
        bool covered = false;
        /// Kein Weg (alle Wege blockiert oder mit Sackgassen-Vermerk), bzw. ein Weg ohne weiteres Gebäude
        bool noWay = false, noAdd = false;
        /// „ein X wartet schon": die wartenden Aufträge und stehenden Gebäude dieses Typs sind seine Lösung
        std::optional<BuildingType> waitingType;
        /// Höchstzahl der Aufträge je Gebäudetyp erreicht: die Aufträge dieses Typs sind seine Lösung
        std::optional<BuildingType> capType;
        /// Militärgebäude für eine Quelle nur außerhalb des Gebiets (Ware und Gebäude, für die es bestellt ist)
        std::optional<std::pair<GoodType, BuildingType>> territory;
        /// Warum er keinen Auftrag hat (Bericht)
        std::string why;
    };
    /// Sackgassen-Vermerk (Regel 4 des Konzepts): Der Weg (Gebäude, Ware) kommt für den Bedarf nicht voran. Er fällt
    /// weg, sobald eine seiner Bedingungen eintritt (Regel 5); geprüft in jedem Schritt, ohne Zeitgrenze
    struct DeadEnd
    {
        NeedKey need;
        /// Die Waren des Bedarfs (für den Bericht und den Neuversuch)
        std::vector<GoodType> needWares;
        BuildingType building = BuildingType::Headquarters;
        GoodType ware = GoodType::Nothing;
        /// Die Kette bis zur Ursache, z. B. „BronzeSmelter ← Coal für BronzeSmelter: PeatCollector: kein freies ..."
        std::string cause;
        unsigned gf = 0;
        /// Die Lage beim Vermerk. Neuversuch, sobald etwas erforscht ist (onResearch: das Gebäude ist nicht erforscht),
        /// das Gebiet sich ändert oder Gebäude abgerissen werden (onLand: kein Bauplatz, kein freies Vorkommen, Quelle
        /// nur außerhalb)
        Situation situation;
        bool onResearch = false, onLand = false;
        /// Aufträge mit einer kleineren Nummer gab es vor dem Vermerk; die späteren seines Bedarfs auf einem anderen
        /// Weg sind der Ausweichweg (sie entfallen, wenn der Vermerk wegfällt und sie nicht platziert sind)
        unsigned sequence = 0;
        /// Neuversuch, sobald eine Ware eines Eintrags dazukommt (Baumaterial, Werkzeug: hergestellt, zurückerstattet
        /// ...); je Eintrag, wie viel von seinen Waren bis zum Vermerk insgesamt dazugekommen war
        std::vector<std::vector<GoodType>> made;
        std::vector<uint64_t> madeBaseline;
        /// Neuversuch, sobald Gehilfen bzw. Soldaten entstehen
        bool onHelpers = false, onSoldiers = false;
        /// Neuversuch, sobald ein Bedarf darunter wieder einen Weg hat, auf dem ein Gebäude dazukommen kann (ohne Weg
        /// mit Sackgassen-Vermerk)
        std::vector<std::pair<NeedKey, std::vector<GoodType>>> probes;
    };
    /// Worauf ein Auftrag oder ein stehendes Gebäude wartet (ein Grund; alle Gründe müssen vorankommen)
    struct Wait
    {
        enum class Kind : uint8_t
        {
            /// Ein anderer Auftrag (Förster, Militärgebäude ...)
            Order,
            /// Einer dieser Bedarfe (Eingang; Mangel, aus dem die fehlende Ware kommen soll)
            Need,
            /// Baumaterial oder Werkzeug: eine der Waren muss entstehen (hergestellt werden oder ein Erzeuger kommt).
            /// needs: die Mängel mit diesen Waren
            Made,
            Helpers,
            Soldiers,
            /// Das Gebäude ist nicht erforscht
            Research,
            /// Kein Weg zur eigenen Ware (Gebäude nicht erforscht, Quelle nicht im Gebiet ...)
            OwnWay,
            /// Kommt nie (kein Bauplatz ohne Militärgebäude dafür)
            Never
        };
        Kind kind = Kind::Never;
        unsigned order = 0;
        std::vector<NeedKey> needs;
        std::vector<GoodType> wares;
        BuildingType building = BuildingType::Headquarters;
    };
    /// What keeps an existing building from working, checked for every building in every step (the productivity is a
    /// symptom only, it decides nothing). The first problem found (civ::diagnose)
    using Diagnosis = civ::Diagnosis;
    /// Counted around a building or a place (cached for SOURCE_CHECK_GFS)
    struct SourceInfo
    {
        unsigned gf = 0;
        /// Nodes of its source in its reach and in the near half of it, nodes for fields
        unsigned inReach = 0, nearby = 0, fields = 0;
    };

    // Status
    void RegisterGroups();
    /// Index of the group with exactly these wares (created if it does not exist)
    unsigned GetGroupIdx(std::vector<GoodType> wares, bool demanded);
    void UpdatePlanned();
    /// Send the planned demand of the orders of the list to the game (distribution of all wares) if it changed
    void SendPlannedDemand();
    /// Construction costs and/or tools and worker of one more building of the type, for the order (0: a building
    /// site). No input spaces: what a building will use counts as its consumption in the forecast. The status is
    /// computed again by RecomputeForecast
    void AddPlanned(BuildingType bld, bool withCosts, bool withTools, unsigned orderId);
    void AddPlannedEntry(const OpenDemand& entry, unsigned orderId);
    void AddPlannedWorker(BuildingType bld, unsigned orderId);
    /// Forecast of all wares, tools, soldiers and helpers. At the start of the step and after every building placed
    void RecomputeForecast();
    void UpdateSoldierStatus();
    /// Helpers like a ware: in the warehouses, requested by workers that are wanted and by coming buildings, created
    /// by the warehouses and used for soldiers and carriers
    void UpdateHelperStatus();
    /// Forecast, state and missing amount from free, forecast production and consumption; the same of the evaluation of
    /// shortages from `evaluated` (none: the forecast)
    void FinishStatus(WareStatus& status, std::optional<double> evaluated = std::nullopt) const;
    /// Game minutes the measured counts of the last balance length cover (at least 1)
    double GetMeasuredMinutes() const;
    /// Forecast of every ware and group by the calculation of the game (civ::EconomyForecast) with the building sites
    /// ordered and the orders of the list
    void ComputeForecast();
    /// Diagnose with the result kept for the step
    Diagnosis GetDiagnosis(const nobUsual& building, const Recipe& recipe, std::vector<GoodType>& missingInputs);
    /// The source and the fields around the point for a building of the type (cached for SOURCE_CHECK_GFS)
    const SourceInfo& GetSourceInfo(MapPoint pt, BuildingType bld, const Recipe& recipe, bool placed) const;
    /// The building grows fields around it (farm, plantation of lua)
    bool NeedsFields(BuildingType bld) const;
    /// Nodes for fields of the building type around the point: fields there and nodes free for new ones
    unsigned CountFieldNodes(BuildingType bld, MapPoint pt, bool placed) const;
    /// Expanding orders are sorted by this only, lowest first: the forecast of the product, and for a consumer the
    /// mean of it and the negative forecast of its inputs (a consumer of a surplus comes first)
    double GetExpandingScore(const Order& order) const;
    /// Where the building of the order should stand close to: the site of an input ordered for it, or the site of
    /// another input ordered for the same order. Invalid: nowhere special
    MapPoint GetPreferredPoint(const Order& order) const;
    /// A plantation of the player has or could put a field on the point (or on the flag of a building there)
    bool IsFieldPlace(MapPoint pt) const;
    void UpdateWorkingBuildings();
    void UpdatePlacedOrders();

    // Bedarf (DESIGN.md, „Bedarf", Nutzer 2026-12-14)
    /// Herstellbar je Ware in diesem Schritt (aus der Diagnose der Gebäude)
    void UpdateProducible();
    /// Eine Ware der Gruppe ist herstellbar
    bool IsGroupProducible(const std::vector<GoodType>& wares) const;
    /// Bedarf je Gruppe: verbraucht oder verplant (Waren je Minute) und nicht herstellbar. Der Lagerbestand zählt nicht
    void ComputeNeeds();
    /// Soldaten, die verplant sind: freie Plätze der Militärgebäude, der Militärbaustellen und der Militäraufträge der
    /// Liste, dazu SOLDIER_RESERVE
    unsigned GetSoldiersWanted() const;
    /// Bedarfsaufträge für jede Gruppe mit Bedarf (die kleinsten Gruppen zuerst)
    void ResolveNeeds();
    /// Es gibt einen Erzeuger einer Ware der Gruppe: ein Gebäude (außer erschöpften), eine Baustelle, eine bestellte
    /// Baustelle. Dann ist kein Auftrag des Bedarfs mehr Pflicht
    bool NeedHasProducer(unsigned group);
    /// Der erste nicht platzierte Auftrag des Bedarfs wird Pflichtauftrag, solange es keinen Erzeuger gibt
    void UpdateMandatory(unsigned group);
    /// F-112 (Nutzer, 2026-12-15): Ein nicht platzierter Bedarfsauftrag einer anderen Gruppe, dessen Gebäude eine Ware
    /// dieser Gruppe herstellt (eine Armory für IronSword stellt auch IronShield her), und der älter ist als der
    /// älteste nicht platzierte eigene Auftrag der Gruppe. Er ist der Pflichtauftrag auch für diese Gruppe: Ihre
    /// eigenen Aufträge sind dann ohne Zwang. Von zwei Gruppen, die einander so decken, hat so genau eine den
    /// Pflichtauftrag
    bool HasSharedNeedOrder(unsigned group) const;
    /// Ein Bedarfsauftrag, der nicht Pflicht ist und jetzt nicht gebaut werden kann, fällt weg (kein Zwang). Der Bedarf
    /// bekommt bis zur nächsten Änderung der Lage (Land, Forschung) keine weiteren Aufträge. True: entfernt
    bool DropOptional(unsigned id, const std::string& why);
    /// Für Bedarfsaufträge: Ein Eingang fehlt nur, wenn er weder reicht noch herstellbar ist (ein herstellbarer Eingang
    /// kommt; wie viel, regeln Verbrauch und Produktion)
    bool NeedInputSuffices(const RecipeInput& input, const Recipe& recipe, GoodType given = GoodType::Nothing) const;
    bool NeedInputsSuffice(const Recipe& recipe, GoodType given = GoodType::Nothing) const;

    // Creating orders
    void CreateOrders();
    /// The cause of the order still holds (it is removed otherwise)
    bool IsCauseValid(const Order& order);
    /// More of the ware: choose a producer and add orders until the forecast is 0 or above (the orders of other needs
    /// for the wares count)
    void ResolveShortage(GoodType good, const Need& need);
    /// Bedarf: was ein Gebäude des Erzeugers von den Waren je Minute herstellt, mindestens nach Arbeitszeit (ein
    /// wartendes hat gemessen wenig)
    double GetNeedOutputPerBuilding(const Recipe& producer, const std::vector<GoodType>& wares) const;
    /// Use the surplus of a group: a needed producer if the product of its consumer is short, an expanding consumer
    /// if it is normal
    void ResolveSurplus(unsigned groupIdx);
    /// Soldiers are short: the wares the warehouses need to recruit them
    void ResolveSoldiers();
    /// Tools a building of the type will ask for: the tool to recruit its worker (only jobs recruited with a tool),
    /// the tools of its slots
    void AddToolDemand(std::vector<OpenDemand>& demand, BuildingType bld) const;
    /// The tool to recruit the worker of a building of the type (none if a worker waits in a warehouse or the job is
    /// recruited without tool)
    GoodType GetRecruitTool(BuildingType bld) const;
    void AddExpandingOrder(GoodType good);
    /// Harvesters of deposits: from the trees, stone piles and map objects in the territory, not from the stock
    void AddDepositOrders();
    /// Harvesters for good with few of their source in reach get a renewer
    void AddRenewalOrders();
    /// F-110 (Nutzer, 2026-12-15): Ein neuer Erneuerer-Auftrag für einen vorhandenen Sammler ist benötigt, wenn der
    /// Spieler keinen Erneuerer dieses Typs hat (fertig, Baustelle oder platziert) und kein anderer nicht platzierter
    /// Auftrag dieses Typs schon der benötigte ist
    bool IsFirstRenewerOrder(BuildingType renewer) const;
    /// Verteilt die Arten der Erneuerer-Aufträge für vorhandene Sammler neu (höchstens einer je Typ benötigt, nur ohne
    /// Erneuerer dieses Typs)
    void UpdateRenewalKinds();
    /// A military building for the need (Schritt 3). Needed or expanding like the order it is for; one per need
    void AddTerritoryOrder(TerritoryNeed need, OrderKind kind, unsigned parent, GoodType ware, BuildingType bld,
                           const Source& source);
    /// No problem: one expanding military building at a time, for the region the scarcest wares come from
    void AddExpandingTerritoryOrder();
    /// The need of a military order still holds
    bool IsTerritoryNeeded(const Order& order) const;
    /// Wares with a source on the map, their source and how scarce they are (low forecast = high scarcity)
    struct ScarceSource
    {
        Source source;
        GoodType ware;
        double scarcity;
    };
    std::vector<ScarceSource> GetScarceSources() const;
    /// The region outside the territory for the military order: value = scarcity × amount (both normalized) − distance
    /// − danger (enemy military buildings). -1: none. `ware`: the ware the value comes from most
    int ChooseTargetRegion(const Order& order, GoodType* ware) const;
    /// All candidate regions for the military order, the best first, and the ware each one is for
    std::vector<unsigned> RankTargetRegions(const Order& order, std::vector<GoodType>* wares) const;
    /// Place of a military building toward the target region (type by the rules of the old AI at that place)
    MapPoint SearchMilitaryPlace(Order& order, bool& searchedAll);
    /// Place near the anchor: the nearest place meeting all rules, among those up to PLACE_BAND further the best by the
    /// preferences of the user (more of the source, fewer of the same type nearby, near the partners)
    MapPoint FindPlaceNear(const Order& order, const Recipe* recipe, MapPoint anchor, unsigned radius,
                           const std::vector<MapPoint>& partners);
    /// All rules for the place of the building of the order
    bool IsPlaceValid(const Order& order, const Recipe* recipe, MapPoint pt);
    /// Enough units of the source of the harvester in its reach at the place: only nodes its worker can walk to (path
    /// of at most 20 like the worker), each node shared with the other harvesters of the source reaching it (buildings,
    /// sites, sites ordered). At least UNITS_PER_HARVESTER, 1 if no other harvester reaches its nodes
    bool HasUnitsForHarvester(const Recipe& recipe, MapPoint pt) const;
    /// Die Sammler der Quelle und ihre Reichweite: Gebäude, Baustellen und vom Planer bestellte Baustellen
    std::vector<std::pair<MapPoint, unsigned>> GetHarvesters(const Source& source) const;
    /// L2: Kann ein weiterer Sammler des Rezepts im Gebiet etwas von seiner Quelle bekommen? Notwendige Bedingung der
    /// Platzregel (HasUnitsForHarvester): ein Knoten der Quelle, den kein Sammler erreicht, oder geteilte Anteile von
    /// zusammen mindestens UNITS_PER_HARVESTER. Je Quelle einmal je Planungsschritt gezählt
    const FreeSourceInfo& GetFreeSource(const Recipe& recipe) const;
    /// Das Rezept verlangt die Platzregel für seine Quelle (Sammler einer Quelle auf der Karte mit Reichweite)
    static bool UsesFreeSource(const Recipe& recipe);
    /// Das Gebäude des Rezepts stellt die Ware selbst her: als Produkt oder als Nebenprodukt, dessen Technologie
    /// erforscht ist (L9)
    bool ProducesWare(const Recipe& recipe, GoodType good) const;
    /// Leistung eines Gebäudes des Typs für einen Bedarf an diesen Waren, Waren/min: ein Gebäude mit wählbaren
    /// Produkten seine Kapazität über alle Produkte (Regel A), sonst die Summe seiner gemessenen Herstellung der Waren
    double OutputFor(BuildingType bld, const std::vector<GoodType>& wares) const;
    /// L3: Was ein Auftrag für den Bedarf noch beitragen kann (Waren/min): seine Leistung für die Waren, bei seinen
    /// Produkten nur der Teil, den andere Bedarfe in diesem Schritt noch nicht bekommen haben (Nebenprodukte entstehen
    /// nebenbei und werden nicht geteilt)
    /// Ergebnis: Produkte (geteilt), Nebenprodukte
    std::pair<double, double> FreeOutputFor(const Order& order, const std::vector<GoodType>& wares,
                                            const NeedKey& key) const;
    /// L3: Der Auftrag trägt `amount` seiner Produkte zum Bedarf bei (ersetzt, was er ihm vorher zugerechnet hatte)
    void UseOutput(unsigned orderId, const NeedKey& key, double amount);
    /// L6: Die Erzeuger der Waren, die nur nicht erforscht sind, werden für die Forschung vorgemerkt (Dringlichkeit:
    /// Prognose des Bedarfs, niedriger ist dringender)
    void AddResearchNeed(const std::vector<GoodType>& wares, double urgency);
    /// A clearing woodcutter with few trees left becomes one for good and gets a needed forester of the list
    void UpgradeClearingWoodcutters();

    // Sackgassen erkennen und ausweichen (Konzept „Problemlösung" vom 2026-12-05, DESIGN.md)
    /// Schlüssel eines Bedarfs: Mangel einer Gruppe, Eingang eines Auftrags (der Platz: seine kleinste Ware), Ware für
    /// Soldaten
    static NeedKey MakeNeedKey(OrderCause cause, unsigned groupOrParent, const std::vector<GoodType>& wares);
    /// Schlüssel des Vermerks: wie der Bedarf, ein Eingang aber je Gebäudetyp des Verbrauchers statt je Auftrag (der
    /// Vermerk gilt für jeden Auftrag dieses Typs und bleibt, wenn der Auftrag entfällt)
    NeedKey ToMarkKey(const NeedKey& key) const;
    /// Der Bedarf eines Vermerks für den Bericht
    std::string DescribeMarkNeed(const NeedKey& markKey, const std::vector<GoodType>& wares) const;
    /// Der Platz des Rezepts mit der Ware: seine Waren (sortiert), nur die Ware, wenn er nur sie nimmt
    static std::vector<GoodType> GetSlotWares(const Recipe& recipe, GoodType good);
    /// Der Bedarf, für den der Auftrag bestellt ist (Mangel, Eingang, Soldaten). Keiner bei anderen Gründen
    std::optional<NeedKey> GetOwnNeed(const Order& order) const;
    /// Die Waren des Bedarfs
    std::vector<GoodType> GetNeedWares(const NeedKey& key) const;
    /// Der Bedarf für den Bericht, z. B. „Mangel Shovel" oder „Coal für BronzeSmelter"
    std::string DescribeNeed(const NeedKey& key) const;
    const DeadEnd* FindDeadEnd(const NeedKey& markKey, BuildingType bld, GoodType good) const;
    /// Der Bedarf (Schlüssel des Vermerks) hat einen Weg ohne Sackgassen-Vermerk, auf dem ein Gebäude dazukommen kann,
    /// außer den Wegen in `excluded` (Gebäude, Ware)
    bool HasFreeWay(const NeedKey& markKey, const std::vector<GoodType>& wares,
                    const std::vector<std::pair<BuildingType, GoodType>>& excluded);
    /// Ein Erzeuger einer der Waren ist nur nicht erforscht, und der Spieler kann ihn erforschen (auch über
    /// Voraussetzungen)
    bool CanResearchProducer(const std::vector<GoodType>& wares) const;
    /// Die Technologien, die das Gebäude freischalten, bzw. deren erste erforschbare Voraussetzung (wie
    /// GetResearchWanted)
    void CollectTechsToward(BuildingType bld, std::vector<civ::TechIdx>& result) const;
    /// Die laufende Forschung führt zum Gebäude bzw. zu einem nicht erforschten Erzeuger einer der Waren
    bool IsResearchingToward(BuildingType bld) const;
    bool IsResearchingProducer(const std::vector<GoodType>& wares) const;
    /// Die Aufträge, die für den Bedarf zählen: die eigenen aus der Liste und die angerechneten dieses Schritts
    std::vector<unsigned> GetNeedSolutions(const NeedKey& key) const;
    /// Worauf der Auftrag wartet (aus seinem Zustand)
    std::vector<Wait> GetWaits(const Order& order);
    /// Wie viel von den Waren seit Spielbeginn dazugekommen ist (alle Quellen)
    uint64_t GetTotalGained(const std::vector<GoodType>& wares) const;
    /// Die Mängel dieses Schritts, die eine der Waren enthalten
    std::vector<NeedKey> GetShortageNeedsWith(const std::vector<GoodType>& wares) const;
    /// Regel 5: Vermerke, deren Ursache weg ist, fallen weg (am Anfang des Schritts)
    void CheckDeadEndRetry();
    /// Regeln 1 bis 4 nach der Bearbeitung der Liste: was vorankommt, welche Aufträge feststecken, Vermerke für ihre
    /// Wege; sie selbst entfallen, der Bedarf sucht im nächsten Schritt einen anderen Weg
    void AnalyzeProgress();
    /// Buildings and sites making an input of the recipe or using its product, the most central first (nearest to a
    /// warehouse), at most `max`
    std::vector<MapPoint> GetPartners(const Recipe& recipe, unsigned max) const;
    /// Warehouse for more helpers (the warehouses create them)
    void AddHelpersOrder(unsigned parent);
    /// Storage full: a needed warehouse (one at a time)
    void AddStorageOrder();
    /// Add the order. A needed order replaces the same expanding one (same building and ware, it would stand lower); an
    /// expanding order is not added if the same one exists. Not more than MAX_ORDERS_PER_TYPE of a building type
    Order* AddOrder(Order order);
    /// Orders of the building type in the list (any state)
    unsigned CountOrders(BuildingType bld) const;

    // Ways and buildings
    /// Producers of the ware usable as a way, the best first: not blocked, better tool, fewest new buildings, uses a
    /// surplus, highest measured output per building, lowest construction costs
    std::vector<WayCheck> RankProducers(GoodType good, unsigned depth);
    /// `given`: input that is there anyway (the surplus a consumer is ordered for)
    WayCheck CheckWay(unsigned recipeIdx, GoodType good, unsigned depth, GoodType given = GoodType::Nothing);
    /// The ware of the list which is best to make now (any of them would do). Nothing if none can be made. Mit Bedarf:
    /// ohne die Wege mit Sackgassen-Vermerk für ihn
    GoodType ChooseWare(const std::vector<GoodType>& wares, const NeedKey* need = nullptr);
    /// RankProducers für einen Bedarf: Wege mit Sackgassen-Vermerk für ihn gelten als blockiert (Grund: die Sackgasse)
    std::vector<WayCheck> RankProducersFor(GoodType good, const NeedKey* need);
    /// True if the input suffices for one more consumer of the recipe: it is in surplus, or its forecast stays at 0
    /// or above with what the new building uses in one balance length (measured value per building), oder das
    /// Gebäude stellt die Ware selbst her (MakesOwnInput)
    bool InputSuffices(GoodType input, const Recipe& consumer) const;
    /// Selbstversorger (makesOwnInput in EconomyGraph.h) mit dem Forschungsstand des Spielers
    bool MakesOwnInput(const Recipe& recipe, GoodType good) const;
    /// Ein Selbstversorger, dessen eigene Eingangsware nicht aus den Lagern reicht (InputSuffices ohne die
    /// Selbstversorgung): Er fängt mit den Pflanzen seiner Art an, die schon auf der Karte stehen. Er braucht dann
    /// davon welche im Gebiet (CheckWay) und in seiner Reichweite (IsPlaceValid)
    bool NeedsPlantsToStart(const Recipe& recipe) const;
    /// Die Quelle, die das Gebiet für ein weiteres Gebäude des Rezepts haben muss: die des Rezepts, für einen
    /// Selbstversorger nach NeedsPlantsToStart die stehenden Pflanzen seiner Art (Kartenobjekt)
    Source GetNeededSource(const Recipe& recipe) const;
    /// The input of the recipe suffices for one more building: its ware (InputSuffices), or with several wares their
    /// group. True if it has the given ware (the building is for it) oder eine Ware, die es selbst herstellt
    bool InputSlotSuffices(const RecipeInput& input, const Recipe& recipe, GoodType given = GoodType::Nothing) const;
    /// All inputs of the recipe suffice for one more building (InputSlotSuffices)
    bool InputsSuffice(const Recipe& recipe, GoodType given = GoodType::Nothing) const;
    Diagnosis Diagnose(const nobUsual& building, const Recipe& recipe, std::vector<GoodType>& missingInputs) const;
    /// Measured per building of the type and minute in the last balance length (all buildings of the type, also those
    /// with problems): made of the ware / used of the input. By the work time if no building of the type worked yet
    double ProducedPerBuilding(BuildingType bld, GoodType good) const;
    double UsedPerBuilding(BuildingType bld, GoodType good) const;
    /// Tool makers: tools one maker makes per minute while it works (measured, or by the work time)
    double OutputPerWorkingMinute(BuildingType bld) const;
    /// The building makes the ware (one of its products)
    bool MakesWare(BuildingType bld, GoodType good) const;
    /// A building of the type can work once finished: the forecasts of the tools it needs to work
    /// (CheckToolsAndHelpers) and of the helpers allow one more (all planned ones counted). `reason`: why not
    bool CanWorkWhenBuilt(BuildingType bld, std::string* reason = nullptr) const;
    /// Buildings of the type that wait (input or worker missing, no tool and not working without) and are not working.
    /// Auf Eingang wartet ein Gebäude nach der Messung über die Bilanzlänge (WaitsForInput), nicht nach dem Augenblick
    unsigned CountWaitingBuildings(BuildingType bld);
    /// F-111 (Nutzer, 2026-12-15): Das Gebäude wartet auf Eingang. Gemessen über die Bilanzlänge (WorkTimeMeasure):
    /// Produktivität (Ist- / Soll-Arbeitszeit) unter WAITING_BELOW_PRODUCTIVITY Prozent, und die Wartezeit auf Eingänge
    /// ist mindestens die Hälfte der Zeit, die an der Soll-Arbeitszeit fehlt. Beispiel: Soll 10 min, Ist 4 min (40 %),
    /// auf Eingänge gewartet 4 min von 6 fehlenden: wartet. Fahne 5 min voll, auf Eingänge 1 min: wartet nicht auf
    /// Eingang. Mit weniger als MIN_MEASURED_MINUTES Soll-Arbeitszeit: die Diagnose des Augenblicks („Eingang fehlt")
    bool WaitsForInput(const nobUsual& building, Diagnosis diagnosis) const;
    /// Buildings of the chain that makes the ware now: the best producer, the best producers of its inputs ... (and
    /// the renewer of a source it uses)
    std::vector<BuildingType> GetChain(GoodType good);
    /// Why the ware is missing, following its producers: "Holz: frei 0, Bilanz -3; Holzfäller: keiner arbeitet"
    std::string ExplainWare(GoodType good, unsigned depth);
    /// The construction material missing for the building in detail, e.g. "Bretter fehlen: 2 nötig, 0 frei (Lager 6,
    /// für Baustellen 6, für Aufträge darüber 0)". Empty if nothing is missing. `missing`: the wares that are missing
    std::string DescribeMissingMaterial(BuildingType bld, std::vector<GoodType>& missing) const;
    /// Self-solving order lacking material (ware and amount): cancel building sites outside the chain whose material is
    /// not built in yet and which are not the solution of a needed order, until enough comes back. Returns what was
    /// cancelled, for the reason
    std::string CancelSitesFor(const std::vector<std::pair<GoodType, unsigned>>& lacking);
    const Recipe* FindRecipe(BuildingType bld) const;
    /// Recipes making the source the renewer renews (harvesters)
    bool IsRenewable(const Source& source) const;
    /// The renewer of the source which the player may build, nullptr if there is none
    const Renewer* FindRenewer(const Source& source) const;
    /// How much of its source a harvester needs in reach at its place: clearing woodcutters CLEARING_MIN_TREES,
    /// harvesters for good of a renewable source RENEW_BELOW (fewer: a renewer comes first), other deposits
    /// MIN_DEPOSITS_IN_REACH, ore and fish 1
    unsigned GetMinSourceInReach(const Order& order, const Recipe& recipe) const;
    /// The order or one above it makes the ware or is of the building type (one more would be a loop). Headquarters as
    /// building: only the ware is checked
    bool IsInChain(unsigned orderId, GoodType good, BuildingType bld) const;
    /// Warehouse type to build (helpers, storage): the cheapest one allowed that stores people and all wares and needs
    /// no harbor place. Headquarters: none
    BuildingType ChooseWarehouse() const;
    /// The ware is a tool (made on order)
    static bool IsTool(GoodType good);
    /// All products of the recipe are tools: it works on order
    static bool IsToolMaker(const Recipe& recipe);
    /// Several products chosen by the distribution of all wares
    static bool IsMultiProduct(const Recipe& recipe);
    /// Regel A: what the buildings of the type with several products cannot make of all their products together, per
    /// minute. A group short of wares counts only for the type chosen for it (groupWares, groupForecast). evaluated:
    /// with the forecasts of the evaluation of shortages (orders for a shortage), otherwise with the forecasts
    double GetMultiProductUnmet(const Recipe& recipe, const std::vector<GoodType>& groupWares, double groupForecast,
                                bool evaluated);
    // The list
    Order* Find(unsigned id);
    const Order* Find(unsigned id) const;
    /// Removes the order and the not yet placed orders created for it
    void Remove(unsigned id);
    bool HasChildFor(unsigned parent, GoodType good) const;
    /// A building of an order created for this one is placed (the chain was started)
    bool HasPlacedChild(unsigned id) const;
    /// Removes the not yet placed orders created for this one (it cannot be built, they would be of no use)
    void RemoveUnplacedChildren(unsigned id);
    /// The order or one above it is blocked until the situation changes (no way, no place, not researched)
    bool IsChainBlocked(unsigned id) const;
    /// Sort key of an order: group (needed self-solving, needed, expanding), level of the basic economy, urgency ...
    /// An order created for another one is never below it
    struct SortKey
    {
        unsigned group, level;
        double urgency;
        unsigned rootSequence, depth, sequence;
    };
    SortKey GetSortKey(const Order& order) const;
    static bool IsAbove(const SortKey& lhs, const SortKey& rhs);
    double GetUrgency(const Order& root) const;

    // Working on the list
    /// Orders whose building is part of the chain making the construction material they lack
    void MarkSelfSolving();
    void ProcessList();
    void ProcessOrder(unsigned id, unsigned& searchBudget);
    /// Checks the rules. Returns the reason of the first rule not met (empty: all met) and sets the retry condition
    std::string CheckRules(const Order& order, RetryCondition& retry) const;
    /// Needed order: work on the unmet rule (e.g. order the producer of the missing material)
    void SolveRule(unsigned id, const RetryCondition& retry);
    /// Needed order lacking material: the material that is there is kept for it (orders below and other buildings
    /// must not take it)
    void KeepMaterial(const Order& order);
    MapPoint SearchPlace(Order& order, unsigned& searchBudget, bool& searchedAll);
    /// Expanding order which cannot be placed now: to the end of the list
    void MoveToEnd(Order& order, const std::string& reason, const RetryCondition& retry);

    // Rules
    /// The construction material for the building is there (after what the orders above in the list took)
    bool HasMaterial(BuildingType bld) const;
    /// Helpers in the warehouses not yet promised to building sites or asked for as workers
    int GetFreeHelpers() const;
    /// Builders in the warehouses and helpers who can become builders now
    unsigned GetAvailableBuilders() const;
    /// A building of the type needs a helper for its worker: no worker of its job is free in a warehouse
    bool NeedsHelper(BuildingType bld) const;
    /// Tools of the kind of the ware in the warehouses (all materials)
    unsigned GetToolStock(GoodType tool) const;
    /// The forecast of the tools the building needs to work and of the helpers allows it. Tools it needs: the tool to
    /// recruit its worker; tool reform: a tool of any of its slots if it does not work without tools (base speed 0),
    /// none otherwise. withList: only the planned entries of the building sites and of the orders above it in the list
    /// count (rules of the list); otherwise all planned ones. lacking: die fehlenden Werkzeuge, je Eintrag die Waren,
    /// von denen eine reicht
    std::string CheckToolsAndHelpers(const Order* order, BuildingType bld, bool withList,
                                     std::vector<std::vector<GoodType>>* lacking = nullptr) const;
    /// The helper part of CheckToolsAndHelpers (counted: the order is planned)
    std::string CheckHelpers(const Order* order, BuildingType bld, bool withList, bool counted) const;
    /// A needed order processed without being placed keeps its tools and helper for itself (orders below must not take
    /// them)
    void ClaimToolsAndHelpers(const Order& order);
    /// The situation at the start of the step
    Situation GetSituation() const;
    Situation ComputeSituation() const;
    bool IsRetryMet(const RetryCondition& retry, const Order& order) const;

    AIJH::AIPlayerJH& aijh_;
    const GamePlayer& player_;
    const CivAI& civAI_;
    unsigned reactionGFs_;
    unsigned currentGF_ = 0;
    Situation situation_;

    EconomySnapshot snapshot_;
    /// All groups
    std::vector<WareGroup> groups_;
    /// Group of each ware alone
    helpers::EnumArray<unsigned, GoodType> singleGroup_{};
    /// Group by its (sorted) wares
    std::map<std::vector<GoodType>, unsigned> groupIndex_;
    static constexpr unsigned NO_GROUP = std::numeric_limits<unsigned>::max();
    /// Group of all tools of a kind (iron and copper axes ...), NO_GROUP if there are none
    helpers::EnumArray<unsigned, Tool> toolKindGroup_{};
    /// Groups containing the ware
    helpers::EnumArray<std::vector<unsigned>, GoodType> groupsOf_;
    WareStatus soldiers_, helpers_;
    /// The ware is used by anything (input of a building, construction, tool, soldier equipment, military, research)
    helpers::EnumArray<bool, GoodType> hasUse_{};
    /// Recipes taking the ware as input
    helpers::EnumArray<std::vector<unsigned>, GoodType> consumers_;
    /// The planner decides about these buildings. Military buildings, harbor, shipyard ... stay with the old AI
    helpers::EnumArray<bool, BuildingType> managed_{};
    /// Clearing woodcutters placed whose mark (game command, kept in the savegame) is not executed yet
    std::vector<MapPoint> clearingPending_;
    /// Clearing woodcutters made woodcutters for good whose command is not executed yet
    std::vector<MapPoint> unclearingPending_;
    /// Orders whose construction costs are counted as planned at the start of the step
    std::vector<unsigned> plannedOrderIds_;
    /// Planned entries this step (costs, tools), any number of wares each, and the order each one is for (0: a building
    /// site)
    std::vector<OpenDemand> planned_;
    std::vector<unsigned> plannedFor_;
    /// Planned demand sent to the game last (SendPlannedDemand)
    std::vector<civ::PlannedDemand> sentPlanned_;
    /// A helper requested for the worker of each building site and planned order (the order, 0: a building site), and
    /// the workers of each job that are free in the warehouses and planned for them
    std::vector<unsigned> plannedHelpers_;
    helpers::EnumArray<unsigned, Job> workersPlanned_{};
    /// Tools (per group) and helpers kept by needed orders processed in this step without being placed
    std::vector<unsigned> toolsClaimed_;
    unsigned helpersClaimed_ = 0;
    /// GetChain per ware in this step
    std::map<GoodType, std::vector<BuildingType>> chainCache_;
    /// Construction material in the warehouses not needed by building sites at the start of the step (for the reasons)
    AIJH::ConstructionMaterial stepFreeMaterial_{};
    /// Building sites cancelled for self-solving orders this step (one cancel round per step)
    bool cancelledThisStep_ = false;
    /// Depth of GetSortKey following the orders an order is also for (guard against loops)
    mutable unsigned sortKeyDepth_ = 0;
    /// Inputs kept for an order higher in the list that cannot be built without them (ware -> order). Orders further
    /// down using one of them are not built in this step
    std::map<GoodType, unsigned> keptInputs_;
    /// Bedarf: herstellbar je Ware, Bedarf je Gruppe (Waren je Minute, 0: keiner) und je Gruppe die Lage, in der ein
    /// Auftrag ohne Pflicht wegfiel (bis zur nächsten Änderung keine weiteren Aufträge für den Bedarf)
    helpers::EnumArray<bool, GoodType> producible_{};
    std::vector<double> needPerMinute_;
    std::map<unsigned, Situation> needCaps_;
    /// Bedarfsaufträge, die in diesem Schritt ohne Zwang wegfielen, mit Grund (für den Bericht)
    std::vector<std::string> droppedNotes_;
    /// Bedarfe (nach Gruppe) ohne Auftrag in diesem Schritt: warum (für den Bericht)
    std::map<unsigned, std::string> needNotes_;

    /// Construction material in the current step: free in the warehouses, minus what the orders processed so far took
    /// (placed or kept for needed orders waiting for material)
    AIJH::ConstructionMaterial freeMaterial_{}, reservedMaterial_{};

    std::vector<Order> orders_;
    unsigned nextId_ = 1;
    unsigned nextSequence_ = 1;
    /// Results of CheckWay in the current step (by recipe, ware and given input)
    std::map<std::tuple<unsigned, GoodType, GoodType>, WayCheck> wayCache_;
    std::vector<FailedWay> failedWays_;
    /// Wares whose ways are being checked / resolved right now (to find loops)
    std::vector<GoodType> checking_, resolving_;
    /// Number of loops found while checking ways (results depending on a loop are not cached)
    unsigned numLoops_ = 0;

    /// Building sites placed by the planner: when and why (to tell needed from expanding sites, and for the report when
    /// one is torn down)
    struct Placement
    {
        unsigned gf;
        BuildingType building;
        OrderCause cause;
        OrderKind kind;
        /// Of its source in reach when it was placed, -1 if not counted (no source on the map, animals ...)
        int sourceInReach;
    };
    std::map<MapPoint, Placement, MapPointLess> placements_;
    /// The last buildings torn down because nothing was left in their reach (for the report)
    std::vector<std::string> tornDown_;
    /// Shortages (by group) and soldier wares without an order in this step: why (for the report)
    std::map<unsigned, std::string> shortageNotes_;
    std::map<GoodType, std::string> soldierNotes_;
    /// Inputs of an order (by order id) without an order in this step: why (for the report at the order)
    std::map<unsigned, std::vector<std::string>> inputNotes_;
    /// Überschüsse (nach Gruppe) ohne Verbraucher, weil ihre Verbraucher die Ware selbst herstellen (L9), für den
    /// Bericht
    std::map<unsigned, std::string> surplusNotes_;
    /// L3: je Auftrag, wie viel seiner Produkte (Waren/min) welchem Bedarf in diesem Schritt zugerechnet ist
    std::map<unsigned, std::map<NeedKey, double>> outputUse_;
    /// L2: je Quelle (Art, Index), was ein weiterer Sammler bekäme (je Planungsschritt neu)
    mutable std::map<std::pair<SourceKind, unsigned>, FreeSourceInfo> freeSourceCache_;
    /// L6: Gebäude, die nur nicht erforscht sind und einen benötigten Bedarf ohne Weg lösen würden, mit der
    /// Dringlichkeit (niedrigste Prognose der Bedarfe)
    std::map<BuildingType, double> researchNeeds_;
    /// Die benötigten Bedarfe dieses Schritts (ResolveShortage, Eingänge ohne Weg)
    std::map<NeedKey, NeedInfo> needs_;
    /// Sackgassen-Vermerke (bleiben, bis ihre Ursache weg ist)
    std::vector<DeadEnd> deadEnds_;
    /// Stehende Gebäude, die warten (Eingang, Werkzeug, Arbeiter) und deren Grund nicht vorankommt: Sie zählen nicht
    /// als „ein X wartet schon" (CountWaitingBuildings)
    std::vector<MapPoint> deadBuildings_;
    /// Bericht der Analyse: neue Vermerke und Mängel ohne Aussicht (unlösbar) dieses Schritts, Aufträge ohne
    /// Fortschritt
    std::vector<std::string> deadEndNotes_, unsolvedNotes_;
    unsigned numDeadOrders_ = 0;

    /// The calculation of the game (also for the distribution of all wares)
    std::unique_ptr<civ::EconomyForecast> forecast_;
    std::map<MapPoint, std::pair<Diagnosis, std::vector<GoodType>>, MapPointLess> diagnosisCache_;
    mutable std::map<std::tuple<MapCoord, MapCoord, BuildingType>, SourceInfo> sourceCache_;
    /// The ware is construction material of any building
    helpers::EnumArray<bool, GoodType> isMaterial_{};
    /// An order waits for the building site of an order placed for it: plan again soon
    bool followUp_ = false;
    unsigned lastReportMinute_ = std::numeric_limits<unsigned>::max();

    double lastStepUs_ = 0, maxStepUs_ = 0;
    unsigned numSteps_ = 0;
};

} // namespace civai

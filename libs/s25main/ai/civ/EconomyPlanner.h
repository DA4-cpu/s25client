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
#include "civ/WareValues.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <functional>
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
/// Why an order exists. It is removed when its cause is gone (not placed yet, no building of it placed)
enum class OrderCause : uint8_t
{
    /// A warehouse which creates helpers (the forecast of the helpers leaves none for one more building)
    Helpers,
    /// A warehouse, the storage is full
    Storage,
    /// Renews the source around a harvester (Order::near), e.g. a forester for a woodcutter. For a harvester without a
    /// place (Order::parent): the harvester is placed beside it
    Renewal,
    /// A military building for more land: for an order without a place, for a source only outside the territory, or for
    /// the expansion toward the region the scarcest wares come from (Order::territory)
    Territory,
    /// Roden (F-205, Nutzer 2026-12-25): ein rodender Holzfäller für einen Wald im eigenen Land, den noch kein
    /// Holzfäller erreicht. Unabhängig davon, ob Holz gebraucht wird
    Clearing,
    /// Zielplanung (2026-12-15): Das Gebäude fehlt in der Zielwirtschaft (EconomyPlanner::PlanGoals). Jedes Gebäude der
    /// Zielwirtschaft dient einem Ziel (Baumaterial, Werkzeuge, Soldaten, Forschung, Wissen), direkt oder als
    /// Zulieferer eines anderen Gebäudes der Zielwirtschaft. Order::forWare: die Ware, für die es gebaut wird,
    /// Order::goalWhy: die Kette bis zum Ziel
    Goal,
    /// Ein Wohnhaus: Es gibt weniger Betten als Siedler (T18 „Wohnhäuser“)
    Housing
};

/// Ziele der Zielplanung, das wichtigste zuerst (Reihenfolge in der Liste)
enum class PlanGoal : uint8_t
{
    /// Nahrung, Wasser und Wärme für die Siedler (T18 „Wohnhäuser“)
    Supply,
    /// Baumaterial für Baustellen, Aufträge und die Ausdehnung des Landes
    Material,
    /// Werkzeuge für Gebäude, die ohne sie nicht arbeiten, und für Bauarbeiter
    Tools,
    /// Laufende Soldatenproduktion (Waffen und Bier für die Rekrutierung)
    Soldiers,
    /// Goldmünzen, mit denen Soldaten im Rang steigen (T81, Nutzer 2026-12-31)
    Promotion,
    /// Transportmittel für Träger und Arbeiter (T85), z. B. Körbe
    Transport,
    /// Warenkosten der gewünschten Forschung
    Research,
    /// Wissenspunkte, die der gewünschten Forschung fehlen (Gebäude, die die fehlende Art geben)
    Knowledge,
    /// Überschuss verwerten (2026-12-16): Gebäude mit einem Eingang „nur Überschuss“ (Composter) für Waren, die sich
    /// im Lager stauen (Saatgut, Setzlinge)
    Disposal
};

/// Wofür die KI forscht: ein gesperrtes Gebäude oder ein Produkt, das ein Gebäude erst nach einer Technologie herstellt
/// (technology in outputs, workshops.lua)
struct ResearchTarget
{
    BuildingType building;
    /// Nothing: das Gebäude selbst
    GoodType product;

    // NOLINTNEXTLINE(google-explicit-constructor)
    ResearchTarget(BuildingType building, GoodType product = GoodType::Nothing) : building(building), product(product)
    {}
    bool operator<(const ResearchTarget& rhs) const
    {
        return building != rhs.building ? building < rhs.building : product < rhs.product;
    }
};

/// Eine Zeile der Zielwirtschaft: so viele Gebäude des Typs braucht die KI für ihre Ziele
struct PlanLine
{
    BuildingType building = BuildingType::Headquarters;
    /// Gebäude, dessen Gruppen Verschiedenes von der Karte nehmen (PlanType): die Gruppe. Sonst -1
    int group = -1;
    PlanType Type() const { return PlanType(building, group); }
    /// Arbeitsschritte je Minute, die der Plan von diesem Typ braucht (alle Waren, für die er im Plan steht)
    double steps = 0;
    /// Zusätzliche Gebäude ohne Warenbedarf (Wissenspunkte)
    double extra = 0;
    /// Gebäude, die der Plan braucht (steps / Leistung je Gebäude + extra), und aufgerundet
    double buildings = 0;
    unsigned target = 0;
    /// Vorhanden: fertig (außer erschöpften), Baustellen, bestellte Baustellen; und nicht platzierte Aufträge
    unsigned have = 0;
    unsigned ordered = 0;
    /// Das wichtigste Ziel, für das er gebraucht wird, und seine Stufe darin (0: stellt die Zielware her)
    PlanGoal goal = PlanGoal::Knowledge;
    unsigned depth = 0;
    /// Die Ware, für die er gebraucht wird (die erste), wie viel davon je Minute, und die Kette bis zum Ziel
    GoodType ware = GoodType::Nothing;
    double perMinute = 0;
    std::string why;
    /// Es kann kein weiteres Gebäude dazukommen (kein freies Vorkommen im Gebiet): nur die vorhandenen arbeiten
    bool canAdd = true;
    /// Alle fehlenden Gebäude dieses Typs kommen nur für Wissenspunkte: Ihr Vorkommen muss KNOWLEDGE_SOURCE_MINUTES
    /// reichen (F-211)
    bool longSource = false;
    /// Baumaterial, zu dessen Herstellung er gehört (z. B. der Brunnen in der Kette Rope ← Yarn ← Fasern ← Wasser)
    std::vector<GoodType> forMaterial;
    /// Warum dieser Typ für die weitere Menge gewählt wurde: seine Amortisationszeit und die der anderen Möglichkeiten,
    /// z. B. "Amortisation 9 min gegen Woodcutter 33 min". Leer: Die vorhandenen Gebäude reichen
    std::string compare;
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

/// What changes when the territory grows or shrinks, a technology is researched or buildings are removed
struct Situation
{
    /// warehouses: fertige Lager. Ein neues bringt Plätze in die Reichweite der Lagerträger (IsTooFarForPorters)
    unsigned land = 0, researched = 0, buildings = 0, warehouses = 0;

    /// Gibt es seitdem neue Plätze?
    bool HasNewPlaces(const Situation& earlier) const
    {
        return land != earlier.land || warehouses != earlier.warehouses;
    }
};

/// When a blocked order is tried again (cheap to check every step). Nur Militärgebäude ohne Bauplatz haben zusätzlich
/// eine Zeit (EconomyPlanner::MILITARY_RETRY_GFS)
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
        /// The tool the building needs is in a warehouse
        Tool,
        /// A technology was researched
        Research,
        /// No way to a ware it needs: tried again every step (the ways are checked anyway)
        NoWay,
        /// Military building: a soldier is free in the warehouses for it (one for every military building site)
        Soldiers,
        /// No place: the territory changed or buildings were removed
        NoPlace,
        /// Zielplanung (2026-12-16): Ein Eingang ist weder im Lager noch wird er hergestellt, und kein Erzeuger ist im
        /// Bau (CheckInputs). Jeden Schritt geprüft; fragt kein Baumaterial an
        Input
    };
    Kind kind = Kind::Now;
    /// Situation when the order was blocked
    Situation situation;
    /// GF, in dem der Auftrag blockiert wurde
    unsigned gf = 0;
};

/// One entry of the priority list: one building to place
struct Order
{
    unsigned id = 0;
    BuildingType building = BuildingType::Headquarters;
    /// Für welche Gruppe es gebaut wird (PlanType): Der Bauplatz braucht deren Quelle. -1: das ganze Gebäude
    int group = -1;
    PlanType Type() const { return PlanType(building, group); }
    OrderCause cause = OrderCause::Goal;
    /// Ware the building is ordered to make. Nothing: warehouses, renewers, military buildings for land
    GoodType forWare = GoodType::Nothing;
    /// Renewal: the type of the harvester it renews for
    BuildingType forBuilding = BuildingType::Headquarters;
    /// Order this one was created for (military building for its place, renewer for a harvester without a place). 0:
    /// none
    unsigned parent = 0;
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
    /// Needed order whose building is part of the chain making the construction material it lacks, and which can work
    /// (e.g. a woodcutter lacking boards). It gets the material before all other orders and buildings
    bool selfSolving = false;
    /// How many anchors of the place search were searched in this round (the search is spread over several steps if the
    /// computing budget runs out)
    unsigned centersTried = 0;
    /// Wohnhaus: Im ganzen Land war kein Platz mit einem Ufer in Reichweite frei, jetzt gilt jeder
    bool withoutShore = false;
    /// Where it was placed and when the start-up time ends (renewers)
    MapPoint placedAt = MapPoint::Invalid();
    unsigned startupEndGF = 0;
    /// Created (orders of the same urgency are sorted by this number, blocked ones get a new one at the end)
    unsigned sequence = 0;
    /// Territory: what the military building is for, the source to reach (kind None: land to build on) and the last
    /// step a need asked for it (source outside)
    TerritoryNeed territory = TerritoryNeed::None;
    Source territorySource;
    unsigned territoryStep = 0;
    /// Regel Baumaterial oder Werkzeug: was fehlt, je Eintrag die Waren, von denen eine reicht (das Werkzeug-Ziel der
    /// Zielplanung bestellt sie)
    std::vector<std::vector<GoodType>> waitEntries;
    /// Zielplanung (OrderCause::Goal): das Ziel, die Stufe in seiner Kette (0: stellt die Zielware her) und die Kette
    /// bis zum Ziel, z. B. "Grain für Brewery ← Beer für Soldaten"
    PlanGoal goal = PlanGoal::Knowledge;
    unsigned goalDepth = 0;
    std::string goalWhy;
    /// Nur für Wissenspunkte: Der Bauplatz braucht ein Vorkommen, das KNOWLEDGE_SOURCE_MINUTES reicht (F-211)
    bool longSource = false;
};

/// Plans the production and military buildings of the civilization mode (DESIGN.md, „Zielplanung"): from the goals
/// (construction material, tools, soldiers, research, knowledge) the target economy, the buildings missing in it as a
/// priority list, which is placed as far as construction material, builders, workers, tools and places allow
class EconomyPlanner
{
public:
    /// Balance length and threshold of a surplus (SURPLUS_FACTOR x consumption per minute, at least MIN_STOCK): set in
    /// civ/EconomyForecast.h (the same calculation for the distribution of all wares)
    static constexpr unsigned BALANCE_MINUTES = civ::BALANCE_MINUTES;
    static constexpr unsigned SURPLUS_FACTOR = civ::SURPLUS_FACTOR;
    static constexpr unsigned MIN_STOCK = civ::MIN_STOCK;
    /// Harvesters of other deposits (stone piles, map objects of lua) are placed where at least this many deposits are
    /// in reach (independent of the stock); sollte nicht in Depos rechnen sondern in verfügbaren Ressourcen der Depots
    static constexpr unsigned MIN_DEPOSITS_IN_REACH = 1;
    /// A harvester for good gets a renewer (forester) when fewer than this many of its source (trees) are in its reach
    static constexpr unsigned RENEW_BELOW = 7;
    /// A new harvester of a source on the map (trees, stone piles, map objects of lua, fish, ore) needs this many units
    /// of it in its reach, each node shared with the other harvesters of the source reaching it (Nutzer, 2026-11-18,
    /// for all sources). None of them reaching its nodes: 1 unit suffices
    static constexpr unsigned UNITS_PER_HARVESTER = 28;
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
    /// The list is worked on again for the orders made while working on it (military buildings, renewers), at most
    /// this many times per step
    static constexpr unsigned MAX_LIST_PASSES = 4;
    /// Farms and plantations: at least this many nodes for fields in their reach (fields there or free for new ones).
    /// Fewer at a building: diagnosis "Felder fehlen"; a new one is only placed where there are enough
    static constexpr unsigned MIN_FIELD_NODES = 4;
    /// Ein Köhler kommt nur dorthin, wo so viele Meiler gleichzeitig stehen können (F-209, Nutzer 2026-12-25)
    static constexpr unsigned MIN_PILE_PLACES = 3;
    /// The source and the fields around a building are counted again after this many GFs (they change slowly)
    static constexpr unsigned SOURCE_CHECK_GFS = 400;

    /// Radius around the anchors of a building (its renewer or harvester, an input placed for it, its partners) in
    /// which places are searched. Then the buildings holding territory are searched, each in its military radius
    static constexpr unsigned SEARCH_RADIUS = 15;
    /// Places up to this much further than the nearest place meeting all rules compete by the preferences
    static constexpr unsigned PLACE_BAND = 2;
    /// Dasselbe für Plantagen: Ein besserer Boden ist einen weiteren Weg der Träger wert (T9, Werte von Claude)
    static constexpr unsigned PLANTATION_PLACE_BAND = 10;
    /// So viele Knoten weiter weg darf eine Plantage stehen, wenn sie dort 1 % der üblichen Ernte mehr bringt.
    /// Beispiel: 10 Knoten weiter für 20 % mehr
    static constexpr double PLACE_NODES_PER_HARVEST = 0.5;
    /// Hof mit Herde: So viele Knoten mehr Abstand ist ihr ein Weideplatz mehr im Umkreis wert
    static constexpr double PLACE_NODES_PER_PASTURE = 3.;
    /// Military buildings: regions whose center is at most this far from an own military building or warehouse
    static constexpr unsigned MAX_TERRITORY_DISTANCE = 24;
    /// Zielplanung: Für eine Quelle, die die Zielwirtschaft braucht und die nur außerhalb liegt, auch Regionen bis zu
    /// so weit weg (das Land wächst Schritt für Schritt dorthin)
    static constexpr unsigned MAX_SOURCE_DISTANCE = 60;
    /// Ein Militärgebäude ohne Bauplatz wird nach so vielen GF wieder gesucht (1 Minute), auch wenn sich das Land nicht
    /// geändert hat: Plätze werden auch frei, wenn Bäume gefällt oder Vorkommen abgebaut werden, eine Straße wegfällt
    /// oder eine Sperre endet (NO_ROAD_GFS). Ohne diese Zeit suchte die KI nie wieder: Neues Land bringt nur ein neues
    /// Militärgebäude (F-124)
    static constexpr unsigned MILITARY_RETRY_GFS = 1200;
    /// So viele neue Knoten Land, die von dort aus zu Fuß erreichbar sind, muss ein Militärgebäude bei der Suche über
    /// alle Plätze bringen (etwa 3 Bauplätze, 7 Knoten sind 1 Bauplatz)
    static constexpr unsigned MIN_NEW_LAND = 20;
    /// Roden (F-205): Ein rodender Holzfäller kommt nur, wo mindestens so viele Bäume stehen, die noch kein anderer
    /// Holzfäller erreicht. Er kostet 6 Baumaterial und bringt so mindestens 12 Holz
    static constexpr unsigned CLEARING_MIN_TREES = 12;
    /// Wald zum Roden wird nach einer Suche ohne Ergebnis erst nach so vielen GF wieder gesucht (1 Minute): Bäume und
    /// Land ändern sich langsam, und die Suche geht über das ganze Land
    static constexpr unsigned CLEARING_RETRY_GFS = 1200;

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
    /// The woodcutter at the point clears land (mark of the game): no forester, torn down when his trees are gone
    bool IsClearingWoodcutter(MapPoint pt) const;
    /// So viele Meiler könnten um einen Köhler auf diesem Platz mindestens gleichzeitig stehen, wenn er mit einer
    /// Straße angeschlossen ist (F-209)
    unsigned CountPilePlaces(MapPoint pt) const;
    /// Ein Selbstversorger, dessen eigene Eingangsware nicht aus den Lagern reicht (InputSuffices ohne die
    /// Selbstversorgung): Er fängt mit den Pflanzen seiner Art an, die schon auf der Karte stehen. Er braucht dann
    /// davon welche im Gebiet (CheckWay) und in seiner Reichweite (IsPlaceValid)
    bool NeedsPlantsToStart(const Recipe& recipe) const;
    /// The planner decides about this building type (the old AI does not build it). Werften baut der Planer für Boote,
    /// die alte KI weiter für Schiffe
    bool IsManaged(BuildingType bld) const { return managed_[bld] && bld != BuildingType::Shipyard; }
    /// F-111 (Nutzer, 2026-12-15): Ein Gebäude wartet auf Eingang, wenn es in der Bilanzlänge weniger als diesen Anteil
    /// (Prozent) seiner Soll-Arbeitszeit gearbeitet hat und mindestens WAITING_INPUT_SHARE Prozent der fehlenden Zeit
    /// auf Eingänge gewartet hat (WaitsForInput)
    static constexpr unsigned WAITING_BELOW_PRODUCTIVITY = 70;
    /// Dieser Anteil (Prozent) der fehlenden Soll-Arbeitszeit muss Warten auf Eingänge sein (Nutzer, 2026-12-17)
    static constexpr unsigned WAITING_INPUT_SHARE = 30;
    /// Mit weniger Soll-Arbeitszeit (gerade erst besetzt) entscheidet der Augenblick (Diagnose „Eingang fehlt")
    static constexpr unsigned MIN_MEASURED_MINUTES = 1;

    /// Buildings, building sites and ordered sites of the type
    unsigned GetNumBuildings(const PlanType& type) const;
    /// Womit für dieses Rezept geplant wird: das Gebäude oder, bei mehreren Quellen, seine Gruppe
    PlanType TypeOf(const Recipe& recipe) const;
    /// Für welche Gruppe ein Gebäude mit mehreren Quellen an diesem Platz zählt: die, für die es gebaut wurde, solange
    /// ihre Quelle in Reichweite ist, sonst die mit dem größten Vorkommen (Plantage: die Pflanze, die dort am besten
    /// wächst). -1: Gebäude ohne mehrere Quellen
    int GetGroupAt(BuildingType bld, MapPoint pt) const;
    /// Quelle des Rezepts in Reichweite des Platzes (Plantage: Die Pflanze kann dort wachsen)
    bool HasSourceAt(const Recipe& recipe, MapPoint pt) const;
    /// Baustellen und bestellte Baustellen
    unsigned CountComing(const PlanType& type) const;
    /// The warehouses are full: their load reached the percentage of ai.lua (rttr:SetAIStorageFull) of their capacity.
    /// Then one more warehouse is ordered
    bool IsStorageFull() const;
    /// Die Träger eines Lagers kommen nicht nach: Alle Stellen sind besetzt, und die Aufträge warten im Mittel zu
    /// lange, oder viele Waren liegen schon zu lange an Fahnen. Dann kommt ein weiteres Lager
    bool IsTransportOverloaded() const;
    /// Fahne, an der ein weiteres Lager den wartenden Waren die meisten Wege spart. Ungültig: keine, bei der es sich
    /// lohnt
    MapPoint FindPlaceForWarehouse() const;
    /// Liegt der Platz zu weit vom nächsten Lager weg? Militärgebäude und Lager versorgt ein Lagerträger, er geht auf
    /// den Straßen höchstens TransportRules::porterDistance Knoten weit. Aus allen anderen Gebäuden gehen die Leute
    /// selbst ins Lager, höchstens TransportRules::maxDistance Knoten. Gerechnet wird der Weg vom Lager zur nächsten
    /// Fahne und von dort die Luftlinie. Beispiel: Die letzte Fahne ist 30 Knoten vom Hauptquartier entfernt, der Platz
    /// 15 Knoten von ihr: 45 ist mehr als 40, eine Werkstatt dort müsste alles von weit her bekommen
    bool IsTooFarForPorters(MapPoint pt, BuildingType bld) const;
    /// Ein guter Platz liegt nur außerhalb der Reichweite der Lagerträger: Ein weiteres Lager soll in seine Richtung
    bool HasFarPlace() const;
    /// Fahne in Reichweite der Lagerträger, die diesem Platz am nächsten ist: Dorthin soll das weitere Lager
    MapPoint FindPlaceTowardsFarPlace() const;
    /// Die Lager füllen sich: Zeit, das erste Lagerhaus zu erforschen
    bool IsStorageFilling() const;
    /// Text for the log: state, goals, target economy, research, problems and the list with reasons
    std::string GetReport() const;
    /// The order is not placed and not blocked: its construction costs, tools and worker are requested ("angefragt").
    /// A blocked order counts in no calculation (Nutzer, 2026-11-17). An order waiting for resources is not blocked
    /// (WaitsForResources)
    static bool IsPlanned(const Order& order);
    /// Waits for construction material, a builder, a tool, helpers or soldiers (state Blocked with that retry
    /// condition): it is built when they are there, it counts like a waiting order ("wartet" in the report)
    static bool WaitsForResources(const Order& order);
    /// Ein Gebäude wird abgerissen (für den Bericht). reason: warum
    void OnTornDown(MapPoint pt, BuildingType bld, const std::string& reason = "nichts mehr in Reichweite");
    /// Eine Baustelle des Planers fand keinen Anschluss an das Straßennetz und wurde abgerissen: Plätze im Umkreis
    /// NO_ROAD_RADIUS sind für NO_ROAD_GFS gesperrt (IsNoRoadPlace)
    void OnSiteNotConnected(BuildingType bld, MapPoint pt);
    /// Ein Platz nahe einer Baustelle, die keinen Anschluss an das Straßennetz fand (gesperrt, siehe
    /// OnSiteNotConnected)
    bool IsNoRoadPlace(MapPoint pt) const;
    /// Umkreis und Dauer der Sperre nach einer Baustelle ohne Anschluss an das Straßennetz
    static constexpr unsigned NO_ROAD_RADIUS = 3;
    static constexpr unsigned NO_ROAD_GFS = 12000;
    /// Zielwirtschaft des letzten Schritts (für Tests und den Bericht)
    const std::vector<PlanLine>& GetPlan() const { return plan_; }
    /// Soll-Rate der Soldatenproduktion (Soldaten je Minute), sobald das Soldatenziel gilt
    static constexpr double SOLDIER_GOAL_PER_MINUTE = 0.5;
    /// Soldatenziel nach Lage (F-114, Nutzer 2026-12-17): Es gilt, sobald die Soldaten im Lager über der Reserve
    /// (civ::SOLDIER_RESERVE = 16) nicht mehr für so viele Minuten reichen (Vorlaufzeit der eigenen Kette). Beispiel:
    /// Verbrauch 0,67 je Minute, das Ziel gilt ab 16 + 60 × 0,67 = 56 Soldaten im Lager
    static constexpr unsigned SOLDIER_LEAD_MINUTES = 60;
    /// Das Soldatenziel gilt gerade
    bool IsSoldierGoalActive() const { return soldierGoalActive_; }
    /// So viele jagdbare Tiere braucht ein Jäger in seinem Umkreis (wie AIPlayerJH::IsPlaceAllowed), geteilt mit den
    /// Jägern, die sie auch erreichen (Nutzer, 2026-12-17)
    static constexpr unsigned ANIMALS_PER_HUNTER = 9;
    /// F-122 (Nutzer, 2026-12-22): So viele Einheiten seiner Quelle muss ein neuer Sammler dieses Typs bekommen, damit
    /// das Vorkommen seine Fixkosten einbringt. 0: 1 Einheit reicht (siehe die private Funktion für ein Rezept)
    double GetUnitsToPayOff(BuildingType bld) const;
    /// Tiere im Umkreis eines Jägers am Punkt, jedes geteilt durch die Zahl der Jäger, die es erreichen (dieser und die
    /// vorhandenen, Baustellen und bestellten)
    double GetAnimalsForHunter(MapPoint pt) const;
    /// Die Warenwerte, mit denen der Planer rechnet: die der Gesamtverteilung (civ::WareValues)
    const civ::WareValues& GetWorths() const;
    /// Fixkosten eines weiteren Gebäudes in Arbeitsminuten: Baukosten, Bauarbeit, Bauplatz und die Fläche, die es
    /// allein nutzt (Wald eines dauerhaften Holzfällers mit seinem Anteil am Förster, Felder einer Plantage)
    double GetFixedCost(const PlanType& type) const;
    /// So viel mehr stellt ein Gebäude mit diesem Werkzeug je Minute her, als Anteil (0,56 = 56 % mehr): Tempo und
    /// Ausbeute multiplizieren sich. Arbeiter, die zu ihrer Quelle gehen, werden nur bei der Arbeit schneller, nicht
    /// auf dem Weg: Ihr Tempo zählt halb
    double GetToolGain(const Recipe& recipe, GoodType tool) const;
    /// So viele Gebäude nur für Wissen dieses Typs erlaubt das Baumaterial im Lager (F-117). Unbegrenzt, sobald die
    /// eigene Herstellung die Ausdehnung deckt
    unsigned GetMaterialForKnowledge(BuildingType bld) const;
    /// Wissenspunkte der Art, die ein Gebäude in den nächsten MEDIA_MINUTES Minuten mit seinen Wissensmedien bringt
    /// (F-156, Nutzer 2026-12-23): volle Arbeitszeit, aber nur so viel, wie die freien Eingänge reichen; davon der
    /// Teil, den die Art an den fehlenden Punkten hat (danach wählt die Werkstatt, civ::getMediaWeights). Macht es auch
    /// andere Waren, die gebraucht werden, teilt es seine Zeit gleichmäßig auf die Gruppen auf. Beispiel: BoneCarver,
    /// 1,2 Carved Bones je Minute, im Lager je 0,5 Punkte: 18 Punkte. Reichen die Bones nur für die Hälfte: 9
    ///
    /// @param numOwn So viele Gebäude des Typs gibt es schon, ihr Verbrauch ist von den freien Eingängen abgezogen. Das
    ///   Ergebnis gilt für eins davon. 0: für ein neues
    /// @param suppliedRecipe Diese Gruppe (Index in GetRecipes) bekommt alle ihre Eingänge
    double GetMediaPoints(const PlanType& type, civ::KnowledgeType knowledge, unsigned numOwn = 0,
                          std::optional<unsigned> suppliedRecipe = std::nullopt);
    /// Schneller wachsen (F-125, Nutzer 2026-12-22): Für so viele Militärgebäude (das billigste) reicht das
    /// Baumaterial, das nach allen Baustellen, Aufträgen und der normalen Ausdehnung der nächsten 10 Minuten übrig ist.
    /// 0, solange die eigene Herstellung die Ausdehnung nicht deckt; der Startvorrat zählt nicht
    double GetSpareMilitaryBuildings() const { return spareMilitaryBuildings_; }
    /// Militärbaustellen und bestellte Militärbaustellen
    unsigned CountMilitarySites() const;
    /// So viele Militärbaustellen für die Ausdehnung dürfen damit gleichzeitig stehen: 2, je 3 übrige eine mehr, bis 6
    static unsigned GetMaxExpansionSites(double spareBuildings);
    /// Mal so viele Soldaten je Minute sind damit das Ziel: 1 unter 10 übrigen, sonst 1 + übrige ÷ 20, höchstens 3
    static double GetSoldierGrowth(double spareBuildings);
    /// Verteilt die Bäume der Förster auf die Holzfäller: inReach[i] sind die Förster (0 bis numRenewers − 1), die
    /// Holzfäller i versorgen können. Jeder Holzfäller fällt fellRate Bäume je Minute, jeder Förster pflanzt plantRate.
    /// Ergebnis: Bäume je Minute für jeden Holzfäller, zusammen so viele wie möglich. Beispiel: Holzfäller A und B
    /// stehen bei Förster 1, B auch bei Förster 2: B bekommt seine Bäume von 2, damit A die von 1 bekommt
    static std::vector<double> ShareRenewers(const std::vector<std::vector<unsigned>>& inReach, unsigned numRenewers,
                                             double fellRate, double plantRate);
    /// Duration of the last step and the maximum (microseconds)
    double GetLastStepUs() const { return lastStepUs_; }
    double GetMaxStepUs() const { return maxStepUs_; }
    /// Forschung für die Zielwirtschaft: die Technologien zu den Erzeugern, die nur nicht erforscht sind (sie schalten
    /// einen frei, oder sie sind die erste fehlende Voraussetzung dafür), das wichtigere Ziel und die billigste
    /// Forschung zuerst. Nur Technologien, die der Spieler jetzt erforschen kann. Leer: keine Forschung gebraucht
    std::vector<civ::TechIdx> GetResearchWanted() const;
    /// Herstellbar: Ein fertiges Gebäude, das die Ware herstellen kann, arbeitet, hat in der Bilanzlänge eine
    /// hergestellt oder ist nur von der Gesamtverteilung angehalten. Eine Ware, die mit einer anderen zusammen
    /// entsteht, wenn ihr Gebäude so Waren herstellen kann
    bool IsProducible(GoodType good) const { return producible_[good]; }
    /// F-256 „KI-Regeln gegen Gebäude ohne Eingänge“ (Nutzer 2026-12-29), Regel 3: Ein Erzeuger ist im Bau, der die
    /// Ware kurz nach seiner Fertigstellung liefert. Dafür liegen seine eigenen Eingänge schon bereit, an seinem Platz
    /// gibt es die Quelle (CanMakeAt), und er muss nichts wachsen lassen. Beispiel: Ein Woodcutter liefert sofort Holz.
    /// Eine FiberFarm liefert erst 10 bis 20 Minuten später: Ihr Abnehmer wartet, bis die ersten Fasern da sind
    bool WillBeMadeSoon(GoodType good) const;
    /// F-256, Regel 4: Nach den Preisen der Inputverteilung sind die Eingänge woanders mehr wert als das, was dieses
    /// Gebäude daraus macht. Es stünde da und bekäme nichts
    bool IsOutbid(const Recipe& recipe) const;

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
        /// An input of the producer is in surplus (preferred among equal ways: the surplus is used)
        bool usesSurplus = false;
        /// Another producer can be placed (false: no place was found, the existing ones make the ware)
        bool canAdd = true;
        /// Der Weg braucht ein neues Gebäude, dessen Baumaterial jetzt fehlt (weniger im Lager als nötig, kein Gebäude
        /// stellt es her): dieses Gebäude oder ein Erzeuger eines Eingangs. Beispiel: Fasern von der SheepFarm brauchen
        /// Wasser, Wasser braucht einen Brunnen, der Brunnen kostet Rope. Ein Weg ohne fehlendes Baumaterial geht vor
        bool lacksMaterial = false;
        /// Blocked: why, for the list (e.g. "kein Lehmvorkommen im Gebiet")
        std::string reason;
        /// Blocked because of these inputs (no way to make them, not enough there)
        std::vector<GoodType> missingInputs;
        /// Blocked because the source of a producer (this one or one of an input) is only outside the territory: that
        /// producer, its ware and source
        bool outside = false;
        BuildingType outsideBuilding = BuildingType::Headquarters;
        GoodType outsideWare = GoodType::Nothing;
        Source outsideSource;
        /// Alle Quellen nur außerhalb des Gebiets, die den Weg möglich machten (der erste Eintrag ist outside...).
        /// Beispiel: Die Brauerei nimmt Wheat, Corn oder Kangaroo Grass; liegen WheatDeposit, CornDeposit und
        /// KangarooGrassDeposit nur außerhalb, stehen alle drei hier
        struct OutsideSource
        {
            BuildingType building;
            GoodType ware;
            Source source;
        };
        std::vector<OutsideSource> outsideAll;
    };
    /// A way to a ware for which no place was found. Not tried again before the situation changed
    struct FailedWay
    {
        GoodType ware;
        PlanType type;
        Situation situation;
        /// Kein Platz mit einem Vorkommen, das für ein Gebäude nur für Wissen lange genug reicht (F-211). Für seine
        /// Ware kann der Typ trotzdem gebaut werden
        bool longSource = false;
    };
    /// Was ein Sammler einer Quelle auf der Karte im Gebiet noch bekommen kann (L2, gleiche Regel wie
    /// HasUnitsForHarvester): Knoten der Quelle im Gebiet, davon von keinem Sammler erreicht, und die geteilten Anteile
    struct FreeSourceInfo
    {
        unsigned step = 0;
        bool free = false;
        unsigned nodes = 0, freeNodes = 0;
        double sharedUnits = 0;
        /// So viele Einheiten muss ein neuer Sammler bekommen (GetUnitsToPayOff), und so viele gibt es höchstens an
        /// einem Platz (in den Regionen, die sein Umkreis berühren kann; nur gezählt, wenn payOff > 0)
        double payOff = 0, bestUnits = 0;
        /// Sammler dieser Quelle (Gebäude, Baustellen, bestellte Baustellen)
        unsigned harvesters = 0;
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
    Diagnosis GetDiagnosis(const nobUsual& building, const Recipe& recipe, std::vector<GoodType>& missingInputs) const;
    /// The source and the fields around the point for a building of the type (cached for SOURCE_CHECK_GFS)
    const SourceInfo& GetSourceInfo(MapPoint pt, BuildingType bld, const Recipe& recipe, bool placed) const;
    /// The building grows fields around it (farm, plantation of lua)
    bool NeedsFields(BuildingType bld) const;
    /// Nodes for fields of the building type around the point: fields there and nodes free for new ones
    unsigned CountFieldNodes(const PlanType& type, MapPoint pt, bool placed) const;
    /// A plantation of the player has or could put a field on the point (or on the flag of a building there)
    bool IsFieldPlace(MapPoint pt) const;
    /// Der Knoten ist ein Feld einer Plantage (bepflanzt oder bepflanzbar)
    bool IsFieldNode(MapPoint node) const;
    void UpdateWorkingBuildings();
    void UpdatePlacedOrders();

    /// Herstellbar je Ware in diesem Schritt (aus der Diagnose der Gebäude)
    void UpdateProducible();
    /// Baumaterial, das hergestellt wird, aber nicht ins Lager kommt (2026-12-15, Beispiel Rope: Die WoodWorkshop nimmt
    /// es als Eingang, sobald es fertig ist): Der Auftrag darf ohne das Material platziert werden, wenn jede fehlende
    /// Kostengruppe eine Ware hat, die ein Gebäude herstellt, keine Baustelle des Spielers noch auf eine Ware der
    /// Gruppe wartet und in diesem Schritt kein anderer Auftrag dafür früh platziert wurde. Die Baustelle fragt das
    /// Material an und bekommt es wie ein Gebäude seinen Eingang. So wartet höchstens eine Baustelle je Ware
    bool MayPlaceBeforeMaterial(BuildingType bld) const;

    // Zielplanung (2026-12-15, DESIGN.md „Zielplanung")
    /// Ziele bestimmen, daraus die Zielwirtschaft (plan_) berechnen, Forschung vormerken, Aufträge anlegen/entfernen
    void PlanGoals();
    /// Bedarf an einer der Waren (perMinute Waren je Minute) für ein Ziel. Zuerst deckt ihn die freie Leistung der
    /// vorhandenen Erzeuger (auch pausierte, Baustellen und im Plan schon stehende), danach die Möglichkeit mit der
    /// kleinsten Amortisationszeit, auch gemischt: neue Gebäude, Umwandler, Werkzeuge für vorhandene Gebäude. Die
    /// Eingänge werden als Bedarf weitergegeben. why: wofür (die Kette bis zum Ziel)
    /// root: beim Baumaterial die Ware, für deren Herstellung die Kette ist (Rücklage an Baumaterial, materialReserve_)
    void PlanDemand(const std::vector<GoodType>& wares, double perMinute, PlanGoal goal, const std::string& why,
                    unsigned depth, GoodType root = GoodType::Nothing);

    // Warenwerte und Amortisationszeit (Nutzer, 2026-12-17 und 2026-12-22, DESIGN.md „KI plant nach Warenwerten“).
    // Alle Werte in Arbeitsminuten (civ::WareValues)
    /// Eine Möglichkeit, eine Ware des Bedarfs herzustellen: ein Gebäudetyp. Alle Angaben je Ware, die der Bedarf
    /// bekommt
    struct PlanOption
    {
        WayCheck way;
        GoodType good = GoodType::Nothing;
        /// Die Waren des Bedarfs
        std::vector<GoodType> wares;
        /// Die Ware kommt bei jedem Arbeitsschritt. Sonst hängt sie von Umständen ab (der Holzfäller bringt LindenBast
        /// nur von Linden): Ein Gebäude, das sie immer herstellt, geht vor
        bool everyStep = true;
        /// Die Ware ist auch Baumaterial: Baustellen nehmen sie weg (Reed ist Faser und Dachmaterial). Für einen
        /// anderen Zweck geht eine Ware vor, die kein Baumaterial ist
        bool takenBySites = false;
        /// Umwandler: So viele Waren des Bedarfs verbraucht er für 1, die er zusätzlich gibt. Beispiel Sägewerk: aus 1
        /// Stamm 2 Bretter, beide sind Baumaterial; je Baumaterial mehr verbraucht es 1 Stamm. 0: kein Umwandler
        double ownUse = 0;
        /// Arbeitsschritte je Ware und so viele Waren gibt ein Gebäude dem Bedarf je Minute
        double steps = 1, output = 0.01;
        /// Wert der Eingänge und des Verschleißes je Ware, ohne den Wert der anderen Waren desselben Schritts
        double unitCost = 0;
    };
    /// Eine Möglichkeit je Gebäudetyp, der eine der Waren herstellen kann (auch gesperrte Wege:
    /// PlanOption::way.blocked)
    std::vector<PlanOption> GetPlanOptions(const std::vector<GoodType>& wares);
    /// Die Zahlen der Möglichkeit für das Rezept und die Ware. Leer: Es verbraucht so viel von den Waren, wie es gibt
    std::optional<PlanOption> MakePlanOption(const Recipe& recipe, GoodType good,
                                             const std::vector<GoodType>& wares) const;
    /// Der Eingang gehört zum Bedarf selbst (Umwandler): alle seine Waren sind Waren des Bedarfs
    static bool IsOwnUse(const RecipeInput& input, const std::vector<GoodType>& wares);
    /// Amortisationszeit in Minuten, wenn neue Gebäude der Möglichkeit `amount` Waren je Minute geben: Fixkosten (auch
    /// der Zulieferer, ohne das, was vorhandene Gebäude noch frei haben) ÷ (Nettowert je Ware × Menge). value: Wert
    /// einer Ware für den Bedarf. existing: Vorhandene Gebäude geben die Menge, es fehlen höchstens Zulieferer
    double GetPayback(const PlanOption& option, double amount, double value, bool existing = false);
    /// So viele Waren je Minute kann die Möglichkeit mit Eingängen herstellen, die vorhandene Gebäude noch frei haben
    /// (oder die Überschuss sind)
    double GetSuppliedAmount(const PlanOption& option);
    /// F-256, Regel 2: Die Waren je Minute sind auf keinem Weg zu bekommen, der jetzt möglich ist. Liegt genug für
    /// SUPPLY_FROM_STOCK_MINUTES im Lager, zählen sie als vorhanden
    bool IsOutOfReach(const std::vector<GoodType>& wares, double rate);
    /// Eingänge der Möglichkeit, die für `amount` Waren je Minute nicht zu bekommen sind, mit der fehlenden Menge
    std::vector<std::pair<const RecipeInput*, double>> FindInputsOutOfReach(const PlanOption& option, double amount);
    /// Wert einer Ware für einen Bedarf, der jede der Waren nimmt: mindestens der Grundwert
    double GetDemandValue(const std::vector<GoodType>& wares) const;
    /// Preis eines Eingangs: höchstens der Grundwert (fehlt er, kommen seine Erzeuger dazu: GetChainCost)
    double GetInputPrice(const std::vector<GoodType>& wares) const;
    /// Verschleiß der Werkzeuge je Arbeitsschritt (Mittel der vorhandenen Gebäude des Typs)
    double GetWearPerStep(BuildingType bld) const;
    /// Lohn aller Leute des Gebäudes für einen Arbeitsschritt in Arbeitsminuten (civ::ProductionCosts). Ist Arbeit
    /// knapp und teuer, lohnen sich zuerst Gebäude, die wenig davon brauchen
    double GetLabourPerStep(const Recipe& recipe) const;
    /// Fixkosten der Gebäude, die fehlen, damit es `rate` Waren je Minute mehr gibt (mit deren Zulieferern). 0: Die
    /// vorhandenen haben so viel frei, oder die Ware ist Überschuss
    double GetChainCost(const std::vector<GoodType>& wares, double rate);
    /// Neue Gebäude für die Waren: Fixkosten für wenig davon (ein Gebäude je Stufe) und je Ware und Minute bei viel
    struct SupplyCost
    {
        double lump = 0, perRate = 0;
        bool possible = true;
    };
    SupplyCost GetSupplyCost(const std::vector<GoodType>& wares, unsigned depth);
    /// Freie Leistung des Gebäudetyps in Gebäuden: vorhandene und im Plan schon stehende minus was der Plan ihnen schon
    /// gibt. Ein Viertel Gebäude mehr zählt noch als gedeckt
    double GetSpareBuildings(const PlanType& type);
    /// Waren je Minute, die vorhandene Gebäude noch frei haben
    double GetSpareOutput(const std::vector<GoodType>& wares);
    /// CountPlanHave, je Schritt einmal je Typ gezählt
    unsigned GetPlanHave(const PlanType& type);
    const PlanLine* FindPlanLine(const PlanType& type) const;
    /// Gebäude, die eine Zeile des Plans braucht: Ein angefangenes zählt erst ab einem Viertel (1,2 sind 1, 1,3 sind 2)
    static unsigned GetPlanTarget(double buildings);
    /// Die Menge in die Zielwirtschaft eintragen und die Eingänge als Bedarf weitergeben
    void AddToPlan(const PlanOption& option, const std::vector<GoodType>& wares, double amount, PlanGoal goal,
                   const std::string& why, unsigned depth, GoodType root, const std::string& compare);
    /// Für den Rest des Bedarfs kann kein Erzeuger gebaut werden: Forschung, Vorkommen außerhalb
    void PlanBlockedDemand(const std::vector<GoodType>& wares, const std::vector<PlanOption>& options, bool someCovered,
                           PlanGoal goal, const std::string& why);
    /// Forschung nach Wert (Konzept 9.2): ein gesperrter Erzeuger, der sich mit den Kosten der Forschung deutlich
    /// schneller bezahlt macht als der beste baubare
    void PlanResearchByValue(const std::vector<GoodType>& wares, double amount, double value, double bestPayback,
                             PlanGoal goal);
    /// Forschung zu einem Gebäude oder Produkt vormerken (niedrige Dringlichkeit zuerst; die niedrigste gilt)
    void AddResearchNeed(const ResearchTarget& target, double urgency);
    /// Ein erforschtes Gebäude hat keinen Weg zu einem Eingang, weil dessen Erzeuger nicht erforscht ist: die Forschung
    /// dahin vormerken, über alle Stufen der Kette. checked: schon angesehene Waren. true: etwas vorgemerkt
    bool AddResearchForInputs(const Recipe& recipe, double urgency, std::vector<GoodType>& checked);
    /// Was für die Ware aus diesem Rezept noch erforscht werden muss: das Gebäude, sonst das Produkt. Nichts: nichts
    std::optional<ResearchTarget> GetLockedTarget(const Recipe& recipe, GoodType good) const;
    /// Die Technologien, die das Gebäude bzw. das Produkt freischalten
    std::vector<civ::TechIdx> GetTechsFor(const ResearchTarget& target) const;
    static std::string GetTargetName(const ResearchTarget& target);
    /// Fixkosten für einen Wissenspunkt: das billigste Gebäude, das die Art beim Bau gibt und gebaut werden kann (ohne
    /// Wissensmedien, sie brauchen Zeit). 0: keins
    double GetKnowledgePrice(civ::KnowledgeType type) const;
    /// Das Gebäude (eine seiner Gruppen) macht Wissensmedien, deren Technologie erforscht ist
    bool MakesMedia(const PlanType& type) const;
    /// Wissenspunkte der Art (Zehntel), die in den nächsten MEDIA_MINUTES Minuten aus den Wissensmedien der vorhandenen
    /// Gebäude und der Baustellen kommen: gemessen in der Bilanzlänge, für Baustellen und neue Gebäude GetMediaPoints
    int GetComingMedia(civ::KnowledgeType type);
    /// Anteil der Art an allen fehlenden Wissenspunkten der Arten in `types` (0 bis 1)
    double GetMissingShare(civ::KnowledgeType type, const std::vector<civ::KnowledgeType>& types) const;
    /// Ein weiteres Gebäude des Rezepts kann einen Platz bekommen: erforscht, Quelle im Gebiet, freies Vorkommen, und
    /// die Platzsuche ist nicht schon gescheitert
    bool CanAddBuilding(const Recipe& recipe) const;
    /// Ein neuer Holzfäller wäre rodend: Genug Bäume, die noch kein Holzfäller erreicht (UNITS_PER_HARVESTER)
    bool IsForestFree(const Recipe& recipe) const;
    /// Bauplätze (klein), die ein Gebäude allein nutzt: Wald eines dauerhaften Holzfällers, Felder einer Plantage
    double GetExclusivePlaces(const Recipe& recipe) const;
    /// Plantage: So gut wächst die Pflanze des Rezepts bei einem neuen Gebäude voraussichtlich, von 0,01 bis 1 (T9).
    /// Das größere von zwei Mitteln: bei den eigenen Plantagen, die für diese Pflanze zählen, und auf allen Knoten im
    /// eigenen Land, auf denen sie wächst. Andere Rezepte: 1
    double GetExpectedGrowth(const Recipe& recipe) const;
    /// Hof: So viel bringt die Tierart des Rezepts im Klima des eigenen Lands im Mittel, von 0,5 bis 1
    /// (civ::getBreedYield an den Lagern und Militärgebäuden)
    double GetExpectedBreedYield(const Recipe& recipe) const;
    /// So viel der üblichen Menge dieser Ware bringt ein Arbeitsschritt bei diesem Wachstum
    /// (Content::GetHarvestPercent, 1 = alles). Eigenes Saatgut und andere Gebäude: 1
    double GetHarvestFactor(const Recipe& recipe, GoodType good) const;

    /// Werkzeuge für vorhandene Gebäude mit leerem Werkzeugplatz als Möglichkeit, mehr herzustellen (Konzept 7.8)
    struct ToolOption
    {
        GoodType tool = GoodType::Nothing;
        /// Gebäude des Typs, deren Platz leer ist
        unsigned empties = 0;
        /// So viel mehr stellt eines davon her (GetToolGain)
        double gain = 0;
        /// Fixkosten des Werkzeugmachers und seiner Kette ÷ Nutzen aller leeren Plätze, die er füllen kann, je Minute
        double payback = 0;
        /// Der Werkzeugmacher steht, hat in der Bilanzlänge aber keines gemacht: Die Menge zählt nicht als gedeckt
        bool stalled = false;
    };
    void UpdateToolOptions();
    /// Zeile der Zielwirtschaft für den Gebäudetyp (angelegt, wenn es sie nicht gibt)
    PlanLine& GetPlanLine(const PlanType& type, PlanGoal goal, unsigned depth);
    /// Name für Bericht und Entscheidungen, bei mehreren Quellen mit der Quelle: "OreCollector (Copper Deposit)"
    std::string typeName(const PlanType& type) const;
    /// Arbeitsschritte je Minute, die ein Gebäude des Rezepts im Mittel schafft (Arbeitszeit aus den Spieldaten mal
    /// Wirkungsgrad: Sammler und Plantagen laufen weit, Werkstätten warten auf Träger)
    static double PlanStepsPerBuilding(const Recipe& recipe);
    /// Stück je Arbeitsschritt nach den Spieldaten (ohne Werkzeuge): outputRatio ÷ steps, die anderen Waren einer
    /// Gruppe nach ihrer Menge je Stück der ersten
    static double GetPiecesPerStep(const Recipe& recipe, GoodType good);
    /// So viel von den Waren stellt ein Gebäude des Rezepts je Minute her, wenn es Eingänge hat und nicht pausiert (für
    /// die Zahl der Gebäude im Plan): hergestellt ÷ (Soll-Arbeitszeit − Wartezeit auf Eingänge) aller Gebäude des Typs,
    /// wenn das zusammen mindestens MIN_OUTPUT_MINUTES Minuten sind; zwischen der Hälfte und dem Dreifachen des Werts
    /// aus den Spieldaten. Sonst nach den Spieldaten. Beispiel: 6 Holzfäller, 4 davon pausiert, die 2 anderen fällen in
    /// 20 Minuten Arbeitszeit 12 Bäume: 0,6 je Minute (nicht 12 ÷ 10 ÷ 6 = 0,2). Gebäude mit mehreren Produkten: nach
    /// den Spieldaten (gemessen teilen sie ihre Zeit auf die Produkte auf)
    /// Bestimmt der gefällte Baum, ob etwas entsteht (DependsOnTheTree), gilt die untere Grenze nicht: 0, wenn die
    /// Holzfäller nichts davon brachten
    /// Plantage: nach den Spieldaten mal der Ernte, die das Klima erwarten lässt (GetHarvestFactor)
    double PlanOutputPerBuilding(const Recipe& recipe, GoodType good, const std::vector<GoodType>& wares) const;
    /// Der Bedarf nimmt vom Holzfäller nur, was von einzelnen Baumarten kommt (LindenBast, BirchBark, ein bestimmtes
    /// Holz), nicht jedes Holz: Wie viel er davon bringt, hängt von den Bäumen in seiner Nähe ab. Ebenso beim Jäger
    /// Waren von einzelnen Tierarten (Häute, Federn, Ivory)
    static bool DependsOnTheTree(const Recipe& recipe, const std::vector<GoodType>& wares);
    /// Vorhandene Gebäude des Typs für die Zielwirtschaft: fertige (außer erschöpften), Baustellen, bestellte
    /// Baustellen
    unsigned CountPlanHave(const PlanType& type);
    /// Baumaterial-Ziel: je Kostengruppe Waren je Minute (Baustellen, Aufträge, Ausdehnung; abzüglich Lager)
    std::vector<std::pair<std::vector<GoodType>, double>> GetMaterialGoal(std::string& note);
    /// Kosten der Forschung zu einem Gebäude oder Produkt in Wissenspunkten (alle noch nicht erforschten Technologien
    /// bis dahin, je Oder-Gruppe die billigste). Groß, wenn es nicht erforschbar ist
    int GetResearchDistance(const ResearchTarget& target) const;
    /// Wissenspunkte je Art (Zehntel), die alle Technologien bis zum Gebäude zusammen belegen
    civ::KnowledgePoints GetPathKnowledge(const ResearchTarget& target) const;
    /// Neue Zulieferer für ein Gebäude nur für Wissen
    struct KnowledgeSupplier
    {
        PlanType type;
        unsigned count;
        GoodType ware;
    };
    /// Ein Gebäude für Wissenspunkte
    struct KnowledgeOption
    {
        BuildingType building = BuildingType::Headquarters;
        int group = -1;
        /// Nur für Wissen: Die Wirtschaft braucht sein Produkt nicht
        bool onlyKnowledge = false;
        /// Es stünde nur da, weil von allen seinen Waren genug da ist (F-211): nur, wenn es kein anderes Gebäude gibt
        bool standsStill = false;
        /// Zulieferer, die für seinen vollen Betrieb fehlen (nur für Wissen)
        std::vector<KnowledgeSupplier> suppliers;
        /// Für so viele davon auf einmal reichen die freien Eingänge
        unsigned maxCount = std::numeric_limits<unsigned>::max();
        /// Fixkosten und Wissenspunkte der Art, mit den Zulieferern
        double cost = 0;
        double points = 0;
        /// Davon die eigenen des Gebäudes (Bau und Wissensmedien) und die aus seinen Wissensmedien
        double ownPoints = 0, mediaPoints = 0;

        unsigned GetNumBuildings() const
        {
            unsigned result = 1;
            for(const KnowledgeSupplier& supplier : suppliers)
                result += supplier.count;
            return result;
        }
    };
    /// Wissensziel (F-117, Nutzer 2026-12-17): der Gebäudetyp mit den geringsten Fixkosten je Wissenspunkt der Art.
    /// Zuerst Gebäude, deren Produkt die Wirtschaft braucht (Zielwirtschaft, Ketten der gewünschten Forschung), erst
    /// danach Gebäude nur für Wissen. Immer nur mit gültigem Bauplatz.
    /// Gebäude nur für Wissen nach F-129 (Nutzer, 2026-12-22): 1. Von jedem Eingang ist genug für vollen Betrieb frei.
    /// 2. Reicht ein Eingang nicht, kommen die fehlenden Zulieferer mit und zählen mit ihren Kosten und Punkten. 3.
    /// Keins verbraucht Baumaterial, das auf Baustellen fehlt. Beispiel: 1 DiggingPit bringt 1,2 Loam je Minute, 1
    /// AdobeProducer verbraucht 1,7: Zum ersten AdobeProducer kommen 2 DiggingPits, zusammen 19 Baumaterial für 4
    /// Industrie-Wissenspunkte.
    /// Wissenspunkte eines Gebäudes sind die beim Bau und die seiner Wissensmedien (GetMediaPoints, F-156). Für
    /// Militärpunkte nur Gebäude mit Wissensmedien, sonst dehnt sich die KI aus
    std::optional<KnowledgeOption> ChooseKnowledgeBuilding(civ::KnowledgeType type);
    /// Prüft die Eingänge von `count` Gebäuden des Rezepts nach F-129 und trägt fehlende Zulieferer in option ein.
    /// false: Ein Eingang lässt sich nicht decken
    bool AddKnowledgeInputs(const Recipe& recipe, unsigned count, civ::KnowledgeType type, KnowledgeOption& option,
                            unsigned depth);
    /// Arbeitsschritte je Minute im vollen Betrieb (Werkstatt ohne Wartezeiten)
    static double GetFullSteps(const Recipe& recipe);
    /// Waren je Minute, die alle vorhandenen Gebäude und Baustellen im vollen Betrieb herstellen, je Ware (einmal je
    /// Schritt)
    const helpers::EnumArray<double, GoodType>& GetFullProduction();
    /// So viel ist von den Waren je Minute frei: volle Herstellung minus voller Verbrauch aller Abnehmer (fertige,
    /// Baustellen, Aufträge), dazu was frei im Lager liegt, verteilt auf stockMinutes (0: KNOWLEDGE_STOCK_MINUTES).
    /// Negativ: Es reicht schon jetzt nicht
    double GetFreeRate(const std::vector<GoodType>& wares, double stockMinutes = 0);
    /// Baumaterial, das auf Baustellen fehlt: Sie brauchen mehr davon, als im Lager liegt
    const helpers::EnumArray<bool, GoodType>& GetLackingOnSites();
    /// Das Rezept verbraucht Baumaterial, das auf Baustellen fehlt, und macht daraus nicht mehr davon
    bool TakesLackingMaterial(const Recipe& recipe);
    /// Gebäude des Typs, die auf Eingänge warten (WaitsForInput)
    unsigned CountWaitingForInput(const PlanType& type) const;
    /// Gebäudetypen, die das Gebäude und seine Zulieferer sind (bis zu den Rohstoffen)
    void CollectChainBuildings(BuildingType bld, std::vector<BuildingType>& result, unsigned depth) const;
    /// Eine Entscheidung sofort ins Log (Platzieren, Entfernen), mit Spielzeit
    void LogDecision(const std::string& text) const;

    // Creating orders
    void CreateOrders();
    /// The cause of the order still holds (it is removed otherwise)
    bool IsCauseValid(const Order& order);
    /// Tools a building of the type will ask for: the tool to recruit its worker (only jobs recruited with a tool),
    /// the tools of its slots
    void AddToolDemand(std::vector<OpenDemand>& demand, BuildingType bld) const;
    /// The tool to recruit the worker of a building of the type (none if a worker waits in a warehouse or the job is
    /// recruited without tool)
    GoodType GetRecruitTool(BuildingType bld) const;
    /// Jeder Holzfäller (Sammler einer erneuerbaren Quelle) bekommt einen Förster, wenn keiner in
    /// FORESTER_COVER_DISTANCE steht
    void AddRenewalOrders();
    /// A military building for the need: one per need (also while one for it is placed and not finished)
    void AddTerritoryOrder(TerritoryNeed need, unsigned parent, GoodType ware, BuildingType bld, const Source& source);
    /// Ausdehnung: ein Militärgebäude zur Region, aus der die knappsten Waren kommen (höchstens MAX_EXPANSION_SITES
    /// Militärbaustellen gleichzeitig)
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
    /// Militärplatz, wenn SearchMilitaryPlace an den besten Regionen keinen fand: Geprüft werden alle Plätze des
    /// eigenen Landes, auf denen das Spiel ein Militärgebäude erlaubt, zuerst für das kleinste, dann für größere mit
    /// größerem Radius. `regions`: die Regionen in ihrer Rangfolge. `condition`: weitere Bedingung an den Platz
    /// Abstand jedes eigenen Knotens zum Land ohne Besitzer (0: weiter als maxDistance oder nicht eigen). border: die
    /// Knoten mit Abstand 1
    std::vector<uint16_t> GetDistancesToFreeLand(unsigned maxDistance, std::vector<MapPoint>* border = nullptr) const;
    MapPoint SearchAllMilitaryPlaces(Order& order, const std::vector<unsigned>& regions,
                                     const std::function<bool(MapPoint)>& condition, bool& searchedAll);
    /// Der Platz lässt sich nicht an das Straßennetz anschließen (CanConnect hat es vor höchstens UNCONNECTED_GFS
    /// geprüft)
    bool IsKnownUnconnected(MapPoint pt) const;
    /// Ein Gebäude auf dem Platz lässt sich an das Straßennetz anschließen. Wenn nicht, merkt es sich der Planer
    bool CanConnect(MapPoint pt);
    /// Place near the anchor: the nearest place meeting all rules, among those up to PLACE_BAND further the best by the
    /// preferences of the user (more of the source, fewer of the same type nearby, near the partners). Plantage: bis
    /// PLANTATION_PLACE_BAND weiter, wo ihre Pflanze mehr Ernte bringt
    MapPoint FindPlaceNear(const Order& order, const Recipe* recipe, MapPoint anchor, unsigned radius,
                           const std::vector<MapPoint>& partners);
    /// All rules for the place of the building of the order
    bool IsPlaceValid(const Order& order, const Recipe* recipe, MapPoint pt);
    /// Ein Wohnhaus, das einen Platz mit Süßwasserufer in Reichweite seiner Bewohner sucht (Order::withoutShore)
    bool NeedsShore(const Order& order) const;
    /// Enough units of the source of the harvester in its reach at the place: only nodes its worker can walk to (path
    /// of at most 20 like the worker), each node shared with the other harvesters of the source reaching it (buildings,
    /// sites, sites ordered). At least UNITS_PER_HARVESTER, 1 if no other harvester reaches its nodes. In beiden Fällen
    /// mindestens so viele, dass das Vorkommen die Kosten einbringt (GetUnitsToPayOff)
    /// minUnits: So viele müssen es mindestens sein (GetLongSourceUnits)
    bool HasUnitsForHarvester(const Recipe& recipe, MapPoint pt, double minUnits = 0) const;
    /// Sammler nur für Wissen (F-211): so viele Einheiten der Quelle, dass sie ihm KNOWLEDGE_SOURCE_MINUTES reichen. 0:
    /// Die Quelle wächst nach oder das Gebäude braucht keine
    static double GetLongSourceUnits(const Recipe& recipe);
    /// Im Gebiet kann es einen Platz mit so vielen Einheiten geben (obere Grenze, die Platzsuche prüft es genau)
    bool HasLongSource(const Recipe& recipe) const;
    /// Die meisten Einheiten, die ein Umkreis des Sammlers umfassen kann (obere Grenze aus den Einheiten je Region)
    double GetBestUnitsInReach(const Recipe& recipe, const std::map<unsigned, double>& unitsOfRegion) const;
    /// F-122 (Nutzer, 2026-12-22): So viele Einheiten seiner Quelle muss ein neuer Sammler bekommen, damit sie
    /// mindestens so viel wert sind wie seine Fixkosten (GetFixedCost: Baumaterial, Bauarbeit, Bauplatz). Beispiel
    /// DiggingPit: 24 Arbeitsminuten, 1 Loam bringt 1,2: 20 Loam. 0 (1 Einheit reicht) für den ersten Erzeuger einer
    /// Ware, die sonst niemand herstellt, und für Quellen, die nachwachsen (Bäume mit Förster, Gäste wie Harz)
    double GetUnitsToPayOff(const Recipe& recipe) const;
    /// Ein Gebäude stellt die Ware her (IsProducible), oder ein Erzeuger ist im Bau: Baustelle, bestellte Baustelle
    bool IsMadeOrComing(GoodType good) const;
    /// Ein Erzeuger der Ware ist im Bau: Baustelle, bestellte Baustelle oder in diesem Schritt platziert
    bool IsProducerComing(GoodType good) const;
    /// F-256, Regel 1: Manche Waren gibt es nur von bestimmten Bäumen oder Tieren. Beispiel: LindenBast bringt ein
    /// Woodcutter nur, wenn an diesem Platz mindestens MIN_TREES_FOR_WARE Linden in Reichweite stehen
    bool CanMakeAt(const Recipe& recipe, GoodType good, MapPoint pt) const;
    /// F-256, Regel 5: reißt Werkstätten ab, die STARVED_MINUTES nichts hergestellt haben, weil ihre Eingänge fehlen,
    /// und deren Eingänge auch nicht mehr kommen
    void TearDownStarvedWorkshops();
    /// Berechnet porterWays_
    void ComputePorterWays() const;
    /// Die Suche fand keinen Platz in Reichweite der Lagerträger
    void OnOnlyFarPlace();
    void SetFarPlace(MapPoint pt);
    /// Baustellen, zu denen seit OUT_OF_REACH_GFS kein Lagerträger kommt, abreißen. Nicht, wenn ein Lager in ihrer Nähe
    /// gebaut wird
    void RemoveSitesOutOfReach();
    /// Mindestens ein Eingang jeder Gruppe fehlt, und kein Gebäude, keine Baustelle und kein Auftrag wird ihn
    /// herstellen
    bool IsWithoutHope(const Recipe& recipe) const;
    /// Seine Wissenspunkte werden gebraucht: Ohne sie fehlte der Forschung etwas
    bool IsNeededForKnowledge(BuildingType bld) const;
    /// Die Sammler der Quelle und ihre Reichweite: Gebäude, Baustellen und vom Planer bestellte Baustellen
    std::vector<std::pair<MapPoint, unsigned>> GetHarvesters(const Source& source) const;
    /// L2: Kann ein weiterer Sammler des Rezepts im Gebiet etwas von seiner Quelle bekommen? Notwendige Bedingung der
    /// Platzregel (HasUnitsForHarvester): ein Knoten der Quelle, den kein Sammler erreicht, oder geteilte Anteile von
    /// zusammen mindestens UNITS_PER_HARVESTER. Je Quelle einmal je Planungsschritt gezählt
    const FreeSourceInfo& GetFreeSource(const Recipe& recipe) const;
    /// Das Rezept verlangt die Platzregel für seine Quelle (Sammler einer Quelle auf der Karte mit Reichweite)
    static bool UsesFreeSource(const Recipe& recipe);
    /// Das Rezept stellt die Ware her: eins seiner Produkte, dessen Technologie erforscht ist (L9)
    bool ProducesWare(const Recipe& recipe, GoodType good) const;

    /// Die Technologien, die das Gebäude oder Produkt freischalten, bzw. deren erste erforschbare Voraussetzung
    /// (GetResearchWanted)
    void CollectTechsToward(const ResearchTarget& target, std::vector<civ::TechIdx>& result) const;
    /// Buildings and sites making an input of the recipe or using its product, the most central first (nearest to a
    /// warehouse), at most `max`
    std::vector<MapPoint> GetPartners(const Recipe& recipe, unsigned max) const;
    /// Warehouse for more helpers (the warehouses create them)
    void AddHelpersOrder(unsigned parent);
    /// Storage full: a needed warehouse (one at a time)
    void AddStorageOrder();
    /// Bevölkerung: So viele Siedler braucht die KI, mit Reserve
    double GetNeededSettlers() const;
    /// So viele Siedler soll die Nahrung ernähren
    unsigned GetPlannedSettlers() const;
    /// Plant die Waren für ein Bedürfnis der Siedler, jede bis zu den Plätzen, die sie füllt. perMinute: Einheiten je
    /// Minute, perSlot: so viele davon deckt eine Ware mit 1 Platz. Zurück kommt, was geplant ist, für das Protokoll
    std::string PlanNeed(const civ::Need& need, double perMinute, double perSlot);
    /// Betten, die mit den Baustellen noch fehlen
    unsigned GetNumMissingBeds() const;
    void AddHousingOrder();
    /// Add the order. Not more than MAX_ORDERS_PER_TYPE of a building type
    Order* AddOrder(Order order);
    /// Orders of the building type in the list (any state)
    unsigned CountOrders(BuildingType bld) const;

    // Ways and buildings
    /// Producers of the ware usable as a way, the best first: not blocked, fewest new buildings, uses a
    /// surplus, highest measured output per building, lowest construction costs
    std::vector<WayCheck> RankProducers(GoodType good, unsigned depth);
    /// `given`: input that is there anyway (the surplus a consumer is ordered for)
    WayCheck CheckWay(unsigned recipeIdx, GoodType good, unsigned depth, GoodType given = GoodType::Nothing);
    /// The ware of the list which is best to make now (any of them would do). Nothing if none can be made
    GoodType ChooseWare(const std::vector<GoodType>& wares);
    /// True if the input suffices for one more consumer of the recipe: it is in surplus, or its forecast stays at 0
    /// or above with what the new building uses in one balance length (measured value per building), oder das
    /// Gebäude stellt die Ware selbst her (MakesOwnInput)
    bool InputSuffices(GoodType input, const Recipe& consumer) const;
    /// Selbstversorger (makesOwnInput in EconomyGraph.h) mit dem Forschungsstand des Spielers
    bool MakesOwnInput(const Recipe& recipe, GoodType good) const;
    /// Eine Zucht (capture), für die nicht genug Zuchttiere in den Lagern liegen: Ihr Züchter muss sie fangen. Sie
    /// braucht dann genug Wildtiere im Gebiet (CheckWay) und in seiner Reichweite (IsPlaceValid)
    bool NeedsBreedersToStart(const Recipe& recipe) const;
    /// Die Quelle, die das Gebiet für ein weiteres Gebäude des Rezepts haben muss: die des Rezepts, für einen
    /// Selbstversorger nach NeedsPlantsToStart die stehenden Pflanzen seiner Art (Kartenobjekt), für eine Zucht nach
    /// NeedsBreedersToStart die Wildtiere, die sie fängt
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
    /// ist mindestens WAITING_INPUT_SHARE Prozent der Zeit, die an der Soll-Arbeitszeit fehlt. Beispiel: Soll 10 min,
    /// Ist 4 min (40 %), auf Eingänge gewartet 4 min von 6 fehlenden: wartet. Fahne 5 min voll, auf Eingänge 1 min:
    /// wartet nicht auf Eingang. Mit weniger als MIN_MEASURED_MINUTES Soll-Arbeitszeit: die Diagnose des Augenblicks
    /// („Eingang fehlt")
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
    /// not built in yet and which are not the site of an order of the list, until enough comes back. Returns what was
    /// cancelled, for the reason
    std::string CancelSitesFor(const std::vector<std::pair<GoodType, unsigned>>& lacking);
    /// Das Rezept des ganzen Gebäudes (bei mehreren Gruppen ihr Mittel, EconomyGraph::GetBuildingRecipes)
    const Recipe* FindRecipe(const PlanType& type) const;
    /// Indizes der Rezepte (GetRecipes) des Gebäudes oder der einen Gruppe
    std::vector<unsigned> GetRecipesOf(const PlanType& type) const;
    /// Eines der Rezepte des Gebäudes (bei mehreren Gruppen eins je Gruppe) erfüllt die Bedingung
    bool AnyRecipeOf(const PlanType& type, const std::function<bool(const Recipe&)>& predicate) const;
    /// Recipes making the source the renewer renews (harvesters)
    bool IsRenewable(const Source& source) const;
    /// The renewer of the source which the player may build, nullptr if there is none
    const Renewer* FindRenewer(const Source& source) const;
    /// How much of its source a harvester needs in reach at its place: harvesters of a renewable source RENEW_BELOW
    /// (fewer: a renewer comes first), other deposits MIN_DEPOSITS_IN_REACH, ore and fish 1
    unsigned GetMinSourceInReach(const Recipe& recipe) const;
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
    // The list
    Order* Find(unsigned id);
    const Order* Find(unsigned id) const;
    /// Removes the order and the not yet placed orders created for it
    void Remove(unsigned id);
    /// A building of an order created for this one is placed (the chain was started)
    bool HasPlacedChild(unsigned id) const;
    /// Removes the not yet placed orders created for this one (it cannot be built, they would be of no use)
    void RemoveUnplacedChildren(unsigned id);
    /// The order or one above it is blocked until the situation changes (no way, no place, not researched)
    bool IsChainBlocked(unsigned id) const;
    /// Sort key of an order: group (self-solving first), urgency, sequence. An order created for another one is never
    /// below it
    struct SortKey
    {
        unsigned group;
        double urgency;
        unsigned depth, rootSequence, sequence;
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
    /// Zielplanung (2026-12-16): Ein Gebäude wird nur gebaut, wenn jeder Eingang verfügbar ist: Ein Gebäude stellt ihn
    /// her (herstellbar), ein Erzeuger liefert ihn bald (WillBeMadeSoon), oder das Lager reicht für ein weiteres
    /// Gebäude (InputSlotSuffices); ein Eingang, den es selbst herstellt (Saatgut der Plantagen), zählt nicht. Wartet
    /// schon ein Gebäude dieses Typs auf einen Eingang (gemessen, WaitsForInput), kommt kein weiteres, solange der
    /// Eingang kein Überschuss ist. Leer: alle verfügbar, sonst der Grund
    std::string CheckInputs(const Order& order) const;
    /// Ziel „Überschuss verwerten“: Gebäude mit einem Eingang „nur Überschuss“ (Recipe::surplusInputs, z. B. der
    /// Composter) für Waren, die sich im Lager stauen
    void PlanDisposal();
    /// Forschung für mehr Waren je Gang, wenn viele Lagerträger arbeiten (PlanGoals)
    void PlanTransport();
    /// Goldmünzen für die Militärgebäude, die welche annehmen und in denen Soldaten noch im Rang steigen können
    /// (PlanGoals)
    void PlanPromotion();
    /// Was die Siedler brauchen (T18 „Wohnhäuser“)
    void PlanSupply();
    /// Kosten eines Transportmittels samt Futter je Knoten und 1 Volumen, das man damit mehr trägt (Arbeitsminuten)
    double GetGearCostPerNode(const civ::TransportGear& gear) const;
    /// Hat die KI alles, was dieses Transportmittel verbraucht, oder darf sie bauen, was es herstellt?
    bool CanGetFuelFor(const civ::TransportGear& gear) const;
    /// Rodende Holzfäller werden dauerhaft, wenn die Zielwirtschaft mehr dauerhafte braucht, ihr Wald fast gefällt
    /// ist, kein anderer rodender in ihrem Umkreis steht und ein Förster in ihre Reichweite passt
    /// (PromoteClearingWoodcutters ist Teil von AddRenewalOrders)
    void PromoteClearingWoodcutters();
    /// Auftrag „Roden“: ein rodender Holzfäller, solange es Wald gibt, den noch keiner erreicht. Keine Höchstzahl:
    /// Sobald einer platziert ist, kommt der nächste
    void AddClearingOrder();
    /// Der Platz für einen rodenden Holzfäller. Findet die KI keinen Platz für ein Militärgebäude: der, von dem aus er
    /// die meisten Militärplätze an der Grenze freimacht. Sonst der mit den meisten Bäumen, die noch keiner erreicht
    MapPoint SearchClearingPlace(bool& searchedAll);
    /// Knoten des eigenen Landes, auf denen nur Bäume ein kleines Militärgebäude verhindern, das neues Land brächte
    std::vector<MapPoint> GetMilitaryPlacesUnderTrees() const;
    /// Rodende Holzfäller und Förster stehen mindestens so weit auseinander, dass sich ihre Umkreise nicht
    /// überschneiden (Nutzer 2026-11-18 und 2026-12-25): Der eine fällte sonst, was der andere pflanzt
    static unsigned GetClearingForesterDistance();
    /// Alle rodenden Holzfäller: fertig, Baustellen und bestellte
    std::vector<MapPoint> GetClearingPositions() const;
    /// Alle Förster in der Arbeitsweise des Originals: fertig, Baustellen und bestellte
    std::vector<MapPoint> GetForesterPositions() const;
    /// Eine der Positionen ist höchstens so weit weg
    bool IsNearAny(const std::vector<MapPoint>& positions, MapPoint pt, unsigned distance) const;
    /// Ein Förster kann arbeiten: Setzlinge liegen im Lager, oder ein Holzfäller hat Bäume in Reichweite (jeder
    /// gefällte Baum bringt einen Setzling). Sonst warten beide aufeinander, und keiner arbeitet je (F-206)
    bool HasSaplings() const;
    /// Bäume je Minute, die ein Förster nach den Spieldaten pflanzt (mit dem Wirkungsgrad der Sammler)
    static double GetPlantRate(BuildingType renewer);
    /// Der Holzfäller ist dauerhaft (nicht rodend): fertig oder Baustelle des Spielers, ohne Markierung „rodend“
    bool IsPermanentWoodcutter(MapPoint pt) const;
    /// Work on the unmet rule (e.g. keep the material that is there for the order)
    void SolveRule(unsigned id, const RetryCondition& retry);
    /// Order lacking material: the material that is there is kept for it (orders below and other buildings must not
    /// take it)
    void KeepMaterial(const Order& order);
    MapPoint SearchPlace(Order& order, unsigned& searchBudget, bool& searchedAll);

    // Rules
    /// The construction material for the building is there (after what the orders above in the list took)
    bool HasMaterial(BuildingType bld) const;
    /// Helpers in the warehouses not yet promised to building sites or asked for as workers
    int GetFreeHelpers() const;
    /// Builders in the warehouses and helpers who can become builders now
    unsigned GetAvailableBuilders() const;
    /// A building of the type needs a helper for its worker: no worker of its job is free in a warehouse
    bool NeedsHelper(BuildingType bld) const;
    /// Werkzeuge in den Lagern, mit denen ein Siedler Bauarbeiter werden kann (Content::GetJobTools)
    unsigned GetBuilderToolStock() const;
    /// The forecast of the tools the building needs to work and of the helpers allows it. Tools it needs: the tool to
    /// recruit its worker; tool reform: a tool of any of its slots if it does not work without tools (base speed 0),
    /// none otherwise. withList: only the planned entries of the building sites and of the orders above it in the list
    /// count (rules of the list); otherwise all planned ones. lacking: die fehlenden Werkzeuge, je Eintrag die Waren,
    /// von denen eine reicht
    std::string CheckToolsAndHelpers(const Order* order, BuildingType bld, bool withList,
                                     std::vector<std::vector<GoodType>>* lacking = nullptr) const;
    /// Ein Gebäude für Nahrung, Wasser oder Wärme darf auch ohne freien Siedler beginnen (T100, F-286). Dann wartet es
    /// sichtbar, und der nächste freie Siedler geht dorthin, weil diese Waren fehlen und teuer sind. Vorher wurde er
    /// Lagerträger, denn die KI plant nur 1-mal je Minute, ein Lager stellt alle 10 Sekunden jemanden ein
    bool MayWaitForPeople(const Order& order) const;
    /// Ein Bauarbeiter ist frei, oder der Auftrag darf auf einen warten
    bool HasBuilderFor(const Order& order) const;
    /// The helper part of CheckToolsAndHelpers (counted: the order is planned)
    std::string CheckHelpers(const Order* order, BuildingType bld, bool withList, bool counted) const;
    /// An order processed without being placed keeps its tools and helper for itself (orders below must not take them)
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
    /// Wann SearchClearingPlace zuletzt keinen Wald zum Roden fand (CLEARING_RETRY_GFS)
    std::optional<unsigned> noClearingPlaceGF_;
    /// Clearing woodcutters made woodcutters for good whose command is not executed yet
    std::vector<MapPoint> unclearingPending_;
    /// Gebäudetypen mit plant = { object = ... } (Werkstätten und eingebaute Gebäude), einmal bestimmt (IsFieldPlace)
    std::vector<BuildingType> planterTypes_;
    /// Neue Holzfäller, die rodend werden (der Befehl ist noch unterwegs)
    std::vector<MapPoint> clearingPending_;
    /// Wann PromoteClearingWoodcutters zuletzt geprüft hat
    unsigned lastPromotionCheckGF_ = 0;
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
    /// Tools (per group) and helpers kept by orders processed in this step without being placed
    std::vector<unsigned> toolsClaimed_;
    unsigned helpersClaimed_ = 0;
    /// GetChain per ware in this step
    std::map<GoodType, std::vector<BuildingType>> chainCache_;
    /// Construction material in the warehouses not needed by building sites at the start of the step (for the reasons)
    AIJH::ConstructionMaterial stepFreeMaterial_{};
    /// Building sites cancelled for self-solving orders this step (one cancel round per step)
    bool cancelledThisStep_ = false;
    /// Herstellbar je Ware in diesem Schritt (UpdateProducible)
    helpers::EnumArray<bool, GoodType> producible_{};
    /// Waren, die in diesem Schritt für Aufträge ohne das Material früh platziert wurden (MayPlaceBeforeMaterial)
    std::vector<GoodType> earlyPlaced_;

    /// Construction material in the current step: free in the warehouses, minus what the orders processed so far took
    /// (placed or kept for orders waiting for material)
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
    /// Prüfungen von Wegen in diesem Schritt (CheckWay ohne gemerktes Ergebnis) und die meisten in einem Schritt
    unsigned wayChecks_ = 0, maxWayChecks_ = 0;

    /// Building sites placed by the planner: when and why (for the report when one is torn down)
    struct Placement
    {
        unsigned gf;
        BuildingType building;
        OrderCause cause;
        /// Of its source in reach when it was placed, -1 if not counted (no source on the map, animals ...)
        int sourceInReach;
    };
    std::map<MapPoint, Placement, MapPointLess> placements_;
    /// The last buildings torn down because nothing was left in their reach (for the report)
    std::vector<std::string> tornDown_;
    /// Werkstätten, die gerade wegen fehlender Eingänge nichts herstellen: seit welchem GF (TearDownStarvedWorkshops)
    std::map<MapPoint, unsigned, MapPointLess> starvedSince_;
    /// Gesperrte Plätze: Mitte und GF, bis zu dem die Sperre gilt (OnSiteNotConnected)
    std::vector<std::pair<MapPoint, unsigned>> noRoadPlaces_;
    /// Je Knoten der Karte der Weg zum nächsten Lager (IsTooFarForPorters), leer: in diesem Schritt noch nicht
    /// berechnet
    mutable std::vector<uint16_t> porterWays_;
    /// Der letzte Platz, den eine Suche nur wegen der Reichweite der Lagerträger nicht nahm
    mutable MapPoint rejectedFar_ = MapPoint::Invalid();
    /// Eine Suche fand nur diesen Platz außerhalb der Reichweite, und bis zu welchem GF das gilt (HasFarPlace)
    MapPoint farPlace_ = MapPoint::Invalid();
    unsigned farPlaceUntilGF_ = 0;
    /// Fertige Lager, als die Suche ihn fand
    unsigned farPlaceWarehouses_ = 0;
    /// Baustellen mit Straße, zu denen kein Lagerträger kommt: seit welchem GF (RemoveSitesOutOfReach)
    std::map<MapPoint, unsigned, MapPointLess> outOfReachSince_;
    /// Plätze ohne Anschluss an das Straßennetz (CanConnect) und der GF, ab dem sie wieder geprüft werden
    std::map<MapPoint, unsigned, MapPointLess> unconnectedPlaces_;
    /// Plätze, von denen ein rodender Holzfäller zu wenige Bäume zu Fuß erreicht (Wasser dazwischen), und der GF, ab
    /// dem sie wieder geprüft werden
    std::map<MapPoint, unsigned, MapPointLess> noTreesOnFoot_;
    /// Im ganzen Land war kein Platz für ein Militärgebäude (SearchAllMilitaryPlaces). Solange das gilt (höchstens
    /// MILITARY_RETRY_GFS), suchen auch die anderen Militäraufträge nicht: Die Suche kostet Rechenzeit
    std::optional<RetryCondition> noMilitaryPlace_;
    /// L2: je Quelle (Art, Index) und Sammler, was ein weiterer davon bekäme (je Planungsschritt neu)
    mutable std::map<std::tuple<SourceKind, unsigned, BuildingType>, FreeSourceInfo> freeSourceCache_;
    /// Ergebnis von HasLongSource je Typ (gilt für einen Planungsschritt)
    mutable std::map<PlanType, bool> longSourceCache_;
    /// GetUnitsToPayOff je Sammler in diesem Schritt
    mutable std::map<PlanType, double> payOffCache_;
    /// Gebäude (und Produkte) der Zielwirtschaft, die nur nicht erforscht sind, mit der Dringlichkeit (Ziel ×
    /// GOAL_URGENCY_STEP + fehlende Wissenspunkte; niedriger ist dringender)
    std::map<ResearchTarget, double> researchNeeds_;

    /// The calculation of the game (also for the distribution of all wares)
    std::unique_ptr<civ::EconomyForecast> forecast_;
    mutable std::map<MapPoint, std::pair<Diagnosis, std::vector<GoodType>>, MapPointLess> diagnosisCache_;
    mutable std::map<std::tuple<MapCoord, MapCoord, BuildingType>, SourceInfo> sourceCache_;
    /// The ware is construction material of any building
    helpers::EnumArray<bool, GoodType> isMaterial_{};
    /// An order waits for the building site of an order placed for it: plan again soon
    bool followUp_ = false;
    unsigned lastReportMinute_ = std::numeric_limits<unsigned>::max();

    double lastStepUs_ = 0, maxStepUs_ = 0;
    unsigned numSteps_ = 0;
    /// Fußweg zum nächsten Ufer (civ::getShoreDistances) und wann das berechnet wurde
    std::vector<uint8_t> shoreDistances_;
    unsigned shoreGF_ = 0;

    /// Zielplanung: die Zielwirtschaft, die Ziele (für den Bericht), was keinen Erzeuger hat (Ware: warum) und die
    /// Waren, deren Bedarf gerade weitergegeben wird (Kreise)
    std::vector<PlanLine> plan_;
    std::vector<std::string> goalNotes_;
    std::map<GoodType, std::string> planBlocked_;
    std::vector<GoodType> planning_;
    /// Waren je Minute, die geplante Abnehmer zurückgeben (Recipe::returned, z. B. die Eimer des Wassers) und die noch
    /// keinen Bedarf gedeckt haben
    std::map<GoodType, double> returning_;
    /// Fehlende Wissenspunkte der gewünschten Forschung je Art (Zehntel), für das Wissensziel und die Ausdehnung
    civ::KnowledgePoints missingKnowledge_{};
    /// Entscheidungen seit dem letzten Bericht (Platzieren, Entfernen)
    std::vector<std::string> decisions_;
    /// Baustellen und Aufträge brauchen mehr Baumaterial einer Gruppe, als im Lager liegt (GetMaterialGoal)
    bool materialLacking_ = false;
    /// Fehlende Wissenspunkte des letzten Schritts (Ersparnis bei der Wahl eines Erzeugers: Seine Punkte müssen nicht
    /// von einem anderen Gebäude kommen)
    civ::KnowledgePoints lastMissingKnowledge_{};
    /// Je Planungsschritt: vorhandene Gebäude, Fixkosten, Kosten der Zulieferketten, Werkzeuge als Möglichkeit und die
    /// Gebäudetypen, deren Werkzeuge schon verplant sind
    std::map<PlanType, unsigned> haveCache_;
    /// Mehrere Quellen: für welche Gruppe jedes Gebäude gebaut wurde und für welche es gerade zählt (GetGroupAt)
    struct GroupAt
    {
        unsigned gf = 0;
        BuildingType building = BuildingType::Headquarters;
        int group = -1;
    };
    std::map<MapPoint, PlanType, MapPointLess> placedGroups_;
    mutable std::map<MapPoint, GroupAt, MapPointLess> groupAt_;
    std::unique_ptr<helpers::EnumArray<double, GoodType>> fullProduction_;
    std::unique_ptr<helpers::EnumArray<bool, GoodType>> lackingOnSites_;
    mutable std::map<PlanType, double> fixedCostCache_;
    mutable std::map<BuildingType, double> outputMinutesCache_;
    mutable std::map<PlanType, double> growthCache_;
    mutable std::map<civ::KnowledgeType, double> knowledgePriceCache_;
    /// Zahl der Kreise beim Rechnen der Zulieferketten (Ergebnisse mit einem Kreis werden nicht gemerkt)
    unsigned supplyLoops_ = 0;
    std::map<std::vector<GoodType>, SupplyCost> supplyCache_;
    std::vector<std::vector<GoodType>> supplying_;
    std::map<BuildingType, ToolOption> toolOptions_;
    std::vector<BuildingType> toolsPlanned_;
    /// Eigene Rechnung der Warenwerte, solange die Gesamtverteilung noch keine hat (erste GFs)
    mutable std::unique_ptr<civ::WareValues> ownWorths_;
    /// Das Soldatenziel gilt (SOLDIER_LEAD_MINUTES oder Baumaterial übrig)
    bool soldierGoalActive_ = false;
    /// GetSpareMilitaryBuildings dieses Schritts
    double spareMilitaryBuildings_ = 0;
    double ComputeSpareMilitaryBuildings() const;
    /// Quellen, die die Zielwirtschaft braucht und die nur außerhalb des Gebiets liegen (die Ausdehnung zieht dorthin)
    std::vector<std::pair<Source, GoodType>> outsideSources_;
    /// Rücklage an Baumaterial, das kein fertiges Gebäude herstellt: so viel davon im Lager bekommen nur Aufträge der
    /// Kette, die es herstellt (z. B. bekommt das letzte Rope der Brunnen für die Schafe, keine Mine)
    std::map<GoodType, unsigned> materialReserve_;
    /// Sammler, für die kein Platz für einen Erneuerer gefunden wurde, und wann (AddRenewalOrders versucht es nach
    /// RENEWER_RETRY_GFS wieder, ohne Militärgebäude dafür)
    std::map<MapPoint, unsigned, MapPointLess> noRenewerPlace_;
};

} // namespace civai

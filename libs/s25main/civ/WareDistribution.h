// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/EconomyForecast.h"
#include "civ/Knowledge.h"
#include "civ/WareValues.h"
#include "helpers/EnumArray.h"
#include "helpers/containerUtils.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
class GameWorld;
class GameWorldBase;
class SerializedGameData;
class nobUsual;

namespace civ {

class InputDistribution;
struct DistributionData;

/// Distribution of all wares (Gesamtverteilung, DESIGN.md): Je Ware, wie viel mehr davon gebraucht wird, als da ist:
/// die Knappheit der Warenwerte, Bedarf ÷ Angebot der nächsten 10 Minuten (F-204, Nutzer 2026-12-24). 1 heißt
/// ausgeglichen, 4 viermal so viel Bedarf wie Angebot, 0,1 niemand braucht sie. Sie steuert jedes Gebäude, das die Ware
/// herstellt: Ein Gebäude mit mehreren Produkten wählt danach, ein Gebäude hält an, wenn keins seiner Produkte
/// gebraucht wird.
/// Every player computes it every DISTRIBUTION_INTERVAL GFs, staggered: player p at GF % interval == p * interval / n
constexpr unsigned DISTRIBUTION_INTERVAL = 200;
/// Stufen des Reglers im Fenster, in Tausendsteln: Jede ist rund 1,26-mal so hoch wie die davor, in der Mitte steht 1.
/// Damit liegt „doppelt so viel“ genauso weit rechts von der Mitte wie „halb so viel“ links davon
constexpr std::array<uint16_t, 21> SCARCITY_STEPS = {100,  125,  160,  200,  250,  315,  400,  500,  630,  800,  1000,
                                                     1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000};
/// Die Stufe, die dieser Knappheit am nächsten liegt
unsigned getScarcityStep(unsigned scarcity);
/// Most wares a player can order of one ware
constexpr unsigned MAX_WARE_ORDERS = 999;

/// State of a ware in the distribution
enum class WareDistState : uint8_t
{
    /// No finished building of the player makes it
    NoBuilding,
    /// Ein Gebäude des Spielers stellt sie her, aber keins kann es an seinem Platz (F-203): Das Vorkommen, der Baum
    /// oder das Tier fehlt im Umkreis, oder es gibt kein Saatgut. Beispiel: TinOre mit einem OreCollector am Kupfer
    NotPossible,
    /// Gebraucht: Sie hat einen Wert, und Gebäude stellen sie her
    Valued,
    /// Surplus (automatic stop): its buildings stop making it
    Surplus,
    /// Stopped by the player (manual stop)
    Paused,
    /// Ein Wissensmedium, dessen Punkte der laufenden Forschung nicht fehlen, und seine Eingänge fehlen anderen
    /// (F-210): Es wird erst wieder hergestellt, wenn sie reichen oder die Forschung es braucht
    SavesInputs,
    /// Jedes Gebäude, das sie herstellt, macht damit Verlust (isMakingLoss in Recipes.h) und hat angehalten
    MakesLoss,
    /// Ein Werkzeug oder Transportmittel, das gerade niemand braucht: An keinem Platz lohnt es sich am meisten, oder
    /// dafür liegen genug im Lager (findNeededEquipment in WareValues.h)
    NotNeeded
};
constexpr auto maxEnumValue(WareDistState)
{
    return WareDistState::NotNeeded;
}

/// What the player sets for a ware
struct WareSetting
{
    /// Knappheit von selbst (true) oder vom Spieler festgelegt (manualScarcity, in Tausendsteln, MIN_SCARCITY bis
    /// MAX_SCARCITY)
    bool autoValue = true;
    uint16_t manualScarcity = SCARCITY_UNIT;
    /// Stop by surplus (true) or by the player (paused)
    bool autoPause = true;
    bool paused = false;

    bool operator==(const WareSetting& rhs) const
    {
        return autoValue == rhs.autoValue && manualScarcity == rhs.manualScarcity && autoPause == rhs.autoPause
               && paused == rhs.paused;
    }
};

/// Demand only the AI knows, its "geplant" (DESIGN.md, Gesamtverteilung): construction costs and tools of the orders of
/// its list not placed yet, in the order of the list. The AI sends it (gc::SetPlannedDemand), it counts as planned in
/// the forecast. Everything else of "geplant" the game computes itself (tools of the building sites, tools in stock)
struct PlannedDemand
{
    /// Any of the wares (sorted)
    std::vector<GoodType> wares;
    uint16_t amount = 0;

    bool operator==(const PlannedDemand& rhs) const { return wares == rhs.wares && amount == rhs.amount; }
};

/// Distribution of all wares of one player (part of the game state)
class WareDistribution
{
public:
    WareDistribution();
    ~WareDistribution();
    WareDistribution(const WareDistribution& other);
    WareDistribution& operator=(const WareDistribution& other);
    WareDistribution(WareDistribution&&) noexcept;
    WareDistribution& operator=(WareDistribution&&) noexcept;
    const WareSetting& GetSetting(GoodType good) const { return settings_[good]; }
    void SetSetting(GoodType good, const WareSetting& setting);
    /// Wares ordered by the player (made first, also when the ware is not wanted)
    unsigned GetOrders(GoodType good) const { return orders_[good]; }
    void ChangeOrders(GoodType good, int change);
    /// One ordered ware was started. Returns true if no order is left at all
    bool OrderProcessed(GoodType good, unsigned gf);
    /// Soldaten, die der Spieler bestellt hat (T100, F-287, Nutzer 2026-12-31). Sie werden rekrutiert, sobald ein
    /// Siedler und ein Soldatenplatz frei sind, auch wenn der Regler der Rekrutierung niedriger steht. Sonst bleibt die
    /// Bestellung offen
    unsigned GetSoldierOrders() const { return soldierOrders_; }
    void ChangeSoldierOrders(int change);
    /// So viele Soldaten wurden rekrutiert. True: Damit ist die Bestellung erledigt
    bool SoldiersRecruited(unsigned num);
    /// Bestellt mit, was den bestellten Soldaten noch fehlt, und nimmt zurück, was sie nicht mehr brauchen. Beispiel: 5
    /// Soldaten, 2 Schwerter, 5 Schilde und kein Beer im Lager: 3 Schwerter und 5 Beer. Kommt mehr als eine Ware in
    /// Frage (BronzeSword oder IronSword), die billigste, die ein Gebäude des Spielers herstellen kann. Zurück kommen
    /// die Waren, von denen jetzt mehr bestellt sind
    std::vector<GoodType> OrderForSoldiers(const GamePlayer& player, unsigned gf);
    /// Von GetOrders die, die für bestellte Soldaten sind
    unsigned GetOrdersForSoldiers(GoodType good) const { return ordersForSoldiers_[good]; }
    /// Planned demand of the AI (empty for a human player)
    const std::vector<PlannedDemand>& GetPlanned() const { return planned_; }
    void SetPlanned(std::vector<PlannedDemand> planned) { planned_ = std::move(planned); }

    /// Bedarf ÷ Angebot in Tausendsteln: vom Spieler festgelegt oder die Knappheit der Warenwerte
    unsigned GetScarcity(GoodType good) const
    {
        return settings_[good].autoValue ? worths_.GetScarcity(good) : settings_[good].manualScarcity;
    }
    /// Warenzahl in Hundertsteln: im Lager und unterwegs, ohne das, was schon jemand angefragt hat (auch negativ)
    Amount GetNumber(GoodType good) const { return numbers_[good]; }
    /// Dasselbe für alle Waren einer Gruppe zusammen (Nummer in DistributionData::groups). Was einem Abnehmer der
    /// Gruppe fehlt, zählt einmal. Beispiel: Eine Weberei wartet auf 14 Fibers, keine der 5 Fasern ist da: GetNumber
    /// ist für jede -14, denn jede würde helfen, für die Gruppe auch -14 und nicht 5 × -14 = -70 (Nutzer 2026-12-27)
    Amount GetGroupNumber(unsigned group) const { return group < groupNumbers_.size() ? groupNumbers_[group] : 0; }
    /// So oft wurde seit dem Laden gerechnet. Ändert sich die Zahl, hat ein Fenster neue Werte zu zeigen
    unsigned GetNumUpdates() const { return numUpdates_; }
    /// Bedarf ÷ Angebot der Gruppe in Tausendsteln, gemittelt wie bei den Waren. Nie höher als bei der Ware der Gruppe,
    /// die am meisten fehlt
    unsigned GetGroupScarcity(const DistributionData& data, unsigned group) const;
    WareDistState GetState(GoodType good) const { return states_[good]; }
    /// Not wanted: surplus (automatic stop) or stopped by the player. Its buildings stop making it. Wissensmedien sind
    /// Überschuss, wenn die freien Wissenspunkte für alle noch offenen Technologien reichen (F-152)
    bool IsUnwanted(GoodType good) const { return unwanted_[good]; }

    /// Zehntelpunkte je Wissensart, die für alle Technologien fehlen, die der Spieler noch erforschen kann. Höchstens
    /// 0: Es sind genug da
    const KnowledgePoints& GetOpenKnowledge() const { return openKnowledge_; }

    /// Warenwerte: Was eine Einheit jeder Ware gerade wert ist, dazu Bauplatz, Arbeiter und Soldat (DESIGN.md
    /// „Warenwerte“). Sie werden mit jeder Rechnung neu bestimmt
    const WareValues& GetWorths() const { return worths_; }
    /// Mittlere Wege der Gebäudetypen zum nächsten Lager, vor jeder Rechnung
    void SetDistances(const WarehouseDistances& distances) { worths_.SetDistances(distances); }
    /// Neue Zählung der Bauplätze (countPlaces): im eigenen Land und im Land ohne Besitzer
    void SetPlaces(const GamePlayer& player, const PlaceNodes& own, const PlaceNodes& unowned)
    {
        worths_.SetPlaces(player, own, unowned);
    }

    /// Inputverteilung: welches Gebäude und welche Baustelle wie viel von jeder Ware bekommt
    const InputDistribution& GetInputs() const { return *inputs_; }
    InputDistribution& GetInputs() { return *inputs_; }

    /// Compute the values of the player (rule of the game). planInputs: danach auch die Inputverteilung neu rechnen
    void Update(const GameWorldBase& world, unsigned playerId, unsigned gf, bool planInputs = false);

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    void UpdateValues(const GameWorldBase& world, unsigned playerId, const EconomyForecast& forecast);
    /// Wissensmedien, die gerade niemand braucht und deren Eingänge anderen fehlen (F-210)
    helpers::EnumArray<bool, GoodType> GetMediaWaitingForInputs(const GameWorldBase& world, unsigned playerId) const;

    helpers::EnumArray<WareSetting, GoodType> settings_;
    helpers::EnumArray<uint16_t, GoodType> orders_{};
    uint16_t soldierOrders_ = 0;
    helpers::EnumArray<uint16_t, GoodType> ordersForSoldiers_{};
    /// Bestellte Waren, die ein Gebäude gerade herstellt: Ware und GF des Beginns. Nach IN_WORK_GFS liegen sie im Lager
    /// oder sind unterwegs. Nur solange Soldaten bestellt sind
    std::vector<std::pair<GoodType, unsigned>> inWork_;
    helpers::EnumArray<Amount, GoodType> numbers_{};
    /// Je Gruppe (DistributionData::groups)
    std::vector<Amount> groupNumbers_;
    /// Nur für die Anzeige, nicht im Spielstand
    unsigned numUpdates_ = 0;
    helpers::EnumArray<WareDistState, GoodType> states_{};
    helpers::EnumArray<bool, GoodType> unwanted_{};
    std::vector<PlannedDemand> planned_;
    KnowledgePoints openKnowledge_{};
    WareValues worths_;
    std::unique_ptr<InputDistribution> inputs_;
};

/// Was die Gesamtverteilung der Prognose eines Spielers dazugibt: den geplanten Bedarf der KI, dass angehaltene Gebäude
/// nicht zählen, und wie Baustellen zählen (countsSitesFully)
EconomyForecast::Extra getForecastExtra(const GamePlayer& player);
/// Is the distribution of all wares active (civilization mode)?
bool isDistributionActive(const GameWorldBase& world);

/// Alle Waren, die ein Gebäudetyp herstellt (die Produkte aller seiner Gruppen), je Ware die Technologie, nach der er
/// sie erst herstellt (-1: von Anfang an), aus dem Produktionsgraphen der Spieldaten
struct BuildingProducts
{
    std::vector<GoodType> products;
    std::vector<int> techs;
    /// Je Gruppe des Gebäudes die Produkte, die nur zurückkommen (civai::Recipe::returned, z. B. der WoodenBucket des
    /// Wassers in der Kitchen)
    std::vector<std::vector<GoodType>> returned;
    /// Die Ware kommt in der Gruppe nur zurück
    bool IsReturned(unsigned group, GoodType good) const;
    /// Die Ware kommt in jeder Gruppe, die sie bringt, nur zurück. Sie hält das Gebäude nicht am Laufen (F-131, Nutzer
    /// 2026-12-22)
    bool IsOnlyReturned(GoodType good) const { return helpers::contains(onlyReturned, good); }
    std::vector<GoodType> onlyReturned;
    /// Nebenprodukt (byproduct = true) in jeder Gruppe, die es bringt, z. B. Manure der CowFarm (F-195, Nutzer
    /// 2027-01-01). Es hält das Gebäude nicht am Laufen, außer der Spieler hat es bestellt
    bool IsOnlySideProduct(GoodType good) const { return helpers::contains(onlySideProducts, good); }
    std::vector<GoodType> onlySideProducts;
    /// Eigenes Saatgut je Gruppe: Waren, die sie verbraucht und selbst wieder liefert, z. B. LinSeed beim Lin. Sie
    /// halten das Gebäude nicht am Laufen (F-203, Nutzer 2026-12-24): Sie dienen nur dazu, dieselbe Pflanze wieder zu
    /// bekommen. Beispiel: 400 Lin und 3 LinSeed im Lager: Es wird kein Lin mehr angebaut
    std::vector<std::vector<GoodType>> ownSeeds;
    const std::vector<GoodType>& GetOwnSeeds(unsigned group) const;
    bool IsOwnSeed(unsigned group, GoodType good) const { return helpers::contains(GetOwnSeeds(group), good); }
    /// Jede Gruppe, die die Ware bringt, braucht sie selbst als Saatgut
    bool IsOnlyOwnSeed(GoodType good) const { return helpers::contains(onlyOwnSeeds, good); }
    std::vector<GoodType> onlyOwnSeeds;
    /// Hat der Spieler die Technologie des Produkts mit diesem Index (oder braucht es keine)?
    bool IsUnlocked(const GamePlayer& player, unsigned idx) const;
};
const BuildingProducts& getBuildingProducts(const GameWorldBase& world, BuildingType bld);

/// Production graph of the game data and the products of the building types (GameWorldBase::GetDistributionData)
struct DistributionData
{
    explicit DistributionData(const GameWorldBase& world);
    civai::EconomyGraph graph;
    helpers::EnumArray<BuildingProducts, BuildingType> products;
    /// Alle Abnehmer der Spieldaten: je Eingang eines Gebäudes, Eintrag der Baukosten, der Rekrutierung und der
    /// Technologiekosten die Waren, von denen er jede nimmt (sortiert, ohne doppelte). Beispiel: Der Baukosten-Eintrag
    /// BasicBuildingMaterial nimmt jedes Holz, Bretter, Stein und Adobe
    std::vector<std::vector<GoodType>> consumers;
    /// Je Ware die Abnehmer, die sie nehmen (Nummern in consumers)
    helpers::EnumArray<std::vector<unsigned>, GoodType> consumersOf;
    /// Waren, die ein Abnehmer oder ein Werkzeugplatz gleich gern nimmt, z. B. „Fibers“ (F-247, Nutzer 2026-12-27).
    /// Eine Ware kann zu mehreren gehören: Reed zu Fibers und zu BasicRoofMaterial
    struct WareGroup
    {
        /// Der Tag, der diese Waren am genauesten trifft (findGroupTag). Leer: Sie haben keinen gemeinsamen
        std::string tag;
        /// Sortiert
        std::vector<GoodType> wares;
    };
    std::vector<WareGroup> groups;
    /// Die Gruppe (Nummer in groups), nach der jemand fragt, der genau diese Waren nimmt (sortiert). Nimmt er nur einen
    /// Teil der Waren mit diesem Tag, fragt er trotzdem nach der Gruppe. Beispiel: Fibers ohne Reed, weil ein früherer
    /// Eingang des Gebäudes Reed nimmt. Nichts: eine einzelne Ware oder keine Gruppe
    std::optional<unsigned> FindGroup(const std::vector<GoodType>& wares) const;
    /// Je Gebäudetyp die Transportmittel, die ihm nützen, das liebste zuerst (getUsefulGear)
    helpers::EnumArray<std::vector<GoodType>, BuildingType> usefulGear;
    /// Je Baumart die Sammler, die einen Gast von ihr holen (Regeln mit host in world/mapgen.lua): Gebäude und Nummer
    /// der Gruppe. Beispiel: CrabAppleTree: FruitPicker mit der Gruppe der Äpfel
    std::vector<std::vector<std::pair<BuildingType, unsigned>>> collectorsOfTree;

    /// Der Arbeiter geht für jeden Arbeitsschritt hinaus (Holzfäller, Sammler, Felder). Minen, Brunnen und Werkstätten
    /// nicht
    helpers::EnumArray<bool, BuildingType> worksOutside{};
    /// Je Ware: Jemand nimmt sie, der kein Eingang eines Gebäudes ist (Baustellen, Rekrutierung, Treibstoff, Haushalte,
    /// Technologien)
    helpers::EnumArray<bool, GoodType> isUsedOutsideInputs{};
    /// Je Ware, die nur zurückkommt (Recipe::returned oder returns in population.lua), die Gebäude, die sie verbrauchen
    /// und deren Erzeugnis zurückkommt, mit allem, was ihr Eingang statt ihrer nimmt. Beispiel WoodenBucket: der Well
    /// mit WoodenBucket und Calabash (getReturnedWare)
    helpers::EnumArray<std::vector<std::pair<BuildingType, GoodType>>, GoodType> returnedKinds;
    /// Die Baukosten-Einträge unter den Abnehmern (Nummern in consumers)
    std::vector<unsigned> costEntries;
    /// Je Gebäudetyp und Eingang: Die Inputverteilung verteilt seine Waren (isManagedInput)
    helpers::EnumArray<std::vector<bool>, BuildingType> managedInputs;
    /// Je Ware die Eingänge, die sie nehmen (Gebäudetyp und Nummer des Eingangs): verteilte und solche, für die Gebäude
    /// selbst bestellen
    using Takers = std::vector<std::pair<BuildingType, unsigned>>;
    helpers::EnumArray<Takers, GoodType> managedTakers, unmanagedTakers;
    /// Die Kartenobjekte, die Plantagen pflanzen, und welche davon in einem Feld der Karte wachsen (Bit = Nummer in
    /// plants). Klima und Gelände ändern sich nicht. Große Karten: je 4 × 4 Knoten ein Feld, geprüft an seinem ersten
    std::vector<unsigned> plants;
    uint64_t GetPlantsAt(MapPoint pt) const
    {
        return pt.x % plantStride_ == 0 && pt.y % plantStride_ == 0 ?
                 plantsAt_[pt.y / plantStride_ * plantFieldsX_ + pt.x / plantStride_] :
                 uint64_t(0);
    }

private:
    void FindGroups(const GameWorldBase& world);
    /// Je Menge von Waren ihre Gruppe, damit nicht jedes Mal alle Tags verglichen werden
    mutable std::map<std::vector<GoodType>, std::optional<unsigned>> groupOf_;
    void FindCollectorsOfTrees(const GameWorldBase& world);
    void FindOwnSeeds();
    void FindReturnedKinds(const GameWorldBase& world);
    void FindOtherUses(const GameWorldBase& world);
    void FindManagedInputs(const GameWorldBase& world);
    void FindPlants(const GameWorldBase& world);
    unsigned plantStride_ = 1, plantFieldsX_ = 0;
    std::vector<uint64_t> plantsAt_;
};

/// Der Tag, den alle diese Waren haben und der am wenigsten andere Waren trifft. Leer: keiner
std::string findGroupTag(const std::vector<GoodType>& wares);
/// Alles über jede Gruppe (DistributionData::groups) aus der Prognose: was von ihren Waren da ist und wem etwas davon
/// fehlt
std::vector<ForecastStatus> getGroupStatuses(const DistributionData& data, const EconomyForecast& forecast);

/// Compute the distributions of the players whose turn it is (Game::RunGF). Before: the buildings stopped in the
/// interval are counted in the economy statistic (recordStoppedBuildings)
void runDistributions(GameWorld& world, unsigned gf);
/// Count the GFs the buildings of the player stood stopped (by the player or the distribution of all wares) since the
/// last computation of the distribution: the state now, for DISTRIBUTION_INTERVAL GFs. For the measured values per
/// building (EconomyForecast: the stopped minutes do not count)
void recordStoppedBuildings(GameWorld& world, unsigned playerId, unsigned gf);
/// Compute the distribution of the player now and wake or stop its buildings. planInputs: auch die Inputverteilung neu
/// rechnen (InputDistribution::Update)
void updateDistribution(GameWorld& world, unsigned playerId, bool planInputs = false);
/// Wake the buildings of the player making the ware (an order was placed)
void wakeBuildingsFor(GameWorld& world, unsigned playerId, GoodType good);
/// Is the building stopped by the distribution? All its products are not wanted and none is ordered. Produkte, deren
/// Technologie fehlt, zählen nicht; fehlt sie für alle, steht das Gebäude auch. Waren, die nur zurückkommen
/// (BuildingProducts::IsOnlyReturned), zählen auch nicht: Die Kitchen steht, sobald Meal Überschuss ist, auch wenn
/// WoodenBucket gebraucht wird. Holzfäller: Er steht, wenn kein Baum gefällt werden darf (isTreeWanted), ein rodender
/// nie. Setzlinge allein halten ihn nicht am Laufen. Förster: Er steht, wenn keine Baumart gepflanzt werden soll
/// (Nutzer 2026-12-23)
bool isPausedByDistribution(const GameWorldBase& world, const nobUsual& building);
/// A building with one product started a work step: as many orders of its product are processed as the step makes
/// of it (nobUsual::GetNumMadeInStep, 0 if the step only saves for it). Gebäude mit Gruppen (recipes) nicht: Dort
/// werden die Bestellungen abgehakt, wenn die Gruppe gewählt ist (nofBuildingWorker::ChooseRecipe)
void startedWorkStep(GameWorld& world, const nobUsual& building);
/// The work step of a building makes `numMade` of the ware: as many of its orders are processed
void processOrders(GameWorld& world, unsigned playerId, GoodType good, unsigned numMade);
/// Gewichte, nach denen eine Werkstatt zwischen diesen Waren wählt: die mit dem höchsten Bedarf 1000, die mit dem
/// niedrigsten 0, die anderen dazwischen. Bei gleichem Bedarf alle 1. minWeight 1: Jede bleibt möglich (bestellte
/// Waren)
std::vector<unsigned> getScarcityWeights(const WareDistribution& distribution, const std::vector<GoodType>& wares,
                                         unsigned minWeight);
/// Choose the product of a work step of a building with several products: the ordered ones first (as many orders are
/// processed as the step makes of the chosen one: `numMadeOf`), otherwise weighted by the scarcity of the wanted
/// products, converted for the building (highest 100 %, lowest 0 %). Was das Gebäude mit Verlust herstellt, ist nicht
/// gebraucht (isLossProduct). `objId`: object id for the random number
GoodType chooseProduct(GameWorld& world, unsigned playerId, BuildingType bld, const std::vector<GoodType>& products,
                       unsigned objId, const std::function<unsigned(GoodType)>& numMadeOf);

} // namespace civ

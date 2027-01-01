// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Knowledge.h"
#include "civ/Looks.h"
#include "civ/MapCodes.h"
#include "helpers/EnumArray.h"
#include "helpers/EnumRange.h"
#include "helpers/OptionalEnum.h"
#include "gameTypes/AnimalTypes.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/BuildingTypes.h"
#include "gameTypes/GameSettingTypes.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/GoodsAndPeopleArray.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Nation.h"
#include "gameTypes/Resource.h"
#include "gameData/EffectDesc.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct WorldDescription;
struct CostDesc;
struct InputDesc;
struct RecipeDesc;
struct CaptureDesc;
struct FuelDesc;

namespace civ {

class ClimateMap;

/// A list of tags. A ware matches if it has all of them
using TagQuery = std::vector<std::string>;

/// Ware defined in lua (rttr:AddWare)
struct CustomWare
{
    std::string name, title;
    /// Built-in ware whose graphics are used
    GoodType look;
    /// Built-in ware with the same transport priority
    GoodType transportLike;
    /// Knowledge points (whole points) when stored as a knowledge medium
    KnowledgePoints knowledge{};
};

/// Worker of a workshop defined in lua
struct CustomWorker
{
    /// Identifier (same as the workshop)
    std::string name;
    std::string title;
    /// Built-in job whose graphics are used
    Job look;
};

/// Object on the map which can be collected (rttr:AddMapObject), e.g. a loam deposit
struct CustomMapObject
{
    std::string name, title;
    /// Number of sizes = wares in a full object
    unsigned sizes = 6;
    /// Granite pile whose graphics are used (placeholder): 0 or 1
    unsigned lookGranite = 0;
    /// Baumart, deren Bilder das Objekt nutzt (look = "Oak"), sonst -1 (Steinhaufen)
    int lookTree = -1;
    /// Color of the placeholder graphics (0xRRGGBB)
    unsigned tint = 0xFFFFFF;
    /// GFs until a planted object is grown. 0: Can not be planted
    unsigned growGFs = 0;
    /// Size of a grown planted object (1..sizes)
    unsigned plantSize = 0;
    /// Gast (guest = true): sitzt auf einem Wirt (Baum oder Kartenobjekt), siehe civ::GuestList. sizes = Menge seiner
    /// Ressourcen, wenn er voll ist
    bool guest = false;
    /// Gast: GFs, bis er nach dem letzten Sammeln wieder voll ist
    unsigned refillGFs = 0;
    /// Nachwachsendes Vorkommen (regrow): GFs je Ware, die nachwächst. 0: Es verschwindet mit der letzten Ware
    unsigned regrowGFs = 0;
    /// Gebäude, Fahnen und Straßen dürfen auf ein natürliches Vorkommen gebaut werden, auch wenn es Waren hat (T58)
    bool overbuild = false;
    /// Feldpflanze: Eine Plantage baut sie an (plant in rttr:AddWorkshop). Ihr Wachstum hängt vom Klima ab (T9), auch
    /// das der wilden. Robben und andere Vorkommen, die niemand anbaut, wachsen überall gleich schnell nach
    bool isFieldPlant = false;

    bool CanBePlanted() const { return growGFs > 0; }
};

/// Baumart: die 9 eingebauten mit den Nummern des Originals (0 Pine, 1 Birch, 2 Oak, 3 Palm1, 4 Palm2, 5 Pineapple,
/// 6 Cypress, 7 Cherry, 8 Fir) und die aus rttr:AddTree ab 9. Die Nummer steht im Baum (noTree), in Karten und in
/// Spielständen
struct TreeSpecies
{
    std::string name, title;
    /// Eingebaute Art, deren Bilder die Art nutzt (0..8). Die eingebauten Arten nutzen ihre eigenen
    unsigned look = 0;
    /// Einfärbung der Bilder (0xRRGGBB), 0xFFFFFF = unverändert
    unsigned tint = 0xFFFFFF;
    /// Holz, das der Holzfäller von einem Baum dieser Art bringt (rttr:SetTree, rttr:AddTree). Nothing: das Produkt
    /// des Holzfällers
    GoodType wood = GoodType::Nothing;
    /// Setzling: Verbraucht der Förster ihn beim Pflanzen, pflanzt er diese Art. Nothing: keiner
    GoodType sapling = GoodType::Nothing;
    /// Der Holzfäller fällt Bäume dieser Art (im Original alle außer der Ananas; mit wood jede Art)
    bool fellable = true;
};
/// Zahl der eingebauten Baumarten
constexpr unsigned NUM_BUILTIN_TREE_SPECIES = 9;
/// Höchste Zahl aller Baumarten (die Nummer wird in 1 Byte gespeichert)
constexpr unsigned MAX_TREE_SPECIES = 255;

/// Tierart: die 8 eingebauten mit den Nummern von Species (0 PolarBear, 1 RabbitWhite, 2 RabbitGrey, 3 Fox, 4 Stag,
/// 5 Deer, 6 Duck, 7 Sheep) und die aus rttr:AddAnimal ab 8. Die Nummer steht im Tier (noAnimal) und in Spielständen
struct AnimalKind
{
    std::string name, title;
    /// Eingebaute Art, deren Bilder, Tempo und Geräusch die Art nutzt. Bilder der Ente: Sie lebt auf dem Wasser
    Species look = Species::Stag;
    /// Einfärbung der Bilder (0xRRGGBB), 0xFFFFFF = unverändert
    unsigned tint = 0xFFFFFF;
    /// Ertrag eines erlegten Tiers in Hundertsteln (100 = wie ein Hirsch). Produkte mit fester Menge zählen nicht dazu
    unsigned yield = 100;
    /// Der Jäger jagt die Art (die Ente nicht, wie im Original)
    bool huntable = true;
};
/// Zahl der eingebauten Tierarten
constexpr unsigned NUM_BUILTIN_ANIMAL_KINDS = helpers::NumEnumValues_v<Species>;

/// Ore in the mountains (rttr:AddOre), uses the slots ResourceType::Custom0...
struct CustomOre
{
    std::string name, title;
    /// Built-in ore whose sign is used (placeholder): Iron, Gold, Coal or Granite
    ResourceType look = ResourceType::Iron;
    /// Color of the sign (0xRRGGBB)
    unsigned tint = 0xFFFFFF;
};

/// How a workshop chooses its product if it has several
enum class ProductChoice : uint8_t
{
    /// Exactly one product (or one per input with inheritProperties)
    None,
    /// Wissensmedien (mehrere in einem Eintrag von outputs): das, von dem der Forschung am meisten fehlt
    /// (civ::getMediaWeights)
    Knowledge,
    /// By the distribution of all wares (civ::WareDistribution): every workshop with several products
    Distribution
};

/// Values of a military building: built-in ones from the original tables (gameData/MilitaryConsts.h), the ones
/// defined in lua from military = { ... } (rttr:AddWorkshop)
struct MilitaryValues
{
    /// Most soldiers in the building
    unsigned soldiers = 0;
    /// Land radius in nodes
    unsigned radius = 0;
    /// Sight in nodes from the building
    unsigned vision = 0;
    /// Places for gold coins (promotion) and for armor (leather addon)
    unsigned coins = 0, armor = 0;
    /// Index of the built-in military building whose graphics and flag positions are used: 0 Barracks, 1 Guardhouse,
    /// 2 Watchtower, 3 Fortress
    unsigned look = 0;
};

/// Transport durch Träger in Gebäuden (rttr:SetTransport, siehe TransportDesc). Zeiten in GFs, Entfernungen in Knoten,
/// Tragkraft (capacity) in Hundertsteln
struct TransportRules
{
    unsigned capacity = 100, maxDistance = 100, porterDistance = 200, fullFlag = 6, detour = 8, helpSpeed = 25;
    unsigned collectDelay = 600, hireDelay = 600, lossLimit = 600, assistDelay = 2400, urgentDelay = 2400;
};

/// Ein Effekt, den ein Bedürfnis oder die ganze Bevölkerung nutzt (rttr:AddEffect, siehe EffectUse)
struct Effect
{
    EffectKind kind = EffectKind::Population;
    std::string title;
    /// satisfaction: Prozentpunkte beim Wert 1
    unsigned bonus = 100;
    EffectUse use;

    /// Wert in Tausendsteln
    int Get(const MeasureValues& values) const { return use.Get(values, EffectDesc::GetNeutral(kind)); }
    /// satisfaction: Prozentpunkte Zufriedenheit, die er bringt oder kostet
    int GetPoints(const MeasureValues& values) const;
};

/// Alle Effekte dieser Art zusammen: Faktoren malgenommen (Tausendstel). Bei satisfaction die Summe in Prozentpunkten
int combineEffects(const std::vector<Effect>& effects, EffectKind kind, const MeasureValues& values);
/// Messwerte, wo niemandem etwas fehlt: alles erfüllt, Temperatur und Feuchtigkeit 50 wie auf Karten ohne Klima
MeasureValues makeGoodMeasures();

/// Bedürfnis der Siedler (rttr:AddNeed, siehe NeedDesc)
struct Need
{
    std::string name, title;
    /// Eine Ware, was ein Stück davon bringt (Hundertstel einer Einheit) und wie viele Plätze sie füllt (Tausendstel)
    struct Satisfier
    {
        GoodType ware;
        unsigned gives;
        int slots;
    };
    std::vector<Satisfier> satisfiers;
    /// Dieselben Waren, sortiert
    std::vector<GoodType> wares;
    /// Einheiten je Siedler in 10 Minuten (Hundertstel), Gewicht in der Zufriedenheit (Hundertstel)
    unsigned amount = 0, weight = 100;
    /// Einheiten je Gang ans Ufer (Hundertstel). 0: Trinken geht nicht
    unsigned drink = 0;
    /// Einheiten, die jemand auf einem Gang vom Ufer zu Soldaten bringt (Hundertstel)
    unsigned bring = 0;
    /// Ware, die je verbrauchtem Stück so oft zurückkommt (Hundertstel)
    GoodType returns = GoodType::Nothing;
    unsigned returnAmount = 0;
    /// Wie steil der Preis dieser Waren bei Mangel steigt (calcPriceRise)
    unsigned priceRise = 2;
    std::string deathText;
    std::vector<Effect> effects;

    /// Was 1 Stück der Ware bringt (Hundertstel). 0: Sie erfüllt das Bedürfnis nicht
    unsigned GetGives(GoodType ware) const;
    /// Plätze, die sie füllt (Tausendstel)
    int GetSlots(GoodType ware) const;
    /// Bedarf je Siedler in 10 Minuten (Zehntausendstel einer Einheit): amount mal Verbrauch (consumption). Beispiel:
    /// 0,1 mit { [0] = 3, [40] = 1 } sind bei 20 Grad 0,2, also 2000
    unsigned GetAmountAt(const MeasureValues& values) const;
    /// So viele Plätze müssen gefüllt sein (Tausendstel, mindestens 0,1)
    int GetNeededSlots(const MeasureValues& values) const;
    /// Faktor für die Zahl der Bewohner bei dieser Erfüllung (Prozent) im milden Klima (Tausendstel)
    int GetPopulationFactor(unsigned fulfilment) const;
    /// Bei voller Erfüllung kommen neue Siedler
    bool MakesGrowth() const { return GetPopulationFactor(100) > Curve::ONE; }
    /// Kann sein Fehlen im schlimmsten Fall jemanden töten?
    bool IsDeadly() const;
};

/// So viel bringt 1 Stück der Waren dieses Bedürfnisses im Mittel (Hundertstel), nach der Menge jeder Ware gewichtet.
/// supplyOf: wie viel es von ihr gibt. Gibt es keine, zählen alle gleich
unsigned getMeanGives(const Need& need, const std::function<int64_t(GoodType)>& supplyOf);

/// Rang eines Standes
enum class Rank : uint8_t
{
    Lower,
    Middle,
    Upper
};

/// Stand (rttr:AddEstate, siehe EstateDesc)
struct Estate
{
    std::string name, title;
    Rank rank = Rank::Lower;
    /// Faktor bei der Verteilung (Hundertstel)
    unsigned share = 100;
    /// Nummern der Bedürfnisse (Content::GetNeeds)
    std::vector<unsigned> needs;
    /// Berufsgruppen, die er ausüben darf (jobGroup). Nichts: alle
    std::optional<std::vector<std::string>> jobs;

    bool Allows(const std::string& jobGroup) const;
};

/// Behausung (dwelling in rttr:AddWorkshop und rttr:SetBuilding)
struct DwellingInfo
{
    /// Betten. 0: so viele, wie der Spieler zu Beginn Siedler hat
    unsigned beds = 0;
    /// Nummer des Standes (Content::GetEstates)
    unsigned estate = 0;
};

/// Regeln der Bevölkerung (rttr:SetPopulation, siehe PopulationDesc). Zeiten in GFs
struct PopulationRules
{
    unsigned urgency = 3;
    unsigned homeMinutes = 15, drinkGFs = 100;
    /// Pendeln (T107): Nach workGFs Arbeit geht jeder nach Hause, ruht restGFs lang und geht höchstens maxErrands-mal
    /// los, um dem Haushalt etwas zu holen
    unsigned workGFs = 12000, restGFs = 1200, maxErrands = 3;
    /// Ist ein Gebäude so lange angehalten, gehen seine Leute nach Hause und sind frei (T100, F-283)
    unsigned releaseGFs = 1200;
    /// Stand der Soldaten (Nummer in Content::GetEstates). Nichts: Sie haben keine Bedürfnisse
    std::optional<unsigned> soldierEstate;
    /// So viel verbraucht ein Soldat im Vergleich zu einem Siedler (Hundertstel)
    unsigned soldierShare = 100;
    /// Weiter geht niemand für die Waren seines Haushalts oder zum Trinken (einfache Strecke in Knoten)
    unsigned fetchDistance = 40;
    std::array<unsigned, 4> start = {{30, 40, 50, 70}};
    /// Effekte, die in allen Behausungen gelten
    std::vector<Effect> effects;

    /// Arbeitstempo in Prozent bei dieser Zufriedenheit (0 bis 100)
    unsigned GetWorkSpeed(unsigned satisfaction) const;
    /// So viel Prozent der Zeit ist jemand an der Arbeit, wenn sein Zuhause in der Nähe liegt. Beispiel: 10 Minuten
    /// Arbeit, 1 Minute Ruhe und 1 Minute für die Wege: 83 %. Für Vorausberechnungen (Gesamtverteilung, KI)
    unsigned GetWorkShare() const;
};

/// Berufsgruppen der Berufe, die zu keinem Gebäude gehören
constexpr const char* JOB_GROUP_LABOUR = "Labour";
constexpr const char* JOB_GROUP_LEARNING = "Learning";
constexpr const char* JOB_GROUP_ARMS = "Arms";

/// Futter oder Treibstoff, den ein Transportmittel oder Werkzeug verbraucht (fuel, T85 „Transportmittel“, Schritt B)
struct Fuel
{
    /// 1 Ware in den Teilen, in denen die Gebäude ihren Vorrat zählen (FuelStore)
    static constexpr unsigned WARE_PARTS = 1000000;
    /// Nummer der Art (Content::GetFuelKinds). Zwei Esel in einem Gebäude fressen aus demselben Vorrat
    unsigned kind = 0;
    /// Hundertstel Waren
    unsigned amount = 0;
    /// je so viele gelaufene Knoten oder Arbeitsschritte
    unsigned per = 1;

    bool IsNeeded() const { return amount > 0; }
    /// Verbrauch für so viele Knoten oder Arbeitsschritte in Teilen, aufgerundet
    uint64_t GetParts(unsigned num) const
    {
        const uint64_t parts = static_cast<uint64_t>(num) * amount * (WARE_PARTS / 100u);
        return (parts + per - 1u) / per;
    }
};

/// Eine Art, ein Transportmittel zu benutzen. Beispiel Esel: Auf dem Rücken trägt er 4, vor einem Wagen zieht er 6
struct GearMode
{
    /// So viel mehr trägt eine Person damit, in Hundertsteln
    unsigned capacity = 0;
    /// So schnell geht sie damit, in Prozent
    unsigned speed = 100;
    /// Verbrauch je Knoten: Futter, dazu beim Ziehen der Wagen
    std::vector<Fuel> fuels;
    /// Es zieht einen Wagen
    bool pulls = false;

    /// Tragkraft mal Tempo: So viel schafft eine Person damit in der Zeit, in der sie ohne Transportmittel `hands`
    /// schafft. Beispiel: Ochse mit Wagen, (2 + 10) * 70 % = 8,4
    unsigned GetPower(const unsigned hands) const { return (hands + capacity) * speed / 100u; }
};

/// Transportmittel (rttr:AddTransportGear): Eine Person trägt damit mehr
struct TransportGear
{
    GoodType ware = GoodType::Nothing;
    /// Mindestens eine: auf dem Rücken oder in der Hand, dann mit Wagen (pull)
    std::vector<GearMode> modes;
    /// So viele Knoten kann man damit laufen, bis es kaputt ist
    unsigned durability = 0;
    /// Ein Packesel trägt die Waren neben der Person her (nur für das Bild)
    bool isDonkey = false;
    unsigned tint = 0xFFFFFF;

    /// Die größte Tragkraft, die es dazugibt (Hundertstel)
    unsigned GetCapacity() const;
    /// Was es verbraucht, jede Art (Fuel::kind) einmal
    struct FuelUse
    {
        Fuel fuel;
        /// Es geht auch ohne, dann trägt es weniger. Beispiel: der Wagen eines Esels. Der Ochse braucht einen
        bool isOptional;
    };
    std::vector<FuelUse> GetFuels() const;
};

/// Frames of the worker of a building: work per work step, waiting before the work and waiting after the work (before
/// he carries out the product)
struct WorkTimes
{
    unsigned work = 0, wait = 0, waitAfter = 0;
};

/// Ein Produkt einer Gruppe (recipes). Mit jedem Arbeitsschritt der Gruppe kommt es einen Schritt weiter
struct RecipeProduct
{
    GoodType ware = GoodType::Nothing;
    /// Trifft der Eintrag mehrere Wissensmedien: Der Arbeitsschritt macht eins davon (das, das am meisten fehlt).
    /// Dazu ihre Wissensart. ware ist dann das erste. Sonst leer
    std::vector<GoodType> media;
    std::vector<KnowledgeType> mediaTypes;
    /// Arbeitsschritte je Stück in Hundertsteln. Jeder Schritt spart die Ausbeute des Gebäudes (outputRatio) dafür an
    unsigned steps = 100;
    /// Feste Menge je Arbeitsschritt in Hundertsteln, ohne outputRatio und Werkzeuge (amount = 0.9: 90). 0: keine,
    /// dann gelten steps und outputRatio
    unsigned fixedAmount = 0;
    /// Technologie, nach der es das Produkt erst gibt (Nummer wie in TechTree). -1: von Anfang an
    int technology = -1;
    /// Holzfäller: nur wenn er einen Baum einer dieser Arten gefällt hat (Nummern der Baumarten). Leer: immer
    std::vector<unsigned> trees;
    /// Jäger: nur wenn er ein Tier einer dieser Arten erlegt hat (Nummern der Tierarten). Leer: immer
    std::vector<unsigned> animals;
    /// Nebenprodukt (F-195): Wegen ihm allein arbeitet das Gebäude nicht (areRecipeProductsWanted)
    bool byproduct = false;

    /// Das Produkt gibt es bei dieser gefällten Baumart und diesem erlegten Tier (nichts: kein Baum oder kein Tier,
    /// dann nur Produkte ohne trees und animals)
    bool AppliesTo(std::optional<unsigned> felledTree, std::optional<unsigned> huntedAnimal = std::nullopt) const;
    /// Die Waren des Produkts: die Medien oder die eine Ware
    std::vector<GoodType> GetWares() const { return media.empty() ? std::vector<GoodType>{ware} : media; }
};

/// Eine Gruppe aus Eingängen und Produkten (recipes, Nutzer 2026-12-22). Ihre Eingänge stehen im Gebäude
/// (InputSlot::recipeAmounts). Alle Produkte sind gleichberechtigt; das erste ist das Maß für die Mengen
struct ProductionRecipe
{
    std::vector<RecipeProduct> products;
};

/// Workshop defined in lua (rttr:AddWorkshop)
/// Produkte eines Gebäudes (outputs, steps, inheritProperties, recipes): Werkstätten aus
/// rttr:AddWorkshop und eingebaute Gebäude aus rttr:SetBuilding (ohne Angabe die Produkte des Originalspiels)
struct Products
{
    /// Product made from the given input ware (input may be empty, e.g. if nothing was consumed yet)
    GoodType GetProduct(std::optional<GoodType> consumedInput) const;
    /// Work steps the product costs in hundredths (outputs = { { "CopperSword", steps = 1.5 } }: 150). Default 100
    unsigned GetProductSteps(GoodType product) const;
    /// All possible products (one per entry of outputs, per input with inheritProperties or the one product)
    std::vector<GoodType> GetAllProducts() const;
    /// Makes a product (not a library or a plantation that only plants)
    bool HasProduct() const { return product != GoodType::Nothing || !productByInput.empty(); }
    /// Technologie, nach der es das Produkt erst gibt (technology in outputs, ohne Gruppen). -1: von Anfang an
    int GetProductTechnology(GoodType product) const;

    /// Gruppen aus Eingängen und Produkten (recipes). Leer: Das Gebäude hat die Produkte darunter, je Arbeitsschritt
    /// eins. Mit Gruppen wählt es je Arbeitsschritt eine Gruppe und macht alle ihre Produkte; product ist dann das
    /// erste Produkt der ersten Gruppe
    std::vector<ProductionRecipe> recipes;
    /// Produkte aus outputs, die es erst nach einer Technologie gibt
    std::vector<std::pair<GoodType, int>> productTechs;

    /// Work steps of the products of outputs which cost more or less than 1 step (hundredths)
    std::vector<std::pair<GoodType, unsigned>> productSteps;

    /// Product for each input ware if the properties of the input are passed on. Otherwise empty
    std::vector<std::pair<GoodType, GoodType>> productByInput;
    /// Product if properties are not passed on
    GoodType product = GoodType::Nothing;
    /// How the product is chosen from productChoices
    ProductChoice productChoice = ProductChoice::None;
    /// Possible products if the product is chosen (productChoice != None). Otherwise empty.
    /// The worker picks one of them for each product according to productChoice
    std::vector<GoodType> productChoices;
    /// ProductChoice::Knowledge: Knowledge type of each entry of productChoices
    std::vector<KnowledgeType> productChoiceTypes;
};

/// Zuchttier (climate und grazes in rttr:AddWare): wo es gedeiht und was es abweidet (T122, Nutzer 2027-01-01)
struct AnimalCare
{
    /// Bereiche der Klimawerte (0 bis 100). Nichts: überall gut
    std::optional<std::pair<unsigned, unsigned>> temperature, humidity, height;
    /// Kartenobjekte (Content::GetMapObject), die es abweidet. Leer: Es weidet nicht
    std::vector<unsigned> grazes;

    bool HasClimate() const { return temperature || humidity || height; }
    /// So viele Punkte liegt dieser Ort außerhalb der Bereiche (alle drei Werte zusammen). 0: Hier gedeiht es
    unsigned GetDistance(unsigned temperatureHere, unsigned humidityHere, unsigned heightHere) const;
};
/// So viele Punkte außerhalb seines Klimas bringt ein Tier nur noch die kleinste Menge (minYield)
constexpr unsigned ANIMAL_CLIMATE_TOLERANCE = 30;

/// Tierart eines Hofs
struct Breed
{
    /// Wildtiere, die der Züchter dafür fängt (Nummern in Content::GetAnimalKinds)
    std::vector<unsigned> animals;
    /// Ware, die ein Zuchttier ist
    GoodType ware = GoodType::Nothing;
    AnimalCare care;
};

/// Zucht (capture): Das Gebäude arbeitet erst, wenn es `count` Zuchttiere hat. Sie liegen in einem eigenen Eingang
/// (InputSlot::breeding) und bleiben dort. Er bestellt die Ware, sonst fängt der Züchter Wildtiere im Umkreis.
/// Mehrere Arten: Er hält immer nur eine davon (nobUsual::GetBreed), jede hat ihren eigenen Eingang
struct Capture
{
    std::vector<Breed> breeds;
    unsigned count = 2;
    /// Umkreis in Knoten, in dem er fängt
    unsigned radius = 0;
    /// Umkreis in Knoten, in dem die Herde weidet. 0: gar nicht
    unsigned grazeRadius = 0;
};

/// Steht in LuaWork::collectObjects für die Steinhaufen der Karte (noGranite, in Lua object = "stones" wie in
/// mapgen.lua). Sie sind kein Kartenobjekt aus Lua: Content::GetMapObject gibt dafür nichts zurück
constexpr unsigned STONE_PILES = 0xFFFFFFFE;

/// Arbeitsweise aus Lua: Sammler (collect), Plantage (plant), Mine (mine) oder Werkstatt (Arbeiter im Gebäude, alle
/// drei leer). Gilt für jede Werkstatt aus rttr:AddWorkshop und für ein eingebautes Gebäude, dem rttr:SetBuilding eine
/// andere Arbeitsweise als im Original gibt (Content::GetLuaWork). Der Arbeiter ist dann einer der Arbeiter der
/// Werkstätten (nofCustomCollector, nofCustomPlanter, nofCustomWorker), auch mit einem eingebauten Beruf
struct LuaWork
{
    /// Sammler: je Gruppe (Products::recipes; ohne Gruppen ein Eintrag) der Index des Kartenobjekts
    /// (Content::GetMapObject), das er wie der Steinmetz abbaut. Leer: kein Sammler. Haben die Gruppen verschiedene
    /// Objekte, nimmt ein Gebäude mehrere Vorkommen (T52, Nutzer 2026-12-23), z. B. Kupfer und Zinn
    /// STONE_PILES: die Steinhaufen
    std::vector<unsigned> collectObjects;
    /// Collector: Maximum distance of the map objects
    unsigned collectRadius = 0;
    /// Plantage: je Gruppe der Index des Kartenobjekts, das sie pflanzt (und mit einem Produkt erntet). Leer: keine
    std::vector<unsigned> plantObjects;
    /// Plantation: Maximum distance of the planted objects
    unsigned plantRadius = 0;
    /// Plantage: je Gruppe, ob sie ihre Pflanze nur wild erntet und nie pflanzt (wildOnly). Leer: keine
    std::vector<bool> plantWildOnly;
    /// Mine: je Gruppe das Erz. Leer: keine Mine
    std::vector<ResourceType> mineResources;
    /// Sammler: Gäste (Indizes der Kartenobjekte), deren Wirte er nicht nimmt (collect = { spare = ... })
    std::vector<unsigned> spare;
    /// Zucht: braucht zuerst Zuchttiere (capture = { ... }). Nur, wenn der Arbeiter im Gebäude arbeitet
    std::optional<Capture> capture;
    /// Hof mit mehreren Tierarten: je Gruppe ihre Art (Nummer in capture->breeds). Leer: alle die erste
    std::vector<unsigned> recipeBreeds;
    unsigned GetBreedOf(unsigned recipe) const { return recipe < recipeBreeds.size() ? recipeBreeds[recipe] : 0u; }
    bool HasSeveralBreeds() const { return capture && capture->breeds.size() > 1u; }

    bool IsCollector() const { return !collectObjects.empty(); }
    bool IsPlanter() const { return !plantObjects.empty(); }
    bool IsMine() const { return !mineResources.empty(); }
    /// Objekt oder Erz der Gruppe. Eine Nummer, die es nicht gibt: das der ersten
    unsigned GetCollectObject(unsigned recipe) const { return GetOf(collectObjects, recipe); }
    unsigned GetPlantObject(unsigned recipe) const { return GetOf(plantObjects, recipe); }
    ResourceType GetMineResource(unsigned recipe) const { return GetOf(mineResources, recipe); }
    /// Die Gruppe erntet ihre Pflanze nur, wo sie wild steht
    bool IsWildOnly(unsigned recipe) const { return recipe < plantWildOnly.size() && plantWildOnly[recipe]; }
    /// Die Gruppen nehmen oder pflanzen Verschiedenes (OreCollector, GrainFarm, Mine) oder gehören zu verschiedenen
    /// Tierarten (CowFarm). Vor jedem Arbeitsschritt wählt der Arbeiter die Gruppe
    bool HasSeveralSources() const
    {
        return HasSeveral(collectObjects) || HasSeveral(plantObjects) || HasSeveral(mineResources)
               || HasSeveralBreeds();
    }

private:
    template<typename T>
    static bool HasSeveral(const std::vector<T>& values)
    {
        for(const T& value : values)
        {
            if(value != values.front())
                return true;
        }
        return false;
    }
    template<typename T>
    static T GetOf(const std::vector<T>& values, const unsigned recipe)
    {
        return values[recipe < values.size() ? recipe : 0u];
    }
};

struct CustomBuilding : Products, LuaWork
{
    std::string name, title, description;
    BuildingQuality size;
    /// Built-in building whose graphics are used
    BuildingType look;
    /// What the building needs and produces (job is the custom worker slot)
    BldWorkDescription workDesc;
    /// Frames of work per work step, of waiting before the work and of waiting after the work (workTime, waitTime,
    /// waitAfterTime)
    unsigned workGFs = 0, waitGFs = 0, waitAfterGFs = 5;
    /// Library: stores up to this many knowledge media and produces nothing. 0: normal workshop
    unsigned libraryCapacity = 0;
    /// Warehouse (warehouse = { ... } in lua): stores only these wares (and no people), has no worker. Empty: no
    /// warehouse. Its capacity: Content::GetWarehouseCapacity
    std::vector<GoodType> warehouseWares;
    bool IsWarehouse() const { return !warehouseWares.empty(); }
    /// Military building (military = { ... } in lua): soldiers occupy it and hold the land around it, no worker.
    /// Empty: no military building
    std::optional<MilitaryValues> military;
    bool IsMilitary() const { return military.has_value(); }
    /// The AI may build it near a land border (otherwise that space is kept free for military buildings)
    bool aiNearBorder = false;

    /// Reines Wohnhaus (dwelling ohne worker): kein Arbeiter, keine Produktion
    bool isHouse = false;

    bool IsLibrary() const { return libraryCapacity > 0; }
    /// Plantation which also harvests its objects (has a product)
    bool HarvestsPlants() const { return IsPlanter() && product != GoodType::Nothing; }
};

/// Material of tools (rttr:AddToolMaterial)
struct ToolMaterial
{
    std::string name, title;
};

/// Properties of a ware which is a tool used in buildings (rttr:AddTool)
struct ToolInfo
{
    /// Index into Content::GetToolMaterials
    unsigned material = 0;
    /// Number of work steps until it is broken
    unsigned durability = 0;
    /// Bonus to the work speed of the building in percent
    unsigned speed = 0;
    /// Verbrauch je Arbeitsschritt. Ohne Vorrat wirkt das Werkzeug nicht
    Fuel fuel;
    /// Bonus of a tool for the wares with a tag (rttr:AddTool, outputRatio = { Sword = 0.5 })
    struct TagBonus
    {
        /// All wares with the tag (sorted)
        std::vector<GoodType> wares;
        /// Bonus in hundredths, may be negative
        int bonus = 0;
    };
    /// Bonus to the output ratio of the building in hundredths (wares per work step) for every product. May be negative
    int outputRatio = 0;
    /// Further bonus for the products with the tag
    std::vector<TagBonus> outputRatioByTag;
    /// Change of the wares used per work step of every input in hundredths (-20: 0.2 less). May be positive
    int inputRatio = 0;
    /// Further change for the inputs whose wares all have the tag
    std::vector<TagBonus> inputRatioByTag;

    /// Bonus to the output ratio when making the product (outputRatio and outputRatioByTag). Nothing: without the
    /// bonuses for tags
    int GetOutputBonus(helpers::OptionalEnum<GoodType> product) const;
    /// Change of the wares per work step of an input with these wares (inputRatio and inputRatioByTag)
    int GetInputBonus(const std::vector<GoodType>& inputWares) const;
    /// Highest bonus to the output ratio for any product (for the quality of the tool)
    int GetBestOutputBonus() const;
};

/// Tools used in a building
struct BuildingTools
{
    struct Slot
    {
        TagQuery query;
        /// All tools matching the query
        std::vector<GoodType> wares;
    };
    /// Work speed without tools in percent of the normal speed
    unsigned baseSpeed = 100;
    /// One tool per slot can be in the building (plus a replacement)
    std::vector<Slot> slots;
};

/// Wares, workshops and tags of the civilization mode which are defined in lua.
/// They use the reserved custom slots of the GoodType/BuildingType/Job enums in order of definition.
class Content
{
public:
    /// Empty content (only built-in wares with their identifier as tag)
    Content();
    /// Resolve the descriptions. Throws GameDataError for invalid definitions
    explicit Content(const WorldDescription& desc);

    /// Definition of the custom ware or nullptr if it is not a custom ware or the slot is unused
    const CustomWare* GetWare(GoodType good) const;
    const CustomBuilding* GetBuilding(BuildingType bld) const;
    const CustomWorker* GetWorker(Job job) const;
    unsigned GetNumWares() const { return static_cast<unsigned>(wares_.size()); }
    /// Number of wares that exist: the built-in ones and the slots defined in lua. They are the first values of
    /// GoodType (GoodType(0) ... GoodType(GetNumGoods() - 1)), all slots behind them are unused. Loops over the wares
    /// use it to skip the unused slots
    unsigned GetNumGoods() const { return NUM_BUILTIN_GOODS + GetNumWares(); }
    /// The wares that exist for a range-based loop: for(const GoodType good : content.GetGoods())
    struct Goods
    {
        unsigned num;
        helpers::EnumRange<GoodType>::iterator begin() const { return helpers::EnumRange<GoodType>::iterator(0); }
        helpers::EnumRange<GoodType>::iterator end() const { return helpers::EnumRange<GoodType>::iterator(num); }
    };
    Goods GetGoods() const { return {GetNumGoods()}; }
    unsigned GetNumBuildings() const { return static_cast<unsigned>(buildings_.size()); }
    /// Objects on the map that can be collected, in order of definition
    const std::vector<CustomMapObject>& GetMapObjects() const { return mapObjects_; }
    /// Map object with the given index or nullptr
    const CustomMapObject* GetMapObject(unsigned idx) const
    {
        return idx < mapObjects_.size() ? &mapObjects_[idx] : nullptr;
    }
    /// Was ein Sammler nimmt: ein Kartenobjekt oder mit "stones" die Steinhaufen (STONE_PILES)
    std::optional<unsigned> FindCollectable(const std::string& identifier) const;
    /// Anzeigename von etwas, das ein Sammler nimmt
    std::string GetCollectableTitle(unsigned objIdx) const;
    /// Index of the map object with the given identifier
    std::optional<unsigned> FindMapObject(const std::string& identifier) const;
    /// Alle Baumarten: die 9 eingebauten, dann die aus rttr:AddTree
    const std::vector<TreeSpecies>& GetTreeSpecies() const { return trees_; }
    /// Baumart mit der Nummer oder nullptr
    const TreeSpecies* GetTreeSpecies(unsigned idx) const { return idx < trees_.size() ? &trees_[idx] : nullptr; }
    /// Nummer der Baumart mit dem Bezeichner
    std::optional<unsigned> FindTreeSpecies(const std::string& identifier) const;
    /// Baumart, die der Förster aus dem Setzling pflanzt
    std::optional<unsigned> GetTreeOfSapling(GoodType sapling) const;
    /// Alle Tierarten: die 8 eingebauten, dann die aus rttr:AddAnimal
    const std::vector<AnimalKind>& GetAnimalKinds() const { return animals_; }
    /// Tierart mit der Nummer oder nullptr
    const AnimalKind* GetAnimalKind(unsigned idx) const { return idx < animals_.size() ? &animals_[idx] : nullptr; }
    /// Nummern der Tierarten mit dem Bezeichner (Rabbit: beide Hasen). Leer: unbekannt
    std::vector<unsigned> FindAnimalKinds(const std::string& identifier) const;
    /// Der Holzfäller fällt Bäume dieser Art
    bool IsFellable(unsigned species) const { return species < trees_.size() && trees_[species].fellable; }
    /// Ores in the mountains, in order of definition (ResourceType::Custom0 + index)
    const std::vector<CustomOre>& GetOres() const { return ores_; }
    /// Ore of the resource type or nullptr if it is no (defined) custom ore
    const CustomOre* GetOre(ResourceType type) const;
    /// Resource type of the ore with the given identifier
    std::optional<ResourceType> FindOre(const std::string& identifier) const;
    /// Erz, das eine Mine abbauen kann: Granite, Coal, Iron, Gold oder eins aus rttr:AddOre
    std::optional<ResourceType> FindMineResource(const std::string& name) const;

    /// True if the ware exists in this game (built-in or defined custom ware)
    bool IsUsed(GoodType good) const;
    bool IsUsed(BuildingType bld) const;
    bool IsUsed(Job job) const;

    /// All tags of the ware: Its identifier, kind and properties
    const std::vector<std::string>& GetTags(GoodType good) const { return tags_[good]; }
    /// New identifier of a built-in ware (rttr:SetWare), also its displayed name. Empty: not renamed
    const std::string& GetBuiltinName(GoodType good) const;
    /// Properties of the ware (part of the tags)
    const std::vector<std::string>& GetProperties(GoodType good) const { return properties_[good]; }
    /// True if the ware has all tags of the query
    bool Matches(GoodType good, const TagQuery& query) const;
    /// Knowledge points (whole points) of a ware stored as knowledge medium. All 0 if it is no medium
    KnowledgePoints GetKnowledgeOf(GoodType good) const;
    /// All wares with knowledge points (knowledge media), in order of definition
    const std::vector<GoodType>& GetKnowledgeMedia() const { return knowledgeMedia_; }
    /// Wissenspunktefaktor in Zehnteln (Nutzer 2026-12-23): So viele Zehntel zählt jeder Wissenspunkt des Mediums, wenn
    /// es in diesem Lager oder dieser Bibliothek liegt. Aus mediaFactor der Ware, sonst des Gebäudes. Andere Gebäude: 0
    unsigned GetMediaFactor(GoodType medium, BuildingType bld) const;
    /// Die Ware ist ein Wissensmedium
    bool IsKnowledgeMedium(GoodType good) const;
    /// All usable wares which match the query
    std::vector<GoodType> FindWares(const TagQuery& query) const;
    /// Tool type of the ware: The built-in tools themselves and all wares which have the identifier of exactly one
    /// built-in tool as tag (e.g. a "CopperAxe" with kind = "Axe")
    std::optional<Tool> GetToolTypeOf(GoodType good) const;

    /// True if the content was read from lua (civilization mode), false for the empty content
    bool IsFromLua() const { return fromLua_; }

    /// Construction costs of the building (in the order the builder uses them). Original costs unless set in lua
    const BuildingCosts& GetBuildingCost(BuildingType bld) const { return costs_[bld]; }
    /// Baukosten-Einträge aller Gebäude, zu denen die Ware passt (über ihren Namen oder einen Tag): je Eintrag seine
    /// Waren (sortiert), jeder Eintrag einmal. Für die Spielregel „1 Ware je Baukosten-Eintrag bleibt im Lager"
    /// (GamePlayer::OrderWare). Leer: Die Ware ist kein Baumaterial
    const std::vector<std::vector<GoodType>>& GetCostEntriesWith(GoodType good) const;

    /// Tool reform: True if tools are used in the buildings (tool materials are defined). Then workers of buildings
    /// are recruited without tools, the buildings order their tools, the tools wear out and set the work speed
    bool HasToolReform() const { return !toolMaterials_.empty(); }
    const std::vector<ToolMaterial>& GetToolMaterials() const { return toolMaterials_; }
    /// Properties of the tool or nullptr if the ware is no tool used in buildings
    const ToolInfo* GetTool(GoodType good) const;
    /// Tools of the building. Without the tool reform: none and normal speed
    const BuildingTools& GetBuildingTools(BuildingType bld) const { return buildingTools_[bld]; }
    /// A replacement is ordered when a tool has at most this many work steps left
    unsigned GetToolReorderSteps(GoodType tool) const;
    /// Wares per work step of the building without tools in hundredths (100 = 1 ware, 50 = 1 ware every 2nd step).
    /// The tools in use add their bonus (nobUsual::GetOutputRatio)
    unsigned GetOutputRatio(BuildingType bld) const { return outputRatios_[bld]; }
    /// True if a helper can take this job without a tool (tool reform: all jobs of buildings).
    /// Builder, planer, geologist and scout still need their tool
    bool IsRecruitedWithoutTool(Job job) const;
    /// Mit welchen Waren jemand diesen Beruf ergreifen kann, eine davon genügt. Die einfachste (langsamste) steht vorn.
    /// Leer: Er braucht keine, oder niemand kann ihn ergreifen. Mit Bevölkerung zählt jedes Werkzeug der Art, die der
    /// Beruf braucht (Nutzer 2026-12-31: „Was ist mit den Diggern los?“). Beispiel: RockWedge hat die Arten Hammer und
    /// Shovel: Damit wird ein Siedler Bauarbeiter oder Planierer. Bis dahin ging das nur mit IronHammer und IronShovel,
    /// also erst in der Eisenzeit
    std::vector<GoodType> GetJobTools(Job job) const;

    /// Ware (built-in or custom) for the identifier
    std::optional<GoodType> FindGood(const std::string& identifier) const;
    /// Building (built-in usable building or custom) for the identifier
    std::optional<BuildingType> FindBuilding(const std::string& identifier, bool allowHeadquarters = false) const;
    /// The building is a warehouse defined in lua (workshop with warehouse = { ... })
    bool IsCustomWarehouse(BuildingType bld) const;
    /// The building is a military building defined in lua (workshop with military = { ... })
    bool IsCustomMilitary(BuildingType bld) const;
    /// Das Gebäude ist ein reines Wohnhaus (rttr:AddWorkshop mit dwelling, ohne worker)
    bool IsHouse(BuildingType bld) const;

    /// Bevölkerung (T18 „Wohnhäuser“): Siedler wohnen in Behausungen und haben Bedürfnisse. Nichts: Sie leben wie im
    /// Original in den Lagern
    const std::optional<PopulationRules>& GetPopulation() const { return population_; }
    /// Waren und Leute zu Beginn bei dieser Stufe der Startwaren (rttr:SetStartWares). Nichts: die des Originals
    const std::optional<GoodsAndPeopleCounts>& GetStartInventory(StartWares level) const
    {
        return startInventories_[level];
    }
    const std::vector<Need>& GetNeeds() const { return needs_; }
    const std::vector<Estate>& GetEstates() const { return estates_; }
    /// Nichts: Hier wohnt niemand
    const std::optional<DwellingInfo>& GetDwelling(BuildingType bld) const { return dwellings_[bld]; }
    /// Berufsgruppe der Arbeiter des Gebäudes (jobGroup). Leer: Jeder Stand darf hier arbeiten
    const std::string& GetJobGroup(BuildingType bld) const { return jobGroups_[bld]; }

    /// Built-in buildings: values set with rttr:SetBuilding, otherwise the ones of the original game
    /// Displayed name and help text. Empty: the original ones (translated)
    const std::string& GetBuiltinTitle(BuildingType bld) const;
    const std::string& GetBuiltinDescription(BuildingType bld) const;
    BuildingQuality GetBuiltinSize(BuildingType bld) const;
    /// Built-in building whose graphics the built-in building uses (look). Itself unless set
    BuildingType GetBuiltinLook(BuildingType bld) const;
    /// Worker, product and inputs (with the storage of rttr:SetBuilding)
    const BldWorkDescription& GetBuiltinWorkDesc(BuildingType bld) const;
    /// Frames of the worker of a building (built-in or workshop). Built-in ones: from the original job unless set
    WorkTimes GetWorkTimes(BuildingType bld) const;
    /// Radius of a collector or a plantation in nodes (workshop: collect or plant; built-in in the civilization mode:
    /// rttr:SetBuilding or the original value, the addons for the reach have no effect there). Nothing: other building
    /// or a built-in one outside the civilization mode (the original rules apply)
    std::optional<unsigned> GetWorkRadius(BuildingType bld) const;
    /// Produkte eines Gebäudes im Zivilisationsmodus: Werkstatt (rttr:AddWorkshop) oder eingebautes
    /// Produktionsgebäude (rttr:SetBuilding, ohne outputs die Produkte des Originalspiels). nullptr: Gebäude ohne
    /// Produkte aus dem Inhalt (Lager, Militär, Eselzucht, Werft, Katapult, Spähturm, Tempel); dort gilt der Code
    const Products* GetProducts(BuildingType bld) const;
    /// Ore a built-in mine digs (original or mine = { resource = ... }). Nothing for other buildings
    ResourceType GetMineResource(BuildingType bld) const;
    /// Arbeitsweise aus Lua (C1 Teil 3): bei jeder Werkstatt aus rttr:AddWorkshop, bei einem eingebauten Gebäude nur,
    /// wenn rttr:SetBuilding ihm eine andere Arbeitsweise als im Original gibt (collect oder plant mit object, collect,
    /// plant oder mine = false, mine bei einem Gebäude, das im Original keine Mine ist). nullptr: die Arbeitsweise des
    /// Originalspiels (die eingebauten Arbeiter, z.B. nofWoodcutter) oder ein unbenutzter Platz einer Werkstatt
    const LuaWork* GetLuaWork(BuildingType bld) const;
    /// Gäste (Indizes der Kartenobjekte), deren Wirte der Arbeiter des Gebäudes nicht nimmt (collect = { spare = ...}),
    /// beim Holzfäller auch in der Arbeitsweise des Originals
    const std::vector<unsigned>& GetSpare(BuildingType bld) const;
    /// Die Plantage erntet ihre Objekte selbst (Arbeitsweise aus Lua mit plant und einem Produkt)
    bool HarvestsPlants(BuildingType bld) const;
    /// Alle Gebäude mit einer Arbeitsweise aus Lua, die pflanzen und ernten (HarvestsPlants)
    const std::vector<BuildingType>& GetPlantations() const { return plantations_; }
    /// The AI may build the building near a land border (military buildings: always)
    bool IsAINearBorder(BuildingType bld) const;
    /// Name of a built-in job set with worker = { title = ... } in rttr:SetBuilding. Empty: the original one
    const std::string& GetBuiltinJobTitle(Job job) const;
    /// Graphics of a built-in job (worker = { look = ... } in rttr:SetBuilding). The job itself unless set
    Job GetBuiltinJobLook(Job job) const;
    /// Values of a military building (built-in or defined in lua). The built-in tables are the same for every people
    MilitaryValues GetMilitaryValues(BuildingType bld, Nation nation = Nation::Romans) const;
    /// All military buildings of the game (built-in and defined in lua), sorted by soldiers, then radius, then order of
    /// definition (built-in ones first). The old AI takes its roles from this order: the 1st is the smallest, the 2nd
    /// the "guardhouse", the one before the last the "watchtower", the last the biggest
    const std::vector<BuildingType>& GetMilitaryBuildings() const { return militaryBuildings_; }
    /// Military squares (gameData/MilitaryConsts.h, MILITARY_SQUARE_SIZE) around a node that contain every military
    /// building whose land or sight can reach the land around a building or the node. At least 3 (original)
    unsigned GetMilitarySearchSquares() const { return militarySearchSquares_; }
    /// A warehouse of the type stores the ware. Built-in warehouses store all wares
    bool WarehouseStores(BuildingType bld, GoodType good) const;
    /// Wares a warehouse of the type holds at most (rttr:SetWarehouseCapacity). 0: any number
    unsigned GetWarehouseCapacity(BuildingType bld) const { return warehouseCapacity_[bld]; }
    /// A worker puts his product at the flag only if not more than this many wares lie there afterwards
    /// (rttr:SetFlagWorkLimit). 8: all places of the flag
    unsigned GetFlagWorkLimit() const { return flagWorkLimit_; }
    /// Transport durch Träger in Gebäuden (rttr:SetTransport)
    const TransportRules& GetTransport() const { return transport_; }
    /// Volumen der Ware in Hundertsteln (volume, rttr:SetVolumes): So viel der Tragkraft einer Person braucht 1 Stück
    unsigned GetVolume(GoodType good) const { return volumes_[good]; }
    /// Die Ware läuft am Strick mit (große Tiere): Jeder führt genau 1 davon, egal mit welchem Transportmittel
    bool IsWalking(GoodType good) const { return walks_[good]; }
    /// Alle Transportmittel (rttr:AddTransportGear), das mit der kleinsten Tragkraft zuerst
    const std::vector<TransportGear>& GetTransportGear() const { return transportGear_; }
    /// Die Ware als Transportmittel oder nullptr, wenn sie keins ist
    const TransportGear* GetTransportGear(GoodType good) const;
    /// Werkzeug oder Transportmittel: Es arbeitet in einem Gebäude, bis es kaputt ist, und zählt dort nicht zum
    /// Inventar
    bool IsEquipment(GoodType good) const { return GetTool(good) || GetTransportGear(good); }
    /// Die Arten von Futter und Treibstoff (fuel): je Art alle Waren, die dafür gehen, sortiert
    const std::vector<std::vector<GoodType>>& GetFuelKinds() const { return fuelKinds_; }
    /// So viele Knoten läuft jemand auf einem Gang höchstens: zur Ware, zum Ziel und nach Hause, dazu die Umwege. Für
    /// so viel muss das Futter reichen, bevor ein Esel mitgeht
    unsigned GetLongestTrip(bool isWarehousePorter) const
    {
        return 3u * (isWarehousePorter ? transport_.porterDistance : transport_.maxDistance) + 2u * transport_.detour;
    }
    /// Ersatz für ein Transportmittel wird bestellt, wenn man höchstens noch so viele Knoten damit laufen kann
    /// (derselbe Anteil der Haltbarkeit wie bei Werkzeugen, rttr:SetToolReorder)
    unsigned GetGearReorderNodes(GoodType gear) const;
    /// Stellen für Träger (porters in rttr:AddWorkshop und rttr:SetBuilding). Nichts: Das Spiel rechnet sie aus
    /// (civ::getNumPorterPlaces)
    std::optional<unsigned> GetNumPorters(BuildingType bld) const { return numPorters_[bld]; }
    /// Dünger der Plantagen (rttr:SetFertilizer): Wachstumstempo in Prozent, wenn beim Pflanzen Dünger verbraucht
    /// wurde. Plantagen haben dafür einen eigenen Eingang (InputSlot::fertilizer)
    unsigned GetFertilizedGrowthSpeed() const { return fertilizedGrowthSpeed_; }
    /// Ernte eines Felds in Prozent bei diesem Wachstumswert (0 bis MAX_GROWTH), mit oder ohne Dünger
    /// (rttr:SetPlantGrowth, yield in rttr:SetFertilizer). Beispiel mit minYield = 0.5: Wachstum 25 % ergibt 63, mit
    /// Dünger (yield = 1.25) 79
    unsigned GetHarvestPercent(unsigned growth, bool fertilized) const;
    /// Menge in Prozent, die ein Hof mit dieser Tierart an diesem Ort bringt: 100 in ihrem Klima, außerhalb
    /// gleichmäßig weniger bis minYield bei ANIMAL_CLIMATE_TOLERANCE Punkten Abstand. Karten ohne Klima: 100
    unsigned GetAnimalYield(const AnimalCare& care, const ClimateMap& climate, MapPoint pt) const;
    /// Wo das Zuchttier gedeiht und was es abweidet
    const AnimalCare& GetAnimalCare(GoodType good) const;
    /// Wie gut eine Pflanze bei einer Plantage wächst, ist das Mittel der so vielen besten Knoten im Umkreis
    unsigned GetNumBestFields() const { return numBestFields_; }
    /// Fischgründe (rttr:SetFishGrounds): GFs je Fisch, der an einem Knoten nachwächst. 0: keiner (Original)
    unsigned GetFishRegrowGFs() const { return fishRegrowGFs_; }

    /// Waren der Rekrutierung (rttr:SetRecruitment, T37): Ein Soldat braucht von jedem Eintrag 1 seiner Waren. Ohne
    /// Angabe 1 Schwert, 1 Schild und 1 Bier wie im Original (SOLDIER_RECRUIT_WARES). Eine Ware steht in höchstens
    /// einem Eintrag. Schilde aller Völker sind die eine Ware ShieldRomans
    const std::vector<std::vector<GoodType>>& GetRecruitmentWares() const { return recruitment_; }

    /// Names of the used custom slots in order. Used to check that a savegame fits the lua definitions
    std::vector<std::string> GetSignature() const;
    /// True if objects saved with the saved signature can be loaded with this content:
    /// Wares and workshops may be appended, but existing ones must stay in place
    bool IsCompatibleTo(const std::vector<std::string>& savedSignature) const;

private:
    void SetTags(GoodType good, const std::vector<std::string>& kinds, const std::vector<std::string>& properties);
    /// Identifier of the ware according to this content
    std::string getIdentifierOf(GoodType good) const;
    /// Original costs of a built-in building (boards and stones)
    BuildingCosts makeBuiltinCost(BuildingType bld) const;
    BuildingCosts resolveCost(const std::vector<CostDesc>& desc, const std::string& context) const;
    /// Die Wissensart jeder Ware, wenn alle Wissensmedien mit Punkten genau einer Art sind (Carved Bone für LWP, IWP
    /// und MWP). Sonst nichts
    std::optional<std::vector<KnowledgeType>> FindMediaTypes(const std::vector<GoodType>& wares) const;
    /// Gruppen aus Lua (recipes): legt die Produkte in result und die Eingänge aller Gruppen in inputs an. Gruppen mit
    /// denselben Waren teilen sich einen Eingang; überschneiden sich die Waren nur zum Teil, gehört eine Ware der
    /// ersten Gruppe, die sie nennt. singleRecipe: Sammler und Plantagen (genau eine Gruppe). prey: was der Arbeiter
    /// in der Arbeitsweise des Originals erlegt (Holzfäller: tree ist erlaubt, Jäger: animal)
    enum class Prey
    {
        None,
        Trees,
        Animals
    };
    void resolveRecipes(Products& result, std::vector<InputSlot>& inputs, const std::vector<RecipeDesc>& recipes,
                        unsigned defaultStorage, bool singleRecipe, Prey prey, const WorldDescription& desc,
                        const std::string& context) const;
    /// Nummern der Tierarten einer Liste von Bezeichnern. Unbekannte sind ein Fehler
    std::vector<unsigned> resolveAnimals(const std::vector<std::string>& names, const std::string& context) const;
    /// Zucht aus Lua (capture): trägt sie ein und legt je Tierart den Eingang für ihre Zuchttiere an. recipes: die
    /// Gruppen des Gebäudes mit ihrer Art (breed), leer ohne Gruppen
    void applyCapture(LuaWork& work, BldWorkDescription& workDesc, const std::vector<RecipeDesc>& recipes,
                      const CaptureDesc& desc, const std::string& context);
    /// climate und grazes der Waren (rttr:AddWare, rttr:SetWare)
    void applyAnimalCare(const WorldDescription& desc);
    /// Eingänge aus Lua (inputs): je Eintrag ein Platz für alle Waren der Tag-Abfrage. defaultStorage: Plätze eines
    /// Eingangs ohne eigenes storage
    std::vector<InputSlot> resolveInputs(const std::vector<InputDesc>& inputs, unsigned defaultStorage,
                                         const std::string& context) const;
    /// Produkte aus Lua (outputs mit steps, inheritProperties). inputs: die Eingänge des Gebäudes (für
    /// inheritProperties). singleProduct: Sammler, Plantagen und Minen (genau ein Produkt, keine Wahl)
    void resolveProducts(Products& result, const std::vector<TagQuery>& outputs,
                         const std::vector<unsigned>& outputSteps, const std::vector<std::string>& outputTechs,
                         bool inheritProperties, const std::vector<InputSlot>& inputs, bool singleProduct,
                         const WorldDescription& desc, const std::string& context) const;
    /// Dünger aus rttr:SetFertilizer: Jede Plantage (plant mit object) bekommt einen Eingang dafür
    void applyFertilizer(const WorldDescription& desc);
    /// Wissenspunktefaktoren der Lager, Bibliotheken und Waren (mediaFactor)
    void resolveMediaFactors(const WorldDescription& desc);
    /// Waren der Rekrutierung aus rttr:SetRecruitment
    void applyRecruitment(const WorldDescription& desc);
    /// Volumen der Waren und Transportmittel (volume, walks, rttr:SetVolumes, rttr:AddTransportGear)
    void applyTransport(const WorldDescription& desc);
    /// Bedürfnisse, Stände, Behausungen, Berufsgruppen und Regeln der Bevölkerung
    void applyPopulation(const WorldDescription& desc);
    void applyStartWares(const WorldDescription& desc);
    /// Sort the military buildings and set the search range (militaryBuildings_, militarySearchSquares_)
    void initMilitary();
    /// Original values of the built-in buildings (builtin_)
    void initBuiltinBuildings();
    /// Die 9 eingebauten Baumarten und die 8 eingebauten Tierarten wie im Original
    void initBuiltinTrees();
    /// Baumarten aus rttr:SetTree und rttr:AddTree
    void applyTrees(const WorldDescription& desc);
    /// Tierarten aus rttr:AddAnimal
    void applyAnimals(const WorldDescription& desc);
    /// Genau eine Ware für wood oder sapling einer Baumart (leere Abfrage: Nothing)
    GoodType resolveTreeWare(const TagQuery& query, const std::string& context) const;
    /// Values of rttr:SetBuilding (and the original radius of collectors and plantations in the civilization mode)
    void applyBuiltinBuildings(const WorldDescription& desc);

    std::vector<CustomWare> wares_;
    std::vector<CustomMapObject> mapObjects_;
    /// Zuchttiere mit climate oder grazes
    std::map<GoodType, AnimalCare> animalCare_;
    std::vector<TreeSpecies> trees_;
    std::vector<AnimalKind> animals_;
    std::vector<CustomOre> ores_;
    std::vector<CustomBuilding> buildings_;
    std::vector<CustomWorker> workers_;
    helpers::EnumArray<std::vector<std::string>, GoodType> tags_, properties_;
    /// Built-in wares renamed by rttr:SetWare (empty: original identifier)
    helpers::EnumArray<std::string, GoodType> builtinNames_;
    std::vector<GoodType> knowledgeMedia_;
    /// Wissenspunktefaktor in Zehnteln je Lager und Bibliothek, dazu die Ausnahmen einzelner Waren
    helpers::EnumArray<unsigned, BuildingType> mediaFactors_{};
    std::map<std::pair<GoodType, BuildingType>, unsigned> mediaFactorsOfWares_;
    std::vector<ToolMaterial> toolMaterials_;
    helpers::EnumArray<std::optional<ToolInfo>, GoodType> tools_;
    helpers::EnumArray<BuildingTools, BuildingType> buildingTools_;
    helpers::EnumArray<uint16_t, BuildingType> outputRatios_;
    helpers::EnumArray<BuildingCosts, BuildingType> costs_;
    /// Je Ware die Baukosten-Einträge mit ihr (GetCostEntriesWith), beim ersten Aufruf aus costs_ bestimmt
    mutable std::optional<helpers::EnumArray<std::vector<std::vector<GoodType>>, GoodType>> costEntriesWith_;
    bool fromLua_ = false;
    unsigned toolReorderPercent_ = 10;
    helpers::EnumArray<unsigned, BuildingType> warehouseCapacity_{};
    unsigned flagWorkLimit_ = 8;
    TransportRules transport_;
    helpers::EnumArray<unsigned, GoodType> volumes_;
    helpers::EnumArray<bool, GoodType> walks_{};
    std::vector<TransportGear> transportGear_;
    std::vector<std::vector<GoodType>> fuelKinds_;
    /// fuel aus Lua. longest: so viele Knoten oder Schritte braucht es höchstens auf einmal
    Fuel MakeFuel(const FuelDesc& desc, unsigned longest, const std::string& context);
    helpers::EnumArray<std::optional<unsigned>, BuildingType> numPorters_;
    std::optional<PopulationRules> population_;
    helpers::EnumArray<std::optional<GoodsAndPeopleCounts>, StartWares> startInventories_;
    std::vector<Need> needs_;
    std::vector<Estate> estates_;
    helpers::EnumArray<std::optional<DwellingInfo>, BuildingType> dwellings_;
    helpers::EnumArray<std::string, BuildingType> jobGroups_;
    unsigned fertilizedGrowthSpeed_ = 100, fertilizedYield_ = 100;
    unsigned minPlantYield_ = 100, numBestFields_ = 8;
    unsigned fishRegrowGFs_ = 0;
    std::vector<BuildingType> plantations_;
    std::vector<std::vector<GoodType>> recruitment_;
    std::vector<BuildingType> militaryBuildings_;
    unsigned militarySearchSquares_ = 3;

    /// Values of a built-in building
    struct BuiltinBuilding
    {
        std::string title, description;
        BuildingQuality size = BuildingQuality::Nothing;
        BuildingType look = BuildingType::Headquarters;
        BldWorkDescription workDesc;
        WorkTimes times;
        std::optional<unsigned> workRadius;
        ResourceType mineResource = ResourceType::Nothing;
        /// Military building with values of rttr:SetBuilding. Empty: the original tables
        std::optional<MilitaryValues> military;
        bool aiNearBorder = false;
        /// enabled = false: Es gibt das Gebäude nicht (IsUsed)
        bool enabled = true;
        /// Produkte (Original oder rttr:SetBuilding). Nur gültig, wenn hasProducts
        Products products;
        /// Produktionsgebäude, dessen Produkte der Inhalt festlegt (nicht Lager, Militär und die Gebäude, die vorerst
        /// wie im Originalspiel bleiben)
        bool hasProducts = false;
        /// Arbeitsweise aus rttr:SetBuilding (nur gültig, wenn hasLuaWork). Ohne: die des Originalspiels
        LuaWork luaWork;
        bool hasLuaWork = false;
        /// Verschonte Gäste (collect = { spare = ... }), in jeder Arbeitsweise
        std::vector<unsigned> spare;
    };
    /// Indizes der Gäste aus spare (Bezeichner). Nur für Arbeiter, die ihre Objekte wegnehmen (Bäume, Kartenobjekte)
    std::vector<unsigned> resolveSpare(const std::vector<std::string>& names, bool takesHosts,
                                       const std::string& context) const;
    std::array<BuiltinBuilding, NUM_BUILTIN_BUILDINGS> builtin_;
    std::array<std::string, NUM_BUILTIN_JOBS> builtinJobTitles_;
    std::array<Job, NUM_BUILTIN_JOBS> builtinJobLooks_{};
};

/// Content of the running game. Empty unless a game in the civilization mode is running.
/// Used by global lookups which have no access to the world (names, graphics, building properties ...)
const Content& getActiveContent();
/// Set the content of the running game (nullptr: empty content)
void setActiveContent(std::shared_ptr<const Content> content);
/// Reset the active content if it is the given one
void resetActiveContent(const Content* content);

/// Built-in ware whose transport priority is used (identity for built-in wares)
GoodType getTransportLike(GoodType good);

} // namespace civ

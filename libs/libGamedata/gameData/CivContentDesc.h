// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CostDesc.h"
#include "EffectDesc.h"
#include "TechnologyDesc.h"
#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kaguya {
class LuaTable;
class LuaRef;
} // namespace kaguya

/// So gut erfüllt 1 Stück einer Ware ein Bedürfnis der Siedler (T94, Nutzer 2026-12-27). Es steht an der Ware hinter
/// der Warenart und gilt nur für Bedürfnisse, nicht für Eingänge von Gebäuden
struct NeedValue
{
    /// Einheiten des Bedürfnisses je Stück (Hundertstel)
    unsigned gives = 100;
    /// So viele Plätze des Bedürfnisses füllt sie (Tausendstel). Braucht Food zwei Plätze, füllt eine Ware mit 1 es
    /// zur Hälfte, egal wie viel davon da ist
    int slots = 1000;
};

/// Zuchttier (climate und grazes in rttr:AddWare und rttr:SetWare, T122, Nutzer 2027-01-01): Im passenden Klima bringt
/// ein Hof mit dieser Art die volle Menge, außerhalb weniger. Weidetiere fressen zuerst, was im Umkreis wächst
struct AnimalCareDesc
{
    /// Bereiche der Klimawerte (0 bis 100), jeweils einschließlich. Nichts: überall gut
    std::optional<std::pair<unsigned, unsigned>> temperature, humidity, height;
    /// Kartenobjekte, die es abweidet (rttr:AddMapObject). Leer: Es weidet nicht
    std::vector<std::string> grazes;
};

/// New ware of the civilization mode as read from lua (rttr:AddWare)
struct WareDesc
{
    /// Unique identifier (also the "name" tag), used in other lua definitions and savegames
    std::string name;
    /// Displayed name
    std::string title;
    /// Kinds of ware ("Warenarten"), each also a tag. Optional, any number
    std::vector<std::string> kind;
    /// Werte der Warenarten für die Bedürfnisse der Siedler: kind = { { "Food", gives = 0.5, slots = 0.5 } }
    std::map<std::string, NeedValue> needValues;
    /// Properties ("Eigenschaften"), also tags. Can be passed on to products of workshops
    std::vector<std::string> properties;
    /// Identifier of an existing ware whose graphics are used (placeholder)
    std::string look;
    /// Identifier of an existing ware with the same transport priority
    std::string transport;
    /// Knowledge points when stored as a knowledge medium
    KnowledgeValues knowledge{};
    /// Wissensmedium: eigener Wissenspunktefaktor je Gebäudetyp in Zehnteln (mediaFactor = { Storehouse = 1, Library =
    /// 0 }), Bezeichner des Lagers oder der Bibliothek. Fehlende Gebäude: der Faktor des Gebäudes
    std::map<std::string, unsigned> mediaFactor;
    /// Volumen in Hundertsteln (volume = 0.6: 60): So viel der Tragkraft einer Person braucht 1 Stück. Nicht gesetzt:
    /// rttr:SetVolumes
    std::optional<unsigned> volume;
    /// Läuft am Strick mit (große Tiere): Jeder führt genau 1 davon, egal mit welchem Transportmittel
    bool walks = false;
    /// Zuchttier: wo es gedeiht und was es auf der Weide frisst
    AnimalCareDesc care;

    WareDesc() = default;
    explicit WareDesc(const kaguya::LuaTable& luaData);
};

/// Changes of a built-in ware (rttr:SetWare): new identifier and additional tags
struct BuiltinWareDesc
{
    /// New identifier, also the displayed name and the name tag. Empty: unchanged
    std::string name;
    /// Kinds of ware ("Warenarten"), each also a tag
    std::vector<std::string> kind;
    /// Werte für die Bedürfnisse wie bei WareDesc
    std::map<std::string, NeedValue> needValues;
    /// Properties ("Eigenschaften"), also tags
    std::vector<std::string> properties;
    /// Volumen in Hundertsteln und „läuft am Strick mit“ wie bei WareDesc
    std::optional<unsigned> volume;
    bool walks = false;
    /// Zuchttier wie bei WareDesc
    AnimalCareDesc care;
};

/// Read { name = "PineLog", kind = { ... }, properties = { ... } } of rttr:SetWare (all optional) for the built-in ware
/// with the given identifier
BuiltinWareDesc parseBuiltinWare(const kaguya::LuaTable& luaData, const std::string& ware);

/// Volumen der Waren ohne eigenes volume (rttr:SetVolumes), in Hundertsteln. Es gilt der erste passende Eintrag, dann
/// `tools` für Werkzeuge (rttr:AddTool), sonst `defaultVolume`
struct WareVolumesDesc
{
    unsigned defaultVolume = 100;
    std::optional<unsigned> tools;
    std::vector<std::pair<TagQuery, unsigned>> entries;

    WareVolumesDesc() = default;
    explicit WareVolumesDesc(const kaguya::LuaTable& luaData);
};

/// Verbrauch eines Transportmittels oder Werkzeugs (fuel), z. B. das Futter eines Esels:
/// fuel = { tags = "Grain", amount = 1, per = 600 } heißt 1 Getreide je 600 Knoten
struct FuelDesc
{
    /// Welche Waren es verbraucht: alle mit diesen Tags
    TagQuery tags;
    /// So viele Stück, in Hundertsteln
    unsigned amount = 100;
    /// für so viele gelaufene Knoten (Transportmittel) oder Arbeitsschritte (Werkzeug)
    unsigned per = 1;
};

/// Ein Zugtier vor einem Wagen (pull in rttr:AddTransportGear): andere Tragkraft, anderes Tempo, dazu der Wagen als
/// Verbrauchsgut
struct GearPullDesc
{
    /// Hundertstel
    unsigned capacity = 0;
    /// Prozent
    unsigned speed = 100;
    /// Was es zusätzlich zu TransportGearDesc::fuel verbraucht: der Wagen
    std::optional<FuelDesc> fuel;
};

/// Transportmittel (rttr:AddTransportGear): eine Ware, die die Tragkraft einer Person erhöht, z. B. ein Korb
struct TransportGearDesc
{
    /// Bezeichner der Ware
    std::string ware;
    /// So viel mehr trägt eine Person damit, in Hundertsteln (capacity = 1.5: 150). 0: nur mit pull
    unsigned capacity = 0;
    /// So schnell geht eine Person damit, in Prozent
    unsigned speed = 100;
    /// So viele Knoten kann man damit laufen, bis es kaputt ist
    unsigned durability = 0;
    /// Was es unterwegs verbraucht. Nichts: gar nichts
    std::optional<FuelDesc> fuel;
    /// Es kann auch einen Wagen ziehen
    std::optional<GearPullDesc> pull;
    /// Ein Tier trägt die Waren neben der Person her: "Donkey" (Bild des Packesels). Leer: Man sieht es nicht
    std::string animal;
    /// Farbe, mit der das Bild des Tiers multipliziert wird (0xRRGGBB)
    unsigned tint = 0xFFFFFF;

    TransportGearDesc() = default;
    explicit TransportGearDesc(const kaguya::LuaTable& luaData);
};

/// Material of tools (rttr:AddToolMaterial), e.g. iron
struct ToolMaterialDesc
{
    /// Unique identifier
    std::string name;
    /// Displayed name
    std::string title;

    ToolMaterialDesc() = default;
    explicit ToolMaterialDesc(const kaguya::LuaTable& luaData);
};

/// Makes a ware a tool used in buildings (rttr:AddTool)
struct ToolDesc
{
    /// Identifier of the ware (built-in or rttr:AddWare)
    std::string ware;
    /// Identifier of the material (rttr:AddToolMaterial)
    std::string material;
    /// Number of work steps until the tool is broken
    unsigned durability = 0;
    /// Bonus to the work speed of the building in percent of the normal speed
    unsigned speed = 0;
    /// Bonus to the output ratio of the building in hundredths (wares per work step), e.g. 50 = +0.5, for every
    /// product. May be negative
    int outputRatio = 0;
    /// Bonus to the output ratio in hundredths only for the products with the tag (lua: outputRatio = { Sword = 0.5 })
    std::vector<std::pair<std::string, int>> outputRatioByTag;
    /// Change of the wares used per work step of every input in hundredths, e.g. -20 = 0.2 less. May be positive
    int inputRatio = 0;
    /// The same only for the inputs whose wares all have the tag (lua: inputRatio = { Coal = -0.25 })
    std::vector<std::pair<std::string, int>> inputRatioByTag;
    /// Was es je Arbeitsschritt verbraucht. Ohne das wirkt es nicht. Nichts: gar nichts
    std::optional<FuelDesc> fuel;

    ToolDesc() = default;
    explicit ToolDesc(const kaguya::LuaTable& luaData);
};

/// Tools used in a building (rttr:SetBuildingTools or in rttr:AddWorkshop)
struct BuildingToolsDesc
{
    /// Work speed without any tool in percent of the normal speed. 0: does not work without tools
    unsigned baseSpeed = 0;
    /// One slot per entry: Tag query of the tools that fit (e.g. "Scythe" for all scythes)
    std::vector<TagQuery> tools;
};

/// Worker of a workshop
struct WorkerDesc
{
    std::string title;
    /// Identifier of an existing job whose graphics are used (placeholder)
    std::string look;
};

/// Object on the map which a workshop can collect (rttr:AddMapObject), e.g. a loam deposit. It has several sizes and
/// gets smaller with every collected ware; the smallest one disappears after the last ware
struct MapObjectDesc
{
    /// Unique identifier, used in workshops, the map generator, map files and savegames
    std::string name;
    /// Displayed name
    std::string title;
    /// Number of sizes = wares in a full object (1..16)
    unsigned sizes = 6;
    /// Placeholder graphics: "Granite1" or "Granite2" (granite piles) oder eine Baumart (eingebaut oder rttr:AddTree)
    std::string look;
    /// Placeholder graphics are tinted with this color (0xRRGGBB), 0xFFFFFF = unchanged
    unsigned tint = 0xFFFFFF;
    /// Seconds until a planted object is grown (plantations). 0: Can not be planted
    unsigned growTime = 0;
    /// Size of a grown planted object (1..sizes). 0: sizes
    unsigned plantSize = 0;
    /// Gast (guest = true): sitzt auf einem Wirt (Baum oder Kartenobjekt) statt auf einem eigenen Knoten. sizes ist die
    /// Menge seiner Ressourcen, wenn er voll ist
    bool guest = false;
    /// Gast: Sekunden, bis er nach dem letzten Sammeln wieder voll ist (1..3600)
    unsigned refill = 0;
    /// Nachwachsendes Vorkommen: Sekunden je Ware, die nachwächst (1..3600). 0: Es verschwindet mit der letzten Ware
    unsigned regrow = 0;
    /// Gebäude, Fahnen und Straßen dürfen auf ein natürliches Vorkommen dieser Art gebaut werden, auch wenn es Waren
    /// hat
    bool overbuild = false;

    MapObjectDesc() = default;
    explicit MapObjectDesc(const kaguya::LuaTable& luaData);
};

/// Fischgründe (rttr:SetFishGrounds, Nutzer 2026-12-24, T11): Leergefischte Knoten erholen sich
struct FishGroundsDesc
{
    /// Sekunden je Fisch, der an einem Knoten nachwächst (1..3600)
    unsigned regrow = 0;

    FishGroundsDesc() = default;
    explicit FishGroundsDesc(const kaguya::LuaTable& luaData);
};

/// Neue Baumart (rttr:AddTree): ein echter Baum wie die eingebauten (wächst, wiegt im Wind, wird gefällt, erzeugt
/// Tiere), mit den Bildern einer eingebauten Art
struct TreeDesc
{
    /// Bezeichner, in mapgen.lua (Zonenpakete), rttr:AddMapResource (host), beim Holzfäller (tree in recipes) und in
    /// Karten und Spielständen verwendet
    std::string name;
    /// Anzeigename
    std::string title;
    /// Eingebaute Art, deren Bilder die Art nutzt (z.B. "Oak")
    std::string look;
    /// Einfärbung der Bilder (0xRRGGBB), 0xFFFFFF = unverändert
    unsigned tint = 0xFFFFFF;
    /// Holz, das der Holzfäller bringt (Tag-Abfrage, genau eine Ware). Leer: das Produkt des Holzfällers
    TagQuery wood;
    /// Setzling: der Förster pflanzt diese Art, wenn er ihn verbraucht (Tag-Abfrage, genau eine Ware). Leer: keiner
    TagQuery sapling;
    /// Der Holzfäller fällt Bäume dieser Art. fellable = false: Obstbäume und andere, von denen ein Sammler etwas holt
    bool fellable = true;

    TreeDesc() = default;
    explicit TreeDesc(const kaguya::LuaTable& luaData);
};

/// Einstellungen einer eingebauten Baumart (rttr:SetTree), alle Felder freiwillig
struct BuiltinTreeDesc
{
    std::optional<std::string> title;
    /// Holz, das der Holzfäller bringt. Leer: das Produkt des Holzfällers (die Ananas ist dann nicht fällbar)
    TagQuery wood;
    /// Setzling, aus dem der Förster diese Art pflanzt. Leer: keiner
    TagQuery sapling;
};
/// Liest { title = "...", wood = "PineLog", sapling = "PineSapling" } von rttr:SetTree für die eingebaute Art
BuiltinTreeDesc parseBuiltinTree(const kaguya::LuaTable& luaData, const std::string& species);

/// Neue Tierart (rttr:AddAnimal): läuft herum wie die eingebauten Tiere, mit den Bildern einer eingebauten Art
struct AnimalDesc
{
    /// Bezeichner, in mapgen.lua (Zonenpakete), beim Jäger (animal in recipes), bei Zuchten (capture) und in Karten
    std::string name;
    /// Anzeigename
    std::string title;
    /// Eingebaute Art, deren Bilder die Art nutzt (z.B. "Stag")
    std::string look;
    /// Einfärbung der Bilder (0xRRGGBB), 0xFFFFFF = unverändert
    unsigned tint = 0xFFFFFF;
    /// So viel bringt ein erlegtes Tier in Hundertsteln (yield = 3: 300, dreimal so viel wie ein Hirsch)
    unsigned yield = 100;
    /// Der Jäger jagt die Art
    bool huntable = true;

    AnimalDesc() = default;
    explicit AnimalDesc(const kaguya::LuaTable& luaData);
};
/// Höchster Ertrag eines Tiers (yield) in Hundertsteln
constexpr unsigned MAX_ANIMAL_YIELD = 800;

/// Ore in the mountains which mines can dig and the geologist finds (rttr:AddOre), like coal, iron, gold and granite
struct OreDesc
{
    /// Unique identifier, used in workshops (mine), the map generator, map files and savegames
    std::string name;
    /// Displayed name
    std::string title;
    /// Placeholder graphics (sign of the geologist): "Iron", "Gold", "Coal" or "Granite"
    std::string look;
    /// The sign is tinted with this color (0xRRGGBB), 0xFFFFFF = unchanged
    unsigned tint = 0xFFFFFF;

    OreDesc() = default;
    explicit OreDesc(const kaguya::LuaTable& luaData);
};

/// An input of a workshop (rttr:AddWorkshop, inputs): a place for every ware matching the tag query, also mixed
struct InputDesc
{
    TagQuery tags;
    /// Wares used per work step in hundredths (100 = 1 per step, 50 = 1 every 2nd step)
    unsigned amount = 100;
    /// Places of the input. 0: storage of the workshop
    unsigned storage = 0;
    /// Menge je Tag (amounts = { Wool = 0.5 }): Tag und Waren je Arbeitsschritt in Hundertsteln, nach Tag sortiert.
    /// Eine Ware des Eingangs mit diesem Tag verbraucht diese Menge statt `amount`
    std::vector<std::pair<std::string, unsigned>> amounts = {};
    /// Nur Überschuss (surplusOnly = true): Der Platz bestellt und nimmt nur Waren, die die Gesamtverteilung des
    /// Spielers gerade nicht will (Überschuss oder vom Spieler angehalten), und nie ein Produkt des Gebäudes selbst
    bool surplusOnly = false;
    /// Futter vom Feld oder von der Weide (graze = true, nur in recipes eines Hofs mit capture): Zuerst frisst die
    /// Herde auf der Weide (grazes ihrer Art), nur was fehlt, kommt aus diesem Eingang
    bool graze = false;
    /// Eigener Platz (separate = true, nur in recipes): Der Eingang nimmt auch Waren, die eine frühere Gruppe schon in
    /// einem anderen Eingang nimmt. Ohne das gehört eine Ware der ersten Gruppe, die sie nennt
    bool separate = false;
};

/// Ein Produkt: ein Eintrag von outputs, im Gebäude selbst oder in einer Gruppe (recipes)
struct OutputDesc
{
    /// Tag-Abfrage der Ware
    TagQuery tags;
    /// Arbeitsschritte, die 1 Stück kostet, in Hundertsteln (steps = 1.5: 150). Jeder Schritt spart die Ausbeute des
    /// Gebäudes (outputRatio mit den Werkzeugen) dafür an
    unsigned steps = 100;
    /// Nur in recipes: feste Menge je Arbeitsschritt in Hundertsteln (amount = 0.9: 90), ohne outputRatio und
    /// Werkzeuge. 0: keine feste Menge, es gelten steps und outputRatio
    unsigned fixedAmount = 0;
    /// Bezeichner der Technologie, nach der es das Produkt erst gibt. Leer: von Anfang an
    std::string technology;
    /// Nur in recipes, nur beim Holzfäller: nur wenn er einen Baum einer dieser Arten gefällt hat. Leer: immer
    std::vector<std::string> trees;
    /// Nur in recipes, nur beim Jäger: nur wenn er ein Tier einer dieser Arten erlegt hat. Leer: immer
    std::vector<std::string> animals;
    /// Nur in recipes: Nebenprodukt (byproduct = true, F-195, Nutzer 2027-01-01). Es entsteht wie jedes andere, hält
    /// das Gebäude aber nicht am Laufen: Eine CowFarm arbeitet nicht nur wegen Mist
    bool byproduct = false;
};

/// Eine Gruppe aus Eingängen und Produkten (recipes, Nutzer 2026-12-22): Ein Arbeitsschritt der Gruppe verbraucht alle
/// ihre Eingänge und bringt jedes ihrer Produkte einen Schritt weiter
struct RecipeDesc
{
    std::vector<InputDesc> inputs;
    std::vector<OutputDesc> outputs;
    /// Sammler und Plantagen: das Kartenobjekt dieser Gruppe (object = "CopperDeposit"). Leer: das von collect oder
    /// plant. So nimmt ein Gebäude verschiedene Vorkommen oder pflanzt verschiedene Pflanzen (T52, Nutzer 2026-12-23)
    std::string object;
    /// Minen: das Erz dieser Gruppe (resource = "Copper"). Leer: das von mine
    std::string resource;
    /// Plantagen mit object je Gruppe: Diese Pflanze wird nur geerntet, wo sie wild steht, und nie gepflanzt
    /// (wildOnly = true, Nutzer 2027-01-01). Beispiel: Die GrainFarm mäht Grasland zu Heu
    bool wildOnly = false;
    /// Hof mit mehreren Tierarten (capture mit breeds): die Art dieser Gruppe (breed = "Zebu", die Ware des
    /// Zuchttiers). Leer: die einzige Art
    std::string breed;
};

/// Dünger der Plantagen (rttr:SetFertilizer, Nutzer 2026-12-22): Jedes Pflanzen verbraucht ihn, wenn er im Gebäude
/// liegt, das Gepflanzte wächst dann schneller. Ohne Dünger pflanzt die Plantage wie sonst
struct FertilizerDesc
{
    /// Tag-Abfrage der Waren
    TagQuery tags;
    /// Waren je Pflanzung in Hundertsteln (amount = 0.5: 50, eine Ware für 2 Pflanzungen)
    unsigned amount = 100;
    /// Wachstumstempo des Gepflanzten in Prozent (growthSpeed = 1.5: 150)
    unsigned growthSpeed = 150;
    /// Ernte des Gepflanzten in Prozent (yield = 1.25: 125, Nutzer 2026-12-26)
    unsigned yield = 100;
    /// Plätze für Dünger je Plantage
    unsigned storage = 2;

    FertilizerDesc() = default;
    explicit FertilizerDesc(const kaguya::LuaTable& luaData);
};
/// Höchstes Wachstumstempo und höchste Ernte mit Dünger in Prozent
constexpr unsigned MAX_GROWTH_SPEED = 1000;

/// Wachstum der Feldpflanzen nach dem Klima (rttr:SetPlantGrowth, T9, Nutzer 2026-12-26). Das Tempo hängt immer am
/// Wachstumswert des Knotens (weights in world/mapgen.lua), hier steht, was er sonst noch bewirkt
struct PlantGrowthDesc
{
    /// Ernte in Prozent bei schlechtestem Klima (minYield = 0.5: 50). Bei bestem Klima ist sie 100, dazwischen steigt
    /// sie gleichmäßig. 100: Das Klima ändert die Ernte nicht
    unsigned minYield = 100;
    /// Wie gut eine Pflanze bei einer Plantage wächst: das Mittel der so vielen besten Knoten im Umkreis
    unsigned bestFields = 8;

    PlantGrowthDesc() = default;
    explicit PlantGrowthDesc(const kaguya::LuaTable& luaData);
};

/// Eine Tierart eines Hofs (capture)
struct BreedDesc
{
    /// Wildtiere, die der Züchter dafür fängt (eingebaute oder aus rttr:AddAnimal)
    std::vector<std::string> animals;
    /// Tag-Abfrage der Ware, die ein Zuchttier ist (genau eine Ware)
    TagQuery ware;
};

/// Zucht (capture = { ... }, Nutzer: „Der PigBreeder muss erstmal 2 Wildschweine einfangen“): Das Gebäude arbeitet
/// erst, wenn es `count` Zuchttiere hat. Es bestellt sie als Ware aus dem Lager, sonst fängt der Züchter Wildtiere
struct CaptureDesc
{
    /// Tierarten zur Wahl (breeds = { { ware = "Cow", animals = { "Aurochs" } }, ... }, T122, Nutzer 2027-01-01). Ein
    /// Hof hält immer nur eine davon. In der einfachen Schreibweise (animals und ware direkt in capture) genau eine
    std::vector<BreedDesc> breeds;
    /// Zahl der Zuchttiere
    unsigned count = 2;
    /// Umkreis in Knoten, in dem er fängt
    unsigned radius = 0;
    /// Umkreis in Knoten, in dem die Herde weidet. 0: Sie weidet nicht
    unsigned grazeRadius = 0;
};

/// Values of a military building as read from lua (rttr:AddWorkshop, military = { ... })
struct MilitaryDesc
{
    /// Most soldiers in the building
    unsigned soldiers = 0;
    /// Land radius in nodes
    unsigned radius = 0;
    /// Sight in nodes from the building. Not set: radius + 5 (like the built-in military buildings)
    std::optional<unsigned> vision;
    /// Places for gold coins (promotion of the soldiers)
    unsigned coins = 0;
    /// Places for armor (leather addon). Not set: same as coins (like the built-in military buildings)
    std::optional<unsigned> armor;
};
/// Highest value of soldiers, radius, vision, coins and armor of a military building (stored with 1 byte)
constexpr unsigned MAX_MILITARY_VALUE = 255;
/// Read military = { soldiers = 2, radius = 10, coins = 1 } (vision and armor optional)
MilitaryDesc parseMilitary(const kaguya::LuaTable& luaData, const std::string& context);

/// Frames a worker waits after the work before carrying out the product, unless set (waitAfterTime)
constexpr unsigned DEFAULT_WAIT_AFTER_TIME = 5;
/// Highest workTime, waitTime and waitAfterTime in frames
constexpr unsigned MAX_WORK_FRAMES = 65535;
/// Highest radius of a collector or a plantation in nodes
constexpr unsigned MAX_WORK_RADIUS = 20;

/// Behausung (T18 „Wohnhäuser“, dwelling = { beds = 8, estate = "Tribesfolk" }): In diesem Gebäude wohnen Siedler
struct DwellingDesc
{
    /// Betten. Nicht gesetzt: so viele, wie der Spieler zu Beginn Siedler hat (nur beim Hauptquartier)
    std::optional<unsigned> beds;
    /// Stand (rttr:AddEstate) aller, die hier wohnen
    std::string estate;
};

/// Bedürfnis der Siedler (rttr:AddNeed)
struct NeedDesc
{
    std::string name, title;
    /// Waren, die es erfüllen. Was 1 Stück bringt, steht an der Ware (NeedValue)
    std::vector<TagQuery> wares;
    /// Einheiten, die ein Siedler in 10 Minuten braucht, in Hundertsteln. Der Effekt „consumption“ vervielfacht es
    unsigned amount = 0;
    /// So viel zählt es in der Zufriedenheit (Hundertstel)
    unsigned weight = 100;
    /// Trinken am Ufer von Flüssen und Seen bringt so viele Einheiten je Gang (Hundertstel). 0: geht nicht
    unsigned drink = 0;
    /// So viele Einheiten bringt jemand auf einem Gang vom Ufer zu Soldaten (Hundertstel). 0: so viel wie drink
    unsigned bring = 0;
    /// Diese Ware kommt je verbrauchtem Stück so oft zurück (Hundertstel), z. B. der leere Eimer. Leer: keine
    std::string returns;
    unsigned returnAmount = 0;
    /// Wie steil der Preis dieser Waren bei Mangel steigt: Hochzahl der Knappheit in halben Schritten. 2: doppelt so
    /// knapp, doppelt so teuer. 5 (hoch 2,5): doppelt so knapp, 5,7-mal so teuer
    unsigned priceRise = 2;
    /// Satz für die Meldung, wenn dieses Bedürfnis jemanden tötet, z. B. "died of hunger"
    std::string deathText;
    /// Was es bewirkt (Effekte aus rttr:AddEffect)
    std::vector<EffectUse> effects;

    NeedDesc() = default;
    explicit NeedDesc(const kaguya::LuaTable& luaData);
};

/// Stand (rttr:AddEstate): bestimmt für alle Bewohner eines Hauses Bedürfnisse, Berufe und Anteil bei der Verteilung
struct EstateDesc
{
    std::string name, title;
    /// "lower", "middle" oder "upper"
    std::string rank;
    /// Faktor bei der Verteilung in Hundertsteln (share = 1.2: 120)
    unsigned share = 100;
    /// Namen der Bedürfnisse
    std::vector<std::string> needs;
    /// Berufsgruppen, die er ausüben darf. Leer: alle (jobs = "all")
    std::vector<std::string> jobs;

    EstateDesc() = default;
    explicit EstateDesc(const kaguya::LuaTable& luaData);
};

/// Regeln der Bevölkerung (rttr:SetPopulation)
struct PopulationDesc
{
    /// Effekte, die in allen Behausungen gelten (Arbeitstempo, Arbeitslose, kein Wohnraum)
    std::vector<EffectUse> effects;
    /// So viele Mal so viel wie der Grundwert ist auch das letzte fehlende Stück noch wert (Inputverteilung)
    unsigned urgency = 3;
    /// Nach so vielen Minuten Arbeit geht jeder für eine Pause nach Hause
    unsigned workMinutes = 10;
    /// So viele Sekunden ruht er sich dort aus
    unsigned restTime = 60;
    /// So oft geht er in einer Pause höchstens los, um dem Haushalt etwas zu holen
    unsigned maxErrands = 3;
    /// Ist ein Gebäude so viele Sekunden am Stück angehalten, gibt es seinen Arbeiter und seine Träger frei
    unsigned releaseTime = 60;
    /// Ein Haushalt holt nach, sobald sein Vorrat nur noch für so viele Minuten reicht
    unsigned homeMinutes = 15;
    /// So viele Sekunden trinkt jemand am Ufer
    unsigned drinkTime = 5;
    /// Weiter geht niemand für die Waren seines Haushalts oder zum Trinken (einfache Strecke in Knoten)
    unsigned fetchDistance = 40;
    /// Stand der Soldaten: Er sagt, welche Bedürfnisse sie haben. Leer: Soldaten haben keine
    std::string soldiers;
    /// So viel verbraucht ein Soldat im Vergleich zu einem Siedler (Hundertstel)
    unsigned soldierShare = 100;
    /// Siedler zu Beginn bei den Startwaren „sehr wenig“, „wenig“, „normal“ und „viel“
    std::array<unsigned, 4> start = {{30, 40, 50, 70}};

    PopulationDesc() = default;
    explicit PopulationDesc(const kaguya::LuaTable& luaData);
};

/// Startwaren einer Stufe (rttr:SetStartWares, Nutzer 2026-12-27): Bezeichner -> Anzahl
struct StartInventoryDesc
{
    std::map<std::string, unsigned> wares, people;
};
/// Die vier Stufen der Spieleinstellung „Goods at start“: „sehr wenig“, „wenig“, „normal“ und „viel“. Fehlt eine,
/// gelten die Startwaren des Originals
struct StartWaresDesc
{
    std::array<std::optional<StartInventoryDesc>, 4> levels;

    StartWaresDesc() = default;
    explicit StartWaresDesc(const kaguya::LuaTable& luaData);
};

/// Simple production building of the civilization mode as read from lua (rttr:AddWorkshop):
/// Takes input wares and produces an output ware or collects map objects (like the quarry)
struct WorkshopDesc
{
    std::string name;
    std::string title;
    std::string description;
    /// "small", "medium", "large" or "mine"
    std::string size;
    /// Construction costs in the order the builder uses them
    std::vector<CostDesc> cost;
    /// Identifier of an existing building whose graphics are used (placeholder)
    std::string look;
    WorkerDesc worker;
    /// Inputs. A work step needs and uses the amount of every input
    std::vector<InputDesc> inputs;
    /// Products: each entry a tag query, every ware it matches is a product (e.g. "GeritzterKnochen" for all carved
    /// bones). Empty: no product (library, plantation that only plants)
    std::vector<TagQuery> outputs;
    /// Work steps each product of outputs costs in hundredths (same order as outputs, 100 = 1 step)
    std::vector<unsigned> outputSteps;
    /// Technologie je Eintrag von outputs, nach der es das Produkt erst gibt (gleiche Reihenfolge, "" = von Anfang an)
    std::vector<std::string> outputTechs;
    /// Gruppen aus Eingängen und Produkten statt inputs und outputs. Leer: inputs und outputs gelten
    std::vector<RecipeDesc> recipes;
    /// True: the product gets the properties of the consumed input ware
    bool inheritProperties = false;
    /// Library: Orders and stores up to this many knowledge media (all wares with knowledge points) and produces
    /// nothing. 0: normal workshop
    unsigned libraryCapacity = 0;
    /// Warehouse: holds up to this many wares of the kinds in warehouseWares (tag queries) and nothing else, no
    /// people. It has no worker and produces nothing. 0: no warehouse
    unsigned warehouseCapacity = 0;
    std::vector<TagQuery> warehouseWares;
    /// Lager und Bibliothek: Wissenspunktefaktor der Wissensmedien darin in Zehnteln (mediaFactor = 0.5: 5). Nicht
    /// gesetzt: Lager 0,5, Bibliothek 1
    std::optional<unsigned> mediaFactor;
    /// Stellen für Träger (porters = 2). Nicht gesetzt: Das Spiel rechnet sie aus (civ::getNumPorterPlaces)
    std::optional<unsigned> porters;
    /// Military building: soldiers occupy it and hold the land around it. It has no worker and produces nothing.
    /// Not set: no military building
    std::optional<MilitaryDesc> military;
    /// Number of wares stored per input
    unsigned storage = 6;
    /// Frames (game steps, 50 ms at normal speed) of work per work step, of waiting before the work and of waiting
    /// after the work before the product is carried out (like the built-in buildings)
    unsigned workTime = 0, waitTime = 0, waitAfterTime = DEFAULT_WAIT_AFTER_TIME;
    /// Collector: Identifier of the map object the worker collects (rttr:AddMapObject) instead of consuming inputs.
    /// Empty: normal workshop
    std::string collectObject;
    /// Collector: Maximum distance of the map objects in nodes
    unsigned collectRadius = 0;
    /// Sammler: Gäste (Kartenobjekte mit guest = true), deren Wirte der Arbeiter nicht nimmt (collect = { spare = ...})
    std::vector<std::string> collectSpare;
    /// Plantation: Identifier of the map object the worker plants (rttr:AddMapObject with growTime). With outputs he
    /// also harvests grown objects of this kind. Empty: no plantation
    std::string plantObject;
    /// Plantation: Maximum distance of the planted objects in nodes
    unsigned plantRadius = 0;
    /// Mine: Identifier of the ore (rttr:AddOre) the worker digs. Empty: no mine
    std::string mineResource;
    /// Mine (mine = { ... }). mineResource ist leer, wenn jede Gruppe ihr eigenes Erz nennt
    bool mines = false;
    bool IsMine() const { return mines || !mineResource.empty(); }
    bool IsCollector() const { return collectRadius > 0; }
    bool IsPlanter() const { return plantRadius > 0; }
    /// Knowledge points of the finished building (like rttr:SetBuildingKnowledge)
    std::optional<KnowledgeValues> knowledge;
    /// True: The AI may build it near a land border (otherwise that space is kept free for military buildings)
    bool aiNearBorder = false;
    /// Zucht (capture = { ... }): braucht zuerst Zuchttiere. Nur, wenn der Arbeiter im Gebäude arbeitet
    std::optional<CaptureDesc> capture;
    /// Tools used in the workshop. Not set: no tools, full speed (100 %)
    std::optional<BuildingToolsDesc> tools;
    /// Wares per work step in hundredths (100 = 1 ware, 50 = 1 ware every 2nd step). Tools can add to it
    unsigned outputRatio = 100;
    /// Hier wohnen Siedler
    std::optional<DwellingDesc> dwelling;
    /// Reines Wohnhaus: dwelling ohne worker. Es hat keinen Arbeiter und stellt nichts her
    bool isHouse = false;
    /// Berufsgruppe (jobGroup = "Craft"), nach der sich richtet, welcher Stand hier arbeiten darf. Leer: jeder
    std::string jobGroup;

    WorkshopDesc() = default;
    explicit WorkshopDesc(const kaguya::LuaTable& luaData);
};

/// Built-in building changed in lua (rttr:SetBuilding{ name = "Sawmill", ... }). Every value not set keeps the one of
/// the original game. Construction costs, knowledge points, tools, output ratio and the capacity of a warehouse are
/// also put into the tables of WorldDescription (buildingCosts, buildingKnowledge, ...) by the loader
struct BuiltinBuildingDesc
{
    /// Identifier of the built-in building, e.g. "Sawmill"
    std::string name;
    /// Names of all fields given in lua (the game checks which ones the building may have)
    std::vector<std::string> fields;
    std::optional<std::string> title, description;
    /// "small", "medium", "large" or "mine"
    std::optional<std::string> size;
    std::optional<std::vector<CostDesc>> cost;
    /// Identifier of a built-in building whose graphics are used
    std::optional<std::string> look;
    /// Name and graphics of the job of the worker (worker = { title = "...", look = "Carpenter" })
    std::optional<std::string> workerTitle, workerLook;
    std::optional<KnowledgeValues> knowledge;
    std::optional<BuildingToolsDesc> tools;
    /// Wares per work step in hundredths
    std::optional<unsigned> outputRatio;
    /// Wares stored per input
    std::optional<unsigned> storage;
    /// Frames of work, of waiting before the work and of waiting after the work
    std::optional<unsigned> workTime, waitTime, waitAfterTime;
    std::optional<bool> aiNearBorder;
    /// Radius of a collector (collect = { radius = 8 }) or a plantation (plant = { radius = 6 }) in nodes
    std::optional<unsigned> collectRadius, plantRadius;
    /// enabled = false: Es gibt das Gebäude im Zivilisationsmodus nicht (C2, z. B. weil ein zusammengelegtes es
    /// ersetzt)
    bool enabled = true;
    /// Kartenobjekt aus mapobjects.lua, das der Arbeiter sammelt bzw. pflanzt und erntet
    /// (collect = { object = "LoamDeposit", radius = 8 }, plant = { object = "WheatDeposit", radius = 2 }). Nicht
    /// gesetzt: die eigenen Objekte des Originalspiels (dann nur bei den Gebäuden, die im Original sammeln bzw.
    /// pflanzen)
    std::optional<std::string> collectObject, plantObject;
    /// Gäste, deren Wirte der Arbeiter nicht nimmt (collect = { radius = 6, spare = { "Beehive" } })
    std::vector<std::string> collectSpare;
    /// collect = false, plant = false, mine = false: der Arbeiter arbeitet im Gebäude wie in einer Werkstatt
    bool noCollect = false, noPlant = false, noMine = false;
    /// Ore the mine digs (mine = { resource = "Coal" }): a built-in ore (Granite, Coal, Iron, Gold) or one of
    /// rttr:AddOre
    std::optional<std::string> mineResource;
    /// Zucht wie bei rttr:AddWorkshop (capture = { ... })
    std::optional<CaptureDesc> capture;
    std::optional<MilitaryDesc> military;
    /// Warehouse: wares it holds at most (warehouse = { capacity = 400 })
    std::optional<unsigned> warehouseCapacity;
    /// Lager: Wissenspunktefaktor der Wissensmedien darin in Zehnteln (warehouse = { mediaFactor = 0.5 })
    std::optional<unsigned> mediaFactor;
    /// Stellen für Träger wie bei rttr:AddWorkshop
    std::optional<unsigned> porters;
    /// Behausung und Berufsgruppe wie bei rttr:AddWorkshop
    std::optional<DwellingDesc> dwelling;
    std::string jobGroup;
    /// Eingänge wie bei rttr:AddWorkshop. Nicht gesetzt: die Eingänge des Originalspiels
    std::optional<std::vector<InputDesc>> inputs;
    /// Produkte wie bei rttr:AddWorkshop (je Eintrag eine Tag-Abfrage). Nicht gesetzt: die des Originalspiels
    std::optional<std::vector<TagQuery>> outputs;
    /// Arbeitsschritte je Eintrag von outputs in Hundertsteln (gleiche Reihenfolge, 100 = 1 Schritt)
    std::vector<unsigned> outputSteps;
    /// Technologie je Eintrag von outputs (gleiche Reihenfolge, "" = von Anfang an)
    std::vector<std::string> outputTechs;
    /// Gruppen aus Eingängen und Produkten statt inputs und outputs
    std::optional<std::vector<RecipeDesc>> recipes;
    std::optional<bool> inheritProperties;

    BuiltinBuildingDesc() = default;
    explicit BuiltinBuildingDesc(const kaguya::LuaTable& luaData);
};

/// Read an output ratio (wares per work step, e.g. 1.5) from lua and return it in hundredths. Throws if it is not in
/// [0, MAX_OUTPUT_RATIO]
unsigned parseOutputRatio(double value, const std::string& context);

/// Read construction costs from lua: { Boards = 2, Stones = 1 } (one tag each, used in alphabetical order) or
/// { { tags = { "Bretter", "Nadelholz" }, amount = 2 }, ... } (used in this order)
std::vector<CostDesc> parseBuildingCost(const kaguya::LuaRef& value, const std::string& context);

/// Read a tag query from lua: Either a single string or a list of strings
TagQuery parseTagQuery(const kaguya::LuaRef& value, const std::string& context);

/// Zahl aus Lua mit höchstens 2 Nachkommastellen in Hundertsteln (0.6: 60). Außerhalb von [min, max] ein Ladefehler.
/// context: Anfang der Fehlermeldung, z. B. "Ware 'Boards': volume"
unsigned parseHundredths(double value, double min, double max, const std::string& context);
/// Parse { baseSpeed = 0, tools = { "Axe", ... } } (both optional)
BuildingToolsDesc parseBuildingTools(const kaguya::LuaTable& luaData, const std::string& context);
/// Höchste Zahl der Betten einer Behausung
constexpr unsigned MAX_BEDS = 1000;
/// Höchste Zahl der Bedürfnisse und der Stände
constexpr unsigned MAX_NEEDS = 32, MAX_ESTATES = 32, MAX_EFFECTS = 100;
/// Maximum number of tool slots of a building
constexpr unsigned MAX_BUILDING_TOOLS = 4;
/// Höchste Zahl der Werkzeugmaterialien. Sie sind nur eine Nummer am Werkzeug, die Grenze fängt nur Tippfehler ab
constexpr unsigned MAX_TOOL_MATERIALS = 1000;
/// Maximum output ratio (wares per work step) in hundredths, also for the sum with the tool bonus
constexpr unsigned MAX_OUTPUT_RATIO = 800;
/// Maximum number of construction materials of a building and maximum sum of their amounts
constexpr unsigned MAX_COST_ENTRIES = 4;
constexpr unsigned MAX_TOTAL_COST = 31;
/// Maximum number of entries in outputs of a workshop
constexpr unsigned MAX_WORKSHOP_OUTPUTS = 40;
/// Maximum number of inputs of a workshop (rows in the building window)
constexpr unsigned MAX_WORKSHOP_INPUTS = 100;
/// Höchste Zahl der Gruppen eines Gebäudes (recipes). Ein Gebäude merkt sich die Nummer einer Gruppe in einem Byte
constexpr unsigned MAX_RECIPES = 200;
/// So viele Tierarten kann ein Hof höchstens zur Wahl haben (breeds in capture)
constexpr unsigned MAX_BREEDS = 32;
/// Höchste feste Menge eines Produkts je Arbeitsschritt (amount in recipes) in Hundertsteln
constexpr unsigned MAX_FIXED_AMOUNT = 800;

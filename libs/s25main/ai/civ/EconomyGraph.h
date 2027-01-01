// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/Resource.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;
struct BldWorkDescription;
namespace civ {
class Content;
struct ProductionRecipe;
} // namespace civ

namespace civai {

/// What a building takes from the map (besides its input wares)
enum class SourceKind : uint8_t
{
    /// Nothing from the map (only input wares)
    None,
    /// Grown trees (woodcutter)
    Trees,
    /// Stone piles (quarry)
    StonePiles,
    /// Ore in the ground: index = ResourceType (mines)
    Ore,
    /// Fish in the water
    Fish,
    /// Water in the ground (well)
    Water,
    /// Wild animals (hunter, skinner)
    Animals,
    /// Free buildable land for fields (farm, vineyard, charburner)
    Land,
    /// Map object defined in lua: index = map object (collectors)
    MapObject,
    /// Places where a map object defined in lua grows naturally: index = map object (plantations)
    Plantable,
    /// Wildtiere, die der Züchter eines Gebäudes fangen kann (capture): index = makeBreederIndex. Nur für die erste
    /// Zucht
    Breeders
};
constexpr auto maxEnumValue(SourceKind)
{
    return SourceKind::Breeders;
}

struct Source
{
    SourceKind kind = SourceKind::None;
    unsigned index = 0;
};
/// Source::index der Zuchttiere (SourceKind::Breeders): Gebäudetyp und Tierart (Nummer in civ::Capture::breeds)
constexpr unsigned makeBreederIndex(const BuildingType bld, const unsigned breed)
{
    return static_cast<unsigned>(bld) | (breed << 16u);
}
inline std::pair<BuildingType, unsigned> splitBreederIndex(const unsigned index)
{
    return {static_cast<BuildingType>(index & 0xFFFFu), index >> 16u};
}
inline bool sameSource(const Source& lhs, const Source& rhs)
{
    return lhs.kind == rhs.kind && lhs.index == rhs.index;
}

/// Womit die KI plant: ein Gebäudetyp. Nehmen seine Gruppen Verschiedenes von der Karte (OreCollector, GrainFarm, Mine,
/// T52 Nutzer 2026-12-23), jede Gruppe für sich: Ein OreCollector am Kupfer hilft nicht gegen einen Mangel an Zinn. Die
/// KI braucht dann einen, der am Zinn steht
struct PlanType
{
    BuildingType building;
    /// Nummer der Gruppe. -1: das ganze Gebäude
    int group = -1;

    PlanType(BuildingType building, int group = -1) : building(building), group(group) {}
    bool operator==(const PlanType& other) const { return building == other.building && group == other.group; }
    bool operator!=(const PlanType& other) const { return !(*this == other); }
    bool operator<(const PlanType& other) const
    {
        return building != other.building ? building < other.building : group < other.group;
    }
};

/// How a building makes wares, read from the game data (built-in buildings and workshops from lua)
/// One input of a recipe: any of its wares (one ware: exactly that one), `amount` per work step
struct RecipeInput
{
    std::vector<GoodType> wares;
    /// Wares per work step in hundredths (50: one every 2nd step)
    unsigned amount = 100;
    /// Menge je Ware in Hundertsteln (gleiche Reihenfolge wie wares, aus amounts in Lua). Leer: jede Ware `amount`.
    /// Nur die Schätzung der Gesamtverteilung nach der Arbeitszeit nutzt sie (civ::EconomyForecast), die KI rechnet
    /// mit `amount`
    std::vector<unsigned> wareAmounts;

    /// Waren je Arbeitsschritt in Hundertsteln, wenn ein Schritt diese Ware nimmt
    unsigned AmountOf(GoodType good) const;
    /// Durchschnitt der Mengen aller Waren (ein gemischter Eingang nimmt jede gleich oft)
    unsigned AverageAmount() const;
};

/// Ein Rezept: eine Gruppe aus Eingängen und Produkten eines Gebäudes (recipes in workshops.lua) oder, ohne Gruppen,
/// das ganze Gebäude
struct Recipe
{
    BuildingType building;
    /// Nummer der Gruppe im Gebäude und Zahl seiner Gruppen
    unsigned group = 0, numGroups = 1;
    /// Hof mit mehreren Tierarten (T122): die Art dieser Gruppe (Nummer in civ::Capture::breeds)
    unsigned breed = 0;
    /// Die Gruppe, unter der die KI plant (PlanType::group): die eigene. Hof mit mehreren Arten: die erste Gruppe ihrer
    /// Art, denn ein Hof macht alles, was seine Art bringt (Fleisch, Milch, Ochsen), je nach Bedarf
    unsigned planGroup = 0;
    /// Inputs, one per input of the building (InputSlot). A work step needs the wares of every one of them. Built-in
    /// mines: one input with all their foods (a step needs any of them)
    std::vector<RecipeInput> inputs;
    /// All wares of the inputs
    std::vector<GoodType> inputWares;
    /// Wares of the inputs "nur Überschuss" (surplusOnly in Lua, z. B. der Composter). Sie stehen nicht in inputs: Das
    /// Gebäude verbraucht sie nur, wenn sie Überschuss sind, es erzeugt keinen Bedarf an ihnen und wartet nicht auf sie
    /// wie auf einen Eingang. Die KI baut ein solches Gebäude nur, um Überschuss zu verwerten (EconomyPlanner, Ziel
    /// „Überschuss verwerten“)
    std::vector<GoodType> surplusInputs;
    /// Products. Several: the building chooses one per product (e.g. the metalworks). Bei einer Gruppe ihre
    /// erste Ware; mehrere nur bei Wissensmedien, von denen es eins wählt, oder wenn der Holzfäller das Holz der
    /// gefällten Art bringt
    std::vector<GoodType> outputs;
    /// Work steps each product costs in hundredths (same order as outputs, 100 = 1 step)
    std::vector<unsigned> outputSteps;
    /// Technologie, nach der es das Produkt erst gibt (same order as outputs, -1: from the start)
    std::vector<int> outputTechs;
    /// Output ratio of the building without tools in hundredths (work steps saved per work step)
    unsigned outputRatio = 100;
    /// Die anderen Waren desselben Arbeitsschritts, gleichberechtigt mit der ersten (Nutzer 2026-12-30: „Gebäude mit
    /// mehreren Waren haben einfach mehrere Waren“). Die erste dient nur als Maß für die Mengen. The technology each
    /// needs (-1: none)
    std::vector<GoodType> byproducts;
    /// So viele je Stück der ersten Ware in Hundertsteln (100 = 1, 90 = 9 von 10), nach steps, amount und outputRatio
    /// der Spieldaten (ohne Werkzeuge)
    std::vector<unsigned> byproductAmounts;
    std::vector<int> byproductTechs;
    /// Anteil der Arbeitsschritte in Prozent, bei denen die Ware entsteht: 100, außer es gibt sie nur bei
    /// einzelnen Baumarten (tree) oder Tierarten (animal). Dann der Anteil dieser Arten an allen, grob geschätzt.
    /// Beispiel: LindenBast bei 20 fällbaren Arten 5. byproductAmounts gilt für einen Schritt, bei dem sie entsteht
    std::vector<unsigned> byproductShares;
    /// Davon die mit fester Menge je Arbeitsschritt (amount in Lua)
    std::vector<GoodType> fixedByproducts;
    /// Davon die, die nur zurückkommen (F-131, Nutzer 2026-12-22): Sie stecken schon in einem Eingang der Gruppe, der
    /// aus ihnen gemacht wird. Beispiel Kitchen: Water wird im Well mit einem WoodenBucket gemacht, der Eimer kommt zu
    /// 0,9 je Schritt zurück. Es entsteht kein neuer: Sie halten das Gebäude nicht am Laufen, und für die KI ist es
    /// kein Erzeuger davon. CowSkin beim Schlachthof kommt nicht zurück: Keine Kuh wird aus einem CowSkin gemacht
    std::vector<GoodType> returned;
    /// Davon die Nebenprodukte (byproduct = true in Lua, F-195, Nutzer 2027-01-01), z. B. Manure der CowFarm: Sie
    /// halten das Gebäude nicht am Laufen, und die KI baut es nicht ihretwegen
    std::vector<GoodType> sideProducts;
    Source source;
    /// Rezept des ganzen Gebäudes: alle verschiedenen Quellen seiner Gruppen (source ist die der ersten). Eine Gruppe:
    /// ihre eigene. Leer ohne Quelle
    std::vector<Source> sources;
    /// Radius around the building in which its worker takes the source (trees, stone piles, fish, ore, map objects of
    /// lua). 0: the source cannot be counted around the building (animals, land, water, plants) or there is none
    unsigned reach = 0;
    /// Tool reform, base speed 0: the building works with a tool of any of these slots (only the tools giving work
    /// speed). Empty: it works without tools
    std::vector<std::vector<GoodType>> requiredTools;
    /// Not buildable at the start: one of these technologies unlocks it
    bool lockedAtStart = false;
    /// Work steps per minute of one building by the work times in the game data (waiting and working, without the walks
    /// of workers working outside). Each step takes the inputs once. Only used for the consumption of a building that
    /// does not exist yet; everything else is measured (EconomyStatistics)
    double nominalStepsPerMinute = 0;
};

/// Selbstversorger: Die Plantage stellt die Eingangsware selbst her (allein oder mit anderen Waren zusammen) und kann
/// ohne sie anfangen, weil sie die Pflanzen ihrer Art, die auf der Karte stehen (wild oder gepflanzt), ohne Eingang
/// erntet. Beispiel: Die Papyrusfarm sät PapyrusSeed und bekommt mit jeder geernteten Papyruspflanze ein PapyrusSeed
/// zurück. Nur Plantagen: Eine Werkstatt mit ihrem eigenen Produkt als Eingang kann ohne diese Ware nicht anfangen.
/// isResearched(tech): ob die Technologie einer Ware erforscht ist (ohne Technologie wird nicht gefragt)
bool makesOwnInput(const Recipe& recipe, GoodType good, const std::function<bool(unsigned)>& isResearched);

/// Building which makes a source on the map grow again (e.g. the forester plants trees) and makes no wares
struct Renewer
{
    BuildingType building;
    Source source;
    /// Radius around the building in which it renews the source
    unsigned reach = 0;
};

/// Production graph of the game: which buildings make which wares from what. Built once at the start of the game from
/// the game data (it does not change during the game), so new content from lua is part of it without code changes
class EconomyGraph
{
public:
    explicit EconomyGraph(const GameWorldBase& world);

    /// Alle Rezepte, bei Gebäuden mit Gruppen eins je Gruppe
    const std::vector<Recipe>& GetRecipes() const { return recipes_; }
    /// Je Gebäude, das Waren herstellt, ein Rezept. Mit mehreren Gruppen das Mittel aller Gruppen (jede gleich oft):
    /// für alles, was das ganze Gebäude betrifft (Diagnose, Prognose eines neuen Gebäudes)
    const std::vector<Recipe>& GetBuildingRecipes() const { return buildingRecipes_; }
    /// Das Rezept des ganzen Gebäudes (GetBuildingRecipes) oder nullptr
    const Recipe* FindBuildingRecipe(BuildingType bld) const;
    /// Die Gruppen des Gebäudes nehmen Verschiedenes von der Karte, oder es ist ein Hof mit mehreren Tierarten
    bool HasSeveralSources(BuildingType bld) const { return hasSeveralSources_[bld]; }
    /// Womit die KI plant (PlanType): je Gebäude sein Rezept (GetBuildingRecipes), bei mehreren Quellen je Gruppe eins
    const std::vector<Recipe>& GetPlanRecipes() const { return planRecipes_; }
    /// Das Rezept aus GetPlanRecipes. Das ganze Gebäude (group -1) bei mehreren Quellen: GetBuildingRecipes. Oder
    /// nullptr
    const Recipe* FindPlanRecipe(const PlanType& type) const;
    PlanType GetPlanType(const Recipe& recipe) const
    {
        return PlanType(recipe.building, HasSeveralSources(recipe.building) ? static_cast<int>(recipe.planGroup) : -1);
    }
    /// Indizes der Rezepte des Gebäudes in GetRecipes (eins je Gruppe)
    const std::vector<unsigned>& GetRecipesOf(BuildingType bld) const { return recipesOf_[bld]; }
    /// Indices of the recipes making the ware (as product or byproduct)
    const std::vector<unsigned>& GetProducers(GoodType good) const { return producers_[good]; }
    const std::vector<Renewer>& GetRenewers() const { return renewers_; }

    /// Text for a source, e.g. "Bäume" or "Erz Copper"
    std::string GetSourceName(const Source& source) const;

    /// Tool reform: the tool slots of a building type of which it needs one to work at all (base speed 0), each with
    /// the tools of the slot giving work speed. Empty: it works without tools (base speed > 0, or no tool reform);
    /// its tools are only a bonus then (Nutzer, 2026-11-18)
    static std::vector<std::vector<GoodType>> GetWorkTools(const civ::Content& content, BuildingType bld);

private:
    void AddBuiltinRecipes(const GameWorldBase& world);
    void AddCustomRecipes(const GameWorldBase& world);
    /// Die Rezepte eines Gebäudes: base mit building und source (Arbeitsweise aus Lua: je Gruppe die eigene), dazu
    /// Eingänge (workDesc) und Produkte, je Gruppe eins
    void AddBuilding(const GameWorldBase& world, const Recipe& base, const BldWorkDescription& workDesc,
                     std::vector<GoodType> outputs, unsigned cycleGFs);
    /// Trägt die Werte ein, die für alle Rezepte eines Gebäudes gleich sind, und räumt leere Einträge auf
    void FinishRecipe(const GameWorldBase& world, Recipe& recipe, unsigned cycleGFs) const;
    void AddRenewers(const GameWorldBase& world);
    /// Bestimmt Recipe::returned aller Rezepte (braucht alle Erzeuger)
    void FindReturnedProducts();

    std::vector<Recipe> recipes_, buildingRecipes_, planRecipes_;
    helpers::EnumArray<bool, BuildingType> hasSeveralSources_{};
    helpers::EnumArray<std::vector<unsigned>, BuildingType> recipesOf_;
    std::vector<Renewer> renewers_;
    helpers::EnumArray<std::vector<unsigned>, GoodType> producers_;
    std::vector<std::string> mapObjectNames_;
    std::vector<std::string> oreNames_;
};

} // namespace civai

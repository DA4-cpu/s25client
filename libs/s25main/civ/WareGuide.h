// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/EconomyForecast.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
class GameWorldBase;

namespace civ {

/// Nachschlagewerk für die Fenster (DESIGN.md „Oberfläche“): Welches Gebäude braucht und macht welche Ware, wie heißen
/// die Waren und Warengruppen, in welche Kategorie gehören sie, und was fehlt dem Spieler gerade am meisten. Alles
/// kommt aus den Spieldaten (Lua), neue Waren und Gebäude stehen von selbst darin. Liest nur, ändert nichts am Spiel

/// Kategorien der Waren für Filter und Überschriften
enum class WareCategory : uint8_t
{
    /// Steht in den Baukosten irgendeines Gebäudes
    BuildingMaterial,
    /// Tag Food oder Ingredient
    Food,
    /// Kommt direkt von der Karte (Sammler, Mine, Farm, Holzfäller)
    RawMaterial,
    /// Aus anderen Waren hergestellt
    Processed,
    /// Werkzeug eines Gebäudes (rttr:AddTool) oder Werkzeugart des Originals
    Tool,
    /// Waffen, Schilde, Rüstung und Münzen
    Military,
    /// Tag Animal oder SkinAnimal
    Animal,
    /// Tag Seed oder Sapling
    Seed,
    /// Wissensmedium
    Knowledge
};
constexpr auto maxEnumValue(WareCategory)
{
    return WareCategory::Knowledge;
}
const char* getCategoryTitle(WareCategory category);

/// Trennt zusammengeschriebene Bezeichner für die Anzeige: "BasicBuildingMaterial" wird "Basic Building Material",
/// "PineLog" wird "Pine Log", "CarvedBoneLWP" wird "Carved Bone LWP". Der erste Buchstabe wird groß
std::string splitName(const std::string& name);
/// Anzeigename der Ware (Titel aus Lua, getrennt mit splitName)
std::string getWareTitle(GoodType good);
/// Anzeigename des Gebäudes
std::string getBuildingTitle(BuildingType bld);
/// Menge in Hundertsteln ohne überflüssige Nullen: 100 wird "1", 50 "0.5", 125 "1.25"
std::string formatHundredths(int64_t hundredths);
/// Bedarf ÷ Angebot als Faktor: 4000 wird "x4.0", 130 "x0.13"
std::string formatScarcity(unsigned scarcity);
/// Alle Wörter der Suche kommen im Text vor, Groß- und Kleinschreibung egal. Eine leere Suche trifft alles
bool matchesSearch(const std::string& text, const std::string& search);

/// Wie sehr eine Ware fehlt (Farben in allen Fenstern gleich)
enum class NeedLevel : uint8_t
{
    /// Bedarf mindestens doppelt so hoch wie das Angebot
    High,
    /// Ungefähr ausgeglichen
    Balanced,
    /// Höchstens halb so viel Bedarf wie Angebot
    Low
};
NeedLevel getNeedLevel(unsigned scarcity);

/// Eine Menge einer Ware oder einer Warengruppe in der Beschreibung eines Gebäudes
struct GuideAmount
{
    /// Eine davon genügt. Mehrere: eine Warengruppe wie "Fibers"
    std::vector<GoodType> wares;
    std::string title;
    /// Stück je Arbeitsschritt in Hundertsteln, bei Baukosten Stück insgesamt. 0: keine feste Menge
    unsigned amount = 100;
    /// Zusatz hinter der Ware, z. B. "surplus only" oder "after research: Bone Carving". Leer: keiner
    std::string note;
};

/// Eine Gruppe aus Eingängen und Produkten
struct GuideRecipe
{
    std::vector<GuideAmount> inputs, outputs;
    /// Was der Arbeiter von der Karte holt oder dort anlegt, z. B. "Copper Deposit". Leer: nichts
    std::string source;
    /// Je Arbeitsschritt entsteht nur eins der Produkte, das Gebäude wählt es nach Bedarf
    bool isChoice = false;
};

/// Ein Werkzeugplatz und die Werkzeuge, die hineinpassen
struct GuideTool
{
    std::string title;
    struct Entry
    {
        GoodType ware;
        /// Bonus auf das Tempo in Prozent, Bonus auf den Ertrag in Hundertsteln, Haltbarkeit in Arbeitsschritten
        unsigned speed = 0;
        int output = 0;
        unsigned durability = 0;
    };
    std::vector<Entry> tools;
};

/// Die reinen Infos eines Gebäudes (Nutzer 2026-12-25): Baukosten, Eingänge, Produkte, Werkzeugplätze, Arbeitsdauer
struct GuideBuilding
{
    std::vector<GuideAmount> costs;
    std::vector<GuideRecipe> recipes;
    std::vector<GuideTool> tools;
    /// Dauer eines Arbeitsschritts ohne Werkzeuge in GFs. 0: Das Gebäude arbeitet nicht
    unsigned stepGFs = 0;
    /// Dazu kommt der Weg des Arbeiters
    bool walks = false;
    /// Betten und der Stand derer, die hier wohnen (T18 „Wohnhäuser“). 0: Hier wohnt niemand
    unsigned beds = 0;
    std::string estate;
};

/// Wer eine Ware braucht oder macht
struct GuideUse
{
    enum class Kind : uint8_t
    {
        /// Eingang eines Gebäudes
        Input,
        /// Werkzeugplatz eines Gebäudes
        Tool,
        /// Baukosten eines Gebäudes
        Construction,
        /// Warenkosten einer Technologie
        Research,
        /// Rekrutierung eines Soldaten
        Recruitment
    };
    Kind kind;
    /// Bei Input, Tool und Construction
    BuildingType building = BuildingType::Headquarters;
    /// Bei Research die Technologie
    unsigned tech = 0;
    /// Bei Input die Nummer der Gruppe (GuideBuilding::recipes)
    unsigned recipe = 0;
    /// Stück je Arbeitsschritt oder insgesamt, in Hundertsteln
    unsigned amount = 100;
};

/// Was einem Spieler fehlt: eine Ware oder eine Warengruppe, die ein Abnehmer gleich gern nimmt. Beispiel: Eine
/// Baustelle nimmt jedes Basic Building Material. Dann fehlt nicht PineLog und BirchLog und Adobe, sondern einmal Basic
/// Building Material
struct WareNeed
{
    std::vector<GoodType> wares;
    std::string title;
    /// Bedarf und Angebot der nächsten 10 Minuten in Hundertsteln
    Amount demand = 0, supply = 0;
    /// Schon angefragt, aber nichts davon im Lager oder unterwegs dorthin, in Hundertsteln
    Amount waiting = 0;
    /// Bedarf ÷ Angebot in Tausendsteln
    unsigned scarcity = MIN_SCARCITY;
    /// In den Lagern
    unsigned stock = 0;
};

/// Waren, die ein Eingang, eine Baustelle oder ein Werkzeugplatz gleich gern nimmt, z. B. "Fibers" (F-247, Nutzer
/// 2026-12-27). Eine Ware kann zu mehreren gehören: Reed zu Fibers und zu Basic Roof Material
struct WareGroup
{
    std::string title;
    std::vector<GoodType> wares;
};

/// Alle Waren einer Gruppe zusammen
struct WareGroupValues
{
    unsigned stock = 0;
    /// Summe der Warenzahlen (WareDistribution::GetNumber) in Hundertsteln
    Amount free = 0;
    /// Wert eines Stücks der wertvollsten
    Worth worth = 0;
    /// Bedarf ÷ Angebot der ganzen Gruppe in Tausendsteln
    unsigned scarcity = MIN_SCARCITY;
    /// Die Ware, von der am meisten im Lager liegt
    GoodType mostStocked = GoodType::Nothing;
};

class WareGuide
{
public:
    explicit WareGuide(const GameWorldBase& world);

    /// Alle Waren des Spiels, die jemand herstellt, nach Kategorie und Name sortiert
    const std::vector<GoodType>& GetWares() const { return wares_; }
    /// Alle Gebäude, die es im Spiel gibt (ohne Hauptquartier), nach Name sortiert
    const std::vector<BuildingType>& GetBuildings() const { return buildings_; }

    /// Hauptkategorie: unter dieser Überschrift steht die Ware
    WareCategory GetCategory(GoodType good) const { return categories_[good]; }
    /// Die Ware gehört zur Kategorie. Eine Ware kann zu mehreren gehören: PineLog ist Rohstoff und Baumaterial
    bool IsIn(GoodType good, WareCategory category) const { return (categoryMask_[good] >> unsigned(category)) & 1u; }
    /// Die Suche trifft den Namen, den Bezeichner, einen Tag oder die Kategorie der Ware
    bool Matches(GoodType good, const std::string& search) const;
    /// Die Suche trifft den Namen des Gebäudes oder eins seiner Produkte
    bool Matches(BuildingType bld, const std::string& search) const;

    /// Name einer Warengruppe: eine Ware ihr Name, sonst der Tag, der genau diese Waren trifft (z. B. "Fibers")
    std::string GetGroupTitle(std::vector<GoodType> wares) const;

    /// Alle Gruppen mit mindestens zwei Waren, nach Name sortiert
    const std::vector<WareGroup>& GetGroups() const { return groups_; }
    bool IsInGroup(GoodType good) const;
    /// Gruppen (Nummern in GetGroups), zu denen mindestens eine dieser Waren gehört
    std::vector<unsigned> FindGroupsOf(const std::vector<GoodType>& wares) const;
    /// Nachfrager der Gruppe zusammen, oder was von ihr am wenigsten fehlt: 20 CopperAxe im Lager heißt, dass Axe
    /// niemandem fehlt, auch wenn es keine IronAxe gibt
    WareGroupValues CalcGroupValues(const GamePlayer& player, unsigned group) const;
    /// Für Tooltips: was von jeder Ware im Lager liegt, die meisten zuerst, je Zeile eine
    std::string DescribeGroup(const GamePlayer& player, unsigned group) const;

    const GuideBuilding& GetBuilding(BuildingType bld) const { return guide_[bld]; }
    /// Gebäude und Gruppen, die die Ware herstellen
    const std::vector<GuideUse>& GetProducers(GoodType good) const { return producers_[good]; }
    const std::vector<GuideUse>& GetConsumers(GoodType good) const { return consumers_[good]; }

    /// Kurze Beschreibung in einer Zeile, z. B. "1 Grain + 0.5 Water -> 1 Bread"
    static std::string DescribeRecipe(const GuideRecipe& recipe);
    /// Alles über das Gebäude in Textzeilen (für Tooltips): Kosten, Eingänge und Produkte
    std::string DescribeBuilding(BuildingType bld) const;
    /// Kurz in einer Zeile ohne Mengen, was es über alle Gruppen braucht und herstellt, z. B. "Grain, Water > Bread"
    std::string DescribeShort(BuildingType bld) const;

    /// Was dem Spieler fehlt, das Dringendste zuerst: Worauf schon jemand wartet, steht vorn, danach zählt Bedarf ÷
    /// Angebot. Nur Einträge, auf die jemand wartet oder deren Bedarf höher ist als das Angebot
    std::vector<WareNeed> FindNeeds(const GamePlayer& player) const;
    /// Wonach sich der Wert der Ware richtet: Bedarf und Angebot jeder Gruppe, zu der sie gehört, die knappste zuerst.
    /// Beispiel Cobblestones: Basic Building Material x1.9, Stones x0.56
    std::vector<WareNeed> FindDemandsOf(const GamePlayer& player, GoodType good) const;

private:
    void FindCategories(const GameWorldBase& world);
    void DescribeBuildings(const GameWorldBase& world);
    void FindUses(const GameWorldBase& world);
    void FindGroups(const GameWorldBase& world);
    std::string DescribeSource(const civai::Source& source) const;

    std::vector<GoodType> wares_;
    std::vector<BuildingType> buildings_;
    helpers::EnumArray<WareCategory, GoodType> categories_{};
    helpers::EnumArray<uint16_t, GoodType> categoryMask_{};
    helpers::EnumArray<GuideBuilding, BuildingType> guide_;
    helpers::EnumArray<std::vector<GuideUse>, GoodType> producers_, consumers_;
    /// Text je Ware und Gebäude, in dem die Suche sucht
    helpers::EnumArray<std::string, GoodType> wareSearchText_;
    helpers::EnumArray<std::string, BuildingType> buildingSearchText_;
    mutable std::map<std::vector<GoodType>, std::string> groupTitles_;
    std::vector<WareGroup> groups_;
    /// Bedarf je Name einer Gruppe, gerechnet für diesen Spieler in diesem Abschnitt des Spiels
    /// (DISTRIBUTION_INTERVAL), damit nicht jede Zeile neu rechnet
    struct GroupScarcities
    {
        unsigned player = 0, interval = 0;
        std::map<std::string, unsigned> values;
    };
    mutable std::optional<GroupScarcities> groupScarcities_;
};

} // namespace civ

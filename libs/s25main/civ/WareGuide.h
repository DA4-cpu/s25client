// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/EconomyForecast.h"
#include "civ/Population.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <map>
#include <memory>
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
/// Ganze Stück aus Hundertsteln, abgerundet: 13,5 übrig sind 13, 13,5 fehlend (-1350) sind -14. Überall gleich, damit
/// die Warenleiste und die Fenster dieselbe Zahl zeigen
int64_t toWholePieces(Amount amount);
/// Bedarf ÷ Angebot als Faktor: 4000 wird "x4.0", 130 "x0.13"
std::string formatScarcity(unsigned scarcity);
/// Ein Wert in Arbeitsminuten mit einer Stelle nach dem Komma, z. B. "5.3", unter 1 mit zwei
std::string formatWorth(Worth worth);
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
    /// Wer hier arbeitet, mit dem Stand (T100, F-288): „1 Tribesfolk (worker), up to 2 porters“. Leer: niemand. Bezahlt
    /// wird damit nichts
    std::string people;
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
    /// Bedarf ÷ Angebot in Tausendsteln: das Mittel der letzten Minute, wie überall in den Fenstern
    unsigned scarcity = MIN_SCARCITY;
    /// In den Lagern
    unsigned stock = 0;
    /// Die Gruppe (Nummer in WareGuide::GetGroups)
    std::optional<unsigned> group;
};

/// Waren, die ein Eingang, eine Baustelle oder ein Werkzeugplatz gleich gern nimmt, z. B. "Fibers" (F-247, Nutzer
/// 2026-12-27). Eine Ware kann zu mehreren gehören: Reed zu Fibers und zu Basic Roof Material
struct WareGroup
{
    std::string title;
    std::vector<GoodType> wares;
    /// Nummer in DistributionData::groups
    unsigned idx = 0;
};

/// Was alle fehlenden Stück zusammen wert sind: Preis mal fehlende Menge (in Hundertsteln)
inline Worth calcShortage(const Worth worth, const Amount missing)
{
    return missing > 0 ? worth * missing / AMOUNT_UNIT : 0;
}
/// Kurz für schmale Spalten: ab 100 ohne Nachkommastelle, "-" wenn nichts fehlt
std::string formatShortage(Worth shortage);

/// Die Zahlen einer Ware oder einer Warengruppe, die der Spieler sieht. Alle Fenster und die Warenleiste nehmen sie von
/// hier (WareGuide::CalcValues), damit überall dieselben stehen (Nutzer 2026-12-27: Mit „Tags“ standen Arrows auf x10,
/// ohne auf x2.6)
struct WareNumbers
{
    /// Alles, was dem Spieler gehört, auch unterwegs und in den Gebäuden
    unsigned stock = 0;
    /// Davon in den Lagern: Nur das kann jemand bekommen, der etwas anfragt
    unsigned inWarehouses = 0;
    /// Übrig nach allen Anfragen in Hundertsteln. Negativ: So viele fehlen jetzt (WareDistribution::GetNumber,
    /// GetGroupNumber)
    Amount free = 0;
    /// Wert eines Stücks, bei einer Gruppe der billigsten Ware, die der Spieler gezielt herstellen kann
    /// (WareValues::GetGroupWorth): Wer jede davon nimmt, gibt für keine mehr
    Worth worth = 0;
    /// So viele Stück fehlen in den nächsten 10 Minuten (Bedarf - Angebot), in Hundertsteln. 0: Es ist genug da
    Amount missing = 0;
    /// Was alles wert ist, was fehlt (Nutzer 2026-12-31: „den Preis mit der fehlenden Menge multipliziert“). Je höher,
    /// desto mehr bringt es der Wirtschaft, die Lücke zu schließen. Beispiel: 20 Fibers fehlen, eine ist 1,9 wert: 38
    Worth GetShortage() const { return calcShortage(worth, missing); }
    /// Nur bei einer einzelnen Ware: ihr normaler Preis und woraus er besteht
    Worth normalWorth = 0;
    PriceParts parts;
    /// Bedarf ÷ Angebot in Tausendsteln
    unsigned scarcity = MIN_SCARCITY;
    /// Verbrauch (mindestens so viel wie in den letzten 10 Minuten) und Herstellung der nächsten 10 Minuten in
    /// Hundertsteln
    Amount consumption = 0, production = 0;
    /// Bei einer Gruppe die Ware, von der am meisten da ist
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
    /// Mit „Tags“ steht eine Ware nicht einzeln da, wenn eine ihrer Gruppen genauso sehr fehlt wie sie. Beispiel: Coal
    /// gehört zu Fuel. Braucht der Schmelzer genau Coal (x5) und niemand sonst Fuel (x0.3), steht Coal trotzdem
    /// einzeln da, sonst sähe der Spieler den Mangel nicht (Nutzer 2026-12-27)
    bool IsCoveredByGroup(const GamePlayer& player, GoodType good) const;
    /// Siedler und Betten der nächsten 10 Minuten, nur mit Bevölkerung (usesPopulation)
    const PopulationBalance& GetPopulationBalance(const GamePlayer& player) const;
    /// Was die Gesamtverteilung über den Spieler weiß: Lager, Anfragen, offene Stellen
    const EconomySnapshot& GetSnapshot(const GamePlayer& player) const;
    /// Das erste Wohnhaus im Spiel, für das Symbol des Wohnraums. Nichts: Es gibt keins
    std::optional<BuildingType> GetHouse() const;
    /// Die Gruppe, nach der jemand fragt, der diese Waren gleich gern nimmt. Nichts: eine einzelne Ware
    std::optional<unsigned> FindGroup(const std::vector<GoodType>& wares) const;
    WareNumbers CalcValues(const GamePlayer& player, GoodType good) const;
    WareNumbers CalcGroupValues(const GamePlayer& player, unsigned group) const;
    /// Für Tooltips, je Zahl eine Zeile. Beispiel:
    ///   In stock: 36 (12 in warehouses)
    ///   Missing right now: 14
    ///   Needed: x2.6
    ///   Next 10 min: 30 used, 12 made
    static std::string DescribeNumbers(const WareNumbers& numbers);
    /// Für Tooltips: was die Ware jetzt wert ist, was sie normal kostet und warum. Beispiel:
    ///   Worth now: 2.4
    ///   Normal price: 1.5
    ///   Made of: wares 0.72, work 0.19, building 0.42, way 0.21
    static std::string DescribePrice(const WareNumbers& numbers);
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

    /// Selbstprüfung (Nutzer 2026-12-27: „wie du solche Fehler in Zukunft selbst bemerkst“): Widersprechen sich Zahlen,
    /// die der Spieler sieht? Je Widerspruch ein Satz mit beiden Zahlen, leer: alles passt zusammen. Die Regeln sind so
    /// einfach, wie ein Spieler sie anwenden würde, z. B. „Von einer Gruppe kann nicht mehr fehlen, als jemand von ihr
    /// angefragt hat“. Die Testspiele (extras/ai-battle) prüfen damit jede Minute alle Spieler
    std::vector<std::string> FindContradictions(const GamePlayer& player) const;

private:
    void FindCategories(const GameWorldBase& world);
    void DescribeBuildings(const GameWorldBase& world);
    void FindUses(const GameWorldBase& world);
    void FindGroups(const GameWorldBase& world);
    std::string DescribeSource(const civai::Source& source) const;

    const DistributionData& data_;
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

    /// Die Rechnung der Gesamtverteilung (WareDistribution::Update) noch einmal, nur zum Anzeigen: Prognose und Status
    /// jeder Gruppe (DistributionData::groups). Sie gilt, bis die Gesamtverteilung dieses Spielers wieder rechnet,
    /// damit alle Zahlen aus demselben Augenblick sind und nicht jede Zeile eines Fensters neu rechnet
    struct Calculation
    {
        unsigned player = 0, numUpdates = 0;
        EconomySnapshot snapshot;
        std::unique_ptr<EconomyForecast> forecast;
        std::vector<ForecastStatus> groups;
        PopulationBalance balance;
        /// Was in den nächsten 10 Minuten fehlt, je Ware und je Gruppe (WareNumbers::missing)
        helpers::EnumArray<Amount, GoodType> missing{};
        std::vector<Amount> groupMissing;
    };
    /// Rechnet missing und groupMissing
    void FindMissing(const GamePlayer& player, Calculation& calculation) const;
    const Calculation& GetCalculation(const GamePlayer& player) const;
    /// Bedarf und Angebot jeder Ware und Gruppe, nach der gerade jemand fragt, ohne Titel
    std::vector<WareNeed> FindDemands(const GamePlayer& player) const;
    mutable std::optional<Calculation> calculation_;
};

} // namespace civ

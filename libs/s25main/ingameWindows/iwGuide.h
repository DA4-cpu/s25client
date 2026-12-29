// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include "gameTypes/BuildingCount.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace civ {
struct GuideAmount;
struct GuideRecipe;
struct WareNumbers;
} // namespace civ

/// Das Fragezeichen in den Fenstern der Gebäude: im Zivilisationsmodus die Seite des Gebäudes im Nachschlagefenster,
/// sonst die Beschreibung aus dem Originalspiel
void showBuildingHelp(const GameWorldViewer& gwv, BuildingType bld);

/// Nachschlagefenster „Wares and buildings“ (Nutzer 2026-12-25): links alle Gebäude, alle Waren oder alle Warengruppen
/// („Tags“) mit Suche und Filter, rechts die Seite des gewählten Eintrags.
/// Gebäude: nur die reinen Infos, also Baukosten, Eingänge, Produkte, Werkzeugplätze und Arbeitsdauer.
/// Ware: wer sie herstellt und wer sie braucht. Jeder Name auf einer Seite führt mit einem Klick auf seine Seite.
/// Warengruppe (Nutzer 2026-12-27): alle ihre Waren mit Bestand und Bedarf und alle, die eine davon nehmen. Beispiel
/// Fibers: Reed, Cotton, Wool ..., und die Spinning Mill nimmt jede davon.
/// Es ersetzt die Beschreibung hinter dem Fragezeichen der Gebäudefenster.
/// Schmale Fassung: die Liste oben, die Seite darunter, so hoch wie nötig
class iwGuide final : public iwFlat
{
public:
    /// Eine Warengruppe (Nummer in civ::WareGuide::GetGroups)
    struct GroupEntry
    {
        unsigned group = 0;
        bool operator==(const GroupEntry& rhs) const { return group == rhs.group; }
        bool operator!=(const GroupEntry& rhs) const { return !(*this == rhs); }
    };
    /// Was die Seite zeigt
    using Entry = std::variant<BuildingType, GoodType, GroupEntry>;
    /// Was die Liste zeigt
    enum class Tab : uint8_t
    {
        Buildings,
        Wares,
        Tags
    };

    iwGuide(const GameWorldViewer& gwv, const Entry& entry);

    /// Neues Fenster mit der zuletzt gezeigten Seite
    static std::unique_ptr<iwGuide> Create(const GameWorldViewer& gwv);
    /// Öffnet das Fenster mit dieser Seite. Ist es schon offen, wechselt es nur die Seite
    static void Open(const GameWorldViewer& gwv, const Entry& entry);
    /// Dasselbe mit der zuletzt gezeigten Seite, ein offenes Fenster wird geschlossen (Taste G)
    static void Toggle(const GameWorldViewer& gwv);

    void ShowEntry(const Entry& entry);
    const Entry& GetEntry() const { return entry_; }
    /// Texte der Seite, je Zeile die Stücke hintereinander
    std::vector<std::string> GetPageTexts() const;
    /// Einträge der Liste links (für Tests)
    unsigned GetNumListEntries() const;

private:
    /// Stück einer Zeile: Symbol, Text oder beides, mit Ziel des Klicks
    struct Segment
    {
        std::string text;
        unsigned color;
        std::optional<Entry> icon = std::nullopt;
        std::optional<Entry> link = std::nullopt;
        /// Kleiner Pfeil statt Symbol und Text
        bool isArrow = false;
        /// Beginnt an dieser Stelle der Zeile (0: direkt hinter dem Stück davor)
        unsigned x = 0;
        unsigned width = 0;
    };
    struct Line
    {
        bool isHeading = false;
        std::vector<Segment> segments;
    };
    struct ListRow
    {
        std::string heading;
        std::optional<Entry> entry;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawContent() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void SetTab(Tab tab);
    void UpdateList();
    /// Der Eintrag hat sich geändert: Liste und Seite zeigen ihn
    void UpdatePage();
    /// Schreibt die Zeilen der Seite, umgebrochen auf die Breite der Liste
    void MakeLines();
    /// Knopf, der die Ware an die Warenleiste anheftet
    void UpdatePinButton();
    void DrawIcon(const Entry& icon, const Rect& area, bool dim = false) const;
    void OnShownPlayerChanged() override;
    std::string GetTitleOf(const Entry& entry) const;
    /// Der Spieler darf das Gebäude noch nicht bauen
    bool IsLocked(BuildingType bld) const;

    /// Bausteine der Seite
    void AddHeading(const std::string& title);
    /// Hängt ein Stück an die letzte Zeile, bei zu wenig Platz an eine neue, eingerückt um indent
    void AddSegment(Segment segment, unsigned indent);
    void NewLine(unsigned indent = 0);
    void AddText(const std::string& text, unsigned color, unsigned indent);
    void AddWare(GoodType good, unsigned indent);
    void AddBuildingLink(BuildingType bld, unsigned indent);
    /// Menge und Ware, bei einer Warengruppe darunter alle Waren, die passen
    void AddAmount(const civ::GuideAmount& amount, unsigned indent);
    /// Eingänge -> Produkte in einer Zeile
    void AddRecipe(const civ::GuideRecipe& recipe, unsigned indent);
    /// Je Warengruppe, die auf der Seite vorkommt, alle Waren, die passen
    void AddGroups(BuildingType bld);
    void MakeBuildingPage(BuildingType bld);
    void MakeWarePage(GoodType good);
    void MakeGroupPage(unsigned group);
    /// Bestand, was frei ist oder fehlt, Bedarf, Verbrauch und Herstellung, je Zeile eine Zahl
    void AddNumbers(const civ::WareNumbers& numbers);
    /// So viele hat der Spieler, oder das Gebäude ist noch nicht erforscht
    void AddBuildingState(BuildingType bld);
    /// Eine Zeile je Bedürfnis der Siedler, das diese Ware erfüllt. Gibt zurück, ob es eins gibt
    bool AddNeeds(const std::vector<GoodType>& wares);
    /// Wer Futter oder Treibstoff dieser Arten braucht (Nummern in Content::GetFuelKinds). Gibt zurück, ob es jemanden
    /// gibt
    bool AddFuelUsers(const std::vector<unsigned>& kinds);
    /// Gebäude, die eine Warengruppe oder Ware als Eingang nehmen: was sie daraus machen
    void AddOutputs(const civ::GuideRecipe& recipe);
    /// Wie viele Stück eine Person auf einmal trägt, ohne und mit jedem Transportmittel (T85)
    void AddTransport(GoodType good);
    /// Werte eines Werkzeugs und aller Werkzeuge, die in dieselben Plätze passen, das nützlichste zuerst (T93, Nutzer
    /// 2026-12-26)
    void AddToolValues(GoodType good);
    /// Die Werte eines Werkzeugs einzeln, z. B. "+30% speed", "+0.30 output", "lasts 200 work steps"
    std::vector<std::string> GetToolValues(GoodType tool) const;
    /// Futter oder Treibstoff, den dieses Transportmittel oder Werkzeug verbraucht
    void AddFuel(GoodType good);

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    Entry entry_;
    std::vector<Entry> history_;
    Tab tab_ = Tab::Buildings;
    unsigned filter_ = 0;
    std::vector<ListRow> listRows_;
    /// Zahl der eigenen Gebäude je Typ, vor jedem Zeichnen neu
    BuildingCount buildingNums_;
    std::vector<Line> lines_;
    /// Kopf der Seite im Inhalt des Fensters
    DrawPoint pageHeadPos_ = DrawPoint(0, 0);
    unsigned pageWidth_ = 0;
    unsigned lineIndent_ = 0;
    /// Zeit, als die Zahlen der Seite zuletzt gelesen wurden
    unsigned lastUpdate_ = 0;
};

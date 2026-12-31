// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/WareGuide.h"
#include "civ/WareValues.h"
#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;

/// Gesamtverteilung (Nutzer 2026-12-25: „super unübersichtlich“, deshalb neu): eine Zeile je Ware, die ein Gebäude der
/// Spieldaten herstellt. Links die Kategorien, oben Suche und Filter nach Zustand, ein Klick auf eine
/// Spaltenüberschrift sortiert.
/// Spalten: Ware, Bestand, was frei ist oder fehlt, Preis, Bedarf ÷ Angebot der nächsten 10 Minuten als Faktor (F-204;
/// Balken verschieben: von Hand), Preis mal fehlende Menge („Shortage“, Nutzer 2026-12-31: „damit ich weiß, was am
/// meisten für die Wirtschaft bringt“), automatisch oder von Hand, Bestellungen, Zustand (anhalten automatisch oder vom
/// Spieler).
/// Siedler, Wohnraum, Soldaten und Bauplätze stehen mit denselben Spalten unter den Waren (Nutzer 2026-12-27:
/// „vergleichbar mit Waren und diese auch in allen Waren anzeigen“), dazu die eigene Kategorie „Land and people“.
/// Schmale Fassung: Ware, Bestand, Bedarf und ein Zeichen für die Produktion. Ein Klick auf eine Ware zeigt unten alles
/// Übrige mit den Knöpfen dazu, der Mauszeiger zeigt es als Tooltip
class iwWareDistribution final : public iwFlat
{
public:
    iwWareDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory);

    /// Filter nach Zustand
    enum class Filter : uint8_t
    {
        /// Der Spieler hat sie, oder eins seiner Gebäude kann sie herstellen
        Available,
        All,
        /// Mindestens doppelt so viel Bedarf wie Angebot
        Needed,
        Surplus,
        /// Vom Spieler eingestellt oder bestellt
        SetByPlayer,
        /// Kein Gebäude des Spielers kann sie herstellen
        NotMade
    };
    static constexpr unsigned NUM_FILTERS = 6;
    /// Spalten, nach denen sortiert werden kann
    enum class Column : uint8_t
    {
        Name,
        Stock,
        Free,
        Worth,
        Need,
        /// Preis mal fehlende Menge
        Shortage
    };
    static constexpr unsigned NUM_SORT_COLUMNS = 6;

    /// Waren in der Reihenfolge der Liste
    std::vector<GoodType> GetShownWares() const;
    /// Mit „Group by tag“ (T92, Nutzer 2026-12-26): Namen der Warengruppen in der Liste
    std::vector<std::string> GetShownGroups() const;
    /// Wie ein Klick auf die Zeile der Gruppe: zeigt ihre Waren einzeln darunter oder blendet sie wieder aus
    void ToggleGroup(const std::string& title);
    /// Texte der Zeilen von Siedlern, Betten, Soldaten und Bauplätzen in der Liste (für Tests)
    std::vector<std::string> GetSpecialTexts() const;
    void SetFilter(Filter filter);
    void SortBy(Column column);
    /// Für Tests: wie ein Klick des Spielers in die Zeile der Ware
    void SetNeedByPlayer(GoodType good, unsigned scarcity);
    void ToggleNeedMode(GoodType good);
    void NextStopMode(GoodType good);
    void ChangeOrders(GoodType good, int change);
    /// Bestellt mehr oder weniger Soldaten (T100, F-287)
    void ChangeSoldierOrders(int change);
    /// Texte der Zeile: Bestand, frei, Wert, Bedarf, Preis mal fehlende Menge, Zustand
    struct RowTexts
    {
        std::string stock, free, worth, need, shortage, mode, orders, state;
        /// Dasselbe wie state in ganzen Worten, für Tooltips
        std::string stateText;
        unsigned stateColor = 0;
    };
    RowTexts GetRowTexts(GoodType good) const;
    /// Tooltip der Spalte „Needed“: wofür die Ware gebraucht wird, je Zeile eine Gruppe mit ihrem Bedarf
    std::string GetNeedTooltip(GoodType good) const;
    /// Ware, zu der die schmale Fassung unten die Einzelheiten zeigt. Nothing: keine
    void SelectWare(GoodType good);
    GoodType GetSelectedWare() const { return selected_; }
    /// Dasselbe für die Zeile der Soldaten: Unten lassen sie sich bestellen
    void SelectSoldiers(bool select);

private:
    /// Zeile ohne Ware: Siedler, Bett, Soldat, Bauplatz
    enum class Special : uint8_t
    {
        Settler,
        Bed,
        Soldier,
        PlaceSmall,
        PlaceMedium,
        PlaceLarge,
        PlaceMine
    };
    static constexpr unsigned NUM_SPECIALS = 7;
    /// Dieselben Zahlen wie bei einer Ware
    struct SpecialValues
    {
        std::string title;
        /// Alle, die es gibt, und was davon übrig ist. Negativ: So viele fehlen jetzt
        int64_t stock = 0, free = 0;
        civ::Worth worth = 0;
        unsigned scarcity = 0;
        /// So viele fehlen in den nächsten 10 Minuten, in Hundertsteln
        civ::Amount missing = 0;
        civ::Worth GetShortage() const { return civ::calcShortage(worth, missing); }
        /// Was dazukommt, statt der Spalte „Production“. comes: Es kommt etwas dazu
        std::string production;
        bool comes = false;
        std::string tooltip;
    };
    struct Row
    {
        std::string heading;
        GoodType good = GoodType::Nothing;
        std::optional<Special> special = std::nullopt;
        /// Warengruppe (Nummer in civ::WareGuide::GetGroups)
        std::optional<unsigned> group = std::nullopt;
        /// Ware einer aufgeklappten Gruppe: eingerückt
        bool isInGroup = false;
    };

    /// Spalten einer Zeile. Breite 0: In dieser Fassung gibt es sie nicht
    struct Columns
    {
        flat::Column icon, name, stock, free, worth, need, shortage, mode, orderMinus, orders, orderPlus, state;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    /// Hinter den Knöpfen: die Einzelheiten der gewählten Ware
    void DrawBackground() override;
    void OnShownPlayerChanged() override;
    /// Alle Einzelheiten der Ware für den Tooltip der schmalen Fassung
    std::string GetWareTooltip(GoodType good) const;
    std::string GetStateTooltip(GoodType good) const;
    /// Zeichen für die Produktion: läuft, steht, von wem festgelegt
    void DrawStateSign(GoodType good, const Rect& area, bool isHovered) const;

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    SpecialValues GetSpecialValues(Special special) const;
    /// In dieser Partie gibt es sie, und Suche, Kategorie und Filter passen
    bool IsShown(Special special) const;
    void DrawSpecialRow(const Row& row, const Rect& area, const std::optional<DrawPoint>& mousePos) const;
    /// Soldaten bestellen gibt es nur mit Bevölkerung
    bool CanOrderSoldiers() const;
    /// Worauf die bestellten Soldaten warten, und was für sie mitbestellt ist
    std::string DescribeSoldierOrders() const;
    /// Knöpfe und Zahl der Bestellung in einer Zeile der breiten Fassung
    void DrawOrders(const Rect& area, unsigned orders, const std::optional<DrawPoint>& mousePos) const;
    bool HasDetails() const { return selected_ != GoodType::Nothing || areSoldiersSelected_; }
    void DrawNeedBar(const Rect& area, unsigned scarcity, const std::string& text) const;
    void DrawShortage(const Rect& area, const std::string& text) const;
    /// Der Spieler kann nur seine eigenen Waren einstellen
    bool IsEditable() const;
    void DrawGroupRow(unsigned group, const Rect& area, bool isHovered) const;
    void ToggleGroup(unsigned group);
    bool IsShown(GoodType good) const;
    void UpdateRows();
    /// Send the setting of the ware
    void SendSetting(GoodType good, bool autoValue, uint16_t manualScarcity, bool autoPause, bool paused);

    const GameWorldViewer& gwv_;
    GameCommandFactory& gcFactory_;
    std::shared_ptr<const civ::WareGuide> guide_;
    /// Alle Waren der Gesamtverteilung
    std::vector<GoodType> wares_;
    /// 0: alle, dann die Kategorien (ohne Wissensmedien), zuletzt „Land and people“
    unsigned category_ = 0;
    Filter filter_ = Filter::Available;
    Column sortColumn_ = Column::Name;
    bool sortDescending_ = false;
    std::vector<Row> rows_;
    std::vector<unsigned> expandedGroups_;
    Columns columns_;
    GoodType selected_ = GoodType::Nothing;
    /// Unten stehen die Soldaten statt einer Ware
    bool areSoldiersSelected_ = false;
    /// Fläche der Einzelheiten im Inhalt des Fensters
    std::optional<Rect> detailArea_;
    unsigned lastUpdate_ = 0;
    /// Der letzte Tooltip der Spalte „Needed“, damit er nicht bei jeder Mausbewegung neu gerechnet wird
    struct NeedTooltip
    {
        GoodType good = GoodType::Nothing;
        unsigned player = 0, gf = 0;
        std::string text;
    };
    mutable NeedTooltip needTooltip_;
    bool isReplay_;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "civ/WareGuide.h"
#include "controls/ctrlBaseTooltip.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldViewer;

/// Warenleiste am oberen Rand des Spiels (Nutzer 2026-12-25). Ein Filter bestimmt, was sie zeigt: was am meisten fehlt,
/// was am reichlichsten da ist, eine Kategorie oder die Waren, die der Spieler angeheftet hat.
/// Je Ware: Symbol, Name, Bestand, dazu rot, wie viele fehlen. Die Farbe des Strichs darunter zeigt Bedarf ÷ Angebot.
/// Knopf „Tags“ (T92, Nutzer 2026-12-26): Waren, die jemand gleich gern nimmt, stehen als eine Zelle da, z. B.
/// „Fibers“. Sortieren wie im Fenster „Ware distribution“. Je mehr Waren, desto kleiner die Zellen, damit möglichst
/// viele auf einmal zu sehen sind (Nutzer 2026-12-25): erst groß, dann in zwei Reihen mit Namen, zuletzt in zwei Reihen
/// nur mit Symbol und Bestand. Passt auch das nicht: Mausrad oder die Pfeile. Klick auf eine Ware oder Gruppe: ihre
/// Seite im Nachschlagefenster. Hat der Spieler in einem Fenster einen anderen Spieler gewählt, zeigt sie dessen Waren
class ctrlWareBar : public Window, public ctrlBaseTooltip
{
public:
    static constexpr unsigned HEIGHT = 38;

    ctrlWareBar(Window* parent, unsigned id, const DrawPoint& pos, unsigned width, const GameWorldViewer& gwv);

    /// Ein Filter der Leiste: Schlüssel für die Einstellungen, Name und Erklärung
    struct Filter
    {
        std::string key, title, tooltip;
    };
    static const std::vector<Filter>& GetFilters();
    /// Gewählter Filter (Nummer in GetFilters), aus den Einstellungen des Spielers
    static unsigned GetFilter();
    static void SetFilter(unsigned filter);

    /// Reihenfolge der Waren. Auto: die des Filters, z. B. das Dringendste zuerst
    enum class Sorting : unsigned
    {
        Auto,
        Name,
        Stock,
        Free,
        Worth,
        Need,
        /// Preis mal fehlende Menge. Die Zellen zeigen dann diese Zahl statt der fehlenden Stück
        Shortage
    };
    static constexpr unsigned NUM_SORTINGS = 7;
    static const std::vector<Filter>& GetSortings();
    static Sorting GetSorting();
    static bool IsSortDescending();
    /// Dieselbe noch einmal: umgekehrt. Zahlen fangen mit der höchsten an, „Free“ mit dem, was am meisten fehlt
    static void SortBy(Sorting sorting);
    static void ReverseSorting();

    /// Vom Spieler angeheftete Waren (Filter „My selection“), aus den Einstellungen
    static bool IsPinned(GoodType good);
    static void TogglePinned(GoodType good);

    /// Eine Zelle: eine Ware oder eine Warengruppe, die ein Abnehmer gleich gern nimmt
    struct Cell
    {
        std::vector<GoodType> wares;
        /// Nummer der Gruppe in WareGuide::GetGroups. Nichts: eine einzelne Ware
        std::optional<unsigned> group;
        std::string title;
        unsigned stock = 0;
        /// So viele fehlen jetzt (Stück, aufgerundet), bei jedem Filter dieselbe Zahl. 0: nichts
        unsigned missing = 0;
        unsigned scarcity = 0;
        /// Frei in Hundertsteln, Wert eines Stücks und Wert aller fehlenden (WareNumbers::GetShortage), zum Sortieren
        int64_t free = 0, worth = 0, shortage = 0;
        std::string tooltip;
    };
    const std::vector<Cell>& GetCells() const { return cells_; }
    /// So viele Zellen sind auf einmal zu sehen
    unsigned GetNumVisibleCells() const;
    /// Berechnet die Zellen neu
    void Update();

    bool Msg_LeftDown(const MouseCoords& mc) override;
    bool Msg_LeftUp(const MouseCoords& mc) override;
    bool Msg_WheelUp(const MouseCoords& mc) override;
    bool Msg_WheelDown(const MouseCoords& mc) override;

protected:
    void Draw_() override;

private:
    /// Größe der Zellen
    enum class CellSize : uint8_t
    {
        Large,
        /// Zwei Reihen mit Namen
        Small,
        /// Zwei Reihen ohne Namen
        Tiny
    };
    /// Wählt die Größe nach der Zahl der Zellen
    void ChooseCellSize();
    unsigned GetCellsWidth() const;
    unsigned GetNumRows() const { return cellSize_ == CellSize::Large ? 1u : 2u; }
    void DrawCell(const Cell& cell, const Rect& area) const;
    void SortCells();
    Rect GetFilterRect() const;
    Rect GetSortRect() const;
    /// Rechter Teil des Knopfs für die Sortierung: dreht die Reihenfolge um
    Rect GetReverseRect() const;
    Rect GetGroupRect() const;
    Rect GetArrowRect(bool right) const;
    Rect GetCellRect(unsigned visibleIdx) const;
    std::optional<unsigned> GetCellAt(const Position& pos) const;
    void Scroll(int cells);

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<Cell> cells_;
    CellSize cellSize_ = CellSize::Large;
    unsigned cellWidth_ = 1;
    unsigned first_ = 0;
    unsigned lastFilter_ = 0, lastPlayer_ = 0;
    std::string lastSorting_;
    bool wasGrouped_ = false;
    std::optional<unsigned> lastUpdate_;
};

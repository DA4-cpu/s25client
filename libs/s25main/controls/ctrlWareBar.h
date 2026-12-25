// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "civ/WareGuide.h"
#include "controls/ctrlBaseTooltip.h"
#include "gameTypes/GoodTypes.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldViewer;

/// Warenleiste am oberen Rand des Spiels (Nutzer 2026-12-25). Ein Filter bestimmt, was sie zeigt: was am meisten fehlt,
/// was am reichlichsten da ist, eine Kategorie oder die Waren, die der Spieler angeheftet hat.
/// Je Ware: Symbol, Name, Bestand, dazu rot, wie viele fehlen. Die Farbe des Strichs darunter zeigt Bedarf ÷ Angebot.
/// Passt nicht alles hinein: Mausrad oder die Pfeile. Klick auf eine Ware: ihre Seite im Nachschlagefenster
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

    /// Vom Spieler angeheftete Waren (Filter „My selection“), aus den Einstellungen
    static bool IsPinned(GoodType good);
    static void TogglePinned(GoodType good);

    /// Eine Zelle: eine Ware oder eine Warengruppe, die ein Abnehmer gleich gern nimmt
    struct Cell
    {
        std::vector<GoodType> wares;
        std::string title;
        unsigned stock = 0;
        /// So viele fehlen (Stück, aufgerundet). 0: nichts
        unsigned missing = 0;
        unsigned scarcity = 0;
        std::string tooltip;
    };
    const std::vector<Cell>& GetCells() const { return cells_; }
    /// Berechnet die Zellen neu
    void Update();

    bool Msg_LeftDown(const MouseCoords& mc) override;
    bool Msg_LeftUp(const MouseCoords& mc) override;
    bool Msg_WheelUp(const MouseCoords& mc) override;
    bool Msg_WheelDown(const MouseCoords& mc) override;

protected:
    void Draw_() override;

private:
    unsigned GetNumVisibleCells() const;
    Rect GetFilterRect() const;
    Rect GetArrowRect(bool right) const;
    Rect GetCellRect(unsigned visibleIdx) const;
    std::optional<unsigned> GetCellAt(const Position& pos) const;
    void Scroll(int cells);

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<Cell> cells_;
    unsigned first_ = 0;
    unsigned lastFilter_ = 0;
    std::optional<unsigned> lastUpdate_;
};

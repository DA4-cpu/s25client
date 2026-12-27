// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

class GamePlayer;

/// Inventur des Zivilisationsmodus (Nutzer 2026-12-25): alle Waren mit Symbol, Name und Zahl unter Überschriften, dazu
/// die Kategorien, Suche und Filter. Der Strich neben der Ware zeigt, wie sehr sie fehlt. Ein Klick auf eine Ware
/// öffnet ihre Seite im Nachschlagefenster. „Group by tag“ (T92): Waren, die jemand gleich gern nimmt, sind ein
/// Eintrag, ein Klick darauf zeigt sie einzeln. Breit: drei Waren nebeneinander, links die Kategorien. Schmal: eine
/// Spalte, die Kategorien als Bilder darüber
class iwStock final : public iwFlat
{
public:
    explicit iwStock(const GameWorldViewer& gwv);

    /// Waren und Berufe, die gerade in der Liste stehen
    std::vector<GoodType> GetShownWares() const;
    std::vector<Job> GetShownJobs() const;
    /// Namen der Warengruppen, die gerade in der Liste stehen
    std::vector<std::string> GetShownGroups() const;

private:
    /// Nummer in civ::WareGuide::GetGroups
    struct Group
    {
        unsigned idx;
    };
    using Item = std::variant<GoodType, Job, Group>;
    struct Row
    {
        /// Nicht leer: Überschrift
        std::string heading;
        unsigned sum = 0;
        std::vector<Item> items;
    };

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;

    /// Einträge nebeneinander in einer Zeile der Liste
    unsigned GetNumColumns() const;
    unsigned GetColumnWidth() const;
    unsigned GetNumber(const Item& item) const;
    const Item* GetItemAt(unsigned row, const DrawPoint& pos) const;
    void UpdateRows();

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    /// 0: alle Waren, 1 bis Zahl der Kategorien: diese, danach die Leute
    unsigned category_ = 0;
    bool hideEmpty_ = true;
    bool sortByNumber_ = false;
    /// Warengruppen, deren Waren einzeln darunter stehen
    std::vector<unsigned> expandedGroups_;
    std::vector<Row> rows_;
    unsigned lastUpdate_ = 0;
};

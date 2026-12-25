// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

class GamePlayer;

/// Inventur des Zivilisationsmodus (Nutzer 2026-12-25): alle Waren mit Symbol, Name und Zahl unter Überschriften, links
/// die Kategorien, oben Suche und Filter. Der Strich neben der Ware zeigt, wie sehr sie fehlt. Ein Klick auf eine Ware
/// öffnet ihre Seite im Nachschlagefenster
class iwStock final : public iwFlat
{
public:
    explicit iwStock(const GameWorldViewer& gwv);

    /// Waren und Berufe, die gerade in der Liste stehen
    std::vector<GoodType> GetShownWares() const;
    std::vector<Job> GetShownJobs() const;

private:
    using Item = std::variant<GoodType, Job>;
    /// Einträge nebeneinander in einer Zeile
    static constexpr unsigned NUM_COLUMNS = 3;
    struct Row
    {
        /// Nicht leer: Überschrift
        std::string heading;
        unsigned sum = 0;
        std::array<std::optional<Item>, NUM_COLUMNS> items;
    };

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    unsigned GetNumber(const Item& item) const;
    const Item* GetItemAt(unsigned row, const DrawPoint& pos) const;
    void UpdateRows();

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    /// 0: alle Waren, 1 bis Zahl der Kategorien: diese, danach die Leute
    unsigned category_ = 0;
    bool hideEmpty_ = true;
    bool sortByNumber_ = false;
    std::vector<Row> rows_;
    unsigned lastUpdate_ = 0;
};

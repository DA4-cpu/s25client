// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>
#include <string>
#include <vector>

class GameWorldView;

/// Übersicht der Bevölkerung (T18 „Wohnhäuser“, Konzept Abschnitt 12): je Bedürfnis eine Zeile, je Stand eine Spalte,
/// darunter Siedler, Betten, Soldaten und die Behausungen, denen am meisten fehlt. Klick auf eine Behausung: hin
class iwPopulation final : public iwFlat
{
public:
    explicit iwPopulation(GameWorldView& gwv);

    /// Texte der Zeilen (für Tests)
    std::vector<std::string> GetTexts() const;

private:
    struct Cell
    {
        std::string text;
        /// Balken in Prozent. Nichts: nur Text
        std::optional<unsigned> percent;
    };
    struct Row
    {
        std::string text;
        bool isHeading = false;
        GoodType good = GoodType::Nothing;
        /// Je Stand und für alle, sonst eine über alle Spalten
        std::vector<Cell> cells;
        std::string tooltip;
        /// Klick: dorthin
        MapPoint pos = MapPoint::Invalid();
    };

    void Msg_PaintBefore() override;
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;
    void UpdateRows();

    GameWorldView& gwv_;
    std::vector<Row> rows_;
    unsigned lastUpdate_ = 0;
};

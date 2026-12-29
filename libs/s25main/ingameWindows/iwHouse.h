// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dwellingRows.h"
#include "iwFlat.h"
#include <string>
#include <vector>

class GameCommandFactory;
class GameWorldView;
class nobHouse;

/// Fenster eines Wohnhauses (T18 „Wohnhäuser“): Bewohner und Betten, ein Balken je Bedürfnis, Zufriedenheit und wann
/// der nächste Siedler kommt. Einzelheiten stehen im Tooltip der Zeile
class iwHouse final : public iwFlat
{
public:
    iwHouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobHouse* building);

    /// Texte der Zeilen (für Tests)
    std::vector<std::string> GetTexts() const;

private:
    void Layout(const Extent& size) override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawContent() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    GameWorldView& gwv_;
    GameCommandFactory& gcFactory_;
    nobHouse* const building_;
    std::vector<DwellingRow> rows_;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldView;
class noBuildingSite;

/// Fenster einer Baustelle im Zivilisationsmodus (Nutzer 2026-12-25): je Baustoff eine Zeile mit Namen, wie viel davon
/// geliefert ist und was noch fehlt
class iwConstruction final : public iwFlat
{
public:
    iwConstruction(GameWorldView& gwv, const noBuildingSite* site);

    /// Texte der Zeilen (für Tests)
    std::vector<std::string> GetTexts() const;

private:
    void Layout(const Extent& size) override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void DrawContent() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;
    /// Text hinter dem Balken: was noch fehlt
    std::string GetNote(unsigned row) const;

    GameWorldView& gwv_;
    const noBuildingSite* const site_;
    std::shared_ptr<const civ::WareGuide> guide_;
};

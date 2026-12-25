// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlGroup.h"
#include "controls/ctrlRowList.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameData/NationConsts.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldViewer;
namespace civ {
class WareGuide;
}

/// Baumenü des Zivilisationsmodus (Nutzer 2026-12-25): eine Liste mit Bild, Name und dem, was das Gebäude braucht und
/// herstellt, statt der kleinen Bilder ohne Namen. Dazu eine Suche (Name des Gebäudes, seiner Waren) und Filter.
/// Ein Klick auf eine Zeile baut das Gebäude
class ctrlBuildMenu : public ctrlGroup, public RowListOwner
{
public:
    /// Größe des Menüs
    static constexpr unsigned WIDTH = 440, HEIGHT = 420;

    /// buildings: was hier gebaut werden kann. onBuild: der Spieler hat eins gewählt
    ctrlBuildMenu(Window* parent, unsigned id, const DrawPoint& pos, const GameWorldViewer& gwv,
                  std::vector<BuildingType> buildings, std::function<void(BuildingType)> onBuild);

    enum class Filter : unsigned
    {
        All,
        /// Mindestens eins seiner Produkte fehlt
        Needed,
        Small,
        Medium,
        Large
    };
    static constexpr unsigned NUM_FILTERS = 5;
    void SetFilter(Filter filter);
    void SetSearch(const std::string& search);
    const std::vector<BuildingType>& GetShown() const { return shown_; }

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

private:
    void UpdateRows();
    /// Bedarf ÷ Angebot seines Produkts, das am meisten fehlt. Nichts: Es stellt keine Waren her
    std::optional<unsigned> GetScarcity(BuildingType bld) const;

    const GameWorldViewer& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<BuildingType> buildings_, shown_;
    std::function<void(BuildingType)> onBuild_;
    Filter filter_ = Filter::All;
};

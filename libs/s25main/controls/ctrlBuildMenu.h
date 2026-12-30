// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/PlaceSurvey.h"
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

/// Baumenü des Zivilisationsmodus (Nutzer 2026-12-25): alle Gebäude auf einen Blick, jedes mit Bild und Name, in vier
/// Spalten von oben nach unten nach dem Alphabet. Was es kostet, braucht und herstellt, zeigt der Tooltip. Rechts in
/// der Zeile steht, was das Gebäude an diesem Bauplatz vorfände (civ::PlaceSurvey, T91), z. B. "23 fields", rot, wenn
/// der Platz nicht taugt, gelb, wenn nur das Saatgut fehlt. Die Einzelheiten nennt der Tooltip. Suche (Name des
/// Gebäudes, seiner Waren) und Filter blenden nichts aus, sie heben hervor, was passt: Jedes Gebäude bleibt an seinem
/// Platz, damit man es beim nächsten Mal wiederfindet. Ein Klick baut das Gebäude
class ctrlBuildMenu : public ctrlGroup, public RowListOwner
{
public:
    /// So breit, dass neben jedem Namen steht, was das Gebäude hier vorfände, aber nie breiter als der Bildschirm
    static unsigned GetWidth();
    static constexpr unsigned NUM_COLUMNS = 4;

    /// buildings: was hier gebaut werden kann. site: der Bauplatz auf der Karte (nichts: ohne Angaben zum Umkreis).
    /// onBuild: der Spieler hat eins gewählt
    ctrlBuildMenu(Window* parent, unsigned id, const DrawPoint& pos, const GameWorldViewer& gwv,
                  std::vector<BuildingType> buildings, std::optional<MapPoint> site,
                  std::function<void(BuildingType)> onBuild);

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
    /// Alle Gebäude, die zu Suche und Filter passen
    std::vector<BuildingType> GetShown() const;
    /// Gebäude in dieser Zeile und Spalte
    std::optional<BuildingType> GetBuildingAt(unsigned row, unsigned column) const;
    /// Was das Gebäude an diesem Bauplatz vorfände. Nichts: Es braucht nichts aus dem Umkreis
    const std::optional<civ::PlaceReport>& GetPlaceReport(BuildingType bld) const;
    /// Höhe des ganzen Menüs. Es ist so hoch wie nötig, höchstens so hoch wie der Bildschirm
    unsigned GetHeight() const { return height_; }

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

private:
    void UpdateMatches();
    unsigned GetColumnWidth() const;
    std::optional<unsigned> GetIndexAt(unsigned row, const DrawPoint& pos) const;
    /// Bedarf ÷ Angebot seines Produkts, das am meisten fehlt. Nichts: Es stellt keine Waren her
    std::optional<unsigned> CalcScarcity(BuildingType bld) const;

    const unsigned width_;
    const GameWorldViewer& gwv_;
    /// Der Bauplatz, für den das Menü offen ist
    std::optional<MapPoint> site_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<BuildingType> buildings_;
    /// Passt zu Suche und Filter, in der Reihenfolge von buildings_
    std::vector<bool> matches_;
    /// Bedarf ÷ Angebot beim Öffnen des Menüs (CalcScarcity), in derselben Reihenfolge
    std::vector<std::optional<unsigned>> scarcities_;
    /// Beim Öffnen des Menüs (civ::PlaceSurvey), in derselben Reihenfolge
    std::vector<std::optional<civ::PlaceReport>> placeReports_;
    unsigned numRows_ = 1;
    unsigned height_ = 0;
    std::function<void(BuildingType)> onBuild_;
    Filter filter_ = Filter::All;
};

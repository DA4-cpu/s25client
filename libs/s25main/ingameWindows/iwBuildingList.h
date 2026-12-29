// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "gameTypes/BuildingType.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldView;

/// Übersicht der Gebäude im Zivilisationsmodus (Nutzer 2026-12-25): je Art eine Zeile mit Namen, Zahl der Gebäude und
/// Baustellen und ihrer Produktivität, mit Suche und Filter. Sie ersetzt die Fenster „Buildings“ und „Productivity“,
/// die nur Bilder zeigten und mit den Gebäuden aus Lua höher als der Bildschirm waren.
/// Unter der Liste die Summe aller Gebäude und Baustellen (Nutzer 2026-12-27).
/// Ein Klick auf „Go to“ (schmal: der Pfeil am Ende der Zeile) springt zum Gebäude, noch einer zum nächsten
class iwBuildingList final : public iwFlat
{
public:
    explicit iwBuildingList(GameWorldView& gwv);

    enum class Filter : uint8_t
    {
        /// Davon steht eins oder wird gebaut
        Built,
        All,
        /// Arbeitet höchstens halb so viel wie möglich
        Slow
    };
    static constexpr unsigned NUM_FILTERS = 3;
    enum class Column : uint8_t
    {
        Name,
        Number,
        Sites,
        Productivity
    };
    static constexpr unsigned NUM_COLUMNS = 4;
    void SetFilter(Filter filter);
    void SortBy(Column column);
    std::vector<BuildingType> GetShown() const;
    /// Alle Gebäude und alle Baustellen des Spielers ohne das Hauptquartier, unabhängig von Suche und Filter
    unsigned GetTotalNumber() const { return total_.number; }
    unsigned GetTotalSites() const { return total_.sites; }

private:
    struct Row
    {
        BuildingType bld;
        unsigned number = 0, sites = 0;
        /// In Prozent. Nichts: Das Gebäude arbeitet nicht oder es gibt keins
        std::optional<unsigned> productivity = std::nullopt;
        /// Gebäude, die arbeiten sollen. Nur sie zählen für die Produktivität
        unsigned numRunning = 0;
    };

    /// Spalten einer Zeile
    struct Columns
    {
        flat::Column icon, name, number, sites, productivity, go;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void OnShownPlayerChanged() override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    /// Die Zeile mit der Summe
    void DrawContent() override;
    /// Zahl, Baustellen und Produktivität
    void DrawNumbers(const Row& entry, const Rect& area) const;
    void UpdateRows();
    /// Springt zum nächsten Gebäude dieser Art, gibt es keins, zur nächsten Baustelle
    void GoToNext(BuildingType bld);

    GameWorldView& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<Row> rows_;
    Row total_{BuildingType::Headquarters};
    Rect totalArea_;
    Columns columns_;
    Filter filter_ = Filter::Built;
    Column sortColumn_ = Column::Name;
    bool sortDescending_ = false;
    unsigned lastUpdate_ = 0;
    /// Wohin GoToNext zuletzt gesprungen ist
    BuildingType lastBuilding_ = BuildingType::Headquarters;
    unsigned nextIdx_ = 0;
};

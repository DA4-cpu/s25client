// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldView;

/// Übersicht der Bevölkerung (T18 „Wohnhäuser“, neu 2026-12-28 nach dem Wunsch des Nutzers „viel zu breit, Stil
/// anpassen, Verbrauch, Produktion und Bestand zeigen, sortieren“). Aufgebaut wie die Warenverteilung: Suche, Filter,
/// Spalten zum Sortieren, eine schmale und eine breite Fassung.
/// Drei Abschnitte: die Leute (Siedler, Wohnraum, Arbeitslose, offene Stellen ...), je Stand die Bedürfnisse mit
/// Bestand, Verbrauch, Herstellung und Erfüllung, zuletzt alle Behausungen.
/// Klick auf ein Bedürfnis: die Seite seiner Waren im Nachschlagefenster. Klick auf eine Behausung: dorthin
class iwPopulation final : public iwFlat
{
public:
    explicit iwPopulation(GameWorldView& gwv);

    enum class Filter : uint8_t
    {
        All,
        Needs,
        Homes,
        /// Bedürfnisse und Behausungen, denen etwas fehlt
        Missing
    };
    static constexpr unsigned NUM_FILTERS = 4;
    enum class Column : uint8_t
    {
        Name,
        /// Leute: ihre Zahl. Bedürfnis: Bestand in den Lagern. Behausung: Bewohner
        Number,
        Used,
        Made,
        /// Erfüllung oder Zufriedenheit
        Met
    };
    static constexpr unsigned NUM_COLUMNS = 5;
    void SetFilter(Filter filter);
    void SortBy(Column column);

    /// Texte der Zeilen (für Tests)
    std::vector<std::string> GetTexts() const;
    std::vector<std::string> GetTooltips() const;

private:
    struct Row
    {
        std::string text;
        bool isHeading = false;
        /// Symbol: Ware, Gebäude oder Beruf
        GoodType good = GoodType::Nothing;
        std::optional<BuildingType> building = std::nullopt;
        std::optional<Job> job = std::nullopt;
        /// Texte der Spalten und der Balken in Prozent. Nichts: kein Balken
        std::string number, used, made, met;
        std::optional<unsigned> percent = std::nullopt;
        unsigned color = flat::TEXT;
        /// Zum Sortieren
        int64_t numberValue = 0, usedValue = 0, madeValue = 0, metValue = 0;
        std::string tooltip;
        /// Klick: die Waren dieses Bedürfnisses (Nummer in Content::GetNeeds) oder dorthin
        std::optional<unsigned> need = std::nullopt;
        MapPoint pos = MapPoint::Invalid();
    };
    /// Spalten einer Zeile. Breite 0: In dieser Fassung gibt es sie nicht
    struct Columns
    {
        flat::Column icon, name, number, used, made, met;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    void OnShownPlayerChanged() override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void UpdateRows();
    /// Die Zeilen der drei Abschnitte, noch ohne Suche und Sortierung
    std::vector<Row> MakePeople() const;
    std::vector<Row> MakeNeeds(unsigned estate) const;
    std::vector<Row> MakeHomes() const;
    /// Hängt den Abschnitt an: seine Überschrift und die Zeilen, die zur Suche passen, sortiert
    void AddSection(const std::string& title, std::vector<Row> rows, bool isSorted);

    GameWorldView& gwv_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<Row> rows_;
    Columns columns_;
    Filter filter_ = Filter::All;
    /// Zuerst, was am schlechtesten versorgt ist
    Column sortColumn_ = Column::Met;
    bool sortDescending_ = false;
    unsigned lastUpdate_ = 0;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;

/// Fenster der Inputverteilung (civ::InputDistribution, Nutzer 2026-12-24, übersichtlicher seit 2026-12-25).
/// Reiter „Wares“: links die Waren mit mindestens zwei Abnehmern, mit Suche und Kategorie, rechts die Abnehmer der
/// gewählten Ware mit Anteil, Stück in 10 Minuten und Wert. Balken verschieben legt den Anteil von Hand fest (M).
/// Reiter „Knowledge“: welche Art Wissensmedien Werkstätten machen. Reiter „Tool materials“: Vorrang der Materialien.
/// Schmale Fassung: alle Waren mit ihren Abnehmern in einer Liste. Wer nichts bekommt, ist ausgeblendet; ein Klick auf
/// die Ware zeigt auch ihn
class iwInputDistribution final : public iwFlat
{
public:
    iwInputDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory);

    enum class Tab : uint8_t
    {
        Wares,
        Knowledge,
        ToolMaterials
    };
    static constexpr unsigned NUM_TABS = 3;
    enum class Filter : uint8_t
    {
        /// Davon ist in den nächsten 10 Minuten etwas zu verteilen
        InUse,
        All,
        /// Der Spieler hat einen Anteil festgelegt
        SetByPlayer
    };
    static constexpr unsigned NUM_FILTERS = 3;
    void SetFilter(Filter filter);
    void SetTab(Tab tab);
    bool HasTab(Tab tab) const;
    void SelectWare(GoodType good);
    GoodType GetSelectedWare() const { return selected_; }
    /// Zeilen der schmalen Fassung: Waren und Abnehmer
    std::vector<std::string> GetNarrowTexts() const;
    /// Waren in der Liste links
    std::vector<GoodType> GetShownWares() const;
    /// Abnehmer der gewählten Ware. Headquarters: Baustellen
    const std::vector<BuildingType>& GetConsumers() const;
    /// Wie der Spieler: Anteil festlegen, zwischen automatisch und von Hand wechseln, einen Regler stellen
    void SetShare(BuildingType consumer, unsigned percent);
    void ToggleShareMode(BuildingType consumer);
    void SetRegulator(unsigned idx, unsigned value);
    const std::vector<uint8_t>& GetRegulators() const { return regulators_; }

private:
    struct WareEntry
    {
        GoodType good;
        std::vector<BuildingType> consumers;
    };
    struct ListRow
    {
        std::string heading;
        GoodType good = GoodType::Nothing;
    };

    /// Spalten der Abnehmer. Breite 0: In dieser Fassung gibt es sie nicht
    struct Columns
    {
        flat::Column icon, name, share, mode, amount, worth;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawContent() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    /// Zeile der schmalen Fassung: eine Ware oder einer ihrer Abnehmer
    struct ShareRow
    {
        GoodType good;
        std::optional<BuildingType> consumer;
        /// Bei einer Ware: So viele Abnehmer sind ausgeblendet
        unsigned numHidden = 0;
    };
    void UpdateShareRows();
    /// Die schmale Fassung zeigt gerade die Waren mit ihren Abnehmern
    bool ShowsShareRows() const { return IsNarrow() && tab_ == Tab::Wares; }
    void DrawConsumer(GoodType good, BuildingType consumer, const Rect& area,
                      const std::optional<DrawPoint>& mousePos) const;

    void FindWares();
    void UpdateList();
    /// Liest die Werte der Regler des Reiters aus dem Spiel
    void ReadRegulators();
    void SetDefaults();
    std::string GetConsumerTitle(BuildingType consumer) const;

    const GameWorldViewer& gwv_;
    GameCommandFactory& gcFactory_;
    std::shared_ptr<const civ::WareGuide> guide_;
    std::vector<WareEntry> wares_;
    std::vector<ListRow> listRows_;
    Columns columns_;
    /// Kopf der Abnehmer: Name der Ware und Spalten
    DrawPoint pageHeadPos_ = DrawPoint(0, 0);
    unsigned pageWidth_ = 0;
    std::vector<ShareRow> shareRows_;
    /// Ware, von der die schmale Fassung alle Abnehmer zeigt
    GoodType expanded_ = GoodType::Nothing;
    unsigned lastUpdate_ = 0;
    GoodType selected_ = GoodType::Nothing;
    Tab tab_ = Tab::Wares;
    Filter filter_ = Filter::InUse;
    std::vector<std::string> regulatorNames_;
    std::vector<uint8_t> regulators_;
    /// Der Spieler hat gerade einen Regler verstellt: bis der Befehl ankommt, nicht aus dem Spiel lesen
    unsigned regulatorChangedTime_ = 0;
    bool regulatorChanged_ = false;
    bool isReplay_;
};

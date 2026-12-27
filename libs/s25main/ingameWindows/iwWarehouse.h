// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/flatStyle.h"
#include "iwFlat.h"
#include "variant.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/JobTypes.h"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;
class GameWorldView;
class nobBaseWarehouse;

/// Fenster der Lagerhäuser, des Hauptquartiers und des Hafens im Zivilisationsmodus (Nutzer 2026-12-25): alle Waren mit
/// Namen und Zahl, daneben die drei Einstellungen (hier sammeln, auslagern, nicht einlagern). Links die Kategorien wie
/// im Fenster „Stock“, beim Hauptquartier und Hafen dazu die Reserve der Soldaten, beim Hafen die Expeditionen.
/// Schmale Fassung: die Einstellungen als kleine Knöpfe mit einem Buchstaben, die Kategorien als Bilder
class iwWarehouse final : public iwFlat
{
public:
    iwWarehouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobBaseWarehouse* warehouse);

    /// Waren, die gerade in der Liste stehen
    std::vector<GoodType> GetShownWares() const;
    /// Träger des Lagers und Aufträge, für die gerade niemand frei ist. Beispiel: „Porters 7/30, 3 jobs wait (0:45)“
    std::string GetPorterText() const;
    /// Transportmittel der Träger. Beispiel: „Transport gear 5/12: 2 Basket, 3 Handcart“
    std::string GetGearText() const;
    /// Wie ein Klick des Spielers: schaltet die Einstellung der Ware um
    void ToggleSetting(const boost_variant2<GoodType, Job>& what, EInventorySetting setting);
    /// Dasselbe für alles in der Liste
    void ToggleAll(EInventorySetting setting);

private:
    enum class RowType : uint8_t
    {
        Heading,
        Ware,
        Person,
        /// Reserve der Soldaten eines Rangs
        Reserve,
        Expedition,
        ExplorationExpedition
    };
    struct Row
    {
        RowType type;
        std::string heading;
        GoodType good = GoodType::Nothing;
        Job job = Job::Helper;
        unsigned rank = 0;
        /// Überschriften mit Einzelheiten
        std::string tooltip = "";
    };

    /// Spalten einer Zeile
    struct Columns
    {
        flat::Column icon, name, number;
        std::array<flat::Column, 3> settings;
        /// Zeilen der Reserve und der Expeditionen
        flat::Column minus, reserve, plus, expeditionState, expedition;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    /// Es steht neben dem Gebäude, deshalb auch schmal nur so hoch wie nötig
    std::optional<unsigned> GetNarrowHeight() const override;
    /// Knöpfe der Kategorien, die dieses Gebäude hat
    unsigned GetNumCategories() const;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void UpdateRows();
    void UpdateTitle();
    InventorySetting GetSetting(const Row& row) const;
    /// Hauptquartier: Bewohner und ihre Bedürfnisse (T18 „Wohnhäuser“) in 2 Zeilen, die Einzelheiten im Tooltip
    void AddResidents();
    /// Hat die Zeile die drei Einstellungen? Siedler, die in Behausungen wohnen, lagert niemand ein oder aus
    bool HasSettings(const Row& row) const;
    void ChangeReserve(unsigned rank, bool more);
    void ToggleExpedition(RowType type);
    bool IsExpeditionActive(RowType type) const;
    void OpenNext();

    GameWorldView& gwv_;
    GameCommandFactory& gcFactory_;
    nobBaseWarehouse* const warehouse_;
    std::shared_ptr<const civ::WareGuide> guide_;
    bool hasReserve_, hasExpeditions_;
    /// 0: alle Waren, danach die Kategorien, die Leute, die Reserve und die Expeditionen
    unsigned category_ = 0;
    bool hideEmpty_ = true;
    /// Nur was eine Einstellung hat
    bool onlySet_ = false;
    std::vector<Row> rows_;
    Columns columns_;
    unsigned lastUpdate_ = 0;
    /// Der Befehl für eine Expedition ist unterwegs: Das Fenster zeigt schon den neuen Zustand
    std::optional<RowType> pendingExpedition_;
    bool pendingActive_ = false;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include "variant.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/JobTypes.h"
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
/// im Fenster „Stock“, beim Hauptquartier und Hafen dazu die Reserve der Soldaten, beim Hafen die Expeditionen
class iwWarehouse final : public iwFlat
{
public:
    iwWarehouse(GameWorldView& gwv, GameCommandFactory& gcFactory, nobBaseWarehouse* warehouse);

    /// Waren, die gerade in der Liste stehen
    std::vector<GoodType> GetShownWares() const;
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
    };

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void UpdateRows();
    void UpdateTitle();
    InventorySetting GetSetting(const Row& row) const;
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
    unsigned lastUpdate_ = 0;
    /// Der Befehl für eine Expedition ist unterwegs: Das Fenster zeigt schon den neuen Zustand
    std::optional<RowType> pendingExpedition_;
    bool pendingActive_ = false;
};

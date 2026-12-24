// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <string>
#include <vector>

class GameCommandFactory;
class GameWorldViewer;

/// Überschrift einer Ware in den Fenstern der Gesamtverteilung und der Inputverteilung: ihre Werkzeugart, sonst ihre
/// Warenart aus Lua, sonst "Other"
std::string getWareHeading(GoodType good);

/// Civilization mode: window of the distribution of all wares (Gesamtverteilung). Like the tool window, for all wares:
/// one row per ware under headings by kind. Per row: the worth of one unit (civ::WareValues), the value 0..1000 (set by
/// itself, or by the player: moving the bar makes it manual), value automatic or manual, orders, stop automatic
/// (surplus) or by the player. On top: values from the forecast or from the number of wares. Die ersten Zeilen (Nutzer,
/// F-120): Bauplatz je Größe, Arbeiter und Soldat mit ihrem Wert und wie viele frei sind
class iwWareDistribution final : public IngameWindow
{
public:
    iwWareDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory);

private:
    struct Row
    {
        /// Heading: no ware
        bool heading = false;
        std::string title;
        GoodType good = GoodType::Nothing;
        /// Keine Ware, sondern Bauplatz, Arbeiter oder Soldat (nur Wert und Zahl)
        enum class Special : uint8_t
        {
            None,
            PlaceSmall,
            PlaceMedium,
            PlaceLarge,
            PlaceMine,
            Worker,
            Soldier
        };
        Special special = Special::None;
    };

    const GameWorldViewer& gwv;
    GameCommandFactory& gcFactory;
    std::vector<Row> rows_;
    unsigned page_ = 0;
    unsigned lastUpdate_ = 0;
    bool isReplay_;

    unsigned GetNumPages() const;
    /// Show the rows of the current page with the values of the player
    void UpdateRows();
    /// Ware of the row shown at `line` of the page (Nothing: heading, place, worker, soldier or empty)
    GoodType GetWareAt(unsigned line) const;
    /// Wert und Zahl einer Zeile ohne Ware (Bauplatz, Arbeiter, Soldat)
    void ShowSpecialRow(unsigned line, const Row& row);
    /// Send the setting of the ware
    void SendSetting(GoodType good, bool autoValue, uint16_t manualValue, bool autoPause, bool paused);

    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_ProgressChange(unsigned ctrl_id, unsigned short position) override;
    void Msg_PaintBefore() override;
};

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include <cstdint>
#include <optional>

/// Auswahl des Filters oder der Sortierung der Warenleiste (ctrlWareBar). Ein Klick wählt und schließt das Fenster
class iwWareBarFilter final : public iwFlat
{
public:
    enum class Kind : uint8_t
    {
        Filter,
        Sorting
    };
    iwWareBarFilter(Kind kind, const DrawPoint& pos);

    /// Öffnet die Auswahl. Ist sie schon offen, schließt sie sie, ist es die andere, wechselt sie
    static void Toggle(Kind kind, const DrawPoint& pos);

    /// Eine Auswahl, die aufklappt, kein Fenster mit Inhalt
    bool IsResizable() const override { return false; }

private:
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void DrawRow(unsigned, unsigned, const Rect&, const std::optional<DrawPoint>&) override {}

    Kind kind_;
};

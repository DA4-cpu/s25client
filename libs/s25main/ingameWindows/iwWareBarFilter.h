// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include <optional>

/// Auswahl des Filters der Warenleiste (ctrlWareBar). Ein Klick wählt und schließt das Fenster
class iwWareBarFilter final : public iwFlat
{
public:
    explicit iwWareBarFilter(const DrawPoint& pos);

private:
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void DrawRow(unsigned, unsigned, const Rect&, const std::optional<DrawPoint>&) override {}
};

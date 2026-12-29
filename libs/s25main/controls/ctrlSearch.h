// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlEdit.h"

/// Suchfeld im Aussehen von flatStyle.h. Meldet jede Änderung mit Msg_EditChange. Leer steht "Search..." darin, sonst
/// rechts ein "x" zum Leeren. Öffnet der Spieler ein Fenster, hat es den Fokus (iwFlat::OnOpen)
class ctrlSearch : public ctrlEdit
{
public:
    ctrlSearch(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size);

    bool Msg_LeftDown(const MouseCoords& mc) override;

protected:
    void Draw_() override;

private:
    /// Das "x" am rechten Rand
    Rect GetClearRect() const;
};

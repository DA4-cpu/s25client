// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"

class GameCommandFactory;
class GameWorldView;

class iwMainMenu : public IngameWindow
{
public:
    iwMainMenu(GameWorldView& gwv, GameCommandFactory& gcFactory);

private:
    /// Menü des Zivilisationsmodus: Knöpfe mit Bild und Namen statt der Bilder ohne Text
    void MakeCivMenu();
    void DrawBackground() override;

    GameWorldView& gwv;
    GameCommandFactory& gcFactory;

    void Msg_ButtonClick(unsigned ctrl_id) override;
};

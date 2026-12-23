// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include <vector>

class nobUsual;
class GameWorldView;
class GameCommandFactory;

class iwBuilding : public IngameWindow
{
protected:
    GameWorldView& gwv;
    GameCommandFactory& gcFactory;
    nobUsual* const building; /// Das zugehörige Gebäudeobjekt
    /// Eingänge, die das Fenster zeigt (Nummern in BldWorkDescription::inputs)
    const std::vector<unsigned> shownInputs_;

public:
    iwBuilding(GameWorldView& gwv, GameCommandFactory& gcFactory, nobUsual* building, Extent extent = Extent(226, 194));

private:
    void Msg_PaintBefore() override;
    void Msg_PaintAfter() override;
    /// Civilization mode, tool reform: Draw the tools of the building and its work speed
    void DrawTools();
    /// Zivilisationsmodus, Gruppen (recipes): die Produkte der Gruppe, die das Gebäude gerade macht oder als Nächstes
    /// machen will, und ihre Nummer
    void DrawRecipe(const DrawPoint& pos);

protected:
    void Msg_ButtonClick(unsigned ctrl_id) override;
};

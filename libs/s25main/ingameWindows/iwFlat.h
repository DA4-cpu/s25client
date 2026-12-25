// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "controls/ctrlRowList.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;
class GameWorldViewer;
class ctrlFlatButton;
class ctrlSearch;
class glFont;
class GamePlayer;
class GameWorldViewer;

namespace civ {
class WareGuide;
}

/// Nachschlagewerk der laufenden Partie (civ::WareGuide). Wird beim ersten Aufruf angelegt und von allen Fenstern
/// geteilt; die Spieldaten ändern sich während einer Partie nicht
std::shared_ptr<const civ::WareGuide> getWareGuide(const GameWorldBase& world);

/// Grundlage der Fenster im Aussehen von controls/flatStyle.h: einfarbiger Hintergrund, Suchfeld, Liste mit Kategorien
/// am linken Rand, Listen mit selbst gezeichneten Zeilen
class iwFlat : public IngameWindow, public RowListOwner
{
public:
    iwFlat(unsigned id, const DrawPoint& pos, const Extent& contentSize, const std::string& title);

protected:
    void DrawBackground() override;

    /// Alle Positionen sind relativ zum Inhalt des Fensters (ohne Rahmen und Titelleiste)
    ctrlFlatButton* AddFlatButton(unsigned id, const DrawPoint& pos, const Extent& size, const std::string& text,
                                  const std::string& tooltip = "", const glFont* font = nullptr);
    ctrlSearch* AddSearch(unsigned id, const DrawPoint& pos, unsigned width);
    ctrlRowList* AddRowList(unsigned id, const DrawPoint& pos, const Extent& size, unsigned rowHeight);
    /// Knöpfe untereinander, z. B. die Kategorien. IDs firstId, firstId + 1 ...
    void AddButtonColumn(unsigned firstId, const DrawPoint& pos, unsigned width, const std::vector<std::string>& texts);
    /// Von diesen Knöpfen ist genau einer gedrückt
    void CheckButton(unsigned firstId, unsigned numButtons, unsigned checked);
    /// Auswahl des Spielers für Fenster mit Zahlen, nur mit Cheats sichtbar (Hilfe beim Testen der KI)
    void AddPlayerSelector(unsigned id, const DrawPoint& pos, unsigned width, const GameWorldViewer& gwv);
    /// Zeigt oder versteckt die Auswahl, in jedem Bild aufrufen
    void UpdatePlayerSelector(const GameWorldViewer& gwv);
    /// Der gewählte Spieler, ohne Cheats der eigene
    const GamePlayer& GetSelectedPlayer(const GameWorldViewer& gwv) const;
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    /// Position im Inhalt auf dem Bildschirm
    DrawPoint GetContentPos(const DrawPoint& pos = DrawPoint(0, 0)) const;

    /// Zeichnet eine Überschrift über die ganze Zeile
    static void DrawHeading(const Rect& area, const std::string& title, const std::string& number = "");

private:
    std::optional<unsigned> playerSelectorId_;
    std::vector<unsigned> selectablePlayers_;
    std::optional<unsigned> otherPlayer_;
};

// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "gameTypes/StatisticTypes.h"
#include <vector>

class ctrlText;
class GameWorldViewer;

/// Fenster mit den Warenstatistiken. Mit Cheats zeigt es den Spieler, der in einem der Fenster gewählt ist, und hat
/// dafür dieselbe Auswahl (GameWorldViewer::GetShownPlayer)
class iwMerchandiseStatistics : public IngameWindow
{
public:
    explicit iwMerchandiseStatistics(const GameWorldViewer& gwv);
    ~iwMerchandiseStatistics() override;

private:
    /// Malt die bunten Kästchen über den Buttons
    void DrawRectangles();
    /// Zeichnet das Achsensystem
    void DrawAxis();
    /// Zeichnet die Statistikdaten (TODO)
    void DrawStatistic();

    // Die Farben für die einzelnen Warenlinien
    static const std::array<unsigned, 14> BarColors;
    const GameWorldViewer& gwv_;
    /// Spieler in der Reihenfolge der Auswahl. Leer: Es gibt keine Auswahl
    std::vector<unsigned> selectablePlayers_;
    /// Setzt die Auswahl auf den Spieler, dessen Zahlen zu sehen sind
    void SelectShownPlayer();

    // Aktueller Zeitbereich
    StatisticTime currentTime;

    // Textelemente für die verschiedenen Zeitbereiche
    std::vector<ctrlText*> timeAnnotations;

    // Maximalwert der y-Achse
    ctrlText* maxValue;

    void DrawContent() override;
    // Durchgereichte Methoden vom Window
    void Msg_OptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void Msg_PaintBefore() override;
};

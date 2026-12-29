// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Knowledge.h"
#include "civ/TechTree.h"
#include "controls/ctrlBaseTooltip.h"
#include "iwFlat.h"
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;

/// Forschung (Nutzer 2026-12-25: „alles auf einmal sehen, beim Draufklicken oder Hovern genaue Infos“). Oben die
/// Wissenspunkte und die laufende Forschung.
/// Breit: der ganze Technologiebaum, jede Technologie rechts von ihren Voraussetzungen und mit ihnen verbunden.
/// Schmal: eine Liste, zuerst was erforscht werden kann, dann das Gesperrte, zuletzt das Erforschte.
/// Zeitalter, Kosten und Beschreibung stehen nur im Tooltip und unten in den Einzelheiten der gewählten Technologie
/// (Nutzer 2026-12-25, F-68 „Spalten und Breite“)
class iwResearch final : public iwFlat
{
public:
    iwResearch(const GameWorldViewer& gwv, GameCommandFactory& gcFactory);

    /// Zeigt unten die Einzelheiten. Nichts: keine
    void SelectTech(std::optional<civ::TechIdx> tech);
    /// Beginnt die Forschung, wenn der Spieler das darf
    void Research(civ::TechIdx tech);
    /// Technologien in der Reihenfolge der Liste oder des Baums
    std::vector<civ::TechIdx> GetShownTechs() const;
    /// Text der laufenden Forschung, z. B. ihr Name
    std::string GetCurrentText() const;
    /// Einzelheiten der Technologie, eine Zeile je Angabe
    std::vector<std::string> GetDetails(civ::TechIdx tech) const;

private:
    struct TextLine
    {
        std::string text;
        unsigned color;
    };
    struct Row
    {
        std::string heading;
        std::optional<civ::TechIdx> tech;
    };
    /// Technologie im Baum. column: Zahl der Schritte bis zu ihr, row: Zeile im gemeinsamen Raster aller Spalten
    struct Node
    {
        civ::TechIdx tech;
        unsigned column = 0, row = 0;
    };

    void Layout(const Extent& size) override;
    unsigned GetWideHeight() const override;
    void Msg_PaintBefore() override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_EditChange(unsigned ctrl_id) override;
    void OnShownPlayerChanged() override;
    /// Der Baum passt sich der Breite an, also darf der Spieler das Fenster auch schmaler ziehen
    unsigned GetMinWideWidth() const override;
    bool Msg_LeftDown(const MouseCoords& mc) override;
    /// Hinter den Knöpfen: die laufende Forschung, der Baum und die Einzelheiten
    void DrawBackground() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    const GamePlayer& GetViewedPlayer() const;
    bool IsViewingOwnPlayer() const;
    /// Ordnet die Technologien im Baum an: Spalten nach den Voraussetzungen, Zeilen so, dass sich wenige Linien kreuzen
    void MakeTree();
    void UpdateRows();
    /// Alle Technologien, die sie direkt voraussetzt
    std::vector<civ::TechIdx> GetRequirements(civ::TechIdx tech) const;
    bool IsVisibleTech(civ::TechIdx tech) const;
    bool MatchesSearch(civ::TechIdx tech) const;
    bool CanResearch(civ::TechIdx tech) const;
    std::vector<TextLine> GetDetailLines(civ::TechIdx tech) const;
    /// Wie weit die laufende Forschung ist (Prozent) und worauf sie wartet
    unsigned GetProgress(std::string& waitsFor) const;
    /// Fläche der Technologie im Inhalt des Fensters
    Rect GetNodeRect(const Node& node) const;
    std::optional<civ::TechIdx> GetTechAt(const Position& pos) const;
    void DrawTree() const;
    void DrawEdges(bool highlighted) const;
    void DrawNode(const Node& node) const;
    /// Farbe des Zeichens: erforscht, wird erforscht, verfügbar, Punkte fehlen, gesperrt
    unsigned GetStateColor(civ::TechIdx tech) const;

    /// Tooltip einer Technologie im Baum
    class TreeTooltip : public ctrlBaseTooltip
    {
    public:
        void Show(const std::string& text) const
        {
            if(text.empty())
                HideTooltip();
            else
                ShowTooltip(text);
        }
    };

    const GameWorldViewer& gwv_;
    GameCommandFactory& gcFactory_;
    TreeTooltip treeTooltip_;
    std::vector<Row> rows_;
    std::vector<Node> nodes_;
    unsigned numColumns_ = 0, numRows_ = 0;
    std::optional<civ::TechIdx> selected_;
    /// Technologie unter dem Mauszeiger im Baum: Ihre Verbindungen sind hervorgehoben
    std::optional<civ::TechIdx> hovered_;
    /// Flächen im Inhalt des Fensters
    std::optional<Rect> treeArea_, detailArea_;
    Rect currentArea_;
    unsigned lastUpdate_ = 0;
};

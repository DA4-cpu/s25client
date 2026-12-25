// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "ogl/FontStyle.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/Nation.h"
#include <string>
#include <vector>

class glFont;
class ITexture;

/// Aussehen der Fenster des Zivilisationsmodus (Nutzer 2026-12-25: „Du musst dich nicht an das Original UI halten“):
/// einfarbige Flächen statt der Steintexturen, damit Text und Symbole gut lesbar sind. Alle Fenster nehmen Farben und
/// Zeichenfunktionen von hier
namespace flat {

/// Flächen
constexpr unsigned PANEL = 0xFF1D242C;
constexpr unsigned PANEL_DARK = 0xFF151A20;
constexpr unsigned ROW = 0xFF232B34;
constexpr unsigned ROW_ALT = 0xFF1E252D;
constexpr unsigned HEADING = 0xFF2D3844;
constexpr unsigned HOVER = 0xFF35424F;
constexpr unsigned SELECTED = 0xFF3D5A73;
constexpr unsigned LINE = 0xFF46525F;
constexpr unsigned BAR_BACK = 0xFF11151A;
/// Schrift
constexpr unsigned TEXT = 0xFFF0ECE2;
constexpr unsigned TEXT_DIM = 0xFF98A2AD;
constexpr unsigned TEXT_HEAD = 0xFFFFC857;
/// Bedeutung: fehlt, ausgeglichen, genug, vom Spieler festgelegt
constexpr unsigned BAD = 0xFFE4572E;
constexpr unsigned WARN = 0xFFE8B030;
constexpr unsigned GOOD = 0xFF6BBF59;
constexpr unsigned MANUAL = 0xFF5FB0E0;

/// Spalte einer Liste: linker Rand und Breite in der Zeile
struct Column
{
    int x = 0;
    unsigned width = 0;
};
/// Fläche der Spalte in der Zeile, oben und unten um padding kleiner
Rect getColumn(const Rect& row, const Column& column, int padding = 0);
/// pos: Punkt in der Zeile
bool isInColumn(const DrawPoint& pos, const Column& column);

/// Farbe zu Bedarf ÷ Angebot (civ::getNeedLevel)
unsigned getNeedColor(unsigned scarcity);

/// Fläche mit 1 Pixel breitem Rand
void drawBox(const Rect& area, unsigned color, unsigned borderColor = LINE);
/// Bild mittig in die Fläche, zu große Bilder verkleinert. dim: abgedunkelt
void drawTexture(ITexture* texture, const Rect& area, bool dim = false);
/// Bilder aus dem Spiel. Ohne die Grafiken einer Partie (in Tests) zeichnen sie nichts
void drawWare(GoodType good, const Rect& area, bool dim = false);
void drawJob(Job job, const Rect& area, bool dim = false);
/// Bild aus map_x_z.lst, z. B. die Symbole der Bauhilfe
void drawMapImage(unsigned nr, const Rect& area);
void drawBuilding(Nation nation, BuildingType bld, const Rect& area, bool dim = false);
/// Text in einer Zeile der Fläche, senkrecht mittig, mit "..." gekürzt, wenn er nicht hineinpasst
void drawText(const Rect& area, const std::string& text, unsigned color = TEXT, const glFont* font = nullptr,
              FontStyle::AlignH align = FontStyle::AlignH::LEFT);
/// Gefüllter Balken mit Text in der Mitte. part und whole: Anteil der Füllung
void drawBar(const Rect& area, unsigned part, unsigned whole, unsigned color, const std::string& text = "",
             const glFont* font = nullptr);
/// Kleiner Knopf mit Text (für Knöpfe in Zeilen einer Liste)
void drawButton(const Rect& area, const std::string& text, bool isHovered, unsigned textColor = TEXT);
/// Dreieck als Pfeil nach rechts, zwischen Eingängen und Produkten
void drawArrow(const Rect& area, unsigned color = TEXT_HEAD);
/// Kleine Dreiecke für die Richtung einer Sortierung oder für eine Auswahl, die aufklappt
void drawTriangle(const DrawPoint& center, bool down, unsigned color = TEXT_HEAD);
/// Zeichen für laufende und angehaltene Produktion
void drawPause(const Rect& area, unsigned color);
void drawStop(const Rect& area, unsigned color);
/// Linie, waagerecht oder senkrecht, thickness Pixel breit
void drawLine(const DrawPoint& from, const DrawPoint& to, unsigned color, unsigned thickness = 1);
/// Text über mehrere Zeilen, umgebrochen auf diese Breite
std::vector<std::string> wrapText(const std::string& text, unsigned width, const glFont* font = nullptr);

} // namespace flat

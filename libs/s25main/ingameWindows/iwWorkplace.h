// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "iwFlat.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class GameCommandFactory;
class GameWorldView;
class nobUsual;

/// Fenster eines arbeitenden Gebäudes im Zivilisationsmodus (Nutzer 2026-12-25): alles steht mit Namen da. Oben
/// Produktivität, Tempo und Ertrag, darunter die Eingänge mit Bestand, was es gerade herstellt, was es in den letzten
/// 10 Minuten verbraucht und hergestellt hat und die Werkzeugplätze.
/// Ein Klick auf eine Ware öffnet ihre Seite im Nachschlagefenster, „Details“ die Seite des Gebäudes.
/// Der Tempel behält sein Fenster (iwTempleBuilding)
class iwWorkplace final : public iwFlat
{
public:
    iwWorkplace(GameWorldView& gwv, GameCommandFactory& gcFactory, nobUsual* building);

    /// Texte der Zeilen (für Tests)
    std::vector<std::string> GetTexts() const;

private:
    enum class RowType : uint8_t
    {
        Heading,
        Text,
        /// Eingang (idx: Nummer des Eingangs)
        Input,
        /// Produkt der Gruppe, die gerade dran ist
        Product,
        /// Werkzeugplatz (idx: Nummer des Platzes)
        Tool,
        /// Wissensmedium einer Bibliothek
        Medium,
        /// Bewohner und ihre Bedürfnisse (getDwellingRows)
        Resident
    };
    struct Row
    {
        RowType type;
        std::string text;
        /// Ware der Zeile: Symbol und Ziel des Klicks
        GoodType good = GoodType::Nothing;
        /// Nichts davon da: Symbol und Name abgedunkelt
        bool isDim = false;
        /// Balken: gefüllter Teil, ganze Länge (0: kein Balken), Farbe und Text
        unsigned barPart = 0, barWhole = 0, barColor = 0;
        std::string barText;
        std::string note;
        std::string tooltip;
        unsigned color = 0;
    };

    void Layout(const Extent& size) override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_PaintBefore() override;
    void DrawContent() override;
    void DrawRow(unsigned listId, unsigned row, const Rect& area, const std::optional<DrawPoint>& mousePos) override;
    void ClickRow(unsigned listId, unsigned row, const DrawPoint& pos, bool isDrag) override;
    std::string GetRowTooltip(unsigned listId, unsigned row, const DrawPoint& pos) override;

    void UpdateRows();
    void AddRow(RowType type, const std::string& text, unsigned color);
    /// Warum die Produktivität unter 100 % liegt, z. B. "In vain 38%, 6 of 14 trips" (Nutzer 2026-12-29)
    void AddLostTime();
    /// Warum die Gesamtverteilung das Gebäude angehalten hat, z. B. "Paused: enough Resin"
    void AddPauseReason();
    /// Angehalten, weil seine Waren weniger wert sind, als sie kosten
    bool IsPausedForLoss() const;
    void AddInputs();
    /// Saatgut einer Plantage: wie gut die Pflanze hier wächst (T9), z. B. "growth 25%", im Tooltip auch die Ernte
    void AddGrowth(Row& row, unsigned plant) const;
    /// Hof, Zeile der Zuchttiere: So viel bringt diese Tierart im Klima hier, dazu die Weideplätze
    void AddBreed(Row& row, unsigned breedIdx) const;
    void AddProducts();
    void AddTools();
    /// Was es in den letzten 10 Minuten verbraucht und hergestellt hat (T75, Nutzer 2026-12-26)
    void AddRecentWares();
    void AddMedia();
    /// Träger des Gebäudes und wie viel Arbeitszeit das Holen kostet
    void AddPorters();
    /// Transportmittel der Leute, die etwas holen (T85)
    void AddGear();
    /// Vorrat an Futter und Treibstoff für Transportmittel und Werkzeuge
    void AddFuel();
    /// Wer hier wohnt (T18 „Wohnhäuser“)
    void AddResidents();
    void UpdateButtons();

    GameWorldView& gwv_;
    GameCommandFactory& gcFactory_;
    nobUsual* const building_;
    const BuildingType type_;
    std::shared_ptr<const civ::WareGuide> guide_;
    /// Eingänge, die das Fenster zeigt
    std::vector<unsigned> shownInputs_;
    std::vector<Row> rows_;
};

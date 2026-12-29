// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "controls/ctrlRowList.h"
#include <cstdint>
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

namespace civ {
class WareGuide;
enum class WareCategory : uint8_t;
} // namespace civ

/// Nachschlagewerk der laufenden Partie (civ::WareGuide). Wird beim ersten Aufruf angelegt und von allen Fenstern
/// geteilt; die Spieldaten ändern sich während einer Partie nicht
std::shared_ptr<const civ::WareGuide> getWareGuide(const GameWorldBase& world);

/// Breite des Inhalts in den beiden Fassungen eines Fensters
struct FlatWidths
{
    unsigned wide, narrow;
};

/// Grundlage der Fenster im Aussehen von controls/flatStyle.h: einfarbiger Hintergrund, Suchfeld, Liste mit Kategorien
/// am linken Rand, Listen mit selbst gezeichneten Zeilen.
///
/// Übersichten haben zwei Fassungen (Nutzer 2026-12-25: „schmale Versionen, so hoch wie das Fenster, sodass man die
/// obere Warenleiste noch erkennen kann“). Schmal: so hoch wie der Bildschirm unter der Warenleiste, damit neben ihnen
/// Platz zum Spielen bleibt. Breit: alle Spalten, so hoch, dass alles auf einmal zu sehen ist, höchstens wie die
/// schmale. Ein Knopf in der Titelleiste wechselt, die Einstellungen merken sich die Fassung je Fenster.
///
/// Der Spieler kann jedes dieser Fenster am Rand größer und kleiner ziehen (Nutzer 2026-12-27). Fenster mit zwei
/// Fassungen wechseln dabei von selbst die Fassung: Sobald die Breite für die breite reicht, zeigen sie alle Spalten.
/// Die gezogene Größe steht je Fassung in den Einstellungen, ein Doppelklick auf den Rand setzt sie zurück
class iwFlat : public IngameWindow, public RowListOwner
{
public:
    /// Fenster mit einer Fassung
    iwFlat(unsigned id, const DrawPoint& pos, const Extent& contentSize, const std::string& title);
    /// Fenster mit zwei Fassungen, das sich seine Position merkt. Der Konstruktor der abgeleiteten Klasse legt die
    /// Steuerelemente an und ruft zum Schluss StartLayout auf
    iwFlat(unsigned id, const FlatWidths& widths, const std::string& title);
    /// Dasselbe an einer festen Stelle. settingsId: unter dieser Nummer steht die Fassung in den Einstellungen
    iwFlat(unsigned id, const DrawPoint& pos, const FlatWidths& widths, const std::string& title, unsigned settingsId);

    bool IsNarrow() const { return isNarrow_; }
    void SetNarrow(bool isNarrow);

    void Msg_PaintBefore() override;

    bool IsResizable() const override { return true; }
    /// Wieder die Größe, die das Fenster von selbst hätte
    void ResetSize() override;

    /// Der Spieler kann sofort im Suchfeld tippen (Nutzer 2026-12-27: „ohne dass man extra vorher auf die Suchleiste
    /// klicken muss“)
    void OnOpen() override;
    /// Ein Klick auf die Karte oder ein anderes Fenster nimmt dem Suchfeld den Fokus, damit die Tasten des Spiels
    /// wieder gelten
    void SetActive(bool activate = true) override;
    /// Eingabe im Suchfeld: Fokus abgeben. Der gefilterte Inhalt bleibt, und die Tasten des Spiels gelten wieder
    void Msg_EditEnter(unsigned ctrl_id) override;

protected:
    void DrawBackground() override;

    Extent GetMinContentSize() const override;
    void ResizeByUser(const Extent& contentSize) override;
    void FinishResize() override;
    /// Fenster mit einer Fassung: die Größe, bei der alles zu sehen ist. Kleiner als so breit wird es nicht
    void SetAutoSize(const Extent& contentSize);
    /// Kleinste Breite der breiten Fassung. Schmaler gezogen wechselt das Fenster in die schmale
    virtual unsigned GetMinWideWidth() const { return widths_ ? widths_->wide : 0u; }
    /// Kleinste Höhe des Inhalts, bei der noch etwas Nützliches zu sehen ist
    virtual unsigned GetMinHeight() const { return MIN_CONTENT_HEIGHT; }
    static constexpr unsigned MIN_CONTENT_HEIGHT = 200;
    /// Kleinste Breite der schmalen Fassung
    virtual unsigned GetMinNarrowWidth() const { return widths_ ? widths_->narrow * 9u / 10u : 0u; }

    /// Ordnet die Steuerelemente zum ersten Mal an und gibt dem Fenster seine Größe
    void StartLayout();
    /// Ordnet alle Steuerelemente neu an, z. B. nach dem Wechsel der Fassung oder wenn der Bildschirm eine andere Größe
    /// hat. size: Größe des Inhalts
    virtual void Layout(const Extent& /*size*/) {}
    /// Höhe des Inhalts, bei der die breite Fassung alles auf einmal zeigt
    virtual unsigned GetWideHeight() const { return MIN_WIDE_HEIGHT; }
    static constexpr unsigned MIN_WIDE_HEIGHT = 300;
    /// Höhe des Inhalts der schmalen Fassung. Nichts: so hoch wie der Bildschirm unter der Warenleiste
    virtual std::optional<unsigned> GetNarrowHeight() const { return std::nullopt; }
    /// Berechnet die Größe des Fensters neu und ordnet alles an
    void UpdateLayout();
    /// Setzt ein Steuerelement an diese Stelle des Inhalts und zeigt es
    void Place(unsigned id, const DrawPoint& pos, const Extent& size);
    void Hide(unsigned id);
    /// Knöpfe nebeneinander über diese Breite, alle gleich breit. font: Schrift, nichts: die normale
    void PlaceRow(unsigned firstId, unsigned numButtons, const DrawPoint& pos, unsigned width, unsigned height,
                  const glFont* font = nullptr);
    /// Knöpfe der Kategorien (AddButtonColumn). Breit: untereinander mit Namen. Schmal: nebeneinander nur mit Bild, der
    /// Name im Tooltip. Gibt die Höhe zurück
    unsigned PlaceCategories(unsigned firstId, unsigned numButtons, const DrawPoint& pos, unsigned width,
                             const std::vector<std::string>& tooltips);
    /// Zeichnet das Bild einer Kategorie: eine typische Ware
    static void DrawCategoryPicture(const civ::WareGuide& guide, civ::WareCategory category, const Rect& area);

    /// Alle Positionen sind relativ zum Inhalt des Fensters (ohne Rahmen und Titelleiste)
    ctrlFlatButton* AddFlatButton(unsigned id, const DrawPoint& pos, const Extent& size, const std::string& text,
                                  const std::string& tooltip = "", const glFont* font = nullptr);
    ctrlSearch* AddSearch(unsigned id, const DrawPoint& pos, unsigned width);
    ctrlRowList* AddRowList(unsigned id, const DrawPoint& pos, const Extent& size, unsigned rowHeight);
    /// Knöpfe untereinander, z. B. die Kategorien. IDs firstId, firstId + 1 ...
    void AddButtonColumn(unsigned firstId, const DrawPoint& pos, unsigned width, const std::vector<std::string>& texts);
    /// Von diesen Knöpfen ist genau einer gedrückt
    void CheckButton(unsigned firstId, unsigned numButtons, unsigned checked);
    /// Auswahl des Spielers für Fenster mit Zahlen, nur mit Cheats sichtbar (Hilfe beim Testen der KI). Alle Fenster
    /// und die Warenleiste zeigen denselben Spieler (GameWorldViewer::GetShownPlayer)
    void AddPlayerSelector(unsigned id, const DrawPoint& pos, unsigned width, const GameWorldViewer& gwv);
    void PlacePlayerSelector(const DrawPoint& pos, unsigned width);
    bool HasPlayerSelector() const;
    /// Zeigt oder versteckt die Auswahl und übernimmt den Spieler, den ein anderes Fenster gewählt hat. In jedem Bild
    /// aufrufen
    void UpdatePlayerSelector(const GameWorldViewer& gwv);
    /// Das Fenster zeigt ab jetzt die Zahlen eines anderen Spielers
    virtual void OnShownPlayerChanged() {}
    void Msg_ComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    /// Position im Inhalt auf dem Bildschirm
    DrawPoint GetContentPos(const DrawPoint& pos = DrawPoint(0, 0)) const;

    /// Zeichnet eine Überschrift über die ganze Zeile
    static void DrawHeading(const Rect& area, const std::string& title, const std::string& number = "");

private:
    iwFlat(unsigned id, const FlatWidths& widths, const std::string& title, bool hasSavedPos);
    void AddWidthToggle();
    /// Setzt die Auswahl des Spielers auf den, dessen Zahlen zu sehen sind
    void SelectShownPlayer();
    /// Übernimmt die gezogenen Größen beider Fassungen aus den Einstellungen
    void LoadSizes();
    /// Merkt sich die Fassung und die gezogenen Größen in den Einstellungen
    void SaveForm() const;
    /// Größe des Inhalts der aktuellen Fassung
    Extent CalcContentSize() const;
    /// Andere schmale Fenster, die schon an ihrem Platz stehen
    std::vector<Rect> GetTakenSlots() const;
    /// Stellt eine schmale Fassung an den Rand des Bildschirms, neben die schmalen Fenster, die dort schon stehen
    void MoveToFreeSlot(bool preferRight);
    /// Tooltips und Hervorhebung auch dann, wenn ein anderes Fenster oder die Karte aktiv ist: Beim Spielen bleiben die
    /// Fenster offen, und der Mauszeiger soll ohne Klick genaue Infos geben
    void HoverWhileInactive();

    std::optional<FlatWidths> widths_;
    unsigned settingsId_ = 0;
    bool isNarrow_ = false;
    /// Vom Spieler gezogene Größe des Inhalts je Fassung. 0: Das Fenster bestimmt sie selbst
    Extent narrowSize_ = Extent(0, 0), wideSize_ = Extent(0, 0);
    /// Größe, während der Spieler zieht, und die Fassung, mit der er anfing
    std::optional<Extent> dragSize_;
    bool wasNarrow_ = false;
    /// Fenster mit einer Fassung: Größe, bei der alles zu sehen ist
    Extent autoSize_ = Extent(0, 0);
    /// Es hatte schon einen Platz, als es geöffnet wurde
    bool hasSavedPos_ = false;
    /// Vor dem ersten Zeichnen prüfen, ob der Platz frei ist. Erst dann stehen alle Fenster fest, die beim Start der
    /// Partie zusammen geöffnet werden
    bool needsSlot_ = false;
    /// Bildschirm bei der letzten Anordnung: verfügbare Höhe
    unsigned layoutHeight_ = 0;
    std::optional<Position> lastHoverPos_;
    std::optional<unsigned> playerSelectorId_;
    std::vector<unsigned> selectablePlayers_;
    const GameWorldViewer* playerViewer_ = nullptr;
    unsigned lastShownPlayer_ = 0;
};

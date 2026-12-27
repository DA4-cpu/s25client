// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/GoodTypes.h"
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

class SerializedGameData;

/// Messung der Arbeitszeit eines Gebäudes mit Arbeiter (Nutzer, 2026-12-15, F-111). Gemessen wird über die letzten
/// NUM_MINUTES Spielminuten (die Bilanzlänge, civ::BALANCE_MINUTES; wie die Wirtschaftsstatistik: die laufende Minute
/// und die NUM_MINUTES - 1 davor):
/// - Soll-Arbeitszeit: die Zeit, in der das Gebäude arbeiten sollte. Sein Arbeiter ist da, und weder der Spieler noch
///   die Gesamtverteilung hat es angehalten.
/// - Ist-Arbeitszeit: die Zeit davon, in der es gearbeitet hat (ein Arbeitsschritt lief, mit Warten, Arbeit, Gang nach
///   draußen und dem Ablegen der Ware an der Fahne).
/// - Wartezeit auf Eingänge: die Zeit davon, in der es nicht arbeiten konnte, weil die Waren für einen Arbeitsschritt
///   fehlten, und wie oft das anfing.
/// - Zeit für das Holen: die Zeit davon, in der es stand, weil der Arbeiter oder ein Träger die Waren gerade holte.
/// - Waren (T75, Nutzer 2026-12-26): wie viele von jeder Ware es verbraucht und hergestellt hat (WareFlow).
/// Produktivität = Ist-Arbeitszeit / Soll-Arbeitszeit. Beispiel: In 10 Minuten war der Arbeiter 9 Minuten da und nicht
/// angehalten (Soll 9 Minuten), 3 Minuten wartete er auf Eingänge, 1,5 Minuten war die Fahne voll, 4,5 Minuten
/// arbeitete er: Produktivität 50 %, Wartezeit auf Eingänge 33 % der Soll-Arbeitszeit
class WorkTimeMeasure
{
public:
    /// Was das Gebäude gerade tut
    enum class Mode : uint8_t
    {
        /// Zählt nicht zur Soll-Arbeitszeit: kein Arbeiter da, oder vom Spieler bzw. der Gesamtverteilung angehalten
        Off,
        /// Arbeitet: ein Arbeitsschritt läuft
        Working,
        /// Wartet, weil die Waren für einen Arbeitsschritt fehlen
        WaitingForInputs,
        /// Zivilisationsmodus: Die fehlenden Waren oder das fehlende Werkzeug holt gerade jemand (der Arbeiter selbst
        /// oder ein Träger des Gebäudes). Das ist der Weg, nicht der Mangel an Waren
        Fetching,
        /// Wartet aus einem anderen Grund (Fahne voll, kein Werkzeug, nichts in Reichweite, kein Platz zum Pflanzen
        /// ...)
        WaitingOther
    };

    enum class WareFlow : uint8_t
    {
        /// Eingänge, Dünger, Futter und Treibstoff (beim Einlagern) und Werkzeuge und Transportmittel, die kaputtgingen
        Used,
        /// An die Fahne gelegt: Produkte und Nebenprodukte, wie die Wirtschaftsstatistik zählt
        Made,
        /// Was die Bewohner des Gebäudes für ihre Bedürfnisse nach Hause geholt haben (T18 „Wohnhäuser“)
        Residents
    };

    /// Länge der Messung in Spielminuten (gleich civ::BALANCE_MINUTES, geprüft in EconomyForecast.cpp)
    static constexpr unsigned NUM_MINUTES = 10;

    /// Summen über die Messung
    struct Totals
    {
        /// Soll-Arbeitszeit in GFs
        uint32_t targetGFs = 0;
        /// Ist-Arbeitszeit in GFs
        uint32_t workedGFs = 0;
        /// Wartezeit auf Eingänge in GFs
        uint32_t inputWaitGFs = 0;
        /// Zeit in GFs, in der es stand, weil jemand die Waren holte
        uint32_t fetchGFs = 0;
        /// Wie oft das Gebäude anhalten musste, weil Eingänge fehlten
        uint32_t inputMissingCount = 0;
        /// Hergestellte Waren
        uint32_t produced = 0;

        /// Produktivität in Prozent (Ist / Soll), 0 ohne Soll-Arbeitszeit
        unsigned GetProductivity() const;
        /// Wartezeit auf Eingänge in Prozent der Soll-Arbeitszeit, 0 ohne Soll-Arbeitszeit
        unsigned GetInputWaitPercent() const;
        /// Zeit für das Holen in Prozent der Soll-Arbeitszeit, 0 ohne Soll-Arbeitszeit
        unsigned GetFetchPercent() const;
    };

    /// Das Gebäude tut ab `gf` etwas anderes. Beginnt das Warten auf Eingänge, zählt es einmal
    void SetMode(Mode mode, unsigned gf);
    Mode GetMode() const { return mode_; }
    void AddWare(WareFlow flow, GoodType good, unsigned gf);
    /// Waren der letzten NUM_MINUTES Minuten bis `gf` mit ihrer Anzahl, die meisten zuerst
    std::vector<std::pair<GoodType, unsigned>> GetWares(WareFlow flow, unsigned gf) const;
    /// Summen über die letzten NUM_MINUTES Minuten bis `gf` (mit der laufenden Zeit des aktuellen Zustands)
    Totals Get(unsigned gf) const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    struct WareCount
    {
        WareFlow flow = WareFlow::Used;
        GoodType good = GoodType::Nothing;
        uint16_t count = 0;
    };
    /// Zählung einer Spielminute
    struct Minute
    {
        /// Spielminute seit Spielbeginn (gf / GFs je Minute), NO_MINUTE: leer
        uint32_t minute = NO_MINUTE;
        uint32_t targetGFs = 0, workedGFs = 0, inputWaitGFs = 0, fetchGFs = 0;
        uint16_t inputMissingCount = 0;
        std::vector<WareCount> wares;
    };
    static constexpr uint32_t NO_MINUTE = 0xFFFFFFFF;

    /// Ringpuffer, Eintrag i hält die Minute m mit m % NUM_MINUTES == i
    std::array<Minute, NUM_MINUTES> minutes_;
    /// Aktueller Zustand und seit welchem GF
    Mode mode_ = Mode::Off;
    uint32_t since_ = 0;

    /// Die Zählung der Minute (eine ältere im selben Eintrag wird verworfen)
    Minute& At(unsigned minute);
    /// Die Zeit von `from` bis `to` (ohne `to`) im Zustand `mode` zählen
    void AddSpan(Mode mode, unsigned from, unsigned to);
};

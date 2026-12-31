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
///   die Gesamtverteilung hat es angehalten. Die Pausen des Arbeiters zu Hause mit den Wegen (T107 „Pendeln“) zählen
///   nicht dazu, sie werden einzeln gemessen: Jeder macht sie, auch wenn das Gebäude alles hat.
/// - Ist-Arbeitszeit: die Zeit davon, in der es gearbeitet hat (ein Arbeitsschritt lief, mit Warten, Arbeit, Gang nach
///   draußen und dem Ablegen der Ware an der Fahne).
/// - Vergebliche Arbeitszeit: der Teil der Ist-Arbeitszeit, der nichts gebracht hat. Beispiel: Der Fischer geht zum
///   Wasser, fängt nichts und geht heim. Die ganze Zeit seit dem Beginn dieses Arbeitsschritts zählt (FailStep).
/// - Wartezeit auf Eingänge: die Zeit davon, in der es nicht arbeiten konnte, weil die Waren für einen Arbeitsschritt
///   fehlten, und wie oft das anfing.
/// - Zeit für das Holen: die Zeit davon, in der es stand, weil der Arbeiter oder ein Träger die Waren gerade holte.
/// - Waren (T75, Nutzer 2026-12-26): wie viele von jeder Ware es verbraucht und hergestellt hat (WareFlow).
/// Produktivität = (Ist-Arbeitszeit - vergebliche Arbeitszeit) / Soll-Arbeitszeit (Nutzer, 2026-12-28: Ein ResinTapper
/// ohne eine einzige Ware stand auf 100 %). Beispiel: In 10 Minuten war der Arbeiter 9 Minuten da und nicht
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
        /// Der Arbeitsschritt ist misslungen, der Arbeiter geht ohne Ware heim. Zählt zur Ist-Arbeitszeit und zur
        /// vergeblichen
        WorkingInVain,
        /// Wartet, weil die Waren für einen Arbeitsschritt fehlen
        WaitingForInputs,
        /// Zivilisationsmodus: Die fehlenden Waren oder das fehlende Werkzeug holt gerade jemand (der Arbeiter selbst
        /// oder ein Träger des Gebäudes). Das ist der Weg, nicht der Mangel an Waren
        Fetching,
        /// Wartet aus einem anderen Grund (kein Werkzeug, nichts in Reichweite, kein Platz zum Pflanzen ...)
        WaitingOther,
        /// Die Fahne ist voll, der Arbeiter kann seine Ware nicht ablegen
        FlagFull,
        /// Zivilisationsmodus: Der Arbeiter macht Pause zu Hause oder ist auf dem Weg dorthin oder zurück (T107)
        OnBreak
    };

    /// Warum jemand ohne Ware heimkommt
    enum class Failure : uint8_t
    {
        /// Er war am Ziel, aber es brachte nichts (der Fischer hat nichts gefangen)
        NothingCaught,
        /// Das Ziel gibt es nicht mehr oder jemand war schneller (Baum gefällt, Tier weg)
        TargetGone,
        /// Der Weg dorthin ist versperrt
        WayBlocked
    };
    static constexpr unsigned NUM_FAILURES = 3;

    enum class WareFlow : uint8_t
    {
        /// Eingänge, Dünger, Futter und Treibstoff (beim Einlagern) und Werkzeuge und Transportmittel, die kaputtgingen
        Used,
        /// An die Fahne gelegt: alle Waren, wie die Wirtschaftsstatistik zählt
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
        /// Vergebliche Arbeitszeit in GFs (in workedGFs enthalten)
        uint32_t vainGFs = 0;
        /// Wartezeit auf Eingänge in GFs
        uint32_t inputWaitGFs = 0;
        /// Zeit in GFs, in der es stand, weil jemand die Waren holte
        uint32_t fetchGFs = 0;
        /// Wie oft das Gebäude anhalten musste, weil Eingänge fehlten
        uint32_t inputMissingCount = 0;
        /// Zeit in GFs, in der die Fahne voll war
        uint32_t flagFullGFs = 0;
        /// Zeit in GFs, in der der Arbeiter Pause machte, mit den Wegen. Gehört nicht zur Soll-Arbeitszeit
        uint32_t breakGFs = 0;
        /// Gänge nach draußen und wie viele davon warum vergeblich waren (Failure)
        uint32_t trips = 0;
        std::array<uint32_t, NUM_FAILURES> failures{};
        /// Hergestellte Waren
        uint32_t produced = 0;

        /// Produktivität in Prozent (Ist ohne vergebliche / Soll), 0 ohne Soll-Arbeitszeit
        unsigned GetProductivity() const;
        /// Auslastung in Prozent (Ist / Soll, auch vergebliche Arbeit), 0 ohne Soll-Arbeitszeit. Danach richtet sich,
        /// ob ein Gebäude auf etwas wartet
        unsigned GetWorkedPercent() const;
        /// Wartezeit auf Eingänge in Prozent der Soll-Arbeitszeit, 0 ohne Soll-Arbeitszeit
        unsigned GetInputWaitPercent() const;
        /// Zeit für das Holen in Prozent der Soll-Arbeitszeit, 0 ohne Soll-Arbeitszeit
        unsigned GetFetchPercent() const;
    };

    /// Das Gebäude tut ab `gf` etwas anderes. Beginnt das Warten auf Eingänge, zählt es einmal
    void SetMode(Mode mode, unsigned gf);
    Mode GetMode() const { return mode_; }
    /// Ab `gf` läuft ein neuer Arbeitsschritt
    void BeginStep(unsigned gf);
    /// Der Arbeitsschritt hat nichts gebracht: Seine Zeit bis `gf` und der Heimweg danach waren vergeblich
    void FailStep(Failure reason, unsigned gf);
    /// Der Arbeiter geht hinaus zu seinem Ziel
    void CountTrip(unsigned gf);
    void AddWare(WareFlow flow, GoodType good, unsigned gf);
    /// Waren der letzten NUM_MINUTES Minuten bis `gf` mit ihrer Anzahl, die meisten zuerst. Nur Minuten, die nicht vor
    /// `since` beginnen
    std::vector<std::pair<GoodType, unsigned>> GetWares(WareFlow flow, unsigned gf, unsigned since = 0) const;
    /// Summen über die letzten NUM_MINUTES Minuten bis `gf` (mit der laufenden Zeit des aktuellen Zustands). Nur
    /// Minuten, die nicht vor `since` beginnen
    Totals Get(unsigned gf, unsigned since = 0) const;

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
        uint32_t targetGFs = 0, workedGFs = 0, vainGFs = 0, inputWaitGFs = 0, fetchGFs = 0, flagFullGFs = 0;
        uint32_t breakGFs = 0;
        uint16_t inputMissingCount = 0, trips = 0;
        std::array<uint16_t, NUM_FAILURES> failures{};
        std::vector<WareCount> wares;
    };
    static constexpr uint32_t NO_MINUTE = 0xFFFFFFFF;

    /// Ringpuffer, Eintrag i hält die Minute m mit m % NUM_MINUTES == i
    std::array<Minute, NUM_MINUTES> minutes_;
    /// Aktueller Zustand und seit welchem GF
    Mode mode_ = Mode::Off;
    uint32_t since_ = 0;
    /// Beginn des laufenden Arbeitsschritts
    uint32_t stepSince_ = 0;

    /// Die Zählung der Minute (eine ältere im selben Eintrag wird verworfen)
    Minute& At(unsigned minute);
    /// Die Zeit von `from` bis `to` (ohne `to`) im Zustand `mode` zählen
    void AddSpan(Mode mode, unsigned from, unsigned to);
};

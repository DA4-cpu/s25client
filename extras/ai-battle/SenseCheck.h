// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

class GamePlayer;
class GameWorld;

/// Zivilisationsmodus: sucht Zustände, die im Spiel keinen Sinn ergeben, auch wenn jede Regel für sich richtig
/// gerechnet ist (Nutzer 2026-12-31: „Du hast sogar die Zahl der Toten gemeldet, aber warum diese tot sind, hast du nie
/// hinterfragt.“). Beispiele: Siedler hungern neben vollen Lagern, ein Splitter ist wegen Überschuss angehalten,
/// während alle frieren, Baustellen warten auf Leute, obwohl Siedler ohne Arbeit da sind. Jede Zeile „AUFFÄLLIG“ in der
/// Ausgabe muss erklärt oder behoben werden
class SenseCheck
{
public:
    explicit SenseCheck(const GameWorld& world);
    void RunGF(unsigned gf);
    void PrintSummary() const;
    /// Klima und Höhe der Karte: Verteilung auf dem Land und wie schnell sich die Werte ändern. Beispiel: Gibt es
    /// gemäßigte Gebiete, oder nur Extreme mit schmalen Übergängen?
    void PrintMap() const;

private:
    struct NeedSum
    {
        /// Verbraucher-Minuten: alle, unter 50 % erfüllt, und davon die, während die Lager für 10 Minuten genug hätten
        uint64_t consumers = 0, lacking = 0, lackingWithStock = 0;
        /// Dasselbe nur für Soldaten in Militärgebäuden
        uint64_t soldiers = 0, soldiersLacking = 0, soldiersLackingWithStock = 0;
        /// Minuten, in denen das Bedürfnis im Mittel unter 75 % lag, und davon die, in denen alle Gebäude für seine
        /// Waren angehalten waren
        unsigned short_ = 0, allStopped = 0;
        /// Mittlere Erfüllung: Summe und Zahl der Minuten
        uint64_t fulfilment = 0;
        unsigned minutes = 0;
        unsigned dead = 0;
        /// Tote in Minuten, in denen die Lager für 10 Minuten genug hatten
        unsigned deadWithStock = 0;
        /// Ein Gebäude, dessen Bewohner zu wenig hatten: Verbraucher-Minuten unter 50 %, die meisten Verbraucher auf
        /// einmal und die Wege bei der letzten Minute
        struct Place
        {
            uint64_t lacking = 0, mostConsumers = 0;
            std::string text;
        };
        std::map<std::string, Place> places;
    };
    struct PlayerSum
    {
        std::vector<NeedSum> needs;
        unsigned deadSoldiers = 0;
        /// Baustellen-Minuten ohne Fortschritt: seit über 5 Minuten jemand unterwegs
        unsigned sitesPeopleOnTheWay = 0;
        /// Baustellen-Minuten, in denen sie auf jemanden warteten, obwohl Siedler ohne Arbeit da waren, je Grund
        std::map<std::string, unsigned> sitesWithoutPeople;
        /// Minuten hintereinander, in denen Plätze für Soldaten leer waren und keiner dazukam
        unsigned lastSoldiers = 0, minutesWithoutRecruits = 0, longestWithoutRecruits = 0;
        /// Je Gebäudetyp und Grund: Minuten, die er stand, obwohl alle Eingänge da waren und ein Produkt mindestens
        /// doppelt so sehr gebraucht wurde, wie es da ist
        std::map<std::string, unsigned> stoppedButNeeded;
        /// Fisheries (alle 30 Minuten gezählt) und davon die, denen sich zu viele denselben Fischgrund teilen
        unsigned numFisheries = 0, crowdedFisheries = 0;
    };
    void CheckNeeds(const GamePlayer& player, PlayerSum& sum) const;
    void CheckSites(const GamePlayer& player, PlayerSum& sum, unsigned gf) const;
    void CheckStopped(const GamePlayer& player, PlayerSum& sum) const;
    void CheckFisheries(const GamePlayer& player, PlayerSum& sum) const;
    void PrintLine(const GamePlayer& player, const PlayerSum& sum, unsigned minute) const;

    const GameWorld& world_;
    std::vector<PlayerSum> players_;
};

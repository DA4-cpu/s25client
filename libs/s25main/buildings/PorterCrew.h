// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

class nofPorter;
class noBaseBuilding;
class SerializedGameData;

/// Die Träger (Job::Porter), die in einem Gebäude angestellt sind (Zivilisationsmodus, T84 „Transport und Träger“).
/// Lager und Arbeitsgebäude haben je eine solche Gruppe. Sie gehört dem Gebäude, die Figuren gehören der Welt.
/// Wer wann eingestellt wird und was die Träger eines Lagers tragen, entscheidet civ::Haulage
class PorterCrew
{
public:
    /// Alle angestellten Träger, auch die noch auf dem Weg zu ihrem Arbeitsplatz
    const std::vector<nofPorter*>& GetPorters() const { return porters_; }
    unsigned GetNumHired() const { return static_cast<unsigned>(porters_.size()); }
    /// Träger, die gerade im Gebäude sind und nichts zu tun haben
    unsigned GetNumFree() const;
    /// Ein Träger ohne Auftrag im Gebäude, sonst nullptr
    nofPorter* FindFree() const;

    /// Ein eingestellter Träger kommt dazu
    void Add(nofPorter& porter) { porters_.push_back(&porter); }
    /// Ein Träger arbeitet nicht mehr hier
    void Remove(const nofPorter& porter);
    /// Das Gebäude ist zerstört: Alle verlieren ihre Arbeit
    void Dissolve();

    /// Wann zuletzt ein Träger eingestellt wurde
    unsigned GetLastHireGF() const { return lastHireGF_; }
    void SetLastHireGF(unsigned gf) { lastHireGF_ = gf; }
    /// Ein Auftrag ging los, nachdem er so viele GF überfällig war (Lager)
    void AddWait(unsigned gfs, unsigned gf);
    /// So viele GF waren die Aufträge der letzten 10 Minuten im Mittel überfällig, bis jemand losging
    unsigned GetAverageWait() const { return numWaits_ == 0 ? 0u : waitGFs_ / numWaits_; }

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    std::vector<nofPorter*> porters_;
    unsigned lastHireGF_ = 0;
    /// Messung der Wartezeit: Beginn, Zahl der Aufträge und Summe ihrer Wartezeiten seitdem
    unsigned waitSince_ = 0, numWaits_ = 0, waitGFs_ = 0;
};

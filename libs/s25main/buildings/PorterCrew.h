// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/GoodTypes.h"
#include <vector>

class nofPorter;
class noBaseBuilding;
class SerializedGameData;
class Ware;

/// Ein Transportmittel in Gebrauch (T85 „Transportmittel“), z. B. ein Korb, mit dem man noch 1200 Knoten laufen kann
struct GearItem
{
    GoodType ware = GoodType::Nothing;
    unsigned nodesLeft = 0;
};

/// Die Träger (Job::Porter), die in einem Gebäude angestellt sind (Zivilisationsmodus, T84 „Transport und Träger“).
/// Lager und Arbeitsgebäude haben je eine solche Gruppe. Sie gehört dem Gebäude, die Figuren gehören der Welt.
/// Wer wann eingestellt wird und was die Träger eines Lagers tragen, entscheidet civ::Haulage.
/// Dazu gehören die Transportmittel des Gebäudes. Wer losgeht, nimmt eins mit, wenn seine Ladung nicht in die Hände
/// passt, und bringt es zurück. Jeder Knoten, den er damit läuft, nutzt es ab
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
    /// Ein Träger ohne Auftrag im Gebäude, der diese Ware tragen kann (notfalls mit einem Transportmittel, das gerade
    /// im Gebäude ist), sonst nullptr
    nofPorter* FindFreeFor(GoodType good) const;
    /// Der Facharbeiter des Gebäudes, während er selbst etwas holt (sonst nullptr)
    nofPorter* GetCraftsman() const { return craftsman_; }
    void SetCraftsman(nofPorter* craftsman) { craftsman_ = craftsman; }

    /// Ein eingestellter Träger kommt dazu
    void Add(nofPorter& porter) { porters_.push_back(&porter); }
    /// Ein Träger arbeitet nicht mehr hier
    void Remove(const nofPorter& porter);
    /// Das Gebäude ist zerstört: Alle verlieren ihre Arbeit
    void Dissolve();

    /// Transportmittel im Gebäude, die gerade niemand benutzt
    const std::vector<GearItem>& GetGear() const { return gear_; }
    /// Ein neues Transportmittel ist da
    void AddNewGear(GoodType ware);
    /// Jemand bringt sein Transportmittel zurück. Ein abgenutztes ist verloren
    void PutGear(const GearItem& item);
    /// Nimmt das kleinste Transportmittel, das mindestens so viel mehr tragen lässt (Hundertstel), von gleichen das am
    /// stärksten abgenutzte. Gibt es keins, bleibt GearItem::ware GoodType::Nothing
    GearItem TakeGear(unsigned minCapacity);
    /// So viel mehr trägt jemand mit dem besten Transportmittel, das gerade im Gebäude ist (Hundertstel, 0: keins da)
    unsigned GetBestFreeGear() const;
    /// Alle Transportmittel des Gebäudes, auch die gerade benutzten
    std::vector<GearItem> GetAllGear() const;
    /// So viele Transportmittel fehlen (höchstens eins je Platz): Ersatz für jedes, das bald kaputt ist
    /// (civ::Content::GetGearReorderNodes), und eins mehr, wenn in den letzten 10 Minuten jemand mehr hätte mitnehmen
    /// können und keins frei war (GearWasMissing). Bestellte zählen als vorhanden. So bekommt nicht jeder eins, der nur
    /// selten viel trägt. Beispiel: 30 Lagerträger, von denen höchstens 8 zugleich mehr tragen, als in zwei Hände
    /// passt: 8 Transportmittel
    unsigned GetNumMissingGear(unsigned places, unsigned gf) const;
    /// Jemand ging los, hätte mit einem Transportmittel mehr mitnehmen können, und keins war frei
    void GearWasMissing(unsigned gf) { gearMissingGF_ = gf; }
    /// Kann jemand aus dem Gebäude diese Ware tragen, mit den Händen oder mit einem seiner Transportmittel (auch wenn
    /// es gerade unterwegs ist)?
    bool CanCarry(GoodType good) const;
    /// Transportmittel, die für das Gebäude unterwegs sind
    const std::vector<Ware*>& GetOrderedGear() const { return orderedGear_; }
    void AddOrderedGear(Ware& ware) { orderedGear_.push_back(&ware); }
    bool IsOrderedGear(const Ware& ware) const;
    /// False: Die Ware war kein bestelltes Transportmittel
    bool RemoveOrderedGear(const Ware& ware);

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
    nofPorter* craftsman_ = nullptr;
    std::vector<GearItem> gear_;
    std::vector<Ware*> orderedGear_;
    /// Wann zuletzt ein Transportmittel fehlte (GearWasMissing)
    static constexpr unsigned NEVER = 0xFFFFFFFF;
    unsigned gearMissingGF_ = NEVER;
    unsigned lastHireGF_ = 0;
    /// Messung der Wartezeit: Beginn, Zahl der Aufträge und Summe ihrer Wartezeiten seitdem
    unsigned waitSince_ = 0, numWaits_ = 0, waitGFs_ = 0;
};

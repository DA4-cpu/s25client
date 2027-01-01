// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <optional>
#include <vector>

class nofPorter;
class noBaseBuilding;
class SerializedGameData;
class Ware;

namespace civ {
struct Fuel;
struct GearMode;
} // namespace civ

/// Ein Transportmittel in Gebrauch (T85 „Transportmittel“), z. B. ein Korb, mit dem man noch 1200 Knoten laufen kann
struct GearItem
{
    GoodType ware = GoodType::Nothing;
    unsigned nodesLeft = 0;
    /// Unterwegs: Für so viele Knoten hat es noch Futter oder Treibstoff bei sich
    unsigned fuelNodes = 0;
    /// Unterwegs: so benutzt er es (civ::TransportGear::modes), z. B. ein Esel mit Wagen
    uint8_t mode = 0;

    /// Die Werte dieser Art. Nur, wenn es ein Transportmittel ist (ware)
    const civ::GearMode& GetMode() const;
};

/// Vorrat eines Gebäudes an Futter und Treibstoff (fuel in Lua) für seine Transportmittel und Werkzeuge, je Art
/// (civ::Fuel::kind). Eine Ware, die ankommt, zählt sofort als civ::Fuel::WARE_PARTS Teile und nicht mehr zum
/// Inventar. Beispiel: Ein Esel frisst 1 Getreide je 600 Knoten. Für einen Gang von 60 Knoten nimmt er ein Zehntel mit
class FuelStore
{
public:
    /// Vorrat einer Art in Teilen
    unsigned GetParts(unsigned kind) const;
    /// Eine Ware dieser Art kommt dazu
    void AddWare(unsigned kind);
    /// Reicht der Vorrat für so viele Knoten oder Arbeitsschritte?
    bool HasEnough(const civ::Fuel& fuel, unsigned num) const;
    /// Nimmt den Verbrauch für so viele Knoten oder Arbeitsschritte heraus. False: Er reicht nicht, nichts geschieht
    bool Take(const civ::Fuel& fuel, unsigned num);
    /// So viel blieb übrig
    void Return(const civ::Fuel& fuel, unsigned num);

    /// Waren, die für den Vorrat unterwegs sind
    std::vector<Ware*> GetOrdered(unsigned kind) const;
    std::vector<Ware*> GetAllOrdered() const;
    void AddOrdered(unsigned kind, Ware& ware);
    /// Die Art, für die sie bestellt war. Nichts: Sie war nicht für den Vorrat
    std::optional<unsigned> RemoveOrdered(const Ware& ware);
    /// Ganze Waren, die der Vorrat noch füllt (aufgerundet), mit denen unterwegs
    unsigned GetNumStoredAndOrdered(unsigned kind) const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    struct Tank
    {
        unsigned kind = 0, parts = 0;
        std::vector<Ware*> ordered;
    };
    const Tank* Find(unsigned kind) const;
    Tank& Get(unsigned kind);
    std::vector<Tank> tanks_;
};

/// Die Träger (Job::Porter), die in einem Gebäude angestellt sind (Zivilisationsmodus, T84 „Transport und Träger“).
/// Lager und Arbeitsgebäude haben je eine solche Gruppe. Sie gehört dem Gebäude, die Figuren gehören der Welt.
/// Wer wann eingestellt wird und was die Träger eines Lagers tragen, entscheidet civ::Haulage.
/// Dazu gehören die Transportmittel des Gebäudes. Wer losgeht, nimmt eins mit, wenn seine Ladung nicht in die Hände
/// passt, und bringt es zurück. Jeder Knoten, den er damit läuft, nutzt es ab
class PorterCrew
{
public:
    /// isWarehouse: Es sind Lagerträger, sie gehen weiter als die Leute eines Arbeitsgebäudes
    explicit PorterCrew(const bool isWarehouse = false) : isWarehouse_(isWarehouse) {}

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
    /// Jemand bringt sein Transportmittel zurück, mit dem Rest seines Futters. Ein abgenutztes ist verloren
    void PutGear(const GearItem& item);
    /// Reicht der Vorrat an Futter oder Treibstoff, damit jemand damit losgehen kann (civ::Content::GetLongestTrip)?
    /// Transportmittel ohne Verbrauch: ja. Ein Zugtier braucht dafür keinen Wagen, wenn es auch auf dem Rücken trägt
    bool IsReady(const GearItem& item) const;
    /// Vorrat an Futter und Treibstoff, auch für die Werkzeuge des Gebäudes
    FuelStore& GetFuel() { return fuel_; }
    const FuelStore& GetFuel() const { return fuel_; }
    /// Nimmt ein einsatzbereites Transportmittel (IsReady) mit seinem Futter, das mindestens so viel mehr tragen lässt
    /// (Hundertstel): das schnellste, denn damit dauert der Gang am kürzesten. Von gleich schnellen das kleinste, von
    /// gleichen das am stärksten abgenutzte. Gibt es keins, bleibt GearItem::ware GoodType::Nothing. Beispiel: Für 5
    /// Volumen nimmt er den Esel (trägt 4 dazu, 100 %) und nicht den Ochsen mit Wagen (10 dazu, 70 %)
    GearItem TakeGear(unsigned minCapacity);
    /// So viel mehr trägt jemand mit dem besten Transportmittel, das gerade im Gebäude und einsatzbereit ist
    /// (Hundertstel, 0: keins)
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
    /// Lager: Es hat Aufträge, aber noch keinen einzigen Träger, oder sein ältester Auftrag wartet schon urgentDelay.
    /// Der nächste freie Siedler ist für dieses Lager (civ::Haulage::HireFirstPorters)
    bool NeedsFirst() const { return needsFirst_; }
    void SetNeedsFirst(bool needsFirst) { needsFirst_ = needsFirst; }
    /// Ein Auftrag ging los, nachdem er so viele GF überfällig war (Lager)
    void AddWait(unsigned gfs, unsigned gf);
    /// So viele GF waren die Aufträge der letzten 10 Minuten im Mittel überfällig, bis jemand losging
    unsigned GetAverageWait() const { return numWaits_ == 0 ? 0u : waitGFs_ / numWaits_; }

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    /// Reicht der Vorrat, um es so zu benutzen?
    bool IsReady(const civ::GearMode& mode) const;
    bool isWarehouse_;
    std::vector<nofPorter*> porters_;
    nofPorter* craftsman_ = nullptr;
    std::vector<GearItem> gear_;
    std::vector<Ware*> orderedGear_;
    FuelStore fuel_;
    /// Wann zuletzt ein Transportmittel fehlte (GearWasMissing)
    static constexpr unsigned NEVER = 0xFFFFFFFF;
    unsigned gearMissingGF_ = NEVER;
    unsigned lastHireGF_ = 0;
    bool needsFirst_ = false;
    /// Messung der Wartezeit: Beginn, Zahl der Aufträge und Summe ihrer Wartezeiten seitdem
    unsigned waitSince_ = 0, numWaits_ = 0, waitGFs_ = 0;
};

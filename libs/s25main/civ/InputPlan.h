// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace civ {

/// Die Rechnung der Inputverteilung (DESIGN.md „Inputverteilung“, Nutzer 2026-12-24): Sie teilt knappe und reichliche
/// Eingangswaren so auf die Abnehmer auf, dass alle zusammen den höchsten Wert erzeugen. Sie kennt keine Gebäude und
/// Waren, nur Nummern; was sie bedeuten, weiß civ::InputDistribution. Nur ganze Zahlen, auf jedem Rechner gleich.
///
/// Mengen und Arbeitsschritte in Hundertsteln, Werte in Tausendsteln (wie civ::Worth).
///
/// Begriffe:
/// - Vorrat: eine Ware oder die Arbeitszeit eines Gebäudetyps. Beide werden gleich behandelt: Zwei Abnehmer desselben
///   Typs teilen sich seine Arbeitszeit wie eine Ware
/// - Abnehmer: Er macht aus je einer Ware jedes Platzes seine Produkte, z. B. die Kitchen aus Zutat, Wasser und Holz
/// - Restwert: Was 1 Stück wert ist, wenn es übrig bleibt
/// - Verdrängungswert (GetCost): Was verloren geht, wenn 1 Stück woanders fehlt. Ist noch welche übrig, der Restwert.
///   Sonst das Kleinste aus Tausch (ein Abnehmer nimmt eine andere Ware seines Platzes) und Verzicht (ein Abnehmer
///   macht einen Schritt weniger)
/// - Gebot: So viel ist ein Stück einer Ware einem Abnehmer wert. Es bestimmt in der nächsten Rechnung den Wert der
///   Zwischenprodukte. So zählt die ganze Kette, z. B. Mais, Mahlzeit, Mine
class InputPlan
{
public:
    /// Eine Ware eines Platzes: Vorrat und Menge je Arbeitsschritt
    struct Alternative
    {
        unsigned resource = 0;
        int64_t amount = 100;
    };
    using Slot = std::vector<Alternative>;
    /// Was ein Arbeitsschritt bringt: Produkt und Menge je Schritt
    struct Output
    {
        unsigned product = 0;
        int64_t amount = 100;
    };
    struct Consumer
    {
        /// Vorrat an Arbeitszeit (100 = 1 Schritt)
        unsigned workTime = 0;
        std::vector<Slot> slots;
        std::vector<Output> outputs;
    };
    /// So viele Stück sind jemandem je Stück so viel wert
    struct Bid
    {
        int64_t worth = 0;
        int64_t amount = 0;
        bool operator==(const Bid& rhs) const { return worth == rhs.worth && amount == rhs.amount; }
    };
    /// Bedarf an einem oder mehreren Produkten, die ihn gleich gut decken (z. B. alle Äxte), und was davon schon da ist
    struct Demand
    {
        int64_t demand = 0;
        int64_t have = 0;
    };
    struct Resource
    {
        int64_t supply = 0;
        int64_t restWorth = 0;
        /// CalcBids rechnet Gebote für diese Ware (nur für Waren nötig, die jemand herstellt)
        bool wantsBids = false;
    };
    /// Der Wert des nächsten Stücks sinkt mit jedem Stück, das schon da oder geplant ist (`have`):
    /// - fixedWorth: Er ist immer gleich (vom Spieler eingestellt, Wissensmedien)
    /// - bids: Zwischenprodukt. Die Gebote seiner Abnehmer, das höchste zuerst, dahinter ein Zehntel des Grundwerts
    /// - demands (Nummern): Endprodukt. Grundwert × Bedarf ÷ Vorhandenes, zwischen 0,1 und 10, der größte zählt
    struct Product
    {
        int64_t base = 0;
        std::optional<int64_t> fixedWorth;
        bool isIntermediate = false;
        std::vector<Bid> bids;
        std::vector<unsigned> demands;
        int64_t have = 0;
    };

    /// Höchstens so viele Gebote je Ware (mehr werden zusammengefasst)
    static constexpr unsigned MAX_BIDS = 32;

    std::vector<Resource> resources;
    std::vector<Consumer> consumers;
    std::vector<Product> products;
    std::vector<Demand> demands;

    void Compute();

    /// Ergebnis: Arbeitsschritte des Abnehmers, davon mit dieser Ware des Platzes
    int64_t GetSteps(unsigned consumer) const { return steps_[consumer]; }
    int64_t GetStepsWith(unsigned consumer, unsigned slot, unsigned alternative) const;
    /// So viele Stück der Ware bekommt der Platz
    int64_t GetAmountWith(unsigned consumer, unsigned slot, unsigned alternative) const;
    /// Verdrängungswert eines Stücks. Nichts: Es gibt keins, und niemand kann eins abgeben
    std::optional<int64_t> GetCost(unsigned resource) const;
    /// Was niemand bekommt
    int64_t GetLeft(unsigned resource) const { return left_[resource]; }
    /// So viel ist dem Abnehmer ein Stück dieser Ware wert: was er ohne es für die billigste andere Ware des Platzes
    /// ausgeben oder ohne den Arbeitsschritt verlieren würde
    int64_t GetWorthFor(unsigned consumer, unsigned slot, unsigned alternative) const;
    /// Vergebene Portionen (für das Log)
    unsigned GetNumRounds() const { return numRounds_; }

    /// Die Gebote aller Abnehmer je Vorrat mit wantsBids, das höchste zuerst (nach Compute)
    std::vector<std::vector<Bid>> CalcBids() const;
    /// Gebote für eine Ware ordnen: das höchste zuerst, höchstens MAX_BIDS
    static std::vector<Bid> SortBids(std::vector<Bid> bids);

private:
    static constexpr int64_t NONE = -1;
    /// Der Tausch rechnet über so viele Stufen
    static constexpr unsigned NUM_LEVELS = 2;

    enum class How : uint8_t
    {
        None,
        /// Es ist noch welche übrig
        Free,
        /// Ein Abnehmer nimmt eine andere Ware
        Swap,
        /// Ein Abnehmer macht einen Schritt weniger
        Forgo
    };
    struct Price
    {
        int64_t cost = NONE;
        How how = How::None;
        /// Wer sie abgibt (Nummer in entries_) und was er dafür nimmt
        unsigned entry = 0, other = 0;
        bool operator==(const Price& rhs) const
        {
            return cost == rhs.cost && how == rhs.how && entry == rhs.entry && other == rhs.other;
        }
        bool operator!=(const Price& rhs) const { return !(*this == rhs); }
    };
    /// Eine Ware eines Platzes eines Abnehmers
    struct Entry
    {
        unsigned resource = 0, slot = 0, consumer = 0;
        int64_t amount = 100;
        /// Arbeitsschritte mit dieser Ware
        int64_t steps = 0;
    };
    /// Die billigste und die zweitbilligste Ware eines Platzes je Schritt (Nummern in entries_), je Stufe
    struct Cheapest
    {
        int64_t cost = NONE, secondCost = NONE;
        unsigned entry = 0, second = 0;
        bool operator!=(const Cheapest& rhs) const
        {
            return cost != rhs.cost || secondCost != rhs.secondCost || entry != rhs.entry || second != rhs.second;
        }
    };
    struct FlatSlot
    {
        unsigned consumer = 0, begin = 0, end = 0;
        Cheapest cheapest[NUM_LEVELS + 1];
        /// Restwert der Waren, die der Platz bekommt (Schritte × Menge × Restwert, also in Zehntausendsteln)
        int64_t restSum = 0;
    };

    void Prepare();
    /// Wert des nächsten Stücks, wenn `more` Stück dazukommen (auch negativ)
    int64_t GetProductWorth(unsigned product, int64_t more) const;
    /// Wert eines Arbeitsschritts des Abnehmers, wenn `more` Schritte dazukommen (auch negativ)
    int64_t GetStepWorth(unsigned consumer, int64_t more) const;
    /// Bedarf an den Produkten des Abnehmers in Arbeitsschritten (der größte zählt)
    int64_t GetDemandInSteps(unsigned consumer) const;
    /// Kosten je Schritt der billigsten Waren der anderen Plätze
    int64_t GetOtherCosts(unsigned slot) const;
    bool IsFree(unsigned resource) const { return left_[resource] > 0 && left_[resource] >= threshold_[resource]; }
    void UpdatePrices();
    Price CalcPrice(unsigned resource, unsigned level) const;
    Cheapest CalcCheapest(const FlatSlot& slot, unsigned level) const;
    /// Die Preise aller Waren des Abnehmers neu rechnen
    void MarkConsumer(unsigned consumer);
    void MarkAll();
    void AddLeft(unsigned resource, int64_t amount);
    void AddSteps(unsigned entry, int64_t steps);
    /// Die Schritte des Abnehmers und damit seine Produkte ändern sich
    void ChangeSteps(unsigned consumer, int64_t steps);
    /// So viel wie möglich von `amount` beschaffen: aus dem Übrigen, sonst durch Tausch oder Verzicht
    int64_t Take(unsigned resource, int64_t amount, unsigned level);
    /// Dem Abnehmer mit dem größten Gewinn seine nächste Portion geben. onlyLeft: nur Übriges, ohne Preis
    bool GivePortion(bool onlyLeft);
    /// Nimmt ein Abnehmer eine teure Ware, obwohl eine billigere für denselben Platz übrig ist: tauschen, der größte
    /// Vorteil je Stück zuerst
    bool SwapForLeft();

    std::vector<Entry> entries_;
    std::vector<FlatSlot> slots_;
    /// Je Abnehmer: der erste Platz in slots_ (der letzte ist seine Arbeitszeit)
    std::vector<unsigned> firstSlot_;
    std::vector<std::vector<unsigned>> entriesOf_;
    /// Je Produkt die Abnehmer, deren Schritte davon abhängen, wie viel es davon gibt
    std::vector<std::vector<unsigned>> dependentsOf_;
    /// Je Produkt die Summen der Gebote bis zu jedem Gebot
    std::vector<std::vector<int64_t>> bidSums_;
    std::vector<int64_t> steps_, portion_, left_;
    /// Ab so viel gilt eine Ware als übrig: ein Zehntel der kleinsten Portion (sonst entstehen winzige Schritte)
    std::vector<int64_t> threshold_;
    std::vector<int64_t> have_, demandHave_;
    /// Je Abnehmer: Wert eines Schritts am Ende der nächsten Portion und am Anfang der letzten
    std::vector<int64_t> nextWorth_, lastWorth_;
    /// Was sich seit dem letzten UpdatePrices geändert hat: Nur das wird neu gerechnet
    std::vector<char> worthDirty_, blocked_;
    std::vector<char> priceDirty_[NUM_LEVELS + 1], slotDirty_[NUM_LEVELS + 1];
    std::vector<Price> prices_[NUM_LEVELS + 1];
    unsigned numRounds_ = 0;
};

} // namespace civ

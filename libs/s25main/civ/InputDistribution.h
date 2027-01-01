// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/EconomyForecast.h"
#include "civ/InputPlan.h"
#include "civ/RecipeMask.h"
#include "civ/WareValues.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <optional>
#include <vector>

class GamePlayer;
class GameWorld;
class GameWorldBase;
class SerializedGameData;
class Ware;
class noBaseBuilding;
class nobUsual;
struct EconomySnapshot;

namespace civ {

/// Inputverteilung (DESIGN.md „Inputverteilung“, Nutzer 2026-12-24): bestimmt für jede Ware, welches Gebäude und welche
/// Baustelle wie viel davon bekommt, so dass alle zusammen den höchsten Wert erzeugen. Sie gilt für alle Waren und alle
/// Spieler, stellt sich selbst ein und ersetzt im Zivilisationsmodus die alte Warenverteilung (Distributions).
/// Die Gesamtverteilung (WareDistribution) bestimmt, was Gebäude herstellen, die Inputverteilung, woraus.
///
/// Alle INPUT_PLAN_INTERVAL GFs rechnet sie für die nächsten 10 Minuten aus, wie viel jeder Gebäudetyp von jeder Ware
/// bekommt (InputPlan). Alle DISTRIBUTION_INTERVAL GFs verteilt sie danach die Waren der Lager. Eine neue Ware an einer
/// Fahne geht nach denselben Mengen direkt zum Abnehmer (FindClient)
constexpr unsigned INPUT_PLAN_INTERVAL = 600;

/// Wer einen Anteil einer Ware bekommt
struct InputTarget
{
    /// Gebäudetyp. Headquarters: Baustellen (wie in der alten Warenverteilung; ein Hauptquartier verbraucht nichts).
    /// HOUSEHOLDS: die Haushalte eines Standes (T18 „Wohnhäuser“)
    BuildingType building = BuildingType::Headquarters;
    /// Haushalte: Nummer des Standes (Content::GetEstates).
    /// Gebäude, deren Gruppen Verschiedenes nehmen (Mine): die Gruppen, die an ihrem Platz möglich sind, je Gruppe ein
    /// Bit. So bekommt eine Goldmine einen anderen Anteil an der Nahrung als eine Kohlemine. Andere Gebäude: 0
    RecipeMask sources;
    /// Eingang des Gebäudes. Baustellen: Nummer des Baukosten-Eintrags in DistributionData::consumers. Haushalte:
    /// Nummer des Bedürfnisses (Content::GetNeeds)
    uint16_t slot = 0;

    /// Steht für die Haushalte: Ein Lagerhaus nimmt keine Eingänge
    static constexpr BuildingType HOUSEHOLDS = BuildingType::Storehouse;

    bool IsConstruction() const { return building == BuildingType::Headquarters; }
    bool IsHousehold() const { return building == HOUSEHOLDS; }
    bool operator==(const InputTarget& rhs) const
    {
        return building == rhs.building && sources == rhs.sources && slot == rhs.slot;
    }
};

/// Der Anteil eines Abnehmers an einer Ware
struct InputShare
{
    InputTarget target;
    GoodType good = GoodType::Nothing;
    /// So viele Stück in den nächsten 10 Minuten (Hundertstel), geglättet über die letzten Rechnungen
    Amount amount = 0;
    /// Guthaben in Teilen eines Stücks (CREDIT_UNIT): Es wächst mit `amount`, jedes losgeschickte Stück kostet eins
    int64_t credit = 0;
    /// So viel ist dem Abnehmer ein Stück wert (Anzeige)
    Worth worth = 0;
};

/// Vom Spieler festgelegter Anteil (F-177, Nutzer 2026-12-24)
struct InputSetting
{
    GoodType good = GoodType::Nothing;
    /// Gebäudetyp oder Headquarters für Baustellen
    BuildingType building = BuildingType::Headquarters;
    uint8_t percent = 0;
};

class InputDistribution
{
public:
    /// 1 Stück als Guthaben. Alle DISTRIBUTION_INTERVAL GFs (60-mal in 10 Minuten) wächst es um die Menge in
    /// Hundertsteln: Nach 10 Minuten ist für jedes geplante Stück genau eins da
    static constexpr int64_t CREDIT_UNIT = 60 * AMOUNT_UNIT;
    static constexpr uint8_t MAX_PERCENT = 100;

    /// Es gibt einen Plan. Vorher bestellen die Gebäude ihre Waren selbst wie im Originalspiel
    bool IsActive() const { return active_; }
    const std::vector<InputShare>& GetShares() const { return shares_; }
    /// Was 1 Stück als Eingang kostet: der Verdrängungswert der letzten Rechnung. Nichts: kein Plan, oder niemand nimmt
    /// die Ware als Eingang
    std::optional<Worth> GetCost(GoodType good) const;
    const std::vector<InputPlan::Bid>& GetBids(GoodType good) const { return bids_[good]; }
    /// Was der Plan übrig lässt (Hundertstel)
    Amount GetLeft(GoodType good) const { return left_[good]; }

    /// Vom Spieler festgelegter Anteil in Prozent. Nichts: automatisch
    std::optional<uint8_t> GetManualPercent(GoodType good, BuildingType building) const;
    void SetManualPercent(GoodType good, BuildingType building, std::optional<uint8_t> percent);
    /// Anteil des Gebäudetyps (Headquarters: der Baustellen) an allen geplanten Stücken der Ware in Prozent
    unsigned GetPercent(GoodType good, BuildingType building) const;
    /// Geplante Stücke in 10 Minuten (Hundertstel) aller Gebäude des Typs
    Amount GetAmount(GoodType good, BuildingType building) const;
    /// So viel ist dem Gebäudetyp ein Stück wert (das höchste seiner Eingänge)
    Worth GetWorthFor(GoodType good, BuildingType building) const;

    /// Neuer Plan (Regel des Spiels)
    void Update(const GameWorldBase& world, unsigned playerId, const EconomyForecast& forecast,
                const EconomySnapshot& snapshot);
    /// Die Waren der Lager nach den Guthaben verteilen
    void Deliver(GameWorld& world, unsigned playerId);
    /// Zivilisationsmodus: In diesem Gebäude ist gerade jemand frei, der Waren holen kann. Er wartet nicht auf die
    /// nächste Verteilung: Der Eingang, der für die wenigsten Arbeitsschritte reicht, zuerst, davon die Ware mit dem
    /// höchsten Guthaben, sonst eine, die der Plan übrig lässt
    void DeliverTo(GamePlayer& player, nobUsual& building);
    /// So viele Stück dieser Ware bekäme das Gebäude jetzt höchstens für diesen Eingang (Guthaben und was der Plan
    /// übrig lässt). Ob es sie gibt und ob der Eingang Platz hat, zählt nicht
    unsigned CountAvailable(const GameWorldBase& world, const nobUsual& building, unsigned input, GoodType good) const;
    /// Abnehmer für eine Ware an einer Fahne oder eine, die ein Lager auslagert. nullptr: ins Lager
    noBaseBuilding* FindClient(GameWorld& world, const GamePlayer& player, const Ware& ware);
    /// Diese Waren eines Baukosten-Eintrags darf eine Baustelle jetzt bestellen, die beste zuerst
    std::vector<GoodType> GetWaresForSite(const GamePlayer& player, const std::vector<GoodType>& wares) const;
    /// Eine Baustelle hat eine Ware für diesen Eintrag bekommen
    void CountSentToSite(const GamePlayer& player, const std::vector<GoodType>& wares, GoodType good);
    /// Darf ein Haushalt dieses Standes jetzt 1 Stück der Ware für das Bedürfnis aus dem Lager holen? Guthaben der
    /// Haushalte oder was der Plan übrig lässt. take: Er holt es, das Guthaben sinkt. isDying: Dort stirbt sonst bald
    /// jemand. Dann darf das Guthaben unter 0 sinken, wie bei einer fast leeren Werkstatt (isLow). Dafür bekommen die
    /// anderen Haushalte danach weniger, der Anteil aller Haushalte bleibt gleich
    bool TakeForHousehold(const GameWorldBase& world, unsigned estate, unsigned need, GoodType good, bool take,
                          bool isDying);
    /// Hat der Eingang des Gebäudes einen Anteil an der Ware?
    bool HasShare(const nobUsual& building, unsigned input, GoodType good) const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    /// Gebäude eines Typs, die dasselbe können (InputTarget ohne Eingang), und ihre Arbeitszeit in 10 Minuten bei der
    /// letzten Rechnung (Hundertstel eines Arbeitsschritts)
    struct Group
    {
        BuildingType building = BuildingType::Headquarters;
        RecipeMask sources;
        Amount capacity = 0;
    };

    class Builder;
    class Delivery;

    InputShare* FindShare(const InputTarget& target, GoodType good);
    const InputShare* FindShare(const InputTarget& target, GoodType good) const;
    void SetShares(std::vector<InputShare> planned, std::vector<Group> groups);

    bool active_ = false;
    std::vector<InputShare> shares_;
    std::vector<Group> groups_;
    std::vector<InputSetting> settings_;
    helpers::EnumArray<Amount, GoodType> left_{};
    /// Verdrängungswert, -1: nichts
    helpers::EnumArray<Worth, GoodType> costs_{};
    helpers::EnumArray<std::vector<InputPlan::Bid>, GoodType> bids_;
};

/// Verteilt die Inputverteilung die Waren dieses Eingangs? Nicht: Eingänge „nur Überschuss“ (Composter), Dünger,
/// Zuchttiere, Setzlinge des Försters, das eigene Saatgut der Plantagen und die eingebauten Minen des Originalspiels
/// (ein Schritt nimmt irgendeine ihrer Waren). Diese bestellen ihre Waren selbst
bool isManagedInput(const GameWorldBase& world, BuildingType building, unsigned input);
/// Bestellt das Gebäude die Waren dieses Eingangs selbst (kein Plan oder kein verteilter Eingang)?
bool ordersItself(const GameWorldBase& world, const nobUsual& building, unsigned input);

} // namespace civ

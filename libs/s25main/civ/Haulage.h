// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <functional>
#include <unordered_map>
#include <vector>

class GamePlayer;
class GameWorldBase;
class GameWorld;
class noBaseBuilding;
class nobBaseWarehouse;
class nobUsual;
class nofPorter;
class noRoadNode;
class SerializedGameData;
class Ware;

namespace civ {

/// Im Zivilisationsmodus tragen Träger und Facharbeiter aus Gebäuden die Waren (T84 „Transport und Träger“). Es gibt
/// keine Träger auf den Straßen. Ohne den Modus gilt der Transport des Originals
bool usesPorters(const GameWorldBase& world);

/// Stellen für Träger eines Gebäudes: Lager wie in Lua (porters), Arbeitsgebäude wie in Lua oder so viele, dass es mit
/// voller Leistung arbeitet, wenn seine Quellen 18 Knoten entfernt sind:
/// aufgerundet(Waren je Arbeitsschritt * 760 GF / Dauer des Arbeitsschritts), höchstens 3.
/// Beispiel: Die Bakery braucht 1,8 Waren je Schritt, der 1070 GF dauert: 1,8 * 760 / 1070 = 1,3 -> 2 Stellen.
/// Eigenes Saatgut, Dünger, Zuchttiere und Eingänge nur für Überschuss zählen nicht. 0: keine Stellen
unsigned getNumPorterPlaces(const GameWorldBase& world, BuildingType bld);

/// Wer trägt was? Je Spieler: Suche der nächsten Quelle einer bestellten Ware, Aufträge der Lagerträger, Einstellen und
/// Entlassen.
/// - Arbeitsgebäude: Ihre eigenen Leute holen Eingänge, Werkzeuge und Wissensmedien an der nächsten Quelle (Lager oder
///   Ware ohne Ziel an einer Fahne).
/// - Lagerträger: 1. beliefern sie Baustellen und Militärgebäude, 2. sammeln sie Waren ohne Ziel ein, die lange genug
///   an einer Fahne liegen, 3. bringen sie Waren in andere Lager.
/// Ein Gang ist höchstens TransportRules::maxDistance Knoten weit (einfache Strecke). Weiter entfernte Waren kommen in
/// Etappen von Lager zu Lager näher
class Haulage
{
public:
    /// Kann aus diesem Lager genommen werden?
    using WarehouseFilter = std::function<bool(const nobBaseWarehouse&)>;

    /// Verteilt die Aufträge und stellt Träger ein. Jedes Lager ruft es alle INTERVAL GFs auf, nur der erste Aufruf
    /// in dieser Zeit tut etwas
    void Run(GamePlayer& player, unsigned gf);

    /// Bestellt eine der Waren (gleich nah: die erste der Liste) für das Gebäude an der nächsten Quelle. Für ein
    /// Arbeitsgebäude geht sofort jemand los; ohne freie Person wird nichts bestellt. Gibt es die Ware nur weiter
    /// entfernt als erlaubt, kommt sie zuerst in das Lager beim Gebäude (nullptr, sie ist noch nicht bestellt)
    Ware* Order(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                const WarehouseFilter& filter = {});
    /// Eine Bestellung kann nicht geliefert werden: Das Ziel erfährt es, die Ware bleibt ohne Ziel an der Fahne oder
    /// zählt wieder zum Vorrat des Lagers
    void CancelOrder(GamePlayer& player, Ware& ware);

    /// Straßen oder Lager haben sich geändert, gespeicherte Wege gelten nicht mehr
    void NetworkChanged() { ++networkVersion_; }
    unsigned GetNetworkVersion() const { return networkVersion_; }

    /// So viele Waren trägt jeder Träger des Spielers auf einem Gang (Technologien erhöhen sie)
    unsigned GetCapacity(const GamePlayer& player) const;

    /// Nächste Station einer Ware auf dem Weg zu ihrem Ziel: das Ziel, oder für ein Lager, das zu weit weg oder nur mit
    /// dem Schiff erreichbar ist, ein Lager bzw. Hafen auf dem Weg. `from` selbst: Sie wartet hier auf ein Schiff.
    /// nullptr: Es gibt keinen Weg
    noRoadNode* FindNextStop(GamePlayer& player, noRoadNode& from, const Ware& ware) const;
    noRoadNode* FindNextStop(GamePlayer& player, noRoadNode& from, noBaseBuilding& goal) const;
    /// Das nächste Lager, das die Ware nimmt (zuerst eins, das sie sammelt)
    nobBaseWarehouse* FindWarehouseForWare(GamePlayer& player, const noRoadNode& from, GoodType good);

    /// Aufträge eines Lagers, für die bei der letzten Verteilung niemand frei war (für die Anzeige, nicht gespeichert)
    struct WaitingJobs
    {
        unsigned num = 0;
        /// So viele GFs ist der älteste überfällig
        unsigned longest = 0;
    };
    WaitingJobs GetWaitingJobs(const nobBaseWarehouse& warehouse) const;

    /// Jemand aus einem Arbeitsgebäude geht zu einem Lager: Er nimmt Produkte von der eigenen Fahne mit
    void TakeOwnProducts(GamePlayer& player, nofPorter& porter);
    /// Ein Lagerträger geht zurück: Er nimmt Waren ohne Ziel mit, die fast auf seinem Weg liegen
    void TakeReturnFreight(GamePlayer& player, nofPorter& porter, noRoadNode& here);

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

    /// Abstand zweier Verteilungen in GFs
    static constexpr unsigned INTERVAL = 20;

private:
    struct NearestWarehouse
    {
        nobBaseWarehouse* warehouse = nullptr;
        unsigned distance = 0;
    };
    struct Job;

    /// Nächstes Lager jedes Knotens des Straßennetzes in erlaubter Entfernung. Neu berechnet, wenn sich das Netz ändert
    const NearestWarehouse* GetNearestWarehouse(GamePlayer& player, const noRoadNode& node);
    /// Lager, dessen Träger eine Ware an dieser Fahne einsammeln
    nobBaseWarehouse* FindCollector(GamePlayer& player, const noRoadNode& flag, GoodType good);
    std::vector<Job> FindJobs(GamePlayer& player);
    void AssignJobs(GamePlayer& player, std::vector<Job>& jobs);
    static void Give(nofPorter& porter, Job& job);
    /// Weitere Aufträge für denselben Gang, solange er noch etwas tragen kann
    void FillUp(GamePlayer& player, nofPorter& porter, const Job& first, std::vector<Job>& jobs) const;
    /// Stellt Träger in Arbeitsgebäuden ein, die durch das Holen am meisten Arbeitszeit verlieren
    static void HireForBuildings(GamePlayer& player);
    /// Entlässt einen Träger, der kaum trägt, wenn anderswo jemand fehlt
    static void DismissIfNeeded(GamePlayer& player);
    static bool Hire(GamePlayer& player, noBaseBuilding& employer);
    /// Die Ware gibt es nur weit weg: Das Lager beim Ziel bestellt sie
    void Restock(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                 const WarehouseFilter& filter);

    /// GF der nächsten Verteilung und der nächsten Prüfung, ob Arbeitsgebäude Träger brauchen
    unsigned nextRunGF_ = 0, nextHireGF_ = 0;
    /// Zählt die Änderungen am Straßennetz
    unsigned networkVersion_ = 1;
    /// Nächste Lager, berechnet für nearestVersion_ (nicht gespeichert, ergibt sich aus dem Straßennetz)
    std::unordered_map<const noRoadNode*, NearestWarehouse> nearest_;
    unsigned nearestVersion_ = 0;
    std::unordered_map<const nobBaseWarehouse*, WaitingJobs> waiting_;
};

} // namespace civ

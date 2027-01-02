// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

class GamePlayer;
class GameWorldBase;
class GameWorld;
class noBaseBuilding;
class noFlag;
class nobBaseWarehouse;
class nobUsual;
class nofPorter;
class noRoadNode;
class SerializedGameData;
class Ware;

namespace civ {

class Content;
struct BuildingProducts;
struct TransportGear;

/// Im Zivilisationsmodus tragen Träger und Facharbeiter aus Gebäuden die Waren (T84 „Transport und Träger“). Es gibt
/// keine Träger auf den Straßen. Ohne den Modus gilt der Transport des Originals
bool usesPorters(const GameWorldBase& world);

/// Stellen für Träger eines Gebäudes: Lager wie in Lua (porters), Arbeitsgebäude wie in Lua oder so viele, dass es mit
/// voller Leistung arbeitet, wenn seine Quellen 18 Knoten entfernt sind:
/// aufgerundet(Gänge je Arbeitsschritt * 760 GF / Dauer des Arbeitsschritts), höchstens 3.
/// Gerechnet wird ohne Transportmittel: Ein Gang bringt so viele Stück, wie in zwei Hände passen (Tragkraft / Volumen).
/// Beispiel: Ein Gebäude braucht 1,8 Waren mit Volumen 0,6 je Schritt, der 400 GF dauert. 3 Stück passen in einen Gang,
/// also 0,6 Gänge je Schritt: 0,6 * 760 / 400 = 1,1 -> 2 Stellen.
/// Eigenes Saatgut, Dünger, Zuchttiere und Eingänge nur für Überschuss zählen nicht. 0: keine Stellen
unsigned getNumPorterPlaces(const GameWorldBase& world, BuildingType bld);

/// Transportmittel (T85), die einem Arbeitsgebäude Wege sparen, das liebste zuerst. Gerechnet mit vollen Ladungen
/// seiner Eingänge und dem Tempo (civ::GearMode). Nützlich ist eins, wenn es mindestens ein Zehntel der Zeit spart. Am
/// liebsten ist ihm das kleinste davon; ein anderes nur, wenn es damit noch einmal mindestens ein Fünftel spart.
/// Beispiele: Die Mill trägt mit dem Korb 5 statt 3 Getreide, mit dem Handkarren 6: Ihr ist der Korb lieber. Das
/// Sawmill trägt mit dem Handkarren 2 statt 1 Stamm, mit Ochse und Wagen 6, mit dem Korb nur 1: Der Korb nützt ihm
/// nichts
const std::vector<GoodType>& getUsefulGear(const GameWorldBase& world, BuildingType bld);
/// Berechnet getUsefulGear (einmal je Spiel, DistributionData::usefulGear)
std::vector<GoodType> calcUsefulGear(const Content& content, BuildingType bld, const BuildingProducts& products);

/// Wer trägt: Träger eines Lagers, Träger eines Arbeitsgebäudes, Facharbeiter
enum class Carrier : uint8_t
{
    Warehouse,
    Building,
    Craftsman
};
constexpr auto maxEnumValue(Carrier)
{
    return Carrier::Craftsman;
}

/// Kann aus diesem Lager genommen werden?
using WarehouseFilter = std::function<bool(const nobBaseWarehouse&)>;

/// Einschränkungen einer Bestellung (Haulage::Order)
struct OrderLimits
{
    /// Darf die Ware aus diesem Lager kommen? Leer: aus jedem
    WarehouseFilter isWarehouseAllowed;
    /// Von dieser Fahne? Leer: von jeder
    std::function<bool(const noFlag&)> isFlagAllowed;
    /// Gibt es die Ware nur zu weit weg, kommt sie zuerst in das Lager beim Ziel
    bool restocks = true;
};

/// Wer trägt was? Je Spieler: Suche der nächsten Quelle einer bestellten Ware, Aufträge der Lagerträger, Einstellen und
/// Entlassen.
/// - Arbeitsgebäude: Ihre eigenen Leute holen Eingänge, Werkzeuge und Wissensmedien an der nächsten Quelle (Lager oder
///   Ware ohne Ziel an einer Fahne). Ist eine Ware für alle zu schwer, auch mit den Transportmitteln des Gebäudes
///   (z. B. ein IronPlough), bringt sie ein Lagerträger mit seinem Transportmittel.
/// - Lagerträger: 1. beliefern sie Baustellen und Militärgebäude, 2. sammeln sie Waren ohne Ziel ein, die lange genug
///   an einer Fahne liegen, 3. bringen sie Waren in andere Lager.
/// Leute eines Arbeitsgebäudes gehen höchstens TransportRules::maxDistance Knoten weit (einfache Strecke), Lagerträger
/// TransportRules::porterDistance (Nutzer 2026-12-30: „Lager sind ja dafür konzipiert regional fehlende Waren zu
/// holen“). Waren, die noch weiter weg liegen, kommen in Etappen von Lager zu Lager näher. Liegt kein Lager in
/// Reichweite eines Arbeitsgebäudes, bringen ihm Lagerträger, was es selbst nicht holen kann.
/// Tragkraft (T85 „Transportmittel“): Jede Person trägt Waren mit zusammen höchstens TransportRules::capacity Volumen,
/// mit einem Transportmittel mehr. Die Lagerträger bekommen ihre aus einem Lager (SupplyGear)
class Haulage
{
public:
    /// Verteilt die Aufträge und stellt Träger ein. Jedes Lager ruft es alle INTERVAL GFs auf, nur der erste Aufruf
    /// in dieser Zeit tut etwas
    void Run(GamePlayer& player, unsigned gf);

    /// Bestellt eine der Waren (gleich nah: die erste der Liste) für das Gebäude an der nächsten Quelle. Für ein
    /// Arbeitsgebäude geht sofort jemand los; ohne freie Person, die sie tragen kann, wird nichts bestellt. Gibt es die
    /// Ware nur weiter entfernt als erlaubt, kommt sie zuerst in das Lager beim Gebäude (nullptr, sie ist noch nicht
    /// bestellt)
    Ware* Order(GamePlayer& player, const std::vector<GoodType>& candidates, noBaseBuilding& goal,
                const OrderLimits& limits = {});
    /// Kein Lager liegt so nah, dass die Leute dieses Arbeitsgebäudes selbst hingehen, aber ein Lagerträger kommt hin
    bool IsSuppliedByPorters(GamePlayer& player, const noBaseBuilding& building);
    /// Eine Bestellung kann nicht geliefert werden: Das Ziel erfährt es, die Ware bleibt ohne Ziel an der Fahne oder
    /// zählt wieder zum Vorrat des Lagers
    void CancelOrder(GamePlayer& player, Ware& ware);

    /// Haben die Lager des Spielers alles, was dieses Transportmittel verbraucht (Futter, beim Ziehen den Wagen), damit
    /// es mindestens so viel mehr trägt (Hundertstel)? Ohne Verbrauch: ja
    static bool HasFuelFor(const GamePlayer& player, const TransportGear& gear, unsigned minCapacity = 0);
    /// Wie HasFuelFor, aber auch, wenn der Spieler das Fehlende jetzt herstellen kann. Sonst käme der erste Ochse nie:
    /// Ohne Wagen fragt niemand nach ihm, und ohne ihn braucht niemand einen Wagen
    static bool CanGetFuelFor(const GamePlayer& player, const TransportGear& gear);
    /// Bei der letzten Verteilung der Aufträge gab es eine Ware, für die kein Träger das passende Transportmittel hatte
    bool HasTooHeavyWares() const { return !tooHeavy_.empty(); }

    /// Wo eine Ware am nächsten liegt: in einem Lager oder ohne Ziel an einer Fahne
    struct NearestSource
    {
        GoodType good;
        const noRoadNode* node;
        /// Weg vom Gebäude dorthin in Knoten
        unsigned distance;
        /// So viele Stück liegen dort
        unsigned pieces;
    };
    /// Die nächste Quelle jeder dieser Waren für das Gebäude, höchstens TransportRules::maxDistance entfernt. Waren
    /// ohne Quelle fehlen im Ergebnis
    static std::vector<NearestSource> FindSources(GamePlayer& player, const std::vector<GoodType>& wares,
                                                  const noBaseBuilding& goal);

    /// Arbeitsgebäude, die einen Träger einstellen dürfen, und wie viele GFs in 10 Minuten ihr Arbeiter mit Holen
    /// verbringt (ab TransportRules::lossLimit), die meisten zuerst
    static std::vector<std::pair<nobUsual*, unsigned>> GetOpenPorterPlaces(GamePlayer& player);
    /// Stellt einen Träger in diesem Arbeitsgebäude ein. False: Es ist niemand frei
    static bool HireFor(GamePlayer& player, nobUsual& building);
    /// Lager, die Aufträge haben, aber keinen einzigen Träger, oder deren ältester Auftrag schon urgentDelay wartet,
    /// stellen einen ein
    void HireFirstPorters(GamePlayer& player);

    /// Straßen oder Lager haben sich geändert, gespeicherte Wege gelten nicht mehr
    void NetworkChanged() { ++networkVersion_; }
    unsigned GetNetworkVersion() const { return networkVersion_; }

    /// Warum niemand diese Ware an der Fahne holt: Sie ist zu schwer für die Hände, und kein Lager hat ein
    /// Transportmittel dafür. Zurück kommt das kleinste, das reicht. GoodType::Nothing: Das ist nicht der Grund
    GoodType GetMissingGearFor(const GamePlayer& player, GoodType good) const;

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

    /// Zählung der Gänge seit Beginn oder seit dem Laden (für den Bericht der KI, nicht gespeichert)
    struct TripStatistic
    {
        unsigned trips = 0, tripsWithGear = 0, wares = 0;
        /// Gelaufene Knoten
        unsigned nodes = 0;
    };
    TripStatistic& GetTripStatistic(Carrier carrier) { return tripStatistics_[carrier]; }
    const TripStatistic& GetTripStatistic(Carrier carrier) const { return tripStatistics_[carrier]; }

    /// Jemand aus einem Arbeitsgebäude geht zu einem Lager: Er nimmt Produkte von der eigenen Fahne mit
    static void TakeOwnProducts(nofPorter& porter);
    /// Ein Lagerträger geht zurück: Er nimmt Waren ohne Ziel mit, die fast auf seinem Weg liegen
    void TakeReturnFreight(GamePlayer& player, nofPorter& porter, noRoadNode& here);

    /// Einem Haushalt fehlt eine dieser Waren, und kein Lager in seiner Reichweite hat eine: Das Lager, aus dem er sich
    /// versorgt, bestellt 1 Stück der ersten, die ein anderes Lager hat
    /// Ergebnis: diese Ware. Nichts: Kein Lager hat eine
    std::optional<GoodType> SupplyHome(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& home,
                                       const OrderLimits& limits);
    /// Waren, die für diesen Haushalt (SupplyHome) oder ohne Besteller in das Lager unterwegs sind, aus dem er sich
    /// versorgt, je Stück ein Eintrag
    std::vector<GoodType> GetWaresForHome(GamePlayer& player, const noBaseBuilding& home);
    /// Weg über Straßen zum nächsten Lager. Nichts: keins in Reichweite der Lagerträger
    std::optional<unsigned> GetWarehouseDistance(GamePlayer& player, const noRoadNode& node);
    /// Das über die Straßen nächste Lager, nullptr: keins in Reichweite der Lagerträger
    const nobBaseWarehouse* GetWarehouseNear(GamePlayer& player, const noRoadNode& node);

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

    /// building: Seine eigenen Leute holen die Ware. nullptr: Ein Lagerträger bringt sie
    Ware* OrderBy(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal, nobUsual* building,
                  const OrderLimits& limits);
    /// Nächstes Lager jedes Knotens des Straßennetzes in Reichweite der Lagerträger. Neu berechnet, wenn sich das Netz
    /// ändert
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
    /// Hat ein Lager des Spielers (seine Träger oder sein Bestand) ein Transportmittel, mit dem man diese Ware trägt?
    static bool HasGearFor(const GamePlayer& player, GoodType good);
    /// So viel schafft eine Person mit diesem Transportmittel (GearMode::GetPower), wenn sie nur benutzt, wofür Futter
    /// und Wagen in den Lagern sind. 0: gar nicht einsatzbereit
    static unsigned GetPowerWithStock(const GamePlayer& player, const TransportGear& gear);
    /// Fehlende Transportmittel für die Lagerträger (PorterCrew::GetNumMissingGear): aus dem Bestand ihres Lagers,
    /// sonst bringt ein Träger eins aus einem anderen (fromOthers)
    void SupplyGear(GamePlayer& player, unsigned gf, bool fromOthers);
    /// Futter und Treibstoff für die Transportmittel, die in den Lagern stehen: aus dem Bestand ihres Lagers, sonst
    /// bringt ein Träger etwas aus einem anderen (fromOthers)
    void SupplyFuel(GamePlayer& player, bool fromOthers);
    /// Schickt 1 Stück der ersten dieser Waren, die ein anderes Lager hat, in dieses Lager. False: Kein Lager hat eine
    bool TransferTo(GamePlayer& player, const std::vector<GoodType>& wares, nobBaseWarehouse& wh) const;
    /// Bestellte Soldaten (T100, F-287): Schwert, Schild und Beer müssen im selben Lager liegen. Liegt nirgends alles
    /// zusammen, bringen Träger das Fehlende in das Lager, das schon am meisten davon hat
    void SupplyRecruits(GamePlayer& player) const;
    /// Die Ware gibt es nur weit weg: Das Lager beim Ziel bestellt sie, 1 Stück je Aufruf und höchstens so viele, wie
    /// dem Ziel fehlen (noBaseBuilding::GetMissingWares)
    void Restock(GamePlayer& player, const std::vector<GoodType>& wares, noBaseBuilding& goal,
                 const OrderLimits& limits);
    std::optional<GoodType> RestockWarehouse(GamePlayer& player, const std::vector<GoodType>& wares,
                                             nobBaseWarehouse& wh, const noBaseBuilding& customer,
                                             const OrderLimits& limits);
    /// Das Lager, aus dem sich die Bewohner dieses Gebäudes versorgen
    nobBaseWarehouse* GetStoreOfHome(GamePlayer& player, const noBaseBuilding& home);

    /// GF der nächsten Verteilung und der nächsten Prüfung, ob Arbeitsgebäude Träger brauchen
    unsigned nextRunGF_ = 0, nextHireGF_ = 0;
    /// Zählt die Änderungen am Straßennetz
    unsigned networkVersion_ = 1;
    /// Nächste Lager, berechnet für nearestVersion_ (nicht gespeichert, ergibt sich aus dem Straßennetz)
    std::unordered_map<const noRoadNode*, NearestWarehouse> nearest_;
    unsigned nearestVersion_ = 0;
    std::unordered_map<const nobBaseWarehouse*, WaitingJobs> waiting_;
    /// Lager mit einem Auftrag, für den ihre Transportmittel zu klein sind: die schwerste dieser Waren (nicht
    /// gespeichert, bei jeder Verteilung neu bestimmt und sofort verwendet)
    std::vector<std::pair<nobBaseWarehouse*, GoodType>> tooHeavy_;
    helpers::EnumArray<TripStatistic, Carrier> tripStatistics_;
};

} // namespace civ

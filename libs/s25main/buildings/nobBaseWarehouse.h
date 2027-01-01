// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DataChangedObservable.h"
#include "EconomyStatistics.h"
#include "PorterCrew.h"
#include "nobBaseMilitary.h"
#include "variant.h"
#include "gameTypes/GoodsAndPeopleArray.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/VirtualInventory.h"
#include <array>
#include <list>
#include <memory>

class nofCarrier;
class noFigure;
class Ware;
class nobMilitary;
class TradeRoute;

class RoadSegment;
class SerializedGameData;
class noBaseBuilding;
class noRoadNode;
class nofActiveSoldier;
class nofAggressiveDefender;
class nofAttacker;
class nofDefender;
class nofSoldier;
class GameEvent;

namespace gc {
class SetInventorySetting;
class SetAllInventorySettings;
} // namespace gc

/// Ein/Auslagereinstellungsstruktur
struct InventorySettings : GoodsAndPeopleArray<InventorySetting>
{};

/// Grundlegende Warenhausklasse, die alle Funktionen vereint, die für Warenhäuser (HQ, Lagerhaus, Häfen) wichtig sind.
/// Change events: 1=InventorySettings
class nobBaseWarehouse : public nobBaseMilitary, public DataChangedObservable
{
public:
    static constexpr bool isStorehouseGOT(const GO_Type got)
    {
        return got == GO_Type::NobStorehouse || got == GO_Type::NobHarborbuilding || got == GO_Type::NobHq;
    }

protected:
    // Liste von Waren, die noch rausgebracht werden müssen, was im Moment aber nicht möglich ist,
    // weil die Flagge voll ist vor dem Lagerhaus
    std::list<std::unique_ptr<Ware>> waiting_wares;
    // verhindert doppeltes Holen von Waren
    bool fetch_double_protection;
    /// Liste von Figuren, die auf dem Weg zu dem Lagerhaus sind bzw. Soldaten die von ihm kommen
    std::list<noFigure*> dependent_figures;
    /// Liste von Waren, die auf dem Weg zum Lagerhaus sind
    std::list<Ware*> dependent_wares;
    /// Produzier-Träger-Event
    const GameEvent* producinghelpers_event;
    /// Rekrutierungsevent für Soldaten
    const GameEvent* recruiting_event;
    /// Auslagerevent für Waren und Figuren
    const GameEvent* empty_event;
    /// Einlagerevent für Waren und Figuren
    const GameEvent* store_event;

    /// Soldaten-Reserve-Einstellung
    std::array<unsigned, 5> reserve_soldiers_available;            /// einkassierte Soldaten zur Reserve
    std::array<unsigned, 5> reserve_soldiers_available_with_armor; /// how many soldiers of the reserve have armor
    std::array<unsigned, 5> reserve_soldiers_claimed_visual;       /// geforderte Soldaten zur Reserve - visuell
    std::array<unsigned, 5> reserve_soldiers_claimed_real;         /// geforderte Soldaten zur Reserve - real

    /// Inventory of the building, real is the usable amount, visual is the total amount currently in the wh
    VirtualInventory inventory;
    InventorySettings inventorySettingsVisual; /// die Inventar-Einstellungen, visuell
    InventorySettings inventorySettings;       /// die Inventar-Einstellungen, real
    /// Zivilisationsmodus: die hier angestellten Träger
    PorterCrew porters_{true};
    /// Zivilisationsmodus: Aufträge der Träger verteilen (civ::Haulage::Run)
    const GameEvent* porterEvent_ = nullptr;

private:
    /// Von allem, was ein Soldat braucht, liegt hier mindestens 1 Stück
    bool HasRecruitmentWares() const;
    /// Check if soldiers can be recruited
    bool CanRecruitSoldiers();
    /// So viele von den Waren liegen hier zusammen
    unsigned CountWares(const std::vector<GoodType>& wares) const;
    /// Derived classes may use ordered wares immediately, e.g. for sending via ship instead of by road
    /// Return true if so and take ownership of the ware
    virtual bool UseWareAtOnce(std::unique_ptr<Ware>& /*ware*/, noBaseBuilding& /*goal*/) { return false; }
    /// Derived classes may use ordered figures immediately, e.g. for sending via ship instead of by road
    /// Return true if so and take ownership of the figure
    virtual bool UseFigureAtOnce(std::unique_ptr<noFigure>& /*fig*/, noRoadNode& /*goal*/) { return false; }
    /// Prüft verschiedene Verwendungszwecke für eine neuangekommende Ware
    void CheckUsesForNewWare(GoodType gt);
    /// Prüft verschiedene Sachen, falls ein neuer Mensch das Haus betreten hat
    void CheckJobsForNewFigure(Job job);

    friend class gc::SetInventorySetting;
    friend class gc::SetAllInventorySettings;
    /// Verändert Ein/Auslagerungseinstellungen
    void SetInventorySetting(const boost_variant2<GoodType, Job>& what, InventorySetting state);

    /// Verändert alle Ein/Auslagerungseinstellungen einer Kategorie (also Waren oder Figuren)(real)
    void SetAllInventorySettings(bool isJob, const std::vector<InventorySetting>& states);

    /// Lässt einen bestimmten Waren/Job-Typ ggf auslagern
    void CheckOuthousing(const boost_variant2<GoodType, Job>& what);
    void HandleCollectEvent();
    void HandleSendoutEvent();
    void HandleRecrutingEvent();
    /// Bevölkerung: Leute mit diesem Beruf wohnen in Behausungen. Einlagern und Auslagern gilt für sie nicht
    bool LivesInDwelling(Job job) const;
    /// So viele Siedler im Lager werden Soldaten. Jeder verbraucht von jedem Eintrag der Rekrutierung 1 Ware
    void RecruitSoldiers(unsigned count);
    /// Bevölkerung: So viele Soldaten können hier höchstens dazukommen: freie Soldatenplätze, Waren und Siedler, ohne
    /// die Rekruten, die schon unterwegs sind
    unsigned GetMaxRecruits() const;
    void HandleProduceHelperEvent();
    void HandleLeaveEvent();

protected:
    /// Stellt Verteidiger zur Verfügung
    std::unique_ptr<nofDefender> ProvideDefender(nofAttacker& attacker) override;

    void HandleBaseEvent(unsigned id);

    /// Versucht ein Rekrutierungsevent anzumelden, falls ausreichend Waffen und Bier sowie genügend Gehilfen
    /// vorhanden sind (je nach Militäreinstellungen)
    void TryRecruiting();
    /// Versucht Rekrutierungsevent abzumeldne, falls die Bedingungen nicht mehr erfüllt sind (z.B. wenn Ware
    /// rausgetragen wurde o.ä.)
    void TryStopRecruiting();
    /// Recruts a worker of the given job if possible
    bool TryRecruitJob(Job job);
    /// Tool reform: Make workers of the job in the warehouse helpers again
    void ConvertToHelpers(Job job, unsigned count);

    void RemoveFromVisualInventory(const noFigure& figure);
    void AddToVisualInventory(const noFigure& figure);
    void AddToRealInventory(const noFigure& figure);

    nobBaseWarehouse(BuildingType type, MapPoint pos, unsigned char player, Nation nation);
    nobBaseWarehouse(SerializedGameData& sgd, unsigned obj_id);

public:
    void Clear();

    ~nobBaseWarehouse() override;

protected:
    void DestroyBuilding() override;

public:
    void Serialize(SerializedGameData& sgd) const override;

    const Inventory& GetInventory() const;

    /// Adds specified goods and people. If addToPlayer is true,
    /// then they are also added to the owners inventory (for newly created/arrived goods)
    /// Use false for goods, that are only moved between players units. source: where new goods came from (statistic)
    void AddToInventory(const GoodsAndPeopleCounts& what, bool addToPlayer, WareSource source = WareSource::Added);
    void AddToInventory(const PeopleCounts& people, bool addToPlayer);
    void AddToInventory(const GoodCounts& goods, bool addToPlayer, WareSource source = WareSource::Added);
    /// Removes up to maxCount wares of the given (canonical) type which are not yet ordered from the warehouse
    /// and the owners inventory (consumed e.g. by research). Returns the number of wares removed
    unsigned TakeWares(GoodType good, unsigned maxCount, WareUse use);

    /// Gibt Anzahl der Waren bzw. Figuren zurück
    unsigned GetNumRealWares(GoodType type) const { return inventory.real[type]; }
    /// Civilization mode: wares the warehouse holds at most (rttr:SetWarehouseCapacity). 0: any number
    unsigned GetCapacity() const;
    /// Wares in the warehouse and on their way to it
    unsigned GetLoad() const;
    /// A ware of the type may be sent here: the capacity is not reached and the warehouse stores this ware (warehouses
    /// defined in lua store only some). Wares that come into being in the warehouse (start stock, tools of returning
    /// workers ...) are stored anyway
    bool CanStoreWare(GoodType good) const;
    /// Warehouses defined in lua store only wares: no people come here and no helpers are born here
    bool StoresPeople() const;
    unsigned GetNumRealFigures(Job job) const { return inventory.real[job]; }
    unsigned GetNumRealArmoredFigures(ArmoredSoldier job) const { return inventory.real[job]; }
    unsigned GetNumVisualWares(GoodType type) const { return inventory.visual[type]; }
    unsigned GetNumVisualFigures(Job job) const { return inventory.visual[job]; }
    unsigned GetNumVisualArmoredFigures(ArmoredSoldier job) const { return inventory.visual[job]; }

    /// Gibt Ein/Auslagerungseinstellungen zurück
    InventorySetting GetInventorySettingVisual(Job job) const;
    InventorySetting GetInventorySettingVisual(GoodType ware) const;
    InventorySetting GetInventorySetting(Job job) const;
    InventorySetting GetInventorySetting(GoodType ware) const;
    // Convenience functions
    bool IsInventorySettingVisual(const Job job, const EInventorySetting setting) const
    {
        return GetInventorySettingVisual(job).IsSet(setting);
    }
    bool IsInventorySettingVisual(const GoodType ware, const EInventorySetting setting) const
    {
        return GetInventorySettingVisual(ware).IsSet(setting);
    }
    bool IsInventorySetting(const Job job, const EInventorySetting setting) const
    {
        return GetInventorySetting(job).IsSet(setting);
    }
    bool IsInventorySetting(const GoodType ware, const EInventorySetting setting) const
    {
        return GetInventorySetting(ware).IsSet(setting);
    }

    void SetInventorySettingVisual(const boost_variant2<GoodType, Job>& what, InventorySetting state);

    /// Bestellt einen Träger
    void OrderCarrier(noRoadNode& goal, RoadSegment& workplace);
    /// Bestellt irgendeinen Beruf (ggf. stellt er ihn noch mit einem Werkzeug her)
    bool OrderJob(Job job, noRoadNode& goal, bool allow_recruiting);
    /// Bestellt einen Esel
    nofCarrier* OrderDonkey(RoadSegment& road, noRoadNode& goal_flag);
    /// "Bestellt" eine Ware --> gibt den Pointer auf die Ware zurück
    Ware* OrderWare(GoodType good, noBaseBuilding& goal);
    /// Bevölkerung (civ::Population): Siedler ohne Arbeit, die hier wohnen, kommen dazu oder gehen weg. Die Inventur
    /// des Spielers ändert sich nicht
    void AddSettlers(Job job, unsigned count);
    void RemoveSettlers(Job job, unsigned count);
    /// Bevölkerung: Könnten jetzt Soldaten rekrutiert werden? Die Siedler dafür wohnen in Behausungen
    void CheckRecruiting();
    /// Bevölkerung: So viele der bestellten Soldaten (civ::WareDistribution::GetSoldierOrders) kann dieses Lager noch
    /// rekrutieren: Plätze für Soldaten und Waren sind da. Rekruten auf dem Weg hierher zählen schon als Soldaten
    unsigned GetNumOrderedRecruits() const;
    /// Ein freier Siedler wird bestellter Soldat. Wohnt er im Lager, sofort, sonst, wenn er ankommt. False: Niemand ist
    /// frei
    bool RecruitOrdered();
    /// Returns true, if the given job can be recruited. Excludes soldiers and carriers!
    bool CanRecruit(Job job) const;
    /// Tool reform (civilization mode): True if a helper can take the job without a tool
    bool IsRecruitedWithoutTool(Job job) const;
    /// Tool reform, start of a new game: Workers of buildings in the warehouse become helpers and their tools wares,
    /// as the tools are used in the buildings now
    void ConvertWorkersForToolReform();

    /// Wird von den Lagerhaus-Arbeitern aufgerufen, wenn sie ein Ware wieder zurückbringen, die sie vorne nicht ablegen
    /// konnten
    void AddWaitingWare(std::unique_ptr<Ware> ware);
    /// Zivilisationsmodus: die hier angestellten Träger
    PorterCrew* GetPorterCrew() override { return &porters_; }
    /// Beginnt, regelmäßig Aufträge an die Träger zu verteilen (Spielstart oder neues Lager), wenn es das noch nicht
    /// tut
    void StartPorterEvent();
    /// Eine Figur ist hierher unterwegs: ein Träger, der hier arbeiten wird, oder jemand, der hier einzieht
    void GotWorker(Job job, noFigure& worker) override;
    /// Einer der Gehilfen hier wird Träger dieses Lagers und ist sofort da
    void HireOwnPorter();
    /// Ein Transportmittel aus dem Bestand ist ab jetzt für die Träger dieses Lagers da. Wie Werkzeuge in Gebrauch
    /// zählt es nicht mehr zum Inventar
    void UseGear(GoodType gear);
    /// Nimmt 1 Stück aus dem Bestand als Futter oder Treibstoff (civ::Fuel::kind) für die Transportmittel seiner Träger
    void UseFuel(GoodType good, unsigned kind);
    /// Die Ware wartet hier auf ihren Träger. Er nimmt sie mit
    std::unique_ptr<Ware> TakeWaitingWare(Ware& ware);
    /// Eine Ware auf dem Weg in ein anderes Lager wurde hier abgegeben. Sie wird von hier weitergebracht
    virtual void AddWareInTransit(std::unique_ptr<Ware> ware);
    /// So viele Waren dieser Art sind auf dem Weg hierher
    unsigned CountWaresOnTheWay(GoodType good) const;
    /// Waren, die hierher unterwegs sind und die dieser Kunde bestellt hat (Ware::GetOrderedFor), je Stück ein Eintrag.
    /// Ungültig: die, die niemand bestellt hat
    std::vector<GoodType> GetWaresOnTheWayFor(MapPoint customer) const;
    /// So viele Waren warten hier darauf, hinausgetragen zu werden
    unsigned GetNumWaitingWares() const { return static_cast<unsigned>(waiting_wares.size()); }
    /// Wird aufgerufen, wenn von der Fahne vor dem Gebäude ein Rohstoff aufgenommen wurde
    bool FreePlaceAtFlag() override;
    // Eine Ware liegt vor der Flagge des Warenhauses und will rein --> ein Warenhausmitarbeiter muss kommen und sie
    // holen
    void FetchWare();
    // Soll die nächste Ware nicht holen
    void DontFetchNextWare() { fetch_double_protection = true; }

    /// Legt eine Ware im Lagerhaus ab
    void AddWare(std::unique_ptr<Ware> ware) override;
    /// Eine Figur geht ins Lagerhaus
    void AddFigure(std::unique_ptr<noFigure> figure, bool increase_visual_counts = true) override;

    /// Eine bestellte Ware konnte doch nicht kommen
    void WareLost(Ware& ware) override;
    /// Bestellte Ware, die sich noch hier drin befindet, storniert ihre Auslieferung
    void CancelWare(Ware*& ware);
    /// Bestellte Figur, die sich noch ind er Warteschlange befindet, kommt nicht mehr und will rausgehauen werden
    virtual void CancelFigure(noFigure* figure);

    /// Wird aufgerufen, wenn eine neue Ware zum dem Gebäude geliefert wird (nicht wenn sie bestellt wurde vom Gebäude!)
    void TakeWare(Ware* ware) override;

    /// Fügt eine Figur hinzu, die auf dem Weg zum Lagerhaus ist
    void AddDependentFigure(noFigure& figure) override
    {
        RTTR_Assert(!IsDependentFigure(figure));
        dependent_figures.push_back(&figure);
    }
    //// Entfernt eine abhängige Figur wieder aus der Liste
    void RemoveDependentFigure(noFigure& figure) override
    {
        RTTR_Assert(IsDependentFigure(figure));
        dependent_figures.remove(&figure);
    }

    //// Entfernt eine abhängige Ware wieder aus der Liste (wird mit TakeWare hinzugefügt)
    void RemoveDependentWare(Ware& ware)
    {
        RTTR_Assert(IsWareDependent(ware));
        dependent_wares.remove(&ware);
    }
    /// Überprüft, ob Ware abhängig ist
    bool IsWareDependent(const Ware& ware);
    /// Prüft, ob es Waren zum Auslagern gibt
    bool AreWaresToEmpty() const;

    void FigureLeft(const noFigure& fig) override;
    /// Fügt aktiven Soldaten (der aus von einer Mission) zum Militärgebäude hinzu
    void AddActiveSoldier(std::unique_ptr<nofActiveSoldier> soldier) override;
    /// Gibt Gesamtanzahl aller im Lager befindlichen Soldaten zurück
    unsigned GetNumSoldiers() const
    {
        return GetNumRealFigures(Job::Private) + GetNumRealFigures(Job::PrivateFirstClass)
               + GetNumRealFigures(Job::Sergeant) + GetNumRealFigures(Job::Officer) + GetNumRealFigures(Job::General);
    }
    /// Alle Soldaten, die zu diesem Lager gehören: im Lager, in der Reserve, auf dem Weg hierher und die, die es gerade
    /// draußen verteidigen
    unsigned CountOwnSoldiers() const;
    /// Zivilisationsmodus: Ein Soldat stirbt hier an einem Bedürfnis, der mit dem niedrigsten Rang, auch aus der
    /// Reserve. False: Gerade ist keiner da
    bool LoseSoldier();
    /// Order troops of each rank according to `counts` without exceeding `max` in total. The number of soldiers
    /// of each rank that is sent out is subtracted from the corresponding count in `counts` and from `max`.
    void OrderTroops(nobMilitary& goal, std::array<unsigned, NUM_SOLDIER_RANKS>& counts, unsigned& max);

    /// Schickt einen Verteidiger raus, der einem Angreifer in den Weg rennt
    nofAggressiveDefender* SendAggressiveDefender(nofAttacker& attacker) override;
    /// Wird aufgerufen, wenn ein Soldat nicht mehr kommen kann
    void SoldierLost(nofSoldier* soldier) override;

    /// Sind noch Truppen drinne, die dieses Gebäude verteidigen könnten?
    bool DefendersAvailable() const override;

    /// Verändert Reserveeinstellung
    void SetReserveVisual(unsigned rank, unsigned count);
    void SetRealReserve(unsigned rank, unsigned count);

    /// Versucht, die geforderten Reserve-Soldaten bereitzustellen
    void RefreshReserve(unsigned rank);

    /// Gibt Zeiger auf dir Reserve zurück für das GUI
    const unsigned* GetReserveAvailablePointer(unsigned rank) const { return &reserve_soldiers_available[rank]; }
    const unsigned* GetReserveArmoredAvailablePointer(unsigned rank) const
    {
        return &reserve_soldiers_available_with_armor[rank];
    }
    const unsigned* GetReserveClaimedVisualPointer(unsigned rank) const
    {
        return &reserve_soldiers_claimed_visual[rank];
    }
    unsigned GetReserveClaimed(unsigned rank) const { return reserve_soldiers_claimed_real[rank]; }

    /// Available goods of a specific type that can be used for trading
    unsigned GetAvailableWaresForTrading(GoodType gt) const;
    /// Available figures of a specific type that can be used for trading
    unsigned GetAvailableFiguresForTrading(Job job) const;
    /// Starts a trade caravane from this warehouse
    void StartTradeCaravane(const boost_variant2<GoodType, Job>& what, unsigned count, const TradeRoute& tr,
                            nobBaseWarehouse* goal);

    /// For debug only
    bool IsDependentFigure(const noFigure& fig) const;
};

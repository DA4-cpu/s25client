// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Guests.h"
#include "noCoordBase.h"
class FOWObject;
class GameEvent;
class SerializedGameData;

/// Object on the map defined in lua (rttr:AddMapObject, civilization mode) which a workshop collects like the
/// stonemason the granite, e.g. a loam deposit. Each collected ware makes it one size smaller.
/// Objects planted by a plantation grow first: They start with the smallest size and get one size bigger in equal
/// steps until they reach the planted size. Only then they can be collected.
/// Nachwachsendes Vorkommen (regrow in rttr:AddMapObject, T11): Ein natürliches (nicht gepflanztes) Objekt verschwindet
/// nach der letzten Ware nicht. Es bleibt leer stehen und bekommt alle regrow Sekunden eine Ware zurück, bis es wieder
/// so groß ist wie am Anfang. Leer versperrt es nichts: Gebäude, Fahnen, Straßen und neue Pflanzen dürfen auf seinen
/// Knoten, dann ist es endgültig weg.
class noDeposit final : public noCoordBase
{
    /// Index of the map object (civ::Content::GetMapObject)
    uint8_t objIdx;
    /// 0 = smallest size (last ware) .. sizes - 1
    uint8_t state;
    /// Größe, bis zu der das Objekt wächst (gepflanzt) oder nachwächst (natürliches, nachwachsendes Vorkommen)
    uint8_t grownState;
    /// Von einer Plantage gepflanzt: Es wächst nach der Ernte nicht nach
    bool planted_;
    /// Leer: Alle Waren sind gesammelt, es wächst nach (state ist dann 0)
    bool empty_;
    /// Wachstumstempo in Prozent: Wachstumswert des Knotens (Klima, T9), mit Dünger gepflanzt mal dessen growthSpeed
    uint16_t growthSpeed_;
    /// Mit Dünger gepflanzt: Es wächst schneller und bringt mehr Ernte
    bool fertilized_;
    /// Next growth step or nullptr if grown
    const GameEvent* growEvent;
    /// Die nächste Ware wächst nach oder nullptr, wenn das Vorkommen voll ist
    const GameEvent* regrowEvent_;
    /// Gäste auf dem Objekt (es ist ihr Wirt), nur wenn es gewachsen ist
    civ::GuestList guests_;

    void HandleRegrowEvent();
    /// Bauplätze rundum und Übersichtskarte, nachdem es leer geworden oder nicht mehr leer ist
    void EmptyStateChanged();
    /// Meldet den Bauplatz, wenn eine wilde Pflanze (overbuild) leer wird, wieder Waren hat oder verschwindet: Für den
    /// Spieler ändert er sich nicht, für die KI schon (AIInterface::GetBuildingQuality)
    void NotifyAboutBuildingPlace() const;

public:
    noDeposit(MapPoint pos, unsigned objIdx, unsigned state);
    noDeposit(SerializedGameData& sgd, unsigned obj_id);
    /// New planted object of the map object (index): Smallest size, grows to its plantSize within its growTime.
    /// growthSpeed: Wachstumstempo in Prozent, 50 braucht doppelt so lange (Klima), 150 wächst 1,5-mal so schnell.
    /// fertilized: mit Dünger gepflanzt (rttr:SetFertilizer), sein Tempo steckt schon in growthSpeed
    static noDeposit* CreatePlanted(MapPoint pos, unsigned objIdx, unsigned growthSpeed = 100, bool fertilized = false);

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;
    void HandleEvent(unsigned id) override;

    GO_Type GetGOT() const final { return GO_Type::Deposit; }

    void Draw(DrawPoint drawPt) override;

    /// Nur Fahnen daneben, keine Straße und kein Gebäude darauf. Figuren laufen trotzdem hindurch wie durch Bäume
    /// (PathConditionHuman, Nutzer 2026-12-15, F-109). Was überbaut werden darf, versperrt nichts
    BlockingManner GetBM() const override
    {
        return CanBeOverbuilt() ? BlockingManner::None : BlockingManner::FlagsAround;
    }
    /// Pflanzen und Bäume dürfen nur auf ein leeres Vorkommen
    bool CanBeReplaced() const override { return empty_; }
    /// Gebäude, Fahnen und Straßen dürfen auf ein leeres Vorkommen (Nutzer 2026-12-24) und auf ein natürliches
    /// Vorkommen mit overbuild = true (wilde Pflanzen, T58, Nutzer 2026-12-26), auch wenn es Waren hat. Dann ist es
    /// weg. Felder, die eine Plantage gepflanzt hat, sind geschützt
    bool CanBeOverbuilt() const;

    std::unique_ptr<FOWObject> CreateFOWObject() const override;

    unsigned GetObjectIdx() const { return objIdx; }
    /// Current size: 0 = smallest (one ware left). Ein leeres Vorkommen hat auch die Größe 0, siehe GetAmount
    unsigned GetSize() const { return state; }
    /// Waren, die gerade da sind (0: leer)
    unsigned GetAmount() const { return empty_ ? 0u : state + 1u; }
    /// Waren, wenn das Objekt fertig gewachsen oder wieder voll ist
    unsigned GetFullAmount() const { return grownState + 1u; }
    /// Waren, mit denen die KI auf Dauer rechnet: Ein nachwachsendes Vorkommen wird immer wieder voll
    unsigned GetLastingAmount() const { return Regrows() ? GetFullAmount() : GetAmount(); }
    /// Verschwindet das Objekt mit der nächsten Ware? Nachwachsende Vorkommen bleiben leer stehen
    bool DisappearsWithNextWare() const { return state == 0 && !Regrows(); }
    /// GFs je Ware, die nachwächst. 0: Es wächst nicht nach. Eine wilde Feldpflanze wächst nach dem Klima an ihrem
    /// Knoten (T9): Bei 50 % Wachstum braucht sie doppelt so lange wie regrow
    unsigned GetRegrowGFs() const;
    /// Nachwachsendes Vorkommen (natürlich entstanden und regrow in rttr:AddMapObject)
    bool Regrows() const { return GetRegrowGFs() > 0; }
    /// Alle Waren sind gesammelt, es wächst nach
    bool IsEmpty() const { return empty_; }
    /// Es sind Waren da, die gesammelt werden können (nicht leer, und gepflanzt erst, wenn es gewachsen ist)
    bool CanBeCollected() const { return !empty_ && !IsGrowing(); }
    /// True while a planted object grows (it can not be collected yet)
    bool IsGrowing() const { return growEvent != nullptr; }
    /// Mit Dünger gepflanzt
    bool IsFertilized() const { return fertilized_; }
    /// Von einer Plantage gepflanzt (kein natürliches Vorkommen)
    bool IsPlanted() const { return planted_; }
    /// Collect one ware: one size smaller. Ein nachwachsendes Vorkommen ist nach der letzten Ware leer. Verschwindet
    /// das Objekt mit dieser Ware (DisappearsWithNextWare), entfernt es der Aufrufer
    void Collect();
    civ::GuestList& GetGuests() { return guests_; }
    const civ::GuestList& GetGuests() const { return guests_; }
};

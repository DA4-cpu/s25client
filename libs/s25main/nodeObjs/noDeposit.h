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
class noDeposit final : public noCoordBase
{
    /// Index of the map object (civ::Content::GetMapObject)
    uint8_t objIdx;
    /// 0 = smallest size (last ware) .. sizes - 1
    uint8_t state;
    /// Size the object grows to (only while growing)
    uint8_t grownState;
    /// Wachstumstempo in Prozent (mit Dünger gepflanzt: mehr als 100)
    uint16_t growthSpeed_;
    /// Next growth step or nullptr if grown
    const GameEvent* growEvent;
    /// Gäste auf dem Objekt (es ist ihr Wirt), nur wenn es gewachsen ist
    civ::GuestList guests_;

public:
    noDeposit(MapPoint pos, unsigned objIdx, unsigned state);
    noDeposit(SerializedGameData& sgd, unsigned obj_id);
    /// New planted object of the map object (index): Smallest size, grows to its plantSize within its growTime.
    /// growthSpeed: Wachstumstempo in Prozent, 150 wächst 1,5-mal so schnell (Dünger, rttr:SetFertilizer)
    static noDeposit* CreatePlanted(MapPoint pos, unsigned objIdx, unsigned growthSpeed = 100);

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;
    void HandleEvent(unsigned id) override;

    GO_Type GetGOT() const final { return GO_Type::Deposit; }

    void Draw(DrawPoint drawPt) override;

    /// Nur Fahnen daneben, keine Straße und kein Gebäude darauf. Figuren laufen trotzdem hindurch wie durch Bäume
    /// (PathConditionHuman, Nutzer 2026-12-15, F-109)
    BlockingManner GetBM() const override { return BlockingManner::FlagsAround; }

    std::unique_ptr<FOWObject> CreateFOWObject() const override;

    unsigned GetObjectIdx() const { return objIdx; }
    /// Current size: 0 = smallest (one ware left)
    unsigned GetSize() const { return state; }
    /// True if only one ware is left (the object disappears after collecting it)
    bool IsSmall() const { return state == 0; }
    /// True while a planted object grows (it can not be collected yet)
    bool IsGrowing() const { return growEvent != nullptr; }
    /// Mit Dünger gepflanzt und noch im Wachsen
    bool IsFertilized() const { return IsGrowing() && growthSpeed_ > 100u; }
    /// Collect one ware: one size smaller
    void Collect();
    civ::GuestList& GetGuests() { return guests_; }
    const civ::GuestList& GetGuests() const { return guests_; }
};

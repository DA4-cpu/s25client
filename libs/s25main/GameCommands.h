// Copyright (C) 2005 - 2024 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GameCommand.h"
#include "civ/WareDistribution.h"
#include "helpers/serializeContainers.h"
#include "helpers/serializeEnums.h"
#include "helpers/serializePoint.h"
#include "variant.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Direction.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/PactTypes.h"
#include "gameTypes/SettingsTypes.h"
#include "gameTypes/TempleProductionMode.h"
#include "gameData/MilitaryConsts.h"
#include "s25util/Serializer.h"
#include <array>
#include <cstdint>
#include <utility>
#include <vector>
class GameWorld;

namespace gc {

namespace detail {
    inline uint8_t popSoldierRank(Serializer& ser)
    {
        const auto rank = ser.PopUnsignedChar();
        if(rank > MAX_MILITARY_RANK)
            throw helpers::makeOutOfRange(rank, MAX_MILITARY_RANK);
        return rank;
    }
} // namespace detail

/// Basisklasse für sämtliche GameCommands mit Koordinaten
class Coords : public GameCommand
{
    GC_FRIEND_DECL;

protected:
    /// Koordinaten auf der Map, die dieses Command betreffen
    const MapPoint pt_;
    Coords(const GCType gst, const MapPoint pt) : GameCommand(gst), pt_(pt) {}
    Coords(const GCType gst, Serializer& ser) : GameCommand(gst), pt_(helpers::popPoint<MapPoint>(ser)) {}

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushPoint(ser, pt_);
    }
};

/// Flagge setzen
class SetFlag : public Coords
{
    GC_FRIEND_DECL;

protected:
    SetFlag(const MapPoint pt) : Coords(GCType::SetFlag, pt) {}
    SetFlag(Serializer& ser) : Coords(GCType::SetFlag, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Flagge zerstören
class DestroyFlag : public Coords
{
    GC_FRIEND_DECL;

protected:
    DestroyFlag(const MapPoint pt) : Coords(GCType::DestroyFlag, pt) {}
    DestroyFlag(Serializer& ser) : Coords(GCType::DestroyFlag, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Straße bauen
class BuildRoad : public Coords
{
    GC_FRIEND_DECL;
    /// Boot-Straße oder nicht?
    const bool boat_road;
    /// Beschreibung der Straße mittels einem Array aus Richtungen
    std::vector<Direction> route;

protected:
    BuildRoad(const MapPoint pt, bool boat_road, std::vector<Direction> route)
        : Coords(GCType::BuildRoad, pt), boat_road(boat_road), route(std::move(route))
    {}
    BuildRoad(Serializer& ser);

public:
    void Serialize(Serializer& ser) const override;

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Straße zerstören
class DestroyRoad : public Coords
{
    GC_FRIEND_DECL;
    /// Richtung in der von der Flagge an x;y aus gesehen die Straße zerstört werden soll
    const Direction start_dir;

protected:
    DestroyRoad(const MapPoint pt, const Direction start_dir) : Coords(GCType::DestroyRoad, pt), start_dir(start_dir) {}
    DestroyRoad(Serializer& ser);

public:
    void Serialize(Serializer& ser) const override;

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Straße aufwerten
class UpgradeRoad : public Coords
{
    GC_FRIEND_DECL;
    /// Richtung in der von der Flagge an x;y aus gesehen die Straße zerstört werden soll
    const Direction start_dir;

protected:
    UpgradeRoad(const MapPoint pt, const Direction start_dir) : Coords(GCType::UpgradeRoad, pt), start_dir(start_dir) {}
    UpgradeRoad(Serializer& ser);

public:
    void Serialize(Serializer& ser) const override;

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Warenverteilung ändern
class ChangeDistribution : public GameCommand
{
    GC_FRIEND_DECL;
    /// Daten der Distribution (einzelne Prozente der Waren in Gebäuden)
    Distributions data;

protected:
    ChangeDistribution(const Distributions& data) : GameCommand(GCType::ChangeDistribution), data(data) {}
    ChangeDistribution(Deserializer& ser);

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushContainer(ser, data);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Baureihenfolge ändern
class ChangeBuildOrder : public GameCommand
{
    GC_FRIEND_DECL;
    /// Ordnungs-Typ
    const bool useCustomBuildOrder;
    /// Daten der BuildOrder
    BuildOrders data;

protected:
    ChangeBuildOrder(const bool useCustomBuildOrder, const BuildOrders& data)
        : GameCommand(GCType::ChangeBuildOrder), useCustomBuildOrder(useCustomBuildOrder), data(data)
    {}
    ChangeBuildOrder(Deserializer& ser);

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushBool(useCustomBuildOrder);
        for(auto i : data)
            helpers::pushEnum<uint8_t>(ser, i);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Baustelle setzen
class SetBuildingSite : public Coords
{
    GC_FRIEND_DECL;
    /// Art des Gebäudes, was gebaut werden soll
    const BuildingType bt;

protected:
    SetBuildingSite(const MapPoint pt, const BuildingType bt) : Coords(GCType::SetBuildingsite, pt), bt(bt) {}
    SetBuildingSite(Serializer& ser) : Coords(GCType::SetBuildingsite, ser), bt(helpers::popEnum<BuildingType>(ser)) {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        helpers::pushEnum<uint8_t>(ser, bt);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Gebäude zerstören
class DestroyBuilding : public Coords
{
    GC_FRIEND_DECL;

protected:
    DestroyBuilding(const MapPoint pt) : Coords(GCType::DestroyBuilding, pt) {}
    DestroyBuilding(Serializer& ser) : Coords(GCType::DestroyBuilding, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Set the desired garrison size of a military building
class SetTroopLimit : public Coords
{
    GC_FRIEND_DECL;
    const uint8_t rank;
    const uint32_t count;

protected:
    SetTroopLimit(const MapPoint pt, const uint8_t rank, const uint32_t count)
        : Coords(GCType::SetTroopLimit, pt), rank(rank), count(count)
    {}
    SetTroopLimit(Serializer& ser)
        : Coords(GCType::SetTroopLimit, ser), rank(detail::popSoldierRank(ser)), count(ser.PopUnsignedInt())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushUnsignedChar(rank);
        ser.PushUnsignedInt(count);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Transportreihenfolge ändern
class ChangeTransport : public GameCommand
{
    GC_FRIEND_DECL;
    /// Daten der Distribution (einzelne Prozente der Waren in Gebäuden)
    TransportOrders data;

protected:
    ChangeTransport(const TransportOrders& data) : GameCommand(GCType::ChangeTransport), data(data) {}
    ChangeTransport(Deserializer& ser);

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushContainer(ser, data);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Transportreihenfolge ändern
class ChangeMilitary : public GameCommand
{
    GC_FRIEND_DECL;
    /// Daten der Distribution (einzelne Prozente der Waren in Gebäuden)
    MilitarySettings data;

protected:
    ChangeMilitary(const MilitarySettings& data) : GameCommand(GCType::ChangeMilitary), data(data) {}
    ChangeMilitary(Serializer& ser) : GameCommand(GCType::ChangeMilitary) { helpers::popContainer(ser, data); }

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushContainer(ser, data);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Werkzeugeinstellungen ändern
class ChangeTools : public GameCommand
{
    GC_FRIEND_DECL;
    /// Daten der Distribution (einzelne Prozente der Waren in Gebäuden)
    ToolSettings data;

    helpers::EnumArray<int8_t, Tool> orders;

protected:
    ChangeTools(const ToolSettings& data, const int8_t* order_delta = nullptr);
    ChangeTools(Serializer& ser) : GameCommand(GCType::ChangeTools)
    {
        helpers::popContainer(ser, data);
        helpers::popContainer(ser, orders);
    }

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushContainer(ser, data);
        helpers::pushContainer(ser, orders);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Geologen rufen
class CallSpecialist : public Coords
{
    GC_FRIEND_DECL;
    const Job job;

protected:
    CallSpecialist(const MapPoint pt, Job job) : Coords(GCType::CallSpecialist, pt), job(job) {}
    CallSpecialist(Serializer& ser) : Coords(GCType::CallSpecialist, ser), job(helpers::popEnum<Job>(ser)) {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        helpers::pushEnum<uint8_t>(ser, job);
    }
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Basisklasse für beide Angriffstypen
class BaseAttack : public Coords
{
    GC_FRIEND_DECL;

protected:
    /// Anzahl der Soldaten
    const uint32_t soldiers_count;
    /// Starke Soldaten oder schwache Soldaten?
    const bool strong_soldiers;

    BaseAttack(const GCType gst, const MapPoint pt, const uint32_t soldiers_count, bool strong_soldiers)
        : Coords(gst, pt), soldiers_count(soldiers_count), strong_soldiers(strong_soldiers)
    {}
    BaseAttack(const GCType gst, Serializer& ser)
        : Coords(gst, ser), soldiers_count(ser.PopUnsignedInt()), strong_soldiers(ser.PopBool())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushUnsignedInt(soldiers_count);
        ser.PushBool(strong_soldiers);
    }
};

/// Angriff starten
class Attack : public BaseAttack
{
    GC_FRIEND_DECL;

protected:
    Attack(const MapPoint pt, const uint32_t soldiers_count, bool strong_soldiers)
        : BaseAttack(GCType::Attack, pt, soldiers_count, strong_soldiers)
    {}
    Attack(Serializer& ser) : BaseAttack(GCType::Attack, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// See-Angriff starten
class SeaAttack : public BaseAttack
{
    GC_FRIEND_DECL;

protected:
    SeaAttack(const MapPoint pt, const uint32_t soldiers_count, bool strong_soldiers)
        : BaseAttack(GCType::SeaAttack, pt, soldiers_count, strong_soldiers)
    {}
    SeaAttack(Serializer& ser) : BaseAttack(GCType::SeaAttack, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Goldzufuhr in einem Gebäude stoppen/erlauben
class SetCoinsAllowed : public Coords
{
    GC_FRIEND_DECL;
    const bool enabled;

protected:
    SetCoinsAllowed(const MapPoint pt, bool enabled) : Coords(GCType::SetCoinsAllowed, pt), enabled(enabled) {}
    SetCoinsAllowed(Serializer& ser) : Coords(GCType::SetCoinsAllowed, ser), enabled(ser.PopBool()) {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(enabled);
    }
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Allow/stop armor delivery to building
class SetArmorAllowed : public Coords
{
    GC_FRIEND_DECL;
    const bool enabled;

protected:
    SetArmorAllowed(const MapPoint pt, bool enabled) : Coords(GCType::SetArmorAllowed, pt), enabled(enabled) {}
    SetArmorAllowed(Serializer& ser) : Coords(GCType::SetArmorAllowed, ser), enabled(ser.PopBool()) {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(enabled);
    }
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Produktivität in einem Gebäude deaktivieren/aktivieren
class SetProductionEnabled : public Coords
{
    GC_FRIEND_DECL;
    const bool enabled;

protected:
    SetProductionEnabled(const MapPoint pt, bool enabled) : Coords(GCType::SetProductionEnabled, pt), enabled(enabled)
    {}
    SetProductionEnabled(Serializer& ser) : Coords(GCType::SetProductionEnabled, ser), enabled(ser.PopBool()) {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(enabled);
    }
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Produktivität in einem Gebäude deaktivieren/aktivieren
class NotifyAlliesOfLocation : public Coords
{
    GC_FRIEND_DECL;

protected:
    NotifyAlliesOfLocation(const MapPoint pt) : Coords(GCType::NotifyAlliesOfLocation, pt) {}
    NotifyAlliesOfLocation(Serializer& ser) : Coords(GCType::NotifyAlliesOfLocation, ser) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Einlagerungseinstellungen von einem Lagerhaus verändern
class SetInventorySetting : public Coords
{
    GC_FRIEND_DECL;
    boost_variant2<GoodType, Job> what;
    InventorySetting state;

protected:
    SetInventorySetting(const MapPoint pt, boost_variant2<GoodType, Job> what, const InventorySetting state)
        : Coords(GCType::SetInventorySetting, pt), what(what), state(state)
    {}
    SetInventorySetting(Serializer& ser) : Coords(GCType::SetInventorySetting, ser)

    {
        if(ser.PopBool())
            what = helpers::popEnum<Job>(ser);
        else
            what = helpers::popEnum<GoodType>(ser);
        state = static_cast<InventorySetting>(ser.PopUnsignedChar());
    }

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushBool(holds_alternative<Job>(what));
        visit([&ser](auto type) { helpers::pushEnum<std::underlying_type_t<decltype(type)>>(ser, type); }, what);
        ser.PushUnsignedChar(static_cast<uint8_t>(state));
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Alle Einlagerungseinstellungen (für alle Menschen oder Waren) von einem Lagerhaus verändern
class SetAllInventorySettings : public Coords
{
    GC_FRIEND_DECL;
    /// Kategorie (Waren, Menschen), Status (Einlagern/Auslagern), type (welche Ware, welcher Mensch)
    const bool isJob;
    std::vector<InventorySetting> states;

protected:
    SetAllInventorySettings(const MapPoint pt, bool isJob, std::vector<InventorySetting> states)
        : Coords(GCType::SetAllInventorySettings, pt), isJob(isJob), states(std::move(states))
    {}
    SetAllInventorySettings(Deserializer& ser);

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushBool(isJob);
        RTTR_Assert(states.size() == (isJob ? helpers::NumEnumValues_v<Job> : helpers::NumEnumValues_v<GoodType>));
        for(auto state : states)
            ser.PushUnsignedChar(static_cast<uint8_t>(state));
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Verändert die Reserve im HQ auf einen bestimmten Wert
class ChangeReserve : public Coords
{
    GC_FRIEND_DECL;
    /// Rang des Soldaten, der verändert werden soll
    const uint8_t rank;
    /// Anzahl der Reserve für diesen Rang
    const uint32_t count;

protected:
    ChangeReserve(const MapPoint pt, const uint8_t rank, const uint32_t count)
        : Coords(GCType::ChangeReserve, pt), rank(rank), count(count)
    {}
    ChangeReserve(Serializer& ser)
        : Coords(GCType::ChangeReserve, ser), rank(detail::popSoldierRank(ser)), count(ser.PopUnsignedInt())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushUnsignedChar(rank);
        ser.PushUnsignedInt(count);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Alle Fahnen zerstören
class CheatArmageddon : public GameCommand
{
    GC_FRIEND_DECL;

protected:
    CheatArmageddon() : GameCommand(GCType::CheatArmageddon) {}
    CheatArmageddon(Serializer& /*ser*/) : GameCommand(GCType::CheatArmageddon) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Aufgeben
class Surrender : public GameCommand
{
    GC_FRIEND_DECL;

protected:
    Surrender() : GameCommand(GCType::Surrender) {}
    Surrender(Serializer& /*ser*/) : GameCommand(GCType::Surrender) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Civilization mode: Set the technology to research (or stop researching)
class SetResearch : public GameCommand
{
    GC_FRIEND_DECL;

public:
    /// Value of techIdx to stop the current research
    static constexpr uint16_t STOP_RESEARCH = 0xFFFF;

private:
    const uint16_t techIdx;

protected:
    SetResearch(uint16_t techIdx) : GameCommand(GCType::SetResearch), techIdx(techIdx) {}
    SetResearch(Serializer& ser) : GameCommand(GCType::SetResearch), techIdx(ser.PopUnsignedShort()) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushUnsignedShort(techIdx);
    }
};

/// Civilization mode, tool reform: Set the regulator "Werkzeuge" (priority 0..10 per tool material)
class SetToolMaterialPriorities : public GameCommand
{
    GC_FRIEND_DECL;
    const std::vector<uint8_t> values;

protected:
    SetToolMaterialPriorities(std::vector<uint8_t> values)
        : GameCommand(GCType::SetToolMaterialPriorities), values(std::move(values))
    {}
    SetToolMaterialPriorities(Serializer& ser) : GameCommand(GCType::SetToolMaterialPriorities), values(popValues(ser))
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushUnsignedChar(static_cast<uint8_t>(values.size()));
        for(const uint8_t value : values)
            ser.PushUnsignedChar(value);
    }

private:
    static std::vector<uint8_t> popValues(Serializer& ser)
    {
        std::vector<uint8_t> result(ser.PopUnsignedChar());
        for(uint8_t& value : result)
            value = ser.PopUnsignedChar();
        return result;
    }
};

/// AI of the civilization mode: mark the woodcutter (or its building site) at the point as clearing the land (no
/// forester, demolished when no trees are left) or as a woodcutter for good. Kept in the savegame
class SetClearingWoodcutter : public Coords
{
    GC_FRIEND_DECL;
    const bool clearing;

protected:
    SetClearingWoodcutter(const MapPoint pt, bool clearing)
        : Coords(GCType::SetClearingWoodcutter, pt), clearing(clearing)
    {}
    SetClearingWoodcutter(Serializer& ser) : Coords(GCType::SetClearingWoodcutter, ser), clearing(ser.PopBool()) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(clearing);
    }
};

/// Civilization mode: settings of the distribution of all wares (Gesamtverteilung): values from the forecast or the
/// number of wares, and the settings of the wares given (value and stop automatic or by the player)
class SetWareDistribution : public GameCommand
{
    GC_FRIEND_DECL;

public:
    using Settings = std::vector<std::pair<GoodType, civ::WareSetting>>;

private:
    const bool usesForecast;
    const Settings settings;

protected:
    SetWareDistribution(bool usesForecast, Settings settings)
        : GameCommand(GCType::SetWareDistribution), usesForecast(usesForecast), settings(std::move(settings))
    {}
    SetWareDistribution(Serializer& ser)
        : GameCommand(GCType::SetWareDistribution), usesForecast(ser.PopBool()), settings(popSettings(ser))
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushBool(usesForecast);
        ser.PushUnsignedShort(static_cast<uint16_t>(settings.size()));
        for(const auto& [good, setting] : settings)
        {
            helpers::pushEnum<uint16_t>(ser, good);
            ser.PushBool(setting.autoValue);
            ser.PushUnsignedShort(setting.manualValue);
            ser.PushBool(setting.autoPause);
            ser.PushBool(setting.paused);
        }
    }

private:
    static Settings popSettings(Serializer& ser)
    {
        Settings result(ser.PopUnsignedShort());
        for(auto& [good, setting] : result)
        {
            good = helpers::popEnum<GoodType>(ser);
            setting.autoValue = ser.PopBool();
            setting.manualValue = ser.PopUnsignedShort();
            setting.autoPause = ser.PopBool();
            setting.paused = ser.PopBool();
        }
        return result;
    }
};

/// Civilization mode: change the orders of a ware (distribution of all wares)
class ChangeWareOrders : public GameCommand
{
    GC_FRIEND_DECL;
    const GoodType good;
    const int16_t change;

protected:
    ChangeWareOrders(GoodType good, int16_t change) : GameCommand(GCType::ChangeWareOrders), good(good), change(change)
    {}
    ChangeWareOrders(Serializer& ser)
        : GameCommand(GCType::ChangeWareOrders), good(helpers::popEnum<GoodType>(ser)), change(ser.PopSignedShort())
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushEnum<uint16_t>(ser, good);
        ser.PushSignedShort(change);
    }
};

/// Civilization mode: the planned demand of the AI (its "geplant": construction costs and tools of the orders of its
/// list not placed yet), counted in the distribution of all wares
class SetPlannedDemand : public GameCommand
{
    GC_FRIEND_DECL;
    const std::vector<civ::PlannedDemand> planned;

protected:
    SetPlannedDemand(std::vector<civ::PlannedDemand> planned)
        : GameCommand(GCType::SetPlannedDemand), planned(std::move(planned))
    {}
    SetPlannedDemand(Serializer& ser) : GameCommand(GCType::SetPlannedDemand), planned(popPlanned(ser)) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushUnsignedShort(static_cast<uint16_t>(planned.size()));
        for(const civ::PlannedDemand& demand : planned)
        {
            ser.PushUnsignedShort(static_cast<uint16_t>(demand.wares.size()));
            for(const GoodType good : demand.wares)
                helpers::pushEnum<uint16_t>(ser, good);
            ser.PushUnsignedShort(demand.amount);
        }
    }

private:
    static std::vector<civ::PlannedDemand> popPlanned(Serializer& ser)
    {
        std::vector<civ::PlannedDemand> result(ser.PopUnsignedShort());
        for(civ::PlannedDemand& demand : result)
        {
            demand.wares.resize(ser.PopUnsignedShort());
            for(GoodType& good : demand.wares)
                good = helpers::popEnum<GoodType>(ser);
            demand.amount = ser.PopUnsignedShort();
        }
        return result;
    }
};

/// Zivilisationsmodus: Anteil eines Gebäudetyps (Headquarters: der Baustellen) an einer Ware in der Inputverteilung in
/// Prozent (F-177). AUTOMATIC: Die Inputverteilung bestimmt ihn wieder selbst
class SetInputShare : public GameCommand
{
    GC_FRIEND_DECL;
    const GoodType good;
    const BuildingType building;
    const uint8_t percent;

public:
    static constexpr uint8_t AUTOMATIC = 0xFF;

protected:
    SetInputShare(GoodType good, BuildingType building, uint8_t percent)
        : GameCommand(GCType::SetInputShare), good(good), building(building), percent(percent)
    {}
    SetInputShare(Serializer& ser)
        : GameCommand(GCType::SetInputShare), good(helpers::popEnum<GoodType>(ser)),
          building(helpers::popEnum<BuildingType>(ser)), percent(ser.PopUnsignedChar())
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushEnum<uint16_t>(ser, good);
        helpers::pushEnum<uint8_t>(ser, building);
        ser.PushUnsignedChar(percent);
    }
};

/// Civilization mode: Set the regulator "Wissen" (weight 0..10 for LWP, IWP, MWP)
class SetKnowledgeDistribution : public GameCommand
{
    GC_FRIEND_DECL;

public:
    using Values = std::array<uint8_t, 3>;

private:
    const Values values;

protected:
    SetKnowledgeDistribution(const Values& values) : GameCommand(GCType::SetKnowledgeDistribution), values(values) {}
    SetKnowledgeDistribution(Serializer& ser) : GameCommand(GCType::SetKnowledgeDistribution), values(popValues(ser)) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        for(const uint8_t value : values)
            ser.PushUnsignedChar(value);
    }

private:
    static Values popValues(Serializer& ser)
    {
        Values result;
        for(uint8_t& value : result)
            value = ser.PopUnsignedChar();
        return result;
    }
};

/// Alle eigenen Fahnen zerstören
class DestroyAll : public GameCommand
{
    GC_FRIEND_DECL;

protected:
    DestroyAll() : GameCommand(GCType::DestroyAll) {}
    DestroyAll(Serializer& /*ser*/) : GameCommand(GCType::DestroyAll) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Unterbreitet anderen Spielern einen Bündnisvertrag
class SuggestPact : public GameCommand
{
    GC_FRIEND_DECL;
    /// Player to whom we suggest the pact
    const uint8_t targetPlayer;
    /// Art des Vertrages
    const PactType pt;
    /// Dauer des Vertrages
    const uint32_t duration;

protected:
    SuggestPact(const uint8_t targetPlayer, const PactType pt, const uint32_t duration)
        : GameCommand(GCType::SuggestPact), targetPlayer(targetPlayer), pt(pt), duration(duration)
    {}
    SuggestPact(Serializer& ser)
        : GameCommand(GCType::SuggestPact), targetPlayer(ser.PopUnsignedChar()), pt(helpers::popEnum<PactType>(ser)),
          duration(ser.PopUnsignedInt())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushUnsignedChar(targetPlayer);
        helpers::pushEnum<uint8_t>(ser, pt);
        ser.PushUnsignedInt(duration);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Antwortet auf einen Bündnisvorschlag mit Annehmen oder Ablehnung
class AcceptPact : public GameCommand
{
    GC_FRIEND_DECL;
    /// ID des Vertrages
    const uint32_t id;
    /// Art des Vertrages
    const PactType pt;
    /// Player who offered the pact
    const uint8_t fromPlayer;

protected:
    AcceptPact(const uint32_t id, const PactType pt, const uint8_t fromPlayer)
        : GameCommand(GCType::AcceptPact), id(id), pt(pt), fromPlayer(fromPlayer)
    {}
    AcceptPact(Serializer& ser)
        : GameCommand(GCType::AcceptPact), id(ser.PopUnsignedInt()), pt(helpers::popEnum<PactType>(ser)),
          fromPlayer(ser.PopUnsignedChar())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        ser.PushUnsignedInt(id);
        helpers::pushEnum<uint8_t>(ser, pt);
        ser.PushUnsignedChar(fromPlayer);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Bündnis abbrechen bzw. das Angebot zurücknehmen, falls dieses schon gestellt wurde
class CancelPact : public GameCommand
{
    GC_FRIEND_DECL;
    /// Vertragsart
    const PactType pt;
    /// Anderen Spieler, den dies noch betrifft
    const uint8_t otherPlayer;

protected:
    CancelPact(const PactType pt, const uint8_t otherPlayer)
        : GameCommand(GCType::CancelPact), pt(pt), otherPlayer(otherPlayer)
    {}
    CancelPact(Serializer& ser)
        : GameCommand(GCType::CancelPact), pt(helpers::popEnum<PactType>(ser)), otherPlayer(ser.PopUnsignedChar())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushEnum<uint8_t>(ser, pt);
        ser.PushUnsignedChar(otherPlayer);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

/// Zwischen Boote und Schiffen beim Schiffsbauer hin- und herschalten
class SetShipYardMode : public Coords
{
    GC_FRIEND_DECL;
    const bool buildShips;

protected:
    SetShipYardMode(const MapPoint pt, bool buildShips) : Coords(GCType::SetShipyardMode, pt), buildShips(buildShips) {}
    SetShipYardMode(Serializer& ser) : Coords(GCType::SetShipyardMode, ser), buildShips(ser.PopBool()) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(buildShips);
    }
};

/// Switch output of temple
class SetTempleProductionMode : public Coords
{
    GC_FRIEND_DECL;
    const ProductionMode productionMode;

protected:
    SetTempleProductionMode(const MapPoint pt, ProductionMode productionMode)
        : Coords(GCType::SetTempleProductionMode, pt), productionMode(productionMode)
    {}
    SetTempleProductionMode(Serializer& ser)
        : Coords(GCType::SetTempleProductionMode, ser), productionMode(helpers::popEnum<ProductionMode>(ser))
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        helpers::pushEnum<uint8_t>(ser, productionMode);
    }
};

/// Expedition starten
class StartStopExpedition : public Coords
{
    GC_FRIEND_DECL;
    const bool start;

protected:
    StartStopExpedition(const MapPoint pt, bool start) : Coords(GCType::StartStopExpedition, pt), start(start) {}
    StartStopExpedition(Serializer& ser) : Coords(GCType::StartStopExpedition, ser), start(ser.PopBool()) {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(start);
    }
};

/// Expedition starten
class StartStopExplorationExpedition : public Coords
{
    GC_FRIEND_DECL;
    const bool start;

protected:
    StartStopExplorationExpedition(const MapPoint pt, bool start)
        : Coords(GCType::StartStopExplorationExpedition, pt), start(start)
    {}
    StartStopExplorationExpedition(Serializer& ser)
        : Coords(GCType::StartStopExplorationExpedition, ser), start(ser.PopBool())
    {}

public:
    void Execute(GameWorld& world, uint8_t playerId) override;
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);
        ser.PushBool(start);
    }
};

/// Wartendes Schiff einer Expedition Befehle geben
class ExpeditionCommand : public GameCommand
{
    GC_FRIEND_DECL;

protected:
    /// Aktion, die ausgeführt wird
    enum class Action : uint8_t
    {
        FoundColony,
        CancelExpedition,
        North,
        NorthEast,
        SouthEast,
        South,
        SouthWest,
        NorthWest
    };
    friend constexpr auto maxEnumValue(Action) { return Action::NorthWest; }

    ExpeditionCommand(const Action action, const uint32_t ship_id)
        : GameCommand(GCType::ExpeditionCommand), action(action), ship_id(ship_id)
    {}

    ExpeditionCommand(Serializer& ser)
        : GameCommand(GCType::ExpeditionCommand), action(helpers::popEnum<Action>(ser)), ship_id(ser.PopUnsignedInt())
    {}

public:
    void Serialize(Serializer& ser) const override
    {
        GameCommand::Serialize(ser);
        helpers::pushEnum<uint8_t>(ser, action);
        ser.PushUnsignedInt(ship_id);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;

private:
    /// Die Aktion, die ausgeführt werden soll
    Action action;
    /// Schiff, welches dieses Command betrifft
    uint32_t ship_id;
};

/// Send wares or figures to another allied player
class TradeOverLand : public Coords
{
    GC_FRIEND_DECL;
    boost_variant2<GoodType, Job> what;
    /// Number of wares/figures we want to trade
    uint32_t count;

protected:
    /// Note: Can only trade wares or figures!
    TradeOverLand(const MapPoint pt, boost_variant2<GoodType, Job> what, const uint32_t count)
        : Coords(GCType::Trade, pt), what(what), count(count)
    {}
    TradeOverLand(Serializer& ser) : Coords(GCType::Trade, ser)
    {
        if(ser.PopBool())
            what = helpers::popEnum<Job>(ser);
        else
            what = helpers::popEnum<GoodType>(ser);
        count = ser.PopUnsignedInt();
    }

public:
    void Serialize(Serializer& ser) const override
    {
        Coords::Serialize(ser);

        ser.PushBool(holds_alternative<Job>(what));
        visit([&ser](auto type) { helpers::pushEnum<std::underlying_type_t<decltype(type)>>(ser, type); }, what);
        ser.PushUnsignedInt(count);
    }

    void Execute(GameWorld& world, uint8_t playerId) override;
};

} // namespace gc

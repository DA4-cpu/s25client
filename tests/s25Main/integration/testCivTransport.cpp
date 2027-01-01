// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RoadSegment.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobStorehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civRecipeHelpers.h"
#include "factories/BuildingFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPorter.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/SeaWorldWithGCExecution.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noShip.h"
#include "gameData/BuildingConsts.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Zivilisationsmodus, T84 „Transport und Träger“: Träger und Facharbeiter aus Gebäuden tragen die Waren, auf den
// Straßen steht niemand
BOOST_AUTO_TEST_SUITE(CivTransportSuite)

namespace {
bool loadLua(const std::string& content, WorldDescription& desc)
{
    rttr::test::TmpFolder tmp;
    {
        boost::nowide::ofstream file(tmp / "default.lua");
        file << content;
    }
    GameDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    return loader.Load();
}

WareDesc makeWare(const std::string& name)
{
    WareDesc desc;
    desc.name = name;
    desc.title = name + "Title";
    desc.look = "Boards";
    desc.transport = "Boards";
    return desc;
}

constexpr GoodType RAW = GoodType::Custom0;
const GoodType PRODUCT = getCustomGood(1);
const GoodType OTHER = getCustomGood(2);
constexpr BuildingType SHOP = BuildingType::Custom0;
const BuildingType MAKER = getCustomBuilding(1);
/// Arbeitszeit der Werkstatt: Warten, Arbeiten, Warten danach
constexpr unsigned WAIT_GFS = 100, WORK_GFS = 200, WAIT_AFTER_GFS = 60;
constexpr unsigned STEP_GFS = WAIT_GFS + WORK_GFS + WAIT_AFTER_GFS;

/// Waren Raw, Product und Other. Die Werkstatt "Shop" macht aus 1 Raw 1 Product, "Maker" macht Raw aus nichts.
/// `porters`: Stellen für Träger in der Werkstatt
WorldDescription makeDesc(const unsigned porters)
{
    WorldDescription desc;
    desc.transport.porterDistance = 100;
    for(const char* name : {"Raw", "Product", "Other"})
        desc.wares.push_back(makeWare(name));
    WorkshopDesc shop;
    shop.name = "Shop";
    shop.title = "ShopTitle";
    shop.size = "small";
    shop.cost = {{{"Boards"}, 2}};
    shop.look = "Sawmill";
    shop.worker.title = "ShopWorker";
    shop.worker.look = "Carpenter";
    shop.inputs = {InputDesc{{"Raw"}}};
    shop.storage = 6;
    shop.outputs = {{"Product"}};
    shop.waitTime = WAIT_GFS;
    shop.workTime = WORK_GFS;
    shop.waitAfterTime = WAIT_AFTER_GFS;
    shop.porters = porters;
    desc.workshops.push_back(shop);
    WorkshopDesc maker = shop;
    maker.name = "Maker";
    maker.title = "MakerTitle";
    maker.inputs.clear();
    maker.outputs = {{"Raw"}};
    maker.porters = 0;
    desc.workshops.push_back(maker);
    return desc;
}

const GoodType BASKET = getCustomGood(3);
const GoodType CART = getCustomGood(4);
constexpr unsigned BASKET_NODES = 200, CART_NODES = 1000;

/// makeDesc mit Volumen und Transportmitteln (T85): Jeder trägt 2. Raw hat Volumen 0,6 (3 Stück in die Hände, 5 in den
/// Basket mit + 1), Other 4 (nur mit dem Cart mit + 2). Alles andere hat 1
WorldDescription makeGearDesc(const unsigned porters)
{
    WorldDescription desc = makeDesc(porters);
    desc.wares.push_back(makeWare("Basket"));
    desc.wares.push_back(makeWare("Cart"));
    desc.wares[0].volume = 60;
    desc.wares[2].volume = 400;
    desc.transport.capacity = 200;
    TransportGearDesc basket;
    basket.ware = "Basket";
    basket.capacity = 100;
    basket.durability = BASKET_NODES;
    TransportGearDesc cart;
    cart.ware = "Cart";
    cart.capacity = 200;
    cart.durability = CART_NODES;
    // Die Reihenfolge ist egal: Das Spiel sortiert sie nach der Tragkraft
    desc.transportGear = {cart, basket};
    return desc;
}

template<unsigned T_width, unsigned T_height>
struct TransportFixtureBase : public WorldWithGCExecution<1, T_width, T_height>
{
    using Parent = WorldWithGCExecution<1, T_width, T_height>;
    using Parent::hqPos;
    using Parent::world;

    void init(const WorldDescription& desc)
    {
        this->ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        // Die ganze Karte gehört dem Spieler
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
            {
                world.SetOwner(pt, 1);
                player().ChangeStatisticValue(StatisticType::Country, 1);
            }
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        hq().AddToInventory(PeopleCounts::make(Job::Helper, 60), true);
    }
    GamePlayer& player() { return world.GetPlayer(0); }
    nobBaseWarehouse& hq() { return *player().GetHQ(); }
    const auto& people() { return player().GetInventory().people; }
    unsigned inInventory(const GoodType good) { return player().GetInventory()[good]; }
    template<class T = nobUsual>
    T& get(const MapPoint pos)
    {
        T* bld = world.template GetSpecObj<T>(pos);
        BOOST_TEST_REQUIRE(bld);
        return *bld;
    }

    /// Ein fertiges Gebäude, dessen Straße an der Fahne von `connectTo` beginnt
    MapPoint place(const BuildingType bld, const Position offset, const MapPoint connectTo)
    {
        const MapPoint pos = world.MakeMapPoint(hqPos + offset);
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        BOOST_TEST_REQUIRE(world.template GetSpecObj<noBaseBuilding>(pos));
        this->BuildRoadForBlds(pos, connectTo);
        return pos;
    }
    MapPoint place(const BuildingType bld, const Position offset) { return place(bld, offset, hqPos); }
    noFlag& flagOf(const MapPoint bldPos)
    {
        return *world.template GetSpecObj<noFlag>(world.GetNeighbour(bldPos, Direction::SouthEast));
    }
    /// Eine Ware ohne Ziel an einer Fahne, wie ein Arbeiter sie ablegt
    Ware& layDown(const GoodType good, noFlag& flag)
    {
        auto ware = std::make_unique<Ware>(good, nullptr, &flag);
        Ware& result = *ware;
        ware->WaitAtFlag(&flag);
        player().IncreaseInventoryWare(good, 1, WareSource::Production);
        flag.AddWare(std::move(ware));
        return result;
    }
    void stock(const GoodType good, const unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }

    /// Jeder Träger des Spielers auf der Karte
    std::vector<const nofPorter*> findPorters()
    {
        std::vector<const nofPorter*> result;
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            for(const noBase& figure : world.GetFigures(pt))
            {
                if(const auto* porter = dynamic_cast<const nofPorter*>(&figure))
                    result.push_back(porter);
            }
        }
        return result;
    }
    /// Jemand trägt gerade eine Ware
    const nofPorter* findLoadedPorter()
    {
        for(const nofPorter* porter : findPorters())
        {
            if(!porter->GetCargo().empty())
                return porter;
        }
        return nullptr;
    }
    /// Die Inventur zählt jede Ware genau einmal: in den Lagern, in den Eingängen der Gebäude, auf Baustellen und
    /// unterwegs
    void checkInventory(const GoodType good)
    {
        unsigned num = 0;
        for(const nobBaseWarehouse* wh : player().GetBuildingRegister().GetStorehouses())
            num += wh->GetNumRealWares(good);
        for(const BuildingType type : {SHOP, MAKER})
        {
            for(const nobUsual* bld : player().GetBuildingRegister().GetBuildings(type))
                num += good == RAW && type == SHOP ? bld->GetNumWares(0) : 0u;
        }
        for(const noBuildingSite* site : player().GetBuildingRegister().GetBuildingSites())
        {
            for(const auto& material : site->GetMaterials())
                num += static_cast<unsigned>(std::count(material.delivered.begin(), material.delivered.end(), good));
        }
        for(const Ware* ware : player().GetWares())
            num += ware->type == good ? 1u : 0u;
        BOOST_TEST(inInventory(good) == num);
    }
    void saveAndLoad()
    {
        SerializedGameData sgd;
        sgd.MakeSnapshot(*this->game);
        MockLocalGameState lgs;
        this->em.Clear();
        world.Unload();
        sgd.ReadSnapshot(*this->game, lgs);
        civ::startGame(world);
        SerializedGameData sgd2;
        sgd2.MakeSnapshot(*this->game);
        BOOST_TEST(sgd.GetLength() == sgd2.GetLength());
    }
};
struct TransportFixture : public TransportFixtureBase<48, 32>
{};
/// So viele Knoten liegen zwischen dem Hauptquartier und einem Gebäude 16 Knoten östlich: 16 von Fahne zu Fahne und je
/// einer in die Gebäude
constexpr unsigned NODES = 18;
const Position FAR(16, 0);
constexpr unsigned TRIP_GFS = 2 * NODES * 20;
} // namespace

BOOST_AUTO_TEST_CASE(TransportFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:SetTransport{ capacity = 2, maxDistance = 50, porterDistance = 150, collectDelay = 10, fullFlag = 5, hireDelay = 20, lossLimit = 40,
    assistDelay = 90, detour = 6, helpSpeed = 10 }
rttr:SetBuilding{ name = "Headquarters", porters = 20 }
rttr:SetBuilding{ name = "Sawmill", porters = 0 })",
                               desc));
    const civ::TechTree tree(desc);
    const civ::TransportRules& rules = tree.GetContent().GetTransport();
    // Tragkraft in Hundertsteln
    BOOST_TEST(rules.capacity == 200u);
    BOOST_TEST(rules.maxDistance == 50u);
    BOOST_TEST(rules.porterDistance == 150u);
    // Zeiten in Lua in Sekunden, im Spiel in GFs
    BOOST_TEST(rules.collectDelay == 200u);
    BOOST_TEST(rules.fullFlag == 5u);
    BOOST_TEST(rules.hireDelay == 400u);
    BOOST_TEST(rules.lossLimit == 800u);
    BOOST_TEST(rules.assistDelay == 1800u);
    BOOST_TEST(rules.detour == 6u);
    BOOST_TEST(rules.helpSpeed == 10u);
    BOOST_TEST(tree.GetContent().GetNumPorters(BuildingType::Headquarters).value() == 20u);
    BOOST_TEST(tree.GetContent().GetNumPorters(BuildingType::Sawmill).value() == 0u);
    BOOST_TEST(!tree.GetContent().GetNumPorters(BuildingType::Mill));

    for(const std::string& invalid : {
          std::string("rttr:SetTransport{ capacity = 0 }"),
          std::string("rttr:SetTransport{ capacity = 1.555 }"),
          std::string("rttr:SetTransport{ maxDistance = 5 }"),
          std::string("rttr:SetTransport{ maxDistance = 60, porterDistance = 50 }"),
          std::string("rttr:SetTransport{ fullFlag = 9 }"),
          std::string("rttr:SetTransport{ typo = 1 }"),
          std::string("rttr:SetTransport{ }\nrttr:SetTransport{ }"),
          std::string(R"(rttr:SetBuilding{ name = "Sawmill", porters = -1 })"),
          std::string(R"(rttr:SetBuilding{ name = "Sawmill", porters = 0.5 })"),
          std::string(
            R"(rttr:AddTechnology{ name = "carts", title = "Carts", unlocks = { transport = { capacity = 2 } } })"),
        })
    {
        WorldDescription invalidDesc;
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!loadLua(invalid, invalidDesc));
    }
}

BOOST_AUTO_TEST_CASE(VolumesAndGearFromLua)
{
    const std::string wares = R"(
rttr:AddWare{ name = "Log", title = "Log", kind = { "Timber", "Long" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Stick", title = "Stick", kind = "Timber", look = "Wood", transport = "Wood", volume = 0.35 }
rttr:AddWare{ name = "Knife", title = "Knife", look = "Cleaver", transport = "Cleaver" }
rttr:AddWare{ name = "Ox", title = "Ox", look = "Ham", transport = "Ham", volume = 2, walks = true }
rttr:AddWare{ name = "Basket", title = "Basket", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Cart", title = "Cart", look = "Wood", transport = "Wood", volume = 2 }
rttr:SetWare{ Coins = { volume = 0.05 } }
rttr:AddToolMaterial{ name = "Iron", title = "Iron" }
rttr:AddTool{ ware = "Knife", material = "Iron", durability = 50, speed = 10 }
rttr:SetTransport{ capacity = 2 }
)";
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(wares + R"(
rttr:SetVolumes{ default = 1.5, tools = 0.6, { tags = "Long", volume = 1.7 }, { tags = "Timber", volume = 1.2 },
    { tags = "Beer", volume = 0.8 } }
rttr:AddTransportGear{ ware = "Cart", capacity = 2, durability = 400 }
rttr:AddTransportGear{ ware = "Basket", capacity = 1.5, durability = 200 })",
                               desc));
    const civ::TechTree tree(desc);
    const civ::Content& content = tree.GetContent();
    const auto volumeOf = [&](const std::string& ware) { return content.GetVolume(*content.FindGood(ware)); };
    // Der erste passende Eintrag gilt, volume an der Ware vor allen
    BOOST_TEST(volumeOf("Log") == 170u);
    BOOST_TEST(volumeOf("Stick") == 35u);
    BOOST_TEST(volumeOf("Beer") == 80u);
    BOOST_TEST(volumeOf("Coins") == 5u);
    BOOST_TEST(volumeOf("Knife") == 60u);
    BOOST_TEST(volumeOf("Boards") == 150u);
    BOOST_TEST(content.IsWalking(*content.FindGood("Ox")));
    BOOST_TEST(!content.IsWalking(*content.FindGood("Log")));
    // Das kleinste zuerst
    BOOST_TEST_REQUIRE(content.GetTransportGear().size() == 2u);
    const civ::TransportGear& basket = content.GetTransportGear().front();
    BOOST_TEST((basket.ware == *content.FindGood("Basket")));
    BOOST_TEST(basket.GetCapacity() == 150u);
    BOOST_TEST(basket.durability == 200u);
    BOOST_TEST(content.GetTransportGear(*content.FindGood("Cart"))->GetCapacity() == 200u);
    BOOST_TEST(!content.GetTransportGear(*content.FindGood("Log")));
    // Ersatz bei 10 % Rest (ohne rttr:SetToolReorder)
    BOOST_TEST(content.GetGearReorderNodes(basket.ware) == 20u);

    const auto isValid = [&](const std::string& code) {
        WorldDescription other;
        if(!loadLua(wares + code, other))
            return false;
        try
        {
            const civ::TechTree otherTree(other);
        } catch(const GameDataError&)
        {
            return false;
        }
        return true;
    };
    BOOST_TEST(isValid("rttr:SetVolumes{ }"));
    // Ein Tier am Strick kann jeder holen
    BOOST_TEST(isValid("rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, animal = \"Donkey\" }"));
    // Ein Zugtier, das nichts auf dem Rücken trägt, und eins, das beides kann
    BOOST_TEST(isValid("rttr:AddTransportGear{ ware = \"Ox\", durability = 10, tint = 0x906848,"
                       " pull = { capacity = 10, speed = 70, fuel = { tags = \"Beer\", per = 8000 } } }"));
    BOOST_TEST(
      isValid("rttr:AddTransportGear{ ware = \"Ox\", capacity = 3, speed = 150, durability = 10,"
              " fuel = { tags = \"Coins\", per = 8000 }, pull = { capacity = 10, fuel = { tags = \"Beer\", per = "
              "8000 } } }"));
    for(const std::string invalid : {
          "rttr:AddTransportGear{ ware = \"Ox\", durability = 10 }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, speed = 20 }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, tint = 0x1000000 }",
          "rttr:AddTransportGear{ ware = \"Ox\", durability = 10, pull = { speed = 70 } }",
          "rttr:AddTransportGear{ ware = \"Ox\", durability = 10, pull = { capacity = 10, speed = 400 } }",
          // Futter und Wagen sind verschiedene Waren
          "rttr:AddTransportGear{ ware = \"Ox\", durability = 10, fuel = { tags = \"Beer\", per = 8000 },"
          " pull = { capacity = 10, fuel = { tags = \"Beer\", per = 8000 } } }",
          "rttr:SetVolumes{ default = 0 }",
          "rttr:SetVolumes{ default = 0.123 }",
          "rttr:SetVolumes{ typo = 1 }",
          "rttr:SetVolumes{ { tags = \"Timber\" } }",
          "rttr:SetVolumes{ { volume = 1 } }",
          "rttr:SetVolumes{ { tags = \"Timber\", volume = 1, typo = 1 } }",
          "rttr:SetVolumes{ { tags = \"NoSuchTag\", volume = 1 } }",
          "rttr:SetVolumes{ }\nrttr:SetVolumes{ }",
          "rttr:AddWare{ name = \"A\", title = \"A\", look = \"Wood\", transport = \"Wood\", volume = -1 }",
          "rttr:AddTransportGear{ ware = \"Basket\", capacity = 1 }",
          "rttr:AddTransportGear{ ware = \"Basket\", capacity = 0, durability = 10 }",
          "rttr:AddTransportGear{ ware = \"Basket\", capacity = 1, durability = 0 }",
          "rttr:AddTransportGear{ ware = \"NoSuchWare\", capacity = 1, durability = 10 }",
          // Zu groß für die Hände: Niemand könnte das erste Stück holen
          "rttr:AddWare{ name = \"Wagon\", title = \"Wagon\", look = \"Wood\", transport = \"Wood\", volume = 3 }\n"
          "rttr:AddTransportGear{ ware = \"Wagon\", capacity = 1, durability = 10 }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, animal = \"Horse\" }",
          // fuel
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, fuel = { per = 10 } }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, fuel = { tags = \"Beer\" } }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, fuel = { tags = \"Beer\", per = 0 } }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, fuel = { tags = \"No\", per = 600 } }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10,"
          " fuel = { tags = \"Beer\", amount = 0, per = 600 } }",
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10,"
          " fuel = { tags = \"Beer\", per = 600, typo = 1 } }",
          // Mehr als 20 Waren für den längsten Gang
          "rttr:AddTransportGear{ ware = \"Ox\", capacity = 1, durability = 10, fuel = { tags = \"Beer\", per = 10 } }",
          "rttr:AddTool{ ware = \"Stick\", material = \"Iron\", durability = 50, speed = 10,"
          " fuel = { tags = \"No\", per = 5 } }",
          "rttr:AddTransportGear{ ware = \"Basket\", capacity = 1, durability = 10 }\n"
          "rttr:AddTransportGear{ ware = \"Basket\", capacity = 1, durability = 10 }",
          // Baumaterial, das niemand mit den Händen trägt: Der Spieler könnte nichts mehr bauen
          "rttr:SetWare{ Boards = { volume = 2.1 } }",
        })
    {
        BOOST_TEST_INFO(invalid);
        BOOST_TEST(!isValid(invalid));
    }
}

BOOST_AUTO_TEST_CASE(FuelFromLua)
{
    WorldDescription desc;
    BOOST_TEST_REQUIRE(loadLua(R"(
rttr:AddWare{ name = "Oats", title = "Oats", kind = "Feed", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Hay", title = "Hay", kind = "Feed", look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Ox", title = "Ox", look = "Ham", transport = "Ham", volume = 2, walks = true }
rttr:AddWare{ name = "Mule", title = "Mule", look = "Ham", transport = "Ham", volume = 2, walks = true }
rttr:AddWare{ name = "Drill", title = "Drill", look = "PickAxe", transport = "PickAxe" }
rttr:AddToolMaterial{ name = "Iron", title = "Iron" }
rttr:AddTool{ ware = "Drill", material = "Iron", durability = 50, speed = 100, fuel = { tags = "Coal", amount = 0.5, per = 4 } }
rttr:SetTransport{ capacity = 2 }
rttr:AddTransportGear{ ware = "Ox", capacity = 6, durability = 4000, fuel = { tags = "Feed", amount = 1.5, per = 600 } }
rttr:AddTransportGear{ ware = "Mule", capacity = 3, durability = 4000, fuel = { tags = "Feed", per = 900 }, animal = "Donkey" })",
                               desc));
    const civ::TechTree tree(desc);
    const civ::Content& content = tree.GetContent();
    const auto ware = [&](const std::string& name) { return *content.FindGood(name); };
    const civ::TransportGear& ox = *content.GetTransportGear(ware("Ox"));
    const civ::TransportGear& mule = *content.GetTransportGear(ware("Mule"));
    const civ::ToolInfo& drill = *content.GetTool(ware("Drill"));
    BOOST_TEST_REQUIRE(ox.GetFuels().size() == 1u);
    BOOST_TEST_REQUIRE(mule.GetFuels().size() == 1u);
    BOOST_TEST(!ox.GetFuels().front().isOptional);
    const civ::Fuel oxFuel = ox.GetFuels().front().fuel, muleFuel = mule.GetFuels().front().fuel;
    // Ochse und Maultier fressen aus demselben Vorrat, der Bohrer braucht einen eigenen
    BOOST_TEST_REQUIRE(content.GetFuelKinds().size() == 2u);
    BOOST_TEST(oxFuel.kind == muleFuel.kind);
    BOOST_TEST(oxFuel.kind != drill.fuel.kind);
    BOOST_TEST((content.GetFuelKinds()[oxFuel.kind] == std::vector<GoodType>{ware("Oats"), ware("Hay")}));
    BOOST_TEST((content.GetFuelKinds()[drill.fuel.kind] == std::vector<GoodType>{GoodType::Coal}));
    BOOST_TEST(!ox.isDonkey);
    BOOST_TEST(mule.isDonkey);
    // Verbrauch in Millionsteln einer Ware
    BOOST_TEST(oxFuel.GetParts(600) == 1500000u);
    BOOST_TEST(muleFuel.GetParts(900) == 1000000u);
    BOOST_TEST(drill.fuel.GetParts(1) == 125000u);
    BOOST_TEST(muleFuel.GetParts(1) == 1112u); // Aufgerundet
    BOOST_TEST(!civ::Fuel().IsNeeded());
}

BOOST_FIXTURE_TEST_CASE(ShippedTransport, WorldWithGCExecution1P)
{
    ggs.setSelection(AddonId::CIVILIZATION, 1);
    world.SetTechTree(std::make_unique<civ::TechTree>(civ::loadDefaultTechTree()));
    civ::startGame(world);
    const civ::TechTree& tree = world.GetTechTree();
    const civ::Content& content = tree.GetContent();
    const civ::TransportRules& rules = content.GetTransport();
    // Tragkraft 2 (Nutzer, 2026-12-26)
    BOOST_TEST(rules.capacity == 200u);
    // Obergrenze der Entfernung (Nutzer, 2026-12-28)
    BOOST_TEST(rules.maxDistance == 40u);
    const auto ware = [&](const std::string& name) {
        BOOST_TEST_INFO(name);
        const auto good = content.FindGood(name);
        BOOST_TEST_REQUIRE(good.has_value());
        return *good;
    };
    // Volumen: ein Stamm 2, ein Kohlkopf 0,6 (Nutzer, 2026-12-26 und 2026-12-28)
    const std::vector<std::pair<std::string, unsigned>> volumes = {
      {"PineLog", 200},  {"EucalyptusLog", 200}, {"Boat", 200},        {"Handcart", 200},     {"Cabbage", 60},
      {"Wheat", 60},     {"Flour", 200},         {"Bread", 60},        {"IronAxe", 60},       {"IronSword", 60},
      {"Hide", 100},     {"Reed", 60},           {"Rope", 60},         {"Poultry", 100},      {"Acorn", 60},
      {"WheatSeed", 20}, {"PineSapling", 20},    {"Coins", 20},        {"IronArrow", 20},     {"Beeswax", 20},
      {"TeaLeaves", 20}, {"QuipuLWP", 40},       {"ParchmentMWP", 40}, {"Boards", 100},       {"Coal", 100},
      {"Water", 100},    {"Beer", 100},          {"Adobe", 100},       {"Cobblestones", 170}, {"LoamBrick", 170},
      {"Hay", 60},       {"Limestone", 170},     {"WoodenPress", 400}, {"BronzePlough", 400}, {"IronPlough", 400}};
    for(const auto& [name, volume] : volumes)
    {
        BOOST_TEST_INFO(name);
        BOOST_TEST(content.GetVolume(ware(name)) == volume);
    }
    for(const char* name : {"Cow", "Pig", "Sheep", "Goat", "Llama", "Seal"})
        BOOST_TEST(content.IsWalking(ware(name)));
    BOOST_TEST(!content.IsWalking(ware("GuineaPig")));

    // Korb + 1, Tragegestell + 1,5, Handkarren + 2 (Nutzer, 2026-12-26)
    const auto gearOf = [&](const std::string& name) -> const civ::TransportGear& {
        const civ::TransportGear* gear = content.GetTransportGear(ware(name));
        BOOST_TEST_REQUIRE(gear);
        return *gear;
    };
    BOOST_TEST(gearOf("Basket").GetCapacity() == 100u);
    BOOST_TEST(gearOf("CarryingFrame").GetCapacity() == 150u);
    BOOST_TEST(gearOf("Handcart").GetCapacity() == 200u);
    // Packtiere (Nutzer, 2027-01-01): Tragkraft und Tempo ohne und mit Wagen
    for(const auto& [name, capacity, speed, pullCapacity, pullSpeed] :
        std::vector<std::tuple<std::string, unsigned, unsigned, unsigned, unsigned>>{{"Donkey", 400, 100, 600, 100},
                                                                                     {"Horse", 300, 150, 500, 130},
                                                                                     {"Dromedary", 600, 100, 0, 0},
                                                                                     {"BactrianCamel", 600, 100, 0, 0},
                                                                                     {"Yak", 400, 80, 1000, 70},
                                                                                     {"Llama", 300, 100, 0, 0},
                                                                                     {"Reindeer", 200, 100, 0, 0},
                                                                                     {"Ox", 0, 0, 1000, 70}})
    {
        BOOST_TEST_CONTEXT(name)
        {
            const civ::TransportGear& gear = gearOf(name);
            BOOST_TEST(gear.isDonkey);
            BOOST_TEST(content.IsWalking(gear.ware));
            BOOST_TEST_REQUIRE(gear.modes.size() == (capacity > 0 ? 1u : 0u) + (pullCapacity > 0 ? 1u : 0u));
            if(capacity > 0)
            {
                BOOST_TEST(gear.modes.front().capacity == capacity);
                BOOST_TEST(gear.modes.front().speed == speed);
                BOOST_TEST(!gear.modes.front().pulls);
                BOOST_TEST(gear.modes.front().fuels.size() == 1u);
            }
            if(pullCapacity > 0)
            {
                BOOST_TEST(gear.modes.back().capacity == pullCapacity);
                BOOST_TEST(gear.modes.back().speed == pullSpeed);
                BOOST_TEST(gear.modes.back().pulls);
                // Futter und der Wagen
                BOOST_TEST_REQUIRE(gear.modes.back().fuels.size() == 2u);
                const civ::Fuel& wagon = gear.modes.back().fuels.back();
                BOOST_TEST((content.GetFuelKinds()[wagon.kind] == std::vector<GoodType>{ware("Wagon")}));
                BOOST_TEST(wagon.GetParts(8000) == civ::Fuel::WARE_PARTS);
            }
        }
    }
    // Der Esel frisst 1 Gras oder Getreide je 600 Knoten, aber keine Eicheln. Den Wagen braucht er nicht, der Ochse
    // schon
    const civ::TransportGear& donkey = gearOf("Donkey");
    BOOST_TEST_REQUIRE(donkey.GetFuels().size() == 2u);
    BOOST_TEST(!donkey.GetFuels()[0].isOptional);
    BOOST_TEST(donkey.GetFuels()[1].isOptional);
    BOOST_TEST(!gearOf("Ox").GetFuels()[1].isOptional);
    BOOST_TEST(donkey.GetFuels()[0].fuel.GetParts(600) == civ::Fuel::WARE_PARTS);
    const std::vector<GoodType>& feed = content.GetFuelKinds()[donkey.GetFuels()[0].fuel.kind];
    for(const char* name : {"Wheat", "Corn", "Barley", "Sorghum", "PearlMillet", "KangarooGrass", "Hay", "Alfalfa"})
        BOOST_TEST(helpers::contains(feed, ware(name)));
    BOOST_TEST(!helpers::contains(feed, ware("Acorn")));
    // Die PackAnimalFarm fängt zuerst 2 Wildesel, wie die anderen Zuchten. Die Eselzucht des Originals gibt es nicht
    // mehr
    const BuildingType farm = *content.FindBuilding("PackAnimalFarm");
    const auto packAnimals = tree.find("pack_animals");
    BOOST_TEST_REQUIRE(packAnimals.has_value());
    BOOST_TEST(helpers::contains(tree.get(*packAnimals).unlockedProducts, std::make_pair(farm, donkey.ware)));
    BOOST_TEST(helpers::contains_if(BLD_WORK_DESC[farm].inputs, [&](const InputSlot& slot) {
        return slot.breeding && slot.wares.front() == donkey.ware;
    }));
    civ::completeResearch(world, 0, *packAnimals);
    BOOST_TEST(world.GetPlayer(0).IsBuildingEnabled(farm));
    BOOST_TEST(!world.GetPlayer(0).IsBuildingEnabled(BuildingType::DonkeyBreeder));
    // Arbeitstiere schlachtet jemand nur, wenn sie niemand zum Tragen braucht
    for(const char* name : {"Donkey", "Horse", "Dromedary", "BactrianCamel", "Llama", "Ox"})
    {
        for(const InputSlot& slot : BLD_WORK_DESC[BuildingType::Slaughterhouse].inputs)
        {
            BOOST_TEST_INFO(name);
            BOOST_TEST((slot.surplusOnly || !helpers::contains(slot.wares, ware(name))));
        }
    }
    // Den Korb gibt es von Beginn an, nur aus flechtbarem Material (F-232). Die anderen schaltet eine Technologie frei
    const BuildingType weaver = *content.FindBuilding("BasketWeaver");
    BOOST_TEST(world.GetPlayer(0).IsBuildingEnabled(weaver));
    const std::vector<GoodType>& wicker = BLD_WORK_DESC[weaver].inputs.front().wares;
    BOOST_TEST(wicker.size() == 7u);
    for(const char* name : {"Reed", "PapyrusPlant", "Thatch", "LindenBast", "Agave", "Bamboo", "Ichu"})
        BOOST_TEST(helpers::contains(wicker, ware(name)));
    const BuildingType workshop = *content.FindBuilding("WoodWorkshop");
    for(const auto& [name, tech] : {std::make_pair("CarryingFrame", "carrying_frames"),
                                    std::make_pair("Handcart", "handcarts"), std::make_pair("Wagon", "ox_carts")})
    {
        const auto idx = tree.find(tech);
        BOOST_TEST_REQUIRE(idx.has_value());
        BOOST_TEST(helpers::contains(tree.get(*idx).unlockedProducts, std::make_pair(workshop, ware(name))));
    }
    BOOST_TEST(!content.FindGood("WoodenWheelbarrows"));

    // Welches Transportmittel nützt wem? Mit dem Handkarren trägt man 2 Stämme, mit dem Ochsen 6, mit Korb und
    // Tragegestell nur 1
    const auto& sawmill = civ::getUsefulGear(world, BuildingType::Sawmill);
    BOOST_TEST(sawmill.size() == 9u);
    for(const char* name : {"Handcart", "Donkey", "Horse", "Ox"})
        BOOST_TEST(helpers::contains(sawmill, ware(name)));
    BOOST_TEST(!helpers::contains(sawmill, ware("Basket")));
    const auto& mill = civ::getUsefulGear(world, BuildingType::Mill);
    BOOST_TEST_REQUIRE(!mill.empty());
    // Die Mühle trägt mit dem Korb 5 Getreide, mit dem Handkarren nur 6: Der Korb ist ihr lieber
    const auto posOf = [&](const char* name) { return helpers::indexOf(mill, ware(name)); };
    BOOST_TEST(posOf("Basket") >= 0);
    BOOST_TEST(posOf("Basket") < posOf("Handcart"));
    // Wer nichts holt, braucht keins
    BOOST_TEST(civ::getUsefulGear(world, BuildingType::Woodcutter).empty());
    BOOST_TEST(civ::getUsefulGear(world, BuildingType::Headquarters).empty());
}

BOOST_FIXTURE_TEST_CASE(CraftsmanFetchesAfterTheWholeWorkStep, TransportFixture)
{
    // Ohne Träger holt der Arbeiter selbst. waitTime, workTime und waitAfterTime zählen voll, der Weg kommt dazu
    // (Nutzer, 2026-12-25): Ein Umlauf dauert STEP_GFS + TRIP_GFS
    init(makeDesc(0));
    stock(RAW, 4);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(3000, shop.HasWorker() && shop.GetFetchingCraftsman());
    // Er ist auf dem Weg: Seine Figur im Gebäude wartet, eine zweite läuft
    BOOST_TEST((shop.GetWorker()->GetState() == nofBuildingWorker::State::Fetching));
    BOOST_TEST(shop.GetFetchingCraftsman()->IsCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetJobType() == shop.GetWorker()->GetJobType()));
    BOOST_TEST((shop.GetWorkMode() == WorkTimeMeasure::Mode::Fetching));
    // Er zählt nur einmal
    BOOST_TEST(people()[shop.GetWorker()->GetJobType()] == 1u);

    const auto beginsStep = [&]() { return shop.GetWorker()->GetState() == nofBuildingWorker::State::Waiting1; };
    RTTR_EXEC_TILL(3000, beginsStep());
    const unsigned firstStart = em.GetCurrentGF();
    BOOST_TEST(!shop.GetFetchingCraftsman());
    // Während des ganzen Arbeitsschritts geht er nicht, auch nicht, während er das Product an die Fahne bringt
    RTTR_EXEC_TILL(3000, shop.GetFetchingCraftsman());
    const unsigned leaves = em.GetCurrentGF();
    BOOST_TEST(leaves - firstStart >= STEP_GFS);
    BOOST_TEST(leaves - firstStart <= STEP_GFS + 120u);
    RTTR_EXEC_TILL(3000, beginsStep());
    const unsigned secondStart = em.GetCurrentGF();
    BOOST_TEST(secondStart - leaves >= TRIP_GFS);
    BOOST_TEST(secondStart - leaves <= TRIP_GFS + 20u);
    // Danach jeder Umlauf gleich lang
    RTTR_EXEC_TILL(8000, inInventory(RAW) == 0u);
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 0u);
    RTTR_EXEC_TILL(8000, hq().GetNumRealWares(PRODUCT) == 4u);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(CraftsmanTakesHisProductAlong, TransportFixture)
{
    // Holt er etwas aus einem Lager, nimmt er sein Product mit. Kein Lagerträger muss dafür gehen
    WorldDescription desc = makeDesc(0);
    BuiltinBuildingDesc headquarters;
    headquarters.name = "Headquarters";
    headquarters.porters = 0;
    desc.builtinBuildings.push_back(headquarters);
    init(desc);
    stock(RAW, 3);
    place(SHOP, FAR);
    RTTR_EXEC_TILL(10000, hq().GetNumRealWares(PRODUCT) == 2u);
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 0u);
    // Das letzte Product bleibt an der Fahne: Er muss nichts mehr holen
    RTTR_EXEC_TILL(3000, inInventory(PRODUCT) == 3u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(hq().GetNumRealWares(PRODUCT) == 2u);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(PorterIsHiredWhenFetchingCostsTime, TransportFixture)
{
    init(makeDesc(1));
    stock(RAW, 60);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(3000, shop.HasWorker());
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 0u);
    // Nach 30 s verlorener Arbeitszeit (lossLimit) stellt das Gebäude einen Träger ein
    RTTR_EXEC_TILL(3000, shop.GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(3000, shop.GetPorterCrew()->GetPorters().front()->GetState() != nofPorter::State::FigureWork);
    BOOST_TEST(people()[Job::Porter] >= 1u);
    // Er holt auf Vorrat, während der Arbeiter arbeitet. Je Gang eine Ware: Der Träger braucht für einen Gang 720 GF,
    // der Arbeitsschritt dauert 360 GF, der Arbeiter geht also weiterhin mit
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 1u);
    const unsigned before = inInventory(PRODUCT);
    RTTR_SKIP_GFS(12000);
    // Ohne Träger höchstens 12000 / (360 + 720) = 11
    BOOST_TEST(inInventory(PRODUCT) - before > 12u);
    BOOST_TEST(shop.GetPorterCrew()->GetNumHired() == 1u); // Nicht mehr als seine Stellen
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(PorterInTheHouseSpeedsUpTheWork, TransportFixture)
{
    // Ein Träger, der nichts zu holen hat, hilft: +25 % Tempo für den Arbeitsschritt
    init(makeDesc(1));
    stock(RAW, 12);
    const MapPoint pos = place(SHOP, Position(4, 2));
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(6000, shop.GetPorterCrew()->GetNumHired() == 1u);
    BOOST_TEST(shop.GetWorkSpeed() == 100u);
    // Die Straße ist kurz: Bald ist alles da, und er bleibt im Haus
    RTTR_EXEC_TILL(12000, hq().GetNumRealWares(RAW) == 0u && shop.GetPorterCrew()->GetNumFree() == 1u);
    RTTR_EXEC_TILL(1000, !shop.is_working);
    RTTR_EXEC_TILL(1000, shop.is_working && shop.GetPorterCrew()->GetNumFree() == 1u);
    BOOST_TEST(shop.ScaleWorkDuration(1000) == 800u);
    BOOST_TEST(shop.GetAverageHelpSpeed() > 0u);
}

BOOST_FIXTURE_TEST_CASE(PorterWaitsUntilTheTripIsWorthIt, TransportFixture)
{
    // F-237 „Gänge bündeln“: Raw hat Volumen 0,6, 3 Stück passen in zwei Hände. Der Weg ist kurz, der Vorrat reicht
    // lange: Der Träger geht erst, wenn 3 Raw fehlen, und bringt immer 3
    init(makeGearDesc(1));
    stock(RAW, 200);
    const MapPoint pos = place(SHOP, Position(4, 2));
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(12000, shop.GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(3000, shop.GetNumWares(0) >= 5u);
    // Was er an Raw holen will (auf dem Hinweg nimmt er auch Products mit)
    const auto countRaw = [](const nofPorter& porter) {
        return helpers::count_if(porter.GetPlanned(), [](const Ware* ware) { return ware->type == RAW; });
    };
    const nofPorter& porter = *shop.GetPorterCrew()->GetPorters().front();
    unsigned numTrips = 0, longestInside = 0, inside = 0;
    bool wasOut = false;
    for(unsigned i = 0; i < 20000; i++)
    {
        RTTR_SKIP_GFS(1);
        const bool isOut = porter.GetState() == nofPorter::State::OnTrip;
        inside = isOut ? 0u : inside + 1u;
        longestInside = std::max(longestInside, inside);
        if(isOut && !wasOut)
        {
            ++numTrips;
            BOOST_TEST(countRaw(porter) == 3);
            BOOST_TEST(shop.GetNumWares(0) == 3u);
        }
        wasOut = isOut;
        // Der Arbeiter muss nie selbst gehen
        BOOST_TEST(!shop.GetFetchingCraftsman());
    }
    BOOST_TEST(numTrips >= 10u);
    // Zwischen zwei Gängen hilft er im Haus: 3 Schritte zu höchstens 360 GF
    BOOST_TEST(longestInside >= 600u);
    BOOST_TEST(shop.GetAverageHelpSpeed() >= 15u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(PorterGoesBeforeTheStockRunsOut, TransportFixture)
{
    // Liegt an der Quelle nicht genug für eine volle Ladung, geht er, wenn der Vorrat nicht länger reicht als der Gang
    init(makeGearDesc(1));
    stock(RAW, 24);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(12000, shop.GetPorterCrew()->GetNumHired() == 1u);
    // Nur noch 2 Raw im Lager
    RTTR_EXEC_TILL(20000, hq().GetNumRealWares(RAW) < 3u && shop.GetNumWares(0) >= 4u);
    stock(RAW, 2u - hq().GetNumRealWares(RAW));
    const nofPorter& porter = *shop.GetPorterCrew()->GetPorters().front();
    // Der Gang dauert 720 GF, ein Arbeitsschritt höchstens 360. Mit 3 Raw im Haus wartet er noch
    RTTR_EXEC_TILL(6000, shop.GetNumWares(0) == 3u);
    BOOST_TEST((porter.GetState() == nofPorter::State::Inside));
    RTTR_EXEC_TILL(1000, porter.GetState() == nofPorter::State::OnTrip);
    BOOST_TEST(shop.GetNumWares(0) == 2u);
    BOOST_TEST(helpers::count_if(porter.GetPlanned(), [](const Ware* ware) { return ware->type == RAW; }) == 2);
}

BOOST_FIXTURE_TEST_CASE(NearestSourceAndOnlyOneBuyer, TransportFixture)
{
    // 2 Werkstätten brauchen Raw. 1 Stück liegt an einer Fahne neben ihnen, im Hauptquartier (18 Knoten) keins:
    // Genau eine bestellt es
    init(makeDesc(0));
    const MapPoint pos1 = place(SHOP, FAR);
    const MapPoint pos2 = place(SHOP, FAR + Position(0, 4), pos1);
    const nobUsual& shop1 = get(pos1);
    const nobUsual& shop2 = get(pos2);
    RTTR_EXEC_TILL(4000, shop1.HasWorker() && shop2.HasWorker());
    Ware& ware = layDown(RAW, flagOf(pos1));
    RTTR_EXEC_TILL(600, ware.GetHauler());
    BOOST_TEST(shop1.GetNumOrderedWares(0) + shop2.GetNumOrderedWares(0) == 1u);
    BOOST_TEST(ware.GetHauler()->IsCraftsman());
    RTTR_EXEC_TILL(4000, hq().GetNumRealWares(PRODUCT) == 1u);

    // Jetzt gibt es Raw im Hauptquartier und an der Fahne neben der Werkstatt: Sie holt das an der Fahne
    stock(RAW, 1);
    Ware& nearWare = layDown(RAW, flagOf(pos1));
    RTTR_EXEC_TILL(600, shop1.GetFetchingCraftsman() || shop2.GetFetchingCraftsman());
    BOOST_TEST(nearWare.GetHauler());
    BOOST_TEST(hq().GetNumRealWares(RAW) == 1u);
    RTTR_EXEC_TILL(8000, hq().GetNumRealWares(PRODUCT) == 3u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(WarehousePortersCollectAfterTheDelay, TransportFixture)
{
    init(makeDesc(0));
    const MapPoint pos = place(MAKER, FAR);
    Ware& ware = layDown(OTHER, flagOf(pos));
    const unsigned start = em.GetCurrentGF();
    // 30 s bleibt sie für Käufer liegen
    RTTR_SKIP_GFS(599);
    BOOST_TEST(!ware.GetHauler());
    BOOST_TEST(ware.IsLostWare());
    // Dann stellt das Lager seinen ersten Träger ein, und er holt sie: 18 Knoten hin und zurück
    RTTR_EXEC_TILL(200, ware.GetHauler());
    BOOST_TEST(hq().GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(2000, hq().GetNumRealWares(OTHER) == 1u);
    BOOST_TEST(em.GetCurrentGF() - start <= 600u + TRIP_GFS + 100u);
    checkInventory(OTHER);
    // Auf keiner Straße steht jemand
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        const RoadSegment* road = dir == Direction::NorthWest ? nullptr : flagOf(pos).GetRoute(dir);
        BOOST_TEST((!road || !road->hasCarrier(0)));
    }
}

BOOST_FIXTURE_TEST_CASE(BuildingSiteIsSupplied, TransportFixture)
{
    init(makeDesc(0));
    stock(GoodType::Boards, 10);
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 1), true);
    const MapPoint pos = world.MakeMapPoint(hqPos + FAR);
    world.SetBuildingSite(SHOP, pos, 0);
    BOOST_TEST_REQUIRE(world.GetSpecObj<noBuildingSite>(pos));
    this->BuildRoadForBlds(pos, hqPos);
    RTTR_EXEC_TILL(300, player().GetWares().size() == 2u);
    for(const Ware* ware : player().GetWares())
        BOOST_TEST(ware->GetGoal() == world.GetSpecObj<noBuildingSite>(pos));
    RTTR_EXEC_TILL(10000, world.GetSpecObj<nobUsual>(pos));
    BOOST_TEST(inInventory(GoodType::Boards) == 8u);
    checkInventory(GoodType::Boards);
}

BOOST_FIXTURE_TEST_CASE(CoinsReachTheMilitaryBuilding, TransportFixture)
{
    // Eine Münze, die erst nach dem Einzug der Soldaten entsteht, kommt an: Das Gebäude fragt immer wieder nach
    init(makeDesc(0));
    hq().AddToInventory(PeopleCounts::make(Job::Private, 5), true);
    const MapPoint pos = place(BuildingType::Barracks, FAR);
    const auto& barracks = get<nobMilitary>(pos);
    RTTR_EXEC_TILL(3000, !barracks.IsNewBuilt());
    RTTR_SKIP_GFS(1000);
    layDown(GoodType::Coins, flagOf(pos));
    RTTR_EXEC_TILL(3000, barracks.GetNumCoins() == 1u || inInventory(GoodType::Coins) == 0u);
    stock(GoodType::Coins, 1);
    RTTR_EXEC_TILL(4000, hq().GetNumRealWares(GoodType::Coins) == 0u);
}

BOOST_FIXTURE_TEST_CASE(VolumeLimitsTheLoad, TransportFixture)
{
    // Tragkraft 2, Raw hat Volumen 0,6: Der Arbeiter füllt beide Hände und trägt 3 Raw auf einmal
    init(makeGearDesc(0));
    stock(RAW, 6);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(3000, shop.GetFetchingCraftsman() && !shop.GetFetchingCraftsman()->GetCargo().empty());
    BOOST_TEST(shop.GetFetchingCraftsman()->GetCargo().size() == 3u);
    BOOST_TEST((shop.GetFetchingCraftsman()->GetGear().ware == GoodType::Nothing));
    RTTR_EXEC_TILL(20000, inInventory(PRODUCT) == 6u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(GearIsFetchedUsedAndWornOut, TransportFixture)
{
    init(makeGearDesc(0));
    stock(RAW, 40);
    stock(BASKET, 2);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    const PorterCrew& crew = *shop.GetPorterCrew();
    // Mit dem Basket trägt er 5 statt 3 Raw, mit dem Cart 6: Er will einen Basket, der Cart ginge auch
    BOOST_TEST(shop.GetNumGearPlaces() == 1u);
    const auto& useful = civ::getUsefulGear(world, SHOP);
    BOOST_TEST_REQUIRE(useful.size() == 2u);
    BOOST_TEST((useful.front() == BASKET));
    BOOST_TEST((useful.back() == CART));
    // Er geht ohnehin ins Hauptquartier und bringt ihn mit. Darin trägt er auf dem Heimweg gleich 5 Raw
    RTTR_EXEC_TILL(3000, shop.GetFetchingCraftsman() && !shop.GetFetchingCraftsman()->GetCargo().empty());
    BOOST_TEST(shop.GetFetchingCraftsman()->GetCargo().size() == 6u);
    BOOST_TEST(crew.GetOrderedGear().size() == 1u);
    BOOST_TEST(shop.GetNumMissingGear() == 0u);
    RTTR_EXEC_TILL(1000, !shop.GetFetchingCraftsman());
    // In Gebrauch zählt er nicht mehr zum Inventar, und auf diesem Weg nutzt er sich nicht ab
    BOOST_TEST(inInventory(BASKET) == 1u);
    BOOST_TEST_REQUIRE(crew.GetGear().size() == 1u);
    BOOST_TEST(crew.GetGear().front().nodesLeft == BASKET_NODES);
    // Der nächste Gang: auf dem Hinweg seine Products, auf dem Heimweg 5 Raw im Basket. Jeder Knoten nutzt ihn ab
    RTTR_EXEC_TILL(4000, shop.GetFetchingCraftsman());
    RTTR_EXEC_TILL(1000, !shop.GetFetchingCraftsman()->GetCargo().empty()
                           && shop.GetFetchingCraftsman()->GetCargo().front()->type == RAW);
    BOOST_TEST(shop.GetFetchingCraftsman()->GetCargo().size() == 5u);
    BOOST_TEST((shop.GetFetchingCraftsman()->GetGear().ware == BASKET));
    BOOST_TEST(crew.GetGear().empty());
    BOOST_TEST(crew.GetAllGear().size() == 1u);
    RTTR_EXEC_TILL(1000, !shop.GetFetchingCraftsman());
    BOOST_TEST_REQUIRE(crew.GetGear().size() == 1u);
    BOOST_TEST(crew.GetGear().front().nodesLeft == BASKET_NODES - 2u * NODES);
    // Nach 200 Knoten ist er kaputt. Rechtzeitig vorher kommt der zweite
    RTTR_EXEC_TILL(20000, inInventory(BASKET) == 0u);
    BOOST_TEST(crew.GetAllGear().size() == 1u);
    RTTR_EXEC_TILL(60000, inInventory(PRODUCT) == 40u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(NoGearForASmallLoad, TransportFixture)
{
    // Passt alles in die Hände, bleibt der Basket im Haus und nutzt sich nicht ab
    init(makeGearDesc(0));
    stock(RAW, 5);
    stock(BASKET, 1);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(4000, shop.GetPorterCrew()->GetGear().size() == 1u);
    // Alle Products sind im Lager, er nimmt auf dem Hinweg also auch nichts mit
    RTTR_EXEC_TILL(20000, hq().GetNumRealWares(PRODUCT) == 5u);
    stock(RAW, 2);
    RTTR_EXEC_TILL(4000, shop.GetFetchingCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetGear().ware == GoodType::Nothing));
    RTTR_EXEC_TILL(4000, !shop.GetFetchingCraftsman());
    BOOST_TEST_REQUIRE(shop.GetPorterCrew()->GetGear().size() == 1u);
    BOOST_TEST(shop.GetPorterCrew()->GetGear().front().nodesLeft == BASKET_NODES);
}

BOOST_FIXTURE_TEST_CASE(GearIsOrderedWhenItIsMissing, TransportFixture)
{
    // Ein Platz für den Arbeiter und einer je Stelle für Träger. Bestellt wird erst, wenn jemand mehr tragen könnte
    init(makeGearDesc(2));
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    BOOST_TEST(shop.GetNumGearPlaces() == 3u);
    PorterCrew& crew = *shop.GetPorterCrew();
    const unsigned now = em.GetCurrentGF();
    BOOST_TEST(crew.GetNumMissingGear(3, now) == 0u);
    crew.GearWasMissing(now);
    BOOST_TEST(crew.GetNumMissingGear(3, now) == 1u);
    BOOST_TEST(crew.GetNumMissingGear(0, now) == 0u); // Nie mehr als Plätze
    // Nach 10 Minuten ist es vergessen, mit einem neuen Transportmittel sofort
    BOOST_TEST(crew.GetNumMissingGear(3, now + 12000) == 1u);
    BOOST_TEST(crew.GetNumMissingGear(3, now + 12001) == 0u);
    crew.AddNewGear(BASKET);
    BOOST_TEST(crew.GetNumMissingGear(3, now) == 0u);
    crew.GearWasMissing(now);
    BOOST_TEST(crew.GetNumMissingGear(3, now) == 1u);
    BOOST_TEST(crew.GetNumMissingGear(1, now) == 0u);
    // Fast kaputt (10 % von 200 Knoten): Der Ersatz wird schon bestellt
    BOOST_TEST((crew.TakeGear(100).ware == BASKET));
    crew.PutGear({BASKET, 20, 0});
    BOOST_TEST(crew.GetNumMissingGear(1, now) == 1u);
    crew.TakeGear(100);
    crew.PutGear({BASKET, 0, 0}); // Kaputt
    BOOST_TEST(crew.GetGear().empty());

    // Im Betrieb nie mehr als eins je Person
    stock(RAW, 100);
    stock(BASKET, 10);
    RTTR_EXEC_TILL(4000, !crew.GetAllGear().empty());
    for(unsigned i = 0; i < 30; i++)
    {
        RTTR_SKIP_GFS(500);
        BOOST_TEST(crew.GetAllGear().size() + crew.GetOrderedGear().size() <= 2u + crew.GetNumHired());
    }
}

BOOST_FIXTURE_TEST_CASE(HeavyWaresNeedACart, TransportFixture)
{
    init(makeGearDesc(0));
    // Other hat Volumen 4: Ohne Cart holt es niemand, und die Fahne sagt, was fehlt
    const MapPoint pos = place(MAKER, FAR);
    Ware& ware = layDown(OTHER, flagOf(pos));
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(!ware.GetHauler());
    BOOST_TEST((player().GetHaulage().GetMissingGearFor(player(), OTHER) == CART));
    BOOST_TEST((player().GetHaulage().GetMissingGearFor(player(), RAW) == GoodType::Nothing));
    // Dafür stellt das Lager auch niemanden ein
    BOOST_TEST(player().GetHaulage().GetWaitingJobs(hq()).num == 0u);
    // Ein Basket reicht nicht (3 von 4), ein Cart schon
    stock(BASKET, 1);
    RTTR_SKIP_GFS(500);
    BOOST_TEST(!ware.GetHauler());
    stock(CART, 1);
    RTTR_EXEC_TILL(500, ware.GetHauler());
    BOOST_TEST((ware.GetHauler()->GetGear().ware == CART));
    BOOST_TEST((player().GetHaulage().GetMissingGearFor(player(), OTHER) == GoodType::Nothing));
    RTTR_EXEC_TILL(3000, hq().GetNumRealWares(OTHER) == 1u);
    RTTR_EXEC_TILL(3000, hq().GetPorterCrew()->GetGear().size() == hq().GetPorterCrew()->GetAllGear().size());
    checkInventory(OTHER);
    // Der Träger hat den Cart benutzt, hin und zurück. Die Ware lag an der Fahne, ein Knoten weniger als bis ins Haus
    const auto& gear = hq().GetPorterCrew()->GetGear();
    BOOST_TEST(helpers::contains_if(gear, [](const GearItem& item) {
        return item.ware == CART && item.nodesLeft == CART_NODES - 2u * (NODES - 1u);
    }));
}

BOOST_FIXTURE_TEST_CASE(WarehouseBringsWhatIsTooHeavyForTheBuilding, TransportFixture)
{
    // Die Werkstatt braucht Other (Volumen 4). Ihre Leute können es nicht tragen, ein Lagerträger bringt es mit dem
    // Cart
    WorldDescription desc = makeGearDesc(0);
    desc.workshops[0].inputs = {InputDesc{{"Other"}}};
    init(desc);
    stock(OTHER, 2);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    // Ohne Cart ist nichts reserviert
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(shop.HasWorker());
    BOOST_TEST(shop.GetNumOrderedWares(0) == 0u);
    BOOST_TEST(hq().GetNumRealWares(OTHER) == 2u);
    stock(CART, 1);
    RTTR_EXEC_TILL(1000, findLoadedPorter());
    BOOST_TEST((findLoadedPorter()->GetWorkplace() == &hq()));
    BOOST_TEST((findLoadedPorter()->GetGear().ware == CART));
    RTTR_EXEC_TILL(10000, inInventory(PRODUCT) == 2u);
    BOOST_TEST(inInventory(OTHER) == 0u);
}

BOOST_FIXTURE_TEST_CASE(AnimalsWalkOnARope, TransportFixture)
{
    // Ein großes Tier führt man allein, egal mit welchem Transportmittel. Es braucht auch keins
    WorldDescription desc = makeGearDesc(0);
    desc.wares[2].walks = true;
    init(desc);
    stock(CART, 5);
    const MapPoint pos = place(MAKER, FAR);
    Ware& first = layDown(OTHER, flagOf(pos));
    Ware& second = layDown(OTHER, flagOf(pos));
    layDown(GoodType::Coal, flagOf(pos));
    RTTR_EXEC_TILL(1000, first.GetHauler());
    BOOST_TEST(first.GetHauler()->GetPlanned().size() == 1u);
    BOOST_TEST((first.GetHauler()->GetGear().ware == GoodType::Nothing));
    RTTR_EXEC_TILL(6000, hq().GetNumRealWares(OTHER) + (findLoadedPorter() ? 1u : 0u) >= 1u);
    for(const nofPorter* porter : findPorters())
        BOOST_TEST((porter->GetCargo().size() <= 1u
                    || !world.GetTechTree().GetContent().IsWalking(porter->GetCargo().front()->type)));
    BOOST_TEST((!second.GetHauler() || second.GetHauler() != first.GetHauler()));
    RTTR_EXEC_TILL(6000, hq().GetNumRealWares(OTHER) == 2u);
}

BOOST_FIXTURE_TEST_CASE(WarehousePortersGetGear, TransportFixture)
{
    // Lagerträger bekommen eins aus dem Bestand ihres Lagers, das mit der größten Tragkraft zuerst, sobald eine Ladung
    // nicht in die Hände passt
    init(makeGearDesc(0));
    stock(CART, 1);
    stock(BASKET, 3);
    const MapPoint whPos = place(BuildingType::Storehouse, FAR);
    auto& storehouse = get<nobStorehouse>(whPos);
    // 2 Boards passen in die Hände
    layDown(GoodType::Boards, *hq().GetFlag());
    layDown(GoodType::Boards, *hq().GetFlag());
    RTTR_EXEC_TILL(1000, hq().GetNumRealWares(GoodType::Boards) == 2u);
    BOOST_TEST(inInventory(CART) == 1u);
    // 3 nicht mehr. Der erste Träger geht noch ohne los
    for(unsigned i = 0; i < 3; i++)
        layDown(GoodType::Boards, *hq().GetFlag());
    RTTR_EXEC_TILL(1000, hq().GetNumRealWares(GoodType::Boards) == 5u);
    BOOST_TEST(inInventory(CART) == 0u);
    BOOST_TEST(inInventory(BASKET) == 3u);
    for(unsigned i = 0; i < 3; i++)
        layDown(GoodType::Boards, *hq().GetFlag());
    RTTR_EXEC_TILL(1000, findLoadedPorter());
    BOOST_TEST(findLoadedPorter()->GetCargo().size() == 3u);
    BOOST_TEST((findLoadedPorter()->GetGear().ware == CART));
    // Ein anderes Lager ohne eigene: Ein Träger bringt eins
    storehouse.AddToInventory(PeopleCounts::make(Job::Helper, 1), true);
    for(unsigned i = 0; i < 3; i++)
        layDown(GoodType::Boards, flagOf(whPos));
    RTTR_EXEC_TILL(6000, storehouse.GetPorterCrew()->GetAllGear().size() == 1u);
    BOOST_TEST((storehouse.GetPorterCrew()->GetAllGear().front().ware == BASKET));
    checkInventory(BASKET);
}

namespace {
const GoodType FEED = getCustomGood(5);
/// Der Esel trägt 4 mehr und frisst 1 Feed je 400 Knoten. Für den längsten Gang braucht er davon 0,79
constexpr unsigned NODES_PER_FEED = 400, DONKEY_NODES = 5000;

/// makeGearDesc mit einem Esel (dem Cart) und seinem Futter. Der Basket ist nur eine Ware
WorldDescription makeDonkeyDesc(const unsigned porters)
{
    WorldDescription desc = makeGearDesc(porters);
    desc.wares.push_back(makeWare("Feed"));
    desc.wares[4].walks = true;
    desc.wares[4].volume = 200;
    TransportGearDesc donkey;
    donkey.ware = "Cart";
    donkey.capacity = 400;
    donkey.durability = DONKEY_NODES;
    donkey.animal = "Donkey";
    donkey.fuel = FuelDesc();
    donkey.fuel->tags = {"Feed"};
    donkey.fuel->per = NODES_PER_FEED;
    desc.transportGear = {donkey};
    return desc;
}
const GoodType DONKEY = CART;
} // namespace

BOOST_FIXTURE_TEST_CASE(DonkeyCarriesAndEats, TransportFixture)
{
    init(makeDonkeyDesc(0));
    stock(RAW, 60);
    stock(DONKEY, 1);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    PorterCrew& crew = *shop.GetPorterCrew();
    // Ohne Futter im Lager will niemand einen Esel
    BOOST_TEST((civ::getUsefulGear(world, SHOP) == std::vector<GoodType>{DONKEY}));
    BOOST_TEST(shop.GetUsableGear().empty());
    RTTR_SKIP_GFS(6000);
    BOOST_TEST(shop.HasWorker());
    BOOST_TEST(crew.GetAllGear().empty());
    BOOST_TEST(crew.GetOrderedGear().empty());
    BOOST_TEST(inInventory(DONKEY) == 1u);

    // Mit Futter: Der Arbeiter bringt den Esel mit, und der trägt auf dem Heimweg schon
    stock(FEED, 10);
    BOOST_TEST(shop.GetUsableGear().size() == 1u);
    RTTR_EXEC_TILL(6000, !crew.GetGear().empty());
    BOOST_TEST(inInventory(DONKEY) == 0u);
    const unsigned kind = 0;
    BOOST_TEST_REQUIRE(shop.GetFuelNeeds().size() == 1u);
    BOOST_TEST(shop.GetFuelNeeds().front().kind == kind);
    BOOST_TEST(shop.GetFuelNeeds().front().places == 4u);
    // Noch hat er nichts zu fressen: Der Arbeiter geht ohne ihn und bringt Futter mit
    BOOST_TEST(crew.GetFuel().GetParts(kind) == 0u);
    BOOST_TEST(!crew.IsReady(crew.GetGear().front()));
    BOOST_TEST(crew.GetBestFreeGear() == 0u);
    RTTR_EXEC_TILL(6000, shop.GetFetchingCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetGear().ware == GoodType::Nothing));
    RTTR_EXEC_TILL(6000, crew.GetFuel().GetParts(kind) > 0u);
    RTTR_EXEC_TILL(100, crew.GetFuel().GetOrdered(kind).empty());
    const unsigned stored = crew.GetFuel().GetParts(kind);
    BOOST_TEST(stored % civ::Fuel::WARE_PARTS == 0u);
    BOOST_TEST(inInventory(FEED) == 10u - stored / civ::Fuel::WARE_PARTS);
    BOOST_TEST(crew.IsReady(crew.GetGear().front()));

    // Jetzt geht der Esel mit und trägt 6 Volumen
    RTTR_EXEC_TILL(12000, shop.GetFetchingCraftsman() && shop.GetFetchingCraftsman()->GetGear().ware == DONKEY);
    const civ::Fuel fuel = civ::getActiveContent().GetTransportGear(DONKEY)->GetFuels().front().fuel;
    // Was es an Futter gibt: im Lager und unterwegs (Inventar), im Haus, beim Esel
    const auto countFeed = [&]() {
        const auto& all = crew.GetAllGear();
        return inInventory(FEED) * civ::Fuel::WARE_PARTS + crew.GetFuel().GetParts(kind)
               + (all.empty() ? 0u : fuel.GetParts(all.front().fuelNodes));
    };
    const unsigned before = countFeed();
    RTTR_EXEC_TILL(1000, !shop.GetFetchingCraftsman()->GetCargo().empty()
                           && shop.GetFetchingCraftsman()->GetCargo().front()->type != PRODUCT);
    BOOST_TEST(shop.GetFetchingCraftsman()->GetCargo().size() > 3u);
    RTTR_EXEC_TILL(1000, !shop.GetFetchingCraftsman());
    BOOST_TEST_REQUIRE(crew.GetGear().size() == 1u);
    BOOST_TEST(crew.GetGear().front().nodesLeft == DONKEY_NODES - 2u * NODES);
    // 36 Knoten: 0,09 Feed. Was er für den längsten Gang mitgenommen hatte, ist wieder da
    const unsigned eaten = before - countFeed();
    BOOST_TEST(eaten >= 2u * NODES * civ::Fuel::WARE_PARTS / NODES_PER_FEED);
    BOOST_TEST(eaten <= 2u * NODES * civ::Fuel::WARE_PARTS / NODES_PER_FEED + 2u);
    checkInventory(RAW);

    saveAndLoad();
    RTTR_EXEC_TILL(60000, inInventory(PRODUCT) == 60u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

namespace {
const GoodType WAGON = getCustomGood(6);
constexpr unsigned OX_SPEED = 50, WAGON_NODES = 8000;
/// makeDonkeyDesc, aber das Tier ist ein Ochse: Es trägt nichts auf dem Rücken und zieht 10 mehr mit halbem Tempo. Ein
/// Wagen hält 8000 Knoten
WorldDescription makeOxDesc(const unsigned porters)
{
    WorldDescription desc = makeDonkeyDesc(porters);
    desc.wares.push_back(makeWare("Wagon"));
    // Raw wird so schwer wie ein Stamm: 1 in den Händen, 6 im Wagen
    desc.wares[0].volume = 200;
    TransportGearDesc& ox = desc.transportGear.front();
    ox.capacity = 0;
    ox.pull = GearPullDesc();
    ox.pull->capacity = 1000;
    ox.pull->speed = OX_SPEED;
    ox.pull->fuel = FuelDesc();
    ox.pull->fuel->tags = {"Wagon"};
    ox.pull->fuel->per = WAGON_NODES;
    return desc;
}
const GoodType OX = CART;
} // namespace

BOOST_FIXTURE_TEST_CASE(OxPullsAWagon, TransportFixture)
{
    // F-307 „Ochsen und Wagen“: Ohne Wagen will niemand einen Ochsen
    init(makeOxDesc(0));
    stock(RAW, 200);
    stock(OX, 1);
    stock(FEED, 10);
    const MapPoint pos = place(SHOP, FAR);
    nobUsual& shop = get(pos);
    PorterCrew& crew = *shop.GetPorterCrew();
    RTTR_EXEC_TILL(3000, shop.HasWorker());
    BOOST_TEST(shop.GetUsableGear().empty());
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(OX) == 1u);

    stock(WAGON, 2);
    BOOST_TEST(shop.GetUsableGear().size() == 1u);
    RTTR_EXEC_TILL(6000, !crew.GetGear().empty());
    // Futter wie beim Esel, dazu 1 Wagen: Er hält viele Gänge
    const auto needs = shop.GetFuelNeeds();
    BOOST_TEST_REQUIRE(needs.size() == 2u);
    BOOST_TEST(needs[0].places == 4u);
    BOOST_TEST(needs[1].places == 1u);
    BOOST_TEST(!needs[1].isOptional);
    // Für Futter und Wagen geht der Arbeiter eigens los: Neben einem Raw hat nichts mehr Platz in seinen Händen. Ist
    // beides da, zieht der Ochse 12 Volumen
    RTTR_EXEC_TILL(20000, shop.GetFetchingCraftsman() && shop.GetFetchingCraftsman()->GetGear().ware == OX);
    BOOST_TEST(shop.GetFetchingCraftsman()->GetCapacity() == 1200u);
    BOOST_TEST(inInventory(WAGON) == 1u);
    // Ein Gang dauert mit halbem Tempo doppelt so lange
    const unsigned start = em.GetCurrentGF();
    RTTR_EXEC_TILL(3000, !shop.GetFetchingCraftsman());
    const unsigned duration = em.GetCurrentGF() - start;
    BOOST_TEST(duration >= TRIP_GFS * 100u / OX_SPEED);
    BOOST_TEST(duration <= TRIP_GFS * 100u / OX_SPEED + 60u);
    // Abgenutzt sind der Ochse und der Wagen
    BOOST_TEST_REQUIRE(crew.GetGear().size() == 1u);
    BOOST_TEST(crew.GetGear().front().nodesLeft == DONKEY_NODES - 2u * NODES);
    BOOST_TEST(crew.GetFuel().GetParts(needs[1].kind)
               <= civ::Fuel::WARE_PARTS - 2u * NODES * civ::Fuel::WARE_PARTS / WAGON_NODES);
    BOOST_TEST(crew.GetFuel().GetParts(needs[1].kind) > civ::Fuel::WARE_PARTS / 2u);

    BOOST_TEST(shop.GetNumMissingFuel(needs[1]) == 0u);

    // Der Wagen ist fast hinüber und reicht für keinen Gang mehr: Der nächste kommt
    BOOST_TEST_REQUIRE(crew.GetFuel().Take(civ::getActiveContent().GetTransportGear(OX)->GetFuels()[1].fuel, 7800));
    BOOST_TEST(!crew.IsReady(crew.GetGear().front()));
    BOOST_TEST(shop.GetNumMissingFuel(needs[1]) == 1u);
    RTTR_EXEC_TILL(20000, inInventory(WAGON) == 0u);
    saveAndLoad();
    RTTR_EXEC_TILL(200000, inInventory(PRODUCT) == 200u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
}

BOOST_FIXTURE_TEST_CASE(FastestGearForTheLoad, TransportFixture)
{
    // Basket (trägt 1,5 dazu, 100 %) und Ochse mit Wagen (10 dazu, 50 %): Der Gang soll so kurz wie möglich dauern
    WorldDescription desc = makeOxDesc(0);
    TransportGearDesc basket;
    basket.ware = "Basket";
    basket.capacity = 150;
    basket.durability = 200;
    desc.transportGear.push_back(basket);
    init(desc);
    PorterCrew crew;
    crew.AddNewGear(OX);
    crew.AddNewGear(BASKET);
    // Nichts da für den Ochsen
    BOOST_TEST(crew.GetBestFreeGear() == 150u);
    const auto fuels = civ::getActiveContent().GetTransportGear(OX)->GetFuels();
    BOOST_TEST_REQUIRE(fuels.size() == 2u);
    crew.GetFuel().AddWare(fuels[0].fuel.kind);
    BOOST_TEST(crew.GetBestFreeGear() == 150u);
    crew.GetFuel().AddWare(fuels[1].fuel.kind);
    BOOST_TEST(crew.GetBestFreeGear() == 1000u);
    GearItem item = crew.TakeGear(100);
    BOOST_TEST((item.ware == BASKET));
    crew.PutGear(item);
    item = crew.TakeGear(200);
    BOOST_TEST((item.ware == OX));
    BOOST_TEST(item.fuelNodes == civ::getActiveContent().GetLongestTrip(false));
    BOOST_TEST(crew.GetFuel().GetParts(fuels[1].fuel.kind) < civ::Fuel::WARE_PARTS);
    // Zurück ohne einen Schritt: Nichts ist verbraucht
    crew.PutGear(item);
    for(const auto& use : fuels)
        BOOST_TEST(crew.GetFuel().GetParts(use.fuel.kind) == civ::Fuel::WARE_PARTS);
}

BOOST_FIXTURE_TEST_CASE(WarehouseFeedsItsDonkeys, TransportFixture)
{
    // Other hat Volumen 4: Ein Lagerträger holt es nur mit dem Esel, und nur wenn der etwas zu fressen hat
    init(makeDonkeyDesc(0));
    const MapPoint pos = place(MAKER, FAR);
    stock(DONKEY, 1);
    Ware& ware = layDown(OTHER, flagOf(pos));
    RTTR_SKIP_GFS(2000);
    BOOST_TEST(!ware.GetHauler());
    BOOST_TEST(inInventory(DONKEY) == 1u);
    stock(FEED, 3);
    RTTR_EXEC_TILL(500, ware.GetHauler());
    BOOST_TEST((ware.GetHauler()->GetGear().ware == DONKEY));
    BOOST_TEST(ware.GetHauler()->GetGear().fuelNodes == civ::getActiveContent().GetLongestTrip(true));
    // Das Lager nimmt das Futter aus seinem Bestand, es zählt gleich als verbraucht
    BOOST_TEST(inInventory(FEED) == 2u);
    BOOST_TEST(hq().GetNumRealWares(FEED) == 2u);
    BOOST_TEST(player().GetEconomyStatistics().GetTotalUsed(FEED, WareUse::Fuel) == 1u);
    saveAndLoad();
    RTTR_EXEC_TILL(3000, hq().GetNumRealWares(OTHER) == 1u);
    RTTR_EXEC_TILL(500, hq().GetPorterCrew()->GetGear().size() == 1u);
    const PorterCrew& crew = *hq().GetPorterCrew();
    // Nach dem Gang (34 Knoten) sind 0,915 Feed übrig: genug für den nächsten, aus dem Bestand kommt nichts dazu
    BOOST_TEST(crew.GetGear().front().fuelNodes == 0u);
    BOOST_TEST(crew.GetFuel().GetParts(0) <= civ::Fuel::WARE_PARTS - 34u * civ::Fuel::WARE_PARTS / NODES_PER_FEED);
    BOOST_TEST(crew.GetFuel().GetParts(0) + 2u >= civ::Fuel::WARE_PARTS - 34u * civ::Fuel::WARE_PARTS / NODES_PER_FEED);
    BOOST_TEST(inInventory(FEED) == 2u);
    checkInventory(OTHER);
}

BOOST_FIXTURE_TEST_CASE(ToolNeedsFuel, TransportFixture)
{
    // Das Werkzeug Basket (+ 100 % Tempo) braucht 1 Feed je 2 Arbeitsschritte. Ohne wirkt es nicht und nutzt sich nicht
    // ab
    WorldDescription desc = makeGearDesc(0);
    desc.transportGear.clear();
    desc.wares.push_back(makeWare("Feed"));
    desc.toolMaterials.emplace_back();
    desc.toolMaterials.back().name = desc.toolMaterials.back().title = "Iron";
    ToolDesc tool;
    tool.ware = "Basket";
    tool.material = "Iron";
    tool.durability = 100;
    tool.speed = 100;
    tool.fuel = FuelDesc();
    tool.fuel->tags = {"Feed"};
    tool.fuel->per = 2;
    desc.tools.push_back(tool);
    BuildingToolsDesc buildingTools;
    buildingTools.baseSpeed = 100;
    buildingTools.tools = {{"Basket"}};
    desc.workshops[0].tools = buildingTools;
    init(desc);
    stock(RAW, 100);
    stock(BASKET, 1);
    const MapPoint pos = place(SHOP, Position(4, 2));
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(6000, shop.GetToolSlots().front().tool == BASKET);
    BOOST_TEST(shop.GetWorkSpeed() == 100u);
    const unsigned made = inInventory(PRODUCT);
    RTTR_EXEC_TILL(6000, inInventory(PRODUCT) == made + 3u);
    BOOST_TEST(shop.GetToolSlots().front().stepsLeft == 100u);
    BOOST_TEST(!shop.GetReadyToolSlots().front());

    // Mit Feed im Lager bringt er es mit, wenn er Raw holt: 4 Stück passen in den Vorrat
    stock(FEED, 20);
    RTTR_EXEC_TILL(6000, shop.GetPorterCrew()->GetFuel().GetParts(0) > 0u);
    BOOST_TEST(shop.GetWorkSpeed() == 200u);
    const unsigned stepsLeft = shop.GetToolSlots().front().stepsLeft;
    RTTR_EXEC_TILL(20000, shop.GetToolSlots().front().stepsLeft == stepsLeft - 20u);
    // 20 Schritte: 10 Feed. Im Vorrat liegen höchstens 4
    const unsigned used = 20u - inInventory(FEED);
    BOOST_TEST(used >= 10u);
    BOOST_TEST(used <= 10u + 4u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(GearOutlivesTheBuilding, TransportFixture)
{
    // Abriss: Was noch mindestens die Hälfte seiner Haltbarkeit hat, kommt ins Lager. Der Rest ist verloren
    init(makeGearDesc(0));
    stock(RAW, 40);
    stock(BASKET, 1);
    MapPoint pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(4000, get(pos).GetPorterCrew()->GetGear().size() == 1u);
    BOOST_TEST(inInventory(BASKET) == 0u);
    this->DestroyBuilding(pos);
    RTTR_EXEC_TILL(4000, inInventory(BASKET) == 1u);
    checkInventory(BASKET);
    RTTR_SKIP_GFS(6000);
    // Unterwegs mit dem Basket, bis weniger als die Hälfte übrig ist
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(20000, get(pos).GetFetchingCraftsman() && get(pos).GetFetchingCraftsman()->GetGear().ware == BASKET
                            && get(pos).GetFetchingCraftsman()->GetGear().nodesLeft < BASKET_NODES / 2u);
    this->DestroyBuilding(pos);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(inInventory(BASKET) == 0u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(SavedWithGear, TransportFixture)
{
    init(makeGearDesc(0));
    stock(RAW, 60);
    stock(BASKET, 6);
    stock(CART, 2);
    const MapPoint pos = place(SHOP, FAR);
    // Bestellt, im Haus, in der Hand
    RTTR_EXEC_TILL(4000, !get(pos).GetPorterCrew()->GetOrderedGear().empty());
    saveAndLoad();
    BOOST_TEST(get(pos).GetPorterCrew()->GetOrderedGear().size() == 1u);
    RTTR_EXEC_TILL(4000, !get(pos).GetPorterCrew()->GetGear().empty());
    saveAndLoad();
    BOOST_TEST(get(pos).GetPorterCrew()->GetGear().front().nodesLeft == BASKET_NODES);
    const auto findUser = [&]() -> const nofPorter* {
        for(const nofPorter* porter : findPorters())
        {
            if(porter->GetWorkplace() == &get(pos) && porter->GetGear().ware == BASKET && !porter->GetCargo().empty())
                return porter;
        }
        return nullptr;
    };
    RTTR_EXEC_TILL(8000, findUser());
    const unsigned left = findUser()->GetGear().nodesLeft;
    BOOST_TEST(left < BASKET_NODES);
    saveAndLoad();
    BOOST_TEST_REQUIRE(findUser());
    BOOST_TEST(findUser()->GetGear().nodesLeft == left);
    RTTR_EXEC_TILL(90000, inInventory(PRODUCT) == 60u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(SiteForgetsTheWaresOfALostFlag, TransportFixture)
{
    // T87 „Absturz beim Speichern“ (Nutzer 2026-12-26): Die 2 Boards einer Baustelle und 2 ohne Ziel liegen an einer
    // Fahne, die verschwindet. Beim Verlust des zweiten bestellte die Baustelle Ersatz und bekam das erste, das es
    // schon nicht mehr gab. Beim nächsten Speichern stürzte das Spiel ab
    init(makeDesc(1));
    hq().TakeWares(GoodType::Boards, hq().GetNumRealWares(GoodType::Boards), WareUse::Lost);
    const MapPoint makerPos = place(MAKER, Position(-14, 0));
    const MapPoint makerFlag = world.GetNeighbour(makerPos, Direction::SouthEast);
    for(unsigned i = 0; i < 4; ++i)
        layDown(GoodType::Boards, flagOf(makerPos));
    const MapPoint pos = world.MakeMapPoint(hqPos + FAR);
    world.SetBuildingSite(SHOP, pos, 0);
    this->BuildRoadForBlds(pos, hqPos);
    const auto& site = get<noBuildingSite>(pos);
    const auto getOrdered = [&site]() {
        std::vector<const Ware*> result;
        for(const auto& material : site.GetMaterials())
            result.insert(result.end(), material.ordered.begin(), material.ordered.end());
        return result;
    };
    RTTR_EXEC_TILL(300, getOrdered().size() == 2u);
    BOOST_TEST_REQUIRE(flagOf(makerPos).GetNumWares() == 4u);
    this->DestroyFlag(makerFlag);
    BOOST_TEST(player().GetWares().empty());
    BOOST_TEST(getOrdered().empty());
    BOOST_TEST(site.GetNumMissing(0) == 2u);
    BOOST_TEST(inInventory(GoodType::Boards) == 0u);
    // Erst mit dem nächsten Ereignis verschwindet, was zerstört wurde
    RTTR_SKIP_GFS(100);
    saveAndLoad();
}

BOOST_FIXTURE_TEST_CASE(SavedOnTheWay, TransportFixture)
{
    // Gespeichert, während ein Träger, der Arbeiter und ein Lagerträger unterwegs sind
    init(makeDesc(1));
    stock(RAW, 20);
    const MapPoint pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(6000, get(pos).GetFetchingCraftsman());
    saveAndLoad();
    BOOST_TEST(get(pos).GetFetchingCraftsman());
    RTTR_EXEC_TILL(6000, get(pos).GetFetchingCraftsman() && !get(pos).GetFetchingCraftsman()->GetCargo().empty());
    saveAndLoad();
    RTTR_EXEC_TILL(6000, get(pos).GetPorterCrew()->GetNumHired() == 1u);
    saveAndLoad();
    BOOST_TEST_REQUIRE(get(pos).GetPorterCrew()->GetNumHired() == 1u);
    RTTR_EXEC_TILL(6000, !get(pos).GetPorterCrew()->GetPorters().front()->GetCargo().empty());
    saveAndLoad();
    RTTR_EXEC_TILL(6000, hq().GetPorterCrew()->GetNumHired() > 0u && findLoadedPorter());
    saveAndLoad();
    RTTR_EXEC_TILL(60000, hq().GetNumRealWares(PRODUCT) == 20u);
    checkInventory(RAW);
    checkInventory(PRODUCT);
    // Einmal gezählt: die Träger im Haus und im Lager
    BOOST_TEST(people()[Job::Porter] == findPorters().size());
}

BOOST_FIXTURE_TEST_CASE(NothingIsLostTrackOf, TransportFixture)
{
    // Mitten im Gang verschwindet das eigene Gebäude, das Ziel, die Straße oder die Fahne. Danach stimmt die Inventur,
    // niemand hält eine Ware für einen Gang vorgemerkt, den es nicht mehr gibt
    const auto check = [&]() {
        RTTR_SKIP_GFS(6000);
        checkInventory(RAW);
        checkInventory(PRODUCT);
        checkInventory(GoodType::Boards);
        BOOST_TEST(people()[Job::Porter] == findPorters().size());
        for(const Ware* ware : player().GetWares())
        {
            if(ware->GetHauler())
                BOOST_TEST(helpers::contains(findPorters(), ware->GetHauler()));
        }
    };
    init(makeDesc(1));
    stock(RAW, 100);
    stock(GoodType::Boards, 30);
    // Der Arbeiter ist mit der Ware unterwegs: sein Gebäude verschwindet
    MapPoint pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(6000, findLoadedPorter());
    BOOST_TEST_REQUIRE(findLoadedPorter()->IsCraftsman());
    this->DestroyBuilding(pos);
    BOOST_TEST_REQUIRE(!world.GetSpecObj<nobUsual>(pos));
    check();
    // Er kam ins Lager zurück, mit der Ware
    BOOST_TEST(hq().GetNumRealWares(RAW) == 100u);

    // Der angestellte Träger ist unterwegs: sein Gebäude verschwindet
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(12000, get(pos).GetPorterCrew()->GetNumHired() == 1u
                            && !get(pos).GetPorterCrew()->GetPorters().front()->GetCargo().empty());
    this->DestroyBuilding(pos);
    check();

    // Die Straße unter beiden verschwindet
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    pos = place(SHOP, FAR);
    RTTR_EXEC_TILL(12000, get(pos).GetFetchingCraftsman() && get(pos).GetPorterCrew()->GetNumHired() == 1u
                            && findLoadedPorter());
    this->DestroyFlag(world.GetNeighbour(pos, Direction::SouthEast));
    BOOST_TEST(!world.GetSpecObj<nobUsual>(pos));
    check();

    // Eine Baustelle verschwindet, während ihr Material unterwegs ist
    hq().AddToInventory(PeopleCounts::make(Job::Builder, 1), true);
    const unsigned boards = inInventory(GoodType::Boards);
    world.SetBuildingSite(SHOP, pos, 0);
    this->BuildRoadForBlds(pos, hqPos);
    RTTR_EXEC_TILL(3000, findLoadedPorter() && findLoadedPorter()->GetCargo().front()->type == GoodType::Boards);
    this->DestroyBuilding(pos);
    check();
    BOOST_TEST(hq().GetNumRealWares(GoodType::Boards) == boards);

    // Eine bestellte Ware liegt an einer Fahne, die verschwindet, bevor jemand sie holt
    const MapPoint makerPos = place(MAKER, Position(-14, 0));
    pos = place(SHOP, FAR);
    stock(RAW, 0);
    RTTR_EXEC_TILL(4000, get(pos).HasWorker());
    layDown(RAW, flagOf(makerPos));
    this->DestroyFlag(world.GetNeighbour(makerPos, Direction::SouthEast));
    check();
    // Alles arbeitet weiter
    const unsigned products = inInventory(PRODUCT);
    RTTR_EXEC_TILL(6000, inInventory(PRODUCT) > products);
}

BOOST_FIXTURE_TEST_CASE(WarehouseDisappears, TransportFixture)
{
    // Ein Lager mit Trägern unterwegs wird abgerissen: Die Träger verlieren ihre Stelle, seine Waren sind verloren
    init(makeDesc(0));
    const MapPoint whPos = place(BuildingType::Storehouse, FAR);
    const MapPoint makerPos = place(MAKER, FAR + Position(0, 6), whPos);
    auto& storehouse = get<nobStorehouse>(whPos);
    storehouse.AddToInventory(PeopleCounts::make(Job::Helper, 5), true);
    layDown(OTHER, flagOf(makerPos));
    layDown(OTHER, flagOf(makerPos));
    RTTR_EXEC_TILL(4000, findLoadedPorter());
    BOOST_TEST((findLoadedPorter()->GetWorkplace() == &storehouse));
    this->DestroyBuilding(whPos);
    RTTR_EXEC_TILL(6000, hq().GetNumRealWares(OTHER) == 2u);
    checkInventory(OTHER);
    BOOST_TEST(people()[Job::Porter] == findPorters().size());
}

namespace {
struct LongWorldFixture : public TransportFixtureBase<240, 24>
{
    /// Straße nach Osten in Stücken von 40 Knoten: Gebäude 40, 80, 120 und 150 Knoten vom Hauptquartier
    std::vector<MapPoint> flags;
    MapPoint placeFar(const BuildingType bld, const unsigned x)
    {
        MapPoint last = world.GetNeighbour(hqPos, Direction::SouthEast);
        for(unsigned pos = 40; pos < x; pos += 40)
        {
            const MapPoint cur =
              world.MakeMapPoint(Position(world.GetNeighbour(hqPos, Direction::SouthEast)) + Position(pos, 0));
            if(!world.GetSpecObj<noFlag>(cur))
            {
                std::vector<Direction> route(40, Direction::East);
                this->BuildRoad(last, false, route);
                BOOST_TEST_REQUIRE(world.GetSpecObj<noFlag>(cur));
            }
            last = cur;
        }
        const MapPoint pos = world.MakeMapPoint(hqPos + Position(x, 0));
        BuildingFactory::CreateBuilding(world, bld, pos, 0, Nation::Romans);
        const auto* flag = world.GetSpecObj<noFlag>(last);
        if(!flag->GetRoute(Direction::East))
        {
            this->BuildRoad(last, false, std::vector<Direction>((x - 1u) % 40u + 1u, Direction::East));
            BOOST_TEST_REQUIRE(world.GetSpecObj<noFlag>(last)->GetRoute(Direction::East));
        }
        return pos;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(FartherThanAllowed, LongWorldFixture)
{
    // Die Werkstatt ist 112 Knoten vom Hauptquartier entfernt, weiter als 100: Niemand geht so weit
    init(makeDesc(0));
    stock(RAW, 3);
    const MapPoint pos = placeFar(SHOP, 110);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(4000, shop.HasWorker());
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(hq().GetNumRealWares(RAW) == 3u);
    BOOST_TEST(!shop.GetFetchingCraftsman());
    // Ein Lager dazwischen: Lagerträger bringen Raw dorthin, der Arbeiter holt es dort
    const MapPoint whPos = world.MakeMapPoint(hqPos + Position(80, 0));
    BuildingFactory::CreateBuilding(world, BuildingType::Storehouse, whPos, 0, Nation::Romans);
    BOOST_TEST_REQUIRE(get<nobStorehouse>(whPos).IsConnected());
    RTTR_EXEC_TILL(10000, shop.GetFetchingCraftsman());
    BOOST_TEST((shop.GetFetchingCraftsman()->GetPlanned().front()->GetLocation() == &get<nobStorehouse>(whPos)));
    RTTR_EXEC_TILL(20000, inInventory(PRODUCT) == 3u);
    checkInventory(RAW);
}

BOOST_FIXTURE_TEST_CASE(OnlyWhatIsMissingGoesToAnotherWarehouse, LongWorldFixture)
{
    // T121, F-294 (Nutzer 2027-01-01): Der Werkstatt fehlen 2 Stück, Raw oder Other. Beides gibt es nur im weit
    // entfernten Hauptquartier. Es machen sich 2 Stück auf den Weg in das Lager daneben, nicht 6 von jeder Ware
    constexpr unsigned STORAGE = 2;
    WorldDescription desc = makeDesc(0);
    desc.wares[0].kind = desc.wares[2].kind = {"Material"};
    desc.workshops.front().inputs = {InputDesc{{"Material"}}};
    desc.workshops.front().storage = STORAGE;
    init(desc);
    stock(RAW, 20);
    stock(OTHER, 20);
    const MapPoint pos = placeFar(SHOP, 110);
    const MapPoint whPos = world.MakeMapPoint(hqPos + Position(80, 0));
    BuildingFactory::CreateBuilding(world, BuildingType::Storehouse, whPos, 0, Nation::Romans);
    nobUsual& shop = get(pos);
    const auto& store = get<nobStorehouse>(whPos);
    RTTR_EXEC_TILL(4000, shop.HasWorker());
    unsigned most = 0;
    for(unsigned gf = 0; gf < 40000 && inInventory(PRODUCT) < 6u; ++gf)
    {
        em.ExecuteNextGF();
        const auto coming = static_cast<unsigned>(store.GetWaresOnTheWayFor(pos).size());
        most = std::max(most, coming);
        BOOST_TEST_REQUIRE(coming <= STORAGE);
    }
    BOOST_TEST(most > 0u);
    BOOST_TEST(inInventory(PRODUCT) == 6u);
    checkInventory(RAW);
    checkInventory(OTHER);
    saveAndLoad();
}

BOOST_FIXTURE_TEST_CASE(PortersGoFartherThanWorkers, LongWorldFixture)
{
    // „Lagerträger haben mind. 200 Knoten Reichweite“ (Nutzer 2026-12-30): Die Werkstatt ist 112 Knoten vom einzigen
    // Lager entfernt. Ihr Arbeiter geht höchstens 100, also bringt ihr ein Lagerträger das Raw
    WorldDescription desc = makeDesc(0);
    desc.transport.porterDistance = 200;
    init(desc);
    stock(RAW, 3);
    const MapPoint pos = placeFar(SHOP, 110);
    nobUsual& shop = get(pos);
    RTTR_EXEC_TILL(4000, shop.HasWorker());
    bool workerWent = false;
    for(unsigned gf = 0; gf < 40000 && inInventory(PRODUCT) < 3u; ++gf)
    {
        em.ExecuteNextGF();
        workerWent |= shop.GetFetchingCraftsman() != nullptr;
    }
    BOOST_TEST(inInventory(PRODUCT) == 3u);
    BOOST_TEST(!workerWent);
    checkInventory(RAW);
    // Er bringt auch ihr Product ins Lager
    RTTR_EXEC_TILL(20000, hq().GetNumRealWares(PRODUCT) == 3u);
}

namespace {
/// 2 Häfen des Spielers auf verschiedenen Seiten des Meers, das Hauptquartier an einem davon, und ein Schiff
struct SeaTransportFixture : public SeaWorldWithGCExecution<1>
{
    MapPoint hqPos;
    nobHarborBuilding* harbors[2] = {};
    SeaTransportFixture()
    {
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(makeDesc(0)));
        civ::startGame(world);
        GamePlayer& player = world.GetPlayer(0);
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            if(world.GetNode(pt).owner != 1u)
            {
                world.SetOwner(pt, 1);
                player.ChangeStatisticValue(StatisticType::Country, 1);
            }
        }
        world.RecalcBorderStones(Position(0, 0), Extent(world.GetSize()));
        world.InitAfterLoad();
        hqPos = player.GetHQPos();
        // Der nächste Hafenplatz und einer, der nur mit dem Schiff erreichbar ist
        const MapPoint hbPos = world.GetHarborPoint(HarborId(1));
        MapPoint otherPos = MapPoint::Invalid();
        for(unsigned i = 2; i <= world.GetNumHarborPoints(); ++i)
        {
            const MapPoint pt = world.GetHarborPoint(HarborId(i));
            if(!otherPos.isValid() || world.CalcDistance(pt, hqPos) > world.CalcDistance(otherPos, hqPos))
                otherPos = pt;
        }
        unsigned idx = 0;
        for(const MapPoint pt : {hbPos, otherPos})
        {
            harbors[idx++] = dynamic_cast<nobHarborBuilding*>(
              BuildingFactory::CreateBuilding(world, BuildingType::HarborBuilding, pt, 0, Nation::Romans));
            BOOST_TEST_REQUIRE(harbors[idx - 1u]);
        }
        this->BuildRoadForBlds(hbPos, hqPos);
        MapPoint shipPos(hbPos.x, hbPos.y - 3);
        if(!world.IsSeaPoint(shipPos))
            shipPos.y += 6;
        BOOST_TEST_REQUIRE(world.IsSeaPoint(shipPos));
        auto& ship = world.AddFigure(shipPos, std::make_unique<noShip>(shipPos, 0));
        player.RegisterShip(ship);
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(WaresCrossTheSea, SeaTransportFixture)
{
    // Eine Werkstatt am zweiten Hafen braucht Raw aus dem Hauptquartier: Träger bringen es zum ersten Hafen, das Schiff
    // zum zweiten, der Arbeiter holt es dort
    GamePlayer& player = world.GetPlayer(0);
    player.GetHQ()->AddToInventory(PeopleCounts::make(Job::Helper, 30), true);
    player.GetHQ()->AddToInventory(GoodCounts::make(RAW, 3), true);
    harbors[1]->AddToInventory(PeopleCounts::make(Job::Helper, 10), true);
    MapPoint pos = MapPoint::Invalid();
    for(const MapPoint pt : world.GetPointsInRadius(harbors[1]->GetPos(), 6))
    {
        if(world.GetBQ(pt, 0) == BuildingQuality::Castle && world.CalcDistance(pt, harbors[1]->GetPos()) >= 4)
        {
            pos = pt;
            break;
        }
    }
    BOOST_TEST_REQUIRE(pos.isValid());
    BuildingFactory::CreateBuilding(world, SHOP, pos, 0, Nation::Romans);
    this->BuildRoadForBlds(pos, harbors[1]->GetPos());
    RTTR_EXEC_TILL(30000, player.GetInventory()[PRODUCT] == 3u);
    BOOST_TEST(player.GetInventory()[RAW] == 0u);
}

BOOST_AUTO_TEST_SUITE_END()

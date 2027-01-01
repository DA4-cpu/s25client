// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RttrConfig.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "lua/GameDataLoader.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// Waren der Rekrutierung aus Lua (rttr:SetRecruitment, T37, F-16, F-17, F-130, Nutzer 2026-12-22)
BOOST_AUTO_TEST_SUITE(CivRecruitmentSuite)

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

const std::string waresLua = R"(
rttr:SetWare{ Sword = { name = "IronSword", kind = { "Sword", "Weapon" } } }
rttr:AddWare{ name = "BronzeSword", kind = { "Sword", "Weapon" }, look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "Spear", kind = "Weapon", look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "BronzeShield", kind = "Shield", look = "Shield", transport = "Shield" }
)";
constexpr GoodType BRONZE_SWORD = GoodType::Custom0;
const GoodType SPEAR = getCustomGood(1);
const GoodType BRONZE_SHIELD = getCustomGood(2);

struct RecruitmentFixture : public WorldWithGCExecution1P
{
    void init(const std::string& lua)
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + lua, desc));
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
    }
    nobBaseWarehouse& hq() { return *world.GetPlayer(0).GetHQ(); }
    void add(GoodType good, unsigned num) { hq().AddToInventory(GoodCounts::make(good, num), true); }
    unsigned stock(GoodType good) { return hq().GetNumRealWares(good); }
    /// Bisher rekrutierte Soldaten (ein Teil geht gleich in die Reserve des Hauptquartiers)
    unsigned soldiers() { return world.GetPlayer(0).GetEconomyStatistics().GetSoldiersCreated(60, em.GetCurrentGF()); }
};
} // namespace

BOOST_AUTO_TEST_CASE(EntriesFromLua)
{
    using Entries = std::vector<std::vector<GoodType>>;
    // Ohne Angabe wie im Original
    BOOST_TEST(
      (civ::Content().GetRecruitmentWares() == Entries{{GoodType::Sword}, {GoodType::ShieldRomans}, {GoodType::Beer}}));
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + "rttr:SetRecruitment{ \"Beer\", \"Weapon\", \"Shield\" }", desc));
        const civ::Content content(desc);
        BOOST_TEST((content.GetRecruitmentWares()
                    == Entries{{GoodType::Beer},
                               {GoodType::Sword, BRONZE_SWORD, SPEAR},
                               {GoodType::ShieldRomans, BRONZE_SHIELD}}));
    }
    // Leere Liste, unbekannter Tag, eine Ware in zwei Einträgen
    WorldDescription empty;
    BOOST_TEST(!loadLua(waresLua + "rttr:SetRecruitment{}", empty));
    for(const std::string list : {"\"Beer\", \"Laser\"", "\"Weapon\", \"Sword\""})
    {
        WorldDescription desc;
        BOOST_TEST_REQUIRE(loadLua(waresLua + "rttr:SetRecruitment{ " + list + " }", desc));
        BOOST_CHECK_THROW(civ::Content{desc}, GameDataError);
    }
    WorldDescription twice;
    BOOST_TEST(!loadLua(waresLua + "rttr:SetRecruitment{ \"Beer\" }\nrttr:SetRecruitment{ \"Beer\" }", twice));
}

BOOST_FIXTURE_TEST_CASE(AnyWareOfAnEntryRecruits, RecruitmentFixture)
{
    // 1 Eisenschwert, 3 Bronzeschwerter, 1 Speer: Jeder Soldat nimmt die Waffe, von der am meisten liegt. Das Bier
    // reicht für 3 Soldaten
    init("rttr:SetRecruitment{ \"Beer\", \"Weapon\", \"Shield\" }");
    const unsigned before = soldiers();
    add(GoodType::Sword, 1);
    add(BRONZE_SWORD, 3);
    add(SPEAR, 1);
    add(BRONZE_SHIELD, 5);
    add(GoodType::Beer, 3);
    hq().AddToInventory(PeopleCounts::make(Job::Helper, 20), true);
    RTTR_EXEC_TILL(6000, soldiers() == before + 3u);
    BOOST_TEST(stock(GoodType::Beer) == 0u);
    BOOST_TEST(stock(BRONZE_SHIELD) == 2u);
    BOOST_TEST(stock(GoodType::Sword) + stock(BRONZE_SWORD) + stock(SPEAR) == 2u);
    // Zuerst 2 Bronzeschwerter (3, dann 2 im Lager), danach liegt von allen 1 da: die erste Ware
    BOOST_TEST(stock(BRONZE_SWORD) == 1u);
    BOOST_TEST(stock(GoodType::Sword) == 0u);
    // Ohne Waffe rekrutiert niemand
    add(GoodType::Beer, 5);
    RTTR_EXEC_TILL(6000, soldiers() == before + 5u);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(soldiers() == before + 5u);
    BOOST_TEST(stock(GoodType::Beer) == 3u);
}

BOOST_FIXTURE_TEST_CASE(OnlyTheOriginalWaresWithoutLua, RecruitmentFixture)
{
    init("");
    const unsigned before = soldiers();
    add(BRONZE_SWORD, 3);
    add(BRONZE_SHIELD, 3);
    add(GoodType::Beer, 3);
    hq().AddToInventory(PeopleCounts::make(Job::Helper, 20), true);
    RTTR_SKIP_GFS(3000);
    BOOST_TEST(soldiers() == before);
    add(GoodType::Sword, 2);
    add(GoodType::ShieldRomans, 1);
    RTTR_EXEC_TILL(6000, soldiers() == before + 1u);
    BOOST_TEST(stock(BRONZE_SWORD) == 3u);
    BOOST_TEST(stock(GoodType::Sword) == 1u);
}

BOOST_FIXTURE_TEST_CASE(WeaponsAreAGroup, RecruitmentFixture)
{
    // Alle Waffen zusammen sind knapp oder Überschuss: Die Prognose kennt sie als Gruppe
    init("rttr:SetRecruitment{ \"Beer\", \"Weapon\", \"Shield\" }");
    const civ::DistributionData& data = world.GetDistributionData();
    const auto forecast = std::make_unique<civ::EconomyForecast>(data.graph);
    forecast->Compute(world.GetPlayer(0), em.GetCurrentGF(), takeEconomySnapshot(world.GetPlayer(0)),
                      civ::EconomyForecast::Extra{});
    BOOST_TEST(
      helpers::contains(forecast->GetEntrySets(), std::vector<GoodType>{GoodType::Sword, BRONZE_SWORD, SPEAR}));
    BOOST_TEST(
      helpers::contains(forecast->GetEntrySets(), std::vector<GoodType>{GoodType::ShieldRomans, BRONZE_SHIELD}));
}

BOOST_FIXTURE_TEST_CASE(WeaponsAreOnlyMadeForSoldiers, RecruitmentFixture)
{
    // F-293 (Nutzer 2027-01-01): Waffen haben keinen Vorrat. Es entstehen so viele, wie Soldaten fehlen, alle Arten
    // zusammengezählt. Ein Speer ist auch ein Werkzeug, das Schwert hier ist nur eine Waffe
    init(R"(
rttr:SetRecruitment{ "Beer", "Weapon", "Shield" }
rttr:AddToolMaterial{ name = "Flint" }
rttr:AddTool{ ware = "Spear", material = "Flint", durability = 50, speed = 50 }
)");
    civ::WareDistribution& distribution = world.GetPlayer(0).GetWareDistribution();
    for(const GoodType good : {GoodType::Sword, BRONZE_SWORD, SPEAR})
        hq().TakeWares(good, stock(good), WareUse::Lost);
    const auto check = [&](const bool isUnwanted) {
        civ::updateDistribution(world, 0);
        for(const GoodType good : {GoodType::Sword, BRONZE_SWORD, SPEAR})
            BOOST_TEST(distribution.IsUnwanted(good) == isUnwanted);
    };
    // Kein Platz frei: keine Waffe, auch wenn keine daliegt. Bis 2027-01-01 entstanden 16 auf Vorrat
    check(true);
    // 3 Soldaten fehlen: 3 Waffen
    distribution.ChangeSoldierOrders(3);
    check(false);
    add(SPEAR, 2);
    check(false);
    add(BRONZE_SWORD, 1);
    check(true);
}

BOOST_AUTO_TEST_CASE(ShippedRecruitment)
{
    WorldDescription desc;
    GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
    BOOST_TEST_REQUIRE(loader.Load());
    const civ::Content content(desc);
    const auto& entries = content.GetRecruitmentWares();
    BOOST_TEST_REQUIRE(entries.size() == 3u);
    BOOST_TEST((entries[0] == std::vector<GoodType>{GoodType::Beer}));
    for(const char* name :
        {"IronSword", "CopperSword", "BronzeSword", "ObsidianSword", "CopperSpear", "BronzeSpear", "ObsidianSpear"})
        BOOST_TEST(helpers::contains(entries[1], content.FindGood(name).value()));
    for(const char* name : {"IronShield", "CopperShield", "BronzeShield"})
        BOOST_TEST(helpers::contains(entries[2], content.FindGood(name).value()));
}

BOOST_AUTO_TEST_SUITE_END()

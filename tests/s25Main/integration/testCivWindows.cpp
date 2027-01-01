// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Fenster des Zivilisationsmodus (Nutzer 2026-12-25): Nachschlagefenster, Bestand, Gesamtverteilung, Baumenü,
// Warenleiste und die Fenster der Gebäude, geprüft mit den Daten des Spiels

#include "Cheats.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "Ware.h"
#include "WindowManager.h"
#include "buildings/PorterCrew.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Identifiers.h"
#include "civ/PlaceSurvey.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlBuildMenu.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlSearch.h"
#include "controls/ctrlWareBar.h"
#include "desktops/Desktop.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveWorker.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwAction.h"
#include "ingameWindows/iwBuildingList.h"
#include "ingameWindows/iwConstruction.h"
#include "ingameWindows/iwGuide.h"
#include "ingameWindows/iwHelp.h"
#include "ingameWindows/iwHouse.h"
#include "ingameWindows/iwInputDistribution.h"
#include "ingameWindows/iwMainMenu.h"
#include "ingameWindows/iwPopulation.h"
#include "ingameWindows/iwResearch.h"
#include "ingameWindows/iwStock.h"
#include "ingameWindows/iwWareBarFilter.h"
#include "ingameWindows/iwWareDistribution.h"
#include "ingameWindows/iwWarehouse.h"
#include "ingameWindows/iwWorkplace.h"
#include "lua/GameDataLoader.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/WorldDescription.h"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct EmptyDesktop : Desktop
{
    EmptyDesktop() : Desktop(nullptr) {}
};

/// Oberfläche mit leerem Hintergrund. Ein neuer Hintergrund, weil Tests davor die Schrift des alten ersetzt haben
/// können
struct WindowFixture
{
    uiHelper::Fixture ui;
    WindowFixture()
    {
        WINDOWMANAGER.Switch(std::make_unique<EmptyDesktop>());
        WINDOWMANAGER.Draw();
    }
};

/// Eine Partie im Zivilisationsmodus mit den Daten des Spiels
template<class T_World>
struct CivWindowFixtureBase : public T_World
{
    using T_World::ggs;
    using T_World::hqPos;
    using T_World::world;

    WindowFixture ui;
    GameWorldViewer viewer;
    GameWorldView view;
    std::shared_ptr<const civ::WareGuide> guide;

    CivWindowFixtureBase() : viewer(0, world), view(viewer, Position(0, 0), Extent(800, 600))
    {
        for(auto& entry : SETTINGS.windows.persistentSettings)
            entry.second = PersistentWindowSettings();
        WorldDescription desc;
        GameDataLoader loader(desc, RTTRCONFIG.ExpandPath(s25::folders::gamedata) / "civ");
        BOOST_TEST_REQUIRE(loader.Load());
        ggs.setSelection(AddonId::CIVILIZATION, 1);
        world.SetTechTree(std::make_unique<civ::TechTree>(desc));
        civ::startGame(world);
        civ::updateDistribution(world, 0);
        guide = getWareGuide(world);
        SETTINGS.wareBar = {};
        SETTINGS.groupWares = {};
    }
    ~CivWindowFixtureBase()
    {
        // Sonst gälten die Fenster in den Einstellungen als offen, und das nächste Spiel öffnete sie wieder
        WINDOWMANAGER.Draw();
        while(IngameWindow* wnd = WINDOWMANAGER.GetTopMostWindow())
        {
            wnd->Close();
            WINDOWMANAGER.Draw();
        }
        SETTINGS.wareBar = {};
        SETTINGS.groupWares = {};
        for(auto& entry : SETTINGS.windows.persistentSettings)
            entry.second = PersistentWindowSettings();
    }
    /// Alle Übersichten, die es breit und schmal gibt
    std::vector<iwFlat*> showOverviews()
    {
        return {&WINDOWMANAGER.Show(std::make_unique<iwStock>(viewer)),
                &WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)),
                &WINDOWMANAGER.Show(std::make_unique<iwInputDistribution>(viewer, *this)),
                &WINDOWMANAGER.Show(std::make_unique<iwBuildingList>(view)),
                &WINDOWMANAGER.Show(iwGuide::Create(viewer)),
                &WINDOWMANAGER.Show(std::make_unique<iwResearch>(viewer, *this)),
                &WINDOWMANAGER.Show(std::make_unique<iwPopulation>(view))};
    }
    GoodType good(const std::string& name) const
    {
        const auto result = civ::getActiveContent().FindGood(name);
        BOOST_TEST_REQUIRE(result.has_value(), name);
        return *result;
    }
    BuildingType building(const std::string& name) const
    {
        const auto result = civ::getActiveContent().FindBuilding(name, true);
        BOOST_TEST_REQUIRE(result.has_value(), name);
        return *result;
    }
    void add(const GoodType ware, const unsigned num)
    {
        world.GetPlayer(0).GetHQ()->AddToInventory(GoodCounts::make(ware, num), true);
        civ::updateDistribution(world, 0);
    }
    MapPoint shopPos() const { return world.MakeMapPoint(hqPos + Position(4, 2)); }
    /// Baustelle eines kleinen Gebäudes, das der Spieler ohne Forschung bauen kann und das Basic Building Material
    /// braucht
    const noBuildingSite& placeSite()
    {
        for(const BuildingType bld : guide->GetBuildings())
        {
            const bool needsMaterial = helpers::contains_if(
              guide->GetBuilding(bld).costs, [](const auto& cost) { return cost.title == "Basic Building Material"; });
            if(!needsMaterial || BUILDING_SIZE[bld] != BuildingQuality::Hut || BuildingProperties::IsMilitary(bld)
               || !world.GetPlayer(0).IsBuildingEnabled(bld))
                continue;
            world.SetBuildingSite(bld, shopPos(), 0);
            break;
        }
        const auto* site = world.template GetSpecObj<noBuildingSite>(shopPos());
        BOOST_TEST_REQUIRE(site);
        return *site;
    }
};

using CivWindowFixture = CivWindowFixtureBase<WorldWithGCExecution1P>;
/// Zwei Spieler: der zweite ein Computer, damit es ein Einzelspieler-Spiel bleibt
struct CivWindowFixture2P : CivWindowFixtureBase<WorldWithGCExecution2P>
{
    CivWindowFixture2P() { world.GetPlayer(1).ps = PlayerState::AI; }
};

/// Spieloberfläche, die nichts tut (für das Fenster einer Fahne)
struct IdleGameInterface : GameInterface
{
    void GI_PlayerDefeated(unsigned) override {}
    void GI_UpdateMinimap(MapPoint) override {}
    void GI_FlagDestroyed(MapPoint) override {}
    void GI_TreatyOfAllianceChanged(unsigned) override {}
    void GI_Winner(unsigned) override {}
    void GI_TeamWinner(unsigned) override {}
    void GI_StartRoadBuilding(MapPoint, bool) override {}
    void GI_CancelRoadBuilding() override {}
    void GI_BuildRoad() override {}
    Cheats& GI_GetCheats() override { throw std::logic_error("no cheats here"); }
};

/// Spieloberfläche mit Cheats: Damit lassen sich die Zahlen anderer Spieler ansehen
struct CheatGameInterface : IdleGameInterface
{
    Cheats cheats;
    CheatGameInterface(GameWorldBase& world, GameCommandFactory& gcFactory) : cheats(world, gcFactory) {}
    Cheats& GI_GetCheats() override { return cheats; }
};

/// Tippt in das Suchfeld des Fensters
void search(Window& wnd, const std::string& text)
{
    const auto fields = wnd.GetCtrls<ctrlSearch>();
    BOOST_TEST_REQUIRE(fields.size() == 1u);
    fields.front()->SetText(text);
    wnd.Msg_EditChange(fields.front()->GetID());
}

bool containsText(const std::vector<std::string>& lines, const std::string& text)
{
    return helpers::contains_if(lines, [&](const std::string& line) { return line.find(text) != std::string::npos; });
}
} // namespace

BOOST_AUTO_TEST_SUITE(CivWindowsSuite)

BOOST_FIXTURE_TEST_CASE(HelpWithoutTextIsNotNarrowerThanItsFrame, WindowFixture)
{
    // Der Absturz der Gebäudebeschreibung (Nutzer 2026-12-25): Ein leerer Text machte das Fenster schmaler als die
    // Ecken seiner Titelleiste. Beim Zeichnen war die Breite dazwischen negativ
    auto& wnd = WINDOWMANAGER.Show(std::make_unique<iwHelp>(""));
    BOOST_TEST(wnd.GetSize().x >= wnd.GetMinSize().x);
    BOOST_TEST(wnd.GetSize().y >= wnd.GetMinSize().y);
    WINDOWMANAGER.Draw();
    wnd.Resize(Extent(1, 1));
    BOOST_TEST(wnd.GetSize().x >= wnd.GetMinSize().x);
    WINDOWMANAGER.Draw();
    wnd.Close();
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(GuideKnowsWhoNeedsAndMakesAWare, CivWindowFixture)
{
    const BuildingType brickworks = building("Brickworks");
    const auto isBrickworks = [&](const civ::GuideUse& use) { return use.building == brickworks; };
    BOOST_TEST(helpers::contains_if(guide->GetConsumers(GoodType::Coal), isBrickworks));
    BOOST_TEST(!helpers::contains_if(guide->GetProducers(GoodType::Coal), isBrickworks));
    BOOST_TEST(helpers::contains_if(guide->GetProducers(good("LoamBrick")), isBrickworks));
    BOOST_TEST(guide->DescribeShort(brickworks).find("> Loam Brick") != std::string::npos);
    // Jedes Gebäude hat einen Namen und Baukosten. Was etwas herstellt, hat eine Arbeitsdauer
    BOOST_TEST(guide->GetBuildings().size() > 40u);
    for(const BuildingType bld : guide->GetBuildings())
    {
        BOOST_TEST_CONTEXT(BUILDING_NAMES[bld])
        {
            const civ::GuideBuilding& entry = guide->GetBuilding(bld);
            BOOST_TEST(!civ::getBuildingTitle(bld).empty());
            BOOST_TEST(!entry.costs.empty());
            const bool makesWares = helpers::contains_if(
              entry.recipes, [](const civ::GuideRecipe& recipe) { return !recipe.outputs.empty(); });
            BOOST_TEST((!makesWares || entry.stepGFs > 0));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GuideWindowShowsAPageForEverything, CivWindowFixture)
{
    auto& wnd = static_cast<iwGuide&>(WINDOWMANAGER.Show(std::make_unique<iwGuide>(viewer, building("Sawmill"))));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Construction costs"));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Boards"));
    for(const BuildingType bld : guide->GetBuildings())
    {
        BOOST_TEST_CONTEXT(BUILDING_NAMES[bld])
        {
            wnd.ShowEntry(bld);
            BOOST_TEST(containsText(wnd.GetPageTexts(), "Construction costs"));
            WINDOWMANAGER.Draw();
        }
    }
    for(const GoodType ware : guide->GetWares())
    {
        BOOST_TEST_CONTEXT(WARE_NAMES[ware])
        {
            wnd.ShowEntry(ware);
            BOOST_TEST(!wnd.GetPageTexts().empty());
            WINDOWMANAGER.Draw();
        }
    }
    // Werte eines Werkzeugs und aller, die in denselben Platz passen (T93, Nutzer 2026-12-26), auch beim Gebäude
    wnd.ShowEntry(good("IronSaw"));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Tools of this kind"));
    const std::vector<std::string> values{"Iron,", "+30% speed,", "+0.3 output,", "lasts 200 work steps"};
    for(const std::string& value : values)
        BOOST_TEST(containsText(wnd.GetPageTexts(), value), value << " fehlt");
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Bronze Saw"));
    wnd.ShowEntry(building("Sawmill"));
    for(const char* value : {"(+30% speed,", "+0.3 output,", "lasts 200 work steps)"})
        BOOST_TEST(containsText(wnd.GetPageTexts(), value));
    // Das Fragezeichen eines Gebäudes öffnet kein zweites Fenster, sondern seine Seite
    showBuildingHelp(viewer, building("Brickworks"));
    BOOST_TEST((WINDOWMANAGER.GetTopMostWindow() == &wnd));
    BOOST_TEST((wnd.GetEntry() == iwGuide::Entry(building("Brickworks"))));
    // Suche: auch nach dem, was ein Gebäude herstellt
    const unsigned numAll = wnd.GetNumListEntries();
    search(wnd, "loam brick");
    BOOST_TEST(wnd.GetNumListEntries() >= 1u);
    BOOST_TEST(wnd.GetNumListEntries() < numAll);
    search(wnd, "there is no such building");
    BOOST_TEST(wnd.GetNumListEntries() == 0u);
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(StockWindowSearchesAndFilters, CivWindowFixture)
{
    const GoodType brick = good("LoamBrick");
    auto& wnd = static_cast<iwStock&>(WINDOWMANAGER.Show(std::make_unique<iwStock>(viewer)));
    WINDOWMANAGER.Draw();
    // Leere Waren sind ausgeblendet
    BOOST_TEST(!helpers::contains(wnd.GetShownWares(), brick));
    add(brick, 3);
    add(GoodType::Boards, 5);
    search(wnd, "loam brick");
    BOOST_TEST_REQUIRE(wnd.GetShownWares().size() == 1u);
    BOOST_TEST((wnd.GetShownWares().front() == brick));
    WINDOWMANAGER.Draw();
    search(wnd, "");
    BOOST_TEST(wnd.GetShownWares().size() == 2u);
}

BOOST_FIXTURE_TEST_CASE(DistributionWindowSearchesAndFilters, CivWindowFixture)
{
    using Filter = iwWareDistribution::Filter;
    const GoodType brick = good("LoamBrick");
    add(GoodType::Boards, 5);
    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    // Zuerst nur, was der Spieler hat oder herstellen kann
    BOOST_TEST(!helpers::contains(wnd.GetShownWares(), brick));
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), GoodType::Boards));
    wnd.SetFilter(Filter::All);
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), brick));
    wnd.SetFilter(Filter::NotMade);
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), brick));
    BOOST_TEST(wnd.GetRowTexts(brick).state == "no building");
    WINDOWMANAGER.Draw();
    // Eine Bestellung steht unter „Set by me“
    wnd.SetFilter(Filter::SetByPlayer);
    BOOST_TEST(wnd.GetShownWares().empty());
    wnd.ChangeOrders(brick, 2);
    BOOST_TEST(world.GetPlayer(0).GetWareDistribution().GetOrders(brick) == 2u);
    wnd.SetFilter(Filter::SetByPlayer);
    BOOST_TEST_REQUIRE(wnd.GetShownWares().size() == 1u);
    BOOST_TEST(wnd.GetRowTexts(brick).orders == "2");
    // Der Bedarf von Hand, A/M schaltet zurück
    wnd.SetNeedByPlayer(brick, 4000);
    BOOST_TEST(wnd.GetRowTexts(brick).mode == "M");
    BOOST_TEST(wnd.GetRowTexts(brick).need == "x4.0");
    wnd.ToggleNeedMode(brick);
    BOOST_TEST(wnd.GetRowTexts(brick).mode == "A");
    // Nach Bestand sortiert steht das Größte oben
    add(brick, 200);
    wnd.SetFilter(Filter::All);
    wnd.SortBy(iwWareDistribution::Column::Stock);
    BOOST_TEST((wnd.GetShownWares().front() == brick));
    search(wnd, "brick");
    for(const GoodType ware : wnd.GetShownWares())
        BOOST_TEST(guide->Matches(ware, "brick"));
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(InputDistributionWindowFindsConsumers, CivWindowFixture)
{
    auto& wnd =
      static_cast<iwInputDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwInputDistribution>(viewer, *this)));
    wnd.SetFilter(iwInputDistribution::Filter::All);
    // Die Suche trifft auch die Abnehmer
    search(wnd, "brickworks");
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), GoodType::Coal));
    BOOST_TEST(!helpers::contains(wnd.GetShownWares(), GoodType::Boards));
    wnd.SelectWare(GoodType::Coal);
    BOOST_TEST(helpers::contains(wnd.GetConsumers(), building("Brickworks")));
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(WareBarFollowsItsFilter, CivWindowFixture)
{
    const auto selectFilter = [](const std::string& key) {
        const auto& filters = ctrlWareBar::GetFilters();
        for(unsigned i = 0; i < filters.size(); ++i)
        {
            if(filters[i].key == key)
                ctrlWareBar::SetFilter(i);
        }
        BOOST_TEST(SETTINGS.wareBar.filter == key);
    };
    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1024, viewer);
    const GoodType rope = good("Rope");

    // Angeheftete Waren in der Reihenfolge des Spielers
    selectFilter("pinned");
    bar.Update();
    BOOST_TEST(bar.GetCells().empty());
    ctrlWareBar::TogglePinned(rope);
    ctrlWareBar::TogglePinned(GoodType::Coal);
    add(rope, 7);
    bar.Update();
    BOOST_TEST_REQUIRE(bar.GetCells().size() == 2u);
    BOOST_TEST((bar.GetCells()[0].wares.front() == rope));
    BOOST_TEST(bar.GetCells()[0].stock == 7u);
    ctrlWareBar::TogglePinned(rope);
    BOOST_TEST(!ctrlWareBar::IsPinned(rope));
    bar.Update();
    BOOST_TEST(bar.GetCells().size() == 1u);

    // Größter Bestand zuerst
    selectFilter("stock");
    add(rope, 500);
    bar.Update();
    BOOST_TEST_REQUIRE(!bar.GetCells().empty());
    BOOST_TEST((bar.GetCells().front().wares.front() == rope));

    // Eine Baustelle braucht Baumaterial, das fehlt: Es steht unter „Most needed“
    selectFilter("needed");
    placeSite();
    civ::updateDistribution(world, 0);
    bar.Update();
    const bool showsMaterial = helpers::contains_if(bar.GetCells(), [](const ctrlWareBar::Cell& cell) {
        return cell.title == "Basic Building Material" && cell.missing > 0;
    });
    BOOST_TEST(showsMaterial);
    bar.Draw();

    // „All wares“: jede Ware des Spiels, zuerst, was da ist oder fehlt
    selectFilter("all");
    bar.Update();
    BOOST_TEST(bar.GetCells().size() == guide->GetWares().size());
    BOOST_TEST(bar.GetCells().front().stock + bar.GetCells().front().missing > 0u);
    // Alle Filter lassen sich zeichnen
    for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
    {
        ctrlWareBar::SetFilter(i);
        bar.Draw();
    }
    // Ein Klick auf den Knopf öffnet die Auswahl, noch einer schließt sie, der andere Knopf wechselt
    using Kind = iwWareBarFilter::Kind;
    iwWareBarFilter::Toggle(Kind::Filter, DrawPoint(0, 40));
    WINDOWMANAGER.Draw();
    BOOST_TEST(WINDOWMANAGER.FindNonModalWindow(CGI_WAREBAR_FILTER));
    iwWareBarFilter::Toggle(Kind::Sorting, DrawPoint(0, 40));
    WINDOWMANAGER.Draw();
    BOOST_TEST(WINDOWMANAGER.FindNonModalWindow(CGI_WAREBAR_FILTER));
    iwWareBarFilter::Toggle(Kind::Sorting, DrawPoint(0, 40));
    WINDOWMANAGER.Draw();
    BOOST_TEST(!WINDOWMANAGER.FindNonModalWindow(CGI_WAREBAR_FILTER));
}

BOOST_FIXTURE_TEST_CASE(WareBarSortsLikeTheWareDistribution, CivWindowFixture)
{
    using Sorting = ctrlWareBar::Sorting;
    const GoodType rope = good("Rope");
    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1900, viewer);
    ctrlWareBar::TogglePinned(rope);
    ctrlWareBar::TogglePinned(GoodType::Coal);
    ctrlWareBar::TogglePinned(GoodType::Boards);
    add(rope, 7);
    add(GoodType::Coal, 20);
    add(GoodType::Boards, 3);
    for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
    {
        if(ctrlWareBar::GetFilters()[i].key == "pinned")
            ctrlWareBar::SetFilter(i);
    }
    const auto getShown = [&bar] {
        bar.Update();
        std::vector<GoodType> result;
        for(const ctrlWareBar::Cell& cell : bar.GetCells())
            result.push_back(cell.wares.front());
        return result;
    };
    using Wares = std::vector<GoodType>;
    BOOST_TEST((ctrlWareBar::GetSorting() == Sorting::Auto));
    BOOST_TEST((getShown() == Wares{rope, GoodType::Coal, GoodType::Boards}));
    ctrlWareBar::SortBy(Sorting::Name);
    BOOST_TEST((getShown() == Wares{GoodType::Boards, GoodType::Coal, rope}));
    // Zahlen fangen mit der höchsten an, noch einmal dreht um
    ctrlWareBar::SortBy(Sorting::Stock);
    BOOST_TEST((getShown() == Wares{GoodType::Coal, rope, GoodType::Boards}));
    ctrlWareBar::SortBy(Sorting::Stock);
    BOOST_TEST((getShown() == Wares{GoodType::Boards, rope, GoodType::Coal}));
    // Mehr Waren: kleinere Zellen, damit mehr auf einmal zu sehen sind
    const unsigned numLarge = bar.GetNumVisibleCells();
    for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
    {
        if(ctrlWareBar::GetFilters()[i].key == "all")
            ctrlWareBar::SetFilter(i);
    }
    for(const Sorting sorting : {Sorting::Auto, Sorting::Free, Sorting::Worth, Sorting::Need, Sorting::Shortage})
    {
        ctrlWareBar::SortBy(sorting);
        bar.Draw();
        BOOST_TEST(bar.GetCells().size() == guide->GetWares().size());
    }
    BOOST_TEST(bar.GetNumVisibleCells() > 4u * numLarge);
}

BOOST_FIXTURE_TEST_CASE(NarrowWindowsLeaveRoomForTheMap, CivWindowFixture)
{
    // Nutzer 2026-12-25: schmale Versionen, so hoch wie das Fenster, die Warenleiste bleibt frei
    const Extent screen = VIDEODRIVER.GetRenderSize();
    constexpr auto barHeight = static_cast<int>(ctrlWareBar::HEIGHT);
    const std::vector<iwFlat*> windows = showOverviews();
    WINDOWMANAGER.Draw();
    int right = 0;
    for(iwFlat* wnd : windows)
    {
        BOOST_TEST_CONTEXT(wnd->GetTitle())
        {
            BOOST_TEST(wnd->IsNarrow());
            BOOST_TEST(wnd->GetPos().y == barHeight);
            BOOST_TEST(wnd->GetSize().y == screen.y - ctrlWareBar::HEIGHT);
            BOOST_TEST(wnd->GetSize().x < 320u);
            // Sie stehen nebeneinander, solange der Bildschirm reicht
            if(right + static_cast<int>(wnd->GetSize().x) <= static_cast<int>(screen.x))
            {
                BOOST_TEST(wnd->GetPos().x == right);
                right += static_cast<int>(wnd->GetSize().x);
            }
            // Nicht über die Leiste zu schieben
            wnd->SetPos(DrawPoint(wnd->GetPos().x, 0));
            BOOST_TEST(wnd->GetPos().y == barHeight);
        }
    }
    // Ohne Warenleiste nutzen sie den ganzen Bildschirm
    SETTINGS.wareBar.show = false;
    WINDOWMANAGER.Draw();
    for(const iwFlat* wnd : windows)
    {
        BOOST_TEST(wnd->GetPos().y == 0);
        BOOST_TEST(wnd->GetSize().y == screen.y);
    }
    SETTINGS.wareBar.show = true;
    // Breit: höchstens bis zur Leiste, und die Einstellungen merken es sich
    for(iwFlat* wnd : windows)
    {
        BOOST_TEST_CONTEXT(wnd->GetTitle())
        {
            const unsigned narrowWidth = wnd->GetSize().x;
            wnd->SetNarrow(false);
            BOOST_TEST(!wnd->IsNarrow());
            BOOST_TEST(!SETTINGS.windows.persistentSettings[wnd->GetGUIID()].isNarrow);
            BOOST_TEST(wnd->GetSize().x > narrowWidth);
            BOOST_TEST(wnd->GetSize().y <= screen.y - ctrlWareBar::HEIGHT);
            WINDOWMANAGER.Draw();
            wnd->SetNarrow(true);
            BOOST_TEST(wnd->GetSize().x == narrowWidth);
            BOOST_TEST(SETTINGS.windows.persistentSettings[wnd->GetGUIID()].isNarrow);
            WINDOWMANAGER.Draw();
        }
    }
}

BOOST_FIXTURE_TEST_CASE(NarrowInputDistributionShowsWhoGetsAWare, CivWindowFixture)
{
    auto& wnd =
      static_cast<iwInputDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwInputDistribution>(viewer, *this)));
    BOOST_TEST(wnd.IsNarrow());
    wnd.SetFilter(iwInputDistribution::Filter::All);
    search(wnd, "brickworks");
    // Die Suche nach dem Abnehmer zeigt ihn unter jeder seiner Waren, auch wenn er noch nichts bekommt
    const std::vector<std::string> rows = wnd.GetNarrowTexts();
    BOOST_TEST(containsText(rows, "Coal"));
    BOOST_TEST(containsText(rows, "Brickworks"));
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(WareDistributionShowsDetailsOfTheChosenWare, CivWindowFixture)
{
    add(GoodType::Boards, 5);
    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    const auto countButtons = [&wnd] {
        return helpers::count_if(wnd.GetCtrls<ctrlFlatButton>(),
                                 [](const auto* button) { return button->IsVisible(); });
    };
    const auto numButtons = countButtons();
    wnd.SelectWare(GoodType::Boards);
    WINDOWMANAGER.Draw();
    // Nachschlagen, Bedarf, weniger und mehr bestellen, Produktion
    BOOST_TEST(countButtons() == numButtons + 5);
    wnd.SetNarrow(false);
    WINDOWMANAGER.Draw();
    wnd.SetNarrow(true);
    wnd.SelectWare(GoodType::Nothing);
    WINDOWMANAGER.Draw();
    BOOST_TEST(countButtons() == numButtons);
}

BOOST_FIXTURE_TEST_CASE(ResearchWindowShowsTheWholeTree, CivWindowFixture)
{
    const civ::TechTree& techTree = world.GetTechTree();
    auto& wnd = static_cast<iwResearch&>(WINDOWMANAGER.Show(std::make_unique<iwResearch>(viewer, *this)));
    unsigned numTechs = 0;
    for(civ::TechIdx tech = 0; tech < techTree.size(); ++tech)
        numTechs += civ::getTechState(world, 0, tech) != civ::TechState::Unavailable;
    BOOST_TEST_REQUIRE(numTechs > 20u);
    for(const bool isNarrow : {true, false})
    {
        wnd.SetNarrow(isNarrow);
        WINDOWMANAGER.Draw();
        BOOST_TEST(wnd.GetShownTechs().size() == numTechs);
        for(const civ::TechIdx tech : wnd.GetShownTechs())
        {
            BOOST_TEST_CONTEXT(techTree.get(tech).name)
            {
                wnd.SelectTech(tech);
                WINDOWMANAGER.Draw();
                const std::vector<std::string> details = wnd.GetDetails(tech);
                BOOST_TEST_REQUIRE(!details.empty());
                BOOST_TEST(details.front().find(techTree.get(tech).title) == 0u);
                // Nur Englisch im Spiel
                for(const std::string& line : details)
                    BOOST_TEST(line.find_first_of("\xC3") == std::string::npos, line);
                if(techTree.get(tech).HasKnowledgeCost())
                    BOOST_TEST(containsText(details, "Knowledge points"));
                if(!techTree.get(tech).requirements.empty())
                    BOOST_TEST(containsText(details, "Requires"));
            }
        }
        // Die Suche findet auch, was eine Technologie freischaltet
        search(wnd, "bakery");
        BOOST_TEST((wnd.GetShownTechs() == std::vector<civ::TechIdx>{*techTree.find("milling")}));
        WINDOWMANAGER.Draw();
        search(wnd, "");
    }
    // Forschen: nur, was möglich ist
    const civ::PlayerResearch& research = world.GetPlayer(0).GetResearch();
    wnd.Research(*techTree.find("milling"));
    BOOST_TEST(!research.GetCurrent());
    wnd.Research(*techTree.find("agriculture"));
    BOOST_TEST_REQUIRE(research.GetCurrent().has_value());
    BOOST_TEST(*research.GetCurrent() == *techTree.find("agriculture"));
    BOOST_TEST(wnd.GetCurrentText() == techTree.get(*techTree.find("agriculture")).title);
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(PlaceSurveyCountsWhatIsInReach, CivWindowFixture)
{
    // T91 „Umkreis vor dem Bauen“ (Nutzer 2026-12-26)
    const MapPoint pos = shopPos();
    const auto describe = [&](const BuildingType bld) {
        const auto report = civ::PlaceSurvey(world, 0, pos).Describe(bld);
        BOOST_TEST_REQUIRE(report.has_value());
        return *report;
    };
    // Eine Werkstatt braucht nichts aus dem Umkreis
    BOOST_TEST(!civ::PlaceSurvey(world, 0, pos).Describe(building("Brickworks")).has_value());

    // Leere Wiese: kein Baum, kein Stein, kein Tier, aber Platz für Meiler und Setzlinge
    BOOST_TEST(describe(BuildingType::Woodcutter).text == "0 trees");
    BOOST_TEST(!describe(BuildingType::Woodcutter).canWork);
    BOOST_TEST(!describe(BuildingType::Quarry).canWork);
    BOOST_TEST(!describe(BuildingType::Hunter).canWork);
    BOOST_TEST(describe(BuildingType::Forester).canWork);
    const civ::PlaceReport piles = describe(BuildingType::Charburner);
    BOOST_TEST(piles.canWork);
    BOOST_TEST(piles.text != "0 piles");
    // Felder ja, aber noch kein Saatgut: Der Platz taugt (gelb, nicht rot). Mit Saatgut fehlt nichts mehr
    const civ::PlaceReport fields = describe(building("GrainFarm"));
    BOOST_TEST(fields.canWork);
    BOOST_TEST(fields.needsSeeds);
    BOOST_TEST(fields.text != "0 fields");
    add(good("WheatSeed"), 1);
    BOOST_TEST(!describe(building("GrainFarm")).needsSeeds);

    const std::vector<MapPoint> around = world.GetPointsInRadius(pos, 3);
    unsigned numTrees = 0;
    for(const MapPoint pt : around)
    {
        // Nicht auf dem Haus, der Fahne und direkt daneben
        if(world.CalcDistance(pt, pos) <= 1u
           || world.CalcDistance(pt, world.GetNeighbour(pos, Direction::SouthEast)) <= 1u
           || world.GetNO(pt)->GetType() != NodalObjectType::Nothing)
            continue;
        world.SetNO(pt, new noTree(pt, 0, 3));
        ++numTrees;
    }
    BOOST_TEST_REQUIRE(numTrees > 10u);
    const civ::PlaceReport trees = describe(BuildingType::Woodcutter);
    BOOST_TEST(trees.canWork);
    BOOST_TEST(std::stoul(trees.text) >= numTrees);
    BOOST_TEST_REQUIRE(!trees.details.empty());
    // Zwischen den Bäumen ist kein Platz mehr für einen Meiler: rot, bevor der Spieler dort baut
    const civ::PlaceReport noPiles = describe(BuildingType::Charburner);
    BOOST_TEST(noPiles.text == "0 piles");
    BOOST_TEST(!noPiles.canWork);

    // Erze unter der Erde, auch ohne Geologen
    const BuildingType mine = building("Mine");
    BOOST_TEST(describe(mine).text == "0 ore");
    world.GetNodeWriteable(pos).resources = Resource(ResourceType::Coal, 7);
    world.GetNodeWriteable(world.GetNeighbour(pos, Direction::West)).resources = Resource(ResourceType::Iron, 2);
    const civ::PlaceReport ores = describe(mine);
    BOOST_TEST(ores.text == "9 ore");
    BOOST_TEST((ores.details == std::vector<std::string>{"Coal 7", "Iron ore 2"}));

    // Dieselben Angaben stehen im Baumenü
    const ctrlBuildMenu menu(nullptr, 0, DrawPoint(0, 0), viewer,
                             {BuildingType::Charburner, mine, building("Brickworks")}, pos, [](BuildingType) {});
    BOOST_TEST_REQUIRE(menu.GetPlaceReport(BuildingType::Charburner).has_value());
    BOOST_TEST(menu.GetPlaceReport(BuildingType::Charburner)->text == "0 piles");
    BOOST_TEST(menu.GetPlaceReport(mine)->text == "9 ore");
    BOOST_TEST(!menu.GetPlaceReport(building("Brickworks")).has_value());
}

BOOST_FIXTURE_TEST_CASE(WaresGroupedByTag, CivWindowFixture)
{
    // T92 (Nutzer 2026-12-26): eine Zeile „Fibers“ statt Reed, Thatch, Hemp ...
    const GoodType reed = good("Reed"), thatch = good("Thatch");
    add(reed, 3);
    add(thatch, 4);
    const auto& groups = guide->GetGroups();
    const auto itFibers = helpers::find_if(groups, [](const civ::WareGroup& group) { return group.title == "Fibers"; });
    BOOST_TEST_REQUIRE((itFibers != groups.end()));
    const auto fibers = static_cast<unsigned>(itFibers - groups.begin());
    const civ::WareNumbers values = guide->CalcGroupValues(world.GetPlayer(0), fibers);
    BOOST_TEST(values.stock == 7u);
    BOOST_TEST((values.mostStocked == thatch));
    // Nur Gruppen, die jemand so verlangt, und jede mit mindestens zwei Waren
    for(const civ::WareGroup& group : groups)
        BOOST_TEST(group.wares.size() >= 2u, group.title);
    BOOST_TEST(guide->IsInGroup(reed));

    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    wnd.SetFilter(iwWareDistribution::Filter::All);
    BOOST_TEST(wnd.GetShownGroups().empty());
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), reed));
    SETTINGS.groupWares.wareDistribution = true;
    for(const auto column : {iwWareDistribution::Column::Stock, iwWareDistribution::Column::Name})
    {
        wnd.SortBy(column);
        BOOST_TEST(helpers::contains(wnd.GetShownGroups(), "Fibers"));
        BOOST_TEST(!helpers::contains(wnd.GetShownWares(), reed));
        WINDOWMANAGER.Draw();
        wnd.ToggleGroup("Fibers");
        BOOST_TEST(helpers::contains(wnd.GetShownWares(), reed));
        BOOST_TEST(helpers::contains(wnd.GetShownWares(), thatch));
        WINDOWMANAGER.Draw();
        wnd.ToggleGroup("Fibers");
    }
    // Waren ohne Gruppe bleiben einzeln
    const auto itSingle = helpers::find_if(guide->GetWares(), [&](const GoodType ware) {
        return !guide->IsInGroup(ware) && guide->GetProducers(ware).size() == 1u;
    });
    BOOST_TEST_REQUIRE((itSingle != guide->GetWares().end()));
    BOOST_TEST(helpers::contains(wnd.GetShownWares(), *itSingle));
    // Wissensmedien stehen wie jede Ware in der Liste (T90)
    for(const GoodType medium : civ::getActiveContent().GetKnowledgeMedia())
    {
        if(!guide->GetProducers(medium).empty())
            BOOST_TEST(helpers::contains(wnd.GetShownWares(), medium), civ::getWareTitle(medium));
    }

    auto& stock = static_cast<iwStock&>(WINDOWMANAGER.Show(std::make_unique<iwStock>(viewer)));
    BOOST_TEST(helpers::contains(stock.GetShownWares(), reed));
    SETTINGS.groupWares.inventory = true;
    search(stock, "");
    WINDOWMANAGER.Draw();
    BOOST_TEST(helpers::contains(stock.GetShownGroups(), "Fibers"));
    BOOST_TEST(!helpers::contains(stock.GetShownWares(), reed));

    auto& inputs =
      static_cast<iwInputDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwInputDistribution>(viewer, *this)));
    SETTINGS.groupWares.inputDistribution = true;
    inputs.SetFilter(iwInputDistribution::Filter::All);
    BOOST_TEST(helpers::contains(inputs.GetShownGroups(), "Fibers"));
    BOOST_TEST(!helpers::contains(inputs.GetShownWares(), reed));
    WINDOWMANAGER.Draw();

    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1024, viewer);
    for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
    {
        if(ctrlWareBar::GetFilters()[i].key == "stock")
            ctrlWareBar::SetFilter(i);
    }
    const auto hasCell = [&](const std::string& title, const unsigned stockOfCell) {
        bar.Update();
        return helpers::contains_if(bar.GetCells(), [&](const ctrlWareBar::Cell& cell) {
            return cell.title == title && cell.stock == stockOfCell;
        });
    };
    BOOST_TEST(hasCell("Reed", 3));
    BOOST_TEST(!hasCell("Fibers", 7));
    SETTINGS.groupWares.wareBar = true;
    BOOST_TEST(!hasCell("Reed", 3));
    BOOST_TEST(hasCell("Fibers", 7));
    bar.Draw();
}

BOOST_FIXTURE_TEST_CASE(AGroupMissesOnlyWhatIsAskedFor, CivWindowFixture)
{
    // „Dass mir aktuell 70 Fibers fehlen, kann nicht sein“ (Nutzer 2026-12-27): Eine Baustelle fragt ein paar Stück
    // Baumaterial an, und nichts davon ist da. Jede Ware der Gruppe würde helfen, deshalb steht bei jeder dieselbe
    // Zahl. Für die Gruppe zählt sie einmal und nicht einmal je Ware
    const std::string title = "Basic Building Material";
    const auto& groups = guide->GetGroups();
    const auto itGroup = helpers::find_if(groups, [&](const civ::WareGroup& group) { return group.title == title; });
    BOOST_TEST_REQUIRE((itGroup != groups.end()));
    BOOST_TEST_REQUIRE(itGroup->wares.size() > 5u);
    const auto idx = static_cast<unsigned>(itGroup - groups.begin());
    placeSite();
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    const civ::WareNumbers group = guide->CalcGroupValues(world.GetPlayer(0), idx);
    BOOST_TEST(group.stock == 0u);
    BOOST_TEST_REQUIRE(group.free < 0);
    // Mehr als die Baustelle braucht, fehlt nicht
    const auto& costs = guide->GetBuilding(world.GetSpecObj<noBuildingSite>(shopPos())->GetBuildingType()).costs;
    const auto itCost = helpers::find_if(costs, [&](const auto& cost) { return cost.title == title; });
    BOOST_TEST_REQUIRE((itCost != costs.end()));
    BOOST_TEST(-group.free <= static_cast<int64_t>(itCost->amount));
    int64_t lowest = 0;
    unsigned neediest = 0;
    for(const GoodType good : itGroup->wares)
    {
        const civ::WareNumbers numbers = guide->CalcValues(world.GetPlayer(0), good);
        lowest = std::min<int64_t>(lowest, numbers.free);
        neediest = std::max(neediest, numbers.scarcity);
    }
    BOOST_TEST(group.free == lowest);
    // Mit und ohne „Tags“ derselbe Bedarf: Die Gruppe steht nie weiter oben als ihre gesuchteste Ware
    BOOST_TEST(group.scarcity <= neediest);
    BOOST_TEST(guide->FindContradictions(world.GetPlayer(0)).empty());

    // Die Warenleiste zeigt mit jedem Filter dieselbe Zahl
    SETTINGS.groupWares.wareBar = true;
    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1024, viewer);
    const auto missing = static_cast<unsigned>(-civ::toWholePieces(group.free));
    for(const std::string key : {"needed", "all"})
    {
        BOOST_TEST_CONTEXT(key)
        {
            for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
            {
                if(ctrlWareBar::GetFilters()[i].key == key)
                    ctrlWareBar::SetFilter(i);
            }
            bar.Update();
            const auto cell =
              helpers::find_if(bar.GetCells(), [&](const ctrlWareBar::Cell& cur) { return cur.title == title; });
            BOOST_TEST_REQUIRE((cell != bar.GetCells().end()));
            BOOST_TEST(cell->missing == missing);
            BOOST_TEST(cell->scarcity == group.scarcity);
            BOOST_TEST(cell->tooltip.find("Missing right now: " + std::to_string(missing)) != std::string::npos);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(ShortageIsWorthTimesMissingPieces, CivWindowFixture)
{
    // „Gibts ne Übersicht im UI wo ich den Preis mit der fehlenden Menge multipliziert sehe“ (Nutzer 2026-12-31)
    const std::string title = "Basic Building Material";
    const auto& groups = guide->GetGroups();
    const auto itGroup = helpers::find_if(groups, [&](const civ::WareGroup& group) { return group.title == title; });
    BOOST_TEST_REQUIRE((itGroup != groups.end()));
    const auto idx = static_cast<unsigned>(itGroup - groups.begin());
    // Jemand plant 50 Stück, und niemand stellt welche her
    std::vector<civ::PlannedDemand> planned(1);
    planned[0].wares = itGroup->wares;
    planned[0].amount = 50;
    this->SetPlannedDemand(planned);
    for(unsigned i = 0; i < civ::SCARCITY_SAMPLES; ++i)
        civ::updateDistribution(world, 0);
    const GamePlayer& player = world.GetPlayer(0);
    const civ::WareNumbers group = guide->CalcGroupValues(player, idx);
    BOOST_TEST(group.missing == 50 * civ::AMOUNT_UNIT);
    BOOST_TEST(group.GetShortage() == group.worth * group.missing / civ::AMOUNT_UNIT);
    const auto getShortage = [&](const GoodType ware) { return guide->CalcValues(player, ware).GetShortage(); };
    BOOST_TEST(civ::WareGuide::DescribeNumbers(group).find("Missing in the next 10 min:") != std::string::npos);

    // Das Fenster sortiert danach, die teuerste Lücke zuerst
    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    wnd.SetFilter(iwWareDistribution::Filter::All);
    wnd.SortBy(iwWareDistribution::Column::Shortage);
    const std::vector<GoodType> shown = wnd.GetShownWares();
    BOOST_TEST_REQUIRE(shown.size() > 2u);
    BOOST_TEST(getShortage(shown.front()) > 0);
    for(unsigned i = 1; i < shown.size(); ++i)
        BOOST_TEST(getShortage(shown[i - 1]) >= getShortage(shown[i]));
    BOOST_TEST(wnd.GetRowTexts(shown.front()).shortage == civ::formatShortage(getShortage(shown.front())));
    BOOST_TEST(getShortage(shown.back()) == 0);
    BOOST_TEST(wnd.GetRowTexts(shown.back()).shortage == "-");
    // In der schmalen Fassung kommt die Spalte dazu, wenn der Spieler das Fenster breiter zieht
    for(const bool isNarrow : {true, false})
    {
        wnd.SetNarrow(isNarrow);
        for(const unsigned width : {0u, 60u, 200u})
        {
            wnd.Resize(wnd.GetSize() + Extent(width, 0));
            WINDOWMANAGER.Draw();
        }
    }

    // Die Warenleiste ebenso, mit einer Zelle für die ganze Gruppe
    SETTINGS.groupWares.wareBar = true;
    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1024, viewer);
    for(unsigned i = 0; i < ctrlWareBar::GetFilters().size(); ++i)
    {
        if(ctrlWareBar::GetFilters()[i].key == "all")
            ctrlWareBar::SetFilter(i);
    }
    ctrlWareBar::SortBy(ctrlWareBar::Sorting::Shortage);
    bar.Update();
    bar.Draw();
    const auto& cells = bar.GetCells();
    for(unsigned i = 1; i < cells.size(); ++i)
        BOOST_TEST(cells[i - 1].shortage >= cells[i].shortage);
    const auto cell = helpers::find_if(cells, [&](const ctrlWareBar::Cell& cur) { return cur.title == title; });
    BOOST_TEST_REQUIRE((cell != cells.end()));
    BOOST_TEST(cell->shortage == group.GetShortage());
}

BOOST_FIXTURE_TEST_CASE(GuideShowsAllWaresOfATag, CivWindowFixture)
{
    // „Taggruppen in Wares and Buildings, worin alle Waren des jeweiligen Tags stehen“ (Nutzer 2026-12-27)
    auto& wnd = static_cast<iwGuide&>(WINDOWMANAGER.Show(std::make_unique<iwGuide>(viewer, building("Sawmill"))));
    for(const bool isNarrow : {true, false})
    {
        wnd.SetNarrow(isNarrow);
        for(unsigned i = 0; i < guide->GetGroups().size(); ++i)
        {
            const civ::WareGroup& group = guide->GetGroups()[i];
            BOOST_TEST_CONTEXT(group.title)
            {
                wnd.ShowEntry(iwGuide::GroupEntry{i});
                BOOST_TEST(wnd.GetNumListEntries() == guide->GetGroups().size());
                const std::vector<std::string> texts = wnd.GetPageTexts();
                for(const GoodType ware : group.wares)
                    BOOST_TEST(containsText(texts, civ::getWareTitle(ware)), civ::getWareTitle(ware));
                BOOST_TEST(!containsText(texts, "Nobody needs it"));
                WINDOWMANAGER.Draw();
            }
        }
    }
    // Von einer Ware führt ein Klick zu ihren Gruppen
    wnd.ShowEntry(good("Reed"));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Belongs to:"));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Fibers"));
}

BOOST_FIXTURE_TEST_CASE(OpeningAWindowPutsTheFocusOnTheSearch, CivWindowFixture)
{
    // „ohne dass man extra vorher auf die Suchleiste klicken muss“ (Nutzer 2026-12-27)
    for(iwFlat* wnd : showOverviews())
    {
        BOOST_TEST_CONTEXT(wnd->GetTitle())
        {
            WINDOWMANAGER.SetActiveWindow(*wnd);
            wnd->Close();
            WINDOWMANAGER.Draw();
        }
    }
    auto& wnd = static_cast<iwStock&>(WINDOWMANAGER.Show(std::make_unique<iwStock>(viewer)));
    auto* field = wnd.GetCtrls<ctrlSearch>().front();
    BOOST_TEST(field->HasFocus());
    for(const char c : std::string("bread"))
        WINDOWMANAGER.Msg_KeyDown(KeyEvent(c));
    BOOST_TEST(field->GetText() == "bread");
    // Eingabe gibt den Fokus ab, der gefilterte Inhalt bleibt
    WINDOWMANAGER.Msg_KeyDown(KeyEvent(KeyType::Return));
    BOOST_TEST(!field->HasFocus());
    BOOST_TEST(field->GetText() == "bread");
    // Ein anderes Fenster oder die Karte wird aktiv: Der Fokus ist weg
    field->SetFocus();
    auto& other = static_cast<iwBuildingList&>(WINDOWMANAGER.Show(std::make_unique<iwBuildingList>(view)));
    BOOST_TEST(!field->HasFocus());
    BOOST_TEST(other.GetCtrls<ctrlSearch>().front()->HasFocus());
    WINDOWMANAGER.SetActiveWindow(*WINDOWMANAGER.GetCurrentDesktop());
    BOOST_TEST(!other.GetCtrls<ctrlSearch>().front()->HasFocus());
}

BOOST_FIXTURE_TEST_CASE(WindowsCanBeResizedAtTheirBorders, CivWindowFixture)
{
    // „alle UI Fenster in ihrer Größe selbst verstellbar durch Ziehen der Ränder“ (Nutzer 2026-12-27)
    const auto drag = [](const Position& from, const Position& to) {
        MouseCoords mc(from);
        mc.ldown = true;
        WINDOWMANAGER.Msg_LeftDown(mc);
        // In Schritten wie eine echte Maus
        constexpr int NUM_STEPS = 8;
        for(int i = 1; i <= NUM_STEPS; ++i)
        {
            mc.pos = from + (to - from) * i / NUM_STEPS;
            WINDOWMANAGER.Msg_MouseMove(mc);
            WINDOWMANAGER.Draw();
        }
        mc.ldown = false;
        WINDOWMANAGER.Msg_LeftUp(mc);
        WINDOWMANAGER.Draw();
    };
    const Extent screen = VIDEODRIVER.GetRenderSize();
    for(iwFlat* wnd : showOverviews())
    {
        BOOST_TEST_CONTEXT(wnd->GetTitle())
        {
            WINDOWMANAGER.SetActiveWindow(*wnd);
            wnd->SetPos(DrawPoint(0, 0));
            WINDOWMANAGER.Draw();
            BOOST_TEST_REQUIRE(wnd->IsNarrow());
            const auto& saved = SETTINGS.windows.persistentSettings[wnd->GetGUIID()];
            const Extent before = wnd->GetSize();
            const auto rightBorder = [wnd] {
                const Rect rect = wnd->GetDrawRect();
                return Position(rect.right - 2, (rect.top + rect.bottom) / 2);
            };
            // Rechter Rand: nur die Breite. Die Höhe bleibt automatisch
            drag(rightBorder(), rightBorder() + Position(40, 0));
            BOOST_TEST(wnd->GetSize().x == before.x + 40u);
            BOOST_TEST(wnd->GetSize().y == before.y);
            BOOST_TEST(wnd->IsNarrow());
            BOOST_TEST(saved.narrowSize.x > 0u);
            BOOST_TEST(saved.narrowSize.y == 0u);
            // Untere rechte Ecke: beides
            const Rect rect = wnd->GetDrawRect();
            drag(Position(rect.right - 2, rect.bottom - 2), Position(rect.right - 2, rect.bottom - 102));
            BOOST_TEST(wnd->GetSize().y == before.y - 100u);
            // So weit nach rechts, dass alle Spalten Platz haben: breite Fassung
            drag(rightBorder(), Position(static_cast<int>(screen.x) - 1, 300));
            BOOST_TEST(wnd->GetDrawRect().right <= static_cast<int>(screen.x));
            if(!wnd->IsNarrow())
            {
                BOOST_TEST(!saved.isNarrow);
                BOOST_TEST(saved.wideSize.x > 0u);
                // Die gezogene schmale Größe bleibt
                BOOST_TEST(saved.narrowSize.x > 0u);
            }
            // Ganz nach links: nicht schmaler als erlaubt, wieder die schmale
            drag(rightBorder(), Position(5, 300));
            BOOST_TEST(wnd->IsNarrow());
            BOOST_TEST(wnd->GetSize().x > 150u);
            BOOST_TEST(wnd->GetSize().x <= before.x);
            // Dasselbe Fenster kommt in seiner Größe wieder. Doppelklick auf den Rand: von selbst
            wnd->ResetSize();
            BOOST_TEST(wnd->GetSize() == before);
            BOOST_TEST(saved.narrowSize == Extent(0, 0));
            wnd->Close();
            WINDOWMANAGER.Draw();
        }
    }
    // Ein Gebäude: nicht schmaler als seine Knöpfe, aber breiter und höher
    BuildingFactory::CreateBuilding(world, building("Brickworks"), shopPos(), 0, Nation::Romans);
    auto& shop = WINDOWMANAGER.Show(std::make_unique<iwWorkplace>(view, *this, world.GetSpecObj<nobUsual>(shopPos())));
    shop.SetPos(DrawPoint(100, 60));
    WINDOWMANAGER.Draw();
    const Extent before = shop.GetSize();
    const Rect rect = shop.GetDrawRect();
    drag(Position(rect.left + 2, (rect.top + rect.bottom) / 2), Position(40, (rect.top + rect.bottom) / 2));
    BOOST_TEST(shop.GetSize().x > before.x);
    BOOST_TEST(shop.GetDrawRect().right == rect.right);
    drag(Position(shop.GetDrawRect().left + 2, 200), Position(rect.right - 20, 200));
    BOOST_TEST(shop.GetSize().x == before.x);
}

BOOST_FIXTURE_TEST_CASE(AllWindowsShowTheSamePlayer, CivWindowFixture2P)
{
    // „die Spielerauswahl miteinander synchronisieren“ (Nutzer 2026-12-27)
    CheatGameInterface gameInterface(world, *this);
    world.SetGameInterface(&gameInterface);
    if(!gameInterface.GI_GetCheats().isCheatModeOn())
        gameInterface.GI_GetCheats().toggleCheatMode();
    BOOST_TEST_REQUIRE(viewer.CanChooseShownPlayer());
    world.GetPlayer(1).GetHQ()->AddToInventory(GoodCounts::make(GoodType::Boards, 77), true);
    civ::updateDistribution(world, 0);
    civ::updateDistribution(world, 1);
    auto& stock = static_cast<iwStock&>(WINDOWMANAGER.Show(std::make_unique<iwStock>(viewer)));
    auto& distribution =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    // Der andere forscht, der eigene nicht
    world.GetPlayer(1).GetResearch().SetCurrent(0u);
    const std::string techTitle = world.GetTechTree().get(0u).title;
    auto& research = static_cast<iwResearch&>(WINDOWMANAGER.Show(std::make_unique<iwResearch>(viewer, *this)));
    WINDOWMANAGER.Draw();
    for(const Window* wnd : std::vector<const Window*>{&stock, &distribution, &research})
    {
        const auto selectors = wnd->GetCtrls<ctrlComboBox>();
        BOOST_TEST_REQUIRE(selectors.size() == 1u);
        BOOST_TEST(selectors.front()->IsVisible());
        BOOST_TEST(selectors.front()->GetSelection().value() == 0u);
    }
    BOOST_TEST(distribution.GetRowTexts(GoodType::Boards).stock != "77");
    BOOST_TEST(research.GetCurrentText() != techTitle);
    // In einem Fenster gewählt, alle zeigen ihn
    const auto* selector = stock.GetCtrls<ctrlComboBox>().front();
    static_cast<Window&>(stock).Msg_ComboSelectItem(selector->GetID(), 1);
    WINDOWMANAGER.Draw();
    BOOST_TEST(viewer.GetShownPlayerId() == 1u);
    BOOST_TEST(distribution.GetCtrls<ctrlComboBox>().front()->GetSelection().value() == 1u);
    BOOST_TEST(distribution.GetRowTexts(GoodType::Boards).stock == "77");
    ctrlWareBar bar(nullptr, 0, DrawPoint(0, 0), 1024, viewer);
    ctrlWareBar::SetFilter(3); // Most in stock
    bar.Update();
    BOOST_TEST_REQUIRE(!bar.GetCells().empty());
    BOOST_TEST(bar.GetCells().front().stock == 77u);
    bar.Draw();
    BOOST_TEST(research.GetCurrentText() == techTitle);
    // Für einen anderen kann der Spieler nichts einstellen
    research.Research(0u);
    BOOST_TEST(!world.GetPlayer(0).GetResearch().GetCurrent().has_value());
    distribution.ToggleNeedMode(GoodType::Boards);
    BOOST_TEST(world.GetPlayer(0).GetWareDistribution().GetSetting(GoodType::Boards).autoValue);
    BOOST_TEST(world.GetPlayer(1).GetWareDistribution().GetSetting(GoodType::Boards).autoValue);
    // Ohne Cheats wieder der eigene
    gameInterface.GI_GetCheats().toggleCheatMode();
    WINDOWMANAGER.Draw();
    BOOST_TEST(viewer.GetShownPlayerId() == 0u);
    BOOST_TEST(!distribution.GetCtrls<ctrlComboBox>().front()->IsVisible());
    BOOST_TEST(distribution.GetRowTexts(GoodType::Boards).stock != "77");
    world.SetGameInterface(nullptr);
}

BOOST_FIXTURE_TEST_CASE(LandAndPeopleStandAmongTheWares, CivWindowFixture)
{
    // „Siedler sollten richtig in die Verteilung integriert werden, vergleichbar mit Waren und diese auch in allen
    // Waren anzeigen“, dazu der Wohnraum (Nutzer 2026-12-27)
    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    wnd.SetFilter(iwWareDistribution::Filter::All);
    for(const auto column :
        {iwWareDistribution::Column::Name, iwWareDistribution::Column::Need, iwWareDistribution::Column::Shortage})
    {
        wnd.SortBy(column);
        WINDOWMANAGER.Draw();
        const std::vector<std::string> texts = wnd.GetSpecialTexts();
        for(const char* title : {"Settlers", "Living space", "Soldiers", "Small plots", "Mine plots"})
            BOOST_TEST(containsText(texts, title), title);
        BOOST_TEST(!wnd.GetShownWares().empty());
    }
    search(wnd, "living space");
    BOOST_TEST(wnd.GetSpecialTexts().size() == 1u);
    wnd.SetNarrow(false);
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(SoldiersAreOrderedLikeWares, CivWindowFixture)
{
    // „Wieso kann ich jede einzelne Ware bestellen, aber keine Soldaten?“ (T100, F-287, Nutzer 2026-12-28)
    auto& wnd =
      static_cast<iwWareDistribution&>(WINDOWMANAGER.Show(std::make_unique<iwWareDistribution>(viewer, *this)));
    const civ::WareDistribution& distribution = world.GetPlayer(0).GetWareDistribution();
    for(const bool isNarrow : {false, true})
    {
        wnd.SetNarrow(isNarrow);
        wnd.SelectSoldiers(true);
        WINDOWMANAGER.Draw();
        const unsigned before = distribution.GetSoldierOrders();
        wnd.ChangeSoldierOrders(1);
        BOOST_TEST(distribution.GetSoldierOrders() == before + 1u);
        WINDOWMANAGER.Draw();
    }
    wnd.SetFilter(iwWareDistribution::Filter::SetByPlayer);
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetSpecialTexts(), "Soldiers"));
    wnd.ChangeSoldierOrders(-1);
    wnd.ChangeSoldierOrders(-1);
    wnd.ChangeSoldierOrders(-1);
    BOOST_TEST(distribution.GetSoldierOrders() == 0u);
    wnd.SetFilter(iwWareDistribution::Filter::All);
    wnd.SetFilter(iwWareDistribution::Filter::SetByPlayer);
    BOOST_TEST(wnd.GetSpecialTexts().empty());
}

BOOST_FIXTURE_TEST_CASE(CostsNameTheSettlers, CivWindowFixture)
{
    // T100, F-288: Unter den Baukosten stehen auch die Leute mit ihrem Stand
    const BuildingType sawmill = building("Sawmill");
    const unsigned porters = civ::getNumPorterPlaces(world, sawmill);
    BOOST_TEST_REQUIRE(porters > 0u);
    const std::string people =
      "1 Tribesfolk (worker), up to " + std::to_string(porters) + (porters == 1u ? " porter" : " porters");
    BOOST_TEST(guide->GetBuilding(sawmill).people == people);
    BOOST_TEST(guide->DescribeBuilding(sawmill).find("Settlers: " + people) != std::string::npos);
    auto& wnd = static_cast<iwGuide&>(WINDOWMANAGER.Show(std::make_unique<iwGuide>(viewer, sawmill)));
    BOOST_TEST(containsText(wnd.GetPageTexts(), "Settlers:"));
    BOOST_TEST(containsText(wnd.GetPageTexts(), people));
    WINDOWMANAGER.Draw();
    BOOST_TEST(guide->GetBuilding(BuildingType::Storehouse).people.find("Tribesfolk (porters)") != std::string::npos);
    BOOST_TEST(guide->GetBuilding(building("Hut")).people.empty());
}

BOOST_FIXTURE_TEST_CASE(BuildingListCountsAllBuildings, CivWindowFixture)
{
    placeSite();
    auto& wnd = static_cast<iwBuildingList&>(WINDOWMANAGER.Show(std::make_unique<iwBuildingList>(view)));
    BOOST_TEST(wnd.GetTotalNumber() == 0u);
    BOOST_TEST(wnd.GetTotalSites() == 1u);
    // Suche und Filter ändern die Summe nicht
    search(wnd, "there is no such building");
    BOOST_TEST(wnd.GetTotalSites() == 1u);
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(BuildMenuFindsBuildingsByTheirWares, CivWindowFixture)
{
    using Filter = ctrlBuildMenu::Filter;
    std::vector<BuildingType> built;
    ctrlBuildMenu menu(nullptr, 0, DrawPoint(0, 0), viewer, guide->GetBuildings(), std::nullopt,
                       [&](const BuildingType bld) { built.push_back(bld); });
    BOOST_TEST(menu.GetShown().size() == guide->GetBuildings().size());
    // Alle auf einen Blick, von oben nach unten nach dem Alphabet
    BOOST_TEST(menu.GetHeight() + 100u < VIDEODRIVER.GetRenderSize().y);
    const unsigned numRows = (static_cast<unsigned>(guide->GetBuildings().size()) + ctrlBuildMenu::NUM_COLUMNS - 1u)
                             / ctrlBuildMenu::NUM_COLUMNS;
    BOOST_TEST(menu.GetCtrls<ctrlRowList>().front()->GetNumVisibleRows() == numRows);
    const BuildingType first = menu.GetShown().front();
    BOOST_TEST((menu.GetBuildingAt(0, 0) == first));
    BOOST_TEST((menu.GetBuildingAt(0, 1) == menu.GetShown()[numRows]));
    menu.Draw();
    menu.SetFilter(Filter::Small);
    BOOST_TEST(!menu.GetShown().empty());
    for(const BuildingType bld : menu.GetShown())
        BOOST_TEST((BUILDING_SIZE[bld] == BuildingQuality::Hut));
    menu.SetFilter(Filter::All);
    menu.SetSearch("loam brick");
    BOOST_TEST_REQUIRE(helpers::contains(menu.GetShown(), building("Brickworks")));
    BOOST_TEST(menu.GetShown().size() < 5u);
    menu.Draw();
    // Die Suche hebt nur hervor: Jedes Gebäude bleibt an seinem Platz
    BOOST_TEST((menu.GetBuildingAt(0, 0) == first));
    menu.ClickRow(0, 0, DrawPoint(5, 5), false);
    BOOST_TEST_REQUIRE(built.size() == 1u);
    BOOST_TEST((built.front() == first));
    // Neben den Gebäuden passiert nichts
    menu.ClickRow(0, 0, DrawPoint(static_cast<int>(ctrlBuildMenu::GetWidth()) + 50, 5), false);
    BOOST_TEST(built.size() == 1u);
}

BOOST_FIXTURE_TEST_CASE(BuildingWindowsNameTheirWares, CivWindowFixture)
{
    const BuildingType brickworks = building("Brickworks");
    {
        const noBuildingSite& site = placeSite();
        auto& wnd = static_cast<iwConstruction&>(WINDOWMANAGER.Show(std::make_unique<iwConstruction>(view, &site)));
        const std::vector<std::string> texts = wnd.GetTexts();
        BOOST_TEST(texts.size() == BUILDING_COSTS[site.GetBuildingType()].size());
        BOOST_TEST(containsText(texts, "Basic Building Material"));
        WINDOWMANAGER.Draw();
        wnd.Close();
        WINDOWMANAGER.Draw();
    }
    // Jedes arbeitende Gebäude lässt sich ansehen
    for(const BuildingType bld : guide->GetBuildings())
    {
        if(!BuildingProperties::IsUsual(bld) || bld == BuildingType::Temple)
            continue;
        BOOST_TEST_CONTEXT(BUILDING_NAMES[bld])
        {
            // Vom Gebäude davor bleibt erst ein Feuer
            while(world.GetNO(shopPos())->GetType() != NodalObjectType::Nothing)
                world.DestroyNO(shopPos(), false);
            BuildingFactory::CreateBuilding(world, bld, shopPos(), 0, Nation::Romans);
            auto* usual = world.GetSpecObj<nobUsual>(shopPos());
            BOOST_TEST_REQUIRE(usual);
            auto& wnd =
              static_cast<iwWorkplace&>(WINDOWMANAGER.Show(std::make_unique<iwWorkplace>(view, *this, usual)));
            WINDOWMANAGER.Draw();
            if(bld == brickworks)
            {
                BOOST_TEST(containsText(wnd.GetTexts(), "Coal 0/"));
                BOOST_TEST(containsText(wnd.GetTexts(), "Loam Brick"));
                BOOST_TEST(containsText(wnd.GetTexts(), "Porters 0/"));
                // Verbrauch und Herstellung der letzten 10 Minuten (T75, Nutzer 2026-12-26)
                BOOST_TEST(containsText(wnd.GetTexts(), "Last 1 min"));
                BOOST_TEST(containsText(wnd.GetTexts(), "Used: nothing"));
                BOOST_TEST(containsText(wnd.GetTexts(), "Made: nothing"));
                using WareFlow = WorkTimeMeasure::WareFlow;
                usual->CountWare(WareFlow::Used, GoodType::Coal);
                for(unsigned i = 0; i < 3; ++i)
                    usual->CountWare(WareFlow::Used, good("Loam"));
                usual->CountWare(WareFlow::Made, good("LoamBrick"));
                WINDOWMANAGER.Draw();
                BOOST_TEST(containsText(wnd.GetTexts(), "Used: " + civ::getWareTitle(good("Loam")) + " 3, Coal 1"));
                BOOST_TEST(containsText(wnd.GetTexts(), "Made: Loam Brick 1"));
            }
            // Karte ohne Klima: Jede Pflanze wächst mit 100 %
            if(bld == building("GrainFarm"))
                BOOST_TEST(containsText(wnd.GetTexts(), "growth 100%"));
            wnd.Close();
            WINDOWMANAGER.Draw();
        }
    }
}

BOOST_FIXTURE_TEST_CASE(WindowsShowWhoCarriesTheWares, CivWindowFixture)
{
    // Keine Reihenfolge für den Transport auf Straßen im Hauptmenü
    {
        auto& menu = WINDOWMANAGER.Show(std::make_unique<iwMainMenu>(view, *this));
        for(const ctrlFlatButton* button : menu.GetCtrls<ctrlFlatButton>())
            BOOST_TEST(button->GetText() != "Transport");
        WINDOWMANAGER.Draw();
        menu.Close();
        WINDOWMANAGER.Draw();
    }
    // Lager: Träger und wartende Aufträge
    nobBaseWarehouse& hq = *world.GetPlayer(0).GetHQ();
    auto& warehouse = static_cast<iwWarehouse&>(WINDOWMANAGER.Show(std::make_unique<iwWarehouse>(view, *this, &hq)));
    BOOST_TEST(warehouse.GetPorterText() == "Porters 0/30");
    WINDOWMANAGER.Draw();
    warehouse.Close();
    WINDOWMANAGER.Draw();
    // Fahne: Kein Gebäude braucht Gold. Erst wartet es auf einen Käufer, dann holt es ein Lagerträger
    hq.AddToInventory(PeopleCounts::make(Job::Helper, 5), true);
    const MapPoint pos = shopPos();
    BuildingFactory::CreateBuilding(world, building("Brickworks"), pos, 0, Nation::Romans);
    this->BuildRoadForBlds(pos, hqPos);
    const MapPoint flagPos = world.GetNeighbour(pos, Direction::SouthEast);
    auto* flag = world.GetSpecObj<noFlag>(flagPos);
    auto ware = std::make_unique<Ware>(GoodType::Gold, nullptr, flag);
    ware->WaitAtFlag(flag);
    world.GetPlayer(0).IncreaseInventoryWare(GoodType::Gold, 1, WareSource::Production);
    flag->AddWare(std::move(ware));
    RTTR_SKIP_GFS(105);
    BOOST_TEST(iwAction::GetFlagWareText(world.GetPlayer(0), *flag->GetWares().front()) == "Gold: waits 0:05");
    // Das Fenster der Fahne ist um eine Zeile je Ware höher
    IdleGameInterface gameInterface;
    iwAction::Tabs tabs;
    tabs.flag = true;
    auto& action = WINDOWMANAGER.Show(std::make_unique<iwAction>(
      gameInterface, view, tabs, flagPos, DrawPoint(100, 100), iwAction::FlagType::Normal, false));
    WINDOWMANAGER.Draw();
    BOOST_TEST(action.GetSize().y > 138u);
    action.Close();
    WINDOWMANAGER.Draw();
    RTTR_EXEC_TILL(1000, flag->GetWares().front()->GetHauler());
    BOOST_TEST(iwAction::GetFlagWareText(world.GetPlayer(0), *flag->GetWares().front())
               == "Gold: fetched by Headquarters");
}

BOOST_FIXTURE_TEST_CASE(WindowsShowThePopulation, CivWindowFixture)
{
    GamePlayer& player = world.GetPlayer(0);
    const BuildingType hut = building("Hut");
    BuildingFactory::CreateBuilding(world, hut, shopPos(), 0, Nation::Romans);
    auto* house = world.GetSpecObj<nobHouse>(shopPos());
    BOOST_TEST_REQUIRE(house);
    for(unsigned i = 0; i < 6; ++i)
    {
        player.IncreaseInventoryJob(Job::Helper, 1);
        player.GetPopulation().ComesHome(*house,
                                         std::make_unique<nofPassiveWorker>(Job::Helper, house->GetPos(), 0, nullptr));
    }
    // Das Wohnhaus: Bewohner und jedes Bedürfnis
    {
        auto& wnd = static_cast<iwHouse&>(WINDOWMANAGER.Show(std::make_unique<iwHouse>(view, *this, house)));
        WINDOWMANAGER.Draw();
        const std::vector<std::string> texts = wnd.GetTexts();
        BOOST_TEST(containsText(texts, "Residents (Tribesfolk)"));
        BOOST_TEST(containsText(texts, "Settlers / beds 6/8 6 without work"));
        BOOST_TEST(containsText(texts, "Food 100% 1 at home"));
        BOOST_TEST(containsText(texts, "Water 100% 1 at home"));
        BOOST_TEST(containsText(texts, "Warmth 100% 1 at home"));
        BOOST_TEST(containsText(texts, "Satisfaction 100%"));
        BOOST_TEST(containsText(texts, "Next new settler in 6:40"));
        wnd.Close();
        WINDOWMANAGER.Draw();
    }
    // Die Übersicht: Leute, Bedürfnisse, Behausungen
    {
        auto& wnd = static_cast<iwPopulation&>(WINDOWMANAGER.Show(std::make_unique<iwPopulation>(view)));
        WINDOWMANAGER.Draw();
        const std::vector<std::string> texts = wnd.GetTexts();
        BOOST_TEST(containsText(texts, "Needs"));
        BOOST_TEST(containsText(texts, "Living space"));
        BOOST_TEST(containsText(texts, "Without work"));
        BOOST_TEST(containsText(texts, "Open jobs"));
        BOOST_TEST(containsText(texts, "Soldiers"));
        BOOST_TEST(containsText(texts, "Hut 6/8"));
        // Zu jedem Bedürfnis Bestand, Verbrauch und Herstellung seiner Waren (Nutzer 2026-12-27)
        BOOST_TEST(containsText(wnd.GetTooltips(), "Next 10 min:"));
        BOOST_TEST(containsText(wnd.GetTooltips(), "In stock:"));
        BOOST_TEST(containsText(wnd.GetTooltips(), "Needed by the homes in 10 minutes:"));
        // Jede Spalte sortiert, in beiden Fassungen
        for(const bool isNarrow : {true, false})
        {
            wnd.SetNarrow(isNarrow);
            for(unsigned i = 0; i < iwPopulation::NUM_COLUMNS; ++i)
            {
                wnd.SortBy(static_cast<iwPopulation::Column>(i));
                WINDOWMANAGER.Draw();
            }
        }
        wnd.SetFilter(iwPopulation::Filter::Needs);
        BOOST_TEST(!containsText(wnd.GetTexts(), "Hut 6/8"));
        wnd.SetFilter(iwPopulation::Filter::Homes);
        BOOST_TEST(!containsText(wnd.GetTexts(), "Food"));
        BOOST_TEST(containsText(wnd.GetTexts(), "Hut 6/8"));
        // Klick auf Nahrung: die Gruppe mit allen Speisen
        wnd.SetFilter(iwPopulation::Filter::Needs);
        search(wnd, "food");
        BOOST_TEST_REQUIRE(wnd.GetTexts().size() == 2u);
        static_cast<RowListOwner&>(wnd).ClickRow(0, 1, DrawPoint(5, 5), false);
        const auto* opened = dynamic_cast<const iwGuide*>(WINDOWMANAGER.FindNonModalWindow(CGI_GUIDE));
        BOOST_TEST_REQUIRE(opened);
        BOOST_TEST_REQUIRE(std::holds_alternative<iwGuide::GroupEntry>(opened->GetEntry()));
        BOOST_TEST(guide->GetGroups()[std::get<iwGuide::GroupEntry>(opened->GetEntry()).group].title == "Food");
        BOOST_TEST(containsText(opened->GetPageTexts(), "Settlers at home:"));
        WINDOWMANAGER.FindNonModalWindow(CGI_GUIDE)->Close();
        wnd.Close();
        WINDOWMANAGER.Draw();
    }
    // Hauptmenü, Hauptquartier, Gebäudeliste und Nachschlagewerk kennen sie auch
    {
        auto& menu = WINDOWMANAGER.Show(std::make_unique<iwMainMenu>(view, *this));
        WINDOWMANAGER.Draw();
        const auto buttons = menu.GetCtrls<ctrlFlatButton>();
        BOOST_TEST(helpers::contains_if(buttons, [](const auto* button) { return button->GetText() == "Population"; }));
        menu.Close();
        WINDOWMANAGER.Draw();
    }
    {
        WINDOWMANAGER.Show(std::make_unique<iwWarehouse>(view, *this, player.GetHQ()));
        WINDOWMANAGER.Draw();
    }
    auto& list = static_cast<iwBuildingList&>(WINDOWMANAGER.Show(std::make_unique<iwBuildingList>(view)));
    list.SetFilter(iwBuildingList::Filter::Built);
    BOOST_TEST((list.GetShown() == std::vector<BuildingType>{hut}));
    auto& guideWnd = static_cast<iwGuide&>(WINDOWMANAGER.Show(std::make_unique<iwGuide>(viewer, hut)));
    BOOST_TEST(containsText(guideWnd.GetPageTexts(), "8 beds for Tribesfolk"));
    guideWnd.ShowEntry(good("Firewood"));
    BOOST_TEST(containsText(guideWnd.GetPageTexts(), "Settlers at home:"));
    BOOST_TEST(containsText(guideWnd.GetPageTexts(), "1 Warmth"));
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(WindowsShowTransportGear, CivWindowFixture)
{
    // T85 „Transportmittel“: im Gebäude je Stück eine Zeile, im Lager die Zahl je Art, im Nachschlagefenster, wie viel
    // man auf einmal trägt
    nobBaseWarehouse& hq = *world.GetPlayer(0).GetHQ();
    auto& warehouse = static_cast<iwWarehouse&>(WINDOWMANAGER.Show(std::make_unique<iwWarehouse>(view, *this, &hq)));
    BOOST_TEST(warehouse.GetGearText() == "Transport gear 0/0");
    hq.AddToInventory(GoodCounts::make(good("Handcart"), 1), true);
    hq.AddToInventory(GoodCounts::make(good("Basket"), 3), true);
    hq.UseGear(good("Handcart"));
    hq.UseGear(good("Basket"));
    hq.UseGear(good("Basket"));
    BOOST_TEST(warehouse.GetGearText() == "Transport gear 3/0: 2 Basket, 1 Handcart");
    hq.AddToInventory(GoodCounts::make(good("Donkey"), 1), true);
    hq.UseGear(good("Donkey"));
    BOOST_TEST(warehouse.GetGearText()
               == "Transport gear 4/0: 2 Basket, 1 Handcart, 1 Donkey (1 without feed or fuel)");
    const unsigned kind = civ::getActiveContent().GetTransportGear(good("Donkey"))->GetFuels().front().fuel.kind;
    // Ein Lagerträger geht bis zu 616 Knoten auf einem Gang, 1 Getreide reicht für 600
    hq.AddToInventory(GoodCounts::make(good("Sorghum"), 2), true);
    hq.UseFuel(good("Sorghum"), kind);
    hq.UseFuel(good("Sorghum"), kind);
    BOOST_TEST(warehouse.GetGearText() == "Transport gear 4/0: 2 Basket, 1 Handcart, 1 Donkey");
    BOOST_TEST(hq.GetNumRealWares(good("Basket")) == 1u);
    WINDOWMANAGER.Draw();
    warehouse.Close();
    WINDOWMANAGER.Draw();

    hq.AddToInventory(PeopleCounts::make(Job::Helper, 5), true);
    const BuildingType mill = building("Mill");
    BuildingFactory::CreateBuilding(world, mill, shopPos(), 0, Nation::Romans);
    this->BuildRoadForBlds(shopPos(), hqPos);
    auto* usual = world.GetSpecObj<nobUsual>(shopPos());
    BOOST_TEST_REQUIRE(usual);
    auto& wnd = static_cast<iwWorkplace&>(WINDOWMANAGER.Show(std::make_unique<iwWorkplace>(view, *this, usual)));
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetTexts(), "Transport gear 0/"));
    // Es fehlt erst eins, wenn jemand mehr hätte tragen können
    BOOST_TEST(!containsText(wnd.GetTexts(), "Basket missing"));
    usual->GetPorterCrew()->GearWasMissing(em.GetCurrentGF());
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetTexts(), "Basket missing"));
    usual->GetPorterCrew()->AddNewGear(good("Basket"));
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetTexts(), "Transport gear 1/"));
    BOOST_TEST(containsText(wnd.GetTexts(), "Basket 100%"));
    BOOST_TEST(!containsText(wnd.GetTexts(), "Basket missing"));
    // Ein Esel braucht Futter: eigener Vorrat mit 4 Plätzen
    BOOST_TEST(!containsText(wnd.GetTexts(), "feed or fuel"));
    PorterCrew& crew = *usual->GetPorterCrew();
    crew.AddNewGear(good("Donkey"));
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetTexts(), "Forage 0/4 feed or fuel"));
    crew.GetFuel().AddWare(civ::getActiveContent().GetTransportGear(good("Donkey"))->GetFuels().front().fuel.kind);
    WINDOWMANAGER.Draw();
    BOOST_TEST(containsText(wnd.GetTexts(), "Forage 1/4 feed or fuel"));
    // Ein Wagen macht ihn stärker, mehr als einen braucht er nicht
    BOOST_TEST(containsText(wnd.GetTexts(), "Wagon 0/1 feed or fuel"));
    wnd.Close();
    WINDOWMANAGER.Draw();

    auto& guideWnd = static_cast<iwGuide&>(WINDOWMANAGER.Show(std::make_unique<iwGuide>(viewer, good("Cabbage"))));
    // Die Zeilen brechen je nach Breite um
    const auto hasText = [&](const std::string& text) {
        std::string page;
        for(const std::string& line : guideWnd.GetPageTexts())
            page += (page.empty() ? "" : " ") + line;
        return page.find(text) != std::string::npos;
    };
    BOOST_TEST(
      hasText("Volume 0.6, carried at once: by hand 3, Basket 5, Carrying Frame 5, Handcart 6, Reindeer 6, Llama 8, "
              "Horse 11, Donkey 13, Dromedary 13, Bactrian Camel 13, Yak 20, Ox 20"));
    guideWnd.ShowEntry(good("IronPlough"));
    BOOST_TEST(
      hasText("Volume 4, carried at once: by hand 0, Basket 0, Carrying Frame 0, Handcart 1, Reindeer 1, Llama 1, "
              "Horse 1, Donkey 2, Dromedary 2, Bactrian Camel 2, Yak 3, Ox 3"));
    guideWnd.ShowEntry(good("Cow"));
    BOOST_TEST(hasText("Walks along on a rope, one per person"));
    guideWnd.ShowEntry(good("Donkey"));
    BOOST_TEST(hasText("With it a person carries 6 instead of 2, With it and Wagon a person carries 8 instead of 2, "
                       "lasts 60000 nodes"));
    BOOST_TEST(hasText("Uses 1 Forage per 600 nodes Uses 1 Wagon per 8000 nodes"));
    guideWnd.ShowEntry(good("Ox"));
    BOOST_TEST(hasText("With it and Wagon a person carries 12 instead of 2 at 70% speed, lasts 60000 nodes"));
    guideWnd.ShowEntry(good("Sorghum"));
    BOOST_TEST(hasText("Feed or fuel for:"));
    guideWnd.ShowEntry(good("Basket"));
    BOOST_TEST(hasText("With it a person carries 3 instead of 2, lasts 2000 nodes"));
    BOOST_TEST(hasText("Transport gear for the porters of all warehouses and for:"));
    BOOST_TEST(!hasText("Nobody needs it"));
    guideWnd.ShowEntry(mill);
    BOOST_TEST(hasText("Transport gear, the best one first"));
    WINDOWMANAGER.Draw();
}

BOOST_FIXTURE_TEST_CASE(WarehouseWindowSetsWhatIsStored, CivWindowFixture)
{
    const GoodType brick = good("LoamBrick");
    nobBaseWarehouse& hq = *world.GetPlayer(0).GetHQ();
    add(brick, 12);
    auto& wnd = static_cast<iwWarehouse&>(WINDOWMANAGER.Show(std::make_unique<iwWarehouse>(view, *this, &hq)));
    WINDOWMANAGER.Draw();
    BOOST_TEST((wnd.GetShownWares() == std::vector<GoodType>{brick}));
    // Eine Einstellung setzen und wieder wegnehmen
    wnd.ToggleSetting(brick, EInventorySetting::Collect);
    BOOST_TEST(hq.IsInventorySetting(brick, EInventorySetting::Collect));
    wnd.ToggleSetting(brick, EInventorySetting::Collect);
    BOOST_TEST(!hq.IsInventorySetting(brick, EInventorySetting::Collect));
    wnd.ToggleSetting(Job::Helper, EInventorySetting::Stop);
    BOOST_TEST(hq.IsInventorySetting(Job::Helper, EInventorySetting::Stop));
    // Für alles in der Liste, für nichts anderes
    add(GoodType::Coal, 4);
    search(wnd, "loam brick");
    wnd.ToggleAll(EInventorySetting::Stop);
    BOOST_TEST(hq.IsInventorySetting(brick, EInventorySetting::Stop));
    BOOST_TEST(!hq.IsInventorySetting(GoodType::Coal, EInventorySetting::Stop));
    search(wnd, "");
    // Fehlt sie irgendwo, bekommen sie alle
    wnd.ToggleAll(EInventorySetting::Stop);
    BOOST_TEST(hq.IsInventorySetting(brick, EInventorySetting::Stop));
    BOOST_TEST(hq.IsInventorySetting(GoodType::Coal, EInventorySetting::Stop));
    wnd.ToggleAll(EInventorySetting::Stop);
    BOOST_TEST(!hq.IsInventorySetting(brick, EInventorySetting::Stop));
    BOOST_TEST(!hq.IsInventorySetting(GoodType::Coal, EInventorySetting::Stop));
    // Jede Kategorie lässt sich zeichnen, auch die Leute und die Reserve
    for(ctrlFlatButton* button : wnd.GetCtrls<ctrlFlatButton>())
    {
        const std::string text = button->GetText();
        if(!button->IsVisible() || text == "All" || text == "Demolish" || text == "Next" || text == "Details")
            continue;
        static_cast<Window&>(wnd).Msg_ButtonClick(button->GetID());
        WINDOWMANAGER.Draw();
    }
}

BOOST_FIXTURE_TEST_CASE(BuildingListCountsBuildingsAndSites, CivWindowFixture)
{
    using Filter = iwBuildingList::Filter;
    const BuildingType brickworks = building("Brickworks");
    auto& wnd = static_cast<iwBuildingList&>(WINDOWMANAGER.Show(std::make_unique<iwBuildingList>(view)));
    BOOST_TEST(!helpers::contains(wnd.GetShown(), brickworks));
    BuildingFactory::CreateBuilding(world, brickworks, shopPos(), 0, Nation::Romans);
    wnd.SetFilter(Filter::Built);
    BOOST_TEST((wnd.GetShown() == std::vector<BuildingType>{brickworks}));
    WINDOWMANAGER.Draw();
    // Es arbeitet noch nicht
    wnd.SetFilter(Filter::Slow);
    BOOST_TEST((wnd.GetShown() == std::vector<BuildingType>{brickworks}));
    wnd.SetFilter(Filter::All);
    BOOST_TEST(wnd.GetShown().size() == guide->GetBuildings().size());
    wnd.SortBy(iwBuildingList::Column::Number);
    BOOST_TEST((wnd.GetShown().front() == brickworks));
    WINDOWMANAGER.Draw();
    search(wnd, "brickworks");
    BOOST_TEST((wnd.GetShown() == std::vector<BuildingType>{brickworks}));
}

BOOST_AUTO_TEST_SUITE_END()

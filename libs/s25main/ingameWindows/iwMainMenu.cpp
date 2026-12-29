// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwMainMenu.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "addons/const_addons.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/WareDistribution.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlTextButton.h"
#include "controls/flatStyle.h"
#include "iwAIDebug.h"
#include "iwBuildOrder.h"
#include "iwBuildingList.h"
#include "iwBuildingProductivities.h"
#include "iwBuildings.h"
#include "iwDiplomacy.h"
#include "iwDistribution.h"
#include "iwEconomicProgress.h"
#include "iwGuide.h"
#include "iwInputDistribution.h"
#include "iwInventory.h"
#include "iwMerchandiseStatistics.h"
#include "iwMilitary.h"
#include "iwOptionsWindow.h"
#include "iwPopulation.h"
#include "iwResearch.h"
#include "iwShip.h"
#include "iwStatistics.h"
#include "iwStock.h"
#include "iwTools.h"
#include "iwTransport.h"
#include "iwWareDistribution.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/JobTypes.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace {
/// Knopf für das Fenster „Population“. Sein Bild ist ein Siedler, io.lst hat keins dafür
constexpr unsigned ID_Population = 17;

bool isAIDebugAllowed(const GameWorldView& gwv)
{
#ifdef NDEBUG
    const bool enableAIDebug = gwv.GetWorld().GetGGS().isEnabled(AddonId::AI_DEBUG_WINDOW);
#else
    constexpr bool enableAIDebug = true;
#endif
    return enableAIDebug && gwv.GetViewer().GetPlayer().isHost;
}
} // namespace

iwMainMenu::iwMainMenu(GameWorldView& gwv, GameCommandFactory& gcFactory)
    : IngameWindow(CGI_MAINSELECTION, IngameWindow::posLastOrCenter, Extent(190, 286), _("Main selection"),
                   LOADER.GetImageN("io", 5)),
      gwv(gwv), gcFactory(gcFactory)
{
    if(civ::isEnabled(gwv.GetWorld()))
    {
        MakeCivMenu();
        return;
    }
    // Verteilung
    AddImageButton(0, DrawPoint(12, 22), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 134),
                   _("Distribution of goods"));
    // Transport
    AddImageButton(1, DrawPoint(68, 22), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 198),
                   _("Transport"));
    // Werkzeugproduktion
    AddImageButton(2, DrawPoint(124, 22), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 137), _("Tools"));

    // Statistiken
    AddImageButton(3, DrawPoint(12, 70), Extent(39, 44), TextureColor::Grey, LOADER.GetImageN("io", 166),
                   _("General statistics"));
    AddImageButton(4, DrawPoint(54, 70), Extent(39, 44), TextureColor::Grey, LOADER.GetImageN("io", 135),
                   _("Merchandise statistics"));
    AddImageButton(5, DrawPoint(96, 70), Extent(39, 44), TextureColor::Grey, LOADER.GetImageN("io", 132),
                   _("Buildings"));

    // Inventur
    AddImageButton(6, DrawPoint(138, 70), Extent(39, 44), TextureColor::Grey, LOADER.GetImageN("io", 214), _("Stock"));

    // Gebäude
    AddImageButton(7, DrawPoint(12, 118), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 136),
                   _("Productivity"));
    // Militär
    AddImageButton(8, DrawPoint(68, 118), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 133),
                   _("Military"));
    // Schiffe
    AddImageButton(9, DrawPoint(124, 118), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 175),
                   _("Ship register"));

    // Baureihenfolge
    if(gwv.GetWorld().GetGGS().isEnabled(AddonId::CUSTOM_BUILD_SEQUENCE))
        AddImageButton(10, DrawPoint(12, 166), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 24),
                       _("Building sequence"));

    // Diplomatie (todo: besseres Bild suchen)
    AddImageButton(11, DrawPoint(68, 166), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 190),
                   _("Diplomacy"));

    if(gwv.GetWorld().getEconHandler())
    {
        // Economy Mode
        AddImageButton(12, DrawPoint(124, 166), Extent(53, 44), TextureColor::Grey, LOADER.GetImageN("io", 196),
                       _("Economic Progress"));
    }

    // AI-Debug
    if(isAIDebugAllowed(gwv))
    {
        auto* bt = static_cast<ctrlTextButton*>(AddTextButton(13, DrawPoint(80, 210), Extent(0, 22), TextureColor::Grey,
                                                              _("AI"), NormalFont, _("AI Debug Window")));
        bt->ResizeForMaxChars(bt->GetText().size());
    }

    // Optionen
    AddImageButton(30, DrawPoint(12, 231), Extent(165, 32), TextureColor::Grey, LOADER.GetImageN("io", 37),
                   _("Options"));
}

void iwMainMenu::MakeCivMenu()
{
    /// Ein Knopf: Nummer für Msg_ButtonClick, Bild aus io.lst, Name und Erklärung
    struct Entry
    {
        unsigned id;
        unsigned image;
        std::string title;
        std::string tooltip;
    };
    std::vector<Entry> wares = {
      {15, 225, _("Wares and buildings (G)"),
       _("Which building needs which ware and which building makes it: costs, inputs, outputs, tools and duration")},
      {6, 214, _("Stock (I)"), _("All wares and people you have")},
      {2, 28, _("Ware distribution"),
       _("Every ware with stock, worth and need. Order wares, stop their production or set their need")},
      {0, 134, _("Input distribution"), _("Which building gets how many of the wares several buildings need")},
      {14, 84, _("Research"), _("Technologies")}};
    // „Buildings“ zeigt auch die Produktivität (Knopf 7 des Originalspiels)
    std::vector<Entry> others = {{5, 132, _("Buildings"), _("Number and productivity of your buildings")},
                                 {8, 133, _("Military"), ""},
                                 {11, 190, _("Diplomacy"), ""},
                                 {9, 175, _("Ship register"), ""},
                                 {3, 166, _("General statistics"), ""},
                                 {4, 135, _("Merchandise statistics"), ""}};
    if(civ::usesPopulation(gwv.GetWorld()))
    {
        others.insert(others.begin(), {ID_Population, 0, _("Population"),
                                       _("Settlers, their homes and needs, satisfaction and soldiers")});
    }
    if(gwv.GetWorld().GetGGS().isEnabled(AddonId::CUSTOM_BUILD_SEQUENCE))
        others.push_back({10, 24, _("Building sequence"), _("Which building sites get their wares first")});
    if(gwv.GetWorld().getEconHandler())
        others.push_back({12, 196, _("Economic Progress"), ""});

    constexpr int margin = 8;
    constexpr Extent buttonSize(250, 34);
    const DrawPoint origin = DrawPoint(contentOffset) + DrawPoint::all(margin);
    const auto addButton = [&](const Entry& entry, const DrawPoint& pos) {
        auto* button = AddCtrl(
          std::make_unique<ctrlFlatButton>(this, entry.id, pos, buttonSize, entry.title, entry.tooltip, NormalFont));
        if(entry.id != ID_Population)
            button->SetIcon(LOADER.GetImageN("io", entry.image));
        else if(LOADER.HasMapGraphics())
            button->SetIcon(LOADER.GetJobTex(Job::Helper));
    };
    const auto addColumn = [&](const std::vector<Entry>& entries, const unsigned column) {
        for(unsigned i = 0; i < entries.size(); ++i)
            addButton(entries[i], origin + DrawPoint(column * (buttonSize.x + margin), i * (buttonSize.y + 4u)));
    };
    // Unter den Waren die Einstellungen
    wares.push_back({16, 107, SETTINGS.wareBar.show ? _("Hide ware bar (W)") : _("Show ware bar (W)"),
                     _("The bar with wares at the top of the screen. Its filter is at its left end")});
    wares.push_back({30, 37, _("Options"), ""});
    if(isAIDebugAllowed(gwv))
        others.push_back({13, 194, _("AI Debug Window"), ""});
    addColumn(wares, 0);
    addColumn(others, 1);
    const unsigned numRows = static_cast<unsigned>(std::max(wares.size(), others.size()));
    SetIwSize(Extent(2u * buttonSize.x + 3u * margin, numRows * (buttonSize.y + 4u) - 4u + 2u * margin));
}

void iwMainMenu::DrawBackground()
{
    if(civ::isEnabled(gwv.GetWorld()))
        DrawRectangle(Rect(GetPos() + DrawPoint(contentOffset), GetIwSize()), flat::PANEL);
    else
        IngameWindow::DrawBackground();
}

/**
 *  Button-Click-Handler.
 */
void iwMainMenu::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 0: // Verteilung
        {
            if(civ::isEnabled(gwv.GetWorld()))
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwInputDistribution>(gwv.GetViewer(), gcFactory));
            else
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwDistribution>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 1: // Transport
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwTransport>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 2: // Werkzeugproduktion. Civilization mode: the distribution of all wares (like the tools, for all wares)
        {
            if(civ::isDistributionActive(gwv.GetWorld()))
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwWareDistribution>(gwv.GetViewer(), gcFactory));
            else
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwTools>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 3: // Statistik
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwStatistics>(gwv.GetViewer()));
        }
        break;
        case 4: // Warenstatistik
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwMerchandiseStatistics>(gwv.GetViewer()));
        }
        break;
        case 5: // Gebäudestatistik
        {
            if(civ::isEnabled(gwv.GetWorld()))
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwBuildingList>(gwv));
            else
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwBuildings>(gwv, gcFactory));
        }
        break;
        case 6: // Inventur
        {
            if(civ::isEnabled(gwv.GetWorld()))
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwStock>(gwv.GetViewer()));
            else
                WINDOWMANAGER.ToggleWindow(std::make_unique<iwInventory>(gwv.GetViewer().GetPlayer()));
        }
        break;
        case 7: // Produktivitäten
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwBuildingProductivities>(gwv.GetViewer().GetPlayer()));
        }
        break;
        case 8: // Militär
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwMilitary>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 9: // Schiffe
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwShip>(
              gwv, gcFactory, gwv.GetViewer().GetPlayer().GetShipByID(0), IngameWindow::posCenter));
        }
        break;
        case 10: // Baureihenfolge
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwBuildOrder>(gwv.GetViewer()));
        }
        break;
        case 11: // Diplomatie
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwDiplomacy>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 12: // Wirtschaftsmodusfortschritt
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwEconomicProgress>(gwv.GetViewer()));
        }
        break;
        case 13: // AI Debug
        {
            if(auto* wnd = WINDOWMANAGER.FindNonModalWindow(CGI_AI_DEBUG))
                wnd->Close();
            else if(gwv.GetViewer().GetPlayer().isHost)
            {
                std::vector<const AIPlayer*> ais;
                for(unsigned i = 0; i < gwv.GetViewer().GetNumPlayers(); ++i)
                {
                    const AIPlayer* ai = GAMECLIENT.GetAIPlayer(i);
                    if(ai)
                        ais.push_back(ai);
                }
                WINDOWMANAGER.Show(std::make_unique<iwAIDebug>(gwv, ais));
            }
        }
        break;
        case 14: // Forschung
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwResearch>(gwv.GetViewer(), gcFactory));
        }
        break;
        case 15: // Nachschlagefenster
            iwGuide::Toggle(gwv.GetViewer());
            break;
        case 16: // Warenleiste zeigen oder verstecken. Das Spiel liest die Einstellung bei jedem Bild
            SETTINGS.wareBar.show = !SETTINGS.wareBar.show;
            GetCtrl<ctrlFlatButton>(16)->SetText(SETTINGS.wareBar.show ? _("Hide ware bar (W)") :
                                                                         _("Show ware bar (W)"));
            break;
        case ID_Population: // Bevölkerung
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwPopulation>(gwv));
            break;
        case 30: // Optionen
        {
            WINDOWMANAGER.ToggleWindow(std::make_unique<iwOptionsWindow>(gwv.GetSoundMgr()));
        }
        break;
    }
}

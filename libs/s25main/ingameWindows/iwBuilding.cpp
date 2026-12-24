// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwBuilding.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/nobShipYard.h"
#include "civ/Content.h"
#include "civ/Recipes.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlPercent.h"
#include "controls/ctrlText.h"
#include "factories/GameCommandFactory.h"
#include "helpers/containerUtils.h"
#include "iwDemolishBuilding.h"
#include "iwHelp.h"
#include "iwTempleBuilding.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <sstream>

/// IDs in der IO_DAT von Boot und Schiffs-Bild für den Umschaltebutton beim Schiffsbauer
const unsigned IODAT_BOAT_ID = 219;
const unsigned IODAT_SHIP_ID = 218;

namespace {
/// Height of a row of an input
constexpr int INPUT_ROW_HEIGHT = 29;
/// Inputs fitting into the window of the default size
constexpr unsigned NUM_INPUTS_IN_DEFAULT_SIZE = 3;
/// At most this many places of an input are shown (the text shows all)
constexpr unsigned MAX_SHOWN_PLACES = 8;

/// Zivilisationsmodus, Gruppen (recipes): die Produkte der Gruppe, die das Gebäude gerade macht oder als Nächstes
/// machen will. Leer ohne Gruppen und bei einer einzigen Gruppe mit nur einem Produkt (es steht schon oben rechts).
/// Ohne die Produkte, die nur bei bestimmten Baumarten oder Tierarten entstehen (Setzlinge des Holzfällers, Häute des
/// Jägers)
std::vector<const civ::RecipeProduct*> getShownProducts(const nobUsual& building)
{
    std::vector<const civ::RecipeProduct*> result;
    const civ::Products* products = civ::getActiveContent().GetProducts(building.GetBuildingType());
    if(!products || products->recipes.empty())
        return result;
    for(const civ::RecipeProduct& product :
        products->recipes[std::min<std::size_t>(building.GetNextRecipe(), products->recipes.size() - 1u)].products)
    {
        if(product.trees.empty() && product.animals.empty())
            result.push_back(&product);
    }
    if(products->recipes.size() == 1u && result.size() <= 1u)
        result.clear();
    return result;
}

/// Eingänge, die das Fenster zeigt: alle, außer denen von Pflanzen, die es hier nicht gibt (F-203): Sie können im
/// Umkreis nicht wachsen, oder der Spieler hat kein Saatgut davon und keine steht dort. Beispiel: Eine GrainFarm im
/// kalten Gebiet zeigt den Platz für RyeSeed, aber nicht den für RiceSeed. Gibt es hier gar keine Pflanze, zeigt es das
/// Saatgut derer, die hier wachsen könnten: Das fehlt ihr
std::vector<unsigned> getShownInputs(const nobUsual& building)
{
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[building.GetBuildingType()].inputs;
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(building.GetBuildingType());
    const bool canHide = work && work->IsPlanter() && work->HasSeveralSources();
    std::vector<unsigned> result;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        bool isPossible = !canHide || building.GetNumWares(i) > 0;
        for(unsigned recipe = 0; recipe < building.GetNumRecipes() && !isPossible; ++recipe)
            isPossible = slots[i].IsUsedBy(recipe) && building.HasSourceForRecipe(recipe);
        if(isPossible)
            result.push_back(i);
    }
    for(unsigned i = 0; result.empty() && canHide && i < slots.size(); ++i)
    {
        for(unsigned recipe = 0; recipe < building.GetNumRecipes(); ++recipe)
        {
            if(slots[i].IsUsedBy(recipe) && building.CanPlantGrowHere(recipe))
            {
                result.push_back(i);
                break;
            }
        }
    }
    return result;
}

/// The window is higher for buildings with more than 3 rows: one per input, one for the products of its recipe
/// (civilization mode)
Extent getExtent(const nobUsual& building, Extent extent)
{
    const auto numRows =
      static_cast<unsigned>(getShownInputs(building).size()) + (getShownProducts(building).empty() ? 0u : 1u);
    if(numRows > NUM_INPUTS_IN_DEFAULT_SIZE)
        extent.y += static_cast<unsigned>(INPUT_ROW_HEIGHT) * (numRows - NUM_INPUTS_IN_DEFAULT_SIZE);
    return extent;
}

/// Amount per work step for the window: "0.5", "2"
std::string formatAmount(const unsigned hundredths)
{
    std::string result = std::to_string(hundredths / 100u);
    if(hundredths % 100u != 0)
        result += "." + std::to_string((hundredths % 100u) / 10u)
                  + ((hundredths % 10u) ? std::to_string(hundredths % 10u) : "");
    return result;
}
} // namespace

iwBuilding::iwBuilding(GameWorldView& gwv, GameCommandFactory& gcFactory, nobUsual* const building, Extent extent)
    : IngameWindow(CGI_BUILDING + MapBase::CreateGUIID(building->GetPos()), IngameWindow::posAtMouse,
                   getExtent(*building, extent), _(BUILDING_NAMES[building->GetBuildingType()]),
                   LOADER.GetImageN("resource", 41)),
      gwv(gwv), gcFactory(gcFactory), building(building), shownInputs_(getShownInputs(*building))
{
    extent = getExtent(*building, extent);
    // Arbeitersymbol
    AddImage(0, DrawPoint(28, 39), LOADER.GetMapTexture(2298));

    if(const auto job = BLD_WORK_DESC[building->GetBuildingType()].job)
        AddImage(13, DrawPoint(28, 39), LOADER.GetJobTex(*job));

    // Gebäudesymbol
    AddImage(1, DrawPoint(117, 114), &building->GetBuildingImage());

    // Symbol der produzierten Ware (falls hier was produziert wird)
    const auto& producedWare = BLD_WORK_DESC[building->GetBuildingType()].producedWare;
    ITexture* tex = visit(
      composeVisitor([](GoodType gt) -> ITexture* { return gt != GoodType::Nothing ? LOADER.GetWareTex(gt) : nullptr; },
                     [](Job job) -> ITexture* { return LOADER.GetJobTex(job); },
                     [](std::nullopt_t) -> ITexture* { return nullptr; }),
      producedWare);
    if(tex)
    {
        AddImage(2, DrawPoint(196, 39), LOADER.GetMapTexture(2298));
        AddImage(3, DrawPoint(196, 39), tex);
    }

    // Info
    AddImageButton(4, DrawPoint(16, extent.y - 47), Extent(30, 32), TextureColor::Grey, LOADER.GetImageN("io", 225),
                   _("Help"));
    // Abreißen
    AddImageButton(5, DrawPoint(50, extent.y - 47), Extent(34, 32), TextureColor::Grey, LOADER.GetImageN("io", 23),
                   _("Demolish house"));
    // Produktivität einstellen (196,197) (bei Spähturm ausblenden)
    Window* enable_productivity = AddImageButton(
      6, DrawPoint(90, extent.y - 47), Extent(34, 32), TextureColor::Grey,
      LOADER.GetImageN("io", ((building->IsProductionDisabledVirtual()) ? 197 : 196)), _("Production on/off"));
    if(building->GetBuildingType() == BuildingType::LookoutTower)
        enable_productivity->SetVisible(false);
    // Bei Bootsbauer Button zum Umwählen von Booten und Schiffen
    if(building->GetBuildingType() == BuildingType::Shipyard)
    {
        // Jenachdem Boot oder Schiff anzeigen
        unsigned io_dat_id =
          (static_cast<nobShipYard*>(building)->GetMode() == nobShipYard::Mode::Boats) ? IODAT_BOAT_ID : IODAT_SHIP_ID;
        AddImageButton(11, DrawPoint(130, extent.y - 47), Extent(43, 32), TextureColor::Grey,
                       LOADER.GetImageN("io", io_dat_id), _("Ships/Boats"));
    }

    // "Gehe Zum Ort"
    AddImageButton(7, DrawPoint(179, extent.y - 47), Extent(30, 32), TextureColor::Grey, LOADER.GetImageN("io", 107),
                   _("Go to place"));

    // Produktivitätsanzeige (bei Katapulten und Spähtürmen ausblenden)
    Window* productivity = AddPercent(9, DrawPoint(59, 31), Extent(106, 16), TextureColor::Grey, 0xFFFFFF00, SmallFont,
                                      building->GetProductivityPointer());
    if(building->GetBuildingType() == BuildingType::Catapult
       || building->GetBuildingType() == BuildingType::LookoutTower || building->IsLibrary())
        productivity->SetVisible(false);

    AddText(10, DrawPoint(113, 50), _("(House unoccupied)"), COLOR_RED, FontStyle::CENTER, NormalFont);

    // "Go to next" (building of same type)
    AddImageButton(12, DrawPoint(179, extent.y - 79), Extent(30, 32), TextureColor::Grey,
                   LOADER.GetImageN("io_new", 11), _("Go to next building of same type"));
}

void iwBuilding::Msg_PaintBefore()
{
    IngameWindow::Msg_PaintBefore();

    // Haus unbesetzt ggf ausblenden
    GetCtrl<ctrlText>(10)->SetVisible(!building->HasWorker());
}

void iwBuilding::Msg_PaintAfter()
{
    IngameWindow::Msg_PaintAfter();
    const auto& bldWorkDesk = BLD_WORK_DESC[building->GetBuildingType()];
    if(!bldWorkDesk.useOneWareEach)
    {
        // Bei Bergwerken sieht die Nahrungsanzeige ein wenig anders aus (3x 2)

        // "Schwarzer Rahmen"
        DrawRectangle(Rect(GetDrawPos() + DrawPoint(40, 60), Extent(144, 24)), 0x80000000);
        DrawPoint curPos = GetDrawPos() + DrawPoint(52, 72);
        for(unsigned i = 0; i < bldWorkDesk.inputs.size(); ++i)
        {
            const InputSlot& slot = bldWorkDesk.inputs[i];
            for(unsigned z = 0; z < slot.storage; ++z)
            {
                LOADER.GetWareTex(slot.wares.front())
                  ->DrawFull(curPos, (z < building->GetNumWares(i) ? 0xFFFFFFFF : 0xFF404040));
                curPos.x += 24;
            }
        }
    } else if(building->IsLibrary())
    {
        // Civilization mode, library: stored knowledge media
        DrawPoint curPos = GetDrawPos() + DrawPoint(GetSize().x / 2, 40);
        std::stringstream text;
        text << _("Wissensmedien") << ": " << building->GetNumLibraryMedia() << "/" << building->GetLibraryCapacity();
        NormalFont->Draw(curPos, text.str(), FontStyle::CENTER | FontStyle::VCENTER);
        // One symbol with the count per medium, up to 6 per row
        const auto& media = building->GetLibraryMedia();
        constexpr unsigned perRow = 6;
        unsigned idx = 0;
        for(const auto& entry : media)
        {
            const unsigned row = idx / perRow, col = idx % perRow;
            const unsigned numInRow = std::min<unsigned>(perRow, static_cast<unsigned>(media.size()) - row * perRow);
            const DrawPoint pos = curPos
                                  + DrawPoint(static_cast<int>(col * 32) - static_cast<int>(numInRow * 32) / 2 + 16,
                                              24 + static_cast<int>(row) * 36);
            LOADER.GetWareTex(entry.first)->DrawFull(pos);
            NormalFont->Draw(pos + DrawPoint(0, 16), std::to_string(entry.second),
                             FontStyle::CENTER | FontStyle::VCENTER);
            ++idx;
        }
    } else
    {
        DrawPoint curPos = GetDrawPos() + DrawPoint(GetSize().x / 2, 60);
        for(const unsigned i : shownInputs_)
        {
            const InputSlot& slot = bldWorkDesk.inputs[i];
            const unsigned wares_count = slot.storage;
            const unsigned numShown = std::min(wares_count, MAX_SHOWN_PLACES);

            // "Schwarzer Rahmen"
            DrawPoint waresPos = curPos - DrawPoint(24 * numShown / 2, 0);
            DrawRectangle(Rect(waresPos, Extent(24 * numShown, 24)), 0x80000000);
            waresPos += DrawPoint(12, 12);

            // The wares there (several kinds: one after the other), then the empty places with the first ware
            std::vector<GoodType> shown;
            const std::vector<uint8_t>& counts = building->GetInputCounts(i);
            for(unsigned w = 0; w < counts.size(); ++w)
                shown.insert(shown.end(), counts[w], slot.wares[w]);
            for(unsigned z = 0; z < numShown; ++z)
            {
                const bool there = z < shown.size();
                LOADER.GetWareTex(there ? shown[z] : slot.wares.front())
                  ->DrawFull(waresPos, there ? COLOR_WHITE : 0xFF404040);
                waresPos.x += 24;
            }

            std::stringstream text;
            text << building->GetNumWares(i) << "/" << wares_count;
            // With the change of the tools in use
            const unsigned amount = building->GetInputAmount(i);
            if(amount != 100 && !slot.breeding)
                text << "  (" << formatAmount(amount) << " " << _("je Schritt") << ")";
            // Platz „nur Überschuss“ (surplusOnly in Lua)
            if(slot.surplusOnly)
                text << "  (" << _("surplus only") << ")";
            // Dünger der Plantage (rttr:SetFertilizer): freiwillig, das Gepflanzte wächst damit schneller
            if(slot.fertilizer)
                text << "  (" << _("fertilizer") << ")";
            // Zuchttiere (capture): bleiben im Gebäude. Fehlen welche, fängt der Züchter Wildtiere
            if(slot.breeding)
                text << "  (" << _("breeding animals") << ")";
            NormalFont->Draw(curPos + DrawPoint(0, 12), text.str(), FontStyle::CENTER | FontStyle::VCENTER);
            curPos.y += INPUT_ROW_HEIGHT;
        }
        DrawRecipe(curPos);
    }
    DrawTools();
}

void iwBuilding::DrawRecipe(const DrawPoint& pos)
{
    const std::vector<const civ::RecipeProduct*> products = getShownProducts(*building);
    if(products.empty())
        return;
    // Die Produkte der Gruppe nebeneinander, noch nicht erforschte dunkel. Davor bei mehreren Gruppen ihre Nummer
    const auto numShown = std::min<unsigned>(static_cast<unsigned>(products.size()), MAX_SHOWN_PLACES);
    DrawPoint curPos = pos - DrawPoint(24 * static_cast<int>(numShown) / 2, 0);
    if(building->GetNumRecipes() > 1u)
    {
        NormalFont->Draw(curPos + DrawPoint(-6, 12),
                         std::to_string(building->GetNextRecipe() + 1u) + "/"
                           + std::to_string(building->GetNumRecipes()),
                         FontStyle::RIGHT | FontStyle::VCENTER, COLOR_YELLOW);
    }
    const GamePlayer& owner = gwv.GetWorld().GetPlayer(building->GetPlayer());
    for(unsigned i = 0; i < numShown; ++i)
    {
        const bool unlocked = civ::isProductUnlocked(owner, products[i]->technology);
        LOADER.GetWareTex(products[i]->ware)->DrawFull(curPos + DrawPoint(12, 12), unlocked ? COLOR_WHITE : 0xFF404040);
        curPos.x += 24;
    }
}

void iwBuilding::DrawTools()
{
    // Civilization mode, tool reform: Tools of the building (left of the inputs) with their durability and the
    // work speed (below the product), also the output ratio (wares per work step) unless it is 1 without tools
    const auto& slots = building->GetToolSlots();
    const DrawPoint speedPos = GetDrawPos() + DrawPoint(196, 66);
    // During a work step for its product (the tools may give a bonus for it), otherwise for every product
    const unsigned ratio = building->GetOutputRatio(building->GetChosenProduct());
    if(ratio != 100 || !slots.empty())
    {
        const DrawPoint ratioPos = speedPos + DrawPoint(0, slots.empty() ? 0 : 24);
        std::string ratioText = "x" + std::to_string(ratio / 100u);
        if(ratio % 100u != 0)
            ratioText +=
              "." + std::to_string((ratio % 100u) / 10u) + ((ratio % 10u) ? std::to_string(ratio % 10u) : "");
        SmallFont->Draw(ratioPos, _("Ertrag"), FontStyle::CENTER, COLOR_YELLOW);
        SmallFont->Draw(ratioPos + DrawPoint(0, 10), ratioText, FontStyle::CENTER,
                        ratio == 0 ? COLOR_RED : COLOR_YELLOW);
    }
    if(slots.empty())
        return;
    const civ::Content& content = civ::getActiveContent();
    const civ::BuildingTools& toolsDesc = content.GetBuildingTools(building->GetBuildingType());
    constexpr Extent boxSize(24, 24);
    for(unsigned i = 0; i < slots.size() && i < toolsDesc.slots.size(); ++i)
    {
        const nobUsual::ToolSlot& slot = slots[i];
        // 3 tools in a column on the left, more on the right
        const DrawPoint boxPos =
          GetDrawPos()
          + ((i < 3) ? DrawPoint(16, 62 + static_cast<int>(i) * 28) :
                       DrawPoint(GetSize().x - 16 - static_cast<int>(boxSize.x), 62 + static_cast<int>(i - 3) * 28));
        DrawRectangle(Rect(boxPos, boxSize), 0x80000000);
        const bool hasTool = slot.tool != GoodType::Nothing;
        const GoodType shownTool = hasTool ? slot.tool : toolsDesc.slots[i].wares.front();
        LOADER.GetWareTex(shownTool)->DrawFull(boxPos + DrawPoint(12, 12), hasTool ? COLOR_WHITE : 0xFF404040);
        if(hasTool)
        {
            // Durability: green to red bar below the tool
            const civ::ToolInfo* info = content.GetTool(slot.tool);
            const unsigned durability = info ? std::max(1u, info->durability) : 1u;
            const unsigned left = std::min<unsigned>(slot.stepsLeft, durability);
            const unsigned width = std::max(1u, boxSize.x * left / durability);
            const unsigned color = (left * 2 >= durability) ? 0xFF00C000 :
                                   (left * 5 >= durability) ? 0xFFE0C000 :
                                                              0xFFE00000;
            DrawRectangle(Rect(boxPos + DrawPoint(0, boxSize.y), Extent(boxSize.x, 3)), 0xFF000000);
            DrawRectangle(Rect(boxPos + DrawPoint(0, boxSize.y), Extent(width, 3)), color);
        }
        // A replacement is waiting or on its way
        if(slot.spare != GoodType::Nothing)
            SmallFont->Draw(boxPos + DrawPoint(boxSize.x + 2, 2), "+1", FontStyle::LEFT, COLOR_YELLOW);
        else if(slot.ordered)
            SmallFont->Draw(boxPos + DrawPoint(boxSize.x + 2, 2), "...", FontStyle::LEFT, COLOR_YELLOW);
    }
    const unsigned speed = building->GetWorkSpeed();
    SmallFont->Draw(speedPos, _("Tempo"), FontStyle::CENTER, COLOR_YELLOW);
    SmallFont->Draw(speedPos + DrawPoint(0, 10), std::to_string(speed) + "%", FontStyle::CENTER,
                    speed == 0 ? COLOR_RED : COLOR_YELLOW);
}

void iwBuilding::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 4: // Hilfe
        {
            WINDOWMANAGER.ReplaceWindow(
              std::make_unique<iwHelp>(_(BUILDING_HELP_STRINGS[building->GetBuildingType()])));
        }
        break;
        case 5: // Gebäude abbrennen
        {
            // Abreißen?
            Close();
            WINDOWMANAGER.Show(std::make_unique<iwDemolishBuilding>(gwv, building));
        }
        break;
        case 6:
        {
            // Produktion einstellen/fortführen
            // NC senden
            if(gcFactory.SetProductionEnabled(building->GetPos(), building->IsProductionDisabledVirtual()))
            {
                // visuell anzeigen, falls erfolgreich
                building->ToggleProductionVirtual();

                // anderes Bild auf dem Button
                if(building->IsProductionDisabledVirtual())
                    GetCtrl<ctrlImageButton>(6)->SetImage(LOADER.GetImageN("io", 197));
                else
                    GetCtrl<ctrlImageButton>(6)->SetImage(LOADER.GetImageN("io", 196));

                auto* text = GetCtrl<ctrlText>(10);
                if(building->IsProductionDisabledVirtual() && building->HasWorker())
                    text->SetText(_("(House unoccupied)"));
                else if(building->HasWorker())
                    text->SetVisible(false);
            }
        }
        break;
        case 7: // "Gehe Zum Ort"
        {
            gwv.MoveToMapPt(building->GetPos());
        }
        break;
        case 11: // Schiff/Boot umstellen bei Schiffsbauer
        {
            if(gcFactory.SetShipYardMode(building->GetPos(), static_cast<const nobShipYard*>(building)->GetMode()
                                                               == nobShipYard::Mode::Boats))
            {
                // Auch optisch den Button umstellen
                auto* button = GetCtrl<ctrlImageButton>(11);
                if(button->GetImage() == LOADER.GetImageN("io", IODAT_BOAT_ID))
                    button->SetImage(LOADER.GetImageN("io", IODAT_SHIP_ID));
                else
                    button->SetImage(LOADER.GetImageN("io", IODAT_BOAT_ID));
            }
        }
        break;
        case 12: // go to next of same type
        {
            const std::list<nobUsual*>& buildings = gwv.GetWorld()
                                                      .GetPlayer(building->GetPlayer())
                                                      .GetBuildingRegister()
                                                      .GetBuildings(building->GetBuildingType());
            // go through list once we get to current building -> open window for the next one and go to next location
            auto it = helpers::find_if(
              buildings, [bldPos = building->GetPos()](const auto* it) { return it->GetPos() == bldPos; });
            if(it != buildings.end()) // got to current building in the list?
            {
                // close old window, open new window (todo: only open if it isnt already open), move to location of next
                // building
                Close();
                ++it;
                if(it == buildings.end()) // was last entry in list -> goto first
                    it = buildings.begin();
                gwv.MoveToMapPt((*it)->GetPos());
                if(building->GetBuildingType() == BuildingType::Temple)
                    WINDOWMANAGER.ReplaceWindow(std::make_unique<iwTempleBuilding>(gwv, gcFactory, *it))
                      .SetPos(GetPos());
                else
                    WINDOWMANAGER.ReplaceWindow(std::make_unique<iwBuilding>(gwv, gcFactory, *it)).SetPos(GetPos());
                break;
            }
        }
        break;
    }
}

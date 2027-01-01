// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWorkplace.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "Ware.h"
#include "WindowManager.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobShipYard.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Herds.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/SourcesAtPlace.h"
#include "civ/ToolBenefit.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "controls/ctrlFlatButton.h"
#include "controls/flatStyle.h"
#include "drivers/VideoDriverWrapper.h"
#include "dwellingRows.h"
#include "factories/GameCommandFactory.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwDemolishBuilding.h"
#include "iwGuide.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <list>
#include <optional>
#include <utility>

namespace {
constexpr unsigned WIDTH = 356;
/// Mit dem Knopf „Boats/Ships“ der Werft
constexpr unsigned SHIPYARD_WIDTH = 420;
constexpr unsigned MARGIN = 6;
constexpr unsigned HEADER_HEIGHT = 60;
constexpr unsigned PICTURE_WIDTH = 76;
constexpr unsigned ROW_HEIGHT = 19;
constexpr unsigned MIN_ROWS = 4;
constexpr unsigned BUTTON_HEIGHT = 22;
/// Titelleiste und unterer Rand, großzügig
constexpr unsigned FRAME_HEIGHT = 40;
enum
{
    ID_List = 1,
    ID_Details,
    ID_Production,
    ID_GoTo,
    ID_Next,
    ID_Demolish,
    ID_ShipMode
};

/// Produkte der Gruppe (recipes), die das Gebäude gerade macht oder als Nächstes machen will. Leer, wenn das Produkt
/// erst vom Baum oder Tier abhängt, das der Arbeiter findet (Stämme des Holzfällers, Häute des Jägers)
std::vector<const civ::RecipeProduct*> getProducts(const nobUsual& building, const unsigned recipe)
{
    std::vector<const civ::RecipeProduct*> result;
    const civ::Products* products = civ::getActiveContent().GetProducts(building.GetBuildingType());
    if(!products || recipe >= products->recipes.size())
        return result;
    for(const civ::RecipeProduct& product : products->recipes[recipe].products)
    {
        if(!product.trees.empty() || !product.animals.empty())
            return {};
        result.push_back(&product);
    }
    return result;
}

/// Die Ware des Produkts. Bei Wissensmedien das, das der laufende Schritt macht, sonst das, das am meisten fehlt
GoodType getProductNow(const GameWorldBase& world, const nobUsual& building, const civ::RecipeProduct& product)
{
    if(product.media.empty())
        return product.ware;
    const auto chosen = building.GetChosenProduct();
    if(chosen && helpers::contains(product.media, *chosen))
        return *chosen;
    const std::vector<unsigned> weights =
      civ::getMediaWeights(world, building.GetPlayer(), product.media, product.mediaTypes,
                           [&building](const GoodType good) { return building.GetOutputRatio(good) > 0; });
    return product.media[std::max_element(weights.begin(), weights.end()) - weights.begin()];
}

/// Eingänge, die das Fenster zeigt: alle, außer denen von Pflanzen, die es hier nicht gibt (F-203 „Eingänge
/// zusammengelegter Gebäude“): Sie können im Umkreis nicht wachsen, oder der Spieler hat kein Saatgut davon und keine
/// steht dort. Beispiel: Eine GrainFarm im kalten Gebiet zeigt den Platz für RyeSeed, aber nicht den für RiceSeed.
/// Gibt es hier gar keine Pflanze, zeigt es das Saatgut derer, die hier wachsen könnten: Das fehlt ihr
std::vector<unsigned> getShownInputs(const nobUsual& building)
{
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[building.GetBuildingType()].inputs;
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(building.GetBuildingType());
    // Ebenso ein Hof: nur die Eingänge seiner Tierart
    const bool canHide = work && (work->IsPlanter() || work->HasSeveralBreeds()) && work->HasSeveralSources();
    std::vector<unsigned> result;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        bool isPossible = !canHide || building.GetNumWares(i) > 0;
        for(unsigned recipe = 0; recipe < building.GetNumRecipes() && !isPossible; ++recipe)
            isPossible = slots[i].IsUsedBy(recipe) && building.HasSourceForRecipe(recipe);
        if(isPossible)
            result.push_back(i);
    }
    for(unsigned i = 0; result.empty() && canHide && work->IsPlanter() && i < slots.size(); ++i)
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

/// Plantage: die Pflanze (Gruppe), deren Saatgut dieser Eingang nimmt
std::optional<unsigned> getPlantOfSeeds(const nobUsual& building, const unsigned input)
{
    const BuildingType bld = building.GetBuildingType();
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bld);
    const civ::Products* products = civ::getActiveContent().GetProducts(bld);
    if(!work || !work->IsPlanter() || !products)
        return std::nullopt;
    const InputSlot& slot = BLD_WORK_DESC[bld].inputs[input];
    const unsigned numRecipes = std::min<unsigned>(building.GetNumRecipes(), products->recipes.size());
    for(unsigned recipe = 0; recipe < numRecipes; ++recipe)
    {
        const auto isSeed = [&](const civ::RecipeProduct& product) {
            return helpers::contains(slot.wares, product.ware);
        };
        if(slot.IsUsedBy(recipe) && helpers::contains_if(products->recipes[recipe].products, isSeed))
            return recipe;
    }
    return std::nullopt;
}

/// Grün: mehr als die Hälfte, gelb: mehr als ein Fünftel, sonst rot
unsigned getFillColor(const unsigned part, const unsigned whole)
{
    if(part * 2u >= whole)
        return flat::GOOD;
    return part * 5u >= whole ? flat::WARN : flat::BAD;
}
} // namespace

iwWorkplace::iwWorkplace(GameWorldView& gwv, GameCommandFactory& gcFactory, nobUsual* const building)
    : iwFlat(CGI_BUILDING + MapBase::CreateGUIID(building->GetPos()), IngameWindow::posAtMouse,
             Extent(building->GetBuildingType() == BuildingType::Shipyard ? SHIPYARD_WIDTH : WIDTH,
                    HEADER_HEIGHT + MIN_ROWS * ROW_HEIGHT + BUTTON_HEIGHT + 3u * MARGIN),
             civ::getBuildingTitle(building->GetBuildingType())),
      gwv_(gwv), gcFactory_(gcFactory), building_(building), type_(building->GetBuildingType()),
      guide_(getWareGuide(gwv.GetWorld())), shownInputs_(getShownInputs(*building))
{
    // Höhe nach der Gruppe mit den meisten Produkten, damit das Fenster beim Wechsel der Gruppe gleich bleibt
    UpdateRows();
    const auto numNow = static_cast<unsigned>(getProducts(*building_, building_->GetNextRecipe()).size());
    unsigned maxProducts = numNow;
    for(unsigned recipe = 0; recipe < building_->GetNumRecipes(); ++recipe)
        maxProducts = std::max(maxProducts, static_cast<unsigned>(getProducts(*building_, recipe).size()));
    // Alles auf einmal, solange der Bildschirm reicht
    constexpr unsigned otherHeight = HEADER_HEIGHT + BUTTON_HEIGHT + 3u * MARGIN + FRAME_HEIGHT;
    const unsigned screenHeight = VIDEODRIVER.GetRenderSize().y;
    const unsigned maxRows = std::max(MIN_ROWS, (screenHeight - std::min(screenHeight, otherHeight)) / ROW_HEIGHT);
    const unsigned numRows = std::clamp(static_cast<unsigned>(rows_.size()) + maxProducts - numNow, MIN_ROWS, maxRows);
    const unsigned listHeight = numRows * ROW_HEIGHT;
    const unsigned width = GetIwSize().x;
    AddRowList(ID_List, DrawPoint(0, 0), Extent(width - 2u * MARGIN, listHeight), ROW_HEIGHT)
      ->SetNumRows(static_cast<unsigned>(rows_.size()));
    const auto addButton = [&](const unsigned id, const std::string& text, const std::string& tooltip) {
        AddFlatButton(id, DrawPoint(0, 0), Extent(50, BUTTON_HEIGHT), text, tooltip);
    };
    addButton(ID_Details, _("Details"), _("Costs, inputs, outputs, tools and duration"));
    addButton(ID_Production, "", _("Stop or continue the production"));
    addButton(ID_GoTo, _("Go to"), _("Go to place"));
    addButton(ID_Next, _("Next"), _("Go to next building of same type"));
    if(type_ == BuildingType::Shipyard)
        addButton(ID_ShipMode, "", _("What it builds: boats or ships"));
    addButton(ID_Demolish, _("Demolish"), _("Demolish house"));
    UpdateButtons();
    SetAutoSize(Extent(width, HEADER_HEIGHT + listHeight + BUTTON_HEIGHT + 3u * MARGIN));
    MoveNextToMouse();
}

void iwWorkplace::Layout(const Extent& size)
{
    const int buttonY = static_cast<int>(size.y) - static_cast<int>(MARGIN + BUTTON_HEIGHT);
    constexpr int listY = MARGIN + HEADER_HEIGHT;
    Place(ID_List, DrawPoint(MARGIN, listY),
          Extent(size.x - 2u * MARGIN, static_cast<unsigned>(std::max(0, buttonY - static_cast<int>(MARGIN) - listY))));
    int x = MARGIN;
    const auto placeButton = [&](const unsigned id, const unsigned width) {
        Place(id, DrawPoint(x, buttonY), Extent(width, BUTTON_HEIGHT));
        x += static_cast<int>(width) + 4;
    };
    placeButton(ID_Details, 60);
    placeButton(ID_Production, 48);
    placeButton(ID_GoTo, 52);
    placeButton(ID_Next, 46);
    if(type_ == BuildingType::Shipyard)
        placeButton(ID_ShipMode, 60);
    x = static_cast<int>(size.x - MARGIN) - 78;
    placeButton(ID_Demolish, 78);
    // Ein Aussichtsturm stellt nichts her
    if(type_ == BuildingType::LookoutTower)
        Hide(ID_Production);
}

void iwWorkplace::UpdateButtons()
{
    GetCtrl<ctrlFlatButton>(ID_Production)->SetText(building_->IsProductionDisabledVirtual() ? _("Start") : _("Stop"));
    if(auto* button = GetCtrl<ctrlFlatButton>(ID_ShipMode))
    {
        button->SetText(static_cast<const nobShipYard*>(building_)->GetMode() == nobShipYard::Mode::Boats ? _("Boats") :
                                                                                                            _("Ships"));
    }
}

void iwWorkplace::AddRow(const RowType type, const std::string& text, const unsigned color)
{
    Row row{};
    row.type = type;
    row.text = text;
    row.color = color;
    rows_.push_back(std::move(row));
}

void iwWorkplace::AddInputs()
{
    // Ein Hof wählt seine Tierart erst, wenn er seine ersten Tiere bekommt
    if(const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(type_); work && work->HasSeveralBreeds())
        shownInputs_ = getShownInputs(*building_);
    if(shownInputs_.empty())
        return;
    AddRow(RowType::Heading, _("Inputs"), flat::TEXT_HEAD);
    for(const unsigned input : shownInputs_)
    {
        const InputSlot& slot = BLD_WORK_DESC[type_].inputs[input];
        const std::vector<uint8_t>& counts = building_->GetInputCounts(input);
        const unsigned number = building_->GetNumWares(input);
        const std::string title = guide_->GetGroupTitle(slot.wares);
        // Eingänge, die nur andere Gruppen brauchen, abgedunkelt
        const bool isUsedNow = slot.IsUsedBy(building_->GetNextRecipe());
        AddRow(RowType::Input, title, isUsedNow ? flat::TEXT : flat::TEXT_DIM);
        Row& row = rows_.back();
        row.good = slot.wares.front();
        row.isDim = number == 0;
        // Was davon da ist. Von mehreren Waren zeigt das Symbol die mit dem größten Bestand
        std::string content;
        unsigned most = 0;
        for(unsigned i = 0; i < counts.size() && i < slot.wares.size(); ++i)
        {
            if(counts[i] == 0)
                continue;
            content +=
              "\n" + helpers::toString(static_cast<unsigned>(counts[i])) + " " + civ::getWareTitle(slot.wares[i]);
            if(counts[i] > most)
            {
                most = counts[i];
                row.good = slot.wares[i];
            }
        }
        row.barPart = number;
        row.barWhole = slot.storage;
        row.barColor = getFillColor(number, slot.storage);
        row.barText = helpers::toString(number) + "/" + helpers::toString(static_cast<unsigned>(slot.storage));
        if(slot.breeding)
            row.note = _("breeding animals");
        else if(slot.fertilizer)
            row.note = _("fertilizer");
        else if(slot.surplusOnly)
            row.note = _("surplus only");
        else
            row.note = civ::formatHundredths(building_->GetInputAmount(input)) + _("/step");
        row.tooltip =
          title + content + "\n" + civ::formatHundredths(building_->GetInputAmount(input)) + " " + _("per work step");
        if(slot.breeding || slot.fertilizer || slot.surplusOnly)
            row.tooltip = title + content + "\n" + row.note;
        if(slot.breeding)
            AddBreed(row, slot.breed);
        if(slot.graze)
            row.tooltip += "\n" + std::string(_("Only what the herd does not find on the pasture"));
        if(const std::optional<unsigned> plant = getPlantOfSeeds(*building_, input))
            AddGrowth(row, *plant);
        if(!isUsedNow)
            row.tooltip += "\n" + std::string(_("Not needed for what it makes now"));
        if(const unsigned ordered = building_->GetNumOrderedWares(input))
            row.tooltip += "\n" + std::string(_("On the way:")) + " " + helpers::toString(ordered);
        if(slot.wares.size() > 1u)
        {
            constexpr unsigned MAX_NAMES = 12;
            std::string names;
            for(unsigned i = 0; i < slot.wares.size() && i < MAX_NAMES; ++i)
                names += (i ? ", " : "") + civ::getWareTitle(slot.wares[i]);
            row.tooltip +=
              "\n" + std::string(_("Any of:")) + " " + names + (slot.wares.size() > MAX_NAMES ? ", ..." : "");
        }
    }
}

void iwWorkplace::AddBreed(Row& row, const unsigned breedIdx) const
{
    const civ::Capture& capture = *civ::getActiveContent().GetLuaWork(type_)->capture;
    const civ::Breed& breed = capture.breeds[breedIdx];
    const GameWorldBase& world = gwv_.GetWorld();
    const unsigned yield = civ::getActiveContent().GetAnimalYield(breed.care, world.GetClimate(), building_->GetPos());
    row.tooltip += "\n" + std::string(_("Yield in this climate:")) + " " + helpers::toString(yield) + "%";
    if(yield < 100u)
        row.note += ", " + helpers::toString(yield) + "%";
    if(capture.grazeRadius > 0 && !breed.care.grazes.empty())
    {
        row.tooltip += "\n" + std::string(_("Pastures in range:")) + " "
                       + helpers::toString(civ::countPastures(world, building_->GetPos(), capture.grazeRadius, breed));
    }
}

void iwWorkplace::AddGrowth(Row& row, const unsigned plant) const
{
    const unsigned growth = building_->GetPlantGrowth(plant);
    row.note = std::string(_("growth")) + " " + helpers::toString(growth) + "%";
    row.tooltip += "\n" + std::string(_("Growth here:")) + " " + helpers::toString(growth) + "%, " + _("yield") + " "
                   + helpers::toString(civ::getHarvestAt(*building_, plant)) + "%";
    const GamePlayer& owner = gwv_.GetWorld().GetPlayer(building_->GetPlayer());
    if(const unsigned best = civ::findBestPlantGrowth(owner, type_, plant); best > growth)
    {
        row.tooltip += "\n" + std::string(_("It grows better at another building of this type:")) + " "
                       + helpers::toString(best) + "%";
    }
}

void iwWorkplace::AddProducts()
{
    const unsigned recipe = building_->GetNextRecipe();
    const unsigned numRecipes = building_->GetNumRecipes();
    const std::vector<const civ::RecipeProduct*> products = getProducts(*building_, recipe);
    if(!products.empty())
    {
        std::string heading = _("Makes now");
        if(numRecipes > 1u)
            heading +=
              " (" + helpers::toString(recipe + 1u) + " " + _("of") + " " + helpers::toString(numRecipes) + ")";
        AddRow(RowType::Heading, heading, flat::TEXT_HEAD);
        const GamePlayer& owner = gwv_.GetWorld().GetPlayer(building_->GetPlayer());
        for(const civ::RecipeProduct* product : products)
        {
            const bool isUnlocked = civ::isProductUnlocked(owner, product->technology);
            const GoodType good = getProductNow(gwv_.GetWorld(), *building_, *product);
            AddRow(RowType::Product, civ::getWareTitle(good), isUnlocked ? flat::TEXT : flat::TEXT_DIM);
            rows_.back().good = good;
            rows_.back().isDim = !isUnlocked;
            if(!isUnlocked)
                rows_.back().note = _("needs research");
        }
        return;
    }
    // Ohne Gruppen: alles, was es herstellen kann. Viele Waren (Stämme, Häute) in einer Zeile
    std::vector<civ::GuideAmount> outputs;
    for(const civ::GuideRecipe& guideRecipe : guide_->GetBuilding(type_).recipes)
    {
        for(const civ::GuideAmount& output : guideRecipe.outputs)
        {
            if(!helpers::contains_if(outputs,
                                     [&](const civ::GuideAmount& other) { return other.title == output.title; }))
                outputs.push_back(output);
        }
    }
    if(outputs.empty())
        return;
    AddRow(RowType::Heading, _("Makes"), flat::TEXT_HEAD);
    constexpr unsigned MAX_LINES = 4;
    if(outputs.size() <= MAX_LINES)
    {
        for(const civ::GuideAmount& output : outputs)
        {
            AddRow(RowType::Product, output.title, flat::TEXT);
            if(!output.wares.empty())
                rows_.back().good = output.wares.front();
        }
        return;
    }
    std::string names;
    for(const civ::GuideAmount& output : outputs)
        names += (names.empty() ? "" : ", ") + output.title;
    AddRow(RowType::Text, names, flat::TEXT);
    rows_.back().tooltip = names;
}

void iwWorkplace::AddRecentWares()
{
    using WareFlow = WorkTimeMeasure::WareFlow;
    const unsigned age = gwv_.GetWorld().GetEvMgr().GetCurrentGF() - building_->GetFinishedGF();
    const unsigned minutes = std::clamp(age / EconomyStatistics::GetGFsPerMinute(), 1u, WorkTimeMeasure::NUM_MINUTES);
    // Unten rechts kann eine Bildlaufleiste stehen
    const unsigned textWidth = GetIwSize().x - 2u * MARGIN - 28u;
    std::vector<Row> rows;
    const auto add = [&](const WareFlow flow, const std::string& title, const bool showNothing,
                         const std::string& tooltip) {
        const auto wares = building_->GetRecentWares(flow);
        if(wares.empty() && !showNothing)
            return;
        std::string text = title;
        Row row{};
        row.type = RowType::Text;
        row.color = wares.empty() ? flat::TEXT_DIM : flat::TEXT;
        row.tooltip = tooltip;
        for(const auto& [good, count] : wares)
        {
            const std::string ware = civ::getWareTitle(good) + " " + helpers::toString(count);
            text += (&good == &wares.front().first ? " " : ", ") + ware;
            row.tooltip += "\n" + ware;
        }
        if(wares.empty())
            text += std::string(" ") + _("nothing");
        for(const std::string& line : flat::wrapText(text, textWidth))
        {
            row.text = line;
            rows.push_back(row);
        }
    };
    const bool usesWares = !BLD_WORK_DESC[type_].inputs.empty() || !building_->GetToolSlots().empty();
    const bool makesWares = !civ::getBuildingProducts(gwv_.GetWorld(), type_).products.empty();
    add(WareFlow::Used, _("Used:"), usesWares,
        _("Inputs, fertilizer, feed and fuel. Tools and transport gear count when they are worn out"));
    add(WareFlow::Made, _("Made:"), makesWares, _("Wares carried out of the building"));
    add(WareFlow::Residents, _("Residents used:"), false, _("What the people living here fetched for their needs"));
    if(rows.empty())
        return;
    AddRow(RowType::Heading, std::string(_("Last")) + " " + helpers::toString(minutes) + " " + _("min"),
           flat::TEXT_HEAD);
    rows_.insert(rows_.end(), rows.begin(), rows.end());
}

void iwWorkplace::AddTools()
{
    const std::vector<nobUsual::ToolSlot>& slots = building_->GetToolSlots();
    if(slots.empty())
        return;
    const civ::Content& content = civ::getActiveContent();
    const civ::BuildingTools& toolsDesc = content.GetBuildingTools(type_);
    const std::vector<civ::GuideTool>& guideTools = guide_->GetBuilding(type_).tools;
    const std::vector<bool> isReady = building_->GetReadyToolSlots();
    civ::ToolChooser chooser(gwv_.GetWorld().GetPlayer(building_->GetPlayer()));
    AddRow(RowType::Heading, _("Tools"), flat::TEXT_HEAD);
    for(unsigned i = 0; i < slots.size() && i < toolsDesc.slots.size(); ++i)
    {
        const nobUsual::ToolSlot& slot = slots[i];
        const bool hasTool = slot.tool != GoodType::Nothing;
        const std::string place = i < guideTools.size() ? guideTools[i].title : "";
        AddRow(RowType::Tool, hasTool ? civ::getWareTitle(slot.tool) : place, hasTool ? flat::TEXT : flat::TEXT_DIM);
        Row& row = rows_.back();
        row.good = hasTool ? slot.tool : toolsDesc.slots[i].wares.front();
        row.isDim = !hasTool;
        row.tooltip = place;
        for(const GoodType good : toolsDesc.slots[i].wares)
            row.tooltip += "\n" + civ::getWareTitle(good);
        // Welches Werkzeug der Platz als nächstes will (T119)
        const GoodType best = chooser.Choose(*building_, i);
        row.tooltip +=
          "\n\n"
          + (best == GoodType::Nothing ? std::string(_("None earns more than it costs now")) :
                                         std::string(_("Earns the most now:")) + " " + civ::getWareTitle(best));
        if(hasTool)
        {
            const civ::ToolInfo* info = content.GetTool(slot.tool);
            row.barWhole = info ? std::max(1u, static_cast<unsigned>(info->durability)) : 1u;
            row.barPart = std::min<unsigned>(slot.stepsLeft, row.barWhole);
            row.barColor = getFillColor(row.barPart, row.barWhole);
            row.barText = helpers::toString(row.barPart * 100u / row.barWhole) + "%";
        }
        if(hasTool && !isReady[i])
            row.note = _("no fuel");
        else if(slot.spare != GoodType::Nothing)
            row.note = _("spare tool here");
        else if(slot.ordered)
            row.note = _("on the way");
        else if(!hasTool)
            row.note = best == GoodType::Nothing ? _("none pays off") : _("missing");
    }
}

void iwWorkplace::AddMedia()
{
    AddRow(RowType::Heading,
           std::string(_("Knowledge media")) + " (" + helpers::toString(building_->GetNumLibraryMedia()) + "/"
             + helpers::toString(building_->GetLibraryCapacity()) + ")",
           flat::TEXT_HEAD);
    for(const auto& [medium, number] : building_->GetLibraryMedia())
    {
        if(number == 0)
            continue;
        AddRow(RowType::Medium, civ::getWareTitle(medium), flat::TEXT);
        rows_.back().good = medium;
        rows_.back().note = helpers::toString(number);
    }
}

void iwWorkplace::AddPorters()
{
    if(BLD_WORK_DESC[type_].inputs.empty() && building_->GetToolSlots().empty() && !building_->IsLibrary())
        return;
    AddRow(RowType::Heading, _("Fetching wares"), flat::TEXT_HEAD);
    const unsigned places = civ::getNumPorterPlaces(gwv_.GetWorld(), type_);
    const PorterCrew& crew = *building_->GetPorterCrew();
    if(places == 0 && crew.GetNumHired() == 0)
    {
        AddRow(RowType::Text, _("The worker fetches everything himself"), flat::TEXT);
        rows_.back().tooltip = _("This building needs so few wares that it has no places for porters");
    } else
    {
        std::string text =
          std::string(_("Porters")) + " " + helpers::toString(crew.GetNumHired()) + "/" + helpers::toString(places);
        const auto numOut = static_cast<unsigned>(
          std::count_if(crew.GetPorters().begin(), crew.GetPorters().end(),
                        [](const nofPorter* porter) { return porter->GetState() == nofPorter::State::OnTrip; }));
        if(numOut > 0)
            text += ", " + helpers::toString(numOut) + " " + _("on the way");
        if(const unsigned help = building_->GetAverageHelpSpeed())
            text += ", +" + helpers::toString(help) + "% " + _("speed");
        AddRow(RowType::Text, text, flat::TEXT);
        rows_.back().tooltip =
          _("Porters fetch the wares of this building. The first one is hired when fetching costs too much working "
            "time. A porter who is in the building when a work step begins helps and makes it faster");
    }
    AddGear();
    AddFuel();
}

void iwWorkplace::AddGear()
{
    const unsigned places = building_->GetNumGearPlaces();
    const PorterCrew& crew = *building_->GetPorterCrew();
    const std::vector<GearItem> gear = crew.GetAllGear();
    if(places == 0 && gear.empty())
        return;
    const civ::Content& content = civ::getActiveContent();
    const unsigned hands = content.GetTransport().capacity;
    AddRow(RowType::Text,
           std::string(_("Transport gear")) + " " + helpers::toString(gear.size()) + "/" + helpers::toString(places),
           flat::TEXT);
    rows_.back().tooltip = _("With transport gear a person carries more at once. It is used when the load does not fit "
                             "in two hands, and every "
                             "node walked with it wears it out. One place for the worker and one for each porter");
    const auto describe = [&](const GoodType good) {
        const civ::TransportGear* info = content.GetTransportGear(good);
        if(!info)
            return civ::getWareTitle(good);
        std::string text = civ::getWareTitle(good) + ": " + _("a person carries") + " ";
        for(const civ::GearMode& mode : info->modes)
        {
            if(&mode != &info->modes.front())
                text += ", ";
            text += civ::formatHundredths(hands + mode.capacity);
            // Der Wagen ist das, was zum Futter dazukommt
            if(mode.pulls && !mode.fuels.empty())
                text += " " + std::string(_("with")) + " "
                        + guide_->GetGroupTitle(content.GetFuelKinds()[mode.fuels.back().kind]);
            if(mode.speed != 100u)
                text += " " + std::string(_("at")) + " " + helpers::toString(mode.speed) + "% " + _("speed");
        }
        return text + " " + _("instead of") + " " + civ::formatHundredths(hands);
    };
    for(const GearItem& item : gear)
    {
        const civ::TransportGear* info = content.GetTransportGear(item.ware);
        AddRow(RowType::Tool, civ::getWareTitle(item.ware), flat::TEXT);
        Row& row = rows_.back();
        row.good = item.ware;
        row.tooltip = describe(item.ware);
        row.barWhole = info ? std::max(1u, info->durability) : 1u;
        row.barPart = std::min(item.nodesLeft, row.barWhole);
        row.barColor = getFillColor(row.barPart, row.barWhole);
        row.barText = helpers::toString(row.barPart * 100u / row.barWhole) + "%";
    }
    for(const Ware* ware : crew.GetOrderedGear())
    {
        AddRow(RowType::Tool, civ::getWareTitle(ware->type), flat::TEXT_DIM);
        Row& row = rows_.back();
        row.good = ware->type;
        row.isDim = true;
        row.tooltip = describe(ware->type);
        row.note = _("on the way");
    }
    // Was den Leuten fehlt, die schon da sind: am liebsten das erste der nützlichen
    const std::vector<GoodType> useful = building_->GetUsableGear();
    for(unsigned i = building_->GetNumMissingGear(); i > 0 && !useful.empty(); --i)
    {
        AddRow(RowType::Tool, civ::getWareTitle(useful.front()), flat::TEXT_DIM);
        Row& row = rows_.back();
        row.good = useful.front();
        row.isDim = true;
        for(const GoodType good : useful)
            row.tooltip += (row.tooltip.empty() ? "" : "\n") + describe(good);
        row.note = _("missing");
    }
}

void iwWorkplace::AddFuel()
{
    const civ::Content& content = civ::getActiveContent();
    const PorterCrew& crew = *building_->GetPorterCrew();
    for(const nobUsual::FuelNeed& need : building_->GetFuelNeeds())
    {
        const std::vector<GoodType>& wares = content.GetFuelKinds()[need.kind];
        const std::string title = guide_->GetGroupTitle(wares);
        // Vorrat in Zehnteln einer Ware
        const unsigned tenths = crew.GetFuel().GetParts(need.kind) / (civ::Fuel::WARE_PARTS / 10u);
        AddRow(RowType::Tool, title, flat::TEXT);
        Row& row = rows_.back();
        row.good = wares.front();
        row.barWhole = need.places * 10u;
        row.barPart = std::min(tenths, row.barWhole);
        row.barColor = getFillColor(row.barPart, row.barWhole);
        row.barText = civ::formatHundredths(tenths * 10) + "/" + helpers::toString(need.places);
        row.note = _("feed or fuel");
        std::vector<GoodType> users;
        const auto addUser = [&](const GoodType good, const civ::Fuel& fuel, const std::string& unit) {
            if(!fuel.IsNeeded() || fuel.kind != need.kind || helpers::contains(users, good))
                return;
            users.push_back(good);
            row.tooltip += (row.tooltip.empty() ? "" : "\n") + civ::getWareTitle(good) + ": "
                           + civ::formatHundredths(fuel.amount) + " " + title + " " + _("per") + " "
                           + helpers::toString(fuel.per) + " " + unit;
        };
        for(const GearItem& item : crew.GetAllGear())
        {
            for(const civ::TransportGear::FuelUse& use : content.GetTransportGear(item.ware)->GetFuels())
                addUser(item.ware, use.fuel, _("nodes"));
        }
        for(const nobUsual::ToolSlot& slot : building_->GetToolSlots())
        {
            if(const civ::ToolInfo* info = content.GetTool(slot.tool))
                addUser(slot.tool, info->fuel, _("work steps"));
        }
        if(const std::size_t ordered = crew.GetFuel().GetOrdered(need.kind).size())
            row.tooltip += "\n" + std::string(_("On the way:")) + " " + helpers::toString(ordered);
    }
}

void iwWorkplace::AddResidents()
{
    for(DwellingRow& entry : getDwellingRows(gwv_.GetWorld(), *building_))
    {
        AddRow(entry.isHeading     ? RowType::Heading :
               entry.barWhole == 0 ? RowType::Text :
                                     RowType::Resident,
               entry.text, entry.color);
        Row& row = rows_.back();
        row.good = entry.good;
        row.barPart = entry.barPart;
        row.barWhole = entry.barWhole;
        row.barColor = entry.barColor;
        row.barText = std::move(entry.barText);
        row.note = std::move(entry.note);
        row.tooltip = std::move(entry.tooltip);
    }
}

void iwWorkplace::AddLostTime()
{
    const WorkTimeMeasure::Totals totals = building_->GetWorkTotals();
    if(totals.targetGFs == 0)
        return;
    using Failure = WorkTimeMeasure::Failure;
    std::vector<Row> rows;
    const auto add = [&](const std::string& title, const uint32_t gfs, const std::string& note,
                         const std::string& tooltip) {
        const auto percent =
          static_cast<unsigned>((static_cast<uint64_t>(gfs) * 100u + totals.targetGFs / 2u) / totals.targetGFs);
        if(percent == 0)
            return;
        Row row{};
        row.type = RowType::Text;
        row.text = title + " " + helpers::toString(percent) + "%" + (note.empty() ? "" : ", " + note);
        row.color = percent >= 20u ? flat::WARN : flat::TEXT;
        row.tooltip = tooltip;
        rows.push_back(row);
    };
    unsigned numFailed = 0;
    std::string reasons = _("The worker came back without a ware. His time does not count as productive");
    const std::array<std::pair<Failure, std::string>, WorkTimeMeasure::NUM_FAILURES> names = {
      {{Failure::NothingCaught, _("caught or found nothing")},
       {Failure::TargetGone, _("the target was gone")},
       {Failure::WayBlocked, _("the way was blocked")}}};
    for(const auto& [reason, name] : names)
    {
        const unsigned count = totals.failures[static_cast<unsigned>(reason)];
        numFailed += count;
        if(count > 0)
            reasons += "\n" + helpers::toString(count) + "x " + name;
    }
    add(_("In vain"), totals.vainGFs,
        helpers::toString(numFailed) + " " + _("of") + " " + helpers::toString(std::max(totals.trips, numFailed)) + " "
          + _("trips"),
        reasons);
    add(_("Wares missing"), totals.inputWaitGFs, "", _("The building waited for inputs that nobody was fetching"));
    add(_("Fetching wares"), totals.fetchGFs, "",
        _("Time in which the building could not work because its wares or tools were being fetched"));
    add(_("Flag full"), totals.flagFullGFs, "", _("The worker could not put down his ware"));
    const uint32_t known = totals.workedGFs + totals.inputWaitGFs + totals.fetchGFs + totals.flagFullGFs;
    if(totals.breakGFs > 0)
    {
        // Gehört nicht zur Soll-Arbeitszeit: Anteil an der ganzen Zeit
        const unsigned percent = totals.breakGFs * 100u / (totals.targetGFs + totals.breakGFs);
        Row row{};
        row.type = RowType::Text;
        row.text = std::string(_("At home")) + " " + helpers::toString(percent) + "%";
        row.color = percent >= 30u ? flat::WARN : flat::TEXT;
        row.tooltip =
          _("Share of the whole time in which the worker rested at home, fetched wares for his household or walked "
            "there and back. It does not lower the productivity. A home closer to the workplace makes it shorter");
        rows.push_back(row);
    }
    add(_("Nothing to do"), totals.targetGFs - std::min(known, totals.targetGFs), "",
        _("Nothing ready in range, no free place or no tool"));
    if(rows.empty())
        return;
    AddRow(RowType::Heading, _("Lost working time"), flat::TEXT_HEAD);
    rows_.insert(rows_.end(), rows.begin(), rows.end());
}

bool iwWorkplace::IsPausedForLoss() const
{
    for(unsigned recipe = 0; recipe < building_->GetNumRecipes(); ++recipe)
    {
        if(civ::isMakingLoss(gwv_.GetWorld(), building_->GetPlayer(), type_, recipe))
            return true;
    }
    return false;
}

void iwWorkplace::AddPauseReason()
{
    // Ohne diese Zeile sah ein angehaltenes Gebäude aus wie eins, das arbeitet und nichts herstellt (Nutzer,
    // 2026-12-28)
    const GamePlayer& owner = gwv_.GetWorld().GetPlayer(building_->GetPlayer());
    const civ::WareDistribution& distribution = owner.GetWareDistribution();
    const civ::BuildingProducts& products = civ::getBuildingProducts(gwv_.GetWorld(), type_);
    std::vector<GoodType> enough;
    bool savesInputs = false, isManual = false, isNotNeeded = false;
    const bool isLoss = IsPausedForLoss();
    for(unsigned i = 0; i < products.products.size(); ++i)
    {
        const GoodType good = products.products[i];
        if(!products.IsUnlocked(owner, i) || products.IsOnlyReturned(good) || products.IsOnlyOwnSeed(good)
           || products.IsOnlySideProduct(good))
            continue;
        switch(distribution.GetState(good))
        {
            case civ::WareDistState::Surplus: enough.push_back(good); break;
            case civ::WareDistState::SavesInputs: savesInputs = true; break;
            case civ::WareDistState::NotNeeded: isNotNeeded = true; break;
            case civ::WareDistState::Paused: isManual = true; break;
            default: break;
        }
    }
    std::string text = std::string(_("Paused:")) + " ";
    std::string tooltip =
      _("This building stopped by itself because nobody needs more of its wares. It goes on as soon "
        "as somebody does");
    if(!enough.empty())
    {
        constexpr unsigned MAX_NAMES = 2;
        text += _("enough");
        for(unsigned i = 0; i < enough.size() && i < MAX_NAMES; ++i)
            text += (i == 0 ? " " : ", ") + civ::getWareTitle(enough[i]);
        if(enough.size() > MAX_NAMES)
            text += " ...";
        for(const GoodType good : enough)
        {
            tooltip += "\n" + civ::getWareTitle(good) + ": " + helpers::toString(owner.GetInventory()[good]) + " "
                       + _("in stock");
        }
    } else if(isManual)
    {
        text += _("stopped by you");
        tooltip = _("You stopped its wares in the window \"Ware distribution\"");
    } else if(isNotNeeded)
    {
        text += _("nobody needs its tools");
        tooltip = _("It makes a tool only when it earns a building or a porter more than it costs, and more than any "
                    "other tool for this place. Tools that wear out in the next 10 minutes count, too");
    } else if(savesInputs)
    {
        text += _("saves its inputs");
        tooltip = _("Nobody needs its wares right now, and other buildings need the same inputs");
    } else if(isLoss)
    {
        text += _("costs more than it earns");
        tooltip = _("For the last 10 minutes its wares were worth less than the wares it uses, the work and the way to "
                    "the warehouse. It goes on as soon as this changes. To keep it running, order one of its wares in "
                    "the window \"Ware distribution\"");
    } else
        text += _("its wares are not needed");
    AddRow(RowType::Text, text, flat::WARN);
    rows_.back().tooltip = tooltip;
}

void iwWorkplace::UpdateRows()
{
    rows_.clear();
    if(!building_->HasAnySourceHere())
        AddRow(RowType::Text, _("Nothing in range to work with"), flat::BAD);
    if(building_->IsPausedByDistribution())
        AddPauseReason();
    if(building_->IsLibrary())
        AddMedia();
    else
    {
        AddInputs();
        AddProducts();
        AddLostTime();
        AddRecentWares();
        AddTools();
    }
    AddPorters();
    AddResidents();
    if(auto* list = GetCtrl<ctrlRowList>(ID_List))
        list->SetNumRows(static_cast<unsigned>(rows_.size()));
}

std::vector<std::string> iwWorkplace::GetTexts() const
{
    std::vector<std::string> result;
    for(const Row& row : rows_)
        result.push_back(row.text + (row.barText.empty() ? "" : " " + row.barText)
                         + (row.note.empty() ? "" : " " + row.note));
    return result;
}

void iwWorkplace::Msg_PaintBefore()
{
    iwFlat::Msg_PaintBefore();
    UpdateRows();
    UpdateButtons();
}

void iwWorkplace::DrawContent()
{
    const DrawPoint pos = GetContentPos(DrawPoint(MARGIN, MARGIN));
    const Rect picture(pos, Extent(PICTURE_WIDTH, HEADER_HEIGHT - 6u));
    flat::drawBox(picture, flat::PANEL_DARK);
    flat::drawTexture(&building_->GetBuildingImage(), Rect(pos + DrawPoint(3, 3), picture.getSize() - Extent(6, 6)));

    const DrawPoint textPos = pos + DrawPoint(PICTURE_WIDTH + 8, 0);
    const unsigned textWidth = GetIwSize().x - 2u * MARGIN - PICTURE_WIDTH - 8u;
    const auto job = BLD_WORK_DESC[type_].job;
    const bool hasWorker = building_->HasWorker();
    std::string state;
    unsigned color = flat::TEXT;
    if(building_->IsStaffReleased() && building_->IsProductionStopped())
    {
        // Seine Leute sind weg, weil es angehalten ist (T100). Warum es angehalten ist, steht in der Liste
        state = building_->IsProductionDisabledVirtual() ? _("Stopped, its settlers do other work") :
                                                           _("Paused, its settlers do other work");
        color = flat::WARN;
    } else if(!hasWorker)
    {
        state = std::string(_("Waits for its worker")) + (job ? ": " + civ::splitName(_(JOB_NAMES[*job])) : "");
        color = flat::BAD;
    } else if(building_->IsProductionDisabledVirtual())
    {
        state = _("Stopped by you");
        color = flat::WARN;
    } else if(building_->IsPausedByDistribution())
    {
        // Verlust nur, wenn nicht ohnehin genug davon da ist
        state = IsPausedForLoss() ? _("Paused, costs more than it earns") : _("Paused, nobody needs more");
        color = flat::WARN;
    } else if(job)
    {
        state = std::string(_("Worker:")) + " " + civ::splitName(_(JOB_NAMES[*job]));
        if(building_->GetFetchingCraftsman())
            state += std::string(" (") + _("fetches wares") + ")";
        else if(building_->GetWorker() && building_->GetWorker()->GetState() == nofBuildingWorker::State::OnBreak)
            state += std::string(" (") + _("at home") + ")";
    }
    flat::drawText(Rect(textPos, Extent(textWidth, 18)), state, color);

    const bool hasProductivity =
      type_ != BuildingType::Catapult && type_ != BuildingType::LookoutTower && !building_->IsLibrary();
    if(!hasProductivity)
        return;
    const unsigned productivity = *building_->GetProductivityPointer();
    // Angehalten: Der Wert gilt für die Zeit davor. Nach 10 Minuten gibt es keinen mehr
    const bool isStopped = building_->IsProductionStopped();
    std::string productivityText = std::string(_("Productivity")) + " " + helpers::toString(productivity) + "%";
    if(isStopped)
    {
        // Kürzer als "Productivity ...", sonst passt es nicht in den Balken
        productivityText = building_->GetWorkTotals().targetGFs > 0 ?
                             helpers::toString(productivity) + "% " + _("before the pause") :
                             std::string(_("Paused for the last 10 min"));
    }
    flat::drawBar(Rect(textPos + DrawPoint(0, 19), Extent(textWidth, 17)), productivity, 100,
                  isStopped ? flat::LINE : getFillColor(productivity, 100), productivityText);
    // Während eines Arbeitsschritts der Ertrag für sein Produkt, sonst für alle
    const unsigned speed = building_->GetWorkSpeed();
    const unsigned output = building_->GetOutputRatio(building_->GetChosenProduct());
    std::string text = std::string(_("Speed")) + " " + helpers::toString(speed) + "%, " + _("output") + " x"
                       + civ::formatHundredths(output);
    // Wie zufrieden der Arbeiter in seinem Zuhause ist, macht ihn schneller oder langsamer
    if(hasWorker && civ::usesPopulation(gwv_.GetWorld()))
        text += std::string(", ") + _("satisfaction") + " x" + civ::formatHundredths(building_->GetSatisfactionSpeed());
    flat::drawText(Rect(textPos + DrawPoint(0, 38), Extent(textWidth, 17)), text,
                   speed == 0 || output == 0 ? flat::BAD : flat::TEXT_DIM);
}

void iwWorkplace::DrawRow(const unsigned /*listId*/, const unsigned row, const Rect& area,
                          const std::optional<DrawPoint>& mousePos)
{
    if(row >= rows_.size())
        return;
    const Row& entry = rows_[row];
    if(entry.type == RowType::Heading)
    {
        DrawHeading(area, entry.text);
        return;
    }
    const bool isLink = entry.good != GoodType::Nothing;
    DrawRectangle(area, isLink && mousePos ? flat::HOVER : (row % 2 ? flat::ROW_ALT : flat::ROW));
    const DrawPoint pos = area.getOrigin();
    const Extent size = area.getSize();
    if(entry.type == RowType::Text)
    {
        flat::drawText(Rect(pos + DrawPoint(6, 0), Extent(size.x - 12u, size.y)), entry.text, entry.color);
        return;
    }
    // Breiter gezogen: Name, Balken und Bemerkung teilen sich den Platz
    const int extra = std::max(0, static_cast<int>(size.x) - static_cast<int>(WIDTH - 2u * MARGIN));
    constexpr int nameX = 27;
    const int barX = 184 + extra * 2 / 5, noteX = 262 + extra * 3 / 5;
    flat::drawWare(entry.good, Rect(pos + DrawPoint(3, 1), Extent(21, size.y - 2u)), entry.isDim);
    const unsigned nameWidth = static_cast<unsigned>((entry.barWhole > 0 ? barX : noteX) - nameX - 4);
    flat::drawText(Rect(pos + DrawPoint(nameX, 0), Extent(nameWidth, size.y)), entry.text, entry.color);
    if(entry.barWhole > 0)
    {
        flat::drawBar(Rect(pos + DrawPoint(barX, 1), Extent(noteX - barX - 6, size.y - 2u)), entry.barPart,
                      entry.barWhole, entry.barColor, entry.barText);
    }
    flat::drawText(Rect(pos + DrawPoint(noteX, 0), Extent(size.x - noteX - 6u, size.y)), entry.note, flat::TEXT_DIM,
                   NormalFont, FontStyle::AlignH::RIGHT);
}

void iwWorkplace::ClickRow(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/, const bool isDrag)
{
    if(!isDrag && row < rows_.size() && rows_[row].good != GoodType::Nothing)
        iwGuide::Open(gwv_.GetViewer(), rows_[row].good);
}

std::string iwWorkplace::GetRowTooltip(const unsigned /*listId*/, const unsigned row, const DrawPoint& /*pos*/)
{
    if(row >= rows_.size() || rows_[row].type == RowType::Heading)
        return "";
    return rows_[row].tooltip.empty() ? rows_[row].text : rows_[row].tooltip;
}

void iwWorkplace::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_Details: showBuildingHelp(gwv_.GetViewer(), type_); break;
        case ID_Production:
            if(gcFactory_.SetProductionEnabled(building_->GetPos(), building_->IsProductionDisabledVirtual()))
                building_->ToggleProductionVirtual();
            break;
        case ID_GoTo: gwv_.MoveToMapPt(building_->GetPos()); break;
        case ID_Demolish:
            Close();
            WINDOWMANAGER.Show(std::make_unique<iwDemolishBuilding>(gwv_, building_));
            break;
        case ID_ShipMode:
            gcFactory_.SetShipYardMode(building_->GetPos(), static_cast<const nobShipYard*>(building_)->GetMode()
                                                              == nobShipYard::Mode::Boats);
            break;
        case ID_Next:
        {
            const std::list<nobUsual*>& buildings =
              gwv_.GetWorld().GetPlayer(building_->GetPlayer()).GetBuildingRegister().GetBuildings(type_);
            auto it = helpers::find(buildings, building_);
            if(it == buildings.end())
                break;
            ++it;
            nobUsual* next = it == buildings.end() ? buildings.front() : *it;
            Close();
            gwv_.MoveToMapPt(next->GetPos());
            WINDOWMANAGER.ReplaceWindow(std::make_unique<iwWorkplace>(gwv_, gcFactory_, next)).SetPos(GetPos());
            break;
        }
    }
}

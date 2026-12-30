// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/NodeInfo.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/FishGrounds.h"
#include "civ/Guests.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "civ/WareGuide.h"
#include "figures/nofCustomPlanter.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noGrainfield.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noGrapefield.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/AnimalTypes.h"
#include "gameTypes/Resource.h"
#include "gameData/MapGenDesc.h"
#include "gameData/WorldDescription.h"
#include <algorithm>
#include <utility>

namespace civ {

namespace {
    /// Inhalt des Spiels: im Zivilisationsmodus der des Technologiebaums, sonst der leere (nur die eingebauten
    /// Baumarten). So lädt der Tooltip außerhalb des Modus keinen Technologiebaum
    const Content& getContent(const GameWorldBase& world)
    {
        return isEnabled(world) ? world.GetTechTree().GetContent() : getActiveContent();
    }

    /// Mehrere Einträge mit Komma getrennt, ohne Einträge "-"
    std::string joinOrDash(const std::vector<std::string>& entries)
    {
        if(entries.empty())
            return "-";
        std::string result;
        for(const std::string& entry : entries)
            result += (result.empty() ? "" : ", ") + entry;
        return result;
    }

    std::string describeTree(const noTree& tree, const Content& content)
    {
        const TreeSpecies* species = content.GetTreeSpecies(tree.GetSpecies());
        const std::string name = species ? species->title : _("Tree");
        if(tree.IsStanding())
            return helpers::format(_("%1% (grown)"), name);
        if(tree.IsFullyGrown())
            return helpers::format(_("%1% (being felled)"), name);
        // Wachstumsstufen 0, 1, 2 -> 1/3, 2/3, 3/3
        return helpers::format(_("%1% (growing %2%/3)"), name, tree.GetSize() + 1u);
    }

    std::string describeDeposit(const noDeposit& deposit, const Content& content)
    {
        const CustomMapObject* obj = content.GetMapObject(deposit.GetObjectIdx());
        const std::string name = obj ? obj->title : _("Map object");
        const unsigned units = deposit.GetAmount();
        if(deposit.Regrows())
        {
            // Nachwachsendes Vorkommen: voll ist es mit so vielen Waren wie am Anfang des Spiels
            const unsigned fullUnits = deposit.GetFullAmount();
            if(deposit.IsEmpty())
                return helpers::format(_("%1% %2%/%3% (empty, regrowing)"), name, units, fullUnits);
            if(units < fullUnits)
                return helpers::format(_("%1% %2%/%3% (regrowing)"), name, units, fullUnits);
            return helpers::format("%1% %2%/%3%", name, units, fullUnits);
        }
        const unsigned maxUnits = obj ? obj->sizes : units;
        if(deposit.IsFertilized())
            return helpers::format(_("%1% %2%/%3% (growing, fertilized)"), name, units, maxUnits);
        if(deposit.IsGrowing())
            return helpers::format(_("%1% %2%/%3% (growing)"), name, units, maxUnits);
        return helpers::format("%1% %2%/%3%", name, units, maxUnits);
    }

    /// Ressource auf der Oberfläche (Baum, Steinhaufen, Kartenobjekt, Feld, Meiler) oder leer
    std::string describeSurface(const GameWorldBase& world, const MapPoint pt, const Content& content)
    {
        const noBase* obj = world.GetNode(pt).obj;
        if(!obj)
            return "";
        switch(obj->GetGOT())
        {
            case GO_Type::Tree: return describeTree(static_cast<const noTree&>(*obj), content);
            case GO_Type::Granite:
                // Größe 0 bis 5: noch 1 bis 6 Steine
                return helpers::format(_("Stone pile %1%/6"), static_cast<const noGranite&>(*obj).GetSize() + 1u);
            case GO_Type::Deposit: return describeDeposit(static_cast<const noDeposit&>(*obj), content);
            case GO_Type::Grainfield:
                return static_cast<const noGrainfield&>(*obj).IsHarvestable() ? _("Grain field (ripe)") :
                                                                                _("Grain field");
            case GO_Type::Grapefield:
                return static_cast<const noGrapefield&>(*obj).IsHarvestable() ? _("Grape field (ripe)") :
                                                                                _("Grape field");
            case GO_Type::Charburnerpile: return _("Charcoal pile");
            default: return "";
        }
    }

    std::vector<std::string> describeGuests(const GameWorldBase& world, const MapPoint pt, const Content& content)
    {
        std::vector<std::string> result;
        const GuestList* guests = getHostGuests(world, pt);
        if(!guests)
            return result;
        const unsigned currentGF = world.GetEvMgr().GetCurrentGF();
        for(const GuestList::Guest& guest : guests->Get())
        {
            const CustomMapObject* obj = content.GetMapObject(guest.objIdx);
            if(!obj)
                continue;
            result.push_back(
              helpers::format("%1% %2%/%3%", obj->title, guests->GetAmount(guest.objIdx, currentGF), obj->sizes));
        }
        return result;
    }

    std::string getAnimalName(const noAnimal& animal)
    {
        switch(static_cast<Species>(animal.GetKind()))
        {
            case Species::PolarBear: return _("Polar bear");
            case Species::RabbitWhite: return _("White rabbit");
            case Species::RabbitGrey: return _("Grey rabbit");
            case Species::Fox: return _("Fox");
            case Species::Stag: return _("Stag");
            case Species::Deer: return _("Deer");
            case Species::Duck: return _("Duck");
            case Species::Sheep: return _("Sheep");
        }
        // Tierarten aus rttr:AddAnimal
        const AnimalKind* kind = getActiveContent().GetAnimalKind(animal.GetKind());
        return kind ? kind->title : _("Animal");
    }

    std::vector<std::string> describeAnimals(const GameWorldBase& world, const MapPoint pt)
    {
        std::vector<std::string> result;
        for(const noBase& figure : world.GetFigures(pt))
        {
            if(figure.GetGOT() == GO_Type::Animal)
                result.push_back(getAnimalName(static_cast<const noAnimal&>(figure)));
        }
        return result;
    }

    /// Wachstum der Pflanzen, höchstens PLANTS_PER_LINE je Zeile (siehe describeNode)
    std::vector<std::string> describeGrowth(const GameWorldBase& world, const MapPoint pt, const Content& content,
                                            const std::optional<unsigned> playerId)
    {
        constexpr unsigned PLANTS_PER_LINE = 4;
        const auto* deposit = world.GetSpecObj<noDeposit>(pt);
        std::vector<std::pair<unsigned, std::string>> plants;
        std::vector<unsigned> known;
        for(const BuildingType bld : content.GetPlantations())
        {
            const LuaWork* work = content.GetLuaWork(bld);
            const Products* products = content.GetProducts(bld);
            if(!work || !work->IsPlanter() || !products)
                continue;
            for(unsigned i = 0; i < work->plantObjects.size() && i < products->recipes.size(); ++i)
            {
                const unsigned objIdx = work->plantObjects[i];
                const std::vector<RecipeProduct>& made = products->recipes[i].products;
                if(made.empty() || helpers::contains(known, objIdx))
                    continue;
                const auto isOwned = [&](const GoodType seed) {
                    return world.GetPlayer(*playerId).GetInventory()[seed] > 0;
                };
                const bool stands = deposit && deposit->GetObjectIdx() == objIdx;
                if(!stands
                   && !(playerId && helpers::contains_if(getBuildingProducts(world, bld).GetOwnSeeds(i), isOwned)))
                    continue;
                known.push_back(objIdx);
                plants.emplace_back(nofCustomPlanter::GetGrowthAt(world, pt, objIdx), getWareTitle(made.front().ware));
            }
        }
        if(known.empty())
            return {};
        std::stable_sort(plants.begin(), plants.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });
        std::vector<std::string> entries;
        for(const auto& [growth, title] : plants)
        {
            if(growth == 0)
                break;
            entries.push_back(title + " " + std::to_string(growth) + "%");
        }
        std::vector<std::string> result;
        for(unsigned i = 0; i < entries.size(); ++i)
        {
            if(i % PLANTS_PER_LINE == 0)
                result.push_back(i == 0 ? std::string(_("Growth:")) + " " : "  ");
            else
                result.back() += ", ";
            result.back() += entries[i];
        }
        if(result.empty())
            result.push_back(std::string(_("Growth:")) + " -");
        return result;
    }

    /// Bodenschatz, Fische oder Grundwasser mit Menge, sonst leer
    std::string describeUnderground(const GameWorldBase& world, const MapPoint pt, const Content& content)
    {
        const Resource resource = world.GetNode(pt).resources;
        // Fischgründe, die sich erholen: auch die leergefischten, mit der vollen Menge
        if(resource.getType() == ResourceType::Fish && doFishGroundsRegrow(world))
        {
            const unsigned fish = getFish(world, pt);
            if(fish == 0u)
                return helpers::format(_("Fish 0/%1% (empty, regrowing)"), FISH_PER_NODE);
            if(fish < FISH_PER_NODE)
                return helpers::format(_("Fish %1%/%2% (regrowing)"), fish, FISH_PER_NODE);
            return helpers::format(_("Fish %1%/%2%"), fish, FISH_PER_NODE);
        }
        if(resource.getAmount() == 0u)
            return "";
        std::string name;
        switch(resource.getType())
        {
            case ResourceType::Nothing: return "";
            case ResourceType::Iron: name = _("Iron ore"); break;
            case ResourceType::Gold: name = _("Gold"); break;
            case ResourceType::Coal: name = _("Coal"); break;
            case ResourceType::Granite: name = _("Granite"); break;
            case ResourceType::Water: name = _("Groundwater"); break;
            case ResourceType::Fish: name = _("Fish"); break;
            default:
            {
                const CustomOre* ore = content.GetOre(resource.getType());
                name = ore ? ore->title : _("Ore");
                break;
            }
        }
        return helpers::format("%1% %2%", name, static_cast<unsigned>(resource.getAmount()));
    }
} // namespace

std::string describeLiving(const GameWorldBase& world, const MapPoint pt, const unsigned estate)
{
    const Content& content = getContent(world);
    if(!usesPopulation(world) || estate >= content.GetEstates().size())
        return "";
    const MeasureValues here = getMeasuresAt(world, pt), mild = makeGoodMeasures();
    MeasureValues hereWithout = here, mildWithout = mild;
    hereWithout[Measure::Fulfilment] = mildWithout[Measure::Fulfilment] = 0;
    std::string text;
    for(const unsigned idx : content.GetEstates()[estate].needs)
    {
        const Need& need = content.GetNeeds()[idx];
        const int amount = combineEffects(need.effects, EffectKind::Consumption, here);
        const int slots = need.GetNeededSlots(here);
        const int factor = combineEffects(need.effects, EffectKind::Population, hereWithout);
        const bool isDeadlyHere =
          factor < Curve::ONE && factor < combineEffects(need.effects, EffectKind::Population, mildWithout);
        if(amount == combineEffects(need.effects, EffectKind::Consumption, mild) && slots == need.GetNeededSlots(mild)
           && !isDeadlyHere)
            continue;
        text += (text.empty() ? "" : ", ") + std::string(_(need.title)) + " x" + formatHundredths((amount + 5) / 10);
        std::string more;
        if(slots != need.GetNeededSlots(mild))
            more = formatHundredths((slots + 5) / 10) + " " + _("slots");
        if(isDeadlyHere)
            more += (more.empty() ? "" : ", ") + std::string(_("deadly without"));
        if(!more.empty())
            text += " (" + more + ")";
    }
    return text;
}

std::vector<std::string> describeNode(const GameWorldBase& world, const MapPoint pt,
                                      const std::optional<unsigned> playerId)
{
    const Content& content = getContent(world);
    std::vector<std::string> lines;
    lines.push_back(helpers::format(_("Position: %1%, %2%"), pt.x, pt.y));

    // Klima und Zone nur, wenn das Spiel sie hat (erzeugte Karte im Zivilisationsmodus). HasClimate() verhindert, dass
    // GetClimate() außerhalb des Modus ein Klima anlegt
    const ClimateMap* climate = world.HasClimate() ? &world.GetClimate() : nullptr;
    if(climate && climate->HasClimate())
    {
        lines.push_back(helpers::format(_("Temperature: %1%  Humidity: %2%  Height: %3% %%"),
                                        climate->GetTemperature(pt), climate->GetHumidity(pt), climate->GetHeight(pt)));
    } else
        lines.push_back(_("Temperature: -  Humidity: -  Height: -"));
    const auto& zones = world.GetDescription().mapGen.zones;
    const int zone = climate && climate->HasClimate() ? climate->GetZone(pt) : -1;
    lines.push_back(helpers::format(_("Zone: %1%"), (zone >= 0 && static_cast<unsigned>(zone) < zones.size()) ?
                                                      zones[zone].title :
                                                      std::string("-")));

    const std::string surface = describeSurface(world, pt, content);
    lines.push_back(helpers::format(_("Surface: %1%"), surface.empty() ? std::string("-") : surface));
    const std::vector<std::string> guests = describeGuests(world, pt, content);
    if(!guests.empty())
        lines.push_back(helpers::format(_("Guests: %1%"), joinOrDash(guests)));
    const std::vector<std::string> animals = describeAnimals(world, pt);
    if(!animals.empty())
        lines.push_back(helpers::format(_("Animals: %1%"), joinOrDash(animals)));
    const std::vector<std::string> growth = describeGrowth(world, pt, content, playerId);
    lines.insert(lines.end(), growth.begin(), growth.end());
    const std::string living = describeLiving(world, pt, 0);
    if(!living.empty())
        lines.push_back(helpers::format(_("Living here: %1%"), living));
    const std::string underground = describeUnderground(world, pt, content);
    lines.push_back(helpers::format(_("Underground: %1%"), underground.empty() ? std::string("-") : underground));
    return lines;
}

} // namespace civ

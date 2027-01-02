// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/WareGuide.h"
#include "AddonHelperFunctions.h"
#include "EconomySnapshot.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "addons/const_addons.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Identifiers.h"
#include "civ/Knowledge.h"
#include "civ/TechTree.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "world/GameWorld.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/JobConsts.h"
#include "s25util/colors.h"
#include <algorithm>
#include <memory>
#include <mygettext/mygettext.h>
#include <sstream>
#include <utility>

namespace civ {

namespace {
    bool isUpper(const char c)
    {
        return c >= 'A' && c <= 'Z';
    }
    bool isLower(const char c)
    {
        return c >= 'a' && c <= 'z';
    }
    bool isDigit(const char c)
    {
        return c >= '0' && c <= '9';
    }

    /// Kleinbuchstaben für die Suche. Nur A bis Z, Umlaute bleiben, wie sie sind
    std::string toLower(std::string text)
    {
        for(char& c : text)
        {
            if(isUpper(c))
                c = static_cast<char>(c - 'A' + 'a');
        }
        return text;
    }

    bool hasTag(const GoodType good, const char* tag)
    {
        return helpers::contains(getActiveContent().GetTags(good), tag);
    }

    std::vector<GoodType> sortedWares(std::vector<GoodType> wares)
    {
        helpers::erase(wares, GoodType::Nothing);
        std::sort(wares.begin(), wares.end());
        wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
        return wares;
    }

    std::string joinTitles(const std::vector<GoodType>& wares)
    {
        std::string result;
        for(const GoodType good : wares)
            result += (result.empty() ? "" : ", ") + getWareTitle(good);
        return result;
    }

    std::string getTechTitle(const GameWorldBase& world, const int technology)
    {
        const TechTree& techTree = world.GetTechTree();
        return technology >= 0 && static_cast<unsigned>(technology) < techTree.size() ?
                 techTree.get(static_cast<unsigned>(technology)).title :
                 std::string();
    }

    /// Eingang eines Gebäudes für die Gruppe. Waren mit eigener Menge stehen im Zusatz: "0.5 of Cotton, Sheep Wool"
    GuideAmount describeInput(const WareGuide& guide, const InputSlot& slot, const unsigned recipe)
    {
        GuideAmount result;
        // Waren, die die Gruppe nicht nimmt, haben die Menge 0
        std::map<unsigned, std::vector<GoodType>> byAmount;
        for(unsigned i = 0; i < slot.wares.size(); ++i)
        {
            const unsigned amount = slot.GetAmount(i, recipe);
            if(amount == 0 || slot.wares[i] == GoodType::Nothing)
                continue;
            result.wares.push_back(slot.wares[i]);
            byAmount[amount].push_back(slot.wares[i]);
        }
        result.title = guide.GetGroupTitle(result.wares);
        // Die Menge der meisten Waren steht vorn
        unsigned mostWares = 0;
        for(const auto& [amount, wares] : byAmount)
        {
            if(wares.size() > mostWares)
            {
                mostWares = static_cast<unsigned>(wares.size());
                result.amount = amount;
            }
        }
        std::vector<std::string> notes;
        for(const auto& [amount, wares] : byAmount)
        {
            if(amount != result.amount)
                notes.push_back(formatHundredths(amount) + " " + _("of") + " " + joinTitles(wares));
        }
        if(slot.surplusOnly)
            notes.push_back(_("surplus only"));
        if(slot.fertilizer)
            notes.push_back(_("optional, grows faster"));
        if(slot.breeding)
        {
            // Zuchttiere bleiben im Gebäude
            result.amount = slot.storage * 100u;
            notes.push_back(_("once, for breeding"));
        }
        for(const std::string& note : notes)
            result.note += (result.note.empty() ? "" : ", ") + note;
        return result;
    }

    std::string describeOre(const ResourceType type)
    {
        if(const CustomOre* ore = getActiveContent().GetOre(type))
            return splitName(ore->title);
        switch(type)
        {
            case ResourceType::Iron: return _("Iron ore");
            case ResourceType::Gold: return _("Gold");
            case ResourceType::Coal: return _("Coal");
            case ResourceType::Granite: return _("Granite");
            default: return _("Ore");
        }
    }
} // namespace

const char* getCategoryTitle(const WareCategory category)
{
    switch(category)
    {
        case WareCategory::BuildingMaterial: return gettext_noop("Building materials");
        case WareCategory::Food: return gettext_noop("Food");
        case WareCategory::RawMaterial: return gettext_noop("Raw materials");
        case WareCategory::Processed: return gettext_noop("Processed goods");
        case WareCategory::Tool: return gettext_noop("Tools");
        case WareCategory::Military: return gettext_noop("Military");
        case WareCategory::Animal: return gettext_noop("Animals");
        case WareCategory::Seed: return gettext_noop("Seeds and saplings");
        case WareCategory::Knowledge: return gettext_noop("Knowledge media");
    }
    return "";
}

std::string splitName(const std::string& name)
{
    std::string result;
    for(std::size_t i = 0; i < name.size(); ++i)
    {
        const char c = name[i];
        if(i > 0 && isUpper(c) && name[i - 1] != ' ')
        {
            const char before = name[i - 1];
            const bool endsAcronym = isUpper(before) && i + 1 < name.size() && isLower(name[i + 1]);
            if(isLower(before) || isDigit(before) || endsAcronym)
                result += ' ';
        }
        result += (i == 0 && isLower(c)) ? static_cast<char>(c - 'a' + 'A') : c;
    }
    return result;
}

std::string getWareTitle(const GoodType good)
{
    return splitName(_(WARE_NAMES[good]));
}

std::string getBuildingTitle(const BuildingType bld)
{
    const char* name = BUILDING_NAMES[bld];
    // gettext("") liefert den Kopf der Übersetzungsdatei
    return *name ? splitName(_(name)) : std::string();
}

std::string formatHundredths(const int64_t hundredths)
{
    const int64_t value = std::abs(hundredths);
    std::string result = (hundredths < 0 ? "-" : "") + std::to_string(value / 100);
    if(value % 100 != 0)
        result += "." + std::to_string(value % 100 / 10) + (value % 10 ? std::to_string(value % 10) : "");
    return result;
}

int64_t toWholePieces(const Amount amount)
{
    return amount >= 0 ? amount / AMOUNT_UNIT : -((-amount + AMOUNT_UNIT - 1) / AMOUNT_UNIT);
}

std::string formatWorth(const Worth worth)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(worth < WORTH_UNIT ? 2 : 1);
    out << static_cast<double>(worth) / WORTH_UNIT;
    return out.str();
}

std::string formatShortage(const Worth shortage)
{
    if(shortage <= 0)
        return "-";
    return shortage < 100 * WORTH_UNIT ? formatWorth(shortage) :
                                         std::to_string((shortage + WORTH_UNIT / 2) / WORTH_UNIT);
}

std::string formatScarcity(const unsigned scarcity)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(scarcity < SCARCITY_UNIT ? 2 : 1);
    out << "x" << static_cast<double>(scarcity) / SCARCITY_UNIT;
    return out.str();
}

bool matchesSearch(const std::string& text, const std::string& search)
{
    const std::string lowerText = toLower(text);
    std::istringstream words(toLower(search));
    std::string word;
    while(words >> word)
    {
        if(lowerText.find(word) == std::string::npos)
            return false;
    }
    return true;
}

NeedLevel getNeedLevel(const unsigned scarcity)
{
    if(scarcity >= 2 * SCARCITY_UNIT)
        return NeedLevel::High;
    return scarcity > SCARCITY_UNIT / 2 ? NeedLevel::Balanced : NeedLevel::Low;
}

WareGuide::WareGuide(const GameWorldBase& world) : data_(world.GetDistributionData())
{
    DescribeBuildings(world);
    FindUses(world);
    FindCategories(world);
    FindGroups(world);
}

std::string WareGuide::GetGroupTitle(std::vector<GoodType> wares) const
{
    wares = sortedWares(std::move(wares));
    if(wares.empty())
        return "";
    if(wares.size() == 1u)
        return getWareTitle(wares.front());
    const auto it = groupTitles_.find(wares);
    if(it != groupTitles_.end())
        return it->second;
    const std::string bestTag = findGroupTag(wares);
    std::string title;
    if(!bestTag.empty())
        title = splitName(bestTag);
    else
    {
        // Ohne gemeinsamen Tag (Minen des Originals: Fisch, Fleisch oder Brot) die ersten Namen
        constexpr std::size_t MAX_NAMES = 3;
        const std::vector<GoodType> first(wares.begin(), wares.begin() + std::min(MAX_NAMES, wares.size()));
        for(const GoodType good : first)
            title += (title.empty() ? "" : " / ") + getWareTitle(good);
        if(wares.size() > MAX_NAMES)
            title += " ...";
    }
    groupTitles_[wares] = title;
    return title;
}

std::string WareGuide::DescribeSource(const civai::Source& source) const
{
    const Content& content = getActiveContent();
    switch(source.kind)
    {
        case civai::SourceKind::None: return "";
        case civai::SourceKind::Trees: return _("Trees");
        case civai::SourceKind::StonePiles: return _("Stone piles");
        case civai::SourceKind::Fish: return _("Fish in the water");
        case civai::SourceKind::Water: return _("Ground water");
        case civai::SourceKind::Animals: return _("Wild animals");
        case civai::SourceKind::Land: return _("Free land");
        case civai::SourceKind::Ore:
            return describeOre(static_cast<ResourceType>(source.index)) + " " + _("(mountain)");
        case civai::SourceKind::MapObject:
        {
            const CustomMapObject* object = content.GetMapObject(source.index);
            return object ? splitName(object->title) : "";
        }
        case civai::SourceKind::Plantable:
        {
            const CustomMapObject* object = content.GetMapObject(source.index);
            return std::string(_("Free land for")) + " " + (object ? splitName(object->title) : "");
        }
        case civai::SourceKind::Breeders:
        {
            std::string animals;
            const auto [bld, breed] = civai::splitBreederIndex(source.index);
            const LuaWork* work = content.GetLuaWork(bld);
            if(work && work->capture && breed < work->capture->breeds.size())
            {
                for(const unsigned idx : work->capture->breeds[breed].animals)
                {
                    if(const AnimalKind* kind = content.GetAnimalKind(idx))
                        animals += (animals.empty() ? "" : " / ") + splitName(kind->title);
                }
            }
            return animals;
        }
    }
    return "";
}

namespace {
    /// Alle Stände, die diese Arbeit tun dürfen: „Tribesfolk / Craftsmen“
    std::string describeEstates(const std::string& jobGroup)
    {
        std::string result;
        for(const Estate& estate : getActiveContent().GetEstates())
        {
            if(estate.Allows(jobGroup))
                result += (result.empty() ? "" : " / ") + std::string(_(estate.title));
        }
        return result;
    }

    std::string describePeople(const GameWorldBase& world, const BuildingType bld)
    {
        if(!usesPopulation(world))
            return "";
        const std::string porterEstates = describeEstates(JOB_GROUP_LABOUR);
        std::string result, workerEstates;
        if(BuildingProperties::IsUsual(bld) && BLD_WORK_DESC[bld].job)
        {
            workerEstates = describeEstates(getActiveContent().GetJobGroup(bld));
            result = "1 " + workerEstates + " (" + _("worker") + ")";
        }
        if(const unsigned porters = getNumPorterPlaces(world, bld))
        {
            // Der Stand steht nur dabei, wenn er nicht schon dasteht
            const std::string number = std::string(_("up to")) + " " + helpers::toString(porters) + " ";
            const std::string title = porters == 1u ? _("porter") : _("porters");
            result += (result.empty() ? "" : ", ") + number
                      + (porterEstates == workerEstates ? title : porterEstates + " (" + title + ")");
        }
        return result;
    }
} // namespace

void WareGuide::DescribeBuildings(const GameWorldBase& world)
{
    const Content& content = getActiveContent();
    const civai::EconomyGraph& graph = world.GetDistributionData().graph;
    const auto isUnused = makeIsUnusedBuilding(world.GetGGS());
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(bld == BuildingType::Headquarters || !content.IsUsed(bld) || isUnused(bld) || !*BUILDING_NAMES[bld]
           || BUILDING_SIZE[bld] == BuildingQuality::Nothing)
            continue;
        buildings_.push_back(bld);
        GuideBuilding& result = guide_[bld];

        for(const CostEntry& entry : BUILDING_COSTS[bld])
            result.costs.push_back({sortedWares(entry.wares), GetGroupTitle(entry.wares), entry.amount * 100u, ""});
        result.people = describePeople(world, bld);

        if(const auto& dwelling = content.GetDwelling(bld))
        {
            result.beds = dwelling->beds;
            result.estate = _(content.GetEstates()[dwelling->estate].title);
        }
        if(BuildingProperties::IsHouse(bld))
            continue;

        const BldWorkDescription& workDesc = BLD_WORK_DESC[bld];
        if(BuildingProperties::IsMilitary(bld))
        {
            // Soldaten besetzen es, Münzen befördern sie
            const MilitaryValues values = content.GetMilitaryValues(bld);
            GuideRecipe recipe;
            recipe.inputs.push_back({{}, _("Soldiers"), values.soldiers * 100u, _("at most")});
            if(values.coins > 0)
                recipe.inputs.push_back(
                  {{GoodType::Coins}, getWareTitle(GoodType::Coins), values.coins * 100u, _("promote soldiers")});
            if(values.armor > 0 && world.GetGGS().isEnabled(AddonId::LEATHER))
                recipe.inputs.push_back({{GoodType::Armor}, getWareTitle(GoodType::Armor), values.armor * 100u, ""});
            result.recipes.push_back(std::move(recipe));
            continue;
        }
        const CustomBuilding* custom = content.GetBuilding(bld);
        if(custom && custom->IsLibrary())
        {
            GuideRecipe recipe;
            recipe.inputs.push_back(
              {content.GetKnowledgeMedia(), _("Knowledge media"), custom->libraryCapacity * 100u, _("stored")});
            result.recipes.push_back(std::move(recipe));
            continue;
        }
        if(BuildingProperties::IsWareHouse(bld))
            continue;

        const Products* products = content.GetProducts(bld);
        const std::vector<unsigned>& graphRecipes = graph.GetRecipesOf(bld);
        const unsigned outputRatio = content.GetOutputRatio(bld);
        const auto numRecipes =
          products && !products->recipes.empty() ? static_cast<unsigned>(products->recipes.size()) : 1u;
        for(unsigned r = 0; r < numRecipes; ++r)
        {
            GuideRecipe recipe;
            // Gruppen nur aus Überschuss stehen nicht im Produktionsgraphen
            const auto graphIdx =
              helpers::find_if(graphRecipes, [&](const unsigned idx) { return graph.GetRecipes()[idx].group == r; });
            const civai::Recipe* graphRecipe =
              graphIdx != graphRecipes.end() ? &graph.GetRecipes()[*graphIdx] : nullptr;
            if(graphRecipe)
                recipe.source = DescribeSource(graphRecipe->source);
            else if(bld == BuildingType::Forester)
                recipe.source = _("Free land");

            if(!workDesc.useOneWareEach)
            {
                // Minen des Originals: Ein Arbeitsschritt braucht irgendeine der Waren
                std::vector<GoodType> wares;
                for(const InputSlot& slot : workDesc.inputs)
                    wares.insert(wares.end(), slot.wares.begin(), slot.wares.end());
                recipe.inputs.push_back({sortedWares(wares), GetGroupTitle(wares), 100, ""});
            } else
            {
                for(const InputSlot& slot : workDesc.inputs)
                {
                    if(slot.IsUsedBy(r))
                        recipe.inputs.push_back(describeInput(*this, slot, r));
                }
            }

            const auto addOutput = [&](std::vector<GoodType> wares, const unsigned amount, std::string note,
                                       const int technology) {
                const std::string tech = getTechTitle(world, technology);
                if(!tech.empty())
                    note += (note.empty() ? "" : ", ") + std::string(_("after research:")) + " " + tech;
                const std::string title = GetGroupTitle(wares);
                recipe.outputs.push_back({std::move(wares), title, amount, std::move(note)});
            };
            if(products && !products->recipes.empty())
            {
                // Produkte nur bei bestimmten Bäumen oder Tieren: gleiche Warenart zusammen, sonst stünden beim
                // Holzfäller 20 Setzlinge untereinander
                std::map<std::pair<std::string, unsigned>, std::vector<GoodType>> conditional;
                for(const RecipeProduct& product : products->recipes[r].products)
                {
                    const unsigned amount =
                      product.fixedAmount > 0 ? product.fixedAmount : outputRatio * 100u / product.steps;
                    if(product.trees.empty() && product.animals.empty())
                    {
                        std::vector<GoodType> wares = product.GetWares();
                        std::string note;
                        if(product.media.size() > 1u)
                            note = _("one of them");
                        // Der Holzfäller bringt das Holz der gefällten Baumart
                        if(graphRecipe && product.media.empty() && graphRecipe->outputs.size() > 1u
                           && helpers::contains(graphRecipe->outputs, product.ware))
                        {
                            wares = graphRecipe->outputs;
                            note = _("by kind of tree");
                        }
                        addOutput(std::move(wares), amount, note, product.technology);
                    } else
                    {
                        const std::vector<std::string>& tags = content.GetTags(product.ware);
                        const std::string kind = tags.size() > 1u ? tags[1] : tags.front();
                        conditional[{kind, amount}].push_back(product.ware);
                    }
                }
                for(const auto& [key, wares] : conditional)
                    addOutput(wares, key.second,
                              products->recipes[r].products.empty() ?
                                "" :
                                (bld == BuildingType::Hunter ? _("by kind of animal") : _("by kind of tree")),
                              -1);
            } else if(products)
            {
                const std::vector<GoodType> all = products->GetAllProducts();
                std::vector<GoodType> wares;
                for(const GoodType good : all)
                {
                    if(good != GoodType::Nothing && !helpers::contains(wares, good))
                        wares.push_back(good);
                }
                if(products->productChoice == ProductChoice::Knowledge)
                {
                    if(!wares.empty())
                        addOutput(wares, outputRatio * 100u / products->GetProductSteps(wares.front()),
                                  _("one of them"), -1);
                } else
                {
                    recipe.isChoice = wares.size() > 1u;
                    for(const GoodType good : wares)
                        addOutput({good}, outputRatio * 100u / products->GetProductSteps(good), "",
                                  products->GetProductTechnology(good));
                }
            } else if(graphRecipe)
            {
                recipe.isChoice = graphRecipe->outputs.size() > 1u;
                for(const GoodType good : graphRecipe->outputs)
                    addOutput({good}, 100, "", -1);
            } else if(const auto* job = boost::variant2::get_if<Job>(&workDesc.producedWare))
                recipe.outputs.push_back({{}, _(JOB_NAMES[*job]), 100, ""});
            else if(bld == BuildingType::Forester)
                recipe.outputs.push_back({{}, _("Trees"), 100, ""});
            if(!recipe.inputs.empty() || !recipe.outputs.empty())
                result.recipes.push_back(std::move(recipe));
        }

        for(const BuildingTools::Slot& slot : content.GetBuildingTools(bld).slots)
        {
            GuideTool tool;
            for(const std::string& tag : slot.query)
                tool.title += (tool.title.empty() ? "" : " ") + splitName(tag);
            for(const GoodType good : slot.wares)
            {
                GuideTool::Entry entry{good};
                if(const ToolInfo* info = content.GetTool(good))
                {
                    entry.speed = info->speed;
                    entry.output = info->outputRatio;
                    entry.durability = info->durability;
                }
                tool.tools.push_back(entry);
            }
            result.tools.push_back(std::move(tool));
        }

        const WorkTimes times = content.GetWorkTimes(bld);
        if(workDesc.job && bld != BuildingType::LookoutTower)
            result.stepGFs = times.work + times.wait + times.waitAfter;
        result.walks = bld == BuildingType::Forester
                       || (!graphRecipes.empty() && walksToSource(graph.GetRecipes()[graphRecipes.front()]));
    }
    std::sort(buildings_.begin(), buildings_.end(), [](const BuildingType lhs, const BuildingType rhs) {
        return getBuildingTitle(lhs) < getBuildingTitle(rhs);
    });
}

void WareGuide::FindGroups(const GameWorldBase& world)
{
    const std::vector<DistributionData::WareGroup>& groups = world.GetDistributionData().groups;
    for(unsigned i = 0; i < groups.size(); ++i)
    {
        // In der Reihenfolge des Nachschlagewerks, ohne Waren, die in dieser Partie niemand herstellt
        std::vector<GoodType> wares;
        for(const GoodType good : wares_)
        {
            if(helpers::contains(groups[i].wares, good))
                wares.push_back(good);
        }
        if(wares.size() < 2u)
            continue;
        const std::string title = groups[i].tag.empty() ? GetGroupTitle(groups[i].wares) : splitName(groups[i].tag);
        groups_.push_back({title, std::move(wares), i});
    }
    std::sort(groups_.begin(), groups_.end(),
              [](const WareGroup& lhs, const WareGroup& rhs) { return lhs.title < rhs.title; });
}

std::optional<unsigned> WareGuide::FindGroup(const std::vector<GoodType>& wares) const
{
    const std::optional<unsigned> idx = data_.FindGroup(sortedWares(wares));
    const auto it = helpers::find_if(groups_, [&idx](const WareGroup& group) { return idx && group.idx == *idx; });
    if(it == groups_.end())
        return std::nullopt;
    return static_cast<unsigned>(it - groups_.begin());
}

bool WareGuide::IsInGroup(const GoodType good) const
{
    return helpers::contains_if(groups_,
                                [good](const WareGroup& group) { return helpers::contains(group.wares, good); });
}

std::vector<unsigned> WareGuide::FindGroupsOf(const std::vector<GoodType>& wares) const
{
    std::vector<unsigned> result;
    for(unsigned i = 0; i < groups_.size(); ++i)
    {
        if(helpers::contains_if(groups_[i].wares, [&](const GoodType good) { return helpers::contains(wares, good); }))
            result.push_back(i);
    }
    return result;
}

std::string WareGuide::DescribeGroup(const GamePlayer& player, const unsigned group) const
{
    std::vector<GoodType> wares = groups_[group].wares;
    const Inventory& inventory = player.GetInventory();
    std::stable_sort(wares.begin(), wares.end(),
                     [&](const GoodType lhs, const GoodType rhs) { return inventory[lhs] > inventory[rhs]; });
    constexpr std::size_t MAX_LINES = 14;
    std::string result;
    for(std::size_t i = 0; i < std::min(wares.size(), MAX_LINES); ++i)
        result += (i ? "\n" : "") + helpers::toString(inventory[wares[i]]) + " " + getWareTitle(wares[i]);
    return result + (wares.size() > MAX_LINES ? "\n..." : "");
}

void WareGuide::FindUses(const GameWorldBase& world)
{
    for(const BuildingType bld : buildings_)
    {
        const GuideBuilding& guide = guide_[bld];
        for(unsigned r = 0; r < guide.recipes.size(); ++r)
        {
            for(const GuideAmount& input : guide.recipes[r].inputs)
            {
                for(const GoodType good : input.wares)
                    consumers_[good].push_back({GuideUse::Kind::Input, bld, 0, r, input.amount});
            }
            for(const GuideAmount& output : guide.recipes[r].outputs)
            {
                for(const GoodType good : output.wares)
                    producers_[good].push_back({GuideUse::Kind::Input, bld, 0, r, output.amount});
            }
        }
        for(const GuideTool& tool : guide.tools)
        {
            for(const GuideTool::Entry& entry : tool.tools)
                consumers_[entry.ware].push_back({GuideUse::Kind::Tool, bld, 0, 0, 100});
        }
        for(const GuideAmount& cost : guide.costs)
        {
            for(const GoodType good : cost.wares)
                consumers_[good].push_back({GuideUse::Kind::Construction, bld, 0, 0, cost.amount});
        }
    }
    const TechTree& techTree = world.GetTechTree();
    for(TechIdx tech = 0; tech < techTree.size(); ++tech)
    {
        for(const TechCost& cost : techTree.get(tech).cost)
        {
            for(const GoodType good : sortedWares(cost.wares))
                consumers_[good].push_back(
                  {GuideUse::Kind::Research, BuildingType::Headquarters, tech, 0, cost.amount * 100u});
        }
    }
    for(const std::vector<GoodType>& wares : getActiveContent().GetRecruitmentWares())
    {
        for(const GoodType good : sortedWares(wares))
            consumers_[good].push_back({GuideUse::Kind::Recruitment});
    }
    // Eingänge, Werkzeuge, Baukosten ... in dieser Reihenfolge
    for(auto& uses : consumers_)
    {
        std::stable_sort(uses.begin(), uses.end(),
                         [](const GuideUse& lhs, const GuideUse& rhs) { return lhs.kind < rhs.kind; });
    }
}

void WareGuide::FindCategories(const GameWorldBase& world)
{
    const Content& content = getActiveContent();
    const civai::EconomyGraph& graph = world.GetDistributionData().graph;
    const auto isUnused = makeIsUnusedWare(world.GetGGS());
    for(const GoodType good : content.GetGoods())
    {
        if(good == GoodType::Nothing || !content.IsUsed(good))
            continue;
        const auto add = [&](const WareCategory category) {
            categoryMask_[good] = static_cast<uint16_t>(categoryMask_[good] | (1u << static_cast<unsigned>(category)));
        };
        const auto has = [&](const WareCategory category) { return IsIn(good, category); };
        const std::vector<GuideUse>& uses = consumers_[good];
        if(helpers::contains(content.GetKnowledgeMedia(), good))
            add(WareCategory::Knowledge);
        if(hasTag(good, "Seed") || hasTag(good, "Sapling"))
            add(WareCategory::Seed);
        if(hasTag(good, "Animal") || hasTag(good, "SkinAnimal") || hasTag(good, "PackAnimal"))
            add(WareCategory::Animal);
        if(content.IsEquipment(good) || content.GetToolTypeOf(good))
            add(WareCategory::Tool);
        if(hasTag(good, "Weapon") || hasTag(good, "Shield") || hasTag(good, "Armor") || good == GoodType::Sword
           || good == GoodType::ShieldRomans || good == GoodType::Armor || good == GoodType::Coins
           || helpers::contains_if(uses, [](const GuideUse& use) { return use.kind == GuideUse::Kind::Recruitment; }))
            add(WareCategory::Military);
        if(hasTag(good, "Food") || hasTag(good, "Ingredient")
           || (!content.IsFromLua()
               && (good == GoodType::Fish || good == GoodType::Meat || good == GoodType::Bread
                   || good == GoodType::Flour || good == GoodType::Grain)))
            add(WareCategory::Food);
        if(helpers::contains_if(uses, [](const GuideUse& use) { return use.kind == GuideUse::Kind::Construction; }))
            add(WareCategory::BuildingMaterial);
        const bool isRaw = helpers::contains_if(graph.GetProducers(good), [&](const unsigned idx) {
            const civai::SourceKind kind = graph.GetRecipes()[idx].source.kind;
            return kind != civai::SourceKind::None && kind != civai::SourceKind::Breeders;
        });
        add(isRaw ? WareCategory::RawMaterial : WareCategory::Processed);

        // Die erste passende Kategorie ist die Hauptkategorie. Bier dient auch der Rekrutierung, steht aber bei den
        // hergestellten Waren
        categories_[good] = WareCategory::Processed;
        for(const WareCategory category :
            {WareCategory::Knowledge, WareCategory::Seed, WareCategory::Animal, WareCategory::Tool,
             WareCategory::Military, WareCategory::Food, WareCategory::BuildingMaterial, WareCategory::RawMaterial})
        {
            if(has(category) && !(category == WareCategory::Military && good == GoodType::Beer))
            {
                categories_[good] = category;
                break;
            }
        }

        std::string& text = wareSearchText_[good];
        text = getWareTitle(good) + " " + getIdentifier(good);
        for(const std::string& tag : content.GetTags(good))
            text += " " + tag + " " + splitName(tag);
        for(const auto category : helpers::enumRange<WareCategory>())
        {
            if(has(category))
                text += " " + std::string(_(getCategoryTitle(category)));
        }
        if(!producers_[good].empty() && !isUnused(good))
            wares_.push_back(good);
    }
    // Werkzeuge nach Art (alle Äxte zusammen), alles andere nach Name
    const auto sortKey = [&](const GoodType good) {
        std::string key;
        if(categories_[good] == WareCategory::Tool || categories_[good] == WareCategory::Military)
        {
            const std::vector<std::string>& tags = content.GetTags(good);
            key = (tags.size() > 1u ? tags[1] : tags.front()) + "/";
        }
        return std::make_pair(categories_[good], key + getWareTitle(good));
    };
    std::sort(wares_.begin(), wares_.end(),
              [&](const GoodType lhs, const GoodType rhs) { return sortKey(lhs) < sortKey(rhs); });

    for(const BuildingType bld : buildings_)
    {
        std::string& text = buildingSearchText_[bld];
        text = getBuildingTitle(bld) + " " + getIdentifier(bld);
        for(const GuideRecipe& recipe : guide_[bld].recipes)
        {
            for(const GuideAmount& output : recipe.outputs)
            {
                text += " " + output.title;
                for(const GoodType good : output.wares)
                    text += " " + getWareTitle(good) + " " + getIdentifier(good);
            }
        }
    }
}

bool WareGuide::Matches(const GoodType good, const std::string& search) const
{
    return matchesSearch(wareSearchText_[good], search);
}

bool WareGuide::Matches(const BuildingType bld, const std::string& search) const
{
    return matchesSearch(buildingSearchText_[bld], search);
}

std::string WareGuide::DescribeRecipe(const GuideRecipe& recipe)
{
    const auto describe = [](const GuideAmount& amount) {
        return (amount.amount > 0 ? formatHundredths(amount.amount) + " " : "") + amount.title;
    };
    std::string result;
    for(const GuideAmount& input : recipe.inputs)
        result += (result.empty() ? "" : " + ") + describe(input);
    if(result.empty())
        result = recipe.source;
    if(recipe.outputs.empty())
        return result;
    result += result.empty() ? "-> " : " -> ";
    for(unsigned i = 0; i < recipe.outputs.size(); ++i)
        result += (i == 0 ? "" : (recipe.isChoice ? " / " : " + ")) + describe(recipe.outputs[i]);
    return result;
}

std::string WareGuide::DescribeBuilding(const BuildingType bld) const
{
    // Höchstens so viele Gruppen im Tooltip, sonst wird er höher als der Bildschirm (Mine: 7, GrainFarm: 10)
    constexpr unsigned MAX_RECIPES = 8;
    const GuideBuilding& guide = guide_[bld];
    std::string result = getBuildingTitle(bld);
    std::string costs;
    for(const GuideAmount& cost : guide.costs)
        costs += (costs.empty() ? "" : ", ") + formatHundredths(cost.amount) + " " + cost.title;
    if(!costs.empty())
        result += "\n" + std::string(_("Costs:")) + " " + costs;
    if(!guide.people.empty())
        result += "\n" + std::string(_("Settlers:")) + " " + guide.people;
    for(unsigned r = 0; r < guide.recipes.size() && r < MAX_RECIPES; ++r)
        result += "\n" + DescribeRecipe(guide.recipes[r]);
    if(guide.recipes.size() > MAX_RECIPES)
        result += "\n...";
    if(guide.beds > 0)
        result += "\n" + std::string(_("Beds:")) + " " + std::to_string(guide.beds) + " (" + guide.estate + ")";
    std::string tools;
    for(const GuideTool& tool : guide.tools)
        tools += (tools.empty() ? "" : ", ") + tool.title;
    if(!tools.empty())
        result += "\n" + std::string(_("Tools:")) + " " + tools;
    return result;
}

std::string WareGuide::DescribeShort(const BuildingType bld) const
{
    std::vector<std::string> inputs, outputs;
    const auto add = [](std::vector<std::string>& titles, const std::string& title) {
        if(!title.empty() && !helpers::contains(titles, title))
            titles.push_back(title);
    };
    for(const GuideRecipe& recipe : guide_[bld].recipes)
    {
        for(const GuideAmount& input : recipe.inputs)
            add(inputs, input.title);
        for(const GuideAmount& output : recipe.outputs)
            add(outputs, output.title);
    }
    // Ohne Eingänge das, was der Arbeiter von der Karte holt
    if(inputs.empty())
    {
        for(const GuideRecipe& recipe : guide_[bld].recipes)
            add(inputs, recipe.source);
    }
    const auto join = [](const std::vector<std::string>& titles) {
        std::string result;
        for(const std::string& title : titles)
            result += (result.empty() ? "" : ", ") + title;
        return result;
    };
    if(outputs.empty())
        return join(inputs);
    return inputs.empty() ? "> " + join(outputs) : join(inputs) + " > " + join(outputs);
}

const WareGuide::Calculation& WareGuide::GetCalculation(const GamePlayer& player) const
{
    const unsigned gf = player.GetGameWorld().GetEvMgr().GetCurrentGF();
    const unsigned numUpdates = player.GetWareDistribution().GetNumUpdates();
    if(!calculation_ || calculation_->player != player.GetPlayerId() || calculation_->numUpdates != numUpdates)
    {
        Calculation calculation;
        calculation.player = player.GetPlayerId();
        calculation.numUpdates = numUpdates;
        calculation.forecast = std::make_unique<EconomyForecast>(data_.graph);
        calculation.snapshot = takeEconomySnapshot(player);
        calculation.forecast->Compute(player, gf, calculation.snapshot, getForecastExtra(player));
        if(usesPopulation(player.GetGameWorld()))
            calculation.balance = player.GetPopulation().CalcBalance(calculation.snapshot);
        calculation.groups = getGroupStatuses(data_, *calculation.forecast);
        FindMissing(player, calculation);
        calculation_ = std::move(calculation);
    }
    return *calculation_;
}

void WareGuide::FindMissing(const GamePlayer& player, Calculation& calculation) const
{
    calculation.groupMissing.assign(data_.groups.size(), 0);
    const auto add = [&calculation](const std::vector<GoodType>& wares, const std::optional<unsigned>& group,
                                    const Amount missing) {
        for(const GoodType good : wares)
            calculation.missing[good] = std::max(calculation.missing[good], missing);
        if(group)
            calculation.groupMissing[*group] = std::max(calculation.groupMissing[*group], missing);
    };
    // Dieselben Abnehmer, nach denen sich die Knappheit richtet
    for(const DemandGroup& group : calcDemandGroups(player, *calculation.forecast, calculation.snapshot))
        add(group.wares, data_.FindGroup(group.wares), group.demand - group.supply);
    // Die Haushalte haben zu wenig verschiedene Waren: Ihnen fehlen Einheiten ihres Bedürfnisses
    for(const EconomyForecast::HouseholdSupply& entry : calculation.forecast->GetHouseholdSupplies())
    {
        const Need& need = getActiveContent().GetNeeds()[entry.need];
        const Amount units = entry.demand - entry.usable;
        Amount givesSum = 0, numWares = 0;
        for(const Need::Satisfier& satisfier : need.satisfiers)
        {
            if(satisfier.gives == 0)
                continue;
            add({satisfier.ware}, std::nullopt, units * 100 / static_cast<Amount>(satisfier.gives));
            givesSum += satisfier.gives;
            ++numWares;
        }
        if(givesSum > 0)
            add({}, data_.FindGroup(need.wares), units * 100 * numWares / givesSum);
    }
    // Wissensmedien: so viele, wie der laufenden Forschung Punkte fehlen
    const auto knowledge = calcKnowledgeDemand(player, *calculation.forecast, calculation.snapshot);
    for(const GoodType medium : getActiveContent().GetKnowledgeMedia())
    {
        const KnowledgePoints points = getActiveContent().GetKnowledgeOf(medium);
        for(const auto type : helpers::enumRange<KnowledgeType>())
        {
            const int64_t perPiece =
              points[type] > 0 ? getTenthsOfNewMedia(player, medium, type, AMOUNT_UNIT, AMOUNT_UNIT) : 0;
            if(perPiece > 0)
                add({medium}, std::nullopt, (knowledge[type].demand - knowledge[type].supply) * AMOUNT_UNIT / perPiece);
        }
    }
}

const PopulationBalance& WareGuide::GetPopulationBalance(const GamePlayer& player) const
{
    return GetCalculation(player).balance;
}

const EconomySnapshot& WareGuide::GetSnapshot(const GamePlayer& player) const
{
    return GetCalculation(player).snapshot;
}

std::optional<BuildingType> WareGuide::GetHouse() const
{
    const auto it =
      helpers::find_if(buildings_, [](const BuildingType bld) { return BuildingProperties::IsHouse(bld); });
    if(it == buildings_.end())
        return std::nullopt;
    return *it;
}

bool WareGuide::IsCoveredByGroup(const GamePlayer& player, const GoodType good) const
{
    const WareDistribution& distribution = player.GetWareDistribution();
    const unsigned scarcity = distribution.GetScarcity(good);
    return helpers::contains_if(groups_, [&](const WareGroup& group) {
        return helpers::contains(group.wares, good) && distribution.GetGroupScarcity(data_, group.idx) >= scarcity;
    });
}

namespace {
    /// Verbrauch der nächsten 10 Minuten, mindestens so viel wie in den letzten
    Amount getConsumption(const ForecastStatus& status)
    {
        return std::max(status.consumption, static_cast<Amount>(BALANCE_MINUTES) * status.consumptionPerMinute);
    }

    /// Der Bestand gilt für jetzt, die anderen Zahlen sind von der letzten Rechnung (alle 10 Sekunden). Wird dazwischen
    /// etwas verbraucht, stünde sonst „In stock: 1, Free: 2“ da
    void limitToStock(WareNumbers& numbers)
    {
        numbers.inWarehouses = std::min(numbers.inWarehouses, numbers.stock);
        numbers.free = std::min(numbers.free, static_cast<Amount>(numbers.stock) * AMOUNT_UNIT);
    }
} // namespace

WareNumbers WareGuide::CalcValues(const GamePlayer& player, const GoodType good) const
{
    const WareDistribution& distribution = player.GetWareDistribution();
    const ForecastStatus& status = GetCalculation(player).forecast->GetWare(good);
    WareNumbers result;
    result.stock = player.GetInventory()[good];
    result.inWarehouses = status.stock;
    result.free = distribution.GetNumber(good);
    limitToStock(result);
    result.worth = distribution.GetWorths().GetWorth(good);
    result.normalWorth = distribution.GetWorths().GetBase(good);
    result.parts = distribution.GetWorths().GetPriceParts(good);
    result.missing = GetCalculation(player).missing[good];
    result.scarcity = distribution.GetScarcity(good);
    result.consumption = getConsumption(status);
    result.production = status.production;
    result.mostStocked = good;
    return result;
}

WareNumbers WareGuide::CalcGroupValues(const GamePlayer& player, const unsigned group) const
{
    const WareDistribution& distribution = player.GetWareDistribution();
    const unsigned idx = groups_[group].idx;
    const ForecastStatus& status = GetCalculation(player).groups[idx];
    WareNumbers result;
    result.inWarehouses = status.stock;
    result.free = distribution.GetGroupNumber(idx);
    result.scarcity = distribution.GetGroupScarcity(data_, idx);
    result.consumption = getConsumption(status);
    result.production = status.production;
    result.worth = distribution.GetWorths().GetGroupWorth(groups_[group].wares);
    result.missing = GetCalculation(player).groupMissing[idx];
    unsigned highestStock = 0;
    for(const GoodType good : groups_[group].wares)
    {
        const unsigned stock = player.GetInventory()[good];
        result.stock += stock;
        if(result.mostStocked == GoodType::Nothing || stock > highestStock)
        {
            highestStock = stock;
            result.mostStocked = good;
        }
    }
    limitToStock(result);
    return result;
}

std::string WareGuide::DescribeNumbers(const WareNumbers& numbers)
{
    const auto toPieces = [](const Amount amount) { return std::to_string((amount + AMOUNT_UNIT / 2) / AMOUNT_UNIT); };
    std::string result = std::string(_("In stock:")) + " " + std::to_string(numbers.stock);
    if(numbers.inWarehouses != numbers.stock)
        result += " (" + std::to_string(numbers.inWarehouses) + " " + _("in warehouses") + ")";
    if(numbers.free < 0)
        result += "\n" + std::string(_("Missing right now:")) + " " + std::to_string(-toWholePieces(numbers.free));
    else
        result += "\n" + std::string(_("Free:")) + " " + std::to_string(toWholePieces(numbers.free));
    result += "\n" + std::string(_("Needed:")) + " " + formatScarcity(numbers.scarcity);
    result += "\n" + std::string(_("Next 10 min:")) + " " + toPieces(numbers.consumption) + " " + _("used") + ", "
              + toPieces(numbers.production) + " " + _("made");
    if(numbers.missing > 0)
    {
        // Mit einer Nachkommastelle, damit der Spieler nachrechnen kann
        std::ostringstream pieces;
        pieces.setf(std::ios::fixed);
        pieces.precision(numbers.missing < 10 * AMOUNT_UNIT ? 1 : 0);
        pieces << static_cast<double>(numbers.missing) / AMOUNT_UNIT;
        result += "\n" + std::string(_("Missing in the next 10 min:")) + " " + pieces.str() + " x "
                  + formatWorth(numbers.worth) + " = " + formatShortage(numbers.GetShortage()) + " " + _("worth");
    }
    return result;
}

std::string WareGuide::DescribePrice(const WareNumbers& numbers)
{
    std::string result = std::string(_("Worth now:")) + " " + formatWorth(numbers.worth);
    if(numbers.normalWorth <= 0)
        return result;
    result += "\n" + std::string(_("Normal price:")) + " " + formatWorth(numbers.normalWorth);
    std::string parts;
    const auto add = [&parts](const char* name, const Worth worth) {
        if(worth > 0)
            parts += (parts.empty() ? "" : ", ") + std::string(name) + " " + formatWorth(worth);
    };
    add(_("used wares"), numbers.parts.wares);
    add(_("work"), numbers.parts.work);
    add(_("building and land"), numbers.parts.building);
    add(_("way to the warehouse"), numbers.parts.transport);
    return parts.empty() ? result : result + "\n" + _("Made of:") + " " + parts;
}

std::vector<WareNeed> WareGuide::FindDemands(const GamePlayer& player) const
{
    const EconomyForecast& forecast = *GetCalculation(player).forecast;
    const WareDistribution& distribution = player.GetWareDistribution();
    const std::vector<DemandGroup> groups = calcDemandGroups(player, forecast, GetSnapshot(player));
    std::vector<WareNeed> result;
    for(const DemandGroup& group : groups)
    {
        const ForecastStatus status = forecast.GetGroup(group.wares);
        WareNeed need;
        need.wares = group.wares;
        need.demand = group.demand;
        need.supply = group.supply;
        need.waiting = status.countMissing;
        need.stock = status.stock;
        need.group = FindGroup(group.wares);
        // Gezeigt wird das Mittel der letzten Minute wie in allen anderen Fenstern, nicht der Augenblick
        if(need.group)
            need.scarcity = distribution.GetGroupScarcity(data_, groups_[*need.group].idx);
        else
        {
            unsigned highest = MIN_SCARCITY;
            for(const GoodType good : group.wares)
                highest = std::max(highest, distribution.GetScarcity(good));
            // Eine Ware ist so knapp wie der Abnehmer, dem sie am meisten fehlt. Ist das ein anderer, gilt hier der
            // Augenblick, höchstens der Wert der Ware
            const unsigned now = group.GetScarcity();
            const bool isScarcest = std::none_of(groups.begin(), groups.end(), [&](const DemandGroup& other) {
                return other.GetScarcity() > now && helpers::contains(other.wares, group.wares.front());
            });
            need.scarcity = isScarcest ? highest : std::min(highest, now);
        }
        result.push_back(std::move(need));
    }
    return result;
}

std::vector<WareNeed> WareGuide::FindDemandsOf(const GamePlayer& player, const GoodType good) const
{
    std::vector<WareNeed> result = FindDemands(player);
    helpers::erase_if(result, [good](const WareNeed& need) { return !helpers::contains(need.wares, good); });
    for(WareNeed& need : result)
        need.title = GetGroupTitle(need.wares);
    std::stable_sort(result.begin(), result.end(),
                     [](const WareNeed& lhs, const WareNeed& rhs) { return lhs.scarcity > rhs.scarcity; });
    return result;
}

std::vector<WareNeed> WareGuide::FindNeeds(const GamePlayer& player) const
{
    std::vector<WareNeed> result = FindDemands(player);
    // Wartet jetzt jemand, fehlt die Ware auch dann, wenn in den nächsten 10 Minuten genug hergestellt wird
    helpers::erase_if(result, [](const WareNeed& need) { return need.demand <= need.supply && need.waiting <= 0; });
    for(WareNeed& need : result)
        need.title = GetGroupTitle(need.wares);
    std::sort(result.begin(), result.end(), [](const WareNeed& lhs, const WareNeed& rhs) {
        const bool lhsWaits = lhs.waiting > 0, rhsWaits = rhs.waiting > 0;
        if(lhsWaits != rhsWaits)
            return lhsWaits;
        if(lhs.scarcity != rhs.scarcity)
            return lhs.scarcity > rhs.scarcity;
        // Gleich knapp (z. B. beide x10): zuerst, wovon mehr fehlt
        const Amount lhsMissing = lhs.demand - lhs.supply, rhsMissing = rhs.demand - rhs.supply;
        if(lhsMissing != rhsMissing)
            return lhsMissing > rhsMissing;
        return lhs.title < rhs.title;
    });
    // Zwei Abnehmer können Warengruppen mit demselben Namen haben (z. B. mit und ohne eine Ware, die ein früherer
    // Eingang nimmt). In der Anzeige genügt die dringendere
    std::vector<std::string> titles;
    helpers::erase_if(result, [&titles](const WareNeed& need) {
        if(helpers::contains(titles, need.title))
            return true;
        titles.push_back(need.title);
        return false;
    });
    return result;
}

std::vector<std::string> WareGuide::FindContradictions(const GamePlayer& player) const
{
    std::vector<std::string> result;
    const Calculation& calculation = GetCalculation(player);
    const WareDistribution& distribution = player.GetWareDistribution();
    const WareValues& worths = distribution.GetWorths();
    const auto expect = [&result](const bool isRight, const std::string& rule, const int64_t lhs, const int64_t rhs) {
        if(!isRight)
            result.push_back(rule + ": " + std::to_string(lhs) + " / " + std::to_string(rhs));
    };
    if(!worths.IsComputed())
        return result;
    // Waren und Gruppen: dieselben Zahlen, die Warenleiste und Fenster zeigen
    for(const GoodType good : wares_)
    {
        const WareNumbers numbers = CalcValues(player, good);
        const std::string name = getWareTitle(good);
        expect(numbers.inWarehouses <= numbers.stock, name + ": in warehouses more than in stock", numbers.inWarehouses,
               numbers.stock);
        expect(numbers.scarcity >= MIN_SCARCITY && numbers.scarcity <= MAX_SCARCITY, name + ": need out of range",
               numbers.scarcity, MAX_SCARCITY);
        expect(numbers.consumption >= 0 && numbers.production >= 0, name + ": negative use or production",
               numbers.consumption, numbers.production);
    }
    for(unsigned i = 0; i < groups_.size(); ++i)
    {
        const WareNumbers numbers = CalcGroupValues(player, i);
        const std::string& name = groups_[i].title;
        unsigned stock = 0, inWarehouses = 0, neediest = 0;
        Amount mostMissing = 0, mostShort = 0;
        for(const GoodType good : groups_[i].wares)
        {
            const WareNumbers ware = CalcValues(player, good);
            stock += ware.stock;
            inWarehouses += ware.inWarehouses;
            neediest = std::max(neediest, ware.scarcity);
            mostMissing = std::max(mostMissing, -ware.free);
            mostShort = std::max(mostShort, ware.missing);
        }
        expect(numbers.stock == stock, name + ": stock of the group and of its wares", numbers.stock, stock);
        expect(numbers.inWarehouses >= inWarehouses, name + ": warehouses of the group and of its wares",
               numbers.inWarehouses, inWarehouses);
        expect(numbers.scarcity <= neediest, name + ": the group is needed more than its neediest ware",
               numbers.scarcity, neediest);
        // Fehler bis 2026-12-27: „Fibers missing right now 70“, obwohl nur 6 angefragt waren. Was einem Abnehmer der
        // Gruppe fehlt, fehlt ihm von jeder ihrer Waren
        expect(numbers.missing <= mostShort, name + ": the group lacks more in 10 minutes than any of its wares",
               numbers.missing, mostShort);
        expect(-numbers.free <= mostMissing, name + ": the group is missing more than any of its wares",
               -toWholePieces(numbers.free), -toWholePieces(-mostMissing));
    }
    // Die gesuchtesten Waren: dieselbe Knappheit wie in der Warenverteilung
    for(const WareNeed& need : FindNeeds(player))
    {
        unsigned neediest = 0;
        for(const GoodType good : need.wares)
            neediest = std::max(neediest, distribution.GetScarcity(good));
        expect(need.scarcity <= neediest, need.title + ": \"Most needed\" and the distribution disagree", need.scarcity,
               neediest);
    }
    // Bauplätze: Ein Gebäude nimmt höchstens seinem Knoten und den Nachbarn den Platz, ein großes noch eine Reihe mehr
    for(const auto size : helpers::enumRange<PlaceSize>())
    {
        const unsigned places = worths.GetFreePlaces(size), nodes = worths.GetPlaceNodes(size);
        expect(places <= nodes, "More building places than points to build on", places, nodes);
        expect(nodes <= places * (size == PlaceSize::Large ? 19u : 7u), "Too few building places counted", places,
               nodes);
    }
    if(!usesPopulation(player.GetGameWorld()))
        return result;
    // Bevölkerung
    const Population& population = player.GetPopulation();
    const PopulationBalance& balance = calculation.balance;
    unsigned residents = population.GetNumHomeless(), idle = 0;
    for(const auto& dwelling : population.GetDwellings())
    {
        residents += dwelling->GetNumResidents();
        idle += dwelling->GetNumIdle();
        expect(dwelling->satisfaction <= 100u, "Satisfaction above 100%", dwelling->satisfaction, 100);
    }
    expect(residents == population.GetNumSettlers(), "Settlers and the residents of all homes",
           population.GetNumSettlers(), residents);
    expect(idle == population.GetNumIdle(), "Settlers without work and those at home", population.GetNumIdle(), idle);
    expect(idle <= residents, "More settlers without work than settlers", idle, residents);
    expect(balance.freeSettlers <= residents, "More free settlers than settlers", balance.freeSettlers, residents);
    expect(balance.freeBeds <= population.GetNumBeds(), "More free beds than beds", balance.freeBeds,
           population.GetNumBeds());
    expect(population.GetUnemployment() <= 100u, "Unemployment above 100%", population.GetUnemployment(), 100);
    const std::string consistency = population.CheckConsistency();
    if(!consistency.empty())
        result.push_back(consistency);
    return result;
}

} // namespace civ

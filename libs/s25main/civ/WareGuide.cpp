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
#include "civ/Identifiers.h"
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

WareGuide::WareGuide(const GameWorldBase& world)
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
    // Der Tag, den alle haben und der am wenigsten andere Waren trifft
    const Content& content = getActiveContent();
    std::string bestTag;
    std::size_t numBest = 0;
    for(const std::string& tag : content.GetTags(wares.front()))
    {
        if(!std::all_of(wares.begin(), wares.end(),
                        [&](const GoodType good) { return helpers::contains(content.GetTags(good), tag); }))
            continue;
        const std::size_t num = content.FindWares({tag}).size();
        if(bestTag.empty() || num < numBest)
        {
            bestTag = tag;
            numBest = num;
        }
    }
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
            const LuaWork* work = content.GetLuaWork(static_cast<BuildingType>(source.index));
            if(work && work->capture)
            {
                for(const unsigned idx : work->capture->animals)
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
            const civai::Recipe* graphRecipe = r < graphRecipes.size() ? &graph.GetRecipes()[graphRecipes[r]] : nullptr;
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
    const auto add = [this](const std::vector<GoodType>& wares) {
        if(wares.size() < 2u)
            return;
        // Dieselbe Gruppe mit und ohne eine Ware, die ein früherer Eingang nimmt, ist eine
        const std::string title = GetGroupTitle(wares);
        auto it = helpers::find_if(groups_, [&title](const WareGroup& group) { return group.title == title; });
        if(it == groups_.end())
            it = groups_.insert(groups_.end(), WareGroup{title, {}});
        for(const GoodType good : wares)
        {
            if(good != GoodType::Nothing && !helpers::contains(it->wares, good))
                it->wares.push_back(good);
        }
    };
    for(const std::vector<GoodType>& wares : world.GetDistributionData().consumers)
        add(wares);
    for(const BuildingType bld : buildings_)
    {
        for(const BuildingTools::Slot& slot : getActiveContent().GetBuildingTools(bld).slots)
            add({slot.wares.begin(), slot.wares.end()});
    }
    std::sort(groups_.begin(), groups_.end(),
              [](const WareGroup& lhs, const WareGroup& rhs) { return lhs.title < rhs.title; });
    // In der Reihenfolge des Nachschlagewerks
    for(WareGroup& group : groups_)
    {
        std::sort(group.wares.begin(), group.wares.end(), [this](const GoodType lhs, const GoodType rhs) {
            return std::find(wares_.begin(), wares_.end(), lhs) < std::find(wares_.begin(), wares_.end(), rhs);
        });
    }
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

namespace {
    /// Bedarf und Angebot jeder Gruppe des Spielers, ohne Titel. Dieselbe Rechnung wie die Gesamtverteilung
    /// (WareDistribution::Update), nur zum Anzeigen
    std::vector<WareNeed> findDemands(const GamePlayer& player)
    {
        const GameWorldBase& world = player.GetGameWorld();
        const auto forecast = std::make_unique<EconomyForecast>(world.GetDistributionData().graph);
        forecast->Compute(player, world.GetEvMgr().GetCurrentGF(), takeEconomySnapshot(player),
                          getForecastExtra(player));
        std::vector<WareNeed> result;
        for(const DemandGroup& group : calcDemandGroups(player, *forecast))
        {
            const ForecastStatus status = forecast->GetGroup(group.wares);
            WareNeed need;
            need.wares = group.wares;
            need.demand = group.demand;
            need.supply = group.supply;
            need.waiting = status.countMissing;
            need.scarcity = group.GetScarcity();
            need.stock = status.stock;
            result.push_back(std::move(need));
        }
        return result;
    }
} // namespace

WareGroupValues WareGuide::CalcGroupValues(const GamePlayer& player, const unsigned group) const
{
    const unsigned interval = player.GetGameWorld().GetEvMgr().GetCurrentGF() / DISTRIBUTION_INTERVAL;
    if(!groupScarcities_ || groupScarcities_->player != player.GetPlayerId() || groupScarcities_->interval != interval)
    {
        groupScarcities_ = GroupScarcities{player.GetPlayerId(), interval, {}};
        for(const WareNeed& need : findDemands(player))
        {
            if(need.wares.size() < 2u)
                continue;
            unsigned& scarcity = groupScarcities_->values[GetGroupTitle(need.wares)];
            scarcity = std::max(scarcity, need.scarcity);
        }
    }
    const WareDistribution& distribution = player.GetWareDistribution();
    WareGroupValues result;
    unsigned lowest = MAX_SCARCITY, highestStock = 0;
    for(const GoodType good : groups_[group].wares)
    {
        const unsigned stock = player.GetInventory()[good];
        result.stock += stock;
        result.free += distribution.GetNumber(good);
        result.worth = std::max(result.worth, distribution.GetWorths().GetWorth(good));
        lowest = std::min(lowest, distribution.GetScarcity(good));
        if(result.mostStocked == GoodType::Nothing || stock > highestStock)
        {
            highestStock = stock;
            result.mostStocked = good;
        }
    }
    const auto it = groupScarcities_->values.find(groups_[group].title);
    result.scarcity = it != groupScarcities_->values.end() ? it->second : lowest;
    return result;
}

std::vector<WareNeed> WareGuide::FindDemandsOf(const GamePlayer& player, const GoodType good) const
{
    std::vector<WareNeed> result = findDemands(player);
    helpers::erase_if(result, [good](const WareNeed& need) { return !helpers::contains(need.wares, good); });
    for(WareNeed& need : result)
        need.title = GetGroupTitle(need.wares);
    std::stable_sort(result.begin(), result.end(),
                     [](const WareNeed& lhs, const WareNeed& rhs) { return lhs.scarcity > rhs.scarcity; });
    return result;
}

std::vector<WareNeed> WareGuide::FindNeeds(const GamePlayer& player) const
{
    std::vector<WareNeed> result = findDemands(player);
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

} // namespace civ

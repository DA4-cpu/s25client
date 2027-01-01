// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CivContentDesc.h"
#include "WorldDescription.h"
#include "lua/CheckedLuaTable.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
bool isValidIdentifier(const std::string& name)
{
    if(name.empty())
        return false;
    for(const char c : name)
    {
        const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if(!valid)
            return false;
    }
    return true;
}

std::string readIdentifier(CheckedLuaTable& luaData, const char* what)
{
    const auto name = luaData.getOrThrow<std::string>("name");
    if(!isValidIdentifier(name))
    {
        throw GameDataError(std::string(what) + " '" + name
                            + "': name may only contain letters A-Z, digits and underscores (no umlauts or spaces)");
    }
    return name;
}

std::vector<std::string> readTagList(CheckedLuaTable& luaData, const char* field, const std::string& context)
{
    const auto tags = luaData.getOrDefault(field, std::vector<std::string>());
    for(const std::string& tag : tags)
    {
        if(tag.empty())
            throw GameDataError(context + ": empty tag in '" + field + "'");
    }
    return tags;
}
} // namespace

unsigned parseHundredths(const double value, const double min, const double max, const std::string& context)
{
    // Kommazahlen nur hier: Das Spiel rechnet mit ganzen Hundertsteln, damit alle Computer dasselbe Ergebnis haben
    const double hundredths = value * 100;
    if(!(value >= min) || value > max || std::abs(hundredths - std::round(hundredths)) > 1e-6)
    {
        const auto toText = [](const double number) {
            std::ostringstream text;
            text << number;
            return text.str();
        };
        throw GameDataError(context + " must be in [" + toText(min) + ", " + toText(max) + "] with at most 2 decimals");
    }
    return static_cast<unsigned>(std::lround(hundredths));
}

namespace {
/// Größtes Volumen einer Ware und größte Tragkraft
constexpr double MIN_VOLUME = 0.05, MAX_VOLUME = 100;

/// Liest climate = { temperature = {60, 100}, humidity = {10, 70} } und grazes = { "GrasslandDeposit" } einer Ware, die
/// ein Zuchttier ist
void readAnimalCare(CheckedLuaTable& luaData, AnimalCareDesc& care, const std::string& context)
{
    if(const auto climateTable = luaData.getOptional<kaguya::LuaTable>("climate"))
    {
        CheckedLuaTable data(*climateTable);
        const auto readRange = [&](const std::string& key, std::optional<std::pair<unsigned, unsigned>>& range) {
            const auto values = data.getOptional<std::vector<unsigned>>(key);
            if(!values)
                return;
            if(values->size() != 2u || (*values)[0] > (*values)[1] || (*values)[1] > 100u)
            {
                throw GameDataError(context + ": " + key
                                    + " of climate must be two numbers from 0 to 100, e.g. { 60, 100 }");
            }
            range = std::make_pair((*values)[0], (*values)[1]);
        };
        readRange("temperature", care.temperature);
        readRange("humidity", care.humidity);
        readRange("height", care.height);
        data.checkUnused();
    }
    if(const auto grazes = luaData.getOptional<std::vector<std::string>>("grazes"))
        care.grazes = *grazes;
}

/// volume und walks einer Ware
template<class T_Desc>
void readVolume(CheckedLuaTable& luaData, T_Desc& desc, const std::string& context)
{
    if(const auto volume = luaData.getOptional<double>("volume"))
        desc.volume = parseHundredths(*volume, MIN_VOLUME, MAX_VOLUME, context + ": volume");
    desc.walks = luaData.getOrDefault("walks", false);
    readAnimalCare(luaData, desc.care, context);
}
} // namespace

namespace {
/// fuel = { tags = "Grain", amount = 1, per = 600 } eines Transportmittels oder Werkzeugs
std::optional<FuelDesc> readFuel(CheckedLuaTable& luaData, const std::string& context)
{
    const auto fuelTable = luaData.getOptional<kaguya::LuaTable>("fuel");
    if(!fuelTable)
        return std::nullopt;
    const std::string fuelContext = context + ", fuel";
    CheckedLuaTable data(*fuelTable);
    const auto tags = data.getOptional<kaguya::LuaRef>("tags");
    if(!tags)
        throw GameDataError(fuelContext + " needs tags, e.g. { tags = \"Grain\", amount = 1, per = 600 }");
    FuelDesc result;
    result.tags = parseTagQuery(*tags, fuelContext);
    result.amount = parseHundredths(data.getOrDefault("amount", 1.), 0.01, 100, fuelContext + ": amount");
    data.getOrThrow(result.per, "per");
    if(result.per == 0 || result.per > 1000000)
        throw GameDataError(fuelContext + ": per must be in [1, 1000000]");
    data.checkUnused();
    return result;
}
} // namespace

WareVolumesDesc::WareVolumesDesc(const kaguya::LuaTable& luaTable)
{
    const std::string context = "Volumes of the wares (rttr:SetVolumes)";
    for(const kaguya::LuaRef& key : luaTable.keys())
    {
        if(key.type() == kaguya::LuaRef::TYPE_NUMBER)
            continue;
        if(key.type() != kaguya::LuaRef::TYPE_STRING)
            throw GameDataError(context + ": every key must be default, tools or missing");
        const std::string name = key.get<std::string>();
        const kaguya::LuaRef value = luaTable[name];
        if(name != "default" && name != "tools")
            throw GameDataError(context + ": unknown field '" + name + "'");
        if(value.type() != kaguya::LuaRef::TYPE_NUMBER)
            throw GameDataError(context + ": " + name + " must be a number");
        const unsigned volume = parseHundredths(value.get<double>(), MIN_VOLUME, MAX_VOLUME, context + ": " + name);
        if(name == "default")
            defaultVolume = volume;
        else
            tools = volume;
    }
    // Die Einträge der Reihe nach: Der erste passende gilt
    for(int i = 1;; ++i)
    {
        const kaguya::LuaRef entry = luaTable[i];
        if(entry.isNilref())
            break;
        const std::string entryContext = context + ", entry " + std::to_string(i);
        if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
            throw GameDataError(entryContext + " must be a table like { tags = \"Wood\", volume = 2 }");
        CheckedLuaTable data(entry.get<kaguya::LuaTable>());
        const auto tags = data.getOptional<kaguya::LuaRef>("tags");
        const auto volume = data.getOptional<double>("volume");
        if(!tags || !volume)
            throw GameDataError(entryContext + " needs tags and volume");
        data.checkUnused();
        entries.emplace_back(parseTagQuery(*tags, entryContext),
                             parseHundredths(*volume, MIN_VOLUME, MAX_VOLUME, entryContext + ": volume"));
    }
}

TransportGearDesc::TransportGearDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    luaData.getOrThrow(ware, "ware");
    const std::string context = "Transport gear '" + ware + "'";
    const auto readCapacity = [&](CheckedLuaTable& data, const std::string& where) {
        double value;
        data.getOrThrow(value, "capacity");
        return parseHundredths(value, 0.1, MAX_VOLUME, where + ": capacity");
    };
    const auto readSpeed = [&](CheckedLuaTable& data, const std::string& where) {
        const unsigned result = data.getOrDefault("speed", 100u);
        if(result < 25 || result > 300)
            throw GameDataError(where + ": speed must be in [25, 300] (percent)");
        return result;
    };
    if(const auto pullTable = luaData.getOptional<kaguya::LuaTable>("pull"))
    {
        const std::string pullContext = context + ", pull";
        CheckedLuaTable data(*pullTable);
        GearPullDesc desc;
        desc.capacity = readCapacity(data, pullContext);
        desc.speed = readSpeed(data, pullContext);
        desc.fuel = readFuel(data, pullContext);
        data.checkUnused();
        pull = desc;
    }
    // Ohne capacity trägt es nichts auf dem Rücken, es zieht nur (Ox)
    if(!pull || luaData.getOptional<double>("capacity"))
        capacity = readCapacity(luaData, context);
    speed = readSpeed(luaData, context);
    luaData.getOrThrow(durability, "durability");
    if(durability == 0 || durability > 1000000)
        throw GameDataError(context + ": durability must be in [1, 1000000] (nodes)");
    fuel = readFuel(luaData, context);
    animal = luaData.getOrDefault("animal", std::string());
    if(!animal.empty() && animal != "Donkey")
        throw GameDataError(context + ": animal must be \"Donkey\"");
    tint = luaData.getOrDefault("tint", tint);
    if(tint > 0xFFFFFF)
        throw GameDataError(context + ": tint must be a color like 0xB07040");
    luaData.checkUnused();
}

/// Warenarten: "Wood", { "Food", "Ingredient" } oder mit Werten für die Bedürfnisse { "Ingredient", { "Food", gives =
/// 0.5, slots = 0.5 } }
static std::vector<std::string> parseKind(const kaguya::LuaRef& value, std::map<std::string, NeedValue>& needValues,
                                          const std::string& context)
{
    if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        return parseTagQuery(value, context);
    std::vector<std::string> result;
    const auto table = value.get<kaguya::LuaTable>();
    for(const kaguya::LuaRef& key : table.keys())
    {
        // Eine Tabelle zu wenig: kind = { "Food", gives = 0.5 }
        if(key.type() != kaguya::LuaRef::TYPE_NUMBER)
        {
            throw GameDataError(context + ": '" + key.get<std::string>()
                                + "' belongs into its own table: kind = { { \"Food\", gives = 0.5 } }");
        }
    }
    for(const kaguya::LuaRef& entry : table.values())
    {
        if(entry.type() == kaguya::LuaRef::TYPE_STRING)
        {
            result.push_back(entry.get<std::string>());
            continue;
        }
        if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
            throw GameDataError(context + ": must be a tag or a list of tags");
        const auto entryTable = entry.get<kaguya::LuaTable>();
        NeedValue needValue;
        std::string tag;
        for(const kaguya::LuaRef& key : entryTable.keys())
        {
            const kaguya::LuaRef field = entryTable[key];
            if(key.type() == kaguya::LuaRef::TYPE_NUMBER)
            {
                if(!tag.empty() || field.type() != kaguya::LuaRef::TYPE_STRING)
                    throw GameDataError(context + ": a table needs exactly one tag, e.g. { \"Food\", gives = 0.5 }");
                tag = field.get<std::string>();
                continue;
            }
            const std::string name = key.get<std::string>();
            const double number = field.type() == kaguya::LuaRef::TYPE_NUMBER ? field.get<double>() : -1.;
            if(name == "gives")
                needValue.gives = parseHundredths(number, 0.01, 100, context + ": gives");
            else if(name == "slots")
                needValue.slots = static_cast<int>(parseHundredths(number, 0.01, 10, context + ": slots")) * 10;
            else
                throw GameDataError(context + ": unknown field '" + name + "' (only gives and slots)");
        }
        if(tag.empty())
            throw GameDataError(context + ": a table needs exactly one tag, e.g. { \"Food\", gives = 0.5 }");
        result.push_back(tag);
        needValues[tag] = needValue;
    }
    if(result.empty() || helpers::contains(result, std::string()))
        throw GameDataError(context + ": empty tag");
    return result;
}

BuiltinWareDesc parseBuiltinWare(const kaguya::LuaTable& luaTable, const std::string& ware)
{
    const std::string context = "Built-in ware '" + ware + "' (rttr:SetWare)";
    CheckedLuaTable luaData(luaTable);
    BuiltinWareDesc result;
    if(const auto name = luaData.getOptional<std::string>("name"))
    {
        if(!isValidIdentifier(*name))
        {
            throw GameDataError(context + ": name '" + *name
                                + "' may only contain letters A-Z, digits and underscores (no umlauts or spaces)");
        }
        result.name = *name;
    }
    if(const auto kindValue = luaData.getOptional<kaguya::LuaRef>("kind"))
        result.kind = parseKind(*kindValue, result.needValues, context + ", kind");
    result.properties = readTagList(luaData, "properties", context);
    readVolume(luaData, result, context);
    luaData.checkUnused();
    return result;
}

TagQuery parseTagQuery(const kaguya::LuaRef& value, const std::string& context)
{
    TagQuery result;
    if(value.type() == kaguya::LuaRef::TYPE_STRING)
        result.push_back(value.get<std::string>());
    else if(value.type() == kaguya::LuaRef::TYPE_TABLE)
    {
        const auto table = value.get<kaguya::LuaTable>();
        for(const kaguya::LuaRef& entry : table.values())
        {
            if(entry.type() != kaguya::LuaRef::TYPE_STRING)
                throw GameDataError(context + ": tag lists may only contain strings");
            result.push_back(entry.get<std::string>());
        }
    } else
        throw GameDataError(context + ": expected a tag (string) or a list of tags");
    if(result.empty())
        throw GameDataError(context + ": empty list of tags");
    for(const std::string& tag : result)
    {
        if(tag.empty())
            throw GameDataError(context + ": empty tag");
    }
    return result;
}

namespace {
/// Liest Kosteneinträge (Baukosten, Warenkosten einer Technologie): { Boards = 2 } oder { { tags = ..., amount = 2 } }
std::vector<CostDesc> parseCostEntries(const kaguya::LuaRef& value, const unsigned maxAmount,
                                       const std::string& context)
{
    if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        throw GameDataError(context
                            + ": expected a table like { Boards = 2 } or { { tags = \"Bretter\", amount = 2 } }");
    const auto table = value.get<kaguya::LuaTable>();
    std::vector<CostDesc> result;
    const auto readAmount = [&context, maxAmount](const kaguya::LuaRef& amountValue) {
        if(amountValue.type() != kaguya::LuaRef::TYPE_NUMBER)
            throw GameDataError(context + ": the amount must be a number");
        const int amount = amountValue.get<int>();
        if(amount <= 0 || amount > static_cast<int>(maxAmount))
            throw GameDataError(context + ": the amount must be in [1, " + std::to_string(maxAmount) + "]");
        return static_cast<unsigned>(amount);
    };
    std::vector<std::string> keys;
    unsigned numIndexed = 0;
    for(const kaguya::LuaRef& key : table.keys<kaguya::LuaRef>())
    {
        if(key.type() == kaguya::LuaRef::TYPE_STRING)
            keys.push_back(key.get<std::string>());
        else if(key.type() == kaguya::LuaRef::TYPE_NUMBER)
            ++numIndexed;
        else
            throw GameDataError(context + ": unexpected key");
    }
    if(!keys.empty() && numIndexed > 0)
        throw GameDataError(context + ": use either { Boards = 2 } or { { tags = ..., amount = ... } }, not both");
    // Short form: tag -> amount (a lua table has no order, so alphabetical)
    std::sort(keys.begin(), keys.end());
    for(const std::string& key : keys)
    {
        if(key.empty())
            throw GameDataError(context + ": empty tag");
        result.push_back(CostDesc{{key}, readAmount(table[key])});
    }
    // Long form: list of { tags = ..., amount = ... } in this order
    for(unsigned i = 1; i <= numIndexed; ++i)
    {
        const kaguya::LuaRef entry = table[i];
        if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
            throw GameDataError(context + ": every entry must be a table like { tags = \"Bretter\", amount = 2 }");
        CheckedLuaTable entryData(entry.get<kaguya::LuaTable>());
        const auto tagsValue = entryData.getOptional<kaguya::LuaRef>("tags");
        if(!tagsValue)
            throw GameDataError(context + ": tags of an entry are missing");
        CostDesc desc;
        desc.tags = parseTagQuery(*tagsValue, context);
        const auto amountValue = entryData.getOptional<kaguya::LuaRef>("amount");
        if(!amountValue)
            throw GameDataError(context + ": amount of an entry is missing");
        desc.amount = readAmount(*amountValue);
        entryData.checkUnused();
        result.push_back(std::move(desc));
    }
    return result;
}
} // namespace

std::vector<CostDesc> parseTechnologyCost(const kaguya::LuaRef& value, const std::string& context)
{
    return parseCostEntries(value, MAX_TECHNOLOGY_COST, context);
}

std::vector<CostDesc> parseBuildingCost(const kaguya::LuaRef& value, const std::string& context)
{
    std::vector<CostDesc> result = parseCostEntries(value, MAX_TOTAL_COST, context);
    if(result.empty())
        throw GameDataError(context + ": no construction material given");
    if(result.size() > MAX_COST_ENTRIES)
        throw GameDataError(context + ": at most " + std::to_string(MAX_COST_ENTRIES) + " materials are possible");
    unsigned total = 0;
    for(const CostDesc& entry : result)
        total += entry.amount;
    if(total > MAX_TOTAL_COST)
        throw GameDataError(context + ": at most " + std::to_string(MAX_TOTAL_COST) + " wares in total are possible");
    return result;
}

unsigned parseOutputRatio(const double value, const std::string& context)
{
    if(!(value >= 0 && value <= MAX_OUTPUT_RATIO / 100.))
        throw GameDataError(context + ": outputRatio must be in [0, " + std::to_string(MAX_OUTPUT_RATIO / 100) + "]");
    return static_cast<unsigned>(std::lround(value * 100));
}

BuildingToolsDesc parseBuildingTools(const kaguya::LuaTable& luaTable, const std::string& context)
{
    CheckedLuaTable luaData(luaTable);
    BuildingToolsDesc result;
    result.baseSpeed = luaData.getOrDefault("baseSpeed", 0u);
    if(result.baseSpeed > 1000)
        throw GameDataError(context + ": baseSpeed must be in [0, 1000] (percent)");
    if(const auto toolTable = luaData.getOptional<kaguya::LuaTable>("tools"))
    {
        for(const kaguya::LuaRef& entry : toolTable->values())
            result.tools.push_back(parseTagQuery(entry, context + ", tools"));
    }
    if(result.tools.size() > MAX_BUILDING_TOOLS)
        throw GameDataError(context + ": at most " + std::to_string(MAX_BUILDING_TOOLS) + " tools are possible");
    if(result.tools.empty() && result.baseSpeed == 0)
        throw GameDataError(context + ": without tools baseSpeed must be > 0 (otherwise it never works)");
    luaData.checkUnused();
    return result;
}

ToolMaterialDesc::ToolMaterialDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Tool material");
    title = luaData.getOrDefault("title", name);
    luaData.checkUnused();
}

namespace {
/// A ratio of a tool: a number (for everything, returned) or a table tag -> number (byTag). In hundredths, at most
/// maxValue in both directions
int parseToolRatio(const kaguya::LuaRef& value, std::vector<std::pair<std::string, int>>& byTag,
                   const unsigned maxValue, const std::string& context)
{
    const auto toHundredths = [&](const kaguya::LuaRef& number) {
        if(number.type() != kaguya::LuaRef::TYPE_NUMBER)
            throw GameDataError(context + ": expected a number or a table like { Coal = -0.25 }");
        const double ratio = number.get<double>();
        if(!(std::abs(ratio) <= maxValue))
            throw GameDataError(context + ": must be in [-" + std::to_string(maxValue) + ", " + std::to_string(maxValue)
                                + "]");
        return static_cast<int>(std::lround(ratio * 100));
    };
    if(value.type() != kaguya::LuaRef::TYPE_TABLE)
        return toHundredths(value);
    const auto table = value.get<kaguya::LuaTable>();
    for(const kaguya::LuaRef& key : table.keys())
    {
        if(key.type() != kaguya::LuaRef::TYPE_STRING || key.get<std::string>().empty())
            throw GameDataError(context + ": every key must be a tag, e.g. { Coal = -0.25 }");
        const std::string tag = key.get<std::string>();
        byTag.emplace_back(tag, toHundredths(table[tag]));
    }
    // A lua table has no order
    std::sort(byTag.begin(), byTag.end());
    if(byTag.empty())
        throw GameDataError(context + ": the table is empty");
    return 0;
}

/// Liest eine Zahl über 0 als Hundertstel (1.5 -> 150), höchstens maxHundredths
unsigned readHundredths(const kaguya::LuaRef& value, const unsigned maxHundredths, const std::string& what,
                        const std::string& context)
{
    if(value.type() != kaguya::LuaRef::TYPE_NUMBER || !(value.get<double>() > 0)
       || value.get<double>() * 100 > maxHundredths)
    {
        throw GameDataError(context + ": " + what + " must be a number above 0 and at most "
                            + std::to_string(maxHundredths / 100u));
    }
    const auto result = static_cast<unsigned>(std::lround(value.get<double>() * 100));
    if(result == 0)
        throw GameDataError(context + ": " + what + " must be at least 0.01");
    return result;
}

/// Ein Eintrag von outputs: eine Tag-Abfrage ("CopperSpear", { "Saw", "Copper" }), dahinter Felder:
/// { "CopperSword", steps = 1.5, technology = "smithing" }. In einer Gruppe (recipes) auch eine feste Menge
/// { "WoodenBucket", amount = 0.9 } und die gefällte Baumart { "BirchBark", tree = "Birch" }
OutputDesc parseOutput(const kaguya::LuaRef& value, const bool inRecipe, const std::string& context)
{
    OutputDesc result;
    bool hasFields = false;
    if(value.type() == kaguya::LuaRef::TYPE_TABLE)
    {
        for(const kaguya::LuaRef& key : value.get<kaguya::LuaTable>().keys())
            hasFields |= key.type() == kaguya::LuaRef::TYPE_STRING;
    }
    if(!hasFields)
    {
        result.tags = parseTagQuery(value, context);
        return result;
    }
    const auto table = value.get<kaguya::LuaTable>();
    for(unsigned i = 1; !table[i].isNilref(); ++i)
    {
        if(table[i].type() != kaguya::LuaRef::TYPE_STRING || table[i].get<std::string>().empty())
            throw GameDataError(context + ": tag lists may only contain strings");
        result.tags.push_back(table[i].get<std::string>());
    }
    if(result.tags.empty())
        throw GameDataError(context + ": the product is missing, e.g. { \"CopperSword\", steps = 1.5 }");
    bool hasSteps = false;
    for(const kaguya::LuaRef& key : table.keys())
    {
        if(key.type() != kaguya::LuaRef::TYPE_STRING)
            continue;
        const std::string field = key.get<std::string>();
        const kaguya::LuaRef fieldValue = table[field];
        if(field == "steps")
        {
            hasSteps = true;
            result.steps = readHundredths(fieldValue, 9900, "steps (work steps of the product)", context);
        } else if(field == "technology")
        {
            if(fieldValue.type() != kaguya::LuaRef::TYPE_STRING || fieldValue.get<std::string>().empty())
                throw GameDataError(context + ": technology must be the name of a technology (techtree.lua)");
            result.technology = fieldValue.get<std::string>();
        } else if(field == "amount" || field == "tree" || field == "animal" || field == "byproduct")
        {
            // Ohne Gruppen wählt das Gebäude je Arbeitsschritt eins seiner Produkte. Mehrere zugleich gibt es nur in
            // einer Gruppe: der Hinweis dazu, damit niemand den Eimer als Wahl neben dem Essen angibt
            if(!inRecipe)
            {
                throw GameDataError(context + ": '" + field
                                    + "' is only possible in recipes = { { inputs = { ... }, outputs = { ... } } }: "
                                      "there a work step makes all outputs of its recipe. In outputs of the building "
                                      "a work step makes only one of them");
            }
            if(field == "amount")
                result.fixedAmount =
                  readHundredths(fieldValue, MAX_FIXED_AMOUNT, "amount (wares per work step)", context);
            else if(field == "tree")
                result.trees = parseTagQuery(fieldValue, context + ", tree");
            else if(field == "byproduct")
            {
                if(fieldValue.type() != kaguya::LuaRef::TYPE_BOOLEAN)
                    throw GameDataError(context + ": byproduct must be true or false");
                result.byproduct = fieldValue.get<bool>();
            } else
                result.animals = parseTagQuery(fieldValue, context + ", animal");
        } else
            throw GameDataError(context + ": unknown field '" + field + "'");
    }
    if(hasSteps && result.fixedAmount > 0)
    {
        throw GameDataError(context
                            + ": use either steps (work steps per ware, outputRatio and tools count) or amount "
                              "(wares per work step, always the same), not both");
    }
    return result;
}
} // namespace

ToolDesc::ToolDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    luaData.getOrThrow(ware, "ware");
    const std::string context = "Tool '" + ware + "'";
    luaData.getOrThrow(material, "material");
    luaData.getOrThrow(durability, "durability");
    luaData.getOrThrow(speed, "speed");
    if(durability == 0 || durability > 60000)
        throw GameDataError(context + ": durability must be in [1, 60000] (work steps)");
    if(speed > 1000)
        throw GameDataError(context + ": speed must be in [0, 1000] (percent)");
    if(const auto ratio = luaData.getOptional<kaguya::LuaRef>("outputRatio"))
        outputRatio = parseToolRatio(*ratio, outputRatioByTag, MAX_OUTPUT_RATIO / 100, context + ", outputRatio");
    if(const auto ratio = luaData.getOptional<kaguya::LuaRef>("inputRatio"))
        inputRatio = parseToolRatio(*ratio, inputRatioByTag, 99, context + ", inputRatio");
    fuel = readFuel(luaData, context);
    luaData.checkUnused();
}

namespace {
/// Wissenspunktefaktor (mediaFactor) in Zehnteln: 0.5 -> 5
unsigned parseMediaFactor(const double value, const std::string& context)
{
    const double tenths = value * 10;
    if(!(value >= 0) || value > 10 || std::abs(tenths - std::round(tenths)) > 1e-6)
        throw GameDataError(context + ": mediaFactor must be in [0, 10] with at most one decimal, e.g. 0.5");
    return static_cast<unsigned>(std::lround(tenths));
}
} // namespace

WareDesc::WareDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Ware");
    const std::string context = "Ware '" + name + "'";
    title = luaData.getOrDefault("title", name);
    if(const auto kindValue = luaData.getOptional<kaguya::LuaRef>("kind"))
        kind = parseKind(*kindValue, needValues, context + ", kind");
    properties = readTagList(luaData, "properties", context);
    luaData.getOrThrow(look, "look");
    luaData.getOrThrow(transport, "transport");
    if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
        knowledge = parseKnowledge(*knowledgeTable, false, context);
    if(const auto factorTable = luaData.getOptional<kaguya::LuaTable>("mediaFactor"))
    {
        if(std::all_of(knowledge.begin(), knowledge.end(), [](const int points) { return points == 0; }))
            throw GameDataError(context + ": mediaFactor needs knowledge points (knowledge = { LWP = 1 })");
        for(const std::string& building : factorTable->keys<std::string>())
        {
            const kaguya::LuaRef value = (*factorTable)[building];
            if(value.type() != kaguya::LuaRef::TYPE_NUMBER)
                throw GameDataError(context + ": mediaFactor of '" + building + "' must be a number");
            mediaFactor[building] = parseMediaFactor(value.get<double>(), context + ", building '" + building + "'");
        }
        if(mediaFactor.empty())
            throw GameDataError(context + ": mediaFactor is empty (e.g. { Storehouse = 1, Library = 0 })");
    }
    readVolume(luaData, *this, context);
    luaData.checkUnused();
}

namespace {
/// An entry of inputs: a tag query ("Bones", { "Bretter", "Nadelholz" }) or { tags = ..., amount = 0.5, storage = 6 }
InputDesc parseInput(const kaguya::LuaRef& value, const std::string& context)
{
    InputDesc result;
    if(value.type() != kaguya::LuaRef::TYPE_TABLE)
    {
        result.tags = parseTagQuery(value, context);
        return result;
    }
    const auto table = value.get<kaguya::LuaTable>();
    const kaguya::LuaRef tagsRef = table["tags"];
    if(tagsRef.isNilref())
    {
        result.tags = parseTagQuery(value, context);
        return result;
    }
    CheckedLuaTable data(table);
    result.tags = parseTagQuery(*data.getOptional<kaguya::LuaRef>("tags"), context);
    if(const auto amount = data.getOptional<double>("amount"))
    {
        if(!(*amount > 0) || *amount > 99)
            throw GameDataError(context + ": amount must be above 0 and at most 99 (wares per work step)");
        result.amount = static_cast<unsigned>(std::lround(*amount * 100));
        if(result.amount == 0)
            throw GameDataError(context + ": amount must be at least 0.01");
    }
    // Menge je Tag: amounts = { Wool = 0.5 }. Jeder Schlüssel ist ein Tag, jeder Wert Waren je Arbeitsschritt wie
    // amount. Welche Waren des Eingangs ein Tag trifft, steht erst beim Auflösen der Tags fest (civ::Content)
    if(const auto amountsRef = data.getOptional<kaguya::LuaRef>("amounts"))
    {
        if(amountsRef->type() != kaguya::LuaRef::TYPE_TABLE)
            throw GameDataError(context + ": amounts must be a table like { Wool = 0.5 }");
        const auto amountsTable = amountsRef->get<kaguya::LuaTable>();
        for(const kaguya::LuaRef& key : amountsTable.keys())
        {
            if(key.type() != kaguya::LuaRef::TYPE_STRING || key.get<std::string>().empty())
                throw GameDataError(context + ": every key of amounts must be a tag, e.g. { Wool = 0.5 }");
            const std::string tag = key.get<std::string>();
            const kaguya::LuaRef tagAmount = amountsTable[tag];
            if(tagAmount.type() != kaguya::LuaRef::TYPE_NUMBER || !(tagAmount.get<double>() > 0)
               || tagAmount.get<double>() > 99)
            {
                throw GameDataError(context + ": amounts of '" + tag
                                    + "' must be above 0 and at most 99 (wares per work step)");
            }
            const auto hundredths = static_cast<unsigned>(std::lround(tagAmount.get<double>() * 100));
            if(hundredths == 0)
                throw GameDataError(context + ": amounts of '" + tag + "' must be at least 0.01");
            result.amounts.emplace_back(tag, hundredths);
        }
        // Eine Lua-Tabelle hat keine Reihenfolge
        std::sort(result.amounts.begin(), result.amounts.end());
        if(result.amounts.empty())
            throw GameDataError(context + ": amounts is empty");
    }
    if(const auto storage = data.getOptional<unsigned>("storage"))
    {
        if(*storage == 0 || *storage > 99)
            throw GameDataError(context + ": storage of an input must be in [1, 99]");
        result.storage = *storage;
    }
    result.surplusOnly = data.getOrDefault("surplusOnly", false);
    result.separate = data.getOrDefault("separate", false);
    result.graze = data.getOrDefault("graze", false);
    data.checkUnused();
    return result;
}

/// Liest die Eingänge (inputs) eines Gebäudes oder einer Gruppe
std::vector<InputDesc> parseInputs(const kaguya::LuaTable& table, const std::string& context)
{
    std::vector<InputDesc> result;
    for(const kaguya::LuaRef& entry : table.values())
        result.push_back(parseInput(entry, context));
    if(result.size() > MAX_WORKSHOP_INPUTS)
        throw GameDataError(context + ": at most " + std::to_string(MAX_WORKSHOP_INPUTS) + " inputs are possible");
    return result;
}

/// Liest die Produkte (outputs) eines Gebäudes oder einer Gruppe
std::vector<OutputDesc> parseOutputs(const kaguya::LuaTable& table, const bool inRecipe, const std::string& context)
{
    std::vector<OutputDesc> result;
    for(const kaguya::LuaRef& entry : table.values())
        result.push_back(parseOutput(entry, inRecipe, context));
    if(result.empty())
        throw GameDataError(context + " is empty");
    if(result.size() > MAX_WORKSHOP_OUTPUTS)
    {
        throw GameDataError(context + ": at most " + std::to_string(MAX_WORKSHOP_OUTPUTS) + " entries are possible");
    }
    return result;
}

/// Liest die Gruppen eines Gebäudes: recipes = { { inputs = { ... }, outputs = { ... } }, ... }
std::vector<RecipeDesc> parseRecipes(const kaguya::LuaTable& table, const std::string& context)
{
    std::vector<RecipeDesc> result;
    for(const kaguya::LuaRef& entry : table.values())
    {
        const std::string recipeContext = context + ", recipe " + std::to_string(result.size() + 1);
        if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
        {
            throw GameDataError(recipeContext
                                + ": every recipe is a table like { inputs = { \"Grain\" }, outputs = { \"Cow\" } }");
        }
        CheckedLuaTable data(entry.get<kaguya::LuaTable>());
        RecipeDesc recipe;
        if(const auto inputTable = data.getOptional<kaguya::LuaTable>("inputs"))
            recipe.inputs = parseInputs(*inputTable, recipeContext + ", inputs");
        const auto outputsTable = data.getOptional<kaguya::LuaTable>("outputs");
        if(!outputsTable)
            throw GameDataError(recipeContext + ": outputs is missing");
        recipe.outputs = parseOutputs(*outputsTable, true, recipeContext + ", outputs");
        recipe.object = data.getOrDefault("object", std::string());
        recipe.resource = data.getOrDefault("resource", std::string());
        recipe.wildOnly = data.getOrDefault("wildOnly", false);
        recipe.breed = data.getOrDefault("breed", std::string());
        if(recipe.outputs.front().byproduct)
        {
            throw GameDataError(recipeContext
                                + ": the first output can not be a byproduct. Put the product the building works for "
                                  "first, byproducts behind it");
        }
        if(recipe.wildOnly && (recipe.object.empty() || !recipe.inputs.empty()))
        {
            throw GameDataError(recipeContext
                                + ": wildOnly needs its own object and no inputs (the plant is only harvested where it "
                                  "grows wild and never planted)");
        }
        // Technologie der ganzen Gruppe: gilt für jedes Produkt ohne eigene
        const auto technology = data.getOrDefault("technology", std::string());
        for(OutputDesc& output : recipe.outputs)
        {
            if(output.technology.empty())
                output.technology = technology;
        }
        data.checkUnused();
        result.push_back(std::move(recipe));
    }
    if(result.empty())
        throw GameDataError(context + ": recipes is empty");
    if(result.size() > MAX_RECIPES)
        throw GameDataError(context + ": at most " + std::to_string(MAX_RECIPES) + " recipes are possible");
    return result;
}

/// Verteilt die Produkte in einfacher Schreibweise auf die Listen des Gebäudes
void splitOutputs(const std::vector<OutputDesc>& entries, std::vector<TagQuery>& tags, std::vector<unsigned>& steps,
                  std::vector<std::string>& techs)
{
    for(const OutputDesc& entry : entries)
    {
        tags.push_back(entry.tags);
        steps.push_back(entry.steps);
        techs.push_back(entry.technology);
    }
}

/// outputChoice gibt es seit dem 2026-12-29 nicht mehr: Das Spiel erkennt Wissensmedien an ihrem knowledge in wares.lua
/// und macht das, das der Forschung am meisten fehlt
void checkNoOutputChoice(CheckedLuaTable& luaData, const std::string& context)
{
    if(luaData.getOptional<kaguya::LuaRef>("outputChoice"))
    {
        throw GameDataError(context
                            + ": outputChoice does not exist anymore, delete the line. The game recognizes knowledge "
                              "media by their knowledge in wares.lua and makes the one the research lacks most");
    }
}

/// recipes ersetzt inputs und outputs. Eine Liste mit beidem ist ein Fehler
void checkNoFieldsBesideRecipes(CheckedLuaTable& luaData, const std::string& context)
{
    for(const char* key : {"inputs", "outputs", "inheritProperties"})
    {
        if(luaData.getOptional<kaguya::LuaRef>(key))
            throw GameDataError(context + ": '" + key
                                + "' and recipes can not be combined (inputs and outputs belong "
                                  "into every recipe)");
    }
}
} // namespace

FertilizerDesc::FertilizerDesc(const kaguya::LuaTable& luaTable)
{
    const std::string context = "Fertilizer (rttr:SetFertilizer)";
    CheckedLuaTable luaData(luaTable);
    const auto tagsValue = luaData.getOptional<kaguya::LuaRef>("tags");
    if(!tagsValue)
        throw GameDataError(context + ": tags is missing (the wares, e.g. tags = \"Fertilizer\")");
    tags = parseTagQuery(*tagsValue, context + ", tags");
    if(const auto value = luaData.getOptional<kaguya::LuaRef>("amount"))
        amount = readHundredths(*value, 9900, "amount (wares per planting)", context);
    if(const auto value = luaData.getOptional<double>("growthSpeed"))
    {
        if(!(*value >= 1) || *value * 100 > MAX_GROWTH_SPEED)
        {
            throw GameDataError(context + ": growthSpeed must be in [1, " + std::to_string(MAX_GROWTH_SPEED / 100)
                                + "] (1.5: planted objects grow 1.5 times as fast)");
        }
        growthSpeed = static_cast<unsigned>(std::lround(*value * 100));
    }
    if(const auto value = luaData.getOptional<double>("yield"))
    {
        if(!(*value >= 1) || *value * 100 > MAX_GROWTH_SPEED)
        {
            throw GameDataError(context + ": yield must be in [1, " + std::to_string(MAX_GROWTH_SPEED / 100)
                                + "] (1.25: fertilized plants yield a quarter more wares per harvest)");
        }
        yield = static_cast<unsigned>(std::lround(*value * 100));
    }
    storage = luaData.getOrDefault("storage", storage);
    if(storage == 0 || storage > 99 || amount > storage * 100u)
        throw GameDataError(context + ": storage must be in [1, 99] and hold the amount of a planting");
    luaData.checkUnused();
}

PlantGrowthDesc::PlantGrowthDesc(const kaguya::LuaTable& luaTable)
{
    const std::string context = "Plant growth (rttr:SetPlantGrowth)";
    CheckedLuaTable luaData(luaTable);
    if(const auto value = luaData.getOptional<double>("minYield"))
    {
        if(!(*value >= 0) || *value > 1)
            throw GameDataError(context
                                + ": minYield must be in [0, 1] (0.5: in the worst climate a harvest yields half)");
        minYield = static_cast<unsigned>(std::lround(*value * 100));
    }
    bestFields = luaData.getOrDefault("bestFields", bestFields);
    if(bestFields == 0 || bestFields > 100)
        throw GameDataError(context + ": bestFields must be in [1, 100] (nodes)");
    luaData.checkUnused();
}

MilitaryDesc parseMilitary(const kaguya::LuaTable& luaTable, const std::string& context)
{
    CheckedLuaTable militaryData(luaTable);
    const auto readValue = [&](const char* key, const unsigned minValue) -> std::optional<unsigned> {
        const auto value = militaryData.getOptional<double>(key);
        if(!value)
            return std::nullopt;
        if(*value != std::floor(*value) || *value < minValue || *value > MAX_MILITARY_VALUE)
        {
            throw GameDataError(context + ": military " + key + " must be a whole number in ["
                                + std::to_string(minValue) + ", " + std::to_string(MAX_MILITARY_VALUE) + "]");
        }
        return static_cast<unsigned>(*value);
    };
    const auto readRequired = [&](const char* key, const unsigned minValue) {
        const auto value = readValue(key, minValue);
        if(!value)
        {
            throw GameDataError(context + ": military needs " + key
                                + " (military = { soldiers = 2, radius = 10, coins = 1 })");
        }
        return *value;
    };
    MilitaryDesc mil;
    mil.soldiers = readRequired("soldiers", 1);
    mil.radius = readRequired("radius", 1);
    mil.vision = readValue("vision", 1);
    mil.coins = readRequired("coins", 0);
    mil.armor = readValue("armor", 0);
    militaryData.checkUnused();
    return mil;
}

namespace {
/// Read a number of frames (workTime, waitTime, waitAfterTime): a whole number in [minValue, MAX_WORK_FRAMES]
std::optional<unsigned> readFrames(CheckedLuaTable& luaData, const char* key, const unsigned minValue,
                                   const std::string& context)
{
    const auto value = luaData.getOptional<double>(key);
    if(!value)
        return std::nullopt;
    if(*value != std::floor(*value) || *value < minValue || *value > MAX_WORK_FRAMES)
    {
        throw GameDataError(context + ": " + key + " must be a whole number of frames in [" + std::to_string(minValue)
                            + ", " + std::to_string(MAX_WORK_FRAMES) + "] (1 frame = 50 ms at normal speed)");
    }
    return static_cast<unsigned>(*value);
}

/// Liest { radius = 8 } oder { object = "LoamDeposit", radius = 8 } von collect oder plant eines eingebauten Gebäudes.
/// object: das Kartenobjekt, falls angegeben. spare: nur bei collect, die verschonten Gäste (spare = { "Beehive" })
unsigned readBuiltinWorkArea(const kaguya::LuaTable& luaTable, std::optional<std::string>& object,
                             const std::string& context, std::vector<std::string>* spare = nullptr)
{
    CheckedLuaTable data(luaTable);
    if(spare)
    {
        if(const auto spareValue = data.getOptional<kaguya::LuaRef>("spare"))
            *spare = parseTagQuery(*spareValue, context + ", spare");
    }
    const auto radius = data.getOptional<double>("radius");
    if(!radius || *radius != std::floor(*radius) || *radius < 1 || *radius > MAX_WORK_RADIUS)
        throw GameDataError(context + ": radius must be a whole number in [1, " + std::to_string(MAX_WORK_RADIUS)
                            + "] (nodes)");
    object = data.getOptional<std::string>("object");
    if(object && object->empty())
        throw GameDataError(context + ": object is empty (a map object of mapobjects.lua, e.g. \"LoamDeposit\")");
    data.checkUnused();
    return static_cast<unsigned>(*radius);
}

/// Liest collect, plant oder mine eines eingebauten Gebäudes: eine Tabelle oder false (der Arbeiter arbeitet im
/// Gebäude). Gibt die Tabelle zurück; bei false setzt es off und gibt nichts zurück
std::optional<kaguya::LuaTable> readBuiltinWorkField(CheckedLuaTable& luaData, const std::string& key, bool& off,
                                                     const std::string& context)
{
    const auto value = luaData.getOptional<kaguya::LuaRef>(key);
    if(!value)
        return std::nullopt;
    if(value->type() == kaguya::LuaRef::TYPE_BOOLEAN)
    {
        if(value->get<bool>())
        {
            throw GameDataError(context + ": " + key + " = true does not exist. " + key
                                + " = false: the worker works in the building like in a workshop");
        }
        off = true;
        return std::nullopt;
    }
    if(value->type() != kaguya::LuaRef::TYPE_TABLE)
        throw GameDataError(context + ": " + key + " must be a table or false");
    return value->get<kaguya::LuaTable>();
}

/// Liest capture = { animals = { "WildBoar" }, count = 2, radius = 19, ware = "Pig" } oder mit mehreren Arten
/// capture = { breeds = { { ware = "Cow", animals = { "Aurochs" } }, ... }, count = 2, radius = 19, grazeRadius = 9 }
CaptureDesc parseCapture(const kaguya::LuaTable& luaTable, const std::string& context)
{
    CheckedLuaTable data(luaTable);
    CaptureDesc result;
    const auto readBreed = [](CheckedLuaTable& breedData, const std::string& breedContext) {
        BreedDesc breed;
        const auto animals = breedData.getOptional<kaguya::LuaRef>("animals");
        const auto ware = breedData.getOptional<kaguya::LuaRef>("ware");
        if(!animals || !ware)
        {
            throw GameDataError(breedContext + ": needs animals and ware, e.g. capture = { animals = { \"WildBoar\" }, "
                                + "count = 2, radius = 19, ware = \"Pig\" }");
        }
        breed.animals = parseTagQuery(*animals, breedContext + ", animals");
        breed.ware = parseTagQuery(*ware, breedContext + ", ware");
        return breed;
    };
    if(const auto breeds = data.getOptional<kaguya::LuaTable>("breeds"))
    {
        for(const kaguya::LuaRef& entry : breeds->values())
        {
            const std::string breedContext = context + ", breed " + std::to_string(result.breeds.size() + 1);
            if(entry.type() != kaguya::LuaRef::TYPE_TABLE)
                throw GameDataError(breedContext
                                    + ": must be a table like { ware = \"Cow\", animals = { \"Aurochs\" } }");
            CheckedLuaTable breedData(entry.get<kaguya::LuaTable>());
            result.breeds.push_back(readBreed(breedData, breedContext));
            breedData.checkUnused();
        }
        if(result.breeds.empty() || result.breeds.size() > MAX_BREEDS)
            throw GameDataError(context + ": breeds needs 1 to " + std::to_string(MAX_BREEDS) + " entries");
    } else
        result.breeds.push_back(readBreed(data, context));
    result.count = data.getOrDefault("count", result.count);
    if(result.count == 0 || result.count > 20)
        throw GameDataError(context + ": count must be in [1, 20] (breeding animals)");
    data.getOrThrow(result.radius, "radius");
    if(result.radius == 0 || result.radius > MAX_WORK_RADIUS)
        throw GameDataError(context + ": radius must be in [1, " + std::to_string(MAX_WORK_RADIUS) + "] (nodes)");
    result.grazeRadius = data.getOrDefault("grazeRadius", 0u);
    if(result.grazeRadius > MAX_WORK_RADIUS)
        throw GameDataError(context + ": grazeRadius must be at most " + std::to_string(MAX_WORK_RADIUS) + " (nodes)");
    data.checkUnused();
    return result;
}

/// breed und graze in recipes gehören zu einem Hof (capture)
void checkNoBreeds(const std::vector<RecipeDesc>& recipes, const std::string& context)
{
    for(const RecipeDesc& recipe : recipes)
    {
        const bool grazes =
          std::any_of(recipe.inputs.begin(), recipe.inputs.end(), [](const InputDesc& input) { return input.graze; });
        if(!recipe.breed.empty() || grazes)
            throw GameDataError(context + ": breed and graze in a recipe are only possible with capture");
    }
}

/// Woher die Gruppen eines Sammlers, einer Plantage oder einer Mine ihre Sache nehmen: entweder alle dieselbe (object
/// oder resource in collect, plant oder mine) oder jede Gruppe ihre eigene (object oder resource in der Gruppe)
void checkRecipeSources(const WorkshopDesc& desc, const std::string& context)
{
    const bool isOutside = desc.IsCollector() || desc.IsPlanter();
    const std::string key = desc.IsCollector() ? "collect" : desc.IsPlanter() ? "plant" : "mine";
    const std::string field = isOutside ? "object" : "resource";
    const std::string example = isOutside ? "object = \"LoamDeposit\"" : "resource = \"Copper\"";
    const std::string& common = desc.IsCollector() ? desc.collectObject :
                                desc.IsPlanter()   ? desc.plantObject :
                                                     desc.mineResource;
    unsigned numOwn = 0;
    for(const RecipeDesc& recipe : desc.recipes)
    {
        if(recipe.wildOnly && !desc.IsPlanter())
            throw GameDataError(context + ": wildOnly in a recipe is only possible with plant");
        if((!recipe.object.empty() && !isOutside) || (!recipe.resource.empty() && !desc.IsMine()))
        {
            throw GameDataError(context
                                + ": object in a recipe is only possible with collect or plant, resource only with "
                                  "mine");
        }
        if(!recipe.object.empty() || !recipe.resource.empty())
            ++numOwn;
    }
    if(!isOutside && !desc.IsMine())
        return;
    if(common.empty() && (desc.recipes.empty() || numOwn != desc.recipes.size()))
    {
        throw GameDataError(context + ": " + key + " needs " + field + " (e.g. " + key + " = { " + example
                            + " }), or every recipe has its own " + field + " (recipes = { { " + example
                            + ", outputs = { ... } } })");
    }
    if(!common.empty() && numOwn > 0)
        throw GameDataError(context + ": either " + key + " has " + field + " or every recipe, not both");
}
} // namespace

/// Stellen für Träger (porters): ganze Zahl von 0 bis 50
static std::optional<unsigned> readPorters(CheckedLuaTable& luaData, const std::string& context)
{
    const auto value = luaData.getOptional<double>("porters");
    if(!value)
        return std::nullopt;
    if(*value != std::floor(*value) || *value < 0 || *value > 50)
        throw GameDataError(context + ": porters must be a whole number in [0, 50]");
    return static_cast<unsigned>(*value);
}

/// Ganze Zahl aus Lua, höchstens max. Nichts: nicht angegeben
static std::optional<unsigned> readWholeNumber(CheckedLuaTable& luaData, const char* key, const unsigned min,
                                               const unsigned max, const std::string& context)
{
    const auto value = luaData.getOptional<double>(key);
    if(!value)
        return std::nullopt;
    if(*value != std::floor(*value) || *value < min || *value > max)
    {
        throw GameDataError(context + ": " + key + " must be a whole number in [" + std::to_string(min) + ", "
                            + std::to_string(max) + "]");
    }
    return static_cast<unsigned>(*value);
}

/// Behausung: dwelling = { beds = 8, estate = "Tribesfolk" }. bedsOptional: Ohne beds so viele wie Siedler zu Beginn
static std::optional<DwellingDesc> readDwelling(CheckedLuaTable& luaData, const std::string& context,
                                                const bool bedsOptional)
{
    const auto table = luaData.getOptional<kaguya::LuaTable>("dwelling");
    if(!table)
        return std::nullopt;
    CheckedLuaTable dwellingData(*table);
    DwellingDesc desc;
    desc.beds = readWholeNumber(dwellingData, "beds", 1, MAX_BEDS, context + ", dwelling");
    if(!desc.beds && !bedsOptional)
        throw GameDataError(context + ": dwelling needs beds (dwelling = { beds = 8, estate = \"Tribesfolk\" })");
    dwellingData.getOrThrow(desc.estate, "estate");
    dwellingData.checkUnused();
    return desc;
}

NeedDesc::NeedDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Need");
    const std::string context = "Need '" + name + "'";
    title = luaData.getOrDefault("title", name);
    // Jeder Eintrag ist eine Tag-Abfrage: wares = { "Food" } oder { { "Skins", "Warm" } }
    const auto waresTable = luaData.getOrThrow<kaguya::LuaTable>("wares");
    for(const kaguya::LuaRef& entry : waresTable.values())
    {
        if(entry.type() == LUA_TTABLE && !entry.get<kaguya::LuaTable>().getField("tags").isNilref())
        {
            throw GameDataError(
              context
              + ", wares: the value of a ware for a need is set at the ware: kind = { { \"Food\", gives "
                "= 0.5, slots = 0.5 } } in rttr:AddWare or rttr:SetWare");
        }
        wares.push_back(parseTagQuery(entry, context + ", wares"));
    }
    if(wares.empty())
        throw GameDataError(context + ": wares is empty (the wares which satisfy it, e.g. { \"Food\" })");
    amount = parseHundredths(luaData.getOrThrow<double>("amount"), 0.01, 10, context + ": amount");
    if(const auto value = luaData.getOptional<double>("weight"))
        weight = parseHundredths(*value, 0, 100, context + ": weight");
    if(const auto value = luaData.getOptional<double>("drink"))
        drink = parseHundredths(*value, 0.01, 10, context + ": drink");
    if(const auto value = luaData.getOptional<double>("bring"))
    {
        bring = parseHundredths(*value, 0.01, 10, context + ": bring");
        if(drink == 0)
            throw GameDataError(context + ": bring needs drink");
    }
    if(const auto returnsTable = luaData.getOptional<kaguya::LuaTable>("returns"))
    {
        CheckedLuaTable returnsData(*returnsTable);
        returnsData.getOrThrow(returns, "ware");
        returnAmount =
          parseHundredths(returnsData.getOrThrow<double>("amount"), 0.01, 1, context + ", returns: amount");
        returnsData.checkUnused();
    }
    if(const auto value = luaData.getOptional<double>("priceRise"))
    {
        priceRise = parseHundredths(*value, 0.5, 5, context + ": priceRise") / 50u;
        if(std::abs(*value * 2 - priceRise) > 0.001)
            throw GameDataError(context + ": priceRise must be a multiple of 0.5 (e.g. 1, 1.5 or 2.5)");
    }
    deathText = luaData.getOrDefault("deathText", "died without " + title);
    for(const char* old : {"growthFrom", "cold", "deadly"})
    {
        if(luaData.getOptional<kaguya::LuaRef>(old))
        {
            throw GameDataError(context + ": " + old
                                + " does not exist anymore. Use effects = { popgrowth = { fulfilment = { [0] = 0.75, "
                                  "[50] = 1, [100] = 1.25 } } } (rttr:AddEffect)");
        }
    }
    effects = readEffectUses(luaData, context);
    luaData.checkUnused();
}

EstateDesc::EstateDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Estate");
    const std::string context = "Estate '" + name + "'";
    title = luaData.getOrDefault("title", name);
    rank = luaData.getOrDefault("rank", std::string("lower"));
    if(rank != "lower" && rank != "middle" && rank != "upper")
        throw GameDataError(context + ": rank must be \"lower\", \"middle\" or \"upper\"");
    if(const auto value = luaData.getOptional<double>("share"))
        share = parseHundredths(*value, 0.1, 10, context + ": share");
    for(const kaguya::LuaRef& entry : luaData.getOrThrow<kaguya::LuaTable>("needs").values())
        needs.push_back(entry.get<std::string>());
    if(needs.empty())
        throw GameDataError(context + ": needs is empty");
    const auto jobsValue = luaData.getOrThrow<kaguya::LuaRef>("jobs");
    if(jobsValue.type() == LUA_TTABLE)
    {
        for(const kaguya::LuaRef& entry : jobsValue.get<kaguya::LuaTable>().values())
            jobs.push_back(entry.get<std::string>());
        if(jobs.empty())
            throw GameDataError(context + ": jobs is empty (\"all\" or a list like { \"Land\", \"Labour\" })");
    } else if(jobsValue.type() != LUA_TSTRING || jobsValue.get<std::string>() != "all")
        throw GameDataError(context + ": jobs must be \"all\" or a list like { \"Land\", \"Labour\" }");
    luaData.checkUnused();
}

/// Schlüssel der vier Stufen der Startwaren in der Reihenfolge von StartWares
static constexpr std::array<const char*, 4> START_WARES_KEYS = {"verylow", "low", "normal", "alot"};

StartWaresDesc::StartWaresDesc(const kaguya::LuaTable& luaTable)
{
    // "static" ist nötig: Visual Studio meldet sonst C3493, weil die Lambda unten die Konstante nicht erfasst
    static constexpr unsigned MAX_AMOUNT = 10000;
    CheckedLuaTable luaData(luaTable);
    const auto readAmounts = [](CheckedLuaTable& data, const char* key, const std::string& context) {
        std::map<std::string, unsigned> result;
        const auto table = data.getOptional<kaguya::LuaTable>(key);
        if(!table)
            return result;
        for(const auto& entry : table->map<std::string, kaguya::LuaRef>())
        {
            const auto value = entry.second.type() == LUA_TNUMBER ? entry.second.get<double>() : -1.;
            if(value != std::floor(value) || value < 0 || value > MAX_AMOUNT)
            {
                throw GameDataError(context + ", " + key + ": " + entry.first + " must be a whole number in [0, "
                                    + std::to_string(MAX_AMOUNT) + "]");
            }
            result[entry.first] = static_cast<unsigned>(value);
        }
        return result;
    };
    for(unsigned i = 0; i < START_WARES_KEYS.size(); ++i)
    {
        const auto levelTable = luaData.getOptional<kaguya::LuaTable>(START_WARES_KEYS[i]);
        if(!levelTable)
            continue;
        const std::string context = "Start wares (rttr:SetStartWares), " + std::string(START_WARES_KEYS[i]);
        CheckedLuaTable levelData(*levelTable);
        StartInventoryDesc level;
        level.wares = readAmounts(levelData, "wares", context);
        level.people = readAmounts(levelData, "people", context);
        levelData.checkUnused();
        levels[i] = std::move(level);
    }
    luaData.checkUnused();
}

PopulationDesc::PopulationDesc(const kaguya::LuaTable& luaTable)
{
    const std::string context = "Population (rttr:SetPopulation)";
    CheckedLuaTable luaData(luaTable);
    for(const char* old : {"growth", "dying", "minSpeed", "maxSpeed", "unemployment"})
    {
        if(luaData.getOptional<kaguya::LuaRef>(old))
        {
            throw GameDataError(context + ": " + old
                                + " does not exist anymore. Use effects = { workspeed = { satisfaction = { [0] = 0.75, "
                                  "[100] = 1.25 } } } (rttr:AddEffect)");
        }
    }
    effects = readEffectUses(luaData, context);
    urgency = readWholeNumber(luaData, "urgency", 1, 10, context).value_or(urgency);
    workMinutes = readWholeNumber(luaData, "workMinutes", 1, 120, context).value_or(workMinutes);
    restTime = readWholeNumber(luaData, "restTime", 0, 600, context).value_or(restTime);
    maxErrands = readWholeNumber(luaData, "maxErrands", 0, 20, context).value_or(maxErrands);
    releaseTime = readWholeNumber(luaData, "releaseTime", 0, 3600, context).value_or(releaseTime);
    homeMinutes = readWholeNumber(luaData, "homeMinutes", 1, 60, context).value_or(homeMinutes);
    drinkTime = readWholeNumber(luaData, "drinkTime", 0, 600, context).value_or(drinkTime);
    fetchDistance = readWholeNumber(luaData, "fetchDistance", 10, 1000, context).value_or(fetchDistance);
    soldiers = luaData.getOrDefault("soldiers", std::string());
    if(const auto value = luaData.getOptional<double>("soldierShare"))
        soldierShare = parseHundredths(*value, 0.01, 10, context + ": soldierShare");
    if(const auto startTable = luaData.getOptional<kaguya::LuaTable>("start"))
    {
        CheckedLuaTable startData(*startTable);
        for(unsigned i = 0; i < START_WARES_KEYS.size(); ++i)
        {
            start[i] =
              readWholeNumber(startData, START_WARES_KEYS[i], 10, MAX_BEDS, context + ", start").value_or(start[i]);
        }
        startData.checkUnused();
    }
    luaData.checkUnused();
}

WorkshopDesc::WorkshopDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Workshop");
    const std::string context = "Workshop '" + name + "'";
    title = luaData.getOrDefault("title", name);
    description = luaData.getOrDefault("description", std::string());
    luaData.getOrThrow(size, "size");
    if(size != "small" && size != "medium" && size != "large" && size != "mine")
        throw GameDataError(context + ": size must be \"small\", \"medium\", \"large\" or \"mine\"");
    if(const auto costValue = luaData.getOptional<kaguya::LuaRef>("cost"))
        cost = parseBuildingCost(*costValue, context + ", cost");
    luaData.getOrThrow(look, "look");

    if(auto militaryTable = luaData.getOptional<kaguya::LuaTable>("military"))
    {
        // A military building: soldiers hold the land around it, no worker, no production
        military = parseMilitary(*militaryTable, context);
        if(size == "mine")
            throw GameDataError(context + ": a military building can not stand on a mine place (size = \"mine\")");
        for(const char* key : {"worker",       "inputs",    "consume",  "library",       "collect", "plant",
                               "mine",         "warehouse", "output",   "outputs",       "recipes", "inheritProperties",
                               "storage",      "workTime",  "waitTime", "waitAfterTime", "tools",   "outputRatio",
                               "aiNearBorder", "capture",   "porters",  "dwelling",      "jobGroup"})
        {
            if(luaData.getOptional<kaguya::LuaRef>(key))
            {
                throw GameDataError(context + ": a military building has no '" + key
                                    + "' (it only holds soldiers; the AI may always build it near a border)");
            }
        }
        if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
            knowledge = parseKnowledge(*knowledgeTable, true, context + ", knowledge");
        luaData.checkUnused();
        return;
    }

    if(auto warehouseTable = luaData.getOptional<kaguya::LuaTable>("warehouse"))
    {
        // A warehouse for some wares: no worker, no production
        CheckedLuaTable warehouseData(*warehouseTable);
        warehouseData.getOrThrow(warehouseCapacity, "capacity");
        if(warehouseCapacity == 0 || warehouseCapacity > 100000)
            throw GameDataError(context + ": warehouse capacity must be in [1, 100000]");
        auto waresTable = warehouseData.getOrThrow<kaguya::LuaTable>("wares");
        for(const kaguya::LuaRef& entry : waresTable.values())
            warehouseWares.push_back(parseTagQuery(entry, context + ", warehouse wares"));
        if(warehouseWares.empty())
            throw GameDataError(context + ": warehouse wares is empty (the wares it stores, e.g. { \"Wood\" })");
        if(const auto factor = warehouseData.getOptional<double>("mediaFactor"))
            mediaFactor = parseMediaFactor(*factor, context + ", warehouse");
        warehouseData.checkUnused();
        porters = readPorters(luaData, context);
        if(size == "mine")
            throw GameDataError(context + ": a warehouse is no mine");
        for(const char* key : {"worker", "inputs", "consume", "library", "collect", "plant", "mine", "outputs",
                               "recipes", "inheritProperties", "storage", "workTime", "waitTime", "waitAfterTime",
                               "tools", "outputRatio", "capture", "dwelling", "jobGroup"})
        {
            if(luaData.getOptional<kaguya::LuaRef>(key))
                throw GameDataError(context + ": a warehouse has no '" + key + "' (it only stores wares)");
        }
        if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
            knowledge = parseKnowledge(*knowledgeTable, true, context + ", knowledge");
        aiNearBorder = luaData.getOrDefault("aiNearBorder", false);
        luaData.checkUnused();
        return;
    }

    dwelling = readDwelling(luaData, context, false);
    if(dwelling && !luaData.getOptional<kaguya::LuaRef>("worker"))
    {
        // Wohnhaus: Es wohnen nur Siedler darin
        isHouse = true;
        if(size == "mine")
            throw GameDataError(context + ": a house can not stand on a mine place (size = \"mine\")");
        for(const char* key : {"inputs", "consume", "library", "collect", "plant", "mine", "outputs", "recipes",
                               "inheritProperties", "storage", "workTime", "waitTime", "waitAfterTime", "tools",
                               "outputRatio", "capture", "porters", "jobGroup"})
        {
            if(luaData.getOptional<kaguya::LuaRef>(key))
                throw GameDataError(context + ": a house has no '" + key + "' (settlers only live there)");
        }
        if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
            knowledge = parseKnowledge(*knowledgeTable, true, context + ", knowledge");
        aiNearBorder = luaData.getOrDefault("aiNearBorder", false);
        luaData.checkUnused();
        return;
    }
    jobGroup = luaData.getOrDefault("jobGroup", std::string());

    {
        auto workerTable = luaData.getOrThrow<kaguya::LuaTable>("worker");
        CheckedLuaTable workerData(workerTable);
        worker.title = workerData.getOrDefault("title", title);
        workerData.getOrThrow(worker.look, "look");
        workerData.checkUnused();
    }

    if(const auto recipesTable = luaData.getOptional<kaguya::LuaTable>("recipes"))
    {
        checkNoFieldsBesideRecipes(luaData, context);
        recipes = parseRecipes(*recipesTable, context);
    }
    if(const auto inputTable = luaData.getOptional<kaguya::LuaTable>("inputs"))
        inputs = parseInputs(*inputTable, context + ", inputs");
    if(luaData.getOptional<kaguya::LuaRef>("consume"))
    {
        throw GameDataError(
          context
          + ": consume does not exist anymore. An input taking any of several wares is one entry with "
            "their common tag, e.g. inputs = { { tags = \"Food\" } }");
    }

    if(auto libraryTable = luaData.getOptional<kaguya::LuaTable>("library"))
    {
        CheckedLuaTable libraryData(*libraryTable);
        libraryData.getOrThrow(libraryCapacity, "capacity");
        if(const auto factor = libraryData.getOptional<double>("mediaFactor"))
            mediaFactor = parseMediaFactor(*factor, context + ", library");
        libraryData.checkUnused();
        if(libraryCapacity == 0 || libraryCapacity > 255)
            throw GameDataError(context + ": library capacity must be in [1, 255]");
    }
    const bool isLibrary = libraryCapacity > 0;
    if(auto collectTable = luaData.getOptional<kaguya::LuaTable>("collect"))
    {
        CheckedLuaTable collectData(*collectTable);
        collectObject = collectData.getOrDefault("object", std::string());
        collectData.getOrThrow(collectRadius, "radius");
        if(const auto spareValue = collectData.getOptional<kaguya::LuaRef>("spare"))
            collectSpare = parseTagQuery(*spareValue, context + ", collect, spare");
        collectData.checkUnused();
        if(collectRadius == 0 || collectRadius > 20)
            throw GameDataError(context + ": collect radius must be in [1, 20] (nodes)");
        if(isLibrary)
            throw GameDataError(context + ": a workshop that collects map objects is no library");
    }
    if(auto plantTable = luaData.getOptional<kaguya::LuaTable>("plant"))
    {
        CheckedLuaTable plantData(*plantTable);
        plantObject = plantData.getOrDefault("object", std::string());
        plantData.getOrThrow(plantRadius, "radius");
        plantData.checkUnused();
        if(plantRadius == 0 || plantRadius > 20)
            throw GameDataError(context + ": plant radius must be in [1, 20] (nodes)");
        if(isLibrary || IsCollector())
            throw GameDataError(context
                                + ": a plantation is no library and does not collect (it harvests its own "
                                  "objects if it has outputs)");
    }
    if(auto mineTable = luaData.getOptional<kaguya::LuaTable>("mine"))
    {
        CheckedLuaTable mineData(*mineTable);
        mineResource = mineData.getOrDefault("resource", std::string());
        mineData.checkUnused();
        mines = true;
        if(isLibrary || IsCollector() || IsPlanter())
            throw GameDataError(context + ": a mine is no library, collector or plantation");
    }
    if(const auto captureTable = luaData.getOptional<kaguya::LuaTable>("capture"))
    {
        capture = parseCapture(*captureTable, context + ", capture");
        if(isLibrary || IsCollector() || IsPlanter() || IsMine())
            throw GameDataError(context
                                + ": capture is only possible for a workshop whose worker works in the building "
                                  "(no library, collector, plantation or mine)");
    }
    checkRecipeSources(*this, context);
    if(!capture)
        checkNoBreeds(recipes, context);
    if((size == "mine") != IsMine())
        throw GameDataError(context + ": size = \"mine\" and mine = { resource = ... } belong together");
    if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
        knowledge = parseKnowledge(*knowledgeTable, true, context + ", knowledge");
    if(isLibrary && !inputs.empty())
    {
        throw GameDataError(context
                            + ": a library has no inputs, it takes all wares with knowledge points (knowledge media)");
    }
    if(luaData.getOptional<kaguya::LuaRef>("output"))
    {
        throw GameDataError(
          context
          + ": output does not exist anymore. The products are in outputs, e.g. outputs = { \"Clay\" } "
            "or outputs = { { \"Saw\", \"Copper\" } } for a ware with both tags");
    }
    const auto outputsTable = luaData.getOptional<kaguya::LuaTable>("outputs");
    if(isLibrary)
    {
        if(outputsTable || !recipes.empty())
            throw GameDataError(context + ": a library produces nothing (no outputs)");
    } else if(outputsTable)
        splitOutputs(parseOutputs(*outputsTable, false, context + ", outputs"), outputs, outputSteps, outputTechs);
    else if(recipes.empty() && !IsPlanter())
        throw GameDataError(context + ": outputs is missing (only a plantation may have none: then it only plants)");
    inheritProperties = luaData.getOrDefault("inheritProperties", false);
    checkNoOutputChoice(luaData, context);
    porters = readPorters(luaData, context);
    storage = luaData.getOrDefault("storage", 6u);
    if(storage == 0 || storage > 99)
        throw GameDataError(context + ": storage must be in [1, 99]");
    if(isLibrary)
    {
        for(const char* key : {"workTime", "waitTime", "waitAfterTime"})
        {
            if(luaData.getOptional<kaguya::LuaRef>(key))
                throw GameDataError(context + ": a library has no " + key);
        }
    } else
    {
        const auto frames = readFrames(luaData, "workTime", 1, context);
        if(!frames)
            throw GameDataError(context + ": workTime is missing (frames of work per work step)");
        workTime = *frames;
        waitTime = readFrames(luaData, "waitTime", 0, context).value_or(0u);
        waitAfterTime = readFrames(luaData, "waitAfterTime", 0, context).value_or(DEFAULT_WAIT_AFTER_TIME);
        // Collectors and plantations go out again after waitTime, they do not wait after a work step
        if((IsCollector() || IsPlanter()) && luaData.getOptional<kaguya::LuaRef>("waitAfterTime"))
            throw GameDataError(context + ": a collector or plantation has no waitAfterTime (only waitTime)");
    }
    aiNearBorder = luaData.getOrDefault("aiNearBorder", false);
    if(const auto toolsTable = luaData.getOptional<kaguya::LuaTable>("tools"))
        tools = parseBuildingTools(*toolsTable, context);
    if(const auto ratio = luaData.getOptional<double>("outputRatio"))
    {
        if(isLibrary || (outputs.empty() && recipes.empty()))
            throw GameDataError(context + ": outputRatio needs a product (outputs)");
        outputRatio = parseOutputRatio(*ratio, context);
    }
    luaData.checkUnused();
}

BuiltinBuildingDesc::BuiltinBuildingDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    luaData.getOrThrow(name, "name");
    const std::string context = "Building '" + name + "' (rttr:SetBuilding)";
    for(const std::string& key : luaTable.keys<std::string>())
    {
        if(key != "name")
            fields.push_back(key);
    }
    title = luaData.getOptional<std::string>("title");
    description = luaData.getOptional<std::string>("description");
    enabled = luaData.getOrDefault("enabled", true);
    size = luaData.getOptional<std::string>("size");
    if(size && *size != "small" && *size != "medium" && *size != "large" && *size != "mine")
        throw GameDataError(context + ": size must be \"small\", \"medium\", \"large\" or \"mine\"");
    if(const auto costValue = luaData.getOptional<kaguya::LuaRef>("cost"))
        cost = parseBuildingCost(*costValue, context + ", cost");
    look = luaData.getOptional<std::string>("look");
    if(auto workerTable = luaData.getOptional<kaguya::LuaTable>("worker"))
    {
        CheckedLuaTable workerData(*workerTable);
        workerTitle = workerData.getOptional<std::string>("title");
        workerLook = workerData.getOptional<std::string>("look");
        workerData.checkUnused();
        if(!workerTitle && !workerLook)
            throw GameDataError(context
                                + ": worker needs title or look (worker = { title = \"...\", look = \"Carpenter\" })");
    }
    if(const auto knowledgeTable = luaData.getOptional<kaguya::LuaTable>("knowledge"))
        knowledge = parseKnowledge(*knowledgeTable, true, context + ", knowledge");
    if(const auto toolsTable = luaData.getOptional<kaguya::LuaTable>("tools"))
        tools = parseBuildingTools(*toolsTable, context);
    if(const auto ratio = luaData.getOptional<double>("outputRatio"))
        outputRatio = parseOutputRatio(*ratio, context);
    if(const auto storageValue = luaData.getOptional<double>("storage"))
    {
        if(*storageValue != std::floor(*storageValue) || *storageValue < 1 || *storageValue > 99)
            throw GameDataError(context + ": storage must be a whole number in [1, 99]");
        storage = static_cast<unsigned>(*storageValue);
    }
    porters = readPorters(luaData, context);
    dwelling = readDwelling(luaData, context, name == "Headquarters");
    jobGroup = luaData.getOrDefault("jobGroup", std::string());
    workTime = readFrames(luaData, "workTime", 1, context);
    waitTime = readFrames(luaData, "waitTime", 1, context);
    waitAfterTime = readFrames(luaData, "waitAfterTime", 0, context);
    aiNearBorder = luaData.getOptional<bool>("aiNearBorder");
    // Arbeitsweise: collect und plant mit radius (und object) oder false, mine mit resource oder false
    if(const auto collectTable = readBuiltinWorkField(luaData, "collect", noCollect, context))
        collectRadius = readBuiltinWorkArea(*collectTable, collectObject, context + ", collect", &collectSpare);
    if(const auto plantTable = readBuiltinWorkField(luaData, "plant", noPlant, context))
        plantRadius = readBuiltinWorkArea(*plantTable, plantObject, context + ", plant");
    if(const auto mineTable = readBuiltinWorkField(luaData, "mine", noMine, context))
    {
        CheckedLuaTable mineData(*mineTable);
        mineResource = mineData.getOrThrow<std::string>("resource");
        mineData.checkUnused();
    }
    if(const auto captureTable = luaData.getOptional<kaguya::LuaTable>("capture"))
        capture = parseCapture(*captureTable, context + ", capture");
    if(!capture && recipes)
        checkNoBreeds(*recipes, context);
    if(const auto militaryTable = luaData.getOptional<kaguya::LuaTable>("military"))
        military = parseMilitary(*militaryTable, context);
    if(const auto warehouseTable = luaData.getOptional<kaguya::LuaTable>("warehouse"))
    {
        CheckedLuaTable warehouseData(*warehouseTable);
        const auto capacity = warehouseData.getOptional<double>("capacity");
        if(!capacity || *capacity != std::floor(*capacity) || *capacity < 1 || *capacity > 100000)
            throw GameDataError(context + ": warehouse capacity must be a whole number in [1, 100000]");
        warehouseCapacity = static_cast<unsigned>(*capacity);
        if(const auto factor = warehouseData.getOptional<double>("mediaFactor"))
            mediaFactor = parseMediaFactor(*factor, context + ", warehouse");
        warehouseData.checkUnused();
    }
    if(const auto recipesTable = luaData.getOptional<kaguya::LuaTable>("recipes"))
    {
        checkNoFieldsBesideRecipes(luaData, context);
        recipes = parseRecipes(*recipesTable, context);
        for(const RecipeDesc& recipe : *recipes)
        {
            if(!recipe.object.empty() || !recipe.resource.empty())
            {
                throw GameDataError(context
                                    + ": object and resource in a recipe are only possible in rttr:AddWorkshop. A "
                                      "built-in building has one object or ore (collect, plant or mine)");
            }
        }
    }
    // Eine leere Liste ist erlaubt: das Gebäude arbeitet dann ohne Eingänge
    if(const auto inputTable = luaData.getOptional<kaguya::LuaTable>("inputs"))
        inputs = parseInputs(*inputTable, context + ", inputs");
    if(const auto outputsTable = luaData.getOptional<kaguya::LuaTable>("outputs"))
    {
        std::vector<TagQuery> parsed;
        splitOutputs(parseOutputs(*outputsTable, false, context + ", outputs"), parsed, outputSteps, outputTechs);
        outputs = std::move(parsed);
    }
    inheritProperties = luaData.getOptional<bool>("inheritProperties");
    if(inheritProperties && !outputs && !recipes)
        throw GameDataError(context + ": inheritProperties needs outputs in the same entry");
    luaData.checkUnused();
}

MapObjectDesc::MapObjectDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Map object");
    const std::string context = "Map object '" + name + "'";
    title = luaData.getOrDefault("title", name);
    sizes = luaData.getOrDefault("sizes", sizes);
    if(sizes == 0 || sizes > 16)
        throw GameDataError(context + ": sizes must be in [1, 16]");
    // "Granite1", "Granite2" oder eine Baumart (geprüft im Inhalt, die Arten aus rttr:AddTree kennt erst er)
    luaData.getOrThrow(look, "look");
    if(look.empty())
        throw GameDataError(context + ": look must be \"Granite1\", \"Granite2\" or a tree species (e.g. \"Oak\")");
    tint = luaData.getOrDefault("tint", tint);
    if(tint > 0xFFFFFF)
        throw GameDataError(context + ": tint must be a color like 0xB07040");
    growTime = luaData.getOrDefault("growTime", growTime);
    if(growTime > 3600)
        throw GameDataError(context + ": growTime must be at most 3600 (seconds)");
    plantSize = luaData.getOrDefault("plantSize", plantSize);
    if(plantSize > sizes)
        throw GameDataError(context + ": plantSize must be in [1, sizes]");
    if(plantSize > 0 && growTime == 0)
        throw GameDataError(context + ": plantSize needs growTime (only planted objects grow)");
    guest = luaData.getOrDefault("guest", false);
    refill = luaData.getOrDefault("refill", 0u);
    if(guest)
    {
        if(refill == 0 || refill > 3600)
            throw GameDataError(context + ": a guest needs refill in [1, 3600] (seconds until it is full again)");
        // Gäste entstehen auf Wirten (rttr:AddMapResource mit host), niemand pflanzt sie
        if(growTime > 0)
            throw GameDataError(context + ": a guest can not be planted (no growTime)");
    } else if(refill > 0)
        throw GameDataError(context + ": refill is only possible for a guest (guest = true)");
    if(const auto value = luaData.getOptional<unsigned>("regrow"))
    {
        if(guest)
            throw GameDataError(context + ": a guest has refill instead of regrow");
        regrow = *value;
        if(regrow == 0 || regrow > 3600)
            throw GameDataError(context + ": regrow must be in [1, 3600] (seconds per ware)");
    }
    overbuild = luaData.getOrDefault("overbuild", false);
    if(overbuild && guest)
        throw GameDataError(context + ": a guest has no node of its own (no overbuild)");
    luaData.checkUnused();
}

FishGroundsDesc::FishGroundsDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    luaData.getOrThrow(regrow, "regrow");
    if(regrow == 0 || regrow > 3600)
        throw GameDataError("Fish grounds (rttr:SetFishGrounds): regrow must be in [1, 3600] (seconds per fish)");
    luaData.checkUnused();
}

OreDesc::OreDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Ore");
    const std::string context = "Ore '" + name + "'";
    title = luaData.getOrDefault("title", name);
    luaData.getOrThrow(look, "look");
    if(look != "Iron" && look != "Gold" && look != "Coal" && look != "Granite")
        throw GameDataError(context + ": look must be \"Iron\", \"Gold\", \"Coal\" or \"Granite\"");
    tint = luaData.getOrDefault("tint", tint);
    if(tint > 0xFFFFFF)
        throw GameDataError(context + ": tint must be a color like 0xB07040");
    luaData.checkUnused();
}

namespace {
/// Liest die Einfärbung (0xRRGGBB)
unsigned readTint(CheckedLuaTable& luaData, const std::string& context)
{
    const unsigned tint = luaData.getOrDefault("tint", 0xFFFFFFu);
    if(tint > 0xFFFFFF)
        throw GameDataError(context + ": tint must be a color like 0xB07040");
    return tint;
}
/// Liest wood oder sapling (eine Tag-Abfrage), leer wenn nicht angegeben
TagQuery readTreeWare(CheckedLuaTable& luaData, const char* field, const std::string& context)
{
    if(const auto value = luaData.getOptional<kaguya::LuaRef>(field))
        return parseTagQuery(*value, context + ", " + field);
    return {};
}
} // namespace

TreeDesc::TreeDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Tree species");
    const std::string context = "Tree species '" + name + "' (rttr:AddTree)";
    title = luaData.getOrDefault("title", name);
    luaData.getOrThrow(look, "look");
    tint = readTint(luaData, context);
    wood = readTreeWare(luaData, "wood", context);
    sapling = readTreeWare(luaData, "sapling", context);
    fellable = luaData.getOrDefault("fellable", true);
    if(!fellable && !wood.empty())
        throw GameDataError(context + ": a tree with fellable = false has no wood (nobody fells it)");
    luaData.checkUnused();
}

AnimalDesc::AnimalDesc(const kaguya::LuaTable& luaTable)
{
    CheckedLuaTable luaData(luaTable);
    name = readIdentifier(luaData, "Animal");
    const std::string context = "Animal '" + name + "' (rttr:AddAnimal)";
    title = luaData.getOrDefault("title", name);
    luaData.getOrThrow(look, "look");
    tint = readTint(luaData, context);
    if(const auto value = luaData.getOptional<kaguya::LuaRef>("yield"))
        yield = readHundredths(*value, MAX_ANIMAL_YIELD, "yield (compared to a stag)", context);
    huntable = luaData.getOrDefault("huntable", true);
    luaData.checkUnused();
}

BuiltinTreeDesc parseBuiltinTree(const kaguya::LuaTable& luaTable, const std::string& species)
{
    const std::string context = "Tree species '" + species + "' (rttr:SetTree)";
    CheckedLuaTable luaData(luaTable);
    BuiltinTreeDesc result;
    result.title = luaData.getOptional<std::string>("title");
    result.wood = readTreeWare(luaData, "wood", context);
    result.sapling = readTreeWare(luaData, "sapling", context);
    luaData.checkUnused();
    return result;
}

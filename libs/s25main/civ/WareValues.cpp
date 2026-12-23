// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/WareValues.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/PlayerResearch.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MilitaryConsts.h"
#include <algorithm>

namespace civ {

namespace {
    constexpr Worth UNKNOWN = -1;
    /// Arbeiter, die zu ihrer Quelle gehen, brauchen im Mittel doppelt so lange wie die Arbeitszeit der Spieldaten
    /// (der Weg steht nicht darin). Gilt, solange der Spieler keine Messung hat
    constexpr Worth WALK_FACTOR = 2;
    /// So lange müssen die Gebäude eines Typs zusammen gearbeitet haben, damit die Messung gilt (Spielminuten)
    constexpr unsigned MIN_MEASURED_MINUTES = 3;
    /// Grenzen der gemessenen Arbeitszeit gegenüber den Spieldaten: höchstens doppelt so schnell, höchstens 10-mal so
    /// langsam (Wüste mit weiten Wegen)
    constexpr Worth MAX_FASTER = 2, MAX_SLOWER = 10;
    /// Die Werte hängen voneinander ab (ein Werkzeug steckt in der Ware, aus der es gemacht wird). Sie sinken mit jedem
    /// Durchgang; höchstens so viele Durchgänge
    constexpr unsigned MAX_PASSES = 40;
    /// Karten bis zu so vielen Knoten werden ganz gezählt, größere jeder 2. Knoten in x und y
    constexpr unsigned MAX_NODES_FULL_COUNT = 65536;

    /// Der Arbeiter geht zu seiner Quelle (nicht: Mine und Brunnen, sie liegen unter dem Gebäude)
    bool walksToSource(const civai::Recipe& recipe)
    {
        switch(recipe.source.kind)
        {
            case civai::SourceKind::None:
            case civai::SourceKind::Ore:
            case civai::SourceKind::Water: return false;
            case civai::SourceKind::Trees:
            case civai::SourceKind::StonePiles:
            case civai::SourceKind::Fish:
            case civai::SourceKind::Animals:
            case civai::SourceKind::Land:
            case civai::SourceKind::MapObject:
            case civai::SourceKind::Plantable:
            case civai::SourceKind::Breeders: return true;
        }
        return false;
    }

    PlaceSize getPlaceSizeOf(const BuildingType bld)
    {
        return getPlaceSize(BUILDING_SIZE[bld]);
    }
} // namespace

PlaceSize getPlaceSize(const BuildingQuality quality)
{
    switch(quality)
    {
        case BuildingQuality::Mine: return PlaceSize::Mine;
        case BuildingQuality::House: return PlaceSize::Medium;
        case BuildingQuality::Castle:
        case BuildingQuality::Harbor: return PlaceSize::Large;
        case BuildingQuality::Nothing:
        case BuildingQuality::Flag:
        case BuildingQuality::Hut: break;
    }
    return PlaceSize::Small;
}

unsigned calcScarcity(const int64_t demand, const int64_t supply)
{
    if(demand <= 0)
        return MIN_SCARCITY;
    if(supply <= 0)
        return MAX_SCARCITY;
    return static_cast<unsigned>(std::clamp<int64_t>(demand * SCARCITY_UNIT / supply, MIN_SCARCITY, MAX_SCARCITY));
}

void ScarcityMean::Add(const unsigned scarcity)
{
    samples_[next_] = static_cast<uint16_t>(std::min(scarcity, MAX_SCARCITY));
    next_ = static_cast<uint8_t>((next_ + 1u) % SCARCITY_SAMPLES);
    num_ = static_cast<uint8_t>(std::min<unsigned>(num_ + 1u, SCARCITY_SAMPLES));
}

unsigned ScarcityMean::Get() const
{
    if(num_ == 0)
        return MIN_SCARCITY;
    unsigned sum = 0;
    for(unsigned i = 0; i < num_; ++i)
        sum += samples_[i];
    return sum / num_;
}

void ScarcityMean::Serialize(SerializedGameData& sgd) const
{
    sgd.PushUnsignedChar(num_);
    sgd.PushUnsignedChar(next_);
    for(unsigned i = 0; i < num_; ++i)
        sgd.PushUnsignedShort(samples_[i]);
}

void ScarcityMean::Deserialize(SerializedGameData& sgd)
{
    num_ = static_cast<uint8_t>(std::min<unsigned>(sgd.PopUnsignedChar(), SCARCITY_SAMPLES));
    next_ = static_cast<uint8_t>(sgd.PopUnsignedChar() % SCARCITY_SAMPLES);
    samples_ = {};
    for(unsigned i = 0; i < num_; ++i)
        samples_[i] = sgd.PopUnsignedShort();
}

Worth WareValues::GetGroupWorth(const std::vector<GoodType>& wares) const
{
    Worth best = UNKNOWN, bestOfAll = UNKNOWN;
    for(const GoodType good : wares)
    {
        if(good == GoodType::Nothing || wares_[good].base <= 0)
            continue;
        const Worth worth = GetWorth(good);
        if(bestOfAll == UNKNOWN || worth < bestOfAll)
            bestOfAll = worth;
        if(obtainable_[good] && (best == UNKNOWN || worth < best))
            best = worth;
    }
    return std::max<Worth>(0, best != UNKNOWN ? best : bestOfAll);
}

Worth WareValues::GetGroupBase(const std::vector<GoodType>& wares) const
{
    Worth best = UNKNOWN, bestOfAll = UNKNOWN;
    for(const GoodType good : wares)
    {
        if(good == GoodType::Nothing || wares_[good].base <= 0)
            continue;
        const Worth base = wares_[good].base;
        if(bestOfAll == UNKNOWN || base < bestOfAll)
            bestOfAll = base;
        if(obtainable_[good] && (best == UNKNOWN || base < best))
            best = base;
    }
    return std::max<Worth>(0, best != UNKNOWN ? best : bestOfAll);
}

Worth WareValues::GetCostWorth(const BuildingType bld) const
{
    Worth result = 0;
    for(const CostEntry& entry : BUILDING_COSTS[bld])
        result += static_cast<Worth>(entry.amount) * GetGroupWorth(entry.wares);
    return result;
}

unsigned WareValues::GetFreeLandShare() const
{
    return own_.land == 0 ? 0u : static_cast<unsigned>(uint64_t(own_.free[PlaceSize::Small]) * 1000u / own_.land);
}

std::optional<BuildingType> getCheapestMilitaryBuilding(const GamePlayer& player, const WareValues& values)
{
    std::optional<BuildingType> best;
    Worth bestWorth = 0;
    for(const BuildingType bld : BuildingProperties::GetMilitaryBuildings())
    {
        if(!player.IsBuildingEnabled(bld) || BUILDING_COSTS[bld].empty())
            continue;
        const Worth worth = values.GetCostWorth(bld);
        if(!best || worth < bestWorth)
        {
            best = bld;
            bestWorth = worth;
        }
    }
    return best;
}

void WareValues::SetPlaces(const GamePlayer& player, const PlaceNodes& own, const PlaceNodes& unowned)
{
    uint32_t numMilitary = 0;
    for(const nobMilitary* building : player.GetBuildingRegister().GetMilitaryBuildings())
    {
        // Erst ein besetztes Militärgebäude bringt Land
        if(!building->IsNewBuilt())
            ++numMilitary;
    }
    // Neuland je Militärgebäude: was seit der letzten Zählung dazukam, geteilt durch die neu besetzten
    if(placesCounted_ && numMilitary > numMilitary_ && own.land > own_.land)
    {
        newLandSamples_.push_back((own.land - own_.land) / (numMilitary - numMilitary_));
        if(newLandSamples_.size() > NEW_LAND_SAMPLES)
            newLandSamples_.erase(newLandSamples_.begin());
    }
    if(!newLandSamples_.empty())
    {
        uint64_t sum = 0;
        for(const uint32_t sample : newLandSamples_)
            sum += sample;
        newLand_ = static_cast<uint32_t>(std::max<uint64_t>(1, sum / newLandSamples_.size()));
    }
    own_ = own;
    unowned_ = unowned;
    numMilitary_ = numMilitary;
    placesCounted_ = true;
}

void WareValues::Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                        const unsigned gf)
{
    UpdateBases(player, forecast, snapshot, gf);
    UpdateScarcities(player, forecast, snapshot);
    UpdatePlacesAndPeople(player, snapshot, gf);
    computed_ = true;
}

void WareValues::UpdateBases(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                             const unsigned gf)
{
    const std::vector<civai::Recipe>& recipes = forecast.GetGraph().GetRecipes();
    const Content& content = getActiveContent();
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    const Worth gfsPerMinute = EconomyStatistics::GetGFsPerMinute();

    // Was sich in den Durchgängen nicht ändert, je Rezept
    struct RecipeInfo
    {
        bool allowed = false;
        /// Je Produkt: Arbeitszeit für 1 Stück und Arbeitsschritte für 1 Stück (in Hundertsteln)
        std::vector<Worth> workTime, steps;
        /// Werkzeuge in den Gebäuden des Typs: Ware und Zahl; numBuildings: auf so viele verteilt sich ihr Verschleiß
        std::vector<std::pair<GoodType, unsigned>> tools;
        unsigned numBuildings = 0;
    };
    std::vector<RecipeInfo> infos(recipes.size());
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        RecipeInfo& info = infos[i];
        info.allowed = player.IsBuildingEnabled(recipe.building);
        // Waren je Arbeitsschritt mit den Werkzeugen, die gerade in den Gebäuden sind (Mittel der Gebäude)
        Worth ratioSum = 0;
        if(BuildingProperties::IsUsual(recipe.building))
        {
            for(const nobUsual* building : player.GetBuildingRegister().GetBuildings(recipe.building))
            {
                ++info.numBuildings;
                ratioSum += building->GetOutputRatio(std::nullopt);
                for(const nobUsual::ToolSlot& slot : building->GetToolSlots())
                {
                    if(slot.tool == GoodType::Nothing)
                        continue;
                    const auto it = std::find_if(info.tools.begin(), info.tools.end(),
                                                 [&](const auto& entry) { return entry.first == slot.tool; });
                    if(it == info.tools.end())
                        info.tools.emplace_back(slot.tool, 1u);
                    else
                        ++it->second;
                }
            }
        }
        const Worth ratio =
          std::max<Worth>(1, info.numBuildings > 0 ? ratioSum / info.numBuildings : Worth(recipe.outputRatio));
        const Worth nominalSteps = std::max<Amount>(1, forecast.GetNominalSteps(recipe.building));
        const Worth walk = walksToSource(recipe) ? WALK_FACTOR : 1;
        // Gemessen: Ist-Arbeitszeit ÷ hergestellte Waren. Nur bei einem Produkt oder wenn das Gebäude sein Produkt
        // nicht wählt (der Holzfäller bringt das Holz des gefällten Baums). Bei mehreren Gruppen verteilt sich die
        // Arbeitszeit auf ihre Produkte: Dort gilt die Zeit der Spieldaten
        Worth measured = UNKNOWN;
        if(recipe.numGroups == 1u && (recipe.outputs.size() == 1u || recipe.source.kind == civai::SourceKind::Trees))
        {
            Worth made = 0;
            for(const GoodType good : recipe.outputs)
                made += stats.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf);
            const auto worked = static_cast<Worth>(forecast.GetMeasure(recipe.building).workedGFs);
            if(made >= 3 && worked >= gfsPerMinute * MIN_MEASURED_MINUTES)
                measured = worked * WORTH_UNIT / (gfsPerMinute * made);
        }
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            const Worth outputSteps = std::max(1u, recipe.outputSteps[k]);
            // Schritte je Stück in Hundertsteln, Zeit je Stück = Schritte ÷ Schritte je Minute
            const Worth steps = std::max<Worth>(1, outputSteps * 100 / ratio);
            const Worth nominal = std::max<Worth>(1, steps * WORTH_UNIT / nominalSteps);
            info.steps.push_back(steps);
            info.workTime.push_back(measured == UNKNOWN ? nominal * walk :
                                                          std::clamp(measured, std::max<Worth>(1, nominal / MAX_FASTER),
                                                                     nominal * MAX_SLOWER));
        }
    }

    // Durchgänge, bis sich nichts mehr ändert: Der Grundwert ist der kleinste über alle Rezepte. Zuerst nur Gebäude,
    // die der Spieler bauen darf; Waren, die er noch nicht herstellen kann, danach über die gesperrten Gebäude
    helpers::EnumArray<Worth, GoodType> base;
    std::fill(base.begin(), base.end(), UNKNOWN);
    helpers::EnumArray<bool, GoodType> fixed{};
    // Aufwand für 1 Stück des k-ten Produkts, UNKNOWN: ein Eingang hat noch keinen Wert
    const auto calcCost = [&](const unsigned i, const unsigned k) -> Worth {
        const civai::Recipe& recipe = recipes[i];
        const RecipeInfo& info = infos[i];
        // Eingänge und Verschleiß je Arbeitsschritt, in Hundertsteln des Werts
        Worth perStep = 0;
        for(const civai::RecipeInput& input : recipe.inputs)
        {
            Worth cheapest = UNKNOWN;
            for(const GoodType good : input.wares)
            {
                // Was das Gebäude selbst herstellt (Saatgut der Plantagen), kostet nichts
                Worth cost = UNKNOWN;
                if(helpers::contains(recipe.byproducts, good) || helpers::contains(recipe.outputs, good))
                    cost = 0;
                else if(base[good] != UNKNOWN)
                    cost = base[good] * static_cast<Worth>(input.AmountOf(good));
                if(cost != UNKNOWN && (cheapest == UNKNOWN || cost < cheapest))
                    cheapest = cost;
            }
            if(cheapest == UNKNOWN)
                return UNKNOWN;
            perStep += cheapest;
        }
        for(const auto& [tool, count] : info.tools)
        {
            const ToolInfo* desc = content.GetTool(tool);
            if(desc && desc->durability > 0 && base[tool] > 0)
                perStep += base[tool] * 100 * static_cast<Worth>(count)
                           / (static_cast<Worth>(desc->durability) * info.numBuildings);
        }
        // Nebenprodukte, die einen eigenen Wert haben (der zurückgegebene Eimer), senken den Aufwand für die Eingänge
        Worth credit = 0;
        for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
        {
            const GoodType good = recipe.byproducts[j];
            if(base[good] <= 0 || !isProductUnlocked(player, recipe.byproductTechs[j]))
                continue;
            credit += base[good] * static_cast<Worth>(recipe.byproductAmounts[j] * recipe.byproductShares[j]) / 10000;
        }
        const Worth materials = perStep * info.steps[k] / 10000;
        return info.workTime[k] + std::max<Worth>(0, materials - credit);
    };
    for(const bool withLocked : {false, true})
    {
        for(unsigned pass = 0; pass < MAX_PASSES; ++pass)
        {
            bool changed = false;
            for(unsigned i = 0; i < recipes.size(); ++i)
            {
                if(!infos[i].allowed && !withLocked)
                    continue;
                for(unsigned k = 0; k < recipes[i].outputs.size(); ++k)
                {
                    const GoodType good = recipes[i].outputs[k];
                    if(fixed[good] || (!withLocked && !isProductUnlocked(player, recipes[i].outputTechs[k])))
                        continue;
                    const Worth cost = calcCost(i, k);
                    if(cost != UNKNOWN && (base[good] == UNKNOWN || cost < base[good]))
                    {
                        base[good] = cost;
                        changed = true;
                    }
                }
            }
            if(!changed)
                break;
        }
        for(const auto good : helpers::enumRange<GoodType>())
            fixed[good] = base[good] != UNKNOWN;
        if(!withLocked)
        {
            for(const auto good : helpers::enumRange<GoodType>())
                obtainable_[good] = base[good] != UNKNOWN;
        }
    }
    for(const auto good : helpers::enumRange<GoodType>())
    {
        wares_[good].base = std::max<Worth>(0, base[good]);
        if(snapshot.inWarehouses[good] > 0)
            obtainable_[good] = true;
    }
}

helpers::EnumArray<unsigned, KnowledgeType>
calcKnowledgeScarcities(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot)
{
    const GameWorld& world = player.GetGameWorld();
    const TechTree& techTree = world.GetTechTree();
    helpers::EnumArray<unsigned, KnowledgeType> result;
    std::fill(result.begin(), result.end(), MIN_SCARCITY);
    const std::optional<TechIdx> current = player.GetResearch().GetCurrent();
    if(!current)
        return result;
    const KnowledgePoints missing = getMissingKnowledge(world, player.GetPlayerId(), *current);
    for(const auto type : helpers::enumRange<KnowledgeType>())
    {
        if(missing[type] <= 0)
            continue;
        // In Hundertsteln eines Zehntelpunkts: die Medien der nächsten Bilanzlänge und die unterwegs, dazu die
        // Punkte der Gebäude, die gerade gebaut werden
        int64_t coming = 0;
        for(const GoodType medium : techTree.GetContent().GetKnowledgeMedia())
        {
            const ForecastStatus& status = forecast.GetWare(medium);
            const int64_t pieces =
              status.production + status.onTheWay + static_cast<Amount>(status.inTransit) * AMOUNT_UNIT;
            coming += getTenthsOfNewMedia(player, medium, type, pieces, AMOUNT_UNIT);
        }
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            const int points = techTree.GetBuildingKnowledge(bld)[type];
            if(points > 0)
                coming +=
                  static_cast<int64_t>(snapshot.buildings[bld].numSites) * points * KNOWLEDGE_SCALE * AMOUNT_UNIT;
        }
        result[type] = calcScarcity(static_cast<int64_t>(missing[type]) * AMOUNT_UNIT, coming);
    }
    return result;
}

void WareValues::UpdateScarcities(const GamePlayer& player, const EconomyForecast& forecast,
                                  const EconomySnapshot& snapshot)
{
    // Bedarf: angefragt, geplant und was in der Bilanzlänge verbraucht wird (mindestens so viel wie in der letzten, für
    // alle Zwecke, auch auf Baustellen). Angebot: im Lager, unterwegs und was in der Bilanzlänge hergestellt wird. Gilt
    // auch für Waren, die noch niemand herstellt
    const auto scarcityOf = [](const ForecastStatus& status) {
        const Amount consumption =
          std::max(status.consumption, static_cast<Amount>(BALANCE_MINUTES) * status.consumptionPerMinute);
        return calcScarcity(status.openDemand + status.planned + consumption,
                            static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay + status.production);
    };
    helpers::EnumArray<unsigned, GoodType> scarcities{};
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good != GoodType::Nothing)
            scarcities[good] = scarcityOf(forecast.GetWare(good));
    }
    // Eine Ware ist so knapp wie die knappste Gruppe, die ein Abnehmer genau so anfragt und die sie decken kann
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(wares.size() < 2u)
            continue;
        const unsigned scarcity = scarcityOf(forecast.GetGroup(wares));
        for(const GoodType good : wares)
            scarcities[good] = std::max(scarcities[good], scarcity);
    }
    // Wissensmedien verbraucht niemand: Sie sind so knapp wie die Wissenspunkte ihrer Art (F-157)
    const std::vector<GoodType>& media = getActiveContent().GetKnowledgeMedia();
    if(!media.empty())
    {
        const auto knowledgeScarcities = calcKnowledgeScarcities(player, forecast, snapshot);
        for(const GoodType medium : media)
        {
            const KnowledgePoints points = getActiveContent().GetKnowledgeOf(medium);
            for(const auto type : helpers::enumRange<KnowledgeType>())
            {
                if(points[type] > 0)
                    scarcities[medium] = std::max(scarcities[medium], knowledgeScarcities[type]);
            }
        }
    }
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good != GoodType::Nothing)
            wares_[good].scarcity.Add(scarcities[good]);
    }
}

void WareValues::UpdatePlacesAndPeople(const GamePlayer& player, const EconomySnapshot& snapshot, const unsigned gf)
{
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const Content& content = getActiveContent();
    // Arbeiter: ein Teil eines Lagerhauses (das billigste, das Gehilfen aufnimmt; Bauwerte auch, wenn es noch gesperrt
    // ist)
    Worth warehouse = GetCostWorth(BuildingType::Storehouse);
    worker_.base = std::max<Worth>(1, warehouse / HELPERS_PER_WAREHOUSE);
    int64_t workersNeeded = 0;
    for(const auto job : helpers::enumRange<Job>())
        workersNeeded += snapshot.jobsWanted[job];
    for(const noBuildingSite* site : buildings.GetBuildingSites())
        workersNeeded += BuildingProperties::IsUsual(site->GetBuildingType()) ? 1 : 0;
    worker_.scarcity.Add(calcScarcity(workersNeeded, snapshot.inWarehousesPeople[Job::Helper]));

    // Soldat: 1 Gehilfe und die Waren der Rekrutierung
    soldier_.base = worker_.base;
    // Je Eintrag die billigste Ware, die der Spieler bekommen kann (Schwert aus Bronze oder Eisen)
    for(const std::vector<GoodType>& wares : content.GetRecruitmentWares())
        soldier_.base += GetGroupBase(wares);
    int64_t soldiers = 0;
    for(const Job job : SOLDIER_JOBS)
        soldiers += snapshot.inWarehousesPeople[job];
    soldier_.scarcity.Add(calcScarcity(static_cast<int64_t>(snapshot.openSoldiers) + SOLDIER_RESERVE, soldiers));

    // Bauplätze: Kosten der Ausdehnung ÷ Bauplätze, die das Neuland eines Militärgebäudes bringt
    const std::optional<BuildingType> military = getCheapestMilitaryBuilding(player, *this);
    Worth expansion = 0;
    if(military)
    {
        const MilitaryValues values = content.GetMilitaryValues(*military);
        expansion = GetCostWorth(*military) + static_cast<Worth>(values.soldiers) * soldier_.GetWorth();
        // Ohne Messung: die Hälfte der Fläche seines Radius (es steht an der Grenze)
        if(newLandSamples_.empty())
            newLand_ = (3u * values.radius * (values.radius + 1u) + 1u) / 2u;
    }
    // Bedarf: Baustellen und was in der Bilanzlänge fertig wurde (so viel wird in der nächsten wieder gebaut)
    helpers::EnumArray<int64_t, PlaceSize> needed{};
    const auto addNeeded = [&needed](const BuildingType bld) {
        const PlaceSize size = getPlaceSizeOf(bld);
        ++needed[size];
        // Ein großes Gebäude belegt auch einen mittleren und einen kleinen Bauplatz
        if(size == PlaceSize::Large)
            ++needed[PlaceSize::Medium];
        if(size == PlaceSize::Large || size == PlaceSize::Medium)
            ++needed[PlaceSize::Small];
    };
    for(const noBuildingSite* site : buildings.GetBuildingSites())
        addNeeded(site->GetBuildingType());
    const unsigned window = BALANCE_MINUTES * EconomyStatistics::GetGFsPerMinute();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const nobUsual* building : buildings.GetBuildings(bld))
        {
            if(gf < building->GetFinishedGF() + window && building->GetFinishedGF() > 0)
                addNeeded(bld);
        }
    }
    // Anteil des Landes, auf dem gebaut werden kann: im Land ohne Besitzer (dorthin geht die Ausdehnung), sonst im
    // eigenen
    const PlaceNodes& sample = unowned_.land > 0 ? unowned_ : own_;
    unsigned smallerScarcity = MIN_SCARCITY;
    for(const auto size : helpers::enumRange<PlaceSize>())
    {
        // Bauplätze je Militärgebäude in Hundertsteln, mindestens 0,1
        // (noch nicht gezählt: ein Viertel des Neulands ist frei)
        const int64_t gained = sample.land > 0 ? static_cast<int64_t>(newLand_) * sample.free[size] * 100
                                                   / (static_cast<int64_t>(sample.land) * NODES_PER_PLACE) :
                                                 static_cast<int64_t>(newLand_) * 25 / NODES_PER_PLACE;
        places_[size].base = expansion * 100 / std::max<int64_t>(10, gained);
        unsigned scarcity = calcScarcity(needed[size] * NODES_PER_PLACE, own_.free[size]);
        // Ein großer Bauplatz ist auch ein mittlerer und ein kleiner: Er ist mindestens so knapp wie diese
        if(size == PlaceSize::Medium || size == PlaceSize::Large)
            scarcity = std::max(scarcity, smallerScarcity);
        if(size != PlaceSize::Mine)
            smallerScarcity = scarcity;
        places_[size].scarcity.Add(scarcity);
    }
}

void WareValues::Serialize(SerializedGameData& sgd) const
{
    const auto pushEntry = [&sgd](const ValueEntry& entry) {
        sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(entry.base, 0, UINT32_MAX)));
        entry.scarcity.Serialize(sgd);
    };
    for(const auto good : helpers::enumRange<GoodType>())
    {
        pushEntry(wares_[good]);
        sgd.PushBool(obtainable_[good]);
    }
    for(const auto size : helpers::enumRange<PlaceSize>())
        pushEntry(places_[size]);
    pushEntry(worker_);
    pushEntry(soldier_);
    for(const PlaceNodes* nodes : {&own_, &unowned_})
    {
        for(const uint32_t num : nodes->free)
            sgd.PushUnsignedInt(num);
        sgd.PushUnsignedInt(nodes->land);
    }
    sgd.PushBool(placesCounted_);
    sgd.PushBool(computed_);
    sgd.PushUnsignedInt(numMilitary_);
    sgd.PushUnsignedInt(newLand_);
    sgd.PushVarSize(static_cast<unsigned>(newLandSamples_.size()));
    for(const uint32_t sample : newLandSamples_)
        sgd.PushUnsignedInt(sample);
}

void WareValues::Deserialize(SerializedGameData& sgd)
{
    const auto popEntry = [&sgd](ValueEntry& entry) {
        entry.base = sgd.PopUnsignedInt();
        entry.scarcity.Deserialize(sgd);
    };
    for(const auto good : helpers::enumRange<GoodType>())
    {
        popEntry(wares_[good]);
        obtainable_[good] = sgd.PopBool();
    }
    for(const auto size : helpers::enumRange<PlaceSize>())
        popEntry(places_[size]);
    popEntry(worker_);
    popEntry(soldier_);
    for(PlaceNodes* nodes : {&own_, &unowned_})
    {
        for(uint32_t& num : nodes->free)
            num = sgd.PopUnsignedInt();
        nodes->land = sgd.PopUnsignedInt();
    }
    placesCounted_ = sgd.PopBool();
    computed_ = sgd.PopBool();
    numMilitary_ = sgd.PopUnsignedInt();
    newLand_ = sgd.PopUnsignedInt();
    newLandSamples_.resize(sgd.PopVarSize());
    for(uint32_t& sample : newLandSamples_)
        sample = sgd.PopUnsignedInt();
}

void countPlaces(GameWorldBase& world)
{
    const unsigned numPlayers = world.GetNumPlayers();
    std::vector<PlaceNodes> own(numPlayers);
    PlaceNodes unowned;
    // Große Karten: jeder 2. Knoten in x und y, jeder zählt für 4
    const MapExtent size = world.GetSize();
    const unsigned stride = static_cast<unsigned>(size.x) * size.y <= MAX_NODES_FULL_COUNT ? 1u : 2u;
    const uint32_t weight = stride * stride;
    MapPoint pt(0, 0);
    for(unsigned y = 0; y < size.y; y += stride)
    {
        pt.y = static_cast<MapCoord>(y);
        for(unsigned x = 0; x < size.x; x += stride)
        {
            pt.x = static_cast<MapCoord>(x);
            const MapNode& node = world.GetNode(pt);
            // Wasser und anderes Gelände, das keinem gehört und auf dem nie jemand baut, zählt mit: Neuland enthält es
            // auch
            BuildingQuality quality = node.bq;
            PlaceNodes* nodes = &unowned;
            if(node.owner != 0)
            {
                if(node.owner > numPlayers)
                    continue;
                nodes = &own[node.owner - 1u];
                quality = world.AdjustBQ(pt, static_cast<unsigned char>(node.owner - 1u), node.bq);
            }
            nodes->land += weight;
            switch(quality)
            {
                case BuildingQuality::Nothing:
                case BuildingQuality::Flag: break;
                case BuildingQuality::Mine: nodes->free[PlaceSize::Mine] += weight; break;
                case BuildingQuality::Harbor:
                case BuildingQuality::Castle: nodes->free[PlaceSize::Large] += weight; [[fallthrough]];
                case BuildingQuality::House: nodes->free[PlaceSize::Medium] += weight; [[fallthrough]];
                case BuildingQuality::Hut: nodes->free[PlaceSize::Small] += weight; break;
            }
        }
    }
    for(unsigned i = 0; i < numPlayers; ++i)
    {
        GamePlayer& player = world.GetPlayer(i);
        if(player.isUsed())
            player.GetWareDistribution().SetPlaces(player, own[i], unowned);
    }
}

} // namespace civ

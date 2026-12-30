// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/WareValues.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "EconomyStatistics.h"
#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "ai/civ/EconomyGraph.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/Guests.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeContainers.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MilitaryConsts.h"
#include <algorithm>

namespace civ {

namespace {
    constexpr Worth UNKNOWN = -1;
    /// So lange müssen die Gebäude eines Typs zusammen gearbeitet haben, damit die Messung gilt (Spielminuten)
    constexpr unsigned MIN_MEASURED_MINUTES = 3;
    /// Die Werte hängen voneinander ab (ein Werkzeug steckt in der Ware, aus der es gemacht wird). Sie sinken mit jedem
    /// Durchgang; höchstens so viele Durchgänge
    constexpr unsigned MAX_PASSES = 40;
    /// Mit den Waren, die ein Gebäudetyp wirklich verbraucht, kostet eine Ware höchstens so viele Mal so viel wie auf
    /// dem billigsten Weg (sonst könnten sich die Werte in Kreisläufen hochschaukeln)
    constexpr Worth MAX_MIXTURE_FACTOR = 3;
    /// Knoten je Bauplatz, wo dicht gebaut wird. Nur solange die Bauplätze noch nicht gezählt sind
    constexpr unsigned NODES_PER_PLACE = 4;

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

template<class T_GetValue>
Worth WareValues::GetCheapestOf(const std::vector<GoodType>& wares, const T_GetValue& getValue) const
{
    // Zuerst Waren, die der Spieler gezielt herstellen kann, dann die er nur nebenbei bekommt, dann alle
    std::array<Worth, 3> best;
    best.fill(UNKNOWN);
    for(const GoodType good : wares)
    {
        if(good == GoodType::Nothing || wares_[good].base <= 0)
            continue;
        const Worth value = getValue(good);
        const unsigned first = !obtainable_[good] ? 2u : !isMainProduct_[good] ? 1u : 0u;
        for(unsigned i = first; i < best.size(); ++i)
        {
            if(best[i] == UNKNOWN || value < best[i])
                best[i] = value;
        }
    }
    for(const Worth value : best)
    {
        if(value != UNKNOWN)
            return value;
    }
    return 0;
}

Worth WareValues::GetGroupWorth(const std::vector<GoodType>& wares) const
{
    return GetCheapestOf(wares, [this](const GoodType good) { return GetWorth(good); });
}

Worth WareValues::GetGroupBase(const std::vector<GoodType>& wares) const
{
    return GetCheapestOf(wares, [this](const GoodType good) { return wares_[good].base; });
}

Worth WareValues::GetCostWorth(const BuildingType bld) const
{
    Worth result = 0;
    for(const CostEntry& entry : BUILDING_COSTS[bld])
        result += static_cast<Worth>(entry.amount) * GetGroupWorth(entry.wares);
    return result;
}

unsigned WareValues::GetPlaceDensity() const
{
    return own_.land == 0 ? 0u : static_cast<unsigned>(uint64_t(own_.places[PlaceSize::Small]) * 1000u / own_.land);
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
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const Worth gfsPerMinute = EconomyStatistics::GetGFsPerMinute();

    // Was sich in den Durchgängen nicht ändert, je Rezept
    struct RecipeInfo
    {
        /// Der Spieler darf das Gebäude bauen, und das Rezept kann er in seinem Land nutzen (isReachable)
        bool allowed = false;
        /// Je Produkt: Arbeitszeit für 1 Stück und Arbeitsschritte für 1 Stück (in Hundertsteln)
        std::vector<Worth> workTime, steps;
        /// Alle Stücke, die mit 1 Stück des Hauptprodukts entstehen, auch dieses (Hundertstel): mit den erforschten
        /// Nebenprodukten und mit allen
        Worth pieces = 100, allPieces = 100;
        /// Nebenprodukte, die einen Teil der Kosten tragen (Nummern in Recipe::byproducts)
        std::vector<unsigned> products;
        /// Nebenprodukte, die nur zurückkommen (der WoodenBucket des Wassers): Ihr Wert senkt die Kosten der Eingänge
        std::vector<unsigned> returned;
        /// Je Eingang die Waren, die der Gebäudetyp in der Bilanzlänge davon verbraucht hat (Stück)
        std::vector<std::vector<std::pair<GoodType, Worth>>> used;
        /// Werkzeuge in den Gebäuden des Typs: Ware und Zahl; numBuildings: auf so viele verteilt sich ihr Verschleiß
        std::vector<std::pair<GoodType, unsigned>> tools;
        unsigned numBuildings = 0;
    };
    // W2 (Nutzer 2026-12-24): Ein Rezept mit eigener Pflanze, eigenem Vorkommen oder Erz zählt nur, wenn der Spieler es
    // nutzen kann. Beispiel: Yarn ist in Europa nicht so billig, wie es mit Baumwolle wäre
    const auto isReachable = [&](const civai::Recipe& recipe) {
        if(recipe.source.kind != civai::SourceKind::MapObject && recipe.source.kind != civai::SourceKind::Plantable
           && recipe.source.kind != civai::SourceKind::Ore)
            return true;
        const auto isInOwnLand = [&](const civai::Source& source) {
            return std::binary_search(own_.sources.begin(), own_.sources.end(), makeSourceCode(source));
        };
        if(!placesCounted_)
            return true;
        // Eine Pflanze braucht mehr als einen Platz, an dem sie wachsen kann: Saatgut, das der Spieler besitzt, oder
        // ein wildes Vorkommen in seinem Land (F-203). Sonst zählte OldWorldCotton für den Wert von Cotton, obwohl er
        // nie welche anbauen kann
        const std::vector<GoodType>& seeds =
          player.GetGameWorld().GetDistributionData().products[recipe.building].GetOwnSeeds(recipe.group);
        const bool hasStart =
          recipe.source.kind != civai::SourceKind::Plantable || seeds.empty()
          || isInOwnLand({civai::SourceKind::MapObject, recipe.source.index})
          || helpers::contains_if(seeds, [&](const GoodType seed) { return player.GetInventory()[seed] > 0; });
        if(hasStart && isInOwnLand(recipe.source))
            return true;
        if(helpers::contains_if(recipe.outputs, [&](const GoodType good) {
               return stats.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf) > 0;
           }))
            return true;
        return BuildingProperties::IsUsual(recipe.building)
               && helpers::contains_if(buildings.GetBuildings(recipe.building), [&](const nobUsual* building) {
                      return building->HasSourceForRecipe(recipe.group);
                  });
    };
    // Saatgut und Setzlinge dienen nur dazu, dieselbe Pflanze wieder zu bekommen: Sie tragen keine Kosten
    const auto isRenewing = [&](const civai::Recipe& recipe, const GoodType good) {
        return helpers::contains(recipe.inputWares, good) || content.GetTreeOfSapling(good);
    };
    std::vector<RecipeInfo> infos(recipes.size());
    isMainProduct_ = {};
    for(unsigned i = 0; i < recipes.size(); ++i)
    {
        const civai::Recipe& recipe = recipes[i];
        RecipeInfo& info = infos[i];
        info.allowed = player.IsBuildingEnabled(recipe.building) && isReachable(recipe);
        for(const GoodType good : recipe.outputs)
            isMainProduct_[good] = true;
        for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
        {
            const GoodType good = recipe.byproducts[j];
            if(helpers::contains(recipe.returned, good))
            {
                info.returned.push_back(j);
                continue;
            }
            if(isRenewing(recipe, good))
                continue;
            const Worth pieces = static_cast<Worth>(recipe.byproductAmounts[j]) * recipe.byproductShares[j] / 100;
            info.products.push_back(j);
            info.allPieces += pieces;
            if(isProductUnlocked(player, recipe.byproductTechs[j]))
                info.pieces += pieces;
        }
        for(const civai::RecipeInput& input : recipe.inputs)
        {
            info.used.emplace_back();
            for(const GoodType good : input.wares)
            {
                const Worth used = stats.GetUsedBy(recipe.building, good, BALANCE_MINUTES, gf);
                if(used > 0)
                    info.used.back().emplace_back(good, used);
            }
        }
        // Waren je Arbeitsschritt mit den Werkzeugen, die gerade in den Gebäuden sind (Mittel der Gebäude)
        Worth ratioSum = 0;
        if(BuildingProperties::IsUsual(recipe.building))
        {
            for(const nobUsual* building : buildings.GetBuildings(recipe.building))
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
        // Gemessen: Ist-Arbeitszeit ÷ Arbeitsschritte, die in den hergestellten Waren stecken, also mit Wegen und
        // Werkzeugen. Auch Gebäude mit mehreren Gruppen oder Produkten (Fehler bis 2026-12-24: Seit die Farmen, Sammler
        // und Minen zusammengelegt sind, galt für alle ihre Waren die Zeit der Spieldaten. Eine Faser zählte so 3- bis
        // 4-mal so viel Arbeit, wie wirklich in ihr steckte)
        Worth measuredStep = UNKNOWN;
        {
            const Amount madeSteps = forecast.GetMadeSteps(recipe.building, ratio);
            Amount made = 0;
            for(const unsigned other : forecast.GetGraph().GetRecipesOf(recipe.building))
            {
                for(const GoodType good : recipes[other].outputs)
                    made += stats.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf);
            }
            const auto worked = static_cast<Worth>(forecast.GetMeasure(recipe.building).workedGFs);
            if(made >= 3 && madeSteps > 0 && worked >= gfsPerMinute * MIN_MEASURED_MINUTES)
                measuredStep = worked * WORTH_UNIT * 100 / (gfsPerMinute * madeSteps);
        }
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            const Worth outputSteps = std::max(1u, recipe.outputSteps[k]);
            // Schritte je Stück in Hundertsteln, Zeit je Stück = Schritte ÷ Schritte je Minute
            const Worth steps = std::max<Worth>(1, outputSteps * 100 / ratio);
            const Worth nominal = std::max<Worth>(1, steps * WORTH_UNIT / nominalSteps);
            info.steps.push_back(steps);
            info.workTime.push_back(
              measuredStep == UNKNOWN ?
                nominal * walk :
                std::clamp(measuredStep * steps / 100, std::max<Worth>(1, nominal / MAX_FASTER), nominal * MAX_SLOWER));
        }
    }

    using Bases = helpers::EnumArray<Worth, GoodType>;
    // Kosten eines Eingangs je Arbeitsschritt in Hundertsteln des Werts, UNKNOWN: keine Ware hat einen Wert.
    // withMixture (W3): das Mittel der Waren, die der Gebäudetyp wirklich verbraucht hat, sonst die billigste
    const auto calcInputCost = [&](const Bases& base, const unsigned i, const unsigned inputIdx,
                                   const bool withMixture) -> Worth {
        const civai::Recipe& recipe = recipes[i];
        const civai::RecipeInput& input = recipe.inputs[inputIdx];
        // Was das Gebäude selbst herstellt (Saatgut der Plantagen), kostet nichts
        const auto getBase = [&](const GoodType good) {
            return helpers::contains(recipe.byproducts, good) || helpers::contains(recipe.outputs, good) ? 0 :
                                                                                                           base[good];
        };
        if(withMixture)
        {
            Worth worth = 0, steps = 0;
            for(const auto& [good, used] : infos[i].used[inputIdx])
            {
                if(getBase(good) == UNKNOWN)
                    continue;
                worth += used * getBase(good);
                steps += used * 10000 / static_cast<Worth>(std::max(1u, input.AmountOf(good)));
            }
            if(steps > 0)
                return worth * 10000 / steps;
        }
        Worth cheapest = UNKNOWN;
        for(const GoodType good : input.wares)
        {
            if(getBase(good) == UNKNOWN)
                continue;
            const Worth cost = getBase(good) * static_cast<Worth>(input.AmountOf(good));
            if(cheapest == UNKNOWN || cost < cheapest)
                cheapest = cost;
        }
        return cheapest;
    };
    // Aufwand für 1 Stück des k-ten Produkts und jedes seiner Nebenprodukte, UNKNOWN: ein Eingang hat noch keinen Wert
    const auto calcCost = [&](const Bases& base, const unsigned i, const unsigned k, const bool withLocked,
                              const bool withMixture) -> Worth {
        const civai::Recipe& recipe = recipes[i];
        const RecipeInfo& info = infos[i];
        // Eingänge und Verschleiß je Arbeitsschritt, in Hundertsteln des Werts
        Worth perStep = 0;
        for(unsigned inputIdx = 0; inputIdx < recipe.inputs.size(); ++inputIdx)
        {
            const Worth cost = calcInputCost(base, i, inputIdx, withMixture);
            if(cost == UNKNOWN)
                return UNKNOWN;
            perStep += cost;
        }
        for(const auto& [tool, count] : info.tools)
        {
            const ToolInfo* desc = content.GetTool(tool);
            if(desc && desc->durability > 0 && base[tool] > 0)
                perStep += base[tool] * 100 * static_cast<Worth>(count)
                           / (static_cast<Worth>(desc->durability) * info.numBuildings);
        }
        Worth credit = 0;
        for(const unsigned j : info.returned)
        {
            const GoodType good = recipe.byproducts[j];
            if(base[good] > 0 && isProductUnlocked(player, recipe.byproductTechs[j]))
                credit +=
                  base[good] * static_cast<Worth>(recipe.byproductAmounts[j] * recipe.byproductShares[j]) / 10000;
        }
        const Worth materials = perStep * info.steps[k] / 10000;
        // W1 (F-176): Die Kosten verteilen sich gleich auf alle Stücke, die dabei entstehen
        return std::max<Worth>(1, (info.workTime[k] + std::max<Worth>(0, materials - credit)) * 100
                                    / (withLocked ? info.allPieces : info.pieces));
    };
    // Ruft use(Ware, Kosten) für jedes Produkt des Rezepts auf, das es für den Spieler gibt
    const auto forEachProduct = [&](const Bases& base, const unsigned i, const bool withLocked, const bool withMixture,
                                    const auto& use) {
        const civai::Recipe& recipe = recipes[i];
        for(unsigned k = 0; k < recipe.outputs.size(); ++k)
        {
            if(!withLocked && !isProductUnlocked(player, recipe.outputTechs[k]))
                continue;
            const Worth cost = calcCost(base, i, k, withLocked, withMixture);
            if(cost == UNKNOWN)
                continue;
            use(recipe.outputs[k], cost);
            for(const unsigned j : infos[i].products)
            {
                if(withLocked || isProductUnlocked(player, recipe.byproductTechs[j]))
                    use(recipe.byproducts[j], cost);
            }
        }
    };

    // 1. Der billigste Weg. Durchgänge, bis sich nichts mehr ändert: Der Grundwert ist der kleinste über alle Rezepte.
    // Zuerst nur Rezepte, die der Spieler nutzen kann; Waren, die er noch nicht herstellen kann, danach über die
    // anderen
    Bases base;
    std::fill(base.begin(), base.end(), UNKNOWN);
    helpers::EnumArray<bool, GoodType> fixed{};
    for(const bool withLocked : {false, true})
    {
        for(unsigned pass = 0; pass < MAX_PASSES; ++pass)
        {
            bool changed = false;
            for(unsigned i = 0; i < recipes.size(); ++i)
            {
                if(!infos[i].allowed && !withLocked)
                    continue;
                forEachProduct(base, i, withLocked, false, [&](const GoodType good, const Worth cost) {
                    if(!fixed[good] && (base[good] == UNKNOWN || cost < base[good]))
                    {
                        base[good] = cost;
                        changed = true;
                    }
                });
            }
            if(!changed)
                break;
        }
        for(const auto good : helpers::enumRange<GoodType>())
            fixed[good] = base[good] != UNKNOWN;
        if(!withLocked)
            obtainable_ = fixed;
    }
    // 2. Mit den Waren, die wirklich verbraucht werden (W3). Beispiel: Die SpinningMill bekommt 6 Reed und 1 SheepWool:
    // Yarn kostet das Mittel davon, nicht nur die billigste Faser. Die Werte steigen vom billigsten Weg aus, höchstens
    // auf das MAX_MIXTURE_FACTOR-Fache
    const Bases cheapest = base;
    for(unsigned pass = 0; pass < MAX_PASSES; ++pass)
    {
        Bases next;
        std::fill(next.begin(), next.end(), UNKNOWN);
        for(unsigned i = 0; i < recipes.size(); ++i)
        {
            if(!infos[i].allowed)
                continue;
            forEachProduct(base, i, false, true, [&](const GoodType good, const Worth cost) {
                if(next[good] == UNKNOWN || cost < next[good])
                    next[good] = cost;
            });
        }
        bool changed = false;
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(next[good] == UNKNOWN || !obtainable_[good])
                continue;
            const Worth value = std::clamp(next[good], cheapest[good], cheapest[good] * MAX_MIXTURE_FACTOR);
            changed |= value != base[good];
            base[good] = value;
        }
        if(!changed)
            break;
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

std::vector<DemandGroup> calcDemandGroups(const GamePlayer& player, const EconomyForecast& forecast)
{
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    const Content& content = getActiveContent();
    // Bedarf: angefragt, geplant und was in der Bilanzlänge verbraucht wird (mindestens so viel wie in der letzten, für
    // alle Zwecke, auch auf Baustellen). Angebot: im Lager, unterwegs und was in der Bilanzlänge hergestellt wird. Gilt
    // auch für Waren, die noch niemand herstellt
    const auto getSupply = [](const ForecastStatus& status) {
        return static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay + status.production;
    };
    const auto makeGroup = [&](const std::vector<GoodType>& wares) {
        const ForecastStatus status = forecast.GetGroup(wares);
        const Amount consumption =
          std::max(status.consumption, static_cast<Amount>(BALANCE_MINUTES) * status.consumptionPerMinute);
        return DemandGroup{wares, status.openDemand + status.planned + consumption, getSupply(status)};
    };
    // Die Gruppen, die ein Abnehmer genau so anfragt
    std::vector<std::vector<GoodType>> groups;
    helpers::EnumArray<bool, GoodType> isAsked{};
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(wares.size() < 2u)
            continue;
        groups.push_back(wares);
        for(const GoodType good : wares)
            isAsked[good] = true;
    }
    const auto addGroup = [&groups](const std::vector<GoodType>& wares) {
        if(!helpers::contains(groups, wares))
            groups.push_back(wares);
    };
    std::vector<DemandGroup> result;
    for(const auto good : content.GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        std::vector<unsigned> takers = data.consumersOf[good];
        helpers::erase_if(takers, [&](const unsigned i) { return data.consumers[i].size() < 2u; });
        const ForecastStatus& status = forecast.GetWare(good);
        if(content.IsEquipment(good) || takers.empty())
        {
            result.push_back(makeGroup({good}));
            continue;
        }
        const Amount demand = forecast.GetDemandAlone(good);
        if(demand > 0)
            result.push_back({{good}, demand, getSupply(status)});
        else if(!isAsked[good] && status.consumptionPerMinute > 0)
        {
            // In der letzten Bilanzlänge verbraucht, aber gerade fragt sie niemand an: Es zählt der Eingang, der von
            // ihr genommen hat. Beispiel: Das Lager der Sawmill ist im Moment voll
            bool isUsed = false;
            for(const std::vector<GoodType>& wares : forecast.GetUsedGroups())
            {
                if(helpers::contains(wares, good))
                {
                    addGroup(wares);
                    isUsed = true;
                }
            }
            if(isUsed)
                continue;
            // Baustellen, die inzwischen fertig sind: Für welchen Eintrag der Baukosten sie verbaut wurde, ist nicht
            // bekannt. Es zählt der Abnehmer, dem am wenigsten fehlt
            const std::vector<GoodType>* best = nullptr;
            unsigned lowest = 0;
            for(const unsigned i : takers)
            {
                const unsigned scarcity = makeGroup(data.consumers[i]).GetScarcity();
                if(!best || scarcity < lowest)
                {
                    best = &data.consumers[i];
                    lowest = scarcity;
                }
            }
            addGroup(*best);
        }
    }
    for(const std::vector<GoodType>& wares : groups)
        result.push_back(makeGroup(wares));
    return result;
}

void WareValues::UpdateScarcities(const GamePlayer& player, const EconomyForecast& forecast,
                                  const EconomySnapshot& snapshot)
{
    helpers::EnumArray<unsigned, GoodType> scarcities{};
    for(const auto good : getActiveContent().GetGoods())
    {
        useBase_[good] = wares_[good].base;
        if(good != GoodType::Nothing)
            scarcities[good] = MIN_SCARCITY;
    }
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    std::vector<std::optional<unsigned>> groupScarcities(data.groups.size());
    // Eine Ware ist so knapp wie die knappste Gruppe, die sie decken kann
    for(const DemandGroup& group : calcDemandGroups(player, forecast))
    {
        const unsigned scarcity = group.GetScarcity();
        if(const std::optional<unsigned> idx = data.FindGroup(group.wares))
            groupScarcities[*idx] = std::max(groupScarcities[*idx].value_or(MIN_SCARCITY), scarcity);
        const Worth groupBase = group.wares.size() > 1u ? GetGroupBase(group.wares) : 0;
        for(const GoodType good : group.wares)
        {
            // Der Abnehmer, dem sie am meisten fehlt, bestimmt auch, was sie wert ist (GetUseBase)
            if(scarcity > scarcities[good] && groupBase > 0 && !getActiveContent().IsEquipment(good))
                useBase_[good] = std::min(wares_[good].base, groupBase);
            scarcities[good] = std::max(scarcities[good], scarcity);
        }
    }
    // Die Haushalte haben zu wenig verschiedene Waren: Ihr Bedürfnis ist knapp, auch wenn von einer davon viel da ist
    for(const EconomyForecast::HouseholdSupply& entry : forecast.GetHouseholdSupplies())
    {
        const std::optional<unsigned> idx = data.FindGroup(getActiveContent().GetNeeds()[entry.need].wares);
        if(idx && entry.usable < entry.demand)
        {
            groupScarcities[*idx] =
              std::max(groupScarcities[*idx].value_or(MIN_SCARCITY), calcScarcity(entry.demand, entry.usable));
        }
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
    groups_.resize(data.groups.size());
    for(unsigned i = 0; i < data.groups.size(); ++i)
    {
        // Niemand nimmt gerade diese Gruppe: Eine ihrer Waren, die niemandem fehlt, genügt
        unsigned lowest = MAX_SCARCITY;
        for(const GoodType good : data.groups[i].wares)
            lowest = std::min(lowest, scarcities[good]);
        groups_[i].Add(groupScarcities[i].value_or(lowest));
    }
}

void WareValues::UpdatePlacesAndPeople(const GamePlayer& player, const EconomySnapshot& snapshot, const unsigned gf)
{
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const Content& content = getActiveContent();
    // Siedler: ohne Bevölkerung ein Teil eines Lagerhauses (das billigste, das Gehilfen aufnimmt; Bauwerte auch, wenn
    // es noch gesperrt ist)
    worker_.base = std::max<Worth>(1, GetCostWorth(BuildingType::Storehouse) / HELPERS_PER_WAREHOUSE);
    const bool hasPopulation = usesPopulation(player.GetGameWorld());
    // Bevölkerung: die Nahrung, die ein neuer Siedler kostet. Beispiel: Aus 4 Bewohnern werden in 10 Minuten 5 (Faktor
    // 1,25), sie essen in dieser Zeit je 0,2 Nahrung: 0,8 Nahrung
    if(content.GetPopulation())
    {
        Worth food = 0, factor = Curve::ONE;
        for(const Need& need : content.GetNeeds())
        {
            if(!need.MakesGrowth())
                continue;
            const auto gives = static_cast<Worth>(getMeanGives(need, [](GoodType) { return 0; }));
            food += GetGroupBase(need.wares) * 100 / gives * static_cast<Worth>(need.amount);
            factor = factor * need.GetPopulationFactor(100) / Curve::ONE;
        }
        // Hundertstel ÷ Tausendstel
        if(factor > Curve::ONE)
            worker_.base = std::max<Worth>(1, food * 10 / (factor - Curve::ONE));
    }
    // Bedarf ÷ Angebot der nächsten 10 Minuten, bei Siedlern und Betten wie bei den Waren
    if(hasPopulation)
    {
        const PopulationBalance balance = player.GetPopulation().CalcBalance(snapshot);
        worker_.scarcity.Add(calcScarcity(balance.GetSettlersNeeded(), balance.GetSettlersAvailable()));
        bed_.scarcity.Add(calcScarcity(balance.GetBedsNeeded(), balance.GetBedsAvailable()));
    } else
    {
        int64_t workersNeeded = 0;
        for(const auto job : helpers::enumRange<Job>())
            workersNeeded += snapshot.jobsWanted[job];
        for(const noBuildingSite* site : buildings.GetBuildingSites())
            workersNeeded += BuildingProperties::IsUsual(site->GetBuildingType()) ? 1 : 0;
        worker_.scarcity.Add(calcScarcity(workersNeeded, snapshot.freeSettlers));
    }

    // Soldat: 1 Siedler und die Waren der Rekrutierung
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
        const int64_t gained = sample.land > 0 ?
                                 static_cast<int64_t>(newLand_) * sample.places[size] * 100 / sample.land :
                                 static_cast<int64_t>(newLand_) * 25 / NODES_PER_PLACE;
        places_[size].base = expansion * 100 / std::max<int64_t>(10, gained);
        unsigned scarcity = calcScarcity(needed[size], own_.places[size]);
        // Ein großer Bauplatz ist auch ein mittlerer und ein kleiner: Er ist mindestens so knapp wie diese
        if(size == PlaceSize::Medium || size == PlaceSize::Large)
            scarcity = std::max(scarcity, smallerScarcity);
        if(size != PlaceSize::Mine)
            smallerScarcity = scarcity;
        places_[size].scarcity.Add(scarcity);
    }

    // Bett: das billigste Wohnhaus, das der Spieler bauen darf, mit seinem Bauplatz. Jeder Siedler braucht eins
    bed_.base = 0;
    if(!hasPopulation)
        return;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const auto& dwelling = content.GetDwelling(bld);
        if(!BuildingProperties::IsHouse(bld) || !dwelling || dwelling->beds == 0 || !player.IsBuildingEnabled(bld))
            continue;
        const Worth perBed =
          std::max<Worth>(1, (GetCostWorth(bld) + places_[getPlaceSizeOf(bld)].GetWorth()) / dwelling->beds);
        if(bed_.base == 0 || perBed < bed_.base)
            bed_.base = perBed;
    }
    worker_.base += bed_.base;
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
        sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(useBase_[good], 0, UINT32_MAX)));
        sgd.PushBool(obtainable_[good]);
        sgd.PushBool(isMainProduct_[good]);
    }
    for(const auto size : helpers::enumRange<PlaceSize>())
        pushEntry(places_[size]);
    pushEntry(worker_);
    pushEntry(bed_);
    pushEntry(soldier_);
    sgd.PushVarSize(static_cast<unsigned>(groups_.size()));
    for(const ScarcityMean& group : groups_)
        group.Serialize(sgd);
    for(const PlaceNodes* nodes : {&own_, &unowned_})
    {
        for(const uint32_t num : nodes->places)
            sgd.PushUnsignedInt(num);
        for(const uint32_t num : nodes->nodes)
            sgd.PushUnsignedInt(num);
        sgd.PushUnsignedInt(nodes->land);
        helpers::pushContainer(sgd, nodes->sources);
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
        useBase_[good] = sgd.PopUnsignedInt();
        obtainable_[good] = sgd.PopBool();
        isMainProduct_[good] = sgd.PopBool();
    }
    for(const auto size : helpers::enumRange<PlaceSize>())
        popEntry(places_[size]);
    popEntry(worker_);
    popEntry(bed_);
    popEntry(soldier_);
    groups_.resize(sgd.PopVarSize());
    for(ScarcityMean& group : groups_)
        group.Deserialize(sgd);
    for(PlaceNodes* nodes : {&own_, &unowned_})
    {
        for(uint32_t& num : nodes->places)
            num = sgd.PopUnsignedInt();
        for(uint32_t& num : nodes->nodes)
            num = sgd.PopUnsignedInt();
        nodes->land = sgd.PopUnsignedInt();
        helpers::popContainer(sgd, nodes->sources);
    }
    placesCounted_ = sgd.PopBool();
    computed_ = sgd.PopBool();
    numMilitary_ = sgd.PopUnsignedInt();
    newLand_ = sgd.PopUnsignedInt();
    newLandSamples_.resize(sgd.PopVarSize());
    for(uint32_t& sample : newLandSamples_)
        sample = sgd.PopUnsignedInt();
}

uint32_t makeSourceCode(const civai::Source& source)
{
    return (static_cast<uint32_t>(source.kind) << 16u) | source.index;
}

namespace {
    /// Je Spieler: welche Vorkommen, Erze und Pflanzen es in seinem Land gibt
    std::vector<std::vector<uint32_t>> findSources(const GameWorldBase& world)
    {
        const DistributionData& data = world.GetDistributionData();
        std::vector<std::vector<uint32_t>> result(world.GetNumPlayers());
        // Nur Neues eintragen: Die Listen sind kurz und bleiben sortiert
        const auto add = [](std::vector<uint32_t>& list, const civai::SourceKind kind, const unsigned index) {
            const uint32_t code = makeSourceCode({kind, index});
            const auto it = std::lower_bound(list.begin(), list.end(), code);
            if(it == list.end() || *it != code)
                list.insert(it, code);
        };
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            const MapNode& node = world.GetNode(pt);
            if(node.owner == 0 || node.owner > result.size())
                continue;
            std::vector<uint32_t>& list = result[node.owner - 1u];
            if(node.resources.getAmount() > 0)
                add(list, civai::SourceKind::Ore, static_cast<unsigned>(node.resources.getType()));
            if(const auto* deposit = world.GetSpecObj<noDeposit>(pt))
                add(list, civai::SourceKind::MapObject, deposit->GetObjectIdx());
            if(const GuestList* guests = getHostGuests(world, pt))
            {
                for(const GuestList::Guest& guest : guests->Get())
                    add(list, civai::SourceKind::MapObject, guest.objIdx);
            }
            if(const uint64_t plants = data.GetPlantsAt(pt))
            {
                for(unsigned i = 0; i < data.plants.size(); ++i)
                {
                    if(plants & (uint64_t(1) << i))
                        add(list, civai::SourceKind::Plantable, data.plants[i]);
                }
            }
        }
        return result;
    }
} // namespace

void countPlaces(GameWorldBase& world)
{
    const unsigned numPlayers = world.GetNumPlayers();
    std::vector<PlaceNodes> own(numPlayers);
    std::vector<std::vector<uint32_t>> sources = findSources(world);
    for(unsigned i = 0; i < numPlayers; ++i)
        own[i].sources = std::move(sources[i]);
    PlaceNodes unowned;
    // Je Knoten ein Bit je Größe: zu nah an einem Gebäude dieser Größe, das in Gedanken schon steht
    std::vector<uint8_t> isTooNear(prodOfComponents(world.GetSize()), 0u);
    const auto addPlace = [&](PlaceNodes& nodes, const MapPoint pt, const PlaceSize size) {
        const auto bit = static_cast<uint8_t>(1u << static_cast<unsigned>(size));
        ++nodes.nodes[size];
        if(isTooNear[world.GetIdx(pt)] & bit)
            return;
        ++nodes.places[size];
        for(const MapPoint neighbour : world.GetNeighbours(pt))
        {
            isTooNear[world.GetIdx(neighbour)] |= bit;
            if(size != PlaceSize::Large)
                continue;
            for(const MapPoint next : world.GetNeighbours(neighbour))
                isTooNear[world.GetIdx(next)] |= bit;
        }
    };
    RTTR_FOREACH_PT(MapPoint, world.GetSize())
    {
        const MapNode& node = world.GetNode(pt);
        // Wasser und anderes Gelände, das keinem gehört und auf dem nie jemand baut, zählt mit: Neuland enthält es auch
        BuildingQuality quality = node.bq;
        PlaceNodes* nodes = &unowned;
        if(node.owner != 0)
        {
            if(node.owner > numPlayers)
                continue;
            nodes = &own[node.owner - 1u];
            quality = world.AdjustBQ(pt, static_cast<unsigned char>(node.owner - 1u), node.bq);
        }
        ++nodes->land;
        switch(quality)
        {
            case BuildingQuality::Nothing:
            case BuildingQuality::Flag: break;
            case BuildingQuality::Mine: addPlace(*nodes, pt, PlaceSize::Mine); break;
            case BuildingQuality::Harbor:
            case BuildingQuality::Castle: addPlace(*nodes, pt, PlaceSize::Large); [[fallthrough]];
            case BuildingQuality::House: addPlace(*nodes, pt, PlaceSize::Medium); [[fallthrough]];
            case BuildingQuality::Hut: addPlace(*nodes, pt, PlaceSize::Small); break;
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

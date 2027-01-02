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
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MilitaryConsts.h"
#include <algorithm>
#include <memory>

namespace civ {

namespace {
    constexpr Worth UNKNOWN = -1;
    /// Beim ersten Mal hängt alles voneinander ab: Preise von Lohn und Gebäudewert, der Gebäudewert von den Preisen. So
    /// viele Runden, bis es zusammenpasst. Danach genügt eine, denn sie beginnt mit den Werten der letzten
    constexpr unsigned FIRST_ROUNDS = 4;
    /// Höchstens so viele Durchgänge für die Preise jetzt. Fertig, wenn sich keiner mehr um 1/PRICE_ACCURACY ändert
    constexpr unsigned MAX_PRICE_PASSES = 20;
    constexpr Worth PRICE_ACCURACY = 200;
    /// Ein Eingang ist höchstens so viel wert, wie sein bester Käufer daraus macht: So viele Stufen der Kette zurück
    constexpr unsigned BUYER_PASSES = 4;
    /// Die Anteile der Waren eines Arbeitsschritts an seinen Kosten sind ein Mittel über 60 Rechnungen (10 Minuten)
    constexpr int COST_SHARE_STEPS = 60;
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

    /// Ganze Wurzel, auf jedem Rechner gleich
    uint64_t calcRoot(const uint64_t value)
    {
        uint64_t result = 0;
        for(uint64_t bit = uint64_t(1) << 31u; bit > 0; bit >>= 1u)
        {
            if((result + bit) * (result + bit) <= value)
                result += bit;
        }
        return result;
    }
} // namespace

unsigned calcPriceRise(const unsigned scarcity, const unsigned halfSteps)
{
    if(scarcity <= SCARCITY_UNIT)
        return scarcity;
    uint64_t result = SCARCITY_UNIT;
    for(unsigned i = 0; i < halfSteps / 2u && result < MAX_SCARCITY; ++i)
        result = result * scarcity / SCARCITY_UNIT;
    if(halfSteps % 2u != 0 && result < MAX_SCARCITY)
        result = result * calcRoot(uint64_t(scarcity) * SCARCITY_UNIT) / SCARCITY_UNIT;
    return static_cast<unsigned>(std::min<uint64_t>(result, MAX_SCARCITY));
}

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
    // Zuerst Waren, die der Spieler gezielt herstellen kann, dann die nur mit anderen zusammen kommen, dann alle
    std::array<Worth, 3> best;
    best.fill(UNKNOWN);
    for(const GoodType good : wares)
    {
        if(good == GoodType::Nothing || wares_[good].base <= 0)
            continue;
        const Worth value = getValue(good);
        const unsigned first = !obtainable_[good] ? 2u : !canBeOrdered_[good] ? 1u : 0u;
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

Worth WareValues::GetConstructionWorth(const BuildingType bld, const bool atNormalPrices) const
{
    Worth result = 0;
    std::vector<std::pair<GoodType, unsigned>> wares;
    for(const CostEntry& entry : BUILDING_COSTS[bld])
    {
        result +=
          static_cast<Worth>(entry.amount) * (atNormalPrices ? GetGroupBase(entry.wares) : GetGroupWorth(entry.wares));
        if(!entry.wares.empty())
            wares.emplace_back(entry.wares.front(), entry.amount);
    }
    return result + costs_.GetBuildingWork(wares);
}

Worth WareValues::GetBuildingWorth(const BuildingType bld, const bool atNormalPrices) const
{
    return GetConstructionWorth(bld, atNormalPrices) + places_[getPlaceSizeOf(bld)].GetWorth();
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

/// Normale Preise und Preise jetzt (WareValues.h). Alle Rezepte des Spiels, für einen Spieler und eine Rechnung
class WareValues::PriceCalculation
{
public:
    PriceCalculation(WareValues& values, const GamePlayer& player, const EconomyForecast& forecast,
                     const WorkOfTypes& work, unsigned gf);

    /// Normale Preise: was es kostet, 1 Stück herzustellen und ins Lager zu bringen
    void CalcNormalPrices();
    /// Preise jetzt, nach der Knappheit
    void CalcPricesNow();

private:
    using Prices = helpers::EnumArray<Worth, GoodType>;

    /// Was sich in den Durchgängen nicht ändert, je Rezept
    struct RecipeInfo
    {
        /// Der Spieler darf das Gebäude bauen, und das Rezept kann er in seinem Land nutzen (IsReachable)
        bool allowed = false;
        /// Je Ware, die es als erste herstellt: Arbeitszeit für 1 Stück und Arbeitsschritte für 1 Stück (Hundertstel)
        std::vector<Worth> workTime, steps;
        /// Die weiteren Waren desselben Arbeitsschritts (Nummern in Recipe::byproducts) und wie viele davon mit
        /// 1 Stück der ersten entstehen (Hundertstel)
        std::vector<std::pair<unsigned, Worth>> others;
        /// Waren, die nur zurückkommen (der WoodenBucket des Wassers): Ihr Wert senkt die Kosten der Eingänge
        std::vector<unsigned> returned;
        /// Je Eingang die Waren, die der Gebäudetyp in der Bilanzlänge davon verbraucht hat (Stück)
        std::vector<std::vector<std::pair<GoodType, Worth>>> used;
        /// Werkzeuge in den Gebäuden des Typs: Ware und Zahl; numBuildings: auf so viele verteilt sich ihr Verschleiß
        std::vector<std::pair<GoodType, unsigned>> tools;
        unsigned numBuildings = 0;
        /// Mindestens ein Gebäude hat seine Anlaufzeit hinter sich
        bool hasStartedUp = false;
    };
    /// Ein Weg zu einer Ware: Rezept, welche seiner ersten Waren, und die Ware selbst (Nummer in others, -1: die erste)
    struct Way
    {
        unsigned recipe = 0, output = 0;
        int other = -1;
    };
    /// Was die Ware auf einem Weg kostet
    struct Offer
    {
        BuildingType building;
        Worth cost;
        Way way;
    };

    bool IsReachable(const civai::Recipe& recipe) const;
    void InitInfo(unsigned i);
    /// Kosten eines Eingangs je Arbeitsschritt in Hundertsteln des Werts, UNKNOWN: keine Ware hat einen Wert.
    /// withMixture (W3): das Mittel der Waren, die der Gebäudetyp wirklich verbraucht hat, sonst die billigste
    Worth CalcInputCost(const Prices& prices, unsigned i, unsigned inputIdx, bool withMixture) const;
    /// Verschleiß der Werkzeuge je Arbeitsschritt in Hundertsteln des Werts
    Worth CalcWear(const Prices& prices, unsigned i) const;
    /// Aufwand für 1 Stück der ersten Ware mit allen weiteren. Nichts: Ein Eingang hat noch keinen Wert
    std::optional<PriceParts> CalcStep(const Prices& prices, unsigned i, unsigned output, bool withMixture) const;
    GoodType GetGood(const Way& way) const;
    /// Der Anteil einer Ware an diesem Aufwand und ihr Weg ins Lager
    PriceParts GetShare(const PriceParts& step, const Way& way, bool withLocked) const;
    std::optional<PriceParts> CalcParts(const Prices& prices, const Way& way) const;
    /// Ruft use(Ware, Kosten, Weg) für jede Ware des Rezepts auf, die es für den Spieler gibt
    template<class T_Use>
    void ForEachWare(const Prices& prices, unsigned i, bool withLocked, bool withMixture, const T_Use& use) const;
    /// Der teuerste Weg, der für den Bedarf noch gebraucht wird. offers wird dabei sortiert
    const Offer& ChooseOffer(GoodType good, std::vector<Offer>& offers) const;
    /// Ein Eingang ist höchstens so viel wert, wie sein bester Käufer daraus macht
    void LimitToBestBuyer(Prices& prices) const;
    /// Kosten zu den Preisen jetzt (GetCostNow)
    void CalcCostsNow(const Prices& prices, const Prices& normalCosts);
    /// Kann ein Gebäude des Spielers die Waren dieses Rezepts jetzt herstellen? (CanBeMadeNow)
    void FindWhatCanBeMadeNow();
    /// Nahrung, Wasser und Wärme, die die Haushalte brauchen, weil die billigeren zusammen nicht reichen
    void FindWaresForNeeds();
    /// Was der Abnehmer bezahlt, der am meisten bezahlt (GetUseWorth). Preise jetzt in values_.prices_
    Worth CalcUsePrice(GoodType good) const;
    /// Verlust: Was ein Abnehmer für die Waren eines Arbeitsschritts bezahlt, minus verbrauchte Waren, Arbeit und Weg.
    /// output: eine der Waren, zwischen denen das Gebäude wählt. Nichts: Das gibt es für den Spieler nicht
    std::optional<bool> IsLoss(const Prices& prices, unsigned i, unsigned output) const;
    /// Was eine Stelle in jedem Gebäudetyp je Arbeitsminute einbringt (WareValues::GetJobIncome)
    void CalcJobIncomes(const Prices& prices);
    /// Dasselbe für ein Rezept. Nichts: Der Spieler kann es nicht nutzen, oder ein Eingang hat keinen Wert
    std::optional<Worth> CalcJobIncome(const Prices& prices, unsigned i) const;

    static Worth GetSum(const PriceParts& parts) { return parts.wares + parts.work + parts.building + parts.transport; }

    WareValues& values_;
    const GamePlayer& player_;
    const EconomyForecast& forecast_;
    const WorkOfTypes& work_;
    const EconomyStatistics& stats_;
    const Content& content_;
    const std::vector<civai::Recipe>& recipes_;
    const unsigned gf_;
    std::vector<RecipeInfo> infos_;
    /// Je Ware, wie viele jeder Gebäudetyp davon in der Bilanzlänge hergestellt hat
    helpers::EnumArray<std::vector<std::pair<BuildingType, Worth>>, GoodType> made_;
    /// Der Weg, nach dem sich der normale Preis richtet
    helpers::EnumArray<std::optional<Way>, GoodType> ways_;
    /// FindWaresForNeeds
    helpers::EnumArray<bool, GoodType> isForNeed_{};
};

WareValues::PriceCalculation::PriceCalculation(WareValues& values, const GamePlayer& player,
                                               const EconomyForecast& forecast, const WorkOfTypes& work,
                                               const unsigned gf)
    : values_(values), player_(player), forecast_(forecast), work_(work), stats_(player.GetEconomyStatistics()),
      content_(getActiveContent()), recipes_(forecast.GetGraph().GetRecipes()), gf_(gf)
{
    infos_.resize(recipes_.size());
    values_.canBeOrdered_ = {};
    for(unsigned i = 0; i < recipes_.size(); ++i)
        InitInfo(i);
}

/// W2 (Nutzer 2026-12-24): Ein Rezept mit eigener Pflanze, eigenem Vorkommen oder Erz zählt nur, wenn der Spieler es
/// nutzen kann. Beispiel: Yarn ist in Europa nicht so billig, wie es mit Baumwolle wäre
bool WareValues::PriceCalculation::IsReachable(const civai::Recipe& recipe) const
{
    const std::vector<uint32_t>& sources = values_.own_.sources;
    const auto isInOwnLand = [&sources](const civai::Source& source) {
        return std::binary_search(sources.begin(), sources.end(), makeSourceCode(source));
    };
    // Hof mit mehreren Tierarten: Der Spieler hat Tiere dieser Art, oder sie leben wild in seinem Land
    if(const LuaWork* work = content_.GetLuaWork(recipe.building); work && work->HasSeveralBreeds())
    {
        const Breed& breed = work->capture->breeds[recipe.breed];
        return !values_.placesCounted_ || player_.GetInventory()[breed.ware] > 0
               || helpers::contains_if(
                 breed.animals, [&](const unsigned kind) { return isInOwnLand({civai::SourceKind::Animals, kind}); })
               || helpers::contains_if(player_.GetBuildingRegister().GetBuildings(recipe.building),
                                       [&](const nobUsual* building) { return building->GetBreed() == recipe.breed; });
    }
    if(recipe.source.kind != civai::SourceKind::MapObject && recipe.source.kind != civai::SourceKind::Plantable
       && recipe.source.kind != civai::SourceKind::Ore)
        return true;
    if(!values_.placesCounted_)
        return true;
    // Eine Pflanze braucht mehr als einen Platz, an dem sie wachsen kann: Saatgut, das der Spieler besitzt, oder ein
    // wildes Vorkommen in seinem Land (F-203). Sonst zählte OldWorldCotton für den Wert von Cotton, obwohl er nie
    // welche anbauen kann
    const std::vector<GoodType>& seeds =
      player_.GetGameWorld().GetDistributionData().products[recipe.building].GetOwnSeeds(recipe.group);
    const bool hasStart =
      recipe.source.kind != civai::SourceKind::Plantable || seeds.empty()
      || isInOwnLand({civai::SourceKind::MapObject, recipe.source.index})
      || helpers::contains_if(seeds, [&](const GoodType seed) { return player_.GetInventory()[seed] > 0; });
    if(hasStart && isInOwnLand(recipe.source))
        return true;
    if(helpers::contains_if(recipe.outputs, [&](const GoodType good) {
           return stats_.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf_) > 0;
       }))
        return true;
    return BuildingProperties::IsUsual(recipe.building)
           && helpers::contains_if(
             player_.GetBuildingRegister().GetBuildings(recipe.building),
             [&](const nobUsual* building) { return building->HasSourceForRecipe(recipe.group); });
}

void WareValues::PriceCalculation::InitInfo(const unsigned i)
{
    const civai::Recipe& recipe = recipes_[i];
    RecipeInfo& info = infos_[i];
    info.allowed = player_.IsBuildingEnabled(recipe.building) && IsReachable(recipe);
    const auto addMade = [&](const GoodType good) {
        std::vector<std::pair<BuildingType, Worth>>& made = made_[good];
        if(helpers::contains_if(made, [&](const auto& entry) { return entry.first == recipe.building; }))
            return;
        if(const unsigned num = stats_.GetProducedBy(recipe.building, good, BALANCE_MINUTES, gf_))
            made.emplace_back(recipe.building, num);
    };
    for(const GoodType good : recipe.outputs)
    {
        values_.canBeOrdered_[good] = true;
        addMade(good);
    }
    for(unsigned j = 0; j < recipe.byproducts.size(); ++j)
    {
        const GoodType good = recipe.byproducts[j];
        if(helpers::contains(recipe.returned, good))
            info.returned.push_back(j);
        // Saatgut und Setzlinge dienen nur dazu, dieselbe Pflanze wieder zu bekommen: Sie tragen keine Kosten
        else if(!helpers::contains(recipe.inputWares, good) && !content_.GetTreeOfSapling(good))
        {
            info.others.emplace_back(j,
                                     static_cast<Worth>(recipe.byproductAmounts[j]) * recipe.byproductShares[j] / 100);
            addMade(good);
        }
    }
    for(const civai::RecipeInput& input : recipe.inputs)
    {
        info.used.emplace_back();
        for(const GoodType good : input.wares)
        {
            const Worth used = stats_.GetUsedBy(recipe.building, good, BALANCE_MINUTES, gf_);
            if(used > 0)
                info.used.back().emplace_back(good, used);
        }
    }
    // Waren je Arbeitsschritt mit den Werkzeugen, die gerade in den Gebäuden sind (Mittel der Gebäude)
    Worth ratioSum = 0;
    if(BuildingProperties::IsUsual(recipe.building))
    {
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(recipe.building))
        {
            ++info.numBuildings;
            info.hasStartedUp |= gf_ >= getStartUpEnd(*building);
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
    const Worth gfsPerMinute = EconomyStatistics::GetGFsPerMinute();
    const Worth ratio =
      std::max<Worth>(1, info.numBuildings > 0 ? ratioSum / info.numBuildings : Worth(recipe.outputRatio));
    const Worth nominalSteps = std::max<Amount>(1, forecast_.GetNominalSteps(recipe.building));
    const Worth walk = walksToSource(recipe) ? WALK_FACTOR : 1;
    // Gemessen: Ist-Arbeitszeit ÷ Arbeitsschritte, die in den hergestellten Waren stecken, also mit Wegen und
    // Werkzeugen. Auch Gebäude mit mehreren Gruppen oder Waren (Fehler bis 2026-12-24: Seit die Farmen, Sammler und
    // Minen zusammengelegt sind, galt für alle ihre Waren die Zeit der Spieldaten. Eine Faser zählte so 3- bis 4-mal so
    // viel Arbeit, wie wirklich in ihr steckte). Jedes Gebäude zählt nach seiner Anlaufzeit
    Worth measuredStep = UNKNOWN;
    if(const TypeWork& work = work_[recipe.building]; work.IsMeasured())
    {
        const Amount madeSteps = forecast_.GetMadeSteps(
          recipe.building, ratio, [&work](const GoodType good) -> Amount { return work.GetMade(good); });
        Amount made = 0;
        for(const unsigned other : forecast_.GetGraph().GetRecipesOf(recipe.building))
        {
            for(const GoodType good : recipes_[other].outputs)
                made += work.GetMade(good);
        }
        if(made >= 3 && madeSteps > 0)
            measuredStep = static_cast<Worth>(work.workedGFs) * WORTH_UNIT * 100 / (gfsPerMinute * madeSteps);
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

Worth WareValues::PriceCalculation::CalcInputCost(const Prices& prices, const unsigned i, const unsigned inputIdx,
                                                  const bool withMixture) const
{
    const civai::Recipe& recipe = recipes_[i];
    const civai::RecipeInput& input = recipe.inputs[inputIdx];
    // Was das Gebäude selbst herstellt (Saatgut der Plantagen), kostet nichts
    const auto getPrice = [&](const GoodType good) {
        return helpers::contains(recipe.byproducts, good) || helpers::contains(recipe.outputs, good) ? 0 : prices[good];
    };
    if(withMixture)
    {
        Worth worth = 0, steps = 0;
        for(const auto& [good, used] : infos_[i].used[inputIdx])
        {
            if(getPrice(good) == UNKNOWN)
                continue;
            worth += used * getPrice(good);
            steps += used * 10000 / static_cast<Worth>(std::max(1u, input.AmountOf(good)));
        }
        if(steps > 0)
            return worth * 10000 / steps;
    }
    // Zuerst Waren, die der Spieler bekommen kann. Im ersten Durchgang (withMixture = false) haben die anderen noch
    // keinen Preis
    Worth cheapest = UNKNOWN, cheapestOfAll = UNKNOWN;
    for(const GoodType good : input.wares)
    {
        if(getPrice(good) == UNKNOWN)
            continue;
        const Worth cost = getPrice(good) * static_cast<Worth>(input.AmountOf(good));
        if(cheapestOfAll == UNKNOWN || cost < cheapestOfAll)
            cheapestOfAll = cost;
        if(values_.obtainable_[good] && (cheapest == UNKNOWN || cost < cheapest))
            cheapest = cost;
    }
    return withMixture && cheapest != UNKNOWN ? cheapest : cheapestOfAll;
}

Worth WareValues::PriceCalculation::CalcWear(const Prices& prices, const unsigned i) const
{
    const RecipeInfo& info = infos_[i];
    Worth result = 0;
    for(const auto& [tool, count] : info.tools)
    {
        const ToolInfo* desc = content_.GetTool(tool);
        if(desc && desc->durability > 0 && prices[tool] > 0)
            result += prices[tool] * 100 * static_cast<Worth>(count)
                      / (static_cast<Worth>(desc->durability) * info.numBuildings);
    }
    return result;
}

std::optional<PriceParts> WareValues::PriceCalculation::CalcStep(const Prices& prices, const unsigned i,
                                                                 const unsigned output, const bool withMixture) const
{
    const civai::Recipe& recipe = recipes_[i];
    const RecipeInfo& info = infos_[i];
    // Eingänge und Verschleiß je Arbeitsschritt, in Hundertsteln des Werts
    Worth perStep = CalcWear(prices, i);
    for(unsigned inputIdx = 0; inputIdx < recipe.inputs.size(); ++inputIdx)
    {
        const Worth cost = CalcInputCost(prices, i, inputIdx, withMixture);
        if(cost == UNKNOWN)
            return std::nullopt;
        perStep += cost;
    }
    Worth credit = 0;
    for(const unsigned j : info.returned)
    {
        const GoodType good = recipe.byproducts[j];
        if(prices[good] > 0 && isProductUnlocked(player_, recipe.byproductTechs[j]))
            credit += prices[good] * static_cast<Worth>(recipe.byproductAmounts[j] * recipe.byproductShares[j]) / 10000;
    }
    const ProductionCosts& costs = values_.costs_;
    PriceParts result;
    result.wares = std::max<Worth>(0, perStep * info.steps[output] / 10000 - credit);
    const Worth minuteWage = std::min(costs.GetMinuteWage(recipe.building), costs.GetMinuteCost(i));
    result.work = info.workTime[output] * minuteWage / WORTH_UNIT;
    result.building = info.workTime[output] * (costs.GetMinuteCost(i) - minuteWage) / WORTH_UNIT;
    return result;
}

GoodType WareValues::PriceCalculation::GetGood(const Way& way) const
{
    const civai::Recipe& recipe = recipes_[way.recipe];
    return way.other < 0 ? recipe.outputs[way.output] :
                           recipe.byproducts[infos_[way.recipe].others[static_cast<unsigned>(way.other)].first];
}

PriceParts WareValues::PriceCalculation::GetShare(const PriceParts& step, const Way& way, const bool withLocked) const
{
    const civai::Recipe& recipe = recipes_[way.recipe];
    // Die Kosten verteilen sich nach Menge mal Bedarf. Ohne Bedarf trägt eine Ware fast nichts
    const GoodType good = GetGood(way);
    const auto getNeed = [this](const GoodType ware) {
        return static_cast<Worth>(std::max<uint16_t>(1, values_.costShares_[ware]));
    };
    Worth all = 100 * getNeed(recipe.outputs[way.output]);
    for(const auto& [j, pieces] : infos_[way.recipe].others)
    {
        if(withLocked || isProductUnlocked(player_, recipe.byproductTechs[j]))
            all += pieces * getNeed(recipe.byproducts[j]);
    }
    const Worth need = getNeed(good) * 100;
    PriceParts result;
    result.wares = step.wares * need / all;
    result.work = step.work * need / all;
    result.building = step.building * need / all;
    result.transport = values_.costs_.GetTransportCost(good, recipe.building);
    if(GetSum(result) <= 0)
        result.work = 1;
    return result;
}

std::optional<PriceParts> WareValues::PriceCalculation::CalcParts(const Prices& prices, const Way& way) const
{
    const std::optional<PriceParts> step = CalcStep(prices, way.recipe, way.output, true);
    return step ? std::make_optional(GetShare(*step, way, false)) : std::nullopt;
}

template<class T_Use>
void WareValues::PriceCalculation::ForEachWare(const Prices& prices, const unsigned i, const bool withLocked,
                                               const bool withMixture, const T_Use& use) const
{
    const civai::Recipe& recipe = recipes_[i];
    for(unsigned k = 0; k < recipe.outputs.size(); ++k)
    {
        if(!withLocked && !isProductUnlocked(player_, recipe.outputTechs[k]))
            continue;
        const std::optional<PriceParts> step = CalcStep(prices, i, k, withMixture);
        if(!step)
            continue;
        use(recipe.outputs[k], GetSum(GetShare(*step, {i, k, -1}, withLocked)), Way{i, k, -1});
        for(unsigned other = 0; other < infos_[i].others.size(); ++other)
        {
            const unsigned j = infos_[i].others[other].first;
            if(!withLocked && !isProductUnlocked(player_, recipe.byproductTechs[j]))
                continue;
            const Way way{i, k, static_cast<int>(other)};
            use(recipe.byproducts[j], GetSum(GetShare(*step, way, withLocked)), way);
        }
    }
}

const WareValues::PriceCalculation::Offer& WareValues::PriceCalculation::ChooseOffer(const GoodType good,
                                                                                     std::vector<Offer>& offers) const
{
    std::stable_sort(offers.begin(), offers.end(),
                     [](const Offer& lhs, const Offer& rhs) { return lhs.cost < rhs.cost; });
    // Gebraucht wird, was hergestellt wurde. Gibt es zu viel, nur der Teil, für den es Bedarf gibt: Dann fallen zuerst
    // die teuren Wege weg. Beispiel: 10 Meat vom Hunter für 1,5 und 10 vom Slaughterhouse für 4. Bei x1.0 zählt das
    // Slaughterhouse, denn ohne es fehlte die Hälfte. Bei x0.5 reicht der Hunter
    Worth needed = 0;
    for(const auto& entry : made_[good])
        needed += entry.second;
    needed = needed * std::min(SCARCITY_UNIT, values_.wares_[good].scarcity.Get()) / SCARCITY_UNIT;
    if(needed <= 0)
        return offers.front();
    std::vector<BuildingType> counted;
    for(const Offer& offer : offers)
    {
        if(helpers::contains(counted, offer.building))
            continue;
        counted.push_back(offer.building);
        const auto it = helpers::find_if(made_[good], [&](const auto& entry) { return entry.first == offer.building; });
        if(it == made_[good].end())
            continue;
        needed -= it->second;
        if(needed <= 0)
            return offer;
    }
    return offers.front();
}

void WareValues::PriceCalculation::CalcNormalPrices()
{
    // 1. Der billigste Weg. Durchgänge, bis sich nichts mehr ändert. Zuerst nur Rezepte, die der Spieler nutzen kann;
    // Waren, die er noch nicht herstellen kann, danach über die anderen
    Prices prices;
    std::fill(prices.begin(), prices.end(), UNKNOWN);
    helpers::EnumArray<bool, GoodType> fixed{};
    ways_ = {};
    for(const bool withLocked : {false, true})
    {
        for(unsigned pass = 0; pass < MAX_PASSES; ++pass)
        {
            bool changed = false;
            for(unsigned i = 0; i < recipes_.size(); ++i)
            {
                if(!infos_[i].allowed && !withLocked)
                    continue;
                ForEachWare(prices, i, withLocked, false, [&](const GoodType good, const Worth cost, const Way& way) {
                    if(!fixed[good] && (prices[good] == UNKNOWN || cost < prices[good]))
                    {
                        prices[good] = cost;
                        if(!withLocked)
                            ways_[good] = way;
                        changed = true;
                    }
                });
            }
            if(!changed)
                break;
        }
        for(const auto good : helpers::enumRange<GoodType>())
            fixed[good] = prices[good] != UNKNOWN;
        if(!withLocked)
            values_.obtainable_ = fixed;
    }
    // 2. Mit den Waren, die wirklich verbraucht werden (W3), und dem teuersten Weg, der noch gebraucht wird. Beispiel:
    // Die SpinningMill bekommt 6 Reed und 1 SheepWool: Yarn kostet das Mittel davon, nicht nur die billigste Faser. Die
    // Werte steigen vom billigsten Weg aus, höchstens auf das MAX_MIXTURE_FACTOR-Fache
    const Prices cheapest = prices;
    helpers::EnumArray<std::vector<Offer>, GoodType> offers;
    for(unsigned pass = 0; pass < MAX_PASSES; ++pass)
    {
        for(std::vector<Offer>& entries : offers)
            entries.clear();
        for(unsigned i = 0; i < recipes_.size(); ++i)
        {
            if(!infos_[i].allowed)
                continue;
            ForEachWare(prices, i, false, true, [&](const GoodType good, const Worth cost, const Way& way) {
                offers[good].push_back({recipes_[i].building, cost, way});
            });
        }
        bool changed = false;
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(offers[good].empty() || !values_.obtainable_[good])
                continue;
            const Offer& offer = ChooseOffer(good, offers[good]);
            const Worth value = std::clamp(offer.cost, cheapest[good], cheapest[good] * MAX_MIXTURE_FACTOR);
            changed |= std::abs(value - prices[good]) > prices[good] / PRICE_ACCURACY;
            prices[good] = value;
            ways_[good] = offer.way;
        }
        if(!changed)
            break;
    }
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const Worth price = std::max<Worth>(0, prices[good]);
        values_.wares_[good].base = price;
        // Woraus er besteht. Ist er begrenzt (oben), jeder Teil im selben Verhältnis
        PriceParts parts;
        if(price > 0 && ways_[good])
        {
            if(const std::optional<PriceParts> own = CalcParts(prices, *ways_[good]))
            {
                const Worth sum = std::max<Worth>(1, GetSum(*own));
                parts = {own->wares * price / sum, own->work * price / sum, own->building * price / sum,
                         own->transport * price / sum};
            }
        }
        values_.parts_[good] = parts;
    }
}

void WareValues::PriceCalculation::LimitToBestBuyer(Prices& prices) const
{
    const DistributionData& data = player_.GetGameWorld().GetDistributionData();
    const ProductionCosts& costs = values_.costs_;
    for(unsigned pass = 0; pass < BUYER_PASSES; ++pass)
    {
        // Was der beste Käufer für 1 Stück geben kann, UNKNOWN: Kein Gebäude des Spielers nimmt die Ware
        Prices best;
        std::fill(best.begin(), best.end(), UNKNOWN);
        for(unsigned i = 0; i < recipes_.size(); ++i)
        {
            const civai::Recipe& recipe = recipes_[i];
            const RecipeInfo& info = infos_[i];
            if(info.numBuildings == 0 || recipe.inputs.empty())
                continue;
            // Ertrag eines Arbeitsschritts ohne den Lohn, in Hundertsteln des Werts. Wählt das Gebäude: die beste Ware
            Worth income = UNKNOWN;
            for(unsigned k = 0; k < recipe.outputs.size(); ++k)
            {
                if(!isProductUnlocked(player_, recipe.outputTechs[k]) || prices[recipe.outputs[k]] == UNKNOWN)
                    continue;
                Worth perPiece = prices[recipe.outputs[k]];
                for(const auto& [j, pieces] : info.others)
                {
                    if(isProductUnlocked(player_, recipe.byproductTechs[j]) && prices[recipe.byproducts[j]] > 0)
                        perPiece += pieces * prices[recipe.byproducts[j]] / 100;
                }
                perPiece -= info.workTime[k] * costs.GetMinuteWage(recipe.building) / WORTH_UNIT;
                income = std::max(income, std::max<Worth>(0, perPiece) * 10000 / info.steps[k]);
            }
            if(income == UNKNOWN)
                continue;
            income -= CalcWear(prices, i);
            std::vector<Worth> inputs;
            Worth sum = 0;
            for(unsigned inputIdx = 0; inputIdx < recipe.inputs.size(); ++inputIdx)
            {
                inputs.push_back(std::max<Worth>(0, CalcInputCost(prices, i, inputIdx, true)));
                sum += inputs.back();
            }
            for(unsigned inputIdx = 0; inputIdx < recipe.inputs.size(); ++inputIdx)
            {
                const Worth left = std::max<Worth>(0, income - (sum - inputs[inputIdx]));
                for(const GoodType good : recipe.inputs[inputIdx].wares)
                {
                    const auto amount = static_cast<Worth>(std::max(1u, recipe.inputs[inputIdx].AmountOf(good)));
                    best[good] = std::max(best[good], left / amount);
                }
            }
        }
        for(const auto good : helpers::enumRange<GoodType>())
        {
            // Wer sie sonst noch nimmt (Baustellen, Haushalte, Soldaten, Forschung, Werkzeugplätze), rechnet nicht so
            if(best[good] == UNKNOWN || prices[good] <= 0 || data.isUsedOutsideInputs[good]
               || content_.IsEquipment(good) || content_.IsKnowledgeMedium(good))
                continue;
            const Worth lowest = std::max<Worth>(1, values_.wares_[good].base * MIN_SCARCITY / SCARCITY_UNIT);
            prices[good] = std::min(prices[good], std::max(best[good], lowest));
        }
    }
}

void WareValues::PriceCalculation::CalcCostsNow(const Prices& prices, const Prices& normalCosts)
{
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const Worth base = values_.wares_[good].base;
        values_.costsNow_[good] = base;
        if(base <= 0 || normalCosts[good] <= 0)
            continue;
        if(const std::optional<PriceParts> parts = CalcParts(prices, *ways_[good]))
            values_.costsNow_[good] = std::max<Worth>(1, base * GetSum(*parts) / normalCosts[good]);
    }
}

void WareValues::PriceCalculation::FindWhatCanBeMadeNow()
{
    // Arbeitsschritte je Rezept in der Bilanzlänge (Hundertstel), wenn alle Gebäude, die es an ihrem Platz können, nur
    // daran arbeiten. Angehaltene zählen mit: Wird ihre Ware gebraucht, fangen sie wieder an. Beispiel: Niemand will
    // Obsidian, also steht der OreCollector. Zählte er nicht, gälten Obsidianwerkzeuge als nicht herstellbar, niemand
    // bestellte eins, und er stünde für immer
    const Worth windowGFs = static_cast<Worth>(BALANCE_MINUTES) * EconomyStatistics::GetGFsPerMinute();
    std::vector<Worth> steps(recipes_.size(), 0);
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const std::vector<unsigned>& recipesOfType = forecast_.GetGraph().GetRecipesOf(bld);
        if(!BuildingProperties::IsUsual(bld) || recipesOfType.empty())
            continue;
        const LuaWork* work = content_.GetLuaWork(bld);
        const bool hasSeveralSources = work && work->HasSeveralSources();
        for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
        {
            if(building->IsProductionDisabled())
                continue;
            const RecipeMask sources = hasSeveralSources ? building->GetSourcesMask() : RecipeMask();
            const Worth num = windowGFs * 100 / std::max(1u, building->GetStepGFs());
            for(const unsigned i : recipesOfType)
            {
                if(infos_[i].allowed && (!hasSeveralSources || sources.test(recipes_[i].group)))
                    steps[i] += walksToSource(recipes_[i]) ? num / WALK_FACTOR : num;
            }
        }
    }
    helpers::EnumArray<Worth, GoodType> stock{};
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const ForecastStatus& status = forecast_.GetWare(good);
        stock[good] = std::max<Worth>(0, static_cast<Worth>(status.stock) * AMOUNT_UNIT + status.onTheWay);
    }
    // Von Runde zu Runde kommt eine Stufe der Warenkette dazu: Ore, Ingot, Axe
    constexpr unsigned MAX_STAGES = 8;
    helpers::EnumArray<Worth, GoodType> made{};
    for(unsigned stage = 0; stage < MAX_STAGES; ++stage)
    {
        helpers::EnumArray<Worth, GoodType> next{};
        for(unsigned i = 0; i < recipes_.size(); ++i)
        {
            if(steps[i] <= 0)
                continue;
            const civai::Recipe& recipe = recipes_[i];
            Worth possible = steps[i];
            for(const civai::RecipeInput& input : recipe.inputs)
            {
                Worth forInput = 0;
                for(const GoodType good : input.wares)
                    forInput += (stock[good] + made[good]) * 100 / std::max(1u, input.AmountOf(good));
                possible = std::min(possible, forInput);
            }
            for(unsigned k = 0; k < recipe.outputs.size(); ++k)
            {
                if(isProductUnlocked(player_, recipe.outputTechs[k]))
                    next[recipe.outputs[k]] += possible * 100 / infos_[i].steps[k];
            }
            for(const auto& [j, pieces] : infos_[i].others)
            {
                if(isProductUnlocked(player_, recipe.byproductTechs[j]))
                    next[recipe.byproducts[j]] += possible * 100 / infos_[i].steps.front() * pieces / 100;
            }
        }
        if(next == made)
            break;
        made = next;
    }
    /// Mehr braucht niemand zu wissen, und es passt in den Spielstand
    constexpr Worth MOST = 10000 * AMOUNT_UNIT;
    for(const auto good : helpers::enumRange<GoodType>())
    {
        values_.canBeMadeNow_[good] = made[good] > 0;
        values_.availableSoon_[good] = std::min(MOST, stock[good] + made[good]);
    }
}

void WareValues::PriceCalculation::FindWaresForNeeds()
{
    isForNeed_ = {};
    for(const EconomyForecast::HouseholdSupply& household : forecast_.GetHouseholdSupplies())
    {
        const std::vector<Need::Satisfier>& satisfiers = content_.GetNeeds()[household.need].satisfiers;
        // Kosten je Einheit des Bedürfnisses, die billigste Ware zuerst
        std::vector<std::pair<Worth, unsigned>> sorted;
        for(unsigned i = 0; i < satisfiers.size(); ++i)
        {
            if(satisfiers[i].gives > 0)
                sorted.emplace_back(
                  values_.costsNow_[satisfiers[i].ware] * 100 / static_cast<Worth>(satisfiers[i].gives), i);
        }
        std::sort(sorted.begin(), sorted.end());
        Amount missing = household.demand;
        for(const auto& [cost, i] : sorted)
        {
            if(missing <= 0)
                break;
            const Need::Satisfier& entry = satisfiers[i];
            isForNeed_[entry.ware] = true;
            const ForecastStatus& status = forecast_.GetWare(entry.ware);
            const Amount supply = static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay + status.production;
            missing -= std::min(supply * static_cast<Amount>(entry.gives) / 100, household.most[i]);
        }
    }
}

Worth WareValues::PriceCalculation::CalcUsePrice(const GoodType good) const
{
    const Worth own = values_.prices_[good];
    if(own <= 0 || values_.buyers_[good].empty())
        return own;
    Worth best = 1;
    for(const Buyer& buyer : values_.buyers_[good])
    {
        Worth price = own;
        // Ein Bedürfnis der Haushalte: 1 Bread ist so viel wert wie 2 Fish. Auf Nahrung, Wasser und Wärme kann niemand
        // warten: Reicht das Billige nicht für alle, bezahlen sie auch das Teurere, das für den Rest nötig ist.
        // Beispiel: 40 Nahrung nötig, 25 Fish da, Bread kostet 8-mal so viel: Die 15 fehlenden bezahlen sie als Bread.
        // Ohne das verhungerte in einer Testpartie ein Reich, weil es wilde Früchte gab, die billig gewesen wären
        const auto need = helpers::find_if(content_.GetNeeds(), [&](const Need& entry) {
            return std::all_of(buyer.wares.begin(), buyer.wares.end(),
                               [&entry](const GoodType ware) { return entry.GetGives(ware) > 0; });
        });
        const bool isNeed = need != content_.GetNeeds().end();
        if(buyer.wares.size() > 1u && !(isNeed && isForNeed_[good]))
        {
            const auto getGives = [&](const GoodType ware) {
                return isNeed ? static_cast<Worth>(need->GetGives(ware)) : Worth(100);
            };
            price = values_.GetCheapestOf(
                      buyer.wares, [&](const GoodType ware) { return values_.prices_[ware] * 100 / getGives(ware); })
                    * getGives(good) / 100;
        }
        best = std::max(best, price * static_cast<Worth>(buyer.share) / SCARCITY_UNIT);
    }
    return std::min(own, best);
}

std::optional<bool> WareValues::PriceCalculation::IsLoss(const Prices& prices, const unsigned i,
                                                         const unsigned output) const
{
    const civai::Recipe& recipe = recipes_[i];
    const RecipeInfo& info = infos_[i];
    const GoodType first = recipe.outputs[output];
    if(!isProductUnlocked(player_, recipe.outputTechs[output]) || prices[first] == UNKNOWN)
        return std::nullopt;
    // In der Anlaufzeit kostet jedes Gebäude mehr, als es einbringt
    if(!info.hasStartedUp)
        return false;
    // Kein Gewinn, keine Herstellung (T119, Regel 7, Nutzer 2026-12-31). Ein Werkzeug oder Transportmittel, das jemand
    // braucht, bringt ihm mehr, als es kostet (ToolChooser). Wissensmedien haben keinen Preis: Fehlt keiner Technologie
    // mehr etwas, sind sie Überschuss
    const auto isPaidFor = [&](const GoodType good) {
        return content_.IsKnowledgeMedium(good) || values_.neededEquipment_[good];
    };
    const std::optional<PriceParts> step = CalcStep(prices, i, output, true);
    if(!step || isPaidFor(first))
        return false;
    // Ohne Bevölkerung kosten Arbeiter und Träger nichts, dann zählen nur die Waren
    const bool hasWages = usesPopulation(player_.GetGameWorld());
    const auto getIncome = [&](const GoodType good) {
        return values_.usePrices_[good] - (hasWages ? values_.costs_.GetTransportCost(good, recipe.building) : 0);
    };
    Worth income = getIncome(first);
    for(const auto& [j, pieces] : info.others)
    {
        const GoodType good = recipe.byproducts[j];
        if(!isProductUnlocked(player_, recipe.byproductTechs[j]) || prices[good] == UNKNOWN)
            continue;
        if(isPaidFor(good))
            return false;
        income += pieces * getIncome(good) / 100;
    }
    return income < step->wares + (hasWages ? step->work : 0);
}

std::optional<Worth> WareValues::PriceCalculation::CalcJobIncome(const Prices& prices, const unsigned i) const
{
    const civai::Recipe& recipe = recipes_[i];
    const RecipeInfo& info = infos_[i];
    std::optional<Worth> best;
    for(unsigned k = 0; k < recipe.outputs.size(); ++k)
    {
        const GoodType first = recipe.outputs[k];
        if(!isProductUnlocked(player_, recipe.outputTechs[k]) || prices[first] == UNKNOWN)
            continue;
        const std::optional<PriceParts> step = CalcStep(prices, i, k, true);
        if(!step)
            continue;
        Worth income = prices[first] - step->wares;
        for(const auto& [j, pieces] : info.others)
        {
            const GoodType good = recipe.byproducts[j];
            if(isProductUnlocked(player_, recipe.byproductTechs[j]) && prices[good] != UNKNOWN)
                income += pieces * prices[good] / 100;
        }
        // Arbeitszeit für 1 Stück und Leute dabei, beides in Tausendsteln
        const Worth labour = info.workTime[k] * static_cast<Worth>(values_.costs_.GetLabour(recipe.building));
        const Worth perMinute = income * 1000 * WORTH_UNIT / std::max<Worth>(1, labour);
        if(!best || perMinute > *best)
            best = perMinute;
    }
    return best;
}

void WareValues::PriceCalculation::CalcJobIncomes(const Prices& prices)
{
    helpers::EnumArray<std::optional<Worth>, BuildingType> usable, others;
    helpers::EnumArray<bool, BuildingType> makesWares{};
    for(unsigned i = 0; i < recipes_.size(); ++i)
    {
        const BuildingType bld = recipes_[i].building;
        makesWares[bld] = true;
        // Was er nicht nutzen kann, zählt nur, wenn das Gebäude gar nichts anderes hat
        auto& best = infos_[i].allowed ? usable[bld] : others[bld];
        const std::optional<Worth> income = CalcJobIncome(prices, i);
        if(income && (!best || *income > *best))
            best = income;
    }
    // Höchstens so viel, wie im Spielstand Platz hat
    constexpr Worth MAX_INCOME = 1000 * WORTH_UNIT;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        const Worth income = usable[bld] ? *usable[bld] : others[bld].value_or(0);
        values_.jobIncomes_[bld] = makesWares[bld] ? std::clamp<Worth>(income, 0, MAX_INCOME) : WORTH_UNIT;
    }
}

void WareValues::PriceCalculation::CalcPricesNow()
{
    // Beginn: jede Ware für sich
    Prices prices;
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const Worth base = values_.wares_[good].base;
        prices[good] = base > 0 ? std::max<Worth>(1, base * values_.urgencies_[good].Get() / SCARCITY_UNIT) : UNKNOWN;
    }
    // Kosten mit den Preisen jetzt im Vergleich zu denen mit normalen Preisen
    Prices normal;
    for(const auto good : helpers::enumRange<GoodType>())
        normal[good] = values_.wares_[good].base > 0 ? values_.wares_[good].base : UNKNOWN;
    Prices normalCosts;
    std::fill(normalCosts.begin(), normalCosts.end(), UNKNOWN);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        if(normal[good] != UNKNOWN && ways_[good])
        {
            if(const std::optional<PriceParts> parts = CalcParts(normal, *ways_[good]))
                normalCosts[good] = GetSum(*parts);
        }
    }
    for(unsigned pass = 0; pass < MAX_PRICE_PASSES; ++pass)
    {
        bool changed = false;
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(normalCosts[good] <= 0)
                continue;
            const std::optional<PriceParts> parts = CalcParts(prices, *ways_[good]);
            if(!parts)
                continue;
            const Worth base = normal[good];
            const Worth costNow = base * GetSum(*parts) / normalCosts[good];
            const unsigned scarcity = values_.wares_[good].scarcity.Get();
            Worth price = scarcity < SCARCITY_UNIT ?
                            costNow * scarcity / SCARCITY_UNIT :
                            std::max(costNow, base * values_.urgencies_[good].Get() / SCARCITY_UNIT);
            price = std::clamp(price, std::max<Worth>(1, base * MIN_SCARCITY / SCARCITY_UNIT),
                               std::max<Worth>(1, base * MAX_SCARCITY / SCARCITY_UNIT));
            changed |= std::abs(price - prices[good]) > prices[good] / PRICE_ACCURACY;
            prices[good] = price;
        }
        if(!changed)
            break;
    }
    LimitToBestBuyer(prices);
    CalcCostsNow(prices, normalCosts);
    FindWhatCanBeMadeNow();
    FindWaresForNeeds();
    for(const auto good : helpers::enumRange<GoodType>())
        values_.prices_[good] = std::max<Worth>(0, prices[good]);
    for(const auto good : helpers::enumRange<GoodType>())
        values_.usePrices_[good] = CalcUsePrice(good);
    if(!values_.computed_)
    {
        values_.lossRounds_.clear();
        values_.outputLossRounds_.clear();
    }
    values_.lossRounds_.resize(recipes_.size());
    values_.outputLossRounds_.resize(recipes_.size());
    const auto addRound = [](uint8_t& rounds, const bool isLoss) {
        rounds = isLoss ? static_cast<uint8_t>(std::min<unsigned>(rounds + 1u, LOSS_ROUNDS)) : uint8_t(0);
    };
    for(unsigned i = 0; i < recipes_.size(); ++i)
    {
        std::vector<uint8_t>& rounds = values_.outputLossRounds_[i];
        rounds.resize(recipes_[i].outputs.size());
        // Das ganze Gebäude: wenn alles Verlust macht, zwischen dem es wählen kann
        bool hasProduct = false, isAllLoss = true;
        for(unsigned k = 0; k < rounds.size(); ++k)
        {
            const std::optional<bool> isLoss = IsLoss(prices, i, k);
            addRound(rounds[k], isLoss.value_or(false));
            hasProduct |= isLoss.has_value();
            isAllLoss &= isLoss.value_or(true);
        }
        addRound(values_.lossRounds_[i], hasProduct && isAllLoss);
    }
    // Für die Stellen: Was Gebäude ohne Leute herstellen würden, zählt nicht als Angebot
    Prices jobPrices = prices;
    for(const auto good : helpers::enumRange<GoodType>())
    {
        if(prices[good] == UNKNOWN)
            continue;
        const Worth highest = std::max(prices[good], values_.wares_[good].base * MAX_SCARCITY / SCARCITY_UNIT);
        jobPrices[good] = std::min(highest, prices[good] * values_.openPriceRise_[good] / SCARCITY_UNIT);
    }
    CalcJobIncomes(jobPrices);
}

void WareValues::Update(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot,
                        const unsigned gf)
{
    neededEquipment_ = findNeededEquipment(forecast);
    const auto work = std::make_unique<WorkOfTypes>(measureWork(player));
    PriceCalculation prices(*this, player, forecast, *work, gf);
    const unsigned firstRound = computed_ ? FIRST_ROUNDS : 0u;
    // Beim ersten Mal zweimal: Erst danach haben Bauplatz und Bett einen Wert, und beide gehören zu den Kosten
    for(unsigned pass = computed_ ? 1u : 0u; pass < 2u; ++pass)
    {
        for(unsigned round = firstRound; round <= FIRST_ROUNDS; ++round)
        {
            costs_.Update(player, forecast, snapshot, *this, *work, distances_, gf, round, FIRST_ROUNDS);
            prices.CalcNormalPrices();
        }
        for(const auto good : helpers::enumRange<GoodType>())
        {
            if(snapshot.inWarehouses[good] > 0)
                obtainable_[good] = true;
        }
        UpdateScarcities(player, forecast, snapshot);
        prices.CalcPricesNow();
        UpdatePlacesAndPeople(player, snapshot, gf);
    }
    computed_ = true;
}

helpers::EnumArray<KnowledgeDemand, KnowledgeType>
calcKnowledgeDemand(const GamePlayer& player, const EconomyForecast& forecast, const EconomySnapshot& snapshot)
{
    const GameWorld& world = player.GetGameWorld();
    const TechTree& techTree = world.GetTechTree();
    helpers::EnumArray<KnowledgeDemand, KnowledgeType> result{};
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
        result[type] = {static_cast<int64_t>(missing[type]) * AMOUNT_UNIT, coming};
    }
    return result;
}

helpers::EnumArray<bool, GoodType> findNeededEquipment(const EconomyForecast& forecast)
{
    const Content& content = getActiveContent();
    // Reicht, was von diesen Waren im Lager und auf dem Weg dorthin ist?
    const auto isLacking = [&forecast](const Amount demand, const std::vector<GoodType>& wares) {
        Amount available = 0;
        for(const GoodType good : wares)
        {
            const ForecastStatus& status = forecast.GetWare(good);
            available += static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay;
        }
        return demand > available;
    };
    helpers::EnumArray<bool, GoodType> result{};
    for(const GoodType good : content.GetGoods())
    {
        if(good != GoodType::Nothing && content.IsEquipment(good))
            result[good] = isLacking(forecast.GetDemandAlone(good), {good});
    }
    // Manche sind auch Eingang eines Gebäudes, das dafür andere Waren nehmen kann. Womit Soldaten rekrutiert werden
    // (Speere), zählt nicht hier: Dafür gilt der Vorrat aller Waffen zusammen (WareDistribution::UpdateValues)
    for(const std::vector<GoodType>& wares : forecast.GetEntrySets())
    {
        if(wares.size() < 2u
           || std::none_of(wares.begin(), wares.end(), [&](const GoodType good) { return content.IsEquipment(good); })
           || helpers::contains(content.GetRecruitmentWares(), wares))
            continue;
        const ForecastStatus status = forecast.GetGroup(wares);
        if(!isLacking(status.openDemand + status.planned + status.consumption, wares))
            continue;
        for(const GoodType good : wares)
            result[good] = result[good] || content.IsEquipment(good);
    }
    return result;
}

std::vector<DemandGroup> calcDemandGroups(const GamePlayer& player, const EconomyForecast& forecast,
                                          const EconomySnapshot& snapshot)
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
        return DemandGroup{wares, status.openDemand + status.planned + consumption, getSupply(status),
                           status.openProduction, status.fieldChange};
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
        if(content.IsEquipment(good))
        {
            // Werkzeuge: Der Ersatz der nächsten 10 Minuten ist schon geplant, und zwar mit dem Werkzeug, das
            // sich dann am meisten lohnt. Was in den letzten verbraucht wurde, sagt darüber nichts
            result.push_back(
              {{good}, forecast.GetDemandAlone(good), getSupply(status), status.openProduction, status.fieldChange});
            continue;
        }
        if(takers.empty())
        {
            result.push_back(makeGroup({good}));
            continue;
        }
        const Amount demand = forecast.GetDemandAlone(good);
        if(demand > 0)
            result.push_back({{good}, demand, getSupply(status), status.openProduction, status.fieldChange});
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
    // withoutOpen: ohne das Angebot der Gebäude, die noch auf ihre Leute warten (für GetJobIncome). withFields: mit
    // dem, was auf den Feldern steht (für GetSowingShare)
    helpers::EnumArray<unsigned, GoodType> scarcities{}, withoutOpen{}, withFields{};
    for(const auto good : getActiveContent().GetGoods())
    {
        buyers_[good].clear();
        if(good != GoodType::Nothing)
            scarcities[good] = withoutOpen[good] = withFields[good] = MIN_SCARCITY;
    }
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    std::vector<std::optional<unsigned>> groupScarcities(data.groups.size()), groupsWithoutOpen(data.groups.size()),
      groupsWithFields(data.groups.size());
    const std::vector<DemandGroup> demandGroups = calcDemandGroups(player, forecast, snapshot);
    // Eine Ware ist so knapp wie die knappste Gruppe, die sie decken kann
    for(const DemandGroup& group : demandGroups)
    {
        const unsigned scarcity = group.GetScarcity();
        const unsigned scarcityWithoutOpen = group.GetScarcityWithoutOpen();
        const unsigned scarcityWithFields = group.GetScarcityWithFields();
        if(const std::optional<unsigned> idx = data.FindGroup(group.wares))
        {
            groupScarcities[*idx] = std::max(groupScarcities[*idx].value_or(MIN_SCARCITY), scarcity);
            groupsWithoutOpen[*idx] = std::max(groupsWithoutOpen[*idx].value_or(MIN_SCARCITY), scarcityWithoutOpen);
            groupsWithFields[*idx] = std::max(groupsWithFields[*idx].value_or(MIN_SCARCITY), scarcityWithFields);
        }
        for(const GoodType good : group.wares)
        {
            scarcities[good] = std::max(scarcities[good], scarcity);
            withoutOpen[good] = std::max(withoutOpen[good], scarcityWithoutOpen);
            withFields[good] = std::max(withFields[good], scarcityWithFields);
        }
    }
    // Was die Abnehmer bezahlen (GetUseWorth): Der, dem sie am meisten fehlt, bezahlt ihren ganzen Preis, die anderen
    // entsprechend weniger
    for(const DemandGroup& group : demandGroups)
    {
        if(group.demand <= 0)
            continue;
        for(const GoodType good : group.wares)
            buyers_[good].push_back(
              {group.wares, group.GetScarcity() * SCARCITY_UNIT / std::max(1u, scarcities[good])});
    }
    // Die Haushalte haben zu wenig verschiedene Waren: Ihr Bedürfnis ist knapp, auch wenn von einer davon viel da ist
    for(const EconomyForecast::HouseholdSupply& entry : forecast.GetHouseholdSupplies())
    {
        const std::optional<unsigned> idx = data.FindGroup(getActiveContent().GetNeeds()[entry.need].wares);
        if(idx && entry.usable < entry.demand)
        {
            for(auto* groups : {&groupScarcities, &groupsWithoutOpen, &groupsWithFields})
            {
                (*groups)[*idx] =
                  std::max((*groups)[*idx].value_or(MIN_SCARCITY), calcScarcity(entry.demand, entry.usable));
            }
        }
    }
    // Fehlt, was die Siedler zum Leben brauchen, steigt sein Preis steiler (Need::priceRise)
    const auto calcUrgencies = [&data](const auto& wareScarcities, const auto& scarcitiesOfGroups) {
        helpers::EnumArray<unsigned, GoodType> result = wareScarcities;
        for(const Need& need : getActiveContent().GetNeeds())
        {
            const std::optional<unsigned> idx = data.FindGroup(need.wares);
            const unsigned scarcity = need.wares.size() == 1u         ? wareScarcities[need.wares.front()] :
                                      idx && scarcitiesOfGroups[*idx] ? *scarcitiesOfGroups[*idx] :
                                                                        MIN_SCARCITY;
            for(const GoodType good : need.wares)
                result[good] = std::max(result[good], calcPriceRise(scarcity, need.priceRise));
        }
        return result;
    };
    helpers::EnumArray<unsigned, GoodType> urgencies = calcUrgencies(scarcities, groupScarcities);
    const helpers::EnumArray<unsigned, GoodType> urgenciesWithoutOpen = calcUrgencies(withoutOpen, groupsWithoutOpen);
    const helpers::EnumArray<unsigned, GoodType> urgenciesWithFields = calcUrgencies(withFields, groupsWithFields);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        // Der Preis steigt höchstens so weit wie die Knappheit
        const uint64_t before = std::max(1u, urgencies[good]);
        openPriceRise_[good] = static_cast<unsigned>(
          std::clamp<uint64_t>(uint64_t(urgenciesWithoutOpen[good]) * SCARCITY_UNIT / before, SCARCITY_UNIT,
                               uint64_t(SCARCITY_UNIT) * MAX_SCARCITY / MIN_SCARCITY));
        sowingShares_[good] =
          static_cast<uint32_t>(std::clamp<uint64_t>(uint64_t(urgenciesWithFields[good]) * SCARCITY_UNIT / before,
                                                     uint64_t(SCARCITY_UNIT) * MIN_SCARCITY / MAX_SCARCITY,
                                                     uint64_t(SCARCITY_UNIT) * MAX_SCARCITY / MIN_SCARCITY));
    }
    // Wissensmedien verbraucht niemand: Sie sind so knapp wie die Wissenspunkte ihrer Art (F-157)
    const std::vector<GoodType>& media = getActiveContent().GetKnowledgeMedia();
    if(!media.empty())
    {
        const auto knowledge = calcKnowledgeDemand(player, forecast, snapshot);
        for(const GoodType medium : media)
        {
            const KnowledgePoints points = getActiveContent().GetKnowledgeOf(medium);
            for(const auto type : helpers::enumRange<KnowledgeType>())
            {
                if(points[type] > 0)
                {
                    scarcities[medium] =
                      std::max(scarcities[medium], calcScarcity(knowledge[type].demand, knowledge[type].supply));
                }
            }
            urgencies[medium] = std::max(urgencies[medium], scarcities[medium]);
        }
    }
    for(const auto good : getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        wares_[good].scarcity.Add(scarcities[good]);
        urgencies_[good].Add(urgencies[good]);
        // Beim ersten Mal tragen alle Waren eines Arbeitsschritts gleich viel
        if(!computed_)
            costShares_[good] = SCARCITY_UNIT;
        const int difference = static_cast<int>(scarcities[good]) - static_cast<int>(costShares_[good]);
        const int step = std::abs(difference) >= COST_SHARE_STEPS ? difference / COST_SHARE_STEPS :
                                                                    (difference > 0) - (difference < 0);
        costShares_[good] = static_cast<uint16_t>(static_cast<int>(costShares_[good]) + step);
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
    // Bevölkerung: was seine Eltern verbrauchen, bis ein neuer Siedler da ist. Beispiel: Aus 4 Bewohnern werden in 10
    // Minuten 5 (Faktor 1,25). Jeder verbraucht in dieser Zeit Nahrung, Wasser und Brennholz für 1,2, zusammen 4,8
    if(content.GetPopulation() && hasPopulation)
    {
        Worth factor = Curve::ONE;
        for(const Need& need : content.GetNeeds())
        {
            if(need.MakesGrowth())
                factor = factor * need.GetPopulationFactor(100) / Curve::ONE;
        }
        if(factor > Curve::ONE)
        {
            worker_.base = std::max<Worth>(1, costs_.GetNormalGoodsPerSettler() * static_cast<Worth>(BALANCE_MINUTES)
                                                * Curve::ONE / (factor - Curve::ONE));
        }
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
    const unsigned ordered = player.GetWareDistribution().GetSoldierOrders();
    soldier_.scarcity.Add(
      calcScarcity(static_cast<int64_t>(snapshot.openSoldiers) + ordered + SOLDIER_RESERVE, soldiers));

    // Bauplätze: Kosten der Ausdehnung ÷ Bauplätze, die das Neuland eines Militärgebäudes bringt
    const std::optional<BuildingType> military = getCheapestMilitaryBuilding(player, *this);
    Worth expansion = 0;
    if(military)
    {
        const MilitaryValues values = content.GetMilitaryValues(*military);
        expansion = GetConstructionWorth(*military, false) + static_cast<Worth>(values.soldiers) * soldier_.GetWorth();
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
    const EconomyStatistics& stats = player.GetEconomyStatistics();
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        // Auch Wohnhäuser, Lagerhäuser und Militärgebäude belegen Bauplätze (Fehler bis 2026-12-30: Sie fehlten)
        for(unsigned i = stats.GetBuilt(bld, BALANCE_MINUTES, gf); i > 0; --i)
            addNeeded(bld);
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
        placesNeeded_[size] = static_cast<uint32_t>(needed[size]);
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
        const Worth perBed = std::max<Worth>(1, GetBuildingWorth(bld, true) / static_cast<Worth>(dwelling->beds));
        if(bed_.base == 0 || perBed < bed_.base)
            bed_.base = perBed;
    }
    worker_.base += bed_.base;
}

void WareValues::Serialize(SerializedGameData& sgd) const
{
    const auto pushWorth = [&sgd](const Worth worth) {
        sgd.PushUnsignedInt(static_cast<uint32_t>(std::clamp<Worth>(worth, 0, UINT32_MAX)));
    };
    const auto pushEntry = [&](const ValueEntry& entry) {
        pushWorth(entry.base);
        entry.scarcity.Serialize(sgd);
    };
    costs_.Serialize(sgd);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        pushEntry(wares_[good]);
        pushWorth(prices_[good]);
        pushWorth(usePrices_[good]);
        pushWorth(costsNow_[good]);
        sgd.PushBool(canBeMadeNow_[good]);
        pushWorth(availableSoon_[good]);
        pushWorth(parts_[good].wares);
        pushWorth(parts_[good].work);
        pushWorth(parts_[good].building);
        pushWorth(parts_[good].transport);
        urgencies_[good].Serialize(sgd);
        sgd.PushUnsignedShort(costShares_[good]);
        sgd.PushBool(obtainable_[good]);
        sgd.PushBool(canBeOrdered_[good]);
        sgd.PushUnsignedInt(sowingShares_[good]);
    }
    helpers::pushContainer(sgd, lossRounds_);
    for(const std::vector<uint8_t>& rounds : outputLossRounds_)
        helpers::pushContainer(sgd, rounds);
    for(const auto bld : helpers::enumRange<BuildingType>())
        pushWorth(jobIncomes_[bld]);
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
    for(const uint32_t num : placesNeeded_)
        sgd.PushUnsignedInt(num);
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
    costs_.Deserialize(sgd);
    for(const auto good : helpers::enumRange<GoodType>())
    {
        popEntry(wares_[good]);
        prices_[good] = sgd.PopUnsignedInt();
        usePrices_[good] = sgd.PopUnsignedInt();
        costsNow_[good] = sgd.PopUnsignedInt();
        canBeMadeNow_[good] = sgd.PopBool();
        availableSoon_[good] = sgd.PopUnsignedInt();
        parts_[good].wares = sgd.PopUnsignedInt();
        parts_[good].work = sgd.PopUnsignedInt();
        parts_[good].building = sgd.PopUnsignedInt();
        parts_[good].transport = sgd.PopUnsignedInt();
        urgencies_[good].Deserialize(sgd);
        costShares_[good] = sgd.PopUnsignedShort();
        obtainable_[good] = sgd.PopBool();
        canBeOrdered_[good] = sgd.PopBool();
        sowingShares_[good] = sgd.PopUnsignedInt();
    }
    helpers::popContainer(sgd, lossRounds_);
    outputLossRounds_.resize(lossRounds_.size());
    for(std::vector<uint8_t>& rounds : outputLossRounds_)
        helpers::popContainer(sgd, rounds);
    for(const auto bld : helpers::enumRange<BuildingType>())
        jobIncomes_[bld] = sgd.PopUnsignedInt();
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
    for(uint32_t& num : placesNeeded_)
        num = sgd.PopUnsignedInt();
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
            for(const noBase& figure : world.GetFigures(pt))
            {
                if(figure.GetType() == NodalObjectType::Animal)
                    add(list, civai::SourceKind::Animals, static_cast<const noAnimal&>(figure).GetKind());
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

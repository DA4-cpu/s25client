// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/InputDistribution.h"
#include "BuildingRegister.h"
#include "EconomySnapshot.h"
#include "GamePlayer.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobShipYard.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/WareDistribution.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/serializeEnums.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include <algorithm>
#include <limits>
#include <map>
#include <queue>
#include <unordered_map>

namespace civ {

namespace {
    /// Spielstand: erst die Zahl der Bits bis zum letzten gesetzten, dann je 32 davon eine Zahl
    void pushMask(SerializedGameData& sgd, const RecipeMask& mask)
    {
        unsigned numBits = MAX_RECIPES;
        while(numBits > 0 && !mask[numBits - 1u])
            --numBits;
        sgd.PushUnsignedChar(static_cast<uint8_t>(numBits));
        for(unsigned first = 0; first < numBits; first += 32u)
        {
            uint32_t part = 0;
            for(unsigned bit = 0; bit < 32u && first + bit < numBits; ++bit)
            {
                if(mask[first + bit])
                    part |= uint32_t(1) << bit;
            }
            sgd.PushUnsignedInt(part);
        }
    }

    RecipeMask popMask(SerializedGameData& sgd)
    {
        RecipeMask result;
        const unsigned numBits = std::min<unsigned>(sgd.PopUnsignedChar(), MAX_RECIPES);
        for(unsigned first = 0; first < numBits; first += 32u)
        {
            const uint32_t part = sgd.PopUnsignedInt();
            for(unsigned bit = 0; bit < 32u && first + bit < numBits; ++bit)
            {
                if(part & (uint32_t(1) << bit))
                    result.set(first + bit);
            }
        }
        return result;
    }

    /// Neue Menge = (SMOOTHING - 1 Teile alte + 1 Teil frisch gerechnete) / SMOOTHING: Ohne Glättung springen die
    /// Mengen von Rechnung zu Rechnung
    constexpr Amount SMOOTHING = 6;
    /// Kleinere Anteile zählen nicht (weniger als 1 Stück in 200 Minuten)
    constexpr Amount MIN_AMOUNT = 5;
    /// Das Guthaben wächst höchstens auf die Menge einer Minute (so viele Verteilungen), mindestens auf 1 Stück. Fast
    /// leere Gebäude bekommen genauso viel im Voraus. Im Zivilisationsmodus reicht es immer für eine volle Ladung
    /// (getLoad): Ein Träger wartet, bis er so viel auf einmal holen kann (nobUsual::IsWorthATrip)
    constexpr int64_t CREDIT_INTERVALS = 6;
    /// Dringend: Baustellen und anderer Bedarf, der sofort da sein soll. Auch das letzte fehlende Stück ist noch so
    /// viele Mal so viel wert wie der Grundwert
    constexpr Amount URGENCY = 3;
    /// Ein Arbeitsschritt eines Gebäudes, das keine Ware herstellt (Eselzucht, Katapult, Schiffe), ist so viele Mal so
    /// viel wert wie seine Eingänge
    constexpr Worth NO_WARE_FACTOR = 2;
    /// Ein Gebäude mit weniger Arbeitsschritten Vorrat (Hundertstel) ist fast leer
    constexpr unsigned LOW_STEPS = 200;

    /// So viele Stück dieser Ware trägt eine Person auf einem Gang für diesen Eingang, mit dem Transportmittel, das dem
    /// Gebäude am liebsten ist. Höchstens so viele, wie der Eingang fasst
    int64_t getLoad(const GameWorldBase& world, const InputShare& share)
    {
        const Content& content = getActiveContent();
        // Ein Abholer trägt so viel wie jeder andere
        if(share.target.IsHousehold())
            return std::max<int64_t>(1, content.GetTransport().capacity / content.GetVolume(share.good));
        const std::vector<InputSlot>& slots = BLD_WORK_DESC[share.target.building].inputs;
        if(share.target.IsConstruction() || !usesPorters(world) || share.target.slot >= slots.size()
           || content.IsWalking(share.good))
            return 1;
        unsigned capacity = content.GetTransport().capacity;
        const std::vector<GoodType>& gears = getUsefulGear(world, share.target.building);
        if(!gears.empty())
            capacity += content.GetTransportGear(gears.front())->GetCapacity();
        return std::clamp<int64_t>(capacity / content.GetVolume(share.good), 1,
                                   std::max<int64_t>(1, slots[share.target.slot].storage));
    }

    int64_t getCreditLimit(const GameWorldBase& world, const InputShare& share)
    {
        return std::max<int64_t>(InputDistribution::CREDIT_UNIT * getLoad(world, share),
                                 share.amount * CREDIT_INTERVALS);
    }

    /// Solange das Guthaben darüber liegt, bekommt ein Gebäude noch ein Stück. isLow: Das Gebäude ist fast leer
    int64_t getLowestCredit(const GameWorldBase& world, const InputShare& share, const bool isLow)
    {
        return isLow && share.amount >= AMOUNT_UNIT ? -getCreditLimit(world, share) : 0;
    }

    /// Kann das Gebäude in den nächsten Minuten arbeiten? Straße, Arbeiter (da oder unterwegs), nicht angehalten, und
    /// ein Werkzeug, wenn es ohne nicht arbeitet
    bool canWork(const GamePlayer& player, const nobUsual& building)
    {
        return building.IsConnected() && !building.IsProductionStopped() && building.GetWorkSpeed() > 0
               && (building.HasWorker() || !player.IsJobWanted(building));
    }

    bool makesNoWare(const nobUsual& building, const BuildingProducts& products)
    {
        return products.products.empty()
               || (building.GetBuildingType() == BuildingType::Shipyard
                   && static_cast<const nobShipYard&>(building).GetMode() == nobShipYard::Mode::Ships);
    }

    std::vector<GoodType> sortedWares(std::vector<GoodType> wares)
    {
        helpers::erase(wares, GoodType::Nothing);
        std::sort(wares.begin(), wares.end());
        wares.erase(std::unique(wares.begin(), wares.end()), wares.end());
        return wares;
    }
} // namespace

bool isManagedInput(const GameWorldBase& world, const BuildingType building, const unsigned input)
{
    const std::vector<bool>& managed = world.GetDistributionData().managedInputs[building];
    return input < managed.size() && managed[input];
}

bool ordersItself(const GameWorldBase& world, const nobUsual& building, const unsigned input)
{
    return !isDistributionActive(world)
           || !world.GetPlayer(building.GetPlayer()).GetWareDistribution().GetInputs().IsActive()
           || !isManagedInput(world, building.GetBuildingType(), input);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Der Plan

/// Baut aus der Lage des Spielers die Aufgabe für InputPlan und liest das Ergebnis
class InputDistribution::Builder
{
public:
    Builder(const GameWorldBase& world, const GamePlayer& player, const EconomyForecast& forecast,
            const EconomySnapshot& snapshot, const InputDistribution& distribution)
        : world_(world), player_(player), forecast_(forecast), snapshot_(snapshot), distribution_(distribution),
          wares_(player.GetWareDistribution()), worths_(wares_.GetWorths()), content_(getActiveContent())
    {
        std::fill(resourceOf_.begin(), resourceOf_.end(), -1);
        std::fill(productOf_.begin(), productOf_.end(), -1);
        demandGroups_ = calcDemandGroups(player, forecast, snapshot);
    }

    void Build()
    {
        FindGroups();
        AddBuildings();
        AddHouseholds();
        AddConstructionAndOtherDemand();
        AddProducts();
    }

    InputPlan plan;

    std::vector<Group> GetGroups() const
    {
        std::vector<Group> result;
        for(const GroupInfo& group : groups_)
            result.push_back(group.desc);
        result.insert(result.end(), households_.begin(), households_.end());
        return result;
    }
    /// Die Anteile aus dem fertigen Plan
    std::vector<InputShare> GetShares() const
    {
        std::vector<InputShare> result;
        for(unsigned c = 0; c < consumers_.size(); ++c)
        {
            const ConsumerInfo& consumer = consumers_[c];
            for(unsigned s = 0; s < consumer.slots.size(); ++s)
            {
                const SlotInfo& slot = consumer.slots[s];
                if(!slot.isShare)
                    continue;
                for(unsigned a = 0; a < slot.wares.size(); ++a)
                {
                    const Amount amount = plan.GetAmountWith(c, s, a);
                    const Worth worth = plan.GetWorthFor(c, s, a);
                    const auto it = std::find_if(result.begin(), result.end(), [&](const InputShare& share) {
                        return share.good == slot.wares[a] && share.target == slot.target;
                    });
                    InputShare& share = it == result.end() ? result.emplace_back() : *it;
                    share.target = slot.target;
                    share.good = slot.wares[a];
                    share.amount += amount;
                    share.worth = std::max(share.worth, worth);
                }
            }
        }
        return result;
    }
    int GetResource(const GoodType good) const { return resourceOf_[good]; }
    /// Was in den nächsten 10 Minuten da ist: Lager, unterwegs ohne Abnehmer und die Herstellung ohne die angehaltenen
    /// Gebäude. Was schon in den Gebäuden liegt, zählt nicht: Ihre Plätze werden laufend nachgefüllt
    Amount GetSupply(const GoodType good) const
    {
        const ForecastStatus& status = forecast_.GetWare(good);
        return static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay + forecast_.GetRunningProduction(good);
    }

private:
    struct GroupInfo
    {
        Group desc;
        std::vector<const nobUsual*> buildings;
        unsigned workTime = 0;
    };
    struct SlotInfo
    {
        InputTarget target;
        /// Bedarf außerhalb der Gebäude und Baustellen (Forschung, Werkzeuge) nimmt sich seine Waren selbst
        bool isShare = true;
        std::vector<GoodType> wares;
    };
    struct ConsumerInfo
    {
        std::vector<SlotInfo> slots;
        /// Produkte je Arbeitsschritt (Hundertstel)
        std::vector<std::pair<GoodType, Amount>> outputs;
    };

    unsigned AddResource(const Amount supply, const Worth restWorth)
    {
        InputPlan::Resource resource;
        resource.supply = supply;
        resource.restWorth = restWorth;
        plan.resources.push_back(resource);
        return static_cast<unsigned>(plan.resources.size() - 1u);
    }

    /// Was schon da ist
    Amount GetPresent(const GoodType good) const
    {
        const ForecastStatus& status = forecast_.GetWare(good);
        return static_cast<Amount>(status.stock) * AMOUNT_UNIT + status.onTheWay;
    }
    /// Restwert: das Kleinere aus Grundwert und Warenwert
    Worth GetRestWorth(const GoodType good) const { return std::min(worths_.GetBase(good), worths_.GetWorth(good)); }

    unsigned GetWareResource(const GoodType good)
    {
        if(resourceOf_[good] < 0)
            resourceOf_[good] = static_cast<int>(AddResource(GetSupply(good), GetRestWorth(good)));
        return static_cast<unsigned>(resourceOf_[good]);
    }
    /// Der Vorrat, aus dem der Abnehmer die Ware bekommt. Hat der Spieler seinen Anteil festgelegt, ein eigener: so
    /// viel Prozent des Angebots, höchstens was der Abnehmer verbrauchen kann (den Rest verteilt der Plan). Er kostet
    /// nichts, damit der Abnehmer ihn auch nimmt. Nichts: Er soll die Ware nicht bekommen (0 %)
    std::optional<unsigned> GetResourceFor(const GoodType good, const BuildingType building, const Amount maxUse)
    {
        const std::optional<uint8_t> percent = distribution_.GetManualPercent(good, building);
        const unsigned general = GetWareResource(good);
        if(!percent)
            return general;
        if(*percent == 0)
            return std::nullopt;
        const auto key = std::make_pair(good, building);
        const auto it = manual_.find(key);
        const Amount wanted = GetSupply(good) * *percent / MAX_PERCENT;
        if(it == manual_.end())
        {
            const Amount amount = std::min({wanted, maxUse, plan.resources[general].supply});
            plan.resources[general].supply -= amount;
            const unsigned resource = AddResource(amount, 0);
            manual_[key] = resource;
            return resource;
        }
        // Ein weiterer Eingang oder eine weitere Gruppe desselben Typs: Zusammen können sie mehr verbrauchen
        InputPlan::Resource& own = plan.resources[it->second];
        const Amount more =
          std::max<Amount>(0, std::min({wanted - own.supply, maxUse, plan.resources[general].supply}));
        own.supply += more;
        plan.resources[general].supply -= more;
        return it->second;
    }

    bool IsWanted(const GoodType good) const { return !wares_.IsUnwanted(good) || wares_.GetOrders(good) > 0; }

    /// Mittel der Gebäude der Gruppe
    template<class T_Get>
    static Amount Mean(const GroupInfo& group, const T_Get& get)
    {
        Amount sum = 0;
        for(const nobUsual* building : group.buildings)
            sum += static_cast<Amount>(get(*building));
        return sum / static_cast<Amount>(group.buildings.size());
    }

    void FindGroups()
    {
        const DistributionData& data = world_.GetDistributionData();
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld) || !helpers::contains(data.managedInputs[bld], true))
                continue;
            const Amount stepsPerMinute = forecast_.GetStepsPerWorkingMinute(bld);
            for(const nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
            {
                if(!canWork(player_, *building))
                    continue;
                const RecipeMask sources = building->GetSourcesMask();
                auto it = std::find_if(groups_.begin(), groups_.end(), [&](const GroupInfo& group) {
                    return group.desc.building == bld && group.desc.sources == sources;
                });
                if(it == groups_.end())
                {
                    groups_.emplace_back();
                    it = groups_.end() - 1;
                    it->desc.building = bld;
                    it->desc.sources = sources;
                }
                it->buildings.push_back(building);
                // Die Produktivität senkt die Arbeitszeit nicht: Wer wegen fehlender Eingänge wenig arbeitet, bekäme
                // sonst auch künftig wenig
                it->desc.capacity +=
                  stepsPerMinute
                  * static_cast<Amount>(BALANCE_MINUTES * (building->GetWorkSpeed() + building->GetAverageHelpSpeed()))
                  / 100;
            }
        }
        for(GroupInfo& group : groups_)
            group.workTime = AddResource(group.desc.capacity, 0);
    }

    /// Ein Abnehmer der Gruppe: die Eingänge der Gruppe des Rezepts und seine Produkte
    void AddBuildingConsumer(const GroupInfo& group, const unsigned recipe,
                             std::vector<std::pair<GoodType, Amount>> outputs)
    {
        const BuildingType bld = group.desc.building;
        ConsumerInfo info;
        InputPlan::Consumer consumer;
        consumer.workTime = group.workTime;
        const std::vector<InputSlot>& inputs = BLD_WORK_DESC[bld].inputs;
        for(unsigned i = 0; i < inputs.size(); ++i)
        {
            if(!isManagedInput(world_, bld, i) || !inputs[i].IsUsedBy(recipe))
                continue;
            SlotInfo slotInfo;
            slotInfo.target = {bld, group.desc.sources, static_cast<uint16_t>(i)};
            InputPlan::Slot slot;
            for(unsigned w = 0; w < inputs[i].wares.size(); ++w)
            {
                const GoodType good = inputs[i].wares[w];
                const Amount amount =
                  Mean(group, [&](const nobUsual& building) { return building.GetWareAmount(i, w, recipe); });
                if(good == GoodType::Nothing || amount <= 0)
                    continue;
                const auto resource = GetResourceFor(good, bld, group.desc.capacity * amount / 100);
                if(!resource)
                    continue;
                slot.push_back({*resource, amount});
                slotInfo.wares.push_back(good);
                isInput_[good] = true;
            }
            // Alles auf 0 % gestellt oder die Werkzeuge sparen den Eingang ganz: Der Platz fällt weg. Ohne Ware kann
            // der Schritt nicht gemacht werden, das merkt das Gebäude selbst
            if(slot.empty())
                continue;
            consumer.slots.push_back(std::move(slot));
            info.slots.push_back(std::move(slotInfo));
        }
        if(consumer.slots.empty())
            return;
        info.outputs = std::move(outputs);
        plan.consumers.push_back(std::move(consumer));
        consumers_.push_back(std::move(info));
    }

    void AddBuildings()
    {
        const DistributionData& data = world_.GetDistributionData();
        for(const GroupInfo& group : groups_)
        {
            const BuildingType bld = group.desc.building;
            const nobUsual& sample = *group.buildings.front();
            const BuildingProducts& all = data.products[bld];
            if(makesNoWare(sample, all))
            {
                // Eine angehaltene Eselzucht bekommt nichts
                if(isPausedByDistribution(world_, sample))
                    continue;
                noWareConsumers_.push_back(static_cast<unsigned>(plan.consumers.size()));
                AddBuildingConsumer(group, 0, {});
                continue;
            }
            const Products* products = content_.GetProducts(bld);
            const auto ratioOf = [&](const GoodType good) {
                return Mean(group, [good](const nobUsual& building) { return building.GetOutputRatio(good); });
            };
            const auto getMedia = [&](const std::vector<GoodType>& media, const std::vector<KnowledgeType>& types,
                                      const unsigned steps, std::vector<std::pair<GoodType, Amount>>& outputs) {
                const std::vector<unsigned> weights =
                  getMediaWeights(world_, player_.GetPlayerId(), media, types,
                                  [&](const GoodType good) { return sample.GetOutputRatio(good) > 0; });
                Amount total = 0;
                for(const unsigned weight : weights)
                    total += weight;
                for(unsigned i = 0; i < media.size() && total > 0; ++i)
                {
                    outputs.emplace_back(media[i], ratioOf(media[i]) * 100 / static_cast<Amount>(std::max(1u, steps))
                                                     * static_cast<Amount>(weights[i]) / total);
                }
            };
            if(products && !products->recipes.empty())
            {
                for(unsigned r = 0; r < products->recipes.size(); ++r)
                {
                    if(!isRecipeWanted(world_, sample, r))
                        continue;
                    std::vector<std::pair<GoodType, Amount>> outputs;
                    for(const RecipeProduct& product : products->recipes[r].products)
                    {
                        if(!isProductUnlocked(player_, product.technology))
                            continue;
                        if(!product.media.empty())
                        {
                            getMedia(product.media, product.mediaTypes, product.steps, outputs);
                            continue;
                        }
                        const Amount amount = product.fixedAmount > 0 ?
                                                static_cast<Amount>(product.fixedAmount) :
                                                ratioOf(product.ware) * 100 / static_cast<Amount>(product.steps);
                        outputs.emplace_back(product.ware, amount * GetShareOfKinds(bld, r, product.ware) / 100);
                    }
                    AddBuildingConsumer(group, r, std::move(outputs));
                }
                continue;
            }
            if(products && products->productChoice == ProductChoice::Knowledge)
            {
                std::vector<std::pair<GoodType, Amount>> outputs;
                getMedia(products->productChoices, products->productChoiceTypes,
                         products->GetProductSteps(products->productChoices.front()), outputs);
                AddBuildingConsumer(group, 0, std::move(outputs));
                continue;
            }
            // Ein Produkt je Arbeitsschritt, gewählt von der Gesamtverteilung: jedes gewollte ist ein eigener Abnehmer
            for(unsigned i = 0; i < all.products.size(); ++i)
            {
                const GoodType good = all.products[i];
                if(!all.IsUnlocked(player_, i) || !IsWanted(good)
                   || isLossProduct(world_, player_.GetPlayerId(), bld, good))
                    continue;
                const unsigned steps = products ? products->GetProductSteps(good) : 100u;
                AddBuildingConsumer(group, 0, {{good, ratioOf(good) * 100 / static_cast<Amount>(std::max(1u, steps))}});
            }
        }
    }

    /// Die Haushalte eines Standes sind je Bedürfnis ein Abnehmer (T18 „Wohnhäuser“). Ein Schritt ist 1 Einheit des
    /// Bedürfnisses. Sie bringt Arbeitszeit: Volle Zufriedenheit macht zum Beispiel um 50 Prozentpunkte schneller, in
    /// 10 Minuten bei 50 Prozentpunkten 5 Minuten. Davon bringt das Bedürfnis so viel, wie sein Gewicht ausmacht.
    /// Beispiel: Nahrung mit Gewicht 3 von 6 und 0,2 Stück je Siedler: 5 × 3 ÷ 6 ÷ 0,2 = 12,5 Minuten je Stück
    void AddHouseholds()
    {
        if(!usesPopulation(world_))
            return;
        const PopulationRules& rules = *content_.GetPopulation();
        for(const Population::Demand& demand : player_.GetPopulation().GetDemand())
        {
            const Estate& estate = content_.GetEstates()[demand.estate];
            const Need& need = content_.GetNeeds()[demand.need];
            if(!helpers::contains_if(households_, [&](const Group& group) { return group.sources == demand.estate; }))
            {
                households_.push_back(
                  {InputTarget::HOUSEHOLDS, demand.estate, static_cast<Amount>(demand.residents) * AMOUNT_UNIT});
            }
            Worth weights = 0;
            for(const unsigned other : estate.needs)
                weights += content_.GetNeeds()[other].weight;
            const unsigned minSpeed = rules.GetWorkSpeed(0), maxSpeed = rules.GetWorkSpeed(100);
            const Worth workTime = static_cast<Worth>(BALANCE_MINUTES) * WORTH_UNIT
                                   * static_cast<Worth>(maxSpeed - std::min(minSpeed, maxSpeed)) / 100;
            InputPlan::Product product;
            product.base =
              std::max<Worth>(1, workTime * static_cast<Worth>(need.weight) * AMOUNT_UNIT / std::max<Worth>(1, weights)
                                   / static_cast<Worth>(need.amount) * static_cast<Worth>(estate.share) / 100);
            product.demands.push_back(static_cast<unsigned>(plan.demands.size()));
            plan.demands.push_back({static_cast<Amount>(rules.urgency) * static_cast<Amount>(demand.amount), 0});
            const auto productIdx = static_cast<unsigned>(plan.products.size());
            plan.products.push_back(std::move(product));
            // Jede Ware füllt nur ihre eigenen Plätze und deckt deshalb höchstens ihren Teil des Bedarfs. Darum ist sie
            // ein eigener Abnehmer: seine Arbeitszeit ist dieser Teil, und alle zusammen teilen sich den ganzen Bedarf.
            // Beispiel: 8 Einheiten Nahrung, 1 Platz nötig: Fish mit 0,5 Plätzen bekommt höchstens 4 Einheiten
            const unsigned all = AddResource(demand.amount, 0);
            for(const Need::Satisfier& entry : need.satisfiers)
            {
                const Amount most = static_cast<Amount>(demand.perSlot) * entry.slots / Curve::ONE;
                const Amount units = std::min<Amount>(demand.amount, most);
                if(units <= 0)
                    continue;
                // Bringt 1 Stück nur eine halbe Einheit, braucht ein Schritt 2 Stück. Füllt sie mehr Plätze als nötig,
                // verbraucht der Haushalt auch mehr
                const Amount pieces = AMOUNT_UNIT * 100 * most / units / static_cast<Amount>(entry.gives);
                const auto resource = GetResourceFor(entry.ware, InputTarget::HOUSEHOLDS, units * pieces / AMOUNT_UNIT);
                if(!resource)
                    continue;
                isInput_[entry.ware] = true;
                ConsumerInfo info;
                SlotInfo slotInfo;
                slotInfo.target = {InputTarget::HOUSEHOLDS, demand.estate, static_cast<uint16_t>(demand.need)};
                slotInfo.wares.push_back(entry.ware);
                info.slots.push_back(std::move(slotInfo));
                SlotInfo sharedNeed;
                sharedNeed.isShare = false;
                info.slots.push_back(std::move(sharedNeed));
                InputPlan::Consumer consumer;
                consumer.workTime = AddResource(units, 0);
                consumer.slots.push_back({{*resource, pieces}});
                consumer.slots.push_back({{all, AMOUNT_UNIT}});
                consumer.outputs.push_back({productIdx, 100});
                plan.consumers.push_back(std::move(consumer));
                consumers_.push_back(std::move(info));
            }
        }
    }

    /// Produkte nur einzelner Baum- oder Tierarten: der Anteil dieser Arten in Prozent, sonst 100
    Amount GetShareOfKinds(const BuildingType bld, const unsigned recipe, const GoodType good) const
    {
        for(const civai::Recipe& entry : forecast_.GetGraph().GetRecipes())
        {
            if(entry.building != bld || entry.group != recipe)
                continue;
            const auto it = std::find(entry.byproducts.begin(), entry.byproducts.end(), good);
            return it == entry.byproducts.end() ?
                     100 :
                     static_cast<Amount>(
                       entry.byproductShares[static_cast<std::size_t>(it - entry.byproducts.begin())]);
        }
        return 100;
    }

    /// Bedarf außerhalb der Gebäude: 1 Stück einer der Waren ist 1 Schritt
    void AddDemandConsumer(const std::vector<GoodType>& wares, const Amount open, const Amount planned,
                           const std::optional<unsigned> costEntry)
    {
        const Amount amount = open + planned;
        if(amount <= 0)
            return;
        ConsumerInfo info;
        SlotInfo slotInfo;
        slotInfo.isShare = costEntry.has_value();
        if(costEntry)
            slotInfo.target.slot = static_cast<uint16_t>(*costEntry);
        InputPlan::Slot slot;
        // Grundwert: das Mittel der Waren, die da sind oder kommen, nach ihrer Menge. Der billigste wäre falsch:
        // Gibt es nur Stämme, zählt nicht, dass Thatch billiger wäre
        Worth sum = 0;
        Amount total = 0;
        for(const GoodType good : wares)
        {
            const auto resource = costEntry ? GetResourceFor(good, BuildingType::Headquarters, amount) :
                                              std::make_optional(GetWareResource(good));
            if(!resource)
                continue;
            slot.push_back({*resource, 100});
            slotInfo.wares.push_back(good);
            isInput_[good] = true;
            const Amount supply = std::max<Amount>(0, GetSupply(good));
            sum += supply * worths_.GetBase(good);
            total += supply;
        }
        if(slot.empty())
            return;
        InputPlan::Product product;
        product.base = total > 0 ? sum / total : worths_.GetGroupBase(wares);
        product.demands.push_back(static_cast<unsigned>(plan.demands.size()));
        plan.demands.push_back({URGENCY * open + planned, 0});
        InputPlan::Consumer consumer;
        consumer.workTime = AddResource(amount, 0);
        consumer.slots.push_back(std::move(slot));
        consumer.outputs.push_back({static_cast<unsigned>(plan.products.size()), 100});
        plan.products.push_back(std::move(product));
        plan.consumers.push_back(std::move(consumer));
        info.slots.push_back(std::move(slotInfo));
        consumers_.push_back(std::move(info));
    }

    void AddConstructionAndOtherDemand()
    {
        const DistributionData& data = world_.GetDistributionData();
        struct Need
        {
            std::vector<GoodType> wares;
            Amount open = 0, planned = 0;
        };
        std::vector<Need> construction(data.costEntries.size()), others;
        const auto add = [&](const std::vector<GoodType>& anyOf, const Amount open, const Amount planned,
                             const bool canBeConstruction) {
            const std::vector<GoodType> wares = sortedWares(anyOf);
            const auto it = std::find_if(data.costEntries.begin(), data.costEntries.end(),
                                         [&](const unsigned consumer) { return data.consumers[consumer] == wares; });
            if(canBeConstruction && it != data.costEntries.end())
            {
                Need& need = construction[static_cast<std::size_t>(it - data.costEntries.begin())];
                need.open += open;
                need.planned += planned;
                return;
            }
            auto other =
              std::find_if(others.begin(), others.end(), [&](const Need& need) { return need.wares == wares; });
            if(other == others.end())
            {
                others.emplace_back();
                other = others.end() - 1;
                other->wares = wares;
            }
            other->open += open;
            other->planned += planned;
        };
        for(const OpenDemand& demand : snapshot_.openDemand)
        {
            if(demand.purpose != WareUse::Production)
                add(demand.wares, static_cast<Amount>(demand.amount) * AMOUNT_UNIT, 0,
                    demand.purpose == WareUse::Construction);
        }
        // Was nur die KI weiß: Baukosten und Werkzeuge ihrer Aufträge, die noch nicht stehen
        for(const PlannedDemand& demand : wares_.GetPlanned())
            add(demand.wares, 0, static_cast<Amount>(demand.amount) * AMOUNT_UNIT, true);
        for(unsigned i = 0; i < construction.size(); ++i)
        {
            AddDemandConsumer(data.consumers[data.costEntries[i]], construction[i].open, construction[i].planned,
                              data.costEntries[i]);
        }
        // Forschung, Werkzeugplätze, Militär: nur wenn sie Waren wollen, die auch Eingang sind. Alles andere zählt als
        // Bedarf an einem Endprodukt (AddProducts)
        for(const Need& need : others)
        {
            if(helpers::contains_if(need.wares, [&](const GoodType good) { return isInput_[good]; }))
                AddDemandConsumer(need.wares, need.open, need.planned, std::nullopt);
        }
    }

    unsigned GetProduct(const GoodType good)
    {
        if(productOf_[good] >= 0)
            return static_cast<unsigned>(productOf_[good]);
        InputPlan::Product product;
        product.base = worths_.GetBase(good);
        product.have = GetPresent(good);
        const Amount orders = static_cast<Amount>(wares_.GetOrders(good)) * AMOUNT_UNIT;
        // Vom Spieler bestellte Stücke haben die höchste Knappheit, auch wenn schon welche da sind
        constexpr Amount MAX_FACTOR = MAX_SCARCITY / SCARCITY_UNIT;
        if(!wares_.GetSetting(good).autoValue)
            product.fixedWorth = getChoiceWorth(wares_, good);
        else if(content_.IsKnowledgeMedium(good))
            // Wissensmedien verbraucht niemand: Ihr Wert folgt dem Bedarf der Forschung. Bestellte wie jede Ware
            product.fixedWorth = orders > 0 ? product.base * MAX_FACTOR : worths_.GetWorth(good);
        else if(isInput_[good] && distribution_.IsActive())
        {
            product.isIntermediate = true;
            product.bids = distribution_.GetBids(good);
            if(orders > 0)
                product.bids.insert(product.bids.begin(), {product.base * MAX_FACTOR, product.have + orders});
        } else
        {
            // Nimmt ein Abnehmer dafür auch eine billigere Ware, ist diese nicht mehr wert (T119, Regel 6)
            if(const Worth worth = worths_.GetWorth(good); worth > 0)
                product.base = std::max<Worth>(1, product.base * worths_.GetUseWorth(good) / worth);
            // Bedarf wie bei der Knappheit der Warenwerte (calcDemandGroups): genau diese Ware, und jede Gruppe, die
            // sie decken kann (z. B. jede Waffe)
            Amount alone = 0;
            for(unsigned i = 0; i < demandGroups_.size(); ++i)
            {
                const DemandGroup& group = demandGroups_[i];
                if(!helpers::contains(group.wares, good))
                    continue;
                if(group.wares.size() < 2u)
                {
                    alone = group.demand;
                    continue;
                }
                const auto it = demandOfGroup_.find(i);
                if(it == demandOfGroup_.end())
                {
                    Amount have = 0;
                    for(const GoodType other : group.wares)
                        have += GetPresent(other);
                    demandOfGroup_[i] = static_cast<unsigned>(plan.demands.size());
                    plan.demands.push_back({group.demand, have});
                }
                product.demands.push_back(demandOfGroup_[i]);
            }
            product.demands.push_back(static_cast<unsigned>(plan.demands.size()));
            plan.demands.push_back(
              {std::max(alone, orders > 0 ? MAX_FACTOR * (product.have + orders) : Amount(0)), product.have});
        }
        productOf_[good] = static_cast<int>(plan.products.size());
        plan.products.push_back(std::move(product));
        return static_cast<unsigned>(productOf_[good]);
    }

    void AddProducts()
    {
        for(unsigned c = 0; c < consumers_.size(); ++c)
        {
            for(const auto& [good, amount] : consumers_[c].outputs)
            {
                if(good == GoodType::Nothing || amount <= 0)
                    continue;
                plan.consumers[c].outputs.push_back({GetProduct(good), amount});
                if(resourceOf_[good] >= 0)
                    plan.resources[static_cast<unsigned>(resourceOf_[good])].wantsBids = true;
            }
        }
        for(const unsigned c : noWareConsumers_)
        {
            if(c >= plan.consumers.size() || !consumers_[c].outputs.empty())
                continue;
            Worth worth = 0;
            for(const SlotInfo& slot : consumers_[c].slots)
                worth += worths_.GetGroupBase(slot.wares);
            InputPlan::Product product;
            product.fixedWorth = worth * NO_WARE_FACTOR;
            plan.consumers[c].outputs.push_back({static_cast<unsigned>(plan.products.size()), 100});
            plan.products.push_back(std::move(product));
        }
    }

    const GameWorldBase& world_;
    const GamePlayer& player_;
    const EconomyForecast& forecast_;
    const EconomySnapshot& snapshot_;
    const InputDistribution& distribution_;
    const WareDistribution& wares_;
    const WareValues& worths_;
    const Content& content_;

    std::vector<GroupInfo> groups_;
    /// Je Stand mit Bedarf: seine Bewohner als Größe der Gruppe
    std::vector<Group> households_;
    std::vector<ConsumerInfo> consumers_;
    std::vector<unsigned> noWareConsumers_;
    helpers::EnumArray<bool, GoodType> isInput_{};
    helpers::EnumArray<int, GoodType> resourceOf_, productOf_;
    /// Bedarf und Angebot nach Abnehmern, und je Gruppe ihre Nummer in plan.demands
    std::vector<DemandGroup> demandGroups_;
    std::map<unsigned, unsigned> demandOfGroup_;
    std::map<std::pair<GoodType, BuildingType>, unsigned> manual_;
};

void InputDistribution::Update(const GameWorldBase& world, const unsigned playerId, const EconomyForecast& forecast,
                               const EconomySnapshot& snapshot)
{
    const auto builder = std::make_unique<Builder>(world, world.GetPlayer(playerId), forecast, snapshot, *this);
    builder->Build();
    builder->plan.Compute();
    std::vector<std::vector<InputPlan::Bid>> bids = builder->plan.CalcBids();
    for(const auto good : helpers::enumRange<GoodType>())
    {
        const int resource = builder->GetResource(good);
        // Eine Ware, die niemand nimmt, ist ganz übrig: Eine neue Baustelle bekommt sie sofort, nicht erst mit dem
        // nächsten Plan
        left_[good] = resource < 0 ? std::max<Amount>(0, builder->GetSupply(good)) :
                                     builder->plan.GetLeft(static_cast<unsigned>(resource));
        costs_[good] = resource < 0 ? -1 : builder->plan.GetCost(static_cast<unsigned>(resource)).value_or(-1);
        if(resource < 0)
            bids_[good].clear();
        else
            bids_[good] = std::move(bids[static_cast<unsigned>(resource)]);
    }
    SetShares(builder->GetShares(), builder->GetGroups());
    active_ = true;
}

void InputDistribution::SetShares(std::vector<InputShare> planned, std::vector<Group> groups)
{
    const auto findGroup = [](std::vector<Group>& list, const InputTarget& target) {
        const auto it = std::find_if(list.begin(), list.end(), [&](const Group& group) {
            return group.building == target.building && group.sources == target.sources;
        });
        return it == list.end() ? nullptr : &*it;
    };
    // Anteile, die es vorher gab und jetzt nicht mehr: Sie laufen aus
    for(const InputShare& old : shares_)
    {
        if(old.target.IsConstruction() || !findGroup(groups, old.target))
            continue;
        if(!helpers::contains_if(
             planned, [&](const InputShare& share) { return share.good == old.good && share.target == old.target; }))
        {
            InputShare share = old;
            share.amount = 0;
            planned.push_back(share);
        }
    }
    for(InputShare& share : planned)
    {
        const InputShare* old = FindShare(share.target, share.good);
        if(share.target.IsConstruction())
        {
            // Baustellen brauchen ihre Waren sofort, nicht über 10 Minuten verteilt
            share.credit = share.amount * CREDIT_UNIT / AMOUNT_UNIT;
            continue;
        }
        const Group* oldGroup = findGroup(groups_, share.target);
        const Group* group = findGroup(groups, share.target);
        share.credit = old ? old->credit : 0;
        if(!oldGroup || oldGroup->capacity <= 0 || !group)
            continue;
        // Hat der Typ jetzt mehr oder weniger Arbeitszeit, ändern sich die alten Mengen mit
        const Amount before = old ? old->amount * group->capacity / oldGroup->capacity : 0;
        share.amount =
          (share.amount + (SMOOTHING - 1) * before + (share.amount > before ? SMOOTHING - 1 : 0)) / SMOOTHING;
    }
    helpers::erase_if(planned, [](InputShare& share) {
        if(share.amount < MIN_AMOUNT)
            share.amount = 0;
        // Wer schon mehr bekommen hat als geplant, bleibt es schuldig
        return share.amount == 0 && share.credit >= 0;
    });
    shares_ = std::move(planned);
    groups_ = std::move(groups);
}

InputShare* InputDistribution::FindShare(const InputTarget& target, const GoodType good)
{
    return const_cast<InputShare*>(static_cast<const InputDistribution&>(*this).FindShare(target, good));
}

const InputShare* InputDistribution::FindShare(const InputTarget& target, const GoodType good) const
{
    const auto it = std::find_if(shares_.begin(), shares_.end(),
                                 [&](const InputShare& share) { return share.good == good && share.target == target; });
    return it == shares_.end() ? nullptr : &*it;
}

std::optional<Worth> InputDistribution::GetCost(const GoodType good) const
{
    return active_ && costs_[good] >= 0 ? std::make_optional(costs_[good]) : std::nullopt;
}

std::optional<uint8_t> InputDistribution::GetManualPercent(const GoodType good, const BuildingType building) const
{
    for(const InputSetting& setting : settings_)
    {
        if(setting.good == good && setting.building == building)
            return setting.percent;
    }
    return std::nullopt;
}

void InputDistribution::SetManualPercent(const GoodType good, const BuildingType building,
                                         const std::optional<uint8_t> percent)
{
    helpers::erase_if(
      settings_, [&](const InputSetting& setting) { return setting.good == good && setting.building == building; });
    if(percent)
        settings_.push_back({good, building, std::min(*percent, MAX_PERCENT)});
}

Amount InputDistribution::GetAmount(const GoodType good, const BuildingType building) const
{
    Amount result = 0;
    for(const InputShare& share : shares_)
    {
        if(share.good == good && share.target.building == building)
            result += share.amount;
    }
    return result;
}

unsigned InputDistribution::GetPercent(const GoodType good, const BuildingType building) const
{
    Amount all = 0;
    for(const InputShare& share : shares_)
    {
        if(share.good == good)
            all += share.amount;
    }
    return all <= 0 ? 0u : static_cast<unsigned>((GetAmount(good, building) * 100 + all / 2) / all);
}

Worth InputDistribution::GetWorthFor(const GoodType good, const BuildingType building) const
{
    Worth result = 0;
    for(const InputShare& share : shares_)
    {
        if(share.good == good && share.target.building == building)
            result = std::max(result, share.worth);
    }
    return result;
}

bool InputDistribution::HasShare(const nobUsual& building, const unsigned input, const GoodType good) const
{
    const InputShare* share =
      FindShare({building.GetBuildingType(), building.GetSourcesMask(), static_cast<uint16_t>(input)}, good);
    return share && share->amount > 0;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Die Lieferung

namespace {
    /// Rang eines Gebäudes unter den Gebäuden seines Typs, das kleinste zuerst: fast leere vor anderen, unter diesen
    /// das mit der höchsten Ausbeute, dann das leerste, dann das nächste
    struct BuildingRank
    {
        bool isLow = false;
        unsigned ratio = 0, steps = 0, distance = 0;
        bool operator<(const BuildingRank& rhs) const
        {
            if(isLow != rhs.isLow)
                return isLow;
            if(isLow && ratio != rhs.ratio)
                return ratio > rhs.ratio;
            if(steps != rhs.steps)
                return steps < rhs.steps;
            return distance < rhs.distance;
        }
    };

    BuildingRank getRank(const nobUsual& building, const unsigned input, const unsigned distance)
    {
        BuildingRank rank;
        rank.steps = building.GetStepsInStock(input);
        rank.isLow = rank.steps < LOW_STEPS;
        rank.ratio = building.GetOutputRatio();
        rank.distance = distance;
        return rank;
    }
} // namespace

/// Eine Verteilung der Lagerwaren
class InputDistribution::Delivery
{
public:
    Delivery(GameWorld& world, GamePlayer& player, InputDistribution& distribution)
        : world_(world), player_(player), distribution_(distribution)
    {
        FindRoadNetworks();
        CountStock();
        FindBuildings();
    }

    void Run()
    {
        SupplySites();
        SupplyByCredit(false);
        SupplyByCredit(true);
        SupplyWhatIsLeft();
    }

private:
    static constexpr unsigned NO_NETWORK = 0xFFFFFFFF;

    struct Building
    {
        nobUsual* building;
        RecipeMask sources;
        unsigned network;
        /// Waren, die gerade nicht kommen können (letztes Baumaterial, Notfallprogramm)
        std::vector<GoodType> refused;
    };

    /// Straßennetze mit einem Lagerhaus: Jeder Knoten bekommt die Nummer seines Netzes. Häfen, zwischen denen Schiffe
    /// fahren, gehören zum selben Netz
    void FindRoadNetworks()
    {
        for(const nobBaseWarehouse* start : player_.GetBuildingRegister().GetStorehouses())
        {
            if(networkOf_.count(start))
                continue;
            const auto network = static_cast<unsigned>(stock_.size());
            stock_.emplace_back();
            std::vector<const noRoadNode*> todo{start};
            networkOf_[start] = network;
            const auto visit = [&](const noRoadNode* node) {
                if(node && networkOf_.emplace(node, network).second)
                    todo.push_back(node);
            };
            while(!todo.empty())
            {
                const noRoadNode* node = todo.back();
                todo.pop_back();
                // Durch Gebäude führt kein Weg, nur durch Häfen
                const bool isHarbor = node->GetGOT() == GO_Type::NobHarborbuilding;
                if(node != start && node->GetGOT() != GO_Type::Flag && !isHarbor)
                    continue;
                for(const auto dir : helpers::EnumRange<Direction>{})
                    visit(node->GetNeighbour(dir));
                if(isHarbor)
                {
                    for(const auto& connection : static_cast<const nobHarborBuilding*>(node)->GetShipConnections())
                        visit(connection.dest);
                }
            }
        }
    }
    unsigned GetNetwork(const noRoadNode* node) const
    {
        const auto it = networkOf_.find(node);
        return it == networkOf_.end() ? NO_NETWORK : it->second;
    }

    void CountStock()
    {
        for(const nobBaseWarehouse* wh : player_.GetBuildingRegister().GetStorehouses())
        {
            auto& stock = stock_[GetNetwork(wh)];
            for(const GoodType good : getActiveContent().GetGoods())
            {
                if(good != GoodType::Nothing)
                    stock[good] += wh->GetNumRealWares(good);
            }
        }
        // Waren ohne Ziel an einer Fahne (alle Lager voll) kann ein Gebäude auch bestellen
        for(const Ware* ware : player_.GetWares())
        {
            if(ware->IsLostWare() && ware->IsWaitingAtFlag())
            {
                const unsigned network = GetNetwork(ware->GetLocation());
                if(network != NO_NETWORK)
                    ++stock_[network][ware->type];
            }
        }
    }

    void FindBuildings()
    {
        const DistributionData& data = world_.GetDistributionData();
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            if(!BuildingProperties::IsUsual(bld) || !helpers::contains(data.managedInputs[bld], true))
                continue;
            for(nobUsual* building : player_.GetBuildingRegister().GetBuildings(bld))
            {
                const unsigned network = GetNetwork(building);
                if(network != NO_NETWORK && canWork(player_, *building))
                    buildings_[bld].push_back({building, building->GetSourcesMask(), network, {}});
            }
        }
    }

    bool HasStock(const GoodType good) const
    {
        return helpers::contains_if(stock_, [good](const auto& stock) { return stock[good] > 0; });
    }

    void SupplySites()
    {
        for(noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
        {
            const unsigned network = GetNetwork(site);
            if(network == NO_NETWORK)
                continue;
            const BuildingCosts& costs = BUILDING_COSTS[site->GetBuildingType()];
            const auto canGetAny = [&](const unsigned entry) {
                return site->GetNumMissing(entry) > 0
                       && helpers::contains_if(costs[entry].wares, [&](const GoodType good) {
                              return good != GoodType::Nothing && stock_[network][good] > 0;
                          });
            };
            bool any = false;
            for(unsigned entry = 0; entry < costs.size(); ++entry)
                any |= canGetAny(entry);
            if(any)
                site->OrderConstructionMaterial();
        }
        // Die Baustellen haben Waren genommen
        for(auto& stock : stock_)
            stock = {};
        CountStock();
    }

    Building* FindBuilding(const InputShare& share, const bool onlyLow)
    {
        Building* best = nullptr;
        BuildingRank bestRank;
        for(Building& entry : buildings_[share.target.building])
        {
            if(entry.sources != share.target.sources || stock_[entry.network][share.good] == 0
               || helpers::contains(entry.refused, share.good)
               || !entry.building->CanTakeInput(share.target.slot, share.good))
                continue;
            const BuildingRank rank = getRank(*entry.building, share.target.slot, 0);
            if(onlyLow && !rank.isLow)
                continue;
            if(!best || rank < bestRank)
            {
                best = &entry;
                bestRank = rank;
            }
        }
        return best;
    }

    bool Send(Building& entry, const unsigned input, const GoodType good)
    {
        if(!entry.building->OrderInputWare(input, good))
        {
            entry.refused.push_back(good);
            return false;
        }
        --stock_[entry.network][good];
        return true;
    }

    /// Das höchste Guthaben zuerst. inAdvance: Fast leere Gebäude bekommen bis zur Menge einer Minute im Voraus
    void SupplyByCredit(const bool inAdvance)
    {
        // Höchstes Guthaben zuerst, bei Gleichstand der erste Anteil
        using Entry = std::pair<int64_t, int>;
        std::priority_queue<Entry> queue;
        const auto add = [&](const unsigned idx) {
            const InputShare& share = distribution_.shares_[idx];
            if(share.credit > (inAdvance ? -getCreditLimit(world_, share) : 0) && HasStock(share.good))
                queue.emplace(share.credit, -static_cast<int>(idx));
        };
        for(unsigned i = 0; i < distribution_.shares_.size(); ++i)
        {
            const InputShare& share = distribution_.shares_[i];
            // Im Voraus nur, wer mindestens 1 Stück in 10 Minuten bekommen soll
            if(!share.target.IsConstruction() && !share.target.IsHousehold()
               && share.amount >= (inAdvance ? AMOUNT_UNIT : 1))
                add(i);
        }
        while(!queue.empty())
        {
            const auto idx = static_cast<unsigned>(-queue.top().second);
            queue.pop();
            InputShare& share = distribution_.shares_[idx];
            Building* entry = FindBuilding(share, inAdvance);
            if(!entry)
                continue;
            if(Send(*entry, share.target.slot, share.good))
                share.credit -= CREDIT_UNIT;
            add(idx);
        }
    }

    /// Was der Plan übrig lässt, füllt die Plätze: die billigste Ware zuerst. Eine Ware ohne Anteil nur, solange das
    /// Gebäude fast leer ist. In einem Straßennetz ohne einen Abnehmer mit Anteil gilt jede Ware als übrig
    void SupplyWhatIsLeft()
    {
        const bool hasSeveralNetworks = stock_.size() > 1u;
        std::vector<helpers::EnumArray<bool, GoodType>> hasClient(stock_.size());
        if(hasSeveralNetworks)
        {
            for(const InputShare& share : distribution_.shares_)
            {
                if(share.amount == 0)
                    continue;
                if(share.target.IsHousehold())
                {
                    // Abholer laufen quer übers Land zu jedem Lager
                    for(auto& entry : hasClient)
                        entry[share.good] = true;
                    continue;
                }
                if(share.target.IsConstruction())
                {
                    for(const noBuildingSite* site : player_.GetBuildingRegister().GetBuildingSites())
                    {
                        if(const unsigned network = GetNetwork(site); network != NO_NETWORK)
                            hasClient[network][share.good] = true;
                    }
                    continue;
                }
                for(const Building& entry : buildings_[share.target.building])
                {
                    if(entry.sources == share.target.sources)
                        hasClient[entry.network][share.good] = true;
                }
            }
        }
        // Reihum, damit nicht das erste Gebäude alles bekommt
        for(bool any = true; any;)
        {
            any = false;
            for(const auto bld : helpers::enumRange<BuildingType>())
            {
                const std::vector<InputSlot>& inputs = BLD_WORK_DESC[bld].inputs;
                for(Building& entry : buildings_[bld])
                {
                    for(unsigned i = 0; i < inputs.size(); ++i)
                    {
                        if(isManagedInput(world_, bld, i))
                            any |=
                              SendLeft(entry, i, inputs[i], hasSeveralNetworks ? &hasClient[entry.network] : nullptr);
                    }
                }
            }
        }
    }

    bool SendLeft(Building& entry, const unsigned input, const InputSlot& slot,
                  const helpers::EnumArray<bool, GoodType>* hasClient)
    {
        const auto& stock = stock_[entry.network];
        const bool isLow = entry.building->GetStepsInStock(input) < LOW_STEPS;
        int best = -1;
        Worth bestCost = 0;
        for(unsigned w = 0; w < slot.wares.size(); ++w)
        {
            const GoodType good = slot.wares[w];
            if(good == GoodType::Nothing || stock[good] == 0)
                continue;
            const bool isLeft = distribution_.left_[good] >= AMOUNT_UNIT || (hasClient && !(*hasClient)[good]);
            if(!isLeft || helpers::contains(entry.refused, good)
               || distribution_.GetManualPercent(good, entry.building->GetBuildingType())
               || (!isLow && !distribution_.HasShare(*entry.building, input, good))
               || !entry.building->CanTakeInput(input, good))
                continue;
            const Worth cost =
              std::max<Worth>(0, distribution_.costs_[good]) * static_cast<Worth>(std::max(1u, slot.GetAmount(w)));
            if(best < 0 || cost < bestCost)
            {
                best = static_cast<int>(w);
                bestCost = cost;
            }
        }
        if(best < 0)
            return false;
        const GoodType good = slot.wares[static_cast<unsigned>(best)];
        // Beim nächsten Durchgang eine andere Ware, wenn diese nicht kommen kann
        if(Send(entry, input, good))
            distribution_.left_[good] = std::max<Amount>(0, distribution_.left_[good] - AMOUNT_UNIT);
        return true;
    }

    GameWorld& world_;
    GamePlayer& player_;
    InputDistribution& distribution_;
    std::unordered_map<const noRoadNode*, unsigned> networkOf_;
    /// Je Straßennetz die Waren der Lager und ohne Ziel
    std::vector<helpers::EnumArray<unsigned, GoodType>> stock_;
    helpers::EnumArray<std::vector<Building>, BuildingType> buildings_;
};

void InputDistribution::Deliver(GameWorld& world, const unsigned playerId)
{
    if(!active_)
        return;
    for(InputShare& share : shares_)
    {
        if(share.target.IsConstruction())
            continue; // Ihr Guthaben ist von Anfang an da
        // Eine Schuld ohne Anteil verjährt in 10 Minuten
        const int64_t growth = share.amount > 0 ? share.amount : AMOUNT_UNIT;
        share.credit = std::min(share.credit + growth, share.amount > 0 ? getCreditLimit(world, share) : int64_t(0));
    }
    const auto delivery = std::make_unique<Delivery>(world, world.GetPlayer(playerId), *this);
    delivery->Run();
}

void InputDistribution::DeliverTo(GamePlayer& player, nobUsual& building)
{
    if(!active_ || !canWork(player, building))
        return;
    const BuildingType bld = building.GetBuildingType();
    const std::vector<InputSlot>& inputs = BLD_WORK_DESC[bld].inputs;
    const RecipeMask sources = building.GetSourcesMask();
    std::vector<std::pair<unsigned, GoodType>> refused;
    while(true)
    {
        int bestInput = -1;
        unsigned bestSteps = 0;
        GoodType bestGood = GoodType::Nothing;
        InputShare* bestShare = nullptr;
        for(unsigned i = 0; i < inputs.size(); ++i)
        {
            const unsigned steps = building.GetStepsInStock(i);
            if(!isManagedInput(player.GetGameWorld(), bld, i) || (bestInput >= 0 && steps >= bestSteps))
                continue;
            const bool isLow = steps < LOW_STEPS;
            GoodType good = GoodType::Nothing;
            InputShare* goodShare = nullptr;
            Worth cost = 0;
            for(unsigned w = 0; w < inputs[i].wares.size(); ++w)
            {
                const GoodType ware = inputs[i].wares[w];
                if(ware == GoodType::Nothing || helpers::contains(refused, std::make_pair(i, ware))
                   || !building.CanTakeInput(i, ware))
                    continue;
                InputShare* share = FindShare({bld, sources, static_cast<uint16_t>(i)}, ware);
                // Guthaben wie bei der Verteilung an alle: Fast leere Gebäude bekommen etwas im Voraus
                const bool hasCredit = share && share->credit > getLowestCredit(player.GetGameWorld(), *share, isLow);
                if(hasCredit)
                {
                    if(!goodShare || share->credit > goodShare->credit)
                    {
                        good = ware;
                        goodShare = share;
                    }
                    continue;
                }
                if(goodShare || left_[ware] < AMOUNT_UNIT || GetManualPercent(ware, bld)
                   || (!isLow && !HasShare(building, i, ware)))
                    continue;
                const Worth wareCost =
                  std::max<Worth>(0, costs_[ware]) * static_cast<Worth>(std::max(1u, inputs[i].GetAmount(w)));
                if(good == GoodType::Nothing || wareCost < cost)
                {
                    good = ware;
                    cost = wareCost;
                }
            }
            if(good != GoodType::Nothing)
            {
                bestInput = static_cast<int>(i);
                bestSteps = steps;
                bestGood = good;
                bestShare = goodShare;
            }
        }
        if(bestInput < 0)
            return;
        const auto input = static_cast<unsigned>(bestInput);
        if(!building.OrderInputWare(input, bestGood))
            refused.emplace_back(input, bestGood);
        else if(bestShare)
            bestShare->credit -= CREDIT_UNIT;
        else
            left_[bestGood] = std::max<Amount>(0, left_[bestGood] - AMOUNT_UNIT);
    }
}

unsigned InputDistribution::CountAvailable(const GameWorldBase& world, const nobUsual& building, const unsigned input,
                                           const GoodType good) const
{
    const BuildingType bld = building.GetBuildingType();
    const bool isLow = building.GetStepsInStock(input) < LOW_STEPS;
    const InputShare* share = FindShare({bld, building.GetSourcesMask(), static_cast<uint16_t>(input)}, good);
    int64_t result = 0;
    if(share)
    {
        const int64_t credit = share->credit - getLowestCredit(world, *share, isLow);
        if(credit > 0)
            result += (credit + CREDIT_UNIT - 1) / CREDIT_UNIT;
    }
    if(left_[good] >= AMOUNT_UNIT && !GetManualPercent(good, bld) && (isLow || HasShare(building, input, good)))
        result += left_[good] / AMOUNT_UNIT;
    return static_cast<unsigned>(std::min<int64_t>(result, std::numeric_limits<uint16_t>::max()));
}

bool InputDistribution::TakeForHousehold(const GameWorldBase& world, const unsigned estate, const unsigned need,
                                         const GoodType good, const bool take, const bool isDying)
{
    if(!active_)
        return true;
    InputShare* share = FindShare({InputTarget::HOUSEHOLDS, estate, static_cast<uint16_t>(need)}, good);
    if(share && share->credit > getLowestCredit(world, *share, isDying))
    {
        if(take)
            share->credit -= CREDIT_UNIT;
        return true;
    }
    if(left_[good] < AMOUNT_UNIT || GetManualPercent(good, InputTarget::HOUSEHOLDS))
        return false;
    if(take)
        left_[good] -= AMOUNT_UNIT;
    return true;
}

std::vector<GoodType> InputDistribution::GetWaresForSite(const GamePlayer& player,
                                                         const std::vector<GoodType>& wares) const
{
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    const std::vector<GoodType> sorted = sortedWares({wares.begin(), wares.end()});
    const auto entry = std::find(data.consumers.begin(), data.consumers.end(), sorted);
    InputTarget target;
    target.slot = static_cast<uint16_t>(entry - data.consumers.begin());
    const auto hasStock = [&](const GoodType good) {
        return helpers::contains_if(player.GetBuildingRegister().GetStorehouses(),
                                    [good](const nobBaseWarehouse* wh) { return wh->GetNumRealWares(good) > 0; })
               || helpers::contains_if(player.GetWares(), [good](const Ware* ware) {
                      return ware->type == good && ware->IsLostWare() && ware->IsWaitingAtFlag();
                  });
    };
    // Zuerst Waren mit Guthaben, das höchste zuerst, dann was der Plan übrig lässt, das billigste zuerst
    std::vector<std::pair<int64_t, GoodType>> withCredit, left;
    for(const GoodType good : sorted)
    {
        const InputShare* share = FindShare(target, good);
        const bool hasCredit = share && share->credit > 0;
        const bool isLeft = left_[good] >= AMOUNT_UNIT && GetManualPercent(good, BuildingType::Headquarters) != 0;
        if((!hasCredit && !isLeft) || !hasStock(good))
            continue;
        if(hasCredit)
            withCredit.emplace_back(-share->credit, good);
        else
            left.emplace_back(std::max<Worth>(0, costs_[good]), good);
    }
    std::vector<GoodType> result;
    for(auto* list : {&withCredit, &left})
    {
        std::sort(list->begin(), list->end());
        for(const auto& [key, good] : *list)
            result.push_back(good);
    }
    return result;
}

void InputDistribution::CountSentToSite(const GamePlayer& player, const std::vector<GoodType>& wares,
                                        const GoodType good)
{
    const DistributionData& data = player.GetGameWorld().GetDistributionData();
    const auto entry =
      std::find(data.consumers.begin(), data.consumers.end(), sortedWares({wares.begin(), wares.end()}));
    InputTarget target;
    target.slot = static_cast<uint16_t>(entry - data.consumers.begin());
    InputShare* share = FindShare(target, good);
    if(share && share->credit > 0)
        share->credit -= CREDIT_UNIT;
    else
        left_[good] = std::max<Amount>(0, left_[good] - AMOUNT_UNIT);
}

noBaseBuilding* InputDistribution::FindClient(GameWorld& world, const GamePlayer& player, const Ware& ware)
{
    const DistributionData& data = world.GetDistributionData();
    const BuildingRegister& buildings = player.GetBuildingRegister();
    const GoodType good = ware.type;
    const noRoadNode& start = *ware.GetLocation();
    const auto isReachable = [&](const noBaseBuilding& goal) {
        return world.FindPathForWareOnRoads(start, goal) != RoadPathDirection::None;
    };
    // Das beste Gebäude des Typs, das den Eingang noch füllen kann und zu dem ein Weg führt
    const auto findBuilding = [&](const BuildingType bld, const std::optional<RecipeMask>& sources,
                                  const unsigned input, const bool onlyLow) -> nobUsual* {
        std::vector<std::pair<BuildingRank, nobUsual*>> candidates;
        for(nobUsual* building : buildings.GetBuildings(bld))
        {
            // Von seiner eigenen Fahne kommt keine Ware in das Gebäude (GamePlayer::FindClientForWare)
            if(!building->IsConnected() || building->GetFlag() == &start || !building->CanTakeInput(input, good)
               || (sources && (building->GetSourcesMask() != *sources || !canWork(player, *building))))
                continue;
            const BuildingRank rank = getRank(*building, input, world.CalcDistance(start.GetPos(), building->GetPos()));
            if(!onlyLow || rank.isLow)
                candidates.emplace_back(rank, building);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
        for(const auto& [rank, building] : candidates)
        {
            if(isReachable(*building))
            {
                building->ExpectInput(input, good);
                return building;
            }
        }
        return nullptr;
    };

    // Zuchttiere, Dünger, Setzlinge und eigenes Saatgut verteilt der Plan nicht: Wer sie braucht, bekommt sie zuerst
    for(const auto& [bld, input] : data.unmanagedTakers[good])
    {
        if(BLD_WORK_DESC[bld].inputs[input].surplusOnly)
            continue;
        if(nobUsual* building = findBuilding(bld, std::nullopt, input, false))
            return building;
    }

    std::vector<unsigned> shares;
    for(unsigned i = 0; i < shares_.size(); ++i)
    {
        if(shares_[i].good == good && shares_[i].amount > 0)
            shares.push_back(i);
    }
    std::stable_sort(shares.begin(), shares.end(),
                     [&](const unsigned lhs, const unsigned rhs) { return shares_[lhs].credit > shares_[rhs].credit; });
    const auto findSite = [&](const InputShare& share) -> noBaseBuilding* {
        std::vector<std::pair<unsigned, noBuildingSite*>> candidates;
        const std::vector<GoodType>& wares = data.consumers[share.target.slot];
        for(noBuildingSite* site : buildings.GetBuildingSites())
        {
            if(!site->IsConnected() || !site->NeedsWareOf(wares))
                continue;
            const unsigned points = site->CalcDistributionPoints(good);
            const unsigned distance = world.CalcDistance(start.GetPos(), site->GetPos()) / 2;
            if(points > distance)
                candidates.emplace_back(points - distance, site);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });
        for(const auto& [points, site] : candidates)
        {
            if(isReachable(*site))
                return site;
        }
        return nullptr;
    };
    // Das höchste Guthaben zuerst, dann fast leere Gebäude im Voraus
    for(const bool inAdvance : {false, true})
    {
        for(const unsigned idx : shares)
        {
            InputShare& share = shares_[idx];
            if(inAdvance && (share.target.IsConstruction() || share.amount < AMOUNT_UNIT))
                continue;
            if(share.credit <= (inAdvance ? -getCreditLimit(world, share) : 0))
                continue;
            if(share.target.IsHousehold())
            {
                // Haushalte holen ihre Waren aus den Lagern: dorthin, solange dort weniger liegt, als sie holen dürfen
                int64_t inWarehouses = 0;
                for(const nobBaseWarehouse* wh : buildings.GetStorehouses())
                    inWarehouses += wh->GetNumRealWares(good);
                if(!inAdvance && inWarehouses * CREDIT_UNIT < share.credit)
                    return nullptr;
                continue;
            }
            noBaseBuilding* client = share.target.IsConstruction() ?
                                       findSite(share) :
                                       static_cast<noBaseBuilding*>(findBuilding(
                                         share.target.building, share.target.sources, share.target.slot, inAdvance));
            if(client)
            {
                share.credit -= CREDIT_UNIT;
                return client;
            }
        }
    }
    // Übriges an fast leere Gebäude und dann an den Kompost
    if(left_[good] >= AMOUNT_UNIT)
    {
        for(const auto& [bld, input] : data.managedTakers[good])
        {
            if(GetManualPercent(good, bld))
                continue;
            if(nobUsual* building = findBuilding(bld, std::nullopt, input, true))
            {
                left_[good] -= AMOUNT_UNIT;
                return building;
            }
        }
    }
    for(const auto& [bld, input] : data.unmanagedTakers[good])
    {
        if(!BLD_WORK_DESC[bld].inputs[input].surplusOnly)
            continue;
        if(nobUsual* building = findBuilding(bld, std::nullopt, input, false))
            return building;
    }
    return nullptr;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

void InputDistribution::Serialize(SerializedGameData& sgd) const
{
    sgd.PushBool(active_);
    sgd.PushVarSize(static_cast<unsigned>(shares_.size()));
    for(const InputShare& share : shares_)
    {
        helpers::pushEnum<uint8_t>(sgd, share.target.building);
        pushMask(sgd, share.target.sources);
        sgd.PushUnsignedShort(share.target.slot);
        helpers::pushEnum<uint16_t>(sgd, share.good);
        sgd.PushUnsignedInt(static_cast<uint32_t>(share.amount));
        sgd.PushSignedInt(static_cast<int32_t>(share.credit));
        sgd.PushUnsignedInt(static_cast<uint32_t>(share.worth));
    }
    sgd.PushVarSize(static_cast<unsigned>(groups_.size()));
    for(const Group& group : groups_)
    {
        helpers::pushEnum<uint8_t>(sgd, group.building);
        pushMask(sgd, group.sources);
        sgd.PushUnsignedInt(static_cast<uint32_t>(group.capacity));
    }
    sgd.PushVarSize(static_cast<unsigned>(settings_.size()));
    for(const InputSetting& setting : settings_)
    {
        helpers::pushEnum<uint16_t>(sgd, setting.good);
        helpers::pushEnum<uint8_t>(sgd, setting.building);
        sgd.PushUnsignedChar(setting.percent);
    }
    for(const auto good : helpers::enumRange<GoodType>())
    {
        sgd.PushUnsignedInt(static_cast<uint32_t>(left_[good]));
        sgd.PushSignedInt(static_cast<int32_t>(costs_[good]));
        sgd.PushVarSize(static_cast<unsigned>(bids_[good].size()));
        for(const InputPlan::Bid& bid : bids_[good])
        {
            sgd.PushUnsignedInt(static_cast<uint32_t>(bid.worth));
            sgd.PushUnsignedInt(static_cast<uint32_t>(bid.amount));
        }
    }
}

void InputDistribution::Deserialize(SerializedGameData& sgd)
{
    active_ = sgd.PopBool();
    shares_.resize(sgd.PopVarSize());
    for(InputShare& share : shares_)
    {
        share.target.building = helpers::popEnum<BuildingType>(sgd);
        share.target.sources = popMask(sgd);
        share.target.slot = sgd.PopUnsignedShort();
        share.good = helpers::popEnum<GoodType>(sgd);
        share.amount = sgd.PopUnsignedInt();
        share.credit = sgd.PopSignedInt();
        share.worth = sgd.PopUnsignedInt();
    }
    groups_.resize(sgd.PopVarSize());
    for(Group& group : groups_)
    {
        group.building = helpers::popEnum<BuildingType>(sgd);
        group.sources = popMask(sgd);
        group.capacity = sgd.PopUnsignedInt();
    }
    settings_.resize(sgd.PopVarSize());
    for(InputSetting& setting : settings_)
    {
        setting.good = helpers::popEnum<GoodType>(sgd);
        setting.building = helpers::popEnum<BuildingType>(sgd);
        setting.percent = std::min(sgd.PopUnsignedChar(), MAX_PERCENT);
    }
    for(const auto good : helpers::enumRange<GoodType>())
    {
        left_[good] = sgd.PopUnsignedInt();
        costs_[good] = sgd.PopSignedInt();
        bids_[good].resize(sgd.PopVarSize());
        for(InputPlan::Bid& bid : bids_[good])
        {
            bid.worth = sgd.PopUnsignedInt();
            bid.amount = sgd.PopUnsignedInt();
        }
    }
}

} // namespace civ

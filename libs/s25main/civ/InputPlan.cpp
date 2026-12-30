// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "civ/InputPlan.h"
#include "RTTR_Assert.h"
#include "civ/WareValues.h"
#include "helpers/containerUtils.h"
#include <algorithm>

namespace civ {

namespace {
    /// Durchgänge, jeder mit halb so großen Portionen wie der davor
    constexpr unsigned NUM_PASSES = 3;
    /// Portion eines Abnehmers: ein Achtel der Arbeitszeit seines Typs, höchstens die Schritte für ein Drittel des
    /// Bedarfs an seinem Produkt, mindestens ein Viertelschritt
    constexpr int64_t PORTIONS_PER_CAPACITY = 8, PORTIONS_PER_DEMAND = 3, MIN_PORTION = 25, MIN_HALVED_PORTION = 5;
    /// Höchstens so viele Portionen je Abnehmer und Durchgang
    constexpr unsigned MAX_ROUNDS_PER_CONSUMER = 12;
    /// Ohne Bedarf ist ein Stück noch ein Zehntel seines Grundwerts wert (MIN_SCARCITY)
    constexpr int64_t MIN_SHARE = MIN_SCARCITY, MAX_SHARE = MAX_SCARCITY, SHARE_UNIT = SCARCITY_UNIT;
    /// Gebote für freie Arbeitszeit: so viele Stufen, jede ein Viertel des Bedarfs am Produkt
    constexpr unsigned NUM_BID_STEPS = 8, BID_STEPS_PER_DEMAND = 4;

    int64_t divUp(const int64_t value, const int64_t divisor)
    {
        return (value + divisor - 1) / divisor;
    }
} // namespace

void InputPlan::Prepare()
{
    const auto numConsumers = static_cast<unsigned>(consumers.size());
    const auto numResources = static_cast<unsigned>(resources.size());
    const auto numProducts = static_cast<unsigned>(products.size());
    entries_.clear();
    slots_.clear();
    firstSlot_.clear();
    entriesOf_.assign(numResources, {});
    dependentsOf_.assign(numProducts, {});
    numRounds_ = 0;
    // Flache Listen. Die Arbeitszeit ist der letzte Platz jedes Abnehmers
    for(unsigned c = 0; c < numConsumers; ++c)
    {
        firstSlot_.push_back(static_cast<unsigned>(slots_.size()));
        const auto addSlot = [&](const Slot& slot) {
            FlatSlot flat;
            flat.consumer = c;
            flat.begin = static_cast<unsigned>(entries_.size());
            for(const Alternative& alternative : slot)
            {
                RTTR_Assert(alternative.amount > 0);
                Entry entry;
                entry.resource = alternative.resource;
                entry.slot = static_cast<unsigned>(slots_.size());
                entry.consumer = c;
                entry.amount = alternative.amount;
                entriesOf_[entry.resource].push_back(static_cast<unsigned>(entries_.size()));
                entries_.push_back(entry);
            }
            flat.end = static_cast<unsigned>(entries_.size());
            slots_.push_back(flat);
        };
        for(const Slot& slot : consumers[c].slots)
            addSlot(slot);
        addSlot({Alternative{consumers[c].workTime, 100}});
    }
    firstSlot_.push_back(static_cast<unsigned>(slots_.size()));

    // Wer macht dasselbe Produkt oder eins, das denselben Bedarf deckt?
    std::vector<std::vector<unsigned>> makers(numProducts), makersForDemand(demands.size());
    for(unsigned c = 0; c < numConsumers; ++c)
    {
        for(const Output& output : consumers[c].outputs)
        {
            if(!helpers::contains(makers[output.product], c))
                makers[output.product].push_back(c);
            for(const unsigned demand : products[output.product].demands)
            {
                if(!helpers::contains(makersForDemand[demand], c))
                    makersForDemand[demand].push_back(c);
            }
        }
    }
    bidSums_.assign(numProducts, {});
    have_.clear();
    for(unsigned p = 0; p < numProducts; ++p)
    {
        have_.push_back(products[p].have);
        int64_t sum = 0;
        for(const Bid& bid : products[p].bids)
        {
            sum += bid.amount;
            bidSums_[p].push_back(sum);
        }
        std::vector<unsigned>& dependents = dependentsOf_[p];
        dependents = makers[p];
        for(const unsigned demand : products[p].demands)
        {
            for(const unsigned c : makersForDemand[demand])
            {
                if(!helpers::contains(dependents, c))
                    dependents.push_back(c);
            }
        }
    }
    demandHave_.clear();
    for(const Demand& demand : demands)
        demandHave_.push_back(demand.have);

    left_.clear();
    for(const Resource& resource : resources)
        left_.push_back(std::max<int64_t>(0, resource.supply));
    steps_.assign(numConsumers, 0);
    portion_.clear();
    threshold_.assign(numResources, INT64_MAX);
    for(unsigned c = 0; c < numConsumers; ++c)
    {
        const int64_t capacity = left_[consumers[c].workTime];
        const int64_t ofDemand = std::max(MIN_PORTION, GetDemandInSteps(c) / PORTIONS_PER_DEMAND);
        portion_.push_back(std::max<int64_t>(1, std::min(divUp(capacity, PORTIONS_PER_CAPACITY), ofDemand)));
        for(unsigned s = firstSlot_[c]; s < firstSlot_[c + 1u]; ++s)
        {
            for(unsigned e = slots_[s].begin; e < slots_[s].end; ++e)
            {
                int64_t& threshold = threshold_[entries_[e].resource];
                threshold = std::min(threshold, std::max<int64_t>(1, portion_[c] * entries_[e].amount / 1000));
            }
        }
    }
    nextWorth_.assign(numConsumers, 0);
    lastWorth_.assign(numConsumers, 0);
    blocked_.assign(numConsumers, 0);
    for(unsigned level = 0; level <= NUM_LEVELS; ++level)
        prices_[level].assign(numResources, Price());
    MarkAll();
}

void InputPlan::MarkAll()
{
    worthDirty_.assign(consumers.size(), 1);
    for(unsigned level = 0; level <= NUM_LEVELS; ++level)
    {
        priceDirty_[level].assign(resources.size(), 1);
        slotDirty_[level].assign(slots_.size(), 1);
    }
}

void InputPlan::MarkConsumer(const unsigned consumer)
{
    worthDirty_[consumer] = 1;
    for(unsigned s = firstSlot_[consumer]; s < firstSlot_[consumer + 1u]; ++s)
    {
        for(unsigned e = slots_[s].begin; e < slots_[s].end; ++e)
        {
            for(unsigned level = 1; level <= NUM_LEVELS; ++level)
                priceDirty_[level][entries_[e].resource] = 1;
        }
    }
}

int64_t InputPlan::GetProductWorth(const unsigned product, const int64_t more) const
{
    const Product& desc = products[product];
    if(desc.fixedWorth)
        return *desc.fixedWorth;
    if(desc.isIntermediate)
    {
        // Das Stück, das zuletzt dazukommt, bekommt das Gebot an seiner Stelle
        const std::vector<int64_t>& sums = bidSums_[product];
        const int64_t pieces = std::max<int64_t>(1, have_[product] + more);
        const auto it = std::lower_bound(sums.begin(), sums.end(), pieces);
        return it == sums.end() ? desc.base * MIN_SHARE / SHARE_UNIT :
                                  desc.bids[static_cast<std::size_t>(it - sums.begin())].worth;
    }
    int64_t share = MIN_SHARE;
    for(const unsigned d : desc.demands)
    {
        if(demands[d].demand <= 0)
            continue;
        const int64_t pieces = std::max<int64_t>(1, demandHave_[d] + more);
        share = std::max(share, std::min(MAX_SHARE, demands[d].demand * SHARE_UNIT / pieces));
    }
    return desc.base * share / SHARE_UNIT;
}

int64_t InputPlan::GetStepWorth(const unsigned consumer, const int64_t more) const
{
    int64_t result = 0;
    for(const Output& output : consumers[consumer].outputs)
        result += GetProductWorth(output.product, more * output.amount / 100) * output.amount / 100;
    return result;
}

int64_t InputPlan::GetDemandInSteps(const unsigned consumer) const
{
    int64_t result = 0;
    for(const Output& output : consumers[consumer].outputs)
    {
        const Product& product = products[output.product];
        int64_t demand = 0;
        if(product.fixedWorth)
            return std::max<int64_t>(100, resources[consumers[consumer].workTime].supply);
        if(product.isIntermediate)
            demand = bidSums_[output.product].empty() ? 0 : bidSums_[output.product].back();
        else
        {
            for(const unsigned d : product.demands)
                demand = std::max(demand, demands[d].demand);
        }
        result = std::max(result, demand * 100 / std::max<int64_t>(1, output.amount));
    }
    return result;
}

InputPlan::Price InputPlan::CalcPrice(const unsigned resource, const unsigned level) const
{
    Price best;
    if(IsFree(resource))
    {
        best.cost = resources[resource].restWorth;
        best.how = How::Free;
        return best;
    }
    if(level == 0)
        return best;
    for(const unsigned idx : entriesOf_[resource])
    {
        const Entry& entry = entries_[idx];
        const unsigned consumer = entry.consumer;
        if(entry.steps <= 0 || entry.steps * 10 < portion_[consumer])
            continue;
        const auto consider = [&](const int64_t cost, const How how, const unsigned other) {
            if(best.cost == NONE || cost < best.cost)
            {
                best.cost = cost;
                best.how = how;
                best.entry = idx;
                best.other = other;
            }
        };
        // Tausch: die billigste andere Ware des Platzes
        const Cheapest& cheapest = slots_[entry.slot].cheapest[level - 1u];
        const bool isCheapest = cheapest.entry == idx;
        const int64_t swapCost = isCheapest ? cheapest.secondCost : cheapest.cost;
        if(swapCost != NONE)
            consider(swapCost / entry.amount, How::Swap, isCheapest ? cheapest.second : cheapest.entry);
        // Verzicht: der letzte Schritt ohne den Restwert seiner anderen Eingänge
        int64_t others = 0;
        for(unsigned s = firstSlot_[consumer]; s < firstSlot_[consumer + 1u]; ++s)
        {
            if(s != entry.slot)
                others += slots_[s].restSum;
        }
        others /= std::max<int64_t>(1, steps_[consumer]) * 100;
        consider(std::max<int64_t>(0, lastWorth_[consumer] - others) * 100 / entry.amount, How::Forgo, 0);
    }
    return best;
}

InputPlan::Cheapest InputPlan::CalcCheapest(const FlatSlot& slot, const unsigned level) const
{
    Cheapest result;
    for(unsigned e = slot.begin; e < slot.end; ++e)
    {
        const Price& price = prices_[level][entries_[e].resource];
        if(price.cost == NONE)
            continue;
        const int64_t cost = price.cost * entries_[e].amount;
        if(result.cost == NONE || cost < result.cost)
        {
            result.secondCost = result.cost;
            result.second = result.entry;
            result.cost = cost;
            result.entry = e;
        } else if(result.secondCost == NONE || cost < result.secondCost)
        {
            result.secondCost = cost;
            result.second = e;
        }
    }
    return result;
}

void InputPlan::UpdatePrices()
{
    for(unsigned c = 0; c < consumers.size(); ++c)
    {
        if(!worthDirty_[c])
            continue;
        worthDirty_[c] = 0;
        nextWorth_[c] = GetStepWorth(c, portion_[c]);
        const int64_t last = GetStepWorth(c, -std::min(steps_[c], portion_[c]));
        if(last != lastWorth_[c])
        {
            lastWorth_[c] = last;
            MarkConsumer(c);
            worthDirty_[c] = 0;
        }
    }
    for(unsigned level = 0; level <= NUM_LEVELS; ++level)
    {
        for(unsigned r = 0; r < resources.size(); ++r)
        {
            if(!priceDirty_[level][r])
                continue;
            priceDirty_[level][r] = 0;
            const Price price = CalcPrice(r, level);
            if(price == prices_[level][r])
                continue;
            const bool costChanged = price.cost != prices_[level][r].cost;
            prices_[level][r] = price;
            if(costChanged)
            {
                for(const unsigned idx : entriesOf_[r])
                    slotDirty_[level][entries_[idx].slot] = 1;
            }
        }
        for(unsigned s = 0; s < slots_.size(); ++s)
        {
            if(!slotDirty_[level][s])
                continue;
            slotDirty_[level][s] = 0;
            FlatSlot& slot = slots_[s];
            const Cheapest cheapest = CalcCheapest(slot, level);
            if(!(cheapest != slot.cheapest[level]))
                continue;
            slot.cheapest[level] = cheapest;
            // Die Preise der nächsten Stufe hängen davon ab
            if(level < NUM_LEVELS)
            {
                for(unsigned e = slot.begin; e < slot.end; ++e)
                    priceDirty_[level + 1u][entries_[e].resource] = 1;
            }
        }
    }
}

void InputPlan::AddLeft(const unsigned resource, const int64_t amount)
{
    if(amount == 0)
        return;
    const bool wasFree = IsFree(resource);
    left_[resource] += amount;
    if(IsFree(resource) == wasFree)
        return;
    for(unsigned level = 0; level <= NUM_LEVELS; ++level)
        priceDirty_[level][resource] = 1;
}

void InputPlan::AddSteps(const unsigned entry, const int64_t steps)
{
    if(steps == 0)
        return;
    Entry& own = entries_[entry];
    own.steps += steps;
    slots_[own.slot].restSum += steps * own.amount * resources[own.resource].restWorth;
    MarkConsumer(own.consumer);
}

void InputPlan::ChangeSteps(const unsigned consumer, const int64_t steps)
{
    if(steps == 0)
        return;
    steps_[consumer] += steps;
    for(const Output& output : consumers[consumer].outputs)
    {
        const int64_t pieces = steps * output.amount / 100;
        have_[output.product] += pieces;
        for(const unsigned d : products[output.product].demands)
            demandHave_[d] += pieces;
        for(const unsigned dependent : dependentsOf_[output.product])
            worthDirty_[dependent] = 1;
    }
    MarkConsumer(consumer);
}

int64_t InputPlan::Take(const unsigned resource, const int64_t amount, const unsigned level)
{
    if(amount <= 0)
        return 0;
    if(IsFree(resource))
    {
        const int64_t taken = std::min(amount, left_[resource]);
        AddLeft(resource, -taken);
        return taken;
    }
    const Price price = prices_[level][resource];
    if(level == 0 || price.how == How::None || price.how == How::Free)
        return 0;
    const Entry entry = entries_[price.entry];
    int64_t steps = std::min(entry.steps, divUp(amount * 100, entry.amount));
    if(price.how == How::Swap)
    {
        const Entry other = entries_[price.other];
        const int64_t got = Take(other.resource, divUp(steps * other.amount, 100), level - 1u);
        // Der Tausch kann den Schritt selbst verkleinert haben (Verzicht desselben Abnehmers)
        steps = std::max<int64_t>(0, std::min({steps, got * 100 / other.amount, entries_[price.entry].steps}));
        AddLeft(other.resource, got - std::min(got, divUp(steps * other.amount, 100)));
        AddSteps(price.entry, -steps);
        AddSteps(price.other, steps);
    } else
    {
        const unsigned consumer = entry.consumer;
        steps = std::min({steps, portion_[consumer], steps_[consumer]});
        for(unsigned s = firstSlot_[consumer]; s < firstSlot_[consumer + 1u]; ++s)
        {
            if(s == entry.slot)
            {
                AddSteps(price.entry, -steps);
                continue;
            }
            int64_t rest = steps;
            for(unsigned e = slots_[s].begin; e < slots_[s].end && rest > 0; ++e)
            {
                const int64_t part = std::min(rest, entries_[e].steps);
                AddSteps(e, -part);
                AddLeft(entries_[e].resource, part * entries_[e].amount / 100);
                rest -= part;
            }
        }
        ChangeSteps(consumer, -steps);
    }
    const int64_t freed = steps * entry.amount / 100;
    if(freed > amount)
        AddLeft(resource, freed - amount);
    return std::min(freed, amount);
}

bool InputPlan::GivePortion(const bool onlyLeft)
{
    const unsigned level = onlyLeft ? 0u : NUM_LEVELS;
    int64_t bestGain = 0;
    int best = -1;
    for(unsigned c = 0; c < consumers.size(); ++c)
    {
        if(blocked_[c])
            continue;
        int64_t worth = nextWorth_[c];
        bool possible = true;
        for(unsigned s = firstSlot_[c]; s < firstSlot_[c + 1u] && possible; ++s)
        {
            const int64_t cost = slots_[s].cheapest[level].cost;
            possible = cost != NONE;
            if(!onlyLeft)
                worth -= cost / 100;
        }
        const int64_t gain = worth * portion_[c];
        // Gleich viel Gewinn: Wer für seine Arbeitszeit weniger hat, kommt zuerst dran. Sonst bekäme immer der erste
        // alles, bis die Runden zu Ende sind
        const auto hasLess = [&](const unsigned lhs, const unsigned rhs) {
            return steps_[lhs] * resources[consumers[rhs].workTime].supply
                   < steps_[rhs] * resources[consumers[lhs].workTime].supply;
        };
        if(possible && gain > 0 && (gain > bestGain || (gain == bestGain && hasLess(c, static_cast<unsigned>(best)))))
        {
            bestGain = gain;
            best = static_cast<int>(c);
        }
    }
    if(best < 0)
        return false;
    const auto consumer = static_cast<unsigned>(best);
    // Erst alle Waren beschaffen, dann so viele Schritte, wie von jeder reichen
    int64_t steps = portion_[consumer];
    std::vector<std::pair<unsigned, int64_t>> got;
    for(unsigned s = firstSlot_[consumer]; s < firstSlot_[consumer + 1u]; ++s)
    {
        const unsigned e = slots_[s].cheapest[level].entry;
        const int64_t amount = Take(entries_[e].resource, divUp(portion_[consumer] * entries_[e].amount, 100), level);
        got.emplace_back(e, amount);
        steps = std::min(steps, amount * 100 / entries_[e].amount);
    }
    for(const auto& [e, amount] : got)
    {
        AddLeft(entries_[e].resource, amount - std::min(amount, divUp(steps * entries_[e].amount, 100)));
        AddSteps(e, steps);
    }
    if(steps <= 0)
        blocked_[consumer] = 1;
    else
        ChangeSteps(consumer, steps);
    return true;
}

bool InputPlan::SwapForLeft()
{
    int64_t bestGain = 0;
    unsigned from = 0, to = 0;
    for(const FlatSlot& slot : slots_)
    {
        const Cheapest& cheapest = slot.cheapest[0];
        if(cheapest.cost == NONE)
            continue;
        for(unsigned e = slot.begin; e < slot.end; ++e)
        {
            const int64_t price = prices_[NUM_LEVELS][entries_[e].resource].cost;
            if(e == cheapest.entry || entries_[e].steps <= 0 || price == NONE)
                continue;
            const int64_t gain = (price * entries_[e].amount - cheapest.cost) / entries_[cheapest.entry].amount;
            if(gain > bestGain)
            {
                bestGain = gain;
                from = e;
                to = cheapest.entry;
            }
        }
    }
    if(bestGain <= 0)
        return false;
    const int64_t amount = left_[entries_[to].resource];
    const int64_t steps = std::min(entries_[from].steps, amount * 100 / entries_[to].amount);
    if(steps <= 0)
        return false;
    AddLeft(entries_[to].resource, -std::min(amount, divUp(steps * entries_[to].amount, 100)));
    AddLeft(entries_[from].resource, steps * entries_[from].amount / 100);
    AddSteps(to, steps);
    AddSteps(from, -steps);
    return true;
}

void InputPlan::Compute()
{
    Prepare();
    const auto maxRounds = MAX_ROUNDS_PER_CONSUMER * static_cast<unsigned>(consumers.size());
    const auto run = [&](const bool onlyLeft) {
        blocked_.assign(consumers.size(), 0);
        for(unsigned i = 0; i < maxRounds; ++i)
        {
            UpdatePrices();
            if(!GivePortion(onlyLeft))
                break;
            ++numRounds_;
        }
    };
    for(unsigned pass = 0; pass < NUM_PASSES; ++pass)
    {
        if(pass > 0)
        {
            for(int64_t& portion : portion_)
                portion = std::max(MIN_HALVED_PORTION, portion / 2);
            for(int64_t& threshold : threshold_)
                threshold = std::max<int64_t>(1, threshold / 2);
            MarkAll();
        }
        run(false);
    }
    // Rest: Was sonst niemand will, geht ohne Preis an Abnehmer mit freier Arbeitszeit. So steht kein Gebäude still,
    // solange es brauchbare Waren gibt (anhalten darf nur die Gesamtverteilung)
    // Der Bedarf begrenzt die Portionen hier nicht: Für ein Produkt, das niemand braucht, wären sie so klein, dass die
    // Runden nicht reichen
    const std::vector<int64_t> smallPortions = portion_;
    for(unsigned c = 0; c < consumers.size(); ++c)
        portion_[c] = std::max<int64_t>(1, divUp(resources[consumers[c].workTime].supply, PORTIONS_PER_CAPACITY));
    MarkAll();
    run(true);
    portion_ = smallPortions;
    MarkAll();
    for(unsigned i = 0; i < maxRounds; ++i)
    {
        UpdatePrices();
        if(!SwapForLeft())
            break;
    }
}

int64_t InputPlan::GetStepsWith(const unsigned consumer, const unsigned slot, const unsigned alternative) const
{
    return entries_[slots_[firstSlot_[consumer] + slot].begin + alternative].steps;
}

int64_t InputPlan::GetAmountWith(const unsigned consumer, const unsigned slot, const unsigned alternative) const
{
    const Entry& entry = entries_[slots_[firstSlot_[consumer] + slot].begin + alternative];
    return entry.steps * entry.amount / 100;
}

std::optional<int64_t> InputPlan::GetCost(const unsigned resource) const
{
    const Price& price = prices_[NUM_LEVELS][resource];
    return price.cost == NONE ? std::nullopt : std::make_optional(price.cost);
}

int64_t InputPlan::GetOtherCosts(const unsigned slot) const
{
    const unsigned consumer = slots_[slot].consumer;
    int64_t result = 0;
    // Ohne die Arbeitszeit (der letzte Platz)
    for(unsigned s = firstSlot_[consumer]; s + 1u < firstSlot_[consumer + 1u]; ++s)
    {
        if(s != slot)
            result += std::max<int64_t>(0, slots_[s].cheapest[NUM_LEVELS].cost) / 100;
    }
    return result;
}

int64_t InputPlan::GetWorthFor(const unsigned consumer, const unsigned slot, const unsigned alternative) const
{
    const unsigned s = firstSlot_[consumer] + slot;
    const unsigned e = slots_[s].begin + alternative;
    const int64_t worth =
      std::max<int64_t>(0, GetStepWorth(consumer, -std::min<int64_t>(steps_[consumer], 100)) - GetOtherCosts(s));
    const Cheapest& cheapest = slots_[s].cheapest[NUM_LEVELS];
    const int64_t other = cheapest.entry == e ? cheapest.secondCost : cheapest.cost;
    return (other == NONE ? worth : std::min(worth, other / 100)) * 100 / entries_[e].amount;
}

std::vector<std::vector<InputPlan::Bid>> InputPlan::CalcBids() const
{
    // Freie Arbeitszeit: je Typ die wertvollsten weiteren Schritte aller seiner Gruppen, bis sie aufgebraucht ist
    struct MoreSteps
    {
        int64_t worth, steps;
        unsigned consumer;
    };
    std::vector<std::vector<MoreSteps>> ofType(resources.size());
    for(unsigned c = 0; c < consumers.size(); ++c)
    {
        const int64_t demand = std::max<int64_t>(BID_STEPS_PER_DEMAND, GetDemandInSteps(c));
        int64_t before = 0;
        for(unsigned i = 1; i <= NUM_BID_STEPS; ++i)
        {
            const int64_t steps = demand * i / BID_STEPS_PER_DEMAND;
            ofType[consumers[c].workTime].push_back({GetStepWorth(c, steps), steps - before, c});
            before = steps;
        }
    }
    std::vector<std::vector<Bid>> more(consumers.size());
    for(unsigned r = 0; r < resources.size(); ++r)
    {
        std::vector<MoreSteps>& list = ofType[r];
        std::stable_sort(list.begin(), list.end(),
                         [](const MoreSteps& lhs, const MoreSteps& rhs) { return lhs.worth > rhs.worth; });
        int64_t left = left_[r];
        for(const MoreSteps& entry : list)
        {
            if(left <= 0)
                break;
            const int64_t steps = std::min(left, entry.steps);
            more[entry.consumer].push_back({entry.worth, steps});
            left -= steps;
        }
    }

    std::vector<std::vector<Bid>> result(resources.size());
    for(unsigned c = 0; c < consumers.size(); ++c)
    {
        for(unsigned s = firstSlot_[c]; s + 1u < firstSlot_[c + 1u]; ++s)
        {
            const FlatSlot& slot = slots_[s];
            const int64_t others = GetOtherCosts(s);
            const Cheapest& cheapest = slot.cheapest[NUM_LEVELS];
            for(unsigned e = slot.begin; e < slot.end; ++e)
            {
                const Entry& entry = entries_[e];
                if(!resources[entry.resource].wantsBids)
                    continue;
                const auto bid = [&](const int64_t worth, const int64_t steps) {
                    const Bid piece{worth * 100 / entry.amount, steps * entry.amount / 100};
                    if(piece.worth > 0 && piece.amount > 0)
                        result[entry.resource].push_back(piece);
                };
                const int64_t otherCost = cheapest.entry == e ? cheapest.secondCost : cheapest.cost;
                const auto limit = [&](const int64_t worth) {
                    const int64_t own = std::max<int64_t>(0, worth - others);
                    return otherCost == NONE ? own : std::min(own, otherCost / 100);
                };
                // Schritte mit einer anderen Ware: Diese würde frei
                for(unsigned o = slot.begin; o < slot.end; ++o)
                {
                    const int64_t cost = prices_[NUM_LEVELS][entries_[o].resource].cost;
                    if(o != e && entries_[o].steps > 0 && cost != NONE)
                        bid(cost * entries_[o].amount / 100, entries_[o].steps);
                }
                // Schritte mit dieser Ware
                if(entry.steps > 0)
                    bid(limit(GetStepWorth(c, -std::min<int64_t>(steps_[c], 100))), entry.steps);
                for(const Bid& free : more[c])
                    bid(limit(free.worth), free.amount);
            }
        }
    }
    for(std::vector<Bid>& bids : result)
        bids = SortBids(std::move(bids));
    return result;
}

std::vector<InputPlan::Bid> InputPlan::SortBids(std::vector<Bid> bids)
{
    std::stable_sort(bids.begin(), bids.end(), [](const Bid& lhs, const Bid& rhs) { return lhs.worth > rhs.worth; });
    int64_t total = 0;
    for(const Bid& bid : bids)
        total += bid.amount;
    // Gleich hohe zusammen, zu viele auch: So viele Stück kommen dann in eins, mit ihrem Mittel
    const int64_t bucket = bids.size() > MAX_BIDS ? divUp(total, MAX_BIDS - 1u) : 0;
    std::vector<Bid> result;
    int64_t sum = 0;
    for(const Bid& bid : bids)
    {
        if(result.empty() || (result.back().worth != bid.worth && result.back().amount + bid.amount > bucket))
        {
            result.push_back(bid);
            sum = bid.worth * bid.amount;
            continue;
        }
        sum += bid.worth * bid.amount;
        result.back().amount += bid.amount;
        result.back().worth = sum / result.back().amount;
    }
    return result;
}

} // namespace civ

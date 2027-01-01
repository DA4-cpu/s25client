// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofPorter.h"
#include "EventManager.h"
#include "FindWhConditions.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "buildings/PorterCrew.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "helpers/EnumArray.h"
#include "helpers/containerUtils.h"
#include "helpers/pointerContainerUtils.h"
#include "helpers/serializeEnums.h"
#include "nofVillager.h"
#include "ogl/glSmartBitmap.h"
#include "pathfinding/RoadPathFinder.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include "gameData/JobConsts.h"
#include <algorithm>

namespace {
/// Zeitraum der Messung, wie viel ein Träger unterwegs ist (10 Minuten)
constexpr unsigned MEASURE_GFS = 12000;
} // namespace

nofPorter::nofPorter(const MapPoint pos, const unsigned char player, noBaseBuilding& workplace)
    : noFigure(Job::Porter, pos, player), state_(State::FigureWork), workplace_(&workplace), isCraftsman_(false),
      target_(MapPoint::Invalid()), measureSince_(GetEvMgr().GetCurrentGF())
{
    // Nicht über den Konstruktor von noFigure mit Ziel: Ein Lager als Ziel hieße dort, dass er in das Lager einzieht
    fs = FigureState::GotToGoal;
    goal_ = &workplace;
}

nofPorter::nofPorter(const Job job, nobUsual& workplace)
    : noFigure(job, workplace.GetPos(), workplace.GetPlayer()), state_(State::Inside), workplace_(&workplace),
      isCraftsman_(true), target_(MapPoint::Invalid()), measureSince_(GetEvMgr().GetCurrentGF())
{}

nofPorter::~nofPorter() = default;

void nofPorter::Destroy()
{
    RTTR_Assert(!workplace_);
    RTTR_Assert(planned_.empty());
    RTTR_Assert(cargo_.empty());
    noFigure::Destroy();
}

void nofPorter::Serialize(SerializedGameData& sgd) const
{
    noFigure::Serialize(sgd);
    sgd.PushEnum<uint8_t>(state_);
    sgd.PushObject(workplace_);
    sgd.PushBool(isCraftsman_);
    sgd.PushBool(replan_);
    sgd.PushObjectContainer(planned_, true);
    sgd.PushObjectContainer(cargo_, true);
    helpers::pushContainer(sgd, route_);
    sgd.PushUnsignedInt(routePos_);
    helpers::pushPoint(sgd, target_);
    sgd.PushUnsignedInt(networkVersion_);
    sgd.PushBool(gear_.ware != GoodType::Nothing);
    if(gear_.ware != GoodType::Nothing)
    {
        helpers::pushEnum<uint16_t>(sgd, gear_.ware);
        sgd.PushUnsignedInt(gear_.nodesLeft);
        sgd.PushUnsignedInt(gear_.fuelNodes);
        sgd.PushUnsignedChar(gear_.mode);
    }
    sgd.PushUnsignedInt(tripStart_);
    sgd.PushUnsignedInt(measureSince_);
    sgd.PushUnsignedInt(busyGFs_);
}

nofPorter::nofPorter(SerializedGameData& sgd, const unsigned obj_id)
    : noFigure(sgd, obj_id), state_(sgd.Pop<State>()), workplace_(sgd.PopObject<noBaseBuilding>()),
      isCraftsman_(sgd.PopBool()), replan_(sgd.PopBool())
{
    sgd.PopObjectContainer(planned_, GO_Type::Ware);
    sgd.PopObjectContainer(cargo_, GO_Type::Ware);
    helpers::popContainer(sgd, route_);
    routePos_ = sgd.PopUnsignedInt();
    target_ = sgd.PopMapPoint();
    networkVersion_ = sgd.PopUnsignedInt();
    if(sgd.PopBool())
    {
        gear_.ware = helpers::popEnum<GoodType>(sgd);
        gear_.nodesLeft = sgd.PopUnsignedInt();
        gear_.fuelNodes = sgd.PopUnsignedInt();
        gear_.mode = sgd.PopUnsignedChar();
    }
    tripStart_ = sgd.PopUnsignedInt();
    measureSince_ = sgd.PopUnsignedInt();
    busyGFs_ = sgd.PopUnsignedInt();
}

void nofPorter::Draw(DrawPoint drawPt)
{
    // Im Gebäude ist er nicht zu sehen
    if((IsInside() || state_ == State::OnBreak) && fs == FigureState::Job)
        return;
    const civ::TransportGear* gear = civ::getActiveContent().GetTransportGear(gear_.ware);
    if(gear && gear->isDonkey)
    {
        DrawWithDonkey(drawPt);
        return;
    }
    if(!cargo_.empty())
        DrawWalkingCarrier(drawPt, cargo_.front()->type, false);
    else if(isCraftsman_)
        DrawWalking(drawPt);
    else
        DrawWalkingCarrier(drawPt, std::nullopt, false);
}

void nofPorter::DrawWithDonkey(DrawPoint drawPt)
{
    // Er führt den Packesel am Strick und geht eine Viertel Knotenlänge vor ihm. Wer weiter unten steht, verdeckt den
    // anderen
    static const helpers::EnumArray<DrawPoint, Direction> AHEAD = {
      {{-14, 0}, {-7, -7}, {7, -7}, {14, 0}, {7, 7}, {-7, 7}}};
    const Direction dir = GetCurMoveDir();
    const auto drawPerson = [&]() {
        if(isCraftsman_)
            DrawWalking(drawPt + AHEAD[dir]);
        else
            DrawWalkingCarrier(drawPt + AHEAD[dir], std::nullopt, false);
    };
    const bool isPersonBehind = AHEAD[dir].y < 0;
    if(isPersonBehind)
        drawPerson();
    const unsigned frame = CalcWalkAnimationFrame();
    // Wartet er an einem Knoten, steht auch der Esel
    const DrawPoint donkeyPt = InterpolateWalkDrawPos(drawPt);
    const civ::TransportGear* gear = civ::getActiveContent().GetTransportGear(gear_.ware);
    LOADER.getDonkeySprite(dir, frame).draw(donkeyPt, 0xFF000000u | (gear ? gear->tint : 0xFFFFFFu));
    if(!cargo_.empty())
        LOADER.GetWareDonkeyTex(cargo_.front()->type)->DrawFull(donkeyPt + WARE_POS_DONKEY[dir][frame]);
    if(!isPersonBehind)
        drawPerson();
}

std::vector<GoodType> nofPorter::ReleaseTools()
{
    std::vector<GoodType> result = noFigure::ReleaseTools();
    const civ::TransportGear* info = civ::getActiveContent().GetTransportGear(gear_.ware);
    if(info && gear_.nodesLeft * 2u >= info->durability)
        result.push_back(gear_.ware);
    gear_ = GearItem();
    return result;
}

bool nofPorter::HasToolsToReturn() const
{
    const civ::TransportGear* info = civ::getActiveContent().GetTransportGear(gear_.ware);
    return noFigure::HasToolsToReturn() || (info && gear_.nodesLeft * 2u >= info->durability);
}

PorterCrew* nofPorter::GetCrew() const
{
    return workplace_ ? workplace_->GetPorterCrew() : nullptr;
}

civ::Haulage::TripStatistic& nofPorter::GetStatistic() const
{
    using civ::Carrier;
    const Carrier carrier = isCraftsman_                                                          ? Carrier::Craftsman :
                            workplace_ && nobBaseWarehouse::isStorehouseGOT(workplace_->GetGOT()) ? Carrier::Warehouse :
                                                                                                    Carrier::Building;
    return world->GetPlayer(player).GetHaulage().GetTripStatistic(carrier);
}

unsigned nofPorter::GetCapacity() const
{
    const civ::Content& content = civ::getActiveContent();
    return content.GetTransport().capacity + (content.GetTransportGear(gear_.ware) ? gear_.GetMode().capacity : 0u);
}

unsigned nofPorter::GetWalkGFs() const
{
    // Unterwegs bestimmt das Transportmittel das Tempo. Beispiel: Ein Ochse mit Wagen (70 %) braucht 29 statt 20 GF je
    // Knoten, ein Packpferd (150 %) 13
    const unsigned normal = noFigure::GetWalkGFs();
    if(state_ != State::OnTrip || !civ::getActiveContent().GetTransportGear(gear_.ware))
        return normal;
    const unsigned speed = gear_.GetMode().speed;
    return std::max(1u, (normal * 100u + speed / 2u) / speed);
}

unsigned nofPorter::GetMaxCapacity() const
{
    const PorterCrew* crew = GetCrew();
    return std::max(GetCapacity(),
                    civ::getActiveContent().GetTransport().capacity + (crew ? crew->GetBestFreeGear() : 0u));
}

std::optional<unsigned> nofPorter::GetMissingCapacity(const GoodType additional, const bool isOwnGear,
                                                      const unsigned heldVolume) const
{
    const civ::Content& content = civ::getActiveContent();
    const PorterCrew* crew = GetCrew();
    unsigned volume = heldVolume, numWares = 0;
    bool walks = false;
    // Holt er ein Transportmittel für sein Gebäude, trägt er die anderen Waren schon darin nach Hause. Das beste zählt:
    // Es nimmt keinen Platz weg und erhöht die Tragkraft
    unsigned fetched = 0;
    const auto add = [&](const GoodType good, const bool isGear) {
        volume += content.GetVolume(good);
        ++numWares;
        if(isGear)
        {
            // Auch ein Esel für sein Gebäude trägt auf dem Heimweg schon. Ein Ochse noch nicht: Sein Wagen fehlt
            const civ::TransportGear* gear = content.GetTransportGear(good);
            if(gear)
            {
                const civ::GearMode& mode = gear->modes.front();
                fetched = std::max(fetched, (mode.pulls ? 0u : mode.capacity) + content.GetVolume(good));
            }
        } else
            walks |= content.IsWalking(good);
    };
    for(const Ware* ware : planned_)
        add(ware->type, crew && crew->IsOrderedGear(*ware));
    if(additional != GoodType::Nothing)
        add(additional, isOwnGear);
    if(walks)
        return numWares == 1u && heldVolume == 0u ? std::optional<unsigned>(0u) : std::nullopt;
    const unsigned hands = content.GetTransport().capacity;
    return volume <= hands + fetched ? 0u : volume - hands;
}

bool nofPorter::CanTake(const GoodType good, const bool isOwnGear, const unsigned heldVolume) const
{
    if(!IsInside())
        return false;
    const std::optional<unsigned> missing = GetMissingCapacity(good, isOwnGear, heldVolume);
    return missing && civ::getActiveContent().GetTransport().capacity + *missing <= GetMaxCapacity();
}

bool nofPorter::LacksGearFor(const GoodType good, const std::vector<GoodType>& gears) const
{
    const PorterCrew* crew = GetCrew();
    if(!crew || gear_.ware != GoodType::Nothing || crew->GetBestFreeGear() > 0)
        return false;
    const std::optional<unsigned> missing = GetMissingCapacity(good, false);
    const civ::Content& content = civ::getActiveContent();
    return missing && *missing > 0 && helpers::contains_if(gears, [&](const GoodType gear) {
               return content.GetTransportGear(gear)->GetCapacity() >= *missing;
           });
}

void nofPorter::ChangeGear(const unsigned minCapacity)
{
    PorterCrew* crew = GetCrew();
    if(!crew)
        return;
    if(gear_.ware != GoodType::Nothing)
    {
        crew->PutGear(gear_);
        // Auf dem Weg kaputtgegangen
        if(auto* building = dynamic_cast<nobUsual*>(workplace_); building && gear_.nodesLeft == 0)
            building->CountWare(WorkTimeMeasure::WareFlow::Used, gear_.ware);
    }
    gear_ = minCapacity > 0 ? crew->TakeGear(minCapacity) : GearItem();
}

void nofPorter::PrepareFor(const unsigned volume)
{
    const unsigned hands = civ::getActiveContent().GetTransport().capacity;
    if(volume > GetCapacity())
        ChangeGear(volume - hands);
}

void nofPorter::AddBusyTime(const unsigned gfs)
{
    const unsigned now = GetEvMgr().GetCurrentGF();
    busyGFs_ += gfs;
    if(now - measureSince_ > MEASURE_GFS)
    {
        // Ältere Zeiten zählen nur noch zur Hälfte
        const unsigned length = now - measureSince_;
        busyGFs_ = static_cast<unsigned>(static_cast<uint64_t>(busyGFs_) * (MEASURE_GFS / 2) / length);
        measureSince_ = now - MEASURE_GFS / 2;
    }
}

unsigned nofPorter::GetBusyPercent() const
{
    const unsigned now = GetEvMgr().GetCurrentGF();
    const unsigned busy = busyGFs_ + (state_ == State::OnTrip ? now - tripStart_ : 0u);
    const unsigned length = std::max(1u, now - measureSince_);
    return std::min<unsigned>(100u, static_cast<unsigned>(static_cast<uint64_t>(busy) * 100u / length));
}

bool nofPorter::IsMeasured() const
{
    return GetEvMgr().GetCurrentGF() - measureSince_ >= MEASURE_GFS / 2;
}

noRoadNode& nofPorter::GetCurrentNode() const
{
    auto* node = world->GetSpecObj<noRoadNode>(pos);
    RTTR_Assert(node);
    return *node;
}

void nofPorter::StartInside()
{
    fs = FigureState::Job;
    goal_ = nullptr;
    cur_rs = nullptr;
    state_ = State::Inside;
}

void nofPorter::GoalReached()
{
    // Er ist an seinem neuen Arbeitsplatz angekommen
    state_ = State::Inside;
    measureSince_ = GetEvMgr().GetCurrentGF();
    busyGFs_ = 0;
    if(auto* building = dynamic_cast<nobUsual*>(workplace_))
        building->PorterArrived();
}

void nofPorter::Assign(Ware& ware)
{
    RTTR_Assert(IsInside());
    RTTR_Assert(!ware.GetHauler());
    // Das Transportmittel für sein Gebäude holt er zuerst, dann hat er es für die anderen Waren schon
    const PorterCrew* crew = GetCrew();
    planned_.insert(crew && crew->IsOrderedGear(ware) ? planned_.begin() : planned_.end(), &ware);
    ware.SetHauler(this);
    ChangeGear(GetMissingCapacity(GoodType::Nothing, false).value_or(0u));
    if(state_ == State::Inside)
    {
        state_ = State::Starting;
        current_ev = GetEvMgr().AddEvent(this, 1, 1);
    }
}

void nofPorter::PlanBefore(const std::vector<Ware*>& wares)
{
    for(Ware* ware : wares)
        ware->SetHauler(this);
    planned_.insert(planned_.begin(), wares.begin(), wares.end());
}

void nofPorter::PlanRemoved(const Ware& ware)
{
    helpers::erase_if(planned_, [&ware](const Ware* entry) { return entry == &ware; });
    replan_ = true;
}

void nofPorter::HandleDerivedEvent(const unsigned /*id*/)
{
    current_ev = nullptr;
    RTTR_Assert(state_ == State::Starting);
    // Was in seine Ladung noch passt, nimmt er für sein Gebäude mit
    if(auto* building = dynamic_cast<nobUsual*>(workplace_); building && !planned_.empty())
        building->FillTrip();
    tripStart_ = GetEvMgr().GetCurrentGF();
    state_ = State::OnTrip;
    if(!planned_.empty())
        civ::Haulage::TakeOwnProducts(*this);
    civ::Haulage::TripStatistic& statistic = GetStatistic();
    ++statistic.trips;
    if(gear_.ware != GoodType::Nothing)
        ++statistic.tripsWithGear;
    ChooseNextStop();
}

void nofPorter::Walked()
{
    RTTR_Assert(cur_rs);
    ++GetStatistic().nodes;
    // Jeder Knoten nutzt sein Transportmittel ab. Ist es unterwegs am Ende, geht er damit noch nach Hause (TripDone)
    if(gear_.nodesLeft > 0)
        --gear_.nodesLeft;
    if(gear_.fuelNodes > 0)
        --gear_.fuelNodes;
    if(rs_pos < cur_rs->GetLength())
    {
        StartWalking(cur_rs->GetDir(rs_dir, rs_pos));
        return;
    }
    cur_rs = nullptr;
    rs_pos = 0;
    GoOn();
}

void nofPorter::GoOn()
{
    if(pos == target_ && !replan_)
        ArrivedAtStop();
    else if(replan_ || routePos_ >= route_.size()
            || networkVersion_ != world->GetPlayer(player).GetHaulage().GetNetworkVersion())
        ChooseNextStop();
    else
        StartOnRoad(GetCurrentNode(), route_[routePos_++]);
}

void nofPorter::StartOnRoad(noRoadNode& node, const Direction dir)
{
    cur_rs = node.GetRoute(dir);
    RTTR_Assert(cur_rs);
    rs_pos = 0;
    rs_dir = &node != cur_rs->GetF1();
    // Die Waren sind unterwegs zum nächsten Knoten
    noRoadNode* next = rs_dir ? cur_rs->GetF1() : cur_rs->GetF2();
    for(auto& ware : cargo_)
        ware->Carry(next);
    StartWalking(dir);
}

void nofPorter::DropWare(std::unique_ptr<Ware> ware, noRoadNode& here)
{
    ware->SetHauler(nullptr);
    ware->NotifyGoalAboutLostWare();
    if(here.GetGOT() == GO_Type::Flag && static_cast<noFlag&>(here).HasSpaceForWare())
    {
        ware->WaitAtFlag(static_cast<noFlag*>(&here));
        here.AddWare(std::move(ware));
    } else
    {
        ware->WareLost(player);
        ware->Destroy();
    }
}

void nofPorter::FindGoalsForCargo(noRoadNode& here)
{
    GamePlayer& owner = world->GetPlayer(player);
    std::vector<std::unique_ptr<Ware>> toDrop;
    for(auto it = cargo_.begin(); it != cargo_.end();)
    {
        if(!(*it)->GetGoal())
        {
            if(nobBaseWarehouse* wh = owner.GetHaulage().FindWarehouseForWare(owner, here, (*it)->type))
                (*it)->SetGoal(wh);
            else
            {
                toDrop.push_back(std::move(*it));
                it = cargo_.erase(it);
                continue;
            }
        }
        ++it;
    }
    for(auto& ware : toDrop)
        DropWare(std::move(ware), here);
}

void nofPorter::ChooseNextStop()
{
    GamePlayer& owner = world->GetPlayer(player);
    civ::Haulage& haulage = owner.GetHaulage();
    noRoadNode& here = GetCurrentNode();
    // Jede Runde nimmt mindestens ein Ziel weg, das er nicht erreicht
    while(true)
    {
        replan_ = false;
        FindGoalsForCargo(here);
        if(planned_.empty() && cargo_.empty() && workplace_ && workplace_->GetPos() != pos)
            haulage.TakeReturnFreight(owner, *this, here);
        noRoadNode* next;
        if(!planned_.empty())
            next = planned_.front()->GetLocation();
        else if(!cargo_.empty())
            next = haulage.FindNextStop(owner, here, *cargo_.front());
        else
            next = workplace_;
        if(next == &here)
        {
            target_ = pos;
            ArrivedAtStop();
            return;
        }
        if(next && world->GetRoadPathFinder().FindWalkingRoute(here, *next, route_))
        {
            RTTR_Assert(!route_.empty());
            target_ = next->GetPos();
            routePos_ = 1;
            networkVersion_ = haulage.GetNetworkVersion();
            StartOnRoad(here, route_.front());
            return;
        }
        // Kein Weg dorthin
        if(!planned_.empty())
        {
            Ware* ware = planned_.front();
            planned_.erase(planned_.begin());
            ware->SetHauler(nullptr);
            haulage.CancelOrder(owner, *ware);
        } else if(!cargo_.empty())
        {
            // Ein anderes Lager. Geht auch das nicht, legt er die Ware ab
            Ware& ware = *cargo_.front();
            noBaseBuilding* const oldGoal = ware.GetGoal();
            ware.NotifyGoalAboutLostWare();
            nobBaseWarehouse* wh = haulage.FindWarehouseForWare(owner, here, ware.type);
            if(wh && wh != oldGoal)
                ware.SetGoal(wh);
            else
            {
                std::unique_ptr<Ware> lost = std::move(cargo_.front());
                cargo_.erase(cargo_.begin());
                DropWare(std::move(lost), here);
            }
        } else
        {
            // Er kommt nicht mehr zu seinem Gebäude
            if(workplace_)
                AbrogateWorkplace();
            LeaveForWarehouse();
            return;
        }
    }
}

void nofPorter::ArrivedAtStop()
{
    noRoadNode& here = GetCurrentNode();
    route_.clear();
    routePos_ = 0;
    // Alles für dieses Gebäude abliefern
    if(here.GetGOT() != GO_Type::Flag)
    {
        auto& building = static_cast<noBaseBuilding&>(here);
        // Ein Lager auf dem Weg zu einem anderen Lager (civ::Haulage::FindNextStop): Er gibt die Waren ab, von dort
        // werden sie weitergetragen oder warten auf ein Schiff
        const noBaseBuilding* transitGoal = nullptr;
        if(planned_.empty() && !cargo_.empty() && pos == target_
           && nobBaseWarehouse::isStorehouseGOT(building.GetGOT()))
            transitGoal = cargo_.front()->GetGoal();
        std::vector<std::unique_ptr<Ware>> delivered;
        for(auto it = cargo_.begin(); it != cargo_.end();)
        {
            if((*it)->GetGoal() && ((*it)->GetGoal() == &building || (*it)->GetGoal() == transitGoal))
            {
                delivered.push_back(std::move(*it));
                it = cargo_.erase(it);
            } else
                ++it;
        }
        for(auto& ware : delivered)
        {
            ware->SetHauler(nullptr);
            ware->Carry(&building);
            if(ware->GetGoal() == &building)
                building.AddWare(std::move(ware));
            else
                static_cast<nobBaseWarehouse&>(building).AddWareInTransit(std::move(ware));
        }
    }
    // Aufnehmen, was hier vorgemerkt ist
    std::vector<Ware*> toTake;
    for(auto it = planned_.begin(); it != planned_.end();)
    {
        if((*it)->GetLocation() == &here)
        {
            toTake.push_back(*it);
            it = planned_.erase(it);
        } else
            ++it;
    }
    for(Ware* ware : toTake)
    {
        std::unique_ptr<Ware> taken = here.GetGOT() == GO_Type::Flag ?
                                        static_cast<noFlag&>(here).TakeWare(*ware) :
                                        static_cast<nobBaseWarehouse&>(here).TakeWaitingWare(*ware);
        RTTR_Assert(taken);
        taken->Carry(&here);
        cargo_.push_back(std::move(taken));
        ++GetStatistic().wares;
    }
    if(planned_.empty() && cargo_.empty() && workplace_ && workplace_->GetPos() == pos)
        TripDone();
    else
        ChooseNextStop();
}

void nofPorter::TripDone()
{
    const unsigned now = GetEvMgr().GetCurrentGF();
    AddBusyTime(now - tripStart_);
    // Was die Wege der Lagerträger kosten, steckt im Preis der Waren (civ::ProductionCosts)
    if(!isCraftsman_ && workplace_ && nobBaseWarehouse::isStorehouseGOT(workplace_->GetGOT()))
        world->GetPlayer(player).CountPorterGFs(now - tripStart_);
    state_ = State::Inside;
    replan_ = false;
    cur_rs = nullptr;
    ChangeGear(0);
    if(isCraftsman_)
    {
        auto& building = *checkedCast<nobUsual*>(workplace_);
        workplace_ = nullptr;
        GetEvMgr().AddToKillList(world->RemoveFigure(pos, *this));
        building.CraftsmanBack();
    } else if(!TryToRest())
        BreakOver();
}

bool nofPorter::TryToRest()
{
    // Der Facharbeiter ist hier nur diese eine Figur lang, seine Pause macht nofBuildingWorker
    if(state_ != State::Inside || isCraftsman_ || !workplace_)
        return false;
    nofVillager* const villager = TakeBreak(*workplace_);
    if(!villager)
        return false;
    state_ = State::OnBreak;
    villager->StartBreak();
    return true;
}

void nofPorter::BreakOver()
{
    state_ = State::Inside;
    if(auto* building = dynamic_cast<nobUsual*>(workplace_))
        building->PorterReady();
}

void nofPorter::GiveUpWares()
{
    GamePlayer& owner = world->GetPlayer(player);
    std::vector<Ware*> planned;
    planned.swap(planned_);
    for(Ware* ware : planned)
    {
        ware->SetHauler(nullptr);
        // Baustellen, Militärgebäude und Lager behalten ihre Bestellung, ein anderer Träger bringt sie
        if(dynamic_cast<nobUsual*>(ware->GetGoal()))
            owner.GetHaulage().CancelOrder(owner, *ware);
    }
    std::vector<std::unique_ptr<Ware>> cargo;
    cargo.swap(cargo_);
    for(auto& ware : cargo)
    {
        ware->SetHauler(nullptr);
        ware->WareLost(player);
        ware->Destroy();
    }
}

void nofPorter::AbrogateWorkplace()
{
    noBaseBuilding* workplace = workplace_;
    workplace_ = nullptr;
    GiveUpWares();
    state_ = State::FigureWork;
    if(!workplace)
        return;
    if(isCraftsman_)
        checkedCast<nobUsual*>(workplace)->CraftsmanLost();
    else if(PorterCrew* crew = workplace->GetPorterCrew())
        crew->Remove(*this);
}

void nofPorter::LostWork()
{
    // Das Gebäude hat ihn schon aus seiner Liste genommen
    workplace_ = nullptr;
    if(fs == FigureState::GotToGoal)
    {
        goal_ = nullptr;
        GoHome();
        return;
    }
    if(state_ == State::OnBreak)
    {
        state_ = State::FigureWork;
        LoseWorkOnBreak();
        return;
    }
    const bool wasInside = IsInside();
    state_ = State::FigureWork;
    if(wasInside)
    {
        GetEvMgr().RemoveEvent(current_ev);
        GiveUpWares();
        // Das Gebäude brennt, er läuft hinaus und sucht eine Fahne
        StartWandering();
        Wander();
    } else
    {
        // Er bringt seine Waren noch in ein Lager und bleibt dann dort
        state_ = State::OnTrip;
        std::vector<Ware*> planned;
        planned.swap(planned_);
        GamePlayer& owner = world->GetPlayer(player);
        for(Ware* ware : planned)
        {
            ware->SetHauler(nullptr);
            if(dynamic_cast<nobUsual*>(ware->GetGoal()))
                owner.GetHaulage().CancelOrder(owner, *ware);
        }
        replan_ = true;
    }
}

void nofPorter::Dismiss()
{
    RTTR_Assert(IsFree() && workplace_);
    noBaseBuilding* workplace = workplace_;
    workplace_ = nullptr;
    if(PorterCrew* crew = workplace->GetPorterCrew())
        crew->Remove(*this);
    LeaveForWarehouse();
}

bool nofPorter::DieAtWork()
{
    if(!IsFree() || !workplace_ || isCraftsman_)
        return false;
    noBaseBuilding* workplace = workplace_;
    workplace_ = nullptr;
    if(PorterCrew* crew = workplace->GetPorterCrew())
        crew->Remove(*this);
    Die();
    return true;
}

void nofPorter::LeaveForWarehouse()
{
    state_ = State::FigureWork;
    cur_rs = nullptr;
    rs_pos = 0;
    goal_ = nullptr;
    GamePlayer& owner = world->GetPlayer(player);
    noRoadNode& here = GetCurrentNode();
    if(noBaseBuilding* home = owner.FindHomeFor(*this, here))
    {
        SetGoalHome(*home);
        WalkToGoal();
    } else
    {
        StartWandering();
        Wander();
    }
}

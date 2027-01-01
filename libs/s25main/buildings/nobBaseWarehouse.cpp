// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nobBaseWarehouse.h"
#include "BurnedWarehouse.h"
#include "EventManager.h"
#include "FindWhConditions.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "LeatherLoader.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "WineLoader.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Population.h"
#include "civ/Research.h"
#include "civ/WareDistribution.h"
#include "commonDefines.h"
#include "factories/JobFactory.h"
#include "figures/nofAggressiveDefender.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofCarrier.h"
#include "figures/nofDefender.h"
#include "figures/nofPassiveSoldier.h"
#include "figures/nofPassiveWorker.h"
#include "figures/nofPorter.h"
#include "figures/nofTradeDonkey.h"
#include "figures/nofTradeLeader.h"
#include "figures/nofWarehouseWorker.h"
#include "helpers/containerUtils.h"
#include "helpers/pointerContainerUtils.h"
#include "mygettext/mygettext.h"
#include "network/GameClient.h"
#include "nobMilitary.h"
#include "postSystem/PostMsg.h"
#include "random/Random.h"
#include "variant.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameData/JobConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/SettingTypeConv.h"
#include "gameData/ShieldConsts.h"
#include "s25util/Log.h"
#include <boost/pointer_cast.hpp>
#include <algorithm>

/// Intervall für Ausleerung (in gf)
const unsigned empty_INTERVAL = 25;
/// Intervall für Einlieferung
const unsigned STORE_INTERVAL = 80;
/// Dauer für das Erstellen von Trägern
const unsigned PRODUCE_HELPERS_GF = 150;
const unsigned PRODUCE_HELPERS_RANDOM_GF = 20;
/// Dauer für das Rekrutierung von Soldaten
const unsigned RECRUITE_GF = 200;
const unsigned RECRUITE_RANDOM_GF = 200;
const unsigned LEAVE_INTERVAL = 20;
const unsigned LEAVE_INTERVAL_RAND = 10;
/// Zivilisationsmodus: Beim Auslagern warten höchstens so viele Waren auf ihren Träger
const unsigned MAX_WAITING_TO_SEND = 12;
/// Nummer des Events, das die Aufträge der Träger verteilt
const unsigned PORTER_EVENT_ID = 5;

nobBaseWarehouse::nobBaseWarehouse(const BuildingType type, const MapPoint pos, const unsigned char player,
                                   const Nation nation)
    : nobBaseMilitary(type, pos, player, nation), fetch_double_protection(false), recruiting_event(nullptr),
      empty_event(nullptr), store_event(nullptr)
{
    producinghelpers_event = GetEvMgr().AddEvent(this, PRODUCE_HELPERS_GF + RANDOM_RAND(PRODUCE_HELPERS_RANDOM_GF), 1);
    // Reserve nullen
    reserve_soldiers_available.fill(0);
    reserve_soldiers_available_with_armor.fill(0);
    reserve_soldiers_claimed_visual.fill(0);
    reserve_soldiers_claimed_real.fill(0);
    if(civ::usesPorters(*world))
        StartPorterEvent();
}

void nobBaseWarehouse::StartPorterEvent()
{
    if(!porterEvent_)
        porterEvent_ = GetEvMgr().AddEvent(this, civ::Haulage::INTERVAL, PORTER_EVENT_ID);
}

nobBaseWarehouse::~nobBaseWarehouse() = default;

void nobBaseWarehouse::DestroyBuilding()
{
    porters_.Dissolve();
    // Den Waren und Figuren Bescheid sagen, die zu uns auf den Weg sind, dass wir nun nicht mehr existieren
    for(noFigure* dependent_figure : dependent_figures)
    {
        // Only send figures home that are not already at this position.
        if(dependent_figure->GetPos() == GetPos())
        {
            dependent_figure->SetGoalTonullptr();
            dependent_figure->CutCurrentRoad();
            dependent_figure->StartWandering();
        } else
            dependent_figure->GoHome();
    }
    dependent_figures.clear();

    for(Ware* dependent_ware : dependent_wares)
        WareNotNeeded(dependent_ware);
    dependent_wares.clear();

    // ggf. Events abmelden
    GetEvMgr().RemoveEvent(recruiting_event);
    GetEvMgr().RemoveEvent(producinghelpers_event);
    GetEvMgr().RemoveEvent(empty_event);
    GetEvMgr().RemoveEvent(store_event);
    GetEvMgr().RemoveEvent(porterEvent_);

    // Waiting Wares löschen
    for(auto& waiting_ware : waiting_wares)
    {
        waiting_ware->WareLost(player);
        waiting_ware->Destroy();
    }
    waiting_wares.clear();

    // restliche Warenbestände von der Inventur wieder abziehen
    for(const auto good : helpers::enumRange<GoodType>())
        world->GetPlayer(player).DecreaseInventoryWare(good, inventory[good], WareUse::Lost);

    // move soldiers from reserve to inventory.
    for(unsigned rank = 0; rank < world->GetGGS().GetMaxMilitaryRank(); ++rank)
    {
        if(reserve_soldiers_available[rank] > 0)
        {
            inventory.real.Add(SOLDIER_JOBS[rank], reserve_soldiers_available[rank]);
            inventory.real.Add(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[rank]),
                               reserve_soldiers_available_with_armor[rank]);
        }
    }
    // Objekt, das die flüchtenden Leute nach und nach ausspuckt, erzeugen
    world->AddFigure(pos, std::make_unique<BurnedWarehouse>(pos, player, inventory.real.peopleOnly()));

    nobBaseMilitary::DestroyBuilding();
}

void nobBaseWarehouse::Serialize(SerializedGameData& sgd) const
{
    nobBaseMilitary::Serialize(sgd);

    sgd.PushObjectContainer(waiting_wares, true);
    sgd.PushBool(fetch_double_protection);
    sgd.PushObjectContainer(dependent_figures);
    sgd.PushObjectContainer(dependent_wares, true);
    sgd.PushEvent(producinghelpers_event);
    sgd.PushEvent(recruiting_event);
    sgd.PushEvent(empty_event);
    sgd.PushEvent(store_event);

    for(unsigned i = 0; i < 5; ++i)
    {
        // Nur das Reale, nicht das visuelle speichern, das wäre sinnlos!, beim Laden ist das visuelle = realem
        sgd.PushUnsignedInt(reserve_soldiers_available[i]);
        sgd.PushUnsignedInt(reserve_soldiers_available_with_armor[i]);
        sgd.PushUnsignedInt(reserve_soldiers_claimed_real[i]);
    }

    for(const auto i : helpers::enumRange<GoodType>())
    {
        sgd.PushUnsignedInt(inventory.visual[i]);
        sgd.PushUnsignedInt(inventory.real[i]);
        sgd.PushUnsignedChar(static_cast<uint8_t>(inventorySettings[i]));
    }
    for(const auto i : helpers::enumRange<Job>())
    {
        sgd.PushUnsignedInt(inventory.visual[i]);
        sgd.PushUnsignedInt(inventory.real[i]);
        sgd.PushUnsignedChar(static_cast<uint8_t>(inventorySettings[i]));
    }

    helpers::pushContainer(sgd, inventory.visual.armoredSoldiers);
    helpers::pushContainer(sgd, inventory.real.armoredSoldiers);
    porters_.Serialize(sgd);
    sgd.PushEvent(porterEvent_);
}

nobBaseWarehouse::nobBaseWarehouse(SerializedGameData& sgd, const unsigned obj_id) : nobBaseMilitary(sgd, obj_id)
{
    sgd.PopObjectContainer(waiting_wares, GO_Type::Ware);
    fetch_double_protection = sgd.PopBool();
    sgd.PopObjectContainer(dependent_figures);
    sgd.PopObjectContainer(dependent_wares, GO_Type::Ware);

    producinghelpers_event = sgd.PopEvent();
    recruiting_event = sgd.PopEvent();
    empty_event = sgd.PopEvent();
    store_event = sgd.PopEvent();

    reserve_soldiers_available_with_armor.fill(0);
    for(unsigned i = 0; i < 5; ++i)
    {
        reserve_soldiers_available[i] = sgd.PopUnsignedInt();
        if(sgd.GetGameDataVersion() >= 12)
            reserve_soldiers_available_with_armor[i] = sgd.PopUnsignedInt();

        reserve_soldiers_claimed_visual[i] = reserve_soldiers_claimed_real[i] = sgd.PopUnsignedInt();
    }

    for(const auto i : helpers::enumRange<GoodType>())
    {
        if(sgd.GetGameDataVersion() < 11 && wineaddon::isWineAddonGoodType(i))
            continue;

        if(sgd.GetGameDataVersion() < 12 && leatheraddon::isLeatherAddonGoodType(i))
            continue;

        // Slots for wares defined in lua (civilization mode) were added in version 18
        if(sgd.GetGameDataVersion() < 18 && isCustomGood(i))
            continue;

        inventory.visual.Add(i, sgd.PopUnsignedInt());
        inventory.real.Add(i, sgd.PopUnsignedInt());
        inventorySettings[i] = inventorySettingsVisual[i] = static_cast<InventorySetting>(sgd.PopUnsignedChar());
    }
    for(const auto i : helpers::enumRange<Job>())
    {
        if(sgd.GetGameDataVersion() < 11 && wineaddon::isWineAddonJobType(i))
            continue;

        if(sgd.GetGameDataVersion() < 12 && leatheraddon::isLeatherAddonJobType(i))
            continue;

        // Slots for workers of buildings defined in lua (civilization mode) were added in version 18
        if(sgd.GetGameDataVersion() < 18 && isCustomJob(i))
            continue;

        inventory.visual.Add(i, sgd.PopUnsignedInt());
        inventory.real.Add(i, sgd.PopUnsignedInt());
        inventorySettings[i] = inventorySettingsVisual[i] = static_cast<InventorySetting>(sgd.PopUnsignedChar());
    }
    if(sgd.GetGameDataVersion() >= 12)
    {
        helpers::popContainer(sgd, inventory.visual.armoredSoldiers);
        helpers::popContainer(sgd, inventory.real.armoredSoldiers);
    }
    porters_.Deserialize(sgd);
    porterEvent_ = sgd.PopEvent();
}

void nobBaseWarehouse::Clear()
{
    // Add reserve soldiers back
    for(unsigned i = 0; i < reserve_soldiers_available.size(); i++)
    {
        inventory.Add(SOLDIER_JOBS[i], reserve_soldiers_available[i]);
        inventory.Add(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[i]), reserve_soldiers_available_with_armor[i]);
    }
    reserve_soldiers_available.fill(0);
    reserve_soldiers_available_with_armor.fill(0);

    GamePlayer& owner = world->GetPlayer(player);
    for(const auto i : helpers::enumRange<GoodType>())
        owner.DecreaseInventoryWare(i, inventory[i], WareUse::Lost);

    for(const auto i : helpers::enumRange<Job>())
        owner.DecreaseInventoryJob(i, inventory[i]);

    for(const auto i : helpers::enumRange<ArmoredSoldier>())
        owner.DecreaseInventoryJob(i, inventory[i]);

    inventory.clear();

    for(auto& waiting_ware : waiting_wares)
    {
        waiting_ware->WareLost(player);
        waiting_ware->Destroy();
    }
    waiting_wares.clear();
}

void nobBaseWarehouse::OrderCarrier(noRoadNode& goal, RoadSegment& workplace)
{
    RTTR_Assert(workplace.getCarrier(0) == nullptr);
    const bool isBoatRequired = workplace.GetRoadType() == RoadType::Water;

    // We assume, that the caller already checked, if this is possible
    RTTR_Assert(inventory[Job::Helper]);
    if(isBoatRequired)
        RTTR_Assert(inventory[GoodType::Boat]);

    std::unique_ptr<noFigure> carrier = std::make_unique<nofCarrier>(
      isBoatRequired ? CarrierType::Boat : CarrierType::Normal, pos, player, &workplace, &goal);
    workplace.setCarrier(0, static_cast<nofCarrier*>(carrier.get()));

    if(!UseFigureAtOnce(carrier, goal))
        AddLeavingFigure(std::move(carrier));

    inventory.real.Remove(Job::Helper);
    if(isBoatRequired)
        inventory.real.Remove(GoodType::Boat);
    world->GetPlayer(player).CountHelpersUsed(1);

    // Evtl. kein Gehilfe mehr, sodass das Rekrutieren gestoppt werden muss
    TryStopRecruiting();
}

bool nobBaseWarehouse::OrderJob(const Job job, noRoadNode& goal, const bool allow_recruiting)
{
    // Maybe we have to recruit one
    if(!inventory[job])
    {
        if(!allow_recruiting || !TryRecruitJob(job))
            return false;
    }

    std::unique_ptr<noFigure> fig = JobFactory::CreateJob(job, pos, player, goal);
    if(!fig->IsSoldier() && civ::usesPopulation(*world))
        world->GetPlayer(player).GetPopulation().SetHome(*fig, *this);
    if(isSoldier(fig->GetJobType()))
    {
        if(inventory.real[jobEnumToAmoredSoldierEnum(job)] > 0)
        {
            inventory.real.Remove(jobEnumToAmoredSoldierEnum(job));
            fig->SetArmor(true);
        }
    }

    // Ziel Bescheid sagen, dass dortin ein neuer Arbeiter kommt (bei Flaggen als das anders machen)
    if(goal.GetType() != NodalObjectType::Flag)
        checkedCast<noBaseBuilding>(goal).GotWorker(job, *fig);

    // Wenn Figur nicht sofort von abgeleiteter Klasse verwenet wird, fügen wir die zur Leave-Liste hinzu
    if(!UseFigureAtOnce(fig, goal))
        AddLeavingFigure(std::move(fig));

    inventory.real.Remove(job);

    // Evtl. kein Gehilfe mehr da, sodass das Rekrutieren gestoppt werden muss
    TryStopRecruiting();

    return true;
}

nofCarrier* nobBaseWarehouse::OrderDonkey(RoadSegment& road, noRoadNode& goal_flag)
{
    // Überhaupt ein Esel vorhanden?
    if(!inventory[Job::PackDonkey])
        return nullptr;

    auto donkey = std::make_unique<nofCarrier>(CarrierType::Donkey, pos, player, &road, &goal_flag);
    nofCarrier* donkeyRef = donkey.get();
    AddLeavingFigure(std::move(donkey));
    inventory.real.Remove(Job::PackDonkey);

    return donkeyRef;
}

void nobBaseWarehouse::HandleBaseEvent(const unsigned id)
{
    switch(id)
    {
        case 0:
            leaving_event = nullptr;
            HandleLeaveEvent();
            break;
        case 1:
            producinghelpers_event = nullptr;
            HandleProduceHelperEvent();
            break;
        case 2:
            recruiting_event = nullptr;
            HandleRecrutingEvent();
            break;
        case 3:
            empty_event = nullptr;
            HandleSendoutEvent();
            break;
        case 4:
            store_event = nullptr;
            HandleCollectEvent();
            break;
        case PORTER_EVENT_ID:
        {
            porterEvent_ = nullptr;
            StartPorterEvent();
            GamePlayer& owner = world->GetPlayer(player);
            owner.GetHaulage().Run(owner, GetEvMgr().GetCurrentGF());
            owner.GetPopulation().Run(GetEvMgr().GetCurrentGF());
            break;
        }
    }
}

bool nobBaseWarehouse::LivesInDwelling(const Job job) const
{
    return !isSoldier(job) && job != Job::PackDonkey && civ::usesPopulation(*world);
}

void nobBaseWarehouse::HandleCollectEvent()
{
    // Storing wares done?
    bool storing_done = false;
    // Is storing still wanted?
    bool storing_wanted = false;

    // Untersuchen, welche Waren und Figuren eingelagert werden sollen
    for(const auto i : helpers::enumRange<GoodType>())
    {
        // Soll Ware eingeliefert werden?
        if(!GetInventorySetting(i).IsSet(EInventorySetting::Collect))
            continue;

        storing_wanted = true;

        // Lagerhaus suchen, das diese Ware enthält
        nobBaseWarehouse* wh = world->GetPlayer(player).FindWarehouse(*this, FW::HasWareButNoCollect(i), false, false);
        // Gefunden?
        if(wh)
        {
            // Dann bestellen
            Ware* ware = wh->OrderWare(i, *this);
            if(ware)
            {
                RTTR_Assert(IsWareDependent(*ware));
                storing_done = true;
                break;
            }
        }
    }

    // Menschen "bestellen" wenn noch keine Ware bestellt wurde
    if(!storing_done)
    {
        for(const auto i : helpers::enumRange<Job>())
        {
            // Soll dieser Typ von Mensch bestellt werden?
            if(!GetInventorySetting(i).IsSet(EInventorySetting::Collect) || LivesInDwelling(i))
                continue;

            storing_wanted = true;

            // Lagerhaus suchen, das diesen Job enthält
            nobBaseWarehouse* wh =
              world->GetPlayer(player).FindWarehouse(*this, FW::HasFigureButNoCollect(i, false), false, false);
            // Gefunden?
            if(wh)
            {
                // Dann bestellen
                if(wh->OrderJob(i, *this, false))
                    break;
            }
        }
    }

    // Storing still wanted?
    // Then continue ordering new stuff
    if(storing_wanted)
        store_event = GetEvMgr().AddEvent(this, STORE_INTERVAL, 4);
}

void nobBaseWarehouse::HandleSendoutEvent()
{
    // Fight or something in front of the house? Try again later!
    if(!world->IsRoadNodeForFigures(world->GetNeighbour(pos, Direction::SouthEast)))
    {
        empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);
        return;
    }

    std::vector<boost_variant2<GoodType, Job>> possibleTypes;
    // Waren und Figuren zum Auslagern zusammensuchen
    // Wenn keine Platz an Flagge, dann keine Waren raus
    if(GetFlag()->HasSpaceForWare())
    {
        for(const auto i : helpers::enumRange<GoodType>())
        {
            if(GetInventorySetting(i).IsSet(EInventorySetting::Send) && inventory[i])
                possibleTypes.push_back(i);
        }
    }

    for(const auto i : helpers::enumRange<Job>())
    {
        // Figuren, die noch nicht implementiert sind, nicht nehmen!
        if(GetInventorySetting(i).IsSet(EInventorySetting::Send) && inventory[i] && !LivesInDwelling(i))
            possibleTypes.push_back(i);
    }

    // Gibts überhaupt welche?
    if(possibleTypes.empty())
        // ansonsten gleich tschüss
        return;

    // Eine ID zufällig auswählen
    const auto selectedId = RANDOM_ELEMENT(possibleTypes);

    if(holds_alternative<GoodType>(selectedId))
    {
        // Ware
        const auto goodType = get<GoodType>(selectedId);
        auto ware = std::make_unique<Ware>(goodType, nullptr, this);
        GamePlayer& owner = world->GetPlayer(player);
        const bool usesPorters = civ::usesPorters(*world);
        noBaseBuilding* wareGoal = usesPorters ? owner.GetHaulage().FindWarehouseForWare(owner, *this, goodType) :
                                                 owner.FindClientForWare(*ware);
        // Zivilisationsmodus: Träger bringen sie in ein anderes Lager. Nur so viele, wie bald jemand trägt
        if(usesPorters
           && (!wareGoal || !owner.GetHaulage().FindNextStop(owner, *this, *wareGoal)
               || waiting_wares.size() >= MAX_WAITING_TO_SEND))
            wareGoal = this;
        if(wareGoal != this)
        {
            ware->SetGoal(wareGoal);

            // Ware zur Liste hinzufügen, damit sie dann rausgetragen wird
            ware->WaitInWarehouse(this);
            waiting_wares.push_back(std::move(ware));

            if(!usesPorters)
                AddLeavingEvent();

            // Ware aus Inventar entfernen
            inventory.real.Remove(goodType);

            // Evtl. kein Schwert/Schild/Bier mehr da, sodass das Rekrutieren gestoppt werden muss
            TryStopRecruiting();
        } else
            world->GetPlayer(player).RemoveWare(*ware);
    } else
    {
        const auto jobType = get<Job>(selectedId);
        nobBaseWarehouse* wh =
          world->GetPlayer(player).FindWarehouse(*this, FW::AcceptsFigureButNoSend(jobType), true, false);
        if(wh != this)
        {
            auto fig = std::make_unique<nofPassiveWorker>(jobType, pos, player, nullptr);

            if(isSoldier(jobType) && inventory.real[jobEnumToAmoredSoldierEnum(jobType)] > 0)
            {
                fig->SetArmor(true);
                inventory.real.Remove(jobEnumToAmoredSoldierEnum(jobType));
            }

            if(wh)
                fig->GoHome(wh);
            else
                fig->StartWandering();

            AddLeavingFigure(std::move(fig));

            // Person aus Inventar entfernen
            inventory.real.Remove(jobType);

            // Evtl. kein Gehilfe mehr da, sodass das Rekrutieren gestoppt werden muss
            TryStopRecruiting();
        }
    }

    // Weitere Waren/Figuren zum Auslagern?
    if(AreWaresToEmpty())
        // --> Nächstes Event
        empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);
}

void nobBaseWarehouse::HandleRecrutingEvent()
{
    // Wir wollen so viele der Soldaten rekrutieren,
    // wie in den military_settings angegeben.
    // Wird evtl gerundet, dann fair nach Zufall ;) ).

    const bool usesPopulation = civ::usesPopulation(*world);
    unsigned max_recruits = usesPopulation ? GetMaxRecruits() : inventory[Job::Helper];
    // Je Eintrag der Rekrutierung zählen alle seine Waren zusammen (Bronze- und Eisenschwerter)
    const std::vector<std::vector<GoodType>>& recruitWares = civ::getActiveContent().GetRecruitmentWares();
    for(const std::vector<GoodType>& wares : recruitWares)
        max_recruits = std::min(CountWares(wares), max_recruits);

    GamePlayer& owner = world->GetPlayer(player);
    const unsigned recruiting_ratio = owner.GetMilitarySetting(0);
    unsigned real_recruits = max_recruits * recruiting_ratio / MILITARY_SETTINGS_SCALE[0];
    // Wurde abgerundet?
    unsigned remainingRecruits = real_recruits * recruiting_ratio % MILITARY_SETTINGS_SCALE[0];
    if(remainingRecruits != 0 && unsigned(RANDOM_RAND(MILITARY_SETTINGS_SCALE[0] - 1)) < remainingRecruits)
        ++real_recruits;
    else if(real_recruits == 0)
        return; // Nothing to do

    if(usesPopulation)
    {
        // Die Rekruten wohnen in ihren Behausungen. Wer hier im Hauptquartier wohnt, wird sofort Soldat, die anderen,
        // wenn sie ankommen (AddFigure)
        civ::Population& population = owner.GetPopulation();
        const unsigned comingBefore = population.CountRecruitsComing(*this);
        const unsigned sent = population.SendRecruits(*this, real_recruits);
        real_recruits = sent - (population.CountRecruitsComing(*this) - comingBefore);
        if(real_recruits == 0)
            return;
    }
    RecruitSoldiers(real_recruits);
}

void nobBaseWarehouse::RecruitSoldiers(const unsigned real_recruits)
{
    GamePlayer& owner = world->GetPlayer(player);
    const std::vector<std::vector<GoodType>>& recruitWares = civ::getActiveContent().GetRecruitmentWares();

    inventory.Add(Job::Private, real_recruits);
    owner.IncreaseInventoryJob(Job::Private, real_recruits);
    owner.CountSoldiersCreated(real_recruits);
    if(owner.GetWareDistribution().SoldiersRecruited(real_recruits))
    {
        owner.SendPostMessage(std::make_unique<PostMsg>(
          GetEvMgr().GetCurrentGF(), _("All ordered soldiers have been recruited."), PostCategory::Military));
    }

    inventory.Remove(Job::Helper, real_recruits);
    owner.DecreaseInventoryJob(Job::Helper, real_recruits);
    owner.CountHelpersUsed(real_recruits);

    // Jeder Soldat nimmt je Eintrag die Ware, von der hier am meisten liegt (F-16), bei gleicher Zahl die erste
    for(const std::vector<GoodType>& wares : recruitWares)
    {
        for(unsigned i = 0; i < real_recruits; ++i)
        {
            const GoodType good =
              *std::max_element(wares.begin(), wares.end(), [this](const GoodType lhs, const GoodType rhs) {
                  return inventory[lhs] < inventory[rhs];
              });
            inventory.Remove(good, 1);
            owner.DecreaseInventoryWare(good, 1, WareUse::Soldiers);
        }
    }

    // Evtl. versuchen nächsten zu rekrutieren
    TryRecruiting();

    // If there were no soldiers before
    if(inventory[Job::Private] == real_recruits)
    {
        // Check reserve
        this->RefreshReserve(0);
        // And check if we need the new ones (if any left) e.g. for military buildings
        if(inventory[Job::Private] > 0)
            owner.NewSoldiersAvailable(inventory[Job::Private]);
    }
}

unsigned nobBaseWarehouse::GetNumOrderedRecruits() const
{
    const GamePlayer& owner = world->GetPlayer(player);
    const unsigned orders = owner.GetWareDistribution().GetSoldierOrders();
    if(orders == 0 || !StoresPeople())
        return 0;
    const civ::Population& population = owner.GetPopulation();
    unsigned coming = 0;
    for(const nobBaseWarehouse* wh : owner.GetBuildingRegister().GetStorehouses())
        coming += population.CountRecruitsComing(*wh);
    const unsigned places = population.GetNumSoldierPlaces();
    const unsigned soldiers = population.GetNumSoldiers() + coming;
    if(orders <= coming || places <= soldiers)
        return 0;
    unsigned result = std::min(orders - coming, places - soldiers);
    const unsigned comingHere = population.CountRecruitsComing(*this);
    for(const std::vector<GoodType>& wares : civ::getActiveContent().GetRecruitmentWares())
    {
        const unsigned stock = CountWares(wares);
        result = std::min(result, stock - std::min(stock, comingHere));
    }
    return result;
}

bool nobBaseWarehouse::RecruitOrdered()
{
    civ::Population& population = world->GetPlayer(player).GetPopulation();
    if(!population.PrepareRecruit())
        return false;
    const unsigned comingBefore = population.CountRecruitsComing(*this);
    if(population.SendRecruits(*this, 1) == 0)
        return false;
    if(population.CountRecruitsComing(*this) == comingBefore)
        RecruitSoldiers(1);
    return true;
}

unsigned nobBaseWarehouse::GetMaxRecruits() const
{
    const civ::Population& population = world->GetPlayer(player).GetPopulation();
    const unsigned places = population.GetNumSoldierPlaces();
    unsigned soldiers = population.GetNumSoldiers();
    for(const nobBaseWarehouse* wh : world->GetPlayer(player).GetBuildingRegister().GetStorehouses())
        soldiers += population.CountRecruitsComing(*wh);
    return places <= soldiers ? 0u : std::min(places - soldiers, population.GetNumIdle(Job::Helper));
}

void nobBaseWarehouse::AddSettlers(const Job job, const unsigned count)
{
    inventory.Add(job, count);
}

void nobBaseWarehouse::RemoveSettlers(const Job job, const unsigned count)
{
    inventory.Remove(job, count);
}

void nobBaseWarehouse::CheckRecruiting()
{
    if(recruiting_event)
        TryStopRecruiting();
    else
        TryRecruiting();
}

void nobBaseWarehouse::HandleProduceHelperEvent()
{
    // Bevölkerung: Neue Siedler kommen in den Behausungen dazu (civ::Population)
    if(civ::usesPopulation(*world))
        return;
    // Nur bei unter 100 Trägern, weitere "produzieren" (not in warehouses defined in lua: they store only wares)
    if(StoresPeople() && inventory[Job::Helper] < 100)
    {
        inventory.Add(Job::Helper);

        GamePlayer& owner = world->GetPlayer(player);
        owner.IncreaseInventoryJob(Job::Helper, 1);
        owner.CountHelpersCreated(1);

        if(inventory[Job::Helper] == 1)
        {
            // evtl Träger mit Werkzeug kombiniert -> neuer Beruf
            owner.FindWarehouseForAllJobs();
            // Wenn vorher keine Träger da waren, müssen alle unbesetzen Wege gucken, ob sie nen Weg hierher finden,
            // könnte ja sein, dass vorher nich genug Träger da waren
            owner.FindCarrierForAllRoads();
        }
    } else if(inventory[Job::Helper] > 100)
    {
        // Bei Überbevölkerung Träger vernichten
        inventory.Remove(Job::Helper);

        world->GetPlayer(player).DecreaseInventoryJob(Job::Helper, 1);
    }

    producinghelpers_event = GetEvMgr().AddEvent(this, PRODUCE_HELPERS_GF + RANDOM_RAND(PRODUCE_HELPERS_RANDOM_GF), 1);

    // Evtl. genau der Gehilfe, der zum Rekrutieren notwendig ist
    TryRecruiting();

    // Evtl die Typen gleich wieder auslagern, falls erforderlich
    CheckOuthousing(Job::Helper);
}

void nobBaseWarehouse::HandleLeaveEvent()
{
#if RTTR_ENABLE_ASSERTS
    // Harbors have more queues. Ignore for now
    if(GetGOT() != GO_Type::NobHarborbuilding)
    {
        Inventory should = inventory.real;
        for(auto& it : leave_house)
        {
            // Don't count warehouse workers
            if(!it->MemberOfWarehouse())
            {
                if(it->GetJobType() == Job::BoatCarrier)
                    should.Add(Job::Helper);
                else
                    should.Add(it->GetJobType());
            }
        }
        RTTR_Assert(should.people == inventory.visual.people);
    }
#endif

    // Zivilisationsmodus: Waren holen die Träger ab, sie gehen nicht durch diese Schlange
    const bool hasWaresToLeave = !waiting_wares.empty() && !civ::usesPorters(*world);
    // Falls eine Bestellung storniert wurde
    if(leave_house.empty() && !hasWaresToLeave)
    {
        go_out = false;
        return;
    }

    // Fight or something in front of the house and we are not defending?
    if(!world->IsRoadNodeForFigures(world->GetNeighbour(pos, Direction::SouthEast)))
    {
        // there's a fight

        // try to find a defender
        const auto it = helpers::find_if(leave_house, [](const auto& sld) {
            return sld->GetGOT() == GO_Type::NofAggressivedefender || sld->GetGOT() == GO_Type::NofDefender;
        });
        // no defender found? enqueue next leaving event
        if(it == leave_house.end())
        {
            go_out = false;
            AddLeavingEvent();
            return;
        }
        // Move defender to front to make him leave first
        leave_house.push_front(std::move(*it));
        leave_house.erase(it);
    }

    // Figures first, then wares
    if(!leave_house.empty())
    {
        noFigure& fig = world->AddFigure(pos, std::move(leave_house.front()));
        leave_house.pop_front();

        // Init road walking for figures walking on roads
        if(fig.IsWalkingOnRoad())
            fig.InitializeRoadWalking(GetRoute(Direction::SouthEast), 0, true);

        fig.ActAtFirst();
        FigureLeft(fig);
    } else
    {
        if(GetFlag()->HasSpaceForWare())
        {
            // Send first ware
            auto ware = std::move(waiting_wares.front());
            waiting_wares.pop_front();
            inventory.visual.Remove(ConvertShields(ware->type));
            ware->Carry(GetFlag());
            world->AddFigure(pos, std::make_unique<nofWarehouseWorker>(pos, player, std::move(ware), false))
              .WalkToGoal();
        } else
        {
            // No space and no figures (checked above)
            go_out = false;
        }
    }

    // Nothing left waiting -> stop
    if(leave_house.empty() && (waiting_wares.empty() || civ::usesPorters(*world)))
        go_out = false;

    if(go_out)
        leaving_event = GetEvMgr().AddEvent(this, LEAVE_INTERVAL + RANDOM_RAND(LEAVE_INTERVAL_RAND));
}

void nobBaseWarehouse::FigureLeft(const noFigure& fig)
{
    // Adapt inventory for non-warehouse workers
    if(fig.MemberOfWarehouse())
        return;
    RemoveFromVisualInventory(fig);

    if(fig.GetGOT() == GO_Type::NofTradedonkey)
    {
        // Trade donkey carrying wares?
        const auto& carriedWare = static_cast<const nofTradeDonkey&>(fig).GetCarriedWare();
        if(carriedWare)
            inventory.visual.Remove(*carriedWare);
    }
}

Ware* nobBaseWarehouse::OrderWare(const GoodType good, noBaseBuilding& goal)
{
    // Ware überhaupt hier vorhanden (Abfrage eigentlich nicht nötig, aber erstmal zur Sicherheit)
    if(!inventory[good])
    {
        LOG.write("nobBaseWarehouse::OrderWare: WARNING: No ware type %u in warehouse!\n")
          % static_cast<unsigned>(good);
        return nullptr;
    }

    auto ware = std::make_unique<Ware>(good, &goal, this);
    inventory.Remove(good);

    // Copy pointer so functions below can take ownership
    Ware* wareRef = ware.get();

    // If we don't want to use the ware right away we add it to the waiting wares
    if(!UseWareAtOnce(ware, goal))
        AddWaitingWare(std::move(ware));
    RTTR_Assert(!ware);

    // Evtl. keine Waffen/Bier mehr da, sodass das Rekrutieren gestoppt werden muss
    TryStopRecruiting();

    return wareRef;
}

void nobBaseWarehouse::AddWaitingWare(std::unique_ptr<Ware> ware)
{
    inventory.visual.Add(ConvertShields(ware->type));
    ware->WaitInWarehouse(this);
    waiting_wares.push_back(std::move(ware));
    if(!civ::usesPorters(*world))
        AddLeavingEvent();
}

void nobBaseWarehouse::AddWareInTransit(std::unique_ptr<Ware> ware)
{
    GamePlayer& owner = world->GetPlayer(player);
    if(ware->GetGoal() && owner.GetHaulage().FindNextStop(owner, *this, *ware))
        AddWaitingWare(std::move(ware));
    else
    {
        // Ihr Ziel ist nicht mehr zu erreichen: Sie bleibt hier
        ware->NotifyGoalAboutLostWare();
        AddWare(std::move(ware));
    }
}

std::unique_ptr<Ware> nobBaseWarehouse::TakeWaitingWare(Ware& ware)
{
    std::unique_ptr<Ware> result = helpers::extractPtr(waiting_wares, &ware);
    if(result)
        inventory.visual.Remove(ConvertShields(ware.type));
    return result;
}

unsigned nobBaseWarehouse::CountWaresOnTheWay(const GoodType good) const
{
    return static_cast<unsigned>(
      std::count_if(dependent_wares.begin(), dependent_wares.end(),
                    [good](const Ware* ware) { return ConvertShields(ware->type) == ConvertShields(good); }));
}

std::vector<GoodType> nobBaseWarehouse::GetWaresOnTheWayFor(const MapPoint customer) const
{
    std::vector<GoodType> result;
    for(const Ware* ware : dependent_wares)
    {
        if(ware->GetOrderedFor() == customer)
            result.push_back(ware->type);
    }
    return result;
}

void nobBaseWarehouse::GotWorker(const Job job, noFigure& worker)
{
    if(job == Job::Porter)
        porters_.Add(static_cast<nofPorter&>(worker));
    else
        AddDependentFigure(worker);
}

void nobBaseWarehouse::HireOwnPorter()
{
    RTTR_Assert(inventory[Job::Helper] > 0);
    GamePlayer& owner = world->GetPlayer(player);
    inventory.Remove(Job::Helper);
    owner.DecreaseInventoryJob(Job::Helper, 1);
    owner.CountHelperRecruited();
    owner.IncreaseInventoryJob(Job::Porter, 1);
    auto& porter = world->AddFigure(pos, std::make_unique<nofPorter>(pos, player, *this));
    if(civ::usesPopulation(*world))
        owner.GetPopulation().SetHome(porter, *this);
    porter.StartInside();
    porters_.Add(porter);
    // Vielleicht ist jetzt kein Gehilfe mehr da, um Soldaten zu rekrutieren
    TryStopRecruiting();
}

void nobBaseWarehouse::UseGear(const GoodType gear)
{
    RTTR_Assert(inventory[gear] > 0);
    inventory.Remove(gear);
    world->GetPlayer(player).DecreaseInventoryWare(gear, 1, WareUse::Tool);
    porters_.AddNewGear(gear);
}

void nobBaseWarehouse::UseFuel(const GoodType good, const unsigned kind)
{
    RTTR_Assert(inventory[good] > 0);
    inventory.Remove(good);
    world->GetPlayer(player).DecreaseInventoryWare(good, 1, WareUse::Fuel);
    porters_.GetFuel().AddWare(kind);
}

unsigned nobBaseWarehouse::GetCapacity() const
{
    return civ::getActiveContent().GetWarehouseCapacity(bldType_);
}

unsigned nobBaseWarehouse::GetLoad() const
{
    unsigned result = static_cast<unsigned>(dependent_wares.size());
    for(const auto good : helpers::enumRange<GoodType>())
        result += inventory.real[good];
    return result;
}

bool nobBaseWarehouse::CanStoreWare(const GoodType good) const
{
    if(!civ::getActiveContent().WarehouseStores(bldType_, good))
        return false;
    const unsigned capacity = GetCapacity();
    return capacity == 0 || GetLoad() < capacity;
}

bool nobBaseWarehouse::StoresPeople() const
{
    return !civ::getActiveContent().IsCustomWarehouse(bldType_);
}

bool nobBaseWarehouse::FreePlaceAtFlag()
{
    if(!waiting_wares.empty() && !civ::usesPorters(*world))
    {
        AddLeavingEvent();
        return true;
    } else
    {
        // Evtl. war die Flagge voll und das Auslagern musste gestoppt werden
        // Weitere Waren/Figuren zum Auslagern und kein Event angemeldet?
        if(AreWaresToEmpty() && !empty_event)
            // --> Nächstes Event
            empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);

        return false;
    }
}

void nobBaseWarehouse::AddWare(std::unique_ptr<Ware> ware)
{
    // Ware not dependent anymore (only if we had a goal)
    if(ware->GetGoal())
    {
        RTTR_Assert(ware->GetGoal() == this); // The goal should be here
        RemoveDependentWare(*ware);
    } else
        RTTR_Assert(!IsWareDependent(*ware));

    // Die Schilde der verschiedenen Nation in eine "Schild-Sorte" (den der Römer) umwandeln!
    GoodType type = ConvertShields(ware->type);

    world->GetPlayer(player).RemoveWare(*ware);

    inventory.Add(type);

    civ::Population& population = world->GetPlayer(player).GetPopulation();
    if(population.IsWareForGarrison(*this, type))
    {
        TakeWares(type, 1, WareUse::Household);
        population.GarrisonGotWare(*this, type);
        return;
    }

    CheckUsesForNewWare(type);
}

void nobBaseWarehouse::CheckUsesForNewWare(const GoodType gt)
{
    // Wenn es ein Werkzeug war, evtl neuen Job suchen, der jetzt erzeugt werden könnte..
    if(gt >= GoodType::Tongs && gt <= GoodType::Boat)
    {
        for(const auto job : helpers::EnumRange<Job>{})
        {
            if(JOB_CONSTS[job].tool == gt)
                world->GetPlayer(player).FindWarehouseForAllJobs(job);
        }
    }

    // Wars Baumaterial? Dann den Baustellen Bescheid sagen
    if(gt == GoodType::Boards || gt == GoodType::Stones)
        world->GetPlayer(player).FindMaterialForBuildingSites();

    // Evtl wurden Bier oder Waffen reingetragen --> versuchen zu rekrutieren
    TryRecruiting();

    // Evtl die Ware gleich wieder auslagern, falls erforderlich
    CheckOuthousing(gt);
}

void nobBaseWarehouse::CheckJobsForNewFigure(const Job job)
{
    // Evtl ging ein Gehilfe rein --> versuchen zu rekrutieren
    if(job == Job::Helper)
        TryRecruiting();

    if(isSoldierJob(job))
    {
        // Reserve prüfen
        RefreshReserve(getSoldierRank(job));
        if(inventory[job] > 0)
        {
            // Truppen prüfen in allen Häusern
            world->GetPlayer(player).NewSoldiersAvailable(inventory[job]);
        }
    } else
    {
        if(job == Job::PackDonkey)
        {
            // Straße für Esel suchen
            noRoadNode* goal;
            if(RoadSegment* road = world->GetPlayer(player).FindRoadForDonkey(*this, &goal))
                road->GotDonkey(OrderDonkey(*road, *goal));
        } else
        {
            // Evtl. Abnehmer für die Figur wieder finden
            GamePlayer& owner = world->GetPlayer(player);
            owner.FindWarehouseForAllJobs(job);
            // Wenns ein Träger war, auch Wege prüfen
            if(job == Job::Helper && inventory[Job::Helper] == 1)
            {
                // evtl als Träger auf Straßen schicken
                owner.FindCarrierForAllRoads();
                // evtl Träger mit Werkzeug kombiniert -> neuer Beruf
                owner.FindWarehouseForAllJobs();
            }
        }
    }

    // Evtl den Typen gleich wieder auslagern, falls erforderlich
    CheckOuthousing(job);
}

void nobBaseWarehouse::AddFigure(std::unique_ptr<noFigure> figure, const bool increase_visual_counts)
{
    // Warenhausarbeiter werden nicht gezählt!
    if(!figure->MemberOfWarehouse())
    {
        AddToRealInventory(*figure);
        if(increase_visual_counts)
            AddToVisualInventory(*figure);
    }

    // Bevölkerung: Er steht jetzt im Inventar. Kommt er aus einer anderen Behausung, wird er Soldat
    bool isRecruit = false;
    if(!figure->MemberOfWarehouse() && !figure->IsSoldier() && civ::usesPopulation(*world))
    {
        isRecruit = figure->GetJobType() == Job::Helper && figure->GetHome() && figure->GetHome() != this;
        world->GetPlayer(player).GetPopulation().SettlerGone(*figure);
    }

    // Check if we were actually waiting for this figure or if it was just added (e.g. builder that constructed it) to
    // not confuse implementations of Remove...
    if(IsDependentFigure(*figure))
        RemoveDependentFigure(*figure);

    Job job = figure->GetJobType();
    // Tool reform: Workers of buildings are helpers again when they come back, so they can take any job
    if(!figure->MemberOfWarehouse() && job != Job::Helper && (IsRecruitedWithoutTool(job) || job == Job::Porter))
    {
        ConvertToHelpers(job, 1);
        job = Job::Helper;
    }
    // Tool reform: Tools the worker saved from his demolished workplace
    const std::vector<GoodType> tools = figure->ReleaseTools();
    for(const GoodType tool : tools)
    {
        inventory.Add(tool);
        world->GetPlayer(player).IncreaseInventoryWare(tool, 1, WareSource::Returned);
        CheckUsesForNewWare(tool);
    }

    if(isRecruit)
    {
        // Er war schon als Soldat gezählt (GetNumOrderedRecruits), jetzt steht er im Lager
        const GamePlayer& owner = world->GetPlayer(player);
        const bool isOrdered = owner.GetWareDistribution().GetSoldierOrders() > 0 && HasRecruitmentWares()
                               && owner.GetPopulation().GetNumSoldiers() < owner.GetPopulation().GetNumSoldierPlaces();
        if(isOrdered || (GetMaxRecruits() > 0 && CanRecruitSoldiers()))
            RecruitSoldiers(1);
    }
    CheckJobsForNewFigure(job);
    GetEvMgr().AddToKillList(std::move(figure));
}

void nobBaseWarehouse::RemoveFromVisualInventory(const noFigure& figure)
{
    const auto job = figure.GetJobType();
    if(job == Job::BoatCarrier)
    {
        // Remove helper and boat separately
        inventory.visual.Remove(Job::Helper);
        inventory.visual.Remove(GoodType::Boat);
    } else
    {
        inventory.visual.Remove(job);
        if(isSoldier(job) && figure.HasArmor())
            inventory.visual.Remove(jobEnumToAmoredSoldierEnum(job));
    }
}

static void addToInventory(Inventory& inventory, const noFigure& figure)
{
    const auto job = figure.GetJobType();
    if(job == Job::BoatCarrier)
    {
        inventory.Add(Job::Helper);
        inventory.Add(GoodType::Boat);
    } else
    {
        inventory.Add(job);
        if(isSoldier(job) && figure.HasArmor())
            inventory.Add(jobEnumToAmoredSoldierEnum(job));
    }
}

void nobBaseWarehouse::AddToVisualInventory(const noFigure& figure)
{
    addToInventory(inventory.visual, figure);
}

void nobBaseWarehouse::AddToRealInventory(const noFigure& figure)
{
    addToInventory(inventory.real, figure);
}

void nobBaseWarehouse::FetchWare()
{
    if(!fetch_double_protection)
        AddLeavingFigure(std::make_unique<nofWarehouseWorker>(pos, player, nullptr, true));

    fetch_double_protection = false;
}

void nobBaseWarehouse::WareLost(Ware& ware)
{
    RemoveDependentWare(ware);
    world->GetPlayer(player).GetPopulation().GarrisonWareLost(*this, ConvertShields(ware.type));
}

void nobBaseWarehouse::CancelWare(Ware*& ware)
{
    inventory.real.Add(ConvertShields(ware->type));
    helpers::extractPtr(waiting_wares, ware);
    ware = nullptr;
}

void nobBaseWarehouse::CancelFigure(noFigure* figure)
{
    auto it = helpers::findPtr(leave_house, figure);
    RTTR_Assert(it != leave_house.end());

    // Figure aus den Waiting-Wares entfernen
    AddFigure(std::move(*it), false);
    leave_house.erase(it);
}

void nobBaseWarehouse::TakeWare(Ware* ware)
{
    // Ware zur Abhängigkeitsliste hinzufügen, damit sie benachrichtigt wird, wenn dieses Lagerhaus zerstört wird
    RTTR_Assert(!helpers::contains(dependent_wares, ware));
    dependent_wares.push_back(ware);
}

void nobBaseWarehouse::OrderTroops(nobMilitary& goal, std::array<unsigned, NUM_SOLDIER_RANKS>& counts, unsigned& max)
{
    unsigned start, limit;
    int step;

    if(world->GetPlayer(player).GetMilitarySetting(1) >= MILITARY_SETTINGS_SCALE[1] / 2)
    {
        // Ränge durchgehen, absteigend, starke zuerst
        start = SOLDIER_JOBS.size();
        step = -1;
        limit = 0;
    } else
    {
        // Ränge durchgehen, aufsteigend, schwache zuerst
        start = 1;
        step = 1;
        limit = SOLDIER_JOBS.size() + 1;
    }

    for(unsigned i = start; i != limit && max; i += step)
    {
        const Job curRank = SOLDIER_JOBS[i - 1];
        // Vertreter der Ränge ggf rausschicken
        while(inventory[curRank] && max && counts[i - 1])
        {
            auto soldier = std::make_unique<nofPassiveSoldier>(pos, player, &goal, &goal, i - 1);
            inventory.real.Remove(curRank);
            if(inventory.real[jobEnumToAmoredSoldierEnum(curRank)] > 0)
            {
                inventory.real.Remove(jobEnumToAmoredSoldierEnum(curRank));
                soldier->SetArmor(true);
            }
            goal.GotWorker(curRank, *soldier);
            AddLeavingFigure(std::move(soldier));
            // Leaves the stock of soldiers for good (economy statistic)
            world->GetPlayer(player).CountSoldiersUsed(1);
            --max;
            --counts[i - 1];
        }
    }
}

unsigned nobBaseWarehouse::CountOwnSoldiers() const
{
    unsigned result = GetNumSoldiers() + GetNumTroopsOnMission() + (defender_ ? 1u : 0u);
    for(const unsigned count : reserve_soldiers_available)
        result += count;
    return result + static_cast<unsigned>(helpers::count_if(dependent_figures, [](const noFigure* figure) {
               return figure->IsSoldier();
           }));
}

bool nobBaseWarehouse::LoseSoldier()
{
    GamePlayer& owner = world->GetPlayer(player);
    for(unsigned rank = 0; rank < SOLDIER_JOBS.size(); ++rank)
    {
        const Job job = SOLDIER_JOBS[rank];
        const ArmoredSoldier armored = jobEnumToAmoredSoldierEnum(job);
        // Zuerst einer ohne Rüstung
        bool hadArmor;
        if(inventory.real[job] > 0)
        {
            hadArmor = inventory.real[armored] >= inventory.real[job];
            inventory.Remove(job);
            if(hadArmor)
                inventory.Remove(armored);
        } else if(reserve_soldiers_available[rank] > 0)
        {
            hadArmor = reserve_soldiers_available_with_armor[rank] >= reserve_soldiers_available[rank];
            --reserve_soldiers_available[rank];
            if(hadArmor)
                --reserve_soldiers_available_with_armor[rank];
        } else
            continue;
        owner.DecreaseInventoryJob(job, 1);
        if(hadArmor)
            owner.DecreaseInventoryJob(armored, 1);
        return true;
    }
    return false;
}

nofAggressiveDefender* nobBaseWarehouse::SendAggressiveDefender(nofAttacker& attacker)
{
    // Sind noch Soldaten da?
    unsigned char rank;
    for(rank = SOLDIER_JOBS.size(); rank > 0; --rank) //-V1029
    {
        if(inventory[SOLDIER_JOBS[rank - 1]])
            break;
    }

    // Wenn kein Soldat mehr da ist --> 0 zurückgeben
    if(!rank)
        return nullptr;

    // Dann den Stärksten rausschicken
    auto soldier = std::make_unique<nofAggressiveDefender>(pos, player, *this, rank - 1, attacker);
    nofAggressiveDefender& soldierRef = *soldier;
    inventory.real.Remove(SOLDIER_JOBS[rank - 1]);
    if(inventory.real[jobEnumToAmoredSoldierEnum(soldier->GetJobType())] > 0)
    {
        soldier->SetArmor(true);
        inventory.real.Remove(jobEnumToAmoredSoldierEnum(soldier->GetJobType()));
    }
    AddLeavingFigure(std::move(soldier));

    troops_on_mission.push_back(&soldierRef);

    return &soldierRef;
}

void nobBaseWarehouse::SoldierLost(nofSoldier* soldier)
{
    // Soldat konnte nicht (mehr) kommen --> rauswerfen
    RTTR_Assert(dynamic_cast<nofActiveSoldier*>(soldier));
    RTTR_Assert(helpers::contains(troops_on_mission, static_cast<nofActiveSoldier*>(soldier)));
    troops_on_mission.remove(static_cast<nofActiveSoldier*>(soldier));
}

void nobBaseWarehouse::AddActiveSoldier(std::unique_ptr<nofActiveSoldier> soldier)
{
    inventory.Add(soldier->GetJobType());
    if(soldier->HasArmor())
        inventory.Add(jobEnumToAmoredSoldierEnum(soldier->GetJobType()));

    // Evtl. geht der Soldat wieder in die Reserve
    RefreshReserve(soldier->GetRank());

    // Truppen prüfen in allen Häusern
    world->GetPlayer(player).RegulateAllTroops();

    // Returned home
    if(soldier.get() == defender_)
        ResetDefender();
    else
    {
        // Ggf. war er auf Mission
        RTTR_Assert(helpers::contains(troops_on_mission, soldier.get()));
        troops_on_mission.remove(soldier.get());
    }

    // und Soldat vernichten
    soldier->ResetHome();
    GetEvMgr().AddToKillList(std::move(soldier));
}

std::unique_ptr<nofDefender> nobBaseWarehouse::ProvideDefender(nofAttacker& attacker)
{
    // Ränge zählen
    unsigned rank_count = 0;

    for(unsigned i = 0; i < SOLDIER_JOBS.size(); ++i)
    {
        if(inventory[SOLDIER_JOBS[i]] || reserve_soldiers_available[i])
            ++rank_count;
    }

    if(rank_count)
    {
        // Gewünschten Rang an Hand der Militäreinstellungen ausrechnen, je nachdem wie stark verteidigt werden soll
        unsigned rank = (rank_count - 1) * world->GetPlayer(player).GetMilitarySetting(1) / MILITARY_SETTINGS_SCALE[1];

        // Gewünschten Rang suchen
        unsigned r = 0;
        for(unsigned i = 0; i < SOLDIER_JOBS.size(); ++i)
        {
            // andere Soldaten bevorzugen
            if(inventory[SOLDIER_JOBS[i]])
            {
                if(r == rank)
                {
                    // diesen Soldaten wollen wir
                    auto defender = std::make_unique<nofDefender>(pos, player, *this, i, attacker);
                    inventory.real.Remove(SOLDIER_JOBS[i]);
                    if(inventory.real[jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[i])] > 0)
                    {
                        defender->SetArmor(true);
                        inventory.real.Remove(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[i]));
                    }
                    return defender;
                }
                ++r;
            } else if(reserve_soldiers_available[i])
            {
                if(r == rank)
                {
                    // diesen Soldaten wollen wir
                    auto defender = std::make_unique<nofDefender>(pos, player, *this, i, attacker);
                    --reserve_soldiers_available[i];
                    // bei der visuellen Warenanzahl wieder hinzufügen, da er dann wiederrum von der abgezogen wird,
                    // wenn er rausgeht und es so ins minus rutschen würde
                    inventory.visual.Add(SOLDIER_JOBS[i]);
                    if(reserve_soldiers_available_with_armor[i] > 0)
                    {
                        defender->SetArmor(true);
                        --reserve_soldiers_available_with_armor[i];
                        inventory.visual.Add(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[i]));
                    }
                    return defender;
                }
                ++r;
            }
        }
    }

    // If no soldier was found take a soldier that is about to leave (to another building)
    for(auto it = leave_house.begin(); it != leave_house.end(); ++it)
    {
        if((*it)->GetGOT() == GO_Type::NofPassivesoldier)
        {
            std::unique_ptr<nofSoldier> soldier = boost::static_pointer_cast<nofSoldier>(std::move(*it));

            leave_house.erase(it); // Only allowed in the loop as we return now
            soldier->Abrogate();

            auto defender = std::make_unique<nofDefender>(pos, player, *this, soldier->GetRank(), attacker);
            defender->SetArmor(soldier->HasArmor());
            soldier->Destroy();
            return defender;
        }
    }
    return nullptr;
}

bool nobBaseWarehouse::CanRecruitSoldiers()
{
    // Minimal number of helpers required according to current setting, at least 1
    const unsigned needed_helpers = std::max(1, 100 - 10 * world->GetPlayer(player).GetMilitarySetting(0));
    if(civ::usesPopulation(*world))
    {
        // Bevölkerung: Siedler ohne Arbeit in allen Behausungen, höchstens so viele Soldaten wie Plätze. Hier wartet
        // niemand auf Vorrat, deshalb reicht ein Zehntel der Reserve des Originals
        if(GetMaxRecruits() == 0
           || world->GetPlayer(player).GetPopulation().GetNumIdle(Job::Helper) < std::max(1u, needed_helpers / 10u))
            return false;
    } else if(inventory[Job::Helper] < needed_helpers)
        return false;
    return HasRecruitmentWares();
}

bool nobBaseWarehouse::HasRecruitmentWares() const
{
    const std::vector<std::vector<GoodType>>& recruitWares = civ::getActiveContent().GetRecruitmentWares();
    return std::all_of(recruitWares.begin(), recruitWares.end(),
                       [this](const std::vector<GoodType>& wares) { return CountWares(wares) > 0; });
}

unsigned nobBaseWarehouse::CountWares(const std::vector<GoodType>& wares) const
{
    unsigned result = 0;
    for(const GoodType good : wares)
        result += inventory[good];
    return result;
}

void nobBaseWarehouse::TryRecruiting()
{
    if(!recruiting_event && CanRecruitSoldiers())
        recruiting_event = GetEvMgr().AddEvent(this, RECRUITE_GF + RANDOM_RAND(RECRUITE_RANDOM_GF), 2);
}

void nobBaseWarehouse::TryStopRecruiting()
{
    // Remove existing event if we have not enough recruits/wares
    if(recruiting_event && !CanRecruitSoldiers())
        GetEvMgr().RemoveEvent(recruiting_event);
}

const Inventory& nobBaseWarehouse::GetInventory() const
{
    return inventory.visual;
}

void nobBaseWarehouse::AddToInventory(const GoodsAndPeopleCounts& what, bool addToPlayer, const WareSource source)
{
    AddToInventory(static_cast<const GoodCounts&>(what), addToPlayer, source);
    AddToInventory(static_cast<const PeopleCounts&>(what), addToPlayer);
}

void nobBaseWarehouse::AddToInventory(const GoodCounts& goods, bool addToPlayer, const WareSource source)
{
    GamePlayer& owner = world->GetPlayer(player);
    for(const auto i : helpers::enumRange<GoodType>())
    {
        if(!goods[i])
            continue;
        // Can only add canonical shields (romans)
        RTTR_Assert(i == GoodType::ShieldRomans || ConvertShields(i) != GoodType::ShieldRomans);

        inventory.Add(i, goods[i]);
        if(addToPlayer)
            owner.IncreaseInventoryWare(i, goods[i], source);
        CheckUsesForNewWare(i);
    }
}

unsigned nobBaseWarehouse::TakeWares(const GoodType good, const unsigned maxCount, const WareUse use)
{
    RTTR_Assert(ConvertShields(good) == good);
    const unsigned count = std::min(maxCount, inventory[good]);
    if(count == 0)
        return 0;
    inventory.Remove(good, count);
    world->GetPlayer(player).DecreaseInventoryWare(good, count, use);
    // Weapons or beer might be gone now
    TryStopRecruiting();
    return count;
}

void nobBaseWarehouse::AddToInventory(const PeopleCounts& people, bool addToPlayer)
{
    GamePlayer& owner = world->GetPlayer(player);
    for(const auto i : helpers::enumRange<Job>())
    {
        if(!people[i])
            continue;
        // Boatcarriers are added as carriers and boat individually
        RTTR_Assert(i != Job::BoatCarrier);

        inventory.Add(i, people[i]);
        if(addToPlayer)
            owner.IncreaseInventoryJob(i, people[i]);

        if(isSoldier(i))
        {
            const auto armoredSoldier = jobEnumToAmoredSoldierEnum(i);
            if(people[armoredSoldier])
            {
                inventory.Add(armoredSoldier, people[armoredSoldier]);
                if(addToPlayer)
                    owner.IncreaseInventoryJob(armoredSoldier, people[armoredSoldier]);
            }
        }
        CheckJobsForNewFigure(i);
    }
}

bool nobBaseWarehouse::IsRecruitedWithoutTool(const Job job) const
{
    // Tool reform (civilization mode): Every helper can take a job in a building, the tools are used in the buildings
    return civ::isEnabled(*world) && civ::getActiveContent().IsRecruitedWithoutTool(job);
}

bool nobBaseWarehouse::CanRecruit(const Job job) const
{
    if(const auto& requiredTool = JOB_CONSTS[job].tool)
    {
        // Do we have a helper and a tool (if required)?
        return inventory[Job::Helper] > 0
               && (*requiredTool == GoodType::Nothing || IsRecruitedWithoutTool(job) || inventory[*requiredTool] > 0);
    } else // Cannot recruit
        return false;
}

bool nobBaseWarehouse::TryRecruitJob(const Job job)
{
    RTTR_Assert(!helpers::contains(SOLDIER_JOBS, job) && job != Job::PackDonkey);
    if(!CanRecruit(job))
        return false;

    auto& owner = world->GetPlayer(player);

    const GoodType requiredTool = *JOB_CONSTS[job].tool; // Validity checked in CanRecruit
    if(requiredTool != GoodType::Nothing && !IsRecruitedWithoutTool(job))
    {
        inventory.Remove(requiredTool);
        owner.DecreaseInventoryWare(requiredTool, 1, WareUse::Tool);
    }

    inventory.Remove(Job::Helper);
    owner.DecreaseInventoryJob(Job::Helper, 1);
    owner.CountHelperRecruited();

    inventory.Add(job);
    owner.IncreaseInventoryJob(job, 1);
    return true;
}

void nobBaseWarehouse::ConvertToHelpers(const Job job, const unsigned count)
{
    RTTR_Assert(inventory.real[job] >= count);
    GamePlayer& owner = world->GetPlayer(player);
    inventory.real.Remove(job, count);
    inventory.real.Add(Job::Helper, count);
    // Workers who are about to leave are still part of the visual inventory
    const unsigned visualCount = std::min(count, inventory.visual[job]);
    inventory.visual.Remove(job, visualCount);
    inventory.visual.Add(Job::Helper, visualCount);
    owner.DecreaseInventoryJob(job, count);
    owner.IncreaseInventoryJob(Job::Helper, count);
}

void nobBaseWarehouse::ConvertWorkersForToolReform()
{
    if(!civ::isEnabled(*world) || !civ::getActiveContent().HasToolReform())
        return;
    GamePlayer& owner = world->GetPlayer(player);
    for(const auto job : helpers::enumRange<Job>())
    {
        const unsigned count = inventory.real[job];
        if(count == 0 || job == Job::Helper || !IsRecruitedWithoutTool(job))
            continue;
        // The workers came with their tools: These are used in the buildings now
        const GoodType tool = *JOB_CONSTS[job].tool;
        ConvertToHelpers(job, count);
        if(tool != GoodType::Nothing)
        {
            inventory.Add(tool, count);
            owner.IncreaseInventoryWare(tool, count, WareSource::Returned);
        }
    }
}

InventorySetting nobBaseWarehouse::GetInventorySettingVisual(const Job job) const
{
    return inventorySettingsVisual[(job == Job::BoatCarrier) ? Job::Helper : job];
}

InventorySetting nobBaseWarehouse::GetInventorySettingVisual(const GoodType ware) const
{
    return inventorySettingsVisual[ConvertShields(ware)];
}

InventorySetting nobBaseWarehouse::GetInventorySetting(const Job job) const
{
    return inventorySettings[(job == Job::BoatCarrier) ? Job::Helper : job];
}

InventorySetting nobBaseWarehouse::GetInventorySetting(const GoodType ware) const
{
    return inventorySettings[ConvertShields(ware)];
}

void nobBaseWarehouse::SetInventorySettingVisual(const boost_variant2<GoodType, Job>& what, InventorySetting state)
{
    state.MakeValid();
    visit([this, state](auto type) { inventorySettingsVisual[type] = state; }, what);

    NotifyListeners(1);
}

void nobBaseWarehouse::SetInventorySetting(const boost_variant2<GoodType, Job>& what, InventorySetting state)
{
    state.MakeValid();
    InventorySetting& selectedSetting =
      visit([this](auto type) -> InventorySetting& { return inventorySettings[type]; }, what);

    InventorySetting oldState = selectedSetting;
    selectedSetting = state;

    // Bei anderen Spielern als dem lokalen, der das in Auftrag gegeben hat, müssen die visuellen ebenfalls
    // geändert werden oder auch bei Replays
    if(GAMECLIENT.IsReplayModeOn() || GAMECLIENT.GetPlayerId() != player)
        SetInventorySettingVisual(what, state);

    if(holds_alternative<GoodType>(what) && oldState.IsSet(EInventorySetting::Stop)
       && !state.IsSet(EInventorySetting::Stop))
    {
        // Evtl gabs verlorene Waren, die jetzt in das HQ wieder reinkönnen
        world->GetPlayer(player).FindClientForLostWares();
    } // No else here!
    if(!oldState.IsSet(EInventorySetting::Send) && state.IsSet(EInventorySetting::Send))
    {
        // Sind Waren vorhanden, die ausgelagert werden müssen und ist noch kein Auslagerungsevent vorhanden --> neues
        // anmelden
        auto getWaresOrJobs = [this](auto type) { return inventory[type]; };
        if(!empty_event && visit(getWaresOrJobs, what))
            empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);
    } else if(!oldState.IsSet(EInventorySetting::Collect) && state.IsSet(EInventorySetting::Collect))
    {
        // Sollen Waren eingelagert werden? Dann müssen wir neue bestellen
        if(!store_event)
            store_event = GetEvMgr().AddEvent(this, STORE_INTERVAL, 4);
    }
    NotifyListeners(1);
}

void nobBaseWarehouse::SetAllInventorySettings(const bool isJob, const std::vector<InventorySetting>& states)
{
    bool isUnstopped = false;
    bool isCollectSet = false;

    const unsigned numElements = isJob ? inventorySettings.people.size() : inventorySettings.goods.size();
    RTTR_Assert(states.size() == numElements);
    InventorySetting* settings = isJob ? inventorySettings.people.begin() : inventorySettings.goods.begin();

    for(InventorySetting state : states)
    {
        state.MakeValid();
        *(settings++) = state;
        isUnstopped |= !state.IsSet(EInventorySetting::Stop);
        isCollectSet |= state.IsSet(EInventorySetting::Collect);
    }

    // Evtl gabs verlorene Waren, die jetzt in das HQ wieder reinkönnen
    if(isUnstopped)
        world->GetPlayer(player).FindClientForLostWares();
    // no else!
    // Sind Waren vorhanden, die ausgelagert werden müssen und ist noch kein Auslagerungsevent vorhanden --> neues
    // anmelden
    if(AreWaresToEmpty() && !empty_event)
        empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);
    // Sollen Waren eingelagert werden? Dann müssen wir neue bestellen
    if(isCollectSet && !store_event)
        store_event = GetEvMgr().AddEvent(this, STORE_INTERVAL, 4);
}

bool nobBaseWarehouse::IsWareDependent(const Ware& ware)
{
    return helpers::contains(dependent_wares, &ware);
}

bool nobBaseWarehouse::AreWaresToEmpty() const
{
    // Prüfen, ob Warentyp ausgelagert werden soll und ob noch Waren davon vorhanden sind
    // Waren überprüfen
    for(const auto i : helpers::enumRange<GoodType>())
    {
        if(GetInventorySetting(i).IsSet(EInventorySetting::Send) && inventory[i])
            return true;
    }

    // Figuren überprüfen
    for(const auto i : helpers::enumRange<Job>())
    {
        if(GetInventorySetting(i).IsSet(EInventorySetting::Send) && inventory[i])
            return true;
    }

    return false;
}

bool nobBaseWarehouse::DefendersAvailable() const
{
    const auto isNonZero = [](const unsigned ct) { return ct != 0; };
    if(helpers::contains_if(reserve_soldiers_available, isNonZero))
        return true;
    for(Job job : SOLDIER_JOBS)
    {
        if(inventory[job])
            return true;
    }

    return false;
}

void nobBaseWarehouse::SetReserveVisual(const unsigned rank, const unsigned count)
{
    reserve_soldiers_claimed_visual[rank] = count;
}

void nobBaseWarehouse::SetRealReserve(const unsigned rank, const unsigned count)
{
    reserve_soldiers_claimed_real[rank] = count;

    // Replay oder anderer Spieler? Dann die visuellen auch erhöhen
    if(GAMECLIENT.IsReplayModeOn() || GAMECLIENT.GetPlayerId() != player)
        reserve_soldiers_claimed_visual[rank] = count;

    // Geforderte Soldaten ggf. einbeziehen
    RefreshReserve(rank);
}

void nobBaseWarehouse::RefreshReserve(unsigned rank)
{
    // Zuviele oder zuwenig Soldaten einkassiert?
    if(reserve_soldiers_available[rank] < reserve_soldiers_claimed_real[rank])
    {
        // Zuwenig --> gucken,ob wir noch mehr einkassieren können
        if(inventory[SOLDIER_JOBS[rank]])
        {
            // ja, dann nehmen wir mal noch soviele wie nötig und möglich
            unsigned add = std::min(inventory[SOLDIER_JOBS[rank]],                                           // möglich
                                    reserve_soldiers_claimed_real[rank] - reserve_soldiers_available[rank]); // nötig

            const unsigned armor = std::min(add, inventory[jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[rank])]);

            // Bei der Reserve hinzufügen
            reserve_soldiers_available[rank] += add;
            reserve_soldiers_available_with_armor[rank] += armor;
            // vom Warenbestand abziehen
            inventory.Remove(SOLDIER_JOBS[rank], add);
            inventory.Remove(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[rank]), armor);
        }
    } else if(reserve_soldiers_available[rank] > reserve_soldiers_claimed_real[rank])
    {
        // Zuviele, dann wieder welche freigeben
        unsigned subtract = reserve_soldiers_available[rank] - reserve_soldiers_claimed_real[rank];
        unsigned subtractArmor = 0u;
        if(reserve_soldiers_available_with_armor[rank] > reserve_soldiers_claimed_real[rank])
            subtractArmor = reserve_soldiers_available_with_armor[rank] - reserve_soldiers_claimed_real[rank];

        // Bei der Reserve abziehen
        reserve_soldiers_available[rank] -= subtract;
        reserve_soldiers_available_with_armor[rank] -= subtractArmor;
        // beim Warenbestand hinzufügen
        inventory.Add(SOLDIER_JOBS[rank], subtract);
        inventory.Add(jobEnumToAmoredSoldierEnum(SOLDIER_JOBS[rank]), subtractArmor);
        // if the rank is supposed to be send away, do it!
        CheckOuthousing(SOLDIER_JOBS[rank]);
        // Ggf. Truppen in die Militärgebäude schicken
        world->GetPlayer(player).RegulateAllTroops();
    }
    // ansonsten ists gleich und alles ist in Ordnung!
}

void nobBaseWarehouse::CheckOuthousing(const boost_variant2<GoodType, Job>& what)
{
    // Check if we need to send this ware or figure and register an event for this
    // If we already have an event, we don't need to do anything
    if(empty_event)
        return;

    const InventorySetting setting =
      visit(composeVisitor(
              [this](Job job) { // Bootsträger in Träger umwandeln, der evtl dann raus soll
                  return GetInventorySetting((job == Job::BoatCarrier) ? Job::Helper : job);
              },
              [this](GoodType good) { return GetInventorySetting(good); }),
            what);

    if(setting.IsSet(EInventorySetting::Send))
        empty_event = GetEvMgr().AddEvent(this, empty_INTERVAL, 3);
}

bool nobBaseWarehouse::IsDependentFigure(const noFigure& fig) const
{
    return helpers::contains(dependent_figures, &fig);
}

unsigned nobBaseWarehouse::GetAvailableWaresForTrading(const GoodType gt) const
{
    // We need a helper as leader
    if(!inventory[Job::Helper])
        return 0;

    return std::min(inventory[gt], inventory[Job::PackDonkey]);
}

unsigned nobBaseWarehouse::GetAvailableFiguresForTrading(const Job job) const
{
    // We need a helper as leader
    if(!inventory[Job::Helper])
        return 0;

    if(job == Job::Helper)
        return (inventory[Job::Helper] - 1) / 2; // need one as leader
    else
        return std::min(inventory[job], inventory[Job::Helper] - 1);
}

void nobBaseWarehouse::StartTradeCaravane(const boost_variant2<GoodType, Job>& what, const unsigned count,
                                          const TradeRoute& tr, nobBaseWarehouse* goal)
{
    auto tlOwned = std::make_unique<nofTradeLeader>(pos, player, tr, this->GetPos(), goal->GetPos());
    auto& tl = *tlOwned;
    AddLeavingFigure(std::move(tlOwned));

    GamePlayer& owner = world->GetPlayer(player);

    // Create the donkeys or other people
    const bool isSoldierType = holds_alternative<Job>(what) && isSoldier(get<Job>(what));
    nofTradeDonkey* last = nullptr;
    for(unsigned i = 0; i < count; ++i)
    {
        auto next = std::make_unique<nofTradeDonkey>(pos, player, what);
        if(isSoldierType)
        {
            auto const job = get<Job>(what);
            if(inventory.real[jobEnumToAmoredSoldierEnum(job)] > 0)
            {
                next->SetArmor(true);
                inventory.real.Remove(jobEnumToAmoredSoldierEnum(job), 1);
                owner.DecreaseInventoryJob(jobEnumToAmoredSoldierEnum(job), 1);
            }
        }

        if(last)
            last->SetSuccessor(next.get());
        else
            tl.SetSuccessor(next.get());

        last = next.get();
        AddLeavingFigure(std::move(next));
    }

    // Remove leader
    inventory.real.Remove(Job::Helper);
    owner.DecreaseInventoryJob(Job::Helper, 1);

    // Also diminish the count of donkeys
    visit(composeVisitor(
            [&](const Job job) {
                // remove the jobs
                inventory.real.Remove(job, count);
                owner.DecreaseInventoryJob(job, count);
            },
            [&](const GoodType gt) {
                // Diminish the goods in the warehouse
                inventory.real.Remove(gt, count);
                owner.DecreaseInventoryWare(gt, count, WareUse::Trade);
                // now that we have removed the goods lets remove the donkeys
                inventory.real.Remove(Job::PackDonkey, count);
                owner.DecreaseInventoryJob(Job::PackDonkey, count);
            }),
          what);
}

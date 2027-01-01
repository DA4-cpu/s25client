// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofBuildingWorker.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "Ware.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "helpers/MaxEnumValue.h"
#include "helpers/serializeEnums.h"
#include "nofVillager.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>

nofBuildingWorker::nofBuildingWorker(const Job job, const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : noFigure(job, pos, player, workplace), state(State::FigureWork), workplace(workplace), was_sounding(false)
{
    RTTR_Assert(dynamic_cast<nobUsual*>(static_cast<GameObject*>(
      workplace))); // Assume we have at least a GameObject and check if it is a valid workplace
}

void nofBuildingWorker::Serialize(SerializedGameData& sgd) const
{
    noFigure::Serialize(sgd);

    sgd.PushEnum<uint8_t>(state);

    if(fs != FigureState::GoHome && fs != FigureState::Wander)
    {
        sgd.PushObject(workplace);
        sgd.PushOptionalEnum<uint16_t>(ware);
        sgd.PushBool(was_sounding);
    }
    sgd.PushUnsignedInt(static_cast<unsigned>(carryList_.size()));
    for(const GoodType good : carryList_)
        helpers::pushEnum<uint16_t>(sgd, good);
}

nofBuildingWorker::nofBuildingWorker(SerializedGameData& sgd, const unsigned obj_id)
    : noFigure(sgd, obj_id), state(sgd.Pop<State>())
{
    if(fs != FigureState::GoHome && fs != FigureState::Wander)
    {
        workplace = sgd.PopObject<nobUsual>();
        if(sgd.GetGameDataVersion() < 5)
        {
            const auto iWare = sgd.PopUnsignedChar();
            // GoodType::Nothing is moved because of adding new wares due addons
            // The old GoodType::Nothing is now GoodType::Grapes
            if(iWare == rttr::enum_cast(GoodType::Grapes))
                ware = std::nullopt;
            else
                ware = GoodType(iWare);
        } else
            ware = sgd.PopOptionalEnum<GoodType>();
        was_sounding = sgd.PopBool();
    } else
    {
        workplace = nullptr;
        ware = std::nullopt;
        was_sounding = false;
    }
    if(sgd.GetGameDataVersion() >= 24)
    {
        carryList_.resize(sgd.PopUnsignedInt());
        for(GoodType& good : carryList_)
            good = helpers::popEnum<GoodType>(sgd);
    }
}

void nofBuildingWorker::ProducedWare()
{
    carryList_.clear();
    if(!ware || !workplace)
        return;
    const civ::Products* products = GetCivProducts();
    if(products && !products->recipes.empty())
    {
        // Gruppen: Jedes Produkt der Gruppe kommt einen Schritt weiter. Wer draußen arbeitet (Sammler, Plantage), hat
        // noch keine Gruppe gewählt, wenn es dort nur eine gibt. Sonst gilt die vom Losgehen; sie bleibt eingetragen,
        // damit das Fenster des Gebäudes sie zeigt
        const std::optional<unsigned> recipe = workplace->GetChosenRecipe();
        const bool isChosenOutside = recipe && ChoosesRecipeOutside();
        if(isChosenOutside)
            StartRecipe(*products, *recipe);
        else if(!recipe)
            ChooseRecipe(*products, false);
        carryList_ = workplace->TakeRecipeProducts(*ware, GetFelledTree(), GetHuntedAnimal(), GetHarvestPercent());
        if(isChosenOutside)
            workplace->SetChosenRecipe(recipe);
        ware = std::nullopt;
        if(!carryList_.empty())
            ware = carryList_.front();
    } else
    {
        // Every product of the work step is the same ware. None: the saved work steps of the ware do not suffice yet
        // (output ratio below 1, ware costing several steps)
        carryList_.assign(workplace->TakeNumProducts(*ware, GetHarvestPercent()), *ware);
        if(carryList_.empty())
            ware = std::nullopt;
    }
    // Eine einzige Ware: keine Liste (GetWaresToCarryOut trägt die Ware allein)
    if(carryList_.size() == 1u)
        carryList_.clear();
}

void nofBuildingWorker::AbrogateWorkplace()
{
    if(workplace)
    {
        workplace->WorkerLost();
        workplace = nullptr;
    }
}

void nofBuildingWorker::Draw(DrawPoint drawPt)
{
    switch(state)
    {
        case State::FigureWork:
        case State::HunterChasing:
        case State::HunterWalkingToCadaver:
        case State::HunterFindingShootingpoint:
        case State::SkinnerWalkingToCarcass: DrawWalking(drawPt); break;
        case State::Grazing:
        case State::Work:
        case State::HunterShooting:
        case State::HunterEviscerating:
        case State::HunterWaitingForAnimalReady:
        case State::SkinnerSkinningCarcass:
        case State::CatapultTargetBuilding:
        case State::CatapultBackoff: DrawWorking(drawPt); break;
        case State::CarryoutWare: DrawWalkingWithWare(drawPt); break;
        case State::WalkingHome:
        case State::EnterBuilding:
            if(ware)
                DrawWalkingWithWare(drawPt);
            else
                DrawWalking(drawPt);
            break;
        default: DrawOtherStates(drawPt); break;
    }
}

void nofBuildingWorker::Walked()
{
    switch(state)
    {
        case State::EnterBuilding:
        {
            // Hab ich noch ne Ware in der Hand?

            if(ware && LeaveWareInBuilding())
            {
                ware = std::nullopt;
                TryToWork();
            } else if(ware)
            {
                // dann war draußen kein Platz --> ist jetzt evtl Platz?
                WaitForSpaceAtFlag();
            } else
            {
                // Anfangen zu Arbeiten
                TryToWork();
            }
        }
        break;
        case State::CarryoutWare:
        {
            // Alles weitere übernimmt nofBuildingWorker
            WorkingReady();
        }
        break;
        default: WalkedDerived();
    }
}

void nofBuildingWorker::WorkingReady()
{
    // wir arbeiten nicht mehr
    workplace->is_working = false;

    // Trage ich eine Ware?
    if(ware)
    {
        // Ist noch Platz an der Fahne (auch für die weiteren Produkte des Arbeitsschritts)?
        // Sonst wird die Ware wieder mit hinein genommen und auf Platz gewartet.
        // Mehr als eine volle Fahne wird nacheinander abgelegt
        std::vector<GoodType> waresToPut = GetWaresToCarryOut();
        const unsigned numNow = GetNumWaresToPutNow(waresToPut.size());
        if(HasSpaceForWaresAtFlag())
        {
            for(unsigned i = 0; i < numNow; ++i)
                PutWareAtFlag(waresToPut[i]);
            waresToPut.erase(waresToPut.begin(), waresToPut.begin() + numNow);
            if(waresToPut.empty())
            {
                // Tragen nun keine Ware mehr
                ware = std::nullopt;
                carryList_.clear();
            } else
            {
                carryList_ = std::move(waresToPut);
                ware = carryList_.front();
            }
        }
    }

    // Wieder reingehen
    StartWalking(Direction::NorthWest);
    state = State::EnterBuilding;
}

unsigned nofBuildingWorker::GetNumWaresToPutNow(const std::size_t numWares)
{
    // Höchstens so viele, wie er an eine leere Flagge legen darf (rttr:SetFlagWorkLimit, ohne Angabe die ganze Flagge).
    // Bis 2026-12-22 stand hier die ganze Flagge (8): Mit 8 oder mehr Waren in der Hand und einem Platz, der frei
    // bleibt, passte es nie, und das Gebäude stand für immer mit „Fahne voll“ still. Beispiel: Die Farm mit Sense
    // erntet manchmal 3 Wheat, dazu 3 Thatch und 3 WheatSeed, zusammen 9 Waren
    const std::size_t limit = civ::getActiveContent().GetFlagWorkLimit();
    return static_cast<unsigned>(std::max<std::size_t>(std::min(numWares, limit), 1u));
}

std::vector<GoodType> nofBuildingWorker::GetWaresToCarryOut() const
{
    std::vector<GoodType> result;
    if(!ware)
        return result;
    if(!carryList_.empty())
        return carryList_;
    // Mehrere Waren stehen in carryList_ (ProducedWare); ohne Liste trägt der Arbeiter nur die eine Ware
    result.push_back(*ware);
    return result;
}

bool nofBuildingWorker::HasSpaceForWaresAtFlag() const
{
    // Civilization mode: places of the flag stay free for wares passing by (construction material), see
    // rttr:SetFlagWorkLimit
    const unsigned keptFree = 8u - civ::getActiveContent().GetFlagWorkLimit();
    return workplace->GetFlag()->GetNumFreeSpaces() >= GetNumWaresToPutNow(GetWaresToCarryOut().size()) + keptFree;
}

void nofBuildingWorker::PutWareAtFlag(const GoodType good)
{
    // Zivilisationsmodus: Saatgut, das die Plantage selbst braucht, nimmt er wieder mit hinein
    if(workplace->KeepOwnSeed(good))
    {
        GamePlayer& owner = world->GetPlayer(player);
        owner.IncreaseInventoryWare(good, 1, WareSource::Production);
        owner.CountProducedBy(workplace->GetBuildingType(), good);
        workplace->CountWare(WorkTimeMeasure::WareFlow::Made, good);
        owner.IncreaseMerchandiseStatistic(good);
        return;
    }
    // Bevölkerung: Wer hier wohnt, nimmt seinen Anteil gleich vom eigenen Ertrag
    if(civ::usesPopulation(*world) && world->GetPlayer(player).GetPopulation().KeepOwnProduct(*workplace, good))
    {
        GamePlayer& owner = world->GetPlayer(player);
        owner.IncreaseInventoryWare(good, 1, WareSource::Production);
        owner.CountProducedBy(workplace->GetBuildingType(), good);
        workplace->CountWare(WorkTimeMeasure::WareFlow::Made, good);
        owner.IncreaseMerchandiseStatistic(good);
        owner.DecreaseInventoryWare(good, 1, WareUse::Household);
        workplace->CountWare(WorkTimeMeasure::WareFlow::Residents, good);
        return;
    }
    noFlag* flag = workplace->GetFlag();
    // Ware erzeugen
    auto real_ware = std::make_unique<Ware>(good, nullptr, flag);
    real_ware->WaitAtFlag(flag);
    // Inventur entsprechend erhöhen, dabei Schilder unterscheiden!
    GoodType ware_type = ConvertShields(real_ware->type);
    world->GetPlayer(player).IncreaseInventoryWare(ware_type, 1, WareSource::Production);
    world->GetPlayer(player).CountProducedBy(workplace->GetBuildingType(), ware_type);
    // Messung der Arbeitszeit des Gebäudes: hergestellte Waren (F-111)
    workplace->CountWare(WorkTimeMeasure::WareFlow::Made, ware_type);
    // Zivilisationsmodus: Sie bleibt an der Fahne, bis ein Käufer oder ein Lagerträger sie holt (civ::Haulage)
    if(!civ::usesPorters(*world))
    {
        // Abnehmer für Ware finden
        real_ware->SetGoal(world->GetPlayer(player).FindClientForWare(*real_ware));
        // Ware soll ihren weiteren Weg berechnen
        real_ware->RecalcRoute();
    }
    // Ware ablegen
    flag->AddWare(std::move(real_ware));
    // Warenstatistik erhöhen
    world->GetPlayer(this->player).IncreaseMerchandiseStatistic(ware_type);
}

bool nofBuildingWorker::TryToFetch(const nobUsual::WorkerFetches fetches)
{
    if(!civ::usesPorters(*world))
        return false;
    state = State::WaitingForWaresOrProductionStopped;
    workplace->FetchForNextStep(fetches);
    return state == State::Fetching;
}

void nofBuildingWorker::StartFetching()
{
    RTTR_Assert(state == State::WaitingForWaresOrProductionStopped);
    state = State::Fetching;
    // Solange er unterwegs ist, wartet er auf kein Ereignis. Wer draußen arbeitet (nofFarmhand), geht am Ende seiner
    // Wartezeit los: Ihr Ereignis löscht das Spiel gleich danach. Speichern und Sterben lasen es sonst noch einmal
    current_ev = nullptr;
    workplace->StartNotWorking();
}

void nofBuildingWorker::BackFromFetching()
{
    RTTR_Assert(state == State::Fetching);
    state = State::WaitingForWaresOrProductionStopped;
    TryToWork();
}

bool nofBuildingWorker::TryToRest()
{
    nofVillager* const villager = workplace ? TakeBreak(*workplace) : nullptr;
    if(!villager)
        return false;
    state = State::OnBreak;
    // Wie in StartFetching: Ein Ereignis, das gerade läuft, löscht das Spiel gleich danach
    current_ev = nullptr;
    workplace->StartNotWorking();
    villager->StartBreak();
    return true;
}

void nofBuildingWorker::TakeBreakWhileWaiting()
{
    if(!workplace || IsGoingHome())
        return;
    // Beim Warten zwischen zwei Versuchen (Waiting1) läuft kein Arbeitsschritt. Der Späher im Turm wartet immer
    const bool isWaiting =
      state == State::WaitingForWaresOrProductionStopped || state == State::WaitForWareSpace
      || (state == State::Waiting1 && (!workplace->IsWorkStepRunning() || GetGOT() == GO_Type::NofScoutLookouttower));
    if(!isWaiting)
        return;
    const GameEvent* ev = current_ev;
    if(TryToRest())
        GetEvMgr().RemoveEvent(ev);
}

void nofBuildingWorker::BreakOver()
{
    RTTR_Assert(state == State::OnBreak);
    if(ware)
        WaitForSpaceAtFlag();
    else
    {
        state = State::WaitingForWaresOrProductionStopped;
        TryToWork();
    }
}

void nofBuildingWorker::WaitForSpaceAtFlag()
{
    state = State::WaitForWareSpace;
    if(HasSpaceForWaresAtFlag())
        FreePlaceAtFlag();
    // Ab jetzt warten, d.h. nicht mehr arbeiten --> schlecht für die Produktivität (Grund: Fahne voll).
    // Ging er gleich wieder hinaus (Platz frei), arbeitet er weiter
    if(state == State::WaitForWareSpace)
        workplace->StartNotWorking(true);
}

bool nofBuildingWorker::DieAtWork()
{
    if(!workplace || IsGoingHome()
       || (state != State::Waiting1 && state != State::Waiting2 && state != State::WaitingForWaresOrProductionStopped
           && state != State::WaitForWareSpace))
        return false;
    GetEvMgr().RemoveEvent(current_ev);
    WorkAborted();
    AbrogateWorkplace();
    state = State::FigureWork;
    Die();
    return true;
}

bool nofBuildingWorker::LeaveStoppedWork()
{
    if(!workplace || IsGoingHome() || state != State::WaitingForWaresOrProductionStopped)
        return false;
    GetEvMgr().RemoveEvent(current_ev);
    WorkAborted();
    noRoadNode& here = *workplace;
    AbrogateWorkplace();
    state = State::FigureWork;
    cur_rs = nullptr;
    rs_pos = 0;
    goal_ = nullptr;
    if(noBaseBuilding* home = world->GetPlayer(player).FindHomeFor(*this, here))
    {
        SetGoalHome(*home);
        WalkToGoal();
    } else
    {
        StartWandering();
        Wander();
    }
    return true;
}

void nofBuildingWorker::VanishWhileFetching()
{
    RTTR_Assert(state == State::Fetching);
    workplace = nullptr;
    state = State::FigureWork;
    GetEvMgr().AddToKillList(world->RemoveFigure(pos, *this));
}

void nofBuildingWorker::TryToWork()
{
    // Zeit für eine Pause: Er geht nach dem vollständigen Arbeitsschritt (T107 „Pendeln“)
    if(TryToRest())
        return;
    // Zivilisationsmodus: Er holt erst nach dem vollständigen Arbeitsschritt, was für den nächsten fehlt. Die Zeit für
    // den Weg kommt zu waitTime, workTime und waitAfterTime dazu (Nutzer, 2026-12-25)
    // Kann er auch ohne die Waren arbeiten (die Plantage erntet), geht er nur für ein Werkzeug
    if(civ::usesPorters(*world)
       && TryToFetch(!workplace->WaresAvailable() && AreWaresAvailable() ? nobUsual::WorkerFetches::Tools :
                                                                           nobUsual::WorkerFetches::NextStep))
        return;
    // Tool reform (civilization mode): Without the tools the building may not work at all, with them the tools wear
    // out with every work step and set its speed
    if(!workplace->IsProductionStopped() && AreWaresAvailable() && workplace->BeginWorkStep())
    {
        // Civilization mode: an order of its product is processed when the step starts (several products: when chosen)
        civ::startedWorkStep(*world, *workplace);
        state = State::Waiting1;
        // Work outside the building keeps its duration (it fits to animations and objects like falling trees), so
        // the waiting time is changed for both
        const unsigned outsideWork = GetOutsideWorkLength();
        const unsigned scaledLength = workplace->ScaleWorkDuration(
          civ::getActiveContent().GetWorkTimes(workplace->GetBuildingType()).wait + outsideWork);
        current_ev = GetEvMgr().AddEvent(this,
                                         (GetGOT() == GO_Type::NofCatapultman) ?
                                           CATAPULT_WAIT1_LENGTH :
                                           std::max(scaledLength, outsideWork + 1u) - outsideWork,
                                         1);
        workplace->BeginMeasuredStep();
    } else
    {
        state = State::WaitingForWaresOrProductionStopped;
        // Nun arbeite ich nich mehr
        workplace->StartNotWorking();
    }
}

bool nofBuildingWorker::AreWaresAvailable() const
{
    return workplace->WaresAvailable();
}

void nofBuildingWorker::GotWareOrProductionAllowed()
{
    // Falls man auf Waren wartet, kann man dann anfangen zu arbeiten
    if(state == State::WaitingForWaresOrProductionStopped)
    {
        // anfangen zu arbeiten
        TryToWork();
    } else if(workplace)
        workplace->RefreshWorkMode(); // Messung: Der Grund des Wartens kann sich geändert haben
}

void nofBuildingWorker::GoalReached()
{
    // Tür zumachen (ist immer bis zu Erstbesetzung offen)
    workplace->CloseDoor();
    // Gebäude Bescheid sagen, dass ich da bin
    workplace->WorkerArrived();

    WorkplaceReached();

    // ggf. anfangen zu arbeiten
    TryToWork();
}

bool nofBuildingWorker::FreePlaceAtFlag()
{
    // Hinaus gehen, um Ware abzulegen, falls wir auf einen freien Platz warten
    // (mit mehreren Waren müssen genug Plätze für alle frei sein)
    if(state == State::WaitForWareSpace && HasSpaceForWaresAtFlag())
    {
        StartWalking(Direction::SouthEast);
        state = State::CarryoutWare;
        return true;
    } else
        return false;
}
void nofBuildingWorker::LostWork()
{
    switch(state)
    {
        default: break;
        case State::OnBreak:
        {
            workplace = nullptr;
            ware = std::nullopt;
            carryList_.clear();
            state = State::FigureWork;
            LoseWorkOnBreak();
            return;
        }
        case State::FigureWork:
        {
            // Auf Wegen nach Hause gehen
            GoHome();
        }
        break;
        case State::Waiting1:
        case State::Waiting2:
        case State::Work:
        case State::WaitingForWaresOrProductionStopped:
        case State::WaitForWareSpace:
        case State::HunterShooting:
        case State::HunterEviscerating:
        case State::HunterWaitingForAnimalReady:
        case State::SkinnerSkinningCarcass:
        case State::CatapultTargetBuilding:
        case State::CatapultBackoff:
        case State::Grazing:
        {
            // Bisheriges Event abmelden, da die Arbeit unterbrochen wird
            GetEvMgr().RemoveEvent(current_ev);

            // Bescheid sagen, dass Arbeit abgebrochen wurde
            WorkAborted();

            // Rumirren
            StartWandering();
            Wander();

            // Evtl. Sounds löschen
            world->GetSoundMgr().stopSounds(*this);

            state = State::FigureWork;
        }
        break;
        case State::EnterBuilding:
        case State::CarryoutWare:
        case State::WalkToWorkpoint:
        case State::WalkingHome:
        case State::HunterChasing:
        case State::HunterFindingShootingpoint:
        case State::HunterWalkingToCadaver:
        case State::SkinnerWalkingToCarcass:
        case State::WalkToPasture:
        {
            // Bescheid sagen, dass Arbeit abgebrochen wurde
            WorkAborted();

            // Rumirren
            // Bei diesen States läuft man schon, darf also nicht noch zusätzlich Wander aufrufen, da man dann ja im
            // Laufen nochmal losläuft!
            StartWandering();

            // Evtl. Sounds löschen
            world->GetSoundMgr().stopSounds(*this);

            state = State::FigureWork;
        }
        break;
    }

    workplace = nullptr;
}

void nofBuildingWorker::ProductionStopped()
{
    // Wenn ich gerade warte und schon ein Arbeitsevent angemeldet habe, muss das wieder abgemeldet werden
    if(state == State::Waiting1)
    {
        GetEvMgr().RemoveEvent(current_ev);
        current_ev = nullptr;
        state = State::WaitingForWaresOrProductionStopped;
        workplace->StartNotWorking();
    } else if(workplace)
        workplace->RefreshWorkMode(); // Messung: Wartet er, zählt die Zeit ab jetzt nicht mehr zur Soll-Arbeitszeit
}

void nofBuildingWorker::WorkAborted() {}

void nofBuildingWorker::WorkplaceReached() {}

/// Zeichnen der Figur in sonstigen Arbeitslagen
void nofBuildingWorker::DrawOtherStates(DrawPoint) {}

const civ::Products* nofBuildingWorker::GetCivProducts() const
{
    if(!workplace || !civ::isEnabled(*world))
        return nullptr;
    return civ::getActiveContent().GetProducts(workplace->GetBuildingType());
}

GoodType nofBuildingWorker::ChooseKnowledgeProduct(const std::vector<GoodType>& media,
                                                   const std::vector<civ::KnowledgeType>& types) const
{
    // Gewichtet nach dem Bedarf (synchroner Zufall des Spiels, alle Rechner wählen gleich)
    const std::vector<unsigned> weights = civ::getMediaWeights(
      *world, player, media, types, [this](const GoodType good) { return workplace->GetStepOutputRatio(good) > 0; });
    unsigned totalWeight = 0;
    for(const unsigned weight : weights)
        totalWeight += weight;
    unsigned pick = RANDOM_RAND(totalWeight);
    for(unsigned i = 0; i < weights.size(); ++i)
    {
        if(pick < weights[i])
            return media[i];
        pick -= weights[i];
    }
    return media.back();
}

void nofBuildingWorker::ChooseRecipe(const civ::Products& products, const bool needsInputs)
{
    const auto best = civ::chooseRecipe(*world, *workplace,
                                        needsInputs ? civ::RecipeInputs::InBuildingForStep : civ::RecipeInputs::Any);
    unsigned recipe = best.value_or(0u);
    if(!best && needsInputs)
    {
        // Seit dem Beginn des Wartens ist keine Gruppe mit ihren Waren mehr gewollt: Der Schritt läuft trotzdem, mit
        // der ersten, deren Waren da sind
        for(unsigned r = 0; r < products.recipes.size(); ++r)
        {
            if(workplace->HasWaresForRecipe(r, true))
            {
                recipe = r;
                break;
            }
        }
    }
    StartRecipe(products, recipe);
}

void nofBuildingWorker::StartRecipe(const civ::Products& products, const unsigned recipe)
{
    workplace->SetChosenRecipe(recipe);
    workplace->SetChosenProduct(std::nullopt);
    for(const civ::RecipeProduct& product : products.recipes[recipe].products)
    {
        if(!civ::isProductUnlocked(world->GetPlayer(player), product.technology)
           || !product.AppliesTo(GetFelledTree(), GetHuntedAnimal()))
            continue;
        GoodType made = product.ware;
        // Holzfäller: Die erste Ware ist das Holz der gefällten Art. Eine Bestellung von OakLog erfüllt eine Eiche
        if(&product == &products.recipes[recipe].products.front() && GetFelledTree())
        {
            const civ::TreeSpecies* tree = civ::getActiveContent().GetTreeSpecies(*GetFelledTree());
            if(tree && tree->wood != GoodType::Nothing)
                made = tree->wood;
        }
        if(!product.media.empty())
        {
            made = ChooseKnowledgeProduct(product.media, product.mediaTypes);
            workplace->SetChosenProduct(made);
        }
        // Bestellungen: so viele, wie der Schritt davon macht. Eine Ware, die nur zurückkommt (der WoodenBucket des
        // Wassers), erfüllt keine Bestellung
        if(!civ::getBuildingProducts(*world, workplace->GetBuildingType()).IsReturned(recipe, made))
            civ::processOrders(
              *world, player, made,
              workplace->GetNumMadeInStep(recipe, product, made, GetHuntedAnimal(), GetHarvestPercent()));
    }
}

GoodType nofBuildingWorker::ChooseProduct(const civ::Products& products)
{
    switch(products.productChoice)
    {
        case civ::ProductChoice::Distribution:
        {
            // Nur erforschte Produkte (technology in outputs), davon die, die mit den Werkzeugen des Schritts etwas
            // ergeben
            const GamePlayer& owner = world->GetPlayer(player);
            std::vector<GoodType> unlocked, candidates;
            for(const GoodType good : products.productChoices)
            {
                if(!civ::isProductUnlocked(owner, products.GetProductTechnology(good)))
                    continue;
                unlocked.push_back(good);
                if(workplace->GetStepOutputRatio(good) > 0)
                    candidates.push_back(good);
            }
            if(candidates.empty())
                candidates = unlocked.empty() ? products.productChoices : unlocked;
            return civ::chooseProduct(*world, player, workplace->GetBuildingType(), candidates, GetObjId(),
                                      [this](const GoodType good) { return workplace->GetNumMadeInStep(good); });
        }
        case civ::ProductChoice::Knowledge:
        {
            // Nur erforschte Medien (technology in outputs), wenn es welche gibt
            std::vector<GoodType> media;
            std::vector<civ::KnowledgeType> types;
            for(unsigned i = 0; i < products.productChoices.size(); ++i)
            {
                const GoodType good = products.productChoices[i];
                if(!civ::isProductUnlocked(world->GetPlayer(player), products.GetProductTechnology(good)))
                    continue;
                media.push_back(good);
                types.push_back(products.productChoiceTypes[i]);
            }
            const GoodType good = media.empty() ?
                                    ChooseKnowledgeProduct(products.productChoices, products.productChoiceTypes) :
                                    ChooseKnowledgeProduct(media, types);
            civ::processOrders(*world, player, good, workplace->GetNumMadeInStep(good));
            return good;
        }
        case civ::ProductChoice::None: break;
    }
    const auto consumed = workplace->GetLastConsumedWare();
    return products.GetProduct(consumed ? std::optional<GoodType>(*consumed) : std::nullopt);
}

void nofBuildingWorker::ChooseStepProduct(const bool beforeConsume)
{
    const civ::Products* products = GetCivProducts();
    if(!products)
        return;
    if(!products->recipes.empty())
    {
        // Gruppen: vor dem Verbrauch der Eingänge, denn die Gruppe bestimmt sie
        if(beforeConsume)
            ChooseRecipe(*products, true);
        return;
    }
    const bool choice = products->productChoice != civ::ProductChoice::None;
    if(beforeConsume)
    {
        // Mehrere Produkte: für jeden Arbeitsschritt neu gewählt, die angesparten Schritte zählen dabei nicht (Nutzer,
        // 2026-11-25). Bestellungen werden dabei abgehakt (civ::chooseProduct)
        workplace->SetChosenProduct(std::nullopt);
        if(products->HasProduct() && choice)
            workplace->SetChosenProduct(ChooseProduct(*products));
        return;
    }
    if(!products->HasProduct() || choice)
        return;
    // Ein Produkt: mit inheritProperties entscheidet die aus dem ersten Eingang verbrauchte Ware
    const GoodType product = ChooseProduct(*products);
    workplace->SetChosenProduct(product);
    // Mehrere Produkte nach den Eingängen: ihre Bestellungen jetzt (ein Produkt: beim Beginn des Schritts)
    if(products->GetAllProducts().size() > 1u)
        civ::processOrders(*world, player, product, workplace->GetNumMadeInStep(product));
}

helpers::OptionalEnum<GoodType> nofBuildingWorker::TakeStepProduct(const helpers::OptionalEnum<GoodType> original)
{
    const civ::Products* products = GetCivProducts();
    if(!products)
        return original;
    if(!products->HasProduct())
        return std::nullopt;
    if(!products->recipes.empty())
    {
        // Die erste Ware der Gruppe. Was der Schritt wirklich bringt, bestimmt ProducedWare
        if(!workplace->GetChosenRecipe())
            ChooseRecipe(*products, false);
        const civ::RecipeProduct& main = products->recipes[*workplace->GetChosenRecipe()].products.front();
        const auto medium = workplace->GetChosenProduct();
        return main.media.empty() || !medium ? main.ware : *medium;
    }
    const auto chosen = workplace->GetChosenProduct();
    workplace->SetChosenProduct(std::nullopt);
    GoodType product = chosen ? *chosen : ChooseProduct(*products);
    // Schilde: Die Produkte nennen das Schild der Römer, hergestellt wird das Schild des eigenen Volkes
    if(ConvertShields(product) == GoodType::ShieldRomans)
        product = SHIELD_TYPES[world->GetPlayer(player).nation];
    return product;
}

bool nofBuildingWorker::HasCarryGraphic(const GoodType good) const
{
    // Werkstätten tragen ihre Waren immer wie Träger (GetCarryID der Werkstatt-Arbeiter); eingebaute Gebäude haben
    // eine Grafik für das Produkt des Originalspiels
    if(!workplace || isCustomBuilding(workplace->GetBuildingType()))
        return true;
    const auto& produced = BUILTIN_BLD_WORK_DESC[static_cast<unsigned>(workplace->GetBuildingType())].producedWare;
    const auto* original = boost::variant2::get_if<GoodType>(&produced);
    return original && *original == good;
}

bool nofBuildingWorker::DrawCarryingOtherWare(const DrawPoint drawPt)
{
    if(!ware || HasCarryGraphic(*ware))
        return false;
    DrawWalkingCarrier(drawPt, *ware, JOB_SPRITE_CONSTS[job_].isFat());
    return true;
}

/// Zeichnet Figur beim Hereinlaufen/nach Hause laufen mit evtl. getragenen Waren
void nofBuildingWorker::DrawWalkingWithWare(DrawPoint drawPt)
{
    if(DrawCarryingOtherWare(drawPt))
        return;
    unsigned short id = GetCarryID();
    // >=CARRY_ID_CARRIER_OFFSET -> carrier.bob else jobs.bob!
    if(id >= CARRY_ID_CARRIER_OFFSET)
    {
        id -= CARRY_ID_CARRIER_OFFSET;
        RTTR_Assert(id <= helpers::MaxEnumValue_v<GoodType>);
        DrawWalkingCarrier(drawPt, GoodType(id), JOB_SPRITE_CONSTS[job_].isFat());
    } else
        DrawWalking(drawPt, LOADER.GetBob("jobs"), id, JOB_SPRITE_CONSTS[job_].isFat());
}

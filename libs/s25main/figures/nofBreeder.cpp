// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofBreeder.h"
#include "EventManager.h"
#include "GameEvent.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Herds.h"
#include "helpers/containerUtils.h"
#include "helpers/serializePoint.h"
#include "ogl/glSmartBitmap.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/AnimalConsts.h"
#include <algorithm>
#include <array>
#include <vector>

namespace {
/// So weit läuft er höchstens zu einem Tier (wie der Jäger)
constexpr unsigned MAX_CATCH_DISTANCE = 50;
/// So lange wartet er vor jedem Gang und, wenn kein Tier im Umkreis ist, bis zum nächsten Versuch
constexpr unsigned WAIT_BEFORE_CATCHING = 200;
constexpr unsigned WAIT_WITHOUT_ANIMAL = 900;
/// So lange dauert das Fangen (wie das Ausnehmen beim Jäger)
constexpr unsigned CATCHING_LENGTH = 80;
/// Nach so vielen Versuchen ohne ein Tier im Umkreis (15 Minuten) meldet er, dass es hier keine gibt
constexpr unsigned MAX_FAILED_TRIES = 20;
/// So lange frisst die Herde mindestens, und so lange läuft eine Figur einen Knoten weit
constexpr unsigned MIN_GRAZING_LENGTH = 100;
constexpr unsigned WALK_GFS_PER_NODE = 20;
} // namespace

nofBreeder::nofBreeder(const Job job, const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofCustomWorker(job, pos, player, workplace)
{}

nofBreeder::nofBreeder(SerializedGameData& sgd, const unsigned obj_id)
    : nofCustomWorker(sgd, obj_id), animal_(sgd.PopObject<noAnimal>(GO_Type::Animal)), waitsForCatching_(sgd.PopBool()),
      failedTries_(sgd.PopUnsignedChar()), grazeEnd_(sgd.PopUnsignedInt()), pasture_(sgd.PopMapPoint()),
      grazedRecipe_(sgd.PopUnsignedChar())
{}

void nofBreeder::Serialize(SerializedGameData& sgd) const
{
    nofCustomWorker::Serialize(sgd);
    sgd.PushObject(animal_, true);
    sgd.PushBool(waitsForCatching_);
    sgd.PushUnsignedChar(failedTries_);
    sgd.PushUnsignedInt(grazeEnd_);
    helpers::pushPoint(sgd, pasture_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(grazedRecipe_));
}

const civ::Capture& nofBreeder::GetCapture() const
{
    RTTR_Assert(workplace);
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(workplace->GetBuildingType());
    RTTR_Assert(work && work->capture);
    return *work->capture;
}

void nofBreeder::DrawWorking(const DrawPoint drawPt)
{
    // Er steht beim Tier (im Gebäude sieht man ihn nicht)
    if(state == State::HunterWaitingForAnimalReady || state == State::HunterEviscerating)
    {
        const GamePlayer& owner = world->GetPlayer(player);
        LOADER.getBobSprite(owner.nation, civ::getLook(GetJobType()), GetCurMoveDir(), 0)
          .drawForPlayer(drawPt, owner.color);
    } else if(state == State::Grazing)
    {
        // Er steht zwischen zwei Tieren seiner Art (die Bilder der Wildtiere, die er dafür fängt)
        const GamePlayer& owner = world->GetPlayer(player);
        LOADER.getBobSprite(owner.nation, civ::getLook(GetJobType()), GetCurMoveDir(), 0)
          .drawForPlayer(drawPt, owner.color);
        const std::optional<unsigned> breed = workplace ? workplace->GetBreed() : std::nullopt;
        const civ::AnimalKind* kind =
          breed ? civ::getActiveContent().GetAnimalKind(GetCapture().breeds[*breed].animals.front()) : nullptr;
        if(!kind)
            return;
        constexpr std::array<std::pair<DrawPoint, Direction>, 2> places = {
          {{DrawPoint(-16, 3), Direction::West}, {DrawPoint(15, 6), Direction::East}}};
        for(const auto& [offset, dir] : places)
            LOADER.getAnimalSprite(kind->look, dir, 0).draw(drawPt + offset, 0xFF000000u | kind->tint);
    }
}

void nofBreeder::TryToWork()
{
    waitsForCatching_ = false;
    if(grazeEnd_ != 0)
    {
        // Zurück von der Weide: Den Rest der Wartezeit verbringt er im Gebäude
        const unsigned now = GetEvMgr().GetCurrentGF();
        const unsigned left = grazeEnd_ > now ? grazeEnd_ - now : 1u;
        grazeEnd_ = 0;
        if(workplace->IsProductionStopped())
        {
            state = State::WaitingForWaresOrProductionStopped;
            workplace->StartNotWorking();
            return;
        }
        state = State::Waiting1;
        current_ev = GetEvMgr().AddEvent(this, left, 1);
        return;
    }
    if(TryToRest())
        return;
    workplace->ChooseBreed();
    if(workplace->GetNumMissingBreeders() == 0)
    {
        nofCustomWorker::TryToWork();
        if(state == State::Waiting1)
            TryStartGrazing();
        return;
    }
    // Zuerst die Zuchttiere. Angehalten: Dann braucht niemand sein Produkt. Alle fehlenden als Ware unterwegs: Er
    // wartet auf sie
    if(!workplace->IsProductionStopped())
    {
        // Zivilisationsmodus: Er holt sie selbst aus dem Lager oder von einer Fahne, wenn kein Träger frei ist
        state = State::WaitingForWaresOrProductionStopped;
        workplace->OrderBreeders();
        if(state == State::Fetching)
            return;
    }
    if(workplace->IsProductionStopped() || workplace->GetNumBreedersToCatch() == 0)
    {
        state = State::WaitingForWaresOrProductionStopped;
        workplace->StartNotWorking();
        return;
    }
    waitsForCatching_ = true;
    state = State::Waiting1;
    current_ev = GetEvMgr().AddEvent(this, WAIT_BEFORE_CATCHING, 1);
}

void nofBreeder::HandleDerivedEvent(const unsigned id)
{
    switch(state)
    {
        case State::Waiting1:
            if(!waitsForCatching_)
            {
                nofCustomWorker::HandleDerivedEvent(id);
                break;
            }
            current_ev = nullptr;
            // Inzwischen können alle Zuchttiere als Ware gekommen sein. Dann beginnt er zu arbeiten
            workplace->ChooseBreed();
            workplace->OrderBreeders();
            if(workplace->GetNumBreedersToCatch() > 0)
                TryStartCatching();
            else
                TryToWork();
            break;
        case State::HunterWaitingForAnimalReady:
            current_ev = nullptr;
            HandleStateWaitingForAnimal();
            break;
        case State::HunterEviscerating:
            current_ev = nullptr;
            HandleStateCaught();
            break;
        case State::Grazing:
            current_ev = nullptr;
            HandleStateGrazing();
            break;
        default: nofCustomWorker::HandleDerivedEvent(id); break;
    }
}

void nofBreeder::TryStartCatching()
{
    const civ::Capture& capture = GetCapture();
    const std::optional<unsigned> breed = workplace->GetBreed();
    std::vector<noAnimal*> animals;
    world->CheckPointsInRadius(
      pos, capture.radius,
      [&](const MapPoint pt, unsigned) {
          for(noBase& figure : world->GetFigures(pt))
          {
              if(figure.GetType() != NodalObjectType::Animal)
                  continue;
              auto& animal = static_cast<noAnimal&>(figure);
              if(breed && animal.CanBeCaught() && helpers::contains(capture.breeds[*breed].animals, animal.GetKind())
                 && (pos == pt || world->FindHumanPath(pos, pt, MAX_CATCH_DISTANCE)))
                  animals.push_back(&animal);
          }
          return false;
      },
      true);
    if(animals.empty())
    {
        // Kein Tier in Reichweite: später wieder (Bäume bringen neue Tiere hervor)
        current_ev = GetEvMgr().AddEvent(this, WAIT_WITHOUT_ANIMAL, 1);
        workplace->StartNotWorking();
        if(++failedTries_ >= MAX_FAILED_TRIES)
        {
            failedTries_ = 0;
            workplace->OnOutOfResources();
        }
        return;
    }
    failedTries_ = 0;
    waitsForCatching_ = false;
    animal_ = RANDOM_ELEMENT(animals);
    animal_->BeginHunting(this);
    state = State::HunterChasing;
    workplace->is_working = true;
    workplace->StopNotWorking();
    // Erst aus dem Haus
    StartWalking(Direction::SouthEast);
}

void nofBreeder::WalkedDerived()
{
    switch(state)
    {
        case State::HunterChasing: HandleStateChasing(); break;
        case State::HunterWalkingToCadaver: HandleStateWalkingToAnimal(); break;
        case State::WalkingHome: HandleStateWalkingHome(); break;
        case State::WalkToPasture: HandleStateWalkToPasture(); break;
        default: nofCustomWorker::WalkedDerived(); break;
    }
}

void nofBreeder::HandleStateChasing()
{
    if(world->CalcDistance(pos, animal_->GetPos()) < 5)
    {
        // Nah genug: Es bleibt am nächsten Knoten stehen
        animal_->HunterIsNear();
        state = State::HunterWalkingToCadaver;
        HandleStateWalkingToAnimal();
        return;
    }
    if(const auto dir = world->FindHumanPath(pos, animal_->GetPos(), MAX_CATCH_DISTANCE))
        StartWalking(*dir);
    else
        StartWalkingHome();
}

void nofBreeder::HandleStateWalkingToAnimal()
{
    if(pos == animal_->GetPos())
    {
        state = State::HunterWaitingForAnimalReady;
        HandleStateWaitingForAnimal();
        return;
    }
    if(const auto dir = world->FindHumanPath(pos, animal_->GetPos(), 10))
        StartWalking(*dir);
    else
        StartWalkingHome();
}

void nofBreeder::HandleStateWaitingForAnimal()
{
    if(pos != animal_->GetPos())
    {
        // Es ging noch einen Schritt weiter: hinterher
        state = State::HunterWalkingToCadaver;
        HandleStateWalkingToAnimal();
    } else if(animal_->IsReadyForShooting())
    {
        state = State::HunterEviscerating;
        current_ev = GetEvMgr().AddEvent(this, CATCHING_LENGTH, 1);
    } else if(animal_->IsGettingReadyForShooting())
        current_ev = GetEvMgr().AddEvent(this, 15, 1);
    else
        StartWalkingHome();
}

void nofBreeder::HandleStateCaught()
{
    animal_->Caught();
    world->RemoveFigure(pos, *animal_)->Destroy();
    animal_ = nullptr;
    // Er trägt es als Ware (z. B. Pig) nach Hause
    ware = GetCapture().breeds[workplace->GetBreed().value_or(0u)].ware;
    StartWalkingHome();
}

void nofBreeder::StartWalkingHome()
{
    WorkAborted();
    state = State::WalkingHome;
    // Läuft er noch, sucht er den Weg nach Hause erst am nächsten Knoten
    if(!IsMoving())
        HandleStateWalkingHome();
}

void nofBreeder::HandleStateWalkingHome()
{
    const MapPoint homeFlagPos = world->GetNeighbour(workplace->GetPos(), Direction::SouthEast);
    if(pos == homeFlagPos)
    {
        // Mit dem Tier ins Gebäude, nicht an die Fahne (LeaveWareInBuilding)
        workplace->is_working = false;
        StartWalking(Direction::NorthWest);
        state = State::EnterBuilding;
        return;
    }
    if(const auto dir = world->FindHumanPath(pos, homeFlagPos, MAX_CATCH_DISTANCE + MAX_CATCH_DISTANCE / 4))
        StartWalking(*dir);
    else
    {
        // Kein Weg führt mehr nach Hause
        grazeEnd_ = 0;
        AbrogateWorkplace();
        StartWandering();
        Wander();
    }
}

bool nofBreeder::LeaveWareInBuilding()
{
    // Nur ein Zuchttier, das noch fehlt. Ist kein Platz mehr (die Tiere kamen als Ware), trägt er es wie ein Produkt
    // hinaus
    return workplace->GetNumMissingBreeders() > 0 && workplace->AddBreeder(*ware);
}

void nofBreeder::WorkAborted()
{
    nofCustomWorker::WorkAborted();
    if(animal_)
    {
        animal_->StopHunting();
        animal_ = nullptr;
    }
    if(pasture_.isValid())
        world->SetReserved(pasture_, false);
    pasture_ = MapPoint::Invalid();
    grazeEnd_ = 0;
}

bool nofBreeder::StartWorking()
{
    // Auf der Weide war inzwischen vielleicht nichts mehr, und im Gebäude liegt kein Futter: Dann beginnt kein Schritt
    bool isPossible = false;
    for(unsigned recipe = 0; recipe < workplace->GetNumRecipes() && !isPossible; ++recipe)
        isPossible = workplace->HasWaresForRecipe(recipe, true);
    return isPossible && nofCustomWorker::StartWorking();
}

unsigned nofBreeder::GetHarvestPercent() const
{
    return workplace ? workplace->GetBreedYield(workplace->GetChosenRecipe().value_or(0u)) : 100u;
}

MapPoint nofBreeder::FindPasture(unsigned& recipe) const
{
    const civ::Capture& capture = GetCapture();
    const std::optional<unsigned> breed = workplace->GetBreed();
    if(capture.grazeRadius == 0 || !breed || capture.breeds[*breed].care.grazes.empty())
        return MapPoint::Invalid();
    const std::optional<unsigned> toGraze = workplace->GetRecipeToGraze();
    if(!toGraze)
        return MapPoint::Invalid();
    recipe = *toGraze;
    return civ::findPasture(*world, workplace->GetPos(), capture.grazeRadius, capture.breeds[*breed]);
}

bool nofBreeder::AreWaresAvailable() const
{
    if(nofCustomWorker::AreWaresAvailable())
        return true;
    unsigned recipe = 0;
    return FindPasture(recipe).isValid();
}

void nofBreeder::TryStartGrazing()
{
    unsigned recipe = 0;
    const MapPoint pasture = FindPasture(recipe);
    if(!pasture.isValid())
        return;
    pasture_ = pasture;
    grazedRecipe_ = recipe;
    world->SetReserved(pasture_, true);
    // Der Arbeitsschritt beginnt, wenn er auch ohne den Gang begonnen hätte
    grazeEnd_ = current_ev->GetTargetGF();
    GetEvMgr().RemoveEvent(current_ev);
    state = State::WalkToPasture;
    StartWalking(Direction::SouthEast);
}

void nofBreeder::HandleStateWalkToPasture()
{
    if(pos == pasture_)
    {
        // So lange, dass er mit dem Ende der Wartezeit zurück ist
        const unsigned now = GetEvMgr().GetCurrentGF();
        const unsigned wayBack = (world->CalcDistance(pos, workplace->GetPos()) + 2u) * WALK_GFS_PER_NODE;
        const unsigned left = grazeEnd_ > now + wayBack ? grazeEnd_ - now - wayBack : 0u;
        state = State::Grazing;
        current_ev = GetEvMgr().AddEvent(this, std::max(MIN_GRAZING_LENGTH, left), 1);
        return;
    }
    if(const auto dir = world->FindHumanPath(pos, pasture_, MAX_CATCH_DISTANCE))
        StartWalking(*dir);
    else
        LeavePasture();
}

void nofBreeder::HandleStateGrazing()
{
    auto* deposit = world->GetSpecObj<noDeposit>(pos);
    const std::optional<unsigned> breed = workplace->GetBreed();
    if(breed && deposit && deposit->CanBeCollected()
       && helpers::contains(GetCapture().breeds[*breed].care.grazes, deposit->GetObjectIdx()))
    {
        if(deposit->DisappearsWithNextWare())
        {
            world->DestroyNO(pos);
            world->RecalcBQAroundPoint(pos);
        } else
            deposit->Collect();
        workplace->AddGrazed(grazedRecipe_);
    }
    LeavePasture();
}

void nofBreeder::LeavePasture()
{
    world->SetReserved(pasture_, false);
    pasture_ = MapPoint::Invalid();
    state = State::WalkingHome;
    HandleStateWalkingHome();
}

void nofBreeder::AnimalLost()
{
    animal_ = nullptr;
    switch(state)
    {
        case State::HunterChasing:
        case State::HunterWalkingToCadaver: StartWalkingHome(); break;
        case State::HunterWaitingForAnimalReady:
        case State::HunterEviscerating:
            GetEvMgr().RemoveEvent(current_ev);
            StartWalkingHome();
            break;
        default: break;
    }
}

// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofFarmhand.h"
#include "EventManager.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "figures/nofCustomCollector.h"
#include "figures/nofCustomPlanter.h"
#include "notifications/BuildingNote.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "gameData/BuildingConsts.h"
#include "gameData/JobConsts.h"

#include "GlobalGameSettings.h"
#include "addons/AddonForesterReachRadius.h"
#include "addons/AddonStonemasonReachRadius.h"
#include "addons/AddonWoodcutterReachRadius.h"
#include <algorithm>

nofFarmhand::nofFarmhand(const Job job, const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofBuildingWorker(job, pos, player, workplace), dest(0, 0)
{}

void nofFarmhand::Serialize(SerializedGameData& sgd) const
{
    nofBuildingWorker::Serialize(sgd);

    helpers::pushPoint(sgd, dest);
}

nofFarmhand::nofFarmhand(SerializedGameData& sgd, const unsigned obj_id)
    : nofBuildingWorker(sgd, obj_id), dest(sgd.PopMapPoint())
{}

unsigned nofFarmhand::GetWorkRadius(const BuildingType bld)
{
    // Workshops (collect/plant) and, in the civilization mode, the built-in buildings (rttr:SetBuilding or the
    // original radius; the addons for the reach have no effect there)
    if(const auto radius = civ::getActiveContent().GetWorkRadius(bld))
        return *radius;
    const auto& job = BLD_WORK_DESC[bld].job;
    return job ? GetWorkRadius(*job) : 0u;
}

unsigned nofFarmhand::GetWorkRadius(const Job job)
{
    // Berufe der Werkstätten aus Lua: Den Umkreis hat das Gebäude (Content::GetWorkRadius)
    if(isCustomJob(job))
        return 0;
    switch(job)
    {
        case Job::Carpenter: return 0;
        case Job::Hunter:
        case Job::Farmer: return FARMER_RADIUS;
        case Job::Winegrower: return WINEGROWER_RADIUS;
        case Job::CharBurner: return CHARBURNER_RADIUS;
        case Job::Woodcutter:
        {
            const unsigned sel = world->GetGGS().getSelection(AddonId::WOODCUTTER_REACH_RADIUS);
            return woodcutterRadiusValues[sel];
        }
        case Job::Forester:
        {
            const unsigned sel = world->GetGGS().getSelection(AddonId::FORESTER_REACH_RADIUS);
            return foresterRadiusValues[sel];
        }
        case Job::Fisher: return FISHER_RADIUS;
        case Job::Stonemason:
        {
            const unsigned sel = world->GetGGS().getSelection(AddonId::STONEMASON_REACH_RADIUS);
            return stonemasonRadiusValues[sel];
        }
        default: throw std::logic_error("Invalid job");
    }
}

void nofFarmhand::WalkedDerived()
{
    switch(state)
    {
        case State::WalkToWorkpoint: WalkToWorkpoint(); break;
        case State::WalkingHome: WalkHome(); break;
        default: break;
    }
}

void nofFarmhand::HandleDerivedEvent(const unsigned /*id*/)
{
    switch(state)
    {
        case State::Work:
        {
            // Done working -> Handle results of the work (step)
            WorkFinished();
            // Ein Sammler ohne Ware in der Hand war umsonst draußen (der Fischer hat nichts gefangen)
            if(!ware && workplace && IsCollector())
                workplace->FailMeasuredStep(WorkTimeMeasure::Failure::NothingCaught);
            // Sammler mit Eingängen (collect und inputs, z.B. Eimer für den Asphaltsee): Die Waren liegen beim Losgehen
            // im Gebäude, verbraucht werden sie erst, wenn er etwas in der Hand hat (wie das Saatgut der Plantagen, das
            // erst beim Pflanzen verbraucht wird). War der Weg umsonst, bleiben sie liegen
            if(ware && workplace && IsCollector())
                workplace->ConsumeWares();
            // Civilization mode: yield of the work step (output ratio)
            ProducedWare();
            world->SetReserved(pos, false);
            StartWalkingHome();

            if(was_sounding)
            {
                world->GetSoundMgr().stopSounds(*this);
                was_sounding = false;
            }
        }
        break;
        case State::Waiting1:
        {
            // Start working after the initial wait period
            bool wait = false; // Whether waiting might make points available
            const MapPoint workPoint = FindWorkPoint(wait);
            if(workPoint.isValid())
            {
                dest = workPoint;

                // Start working
                workplace->is_working = true;
                workplace->StopNotWorking();
                workplace->CountTrip();

                // Avoid others taking this point too
                world->SetReserved(dest, true);

                // Walk out of the building first
                state = State::WalkToWorkpoint;
                StartWalking(Direction::SouthEast);
                WalkingStarted();
            } else
            {
                // Collectors of the civilization mode are out of resources, plantations (also with a built-in job) just
                // have nothing to do at the moment like the farmer
                if(!wait && GetGOT() == GO_Type::NofCustomCollector)
                    workplace->OnOutOfResources();
                else if(!wait && GetGOT() != GO_Type::NofCustomPlanter)
                {
                    switch(job_)
                    {
                        case Job::Stonemason:
                        case Job::Fisher: workplace->OnOutOfResources(); break;
                        case Job::Woodcutter:
                            world->GetNotifications().publish(BuildingNote(
                              BuildingNote::NoRessources, player, workplace->GetPos(), workplace->GetBuildingType()));
                            break;
                        // Zivilisationsmodus (F-209, Nutzer 2026-12-25): Die Eingänge sind da, aber im Umkreis kann
                        // kein Meiler stehen, und es steht auch keiner
                        case Job::CharBurner:
                            if(civ::isEnabled(*world) && workplace->WaresAvailable())
                                workplace->OnOutOfResources();
                            break;
                        default: break;
                    }
                }

                // Zivilisationsmodus: Draußen gibt es nichts zu tun. In der Zeit holt er, was Platz hat (Saatgut und
                // Dünger einer Plantage, die gerade nichts zu ernten hat)
                if(!workplace->IsProductionStopped() && TryToFetch(nobUsual::WorkerFetches::Everything))
                    break;
                state = State::Waiting1;

                // Try to find something later
                current_ev =
                  GetEvMgr().AddEvent(this, civ::getActiveContent().GetWorkTimes(workplace->GetBuildingType()).wait, 1);
                workplace->StartNotWorking();
            }
        }
        break;
        default: break;
    }
}

MapPoint nofFarmhand::FindWorkPoint(bool& wait)
{
    return SearchPoint(wait);
}

MapPoint nofFarmhand::SearchPoint(bool& wait)
{
    // Work radius
    const unsigned max_radius = GetWorkRadius(workplace->GetBuildingType());
    // Number of additional radii in which points should be found
    // I.e. 0 => Don't search for points further away than ones already found
    const unsigned additionalRadiiToFind = [this](Job job) {
        // Arbeiter der Arbeitsweisen aus Lua (auch mit eingebautem Beruf): Plantage wie der Bauer, Sammler wie
        // der Steinmetz
        if(GetGOT() == GO_Type::NofCustomPlanter)
            return 1u;
        if(GetGOT() == GO_Type::NofCustomCollector)
            return 0u;
        switch(job)
        {
            case Job::Woodcutter:
            case Job::Fisher:
            case Job::Forester:
            case Job::Carpenter:
            case Job::Hunter:
            case Job::Farmer:
            case Job::CharBurner:
            case Job::Winegrower: return 1u;
            case Job::Stonemason: return 0u;
            default: throw std::logic_error("Invalid job");
        }
    }(job_);

    // Number of radii in which points have been found
    unsigned numFoundRadii = 0;

    helpers::EnumArray<std::vector<MapPoint>, PointQuality> available_points;

    for(MapCoord tx = world->GetXA(pos, Direction::West), r = 1; r <= max_radius;
        tx = world->GetXA(MapPoint(tx, pos.y), Direction::West), ++r)
    {
        bool pointFound = false;

        MapPoint pt(tx, pos.y);
        for(const auto dir : helpers::enumRange(Direction::NorthEast))
        {
            for(MapCoord r2 = 0; r2 < r; pt = world->GetNeighbour(pt, dir), ++r2)
            {
                auto quality = GetPointQuality(pt, true);
                if(quality != PointQuality::NotPossible && !IsCollector()
                   && world->GetNO(pt)->GetType() == NodalObjectType::Deposit && world->GetNO(pt)->CanBeReplaced())
                    quality = PointQuality::Class4;
                if(quality != PointQuality::NotPossible && world->FindHumanPath(this->pos, pt, 20))
                {
                    if(!world->GetNode(pt).reserved)
                    {
                        available_points[quality].push_back(pt);
                        // Für ein leeres Vorkommen allein endet die Suche nicht: Weiter außen kann es bessere geben
                        if(quality != PointQuality::Class4)
                            pointFound = true;
                    } else if(GetGOT() == GO_Type::NofStonemason || GetGOT() == GO_Type::NofCustomCollector
                              || GetGOT() == GO_Type::NofCharburner)
                        wait = true;
                } else if(quality == PointQuality::NotPossible && !wait && WaitsFor(pt))
                    wait = true;
            }
        }

        // Stop if we found enough radii with points
        if(pointFound)
        {
            if(numFoundRadii++ == additionalRadiiToFind)
                break;
        }
    }

    // Prefer points with lower class (better)
    for(auto& available_point : available_points)
    {
        if(!available_point.empty())
            return RANDOM_ELEMENT(available_point);
    }
    return MapPoint::Invalid();
}

void nofFarmhand::WalkToWorkpoint()
{
    if(GetPointQuality(dest) == PointQuality::NotPossible)
    {
        // Point became invalid -> Abort and go home
        WorkAborted();
        workplace->FailMeasuredStep(WorkTimeMeasure::Failure::TargetGone);
        StartWalkingHome();
    } else if(pos == dest)
    {
        // Arrived at target -> Start working
        state = State::Work;
        current_ev =
          GetEvMgr().AddEvent(this, civ::getActiveContent().GetWorkTimes(workplace->GetBuildingType()).work, 1);
        WorkStarted();
    } else
    {
        // Keep on walking if possible
        const auto dir = world->FindHumanPath(pos, dest, 20);
        if(dir)
            StartWalking(*dir);
        else
        {
            // Point now unreachable -> abort and go gome
            WorkAborted();
            workplace->FailMeasuredStep(WorkTimeMeasure::Failure::WayBlocked);
            StartWalkingHome();
        }
    }
}

void nofFarmhand::StartWalkingHome()
{
    state = State::WalkingHome;
    // Fahne vor dem Gebäude anpeilen
    dest = world->GetNeighbour(workplace->GetPos(), Direction::SouthEast);

    // Zu Laufen anfangen
    WalkHome();
}

void nofFarmhand::WalkHome()
{
    // Sind wir zu Hause angekommen? (genauer an der Flagge !!)
    if(pos == dest)
    {
        // Weiteres übernimmt nofBuildingWorker
        WorkingReady();
        return;
    }

    const auto dir = world->FindHumanPath(pos, dest, 40);
    // Weg suchen und ob wir überhaupt noch nach Hause kommen
    if(!dir)
    {
        // Kein Weg führt mehr nach Hause--> Rumirren
        AbrogateWorkplace();
        StartWandering();
        Wander();
    } else
    {
        // All good, let's start walking there
        StartWalking(*dir);
    }
}

bool nofFarmhand::IsCollector() const
{
    switch(GetGOT())
    {
        case GO_Type::NofWoodcutter:
        case GO_Type::NofStonemason:
        case GO_Type::NofFisher:
        case GO_Type::NofCustomCollector: return true;
        default: return false;
    }
}

unsigned nofFarmhand::GetOutsideWorkLength() const
{
    return civ::getActiveContent().GetWorkTimes(workplace->GetBuildingType()).work;
}

void nofFarmhand::WorkAborted()
{
    // Platz freigeben, falls man gerade arbeitet
    if(state == State::Work || state == State::WalkToWorkpoint)
        world->SetReserved(dest, false);
}

/// Zeichnen der Figur in sonstigen Arbeitslagen
void nofFarmhand::DrawOtherStates(DrawPoint drawPt)
{
    switch(state)
    {
        case State::WalkToWorkpoint:
        {
            // Normales Laufen zeichnen
            DrawWalking(drawPt);
        }
        break;
        default: return;
    }
}

/// Inform derived class about the start of the whole working process (at the beginning when walking out of the house)
void nofFarmhand::WalkingStarted() {}

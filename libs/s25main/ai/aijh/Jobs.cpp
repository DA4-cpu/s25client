// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Jobs.h"
#include "ai/AIEvents.h"
#include "ai/AIInterface.h"
#include "ai/aijh/AIConstruction.h"
#include "ai/aijh/AIPlayerJH.h"
#include "ai/aijh/BuildingPlanner.h"
#include "ai/aijh/PositionSearch.h"
#include "buildings/noBuildingSite.h"
#include "civ/Content.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include <boost/range/adaptor/reversed.hpp>

namespace AIJH {

AIJob::AIJob(AIPlayerJH& aijh) : aijh(aijh), state(JobState::Waiting) {}

void BuildJob::ExecuteJob()
{
    // are we allowed to plan construction work in the area in this nwf?
    if(!aijh.GetConstruction().CanStillConstructHere(around))
        return;

    if(state == JobState::Waiting)
        state = JobState::Start;

    switch(state)
    {
        case JobState::Start: TryToBuild(); break;

        case JobState::ExecutingRoad1: BuildMainRoad(); break;

        case JobState::ExecutingRoad2: TryToBuildSecondaryRoad(); break;
        case JobState::ExecutingRoad2_2:
            // evtl noch prüfen ob auch dieser Straßenbau erfolgreich war?
            aijh.RecalcGround(target, route);
            state = JobState::Finished;
            break;

        default: RTTR_Assert(false); break;
    }

    // Fertig?
    if(state == JobState::Failed || state == JobState::Finished)
        return;

    if(BuildingProperties::IsMilitary(type) && target.isValid()
       && aijh.GetWorld().IsMilitaryBuildingNearNode(target, aijh.GetPlayerId()))
    {
        state = JobState::Failed;
#ifdef DEBUG_AI
        std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: Military building too near for "
                  << BUILDING_NAMES[type] << " at " << target.x << "/" << target.y << "." << std::endl;
#endif
        return;
    }
}

bool BuildJob::CheckLimitsAndMaterial(AIConstruction& aiConstruction)
{
    const bool isMilitary = BuildingProperties::IsMilitary(type);
    // Military: at most MAX_MILITARY_SITES at the same time and enough soldiers. Military jobs are planned again
    // regularly, so drop this one instead of letting the jobs pile up
    if(isMilitary && !aiConstruction.CanStartMilitarySite())
    {
        state = JobState::Failed;
        return false;
    }
    // Enough boards and stones for this building (after what other building sites still need)?
    if(!aiConstruction.HasMaterialFor(type))
    {
        if(AIConstruction::IsImportantBuilding(type))
            aiConstruction.ReserveMaterialFor(type); // Other buildings must not take the material it waits for
        //if(isMilitary)
        //    state = JobState::Failed;
        // Otherwise the job stays and is tried again later
        return false;
    }
    return true;
}

void BuildJob::TryToBuild()
{
    AIConstruction& aiConstruction = aijh.GetConstruction();

    if(aijh.GetInterface().GetBuildingSites().size() > 40)
    {
        return;
    }

    if(!aiConstruction.Wanted(type))
    {
        state = JobState::Finished;
        return;
    }

    // Keine neue Baustelle eröffnen, wenn absehbar kein Bauarbeiter (bzw. Hammer + freier Träger) mehr dafür übrig
    // ist. Der Job bleibt dabei im Status "Start" (kein Finished/Failed) und wird beim nächsten Durchlauf erneut
    // versucht, sobald wieder Kapazität frei ist.
    if(!aiConstruction.HasEnoughBuildersAvailable())
    {
/* #ifdef DEBUG_AI
        std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job postponed: not enough builders/hammers for "
                  << BUILDING_NAMES[type] << std::endl;
#endif*/
        return;
    }

    // Slower expansion and material check before every building site (see AIConstruction.cpp for the limits)
    if(!CheckLimitsAndMaterial(aiConstruction))
        return;

    if(searchMode == SearchMode::Global)
    {
        // TODO: tmp solution for testing: only woodcutter
        // hier machen für mehre gebäude
        /*erstmal wieder rausgenommen weil kaputt - todo: fix positionsearch
        if (type == BuildingType::Woodcutter)
        {
            PositionSearch *search = new PositionSearch(around, WOOD, 20, BuildingType::Woodcutter, true);
            SearchJob *job = new SearchJob(aijh, search);
            aijh.AddJob(job, true);
            status = JobState::Finished;
            return;
        }*/
        searchMode = SearchMode::Radius;
    }

    MapPoint foundPos = MapPoint::Invalid();
    if(searchMode == SearchMode::Radius)
    {
        foundPos = aijh.FindPositionForBuildingAround(type, around);
        if(BuildingProperties::IsMilitary(type))
        {
            if(foundPos.isValid())
            {
                // could we build a bigger military building? check if the location is surrounded by terrain that does
                // not allow normal buildings (probably important map part)
                AIInterface& aiInterface = aijh.GetInterface();
                RTTR_Assert(aiInterface.GetBuildingQuality(foundPos) == aijh.GetAINode(foundPos).bq);
                const std::vector<BuildingType>& militaryTypes = BuildingProperties::GetMilitaryBuildings();
                if(type != militaryTypes.back() && aiInterface.GetBuildingQuality(foundPos) != BuildingQuality::Mine
                   && aiInterface.GetBuildingQuality(foundPos) > BUILDING_SIZE[type]
                   && aijh.BQsurroundcheck(foundPos, 6, true, 10) < 15)
                {
                    // more than 80% is unbuildable in range 7 -> upgrade
                    for(BuildingType bld : militaryTypes)
                    {
                        if(BUILDING_SIZE[bld] > BUILDING_SIZE[type] && aiInterface.CanBuildBuildingtype(bld))
                        {
                            type = bld;
                            break;
                        }
                    }
                }
            } else if(aijh.GetBldPlanner().IsExpansionRequired() && BUILDING_SIZE[type] != BuildingQuality::Hut)
            {
                // Downgrade to the next smaller building
                for(BuildingType bld : BuildingProperties::GetMilitaryBuildings() | boost::adaptors::reversed)
                {
                    if(BUILDING_SIZE[bld] < BUILDING_SIZE[type] && aijh.GetInterface().CanBuildBuildingtype(bld))
                    {
                        aijh.AddBuildJob(bld, around);
                        break;
                    }
                }
            }
        }
    } else if(searchMode == SearchMode::None)
        foundPos = around;

    // A military building may have been changed to a bigger one -> check again for the final type
    if(!CheckLimitsAndMaterial(aiConstruction))
        return;

    if(!foundPos.isValid())
    {
        state = JobState::Failed;
#ifdef DEBUG_AI
        std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: No Position found for "
                  << BUILDING_NAMES[type] << " around " << foundPos.x << "/" << foundPos.y << std::endl;
#endif
        return;
    }

#ifdef DEBUG_AI
    if(type == BuildingType::Farm)
        std::cout << " Player " << (unsigned)aijh.GetPlayerId() << " built farm at " << foundPos.x << "/" << foundPos.y
                  << " on value of "
                  << aijh.GetResMapValue(foundPos, AIResource::Plantspace) << std::endl;
#endif

    if(!aijh.GetInterface().SetBuildingSite(foundPos, type))
    {
        state = JobState::Failed;
        return;
    }
    target = foundPos;
    state = JobState::ExecutingRoad1;
    aiConstruction.ConstructionOrdered(*this);
}

void BuildJob::BuildMainRoad()
{
    AIInterface& aiInterface = aijh.GetInterface();
    const auto* bld = aiInterface.gwb.GetSpecObj<noBuildingSite>(target);
    if(!bld)
    {
        // We don't have a building site where it should be. Maybe the BQ has changed due to another object next to it
        // If so, we update the BQ (TODO: Check if required, shouldn't be) and readd the build job
        // Note: If the BQ still allows construction it might as well be that the command was not executed yet
        BuildingQuality bq = aiInterface.GetBuildingQuality(target);
        if(!canUseBq(bq, BUILDING_SIZE[type]))
        {
            state = JobState::Failed;
#ifdef DEBUG_AI
            std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: BQ changed for "
                      << BUILDING_NAMES[type] << " at " << target.x << "/" << target.y << ". Retrying..." << std::endl;
#endif
            aijh.GetAINode(target).bq = bq;
            aijh.AddBuildJob(type, around);
        }
        return;
    }

    if(bld->GetBuildingType() != type)
    {
#ifdef DEBUG_AI
        std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: Wrong Builingsite found for "
                  << BUILDING_NAMES[type] << " at " << target.x << "/" << target.y << "." << std::endl;
#endif
        state = JobState::Failed;
        return;
    }
    const noFlag* houseFlag = bld->GetFlag();
    // Gucken noch nicht ans Wegnetz angeschlossen
    AIConstruction& aiConstruction = aijh.GetConstruction();
    if(!aiConstruction.IsConnectedToRoadSystem(houseFlag))
    {
        // Bau unmöglich?
        // Militär an der Grenze: Reicht der übliche Umkreis nicht, gilt der größere. Das neue Land liegt oft weiter von
        // der nächsten Straße weg
        if(!aiConstruction.ConnectFlagToRoadSytem(houseFlag, route)
           && !(BuildingProperties::IsMilitary(type)
                && aiConstruction.ConnectFlagToRoadSytem(houseFlag, route, AIConstruction::MAX_CONNECT_RADIUS)))
        {
            state = JobState::Failed;
#ifdef DEBUG_AI
            std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: Cannot connect "
                      << BUILDING_NAMES[type] << " at " << target.x << "/" << target.y << ". Retrying..." << std::endl;
#endif
            aijh.GetAINode(target).reachable = false;
            // We thought this had be reachable, but it is not (might be blocked by building site itself):
            // It has to be reachable in a check for 20x times, to avoid retrying it too often.
            aijh.GetAINode(target).failed_penalty = 20;
            aiInterface.DestroyBuilding(target);
            aiInterface.DestroyFlag(houseFlag->GetPos());
            // Vom Planer platziert: Er sperrt die Umgebung eine Weile und plant selbst neu. Vorher suchte hier die alte
            // KI einen neuen Platz, und der Planer setzte im nächsten Schritt dieselbe Baustelle ein Feld daneben
            // wieder hin (Testpartien 2026-12-16: bis zu 600 Militär-Baustellen in 30 Minuten an derselben Stelle)
            if(fromPlanner)
                aijh.OnPlannerSiteNotConnected(type, target);
            else
                aijh.AddBuildJob(type, around);
            return;
        }
    }

    // Wir sind angeschlossen, BQ für den eben gebauten Weg aktualisieren
    // aijh.RecalcBQAround(target);
    // aijh.RecalcGround(target, route);

    // Folgeaufträge der alten KI nur für eingebaute Gebäude in der Arbeitsweise des Originals (ein Förster, der ein
    // Kartenobjekt pflanzt, braucht keinen Holzfäller; die Felder einer Plantage aus Lua hält der Planer frei)
    const BuildingType followType =
      (!isCustomBuilding(type) && civ::getActiveContent().GetLuaWork(type)) ? BuildingType::Nothing9 : type;
    switch(followType)
    {
        case BuildingType::Forester: aijh.AddBuildJob(BuildingType::Woodcutter, target); break;
        case BuildingType::Charburner: aijh.SetCharburnerNodes(target, true); break;
        case BuildingType::Farm: aijh.SetFarmedNodes(target, true); break;
        case BuildingType::Mill: aijh.AddBuildJob(BuildingType::Bakery, target); break;
        case BuildingType::PigFarm: aijh.AddBuildJob(BuildingType::Slaughterhouse, target); break;
        case BuildingType::Bakery:
        case BuildingType::Slaughterhouse:
        case BuildingType::Brewery: aijh.AddBuildJob(BuildingType::Well, target); break;
        default: break;
    }

    // Just 4 Fun Gelehrten rufen
    if(BUILDING_SIZE[type] == BuildingQuality::Mine)
    {
        aiInterface.CallSpecialist(houseFlag->GetPos(), Job::Geologist);
    }
    if(!BuildingProperties::IsMilitary(type)) // not a military building? -> build secondary road now
    {
        state = JobState::ExecutingRoad2;
        return TryToBuildSecondaryRoad();
    } else // military buildings only get 1 road
    {
        state = JobState::Finished;
    }
}

void BuildJob::TryToBuildSecondaryRoad()
{
    const auto* houseFlag =
      aijh.GetWorld().GetSpecObj<noFlag>(aijh.GetWorld().GetNeighbour(target, Direction::SouthEast));

    if(!houseFlag)
    {
        // Baustelle wurde wohl zerstört, oh schreck!
        state = JobState::Failed;
#ifdef DEBUG_AI
        std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", Job failed: House flag is gone, "
                  << BUILDING_NAMES[type] << " at " << target.x << "/" << target.y << ". Retrying..." << std::endl;
#endif
        aijh.AddBuildJob(type, around);
        return;
    }

    if(aijh.GetConstruction().BuildAlternativeRoad(houseFlag, route))
    {
        state = JobState::ExecutingRoad2_2;
    } else
        state = JobState::Finished;
}

EventJob::EventJob(AIPlayerJH& aijh, std::unique_ptr<AIEvent::Base> ev) : AIJob(aijh), ev(std::move(ev)) {}

EventJob::~EventJob() = default;

void EventJob::ExecuteJob()
{
    // for now it is assumed that all these will be finished or failed after execution (no wait or progress)
    using AIEvent::EventType;
    switch(ev->GetType())
    {
        case EventType::BuildingConquered:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleNewMilitaryBuildingOccupied(evb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::BuildingLost:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleMilitaryBuilingLost(evb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::LostLand:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleLostLand(evb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::BuildingDestroyed:
        {
            // todo maybe do sth about it?
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleBuilingDestroyed(evb.GetPos(), evb.GetBuildingType());
            state = JobState::Finished;
        }
        break;
        case EventType::NoMoreResourcesReachable:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleNoMoreResourcesReachable(evb.GetPos(), evb.GetBuildingType());
            state = JobState::Finished;
        }
        break;
        case EventType::BorderChanged:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleBorderChanged(evb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::BuildingFinished:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.HandleBuildingFinished(evb.GetPos(), evb.GetBuildingType());
            state = JobState::Finished;
        }
        break;
        case EventType::ExpeditionWaiting:
        {
            const auto& lvb = *checkedCast<AIEvent::Location*>(ev.get());
            aijh.HandleExpedition(lvb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::TreeChopped:
        {
            const auto& lvb = *checkedCast<AIEvent::Location*>(ev.get());
            aijh.HandleTreeChopped(lvb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::NewColonyFounded:
        {
            const auto& lvb = *checkedCast<AIEvent::Location*>(ev.get());
            aijh.HandleNewColonyFounded(lvb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::ShipBuilt:
        {
            const auto& lvb = *checkedCast<AIEvent::Location*>(ev.get());
            aijh.HandleShipBuilt(lvb.GetPos());
            state = JobState::Finished;
        }
        break;
        case EventType::RoadConstructionComplete:
        {
            const auto& dvb = *checkedCast<AIEvent::Direction*>(ev.get());
            aijh.HandleRoadConstructionComplete(dvb.GetPos(), dvb.GetDirection());
            state = JobState::Finished;
        }
        break;
        case EventType::RoadConstructionFailed:
        {
            const auto& dvb = *checkedCast<AIEvent::Direction*>(ev.get());
            aijh.HandleRoadConstructionFailed(dvb.GetPos(), dvb.GetDirection());
            state = JobState::Finished;
        }
        break;
        case EventType::LuaConstructionOrder:
        {
            const auto& evb = *checkedCast<AIEvent::Building*>(ev.get());
            aijh.ExecuteLuaConstructionOrder(evb.GetPos(), evb.GetBuildingType(), true);
            state = JobState::Finished;
        }
        break;
        default:
            // status = JobState::Failed;
            break;
    }

    // temp only:
    state = JobState::Finished;
}

void ConnectJob::ExecuteJob()
{
/* #ifdef DEBUG_AI
    std::cout << "Player " << (unsigned)aijh.GetPlayerId() << ", ConnectJob executed..." << std::endl;
#endif*/

    // can the ai still construct here? else return and try again later
    AIConstruction& construction = aijh.GetConstruction();
    if(!construction.CanStillConstructHere(flagPos))
        return;

    const GameWorldBase& world = aijh.GetWorld();
    const auto* flag = world.GetSpecObj<noFlag>(flagPos);

    if(!flag)
    {
#ifdef DEBUG_AI
        std::cout << "Flag is gone." << std::endl;
#endif
        state = JobState::Failed;
        return;
    }

    // is flag of a military building and has some road connection alraedy (not necessarily to a warehouse so this is
    // required to avoid multiple connections on mil buildings)
    if(world.IsMilitaryBuildingOnNode(world.GetNeighbour(flag->GetPos(), Direction::NorthWest), true))
    {
        for(unsigned dir = 2; dir < 7; dir++)
        {
            if(flag->GetRoute(convertToDirection(dir)))
            {
                state = JobState::Finished;
                return;
            }
        }
    }

    // already connected?
    if(!construction.IsConnectedToRoadSystem(flag))
    {
#ifdef DEBUG_AI
        std::cout << "Flag is not connected..." << std::endl;
#endif
        // building road possible?
        if(!construction.ConnectFlagToRoadSytem(flag, route, 24))
        {
#ifdef DEBUG_AI
            std::cout << "Flag is not connectable." << std::endl;
#endif
            state = JobState::Failed;
        } else
        {
#ifdef DEBUG_AI
            std::cout << "Connecting flag..." << std::endl;
#endif
        }
    } else
    {
#ifdef DEBUG_AI
        std::cout << "Flag is connected." << std::endl;
#endif
        aijh.RecalcGround(flagPos, route);
        state = JobState::Finished;
    }
}

void SearchJob::ExecuteJob()
{
    state = JobState::Failed;
    PositionSearchState searchState = search->execute(aijh);

    if(searchState == PositionSearchState::InProgress)
        state = JobState::Waiting;
    else if(searchState == PositionSearchState::Failed)
        state = JobState::Failed;
    else
    {
        state = JobState::Finished;
        aijh.AddBuildJob(search->GetBld(), search->GetResultPt(), true, false);
    }
}

SearchJob::~SearchJob()
{
    delete search;
}

} // namespace AIJH

// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofForester.h"

#include "BuildingRegister.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "addons/const_addons.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "figures/nofCustomPlanter.h"
#include "network/GameClient.h"
#include "nofFarmer.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "nodeObjs/noTree.h"
#include "gameData/BuildingConsts.h"
#include <boost/container/static_vector.hpp>

namespace {
bool IsPotentialNewFieldForOwnFarm(GameWorld& world, const MapPoint pt, const unsigned char player)
{
    // Plantagen aus Lua (plant, auch der Bauernhof mit plant = { object = ... }): geschützt sind im Umkreis die Plätze,
    // an denen eine ihrer Pflanzen wachsen kann
    const civ::Content& content = civ::getActiveContent();
    for(const BuildingType bld : content.GetPlantations())
    {
        const civ::LuaWork& work = *content.GetLuaWork(bld);
        for(const nobUsual* plantation : world.GetPlayer(player).GetBuildingRegister().GetBuildings(bld))
        {
            if(world.CalcDistance(pt, plantation->GetPos()) <= work.plantRadius
               && nofCustomPlanter::CanPlantAnyAt(world, pt, work))
                return true;
        }
    }
    // Der Bauernhof in der Arbeitsweise des Originals
    if(content.GetLuaWork(BuildingType::Farm)
       || nofFarmer::GetNewFieldPointQuality(world, pt) == nofFarmhand::PointQuality::NotPossible)
        return false;

    return world.CheckPointsInRadius(
      pt, nofFarmhand::GetWorkRadius(BuildingType::Farm),
      [&world, player](const MapPoint farmPt, unsigned) {
          if(world.GetNO(farmPt)->GetType() != NodalObjectType::Building)
              return false;

          const auto* building = world.GetSpecObj<noBaseBuilding>(farmPt);
          return building && building->GetPlayer() == player && building->GetBuildingType() == BuildingType::Farm;
      },
      false);
}
} // namespace

nofForester::nofForester(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofFarmhand(Job::Forester, pos, player, workplace)
{}

nofForester::nofForester(SerializedGameData& sgd, const unsigned obj_id)
    : nofFarmhand(sgd, obj_id), plantSpecies_(sgd.PopUnsignedChar())
{}

void nofForester::Serialize(SerializedGameData& sgd) const
{
    nofFarmhand::Serialize(sgd);
    sgd.PushUnsignedChar(plantSpecies_);
}

/// Malt den Arbeiter beim Arbeiten
void nofForester::DrawWorking(DrawPoint drawPt)
{
    unsigned short now_id = GAMECLIENT.Interpolate(36, current_ev);
    // Baum pflanzen
    LOADER.GetPlayerImage("rom_bobs", 48 + now_id)->DrawFull(drawPt, COLOR_WHITE, world->GetPlayer(player).color);

    // Schaufel-Sound
    if(now_id == 7 || now_id == 18)
    {
        world->GetSoundMgr().playNOSound(76, *this, (now_id == 7) ? 0 : 1, 200);
        was_sounding = true;
    }
    // Baum-Einpflanz-Sound
    else if(now_id == 35)
    {
        world->GetSoundMgr().playNOSound(57, *this, 2);
        was_sounding = true;
    }
}

unsigned short nofForester::GetCarryID() const
{
    return 0;
}

/// Abgeleitete Klasse informieren, wenn sie anfängt zu arbeiten (Vorbereitungen)
void nofForester::WorkStarted() {}

/// Abgeleitete Klasse informieren, wenn fertig ist mit Arbeiten
void nofForester::WorkFinished()
{
    // Wenn irgendwo ne Straße schon ist, NICHT einsetzen!
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(world->GetPointRoad(pos, dir) != PointRoad::None)
            return;
    }

    // Wenn Objekt ein Zierobjekt oder ein leeres Vorkommen ist, dann löschen, ansonsten den Baum NICHT einsetzen!
    if(world->GetNO(pos)->CanBeReplaced())
    {
        // Zivilisationsmodus: Die Eingänge (Setzlinge) werden erst beim Pflanzen verbraucht (Nutzer, 2026-12-15,
        // F-109). Liegen sie nicht mehr im Gebäude, wird nichts gepflanzt
        if(!ConsumePlantWares())
            return;

        world->DestroyNO(pos, false);

        unsigned char species = plantSpecies_;
        if(species == 0xFF)
        {
            // Je nach Landschaft andere Bäume pflanzbar!
            const std::array<boost::container::static_vector<unsigned char, 6>, 3> AVAILABLE_TREES = {
              {{0, 1, 2, 6, 7, 8}, {0, 1, 7}, {0, 1, 6, 8}}};
            uint8_t landscapeType = std::min<uint8_t>(world->GetLandscapeType().value, AVAILABLE_TREES.size() - 1);
            species = RANDOM_ELEMENT(AVAILABLE_TREES[landscapeType]);
        }

        // jungen Baum einsetzen (Zivilisationsmodus: die Art des verbrauchten Setzlings)
        world->SetNO(pos, new noTree(pos, species, 0));

        // BQ drumherum neu berechnen
        world->RecalcBQAroundPoint(pos);

        // Minimap Bescheid geben (neuer Baum)
        if(world->GetGameInterface())
            world->GetGameInterface()->GI_UpdateMinimap(pos);
    }
}

void nofForester::WalkingStarted()
{
    // Die Setzlinge bleiben im Gebäude, bis er pflanzt (ConsumePlantWares)
    plantSpecies_ = 0xFF;
}

bool nofForester::ConsumePlantWares()
{
    plantSpecies_ = 0xFF;
    if(!workplace || BLD_WORK_DESC[workplace->GetBuildingType()].inputs.empty())
        return true;
    if(!workplace->WaresAvailable())
        return false;
    // Ist unter den verbrauchten Waren ein Setzling (sapling in rttr:SetTree, rttr:AddTree), pflanzt er dessen Art
    for(const GoodType ware : workplace->ConsumeWares())
    {
        if(const auto species = civ::getActiveContent().GetTreeOfSapling(ware))
        {
            plantSpecies_ = static_cast<uint8_t>(*species);
            break;
        }
    }
    return true;
}

nofFarmhand::PointQuality nofForester::GetPointQuality(const MapPoint pt, bool /* isBeforeWork */) const
{
    // Der Platz muss frei sein
    BlockingManner bm = world->GetNO(pt)->GetBM();

    if(bm != BlockingManner::None)
        return PointQuality::NotPossible;
    // Auf eine wilde Pflanze dürfen nur Gebäude, Fahnen und Straßen
    if(const auto* deposit = world->GetSpecObj<noDeposit>(pt); deposit && !deposit->CanBeReplaced())
        return PointQuality::NotPossible;

    // Kein Grenzstein darf da stehen
    if(world->GetNode(pt).boundary_stones[BorderStonePos::OnPoint])
        return PointQuality::NotPossible;

    // darf außerdem nich auf einer Straße liegen
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(world->GetPointRoad(pt, dir) != PointRoad::None)
            return PointQuality::NotPossible;
    }

    // es dürfen außerdem keine Gebäude rund um den Baum stehen
    for(const MapPoint nb : world->GetNeighbours(pt))
    {
        if(world->GetNO(nb)->GetType() == NodalObjectType::Building)
            return PointQuality::NotPossible;
    }

    if(world->GetGGS().isEnabled(AddonId::FORESTER_FARM_FIELD_AVOIDANCE)
       && IsPotentialNewFieldForOwnFarm(*world, pt, player))
        return PointQuality::NotPossible;

    // Terrain untersuchen
    if(world->IsOfTerrain(pt, [](const auto& desc) { return desc.IsVital(); }))
        return PointQuality::Class1;
    else
        return PointQuality::NotPossible;
}

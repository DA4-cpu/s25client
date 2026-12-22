// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofCustomPlanter.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "buildings/nobUsual.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/CustomGraphics.h"
#include "civ/TechTree.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/BuildingConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MapGenDesc.h"
#include <algorithm>
#include <vector>

nofCustomPlanter::nofCustomPlanter(const Job job, const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofFarmhand(job, pos, player, workplace), harvest_(false)
{}

nofCustomPlanter::nofCustomPlanter(SerializedGameData& sgd, const unsigned obj_id)
    : nofFarmhand(sgd, obj_id), harvest_(sgd.PopBool())
{}

void nofCustomPlanter::Serialize(SerializedGameData& sgd) const
{
    nofFarmhand::Serialize(sgd);
    sgd.PushBool(harvest_);
}

const civ::LuaWork& nofCustomPlanter::GetWork() const
{
    RTTR_Assert(workplace);
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(workplace->GetBuildingType());
    RTTR_Assert(work && work->IsPlanter());
    return *work;
}

GoodType nofCustomPlanter::GetProduct() const
{
    const civ::Products* products =
      workplace ? civ::getActiveContent().GetProducts(workplace->GetBuildingType()) : nullptr;
    return products ? products->product : GoodType::Nothing;
}

bool nofCustomPlanter::HasInputs() const
{
    return workplace && !BLD_WORK_DESC[workplace->GetBuildingType()].inputs.empty();
}

bool nofCustomPlanter::GrowsNaturallyAt(const GameWorldBase& world, const MapPoint pt, const unsigned objIdx)
{
    if(!world.GetTechTree().GetContent().GetMapObject(objIdx))
        return false;
    // Klima und Gelände ändern sich im Spiel nicht: einmal je Knoten berechnen (ClimateMap::GetGrowthCache)
    const civ::ClimateMap& climate = world.GetClimate();
    if(const uint8_t cached = climate.GetGrowthCache(objIdx, pt))
        return cached == 2;
    const bool grows = GrowsNaturallyAt(world, pt, GetGrowRules(world, objIdx));
    climate.SetGrowthCache(objIdx, pt, grows);
    return grows;
}

std::vector<const MapResourceDesc*> nofCustomPlanter::GetGrowRules(const GameWorldBase& world, const unsigned objIdx)
{
    std::vector<const MapResourceDesc*> result;
    const civ::CustomMapObject* obj = world.GetTechTree().GetContent().GetMapObject(objIdx);
    if(!obj)
        return result;
    // The rules of the map generator are part of the description of the world (world/mapgen.lua), the content of the
    // civilization mode is loaded without them
    for(const MapResourceDesc& rule : world.GetDescription().mapGen.resources)
    {
        if(rule.object == obj->name)
            result.push_back(&rule);
    }
    return result;
}

bool nofCustomPlanter::GrowsNaturallyAt(const GameWorldBase& world, const MapPoint pt,
                                        const std::vector<const MapResourceDesc*>& rules)
{
    const civ::ClimateMap& climate = world.GetClimate();
    if(rules.empty())
        return (climate.GetTerrain(pt) & toFlag(MapGenTerrain::Land)) != 0;
    return std::any_of(rules.begin(), rules.end(),
                       [&](const MapResourceDesc* rule) { return climate.AllowsNaturally(pt, *rule); });
}

bool nofCustomPlanter::CanPlantAt(const GameWorldBase& world, const MapPoint pt, const civ::LuaWork& work)
{
    if(!work.IsPlanter())
        return false;
    // Only decoration and signs may be removed
    const NodalObjectType noType = world.GetNO(pt)->GetType();
    if(noType != NodalObjectType::Environment && noType != NodalObjectType::Nothing)
        return false;
    if(world.GetNode(pt).boundary_stones[BorderStonePos::OnPoint])
        return false;
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(world.GetPointRoad(pt, dir) != PointRoad::None)
            return false;
    }
    // Not next to buildings or other fields and objects which block the way: There must stay a way between them.
    // Flags are allowed next to it like next to stones. Kartenobjekte (noDeposit) dürfen direkt nebeneinander stehen:
    // Figuren laufen durch sie hindurch wie durch Bäume (PathConditionHuman, Nutzer 2026-12-15, F-109)
    for(const MapPoint nb : world.GetNeighbours(pt))
    {
        switch(world.GetNO(nb)->GetType())
        {
            case NodalObjectType::Building:
            case NodalObjectType::Buildingsite:
            case NodalObjectType::Grainfield:
            case NodalObjectType::Grapefield:
            case NodalObjectType::CharburnerPile: return false;
            default: break;
        }
    }
    return GrowsNaturallyAt(world, pt, static_cast<unsigned>(work.plantObject));
}

bool nofCustomPlanter::HasWaresToPlant() const
{
    return !HasInputs() || workplace->WaresAvailable();
}

bool nofCustomPlanter::AreWaresAvailable() const
{
    // A plantation that only plants needs its wares for every trip
    return GetProduct() != GoodType::Nothing || HasWaresToPlant();
}

nofFarmhand::PointQuality nofCustomPlanter::GetPointQuality(const MapPoint pt, const bool isBeforeWork) const
{
    const civ::LuaWork& work = GetWork();
    if(const auto* deposit = world->GetSpecObj<noDeposit>(pt))
    {
        // Harvest grown objects of the own kind (also natural ones) first
        if(GetProduct() != GoodType::Nothing && static_cast<int>(deposit->GetObjectIdx()) == work.plantObject
           && !deposit->IsGrowing())
            return PointQuality::Class1;
        return PointQuality::NotPossible;
    }
    // Pflanzen: Die Waren (falls es welche gibt) müssen beim Losgehen im Gebäude liegen, verbraucht werden sie erst
    // beim Pflanzen (WorkFinished)
    if(isBeforeWork && !HasWaresToPlant())
        return PointQuality::NotPossible;
    if(!CanPlantAt(*world, pt, work))
        return PointQuality::NotPossible;
    return PointQuality::Class2;
}

void nofCustomPlanter::WalkingStarted()
{
    // Das Saatgut bleibt im Gebäude, bis gepflanzt wird (Nutzer, 2026-12-15, F-109)
    harvest_ = world->GetSpecObj<noDeposit>(dest) != nullptr;
}

void nofCustomPlanter::DrawWorking(DrawPoint drawPt)
{
    const unsigned playerColor = world->GetPlayer(player).color;
    const Job look = civ::getLook(job_);
    const civ::WorkAnimation anim = harvest_ ? civ::getLookWorkAnimation(look) : civ::getLookPlantAnimation(look);
    const civ::CustomGraphics& gfx = LOADER.GetCivGraphics();
    const std::vector<glArchivItem_Bitmap_Player*>& ownFrames =
      harvest_ ? gfx.GetWorkFrames(job_) : gfx.GetPlantFrames(job_);
    const unsigned numFrames = ownFrames.empty() ? anim.numImages : static_cast<unsigned>(ownFrames.size());
    const unsigned nowId = GAMECLIENT.Interpolate(anim.interpolateSteps, current_ev);
    const unsigned frame = nowId % numFrames;
    if(ownFrames.empty())
        LOADER.GetPlayerImage("rom_bobs", anim.firstImage + frame)
          ->DrawFull(drawPt + anim.offset, COLOR_WHITE, playerColor);
    else
        ownFrames[frame]->DrawFull(drawPt, COLOR_WHITE, playerColor);
    if(anim.soundVolume > 0 && frame == std::min(anim.soundImage, numFrames - 1))
    {
        world->GetSoundMgr().playNOSound(anim.sound, *this, nowId, anim.soundVolume);
        was_sounding = true;
    }
}

unsigned short nofCustomPlanter::GetCarryID() const
{
    // Carry the product like a carrier (graphics of the ware)
    const GoodType carried = ware ? *ware : GetProduct();
    return CARRY_ID_CARRIER_OFFSET
           + static_cast<unsigned short>(carried == GoodType::Nothing ? GoodType::Stones : carried);
}

bool nofCustomPlanter::HarvestPiece()
{
    auto* deposit = world->GetSpecObj<noDeposit>(pos);
    if(!deposit || deposit->IsGrowing() || static_cast<int>(deposit->GetObjectIdx()) != GetWork().plantObject)
        return false;
    if(deposit->IsSmall())
    {
        // Last ware: The object disappears
        world->DestroyNO(pos);
        world->RecalcBQAroundPoint(pos);
    } else
        deposit->Collect();
    return true;
}

void nofCustomPlanter::WorkFinished()
{
    const civ::LuaWork& work = GetWork();
    ware = std::nullopt;
    if(harvest_)
    {
        if(HarvestPiece())
            ware = GetProduct();
    } else
    {
        // Der Punkt kann inzwischen unbrauchbar geworden sein (z. B. eine Fahne daneben): Dann wird nichts gepflanzt
        // und nichts verbraucht, das Saatgut bleibt im Gebäude, nur der Weg war umsonst (Nutzer, 2026-12-15, F-109).
        // Das Saatgut wird erst jetzt verbraucht; liegt es nicht mehr im Gebäude, wird auch nicht gepflanzt
        if(!CanPlantAt(*world, pos, work))
            return;
        bool fertilized = false;
        if(HasInputs())
        {
            if(!workplace || !workplace->WaresAvailable())
                return;
            workplace->ConsumeWares(&fertilized);
        }
        const auto objIdx = static_cast<unsigned>(work.plantObject);
        world->DestroyNO(pos, false);
        // Mit Dünger (rttr:SetFertilizer, z. B. Compost) wächst es schneller
        const unsigned growthSpeed = fertilized ? civ::getActiveContent().GetFertilizedGrowthSpeed() : 100u;
        world->SetNO(pos, noDeposit::CreatePlanted(pos, objIdx, growthSpeed));
        world->RecalcBQAroundPoint(pos);
    }
    if(world->GetGameInterface())
        world->GetGameInterface()->GI_UpdateMinimap(pos);
}

// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofCustomCollector.h"
#include "EventManager.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SoundManager.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/CustomGraphics.h"
#include "civ/Guests.h"
#include "civ/Recipes.h"
#include "helpers/containerUtils.h"
#include "network/GameClient.h"
#include "nofStonemason.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/JobConsts.h"
#include <algorithm>
#include <vector>

nofCustomCollector::nofCustomCollector(const Job job, const MapPoint pos, const unsigned char player,
                                       nobUsual* workplace)
    : nofFarmhand(job, pos, player, workplace)
{}

nofCustomCollector::nofCustomCollector(SerializedGameData& sgd, const unsigned obj_id) : nofFarmhand(sgd, obj_id) {}

const civ::LuaWork& nofCustomCollector::GetWork() const
{
    RTTR_Assert(workplace);
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(workplace->GetBuildingType());
    RTTR_Assert(work && work->IsCollector());
    return *work;
}

GoodType nofCustomCollector::GetProduct() const
{
    const civ::Products* products =
      workplace ? civ::getActiveContent().GetProducts(workplace->GetBuildingType()) : nullptr;
    if(!products)
        return GoodType::Nothing;
    const std::optional<unsigned> recipe = workplace->GetChosenRecipe();
    return recipe && *recipe < products->recipes.size() ? products->recipes[*recipe].products.front().ware :
                                                          products->product;
}

unsigned nofCustomCollector::GetObjectIdx() const
{
    return GetWork().GetCollectObject(workplace->GetChosenRecipe().value_or(0u));
}

bool nofCustomCollector::ChoosesRecipeOutside() const
{
    return workplace && GetWork().HasSeveralSources();
}

MapPoint nofCustomCollector::FindWorkPoint(bool& wait)
{
    const civ::LuaWork& work = GetWork();
    if(!work.HasSeveralSources())
        return SearchPoint(wait);
    for(const unsigned recipe : civ::getRecipeOrder(*world, *workplace, civ::RecipeInputs::InBuilding))
    {
        workplace->SetChosenRecipe(recipe);
        const MapPoint result = SearchPoint(wait);
        if(result.isValid())
            return result;
    }
    workplace->SetChosenRecipe(std::nullopt);
    // Nur Vorkommen, die gerade nicht gebraucht werden oder zu denen ein Eingang fehlt: Er wartet, das Gebäude ist
    // nicht ohne Rohstoffe
    if(!wait)
    {
        wait = world->CheckPointsInRadius(
          pos, work.collectRadius,
          [&](const MapPoint pt, unsigned) {
              if(world->GetNO(pt)->GetType() == NodalObjectType::Granite
                 && helpers::contains(work.collectObjects, civ::STONE_PILES))
                  return true;
              const auto* deposit = world->GetSpecObj<noDeposit>(pt);
              if(deposit && helpers::contains(work.collectObjects, deposit->GetObjectIdx()))
                  return true;
              const civ::GuestList* guests = civ::getHostGuests(*world, pt);
              return guests && guests->HasAny(work.collectObjects);
          },
          false);
    }
    return MapPoint::Invalid();
}

void nofCustomCollector::DrawWorking(DrawPoint drawPt)
{
    const unsigned playerColor = world->GetPlayer(player).color;
    // Like the look job (e.g. dig with the shovel like the planer) or the own images of the worker
    const civ::WorkAnimation anim = civ::getLookWorkAnimation(civ::getLook(job_));
    const std::vector<glArchivItem_Bitmap_Player*>& ownFrames = LOADER.GetCivGraphics().GetWorkFrames(job_);
    const unsigned numFrames = ownFrames.empty() ? anim.numImages : static_cast<unsigned>(ownFrames.size());
    const unsigned nowId = GAMECLIENT.Interpolate(anim.interpolateSteps, current_ev);
    const unsigned frame = nowId % numFrames;
    if(ownFrames.empty())
        LOADER.GetPlayerImage("rom_bobs", anim.firstImage + frame)
          ->DrawFull(drawPt + anim.offset, COLOR_WHITE, playerColor);
    else
        ownFrames[frame]->DrawFull(drawPt, COLOR_WHITE, playerColor);
    if(frame == std::min(anim.soundImage, numFrames - 1))
    {
        world->GetSoundMgr().playNOSound(anim.sound, *this, nowId, anim.soundVolume);
        was_sounding = true;
    }
}

unsigned short nofCustomCollector::GetCarryID() const
{
    // Carry the product like a carrier (graphics of the ware)
    const GoodType carried = ware ? *ware : GetProduct();
    return CARRY_ID_CARRIER_OFFSET
           + static_cast<unsigned short>(carried == GoodType::Nothing ? GoodType::Stones : carried);
}

void nofCustomCollector::WorkFinished()
{
    if(!CollectPiece())
        return; // Gone (should not happen as the point is reserved)
    ware = GetProduct();
}

bool nofCustomCollector::CollectsGuest() const
{
    const civ::CustomMapObject* obj = civ::getActiveContent().GetMapObject(GetObjectIdx());
    return obj && obj->guest;
}

bool nofCustomCollector::CollectPiece()
{
    if(GetObjectIdx() == civ::STONE_PILES)
        return nofStonemason::HewStoneAt(*world, pos);
    if(CollectsGuest())
    {
        civ::GuestList* guests = civ::getHostGuests(*world, pos);
        return guests && guests->Take(GetObjectIdx(), GetEvMgr().GetCurrentGF());
    }
    auto* deposit = world->GetSpecObj<noDeposit>(pos);
    if(!deposit || deposit->GetObjectIdx() != GetObjectIdx() || deposit->IsEmpty())
        return false;
    if(deposit->DisappearsWithNextWare())
    {
        // Last ware: The object disappears
        world->DestroyNO(pos);
        if(world->GetGameInterface())
            world->GetGameInterface()->GI_UpdateMinimap(pos);
        world->RecalcBQAroundPoint(pos);
    } else
        deposit->Collect();
    return true;
}

nofFarmhand::PointQuality nofCustomCollector::GetPointQuality(const MapPoint pt, bool /* isBeforeWork */) const
{
    const civ::LuaWork& work = GetWork();
    if(GetObjectIdx() == civ::STONE_PILES)
    {
        return world->GetNO(pt)->GetType() == NodalObjectType::Granite ? PointQuality::Class1 :
                                                                         PointQuality::NotPossible;
    }
    if(CollectsGuest())
    {
        // Ein Wirt, dessen Gast gerade mindestens eine Einheit hat
        const civ::GuestList* guests = civ::getHostGuests(*world, pt);
        if(guests && guests->GetAmount(GetObjectIdx(), GetEvMgr().GetCurrentGF()) > 0)
            return PointQuality::Class1;
        return PointQuality::NotPossible;
    }
    const auto* deposit = world->GetSpecObj<noDeposit>(pt);
    // Nicht, solange es wächst (gepflanzt) oder leer ist, und nicht mit einem verschonten Gast (collect = { spare })
    if(deposit && deposit->GetObjectIdx() == GetObjectIdx() && deposit->CanBeCollected()
       && !deposit->GetGuests().HasAny(work.spare))
        return PointQuality::Class1;
    return PointQuality::NotPossible;
}

bool nofCustomCollector::WaitsFor(const MapPoint pt) const
{
    if(!CollectsGuest())
    {
        // Ein leeres Vorkommen wächst nach
        const auto* deposit = world->GetSpecObj<noDeposit>(pt);
        return deposit && deposit->IsEmpty() && deposit->GetObjectIdx() == GetObjectIdx();
    }
    const civ::GuestList* guests = civ::getHostGuests(*world, pt);
    return guests && guests->Has(GetObjectIdx());
}

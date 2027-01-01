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
#include "civ/Recipes.h"
#include "civ/SourcesAtPlace.h"
#include "civ/TechTree.h"
#include "helpers/containerUtils.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noDeposit.h"
#include "gameData/BuildingConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MapGenDesc.h"
#include <algorithm>
#include <tuple>
#include <vector>

namespace {
/// So lange läuft eine Figur einen Knoten weit
constexpr unsigned WALK_GFS_PER_NODE = 20;
/// Ernte ÷ Zeit in ganzen Zahlen (FindPlantPoint): fein genug für Unterschiede von weniger als 1 %
constexpr unsigned WORTH_PER_PERCENT = 100000;
constexpr unsigned MAX_WORTH = 0xFFFFFFFF;
} // namespace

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
    if(!products)
        return GoodType::Nothing;
    const std::optional<unsigned> recipe = workplace->GetChosenRecipe();
    return recipe && *recipe < products->recipes.size() ? products->recipes[*recipe].products.front().ware :
                                                          products->product;
}

unsigned nofCustomPlanter::GetObjectIdx() const
{
    return GetWork().GetPlantObject(workplace->GetChosenRecipe().value_or(0u));
}

bool nofCustomPlanter::ChoosesRecipeOutside() const
{
    return workplace && GetWork().HasSeveralSources();
}

MapPoint nofCustomPlanter::FindWorkPoint(bool& wait)
{
    const civ::LuaWork& work = GetWork();
    const auto searchHarvest = [&]() {
        searchHarvest_ = true;
        const MapPoint result = SearchPoint(wait);
        searchHarvest_ = std::nullopt;
        return result;
    };
    if(!work.HasSeveralSources())
    {
        const MapPoint result = searchHarvest();
        return result.isValid() ? result : FindPlantPoint();
    }
    const std::vector<unsigned> wanted = civ::getRecipeOrder(*world, *workplace, civ::RecipeInputs::Any);
    for(const unsigned recipe : wanted)
    {
        workplace->SetChosenRecipe(recipe);
        const MapPoint result = searchHarvest();
        if(result.isValid())
            return result;
    }
    // Felder jeder Pflanze im Umkreis (wachsend und reif)
    const unsigned numRecipes = workplace->GetNumRecipes();
    const std::vector<unsigned> fields = civ::countFieldsOfRecipes(*world, *workplace);
    for(const unsigned recipe : civ::getRecipeOrder(*world, *workplace, civ::RecipeInputs::InBuilding, fields))
    {
        workplace->SetChosenRecipe(recipe);
        const MapPoint result = FindPlantPoint();
        if(result.isValid())
            return result;
    }
    for(unsigned recipe = 0; recipe < numRecipes; ++recipe)
    {
        if(fields[recipe] == 0 || helpers::contains(wanted, recipe))
            continue;
        workplace->SetChosenRecipe(recipe);
        const MapPoint result = searchHarvest();
        if(result.isValid())
            return result;
    }
    workplace->SetChosenRecipe(std::nullopt);
    return MapPoint::Invalid();
}

MapPoint nofCustomPlanter::FindPlantPoint() const
{
    if(!HasWaresToPlant())
        return MapPoint::Invalid();
    struct Place
    {
        MapPoint pt;
        bool onEmptyDeposit;
        unsigned worth, growth, distance;
        /// Der bessere Platz zuerst
        auto GetKey() const { return std::make_tuple(onEmptyDeposit, MAX_WORTH - worth, MAX_WORTH - growth, distance); }
    };
    const unsigned objIdx = GetObjectIdx();
    const civ::Content& content = civ::getActiveContent();
    const unsigned stepGFs = workplace->GetStepGFs();
    std::vector<Place> places;
    for(const MapPoint pt : world->GetPointsInRadius(pos, GetWork().plantRadius))
    {
        if(world->GetNode(pt).reserved || !CanPlantAt(*world, pt, objIdx))
            continue;
        const unsigned growth = GetGrowthAt(*world, pt, objIdx);
        const unsigned distance = world->CalcDistance(pos, pt);
        // Hin und zurück, dazu der Weg zwischen Haus und Fahne
        const unsigned walkGFs = 2u * (distance + 1u) * WALK_GFS_PER_NODE;
        places.push_back({pt, world->GetNO(pt)->GetType() == NodalObjectType::Deposit,
                          content.GetHarvestPercent(growth, false) * WORTH_PER_PERCENT / (stepGFs + walkGFs), growth,
                          distance});
    }
    std::stable_sort(places.begin(), places.end(),
                     [](const Place& lhs, const Place& rhs) { return lhs.GetKey() < rhs.GetKey(); });
    // Unter gleich guten würfelt er. Den Weg erst jetzt suchen, fast immer passt gleich der erste
    for(auto it = places.begin(); it != places.end();)
    {
        const auto end =
          std::find_if(it, places.end(), [&](const Place& place) { return it->GetKey() < place.GetKey(); });
        std::vector<MapPoint> reachable;
        for(; it != end; ++it)
        {
            if(world->FindHumanPath(pos, it->pt, 20))
                reachable.push_back(it->pt);
        }
        if(!reachable.empty())
            return RANDOM_ELEMENT(reachable);
    }
    return MapPoint::Invalid();
}

bool nofCustomPlanter::HasInputs() const
{
    return workplace && !BLD_WORK_DESC[workplace->GetBuildingType()].inputs.empty();
}

bool nofCustomPlanter::GrowsNaturallyAt(const GameWorldBase& world, const MapPoint pt, const unsigned objIdx)
{
    return GetGrowthAt(world, pt, objIdx) > 0;
}

unsigned nofCustomPlanter::GetGrowthAt(const GameWorldBase& world, const MapPoint pt, const unsigned objIdx)
{
    if(!world.GetTechTree().GetContent().GetMapObject(objIdx))
        return 0;
    // Klima und Gelände ändern sich im Spiel nicht: einmal je Knoten berechnen (ClimateMap::GetGrowthCache)
    const civ::ClimateMap& climate = world.GetClimate();
    if(const std::optional<unsigned> cached = climate.GetGrowthCache(objIdx, pt))
        return *cached;
    const std::vector<const MapResourceDesc*> rules = GetGrowRules(world, objIdx);
    unsigned growth = 0;
    if(rules.empty())
        growth = GrowsNaturallyAt(world, pt, rules) ? civ::MAX_GROWTH : 0u;
    for(const MapResourceDesc* rule : rules)
        growth = std::max(growth, climate.GetGrowth(pt, *rule));
    climate.SetGrowthCache(objIdx, pt, growth);
    return growth;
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

bool nofCustomPlanter::CanPlantAnyAt(const GameWorldBase& world, const MapPoint pt, const civ::LuaWork& work)
{
    for(unsigned recipe = 0; recipe < work.plantObjects.size(); ++recipe)
    {
        if(!work.IsWildOnly(recipe) && CanPlantAt(world, pt, work.plantObjects[recipe]))
            return true;
    }
    return false;
}

bool nofCustomPlanter::CanPlantAt(const GameWorldBase& world, const MapPoint pt, const unsigned objIdx)
{
    return IsFreeForPlants(world, pt) && GrowsNaturallyAt(world, pt, objIdx);
}

bool nofCustomPlanter::IsFreeForPlants(const GameWorldBase& world, const MapPoint pt)
{
    // Only decoration, signs and empty deposits may be removed
    if(!world.GetNO(pt)->CanBeReplaced())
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
    return true;
}

bool nofCustomPlanter::HasWaresToPlant() const
{
    // Nur wild geerntet (wildOnly): Diese Pflanze pflanzt niemand
    if(GetWork().IsWildOnly(workplace->GetChosenRecipe().value_or(0u)))
        return false;
    if(!HasInputs())
        return true;
    const std::optional<unsigned> recipe = workplace->GetChosenRecipe();
    return ChoosesRecipeOutside() && recipe ? workplace->HasWaresForRecipe(*recipe) : workplace->WaresAvailable();
}

bool nofCustomPlanter::AreWaresAvailable() const
{
    // A plantation that only plants needs its wares for every trip
    return GetProduct() != GoodType::Nothing || HasWaresToPlant();
}

nofFarmhand::PointQuality nofCustomPlanter::GetPointQuality(const MapPoint pt, const bool isBeforeWork) const
{
    // Auf einem leeren Vorkommen kann er pflanzen (unten), am schlechtesten von allen Plätzen (SearchPoint)
    if(const auto* deposit = world->GetSpecObj<noDeposit>(pt); deposit && !deposit->IsEmpty())
    {
        // Harvest grown objects of the own kind (also natural ones) first
        if(searchHarvest_.value_or(true) && GetProduct() != GoodType::Nothing
           && deposit->GetObjectIdx() == GetObjectIdx() && !deposit->IsGrowing())
            return PointQuality::Class1;
        return PointQuality::NotPossible;
    }
    if(searchHarvest_.value_or(false))
        return PointQuality::NotPossible;
    // Pflanzen: Die Waren (falls es welche gibt) müssen beim Losgehen im Gebäude liegen, verbraucht werden sie erst
    // beim Pflanzen (WorkFinished)
    if(isBeforeWork && !HasWaresToPlant())
        return PointQuality::NotPossible;
    if(!CanPlantAt(*world, pt, GetObjectIdx()))
        return PointQuality::NotPossible;
    return PointQuality::Class2;
}

void nofCustomPlanter::WalkingStarted()
{
    // Das Saatgut bleibt im Gebäude, bis gepflanzt wird (Nutzer, 2026-12-15, F-109)
    const auto* deposit = world->GetSpecObj<noDeposit>(dest);
    harvest_ = deposit && !deposit->IsEmpty();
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
    if(!deposit || !deposit->CanBeCollected() || deposit->GetObjectIdx() != GetObjectIdx())
        return false;
    // Die Ernte hängt am Klima (T9). Wo die Regeln die Pflanze nicht wachsen lassen, steht sie nur, wenn jemand sie
    // dorthin gesetzt hat: volle Ernte
    const unsigned growth = GetGrowthAt(*world, pos, GetObjectIdx());
    harvestPercent_ =
      civ::getActiveContent().GetHarvestPercent(growth > 0 ? growth : civ::MAX_GROWTH, deposit->IsFertilized());
    if(deposit->DisappearsWithNextWare())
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
        const unsigned objIdx = GetObjectIdx();
        if(!CanPlantAt(*world, pos, objIdx))
            return;
        bool fertilized = false;
        if(HasInputs())
        {
            if(!workplace || !HasWaresToPlant())
                return;
            workplace->ConsumeWares(&fertilized);
        }
        world->DestroyNO(pos, false);
        // Das Tempo hängt am Klima des Knotens (T9). Mit Dünger (rttr:SetFertilizer, z. B. Compost) wächst es schneller
        // Beispiel: 25 % Wachstum und 1,5-faches Tempo durch Dünger sind 37 % des vollen Tempos
        const unsigned fertilizedSpeed = fertilized ? civ::getActiveContent().GetFertilizedGrowthSpeed() : 100u;
        const unsigned growthSpeed = std::max(1u, GetGrowthAt(*world, pos, objIdx) * fertilizedSpeed / 100u);
        world->SetNO(pos, noDeposit::CreatePlanted(pos, objIdx, growthSpeed, fertilized));
        world->RecalcBQAroundPoint(pos);
    }
    if(world->GetGameInterface())
        world->GetGameInterface()->GI_UpdateMinimap(pos);
}

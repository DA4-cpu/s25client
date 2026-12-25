// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofWoodcutter.h"

#include "GamePlayer.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "buildings/nobUsual.h"
#include "civ/Content.h"
#include "civ/Recipes.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorld.h"
#include "nodeObjs/noTree.h"

nofWoodcutter::nofWoodcutter(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofFarmhand(Job::Woodcutter, pos, player, workplace)
{}

nofWoodcutter::nofWoodcutter(SerializedGameData& sgd, const unsigned obj_id)
    : nofFarmhand(sgd, obj_id), felledTree_(sgd.PopUnsignedChar())
{}

void nofWoodcutter::Serialize(SerializedGameData& sgd) const
{
    nofFarmhand::Serialize(sgd);
    sgd.PushUnsignedChar(felledTree_);
}

std::optional<unsigned> nofWoodcutter::GetFelledTree() const
{
    if(felledTree_ == 0xFF)
        return std::nullopt;
    return felledTree_;
}

/// Malt den Arbeiter beim Arbeiten
void nofWoodcutter::DrawWorking(DrawPoint drawPt)
{
    unsigned short nowId = GAMECLIENT.Interpolate(118, current_ev);

    if(nowId < 10)
    {
        // 1. Ein Stück vom Baum nach links laufen
        LOADER.getBobSprite(world->GetPlayer(player).nation, Job::Woodcutter, Direction::West, nowId % 8)
          .draw(drawPt - DrawPoint(nowId, 0), COLOR_WHITE, world->GetPlayer(player).color);
    } else if(nowId < 82)
    {
        // 2. Hacken
        LOADER.GetPlayerImage("rom_bobs", 24 + (nowId - 10) % 8)
          ->DrawFull(drawPt - DrawPoint(9, 0), COLOR_WHITE, world->GetPlayer(player).color);

        if((nowId - 10) % 8 == 3)
        {
            world->GetSoundMgr().playNOSound(53, *this, nowId);
            was_sounding = true;
        }

    } else if(nowId < 105)
    {
        // 3. Warten bis Baum umfällt
        LOADER.GetPlayerImage("rom_bobs", 24)
          ->DrawFull(drawPt - DrawPoint(9, 0), COLOR_WHITE, world->GetPlayer(player).color);

        if(nowId == 90)
        {
            world->GetSoundMgr().playNOSound(85, *this, nowId);
            was_sounding = true;
        }
    } else if(nowId < 115)
    {
        // 4. Wieder zurückgehen nach rechts
        LOADER.getBobSprite(world->GetPlayer(player).nation, Job::Woodcutter, Direction::East, (nowId - 105) % 8)
          .draw(drawPt - DrawPoint(9 - (nowId - 105), 0), COLOR_WHITE, world->GetPlayer(player).color);
    } else
    {
        // 5. kurz am Baum warten (quasi Baumstamm in die Hand nehmen)
        LOADER.getBobSprite(world->GetPlayer(player).nation, Job::Woodcutter, Direction::East, 1)
          .draw(drawPt, COLOR_WHITE, world->GetPlayer(player).color);
    }
}

unsigned short nofWoodcutter::GetCarryID() const
{
    return 61;
}

/// Abgeleitete Klasse informieren, wenn sie anfängt zu arbeiten (Vorbereitungen)
void nofWoodcutter::WorkStarted()
{
    RTTR_Assert(world->GetSpecObj<noTree>(dest)->GetType() == NodalObjectType::Tree);

    auto* tree = world->GetSpecObj<noTree>(dest);
    // Die Art bestimmt das Holz und die Nebenprodukte mit tree (Zivilisationsmodus)
    felledTree_ = static_cast<uint8_t>(tree->GetSpecies());
    tree->FallSoon();
}

/// Abgeleitete Klasse informieren, wenn fertig ist mit Arbeiten
void nofWoodcutter::WorkFinished()
{
    // Holz in die Hand nehmen
    ware = TakeStepProduct(GoodType::Wood);
    // Zivilisationsmodus: das Holz der gefällten Art (rttr:SetTree, rttr:AddTree), sonst das Produkt des Holzfällers
    const civ::TreeSpecies* species = civ::getActiveContent().GetTreeSpecies(felledTree_);
    if(ware && species && species->wood != GoodType::Nothing)
        ware = species->wood;
}

/// Returns the quality of this working point or determines if the worker can work here at all
nofFarmhand::PointQuality nofWoodcutter::GetPointQuality(const MapPoint pt, const bool isBeforeWork) const
{
    // Gibt es hier an dieser Position einen Baum und ist dieser ausgewachsen?
    // außerdem keine Ananas fällen!
    const noBase* no = world->GetNO(pt);
    if(no->GetType() == NodalObjectType::Tree)
    {
        const auto* tree = static_cast<const noTree*>(no);
        // Zivilisationsmodus: keine Bäume mit einem verschonten Gast (collect = { spare = ... }) und nur Arten, deren
        // Holz die Gesamtverteilung will (Nutzer 2026-12-23). Das zählt beim Losgehen, danach fällt er den Baum. Ein
        // rodender Holzfäller macht Land frei: Er fällt jede Art, auch wenn ihr Holz Überschuss ist (F-205)
        if(CanFell(*tree)
           && (!isBeforeWork || world->GetPlayer(player).IsClearingWoodcutter(workplace->GetPos())
               || civ::isTreeWanted(*world, player, tree->GetSpecies())))
            return PointQuality::Class1;
    }

    return PointQuality::NotPossible;
}

bool nofWoodcutter::CanFell(const noTree& tree) const
{
    return tree.IsFullyGrown() && tree.ProducesWood()
           && !tree.GetGuests().HasAny(civ::getActiveContent().GetSpare(workplace->GetBuildingType()));
}

bool nofWoodcutter::WaitsFor(const MapPoint pt) const
{
    // Bäume, deren Holz gerade Überschuss ist: Er wartet, bis es wieder gebraucht wird. Es fehlt ihm nichts
    const auto* tree = world->GetSpecObj<noTree>(pt);
    return tree && CanFell(*tree);
}

void nofWoodcutter::WorkAborted()
{
    nofFarmhand::WorkAborted();
    // Dem Baum Bescheid sagen
    if(state == State::Work)
        world->GetSpecObj<noTree>(pos)->DontFall();
}

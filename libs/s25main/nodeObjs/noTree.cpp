// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "noTree.h"

#include "EventManager.h"
#include "FOWObjects.h"
#include "GameInterface.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "addons/const_addons.h"
#include "civ/Climate.h"
#include "civ/Content.h"
#include "civ/Research.h"
#include "network/GameClient.h"
#include "noAnimal.h"
#include "noDisappearingMapEnvObject.h"
#include "noExtension.h"
#include "ogl/glSmartBitmap.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "gameData/MapGenDesc.h"
#include <algorithm>
#include <array>
#include <utility>
#include <vector>

unsigned short noTree::DRAW_COUNTER = 0;

namespace {
/// Eingebaute Art, deren Bilder die Baumart nutzt (neue Arten aus rttr:AddTree: ihr look)
unsigned getTreeLook(const unsigned species)
{
    const civ::TreeSpecies* desc = civ::getActiveContent().GetTreeSpecies(species);
    return desc ? desc->look : std::min(species, civ::NUM_BUILTIN_TREE_SPECIES - 1u);
}
/// Einfärbung der Bilder der Baumart (0xRRGGBB)
unsigned getTreeTint(const unsigned species)
{
    const civ::TreeSpecies* desc = civ::getActiveContent().GetTreeSpecies(species);
    return desc ? desc->tint : 0xFFFFFFu;
}
} // namespace

noTree::noTree(const MapPoint pos, const unsigned char type, const unsigned char size)
    : noCoordBase(NodalObjectType::Tree, pos), type(type), size(size), event(nullptr), produce_animal_event(nullptr)
{
    // Wenn der Baum klein ist, muss später mal wachsen
    if(!size)
    {
        event = GetEvMgr().AddEvent(this, WAIT_LENGTH);
        state = State::GrowingWait;
    } else
        state = State::Nothing;

    // Every nth tree produces animals, but no palm and pineapple trees (neue Arten wie die Art ihrer Bilder)
    const std::array<unsigned, 6> TREESPERANIMALSPAWN = {20, 13, 10, 6, 4, 2};
    const unsigned look = getTreeLook(type);
    // Im Original entstehen Tiere nicht bei Palmen und Ananas. Auf erzeugten Karten des Zivilisationsmodus bei jeder
    // Baumart: Dort bestimmt die Zone, welche Tiere es sind (ProduceAnimal), und die heißen Zonen haben fast nur Palmen
    const bool isZoneMap = civ::isEnabled(*world) && world->HasClimate() && world->GetClimate().HasClimate();
    produce_animals = (look < 3 || look > 5 || isZoneMap)
                      && (RANDOM_RAND(TREESPERANIMALSPAWN[world->GetGGS().getSelection(AddonId::MORE_ANIMALS)]) == 0);

    // Falls das der Fall ist, dann wollen wir doch gleich mal eins produzieren
    if(produce_animals)
        produce_animal_event = GetEvMgr().AddEvent(this, 6000 + RANDOM_RAND(2000), 3);
}

noTree::~noTree() = default;

void noTree::Destroy()
{
    GetEvMgr().RemoveEvent(produce_animal_event);
    noCoordBase::Destroy();
}

void noTree::Serialize(SerializedGameData& sgd) const
{
    noCoordBase::Serialize(sgd);

    sgd.PushUnsignedChar(type);
    sgd.PushUnsignedChar(size);
    sgd.PushEnum<uint8_t>(state);
    sgd.PushEvent(event);
    sgd.PushEvent(produce_animal_event);
    sgd.PushBool(produce_animals);
    guests_.Serialize(sgd);
}

noTree::noTree(SerializedGameData& sgd, const unsigned obj_id)
    : noCoordBase(sgd, obj_id), type(sgd.PopUnsignedChar()), size(sgd.PopUnsignedChar()), state(sgd.Pop<State>()),
      event(sgd.PopEvent()), produce_animal_event(sgd.PopEvent()), produce_animals(sgd.PopBool())
{
    guests_.Deserialize(sgd);
}

bool noTree::ProducesWood() const
{
    return civ::getActiveContent().IsFellable(type);
}

void noTree::Draw(DrawPoint drawPt)
{
    // Neue Baumarten (rttr:AddTree): die Bilder einer eingebauten Art, eingefärbt
    const unsigned look = getTreeLook(type);
    const unsigned tint = getTreeTint(type);
    switch(state)
    {
        case State::Nothing:
        case State::FallingWait:
        {
            // Wenn er ausgewachsen ist, dann animiert zeichnen
            LOADER
              .tree_cache[look]
                         [GAMECLIENT.GetGlobalAnimation(8, 7 - GetX() % 2, 3 + GetY() % 3, GetX() * GetY() * 10 * type)]
              .draw(drawPt, 0xFF000000u | tint);

            // Gäste (Zivilisationsmodus, z.B. Harz) neben dem Stamm
            if(!guests_.empty())
                guests_.Draw(drawPt, GetEvMgr().GetCurrentGF());

            // je mehr Bäume gezeichnet, desto mehr Vogelgezwitscher
            ++DRAW_COUNTER;
        }
        break;
        case State::GrowingWait:
        {
            // normal zeichnen, wächst nicht
            LOADER.tree_cache[look][8 + size].draw(drawPt, 0xFF000000u | tint);
        }
        break;
        case State::GrowingGrow:
        {
            // alten Baum ausblenden
            unsigned transparency = (GAMECLIENT.Interpolate(0xFF, event)) << 24;

            LOADER.tree_cache[look][8 + size].draw(drawPt, (0xFF000000u - transparency) | tint);

            if(size == 2)
            {
                LOADER.tree_cache[look][0].draw(drawPt, transparency | tint);
            } else
            {
                LOADER.tree_cache[look][8 + size + 1].draw(drawPt, transparency | tint);
            }
        }
        break;
        case State::FallingFall:
        {
            // Umfallen beschleunigen --> für erste Frames mehr Zeit
            unsigned short i = GAMECLIENT.Interpolate(9, event);

            if(i < 4)
                i = 0;
            else if(i < 7)
                i = 1;
            else
                i = 2;

            LOADER.tree_cache[look][11 + i].draw(drawPt, 0xFF000000u | tint);
        }
        break;
        case State::FallingFallen:
        {
            LOADER.tree_cache[look][14].draw(drawPt, 0xFF000000u | tint);
        }
        break;
    }
}

void noTree::HandleEvent(const unsigned id)
{
    // Ein Tier-Produzier-Event?
    if(id == 3)
    {
        // Neues Tier erzeugen
        ProduceAnimal();
        // nächstes Event anmelden
        produce_animal_event = GetEvMgr().AddEvent(this, 6000 + RANDOM_RAND(2000), 3);

        return;
    }

    switch(state)
    {
        case State::GrowingWait:
        {
            // Der Baum hat gewartet, also wächst er jetzt
            event = GetEvMgr().AddEvent(this, GROWING_LENGTH);
            state = State::GrowingGrow;
        }
        break;
        case State::GrowingGrow:
        {
            // Wenn er ausgewachsen ist, dann nicht, ansonsten nochmal ein "Warteevent" anmelden, damit er noch weiter
            // wächst
            if(++size != 3)
            {
                event = GetEvMgr().AddEvent(this, WAIT_LENGTH);
                // Erstmal wieder bis zum nächsten Wachsstumsschub warten
                state = State::GrowingWait;
            } else
            {
                // bin nun ausgewachsen
                state = State::Nothing;
                event = nullptr;
                // Zivilisationsmodus: ein neuer Wirt, er kann Gäste bekommen (rttr:AddMapResource mit host)
                civ::addGuests(*world, pos);
            }
        }
        break;
        case State::FallingWait:
        {
            // Jetzt umfallen. Der Wirt ist weg, seine Gäste auch
            state = State::FallingFall;
            guests_.Clear();

            event = GetEvMgr().AddEvent(this, 15);
        }
        break;
        case State::FallingFall:
        {
            // Baum ist gefallen, nach bestimmer Zeit verschwinden
            state = State::FallingFallen;
            event = GetEvMgr().AddEvent(this, 28);
        }
        break;
        case State::FallingFallen:
        {
            // Baum verschwindet nun und es bleibt ein Baumstumpf zurück
            event = nullptr;
            GetEvMgr().AddToKillList(this);

            // Due to the "build headquarters" cheat, there could be an HQ in these directions. Replace stump with
            // extension which would have otherwise been placed in noBaseBuilding ctor.
            bool shouldPlaceStump = true;
            for(const Direction i : {Direction::East, Direction::SouthEast, Direction::SouthWest})
            {
                const noBase* neighborNo = world->GetNO(world->GetNeighbour(pos, i));

                if(neighborNo->GetType() == NodalObjectType::Building
                   && static_cast<const noBaseBuilding*>(neighborNo)->GetBuildingType() == BuildingType::Headquarters)
                {
                    world->SetNO(pos, new noExtension(this), true);
                    shouldPlaceStump = false;
                    break;
                }
            }

            if(shouldPlaceStump)
            {
                world->SetNO(pos, new noDisappearingMapEnvObject(pos, 531), true);
                world->RecalcBQAroundPoint(pos);
            }

            // Minimap Bescheid geben (Baum gefallen)
            if(world->GetGameInterface())
                world->GetGameInterface()->GI_UpdateMinimap(pos);
        }
        break;
        default: break;
    }
}

std::unique_ptr<FOWObject> noTree::CreateFOWObject() const
{
    return std::make_unique<fowTree>(type, size);
}

void noTree::FallSoon()
{
    // Warten bis der Holzfäller fertig ist und der Baum dann umfällt
    event = GetEvMgr().AddEvent(this, 105);
    state = State::FallingWait;
}

void noTree::DontFall()
{
    if(state == State::FallingWait)
        GetEvMgr().RemoveEvent(event);
}

void noTree::ProduceAnimal()
{
    // Zivilisationsmodus auf erzeugten Karten: ein Landtier aus dem Paket der Zone an diesem Knoten (rttr:AddMapZone,
    // animals), nach seinen Gewichten. So bleiben die Tiere einer Zone über die ganze Partie ihre eigenen
    if(civ::isEnabled(*world))
    {
        const civ::ClimateMap& climate = world->GetClimate();
        if(climate.HasClimate() && climate.GetZone(pos) >= 0)
        {
            const civ::Content& content = civ::getActiveContent();
            std::vector<std::pair<std::vector<unsigned>, unsigned>> candidates;
            unsigned total = 0;
            if(const MapZonePackageDesc* package = civ::getZonePackage(*world, pos))
            {
                for(const auto& [name, weight] : package->animals)
                {
                    std::vector<unsigned> kinds = content.FindAnimalKinds(name);
                    if(kinds.empty() || content.GetAnimalKind(kinds.front())->look == Species::Duck)
                        continue;
                    total += weight;
                    candidates.emplace_back(std::move(kinds), weight);
                }
            }
            if(total == 0)
                return;
            auto pick = static_cast<unsigned>(RANDOM_RAND(total));
            for(const auto& [kinds, weight] : candidates)
            {
                if(pick < weight)
                {
                    const auto kind = static_cast<uint8_t>(RANDOM_ELEMENT(kinds));
                    world->AddFigure(pos, std::make_unique<noAnimal>(kind, pos)).StartLiving();
                    return;
                }
                pick -= weight;
            }
            return;
        }
    }
    // neues Tier erzeugen, zufälliger Typ
    constexpr std::array<Species, 6> possibleSpecies = {
      {Species::RabbitWhite, Species::RabbitGrey, Species::Fox, Species::Stag, Species::Deer, Species::Sheep}};
    world->AddFigure(pos, std::make_unique<noAnimal>(RANDOM_ELEMENT(possibleSpecies), pos)).StartLiving();
}

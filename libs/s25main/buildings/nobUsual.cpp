// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nobUsual.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/const_addons.h"
#include "buildings/nobBaseWarehouse.h"
#include "civ/Content.h"
#include "civ/Haulage.h"
#include "civ/Herds.h"
#include "civ/InputDistribution.h"
#include "civ/PlayerResearch.h"
#include "civ/Population.h"
#include "civ/Recipes.h"
#include "civ/Research.h"
#include "civ/SourcesAtPlace.h"
#include "civ/ToolBenefit.h"
#include "civ/WareDistribution.h"
#include "figures/nofBuildingWorker.h"
#include "figures/nofPigbreeder.h"
#include "figures/nofPorter.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/serializeEnums.h"
#include "network/GameClient.h"
#include "notifications/BuildingNote.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "postSystem/PostMsgWithBuilding.h"
#include "world/GameWorld.h"
#include "nodeObjs/noFlag.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/CivContentDesc.h"
#include "gameData/GameConsts.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <numeric>

/// Number of GFs after which the productivity is recalculated (from the measured work time of the last balance length,
/// WorkTimeMeasure)
constexpr unsigned numProductivityGFs = 400u;

/// So viel Prozent mehr muss eine Pflanze der Wirtschaft bringen, damit sich der Weg für ihr Saatgut lohnt, obwohl
/// anderes da ist (UpdateBetterSeed)
constexpr civ::Worth MIN_SEED_GAIN = 25;

namespace {
/// Hin und zurück geht jemand jeden Knoten zweimal, ein Knoten dauert 20 GF
constexpr unsigned GFS_PER_NODE_OF_TRIP = 2u * 20u;
/// So viele GF kommen je Gang dazu: Er geht einen GF nach der Bestellung los, und das Gebäude prüft nur alle paar
/// Sekunden, ob sich ein Gang lohnt
constexpr unsigned EXTRA_TRIP_GFS = 200u;
} // namespace

nobUsual::nobUsual(BuildingType type, MapPoint pos, unsigned char player, Nation nation)
    : noBuilding(type, pos, player, nation), worker(nullptr), disableProduction(false), disableProductionVirtual(false),
      lastOrderedWare(0), orderware_ev(nullptr), productivity_ev(nullptr), outOfRessourcesMsgSent(false),
      ordertool_ev(nullptr), stepSpeed_(100), is_working(false)
{
    toolSlots_.resize(GetToolsDesc().slots.size());
    for(const InputSlot& slot : BLD_WORK_DESC[bldType_].inputs)
    {
        inputs_.push_back(
          InputStock{std::vector<uint8_t>(slot.wares.size(), 0), {}, std::vector<uint32_t>(GetNumRecipes(), 0u)});
    }

    // Tür aufmachen,bis Gebäude besetzt ist
    OpenDoor();

    finishedGF_ = GetEvMgr().GetCurrentGF();
    lossSince_ = finishedGF_;
    GamePlayer& owner = world->GetPlayer(player);
    // New building gets half the average productivity from all buildings of the same type (until it is measured)
    // Zivilisationsmodus: Es hat noch nichts geleistet
    productivity = civ::isEnabled(*world) ? 0u : owner.GetBuildingRegister().CalcAverageProductivity(type) / 2u;
    UpdateSources();
}

nobUsual::nobUsual(SerializedGameData& sgd, const unsigned obj_id)
    : noBuilding(sgd, obj_id), worker(sgd.PopObject<nofBuildingWorker>()), productivity(sgd.PopUnsignedShort()),
      disableProduction(sgd.PopBool()), disableProductionVirtual(disableProduction),
      lastOrderedWare(sgd.PopUnsignedChar()), orderware_ev(sgd.PopEvent()), productivity_ev(sgd.PopEvent()),
      outOfRessourcesMsgSent(false), ordertool_ev(nullptr), stepSpeed_(100), is_working(false)
{
    if(sgd.GetGameDataVersion() < 40)
    {
        // Bis Version 39: GFs ohne Arbeit seit der letzten Berechnung und seit wann (die Produktivität wird jetzt
        // gemessen, WorkTimeMeasure; die Messung beginnt leer)
        sgd.PopUnsignedShort();
        sgd.PopUnsignedInt();
    }
    outOfRessourcesMsgSent = sgd.PopBool();
    is_working = sgd.PopBool();
    const auto& slots = BLD_WORK_DESC[bldType_].inputs;
    if(sgd.PopUnsignedChar() != slots.size())
        throw SerializedGameData::Error("Inputs of a building in the savegame do not fit the lua files");
    for(const InputSlot& slot : slots)
    {
        InputStock input;
        if(sgd.PopUnsignedChar() != slot.wares.size())
            throw SerializedGameData::Error("Inputs of a building in the savegame do not fit the lua files");
        input.counts.resize(slot.wares.size());
        for(uint8_t& count : input.counts)
            count = sgd.PopUnsignedChar();
        sgd.PopObjectContainer(input.ordered, GO_Type::Ware);
        // Je Gruppe des Gebäudes (recipes); gibt es inzwischen mehr oder weniger Gruppen, fehlen sie oder fallen weg
        input.prepaid.resize(sgd.PopUnsignedChar());
        for(uint32_t& prepaid : input.prepaid)
            prepaid = sgd.PopUnsignedInt();
        input.prepaid.resize(GetNumRecipes(), 0u);
        inputs_.push_back(std::move(input));
    }
    lastConsumedWare_ = sgd.PopOptionalEnum<GoodType>();
    if(sgd.GetGameDataVersion() < 40)
    {
        // Bis Version 39: die letzten 6 Produktivitäten
        std::array<uint16_t, 6> lastProductivities;
        helpers::popContainer(sgd, lastProductivities);
    } else
        workMeasure_.Deserialize(sgd);

    // Civilization mode: library
    if(sgd.GetGameDataVersion() >= 19 && sgd.PopBool())
    {
        const unsigned numEntries = sgd.PopUnsignedInt();
        for(unsigned i = 0; i < numEntries; ++i)
        {
            const auto good = helpers::popEnum<GoodType>(sgd);
            libraryMedia_[good] = sgd.PopUnsignedInt();
        }
        sgd.PopObjectContainer(libraryOrderedMedia_, GO_Type::Ware);
    }

    // Civilization mode: tool reform
    if(sgd.GetGameDataVersion() >= 22)
    {
        toolSlots_.resize(sgd.PopUnsignedInt());
        for(ToolSlot& slot : toolSlots_)
        {
            slot.tool = sgd.PopOptionalEnum<GoodType>().value_or(GoodType::Nothing);
            slot.stepsLeft = sgd.PopUnsignedShort();
            slot.spare = sgd.PopOptionalEnum<GoodType>().value_or(GoodType::Nothing);
            slot.ordered = sgd.PopObject<Ware>(GO_Type::Ware);
        }
        ordertool_ev = sgd.PopEvent();
        stepSpeed_ = sgd.PopUnsignedShort();
    }
    // Civilization mode: output ratio
    if(sgd.GetGameDataVersion() >= 24)
    {
        stepTools_.resize(sgd.PopUnsignedChar());
        for(GoodType& tool : stepTools_)
            tool = helpers::popEnum<GoodType>(sgd);
        productSavings_.resize(sgd.PopUnsignedShort());
        for(ProductSaving& entry : productSavings_)
        {
            entry.recipe = sgd.PopUnsignedChar();
            entry.good = helpers::popEnum<GoodType>(sgd);
            entry.saved = sgd.PopUnsignedShort();
        }
        chosenProduct_ = sgd.PopOptionalEnum<GoodType>();
        if(sgd.PopBool())
        {
            const unsigned recipe = sgd.PopUnsignedChar();
            if(recipe < GetNumRecipes())
                chosenRecipe_ = recipe;
        }
    }
    if(sgd.GetGameDataVersion() >= 30)
    {
        finishedGF_ = sgd.PopUnsignedInt();
        workerSinceGF_ = sgd.PopUnsignedInt();
        startedGF_ = sgd.PopUnsignedInt();
    }
    sourcesHere_.resize(sgd.PopUnsignedChar());
    for(unsigned i = 0; i < sourcesHere_.size(); ++i)
        sourcesHere_[i] = sgd.PopBool();
    plantGrowth_.resize(sgd.PopUnsignedChar());
    for(uint8_t& growth : plantGrowth_)
        growth = sgd.PopUnsignedChar();
    pastureShare_.resize(sgd.PopUnsignedChar());
    for(uint8_t& share : pastureShare_)
        share = sgd.PopUnsignedChar();
    // The lua files may have changed (and older savegames have no tools): Buildings start without the new tools
    const std::size_t numSlots = GetToolsDesc().slots.size();
    for(std::size_t i = numSlots; i < toolSlots_.size(); ++i)
    {
        if(toolSlots_[i].ordered)
            throw SerializedGameData::Error("Tools of a building in the savegame do not fit the lua files");
    }
    toolSlots_.resize(numSlots);
    porters_.Deserialize(sgd);
    lossSince_ = sgd.PopUnsignedInt();
    lossGFs_ = sgd.PopUnsignedInt();
    fetchSince_ = sgd.PopUnsignedInt();
    averageHelp_ = sgd.PopUnsignedInt();
    stoppedSinceGF_ = sgd.PopUnsignedInt();
    isStaffReleased_ = sgd.PopBool();
    if(const unsigned breed = sgd.PopUnsignedChar())
        breed_ = static_cast<uint8_t>(breed - 1u);
    betterBreedSince_ = sgd.PopUnsignedInt();
    if(sgd.PopBool())
        betterSeed_ = sgd.PopUnsignedChar();
}

void nobUsual::Serialize(SerializedGameData& sgd) const
{
    noBuilding::Serialize(sgd);

    sgd.PushObject(worker);
    sgd.PushUnsignedShort(productivity);
    sgd.PushBool(disableProduction);
    sgd.PushUnsignedChar(lastOrderedWare);
    sgd.PushEvent(orderware_ev);
    sgd.PushEvent(productivity_ev);
    sgd.PushBool(outOfRessourcesMsgSent);
    sgd.PushBool(is_working);

    sgd.PushUnsignedChar(static_cast<uint8_t>(inputs_.size()));
    for(const InputStock& input : inputs_)
    {
        sgd.PushUnsignedChar(static_cast<uint8_t>(input.counts.size()));
        for(const uint8_t count : input.counts)
            sgd.PushUnsignedChar(count);
        sgd.PushObjectContainer(input.ordered, true);
        sgd.PushUnsignedChar(static_cast<uint8_t>(input.prepaid.size()));
        for(const uint32_t prepaid : input.prepaid)
            sgd.PushUnsignedInt(prepaid);
    }
    sgd.PushOptionalEnum<uint16_t>(lastConsumedWare_);
    workMeasure_.Serialize(sgd);

    // Civilization mode: library
    const bool hasLibraryData = !libraryMedia_.empty() || !libraryOrderedMedia_.empty();
    sgd.PushBool(hasLibraryData);
    if(hasLibraryData)
    {
        sgd.PushUnsignedInt(static_cast<unsigned>(libraryMedia_.size()));
        for(const auto& entry : libraryMedia_)
        {
            helpers::pushEnum<uint16_t>(sgd, entry.first);
            sgd.PushUnsignedInt(entry.second);
        }
        sgd.PushObjectContainer(libraryOrderedMedia_, true);
    }

    // Civilization mode: tool reform
    sgd.PushUnsignedInt(static_cast<unsigned>(toolSlots_.size()));
    for(const ToolSlot& slot : toolSlots_)
    {
        // GoodType::Nothing is no valid value in savegames
        const auto toOptional = [](const GoodType good) {
            return good == GoodType::Nothing ? helpers::OptionalEnum<GoodType>() :
                                               helpers::OptionalEnum<GoodType>(good);
        };
        sgd.PushOptionalEnum<uint16_t>(toOptional(slot.tool));
        sgd.PushUnsignedShort(slot.stepsLeft);
        sgd.PushOptionalEnum<uint16_t>(toOptional(slot.spare));
        sgd.PushObject(slot.ordered, true);
    }
    sgd.PushEvent(ordertool_ev);
    sgd.PushUnsignedShort(stepSpeed_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(stepTools_.size()));
    for(const GoodType tool : stepTools_)
        helpers::pushEnum<uint16_t>(sgd, tool);
    sgd.PushUnsignedShort(static_cast<uint16_t>(productSavings_.size()));
    for(const ProductSaving& entry : productSavings_)
    {
        sgd.PushUnsignedChar(entry.recipe);
        helpers::pushEnum<uint16_t>(sgd, entry.good);
        sgd.PushUnsignedShort(entry.saved);
    }
    sgd.PushOptionalEnum<uint16_t>(chosenProduct_);
    sgd.PushBool(chosenRecipe_.has_value());
    if(chosenRecipe_)
        sgd.PushUnsignedChar(static_cast<uint8_t>(*chosenRecipe_));
    sgd.PushUnsignedInt(finishedGF_);
    sgd.PushUnsignedInt(workerSinceGF_);
    sgd.PushUnsignedInt(startedGF_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(sourcesHere_.size()));
    for(const bool isHere : sourcesHere_)
        sgd.PushBool(isHere);
    sgd.PushUnsignedChar(static_cast<uint8_t>(plantGrowth_.size()));
    for(const uint8_t growth : plantGrowth_)
        sgd.PushUnsignedChar(growth);
    sgd.PushUnsignedChar(static_cast<uint8_t>(pastureShare_.size()));
    for(const uint8_t share : pastureShare_)
        sgd.PushUnsignedChar(share);
    porters_.Serialize(sgd);
    sgd.PushUnsignedInt(lossSince_);
    sgd.PushUnsignedInt(lossGFs_);
    sgd.PushUnsignedInt(fetchSince_);
    sgd.PushUnsignedInt(averageHelp_);
    sgd.PushUnsignedInt(stoppedSinceGF_);
    sgd.PushBool(isStaffReleased_);
    sgd.PushUnsignedChar(static_cast<uint8_t>(breed_ ? *breed_ + 1u : 0u));
    sgd.PushUnsignedInt(betterBreedSince_);
    sgd.PushBool(betterSeed_.has_value());
    if(betterSeed_)
        sgd.PushUnsignedChar(*betterSeed_);
}

nobUsual::~nobUsual() = default;

void nobUsual::DestroyBuilding()
{
    porters_.Dissolve();
    // Arbeiter Bescheid sagen
    if(worker)
    {
        // Tool reform: The worker takes the tools along which are still good (at least half of their durability
        // left) and brings them to a warehouse. The others are lost with the building
        std::vector<GoodType> tools;
        for(const ToolSlot& slot : toolSlots_)
        {
            const civ::ToolInfo* info = civ::getActiveContent().GetTool(slot.tool);
            if(info && slot.stepsLeft * 2u >= info->durability)
                tools.push_back(slot.tool);
            if(slot.spare != GoodType::Nothing)
                tools.push_back(slot.spare);
        }
        // Ebenso die Transportmittel
        for(const GearItem& item : porters_.GetGear())
        {
            const civ::TransportGear* info = civ::getActiveContent().GetTransportGear(item.ware);
            if(info && item.nodesLeft * 2u >= info->durability)
                tools.push_back(item.ware);
        }
        if(nofPorter* const craftsman = porters_.GetCraftsman())
        {
            // Er ist unterwegs, um etwas zu holen: Die Figur auf der Straße ist er
            porters_.SetCraftsman(nullptr);
            craftsman->TakeTools(std::move(tools));
            // Ab jetzt ist die Figur auf der Straße der Bewohner seines Zuhauses
            if(civ::usesPopulation(*world))
                world->GetPlayer(player).GetPopulation().ReplaceFigure(*worker, *craftsman);
            craftsman->LostWork();
            worker->VanishWhileFetching();
        } else
        {
            if(!tools.empty())
                worker->TakeTools(std::move(tools));
            worker->LostWork();
        }
        worker = nullptr;
    } else
        world->GetPlayer(player).JobNotWanted(this);

    // Bestellte Waren Bescheid sagen
    const std::vector<Ware*> orderedGear = porters_.GetOrderedGear();
    for(Ware* ware : orderedGear)
    {
        porters_.RemoveOrderedGear(*ware);
        WareNotNeeded(ware);
    }
    for(Ware* ware : porters_.GetFuel().GetAllOrdered())
    {
        porters_.GetFuel().RemoveOrdered(*ware);
        WareNotNeeded(ware);
    }
    for(InputStock& input : inputs_)
    {
        for(Ware* ware : input.ordered)
            WareNotNeeded(ware);
        input.ordered.clear();
    }
    for(Ware* ware : libraryOrderedMedia_)
        WareNotNeeded(ware);
    libraryOrderedMedia_.clear();
    // Tools in the building are lost with it (they are not part of the inventory anymore)
    for(ToolSlot& slot : toolSlots_)
    {
        if(slot.ordered)
            WareNotNeeded(slot.ordered);
        slot = ToolSlot();
    }

    // Events löschen
    GetEvMgr().RemoveEvent(ordertool_ev);
    GetEvMgr().RemoveEvent(orderware_ev);
    GetEvMgr().RemoveEvent(productivity_ev);

    // Inventur entsprechend verringern wegen den Waren, die vernichtetet werden
    const auto& slots = BLD_WORK_DESC[bldType_].inputs;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        for(unsigned w = 0; w < slots[i].wares.size(); ++w)
            world->GetPlayer(player).DecreaseInventoryWare(slots[i].wares[w], inputs_[i].counts[w], WareUse::Lost);
    }
    // Media in a library are lost with the building (and so are their knowledge points)
    for(const auto& entry : libraryMedia_)
        world->GetPlayer(player).DecreaseInventoryWare(entry.first, entry.second, WareUse::Lost);
    libraryMedia_.clear();
}

void nobUsual::Draw(DrawPoint drawPt)
{
    // Gebäude an sich zeichnen
    DrawBaseBuilding(drawPt);

    // Wenn Produktion gestoppt ist, Schild außen am Gebäude zeichnen zeichnen
    if(disableProductionVirtual)
        LOADER.GetMapTexture(46)->DrawFull(drawPt + BUILDING_SIGN_CONSTS[nation][civ::getLook(bldType_)]);

    // Rauch zeichnen

    // Raucht dieses Gebäude und ist es in Betrieb? (nur arbeitende Gebäude rauchen schließlich)
    if(is_working && BUILDING_SMOKE_CONSTS[nation][civ::getLook(bldType_)].type)
    {
        // Dann Qualm zeichnen (damit Qualm nicht synchron ist, x- und y- Koordinate als Unterscheidung
        LOADER
          .GetMapTexture(692 + BUILDING_SMOKE_CONSTS[nation][civ::getLook(bldType_)].type * 8
                         + GAMECLIENT.GetGlobalAnimation(8, 5, 2, (GetX() + GetY()) * 100))
          ->DrawFull(drawPt + BUILDING_SMOKE_CONSTS[nation][civ::getLook(bldType_)].offset, 0x99EEEEEE);
    }

    // TODO: zusätzliche Dinge wie Mühlenräder, Schweinchen etc bei bestimmten Gebäuden zeichnen

    // Bei Mühle, wenn sie nicht arbeitet, immer Mühlenräder (nichtdrehend) zeichnen
    if(bldType_ == BuildingType::Mill && !is_working)
    {
        // Flügel der Mühle
        LOADER.GetNationImage(nation, 250 + 5 * 49)->DrawFull(drawPt);
        // Schatten der Flügel
        LOADER.GetNationImage(nation, 250 + 5 * 49 + 1)->DrawFull(drawPt, COLOR_SHADOW);
    }
    // Esel in den Kammer bei Eselzucht zeichnen
    else if(bldType_ == BuildingType::DonkeyBreeder)
    {
        // Für alle Völker jeweils
        // X-Position der Esel
        constexpr helpers::EnumArray<std::array<DrawPoint, 3>, Nation> DONKEY_OFFSETS = {
          {{{{13, -9}, {26, -9}, {39, -9}}},
           {{{3, -17}, {16, -17}, {30, -17}}},
           {{{2, -21}, {15, -21}, {29, -21}}},
           {{{7, -17}, {18, -17}, {30, -17}}},
           {{{3, -22}, {16, -22}, {30, -22}}}}};
        // Animations-IDS des Esels
        const std::array<unsigned char, 25> DONKEY_ANIMATION = {
          {0, 1, 2, 3, 4, 5, 6, 7, 7, 7, 6, 5, 4, 4, 5, 6, 5, 7, 6, 5, 4, 3, 2, 1, 0}};

        // Die drei Esel zeichnen mithilfe von Globalanimation
        // Anzahl hängt von Produktivität der Eselzucht ab:
        // 0-29 - kein Esel
        // 30-60 - 1 Esel
        // 60-90 - 2 Esel
        // 90-100 - 3 Esel
        RTTR_Assert(productivity <= 100u);
        for(unsigned i = 0; i < productivity / 30u; i++)
        {
            unsigned animationFrame = DONKEY_ANIMATION[GAMECLIENT.GetGlobalAnimation(
              DONKEY_ANIMATION.size(), 5, 2, GetX() * (player + 2) + GetY() * i)];
            LOADER.GetMapTexture(2180 + animationFrame)->DrawFull(drawPt + DONKEY_OFFSETS[nation][i]);
        }
    }
    // Bei Katapulthaus Katapult oben auf dem Dach zeichnen, falls er nicht "arbeitet"
    else if(bldType_ == BuildingType::Catapult && !is_working)
    {
        LOADER.GetPlayerImage("rom_bobs", 1776)->DrawFull(drawPt - DrawPoint(7, 19));
    }

    // Bei Schweinefarm Schweinchen auf dem Hof zeichnen
    else if(bldType_ == BuildingType::PigFarm && this->HasWorker())
    {
        // Position der 5 Schweinchen für alle 4 Völker (1. ist das große Schwein)
        constexpr helpers::EnumArray<std::array<DrawPoint, 5>, Nation> PIG_POSITIONS = {{
          //  gr. S. 1.klS 2. klS usw
          {{{3, -8}, {17, 3}, {-12, 4}, {-2, 10}, {-22, 11}}},    // Afrikaner
          {{{-16, 0}, {-37, 0}, {-32, 8}, {-16, 10}, {-22, 18}}}, // Japaner
          {{{-15, 0}, {-4, 9}, {-22, 10}, {2, 19}, {-15, 20}}},   // Römer
          {{{5, -5}, {25, -12}, {-7, 7}, {-23, 11}, {-10, 14}}},  // Wikinger
          {{{-16, 5}, {-37, 5}, {-32, -1}, {-16, 15}, {-27, 18}}} // Babylonier
        }};

        /// Großes Schwein zeichnen
        LOADER.GetMapTexture(2160)->DrawFull(drawPt + PIG_POSITIONS[nation][0], COLOR_SHADOW);
        LOADER.GetMapTexture(2100 + GAMECLIENT.GetGlobalAnimation(12, 3, 1, GetX() + GetY() + GetObjId()))
          ->DrawFull(drawPt + PIG_POSITIONS[nation][0]);

        // Die 4 kleinen Schweinchen, je nach Produktivität
        for(unsigned i = 1; i < std::min(unsigned(productivity) / 20u + 1u, 5u); ++i)
        {
            // A random (really, dice-rolled by hand:) ) order of the four possible pig animations, with eating three
            // times as much as the others ones  To get random-looking, non synchronous, sweet little pigs
            const std::array<unsigned char, 63> smallpig_animations = {
              0, 0, 3, 2, 0, 0, 1, 3, 0, 3, 1, 3, 2, 0, 0, 1, 0, 0, 1, 3, 2, 0, 1, 1, 0, 0, 2, 1, 0, 1, 0, 2,
              2, 0, 0, 2, 2, 0, 1, 0, 3, 1, 2, 0, 1, 2, 2, 0, 0, 0, 3, 0, 2, 0, 3, 0, 3, 0, 1, 1, 0, 3, 0};
            const unsigned short animpos =
              GAMECLIENT.GetGlobalAnimation(63 * 12, 63 * 4 - i * 5, 1, 183 * i + GetX() * GetObjId() + GetY() * i);
            LOADER.GetMapTexture(2160)->DrawFull(drawPt + PIG_POSITIONS[nation][i], COLOR_SHADOW);
            LOADER.GetMapTexture(2112 + smallpig_animations[animpos / 12] * 12 + animpos % 12)
              ->DrawFull(drawPt + PIG_POSITIONS[nation][i]);
        }

        // Ggf. Sounds abspielen (oink oink), da soll sich der Schweinezüchter drum kümmen
        // (nicht der Züchter einer Zucht mit capture, nofBreeder)
        if(auto* breeder = dynamic_cast<nofPigbreeder*>(worker))
            breeder->MakePigSounds();
    }
    // Bei nubischen Bergwerken das Feuer vor dem Bergwerk zeichnen
    else if(BuildingProperties::IsMine(bldType_) && worker && nation == Nation::Africans)
    {
        DrawPoint offset;
        // Mines of the civilization mode look like their look building
        switch(civ::getLook(bldType_))
        {
            case BuildingType::GraniteMine: offset = NUBIAN_MINE_FIRE[0]; break;
            case BuildingType::CoalMine: offset = NUBIAN_MINE_FIRE[1]; break;
            case BuildingType::IronMine: offset = NUBIAN_MINE_FIRE[2]; break;
            case BuildingType::GoldMine: offset = NUBIAN_MINE_FIRE[3]; break;
            default: return; // Custom mine looking like another building: No fire
        }
        LOADER.GetMapTexture(740 + GAMECLIENT.GetGlobalAnimation(8, 5, 2, GetObjId() + GetX() + GetY()))
          ->DrawFull(drawPt + offset);
    }
}

void nobUsual::HandleEvent(const unsigned id)
{
    if(id == 2)
    {
        // Tool reform: order tools regularly (they may not have been in stock)
        OrderTools();
        OrderFuel();
        ordertool_ev = GetEvMgr().AddEvent(this, 210, 2);
    } else if(id)
    {
        // Produktivität aus der Messung der Arbeitszeit (Nutzer, 2026-12-15, F-111): Ist-Arbeitszeit / Soll-Arbeitszeit
        // der letzten Bilanzlänge. Vorher den Grund des Nichtarbeitens neu bestimmen (die Gesamtverteilung kann das
        // Gebäude angehalten oder freigegeben haben, ohne dass der Arbeiter etwas tat)
        RefreshWorkMode();
        // Ein Arbeiter, der auf Waren oder auf die Freigabe wartet, obwohl das Gebäude nicht angehalten ist, wird neu
        // angestoßen (er prüft selbst, ob er jetzt arbeiten kann). Grund: Die Gesamtverteilung kann ein Gebäude ohne
        // Nachricht freigeben, z. B. wenn eine Forschung eine Ware freischaltet, die noch gebraucht wird
        // (Bauernhof: WheatSeed und Thatch mit "agriculture"). Mit vollen Eingängen kam dann keine Ware mehr, die ihn
        // weckte, und er wartete für immer
        if(worker && worker->GetState() == nofBuildingWorker::State::WaitingForWaresOrProductionStopped
           && !IsProductionStopped())
            worker->GotWareOrProductionAllowed();
        if(outOfRessourcesMsgSent)
            productivity = 0;
        else
        {
            const WorkTimeMeasure::Totals totals = GetWorkTotals();
            if(totals.targetGFs > 0 || civ::isEnabled(*world))
                productivity = static_cast<unsigned short>(totals.GetProductivity());
        }

        // Add next event
        productivity_ev = GetEvMgr().AddEvent(this, numProductivityGFs, 1);
    } else if(IsLibrary())
    {
        OrderLibraryMedium();
        orderware_ev = GetEvMgr().AddEvent(this, 210);
    } else
    {
        // Ware bestellen (falls noch Platz ist) und nicht an Betriebe, die stillgelegt wurden!
        if(!IsProductionStopped())
        {
            const BldWorkDescription& workDesc = BLD_WORK_DESC[bldType_];
            RTTR_Assert(lastOrderedWare < workDesc.inputs.size());
            // One ware for the next input, if it has space left
            if(IsSharedSeedInput(lastOrderedWare))
                OrderSeed();
            else if(HasSpaceInInput(lastOrderedWare) && IsInputNeeded(lastOrderedWare)
                    && civ::ordersItself(*world, *this, lastOrderedWare))
                OrderInput(lastOrderedWare);

            ++lastOrderedWare;
            if(lastOrderedWare >= workDesc.inputs.size())
                lastOrderedWare = 0;
        }

        // Nach ner bestimmten Zeit dann nächste Ware holen
        orderware_ev = GetEvMgr().AddEvent(this, 210);
    }
}

void nobUsual::AddWare(std::unique_ptr<Ware> ware)
{
    if(const auto kind = porters_.GetFuel().RemoveOrdered(*ware))
    {
        // Futter oder Treibstoff ist da. Er zählt gleich als verbraucht
        porters_.GetFuel().AddWare(*kind);
        GamePlayer& owner = world->GetPlayer(player);
        owner.DecreaseInventoryWare(ware->type, 1, WareUse::Fuel);
        CountWare(WorkTimeMeasure::WareFlow::Used, ware->type);
        owner.RemoveWare(*ware);
        if(worker)
            worker->GotWareOrProductionAllowed();
        return;
    }
    if(porters_.RemoveOrderedGear(*ware))
    {
        // Ein Transportmittel ist da. Wie Werkzeuge in Gebrauch zählt es nicht mehr zum Inventar
        porters_.AddNewGear(ware->type);
        GamePlayer& owner = world->GetPlayer(player);
        owner.DecreaseInventoryWare(ware->type, 1, WareUse::Tool);
        owner.RemoveWare(*ware);
        return;
    }

    for(ToolSlot& slot : toolSlots_)
    {
        if(slot.ordered != ware.get())
            continue;
        // A tool arrived: Use it or keep it as replacement. Tools in buildings are not part of the inventory
        slot.ordered = nullptr;
        if(slot.tool == GoodType::Nothing)
        {
            const civ::ToolInfo* info = civ::getActiveContent().GetTool(ware->type);
            slot.tool = ware->type;
            slot.stepsLeft = static_cast<uint16_t>(info ? info->durability : 1u);
        } else
            slot.spare = ware->type;
        GamePlayer& owner = world->GetPlayer(player);
        owner.DecreaseInventoryWare(ware->type, 1, WareUse::Tool);
        owner.RemoveWare(*ware);
        if(worker)
            worker->GotWareOrProductionAllowed();
        return;
    }

    if(IsLibrary())
    {
        // Knowledge medium arrived: store it (it stays in the inventory of the player)
        ++libraryMedia_[ware->type];
        RTTR_Assert(helpers::contains(libraryOrderedMedia_, ware.get()));
        libraryOrderedMedia_.remove(ware.get());
        world->GetPlayer(player).RemoveWare(*ware);
        return;
    }

    // Into the input it was ordered for
    const auto& slots = BLD_WORK_DESC[bldType_].inputs;
    for(unsigned i = 0; i < inputs_.size(); ++i)
    {
        if(!helpers::contains(inputs_[i].ordered, ware.get()))
            continue;
        const auto it = std::find(slots[i].wares.begin(), slots[i].wares.end(), ware->type);
        RTTR_Assert(it != slots[i].wares.end());
        if(it != slots[i].wares.end())
            ++inputs_[i].counts[static_cast<unsigned>(it - slots[i].wares.begin())];
        inputs_[i].ordered.remove(ware.get());
        break;
    }

    // Ware vernichten
    world->GetPlayer(player).RemoveWare(*ware);

    // Arbeiter Bescheid sagen, dass es neue Waren gibt
    if(worker)
        worker->GotWareOrProductionAllowed();
}

bool nobUsual::FreePlaceAtFlag()
{
    // Arbeiter Bescheid sagen, falls es noch keinen gibt, brauch keine Ware rausgetragen werden
    if(worker)
        return worker->FreePlaceAtFlag();
    else
        return false;
}

void nobUsual::WareLost(Ware& ware)
{
    if(porters_.RemoveOrderedGear(ware) || porters_.GetFuel().RemoveOrdered(ware))
        return;

    for(ToolSlot& slot : toolSlots_)
    {
        if(slot.ordered == &ware)
        {
            slot.ordered = nullptr;
            return;
        }
    }

    if(IsLibrary())
    {
        RTTR_Assert(helpers::contains(libraryOrderedMedia_, &ware));
        libraryOrderedMedia_.remove(&ware);
        return;
    }

    // Ware konnte nicht kommen --> raus damit
    for(InputStock& input : inputs_)
    {
        if(helpers::contains(input.ordered, &ware))
        {
            input.ordered.remove(&ware);
            return;
        }
    }
    RTTR_Assert(false);
}

void nobUsual::GotWorker(const Job job, noFigure& worker)
{
    if(job == Job::Porter)
    {
        porters_.Add(static_cast<nofPorter&>(worker));
        return;
    }
    this->worker = checkedCast<nofBuildingWorker*>(&worker);
    StartToolOrderEvent();

    if(!BLD_WORK_DESC[bldType_].inputs.empty() || IsLibrary())
        // erste Ware bestellen
        HandleEvent(0);
}

void nobUsual::WorkerLost()
{
    workerSinceGF_ = NO_GF;
    // Ohne Arbeiter zählt keine Soll-Arbeitszeit
    SetWorkMode(WorkTimeMeasure::Mode::Off);
    // Check if worker is or was here (e.g. hunter could currently be outside)
    if(HasWorker())
    {
        // If we have a worker, we must be producing something
        RTTR_Assert(productivity_ev);
        // Open the door till we get a new worker
        OpenDoor();
    }
    // Produktivitätsevent ggf. abmelden
    GetEvMgr().RemoveEvent(productivity_ev);

    // Waren-Bestell-Event abmelden
    GetEvMgr().RemoveEvent(orderware_ev);
    GetEvMgr().RemoveEvent(ordertool_ev);

    // neuen Arbeiter bestellen
    worker = nullptr;
    // Angehalten: Es braucht vorerst niemanden (UpdateStaff)
    if(!isStaffReleased_)
        world->GetPlayer(player).AddJobWanted(BLD_WORK_DESC[bldType_].job.value(), this);
}

void nobUsual::UpdateStaff(const unsigned releaseAfter)
{
    if(!BLD_WORK_DESC[bldType_].job)
        return;
    GamePlayer& owner = world->GetPlayer(player);
    const unsigned gf = GetEvMgr().GetCurrentGF();
    if(!IsProductionStopped())
    {
        stoppedSinceGF_ = NO_GF;
        if(isStaffReleased_)
        {
            isStaffReleased_ = false;
            owner.AddJobWanted(*BLD_WORK_DESC[bldType_].job, this);
        }
        return;
    }
    if(stoppedSinceGF_ == NO_GF)
        stoppedSinceGF_ = gf;
    // Ist noch niemand da, wartet es gleich auf niemanden mehr
    if(worker && gf - stoppedSinceGF_ < releaseAfter)
        return;
    if(!isStaffReleased_)
    {
        // WorkerLost ruft dann keinen neuen
        isStaffReleased_ = true;
        if(worker)
            isStaffReleased_ = worker->LeaveStoppedWork();
        else
            owner.JobNotWanted(this);
    }
    const std::vector<nofPorter*> porters = porters_.GetPorters();
    for(nofPorter* porter : porters)
    {
        if(porter->IsFree())
            porter->Dismiss();
    }
}

unsigned nobUsual::GetNumWares(const unsigned input) const
{
    return std::accumulate(inputs_[input].counts.begin(), inputs_[input].counts.end(), 0u);
}

unsigned nobUsual::GetNumStoredAndOrdered(const unsigned input) const
{
    return GetNumWares(input) + static_cast<unsigned>(inputs_[input].ordered.size());
}

uint32_t nobUsual::GetStepPartsOfWare(const unsigned amount)
{
    RTTR_Assert(amount > 0u);
    // Eine Ware mit Menge a (Hundertstel je Schritt) deckt 100 / a Schritte
    constexpr uint64_t partsOfOneWare = 100ull * INPUT_STEP_PARTS;
    return static_cast<uint32_t>((partsOfOneWare + amount - 1u) / amount);
}

int nobUsual::CalcInputBonus(const unsigned input, const std::vector<GoodType>& tools) const
{
    if(tools.empty() || !civ::isEnabled(*world))
        return 0;
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    // inputRatio der Werkzeuge gilt für die Eingänge der Arbeit, nicht für den Dünger und die Zuchttiere
    if(slot.fertilizer || slot.breeding)
        return 0;
    const civ::Content& content = civ::getActiveContent();
    int bonus = 0;
    for(const GoodType tool : tools)
    {
        if(const civ::ToolInfo* info = content.GetTool(tool))
            bonus += info->GetInputBonus(slot.wares);
    }
    return bonus;
}

unsigned nobUsual::CalcWareAmount(const unsigned input, const unsigned wareIdx, const std::vector<GoodType>& tools,
                                  const unsigned recipe) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    const int amount = static_cast<int>(slot.GetAmount(wareIdx, recipe)) + CalcInputBonus(input, tools);
    // More than the input holds: the building could never work
    return static_cast<unsigned>(std::clamp(amount, 0, slot.storage * 100));
}

unsigned nobUsual::GetNextWareOfInput(const unsigned input) const
{
    const std::vector<uint8_t>& counts = inputs_[input].counts;
    unsigned best = 0;
    // Förster: zuerst Setzlinge der Arten, die gepflanzt werden sollen. Liegen nur andere da (früher bestellt), pflanzt
    // er sie, sonst käme kein neuer mehr hinein
    const auto rate = [&](const unsigned w) {
        const bool preferred = bldType_ == BuildingType::Forester
                               && civ::isSaplingWantedBy(*world, *this, BLD_WORK_DESC[bldType_].inputs[input].wares[w]);
        return counts[w] + (counts[w] > 0 && preferred ? 256u : 0u);
    };
    for(unsigned w = 1; w < counts.size(); ++w)
    {
        if(rate(w) > rate(best))
            best = w;
    }
    RTTR_Assert(counts[best] != 0);
    return best;
}

bool nobUsual::CalcStepNeedsNothing(const unsigned input, const std::vector<GoodType>& tools,
                                    const unsigned recipe) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    if(!slot.IsUsedBy(recipe))
        return true;
    // Zuchttiere bleiben im Gebäude: Sind alle da, braucht kein Schritt welche
    if(slot.breeding)
        return GetNumWares(input) >= slot.storage;
    const InputStock& stock = inputs_[input];
    bool allZero = true;
    for(unsigned w = 0; w < stock.counts.size(); ++w)
    {
        if(CalcWareAmount(input, w, tools, recipe) != 0u)
            allZero = false;
        else if(stock.counts[w] != 0)
            return true;
    }
    return allZero;
}

bool nobUsual::CalcInputSuffices(const unsigned input, const std::vector<GoodType>& tools, const unsigned recipe) const
{
    return BLD_WORK_DESC[bldType_].inputs[input].fertilizer || CalcCoversStep(input, tools, recipe);
}

bool nobUsual::CalcCoversStep(const unsigned input, const std::vector<GoodType>& tools, const unsigned recipe,
                              const bool withOrdered) const
{
    if(CalcStepNeedsNothing(input, tools, recipe))
        return true;
    if(BLD_WORK_DESC[bldType_].inputs[input].breeding)
        return false;
    // Alle Waren im Eingang zusammen mit dem, was schon vorausbezahlt ist (keine Ware hier hat Menge 0, sonst bräuchte
    // der Schritt nichts)
    const InputStock& stock = inputs_[input];
    uint64_t parts = stock.prepaid[recipe];
    const std::vector<GoodType>& wares = BLD_WORK_DESC[bldType_].inputs[input].wares;
    for(unsigned w = 0; w < stock.counts.size() && parts < INPUT_STEP_PARTS; ++w)
    {
        uint64_t count = stock.counts[w];
        if(withOrdered)
        {
            count += static_cast<uint64_t>(std::count_if(stock.ordered.begin(), stock.ordered.end(),
                                                         [&](const Ware* ware) { return ware->type == wares[w]; }));
        }
        if(count != 0)
            parts += count * GetStepPartsOfWare(CalcWareAmount(input, w, tools, recipe));
    }
    return parts >= INPUT_STEP_PARTS;
}

unsigned nobUsual::GetInputAmount(const unsigned input) const
{
    const std::vector<GoodType> tools = GetToolsInUse();
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    if(slot.breeding)
        return 0;
    // Mit mehreren Gruppen: die nächste, nutzt sie den Eingang nicht, die erste, die ihn nutzt
    unsigned recipe = GetNextRecipe();
    for(unsigned r = 0; !slot.IsUsedBy(recipe) && r < GetNumRecipes(); ++r)
    {
        if(slot.IsUsedBy(r))
            recipe = r;
    }
    if(GetNumWares(input) != 0)
        return CalcWareAmount(input, GetNextWareOfInput(input), tools, recipe);
    // Leerer Eingang: die höchste Menge der Gruppe
    if(!slot.recipeAmounts.empty())
    {
        unsigned highest = 0;
        for(unsigned w = 0; w < slot.wares.size(); ++w)
            highest = std::max(highest, CalcWareAmount(input, w, tools, recipe));
        return highest;
    }
    // Ohne Gruppen: die Menge ohne amounts
    return static_cast<unsigned>(
      std::clamp(static_cast<int>(slot.amount) + CalcInputBonus(input, tools), 0, slot.storage * 100));
}

bool nobUsual::InputSufficesForStep(const unsigned input) const
{
    return CalcInputSuffices(input, GetToolsInUse(), GetNextRecipe());
}

std::optional<unsigned> nobUsual::GetBreed() const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->capture)
        return std::nullopt;
    if(!work->HasSeveralBreeds())
        return 0u;
    return breed_ ? std::make_optional<unsigned>(*breed_) : std::nullopt;
}

std::optional<unsigned> nobUsual::GetBreedingInput() const
{
    const std::optional<unsigned> breed = GetBreed();
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    for(unsigned i = 0; breed && i < slots.size(); ++i)
    {
        if(slots[i].breeding && slots[i].breed == *breed)
            return i;
    }
    return std::nullopt;
}

unsigned nobUsual::GetBreedYield(const unsigned recipe) const
{
    return civ::getBreedYield(*world, bldType_, pos, recipe);
}

void nobUsual::ChooseBreed()
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->HasSeveralBreeds())
        return;
    if(const std::optional<unsigned> input = GetBreedingInput(); input && GetNumStoredAndOrdered(*input) > 0)
        return;
    const std::optional<civ::BreedChoice> best = civ::chooseBreed(*world, *this);
    breed_ = best ? std::make_optional(static_cast<uint8_t>(best->breed)) : std::nullopt;
}

bool nobUsual::HasBreeders() const
{
    const std::optional<unsigned> input = GetBreedingInput();
    return input && GetNumStoredAndOrdered(*input) > 0;
}

unsigned nobUsual::GetPastureShare(const unsigned recipe) const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->capture)
        return 0;
    const unsigned breed = work->GetBreedOf(recipe);
    return breed < pastureShare_.size() ? pastureShare_[breed] : 0u;
}

bool nobUsual::ChangeBreed(const unsigned breed)
{
    const std::optional<unsigned> input = GetBreedingInput();
    RTTR_Assert(input);
    const unsigned numAnimals = GetNumWares(*input);
    if(GetNumStoredAndOrdered(*input) != numAnimals || chosenRecipe_ || is_working
       || GetFlag()->GetNumFreeSpaces() < numAnimals)
        return false;
    // Sie gehörten die ganze Zeit zum Bestand des Spielers, hier wechselt nur ihr Ort
    const GoodType ware = BLD_WORK_DESC[bldType_].inputs[*input].wares.front();
    for(unsigned i = 0; i < numAnimals; ++i)
    {
        auto animal = std::make_unique<Ware>(ware, nullptr, GetFlag());
        animal->WaitAtFlag(GetFlag());
        if(!civ::usesPorters(*world))
        {
            animal->SetGoal(world->GetPlayer(player).FindClientForWare(*animal));
            animal->RecalcRoute();
        }
        GetFlag()->AddWare(std::move(animal));
    }
    inputs_[*input].counts.front() = 0;
    breed_ = static_cast<uint8_t>(breed);
    betterBreedSince_ = 0;
    UpdateSources();
    // Die neuen Zuchttiere kommen gleich aus dem Lager, oder er fängt sie
    if(worker && worker->GetState() != nofBuildingWorker::State::FigureWork)
        worker->GotWareOrProductionAllowed();
    return true;
}

unsigned nobUsual::GetNumMissingBreeders() const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->capture)
        return 0;
    const std::optional<unsigned> input = GetBreedingInput();
    return work->capture->count - (input ? std::min<unsigned>(work->capture->count, GetNumWares(*input)) : 0u);
}

unsigned nobUsual::GetNumBreedersToCatch() const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->capture)
        return 0;
    const std::optional<unsigned> input = GetBreedingInput();
    return work->capture->count
           - (input ? std::min<unsigned>(work->capture->count, GetNumStoredAndOrdered(*input)) : 0u);
}

void nobUsual::OrderBreeders()
{
    const std::optional<unsigned> input = GetBreedingInput();
    if(!input)
        return;
    const unsigned storage = BLD_WORK_DESC[bldType_].inputs[*input].storage;
    for(unsigned num = GetNumStoredAndOrdered(*input); num < storage; ++num)
    {
        OrderInput(*input);
        if(GetNumStoredAndOrdered(*input) == num)
            break; // keins im Lager
    }
}

bool nobUsual::AddBreeder(const GoodType good)
{
    const std::optional<unsigned> input = GetBreedingInput();
    if(!input || !helpers::contains(BLD_WORK_DESC[bldType_].inputs[*input].wares, good)
       || GetNumStoredAndOrdered(*input) >= BLD_WORK_DESC[bldType_].inputs[*input].storage)
        return false;
    ++inputs_[*input].counts.front();
    // Er hat doch welche gefunden (nofBreeder meldet nach langer Suche, dass es keine gibt)
    outOfRessourcesMsgSent = false;
    // Gefangen, nicht hergestellt: zählt im Bestand, aber nicht in der Produktion
    world->GetPlayer(player).IncreaseInventoryWare(good, 1, WareSource::Added);
    return true;
}

namespace {
/// So viel frisst die Herde auf der Weide je Arbeitsschritt: eine Einheit Gras zählt wie eine Ware mit der üblichen
/// Menge. Waren mit einer eigenen, höheren Menge (amounts, z. B. Hay = 2) sind weniger nahrhaft als frisches Gras
unsigned getGrazedAmount(const InputSlot& slot, const unsigned recipe)
{
    unsigned result = slot.GetAmount(0, recipe);
    for(unsigned w = 1; w < slot.wares.size(); ++w)
        result = std::min(result, slot.GetAmount(w, recipe));
    return std::max(1u, result);
}
} // namespace

void nobUsual::AddGrazed(const unsigned recipe)
{
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        // Die Werkzeuge ändern nur den Verbrauch von Waren
        if(slots[i].graze && slots[i].IsUsedBy(recipe))
            inputs_[i].prepaid[recipe] += GetStepPartsOfWare(getGrazedAmount(slots[i], recipe));
    }
}

std::optional<unsigned> nobUsual::GetRecipeToGraze() const
{
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    const std::vector<GoodType> tools = GetToolsInUse();
    for(const unsigned recipe : civ::getRecipeOrder(*world, *this, civ::RecipeInputs::Any))
    {
        bool isComplete = true, needsGrass = false;
        for(unsigned i = 0; i < slots.size() && isComplete; ++i)
        {
            if(slots[i].graze && slots[i].IsUsedBy(recipe))
                needsGrass |= inputs_[i].prepaid[recipe] < INPUT_STEP_PARTS;
            else
                isComplete = CalcInputSuffices(i, tools, recipe);
        }
        if(isComplete)
            return needsGrass ? std::make_optional(recipe) : std::nullopt;
    }
    return std::nullopt;
}

const civ::Products* nobUsual::GetRecipes() const
{
    const civ::Products* products = civ::isEnabled(*world) ? civ::getActiveContent().GetProducts(bldType_) : nullptr;
    return products && !products->recipes.empty() ? products : nullptr;
}

unsigned nobUsual::GetNumRecipes() const
{
    const civ::Products* products = GetRecipes();
    return products ? static_cast<unsigned>(products->recipes.size()) : 1u;
}

bool nobUsual::HasSourceForRecipe(const unsigned recipe) const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->HasSeveralSources())
        return true;
    // Hof: nur die Gruppen seiner Tierart. Hat er noch keine, alle, mit denen er hier anfangen kann
    if(work->HasSeveralBreeds() && breed_)
        return work->GetBreedOf(recipe) == *breed_;
    if(work->IsMine())
    {
        const ResourceType ore = work->GetMineResource(recipe);
        return world->CheckPointsInRadius(
          pos, MINER_RADIUS, [&](const MapPoint pt, unsigned) { return world->GetNode(pt).resources.has(ore); }, true);
    }
    return IsSourceHere(recipe);
}

bool nobUsual::CanPlantGrowHere(const unsigned recipe) const
{
    return civ::canPlantGrowAt(*world, bldType_, pos, recipe);
}

void nobUsual::UpdateSources()
{
    if(civ::isDistributionActive(*world))
    {
        sourcesHere_ = civ::findSourcesAt(*world, player, bldType_, pos);
        plantGrowth_ = civ::findPlantGrowthAt(*world, bldType_, pos, true);
        pastureShare_ = civ::findPastureShares(*world, *this);
    }
}

bool nobUsual::HasAnySourceHere() const
{
    return sourcesHere_.empty() || helpers::contains(sourcesHere_, true);
}

bool nobUsual::IsSharedSeedInput(const unsigned input) const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->IsPlanter() || !work->HasSeveralSources() || !civ::isDistributionActive(*world))
        return false;
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    const civ::BuildingProducts& products = civ::getBuildingProducts(*world, bldType_);
    for(unsigned r = 0; r < GetNumRecipes(); ++r)
    {
        if(slot.IsUsedBy(r)
           && helpers::contains_if(slot.wares, [&](const GoodType good) { return products.IsOwnSeed(r, good); }))
            return true;
    }
    return false;
}

unsigned nobUsual::GetNumMissingSeeds() const
{
    unsigned storage = 0, there = 0;
    for(unsigned i = 0; i < inputs_.size(); ++i)
    {
        // Saatgut einer Pflanze, die gerade nicht gebraucht wird, liegt nur da
        if(!IsSharedSeedInput(i) || !IsInputNeeded(i))
            continue;
        storage = std::max<unsigned>(storage, BLD_WORK_DESC[bldType_].inputs[i].storage);
        there += GetNumStoredAndOrdered(i);
    }
    return storage > there ? storage - there : 0u;
}

bool nobUsual::HasSpaceInInput(const unsigned input) const
{
    const unsigned storage = BLD_WORK_DESC[bldType_].inputs[input].storage;
    const unsigned num = GetNumStoredAndOrdered(input);
    if(num >= storage)
        return false;
    // Für das bessere Saatgut ist auch in einem vollen Vorrat noch Platz, halb so viel wie sonst
    return !IsSharedSeedInput(input) || GetNumMissingSeeds() > 0
           || (betterSeed_ == static_cast<uint8_t>(input) && num < (storage + 1u) / 2u);
}

bool nobUsual::IsBetterSeedMissing(const unsigned input) const
{
    return betterSeed_ == static_cast<uint8_t>(input) && GetNumStoredAndOrdered(input) == 0;
}

void nobUsual::UpdateBetterSeed()
{
    betterSeed_ = std::nullopt;
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->IsPlanter() || !work->HasSeveralSources() || !worker || IsProductionStopped())
        return;
    const std::vector<unsigned> seeds = CountSeeds();
    civ::Worth here = 0;
    for(unsigned recipe = 0; recipe < seeds.size(); ++recipe)
    {
        if(seeds[recipe] > 0 && civ::isRecipeWanted(*world, *this, recipe))
            here = std::max(here, civ::calcSowingWorth(*world, *this, recipe));
    }
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    for(const unsigned recipe : civ::getSowingOrder(*world, *this, civ::RecipeInputs::Any))
    {
        const civ::Worth worth = civ::calcSowingWorth(*world, *this, recipe);
        if(seeds[recipe] > 0 || worth <= 0 || worth * 100 < here * (100 + MIN_SEED_GAIN))
            return;
        for(unsigned i = 0; i < slots.size(); ++i)
        {
            if(slots[i].IsUsedBy(recipe) && IsSharedSeedInput(i) && IsInputAvailable(i)
               && !civ::isSeedForBetterPlace(*world, *this, recipe))
            {
                betterSeed_ = static_cast<uint8_t>(i);
                return;
            }
        }
    }
}

bool nobUsual::HasWaresForRecipe(const unsigned recipe, const bool inStep) const
{
    const std::vector<GoodType> tools = inStep ? stepTools_ : GetToolsInUse();
    for(unsigned i = 0; i < inputs_.size(); ++i)
    {
        if(!CalcInputSuffices(i, tools, recipe))
            return false;
    }
    return true;
}

unsigned nobUsual::GetNextRecipe() const
{
    if(GetNumRecipes() == 1u)
        return 0;
    if(chosenRecipe_)
        return *chosenRecipe_;
    if(const auto recipe = civ::chooseRecipe(*world, *this, civ::RecipeInputs::InBuilding))
        return *recipe;
    return civ::chooseRecipe(*world, *this, civ::RecipeInputs::Any).value_or(0u);
}

bool nobUsual::IsInputNeeded(const unsigned input) const
{
    const unsigned numRecipes = GetNumRecipes();
    if(numRecipes == 1u)
        return true;
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    // Zuchttiere holt er nur von seiner Art (OrderBreeders)
    if(slot.breeding)
        return GetBreedingInput() == input;
    for(unsigned r = 0; r < numRecipes; ++r)
    {
        if(slot.IsUsedBy(r) && civ::isRecipeWanted(*world, *this, r))
            return true;
    }
    return false;
}

bool nobUsual::WaresAvailable() const
{
    const BldWorkDescription& workDesc = BLD_WORK_DESC[bldType_];
    if(workDesc.useOneWareEach)
    {
        // Every input has the wares of a step. Mit mehreren Gruppen reicht eine, die etwas Gewolltes herstellt
        const unsigned numRecipes = GetNumRecipes();
        for(unsigned r = 0; r < numRecipes; ++r)
        {
            if((numRecipes == 1u || civ::isRecipeWanted(*world, *this, r)) && HasWaresForRecipe(r))
                return true;
        }
        return false;
    } else
    {
        // Built-in mines: any ware there
        for(unsigned i = 0; i < inputs_.size(); ++i)
        {
            if(GetNumWares(i) != 0)
                return true;
        }
        return false;
    }
}

std::vector<GoodType> nobUsual::ConsumeWares(bool* fertilized)
{
    if(fertilized)
        *fertilized = false;
    const BldWorkDescription& workDesc = BLD_WORK_DESC[bldType_];
    std::vector<GoodType> consumed;
    if(inputs_.empty())
        return consumed;
    // Gruppe des Arbeitsschritts (gewählt beim Beginn, nofBuildingWorker::ChooseStepProduct)
    const unsigned recipe = GetNextRecipe();

    GamePlayer& owner = world->GetPlayer(player);
    // Diese Ware (Index in InputSlot::wares) aus dem Eingang verbrauchen
    const auto takeWare = [&](const unsigned i, const unsigned w) {
        InputStock& input = inputs_[i];
        RTTR_Assert(input.counts[w] != 0);
        --input.counts[w];
        const GoodType good = workDesc.inputs[i].wares[w];
        owner.DecreaseInventoryWare(good, 1, WareUse::Production);
        owner.CountUsedBy(GetBuildingType(), good);
        CountWare(WorkTimeMeasure::WareFlow::Used, good);
        consumed.push_back(good);
        return good;
    };
    // One ware of the input: the ware the input has most of, equal: the one first in the list of the input
    const auto takeOne = [&](const unsigned i) { return takeWare(i, GetNextWareOfInput(i)); };
    // Try to get wares from the warehouses: below the wares of one more step (at least 2 wares), as many as a step
    // takes. Mit amounts: so viele, wie ein Schritt mit der Ware mit der höchsten Menge nimmt
    const auto refill = [&](const unsigned i) {
        if(IsSharedSeedInput(i))
        {
            OrderSeed();
            return;
        }
        // Die Inputverteilung liefert nach
        if(!civ::ordersItself(*world, *this, i))
            return;
        const std::vector<GoodType> tools = GetToolsInUse();
        unsigned highest = 0;
        for(unsigned w = 0; w < workDesc.inputs[i].wares.size(); ++w)
            highest = std::max(highest, CalcWareAmount(i, w, tools, recipe));
        const unsigned perStep = std::max(1u, (highest + 99u) / 100u);
        if(GetNumWares(i) >= perStep + 1u)
            return;
        for(unsigned n = 0; n < perStep && GetNumStoredAndOrdered(i) < workDesc.inputs[i].storage; ++n)
            OrderInput(i);
    };

    if(!workDesc.useOneWareEach)
    {
        // Built-in mines: 1 ware of the input with the most wares
        unsigned best = 0, numBest = 0;
        for(unsigned i = 0; i < inputs_.size(); ++i)
        {
            if(GetNumWares(i) > numBest)
            {
                best = i;
                numBest = GetNumWares(i);
            }
        }
        lastConsumedWare_ = takeOne(best);
        refill(best);
        return consumed;
    }

    // With the tools of the work step (BeginWorkStep)
    for(unsigned i = 0; i < inputs_.size(); ++i)
    {
        // Ein Eingang, den die Gruppe nicht nutzt, bleibt, wie er ist
        if(!workDesc.inputs[i].IsUsedBy(recipe) || workDesc.inputs[i].breeding)
            continue;
        if(workDesc.inputs[i].fertilizer)
        {
            // Dünger nur, wenn er für die ganze Pflanzung reicht. Sonst bleibt er liegen
            if(!CalcCoversStep(i, stepTools_, recipe))
            {
                refill(i);
                continue;
            }
            if(fertilized)
                *fertilized = true;
        }
        if(!CalcStepNeedsNothing(i, stepTools_, recipe))
        {
            // Waren nehmen (jeweils die, von der am meisten da ist), bis sie mit dem Vorausbezahlten einen Schritt
            // decken. Jede Ware deckt nach ihrer eigenen Menge (amounts) einen Teil eines Schritts
            uint64_t parts = inputs_[i].prepaid[recipe];
            while(parts < INPUT_STEP_PARTS && GetNumWares(i) != 0)
            {
                const unsigned w = GetNextWareOfInput(i);
                parts += GetStepPartsOfWare(CalcWareAmount(i, w, stepTools_, recipe));
                const GoodType good = takeWare(i, w);
                if(i == 0)
                    lastConsumedWare_ = good;
            }
            // What was taken beyond this step counts for the next ones
            inputs_[i].prepaid[recipe] =
              static_cast<uint32_t>(parts > INPUT_STEP_PARTS ? parts - INPUT_STEP_PARTS : 0u);
        }
        refill(i);
    }
    return consumed;
}

Ware* nobUsual::OrderInput(const unsigned input)
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    std::vector<GoodType> wanted;
    const bool isSelective = slot.surplusOnly || bldType_ == BuildingType::Forester;
    if(isSelective)
    {
        // Nur die Waren, die gerade Überschuss sind. Förster: nur Setzlinge der Arten, die gepflanzt werden sollen
        for(const GoodType good : slot.wares)
        {
            if(AcceptsWare(input, good))
                wanted.push_back(good);
        }
        if(wanted.empty())
            return nullptr;
    }
    orderingInput_ = static_cast<int>(input);
    Ware* ware = world->GetPlayer(player).OrderWare(isSelective ? wanted : slot.wares, *this);
    orderingInput_ = -1;
    RTTR_Assert(!ware || helpers::contains(inputs_[input].ordered, ware));
    return ware;
}

std::vector<unsigned> nobUsual::CountSeeds() const
{
    std::vector<unsigned> counts(GetNumRecipes(), 0u);
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        if(!IsSharedSeedInput(i))
            continue;
        for(unsigned r = 0; r < counts.size(); ++r)
        {
            if(slots[i].IsUsedBy(r))
                counts[r] += GetNumStoredAndOrdered(i);
        }
    }
    return counts;
}

Ware* nobUsual::OrderSeed()
{
    if(betterSeed_ && HasSpaceInInput(*betterSeed_))
    {
        if(Ware* ware = OrderInput(*betterSeed_))
            return ware;
    }
    if(GetNumMissingSeeds() == 0)
        return nullptr;
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    for(const unsigned recipe : civ::getSowingOrder(*world, *this, civ::RecipeInputs::Any, CountSeeds()))
    {
        for(unsigned i = 0; i < slots.size(); ++i)
        {
            if(!slots[i].IsUsedBy(recipe) || !IsSharedSeedInput(i) || !HasSpaceInInput(i)
               || civ::isSeedForBetterPlace(*world, *this, recipe))
                continue;
            if(Ware* ware = OrderInput(i))
                return ware;
        }
    }
    return nullptr;
}

civ::RecipeMask nobUsual::GetSourcesMask() const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!work || !work->HasSeveralSources())
        return {};
    civ::RecipeMask result;
    for(unsigned recipe = 0; recipe < GetNumRecipes(); ++recipe)
    {
        if(HasSourceForRecipe(recipe))
            result.set(recipe);
    }
    return result;
}

unsigned nobUsual::GetWareAmount(const unsigned input, const unsigned wareIdx, const unsigned recipe) const
{
    return CalcWareAmount(input, wareIdx, GetToolsInUse(), recipe);
}

unsigned nobUsual::GetStepsInStock(const unsigned input) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    unsigned recipe = 0;
    while(recipe + 1u < GetNumRecipes() && !slot.IsUsedBy(recipe))
        ++recipe;
    unsigned steps = 0;
    for(unsigned w = 0; w < slot.wares.size(); ++w)
    {
        const auto onTheWay = std::count_if(inputs_[input].ordered.begin(), inputs_[input].ordered.end(),
                                            [&](const Ware* ware) { return ware->type == slot.wares[w]; });
        const unsigned num = inputs_[input].counts[w] + static_cast<unsigned>(onTheWay);
        steps += num * 10000u / std::max(1u, slot.GetAmount(w, recipe));
    }
    return steps;
}

bool nobUsual::CanTakeInput(const unsigned input, const GoodType good) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    return HasSpaceInInput(input) && !IsProductionStopped() && helpers::contains(slot.wares, good)
           && (!civ::usesPorters(*world) || HasHandsFor(static_cast<int>(input), -1, good)) && AcceptsWare(input, good);
}

Ware* nobUsual::OrderInputWare(const unsigned input, const GoodType good)
{
    orderingInput_ = static_cast<int>(input);
    Ware* ware = world->GetPlayer(player).OrderWare(good, *this);
    orderingInput_ = -1;
    RTTR_Assert(!ware || helpers::contains(inputs_[input].ordered, ware));
    return ware;
}

int nobUsual::FindInputFor(const GoodType good) const
{
    const auto& slots = BLD_WORK_DESC[bldType_].inputs;
    if(civ::isDistributionActive(*world))
    {
        const civ::InputDistribution& distribution = world->GetPlayer(player).GetWareDistribution().GetInputs();
        int best = -1;
        for(unsigned i = 0; distribution.IsActive() && i < slots.size(); ++i)
        {
            if(helpers::contains(slots[i].wares, good) && HasSpaceInInput(i) && AcceptsWare(i, good)
               && distribution.HasShare(*this, i, good)
               && (best < 0 || GetStepsInStock(i) < GetStepsInStock(static_cast<unsigned>(best))))
                best = static_cast<int>(i);
        }
        if(best >= 0)
            return best;
    }
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        if(helpers::contains(slots[i].wares, good) && HasSpaceInInput(i) && AcceptsWare(i, good))
            return static_cast<int>(i);
    }
    return -1;
}

bool nobUsual::AcceptsWare(const unsigned input, const GoodType good) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    if(!IsInputNeeded(input))
        return false;
    if(!slot.surplusOnly)
        return bldType_ != BuildingType::Forester || civ::isSaplingWantedBy(*world, *this, good);
    // Nie ein eigenes Produkt (der Kompost nimmt keinen Kompost) und nur, was die Gesamtverteilung nicht will
    if(!civ::isDistributionActive(*world))
        return false;
    if(helpers::contains(civ::getBuildingProducts(*world, bldType_).products, good))
        return false;
    return world->GetPlayer(player).GetWareDistribution().IsUnwanted(good);
}

unsigned nobUsual::CalcDistributionPoints(const GoodType type)
{
    // No production -> nothing needed
    if(IsProductionStopped())
        return 0;

    if(IsLibrary())
    {
        // A library takes every knowledge medium while there is space. No worker -> no orders yet
        if(!TakesMedium(type))
            return 0;
        // Same rating as for other buildings: 10000 minus 30 per ware stored or on the way (capacity <= 255)
        return 10000 - (GetNumLibraryMedia() + GetNumOrderedLibraryMedia()) * 30;
    }

    // The input taking this ware (the first one with space left). None: enough, don't request more
    const int id = FindInputFor(type);
    if(id < 0)
        return 0;
    const unsigned stored = GetNumStoredAndOrdered(static_cast<unsigned>(id));

    // 10000 as base points then subtract some
    // Note: Subtracted points must be at most this.
    unsigned points = 10000;

    // Every ware we have or is on the way reduces rating
    // Note: maxValue is storage * 30 which is <= 255*30=7650 (< 10000 base value)
    points -= stored * 30;

    RTTR_Assert(points <= 10000);

    return points;
}

noBaseBuilding::MissingWares nobUsual::GetMissingWares(const std::vector<GoodType>& ordering) const
{
    if(orderingGear_)
        return {GetUsableGear(), GetNumMissingGear()};
    if(orderingFuel_ >= 0)
    {
        const auto kind = static_cast<unsigned>(orderingFuel_);
        const std::vector<FuelNeed> needs = GetFuelNeeds();
        const auto it = helpers::find_if(needs, [kind](const FuelNeed& need) { return need.kind == kind; });
        return {civ::getActiveContent().GetFuelKinds()[kind], it == needs.end() ? 0u : GetNumMissingFuel(*it)};
    }
    if(orderingToolSlot_ >= 0)
        return {GetToolsDesc().slots[static_cast<unsigned>(orderingToolSlot_)].wares, 1u};
    if(orderingInput_ >= 0)
    {
        const auto input = static_cast<unsigned>(orderingInput_);
        const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
        const unsigned have = GetNumStoredAndOrdered(input);
        return {{slot.wares.begin(), slot.wares.end()}, slot.storage > have ? slot.storage - have : 0u};
    }
    return noBaseBuilding::GetMissingWares(ordering);
}

void nobUsual::TakeWare(Ware* ware)
{
    if(orderingGear_)
    {
        porters_.AddOrderedGear(*ware);
        return;
    }
    if(orderingFuel_ >= 0)
    {
        porters_.GetFuel().AddOrdered(static_cast<unsigned>(orderingFuel_), *ware);
        return;
    }
    if(orderingToolSlot_ >= 0)
    {
        // Ordered tool (see OrderTools)
        toolSlots_[static_cast<unsigned>(orderingToolSlot_)].ordered = ware;
        return;
    }

    if(IsLibrary())
    {
        RTTR_Assert(!helpers::contains(libraryOrderedMedia_, ware));
        libraryOrderedMedia_.push_back(ware);
        return;
    }

    // Ware in die Bestellliste aufnehmen: the input ordering it, otherwise the input taking it
    // Inputverteilung: der Eingang, für den sie die Ware bestimmt hat (ExpectInput)
    const bool isExpected = orderingInput_ < 0 && expectedInput_.second >= 0 && expectedInput_.first == ware->type
                            && CanTakeInput(static_cast<unsigned>(expectedInput_.second), ware->type);
    const int id = orderingInput_ >= 0 ? orderingInput_ : isExpected ? expectedInput_.second : FindInputFor(ware->type);
    expectedInput_ = {GoodType::Nothing, -1};
    RTTR_Assert(id >= 0);
    if(id >= 0)
    {
        RTTR_Assert(!helpers::contains(inputs_[id].ordered, ware));
        inputs_[id].ordered.push_back(ware);
    }
}

bool nobUsual::AreThereAnyOrderedWares() const
{
    return !libraryOrderedMedia_.empty() || !porters_.GetFuel().GetAllOrdered().empty()
           || helpers::contains_if(inputs_, [](const InputStock& input) { return !input.ordered.empty(); })
           || helpers::contains_if(toolSlots_, [](const ToolSlot& slot) { return slot.ordered != nullptr; });
}

const civ::BuildingTools& nobUsual::GetToolsDesc() const
{
    static const civ::BuildingTools noTools;
    return civ::isEnabled(*world) ? civ::getActiveContent().GetBuildingTools(bldType_) : noTools;
}

unsigned nobUsual::GetSatisfactionSpeed() const
{
    if(!worker || !civ::usesPopulation(*world))
        return 100;
    return world->GetPlayer(player).GetPopulation().GetWorkSpeed(*worker);
}

unsigned nobUsual::GetWorkSpeed() const
{
    if(toolSlots_.empty())
        return civ::isEnabled(*world) ? GetToolsDesc().baseSpeed * GetSatisfactionSpeed() / 100u : 100u;
    const civ::Content& content = civ::getActiveContent();
    unsigned speed = GetToolsDesc().baseSpeed;
    for(const GoodType tool : GetToolsInUse())
    {
        if(const civ::ToolInfo* info = content.GetTool(tool))
            speed += info->speed;
    }
    return speed * GetSatisfactionSpeed() / 100u;
}

std::vector<bool> nobUsual::GetReadyToolSlots() const
{
    const civ::Content& content = civ::getActiveContent();
    std::vector<bool> result;
    // Zwei Werkzeuge mit demselben Treibstoff teilen sich den Vorrat
    std::vector<uint64_t> used(content.GetFuelKinds().size(), 0u);
    for(const ToolSlot& slot : toolSlots_)
    {
        const civ::ToolInfo* info = content.GetTool(slot.tool);
        bool isReady = slot.tool != GoodType::Nothing;
        if(info && info->fuel.IsNeeded())
        {
            const uint64_t needed = info->fuel.GetParts(1);
            isReady = used[info->fuel.kind] + needed <= porters_.GetFuel().GetParts(info->fuel.kind);
            if(isReady)
                used[info->fuel.kind] += needed;
        }
        result.push_back(isReady);
    }
    return result;
}

std::vector<GoodType> nobUsual::GetToolsOfOtherSlots(const unsigned slot) const
{
    std::vector<GoodType> result;
    const std::vector<bool> isReady = GetReadyToolSlots();
    for(unsigned i = 0; i < toolSlots_.size(); ++i)
    {
        if(i != slot && isReady[i])
            result.push_back(toolSlots_[i].tool);
    }
    return result;
}

std::vector<GoodType> nobUsual::GetToolsInUse() const
{
    std::vector<GoodType> result;
    const std::vector<bool> isReady = GetReadyToolSlots();
    for(unsigned i = 0; i < toolSlots_.size(); ++i)
    {
        if(isReady[i])
            result.push_back(toolSlots_[i].tool);
    }
    return result;
}

unsigned nobUsual::CalcOutputRatio(const std::vector<GoodType>& tools,
                                   const helpers::OptionalEnum<GoodType> product) const
{
    if(!civ::isEnabled(*world))
        return 100;
    const civ::Content& content = civ::getActiveContent();
    int ratio = static_cast<int>(content.GetOutputRatio(bldType_));
    for(const GoodType tool : tools)
    {
        if(const civ::ToolInfo* info = content.GetTool(tool))
            ratio += info->GetOutputBonus(product);
    }
    return static_cast<unsigned>(std::clamp(ratio, 0, static_cast<int>(MAX_OUTPUT_RATIO)));
}

unsigned nobUsual::GetOutputRatio(const helpers::OptionalEnum<GoodType> product) const
{
    return CalcOutputRatio(GetToolsInUse(), product);
}

unsigned nobUsual::GetStepOutputRatio(const helpers::OptionalEnum<GoodType> product) const
{
    return CalcOutputRatio(stepTools_, product);
}

unsigned nobUsual::GetSaving(const unsigned recipe, const GoodType good) const
{
    const auto it = helpers::find_if(productSavings_, [recipe, good](const ProductSaving& entry) {
        return entry.recipe == recipe && entry.good == good;
    });
    return it == productSavings_.end() ? 0u : it->saved;
}

void nobUsual::SetSaving(const unsigned recipe, const GoodType good, const unsigned saved)
{
    const auto it = helpers::find_if(productSavings_, [recipe, good](const ProductSaving& entry) {
        return entry.recipe == recipe && entry.good == good;
    });
    if(saved == 0)
    {
        if(it != productSavings_.end())
            productSavings_.erase(it);
    } else if(it != productSavings_.end())
        it->saved = static_cast<uint16_t>(saved);
    else
        productSavings_.push_back(ProductSaving{static_cast<uint8_t>(recipe), good, static_cast<uint16_t>(saved)});
}

unsigned nobUsual::GetSavedSteps(const GoodType product) const
{
    return GetSaving(0, product);
}

unsigned nobUsual::GetProductSteps(const GoodType product) const
{
    // Werkstätten und eingebaute Produktionsgebäude (steps in outputs)
    const civ::Products* products = civ::isEnabled(*world) ? civ::getActiveContent().GetProducts(bldType_) : nullptr;
    return products ? products->GetProductSteps(product) : 100u;
}

unsigned nobUsual::GetNumMadeInStep(const GoodType product) const
{
    return (GetSavedSteps(product) + GetStepOutputRatio(product)) / GetProductSteps(product);
}

unsigned nobUsual::TakeNumProducts(const GoodType product, const unsigned harvestPercent)
{
    const unsigned steps = GetProductSteps(product);
    const unsigned total = GetSavedSteps(product) + GetStepRatioOf(0, product, std::nullopt, harvestPercent);
    SetSaving(0, product, total % steps);
    return total / steps;
}

namespace {
/// Ertrag eines erlegten Tiers in Hundertsteln (yield in rttr:AddAnimal), 100 ohne Tier
unsigned getYield(const std::optional<unsigned> huntedAnimal)
{
    const civ::AnimalKind* kind = huntedAnimal ? civ::getActiveContent().GetAnimalKind(*huntedAnimal) : nullptr;
    return kind ? kind->yield : 100u;
}
} // namespace

unsigned nobUsual::GetNumMadeInStep(const unsigned recipe, const civ::RecipeProduct& product, const GoodType ware,
                                    const std::optional<unsigned> huntedAnimal, const unsigned harvestPercent) const
{
    // Eine feste Menge kommt mit jedem Schritt dazu, ohne outputRatio und Werkzeuge
    const unsigned saved = GetSaving(recipe, ware);
    if(product.fixedAmount > 0)
        return (saved + product.fixedAmount) / 100u;
    return (saved + GetStepRatioOf(recipe, ware, huntedAnimal, harvestPercent)) / product.steps;
}

unsigned nobUsual::GetStepRatioOf(const unsigned recipe, const GoodType ware,
                                  const std::optional<unsigned> huntedAnimal, const unsigned harvestPercent) const
{
    const unsigned ratio = GetStepOutputRatio(ware) * getYield(huntedAnimal) / 100u;
    if(harvestPercent == 100u || civ::getBuildingProducts(*world, bldType_).IsOwnSeed(recipe, ware))
        return ratio;
    return ratio * harvestPercent / 100u;
}

std::vector<GoodType> nobUsual::TakeRecipeProducts(const GoodType mainWare, const std::optional<unsigned> felledTree,
                                                   const std::optional<unsigned> huntedAnimal,
                                                   const unsigned harvestPercent)
{
    std::vector<GoodType> result;
    const civ::Products* products = GetRecipes();
    const unsigned recipe = chosenRecipe_.value_or(0u);
    if(products)
    {
        const GamePlayer& owner = world->GetPlayer(player);
        const std::vector<civ::RecipeProduct>& entries = products->recipes[recipe].products;
        for(unsigned k = 0; k < entries.size(); ++k)
        {
            const civ::RecipeProduct& entry = entries[k];
            if(!civ::isProductUnlocked(owner, entry.technology) || !entry.AppliesTo(felledTree, huntedAnimal))
                continue;
            GoodType ware = k == 0 ? mainWare : entry.ware;
            if(!entry.media.empty())
                ware = chosenProduct_ ? *chosenProduct_ : entry.ware;
            const bool isFixed = entry.fixedAmount > 0;
            const unsigned total =
              GetSaving(recipe, ware)
              + (isFixed ? entry.fixedAmount : GetStepRatioOf(recipe, ware, huntedAnimal, harvestPercent));
            const unsigned perPiece = isFixed ? 100u : entry.steps;
            SetSaving(recipe, ware, total % perPiece);
            // Schilde: Die Gruppe nennt das Schild der Römer, hergestellt wird das Schild des eigenen Volkes
            const GoodType made = ConvertShields(ware) == GoodType::ShieldRomans ? SHIELD_TYPES[owner.nation] : ware;
            // Was nur zurückkommt, kommt in der Art zurück, die der Spieler benutzt (WoodenBucket oder Calabash)
            if(civ::getBuildingProducts(*world, bldType_).IsReturned(recipe, ware))
            {
                for(unsigned i = 0; i < total / perPiece; ++i)
                    result.push_back(civ::getReturnedWare(*world, player, ware, GetObjId()));
                continue;
            }
            result.insert(result.end(), total / perPiece, made);
        }
    }
    chosenRecipe_ = std::nullopt;
    chosenProduct_ = std::nullopt;
    return result;
}

bool nobUsual::CanYieldProducts() const
{
    if(!civ::isEnabled(*world))
        return true;
    const civ::Content& content = civ::getActiveContent();
    // Gruppen: irgendein Produkt irgendeiner Gruppe (eine feste Menge gibt es immer)
    if(const civ::Products* withRecipes = GetRecipes())
    {
        return helpers::contains_if(withRecipes->recipes, [&](const civ::ProductionRecipe& recipe) {
            return helpers::contains_if(recipe.products, [&](const civ::RecipeProduct& entry) {
                return entry.fixedAmount > 0 || helpers::contains_if(entry.GetWares(), [&](const GoodType good) {
                           return GetStepOutputRatio(good) > 0;
                       });
            });
        });
    }
    // Without bonuses of the tools for tags the ratio is the same for every product
    const bool hasTagBonus = helpers::contains_if(stepTools_, [&](const GoodType tool) {
        const civ::ToolInfo* info = content.GetTool(tool);
        return info && !info->outputRatioByTag.empty();
    });
    if(!hasTagBonus)
        return GetStepOutputRatio(std::nullopt) > 0;
    // Any of the products
    std::vector<GoodType> products;
    if(const civ::Products* desc = content.GetProducts(bldType_))
        products = desc->GetAllProducts();
    else
        products = civ::getBuildingProducts(*world, bldType_).products;
    if(products.empty())
        return GetStepOutputRatio(std::nullopt) > 0;
    return helpers::contains_if(products, [&](const GoodType good) { return GetStepOutputRatio(good) > 0; });
}

bool nobUsual::BeginWorkStep()
{
    stepTools_ = GetToolsInUse();
    // Output ratio 0 for every product: The work would be in vain
    if(!CanYieldProducts())
        return false;
    if(toolSlots_.empty())
    {
        const unsigned speed = GetWorkSpeed();
        if(speed == 0)
            return false;
        stepSpeed_ = static_cast<uint16_t>(std::min(AddHelp(speed), 60000u));
        return true;
    }
    const unsigned speed = GetWorkSpeed();
    if(speed == 0)
        return false;
    stepSpeed_ = static_cast<uint16_t>(std::min(AddHelp(speed), 60000u));
    // Every work step wears the tools out. A broken tool is replaced by the replacement waiting in the building
    const civ::Content& content = civ::getActiveContent();
    bool needsOrder = false;
    const std::vector<bool> isReady = GetReadyToolSlots();
    for(unsigned i = 0; i < toolSlots_.size(); ++i)
    {
        ToolSlot& slot = toolSlots_[i];
        if(!isReady[i])
            continue;
        if(const civ::ToolInfo* info = content.GetTool(slot.tool); info && info->fuel.IsNeeded())
        {
            porters_.GetFuel().Take(info->fuel, 1);
            needsOrder |= IsFuelLow(info->fuel.kind);
        }
        if(slot.stepsLeft > 0)
            --slot.stepsLeft;
        if(slot.stepsLeft == 0)
        {
            CountWare(WorkTimeMeasure::WareFlow::Used, slot.tool);
            slot.tool = slot.spare;
            slot.spare = GoodType::Nothing;
            const civ::ToolInfo* info = content.GetTool(slot.tool);
            slot.stepsLeft = static_cast<uint16_t>(info ? info->durability : 0u);
        }
        needsOrder |= NeedsToolOrder(slot);
    }
    if(needsOrder)
    {
        // Der Arbeiter arbeitet jetzt, ein Werkzeug kann nur ein Träger holen
        workerFetches_ = WorkerFetches::Nothing;
        OrderTools();
        OrderFuel();
        workerFetches_ = WorkerFetches::NextStep;
    }
    return true;
}

unsigned nobUsual::ScaleWorkDuration(const unsigned gfs) const
{
    if(stepSpeed_ == 100 || stepSpeed_ == 0 || gfs == 0)
        return gfs;
    return std::max(1u, (gfs * 100u + stepSpeed_ / 2u) / stepSpeed_);
}

unsigned nobUsual::GetNumMissingTools(const GoodType tool) const
{
    if(toolSlots_.empty())
        return 0;
    const auto& slotDescs = GetToolsDesc().slots;
    unsigned result = 0;
    for(unsigned i = 0; i < toolSlots_.size(); ++i)
    {
        if(NeedsToolOrder(toolSlots_[i]) && helpers::contains(slotDescs[i].wares, tool))
            ++result;
    }
    return result;
}

bool nobUsual::NeedsToolOrder(const ToolSlot& slot) const
{
    if(slot.ordered || slot.spare != GoodType::Nothing)
        return false;
    if(slot.tool == GoodType::Nothing)
        return true;
    // Order the replacement shortly before the tool breaks
    return slot.stepsLeft <= civ::getActiveContent().GetToolReorderSteps(slot.tool);
}

bool nobUsual::NeedsToolOrderIn(const ToolSlot& slot, const unsigned minutes) const
{
    if(slot.tool == GoodType::Nothing || slot.spare != GoodType::Nothing || slot.ordered)
        return false;
    const unsigned atOrder = civ::getActiveContent().GetToolReorderSteps(slot.tool);
    const uint64_t steps = slot.stepsLeft > atOrder ? slot.stepsLeft - atOrder : 0u;
    return steps * GetStepGFs() <= static_cast<uint64_t>(minutes) * EconomyStatistics::GetGFsPerMinute();
}

void nobUsual::OrderTools()
{
    if(toolSlots_.empty() || IsProductionStopped())
        return;
    const auto& slotDescs = GetToolsDesc().slots;
    GamePlayer& owner = world->GetPlayer(player);
    for(unsigned i = 0; i < toolSlots_.size(); ++i)
    {
        ToolSlot& slot = toolSlots_[i];
        if(!NeedsToolOrder(slot))
            continue;
        // Das nützlichste, das im Lager liegt (T90 „Werkzeuge nach Nutzen“). Lohnt sich ein anderes mehr, ist es schon
        // 10 Minuten vorher angefragt (EconomySnapshot::soonDemand) und meistens rechtzeitig da
        std::vector<GoodType> candidates = slotDescs[i].wares;
        if(helpers::contains_if(candidates,
                                [&owner](const GoodType good) { return owner.GetInventory().goods[good] > 0; }))
            candidates = civ::sortToolsByBenefit(*world, *this, GetToolsOfOtherSlots(i), std::move(candidates));
        for(const GoodType good : candidates)
        {
            orderingToolSlot_ = static_cast<int>(i);
            Ware* ware = owner.OrderWare(good, *this);
            orderingToolSlot_ = -1;
            if(ware)
            {
                slot.ordered = ware;
                break;
            }
        }
    }
}

void nobUsual::StartToolOrderEvent()
{
    if(toolSlots_.empty() || ordertool_ev)
        return;
    OrderTools();
    ordertool_ev = GetEvMgr().AddEvent(this, 210, 2);
}

bool nobUsual::IsLibrary() const
{
    return GetLibraryCapacity() > 0u;
}

unsigned nobUsual::GetLibraryCapacity() const
{
    const civ::CustomBuilding* building = civ::getActiveContent().GetBuilding(bldType_);
    return building ? building->libraryCapacity : 0u;
}

unsigned nobUsual::GetNumLibraryMedia() const
{
    unsigned result = 0;
    for(const auto& entry : libraryMedia_)
        result += entry.second;
    return result;
}

bool nobUsual::IsKnowledgeMedium(const GoodType good)
{
    return helpers::contains(civ::getActiveContent().GetKnowledgeMedia(), good);
}

bool nobUsual::TakesMedium(const GoodType medium) const
{
    return worker && !IsProductionStopped() && IsKnowledgeMedium(medium)
           && GetNumLibraryMedia() + GetNumOrderedLibraryMedia() < GetLibraryCapacity()
           && civ::getActiveContent().GetMediaFactor(medium, bldType_) > 0;
}

void nobUsual::OrderLibraryMedium()
{
    if(IsProductionStopped() || GetNumLibraryMedia() + GetNumOrderedLibraryMedia() >= GetLibraryCapacity())
        return;
    // Try the media in turn, starting after the last one ordered, until one is available in a warehouse in which it
    // counts less than here (GamePlayer::OrderMedium)
    const std::vector<GoodType>& media = civ::getActiveContent().GetKnowledgeMedia();
    for(unsigned i = 0; i < media.size(); ++i)
    {
        const unsigned idx = (lastOrderedWare + i) % media.size();
        if(world->GetPlayer(player).OrderMedium(media[idx], *this))
        {
            lastOrderedWare = static_cast<unsigned char>((idx + 1) % media.size());
            return;
        }
    }
}

void nobUsual::WorkerArrived()
{
    productivity_ev = GetEvMgr().AddEvent(this, numProductivityGFs, 1);
    workerSinceGF_ = GetEvMgr().GetCurrentGF();
    if(startedGF_ == NO_GF)
        startedGF_ = workerSinceGF_;
    // Ab jetzt zählt die Soll-Arbeitszeit. Er versucht gleich zu arbeiten (TryToWork setzt den genauen Zustand)
    SetWorkMode(GetNotWorkingMode(false));
}

bool nobUsual::IsPausedByDistribution() const
{
    return civ::isPausedByDistribution(*world, *this);
}

bool nobUsual::IsProductionStopped() const
{
    return disableProduction || IsPausedByDistribution();
}

void nobUsual::SetProductionEnabled(const bool enabled)
{
    if(disableProduction == !enabled)
        return;
    // Umstellen
    disableProduction = !enabled;
    // Wenn das von einem fremden Spieler umgestellt wurde (oder vom Replay), muss auch das visuelle umgestellt werden
    if(GAMECLIENT.GetPlayerId() != player || GAMECLIENT.IsReplayModeOn())
        disableProductionVirtual = disableProduction;

    if(disableProduction)
    {
        // Wenn sie deaktiviert wurde, dem Arbeiter Bescheid sagen, damit er entsprechend stoppt, falls er schon
        // auf die Arbeit warteet
        if(worker)
            worker->ProductionStopped();
    } else
    {
        // Wenn sie wieder aktiviert wurde, evtl wieder mit arbeiten anfangen, falls es einen Arbeiter gibt
        if(worker)
            worker->GotWareOrProductionAllowed();
    }
}

bool nobUsual::HasWorker() const
{
    return worker && worker->GetState() != nofBuildingWorker::State::FigureWork;
}

void nobUsual::OnOutOfResources()
{
    // Post verschicken, keine Rohstoffe mehr da
    if(outOfRessourcesMsgSent)
        return;
    outOfRessourcesMsgSent = true;
    productivity = 0;

    std::string error;
    // Arbeitsweise aus Lua (Werkstatt oder eingebautes Gebäude mit rttr:SetBuilding): sie entscheidet, nicht der Typ.
    // Ein Steinbruch, der Lehm sammelt, meldet "No more Lehmvorkommen in range"
    const civ::LuaWork* luaWork = civ::getActiveContent().GetLuaWork(GetBuildingType());
    if(luaWork && luaWork->IsCollector())
    {
        // Collector of a map object of lua (civilization mode)
        std::vector<unsigned> objects;
        std::string names;
        for(const unsigned objIdx : luaWork->collectObjects)
        {
            if(helpers::contains(objects, objIdx))
                continue;
            objects.push_back(objIdx);
            names += (names.empty() ? "" : ", ") + civ::getActiveContent().GetCollectableTitle(objIdx);
        }
        error = helpers::format(_("No more %1% in range"), names);
    } else if(luaWork && luaWork->capture && GetNumMissingBreeders() > 0)
    {
        // Zucht ohne Zuchttiere: die Wildtiere, die der Züchter hier fangen könnte
        std::string names;
        const std::optional<unsigned> ownBreed = GetBreed();
        for(unsigned breed = 0; breed < luaWork->capture->breeds.size(); ++breed)
        {
            if(ownBreed && breed != *ownBreed)
                continue;
            for(const unsigned kind : luaWork->capture->breeds[breed].animals)
            {
                const civ::AnimalKind* animal = civ::getActiveContent().GetAnimalKind(kind);
                names += (names.empty() ? "" : ", ") + (animal ? animal->title : std::string());
            }
        }
        error = helpers::format(_("No %1% in range"), names);
    } else if(BuildingProperties::IsMine(GetBuildingType()))
        error = _("This mine is exhausted");
    else if(luaWork)
        return;
    else if(GetBuildingType() == BuildingType::Well)
        error = _("This well has dried out");
    else if(GetBuildingType() == BuildingType::Quarry)
        error = _("No more stones in range");
    else if(GetBuildingType() == BuildingType::Fishery)
        error = _("No more fish in range");
    else if(GetBuildingType() == BuildingType::Charburner)
        error = _("No space for a charcoal pile in range");
    else
        return;

    SendPostMessage(
      player, std::make_unique<PostMsgWithBuilding>(GetEvMgr().GetCurrentGF(), error, PostCategory::Economy, *this));
    world->GetNotifications().publish(BuildingNote(BuildingNote::NoRessources, player, GetPos(), GetBuildingType()));

    if(GAMECLIENT.GetPlayerId() == player && world->GetGGS().isEnabled(AddonId::DEMOLISH_BLD_WO_RES))
    {
        GAMECLIENT.DestroyBuilding(GetPos());
    }
}

void nobUsual::StartNotWorking(const bool flagFull)
{
    SetWorkMode(GetNotWorkingMode(flagFull));
}

void nobUsual::StopNotWorking()
{
    SetWorkMode(WorkTimeMeasure::Mode::Working);
}

void nobUsual::BeginMeasuredStep()
{
    StopNotWorking();
    workMeasure_.BeginStep(GetEvMgr().GetCurrentGF());
}

void nobUsual::FailMeasuredStep(const WorkTimeMeasure::Failure reason)
{
    workMeasure_.FailStep(reason, GetEvMgr().GetCurrentGF());
}

void nobUsual::CountTrip()
{
    workMeasure_.CountTrip(GetEvMgr().GetCurrentGF());
}

WorkTimeMeasure::Mode nobUsual::GetNotWorkingMode(const bool flagFull) const
{
    // Angehalten (vom Spieler oder der Gesamtverteilung): Es soll nicht arbeiten, das zählt nicht zur Soll-Arbeitszeit
    if(IsProductionStopped())
        return WorkTimeMeasure::Mode::Off;
    // Er ist zu Hause oder auf dem Weg dorthin oder zurück (T107 „Pendeln“)
    if(worker && worker->GetState() == nofBuildingWorker::State::OnBreak)
        return WorkTimeMeasure::Mode::OnBreak;
    // Eine volle Fahne hält es auf, auch wenn zugleich Eingänge fehlen (es hält eine fertige Ware in der Hand)
    if(flagFull)
        return WorkTimeMeasure::Mode::FlagFull;
    // Was fehlt, holt gerade jemand
    if(porters_.GetCraftsman() || IsMissingOnTheWay())
        return WorkTimeMeasure::Mode::Fetching;
    // Die Waren für einen Arbeitsschritt fehlen (auch eine Plantage ohne Saatgut, die nichts zu ernten findet)
    if(!inputs_.empty() && !WaresAvailable())
        return WorkTimeMeasure::Mode::WaitingForInputs;
    return WorkTimeMeasure::Mode::WaitingOther;
}

bool nobUsual::IsWorkStepRunning() const
{
    return workMeasure_.GetMode() == WorkTimeMeasure::Mode::Working
           || workMeasure_.GetMode() == WorkTimeMeasure::Mode::WorkingInVain;
}

void nobUsual::RefreshWorkMode()
{
    if(workerSinceGF_ == NO_GF || !worker)
    {
        SetWorkMode(WorkTimeMeasure::Mode::Off);
        return;
    }
    // Ein Arbeitsschritt läuft: Er wird zu Ende gebracht, auch wenn das Gebäude inzwischen angehalten wurde
    if(IsWorkStepRunning())
        return;
    const bool flagFull = worker->GetState() == nofBuildingWorker::State::WaitForWareSpace;
    SetWorkMode(GetNotWorkingMode(flagFull));
}

void nobUsual::CountWare(const WorkTimeMeasure::WareFlow flow, const GoodType good)
{
    workMeasure_.AddWare(flow, good, GetEvMgr().GetCurrentGF());
}

std::vector<std::pair<GoodType, unsigned>> nobUsual::GetRecentWares(const WorkTimeMeasure::WareFlow flow,
                                                                    const unsigned since) const
{
    return workMeasure_.GetWares(flow, GetEvMgr().GetCurrentGF(), since);
}

WorkTimeMeasure::Totals nobUsual::GetWorkTotals(const unsigned since) const
{
    return workMeasure_.Get(GetEvMgr().GetCurrentGF(), since);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Zivilisationsmodus: Die Leute des Gebäudes holen seine Waren (T84 „Transport und Träger“)

void nobUsual::SetWorkMode(const WorkTimeMeasure::Mode mode)
{
    const unsigned gf = GetEvMgr().GetCurrentGF();
    const bool wasFetching = workMeasure_.GetMode() == WorkTimeMeasure::Mode::Fetching;
    const bool isFetching = mode == WorkTimeMeasure::Mode::Fetching;
    if(wasFetching && !isFetching)
        lossGFs_ += gf - fetchSince_;
    if(isFetching && !wasFetching)
        fetchSince_ = gf;
    workMeasure_.SetMode(mode, gf);
}

unsigned nobUsual::GetFetchLoss() const
{
    const unsigned gf = GetEvMgr().GetCurrentGF();
    unsigned result = lossGFs_;
    if(workMeasure_.GetMode() == WorkTimeMeasure::Mode::Fetching)
        result += gf - fetchSince_;
    const unsigned length = gf - lossSince_;
    return length <= FETCH_LOSS_GFS ? result :
                                      static_cast<unsigned>(static_cast<uint64_t>(result) * FETCH_LOSS_GFS / length);
}

void nobUsual::ResetFetchLoss()
{
    lossSince_ = fetchSince_ = GetEvMgr().GetCurrentGF();
    lossGFs_ = 0;
}

unsigned nobUsual::AddHelp(const unsigned speed)
{
    if(porters_.GetNumHired() == 0)
    {
        averageHelp_ = 0;
        return speed;
    }
    const unsigned help = porters_.GetNumFree() * civ::getActiveContent().GetTransport().helpSpeed;
    averageHelp_ = (averageHelp_ * 7u + help * 16u) / 8u;
    return speed + help;
}

nofPorter* nobUsual::FindStarting(const noRoadNode* location, const int input, const GoodType good) const
{
    const bool isHeld = heldForFuel_ > 0 && orderingFuel_ < 0 && !orderingGear_ && input >= 0
                        && !IsInputMissing(static_cast<unsigned>(input));
    nofPorter* result = nullptr;
    const auto check = [&](nofPorter* porter) {
        if(!porter || porter->GetState() != nofPorter::State::Starting || porter->GetPlanned().empty()
           || !porter->CanTake(good, orderingGear_, isHeld ? heldForFuel_ : 0u))
            return;
        if(!result || (location && porter->GetPlanned().front()->GetLocation() == location))
            result = porter;
    };
    for(nofPorter* porter : porters_.GetPorters())
        check(porter);
    check(porters_.GetCraftsman());
    return result;
}

bool nobUsual::IsInputMissing(const unsigned input) const
{
    const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[input];
    if(slot.breeding)
        return GetBreedingInput() == input && GetNumBreedersToCatch() > 0;
    const unsigned numRecipes = GetNumRecipes();
    const bool hasWares = WaresAvailable();
    // Für deutlich besseres Saatgut lohnt sich der Weg
    if(IsBetterSeedMissing(input))
        return IsInputNeeded(input) && IsInputAvailable(input);
    // Sonst pflanzt eine Plantage mit irgendeinem Saatgut dieses, statt loszugehen
    if((hasWares && (numRecipes == 1u || IsSharedSeedInput(input))) || !IsInputNeeded(input) || AreMissingWaresComing())
        return false;
    const std::vector<GoodType> tools = GetToolsInUse();
    const auto isMissingFor = [&](const unsigned i, const unsigned recipe) {
        const InputSlot& other = BLD_WORK_DESC[bldType_].inputs[i];
        return other.IsUsedBy(recipe) && !other.fertilizer && !CalcCoversStep(i, tools, recipe, true);
    };
    if(numRecipes == 1u)
        return isMissingFor(input, 0);
    // Mehrere Gruppen: Er holt für die beste, deren fehlende Waren es gerade gibt. Sind die Waren der besten schon da,
    // geht er nicht für eine schlechtere
    const std::vector<unsigned> order = IsSharedSeedInput(input) ?
                                          civ::getSowingOrder(*world, *this, civ::RecipeInputs::Any) :
                                          civ::getRecipeOrder(*world, *this, civ::RecipeInputs::Any);
    for(const unsigned recipe : order)
    {
        bool isAnyMissing = false, isAvailable = true;
        for(unsigned i = 0; i < inputs_.size() && isAvailable; ++i)
        {
            if(!isMissingFor(i, recipe))
                continue;
            isAnyMissing = true;
            isAvailable = IsInputAvailable(i);
        }
        if(!isAvailable)
            continue;
        return isAnyMissing && isMissingFor(input, recipe);
    }
    // Keine Gruppe kann bald arbeiten: Er holt schon, was es gibt
    return !hasWares && helpers::contains_if(order, [&](const unsigned recipe) { return isMissingFor(input, recipe); });
}

bool nobUsual::IsInputAvailable(const unsigned input) const
{
    const GamePlayer& owner = world->GetPlayer(player);
    const std::vector<GoodType>& wares = BLD_WORK_DESC[bldType_].inputs[input].wares;
    return helpers::contains_if(wares, [&](const GoodType good) {
        return good != GoodType::Nothing
               && ((helpers::contains_if(owner.GetBuildingRegister().GetStorehouses(),
                                         [good](const nobBaseWarehouse* wh) { return wh->GetNumRealWares(good) > 0; })
                    && owner.MayTakeFromWarehouses(good, *this))
                   || helpers::contains_if(owner.GetWares(), [good](const Ware* ware) {
                          return ware->type == good && ware->IsLostWare() && ware->IsWaitingAtFlag();
                      }));
    });
}

bool nobUsual::IsMissingOnTheWay() const
{
    if(!civ::usesPorters(*world))
        return false;
    // Ohne Werkzeug steht die Arbeit still
    if(!toolSlots_.empty() && GetWorkSpeed() == 0)
        return helpers::contains_if(
          toolSlots_, [](const ToolSlot& slot) { return slot.tool == GoodType::Nothing && slot.ordered; });
    return AreMissingWaresComing();
}

bool nobUsual::AreMissingWaresComing() const
{
    if(inputs_.empty() || WaresAvailable())
        return false;
    const std::vector<GoodType> tools = GetToolsInUse();
    const unsigned numRecipes = GetNumRecipes();
    for(unsigned r = 0; r < numRecipes; ++r)
    {
        if(numRecipes > 1u && !civ::isRecipeWanted(*world, *this, r))
            continue;
        bool allComing = true;
        for(unsigned i = 0; i < inputs_.size() && allComing; ++i)
        {
            const InputSlot& slot = BLD_WORK_DESC[bldType_].inputs[i];
            allComing = !slot.IsUsedBy(r) || slot.fertilizer || CalcCoversStep(i, tools, r, true);
        }
        if(allComing)
            return true;
    }
    return false;
}

bool nobUsual::CanWorkerFetch(const int input, const int toolSlot, const GoodType good) const
{
    // Für ein Transportmittel allein geht er nicht los, er nimmt es nur mit, wenn er ohnehin hingeht
    if(!worker || isFillingTrip_ || porters_.GetCraftsman() || workerFetches_ == WorkerFetches::Nothing || orderingGear_
       || worker->GetState() != nofBuildingWorker::State::WaitingForWaresOrProductionStopped)
        return false;
    // Zu schwer, auch mit dem besten Transportmittel, das gerade im Gebäude ist?
    const civ::Content& content = civ::getActiveContent();
    if(!content.IsWalking(good)
       && content.GetVolume(good) > content.GetTransport().capacity + porters_.GetBestFreeGear())
        return false;
    // Für Treibstoff nur, wenn ohne das Werkzeug, das ihn braucht, die Arbeit stillsteht, oder wenn ohne Futter oder
    // Wagen alle Zugtiere im Stall stehen
    if(orderingFuel_ >= 0)
    {
        const auto kind = static_cast<unsigned>(orderingFuel_);
        return IsFuelLow(kind) && (GetWorkSpeed() == 0 || NeedsFuelForGear(kind));
    }
    if(toolSlot >= 0)
        return toolSlots_[static_cast<unsigned>(toolSlot)].tool == GoodType::Nothing;
    if(input >= 0)
    {
        return workerFetches_ == WorkerFetches::Everything
               || (workerFetches_ == WorkerFetches::NextStep && IsInputMissing(static_cast<unsigned>(input)));
    }
    return IsLibrary();
}

unsigned nobUsual::GetStepGFs() const
{
    const civ::WorkTimes times = civ::getActiveContent().GetWorkTimes(bldType_);
    const unsigned speed = GetWorkSpeed();
    return (times.work + times.wait + times.waitAfter) * 100u / (speed > 0 ? speed : 100u);
}

bool nobUsual::IsWorthATrip(const int input, const int toolSlot, const GoodType good) const
{
    if(toolSlot >= 0)
    {
        const ToolSlot& slot = toolSlots_[static_cast<unsigned>(toolSlot)];
        const unsigned longestTrip =
          civ::getActiveContent().GetTransport().maxDistance * GFS_PER_NODE_OF_TRIP + EXTRA_TRIP_GFS;
        return slot.tool == GoodType::Nothing || slot.stepsLeft * GetStepGFs() <= longestTrip;
    }
    if(input < 0 || BLD_WORK_DESC[bldType_].inputs[static_cast<unsigned>(input)].breeding)
        return true;
    UpdateTripCheck();
    return helpers::contains(tripCheck_.worthwhile, std::make_pair(static_cast<unsigned>(input), good));
}

void nobUsual::UpdateTripCheck() const
{
    // Es gilt, bis sich der Vorrat ändert, höchstens für diesen GF
    const unsigned gf = GetEvMgr().GetCurrentGF();
    unsigned stock = 1;
    for(unsigned i = 0; i < inputs_.size(); ++i)
        stock = stock * 31u + GetNumStoredAndOrdered(i);
    if(tripCheck_.gf == gf && tripCheck_.stock == stock)
        return;
    tripCheck_ = {gf, stock, {}};
    const nofPorter* porter = porters_.FindFree();
    if(!porter || inputs_.empty())
        return;

    // Was bekäme das Gebäude jetzt?
    struct Candidate
    {
        unsigned input;
        GoodType good;
        unsigned pieces;
    };
    const civ::Content& content = civ::getActiveContent();
    GamePlayer& owner = world->GetPlayer(player);
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    std::vector<Candidate> candidates;
    std::vector<unsigned> space(slots.size(), 0u);
    std::vector<GoodType> goods;
    const unsigned capacity = porter->GetMaxCapacity();
    // Ein Tier am Strick führt er allein, es füllt seine Ladung
    const auto getSize = [&](const GoodType good) {
        return content.IsWalking(good) ? capacity : content.GetVolume(good);
    };
    unsigned volume = 0, smallest = capacity;
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        if(slots[i].breeding || !HasSpaceInInput(i) || !IsInputNeeded(i))
            continue;
        space[i] = IsSharedSeedInput(i) ? GetNumMissingSeeds() : slots[i].storage - GetNumStoredAndOrdered(i);
        const bool isManaged = !civ::ordersItself(*world, *this, i);
        unsigned biggest = 0;
        for(const GoodType good : slots[i].wares)
        {
            if(good == GoodType::Nothing || !AcceptsWare(i, good) || !porter->CanTake(good))
                continue;
            const unsigned pieces =
              isManaged ?
                std::min(space[i], owner.GetWareDistribution().GetInputs().CountAvailable(*world, *this, i, good)) :
                space[i];
            if(pieces == 0)
                continue;
            candidates.push_back({i, good, pieces});
            biggest = std::max(biggest, getSize(good));
            smallest = std::min(smallest, getSize(good));
            if(!helpers::contains(goods, good))
                goods.push_back(good);
        }
        volume += biggest * space[i];
    }
    if(candidates.empty())
        return;
    const unsigned stepGFs = GetStepGFs();
    // So lange reicht der Vorrat des Eingangs, ohne den laufenden Arbeitsschritt
    const auto getStockGFs = [&](const unsigned input) { return GetStepsInStock(input) / 100u * stepGFs; };
    const unsigned longestTrip = content.GetTransport().maxDistance * GFS_PER_NODE_OF_TRIP + EXTRA_TRIP_GFS;
    if(volume + smallest <= capacity && !helpers::contains_if(candidates, [&](const Candidate& candidate) {
           return !slots[candidate.input].fertilizer && getStockGFs(candidate.input) <= longestTrip;
       }))
        return;

    const auto sources = civ::Haulage::FindSources(owner, goods, *this);
    const auto getSource = [&sources](const GoodType good) -> const civ::Haulage::NearestSource* {
        const auto it = helpers::find_if(sources, [good](const auto& source) { return source.good == good; });
        return it == sources.end() ? nullptr : &*it;
    };
    // Welche Eingänge sind leer, bevor jemand zurück ist?
    std::vector<bool> isRunningOut(slots.size(), false);
    for(const Candidate& candidate : candidates)
    {
        const civ::Haulage::NearestSource* source = getSource(candidate.good);
        if(source && !slots[candidate.input].fertilizer
           && getStockGFs(candidate.input) <= source->distance * GFS_PER_NODE_OF_TRIP + EXTRA_TRIP_GFS)
            isRunningOut[candidate.input] = true;
    }
    // Wird seine Ladung an dieser Quelle voll? Dann passt danach auch das kleinste Stück nicht mehr hinein
    std::vector<std::pair<const noRoadNode*, bool>> checkedNodes;
    const auto isLoadFull = [&](const noRoadNode* node) {
        const auto it = helpers::find_if(checkedNodes, [node](const auto& entry) { return entry.first == node; });
        if(it != checkedNodes.end())
            return it->second;
        std::vector<unsigned> spaceLeft = space;
        unsigned load = 0, smallestHere = capacity;
        for(const Candidate& candidate : candidates)
        {
            const civ::Haulage::NearestSource* source = getSource(candidate.good);
            if(!source || source->node != node)
                continue;
            const unsigned pieces = std::min({candidate.pieces, source->pieces, spaceLeft[candidate.input]});
            spaceLeft[candidate.input] -= pieces;
            load += pieces * getSize(candidate.good);
            smallestHere = std::min(smallestHere, getSize(candidate.good));
        }
        const bool isFull = load + smallestHere > capacity;
        checkedNodes.emplace_back(node, isFull);
        return isFull;
    };
    for(const Candidate& candidate : candidates)
    {
        // Keine Quelle in Reichweite: Die Bestellung holt die Ware in das Lager beim Gebäude (civ::Haulage::Order)
        const civ::Haulage::NearestSource* source = getSource(candidate.good);
        if(!source || isRunningOut[candidate.input] || isLoadFull(source->node))
            tripCheck_.worthwhile.emplace_back(candidate.input, candidate.good);
    }
}

nofPorter* nobUsual::FindFreePorterFor(const int input, const int toolSlot, const GoodType good) const
{
    nofPorter* porter = porters_.FindFreeFor(good);
    if(!porter || isFillingTrip_)
        return nullptr;
    const bool isWorthIt = orderingGear_      ? true :
                           orderingFuel_ >= 0 ? IsFuelLow(static_cast<unsigned>(orderingFuel_)) :
                                                IsWorthATrip(input, toolSlot, good);
    return isWorthIt ? porter : nullptr;
}

bool nobUsual::HasOwnHandsFor(const int input, const int toolSlot, const GoodType good) const
{
    return FindStarting(nullptr, input, good) || CanWorkerFetch(input, toolSlot, good)
           || FindFreePorterFor(input, toolSlot, good);
}

bool nobUsual::HasHandsFor(const int input, const int toolSlot, const GoodType good) const
{
    return HasOwnHandsFor(input, toolSlot, good) || IsSuppliedByPorters();
}

bool nobUsual::IsSuppliedByPorters() const
{
    GamePlayer& owner = world->GetPlayer(player);
    return owner.GetHaulage().IsSuppliedByPorters(owner, *this);
}

bool nobUsual::HasHandsForInput(const unsigned input) const
{
    return helpers::contains_if(BLD_WORK_DESC[bldType_].inputs[input].wares, [&](const GoodType good) {
        return good != GoodType::Nothing && HasHandsFor(static_cast<int>(input), -1, good);
    });
}

bool nobUsual::HasHandsForOrder(const GoodType good) const
{
    return HasHandsFor(orderingInput_, orderingToolSlot_, good);
}

bool nobUsual::HasOwnHandsForOrder(const GoodType good) const
{
    return HasOwnHandsFor(orderingInput_, orderingToolSlot_, good);
}

const noRoadNode* nobUsual::GetStopOfStartingTrip(const GoodType good) const
{
    if(FindFreePorterFor(orderingInput_, orderingToolSlot_, good)
       || CanWorkerFetch(orderingInput_, orderingToolSlot_, good))
        return nullptr;
    const nofPorter* starting = FindStarting(nullptr, orderingInput_, good);
    return starting ? starting->GetPlanned().front()->GetLocation() : nullptr;
}

nofPorter& nobUsual::ChooseHauler(const noRoadNode& source, const GoodType good)
{
    // Wer schon an denselben Ort geht, nimmt sie mit. Sonst ein freier Träger, dann der Arbeiter selbst
    nofPorter* hauler = FindStarting(&source, orderingInput_, good);
    if(!hauler || hauler->GetPlanned().front()->GetLocation() != &source)
    {
        nofPorter* const starting = hauler;
        hauler = FindFreePorterFor(orderingInput_, orderingToolSlot_, good);
        if(!hauler && CanWorkerFetch(orderingInput_, orderingToolSlot_, good))
        {
            hauler = &world->AddFigure(pos, std::make_unique<nofPorter>(worker->GetJobType(), *this));
            porters_.SetCraftsman(hauler);
            worker->StartFetching();
        }
        if(!hauler)
            hauler = starting;
    }
    RTTR_Assert(hauler);
    return *hauler;
}

unsigned nobUsual::GetNumGearPlaces() const
{
    return civ::getUsefulGear(*world, bldType_).empty() ? 0u : 1u + civ::getNumPorterPlaces(*world, bldType_);
}

std::vector<GoodType> nobUsual::GetUsableGear() const
{
    const civ::Content& content = civ::getActiveContent();
    std::vector<GoodType> result;
    for(const GoodType good : civ::getUsefulGear(*world, bldType_))
    {
        if(porters_.IsReady(GearItem{good})
           || civ::Haulage::HasFuelFor(world->GetPlayer(player), *content.GetTransportGear(good)))
            result.push_back(good);
    }
    return result;
}

std::vector<nobUsual::FuelNeed> nobUsual::GetFuelNeeds() const
{
    /// So viele Waren fasst der Vorrat mindestens
    constexpr unsigned MIN_PLACES = 4;
    const civ::Content& content = civ::getActiveContent();
    std::vector<FuelNeed> result;
    if(content.GetFuelKinds().empty())
        return result;
    /// Hält eine Ware so viele Gänge oder Arbeitsschritte, liegt nur eine davon im Vorrat (ein Wagen hält 8000 Knoten)
    constexpr unsigned LONG_LASTING = 16;
    const auto add = [&](const civ::Fuel& fuel, const unsigned num, const bool isOptional) {
        if(!fuel.IsNeeded())
            return;
        auto it = helpers::find_if(result, [&fuel](const FuelNeed& need) { return need.kind == fuel.kind; });
        if(it == result.end())
        {
            result.push_back({fuel.kind, 0, 0, true});
            it = result.end() - 1;
        }
        it->atOnce = std::max(it->atOnce, fuel.GetParts(num));
        const auto wares = static_cast<unsigned>((it->atOnce + civ::Fuel::WARE_PARTS - 1u) / civ::Fuel::WARE_PARTS);
        const bool isLongLasting = fuel.GetParts(num * LONG_LASTING) <= civ::Fuel::WARE_PARTS;
        it->places = std::max(it->places, isLongLasting ? 1u : std::max(MIN_PLACES, 2u * wares));
        it->isOptional &= isOptional;
    };
    for(const ToolSlot& slot : toolSlots_)
    {
        if(const civ::ToolInfo* info = content.GetTool(slot.tool))
            add(info->fuel, 1, false);
    }
    for(const GearItem& item : porters_.GetAllGear())
    {
        for(const civ::TransportGear::FuelUse& use : content.GetTransportGear(item.ware)->GetFuels())
            add(use.fuel, content.GetLongestTrip(false), use.isOptional);
    }
    return result;
}

unsigned nobUsual::GetNumMissingFuel(const FuelNeed& need) const
{
    const FuelStore& store = porters_.GetFuel();
    // Bei nur einem Platz zählt ein Rest nicht, der nicht mehr für einen Gang reicht: Mit einem fast kaputten Wagen
    // fährt niemand mehr los, ein neuer muss her
    const unsigned have = need.places == 1u && store.GetParts(need.kind) < need.atOnce ?
                            static_cast<unsigned>(store.GetOrdered(need.kind).size()) :
                            store.GetNumStoredAndOrdered(need.kind);
    return need.places > have ? need.places - have : 0u;
}

bool nobUsual::IsFuelLow(const unsigned kind) const
{
    const FuelStore& store = porters_.GetFuel();
    return store.GetOrdered(kind).empty() && helpers::contains_if(GetFuelNeeds(), [&](const FuelNeed& need) {
               return need.kind == kind && store.GetParts(kind) < need.atOnce;
           });
}

bool nobUsual::NeedsFuelForGear(const unsigned kind) const
{
    if(porters_.GetNumHired() > 0 || porters_.GetBestFreeGear() > 0)
        return false;
    return helpers::contains_if(porters_.GetGear(), [kind](const GearItem& item) {
        return helpers::contains_if(
          civ::getActiveContent().GetTransportGear(item.ware)->GetFuels(),
          [kind](const civ::TransportGear::FuelUse& use) { return use.fuel.kind == kind && !use.isOptional; });
    });
}

void nobUsual::OrderFuel()
{
    if(IsProductionStopped())
        return;
    GamePlayer& owner = world->GetPlayer(player);
    for(const FuelNeed& need : GetFuelNeeds())
    {
        const std::vector<GoodType>& wares = civ::getActiveContent().GetFuelKinds()[need.kind];
        for(unsigned missing = GetNumMissingFuel(need); missing > 0; --missing)
        {
            orderingFuel_ = static_cast<int>(need.kind);
            const bool isOrdered =
              helpers::contains_if(wares, [this](const GoodType good) { return HasHandsForOrder(good); })
              && owner.OrderWare(wares, *this) != nullptr;
            orderingFuel_ = -1;
            if(!isOrdered)
                break;
        }
    }
}

unsigned nobUsual::GetNumMissingGear() const
{
    if(!worker || IsProductionStopped() || civ::getUsefulGear(*world, bldType_).empty())
        return 0;
    return porters_.GetNumMissingGear(1u + porters_.GetNumHired(), GetEvMgr().GetCurrentGF());
}

void nobUsual::CheckIfGearIsMissing()
{
    const std::vector<GoodType> gears = GetUsableGear();
    if(gears.empty())
        return;
    const GamePlayer& owner = world->GetPlayer(player);
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    const auto check = [&](const nofPorter* porter) {
        if(!porter || porter->GetState() != nofPorter::State::Starting || porter->GetPlanned().empty())
            return false;
        // Was gibt es dort noch, wohin er geht?
        // Ein Träger wartet im Haus, bis seine Ladung voll ist (IsWorthATrip). Geht er mit vollen Händen, brächte er
        // mit einem Transportmittel mehr
        const bool wouldWait = !porter->IsCraftsman();
        const noRoadNode* stop = porter->GetPlanned().front()->GetLocation();
        const auto isThere = [&](const GoodType good) {
            if(nobBaseWarehouse::isStorehouseGOT(stop->GetGOT()))
                return static_cast<const nobBaseWarehouse*>(stop)->GetNumRealWares(good) > 0
                       && owner.MayTakeFromWarehouses(good, *this);
            return stop->GetGOT() == GO_Type::Flag
                   && helpers::contains_if(static_cast<const noFlag*>(stop)->GetWares(), [good](const auto& ware) {
                          return ware->type == good && ware->IsLostWare();
                      });
        };
        for(unsigned i = 0; i < slots.size(); ++i)
        {
            if(slots[i].breeding || (!wouldWait && !HasSpaceInInput(i)) || !IsInputNeeded(i))
                continue;
            if(helpers::contains_if(slots[i].wares, [&](const GoodType good) {
                   return good != GoodType::Nothing && porter->LacksGearFor(good, gears) && isThere(good);
               }))
                return true;
        }
        return false;
    };
    if(helpers::contains_if(porters_.GetPorters(), check) || check(porters_.GetCraftsman()))
        porters_.GearWasMissing(GetEvMgr().GetCurrentGF());
}

void nobUsual::OrderGear()
{
    GamePlayer& owner = world->GetPlayer(player);
    for(unsigned missing = GetNumMissingGear(); missing > 0; --missing)
    {
        // Das liebste zuerst, sonst eins der anderen nützlichen
        orderingGear_ = true;
        const bool isOrdered = helpers::contains_if(GetUsableGear(), [&](const GoodType good) {
            return HasHandsForOrder(good) && owner.OrderWare(good, *this) != nullptr;
        });
        orderingGear_ = false;
        if(!isOrdered)
            return;
    }
}

void nobUsual::OrderAll()
{
    if(!worker || IsProductionStopped())
        return;
    if(IsLibrary())
    {
        const std::vector<GoodType>& media = civ::getActiveContent().GetKnowledgeMedia();
        while(helpers::contains_if(media, [this](const GoodType medium) { return HasHandsFor(-1, -1, medium); }))
        {
            const unsigned before = GetNumOrderedLibraryMedia();
            OrderLibraryMedium();
            if(GetNumOrderedLibraryMedia() == before)
                break;
        }
        return;
    }
    OrderTools();
    OrderFuel();
    if(BLD_WORK_DESC[bldType_].inputs.empty())
        return;
    OrderGear();
    // Ohne Futter bleibt der Esel im Stall, ohne Treibstoff wirkt ein Werkzeug nicht: Wer für den nächsten
    // Arbeitsschritt losgeht, bringt zuerst davon etwas mit und füllt den Rest seiner Ladung mit Vorrat
    const civ::Content& content = civ::getActiveContent();
    for(const FuelNeed& need : GetFuelNeeds())
    {
        if(!IsFuelLow(need.kind))
            continue;
        for(const GoodType good : content.GetFuelKinds()[need.kind])
            heldForFuel_ = std::max(heldForFuel_, content.GetVolume(good));
    }
    if(heldForFuel_ > 0)
    {
        OrderInputs();
        heldForFuel_ = 0;
        OrderFuel();
    }
    OrderInputs();
    // Fehlt dem, der jetzt losgeht, ein Transportmittel, bringt er es mit. Darin passt auf dem Heimweg gleich mehr
    CheckIfGearIsMissing();
    const std::size_t numGear = porters_.GetOrderedGear().size();
    OrderGear();
    if(porters_.GetOrderedGear().size() > numGear)
        OrderInputs();
    // Was sonst noch mitkann
    OrderFuel();
    OrderOwnInputs(true);
}

void nobUsual::OrderInputs()
{
    OrderOwnInputs(false);
    if(civ::isDistributionActive(*world))
    {
        GamePlayer& owner = world->GetPlayer(player);
        owner.GetWareDistribution().GetInputs().DeliverTo(owner, *this);
    }
}

void nobUsual::OrderOwnInputs(const bool optional)
{
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    std::vector<bool> refused(slots.size(), false);
    while(true)
    {
        int best = -1;
        unsigned lowest = 0;
        for(unsigned i = 0; i < slots.size(); ++i)
        {
            if(refused[i] || (slots[i].fertilizer || slots[i].surplusOnly) != optional || slots[i].breeding
               || !civ::ordersItself(*world, *this, i) || !HasSpaceInInput(i) || !IsInputNeeded(i))
                continue;
            const unsigned steps = GetStepsInStock(i);
            if((best < 0 || steps < lowest) && HasHandsForInput(i))
            {
                best = static_cast<int>(i);
                lowest = steps;
            }
        }
        if(best < 0)
            return;
        const auto input = static_cast<unsigned>(best);
        if(!(IsSharedSeedInput(input) ? OrderSeed() : OrderInput(input)))
            refused[input] = true;
    }
}

void nobUsual::FillTrip()
{
    // Nur wer schon losgeht, nimmt etwas mit, sonst geht niemand
    isFillingTrip_ = true;
    OrderAll();
    isFillingTrip_ = false;
}

void nobUsual::FetchForNextStep(const WorkerFetches workerFetches)
{
    if(!civ::usesPorters(*world))
        return;
    workerFetches_ = workerFetches;
    OrderAll();
    workerFetches_ = WorkerFetches::NextStep;
}

void nobUsual::PorterReady()
{
    OrderAll();
}

void nobUsual::PorterArrived()
{
    ResetFetchLoss();
    PorterReady();
}

void nobUsual::CraftsmanBack()
{
    porters_.SetCraftsman(nullptr);
    RTTR_Assert(worker);
    worker->BackFromFetching();
}

void nobUsual::CraftsmanLost()
{
    porters_.SetCraftsman(nullptr);
    nofBuildingWorker* const oldWorker = worker;
    WorkerLost();
    if(oldWorker)
        oldWorker->VanishWhileFetching();
}

int nobUsual::FindOwnSeedInput(const GoodType good) const
{
    const civ::LuaWork* work = civ::getActiveContent().GetLuaWork(bldType_);
    if(!civ::usesPorters(*world) || !work || !work->IsPlanter() || !civ::isDistributionActive(*world))
        return -1;
    const std::vector<InputSlot>& slots = BLD_WORK_DESC[bldType_].inputs;
    const civ::BuildingProducts& products = civ::getBuildingProducts(*world, bldType_);
    for(unsigned i = 0; i < slots.size(); ++i)
    {
        if(!helpers::contains(slots[i].wares, good) || !HasSpaceInInput(i) || !IsInputNeeded(i))
            continue;
        for(unsigned r = 0; r < GetNumRecipes(); ++r)
        {
            if(slots[i].IsUsedBy(r) && products.IsOwnSeed(r, good))
                return static_cast<int>(i);
        }
    }
    return -1;
}

bool nobUsual::KeepOwnSeed(const GoodType good)
{
    const int input = FindOwnSeedInput(good);
    if(input < 0)
        return false;
    const std::vector<GoodType>& wares = BLD_WORK_DESC[bldType_].inputs[static_cast<unsigned>(input)].wares;
    ++inputs_[static_cast<unsigned>(input)]
        .counts[static_cast<unsigned>(std::find(wares.begin(), wares.end(), good) - wares.begin())];
    return true;
}

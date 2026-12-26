// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gameData/JobConsts.h"
#include "civ/Content.h"
#include "mygettext/mygettext.h"
#include "gameData/NationConsts.h"
#include <algorithm>

namespace {
struct FullJobData
{
    JobConst data;
    JobSpriteData spriteData;
    const char* name;
};

const std::array<FullJobData, NUM_BUILTIN_JOBS> fullJobData = {{
  // Start data
  {{GoodType::Nothing, 385, 400, 5}, {false, 0}, gettext_noop("Helper")},
  {{GoodType::Axe, 148, 989, 5}, {false, 5}, gettext_noop("Woodchopper")},
  {{GoodType::RodAndLine, 729, 625, 5}, {false, 12}, gettext_noop("Fisher")},
  {{GoodType::Shovel, 66, 704, 5}, {false, 8}, gettext_noop("Tree planter")},
  {{GoodType::Saw, 479, 600, 5}, {false, 6}, gettext_noop("Carpenter")},
  {{GoodType::PickAxe, 129, 925, 5}, {false, 7}, gettext_noop("Stonemason")},
  {{GoodType::Bow, 0, 900, 5}, {false, 20}, gettext_noop("Huntsman")},
  {{GoodType::Scythe, 117, 906, 5}, {false, 13}, gettext_noop("Farmer")},
  {{GoodType::Nothing, 470, 595, 5}, {true, 16}, gettext_noop("Miller")},
  {{GoodType::Rollingpin, 470, 600, 5}, {true, 17}, gettext_noop("Baker")},
  {{GoodType::Cleaver, 478, 600, 5}, {false, 15}, gettext_noop("Butcher")},
  {{GoodType::PickAxe, 583, 558, 5}, {false, 10}, gettext_noop("Miner")},
  {{GoodType::Nothing, 530, 500, 5}, {true, 3}, gettext_noop("Brewer")},
  {{GoodType::Nothing, 390, 660, 5}, {false, 14}, gettext_noop("Pig breeder")},
  {{GoodType::Nothing, 370, 678, 205}, {false, 24}, gettext_noop("Donkey breeder")},
  {{GoodType::Crucible, 950, 360, 5}, {false, 11}, gettext_noop("Iron founder")},
  {{GoodType::Crucible, 1050, 370, 5}, {false, 9}, gettext_noop("Minter")},
  {{GoodType::Tongs, 850, 500, 5}, {false, 18}, gettext_noop("Metalworker")},
  {{GoodType::Hammer, 940, 570, 5}, {true, 4}, gettext_noop("Armorer")},
  {{GoodType::Hammer, 0, 0, 5}, {false, 23}, gettext_noop("Builder")},
  {{GoodType::Shovel, 130, 0, 5}, {false, 22}, gettext_noop("Planer")},
  {{}, {false, -30}, gettext_noop("Private")},
  {{}, {false, -31}, gettext_noop("Private first class")},
  {{}, {false, -32}, gettext_noop("Sergeant")},
  {{}, {false, -33}, gettext_noop("Officer")},
  {{}, {false, -34}, gettext_noop("General")},
  {{GoodType::Hammer, 0, 0, 0}, {false, 26}, gettext_noop("Geologist")},
  {{GoodType::Hammer, 1250, 100, 5},
   {false, 25},
   gettext_noop("Shipwright")}, // Todo: Timing wenn Schiffe bauen möglich
  {{GoodType::Bow, 0, 0, 0}, {false, -35}, gettext_noop("Scout")},
  {{}, {false, 37}, gettext_noop("Pack donkey")},
  {{}, {false, 37}, gettext_noop("Boat carrier")},
  {{GoodType::Shovel, 117, 806, 5}, {false, 37}, gettext_noop("Charburner")},
  {{GoodType::Shovel, 117, 906, 5}, {false, 37}, gettext_noop("Winegrower")},
  {{GoodType::Nothing, 470, 595, 5}, {false, 37}, gettext_noop("Vintner")},
  {{GoodType::Crucible, 470, 595, 5}, {false, 37}, gettext_noop("Temple Servant")},
  {{GoodType::Cleaver, 470, 695, 5}, {false, 37}, gettext_noop("Skinner")},
  {{GoodType::Saw, 470, 495, 5}, {false, 37}, gettext_noop("Tanner")},
  {{GoodType::Tongs, 470, 695, 5}, {false, 37}, gettext_noop("Leatherworker")},
  {{GoodType::Nothing, 0, 0, 0}, {false, 0}, gettext_noop("Porter")},

  // End data
}};

const std::array<std::string, NUM_BUILTIN_JOBS> builtinJobNames = []() {
    std::array<std::string, NUM_BUILTIN_JOBS> result;
    for(unsigned i = 0; i < NUM_BUILTIN_JOBS; ++i)
        result[i] = fullJobData[i].name;
    return result;
}();
} // namespace

const JobNamesTable JOB_NAMES{};
const JobConstsTable JOB_CONSTS{};
const JobSpriteConstsTable JOB_SPRITE_CONSTS{};

const std::string& JobNamesTable::operator[](Job job) const
{
    static const std::string empty;
    if(!isCustomJob(job))
    {
        // Name set in lua (rttr:SetBuilding, worker = { title = ... })
        const std::string& title = civ::getActiveContent().GetBuiltinJobTitle(job);
        return title.empty() ? builtinJobNames[static_cast<unsigned>(job)] : title;
    }
    const civ::CustomWorker* worker = civ::getActiveContent().GetWorker(job);
    return worker ? worker->title : empty;
}

JobConst JobConstsTable::operator[](Job job) const
{
    if(!isCustomJob(job))
        return fullJobData[static_cast<unsigned>(job)].data;
    const civ::Content& content = civ::getActiveContent();
    const civ::CustomWorker* worker = content.GetWorker(job);
    if(!worker)
        return JobConst{std::nullopt, 0, 0, 0}; // Unused: Can't be recruited
    const civ::CustomBuilding* building = content.GetBuilding(getCustomBuilding(getCustomJobIdx(job)));
    RTTR_Assert(building);
    const auto toShort = [](unsigned gfs) { return static_cast<unsigned short>(std::min(gfs, 65535u)); };
    // Recruited from a helper without a tool
    const civ::WorkTimes times = content.GetWorkTimes(getCustomBuilding(getCustomJobIdx(job)));
    return JobConst{GoodType::Nothing, toShort(times.work), toShort(times.wait), toShort(times.waitAfter)};
}

const JobSpriteData& JobSpriteConstsTable::operator[](Job job) const
{
    return fullJobData[static_cast<unsigned>(civ::getLook(job))].spriteData;
}

unsigned short JobSpriteData::getBobId(Nation nation) const
{
    constexpr unsigned numNationSpecificJobs = 6;
    constexpr unsigned firstNationSpecificJobBobId = 30;
    constexpr unsigned lastS2JobBobId = 92;
    // First Job.BOB id for nation specific job images (links) for new nations
    constexpr unsigned newNationSpecificOffset = lastS2JobBobId - firstNationSpecificJobBobId + 1;

    if(jobBobId >= 0)
        return static_cast<unsigned short>(jobBobId);
    auto id = static_cast<unsigned short>(-jobBobId);
    if(rttr::enum_cast(nation) < NUM_NATIVE_NATIONS)
        id += NATION_RTTR_TO_S2[nation] * numNationSpecificJobs;
    else
        id += newNationSpecificOffset + (rttr::enum_cast(nation) - NUM_NATIVE_NATIONS) * numNationSpecificJobs;
    return id;
}

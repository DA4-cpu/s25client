// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWareDistribution.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "civ/Content.h"
#include "civ/EconomyForecast.h"
#include "civ/WareDistribution.h"
#include "civ/WareValues.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTextDeepening.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwHelp.h"
#include "network/GameClient.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/ToolConsts.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <map>
#include <sstream>
#include <utility>

namespace {
constexpr unsigned ROWS_PER_PAGE = 12;
constexpr unsigned ROW_HEIGHT = 28;
constexpr unsigned FIRST_ROW_Y = 56;
/// Control ids: per line of the page ROW_IDS ids
constexpr unsigned ROW_BASE = 100;
constexpr unsigned ROW_IDS = 10;
enum RowCtrl : unsigned
{
    NameText,
    WorthText,
    ValueBar,
    ValueMode,
    OrdersText,
    OrderPlus,
    OrderMinus,
    PauseMode
};
enum WindowCtrl : unsigned
{
    ModeButton = 1,
    HelpButton,
    PageText,
    PrevPage,
    NextPage,
    HeaderText
};
unsigned rowId(const unsigned line, const RowCtrl ctrl)
{
    return ROW_BASE + line * ROW_IDS + ctrl;
}

std::string wareTitle(const GoodType good)
{
    return _(WARE_NAMES[good]);
}

/// Worth in minutes of work with one decimal, e.g. "5.3" (two decimals below 1)
std::string worthText(const civ::Worth worth)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(worth < civ::WORTH_UNIT ? 2 : 1);
    out << static_cast<double>(worth) / civ::WORTH_UNIT;
    return out.str();
}

/// Heading of a ware: its tool kind, otherwise its kind (lua), otherwise "Other"
std::string headingOf(const GoodType good)
{
    if(const auto kind = civ::getToolKindOf(good))
        return _(WARE_NAMES[TOOL_TO_GOOD[*kind]]);
    const civ::Content& content = civ::getActiveContent();
    const std::vector<std::string>& tags = content.GetTags(good);
    const std::vector<std::string>& properties = content.GetProperties(good);
    for(unsigned i = 1; i < tags.size(); ++i)
    {
        if(!helpers::contains(properties, tags[i]))
            return tags[i];
    }
    return _("Other");
}
} // namespace

iwWareDistribution::iwWareDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    : IngameWindow(CGI_TOOLS, IngameWindow::posLastOrCenter, Extent(590, FIRST_ROW_Y + ROWS_PER_PAGE * ROW_HEIGHT + 60),
                   _("Ware distribution"), LOADER.GetImageN("io", 5)),
      gwv(gwv), gcFactory(gcFactory), isReplay_(GAMECLIENT.IsReplayModeOn())
{
    // Bauplätze, Arbeiter und Soldaten auf derselben Wertskala wie die Waren
    rows_.push_back({true, _("Land and people"), GoodType::Nothing});
    for(const auto& [title, special] :
        {std::make_pair(_("Building place, small"), Row::Special::PlaceSmall),
         std::make_pair(_("Building place, medium"), Row::Special::PlaceMedium),
         std::make_pair(_("Building place, large"), Row::Special::PlaceLarge),
         std::make_pair(_("Building place, mine"), Row::Special::PlaceMine),
         std::make_pair(_("Worker"), Row::Special::Worker), std::make_pair(_("Soldier"), Row::Special::Soldier)})
        rows_.push_back({false, title, GoodType::Nothing, special});
    // Every ware a building of the game data makes, under headings
    std::map<std::string, std::vector<GoodType>> byHeading;
    std::vector<GoodType> seen;
    for(const auto bld : helpers::enumRange<BuildingType>())
    {
        if(!BuildingProperties::IsUsual(bld))
            continue;
        for(const GoodType good : civ::getBuildingProducts(gwv.GetWorld(), bld).products)
        {
            if(!civ::isInDistribution(good) || helpers::contains(seen, good))
                continue;
            seen.push_back(good);
            byHeading[headingOf(good)].push_back(good);
        }
    }
    for(auto& [heading, wares] : byHeading)
    {
        rows_.push_back({true, heading, GoodType::Nothing});
        std::sort(wares.begin(), wares.end(),
                  [](const GoodType lhs, const GoodType rhs) { return wareTitle(lhs) < wareTitle(rhs); });
        for(const GoodType good : wares)
            rows_.push_back({false, wareTitle(good), good});
    }

    AddTextButton(ModeButton, DrawPoint(20, 24), Extent(260, 22), TextureColor::Grey, "", NormalFont,
                  _("Values from the forecast or from the number of wares (stock + on the way - requested)"));
    AddText(HeaderText, DrawPoint(300, 28), _("Worth / Value / Ordered / Stop"), COLOR_YELLOW, FontStyle::LEFT,
            NormalFont);
    for(unsigned line = 0; line < ROWS_PER_PAGE; ++line)
    {
        const unsigned y = FIRST_ROW_Y + line * ROW_HEIGHT;
        AddText(rowId(line, NameText), DrawPoint(20, y + 6), "", COLOR_YELLOW, FontStyle::LEFT, NormalFont);
        AddText(rowId(line, WorthText), DrawPoint(212, y + 6), "", COLOR_YELLOW, FontStyle::RIGHT, NormalFont);
        ctrlProgress* bar = AddProgress(rowId(line, ValueBar), DrawPoint(220, y), Extent(170, 24), TextureColor::Grey,
                                        139, 138, civ::DISTRIBUTION_SHOWN, _("Value (move it: manual)"));
        if(isReplay_)
            bar->ActivateControls(false);
        AddTextButton(rowId(line, ValueMode), DrawPoint(394, y + 1), Extent(28, 22), TextureColor::Grey, "", NormalFont,
                      _("Value automatic (A) or manual (M)"));
        auto* orders = static_cast<ctrlTextDeepening*>(AddTextDeepening(rowId(line, OrdersText), DrawPoint(426, y + 3),
                                                                        Extent(34, 18), TextureColor::Grey, "",
                                                                        NormalFont, COLOR_YELLOW));
        static_cast<void>(orders);
        AddImageButton(rowId(line, OrderPlus), DrawPoint(461, y - 1), Extent(20, 13), TextureColor::Grey,
                       LOADER.GetImageN("io", 33), "+1");
        AddImageButton(rowId(line, OrderMinus), DrawPoint(461, y + 12), Extent(20, 13), TextureColor::Grey,
                       LOADER.GetImageN("io", 34), "-1");
        AddTextButton(rowId(line, PauseMode), DrawPoint(484, y + 1), Extent(90, 22), TextureColor::Grey, "", NormalFont,
                      _("Stop: automatic when there is a surplus, or by the player (running / stopped)"));
    }
    const unsigned bottom = FIRST_ROW_Y + ROWS_PER_PAGE * ROW_HEIGHT + 10;
    AddImageButton(HelpButton, DrawPoint(20, bottom), Extent(30, 32), TextureColor::Grey, LOADER.GetImageN("io", 225),
                   _("Help"));
    AddTextButton(PrevPage, DrawPoint(330, bottom + 5), Extent(30, 22), TextureColor::Grey, "<", NormalFont);
    AddText(PageText, DrawPoint(400, bottom + 9), "", COLOR_YELLOW, FontStyle::CENTER, NormalFont);
    AddTextButton(NextPage, DrawPoint(440, bottom + 5), Extent(30, 22), TextureColor::Grey, ">", NormalFont);
    UpdateRows();
}

unsigned iwWareDistribution::GetNumPages() const
{
    return std::max<unsigned>(1u, (static_cast<unsigned>(rows_.size()) + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

GoodType iwWareDistribution::GetWareAt(const unsigned line) const
{
    const unsigned idx = page_ * ROWS_PER_PAGE + line;
    if(idx >= rows_.size() || rows_[idx].heading)
        return GoodType::Nothing;
    return rows_[idx].good;
}

void iwWareDistribution::UpdateRows()
{
    const civ::WareDistribution& distribution = gwv.GetPlayer().GetWareDistribution();
    GetCtrl<ctrlTextButton>(ModeButton)
      ->SetText(distribution.UsesForecast() ? _("Values from: forecast") : _("Values from: number of wares"));
    GetCtrl<ctrlText>(PageText)->SetText(helpers::toString(page_ + 1) + "/" + helpers::toString(GetNumPages()));
    for(unsigned line = 0; line < ROWS_PER_PAGE; ++line)
    {
        const unsigned idx = page_ * ROWS_PER_PAGE + line;
        const bool exists = idx < rows_.size();
        const bool heading = exists && rows_[idx].heading;
        const GoodType good = GetWareAt(line);
        auto* name = GetCtrl<ctrlText>(rowId(line, NameText));
        name->SetVisible(exists);
        if(exists)
        {
            name->SetText(rows_[idx].title);
            name->SetTextColor(heading ? COLOR_WHITE : COLOR_YELLOW);
        }
        for(const RowCtrl ctrl : {ValueBar, ValueMode, OrdersText, OrderPlus, OrderMinus, PauseMode})
            GetCtrl<Window>(rowId(line, ctrl))->SetVisible(good != GoodType::Nothing);
        GetCtrl<ctrlText>(rowId(line, WorthText))->SetVisible(exists && !heading);
        if(exists && rows_[idx].special != Row::Special::None)
            ShowSpecialRow(line, rows_[idx]);
        if(good == GoodType::Nothing)
            continue;
        GetCtrl<ctrlText>(rowId(line, WorthText))->SetText(worthText(distribution.GetWorths().GetWorth(good)));
        const civ::WareSetting& setting = distribution.GetSetting(good);
        const unsigned value = setting.autoValue ?
                                 distribution.GetValue(good) / (civ::DISTRIBUTION_SCALE / civ::DISTRIBUTION_SHOWN) :
                                 setting.manualValue;
        GetCtrl<ctrlProgress>(rowId(line, ValueBar))->SetPosition(static_cast<unsigned short>(value));
        GetCtrl<ctrlTextButton>(rowId(line, ValueMode))->SetText(setting.autoValue ? "A" : "M");
        GetCtrl<ctrlTextDeepening>(rowId(line, OrdersText))->SetText(helpers::toString(distribution.GetOrders(good)));
        std::string pause;
        if(!setting.autoPause)
            pause = setting.paused ? _("stopped") : _("running");
        else
        {
            switch(distribution.GetState(good))
            {
                case civ::WareDistState::Surplus: pause = _("A: surplus"); break;
                case civ::WareDistState::NoBuilding: pause = _("A: no building"); break;
                default: pause = _("A: running"); break;
            }
        }
        GetCtrl<ctrlTextButton>(rowId(line, PauseMode))->SetText(pause);
        // The number behind the value: shown as tooltip of the name
        const civ::Amount number = distribution.GetNumber(good);
        GetCtrl<ctrlText>(rowId(line, NameText))
          ->SetText(rows_[idx].title + " (" + helpers::toString(number / civ::AMOUNT_UNIT) + ")");
    }
}

void iwWareDistribution::ShowSpecialRow(const unsigned line, const Row& row)
{
    const GamePlayer& player = gwv.GetPlayer();
    const civ::WareValues& worths = player.GetWareDistribution().GetWorths();
    civ::Worth worth = 0;
    unsigned num = 0;
    const auto showPlace = [&](const civ::PlaceSize size) {
        worth = worths.GetPlace(size).GetWorth();
        num = worths.GetFreePlaces(size);
    };
    switch(row.special)
    {
        case Row::Special::None: return;
        case Row::Special::PlaceSmall: showPlace(civ::PlaceSize::Small); break;
        case Row::Special::PlaceMedium: showPlace(civ::PlaceSize::Medium); break;
        case Row::Special::PlaceLarge: showPlace(civ::PlaceSize::Large); break;
        case Row::Special::PlaceMine: showPlace(civ::PlaceSize::Mine); break;
        case Row::Special::Worker:
            worth = worths.GetWorker().GetWorth();
            num = player.GetInventory()[Job::Helper];
            break;
        case Row::Special::Soldier:
            worth = worths.GetSoldier().GetWorth();
            for(const Job job : SOLDIER_JOBS)
                num += player.GetInventory()[job];
            break;
    }
    GetCtrl<ctrlText>(rowId(line, NameText))->SetText(row.title + " (" + helpers::toString(num) + ")");
    GetCtrl<ctrlText>(rowId(line, WorthText))->SetText(worthText(worth));
}

void iwWareDistribution::SendSetting(const GoodType good, const bool autoValue, const uint16_t manualValue,
                                     const bool autoPause, const bool paused)
{
    if(isReplay_)
        return;
    civ::WareSetting setting;
    setting.autoValue = autoValue;
    setting.manualValue = manualValue;
    setting.autoPause = autoPause;
    setting.paused = paused;
    gcFactory.SetWareDistribution(gwv.GetPlayer().GetWareDistribution().UsesForecast(), {{good, setting}});
}

void iwWareDistribution::Msg_ProgressChange(const unsigned ctrl_id, const unsigned short position)
{
    if(ctrl_id < ROW_BASE)
        return;
    const unsigned line = (ctrl_id - ROW_BASE) / ROW_IDS;
    const GoodType good = GetWareAt(line);
    if(good == GoodType::Nothing)
        return;
    // Moving the bar sets the value by the player
    const civ::WareSetting& setting = gwv.GetPlayer().GetWareDistribution().GetSetting(good);
    SendSetting(good, false, position, setting.autoPause, setting.paused);
}

void iwWareDistribution::Msg_ButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ModeButton:
            if(!isReplay_)
                gcFactory.SetWareDistribution(!gwv.GetPlayer().GetWareDistribution().UsesForecast(), {});
            return;
        case HelpButton:
            WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHelp>(_(
              "The values set themselves. The ware with the lowest number (largest shortage) gets 1000, the one with "
              "the "
              "highest number 0. Buildings with several products choose by them, ordered wares first. Buildings stop "
              "when all their wares are in surplus (more than ten times the consumption per minute, at least 16; wares "
              "that replace each other count together). A/M: value automatic or manual. The right button: stop "
              "automatically or by the player.\n\nWorth: what one unit is worth now, in minutes of work of one "
              "building. "
              "It is the work in the ware (raw material, own work, wear of the tools) times its scarcity (demand "
              "divided "
              "by supply, 0.1 to 10). Building places, workers and soldiers are valued on the same scale: a place by "
              "the "
              "cost of the military building that gets new land, a worker by his part of a storehouse, a soldier by "
              "his "
              "weapons and beer. The number in brackets: free places, helpers and soldiers.")));
            return;
        case PrevPage:
            if(page_ > 0)
                --page_;
            UpdateRows();
            return;
        case NextPage:
            if(page_ + 1 < GetNumPages())
                ++page_;
            UpdateRows();
            return;
        default: break;
    }
    if(ctrl_id < ROW_BASE || isReplay_)
        return;
    const unsigned line = (ctrl_id - ROW_BASE) / ROW_IDS;
    const auto ctrl = static_cast<RowCtrl>((ctrl_id - ROW_BASE) % ROW_IDS);
    const GoodType good = GetWareAt(line);
    if(good == GoodType::Nothing)
        return;
    const civ::WareDistribution& distribution = gwv.GetPlayer().GetWareDistribution();
    const civ::WareSetting& setting = distribution.GetSetting(good);
    switch(ctrl)
    {
        case ValueMode:
        {
            // To manual: the value shown now stays
            const auto shown =
              static_cast<uint16_t>(distribution.GetValue(good) / (civ::DISTRIBUTION_SCALE / civ::DISTRIBUTION_SHOWN));
            SendSetting(good, !setting.autoValue, setting.autoValue ? shown : setting.manualValue, setting.autoPause,
                        setting.paused);
            break;
        }
        case PauseMode:
            // Automatic -> by the player, running -> by the player, stopped -> automatic
            if(setting.autoPause)
                SendSetting(good, setting.autoValue, setting.manualValue, false, false);
            else if(!setting.paused)
                SendSetting(good, setting.autoValue, setting.manualValue, false, true);
            else
                SendSetting(good, setting.autoValue, setting.manualValue, true, false);
            break;
        case OrderPlus: gcFactory.ChangeWareOrders(good, 1); break;
        case OrderMinus:
            if(distribution.GetOrders(good) > 0)
                gcFactory.ChangeWareOrders(good, -1);
            break;
        default: break;
    }
}

void iwWareDistribution::Msg_PaintBefore()
{
    IngameWindow::Msg_PaintBefore();
    // The values change by themselves: shown anew twice a second
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(now - lastUpdate_ >= 500)
    {
        lastUpdate_ = now;
        UpdateRows();
    }
}

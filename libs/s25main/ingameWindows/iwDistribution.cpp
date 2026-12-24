// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwDistribution.h"
#include "AddonHelperFunctions.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "LeatherLoader.h"
#include "Loader.h"
#include "WindowManager.h"
#include "WineLoader.h"
#include "addons/const_addons.h"
#include "civ/Content.h"
#include "civ/InputDistribution.h"
#include "civ/PlayerResearch.h"
#include "civ/Research.h"
#include "civ/TechTree.h"
#include "civ/WareDistribution.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlList.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlTab.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/GameCommandFactory.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "iwHelp.h"
#include "iwWareDistribution.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GoodConsts.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <sstream>
#include <tuple>
#include <utility>

/// Dertermines width of the progress bars: distance to the window borders
const unsigned PROGRESS_BORDER_DISTANCE = 20;
const unsigned TAB_ICON_SIZE = 36;

namespace {
/// Reiter der Inputverteilung
constexpr unsigned INPUT_WINDOW_WIDTH = 640;
constexpr unsigned INPUT_WINDOW_HEIGHT = 420;
constexpr unsigned CONSUMERS_PER_PAGE = 8;
constexpr unsigned CONSUMER_ROW_HEIGHT = 34;
constexpr unsigned FIRST_CONSUMER_Y = 84;
enum InputCtrl : unsigned
{
    WareList = 1,
    WareText,
    PageText,
    PrevPage,
    NextPage,
    NoteText,
    FirstRow = 100
};
/// Steuerelemente je Zeile
constexpr unsigned ROW_IDS = 10;
enum InputRowCtrl : unsigned
{
    NameText,
    ShareBar,
    AmountText,
    WorthText,
    ModeButton
};
unsigned rowId(const unsigned line, const InputRowCtrl ctrl)
{
    return FirstRow + line * ROW_IDS + ctrl;
}

std::string withDecimals(const double value, const int decimals)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(decimals);
    out << value;
    return out.str();
}
} // namespace

iwDistribution::iwDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory)
    : TransmitSettingsIgwAdapter(CGI_DISTRIBUTION, IngameWindow::posLastOrCenter, Extent(290, 312),
                                 _("Distribution of goods"), LOADER.GetImageN("resource", 41)),
      gwv(gwv), gcFactory(gcFactory)
{
    const civ::Content& content = civ::getActiveContent();
    const bool civEnabled = civ::isEnabled(gwv.GetWorld());
    // Zivilisationsmodus: Die Inputverteilung ersetzt die Regler des Originalspiels
    hasInputTab = civEnabled;
    if(hasInputTab)
        SetTitle(_("Input distribution"));
    else
        CreateGroups();
    // Civilization mode: Tab "Wissen" for the regulator of knowledge media (only if there are media)
    hasKnowledgeTab = civEnabled && !content.GetKnowledgeMedia().empty();
    // Civilization mode, tool reform: Tab "Werkzeuge" for the priority of the tool materials
    hasToolTab = civEnabled && content.HasToolReform();
    const unsigned numTabs =
      groups.size() + (hasInputTab ? 1u : 0u) + (hasKnowledgeTab ? 1u : 0u) + (hasToolTab ? 1u : 0u);
    // More than 5 regulators in a tab need a higher window
    const unsigned maxEntries = hasToolTab ? static_cast<unsigned>(content.GetToolMaterials().size()) : 0u;
    const unsigned height = std::max(312u, 60u + maxEntries * 40u + 80u);

    if(hasInputTab)
        Resize(Extent(INPUT_WINDOW_WIDTH, std::max(INPUT_WINDOW_HEIGHT, height)));
    else
        Resize(Extent(numTabs * TAB_ICON_SIZE + TAB_ICON_SIZE / 2 + 20, height));

    // Tab Control
    ctrlTab* tab = AddTabCtrl(0, DrawPoint(10, 20), GetSize().x - 20u);
    if(hasInputTab)
        AddInputTab(*tab);
    DrawPoint txtPos(GetSize().x / 2, 60);
    DrawPoint progPos(PROGRESS_BORDER_DISTANCE - tab->GetPos().x, txtPos.y);
    const Extent progSize(GetSize().x - 2 * PROGRESS_BORDER_DISTANCE, 20);

    for(unsigned groupId = 0; groupId < groups.size(); groupId++)
    {
        const DistributionGroup& group = groups[groupId];
        ctrlGroup* tabGrp = tab->AddTab(group.img, group.name, groupId);
        txtPos.y = progPos.y = 60;
        unsigned curId = 0;
        for(const auto& entry : group.entries)
        {
            unsigned txtId = group.entries.size() + curId;
            tabGrp->AddText(txtId, txtPos, std::get<0>(entry), COLOR_YELLOW, FontStyle::CENTER | FontStyle::BOTTOM,
                            SmallFont);
            tabGrp->AddProgress(curId++, progPos, progSize, TextureColor::Grey, 139, 138, 10);
            txtPos.y = progPos.y += progSize.y * 2;
        }
    }

    // Icon of a tab of the civilization mode: ware symbol (placeholder graphics)
    const auto wareIcon = [](const GoodType good) {
        glArchivItem_Bitmap* img = nullptr;
        if(LOADER.HasMapGraphics())
            img = dynamic_cast<glArchivItem_Bitmap*>(LOADER.GetWareTex(good));
        if(!img)
            img = LOADER.GetImageN("io", 225);
        return img;
    };

    if(hasKnowledgeTab)
    {
        AddRegulatorTab(*tab, GetKnowledgeTabId(), wareIcon(content.GetKnowledgeMedia().front()),
                        _("Knowledge: kind of the knowledge media"),
                        {_("Agriculture (LWP)"), _("Industry (IWP)"), _("Military (MWP)")},
                        _("Which knowledge media workshops make"));
    }

    if(hasToolTab)
    {
        std::vector<std::string> names;
        for(const civ::ToolMaterial& material : content.GetToolMaterials())
            names.push_back(material.title);
        AddRegulatorTab(*tab, GetToolTabId(), wareIcon(GoodType::Hammer), _("Tools: priority of the materials"), names,
                        _("Buildings order the tool in stock with the highest value (0 = never)"));
    }

    // Gruppe auswählen
    tab->SetSelection(0);

    const Extent btSize(32, 32);
    // "Help" button
    AddImageButton(2, DrawPoint(15, GetFullSize().y - 15 - btSize.y), btSize, TextureColor::Grey,
                   LOADER.GetImageN("io", 225), _("Help"));
    // "Default" button
    AddImageButton(10, GetFullSize() - DrawPoint::all(15) - btSize, btSize, TextureColor::Grey,
                   LOADER.GetImageN("io", 191), _("Default"));

    iwDistribution::UpdateSettings();
}

void iwDistribution::TransmitSettings()
{
    if(GAMECLIENT.IsReplayModeOn())
        return;
    if(hasKnowledgeTab && knowledgeChanged)
    {
        ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(GetKnowledgeTabId());
        std::array<uint8_t, 3> values{};
        for(unsigned i = 0; i < values.size(); ++i)
            values[i] = static_cast<uint8_t>(tab->GetCtrl<ctrlProgress>(i)->GetPosition());
        if(gcFactory.SetKnowledgeDistribution(values))
            knowledgeChanged = false;
    }
    if(hasToolTab && toolsChanged)
    {
        ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(GetToolTabId());
        std::vector<uint8_t> values(civ::getActiveContent().GetToolMaterials().size());
        for(unsigned i = 0; i < values.size(); ++i)
            values[i] = static_cast<uint8_t>(tab->GetCtrl<ctrlProgress>(i)->GetPosition());
        if(gcFactory.SetToolMaterialPriorities(values))
            toolsChanged = false;
    }
    if(settings_changed)
    {
        // Read values from the progress ctrls to the struct
        Distributions newDistribution;
        // Set default values for all distributions because groups with only one entry are not shown and will not be set
        std::transform(distributionMap.begin(), distributionMap.end(), newDistribution.begin(),
                       [](DistributionMapping const& mapping) { return std::get<2>(mapping); });

        for(unsigned i = 0; i < groups.size(); ++i)
        {
            ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(i);
            const DistributionGroup& group = groups[i];
            // Werte der Gruppen auslesen
            for(unsigned j = 0; j < group.entries.size(); ++j)
            {
                auto value = static_cast<uint8_t>(tab->GetCtrl<ctrlProgress>(j)->GetPosition());
                newDistribution[std::get<1>(group.entries[j])] = value;
            }
        }

        // und übermitteln
        if(gcFactory.ChangeDistribution(newDistribution))
        {
            GAMECLIENT.visual_settings.distribution = newDistribution;
            settings_changed = false;
        }
    }
}

void iwDistribution::Msg_Group_ProgressChange(const unsigned /*group_id*/, const unsigned ctrl_id,
                                              const unsigned short position)
{
    // Note: The tab control reports its own id as group id, so check which tab is shown (only that one can be changed)
    const unsigned currentTab = GetCtrl<ctrlTab>(0)->GetCurrentTab();
    if(hasInputTab && currentTab == INPUT_TAB_ID)
    {
        if(ctrl_id < FirstRow || GAMECLIENT.IsReplayModeOn())
            return;
        // Der verschobene Balken legt den Anteil fest
        if(const BuildingType* building = GetConsumerAt((ctrl_id - FirstRow) / ROW_IDS))
        {
            gcFactory.SetInputShare(inputWares[selectedWare].good, *building,
                                    static_cast<uint8_t>(std::min<unsigned>(position, 100u)));
        }
        return;
    }
    if(hasKnowledgeTab && currentTab == GetKnowledgeTabId())
        knowledgeChanged = true;
    else if(hasToolTab && currentTab == GetToolTabId())
        toolsChanged = true;
    else
        settings_changed = true;
}

void iwDistribution::FindInputWares()
{
    const civ::DistributionData& data = gwv.GetWorld().GetDistributionData();
    inputWares.clear();
    for(const GoodType good : civ::getActiveContent().GetGoods())
    {
        if(good == GoodType::Nothing)
            continue;
        InputWare ware;
        ware.heading = getWareHeading(good);
        ware.title = _(WARE_NAMES[good]);
        ware.good = good;
        for(const auto& [building, input] : data.managedTakers[good])
        {
            if(!helpers::contains(ware.consumers, building))
                ware.consumers.push_back(building);
        }
        std::sort(ware.consumers.begin(), ware.consumers.end(), [](const BuildingType lhs, const BuildingType rhs) {
            return std::string(_(BUILDING_NAMES[lhs])) < std::string(_(BUILDING_NAMES[rhs]));
        });
        // Baustellen (Headquarters) zuerst
        if(helpers::contains_if(data.costEntries,
                                [&](const unsigned entry) { return helpers::contains(data.consumers[entry], good); }))
            ware.consumers.insert(ware.consumers.begin(), BuildingType::Headquarters);
        if(ware.consumers.size() >= 2u)
            inputWares.push_back(std::move(ware));
    }
    std::sort(inputWares.begin(), inputWares.end(), [](const InputWare& lhs, const InputWare& rhs) {
        return std::tie(lhs.heading, lhs.title) < std::tie(rhs.heading, rhs.title);
    });
}

void iwDistribution::AddInputTab(ctrlTab& tab)
{
    FindInputWares();
    ctrlGroup* group = tab.AddTab(LOADER.GetImageN("io", 89), _("Input distribution"), INPUT_TAB_ID);
    // Die Steuerelemente eines Reiters liegen relativ zum Tab-Control
    const unsigned height = GetSize().y;
    ctrlList* list =
      group->AddList(WareList, DrawPoint(5, 45), Extent(180, height - 125), TextureColor::Grey, NormalFont);
    // Unter Überschriften wie im Fenster der Gesamtverteilung
    listLines.clear();
    for(unsigned i = 0; i < inputWares.size(); ++i)
    {
        if(i == 0 || inputWares[i].heading != inputWares[i - 1u].heading)
        {
            list->AddItem("- " + inputWares[i].heading + " -");
            listLines.push_back(i);
        }
        list->AddItem("   " + inputWares[i].title);
        listLines.push_back(i);
    }
    constexpr int left = 200;
    group->AddText(WareText, DrawPoint(left, 45), "", COLOR_WHITE, FontStyle::LEFT, NormalFont);
    for(unsigned line = 0; line < CONSUMERS_PER_PAGE; ++line)
    {
        const int y = static_cast<int>(FIRST_CONSUMER_Y + line * CONSUMER_ROW_HEIGHT);
        group->AddText(rowId(line, NameText), DrawPoint(left, y - 14), "", COLOR_YELLOW, FontStyle::LEFT, SmallFont);
        ctrlProgress* bar =
          group->AddProgress(rowId(line, ShareBar), DrawPoint(left, y), Extent(190, 18), TextureColor::Grey, 139, 138,
                             100, _("Share in percent (move it: manual)"));
        if(GAMECLIENT.IsReplayModeOn())
            bar->ActivateControls(false);
        group->AddText(rowId(line, AmountText), DrawPoint(left + 290, y + 3), "", COLOR_YELLOW, FontStyle::RIGHT,
                       SmallFont);
        group->AddText(rowId(line, WorthText), DrawPoint(left + 365, y + 3), "", COLOR_YELLOW, FontStyle::RIGHT,
                       SmallFont);
        group->AddTextButton(rowId(line, ModeButton), DrawPoint(left + 380, y - 1), Extent(28, 20), TextureColor::Grey,
                             "", NormalFont, _("Share automatic (A) or manual (M)"));
    }
    const int bottom = static_cast<int>(FIRST_CONSUMER_Y + CONSUMERS_PER_PAGE * CONSUMER_ROW_HEIGHT - 8);
    group->AddTextButton(PrevPage, DrawPoint(left + 270, bottom), Extent(24, 20), TextureColor::Grey, "<", NormalFont);
    group->AddText(PageText, DrawPoint(left + 314, bottom + 4), "", COLOR_YELLOW, FontStyle::CENTER, SmallFont);
    group->AddTextButton(NextPage, DrawPoint(left + 334, bottom), Extent(24, 20), TextureColor::Grey, ">", NormalFont);
    group->AddText(NoteText, DrawPoint(left, bottom + 4), "", COLOR_YELLOW, FontStyle::LEFT, SmallFont);
    if(!inputWares.empty())
        list->SetSelection(1);
    UpdateInputTab();
}

const BuildingType* iwDistribution::GetConsumerAt(const unsigned line) const
{
    if(selectedWare >= inputWares.size())
        return nullptr;
    const std::vector<BuildingType>& consumers = inputWares[selectedWare].consumers;
    const unsigned idx = consumerPage * CONSUMERS_PER_PAGE + line;
    return idx < consumers.size() ? &consumers[idx] : nullptr;
}

void iwDistribution::UpdateInputTab()
{
    ctrlGroup* group = GetCtrl<ctrlTab>(0)->GetGroup(INPUT_TAB_ID);
    const civ::InputDistribution& distribution = gwv.GetPlayer().GetWareDistribution().GetInputs();
    const bool hasWare = selectedWare < inputWares.size();
    const GoodType good = hasWare ? inputWares[selectedWare].good : GoodType::Nothing;
    const auto numConsumers = hasWare ? static_cast<unsigned>(inputWares[selectedWare].consumers.size()) : 0u;
    const unsigned numPages = std::max(1u, (numConsumers + CONSUMERS_PER_PAGE - 1u) / CONSUMERS_PER_PAGE);
    civ::Amount total = 0;
    for(unsigned i = 0; i < numConsumers; ++i)
        total += distribution.GetAmount(good, inputWares[selectedWare].consumers[i]);
    group->GetCtrl<ctrlText>(WareText)->SetText(
      hasWare ? inputWares[selectedWare].title + ": " + withDecimals(static_cast<double>(total) / civ::AMOUNT_UNIT, 1)
                  + " " + _("in 10 minutes") :
                std::string());
    group->GetCtrl<ctrlText>(NoteText)->SetText(distribution.IsActive() ? "" : _("Not computed yet"));
    group->GetCtrl<ctrlText>(PageText)->SetText(helpers::toString(consumerPage + 1u) + "/"
                                                + helpers::toString(numPages));
    for(const unsigned id :
        {static_cast<unsigned>(PageText), static_cast<unsigned>(PrevPage), static_cast<unsigned>(NextPage)})
        group->GetCtrl<Window>(id)->SetVisible(numPages > 1u);
    for(unsigned line = 0; line < CONSUMERS_PER_PAGE; ++line)
    {
        const BuildingType* building = GetConsumerAt(line);
        for(const InputRowCtrl ctrl : {NameText, ShareBar, AmountText, WorthText, ModeButton})
            group->GetCtrl<Window>(rowId(line, ctrl))->SetVisible(building != nullptr);
        if(!building)
            continue;
        const auto manual = distribution.GetManualPercent(good, *building);
        const unsigned percent = manual ? *manual : distribution.GetPercent(good, *building);
        group->GetCtrl<ctrlText>(rowId(line, NameText))
          ->SetText(*building == BuildingType::Headquarters ? _("Construction sites") : _(BUILDING_NAMES[*building]));
        group->GetCtrl<ctrlProgress>(rowId(line, ShareBar))->SetPosition(static_cast<unsigned short>(percent));
        group->GetCtrl<ctrlText>(rowId(line, AmountText))
          ->SetText(withDecimals(static_cast<double>(distribution.GetAmount(good, *building)) / civ::AMOUNT_UNIT, 1)
                    + " " + _("pieces"));
        group->GetCtrl<ctrlText>(rowId(line, WorthText))
          ->SetText(
            _("Worth") + std::string(" ")
            + withDecimals(static_cast<double>(distribution.GetWorthFor(good, *building)) / civ::WORTH_UNIT, 1));
        group->GetCtrl<ctrlTextButton>(rowId(line, ModeButton))->SetText(manual ? "M" : "A");
    }
}

void iwDistribution::Msg_Group_ListSelectItem(const unsigned /*group_id*/, const unsigned ctrl_id, const int selection)
{
    if(!hasInputTab || ctrl_id != WareList || selection < 0)
        return;
    const auto line = static_cast<unsigned>(selection);
    if(line >= listLines.size())
        return;
    selectedWare = listLines[line];
    consumerPage = 0;
    UpdateInputTab();
}

void iwDistribution::Msg_Group_ButtonClick(const unsigned /*group_id*/, const unsigned ctrl_id)
{
    if(!hasInputTab || GetCtrl<ctrlTab>(0)->GetCurrentTab() != INPUT_TAB_ID)
        return;
    if(ctrl_id == PrevPage || ctrl_id == NextPage)
    {
        const auto numConsumers =
          selectedWare < inputWares.size() ? static_cast<unsigned>(inputWares[selectedWare].consumers.size()) : 0u;
        if(ctrl_id == PrevPage && consumerPage > 0)
            --consumerPage;
        else if(ctrl_id == NextPage && (consumerPage + 1u) * CONSUMERS_PER_PAGE < numConsumers)
            ++consumerPage;
        UpdateInputTab();
        return;
    }
    if(ctrl_id < FirstRow || (ctrl_id - FirstRow) % ROW_IDS != ModeButton || GAMECLIENT.IsReplayModeOn())
        return;
    const BuildingType* building = GetConsumerAt((ctrl_id - FirstRow) / ROW_IDS);
    if(!building)
        return;
    // Automatisch: der Anteil, der gerade gezeigt wird, bleibt. Von Hand: wieder automatisch
    const civ::InputDistribution& distribution = gwv.GetPlayer().GetWareDistribution().GetInputs();
    const GoodType good = inputWares[selectedWare].good;
    if(distribution.GetManualPercent(good, *building))
        gcFactory.SetInputShare(good, *building, std::nullopt);
    else
        gcFactory.SetInputShare(good, *building, static_cast<uint8_t>(distribution.GetPercent(good, *building)));
}

void iwDistribution::Msg_PaintBefore()
{
    TransmitSettingsIgwAdapter::Msg_PaintBefore();
    // Die Anteile ändern sich von selbst: zweimal je Sekunde neu
    const unsigned now = VIDEODRIVER.GetTickCount();
    if(hasInputTab && now - lastInputUpdate >= 500)
    {
        lastInputUpdate = now;
        UpdateInputTab();
    }
}

void iwDistribution::AddRegulatorTab(ctrlTab& tab, const unsigned tabId, glArchivItem_Bitmap* img,
                                     const std::string& tooltip, const std::vector<std::string>& names,
                                     const std::string& text)
{
    ctrlGroup* tabGrp = tab.AddTab(img, tooltip, tabId);
    const Extent progSize(GetSize().x - 2 * PROGRESS_BORDER_DISTANCE, 20);
    DrawPoint txtPos(GetSize().x / 2, 60);
    DrawPoint progPos(PROGRESS_BORDER_DISTANCE - tab.GetPos().x, txtPos.y);
    const auto numNames = static_cast<unsigned>(names.size());
    for(unsigned i = 0; i < numNames; ++i)
    {
        tabGrp->AddText(numNames + i, txtPos, names[i], COLOR_YELLOW, FontStyle::CENTER | FontStyle::BOTTOM, SmallFont);
        tabGrp->AddProgress(i, progPos, progSize, TextureColor::Grey, 139, 138, 10);
        txtPos.y = progPos.y += progSize.y * 2;
    }
    tabGrp->AddText(2 * numNames, DrawPoint(txtPos.x, txtPos.y + 10), text, COLOR_YELLOW,
                    FontStyle::CENTER | FontStyle::BOTTOM, SmallFont);
}

void iwDistribution::SetKnowledgeValues(const std::array<uint8_t, 3>& values)
{
    if(!hasKnowledgeTab)
        return;
    ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(GetKnowledgeTabId());
    for(unsigned i = 0; i < values.size(); ++i)
        tab->GetCtrl<ctrlProgress>(i)->SetPosition(values[i]);
}

void iwDistribution::SetToolValues(const std::vector<uint8_t>& values)
{
    if(!hasToolTab)
        return;
    ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(GetToolTabId());
    for(unsigned i = 0; i < values.size(); ++i)
        tab->GetCtrl<ctrlProgress>(i)->SetPosition(values[i]);
}

void iwDistribution::UpdateSettings(const Distributions& distribution)
{
    if(GAMECLIENT.IsReplayModeOn())
        gwv.GetPlayer().FillVisualSettings(GAMECLIENT.visual_settings);

    for(unsigned g = 0; g < groups.size(); ++g)
    {
        // Look for correct group
        const DistributionGroup& group = groups[g];
        ctrlGroup* tab = GetCtrl<ctrlTab>(0)->GetGroup(g);
        // And correct entry
        for(unsigned i = 0; i < group.entries.size(); ++i)
            tab->GetCtrl<ctrlProgress>(i)->SetPosition(distribution[std::get<1>(group.entries[i])]);
    }
}

void iwDistribution::UpdateSettings()
{
    UpdateSettings(GAMECLIENT.visual_settings.distribution);
    if(hasKnowledgeTab && !knowledgeChanged)
    {
        const auto distribution = gwv.GetPlayer().GetResearch().GetKnowledgeDistribution(gwv.GetWorld().GetTechTree());
        SetKnowledgeValues({distribution[civ::KnowledgeType::Agriculture], distribution[civ::KnowledgeType::Industry],
                            distribution[civ::KnowledgeType::Military]});
    }
    if(hasToolTab && !toolsChanged)
        SetToolValues(gwv.GetPlayer().GetResearch().GetToolMaterialPriorities(civ::getActiveContent()));
}

void iwDistribution::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(GAMECLIENT.IsReplayModeOn())
        return;
    switch(ctrl_id)
    {
        default: return;

        case 2:
        {
            WINDOWMANAGER.ReplaceWindow(std::make_unique<iwHelp>(
              hasInputTab ?
                _("Input distribution: who gets how much of a ware. It sets itself so that all buildings together "
                  "make the highest value from the wares there are. A ware goes where the most would be lost without "
                  "it. Buildings that can use a cheaper ware instead get that one.\n\nThe bar shows the share of the "
                  "consumer, next to it the pieces in 10 minutes and what one piece is worth to him in minutes of "
                  "work. Move the bar to set a share yourself (M), the button switches back to automatic (A). What a "
                  "consumer with a share set by you cannot use goes to the others.") :
                _("The priority of goods for the individual buildings can be set here. "
                  "The higher the value, the quicker the required goods are delivered "
                  "to the building concerned.")));
        }
        break;
        // Default button
        case 10:
        {
            UpdateSettings(GAMECLIENT.default_settings.distribution);
            settings_changed = !hasInputTab;
            if(hasInputTab)
            {
                // Alle Anteile wieder automatisch
                const civ::InputDistribution& distribution = gwv.GetPlayer().GetWareDistribution().GetInputs();
                for(const InputWare& ware : inputWares)
                {
                    for(const BuildingType building : ware.consumers)
                    {
                        if(distribution.GetManualPercent(ware.good, building))
                            gcFactory.SetInputShare(ware.good, building, std::nullopt);
                    }
                }
            }
            if(hasKnowledgeTab)
            {
                const auto& defaults = civ::getActiveContent().GetDefaultKnowledgeDistribution();
                SetKnowledgeValues({defaults[civ::KnowledgeType::Agriculture], defaults[civ::KnowledgeType::Industry],
                                    defaults[civ::KnowledgeType::Military]});
                knowledgeChanged = true;
            }
            if(hasToolTab)
            {
                std::vector<uint8_t> defaults;
                for(const civ::ToolMaterial& material : civ::getActiveContent().GetToolMaterials())
                    defaults.push_back(material.defaultPriority);
                SetToolValues(defaults);
                toolsChanged = true;
            }
        }
        break;
    }
}

void iwDistribution::CreateGroups()
{
    if(!groups.empty())
        return;

    GoodType lastGood = GoodType::Nothing;
    unsigned pos = 0;
    for(const DistributionMapping& mapping : distributionMap)
    {
        // New group?
        if(lastGood != std::get<0>(mapping))
        {
            lastGood = std::get<0>(mapping);
            // Fish = all foodstuff
            std::string name = lastGood == GoodType::Fish ? gettext_noop("Foodstuff") : WARE_NAMES[lastGood];
            glArchivItem_Bitmap* img = nullptr;
            switch(lastGood)
            {
                case GoodType::Fish: img = LOADER.GetImageN("io", 80); break;
                case GoodType::Grain: img = LOADER.GetImageN("io", 90); break;
                case GoodType::Iron: img = LOADER.GetImageN("io", 81); break;
                case GoodType::Coal: img = LOADER.GetImageN("io", 91); break;
                case GoodType::Wood: img = LOADER.GetImageN("io", 89); break;
                case GoodType::Boards: img = LOADER.GetImageN("io", 82); break;
                case GoodType::Water: img = LOADER.GetImageN("io", 92); break;
                case GoodType::Ham:
                    img = LOADER.GetImageN("leather_bobs",
                                           leatheraddon::bobIndex[leatheraddon::BobType::DistributionOfPigsIcon]);
                    break;
                default: break;
            }
            if(!img)
                throw std::runtime_error("Unexpected good in distribution");

            groups.push_back(DistributionGroup(_(name), img));
        }
        // HQ = Construction
        std::string name = std::get<1>(mapping) == BuildingType::Headquarters ? gettext_noop("Construction") :
                                                                                BUILDING_NAMES[std::get<1>(mapping)];
        groups.back().entries.push_back(std::tuple(_(name), pos));
        pos++;
    }

    auto isUnused = [&](std::tuple<std::string, unsigned> const& bts) {
        const BuildingType buildingType = std::get<1>(distributionMap[std::get<1>(bts)]);
        return makeIsUnusedBuilding(gwv.GetWorld().GetGGS())(buildingType);
    };
    for(auto& group : groups)
        helpers::erase_if(group.entries, isUnused);

    // Remove groups with only one entry (pigs when leather addon is disabled)
    helpers::erase_if(groups, [](DistributionGroup& group) { return group.entries.size() == 1; });
}

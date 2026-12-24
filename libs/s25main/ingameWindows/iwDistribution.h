// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TransmitSettingsIgwAdapter.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/SettingsTypes.h"
#include <array>
#include <cstdint>
#include <vector>

class GameCommandFactory;
class GameWorldViewer;
class ctrlTab;

/// Verteilung der Waren. Originalspiel: ein Regler je Ware und Gebäudetyp. Zivilisationsmodus: die Inputverteilung
/// (civ::InputDistribution) mit dem Anteil jedes Abnehmers, dazu die Regler „Wissen“ und „Werkzeuge“
class iwDistribution final : public TransmitSettingsIgwAdapter
{
    struct DistributionGroup
    {
        DistributionGroup(std::string name, glArchivItem_Bitmap* img) : name(std::move(name)), img(img) {}
        std::string name;
        glArchivItem_Bitmap* img;
        std::vector<std::tuple<std::string, unsigned>> entries;
    };

public:
    iwDistribution(const GameWorldViewer& gwv, GameCommandFactory& gcFactory);

private:
    const GameWorldViewer& gwv;
    GameCommandFactory& gcFactory;

    /// Updatet die Steuerelemente mit den übergebenen Einstellungen
    void UpdateSettings(const Distributions& distribution);
    void UpdateSettings() override;
    /// Sendet veränderte Einstellungen (an den Client), falls sie verändert wurden
    void TransmitSettings() override;

    void Msg_Group_ProgressChange(unsigned group_id, unsigned ctrl_id, unsigned short position) override;
    void Msg_ButtonClick(unsigned ctrl_id) override;
    void Msg_Group_ButtonClick(unsigned group_id, unsigned ctrl_id) override;
    void Msg_Group_ListSelectItem(unsigned group_id, unsigned ctrl_id, int selection) override;
    void Msg_PaintBefore() override;

    /// Groups for the settings
    std::vector<DistributionGroup> groups;
    /// Initialize the groups structure
    void CreateGroups();

    /// Civilization mode: Tab "Wissen" (regulator for the knowledge type of media) after the groups
    bool hasKnowledgeTab = false;
    bool knowledgeChanged = false;
    unsigned GetKnowledgeTabId() const { return hasInputTab ? 1u : static_cast<unsigned>(groups.size()); }
    void SetKnowledgeValues(const std::array<uint8_t, 3>& values);

    /// Civilization mode, tool reform: Tab "Werkzeuge" (priority of the tool materials) after the tab "Wissen"
    bool hasToolTab = false;
    bool toolsChanged = false;
    unsigned GetToolTabId() const { return GetKnowledgeTabId() + (hasKnowledgeTab ? 1u : 0u); }
    void SetToolValues(const std::vector<uint8_t>& values);

    /// Zivilisationsmodus: der erste Reiter zeigt die Inputverteilung statt der Regler des Originalspiels. Links die
    /// Waren mit mindestens zwei Abnehmern, rechts die Abnehmer der gewählten
    static constexpr unsigned INPUT_TAB_ID = 0;
    bool hasInputTab = false;
    struct InputWare
    {
        std::string heading, title;
        GoodType good;
        /// Gebäudetypen, Headquarters: Baustellen
        std::vector<BuildingType> consumers;
    };
    std::vector<InputWare> inputWares;
    /// Je Zeile der Liste die Ware (Nummer in inputWares). Überschriften: die erste Ware darunter
    std::vector<unsigned> listLines;
    unsigned selectedWare = 0, consumerPage = 0, lastInputUpdate = 0;
    void FindInputWares();
    void AddInputTab(ctrlTab& tab);
    void UpdateInputTab();
    /// Der Abnehmer in dieser Zeile, nullptr: leere Zeile
    const BuildingType* GetConsumerAt(unsigned line) const;

    /// Fill a tab with one regulator (progress bar) per name and a text below
    void AddRegulatorTab(ctrlTab& tab, unsigned tabId, glArchivItem_Bitmap* img, const std::string& tooltip,
                         const std::vector<std::string>& names, const std::string& text);
};

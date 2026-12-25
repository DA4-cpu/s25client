// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TransmitSettingsIgwAdapter.h"

#include "WindowManager.h"
#include "iwMsgbox.h"
#include "network/GameClient.h"
#include <mygettext/mygettext.h>

TransmitSettingsIgwAdapter::TransmitSettingsIgwAdapter(unsigned id, const DrawPoint& pos, const Extent& size,
                                                       const std::string& title, glArchivItem_Bitmap* background,
                                                       bool modal)
    : IngameWindow(id, pos, size, title, background, modal), settings_changed(false)
{
    // Timer for transmitting changes every 2 seconds
    using namespace std::chrono_literals;
    AddTimer(firstCtrlID + 1u, 2s);
}

void TransmitSettingsIgwAdapter::Close()
{
    TransmitSettings();
    if(!settings_changed)
    {
        IngameWindow::Close();
    } else
    {
        WINDOWMANAGER.Show(std::make_unique<iwMsgbox>(GetTitle(),
                                                      _("The changes cannot be applied and will be discarded. This "
                                                        "happens in a replay, after a defeat and after the end of the "
                                                        "game."),
                                                      this, MsgboxButton::OkCancel, MsgboxIcon::ExclamationRed,
                                                      firstCtrlID));
    }
}

void TransmitSettingsIgwAdapter::Msg_MsgBoxResult(unsigned msgbox_id, MsgboxResult mbr)
{
    if(msgbox_id == firstCtrlID && mbr == MsgboxResult::Ok)
        IngameWindow::Close();
}

void TransmitSettingsIgwAdapter::Msg_Timer(const unsigned /*ctrl_id*/)
{
    if(GAMECLIENT.IsReplayModeOn())
        UpdateSettings();
    else
        TransmitSettings();
}

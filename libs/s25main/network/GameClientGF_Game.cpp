// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Game.h"
#include "GameMessage_Chat.h"
#include "GameMessage_GameCommand.h"
#include "NWFInfo.h"
#include "ReplayInfo.h"
#include "ai/AIPlayer.h"
#include "network/GameClient.h"

void GameClient::ExecuteNWF()
{
    // Geschickte Network Commands der Spieler ausführen und ggf. im Replay aufzeichnen

    AsyncChecksum checksum = AsyncChecksum::create(*game);
    const unsigned curGF = GetGFNumber();

    for(const NWFPlayerInfo& player : nwfInfo->getPlayerInfos())
    {
        const PlayerGameCommands& currentGCs = player.commands.front();

        // Command im Replay aufzeichnen (wenn nicht gerade eins schon läuft xD)
        // Nur Commands reinschreiben, KEINE PLATZHALTER (nc_count = 0)
        if(!currentGCs.gcs.empty() && replayinfo && replayinfo->replay.IsRecording())
        {
            // Set the current checksum as the GF checksum. The checksum from the command is from the last NWF!
            PlayerGameCommands replayCmds(checksum, currentGCs.gcs);
            replayinfo->replay.AddGameCommand(curGF, player.id, replayCmds);
        }

        // Das ganze Zeug soll die andere Funktion ausführen
        ExecuteAllGCs(player.id, currentGCs);
    }

    // Send GC message for this NWF
    // First for all potential AIs as we need to combine the AI cmds of the local player with our own ones
    for(AIPlayer& ai : game->aiPlayers_)
    {
        const std::vector<gc::GameCommandPtr> aiGCs = ai.FetchGameCommands();
        /// Cmds from own AI get added to our gcs
        if(ai.GetPlayerId() == GetPlayerId())
            gameCommands_.insert(gameCommands_.end(), aiGCs.begin(), aiGCs.end());
        else
            mainPlayer.sendMsgAsync(new GameMessage_GameCommand(ai.GetPlayerId(), checksum, aiGCs));
        for(auto& msg : ai.getAIInterface().FetchChatMessages())
            mainPlayer.sendMsgAsync(msg.release());
    }
    mainPlayer.sendMsgAsync(new GameMessage_GameCommand(0xFF, checksum, gameCommands_));
    gameCommands_.clear();
}

void GameClient::ExecuteCommandsInPause()
{
    if(!AreCommandsExecutedInPause())
        return;
    const unsigned playerId = GetPlayerId();
    // Zuerst die Befehle, die der Spieler vor der Pause gegeben hat und die noch auf ihren Netzwerkschritt warten.
    // Sonst würde ein älterer Befehl nach der Pause einen neueren überschreiben (z. B. zwei Einstellungen desselben
    // Reglers). Fehlt noch ein Paket, ist es gerade auf dem Weg über den Server und kommt in den nächsten Bildern an
    if(nwfInfo->getPlayerInfo(playerId).commands.size() < nwfInfo->getCmdDelay())
        return;
    std::vector<gc::GameCommandPtr> gcs = nwfInfo->takePlayerCmds(playerId);
    // Danach die neuen. Ein Befehl kann beim Ausführen selbst einen neuen geben (Addon "Gebäude ohne Rohstoffe
    // abreißen"), der kommt im nächsten Bild dran
    gcs.insert(gcs.end(), gameCommands_.begin(), gameCommands_.end());
    gameCommands_.clear();
    if(gcs.empty())
        return;

    const PlayerGameCommands cmds(AsyncChecksum::create(*game), std::move(gcs));
    if(replayinfo && replayinfo->replay.IsRecording())
        replayinfo->replay.AddGameCommand(GetGFNumber(), static_cast<uint8_t>(playerId), cmds, true);
    game->ExecuteCommandsInPause(static_cast<uint8_t>(playerId), cmds.gcs);
}

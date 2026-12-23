// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <optional>
#include <string>

class GamePlayer;

namespace civ {

/// Kinds of knowledge points (WP) of the civilization mode
enum class KnowledgeType : uint8_t
{
    Agriculture, ///< LWP
    Industry,    ///< IWP
    Military     ///< MWP
};
constexpr auto maxEnumValue(KnowledgeType)
{
    return KnowledgeType::Military;
}

/// Knowledge points per kind. The tech tree stores whole points, calculations use tenths (KNOWLEDGE_SCALE)
using KnowledgePoints = helpers::EnumArray<int, KnowledgeType>;

/// Calculations are done in tenths of points so media stored in warehouses can count half
constexpr int KNOWLEDGE_SCALE = 10;
/// Wissenspunktefaktor der Gebäude ohne mediaFactor in Zehnteln: In einem Lager (Hauptquartier, Lagerhaus, Hafen)
/// zählt ein Wissensmedium halb, in einer Bibliothek ganz. Es gilt immer Content::GetMediaFactor (Gebäude und Ware
/// können ihn ändern, Nutzer 2026-12-23)
constexpr unsigned DEFAULT_WAREHOUSE_MEDIA_FACTOR = 5;
constexpr unsigned DEFAULT_LIBRARY_MEDIA_FACTOR = 10;

/// Short name as used in lua and the UI: "LWP", "IWP", "MWP"
const char* getShortName(KnowledgeType type);
std::optional<KnowledgeType> knowledgeTypeFromShortName(const std::string& name);

/// Convert whole points to tenths
KnowledgePoints toTenths(const KnowledgePoints& points);
/// Format tenths with at most one decimal digit: 75 -> "7,5", 70 -> "7", -50 -> "-5"
std::string formatKnowledge(int tenths);

/// Total knowledge of the player in tenths: Points of all finished buildings plus the stored knowledge media (their
/// points times the factor of the building they lie in, Content::GetMediaFactor).
/// Only meaningful in the civilization mode (uses the tech tree of the world)
KnowledgePoints calcTotalKnowledge(const GamePlayer& player);
/// Total knowledge minus the knowledge spent on finished research (tenths). May be negative
KnowledgePoints calcAvailableKnowledge(const GamePlayer& player);

/// Wissenspunkte der Art, die weitere Stücke des Mediums dem Spieler bringen, in Zehnteln je Stück: Sie füllen zuerst
/// die freien Plätze der Bibliotheken mit dem höchsten Faktor, der Rest kommt in das Lager mit dem höchsten Faktor.
/// `pieces` darf eine beliebige Einheit haben (piecesPerPlace: so viel ist 1 Stück), das Ergebnis hat dieselbe.
/// Beispiel: 30 Carved Bones (1 Punkt), 10 freie Plätze: 10 × 10 + 20 × 5 = 200 Zehntel. 30 Quipus (2 Punkte): 600
int64_t getTenthsOfNewMedia(const GamePlayer& player, GoodType medium, KnowledgeType type, int64_t pieces,
                            int64_t piecesPerPlace);

} // namespace civ

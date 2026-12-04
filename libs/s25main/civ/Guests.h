// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <vector>

class GameWorld;
class GameWorldBase;
class SerializedGameData;

namespace civ {

/// Gäste auf einem Wirt (Zivilisationsmodus). Ein Gast ist ein Kartenobjekt mit guest = true (rttr:AddMapObject), z.B.
/// Harz an einer Kiefer. Er sitzt auf einem Wirt (ausgewachsener Baum oder gewachsenes Kartenobjekt) statt auf einem
/// eigenen Knoten. Ein Sammler (collect = { object = "Resin" }) nimmt eine Einheit, der Wirt bleibt stehen. refill
/// Sekunden nach dem letzten Sammeln ist der Gast wieder voll (sizes Einheiten). Verschwindet der Wirt, ist auch der
/// Gast weg. Auf einem Wirt sitzt von jeder Art höchstens ein Gast.
class GuestList
{
public:
    struct Guest
    {
        /// Kartenobjekt (civ::Content::GetMapObject)
        uint8_t objIdx = 0;
        /// Einheiten, solange er sich wieder füllt (refillAt > 0)
        uint8_t amount = 0;
        /// GF, ab dem er wieder voll ist. 0: voll
        unsigned refillAt = 0;
    };

    bool empty() const { return guests_.empty(); }
    const std::vector<Guest>& Get() const { return guests_; }
    /// Sitzt der Gast hier (auch wenn er gerade leer ist)?
    bool Has(unsigned objIdx) const;
    /// Sitzt einer dieser Gäste hier?
    bool HasAny(const std::vector<unsigned>& objIndices) const;
    /// Neuer, voller Gast. Nichts, wenn es ihn schon gibt
    void Add(unsigned objIdx);
    /// Einheiten des Gastes jetzt (0: leer oder nicht da)
    unsigned GetAmount(unsigned objIdx, unsigned currentGF) const;
    /// Nimmt eine Einheit, danach füllt er sich wieder (refill ab jetzt). False: leer oder nicht da
    bool Take(unsigned objIdx, unsigned currentGF);
    /// Alle Gäste weg (der Wirt verschwindet)
    void Clear() { guests_.clear(); }

    /// Die Gäste mit mindestens einer Einheit, neben dem Fuß des Wirts (drawPt)
    void Draw(DrawPoint drawPt, unsigned currentGF) const;

    void Serialize(SerializedGameData& sgd) const;
    void Deserialize(SerializedGameData& sgd);

private:
    std::vector<Guest> guests_;
};

/// Die Gäste des Wirts am Knoten: ein ausgewachsener Baum, der steht (nicht gerade gefällt), oder ein gewachsenes
/// Kartenobjekt, das kein Gast ist. Sonst nullptr
GuestList* getHostGuests(GameWorldBase& world, MapPoint pt);
const GuestList* getHostGuests(const GameWorldBase& world, MapPoint pt);

/// Setzt Gäste auf den Wirt am Knoten nach den Regeln mit host (rttr:AddMapResource in world/mapgen.lua): Für jede
/// Regel, die den Wirt nennt und deren Gelände und Klima zum Knoten passen, bekommt er ihren Gast mit der
/// Wahrscheinlichkeit amount (Prozent, mal dem Gewicht des Klimas). Aufgerufen beim Start eines neuen Spiels und wenn
/// ein Wirt neu entsteht (ein Baum ist ausgewachsen, ein gepflanztes Kartenobjekt ist gewachsen). Nur im
/// Zivilisationsmodus
void addGuests(GameWorld& world, MapPoint pt);
/// addGuests auf allen Knoten (Start eines neuen Spiels). Unbekannte Gäste und Wirte stehen im Log
void addGuestsOnMap(GameWorld& world);

} // namespace civ

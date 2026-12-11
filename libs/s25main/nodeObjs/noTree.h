// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Guests.h"
#include "noCoordBase.h"

class FOWObject;
class SerializedGameData;
class GameEvent;

/// Stellt einen Baum dar
/*

Bäume können ausgewachsen sein oder noch wachsen in 3 Schritten, das gibt size an.
Wenn ein Baum gefällt wird, wird er vom Holzfäller gezeichnet.
Das Wachsen von Bäumen sieht so aus:

_______________|__|_________________|_| ...
  Warten      Wachsen   Warten    Wachsen

Es wird eine längere Zeit gewartet, dann wächst der Baum, dabei wird die nächste Stufe langsam eingeblendet.

 */
class noTree : public noCoordBase
{
    /// Der Holzfäller ist Experte in Sachen Baum :)
    // friend class nofWoodcutter;
    // friend class AIPlayerJH;
    // friend class AIInterface;

    /// Typ des Baumes (also welche Baumart)
    unsigned char type;
    /// Größe des Baumes (0-2, 3 = aufgewachsen!)
    unsigned char size;
    enum class State : uint8_t
    {
        Nothing,      // Baum steht einfach nur rum
        GrowingWait,  // Baum ist noch im Wachsstadium, hat aber gerade keinen "Wachstumsschub"
        GrowingGrow,  // Baum hat gerade den Wachstumsschub
        FallingWait,  // Baum wartet noch bis er umfällt
        FallingFall,  // Baum fällt gerade um
        FallingFallen // Baum ist schon umgefallen und liegt noch ne Weile da bis er abtransportiert wird
    } state;
    friend constexpr auto maxEnumValue(State) { return State::FallingFallen; }

    /// Wachsevent
    const GameEvent* event;
    /// Tier-Produier-Event
    const GameEvent* produce_animal_event;

    /// Produziert dieser Baum Tiere?
    bool produce_animals;
    /// Gäste auf dem Baum (Zivilisationsmodus, z.B. Harz), nur solange er ausgewachsen steht
    civ::GuestList guests_;
    /// Zählt gezeichnete Bäume innerhalb eines Zeichenvorgangs (so und soviel Vogelgezwitscher muss dann abgespielt
    /// werden)
    static unsigned short DRAW_COUNTER;

    /// Gibt Warte- und Wachsdauer der Bäume an
    static const unsigned WAIT_LENGTH = 835;
    static const unsigned GROWING_LENGTH = 15;

private:
    /// "Produziert" ein Tier
    void ProduceAnimal();

public:
    noTree(MapPoint pos, unsigned char type, unsigned char size);
    noTree(SerializedGameData& sgd, unsigned obj_id);

    ~noTree() override;

    void Destroy() override;
    void Serialize(SerializedGameData& sgd) const override;

    GO_Type GetGOT() const final { return GO_Type::Tree; }

    void Draw(DrawPoint drawPt) override;

    void HandleEvent(unsigned id) override;

    BlockingManner GetBM() const override { return BlockingManner::Tree; }

    /// Erzeugt von ihnen selbst ein FOW Objekt als visuelle "Erinnerung" für den Fog of War
    std::unique_ptr<FOWObject> CreateFOWObject() const override;
    /// Can this tree(type) produce wood? (Zivilisationsmodus: fällbare Arten aus civ::Content, sonst alle außer der
    /// Ananas)
    bool ProducesWood() const;
    /// Baumart (Nummer in civ::Content::GetTreeSpecies, 0..8 die eingebauten)
    unsigned GetSpecies() const { return type; }
    /// Return if this tree is fully grown
    bool IsFullyGrown() const { return size == 3; }
    /// Wachstumsstufe: 0 bis 2 wächst noch, 3 = ausgewachsen
    unsigned GetSize() const { return size; }
    /// Ausgewachsen und steht (wird nicht gerade gefällt): ein Wirt für Gäste
    bool IsStanding() const { return size == 3 && state == State::Nothing; }
    civ::GuestList& GetGuests() { return guests_; }
    const civ::GuestList& GetGuests() const { return guests_; }

    /// Vom Holzfäller aufgerufen: Wenn der Holzfäller anfängt und der Baum dann in einer bestimmten Zeit umfallen soll
    void FallSoon();
    /// Vom Holzfäller aufgerufen: Der Holzfäller hat seine Arbeit unterbrochen und der Baum soll doch nicht umfallen
    void DontFall();

    /// Setzt Draw-Counter auf 0
    static void ResetDrawCounter() { DRAW_COUNTER = 0; }
    /// Liest Draw-Counter aus
    static unsigned short QueryDrawCounter() { return DRAW_COUNTER; }
};

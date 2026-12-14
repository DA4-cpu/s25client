-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- KI des Zivilisationsmodus.
--
-- Expansionsliste (rttr:SetAIExpandingBuildings) entfallen (2026-12-14): Jedes Gebäude darf ein expandierender Auftrag
--   sein. Benötigte Aufträge entstehen nur noch aus dem Bedarf (etwas wird verbraucht oder verplant und ist nicht
--   herstellbar), alle anderen Aufträge sind expandierend (DESIGN.md, „Bedarf"). Ein Aufruf von
--   rttr:SetAIExpandingBuildings ist ein Ladefehler.

-- rttr:SetAIBasicEconomy{ { ... }, { ... } }
--   Grundwirtschaft in Stufen, die erste Stufe am wichtigsten. Innerhalb der benötigten und innerhalb der
--   expandierenden Aufträge kommen zuerst die Gebäude der ersten Stufe, dann die der zweiten, dann alle anderen.
--   Benötigt kommt immer vor expandierend. Ein Auftrag, der für einen anderen gebaut wird (z. B. das Sägewerk für
--   die Bretter einer Brauerei), rückt in seine eigene Stufe auf.
--rttr:SetAIBasicEconomy{
  --  { "Woodcutter", "Quarry", "Sawmill", "Forester" },
    --{ "IronMine", "CopperMine", "CoalMine", "Charburner", "Metalworks", "Copperworks", "Ironsmelter", "Armory", "Brewery" },
--}

rttr:SetAIBasicEconomy{
    { "Armory" },
    { "CoalMine"},
}

-- rttr:SetAIStartStockNoSurplus{ ... }
--   Waren, deren Startvorrat für die KI kein Überschuss ist. Liegt von ihnen mehr im Lager als die Schwelle, baut die
--   KI trotzdem keine Verbraucher dafür, solange der Startvorrat nicht aufgebraucht ist. So expandiert sie am Anfang
--   mit Holzfällern, Sägewerken und Steinbrüchen, statt den Vorrat nur zu verarbeiten.
--   Jeder Eintrag ist eine Tag-Abfrage wie bei den Eingängen der Werkstätten ("BasicBuildingMaterial" trifft Holz,
--   Bretter, Steine und Adobe). Gerechnet wird wie im Wirtschaftsplaner: Startvorrat übrig = beim Start eingelagert
--   minus seitdem verbraucht, je Ware und für eine Warengruppe als Summe ihrer Waren.
rttr:SetAIStartStockNoSurplus{ "BasicBuildingMaterial", "Fish", "Bread", "Meat" }

-- rttr:SetAIBuildingLimit{ base = ..., perArea = ..., areaSize = ... }
--   Höchstzahl der Gebäude je Typ (Holzfäller, Steinbruch, Sägewerk ...) für expandierende Aufträge:
--   base + perArea × (Land ÷ areaSize, abgerundet). Benötigte Aufträge lösen ein Problem und beachten sie nicht.
--   areaSize ist die Größe eines Gebiets in Landknoten (mindestens 1). Zum Umrechnen: Radius r um einen Punkt =
--   1 + 3 × r × (r + 1) Knoten, das Land eines Hauptquartiers (Radius 10) also 331 Knoten.
--   Beispiel mit base = 5, perArea = 1, areaSize = 500: Land 331 (Spielbeginn) → 5, Land 1000 → 7, Land 1600 → 8.
rttr:SetAIBuildingLimit{ base = 3, perArea = 1, areaSize = 631 }

-- rttr:SetAIStorageFull(Prozent)
--   Ab dieser Belegung aller Lager zusammen (capacity in workshops.lua) gilt das Lager für die KI als voll: Sie baut dann nur
--   noch benötigte Gebäude und bestellt ein weiteres Lagerhaus (das billigste erlaubte Lager, das alle Waren und
--   Personen aufnimmt).
rttr:SetAIStorageFull(90)

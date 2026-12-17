-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- KI des Zivilisationsmodus.
--
-- Zielplanung (2026-12-15, DESIGN.md „Zielplanung"): Die KI baut nur noch Gebäude, die einem Ziel dienen
--   (Baumaterial, Werkzeuge, Soldaten, Forschung, Wissenspunkte), direkt oder als Zulieferer eines solchen Gebäudes.
--   Die Reihenfolge ergibt sich aus den Zielen und aus den Ketten der Rezepte, nicht mehr aus Listen in dieser Datei.
--
-- Expansionsliste (rttr:SetAIExpandingBuildings) entfallen (2026-12-14). Ein Aufruf ist ein Ladefehler.

-- rttr:SetAIBasicEconomy{ { ... }, { ... } }
--   OHNE WIRKUNG seit der Zielplanung (2026-12-15). Früher: Grundwirtschaft in Stufen, die erste Stufe am wichtigsten.
--   Der Aufruf wird noch gelesen, damit ältere Dateien laden. Die Reihenfolge der Aufträge kommt jetzt aus den Zielen:
--   das wichtigere Ziel zuerst, innerhalb eines Ziels der Zulieferer vor dem Abnehmer. (Diese Liste kann entfernt werden)
rttr:SetAIBasicEconomy{
    { "Armory" },
    { "CoalMine"},
}

-- rttr:SetAIStartStockNoSurplus{ ... }
--   OHNE WIRKUNG seit der Zielplanung (2026-12-15). Früher: Waren, deren Startvorrat kein Überschuss ist (damit die KI
--   für den Startvorrat keine Verbraucher baut). Die Zielplanung baut keine Verbraucher für Überschüsse mehr.
rttr:SetAIStartStockNoSurplus{ "BasicBuildingMaterial", "Fish", "Bread", "Meat" }

-- rttr:SetAIBuildingLimit{ base = ..., perArea = ..., areaSize = ... }
--   OHNE WIRKUNG seit der Zielplanung (2026-12-15). Früher: Höchstzahl je Gebäudetyp für expandierende Aufträge. Die
--   Zahl der Gebäude kommt jetzt aus der Zielwirtschaft (Menge je Minute ÷ Leistung je Gebäude).
rttr:SetAIBuildingLimit{ base = 8, perArea = 1, areaSize = 631 }

-- rttr:SetAIStorageFull(Prozent)
--   Ab dieser Belegung aller Lager zusammen (capacity in workshops.lua) gilt das Lager für die KI als voll: Sie bestellt
--   dann ein weiteres Lagerhaus (das billigste erlaubte Lager, das alle Waren und Personen aufnimmt).
rttr:SetAIStorageFull(90)

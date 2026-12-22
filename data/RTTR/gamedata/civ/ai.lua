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
-- Grundwirtschaft (rttr:SetAIBasicEconomy) und Höchstzahl je Gebäudetyp (rttr:SetAIBuildingLimit) entfallen
--   (2026-12-22): Sie wirkten seit der Zielplanung nicht mehr. Ein Aufruf ist ein Ladefehler.

-- rttr:SetAIStartStockNoSurplus{ ... }
--   Waren, deren Startvorrat für die KI kein Überschuss ist (Tag-Abfragen). Was vom Startvorrat noch nicht verbraucht
--   ist, zählt sie bei ihnen nicht als Überschuss: Sie hält diese Waren nicht für reichlich, nur weil der Startvorrat
--   noch daliegt, und plant ihre Erzeuger trotzdem. Beispiel: 100 PineLog beim Start, 30 verbraucht: 70 zählen nicht.
rttr:SetAIStartStockNoSurplus{ "BasicBuildingMaterial", "Fish", "Bread", "Meat" }

-- rttr:SetAIStorageFull(Prozent)
--   Ab dieser Belegung aller Lager zusammen (capacity in workshops.lua) gilt das Lager für die KI als voll: Sie bestellt
--   dann ein weiteres Lagerhaus (das billigste erlaubte Lager, das alle Waren und Personen aufnimmt).
rttr:SetAIStorageFull(90)

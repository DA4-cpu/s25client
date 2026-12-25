-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- Lager im Zivilisationsmodus.
--
-- Die Kapazität der Lager steht in workshops.lua: warehouse = { capacity = N } in rttr:SetBuilding (Hauptquartier,
-- Lagerhaus, Hafen) bzw. in rttr:AddWorkshop (eigene Lager), dort auch, was "voll" bedeutet.

-- rttr:SetFlagWorkLimit(Anzahl)
--   Ein Arbeiter legt sein Produkt nur an die Flagge seines Gebäudes, wenn dort danach höchstens so viele Waren liegen
--   (eine Flagge fasst 8). Mit 7 bleibt ein Platz frei, damit Baumaterial noch durchkommt, wenn die Lager voll sind.
--   Liegen mehr Waren dort, wartet das Gebäude mit der Arbeit.
rttr:SetFlagWorkLimit(7)

-- rttr:SetFlagWaitLimit(Sekunden)
--   Ein Träger nimmt von einer Flagge zuerst die Ware mit der höchsten Transportpriorität. Liegt eine Ware dort aber
--   schon länger als so viele Sekunden (bei normaler Geschwindigkeit), geht sie vor, die älteste zuerst. So bleiben auf
--   vollen Straßen auch Waren mit niedriger Priorität (Werkzeuge, Setzlinge, Fasern) nicht für immer liegen.
--   Beispiel mit 60: An der Flagge liegen Boards (seit 5 Sekunden) und eine CopperSaw (seit 70 Sekunden). Der Träger
--   nimmt die CopperSaw, danach die Boards. Ohne diese Zeile zählt nur die Transportpriorität.
rttr:SetFlagWaitLimit(60)

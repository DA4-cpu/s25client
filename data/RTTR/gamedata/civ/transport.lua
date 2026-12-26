-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- Transport im Zivilisationsmodus (T84 "Transport und Träger").
--
-- Auf den Straßen stehen keine Träger. Wer eine Ware braucht, holt sie:
--   Arbeitsgebäude   Der Arbeiter geht nach einem vollständigen Arbeitsschritt (waitTime, workTime und waitAfterTime)
--                    selbst zur nächsten Quelle, wenn für den nächsten Schritt etwas fehlt. Quellen sind Lager und Waren
--                    ohne Ziel an einer Fahne, z. B. das Flour an der Fahne der Mill. Der Weg kostet Zeit zusätzlich.
--                    Kostet das Holen zu viel Arbeitszeit, stellt das Gebäude Träger ein. Sie holen, während der
--                    Arbeiter arbeitet, und helfen ihm, wenn sie nichts zu tragen haben.
--   Lagerträger      Die Träger der Lager bringen Baumaterial zu den Baustellen, Münzen und Rüstungen zu den
--                    Militärgebäuden, sammeln Waren ein, die niemand holt, und bringen Waren in andere Lager.
-- Träger sind freie Siedler (Helper) und brauchen kein Werkzeug. Das Spiel stellt sie nach Bedarf ein.
-- Wie viele Träger ein Gebäude höchstens hat, steht in workshops.lua (porters). Ohne Angabe rechnet das Spiel:
--   aufgerundet(Waren je Arbeitsschritt * 760 / (workTime + waitTime + waitAfterTime)), höchstens 3.
--   760 GF dauert ein Gang zu einer 18 Knoten entfernten Quelle und zurück. Beispiel Bakery: 1.8 Waren je Schritt, der
--   1070 GF dauert: 1.8 * 760 / 1070 = 1.3, also 2 Stellen.
--
-- rttr:SetTransport{ ... }   Entfernungen in Knoten, Zeiten in Sekunden bei normaler Geschwindigkeit
--   capacity      Waren, die jeder auf einem Gang trägt (1 bis 8). Technologien erhöhen die Zahl:
--                 unlocks = { transport = { capacity = 2 } } in techtree.lua
--   maxDistance   So weit geht jemand höchstens für eine Ware (einfache Strecke). Waren, die weiter weg liegen, bringen
--                 Lagerträger von Lager zu Lager näher
--   collectDelay  So lange bleibt ein Produkt an der Fahne für Käufer liegen, bevor ein Lagerträger es einsammelt
--   fullFlag      Fahnen mit mindestens so vielen Waren kommen beim Einsammeln zuerst dran
--   hireDelay     Wartet ein Auftrag so lange und ist kein Träger des Lagers frei, stellt es einen ein. Den ersten Träger
--                 stellt ein Lager sofort ein
--   lossLimit     Hat das Holen ein Arbeitsgebäude in 10 Minuten so viele Sekunden Arbeitszeit gekostet, stellt es einen
--                 Träger ein
--   assistDelay   Wartet ein Auftrag so lange, helfen freie Träger anderer Lager aus
--   detour        Größter Umweg, um eine weitere Ware mitzunehmen
--   helpSpeed     So viel Prozent schneller ist ein Arbeitsschritt je Träger, der bei seinem Beginn im Haus ist
rttr:SetTransport{
    capacity = 1,
    maxDistance = 100,
    collectDelay = 30,
    fullFlag = 6,
    hireDelay = 30,
    lossLimit = 30,
    assistDelay = 120,
    detour = 8,
    helpSpeed = 25,
}

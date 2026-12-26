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
--   aufgerundet(Gänge je Arbeitsschritt * 760 / (workTime + waitTime + waitAfterTime)), höchstens 3.
--   760 GF dauert ein Gang zu einer 18 Knoten entfernten Quelle und zurück. Gerechnet wird ohne Transportmittel. Beispiel:
--   Ein Gebäude braucht je Schritt 1.8 Waren mit Volumen 0.6, und ein Schritt dauert 400 GF. 3 Stück passen in einen Gang
--   (3 * 0.6 = 1.8, höchstens 2), also 0.6 Gänge je Schritt: 0.6 * 760 / 400 = 1.1, also 2 Stellen.
--
-- rttr:SetTransport{ ... }   Entfernungen in Knoten, Zeiten in Sekunden bei normaler Geschwindigkeit
--   capacity      Tragkraft: So viel Volumen trägt jeder auf einem Gang ohne Transportmittel (0.5 bis 100, höchstens
--                 2 Nachkommastellen)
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
    capacity = 2,
    maxDistance = 100,
    collectDelay = 30,
    fullFlag = 6,
    hireDelay = 30,
    lossLimit = 30,
    assistDelay = 120,
    detour = 8,
    helpSpeed = 25,
}

-------------------------------------------------------------------------------
-- Volumen der Waren (T85 "Transportmittel"): So viel Tragkraft braucht 1 Stück.
-- Beispiel: Tragkraft 2, Cabbage hat 0.6: 3 Stück je Gang (3 * 0.6 = 1.8). Ein Stamm hat 2: 1 Stück je Gang.
--
-- rttr:SetVolumes{ ... }   Werte von 0.05 bis 100 mit höchstens 2 Nachkommastellen
--   Zuerst gilt volume an der Ware (wares.lua), dann der erste passende Eintrag { tags = ..., volume = ... } dieser Liste,
--   dann tools für alle Werkzeuge (tools.lua), sonst default.
--   tags ist ein Tag oder eine Liste von Tags, die die Ware alle hat. Der Name einer Ware ist auch ein Tag.
-- Fahnen und Lager zählen weiter Stück, nicht Volumen.
-------------------------------------------------------------------------------
rttr:SetVolumes{
    default = 1,
    tools = 0.6,
    { tags = "Wood", volume = 2 }, -- alle Stämme
    { tags = "Stones", volume = 1.7 }, -- mit 1.7 trägt man im Tragegestell 2 Steine, im Korb 1
    -- kleine Dinge
    { tags = "Seed", volume = 0.2 },
    { tags = "Sapling", volume = 0.2 },
    { tags = "Coins", volume = 0.2 },
    { tags = "Arrow", volume = 0.2 },
    { tags = "Feathers", volume = 0.2 },
    { tags = "Wax", volume = 0.2 },
    { tags = "Stimulant", volume = 0.2 },
    { tags = "KnowledgeMedium", volume = 0.2 },
    { tags = "GeritzterKnochen", volume = 0.2 },
    -- Nahrung, Fasern, Häute und Klebstoffe
    { tags = "Grain", volume = 0.6 },
    { tags = "Fodder", volume = 0.6 },
    { tags = "Food", volume = 0.6 },
    { tags = "Ingredient", volume = 0.6 },
    { tags = "Flour", volume = 0.6 },
    { tags = "Fibers", volume = 0.6 },
    { tags = "Yarn", volume = 0.6 },
    { tags = "Skins", volume = 0.6 },
    { tags = "Leather", volume = 0.6 },
    { tags = "adhesive", volume = 0.6 },
    { tags = "fastener", volume = 0.6 },
    { tags = "Quicklime", volume = 0.6 },
    { tags = "Poultry", volume = 0.6 },
    { tags = "GuineaPig", volume = 0.6 },
    -- Ausrüstung der Soldaten
    { tags = "Weapon", volume = 0.6 },
    { tags = "Shield", volume = 0.6 },
    { tags = "Armor", volume = 0.6 },
}

-------------------------------------------------------------------------------
-- Transportmittel: Waren, mit denen eine Person mehr trägt.
--
-- rttr:AddTransportGear{ ... }
--   ware        Bezeichner der Ware (wares.lua). Ihr Volumen darf nicht größer sein als capacity in rttr:SetTransport,
--               sonst könnte niemand das erste Stück holen
--   capacity    So viel kommt zur Tragkraft einer Person dazu (0.1 bis 100, höchstens 2 Nachkommastellen)
--   durability  So viele Knoten kann man damit laufen (hin und zurück), dann ist es kaputt. Geht es unterwegs kaputt, endet
--               der Gang noch damit
--
-- Regeln:
--   Jedes Arbeitsgebäude hat dafür eigene Plätze: 1 für den Arbeiter und 1 je Stelle für Träger. Lager haben 1 je
--   eingestelltem Träger. Ein Arbeitsgebäude bestellt nur solche, die ihm Gänge sparen.
--   Bestellt wird erst bei Bedarf: wenn in den letzten 10 Minuten jemand losging, der mit einem Transportmittel mehr hätte
--   mitnehmen können, und keins frei war.
--   Passt die Ladung in die Hände, bleibt das Transportmittel im Gebäude und nutzt sich nicht ab. Sonst nimmt die Person
--   das kleinste, das reicht. Niemand benutzt zwei zugleich.
--   Ersatz wird bestellt, wenn nur noch so viel Prozent der Haltbarkeit übrig sind wie bei Werkzeugen (SetToolReorder in
--   tools.lua).
--   Eine Ware, die zu schwer für alle Leute eines Gebäudes ist (z. B. ein IronPlough für die GrainFarm), bringt ein
--   Lagerträger mit seinem Transportmittel.
-------------------------------------------------------------------------------
rttr:AddTransportGear{ ware = "Basket", capacity = 1, durability = 2000 }
rttr:AddTransportGear{ ware = "CarryingFrame", capacity = 1.5, durability = 3000 }
rttr:AddTransportGear{ ware = "Handcart", capacity = 2, durability = 4000 }

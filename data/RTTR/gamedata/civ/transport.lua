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
--   maxDistance   So weit gehen die Leute eines Arbeitsgebäudes höchstens für eine Ware (einfache Strecke). Was dort nicht zu
--                 finden ist, bringen Lagerträger. So weit die Bewohner für ihren Haushalt gehen, steht in population.lua
--                 (fetchDistance)
--   porterDistance  So weit geht ein Lagerträger höchstens (einfache Strecke, mindestens maxDistance): Lager versorgen eine
--                 ganze Gegend. Noch weiter entfernte Waren kommen von Lager zu Lager näher
--   collectDelay  So lange bleibt ein Produkt an der Fahne für Käufer liegen, bevor ein Lagerträger es einsammelt
--   fullFlag      Fahnen mit mindestens so vielen Waren kommen beim Einsammeln zuerst dran
--   hireDelay     Wartet ein Auftrag so lange und ist kein Träger des Lagers frei, stellt es einen ein. Den ersten Träger
--                 stellt ein Lager sofort ein
--   lossLimit     Hat das Holen ein Arbeitsgebäude in 10 Minuten so viele Sekunden Arbeitszeit gekostet, stellt es einen
--                 Träger ein
--   assistDelay   Wartet ein Auftrag so lange, helfen freie Träger anderer Lager aus
--   urgentDelay   Freie Siedler gehen zuerst an die anderen offenen Stellen, ein Lager bekommt seinen zweiten und jeden
--                 weiteren Träger zuletzt. Wartet sein ältester Auftrag aber schon so lange, bekommt es den nächsten freien
--                 Siedler vor allen anderen. Beispiel: 3 Boards für eine Baustelle warten seit 2 Minuten, alle Träger sind
--                 unterwegs
--   detour        Größter Umweg, um eine weitere Ware mitzunehmen
--   helpSpeed     So viel Prozent schneller ist ein Arbeitsschritt je Träger, der bei seinem Beginn im Haus ist
rttr:SetTransport{
    capacity = 2,
    maxDistance = 40,
    porterDistance = 200,
    collectDelay = 30,
    fullFlag = 6,
    hireDelay = 30,
    lossLimit = 30,
    assistDelay = 120,
    urgentDelay = 120,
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
    { tags = "KnowledgeMedium", volume = 0.4 },
    { tags = "GeritzterKnochen", volume = 0.2 },
    -- Nahrung, Fasern, Häute und Klebstoffe
    { tags = "Grain", volume = 0.6 },
    { tags = "Fodder", volume = 0.6 },
    { tags = "Forage", volume = 0.6 },
    { tags = "Food", volume = 0.6 },
    { tags = "Ingredient", volume = 0.6 },
    { tags = "Flour", volume = 2 },
    { tags = "Fibers", volume = 0.6 },
    { tags = "Yarn", volume = 0.5 },
    { tags = "Skins", volume = 1 },
    { tags = "Leather", volume = 1 },
    { tags = "adhesive", volume = 0.6 },
    { tags = "fastener", volume = 0.6 },
    { tags = "Quicklime", volume = 0.6 },
    { tags = "Poultry", volume = 1 },
    { tags = "GuineaPig", volume = 0.7 },
    { tags = "Rabbit", volume = 0.7 },
    { tags = "Cat", volume = 0.7 },
    { tags = "Pigeon", volume = 0.4 },
    -- Ausrüstung der Soldaten
    { tags = "Weapon", volume = 0.6 },
    { tags = "Shield", volume = 1.5 },
    { tags = "Armor", volume = 2 },
}

-------------------------------------------------------------------------------
-- Transportmittel: Waren, mit denen eine Person mehr trägt.
--
-- rttr:AddTransportGear{ ... }
--   ware        Bezeichner der Ware (wares.lua). Ihr Volumen darf nicht größer sein als capacity in rttr:SetTransport,
--               sonst könnte niemand das erste Stück holen
--   capacity    So viel kommt zur Tragkraft einer Person dazu (0.1 bis 100, höchstens 2 Nachkommastellen). Ohne capacity
--               trägt es nichts auf dem Rücken und braucht pull
--   speed       optional: So schnell geht die Person damit, in Prozent (25 bis 300, Standard 100)
--   durability  So viele Knoten kann man damit laufen (hin und zurück), dann ist es kaputt. Geht es unterwegs kaputt, endet
--               der Gang noch damit
--   fuel        optional: Futter oder Treibstoff. { tags = "Grain", amount = 1, per = 600 } heißt: 1 Ware mit dem Tag Grain je
--               600 gelaufene Knoten. tags wie bei den Eingängen, amount von 0.01 bis 100 (Standard 1), per von 1 bis 1000000
--   pull        optional: Es kann auch einen Wagen ziehen. { capacity = 10, speed = 70, fuel = { tags = "Wagon", per = 8000 } }
--               heißt: Mit Wagen kommen 10 zur Tragkraft dazu, das Tempo ist 70 %, und ein Wagen hält 8000 Knoten. fuel
--               kommt zum Futter (fuel daneben) dazu
--   animal      optional: "Donkey" = Ein Packesel trägt die Waren sichtbar neben der Person her
--   tint        optional: Farbe, mit der das Bild des Tiers multipliziert wird, z.B. 0xA07040
--
-- Regeln:
--   Jedes Arbeitsgebäude hat dafür eigene Plätze: 1 für den Arbeiter und 1 je Stelle für Träger. Lager haben 1 je
--   eingestelltem Träger. Ein Arbeitsgebäude bestellt nur solche, die ihm Gänge sparen.
--   Bestellt wird erst bei Bedarf: wenn in den letzten 10 Minuten jemand losging, der mit einem Transportmittel mehr hätte
--   mitnehmen können, und keins frei war.
--   Passt die Ladung in die Hände, bleibt das Transportmittel im Gebäude und nutzt sich nicht ab. Sonst nimmt die Person
--   das schnellste, das reicht, denn damit dauert der Gang am kürzesten, von gleich schnellen das kleinste. Beispiel:
--   Für 5 Volumen nimmt sie den Esel und nicht den langsameren Ochsen mit Wagen. Niemand benutzt zwei zugleich.
--   Wagen: Ein Zugtier geht mit Wagen, wenn einer da ist und die Ladung sonst nicht passt. Ein Gebäude hat höchstens 1 Wagen
--   als Vorrat. Ein Ox ohne Wagen bleibt im Stall.
--   Ersatz wird bestellt, wenn nur noch so viel Prozent der Haltbarkeit übrig sind wie bei Werkzeugen (SetToolReorder in
--   tools.lua).
--   Futter: Ein Gebäude mit einem Esel hat dafür einen eigenen Vorrat (4 Waren, bei hohem Verbrauch mehr). Seine Leute holen es
--   wie jeden Eingang. Lager nehmen es aus ihrem Bestand. Ein Esel geht nur mit, wenn das Futter für den längsten Gang reicht
--   (3 * porterDistance + 2 * detour = 616 Knoten, für einen Esel gut eine ganze Ware). Was er nicht frisst, kommt in den Vorrat zurück.
--   Ohne Futter geht die Person ohne ihn. Im Stall frisst er nichts.
--   Eine Ware, die zu schwer für alle Leute eines Gebäudes ist (z. B. ein IronPlough für die GrainFarm), bringt ein
--   Lagerträger mit seinem Transportmittel.
-------------------------------------------------------------------------------
rttr:AddTransportGear{ ware = "Basket", capacity = 1, durability = 2000 }
rttr:AddTransportGear{ ware = "CarryingFrame", capacity = 1.5, durability = 3000 }
rttr:AddTransportGear{ ware = "Handcart", capacity = 2, durability = 4000 }
-- Packtiere
rttr:AddTransportGear{ ware = "Donkey", capacity = 4, durability = 60000, fuel = { tags = "Forage", amount = 1, per = 600 },
    pull = { capacity = 6, fuel = { tags = "Wagon", amount = 1, per = 8000 } }, animal = "Donkey" }
rttr:AddTransportGear{ ware = "Horse", capacity = 3, speed = 150, durability = 50000, fuel = { tags = "Grain", amount = 1, per = 300 },
    pull = { capacity = 5, speed = 130, fuel = { tags = "Wagon", amount = 1, per = 8000 } }, animal = "Donkey", tint = 0xB07850 }
rttr:AddTransportGear{ ware = "Dromedary", capacity = 6, durability = 80000, fuel = { tags = "Forage", amount = 1, per = 1200 }, animal = "Donkey", tint = 0xF0D090 }
rttr:AddTransportGear{ ware = "BactrianCamel", capacity = 6, durability = 80000, fuel = { tags = "Forage", amount = 1, per = 900 }, animal = "Donkey", tint = 0xC09060 }
rttr:AddTransportGear{ ware = "Yak", capacity = 4, speed = 80, durability = 60000, fuel = { tags = "Forage", amount = 1, per = 900 },
    pull = { capacity = 10, speed = 70, fuel = { tags = "Wagon", amount = 1, per = 8000 } }, animal = "Donkey", tint = 0x605048 }
rttr:AddTransportGear{ ware = "Llama", capacity = 3, durability = 60000, fuel = { tags = "Forage", amount = 1, per = 1200 }, animal = "Donkey", tint = 0xE8D8B8 }
rttr:AddTransportGear{ ware = "Reindeer", capacity = 2, durability = 40000, fuel = { tags = "Forage", amount = 1, per = 900 }, animal = "Donkey", tint = 0xD0C8C0 }
-- Der Ochse zieht nur: langsam, aber er schafft am meisten. Beispiel Baustämme (Volumen 2): zu Fuß 1 je Gang, mit Esel 3,
-- mit Ochse und Wagen 6
rttr:AddTransportGear{ ware = "Ox", durability = 60000, fuel = { tags = "Forage", amount = 1, per = 600 },
    pull = { capacity = 10, speed = 70, fuel = { tags = "Wagon", amount = 1, per = 8000 } }, animal = "Donkey", tint = 0x906848 }

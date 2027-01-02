-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

--[[
Werkzeugreform im Zivilisationsmodus.

Sobald hier mindestens ein Material steht, gilt:
  - Jeder freie Helfer kann ohne Werkzeug einen Beruf in einem Gebäude annehmen. Kommt ein Arbeiter ins Lager zurück,
    ist er wieder Helfer. Nur Bauarbeiter, Planierer, Geologe und Späher brauchen weiter ihr Werkzeug im Lager.
  - Die Werkzeuge liegen in den Gebäuden (eigener Werkzeugplatz neben Eingang und Ausgang). Jedes Gebäude bestellt
    seine Werkzeuge selbst aus den Lagern.
  - Bei jedem Arbeitsschritt nutzen sich alle Werkzeuge im Gebäude um 1 ab. Bei 0 ist das Werkzeug kaputt.
  - Arbeitstempo des Gebäudes in Prozent = baseSpeed + speed aller Werkzeuge im Gebäude. 100 = bisheriges Tempo,
    0 = das Gebäude arbeitet nicht.
  - Zum Spielstart werden die Arbeiter im Hauptquartier zu Helfern, ihre Werkzeuge kommen als Waren ins Lager.
Ohne Material in dieser Datei bleibt alles beim alten Werkzeugsystem.

rttr:AddToolMaterial{...}: Material der Werkzeuge
  name      Bezeichner. Nur A-Z, a-z, 0-9 und _.
  title     Anzeigename
  Höchstens 1000 Materialien, die Reihenfolge ist egal. Das Material hat keine Wirkung im Spiel:
  Ein Gebäude bestellt von den Werkzeugen im Lager immer das, mit dem es am meisten Warenwert je Minute herstellt, bei
  gleichem Nutzen das haltbarere (DESIGN.md "Werkzeuge nach Nutzen").

rttr:AddTool{...}: macht eine Ware (eingebaut oder aus wares.lua) zum Werkzeug
  ware        Bezeichner der Ware
  material    Bezeichner des Materials
  durability  Haltbarkeit in Arbeitsschritten
  speed       Bonus auf das Arbeitstempo in Prozent
  outputRatio optional (Standard 0): Bonus auf die Waren pro Arbeitsschritt des Gebäudes (siehe outputRatio in
              workshops.lua), -8 bis 8, auch negativ. Zählt, solange das Werkzeug in Gebrauch ist. Zwei Formen:
              outputRatio = 0.5             +0.5 für alle Produkte des Gebäudes
              outputRatio = { Sword = 0.5, Copper = -0.2 }   nur für die Produkte mit diesem Tag (ein Produkt mit
                                            beiden Tags bekommt beides: +0.3)
              Die Summe des Gebäudes bleibt zwischen 0 und 8.
  inputRatio  optional (Standard 0): Änderung der Waren je Arbeitsschritt der Eingänge (amount in workshops.lua), -99
              bis 99, auch Kommazahlen. Zwei Formen:
              inputRatio = -0.2             0.2 Waren weniger je Schritt bei jedem Eingang
              inputRatio = { Coal = -0.25 } nur bei den Eingängen, deren Waren alle diesen Tag haben (ein Eingang
                                            { tags = "Food" } mit Fisch, Fleisch, Brot nur bei einem Tag, den alle drei
                                            haben)
              Ein Eingang braucht dann mindestens 0 (0 = er braucht nichts) und höchstens so viele, wie er Plätze hat.
              Eingebaute Minen (mehrere Nahrungsplätze, eine beliebige Nahrung je Schritt) beachten inputRatio nicht.
  fuel        optional: Verbrauch, z.B. fuel = { tags = "Coal", amount = 1, per = 20 } = 1 Coal je 20 Arbeitsschritte.
              Das Gebäude hat dafür einen eigenen Vorrat (4 Waren, bei hohem Verbrauch mehr) und holt ihn wie einen
              Eingang. Ohne Vorrat wirkt das Werkzeug nicht und nutzt sich nicht ab, das Gebäude arbeitet weiter wie ohne
              dieses Werkzeug. Bis jetzt braucht kein Werkzeug Treibstoff.
  Der Werkzeugtyp ergibt sich aus den Tags der Ware: Eine neue Ware "CopperAxe" mit kind = "Axe" zählt überall als
  Axt, wo in tools (workshops.lua) "Axe" steht.

Werkzeuge der Gebäude und ihr Tempo ohne Werkzeug: tools in workshops.lua, z.B.
  tools = { baseSpeed = 25, tools = { "Axe" } } (rttr:SetBuilding für die eingebauten Gebäude, rttr:AddWorkshop für die
  Werkstätten). baseSpeed = Arbeitstempo ohne Werkzeug in Prozent (Standard 0), tools = Werkzeugtypen als
  Tag-Abfragen, höchstens 4. Waren pro Arbeitsschritt: outputRatio, ebenfalls in workshops.lua.

rttr:SetToolReorder(n): Ein Ersatzwerkzeug wird bestellt, sobald das Werkzeug nur noch n Prozent seiner Haltbarkeit
  hat. Es wartet im Gebäude, bis das alte kaputt ist.
]]
-- Steinzeit
rttr:AddToolMaterial{ name = "Wood", title = "Wood" }

rttr:AddTool{ ware = "Bow",      material = "Wood", durability = 50, speed = 45 } 
rttr:AddTool{ ware = "Rollingpin",     material = "Wood", durability = 50, speed = 20 } 
rttr:AddTool{ ware = "RodAndLine",        material = "Wood", durability = 50, speed = 45 } 
rttr:AddTool{ ware = "WoodenHammer",        material = "Wood", durability = 50, speed = 9.5, outputRatio = 0.095 } 
rttr:AddTool{ ware = "WoodenSpindle",        material = "Wood", durability = 50, speed = 20 } 
rttr:AddTool{ ware = "WoodenBucket",        material = "Wood", durability = 50, speed = 20 } 
rttr:AddTool{ ware = "Handcart",        material = "Wood", durability = 50, speed = 25 }
rttr:AddTool{ ware = "WoodenPress",        material = "Wood", durability = 50, speed = 25 } -- kommt in der Antike
rttr:AddTool{ ware = "Boat",        material = "Wood", durability = 50, speed = 0, outputRatio = 0.2 } 
rttr:AddTool{ ware = "WoodenArrow", material = "Wood", durability = 25, speed = 10 } -- Pfeil mit Federn
rttr:AddTool{ ware = "Torch",       material = "Wood", durability = 25, speed = 20 } -- Licht der Minen
rttr:AddTool{ ware = "Bellows",     material = "Wood", durability = 100, speed = 0, outputRatio = 0.35 } -- kommt in die Antike

rttr:AddToolMaterial{ name = "Bone", title = "Bone" }

rttr:AddTool{ ware = "BoneWedge",  material = "Bone", durability = 50, speed = 11, outputRatio = 0.11 }  
rttr:AddTool{ ware = "BoneSpear", material = "Bone", durability = 50, speed = 11, outputRatio = 0.11 } 
rttr:AddTool{ ware = "BoneArrow", material = "Bone", durability = 25, speed = 11, outputRatio = 0 } 
rttr:AddTool{ ware = "BoneAwl", material = "Bone", durability = 50, speed = 11, outputRatio = 0.11 } 
rttr:AddTool{ ware = "BoneLissoirs", material = "Bone", durability = 50, speed = 11, outputRatio = 0.11 } 
rttr:AddTool{ ware = "BonePickAxe", material = "Bone", durability = 50, speed = 11, outputRatio = 0.11 } 

rttr:AddToolMaterial{ name = "Flint", title = "Flint" }

rttr:AddTool{ ware = "FlintWedge",  material = "Flint", durability = 100, speed = 14, outputRatio = 0.14 }  
rttr:AddTool{ ware = "FlintSpear", material = "Flint", durability = 100, speed = 14, outputRatio = 0.14 } 
rttr:AddTool{ ware = "FlintArrow", material = "Flint", durability = 50, speed = 14, outputRatio = 0 } 
rttr:AddTool{ ware = "FlintScythe", material = "Flint", durability = 100, speed = 14, outputRatio = 0.14 } 
rttr:AddTool{ ware = "FlintAxe", material = "Flint", durability = 100, speed = 14, outputRatio = 0.14 } 

rttr:AddToolMaterial{ name = "Quartzite", title = "Quartzite" }

rttr:AddTool{ ware = "QuartziteWedge",  material = "Quartzite", durability = 100, speed = 12, outputRatio = 0.12 }  
rttr:AddTool{ ware = "QuartziteSpear", material = "Quartzite", durability = 100, speed = 12, outputRatio = 0.12 } 
rttr:AddTool{ ware = "QuartziteArrow", material = "Quartzite", durability = 50, speed = 12, outputRatio = 0 } 
rttr:AddTool{ ware = "QuartziteScythe", material = "Quartzite", durability = 100, speed = 12, outputRatio = 0.12 } 
rttr:AddTool{ ware = "QuartziteAxe", material = "Quartzite", durability = 100, speed = 12, outputRatio = 0.12 } 

rttr:AddToolMaterial{ name = "Rock", title = "Rock" }

rttr:AddTool{ ware = "RockWedge",  material = "Rock", durability = 100, speed = 12, outputRatio = 0.12 }  
rttr:AddTool{ ware = "RockSpear", material = "Rock", durability = 100, speed = 12, outputRatio = 0.12 } 
rttr:AddTool{ ware = "RockArrow", material = "Rock", durability = 50, speed = 12, outputRatio = 0 } 
rttr:AddTool{ ware = "RockScythe", material = "Rock", durability = 100, speed = 12, outputRatio = 0.12 } 
rttr:AddTool{ ware = "RockAxe", material = "Rock", durability = 100, speed = 12, outputRatio = 0.12 } 
rttr:AddTool{ ware = "Grindstone", material = "Rock", durability = 100, speed = 25, outputRatio = 0 } -- Mill und ObsidianWorkshop
rttr:AddTool{ ware = "SoapstoneMold", material = "Rock", durability = 100, speed = 0, outputRatio = 0.25 } -- Gussform wie die ClayMold, hält doppelt so lange

rttr:AddToolMaterial{ name = "Jade", title = "Jade" }

rttr:AddTool{ ware = "JadeWedge", material = "Jade", durability = 150, speed = 14, outputRatio = 0.14 } -- so gut wie Flint, hält länger
rttr:AddTool{ ware = "JadeAxe", material = "Jade", durability = 150, speed = 14, outputRatio = 0.14 }

-- Kupferzeit
rttr:AddToolMaterial{ name = "Clay", title = "Clay" }

rttr:AddTool{ ware = "ClayMold",  material = "Clay", durability = 50, speed = 0, outputRatio = 0.25 }  
rttr:AddTool{ ware = "ClayCrucible", material = "Clay", durability = 30, speed = 12, outputRatio = 0.12 } -- Schmelztiegel

rttr:AddToolMaterial{ name = "Plant", title = "Plant" }

rttr:AddTool{ ware = "Calabash", material = "Plant", durability = 50, speed = 20 } -- Eimer wie der WoodenBucket
rttr:AddTool{ ware = "FishingNet", material = "Plant", durability = 60, speed = 0, outputRatio = 0.30 } -- Netz des Fischers
-- Genussmittel der Minen (Tag Stimulant): 10 Arbeitsschritte lang schneller, dann verbraucht. Ohne sie arbeitet die Mine wie sonst. 
rttr:AddTool{ ware = "KolaNut", material = "Plant", durability = 10, speed = 20 }
rttr:AddTool{ ware = "Cacao", material = "Plant", durability = 10, speed = 20 }
rttr:AddTool{ ware = "TeaLeaves", material = "Plant", durability = 10, speed = 20 }
rttr:AddTool{ ware = "CocaLeaves", material = "Plant", durability = 10, speed = 20 }

rttr:AddToolMaterial{ name = "Copper", title = "Copper" }

rttr:AddTool{ ware = "CopperTongs",      material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 }
rttr:AddTool{ ware = "CopperHammer",     material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 }
rttr:AddTool{ ware = "CopperAxe",        material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } 
rttr:AddTool{ ware = "CopperSaw",        material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } -- Säge
rttr:AddTool{ ware = "CopperPickAxe",    material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } -- Spitzhacke
--rttr:AddTool{ ware = "CopperShovel",     material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } -- Schaufel
rttr:AddTool{ ware = "CopperScythe",     material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } 
rttr:AddTool{ ware = "CopperCleaver",    material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } 
rttr:AddTool{ ware = "CopperKnife",    material = "Copper", durability = 100, speed = 20, outputRatio = 0.20 } 
rttr:AddTool{ ware = "CopperSpear",    material = "Copper", durability = 100, speed = 17, outputRatio = 0.17 } 
rttr:AddTool{ ware = "CopperArrow",    material = "Copper", durability = 50, speed = 22 } -- Pfeile des Jägers gehen schnell verloren

rttr:AddToolMaterial{ name = "Bronze", title = "Bronze" }

rttr:AddTool{ ware = "BronzeTongs",      material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Zange
rttr:AddTool{ ware = "BronzeHammer",     material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Hammer
rttr:AddTool{ ware = "BronzeAxe",        material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Axt
rttr:AddTool{ ware = "BronzeSaw",        material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Säge
rttr:AddTool{ ware = "BronzePickAxe",    material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Spitzhacke
rttr:AddTool{ ware = "BronzeShovel",     material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Schaufel
rttr:AddTool{ ware = "BronzeCrucible",   material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Schmelztiegel
rttr:AddTool{ ware = "BronzeScythe",     material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Sense
rttr:AddTool{ ware = "BronzeCleaver",    material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 } -- Beil
rttr:AddTool{ ware = "BronzePlough",    material = "Bronze", durability = 150, speed = 56, outputRatio = 0 }
rttr:AddTool{ ware = "BronzeKnife",    material = "Bronze", durability = 150, speed = 25, outputRatio = 0.25 }
rttr:AddTool{ ware = "BronzeSpear",    material = "Bronze", durability = 150, speed = 20, outputRatio = 0.20 }
rttr:AddTool{ ware = "BronzeArrow",    material = "Bronze", durability = 75, speed = 28 }

rttr:AddToolMaterial{ name = "Obsidian", title = "Obsidian" }

rttr:AddTool{ ware = "ObsidianAxe",        material = "Obsidian", durability = 50, speed = 25, outputRatio = 0.25 } 
rttr:AddTool{ ware = "ObsidianSaw",        material = "Obsidian", durability = 50, speed = 25, outputRatio = 0.25 }
rttr:AddTool{ ware = "ObsidianScythe",     material = "Obsidian", durability = 50, speed = 25, outputRatio = 0.25 }
rttr:AddTool{ ware = "ObsidianCleaver",    material = "Obsidian", durability = 50, speed = 25, outputRatio = 0.25 } 
rttr:AddTool{ ware = "ObsidianKnife",    material = "Obsidian", durability = 50, speed = 25, outputRatio = 0.25 } 
rttr:AddTool{ ware = "ObsidianSpear",    material = "Obsidian", durability = 50, speed = 20, outputRatio = 0.20 } 
rttr:AddTool{ ware = "ObsidianArrow",    material = "Obsidian", durability = 25, speed = 28 }


rttr:AddToolMaterial{ name = "Iron", title = "Iron" }

rttr:AddTool{ ware = "IronTongs",  material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronHammer", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronAxe",    material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronSaw",    material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronPickAxe", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronShovel", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronCrucible", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronScythe", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronCleaver", material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }  
rttr:AddTool{ ware = "IronPlough",    material = "Iron", durability = 200, speed = 69, outputRatio = 0 }
rttr:AddTool{ ware = "IronKnife",    material = "Iron", durability = 200, speed = 30, outputRatio = 0.30 }
rttr:AddTool{ ware = "IronArrow",    material = "Iron", durability = 30, speed = 35 }


rttr:AddToolMaterial{ name = "Animal", title = "Animal" }

rttr:AddTool{ ware = "Dog", material = "Animal", durability = 200, speed = 15, outputRatio = 0.25 } -- Jagdhund und Hirtenhund
rttr:AddTool{ ware = "Cat", material = "Animal", durability = 300, speed = 0, outputRatio = 0.10 } -- Mühle und Brauerei: Mäuse fressen weniger Getreide


rttr:SetToolReorder(15)

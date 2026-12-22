-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

--[[
Nebenprodukte im Zivilisationsmodus.

rttr:AddByproduct{...} gibt einem Produktionsgebäude ein Nebenprodukt: Jedes Mal, wenn der Arbeiter ein Produkt an die
Flagge bringt, legt er das Nebenprodukt mit dazu (z.B. Jäger: Fleisch + Knochen).
  building    Gebäude: eingebautes Produktionsgebäude (Bezeichner wie in techtree.lua) oder Werkstatt aus workshops.lua
  ware        Tag-Abfrage des Nebenprodukts, muss genau eine Ware treffen (z.B. "Bones")
  amount      optional (Standard 1): Nebenprodukte pro Produkt, über 0 bis 7, auch Kommazahlen. 0.9 = 9 von 10
              Produkten bringen eins mit, 1.5 = abwechselnd 1 und 2. Der Anteil unter 1 wird je Gebäude angespart wie
              outputRatio (workshops.lua): Jedes Produkt legt amount auf den Sparwert, jedes volle 1 ist ein
              Nebenprodukt, der Rest bleibt. Beispiel 0.9: Das 1. Produkt bringt keins (0.9 angespart), das 2. bis
              10. je eins (1.8 - 1 = 0.8 bleiben, ... , 1.0 - 1 = 0), dann von vorn.
  per         optional: nur für diese Produkte (Tag-Abfrage, z.B. "Meat"). Ohne: für jedes Produkt des Gebäudes
  technology  optional: erst nachdem der Spieler diese Technologie erforscht hat (Bezeichner aus techtree.lua)
  tree        optional, nur beim Holzfäller: nur wenn er einen Baum dieser Baumart gefällt hat. Eine Baumart oder eine
              Liste, z.B. "Birch" oder { "Pine", "Fir" } (Baumarten: mapobjects.lua, Bäume)

Der Arbeiter legt Produkt und Nebenprodukte gemeinsam ab. Ist an der Flagge nicht genug Platz für alle, wartet er
wie sonst auch, bis genug Platz frei ist. Pro Gebäude sind höchstens 7 Nebenprodukte möglich (eine Flagge fasst 8 Waren).
Mehrere rttr:AddByproduct für dasselbe Gebäude sind erlaubt. Nebenprodukte verschiedener Baumarten fallen nie zusammen
an: Für die Grenze zählen die Nebenprodukte ohne tree und die der Baumart mit den meisten.
]]

-- byproducts.lua soll entfallen und man soll in workshops.lua bei den outputs einstellen können, ob diese Ware als Nebenprodukt anfällt. 

-- Knochen-Kette (Schritt 4a), Entscheidung des Nutzers: Jäger 1 Knochen pro Tier, Fleischerei 1 Knochen pro Schinken
-- (also pro Fleisch), beides erst nach der Knochen-Technologie.
rttr:AddByproduct{ building = "Hunter", ware = "Bones", amount = 1, technology = "bone_carving" }
rttr:AddByproduct{ building = "Slaughterhouse", ware = "Bones", amount = 1, technology = "bone_carving" }
rttr:AddByproduct{ building = "Farm", ware = "Thatch", amount = 1, technology = "agriculture" }
rttr:AddByproduct{ building = "Farm", ware = "WheatSeed", amount = 1, technology = "agriculture" }

rttr:AddByproduct{ building = "CornFarm", ware = "CornSeed", amount = 1}
rttr:AddByproduct{ building = "CabbageFarm", ware = "CabbageSeed", amount = 1}

rttr:AddByproduct{ building = "PapyrusFarm", ware = "PapyrusSeed", amount = 1}
rttr:AddByproduct{ building = "ReedFarm", ware = "ReedSeed", amount = 1}
rttr:AddByproduct{ building = "HempFarm", ware = "HempSeed", amount = 1}
rttr:AddByproduct{ building = "LinFarm", ware = "LinSeed", amount = 1}
rttr:AddByproduct{ building = "PotatoFarm", ware = "PotatoSeed", amount = 1}
rttr:AddByproduct{ building = "TomatoFarm", ware = "TomatoSeed", amount = 1}
rttr:AddByproduct{ building = "KangarooGrassFarm", ware = "KangarooGrassSeed", amount = 1}
rttr:AddByproduct{ building = "OldWorldCottonFarm", ware = "OldWorldCottonSeed", amount = 1}
rttr:AddByproduct{ building = "NewWorldCottonFarm", ware = "NewWorldCottonSeed", amount = 1}
rttr:AddByproduct{ building = "WarrigalGreensFarm", ware = "WarrigalGreensSeed", amount = 1}

rttr:AddByproduct{ building = "SheepFarm", ware = "SheepWool", amount = 1}
rttr:AddByproduct{ building = "CowFarm", ware = "CowMilk", amount = 1}
rttr:AddByproduct{ building = "CowFarm", ware = "CowSkin", amount = 0.3} --vorrübergehend bis Slaughterhaus die möglichkeit hat je nach Inputware den Output zu wählen
rttr:AddByproduct{ building = "SealHunter", ware = "Meat", amount = 1} 

rttr:AddByproduct{ building = "Kitchen", ware = "WoodenBucket", amount = 0.9}
rttr:AddByproduct{ building = "PigFarm", ware = "WoodenBucket", amount = 0.9}
rttr:AddByproduct{ building = "Brewery", ware = "WoodenBucket", amount = 0.9}
rttr:AddByproduct{ building = "Vineyard", ware = "WoodenBucket", amount = 0.9}
rttr:AddByproduct{ building = "PapyrusPress", ware = "WoodenBucket", amount = 0.9}
rttr:AddByproduct{ building = "Bakery", ware = "WoodenBucket", amount = 0.4}


-- Holzfäller: der Setzling der gefällten Baumart (der Förster pflanzt ihn wieder) und Rinde bzw. Bast einzelner Arten
rttr:AddByproduct{ building = "Woodcutter", ware = "PineSapling", tree = "Pine" }
rttr:AddByproduct{ building = "Woodcutter", ware = "BirchSapling", tree = "Birch" }
rttr:AddByproduct{ building = "Woodcutter", ware = "OakSapling", tree = "Oak" }
rttr:AddByproduct{ building = "Woodcutter", ware = "Palm1Sapling", tree = "Palm1" }
rttr:AddByproduct{ building = "Woodcutter", ware = "Palm2Sapling", tree = "Palm2" }
rttr:AddByproduct{ building = "Woodcutter", ware = "PineappleSapling", tree = "Pineapple" }
rttr:AddByproduct{ building = "Woodcutter", ware = "CypressSapling", tree = "Cypress" }
rttr:AddByproduct{ building = "Woodcutter", ware = "CherrySapling", tree = "Cherry" }
rttr:AddByproduct{ building = "Woodcutter", ware = "FirSapling", tree = "Fir" }
rttr:AddByproduct{ building = "Woodcutter", ware = "LindenSapling", tree = "Linden" }
rttr:AddByproduct{ building = "Woodcutter", ware = "BirchBark", tree = "Birch" }
rttr:AddByproduct{ building = "Woodcutter", ware = "LindenBast", tree = "Linden" }

-- Honigsammler: Bienenwachs mit jedem Honig
rttr:AddByproduct{ building = "HoneyCollector", ware = "Beeswax" }

--[[
Objekte auf der Karte, die eine Werkstatt einsammeln oder anbauen kann (wie der Steinmetz die Steinhaufen oder der
Bauer das Getreide), z.B. Lehmvorkommen.
rttr:AddMapObject{...}:
  name   Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird in workshops.lua (collect, plant), in mapgen.lua (object) und in
         Karten und Spielständen verwendet.
  title  Anzeigename
  sizes  optional (Standard 6): Anzahl der Größen = Waren in einem vollen Objekt (1 bis 16). Jedes Einsammeln macht es
         eine Größe kleiner, nach der kleinsten verschwindet es (mit regrow bleibt es leer stehen, siehe unten).
  look   Platzhaltergrafik, bis es eigene Bilder gibt: "Granite1" oder "Granite2" (die beiden Steinhaufen) oder eine
         Baumart (siehe "Bäume" unten, z.B. "Oak"). Bei einer Baumart ist die größte Größe der ausgewachsene Baum, die
         kleineren Größen sind die 3 Wachstumsstufen eines jungen Baums (gleichmäßig auf die Größen verteilt).
  tint   optional: Die Platzhaltergrafik wird mit dieser Farbe eingefärbt, z.B. 0xC08050 (braun). Standard: unverändert
  guest  optional (Standard false): true macht das Objekt zu einem Gast. Ein Gast sitzt auf einem Wirt (ausgewachsener
         Baum oder gewachsenes Kartenobjekt) statt auf einem eigenen Knoten, z.B. Harz an einer Kiefer. sizes ist die
         Menge seiner Ressourcen, wenn er voll ist. Ein Sammler (collect = { object = "ResinDeposit" }) geht zu einem
         Wirt mit diesem Gast, nimmt 1 Einheit und lässt den Wirt stehen. Gezeichnet wird er neben dem Fuß des Wirts
         (Platzhalter wie oben, nur solange er mindestens 1 Einheit hat). Verteilt werden Gäste mit rttr:AddMapResource
         und host (world/mapgen.lua). Gäste werden nicht gepflanzt (kein growTime) und stehen nicht in Karten.
  refill nur bei Gästen, Pflicht: Sekunden (1 bis 3600), bis der Gast nach dem letzten Sammeln wieder voll ist.
  growTime  optional: Sekunden, bis ein gepflanztes Objekt ausgewachsen ist. Nötig, damit eine Plantage
         (workshops.lua, plant) das Objekt anbauen kann. Ein gepflanztes Objekt beginnt mit der kleinsten Größe und
         wächst gleichmäßig bis plantSize. Erst dann kann es geerntet werden (auch von Sammlern).
         Die Zeit gilt für bestes Klima (100 % Wachstum). An einem schlechteren Platz dauert es länger, z.B. bei 50 %
         doppelt so lang (workshops.lua, rttr:SetPlantGrowth).
  plantSize optional (Standard: sizes): Größe eines ausgewachsenen gepflanzten Objekts = Waren, die es bringt.
  regrow optional: Sekunden (1 bis 3600), bis an einem natürlichen Vorkommen 1 Ware nachwächst. Nicht bei Gästen.
         Beispiel WheatDeposit mit regrow = 200: Ein wildes Weizenfeld hat am Anfang bis zu 3 Waren. Sind alle geerntet,
         bleibt es leer stehen (Bild: halb durchsichtig oder Leer.png, Tooltip "WheatDeposit 0/3 (empty, regrowing)").
         Alle 200 Sekunden kommt 1 Ware dazu, bis es wieder so viele sind wie am Anfang des Spiels. Die Zeit beginnt mit
         dem ersten Ernten und läuft weiter, während geerntet wird. Bei Pflanzen, die eine Plantage anbauen kann, gilt
         die Zeit für bestes Klima: Bei 50 % Wachstum dauert es doppelt so lang (wie growTime).
         Ein leeres Vorkommen versperrt nichts: Gebäude, Fahnen und Straßen dürfen darauf gebaut werden, Plantagen,
         Förster, Bauer, Winzer und Köhler dürfen darauf pflanzen (sie nehmen es erst, wenn es in ihrem ganzen Umkreis
         keinen anderen Platz gibt). Danach ist das Vorkommen endgültig weg.
         Felder, die eine Plantage gepflanzt hat, wachsen nicht nach: Sie verschwinden mit der letzten Ware.
         Ohne regrow verschwindet auch ein natürliches Vorkommen mit der letzten Ware (z.B. Lehm).

  overbuild  optional (Standard false), nicht bei Gästen: true heißt, das Vorkommen verhindert keinen Bau. Gebäude, Fahnen und
         Straßen dürfen darauf und direkt daneben gebaut werden, auch wenn es Waren hat. Steht etwas darauf, ist das
         Vorkommen mit seinen Waren endgültig weg. Beispiel: Auf einem wilden Weizenfeld mit 3 Waren darf eine Barracks
         stehen, die 3 Weizen sind verloren. Plantagen, Förster, Bauer, Winzer und Köhler dürfen es nicht ersetzen.
         Felder, die eine Plantage gepflanzt hat, sind geschützt. Bei false versperrt ein Vorkommen mit Waren seinen
         Knoten, und direkt daneben sind nur Fahnen und Straßen möglich (z.B. Lehm).
         Die KI baut nicht auf solche Vorkommen, solange sie Waren haben, denn von ihnen kommt das erste Saatgut.

rttr:SetFishGrounds{...}: Fischgründe (Knoten im Wasser, an denen der Fischer fischt). Am Anfang hat jeder 4 Fische.
  regrow Pflicht: Sekunden (1 bis 3600), bis an einem Fischgrund 1 Fisch nachwächst, bis es wieder 4 sind. Auch ein
         leergefischter Fischgrund erholt sich. Ohne rttr:SetFishGrounds wachsen Fische nicht nach (wie im Original).

Wo eine Plantage ein Objekt pflanzen kann, legen die Regeln in world/mapgen.lua fest (rttr:AddMapResource mit diesem
Objekt): dort, wo es auch natürlich wächst (terrain, temperature, humidity, height und weights mit Faktor 0), aber
ohne die Zonen. Gibt es keine Regel, wächst es auf jedem Land. Temperatur, Feuchtigkeit und Höhe kennt das Spiel nur
auf erzeugten Karten (Zufallskarte); auf anderen Karten zählt nur das Terrain (kleine Gewässer sind dort Seen, Flüsse
gibt es dort nicht).

Eigene Grafiken: siehe data/RTTR/assets/civ/LIESMICH.txt (Ordner mit dem Bezeichner als Namen).

WICHTIG für Karten und Spielstände: Neue Objekte immer hinten anfügen, bestehende nicht löschen, umbenennen oder
umsortieren. Es sind höchstens 256 Objekte möglich.
Ohne Zivilisationsmodus gibt es diese Objekte im Spiel nicht (sie werden beim Laden der Karte weggelassen).
]]

-------------------------------------------------------------------------------
-- Lehm (Konzept: Rohstoff auf der Karte wie Bäume und Steinhaufen, Abbau wie beim Steinbruch)
-------------------------------------------------------------------------------

rttr:AddMapObject{ name = "LoamDeposit", title = "Loam Deposit", sizes = 8, look = "Granite1", tint = 0xC08050 }
rttr:AddMapObject{ name = "LimeDeposit", title = "LimeDeposit", sizes = 8, look = "Granite1", tint = 0x009e1b }

rttr:AddMapObject{ name = "PeatDeposit", title = "PeatDeposit", sizes = 8, look = "Granite1", tint = 0x000000 }

rttr:AddMapObject{ name = "FlintDeposit", title = "Flint Deposit", sizes = 16, look = "Granite1", tint = 0x00708a } 
rttr:AddMapObject{ name = "QuartziteDeposit", title = "Quartzite Deposit", sizes = 10, look = "Granite1", tint = 0x5f8285 } 
rttr:AddMapObject{ name = "ObsidianDeposit", title = "ObsidianDeposit", sizes = 16, look = "Granite1", tint = 0x4433ff } -- bitte alles nur in eine Zeile schreiben
rttr:AddMapObject{ name = "TinDeposit", title = "TinDeposit", sizes = 16, look = "Granite2", tint = 0x00a9cf }
rttr:AddMapObject{ name = "CopperDeposit", title = "CopperDeposit", sizes = 16, look = "Granite2", tint = 0xffae00 }
rttr:AddMapObject{ name = "IronDeposit", title = "IronDeposit", sizes = 6, look = "Granite2", tint = 0xfc0303 }

rttr:AddMapObject{ name = "AsphaltLake", title = "AsphaltLake", sizes = 16, look = "Granite2", tint = 0x111111 }

rttr:AddMapObject{ name = "ReedDeposit", title = "ReedDeposit", sizes = 3, look = "Granite1", tint = 0x1133ff, growTime = 200, plantSize = 3, regrow = 135, overbuild = true }
rttr:AddMapObject{ name = "HempDeposit", title = "HempDeposit", sizes = 2, look = "Granite1", tint = 0x198035, growTime = 300, plantSize = 2, regrow = 300, overbuild = true }
rttr:AddMapObject{ name = "LinDeposit", title = "LinDeposit", sizes = 3, look = "Granite1", tint = 0xf582ff, growTime = 100, plantSize = 3, regrow = 65, overbuild = true }
rttr:AddMapObject{ name = "PapyrusDeposit", title = "Papyrus Deposit", sizes = 2, look = "Granite1", tint = 0xc0ba10, growTime = 100, plantSize = 2, regrow = 100, overbuild = true }

rttr:AddMapObject{ name = "WheatDeposit", title = "WheatDeposit", sizes = 3, look = "Granite1", tint = 0xb3ff00, growTime = 300, plantSize = 3, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "CabbageDeposit", title = "CabbageDeposit", sizes = 2, look = "Granite1", tint = 0x25fad6, growTime = 100, plantSize = 2, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "CornDeposit", title = "CornDeposit", sizes = 4, look = "Granite1", tint = 0xb3ff00, growTime = 100, plantSize = 4, regrow = 50, overbuild = true }
rttr:AddMapObject{ name = "TomatoDeposit", title = "TomatoDeposit", sizes = 2, look = "Granite1", tint = 0xde1414, growTime = 100, plantSize = 2, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "PotatoDeposit", title = "PotatoDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 100, plantSize = 2, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "KangarooGrassDeposit", title = "KangarooGrassDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 100, plantSize = 2, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "WarrigalGreensDeposit", title = "WarrigalGreensDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 150, plantSize = 2, regrow = 150, overbuild = true }
rttr:AddMapObject{ name = "OldWorldCottonDeposit", title = "OldWorldCottonDeposit", sizes = 3, look = "Granite1", tint = 0xf582ff, growTime = 200, plantSize = 3, regrow = 135, overbuild = true }
rttr:AddMapObject{ name = "NewWorldCottonDeposit", title = "NewWorldCottonDeposit", sizes = 2, look = "Granite1", tint = 0xf582ff, growTime = 200, plantSize = 2, regrow = 200, overbuild = true }

-- Gäste (guest = true): Harz an Nadelbäumen, wilde Bienenstöcke in Laubbäumen (Regeln mit host in world/mapgen.lua)
rttr:AddMapObject{ name = "ResinDeposit", title = "ResinDeposit", sizes = 1, look = "Granite1", tint = 0xD09030, guest = true, refill = 180 }
rttr:AddMapObject{ name = "Beehive", title = "Beehive", sizes = 3, look = "Granite2", tint = 0xE0C040, guest = true, refill = 600 }

--Meer
rttr:AddMapObject{ name = "SealColony", title = "SealColony", sizes = 10, look = "Granite1", tint = 0x8658ad, growTime = 300, plantSize = 10, regrow = 60 }


-------------------------------------------------------------------------------
-- Feldpflanzen der Zonen: Die Plantage erntet auch die wilden (workshops.lua: GrainFarm, VegetableFarm, FiberFarm).
-- sizes = plantSize = Waren je Pflanze, growTime = Sekunden bis zur Ernte. Wo sie wachsen: world/mapgen.lua
-------------------------------------------------------------------------------
rttr:AddMapObject{ name = "BarleyDeposit", title = "Barley", sizes = 3, look = "Granite1", tint = 0xE0C860, growTime = 250, plantSize = 3, regrow = 165, overbuild = true }
rttr:AddMapObject{ name = "RyeDeposit", title = "Rye", sizes = 3, look = "Granite1", tint = 0xC8B070, growTime = 300, plantSize = 3, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "SorghumDeposit", title = "Sorghum", sizes = 4, look = "Granite1", tint = 0xB05030, growTime = 300, plantSize = 4, regrow = 150, overbuild = true }
rttr:AddMapObject{ name = "PearlMilletDeposit", title = "Pearl Millet", sizes = 2, look = "Granite1", tint = 0xD8C090, growTime = 200, plantSize = 2, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "RiceDeposit", title = "Rice", sizes = 4, look = "Granite1", tint = 0x90E060, growTime = 400, plantSize = 4, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "FoxtailMilletDeposit", title = "Foxtail Millet", sizes = 2, look = "Granite1", tint = 0xE8D050, growTime = 150, plantSize = 2, regrow = 150, overbuild = true }
rttr:AddMapObject{ name = "QuinoaDeposit", title = "Quinoa", sizes = 3, look = "Granite1", tint = 0xD06080, growTime = 250, plantSize = 3, regrow = 165, overbuild = true }
rttr:AddMapObject{ name = "ChickpeaDeposit", title = "Chickpea", sizes = 2, look = "Granite1", tint = 0xE0D0A0, growTime = 150, plantSize = 2, regrow = 150, overbuild = true }
rttr:AddMapObject{ name = "YamDeposit", title = "Yam", sizes = 3, look = "Granite1", tint = 0xA07040, growTime = 300, plantSize = 3, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "SoybeanDeposit", title = "Soybean", sizes = 3, look = "Granite1", tint = 0xA0C050, growTime = 200, plantSize = 3, regrow = 135, overbuild = true }
rttr:AddMapObject{ name = "SquashDeposit", title = "Squash", sizes = 3, look = "Granite1", tint = 0xF09020, growTime = 250, plantSize = 3, regrow = 165, overbuild = true }
rttr:AddMapObject{ name = "BeanDeposit", title = "Bean", sizes = 2, look = "Granite1", tint = 0x50A040, growTime = 150, plantSize = 2, regrow = 150, overbuild = true }
rttr:AddMapObject{ name = "CassavaDeposit", title = "Cassava", sizes = 3, look = "Granite1", tint = 0x907050, growTime = 300, plantSize = 3, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "TaroDeposit", title = "Taro", sizes = 3, look = "Granite1", tint = 0x60A080, growTime = 250, plantSize = 3, regrow = 165, overbuild = true }
rttr:AddMapObject{ name = "BananaDeposit", title = "Banana", sizes = 4, look = "Granite1", tint = 0xF0E030, growTime = 400, plantSize = 4, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "YamDaisyDeposit", title = "Yam Daisy", sizes = 2, look = "Granite1", tint = 0xFFE070, growTime = 200, plantSize = 2, regrow = 200, overbuild = true }
rttr:AddMapObject{ name = "AgaveDeposit", title = "Agave", sizes = 3, look = "Granite1", tint = 0x70A090, growTime = 350, plantSize = 3, regrow = 235, overbuild = true }
rttr:AddMapObject{ name = "BambooDeposit", title = "Bamboo", sizes = 4, look = "Granite1", tint = 0x80C040, growTime = 250, plantSize = 4, regrow = 125, overbuild = true }
rttr:AddMapObject{ name = "TeaDeposit", title = "Tea Shrub", sizes = 2, look = "Granite1", tint = 0x408040, growTime = 300, plantSize = 2, regrow = 300, overbuild = true }
rttr:AddMapObject{ name = "CocaDeposit", title = "Coca Shrub", sizes = 2, look = "Granite1", tint = 0x609060, growTime = 300, plantSize = 2, regrow = 300, overbuild = true }
-- Futter und Gefäße (2027-01-01). Grasland sät niemand: Die GrainFarm mäht nur das wilde (workshops.lua, wildOnly)
rttr:AddMapObject{ name = "AlfalfaDeposit", title = "Alfalfa", sizes = 6, look = "Granite1", tint = 0x70B050, growTime = 300, plantSize = 6, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "IchuDeposit", title = "Ichu Grass", sizes = 3, look = "Granite1", tint = 0xD0C070, growTime = 250, plantSize = 3, regrow = 165, overbuild = true }
rttr:AddMapObject{ name = "BottleGourdDeposit", title = "Bottle Gourd", sizes = 2, look = "Granite1", tint = 0xC0D080, growTime = 250, plantSize = 2, regrow = 250, overbuild = true }
rttr:AddMapObject{ name = "GrasslandDeposit", title = "Grassland", sizes = 4, look = "Granite1", tint = 0x90C050, growTime = 200, plantSize = 4, regrow = 100, overbuild = true }
rttr:AddMapObject{ name = "LichenDeposit", title = "Lichen", sizes = 4, look = "Granite1", tint = 0xD8E0C0, growTime = 200, plantSize = 4, regrow = 600, overbuild = true } -- Rentierflechte: nur als Weide für Rentiere, wächst langsam nach

-------------------------------------------------------------------------------
-- Rohstoffe (2027-01-01, claude/konzept-2026-12-24-neue-vorkommen.md, Pakete 1 bis 7). Mit regrow wachsen sie nach: Ein
-- abgebautes Vorkommen bleibt leer stehen und bekommt alle regrow Sekunden 1 Ware zurück. Ohne regrow sind sie begrenzt
-------------------------------------------------------------------------------
-- Küste (ShoreGatherer)
rttr:AddMapObject{ name = "MusselBed", title = "Mussels", sizes = 6, look = "Granite1", tint = 0x303050, regrow = 120 }
rttr:AddMapObject{ name = "KelpBed", title = "Kelp", sizes = 6, look = "Granite1", tint = 0x506020, regrow = 90 }
rttr:AddMapObject{ name = "GuanoDeposit", title = "Guano", sizes = 8, look = "Granite1", tint = 0xF0F0D0, regrow = 300 }
rttr:AddMapObject{ name = "DriftwoodPile", title = "Driftwood", sizes = 4, look = "Granite1", tint = 0x907050, regrow = 300 }
rttr:AddMapObject{ name = "MurexBed", title = "Murex Snails", sizes = 3, look = "Granite1", tint = 0x802070, regrow = 300 } -- Purpurschnecken
rttr:AddMapObject{ name = "WildRiceDeposit", title = "Wild Rice", sizes = 4, look = "Granite1", tint = 0x80A040, regrow = 100 } -- am Ufer von Seen, sät sich selbst aus
-- Steine (Quarryy)
rttr:AddMapObject{ name = "JadeDeposit", title = "Jade", sizes = 4, look = "Granite2", tint = 0x40A070 }
rttr:AddMapObject{ name = "SoapstoneDeposit", title = "Soapstone", sizes = 6, look = "Granite1", tint = 0xA0B0A0 } -- Speckstein
rttr:AddMapObject{ name = "GypsumDeposit", title = "Gypsum", sizes = 8, look = "Granite1", tint = 0xF8E8E0 } -- Gips
-- Salz (Saltworks)
rttr:AddMapObject{ name = "SaltPan", title = "Salt Pan", sizes = 6, look = "Granite1", tint = 0xF0F0F8, regrow = 90 } -- Salzpfanne: Die Sonne trocknet das Wasser
rttr:AddMapObject{ name = "TidePool", title = "Tide Pool", sizes = 4, look = "Granite1", tint = 0x4070B0, regrow = 40 } -- Gezeitenbecken mit Meerwasser
rttr:AddMapObject{ name = "BrineSpring", title = "Brine Spring", sizes = 6, look = "Granite2", tint = 0x90B0C0, regrow = 40 } -- Solequelle
-- Metalle (OreCollector, Flussgold: DiggingPit)
rttr:AddMapObject{ name = "NativeCopperDeposit", title = "Native Copper", sizes = 4, look = "Granite2", tint = 0xE07830 } -- gediegenes Kupfer: fast reines Metall, ohne Schmelze zu hämmern
rttr:AddMapObject{ name = "GoldPlacerDeposit", title = "River Gold", sizes = 4, look = "Granite1", tint = 0xE0C040 } -- Flussgold
rttr:AddMapObject{ name = "MeteoriteDeposit", title = "Meteorite", sizes = 6, look = "Granite2", tint = 0x302820 } -- Eisenmeteorit
-- Farben und Vulkanasche (DiggingPit), Feigenkaktus mit Cochenille-Läusen (VegetableFarm)
rttr:AddMapObject{ name = "OchreDeposit", title = "Ochre", sizes = 6, look = "Granite1", tint = 0xC05020 }
rttr:AddMapObject{ name = "VolcanicAshDeposit", title = "Volcanic Ash", sizes = 10, look = "Granite2", tint = 0x706060 }
rttr:AddMapObject{ name = "NopalDeposit", title = "Nopal Cactus", sizes = 2, look = "Granite1", tint = 0x609040, growTime = 350, plantSize = 2, regrow = 350, overbuild = true }

-------------------------------------------------------------------------------
-- Früchte, Säfte und Harze (Gäste): Sie sitzen auf den Bäumen, die world/mapgen.lua mit host nennt, und wachsen nach.
-- Früchte sammelt der FruitPicker, Säfte und Harze der ResinTapper
-------------------------------------------------------------------------------
rttr:AddMapObject{ name = "HazelnutCrop", title = "Hazelnuts", sizes = 4, look = "Granite1", tint = 0xA06030, guest = true, refill = 600 }
rttr:AddMapObject{ name = "CrabAppleCrop", title = "Crab Apples", sizes = 4, look = "Granite1", tint = 0xD03030, guest = true, refill = 600 }
rttr:AddMapObject{ name = "DateCrop", title = "Dates", sizes = 4, look = "Granite1", tint = 0x803010, guest = true, refill = 600 }
rttr:AddMapObject{ name = "OliveCrop", title = "Olives", sizes = 4, look = "Granite1", tint = 0x507030, guest = true, refill = 600 }
rttr:AddMapObject{ name = "BaobabCrop", title = "Baobab Fruits", sizes = 4, look = "Granite1", tint = 0xC0B080, guest = true, refill = 600 }
rttr:AddMapObject{ name = "KolaCrop", title = "Kola Nuts", sizes = 4, look = "Granite1", tint = 0x902040, guest = true, refill = 600 }
rttr:AddMapObject{ name = "PeachCrop", title = "Peaches", sizes = 4, look = "Granite1", tint = 0xFFA070, guest = true, refill = 600 }
rttr:AddMapObject{ name = "SilkCrop", title = "Silk Cocoons", sizes = 4, look = "Granite1", tint = 0xFFFFF0, guest = true, refill = 600 }
rttr:AddMapObject{ name = "MapleCrop", title = "Maple Sap", sizes = 4, look = "Granite1", tint = 0xE08030, guest = true, refill = 600 }
rttr:AddMapObject{ name = "PecanCrop", title = "Pecans", sizes = 4, look = "Granite1", tint = 0xB07040, guest = true, refill = 600 }
rttr:AddMapObject{ name = "BrazilNutCrop", title = "Brazil Nuts", sizes = 4, look = "Granite1", tint = 0x704020, guest = true, refill = 600 }
rttr:AddMapObject{ name = "CacaoCrop", title = "Cacao Pods", sizes = 4, look = "Granite1", tint = 0xB05020, guest = true, refill = 600 }
rttr:AddMapObject{ name = "BreadfruitCrop", title = "Breadfruits", sizes = 4, look = "Granite1", tint = 0xA0D040, guest = true, refill = 600 }
rttr:AddMapObject{ name = "CoconutCrop", title = "Coconuts", sizes = 4, look = "Granite1", tint = 0x604020, guest = true, refill = 600 }
rttr:AddMapObject{ name = "MacadamiaCrop", title = "Macadamia Nuts", sizes = 4, look = "Granite1", tint = 0xC09060, guest = true, refill = 600 }
rttr:AddMapObject{ name = "WattleseedCrop", title = "Wattleseeds", sizes = 4, look = "Granite1", tint = 0xF0D020, guest = true, refill = 600 }
rttr:AddMapObject{ name = "AcornCrop", title = "Acorns", sizes = 4, look = "Granite1", tint = 0x906020, guest = true, refill = 600 }
rttr:AddMapObject{ name = "GumArabicDeposit", title = "Gum Arabic", sizes = 1, look = "Granite1", tint = 0xF0B040, guest = true, refill = 180 }
rttr:AddMapObject{ name = "LatexDeposit", title = "Latex", sizes = 1, look = "Granite1", tint = 0xF8F8F0, guest = true, refill = 180 }
rttr:AddMapObject{ name = "KauriGumDeposit", title = "Kauri Gum", sizes = 1, look = "Granite1", tint = 0xF0A020, guest = true, refill = 180 }
rttr:AddMapObject{ name = "GrassTreeResinDeposit", title = "Grass Tree Resin", sizes = 1, look = "Granite1", tint = 0xB02010, guest = true, refill = 180 }

-- Meeresschildkröten an warmen Küsten: Der SealHunter jagt sie wie die Robben
rttr:AddMapObject{ name = "SeaTurtleColony", title = "Sea Turtles", sizes = 8, look = "Granite1", tint = 0x308070, regrow = 120 }

-- Fischgründe erholen sich: +1 Fisch je Knoten alle 25 Sekunden (500 GF), bis es wieder 4 sind
rttr:SetFishGrounds{ regrow = 300 }

--[[
Bäume. Es gibt 9 eingebaute Baumarten mit den Grafiken des Originals: Pine (Kiefer), Birch (Birke), Oak (Eiche),
Palm1 (Palme 1), Palm2 (Palme 2), Pineapple (Ananas), Cypress (Zypresse), Cherry (Kirschbaum), Fir (Tanne).
Der Holzfäller fällt jeden ausgewachsenen Baum einer Art mit Holz (ohne Eintrag hier alle außer der Ananas, wie im
Original; die Ananas fällt er, sobald sie wood hat, wie unten in rttr:SetTree) und
bringt das Holz dieser Art an die Flagge. Hat die Art kein wood, bringt er das Produkt aus workshops.lua (outputs des
Holzfällers). Weitere Waren nur für bestimmte Baumarten: workshops.lua, recipes (tree).
Der Förster pflanzt die Art des Setzlings, den er für das Pflanzen verbraucht (seine inputs in workshops.lua). Ohne
Setzling pflanzt er wie im Original eine zufällige Art der Landschaft (Grünland: Pine, Birch, Oak, Cypress, Cherry,
Fir; Ödland: Pine, Birch, Cherry; Winterwelt: Pine, Birch, Cypress, Fir).

rttr:SetTree{...} ändert eingebaute Baumarten. Tabelle aus Baumart = { Felder }, alle Felder optional:
  title    Anzeigename
  wood     Tag-Abfrage des Holzes, das der Holzfäller von einem Baum dieser Art bringt. Muss genau eine Ware treffen.
  sapling  Tag-Abfrage des Setzlings dieser Art. Muss genau eine Ware treffen. Verbraucht der Förster diese Ware, pflanzt
           er diese Art. Ein Setzling darf nur zu einer Art gehören.
  Beispiel: rttr:SetTree{ Birch = { wood = "BirchLog", sapling = "BirchSapling" } }

rttr:AddTree{...} definiert eine neue Baumart:
  name     Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird hier (look der Kartenobjekte), in workshops.lua (tree), in
           world/mapgen.lua (trees der Zonenpakete) und in Karten verwendet. Darf nicht der Name eines Kartenobjekts
           sein.
  title    optional: Anzeigename (Standard: name)
  look     eingebaute Baumart, deren Bilder die neue Art nutzt (z.B. "Oak"), bis es eigene Bilder gibt. Auf Karten ohne
           Zonen (nicht erzeugt) richtet sich auch danach, ob bei ihr Tiere entstehen (nicht bei Palmen und Ananas).
  tint     optional: Die Bilder werden mit dieser Farbe eingefärbt, z.B. 0xC0E0A0. Standard: unverändert
  wood     optional: wie bei rttr:SetTree. Ohne wood bringt der Holzfäller das Produkt aus workshops.lua.
  sapling  optional: wie bei rttr:SetTree. Ohne sapling pflanzt der Förster die Art nie.
  fellable optional (Standard true): false = Der Holzfäller fällt die Art nie, sie bringt also kein Holz (dann ohne wood).
           Für Bäume, von denen man etwas sammelt und die dafür stehen bleiben sollen: Obstbäume, RubberTree, GrassTree.
           Ihre Früchte sind Gäste (guest = true oben, host in world/mapgen.lua), ihre Setzlinge bringt der Sammler.
           Der Förster pflanzt solche Bäume nur, wenn ein eigener Sammler ihrer Früchte in der Nähe steht (höchstens so weit
           weg, wie er sammelt) und die Frucht gebraucht wird, und höchstens 10 davon um sich herum. Sonst stünde sein
           Wald nach einigen Stunden voller Bäume, die niemand fällt, und es käme kein Holz mehr.
           Beispiel: rttr:AddTree{ name = "PeachTree", title = "Peach Tree", look = "Cherry", tint = 0xFFC8C0,
                                   sapling = "PeachSapling", fellable = false }

WICHTIG für Karten: Neue Baumarten immer hinten anfügen, bestehende nicht löschen, umbenennen oder umsortieren (Karten
speichern die Nummer der Art). Es sind höchstens 246 neue Baumarten möglich.
Ohne Zivilisationsmodus gibt es die neuen Baumarten im Spiel nicht: Beim Laden der Karte steht an ihrer Stelle eine der
eingebauten.
]]

rttr:SetTree{
    Pine = { wood = "PineLog", sapling = "PineSapling" },
    Birch = { wood = "BirchLog", sapling = "BirchSapling" },
    Oak = { wood = "OakLog", sapling = "OakSapling" },
    Palm1 = { wood = "PalmLog", sapling = "Palm1Sapling" },
    Palm2 = { wood = "PalmLog", sapling = "Palm2Sapling" },
    Pineapple = { wood = "PineappleLog", sapling = "PineappleSapling" },
    Cypress = { wood = "CypressLog", sapling = "CypressSapling" },
    Cherry = { wood = "CherryLog", sapling = "CherrySapling" },
    Fir = { wood = "FirLog", sapling = "FirSapling" },
}

rttr:AddTree{ name = "Linden", title = "Linden", look = "Oak", tint = 0xC8F0A0, wood = "LindenLog", sapling = "LindenSapling" }

-- Nutzholz der Zonen: Der Holzfäller fällt sie und bringt den Setzling mit (workshops.lua, Woodcutter)
rttr:AddTree{ name = "MahoganyTree", title = "Mahogany", look = "Oak", tint = 0xC08070, wood = "MahoganyLog", sapling = "MahoganySapling" }
rttr:AddTree{ name = "AcaciaTree", title = "Acacia", look = "Oak", tint = 0xD8D070, wood = "AcaciaLog", sapling = "AcaciaSapling" }
rttr:AddTree{ name = "AraucariaTree", title = "Araucaria", look = "Pine", tint = 0x70A070, wood = "AraucariaLog", sapling = "AraucariaSapling" }
rttr:AddTree{ name = "SouthernBeech", title = "Southern Beech", look = "Birch", tint = 0xC0D090, wood = "SouthernBeechLog", sapling = "SouthernBeechSapling" }
rttr:AddTree{ name = "SagoPalm", title = "Sago Palm", look = "Palm1", tint = 0xC0F080, wood = "PalmLog", sapling = "SagoPalmSapling" }
rttr:AddTree{ name = "KauriTree", title = "Kauri", look = "Fir", tint = 0xB0C080, wood = "KauriLog", sapling = "KauriSapling" }
rttr:AddTree{ name = "EucalyptusTree", title = "Eucalyptus", look = "Birch", tint = 0xA0D0C0, wood = "EucalyptusLog", sapling = "EucalyptusSapling" }
rttr:AddTree{ name = "CiderGum", title = "Cider Gum", look = "Birch", tint = 0xD0C0A0, wood = "EucalyptusLog", sapling = "CiderGumSapling" }
rttr:AddTree{ name = "CypressPine", title = "Cypress Pine", look = "Cypress", tint = 0xC0E0A0, wood = "CypressLog", sapling = "CypressPineSapling" }
-- Bäume mit Frucht (fellable = false): Der FruitPicker erntet sie, der Baum bleibt stehen
rttr:AddTree{ name = "HazelTree", title = "Hazel", look = "Birch", tint = 0xD8E890, sapling = "HazelSapling", fellable = false }
rttr:AddTree{ name = "CrabAppleTree", title = "Crab Apple Tree", look = "Cherry", tint = 0xD0FFB0, sapling = "CrabAppleSapling", fellable = false }
rttr:AddTree{ name = "DatePalm", title = "Date Palm", look = "Palm1", tint = 0xF0D090, sapling = "DatePalmSapling", fellable = false }
rttr:AddTree{ name = "OliveTree", title = "Olive Tree", look = "Cherry", tint = 0xB0C0A0, sapling = "OliveSapling", fellable = false }
rttr:AddTree{ name = "BaobabTree", title = "Baobab", look = "Oak", tint = 0xE0C0A0, sapling = "BaobabSapling", fellable = false }
rttr:AddTree{ name = "KolaTree", title = "Kola Tree", look = "Cherry", tint = 0xA0D080, sapling = "KolaSapling", fellable = false }
rttr:AddTree{ name = "PeachTree", title = "Peach Tree", look = "Cherry", tint = 0xFFC8C0, sapling = "PeachSapling", fellable = false }
rttr:AddTree{ name = "MulberryTree", title = "Mulberry Tree", look = "Cherry", tint = 0xC0E0C0, sapling = "MulberrySapling", fellable = false }
rttr:AddTree{ name = "SugarMaple", title = "Sugar Maple", look = "Oak", tint = 0xFFB070, sapling = "SugarMapleSapling", fellable = false }
rttr:AddTree{ name = "PecanTree", title = "Pecan Tree", look = "Oak", tint = 0xD0E0A0, sapling = "PecanSapling", fellable = false }
rttr:AddTree{ name = "BrazilNutTree", title = "Brazil Nut Tree", look = "Oak", tint = 0x90C080, sapling = "BrazilNutSapling", fellable = false }
rttr:AddTree{ name = "CacaoTree", title = "Cacao Tree", look = "Cherry", tint = 0xD0A080, sapling = "CacaoSapling", fellable = false }
rttr:AddTree{ name = "BreadfruitTree", title = "Breadfruit Tree", look = "Oak", tint = 0xA0FF80, sapling = "BreadfruitSapling", fellable = false }
rttr:AddTree{ name = "CoconutPalm", title = "Coconut Palm", look = "Palm2", tint = 0xE0FFC0, sapling = "CoconutPalmSapling", fellable = false }
rttr:AddTree{ name = "MacadamiaTree", title = "Macadamia Tree", look = "Oak", tint = 0xB0D0A0, sapling = "MacadamiaSapling", fellable = false }
rttr:AddTree{ name = "WattleTree", title = "Wattle", look = "Cypress", tint = 0xFFF080, sapling = "WattleSapling", fellable = false }
-- Bäume mit Kautschuk und Harz (fellable = false): Der ResinTapper zapft sie an
rttr:AddTree{ name = "RubberTree", title = "Rubber Tree", look = "Oak", tint = 0xC0FFD0, sapling = "RubberSapling", fellable = false }
rttr:AddTree{ name = "GrassTree", title = "Grass Tree", look = "Pineapple", tint = 0xC0B080, sapling = "GrassTreeSapling", fellable = false }

--[[
Tiere. Es gibt 8 eingebaute Tierarten: PolarBear (Eisbär), RabbitWhite und RabbitGrey (Hase, in den Zonenpaketen beide
zusammen "Rabbit"), Fox (Fuchs), Stag (Hirsch), Deer (Reh), Duck (Ente, nur auf dem Wasser), Sheep (Schaf).
rttr:AddAnimal{...} definiert eine neue Tierart:
  name     Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird in world/mapgen.lua (animals der Zonenpakete) und in workshops.lua
           (animal bei den Produkten des Jägers, capture der Tierzuchten) und in Karten verwendet.
  title    optional: Anzeigename (Standard: name)
  look     eingebaute Tierart, deren Bilder und Tempo die neue Art hat, z.B. "Stag"
  tint     optional: Die Bilder werden mit dieser Farbe eingefärbt, z.B. 0x909090. Standard: unverändert
  yield    optional (Standard 1, über 0 bis 8, auch Kommazahlen): So oft bringt ein erlegtes Tier die Produkte des Jägers.
           yield = 3: 3 Meat und 3 Bones statt je 1. Produkte mit fester Menge (amount in workshops.lua, z.B. Ivory)
           bleiben gleich.
  huntable optional (Standard true): false = Der Jäger jagt diese Art nicht.
  Kein Tier greift jemanden an.

Wo eine Art lebt, legen die Pakete der Zonen in world/mapgen.lua fest (animals). Der Kartengenerator setzt die ersten Tiere.
Später erzeugen die Bäume neue, und zwar aus dem Paket der Zone, in der der Baum steht. Auf Karten ohne Zonen (nicht
erzeugt) entstehen wie im Original nur die eingebauten Arten.
Was ein Tier außer Meat und Bones bringt, steht beim Jäger (Hunter) in workshops.lua.

WICHTIG für Karten: Neue Tierarten immer hinten anfügen, bestehende nicht löschen, umbenennen oder umsortieren (Karten
speichern die Nummer der Art). Es sind höchstens 200 neue Tierarten möglich.
Ohne Zivilisationsmodus gibt es die neuen Tierarten im Spiel nicht: Beim Laden der Karte lebt an ihrer Stelle eine der
eingebauten.

Hier weitere wilde Vorfahren späterer Haus- und Nutztiere, die vor etwa 12.000 Jahren auf den Kontinenten lebten (in Klammern, was daraus wurde):

Europa: Auerochse (Rind), Wildschwein (Schwein), Wildpferd (Pferd), Wolf (Hund), Europäisches Wildkaninchen (Hauskaninchen), Rentier, Graugans (Hausgans), Stockente (Hausente) und Felsentaube (Haustaube). wildlife
Orient (Anatolien, Levante, Mesopotamien, Iran und Arabische Halbinsel):

Asiatisches Mufflon (Schaf)
Bezoarziege (Ziege)
Auerochse (Rind)
Wildschwein (Schwein)
Falbkatze (Hauskatze)
Wildes Dromedar (Dromedar)
Felsentaube (Haustaube)
Wolf (Hund)

Übriges Asien:

Indischer Auerochse (Zebu), Wildschwein (Schwein)
Wildpferd (Pferd)
Wildyak (Yak)
Wilder Wasserbüffel (Hausbüffel)
Banteng (Balirind)
Gaur (Gayal)
Wildes Trampeltier (Trampeltier)
Rentier (Hausrentier)
Bankivahuhn (Haushuhn)
Schwanengans (Höckergans)
Wolf (Hund)
Afrika: Afrikanischer Wildesel (Esel), Helmperlhuhn (Perlhuhn), Falbkatze sowie im Norden Auerochse und Wildschwein. simple.wikipedia.com
Nordamerika: Wildtruthahn (Pute). Karibus und Wölfe gab es auch, domestiziert wurden Rentier und Hund aber zuerst in Eurasien. Die dortigen Wildpferde starben um diese Zeit aus.
Südamerika: Guanako (Lama), Vikunja (Alpaka), Wildmeerschweinchen (Hausmeerschweinchen) und Moschusente (Warzenente), die auch in Mittelamerika vorkam.
Australien: Keines der klassischen Haustiere stammt von dort.
Antarktis: Keine.
]]
-- Europa
rttr:AddAnimal{ name = "WildBoar", title = "Wild Boar", look = "Fox", tint = 0x605040, yield = 2 }
rttr:AddAnimal{ name = "Aurochs", title = "Aurochs", look = "Stag", tint = 0x705030, yield = 3 }
rttr:AddAnimal{ name = "Wolf", title = "Wolf", look = "Fox", tint = 0xA0A0A0 }
rttr:AddAnimal{ name = "Bear", title = "Bear", look = "PolarBear", tint = 0x805030, yield = 3 }
rttr:AddAnimal{ name = "Beaver", title = "Beaver", look = "RabbitGrey", tint = 0xA07040 }
rttr:AddAnimal{ name = "Reindeer", title = "Reindeer", look = "Deer", tint = 0xD0C8C0, yield = 2 }
rttr:AddAnimal{ name = "GiantDeer", title = "Giant Deer", look = "Stag", tint = 0xC09060, yield = 3 } -- ausgestorben
-- Orient
rttr:AddAnimal{ name = "Gazelle", title = "Gazelle", look = "Deer", tint = 0xF0C080 }
rttr:AddAnimal{ name = "WildGoat", title = "Wild Goat", look = "Sheep", tint = 0xB09070 }
rttr:AddAnimal{ name = "Lion", title = "Lion", look = "Fox", tint = 0xF0D070 }
-- Africa
rttr:AddAnimal{ name = "Elephant", title = "Elephant", look = "PolarBear", tint = 0x909090, yield = 4 }
rttr:AddAnimal{ name = "Rhino", title = "Rhino", look = "PolarBear", tint = 0xB0A890, yield = 3 }
rttr:AddAnimal{ name = "Leopard", title = "Leopard", look = "Fox", tint = 0xF0C050 }
rttr:AddAnimal{ name = "Antelope", title = "Antelope", look = "Deer", tint = 0xD09060 }
rttr:AddAnimal{ name = "Ostrich", title = "Ostrich", look = "Deer", tint = 0x606060 }
rttr:AddAnimal{ name = "GuineaFowl", title = "Guinea Fowl", look = "RabbitGrey", tint = 0x8090A0, yield = 0.5 }
rttr:AddAnimal{ name = "Chimpanzee", title = "Chimpanzee", look = "RabbitGrey", tint = 0x504040, huntable = false }
rttr:AddAnimal{ name = "GiantBuffalo", title = "Giant Buffalo", look = "Stag", tint = 0x605050, yield = 3 } -- ausgestorben
rttr:AddAnimal{ name = "ElephantBird", title = "Elephant Bird", look = "Deer", tint = 0xA09070, yield = 2 } -- ausgestorben, Madagaskar
rttr:AddAnimal{ name = "GiantLemur", title = "Giant Lemur", look = "RabbitGrey", tint = 0xC0B0A0 } -- ausgestorben, Madagaskar
-- Asia
rttr:AddAnimal{ name = "Tiger", title = "Tiger", look = "Fox", tint = 0xFFA030 }
rttr:AddAnimal{ name = "WaterBuffalo", title = "Water Buffalo", look = "Stag", tint = 0x708090, yield = 3 }
rttr:AddAnimal{ name = "Junglefowl", title = "Junglefowl", look = "RabbitGrey", tint = 0xE06030, yield = 0.5 }
rttr:AddAnimal{ name = "SwanGoose", title = "Swan Goose", look = "RabbitWhite", tint = 0xE8D0B0, yield = 0.5 } -- Schwanengans, Stammform der Höckergans
-- Northamerica
rttr:AddAnimal{ name = "Bison", title = "Bison", look = "Stag", tint = 0x804020, yield = 3 }
rttr:AddAnimal{ name = "Turkey", title = "Turkey", look = "RabbitGrey", tint = 0x806050 }
rttr:AddAnimal{ name = "Mammoth", title = "Mammoth", look = "PolarBear", tint = 0x905030, yield = 4 } -- ausgestorben
rttr:AddAnimal{ name = "Mastodon", title = "Mastodon", look = "PolarBear", tint = 0xA07050, yield = 4 } -- ausgestorben
rttr:AddAnimal{ name = "GroundSloth", title = "Ground Sloth", look = "PolarBear", tint = 0xC0A070, yield = 2 } -- ausgestorben, kleine Art der Karibik
rttr:AddAnimal{ name = "Camelops", title = "Camelops", look = "Stag", tint = 0xE0C090, yield = 2 } -- ausgestorben, amerikanisches Kamel
rttr:AddAnimal{ name = "AmericanHorse", title = "American Horse", look = "Stag", tint = 0xD0A070, yield = 2 } -- ausgestorben, bevor es jemand zähmte: kein Hof fängt es
-- Southamerica
rttr:AddAnimal{ name = "Guanaco", title = "Guanaco", look = "Sheep", tint = 0xE0A060 }
rttr:AddAnimal{ name = "Jaguar", title = "Jaguar", look = "Fox", tint = 0xE0B030 }
rttr:AddAnimal{ name = "Capybara", title = "Capybara", look = "RabbitGrey", tint = 0xB08050 }
rttr:AddAnimal{ name = "GuineaPig", title = "Guinea Pig", look = "RabbitGrey", tint = 0xE0B090, yield = 0.4 }
rttr:AddAnimal{ name = "Megatherium", title = "Megatherium", look = "PolarBear", tint = 0xB09060, yield = 4 } -- ausgestorben, Riesenfaultier
rttr:AddAnimal{ name = "Glyptodon", title = "Glyptodon", look = "Sheep", tint = 0xA0A080, yield = 2 } -- ausgestorben, Riesengürteltier
rttr:AddAnimal{ name = "Toxodon", title = "Toxodon", look = "PolarBear", tint = 0xA09080, yield = 3 } -- ausgestorben
-- Ozeanien
rttr:AddAnimal{ name = "Cassowary", title = "Cassowary", look = "Deer", tint = 0x4060A0, yield = 2 }
rttr:AddAnimal{ name = "Cuscus", title = "Cuscus", look = "RabbitWhite", tint = 0xF0E0C0, yield = 0.5 }
rttr:AddAnimal{ name = "TreeKangaroo", title = "Tree Kangaroo", look = "RabbitGrey", tint = 0xC06030 }
rttr:AddAnimal{ name = "Moa", title = "Moa", look = "Deer", tint = 0x906040, yield = 2 } -- ausgestorben
rttr:AddAnimal{ name = "HornedTurtle", title = "Horned Turtle", look = "Sheep", tint = 0x80A060, yield = 2 } -- ausgestorben, Landschildkröte
-- Australia
rttr:AddAnimal{ name = "Kangaroo", title = "Kangaroo", look = "Deer", tint = 0xE08050 }
rttr:AddAnimal{ name = "Emu", title = "Emu", look = "Deer", tint = 0x807060 }
rttr:AddAnimal{ name = "Possum", title = "Possum", look = "RabbitGrey", tint = 0xA09090, yield = 0.5 }
rttr:AddAnimal{ name = "Crocodile", title = "Crocodile", look = "Fox", tint = 0x508040 }
rttr:AddAnimal{ name = "Thylacine", title = "Thylacine", look = "Fox", tint = 0xD0B080 } -- ausgestorben, Beutelwolf
-- Africa, hinten angefügt (Karten speichern die Nummer der Art): Stammform des Esels. Alle Hausesel gehen auf eine
-- Zähmung in Ostafrika vor rund 7000 Jahren zurück
rttr:AddAnimal{ name = "WildAss", title = "Wild Ass", look = "Deer", tint = 0xB0A8A0 }

-- Weitere Stammformen von Haustieren (Liste des Nutzers oben, 2027-01-01). Dazu gehört SwanGoose bei Asia
-- Europa und Asia: Alle heutigen Hauspferde stammen aus der Steppe an Wolga und Don
rttr:AddAnimal{ name = "WildHorse", title = "Wild Horse", look = "Stag", tint = 0xB08860, yield = 2 }
-- Europa
rttr:AddAnimal{ name = "WildRabbit", title = "Wild Rabbit", look = "RabbitGrey", tint = 0xC8B8A0, yield = 0.5 } -- Wildkaninchen. "Rabbit" ist der Hase des Originals
rttr:AddAnimal{ name = "GreylagGoose", title = "Greylag Goose", look = "RabbitWhite", tint = 0xB0A8A0, yield = 0.5 } -- Graugans
-- Europa und Orient
rttr:AddAnimal{ name = "RockDove", title = "Rock Dove", look = "RabbitWhite", tint = 0x8090B0, yield = 0.2 } -- Felsentaube
-- Orient und Africa
rttr:AddAnimal{ name = "Wildcat", title = "Wildcat", look = "Fox", tint = 0xC8B090, yield = 0.5 } -- Falbkatze
-- Orient
rttr:AddAnimal{ name = "WildDromedary", title = "Wild Dromedary", look = "Stag", tint = 0xF0D8A0, yield = 3 } -- ausgestorben
-- Asia
rttr:AddAnimal{ name = "IndianAurochs", title = "Indian Aurochs", look = "Stag", tint = 0xA09080, yield = 3 } -- ausgestorben, Stammform des Zebus
rttr:AddAnimal{ name = "WildYak", title = "Wild Yak", look = "Stag", tint = 0x403830, yield = 3 }
rttr:AddAnimal{ name = "Banteng", title = "Banteng", look = "Stag", tint = 0xB06840, yield = 3 }
rttr:AddAnimal{ name = "Gaur", title = "Gaur", look = "Stag", tint = 0x503020, yield = 4 }
rttr:AddAnimal{ name = "WildBactrianCamel", title = "Wild Bactrian Camel", look = "Stag", tint = 0xC8A870, yield = 3 } -- Trampeltier, gemeint ist die ausgestorbene Stammform
-- Southamerica
rttr:AddAnimal{ name = "Vicuna", title = "Vicuna", look = "Sheep", tint = 0xF0C890 } -- Vikunja, Stammform des Alpakas
rttr:AddAnimal{ name = "MuscovyDuck", title = "Muscovy Duck", look = "RabbitGrey", tint = 0x506050, yield = 0.5 } -- Moschusente, im Spiel an Land

--[[
Bodenschätze (Erze) im Gebirge wie Kohle, Eisen, Gold und Granit, z.B. Kupfer.
rttr:AddOre{...}:
  name   Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird in workshops.lua (mine), in mapgen.lua (object) und in Karten und
         Spielständen verwendet.
  title  Anzeigename (z.B. in der Meldung des Geologen "Kupfer gefunden")
  look   Platzhalter für das Schild des Geologen und die Anzeige der Bodenschätze: "Iron", "Gold", "Coal" oder "Granite"
  tint   optional: Das Schild wird mit dieser Farbe eingefärbt, z.B. 0xC07040. Standard: unverändert

Der Geologe findet die Erze und stellt Schilder auf. Abgebaut werden sie von einer Mine aus workshops.lua
(size = "mine", mine = { resource = "Copper" }). Auf erzeugten Karten verteilt sie der Kartengenerator über eine Regel
in world/mapgen.lua (object = "Copper"), zusammen mit Kohle, Eisen, Gold und Granit.
Eigene Grafiken: Ordner data/RTTR/assets/civ/<name>/ mit Schild0 (wenig), Schild1 (mittel) und Schild2 (viel).

WICHTIG für Karten und Spielstände: Neue Erze immer hinten anfügen, bestehende nicht löschen, umbenennen oder
umsortieren. Es sind höchstens 24 Erze möglich.
Ohne Zivilisationsmodus gibt es diese Erze im Spiel nicht (sie werden beim Laden der Karte weggelassen).
]]

rttr:AddOre{ name = "Copper", title = "Copper", look = "Iron", tint = 0xC01080 }
rttr:AddOre{ name = "Lime", title = "Lime", look = "Granite", tint = 0x009e1b }
rttr:AddOre{ name = "Tin", title = "Tin", look = "Granite", tint = 0x00a9cf }
rttr:AddOre{ name = "Flint", title = "Flint", look = "Granite", tint = 0x505058 } -- dazu FlintDeposit über Tage
rttr:AddOre{ name = "Salt", title = "Salt", look = "Granite", tint = 0xF0F0FF } -- Steinsalz
rttr:AddOre{ name = "Silver", title = "Silver", look = "Iron", tint = 0xC0C8D0 }

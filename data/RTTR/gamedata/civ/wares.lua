-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

--[[
Neue Waren und Tags im Zivilisationsmodus.

rttr:AddWare{...} definiert eine neue Ware:
  name        Bezeichner (zugleich der Name-Tag). Nur A-Z, a-z, 0-9 und _ (keine Umlaute, keine Leerzeichen).
              Wird in anderen Lua-Dateien und in Spielständen verwendet.
  title       Anzeigename (darf Umlaute enthalten)
  kind        optional: Warenarten, ein Tag oder eine Liste beliebig vieler Tags, z.B. "Bretter" oder
              { "Bretter", "BasicBuildingMaterial" }.
              Erfüllt die Ware ein Bedürfnis der Siedler (population.lua), stehen seine Werte hinter dem Tag, in einer eigenen
              Tabelle: kind = { "Ingredient", { "Food", gives = 0.5, slots = 0.5 } }
                gives  So viele Einheiten des Bedürfnisses bringt 1 Stück. Kleiner heißt: Es wird schneller verbraucht.
                slots  So viele Plätze des Bedürfnisses füllt diese Ware, egal wie viel davon da ist. Braucht Food 1 Platz,
                       erfüllt Fish mit slots = 0.5 es höchstens zu 50 %. Mit einer zweiten Ware (Meat) sind es 100 %.
              Ohne Angabe gilt für beides 1. Die Werte zählen nur für Bedürfnisse: In einem Gebäude (Eingang "Food" einer
              Mine) ist jedes Stück gleich viel wert, dort gilt amounts in workshops.lua.
  properties  optional: Eigenschafts-Tags, z.B. { "Nadelholz" }. Werkstätten mit inheritProperties = true geben
              die Eigenschaften der verbrauchten Ware an ihr Produkt weiter. Tags, die nicht weitergegeben werden
              sollen, gehören in kind.
  look        Platzhaltergrafik: Die Ware sieht aus wie diese eingebaute Ware (z.B. "Stones").
              Eigene Bilder: Ordner data/RTTR/assets/civ/<name>/, siehe data/RTTR/assets/civ/LIESMICH.txt
  transport   Transportpriorität: gleiche Gruppe wie diese eingebaute Ware (z.B. "Stones")
  knowledge   optional: Wissenspunkte, wenn die Ware als Wissensmedium eingelagert ist, z.B. { LWP = 1 }. Sie werden mit
              dem Wissenspunktefaktor des Gebäudes malgenommen, in dem die Ware liegt (mediaFactor in workshops.lua)
  mediaFactor optional, nur mit knowledge: eigener Wissenspunktefaktor in einzelnen Lagern und Bibliotheken, z.B.
              { Storehouse = 1, Library = 0 }. Er gilt vor dem Faktor des Gebäudes. Erlaubt sind 0 bis 10 mit höchstens
              einer Nachkommastelle. Nicht genannte Gebäude: ihr eigener Faktor
  volume      optional: So viel Tragkraft braucht 1 Stück (0.05 bis 100, höchstens 2 Nachkommastellen). Ohne Angabe gilt
              die Liste rttr:SetVolumes in transport.lua. Baumaterial (Waren in den Baukosten) und Transportmittel
              höchstens so viel, wie eine Person ohne Transportmittel trägt (capacity in transport.lua)
  walks       optional: walks = true für große Tiere, die am Strick mitlaufen. Jeder führt genau 1 davon und trägt dabei
              nichts anderes, egal mit welchem Transportmittel
  climate     optional, nur für Zuchttiere (capture in workshops.lua): das Klima, in dem die Art gedeiht, z.B.
              climate = { temperature = {60, 100}, humidity = {10, 70} }, dazu height. Werte 0 bis 100 wie in
              world/mapgen.lua, fehlende sind egal. Steht der Hof in diesem Klima, bringt er die volle Menge. Außerhalb
              sinkt sie gleichmäßig: 30 Punkte daneben auf minYield (rttr:SetPlantGrowth, die Hälfte), weniger wird es
              nie. Abstände von Temperatur, Feuchtigkeit und Höhe zählen zusammen. Eine Kuh (Temperatur 20 bis 60)
              bringt in der Wüste mit Temperatur 85 noch 58 %: 25 Punkte daneben. Futter braucht sie gleich viel
  grazes      optional, nur für Zuchttiere: die Vorkommen (mapobjects.lua), die die Art auf der Weide frisst, z.B.
              grazes = { "GrasslandDeposit" }. Der Hof braucht dazu grazeRadius in capture und graze = true an dem Eingang,
              den die Weide ersetzt (workshops.lua)

rttr:SetWare{...} ändert eingebaute Waren (alle Felder optional):
  name        neuer Bezeichner, zugleich Anzeigename und Name-Tag. Nur A-Z, a-z, 0-9 und _. Danach heißt die Ware in
              allen Lua-Dateien so; der alte Bezeichner trifft sie nur noch, wenn er als Tag in kind steht. Ausnahme:
              look und transport nennen immer die Originalnamen (Originalgrafik, Original-Transportpriorität).
  kind        Warenarten wie bei rttr:AddWare
  properties  Eigenschafts-Tags wie bei rttr:AddWare
  volume, walks  wie bei rttr:AddWare
  Beispiel: rttr:SetWare{ Wood = { name = "PineLog", kind = { "Wood", "Softwood", "BasicBuildingMaterial" } } }
  Die Ware PineLog trägt dann die Tags PineLog, Wood, Softwood und BasicBuildingMaterial. Was sie im Spiel tut (der
  Holzfäller legt sie ab, das Sägewerk sägt sie), bleibt gleich.

Tags: Jede Ware hat ihren Bezeichner als Tag, dazu alle Tags aus kind und properties. Eine Tag-Abfrage (z.B. in den
Eingängen einer Werkstatt) ist ein einzelner Tag "Bretter" oder eine Liste { "Bretter", "Nadelholz" }; passend sind alle
Waren, die alle genannten Tags haben.

WICHTIG für Spielstände: Neue Waren immer hinten anfügen. Bestehende Waren nicht löschen, umbenennen oder umsortieren,
sonst passen alte Spielstände nicht mehr. Es sind höchstens 512 neue Waren möglich.

Beispiel (auskommentiert, nur zur Erklärung des Formats):

rttr:AddWare{ name = "ExampleRaw", title = "Beispiel-Rohstoff", kind = "Beispiel", look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "ExampleProduct", title = "Beispiel-Produkt", look = "Boards", transport = "Boards" }
]]

--[[
Notiz zu den Baumaterialien (aus der früheren buildingcosts.lua, die Baukosten stehen jetzt in workshops.lua):
Gebäude sollen später je nach aus welchen Materialien erbaut worden sind Eigenschaften erhalten. So kann man bspw. eine Baracke aus Adobes oder aus Holz bauen,
und diese können sich auch mischen. Für jedes Baumaterial müssen dafür Eigenschaften für Dämmung, 
Stabilität (Wie viele Lebenspunkte erhält das Gebäude) in konkreten Werten angegeben werden: 
Adobes: Dämmung = 40 (von 0-100 wobei 0 extrem schlecht und 100 sehr gut ist), Stabilität = 20 (ohne Obergrenze); Wood: Dämmung = 10, Stabilität = 50;
Stones: D = 25, S = 90, Boards:  D = 20, Stabilität = 50; LoamBrick: D = 90; StoneBlock: D = 35, S = 120; Thatch: D = 40, S = 10; Reed = D = 40, S = 20;
Wird die Baracke nun aus 2 Holz, 2 Adobes und 2 Thatch errichtet erhält sie für Dämmung den durchschnittlichen Wert aller verwendeten Baumaterialien und die Lebenspunkte 
ist die Summe der Stabilität aller verwendeten Materialien: D = 30, S = 160. Die Bedeutung von D und S muss ich noch genau im Konzept festlegen. Nicht jedes
Baumaterial hat diese Eigenschaften bspw. hat Rope keine Eigenschaften. Dieses Baumaterial zählt dann einfach nicht zur Rechnung dazu
]]

-- Das eingebaute Holz ist das Holz der Kiefer (Pine). Das Holz der anderen Baumarten steht unten bei "Holz und
-- Setzlinge der Baumarten". Alle Hölzer tragen den Tag Wood: Gebäude mit dem Eingang "Wood" (z.B. das Sägewerk) und
-- Baukosten mit "Wood" nehmen jedes Holz.
rttr:SetWare{ Wood = { name = "PineLog", kind = { "Wood", "Softwood", "BasicBuildingMaterial", "BasicRoofMaterial" } } }
rttr:SetWare{ Boards = { kind = { "BasicBuildingMaterial", "BasicRoofMaterial" } } }
rttr:SetWare{ Stones = { name = "Cobblestones", kind = { "Stones", "BasicBuildingMaterial", "BasicRoofMaterial", "Toolstone", "Rubble" } } } -- Rubble: Steine im Beton (ConcreteWorks)
rttr:SetWare{ Gold = { kind = { "PreciousMetal" } } } -- PreciousMetal: was die Mint prägt (Gold und SilverOre)
rttr:SetWare{ Fish = { kind = { "Ingredient", "Flesh", { "Food", gives = 1, slots = 1 } } } }
rttr:SetWare{ Meat = { kind = { "Ingredient", "Flesh", { "Food", gives = 1, slots = 1 } } } } -- Food: Ein Jäger ernährt Siedler auch ohne Kitchen. Flesh: Fleisch und Fisch, das Futter der Katzen (Kennel)
rttr:SetWare{ Bread = { kind = { "Food" } } }

-- Futter der Tierzuchten (workshops.lua), drei Tags (2027-01-01):
--   Fodder  Körner: alle Getreide und Eicheln (Acorn). Schweine und Geflügel
--   Forage  Gras und Körner: alle Getreide, Hay, Alfalfa, Ichu. Rinder, Schafe, Lamas und Esel. Eicheln sind für sie giftig
--   Feed    alles davon: Ziegen und Meerschweinchen
rttr:SetWare{ Grain = { name = "Wheat", kind = { "Grain", "Fodder", "Forage", "Feed" } } }

rttr:SetWare{ Ham = { name = "Pig", kind = { "Animal", "HideAnimal" }, climate = { temperature = {25, 85}, humidity = {30, 100} }, volume = 2, walks = true } }
-- Hide: die Haut der großen Tiere (Rind, Schwein), ohne Fell. Bis 2026-12-31 hieß sie CowSkin
rttr:SetWare{ Skins = { name = "Hide", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } } } }

-- Eingebaute Waren mit eindeutigem Namen: Der ursprüngliche Name ist ein Tag (kind), den auch die neuen Waren derselben
-- Art tragen (z.B. CopperAxe mit kind = "Axe"). Wo genau die eingebaute Ware gemeint ist (Produkte der eingebauten
-- Gebäude in workshops.lua, Werkzeuge in tools.lua), steht der neue Name.
rttr:SetWare{ Tongs = { name = "IronTongs", kind = { "Tongs" } } }
rttr:SetWare{ Hammer = { name = "IronHammer", kind = { "Hammer" } } }
rttr:SetWare{ Axe = { name = "IronAxe", kind = { "Axe" } } }
rttr:SetWare{ Saw = { name = "IronSaw", kind = { "Saw" } } }
rttr:SetWare{ PickAxe = { name = "IronPickAxe", kind = { "PickAxe" } } }
rttr:SetWare{ Shovel = { name = "IronShovel", kind = { "Shovel" } } }
rttr:SetWare{ Crucible = { name = "IronCrucible", kind = { "Crucible" } } }
rttr:SetWare{ Scythe = { name = "IronScythe", kind = { "Scythe" } } }
rttr:SetWare{ Cleaver = { name = "IronCleaver", kind = { "Cleaver" } } }
rttr:SetWare{ Sword = { name = "IronSword", kind = { "Sword", "Weapon" } } }
rttr:SetWare{ Shield = { name = "IronShield", kind = { "Shield" } } }
rttr:SetWare{ Armor = { name = "LeatherArmor", kind = { "Armor" } } }
-- Eine Person zieht ein kleines Boot allein. Mit mehr als 2 bekäme die Fishery ihr Boot erst mit einem Handkarren
rttr:SetWare{ Boat = { volume = 2 } }
rttr:SetWare{ Bow = { kind = {"HuntingTool"} } }
rttr:SetWare{ RodAndLine = { kind = {"FishingTool"} } }


rttr:AddWare{ name = "Loam", title = "Loam", properties = { "muddy" }, look = "Leather", transport = "Boards" }

rttr:AddWare{ name = "Clay", title = "Clay", look = "Wood", transport = "Boards" }
rttr:AddWare{ name = "ClayMold", title = "Clay Mold", kind = "Mold", look = "Wine", transport = "Wine" }

-------------------------------------------------------------------------------
-- Knochen-Kette (Schritt 4a). Entscheidungen des Nutzers: Jäger 1 Knochen pro Tier, Fleischerei 1 pro Schinken,
-- erst nach der Knochen-Technologie (workshops.lua, recipes). Geritzte Knochen: drei Waren mit gemeinsamer Warenart,
-- je 1 WP. Anzeigenamen (title) dürfen jederzeit geändert werden, Bezeichner (name) nicht.
-------------------------------------------------------------------------------
-- Wissenschaft
rttr:AddWare{ name = "Bones", title = "Bones", kind = "CarvingMaterial", look = "Stones", transport = "Stones" } -- CarvingMaterial: was der BoneCarver schnitzt (Bones und Ivory)

rttr:AddWare{ name = "CarvedBoneLWP", title = "Carved Bone LWP", kind = "GeritzterKnochen", properties = { "LWP" }, look = "Stones", transport = "Stones", knowledge = { LWP = 1 } }
rttr:AddWare{ name = "CarvedBoneIWP", title = "Carved Bone IWP", kind = "GeritzterKnochen", properties = { "IWP" }, look = "Stones", transport = "Stones", knowledge = { IWP = 1 } }
rttr:AddWare{ name = "CarvedBoneMWP", title = "Carved Bone MWP", kind = "GeritzterKnochen", properties = { "MWP" }, look = "Stones", transport = "Stones", knowledge = { MWP = 1 } }

rttr:AddWare{ name = "PapyrusScrollLWP", title = "Papyrus Scroll LWP", kind = {"Scroll", "KnowledgeMedium"}, properties = { "LWP", "Papyrus" }, look = "Skins", transport = "Skins", knowledge = { LWP = 3 } }
rttr:AddWare{ name = "PapyrusScrollIWP", title = "Papyrus Scroll IWP", kind = {"Scroll", "KnowledgeMedium"}, properties = { "IWP", "Papyrus" }, look = "Skins", transport = "Skins", knowledge = { IWP = 3 } }
rttr:AddWare{ name = "PapyrusScrollMWP", title = "Papyrus Scroll MWP", kind = {"Scroll", "KnowledgeMedium"}, properties = { "MWP", "Papyrus" }, look = "Skins", transport = "Skins", knowledge = { MWP = 3 } }

-- Werkstoffe 
rttr:AddWare{ name = "TinOre", title = "Tin Ore", kind = "Ore", look = "Gold", transport = "Gold" }
rttr:AddWare{ name = "Limestone", title = "Limestone", kind = { "Stones", "LimeSource" }, look = "Stones", transport = "Stones" }

rttr:AddWare{ name = "BoneWedge", title = "Bone Wedge", kind = {"Cleaver", "Shovel", "Knife", "Hammer"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "BoneSpear", title = "Bone Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "BoneArrow", title = "Bone Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }
rttr:AddWare{ name = "BonePickAxe", title = "Bone PickAxe", kind = "PickAxe", look = "PickAxe", transport = "PickAxe" }
rttr:AddWare{ name = "BoneLissoirs", title = "Bone Lissoirs", kind = "Lissoirs", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "BoneAwl", title = "Bone Awl", kind = "Awl", properties = {"bone"}, look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "BoneHook", title = "Bone Hook", kind = "Hook", properties = {"bone"}, look = "Axe", transport = "Axe" }

rttr:AddWare{ name = "Flint", title = "Flint", kind = {"Toolstone"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "FlintWedge", title = "Flint Wedge", kind = {"Cleaver", "Shovel", "Knife", "Hammer"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "FlintSpear", title = "Flint Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "FlintArrow", title = "Flint Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }
rttr:AddWare{ name = "FlintScythe", title = "Flint Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe" }
rttr:AddWare{ name = "FlintAxe", title = "Flint Axe", kind = "Axe", look = "Axe", transport = "Axe" }

rttr:AddWare{ name = "Quartzite", title = "Quartzite", kind = {"Toolstone"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "QuartziteWedge", title = "Quartzite Wedge", kind = {"Cleaver", "Shovel", "Knife", "Hammer"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "QuartziteSpear", title = "Quartzite Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "QuartziteArrow", title = "Quartzite Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }
rttr:AddWare{ name = "QuartziteScythe", title = "Quartzite Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe" }
rttr:AddWare{ name = "QuartziteAxe", title = "Quartzite Axe", kind = "Axe", look = "Axe", transport = "Axe" }

rttr:AddWare{ name = "RockWedge", title = "Rock Wedge", kind = {"Cleaver", "Shovel", "Knife", "Hammer"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "RockSpear", title = "Rock Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword" }
rttr:AddWare{ name = "RockArrow", title = "Rock Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }
rttr:AddWare{ name = "RockScythe", title = "Rock Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe" }
rttr:AddWare{ name = "RockAxe", title = "Rock Axe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "Grindstone", title = "Grindstone", kind = "Grindstone", look = "Stones", transport = "Stones" }

rttr:AddWare{ name = "CopperOre", title = "Copper Ore", kind = "Ore", look = "IronOre", transport = "IronOre" } -- hier sollte man auch eine Farbe hinschreiben können, sodass die Waren und Icons eingefärbt werden. 

rttr:AddWare{name = "CopperSword", title = "Copper Sword", kind = { "Sword", "Weapon" }, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "CopperShield", title = "Copper Shield", kind = "Shield", look = "Shield", transport = "Shield"}
rttr:AddWare{name = "CopperSpear", title = "Copper Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "CopperArmor", title = "Copper Armor", kind = "Armor", look = "Armor", transport = "Armor"} -- Armour soll später eine andere Funktionsweise haben und die Stats der Einheit beeifnlussen, aber das sollen sowieso alle Ausrüstungen für Einheiten

rttr:AddWare{ name = "CopperAxe", title = "Copper Axe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "CopperTongs", title = "Copper Tongs", kind = "Tongs", look = "Tongs", transport = "Tongs" }
rttr:AddWare{ name = "CopperHammer", title = "Copper Hammer", kind = "Hammer", look = "Hammer", transport = "Hammer" }
rttr:AddWare{ name = "CopperSaw", title = "Copper Saw", kind = "Saw", look = "Saw", transport = "Saw" }
rttr:AddWare{name = "CopperPickAxe", title = "Copper PickAxe", kind = "PickAxe", look = "PickAxe", transport = "PickAxe"}
rttr:AddWare{name = "CopperShovel", title = "Copper Shovel", kind = "Shovel", look = "Shovel", transport = "Shovel"}
rttr:AddWare{name = "CopperCrucible", title = "Copper Crucible", kind = "Crucible", look = "Crucible", transport = "Crucible"}
rttr:AddWare{name = "CopperScythe", title = "Copper Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe"}
rttr:AddWare{name = "CopperCleaver", title = "Copper Cleaver", kind = "Cleaver", look = "Cleaver", transport = "Cleaver"}
rttr:AddWare{name = "CopperKnife", title = "Copper Knife", kind = "Knife", look = "Cleaver", transport = "Cleaver"}

rttr:AddWare{name = "BronzeIngot", title = "Bronze Ingot", look = "Iron", transport = "Iron"}

rttr:AddWare{name = "BronzeSword", title = "Bronze Sword", kind = { "Sword", "Weapon" }, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "BronzeShield", title = "Bronze Shield", kind = "Shield", look = "Shield", transport = "Shield"}
rttr:AddWare{name = "BronzeSpear", title = "Bronze Spear", kind = { "Spear", "Weapon", "FishingTool", "HuntingTool" }, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "BronzeArmor", title = "Bronze Armor", kind = "Armor", look = "Armor", transport = "Armor"} -- Armor soll später eine andere Funktionsweise haben und die Stats der Einheit beeifnlussen, aber das sollen sowieso alle Ausrüstungen für Einheiten

rttr:AddWare{ name = "BronzeAxe", title = "Bronze Axe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "BronzeTongs", title = "Bronze Tongs", kind = "Tongs", look = "Tongs", transport = "Tongs" }
rttr:AddWare{ name = "BronzeHammer", title = "Bronze Hammer", kind = "Hammer", look = "Hammer", transport = "Hammer" }
rttr:AddWare{ name = "BronzeSaw", title = "Bronze Saw", kind = "Saw", look = "Saw", transport = "Saw" }
rttr:AddWare{name = "BronzePickAxe", title = "Bronze PickAxe", kind = "PickAxe", look = "PickAxe", transport = "PickAxe"}
rttr:AddWare{name = "BronzeShovel", title = "Bronze Shovel", kind = "Shovel", look = "Shovel", transport = "Shovel"}
rttr:AddWare{name = "BronzeCrucible", title = "Bronze Crucible", kind = "Crucible", look = "Crucible", transport = "Crucible"}
rttr:AddWare{name = "BronzeScythe", title = "Bronze Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe"}
rttr:AddWare{name = "BronzeCleaver", title = "Bronze Cleaver", kind = "Cleaver", look = "Cleaver", transport = "Cleaver"}
rttr:AddWare{name = "BronzePlough", title = "Bronze Plough", kind = "Plough", look = "Cleaver", transport = "Cleaver", volume = 4}
rttr:AddWare{name = "BronzeKnife", title = "Bronze Knife", kind = "Knife", look = "Cleaver", transport = "Cleaver"}

rttr:AddWare{name = "Obsidian", title = "Obsidian", look = "Coal", transport = "Coal"}

rttr:AddWare{name = "ObsidianSword", title = "Obsidian Sword", kind = { "Sword", "Weapon" }, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "ObsidianSpear", title = "Obsidian Spear", kind = {"Spear", "Weapon", "FishingTool", "HuntingTool"}, look = "Sword", transport = "Sword"}
rttr:AddWare{name = "ObsidianArrow", title = "Obsidian Arrow", kind = "Arrow", look = "Bow", transport = "Bow"} 
rttr:AddWare{ name = "CopperArrow", title = "Copper Arrow", kind = "Arrow", look = "Bow", transport = "Bow" } -- Arrows sollten vom Bogen verbraucht werden. Ähnlich wie bei Transportmitteln können auch Werkzeuge Verbrauchsmaterialien haben, ohne die sie nicht funktionieren
rttr:AddWare{ name = "BronzeArrow", title = "Bronze Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }
rttr:AddWare{ name = "IronArrow", title = "Iron Arrow", kind = "Arrow", look = "Bow", transport = "Bow" }

rttr:AddWare{name = "ObsidianAxe", title = "Obsidian Axe", kind = "Axe", look = "Axe", transport = "Axe"}
rttr:AddWare{ name = "ObsidianSaw", title = "Obsidian Saw", kind = "Saw", look = "Saw", transport = "Saw" }
rttr:AddWare{name = "ObsidianScythe", title = "Obsidian Scythe", kind = "Scythe", look = "Scythe", transport = "Scythe"}
rttr:AddWare{name = "ObsidianCleaver", title = "Obsidian Cleaver", kind = "Cleaver", look = "Cleaver", transport = "Cleaver"}
rttr:AddWare{name = "ObsidianKnife", title = "Obsidian Knife", kind = "Knife", look = "Cleaver", transport = "Cleaver"}

rttr:AddWare{name = "IronPlough", title = "Iron Plough", kind = "Plough", look = "Cleaver", transport = "Cleaver", volume = 4}
rttr:AddWare{name = "IronKnife", title = "Iron Knife", kind = "Knife", look = "Cleaver", transport = "Cleaver"}

rttr:AddWare{ name = "WoodenHammer", title = "Wooden Hammer", kind = "Hammer", look = "Hammer", transport = "Hammer" } 
rttr:AddWare{ name = "WoodenSpindle", title = "Wooden Spindle", kind = "Spindle", look = "Bow", transport = "Bow" } 
rttr:AddWare{ name = "WoodenBucket", title = "Wooden Bucket", kind = "Bucket", look = "Water", transport = "Water" } 
rttr:AddWare{ name = "WoodenPress", title = "Wooden Press", kind = "Press", look = "Stones", transport = "Water", volume = 4 }
rttr:AddWare{ name = "Handcart", title = "Handcart", kind = "Cart", look = "Boards", transport = "Water", volume = 2 } -- zweirädriger Handkarren: Transportmittel (transport.lua) und Werkzeug in DiggingPit und OreCollector (tools.lua)

rttr:AddWare{ name = "Yarn", title = "Yarn", kind = {"fastener"}, look = "Flour", transport = "Flour"}
rttr:AddWare{ name = "Rope", title = "Rope", kind = {"fastener", "tendon"}, look = "Wood", transport = "Wood" } 
rttr:AddWare{ name = "AnimalTendon", title = "Animal Tendon", kind ={"tendon"}, look = "Wood", transport = "Wood" } 

-- Seeds
rttr:AddWare{ name = "PapyrusSeed", title = "PapyrusSeed", kind = { "Seed" }, properties = { "compostable"}, look = "Grapes", transport = "Grain"} 
rttr:AddWare{ name = "ReedSeed", title = "ReedSeed", kind = { "Seed" }, properties = { "compostable"}, look = "Grapes", transport = "Grain"} 
rttr:AddWare{ name = "HempSeed", title = "HempSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "FlaxSeed", title = "FlaxSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "LinSeed", title = "LinSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "WheatSeed", title = "WheatSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "CabbageSeed", title = "CabbageSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "WarrigalGreensSeed", title = "WarrigalGreensSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "CornSeed", title = "CornSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "TomatoSeed", title = "TomatoSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "PotatoSeed", title = "PotatoSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "KangarooGrassSeed", title = "KangarooGrassSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "OldWorldCottonSeed", title = "OldWorldCottonSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}
rttr:AddWare{ name = "NewWorldCottonSeed", title = "NewWorldCottonSeed", kind = "Seed", properties = { "compostable"}, look = "Grapes", transport = "Grain"}

-- pflanzliche Waren. Wicker: Material, aus dem man Körbe flicht (BasketWeaver). Wolle, Baumwolle und Seide gehören nicht
-- dazu, aus ihnen macht man Garn
rttr:AddWare{name = "PapyrusPlant", title = "Papyrus Plant", kind = { "Fibers", "Wicker" }, properties = { "compostable"}, look = "Grain", transport = "Grain"} -- bitte Waren nur in 1 Zeile schreiben
rttr:AddWare{ name = "Thatch", title = "Thatch", kind = { "Fibers", "Wicker", "BasicRoofMaterial" }, properties = { "compostable"}, look = "Grain", transport = "Grain"}
rttr:AddWare{ name = "Reed", title = "Reed", kind = { "Fibers", "Wicker", "BasicRoofMaterial" }, properties = { "compostable"}, look = "Grain", transport = "Grain"}
rttr:AddWare{ name = "Hemp", title = "Hemp", kind = "Fibers", look = "Grain", properties = { "compostable"}, transport = "Grain"}
rttr:AddWare{ name = "Flax", title = "Flax", kind = "Fibers", look = "Grain", properties = { "compostable"}, transport = "Grain"}
rttr:AddWare{ name = "Lin", title = "Lin", kind = "Fibers", look = "Grain", properties = { "compostable"}, transport = "Grain"}
rttr:AddWare{ name = "Cotton", title = "Cotton", kind = {"Fibers", "Wool"}, look = "Grain", properties = { "compostable"}, transport = "Grain"}
rttr:AddWare{ name = "LindenBast", title = "LindenBast", kind = { "Fibers", "Wicker" }, properties = { "compostable"}, look = "Grain", transport = "Grain"} -- vom Holzfäller, wenn er eine Linde fällt (workshops.lua, recipes, tree = "Linden")
rttr:AddWare{ name = "BirchBark", title = "BirchBark", kind = "Bark", properties = { "compostable", "flammable" }, look = "Wood", transport = "Wood"} -- vom Holzfäller, wenn er eine Birke fällt (workshops.lua, recipes, tree = "Birch")

rttr:AddWare{ name = "Beeswax", title = "Beeswax", kind = "Wax", properties = { "flammable" }, look = "Coins", transport = "Coins"} -- vom HoneyCollector, mit jedem Honig eins. Wilde Bienenstöcke (Gast Beehive in mapobjects.lua) sitzen in Laubbäumen, verteilt nach Klima (world/mapgen.lua, Wildbienen). Später soll ein Imker auch eigene Bienenstöcke "anbauen" können
rttr:AddWare{ name = "Honey", title = "Honey", kind = { { "Food", gives = 0.5, slots = 0.5 } }, look = "Gold", transport = "Gold"} -- vom HoneyCollector aus wilden Bienenstöcken gesammelt (wie Beeswax)
-- Nahrungspflanzen
rttr:AddWare{ name = "Cabbage", title = "Cabbage", kind = {"Ingredient"}, look = "IronOre", transport = "IronOre"} 
rttr:AddWare{ name = "WarrigalGreens", title = "WarrigalGreens", kind = {"Ingredient"}, look = "IronOre", transport = "IronOre"} 
rttr:AddWare{ name = "Tomato", title = "Tomato", kind = {{ "Food", gives = 0.7, slots = 1 }, "Ingredient"}, look = "IronOre", transport = "Gold"} 
rttr:AddWare{ name = "Potato", title = "Potato", kind = {"Ingredient"},  look = "Gold", transport = "Gold"} 

--Getreide
rttr:AddWare{ name = "Corn", title = "Corn", kind = {{ "Food", gives = 0.8, slots = 1 }, "Ingredient", "Grain", "Fodder", "Forage", "Feed"}, look = "Gold", transport = "Gold"} 
rttr:AddWare{ name = "KangarooGrass", title = "Kangaroo Grass", kind = {"Grain", "Fodder", "Forage", "Feed"}, look = "Gold", transport = "Gold"} 

rttr:AddWare{ name = "Meal", title = "Meal", kind = {{"Food", gives = 1.5}},  look = "Meat", transport = "Meat"} 

-- Tierprodukte
rttr:AddWare{ name = "Sheep", title = "Sheep", kind = {"Animal", "PeltAnimal"}, climate = { temperature = {15, 65}, humidity = {10, 70} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true}
rttr:AddWare{ name = "SheepWool", title = "Wool", kind = { "Fibers", "Wool" },  look = "Stones", transport = "Stones"} 
rttr:AddWare{ name = "Ivory", title = "Ivory", kind = "CarvingMaterial", look = "Stones", transport = "Stones"} -- vom Jäger, wenn er einen Elefanten, ein Mammut oder ein Mastodon erlegt (workshops.lua, Hunter, animal). Der BoneCarver schnitzt daraus so viel wie aus 3 Bones. Das Horn des Nashorns ist kein Elfenbein
rttr:AddWare{ name = "Seal", title = "Seal", kind = {"Animal", "SkinAnimal"}, look = "Ham", transport = "Ham", volume = 2, walks = true}
rttr:AddWare{ name = "SealSkins", title = "SealSkins", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins"}  
rttr:AddWare{ name = "Cow", title = "Cow", kind = {"Animal", "HideAnimal"}, climate = { temperature = {20, 60}, humidity = {30, 90} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true}
rttr:AddWare{ name = "Cheese", title = "Cheese", kind = { "Food", "Ingredient" }, look = "Bread", transport = "Bread" } -- wird in der Kitchen aus Milch (Tag Milk) und Firewood hergestellt
rttr:AddWare{ name = "CowMilk", title = "Milk", kind = {"Milk"}, properties = {"drinkable"}, look = "Ham", transport = "Ham"} -- von Kuh und Ziege. Der Bezeichner bleibt, weil Milk schon ein Tag ist


-- Klebstoffe. flammable: brennbarer Stoff für die Fackel (Torch, workshops.lua, WoodWorkshop); auch BirchBark und Beeswax
rttr:AddWare{ name = "Resin", title = "Resin", kind ={"adhesive", "fastener"}, properties = { "flammable" }, look = "Gold", transport = "Gold"} -- vom ResinTapper an Kiefern und Tannen gesammelt (Gast ResinDeposit in mapobjects.lua, Regel Harz in world/mapgen.lua), die Bäume bleiben stehen. Fichte und Pinie gibt es noch nicht als Baumart (rttr:AddTree)
rttr:AddWare{ name = "Pitch", title = "Pitch", kind ={"adhesive", "fastener"}, properties = { "flammable" }, look = "Coal", transport = "Coal"} -- wird in der PitchBoiler (workshops.lua) aus BirchBark und Firewood hergestellt
rttr:AddWare{ name = "Tar", title = "Tar", kind ={"adhesive", "fastener"}, properties = { "flammable" }, look = "Coal", transport = "Coal"} -- wird im PitchBoiler (workshops.lua) aus Nadelholz (Softwood) und Firewood hergestellt
rttr:AddWare{ name = "BoneGlue", title = "Bone Glue", kind = { "adhesive", "fastener" }, look = "Gold", transport = "Gold" } -- wird im PitchBoiler aus Bones, Firewood und Water gekocht. Brennt schlecht, deshalb nicht flammable
rttr:AddWare{ name = "Bitumen", title = "Bitumen",  kind ={"adhesive", "fastener"}, properties = { "flammable" }, look = "Coal", transport = "Coal"}

rttr:AddWare{ name = "Asphalt", title = "Asphalt", look = "Water", transport = "Water"}

rttr:AddWare{ name = "Firewood", title = "Firewood", kind = { { "Warmth", gives = 1, slots = 1 } }, look = "Wood", transport = "Wood"}
-- Baumaterial
rttr:AddWare{ name = "Adobe", title = "Adobe", kind = "BasicBuildingMaterial", look = "Leather", transport = "Stones" }

rttr:AddWare{ name = "LoamBrick", title = "LoamBrick", kind = { "Stones", "BasicRoofMaterial" }, look = "Leather", transport = "Stones" }

-- Mörtel bzw. römischen Beton hinzufügen. Basierend auf Bindemittel wie Kalk oder Gips

-- Holz und Setzlinge der Baumarten (rttr:SetTree und rttr:AddTree in mapobjects.lua).
-- Der Holzfäller bringt das Holz der Art, die er gefällt hat, und dazu den Setzling der Art
-- (workshops.lua, recipes). Der Förster pflanzt die Art des Setzlings, den er verbraucht (workshops.lua, inputs).
-- Hartholz (Hardwood): Laubbäume, Weichholz (Softwood): Nadelbäume. Palmen und Ananas haben kein Holz im engeren Sinn,
-- nur Wood.
rttr:AddWare{ name = "BirchLog", title = "BirchLog", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "OakLog", title = "OakLog", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "PalmLog", title = "PalmLog", kind = { "Wood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "PineappleLog", title = "PineappleLog", kind = { "Wood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "CypressLog", title = "CypressLog", kind = { "Wood", "Softwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "CherryLog", title = "CherryLog", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "FirLog", title = "FirLog", kind = { "Wood", "Softwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "LindenLog", title = "LindenLog", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }

rttr:AddWare{ name = "PineSapling", title = "PineSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "BirchSapling", title = "BirchSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "OakSapling", title = "OakSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Palm1Sapling", title = "Palm1Sapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "Palm2Sapling", title = "Palm2Sapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "PineappleSapling", title = "PineappleSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CypressSapling", title = "CypressSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CherrySapling", title = "CherrySapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "FirSapling", title = "FirSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "LindenSapling", title = "LindenSapling", kind = "Sapling", properties = { "compostable"}, look = "Grain", transport = "Grain" }


rttr:AddWare{ name = "Compost", title = "Compost", kind = "Fertilizer", properties = { "compostable"}, look = "Coal", transport = "Grain" }

-------------------------------------------------------------------------------
-- Rekrutierung: Womit ein Lagerhaus aus einem Gehilfen einen Soldaten macht.
-- rttr:SetRecruitment{ ... }
--   Jeder Eintrag ist eine Tag-Abfrage (ein Text = ein Tag, eine Liste = alle diese Tags). Ein Soldat braucht von jedem
--   Eintrag 1 Ware, die dazu passt. Liegen mehrere passende Waren im Lager, nimmt er die, von der dort am meisten liegt.
--   Beispiel: 5 IronSword und 8 BronzeSword im Lager: Der nächste Soldat nimmt ein BronzeSword.
--   Eine Ware darf nur zu einem Eintrag passen. Alle Soldaten sind gleich stark, egal womit sie rekrutiert wurden.
--   Weapon haben alle Schwerter und Speere, Shield alle Schilde.
-- Ohne diese Zeile gilt das Original: 1 Schwert, 1 Schild, 1 Bier.
-------------------------------------------------------------------------------
rttr:SetRecruitment{ "Beer", "Weapon", "Shield" }

-- Hilfsmittel für Minen, Schmelzen und Fischer (Werkzeuge, tools.lua)
rttr:AddWare{ name = "Torch", title = "Torch", kind = "Light", look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "Bellows", title = "Bellows", look = "Leather", transport = "Leather" }
rttr:AddWare{ name = "ClayCrucible", title = "Clay Crucible", kind = "Crucible", look = "Crucible", transport = "Crucible" }
rttr:AddWare{ name = "FishingNet", title = "Fishing Net", kind = {"Net", "FishingTool"}, look = "RodAndLine", transport = "RodAndLine" }

rttr:AddWare{ name = "Quicklime", title = "Quicklime", kind = "Binder", look = "Flour", transport = "Flour" } -- gebrannter Kalk aus dem LimeKiln, für Pergament (Tannery)

-- Wissensmedien: Tontafel (Pottery), Knotenschnurbündel (CordageShop), Wachstafel (BoneCarver), Pergament (Tannery)
rttr:AddWare{ name = "ClayTabletLWP", title = "Clay Tablet LWP", kind = { "ClayTablet", "KnowledgeMedium" }, properties = { "LWP" }, look = "Stones", transport = "Stones", knowledge = { LWP = 2 } }
rttr:AddWare{ name = "ClayTabletIWP", title = "Clay Tablet IWP", kind = { "ClayTablet", "KnowledgeMedium" }, properties = { "IWP" }, look = "Stones", transport = "Stones", knowledge = { IWP = 2 } }
rttr:AddWare{ name = "ClayTabletMWP", title = "Clay Tablet MWP", kind = { "ClayTablet", "KnowledgeMedium" }, properties = { "MWP" }, look = "Stones", transport = "Stones", knowledge = { MWP = 2 } }
-- Knotenschnurbündel: nur in Lagern und dort voll. Bibliotheken nehmen es nicht (Faktor 0)
local quipuFactor = { Headquarters = 1, Storehouse = 1, HarborBuilding = 1, Library = 0 }
rttr:AddWare{ name = "QuipuLWP", title = "Quipu LWP", kind = { "Quipu", "KnowledgeMedium" }, properties = { "LWP" }, look = "Flour", transport = "Flour", knowledge = { LWP = 2 }, mediaFactor = quipuFactor }
rttr:AddWare{ name = "QuipuIWP", title = "Quipu IWP", kind = { "Quipu", "KnowledgeMedium" }, properties = { "IWP" }, look = "Flour", transport = "Flour", knowledge = { IWP = 2 }, mediaFactor = quipuFactor }
rttr:AddWare{ name = "QuipuMWP", title = "Quipu MWP", kind = { "Quipu", "KnowledgeMedium" }, properties = { "MWP" }, look = "Flour", transport = "Flour", knowledge = { MWP = 2 }, mediaFactor = quipuFactor }
rttr:AddWare{ name = "WaxTabletLWP", title = "Wax Tablet LWP", kind = { "WaxTablet", "KnowledgeMedium" }, properties = { "LWP" }, look = "Boards", transport = "Boards", knowledge = { LWP = 2 } }
rttr:AddWare{ name = "WaxTabletIWP", title = "Wax Tablet IWP", kind = { "WaxTablet", "KnowledgeMedium" }, properties = { "IWP" }, look = "Boards", transport = "Boards", knowledge = { IWP = 2 } }
rttr:AddWare{ name = "WaxTabletMWP", title = "Wax Tablet MWP", kind = { "WaxTablet", "KnowledgeMedium" }, properties = { "MWP" }, look = "Boards", transport = "Boards", knowledge = { MWP = 2 } }
rttr:AddWare{ name = "ParchmentLWP", title = "Parchment LWP", kind = { "Parchment", "KnowledgeMedium" }, properties = { "LWP" }, look = "Skins", transport = "Skins", knowledge = { LWP = 3 } }
rttr:AddWare{ name = "ParchmentIWP", title = "Parchment IWP", kind = { "Parchment", "KnowledgeMedium" }, properties = { "IWP" }, look = "Skins", transport = "Skins", knowledge = { IWP = 3 } }
rttr:AddWare{ name = "ParchmentMWP", title = "Parchment MWP", kind = { "Parchment", "KnowledgeMedium" }, properties = { "MWP" }, look = "Skins", transport = "Skins", knowledge = { MWP = 3 } }

-------------------------------------------------------------------------------
-- Pflanzen und Tiere der Zonen (claude/konzept-2026-12-23-pflanzen-tiere.md). Eine Art wächst oder lebt zu Beginn nur in
-- Zonen, in denen es sie oder ihre wilde Stammform schon vor 12 000 Jahren gab. Wo genau, steht in world/mapgen.lua.
-- Feldpflanzen: Zu jeder gehört ein Saatgut (...Seed), das die Plantage beim Pflanzen verbraucht und beim Ernten
-- zurückbekommt (workshops.lua: GrainFarm, VegetableFarm, FiberFarm).
-------------------------------------------------------------------------------
-- Getreide (Zone der Wildform)
rttr:AddWare{ name = "Barley", title = "Barley", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Gerste, Orient
rttr:AddWare{ name = "BarleySeed", title = "Barley Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Rye", title = "Rye", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Roggen, Orient
rttr:AddWare{ name = "RyeSeed", title = "Rye Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Sorghum", title = "Sorghum", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Mohrenhirse, Africa
rttr:AddWare{ name = "SorghumSeed", title = "Sorghum Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "PearlMillet", title = "Pearl Millet", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Perlhirse, Africa
rttr:AddWare{ name = "PearlMilletSeed", title = "Pearl Millet Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Rice", title = "Rice", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Reis, Asia
rttr:AddWare{ name = "RiceSeed", title = "Rice Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "FoxtailMillet", title = "Foxtail Millet", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Kolbenhirse, Asia
rttr:AddWare{ name = "FoxtailMilletSeed", title = "Foxtail Millet Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Quinoa", title = "Quinoa", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Southamerica
rttr:AddWare{ name = "QuinoaSeed", title = "Quinoa Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
-- Gemüse und Knollen
rttr:AddWare{ name = "Chickpea", title = "Chickpea", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Kichererbse, Orient
rttr:AddWare{ name = "ChickpeaSeed", title = "Chickpea Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Yam", title = "Yam", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Yamswurzel, Africa
rttr:AddWare{ name = "YamSeed", title = "Yam Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Soybean", title = "Soybean", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Sojabohne, Asia
rttr:AddWare{ name = "SoybeanSeed", title = "Soybean Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Squash", title = "Squash", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Kürbis, Northamerica
rttr:AddWare{ name = "SquashSeed", title = "Squash Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Bean", title = "Bean", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Gartenbohne, Northamerica
rttr:AddWare{ name = "BeanSeed", title = "Bean Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Cassava", title = "Cassava", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Maniok, Southamerica
rttr:AddWare{ name = "CassavaSeed", title = "Cassava Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Taro", title = "Taro", kind = "Ingredient", properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Ozeanien
rttr:AddWare{ name = "TaroSeed", title = "Taro Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Banana", title = "Banana", kind = { { "Food", gives = 0.5, slots = 1 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Ozeanien
rttr:AddWare{ name = "BananaSeed", title = "Banana Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "YamDaisy", title = "Yam Daisy", kind = "Ingredient", properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Murnong, essbare Wurzel, Australia
rttr:AddWare{ name = "YamDaisySeed", title = "Yam Daisy Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
-- Fasern und Baumaterial vom Feld
rttr:AddWare{ name = "Agave", title = "Agave", kind = { "Fibers", "Wicker" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Northamerica
rttr:AddWare{ name = "AgaveSeed", title = "Agave Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Bamboo", title = "Bamboo", kind = { "BasicBuildingMaterial", "BasicRoofMaterial", "Wicker" }, properties = { "compostable" }, look = "Wood", transport = "Wood" } -- Bambus, Asia: Baumaterial vom Feld statt aus dem Wald
rttr:AddWare{ name = "BambooSeed", title = "Bamboo Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
-- Genussmittel (Tag Stimulant): Die Mine verbraucht sie als Werkzeug und arbeitet damit schneller (tools.lua)
rttr:AddWare{ name = "TeaLeaves", title = "Tea Leaves", kind = "Stimulant", properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Tee, Asia
rttr:AddWare{ name = "TeaLeavesSeed", title = "Tea Leaves Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "CocaLeaves", title = "Coca Leaves", kind = "Stimulant", properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Koka, Southamerica
rttr:AddWare{ name = "CocaLeavesSeed", title = "Coca Leaves Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "KolaNut", title = "Kola Nut", kind = "Stimulant", properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Africa, vom KolaTree
rttr:AddWare{ name = "Cacao", title = "Cacao", kind = "Stimulant", properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Southamerica, vom CacaoTree
-- Früchte der Bäume (Gäste in mapobjects.lua): Der FruitPicker sammelt sie, der Baum bleibt stehen
rttr:AddWare{ name = "Hazelnut", title = "Hazelnut", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Europa, HazelTree
rttr:AddWare{ name = "CrabApple", title = "Crab Apple", kind = "Ingredient", properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Holzapfel, Europa, CrabAppleTree
rttr:AddWare{ name = "Date", title = "Date", kind = { { "Food", gives = 0.7, slots = 0.8 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Dattel, Orient, DatePalm
rttr:AddWare{ name = "Olive", title = "Olive", kind = "Ingredient", properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Orient, OliveTree
rttr:AddWare{ name = "BaobabFruit", title = "Baobab Fruit", kind = { { "Food", gives = 0.7, slots = 0.7 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Africa, BaobabTree
rttr:AddWare{ name = "Peach", title = "Peach", kind = { { "Food", gives = 0.7, slots = 0.7 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Pfirsich, Asia, PeachTree
rttr:AddWare{ name = "SilkCocoon", title = "Silk Cocoon", kind = "Fibers", look = "Stones", transport = "Stones" } -- Kokon des wilden Seidenspinners, Asia, MulberryTree
rttr:AddWare{ name = "MapleSyrup", title = "Maple Syrup", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, look = "Beer", transport = "Beer" } -- Ahornsirup, Northamerica, SugarMaple
rttr:AddWare{ name = "Pecan", title = "Pecan", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Northamerica, PecanTree
rttr:AddWare{ name = "BrazilNut", title = "Brazil Nut", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Paranuss, Southamerica, BrazilNutTree
rttr:AddWare{ name = "Breadfruit", title = "Breadfruit", kind = { { "Food", gives = 0.8, slots = 1 }, "Ingredient" }, properties = { "compostable" }, look = "Bread", transport = "Bread" } -- Brotfrucht, Ozeanien, BreadfruitTree
rttr:AddWare{ name = "Coconut", title = "Coconut", kind = { { "Food", gives = 0.8, slots = 0.8 }, "Ingredient" }, properties = { "compostable" }, look = "IronOre", transport = "IronOre" } -- Ozeanien, CoconutPalm
rttr:AddWare{ name = "Macadamia", title = "Macadamia", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, properties = { "compostable" }, look = "Gold", transport = "Gold" } -- Australia, MacadamiaTree
rttr:AddWare{ name = "Wattleseed", title = "Wattleseed", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Akaziensamen, Australia, WattleTree: das einzige Getreide, das auf einem Baum wächst
rttr:AddWare{ name = "Acorn", title = "Acorn", kind = { "Fodder", "Feed" }, properties = { "compostable" }, look = "Gold", transport = "Grain" } -- Eichel, von jeder Oak: Schweinefutter ohne Getreide
rttr:AddWare{ name = "Sago", title = "Sago", kind = "Ingredient", properties = { "compostable" }, look = "Flour", transport = "Flour" } -- Stärke aus dem Stamm der SagoPalm, vom Holzfäller beim Fällen, Ozeanien
-- Säfte und Harze der Bäume, vom ResinTapper
rttr:AddWare{ name = "GumArabic", title = "Gum Arabic", kind = "adhesive", look = "Gold", transport = "Gold" } -- Africa, AcaciaTree
rttr:AddWare{ name = "Latex", title = "Latex", kind = { "adhesive", "fastener" }, look = "Flour", transport = "Flour" } -- Kautschuk, Africa und Southamerica, RubberTree
rttr:AddWare{ name = "KauriGum", title = "Kauri Gum", kind = { "adhesive", "fastener" }, properties = { "flammable" }, look = "Gold", transport = "Gold" } -- Ozeanien, KauriTree
rttr:AddWare{ name = "GrassTreeResin", title = "Grass Tree Resin", kind = { "adhesive", "fastener" }, properties = { "flammable" }, look = "Gold", transport = "Gold" } -- Australia, GrassTree
-- Holz der neuen Baumarten
rttr:AddWare{ name = "MahoganyLog", title = "Mahogany Log", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "AcaciaLog", title = "Acacia Log", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "AraucariaLog", title = "Araucaria Log", kind = { "Wood", "Softwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "SouthernBeechLog", title = "Southern Beech Log", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "KauriLog", title = "Kauri Log", kind = { "Wood", "Softwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "EucalyptusLog", title = "Eucalyptus Log", kind = { "Wood", "Hardwood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" } -- EucalyptusTree und CiderGum, beide sind Eukalyptusarten
-- Setzlinge: vom Holzfäller (Bäume mit Holz), vom FruitPicker und vom ResinTapper (Bäume, die niemand fällt)
rttr:AddWare{ name = "MahoganySapling", title = "Mahogany Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "AcaciaSapling", title = "Acacia Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "AraucariaSapling", title = "Araucaria Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "SouthernBeechSapling", title = "Southern Beech Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "SagoPalmSapling", title = "Sago Palm Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "KauriSapling", title = "Kauri Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "EucalyptusSapling", title = "Eucalyptus Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CiderGumSapling", title = "Cider Gum Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CypressPineSapling", title = "Cypress Pine Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "HazelSapling", title = "Hazel Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CrabAppleSapling", title = "Crab Apple Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "DatePalmSapling", title = "Date Palm Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "OliveSapling", title = "Olive Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "BaobabSapling", title = "Baobab Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "KolaSapling", title = "Kola Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "PeachSapling", title = "Peach Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "MulberrySapling", title = "Mulberry Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "SugarMapleSapling", title = "Sugar Maple Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "PecanSapling", title = "Pecan Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "BrazilNutSapling", title = "Brazil Nut Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CacaoSapling", title = "Cacao Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "BreadfruitSapling", title = "Breadfruit Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "CoconutPalmSapling", title = "Coconut Palm Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "MacadamiaSapling", title = "Macadamia Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "WattleSapling", title = "Wattle Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "RubberSapling", title = "Rubber Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
rttr:AddWare{ name = "GrassTreeSapling", title = "Grass Tree Sapling", kind = "Sapling", properties = { "compostable" }, look = "Grain", transport = "Grain" }
-- Häute der Wildtiere (Tag Skins, für die Tannery), vom Jäger je nach Tierart
rttr:AddWare{ name = "WolfSkin", title = "Wolf Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "BearSkin", title = "Bear Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "BeaverSkin", title = "Beaver Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "LeopardSkin", title = "Leopard Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "TigerSkin", title = "Tiger Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "JaguarSkin", title = "Jaguar Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "LionSkin", title = "Lion Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "PossumSkin", title = "Possum Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "CuscusSkin", title = "Cuscus Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "CrocodileSkin", title = "Crocodile Skin", kind = "Skins", look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "KangarooSkin", title = "Kangaroo Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
rttr:AddWare{ name = "ThylacineSkin", title = "Thylacine Skin", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" }
-- Tiere der Höfe und was sie außer Fleisch bringen
rttr:AddWare{ name = "Goat", title = "Goat", kind = { "Animal", "PeltAnimal" }, climate = { temperature = {20, 100}, humidity = {0, 60} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- GoatFarm
rttr:AddWare{ name = "Llama", title = "Llama", kind = "Animal", climate = { temperature = {5, 60}, humidity = {10, 70} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- PackAnimalFarm
rttr:AddWare{ name = "Poultry", title = "Poultry", kind = "Animal", climate = { temperature = {30, 100}, humidity = {15, 90} }, look = "Ham", transport = "Ham" } -- Perlhuhn, Huhn, Truthahn oder Moschusente, PoultryFarm
rttr:AddWare{ name = "GuineaPig", title = "Guinea Pig", kind = "Animal", climate = { temperature = {20, 70}, humidity = {20, 80} }, look = "Ham", transport = "Ham" } -- Meerschweinchen, SmallAnimalFarm
rttr:AddWare{ name = "Feathers", title = "Feathers", look = "Flour", transport = "Flour" } -- vom Jäger (Laufvögel, Hühnervögel) und von der PoultryFarm, für Pfeile
rttr:AddWare{ name = "WoodenArrow", title = "Wooden Arrow", kind = "Arrow", look = "Bow", transport = "Bow" } -- Holzpfeil mit Federn, vom WoodWorkshop

-- Transportmittel (transport.lua, rttr:AddTransportGear). Der Handcart steht oben bei den Holzwerkzeugen
rttr:AddWare{ name = "Basket", title = "Basket", look = "Grapes", transport = "Water", volume = 1 } -- vom BasketWeaver aus Wicker
rttr:AddWare{ name = "CarryingFrame", title = "Carrying Frame", look = "Boards", transport = "Water", volume = 1 } -- Tragegestell für den Rücken, vom WoodWorkshop
rttr:AddWare{ name = "Donkey", title = "Donkey", kind = { "PackAnimal", "Animal", "HideAnimal" }, climate = { temperature = {40, 100}, humidity = {0, 50} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Packesel, von der PackAnimalFarm. Das Slaughterhouse schlachtet nur, was niemand zum Tragen braucht

-------------------------------------------------------------------------------
-- Inhaltsupdate Nutztiere (T122, 2027-01-01, claude/konzept-2027-01-01-nutztiere-pflanzen-rohstoffe.md)
-- Grundsatz des Nutzers: Viele Tiere liefern sehr ähnliche Produkte. Gleiche Produkte sind deshalb dieselbe Ware
-------------------------------------------------------------------------------
-- Was die Tiere außer Fleisch und Knochen geben
rttr:AddWare{ name = "RichMilk", title = "Rich Milk", kind = "Milk", properties = { "drinkable" }, look = "Ham", transport = "Ham" } -- fette Milch vom Schaf: 1 davon gibt so viel Käse wie 2 CowMilk (workshops.lua, Kitchen)
rttr:AddWare{ name = "Pelt", title = "Pelt", kind = { "Skins", { "Warmth", gives = 5, slots = 1 } }, look = "Skins", transport = "Skins" } -- Fell von Schaf, Ziege und Lama
rttr:AddWare{ name = "Egg", title = "Egg", kind = { { "Food", gives = 0.5, slots = 0.5 }, "Ingredient" }, look = "Flour", transport = "Flour" } -- PoultryFarm
rttr:AddWare{ name = "Tallow", title = "Tallow", kind = "Fat", properties = { "flammable" }, look = "Gold", transport = "Gold" } -- Talg vom Slaughterhouse, für Fackeln
rttr:AddWare{ name = "Manure", title = "Manure", kind = { "Fertilizer", { "Warmth", gives = 0.5, slots = 1 } }, look = "Coal", transport = "Grain" } -- Mist aller Tiere: Dünger der Felder oder, getrocknet, Brennstoff der Häuser
-- Futter vom Grasland und von neuen Feldern
rttr:AddWare{ name = "Hay", title = "Hay", kind = { "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Heu, die GrainFarm mäht es auf dem GrasslandDeposit. 2 Hay ersetzen 1 Getreide
rttr:AddWare{ name = "Alfalfa", title = "Alfalfa", kind = { "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Luzerne, Orient: so nahrhaft wie Getreide, aber kein Brot und kein Bier
rttr:AddWare{ name = "AlfalfaSeed", title = "Alfalfa Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "Ichu", title = "Ichu", kind = { "Forage", "Feed", "Fibers", "Wicker", "BasicRoofMaterial" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Andengras, Southamerica: Futter, Faser und Dach
rttr:AddWare{ name = "IchuSeed", title = "Ichu Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
-- Flaschenkürbis, Africa: Die getrocknete Frucht (Kalebasse) ist ein Eimer vom Feld, ohne Boards
rttr:AddWare{ name = "Calabash", title = "Calabash", kind = "Bucket", look = "Water", transport = "Water" }
rttr:AddWare{ name = "CalabashSeed", title = "Calabash Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }

-- Küste
rttr:AddWare{ name = "Mussel", title = "Mussel", kind = { "Food", "Ingredient" }, properties = { "compostable" }, look = "Fish", transport = "Fish" }
rttr:AddWare{ name = "Shell", title = "Shell", kind = { "LimeSource", "CarvingMaterial" }, look = "Stones", transport = "Stones" } -- Muschelschale: brennt zu Kalk, lässt sich schnitzen. 2 zählen wie 1 Limestone oder 1 Bones
rttr:AddWare{ name = "Kelp", title = "Kelp", kind = { "Fertilizer", "Fodder", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Tang: Dünger und Futter
rttr:AddWare{ name = "Guano", title = "Guano", kind = "Fertilizer", look = "Flour", transport = "Grain" } -- Vogelkot
rttr:AddWare{ name = "Driftwood", title = "Driftwood", kind = { "Wood", "BasicBuildingMaterial", "BasicRoofMaterial" }, look = "Wood", transport = "Wood" } -- Treibholz
rttr:AddWare{ name = "WildRice", title = "Wild Rice", kind = { "Grain", "Fodder", "Forage", "Feed" }, properties = { "compostable" }, look = "Grain", transport = "Grain" } -- Wildreis, Northamerica: Getreide ohne Feld
-- Steine für Werkzeuge. Jade ist zäh und bricht kaum: lange zu schleifen, hält dafür am längsten von allen Steinen
rttr:AddWare{ name = "Jade", title = "Jade", kind = {"Toolstone"}, look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "JadeWedge", title = "Jade Wedge", kind = {"Cleaver", "Shovel", "Knife", "Hammer"}, look = "Stones", transport = "PickAxe" }
rttr:AddWare{ name = "JadeAxe", title = "Jade Axe", kind = "Axe", look = "Axe", transport = "Axe" }
rttr:AddWare{ name = "Soapstone", title = "Soapstone", look = "Stones", transport = "Stones" } -- Speckstein: weich und hält Hitze aus
rttr:AddWare{ name = "SoapstoneMold", title = "Soapstone Mold", kind = "Mold", look = "Wine", transport = "Wine" } -- Gussform, hält doppelt so lange wie die ClayMold
-- Salz. Gepökeltes Fleisch braucht weder Wasser noch Feuerholz
rttr:AddWare{ name = "Salt", title = "Salt", look = "Flour", transport = "Flour" }
rttr:AddWare{ name = "SaltedMeat", title = "Salted Meat", kind = "Food", look = "Meat", transport = "Meat" }
-- Metalle
rttr:AddWare{ name = "NativeCopper", title = "Native Copper", look = "Gold", transport = "Gold" } -- gediegenes Kupfer: Die Copperworks hämmert es kalt, ohne Coal
rttr:AddWare{ name = "SilverOre", title = "Silver Ore", kind = "PreciousMetal", look = "Gold", transport = "Gold" } -- 2 davon zählen in der Mint wie 1 Gold
-- Farben: vorerst ohne Abnehmer (Nutzer 2026-12-24). Sind 16 auf Lager, holt niemand mehr welche
rttr:AddWare{ name = "Ochre", title = "Ochre", kind = "Pigment", look = "IronOre", transport = "IronOre" }
rttr:AddWare{ name = "MurexPurple", title = "Murex Purple", kind = "Pigment", look = "Wine", transport = "Wine" }
rttr:AddWare{ name = "Cochineal", title = "Cochineal", kind = "Pigment", look = "Grapes", transport = "Grain" }
rttr:AddWare{ name = "NopalSeed", title = "Nopal Seed", kind = "Seed", properties = { "compostable" }, look = "Grapes", transport = "Grain" }
-- Gips und Beton: Beide Betone zählen als Steine. Aus 2 Cobblestones werden 3 Concrete oder 4 RomanConcrete
rttr:AddWare{ name = "Gypsum", title = "Gypsum", look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "Plaster", title = "Plaster", kind = "Binder", look = "Flour", transport = "Flour" } -- gebrannter Gips. Binder: Bindemittel im Beton
rttr:AddWare{ name = "VolcanicAsh", title = "Volcanic Ash", look = "Coal", transport = "Coal" }
rttr:AddWare{ name = "Concrete", title = "Concrete", kind = { "Stones", "BasicBuildingMaterial" }, look = "Stones", transport = "Stones" }
rttr:AddWare{ name = "RomanConcrete", title = "Roman Concrete", kind = { "Stones", "BasicBuildingMaterial" }, look = "Stones", transport = "Stones" }

-------------------------------------------------------------------------------
-- Weitere Nutztiere (2027-01-01). climate: wo sie gedeihen. HideAnimal, PeltAnimal: geben beim Schlachten Haut oder Fell
-------------------------------------------------------------------------------
-- Rinder (CowFarm)
rttr:AddWare{ name = "BeefCattle", title = "Beef Cattle", kind = { "Animal", "HideAnimal" }, climate = { temperature = {60, 100}, humidity = {50, 100} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Fleischrind der Tropen, vom Banteng (Balirind) oder Gaur (Gayal)
rttr:AddWare{ name = "Zebu", title = "Zebu", kind = { "Animal", "HideAnimal" }, climate = { temperature = {60, 100}, humidity = {10, 70} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Buckelrind, vom Indischen Auerochsen: frisst wenig, verträgt Hitze und Dürre
rttr:AddWare{ name = "Buffalo", title = "Buffalo", kind = { "Animal", "HideAnimal" }, climate = { temperature = {60, 100}, humidity = {60, 100} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Wasserbüffel: fette Milch, braucht Wasser
rttr:AddWare{ name = "Yak", title = "Yak", kind = { "Animal", "HideAnimal" }, climate = { temperature = {0, 30}, height = {40, 100} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Hochland und Kälte: fette Milch, etwas Wolle
-- Packtiere (PackAnimalFarm)
rttr:AddWare{ name = "Horse", title = "Horse", kind = { "Animal", "HideAnimal" }, climate = { temperature = {10, 60}, humidity = {15, 65} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- schnell, zieht auch Wagen
rttr:AddWare{ name = "Dromedary", title = "Dromedary", kind = { "Animal", "HideAnimal" }, climate = { temperature = {65, 100}, humidity = {0, 35} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- Wüste: trägt viel, frisst unterwegs wenig
rttr:AddWare{ name = "BactrianCamel", title = "Bactrian Camel", kind = { "Animal", "HideAnimal" }, climate = { temperature = {5, 60}, humidity = {0, 40} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- kalte Steppe
rttr:AddWare{ name = "Ox", title = "Ox", kind = { "Animal", "HideAnimal" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- angelerntes Zugtier aus jeder Rinderart (CowFarm, Technologie ox_carts)
rttr:AddWare{ name = "Wagon", title = "Wagon", look = "Boards", transport = "Water", volume = 2 } -- Verbrauchsgut der Zugtiere (transport.lua), aus dem WoodWorkshop
rttr:AddWare{ name = "Reindeer", title = "Reindeer", kind = { "Animal", "PeltAnimal" }, climate = { temperature = {0, 30} }, grazes = { "GrasslandDeposit", "LichenDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- frisst im Winter Flechten unter dem Schnee
-- Wolle (SheepFarm)
rttr:AddWare{ name = "Alpaca", title = "Alpaca", kind = { "Animal", "PeltAnimal" }, climate = { temperature = {0, 40}, humidity = {20, 80} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham", volume = 2, walks = true } -- vom Vikunja
-- Kleintiere (PoultryFarm, SmallAnimalFarm, Dovecote)
rttr:AddWare{ name = "Goose", title = "Goose", kind = "Animal", climate = { temperature = {10, 60}, humidity = {45, 100} }, grazes = { "GrasslandDeposit" }, look = "Ham", transport = "Ham" } -- von der Graugans oder der Schwanengans: viele Federn, frisst Gras
rttr:AddWare{ name = "Rabbit", title = "Rabbit", kind = "Animal", climate = { temperature = {30, 75}, humidity = {15, 65} }, look = "Ham", transport = "Ham" } -- Hauskaninchen
rttr:AddWare{ name = "Pigeon", title = "Pigeon", kind = "Animal", climate = { temperature = {30, 95}, humidity = {0, 70} }, look = "Ham", transport = "Ham" } -- Haustaube, von der Felsentaube. Später auch Nachrichten für Armeen (Nutzer 2027-01-01)
-- Helfer (Kennel): Werkzeuge mit langer Haltbarkeit (tools.lua), niemand schlachtet sie
rttr:AddWare{ name = "Dog", title = "Dog", kind = "HelperAnimal", look = "Ham", transport = "Ham", walks = true } -- vom Wolf: hilft Jägern und Hirten
rttr:AddWare{ name = "Cat", title = "Cat", kind = "HelperAnimal", look = "Ham", transport = "Ham" } -- von der Falbkatze: hält Mäuse vom Getreide fern

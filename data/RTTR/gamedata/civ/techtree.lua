-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

--[[
Technologiebaum des Zivilisationsmodus.

Felder von rttr:AddTechnology{...}:
  name        eindeutiger Bezeichner (wird in Spielständen gespeichert, NICHT nachträglich umbenennen)
  title       Anzeigename
  description Beschreibung
  era         Zeitalter 0..6 (0 Jungsteinzeit, 1 Antike, 2 Klassik, 3 Mittelalter, 4 Frühe Neuzeit,
              5 Industriezeitalter, 6 Moderne)
  requires    Liste von Voraussetzungen (Bezeichner). Müssen WEITER OBEN definiert sein. Eine Liste in der Liste heißt
              "mindestens eine davon": requires = { "storage", { "milling", "animal_husbandry" } } verlangt
              Vorratshaltung und dazu Mahlen und Backen oder Viehzucht.
  knowledge   Kosten in Wissenspunkten, z.B. { LWP = 4, IWP = 2 } (LWP Landwirtschaft, IWP Industrie, MWP Militär). Standardwert+Wissensmedienzusatz
              Werden erst beim Abschluss abgebucht. Die WP der Gebäude stehen in workshops.lua (knowledge).
  cost        Warenkosten, z.B. { Boards = 4, Stones = 2 }. Jeder Eintrag ist ein Tag wie bei den Baukosten: Jede
              Ware mit dem Tag zählt, auch gemischt. { Stones = 4 } nimmt z.B. 3 Cobblestones und 1 LoamBrick, immer
              eine der Ware, von der im Lager gerade am meisten liegt. Der Name einer Ware ist auch ein Tag:
              { Cobblestones = 2 } nimmt nur Cobblestones. Mehrere Tags zusammen (die Ware hat alle) in der langen
              Schreibweise: cost = { { tags = { "Ore", "CopperOre" }, amount = 2 } }.
              Namen der eingebauten Waren:
              Beer IronTongs IronHammer IronAxe IronSaw IronPickAxe IronShovel IronCrucible RodAndLine IronScythe
              Water IronCleaver Rollingpin Bow Boat IronSword Iron Flour Fish Bread IronShield PineLog Boards
              Cobblestones Grain Coins Gold IronOre Coal Meat Ham Grapes Wine Skins Leather LeatherArmor
              (wares.lua benennt mit rttr:SetWare Wood, Stones, Sword, Shield, Armor und die Eisenwerkzeuge um)
  time        Mindestdauer in Sekunden ab Forschungsbeginn
  unlocks     { buildings = {...} } Bezeichner wie im Enum BuildingType:
              Barracks Guardhouse Watchtower Fortress LookoutTower Catapult Woodcutter Forester Quarry Fishery
              Hunter Well Sawmill Slaughterhouse Mill Bakery Ironsmelter Metalworks Armory Mint Shipyard Brewery
              Storehouse Farm PigFarm Charburner GoldMine IronMine CoalMine GraniteMine
              HarborBuilding Vineyard Winery Temple Skinner Tannery LeatherWorks
              Einzelne Produkte schaltet technology in outputs frei (workshops.lua), z. B. den Handcart im WoodWorkshop
  exclusive   true: nur der Spieler, der sie zuerst erforscht, bekommt sie (Kulturen, Wunder)
  addon       Technologie existiert nur, wenn dieses Addon aktiv ist (z.B. "WINE", "LEATHER", "CHARBURNER")
  aiPriority  höher = die KI forscht sie früher

Alles, was hier von einer Technologie freigeschaltet wird, ist zu Spielbeginn gesperrt.

Balancing-Hinweis: Forschung bezahlt nur mit Waren, die frei im Lager liegen. Zwischenprodukte wie Getreide, Eisen
oder Münzen werden meist direkt an verarbeitende Gebäude geliefert und liegen selten im Lager - solche Kosten
werden nur langsam bezahlt. Gleiches gilt für Holz (geht direkt ins Sägewerk). Getreide kostet deshalb nur "Mahlen und Backen"
(bevor es Abnehmer gibt); sonst werden v. a. Bretter, Steine, Fisch und Wasser verlangt.
Ohne Forschung verfügbar (Grundwirtschaft): Holzfäller, Förster, Steinbruch, Sägewerk, Fischer, Jäger,
Brunnen, Baracke, Wachstube, Spähturm.

WP-Hinweis: Wissenspunkte werden nicht verbraucht, sondern "belegt". Um alle Technologien zu haben, braucht ein Spieler
mindestens so viele Gesamt-WP wie die Summe aller WP-Kosten (Stand 2026-12-26: LWP 135, IWP 214, MWP 118 mit allen
Addons). 
]]

-------------------------------------------------------------------------------
-- 0: Jungsteinzeit
-------------------------------------------------------------------------------

rttr:AddTechnology{
    name = "storage",
    title = "Storage",
    description = "Surplus is no longer kept only in the headquarters but in storehouses of its own. That shortens the "
        .. "ways in remote areas.",
    era = 0,
    knowledge = { LWP = 6, IWP = 6, MWP = 6 },
    time = 30,
    unlocks = { buildings = { "Storehouse" } },
    aiPriority = 100,
}

-- Vorbild: Bei der Gletschermumie "Ötzi" (um 3300 v. Chr.) lagen Reste eines Tragegestells aus Holz.
rttr:AddTechnology{
    name = "carrying_frames",
    title = "Carrying Frames",
    description = "The Wood Workshop makes carrying frames. With a wooden frame on the back, a person carries more than "
        .. "with a basket.",
    era = 0,
    requires = { "storage" },
    knowledge = { IWP = 5 },
    time = 60,
    aiPriority = 95,
}

-- Räder: die ältesten Belege in Mitteleuropa stammen aus der Jungsteinzeit (um 3500 v. Chr., Topf von Bronocice).
-- Die Schubkarre mit einem Rad kam in Europa erst im Mittelalter
rttr:AddTechnology{
    name = "handcarts",
    title = "Handcarts",
    description = "Two wheels carry what is too heavy for one person. The Wood Workshop makes handcarts.",
    era = 0,
    requires = { "carrying_frames" },
    knowledge = { IWP = 8 },
    time = 60,
    aiPriority = 90,
}

rttr:AddTechnology{
    name = "agriculture",
    title = "Agriculture",
    description = "Instead of only hunting and gathering, people sow grain and harvest it. The basis for bread, beer "
        .. "and livestock.",
    era = 0,
    knowledge = { LWP = 2 },
    time = 60,
    -- schaltet in der GrainFarm die Gruppe Wheat frei (workshops.lua, technology)
    aiPriority = 90,
}

rttr:AddTechnology{
    name = "TinCollector",
    title = "Tin",
    description = "The Ore Collector also collects tin ore.",
    era = 0,
    knowledge = { IWP = 5 },
    time = 60,
    -- schaltet im OreCollector das Zinn frei (workshops.lua, technology)
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "PeatCollector",
    title = "Peat",
    description = "The Digging Pit also digs peat, which burns like coal.",
    era = 0,
    knowledge = { IWP = 5 },
    time = 60,
    -- schaltet im DiggingPit den Torf frei (workshops.lua, technology)
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "Well",
    title = "Well",
    description = "Wells bring up ground water. Bakeries, breweries and pig farms need it.",
    era = 0,
    requires = { "agriculture" },  
    knowledge = { LWP = 4 }, 
    --cost = { Rope = 1 },
    time = 60,
    unlocks = { buildings = { "Well" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "milling",
    title = "Milling and Baking",
    description = "Grain is ground to flour and baked to bread with water. Bread feeds the miners.",
    era = 0,
    requires = { "agriculture" },
    knowledge = { LWP = 6 },
    time = 1,
    unlocks = { buildings = { "Mill", "Bakery" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "animal_husbandry",
    title = "Animal Husbandry",
    description = "Pigs are fattened with grain and water and turned into meat in the slaughterhouse.",
    era = 0,
    requires = { "agriculture" },  
    knowledge = { LWP = 6 },
    time = 1,
    unlocks = { buildings = { "PigFarm", "Slaughterhouse" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "Sawmill",
    title = "Sawmill",
    description = "The Sawmill cuts logs into boards.",
    era = 0,
    knowledge = { IWP = 6 },
    time = 1,
    unlocks = { buildings = { "Sawmill" } },
    aiPriority = 60,
}

rttr:AddTechnology{
    name = "charcoal",
    title = "Charcoal Burning",
    description = "Wood is slowly charred to charcoal in kilns.",
    era = 0,
    knowledge = { IWP = 6 },
    -- cost = { Wood = 4 },
    time = 120,
    unlocks = { buildings = { "Charburner" } },
    addon = "CHARBURNER",
    aiPriority = 70,
}

rttr:AddTechnology{
    name = "stone_walls",
    title = "Stone Walls",
    description = "Stone walls protect from enemies and make the village easier to defend.",
    era = 0,
    knowledge = { MWP = 8 },
    time = 60,
    unlocks = { buildings = { "Guardhouse"} },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "PapyrusFarm",
    title = "Papyrus",
    description = "The Fiber Farm also grows papyrus.",
    era = 0,
    requires = { "agriculture" },
    knowledge = { LWP = 7 },
    time = 60,
    -- schaltet in der FiberFarm den Papyrus frei (workshops.lua, technology)
    aiPriority = 60,
}

rttr:AddTechnology{
    name = "Brickworks",
    title = "Brickworks",
    description = "The Brickworks fires bricks from loam and coal.",
    era = 0,
    requires = { {"charcoal", "PeatCollector"} },
    knowledge = { IWP = 6 },
    time = 60,
    unlocks = { buildings = { "Brickworks" } },
    aiPriority = 70,
}

rttr:AddTechnology{
    name = "BronzeAge",
    title = "Bronze Age",
    description = "The Bronze Smelter makes bronze from copper ore and tin ore.",
    era = 0,
    knowledge = { IWP = 8 }, 
    requires = { "TinCollector" },
    -- cost = { ... },
    time = 120,
    unlocks = { buildings = { "BronzeSmelter" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "BronzeArmory",
    title = "Bronze Armory",
    description = "The Bronze Armory makes weapons and shields of bronze.",
    era = 0,
    knowledge = { IWP = 4, MWP = 4 }, 
    requires = { "BronzeAge" },
    -- cost = { ... },
    time = 120,
    unlocks = { buildings = { "BronzeArmory" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "Bronzeworks",
    title = "Bronzeworks",
    description = "The Bronzeworks makes tools of bronze.",
    era = 0,
    knowledge = { IWP = 7 }, 
    requires = { "BronzeAge" },
    -- cost = { ... },
    time = 120,
    unlocks = { buildings = { "Bronzeworks" } },
    aiPriority = 80,
}


-------------------------------------------------------------------------------
-- 1: Antike
-------------------------------------------------------------------------------

rttr:AddTechnology{
    name = "UndergroundMining",
    title = "Underground Mining",
    description = "Tunnels are driven into the mountains to mine coal, ores and stone. Miners need food.",
    era = 1,
    requires = { { "milling", "animal_husbandry" }, "storage", "BronzeAge" },
    knowledge = { IWP = 15 },
    time = 60,
    unlocks = { buildings = { "Mine" } }, -- eine Mine für alle Erze
    aiPriority = 90,
}

rttr:AddTechnology{
    name = "metallurgy",
    title = "Iron Smelting",
    description = "The iron smelter makes iron from ore and coal.",
    era = 1,
    requires = { "UndergroundMining" },
    knowledge = { IWP = 12+2 },
    cost = {},
    time = 120,
    unlocks = { buildings = { "Ironsmelter" } },
    aiPriority = 90,
}
rttr:AddTechnology{
    name = "toolmaking",
    title = "Toolmaking",
    description = "The Metalworks makes axes, saws, hammers and other tools.",
    era = 1,
    requires = { "metallurgy", "Bronzeworks", "Sawmill" },
    knowledge = { IWP = 12+2 },
    cost = {},
    time = 60,
    unlocks = { buildings = { "Metalworks" } },
    aiPriority = 90,
}

rttr:AddTechnology{
    name = "brewing",
    title = "Brewing",
    description = "Beer is brewed from grain and water. Without beer no soldiers can be recruited.",
    era = 1,
    requires = { "agriculture" },
    knowledge = { LWP = 12+2 },
    time = 60,
    unlocks = { buildings = { "Brewery" } },
    aiPriority = 90,
}

rttr:AddTechnology{
    name = "weaponsmithing",
    title = "Weaponsmithing",
    description = "Smiths make swords and shields for new soldiers from iron and coal.",
    era = 1,
    requires = { "metallurgy", "BronzeArmory"},
    knowledge = { IWP = 8+1, MWP = 8+1 },
    cost = {},
    time = 60,
    unlocks = { buildings = { "Armory" } },
    aiPriority = 91,
}

rttr:AddTechnology{
    name = "wooden_press",
    title = "Wooden Press",
    description = "A heavy beam presses strips of papyrus into sheets. The Wood Workshop makes wooden presses.",
    era = 1,
    requires = { "PapyrusFarm" },
    knowledge = { IWP = 6 },
    time = 60,
    -- Schaltet das Produkt WoodenPress der WoodWorkshop frei (workshops.lua, outputs, technology)
    aiPriority = 40,
}

rttr:AddTechnology{
    name = "currency",
    title = "Coinage",
    description = "Gold is mined and minted to coins. Coins spur soldiers on to train.",
    era = 1,
    requires = { "UndergroundMining" },
    knowledge = { IWP = 15+2 },
    cost = { },
    time = 90,
    unlocks = { buildings = { "Mint" } },
    aiPriority = 80,
}

rttr:AddTechnology{
    name = "viticulture",
    title = "Viticulture",
    description = "Vines are planted on sunny slopes, and the vintner makes wine from the grapes.",
    era = 1,
    requires = { "agriculture" },
    knowledge = { LWP = 12+2 },
    time = 30,
    unlocks = { buildings = { "Vineyard", "Winery" } },
    addon = "WINE",
    aiPriority = 30,
}

-- Packtiere: Die PackAnimalFarm fängt Wildesel, Wildpferde oder Kamele (world/mapgen.lua) oder beginnt mit 2 Tieren aus dem
-- Lager. Lamas und Rentiere züchtet sie auch ohne diese Technologie, ebenso Stuten und Kamele für Milch
rttr:AddTechnology{
    name = "pack_animals",
    title = "Pack Animals",
    description = "Wild asses, horses and camels are caught and bred on the Pack Animal Farm. A person who leads a donkey carries three times as "
        .. "much. Horses are faster, camels and dromedaries carry even more. They eat grass or grain.",
    era = 1,
    requires = { "animal_husbandry" },
    knowledge = { LWP = 12+2 },
    time = 60,
    -- schaltet in der PackAnimalFarm Esel, Pferde und Kamele frei (workshops.lua, technology)
    aiPriority = 50,
}

-- Ochsenkarren: die ältesten sicher datierten Wagen stammen aus der Zeit um 3500 v. Chr. Rinder zogen Lasten schon früher
rttr:AddTechnology{
    name = "ox_carts",
    title = "Ox Carts",
    description = "Cattle Farms train oxen, and the Wood Workshop makes wagons for them. An ox with a wagon is slow, but "
        .. "carries six times as much as a person. Donkeys and horses can pull wagons too.",
    era = 1,
    requires = { "animal_husbandry", "handcarts" },
    knowledge = { IWP = 10, LWP = 6 },
    time = 60,
    -- schaltet in der CowFarm den Ox und im WoodWorkshop den Wagon frei (workshops.lua, technology)
    aiPriority = 50,
}

rttr:AddTechnology{
    name = "tanning",
    title = "Tanning",
    description = "Hides are tanned and made into leather and armor.",
    era = 1,
    requires = { "animal_husbandry" },
    knowledge = { LWP = 8+1, IWP = 8+1 },
    cost = { },
    time = 60,
    unlocks = { buildings = { "Tannery", "LeatherWorks" } },
    addon = "LEATHER",
    aiPriority = 70,
}

rttr:AddTechnology{
    name = "lookout",
    title = "Lookout",
    description = "Scouts on a lookout tower spot enemies early.",
    era = 1,
    requires = { "stone_walls" },
    knowledge = { MWP = 12+2 },
    time = 60,
    unlocks = { buildings = { "LookoutTower" } },
    aiPriority = 89,
}

rttr:AddTechnology{
    name = "libraries",
    title = "Libraries",
    description = "Knowledge media are collected and cared for in houses of their own. There they count fully instead "
        .. "of only half.",
    era = 1,
    knowledge = { LWP = 10, IWP = 10, MWP = 10 },      
    -- cost = { ... },
    time = 120,
    unlocks = { buildings = { "Library" } },
}


-------------------------------------------------------------------------------
-- 2: Klassik
-------------------------------------------------------------------------------

rttr:AddTechnology{
    name = "fortification",
    title = "Fortification",
    description = "Watchtowers of stone secure the borders and house more soldiers.",
    era = 2,
    requires = { "metallurgy", "lookout" },
    knowledge = { MWP = 12+4 },
    cost = { Stones = 4 }, -- jede Ware mit dem Tag Stones (Cobblestones, LoamBrick)
    time = 120,
    unlocks = { buildings = { "Watchtower" } },
    aiPriority = 91,
}

rttr:AddTechnology{
    name = "iron_plough",
    title = "Iron Plough",
    description = "An iron ploughshare turns heavy soil. The Metalworks makes iron ploughs for the farms.",
    era = 2,
    requires = { "agriculture", "toolmaking" },
    knowledge = { LWP = 12+4 },
    time = 60,
    -- Schaltet das Produkt IronPlough der Metalworks frei (workshops.lua, outputs, technology)
    aiPriority = 60,
}

rttr:AddTechnology{
    name = "shipbuilding",
    title = "Shipbuilding",
    description = "Shipyards build boats for waterways and later seagoing ships.",
    era = 2,
    requires = { "toolmaking" },
    knowledge = { IWP = 16+4 },
    cost = { Boards = 4 },
    time = 60,
    unlocks = { buildings = { "Shipyard" } },
    aiPriority = 40,
}

rttr:AddTechnology{
    name = "navigation",
    title = "Seafaring",
    description = "Harbors allow expeditions across the sea, trade overseas and attacks from the sea.",
    era = 2,
    requires = { "shipbuilding" },
    knowledge = { LWP = 8+2, IWP = 8+2, MWP = 8+2 },
    cost = {},
    time = 120,
    unlocks = { buildings = { "HarborBuilding" } },
    aiPriority = 40,
}

rttr:AddTechnology{
    name = "siege_engines",
    title = "Siege Engines",
    description = "Catapults hurl stones at enemy military buildings.",
    era = 2,
    requires = { "fortification" },
    knowledge = { MWP = 30+4 },
    cost = { Cobblestones = 1 },
    time = 160,
    unlocks = { buildings = { "Catapult" } },
    aiPriority = 20,
}

rttr:AddTechnology{
    name = "temple_cult",
    title = "Temple Cult",
    description = "Temples receive offerings of wine, meat and bread and bring forth gold in return.",
    era = 2,
    requires = { "viticulture" },
    knowledge = { LWP = 5+2, IWP = 10+2 },
    cost = {},
    time = 160,
    unlocks = { buildings = { "Temple" } },
    addon = "WINE",
    aiPriority = 30,
}

-------------------------------------------------------------------------------
-- 3: Mittelalter
-------------------------------------------------------------------------------

rttr:AddTechnology{
    name = "castles",
    title = "Castle Building",
    description = "Mighty castles control a large area and have room for a whole garrison.",
    era = 3,
    requires = { "fortification", "currency" },
    knowledge = { MWP = 20+6 },
    time = 240,
    unlocks = { buildings = { "Fortress" } },
    aiPriority = 90,
}

-------------------------------------------------------------------------------
-- Wissensmedien (Knotenschnurbündel, Wachstafel, Pergament) und Kalkbrennen
-------------------------------------------------------------------------------

rttr:AddTechnology{
    name = "knotted_records",
    title = "Knotted Records",
    description = "The Cordage Shop ties knowledge into bundles of knotted cords.",
    era = 0,
    requires = { "storage" },
    knowledge = { LWP = 3, IWP = 3 },
    time = 60,
    aiPriority = 60,
}

rttr:AddTechnology{
    name = "lime_burning",
    title = "Lime Burning",
    description = "The Lime Kiln burns limestone and shells to quicklime and gypsum to plaster. The Concrete Works mixes them "
        .. "with stones and water to concrete.",
    era = 0,
    knowledge = { IWP = 5 },
    time = 60,
    unlocks = { buildings = { "LimeKiln", "ConcreteWorks" } },
    aiPriority = 50,
}

rttr:AddTechnology{
    name = "wax_tablets",
    title = "Wax Tablets",
    description = "The Bone Carver makes writing tablets of wood and beeswax.",
    era = 1,
    knowledge = { LWP = 5, IWP = 5 },
    time = 60,
    aiPriority = 40,
}

rttr:AddTechnology{
    name = "parchment",
    title = "Parchment",
    description = "The Tannery turns skins and quicklime into parchment.",
    era = 2,
    requires = { "tanning", "lime_burning" },
    knowledge = { LWP = 8, IWP = 8 },
    time = 60,
    addon = "LEATHER",
    aiPriority = 40,
}

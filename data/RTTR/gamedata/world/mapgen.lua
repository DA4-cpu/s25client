-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- =====================================================================================================================
-- Kartengenerator: Klima, Zonen und Ressourcenverteilung ("Welt")
-- =====================================================================================================================
--
-- Diese Datei steuert, was der Zufallskarten-Generator wo auf die Karte setzt. Sie gilt nur für erzeugte Karten.
--
-- Begriffe
-- --------
-- Jeder Knoten der Karte hat drei Klimawerte, jeweils 0 bis 100:
--   temperature  0 = am kältesten, 100 = am heißesten
--   humidity     0 = am trockensten, 100 = am feuchtesten
--   height       0 = Meereshöhe, 100 = höchster Punkt der Karte
-- Bereiche schreibt man als {von, bis}, z. B. temperature = {60, 100}. Fehlt ein Bereich, gilt er ganz (0 bis 100).
--
-- Außerdem gehört jeder Knoten zu genau einer Zone (rttr:AddMapZone). Jede Zone kommt auf jeder Karte genau einmal als
-- großes zusammenhängendes Gebiet vor. Die Zonen bestimmen nur, welche Pflanzen und Tiere bei der Erzeugung der Karte
-- wo wachsen und leben. Reale Geographie spielt keine Rolle.
--
-- Mögliche Terrain-Angaben (terrain = { ... }, mehrere möglich, es reicht, wenn eine passt):
--   "land"         Land (kein Wasser, kein Gebirge)
--   "mountain"     Gebirge
--   "freshwater"   im Süßwasser (Seen und Flüsse)
--   "saltwater"    im Salzwasser (Meer)
--   "river"        in einem Fluss
--   "shore_fresh"  am Ufer von Süßwasser (Land- oder Gebirgsknoten, der das Wasser berührt)
--   "shore_salt"   am Ufer von Salzwasser (Küste)
--   "shore_river"  am Flussufer
--   "near_fresh"   in der Nähe von Süßwasser (Abstand siehe nearWaterDistance, schließt das Ufer ein)
--   "near_salt"    in der Nähe von Salzwasser
--   "near_river"   in der Nähe eines Flusses
-- Ob ein Gewässer Süß- oder Salzwasser ist, hängt von seiner Größe ab (lakeMaxSize). Flüsse sind immer Süßwasser.
--
-- Vorhandene Baumarten (für trees): Pine (Kiefer), Birch (Birke), Oak (Eiche), Palm1 (Palme 1), Palm2 (Palme 2),
--   Pineapple (Ananas), Cypress (Zypresse), Cherry (Kirschbaum), Fir (Tanne) und die neuen Baumarten aus
--   civ/mapobjects.lua (rttr:AddTree, z.B. Linden). Die neuen gibt es nur im Zivilisationsmodus; ohne seine Daten
--   wachsen an ihrer Stelle die anderen Arten des Pakets (unbekannte Namen stehen mit einer Meldung im Log).
-- Vorhandene Tierarten (für animals): Rabbit (Hase), Fox (Fuchs), Stag (Hirsch), Deer (Reh), Duck (Ente, nur auf dem
--   Wasser), Sheep (Schaf)
-- Neue Pflanzen und Tiere (Mahagoni, Schimpanse ...) brauchen erst Grafiken und Code. Bis dahin stehen vorhandene
-- Arten an ihrer Stelle.

-- ---------------------------------------------------------------------------------------------------------------------
-- Allgemeine Einstellungen (Klima, Flüsse, Gebirge)
-- ---------------------------------------------------------------------------------------------------------------------
rttr:SetMapClimate{
	-- Um so viele Punkte sinkt die Temperatur am höchsten Punkt der Karte (gleichmäßig mit der Höhe). 0 = gar nicht
	heightCooling = 30,
	-- Streuung von Temperatur und Feuchtigkeit um den Mittelwert der Voreinstellung im Generatorfenster
	-- (Kalt 27,5 / Kühl 37,5 / Gemäßigt 50 / Warm 62,5 / Heiß 72,5; Feucht 72,5 / Gemäßigt 50 / Trocken 27,5).
	-- 68 % der Karte liegen innerhalb Mittelwert +- Streuung, 95 % innerhalb +- doppelter Streuung.
	temperatureSpread = 33,
	humiditySpread = 33,
	-- Abstand in Knoten für "near_fresh", "near_salt" und "near_river" (Gelände in den Ressourcenregeln). Die höhere
	-- Feuchtigkeit an Seen und Flüssen (waterHumidity) hängt nicht davon ab
	nearWaterDistance = 1,
	-- Gewässer bis zu dieser Größe (Anzahl Knoten, unabhängig von der Kartengröße) sind Seen (Süßwasser, ohne Strand),
	-- größere sind Meer (Salzwasser, mit Sandstrand)
	lakeMaxSize = 500,
	-- So viele Punkte steigt die Feuchtigkeit direkt an Seen und Flüssen (0 = keine Änderung). Mit dem Abstand nimmt das
	-- ab (waterHumidityFalloff) und reicht so weit, bis nichts mehr übrig ist. Nicht am Meer.
	waterHumidity = 75,
	-- Abnahme mit dem Abstand: alle waterHumidityStep Knoten um waterHumidityFalloff Punkte weniger (größer als 0, wenn
	-- waterHumidity gesetzt ist). Beispiele mit waterHumidity = 50: Falloff 10, Step 1 = 50, 40, 30, 20, 10, ab 5 Knoten
	-- nichts mehr; Falloff 10, Step 2 = 50, 50, 40, 40, 30, 30, 20, 20, 10, 10, ab 10 Knoten nichts mehr.
	waterHumidityFalloff = 8,
	waterHumidityStep = 1, 
	-- Flüsse entspringen nur ab dieser Höhe (Prozent des höchsten Punkts der Karte), meist also im Gebirge
	riverMinHeight = 25,
	-- Kürzere Flüsse werden nicht angelegt (Schritte entlang der Kanten, etwa Knoten)
	riverMinLength = 15,
	-- Weniger (oder mehr) Gebirge je Klima: Faktor für den Gebirgsanteil (Regler "Gebirge %"), gerechnet wie weights
	-- der Ressourcen (siehe dort). Nur Temperatur und Feuchtigkeit (die Höhe gibt es da noch nicht). Der Faktor nimmt nur dort
	-- Gebirge weg, das restliche Land bleibt wie es ist. Mit dem Gebirge gibt es dort auch weniger Bauflächen und Minen.
	-- Konzept: Im feuchten, warmen Gebiet sind Minenplätze selten, weil sie von der Vegetation verdeckt werden.
	mountainWeights = {
		{ temperature = {60, 100}, humidity = {60, 100}, factor = 0.5 }
	},
	-- Abstand in Knoten zwischen den kleinen Bauflächen im Gebirge (für Militärgebäude, wie im Online-Generator).
	-- 0 = keine
	mountainBuildSpacing = 8,
	-- Vorschaubilder (Zonen, Temperatur, Feuchtigkeit, Höhe) neben der erzeugten Karte speichern
	-- (Ordner der gespielten Karten, Datei "Random_Vorschau.bmp")
	previewImages = true
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Zonen
-- ---------------------------------------------------------------------------------------------------------------------
-- rttr:AddMapZone{
--   name = "Afrika",          -- Bezeichner (nur A-Z, 0-9 und _)
--   title = "Afrika",         -- Anzeigename
--   color = 0xC08040,         -- Farbe im Vorschaubild (0xRRGGBB)
--   packages = {              -- Pflanzen und Tiere je Klima. Das erste Paket, dessen Bereiche passen, gilt.
--     { name = "Regenwald", temperature = {65, 100}, humidity = {60, 100}, height = {0, 40},
--       trees = { Palm1 = 2, Palm2 = 1 },      -- Baumarten mit Gewicht (2 = doppelt so häufig wie 1)
--       animals = { Deer = 1, Fox = 1 } },     -- Tierarten mit Gewicht
--     ...
--   }
-- }
-- Passt an einem Ort kein Paket, wachsen dort keine Bäume und es leben dort keine Tiere. Deshalb sollte das letzte Paket
-- jeder Zone ohne Bereiche auskommen (gilt dann überall sonst).

-- Pakete nach Klima für Zonen, die noch keine eigenen haben
local function standardPakete()
	return {
		{ name = "heiss_feucht", temperature = {65, 100}, humidity = {55, 100},
		  trees = { Palm1 = 2, Palm2 = 2, Pineapple = 1 }, animals = { Deer = 1, Fox = 1, Duck = 1 } },
		{ name = "heiss_trocken", temperature = {65, 100}, humidity = {0, 54},
		  trees = { Palm2 = 1, Cypress = 2 }, animals = { Rabbit = 1, Fox = 1 } },
		{ name = "kalt", temperature = {0, 34},
		  trees = { Fir = 3, Pine = 2, Birch = 1 }, animals = { Stag = 2, Rabbit = 1, Fox = 1, Duck = 1 } },
		{ name = "gemaessigt",
		  trees = { Oak = 3, Birch = 2, Cherry = 1, Pine = 1, Linden = 1 },
		  animals = { Deer = 2, Stag = 1, Rabbit = 2, Fox = 1, Sheep = 1, Duck = 1 } }
	}
end

rttr:AddMapZone{
	name = "Northamerica",
	title = "Northamerica",
	color = 0x4060E0,
	packages = standardPakete()
}

rttr:AddMapZone{
	name = "Southamerica",
	title = "Southamerica",
	color = 0x40C060,
	packages = standardPakete()
}

rttr:AddMapZone{
	name = "Europa",
	title = "Europa",
	color = 0xE0E040,
	-- Beispiel aus dem Konzept (gemäßigt): Schwein, Rind, Wolf; Schilfrohr, Haselnuss, Apfelbaum.
	-- Bis es diese Arten gibt, stehen vorhandene Arten da.
	packages = {
		{ name = "gemaessigt", temperature = {35, 64},
		  trees = { Oak = 3, Birch = 2, Cherry = 2, Linden = 2 }, animals = { Sheep = 2, Stag = 1, Fox = 1, Duck = 1 } },
		{ name = "kalt", temperature = {0, 34},
		  trees = { Fir = 3, Pine = 2, Birch = 1 }, animals = { Stag = 2, Rabbit = 1, Fox = 1 } },
		{ name = "warm",
		  trees = { Cypress = 2, Cherry = 1, Oak = 1 }, animals = { Rabbit = 2, Fox = 1, Sheep = 1 } }
	}
}

rttr:AddMapZone{
	name = "Africa",
	title = "Africa",
	color = 0xE08030,
	-- Beispiel aus dem Konzept (heiß, feucht, nicht sehr hoch): Schimpanse, Leopard, Waldelefant; Mahagoni, Kola-Baum,
	-- Gummibaum. Bis es diese Arten gibt, stehen vorhandene Arten da.
	packages = {
		{ name = "regenwald", temperature = {65, 100}, humidity = {55, 100}, height = {0, 40},
		  trees = { Palm1 = 2, Palm2 = 2, Pineapple = 1 }, animals = { Deer = 2, Fox = 1, Duck = 1 } },
		{ name = "savanne", temperature = {50, 100}, humidity = {0, 54},
		  trees = { Palm2 = 1, Cypress = 1 }, animals = { Stag = 1, Deer = 1, Rabbit = 1 } },
		{ name = "rest",
		  trees = { Palm1 = 1, Cypress = 1, Oak = 1 }, animals = { Deer = 1, Rabbit = 1 } }
	}
}

rttr:AddMapZone{
	name = "Asia",
	title = "Asia",
	color = 0xC04040,
	packages = standardPakete()
}

rttr:AddMapZone{
	name = "Orient",
	title = "Orient",
	color = 0xC04040,
	packages = standardPakete()
}

rttr:AddMapZone{
	name = "Ozeanien",
	title = "Ozeanien",
	color = 0x40C0C0,
	packages = standardPakete()
}

rttr:AddMapZone{
	name = "Australia",
	title = "Australia",
	color = 0xA040C0,
	packages = standardPakete()
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Ressourcen
-- ---------------------------------------------------------------------------------------------------------------------
-- rttr:AddMapResource{
--   name = "Steinhaufen",        -- Bezeichner (nur A-Z, 0-9 und _)
--   object = "stones",           -- Was gesetzt wird, siehe unten
--   amount = 5,                  -- Prozent der passenden Knoten, die das Objekt bekommen
--                                -- oder ein Regler des Generatorfensters: "forest" (Wald %), "stonePiles"
--                                -- (Steinhaufen %), "coal", "iron", "gold", "granite" (Bodenschätze)
--   terrain = { "land" },        -- Wo (siehe oben), Pflicht
--   temperature = {0, 100},      -- Klima-Grenzen, optional
--   humidity = {0, 100},
--   height = {0, 100},
--   zones = { "Afrika" },        -- nur in diesen Zonen, optional (sonst überall)
--   cluster = 5,                 -- Klumpengröße in Knoten, 0 = verstreut
--   density = 80,                -- Prozent der Knoten innerhalb eines Klumpens, die belegt werden
--   weights = {                  -- Häufigkeit je Klima, optional (Regeln siehe "weights" unten)
--     { humidity = {60, 80}, factor = 0.8 }, { temperature = {20, 40}, factor = 0.6 }
--   },
--   hqDistance = {0, 20}         -- nur in diesem Abstand (Knoten) zum nächsten Hauptquartier, optional
-- }
--
-- weights: Jeder Eintrag nennt Klimawerte (temperature, humidity, height, einzeln oder zusammen) und einen Faktor.
--   1. Einträge, die dieselben Klimawerte nennen, bilden eine Gruppe: alle nur mit humidity, alle nur mit temperature,
--      alle nur mit height, alle mit temperature und humidity zusammen usw.
--   2. In jeder Gruppe gilt der erste passende Eintrag (von oben nach unten). Passt keiner, zählt die Gruppe 1.
--   3. Die Faktoren der Gruppen werden multipliziert. Das Ergebnis vervielfacht amount an diesem Knoten.
--   Die Grenzen gehören zu beiden Bereichen: 80 passt zu {60, 80} und zu {80, 100}, es gilt der obere Eintrag.
--   Jeder Eintrag ist eine eigene Tabelle { ... }. Mehrmals height in derselben Tabelle geht nicht (Lua behält nur
--   den letzten Wert).
--   Beispiel:
--     weights = {
--       { humidity = {80, 100}, factor = 1 }, { humidity = {60, 80}, factor = 0.8 }, { humidity = {0, 60}, factor = 0.4 },
--       { temperature = {20, 40}, factor = 0.6 },
--       { height = {60, 100}, factor = 0 },
--     }
--     Feuchtigkeit 70, Temperatur 30, Höhe 10: 0.8 x 0.6 = 0.48
--     Feuchtigkeit 90, Temperatur 50, Höhe 10: 1 (kein Temperatur-Eintrag passt, die Gruppe zählt 1)
--     Höhe 70: 0 (egal was Feuchtigkeit und Temperatur ergeben)
--   Faktor 0 heißt auch: Eine Plantage kann das Objekt dort nicht pflanzen (siehe Mögliche Objekte).
--
-- Mögliche Objekte:
--   "trees"        Bäume. Die Baumart kommt aus dem Paket der Zone (siehe oben).
--   "stones"       Steinhaufen (Granit an der Oberfläche, für den Steinbruch)
--   "animals"      Tiere. Die Art kommt aus dem Paket der Zone; Enten nur auf Wasser, die anderen nur an Land.
--   "decoration"   Büsche, Blumen, Pilze und kleine Steine ohne Funktion
--   "fish"         Fische (Wasser)
--   "groundwater"  Grundwasser für Brunnen
--   "coal", "iron", "gold", "granite"   Bodenschätze im Gebirge
--   Bezeichner aus civ/mapobjects.lua (rttr:AddMapObject), z.B. "LoamDeposit": Objekte des Zivilisationsmodus
--                  wie Lehmvorkommen. Ohne Zivilisationsmodus werden sie beim Laden der Karte weggelassen.
--                  Diese Regeln legen auch fest, wo eine Plantage das Objekt pflanzen kann: überall, wo die Regel
--                  passt (terrain, temperature, humidity, height, weights mit Faktor größer 0), aber ohne zones.
--   Erze aus civ/mapobjects.lua (rttr:AddOre), z.B. "Copper": Bodenschätze im Gebirge, sie teilen sich das Gebirge
--                  mit Kohle, Eisen, Gold und Granit nach ihren Mengen. Ohne Zivilisationsmodus werden sie beim Laden
--                  der Karte weggelassen.
--   Gäste aus civ/mapobjects.lua (rttr:AddMapObject mit guest = true), z.B. "ResinDeposit": nur mit host (siehe
--                  unten).
-- Die Regeln werden in dieser Reihenfolge abgearbeitet; ein Knoten bekommt höchstens ein Objekt (Bäume, Steine, Deko)
-- und höchstens einen Bodenschatz (Kohle, Eisen, Gold, Granit, Erze, Fische, Grundwasser).
--
-- Gäste auf Wirten (Zivilisationsmodus): Eine Regel mit host setzt den Gast (object) auf Wirte statt auf freie Knoten:
--   host = { "Pine", "Fir" }     -- Wirte: Baumarten (eingebaut oder rttr:AddTree) und Kartenobjekte (keine Gäste)
--   amount = 100                 -- Prozent der passenden Wirte, die den Gast bekommen (eine Zahl, kein Regler)
--   terrain                      -- optional (Standard: jedes Gelände)
--   temperature, humidity, height, weights   -- wie oben; Klima kennt das Spiel nur auf erzeugten Karten
--   zones, cluster, density, hqDistance gibt es hier nicht.
-- Nicht der Generator verteilt diese Gäste, sondern das Spiel: beim Start eines neuen Spiels auf jeder Karte (auch auf
-- Karten, die nicht erzeugt sind) und immer, wenn ein Wirt neu entsteht (ein Baum ist ausgewachsen, ein gepflanztes
-- Kartenobjekt ist gewachsen). Auf einem Wirt sitzt von jeder Art höchstens ein Gast. Fällt der Holzfäller den Baum oder
-- verschwindet das Kartenobjekt, ist der Gast weg. Mehrere Regeln für denselben Gast: Jede Regel würfelt für sich, ein
-- Wirt bekommt den Gast aber nur einmal.
-- Der Regler "Ressourcenmenge" im Generatorfenster vervielfacht alle Mengen (100 % = Werte aus dieser Datei).

rttr:AddMapResource{
	name = "Wald",
	object = "trees",
	amount = "forest",
	terrain = { "land", "mountain" },
	cluster = 13, 
	density = 85,
	-- In heißen, trockenen Gebieten weniger Wald. 
	weights = {{ humidity = {80, 100}, factor = 1 }, { humidity = {60, 80}, factor = 0.75}, { humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.25 }, { humidity = {0, 20}, factor = 0 }, 
		{ height = {60, 100}, factor = 0 }, { height = {40, 60}, factor = 0.5 }, { height = {0, 40}, factor = 1 }
	}
}

rttr:AddMapResource{
	name = "Steinhaufen",
	object = "stones",
	amount = "stonePiles",
	terrain = { "land", "mountain" },
	cluster = 3, 
	density = 90, 
	-- Im feuchten Gebiet sind Steine selten, weil sie von der Vegetation verdeckt werden (Konzept).
	weights = {
		{ humidity = {80, 100}, factor = 0 }, 
		{ humidity = {60, 80}, factor = 0.25}, 
		{ humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.75 },                           
		{ humidity = {0, 20}, factor = 1 }                            
	}
}

-- Lehm (Konzept): im feuchten, warmen Gebiet sehr häufig, an Flüssen und Seen auch. Abbau mit der Lehmgrube.
rttr:AddMapResource{
	name = "LoamDeposit",
	object = "LoamDeposit",
	amount = 7,
	terrain = { "land" },
	cluster = 5, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 1 }, 
		{ humidity = {60, 80}, factor = 0.75}, 
		{ humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.25 },                           
		{ humidity = {0, 20}, factor = 0 }                            
	}
}

rttr:AddMapResource{
	name = "LimeDeposit",
	object = "LimeDeposit",
	amount = 4,
	terrain = { "land", "mountain" },
	cluster = 2, 
	density = 90, 
	weights = {
		{ humidity = {80, 100}, factor = 0 }, 
		{ humidity = {60, 80}, factor = 0.25}, 
		{ humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.75 },                           
		{ humidity = {0, 20}, factor = 1 }                            
	}
}

rttr:AddMapResource{
	name = "PeatDeposit",
	object = "PeatDeposit",
	amount = 5,
	terrain = { "land" },
	cluster = 6, 
	density = 70,  
	weights = {
		{ humidity = {90, 100}, factor = 1 }, { humidity = {80, 90}, factor = 0.5 }, {humidity = {0, 80}, factor = 0}                          
                          
	}
}

rttr:AddMapResource{
	name = "ObsidianDeposit",
	object = "ObsidianDeposit",
	amount = 2,
	terrain = { "land", "mountain" },
	cluster = 8, 
	density = 90, 
	weights = {
		{ humidity = {80, 100}, factor = 0 }, 
		{ humidity = {60, 80}, factor = 0.25}, 
		{ humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.75 },                           
		{ humidity = {0, 20}, factor = 1 }                            
	}
}

rttr:AddMapResource{
	name = "Papyrusvorkommen",
	object = "PapyrusDeposit",
	amount = 50, 
	terrain = { "shore_fresh" },
	temperature = {50, 100},
	zones = { "Africa" },
	cluster = 1, 
	density = 100, 
	weights = {
		{ humidity = {67, 100}, factor = 1 }, 
		{ humidity = {33, 67}, factor = 0.5 },                           
		{ humidity = {0, 33}, factor = 0 }                            
	}
}

rttr:AddMapResource{
	name = "HempDeposit",
	object = "HempDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Asia" },
	cluster = 4, 
	density = 70, 
	weights = {
		{ humidity = {80, 100}, factor = 0.25 }, 		{ humidity = {60, 80}, factor = 0.5}, 		{ humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 1 },  	{ humidity = {0, 20}, factor = 0.75 },       
		{ temperature = {80, 100}, factor = 0.75 },  { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.75 },                          
		{ temperature = {20, 40}, factor = 0.5 },  { temperature = {0, 20}, factor = 0.25 },                          
	}
}

rttr:AddMapResource{
	name = "LinDeposit",
	object = "LinDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Europa" },
	cluster = 5, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.2 }, 		{ humidity = {60, 80}, factor = 0.6}, 		{ humidity = {40, 60}, factor = 1 },                           
		{ humidity = {20, 40}, factor = 0.6 },  	{ humidity = {0, 20}, factor = 0.2 },       
		{ temperature = {80, 100}, factor = 0.2 },  { temperature = {60, 80}, factor = 0.6 }, { temperature = {40, 60}, factor = 1 },                          
		{ temperature = {20, 40}, factor = 0.6 },  { temperature = {0, 20}, factor = 0.2 },                          
	}
}

rttr:AddMapResource{
	name = "OldWorldCottonDeposit",
	object = "OldWorldCottonDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 50},
	zones = { "Africa", "Asia", "Orient" },
	cluster = 5, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.66 }, 		{ humidity = {60, 80}, factor = 1}, 		{ humidity = {40, 60}, factor = 0.66 },                           
		{ humidity = {20, 40}, factor = 0.33 },  	{ humidity = {0, 20}, factor = 0 },       
		{ temperature = {80, 100}, factor = 0.66 },  { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.66 },                          
		{ temperature = {20, 40}, factor = 0.33 },  { temperature = {0, 20}, factor = 0 },                          
	}
}

rttr:AddMapResource{
	name = "NewWorldCottonDeposit",
	object = "NewWorldCottonDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 50},
	zones = { "Northamerica", "Southamerica" },
	cluster = 5, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.66 }, 		{ humidity = {60, 80}, factor = 1}, 		{ humidity = {40, 60}, factor = 0.66 },                           
		{ humidity = {20, 40}, factor = 0.33 },  	{ humidity = {0, 20}, factor = 0 },       
		{ temperature = {80, 100}, factor = 0.66 },  { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.66 },                          
		{ temperature = {20, 40}, factor = 0.33 },  { temperature = {0, 20}, factor = 0 },                          
	}
}

rttr:AddMapResource{
	name = "WheatDeposit",
	object = "WheatDeposit",
	amount = 4, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Orient" },
	cluster = 5, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.75 }, { humidity = {60, 80}, factor = 1}, { humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 }, { humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.75 }, { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.75 },                          
		{ temperature = {20, 40}, factor = 0.5 }, { temperature = {0, 20}, factor = 0.25 },                          
	}
}

rttr:AddMapResource{
	name = "CabbageDeposit",
	object = "CabbageDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Europa" },
	cluster = 3, 
	density = 90, 
	weights = {
		{ humidity = {80, 100}, factor = 0.75 }, { humidity = {60, 80}, factor = 1}, { humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 }, { humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.2 }, { temperature = {60, 80}, factor = 0.6 }, { temperature = {40, 60}, factor = 1 },                          
		{ temperature = {20, 40}, factor = 0.6 }, { temperature = {0, 20}, factor = 0.2 },                          
	}
}

rttr:AddMapResource{
	name = "WarrigalGreensDeposit",
	object = "WarrigalGreensDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Australia", "Ozeanien", "Asia" },
	cluster = 2, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 1 }, { humidity = {60, 80}, factor = 0.75}, { humidity = {40, 60}, factor = 0.5 },                           
		{ humidity = {20, 40}, factor = 0.25 }, { humidity = {0, 20}, factor = 0 },       
		{ temperature = {80, 100}, factor = 0.33 }, { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.66 },                          
		{ temperature = {20, 40}, factor = 0.33 }, { temperature = {0, 20}, factor = 0 },                          
	}
}

rttr:AddMapResource{
	name = "CornDeposit",
	object = "CornDeposit",
	amount = 4, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Northamerica" },
	cluster = 3, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.75 }, { humidity = {60, 80}, factor = 1}, { humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 }, { humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.67 }, { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.67 },                          
		{ temperature = {20, 40}, factor = 0.33 }, { temperature = {0, 20}, factor = 0 },                          
	}
}

rttr:AddMapResource{
	name = "TomatoDeposit",
	object = "TomatoDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {0, 90},
	zones = { "Southamerica" },
	cluster = 4, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.75 }, { humidity = {60, 80}, factor = 1}, { humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 }, { humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.67 }, { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.67 },                          
		{ temperature = {20, 40}, factor = 0.33 }, { temperature = {0, 20}, factor = 0 },                          
	}
}

rttr:AddMapResource{
	name = "PotatoDeposit",
	object = "PotatoDeposit",
	amount = 3, 
	terrain = { "land" },
	height = {20, 90},
	zones = { "Southamerica" },
	cluster = 4, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.25 }, { humidity = {60, 80}, factor = 1}, { humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 }, { humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.2 }, { temperature = {60, 80}, factor = 0.6 }, { temperature = {40, 60}, factor = 1 },                          
		{ temperature = {20, 40}, factor = 0.6 }, { temperature = {0, 20}, factor = 0.2 },                          
	}
}

rttr:AddMapResource{
	name = "KangarooGrassDeposit",
	object = "KangarooGrassDeposit",
	amount = 4, 
	terrain = { "land" },
	zones = { "Australia", "Africa", "Asia" },
	cluster = 4, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0 }, { humidity = {60, 80}, factor = 0.33}, { humidity = {40, 60}, factor = 0.66 },                           
		{ humidity = {20, 40}, factor = 1 }, { humidity = {0, 20}, factor = 0.66 },       
		{ temperature = {80, 100}, factor = 0 }, { temperature = {60, 80}, factor = 0 }, { temperature = {40, 60}, factor = 0.5 },                          
		{ temperature = {20, 40}, factor = 1 }, { temperature = {0, 20}, factor = 1 },  
		{ height = {80, 100}, factor = 0 }, { height = {60, 80}, factor = 0 }, {height = {40, 60}, factor = 0.5}, 
		{ height = {20, 40}, factor = 1}, {height = {0, 20}, factor = 1}
	}
}

rttr:AddMapResource{
	name = "CopperDeposit",
	object = "CopperDeposit",
	amount = 4, 
    terrain = { "land", "mountain" },
	cluster = 8, 
	density = 70, 
	weights = {
		{ humidity = {80, 100}, factor = 0.2 }, 
		{ humidity = {60, 80}, factor = 0.4}, 
		{ humidity = {40, 60}, factor = 0.6 },                           
		{ humidity = {20, 40}, factor = 0.8 },                           
		{ humidity = {0, 20}, factor = 1 }                            
	}
}

rttr:AddMapResource{
	name = "IronDeposit",
	object = "IronDeposit",
	amount = 0.5, 
    terrain = { "land", "mountain" },
	cluster = 0, 
	density = 70, 
	weights = {
		{ humidity = {80, 100}, factor = 1 }, 
		{ humidity = {60, 80}, factor = 0.8}, 
		{ humidity = {40, 60}, factor = 0.6 },                           
		{ humidity = {20, 40}, factor = 0.4 },                           
		{ humidity = {0, 20}, factor = 0.2 }                            
	}
}

rttr:AddMapResource{
	name = "TinDeposit",
	object = "TinDeposit",
	amount = 2, 
    terrain = { "land" },
	cluster = 6, 
	density = 90, 
	weights = {
		{ humidity = {80, 100}, factor = 0.2 }, 
		{ humidity = {60, 80}, factor = 0.4}, 
		{ humidity = {40, 60}, factor = 0.6 },                           
		{ humidity = {20, 40}, factor = 0.8 },                           
		{ humidity = {0, 20}, factor = 1 }                            
	}
}

rttr:AddMapResource{
	name = "AsphaltLake",
	object = "AsphaltLake",
	amount = 0.5, 
    terrain = { "land" },
	cluster = 16, 
	density = 100, 
	weights = {
		{ temperature = {80, 100}, factor = 1 }, 
		{ temperature = {60, 80}, factor = 0.75}, 
		{ temperature = {40, 60}, factor = 0.5 },                           
		{ temperature = {20, 40}, factor = 0.25 },                           
		{ temperature = {0, 20}, factor = 0 }                            
	}
}

rttr:AddMapResource{
	name = "ReedDeposit",
	object = "ReedDeposit",
	amount = 35, 
    terrain = { "shore_fresh" },
	cluster = 2, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 0.25 }, 		{ humidity = {60, 80}, factor = 1}, 		{ humidity = {40, 60}, factor = 0.75 },                           
		{ humidity = {20, 40}, factor = 0.5 },  	{ humidity = {0, 20}, factor = 0.25 },       
		{ temperature = {80, 100}, factor = 0.8 },  { temperature = {60, 80}, factor = 1 }, { temperature = {40, 60}, factor = 0.8 },                          
		{ temperature = {20, 40}, factor = 0.6 },  { temperature = {0, 20}, factor = 0.4 },                          
		{ height = {80, 100}, factor = 0 },  { height = {60, 80}, factor = 0 }, { height = {40, 60}, factor = 0.5 },                          
		{ height = {20, 40}, factor = 1 },  { height = {0, 20}, factor = 1 },                          
	}
}

rttr:AddMapResource{
	name = "SealColony",
	object = "SealColony",
	amount = 8, 
    terrain = { "shore_salt" },
	cluster = 6, 
	density = 80, 
	weights = {
		{ humidity = {80, 100}, factor = 1 }, 		{ humidity = {60, 80}, factor = 1}, 		{ humidity = {40, 60}, factor = 1 },                           
		{ humidity = {20, 40}, factor = 1 },  	{ humidity = {0, 20}, factor = 1 },       
		{ temperature = {80, 100}, factor = 0 },  { temperature = {60, 80}, factor = 0 }, { temperature = {40, 60}, factor = 0.33 },                          
		{ temperature = {20, 40}, factor = 0.66 },  { temperature = {0, 20}, factor = 1 },                          
		{ height = {80, 100}, factor = 0 },  { height = {60, 80}, factor = 0 }, { height = {40, 60}, factor = 0.5 },                          
		{ height = {20, 40}, factor = 1 },  { height = {0, 20}, factor = 1 },                          
	}
}

rttr:AddMapResource{	name = "Kupfer",	object = "Copper",	amount = 15, terrain = { "mountain" },	cluster = 8, 	density = 70, }

rttr:AddMapResource{	name = "Lime",	object = "Lime", 	amount = 10, 	terrain = { "mountain" },	cluster = 1, 	density = 60, }

rttr:AddMapResource{	name = "Tin",	object = "Tin", 	amount = 10, 	terrain = { "mountain" },	cluster = 8, 	density = 90, } -- Wie ist die Verteilung wenn ich bei allen Ressourcen 100 angebe?

rttr:AddMapResource{
	name = "Deko",
	object = "decoration",
	amount = 2,
	terrain = { "land" }
}

rttr:AddMapResource{
	name = "Landtiere",
	object = "animals",
	amount = 2,
	terrain = { "land" }
}

rttr:AddMapResource{
	name = "Wasservoegel",
	object = "animals",
	amount = 2,
	terrain = { "freshwater", "saltwater" }
}

rttr:AddMapResource{
	name = "Fische",
	object = "fish",
	amount = 100,
	terrain = { "freshwater", "saltwater", "river" }
}

rttr:AddMapResource{
	name = "Grundwasser",
	object = "groundwater",
	amount = 100,
	terrain = { "land", "shore_fresh", "shore_salt", "shore_river" }
}

-- Bodenschätze: Die Menge kommt aus den Reglern Kohle/Eisen/Gold/Granit im Generatorfenster.
-- Dass es im feuchten, warmen Gebiet weniger Minenplätze gibt, macht mountainWeights oben (weniger Gebirge dort).

rttr:AddMapResource{
	name = "Kohle",
	object = "coal",
	amount = "coal",
	terrain = { "mountain" },
	cluster = 9
}

rttr:AddMapResource{
	name = "Eisen",
	object = "iron",
	amount = "iron",
	terrain = { "mountain" },
	cluster = 9
}

rttr:AddMapResource{
	name = "Gold",
	object = "gold",
	amount = "gold",
	terrain = { "mountain" },
	cluster = 9
}

rttr:AddMapResource{
	name = "Granit",
	object = "granite",
	amount = "granite",
	terrain = { "mountain" },
	cluster = 9
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Gäste auf Wirten (Zivilisationsmodus, Gäste in civ/mapobjects.lua)
-- ---------------------------------------------------------------------------------------------------------------------
-- Harz an jeder Kiefer und Tanne (Fichte und Pinie gibt es nicht)
rttr:AddMapResource{ name = "Harz", object = "ResinDeposit", host = { "Pine", "Fir" }, amount = 20 }
-- Wilde Bienenstöcke in Laubbäumen, nur in warmem und nicht zu trockenem oder nassem Klima
rttr:AddMapResource{ name = "Wildbienen", object = "Beehive", host = { "Oak", "Linden", "Cherry" }, amount = 5,
	temperature = {40, 100}, humidity = {30, 80} }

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
--   civ/mapobjects.lua (rttr:AddTree, z.B. Linden). Die neuen gibt es nur im Zivilisationsmodus. Ohne ihn steht an ihrer
--   Stelle im Spiel eine der ersten neun Arten. Unbekannte Namen (Tippfehler) überspringt der Generator mit einer
--   Meldung im Log.
-- Vorhandene Tierarten (für animals): Rabbit (Hase), Fox (Fuchs), Stag (Hirsch), Deer (Reh), Duck (Ente, nur auf dem
--   Wasser), Sheep (Schaf) und die neuen Tierarten aus civ/mapobjects.lua (rttr:AddAnimal, z.B. Elephant). Für die neuen
--   gilt ohne Zivilisationsmodus dasselbe wie bei den Bäumen.
--
-- Regeln des Nutzers für Pflanzen und Tiere (2026-12-23)
-- ------------------------------------------------------
-- 1. Eine Art kommt nur in eine Zone, in der sie oder ihre wilde Stammform schon vor 12 000 Jahren lebte. Was Menschen
--    später dorthin gebracht haben, zählt nicht. Ausgestorbene Arten (Mammoth, Moa ...) sind erlaubt.
-- 2. Eine Zone muss nicht alles haben. Europa und Ozeanien haben zum Beispiel kein Getreide, Ozeanien und Australia kein
--    Tier, das man züchten kann. Solche Unterschiede sind gewollt.
-- 3. Ozeanien umfasst Neuguinea, Northamerica reicht bis Mittelamerika.
-- Die Zonen gelten nur für den Anfang: Eine Plantage pflanzt jede Pflanze überall, wo das Klima passt, sobald der Spieler ihr
-- Saatgut hat.

-- ---------------------------------------------------------------------------------------------------------------------
-- Allgemeine Einstellungen (Klima, Flüsse, Gebirge)
-- ---------------------------------------------------------------------------------------------------------------------
rttr:SetMapClimate{
	-- Um so viele Punkte sinkt die Temperatur am höchsten Punkt der Karte (gleichmäßig mit der Höhe). 0 = gar nicht
	heightCooling = 30,
	-- Streuung von Temperatur und Feuchtigkeit um den Mittelwert der Voreinstellung im Generatorfenster
	-- (Kalt 27,5 / Kühl 37,5 / Gemäßigt 50 / Warm 62,5 / Heiß 72,5; Feucht 72,5 / Gemäßigt 50 / Trocken 27,5).
	-- 68 % der Karte liegen innerhalb Mittelwert +- Streuung, 95 % innerhalb +- doppelter Streuung.
	temperatureSpread = 25,
	humiditySpread = 25,
	-- Abstand in Knoten für "near_fresh", "near_salt" und "near_river" (Gelände in den Ressourcenregeln). Die höhere
	-- Feuchtigkeit an Seen und Flüssen (waterHumidity) hängt nicht davon ab
	nearWaterDistance = 1,
	-- Gewässer bis zu dieser Größe (Anzahl Knoten, unabhängig von der Kartengröße) sind Seen (Süßwasser, ohne Strand),
	-- größere sind Meer (Salzwasser, mit Sandstrand)
	lakeMaxSize = 500,
	-- So viel Prozent dessen, was der Feuchtigkeit bis 100 fehlt, kommt direkt an Seen und Flüssen dazu (0 = keine
	-- Änderung). Beispiele mit 75: Land mit 20 hat am Fluss 80 (es fehlen 80, 75 % davon sind 60), Land mit 60 hat 90.
	-- Mit dem Abstand nimmt das ab (waterHumidityFalloff) und reicht so weit, bis nichts mehr übrig ist. Nicht am Meer.
	-- Bis 2026-12-31 kamen feste 75 Punkte dazu: 28 % des Lands hatten 90 bis 100, und über 8 Knoten änderte sich die
	-- Feuchtigkeit an jedem zehnten Ort um mindestens 40 Punkte
	waterHumidity = 75,
	-- Abnahme mit dem Abstand: alle waterHumidityStep Knoten um waterHumidityFalloff Prozent weniger (größer als 0, wenn
	-- waterHumidity gesetzt ist). Beispiele mit waterHumidity = 50: Falloff 10, Step 1 = 50, 40, 30, 20, 10, ab 5 Knoten
	-- nichts mehr; Falloff 10, Step 2 = 50, 50, 40, 40, 30, 30, 20, 20, 10, 10, ab 10 Knoten nichts mehr.
	waterHumidityFalloff = 8,
	waterHumidityStep = 1, 
	-- Flüsse entspringen nur ab dieser Höhe (Prozent des höchsten Punkts der Karte), meist also im Gebirge
	riverMinHeight = 25,
	-- Kürzere Flüsse werden nicht angelegt (Schritte entlang der Kanten, etwa Knoten)
	riverMinLength = 15,
	-- Weniger (oder mehr) Gebirge je Klima: Faktor für den Gebirgsanteil (Regler "Gebirge %"), gerechnet wie factor und exceptions
	-- der Ressourcen (siehe dort). Nur Temperatur und Feuchtigkeit (die Höhe gibt es da noch nicht). Der Faktor nimmt nur dort
	-- Gebirge weg, das restliche Land bleibt wie es ist. Mit dem Gebirge gibt es dort auch weniger Bauflächen und Minen.
	-- Konzept: Im feuchten, warmen Gebiet sind Minenplätze selten, weil sie von der Vegetation verdeckt werden.
	mountainExceptions = { { temperature = {60, 100}, humidity = {60, 100}, factor = 0.5 } },
	-- Abstand in Knoten zwischen den kleinen Bauflächen im Gebirge (für Militärgebäude, wie im Online-Generator).
	-- 0 = keine
	mountainBuildSpacing = 8,
	-- Vorschaubilder (Zonen, Temperatur, Feuchtigkeit, Höhe) neben der erzeugten Karte speichern
	-- (Ordner der gespielten Karten, Datei "Random_Vorschau.bmp")
	previewImages = true
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Klimabereiche: einmal für alle Zonen
-- ---------------------------------------------------------------------------------------------------------------------
-- Jede Zone nennt für jedes Klima nur noch ihre Pflanzen und Tiere (climatePackages weiter unten). Die Bereiche stehen hier:
--   temperature   cold (kalt) 0 bis 33, temperate (gemäßigt) 34 bis 66, hot (heiß) 67 bis 100
--   humidity      dry (trocken) 0 bis 33, medium (mittel) 34 bis 66, humid (feucht) 67 bis 100
local cold, hot = { 0, 33 }, { 67, 100 }
local dry, medium, humid = { 0, 33 }, { 34, 66 }, { 67, 100 }
-- In dieser Reihenfolge sucht das Spiel. hot_humid steht vor hot: Eine Zone kann ein Klima einzeln nennen und mit hot, cold
-- oder temperate alles Übrige dieser Temperatur
local climates = {
	{ name = "hot_humid", temperature = hot, humidity = humid },
	{ name = "hot_medium", temperature = hot, humidity = medium },
	{ name = "hot_dry", temperature = hot, humidity = dry },
	{ name = "hot", temperature = hot },
	{ name = "cold_humid", temperature = cold, humidity = humid },
	{ name = "cold_medium", temperature = cold, humidity = medium },
	{ name = "cold_dry", temperature = cold, humidity = dry },
	{ name = "cold", temperature = cold },
	{ name = "temperate_humid", temperature = { 34, 66 }, humidity = humid },
	{ name = "temperate_medium", temperature = { 34, 66 }, humidity = medium },
	{ name = "temperate_dry", temperature = { 34, 66 }, humidity = dry },
	{ name = "temperate" } -- ohne Bereiche: überall, wofür die Zone nichts anderes nennt. Jede Zone braucht es
}

-- Macht aus { hot_humid = { trees = ..., animals = ... }, temperate = { ... } } die Pakete der Zone. Beispiel: Africa nennt
-- kein hot_medium. Dort gilt bei Temperatur 80 und Feuchtigkeit 50 also temperate
local function climatePackages(byClimate)
	local packages, numUsed = {}, 0
	for _, climate in ipairs(climates) do
		local content = byClimate[climate.name]
		if content then
			packages[#packages + 1] = { name = climate.name, temperature = climate.temperature, humidity = climate.humidity,
			                            height = content.height, trees = content.trees, animals = content.animals }
			numUsed = numUsed + 1
		end
	end
	for name in pairs(byClimate) do numUsed = numUsed - 1 end
	if numUsed ~= 0 then error("A zone has an unknown climate, see climates in world/mapgen.lua", 2) end
	if not byClimate.temperate then error("Every zone needs the climate temperate", 2) end
	return packages
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Zonen
-- ---------------------------------------------------------------------------------------------------------------------
-- rttr:AddMapZone{
--   name = "Africa",          -- Bezeichner (nur A-Z, 0-9 und _)
--   title = "Africa",         -- Anzeigename im Spiel
--   color = 0xC08040,         -- Farbe im Vorschaubild (0xRRGGBB)
--   packages = climatePackages{   -- Pflanzen und Tiere je Klima (Klimabereiche siehe oben)
--     hot_humid = {
--       trees = { Palm1 = 2, Palm2 = 1 },      -- Baumarten mit Gewicht (2 = doppelt so häufig wie 1)
--       animals = { Deer = 1, Fox = 1 } },     -- Tierarten mit Gewicht, auch für die Tiere, die Bäume später erzeugen
--     temperate = { ... }                      -- alles Übrige
--   }
-- }
-- Eine Zone kann ihre Pakete auch selbst mit eigenen Bereichen schreiben (temperature, humidity, height). Dann gilt das erste
-- Paket, dessen Bereiche passen. Passt an einem Ort keins, wachsen dort keine Bäume und es leben dort keine Tiere.

-- In jedem Klima steht mindestens eine Baumart, die der Holzfäller fällt (alle ohne fellable = false in civ/mapobjects.lua).
-- Sonst könnte ein Spieler dort nicht bauen. Bäume, die niemand fällt (mit Frucht oder Kautschuk), haben zusammen höchstens etwa
-- jedes 20. Gewicht (seit 2026-12-25, vorher jedes 10.): Sie bringen kein Holz und bleiben für immer stehen. Wären es viele,
-- könnte man einen Wald nie roden, um dort zu bauen.
--
-- Zähmbare Tiere (2027-01-01, Liste des Nutzers in civ/mapobjects.lua): Wildform und Haustier stehen dort, hier nur, wo sie leben.

-- Mais, Kürbis, Bohne, Agave, Ahornsirup und die größten Jagdtiere, aber kein Zuchttier außer dem Truthahn. Das Wildpferd starb
-- hier aus, bevor es jemand zähmte: AmericanHorse ist deshalb eine eigene Art, die kein Hof fängt
rttr:AddMapZone{
	name = "Northamerica",
	title = "North America",
	color = 0x4060E0,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 2, Palm2 = 2 },
		  animals = { Turkey = 2, Deer = 1, GroundSloth = 1, Mastodon = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Cypress = 2, Palm2 = 1 },
		  animals = { AmericanHorse = 2, Camelops = 2, Bison = 1, Turkey = 1, Rabbit = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Cypress = 2, Palm2 = 1 },
		  animals = { Turkey = 2, Deer = 1, GroundSloth = 1, Mastodon = 1, Duck = 1 } },
		cold = {
		  trees = { Fir = 18, Pine = 12, Birch = 6, SugarMaple = 1 },
		  animals = { Mammoth = 1, Bison = 1, Bear = 1, Beaver = 1, Deer = 1, AmericanHorse = 1, Fox = 1, Duck = 1 } },
		temperate = {
		  trees = { Oak = 18, Linden = 12, Cherry = 6, PecanTree = 1, SugarMaple = 1 },
		  animals = { Bison = 2, Turkey = 2, Deer = 2, Bear = 1, Beaver = 1, Mastodon = 1, AmericanHorse = 1, Rabbit = 1, Duck = 1 } }
	}
}

-- Kartoffel, Tomate, Quinoa, Maniok, Ananas, Koka, Kakao, Kautschuk; Guanako (Lama), Vikunja (Alpaka), Meerschweinchen und
-- Moschusente zum Züchten
rttr:AddMapZone{
	name = "Southamerica",
	title = "South America",
	color = 0x40C060,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 24, Palm2 = 18, Pineapple = 8, BrazilNutTree = 1, CacaoTree = 1, RubberTree = 1 },
		  animals = { Capybara = 2, MuscovyDuck = 2, Jaguar = 1, Deer = 1, Megatherium = 1, Toxodon = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Palm2 = 30, Palm1 = 12, Pineapple = 4, CacaoTree = 1, RubberTree = 1 },
		  animals = { Guanaco = 1, GuineaPig = 1, MuscovyDuck = 1, Capybara = 1, Deer = 1, Glyptodon = 1, Toxodon = 1, Jaguar = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Palm2 = 1 },
		  animals = { Guanaco = 1, Deer = 1, GuineaPig = 1, Glyptodon = 1, Toxodon = 1, Jaguar = 1, Duck = 1 } },
		cold = {
		  trees = { SouthernBeech = 2, AraucariaTree = 1 },
		  animals = { Guanaco = 3, Vicuna = 3, GuineaPig = 2, Deer = 1, Megatherium = 1, Duck = 1 } },
		temperate = {
		  trees = { AraucariaTree = 2, SouthernBeech = 1 },
		  animals = { Guanaco = 2, GuineaPig = 2, Vicuna = 1, Deer = 1, Megatherium = 1, Glyptodon = 1, Duck = 1 } }
	}
}

-- viele Holzarten, Harz, Pech, Honig, Lein, Haselnuss, Eicheln; Wildschwein, Auerochse, Wildpferd, Graugans, Wildkaninchen,
-- Felsentaube, Rentier und Wolf zum Züchten; kein Getreide
rttr:AddMapZone{
	name = "Europa",
	title = "Europe",
	color = 0xE0E040,
	packages = climatePackages{
		hot_humid = {
		  trees = { Oak = 2, Cypress = 1, Cherry = 1 },
		  animals = { WildBoar = 2, Aurochs = 1, Stag = 1, Beaver = 1, Rabbit = 1, Fox = 1, RockDove = 1, WildRabbit = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Cypress = 5, Oak = 2, Cherry = 2 },
		  animals = { WildBoar = 2, Aurochs = 1, WildRabbit = 2, Rabbit = 1, Stag = 1, Fox = 1, RockDove = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Cypress = 3, Cherry = 1 },
		  animals = { WildBoar = 1, Aurochs = 1, Rabbit = 2, WildRabbit = 2, Fox = 1, RockDove = 1, Duck = 1 } },
		cold = {
		  trees = { Fir = 3, Pine = 2, Birch = 1 },
		  animals = { Reindeer = 3, Wolf = 1, Bear = 1, Beaver = 1, GiantDeer = 1, Fox = 1, WildHorse = 1, GreylagGoose = 1, Duck = 1 } },
		temperate = {
		  trees = { Oak = 18, Birch = 12, Linden = 12, HazelTree = 1, CrabAppleTree = 1 },
		  animals = { WildBoar = 2, Aurochs = 2, Stag = 1, GiantDeer = 1, Wolf = 1, Bear = 1, Beaver = 1, Rabbit = 1, Fox = 1,
		              WildHorse = 1, GreylagGoose = 1, WildRabbit = 1, RockDove = 1, Duck = 1 } }
	}
}

-- Papyrus, Baumwolle, Hirsen, Yams, Mahagoni, Kola, Kautschuk und Elfenbein; Wildesel (Packesel) in trockenen Gebieten,
-- Perlhuhn und Falbkatze. Auerochse und Wildschwein lebten nur in Nordafrika: Hier stehen dafür die kühlen und gemäßigten
-- Gebiete, in den heißen gibt es kein großes Schlacht- oder Milchtier
rttr:AddMapZone{
	name = "Africa",
	title = "Africa",
	color = 0xE08030,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 18, Palm2 = 12, MahoganyTree = 12, RubberTree = 1, KolaTree = 1 },
		  animals = { Elephant = 1, Leopard = 1, Chimpanzee = 1, Antelope = 1, GuineaFowl = 1, GiantLemur = 1, Duck = 1 } },
		hot_medium = {
		  trees = { AcaciaTree = 2, Cypress = 1 },
		  animals = { Antelope = 2, GuineaFowl = 1, GiantBuffalo = 1, WildAss = 1, Leopard = 1, Wildcat = 1, Rabbit = 1, Fox = 1, Duck = 1 } },
		hot_dry = {
		  trees = { AcaciaTree = 24, Palm2 = 8, BaobabTree = 1 },
		  animals = { Antelope = 2, GuineaFowl = 2, WildAss = 2, Elephant = 1, Rhino = 1, Ostrich = 1, GiantBuffalo = 1, ElephantBird = 1, Wildcat = 1, Duck = 1 } },
		cold = {
		  trees = { Cypress = 1 },
		  animals = { Antelope = 2, Rabbit = 1, Fox = 1, Aurochs = 1, WildBoar = 1, Duck = 1 } },
		temperate = {
		  trees = { AcaciaTree = 2, Cypress = 1 },
		  animals = { Antelope = 2, GuineaFowl = 1, GiantBuffalo = 1, WildAss = 1, Leopard = 1, Rabbit = 1, Fox = 1, Aurochs = 1, WildBoar = 1, Wildcat = 1, Duck = 1 } }
	}
}

-- Reis, Hirse, Soja, Bambus, Tee, Hanf, Baumwolle, Seide; Wasserbüffel, Indischer Auerochse (Zebu), Banteng, Gaur, Yak,
-- Trampeltier, Wildpferd, Wildschwein, Bankivahuhn, Schwanengans, Rentier und Wolf zum Züchten
rttr:AddMapZone{
	name = "Asia",
	title = "Asia",
	color = 0xC04040,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 2, Palm2 = 2 },
		  animals = { WaterBuffalo = 2, Junglefowl = 2, Tiger = 1, Deer = 1, IndianAurochs = 1, Banteng = 1, Gaur = 1, WildBoar = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Palm2 = 3, Cypress = 2, Palm1 = 1 },
		  animals = { IndianAurochs = 2, Junglefowl = 2, WaterBuffalo = 1, Gaur = 1, WildBoar = 1, Tiger = 1, Deer = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Cypress = 2, Palm2 = 1 },
		  animals = { Deer = 2, IndianAurochs = 2, Junglefowl = 1, Tiger = 1, Rabbit = 1, Duck = 1 } },
		-- die Steppen und Hochländer Zentralasiens
		cold_dry = {
		  trees = { Fir = 3, Pine = 2, Birch = 1 },
		  animals = { WildYak = 2, WildBactrianCamel = 2, WildHorse = 2, Deer = 1, Rabbit = 1, Fox = 1, Wolf = 1, Duck = 1 } },
		cold_medium = {
		  trees = { Fir = 3, Pine = 2, Birch = 1 },
		  animals = { Reindeer = 2, WildYak = 1, WildHorse = 1, Deer = 1, Tiger = 1, Rabbit = 1, Fox = 1, Wolf = 1, Duck = 1 } },
		-- die Wälder Sibiriens
		cold_humid = {
		  trees = { Fir = 3, Pine = 2, Birch = 1 },
		  animals = { Reindeer = 3, Deer = 2, Tiger = 1, Rabbit = 1, Fox = 1, Wolf = 1, Duck = 1 } },
		temperate = {
		  trees = { Oak = 18, Pine = 12, Linden = 12, PeachTree = 1, MulberryTree = 1 },
		  animals = { Deer = 2, WildBoar = 2, WaterBuffalo = 1, Junglefowl = 1, Tiger = 1, Rabbit = 1, Fox = 1, WildHorse = 1, SwanGoose = 1, Wolf = 1, Duck = 1 } }
	}
}

-- das beste Getreide (Weizen, Gerste, Roggen), Kichererbse, Dattel, Olive; Ziege, Schaf, Auerochse, Wildschwein, Dromedar,
-- Wildesel, Felsentaube, Falbkatze und Wolf zum Züchten
rttr:AddMapZone{
	name = "Orient",
	title = "Orient",
	color = 0xC04040,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 20, DatePalm = 1 },
		  animals = { Gazelle = 2, WildGoat = 1, Lion = 1, WildBoar = 1, Wildcat = 1, RockDove = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Cypress = 12, Palm1 = 8, DatePalm = 1 },
		  animals = { Gazelle = 2, WildGoat = 1, Lion = 1, WildAss = 1, WildDromedary = 1, Wildcat = 1, RockDove = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Cypress = 20, DatePalm = 1 },
		  animals = { Gazelle = 2, WildDromedary = 2, WildGoat = 1, Lion = 1, WildAss = 1, Wildcat = 1, RockDove = 1, Duck = 1 } },
		cold = {
		  trees = { Fir = 1, Pine = 1 },
		  animals = { WildGoat = 2, Sheep = 2, Rabbit = 1, Fox = 1, Wolf = 1, WildBoar = 1, Duck = 1 } },
		temperate = {
		  trees = { Oak = 18, Pine = 12, Cherry = 6, OliveTree = 1 },
		  animals = { WildGoat = 2, Sheep = 2, Aurochs = 2, WildBoar = 2, Gazelle = 1, Lion = 1, Rabbit = 1, Fox = 1, Wolf = 1, Wildcat = 1, RockDove = 1, Duck = 1 } }
	}
}

-- Taro, Banane, Brotfrucht, Kokosnuss, Sago, Meeresschildkröten; kein Getreide und kein Zuchttier
rttr:AddMapZone{
	name = "Ozeanien",
	title = "Oceania",
	color = 0x40C0C0,
	packages = climatePackages{
		hot_humid = {
		  trees = { Palm1 = 18, SagoPalm = 18, CoconutPalm = 1, BreadfruitTree = 1 },
		  animals = { Cassowary = 2, Cuscus = 2, TreeKangaroo = 2, HornedTurtle = 1, Duck = 1 } },
		hot_medium = {
		  trees = { Palm2 = 14, Palm1 = 8, SagoPalm = 8, CoconutPalm = 1, BreadfruitTree = 1 },
		  animals = { HornedTurtle = 2, Cassowary = 1, Cuscus = 1, TreeKangaroo = 1, Duck = 1 } },
		hot_dry = {
		  trees = { Palm2 = 20, CoconutPalm = 1 },
		  animals = { HornedTurtle = 2, Cassowary = 1, Cuscus = 1, Duck = 1 } },
		cold = {
		  trees = { SouthernBeech = 1 },
		  animals = { Moa = 1, Duck = 1 } },
		temperate = {
		  trees = { KauriTree = 3, SouthernBeech = 1 },
		  animals = { Moa = 3, Cuscus = 1, TreeKangaroo = 1, Duck = 1 } }
	}
}

-- Kängurugras, Akaziensamen, Macadamia, Murnong, Eukalyptus; kein Zuchttier
rttr:AddMapZone{
	name = "Australia",
	title = "Australia",
	color = 0xA040C0,
	packages = climatePackages{
		hot_humid = {
		  trees = { EucalyptusTree = 24, Palm1 = 8, MacadamiaTree = 1 },
		  animals = { Crocodile = 2, Possum = 2, Kangaroo = 1, Duck = 1 } },
		hot_medium = {
		  trees = { EucalyptusTree = 30, Palm1 = 4, MacadamiaTree = 1, WattleTree = 1, GrassTree = 1 },
		  animals = { Kangaroo = 2, Emu = 1, Possum = 1, Crocodile = 1, Duck = 1 } },
		hot_dry = {
		  trees = { EucalyptusTree = 32, WattleTree = 1, GrassTree = 2 },
		  animals = { Kangaroo = 3, Emu = 2, Duck = 1 } },
		cold = {
		  trees = { CiderGum = 2, SouthernBeech = 1 },
		  animals = { Possum = 2, Kangaroo = 1, Thylacine = 1, Duck = 1 } },
		temperate = {
		  trees = { EucalyptusTree = 18, CypressPine = 12, WattleTree = 1 },
		  animals = { Kangaroo = 2, Possum = 2, Emu = 1, Thylacine = 1, Duck = 1 } }
	}
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Ressourcen
-- ---------------------------------------------------------------------------------------------------------------------
-- rttr:AddMapResource{
--   name = "StonePiles",        -- Bezeichner (nur A-Z, 0-9 und _)
--   object = "stones",           -- Was gesetzt wird, siehe unten
--   amount = 5,                  -- Prozent der passenden Knoten, die das Objekt bekommen
--                                -- oder ein Regler des Generatorfensters: "forest" (Wald %), "stonePiles"
--                                -- (Steinhaufen %), "coal", "iron", "gold", "granite" (Bodenschätze)
--   terrain = { "land" },        -- Wo (siehe oben), Pflicht
--   temperature = {0, 100},      -- Klima-Grenzen, optional
--   humidity = {0, 100},
--   height = {0, 100},
--   zones = { "Africa" },        -- nur in diesen Zonen, optional (sonst überall)
--   cluster = 5,                 -- Klumpengröße in Knoten, 0 = verstreut
--   density = 80,                -- Prozent der Knoten innerhalb eines Klumpens, die belegt werden
--   factor = {                   -- Häufigkeit je Klima, optional (Regeln siehe "factor" unten)
--     temperature = { [30] = 0.6, [50] = 1 }, humidity = { [50] = 0.4, [90] = 1 }
--   },
--   exceptions = { },            -- Ausnahmen für mehrere Klimawerte zugleich, optional (siehe unten)
--   hqDistance = {0, 20}         -- nur in diesem Abstand (Knoten) zum nächsten Hauptquartier, optional
-- }
--
-- factor: je Klimawert (temperature, humidity, height) eine Kurve aus festen Punkten. Dazwischen wird linear gerechnet.
--   1. Links in eckigen Klammern steht der Klimawert (0 bis 100), rechts der Faktor (0 bis 100).
--   2. Unter dem ersten Punkt gilt dessen Faktor, über dem letzten der des letzten. Fehlt ein Klimawert, zählt er 1.
--   3. Die Faktoren der Klimawerte werden multipliziert. Das Ergebnis vervielfacht amount an diesem Knoten.
--   4. Ein harter Sprung sind zwei Punkte nebeneinander: { [20] = 0, [21] = 1 } heißt bis 20 nichts, ab 21 voll.
--   Beispiel:
--     factor = {
--       temperature = { [20] = 0, [70] = 1, [100] = 0.5 },
--       humidity = { [30] = 0.5, [50] = 1 },
--     }
--     Temperatur 45, Feuchtigkeit 40: 0.5 x 0.75 = 0.375
--     Temperatur 85, Feuchtigkeit 90: 0.75 x 1 = 0.75
--     Temperatur 10: 0 (egal was die Feuchtigkeit ergibt)
--   Eine einzelne Zahl gilt überall: factor = 0.5.
-- exceptions: für zwei Bedingungen zugleich, das können Kurven nicht. Der erste passende Eintrag ersetzt das Ergebnis der
--   Kurven. Beispiel: exceptions = { { temperature = {80, 100}, humidity = {90, 100}, factor = 0 } } heißt: im heißen und
--   zugleich nassen Regenwald gar nicht.
--   Faktor 0 heißt auch: Eine Plantage kann das Objekt dort nicht pflanzen (siehe Mögliche Objekte).
--   Bei Pflanzen, die eine Plantage anbauen kann, ist der Faktor auch ihr Wachstum: Faktor 0.48 heißt, sie wächst dort
--   mit 48 %. Das verlängert die Zeit und verkleinert die Ernte (civ/workshops.lua, rttr:SetPlantGrowth).
--
-- Klimawerte der 33 Feldpflanzen (2026-12-26): Jede Pflanze hat je fünf Stufen für Temperatur und Feuchtigkeit. 1 heißt bestes
-- Wachstum, 0 heißt, sie wächst dort nicht. So sind die Stufen zu lesen:
--   temperature    0-20  Tundra, Polargebiet   rund  5 Grad im Mittel der Wachstumszeit
--                 20-40  Nadelwald             rund 11 Grad
--                 40-60  Mitteleuropa          rund 17 Grad
--                 60-80  Mittelmeerraum        rund 23 Grad
--                 80-100 Tropen                rund 29 Grad
--   humidity       0-20  Wüste                 unter 250 mm Regen im Jahr
--                 20-40  Steppe                250 bis 550 mm
--                 40-60  mäßig feucht          550 bis 1000 mm
--                 60-80  feucht                1000 bis 1700 mm
--                 80-100 Regenwald             über 1700 mm, dazu alles Land direkt an Seen und Flüssen
--   Grundlage ist die Datenbank EcoCrop der FAO (beste und äußerste Temperatur und Regenmenge je Art). Bewusst anders:
--   1. Feuchtigkeit 80 bis 100 ist auch das Land an Seen und Flüssen (waterHumidity). Getreide und Gemüse, die Menschen dort
--      schon früh angebaut haben, wachsen da mit 0.5, obwohl ihnen so viel Regen zu viel wäre.
--   2. Mehrjährige Pflanzen ohne Schutz vor Frost (Banana, Cassava, Coca, Taro, Yam, Agave, Papyrus) wachsen im gemäßigten
--      Klima schlechter, als die Wärme im Sommer erwarten lässt.
--   3. Agave: EcoCrop nennt die Regenmenge für Faserplantagen. Hier gilt die wilde Agave der Trockengebiete.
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
--                  passt (terrain, temperature, humidity, height, factor größer 0), aber ohne zones.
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
--   temperature, humidity, height, factor, exceptions   -- wie oben; Klima kennt das Spiel nur auf erzeugten Karten
--   zones = { "Europa" }         -- nur auf Wirten in diesen Zonen, optional; auf Karten ohne Zonen überall
--   cluster, density, hqDistance gibt es hier nicht.
-- Nicht der Generator verteilt diese Gäste, sondern das Spiel: beim Start eines neuen Spiels auf jeder Karte (auch auf
-- Karten, die nicht erzeugt sind) und immer, wenn ein Wirt neu entsteht (ein Baum ist ausgewachsen, ein gepflanztes
-- Kartenobjekt ist gewachsen). Auf einem Wirt sitzt von jeder Art höchstens ein Gast. Fällt der Holzfäller den Baum oder
-- verschwindet das Kartenobjekt, ist der Gast weg. Mehrere Regeln für denselben Gast: Jede Regel würfelt für sich, ein
-- Wirt bekommt den Gast aber nur einmal.
-- Der Regler "Ressourcenmenge" im Generatorfenster vervielfacht alle Mengen (100 % = Werte aus dieser Datei).

rttr:AddMapResource{
	name = "Forest",
	object = "trees",
	amount = "forest",
	terrain = { "land", "mountain" },
	cluster = 13, 
	density = 85,
	-- In heißen, trockenen Gebieten weniger Wald. 
	factor = {
		humidity = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 0.75, [90] = 1 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

rttr:AddMapResource{
	name = "StonePiles",
	object = "stones",
	amount = "stonePiles",
	terrain = { "land", "mountain" },
	cluster = 5, 
	density = 90, 
	-- Im feuchten Gebiet sind Steine selten, weil sie von der Vegetation verdeckt werden (Konzept).
	factor = {
		humidity = { [10] = 1, [30] = 0.75, [50] = 0.5, [70] = 0.25, [90] = 0 },
	}
}

-- Lehm (Konzept): im feuchten, warmen Gebiet sehr häufig, an Flüssen und Seen auch. Abbau mit der Lehmgrube.
rttr:AddMapResource{
	name = "LoamDeposit",
	object = "LoamDeposit",
	amount = 7.3,
	terrain = { "land" },
	cluster = 5, 
	density = 80, 
	factor = {
		humidity = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 0.75, [90] = 1 },
	}
}

rttr:AddMapResource{
	name = "LimeDeposit",
	object = "LimeDeposit",
	amount = 3.8,
	terrain = { "land", "mountain" },
	cluster = 2, 
	density = 90, 
	factor = {
		humidity = { [10] = 1, [30] = 0.75, [50] = 0.5, [70] = 0.25, [90] = 0 },
	}
}

rttr:AddMapResource{
	name = "PeatDeposit",
	object = "PeatDeposit",
	amount = 4.3,
	terrain = { "land" },
	cluster = 6, 
	density = 70,  
	factor = {
		humidity = { [70] = 0, [85] = 0.5, [95] = 1 },
	}
}

rttr:AddMapResource{
	name = "FlintDeposit",
	object = "FlintDeposit",
	amount = 1.4,
	terrain = { "land", "mountain", "shore_fresh" },
	cluster = 9, 
	density = 60, 
	factor = {
		humidity = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 0.75, [90] = 1 },
	}
}

rttr:AddMapResource{
	name = "QuartziteDeposit",
	object = "QuartziteDeposit",
	amount = 1,
	terrain = { "land", "mountain" },
	cluster = 4, 
	density = 90, 
	factor = 1
}

rttr:AddMapResource{
	name = "ObsidianDeposit",
	object = "ObsidianDeposit",
	amount = 1.2,
	terrain = { "land", "mountain" },
	cluster = 8, 
	density = 90, 
	factor = {
		humidity = { [10] = 1, [30] = 0.75, [50] = 0.5, [70] = 0.25, [90] = 0 },
	}
}

rttr:AddMapResource{
	name = "PapyrusDeposit",
	object = "PapyrusDeposit",
	amount = 34.6,
	terrain = { "shore_fresh" },
	zones = { "Africa" },
	cluster = 1, 
	density = 100, 
	factor = {
		temperature = { [30] = 0, [50] = 0.25, [70] = 0.75, [90] = 1 },
		humidity = { [25] = 0, [45] = 0.5, [55] = 0.5, [75] = 1 },
	}
}

rttr:AddMapResource{
	name = "HempDeposit",
	object = "HempDeposit",
	amount = 1.2,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Asia" },
	cluster = 4, 
	density = 70, 
	factor = {
		temperature = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "LinDeposit",
	object = "LinDeposit",
	amount = 1.6, 
	terrain = { "land" },
	height = {0, 60},
	zones = { "Europa" },
	cluster = 5, 
	density = 80, 
	factor = {
		temperature = { [10] = 0.2, [30] = 0.6, [50] = 1, [70] = 0.6, [90] = 0.2 },
		humidity = { [10] = 0.2, [30] = 0.6, [50] = 1, [70] = 0.6, [90] = 0.2 },
	}
}

rttr:AddMapResource{
	name = "OldWorldCottonDeposit",
	object = "OldWorldCottonDeposit",
	amount = 3.3,
	terrain = { "land" },
	height = {0, 50},
	zones = { "Africa", "Asia" }, -- wild in Afrika und Südasien; in den Orient brachten sie erst Menschen
	cluster = 5, 
	density = 80, 
	factor = {
		temperature = { [30] = 0, [50] = 0.1, [70] = 0.66, [90] = 1 },
		humidity = { [10] = 0, [30] = 0.33, [50] = 1, [70] = 0.66, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "NewWorldCottonDeposit",
	object = "NewWorldCottonDeposit",
	amount = 2.3,
	terrain = { "land" },
	height = {0, 50},
	zones = { "Northamerica", "Southamerica" },
	cluster = 5, 
	density = 80, 
	factor = {
		temperature = { [30] = 0, [50] = 0.33, [70] = 1 },
		humidity = { [10] = 0, [30] = 0.33, [50] = 1, [70] = 0.66, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "WheatDeposit",
	object = "WheatDeposit",
	amount = 2.9,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Orient" },
	cluster = 5, 
	density = 80, 
	factor = {
		temperature = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 0.75, [90] = 0.25 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "CabbageDeposit",
	object = "CabbageDeposit",
	amount = 1.7,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Europa" },
	cluster = 3, 
	density = 90, 
	factor = {
		temperature = { [10] = 0.2, [30] = 0.6, [50] = 1, [70] = 0.6, [90] = 0.2 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "WarrigalGreensDeposit",
	object = "WarrigalGreensDeposit",
	amount = 1.9,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Australia", "Ozeanien", "Asia" },
	cluster = 2, 
	density = 80, 
	factor = {
		temperature = { [10] = 0, [30] = 0.33, [50] = 0.66, [70] = 1, [90] = 0.66 },
		humidity = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 1, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "CornDeposit",
	object = "CornDeposit",
	amount = 2.3,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Northamerica" },
	cluster = 3, 
	density = 80, 
	factor = {
		temperature = { [10] = 0, [30] = 0.33, [50] = 0.67, [70] = 1 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 0.75, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "TomatoDeposit",
	object = "TomatoDeposit",
	amount = 1.9,
	terrain = { "land" },
	height = {0, 90},
	zones = { "Southamerica" },
	cluster = 4, 
	density = 80, 
	factor = {
		temperature = { [10] = 0, [30] = 0.33, [50] = 0.67, [70] = 1, [90] = 0.67 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 0.75, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "PotatoDeposit",
	object = "PotatoDeposit",
	amount = 0.52,
	terrain = { "land" },
	zones = { "Southamerica" },
	cluster = 4, 
	density = 80, 
	factor = {
		temperature = { [10] = 0.2, [30] = 0.6, [50] = 1, [70] = 0.6, [90] = 0.2 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 0.5, [90] = 0.25 },
		height = { [10] = 0.75, [30] = 1, [70] = 1, [90] = 0.5 },
	}
}

rttr:AddMapResource{
	name = "KangarooGrassDeposit",
	object = "KangarooGrassDeposit",
	amount = 1.2,
	terrain = { "land" },
	zones = { "Australia", "Africa", "Asia" },
	cluster = 4, 
	density = 80, 
	factor = {
		temperature = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.25 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Feldpflanzen der Zonen. Reis und Taro stehen am Süßwasser. Die Klimawerte gelten auch für die Plantagen, die Zone nicht
-- ---------------------------------------------------------------------------------------------------------------------
-- Gerste: verträgt von allen Getreiden am meisten Kälte und Trockenheit
rttr:AddMapResource{
	name = "BarleyDeposit",
	object = "BarleyDeposit",
	amount = 0.83,
	terrain = { "land" },
	zones = { "Orient" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.5 },
		humidity = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.5 },
		height = { [50] = 1, [70] = 0.75, [90] = 0.5 },
	}
}

-- Roggen: kühl und mäßig feucht
rttr:AddMapResource{
	name = "RyeDeposit",
	object = "RyeDeposit",
	amount = 1.2,
	terrain = { "land" },
	zones = { "Orient" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.25 },
		humidity = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 0.75, [90] = 0.5 },
		height = { [50] = 1, [70] = 0.75, [90] = 0.5 },
	}
}

-- Kichererbse: warm und eher trocken, verträgt keine nassen Böden
rttr:AddMapResource{
	name = "ChickpeaDeposit",
	object = "ChickpeaDeposit",
	amount = 0.65,
	terrain = { "land" },
	zones = { "Orient" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 0.5, [90] = 0.25 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Mohrenhirse: heiß, verträgt Trockenheit
rttr:AddMapResource{
	name = "SorghumDeposit",
	object = "SorghumDeposit",
	amount = 1.2,
	terrain = { "land" },
	zones = { "Africa" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 0.75, [90] = 1 },
		humidity = { [10] = 0, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.25 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Perlhirse: heiß, das Getreide für die trockensten Gebiete
rttr:AddMapResource{
	name = "PearlMilletDeposit",
	object = "PearlMilletDeposit",
	amount = 0.87,
	terrain = { "land" },
	zones = { "Africa" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.5, [70] = 0.75, [90] = 1 },
		humidity = { [10] = 0.25, [30] = 1, [50] = 1, [70] = 0.5, [90] = 0 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Yams: tropisch und feucht
rttr:AddMapResource{
	name = "YamDeposit",
	object = "YamDeposit",
	amount = 1.9,
	terrain = { "land" },
	zones = { "Africa" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.25, [70] = 0.75, [90] = 1 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 1, [90] = 0.75 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Reis: warm und nass, im flachen Land am Süßwasser
rttr:AddMapResource{
	name = "RiceDeposit",
	object = "RiceDeposit",
	amount = 19.8,
	terrain = { "near_fresh" },
	zones = { "Asia" },
	cluster = 4,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.75, [70] = 1 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 0.75, [90] = 1 },
		height = { [10] = 1, [30] = 0.5, [50] = 0 },
	}
}

-- Kolbenhirse: gemäßigt bis warm, braucht wenig Regen
rttr:AddMapResource{
	name = "FoxtailMilletDeposit",
	object = "FoxtailMilletDeposit",
	amount = 0.64,
	terrain = { "land" },
	zones = { "Asia" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.5 },
		height = { [30] = 1, [50] = 0.75, [70] = 0.5, [90] = 0 },
	}
}

-- Sojabohne: warm und mäßig bis gut feucht
rttr:AddMapResource{
	name = "SoybeanDeposit",
	object = "SoybeanDeposit",
	amount = 0.9,
	terrain = { "land" },
	zones = { "Asia" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.75, [70] = 1 },
		humidity = { [10] = 0, [30] = 0.25, [50] = 1, [70] = 1, [90] = 0.5 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Bambus: warm und feucht
rttr:AddMapResource{
	name = "BambooDeposit",
	object = "BambooDeposit",
	amount = 1.7,
	terrain = { "land" },
	zones = { "Asia" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.75, [70] = 1 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 1 },
		height = { [30] = 1, [50] = 0.75, [70] = 0.5, [90] = 0 },
	}
}

-- Tee: warm, viel Regen, am besten im Hügelland
rttr:AddMapResource{
	name = "TeaDeposit",
	object = "TeaDeposit",
	amount = 0.97,
	terrain = { "land" },
	zones = { "Asia" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.75, [70] = 1, [90] = 0.75 },
		humidity = { [50] = 0, [70] = 0.75, [90] = 1 },
		height = { [5] = 0.5, [20] = 1, [50] = 1, [70] = 0.75, [90] = 0 },
	}
}

-- Kürbis: warm bis heiß, mäßig bis gut feucht
rttr:AddMapResource{
	name = "SquashDeposit",
	object = "SquashDeposit",
	amount = 0.78,
	terrain = { "land" },
	zones = { "Northamerica" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.5, [50] = 1 },
		humidity = { [10] = 0, [30] = 0.25, [50] = 1, [70] = 1, [90] = 0.5 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Bohne: gemäßigt bis warm, verträgt keine große Hitze
rttr:AddMapResource{
	name = "BeanDeposit",
	object = "BeanDeposit",
	amount = 0.65,
	terrain = { "land" },
	zones = { "Northamerica" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.5 },
		humidity = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.75 },
		height = { [30] = 1, [50] = 0.75, [70] = 0.5, [90] = 0 },
	}
}

-- Agave: warm und trocken, speichert Wasser in den Blättern
rttr:AddMapResource{
	name = "AgaveDeposit",
	object = "AgaveDeposit",
	amount = 0.92,
	terrain = { "land" },
	zones = { "Northamerica" },
	cluster = 4,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 1 },
		humidity = { [10] = 0.5, [30] = 1, [50] = 0.75, [70] = 0.25, [90] = 0 },
		height = { [50] = 1, [70] = 0.5, [90] = 0 },
	}
}

-- Quinoa: kühles Hochland der Anden, wächst in jeder Höhe
rttr:AddMapResource{
	name = "QuinoaDeposit",
	object = "QuinoaDeposit",
	amount = 1.1,
	terrain = { "land" },
	zones = { "Southamerica" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.25 },
		humidity = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.75, [90] = 0.25 },
	}
}

-- Maniok: tropisch, übersteht auch Trockenzeiten
rttr:AddMapResource{
	name = "CassavaDeposit",
	object = "CassavaDeposit",
	amount = 2,
	terrain = { "land" },
	zones = { "Southamerica" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.25, [70] = 1 },
		humidity = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 1, [90] = 0.75 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Koka: feuchte, warme Berghänge ohne Frost und ohne große Hitze
rttr:AddMapResource{
	name = "CocaDeposit",
	object = "CocaDeposit",
	amount = 1.9,
	terrain = { "land" },
	zones = { "Southamerica" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.25, [70] = 1, [90] = 0.25 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 1, [90] = 0.75 },
		height = { [5] = 0.5, [20] = 1, [50] = 1, [70] = 0.75, [90] = 0 },
	}
}

-- Taro: tropisch und nass, am Süßwasser
rttr:AddMapResource{
	name = "TaroDeposit",
	object = "TaroDeposit",
	amount = 20,
	terrain = { "near_fresh" },
	zones = { "Ozeanien" },
	cluster = 4,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.5, [70] = 1 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 0.5, [90] = 1 },
		height = { [10] = 1, [30] = 0.75, [50] = 0.5, [70] = 0 },
	}
}

-- Banane: tropisch und feucht
rttr:AddMapResource{
	name = "BananaDeposit",
	object = "BananaDeposit",
	amount = 2,
	terrain = { "land" },
	zones = { "Ozeanien" },
	cluster = 4,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.25, [70] = 0.75, [90] = 1 },
		humidity = { [30] = 0, [50] = 0.25, [70] = 1 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	}
}

-- Murnong: gemäßigtes Südaustralien, verträgt Frost, aber keine Hitze
rttr:AddMapResource{
	name = "YamDaisyDeposit",
	object = "YamDaisyDeposit",
	amount = 1.5,
	terrain = { "land" },
	zones = { "Australia" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.5, [90] = 0 },
		humidity = { [10] = 0, [30] = 0.5, [50] = 1, [70] = 0.75, [90] = 0.25 },
		height = { [30] = 1, [50] = 0.75, [70] = 0.5, [90] = 0 },
	}
}

-- Meeresschildkröten an warmen Küsten (SealHunter)
-- Futter und Gefäße (2027-01-01)
-- Luzerne: heimisch vom Kaukasus über den Iran bis Zentralasien. Tiefe Wurzeln, verträgt Trockenheit
rttr:AddMapResource{
	name = "AlfalfaDeposit",
	object = "AlfalfaDeposit",
	amount = 1.5,
	terrain = { "land" },
	height = {0, 70},
	zones = { "Orient" },
	cluster = 5,
	density = 80,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.5, [50] = 0.75, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 0.5 },
	}
}

-- Andengras: im kalten Hochland, wo sonst wenig wächst
rttr:AddMapResource{
	name = "IchuDeposit",
	object = "IchuDeposit",
	amount = 4,
	terrain = { "land", "mountain" },
	height = {40, 100},
	zones = { "Southamerica" },
	cluster = 6,
	density = 80,
	factor = {
		temperature = { [10] = 0.75, [30] = 1, [50] = 0.75, [70] = 0.25, [90] = 0 },
		humidity = { [10] = 0.5, [30] = 1, [50] = 1, [70] = 0.5, [90] = 0.25 },
	}
}

-- Flaschenkürbis
rttr:AddMapResource{
	name = "BottleGourdDeposit",
	object = "BottleGourdDeposit",
	amount = 1.5,
	terrain = { "land" },
	height = {0, 60},
	zones = { "Africa" },
	cluster = 4,
	density = 80,
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 1 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 1, [70] = 1, [90] = 0.5 },
	}
}

-- Grasland: in allen Zonen. Gras braucht weniger Regen als Wald und weniger Wärme als Getreide. In der Wüste und im
-- Regenwald (exceptions) ist es selten. Der Faktor ist auch das Tempo, mit dem es nachwächst
rttr:AddMapResource{
	name = "GrasslandDeposit",
	object = "GrasslandDeposit",
	amount = 3,
	terrain = { "land" },
	-- kleine Gruppen: So liegt bei den meisten Höfen etwas Weide im Umkreis, statt weniger großer Wiesen
	cluster = 1,
	density = 50,
	factor = {
		temperature = { [10] = 0.25, [30] = 0.75, [50] = 1, [70] = 1, [90] = 0.75 },
		humidity = { [10] = 0.1, [30] = 0.75, [50] = 1, [70] = 1, [90] = 0.75 },
	},
	exceptions = { { temperature = {75, 100}, humidity = {80, 100}, factor = 0.1 } }
}

-- Rentierflechte: nur in der Kälte
rttr:AddMapResource{
	name = "LichenDeposit",
	object = "LichenDeposit",
	amount = 2,
	terrain = { "land" },
	zones = { "Europa", "Asia" }, -- nur wo Rentiere leben
	cluster = 2,
	density = 60,
	factor = {
		temperature = { [5] = 1, [15] = 1, [30] = 0 },
	}
}

-- Feigenkaktus: wild von Mexiko bis ins gemäßigte Südamerika
rttr:AddMapResource{
	name = "NopalDeposit",
	object = "NopalDeposit",
	amount = 2,
	terrain = { "land" },
	height = {0, 80},
	zones = { "Northamerica", "Southamerica" },
	cluster = 3,
	density = 80,
	factor = {
		temperature = { [30] = 0, [50] = 0.5, [70] = 1, [90] = 1 },
		humidity = { [5] = 0.25, [15] = 1, [35] = 1, [50] = 0.25, [65] = 0 },
	}
}

-------------------------------------------------------------------------------
-- Rohstoffe der Küste, Salz, Steine, Metalle und Farben (2027-01-01). Gestein und Erz hängen nicht an Zonen, sondern an
-- Klima, Höhe und Gelände. Nur Tiere und Pflanzen stehen dort, wo sie vor 12 000 Jahren lebten (MurexBed, WildRiceDeposit)
-------------------------------------------------------------------------------
rttr:AddMapResource{ name = "Mussels", object = "MusselBed", amount = 6, terrain = { "shore_salt" }, cluster = 3, density = 70 }
rttr:AddMapResource{ name = "Kelp", object = "KelpBed", amount = 5, terrain = { "shore_salt" }, temperature = {0, 60}, cluster = 3, density = 70 }
rttr:AddMapResource{ name = "Guano", object = "GuanoDeposit", amount = 5, terrain = { "shore_salt" }, humidity = {0, 35}, cluster = 3, density = 70 }
-- Treibholz: am häufigsten, wo es kalt oder trocken ist und deshalb Holz fehlt
rttr:AddMapResource{ name = "Driftwood", object = "DriftwoodPile", amount = 4, terrain = { "shore_salt" }, cluster = 2, density = 80,
	factor = { temperature = { [30] = 2, [40] = 1 }, humidity = { [30] = 1, [50] = 0.5 } } }
-- Purpurschnecken: Mittelmeer
rttr:AddMapResource{ name = "Murex", object = "MurexBed", amount = 3, terrain = { "shore_salt" }, zones = { "Orient", "Europa" }, temperature = {50, 100}, cluster = 2, density = 70 }
-- Wildreis: in flachen Seen und langsamen Flüssen rund um die Großen Seen
rttr:AddMapResource{ name = "WildRice", object = "WildRiceDeposit", amount = 12, terrain = { "shore_fresh" }, zones = { "Northamerica" }, cluster = 2, density = 90,
	factor = { temperature = { [10] = 0.25, [30] = 1, [50] = 1, [70] = 0.25, [85] = 0 } } }

rttr:AddMapResource{ name = "SaltPanCoast", object = "SaltPan", amount = 6, terrain = { "shore_salt" }, temperature = {50, 100}, humidity = {0, 35}, cluster = 3, density = 60 }
rttr:AddMapResource{ name = "SaltPanInland", object = "SaltPan", amount = 0.5, terrain = { "land" }, humidity = {0, 20}, height = {0, 40}, cluster = 4, density = 60 }
rttr:AddMapResource{ name = "TidePools", object = "TidePool", amount = 4, terrain = { "shore_salt" }, cluster = 2, density = 70 }
rttr:AddMapResource{ name = "BrineSprings", object = "BrineSpring", amount = 0.3, terrain = { "land" }, humidity = {30, 100}, cluster = 1 }

rttr:AddMapResource{ name = "Jade", object = "JadeDeposit", amount = 2, terrain = { "shore_fresh" }, cluster = 1 }
rttr:AddMapResource{ name = "Soapstone", object = "SoapstoneDeposit", amount = 1.5, terrain = { "land", "mountain" }, height = {20, 100}, cluster = 3, density = 80 }
rttr:AddMapResource{ name = "Gypsum", object = "GypsumDeposit", amount = 2.5, terrain = { "land" }, humidity = {0, 45}, cluster = 5, density = 80 }

rttr:AddMapResource{ name = "NativeCopperHighland", object = "NativeCopperDeposit", amount = 0.15, terrain = { "land", "mountain" }, height = {40, 100}, cluster = 2, density = 80 }
rttr:AddMapResource{ name = "NativeCopperShore", object = "NativeCopperDeposit", amount = 0.5, terrain = { "shore_fresh" }, cluster = 1 }
rttr:AddMapResource{ name = "GoldPlacer", object = "GoldPlacerDeposit", amount = 2, terrain = { "shore_fresh" }, cluster = 1 }
-- Auf einer Karte mit 512 x 512 Knoten, zur Hälfte Land, liegen rund 13 Meteoriten
rttr:AddMapResource{ name = "Meteorite", object = "MeteoriteDeposit", amount = 0.01, terrain = { "land" } }

rttr:AddMapResource{ name = "Ochre", object = "OchreDeposit", amount = 2, terrain = { "land" }, humidity = {0, 60}, cluster = 3, density = 80 }
rttr:AddMapResource{ name = "VolcanicAsh", object = "VolcanicAshDeposit", amount = 1, terrain = { "land", "mountain" }, height = {40, 100}, cluster = 6, density = 80 }

rttr:AddMapResource{ name = "SeaTurtleColony", object = "SeaTurtleColony", amount = 8, terrain = { "shore_salt" }, zones = { "Ozeanien" },
	temperature = {55, 100}, height = {0, 60}, cluster = 6, density = 80 }

rttr:AddMapResource{
	name = "CopperDeposit",
	object = "CopperDeposit",
	amount = 3.9, 
    terrain = { "land", "mountain" },
	cluster = 8, 
	density = 70, 
	factor = {
		humidity = { [10] = 1, [30] = 0.8, [50] = 0.6, [70] = 0.4, [90] = 0.2 },
	}
}

rttr:AddMapResource{
	name = "IronDeposit",
	object = "IronDeposit",
	amount = 0.52, 
    terrain = { "land", "mountain" },
	cluster = 0, 
	density = 70, 
	factor = {
		humidity = { [10] = 0.2, [30] = 0.4, [50] = 0.6, [70] = 0.8, [90] = 1 },
	}
}

rttr:AddMapResource{
	name = "TinDeposit",
	object = "TinDeposit",
	amount = 1.9, 
    terrain = { "land" },
	cluster = 6, 
	density = 90, 
	factor = {
		humidity = { [10] = 1, [30] = 0.8, [50] = 0.6, [70] = 0.4, [90] = 0.2 },
	}
}

rttr:AddMapResource{
	name = "AsphaltLake",
	object = "AsphaltLake",
	amount = 0.52, 
    terrain = { "land" },
	cluster = 16, 
	density = 100, 
	factor = {
		temperature = { [10] = 0, [30] = 0.25, [50] = 0.5, [70] = 0.75, [90] = 1 },
	}
}

rttr:AddMapResource{
	name = "ReedDeposit",
	object = "ReedDeposit",
	amount = 15.5,
    terrain = { "shore_fresh" },
	cluster = 2, 
	density = 80, 
	factor = {
		temperature = { [10] = 0.4, [30] = 0.6, [50] = 0.8, [70] = 1, [90] = 0.8 },
		humidity = { [10] = 0.25, [30] = 0.5, [50] = 0.75, [70] = 1 },
		height = { [30] = 1, [50] = 0.5, [70] = 0 },
	},
	-- Im Regenwald (sehr heiß und sehr feucht) wächst kein Schilf. Am Ufer ist die Feuchtigkeit überall hoch, weil das Wasser
	-- rund 70 % dessen dazugibt, was bis 100 fehlt (waterHumidity). 90 bis 100 heißt dort: Das Land ringsum hat mindestens
	-- etwa 67. In einer heißen Wüste ist es trockener, an ihren Flüssen wächst Schilf wie am Nil und am Euphrat
	exceptions = { { temperature = {80, 100}, humidity = {90, 100}, factor = 0 } }
}

rttr:AddMapResource{
	name = "SealColony",
	object = "SealColony",
	amount = 8, 
    terrain = { "shore_salt" },
	cluster = 8, 
	density = 90, 
	factor = {
		temperature = { [17] = 1, [33] = 0.66, [66] = 0 },
		height = { [30] = 1, [70] = 0 },
	}
}

rttr:AddMapResource{	name = "Copper",	object = "Copper",	amount = 15, terrain = { "mountain" },	cluster = 8, 	density = 70, }

rttr:AddMapResource{	name = "Lime",	object = "Lime", 	amount = 10, 	terrain = { "mountain" },	cluster = 1, 	density = 60, }

rttr:AddMapResource{	name = "Tin",	object = "Tin", 	amount = 10, 	terrain = { "mountain" },	cluster = 8, 	density = 90, } -- Wie ist die Verteilung wenn ich bei allen Ressourcen 100 angebe?

rttr:AddMapResource{	name = "FlintOre",	object = "Flint", 	amount = 10, 	terrain = { "mountain" },	cluster = 5, 	density = 75, }
rttr:AddMapResource{	name = "Salt",	object = "Salt", 	amount = 10, 	terrain = { "mountain" },	cluster = 6, 	density = 80, }
rttr:AddMapResource{	name = "Silver",	object = "Silver", 	amount = 10, 	terrain = { "mountain" },	cluster = 4, 	density = 70, }

rttr:AddMapResource{
	name = "Decoration",
	object = "decoration",
	amount = 2,
	terrain = { "land" }
}

rttr:AddMapResource{
	name = "LandAnimals",
	object = "animals",
	-- 3 statt 2 seit 2027-01-01: Mit 14 Arten mehr gäbe es sonst von jeder zu wenige. Ein Hof braucht 2 Tiere seiner Art im
	-- Umkreis von 19 Knoten
	amount = 3,
	terrain = { "land" }
}

rttr:AddMapResource{
	name = "WaterBirds",
	object = "animals",
	amount = 2,
	terrain = { "freshwater", "saltwater" }
}

rttr:AddMapResource{
	name = "Fish",
	object = "fish",
	amount = 80,
	terrain = { "freshwater", "saltwater", "river" }
}

rttr:AddMapResource{
	name = "Groundwater",
	object = "groundwater",
	amount = 100,
	terrain = { "land", "shore_fresh", "shore_salt", "shore_river" }
}

-- Bodenschätze: Die Menge kommt aus den Reglern Kohle/Eisen/Gold/Granit im Generatorfenster.
-- Dass es im feuchten, warmen Gebiet weniger Minenplätze gibt, macht mountainExceptions oben (weniger Gebirge dort).

rttr:AddMapResource{
	name = "Coal",
	object = "coal",
	amount = "coal",
	terrain = { "mountain" },
	cluster = 9
}

rttr:AddMapResource{
	name = "Iron",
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
	name = "Granite",
	object = "granite",
	amount = "granite",
	terrain = { "mountain" },
	cluster = 9
}

-- ---------------------------------------------------------------------------------------------------------------------
-- Gäste auf Wirten (Zivilisationsmodus, Gäste in civ/mapobjects.lua)
-- ---------------------------------------------------------------------------------------------------------------------
-- Harz an jeder Kiefer und Tanne (Fichte und Pinie gibt es nicht)
rttr:AddMapResource{ name = "Resin", object = "ResinDeposit", host = { "Pine", "Fir" }, amount = 20 }
-- Wilde Bienenstöcke in Laubbäumen, nur in warmem und nicht zu trockenem oder nassem Klima. Honigbienen gibt es von Natur aus nur
-- in diesen vier Zonen, nach Nordamerika brachten sie erst Siedler. Auch auf einer dort gepflanzten Eiche sitzen keine
rttr:AddMapResource{ name = "WildBees", object = "Beehive", host = { "Oak", "Linden", "Cherry" }, amount = 5,
	zones = { "Europa", "Orient", "Asia", "Africa" },
	temperature = {40, 100}, humidity = {30, 80} }
-- Früchte: Jeder Baum der Art trägt sie, der FruitPicker sammelt sie (workshops.lua)
rttr:AddMapResource{ name = "Hazelnuts", object = "HazelnutCrop", host = { "HazelTree" }, amount = 100 }
rttr:AddMapResource{ name = "CrabApples", object = "CrabAppleCrop", host = { "CrabAppleTree" }, amount = 100 }
rttr:AddMapResource{ name = "Dates", object = "DateCrop", host = { "DatePalm" }, amount = 100 }
rttr:AddMapResource{ name = "Olives", object = "OliveCrop", host = { "OliveTree" }, amount = 100 }
rttr:AddMapResource{ name = "BaobabFruits", object = "BaobabCrop", host = { "BaobabTree" }, amount = 100 }
rttr:AddMapResource{ name = "KolaNuts", object = "KolaCrop", host = { "KolaTree" }, amount = 100 }
rttr:AddMapResource{ name = "Peaches", object = "PeachCrop", host = { "PeachTree" }, amount = 100 }
rttr:AddMapResource{ name = "SilkCocoons", object = "SilkCrop", host = { "MulberryTree" }, amount = 100 }
rttr:AddMapResource{ name = "MapleSap", object = "MapleCrop", host = { "SugarMaple" }, amount = 100 }
rttr:AddMapResource{ name = "Pecans", object = "PecanCrop", host = { "PecanTree" }, amount = 100 }
rttr:AddMapResource{ name = "BrazilNuts", object = "BrazilNutCrop", host = { "BrazilNutTree" }, amount = 100 }
rttr:AddMapResource{ name = "CacaoPods", object = "CacaoCrop", host = { "CacaoTree" }, amount = 100 }
rttr:AddMapResource{ name = "Breadfruits", object = "BreadfruitCrop", host = { "BreadfruitTree" }, amount = 100 }
rttr:AddMapResource{ name = "Coconuts", object = "CoconutCrop", host = { "CoconutPalm" }, amount = 100 }
rttr:AddMapResource{ name = "MacadamiaNuts", object = "MacadamiaCrop", host = { "MacadamiaTree" }, amount = 100 }
rttr:AddMapResource{ name = "Wattleseeds", object = "WattleseedCrop", host = { "WattleTree" }, amount = 100 }
rttr:AddMapResource{ name = "Acorns", object = "AcornCrop", host = { "Oak" }, amount = 100 }
-- Säfte und Harze für Klebstoff: Der ResinTapper zapft sie an. Gummi arabicum und Kauriharz sitzen wie das Harz der Kiefer
-- nur an jedem 5. Baum, denn aus diesen Bäumen besteht dort der ganze Wald
rttr:AddMapResource{ name = "GumArabic", object = "GumArabicDeposit", host = { "AcaciaTree" }, amount = 20 }
rttr:AddMapResource{ name = "KauriGum", object = "KauriGumDeposit", host = { "KauriTree" }, amount = 20 }
rttr:AddMapResource{ name = "Latex", object = "LatexDeposit", host = { "RubberTree" }, amount = 100 }
rttr:AddMapResource{ name = "GrassTreeResin", object = "GrassTreeResinDeposit", host = { "GrassTree" }, amount = 100 }

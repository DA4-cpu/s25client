-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

--[[
Gebäude im Zivilisationsmodus.

  rttr:SetBuilding{...}  stellt ein eingebautes Gebäude ein (Holzfäller, Bauernhof, Militärgebäude, Hauptquartier ...).
                         Die Einträge stehen unten im Abschnitt "Eingebaute Gebäude".
  rttr:AddWorkshop{...}  definiert ein neues Gebäude: Werkstatt, Sammler, Plantage, Mine, Bibliothek, Lager oder
                         Militärgebäude. Die Einträge stehen unten im Abschnitt "Werkstätten".
Beide Funktionen verwenden dieselben Felder mit derselben Bedeutung (beschrieben bei rttr:AddWorkshop). Welche Felder
ein eingebautes Gebäude hat, steht bei rttr:SetBuilding.
Änderungen gelten ab dem nächsten Spielstart, Neukompilieren ist nicht nötig.

Zeiten: workTime, waitTime und waitAfterTime zählen in Frames (Spielschritten) wie im Originalspiel. 1 Frame dauert
bei normaler Geschwindigkeit 50 ms, 20 Frames sind 1 Sekunde (workTime = 600 sind 30 Sekunden). Höchstens 65535.
Ablauf eines Arbeitsschritts:
  Arbeiter, die im Gebäude arbeiten (Werkstätten, Minen, Sägewerk, Mühle, Brunnen ...):
    waitTime: er wartet im Gebäude -> workTime: er arbeitet im Gebäude (dabei werden die Eingänge verbraucht) ->
    waitAfterTime: er wartet noch (0 = 1 Frame) -> er trägt das Produkt zur Fahne.
  Sammler und Plantagen (Holzfäller, Steinbruch, Fischer, Förster, Bauernhof, Weinberg, Köhler, Werkstätten mit
  collect oder plant):
    waitTime: er wartet im Gebäude -> er geht zum Objekt -> workTime: er arbeitet am Objekt -> er geht zurück und
    trägt das Produkt zur Fahne. Sie haben kein waitAfterTime.
  Jäger: waitTime, dann die Jagd (Gehen, Schießen und Zerlegen dauern immer gleich lang). Er hat kein workTime und
  kein waitAfterTime.
Das Arbeitstempo (Werkzeugreform, tools.lua) teilt die Zeiten: Tempo 50 = doppelt so lang, Tempo 200 = halb so lang.
Die Arbeit am Objekt draußen dauert immer workTime (sie passt zu den Animationen); dafür ändert sich die Wartezeit
davor so, dass waitTime + workTime zusammen im Tempo länger oder kürzer werden.

===================================================================================================================
rttr:SetBuilding{...}: stellt ein eingebautes Gebäude ein
===================================================================================================================
  name   Bezeichner des eingebauten Gebäudes (Liste unten).
  Alle anderen Felder sind optional; was fehlt, bleibt wie im Originalspiel. Jedes Gebäude darf nur einmal vorkommen.
  Ein Feld, das das Gebäude nicht hat, ist ein Ladefehler (mit Meldung beim Spielstart).
  Die Einträge unten enthalten alle Werte, die zurzeit gelten (die Originalwerte, wo nichts geändert wurde).

  Felder je Gebäude:
    Hauptquartier (Headquarters): nur knowledge, warehouse, porters und dwelling.
    Hafen (HarborBuilding): nur knowledge, warehouse, aiNearBorder und porters. Der Hafen kostet immer 4 Bretter und 6 Steine
      (Expeditionen bringen genau diese Waren mit), seine Baukosten sind deshalb nicht einstellbar.
    Lagerhaus (Storehouse): title, description, size, cost, look, knowledge, aiNearBorder, warehouse,
      porters.
    Militärgebäude (Barracks, Guardhouse, Watchtower, Fortress): title, description, size, cost, look, knowledge,
      military. look muss eines dieser vier sein.
    Eselzucht (DonkeyBreeder), Werft (Shipyard), Katapult (Catapult), Spähturm (LookoutTower), Tempel (Temple):
      nur cost, knowledge, tools, outputRatio, aiNearBorder, enabled, porters, dwelling, jobGroup. Ihre Arbeitsweise, Eingänge und Produkte bleiben vorerst
      wie im Originalspiel.
    Alle anderen (Produktionsgebäude): title, description, size, cost, look, worker, inputs, storage, outputs,
      recipes, inheritProperties, knowledge, tools, outputRatio, workTime, waitTime, waitAfterTime, aiNearBorder
      und höchstens eins von collect, plant und mine (die Arbeitsweise, siehe unten). Dazu capture (Tierzucht), wenn der
      Arbeiter im Gebäude arbeitet.
      Welche davon ein Gebäude hat, hängt von seiner Arbeitsweise ab:
        Sammler (geht zu Objekten und bringt das Produkt): inputs (bei jedem Einsammeln verbraucht), kein
          waitAfterTime, genau ein Produkt in outputs oder eine Gruppe in recipes.
        Plantage (pflanzt und erntet): inputs (bei jedem Pflanzen verbraucht), kein waitAfterTime, ein Produkt in
          outputs, eine Gruppe in recipes oder keins (dann pflanzt sie nur, wie der Förster).
        Arbeiter im Gebäude (Werkstatt, Mine): inputs, outputs (eine Mine genau eins) oder recipes, waitAfterTime.
      Ausnahmen: Der Brunnen (Well) hat kein worker (sein Arbeiter ist der Gehilfe). Der Jäger (Hunter) hat in der
      Arbeitsweise des Originals kein workTime, in jeder anderen braucht er eins. storage haben nur Gebäude mit
      Eingängen. Der Förster (Forester) hat in der Arbeitsweise des Originals keine outputs und kein
      inheritProperties (er pflanzt nur Bäume).

  Felder, die es nur hier gibt oder die hier anders sind:
    worker     stellt den Beruf des Gebäudes ein: worker = { title = "Holzfäller", look = "Woodcutter" }.
               title: Anzeigename des Berufs. look: Grafik, ein eingebauter Beruf (Bezeichner wie bei
               rttr:AddWorkshop). Ein Beruf ist in allen Gebäuden derselbe: Alle vier Minen haben den Beruf Miner.
               Geben zwei Gebäude desselben Berufs verschiedene title oder look an, ist das ein Ladefehler.
    title      Ein englischer Originalname (z.B. "Woodcutter", "Granite mine") wird wie bisher in die Sprache des
               Spiels übersetzt, jeder andere Name steht so da. Das gilt auch für worker.title ("Woodchopper").
    description Ohne description bleibt der übersetzte Hilfetext des Originalspiels.
    size       "small", "medium", "large" oder "mine". "mine" nur bei Minen, Minen nur mit "mine".
    look       Grafik: ein eingebautes Gebäude. Ein Militärgebäude bekommt von look auch die Positionen der Fahnen.
    Arbeitsweise (collect, plant, mine): Jedes Produktionsgebäude kann wie im Originalspiel arbeiten oder eine
               Arbeitsweise von rttr:AddWorkshop bekommen. Höchstens eins der drei Felder:
               Arbeitsweise des Originals: keins der Felder, oder collect = { radius = N } bzw. plant = { radius = N }
                 ohne object (nur bei den Gebäuden, die im Original so arbeiten, siehe unten), bzw. bei den Minen
                 mine = { resource = ... }.
               Sammler: collect = { object = "LoamDeposit", radius = 8 }. Der Arbeiter geht zu einem Objekt aus
                 mapobjects.lua im Umkreis, arbeitet dort workTime, nimmt 1 Einheit und bringt das Produkt (wie bei
                 rttr:AddWorkshop). Die Eingänge des Originals entfallen, eigene inputs sind möglich.
               Plantage: plant = { object = "WheatDeposit", radius = 2 }. Der Arbeiter erntet ausgewachsene Objekte
                 dieser Art im Umkreis (wilde und gepflanzte). Ist keins reif, pflanzt er eins und verbraucht dabei
                 die Eingänge (wie bei rttr:AddWorkshop). Das Objekt braucht growTime in mapobjects.lua.
               Werkstatt: collect = false (Holzfäller, Steinbruch, Fischer, Jäger), plant = false (Förster,
                 Bauernhof, Weinberg, Köhler) oder mine = false (die vier Minen). Der Arbeiter bleibt im Gebäude:
                 waitTime, workTime (dabei werden die Eingänge verbraucht), waitAfterTime, dann bringt er das Produkt
                 zur Fahne. Alle anderen Gebäude arbeiten schon so.
               Mine: mine = { resource = "Copper" } bei einem Gebäude, das im Original keine Mine ist, zusammen mit
                 size = "mine". Ein Gebäude ist genau dann eine Mine, wenn size = "mine" ist: Eine eingebaute Mine,
                 die anders arbeitet, braucht size = "small", "medium" oder "large".
               Eingebaute Objekte (Bäume, Steinhaufen, Fische, Tiere, Getreidefelder, Weinfelder, Meiler) gibt es noch
               nicht als object; sie bleiben bei der Arbeitsweise des Originals ihrer Gebäude.
               Mit einer anderen Arbeitsweise bleiben look und worker, wie sie eingestellt sind. Die Arbeitsanimation
               richtet sich nach worker.look wie bei rttr:AddWorkshop (bei collect und plant beschrieben). Die KI
               behandelt das Gebäude wie eine Werkstatt mit derselben Arbeitsweise. Ist im Umkreis nichts mehr zu
               sammeln, kommt die Meldung wie bei den Werkstätten ("No more Loam Deposit in range"); mit dem Addon
               "Gebäude ohne Rohstoffe abreißen" wird das Gebäude abgerissen.
               So sammelt ein Steinbruch Lehm:
                 rttr:SetBuilding{ name = "Quarry", ..., collect = { object = "LoamDeposit", radius = 8 },
                     outputs = { "Loam" } }
               So wird der Fischer eine Fischzucht (Werkstatt):
                 rttr:SetBuilding{ name = "Fishery", ..., collect = false, inputs = { "Water" }, outputs = { "Fish" } }
    collect    Arbeitsweise des Originals bei Holzfäller (Woodcutter), Steinbruch (Quarry), Fischer (Fishery), Jäger
               (Hunter): collect = { radius = N }, Umkreis in Knoten (1 bis 20), in dem der Arbeiter seine Bäume,
               Steine, Fische bzw. Tiere sucht. Der Holzfäller fällt alle Baumarten mit Holz und bringt das Holz der
               gefällten Art (mapobjects.lua, Bäume); sein Produkt aus outputs bringt er nur bei Arten ohne Holz.
               spare (Holzfäller und Sammler von Kartenobjekten, die keine Gäste sind): eine Liste von Gästen
               (mapobjects.lua, guest = true), z.B. collect = { radius = 6, spare = { "Beehive" } }. Der Arbeiter nimmt
               keinen Wirt, auf dem einer dieser Gäste sitzt (auch wenn der Gast gerade leer ist).
    plant      Arbeitsweise des Originals bei Förster (Forester), Bauernhof (Farm), Weinberg (Vineyard), Köhler
               (Charburner): plant = { radius = N }, Umkreis in Knoten (1 bis 20), in dem der Arbeiter pflanzt (Köhler:
               Meiler anlegt) und erntet.
               Beim Bauernhof und bei jeder Plantage gilt der Umkreis auch für den Förster: Er pflanzt keine Bäume auf
               Plätze, die im Umkreis eines eigenen Bauernhofs oder einer eigenen Plantage Felder werden können.
    mine       Minen (GraniteMine, CoalMine, IronMine, GoldMine): mine = { resource = "Iron" }, das Erz, das die Mine
               abbaut: "Granite", "Coal", "Iron", "Gold" oder ein Erz aus mapobjects.lua (rttr:AddOre). Das Produkt
               steht in outputs: Eine Kohlemine mit resource = "Iron" und outputs = { "Coal" } baut Eisenerz ab und
               bringt Kohle.
    inputs     Eingänge wie bei rttr:AddWorkshop, z.B. inputs = { "Wood" } oder inputs = { { tags = "Food", storage = 6 } },
               auch mit amounts (Menge je Tag): inputs = { { tags = "Animal", amounts = { Pig = 0.5 } } }.
               Ersetzen die Eingänge des Originalspiels. Ohne inputs bleiben die des Originalspiels. inputs = { }
               heißt: keine Eingänge. Jeder Arbeitsschritt braucht von jedem Eingang seine Menge (amount, mit dem
               inputRatio der Werkzeuge), auch in den Minen. Wann verbraucht wird:
                 Arbeiter im Gebäude (Sägewerk, Minen, Brunnen ...): beim Beginn der Arbeit im Gebäude.
                 Sammler (Holzfäller, Steinbruch, Fischer, Jäger und jedes Gebäude mit collect): Er geht nur los, wenn
                 die Waren im Gebäude liegen. Verbraucht werden sie, wenn er etwas eingesammelt hat. War der Weg
                 umsonst, bleiben sie liegen.
                 Förster, Bauernhof, Weinberg: bei jedem Pflanzen (Ernten braucht nichts). Ist unter den Waren, die
                 der Förster verbraucht, ein Setzling (sapling in mapobjects.lua, Bäume), pflanzt er dessen Baumart,
                 sonst eine zufällige Art der Landschaft wie im Original.
                 Köhler: bei jedem Gang, der einen Meiler anlegt oder weiter aufschichtet (im Original abwechselnd mit
                 Holz und mit Getreide; jeder dieser Gänge verbraucht alle Eingänge einmal), nicht beim Abdecken und
                 beim Ernten der Kohle. Die Stufen des Meilers bleiben, wie sie sind.
    storage    Plätze je Eingang (Standard wie im Originalspiel: 6, Abdecker 3). Ein Eingang mit eigenem storage
               (inputs = { { tags = "Food", storage = 6 } }) hat seine eigene Zahl.
    outputs    Produkte wie bei rttr:AddWorkshop (mit steps je Produkt), z.B. outputs = { "Boards" }. Ersetzen die
               Produkte des Originalspiels. Ohne outputs bleiben die des Originalspiels. Sammler, Plantagen und Minen
               haben genau ein Produkt. Mehrere Produkte (z.B. Schlosserei, Waffenschmiede) wählt die
               Gesamtverteilung, auch die Art eines Wissensmediums. "IronShield" ergibt das Schild des
               eigenen Volkes. Ein anderes Produkt als das des Originalspiels trägt der Arbeiter wie ein Träger (die
               Grafik der Ware).
               Wichtig: Jeder Eintrag ist eine Tag-Abfrage. Deshalb tragen die eingebauten Waren, deren Name auch eine
               Warenart ist, eigene Namen (wares.lua): Cobblestones (Tag Stones), IronAxe, IronSaw usw. (Tags Axe,
               Saw ...), IronSword (Sword), IronShield (Shield), LeatherArmor (Armor). "Stones" träfe auch LoamBrick,
               "Axe" auch die Kupfer-, Bronze- und Obsidianäxte.
    recipes    Gruppen aus Eingängen und Produkten wie bei rttr:AddWorkshop (dort beschrieben), statt inputs und
               outputs. Ersetzen Eingänge und Produkte des Originalspiels.
    inheritProperties  wie bei rttr:AddWorkshop, nur zusammen mit outputs im selben Eintrag.
    outputRatio Standard 1. Bedeutung wie bei rttr:AddWorkshop. Ein Holzfäller mit 2 bringt 2 Holz je Baum. Minen und
               Sammler nehmen je Arbeitsschritt genau 1 Einheit ihres Vorkommens, egal wie viele Waren herauskommen:
               Ein Steinbruch mit 2 nimmt 1 Stück vom Steinhaufen und bringt 2 Steine, ein Fischer mit 2 fängt 1 Fisch
               und bringt 2.
    tools      wie bei rttr:AddWorkshop. Ohne tools braucht das Gebäude das Werkzeug, das sein Arbeiter im
               Originalspiel hat (z.B. die Axt), mit baseSpeed = 0; hatte der Arbeiter keins (Mühle, Brunnen,
               Brauerei ...), arbeitet es wie bisher mit Tempo 100.
    enabled    Standard true. enabled = false: Es gibt das Gebäude nicht (weder im Baumenü noch für die KI). So
               ersetzt ein eigenes Gebäude ein eingebautes, z.B. Mine die vier eingebauten Minen. Eine Technologie darf
               es dann nicht freischalten (Fehler beim Laden).
    aiNearBorder Standard wie im Originalspiel: true bei Holzfäller, Steinbruch, Fischer, Minen, Hafen und Katapult,
               sonst false. Militärgebäude darf die KI immer an der Grenze bauen.
    warehouse  nur Lager: warehouse = { capacity = N, mediaFactor = F }, Höchstzahl aller Waren zusammen (1 bis 100000),
               Bedeutung wie bei rttr:AddWorkshop. Ohne warehouse fasst das Lager beliebig viel. Die aufgenommenen
               Waren bleiben wie im Originalspiel (alle Waren und Personen).
               mediaFactor (optional, Standard 0.5): Wissenspunktefaktor, siehe library bei rttr:AddWorkshop.
    porters    Lager und Arbeitsgebäude: So viele Träger stellt das Gebäude höchstens ein (0 bis 50), auch bei
               rttr:AddWorkshop. Ohne Angabe: Hauptquartier 12, andere Lager 6, Arbeitsgebäude nach der Rechnung in
               transport.lua (0 bis 3).
    dwelling   Hauptquartier und Arbeitsgebäude: Hier wohnen Siedler (population.lua), auch bei rttr:AddWorkshop:
                 dwelling = { beds = 2, estate = "Tribesfolk" }
               beds: Betten (1 bis 1000), beim Hauptquartier optional (ohne Angabe so viele wie Siedler zu Beginn).
               estate: Stand aller Bewohner (rttr:AddEstate). Das erste Bett eines Arbeitsgebäudes ist für seinen
               eigenen Arbeiter. Startwerte in Ära 0: klein 2, mittel 4, groß 6 Betten. Ohne Betten sind Gebäude mit
               Hitze, Rauch oder Gestank (Copperworks, PitchBoiler, Composter ...), solche, die mit ihrem Vorkommen
               verschwinden (Quarry, OreCollector, DiggingPit), und die späterer Zeitalter.
    jobGroup   Arbeitsgebäude: Berufsgruppe seiner Arbeiter, auch bei rttr:AddWorkshop: "Land", "Labour", "Craft",
               "Metal", "Learning" oder "Arms". Ein Stand (rttr:AddEstate, jobs) darf nur bestimmte Gruppen ausüben.
               Ohne Angabe darf hier jeder arbeiten. Träger gehören immer zu Labour, egal wo sie angestellt sind.
  Im Zivilisationsmodus wirkungslos: die Addons für die Reichweite von Holzfäller, Förster und Steinmetz (dafür gibt es
  collect und plant).

  Bezeichner der eingebauten Gebäude: Headquarters, Storehouse, HarborBuilding, Barracks, Guardhouse, Watchtower,
  Fortress, LookoutTower, Catapult, Woodcutter, Forester, Sawmill, Quarry, GraniteMine, CoalMine, IronMine, GoldMine,
  Charburner (Köhlerei-Addon), Fishery, Hunter, Well, Farm, Mill, Bakery, PigFarm, Slaughterhouse, Brewery,
  DonkeyBreeder, Vineyard, Winery, Temple (Wein-Addon), Ironsmelter, Metalworks, Armory, Mint, Shipyard, Skinner,
  Tannery, LeatherWorks (Leder-Addon).
  Bezeichner der eingebauten Berufe (für worker.look): Helper, Woodcutter, Fisher, Forester, Carpenter, Stonemason,
  Hunter, Farmer, Miller, Baker, Butcher, Miner, Brewer, PigBreeder, DonkeyBreeder, IronFounder, Minter, Metalworker,
  Armorer, Builder, Planer, Geologist, Shipwright, Scout, CharBurner, Winegrower, Vintner, TempleServant, Skinner,
  Tanner, LeatherWorker.

===================================================================================================================
rttr:AddWorkshop{...}: definiert ein neues Gebäude
===================================================================================================================
  name        Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird in techtree.lua (unlocks), ai.lua und in Spielständen
              verwendet.
  title       Anzeigename
  description optional: Hilfetext
  size        "small", "medium", "large" oder "mine" (Minenplatz im Gebirge, nur zusammen mit mine)
  cost        Baukosten (Pflicht), zwei Formen:
              kurz: cost = { Boards = 2, Stones = 1 }: je Eintrag ein Tag und die Anzahl. Verbaut wird in
                    alphabetischer Reihenfolge der Tags (Lua-Tabellen haben keine Reihenfolge).
              lang: cost = { { tags = "Boards", amount = 2 }, { tags = { "Bretter", "Nadelholz" }, amount = 1 } }:
                    verbaut wird in dieser Reihenfolge. tags ist eine Tag-Abfrage wie bei den Eingängen.
              Jede Ware, die alle Tags eines Eintrags hat, kann dafür geliefert werden, auch gemischt (z.B. Laub- und
              Nadelholzbretter für "Bretter"). Welche passende Ware die Baustelle bekommt, bestimmt die
              Inputverteilung (doc/humankind/DESIGN.md). Höchstens 4 Einträge und höchstens 31 Waren insgesamt je Gebäude.
              Der Bauarbeiter verbaut die Einträge nacheinander. Die erste Hälfte des Baufortschritts zeigt das Gerüst,
              die zweite die Mauern.
              "Boards" ist der Bezeichner der eingebauten Bretter (zugleich ihr Tag). "Stones" ist ein Tag der
              eingebauten Steine (Cobblestones, wares.lua) und jeder Ware mit kind = "Stones" (z.B. LoamBrick). Neue
              Waren zählen dazu, wenn sie diesen Tag haben (z.B. kind = "Boards"), oder man gibt den eingebauten Waren
              mit rttr:SetWare (wares.lua) eine Warenart und fragt nach ihr.
              Beim Abriss mit Rückerstattung (Addon) gibt es von jedem Eintrag die erste passende Ware zurück.
  look        Platzhaltergrafik: Das Gebäude sieht aus wie dieses eingebaute Gebäude (z.B. "Sawmill")
  worker      Arbeiter: { title = "...", look = "Carpenter" }
              Ohne worker, aber mit dwelling ist es ein reines Wohnhaus: Es hat nur title, description, size, cost, look,
              knowledge, aiNearBorder und dwelling (Beispiel: Hut am Ende der Datei).
              look: Platzhaltergrafik (eingebauter Beruf). Jeder Helfer kann ohne Werkzeug Arbeiter einer Werkstatt
              werden. Welche Werkzeuge in der Werkstatt liegen, steht unter tools.
              Eigene Bilder für Gebäude und Arbeiter: Ordner data/RTTR/assets/civ/<name>/,
              siehe data/RTTR/assets/civ/LIESMICH.txt
  inputs      optional: bis zu 20 Eingänge. Jeder Eingang ist ein Platz für alle Waren einer Tag-Abfrage, auch gemischt:
              inputs = { "Wood", { tags = "Food", amount = 1, storage = 6 }, { tags = { "Bretter", "Nadelholz" } } }
              Kurzform: eine Tag-Abfrage ("Wood" oder { "Bretter", "Nadelholz" }) = ein Platz mit amount 1.
              tags     Tag-Abfrage: jede Ware mit allen diesen Tags kann geliefert werden (z.B. "Food": Fisch, Fleisch,
                       Brot, Honig)
              amount   optional (Standard 1): Waren je Arbeitsschritt, auch Kommazahlen. 2 = 2 Waren je Schritt, 0.5 = 1
                       Ware jeden 2. Schritt (der Schritt, der eine Ware anbricht, nimmt sie ganz, der Rest zählt für die
                       nächsten Schritte), 1.5 = abwechselnd 2 und 1. Der Verbrauch hängt nur vom Arbeitsschritt ab, nicht
                       davon, wie viele Waren herauskommen. Werkzeuge in Gebrauch ändern amount mit ihrem inputRatio
                       (tools.lua).
              amounts  optional: eigene Menge für die Waren des Eingangs mit einem bestimmten Tag, statt amount. Jeder
                       Schlüssel ist ein Tag (auch der Name einer Ware), jeder Wert Waren je Arbeitsschritt wie amount:
                       inputs = { { tags = "Fibers", amount = 1, amounts = { Wool = 0.5 } } }
                       Flachs, Hanf usw.: 1 Stück je Schritt; Wolle (Tag Wool): 1 Stück je 2 Schritte.
                       Fehler beim Laden: ein Tag, der keine Ware des Eingangs trifft (Tippfehler), und eine Ware, die
                       zwei Tags aus amounts hat (welche Menge gälte, wäre nicht eindeutig).
                       Werkzeuge ändern jede Menge um ihr inputRatio (tools.lua).
              storage  optional (Standard: storage der Werkstatt): Plätze dieses Eingangs
              surplusOnly optional (Standard false): true = der Eingang nimmt nur Überschuss. Er bestellt und nimmt
                       nur Waren, die die Gesamtverteilung des Spielers gerade nicht will (Zustand "Überschuss" oder vom
                       Spieler angehalten), und nie ein Produkt der Werkstatt selbst. Gibt es keinen Überschuss, wartet
                       die Werkstatt. Ein solcher Eingang fragt nichts an und erzeugt keinen Bedarf; eine Werkstatt mit
                       so einem Eingang hält die Gesamtverteilung nie an. Die KI baut sie nur, um Überschuss zu
                       verwerten. Beispiel Composter: inputs = { { tags = "compostable", surplusOnly = true } }
              Ein Arbeitsschritt beginnt erst, wenn jeder Eingang die Waren für diesen Schritt hat. Aus einem gemischten
              Platz wird die Ware genommen, von der am meisten dort liegt (gleich viele: die zuerst definierte).
              Mit amounts deckt jede Ware ihren Anteil an einem Schritt: Wolle mit 0.5 deckt 2 Schritte, Flachs mit 1
              einen. Ein Schritt nimmt Waren (jeweils die, von der am meisten da ist), bis sie einen Schritt decken;
              was eine Ware über den Schritt hinaus deckt, zählt für die nächsten Schritte, egal welche Ware dann
              genommen wird. Beispiel (Wolle 0.5, Flachs 1), im Platz 1 Flachs und 1 Wolle: Schritt 1 nimmt den Flachs
              (gleich viele, Flachs zuerst definiert), Schritt 2 die Wolle, Schritt 3 braucht nichts (Rest der Wolle).
              Welche der passenden Waren das Gebäude bekommt und wie viel davon, bestimmt die Inputverteilung
              (doc/humankind/DESIGN.md): Jede Ware geht dorthin, wo ohne sie am meisten verloren ginge. Beispiel:
              Papyrus geht zur Papyruspresse, solange die Spinnerei andere Fasern bekommen kann.
  outputs     Liste der Produkte. Jeder Eintrag ist eine Tag-Abfrage (ein Text = ein Tag, eine Liste = alle diese
              Tags), jede Ware, die sie trifft, ist ein Produkt:
              outputs = { "CopperAxe", { "Hammer", "Copper" } }: die Kupferaxt und der Hammer mit dem Tag Copper.
              outputs = { "GeritzterKnochen" }: alle geritzten Knochen (mehrere Produkte mit einem Eintrag).
              Eine Ware darf nur einmal vorkommen. Sammler, Plantagen und Minen haben genau ein Produkt. Ohne
              outputs und recipes: nur eine Bibliothek oder eine Plantage, die nur pflanzt. (Das frühere Feld output gibt es
              nicht mehr: output = "Clay" heißt jetzt outputs = { "Clay" }.)
              Arbeitsschritte je Produkt: { "CopperSword", steps = 1.5 } (Standard 1, mehr als 0 bis 99, auch
              Kommazahlen; trifft der Eintrag mehrere Waren, gilt es für jede). Ein Produkt kostet so viele für dieses Produkt angesparte Arbeitsschritte (siehe
              outputRatio), z.B. outputs = { "CopperSpear", { "CopperSword", steps = 1.5 } }: ein Speer kostet 1
              Schritt, ein Schwert 1.5.
              Erst nach einer Technologie: { "IronPlough", technology = "iron_plough" }. Die Werkstatt stellt das Produkt
              erst her, wenn der Spieler die Technologie erforscht hat (Bezeichner aus techtree.lua). Das
              Forschungsfenster zeigt es bei der Technologie an.
              Soll ein Arbeitsschritt mehrere Produkte zugleich machen (Fleisch und Knochen), gehört das in recipes.
  recipes     Gruppen aus Eingängen und Produkten, statt inputs, outputs und inheritProperties:
              recipes = {
                  { inputs = { "Grain" }, outputs = { "Cow" } },
                  { inputs = { "Grain", { tags = "Bucket", amount = 0.2 } },
                    outputs = { "CowMilk", { "Cow", steps = 3 } } },
              },
              Jeder Arbeitsschritt gehört zu einer Gruppe: Er verbraucht alle Eingänge dieser Gruppe und bringt JEDES
              ihrer Produkte einen Schritt weiter. Im Beispiel macht ein Schritt der ersten Gruppe aus 1 Getreide 1 Kuh.
              Ein Schritt der zweiten macht aus 1 Getreide und 0.2 Eimern 1 Milch und ein Drittel einer Kuh; nach 3
              solchen Schritten ist die Kuh da.
              Mit nur einer Gruppe stellt das Gebäude immer alle ihre Produkte her:
              recipes = { { inputs = { "CornSeed" }, outputs = { "Corn", "CornSeed" } } }.
              inputs   wie oben beschrieben (Tag-Abfragen, amount, amounts, storage, surplusOnly), auch ganz ohne.
                       Gruppen mit denselben Waren teilen sich einen Platz (im Beispiel Grain). Überschneiden sich die
                       Waren nur zum Teil, gehört eine Ware der ersten Gruppe, die sie nennt: Steht erst eine Gruppe mit
                       "Cow" und dann eine mit "Animal", nimmt die zweite alle Tiere außer Kühen. Höchstens 100
                       verschiedene Eingänge und höchstens 200 Gruppen je Gebäude.
                       separate = true  gibt einem Eingang einen eigenen Platz: Er nimmt auch Waren, die eine frühere
                       Gruppe in einem anderen Eingang nimmt. Beispiel WoodWorkshop: Werkzeuge brauchen "fastener"
                       (Seil, Harz, Pech ...), die Fackel { tags = "flammable", separate = true } (Harz, Pech,
                       Birkenrinde ...). Harz kann in beide Plätze geliefert werden.
              outputs  Liste der Produkte, jedes genau eine Ware. Das erste ist das Hauptprodukt (so rechnet die KI).
                       Felder hinter den Tags:
                       steps       Arbeitsschritte je Stück wie bei outputs (Standard 1). Jeder Schritt spart
                                   outputRatio mit dem Bonus der Werkzeuge dafür an: Mit outputRatio 2 entstehen je
                                   Schritt 2 Stück jedes Produkts mit steps = 1.
                       amount      statt steps: feste Menge je Arbeitsschritt, über 0 bis 8, auch Kommazahlen, immer
                                   gleich, egal welcher outputRatio und welche Werkzeuge. 0.9 = 9 von 10 Schritten
                                   bringen eins. Beispiel Küche: { "WoodenBucket", amount = 0.9 }: Der Eimer des Wassers
                                   kommt zurück, 1 von 10 geht kaputt, auch wenn je Schritt 3 Mahlzeiten entstehen.
                       byproduct   byproduct = true: ein Nebenprodukt. Es entsteht wie jedes andere, aber wegen ihm
                                   allein arbeitet das Gebäude nicht. Beispiel CowFarm: { "Manure", amount = 0.25,
                                   byproduct = true }: Sind Kühe und Milch Überschuss, hält sie an, auch wenn Mist fehlt.
                                   Hat der Spieler Mist bestellt, arbeitet sie weiter. Nie das erste Produkt.
                       technology  das Produkt gibt es erst nach dieser Technologie (wie bei outputs), z.B.
                                   { "Bones", technology = "bone_carving" }.
                       tree        nur beim Holzfäller in der Arbeitsweise des Originals: nur wenn er einen Baum dieser
                                   Art gefällt hat, z.B. { "BirchBark", tree = "Birch" }, auch eine Liste
                                   { "Pine", "Fir" } (Baumarten: mapobjects.lua, Bäume).
                       animal      nur beim Jäger in der Arbeitsweise des Originals: nur wenn er ein Tier dieser Art
                                   erlegt hat, z.B. { "WolfSkin", animal = "Wolf" }, auch eine Liste
                                   { "Turkey", "Emu" } (Tierarten: mapobjects.lua, Tiere). Mit steps kommt der Ertrag des
                                   Tiers dazu (yield): Ein Tier mit yield = 3 bringt 3 Stück. Mit amount ist die Menge
                                   fest. Der Jäger jagt nur Tiere, von deren Produkten gerade eins gebraucht wird.
              Mehrere Gruppen (nur Arbeiter im Gebäude): Zu Beginn jedes Arbeitsschritts wählt die Gesamtverteilung die
              Gruppe mit dem höchsten Wert: die Werte der Produkte, die der Schritt bringt, minus die der Waren, die er
              verbraucht. Es kommen nur Gruppen infrage, deren Eingänge im Gebäude liegen und von deren Produkten
              mindestens eins gebraucht wird (kein Überschuss). Eine Gruppe mit einem bestellten Produkt geht vor. Für
              Gruppen, deren Produkte alle Überschuss sind, bestellt das Gebäude keine Waren.
              Das Gebäude hält erst an, wenn alle Produkte aller Gruppen Überschuss sind. Eine Ware, die nur
              zurückkommt, zählt dabei nicht: ein Produkt mit amount, das schon in einem Eingang der Gruppe steckt.
              Beispiel Küche: Der Brunnen macht das Wasser mit einem Eimer, die Küche gibt ihn zurück. Gibt es genug
              Mahlzeiten, hält sie an, auch wenn Eimer gebraucht werden. Das Spiel erkennt solche Waren selbst.
              Zurück kommt die Art, die der Spieler benutzt: Nehmen seine Brunnen auch Kalebassen (Calabash, Tag Bucket),
              kommen WoodenBucket und Calabash im Verhältnis ihres Verbrauchs der letzten 10 Minuten zurück.
              Verschiedene Vorkommen, Pflanzen oder Erze in einem Gebäude (nur rttr:AddWorkshop): Jede Gruppe eines
              Sammlers oder einer Plantage nennt ihr Kartenobjekt (object), jede Gruppe einer Mine ihr Erz (resource).
              Dann bleibt object bzw. resource in collect, plant oder mine weg:
              collect = { radius = 9 },
              recipes = { { object = "CopperDeposit", outputs = { "CopperOre" } },
                          { object = "TinDeposit", outputs = { "TinOre" }, technology = "TinCollector" } },
                Sammler   Vor jedem Gang nimmt er die gewollte Gruppe mit dem höchsten Wert, von der etwas im Umkreis
                          liegt. Werden nur andere Vorkommen gebraucht, wartet er.
                Mine      dasselbe mit den Erzen im Umkreis von 2 Knoten.
                Plantage  Zuerst erntet er reife Felder, deren Ware gebraucht wird. Dann pflanzt er: gewollte Pflanzen, die
                          am Platz wachsen können und deren Eingänge da sind, zuerst die, die der Wirtschaft am meisten
                          bringt (Preis mit dem, was im ganzen Reich schon auf den Feldern steht, mal Ernte im Klima
                          hier). Reife Felder, die niemand braucht, erntet er nur, wenn er sonst nichts zu tun hat; das
                          macht Platz. Er bestellt nur Saatgut für Pflanzen,
                          die im Umkreis wachsen können.
                          wildOnly = true in der Gruppe: Diese Pflanze erntet er nur, wo sie wild steht, er pflanzt sie
                          nie. Die Gruppe hat keine inputs. Beispiel GrainFarm: GrasslandDeposit, aus Gras wird Heu (Hay).
                technology in der Gruppe gilt für jedes ihrer Produkte ohne eigene technology.
              Sonst haben Sammler und Plantagen genau eine Gruppe. Bei einer Plantage und beim Bauernhof verbraucht das Pflanzen
              die Eingänge, das Ernten bringt die Produkte. Beim Sammler verbraucht das Einsammeln die Eingänge.
              Ein Eintrag je Gruppe darf mehrere Wissensmedien treffen
              ({ "Scroll", "Papyrus", steps = 4 }): Der Schritt macht das, was gerade am meisten fehlt, dazu die
              anderen Produkte der Gruppe.
              Wann recipes, wann outputs: Mit outputs wählt das Gebäude je Arbeitsschritt EINS seiner Produkte (die
              Schlosserei eine Axt oder eine Säge). Mit recipes macht es ALLE Produkte der Gruppe.
  outputRatio optional (Standard 1): Waren pro Arbeitsschritt, 0 bis 8, auch Kommazahlen. 0.5 = eine Ware jeden 2.
              Schritt, 2 = zwei Waren je Schritt, 1.5 = abwechselnd 1 und 2.
              Genau: Jedes Produkt hat einen eigenen Sparwert. Zu Beginn jedes Arbeitsschritts wird das Produkt des
              Schritts gewählt (die Sparwerte spielen dabei keine Rolle). Am Ende des Schritts kommt outputRatio auf
              den Sparwert dieses Produkts. Erreicht er die Arbeitsschritte des Produkts (steps in outputs, sonst 1),
              entsteht es, so oft der Sparwert reicht, und die Schritte werden abgezogen. Der Rest bleibt bei diesem
              Produkt, die Sparwerte der anderen Produkte bleiben, wie sie sind.
              Beispiel outputRatio = 1, Speer 1 Schritt, Schwert 1.5: Schritt 1 Schwert gewählt -> Schwert hat 1
              gespart, nichts entsteht. Schritt 2 Speer gewählt -> Speer hat 1, ein Speer entsteht, Speer wieder 0,
              Schwert weiter 1. Schritt 3 Schwert gewählt -> Schwert hat 2, ein Schwert entsteht, 0.5 bleiben beim
              Schwert. Mit outputRatio 2.5 und Speer gewählt: 2 Speere, 0.5 bleiben beim Speer.
              Eine Bestellung (Fenster "Gesamtverteilung") wird erst abgehakt, wenn das Produkt entsteht; Schritte,
              die nur dafür sparen, lassen sie offen.
              Die Eingänge werden in jedem Schritt verbraucht (nur nach ihrem amount, nicht nach dem Ertrag).
              Die Werkzeuge in Gebrauch zählen ihr outputRatio aus tools.lua dazu (0.5 + Werkzeug 1 = 1.5), auch je
              Produkt (es zählt der Bonus für das gewählte Produkt), höchstens 8 insgesamt, mindestens 0. Ein Produkt
              mit Summe 0 wird nicht gewählt; ist die Summe für alle Produkte 0, arbeitet die Werkstatt nicht.
              Minen, Sammler und Plantagen nehmen je Arbeitsschritt
              genau 1 Einheit ihres Erzes bzw. Objekts, egal wie viele Waren herauskommen. Der Arbeiter legt alle
              zusammen an die Fahne, mehr als 8 nacheinander.
              Eingebaute Gebäude: outputRatio in rttr:SetBuilding.
  Mehrere Produkte in outputs: Zu Beginn jedes Arbeitsschritts wählt die Gesamtverteilung (Fenster "Ware distribution")
              eins, gewichtet nach den Werten der Produkte, Bestelltes zuerst (siehe outputRatio).
              Sind alle Produkte Wissensmedien (knowledge in wares.lua mit genau einer Art, z.B. geritzte Knochen für
              LWP, IWP und MWP), macht sie das, wovon der laufenden Forschung am meisten fehlt (Spalte "Needed"). Das
              erkennt das Spiel selbst, outputChoice gibt es nicht mehr.
  inheritProperties  optional (Standard false): Das Produkt hat dieselben Eigenschaften wie die Ware, die zuletzt aus dem
              ersten Eingang verbraucht wurde (z.B. Nadelholz -> Nadelholzbretter). Zu jeder Ware des ersten Eingangs
              muss es genau ein passendes Produkt geben.
  storage     optional (Standard 6): Lagerplätze je Eingang (ein Eingang kann sein eigenes storage haben, siehe inputs)
  library     optional: macht die Werkstatt zur Bibliothek, z.B. library = { capacity = 20 }.
              Eine Bibliothek bestellt alle Wissensmedien (Waren mit knowledge in wares.lua) per Träger, bis capacity
              erreicht ist, und stellt nichts her. Wird sie zerstört, sind die Medien verloren. Ohne inputs, outputs,
              workTime, waitTime und waitAfterTime.
              mediaFactor (optional): Wissenspunktefaktor. Ein eingelagertes Wissensmedium bringt seine Wissenspunkte
              (knowledge in wares.lua) mal diesem Faktor. Standard 1 in Bibliotheken, 0.5 in Lagern. Erlaubt sind 0 bis
              10 mit höchstens einer Nachkommastelle. Eine Ware kann für einzelne Gebäude einen eigenen Faktor haben
              (mediaFactor in wares.lua), er gilt vor dem des Gebäudes.
              Ein neues Medium geht in den Gebäudetyp mit dem höchsten Faktor, der noch Platz hat, bei gleichem Faktor in
              das nächste Gebäude. Eine Bibliothek holt ein Medium nur aus einem Lager, in dem es weniger zählt als in
              ihr. Mit Faktor 0 nimmt sie es nie. Zwischen Lagern wird nicht umgelagert.
              Beispiel: Carved Bone (1 WP) zählt im Lager 0,5, in der Bibliothek 1. Quipu (2 WP) hat in Lagern den
              Faktor 1 und in der Bibliothek 0: Es bleibt im Lager und zählt dort 2.
  collect     optional: macht die Werkstatt zum Sammler wie den Steinbruch. Der Arbeiter geht zu Objekten auf der Karte
              (mapobjects.lua) im Umkreis radius, arbeitet dort workTime Frames und bringt sein Produkt (outputs) nach Hause:
              collect = { object = "LoamDeposit", radius = 8 }.
              object = "stones" sind die Steinhaufen der Karte (wie in world/mapgen.lua), auch in recipes neben anderen
              Vorkommen: recipes = { { object = "stones", outputs = { "Cobblestones" } }, { object = "FlintDeposit", ... } }.
              Mit inputs geht er nur los, wenn die Waren im Gebäude liegen. Verbraucht werden sie, wenn er etwas
              eingesammelt hat (ist das Objekt inzwischen weg, bleiben sie liegen). Beispiel: Der AsphaltDrawer braucht
              je Asphalt einen Eimer, inputs = { "Bucket" }.
              Mehrere Vorkommen: collect ohne object, dafür hat jede Gruppe ihr eigenes (siehe recipes, object).
              Ist object ein Gast (mapobjects.lua, guest = true, z.B. "ResinDeposit"), geht er zu einem Wirt mit diesem
              Gast, nimmt 1 Einheit und lässt den Wirt stehen. Sind alle Gäste im Umkreis gerade leer, wartet er, bis
              sie sich wieder gefüllt haben (das Gebäude ist dann nicht ohne Rohstoffe).
              spare: Gäste, deren Wirte er nicht nimmt (nur wenn object kein Gast ist), z.B.
              collect = { object = "LoamDeposit", radius = 8, spare = { "Beehive" } }.
              Arbeitsanimation je nach worker.look: "Planer" gräbt mit der Schaufel, "Woodcutter" hackt,
              "Farmer" mäht mit der Sense, sonst klopft er wie der Steinmetz.
              Noch wachsende Objekte (von einer Plantage gepflanzt) sammelt er erst, wenn sie ausgewachsen sind.
  plant       optional: macht die Werkstatt zur Plantage wie den Bauernhof, den Förster oder den Köhler. Der Arbeiter
              pflanzt ein Kartenobjekt (mapobjects.lua, braucht dort growTime) im Umkreis radius:
              plant = { object = "PapyrusDeposit", radius = 4 }.
              Gepflanzt wird nur dort, wo das Objekt auch natürlich wächst (Regeln in world/mapgen.lua, aber ohne die
              Zonen), auf freien Plätzen ohne Straße und nicht direkt neben Gebäuden, Feldern und anderen Objekten
              (damit Wege frei bleiben). Fahnen dürfen daneben stehen wie bei Steinen.
              Jedes Pflanzen verbraucht die Eingänge (inputs wie oben), z.B. inputs = { "Water" } zum Gießen.
              Ohne inputs braucht er dafür nichts.
              Mit outputs erntet er außerdem selbst wie der Bauer: ausgewachsene Objekte dieser Art im Umkreis (auch
              natürlich gewachsene), eine Ware pro Gang; Ernten geht vor Pflanzen. Ohne outputs pflanzt er nur (wie der
              Förster), ernten kann dann z.B. ein Sammler (collect).
              Arbeitsanimation beim Pflanzen: worker.look "Farmer" sät, sonst pflanzt er wie der Förster.
              Beim Ernten wie beim Sammler (siehe collect).
              Eigene Bilder fürs Pflanzen: Arbeiter_Pflanzen_<n> (siehe data/RTTR/assets/civ/LIESMICH.txt).
  mine        optional: macht die Werkstatt zur Mine für ein Erz (Granite, Coal, Iron, Gold oder eins aus
              mapobjects.lua, rttr:AddOre): mine = { resource = "Copper" }. Mehrere Erze: mine = { } und je Gruppe
              resource (siehe recipes). Nur mit size = "mine". Der Arbeiter baut wie in den eingebauten Minen
              je Arbeitsschritt eine Einheit des Erzes im Umkreis von 2 Knoten ab. Ist nichts mehr da, kommt die Meldung
              "Diese Mine ist erschöpft". Eingänge wie bei jeder Werkstatt, z.B. Nahrung:
              inputs = { { tags = "Food", storage = 6 } }.
  capture     optional: macht die Werkstatt zur Tierzucht. Sie arbeitet erst, wenn sie ihre Zuchttiere hat:
              capture = { animals = { "WildBoar" }, count = 2, radius = 19, ware = "Pig" }
              animals  Tierarten (mapobjects.lua, Tiere), die der Züchter fängt. Eine Liste: egal welche davon
              count    optional (Standard 2, 1 bis 20): so viele Zuchttiere braucht das Gebäude
              radius   Umkreis in Knoten (1 bis 20), in dem der Züchter Tiere fängt
              ware     Ware, die ein Zuchttier ist. Sie darf kein Eingang des Gebäudes sein
              Ablauf am Beispiel der PigFarm: Liegen 2 Pig in den Lagern des Spielers, bestellt die neue PigFarm sie. Sonst
              geht der Züchter wie der Jäger hinaus, tötet das Wildschwein aber nicht, sondern bringt es mit, zweimal. Danach
              arbeitet die Farm für immer wie jede Werkstatt: Die Zuchttiere bleiben, kein Arbeitsschritt verbraucht sie.
              Eine Folge: Die erste Zucht braucht Wildtiere in der Nähe, jede weitere kann überall stehen, wo 2 Tiere aus
              dem Lager hinkommen. Findet der Züchter lange kein Tier, kommt eine Meldung ("No Wild Boar in range").
              Nur für Werkstätten, deren Arbeiter im Gebäude arbeitet (nicht zusammen mit library, collect, plant, mine).
              Auch bei rttr:SetBuilding möglich (PigFarm).
              Mehrere Tierarten in einem Hof (2027-01-01): breeds statt animals und ware, höchstens 32. Jede Gruppe nennt
              dann mit breed die Ware ihrer Tierart:
              capture = { count = 2, radius = 19, breeds = { { ware = "Cow", animals = { "Aurochs" } },
                                                             { ware = "Zebu", animals = { "IndianAurochs" } } } },
              recipes = { { breed = "Cow", inputs = { "Forage" }, outputs = { "CowMilk" } },
                          { breed = "Zebu", inputs = { { tags = "Forage", amount = 0.6 } }, outputs = { "CowMilk" } } },
              Der Hof hält immer nur eine davon. Vor dem ersten Tier wählt er die, deren Produkte an seinem Platz am
              meisten wert sind, unter denen, von denen count Tiere im Lager liegen oder im Umkreis leben. Braucht 30
              Minuten lang niemand etwas von seiner Art und liegen count Tiere einer anderen, gebrauchten Art im Lager,
              wechselt er. Wie gut eine Art gedeiht, hängt vom Klima ab (climate in wares.lua).
              grazeRadius optional (0 bis 20 Knoten): Die Herde weidet. In der Wartezeit vor dem Arbeitsschritt geht der
              Züchter mit ihr zum nächsten Vorkommen im Umkreis, das seine Tierart frisst (grazes in wares.lua). 1 Ware davon
              ersetzt 1 Ware des Eingangs mit graze = true:
              { breed = "Cow", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } }, ... }
              Ist nichts zu fressen da, nimmt er die Waren des Eingangs aus dem Vorrat. Ein Hof braucht alle drei Angaben:
              grazeRadius, graze und grazes
  warehouse   optional: macht das Gebäude zum Lager statt zur Werkstatt:
              warehouse = { wares = { "Wood", "Stones", "Lehm" }, capacity = 100 }. Dazu optional mediaFactor (siehe
              library).
              wares = die Waren, die es aufnimmt (Tag-Abfragen wie bei inputs). Es nimmt nur diese Waren auf und keine
              Personen, erzeugt keine Gehilfen und hat keinen Arbeiter. Baustellen und Werkstätten holen ihre Waren
              auch von dort.
              capacity = so viele Waren fasst das Lager höchstens (nur Waren, keine Personen). Waren auf dem Weg zum
              Lager zählen schon mit. Ist ein Lager voll, nimmt es keine Waren mehr an; sind alle voll, bleiben die
              Waren an der Fahne ihres Gebäudes liegen, bis ein Abnehmer sie braucht oder wieder Platz ist. Was im
              Lager selbst entsteht (Startvorrat, Werkzeuge zurückkehrender Arbeiter), wird immer eingelagert, auch
              über die Grenze hinaus. Wann eine Fahne voll ist, steht in storage.lua (rttr:SetFlagWorkLimit).
              Ein Lager hat nur name, title, description, size, cost, look, knowledge, aiNearBorder und porters; worker, inputs,
              outputs, workTime usw. sind nicht erlaubt. Die KI baut solche Lager noch nicht.
              Beispiel:
                rttr:AddWorkshop{ name = "WoodYard", title = "Holzlager", size = "medium", cost = { Boards = 3 },
                    look = "Storehouse", warehouse = { wares = { "Wood", "Boards" }, capacity = 100 } }
  military    optional: macht das Gebäude zum Militärgebäude statt zur Werkstatt. Es verhält sich wie die eingebauten
              Militärgebäude: Soldaten besetzen es, es hält das Land im Umkreis radius, es kann angegriffen und erobert
              werden, die Besatzungsregler gelten, Soldaten werden mit Goldmünzen befördert und tragen mit dem
              Leder-Addon Rüstung. Wissenspunkte (knowledge) zählen ab Fertigstellung wie bei allen Gebäuden.
              military = { soldiers = 3, radius = 9, vision = 14, coins = 1, armor = 1 }
              soldiers  größte Besatzung (1 bis 255)
              radius    Landradius in Knoten (1 bis 255)
              vision    optional (Standard radius + 5): Sichtweite in Knoten, vom Gebäude aus gemessen (1 bis 255)
              coins     Plätze für Goldmünzen (0 bis 255; 0 = keine Beförderung in diesem Gebäude)
              armor     optional (Standard wie coins): Plätze für Rüstungen (0 bis 255)
              Die Werte der eingebauten Militärgebäude stehen unten bei rttr:SetBuilding (Barracks, Guardhouse,
              Watchtower, Fortress).
              look muss ein eingebautes Militärgebäude sein (Barracks, Guardhouse, Watchtower oder Fortress): davon
              kommen die Grafik und die Positionen der Fahnen. size "small", "medium" oder "large", nicht "mine".
              Ein Militärgebäude hat nur name, title, description, size, cost, look, knowledge und military; worker,
              inputs, outputs, workTime, waitTime, waitAfterTime, storage, tools, outputRatio, library, collect, plant,
              mine, warehouse und aiNearBorder sind nicht erlaubt (Militärgebäude darf die KI immer an der Grenze
              bauen).
              Im Baumenü steht es je nach size im passenden Reiter und ist nur dort wählbar, wo auch die eingebauten
              Militärgebäude erlaubt sind. Freischalten wie jede Werkstatt über unlocks in techtree.lua.
              KI: Alle Militärgebäude des Spiels (eingebaute und diese) sind nach soldiers sortiert, bei Gleichstand
              nach radius, dann nach der Reihenfolge der Definition (eingebaute zuerst). Die alte KI nimmt ihre Rollen
              aus dieser Reihenfolge: das 1. ist das kleinste, das 2. hat die Rolle der Wachstube, das vorletzte die
              des Wachturms, das letzte ist das größte. Ist das Gebäude einer Rolle noch nicht erforscht, weicht sie
              aus wie bei den eingebauten (z.B. auf das größte erlaubte).
              Beispiel:
                rttr:AddWorkshop{ name = "Palisade", title = "Palisade", size = "small",
                    cost = { BasicBuildingMaterial = 3 }, look = "Barracks", knowledge = { MWP = 1 },
                    military = { soldiers = 3, radius = 9, vision = 14, coins = 1, armor = 1 } }
                Reihenfolge damit: Barracks (2), Palisade (3, Radius 9), Guardhouse (3, Radius 12), Watchtower (6),
                Fortress (9). Die Palisade hat die Rolle der Wachstube. Eine Wachstube baut die alte KI dann nur noch,
                wenn sie an einem Platz, um den fast nichts bebaubar ist, auf das nächstgrößere Gebäude (size)
                umsteigt: das erste in der Reihenfolge, das größer ist (ai/aijh/Jobs.cpp).
  workTime    Arbeitszeit je Arbeitsschritt in Frames (Sammler und Plantagen: am Objekt), 1 bis 65535. Pflicht außer
              bei Bibliothek, Lager und Militärgebäude. Ablauf siehe "Zeiten" oben.
  waitTime    optional (Standard 0, gilt als 1): Wartezeit vor der Arbeit in Frames, 0 bis 65535.
  waitAfterTime optional (Standard 5): Wartezeit nach der Arbeit in Frames, bevor der Arbeiter das Produkt
              herausträgt, 0 bis 65535 (0 = 1 Frame). Nicht bei Sammlern und Plantagen.
  knowledge   optional: Wissenspunkte (WP) des fertigen Gebäudes, z.B. knowledge = { LWP = 1, IWP = 2 }.
              Arten: LWP = Landwirtschaft, IWP = Industrie, MWP = Militär. Fehlende Arten zählen 0, negative Werte sind
              erlaubt (das Katapult hat MWP = -5). Jedes FERTIGE Gebäude bringt seinem Besitzer diese Punkte, solange
              es steht (Baustellen zählen nicht). Gebäude ohne knowledge bringen keine WP.
              Die WP-Kosten der Technologien stehen in techtree.lua unter "knowledge".
  tools       optional, nur mit der Werkzeugreform (tools.lua): Werkzeuge der Werkstatt und ihr Tempo ohne Werkzeug,
              z.B. tools = { baseSpeed = 25, tools = { "Scythe", "Plough" } }. baseSpeed in Prozent (Standard 0 = ohne
              Werkzeug keine Arbeit), tools = Werkzeugtypen als Tag-Abfragen (höchstens 4). Von jedem Typ liegt
              höchstens ein Werkzeug in Gebrauch im Gebäude, dazu höchstens ein Ersatz.
              Eine Ware mit mehreren Werkzeugtypen darf in mehrere Plätze passen: Bei tools = { "Hammer", "Knife" }
              nimmt jeder der beiden Plätze ein eigenes Stück BoneWedge.
              Ohne diese Angabe braucht die Werkstatt kein Werkzeug und arbeitet mit Tempo 100.
  aiNearBorder optional (Standard false): true erlaubt der KI, die Werkstatt in Grenznähe zu bauen (höchstens 4 Knoten
              von einer Landgrenze entfernt). Sonst hält die KI diesen Platz für Militärgebäude frei
              (ai/aijh/AIConstruction.cpp, BORDER_RESERVE_RADIUS). Die eingebauten Gebäude haben aiNearBorder in
              rttr:SetBuilding.

Freischalten: In techtree.lua unter unlocks = { buildings = { "Name" } } eintragen. Wird eine Werkstatt von keiner
Technologie freigeschaltet, ist sie von Anfang an baubar.

WICHTIG für Spielstände: Neue Werkstätten immer hinten anfügen, bestehende nicht löschen, umbenennen oder umsortieren.
Es sind höchstens 128 Werkstätten möglich.

Beispiel (auskommentiert, nur zur Erklärung des Formats, braucht die Beispielwaren aus wares.lua):

rttr:AddWorkshop{
    name = "ExampleWorkshop",
    title = "Beispiel-Werkstatt",
    size = "small",
    cost = { Boards = 2 },
    look = "Woodcutter",
    worker = { title = "Beispiel-Arbeiter", look = "Carpenter" },
    inputs = { "ExampleRaw" },
    outputs = { "ExampleProduct" },
    workTime = 400,
}
]]

-------------------------------------------------------------------------------------------------------------------
-- Eingebaute Gebäude (rttr:SetBuilding)
--
-- Alles, was man braucht, um neue Werkzeuge herzustellen (Holz, Bretter, Stein, Bergbau, Eisenschmelze, Schlosserei),
-- arbeitet auch ohne Werkzeug langsam weiter (baseSpeed = 25). Sonst gäbe es nach dem Bruch des letzten Werkzeugs nie
-- wieder welche.
-------------------------------------------------------------------------------------------------------------------

-------------------------------------------------------------------------------------------------------------------
-- Lager
-------------------------------------------------------------------------------------------------------------------

rttr:SetBuilding{
    name = "Headquarters", -- Hauptquartier
    dwelling = { estate = "Tribesfolk" }, -- so viele Betten wie Siedler zu Beginn (population.lua)
    knowledge = { LWP = 7, IWP = 7, MWP = 7 },
    warehouse = { capacity = 700, mediaFactor = 0.5 }, -- mediaFactor: Wissensmedien zählen hier halb
    porters = 30,
}

rttr:SetBuilding{
    name = "Storehouse", -- Lagerhaus
    title = "Storehouse",
    size = "medium",
    cost = { BasicBuildingMaterial = 6, BasicRoofMaterial = 7 },
    look = "Storehouse",
    aiNearBorder = false,
    knowledge = { LWP = 1, IWP = 1, MWP = 1 },
    warehouse = { capacity = 400, mediaFactor = 0.5 },
    porters = 15,
}

rttr:SetBuilding{
    name = "HarborBuilding", -- Hafen
    aiNearBorder = true,
    knowledge = { LWP = 1, IWP = 1, MWP = 1 },
    warehouse = { capacity = 500, mediaFactor = 0.5 },
    porters = 15,
}

-------------------------------------------------------------------------------------------------------------------
-- Militär
-------------------------------------------------------------------------------------------------------------------

rttr:SetBuilding{
    name = "Barracks", -- Baracke
    title = "Barracks",
    size = "small",
    cost = { { tags = "BasicBuildingMaterial", amount = 3 }, { tags = "BasicRoofMaterial", amount = 2 } },
    look = "Barracks",
    knowledge = { MWP = 1 },
    military = { soldiers = 2, radius = 10, vision = 15, coins = 1, armor = 1 },
}

rttr:SetBuilding{
    name = "Guardhouse", -- Wachstube
    title = "Guardhouse",
    size = "small",
    cost = { { tags = "BasicBuildingMaterial", amount = 5 }, { tags = "BasicRoofMaterial", amount = 3 } },
    look = "Guardhouse",
    knowledge = { MWP = 2 },
    military = { soldiers = 3, radius = 12, vision = 17, coins = 2, armor = 2 },
}

rttr:SetBuilding{
    name = "Watchtower", -- Wachturm
    title = "Watchtower",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, Stones = 4, BasicRoofMaterial = 5 },
    look = "Watchtower",
    knowledge = { MWP = 3 },
    military = { soldiers = 6, radius = 14, vision = 19, coins = 4, armor = 4 },
}

rttr:SetBuilding{
    name = "Fortress", -- Festung
    title = "Fortress",
    size = "large",
    cost = { BasicBuildingMaterial = 5, Stones = 8, BasicRoofMaterial = 6 },
    look = "Fortress",
    knowledge = { MWP = 4 },
    military = { soldiers = 9, radius = 16, vision = 21, coins = 6, armor = 6 },
}

rttr:SetBuilding{
    name = "LookoutTower", -- Spähturm
    jobGroup = "Learning",
    cost = { BasicBuildingMaterial = 4 },
    aiNearBorder = false,
    knowledge = { MWP = 1 },
}

rttr:SetBuilding{
    name = "Catapult", -- Katapult
    jobGroup = "Arms",
    cost = { BasicBuildingMaterial = 4 },
    aiNearBorder = true,
    knowledge = { MWP = -5 },
}

-------------------------------------------------------------------------------------------------------------------
-- Holz, Stein, Bergbau
-------------------------------------------------------------------------------------------------------------------

rttr:SetBuilding{
    name = "Woodcutter", -- Holzfäller
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Woodcutter",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Woodcutter",
    worker = { title = "Woodchopper", look = "Woodcutter" },
    -- Bäume mit einem wilden Bienenstock lässt er stehen (spare)
    collect = { radius = 6, spare = { "Beehive" } },
    -- Er bringt das Holz der gefällten Baumart (mapobjects.lua, Bäume), PineLog nur bei Arten ohne eigenes Holz. Dazu
    -- den Setzling der gefällten Art (der Förster pflanzt ihn wieder) und Rinde, Bast bzw. Sago einzelner Arten. Bäume mit
    -- fellable = false (Obstbäume, RubberTree, GrassTree) fällt er nie
    recipes = {
        { outputs = {
            "PineLog",
            { "PineSapling", tree = "Pine" },
            { "BirchSapling", tree = "Birch" },
            { "OakSapling", tree = "Oak" },
            { "Palm1Sapling", tree = "Palm1" },
            { "Palm2Sapling", tree = "Palm2" },
            { "PineappleSapling", tree = "Pineapple" },
            { "CypressSapling", tree = "Cypress" },
            { "CherrySapling", tree = "Cherry" },
            { "FirSapling", tree = "Fir" },
            { "LindenSapling", tree = "Linden" },
            { "MahoganySapling", tree = "MahoganyTree" },
            { "AcaciaSapling", tree = "AcaciaTree" },
            { "AraucariaSapling", tree = "AraucariaTree" },
            { "SouthernBeechSapling", tree = "SouthernBeech" },
            { "SagoPalmSapling", tree = "SagoPalm" },
            { "KauriSapling", tree = "KauriTree" },
            { "EucalyptusSapling", tree = "EucalyptusTree" },
            { "CiderGumSapling", tree = "CiderGum" },
            { "CypressPineSapling", tree = "CypressPine" },
            { "BirchBark", tree = "Birch" },
            { "LindenBast", tree = "Linden" },
            { "Sago", tree = "SagoPalm" }, -- Stärke aus dem Stamm
        } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Axe" } },
    workTime = 148,
    waitTime = 989,
    aiNearBorder = true,
    knowledge = { IWP = 2 },
}

rttr:SetBuilding{
    name = "Forester", -- Förster
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Forester",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Forester",
    worker = { title = "Tree planter", look = "Forester" },
    plant = { radius = 6 },
    -- Jedes Pflanzen verbraucht einen Setzling, er pflanzt dessen Baumart (mapobjects.lua, Bäume)
    inputs = { "Sapling" },
    tools = { baseSpeed = 100, tools = { "Shovel" } },
    workTime = 66,
    waitTime = 704,
    aiNearBorder = false,
    knowledge = { LWP = 1, IWP = 1 },
}

rttr:SetBuilding{
    name = "Sawmill", -- Sägewerk
    jobGroup = "Craft",
    title = "Sawmill",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "Sawmill",
    worker = { title = "Carpenter", look = "Carpenter" },
    inputs = { "Wood" },
    storage = 6,
    outputs = { "Boards" },
    outputRatio = 2,
    tools = { baseSpeed = 100, tools = { "Saw" } },
    workTime = 479,
    waitTime = 600,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "Quarry", -- Steinbruch: ersetzt durch Quarryy
    enabled = false,
}

rttr:AddWorkshop{
    name = "Quarryy", -- Steinbruch
    jobGroup = "Labour",
    title = "Quarry",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Quarry",
    worker = { title = "Stonemason", look = "Stonemason" },
    collect = { radius = 9 },
    recipes = { 
        { object = "stones", outputs = { "Cobblestones" } }, -- die Steinhaufen der Karte
        { object = "LimeDeposit", outputs = { "Limestone" } },
        { object = "FlintDeposit",outputs = { {"Flint", steps = 1.2} } },
        { object = "ObsidianDeposit", outputs = { { "Obsidian", steps = 1.5 } } },
        { object = "QuartziteDeposit", outputs = { { "Quartzite", steps = 1 } } },
        { object = "JadeDeposit", outputs = { "Jade" } },
        { object = "SoapstoneDeposit", outputs = { "Soapstone" } },
        { object = "GypsumDeposit", outputs = { "Gypsum" } },
    },
    tools = { baseSpeed = 100, tools = { "PickAxe" } },
    workTime = 129,
    waitTime = 925,
    aiNearBorder = true,
    knowledge = { IWP = 2 },
}

rttr:SetBuilding{ name = "GraniteMine", enabled = false } -- Granitmine: ersetzt durch Mine

rttr:SetBuilding{ name = "CoalMine", enabled = false } -- Kohlemine: ersetzt durch Mine

rttr:SetBuilding{ name = "IronMine", enabled = false } -- Eisenmine: ersetzt durch Mine

rttr:SetBuilding{ name = "GoldMine", enabled = false } -- Goldmine: ersetzt durch Mine

rttr:SetBuilding{
    name = "Charburner", -- Köhler (Köhlerei-Addon)
    jobGroup = "Land",
    title = "Charburner",
    size = "large",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "Charburner",
    worker = { title = "Charburner", look = "CharBurner" },
    plant = { radius = 3 },
    inputs = { "Wood", { tags="Fibers", amount = 0.8} },
    storage = 6,
    outputs = { "Coal" },
    outputRatio = 1.2,
    tools = { baseSpeed = 100, tools = { "Shovel" } },
    workTime = 117,
    waitTime = 606,
    aiNearBorder = false,
    knowledge = { IWP = 4 },
}

-------------------------------------------------------------------------------------------------------------------
-- Nahrung und Landwirtschaft
-------------------------------------------------------------------------------------------------------------------

rttr:SetBuilding{
    name = "Fishery", -- Fischer
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Fishery",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Fishery",
    worker = { title = "Fisher", look = "Fisher" },
    collect = { radius = 7 },
    outputs = { "Fish" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "FishingTool", "Boat" } },
    workTime = 729,
    waitTime = 1025,
    aiNearBorder = true,
    knowledge = { LWP = 2 },
}

rttr:SetBuilding{
    name = "Hunter", -- Jäger
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Hunter",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Hunter",
    worker = { title = "Huntsman", look = "Hunter" },
    collect = { radius = 19 },
    -- Je Tier 1 Fleisch und 1 Knochen, bei großen Tieren mehr (yield in mapobjects.lua, rttr:AddAnimal). Dazu die Haut, die
    -- Federn oder das Elfenbein bestimmter Tierarten (animal). Er jagt nur Tiere, von denen gerade etwas gebraucht wird
    recipes = {
        { outputs = {
            "Meat",
            { "Bones", amount = 0.7 },
            { "AnimalTendon", amount = 0.5 },
            { "WolfSkin", animal = "Wolf" },
            { "BearSkin", animal = "Bear" },
            { "BeaverSkin", animal = "Beaver" },
            { "LeopardSkin", animal = "Leopard" },
            { "TigerSkin", animal = "Tiger" },
            { "JaguarSkin", animal = "Jaguar" },
            { "LionSkin", animal = "Lion" },
            { "PossumSkin", animal = "Possum" },
            { "CuscusSkin", animal = "Cuscus" },
            { "CrocodileSkin", animal = "Crocodile" },
            { "KangarooSkin", animal = "Kangaroo" },
            { "ThylacineSkin", animal = "Thylacine" },
            { "Feathers", amount = 2, animal = { "Turkey", "Ostrich", "Emu", "Cassowary", "Moa", "ElephantBird", "GuineaFowl", "Junglefowl",
                                                 "GreylagGoose", "SwanGoose", "MuscovyDuck" } },
            { "Ivory", amount = 2, animal = { "Elephant", "Mammoth", "Mastodon" } }, -- 2 Stoßzähne
        } },
    },
    outputRatio = 0.8,
    tools = { baseSpeed = 100, tools = { "HuntingTool", "Arrow", "Dog" } },-- Arrow sollte als eigenes Verbauchsmaterial für den Bogen zählen
    waitTime = 1400,
    aiNearBorder = false,
    knowledge = { LWP = 2 },
}

rttr:SetBuilding{
    name = "Well", -- Brunnen
    jobGroup = "Labour",
    title = "Well",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Well",
    inputs = {"Bucket"},
    outputs = { "Water" },
    outputRatio = 1,
    workTime = 385,
    waitTime = 300,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 1 },
}

rttr:SetBuilding{ name = "Farm", enabled = false } -- Bauernhof: ersetzt durch GrainFarm

rttr:SetBuilding{
    name = "Mill", -- Mühle
    jobGroup = "Craft",
    title = "Mill",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 2 },
    look = "Mill",
    worker = { title = "Miller", look = "Miller" },
    inputs = { "Grain" },
    storage = 6,
    outputs = { "Flour" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Grindstone", "Cat" } },
    workTime = 470,
    waitTime = 595,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 3 },
}

rttr:SetBuilding{
    name = "Bakery", -- Bäcker
    jobGroup = "Craft",
    title = "Bakery",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2, Stones = 3 },
    look = "Bakery",
    worker = { title = "Baker", look = "Baker" },
    storage = 6,
    recipes = {
        { inputs = { "Flour", { tags = "Water", amount = 0.5 }, { tags = "Firewood", amount = 0.3 } },
          outputs = { "Bread", { "WoodenBucket", amount = 0.4 } } }, -- die Eimer des Wassers kommen zurück, 1 von 5 geht kaputt
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Rollingpin" } },
    workTime = 470,
    waitTime = 600,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 3 },
}

rttr:SetBuilding{
    name = "PigFarm", -- Der PigBreeder fängt erst 2 Wildschweine, dann züchtet er sie (capture)
    jobGroup = "Land",
    title = "Pig farm",
    size = "large",
    cost = { BasicBuildingMaterial = 7, BasicRoofMaterial = 5 },
    look = "PigFarm",
    worker = { title = "Pig breeder", look = "PigBreeder" },
    storage = 6,
    capture = { animals = { "WildBoar" }, count = 2, radius = 19, ware = "Pig" },
    -- Fodder: Getreide oder Eicheln (Acorn). Jeder Hof macht aus 1 Futter 0.25 Mist. Wegen Mist allein arbeitet er nicht (byproduct)
    recipes = { { inputs = { "Fodder", "Water" },
                  outputs = { "Pig", { "WoodenBucket", amount = 0.9 }, { "Manure", amount = 0.25, byproduct = true } } } },
    outputRatio = 2,
    workTime = 390,
    waitTime = 660,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 4 },
}

rttr:SetBuilding{
    name = "Slaughterhouse", -- Fleischerei
    jobGroup = "Craft",
    title = "Slaughterhouse",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 2 },
    look = "Slaughterhouse",
    worker = { title = "Butcher", look = "Butcher" },
    storage = 6,
    -- Je Arbeitsschritt 1 Fleisch und 1 Knochen, dazu von jedem Tier alles andere (2027-01-01). Ein Tier reicht für so viele
    -- Arbeitsschritte, wie es Fleisch gibt: Fleischrind und Kamele 5, Kuh, Büffel und Ochse 4, Zebu, Yak und Pferd 3, Schwein, Esel, Lama und
    -- Rentier 2, Schaf, Ziege und
    -- Alpaka 1. Von den Kleintieren braucht ein Schritt mehrere: 2 Hühner, Gänse oder Meerschweinchen, 3 Kaninchen, 4 Tauben.
    -- Eine Ware gehört der ersten Gruppe, die sie nennt
    recipes = {
        -- Tiere mit Haut: 1 Haut je Rind, eine halbe je Schwein
        { inputs = { { tags = "BeefCattle", amount = 0.2 } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.2 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "Yak", amount = 0.33 } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.33 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        -- Arbeitstiere (Esel, Pferd, Kamele, Lama, Ochse): nur, was niemand zum Tragen braucht (surplusOnly)
        { inputs = { { tags = "Donkey", amount = 0.5, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.5 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.2, byproduct = true } } },
        { inputs = { { tags = "Horse", amount = 0.33, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.33 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "Dromedary", amount = 0.2, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.2 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "BactrianCamel", amount = 0.2, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.2 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "Ox", amount = 0.25, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.25 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "Zebu", amount = 0.33 } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.33 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.2, byproduct = true } } },
        { inputs = { { tags = "HideAnimal", amounts = { Cow = 0.25, Buffalo = 0.25, Pig = 0.5 } } },
          outputs = { "Meat", "Bones", { "Hide", amount = 0.25 }, { "AnimalTendon", amount = 0.5 }, { "Tallow", amount = 0.3, byproduct = true } } },
        -- Tiere mit Fell: 1 Fell je Lama, Rentier, Schaf, Ziege und Alpaka, 1 Fell aus 5 Kaninchen
        { inputs = { { tags = "Reindeer", amount = 0.5 } },
          outputs = { "Meat", "Bones", { "Pelt", amount = 0.5 }, { "AnimalTendon", amount = 0.3 }, { "Tallow", amount = 0.2, byproduct = true } } },
        { inputs = { { tags = "Llama", amount = 0.5, surplusOnly = true } },
          outputs = { "Meat", "Bones", { "Pelt", amount = 0.5 }, { "AnimalTendon", amount = 0.3 }, { "Tallow", amount = 0.2, byproduct = true } } },
        { inputs = { "PeltAnimal" },
          outputs = { "Meat", "Bones", "Pelt", { "AnimalTendon", amount = 0.3 }, { "Tallow", amount = 0.3, byproduct = true } } },
        { inputs = { { tags = "Rabbit", amount = 3 } }, outputs = { "Meat", "Bones", { "Pelt", amount = 0.6 } } },
        -- alle anderen Tiere: Geflügel, Gans, Meerschweinchen und Taube
        { inputs = { { tags = "Animal", amount = 2, amounts = { Pigeon = 4 } } }, outputs = { "Meat", "Bones" } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Cleaver" } },
    workTime = 478,
    waitTime = 600,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 3 },
}

rttr:SetBuilding{
    name = "Brewery", -- Brauerei
    jobGroup = "Craft",
    title = "Brewery",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 5 },
    look = "Brewery",
    worker = { title = "Brewer", look = "Brewer" },
    storage = 6,
    recipes = { { inputs = { "Grain", "Water" }, outputs = { "Beer", { "WoodenBucket", amount = 0.9 } } } },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Cat" } },
    workTime = 530,
    waitTime = 500,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 1, MWP = 1 },
}

rttr:SetBuilding{
    name = "DonkeyBreeder", -- Eselzucht des Originals: ersetzt durch PackAnimalFarm. Ihre Esel liefen auf den Straßen
    enabled = false,
    cost = { BasicBuildingMaterial = 7, BasicRoofMaterial = 5 },
    aiNearBorder = false,
    knowledge = { LWP = 4 },
}

rttr:SetBuilding{
    name = "Vineyard", -- Weinberg (Wein-Addon)
    jobGroup = "Land",
    title = "Vineyard",
    size = "large",
    cost = { BasicBuildingMaterial = 2, BasicRoofMaterial = 2 },
    look = "Vineyard",
    worker = { title = "Winegrower", look = "Winegrower" },
    plant = { radius = 2 },
    storage = 6,
    recipes = { { inputs = { "Wood", "Water" }, outputs = { "Grapes", { "WoodenBucket", amount = 0.9 } } } },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Shovel" } },
    workTime = 117,
    waitTime = 906,
    aiNearBorder = false,
    knowledge = { LWP = 4 },
}

rttr:SetBuilding{
    name = "Winery", -- Winzerei (Wein-Addon)
    jobGroup = "Craft",
    title = "Winery",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 3 },
    look = "Winery",
    worker = { title = "Vintner", look = "Vintner" },
    inputs = { "Grapes" },
    storage = 6,
    outputs = { "Wine" },
    outputRatio = 1,
    workTime = 470,
    waitTime = 595,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { LWP = 3 },
}

-------------------------------------------------------------------------------------------------------------------
-- Metall und Handwerk
-------------------------------------------------------------------------------------------------------------------

rttr:SetBuilding{
    name = "Ironsmelter", -- Eisenschmelze
    jobGroup = "Metal",
    title = "Iron smelter",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 4, Stones = 4 },
    look = "Ironsmelter",
    worker = { title = "Iron founder", look = "IronFounder" },
    inputs = { "IronOre", "Coal" },
    storage = 6,
    outputs = { "Iron" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Crucible", "Bellows" } },
    workTime = 950,
    waitTime = 360,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "Metalworks", -- Schlosserei
    jobGroup = "Metal",
    title = "Metalworks",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 4, Stones = 2 },
    look = "Metalworks",
    worker = { title = "Metalworker", look = "Metalworker" },
    inputs = { "Iron", "Boards" },
    storage = 6,
    outputs = { "IronTongs", "IronHammer", "IronAxe", "IronSaw", "IronPickAxe", "IronShovel", "IronCrucible",
         "IronScythe", "IronCleaver", "IronKnife", { "IronPlough", technology = "iron_plough" },
         { "IronArrow", steps = 0.25 } },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Tongs", "Mold" } },
    workTime = 850,
    waitTime = 500,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "Armory", -- Waffenschmiede
    jobGroup = "Metal",
    title = "Armory",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 5, Stones = 5 },
    look = "Armory",
    worker = { title = "Armorer", look = "Armorer" },
    inputs = { "Iron", "Coal" },
    storage = 6,
    outputs = { "IronSword", "IronShield" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Hammer" } },
    workTime = 940,
    waitTime = 570,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 2 },
}

rttr:SetBuilding{
    name = "Mint", -- Münzprägerei
    jobGroup = "Metal",
    title = "Mint",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 5, Stones = 5 },
    look = "Mint",
    worker = { title = "Minter", look = "Minter" },
    inputs = { { tags = "PreciousMetal", amounts = { SilverOre = 2 } }, "Coal" }, -- 1 Gold oder 2 SilverOre
    storage = 6,
    outputs = { "Coins" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Crucible", "Bellows" } },
    workTime = 1050,
    waitTime = 370,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "Shipyard", -- Werft
    jobGroup = "Metal",
    cost = { BasicBuildingMaterial = 6, BasicRoofMaterial = 6, Rope = 2 },
    tools = { baseSpeed = 100, tools = { "Hammer" } },
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "Temple", -- Tempel (Wein-Addon)
    jobGroup = "Learning",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 6, Stones = 8, Rope = 2 },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Crucible" } },
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

-- Der Skinner (Abdecker) entfällt seit 2027-01-01: Er machte aus einer ganzen Kuh 1 Haut und warf das Fleisch weg. Häute und
-- Felle gibt jetzt das Slaughterhouse zum Fleisch dazu, Robbenhäute bringt der SealHunter
rttr:SetBuilding{ name = "Skinner", enabled = false }

rttr:SetBuilding{
    name = "Tannery",
    jobGroup = "Craft",
    title = "Tannery",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 4 },
    look = "Tannery",
    worker = { title = "Tanner", look = "Tanner" },
    storage = 6,
    recipes = {
        { inputs = { "Skins", "Boards" }, outputs = { "Leather" } },
        { inputs = { "Skins", "Boards", { tags = "Quicklime", amount = 0.5 } }, outputs = { { "Parchment", technology = "parchment" } } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Saw", "Lissoirs" } },
    workTime = 470,
    waitTime = 495,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { IWP = 3 },
}

rttr:SetBuilding{
    name = "LeatherWorks", -- Lederei (Leder-Addon)
    jobGroup = "Craft",
    title = "Leatherworks",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 4 },
    look = "LeatherWorks",
    worker = { title = "Leatherworker", look = "LeatherWorker" },
    inputs = { "Leather" },
    storage = 6,
    outputs = { "LeatherArmor" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Tongs", "Awl" } },
    workTime = 470,
    waitTime = 695,
    waitAfterTime = 5,
    aiNearBorder = false,
    knowledge = { MWP = 3 },
}

-------------------------------------------------------------------------------------------------------------------
-- Werkstätten (rttr:AddWorkshop)
-------------------------------------------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "LoamProcessor",
    jobGroup = "Labour", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Loam Processor",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2  },
    look = "Woodcutter",
    worker = { title = "Loam Processor", look = "Miner" },
    inputs = { "Loam" },
    outputs = { "Clay" },
    outputRatio = 0.5,
    workTime = 740,
}

rttr:AddWorkshop{
    name = "Pottery",
    jobGroup = "Craft", dwelling = { beds = 4, estate = "Tribesfolk" },
    title = "Pottery",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2  },
    look = "Woodcutter",
    worker = { title = "Potter", look = "Miner" },
    recipes = { -- hier sollen noch Amphoren, Krüge, Kannen, Schalen hinzukommen, aber welchen Zweck sollen sie erfüllen?
        { inputs = { "Clay", "Firewood", { tags = "Fibers", amount = 0.6 } }, outputs = { "ClayMold" } },
        { inputs = { "Clay", "Firewood" }, outputs = { "ClayCrucible" } },
        { inputs = { "Clay" }, outputs = { "ClayTablet" } }, -- Tontafel: das Wissensmedium, das am meisten fehlt
    },
    outputRatio = 1,
    workTime = 740,
}

-------------------------------------------------------------------------------
-- Knochen-Kette (Schritt 4a): 1 Knochen -> 1 geritzter Knochen (LWP, IWP oder MWP).
-- Entschieden: kleines Gebäude, Arbeiter mit Beil. Freigeschaltet durch "bone_carving" (techtree.lua).
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "BoneCarver",
    jobGroup = "Craft",
    title = "Bone Carver",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 }, 
    look = "Hunter",      
    worker = { title = "BoneCarver", look = "Butcher" },
    recipes = {
        { inputs = { { tags = "CarvingMaterial", amounts = { Ivory = 0.33, Shell = 2 } } }, outputs = { "GeritzterKnochen" } }, -- Bones, Ivory oder Shell: 1 Ivory reicht für 3 Stück, 2 Shell für 1
        { inputs = { { tags = "Wood", amount = 0.5 }, "Beeswax" }, outputs = { { "WaxTablet", technology = "wax_tablets" } } },
        { inputs = { { tags = "Bones", amount = 2, separate = true  } }, outputs = { { "BoneWedge", steps = 0.5 } } },
        { inputs = { { tags = "Bones", amount = 1, separate = true  }, {tags="Wood", amount = 0.3} }, outputs = { { "BoneSpear" } } },
        { inputs = { { tags = "Bones", amount = 1, separate = true  }, {tags="Wood", amount = 0.3}, {tags="Feathers"} }, outputs = { { "BoneArrow", steps = 0.25 } } },
        { inputs = { { tags = "Bones", amount = 1.5, separate = true  }, {tags="Wood", amount = 0.3} }, outputs = { { "BonePickAxe" } } },
        { inputs = { { tags = "Bones", amount = 1, separate = true  } }, outputs = { { "BoneLissoirs" } } },
        { inputs = { { tags = "Bones", amount = 0.7, separate = true  } }, outputs = { { "BoneAwl" } } },
        { inputs = { { tags = "Bones", amount = 0.5, separate = true  } }, outputs = { { "BoneHook", steps = 2 } } },
    },
    tools = { baseSpeed = 100, tools = { "Cleaver" } },
    workTime = 1000,         
}

rttr:AddWorkshop{
    name = "PapyrusPress",
    jobGroup = "Craft", dwelling = { beds = 4, estate = "Tribesfolk" },
    title = "PapyrusPress",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 2 },
    look = "Slaughterhouse",
    worker = { title = "Presser", look = "Miller" },
    -- Je Arbeitsschritt die Schriftrolle, die am meisten fehlt (sie kostet 4 Schritte)
    recipes = {
        { inputs = { "PapyrusPlant", "Water" },
          outputs = { { "Scroll", "Papyrus", steps = 4 }, { "WoodenBucket", amount = 0.9 } } },
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 300,
    tools = { baseSpeed = 100, tools = { "Press", "Hammer", "Knife", "Rollingpin" } },
    knowledge = { LWP = 1, IWP = 2 },
}
-------------------------------------------------------------------------------
-- Bibliothek (Schritt 4c). Entschieden: mittelgroß, fasst 20 Medien, Arbeiter "Bibliothekar" ohne Werkzeug, erst ab
-- Ära 2 (Technologie "libraries" in techtree.lua).
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "Library",
    jobGroup = "Learning",
    title = "Library",
    size = "large",
    cost = { BasicBuildingMaterial = 7, BasicRoofMaterial = 6, Stones = 6  }, 
    look = "Temple",
    worker = { title = "Librarian", look = "Helper" },
    library = { capacity = 20, mediaFactor = 1 }, -- Wissensmedien zählen hier voll
}

-------------------------------------------------------------------------------
-- Lehmgrube: sammelt Lehmvorkommen (mapobjects.lua) wie der Steinbruch die Steinhaufen.
-- Der Lehmstecher gräbt mit der Schaufel (Grafik-Vorbild: Planierer).
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "DiggingPit", -- Grube für alles, was man mit der Schaufel sticht
    jobGroup = "Labour",
    title = "Digging Pit",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Quarry",
    worker = { title = "Digger", look = "Planer" },
    collect = { radius = 9 },
    recipes = { -- je Gruppe ein Vorkommen. Er holt das, was am meisten gebraucht wird
        { object = "LoamDeposit", outputs = { "Loam" } },
        { object = "PeatDeposit", outputs = { { "Coal", steps = 1.5 } }, technology = "PeatCollector" }, -- Torf
        { object = "GoldPlacerDeposit", outputs = { { "Gold", steps = 2 } } }, -- Flussgold: waschen dauert
        { object = "VolcanicAshDeposit", outputs = { "VolcanicAsh" } }, -- für römischen Beton (ConcreteWorks)
        { object = "OchreDeposit", outputs = { "Ochre" } },
    },
    outputRatio = 0.75,
    tools = { baseSpeed = 100, tools = { "Shovel", "Cart" } },
    workTime = 140,
    waitTime = 540,
    aiNearBorder = true,
    knowledge = { IWP = 1 },
}


rttr:AddWorkshop{
    name = "OreCollector", -- Abbauer für alle Vorkommen, die man mit der Spitzhacke über Tage abbaut
    jobGroup = "Labour",
    title = "Ore Collector",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Quarry",
    worker = { title = "Miner", look = "Miner" },
    collect = { radius = 9 },
    recipes = {
        { object = "CopperDeposit",   outputs = { { "CopperOre", steps = 1.3 } } },
        { object = "TinDeposit",      outputs = { "TinOre" }, technology = "TinCollector" },
        { object = "IronDeposit",     outputs = { "IronOre" } },
        { object = "NativeCopperDeposit", outputs = { "NativeCopper" } }, -- gediegenes Kupfer
        { object = "MeteoriteDeposit", outputs = { "Iron" } }, -- fertiges Eisen ohne Schmelze
    },
    outputRatio = 0.6,
    tools = { baseSpeed = 100, tools = { "PickAxe", "Cart" } },
    workTime = 140,
    waitTime = 540,
    aiNearBorder = true,
    knowledge = { IWP = 1 },
}


-------------------------------------------------------------------------------
-- Kupfermine: baut das Erz Kupfer (mapobjects.lua) ab wie die Eisenmine das Eisenerz.
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "Mine", -- eine Mine für alle Erze
    jobGroup = "Labour",
    title = "Mine",
    size = "mine",
    cost = { BasicBuildingMaterial = 3, Rope = 1 },
    look = "IronMine",
    worker = { title = "Miner", look = "Miner" },
    mine = { },
    recipes = { -- je Gruppe ein Erz. Die Mine fördert, was im Umkreis liegt und am meisten gebraucht wird
        { resource = "Granite", inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "Cobblestones" } },
        { resource = "Coal",    inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "Coal" } },
        { resource = "Iron",    inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "IronOre" } },
        { resource = "Gold",    inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "Gold" } },
        { resource = "Copper",  inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { { "CopperOre", steps = 0.75 } } },
        { resource = "Tin",     inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { { "TinOre", steps = 0.75 } } },
        { resource = "Lime",    inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { { "Limestone", steps = 0.8 } } },
        { resource = "Flint",   inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "Flint" } },
        { resource = "Salt",    inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "Salt" } },
        { resource = "Silver",  inputs = { { tags = "Food", storage = 6 }, { tags = "Wood", amount = 0.5 } }, outputs = { "SilverOre" } },
    },
    outputRatio = 1.2,
    tools = { baseSpeed = 100, tools = { "PickAxe", "Light"} }, -- Stimulant gestrichen: zu unsinnig
    workTime = 583,
    waitTime = 558,
    waitAfterTime = 5,
    aiNearBorder = true,
    knowledge = { IWP = 1 },
}


-- Foodfarmen
rttr:AddWorkshop{
    name = "VegetableFarm", -- Gemüsefelder: ersetzt CabbageFarm, WarrigalGreensFarm, TomatoFarm und PotatoFarm
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Vegetable Farm", -- dazu Tee und Koka, die auch auf dem Feld wachsen
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "Farm",
    worker = { title = "Farmer", look = "Farmer" },
    plant = { radius = 4 },
    recipes = { -- je Pflanze kommt ein Saatgut zurück
        { object = "CabbageDeposit",        inputs = { "CabbageSeed" },        outputs = { "Cabbage", "CabbageSeed" } },
        { object = "WarrigalGreensDeposit", inputs = { "WarrigalGreensSeed" }, outputs = { "WarrigalGreens", "WarrigalGreensSeed" } },
        { object = "TomatoDeposit",         inputs = { "TomatoSeed" },         outputs = { "Tomato", "TomatoSeed" } },
        { object = "PotatoDeposit",         inputs = { "PotatoSeed" },         outputs = { "Potato", "PotatoSeed" } },
        { object = "ChickpeaDeposit",       inputs = { "ChickpeaSeed" },      outputs = { "Chickpea", "ChickpeaSeed" } },
        { object = "YamDeposit",            inputs = { "YamSeed" },           outputs = { "Yam", "YamSeed" } },
        { object = "SoybeanDeposit",        inputs = { "SoybeanSeed" },       outputs = { "Soybean", "SoybeanSeed" } },
        { object = "SquashDeposit",         inputs = { "SquashSeed" },        outputs = { "Squash", "SquashSeed" } },
        { object = "BeanDeposit",           inputs = { "BeanSeed" },          outputs = { "Bean", "BeanSeed" } },
        { object = "CassavaDeposit",        inputs = { "CassavaSeed" },       outputs = { "Cassava", "CassavaSeed" } },
        { object = "TaroDeposit",           inputs = { "TaroSeed" },          outputs = { "Taro", "TaroSeed" } },
        { object = "BananaDeposit",         inputs = { "BananaSeed" },        outputs = { "Banana", "BananaSeed" } },
        { object = "YamDaisyDeposit",       inputs = { "YamDaisySeed" },      outputs = { "YamDaisy", "YamDaisySeed" } },
        { object = "TeaDeposit",            inputs = { "TeaLeavesSeed" },     outputs = { "TeaLeaves", "TeaLeavesSeed" } },
        { object = "CocaDeposit",           inputs = { "CocaLeavesSeed" },    outputs = { "CocaLeaves", "CocaLeavesSeed" } },
        { object = "BottleGourdDeposit",    inputs = { "CalabashSeed" },      outputs = { "Calabash", "CalabashSeed" } }, -- Eimer vom Feld
        { object = "NopalDeposit",          inputs = { "NopalSeed" },         outputs = { "Cochineal", "NopalSeed" } }, -- roter Farbstoff
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Knife" } },
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}


rttr:AddWorkshop{
    name = "GrainFarm", -- Getreidefelder: ersetzt Farm, CornFarm und KangarooGrassFarm
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Grain Farm",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 3 },
    look = "Farm",
    worker = { title = "Farmer", look = "Farmer" },
    plant = { radius = 4 },
    recipes = { -- je Gruppe eine Pflanze. Er pflanzt nur, was am Platz wachsen kann und gebraucht wird
        { object = "WheatDeposit", inputs = { "WheatSeed" }, technology = "agriculture",
          outputs = { { "Wheat", steps = 1 }, { "Thatch", steps = 1 }, { "WheatSeed", steps = 1 } } },
        { object = "CornDeposit", inputs = { "CornSeed" }, outputs = { "Corn", "CornSeed" } }, -- je Pflanze kommt ein Saatgut zurück
        { object = "KangarooGrassDeposit", inputs = { "KangarooGrassSeed" }, outputs = { "KangarooGrass", "KangarooGrassSeed" } },
        { object = "BarleyDeposit", inputs = { "BarleySeed" }, outputs = { "Barley", "BarleySeed" } },
        { object = "RyeDeposit", inputs = { "RyeSeed" }, outputs = { "Rye", "RyeSeed" } },
        { object = "SorghumDeposit", inputs = { "SorghumSeed" }, outputs = { "Sorghum", "SorghumSeed" } },
        { object = "PearlMilletDeposit", inputs = { "PearlMilletSeed" }, outputs = { "PearlMillet", "PearlMilletSeed" } },
        { object = "RiceDeposit", inputs = { "RiceSeed" }, outputs = { "Rice", "RiceSeed" } },
        { object = "FoxtailMilletDeposit", inputs = { "FoxtailMilletSeed" }, outputs = { "FoxtailMillet", "FoxtailMilletSeed" } },
        { object = "QuinoaDeposit", inputs = { "QuinoaSeed" }, outputs = { "Quinoa", "QuinoaSeed" } },
        -- Futter: Luzerne (ein Feld gibt 6 statt 3 Ernten) und Heu. Grasland sät niemand, er mäht nur das wilde (wildOnly)
        { object = "AlfalfaDeposit", inputs = { "AlfalfaSeed" }, outputs = { "Alfalfa", { "AlfalfaSeed", steps = 2 } } },
        { object = "GrasslandDeposit", wildOnly = true, outputs = { { "Hay", steps = 0.5 } } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Scythe" } },
    workTime = 120,
    waitTime = 960,
    knowledge = { LWP = 2 },
}


-- Zuchten
rttr:AddWorkshop{
    name = "SheepFarm",
    jobGroup = "Land", dwelling = { beds = 6, estate = "Tribesfolk" },
    title = "Sheep Farm",
    size = "large",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 3 },
    look = "PigFarm",
    worker = { title = "SheepBreeder", look = "PigBreeder" },
    capture = { count = 2, radius = 19, grazeRadius = 9, breeds = {
        { ware = "Sheep", animals = { "Sheep" } },
        { ware = "Alpaca", animals = { "Vicuna" } },
    } },
    -- Forage: Gras oder Getreide, 2 Hay ersetzen 1 Getreide. Zwei Gruppen wie bei der CowFarm: Schlachtvieh, oder fette Milch
    -- und nebenbei weniger Schafe. Wolle gibt es immer
    recipes = {
        { breed = "Sheep", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Sheep", steps = 2 }, { "SheepWool", steps = 2 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Sheep", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.06 } },
          outputs = { { "RichMilk", steps = 3.33 }, { "Sheep", steps = 6 }, { "SheepWool", steps = 2 }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Alpaka: Wolle wie das Schaf aus halb so viel Futter, aber selten ein Tier
        { breed = "Alpaca", inputs = { { tags = "Forage", amount = 0.5, amounts = { Hay = 1 }, graze = true } },
          outputs = { { "SheepWool", steps = 2 }, { "Alpaca", steps = 6 }, { "Manure", amount = 0.13, byproduct = true } } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Knife", "Dog" } },
    workTime = 120,
    waitTime = 720,
    knowledge = { LWP = 3 },
}

rttr:AddWorkshop{
    name = "CowFarm", -- alle Rinder, auch Ochsen. Ein Hof hält immer nur eine Art (breeds)
    jobGroup = "Land", dwelling = { beds = 6, estate = "Tribesfolk" },
    title = "Cattle Farm",
    size = "large",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 3 },
    look = "PigFarm",
    worker = { title = "Cattle Breeder", look = "PigBreeder" },
    capture = { count = 2, radius = 19, grazeRadius = 9, breeds = {
        { ware = "Cow", animals = { "Aurochs" } },
        { ware = "BeefCattle", animals = { "Banteng", "Gaur" } },
        { ware = "Zebu", animals = { "IndianAurochs" } },
        { ware = "Buffalo", animals = { "WaterBuffalo" } },
        { ware = "Yak", animals = { "WildYak" } },
    } },
    -- Je Art Gruppen: Schlachtvieh, Milch und nebenbei ein Drittel so viele Tiere, oder Ochsen. Die Gesamtverteilung wählt je
    -- Arbeitsschritt die Gruppe, die gerade mehr wert ist. Eine Kuh gibt 4 Fleisch (Slaughterhouse) und kommt deshalb nur
    -- jeden 4. Schritt. Forage: Gras oder Getreide, 2 Hay ersetzen 1 Getreide
    recipes = {
        { breed = "Cow", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Cow", steps = 4 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Cow", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.2 } },
          outputs = { "CowMilk", { "Cow", steps = 12 }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Fleischrind: am meisten Fleisch, keine Milch
        { breed = "BeefCattle", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "BeefCattle", steps = 4 }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Zebu: weniger Milch, dafür fast halb so viel Futter
        { breed = "Zebu", inputs = { { tags = "Forage", amount = 0.6, amounts = { Hay = 1.2 }, graze = true } },
          outputs = { { "Zebu", steps = 5 }, { "Manure", amount = 0.15, byproduct = true } } },
        { breed = "Zebu", inputs = { { tags = "Forage", amount = 0.6, amounts = { Hay = 1.2 }, graze = true }, { tags = "Bucket", amount = 0.12 } },
          outputs = { { "CowMilk", steps = 1.67 }, { "Zebu", steps = 15 }, { "Manure", amount = 0.15, byproduct = true } } },
        -- Wasserbüffel: fette Milch, braucht Wasser
        { breed = "Buffalo", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Water", amount = 0.5 } },
          outputs = { { "Buffalo", steps = 4 }, { "WoodenBucket", amount = 0.45 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Buffalo", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Water", amount = 0.5 }, { tags = "Bucket", amount = 0.14 } },
          outputs = { { "RichMilk", steps = 1.43 }, { "Buffalo", steps = 12 }, { "WoodenBucket", amount = 0.45 }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Yak: Fleisch, fette Milch und etwas Wolle aus dem Hochland
        { breed = "Yak", inputs = { { tags = "Forage", amount = 0.8, amounts = { Hay = 1.6 }, graze = true } },
          outputs = { { "Yak", steps = 5 }, { "SheepWool", steps = 10 }, { "Manure", amount = 0.2, byproduct = true } } },
        { breed = "Yak", inputs = { { tags = "Forage", amount = 0.8, amounts = { Hay = 1.6 }, graze = true }, { tags = "Bucket", amount = 0.08 } },
          outputs = { { "RichMilk", steps = 2.5 }, { "Yak", steps = 15 }, { "SheepWool", steps = 10 }, { "Manure", amount = 0.2, byproduct = true } } },
        -- Ochse: ein angelerntes Zugtier. Aus jeder Rinderart entsteht dieselbe Ware
        { breed = "Cow", technology = "ox_carts", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Ox", steps = 6 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "BeefCattle", technology = "ox_carts", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Ox", steps = 6 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Zebu", technology = "ox_carts", inputs = { { tags = "Forage", amount = 0.6, amounts = { Hay = 1.2 }, graze = true } },
          outputs = { { "Ox", steps = 6 }, { "Manure", amount = 0.15, byproduct = true } } },
        { breed = "Buffalo", technology = "ox_carts", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Water", amount = 0.5 } },
          outputs = { { "Ox", steps = 6 }, { "WoodenBucket", amount = 0.45 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Yak", technology = "ox_carts", inputs = { { tags = "Forage", amount = 0.8, amounts = { Hay = 1.6 }, graze = true } },
          outputs = { { "Ox", steps = 6 }, { "Manure", amount = 0.2, byproduct = true } } },
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 3 },
}

-- Jäger
rttr:AddWorkshop{
    name = "SealHunter",
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "SealHunter",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "Fishery",
    worker = { title = "Huntsman", look = "Hunter" },
    collect = { radius = 6 },
    recipes = {
        { object = "SealColony", outputs = { { "SealSkins", steps = 2 }, { "Meat", steps = 1 }, { "Bones", steps = 2 } } },
        { object = "SeaTurtleColony", outputs = { { "Meat", steps = 3 }, { "Bones", steps = 1  } } }, -- Meeresschildkröten
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Spear", "Boat" } },
    workTime = 120,
    waitTime = 720,
    knowledge = { LWP = 2 },
}

-- Food
rttr:AddWorkshop{
    name = "Kitchen",
    jobGroup = "Craft", dwelling = { beds = 4, estate = "Tribesfolk" },
    title = "Kitchen",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 4 },
    look = "Bakery",
    worker = { title = "Baker", look = "Baker" },
    recipes = {
        { inputs = { { tags = "Ingredient", amount = 2 }, "Water", { tags = "Firewood", amount = 0.3 } },
          outputs = { "Meal", { "WoodenBucket", amount = 0.9 } } },
        { inputs = { { tags = "Milk", amount = 2, amounts = { RichMilk = 1 } }, { tags = "Firewood", amount = 0.3 } }, -- fette Milch zählt doppelt
          outputs = { { "Cheese", steps = 1.5 } } },
        { inputs = { { tags = "Meat", separate = true }, { tags = "Salt", amount = 0.25 } }, outputs = { { "SaltedMeat", steps = 2 } } }, -- pökeln: aus 4 Meat und 1 Salt werden 6, ohne Wasser und Feuerholz
    },
    outputRatio = 3,
    tools = { baseSpeed = 100, tools = { "Knife" } },
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}
-------------------------------------------------------------------------------
-- Papyrusplantage: pflanzt Papyrus (mapobjects.lua) dort, wo er auch natürlich wächst (am Süßwasser mit passenden
-- Temperatur- und Feuchtigkeitswerten, siehe world/mapgen.lua, ohne Zonenbeschränkung), gießt ihn mit Wasser und
-- erntet ihn selbst.
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "FiberFarm", -- Faserpflanzen: ersetzt PapyrusFarm, LinFarm, HempFarm, ReedFarm und die zwei CottonFarm
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Fiber Farm",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "Farm",
    worker = { title = "Farmer", look = "Farmer" },
    plant = { radius = 9 },
    recipes = { -- je Pflanze kommt ein Saatgut zurück
        { object = "PapyrusDeposit", inputs = { "PapyrusSeed" }, outputs = { "PapyrusPlant", "PapyrusSeed" }, technology = "PapyrusFarm" },
        { object = "LinDeposit",  inputs = { "LinSeed" },  outputs = { "Lin", "LinSeed" } },
        { object = "HempDeposit", inputs = { "HempSeed" }, outputs = { "Hemp", "HempSeed" } },
        { object = "ReedDeposit", inputs = { "ReedSeed" }, outputs = { "Reed", "ReedSeed" } },
        { object = "OldWorldCottonDeposit", inputs = { "OldWorldCottonSeed" }, outputs = { "Cotton", "OldWorldCottonSeed" } },
        { object = "NewWorldCottonDeposit", inputs = { "NewWorldCottonSeed" },
          outputs = { { "Cotton", steps = 0.7 }, { "NewWorldCottonSeed", steps = 0.7 } } },
        { object = "AgaveDeposit", inputs = { "AgaveSeed" }, outputs = { "Agave", "AgaveSeed" } },
        { object = "BambooDeposit", inputs = { "BambooSeed" }, outputs = { "Bamboo", "BambooSeed" } }, -- Baumaterial
        { object = "IchuDeposit", inputs = { "IchuSeed" }, outputs = { "Ichu", "IchuSeed" } }, -- Andengras: auch Futter und Dach
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Scythe", "Plough" } },
    workTime = 120,
    waitTime = 720,
    knowledge = { LWP = 2 },
}


rttr:AddWorkshop{
    name = "SpinningMill",
    jobGroup = "Craft", dwelling = { beds = 4, estate = "Tribesfolk" },
    title = "SpinningMill",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Winery",
    worker = { title = "Spinner", look = "Farmer" },
    inputs = { { tags = "Fibers", amount = 1, amounts = { Wool = 0.5 } } }, -- Wolle: 1 Stück je 2 Arbeitsschritte
    outputs = { { "Yarn", steps = 1 } },
    outputRatio = 1,
    workTime = 120,
    waitTime = 400,
    tools = { baseSpeed = 100, tools = { "Spindle" } },
    knowledge = { LWP = 1, IWP = 2 },
}

rttr:AddWorkshop{
    name = "CordageShop",
    jobGroup = "Craft", dwelling = { beds = 6, estate = "Tribesfolk" },
    title = "CordageShop",
    size = "large",
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 3 },
    look = "Vineyard",
    worker = { title = "Spinner", look = "Farmer" },
    recipes = {
        { inputs = { "Yarn" }, outputs = { { "Rope", steps = 2 } } },
        { inputs = { { tags = "Yarn", amount = 2 } }, outputs = { "FishingNet" } },
        { inputs = { { tags = "Yarn", amount = 2 } }, outputs = { { "Quipu", technology = "knotted_records" } } }, -- Knotenschnurbündel
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 200,
    tools = { baseSpeed = 100, tools = { "Spindle" } },
    knowledge = { LWP = 1, IWP = 2 },
}


-- Korbflechter. Körbe sind Transportmittel (transport.lua): Mit einem Korb trägt eine Person mehr
rttr:AddWorkshop{
    name = "BasketWeaver",
    jobGroup = "Craft", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Basket Weaver",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Vineyard",
    worker = { title = "Basket Weaver", look = "Farmer" },
    inputs = { { tags = "Wicker", amount = 2 } }, -- nur Material, das man flechten kann
    outputs = { "Basket" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Knife" } },
    workTime = 700,
    knowledge = { IWP = 1 },
}

-------------------------------------------------------------------------------
-- Werkzeughersteller
-------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "WoodWorkshop",
    jobGroup = "Craft", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "WoodWorkshop",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 3 },
    look = "Sawmill",
    worker = { title = "Metalworker", look = "Metalworker" },
    -- Jedes Produkt hat seine eigene Gruppe: Alle Produkte einer Gruppe entstehen in jedem Arbeitsschritt zusammen
    recipes = {
        { inputs = { { tags = "Wood", amount = 0.3 } }, outputs = { "Rollingpin" } },
        -- Rope ist auch "fastener". Ohne separate nähme dieser Platz das Seil allen Gruppen darunter weg, sie bekämen dann nur
        -- noch Harz, Pech und andere Klebstoffe
        { inputs = { { tags = "Wood", amount = 0.3 }, { tags = "tendon", amount = 0.5, separate = true }, {tags = "Hook" }}, outputs = { "RodAndLine" } },
        { inputs = { { tags = "Wood", amount = 0.3 }, { tags = "tendon", amount = 0.5, separate = true } }, outputs = { "Bow" } },
        { inputs = { "Wood", { tags = "fastener", amount = 0.5 } }, outputs = { "WoodenSpindle" } },
        { inputs = { { tags = "Boards", amount = 0.5 } }, outputs = { "WoodenBucket" } },
        { inputs = { "Wood", { tags = "fastener", amount = 0.5 } }, outputs = { "WoodenHammer" } },
        { inputs = { "Boards", { tags = "fastener", amount = 0.5 } }, outputs = { { "WoodenPress", steps = 3, technology = "wooden_press" } } },
        { inputs = { "Boards", { tags = "fastener", amount = 0.5 } }, outputs = { { "CarryingFrame", technology = "carrying_frames" } } }, -- Tragegestell
        { inputs = { "Boards", { tags = "fastener", amount = 0.5 } }, outputs = { { "Handcart", steps = 2, technology = "handcarts" } } },
        { inputs = { "Boards", { tags = "fastener", amount = 0.33 } }, outputs = { { "Wagon", steps = 3, technology = "ox_carts" } } }, -- Wagen: 3 Bretter und 1 Seil
        -- 2 Fackeln aus 0.3 Holz. Harz, Pech, Teer und Bitumen sind auch "fastener", deshalb ein eigener Platz (separate)
        { inputs = { { tags = "Wood", amount = 0.3 }, { tags = "flammable", amount = 0.5, separate = true } }, outputs = { { "Torch", steps = 0.5 } } },
        { inputs = { "Boards", "Leather" }, outputs = { "Bellows" } },
        { inputs = { "Wood", "Feathers" }, outputs = { { "WoodenArrow", steps = 0.25 } } }, -- 4 Pfeile aus 1 Holz und 1 Bündel Federn
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Saw" } },
    workTime = 700,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "ObsidianWorkshop",
    jobGroup = "Craft", 
    title = "Stone Workshop",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 4 },
    look = "Metalworks",
    worker = { title = "Metalworker", look = "Metalworker" },
    recipes = {
        { inputs = { { tags = "Cobblestones", amount = 0.8 } }, outputs = { "RockWedge" } },
        { inputs = { { tags = "Cobblestones", amount = 0.5 }, {tags = "Wood", amount = 0.5} }, outputs = { "RockSpear" } },
        { inputs = { { tags = "Cobblestones", amount = 1 }, {tags = "Wood", amount = 0.5}, {tags = "Feathers", amount = 1}}, outputs = { {"RockArrow", steps = 0.25} } },
        { inputs = { { tags = "Cobblestones", amount = 0.8 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2}}, outputs = { "RockScythe"} },
        { inputs = { { tags = "Cobblestones", amount = 0.8 }, {tags="Wood", amount=0.25 }, {tags="fastener", amount=0.4}}, outputs = { "RockAxe"} },
        { inputs = { { tags = "Cobblestones", amount = 2 }}, outputs = { "Grindstone"} },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "ObsidianAxe" } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "ObsidianSaw" } },
        { inputs = { { tags = "Obsidian", amount = 1.5 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2} }, outputs = { "ObsidianScythe" } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2} }, outputs = { "ObsidianCleaver" } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2} }, outputs = { "ObsidianSword" } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "ObsidianSpear" } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="Feathers", amount=1} }, outputs = { {"ObsidianArrow", steps = 0.25} } },
        { inputs = { { tags = "Obsidian", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "ObsidianKnife" } },

        { inputs = { { tags = "Flint", amount = 2 } }, outputs = { {"FlintWedge", steps = 0.5} } },
        { inputs = { { tags = "Flint", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "FlintAxe" } },
        { inputs = { { tags = "Flint", amount = 1.5 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2} }, outputs = { "FlintScythe" } },
        { inputs = { { tags = "Flint", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "FlintSpear" } },
        { inputs = { { tags = "Flint", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="Feathers", amount=1} }, outputs = { {"FlintArrow", steps = 0.25} } },

        { inputs = { { tags = "Quartzite", amount = 2 } }, outputs = { {"QuartziteWedge", steps = 0.5} } },
        { inputs = { { tags = "Quartzite", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "QuartziteAxe" } },
        { inputs = { { tags = "Quartzite", amount = 1.5 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.2} }, outputs = { "QuartziteScythe" } },
        { inputs = { { tags = "Quartzite", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="fastener", amount=0.4} }, outputs = { "QuartziteSpear" } },
        { inputs = { { tags = "Quartzite", amount = 1 }, {tags="Wood", amount = 0.2}, {tags="Feathers", amount=1} }, outputs = { {"QuartziteArrow", steps = 0.25} } },

        -- Jade lässt sich nur schleifen: 3 Arbeitsschritte je Werkzeug
        { inputs = { { tags = "Jade", amount = 0.33 } }, outputs = { {"JadeWedge", steps = 3} } },
        { inputs = { { tags = "Jade", amount = 0.33 }, {tags="Wood", amount = 0.07}, {tags="fastener", amount=0.13} }, outputs = { { "JadeAxe", steps = 3 } } },
        { inputs = { "Soapstone" }, outputs = { "SoapstoneMold" } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Grindstone" } }, -- Schleifstein
    workTime = 600,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "Copperworks",
    jobGroup = "Craft",
    title = "Copperworks",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 4, Stones = 4 },
    look = "Metalworks",
    worker = { title = "Metalworker", look = "Metalworker" },
    -- Je Gruppe ein Produkt. Gediegenes Kupfer (NativeCopper) hämmert der Schmied kalt: ohne Coal, aber nur zu einfachen
    -- Formen. Für alles andere muss er Erz schmelzen
    recipes = {
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperTongs" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperHammer" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperAxe" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperSaw" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperPickAxe" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperKnife" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { { "CopperArrow", steps = 0.25 } } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperSword" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperShield" } },
        { inputs = { "CopperOre", "Coal" }, outputs = { "CopperSpear" } },
        { inputs = { "NativeCopper" }, outputs = { "CopperKnife" } },
        { inputs = { "NativeCopper" }, outputs = { "CopperAxe" } },
        { inputs = { "NativeCopper" }, outputs = { "CopperSpear" } },
        { inputs = { "NativeCopper" }, outputs = { { "CopperArrow", steps = 0.25 } } },
    },
    outputRatio = 0.5,
    tools = { baseSpeed = 100, tools = { "Tongs", "Bellows" } },
    workTime = 600,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "AdobeProducer",
    jobGroup = "Craft", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "AdobeProducer",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 2  },
    look = "Skinner",
    worker = { title = "AdobeProducer", look = "Metalworker" },
    inputs = { "Loam", { tags = "Fibers", amount = 0.3 } },
    outputs = { "Adobe" },
    workTime = 700,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "Brickworks",
    jobGroup = "Craft",
    title = "Brickworks",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 4 },
    look = "LeatherWorks",
    worker = { title = "Brickworker", look = "Metalworker" },
    inputs = { "Loam", "Coal" },
    outputs = { "LoamBrick" },
    workTime = 1000,
    knowledge = { IWP = 3 },
}

rttr:AddWorkshop{
    name = "AsphaltDrawer",
    jobGroup = "Labour",
    title = "AsphaltDrawer",
    size = "small",
    cost = { BasicBuildingMaterial = 3 },
    look = "Fishery",
    worker = { title = "AsphaltDrawer", look = "Metalworker" },
    inputs = { "Bucket" }, 
    collect = { object = "AsphaltLake", radius = 9 }, 
    outputs = { "Asphalt" },
    outputRatio = 1,
    workTime = 1200,
    knowledge = { IWP = 1 },
}

rttr:AddWorkshop{
    name = "BitumenProducer",
    jobGroup = "Craft",
    title = "BitumenProducer",
    size = "medium",
    cost = { BasicBuildingMaterial = 1, BasicRoofMaterial = 4 },
    look = "LeatherWorks",
    worker = { title = "BitumenProducer", look = "Metalworker" },
    -- Er leert den Eimer des AsphaltDrawer und gibt ihn zurück; 1 von 10 geht kaputt
    recipes = {
        { inputs = { "Asphalt", "Firewood" }, outputs = { "Bitumen", { "WoodenBucket", amount = 0.9 } } },
    },
    outputRatio = 0.5,
    workTime = 1400,
    knowledge = { IWP = 3 },
}

rttr:AddWorkshop{
    name = "FirewoodSplitter",
    jobGroup = "Labour", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "FirewoodSplitter",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 4 },
    look = "Woodcutter",
    worker = { title = "Woodcutter", look = "Woodcutter" },
    inputs = { "Wood" }, 
    outputs = { "Firewood" },
    outputRatio = 2,
    tools = { baseSpeed = 100, tools = { "Axe" } },
    workTime = 800,
    knowledge = { LWP = 1, IWP = 1 },
}

rttr:AddWorkshop{
    name = "ResinTapper",
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "ResinTapper",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Woodcutter",
    worker = { title = "ResinTapper", look = "Woodcutter" },
    -- Harze und Säfte der Bäume (Gäste, mapobjects.lua), die Bäume bleiben stehen. RubberTree und GrassTree fällt niemand,
    -- deshalb bringt er ihre Setzlinge: bei jedem 8. Arbeitsschritt einen
    collect = { radius = 9 },
    recipes = {
        { object = "ResinDeposit", outputs = { "Resin" } }, -- Kiefer und Tanne
        { object = "GumArabicDeposit", outputs = { "GumArabic" } }, -- Akazie
        { object = "LatexDeposit", outputs = { "Latex", { "RubberSapling", steps = 8 } } },
        { object = "KauriGumDeposit", outputs = { "KauriGum" } },
        { object = "GrassTreeResinDeposit", outputs = { "GrassTreeResin", { "GrassTreeSapling", steps = 8 } } },
    },
    workTime = 140,
    waitTime = 540,
    knowledge = { IWP = 1 },
}

rttr:AddWorkshop{
    name = "HoneyCollector",
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "HoneyCollector",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Hunter",
    worker = { title = "HoneyCollector", look = "Forester" },
    -- Honig aus wilden Bienenstöcken in Laubbäumen (Gast, mapobjects.lua), dazu Bienenwachs
    collect = { object = "Beehive", radius = 8 },
    recipes = { { outputs = { "Honey", "Beeswax" } } },
    workTime = 140,
    waitTime = 540,
    knowledge = { IWP = 1 },
}

rttr:AddWorkshop{
    name = "PitchBoiler",
    jobGroup = "Craft",
    title = "PitchBoiler",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 4 },
    look = "Ironsmelter",
    worker = { title = "PitchBoiler", look = "IronFounder" },
    recipes = {
        { inputs = { "BirchBark", { tags = "Firewood", amount = 0.5 } }, outputs = { "Pitch" } },
        { inputs = { "Softwood", { tags = "Firewood", amount = 0.5 } }, outputs = { "Tar" } },
        { inputs = { "Bones", { tags = "Firewood", amount = 0.5 }, { tags = "Water", amount = 0.5 } },
          outputs = { "BoneGlue", { "WoodenBucket", amount = 0.4 } } }, -- der Eimer des Wassers kommt zurück
    },
    outputRatio = 1,
    workTime = 1000,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "BronzeSmelter",
    jobGroup = "Metal",
    title = "Bronze Smelter",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 6, Stones = 4 },
    look = "Ironsmelter",
    worker = { title = "Iron founder", look = "Minter" },
    inputs = { "CopperOre", "Coal", {tags = "TinOre", amount = 0.2} },
    outputs = { "BronzeIngot" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Crucible", "Bellows" } },
    workTime = 1000,
    knowledge = { IWP = 3 },
}

rttr:AddWorkshop{
    name = "BronzeArmory",
    jobGroup = "Metal",
    title = "Bronze Armory",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 6, Stones = 5 },
    look = "Armory",
    worker = { title = "Armorer", look = "Armorer" },
    inputs = { "BronzeIngot", "Coal"},
    outputs = { "BronzeSword", "BronzeShield", "BronzeSpear" },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Hammer" } },
    workTime = 1000,
    knowledge = { IWP = 2, MWP = 2 },
}

rttr:AddWorkshop{
    name = "Bronzeworks",
    jobGroup = "Metal",
    title = "Bronzeworks",
    size = "medium",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 6, Stones = 5 },
    look = "Metalworks",
    worker = { title = "Armorer", look = "Armorer" },
    inputs = { "BronzeIngot", "Coal"},
    outputs = { "BronzeTongs", "BronzeAxe", "BronzeSaw",  "BronzeHammer", "BronzePickAxe", "BronzeScythe", "BronzeShovel", "BronzeCrucible", "BronzeCleaver",
    "BronzeKnife", "BronzePlough", { "BronzeArrow", steps = 0.25 } }, 
    outputRatio = 0.8,
    tools = { baseSpeed = 100, tools = { "Tongs", "Mold" } },
    workTime = 900,
    knowledge = { IWP = 2, MWP = 2 },
}

rttr:AddWorkshop{
    name = "Composter",
    jobGroup = "Land",
    title = "Composter",
    size = "small",
    cost = { BasicBuildingMaterial = 1, BasicRoofMaterial = 4 },
    look = "Forester",
    worker = { title = "Composter", look = "Forester" },
    inputs = { { tags = "compostable", surplusOnly = true } }, -- nimmt nur Waren, die gerade Überschuss sind (surplusOnly)
    outputs = { "Compost" }, -- Dünger der Plantagen (rttr:SetFertilizer unter dem Composter)
    outputRatio = 0.1,
    --tools = { baseSpeed = 0, tools = { "Scythe" } },
    workTime = 100,
    waitTime = 200,
}

-- rttr:SetFertilizer{ tags = ..., amount = ..., growthSpeed = ..., yield = ..., storage = ... }
--   Dünger: Jedes Gebäude, das ein Kartenobjekt pflanzt (plant, z. B. GrainFarm und VegetableFarm), bekommt
--   einen freiwilligen Eingang dafür. Liegt beim Pflanzen genug Dünger im Gebäude, verbraucht der Arbeiter ihn, und
--   genau dieses Gepflanzte wächst schneller und bringt mehr Ernte. Ohne Dünger pflanzt er wie sonst, das Gebäude
--   wartet nie darauf.
--   tags        = Tag der Ware (oder mehrere, die Ware braucht dann alle), wie bei inputs.
--   amount      = Waren je Pflanzung (Standard 1). 0.5: eine Ware für 2 Pflanzungen, 2: zwei Waren je Pflanzung.
--   growthSpeed = Wachstumstempo mit Dünger (1 bis 10). 1.5: wächst 1,5-mal so schnell, ein Objekt mit growTime = 300
--                 Sekunden (mapobjects.lua, z. B. WheatDeposit) ist dann nach 200 Sekunden ausgewachsen.
--   yield       = Ernte mit Dünger (ab 1, Standard 1). 1.25: Das gedüngte Feld bringt 25 % mehr Produkte. Das Saatgut,
--                 das zurückkommt, bleibt gleich viel.
--   storage     = so viele Waren Dünger lagert jedes dieser Gebäude (Standard 2).
--   Gilt nicht für die Getreidefelder, Weinfelder und Bäume des Originalspiels (plant ohne object).
--   Ohne diesen Aufruf gibt es keinen Dünger.
rttr:SetFertilizer{ tags = "Fertilizer", amount = 1, growthSpeed = 1.5, yield = 1.25, storage = 2 }

-- rttr:SetPlantGrowth{ minYield = ..., bestFields = ... }
--   Wachstum nach Klima bei allen Gebäuden, die ein Kartenobjekt pflanzen (plant, z. B. GrainFarm). Auf jedem Knoten
--   wächst jede Pflanze mit 1 bis 100 %. Dieser Wert kommt aus world/mapgen.lua: rttr:AddMapObjectRule der Pflanze,
--   Temperatur und Feuchtigkeit des Knotens, bei mehreren weights das Produkt ihrer Faktoren. Außerhalb der Grenzen der
--   Regel wächst sie gar nicht. Eine Pflanze ohne weights wächst innerhalb ihrer Grenzen überall mit 100 %.
--   Der Wert wirkt zweimal:
--   1. Zeit: growTime (mapobjects.lua) geteilt durch den Wert. WheatDeposit mit growTime = 300 braucht bei 50 %
--      600 Sekunden.
--   2. Ernte: Sie fällt gleichmäßig vom vollen Wert bei 100 % bis minYield bei 0 %.
--   minYield   = dieser kleinste Anteil der Ernte (0 bis 1, Standard 1: Das Klima ändert nur die Zeit). 0.5: Ein Feld
--                mit 100 % Wachstum bringt 100 % der Produkte, mit 50 % Wachstum 75 %, mit 25 % Wachstum 63 %. Das
--                Saatgut kommt immer voll zurück. Bruchteile werden angespart wie bei outputRatio.
--   bestFields = so viele Knoten zählen, wenn das Spiel bewertet, wie gut eine Pflanze bei einer Plantage wächst (1 bis
--                100, Standard 8): das Mittel der besten 8 freien oder schon bepflanzten Knoten im Umkreis. Danach
--                richten sich die Wahl der Pflanze, die Verteilung des Saatguts und die Prognosen.
rttr:SetPlantGrowth{ minYield = 0.5, bestFields = 8 }

rttr:AddWorkshop{
    name = "LimeKiln", -- Kalkofen: brennt Kalk zu Quicklime (Tannery, ConcreteWorks) und Gips zu Plaster (ConcreteWorks)
    jobGroup = "Craft",
    title = "Lime Kiln",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, Stones = 4 },
    look = "Ironsmelter",
    worker = { title = "Lime Burner", look = "IronFounder" },
    recipes = {
        { inputs = { { tags = "LimeSource", amounts = { Shell = 2 } }, "Firewood" }, outputs = { "Quicklime" } }, -- Limestone oder Muschelschalen
        { inputs = { "Gypsum", { tags = "Firewood", amount = 0.3 } }, outputs = { "Plaster" } }, -- Gips brennt schon bei wenig Hitze
    },
    outputRatio = 1,
    workTime = 900,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "FruitPicker", -- ein Sammler für alle Bäume mit Frucht. Die Bäume bleiben stehen, die Früchte wachsen nach
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Fruit Picker",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Forester",
    worker = { title = "Fruit Picker", look = "Forester" },
    collect = { radius = 9 },
    recipes = { -- je Gruppe eine Frucht (Gäste, mapobjects.lua). Er holt, was am meisten gebraucht wird
        -- Bei jedem 8. Arbeitsschritt bringt er einen Setzling: Der Holzfäller fällt diese Bäume nie. Der Förster pflanzt sie
        -- in der Nähe eines FruitPicker
        { object = "HazelnutCrop", outputs = { "Hazelnut", { "HazelSapling", steps = 8 } } },
        { object = "CrabAppleCrop", outputs = { "CrabApple", { "CrabAppleSapling", steps = 8 } } },
        { object = "DateCrop", outputs = { "Date", { "DatePalmSapling", steps = 8 } } },
        { object = "OliveCrop", outputs = { "Olive", { "OliveSapling", steps = 8 } } },
        { object = "BaobabCrop", outputs = { "BaobabFruit", { "BaobabSapling", steps = 8 } } },
        { object = "KolaCrop", outputs = { "KolaNut", { "KolaSapling", steps = 8 } } },
        { object = "PeachCrop", outputs = { "Peach", { "PeachSapling", steps = 8 } } },
        { object = "SilkCrop", outputs = { "SilkCocoon", { "MulberrySapling", steps = 8 } } },
        { object = "MapleCrop", outputs = { "MapleSyrup", { "SugarMapleSapling", steps = 8 } } },
        { object = "PecanCrop", outputs = { "Pecan", { "PecanSapling", steps = 8 } } },
        { object = "BrazilNutCrop", outputs = { "BrazilNut", { "BrazilNutSapling", steps = 8 } } },
        { object = "CacaoCrop", outputs = { "Cacao", { "CacaoSapling", steps = 8 } } },
        { object = "BreadfruitCrop", outputs = { "Breadfruit", { "BreadfruitSapling", steps = 8 } } },
        { object = "CoconutCrop", outputs = { "Coconut", { "CoconutPalmSapling", steps = 8 } } },
        { object = "MacadamiaCrop", outputs = { "Macadamia", { "MacadamiaSapling", steps = 8 } } },
        { object = "WattleseedCrop", outputs = { "Wattleseed", { "WattleSapling", steps = 8 } } },
        { object = "AcornCrop", outputs = { "Acorn" } }, -- Eicheln: Setzlinge der Eiche bringt der Holzfäller
    },
    outputRatio = 1,
    workTime = 140,
    waitTime = 540,
    knowledge = { LWP = 1 },
}

-- Weitere Zuchten. Jede fängt ihre ersten 2 Tiere selbst oder bekommt 2 aus dem Lager (capture)
rttr:AddWorkshop{
    name = "GoatFarm",
    jobGroup = "Land", dwelling = { beds = 6, estate = "Tribesfolk" },
    title = "Goat Farm",
    size = "medium", -- F-178: Ziegen brauchen weniger Platz als Rinder
    cost = { BasicBuildingMaterial = 5, BasicRoofMaterial = 3 },
    look = "PigFarm",
    worker = { title = "Goat Breeder", look = "PigBreeder" },
    capture = { animals = { "WildGoat" }, count = 2, radius = 19, grazeRadius = 9, ware = "Goat" },
    recipes = { -- Schlachttiere, oder Milch und nebenbei jeden 3. Schritt eine Ziege (wie CowFarm)
        { inputs = { { tags = "Feed", amounts = { Hay = 2 }, graze = true } }, outputs = { "Goat", { "Manure", amount = 0.25, byproduct = true } } }, -- Ziegen fressen alles: Gras, Getreide, Eicheln
        { inputs = { { tags = "Feed", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.2 } },
          outputs = { "CowMilk", { "Goat", steps = 3 }, { "Manure", amount = 0.25, byproduct = true } } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Dog" } },
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 3 },
}

rttr:AddWorkshop{
    name = "PoultryFarm", -- Geflügel: Perlhuhn (Africa), Huhn (Asia), Truthahn (Northamerica), Moschusente (Southamerica), Gans (Europa, Asia)
    jobGroup = "Land", dwelling = { beds = 4, estate = "Tribesfolk" },
    title = "Poultry Farm",
    size = "medium",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 3 },
    look = "PigFarm",
    worker = { title = "Poultry Breeder", look = "PigBreeder" },
    capture = { count = 2, radius = 19, grazeRadius = 9, breeds = {
        { ware = "Poultry", animals = { "GuineaFowl", "Junglefowl", "Turkey", "MuscovyDuck" } },
        { ware = "Goose", animals = { "GreylagGoose", "SwanGoose" } },
    } },
    recipes = {
        { breed = "Poultry", inputs = { "Fodder" }, outputs = { { "Poultry", steps = 0.5 }, { "Feathers", steps = 2 }, "Egg", { "Manure", amount = 0.25, byproduct = true } } },
        -- Gans: dreimal so viele Federn, wenige Eier, frisst Gras
        { breed = "Goose", inputs = { { tags = "Forage", amount = 0.5, amounts = { Hay = 1 }, graze = true } },
          outputs = { { "Feathers", steps = 0.67 }, { "Goose", steps = 2 }, { "Egg", steps = 3.33 }, { "Manure", amount = 0.13, byproduct = true } } },
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}

rttr:AddWorkshop{
    name = "PackAnimalFarm", -- Packtiere (transport.lua). Ersetzt DonkeyFarm und LlamaFarm
    jobGroup = "Land", dwelling = { beds = 6, estate = "Tribesfolk" },
    title = "Pack Animal Farm",
    size = "large",
    cost = { BasicBuildingMaterial = 7, BasicRoofMaterial = 5 },
    look = "DonkeyBreeder",
    worker = { title = "Pack Animal Breeder", look = "DonkeyBreeder" },
    capture = { count = 2, radius = 19, grazeRadius = 9, breeds = {
        { ware = "Donkey", animals = { "WildAss" } },
        { ware = "Horse", animals = { "WildHorse" } },
        { ware = "Dromedary", animals = { "WildDromedary" } },
        { ware = "BactrianCamel", animals = { "WildBactrianCamel" } },
        { ware = "Llama", animals = { "Guanaco" } },
        { ware = "Reindeer", animals = { "Reindeer" } },
    } },
    recipes = {
        { breed = "Donkey", technology = "pack_animals", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, "Water" },
          outputs = { { "Donkey", steps = 2 }, { "WoodenBucket", amount = 0.9 }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Lama: dazu etwas Wolle. Feine Wolle gibt das Alpaka (SheepFarm)
        { breed = "Llama", inputs = { { tags = "Forage", amount = 0.6, amounts = { Hay = 1.2 }, graze = true } },
          outputs = { { "Llama", steps = 4 }, { "SheepWool", steps = 6.67 }, { "Manure", amount = 0.15, byproduct = true } } },
        -- Rentier: Gras oder Flechten
        { breed = "Reindeer", inputs = { { tags = "Forage", amount = 0.8, amounts = { Hay = 1.6 }, graze = true } },
          outputs = { { "Reindeer", steps = 4 }, { "Manure", amount = 0.2, byproduct = true } } },
        -- Pferd: schnell. Stutenmilch
        { breed = "Horse", technology = "pack_animals", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Horse", steps = 5 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Horse", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.06 } },
          outputs = { { "CowMilk", steps = 3.33 }, { "Horse", steps = 15, technology = "pack_animals" }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Dromedar: viel Milch aus der Wüste
        { breed = "Dromedary", technology = "pack_animals", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "Dromedary", steps = 6 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Dromedary", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.16 } },
          outputs = { { "CowMilk", steps = 1.25 }, { "Dromedary", steps = 18, technology = "pack_animals" }, { "Manure", amount = 0.25, byproduct = true } } },
        -- Trampeltier: Milch und Wolle aus der kalten Steppe
        { breed = "BactrianCamel", technology = "pack_animals", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true } },
          outputs = { { "BactrianCamel", steps = 6 }, { "SheepWool", steps = 4 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "BactrianCamel", inputs = { { tags = "Forage", amounts = { Hay = 2 }, graze = true }, { tags = "Bucket", amount = 0.1 } },
          outputs = { { "CowMilk", steps = 2 }, { "BactrianCamel", steps = 18, technology = "pack_animals" }, { "SheepWool", steps = 4 }, { "Manure", amount = 0.25, byproduct = true } } },
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 4 },
}

rttr:AddWorkshop{
    name = "SmallAnimalFarm", -- Meerschweinchen (Southamerica) und Kaninchen (Europa): braucht wenig Platz
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Small Animal Farm",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "PigFarm",
    worker = { title = "Small Animal Breeder", look = "PigBreeder" },
    capture = { count = 2, radius = 19, breeds = {
        { ware = "GuineaPig", animals = { "GuineaPig" } },
        { ware = "Rabbit", animals = { "WildRabbit" } },
    } },
    recipes = { -- fressen Gras und Körner (Feed)
        { breed = "GuineaPig", inputs = { { tags = "Feed", amounts = { Hay = 2 } } }, outputs = { { "GuineaPig", steps = 0.5 }, { "Manure", amount = 0.25, byproduct = true } } },
        { breed = "Rabbit", inputs = { { tags = "Feed", amount = 0.5, amounts = { Hay = 1 } } }, outputs = { { "Rabbit", steps = 0.67 }, { "Manure", amount = 0.13, byproduct = true } } },
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}

rttr:AddWorkshop{
    name = "Dovecote", -- Taubenturm. Um Isfahan standen einst rund 3000, deren Mist Felder düngte
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Dovecote",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 1 },
    look = "PigFarm",
    worker = { title = "Pigeon Breeder", look = "PigBreeder" },
    capture = { animals = { "RockDove" }, count = 2, radius = 19, ware = "Pigeon" },
    -- Mist ist hier ein eigenes Produkt (kein byproduct): Der Turm arbeitet auch nur für Dünger. Tauben suchen ihr Futter selbst
    recipes = { { inputs = { { tags = "Fodder", amount = 0.1 } }, outputs = { { "Pigeon", steps = 3 }, { "Manure", amount = 0.4 } } } },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}

rttr:AddWorkshop{
    name = "Kennel", -- Zwinger: Hunde (Europa, Orient, Asia) und Katzen (Orient, Africa) als Helfer (tools.lua)
    jobGroup = "Land", dwelling = { beds = 2, estate = "Tribesfolk" },
    title = "Kennel",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "PigFarm",
    worker = { title = "Kennel Keeper", look = "PigBreeder" },
    capture = { count = 2, radius = 19, breeds = {
        { ware = "Dog", animals = { "Wolf" } },
        { ware = "Cat", animals = { "Wildcat" } },
    } },
    recipes = {
        { breed = "Dog", inputs = { { tags = "Meat", amount = 0.5 } }, outputs = { { "Dog", steps = 2 }, { "Manure", amount = 0.13, byproduct = true } } },
        { breed = "Cat", inputs = { { tags = "Flesh", amount = 0.25, separate = true } }, outputs = { { "Cat", steps = 2 }, { "Manure", amount = 0.06, byproduct = true } } }, -- Fleisch oder Fisch
    },
    outputRatio = 1,
    workTime = 120,
    waitTime = 1020,
    knowledge = { LWP = 2 },
}

-------------------------------------------------------------------------------------------------------------------
-- Küste, Salz und Beton (2027-01-01, claude/konzept-2026-12-24-neue-vorkommen.md)
-------------------------------------------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "ShoreGatherer", -- sammelt am Ufer, was gerade am meisten gebraucht wird. Alles davon wächst nach
    jobGroup = "Land",
    title = "Shore Gatherer",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 2 },
    look = "Fishery",
    worker = { title = "Shore Gatherer", look = "Forester" },
    collect = { radius = 9 },
    recipes = {
        { object = "MusselBed", outputs = { "Mussel", { "Shell", steps = 2 } } },
        { object = "KelpBed", outputs = { "Kelp" } },
        { object = "GuanoDeposit", outputs = { "Guano" } },
        { object = "DriftwoodPile", outputs = { "Driftwood" } },
        { object = "MurexBed", outputs = { "MurexPurple" } },
        { object = "WildRiceDeposit", outputs = { "WildRice" } },
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Knife" } },
    workTime = 140,
    waitTime = 540,
    aiNearBorder = true,
    knowledge = { LWP = 2 },
}

rttr:AddWorkshop{
    name = "Saltworks", -- drei Wege zum Salz, der vierte ist die Mine (Steinsalz)
    jobGroup = "Labour",
    title = "Saltworks",
    size = "small",
    cost = { BasicBuildingMaterial = 4, BasicRoofMaterial = 2 },
    look = "Fishery",
    worker = { title = "Salter", look = "Planer" },
    collect = { radius = 9 },
    recipes = {
        { object = "SaltPan", outputs = { "Salt" } }, -- Sonne und Wind trocknen es
        { object = "TidePool", inputs = { { tags = "Firewood", amount = 0.5 } }, outputs = { "Salt" } }, -- Meerwasser sieden
        { object = "BrineSpring", inputs = { { tags = "Firewood", amount = 0.25 } }, outputs = { "Salt" } }, -- Sole ist salziger: halb so viel Feuerholz
    },
    outputRatio = 1,
    tools = { baseSpeed = 100, tools = { "Shovel", "Bucket" } },
    workTime = 140,
    waitTime = 540,
    aiNearBorder = true,
    knowledge = { IWP = 2 },
}

rttr:AddWorkshop{
    name = "ConcreteWorks", -- streckt Steine: aus 2 Cobblestones werden 3 Concrete oder 4 RomanConcrete
    jobGroup = "Craft",
    title = "Concrete Works",
    size = "medium",
    cost = { BasicBuildingMaterial = 5, Stones = 4 },
    look = "Metalworks",
    worker = { title = "Concrete Mixer", look = "Builder" },
    recipes = {
        { inputs = { { tags = "Quicklime", amount = 0.5, separate = true }, "VolcanicAsh", { tags = "Rubble", amount = 2 }, { tags = "Water", amount = 0.5 } },
          outputs = { { "RomanConcrete", steps = 0.75 }, { "WoodenBucket", amount = 0.45 } } },
        { inputs = { { tags = "Binder", amounts = { Quicklime = 0.5 }, separate = true }, { tags = "Rubble", amount = 2 }, { tags = "Water", amount = 0.5 } },
          outputs = { "Concrete", { "WoodenBucket", amount = 0.45 } } },
    },
    outputRatio = 3,
    tools = { baseSpeed = 100, tools = { "Shovel", "Cart" } },
    workTime = 600,
    knowledge = { IWP = 3 },
}

-------------------------------------------------------------------------------------------------------------------
-- Wohnhäuser (population.lua)
-------------------------------------------------------------------------------------------------------------------

rttr:AddWorkshop{
    name = "Hut", -- Hütte: das einfachste Haus, ohne Forschung
    title = "Hut",
    description = "Settlers live here. They need food, water and warmth. Well-fed huts bring new settlers.",
    size = "small",
    cost = { BasicBuildingMaterial = 3, BasicRoofMaterial = 2 },
    look = "Woodcutter",
    dwelling = { beds = 8, estate = "Tribesfolk" },
}

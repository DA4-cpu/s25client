--[[
Objekte auf der Karte, die eine Werkstatt einsammeln oder anbauen kann (wie der Steinmetz die Steinhaufen oder der
Bauer das Getreide), z.B. Lehmvorkommen.
rttr:AddMapObject{...}:
  name   Bezeichner. Nur A-Z, a-z, 0-9 und _. Wird in workshops.lua (collect, plant), in mapgen.lua (object) und in
         Karten und Spielständen verwendet.
  title  Anzeigename
  sizes  optional (Standard 6): Anzahl der Größen = Waren in einem vollen Objekt (1 bis 16). Jedes Einsammeln macht es
         eine Größe kleiner, nach der kleinsten verschwindet es.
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
  plantSize optional (Standard: sizes): Größe eines ausgewachsenen gepflanzten Objekts = Waren, die es bringt.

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

rttr:AddMapObject{ name = "LoamDeposit", title = "Lehmvorkommen", sizes = 8, look = "Granite1", tint = 0xC08050 }
rttr:AddMapObject{ name = "LimeDeposit", title = "LimeDeposit", sizes = 8, look = "Granite1", tint = 0x009e1b }

rttr:AddMapObject{ name = "PeatDeposit", title = "PeatDeposit", sizes = 8, look = "Granite1", tint = 0x000000 }

rttr:AddMapObject{ name = "ObsidianDeposit", title = "ObsidianDeposit", sizes = 16, look = "Granite1", tint = 0x4433ff } -- bitt alles nur in eine Zeile schreiben
rttr:AddMapObject{ name = "TinDeposit", title = "TinDeposit", sizes = 16, look = "Granite2", tint = 0x00a9cf }
rttr:AddMapObject{ name = "CopperDeposit", title = "CopperDeposit", sizes = 16, look = "Granite2", tint = 0xffae00 }
rttr:AddMapObject{ name = "IronDeposit", title = "IronDeposit", sizes = 6, look = "Granite2", tint = 0xfc0303 }

rttr:AddMapObject{ name = "AsphaltLake", title = "AsphaltLake", sizes = 16, look = "Granite2", tint = 0x111111 }

rttr:AddMapObject{ name = "ReedDeposit", title = "ReedDeposit", sizes = 3, look = "Granite1", tint = 0x1133ff, growTime = 200, plantSize = 3}
rttr:AddMapObject{ name = "HempDeposit", title = "HempDeposit", sizes = 2, look = "Granite1", tint = 0x198035, growTime = 300, plantSize = 2}
rttr:AddMapObject{ name = "LinDeposit", title = "LinDeposit", sizes = 3, look = "Granite1", tint = 0xf582ff, growTime = 100, plantSize = 3}
rttr:AddMapObject{ name = "PapyrusDeposit", title = "Papyrusvorkommen", sizes = 2, look = "Granite1", tint = 0xc0ba10, growTime = 100, plantSize = 2 }

rttr:AddMapObject{ name = "WheatDeposit", title = "WheatDeposit", sizes = 3, look = "Granite1", tint = 0xb3ff00, growTime = 300, plantSize = 3}
rttr:AddMapObject{ name = "CabbageDeposit", title = "CabbageDeposit", sizes = 2, look = "Granite1", tint = 0x25fad6, growTime = 100, plantSize = 2}
rttr:AddMapObject{ name = "CornDeposit", title = "CornDeposit", sizes = 4, look = "Granite1", tint = 0xb3ff00, growTime = 100, plantSize = 4}
rttr:AddMapObject{ name = "TomatoDeposit", title = "TomatoDeposit", sizes = 2, look = "Granite1", tint = 0xde1414, growTime = 100, plantSize = 2}
rttr:AddMapObject{ name = "PotatoDeposit", title = "PotatoDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 100, plantSize = 2}
rttr:AddMapObject{ name = "KangarooGrassDeposit", title = "KangarooGrassDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 100, plantSize = 2}
rttr:AddMapObject{ name = "WarrigalGreensDeposit", title = "WarrigalGreensDeposit", sizes = 2, look = "Granite1", tint = 0xe0d648, growTime = 150, plantSize = 2}
rttr:AddMapObject{ name = "OldWorldCottonDeposit", title = "OldWorldCottonDeposit", sizes = 3, look = "Granite1", tint = 0xf582ff, growTime = 200, plantSize = 3}
rttr:AddMapObject{ name = "NewWorldCottonDeposit", title = "NewWorldCottonDeposit", sizes = 2, look = "Granite1", tint = 0xf582ff, growTime = 200, plantSize = 2}

-- Gäste (guest = true): Harz an Nadelbäumen, wilde Bienenstöcke in Laubbäumen (Regeln mit host in world/mapgen.lua)
rttr:AddMapObject{ name = "ResinDeposit", title = "ResinDeposit", sizes = 1, look = "Granite1", tint = 0xD09030, guest = true, refill = 180 }
rttr:AddMapObject{ name = "Beehive", title = "Beehive", sizes = 3, look = "Granite2", tint = 0xE0C040, guest = true, refill = 600 }

--Meer
rttr:AddMapObject{ name = "SealColony", title = "SealColony", sizes = 10, look = "Granite1", tint = 0x8658ad, growTime = 300, plantSize = 10 }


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
  look     eingebaute Baumart, deren Bilder die neue Art nutzt (z.B. "Oak"), bis es eigene Bilder gibt. Auch die Tiere im
           Wald richten sich danach (keine bei Palmen und Ananas).
  tint     optional: Die Bilder werden mit dieser Farbe eingefärbt, z.B. 0xC0E0A0. Standard: unverändert
  wood     optional: wie bei rttr:SetTree. Ohne wood bringt der Holzfäller das Produkt aus workshops.lua.
  sapling  optional: wie bei rttr:SetTree. Ohne sapling pflanzt der Förster die Art nie.

WICHTIG für Karten: Neue Baumarten immer hinten anfügen, bestehende nicht löschen, umbenennen oder umsortieren (Karten
speichern die Nummer der Art). Es sind höchstens 246 neue Baumarten möglich.
Ohne Zivilisationsmodus gibt es die neuen Baumarten im Spiel nicht (sie werden beim Laden der Karte weggelassen).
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

rttr:AddOre{ name = "Copper", title = "Kupfer", look = "Iron", tint = 0xC01080 }
rttr:AddOre{ name = "Lime", title = "Lime", look = "Granite", tint = 0x009e1b }
rttr:AddOre{ name = "Tin", title = "Tin", look = "Granite", tint = 0x00a9cf }

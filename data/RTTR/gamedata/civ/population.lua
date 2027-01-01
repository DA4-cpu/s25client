-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- Bevölkerung im Zivilisationsmodus (T18 "Wohnhäuser").
--
-- Jeder Siedler (alle außer Soldaten) wohnt in einer Behausung: im Hauptquartier, in einem Wohnhaus (Hut) oder in einem
-- Arbeitsgebäude mit Betten (dwelling in workshops.lua). Wer keine Arbeit hat, wartet zu Hause, nicht im Lager.
--   Die Behausung bestimmt den Stand. Der Stand bestimmt Bedürfnisse, erlaubte Berufe und den Anteil bei der Verteilung.
--   Erfüllung      eines Bedürfnisses: erfüllt / gebraucht in den letzten 10 Minuten, je Behausung.
--   Zufriedenheit  Durchschnitt aller Erfüllungen nach ihrem Gewicht (weight). Sind mehr Bewohner als Betten da, mal
--                  Betten / Bewohner. Dazu kommen Zuschläge und Abzüge aus Effekten (Arbeitslose).
--   Beispiel       Nahrung 100 % (Gewicht 3), Wasser 50 % (2), Wärme 100 % (1): (300 + 100 + 100) / 6 = 83 %
-- PENDELN (T107)
--   Jeder Arbeiter, Träger und Bauarbeiter arbeitet workMinutes lang. Dann beendet er, was er gerade tut, und geht auf der
--   Straße nach Hause. Dort ruht er sich restTime Sekunden aus und holt danach, was seinem Haushalt fehlt (höchstens
--   maxErrands-mal in einer Pause). Dann geht er zurück. So lange steht seine Arbeit still. Hat das Haus alles, ruht er sich
--   nur aus. Wohnt dort jemand ohne Arbeit, holt der die Waren, und die anderen helfen nur, wenn der Vorrat keine 5 Minuten
--   mehr reicht. Soldaten bleiben in ihrem Gebäude.
--   Beispiel: Das Haus ist 15 Knoten entfernt (15 Sekunden). Ohne Einkauf dauert die Pause 15 + 60 + 15 Sekunden.
--   Waren holen sie auf Straßen aus dem nächsten Lager oder direkt von einer Fahne, an der sie niemandem gehören (höchstens
--   fetchDistance Knoten weit), so viel, wie die Inputverteilung den Haushalten zuteilt. Ein Haus ohne Straße bekommt nichts.
--   Nur zum Trinken am Ufer laufen sie querfeldein. Bewohner des Hauptquartiers nehmen ihre Waren direkt aus seinem Lager und
--   gehen erst los, wenn dort nichts mehr liegt.
--
-- KURVEN
--   Eine Kurve sagt, welcher Wert bei welchem Messwert gilt: { [20] = 0, [70] = 1, [100] = 0.5 }. Links in eckigen Klammern
--   steht der Messwert, rechts das Ergebnis. Dazwischen wird linear gerechnet: 45 ergibt 0.5, 85 ergibt 0.75. Unter dem
--   ersten Punkt gilt dessen Ergebnis, über dem letzten das des letzten. Ein harter Sprung sind zwei Punkte nebeneinander:
--   { [20] = 2, [21] = 1 }. Statt einer Kurve darf eine Zahl stehen.
--   Messwerte:
--     fulfilment    Erfüllung DIESES Bedürfnisses in Prozent (nur bei rttr:AddNeed)
--     temperature, humidity, height   Klima am Haus (0 bis 100). Karten ohne Klima: 50, 50 und 0
--     satisfaction  Zufriedenheit der Behausung in Prozent
--     crowding      Bewohner / Betten in Prozent (0 bis 1000)
--     unemployed    Siedler ohne Arbeit in Prozent aller Siedler, Mittel der letzten 10 Minuten
--     homeless      Siedler ohne Bett in Prozent aller Siedler
--
-- rttr:AddEffect{ ... }   ein Effekt: Er sagt nur, WAS er macht. Wann und wie stark er wirkt, steht bei den Bedürfnissen
--                         und bei rttr:SetPopulation. Jeder Effekt steht einmal hier, alle Bedürfnisse dürfen ihn nutzen.
--   name        so heißt er in effects = { ... }, title: Anzeigename
--   kind        was sein Wert bedeutet:
--     "population"    Faktor für die Zahl der Bewohner in 10 Minuten. Über 1 kommen neue Siedler, unter 1 sterben welche. Alle
--                     Bedürfnisse werden malgenommen. 8 Bewohner: Faktor 1.25 sind 2 neue, Faktor 0.6 sind 3 Tote.
--                     Nahrung 1.2 und Wärme 0.5 ergeben 0.6
--     "consumption"   Faktor für amount: So viel mal schneller wird es verbraucht
--     "slots"         so viele Plätze müssen für 100 % gefüllt sein (0.1 bis 20). Jede Ware füllt nur ihre eigenen Plätze
--                     (slots in wares.lua). Bei 2 Plätzen reicht Firewood allein nur für 50 %, mit WolfSkin sind es 100 %
--     "satisfaction"  Zuschlag auf die Zufriedenheit: Wert mal bonus Prozentpunkte. Unter 0 ein Abzug
--     "workSpeed"     Faktor für das Arbeitstempo der Bewohner (1.25 = 125 %)
--     "growthBrake"   Faktor (0 bis 1) nur für das Wachstum über 1. Er tötet nie. Aus 1.25 wird mit 0.8 der Faktor 1.2, mit
--                     zwei Bremsen von 0.8 der Faktor 1.16
--   bonus       nur bei "satisfaction": Prozentpunkte beim Wert 1 (1 bis 100, Standard 100)
--   default     optional: Wert für alle Bedürfnisse, die ihn nicht nennen
--
-- rttr:AddNeed{ ... }     ein Bedürfnis
--   name        Bezeichner, title: Anzeigename
--   wares       Waren, die es erfüllen. Jeder Eintrag ist eine Tag-Abfrage ("Food"). Was 1 Stück bringt und wie viele Plätze es
--               füllt, steht an der Ware in wares.lua: kind = { { "Food", gives = 0.5, slots = 0.5 } }
--               Dieselbe Ware darf bei mehreren Bedürfnissen stehen. Dann erfüllt 1 Stück alle zugleich, jedes mit seinem
--               gives. Beispiel für später: Ein Wintermantel gibt Kleidung und Wärme.
--   amount      Einheiten, die ein Siedler in 10 Minuten braucht
--   weight      Gewicht in der Zufriedenheit (Standard 1). Luxus: weight = 0 und ein Effekt mit kind = "satisfaction". Dann
--               bringt er Zufriedenheit dazu, und sein Fehlen kostet nichts
--   drink       optional: Trinken am Ufer eines Flusses oder Sees bringt so viele Einheiten je Gang (Meerwasser zählt nicht)
--   bring       optional, nur mit drink: Soldaten dürfen ihr Gebäude nicht verlassen. Gibt es in den Lagern keine der Waren,
--               bringt ihnen ein Siedler auf einem Gang so viele Einheiten vom Ufer (Standard: so viel wie drink)
--   returns     optional: { ware = "WoodenBucket", amount = 0.9 }: So oft kommt je verbrauchtem Stück diese Ware zurück
--   priceRise   optional: Wie steil der Preis dieser Waren steigt, wenn sie fehlen (0.5 bis 5 in halben Schritten, Standard 1).
--               Der Preis wächst mit der Knappheit hoch priceRise. Beispiel: Es fehlt die Hälfte. Mit 1 kostet die Ware
--               doppelt so viel, mit 2.5 kostet sie 5.7-mal so viel. 2.5 passt zu den Getreidepreisen, die Gregory King und
--               Charles Davenant um 1700 für schlechte Ernten schätzten: 50 % weniger Getreide, 5.5-facher Preis
--   deathText   Satz für die Meldung, wenn es jemanden tötet, z. B. "3 settlers died of hunger."
--   effects     Name des Effekts und eine oder mehrere Kurven, ihre Ergebnisse werden malgenommen. Dazu optional
--               strength: Kurven von 0 bis 1, wie stark er zählt. Bei 0 wirkt er nicht. Beispiel Wärme: Ganz ohne Wärme ist
--               der Faktor 0.75, bei Temperatur 0 zählt das ganz, bei 16 zur Hälfte (0.87), ab 33 gar nicht (1)
--
-- rttr:AddEstate{ ... }   ein Stand
--   rank        "lower", "middle" oder "upper"
--   share       Faktor bei der Verteilung knapper Waren (Standard 1)
--   needs       seine Bedürfnisse (höchstens einmal jedes)
--   jobs        "all" oder eine Liste von Berufsgruppen: Land, Labour, Craft, Metal, Learning, Arms. Zu welcher Gruppe ein
--               Gebäude gehört, steht in workshops.lua (jobGroup). Träger, Bauarbeiter und Planierer gehören zu Labour,
--               Geologen und Späher zu Learning, Soldaten zu Arms.
--
-- rttr:SetPopulation{ ... }   Regeln
--   effects     Effekte, die in allen Behausungen gelten, wie bei rttr:AddNeed (nicht consumption, slots und fulfilment)
--   urgency     So viele Mal so viel wie der Grundwert ist auch das letzte fehlende Stück noch wert: Haushalte kommen bei
--               Mangel vor den Werkstätten. Sie sollen nicht zwingend vor den Werkstätten kommen. Werkstätte sind auch wichtig
--   workMinutes Minuten Arbeit bis zur nächsten Pause (1 bis 120)
--   restTime    Sekunden Ruhe zu Hause (0 bis 600)
--   maxErrands  so viele Gänge macht jemand höchstens in einer Pause für seinen Haushalt (0 bis 20)
--   releaseTime Ist ein Gebäude so viele Sekunden am Stück angehalten (0 bis 3600), gehen sein Arbeiter und seine Träger nach
--               Hause und sind frei für jede andere Arbeit. Das gilt, egal warum es angehalten ist: weil niemand mehr davon
--               braucht, weil es Verlust macht oder weil der Spieler es anhält. Darf es wieder arbeiten, ruft es einen neuen
--               Arbeiter. Werkzeuge, Waren und Wissenspunkte bleiben im Gebäude, und wer dort wohnt, behält sein Bett
--   fetchDistance  so weit geht jemand höchstens für seinen Haushalt oder zum Trinken (einfache Strecke in Knoten, 10 bis 1000)
--   homeMinutes Ein Haushalt holt nach, sobald sein Vorrat nur noch für so viele Minuten reicht (1 bis 60). Er sollte länger
--               sein als workMinutes, damit das Essen bis zur nächsten Pause reicht. Beispiel: 8 Bewohner brauchen 3.6
--               Nahrung in 15 Minuten. Bei 3.6 oder weniger holt jemand das nächste Stück
--   drinkTime   Sekunden, die jemand am Ufer trinkt
--   soldiers    Stand der Soldaten: Von ihm haben sie ihre Bedürfnisse, egal wo sie sind. Jeder isst aus dem Vorrat des
--               Militärgebäudes oder Lagers, zu dem er gehört, auch auf dem Weg und im Angriff. Lagerträger beliefern die
--               Militärgebäude. Fehlt etwas, sterben sie wie Siedler (population unter 1), auch der letzte eines Gebäudes: Es
--               steht dann leer, bis neue Soldaten kommen. Im Hauptquartier sterben zuerst Siedler ohne Arbeit, dann
--               Soldaten, dann alle anderen Siedler. Soldaten vermehren sich nicht. Ohne soldiers haben Soldaten keine Bedürfnisse
--   soldierShare  So viel verbraucht ein Soldat im Vergleich zu einem Siedler (0.01 bis 10, Standard 1)
--   start       Siedler zu Beginn nach den Startwaren (sehr wenig, wenig, normal, viel). So viele Betten hat auch das
--               Hauptquartier. Welche Waren zu Beginn da sind, steht in startwares.lua

rttr:AddEffect{ name = "popgrowth",    title = "Population growth", kind = "population" }
rttr:AddEffect{ name = "consumption",  title = "Consumption",       kind = "consumption" }
rttr:AddEffect{ name = "slots",        title = "Kinds of wares",    kind = "slots" }
rttr:AddEffect{ name = "workspeed",    title = "Work speed",        kind = "workSpeed" }
rttr:AddEffect{ name = "discontent",   title = "Discontent",        kind = "satisfaction" }
rttr:AddEffect{ name = "unemployment", title = "Unemployment",      kind = "growthBrake" }
rttr:AddEffect{ name = "nohousing",    title = "No housing",        kind = "growthBrake" }

rttr:AddNeed{
    name = "Food",
    title = "Food",
    wares = { "Food" }, -- Rohes (Fish, Meat, Früchte) füllt den Platz nur halb, Bread, Meal und Cheese ganz
    amount = 0.3,
    weight = 3,
    priceRise = 2.5,
    deathText = "died of hunger",
    effects = {
        popgrowth = { fulfilment = { [0] = 0.75, [50] = 1, [100] = 1.25 } },
    },
}

rttr:AddNeed{
    name = "Water",
    title = "Water",
    wares = { "Water" }, -- 1 Eimer reicht für 4 Siedler, der leere kommt zurück
    amount = 0.25,
    weight = 2,
    priceRise = 2.5,
    drink = 0.25,
    bring = 1,
    returns = { ware = "WoodenBucket", amount = 0.9 },
    deathText = "died of thirst",
    effects = {
        popgrowth = { fulfilment = { [0] = 0.5, [50] = 1 } },
        -- In der heißen Wüste (Temperatur 80, Feuchtigkeit 10) 2.24-mal so viel, höchstens 3-mal
        consumption = { temperature = { [50] = 1, [100] = 2 }, humidity = { [0] = 1.5, [50] = 1 } },
    },
}

rttr:AddNeed{
    name = "Warmth",
    title = "Warmth",
    wares = { "Warmth" }, -- Firewood und Felle
    amount = 0.1,
    weight = 1,
    priceRise = 2.5,
    deathText = "froze to death",
    effects = {
        popgrowth = { fulfilment = { [0] = 0.75, [50] = 1 }, strength = { temperature = { [0] = 1, [33] = 0 } } },
        consumption = { temperature = { [0] = 3, [40] = 1, [80] = 0.25 } },
        -- Bei Temperatur 0 braucht ein Haus zwei verschiedene Waren, zum Beispiel Firewood und ein Fell, ab 17 nur noch eine
        slots = { temperature = { [0] = 2, [17] = 1 } },
    },
}

-- Ära 0: Alle sind gleich und dürfen jeden Beruf ausüben. Weitere Stände kommen mit den Häusern der Kulturen
rttr:AddEstate{
    name = "Tribesfolk",
    title = "Tribesfolk",
    rank = "lower",
    share = 1,
    needs = { "Food", "Water", "Warmth" },
    jobs = "all",
}

rttr:SetPopulation{
    urgency = 1,
    workMinutes = 10,
    restTime = 60,
    maxErrands = 4,
    releaseTime = 60,
    fetchDistance = 40,
    homeMinutes = 15,
    drinkTime = 5,
    soldiers = "Tribesfolk",
    soldierShare = 1,
    start = { verylow = 30, low = 40, normal = 50, alot = 70 },
    effects = {
        workspeed = { satisfaction = { [0] = 0.75, [100] = 1.25 } },
        -- Arbeitslose machen alle unzufriedener: bis 5 % stört es niemanden, 40 % kosten 17 Prozentpunkte
        discontent = { unemployed = { [5] = 0, [100] = -0.45 } },
        -- Beide bremsen das Wachstum um höchstens 20 % und zählen immer zusammen: aus 1.25 wird 1.2 und dann 1.16
        unemployment = { unemployed = { [5] = 1, [100] = 0.8 } },
        nohousing = { homeless = { [0] = 1, [100] = 0.8 } },
        -- bei anderen Bevölkerungsgruppen möchte ich auch die Slots der einzelnen Bedürfnisse steuern 
    },
}

-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- Bevölkerung im Zivilisationsmodus (T18 "Wohnhäuser").
--
-- Jeder Siedler (alle außer Soldaten) wohnt in einer Behausung: im Hauptquartier, in einem Wohnhaus (Hut) oder in einem
-- Arbeitsgebäude mit Betten (dwelling in workshops.lua). Wer keine Arbeit hat, wartet zu Hause, nicht im Lager.
--   Die Behausung bestimmt den Stand. Der Stand bestimmt Bedürfnisse, erlaubte Berufe und den Anteil bei der Verteilung.
--   Erfüllung      eines Bedürfnisses: verbraucht / gebraucht in den letzten 10 Minuten, je Behausung.
--   Zufriedenheit  Durchschnitt aller Erfüllungen nach ihrem Gewicht (weight). Sind mehr Bewohner als Betten da, mal
--                  Betten / Bewohner. Sie bestimmt, wie schnell die Bewohner arbeiten (minSpeed bis maxSpeed).
--   Beispiel       Nahrung 100 % (Gewicht 3), Wasser 50 % (2), Wärme 100 % (1): (300 + 100 + 100) / 6 = 83 %
--                  Zufriedenheit, also 75 + 0.83 * 50 = 117 % Arbeitstempo.
-- Abholer der Haushalte gehen auf Straßen zum nächsten Lager (höchstens maxDistance aus transport.lua) und holen, was die
-- Inputverteilung den Haushalten zuteilt. Ein Haus ohne Straße zu einem Lager bekommt nichts. Nur zum Trinken am Ufer
-- laufen sie querfeldein.
-- Bewohner des Hauptquartiers nehmen ihre Waren direkt aus seinem Lager.
--
-- rttr:AddNeed{ ... }     ein Bedürfnis
--   name        Bezeichner, title: Anzeigename
--   wares       Waren, die es erfüllen. Jeder Eintrag ist eine Tag-Abfrage ("Food") oder { tags = "Firewood", gives = 0.5 }.
--               gives (Standard 1): So viele Einheiten bringt 1 Stück. Trifft eine Ware mehrere Einträge, gilt der erste.
--               Dieselbe Ware darf bei mehreren Bedürfnissen stehen. Dann erfüllt 1 Stück alle zugleich, jedes mit seinem
--               gives. Beispiel für später: Firewood bringt 1 Wärme und dazu 0.5 Licht, ein Wintermantel Kleidung und Wärme.
--   amount      Einheiten, die ein Siedler in 10 Minuten braucht
--   weight      Gewicht in der Zufriedenheit (Standard 1). Ein Luxus mit kleinem Gewicht schadet wenig, wenn er fehlt
--   growthFrom  optional: Neue Siedler kommen nur in Behausungen, in denen es zu mindestens so viel Prozent erfüllt ist
--   drink       optional: Trinken am Ufer eines Flusses oder Sees bringt so viele Einheiten je Gang (Meerwasser zählt nicht)
--   returns     optional: { ware = "WoodenBucket", amount = 0.9 }: So oft kommt je verbrauchtem Stück diese Ware zurück
--   cold        optional: { below = 30, factor = 3 }: Unter dieser Temperatur (0 bis 100) steigt der Bedarf gleichmäßig,
--               bei Temperatur 0 auf das factor-Fache
--   deadly      optional: { minutes = 20, below = 20, text = "died of hunger" }: So viele Minuten ganz ohne, dann sterben
--               Siedler, zuerst die ohne Arbeit. Mit einem Viertel des Bedarfs dauert es doppelt so lange, mit der Hälfte
--               stirbt niemand, und die Zeit läuft wieder zurück, wenn mehr da ist. below: nur unter dieser Temperatur
--               (ohne Angabe überall). text: Satz für die Meldung, z. B. "3 settlers died of hunger."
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
--   growth      neue Siedler je Bewohner in 10 Minuten (0.25: 1 je 4 Bewohner)
--   dying       Tote je Bewohner in 10 Minuten, sobald Siedler sterben (0.25: 1 je 4 Bewohner). Der erste stirbt sofort
--   minSpeed, maxSpeed   Arbeitstempo in Prozent bei 0 % und bei 100 % Zufriedenheit
--   urgency     So viele Mal so viel wie der Grundwert ist auch das letzte fehlende Stück noch wert: Haushalte kommen bei
--               Mangel vor den Werkstätten. Sie sollen nicht zwingend vor den Werkstätten kommen. Werkstätte sind auch wichtig
--   residentsPerFetcher  ein Abholer je angefangene so viele Bewohner
--   homeMinutes Ein Haushalt holt nach, sobald sein Vorrat nur noch für so viele Minuten reicht. Beispiel: 8 Bewohner
--               brauchen 0.8 Nahrung in 5 Minuten. Bei 0.8 oder weniger holt der Abholer das nächste Stück
--   drinkTime   Sekunden, die jemand am Ufer trinkt
--   unemployment  { tolerance = 10, weight = 0.5 }: Arbeitslose machen alle unzufriedener. Es zählt der Anteil der
--               Siedler ohne Arbeit im ganzen Land, Mittel der letzten 10 Minuten. Bis tolerance Prozent stört es
--               niemanden, jedes Prozent darüber kostet jede Behausung weight Prozentpunkte Zufriedenheit. Beispiel: 40 %
--               ohne Arbeit sind 30 zu viel, also 15 Punkte weniger: aus 90 % Zufriedenheit werden 75 %. weight = 0:
--               Arbeitslose stören nicht
--   start       Siedler zu Beginn nach den Startwaren (sehr wenig, wenig, normal, viel). So viele Betten hat auch das
--               Hauptquartier. Welche Waren zu Beginn da sind, steht in startwares.lua

rttr:AddNeed{
    name = "Food",
    title = "Food",
    wares = { "Food" },
    amount = 0.3,
    weight = 3,
    growthFrom = 90,
    deadly = { minutes = 20, text = "died of hunger" },
}

rttr:AddNeed{
    name = "Water",
    title = "Water",
    wares = { "Water" }, -- 1 Eimer reicht für 4 Siedler, der leere kommt zurück
    amount = 0.25,
    weight = 2,
    drink = 0.25,
    returns = { ware = "WoodenBucket", amount = 0.9 },
    deadly = { minutes = 10, text = "died of thirst" },
}

rttr:AddNeed{
    name = "Warmth",
    title = "Warmth",
    wares = { "Firewood" },
    amount = 0.1,
    weight = 1,
    cold = { below = 30, factor = 3 },
    deadly = { minutes = 10, below = 33, text = "froze to death" },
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
    growth = 0.25,
    dying = 0.25,
    minSpeed = 75,
    maxSpeed = 125,
    urgency = 1,
    residentsPerFetcher = 4,
    homeMinutes = 5,
    drinkTime = 5,
    unemployment = { tolerance = 10, weight = 0.5 },
    start = { verylow = 30, low = 40, normal = 50, alot = 70 },
}

-- Copyright (C) 2026 DA4-cpu
--
-- SPDX-License-Identifier: GPL-2.0-or-later

-- Startwaren im Zivilisationsmodus: was zu Beginn einer neuen Partie im Hauptquartier liegt.
--
-- rttr:SetStartWares{ verylow = { ... }, low = { ... }, normal = { ... }, alot = { ... } }
--   Die vier Stufen der Einstellung "Goods at start" im Fenster vor dem Spiel: Very Low, Low, Normal, A lot.
--   Je Stufe:
--     wares    Ware = Anzahl. Jede Ware aus wares.lua mit ihrem Bezeichner (name), z. B. WoodenBucket = 5. Was hier
--              nicht steht, ist zu Beginn nicht da
--     people   Beruf = Anzahl: Builder (Bauarbeiter), Planer (Planierer), Geologist, Scout (Späher), PackDonkey (Esel),
--              Shipwright und die Soldaten vom niedrigsten Rang an: Private, PrivateFirstClass, Sergeant, Officer,
--              General
--   Fehlt eine Stufe, gelten für sie die Startwaren des Originalspiels.
--
-- Wie viele Siedler es zu Beginn insgesamt gibt, steht in population.lua (start). Builder, Planer, Geologist, Scout und
-- Shipwright zählen dabei mit, die übrigen haben noch keinen Beruf. Soldaten und Esel zählen nicht mit.
-- Beispiel: start.normal = 50 und hier 10 Builder, 6 Planer, 6 Geologist und 2 Scout: Dazu kommen 26 ohne Beruf.
--
-- Eine geänderte Zahl gilt für neue Partien, nicht für gespeicherte Spiele.

rttr:SetStartWares{
    verylow = {
        wares = {
            PineLog = 6, Boards = 11, Cobblestones = 17, -- Baumaterial
            Fish = 1, Bread = 2, -- Nahrung und Getränke
            IronOre = 4, Coal = 4, -- Rohstoffe
            -- Werkzeuge
            IronHammer = 5, IronAxe = 3, IronSaw = 1, IronPickAxe = 3, IronShovel = 2, IronTongs = 1,
            IronCrucible = 1, IronScythe = 2, RodAndLine = 1, Rollingpin = 1, Bow = 1,
        },
        people = { Builder = 2, Planer = 1, Geologist = 2, Scout = 1, PackDonkey = 2, Private = 13 },
    },
    low = {
        wares = {
            PineLog = 12, Boards = 22, Cobblestones = 34, -- Baumaterial
            Fish = 2, Meat = 3, Bread = 4, -- Nahrung und Getränke
            IronOre = 8, Coal = 8, -- Rohstoffe
            -- Werkzeuge
            IronHammer = 10, IronAxe = 7, IronSaw = 3, IronPickAxe = 8, IronShovel = 4, IronTongs = 1,
            IronCrucible = 2, IronScythe = 4, IronCleaver = 1, RodAndLine = 3, Rollingpin = 1, Bow = 2,
            Boat = 6, -- Waffen und Boote
        },
        people = { Builder = 5, Planer = 3, Geologist = 3, Scout = 1, PackDonkey = 4, Private = 26 },
    },
    normal = {
        wares = {
            PineLog = 24, Boards = 44, Cobblestones = 68, -- Baumaterial
            Fish = 4, Meat = 6, Bread = 8, Beer = 6, -- Nahrung und Getränke
            IronOre = 16, Coal = 16, -- Rohstoffe
            -- Werkzeuge
            IronHammer = 20, IronAxe = 14, IronSaw = 6, IronPickAxe = 16, IronShovel = 8, IronTongs = 2,
            IronCrucible = 4, IronScythe = 8, IronCleaver = 2, RodAndLine = 6, Rollingpin = 2, Bow = 4,
            IronSword = 6, IronShield = 6, Boat = 12, -- Waffen und Boote
        },
        people = { Builder = 10, Planer = 6, Geologist = 6, Scout = 2, PackDonkey = 8, Private = 46 },
    },
    alot = {
        wares = {
            PineLog = 48, Boards = 88, Cobblestones = 136, -- Baumaterial
            Fish = 8, Meat = 12, Bread = 16, Beer = 12, -- Nahrung und Getränke
            IronOre = 32, Coal = 32, -- Rohstoffe
            -- Werkzeuge
            IronHammer = 40, IronAxe = 28, IronSaw = 12, IronPickAxe = 32, IronShovel = 16, IronTongs = 4,
            IronCrucible = 8, IronScythe = 16, IronCleaver = 4, RodAndLine = 12, Rollingpin = 4, Bow = 8,
            IronSword = 12, IronShield = 12, Boat = 24, -- Waffen und Boote
        },
        people = { Builder = 20, Planer = 12, Geologist = 12, Scout = 4, PackDonkey = 16, Private = 92 },
    },
}

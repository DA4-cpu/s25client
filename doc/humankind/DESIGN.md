<!--
Copyright (C) 2026 DA4-cpu

SPDX-License-Identifier: GPL-2.0-or-later
-->

# Zivilisationsmodus („Humankind-Schicht“) – Designdokument

Lebendes Dokument. Jede Designentscheidung wird hier mit Datum festgehalten.
Offene Fragen stehen am Ende; beantwortete Fragen wandern nach oben in die Entscheidungen.

## Vision

Siedler-2-Wirtschaft (Echtzeit, Träger, Straßen, Warenketten, indirekte Steuerung) bleibt der Kern.
Darüber liegt eine Zivilisationsschicht nach dem Vorbild von *Humankind*:
Zeitalter, Kulturen, Technologien, später Gesellschaft, Religion, Diplomatie.
Alles ist ein **optionaler Spielmodus** (Addon „Zivilisationsmodus“); normales Siedler bleibt unverändert spielbar.

## Grundsatzentscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-10-21 | **Gamedesign und Balancing macht ausschließlich der Nutzer.** Claude setzt technisch um, legt keine Inhalte, Zahlenwerte, Kosten oder Regeln fest und ändert keine. Braucht der Code Werte, die noch niemand festgelegt hat, verwendet Claude deutlich markierte Platzhalter und fragt nach. |
| 2026-10-18 | Humankind-Schicht auf Siedler, kein 1:1-Nachbau, keine Rundenstrategie. |
| 2026-10-18 | Optionaler Spielmodus über ein Addon, kein harter Fork der Spiellogik. |
| 2026-10-18 | **Kein Ruhm, keine Ära-Sterne.** Der **Technologiebaum ist das Rückgrat**: Kulturen, Gebäude, Waren, Traits, Einheiten usw. hängen alle am Baum. |
| 2026-10-18 | ~~Forschung kostet **Wissen als Ware** (Schriftrollen aus einem Gelehrtenhaus) **plus Warenkosten** pro Technologie.~~ Ersetzt am 2026-10-21 durch Wissenspunkte (siehe unten). |
| 2026-10-18 | Kulturen werden **exklusiv** erforscht: Wer eine Kultur-Technologie zuerst abschließt, bekommt sie; für alle anderen ist sie gesperrt. |
| 2026-10-18 | Erforschte Kulturen **stapeln vollständig** (alle Traits und emblematischen Inhalte bleiben aktiv). |
| 2026-10-18 | Spielstart mit **Grundwirtschaft**; alle weiteren S2-Gebäude werden erforscht. |
| 2026-10-18 | Grafik: vorhandene S2/RttR-Grafiken wiederverwenden; wo das nicht passt, Platzhalter, die später (u. a. per KI, siehe [GRAFIK.md](GRAFIK.md)) ersetzt werden. |
| 2026-10-18 | Inhalte (Technologien, Kulturen …) sind **datengetrieben in Lua** (`data/RTTR/gamedata/civ/`), damit sie ohne Neukompilieren geändert werden können. Sie werden nur geladen, wenn der Modus aktiv ist. |
| 2026-10-18 | Texte in eigenen Worten. Mechaniken dürfen übernommen werden, Texte/Bilder/Icons von Amplitude nicht. |
| 2026-10-20 | Grafik: Neue Grafiken erzeugt der Nutzer mit Gemini und bearbeitet sie nach. Im Code werden bis dahin Platzhalter verwendet. |
| 2026-10-21 | Forschung kostet **Wissenspunkte (WP) plus Waren**. Es gibt drei Arten: landwirtschaftlich (LWP), industriell (IWP), militärisch (MWP). Die Mindestdauer pro Technologie bleibt. |
| 2026-10-21 | WP kommen aus **Gebäuden** (fester Wert pro fertigem Gebäude, Liste unten) und aus **eingelagerten Wissensmedien**. Wird ein Gebäude zerstört, verfallen seine WP und die darin gelagerten Medien. |
| 2026-10-21 | Es gibt **gesamte WP** (alles, was man gerade hat) und **verfügbare WP** (gesamt minus ausgegeben). Verfügbare WP dürfen **negativ** werden; erforschte Technologien gehen **nie** verloren. |
| 2026-10-21 | WP werden **beim Abschluss** einer Forschung abgebucht: Fertig ist sie, wenn die Mindestdauer um ist, alle Waren bezahlt sind und genug WP verfügbar sind. |
| 2026-10-21 | Medien gibt es je Wissensart (z. B. Tontafel LWP/IWP/MWP). Was eine Medien-Werkstatt herstellt, legt **ein gemeinsamer Regler** fest (eigener Reiter „Wissen“ im Verteilungsfenster). |
| 2026-10-21 | Medien zählen in Lagern (Lagerhaus, Hauptquartier, Hafen) **0,5-fach**, in einer **Bibliothek** 1-fach. Lager bestellen keine Medien (sie werden nur eingelagert), Bibliotheken bestellen sie per Träger. Die Bibliothek gibt es ab **Ära 2**. |
| 2026-10-21 | Erster neuer Rohstoff im Spiel: **Knochen** (Jäger, Fleischerei) → geritzte Knochen als Medium. Die Knochen-Technologie ist ab **Ära 0** erforschbar. |
| 2026-10-21 | Neue Waren, einfache Werkstätten, Tags und alle Zahlenwerte werden in **Lua** definiert; C++ liefert das allgemeine Verhalten. |
| 2026-10-21 | **Tag-System:** Jede Ware hat Tags für Name (z. B. „Nadelholzbretter“), Warenart („Bretter“) und Eigenschaft („Nadelholz“). Gebäude und Baustellen bestellen nach einer Tag-Kombination oder nach dem genauen Namen. Verarbeitete Waren übernehmen die Eigenschaft der Eingangsware. |
| 2026-10-23 | **Geritzte Knochen sind drei Waren** (LWP, IWP, MWP) mit gemeinsamer Warenart `GeritzterKnochen` und der Wissensart als Eigenschaft. Eine Ware mit drei Arten gibt es technisch nicht, weil jede Ware ein eigener Lagerplatz ist; über die Tags lassen sie sich trotzdem gemeinsam bestellen. |
| 2026-10-23 | Der Knochenschnitzer braucht ein **Beil** (Cleaver). Elfenbein kommt später (mit den Tieren der Zonen). |
| 2026-10-23 | Umsetzung Regler „Wissen“ (technische Auslegung, vom Nutzer änderbar): drei Regler 0–10 je Wissensart, gewichtete Zufallswahl pro Produkt (wie Werkzeug-Prioritäten der Schlosserei); stehen alle möglichen Medien einer Werkstatt auf 0, wird gleich verteilt. Startwerte in `knowledge.lua`. |
| 2026-10-26 | **Welt:** Der Kartengenerator wird nach dem Online-Generator der RttR-Seite umgebaut und **ersetzt** die Stile Wasser/Land/Gemischt (Landmasse Inseln/Normal/Kontinente, Wasser %, Gebirge %, Oberfläche, Zufallswert). Flüsse, Häfen und HQ-Abstand zum Berg bleiben. |
| 2026-10-26 | Menge im Generatorfenster: ein Regler **„Ressourcen (in %)“** vervielfacht alle Lua-Regeln (auch Bäume und Steine), dazu **Wald %** und **Steinhaufen %** wie im Online-Generator. |
| 2026-10-26 | Die neuen Terraingrafiken (Rusty Valley, Polar Night, Wetlands) werden **zusätzliche Böden** der Landschaft „world“; die Dateien liegen im Spielordner, nicht in Git. |
| 2026-10-26 | Auf jeder Karte kommen **immer alle Zonen** vor (auch auf kleinen Karten). |
| 2026-10-27 | Nach Test: Höhen abwechslungsreich (Ebenen und Hügel, flache und steile Berge, Berge nie unter dem Umland, Minen auf den Bergen möglich), Regler **Unebenheit**; **Bauflächen im Gebirge** in festem Abstand wie im Online-Generator; Klima um die Mitte statt zu Extremen; **Flüsse** neu (aus der Höhe bis ins Wasser, durchgehend, Mindesthöhe). |
| 2026-10-27 | Flüsse wieder **wie im Original angeordnet** (2 Dreiecke je Schritt entlang einer Kante, Richtung ändert sich bei jedem Schritt um 60°: durchgehend und schmal), **keine Furten**. Seen ohne Strand, Süßwasser nach absoluter Größe (`lakeMaxSize`, nicht mehr Prozent der Karte), feuchter an Seen und Flüssen (`waterHumidity`), Strand halb so breit. |
| 2026-10-30 | Flüsse ohne abstehende Wasserdreiecke; Feuchte an Seen/Flüssen mit einstellbarer Abnahme (`waterHumidityFalloff`, `waterHumidityStep`); im feucht-warmen Gebiet **weniger Gebirge** (`mountainWeights`, Regler „Gebirge %“ wird dort nur verringert) statt weniger Erz. |
| 2026-11-10 | Feuchte an Seen und Flüssen reicht so weit, bis die Abnahme (`waterHumidityFalloff`, `waterHumidityStep`) sie aufgebraucht hat, ohne Grenze durch `nearWaterDistance` (das gilt nur noch für „near_fresh“, „near_salt“, „near_river“). Abnahme 0 bei gesetzter `waterHumidity` ist ein Ladefehler. |
| 2026-10-30 | **Lehm** ist zunächst nur Rohstoff: Lehmvorkommen auf der Karte (vor allem feucht-warm), **Lehmgrube** mit Lehmstecher baut sie ab wie der Steinbruch, Lagern/Tragen/Statistik, die KI baut Lehmgruben. Ton, Ziegel und Stampflehm kommen später. |
| 2026-10-30 | **Eigene Grafiken:** Der Nutzer legt selbst gezeichnete Bilder (PNG/BMP) unter festen Namen in `data/RTTR/assets/civ/<Bezeichner>/` ab; fehlende Bilder bleiben Platzhalter. Das Spiel schreibt die Platzhalter als Vorlagen mit Namen, Größe und Ankerpunkt in den Benutzerordner (`civ-vorlagen`, nicht in Git). |
| 2026-10-23 | Medien-WP zählen aus dem **echten Bestand**: in Lagerhaus/HQ/Hafen 0,5-fach, in der Bibliothek 1-fach. Medien unterwegs oder an Flaggen zählen nicht. Die Bibliothek nimmt **alle** Waren mit `knowledge` an (keine Grenze von 3 Eingängen) und bestellt erst, wenn der Bibliothekar da ist. |
| 2026-11-11 | **Werkzeugreform** (Konzept des Nutzers): Jeder freie Helfer nimmt ohne Werkzeug einen Beruf in einem Gebäude an. Werkzeuge liegen in den Gebäuden (eigener Werkzeugplatz), nutzen sich pro Arbeitsschritt ab und bestimmen das Arbeitstempo. Es gibt sie in mehreren Materialien. |
| 2026-11-11 | Bauarbeiter, Planierer, Geologe und Späher (Berufe ohne eigenes Gebäude) brauchen **weiter ihr Werkzeug im Lager**. |
| 2026-11-11 | Welches Material ein Gebäude bestellt, **stellt der Spieler ein** (Regler „Werkzeuge“ im Verteilungsfenster, Wert 0–10 je Material). |
| 2026-11-11 | Ersatz wird **kurz vor dem Bruch** bestellt und wartet als zweites Werkzeug im Gebäude (Abweichung von „nur ein Werkzeug je Typ“). |
| 2026-11-11 | Erster Schritt: nur die 12 vorhandenen Werkzeuge (Material Eisen) plus das System; weitere Materialien trägt der Nutzer in Lua ein. |
| 2026-11-12 | Werkstätten mit mehreren Produkten: neues Feld **`outputs`** (Liste, jeder Eintrag eine Tag-Abfrage für genau eine Ware; ein Text = ein Tag, eine Liste = alle Tags). `output` bleibt wie bisher. |
| 2026-11-12 | **`outputChoice = "tools"`**: Die Werkstatt (z. B. Kupferwerkstatt) teilt sich **Werkzeug-Regler und Bestellungen** mit der Schlosserei, Zuordnung über den Werkzeugtyp (`kind = "Axe"`). Eine Bestellung erfüllt, wer das Werkzeug zuerst anfängt. |
| 2026-11-12 | Neue Datei **`distribution.lua`**: eigene Regler für `outputChoice` (`rttr:AddRegulator`, je ein Reiter im Verteilungsfenster) und die Startwerte der Regler „Wissen“ und „Werkzeuge“ (vorher `knowledge.lua` bzw. `priority` in `tools.lua`). |
| 2026-11-12 | KI baut Werkstätten mit `outputChoice = "tools"` wie die Schlosserei, sobald die Eingänge im Lager sind; ihre Werkzeug-Regler gelten dort mit. |
| 2026-11-12 | **`outputRatio`** (Waren pro Arbeitsschritt, 0–8, Kommazahlen) für **alle Gebäude**: Werkstätten in `rttr:AddWorkshop`, eingebaute Gebäude mit `rttr:SetBuildingOutputRatio`, Werkzeuge geben einen Bonus (`outputRatio` in `rttr:AddTool`), der zum Grundwert addiert wird (0,5 + 1 = 1,5 = abwechselnd 1 und 2 Waren). |
| 2026-11-12 | Mehrere Waren in einem Schritt: Mit `outputChoice` wird **jede Ware einzeln gewählt**; **Nebenprodukte je Ware**. |
| 2026-11-12 | **Neue KI** (Konzept von Claude, vom Nutzer übernommen): datengetrieben in fünf Schichten (Wahrnehmung, Wirtschaftsmodell, Ziele, Planung, Ausführung), siehe Abschnitt „Neue KI“. Die KI **kennt die ganze Karte**; ihre **Ausrichtung ergibt sich nur aus Karte und Lage** (keine festen Persönlichkeiten); Schwierigkeitsgrade **ohne Boni**; Alternativen kommen über **abstrakte Tags** in den Daten. Alle Schritte so effizient wie möglich. |
| 2026-11-12 | **Baukosten nach Tags**: jede Ware kann Baumaterial sein. Auch die eingebauten Gebäude bekommen ihre Kosten aus Lua (`rttr:SetBuildingCost`). Kurzform `{ Boards = 2 }` und Langform `{ { tags = ..., amount = ... } }`. Verbaut wird **nur nach Reihenfolge** (erste Hälfte des Fortschritts = Gerüst). Die Baustelle bestellt aus dem **nächsten Lager mit irgendeiner passenden Ware**. |
| 2026-11-25 | **Sparwert je Ware:** Jede Ware eines Gebäudes hat ihren eigenen Sparwert, zu Beginn jedes Arbeitsschritts wird neu gewählt, der Ertrag des Schritts kommt nur auf den Sparwert der gewählten Ware. Mehrere Stück in einem Schritt sind dieselbe Ware (ersetzt „jede Ware einzeln gewählt“ vom 2026-11-12). Kosten je Ware: `steps` an Einträgen von `outputs`. |
| 2026-11-25 | **`output` entfällt**, `outputs` übernimmt seine Rolle: ein Eintrag darf mehrere Waren treffen (jede ist ein Produkt), auch für Sammler, Plantagen, Minen, `inheritProperties` und `outputChoice`. |
| 2026-11-25 | **Militärgebäude in Lua (C5):** `military = { soldiers, radius, vision, coins, armor }` in `rttr:AddWorkshop`; die alte KI wählt ihre Rollen aus der nach Besatzung sortierten Liste aller Militärgebäude (Abschnitt „Schritt 4“). |
| 2026-11-25 | **Eingebaute Gebäude aus Lua steuern (C1 Teil 1):** `rttr:SetBuilding{ name = ..., ... }` mit vollständigem Eintrag je eingebautem Gebäude in `workshops.lua`; Zeiten in Frames (auch Werkstätten), neues Feld `waitAfterTime`; ein Beruf ist in allen Gebäuden derselbe; die alten `SetBuilding…`-Funktionen, `buildingcosts.lua` und `knowledge.lua` entfallen (Abschnitt „Schritt 5“). |
| 2026-11-25 | **C1 Teil 2:** `inputs`, `outputs`, `steps`, `inheritProperties`, `outputChoice` für die eingebauten Produktionsgebäude; eingebaute Waren mit eindeutigem Namen (Cobblestones, IronAxe …, IronSword, IronShield, LeatherArmor, alter Name als Tag); Nahrung der Minen als gemischter Platz `Food` mit 6 Plätzen (Abschnitt „Schritt 5“, Teil 2). |
| 2026-12-22 | **Warenkosten der Technologien nach Tags:** `cost = { Stones = 4 }` nimmt jede Ware mit dem Tag Stones, auch gemischt, wie die Baukosten der Gebäude (Abschnitt „Technologiebaum“). |
| 2026-12-22 | **Alte KI-Listen entfernt:** `rttr:SetAIBasicEconomy` und `rttr:SetAIBuildingLimit` wirkten seit der Zielplanung nicht mehr; ein Aufruf ist jetzt ein Ladefehler. |
| 2026-12-22 | **Gruppen aus Eingängen und Produkten** (`recipes`, F-126 bis F-128): Ein Gebäude hat eine oder mehrere Gruppen. Ein Arbeitsschritt verbraucht die Eingänge **einer** Gruppe und bringt **alle** ihre Produkte einen Schritt weiter. Nebenprodukte (`byproducts.lua`, `rttr:AddByproduct`) entfallen, sie sind normale Produkte der Gruppe. Produkte können eine feste Menge je Schritt haben (`amount`), unabhängig von `outputRatio` und Werkzeugen. |
| 2026-12-22 | **Wahl der Gruppe:** Die Gesamtverteilung nimmt je Arbeitsschritt die Gruppe mit dem höchsten Wert (Produkte minus Eingänge), nur unter Gruppen, deren Eingänge im Gebäude liegen. `inputs`/`outputs` bleibt für Gebäude, die je Schritt **ein** Produkt wählen (Metalworks, WoodWorkshop). |
| 2026-12-22 | **Technologie je Produkt** (T27): `{ "Bones", technology = "bone_carving" }` in `outputs` und `recipes`: Das Gebäude stellt das Produkt erst her, wenn der Spieler die Technologie erforscht hat. |
| 2026-12-22 | **Kompost ist Dünger der Plantagen** (T31, F-66): Jede Pflanzung verbraucht 1 Compost, wenn er im Gebäude liegt; das Gepflanzte wächst dann 1,5-mal so schnell. Ohne Compost pflanzt das Gebäude wie sonst. Menge, Tempo und Lagerplätze stellt der Nutzer in Lua ein (`rttr:SetFertilizer`). |
| 2026-12-22 | **Zurückkommende Waren halten kein Gebäude am Laufen** (F-131): Gibt ein Gebäude eine Ware nur zurück, die in einem seiner Eingänge steckt (WoodenBucket im Water), zählt sie beim Anhalten nicht. |
| 2026-12-22 | **Rekrutierung mit eigenen Waffen** (T37, F-16, F-17, F-130): `rttr:SetRecruitment{ "Beer", "Weapon", "Shield" }`, je Eintrag eine Tag-Abfrage. Verbraucht wird die Ware mit dem größten Bestand. Gilt auch für die KI. |
| 2026-12-22 | **KI, Sammler** (F-122): Ein Sammler kommt nur an ein Vorkommen, das seine Kosten einbringt. Ausnahme: der erste Erzeuger einer Ware. |
| 2026-12-22 | **KI, Gebäude nur für Wissen** (T50, F-129): nur mit genug Eingängen für vollen Betrieb, fehlende Zulieferer zählen mit Kosten und Punkten mit, kein Verbrauch von Baumaterial, das auf Baustellen fehlt. |
| 2026-12-22 | **KI wächst schneller, wenn Baumaterial übrig ist** (F-125): bis zu 6 statt 2 Militärbaustellen für die Ausdehnung und ein bis zu dreifaches Soldatenziel. |
| 2026-12-22 | **Technologien für IronPlough und WoodenPress** (F-61, Auswahl dem Entwickler überlassen): `iron_plough` (Ära 2, nach agriculture und toolmaking, 16 LWP) und `wooden_press` (Ära 1, nach der PapyrusFarm, 6 IWP). |
| 2026-12-23 | **Sammler dürfen Eingänge haben** (Nutzer: „collect muss so angepasst werden, dass es Inputs akzeptiert“): `inputs` neben `collect`, auch bei Holzfäller, Steinbruch, Fischer und Jäger. Verbraucht wird beim Einsammeln, nicht beim Losgehen. |
| 2026-12-23 | **Holzfäller und Förster richten sich nach der Gesamtverteilung** (Nutzer: „Der Holzfäller sollte durch die Gesamtverteilung erkennen, welche Holzart er fällen darf und welche nicht“). Dazu gelten austauschbare Waren zusammen als Überschuss. Abschnitt „Gesamtverteilung“, Punkte 4 und 7. |
| 2026-12-23 | **Wissensmedien als Überschuss** (F-152): Reichen die freien Wissenspunkte einer Art für alle noch erforschbaren Technologien, werden keine Medien dieser Art mehr hergestellt. Kein Schalter für einzelne Rohstoffe (F-155), das regelt die Gesamtverteilung. |
| 2026-12-23 | **Neun Warenketten eingetragen** (F-153, Nutzer: „Generell sind es sinnvolle Warenketten“): Torch, Bellows, ClayCrucible, Tar und BoneGlue, FishingNet und Pfeile, Limestone als Baustein, Cheese, Kupfer- und Bronzewaffen, Wissensmedien (ClayTablet, Quipu, WaxTablet, Parchment). Die Fackel braucht einen brennbaren Stoff (Tag `flammable`: Resin, Pitch, Tar, Bitumen, BirchBark, Beeswax), nicht Seil oder Leim. Pfeile gibt es aus Obsidian, Kupfer, Bronze und Eisen. |
| 2026-12-23 | **Gleichartige Gebäude zusammengelegt** (T52, F-154, Nutzer: „Ja passt. Du musst nur zusehen, dass die KI damit auch umgehen kann“): OreCollector, DiggingPit, Mine, GrainFarm, VegetableFarm und FiberFarm ersetzen 27 Gebäude. Der Arbeiter wählt vor jedem Gang, was am meisten gebraucht wird. Die KI plant je Gebäude und Vorkommen. |
| 2026-12-23 | **KI gibt der laufenden Forschung immer Wissenspunkte und Waren.** Vorher nur, wenn ein Ziel die Technologie brauchte; etwa jede fünfte KI blieb deshalb stundenlang bei 7 bis 13 Technologien stehen. |
| 2026-12-23 | **Wissenspunktefaktor je Gebäude** (T6, F-52, Nutzer: „Am besten sollte man irgendwo angeben können wie hoch der Wissenspunktefaktor in welchem Gebäude ist“): `mediaFactor` an Lagern, Bibliotheken und einzelnen Medien. Ein Medium geht in den Gebäudetyp mit dem höchsten Faktor. Das Knotenschnurbündel (Quipu) liegt nur in Lagern und zählt dort voll. |
| 2026-12-23 | **Wissensmedien haben einen Wert** (F-156, F-157, Nutzer: „Ja“): In der Gesamtverteilung sind sie so knapp wie die Wissenspunkte, die der laufenden Forschung fehlen. Die KI rechnet bei der Wahl eines Gebäudes die Punkte seiner Medien der nächsten 30 Minuten mit. |
| 2026-12-23 | **Bessere Werkzeuge ersetzen schlechtere** (F-158, Nutzer: „Ja“): Ein Werkzeug ist Überschuss, wenn von allen mindestens gleich guten derselben Art zusammen genug da sind. Vorher entstanden bis zu 16 Stück je Material. |
| 2026-12-23 | **Pflanzen und Tiere der Zonen** (Nutzer: „Füge die neuen Pflanzen und Tiere aus den letzten Chats im Code hinzu“): 20 Feldpflanzen, 27 Baumarten, 47 Tierarten, eigene Waldpakete und Tierpakete je Zone. Regeln des Nutzers: Eine Art steht nur in Zonen, in denen sie oder ihre wilde Stammform schon vor 12 000 Jahren lebte; Zonen dürfen Lücken haben; ausgestorbene Tiere sind erlaubt. Abschnitt „Pflanzen und Tiere der Zonen“. |
| 2026-12-23 | **Zuchten fangen ihre ersten Tiere** (Nutzer: „Der PigBreeder muss erstmal 2 Wildschweine einfangen, um sie dann züchten zu können“): `capture` an PigFarm, CowFarm, SheepFarm und den neuen Höfen. Abschnitt „Pflanzen und Tiere der Zonen“. |
| 2026-12-24 | **Nachwachsende Vorkommen und Fischgründe** (T11, F-56, F-164, Nutzer: „Leere Ressourcenvorkommen versperren nichts und können überbaut werden und andere Plantagen/Förster/etc. pflanzen bevorzugt auf anderen Feldern“): `regrow` in `rttr:AddMapObject`, `rttr:SetFishGrounds`. Abschnitt „Nachwachsende Vorkommen“. |
| 2026-12-24 | **Inputverteilung** (T60, F-175 bis F-177, Nutzer: „Ja, Konkurrenz“, „Ja“, „Ja“): Eine Spielregel verteilt alle Eingangswaren so auf Gebäude und Baustellen, dass alle zusammen den höchsten Wert erzeugen. Sie ersetzt im Zivilisationsmodus die alte Warenverteilung. Baustellen konkurrieren mit Werkstätten um Material, die Kosten eines Arbeitsschritts verteilen sich gleich auf alle seine Produkte, und der Spieler kann Anteile von Hand festlegen (A/M). Siehe „Inputverteilung“ und „Warenwerte“. |
| 2026-12-24 | **KI findet jeden erlaubten Militärplatz** (F-124, Nutzer: „Untersuche und korrigiere bitte als nächstes F-124“): Findet die Suche zu den besten Regionen nichts, prüft die KI alle Plätze ihres Landes, sucht jede Minute wieder und schließt Straßen auch an der Fahne eines Militärgebäudes an. Siehe „Kein Bauplatz an der Grenze“. |
| 2026-12-24 | **Saatgut und Unerreichbares** (F-203, Nutzer: „Ja“): Farmen bauen nur Pflanzen an, deren Ware gebraucht wird; das eigene Saatgut zählt nicht. Sie fragen nur Saatgut an, das der Spieler bekommen kann, und davon 6 zusammen statt 6 je Pflanze. Farmen, Sammler, Minen, Holzfäller und Jäger halten an, wenn an ihrem Platz nur Überschuss zu holen ist. |
| 2026-12-24 | **Wert nach Bedarf** (F-204, Nutzer: „Ja aber das mit den Prozenten macht dann auch keinen Sinn mehr“): Der Wert in der Gesamtverteilung ist Bedarf ÷ Angebot der nächsten 10 Minuten (x0.10 bis x10) statt eines Vergleichs der Stückzahlen (0 bis 1000, in Prozent). Der Schalter „Prognose oder Warenzahlen“ entfällt. Dabei korrigiert: die Arbeitszeit in den Warenwerten und die Prognose der zusammengelegten Gebäude. |
| 2026-12-25 | **Neue Oberfläche des Zivilisationsmodus** (Nutzer: „Ich weiß nicht, welches Gebäude welche Ware braucht, wenn ich spiele. Das steht nur im Code“, „Du musst dich nicht an das Original UI halten“): Nachschlagefenster „Wares and buildings“, Warenleiste am oberen Rand, neue Fenster für Bestand, Gesamtverteilung, Inputverteilung, Lager, Gebäude und Baustellen, Baumenü als Liste mit Suche. Abschnitt „Oberfläche“. |
| 2026-12-25 | **Älteste Ware zuerst** (T65, F-207, Nutzer: „Du kannst mit Punkt 1, 2, 3 und 4 anfangen“): Eine Ware, die länger als 60 Sekunden an einer Flagge liegt, geht vor allen anderen, die älteste zuerst. Darunter zählt die Transportpriorität. Gilt für alle Spieler, einstellbar mit `rttr:SetFlagWaitLimit` (`storage.lua`). **Entfallen am selben Tag** mit T84 „Transport und Träger“: Waren wandern nicht mehr von Fahne zu Fahne. |
| 2026-12-25 | **KI baut Eselzucht** (T65, F-208): höchstens einen DonkeyBreeder, sobald eine viel genutzte Straße keinen Esel bekommt und Wheat und Water möglich sind. Für alle Spieler hält er an, wenn mehr als 16 Esel ohne Arbeit da sind. **Entfallen am selben Tag** mit T84 „Transport und Träger“: Esel tragen vorerst nichts, bis die Packtiere kommen. |
| 2026-12-25 | **Platz für Meiler** (T66, F-209): Die KI setzt einen Charburner nur dorthin, wo 3 Meiler gleichzeitig Platz haben, und hält seinen Umkreis von 3 Knoten frei. Ein Charburner ohne Platz für einen Meiler meldet das dem Spieler. |
| 2026-12-25 | **Werkzeugvorrat nur aus übrigen Eingängen** (T67, F-210): Ein Werkzeug, das gerade kein Gebäude braucht, entsteht nur, wenn seine Eingänge (z. B. Coal) keinem anderen fehlen. |
| 2026-12-25 | **Sammler nur für Wissen** (T68, F-211): nur an einem Vorkommen, das mindestens 60 Minuten reicht. Keine Fishery nur für Wissen, solange Fish Überschuss ist. |
| 2026-12-25 | **Austauschbare Waren sind gleich knapp** (T71, Beobachtung des Nutzers: Cobblestones hoch, LoamBrick und Limestone bei x0.10): Der Wert einer Ware richtet sich nach den Gruppen, die ein Abnehmer gleich gern nimmt. Allein zählt sie nur für Abnehmer, die genau sie verlangen (Abschnitt „Warenwerte“). |
| 2026-12-25 | **Angehaltene Gebäude zählen nur für die KI** (T72, F-215, Nutzer: „Ein Mensch braucht keine angehalten Gebäude in der Rechnung, Baustellen schon.“): Abschnitt „Prognose“. |
| 2026-12-25 | **Baustellen zählen beim Menschen anteilig** (T72, F-223, Nutzer: „Ja, am besten schon.“): nur für die Zeit, in der sie in den nächsten 10 Minuten voraussichtlich fertig sind (Abschnitt „Prognose“). Spielstand-Version 51. |
| 2026-12-25 | **Transport durch Träger in Gebäuden** (T84, Schritt 1 und 2, Nutzer: „Du kannst das Transportsystem nun überarbeiten und dann pushen“): Kein Träger steht mehr auf der Straße. Der Facharbeiter oder ein Träger seines Gebäudes holt die Eingänge an der nächsten Quelle, Lagerträger beliefern Baustellen und sammeln ein. Die Gehzeit kommt zur Arbeitszeit dazu, niemand geht weiter als 100 Knoten. Abschnitt „Transport: Träger in Gebäuden“. Spielstand-Version 52. |
| 2026-12-25 | **Sago hält Holzfäller am Laufen** (T73, F-213, Nutzer: „Nein, das kann so bleiben.“): Ein Holzfäller fällt eine Baumart weiter, solange ein Nebenprodukt nur dieser Art (Sago, BirchBark, LindenBast) gebraucht wird, auch wenn ihr Holz Überschuss ist. |
| 2026-12-25 | **Halb so viele Pflanzen und Obstbäume** auf erzeugten Karten (T78, F-218): Abschnitt „Pflanzen und Tiere der Zonen“. |
| 2026-12-25 | **Schmale Fenster zum Spielen, alles auf einmal sehen** (Nutzer: „Mach bitte für die Fenster zusätzlich schmale Versionen (so hoch wie das Fenster, sodass man die obere Warenleiste noch erkennen kann)“, „Generell gilt für jedes UI-Fenster: Alles auf einmal sehen können (oder halt so viel wie möglich) und beim Draufklicken oder Hovern genaue Infos bekommen“): Jede Übersicht hat eine breite und eine schmale Fassung. Warenleiste mit Sortierung und „All wares“, Baumenü ohne Blättern, neues Forschungsfenster mit Technologiebaum. Abschnitt „Oberfläche“. |
| 2026-12-25 | **Befehle in der Pause, Bildschirm bleibt hell** (T74, Nutzer: „Ich will während Pause (P) auch alle Aktionen machen können“, „Der Screen soll bei Pause nicht dunkler werden“): Spielt nur ein Mensch, wirkt jeder Befehl in der Pause sofort. Mit mehreren Menschen (F-216, Nutzer: „Sammeln“) werden sie gemerkt und wirken in ihrer Reihenfolge, sobald das Spiel weiterläuft. Gilt für alle Spiele, nicht nur im Zivilisationsmodus. Abschnitt „Pause“. |
| 2026-12-26 | **Volumen und Transportmittel** (T85, Schritt A, Nutzer: „Träger haben nun Standardmäßig 2 Kapazität. Waren bauchen diese Kapazität, wenn sie getragen sind durch ihren Tragewert/Volumen“): Jede Person trägt 2, jede Ware hat ein Volumen (Stamm 2, Kohlkopf 0,6). Korb + 1, Tragegestell + 1,5 und Handkarren + 2 sind Waren mit eigenen Plätzen und nutzen sich je gelaufenem Knoten ab (F-231 bis F-236). Abschnitt „Volumen und Transportmittel“. Spielstand-Version 53. |
| 2026-12-26 | **Gänge bündeln, Futter, Treibstoff und Esel** (T85, Schritt B, und F-237, Nutzer: „F237: Ja / Setze F237 und Schritt B um.“): Träger der Gebäude warten auf eine volle Ladung. Transportmittel und Werkzeuge können Waren verbrauchen. Der Donkey trägt + 4 und frisst Getreide, er kommt aus der neuen DonkeyFarm. Abschnitt „Volumen und Transportmittel“. Spielstand-Version 54. |
| 2026-12-27 | **Wissensmedien nach Bedarf, Werkzeuge nach Nutzen, keine Regler mehr** (T90, Nutzer 2026-12-26: „Knowledgemedia wird je nach Bedarf hergestellt wie es bei allen anderen Waren auch der Fall ist. Von Werkstätten werden immer die Tools bestellt, die ihnen am meisten nützen.“, F-245 und F-246 „Ja“): Medien stehen in der Gesamtverteilung wie jede Ware. Ein Gebäude bestellt das Werkzeug, mit dem es am meisten Warenwert je Minute herstellt. Die Reiter „Knowledge“ und „Tool materials“, beide Regler, ihre Spielbefehle, `distribution.lua` und das Einstellen durch die KI entfallen. |
| 2026-12-27 | **Werkzeugvorrat (F-210) genauer** (T88, Fehler des Nutzers: „Ich habe einen deutlichen Bedarf an ClayMolds und die Pottery stellt ClayTablets her.“): Ein Werkzeug gilt auch dann als gebraucht, wenn in den letzten 10 Minuten welche verschlissen und nicht genug da sind. Ein Eingang fehlt nur, wenn ihn jemand **anderes** braucht. Eine Werkstatt wartet nicht auf die Zutaten der besseren Ware (F-244 „Nein“). |
| 2026-12-27 | **Zweite Ursache für „Absturz beim Speichern“** (T87, Nutzer 2026-12-26: „als ich auf speichern gedrückt habe, ist das Spiel abgestürzt“): Verschwand eine Fahne, an der mehrere Waren lagen (abgerissen oder vom Gegner übernommen), konnte eine Baustelle als Ersatz für ihre verlorene Ware eine bekommen, die im selben Augenblick vernichtet wurde. Sie merkte sich eine Ware, die es nicht mehr gab. Jetzt nimmt `noFlag::DestroyWares` zuerst alle Waren von der Fahne. Test: `SiteForgetsTheWaresOfALostFlag`. Dazu prüft das Speichern jedes gemerkte Ereignis: Gibt es eins nicht mehr, steht es im Log, und der Spielstand wird trotzdem geschrieben. |
| 2026-12-27 | **Umkreis vor dem Bauen, Verbrauch je Gebäude, Gruppen, Werte der Werkzeuge** (T91, T75, T92, T93, Nutzer 2026-12-26, F-247 „Ja“): Abschnitt „Oberfläche“. |
| 2026-12-30 | **Worth neu aufgebaut** (T109, F-275 bis F-280, Nutzer: „Es sollte halt so wie in der echten Welt berechnet werden, damit eine realistische Wirtschaft entstehen kann“, „Womit begründest du den Lohn von Siedlern 0.25-4? […] Das sollte realistisch berechnet werden. Nebenprodukte gibt es nicht mehr. Jede Ware hat ihren eigenen Preis“): Der Preis einer Ware enthält alle Kosten: Waren, Arbeit × Lohn, Ertrag von Gebäude und Boden, Weg. Lohn und Ertrag rechnet das Spiel aus der Partie: ohne Arbeitslose steigt der Lohn, mit Arbeitslosen deckt er genau das Leben eines Siedlers. Knappheit wandert durch die Warenkette, Nahrung, Wasser und Wärme steigen steiler. Alle benutzen denselben Preis. Ein Werkzeug muss mehr sparen, als es kostet, ein Gebäude hält nach 10 Minuten Verlust an. Abschnitt „Warenwerte“. Spielstand-Version 65. |
| 2026-12-31 | **Siedler nach Bedarf auf Gebäude verteilen** (T100, F-281 bis F-288, Nutzer: „Siedler angehaltener Gebäude werden wieder zu freien Siedlern und können andere Jobs übernehmen“, „Sonst kommt bei Foodmangel kein Siedler in meine zuletzt gebaute Fishery“, „Wieso kann ich jede einzelne Ware bestellen, aber keine Soldaten?“): Angehaltene Gebäude geben ihre Leute nach 1 Minute frei. Freie Siedler gehen an die Stelle, die je Arbeitsminute am meisten einbringt. Lager stellen weitere Träger zuletzt ein. Soldaten lassen sich bestellen. Die Kosten der Gebäude nennen die Leute. Abschnitt „Siedler nach Bedarf“. Spielstand-Version 66. |
| 2026-12-31 | **Worth, Antworten des Nutzers** (T109 „Worth neu aufbauen“): (1) Lebenskosten rechnen mit den Preisen von heute, nicht mit den normalen („Ist das nicht genau der realistischste Effekt“): Hunger hebt den Lohn. (2) Kein durchschnittliches Gebäude mehr, das beim Ertrag immer mitzählt („Nein, das verfälscht. Lieber sollten die Gebäude eine Anlaufzeit bekommen“): Die ersten 5 Minuten eines Gebäudes zählen in keinem Preis. (3) Werkzeuge entstehen nur, wenn jemand sie braucht („Wenn Werkzeuge nicht gebraucht werden, dann müssen sie nicht produziert werden“), ersetzt den Werkzeugvorrat (F-96, F-99) und F-210 für Werkzeuge. Wissensmedien weiter, solange einer Technologie Punkte fehlen. (4) Neue Spalte „Shortage“: Preis × fehlende Menge. Abschnitte „Warenwerte“, „Gesamtverteilung“ (Regel 4) und „Oberfläche“. Spielstand-Version 67. |
| 2026-12-31 | **Versorgung, Digger, Bronzeworks, Fischer, Mint, Klima** (F-289, T81, T105, T118 und neue Punkte des Nutzers: „Die Versorgung funktioniert nicht richtig. Bei vollem Lager bekommt trotzdem kaum jemand etwas.“, „Was ist mit den Diggern los?“, „Wieso hält diese Bronzeworks an?“): Bedarf an Wärme richtig gerechnet, keine gekürzte Nahrung bei der KI, Wartegrenze für Lagerträger, einfache Werkzeuge für Bauarbeiter und Planierer, Baustellen ohne Weg werden angeschlossen oder abgerissen, Waffen und Schilde für freie Soldatenplätze, Ziel „Beförderung“, sanfteres Klima und Hochland im Kartengenerator, Sinnprüfung in `ai-battle`. Spielstand-Version 68. |
| 2026-12-31 | **Nur herstellen, was sich lohnt** (T119, Nutzer: „Es muss sich lohnen das Werkzeug herzustellen. Schlechteres billiges Werkzeug kann auch gutes teures Werkzeug verdrängen. Es kommt ganz drauf an, was sich mehr lohnt. […] Das gilt für jede Ware.“ und zu den acht Regeln „Passt.“): Jeder Werkzeugplatz fragt genau das Werkzeug an, das dem Gebäude nach Abzug seiner Kosten am meisten bringt, sonst keins. Ein Abnehmer, dem mehrere Waren recht sind, bezahlt für keine mehr als für die billigste. Ohne Gewinn keine Herstellung, auch wenn die Ware fehlt. Alle Waffen haben zusammen einen Vorrat (seit 2027-01-01 keinen mehr, F-293). Ersetzt F-158 „Bessere Werkzeuge ersetzen schlechtere“. Abschnitte „Gesamtverteilung“ (Regel 4) und „Warenwerte“. Spielstand-Version 69. |
| 2026-12-31 | **Soldaten in Lagern werden versorgt** (T120, Nutzer: „dann sollten die Soldaten in Lagerhäusern auch versorgt werden“): Ein Lager mit Soldaten bestellt wie ein Militärgebäude, auch von den Fahnen, z. B. am Well. Sind Soldaten in Not, warten alle, denen es gut geht. Bis dahin verdursteten bis zu 100 Soldaten je Partie, weil Water nie in einem anderen Lager lag. Abschnitt „Wohnhäuser“, Regel 13. |
| 2027-01-01 | **Wer bei Mangel zuerst bekommt, kein Waffenvorrat, weniger Umlagern** (F-293, F-294, F-295, T121, Nutzer: „Ja“, „Ja“, „Soldaten sollen doch nicht mehr vor Siedlern sterben. Also erst Arbeitslose, dann Soldaten und dann der Rest.“, „Analysiere warum jetzt mehr verhungern und behebe das Problem.“): Im Hauptquartier sterben zuerst Siedler ohne Arbeit, dann Soldaten, dann alle anderen. In dieser Reihenfolge verzichten auch alle Häuser und Militärgebäude, wenn Nahrung, Wasser oder Wärme nicht reicht, sonst bekommt zuerst, wer schlechter versorgt ist. Vorher holten Bewohner ohne Arbeit alles weg, und wer arbeitete, verhungerte. Waffen entstehen nur noch für freie Soldatenplätze. In ein anderes Lager kommen nur so viele Stück, wie dem Besteller fehlen. Abschnitte „Wohnhäuser“ (Regeln 7, 8 und 13), „Gesamtverteilung“ (Regel 4) und „Transport: Träger in Gebäuden“ (Regeln 8 und 10). Spielstand-Version 70. |
| 2027-01-01 | **Inhaltsupdate Nutztiere, Schritt 1: Wildtiere** (T122, F-296, Nutzer: „Hier schon mal ein paar mehr Nutztiere.“, „Ok“): 13 neue Arten, Auerochse, Wildschwein, Wolf, Wildpferd und Rentier in weiteren Zonen, überall dieselben Klimagrenzen. Abschnitt „Inhaltsupdate Nutztiere“. |
| 2027-01-01 | **Inhaltsupdate Nutztiere, Schritt 2: Produkte, Futter und Mist** (T122, F-306, F-195, Nutzer: „eigentlich gibt jedes Tier Dünger ab.“, „1. Ja“): Jedes Schlachttier gibt Fleisch, Knochen, Sehnen, Talg und Haut oder Fell. Gleiche Produkte sind dieselbe Ware. Neu sind Mist, Heu, Luzerne, Ichu, Kalebasse und Eier. Der Skinner entfällt. Für ein Nebenprodukt allein arbeitet kein Gebäude. Abschnitt „Inhaltsupdate Nutztiere“. |
| 2027-01-01 | **Inhaltsupdate Nutztiere, Schritt 3: Rohstoffe** (T122, F-304, F-310, Nutzer: „Jade ist auf jeden Fall sinnvoll.“, „Ja, aber Quartzite und Rock Tools bleiben gleich.“): Küste, Salz, Gips und Beton, gediegenes Kupfer, Silber, Flussgold, Meteorite, Farben, Jade und Speckstein. Neue Gebäude ShoreGatherer, Saltworks und ConcreteWorks. Abschnitt „Inhaltsupdate Nutztiere“. |
| 2027-01-01 | **Inhaltsupdate Nutztiere, Schritt 4 bis 6: Höfe, Weide, Packtiere** (T122, F-299, F-302, F-307, F-309, Nutzer: „Was ist mit Ochsen? Die können Wägen ziehen. Der Wagen ist dann neben Futter als Verbrauchsgut für den Ochsen.“, „Es gibt ja wohl mehr Weidetiere als nur Yak und Rentier.“): 9 Höfe für 21 Tiere, ein Hof hält immer nur eine Art und wählt sie nach Wert und Klima. Herden weiden auf Grasland, Futter aus dem Lager nur, wo Gras fehlt. Packtiere mit eigenem Tempo, Ochse und Wagen. Abschnitt „Inhaltsupdate Nutztiere“. |
| 2027-01-01 | **Höfe und Farmen wählen nach dem Nutzen für die Wirtschaft** (Nutzer: „Es sollte das gewählt werden, was am meisten für die Wirtschaft bringt unter Berücksichtigung des Klimas. Das gilt auch für Pflanzenfarmen.“): Preis im ganzen Reich × Menge im Klima hier. Höfe wechseln die Tierart, sobald eine andere dauerhaft mindestens ein Viertel mehr bringt. Farmen zählen, was auf allen Feldern des Reichs steht, und holen besseres Saatgut auch bei vollem Vorrat. Abschnitte „Wachstum nach Klima“ und „Schritt 4: Höfe für mehrere Tierarten“. Spielstand-Version 72. |
| 2027-01-01 | **Soldaten im Landesinneren** (F-312, erster Teil von T14, Nutzer: „Ja“): Gebäude, die die KI ausdünnt, behalten 1 Soldaten und fordern keinen neuen an. Abschnitt „Besatzung im Landesinneren“. |

## Zuordnung Humankind → Siedler

| Humankind | Umsetzung im Zivilisationsmodus | Status |
|-----------|----------------------------------|--------|
| Technologiebaum | Lua-definierter Baum, Forschung kostet Wissenspunkte und Waren, schaltet Gebäude frei | **Fundament fertig** |
| Wissenschaft | Wissenspunkte (LWP/IWP/MWP) aus Gebäuden und eingelagerten Medien | WP aus Gebäuden fertig, Medien geplant (Phase 2) |
| Kulturen (exklusiv) | Exklusive Technologien (`exclusive = true`); wer zuerst fertig ist, bekommt sie | Exklusivität fertig, Kultur-Inhalte geplant |
| Legacy-Traits | Modifikatoren (Produktionstempo, Kampfkraft, Baukosten …), stapeln | geplant (Phase 3) |
| Emblematische Quartiere | Besondere Gebäude pro Kultur (Grafik der RttR-Völker wiederverwenden) | geplant |
| Emblematische Einheiten | Soldaten mit Kultur-Boni (Stärke, Tempo); echte Einheitentypen später | geplant |
| Zeitalter | Ebenen des Baums (`era = 0…6`), keine eigene Aufstiegsmechanik | fertig (als Datenfeld) |
| Strategische Ressourcen | Neue Rohstoffe und Warenketten (Lehm, Ton, Papyrus, Baumwolle …, später Pferde, Salpeter …), verteilt nach Klimazonen | Verteilung nach Klima/Zone/Terrain fertig (Welt Stufe 1), neue Rohstoffe geplant (Phase 3) |
| Wunder | Großbaustellen mit hohen Warenkosten, exklusiv | geplant |
| Civics, Stabilität, Einfluss | Später; Stabilität z. B. über Versorgung mit Luxuswaren (Wein …) | später |
| Religion | Tempel-Addon als Ausgangspunkt | später |
| Diplomatie, Handel | Bündnis/Nichtangriffspakt und Handels-Addon existieren bereits | später |
| Ereignisse | Lua-Scripting | später |
| Straßen-Fortschritt | Korb, Tragegestell, Handkarren → Esel mit Futter → Trägerstationen → Ochsenkarren auf befestigten Straßen → Flussboote → Eisenbahn über Technologien | Korb, Tragegestell und Handkarren und Esel mit Futter fertig (T85), der Rest als Konzept |

## Technologiebaum (Fundament)

### Datenformat

Datei: `data/RTTR/gamedata/civ/techtree.lua` (eingebunden von `civ/default.lua`).
Wird nur geladen, wenn der Zivilisationsmodus aktiv ist; ein Fehler darin betrifft normale Spiele also nicht
(er wird ins Log geschrieben und der Baum ist dann leer). Im Debug-Build hält ein unbekannter Schlüssel (Tippfehler)
mit einer Assertion an.

```lua
rttr:AddTechnology{
    name = "agriculture",            -- eindeutiger Bezeichner (für Savegames, Voraussetzungen)
    title = "Ackerbau",              -- Anzeigename
    description = "…",               -- Beschreibungstext
    era = 0,                         -- Zeitalter/Ebene 0…6
    requires = { "toolmaking", { "milling", "animal_husbandry" } }, -- Voraussetzungen, VORHER definiert (keine Zyklen);
                                     -- eine Liste in der Liste = mindestens eine davon
    knowledge = { LWP = 4 },         -- Kosten in Wissenspunkten (LWP, IWP, MWP)
    cost = { Boards = 4, Stones = 2 }, -- Warenkosten nach Tags wie die Baukosten: Stones = 2 nimmt 2 Waren mit dem
                                     -- Tag Stones, auch gemischt (Cobblestones, LoamBrick). Auch die lange Form
                                     -- { { tags = { "Wood", "Hardwood" }, amount = 2 } }
    time = 60,                       -- Mindestdauer in Sekunden ab Forschungsbeginn (optional)
    unlocks = { buildings = { "Farm", "Mill" } }, -- Bezeichner wie im Enum BuildingType
    exclusive = false,               -- true: nur ein Spieler kann sie bekommen (Kulturen, Wunder)
    addon = "WINE",                  -- optional: Technologie gibt es nur, wenn dieses Addon aktiv ist
    aiPriority = 50,                 -- optional: höher = KI forscht früher
}
```

### Regeln

- Jedes Gebäude, das von irgendeiner Technologie freigeschaltet wird, ist zu Spielbeginn gesperrt.
  Alle anderen Gebäude (Grundwirtschaft) sind sofort verfügbar.
- Ein Spieler forscht immer an höchstens einer Technologie. Bereits bezahlte Waren bleiben pro Technologie gespeichert,
  ein Wechsel kostet also nichts.
- Alle 2 Sekunden werden fehlende Kosten aus dem freien Bestand der Lagerhäuser entnommen (nur Waren, die nicht schon
  bestellt sind). Nimmt ein Eintrag mehrere Waren (Tag), geht immer eine der Ware weg, von der gerade am meisten in
  den Lagern liegt. Einträge, zu denen weniger Waren passen, werden zuerst bezahlt (`cost = { Stones = 4,
  LoamBrick = 1 }`: zuerst der Ziegel). Gespeichert ist je Technologie, wie viel je Eintrag bezahlt ist und welche
  Waren es waren; erstattet werden genau diese (Spielstand-Version 43). Sind alle Waren bezahlt, ist die Mindestdauer um und sind genug Wissenspunkte verfügbar, ist die
  Technologie erforscht; erst dann werden die WP abgebucht.
- Exklusive Technologien: Sobald ein Spieler sie abschließt, sind sie für alle anderen gesperrt;
  deren bereits bezahlte Waren gehen zurück in ihr erstes Lagerhaus (WP waren noch nicht abgebucht).
- Savegames speichern die Technologien **namentlich**, damit Änderungen am Lua-Baum alte Spielstände nicht zerstören.
- Die Computer-KI (AIJH) wählt selbstständig Forschungen: zuerst, was sie sofort bezahlen kann, dann nach `aiPriority`,
  dann die günstigste. Hängt eine Forschung länger als ca. 2,5 Minuten mangels Waren, wechselt sie zu einer bezahlbaren
  (der Fortschritt bleibt erhalten). Gesperrte Gebäude plant sie nicht.
- Bekannte Schwäche des Lagerhaus-Modells: Zwischenprodukte (Getreide, Eisen, Münzen …) gehen meist direkt an
  verarbeitende Gebäude und liegen selten im Lager. Solche Kosten werden dann langsam bezahlt. Eine Möglichkeit wäre ein
  Gebäude, das die Waren wie ein normales Gebäude **bestellt** (siehe offene Fragen).

### Testen ohne Grafik

`ai-battle` (Headless-KI-gegen-KI) zeigt im Zivilisationsmodus zusätzlich den Forschungsstand:

```sh
# civ.ini:  [addons]  19922944=1   (0x01300000 = Zivilisationsmodus)
ai-battle --map RTTR/MAPS/NEW/GreenPlains.SWD --ai aijh --ai aijh --settings civ.ini --maxGF 144000
```

Ein Replay ohne Grafik abspielen (z. B. um einen Absturz zu finden): `ai-battle --play-replay <datei.rpl>` führt die
aufgezeichneten Befehle aller Spieler GF für GF aus und vergleicht die Prüfsummen (asynchron = andere Spieldaten als im
aufgezeichneten Spiel, die Lua-Dateien müssen dieselben sein). `--replay-ais` lässt dabei die KI-Spieler mitlaufen (ihre
Befehle werden nicht ausgeführt, die aufgezeichneten schon; die KI würfelt anders als im Spiel). Mit einem Build mit
AddressSanitizer (`-fsanitize=address,undefined`) zeigt das Speicherfehler mit Aufrufliste.

Stand 2026-10-18 (Karte GreenPlains, 2 Stunden Spielzeit): Ohne Wein/Leder/Köhlerei erforschen zwei AIJH alle bzw.
fast alle der 16 verfügbaren Technologien; mit allen Addons erforschen drei AIJH 17–18 von 20.
Am längsten hängen Technologien, die Zwischenprodukte kosten (Burgenbau: Münzen, Gerberei: Schinken).

Stand 2026-10-21 mit Wissenspunkten (gleiche Karte, 2 Stunden): ohne Addons 16 von 16, mit allen Addons 17–18 von 20.
Die WP bremsen die KI also nicht. Ihre Gesamt-WP liegen nach 15 Minuten bei etwa LWP 30 / IWP 50 / MWP 25, nach einer
Stunde bei 90–135 je Art und nach zwei Stunden bei 80–210, die Summe aller WP-Kosten dagegen nur bei 41–50 je Art.
Testweise verdreifachte WP-Kosten: Die KI erforscht trotzdem 16–19 von 20, die verfügbaren WP sinken dabei teils unter
null. `ai-battle` zeigt die WP jedes Spielers als „verfügbar/gesamt“ an.

### Code-Überblick

| Teil | Ort |
|------|-----|
| Addon-Schalter (ID `0x01300000`) | `libs/s25main/addons/AddonCivilization.h` |
| Rohdaten aus Lua | `libs/libGamedata/gameData/TechnologyDesc.*`, `GameDataLoader::AddTechnology` |
| Aufgelöster Baum (Enums) | `libs/s25main/civ/TechTree.*` |
| Forschungsstand pro Spieler | `libs/s25main/civ/PlayerResearch.*` (in `GamePlayer`) |
| Forschungs-Logik | `libs/s25main/civ/Research.*` (aufgerufen aus `Game::RunGF`) |
| Spielbefehl | `gc::SetResearch` (`GameCommands.h`) |
| Fenster | `libs/s25main/ingameWindows/iwResearch.*` (Hauptauswahl → „Research“) |
| Tests | `tests/s25Main/integration/testResearch.cpp`, `testCivContent.cpp`, `tests/libGameData/testGameData.cpp` |
| Wissenspunkte (Arten, Berechnung) | `libs/s25main/civ/Knowledge.*` |
| Waren, Werkstätten, Tags aus Lua | `libs/libGamedata/gameData/CivContentDesc.*`, `libs/s25main/civ/Content.*`, `civ/Looks.h`, `figures/nofCustomWorker.*` |
| Gruppen aus Eingängen und Produkten | `RecipeDesc`, `OutputDesc` (`CivContentDesc.*`), `civ::ProductionRecipe` (`Content.*`), `civ/Recipes.*` (Wahl der Gruppe), `nobUsual::TakeRecipeProducts`, `nofBuildingWorker::ChooseRecipe` / `ProducedWare` |
| Wahl des Wissensmediums | `civ::getMediaWeights` (`Recipes.*`), `nofBuildingWorker::ChooseKnowledgeProduct`, Bedarf: `calcKnowledgeDemand` (`WareValues.*`) |
| Nutzen eines Werkzeugs | `civ/ToolBenefit.*`, `nobUsual::OrderTools` |
| Verteilung der Siedler auf Stellen (T100) | `GamePlayer::FillBestJobs`, `nobUsual::UpdateStaff`, `WareValues::GetJobIncome` |
| Lohn, Ertrag der Gebäude, Wege, Preise, Verlust | `civ/ProductionCosts.*`, `civ/WareValues.*`, `civ::isMakingLoss` (`Recipes.*`) |
| Umkreis eines Bauplatzes | `civ/PlaceSurvey.*`, `ctrlBuildMenu` |
| Eigene Regler, `outputChoice = "tools"` | `civ::Regulator`, `PlayerResearch::Get/SetRegulatorValues`, `gc::SetRegulatorValues`, `iwDistribution::AddRegulatorTab`, `nofCustomWorker::ChooseTool` / `ChooseWeightedProduct` |
| Bevölkerung: Behausungen, Bedürfnisse, neue Siedler | `libs/s25main/civ/Population.*`, Abschnitt „Bevölkerung: Wohnhäuser und Bedürfnisse“ |
| Medien-WP, Bibliothek | `civ::calcTotalKnowledge` (`Knowledge.cpp`), `nobUsual` (Bibliotheks-Modus), `iwWorkplace`, KI: `BuildingPlanner::UpdateCustomBuildingsWanted` |
| Inhalte | `data/RTTR/gamedata/civ/` (`wares.lua`, `workshops.lua` mit den Wissenspunkten aller Gebäude, `tools.lua`, `techtree.lua`) |

## Wissenspunkte

### Regeln

- Drei Arten: **LWP** (Landwirtschaft), **IWP** (Industrie), **MWP** (Militär).
- **Gesamt-WP** = WP aller fertigen Gebäude (+ später WP der eingelagerten Medien). Baustellen zählen nicht,
  Militärgebäude zählen ab Fertigstellung (auch unbesetzt). Ein Gebäude kann negative WP haben (Katapult −5 MWP).
- **Verfügbare WP** = Gesamt-WP minus die WP, die für abgeschlossene Forschungen ausgegeben wurden. Sie dürfen negativ
  werden (Gebäude zerstört, Katapult gebaut); dann schließt keine Forschung mit Kosten in dieser Art mehr ab, bis wieder
  genug da ist. Erforschte Technologien bleiben immer erhalten.
- Die Kosten werden erst beim Abschluss abgebucht; eine Forschung darf also auch ohne genug WP begonnen werden
  (Waren und Mindestdauer laufen schon). Folge: Die Summe der WP-Kosten aller erforschten Technologien kann die
  Gesamt-WP nur übersteigen, wenn danach Gebäude verloren gingen.
- Intern wird in Zehntel-WP gerechnet (für die 0,5-fache Wertung der Medien in Lagern), angezeigt mit einer
  Nachkommastelle.
- Medien (Phase 2): zählen in Lagerhaus, Hauptquartier und Hafen 0,5-fach, in einer Bibliothek 1-fach. Einstellbar je
  Gebäude und je Medium, siehe „Wissenspunktefaktor“.

### Datenformat

Überholt (C1, 2026-11-25): Die WP stehen in `workshops.lua` (`knowledge` in `rttr:SetBuilding` bzw.
`rttr:AddWorkshop`), `knowledge.lua` ist gelöscht. Früher:

Datei: `data/RTTR/gamedata/civ/knowledge.lua`. Jede Zeile gibt die WP eines fertigen Gebäudes an; nicht genannte
Gebäude und Arten zählen 0. Die Kosten einer Technologie stehen in `techtree.lua` unter `knowledge`.

```lua
rttr:SetBuildingKnowledge{
    Headquarters = { LWP = 5, IWP = 5, MWP = 5 },
    Woodcutter   = { IWP = 2 },
    Catapult     = { MWP = -5 },
}
```

Werte des Nutzers (2026-10-20): LWP – Fischer 2, Jäger 2, Brauerei 1, Brunnen 1, Bauernhof 3, Bäcker 3, Mühle 3,
Schweinezucht 4, Eselzucht 4, Fleischerei 3, Förster 1, Lagerhaus 1, Hafen 1, Hauptquartier 5, Weinberg 4, Winzerei 3.
IWP – Holzfäller 2, Sägewerk 3, Förster 1, Steinbruch 2, jede Mine 1, Köhler 4, Bauernhof 1, Lagerhaus 1,
Waffenschmiede 2, Eisenschmelze 3, Schlosserei 3, Werft 3, Münzprägerei 3, Hauptquartier 5, Hafen 1, Abdecker 2,
Gerberei 3, Tempel 3. MWP – Lagerhaus 1, Hafen 1, Hauptquartier 5, Baracke 2, Wachstube 3, Wachturm 4, Festung 5,
Spähturm 1, Brauerei 1, Katapult −5, Waffenschmiede 1, Lederei 3.

Die WP-Kosten der Technologien sind Startwerte von Claude (2026-10-21). Alle Werte legt ab jetzt der Nutzer fest.

## Datenschicht: Waren, Werkstätten und Tags aus Lua

### Prinzip

- Die Enums `GoodType`, `BuildingType` und `Job` haben **freie Plätze** (Slots) hinter den eingebauten Werten:
  512 Waren (`GoodType::Custom0` …), 128 Gebäude (`BuildingType::Custom0` …) und 128 Berufe (`Job::Custom0` …, einer
  pro Werkstatt), seit 2026-11-24 (vorher 64/32/32). Lua belegt sie in der Reihenfolge der Definition. Unbenutzte Plätze
  sind überall ausgeblendet.
- `civ::Content` (`libs/s25main/civ/Content.*`) löst die Lua-Definitionen auf. Der `TechTree` besitzt den Content; im
  laufenden Spiel ist er „aktiv“ (`civ::getActiveContent()`), damit globale Tabellen ohne Zugriff auf die Welt die
  neuen Einträge kennen: `WARE_NAMES`, `BUILDING_NAMES`, `BUILDING_COSTS`, `BUILDING_SIZE`, `BLD_WORK_DESC`,
  `JOB_NAMES`, `JOB_CONSTS`, `JOB_SPRITE_CONSTS`, `STD_TRANSPORT_PRIO` liefern für die Slots die Werte aus Lua.
- **Platzhaltergrafik:** Jede neue Ware, Werkstatt und jeder Arbeiter nennt ein eingebautes Vorbild (`look`), dessen
  Grafiken verwendet werden (`civ::getLook`). Eigene Grafiken folgen später.
- **Werkstätten** sind normale Produktionsgebäude (`nobUsual`) mit dem Arbeiter `nofCustomWorker`: Er holt die
  Eingangswaren, arbeitet `workTime` Sekunden im Gebäude und trägt das Produkt heraus. Die Werkstatt wird
  automatisch als Abnehmer ihrer Eingangswaren eingetragen.
- **Tags:** Jede Ware hat ihren Bezeichner als Name-Tag, dazu optional Warenarten (`kind`, ein Tag oder eine Liste
  beliebig vieler Tags, seit 2026-11-24) und Eigenschaften (`properties`). Eine Tag-Abfrage trifft alle Waren, die alle
  genannten Tags haben. Mit `inheritProperties` bekommt das Produkt die Eigenschaften der verbrauchten Ware
  (Nadelholz → Nadelholzbretter); Warenarten werden nicht weitergegeben.
- Bisherige Grenzen: höchstens 3 Eingangswaren pro Werkstatt (bei `consume = "each"` trifft jeder Eingang genau eine
  Ware, bei `"any"` wird wie bei Minen eine Ware des größten Vorrats verbraucht); Baukosten nur Bretter und Steine;
  Arbeiter ohne eigene Arbeitsanimation.
- **Spielstände:** Version 18. Gespeichert wird die Liste der belegten Slots; ein Spielstand lädt nur, wenn die
  Lua-Definitionen dazu passen. Neue Waren und Werkstätten dürfen hinten angefügt werden, bestehende dürfen nicht
  gelöscht, umbenannt oder umsortiert werden. Ältere Spielstände (ohne Slots) laden weiter.
- In der Lager- und Warenübersicht stehen neue Waren und Arbeiter auf eigenen Seiten. Neue Werkstätten erscheinen im
  Baumenü (nach Größe), in der Gebäudestatistik, der Produktivitätsübersicht und der Baureihenfolge.

### Gruppen aus Eingängen und Produkten: `recipes` (Stand 2026-12-22, ersetzt die Nebenprodukte)

Idee des Nutzers (Kommentar bei der CowFarm in `workshops.lua`, Aufgabe T47, Antworten zu F-126, F-127 und F-128 vom
22.12.). Vorher gab es Produkte in `workshops.lua` und Nebenprodukte in einer eigenen Datei `byproducts.lua`. Jetzt steht
alles, was ein Gebäude herstellt, an einer Stelle.

```lua
rttr:AddWorkshop{ name = "CowFarm", ...,
    recipes = {
        { inputs = { "Grain" }, outputs = { "Cow" } },
        { inputs = { "Grain", { tags = "Bucket", amount = 0.2 } }, outputs = { "CowMilk", { "Cow", steps = 3 } } },
    },
}
```

**Regeln**

1. **Ein Arbeitsschritt gehört zu genau einer Gruppe.** Er verbraucht alle Eingänge dieser Gruppe und bringt jedes ihrer
   Produkte einen Schritt weiter. Beispiel oben: Ein Schritt der 2. Gruppe macht aus 1 Grain und 0,2 Bucket 1 CowMilk und
   ein Drittel Cow; nach 3 solchen Schritten ist die Kuh da.
2. **Menge eines Produkts:**
   - ohne Angabe oder mit `steps`: Jeder Schritt spart `outputRatio` + Bonus der Werkzeuge für das Produkt an; hat es
     `steps` zusammen (Standard 1), entsteht es.
   - `amount` (über 0 bis 8, Kommazahlen): **feste Menge je Schritt**, egal welcher `outputRatio` und welche Werkzeuge.
     Beispiel Kitchen mit `outputRatio = 3` und `{ "WoodenBucket", amount = 0.9 }`: je Schritt 3 Meal, aber nur 0,9
     Eimer, weil ein Schritt auch nur einen Eimer Wasser verbraucht. `steps` und `amount` zusammen sind ein Ladefehler.
   - Jede Gruppe spart für sich: Die Drittel-Kuh der 2. Gruppe zählt nicht für die Kuh der 1. Gruppe. Angefangene
     Stücke gehen nicht verloren: Das Drittel bleibt gespeichert, bis die 2. Gruppe wieder arbeitet.
3. **Technologie je Produkt:** `technology = "bone_carving"` (Bezeichner aus `techtree.lua`, ein unbekannter ist ein
   Ladefehler). Vorher spart das Gebäude nichts dafür an. Gilt auch in `outputs`. Das Forschungsfenster zeigt bei der
   Technologie „New products: Bones (Hunter, Slaughterhouse)“.
4. **Wahl der Gruppe** (`civ::chooseRecipe`, bei mehreren Gruppen zu Beginn jedes Arbeitsschritts):
   - Möglich sind nur Gruppen, deren Eingänge für den Schritt im Gebäude liegen und von deren erforschten Produkten
     mindestens eins gebraucht wird (kein Überschuss, nicht vom Spieler angehalten) oder bestellt ist.
   - Gruppen mit einem bestellten Produkt gehen vor.
   - Sonst gewinnt der höchste Wert: Summe der Produkte des Schritts (Menge × Warenwert) minus Summe der Eingänge (Menge
     × Preis der billigsten Ware, die der Platz nimmt). Beide zählen mit demselben Preis (Abschnitt „Warenwerte“).
     Hat der Spieler im Fenster „Gesamtverteilung“ einen Wert von Hand eingestellt, ersetzt er die Knappheit (x0.10 bis
     x10). Gleicher Wert: die zuerst genannte Gruppe. Von austauschbaren Waren zählt der Preis der billigsten
     (`GetUseWorth`, Abschnitt „Warenwerte“).
   - Eine Gruppe, die seit 10 Minuten Verlust macht, wählt es nicht (Abschnitt „Warenwerte“, „Verlust“).
   - Beispiel: Cow ist 20 wert, CowMilk 9, Grain 5, Bucket 10. Gruppe 1: 20 − 5 = 15. Gruppe 2: 9 + 20 ÷ 3 − 5 − 0,2 × 10
     = 8,7. Das Gebäude macht eine Kuh. Wird Milch knapp und steigt auf 18, ist Gruppe 2 mit 17,7 besser.
5. **Eingänge:** Gruppen, die genau dieselben Waren nennen, teilen sich einen Platz im Gebäude (Grain). Überschneiden sie
   sich nur zum Teil, gehört die Ware der ersten Gruppe, die sie nennt: Die Slaughterhouse hat erst eine Gruppe mit `Cow`
   (mit CowSkin), dann eine mit `Animal`; die zweite nimmt alle Tiere außer Kühen. Waren für eine Gruppe, deren Produkte
   gerade alle Überschuss sind, bestellt das Gebäude nicht.
6. **Anhalten:** Das Gebäude hält erst an, wenn alle erforschten Produkte aller Gruppen Überschuss sind (Nutzer,
   2026-11-21: Jedes noch gebrauchte Produkt hält es am Laufen). **Ausnahme: Waren, die nur zurückkommen** (F-131, Nutzer
   2026-12-22). Das ist ein Produkt mit fester Menge (`amount`), das schon in einem Eingang der Gruppe steckt. Beispiel
   Kitchen: Der Well macht Water mit einem WoodenBucket, die Kitchen gibt ihn zu 0,9 zurück. Es entsteht kein neuer Eimer.
   Ist Meal Überschuss, hält die Kitchen an, auch wenn Eimer gebraucht werden, und eine Bestellung an Eimern erfüllt sie
   nicht. CowSkin bei der Slaughterhouse kommt nicht zurück (keine Kuh wird aus einem CowSkin gemacht) und hält das
   Gebäude weiter am Laufen. Das Spiel erkennt solche Waren aus den Spieldaten (`EconomyGraph::FindReturnedProducts`,
   `BuildingProducts::IsOnlyReturned`), in Lua ist nichts einzustellen. Betroffen sind Kitchen, Bakery, PigFarm, Brewery,
   Vineyard und PapyrusPress. Die KI rechnet solche Waren nicht als hergestellt, zieht sie aber vom Bedarf ab: Braucht die
   Kitchen 1 Water je Schritt, muss die WoodWorkshop nur 0,1 Eimer je Schritt neu herstellen (`returning_`). Test:
   `ReturnedWaresDoNotKeepItRunning`.
7. **Wo es geht:** jede Werkstatt und jedes eingebaute Produktionsgebäude. Farm, Woodcutter, Hunter und Skinner haben
   genau eine Gruppe, ebenso Sammler und Plantagen, die nur ein Vorkommen oder eine Pflanze nutzen. Mehrere Gruppen sind dort
   möglich, wenn jede ihr eigenes `object` hat (Abschnitt „Mehrere Vorkommen, Pflanzen oder Erze in einem Gebäude“). Bei Plantagen und der Farm verbraucht das Pflanzen die Eingänge, das Ernten bringt die
   Produkte. `tree = "Birch"` (nur Woodcutter): Das Produkt entsteht nur, wenn er einen Baum dieser Art gefällt hat.
   Ein Eintrag je Gruppe darf mehrere Wissensmedien treffen; der Bedarf wählt
   eins davon, die anderen Produkte der Gruppe entstehen dazu (PapyrusPress).
8. **`outputs` ohne Gruppen** heißt weiter: Das Gebäude **wählt** je Schritt **eins** seiner Produkte (Metalworks: eine Axt
   oder eine Säge, WoodWorkshop). `inputs`, `outputs` oder `inheritProperties` neben `recipes` ist ein Ladefehler.
   Grenzen: 200 Gruppen und 100 verschiedene Eingänge je Gebäude (seit 2026-12-29, vorher je 20). Welche Gruppen an
   einem Platz möglich sind, merkt sich die Inputverteilung in `civ::RecipeMask`, je Gruppe ein Bit.
9. **Eigener Platz** (`separate = true` an einem Eingang, 2026-12-23): Überschneiden sich die Waren zweier Gruppen nur zum
   Teil, gehört eine Ware sonst der ersten Gruppe, die sie nennt (Slaughterhouse: erst Cow, dann alle anderen Tiere).
   Ein Eingang mit eigenem Platz nimmt sie trotzdem. Beispiel WoodWorkshop: Die Werkzeuge brauchen `fastener` (Rope,
   Resin, Pitch ...), die Fackel `flammable` (Resin, Pitch, BirchBark ...). Resin kann in beide Plätze geliefert werden.
   RodAndLine und Bow brauchen nur `Rope` (Nutzer, 2026-12-26), ebenfalls mit eigenem Platz, damit Rope für Spindel, Hammer,
   Presse, Tragegestell und Handkarren weiter als `fastener` zählt.
   Test: `SeparateInputTakesWaresOfOtherRecipes`.

**Fenster:** Das Gebäudefenster zeigt bei mehreren Gruppen, welche gerade läuft und was sie herstellt. In der
„Gesamtverteilung“ stehen jetzt auch Saatgut, Setzlinge, Knochen usw. als normale Produkte.

**KI und Prognose:** `EconomyGraph` hat je Gruppe ein Rezept (`GetRecipes`; damit plant der Bauplaner Ketten rückwärts) und je
Gebäude eins mit dem Mittel über alle Gruppen (`GetBuildingRecipes`; damit rechnen Prognose und Bilanz, was ein Gebäude
im Durchschnitt braucht und bringt). Braucht die KI ein Produkt, das erst eine Technologie freigibt, forscht sie danach
(`ResearchTarget`: Gebäude oder Produkt).

**Umstellung der Daten:** Hunter, Slaughterhouse, Farm, alle Plantagen, SheepFarm, CowFarm, SealHunter, Kitchen, PigFarm,
Brewery, Vineyard, PapyrusPress, Bakery, Skinner, Woodcutter und HoneyCollector. Das bringt diese Änderungen im Spiel:
- CowFarm nach dem Beispiel des Nutzers: Schlachtvieh kostet in Gruppe 1 einen Schritt.
- CowSkin (0,3 je Kuh) entsteht bei der Slaughterhouse beim Schlachten der Kuh, nicht mehr bei der CowFarm.
- Eimer kommen als feste Menge je Schritt zurück, nicht mehr je hergestelltem Produkt (vorher bei `outputRatio = 3`
  dreimal so viele, wie Wasser verbraucht wurde).

**Code:** Lader `parseRecipes`, `parseOutput`, `splitOutputs` (`CivContentDesc.cpp`); `Content::resolveRecipes`,
`InputSlot::recipeAmounts`; `nobUsual`: gewählte Gruppe `chosenRecipe_`, Sparwerte und Vorausbezahltes je Gruppe, im
Spielstand (Version 44, ältere laden nicht). Tests: `CivRecipesSuite`.

### Mehrere mögliche Produkte (Stand 2026-11-12)

Überholt in Teilen (2026-11-25): `output` gibt es nicht mehr, `outputs` übernimmt alles (siehe „Notizen aus den
Lua-Dateien, Schritt 3: Arbeitsschritte je Produkt und Werkzeug-Ratios“).

- Produkte: `output` (eine Tag-Abfrage, darf mit `outputChoice` mehrere Waren treffen) oder `outputs` (Liste, jeder
  Eintrag trifft genau eine Ware, höchstens 16; nicht für Sammler, Plantagen, Minen und nicht mit `inheritProperties`).
  Aufgelöst in `civ::Content` (`CustomBuilding::productChoice`,
  `productChoices`).
- **`outputChoice` gibt es seit 2026-12-29 nicht mehr** (Nutzer: „das ist doch längst veraltet oder nicht?“), in Lua ist es
  ein Ladefehler mit Hinweis. Sind alle Produkte Wissensmedien mit `knowledge` genau einer Art, erkennt das Spiel das
  selbst (`Content::FindMediaTypes`) und wählt nach dem Bedarf der Forschung (`ProductChoice::Knowledge`). Wissensmedien
  und andere Waren zusammen in `outputs` sind ein Ladefehler, dafür gibt es `recipes`.
- Mehrere andere Produkte: die Gesamtverteilung wählt (`ProductChoice::Distribution`, Abschnitt „Gesamtverteilung“).
  Eigene Regler (`rttr:AddRegulator`) gibt es seit 2026-11-21 nicht mehr.
- Spielstand Version 23: Reglerwerte (nach Name; unbekannte Regler fallen weg, neue Einträge bekommen den Startwert)
  und das gewählte Werkzeug des Arbeiters.

### Ertrag pro Arbeitsschritt: `outputRatio` (Stand 2026-11-12)

Überholt in Teilen durch „Notizen aus den Lua-Dateien, Schritt 3: Arbeitsschritte je Produkt und Werkzeug-Ratios“
(2026-11-25): Kosten je Produkt, Wahl des Produkts, Werkzeug-Bonus je Tag und negativ, Werkzeuge des Schritts.

- Wert in Hundertsteln (`parseOutputRatio`, 0–800): Werkstatt `WorkshopDesc::outputRatio`, eingebautes Gebäude
  `WorldDescription::buildingOutputRatios` (`rttr:SetBuildingOutputRatio`, seit C1 `outputRatio` in `rttr:SetBuilding`),
  Bonus des Werkzeugs `ToolDesc::outputRatio`. `Content::GetOutputRatio(BuildingType)` ist der Grundwert (Standard 100).
- `nobUsual::GetOutputRatio` = Grundwert + Bonus aller Werkzeuge in Gebrauch, höchstens 800; außerhalb des
  Zivilisationsmodus immer 100. `BeginWorkStep` merkt sich den Wert des Schritts (vor der Abnutzung, wie das Tempo);
  ist er 0, arbeitet das Gebäude nicht (die Eingänge bleiben liegen).
- Ergibt ein Schritt eine Ware, ruft der Arbeiter `nofBuildingWorker::ProducedWare` (in `nofWorkman`, `nofFarmhand`,
  `nofHunter`, `nofSkinner`). `nobUsual::TakeNumProducts` zählt den Wert zum Rest der früheren Schritte
  (`outputCredit_`) und gibt die ganzen Waren zurück. Fest, ohne Zufall: 1,5 = 1, 2, 1, 2 …; Schritte ohne Ware (Fischer
  ohne Fang, Bauer beim Säen) zählen nicht.
- 0 Waren: Der Arbeiter trägt nichts hinaus (draußen: er kommt mit leeren Händen zurück). Mehr als 1: weitere Waren
  über `ProduceExtraWare` (Standard dieselbe Ware). Schlosserei, Kupferwerkstatt (`outputChoice`), Waffenschmiede
  (Schwert/Schild abwechselnd) und Tempel wählen jede Ware neu. Abbau: je Arbeitsschritt genau 1 Einheit des
  Vorkommens, egal wie viele Waren herauskommen (Nutzer, 2026-11-24; vorher 1 Einheit je Ware): Minen (auch Lua-Minen)
  und Brunnen eine Einheit, Steinmetz ein Stück des Steinhaufens, Sammler und Plantagen ein Stück des Objekts, Fischer
  ein Fisch. Holzfäller, Bauer, Jäger usw.: alle Waren aus demselben Baum, Feld, Tier.
- Alle Waren eines Schritts liegen in `carryList_` (Spielstand) und werden zusammen an die Fahne
  gelegt, mehr als 8 nacheinander (`GetNumWaresToPutNow`); bis 8 wartet der Arbeiter wie bisher, bis für alle Platz ist.
- Gebäudefenster: „Ertrag xN“ unter dem Tempo (wenn nicht 1 oder das Gebäude Werkzeugplätze hat).
- Spielstand Version 24: `stepOutputRatio_`, `outputCredit_`, `carryList_`.
- Ausgelieferte Daten setzen keine Werte (alle 1, Werkzeuge ohne Bonus); das Balancing macht der Nutzer.

### Baukosten nach Tags (Stand 2026-11-12)

- Überholt (C1, 2026-11-25): Die Kosten der eingebauten Gebäude stehen als `cost` in `rttr:SetBuilding`
  (`workshops.lua`), `buildingcosts.lua` ist gelöscht. Früher:
- Lua: `rttr:SetBuildingCost{ Gebäude = Kosten }` in `buildingcosts.lua` (dort stehen die bisherigen Kosten aller
  eingebauten Gebäude), `cost` in `rttr:AddWorkshop` im selben Format. Kurzform `{ Boards = 2, Stones = 1 }` (ein Tag je
  Eintrag, alphabetisch, da Lua-Tabellen keine Reihenfolge haben), Langform
  `{ { tags = { "Bretter", "Nadelholz" }, amount = 2 }, ... }` (in dieser Reihenfolge). Höchstens 4 Einträge und 31 Waren
  (`MAX_COST_ENTRIES`, `MAX_TOTAL_COST`; der Baufortschritt bleibt 1 Byte). Nicht genannte eingebaute Gebäude:
  `Boards`/`Stones` als Tags (passen auch auf neue Waren mit diesem Tag).
- Der Hafen ist ausgenommen: Expeditionen tragen Bretter und Steine (`HARBOR_BUILDING_COST`).
- Code: `CostEntry { tags, wares, amount }`, `BuildingCosts` (`gameTypes/BuildingTypes.h`); `BUILDING_COSTS[bld]` liefert
  `civ::Content::GetBuildingCost` (auch ohne Zivilisationsmodus, dann die Originalkosten).
- Baustelle (`noBuildingSite::Material` je Eintrag: geliefert mit Warentyp, verbaut, bestellt): `OrderConstructionMaterial`
  bestellt je Eintrag mit `GamePlayer::OrderWare(wares, goal)` (nächstes Lager mit irgendeiner passenden Ware
  `FW::HasAnyWare`, dort die erste vorrätige der Liste; sonst herrenlose Waren). `TakeWare` ordnet eine Ware dem Eintrag
  zu, für den gerade bestellt wird, sonst dem ersten, der sie braucht. Waren ohne Baustellen in der Verteilung (z. B.
  neue Bretter) finden Baustellen trotzdem (`FindClientForWare`).
- Bauarbeiter (`nofBuilder::ChooseWare`): streng in Listenreihenfolge, wartet auf den nächsten Eintrag, auch wenn
  spätere Waren schon da sind. Anzeige: im Zivilisationsmodus Gerüst = erste Hälfte, außerhalb wie im Original
  (`noBuildingSite::GetMaxProgress`, auch im Nebel).
- Baustellenfenster: eine Reihe je Eintrag (mehr als 8 Waren umbrechen, Fenster wächst); Bau-Tooltip zeigt „N boards“,
  den Warennamen oder die Tags. Waren an der Baustelle: Einträge abwechselnd links/rechts der Tür.
- Abriss mit Rückerstattung: je Eintrag die erste passende Ware.
- KI (`AIConstruction`): freier Bestand je Ware (`ConstructionMaterial = EnumArray<int, GoodType>`), Bedarf der Baustellen
  und Reserven werden greedy auf die passenden Waren verteilt.
- Spielstand Version 25 (ältere: Bretter/Steine kommen in die Einträge, die sie enthalten).

### Wissensmedien und Bibliothek (Schritte 4b, 4c; ohne Regler seit T90, 2026-12-27)

- **Welche Art eine Werkstatt macht, bestimmt der Bedarf**, wie bei jeder Werkstatt mit mehreren Produkten (Abschnitt
  „Gesamtverteilung“, Regel 6, `getMediaWeights`): bestellte Medien zuerst, dann die gebrauchten, gewichtet nach „Needed“.
  „Needed“ = Punkte, die der laufenden Forschung fehlen ÷ Punkte, die in 10 Minuten dazukommen (x0.10 bis x10).
  *Beispiel:* Der Forschung fehlen 12 IWP und 0 LWP. IWP-Medien stehen auf x10, LWP-Medien auf x0.10: Der BoneCarver macht
  nur IWP-Medien. Fehlen auch die 12 IWP nicht mehr, stehen beide auf x0.10.
- Haben alle Medien denselben Bedarf (z. B. ohne laufende Forschung), zählen die Punkte, die für alle Technologien fehlen,
  die der Spieler noch erforschen kann. *Beispiel:* offen sind 36 LWP und 12 IWP: im Mittel 3 LWP-Medien auf 1 IWP-Medium.
- Medien stehen im Fenster „Ware distribution“ mit Needed, Bestellung und A/M wie jede Ware. Überschuss: Regel 4 der
  Gesamtverteilung (F-152). Fehlt der laufenden Forschung nichts, entstehen sie nur aus Eingängen, die niemand anderem
  fehlen (Zustand `SavesInputs`, F-210).
- Den Regler „Wissen“ (Startwert 5/5/5, `rttr:SetKnowledgeDistribution`, `gc::SetKnowledgeDistribution`) gab es bis
  Spielstand-Version 56. Ein Aufruf in Lua ist jetzt ein Ladefehler.
- Bibliothek: Werkstatt mit `library = { capacity = 20 }` (ohne inputs/output/workTime). Sie ist Abnehmer der
  Wissensmedien, die in ihr mehr zählen als im Lager (siehe „Wissenspunktefaktor“), bestellt sie alle 10 Sekunden aus
  den Lagern (eins pro Durchlauf), solange Platz ist. „Produktion
  stoppen“ stoppt die Annahme. Das Gebäudefenster zeigt den Bestand. Wird sie zerstört, sind die Medien verloren.
- KI: Lua-Werkstätten mit Eingängen baut sie, sobald Eingangswaren im Lager liegen (1 + 1 je 10 Waren, höchstens 3),
  Werkstätten ohne Eingang einmal, Bibliotheken, wenn mehr Medien in Lagern warten als die vorhandenen noch aufnehmen
  (höchstens 5). Werkzeuge bestellt sie nicht: Die Gesamtverteilung steuert die Werkzeughersteller.
- KI: Sie stellt nichts ein. Ihre Werkstätten machen nach derselben Regel wie die eines Menschen die Medien, die ihrer
  laufenden Forschung fehlen.

#### Wissenspunktefaktor (`mediaFactor`, T6, F-52, Nutzer 2026-12-23)

Ein eingelagertes Wissensmedium bringt seine Wissenspunkte (`knowledge` in `wares.lua`) mal dem Faktor des Gebäudes, in dem
es liegt.
```lua
-- workshops.lua: Faktor des Gebäudes
warehouse = { capacity = 400, mediaFactor = 0.5 }   -- Headquarters, Storehouse, HarborBuilding und eigene Lager; Standard 0.5
library = { capacity = 20, mediaFactor = 1 }        -- Library; Standard 1
-- wares.lua: Ausnahme für ein einzelnes Medium, gilt vor dem Faktor des Gebäudes
rttr:AddWare{ name = "QuipuLWP", ..., knowledge = { LWP = 2 },
              mediaFactor = { Headquarters = 1, Storehouse = 1, HarborBuilding = 1, Library = 0 } }
```
Erlaubt sind 0 bis 10 mit höchstens einer Nachkommastelle. `mediaFactor` an einer Ware ohne `knowledge` oder für ein Gebäude,
das weder Lager noch Bibliothek ist, ist ein Ladefehler.

**Regeln:**
1. **Neue Medien** gehen in den Gebäudetyp mit dem höchsten Faktor, der noch Platz hat, bei gleichem Faktor in das nächste
   Gebäude (`GamePlayer::FindClientForMedium`). Unter Lagern mit gleichem Faktor kommt eins, in dem der Spieler die Ware
   sammelt, zuerst.
2. **Eine Bibliothek holt** ein Medium nur aus einem Lager, in dem es weniger zählt als in ihr
   (`GamePlayer::OrderMedium`). Bei Faktor 0 nimmt sie es nie (`nobUsual::TakesMedium`).
3. Zwischen Lagern wird nicht umgelagert.
4. Forschungsfenster, Forschung und KI rechnen mit denselben Faktoren (`Content::GetMediaFactor`). Die KI baut Bibliotheken
   nur für Medien, die dort mehr zählen.

| Medium | Punkte | im Lager | in der Bibliothek | liegt am Ende |
|---|---|---|---|---|
| Carved Bone | 1 | 0,5 | 1 | Bibliothek |
| Clay Tablet, Wax Tablet | 2 | 1 | 2 | Bibliothek |
| Papyrus Scroll, Parchment | 3 | 1,5 | 3 | Bibliothek |
| Quipu | 2 | 2 | nicht erlaubt | Lager |

Tests: `MediaFactorFromLua`, `LibraryFetchesOnlyWhatCountsMoreThere`, `NewMediaGoWhereTheyCountMost`.

### Datenformat

Dateien: `data/RTTR/gamedata/civ/wares.lua` und `civ/workshops.lua` (dort ausführlich erklärt, mit Beispiel).

```lua
rttr:AddWare{ name = "NeedleWood", title = "Nadelholz", kind = { "Holz", "Baumaterial" }, properties = { "Nadelholz" }, look = "Wood", transport = "Wood" }
rttr:AddWare{ name = "NeedleBoards", title = "Nadelholzbretter", kind = "Bretter", properties = { "Nadelholz" }, look = "Boards", transport = "Boards" }
rttr:SetWare{ Fish = { kind = { "Nahrung" } } }   -- Tags für eingebaute Waren
rttr:SetWare{ Wood = { name = "PineLog", kind = { "Wood", "Softwood" } } }   -- eingebaute Ware umbenennen

rttr:AddWorkshop{
    name = "Sawmill2", title = "Sägewerk", size = "medium", cost = { Boards = 2, Stones = 2 }, look = "Sawmill",
    worker = { title = "Säger", look = "Carpenter" }, tools = { tools = { "Saw" } },
    inputs = { "Holz" }, consume = "any", output = "Bretter", inheritProperties = true, workTime = 20,
}
```

Die Beispiele zeigen nur das Format; welche Waren und Werkstätten es gibt, legt der Nutzer fest.

## Kartenobjekte und eigene Grafiken (Lehm)

### Kartenobjekte

`civ/mapobjects.lua` definiert Objekte, die eine Werkstatt einsammelt (`rttr:AddMapObject{ name, title, sizes, look,
tint }`), z. B. `LoamDeposit`. Im Spiel ist das ein `noDeposit` mit Objektindex und Größe (0 = kleinste); jedes
Einsammeln macht es eine Größe kleiner, nach der kleinsten verschwindet es (mit `regrow` bleibt es leer stehen, siehe
„Nachwachsende Vorkommen“). In Karten stehen sie als Objekttyp
`0xD0 + Index % 32` mit dem Info-Byte `Größe + 32 * (Index / 32)` (bis zu 256 Objekte; Karten mit höchstens 16
Objekten sehen aus wie vorher: Typ `0xD0 + Index`, Info = Größe), nur im Zivilisationsmodus geladen. Kodierung in
`civ/MapCodes.h`. Der Kartengenerator setzt sie über eine Regel in `world/mapgen.lua` (`object = "LoamDeposit"`).

Eine Werkstatt mit `collect = { object = "LoamDeposit", radius = 8 }` ist ein **Sammler** (`nofCustomCollector`, wie
der Steinmetz): Der Arbeiter geht zum nächsten Objekt im Umkreis, arbeitet `workTime` und bringt das Produkt zurück.
Gibt es keins mehr, kommt die Meldung „Kein … mehr im Umkreis“. Die KI baut Sammler in die Nähe der Objekte und
reißt sie ab, wenn nichts mehr da ist (wie Steinbrüche).

**Eingänge eines Sammlers (Stand 2026-12-23):** Neben `collect` darf `inputs` (oder eine Gruppe in `recipes` mit Eingängen) stehen,
z. B. AsphaltDrawer mit `inputs = { "Bucket" }` und `collect = { object = "AsphaltLake", radius = 9 }`. Das gilt für
`rttr:AddWorkshop` und `rttr:SetBuilding`, auch für Woodcutter, Quarry, Fishery und Hunter in der Arbeitsweise des Originals.
- Der Arbeiter geht nur los, wenn die Waren eines Arbeitsschritts im Gebäude liegen. Sonst wartet er wie eine Werkstatt auf Waren.
- Verbraucht werden sie, wenn er etwas eingesammelt hat (`nofFarmhand::HandleDerivedEvent`, `nofHunter::HandleStateEviscerating`),
  wie das Saatgut der Plantagen (F-109). Ist das Objekt inzwischen weg, bleiben sie liegen.
- `inheritProperties` bleibt bei Sammlern ein Ladefehler: Ein Sammler hat genau ein Produkt.
- Die KI rechnet Eingänge und Vorkommen zusammen, wie schon bei den Minen (Nahrung und Erz).
- Tests: `CollectorConsumesItsInputs`, `CollectorsOfTheOriginalWithInputs`.

### Plantagen (Stand 2026-11-06)

- Kartenobjekte mit `growTime = <Sekunden>` (und optional `plantSize`, Standard `sizes`) können gepflanzt werden.
  Ein gepflanztes `noDeposit` (`noDeposit::CreatePlanted`) beginnt mit Größe 0 und wächst in gleichen Schritten bis
  `plantSize - 1` (Ereignis, gespeichert). Solange es wächst (`IsGrowing`), sammeln und ernten es weder Sammler noch
  Plantagen. Die Größen-Bilder (`Groesse<N>`) zeigen das Wachsen.
- Werkstatt mit `plant = { object = "PapyrusDeposit", radius = 4 }` = **Plantage** (`nofCustomPlanter`, Mischung aus
  Bauer, Förster und Köhler): Mit `output` erntet der Arbeiter ausgewachsene Objekte dieser Art im Umkreis (auch
  natürliche, eine Ware pro Gang, Klasse 1) und pflanzt sonst ein neues (Klasse 2). Ohne `output` pflanzt er nur.
  Die Eingänge (`inputs`, `consume` wie bisher, z. B. Wasser) müssen beim Losgehen im Gebäude liegen und werden erst
  **beim Pflanzen** verbraucht (Nutzer, 2026-12-15, F-109; vorher beim Losgehen). Ernten braucht nichts. Wird die
  Stelle unterwegs unbrauchbar (z. B. ein anderer Arbeiter hat daneben gepflanzt, eine Fahne steht darauf), pflanzt er
  nicht und verbraucht nichts: Das Saatgut bleibt im Gebäude, nur der Weg war umsonst. Gleiches gilt für den Bauern
  (Saatgut) und den Förster (Setzlinge).
- **Wo gepflanzt wird** (`nofCustomPlanter::CanPlantAt`): freier Platz (nur Deko/Schilder werden entfernt), kein
  Grenzstein, keine Straße, kein Gebäude, keine Baustelle, kein Feld oder Köhlerhaufen direkt daneben. **Kartenobjekte
  dürfen direkt nebeneinander stehen** (Nutzer, 2026-12-15, F-109): Figuren laufen durch Kartenobjekte hindurch wie
  durch Bäume (`PathConditionHuman`); Straßen, Fahnen und Gebäude bleiben auf ihnen verboten, Geologen stellen dort keine
  Schilder auf. Beispiel: Zwei ReedFarmer säen auf zwei benachbarten Punkten, beide Saaten gehen auf (vorher ging die
  zweite verloren). Fahnen dürfen daneben stehen wie bei Steinen
  (`BlockingManner::FlagsAround`); sonst bleibt bei den dichten Straßennetzen (vor allem der KI) im Umkreis kaum ein
  Platz (seit 2026-11-11). Das Objekt muss dort **natürlich wachsen** (`GrowsNaturallyAt`): eine Regel in
  `world/mapgen.lua` mit diesem Objekt passt mit `terrain`, `temperature`, `humidity`, `height` und hat dort ein
  Gewicht > 0. `zones`, `amount`, `hqDistance` zählen nicht (Wunsch des Nutzers: kein Zonen-Zwang). Ohne Regel wächst
  es auf jedem Land.
- Die Regeln kommen aus der Weltbeschreibung des Spiels (`world.GetDescription().mapGen.resources`). Der Inhalt des
  Zivilisationsmodus (`loadDefaultTechTree`) wird nur aus `gamedata/civ` geladen und kennt `mapgen.lua` nicht; bis
  2026-11-11 standen die Regeln dort und waren im Spiel leer, gepflanzt wurde deshalb auf jedem Land.
- Animation: Pflanzen wie der Förster bzw. säen wie der Bauer (`worker.look = "Farmer"`), Ernten wie der Sammler
  (zusätzlich Sense für `"Farmer"`). Eigene Bilder `Arbeiter_Pflanzen_<n>`. Beim Ernten keine „Kein … mehr“-Meldung
  (wie Bauer).
- KI: Plantagen und Minen will sie je 1 (wie Werkstätten ohne Eingang, begrenzt durch Arbeiter/Werkzeug).
  Plantage: Platz mit den meisten pflanzbaren Stellen und eigenen Objekten im Umkreis (mindestens 3, nicht neben einer
  gleichen Plantage), `AIPlayerJH::FindPlantationPosition`.

### Nachwachsende Vorkommen (Stand 2026-12-24, T11)

**Was es ist:** Natürliche Vorkommen, die leben (wilde Pflanzen, Robben, Schildkröten, Fische), gehen nicht mehr endgültig
zu Ende. Sind alle Waren geerntet, bleibt das Vorkommen leer auf der Karte stehen und füllt sich langsam wieder.

```lua
rttr:AddMapObject{ name = "WheatDeposit", sizes = 3, growTime = 300, plantSize = 3, regrow = 200, ... }
rttr:SetFishGrounds{ regrow = 25 }
```

**Regeln für Kartenobjekte** (`regrow` = Sekunden je Ware, 1 bis 3600, nicht bei Gästen)

1. Beispiel: Ein wildes Weizenfeld hat 3 Waren. Die GrainFarm erntet alle 3. Das Feld ist leer, verschwindet aber nicht.
   Alle 200 Sekunden wächst 1 Ware nach, nach 600 Sekunden sind es wieder 3.
2. Voll ist es mit so vielen Waren wie am Anfang des Spiels (der Kartengenerator würfelt 1 bis `sizes`), nie mit mehr.
3. Die Zeit beginnt mit dem ersten Ernten und läuft weiter, während geerntet wird.
4. **Ein leeres Vorkommen versperrt nichts.** Gebäude, Fahnen und Straßen dürfen darauf, Tiere laufen darüber, die Bauplätze
   rundum sind wie ohne Vorkommen. Wird darauf gebaut oder gepflanzt, ist es endgültig weg. Sobald wieder 1 Ware
   nachgewachsen ist, versperrt es seinen Knoten wie vorher.
5. **Wer pflanzt, nimmt ein leeres Vorkommen zuletzt.** Plantagen, Förster, Bauer, Winzer und Köhler suchen erst in ihrem
   ganzen Umkreis nach einem anderen Platz (`PointQuality::Class4` in `nofFarmhand::SearchPoint`). Ist ein Arbeiter schon
   auf dem Weg dorthin, wächst bis zu seiner Ankunft nichts nach (sonst wäre sein Weg umsonst).
6. **Gepflanzte Felder wachsen nicht nach.** Sie verschwinden mit der letzten Ware wie bisher.
7. Ein Sammler, in dessen Umkreis nur noch leere Vorkommen stehen, wartet. Die Meldung „Kein … mehr im Umkreis“ und der Abriss
   kommen erst, wenn auch die leeren weg sind.
8. Geologen stellen auf leeren Vorkommen keine Schilder auf, und ein Skelett nach einem Kampf ersetzt sie nicht.

**Regeln für Fischgründe** (`rttr:SetFishGrounds`, nur im Zivilisationsmodus)

- Ein Fischgrund ist ein Knoten im Wasser mit Fischen. Am Anfang hat er 4 (`civ::FISH_PER_NODE`). Alle `regrow` Sekunden
  bekommt jeder Fischgrund mit weniger als 4 Fischen einen dazu, auch ein leergefischter.
- 25 Sekunden sind 500 GF, die „500 Ticks“ aus dem Konzept des Nutzers. Ein Fischer ohne Werkzeugbonus braucht je Gang 1 354 GF
  (729 Arbeit, 625 Warten) und den Weg. Ein einziger Fischgrund versorgt damit rund 3 Fischer: Überfischen ist kaum möglich.
- In jedem GF ist ein anderer Teil der Knoten dran (`Knotennummer % 500 == GF % 500`). So muss nichts gespeichert werden, und die
  Rechenzeit verteilt sich gleichmäßig.
- Das Addon „unerschöpfliche Fische“ wirkt wie vorher: Dann wird kein Fisch abgezogen.

**Startwerte** (`civ/mapobjects.lua`, jeder Wert ist einzeln änderbar)

| Vorkommen | Sekunden je Ware | Grund |
| --- | --- | --- |
| Fischgründe | 25 | Vorgabe des Nutzers: „+1 Fisch alle 500 Ticks“ |
| 33 wilde Feldpflanzen | 50 (Corn) bis 300 (Hemp, Tea, Coca) | 2 × `growTime` ÷ `plantSize`: doppelt so lange je Ware wie ein gepflanztes Feld, auf 5 gerundet. Mit 25 Sekunden wäre ein wildes Weizenfeld nach 75 Sekunden wieder voll, ein gesätes braucht 300. Säen hätte keinen Sinn |
| SealColony | 60 | dieselbe Regel |
| SeaTurtleColony | 120 | wird nicht gezüchtet, vermehrt sich langsamer als Robben |

Nicht nachwachsend: LoamDeposit, LimeDeposit, PeatDeposit, ObsidianDeposit, TinDeposit, CopperDeposit, IronDeposit und AsphaltLake
(kein Lebewesen), Erze im Boden. Bäume pflanzt der Förster, Gäste (Harz, Früchte) haben `refill`.

**KI:** Sie zählt leere Vorkommen und Fischgründe mit ihrer vollen Menge (`noDeposit::GetLastingAmount`,
`civ::getLastingFish`), damit sie Sammler nicht abreißt, die nur warten. Für die Frage, ob ein Sammler seine Kosten einbringt
(F-122), kommt dazu, was in 30 Minuten nachwächst (`REGROW_HORIZON_GFS`). Beispiel: ein volles Weizenfeld zählt 3 + 1800 ÷ 200 =
12 Einheiten statt 3. Leere Vorkommen zählen außerdem als freies Land und als Anbaufläche.

**Anzeige:** Bild `Leer.png` im Ordner des Objekts, sonst die kleinste Größe halb durchsichtig. Tooltip: „Surface: WheatDeposit 0/3
(empty, regrowing)“, „Underground: Fish 2/4 (regrowing)“. Auf der Übersichtskarte sieht ein leeres Vorkommen aus wie freies Land.

**Code:** `noDeposit` (`Collect`, `IsEmpty`, `CanBeCollected`, `HandleRegrowEvent`), `noBase::CanBeReplaced` (darf das Objekt
verschwinden, wenn hier gepflanzt wird: Zierobjekte, Schilder, leere Vorkommen), `civ/FishGrounds.*`,
`drawEmptyMapObject`. Spielstand-Version 47, ältere laden nicht. Tests: `CivRegrowSuite`.

### Wilde Pflanzen überbauen (Stand 2026-12-26, T58, F-169 „Wer darf überbauen“)

```lua
rttr:AddMapObject{ name = "WheatDeposit", ..., regrow = 200, overbuild = true }
```

1. Ein natürliches Vorkommen mit `overbuild = true` verhindert keinen Bau. Gebäude, Fahnen und Straßen dürfen auf seinen
   Knoten und direkt daneben, auch wenn es Waren hat. Beispiel: Auf einem wilden Weizenfeld mit 3 Waren darf eine Barracks
   stehen. Das Feld mit den 3 Weizen ist dann endgültig weg.
2. **Nur Gebäude, Fahnen und Straßen.** Plantagen, Förster, Bauer, Winzer und Köhler pflanzen nicht auf eine wilde Pflanze mit
   Waren, nur auf ein leeres Vorkommen (Abschnitt „Nachwachsende Vorkommen“). Neben ihr darf ein Meiler stehen.
3. **Gesäte Felder bleiben geschützt.** Sie versperren ihren Knoten, direkt daneben sind nur Fahnen und Straßen möglich.
4. Gesetzt bei den 33 wilden Feldpflanzen. Nicht bei Gestein, Lehm, Torf, Erzen, AsphaltLake, SealColony und SeaTurtleColony.
5. **KI:** Sie baut nicht auf eine wilde Pflanze mit Waren, auch nicht mit der Fahne, dem Anbau eines großen Gebäudes oder einer
   Straße, denn von diesen Pflanzen kommt ihr erstes Saatgut. Direkt daneben baut sie. Leere überbaut sie wie bisher. Ein
   Hafen ist ausgenommen: Er geht vor, weil es für ihn nur wenige Plätze gibt.

**Code:** `noDeposit::CanBeOverbuilt` und `GetBM`, `GameWorld::HasRemovableObjForRoad`, `nofForester::GetPointQuality`,
`nofCharburner::CanPlacePileAt`; KI: `AIInterface::IsWildPlant`, `GetBuildingQuality`, `IsRoadNodeOk`. Tests:
`CivRegrowSuite/WildPlantsAreOverbuilt`, `OnlyBuildingsReplaceWildPlants`, `AIKeepsWildPlants`.

### Wachstum nach Klima (Stand 2026-12-26, T9 Schritt A)

**Was es ist:** Vorher wuchs jede Pflanze überall gleich schnell, das Klima entschied nur, ob sie an einem Knoten wachsen darf.
Jetzt hat jede Pflanze an jedem Knoten einen Wachstumswert von 1 bis 100 %. Er bestimmt die Zeit bis zur Ernte und ihre Größe.
Gilt für die Gebäude, die ein Kartenobjekt pflanzen: GrainFarm, VegetableFarm und FiberFarm.

```lua
-- civ/workshops.lua
rttr:SetPlantGrowth{ minYield = 0.5, bestFields = 8 }
rttr:SetFertilizer{ tags = "Fertilizer", amount = 1, growthSpeed = 1.5, yield = 1.25, storage = 2 }
```

**Regeln**

1. **Wachstumswert:** das Produkt der Kurven in `factor` der Regel dieser Pflanze in `world/mapgen.lua`, für Temperatur,
   Feuchtigkeit und Höhe des Knotens. Außerhalb der Grenzen der Regel wächst sie nicht. Beispiel Corn: Temperatur 50 (Faktor
   0,67) und Feuchtigkeit 50 (Faktor 1) sind 67 %. Temperatur 30 (0,33) und Feuchtigkeit 70 (0,75) sind 25 %.
   - Alle 33 Feldpflanzen haben `factor` (F-242), siehe „Klimawerte der 33 Feldpflanzen“.
   - Karten ohne Klima (nicht mit dem Kartengenerator erzeugt): überall 100 %.
2. **Zeit:** `growTime` ÷ Wachstumswert. Beispiel Corn: 100 Sekunden bei 100 %, 400 Sekunden bei 25 %. Wilde Pflanzen wachsen nach
   derselben Regel nach (`regrow` ÷ Wachstumswert).
3. **Ernte:** Produkte je Ernte × (`minYield` + (1 − `minYield`) × Wachstumswert). Bruchteile werden angespart wie bei
   `outputRatio`. **Das Saatgut kommt immer voll zurück**, sonst stürbe eine Pflanze an einem schlechten Ort aus. Das gilt auch, wenn
   eine Farm eine wilde Pflanze erntet.

   | Wachstumswert | 100 % | 75 % | 50 % | 25 % |
   | --- | --- | --- | --- | --- |
   | Ernte | 100 % | 88 % | 75 % | 63 % |

   Grund: Nur langsameres Wachstum kostete eine Farm wenig. Der Bauer ist der Engpass, er sät dann mehr Felder und hat trotzdem
   immer etwas zu ernten.
4. **Kompost** beschleunigt das Feld 1,5-mal und bringt 25 % mehr Ernte (`yield`, F-243).
5. **Wo gesät wird:** auf dem freien Knoten mit dem höchsten Wert aus Ernte ÷ (Arbeitszeit + Weg hin und zurück), bei Gleichstand
   dort, wo die Pflanze besser wächst, dann auf dem näheren. Leere wilde Vorkommen kommen zuletzt. Geerntet wird vor dem Säen.
   Beispiel mit 1 080 GF Arbeitszeit:

   | Knoten | Wachstum | Ernte | Arbeitszeit + Weg | Ergebnis |
   | --- | --- | --- | --- | --- |
   | 1 entfernt | 50 % | 75 % | 1 160 GF | 0,065 |
   | 4 entfernt | 75 % | 88 % | 1 280 GF | **0,069** (gewinnt) |
   | 4 entfernt | 60 % | 80 % | 1 280 GF | 0,063 (verliert gegen den nahen) |
6. **Wie gut eine Pflanze bei einer Farm wächst:** das Mittel der `bestFields` = 8 besten Knoten im Umkreis, die frei sind oder ein
   gesätes Feld tragen. Fehlende zählen 0. Beispiel: Farm X hat 10 Knoten mit 100 % und 40 mit 0 %, Farm Y 50 mit 50 %. X zählt
   100 %, Y 50 %, denn eine Farm nutzt nur wenige Knoten gleichzeitig. Neu berechnet alle 200 GF mit der Gesamtverteilung.
7. **Welche Pflanze** (neu seit 2027-01-01, Nutzer: „Es sollte das gewählt werden, was am meisten für die Wirtschaft bringt unter
   Berücksichtigung des Klimas. Das gilt auch für Pflanzenfarmen.“): die, deren nächstes Feld der Wirtschaft am meisten bringt
   (`civ::calcSowingWorth`): **Preis der Waren × Ernte im Klima hier (Regel 3)**, je Arbeitsschritt des Bauern (Säen zählt mit).
   - Der Preis ist der des ganzen Reichs (Bedarf ÷ Angebot). Als Angebot der Farmen zählt hier, **was auf den Feldern aller eigenen
     Farmen steht** und als Saatgut in ihnen liegt, höchstens so viel, wie ihre Bauern in 10 Minuten ernten können
     (`countFieldStock`, `WareValues::GetSowingShare`). Je mehr Corn schon wächst, desto weniger bringt das nächste Feld Corn.
   - Was niemand braucht (Überschuss), sät sie wie bisher gar nicht.

   *Beispiel:* Corn wächst bei Farm A zu 100 %, bei Farm B zu 25 % (63 % Ernte), Rye bei A zu 90 % (95 % Ernte), bei B zu 100 %.

   | | Farm A: Corn | Farm A: Rye | Farm B: Corn | Farm B: Rye |
   | --- | --- | --- | --- | --- |
   | Corn und Rye je 6 wert | **6,0** | 5,7 | 3,8 | **6,0** |
   | Corn fehlt: 12 wert, Rye 6 | **12,0** | 5,7 | **7,5** | 6,0 |

   Sind beide gleich gefragt, sät jede Farm, was bei ihr besser wächst. Fehlt Corn doppelt so sehr, sät auch Farm B Corn, bis im Reich
   genug davon wächst. Bis dahin galt zusätzlich „× Wachstum hier ÷ bestes Wachstum bei allen eigenen Farmen“ und „÷ (eigene Felder
   dieser Pflanze + 1)“: Farm B hätte fast nur Rye gesät, auch wenn die Wirtschaft Corn viel dringender brauchte, und niemand zählte, was
   auf den Feldern der anderen stand.
8. **Saatgut:** Jede Farm holt ihr Saatgut selbst (Abschnitt „Transport“), das beste zuerst. Ihr Wert zählt dabei geteilt durch
   (Saatgut dieser Pflanze im Haus + 1), damit sie mehrere Pflanzen säen kann.
   - **Besseres Saatgut** (neu seit 2027-01-01, `nobUsual::UpdateBetterSeed`): Bringt eine Pflanze der Wirtschaft mindestens ein Viertel
     mehr als alle, deren Saatgut im Haus liegt, holt die Farm es auch dann, wenn ihr Vorrat voll ist. *Beispiel:* Im Haus liegen 6
     RyeSeed, und die Brewery braucht dringend Barley. Bis dahin säte sie weiter Rye, denn mit jeder Ernte kam RyeSeed zurück, und der
     Vorrat war nie leer.
   - **Wer knappes Saatgut bekommt:** Liegt davon in den Lagern höchstens so viel, wie es eigene Farmen gibt, bei denen diese Pflanze
     besser wächst und mehr bringt und die es gerade holen würden, lässt eine Farm es liegen. Beispiel: Im Lager liegt 1 CornSeed.
     Farm B fragt zuerst und lässt es liegen, Farm A holt es. Bei 2 CornSeed holt sich auch Farm B eines. Eine Farm „würde es holen“,
     wenn sie einen Arbeiter hat, nicht angehalten ist, Platz dafür hat und entweder noch gar kein Saatgut besitzt oder gerade jemand
     gehen kann. So wartet keine Farm auf eine, die gar nicht kommt.
9. **Prognose und Warenwerte** rechnen mit der Ernte am Platz jeder Farm. Beispiel: Zwei GrainFarms,
   eine mit 100 % und eine mit 25 % Wachstum, zählen für dieses Getreide zusammen wie 1,63 GrainFarms mit 100 %.
10. **KI:** Sie rechnet eine neue Farm mit der Ernte, die im eigenen Land zu erwarten ist: Mittel des Wachstums auf allen Knoten, auf
    denen die Pflanze wächst, oder das Mittel ihrer Farmen für diese Pflanze, wenn es größer ist. Den Platz sucht sie bis zu 10 Knoten
    weiter als den nächsten möglichen (`PLANTATION_PLACE_BAND`). Es gewinnt der Platz mit der größten Ernte: 1 % mehr Ernte ist einen
    halben Knoten Entfernung wert. Mindestens 4 Feldknoten müssen es weiter sein.

**Anzeige:** Im Gebäudefenster steht beim Saatgut „growth 25%“, im Tooltip dazu „Growth here: 25%, yield 63%“ und, wenn sie bei einer
anderen Farm besser wächst, wie gut dort. Der Tooltip am Mauszeiger (Taste O) zeigt „Growth: Corn 75%, Rye 40%“: die Pflanze, die dort
steht, und alle, für die der Spieler Saatgut hat. So sieht er vor dem Bau, was an einem Ort wächst.

**Gemessen** (Karten 3, 5, 9 und 21, 512 × 512, je 4 KI, 3 Stunden, 16 KI zusammen, 2026-12-26):

| Messung | vorher | nachher |
| --- | --- | --- |
| Wachstumswert der gesäten Felder im Mittel | 51 % | 64 % |
| dasselbe, wenn der Spieler für den Farmtyp mindestens 2 Pflanzen hat | 65 % | 81 % |
| dasselbe, wenn er nur eine hat | 42 % | 46 % |
| Aussaaten, bei denen im Umkreis ein besserer Knoten frei war | 38 % | 10 % |
| Farmen, Aussaaten, Ernten | 191, 2 372, 10 460 | 238, 3 075, 12 183 |
| Land je KI | 15 579 | 16 518 |
| Militärstärke aller KI | 3 185 | 3 170 |

Die 10 % sind gewollt: Der bessere Knoten liegt dort so weit weg, dass der Weg mehr kostet, als er bringt. Hat ein Spieler für einen
Farmtyp nur Saatgut einer Pflanze, muss jede dieser Farmen sie anbauen, auch an einem schlechten Ort. Die Messung
entstand vor den neuen Klimawerten im nächsten Abschnitt. Damals wuchs Reed am nassen Ufer nur mit höchstens 25 %.

**Noch nicht umgesetzt:** Schritt B von T9 (Förster und Bäume). Bäume haben keine eigenen Klimaregeln, nur die Pakete der Zonen. Auch der
Förster soll dann pflanzen, was der Wirtschaft am meisten bringt.

**Code:** `ClimateMap::GetGrowth` (mit Zwischenspeicher je Pflanze und Knoten), `nofCustomPlanter::GetGrowthAt`, `FindPlantPoint`,
`GetHarvestPercent`; `Content::GetHarvestPercent`; `civ::findPlantGrowthAt`, `countFieldStock`, `isSeedForBetterPlace`
(`civ/SourcesAtPlace.*`); `civ::calcSowingWorth`, `getSowingOrder`, `getHarvestAt` (`civ/Recipes.*`); `nobUsual::GetPlantGrowth`,
`UpdateBetterSeed`; `WareValues::GetSowingShare`; `EconomyForecast::ComputeFlowsByPlace`; KI: `EconomyPlanner::GetExpectedGrowth`, `GetHarvestFactor`, `FindPlaceNear`. Tests:
`CivSeveralSourcesSuite/CivPlantGrowthSuite`, `CivFertilizerSuite/FertilizedFieldBringsMore`.

### Klimawerte der 33 Feldpflanzen (Stand 2026-12-26, F-242 „Abstufung“)

**Auftrag des Nutzers (26.12.):** „Prüfe auch die anderen Pflanzen auf ihre optimalen und suboptimalen Wachstumsbedingungen passe
die Pflanzen an.“ Dazu seine Notiz in `mapgen.lua`: „Grenzen sind doof, lieber wie die anderen Pflanzen mit weights festlegen“.

**Regeln**

1. Jede Pflanze hat für Temperatur und Feuchtigkeit eine Kurve mit Punkten bei 10, 30, 50, 70 und 90 (bis T94 waren es fünf
   Stufen, jeder Faktor steht jetzt in der Mitte seiner Stufe). Dazwischen wird linear gerechnet, beide Ergebnisse werden
   malgenommen. Beispiel Wheat bei Temperatur
   70 (0,75) und Feuchtigkeit 50 (1): 75 %.
2. Feste Grenzen für Temperatur und Feuchtigkeit gibt es nicht mehr. 0 heißt: Dort wächst sie nicht.
3. Die Stufen bedeuten:

   | Stufe | Temperatur | mittlere Wachstumszeit | Feuchtigkeit | Regen im Jahr |
   | --- | --- | --- | --- | --- |
   | 0 bis 20 | Tundra, Polargebiet | 5 °C | Wüste | unter 250 mm |
   | 20 bis 40 | Nadelwald | 11 °C | Steppe | 250 bis 550 mm |
   | 40 bis 60 | Mitteleuropa | 17 °C | mäßig feucht | 550 bis 1000 mm |
   | 60 bis 80 | Mittelmeerraum | 23 °C | feucht | 1000 bis 1700 mm |
   | 80 bis 100 | Tropen | 29 °C | Regenwald, dazu Land an Seen und Flüssen | über 1700 mm |
4. **Quelle:** Datenbank EcoCrop der FAO (Welternährungsorganisation): je Art die beste und die äußerste Temperatur und Regenmenge.
   Zwischen beiden fällt der Faktor gleichmäßig, meist auf Viertel gerundet. Für Papyrus und YamDaisy (Microseris walteri) nennt
   EcoCrop nichts, dort gilt ihr Verbreitungsgebiet. Werte des Nutzers bleiben, wenn sie höchstens rund eine Stufe abweichen: Lin ganz,
   bei Cabbage, Potato, Tomato und Reed die Temperatur. Lin, Cabbage und Potato bleiben bei Wärme (60 bis 80) bei 0,6, obwohl EcoCrop
   dort fast 1 ergibt: In der Wärme bilden Kartoffeln weniger Knollen und Kohl schlechtere Köpfe.
5. **Bewusste Abweichungen von EcoCrop:**
   - Feuchtigkeit 80 bis 100 ist zu einem großen Teil Land an Seen und Flüssen (rund 20 % allen Landes, `waterHumidity`). Getreide und
     Gemüse aus Flusstälern bekommen dort 0,5 statt 0.
   - Mehrjährige Pflanzen, die keinen Frost vertragen (Banana, Cassava, Coca, Taro, Yam, Agave, Papyrus), wachsen im gemäßigten Klima
     schlechter, als der Sommer erwarten lässt.
   - Agave: EcoCrop nennt die Regenmenge für Faserplantagen, hier gilt die wilde Agave der Trockengebiete.
6. **Reed** wächst bei Feuchtigkeit 60 bis 100 voll. Ausnahme ist der Regenwald (Nutzer: „nur weiß ich, dass Reed im Regenwald (sehr hohe
   Humidity und Temperatur) nicht wächst“): Temperatur ab 80 und Feuchtigkeit ab 90 zusammen ergeben 0. Warum 90 und nicht 80: Am Ufer
   kommen rund 70 % dessen dazu, was der Feuchtigkeit des Landes ringsum bis 100 fehlt. Ab 90 hat das Umland mindestens etwa 67. An
   einem Fluss in einer heißen Wüste (Nil, Euphrat) oder Savanne liegt sie darunter, dort wächst Reed mit 80 %.
7. **Zahl der wilden Pflanzen:** `amount` ist so angepasst, dass auf der Karte so viele stehen wie vorher. Beispiel Reed: 35 mit den alten
   und 14,5 mit den neuen Faktoren ergeben auf 8 Karten im Mittel 316 und 343 Pflanzen je Karte.

Reihenfolge der Faktoren: Stufe 0–20 / 20–40 / 40–60 / 60–80 / 80–100.

| Pflanze | Temperatur | Feuchtigkeit |
| --- | --- | --- |
| Wheat | 0,25 / 0,5 / 1 / 0,75 / 0,25 | 0,25 / 0,5 / 1 / 0,5 / 0,5 |
| Barley | 0,25 / 0,75 / 1 / 0,75 / 0,5 | 0,25 / 0,75 / 1 / 0,75 / 0,5 |
| Rye | 0,25 / 0,75 / 1 / 0,75 / 0,25 | 0 / 0,5 / 1 / 0,75 / 0,5 |
| Corn | 0 / 0,33 / 0,67 / 1 / 1 | 0,25 / 0,5 / 1 / 0,75 / 0,5 |
| Sorghum | 0 / 0,25 / 0,5 / 0,75 / 1 | 0 / 0,75 / 1 / 0,75 / 0,25 |
| PearlMillet | 0 / 0 / 0,5 / 0,75 / 1 | 0,25 / 1 / 1 / 0,5 / 0 |
| FoxtailMillet | 0 / 0,5 / 1 / 1 / 0,75 | 0 / 0,75 / 1 / 0,75 / 0,5 |
| Rice | 0 / 0 / 0,75 / 1 / 1 | 0 / 0 / 0,25 / 0,75 / 1 |
| Quinoa | 0,25 / 0,75 / 1 / 0,75 / 0,25 | 0,25 / 0,75 / 1 / 0,75 / 0,25 |
| KangarooGrass | 0,25 / 0,5 / 1 / 1 / 0,75 | 0,25 / 0,75 / 1 / 0,75 / 0,25 |
| Cabbage | 0,2 / 0,6 / 1 / 0,6 / 0,2 | 0,25 / 0,5 / 1 / 1 / 0,5 |
| Potato | 0,2 / 0,6 / 1 / 0,6 / 0,2 | 0,25 / 0,5 / 1 / 0,5 / 0,25 |
| Tomato | 0 / 0,33 / 0,67 / 1 / 0,67 | 0,25 / 0,5 / 1 / 0,75 / 0,5 |
| Bean | 0 / 0,5 / 1 / 1 / 0,5 | 0 / 0,5 / 1 / 1 / 0,75 |
| Chickpea | 0 / 0,5 / 1 / 1 / 0,75 | 0 / 0,5 / 1 / 0,5 / 0,25 |
| Soybean | 0 / 0,25 / 0,75 / 1 / 1 | 0 / 0,25 / 1 / 1 / 0,5 |
| Squash | 0 / 0,5 / 1 / 1 / 1 | 0 / 0,25 / 1 / 1 / 0,5 |
| WarrigalGreens | 0 / 0,33 / 0,66 / 1 / 0,66 | 0 / 0,25 / 0,5 / 1 / 0,5 |
| YamDaisy | 0,25 / 0,75 / 1 / 0,5 / 0 | 0 / 0,5 / 1 / 0,75 / 0,25 |
| Yam | 0 / 0 / 0,25 / 0,75 / 1 | 0 / 0 / 0,25 / 1 / 0,75 |
| Cassava | 0 / 0 / 0,25 / 1 / 1 | 0 / 0,25 / 0,5 / 1 / 0,75 |
| Taro | 0 / 0 / 0,5 / 1 / 1 | 0 / 0 / 0,25 / 0,5 / 1 |
| Banana | 0 / 0 / 0,25 / 0,75 / 1 | 0 / 0 / 0,25 / 1 / 1 |
| Reed | 0,4 / 0,6 / 0,8 / 1 / 0,8 | 0,25 / 0,5 / 0,75 / 1 / 1 |
| Lin | 0,2 / 0,6 / 1 / 0,6 / 0,2 | 0,2 / 0,6 / 1 / 0,6 / 0,2 |
| Hemp | 0,25 / 0,5 / 1 / 1 / 0,75 | 0,25 / 0,5 / 1 / 1 / 0,5 |
| OldWorldCotton | 0 / 0 / 0,1 / 0,66 / 1 | 0 / 0,33 / 1 / 0,66 / 0,5 |
| NewWorldCotton | 0 / 0 / 0,33 / 1 / 1 | 0 / 0,33 / 1 / 0,66 / 0,5 |
| Papyrus | 0 / 0 / 0,25 / 0,75 / 1 | 0 / 0 / 0,5 / 1 / 1 |
| Agave | 0 / 0,25 / 0,5 / 1 / 1 | 0,5 / 1 / 0,75 / 0,25 / 0 |
| Bamboo | 0 / 0,25 / 0,75 / 1 / 1 | 0 / 0 / 0,25 / 1 / 1 |
| Tea | 0 / 0,25 / 0,75 / 1 / 0,75 | 0 / 0 / 0 / 0,75 / 1 |
| Coca | 0 / 0 / 0,25 / 1 / 0,25 | 0 / 0 / 0,25 / 1 / 0,75 |

Dazu Höhenstufen (100 = höchster Punkt der Karte): Rice und Taro am besten ganz unten, Tea und Coca am besten im Hügelland, Potato im
Hochland etwas besser als im Tal. Bei den übrigen liegen Einschränkungen über Höhe 40; dort liegen nur 2 % des Landes.

**Geprüft** (Karten 3, 5, 9 und 21, 512 × 512, je 4 KI, 3 Stunden): Keine KI bleibt stehen. Land je KI 17 354 mit den alten und 16 776 mit
den neuen Werten; zwischen Karten schwankt es um bis zu 20 %, der Unterschied ist also nicht gesichert.

### Dünger: Kompost (Stand 2026-12-22, T31, F-66)

Eine Zeile in `workshops.lua` (unter dem Composter) stellt alles ein:

```lua
rttr:SetFertilizer{ tags = "Fertilizer", amount = 1, growthSpeed = 1.5, yield = 1.25, storage = 2 }
```

| Feld | Bedeutung | Standard |
|------|-----------|----------|
| `tags` | Tag der Waren, die als Dünger gelten (Pflicht; Compost hat `kind = "Fertilizer"`) | – |
| `amount` | Waren je Pflanzung, über 0 bis 99, auch mit Komma: 0.5 = eine Ware für 2 Pflanzungen | 1 |
| `growthSpeed` | Wachstumstempo mit Dünger, 1 bis 10. 1.5 = 1,5-mal so schnell | 1.5 |
| `yield` | Ernte mit Dünger, 1 bis 10. 1.25 = 25 % mehr Produkte je Ernte, das Saatgut bleibt gleich (seit 2026-12-26, F-243) | 1 |
| `storage` | Plätze für Dünger in jeder Plantage, 1 bis 99, mindestens `amount` | 2 |

**Regeln**

- Jedes Gebäude, das ein Kartenobjekt pflanzt (`plant = { object = ... }`: die Farm und alle Plantagen), bekommt einen
  zusätzlichen Eingang für den Dünger. Im Gebäudefenster steht dahinter „(fertilizer)“.
- Der Eingang ist **freiwillig**: Das Gebäude bestellt Dünger, sobald ein Lager welchen hat, wartet aber nie darauf.
- Liegt **beim Pflanzen** genug Dünger im Gebäude, verbraucht der Arbeiter `amount` davon, und genau dieses Gepflanzte
  wächst schneller und bringt mehr Ernte. Reicht er nicht, bleibt er liegen, und das Gepflanzte wächst normal. Ernten verbraucht
  nichts.
- Beispiel: WheatDeposit hat `growTime = 300` Sekunden. Mit Compost ist der Weizen bei bestem Klima nach 300 ÷ 1,5 = 200
  Sekunden reif, und 4 Ernten bringen so viel wie sonst 5.
  Der Tooltip am Mauszeiger zeigt „WheatDeposit 1/3 (growing, fertilized)“.
- `inputRatio` der Werkzeuge gilt nicht für den Dünger.
- Nicht betroffen sind die Getreidefelder, Weinfelder und Bäume des Originalspiels (`plant` ohne `object`).
- Eine Plantage, die eine der Dünger-Waren schon als normalen Eingang hat, bekommt keinen zweiten Platz dafür.
- Ohne den Aufruf gibt es keinen Dünger. Zweimal aufgerufen ist er ein Ladefehler, ebenso ein Tag, den keine Ware hat.

**KI:** Der Dünger ist für sie kein Eingang (`EconomyGraph` lässt ihn weg): Sie hält keine Plantage für wartend und baut
keinen Hersteller nur für Dünger. Compost entsteht weiter dort, wo sie Überschuss verwertet (Composter), und wird jetzt
verbraucht. Freie Plätze für Dünger zählen in der Gesamtverteilung als offene Anfrage nach Compost.

**Code:** `FertilizerDesc` (`CivContentDesc.*`), `GameDataLoader::SetFertilizer`, `Content::applyFertilizer`,
`InputSlot::fertilizer`, `nobUsual::ConsumeWares(&fertilized)`, `nofCustomPlanter::WorkFinished`,
`noDeposit::CreatePlanted(pos, objIdx, growthSpeed)`. Das Tempo steht am gepflanzten Objekt im Spielstand (Version 45,
ältere laden nicht). Tests: `CivFertilizerSuite`.

### Mehrere Vorkommen, Pflanzen oder Erze in einem Gebäude (T52, F-154, Stand 2026-12-23)

Wunsch des Nutzers: Eine Plantage soll mehrere Pflanzen anbauen, ebenso sollen Abbauer und Minen mehrere Vorkommen
nutzen, statt für jede Ware ein eigenes, sonst gleiches Gebäude zu haben (2026-12-23, Vorschlag F-154 „Ja passt. Du musst
nur zusehen, dass die KI damit auch umgehen kann“).

```lua
rttr:AddWorkshop{ name = "OreCollector", ...,
    collect = { radius = 9 },                                     -- ohne object: jede Gruppe nennt ihr eigenes
    recipes = {
        { object = "CopperDeposit", outputs = { { "CopperOre", steps = 1.3 } } },
        { object = "TinDeposit",    outputs = { "TinOre" }, technology = "TinCollector" },
    },
}
rttr:AddWorkshop{ name = "Mine", size = "mine", mine = { }, recipes = { { resource = "Coal", ... }, ... }, ... }
rttr:SetBuilding{ name = "Farm", enabled = false }
```

**Steinhaufen** (Nutzer, 2026-12-29): `object = "stones"` in `collect` oder in einer Gruppe sind die Steinhaufen der Karte, wie
in `mapgen.lua`. Sie sind kein Kartenobjekt aus Lua, im Code steht dafür `civ::STONE_PILES`. So nimmt der `Quarryy`
Steinhaufen, Kalk, Feuerstein, Obsidian und Quarzit, und der eingebaute `Quarry` ist aus. Test:
`QuarryTakesStonePilesAndDeposits`.

**Datenformat**

- `object` in einer Gruppe: das Kartenobjekt dieser Gruppe. Möglich bei Sammlern (`collect`) und Plantagen (`plant`).
- `resource` in einer Gruppe: das Erz dieser Gruppe (`Granite`, `Coal`, `Iron`, `Gold` oder eins aus `rttr:AddOre`).
  Möglich bei Minen (`mine`).
- Entweder steht `object` oder `resource` in `collect`, `plant` oder `mine` und gilt für alle Gruppen, oder **jede**
  Gruppe hat ihr eigenes. Beides zugleich oder nur ein Teil der Gruppen ist ein Ladefehler. Zwei Gruppen einer Plantage
  dürfen nicht dieselbe Pflanze haben: Beim Ernten sagt die Pflanze, zu welcher Gruppe sie gehört.
- `technology` in einer Gruppe: gilt für alle Produkte der Gruppe, die keine eigene nennen. Vorher nimmt oder pflanzt der
  Arbeiter das Objekt nicht.
- `enabled = false` in `rttr:SetBuilding`: Das eingebaute Gebäude gibt es nicht, weder im Baumenü noch für die KI. Eine
  Technologie, die es freischaltet, ist ein Ladefehler.
- In `rttr:SetBuilding` sind `object` und `resource` je Gruppe nicht möglich.

**Regeln im Spiel**

1. **Sammler** (OreCollector, DiggingPit): Vor jedem Gang ordnet der Arbeiter die Gruppen nach ihrem Wert (Regel 4 im
   Abschnitt „Gruppen aus Eingängen und Produkten“: Bestelltes zuerst, dann der höchste Wert, Überschuss gar nicht) und
   nimmt die erste, deren Vorkommen im Umkreis liegt. Beispiel: Kupfererz ist Überschuss, Zinnerz fehlt. Er geht zum
   Zinn, auch wenn das Kupfer näher liegt. Liegt im Umkreis nur noch das Kupfer, wartet er. „No more Copper Deposit, Tin
   Deposit, ... in range“ kommt erst, wenn im Umkreis kein Vorkommen irgendeiner Gruppe mehr liegt.
2. **Mine**: Vor jedem Arbeitsschritt wählt sie ebenso unter den Erzen, die im Umkreis (`MINER_RADIUS`) liegen, und
   fördert davon eine Einheit. „Diese Mine ist erschöpft“ kommt erst, wenn kein Erz irgendeiner Gruppe mehr da ist.
3. **Plantage** (GrainFarm, VegetableFarm, FiberFarm), in dieser Reihenfolge:
   - Reife Felder ernten, deren Ware gebraucht wird, die wertvollste zuerst.
   - Pflanzen: Nur Pflanzen, die am Platz wachsen können, gebraucht werden und deren Saatgut im Gebäude liegt. Der Wert
     einer Pflanze hängt auch davon ab, wie gut sie hier wächst (Abschnitt „Wachstum nach Klima“). Er zählt geteilt durch
     (ihre Felder im Umkreis + 1). Beispiel: Beide wachsen hier voll, Wheat ist 6 wert, Corn 3. Auf 2
     Felder Wheat kommt 1 Feld Corn. Ohne diese Teilung stünde bis zur ersten Ernte nur Wheat da.
   - Reife Felder ernten, deren Ware gerade nicht gebraucht wird. So wird der Platz wieder frei.
4. **Was am Platz möglich ist** (F-203 „Saatgut und Unerreichbares“, Nutzer 2026-12-24, `civ::findSourcesAt` in
   `civ/SourcesAtPlace.*`): Jedes Gebäude merkt sich, welche seiner Gruppen an seinem Platz möglich sind. Das Spiel
   bestimmt es vor jeder Rechnung der Gesamtverteilung neu (alle 200 GF).
   - Sammler: Ihr Vorkommen liegt im Umkreis, auch ein leeres, das nachwächst.
   - Mine: Ihr Erz liegt im Umkreis.
   - Plantage: Ihre Pflanze kann im Umkreis wachsen (Klima, Gelände) **und** der Spieler besitzt Saatgut davon oder die
     Pflanze steht im Umkreis. Beispiel: Ein Spieler hat NewWorldCottonSeed und kein OldWorldCottonSeed. Seine FiberFarm
     fragt nur NewWorldCottonSeed an.
   - Holzfäller und Jäger des Originals: die Baumarten und Tierarten in ihrer Reichweite.
5. **Eigenes Saatgut** (F-203) ist eine Ware, die eine Gruppe verbraucht und selbst zurückbringt. Es zählt nicht als
   Grund, eine Pflanze anzubauen. Beispiel: Der Spieler hält Lin an. LinSeed ist nicht im Überschuss, trotzdem baut die
   FiberFarm kein Lin mehr an. Nur eine Bestellung von LinSeed im Fenster „Gesamtverteilung“ lässt sie weiter anbauen.
   Vorher galt jede Pflanze immer als gebraucht, weil ihr Saatgut fehlte, und keine Farm hielt je an.
6. **6 Saatgut zusammen** (F-203): Eine Plantage lagert und bestellt höchstens 6 Saatgut für alle gebrauchten Pflanzen
   zusammen, nicht 6 je Pflanze (`GetNumMissingSeeds`, `OrderSeed`). Sie bestellt zuerst die Pflanze mit dem höchsten Wert
   geteilt durch (Felder + Saatgut + 1). Knappes Saatgut lässt sie der Farm, die mehr daraus macht (Abschnitt „Wachstum nach
   Klima“, Regel 8).
7. **Anhalten:** Das Gebäude hält an, wenn alle Gruppen, die an diesem Platz möglich sind, nur Überschuss bringen.
   Beispiel: Beim OreCollector liegt nur Kupfer, CopperOre ist Überschuss. Er hält an, auch wenn TinOre fehlt.
8. **Nichts mehr da:** Liegt bei einem Sammler oder einer Mine nichts mehr, bekommt der Spieler einmal die Nachricht
   „No more ... in range“, auch wenn der Arbeiter gerade kein Werkzeug hat. Die KI reißt das Gebäude ab.
9. Der Förster lässt um jede Plantage deren Felder frei (vorher nur um die Farm).

**Zusammengelegt in den Spieldaten** (6 Gebäude statt 27)

| Neu | Ersetzt | Werkzeuge |
|-----|---------|-----------|
| OreCollector | CopperCollector, TinCollector, IronCollector, LimeCollector, ObsidianCollector | PickAxe, Cart |
| DiggingPit | LoamPit, PeatCollector | Shovel, Cart |
| Mine | GraniteMine, CoalMine, IronMine, GoldMine, CopperMine, TinMine, LimeMine | PickAxe, Light |
| GrainFarm | Farm, CornFarm, KangarooGrassFarm | Scythe |
| VegetableFarm | CabbageFarm, WarrigalGreensFarm, TomatoFarm, PotatoFarm | Knife |
| FiberFarm | PapyrusFarm, LinFarm, HempFarm, ReedFarm, OldWorldCottonFarm, NewWorldCottonFarm | Scythe, Plough |

Die Technologien bleiben (Bezeichner unverändert): `agriculture` gibt in der GrainFarm den Weizen frei, `TinCollector`
(Titel „Tin“) im OreCollector das Zinn, `PeatCollector` („Peat“) im DiggingPit den Torf, `PapyrusFarm` („Papyrus“) in der
FiberFarm den Papyrus, UndergroundMining die Mine. Unterschiede im Tempo der alten Gebäude stehen jetzt als `steps` am
Produkt (Kupfererz 1.3, Obsidian 2, Torf 1.5). Die Werte sind von Claude gesetzt, der Nutzer balanciert.

**KI** (`ai/civ/EconomyGraph`, `EconomyPlanner`): Sie plant nicht das Gebäude, sondern Gebäude **und** Gruppe
(`PlanType { building, group }`, im Bericht „OreCollector (CopperDeposit)“).

- Braucht sie Zinnerz, sucht sie einen Platz mit Zinn im Umkreis. Welche Gruppe ein fertiges Gebäude bedient, liest sie
  aus dem Vorkommen, für das sie es gebaut hat (`GetGroupAt`). Ist dieses Vorkommen weg, zählt es für eine Gruppe, deren
  Vorkommen noch da ist.
- Beispiel: Ein OreCollector am Kupfer zählt nicht als Erzeuger von Zinnerz. Fehlt Zinnerz, baut sie einen zweiten am Zinn.
- Steht ein Gebäude an mehreren Vorkommen, bedient es im Spiel trotzdem alle (Regel 1). Die KI rechnet das nicht ein und
  baut dann eher ein Gebäude zu viel als zu wenig.

**Code:** `RecipeDesc::object/resource`, `checkRecipeSources` (`CivContentDesc.cpp`); `LuaWork::collectObjects`,
`plantObjects`, `mineResources` (je Gruppe ein Eintrag), `HasSeveralSources`; `civ::getRecipeOrder`,
`nobUsual::HasSourceForRecipe`, `civ::findSourcesAt`; `nofFarmhand::FindWorkPoint`, `nofCustomCollector`, `nofCustomPlanter`,
`nofCustomWorker`. Tests: `CivSeveralSourcesSuite`, `EconomyPlannerSuite/PlansEverySourceOfABuildingAlone`.

### Klima im Spiel (`civ/Climate.*`)

- Damit der Pflanzfilter Temperatur und Feuchtigkeit kennt, schreibt der Generator das Klima in drei Ebenen der
  .swd, die S2 nicht benutzt (`MapCodes.h`): Ebene 7 = `0x80 | Temperatur`, Ebene 9 = Feuchtigkeit, Ebene 10 =
  Bits Süßwasser/Fluss, darüber die Zone (Bits 2 bis 7). S2-Karten haben dort 0 / 7 / 0–1, ohne die Markierung 0x80 gibt es kein Klima.
- `civ::ClimateMap` (in `GameWorldBase`, `GetClimate()`): beim Laden einer Karte im Zivilisationsmodus aus der Datei,
  sonst beim ersten Gebrauch aus dem Terrain. Höhe in Prozent wie im Generator aus den Höhen beim Laden.
  Die Terrain-Merkmale (`land`, `shore_fresh`, …) berechnet dieselbe Funktion wie im Generator
  (`mapGenerator::ComputeTerrainFlags(info, nearWaterDistance)`); ohne Klima (Originalkarten, alte Zufallskarten)
  sind Gewässer bis `lakeMaxSize` Knoten Seen und es gibt keine Flüsse; Klimagrenzen und Gewichte gelten dann nicht.
- Spielstand: Klima, Höhe und Wasser-Bits (wenn vorhanden), die Merkmale werden beim Laden neu berechnet.

### Erze (Bodenschätze)

- `rttr:AddOre{ name = "Copper", title = "Kupfer", look = "Iron", tint = 0xC01080 }` in `civ/mapobjects.lua`.
  `ResourceType` hat 24 Plätze `Custom0…` (wie Waren). `Resource` hat dafür jetzt 16 Bit (Typ im oberen Byte,
  Menge 0–15 wie bisher); alte Spielstände (8 Bit) werden umgerechnet (`Resource::fromLegacyValue`).
- Karten: Ressourcen-Byte = Code des Erzes + Menge 1–7, Codes aus von S2 nicht benutzten Werten (`ORE_MAP_CODES`:
  0x90–0xF8, 0x60–0x78, 0x28–0x38, 0x08–0x18). Ohne Zivilisationsmodus oder ohne Definition: kein Bodenschatz.
- Generator: Regel mit `object = "Copper"` wird mit Kohle, Eisen, Gold und Granit zusammen verteilt
  (`PlaceMineResources`, Anteile nach Mengen); `amount` als Zahl.
- Geologe: findet sie, Schild = eigenes Bild (`<Erz>/Schild0..2`) oder Schild des `look`-Erzes eingefärbt, Meldung
  „<Titel> gefunden“, Lua-Ereignis wie bisher. Bodenschatz-Anzeige (Cheat) mit der Ware des `look`-Erzes.
- **Minen** (mehrere Erze je Mine: Abschnitt „Mehrere Vorkommen, Pflanzen oder Erze in einem Gebäude“): Werkstatt mit `size = "mine"` und `mine = { resource = "Copper" }` (`BuildingQuality::Mine`, Reiter
  Minen im Baumenü, `BuildingProperties::IsMine`). Der Arbeiter (`nofCustomWorker`) baut wie `nofMiner` pro Produkt
  eine Einheit im Umkreis `MINER_RADIUS` ab (Addon „Unerschöpfliche Minen“ gilt), sonst „Diese Mine ist erschöpft“,
  die KI reißt sie dann ab. KI-Platz: meiste Erzmenge im Umkreis (`FindCustomMinePosition`).
- Signatur des Spielstands: `R:<Erz>` (anhängen erlaubt, sonst nicht).

### Wissenspunkte in `rttr:AddWorkshop`

`knowledge = { IWP = 2 }` in einer Werkstatt trägt die Punkte ein wie `knowledge` in `rttr:SetBuilding` bei den
eingebauten Gebäuden (früher `rttr:SetBuildingKnowledge` in `knowledge.lua`, seit C1 entfernt).

Spielstand-Version 21: 16-Bit-Ressourcen (Knoten, Schilder), Geologe mit Anzahl der Ressourcenarten, wachsende
Objekte, `nofCustomPlanter` (GO_Type), Klima.

### Eigene Grafiken (`civ/CustomGraphics.cpp`)

- Ordner `data/RTTR/assets/civ/<Bezeichner>/`, Dateinamen siehe `data/RTTR/assets/civ/LIESMICH.txt`:
  Ware (`Symbol`, `Fahne`, `Esel`, `Traeger_<Richtung>`), Werkstatt (`Gebaeude`, `Baustelle`, je mit `_Schatten`,
  `Tuer`, `Icon`, je Volk überschreibbar), Arbeiter (`Arbeiter_Symbol`, `Arbeiter_<Richtung>_<0-7>`,
  `Arbeiter_Arbeit_<n>`, Plantagen `Arbeiter_Pflanzen_<n>`), Kartenobjekt (`Groesse<N>` mit `_Schatten`), Erz
  (`Schild0..2`). Landschafts-Varianten mit `_Winter` usw.
- PNG (über `external/stb`, Public Domain/MIT) oder BMP; Ankerpunkt `.nx<X>.ny<Y>` im Namen, sonst an derselben
  relativen Stelle wie im Platzhalter. Pixel in den vier blauen Spielerfarben (PAL5 128–131) werden Spielerfarbe.
- Gelesen in `Loader::fillCaches` (beim Laden eines Spiels). Eigene Bilder füllen die Cache-Plätze der Lua-Typen
  (`building_cache`, `bob_jobs_cache`, `carrier_cache`); leere Plätze fallen auf den Platzhalter (`look`) zurück.
- Vorlagen: Fehlende Dateien in `<Benutzerordner>/civ-vorlagen/<Bezeichner>/` werden aus den Platzhaltern geschrieben
  (Original-S2-Grafik, darum nicht in Git).

## Werkzeugreform (Stand 2026-11-11)

Daten in `data/RTTR/gamedata/civ/tools.lua`. Aktiv, sobald dort mindestens ein Material steht (`Content::HasToolReform`),
sonst gilt das alte System.

### Regeln

- **Berufe ohne Werkzeug:** Im Lager wird aus einem Helfer ohne Werkzeug ein Arbeiter (`nobBaseWarehouse::CanRecruit`,
  `Content::IsRecruitedWithoutTool`). Ausnahmen: Bauarbeiter, Planierer, Geologe, Späher. Kommt ein Arbeiter ins Lager
  zurück, ist er wieder Helfer (`ConvertToHelpers`). Arbeiter von Werkstätten brauchen seit 2026-11-24 auch ohne
  Werkzeugreform kein Werkzeug (`worker.tool` gibt es nicht mehr); eine Werkstatt ohne `tools` arbeitet mit Tempo 100.
- **Spielstart:** Die Arbeiter im Lager werden zu Helfern, ihre Werkzeuge kommen als Waren ins Lager
  (`civ::startNewGame`, nur bei neuem Spiel).
- **Grenze:** 1000 Werkzeugmaterialien (seit 2026-12-29, vorher 8).
- **Ein Werkzeug für mehrere Plätze** (seit 2026-12-29): BoneWedge ist Cleaver, Shovel, Knife und Hammer. In einem Gebäude mit
  Plätzen für Hammer und Knife nimmt jeder Platz ein eigenes Stück. Zwei Plätze für dieselben Werkzeuge bleiben ein
  Ladefehler. Test: `AToolFitsIntoSeveralSlots`.
- **Werkzeugplätze:** Jedes Gebäude hat je Werkzeugtyp einen Platz (`nobUsual::ToolSlot`: Werkzeug in Gebrauch,
  verbleibende Schritte, Ersatz, bestelltes Werkzeug). Höchstens 4 Typen je Gebäude.
- **Werkzeugtyp** = Tag-Abfrage wie bei Eingängen. `"Axe"` trifft die eingebaute Axt (Name-Tag) und jede neue Ware mit
  `kind = "Axe"`.
- **Tempo** in Prozent = `baseSpeed` des Gebäudes + `speed` aller Werkzeuge in Gebrauch. 100 = bisheriges Tempo, 0 = keine
  Arbeit. Im Gebäude werden Warten und Arbeiten skaliert. Bei Arbeitern, die draußen arbeiten (Holzfäller, Bauer …),
  bleibt die Arbeit draußen gleich lang (Animationen, fallende Bäume); die Wartezeit davor gleicht das aus.
- **Abnutzung:** Mit jedem Arbeitsschritt (`nobUsual::BeginWorkStep`, aufgerufen in `nofBuildingWorker::TryToWork`)
  verliert jedes Werkzeug 1 Haltbarkeit. Bei 0 ist es weg, der Ersatz rückt nach.
- **Bestellen:** Das Gebäude bestellt selbst aus den Lagern, sobald es einen Arbeiter hat, dann alle 210 GF und nach
  jedem Schritt (`OrderTools`). Ersatz, wenn höchstens `rttr:SetToolReorder(n)` Prozent Haltbarkeit übrig sind.
  Werkzeuge haben eine niedrige Transportpriorität; bei vollen Straßen dauert die Lieferung.
- **Welches Werkzeug** (T90, F-246, Nutzer 2026-12-27; `civ/ToolBenefit.*`): von denen, die im Lager liegen, das mit dem
  höchsten Nutzen. Nutzen = Arbeitstempo × (Wert der Produkte eines Schritts − Wert seiner Eingänge − Treibstoff und
  Verschleiß der Werkzeuge), also der Warenwert, den das Gebäude damit je Minute herstellt. Ein Schritt ist mindestens so viel
  wert wie die Zeit, die er kostet (Lohn und Ertrag des Gebäudes, T109): So viel spart, wer ihn schneller schafft. Gerechnet wird mit den Werkzeugen, die an den
  anderen Plätzen in Gebrauch sind, und mit dem wertvollsten Produkt (oder der wertvollsten Gruppe), das gebraucht wird.
  Geht der Arbeiter für jeden Schritt hinaus (Holzfäller, Sammler, Farmen), zählt das Tempo des Werkzeugs halb: Der Weg wird
  nicht kürzer.
  - *Beispiel Sawmill* (Tempo 25 % ohne Werkzeug), 1 Pole ist 3 wert, 1 Stamm kostet 1: CopperSaw (+20 %, +0,20, Verschleiß 0,1
    je Schritt) 45 % × (1,2 × 3 − 1 − 0,1) = 1,13. IronSaw (+30 %, +0,30, Verschleiß 0,2) 55 % × (1,3 × 3 − 1 − 0,2) = 1,49.
    Liegen beide da, holt sie die IronSaw.
  - **Bestellt wird das beste, das im Lager liegt.** Lohnt sich ein anderes mehr, fragt der Platz es schon 10 Minuten vor der Bestellung
    an (T119, Abschnitt „Gesamtverteilung“, Regel 4). Ist es dann nicht fertig, nimmt er, was da ist: Ein leerer Platz kostet mehr
    als ein schwächeres Werkzeug.
  - **Ein Werkzeug, das mehr kostet, als es bringt, bleibt im Lager** (T109, 2026-12-30). *Beispiel:* Eine Maschine verdoppelt das
    Tempo und verbrennt 0,2 Coal je Schritt von 1 Minute. Arbeit billig, Coal teuer (die Minute kostet 0,4, Coal 4): 2 × (0,4 − 0,8)
    ist weniger als 0,4, sie bleibt liegen. Arbeit teuer, Coal billig (1,5 und 1): 2 × (1,5 − 0,2) = 2,6 ist mehr als 1,5, sie
    lohnt sich. Das gilt auch, wenn das Gebäude ohne Werkzeug nicht arbeiten kann (T119, Regel 4). Test:
    `AToolMustSaveMoreThanItCosts`.
  - Gleicher Nutzen: das haltbarere. ObsidianSaw und IronSaw bringen beide +30 % und +0,30, die IronSaw hält 200 statt 50
    Schritte und wird genommen.
  - Vor der ersten Rechnung der Warenwerte zählt bei allen Tempo × Ertrag.
  - Ein Werkzeug, dessen Treibstoff der Spieler nicht bekommt, zählt, als wäre es nicht da.
  - Getauscht wird nicht: Das Gebäude bestellt erst, wenn sein Werkzeug fast verbraucht ist (F-168, zweite Hälfte offen).
  - Den Regler „Werkzeuge“ (Vorrang je Material) gab es bis Spielstand-Version 56. Tests: `BuildingsOrderTheMostUsefulTool`,
    `ToolBenefitIsTheWorthPerMinute`.
- **Inventar:** Werkzeuge im Gebäude zählen nicht mehr zum Inventar des Spielers (wie verbrauchte Waren). So stimmen
  die Formeln der KI „Werkzeuge + Arbeiter“ weiter.
- **Abriss:** Der Arbeiter nimmt Werkzeuge mit mindestens halber Haltbarkeit und den Ersatz mit ins Lager
  (`nofBuildingWorker::TakeTools`). Abgenutztere gehen verloren. Ohne Arbeiter im Gebäude gehen alle verloren.
- **Fenster:** Gebäudefenster zeigt links die Werkzeuge mit Haltbarkeitsbalken, „+1“ für Ersatz, „...“ für bestellt und
  rechts das Tempo.
- **KI:** Im Zivilisationsmodus stellt sie keine Werkzeug-Regler ein und bestellt keine Werkzeuge (Gesamtverteilung,
  2026-11-21). Sie gibt der Schlosserei Eisen und Bretter vor der Waffenschmiede (Verteilung der Eingänge). Der Bauplaner zählt Spitzhacken im Lager als mögliche Bergleute und
  Steinmetze. Seit 2026-11-12 zählt sie alle Werkzeuge eines Typs (auch Kupferäxte) und stellt die Werkzeug-Regler
  auch ein, wenn sie nur eine Werkstatt mit `outputChoice = "tools"` hat. Diese baut sie, sobald alle Eingänge im
  Lager sind: 1, dazu 1 je 20 Waren des knappsten Eingangs, höchstens 3. Mögliche Arbeiter einer Lua-Werkstatt unter
  der Reform: Helfer, wenn sie ohne Werkzeug arbeitet, sonst die vorrätigen Werkzeuge ihres ersten Platzes.
- **Spielstand:** Version 22. Ältere Spielstände im Zivilisationsmodus laden; die Gebäude haben dann keine Werkzeuge und
  bestellen sie.

### Startwerte in `tools.lua` (von Claude gesetzt, der Nutzer balanciert)

- Material Eisen, alle 12 Werkzeuge: Haltbarkeit 150 Schritte, Tempo +100.
- `baseSpeed` 0 für alle Gebäude mit Werkzeug, außer der Kette, die neue Werkzeuge ermöglicht: Holzfäller, Sägewerk,
  Steinbruch, alle Minen und Eisenschmelze 25, Schlosserei 50. Sonst gäbe es nach dem Bruch des letzten Werkzeugs nie
  wieder welche.
- Ersatz bei 10 % Resthaltbarkeit.

## Welt: Kartengenerator mit Klima und Zonen (Stufe 1)

Stand 2026-10-27 (Überarbeitung nach Test des Nutzers). Gilt nur für **erzeugte Karten** (Zufallskarte im
Kartenauswahlmenü).

### Ablauf der Erzeugung (`mapGenerator/RandomMap.cpp`)

1. **Klima zuerst:** Temperatur und Feuchtigkeit sind **normalverteilt** um den Mittelwert der Voreinstellung
   (Gemäßigt = 50) mit der Streuung `temperatureSpread`/`humiditySpread`: der größte Teil der Karte ist gemäßigt,
   Extreme sind selten. Es ändert sich langsam: ein großes Rauschen (`climateZoneSize`, 120 Knoten) und ein halb so großes mit einem
   Viertel seiner Stärke (Nutzer 2026-12-31: „Temperatur und Humidity wechseln viel zu schnell im Mapgenerator.“; bis dahin 85 Knoten, drei
   Rauschen mit je knapp halber Stärke und Streuung 33 statt 25). Das Klima entsteht vor dem Land, weil es bestimmt, wo es weniger Gebirge gibt.
   **Wasser, Land, Gebirge wie im Online-Generator** (`Landscape.cpp`, `CreateLandMasses`): ein fraktales Rauschen
   (wiederholt sich an den Kartenrändern, Zeilen halb so hoch wie Spalten wie im Spiel) wird nach Rang geschnitten:
   die untersten `Wasser %` werden Wasser, die obersten `Gebirge %` des Landes Gebirge. Landmasse bestimmt die Größe
   der Formen (Inseln klein, Kontinente groß), Oberfläche die Feinheit der Küsten und Bergränder.
   `mountainFactor` und `mountainExceptions` (Faktor je Temperatur und Feuchtigkeit, `GetMountainFactors`) verringert den Gebirgsanteil dort,
   z. B. halb so viel Gebirge im feucht-warmen Gebiet (Konzept: Minenplätze von Vegetation verdeckt). Der Faktor wird
   über ein paar Knoten geglättet, Bergketten werden also dünner statt an einer Linie abzubrechen. Er nimmt nur
   Gebirge weg; Wasser und das übrige Land bleiben unverändert, der Regler gilt dort also nur verringert. Mit dem
   Gebirge gibt es dort auch weniger Bauflächen und Minen; die Erzmenge je Gebirgsknoten ist überall gleich.
2. **Höhen** (`CreateHeights`): Land steigt flach von der Küste an (flache Strände). Hügel gibt es je nach Gegend:
   manche Gegenden sind Ebenen, andere hügelig. Gebirge stehen auf dem Land und steigen vom Fuß an; jede Bergkette hat
   eigene Steilheit und Höhe (flache niedrige und steile hohe Berge), Berge sind nie niedriger als das Land daneben.
   Die Hänge bleiben so, dass auf fast allen Bergknoten Minen gehen (Nachbar im Südosten höchstens 3 höher).
   Weites Land liegt seit 2026-12-31 in Stufen über der Küstenebene (Hochland, `highlandStep` 10 Höheneinheiten je Stufe, zwei Stufen
   und Hänge zur dritten): auf den Stufen so flach wie an der Küste, dazwischen Hänge.
   Regler **„Unebenheit (in %)“**: 0 = alles flach, 100 = sehr hügelig und steile Berge (Standard 50).
3. **Seen** (`MarkLakes`): Gewässer bis `lakeMaxSize` Knoten (absolut, unabhängig von der Kartengröße) sind Seen
   (Süßwasser, kein Strand), größere sind Meer (Salzwasser).
   **Flüsse** (`Rivers.cpp`): Jeder Landknoten bekommt einen Abfluss-Nachbarn aus einer „Priority Flood“ ab allen
   Wasserknoten. Flüsse entspringen ab `riverMinHeight` (meist im Gebirge) und folgen dem Abfluss bis ins Meer oder in
   einen See – über den niedrigsten Pass, nie im Kreis, nie ins Nichts; trifft einer auf einen anderen Fluss, mündet er.
   Das Wasser wird **wie im Original-Generator** (`CreateStream`) angeordnet: Der Lauf geht entlang der Kanten des
   Kartengitters, bei jedem Schritt werden die 2 Dreiecke links und rechts der Kante Wasser, und die Richtung ändert sich
   bei **jedem** Schritt um 60° (nie geradeaus, höchstens 2 Drehungen in dieselbe Richtung hintereinander). Nur so
   teilen sich die Dreiecke zweier Schritte eine Seite: Der Fluss ist durchgehend und ein Dreieck breit (geradeaus
   würden sich die Wasserflächen nur an einer Ecke berühren = „Pfützen“). In einer Biegung mit zwei Drehungen in
   dieselbe Richtung würde das äußere Dreieck des mittleren Schritts abstehen (berührt nur seinen Partner); deshalb
   wird nur ein Dreieck gesetzt, das an den vorigen oder nächsten Schritt (an der Mündung: an Wasser) grenzt.
   Der Lauf ist der kürzeste solche Weg in
   einem Korridor von 3 Knoten um den Abflussweg (bergauf teuer, etwas Zufall für natürliche Biegungen). Keine Furten:
   Flüsse trennen das Land wie im Original. Das Flussbett wird gegraben (flussabwärts nie höher), die Ufer bekommen
   keinen Sand und keinen Sumpf. Kürzere als `riverMinLength` Schritte entfallen. Regler „Flüsse“: bei 100 % etwa ein
   Fluss je 2000 Knoten.
4. **Klima nach Höhe und Wasser:** Mit der Höhe wird es kälter (`heightCooling`). An Seen und Flüssen steigt die
   Feuchtigkeit um `waterHumidity` Prozent dessen, was bis 100 fehlt (75: Land mit 20 hat am Fluss 80, Land mit 60 hat 90; bis
   2026-12-31 feste 75 Punkte, 28 % des Lands lagen dadurch bei 90 bis 100), alle `waterHumidityStep` Knoten Abstand um
   `waterHumidityFalloff` Prozent weniger, so weit, bis nichts mehr übrig ist (nicht am Meer). Die Abnahme muss größer als 0 sein. Seit 2026-11-10
   begrenzt `nearWaterDistance` das nicht mehr; es gilt nur für die Gelände „near_fresh“, „near_salt“, „near_river“.
5. **Texturen:** Dreieck = Wasser, wenn alle Ecken Wasser sind, Gebirge, wenn mindestens 2 Ecken Gebirge sind, sonst
   Land nach Klima. Gebirgstexturen nach Temperatur (Grönland/Ödland/Winter), innerhalb nach Höhe über dem Bergfuß;
   Schnee nur auf den höchsten 8 % der Gipfel der Karte. Sandstrand nur am Meer, in Dreiecksreihen ab dem Wasser
   (`GetBeachWidth`: 1 Reihe bis 128×128, 2 bis 512×512, 3 bis 1024×1024, sonst 4; halb so breit wie vorher).
6. **Bauflächen im Gebirge** (`PlaceMountainBuildingSites`) wie im Online-Generator: auf einem regelmäßigen Raster
   (`mountainBuildSpacing`, Standard 6 Knoten, jede zweite Reihe versetzt) bekommen die 6 Dreiecke um einen Knoten
   Bergwiese (bebaubares Gebirge passend zur Temperatur) und die Höhen werden eingeebnet, sodass dort große Gebäude
   (Militär) gehen. Liegt ein Rasterpunkt nicht ganz im Gebirge, wird ein Knoten in der Nähe genommen.
7. **Häfen, Hauptquartiere:** Jeder Spieler kommt auf die Landmasse mit dem meisten Platz pro Spieler. Auf Inselkarten
   bekommt so jeder seine eigene Insel, auf Karten mit einem großen Kontinent starten alle dort. Ein HQ braucht im
   Umkreis von 8 Knoten mindestens 40 % bebaubares Land (sonst landete es z. B. auf einer schmalen Halbinsel, und die
   KI kam dort nicht weg); nur wenn es keine solche Stelle gibt, wird eine engere genommen.
8. **Zonen** (`Zones.cpp`): alle Zonen aus Lua, jede genau einmal als zusammenhängendes Gebiet, jeder Knoten in genau
   einer Zone. Sie wachsen gleichzeitig von weit verteilten Startpunkten mit welligen Grenzen.
9. **Terrain-Merkmale:** Seen und Flüsse Süßwasser, Meer Salzwasser (`lakeMaxSize`), Ufer und Nähe
   (`nearWaterDistance`).
10. **Ressourcen nach Lua-Regeln** (`Resources.cpp`), in der Reihenfolge der Datei.
11. Speichern als `Random.swd` (Name „Zufall <Zufallswert>“) und ein **Vorschaubild** `Random_Vorschau.bmp` im
    Kartenordner (`<RTTR_USERDATA>/MAPS`), von oben nach unten: Zonen, Temperatur, Feuchtigkeit, Höhe, Ressourcen.

Messung (256×256, Unebenheit 50): Minen auf 99 % der Bergknoten möglich, Burgen (nur nach Höhe) auf ~78 % des Landes;
Unebenheit 0: 91 %, Unebenheit 100: 23 %. Zum Vergleich die Online-Karten: 97–100 % Minen, 34–54 % Burgen.

Gleicher Zufallswert und gleiche Einstellungen ergeben dieselbe Karte. Leeres Feld = jedes Mal ein neuer Wert; der
zuletzt benutzte steht im Generatorfenster.

### Datenformat (`data/RTTR/gamedata/world/mapgen.lua`)

Ausführliche Anleitung steht in der Datei. Kurz:

```lua
rttr:SetMapClimate{ heightCooling = 30, temperatureSpread = 20, humiditySpread = 20, nearWaterDistance = 5,
                    lakeMaxSize = 50, waterHumidity = 50, waterHumidityFalloff = 10, waterHumidityStep = 1,
                    riverMinHeight = 30, riverMinLength = 15, mountainBuildSpacing = 6, previewImages = true,
                    mountainExceptions = { { temperature = {60, 100}, humidity = {60, 100}, factor = 0.5 } } }
rttr:AddMapZone{ name = "Afrika", title = "Afrika", color = 0xE08030, packages = {
    { name = "regenwald", temperature = {65, 100}, humidity = {55, 100}, height = {0, 40},
      trees = { Palm1 = 2, Pineapple = 1 }, animals = { Deer = 2, Duck = 1 } },
    { trees = { Oak = 1 } } -- ohne Bereiche: gilt überall sonst
} }
rttr:AddMapResource{ name = "Steinhaufen", object = "stones", amount = "stonePiles",
    terrain = { "land", "mountain" }, cluster = 8, density = 80,
    factor = { temperature = { [50] = 1, [90] = 0.3 } } }
```

- Objekte: `trees`, `stones`, `animals`, `decoration`, `fish`, `groundwater`, `coal`, `iron`, `gold`, `granite`,
  dazu Kartenobjekte (`rttr:AddMapObject`) und Erze (`rttr:AddOre`) des Zivilisationsmodus.
  Baum- und Tierarten kommen aus dem Paket der Zone (erstes passendes Paket). Enten nur auf Wasser.
- Terrain: `land`, `mountain`, `freshwater`, `saltwater`, `river`, `shore_fresh`, `shore_salt`, `shore_river`,
  `near_fresh`, `near_salt`, `near_river` (mehrere = eines muss passen).
- Menge: `amount` = Prozent der passenden Knoten (Mittel), oder ein Regler: `"forest"`, `"stonePiles"`, `"coal"`,
  `"iron"`, `"gold"`, `"granite"`. Alles mal Regler „Ressourcen (in %)“. `factor` ändert die Menge je Klima
  (siehe „Kurven im Kartengenerator“).
- Klumpen: `cluster` = Größe in Knoten (glattes Rauschen unter einer Schwelle), `density` = belegter Anteil darin.
  Bodenschätze werden gemeinsam in Klumpen verteilt (Anteile nach ihren Mengen, in der Mitte reich).
- Optional: `temperature`/`humidity`/`height` (harte Grenzen), `zones`, `hqDistance = {min, max}`.
- Fehler im Lua (Tippfehler, unbekannte Art, Bereich falsch herum …) werden beim Laden gemeldet.

### Neue Böden (Texturpaket)

18 zusätzliche Böden in `world.lua` (`w_wet_*`, `w_rust_*`, `w_polar_*`, s2Id 44–61) mit `optional = true`: Der
Generator nutzt sie nur, wenn die Datei im Spielordner liegt (`GFX/TEXTURES/TEX5_WETLANDS.LBM`, `TEX6_RUSTY.LBM`,
`TEX7_POLAR.LBM`, Kopien aus dem Zip). Ihre Klimawerte sind Platzhalter. Das S2-Kartenformat erlaubt höchstens 64
Böden je Landschaft (6 Bit); „world“ hat jetzt 62.

### Grenzen

- Ohne den Zivilisationsmodus kennt das Spiel nur 9 Baumarten und 6 Tierarten. Lädt man dort eine erzeugte Karte, steht an der
  Stelle einer neuen Baumart oder Tierart eine eingebaute (`MapLoader`).
- Temperatur, Feuchtigkeit, Süßwasser/Flüsse und seit 11.12. auch die Zonen werden in der Karte gespeichert (siehe
  „Klima im Spiel“ und „Faktoren multiplizieren und Tooltip am Mauszeiger“). Plantagen ignorieren die Zonen.
- Eisbären lassen sich im Kartenformat nicht speichern.
- Originalkarten werden nicht verändert.

## Militär (Konzept, Stand 2026-11-07)

Im Zivilisationsmodus wird das Militärsystem von S2 ersetzt. Ziel: ein Militär, das auf der Karte präsent ist, auch
außerhalb der Grenzen handelt, Versorgung braucht und verschiedene Einheitentypen hat, ohne RTS-Steuerung einzelner
Einheiten. Noch nichts umgesetzt.

### Entscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-11-07 | Das alte Militärsystem wird im Zivilisationsmodus **komplett ersetzt** (Angriffsfenster, Militäreinstellungen, Verteidiger aus Nachbargebäuden, Seeangriffe, KI-Angriffslogik). Es bleibt nur: Soldaten besetzen Militärgebäude und halten so das Gebiet. |
| 2026-11-07 | **Verbände:** Gruppen von Soldaten, sichtbar auf der Karte, beliebig groß (die Obergrenze ergibt sich aus der Versorgung). Man steuert sie über **Aufträge**, nicht über einzelne Einheiten. Drei Arten: **einfacher Trupp** (von Anfang an), **stehendes Heer** (erst mit der Forschung zum Armeelager, Ära 2), **Miliz** (mit den Wohnhäusern). |
| 2026-11-07 | **Deaktivieren:** Beim einfachen Trupp heißt Deaktivieren Auflösen, Ränge und Erfahrung gehen verloren. Das stehende Heer kann man deaktivieren: Es behält seine Ränge und **trainiert**, solange es deaktiviert ist. Durch Training sammelt es Erfahrung, die Soldaten steigen im Rang auf. Erfahrung gibt es auch nach Kämpfen. |
| 2026-11-07 | **Verbandsfenster** (Knopf in der Leiste unten am Bildschirmrand), das zentrale Fenster für alle Verbände: neue Verbände erstellen, Art (einfacher Trupp, stehendes Heer, Miliz) und Zusammensetzung aus Einheitentypen festlegen (auch bei bestehenden Verbänden), Liste aller Verbände, Auflösen, Aktivieren/Deaktivieren, Kamera zum Verband, Verband auswählen und ihm Befehle geben. Aus welchen Gebäuden Leute und Ausrüstung kommen, steuert man nicht; das ergibt sich daraus, was wo verfügbar ist. |
| 2026-11-07 | **Befehlsverzögerung:** Ein Befehl wirkt erst nach einer Wartezeit, die mit dem Abstand des Verbands zur eigenen Gebietsgrenze wächst (Timer; im eigenen Gebiet keine Verzögerung). Was der Verband tut, sieht man live. Befehle, die unterwegs sind, lassen sich nicht abbrechen. |
| 2026-11-07 | **Kampf** nur zwischen Verbänden (auch mehrere gegen einen), gleichzeitig auf der Karte, kein eigener Schlachtbildschirm. Das Ergebnis hängt an Stats und Position: Wald, Fluss, Höhe, Befestigung, Flanke, Hinterhalt. Die **Formation** ist wählbar und verändert die Stats. |
| 2026-11-07 | **Befestigungsbonus** gibt es nur für die Soldaten im bzw. auf dem Militärgebäude, nicht im Umkreis. Das ist die Garnison: Soldaten im Gebäude gehören zu keinem Verband, ein Verband betritt kein Militärgebäude. Später gilt das genauso für die besetzbaren Mauern. |
| 2026-11-07 | **Moral** ergibt sich aus Versorgung, eigener Truppenstärke und Stärke im Vergleich zum Gegner. Ein Gefecht endet, wenn die Moral einer Seite unter eine Schwelle fällt, nicht erst, wenn alle tot sind; der Verband zieht sich dann zurück, wenn er kann. Bei Versorgungsmangel sinkt die Moral und die Soldaten heilen nicht. |
| 2026-11-07 | Kann ein geschlagener Verband sich nicht zurückziehen, kämpft er bis zum Ende oder gibt auf. Was davon, hängt von der **Kultur** ab (siehe „Notizen für Kulturtraits“). |
| 2026-11-07 | **Deserteure:** Bleibt die Moral lange unter einer tieferen Schwelle, desertiert der ganze Verband und führt ein Eigenleben: Deserteure ziehen umher, plündern, greifen alle an und laufen evtl. zu einem anderen Spieler über. Zurückgewinnen kann man sie nicht. |
| 2026-11-07 | **Versorgung** (Nahrung, Munition, Ausrüstung usw.) läuft nie von selbst. Ein Verband versorgt sich mit dem, was gerade da ist: Lager, Kartenobjekte (z. B. Beerenbüsche, Wild), Plünderung, Nachschub. Steht er **direkt an der Flagge** eines eigenen Lagers (Lagerhaus, HQ, Hafen), nimmt er sich den Bedarf direkt aus dem Bestand. Befehlseinstellung: „Vorrat reicht nur noch für X Minuten → zum nächsten Lager“. Wird der Vorrat knapp, kommt immer eine Nachricht. |
| 2026-11-07 | **Versorgungsposten** schicken Karawanen (sichtbare, einfache Figuren) zu den Verbänden. Im Versorgungsposten wählt man aus, welche Verbände er versorgt; ein Posten kann mehrere Verbände versorgen, ein Verband kann von mehreren Linien versorgt werden. Das läuft automatisch, die Routen lassen sich über Wegpunkte nachsteuern. Versorgungslinien gibt es erst nach den Lasttieren (`pack_animals`). |
| 2026-11-07 | **Armeelager** (Forschung in Ära 2, mit ihr kommt auch das stehende Heer): Unterkunft für ein stehendes Heer, solange es inaktiv ist; ein Verband im Lager wird direkt versorgt. |
| 2026-11-07 | Auftrag **„Zurück“** ohne Armeelager: Der Verband geht zum nächsten eigenen Lagerhaus, HQ oder Hafen und steht dort bereit. |
| 2026-11-07 | **Auflösen:** Der Verband geht zum nächsten Lagerhaus, legt seine Ausrüstung ab und wird wieder zu Helfern (Miliz: zurück in die Häuser und Berufe). Der Rang geht dabei verloren. |
| 2026-11-07 | **Eroberung** (vorerst): Ein Verband greift ein Militärgebäude direkt an, nach der Übernahme bleibt **1 Soldat** im Gebäude. Mauern und Belagerung kommen später, das Katapult wird dafür umgebaut. |
| 2026-11-07 | **Miliz:** Ausrüstungsplatz in den Wohnhäusern, Einberufen wie in Manor Lords, jeder Milizverband hat ein eigenes Milizlager. |
| 2026-11-07 | **Feldlager** außerhalb der Grenze dienen als Befestigung und evtl. als Kolonie, nicht zur Versorgung. |
| 2026-11-07 | **Schiffe:** Zivile Schiffe bleiben wie bisher. **Kampfschiffe** sind Verbände auf dem Wasser, führen Seekämpfe und nehmen Landverbände auf (Betreten und Verlassen wie in Siedler 4, an jeder Küste). Typen z. B. Kriegsschiff (stark im Seekampf), Landungsboot (schwach, viel Platz für Truppen) und Zwischenstufen. Keine Versorgungslinie, dafür ein großer Vorrat an Bord, aufgefüllt im Hafen. Das Schiff selbst braucht keine Versorgung, nur die Truppen an Bord; ein Schiff ohne Truppen verbraucht nichts. |

### Technische Auslegung (Vorschlag)

- Ein Verband ist **ein Kartenobjekt**, das von Knoten zu Knoten zieht und seine Soldaten in Formation zeichnet. Die
  Soldaten (Typ, Rang, Lebenspunkte, Ausrüstung) sind Daten des Verbands.
- Befehle sind GameCommands. Die Verzögerung wird beim Erteilen aus dem Abstand zum nächsten eigenen Gebietsknoten
  berechnet: **20 GF pro Knoten**, so lange wie ein Läufer für die Strecke braucht (10 Knoten ≈ 10 s bei normaler
  Geschwindigkeit). Befehle treffen in der Reihenfolge ein, in der sie erteilt wurden.
- Drei Ebenen: **Auftrag** (verzögert, als Liste), **Haltung** (aggressiv, standhaft, ausweichen, verborgen),
  **Regeln** (wirken sofort, z. B. Rückzug ab Moral, Verfolgungsweite, Vorrat für weniger als X Minuten → zum Lager).
- Aufträge: Marschieren (Wegpunkte), Halten (Verschanzung wächst mit der Zeit), Patrouille, Erkunden, Angreifen
  (Verband, Gebäude, Gebiet), Gebiet verteidigen, Geleitschutz, Feldlager, Zurück, Auffüllen, Vereinen/Teilen, Auflösen,
  Ein-/Ausschiffen; später Belagern, Plündern.
- Kampftakt etwa 1 s: Abstand ≤ Reichweite → Fernkampf (verbraucht Munition, Höhe gibt Reichweite und Schaden, Wald
  gibt Deckung); Kontakt → Nahkampf, die Breite der Formation bestimmt, wie viele gleichzeitig kämpfen. Schaden trifft
  die Seite, von der er kommt (Blickrichtung, 6 Richtungen). Ob es zum Nahkampf kommt, entscheidet die Haltung des
  Beschossenen. Wasser dazwischen → nur Fernkampf.
- Weil nur Verbände kämpfen, tritt die Garnison eines angegriffenen Militärgebäudes im Gefecht wie ein feststehender
  Verband mit dem Befestigungsbonus an. Im Verbandsfenster erscheint sie nicht. Ihre Größe ist durch das Gebäude begrenzt
  (`NUM_TROOPS`: Baracke 2, Wachstube 3, Wachturm 6, Festung 9).
- Gerechnet wird nur mit Ganzzahlen, damit MSVC und GCC im Mehrspieler dasselbe Ergebnis haben.
- Einheitentypen, Formationen, Geländewerte und der Bedarf je Einheitentyp kommen aus Lua.
- Karawanen nach dem Vorbild von `nofTradeLeader`/`nofTradeDonkey`, die schon heute frei über die Karte laufen.
- Schiffe fahren in RttR heute nur Hafenplätze an. Für Landungen an jeder Küste braucht es eine eigene Wegfindung auf
  dem Wasser.

### Notizen für Kulturtraits

- Verhalten eines geschlagenen Verbands, der sich nicht zurückziehen kann: bis zum Ende kämpfen oder aufgeben.

### Reihenfolge (Nutzer, 2026-11-07)

1. **M1:** Verbandsfenster, Verbände (einfacher Trupp) gründen, auf der Karte bewegen, Aufträge, Befehlsverzögerung,
   KI. Ohne Armeelager und Eroberung.
2. **M3:** Einheitentypen und Ausrüstung über Lua und den Techtree. Die Kampfwerte werden hier angelegt und ab M2
   benutzt.
3. **M4:** Versorgung (Vorrat, Lager, Kartenobjekte, Versorgungsposten, Karawanen), Armeelager und stehendes Heer.
4. **M2:** Gefechte (Gelände, Flanke, Formation, Moral, Fernkampf, schießende Garnisonen) und Eroberung.
5. **M5:** restliche Aufträge.
6. **M6:** Kampfschiffe.

Bis M2 fertig ist, bleibt das alte Militärsystem im Modus aktiv, damit es zwischendurch Krieg gibt und `ai-battle`
testbar bleibt; mit M2 wird es im Modus abgeschaltet (Vorschlag Claude, 2026-11-07).

Später: Miliz (mit den Wohnhäusern), Feldlager und Kolonien, Mauern, Belagerung.

## Geld und Finanzen (Konzept, Stand 2026-11-08)

Geld bekommt in S2 erst Sinn, wenn es Gegenüber mit eigenen Interessen gibt: Haushalte, Soldaten, Händler, andere
Spieler. Das Konzept hängt deshalb eng an den Wohnhäusern (Bedürfnisse wie in Anno, siehe Konzept des Nutzers) und am
Militär (Sold). Noch nichts umgesetzt.

### Entscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-11-08 | **Marktmodell:** Zwischen Wohnhäusern und Waren steht ein **Markt**. Wohnhäuser bestellen nicht selbst; liegt ein Haus an keinem Markt, wird es nicht versorgt. Jedes Haus gehört immer zum **nächsten Markt**. Der Markt bestellt den Bedarf seiner Häuser per Träger. |
| 2026-11-08 | **Marktgänger:** Jedes Haus schickt regelmäßig einen Marktgänger zum Markt. Er läuft **auf den Straßen** (wie ein Soldat auf dem Weg zum Militärgebäude), bezahlt am Markt mit Münzen oder Tauschware und trägt die Ware heim. |
| 2026-11-08 | **Geld ist physisch:** Die Staatskasse sind die Münzen in den Lagern (plünderbar). Zwischen Gebäuden reist Geld als Ware (Geldkisten zwischen Markt und Lager, Sold per Karawane), innerhalb des Marktumkreises trägt es der Marktgänger. Haushalte haben ein eigenes Vermögen. (Vorschlag Claude, vom Nutzer übernommen.) |
| 2026-11-08 | **Tausch** ist der Normalfall ohne Münzen (Ära 0, Münzmangel): Ware gegen Ware im Verhältnis ihrer Werte. Dieselbe Regel gilt mit fremden Händlern und anderen Spielern. (Vorschlag Claude, vom Nutzer übernommen.) |
| 2026-11-08 | **Preise** und alles andere Finanzielle werden **automatisch** berechnet. Die Hebel des Spielers: Gebäude bauen (damit formt er die Wirtschaft) und der **Steuersatz**. |
| 2026-11-08 | **Lohn pro Arbeitsplatz**, berechnet als **Lohn pro produzierter Ware**: Ein schlecht versorgter Betrieb macht wenig Umsatz, seine Arbeiter können sich weniger leisten → Unzufriedenheit, geringeres Wachstum. Lohn pro Haus ist verworfen. |
| 2026-11-08 | Lohn nach **Wertschöpfung** (Stufe 2, siehe unten). Einen Arbeitsmarkt (Stufe 3) gibt es nicht, er passt nicht zu Siedler 2. |
| 2026-11-08 | **Luxusbedürfnisse** sind der Anreiz, Wohnhäuser zu verbessern: Sie holen Geld in die Staatskasse zurück. |
| 2026-11-08 | **Heimarbeit** gibt es nur über spezielle Forschungen und Hausupgrades, nicht als Standard. Welche Waren (historisch korrekt), recherchiert der Nutzer; Vorschläge siehe unten. |
| 2026-11-08 | **Selbstversorgung:** Manche Gebäude decken Bedürfnisse aus eigener Produktion, z. B. der Bäcker mit Wohnstube sein Brot oder der Bauernhof mit seinen Erträgen. Diese Bedürfnisse kaufen sie nicht am Markt. |
| 2026-11-08 | **Zuhause:** Jeder Arbeiter wohnt in einem Haus. Häuser sind auf **Berufsgruppen** beschränkt (ein Minenarbeiter lebt nicht in einer Luxusvilla). Ein Arbeiter ohne freies Bett wird trotzdem einem Haus zugeordnet, weil er Bedürfnisse hat. |
| 2026-11-08 | **Pendeln** wird nur gerechnet, nicht als Figur gezeigt. Während der Arbeiter pendelt, zeigt das Arbeitsgebäude eine Info. |

### Technische Auslegung (Vorschlag)

- Kassen sind Zähler in Haus, Markt und Lager (in Talern). Eine Münz-Ware steht für einen Beutel mit mehreren Talern, sonst
  müsste die Münzerei Tausende Münzen prägen. Hat ein Markt zu viel Geld, schickt er eine Geldkiste ins Lager; hat er zu
  wenig, bestellt er eine.
- Der Lohn wird beim Markt des Wohnhauses gutgeschrieben, der Marktgänger holt ihn beim nächsten Besuch ab. Steuern werden
  beim Marktbesuch fällig (Münzen oder Naturalien).
- Jeder Markt berechnet alle paar Sekunden seine eigenen Preise je Ware aus der Nachfrage seiner Häuser und der
  Verfügbarkeit der Ware. Sie gleiten zum Gleichgewicht und bleiben in einem Rahmen um den Grundpreis aus Lua.
  Gerechnet wird nur mit Ganzzahlen.
- Lohn = (Preis der Ware − Preis der verbrauchten Eingänge) × Lohnanteil (Wertschöpfung, entschieden). Verworfen:
  reiner Stücklohn ohne Eingänge und ein Arbeitsmarkt je Berufsgruppe.
- Der Lohn wird über einige Minuten geglättet und Haushalte haben Ersparnisse, damit nicht jeder Stau sofort das
  Wachstum trifft. Berufe ohne Ware (Förster, Geologe, Späher, Bibliothekar) bekommen einen Zeitlohn aus dem
  Durchschnittslohn.
- Wohnort als Verweis Arbeiter → Haus, vergeben bei Arbeitsantritt (nächstes Haus der passenden Berufsgruppe), neu bei
  Bau oder Abriss eines Hauses. Die Pendelzeit ergibt sich aus der Weglänge über die Straßen. Der Weg wird einmal
  berechnet und gespeichert und nur neu berechnet, wenn sich das Straßennetz geändert hat (Zähler). Hintergrund: Eine
  Figur auf Straßen rechnet heute an jeder Flagge `FindHumanPathOnRoads` neu (`noFigure::WalkToGoal`).
- Selbstversorgung in Lua: welche Ware welches Bedürfnis deckt und wie viel; der Eigenverbrauch wird vor der Flagge
  abgezweigt. Getreide ist heute keine Nahrung.
- Der Markt bestellt wie die Bibliothek nach Tags, ohne Grenze von 3 Eingängen.
- Geld fließt nur über Marktkäufe und Steuern in die Staatskasse zurück. Sparen die Haushalte, fehlt Geld im Umlauf →
  Nachprägen → steigende Preise. Luxus und Steuern sind die Rückflüsse.

### Heimarbeit: Vorschläge von Claude (vom Nutzer zu prüfen)

- Spinnen: Wolle, Flachs oder Baumwolle → Garn
- Weben: Garn → Tuch (Verlagssystem, ab dem Spätmittelalter)
- Korbflechten: Weide oder Schilf → Körbe
- Töpfern: Ton → einfache Gefäße
- Hausbrauen: Getreide → Bier (im Mittelalter oft Arbeit der Frauen im Haushalt)
- Schnitzen: Holz → Holzgeschirr; Knochen → Knochenschmuck
- Kerzenziehen: Talg → Kerzen (Talg als Nebenprodukt der Fleischerei)
- Nähen: Tuch → Kleidung
- Strohflechten: Stroh → Matten (Stroh als Nebenprodukt des Bauernhofs)
- Später: Klöppeln (Spitze, ab dem 16. Jh.), Nagelschmieden (17./18. Jh.)

### Träger

Siehe Abschnitt „Transport: Träger in Gebäuden“ (keine Fron, keine Dauerträger auf Straßen).

## Transport: Träger in Gebäuden (T84, Schritt 1 und 2 umgesetzt, Stand 2026-12-25)

Im Zivilisationsmodus steht kein Träger mehr auf der Straße. Wer Waren trägt, ist in einem Gebäude angestellt. Wer etwas
braucht, holt es selbst. Das vollständige Konzept mit den späteren Schritten (Esel, Trägerstationen, Ochsenkarren,
Flussboote, Eisenbahn) steht im Projekt unter `claude/konzept-transport.md`. Wie viel jemand auf einmal trägt, steht im
nächsten Abschnitt „Volumen und Transportmittel“. Ohne den Zivilisationsmodus gilt der
Transport des Originals unverändert (`civ::usesPorters`). Tests: `CivTransportSuite` (`testCivTransport.cpp`).

Begriffe: *Facharbeiter* = der Arbeiter mit dem Beruf des Gebäudes, z. B. Baker. *Träger* = Beruf `Porter`, braucht kein
Werkzeug. *Gang* = einmal hin zur Ware und zurück. *Herrenlos* = die Ware liegt an einer Fahne und hat kein Ziel. *Knoten*
= Punkt der Karte, 1 Knoten Weg dauert 20 GF = 1 Sekunde.

### Entscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-11-09 | **Der Käufer holt.** Mehrere verschiedene Arbeiter je Gebäude: Ein Träger braucht kein Werkzeug und erhöht die Produktion, wenn er gerade nicht trägt. |
| 2026-11-09 | **Die Dauerträger** (ein fester Träger je Straßenabschnitt) **entfallen.** Fron und Händler gibt es nicht. |
| 2026-11-09 | **Lagerhäuser haben Träger als Arbeiter.** Sie sammeln alle herrenlosen Waren ein und beliefern die Baustellen. |
| 2026-11-09 | **Fernverkehr später über Umschlagplätze** (Karawanserei, Anlegestelle, Bahnhof), die wie Häfen arbeiten. |
| 2026-12-25 | **Träger ist ein eigener Beruf** und immer in einem Gebäude angestellt. Technologien schalten neue Transportmöglichkeiten frei. |
| 2026-12-25 | **Die Gehzeit kommt zur Arbeitszeit dazu.** `waitTime`, `workTime` und `waitAfterTime` zählen voll. Der Facharbeiter geht erst nach dem ganzen Arbeitsschritt. |
| 2026-12-25 | **Obergrenze 100 Knoten je Gang** (F-229). Ob eine Trägerstation oder die Leute des Gebäudes gehen, wird später dynamisch berechnet, nicht nach einer festen Strecke. |
| 2026-12-25 | **Technologien des Transports** (F-230): vorerst wie im Konzept, wichtig ist zuerst, dass das System läuft. |

### Wer trägt was?

| Ware | Wer sie trägt |
|---|---|
| Eingänge, Werkzeuge und Wissensmedien eines Arbeitsgebäudes | seine Träger, sonst sein Facharbeiter |
| Baumaterial für Baustellen, Coins und Armor für Militärgebäude | ein Träger des Lagers, in dem sie liegen. Liegen sie an einer Fahne: ein Träger des nächsten Lagers |
| herrenlose Waren | ein Träger des nächsten Lagers, das sie aufnimmt |
| Waren von Lager zu Lager und zum Hafen | ein Träger des Lagers, in dem sie liegen |

### Regeln

1. **Produkte bleiben an der Fahne** ihres Gebäudes, ohne Ziel, bis sie jemand holt. Eigenes Saatgut einer Farm kommt
   gleich in ihren Vorrat (`nobUsual::KeepOwnSeed`).
2. **Bestellt wird nur, wenn jemand losgehen kann.** Welche Ware das Gebäude bekommt, entscheidet weiter die
   Inputverteilung. Die Quelle ist die über die Straßen nächste, egal ob Lager oder Fahne (`civ::Haulage::Order`). Ab da
   ist die Ware reserviert. *Beispiel:* Zwei Bakeries brauchen Flour, eins liegt an der Fahne der Mill: Genau ein Baker
   geht los.
3. **Der Facharbeiter** geht nur, wenn für den nächsten Arbeitsschritt etwas fehlt, das niemand gerade bringt. Wenn er
   geht, füllt er seine Tragkraft auch mit Vorrat. Hat das Gebäude mehrere Gruppen (`recipes`), holt er für die wertvollste, deren fehlende Waren es gibt.
4. **Träger des Gebäudes** holen auf Vorrat. Sie warten, bis sich der Gang lohnt (F-237, „Gänge bündeln“, Abschnitt
   „Volumen und Transportmittel“). Stellen: `porters` in Lua, sonst
   aufgerundet(Gänge je Arbeitsschritt × 760 GF ÷ Dauer des Arbeitsschritts), höchstens 3 (`civ::getNumPorterPlaces`).
   Ein Gang bringt so viele Stück, wie in zwei Hände passen. *Beispiel:* 1,8 Waren mit Volumen 0,6 je Schritt sind 0,6
   Gänge, denn 3 Stück passen in einen Gang. Eigenes Saatgut, Dünger, Zuchttiere und Eingänge „nur Überschuss“ zählen nicht.
5. **Einstellen:** Ein Arbeitsgebäude stellt einen Träger ein, sobald das Holen in 10 Minuten mindestens 30 Sekunden
   Arbeitszeit gekostet hat. Ein Lager stellt den ersten sofort ein, weitere, wenn ein Auftrag 30 Sekunden überfällig ist,
   höchstens einen alle 10 Sekunden. Träger sind Gehilfen (`Helper`), die den Beruf wechseln.
6. **Entlassen** wird nur, wenn irgendwo ein Beschäftigter fehlt und kein Gehilfe frei ist: der Träger, der am wenigsten
   unterwegs war, sofern es unter 10 % seiner Zeit waren.
7. **Helfen:** Jeder Träger, der beim Beginn eines Arbeitsschritts im Haus ist, macht ihn 25 % schneller.
8. **Lagerträger** (Hauptquartier 30, Lagerhaus und Hafen 15 Stellen) arbeiten ihre Aufträge in dieser Reihenfolge ab:
   zuerst alles, ohne das bald jemand stirbt (Nahrung, Wasser, Wärme; `IsForDyingHome`, `IsNeededByDying`, seit 2027-01-01), dann
   beliefern (Waren für Soldaten unter 75 % zuerst, siehe Abschnitt „Wohnhäuser“, Regel 13), einsammeln (erst 30 Sekunden nach dem
   Ablegen, damit Käufer Zeit haben; Fahnen mit mindestens 6 Waren zuerst), in andere Lager bringen. Was die Soldaten eines Lagers
   bestellt haben, zählt als Beliefern. Wartet ein Auftrag 2 Minuten, hilft ein freier Träger eines anderen Lagers.
9. **Kein leerer Weg:** Auf dem Rückweg nimmt ein Lagerträger eine herrenlose Ware mit, wenn der Umweg höchstens 8 Knoten
   beträgt. Wer aus einem Arbeitsgebäude zu einem Lager geht, nimmt Produkte seiner eigenen Fahne mit. Beides, so viel er
   tragen kann.
10. **Reichweite** (einfache Strecke, `transport.lua`): Die Leute eines Arbeitsgebäudes gehen höchstens 40 Knoten weit
    (`maxDistance`), Lagerträger 200 (`porterDistance`, Nutzer 2026-12-30). Liegt kein Lager in 40 Knoten, bringen Lagerträger
    dem Gebäude, was seine Leute nicht selbst finden (`Haulage::IsSuppliedByPorters`). Liegt eine Ware noch weiter weg oder
    jenseits des Meeres, bestellt sie das Lager beim Abnehmer, sie kommt in Etappen von Lager zu Lager oder mit dem Schiff
    (`Haulage::Restock`, `Haulage::FindNextStop`).
    **Nur so viele Stück, wie fehlen** (T121, F-294, Nutzer 2027-01-01: „Ja“): Jede Ware merkt sich, für wen sie kommt
    (`Ware::GetOrderedFor`), und das Gebäude nennt, was ihm fehlt (`noBaseBuilding::GetMissingWares`). *Beispiel:* Einem Hunter fehlt
    1 Speer: 1 Speer macht sich auf den Weg. Vorher waren es bis zu 6 jeder der 7 Speerarten. Sie warteten auf einen Träger, einige
    über 70 Minuten, und so lange konnte sie niemand nehmen. Kommt schon eine passende Ware ohne Besteller in dasselbe Lager, zählt sie
    mit. Test: `OnlyWhatIsMissingGoesToAnotherWarehouse`. *Gemessen* (3 Karten 512 × 512, je 4 KI, 3 Stunden): Ab Minute 150 warten
    303 statt 448 Aufträge je KI auf einen Lagerträger. Rund die Hälfte davon sind Eingänge und Werkzeuge für Arbeitsgebäude, die
    über 40 Knoten weit weg liegen. Das Land war 6 % kleiner, die Zahl der Gebäude 5 % größer, beides innerhalb der Schwankung zwischen zwei Partien.
11. **Störfälle:** Verschwindet die Quelle, das Ziel, das eigene Gebäude oder die Straße, sucht der Träger an der nächsten
    Fahne einen neuen Weg oder ein anderes Lager. Findet er keins, legt er die Ware an der Fahne ab. Ist dort kein Platz
    oder gibt es die Straße unter ihm nicht mehr, ist sie verloren. Die Inventur stimmt danach.

### Was entfallen ist

- Träger, Esel und Bootsträger auf Straßen, die Eselstraße, Wasserstraßen und das Fenster für die Transportreihenfolge.
- DonkeyBreeder des Originals (`enabled = false`): Er machte aus Grain und Water die Figur für die Eselstraße. Esel sind jetzt
  eine Ware aus der DonkeyFarm (Abschnitt „Volumen und Transportmittel“).
- `rttr:SetFlagWaitLimit` („Älteste Ware zuerst“, F-207) und die Eselzucht der KI (F-208): Waren wandern nicht mehr von
  Fahne zu Fahne, also staut sich dort nichts. `rttr:SetFlagWorkLimit` steht auf 8, weil kein Platz für durchreisende
  Waren frei bleiben muss.

### Im Code

| Datei | Aufgabe |
|---|---|
| `figures/nofPorter.*` | Eine Figur auf einem Gang: ein Träger oder der Facharbeiter selbst. Geht der Facharbeiter, bleibt seine eigentliche Figur im Gebäude im Zustand `Fetching` |
| `buildings/PorterCrew.*` | Die Träger eines Gebäudes und seine Transportmittel, in `nobUsual` und `nobBaseWarehouse` |
| `civ/Haulage.*` | Je Spieler: nächste Quelle, Aufträge der Lagerträger, Einstellen, Entlassen, Etappen |
| `buildings/WorkTimeMeasure.*` | Neue Art `Fetching`: Arbeitszeit, die das Holen kostet. Sie zählt nicht als fehlender Eingang, sonst baute die KI weitere Zulieferer, obwohl nur der Weg zu lang ist |
| `gamedata/civ/transport.lua` | `rttr:SetTransport{ ... }`, alle Zahlen von oben |

**KI (`EconomyPlanner::IsTransportOverloaded`):** Sind alle Stellen eines Lagers besetzt und warteten seine Aufträge in
den letzten 10 Minuten im Mittel mindestens 2 Minuten, oder liegen mindestens 16 Waren länger als 2,5 Minuten an Fahnen,
ohne dass jemand sie holt, baut sie ein Lagerhaus dort, wo die Waren warten, mindestens 15 Knoten vom nächsten Lager.

**Oberfläche:** Fenster des Arbeitsgebäudes: „Porters 1/2“ und „Fetching took 12% of the working time“. Lager: „Porters
7/30, 3 jobs wait (0:45)“. Fahne: je Ware eine Zeile, z. B. „Flour: fetched by Bakery“ oder „Flour: waits 0:12“.

### Gemessen

4 Partien (Karten 3, 5, 9 und 21, 512 × 512, je 4 KI, 2 Stunden), Mittel je KI, vorher = Stand `aaac82e`:

| | vorher | jetzt |
|---|---|---|
| Land nach 1 / 2 Stunden | 2 940 / 8 130 Knoten | 3 250 / 9 570 Knoten |
| fertige Gebäude (mit Militärgebäuden) nach 1 / 2 Stunden | 76 / 173 | 78 / 198 |
| erforschte Technologien nach 2 Stunden | 28,6 | 30,9 |

Träger je KI jetzt (Median der Karten): nach 10 Minuten 20, nach 30 Minuten 31, nach 1 Stunde 70, nach 2 Stunden 228. Vor
dem Umbau (Stand `4b7fcaa`, dieselben 4 Karten mit je 4 KI) standen nach 1 Stunde 308 und nach 2 Stunden 794 Träger auf den
Straßen. Die Rechenzeit einer Partie ist gleich geblieben (Karte 5, 1 Stunde: 70 s vorher, 71 s jetzt).

**Stellen im Lager:** Mit 12 (Hauptquartier) und 6 (Lagerhaus) lagen auf Karte 5 bis zu 115 Waren an Fahnen, weil alle
Träger beschäftigt waren, und Holzfäller standen still. Mit 30 und 15 liegen nach 1 Stunde im Median rund 50 herrenlose
Waren an Fahnen. Die 30 Sekunden, die sie für Käufer liegen bleiben, sind darin enthalten.

### Historischer Hintergrund (Recherche 2026-11-08)

- Kurze Wege trugen Erzeuger oder Käufer selbst: Der Bauer brachte sein Getreide zum Markt und zur Mühle, der Bäcker kaufte
  Getreide, ließ es mahlen und zahlte dem Müller einen Mahllohn.
- Fernhandel organisierten Kaufleute und Verleger; sie heuerten bezahlte Transporteure an: Schiffer, Fuhrleute, Säumer
  (Genossenschaften mit Monopol auf ihrem Wegabschnitt, Umladen in Susten), Kameltreiber, in Mesoamerika Berufsträger in
  Staffeln, in Indien die Banjaras mit Ochsenkarawanen.
- Strategische Versorgung organisierte der Staat: Annona in Rom, Caoyun auf dem chinesischen Kaiserkanal, die Speicher der
  Inka, die Proviantwidmung für den steirischen Erzberg.
- Landtransport war sehr teuer: Weizen 100 römische Meilen über Land kostete etwa 55 % seines Werts, über See etwa 1,3 %
  (nach Duncan-Jones).

## Volumen und Transportmittel (T85, umgesetzt, Stand 2026-12-26)

Jede Person trägt auf einem Gang Waren mit zusammen höchstens 2 Volumen. Mit einem Transportmittel, z. B. einem Korb, trägt
sie mehr. Der Esel ist ein Transportmittel, das Getreide frisst. Das vollständige Konzept steht im Projekt unter
`claude/konzept-2026-12-26-transportmittel.md`. Tests: `CivTransportSuite`, `CivWindowsSuite` (`WindowsShowTransportGear`) und
`EconomyPlannerSuite` (`TransportGearForBusyPorters`, `CheapestTransportGearAndItsFeed`).

Begriffe: *Tragkraft* = so viel Volumen trägt eine Person auf einem Gang. *Volumen* = so viel Tragkraft braucht 1 Stück einer
Ware. *Transportmittel* = Ware, die die Tragkraft einer Person erhöht (Basket, CarryingFrame, Handcart, Donkey). *Futter oder
Treibstoff* = Ware, die ein Transportmittel oder Werkzeug beim Benutzen verbraucht (in Lua `fuel`).

### Entscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-12-26 | **Tragkraft 2, Volumen je Ware** (Nutzer): Holzstämme 2, Kohlköpfe 0,6. Waren mit hohem Volumen lassen sich nur mit Transportmitteln tragen. |
| 2026-12-26 | **Eigene Plätze und Abnutzung je gelaufenem Knoten** (F-231, „Ja“). |
| 2026-12-26 | **Korb nur aus flechtbarem Material** (F-232, „Ja, nur flechbares“). |
| 2026-12-26 | **WoodenWheelbarrows wird zum Handcart** (F-233, „Ja, Schubkarren werden aber historisch gesehen erst im Mittelalter erfunden“). |
| 2026-12-26 | **Tragegestell + 1,5** (F-234). „Wie genau die einzelnen Werte sind, muss ich sowieso durch tests und balancing herausfinden“: Jede Zahl steht in Lua. |
| 2026-12-26 | **Das Tragegestell ist eine eigene Ware** (F-236, „Ja, eigene Ware“). |
| 2026-12-26 | **Manche Transportmittel und Werkzeuge brauchen zusätzlichen Input** (Nutzer: „wie zB. Grain oder Treibstoff für jeden Transportschritt“). |
| 2026-12-26 | **Gänge bündeln** (F-237, „Ja“): Ein Träger eines Gebäudes wartet, bis seine Ladung voll ist oder der Vorrat nur noch für die Gehzeit reicht. So lange hilft er im Haus. |
| 2026-12-26 | **Pflanzen wachsen nach Klima** (T9, Schritt A, F-241 „Ernte nach Klima“: „Ja“, F-242 „Abstufung für 20 Pflanzen eintragen“: „Nein“, F-243 „Kompost erhöht die Ernte“: „Ja“): Der Wert aus den Klimaregeln (1 bis 100 %) bestimmt Wachstumszeit und Ernte. Farmen säen dort, wo ein Schritt samt Weg am meisten bringt, bauen bevorzugt an, was bei ihnen besser wächst als bei den anderen Farmen, und lassen knappes Saatgut der Farm, die mehr daraus macht. Abschnitt „Wachstum nach Klima“. Spielstand-Version 55. |
| 2026-12-26 | **Wilde Pflanzen verhindern keinen Bau** (T58, F-169 „Wer darf überbauen“, Nutzer 24.12.: „Pflanzen und Treibholz haben in Realität nie einen Bau verhindert und können einfach überbaut werden“, 26.12.: „Ja“ zu „nur Gebäude, Fahnen und Straßen, gesäte Felder bleiben geschützt“): Feld `overbuild` in `rttr:AddMapObject`, gesetzt bei den 33 wilden Feldpflanzen. Abschnitt „Wilde Pflanzen überbauen“. |
| 2026-12-26 | **Klimawerte für alle Feldpflanzen** (F-242, jetzt „Ja“; das „Nein“ davor galt nur Reed): `weights` statt Grenzen, Werte nach den besten und schlechtesten Bedingungen jeder Art. Reed wächst bei Feuchtigkeit bis 100 voll, nur im Regenwald nicht. Abschnitt „Klimawerte der 33 Feldpflanzen“. |
| 2026-12-26 | **WoodWorkshop** (Nutzer, in `workshops.lua`): Rollingpin, RodAndLine, Bow und Torch brauchen 0,3 Wood, RodAndLine und Bow nur noch Rope, WoodenBucket 0,5 Boards, WoodenPress, Handcart und Bellows Boards statt Wood. |

### Volumen

| Volumen | Waren | in die Hände (2) | Basket (3) | CarryingFrame (3,5) | Handcart (4) | Donkey (6) |
|---|---|---|---|---|---|---|
| 0,2 | Saatgut, Setzlinge, Coins, Pfeile, Feathers, Beeswax, Genussmittel, Wissensmedien | 10 | 15 | 17 | 20 | 30 |
| 0,6 | Nahrung, Getreide und Futter, Flour, Fasern, Yarn, Häute, Leather, Klebstoffe, Quicklime, Werkzeuge, Waffen, Schilde, Rüstungen, Poultry, GuineaPig | 3 | 5 | 5 | 6 | 10 |
| 1 | alles ohne eigenen Wert, z. B. Boards, Erze, Coal, Water, Beer, Adobe | 2 | 3 | 3 | 4 | 6 |
| 1,7 | Steine (Tag `Stones`) | 1 | 1 | 2 | 2 | 3 |
| 2 | Stämme (Tag `Wood`), Boat, Handcart | 1 | 1 | 1 | 2 | 3 |
| 4 | WoodenPress, BronzePlough, IronPlough | 0 | 0 | 0 | 1 | 1 |

- **Große Tiere** (Cow, Pig, Sheep, Goat, Llama, Seal, Donkey) laufen am Strick mit (`walks = true`): Jeder führt genau eins und
  trägt dabei nichts anderes.
- **Baumaterial und Transportmittel** haben höchstens das Volumen, das eine Person ohne Transportmittel trägt. Alles andere
  ist ein Ladefehler: Sonst könnte ein Spieler nichts mehr bauen oder das erste Transportmittel nicht holen.
- Fahnen (8 Waren) und Lager zählen weiter Stück.
- Der Code rechnet in Hundertsteln (0,6 → 60). Kommazahlen könnten im Mehrspieler auf zwei Computern verschieden gerundet
  werden.

### Transportmittel

| Ware | Tragkraft | Haltbarkeit | Herstellung | ab wann |
|---|---|---|---|---|
| Basket | + 1 | 2 000 Knoten | BasketWeaver (kleines Gebäude): 2 `Wicker` (Reed, PapyrusPlant, Thatch, LindenBast, Agave, Bamboo) | Spielbeginn |
| CarryingFrame | + 1,5 | 3 000 Knoten | WoodWorkshop: 1 Wood, 0,5 `fastener` | Technologie `carrying_frames` (Ära 0, nach `storage`, 5 IWP) |
| Handcart | + 2 | 4 000 Knoten | WoodWorkshop: 2 Boards, 1 `fastener` | Technologie `handcarts` (Ära 0, nach `carrying_frames`, 8 IWP) |
| Donkey | + 4 | 60 000 Knoten, frisst 1 `Grain` je 600 Knoten | DonkeyFarm: 2 Arbeitsschritte mit je 1 Grain und 1 Water | Technologie `pack_animals` (Ära 1, nach `animal_husbandry`, 14 LWP) |

Der Handcart ist auch ein Werkzeug (Werkzeugplatz `Cart`) in DiggingPit und OreCollector: 50 Arbeitsschritte, + 10 % Tempo.

**Der Donkey** läuft neben der Person, die Ware liegt auf seinem Rücken. Als Ware läuft er am Strick mit. Die DonkeyFarm fängt
zuerst 2 Wildesel (`WildAss`) ein, wie die anderen Tierzuchten (Abschnitt „Pflanzen und Tiere“). Wildesel leben in
trockenen Gebieten von Africa, wo der Afrikanische Wildesel zu Hause ist, von dem der Hausesel abstammt, und seit 2026-12-28 im heißen Orient
(Wildesel sind aus der Zeit nach der Eiszeit auch in Arabien nachgewiesen). Wer woanders spielt, bekommt Esel nur durch Handel oder Eroberung und
baut solange Handcarts.

### Regeln

1. **Plätze:** Ein Arbeitsgebäude hat 1 Platz für den Facharbeiter und 1 je Stelle für Träger. Ein Lager hat 1 je
   eingestelltem Träger. In jeden Platz passt jedes Transportmittel. Gebäude, denen keins Gänge spart, haben keine Plätze.
2. **Bestellt wird erst bei Bedarf:** Ein Transportmittel fehlt, wenn in den letzten 10 Minuten jemand losging, der damit
   mehr hätte mitnehmen können, und keins frei war (`PorterCrew::GearWasMissing`). Dazu kommt Ersatz, sobald eins nur noch
   15 % seiner Haltbarkeit hat (derselbe Anteil wie bei Werkzeugen). *Beispiel:* Von 30 Lagerträgern tragen höchstens 8
   zugleich mehr, als in zwei Hände passt: Das Lager holt sich 8.
3. **Welches?** Ein Arbeitsgebäude will das kleinste Transportmittel, das ihm mindestens ein Zehntel der Gänge spart. Ein
   größeres will es lieber, wenn es damit noch einmal mindestens ein Fünftel weniger Gänge braucht. Gibt es sein liebstes
   nicht, nimmt es ein anderes nützliches (`civ::getUsefulGear`). *Beispiele:* Mill Basket, Bakery und Kitchen Handcart,
   LimeKiln CarryingFrame, Sawmill und WoodWorkshop nur Handcart, weil ein Stamm in Korb und Tragegestell nicht öfter passt
   als in die Hände. Ein Lager nimmt das mit der größten Tragkraft zuerst.
4. **Holen:** Träger des Gebäudes holen ein fehlendes Transportmittel auch allein. Der Facharbeiter bringt es mit, wenn er
   ohnehin zu diesem Lager geht. Auf dem Heimweg trägt er die anderen Waren schon darin.
5. **Benutzen:** Passt die Ladung in die Hände, bleibt das Transportmittel im Haus. Sonst nimmt die Person das kleinste, das
   reicht, von gleichen das am stärksten abgenutzte. Niemand benutzt zwei zugleich.
6. **Abnutzung:** Jeder gelaufene Knoten zählt, hin und zurück. Ist die Haltbarkeit unterwegs zu Ende, geht die Person den
   Gang noch fertig. Danach ist es weg.
7. **Zu schwer für das Gebäude:** Kann niemand im Gebäude eine Ware tragen (Volumen 4 ohne Handcart), bringt sie ein
   Lagerträger mit seinem Transportmittel, wie Baumaterial zu einer Baustelle. *Beispiel:* der IronPlough für die GrainFarm.
   Hat kein Lager ein passendes, wird nichts reserviert. Liegt so eine Ware an einer Fahne, holt sich das zuständige Lager
   zuerst einen Handcart. Hat kein Lager einen, steht an der Fahne „too heavy, needs a Handcart“.
8. **Abriss:** Transportmittel mit mindestens halber Haltbarkeit kommen ins Lager zurück, wie Werkzeuge. Der Rest ist
   verloren.
9. **Inventar:** Transportmittel in Gebrauch zählen nicht zum Inventar, wie Werkzeuge in Gebäuden.

### Gänge bündeln (F-237)

Ein Träger eines Arbeitsgebäudes geht erst los, wenn eine dieser Bedingungen gilt (`nobUsual::IsWorthATrip`):

- **Die Ladung wird voll.** Es fehlt so viel, wie er mit dem liebsten Transportmittel des Gebäudes trägt, und so viel liegt
  auch in Reichweite. *Beispiel:* In die Mill passen 6 Grain, ein Träger mit Basket trägt 5: Er geht, wenn noch 1 da ist.
- **Der Vorrat reicht nicht mehr.** Mit dem, was im Haus liegt, arbeitet das Gebäude kürzer, als der Gang dauert
  (Entfernung × 40 GF + 200 GF Reserve). *Beispiel:* Der Weg ist 30 Knoten lang, der Gang dauert 1 400 GF, ein Arbeitsschritt
  900 GF: Er geht, sobald nur noch 1 Arbeitsschritt gedeckt ist, auch für eine halbe Ladung.
- **Ein Werkzeug wäre am Ende eines langen Gangs kaputt.** Anderer Ersatz und Wissensmedien kommen beim nächsten Gang mit.

Bis dahin hilft er im Haus (+ 25 % Tempo). Beim Losgehen nimmt er noch alles mit, was in die Ladung passt
(`nobUsual::FillTrip`). Der Facharbeiter geht weiter erst, wenn ihm etwas fehlt. Für Lagerträger gilt die Regel nicht: Ihre
Aufträge kommen von Baustellen und vollen Fahnen, die warten.

Damit eine volle Ladung nicht an der Inputverteilung scheitert, darf eine Ware so viele Stück im Voraus bekommen, wie eine
volle Ladung enthält (`civ::InputDistribution::GetCreditLimit`).

### Futter und Treibstoff

1. **Wer frisst was?** `fuel = { tags = "Grain", amount = 1, per = 600 }`: 1 Ware mit dem Tag `Grain` je 600 Knoten (bei
   Transportmitteln) oder je 600 Arbeitsschritten (bei Werkzeugen). Noch braucht kein Werkzeug Treibstoff, die Regel ist fertig.
2. **Vorrat im Arbeitsgebäude:** Hat ein Gebäude ein Transportmittel oder Werkzeug mit `fuel`, bekommt es dafür einen eigenen
   Vorrat mit mindestens 4 Plätzen je Futterart. Seine Leute holen das Futter wie einen Eingang. Alle Waren mit demselben Tag
   sind gleich gut, das Gebäude nimmt die nächste.
3. **Vorrat im Lager:** Ein Lager nimmt das Futter aus dem eigenen Bestand, 1 Ware auf einmal. Hat es keins, bringt ein
   Träger welches (`Haulage::SupplyFuel`).
4. **Losgehen nur mit genug Futter:** Eine Person nimmt den Esel nur mit, wenn sein Futter für den längsten möglichen Gang
   reicht (316 Knoten: dreimal 100 Knoten und zwei Umwege von 8 Knoten). Was er davon nicht braucht, kommt danach zurück in
   den Vorrat. So bleibt niemand unterwegs stehen.
5. **Ohne Futter** geht die Person zu Fuß oder nimmt ein anderes Transportmittel. Ein Werkzeug ohne Treibstoff wirkt nicht und
   nutzt sich nicht ab.
6. **Bestellt wird ein Esel nur, wenn es Futter gibt.** Hat kein Lager Getreide, will das Gebäude den Handcart.
7. **Verbrauch:** Futter zählt beim Einlagern in den Vorrat als verbraucht (`WareUse::Fuel`, „Futter und Treibstoff“). Wird das
   Gebäude abgerissen, ist es verloren.

Der Code rechnet das Futter in Millionsteln einer Ware (`civ::Fuel::WARE_PARTS`), aufgerundet.

### In Lua

`transport.lua`: `rttr:SetTransport{ capacity = 2, ... }`, `rttr:SetVolumes{ default = 1, tools = 0.6, { tags = "Wood",
volume = 2 }, ... }` (zuerst zählt `volume` an der Ware, dann der erste passende Eintrag, dann `tools`, sonst `default`) und
`rttr:AddTransportGear{ ware = "Basket", capacity = 1, durability = 2000 }`. Für Tiere dazu `animal = "Donkey"` (die Figur) und
`fuel = { tags = "Grain", amount = 1, per = 600 }` (Futter). Dasselbe `fuel` geht bei `rttr:AddTool` (`tools.lua`). `wares.lua`: `volume` und `walks` an
`rttr:AddWare` und `rttr:SetWare`. Welche Technologie ein Transportmittel freischaltet, steht am Produkt
(`technology = "handcarts"`, `workshops.lua`). `unlocks = { transport = ... }` in `techtree.lua` gibt es nicht mehr.

### Im Code

| Datei | Aufgabe |
|---|---|
| `civ/Content.*` | `GetVolume`, `IsWalking`, `GetTransportGear`, `IsEquipment` (Werkzeug oder Transportmittel) |
| `buildings/PorterCrew.*` | Transportmittel des Gebäudes mit Resthaltbarkeit (`GearItem`), bestellte, `GetNumMissingGear`; `FuelStore`: der Vorrat an Futter und Treibstoff |
| `figures/nofPorter.*` | `CanTake`: Passt eine Ware noch in die Ladung? `gear_`: das Transportmittel in der Hand; Abnutzung in `Walked`, Rückgabe in `TripDone` |
| `civ/Haulage.*` | `getUsefulGear`, `SupplyGear` (Lager), schwere Waren in `Order` und `AssignJobs`, `GetMissingGearFor` (Grund an der Fahne) |
| `buildings/nobUsual.*` | `OrderGear`, `CheckIfGearIsMissing`; Gänge bündeln: `IsWorthATrip`, `FillTrip`; Futter: `GetFuelNeeds`, `OrderFuel`, `GetReadyToolSlots` |
| `EconomySnapshot`, `WareDistribution`, `WareValues` | Fehlende Transportmittel sind Bedarf wie Werkzeuge |

Spielstände haben die Version 54, ältere lassen sich nicht laden.

**KI (`EconomyPlanner::PlanTransport`):** Arbeiten mindestens 45 Lagerträger und ist mindestens die Hälfte ihrer Stellen
besetzt, plant sie fehlende Transportmittel für die nächsten 30 Minuten und Ersatz für den Verschleiß. Gesperrte erforscht
sie. Vorher sind Holz und Bauplätze in neuen Gebäuden mehr wert (gemessen, siehe unten). Von den Transportmitteln, die sie
herstellen kann, plant sie das mit den kleinsten Kosten je Volumen und Knoten, das Futter eingerechnet
(`GetGearCostPerNode`). Futter plant sie nach dem Verbrauch der letzten 10 Minuten. Der Bericht nennt je Spieler die
Gänge seit Beginn, die Waren je Gang, den Anteil mit Transportmittel und die Zahl je Art.

**Oberfläche:** Arbeitsgebäude: „Transport gear 1/2“, darunter je Stück eine Zeile mit Balken, bestellte und fehlende. Lager:
„Transport gear 5/12: 2 Basket, 3 Handcart“, bei Tieren ohne Futter dazu „(1 without feed or fuel)“. Futter im Arbeitsgebäude:
„Grain 1/4 feed or fuel“. Nachschlagefenster (Taste G): bei jeder Ware Volumen und Stück je Gang, bei jedem Gebäude die
nützlichen Transportmittel, beim Donkey „Uses 1 Grain per 600 nodes“, bei jedem Getreide „Feed or fuel for: Donkey“.

### Gemessen (4 Karten 512 × 512, je 4 KI, 3 Stunden, Mittel je KI, 2026-12-26)

„Vorher“ ist `354d81f`: jeder trägt 1 Stück, nach der Technologie `carrying_frames` 2 Stück, auch 2 Stämme. „Schritt A“ ist
`2d83090`: Volumen, Basket, CarryingFrame und Handcart. „Jetzt“ sind dazu gebündelte Gänge (F-237), Futter und Esel.

| | vorher | nur Volumen, ohne Transportmittel | Schritt A | jetzt |
|---|---|---|---|---|
| Land nach 1 / 2 / 3 Stunden | 4 581 / 11 440 / 20 930 | 4 695 / 10 533 / 17 812 | 4 666 / 10 443 / 18 412 | 4 464 / 10 736 / 19 792 |
| Gebäude ohne Militär nach 1 / 2 / 3 Stunden | 53 / 140 / 200 | 53 / 116 / 176 | 52 / 131 / 204 | 54 / 144 / 221 |
| Waren je Gang: Lagerträger | – | 1,45 | 1,63 | 1,65 |
| Waren je Gang: Träger in Gebäuden | – | – | 1,50 | 1,77 |
| Gänge mit Transportmittel: Träger in Gebäuden | – | – | 10 % | 17 % |

- **Das Volumen bremst, nicht die Transportmittel.** Nach 3 Stunden hatte die KI mit Schritt A 12 % weniger Land als vorher.
  Ohne Transportmittel war es genauso. Grund: Ein Stamm oder ein Stein füllt jetzt einen ganzen Gang, vorher trug jeder zwei.
- **Gebündelte Gänge:** Träger in Gebäuden tragen je Gang 18 % mehr. Die KI hat nach 3 Stunden 8 % mehr Gebäude und 7 % mehr
  Land als mit Schritt A. Das Land schwankt zwischen den Karten um bis zu 20 %, der Vorsprung beim Land ist also nicht
  gesichert.
- **Verbrauch je KI in 3 Stunden:** 28 Basket, 87 CarryingFrame, 198 Handcart.
- **Esel sind selten:** Von 16 KI bauten 2 eine DonkeyFarm, eine davon nutzte am Ende 19 Donkey. In zwei Versuchspartien
  mit Wildeseln in allen Gebieten nutzten 6 von 8 KI Esel (9 bis 64 Stück). Sie fraßen je KI höchstens 1,4 Getreide in
  der Minute.
- **Zu früh lohnt es sich nicht:** Plante die KI Transportmittel, sobald die Hälfte der Stellen besetzt war (Minute 7), hatte
  sie nach 1 Stunde 13 % weniger Land. Deshalb die Grenze von 45 Lagerträgern.

## Bevölkerung: Wohnhäuser und Bedürfnisse (T18, Schritt 1 „Ära 0“ umgesetzt, Stand 2026-12-26)

Jeder Siedler wohnt in einem Gebäude mit Betten, isst, trinkt und heizt. Wie gut das klappt, bestimmt, wie schnell er
arbeitet, ob neue Siedler kommen und ob jemand stirbt. Das vollständige Konzept mit den späteren Schritten (weitere
Bedürfnisse, Stände der Kulturen, Staats- und Wirtschaftsformen, Märkte) steht im Projekt unter
`claude/konzept-2026-12-24-wohnhaeuser-maerkte-beduerfnisse.md`. Die Regeln gelten nur im Zivilisationsmodus mit
`rttr:SetPopulation` (`civ::usesPopulation`), sonst leben Siedler wie im Original in den Lagern. Werte:
`data/RTTR/gamedata/civ/population.lua`. Tests: `CivPopulationSuite` (`testCivPopulation.cpp`).

Begriffe: *Siedler* = jede Person außer Soldaten. *Behausung* = Gebäude mit Betten: Hauptquartier, Wohnhaus (Hut),
Arbeitsgebäude mit Betten. *Haushalt* = alle Bewohner einer Behausung. *Stand* = gesellschaftliche Gruppe, im Spiel
„Estate“. *Bedürfnis* = etwas, das ein Haushalt regelmäßig braucht. *Erfüllung* = gedeckt ÷ gebraucht in den letzten
10 Minuten. *Abholer* = Figur, die für ihren Haushalt Waren oder Wasser holt. *Pause* = Zeit, in der ein Arbeiter nach Hause
geht, sich ausruht und etwas für den Haushalt holt.

### Entscheidungen

| Datum      | Entscheidung |
|------------|--------------|
| 2026-12-24 | **Freie Siedler warten nicht mehr im Lager,** Lager stellen keine Gehilfen mehr her. **Soldaten gibt es nur so viele wie Soldatenplätze.** Ist ein Haus überbelegt, sinkt die Zufriedenheit. |
| 2026-12-25 | **Das Haus bestimmt den Stand, der Stand Bedürfnisse, erlaubte Berufe und Anteil bei der Verteilung.** Bedürfnisse haben Gewichte. Neue Siedler kommen ab 90 % Nahrung. Das erste Haus braucht Nahrung, Wasser und Feuer, Flüsse und Seen zählen als Wasser. |
| 2026-12-25 | **In Ära 0 sind alle gleich** und dürfen jeden Beruf ausüben (F-228 „Berufe in Ära 0“). |
| 2026-12-26 | **Jedes Bedürfnis wirkt anders:** Nahrung lässt die Bevölkerung wachsen. Wer zu lange nichts isst oder trinkt oder in der Kälte keine Wärme hat, stirbt. Hygiene mit Krankheiten kommt später, Luxus bringt später extra viel Zufriedenheit. Die ältere Regel „Hunger tötet nicht“ entfällt. |
| 2026-12-27 | **Kurven und Effekte** (T94): Bedürfnisse nennen Effekte, Effekte sagen nur, was sie machen. Wie viel eine Ware bringt und wie viele Plätze sie füllt, steht an der Ware in `wares.lua`. |
| 2026-12-30 | **Wachstum ist ein Faktor,** die Faktoren aller Bedürfnisse werden malgenommen: „Bei Nahrung mit Faktor 1.2 und Wärme 0.5 wäre dann halt Wachstum auf 0.6. Über 1 heißt Wachstum und unter 1 heißt Tote.“ (F-253 „Mehrere Bedürfnisse zugleich“) |
| 2026-12-30 | **„Kein Wohnraum“ und „Arbeitslose“ bremsen nur das Wachstum** um je höchstens 20 %, beide zählen immer: 1,25 → 1,2 → 1,16 (F-265). **Luxus** bringt nur Zufriedenheit dazu (F-248). |
| 2026-12-30 | **Pendeln** (T107): Nach 10 Minuten Arbeit beendet jeder seinen Arbeitsschritt, geht sichtbar auf der Straße nach Hause, ruht 1 Minute, holt, was dem Haus fehlt, und geht zurück. Seine Arbeit steht so lange still. Hat das Haus alles, ruht er nur. Wohnt dort jemand ohne Arbeit, holt der. Auch Bauarbeiter und Träger pendeln. |
| 2026-12-30 | **Soldaten** wohnen in den Militärgebäuden, haben auch Bedürfnisse, dürfen ihr Gebäude nicht verlassen und müssen von anderen Siedlern versorgt werden. |
| 2026-12-30 | **Jeder Soldat braucht so viel wie ein Siedler, egal wo er ist.** Unterwegs isst er aus dem Vorrat des Gebäudes, zu dem er gehört. Im Hauptquartier sterben Soldaten zuerst, „weil man Siedler für Nahrungsproduktion braucht“ (ersetzt am 2027-01-01, siehe unten). Auch der letzte Soldat eines Gebäudes kann sterben: Es steht leer, das Land bleibt, neue rücken nach, ein Feind kann es ohne Kampf einnehmen. |
| 2026-12-30 | **Betten nach Laufwegen:** Alle 10 Minuten bekommt jeder das Bett, mit dem alle zusammen am wenigsten laufen, auch durch Tauschen, bei jedem Spieler zu einer anderen Zeit. Wer umzieht, geht nach seiner nächsten Pause in das neue Haus. Nie in ein Haus ohne Straße. |
| 2026-12-30 | **Reichweiten:** Lagerträger gehen mindestens 200 Knoten weit, „Lager sind ja dafür konzipiert regional fehlende Waren zu holen“. Haushalte gehen weniger als 80 Knoten weit. |
| 2026-12-30 | **Waren an Fahnen:** Bewohner holen Waren, die niemandem gehören, direkt von der Fahne (F-269 „Volles Lager“). **Werkzeug** holt man zu Fuß aus dem Lager und bringt es dorthin zurück. |
| 2027-01-01 | **Wer zuerst stirbt** (F-295): „Soldaten sollen doch nicht mehr vor Siedlern sterben. Also erst Arbeitslose, dann Soldaten und dann der Rest.“ |
| 2026-12-26 | **Waren für mehrere Bedürfnisse** (Frage des Nutzers zu Feuerholz und Wintermantel, Lösung von Claude): 1 Stück zählt für alle seine Bedürfnisse zugleich, je Bedürfnis mit einer eigenen Menge (`gives`). |

### Regeln

Gerechnet wird je Behausung alle 5 Sekunden (100 GF).

1. **Betten:** Hauptquartier so viele wie Siedler zu Beginn (30, 40, 50 oder 70 nach den Startwaren), Hut 8,
   Arbeitsgebäude klein 2, mittel 4, groß 6. Ohne Betten: Copperworks, PitchBoiler, BitumenProducer, AsphaltDrawer,
   Composter (Hitze, Rauch, Gestank), Quarry, OreCollector, DiggingPit (verschwinden mit ihrem Vorkommen) und die Gebäude
   späterer Zeitalter. Wer in einem Gebäude mit Betten arbeitet, zieht dort ein, solange eins frei ist.
2. **Arbeit:** Ein Gebäude ruft den nächsten freien Siedler, der den Beruf schon hat, sonst den nächsten ohne Beruf. Gibt es
   keinen von beiden, gibt jemand einen anderen Beruf auf, der gerade nichts zu tun hat (3 Bauarbeiter und 1 Planierer
   bleiben, was sie sind). Wer seine Arbeit verliert, geht nach Hause.
   **Werkzeug:** Braucht der Beruf eins (Bauarbeiter, Planierer, Geologe, Späher), geht der Siedler zuerst in das nächste
   Lager, das es hat, und dann zur Arbeit. Wer einen Beruf aufgibt oder aus einem zerstörten Gebäude Werkzeug rettet, bringt
   es auf seinem Weg in das nächste Lager (`noFigure::GetStoreOnTheWay`). Das Werkzeug ist schon beim Losgehen für ihn
   reserviert. *Beispiel:* Eine neue Baustelle liegt 4 Knoten links vom Haus, der Hammer im Hauptquartier 10 Knoten rechts:
   Er geht erst 10 Knoten nach rechts, dann 14 nach links.
3. **Bedürfnisse** (je Siedler in 10 Minuten, Startwerte):

   | Bedürfnis | Womit | Menge | Gewicht | Besonderheit |
   |---|---|---|---|---|
   | Food | Tag `Food`: Bread, Cheese, Fish und Meat füllen den Platz ganz, Meal zählt 1,5-mal, rohe Früchte füllen ihn halb bis ganz (Werte des Nutzers, 2026-12-31) | 0,3 | 3 | bringt neue Siedler |
   | Water | Water oder Trinken am Ufer | 0,25 | 2 | von 10 Eimern kommen 9 leer zurück. In heißen und trockenen Gebieten bis dreimal so viel |
   | Warmth | Tag `Warmth`: Firewood, 13 Felle (1 Fell bringt 5) | 0,1 | 1 | bei Temperatur 0 dreimal, ab 80 ein Viertel so viel. Bei Temperatur 0 zwei Plätze, ab 17 einer, dazwischen anteilig |

   **Plätze:** Jede Ware füllt nur ihre eigenen Plätze (`slots` in `wares.lua`), egal wie viel davon da ist. Der Bedarf verteilt
   sich gleichmäßig auf die nötigen Plätze. *Beispiele, 8 Bewohner mit 2,4 Einheiten Nahrung in 10 Minuten:* nur Hazelnut
   (`gives` und `slots` 0,5): 2,4 Hazelnut, Erfüllung 50 %. Hazelnut und Pecan: je 2,4, Erfüllung 100 %. Nur Bread: 2,4, Erfüllung
   100 %. Der Haushalt nimmt die Auswahl mit den wenigsten überzähligen Plätzen (`chooseSlotWares`) und holt keine Ware, die
   ihm keinen weiteren Platz füllt.
4. **Zufriedenheit** = Durchschnitt der Erfüllungen nach Gewicht, bei Überbelegung × Betten ÷ Bewohner, minus die Punkte
   für Arbeitslose (siehe unten), plus Zuschläge anderer Effekte (Luxus).
   *Beispiel:* Nahrung 100 %, Wasser 50 %, Wärme 100 %: (3 × 100 + 2 × 50 + 1 × 100) ÷ 6 = 83 %.
   **Arbeitslose** (Nutzer 2026-12-27, Effekt `discontent` in `population.lua`): Es zählt der Anteil der Siedler ohne Arbeit im
   ganzen Land, Mittel der letzten 10 Minuten. Bis 5 % stört es niemanden, jedes Prozent darüber kostet jede Behausung 0,47
   Prozentpunkte (Kurve `unemployed = { [5] = 0, [100] = -0.45 }`). *Beispiel:* 40 % ohne Arbeit sind 35 zu viel: 17 Punkte weniger, aus 83 % werden 66 %. Die Minuten vor
   dem Spiel zählen mit 0 %, sonst wären zu Beginn alle unzufrieden, bevor es Arbeit gibt.
5. **Arbeitstempo** = 75 % + Zufriedenheit × 50, im Beispiel 117 %. Es wird mit dem Tempo der Werkzeuge malgenommen.
   Träger tragen immer gleich schnell.
6. **Neue Siedler und Tote:** Jede Behausung hat einen Faktor: Aus N Bewohnern werden in 10 Minuten N × Faktor. Über 1 kommen neue
   Siedler, unter 1 sterben welche. *Beispiel:* 8 Bewohner, Faktor 1,25: 2 neue. Faktor 0,6: 3 Tote. Die Faktoren aller
   Bedürfnisse werden malgenommen:

   | Erfüllung | 0 % | 25 % | 50 % | 75 % | 100 % |
   |---|---|---|---|---|---|
   | Food | 0,75 | 0,875 | 1 | 1,125 | 1,25 |
   | Water | 0,5 | 0,75 | 1 | 1 | 1 |
   | Warmth bei Temperatur 0 | 0,75 | 0,875 | 1 | 1 | 1 |
   | Warmth bei Temperatur 16,5 | 0,875 | 0,94 | 1 | 1 | 1 |
   | Warmth ab Temperatur 33 | 1 | 1 | 1 | 1 | 1 |

   *Beispiel:* Nahrung 1,2 und Wärme 0,5 ergeben 0,6. Danach bremsen „Unemployment“ (Siedler ohne Arbeit in Prozent aller
   Siedler) und „No housing“ (Siedler ohne Bett in Prozent) den Teil über 1, je um höchstens 20 %: 1,25 → 1,2 → 1,16. Sie
   töten nie. Jede Behausung spart die Bruchteile in einem Zähler an (`Dwelling::change`).
   Ist das Haus voll, zieht der neue Siedler in das nächste freie Bett. Ist nirgends eins frei, bleibt er.
7. **Wer stirbt** (`KillOne`, Nutzer 2027-01-01): zuerst Siedler ohne Arbeit, dann Soldaten (nur im Hauptquartier essen sie mit den
   Siedlern), dann Träger, zuletzt Facharbeiter. Die Erfüllung zählt die letzten 10 Minuten und
   sinkt deshalb nach dem Ende des Vorrats langsam: Nach 5 Minuten liegt sie bei 50 %, dann erst sinkt der Faktor unter 1. Die
   Meldung nennt das Bedürfnis mit dem kleinsten Faktor, höchstens alle 5 Minuten („3 settlers died of hunger.“).
8. **Pause und Holen** (T107, `nofVillager`):
   1. **Wann:** Nach 10 Minuten Arbeit (`workMinutes`) beendet jeder, was er gerade tut: der Facharbeiter seinen Arbeitsschritt,
      der Träger seinen Gang, der Bauarbeiter das Material in seiner Hand. Wer gerade wartet, geht sofort. Führt keine Straße
      nach Hause, versucht er es nach 1 Minute wieder.
   2. **Was:** Er geht auf der Straße nach Hause, ruht 60 Sekunden (`restTime`), geht höchstens 4-mal (`maxErrands`) für den
      Haushalt los und dann zurück. Wer an seinem Arbeitsplatz wohnt, spart nur den Weg. *Beispiel:* Haus 15 Knoten entfernt,
      ein Gang zum Lager 10 Knoten daneben: 15 + 60 + 20 + 15 Sekunden = 1:50 Minuten.
   3. **Wer holt:** Bewohner ohne Arbeit, höchstens die Hälfte von ihnen zugleich, damit jemand da ist, wenn es Arbeit gibt.
      Hat das Haus keinen, holt, wer gerade Pause macht. Er hilft auch, wenn der Vorrat mit allem, was unterwegs ist, keine 5
      Minuten mehr reicht. *Beispiel:* Im Hauptquartier wohnen 68 mit und 2 ohne Arbeit: Die 2 können nicht für 70 Wasser
      holen. In Testpartien war Water dort deshalb nur zu 20 bis 30 % erfüllt. Ein Abholer kommt nie zu den Siedlern dazu: Er *ist* einer von ihnen.
   4. **Woher:** das über die Straßen nächste Lager oder die nächste Fahne mit einer passenden Ware ohne Besitzer, höchstens 40
      Knoten weit (`fetchDistance`). Jeder trägt so viel wie sonst auch (2 Volumen). Die Waren sind beim Losgehen reserviert, an
      der Fahne mit `Ware::IsForHome`. Hin und zurück nur auf Straßen (Nutzer, 2026-12-29). Ändert sich das Straßennetz, sucht er
      an der nächsten Fahne einen neuen Weg. Kommt er nicht mehr zu den Waren, bleiben sie dort, und er kehrt um. Reißt jemand
      die Straße unter ihm ab, geht er querfeldein. Die leeren Eimer gibt er im Lager ab.
   5. **Wie viel:** Ein Haushalt holt nach, sobald sein Vorrat nur noch 15 Minuten reicht (`homeMinutes`), länger als eine
      Arbeitszeit. *Beispiel:* 8 Bewohner brauchen 3,6 Nahrung in 15 Minuten. Ein neues Haus beginnt mit 1 Einheit je
      Bedürfnis.
   6. **Hauptquartier:** Seine Bewohner nehmen ihre Waren direkt aus dem Lager. Liegt dort nichts mehr, gehen auch sie los.
   7. **Liegt das Passende nur weiter weg,** bestellt das Lager in der Nähe des Hauses es bei einem anderen, höchstens so
      viel, wie dem Haushalt für 15 Minuten fehlt (`GetMissingStock`), und Lagerträger bringen es (Regel 10 im Abschnitt „Transport“).
      Was dort für andere liegen bleibt (8.), schickt kein Lager weg.
   8. **Wer bei Mangel zuerst bekommt** (`Population::Rank`, F-295, Nutzer 2027-01-01): Jeder Haushalt und jedes Gebäude mit
      Soldaten hat einen Platz in einer Reihe, für Nahrung, Wasser und Wärme je einen.
      1. *Zuerst alle, bei denen sonst bald jemand stirbt:* Das Bedürfnis war in den letzten 10 Minuten zu weniger als 60 % erfüllt
         (unter 50 % sterben Leute), und der Vorrat reicht keine 10 Minuten. Unter ihnen zählt, wen es träfe (Regel 7): zuerst Häuser, in denen
         alle arbeiten, dann Soldaten, zuletzt Häuser mit Arbeitslosen. Das ist die Reihenfolge des Sterbens umgekehrt.
      2. *Danach, wer schlechter versorgt ist.* Versorgung = Mittel aus der Erfüllung der letzten 10 Minuten und dem, was Vorrat und
         Waren unterwegs für die nächsten 10 Minuten hergeben. *Beispiel:* zuletzt 80 %, der Vorrat reicht noch 5 Minuten (50 %): 65 %.
      3. *Was jemandem für 10 Minuten fehlt, bleibt für ihn liegen* (`UpdateClaims`, `IsKeptForOthers`), im nächsten Lager und an
         den Fahnen, für die dieses Lager zuständig ist. Wer weiter hinten in der Reihe steht, nimmt nur, was darüber hinaus da ist.
         *Beispiel:* In Haus A arbeiten alle, Versorgung 30 %, 2 Nahrung fehlen. In Haus B wohnen Arbeitslose, 60 %. Im Lager
         liegen 2 Bread: B lässt sie liegen, bis jemand aus A Pause hat. Ein drittes Bread dürfte B nehmen.
      - *Warum:* Wo alle arbeiten, holt nur jemand etwas, der gerade Pause hat. Arbeitslose gehen sofort, direkt zu den Fahnen der
        Fisheries und Hunter. Bis dahin ließ nur etwas liegen, wer selbst mindestens 75 % hatte. Reichte die Nahrung nicht ganz, war immer
        ein Haus mit Arbeitslosen darunter und nahm es. Gemessen in 3 Testpartien: 64 von 108 Verhungerten nach der ersten Stunde wohnten
        in Häusern, in denen alle arbeiteten, bei bis zu 0 % Nahrung, während sie im Mittel aller Häuser zu 64 bis 97 % erfüllt war. Mit
        den neuen Regeln waren es 5 von 18. In denselben 3 Partien (512 × 512, je 4 KI, 3 Stunden) verhungerten 259 Siedler und Soldaten
        vor T119 und T120 (`9b66bc9`), 121 danach (`dfccef2`) und 32 mit dieser Regel.
      - **Nicht mehr als die anderen** (`Population::HasMoreThanOthers`): Ein Haushalt holt außerdem nichts, wenn das Bedürfnis bei
        ihm um mehr als 20 Prozentpunkte besser erfüllt ist als im Mittel. *Beispiel:* Im Mittel 60 %: Über 80 % lässt er das Brot
        liegen. Wer unter 10 % hat, zählt im Mittel nicht mit.
      - **Satte sparen für Verhungernde weitab** (`missingForDying_`): Stirbt irgendwo sonst bald jemand und liegt in allen Lagern zusammen
        nicht genug dafür, holt niemand mehr etwas, bei dem das Bedürfnis zu mehr als 75 % erfüllt ist. Was so übrig bleibt, sammeln
        Lagerträger zuerst ein und bringen es dorthin. *Warum:* In einer Testpartie war die Nahrung im Mittel zu 88 % erfüllt, alle
        anderen aßen sich satt, und in einer Siedlung weitab verhungerten 30 Siedler. Für Häuser, zu denen kein Weg führt, spart niemand.
        Ersetzt die Regel vom 2026-12-31, die nur für Soldaten galt. Test: `TheWellSuppliedSaveForStarvingHousesFarAway`.
      - **Lagerträger** bringen und holen zuerst, was für Leute gebraucht wird, bei denen sonst bald jemand stirbt (Abschnitt
        „Transport“, Regel 8).
      - **Im Voraus:** Der Anteil aller Haushalte an einer Ware steht fest (Abschnitt „Verteilung“, `InputDistribution::TakeForHousehold`). Ist er
        gerade aufgebraucht, darf ein Haushalt trotzdem noch nehmen, wenn dort sonst bald jemand stirbt, höchstens so viel wie eine fast
        leere Werkstatt im Voraus bekommt (die Menge von 1 Minute, mindestens 1 Stück). Die anderen Haushalte bekommen danach entsprechend
        weniger, den Werkstätten fehlt nichts. *Warum:* In einer Testpartie lagen im Hauptquartier 4 Nahrung, und seine 69 Siedler
        verhungerten daneben, weil besser versorgte Häuser anderswo den Anteil schon verbraucht hatten.
      - Tests: `HousesInNeedGetTheirShare`, `ScarceFoodGoesToWorkersThenSoldiersThenTheUnemployed`, `TheUnemployedStarveFirstThenSoldiers`,
        `WaresForTheDyingAreCollectedFirst`.
   9. **Was es kostet:** Das Gebäude steht in der Pause still. Die Zeit zählt nicht zur Produktivität und steht im Fenster des
      Gebäudes als „At home 14%“. Prognose und KI rechnen damit, dass jeder 83 % der Zeit arbeitet
      (`PopulationRules::GetWorkShare`: 10 Minuten Arbeit, 1 Minute Ruhe, 1 Minute Wege).
   10. **Zerstört:** Brennt der Arbeitsplatz, während er zu Hause ist, bleibt er dort. Ist er unterwegs, irrt er von dort umher und
       geht nach Hause. Brennt das Haus, geht er zurück an die Arbeit und bekommt ein neues Zuhause.
9. **Trinken:** Steht kein Eimer bereit oder ist der Weg zum Ufer schneller, läuft er querfeldein zum nächsten Fluss oder
   See (dorthin führt keine Straße), trinkt 5 Sekunden und bringt 1 Portion (0,25). Ein Eimer Water sind 4 Portionen. Meerwasser zählt nicht.
10. **Eigene Ware zuerst:** Wohnt jemand in dem Gebäude, das eine passende Ware herstellt, behält er sie, sobald er sonst
    nachholen müsste. *Beispiel:* Reicht der Vorrat der Fishery nur noch 15 Minuten, kommt ihr nächster Fisch nicht an die
    Fahne.
11. **Haus zerstört:** Wer zu Hause war, flieht. Alle anderen bekommen sofort ein neues Zuhause.
12. **Soldatenplätze** = Soldaten im Hauptquartier zu Beginn + Höchstzahl jedes besetzten Militärgebäudes. Ein Rekrut ist
    ein freier Siedler, der in das Lager mit den Waffen läuft.
    *Beispiel:* 46 Soldaten im Hauptquartier, 2 ziehen in eine neue Barracks: 48 Plätze, 46 Soldaten, 2 neue sind möglich.
13. **Soldaten** (`Population::GetGarrisons`) haben die Bedürfnisse des Standes `soldiers`, egal wo sie sind, und brauchen
    genauso viel wie ein Siedler (`soldierShare = 1`, Nutzer 2026-12-30). Lagerträger bringen ihnen die Waren. Hat kein
    Lager Water, bringt ihnen ein Siedler auf einem Gang 1 Einheit vom Ufer (`bring`): vom Haus zum Ufer und zurück, dann auf der
    Straße zu ihnen. Sie vermehren sich nicht.
    - **Aus welchem Vorrat:** aus dem des Militärgebäudes oder Lagers, zu dem er gehört (`Dwelling::GetNumSoldiers`). Es zählen
      alle im Gebäude, auf dem Weg dorthin, in der Reserve, im Angriff und bei der Verteidigung. *Beispiel:* 2 Soldaten sind zu
      einer neuen Barracks unterwegs: Sie zählen schon dort, und Lagerträger bringen die ersten Waren.
    - **Hauptquartier:** Seine Soldaten gehören zum Haushalt des Hauptquartiers und essen mit den Bewohnern aus seinem Lager.
    - **Andere Lager mit Soldaten** (Storehouse, Hafen; T120, Nutzer 2026-12-31): Sie essen zuerst aus dessen Waren. Was fehlt,
      bestellt das Lager wie ein Militärgebäude (`SupplyGarrison`): bis zu 6 Stück je Bedürfnis auf einmal, aus anderen Lagern und von
      den Fahnen. Das erste Stück, das ankommt, gehört den Soldaten (`IsWareForGarrison`) und kommt nicht in den Bestand, aus dem
      Werkstätten bestellen. *Warum:* Vorher holte ein Lager höchstens 1 Stück je Minute und nur aus anderen Lagern. Ist Water knapp,
      liegt dort nie welches, denn jeder Eimer geht vom Well direkt zu einem Haus. Sammelte die KI 60 Soldaten in einem Lager,
      verdursteten sie, während die Militärgebäude daneben genug hatten.
    - **Lagerträger bringen es zuerst:** Diese Waren sind Lieferungen wie zu einem Militärgebäude (`Haulage::FindJobs`), und Waren für
      Soldaten in Not kommen vor allen anderen Lieferungen (`IsForSoldiersInNeed`). *Warum:* Der Weg von Lager zu Lager ist sonst der
      letzte aller Aufträge. In einer Testpartie waren die Lagerträger im Rückstand: 12 bestellte Water warteten über 10 Minuten, und
      23 Soldaten verdursteten.
    - **Bei Mangel** stehen sie in derselben Reihe wie alle Häuser (Regel 8.8): nach den Häusern, in denen alle arbeiten, vor denen mit
      Arbeitslosen. Unter 75 % bestellen sie bei jeder Rechnung statt einmal je Minute. Die Regel vom 2026-12-31, dass alle Häuser ab
      75 % auf Soldaten in Not warten, gibt es nicht mehr (F-295).
    - **Wasser vom Ufer:** Fehlt Water, schickt das nächste Haus am Wasser je Minute so viele Siedler ohne Arbeit, wie Eimer fehlen,
      höchstens 6 (vorher 1).
    - Test: `SoldiersInAWarehouseDrinkWaterFromTheFlags`.
    - **Tod:** Unter Faktor 1 stirbt der Soldat mit dem niedrigsten Rang, in einem Lager auch aus der Reserve. Im
      Hauptquartier gilt Regel 7. Wer unterwegs ist, stirbt erst, wenn er im Gebäude ist.
    - **Leeres Militärgebäude:** Auch der letzte Soldat kann sterben. Das Land bleibt, `RegulateTroops` ruft neue Soldaten, und ein
      Feind nimmt es ohne Kampf ein. Ein Hauptquartier ohne Soldaten zerstört der Feind wie im Original.
    - *Beispiel:* Mit vielen Startwaren sind es 92 Soldaten und 70 Siedler. Sie brauchen in 10 Minuten 49 Nahrung, zu Beginn sind
      26 da.
14. **Betten** (`Population::ImproveBeds`): alle 10 Minuten, Spieler 1 von 4 nach 2:30 Minuten, Spieler 2 nach 5 und so weiter.
    Gezählt wird der Weg über die Straßen vom Haus zum Arbeitsplatz. Ein Arbeiter zieht in ein freies Bett, tauscht mit einem
    anderen oder mit einem Siedler ohne Arbeit (der einmal hinüberläuft, deshalb erst ab 6 Knoten Ersparnis), immer die Lösung,
    die am meisten spart, bis sich nichts mehr verbessert (höchstens 5 Runden). Der Facharbeiter eines Gebäudes mit Betten behält
    dort sein Bett. *Beispiel:* A wohnt links und arbeitet rechts, B umgekehrt, beide Häuser sind voll: Sie tauschen.

### Kurven und Effekte (T94, umgesetzt 2026-12-30)

Alles ist in `population.lua` einstellbar und dort erklärt. Konzept: `claude/konzept-2026-12-27-kurven-beduerfnisse-effekte.md`.

- **Kurve** (`gameData/Curve.*`): `{ [20] = 0, [70] = 1, [100] = 0.5 }`, links der Messwert, rechts das Ergebnis, dazwischen
  linear, außerhalb der Wert des Randpunkts. Eine Zahl gilt überall. Gerechnet wird in ganzen Tausendsteln, damit alle Rechner im
  Mehrspieler dasselbe Ergebnis haben.
- **Messwerte:** `fulfilment` (Erfüllung dieses Bedürfnisses), `temperature`, `humidity`, `height`, `satisfaction`, `crowding`
  (Bewohner ÷ Betten), `unemployed`, `homeless`. Karten ohne Klima rechnen mit 50, 50 und 0.
- **Effekt** (`rttr:AddEffect`, `gameData/EffectDesc.*`): sagt nur, was er macht. Arten: `population` (Faktor für die
  Bewohner), `consumption` (Faktor für den Verbrauch), `slots` (nötige Plätze), `satisfaction` (Zuschlag, mal `bonus`
  Prozentpunkte), `workSpeed` (Faktor), `growthBrake` (Faktor nur für das Wachstum über 1).
- **Wer ihn nutzt, nennt die Kurven:** ein Bedürfnis (`effects` in `rttr:AddNeed`) oder alle Behausungen (`effects` in
  `rttr:SetPopulation`). Mehrere Kurven werden malgenommen. `strength` sagt, wie stark er zählt: 1 + (Faktor − 1) × Stärke.
  *Beispiel Wärme:* ganz ohne 0,5, bei Temperatur 16,5 Stärke 0,5, also 0,75.
- **Luxus** (F-248): Bedürfnis mit `weight = 0` und einem Effekt `satisfaction`. Es bringt Zufriedenheit dazu, sein Fehlen kostet
  nichts.
- **Neues Bedürfnis:** ein Tag an den Waren, ein `rttr:AddNeed`, sein Name im Stand. Unbekannte Namen, Messwerte und Tags sowie
  die Felder von früher (`growthFrom`, `cold`, `deadly`, `growth`, `dying`, `minSpeed`, `maxSpeed`, `unemployment`) sind
  Ladefehler, die die neue Schreibweise nennen.

### Eine Ware für mehrere Bedürfnisse

Dieselbe Ware darf bei mehreren Bedürfnissen stehen, jedes Mal mit einer eigenen Menge. 1 Stück füllt dann alle diese
Vorräte zugleich. *Beispiel für später:*

```lua
rttr:AddWare{ name = "WinterCoat", kind = { { "Clothing", gives = 1 }, { "Warmth", gives = 3 } }, ... }
rttr:AddNeed{ name = "Clothing", wares = { "Clothing" }, ... }
rttr:AddNeed{ name = "Warmth",   wares = { "Warmth" }, ... }
```

Ein Wintermantel bringt 1 Kleidung und 3 Wärme. In warmen Gebieten braucht niemand so viel Wärme, dort ist er kaum mehr wert als
jede andere Kleidung.

### Verteilung

- **Inputverteilung:** Alle Haushalte eines Standes sind je Bedürfnis ein Abnehmer, im Fenster „Input distribution“ heißen
  sie „Settlers at home“. Der Wert eines Stücks ist die Arbeitszeit, die es einbringt: Volle Zufriedenheit bringt 50
  Prozentpunkte Arbeitstempo, also 5 Minuten in 10 Minuten. Nahrung mit Gewicht 3 von 6 und 0,3 Stück je Siedler ist
  damit 5 × 3 ÷ 6 ÷ 0,3 = 8,3 Minuten je Stück wert, Wasser 6,7 und Wärme 8,3. Das gilt mal `share` des Standes, und
  mal `urgency` = 3 wie bei Baustellen: Bei Mangel kommen Haushalte vor den Werkstätten.
  **Jede Ware ist ein eigener Abnehmer,** weil sie nur ihre Plätze füllt: Fish mit 0,5 Plätzen bekommt höchstens die Hälfte des
  Bedarfs an Nahrung, alle zusammen höchstens den ganzen.
- **Gesamtverteilung und Prognose:** Der Bedarf der Haushalte zählt mit, sonst gälte Nahrung als Überschuss und Höfe
  hielten an, während Siedler hungern. Was die Bewohner in ihrer freien Zeit am Ufer trinken können, zählt nicht als Bedarf an Water. Mindestens
  zählt aber, was dort in den letzten 10 Minuten gefehlt hat. *Beispiel:* Ein Haus braucht 2 Water in 10 Minuten, der See ist
  nah, aber die Bewohner tragen fast nur Nahrung. Water ist zu 80 % erfüllt: 0,4 Water sollen Brunnen liefern
  (`Population::GetDemand`).
  Gibt es von einer Ware mehr, als ihre Plätze brauchen, ist nur sie Überschuss. *Beispiel:* 40 Nahrung nötig, 200 Meat da, Meat
  füllt den halben Platz: Der Bedarf sind 20 Einheiten Meat und 20 Einheiten einer anderen Nahrung, die Fisheries arbeiten
  weiter (`EconomyForecast::AddHouseholds`). Eine Ware der Haushalte wird erst angehalten, wenn von ihr selbst genug für ihre
  Plätze daliegt oder die Waren zusammen, jede nur bis zu ihren Plätzen gerechnet, den ganzen Bedarf decken
  (`EconomyForecast::DoHouseholdsHaveEnough`). Vorher hielt ein Berg Meat alle Fisheries an, und die Siedler blieben bei 50 %.
- **Warenwerte:** Ein Siedler ist wert, was seine Eltern verbrauchen, bis er da ist (Nahrung, Wasser und Wärme), statt eines
  Teils des Lagerhauses.

### KI

- **Ziel „Versorgung“** steht vor allen anderen Zielen. Die KI plant Nahrung, Wasser und Wärme für alle, die arbeiten oder
  gebraucht werden, × 1,2 + 12, höchstens für das 1,5-Fache und mindestens für alle heutigen Siedler. Der Vorrat im
  Lager zählt für 20 Minuten.
- **Verschiedene Waren** (`EconomyPlanner::PlanNeed`): Jede Ware deckt höchstens ihre Plätze. Zuerst zählt, was es gibt, dann
  plant die KI die Ware, die je Einheit am wenigsten kostet, bis der Bedarf gedeckt ist. *Beispiel:* Sie hat nur Fish, das
  deckt 50 %. Für den Rest plant sie Jäger oder eine Bäckerei.
- **Mehr Siedler, als gebraucht werden:** Auch wer keine Arbeit hat, wird versorgt. Bis 2026-12-31 gab die KI den Haushalten dann nur
  50 bis 60 % der Nahrung, damit kaum neue Siedler kamen. Das war eine eigene Regel von Claude (T18), der Nutzer hatte sie nie
  bestätigt. Folge: Food war im Mittel zu 60 bis 70 % erfüllt, während 100 bis 270 Nahrung in den Lagern lagen, die Hälfte der
  Gebäude für Nahrung stand wegen „Überschuss“ still, und Soldaten, die aus demselben Anteil aßen, verhungerten (Nutzer:
  „massenweise Soldaten sterben“, „Bei vollem Lager bekommt trotzdem kaum jemand etwas“). Ohne sie wächst die Bevölkerung, bis die
  Nahrung nicht mehr reicht (F-292, Abschnitt „Sinnprüfung“).
- **Betten:** für das 1,1-Fache der heutigen Siedler, höchstens 2 Aufträge für Wohnhäuser gleichzeitig, das Haus mit den
  kleinsten Baukosten je Bett.
- 3 freie Siedler bleiben für Gebäude der Versorgung übrig. Der alte Teil der KI baut keine Wohnhäuser.
- Berichtszeile je Planung im Log: „BEVÖLKERUNG: Siedler …, Betten …, ohne Arbeit …, Zufriedenheit …“. Steht dort
  „ABWEICHUNG“, passen Bewohner und Inventur nicht zusammen (Fehler im Programm).

### Fenster

- **Wohnhaus** (Klick auf eine Hut): Bewohner und Betten, je Bedürfnis Erfüllung und Vorrat, Zufriedenheit, Arbeitstempo,
  Zeit bis zum nächsten Siedler. Mit eingeschalteter Produktivitätsanzeige steht über dem Haus z. B. „6/8, 92 %“.
- **Population** (Hauptmenü, neu 2026-12-28): aufgebaut wie die Warenverteilung, schmal und breit, mit Suche, Filtern (All,
  Needs, Homes, Missing) und Spalten zum Sortieren. Drei Abschnitte: Leute (Siedler, Wohnraum, Arbeitslose, offene Stellen,
  Tote, Soldaten, Zufriedenheit), je Stand die Bedürfnisse mit Bestand, Verbrauch, Herstellung und Erfüllung, alle
  Behausungen. Die Zahl eines Bedürfnisses ist derselbe Bestand wie in der Warenleiste. Sein Tooltip nennt dazu den Verbrauch der Behausungen und wie lange der Vorrat reicht. Ein
  Klick auf ein Bedürfnis öffnet die Warengruppe dazu, ein Klick auf eine Behausung springt dorthin.
- **Klima am Bauplatz:** Der Tooltip im Baumenü (Gebäude mit Betten) und der Tooltip am Mauszeiger (Taste O) nennen, was
  Bewohner hier anders brauchen, z. B. „Living here: Warmth x2.5 (2 slots, deadly without), Water x1.2“.
- Die Zeile „Next new settler in“ oder „Next settler dies in“ zeigt im Tooltip den Faktor jedes Bedürfnisses und jeder Bremse.
- Gebäudefenster, Hauptquartier, Baumenü, Inputverteilung und Nachschlagefenster (Taste G) zeigen Betten, Bewohner und
  Bedürfnisse mit.

### In Lua

`rttr:AddEffect`, `rttr:AddNeed`, `rttr:AddEstate` und `rttr:SetPopulation` (alle Felder erklärt in `population.lua`), dazu in
`workshops.lua` je Gebäude `dwelling = { beds = 2, estate = "Tribesfolk" }` und `jobGroup` (`Land`, `Labour`, `Craft`,
`Metal`, `Learning`, `Arms`). Ein `rttr:AddWorkshop` ohne `worker`, aber mit `dwelling`, ist ein Wohnhaus. Weitere Stände und
Häuser sind nur noch Lua-Daten.

**Startwaren** (Nutzer 2026-12-27): `rttr:SetStartWares` in `startwares.lua`, je Stufe (`verylow`, `low`, `normal`, `alot`) die
Waren und Leute, die zu Beginn im Hauptquartier sind. Fehlt eine Stufe, gelten die Startwaren des Originals
(`nobHQ::getStartInventory`). Die Zahl aller Siedler zu Beginn steht weiter in `population.lua` (`start`).

### Im Code

| Teil | Ort |
|---|---|
| Lua-Daten | `NeedDesc`, `EstateDesc`, `PopulationDesc` (`CivContentDesc.*`), `civ::Need`, `Estate`, `PopulationRules` (`civ/Content.*`) |
| Bevölkerung eines Spielers: Behausungen, Verbrauch, Zufriedenheit, Wachstum, Sterben, Versorgung, Arbeitssuche | `civ/Population.*` (`GamePlayer::GetPopulation`) |
| Zuhause einer Figur | `noFigure::GetHome`, `SetGoalHome`, `HomeDestroyed` |
| Wohnhaus | `buildings/nobHouse.*` |
| Pause, Abholer | `figures/nofVillager.*` ist die Figur unterwegs, der Arbeiter wartet so lange unsichtbar (`State::OnBreak` in `nofBuildingWorker`, `nofPorter`, `nofBuilder`), `noFigure::TakeBreak`, ein Gang ist `civ::Errand` |
| Werkzeug zu Fuß | `noFigure::VisitStoreFirst`, `GetStoreOnTheWay` |
| Soldaten | `Population::SupplyGarrison`, `KillSoldiers`, `nobMilitary::LoseSoldier`, Fenster `iwMilitaryBuilding` |
| Haushalte als Abnehmer | `InputTarget::HOUSEHOLDS` (`civ/InputDistribution.*`), `EconomyForecast::AddHouseholds`, `WareUse::Household` |
| Arbeitstempo, eigene Ware zuerst | `nobUsual::GetSatisfactionSpeed`, `nofBuildingWorker::PutWareAtFlag` |
| Rekrutierung | `nobBaseWarehouse::GetMaxRecruits`, `Population::SendRecruits` |
| KI | `PlanGoal::Supply`, `OrderCause::Housing` (`ai/civ/EconomyPlanner.*`) |
| Fenster | `iwHouse.*`, `iwPopulation.*`, `dwellingRows.*` |

Spielstand-Version 63 (seit T107), ältere Spielstände laden nicht.

Zwei ältere Fehler, die mit der Bevölkerung zum Absturz führten und deshalb hier behoben sind:

- **Gelöschtes Ereignis (T87 „Absturz beim Speichern“):** Findet ein Arbeiter draußen nichts zu tun und holt Waren, merkte
  er sich weiter das abgelaufene Ereignis. Speichern und Sterben lasen es noch einmal. Jetzt vergisst er es
  (`nofBuildingWorker::StartFetching`).
- **Träger mit dem Schiff:** Ein Träger, den ein Hafen auf einer anderen Insel eingestellt hat, wurde bei der Ankunft als
  Gehilfe eingelagert und gelöscht, stand aber weiter in der Liste der Träger. Jetzt fängt er dort an zu arbeiten
  (`nobHarborBuilding::ReceiveGoodsFromShip`).

### Gemessen

Testpartien 512 × 512 mit 4 KI und viel Startwaren über 3 Stunden, Karten 3, 5, 9 und 21 (16 KI), Mittel je KI, alter Stand
`f5aab5e` gegen diesen:

| | alt | neu |
|---|---|---|
| Land nach 1 / 2 / 3 Stunden | 4 367 / 10 130 / 18 825 | 4 237 / 9 149 / 16 250 |
| Gebäude nach 1 / 2 / 3 Stunden | 54 / 135 / 227 | 53 / 130 / 192 |
| Militärstärke nach 3 Stunden | 229 | 199 |
| Technologien nach 1 / 2 / 3 Stunden | 19 / 32 / 36 | 19 / 32 / 36 |
| Siedler nach 3 Stunden | nicht gezählt | 980, davon 281 ohne Arbeit |
| Zufriedenheit nach 3 Stunden | – | 88 % (schlechteste KI 63 %) |
| Gestorben in 3 Stunden | – | 56 insgesamt, alle bei einer KI (52 Hunger, 4 Durst) |

Die KI wächst ab Stunde 2 langsamer. Wahrscheinlicher Grund (nicht einzeln gemessen): Wohnhäuser kosten Baumaterial und
Bauplätze, und Holzfäller, Jäger und Fischer arbeiten jetzt auch für die Haushalte. Mit wenig Startwaren (Karte 9, 2 Stunden) ist das Land gleich (5 050 → 5 084), mit
sehr wenig (Karte 5, 2 Stunden) 2 374 → 2 206. Dort bleibt eine KI ganz stehen, vorher wie nachher.

Bekannte Schwächen der KI: Nach 3 Stunden sind 29 % ihrer Siedler ohne Arbeit. Eine von 16 KI baute am Ende zu
langsam Wohnhäuser (1316 Siedler, 948 Betten).

## Siedler nach Bedarf auf Gebäude verteilen (T100, Stand 2026-12-31)

Regeln des Nutzers (F-283 bis F-288, alle „ja“). Sie gelten im Zivilisationsmodus mit Bevölkerung (`civ::usesPopulation`).
Code: `GamePlayer::FillBestJobs`, `nobUsual::UpdateStaff`, `WareValues::GetJobIncome`, `civ::Haulage`,
`WareDistribution::OrderForSoldiers`. Tests: `CivPopulationSuite`, ab `StoppedBuildingsReleaseTheirPeople`.

Begriffe: *Stelle* = Platz für einen Arbeiter, Träger, Bauarbeiter oder Soldaten. *Angehalten* = das Gebäude arbeitet nicht,
weil seine Ware Überschuss ist, weil es Verlust macht oder weil der Spieler es angehalten hat.

1. **Freigabe (F-283).** Ist ein Gebäude 1 Minute am Stück angehalten (`releaseTime` in `population.lua`), gehen sein Arbeiter und
   seine Träger nach Hause und sind frei. Wer gerade etwas trägt oder Pause macht, geht danach. Darf es wieder arbeiten, ruft es
   einen neuen Arbeiter. Werkzeuge, Waren und Wissenspunkte bleiben, und wer dort wohnt, behält sein Bett.
   *Beispiel:* 3 VegetableFarms sind wegen Überschuss angehalten. Nach 1 Minute sind 3 Bauern frei, einer geht in den Hunter.
   Ein neues Gebäude, das gleich angehalten ist, bekommt niemanden, bis es arbeiten darf.
2. **Reihenfolge (F-284).** Jeder freie Siedler geht an die offene Stelle, die je Arbeitsminute am meisten einbringt: Wert der
   hergestellten Waren zum heutigen Preis minus verbrauchte Waren und Verschleiß, geteilt durch die Arbeitszeit aller Leute des
   Gebäudes. Kann ein Gebäude mehrere Waren herstellen, zählt die beste. Bei Gleichstand, wer länger wartet.
   - Eine Baustelle zählt wie das fertige Gebäude. Was nichts herstellt (Wohnhaus, Lager, Militärgebäude, Forester, Library),
     zählt 1, so viel wie der Durchschnitt aller Stellen.
   - Ein weiterer Träger eines Arbeitsgebäudes bringt so viel ein, wie er ihm spart: *Beispiel:* Die Stelle der Bakery bringt 2 ein,
     ihr Arbeiter verbringt 30 % der Zeit mit Holen: 0,6.
   - *Beispiel:* Nahrung ist knapp, 1 Fish ist 8 wert. Die neue Fishery bringt 4 je Minute, der Quarry 0,7: Die Fishery bekommt den
     Siedler, auch wenn der Quarry zuerst gefragt hat.
   - Was Baustellen und neue Gebäude herstellen würden, die selbst noch auf ihre Leute warten, zählt bei diesem Preis nicht als
     Angebot (`ForecastStatus::openProduction`). *Beispiel:* 10 Hunter warten auf Arbeiter. Zählte ihr Meat schon mit, wäre
     Nahrung billig, und niemand ginge hin. Der Preis in den Fenstern zählt sie weiter mit.
   - Ist die beste Stelle nicht zu besetzen (keine Straße, kein Hammer im Lager), kommt die nächste dran.
3. **Kein Abwerben (F-285).** Wer in einem arbeitenden Gebäude ist, bleibt. Fehlen Siedler, steigt der Lohn, die schlechtesten
   Gebäude machen Verlust, halten nach 10 Minuten an (Abschnitt „Warenwerte“, „Verlust“) und geben ihre Leute frei.
4. **Lagerträger zuletzt (F-286).** Hat ein Lager Aufträge und keinen einzigen Träger, bekommt es den nächsten freien Siedler vor
   allen anderen (`PorterCrew::NeedsFirst`). Jeden weiteren stellt es nur ein, wenn keine andere Stelle ihn nehmen kann.
   Die KI darf Gebäude für Nahrung, Wasser und Wärme (Ziel „Versorgung“ mit allen Zulieferern) auch ohne freien Siedler beginnen
   (`EconomyPlanner::MayWaitForPeople`), solange nur Leute fehlen und kein Hammer. So steht die Stelle in der Reihe und kommt nach
   Regel 2 zuerst dran. Vorher wurde der freie Siedler Lagerträger: Die KI plant 1-mal je Minute, ein Lager stellt alle 10 Sekunden
   jemanden ein.
5. **Soldaten bestellen (F-287).** Im Fenster „Ware distribution“, Zeile „Soldiers“. Was fehlt, wird mitbestellt und bleibt im Blick:
   alle 10 Sekunden wird neu gezählt (Lager, unterwegs, bestellt, gerade in Arbeit). *Beispiel:* 5 bestellt, 2 Schwerter, 5 Schilde und
   kein Beer im Lager: 3 Schwerter und 5 Beer. Gibt es mehrere Schwerter, das billigste, das ein Gebäude hier herstellen kann.
   Rekrutiert wird, sobald ein Siedler und ein Soldatenplatz frei sind und die Waren in einem Lager liegen, unabhängig vom Regler
   der Rekrutierung. Liegen sie verteilt, bringen Lagerträger sie zusammen. Der Soldat steht mit 1 in der Reihe von Regel 2, wie
   ein Militärgebäude. Ohne Platz bleibt die Bestellung offen.
6. **Siedler in den Kosten (F-288).** Baumenü und „Wares and buildings“ nennen unter den Baukosten die Leute mit ihrem Stand:
   „1 Tribesfolk (worker), up to 2 porters“. Nur eine Anzeige, im Preis der Waren steckt die Arbeit schon.

**Gemessen** (3 Karten, 12 KI, 3 Stunden, je Karte 1 Partie, vor den neuen Werten des Nutzers vom 2026-12-31):

| | vor T100 | nur Regel 1 | alle Regeln |
|---|---|---|---|
| Land je KI | 8 620 | 9 808 | 9 114 |
| Siedler je KI | 572 | 588 | 568 |
| Tote aller KI | 403 | 297 | 335 |
| kleinste KI, Siedler | 172 | 157 | 216 |
| Waren ohne Ziel an Fahnen je KI, Minute 60 / 120 | 21 / 82 | 25 / 65 | 133 / 195 |
| ältester wartender Auftrag eines Lagers, Minute 60 / 120 | 1 / 3 Minuten | 1 / 2 Minuten | 10 / 21 Minuten |

Regel 4 ließ Waren also länger liegen. Deshalb gilt seit 2026-12-31 eine Wartegrenze:

7. **Wartegrenze für Lagerträger (F-289, Nutzer: „Ja“).** Wartet der älteste Auftrag eines Lagers seit `urgentDelay` (`transport.lua`,
   120 Sekunden), bekommt dieses Lager den nächsten freien Siedler vor allen anderen Stellen, auch wenn es schon Träger hat, aber
   höchstens einen je 10 Sekunden und nie mehr, als es Stellen hat. *Beispiel:* 3 Boards für eine Baustelle warten seit 2 Minuten,
   beide Träger sind unterwegs. Der nächste freie Siedler wird der dritte Träger, danach gilt wieder Regel 2. Code:
   `Haulage::AssignJobs`, `Haulage::HireFirstPorters`. Test: `LongWaitingOrdersGetAPorterFirst`.
8. **Einfache Werkzeuge genügen (Nutzer 2026-12-31: „Was ist mit den Diggern los?“).** Bauarbeiter und Geologen brauchen irgendein
   Werkzeug der Art Hammer, Planierer eines der Art Shovel, Späher eines der Art Bow (`kind` in `wares.lua`,
   `Content::GetJobTools`). Sie nehmen das langsamste, das im Lager liegt, die besseren bleiben für die Werkstätten. *Beispiel:*
   Im Lager liegen 20 RockWedge (Arten Cleaver, Shovel, Knife, Hammer) und kein IronShovel: Der nächste freie Siedler nimmt einen
   RockWedge und wird Planierer. Vorher ging das nur mit genau IronHammer, IronShovel und Bow. Mit den Startwaren „normal“ blieb
   es deshalb bis zur Eisenzeit bei 5 Bauarbeitern und 3 Planierern, und Baustellen warteten stundenlang neben Siedlern ohne
   Arbeit. Wer den Beruf aufgibt, legt das Werkzeug ins Lager, mit dem er ihn ergriffen hat (`Population::TakeJobTool`). Nur mit
   Bevölkerung, sonst gilt das Werkzeug des Originalspiels. Tests: `SimpleToolsMakeBuildersAndPlaners`, `JobsGiveBackTheirOwnTool`.

## Gebiet und Klima im Spiel (Notizen des Nutzers, 2026-11-09)

- **Gebietsabhängige Bedürfnisse:** In kalten Gebieten hat jedes Haus das Bedürfnis nach Wärme, und Verbände brauchen
  besondere Versorgungsgüter (z. B. Pelze oder Feuerholz).
- **Gebietsabhängige Laufgeschwindigkeit** für Siedler und Verbände, veränderbar durch besondere Einheiten oder
  Technologien (z. B. Kamele sind in der Wüste schneller, Schlitten in schneereichen Gebieten).
- Technischer Anknüpfungspunkt: Temperatur und Feuchte je Knoten liefert schon `civ::ClimateMap`
  (`GameWorldBase::GetClimate()`); Laufen kostet heute fest 20 GF pro Knoten (`noFigure::StartMoving(dir, 20)`).

## Phasen (Roadmap)

1. **Fundament** – Addon, Lua-Technologiebaum, Forschung mit Warenkosten, Freischalten von S2-Gebäuden, Exklusivität,
   Savegames, KI-Grundverhalten, Forschungsfenster. *(fertig, siehe oben)*
2. **Wissen**
   1. Wissenspunkte aus Gebäuden, Technologiekosten in WP, Anzeige im Forschungsfenster, KI. *(fertig, siehe oben)*
   2. Datenschicht: neue Waren, einfache Werkstätten (Eingang → Ausgang) und Tags in Lua, Platzhaltergrafik.
      *(fertig, siehe oben)*
   3. Knochen-Kette als erster Durchstich:
      - 4a: Nebenprodukte aus Lua (Knochen von Jäger und Fleischerei nach der Technologie `bone_carving`),
        Knochenschnitzer, drei geritzte Knochen, Werkstätten mit mehreren Produkten. *(fertig, Zahlenwerte sind
        Platzhalter)*
      - 4b: Regler „Wissen“ im Verteilungsfenster, Medien-WP in Lagern (0,5-fach). *(fertig)*
      - 4c: Bibliothek (Ära 2, 1-fach, bestellt Medien per Träger), einfache KI-Regel für Werkstätten. *(fertig,
        Zahlenwerte sind Platzhalter)*
3. **Neue Rohstoffe und Warenketten** – Lehm (Kartenobjekt, Lehmgrube), Ton, Tontafeln, Ziegel, Vasen; Lehm und Ziegel
   als Baustoff (Baukosten über Tags); Papyrus, Baumwolle/Knotenschnüre, Steintafeln. Später Pferde, Salpeter …
4. **Welt** – *(Stufe 1 fertig 2026-10-26, siehe oben)* Kartengenerator mit Klimazonen (Temperatur, Feuchtigkeit, Höhe) und 7 geographischen Zonen mit eigener
   Flora und Fauna; Rohstoffe wie Lehm nach Klima verteilt. Nach Wunsch des Nutzers (Konzept 2026-10-23): Umbau mit
   dem Online-Kartengenerator der RttR-Seite als Vorbild (Beispielkarten in `MAPS/`), neue Terraingrafiken
   (`TEX_RUSTY_POLAR_RC2_neue_Landschaftsgrafiken.zip`), Ressourcenverteilung per Lua (Höhe/Temperatur/Feuchte,
   optional Zone, Terrain wie Süß-/Salzwasser, Land, Gebirge, Fluss- und Ufernähe), Gesamtmenge per Regler im UI.
5. **Modifikatoren & Kulturen** – generisches Modifikatorsystem (Produktionstempo, Kampfkraft, Baukosten, Reichweiten,
   WP-Werte …), Kulturen als exklusive Technologien mit stapelnden Traits. Ideen für Traits sammelt u. a. der Abschnitt
   „Militär“ („Notizen für Kulturtraits“).
6. **Emblematische Inhalte** – Kulturgebäude und -soldaten (Grafik der RttR-Völker wiederverwenden).
7. **Gesellschaft** – Wohnhäuser, Stände und Bedürfnisse *(Schritt 1 „Ära 0“ fertig 2026-12-26, siehe „Bevölkerung“)*;
   Civics, Stabilität, Einfluss; Wunder.
8. **Militär** (siehe Abschnitt „Militär“, Reihenfolge M1–M6), **Religion, Diplomatie, Ereignisse**; die KI wird in
   jeder Phase mitgezogen.

## Offene Fragen

- Soll man mehrere Technologien in eine **Warteschlange** legen können?
- Zeitalter: Soll es eine Bedingung für den Übergang in die nächste Ära geben (z. B. X Technologien der aktuellen Ära),
  oder reichen die Voraussetzungen im Baum?
- Sollen Gegner sehen können, was man erforscht hat (Spionage/Statistik)?
- Wie viele Kulturen pro Ära (Humankind hat 10+)?
- Warenkosten der Forschung: weiter aus dem Lagerbestand nehmen oder von einem Gebäude per Träger bestellen lassen?
- Warenlimit für Lager (Idee des Nutzers, noch nicht ausgearbeitet).
- Welt: Gelten Klimazonen und Rohstoffverteilung nur für generierte Karten oder auch für Originalkarten? (Stufe 1: nur
  generierte Karten)
- Militär: Bleibt die Beförderung mit Goldmünzen aus S2 für die Garnisonen, oder steigen Soldaten nur noch durch
  Erfahrung (Training, Kämpfe) im Rang auf?
- Geld: Was passiert, wenn es für eine Berufsgruppe gar kein passendes Haus gibt?
- Geld: Wofür gilt der Steuersatz (pro Bewohner, Anteil am Lohn, auf Marktkäufe)?

## Neue KI (Konzept, Stand 2026-11-12)

Schritte 1 und 2 umgesetzt (siehe „Stand Schritt 1“ und „Stand Schritt 2“). Ziel: Die KI hat kein Wissen über einzelne Gebäude oder Waren im Code. Sie leitet ihre Wirtschaft
aus den Lua-Daten her und liest aus der Karte ab, was es gibt. Neue Rohstoffe und Warenketten funktionieren ohne
Code-Änderung. Die bisherige KI (AIJH) hat feste Regeln („12 Holzfäller“, „Schlosserei ab …“) und versteht fehlende
Rohstoffe nicht.

### Entscheidungen des Nutzers

- Die KI darf die ganze Karte kennen (kein Nebel, keine Erkundung nötig).
- Keine festen Persönlichkeiten: Die Ausrichtung ergibt sich nur aus Karte und Lage.
- Schwierigkeitsgrade ohne Boni, nur über die Qualität der Planung (z. B. wie oft und wie weit sie plant, Reaktionszeit,
  ob sie Engpässe gezielt sucht).
- Alternativen stehen in den Daten: Baukosten und Eingänge werden über abstrakte Tags definiert (z. B. „Mauerstein“, auf
  den Steine, Lehmziegel und Stampflehm passen). Nur solche Alternativen kann die KI wählen.

### Schichten

1. **Wahrnehmung (was gibt es wo):** Karte in Regionen (z. B. Raster ~10×10 Knoten). Je Region ein Ressourcenprofil:
   Bäume, Steinhaufen, Kartenobjekte aus Lua (Lehm …), Erze im Boden, Fisch, Wasser, Klima/Zone, Bauplätze nach Größe.
   Die KI kennt die ganze Karte, braucht also keinen Geologen und keine Späher für ihr Wissen.
2. **Wirtschaftsmodell (was ist machbar):** Beim Spielstart ein Produktionsgraph aus `civ::Content` und den eingebauten
   Daten: Ware ← Gebäude ← Eingänge/Werkzeuge ← Rohstoffquelle (Kartenobjekt, Erz, Feld …), dazu Baukosten und die
   Technologie, die das Gebäude freischaltet. Jede Kante hat eine Rate (Waren pro Minute und Gebäude aus Arbeitszeit,
   `outputRatio`, Tempo, Werkzeugverschleiß). Abgeleitet: welche Waren auf dieser Karte erreichbar sind, welche erst nach
   Forschung, welche gar nicht.
3. **Ziele (was will ich):** Wenige Oberziele als Zielraten mit Gewichten, z. B. Baumaterial, Nahrung, Werkzeuge,
   Soldaten, Wissenspunkte (LWP/IWP/MWP). Die Gewichte ergeben sich aus der Lage (Bedrohung, Kartenprofil, Forschung,
   Bestände). Utility-Ansatz: Jede mögliche Maßnahme bekommt einen Nutzwert, die besten werden ausgeführt.
4. **Planung (wie erreiche ich sie):** Rückwärtsrechnung durch den Graphen: Zielrate → nötige Gebäude → deren Eingänge
   → Rohstoffe. Mehrere Wege zu einer Ware (über Tags): der günstigste nach Kosten, Verfügbarkeit und Entfernung; ein
   Weg ohne Quelle ist unendlich teuer (keine Steine → Lehmweg). Ergebnis: Bauwünsche und Gebietswünsche.
5. **Ausführung:** Bauplatzsuche, Straßenbau, Material-Reservierung (aus AIJH übernehmbar). Expansion gezielt: Regionen
   mit Wert = Knappheit × Menge der Ressourcen − Entfernung − Gefahr; Militärgebäude als Korridor zur Zielregion statt
   zufälligem Wachstum am Rand.

**Rückkopplung:** geplante gegen gemessene Raten (Statistik, Lagerbestand). Bleibt eine Kette zurück, wird der
Engpass gesucht (Rohstoff, Werkzeug, Arbeiter, Transport) und gezielt behoben, nicht pauschal mehr gebaut.

**Forschung:** Wert einer Technologie = Nutzen der Ketten, die sie freischaltet, unter den aktuellen Zielen und den
Ressourcen der Karte, plus der Wert der Technologien, zu denen sie führt. Kupferwerkzeuge ohne erreichbares Kupfer sind
fast wertlos, Lehmziegel ohne Steine sehr wertvoll.

**Nicht vorgesehen:** GOAP/volle Planungssuche über die Wirtschaft (Kombinationen explodieren), maschinelles Lernen
(keine Trainingsdaten, bei jeder Inhaltsänderung neu, nicht erklärbar), großer Behavior Tree (wird wieder hartcodiert).

**Erklärbarkeit:** Die KI protokolliert ihre Gründe („Ziel Baumaterial 4/min, Weg Lehmziegel, Engpass Ton, Expansion
nach Region 12 wegen Lehm“), später als Fenster im Cheat-Modus. Wichtig fürs Balancing. Messstand bleibt ai-battle.

### Rechenleistung

Die KI läuft nur beim Host (`GameClient`: `AddAIPlayer` nur bei `IsHost()`), ihre Rechnung muss also nicht synchron
sein; nur ihre Befehle (Game Commands) gehen ins Spiel. Ziel: im Mittel deutlich unter 1 ms je KI und GF auf einer
512×512-Karte mit 8 KIs, keine Spitzen, die das Spiel ruckeln lassen. Maßnahmen:

- **Takt je Schicht:** Wirtschaftsmodell einmal beim Spielstart (die Lua-Daten ändern sich im Spiel nicht), Forschung
  nur bei Änderungen. Wahrnehmung ereignisgesteuert, Planung alle paar Sekunden Spielzeit, Ausführung je NWF in kleinen
  Portionen.
- **Wahrnehmung inkrementell:** Regionsprofile einmal beim Start aus der Karte, danach nur geänderte Regionen neu (Baum
  gefällt/gepflanzt, Stein abgebaut, Erz abgebaut, Gebiet gewonnen/verloren) statt die Karte neu zu scannen. Der Graph
  der Regionen (Nachbarschaft, grobe Entfernungen) ersetzt teure Wegsuchen auf Knotenebene für die Bewertung.
- **Planung billig:** Der Produktionsgraph hat Dutzende bis wenige Hundert Knoten. Eine Rückwärtsrechnung mit
  Wegewahl ist linear bis n·log n darin (Mikrosekunden). Zyklen (Werkzeuge für die Werkzeugherstellung) mit begrenzter
  Iteration.
- **Regionsbewertung:** Bei ~2600 Regionen (512×512) ein Skalarprodukt Ressourcenprofil × Knappheitsgewichte je
  Region; neu nur, wenn sich die Gewichte deutlich ändern. Entfernungen per Breitensuche auf dem Regionsgraphen.
- **Teure Schritte mit Budget:** Bauplatzsuche, Wegsuche und Straßenbau als Aufgaben in einer Warteschlange mit festem
  Budget je GF (Anzahl Suchen bzw. Knoten). Große Aufgaben werden über mehrere GFs verteilt.
- **KIs versetzt:** Schwere Schritte (Planung, Regionsbewertung) laufen bei mehreren KIs in verschiedenen GFs.
- **Messen statt mitzählen:** Raten aus den vorhandenen Statistiken und Beständen (gleitende Mittel), keine neuen
  Ereignisse je Ware.
- **Datenstrukturen:** flache Felder je Ware/Gebäude/Region (`EnumArray`, Vektoren), keine Maps und keine
  Speicheranforderungen in häufig laufenden Schleifen.
- **Kein Nebel-Wissen:** Da die KI die Karte kennt, entfällt die Verwaltung des Erkundeten.
- Später möglich: Planung in einem eigenen Thread auf einer Momentaufnahme der Daten (die KI ist nicht synchron), nur
  wenn das Budget sonst nicht reicht.
- Jede Schicht bekommt eine Zeitmessung im ai-battle (Summe und Spitze je KI), damit Regressionen auffallen.

### Schritte

1. Wahrnehmung und Wirtschaftsmodell, nur lesend: Graph und Regionsprofile berechnen und protokollieren, nichts im
   Spiel ändern. Prüfen, ob die KI die Karte versteht; Zeitmessung. *(umgesetzt 2026-11-12, siehe unten)*
2. Planung ersetzt den Bauplaner (`BuildingPlanner`): Prioritätenliste aus gemessenen Zahlen. *(erste Fassung
   2026-11-12 verworfen; Neufassung umgesetzt 2026-11-13, siehe „Stand Schritt 2: Prioritätenliste“)*
3. Gezielte Expansion über den Regionswert.
4. Forschung über den Graphen.
5. Ziele aus der Lage (Gewichte), danach Militär.

Jeder Schritt ist für sich testbar und mit der alten KI vergleichbar (ai-battle).

### Stand Schritt 1 (2026-11-12)

Code in `libs/s25main/ai/civ/`, Namensraum `civai`. Läuft im Zivilisationsmodus in jeder AIJH-KI mit
(`AIPlayerJH::RunGF`), gibt keine Befehle.

- `EconomyGraph`: Rezepte (Gebäude → Eingänge, alle Produkte eines Arbeitsschritts, Quelle auf der Karte, nötige Werkzeuge,
  gesperrt durch Forschung, Waren pro Minute). Eingebaute Gebäude aus `BLD_WORK_DESC`/`JOB_CONSTS`; nur ihre Quellen
  (Holzfäller → Bäume, Steinbruch → Steinhaufen, Minen → Erz, Fischer, Brunnen, Jäger, Bauer/Weinberg/Köhler → Land)
  und die Mehrfachprodukte (Schlosserei, Waffenschmiede, Tempel) stehen als Tabelle im Code, weil diese Gebäude eigene
  Figuren haben. Werkstätten aus Lua vollständig aus `civ::Content` (Sammler → Kartenobjekt, Plantage → Anbaufläche,
  Mine → Erz). Gebäude ausgeschalteter Addons fehlen. Rate = Arbeitszyklus (+ geschätzte Wege) × `outputRatio`.
- `MapProfile`: Regionen 8×8 Knoten; je Region Bäume, Steine in Steinhaufen, Tiere, freies Bauland, Bodenschätze je
  Art (Erze, Wasser, Fisch), Stücke je Kartenobjekt, Anbauflächen je pflanzbarem Kartenobjekt; dasselbe nur für das
  eigene Gebiet. Was sich im Spiel nicht ändert (bebaubares Terrain, wo ein Kartenobjekt natürlich wächst), wird einmal
  je Knoten vorberechnet. Danach werden je NWF 16 Regionen neu gelesen (`REGIONS_PER_NWF`), reihum.
- `analyzeEconomy`: Fixpunkt über den Graphen für drei Lagen (eigenes Gebiet + jetzige Gebäude, ganze Karte, ganze
  Karte + alle Forschung) → je Ware herstellbar / nach Expansion / nach Forschung / nicht erreichbar mit Grund („fehlt
  Steinhaufen“, „braucht Lehm“). Baumaterial und Werkzeuge dürfen auch aus dem Lager kommen (einmaliger Bedarf),
  Eingänge nicht. Alle 3000 GF neu (`ANALYSIS_INTERVAL`).
- Log: Bericht beim Start und wenn sich ein Warenzustand ändert (Rohstoffe Gebiet/Karte, Waren je Zustand), alle 36000 GF
  die Zeiten. Im ai-battle braucht es dafür den Ordner `logs` im Arbeitsverzeichnis.
- Zeiten (Debug-Build, DerGrosseSee, 2 KI): Graph ~0,2 ms und Kartenprofil ~13 ms einmal beim Start, Analyse ~0,4 ms
  alle 3000 GF, Aktualisierung ~0,1 ms je NWF. Erste Fassung ohne Vorberechnung lag bei ~0,33 ms je NWF.
- Tests: `CivAISuite` (Graph, fehlende Rohstoffe, Expansion, Forschung, schrittweise Aktualisierung).

### Stand Schritt 2 (2026-11-12) – verworfen

**Vom Nutzer verworfen (2026-11-12):** Die Planung aus geschätztem Bedarf hat schlecht gespielt (z. B. 7 Brunnen ohne
Wasserverbrauch, Brauereien ohne Farm, kein Roden). Sie schätzte Raten (Wirkungsgrad 0,6) und enthielt künstliche
Regeln (Expansionsfluss, Wissensgebäude, Baustellen- und Gehilfengrenzen). Der Code in `ai/civ/ProductionPlanner.*`
ist gelöscht und durch `ai/civ/EconomyPlanner.*` ersetzt. Die Beschreibung bleibt als Beispiel, wie es nicht geht.


Entscheidungen des Nutzers: Der Planer übernimmt nur Gebäude, die Waren herstellen (eingebaute und aus Lua) und den
Förster; Militär, Lager, Hafen, Werft, Katapult, Eselzucht und Bibliothek plant weiter AIJH. Die Ziele kommen bis
Schritt 5 aus dem aktuellen Bedarf plus kleinen Vorräten, die Gewichte stehen im Code (oben in
`ai/civ/ProductionPlanner.cpp`).

- **Bedarf** (`collectDemand`, je Eintrag „eine von diesen Waren“, z. B. ein Kosteneintrag nach Tags):
  - Baustellen: Material, das noch nicht bestellt ist; Werkzeuge für die fertigen Gebäude.
  - Werkzeugreform: leere Werkzeugplätze der Gebäude, dazu je Art Werkzeugplatz 1 Ersatz.
  - Forschung: noch zu zahlende Waren der laufenden Technologie und das fehlende Wissen.
  - Soldaten: fehlende Soldaten in Militärgebäuden (Schwert, Schild, Bier je Soldat, wie
    `nobBaseWarehouse::CanRecruitSoldiers`), Vorrat 20 Soldaten im Lager.
  - Militär: Münzen (wenn Ränge möglich) und Rüstungen (Leder-Addon), die Militärgebäude aufnehmen.
  - Expansion als Fluss: alle 2 Minuten das billigste Militärgebäude und ein Soldat. Der Lagerbestand deckt das nicht ab,
    sonst baut die KI mit den großen Startvorräten lange nichts. Ohne Sägewerk expandiert AIJH nicht.
  - Vorrat: 15 je Kosteneintrag der Militärgebäude.
  - Der Lagerbestand deckt den Bedarf in der Reihenfolge der Arten (`applyStock`). Menge / Horizont (5–20 min je Art) =
    Waren je Minute.
- **Planung** (`planProduction`, alle 200 GF, KIs versetzt):
  1. Kosten je Ware über das billigste jetzt nutzbare Rezept (Bellman-Ford). Ein Rezept ist nutzbar, wenn:
     - das Gebäude erlaubt ist,
     - seine Quelle im Gebiet liegt,
     - Baumaterial und Pflichtwerkzeug im Lager oder herstellbar sind,
     - die Eingänge herstellbar sind.

     Die Kosten sind (1 + Baukosten/10) / Rate + Eingänge. Nebenprodukte (wenn erforscht) zählen als Weg zur Ware.
     Waren im Lager, die nicht herstellbar sind, gelten als Eingang mit festen Kosten (z. B. Knochen für den
     Schnitzer).
  2. Rückwärts durch die Wege: Waren je Minute → Gebäude → Eingänge. Jeder Weg nur so weit, wie seine Quelle reicht
     (Stücke je Gebäude: Steinhaufen 15, Erz 50, Fisch 40, Tiere 8, Ackerland 20, Kartenobjekte und Anbauflächen 10;
     Bäume und Wasser ohne Grenze). Der Rest geht auf den nächsten Weg. Nebenprodukte bereits geplanter Gebäude werden
     angerechnet.
  3. Förster nach verbrauchten Bäumen, halb so viele bei vielen Bäumen im Gebiet.
  4. Wissen für die laufende Forschung: Fertige Gebäude geben Punkte (`knowledge.lua`). Baustellen und vom Plan
     gewollte Gebäude zählen schon. Für den Rest kommen Gebäude mit dem billigsten Punkt dazu (Baukosten je Punkt, halb
     für Gebäude ohne Eingänge oder mit Bedarf). Was so nicht reicht, kommt über Wissensträger (Schnitzer usw.).
  5. Material und Werkzeuge der neuen Gebäude und die Wissensträger als zweiter Durchlauf.
  6. Höchstens 2 Baustellen je Typ. Neue Gebäude insgesamt höchstens Gehilfen im Lager + 2, reihum je Typ eins, damit
     jede Stufe einer Kette anfängt.
- AIJH übernimmt `wanted` für alle Typen des Plans (`BuildingPlanner::UpdateBuildingsWanted`) und baut auch die
  eingebauten Gebäude, die in seiner festen Liste fehlen (Brunnen, Tempel …). Gebäude mit Quelle setzt es auch an
  Militärgebäuden.
- Log: alle 6000 GF der Plan (Bedarf je Art, Waren direkt/gesamt, Gebäude gewollt mit Grund, nicht machbar), alle
  36000 GF die Zeiten.
- Zeit: Plan im Debug-Build ~0,3–0,8 ms alle 200 GF, Spitzen bis ~5 ms.
- Vergleich mit der alten Planung (7 Karten, 2 KI, 2 h; je Karte ein Lauf, große Streuung):

  | | alt | neu |
  |---|---|---|
  | Land | 82 334 | 75 067 |
  | Gebäude | 2724 | 1402 |
  | Militärgebäude | 1546 | 1193 |
  | Forschung (Ø Technologien) | 15,5 | 14,6 |

  Die neue KI baut nur, was gebraucht wird, also etwa halb so viele Gebäude. Die alte baut z. B. 23 Holzfäller und 15
  Bauernhöfe auf Vorrat. Die Spiele sind ausgeglichener: Bei der alten KI hatte oft eine Seite 5× so viel Land.
- Bekannte Grenzen:
  - Die Raten sind geschätzt: Wirkungsgrad pauschal 0,6, keine gemessene Rückkopplung.
  - Die Quellgrenzen sind grobe Stückzahlen je Gebäude.
  - Gebäude, die nur für Wissen gebaut werden, arbeiten oft nicht.
  - Die Werkzeugwahl der Schlosserei stellt weiter `AdjustSettings`.
  - AIJH-Regeln, die Gebäude abreißen (Sägewerke, Holzfäller, Förster, Granitminen), laufen weiter.
- Tests: `CivAISuite` (Kette rückwärts, keine Quelle, Weg nach Quelle und Kapazität, Nebenprodukt, Baustelle, Lager nach
  Priorität, Förster, Wissen über Gebäude, Plan im Takt). Die KI-Tests in `CivContentSuite`, `CivOutputChoiceSuite`
  und `CivPlantsAndOresSuite` geben der KI jetzt einen Bedarf (Forschung), statt dass sie Werkstätten pauschal baut.

### Neufassung der Planung (Entscheidungen des Nutzers 2026-11-13)

> **Ersetzt (2026-12-15):** Die Aufträge entstehen jetzt aus der Zielplanung (Abschnitt „Zielplanung“ weiter unten).
> Was dieser Abschnitt über die Entstehung der Aufträge sagt, gilt nicht mehr. Platzsuche, Regeln beim Platzieren und
> Bericht gelten weiter, soweit „Zielplanung“ nichts anderes sagt.

Grundsätze:
- **Maximale Ausbeutung und Expansion.** Es gewinnt, wer die Rohstoffe am besten ausnutzt.
- **Nur natürliche Grenzen**, keine künstlichen Regeln oder Timer. Bei fehlenden Spielregeln den Nutzer fragen.
- **Exakte gemessene Zahlen statt Schätzungen.**

**Baustein A – Statistik** (umgesetzt, siehe unten): Bestand, Produktion, Verbrauch je Verwendung, Bilanz, Gehilfen,
offene Nachfrage, Gebäudezustände.

**Baustein B – Wahrnehmung:**
- Kartenprofil und Wirtschaftsgraph ohne geschätzte Raten.
- Keine Regel „freie Vorkommen“: Mehrere Gebäude dürfen eng an einem Vorkommen stehen.
- Natürliche Bedingung: Am Bauplatz muss etwas in Reichweite sein (Bauplatzsuche).
- Lagerkapazität (geplant): Jedes Lager fasst eine Gesamtzahl Waren. Ist kein Platz mehr, gibt es nur noch benötigte
  Aufträge.

**Warenzustand.** Bilanz und Verbrauch beziehen sich auf die letzten 5 Minuten; die Länge ist eine Variable zum
Ausprobieren. Schwelle `S = max(8, 10 × Verbrauch/min)` (8 ist der Mindestbestand):
- **Mangel:** Bilanz < 0, oder offene Nachfrage größer als der Bestand. Folge: benötigter Auftrag für Erzeuger.
- **Überschuss:** Bilanz ≥ 0 und Bestand > S. Folge: benötigter Auftrag für Verbraucher. Liegengebliebene Waren
  belegen Lager und haben Arbeit gekostet; die Verarbeitung ist dann der Engpass.
- **Normal:** Bilanz ≥ 0 und Bestand ≤ S. Folge: expandierender Auftrag, nur für Gebäude der Expansionsliste.
  (Die Expansionsliste ist seit 2026-12-14 entfallen, siehe „Bedarf (Stand 2026-12-14)“.)

**Reicht ein Eingang für einen weiteren Verbraucher?**
- Bilanz > 0: ja, der Bestand ist egal.
- Bilanz = 0: ja, wenn Bestand ≥ `max(8, 10 × (gemessener Verbrauch + Verbrauch des neuen Gebäudes laut Arbeitszeit))`.
- Bilanz < 0: nein.

**Benötigt / expandierend:**
- **Benötigt:** gleicht einen Mangel aus oder stabilisiert die Wirtschaft.
- **Expandierend:** macht die Wirtschaft größer.
- Nur Gebäude der Liste in `ai.lua` dürfen expandierend gebaut werden: Waffenschmiede, Münzprägerei, Schlosserei,
  Kupferwerk, Brauerei, Holzfäller, Steinbruch, Lehmgrube, Fischer, Knochenschnitzer, Gold-, Kohle-, Eisen- und
  Kupfermine, Lederei, Lagerhaus, Hafen, Papyrusplantage, Köhler, Baracke, Wachstube, Wachturm, Festung, Sägewerk,
  Jäger. Begründung: Expansion über Endproduzenten stützt die Wirtschaft gezielter.
- Förster, Brunnen, Werft und Katapult sind nie expandierend.

**Prioritätenliste:**
- **Einträge:** einzelne Gebäudeaufträge mit der Ware, für die sie gedacht sind, und dem Auftrag darüber (`parent`),
  nicht der ganzen Kette.
- **Kind-Aufträge** kommen direkt über ihren Eltern-Auftrag. Beispiel: Die Brauerei braucht Getreide, also kommt die
  Farm darüber; fehlen Sensen, kommt deren Auftrag über die Farm.
- **Reihenfolge:**
  1. Mangel, nach „Minuten bis leer“ (offene Nachfrage zählt als 0 Minuten),
  2. Überschuss,
  3. ganz unten die expandierenden Aufträge.
- **Abarbeitung:** Der oberste Eintrag muss platziert oder als nicht baubar erkannt sein, bevor der nächste drankommt.
  - Benötigte Aufträge: Bei jeder unerfüllten Regel wird zuerst versucht, sie zu lösen.
  - Expandierende Aufträge: Ist eine Regel unerfüllt, wandert der Auftrag nach unten.
- **Regeln** sind einzelne, leicht ergänzbare Funktionen: erforscht, Baumaterial, Werkzeug, Arbeiter/Gehilfen
  (Helfer-Bilanz), Eingänge reichen, Bauplatz mit Vorkommen in Reichweite, Lagerplatz (nur expandierend),
  Expansionsliste.
- **Anlaufzeit:** Nach dem Platzieren eines Erzeugers bzw. Verbrauchers einer Ware gibt es keinen weiteren, bis er eine
  Bilanzlänge gearbeitet hat.

**Vorgehen für eine gefragte Ware:**
1. Erzeuger ansehen.
2. Produktivität unter 80 %: Grund suchen (Eingang, Werkzeug, Arbeiter, Platzierung, Wachstum) und diesen angehen.
3. Produktivität ab 80 % oder noch kein Erzeuger: dessen Eingänge prüfen.
   - Reichen alle, wird der Erzeuger ein Auftrag.
   - Sonst dasselbe Vorgehen mit jedem fehlenden Eingang. Der Erzeuger wartet so lange.
4. Schleifen: Waren, die in der Elternkette schon vorkommen, werden übersprungen.

Verbraucher ohne Gebäude (Rekrutierung, Bau, Forschung, Militär, Expeditionen) werden wie Gebäude behandelt: Ihre
übrigen Eingänge werden geprüft. Liegen z. B. Schwerter im Überschuss, weil Bier fehlt, stößt das Bier an. Münzen fragt
nur das Militärgebäude an, das Münzen erlaubt.

**Gescheiterte Aufträge:**
- Schleife erkennen: Kommt die Ware oder das Gebäude in der Elternkette schon vor, ist dieser Lösungsweg unmöglich.
- Sonst die nächste Alternative für die Ware versuchen; gescheiterte Wege merkt sich der Auftrag.
- Keine Alternative mehr: Der Auftrag wird blockiert und speichert eine prüfbare Bedingung (z. B. „freie Gehilfen ≥ 1“,
  „Steine ≥ 2“, „Vorkommen im Gebiet“, „Technologie erforscht“). Nur diese Bedingungen werden geprüft; ist eine
  erfüllt, wird der Auftrag neu versucht.
- Beispiel: Ein Steinbruch braucht Gehilfen. Die Lösung „Lagerhaus“ bräuchte Steine, das ist eine Schleife. Also
  wartet der Steinbruch auf Gehilfen.

**Wahl zwischen Alternativen** (z. B. Kohlemine oder Köhler, Nahrungsketten): ein Probelauf je Weg ohne zu platzieren.
Gewählt wird nach dieser Reihenfolge:
1. nicht blockiert,
2. die wenigsten neuen Gebäude,
3. die höchste gemessene Produktivität der vorhandenen Erzeuger,
4. die geringeren Baukosten.

Der Aufwand wächst nur mit der Zahl der Waren, weil die KI Ergebnisse je Ware merkt.

**Holzfäller und Förster** (Radien aus dem Spiel, Standard je 6):
- **Rodender Holzfäller:**
  - Der Auftrag entsteht, wenn die Walddichte im Radius des Holzfällers mindestens 8 Bäume erreicht.
  - Abstand zu jedem Förster mindestens Försterradius + Holzfällerradius.
  - Kein Förster; Abriss, wenn keine Bäume mehr in Reichweite sind.
- **Dauerhafter Holzfäller:**
  - Der Auftrag entsteht aus Holzbedarf.
  - Fällt die Dichte in seinem Bereich unter 5 Bäume, wird ein Förster benötigt.
- **Förster:**
  - Nicht im Radius eines rodenden Holzfällers + Försterradius.
  - Sonst gelten die alten Platzierungsregeln.
  - „2 Holzfäller je Förster“ entfällt.
- Steinbruch: die alten Platzierungsregeln.
- Entfällt: der automatische Brunnen und die Folgeaufträge der alten KI (Farm → Mühle, Eisenmine → Schmelze …).
- Abrissregeln werden an die neuen Regeln angepasst.

**Baustein D – Ausführung:**
- Bauplatzsuche, Straßen und Militär bleiben aus AIJH.
- Der Takt wird zur Reaktionszeit je Schwierigkeitsgrad (Vorschlag: Schwer 1 s, Mittel 5 s, Leicht 20 s). Gesucht wird
  nur für die obersten Aufträge.
- Wo die KI Lagerhäuser hinsetzt, bleibt unverändert.

**Spielstart:** keine vorgefertigte Liste; sie ergibt sich aus den Regeln. Jeder Verbrauch zählt, nicht nur der von
Militärbaustellen.

### Stand Baustein A: Wirtschaftsstatistik (2026-11-13)

Code: `EconomyStatistics.*` (Zähler, im Spielstand, Version 26) und `EconomySnapshot.*` (Momentaufnahme). Die
Statistik läuft in allen Spielen mit, nicht nur im Zivilisationsmodus.

- **Jede Änderung des Warenbestands nennt ihren Grund.**
  - `GamePlayer::IncreaseInventoryWare(Ware, Anzahl, WareSource)`. Quellen: Produktion (alle Waren), Rückgabe
    (Abriss, abgebrochene Forschung), Werkzeug zurück, erobert, Handel, hinzugefügt (Startwaren, Lua, Cheats).
  - `DecreaseInventoryWare(Ware, Anzahl, WareUse)`. Verwendungen: Produktion (Eingang je Arbeitsschritt), Bau (an der
    Baustelle abgeliefert, auch Expeditions-Hafen), Werkzeug (Arbeiter rekrutiert oder in einen Werkzeugplatz
    gesteckt), Soldaten (Rekrutierung), Militär (Münze für Beförderung, Rüstung angelegt), Forschung, Handel, Verlust
    (verloren, verbrannt, erobert).
  - Da beide Parameter Pflicht sind, ist die Zählung vollständig. Es gilt immer: Bestand = Summe der Zugänge −
    Summe der Verwendungen (Test und 2-h-ai-battle: 0 Abweichungen).
- **Verlauf:** Je Spielminute die Zähler der letzten 240 Minuten (4 h), danach abgeschnitten; dazu Summen seit
  Spielstart.
  - „Die letzten n Minuten“ sind die laufende Minute und die n−1 davor.
  - `GetBalance` = Produktion − Verbrauch (alle Verwendungen); andere Zugänge zählen nicht.
  - `GetConsumptionPerMinute` teilt durch die tatsächlich vergangene Zeit, am Spielstart also weniger als n Minuten.
  - Im Spielstand stehen nur Werte ungleich 0.
- **Gehilfen:** von Lagern erzeugt, und verbraucht (zu Arbeitern oder Soldaten geworden oder als Träger auf eine
  Straße gegangen; Nutzer 2026-11-13: Träger zählen mit), je Minute. Davon zu Arbeitern geworden: `helpersForJobs`
  (Spielstand 29).
- **Je Gebäudetyp** (2026-11-17, Spielstand 29): was die Arbeiter eines Gebäudetyps an der Fahne abgelegt haben
  (alle Waren) und was sie als Eingang genommen haben, je Minute (`GetProducedBy`, `GetUsedBy`).
- Freie Gehilfen und Arbeiter liefert die Momentaufnahme.
- **Expansionsliste:** `data/RTTR/gamedata/civ/ai.lua` mit `rttr:SetAIExpandingBuildings{ ... }` (Liste von
  Gebäudenamen, auch Werkstätten aus Lua), abfragbar mit `civ::TechTree::IsAIExpanding`. **Entfallen am 2026-12-14**
  (Nutzer): Jedes Gebäude darf expandierend sein. `rttr:SetAIExpandingBuildings` ist seitdem ein Ladefehler,
  `IsAIExpanding` gibt es nicht mehr.
- **Momentaufnahme** (`takeEconomySnapshot`): offene Nachfrage (angefragt, aber noch nicht geschickt). Sie umfasst:
  - Baustellen,
  - Eingänge der Gebäude, bei „eins von“ als ein Eintrag,
  - Werkzeugplätze,
  - Werkzeuge zum Rekrutieren fehlender Arbeiter,
  - Münzen nur bei Gebäuden mit erlaubten Münzen,
  - Rüstungen,
  - Expeditionen,
  - laufende Forschung,
  - fehlende Soldaten.

  Dazu Gebäudezustände je Typ: Anzahl, Baustellen, ohne Arbeiter, gestoppt, ohne Werkzeug, wartet auf Ware X,
  Produktivität. Außerdem Waren und Personen in den Lagern.
- Tests: `EconomyStatisticsSuite`.

### Stand Schritt 2: Prioritätenliste (Neufassung 2026-11-15 nach Prüfung mit dem Nutzer)

> **Ersetzt (2026-12-15):** Die Aufträge entstehen jetzt aus der Zielplanung (Abschnitt „Zielplanung“ weiter unten).
> Was dieser Abschnitt über die Entstehung der Aufträge sagt, gilt nicht mehr. Platzsuche, Regeln beim Platzieren und
> Bericht gelten weiter, soweit „Zielplanung“ nichts anderes sagt.

Code: `ai/civ/EconomyPlanner.*`, Tests `EconomyPlannerSuite`. Der Planer läuft im Zivilisationsmodus in jeder
AIJH-KI. Diese Fassung ersetzt die vom 13./14.11.: Die Prüfung am 14.11. fand Fehler gegen das Konzept, die Regeln
unten sind die Entscheidungen des Nutzers vom 14.11. abends. Überarbeitet am 17.11. nach der Prüfung vom 15.11. abends
(Entscheidungen des Nutzers vom 15.11. nachts): Produktivitätsregel entfällt, jede Regel gilt für jeden Auftrag,
Werkzeuge und Gehilfen über die Prognose.

**Grundsatz (Nutzer, 2026-11-15):** Jeder Auftrag folgt allen Regeln und Sperren, egal wie er entstanden ist. Keine
Regel wird übersprungen, außer eine Alternativregel ersetzt sie ausdrücklich (bisher nur eine: der Abbauer neben seinem
Anbauer, dort zählt die Menge in Reichweite nicht). Jeder Eingang und jeder Ausgang jedes Gebäudes steht in der
Prognose, auch bei Werkzeugherstellern.

**Einstellungen:**
- In `civ/EconomyForecast.h` (seit 2026-11-21, dieselbe Rechnung für Bauplaner und Gesamtverteilung):
  - Bilanzlänge `BALANCE_MINUTES` = 10 (Wert des Nutzers, 2026-11-21, vorher 5; auch die Zeit, in der ein neues
    Gebäude als kommend zählt).
  - Schwelle: `SURPLUS_FACTOR` = 10 × Verbrauch/min, mindestens `MIN_STOCK` = 8.
  - Einen Werkzeugvorrat (`TOOLS_IN_STOCK` = 2 je Werkzeugart) gab es bis 2026-12-31.
- In `ai/civ/EconomyPlanner.h`:
  - Rodende Holzfäller ab `CLEARING_MIN_TREES` = 8 Bäumen, Sammler anderer Vorkommen (Steinhaufen, Kartenobjekte aus
    Lua) ab `MIN_DEPOSITS_IN_REACH` = 2 Vorkommen (Wert des Nutzers, 2026-11-18, vorher 1).
  - Förster, wenn weniger als `RENEW_BELOW` = 7 Bäume in Reichweite eines dauerhaften Holzfällers stehen (Wert des
    Nutzers).
  - Faktor Baumaterial `BUILDING_MATERIAL_FACTOR` = 0,5 (Startwert des Nutzers, 2026-11-21): Anteil aller Baukosten in
    der Auswertung des Mangels (siehe „Prognose“).
  - Höchstens `MAX_ORDERS_PER_TYPE` = 5 Aufträge je Gebäudetyp gleichzeitig (auch platzierte, bis das Gebäude fertig
    ist; Nutzer, 2026-11-15).
  - Bauernhöfe und Plantagen brauchen `MIN_FIELD_NODES` = 4 Feldknoten in Reichweite (Nutzer, 2026-11-15).
  - Vorkommen und Felder um ein Gebäude werden alle `SOURCE_CHECK_GFS` = 400 GF neu gezählt.
  - Kette steckt fest nach `STUCK_MINUTES` = 9 Minuten ohne Herstellung (Wert des Nutzers, vorher 3).
  - Die Produktivitätsregel (`HIGH_PRODUCTIVITY`) entfällt (Nutzer, 2026-11-15): Die Produktivität ist ein Symptom,
    keine Diagnose.
- In `data/RTTR/gamedata/civ/ai.lua`: Expansionsliste, Grundwirtschaft, Startvorräte ohne Überschuss, Höchstzahl je
  Gebäudetyp, Lager voll.

**Benötigt und expandierend** hängen allein vom Anlass ab, nie vom Gebäudetyp (die folgende Aufzählung ist der Stand
vor 2026-12-14; seitdem gilt „Bedarf (Stand 2026-12-14)“: Benötigt sind nur Bedarf, Lager und Erneuerung, alle anderen
Anlässe sind expandierend):
- **Benötigt:** Es gibt ein gemessenes Problem, und das Gebäude ist seine Lösung. Jedes Gebäude kann benötigt sein.
  Jeder Auftrag nennt seinen Anlass (`OrderCause`, im Log nach „benötigt:“):
  - Mangel einer Warengruppe (Prognose unter 0): Erzeuger, auch als Verbraucher eines Überschusses, wenn dessen
    Produkt im Mangel ist.
  - Eingang, der einem benötigten Auftrag fehlt (Kind-Auftrag, steht über ihm). Für Baumaterial gibt es keine
    Kind-Aufträge (Nutzer, 2026-11-17): Seine Erzeuger kommen nur über die Prognose (die Baukosten der Aufträge stehen
    unter „angefragt“). Die „Grundausstattung“ (ein Erzeuger je Baumaterialgruppe) war kurz umgesetzt und ist wieder
    entfallen (Nutzer, 2026-11-17).
  - Militärgebäude (Anlass „Gebiet“, Schritt 3): siehe „Militär im Planer“.
  - Soldaten fehlen: die Waren zum Rekrutieren.
  - Gehilfen fehlen laut Prognose, Lager voll: ein Lager.
  - Der Anlass „steht still“ entfällt (Nutzer, 2026-11-15): Der Verbrauch wartender Gebäude steht in der Prognose, der
    Mangel macht die Aufträge.
  - Wenige Bäume am dauerhaften Holzfäller: ein Förster.
- **Expandierend:** Es gibt kein Problem. Nur Gebäude der Expansionsliste (eine Erlaubnis), für eine Ware im Zustand
  „normal“ oder als Verbraucher eines Überschusses mit normalem Produkt. Dazu unabhängig von der Liste die Sammler von
  Vorkommen (Holzfäller, Steinbruch, Sammler aus Lua), sobald genug Vorkommen im Gebiet sind.
- Ein expandierender Auftrag löst nie ein Problem und hat keine Rechte: kein Vorrang, kein vorbehaltenes Material, kein
  vorbehaltener Eingang, kein Abbruch von Baustellen. Fehlt ihm etwas, wandert er ans Ende.
- **Expandierende Lösungsaufträge** (Nutzer, 2026-11-15): Ein expandierender Auftrag darf Aufträge für seine eigenen
  Probleme anlegen (Eingang, Gehilfen; Baumaterial nicht mehr, Nutzer 2026-11-17). Sie gelten selbst als expandierend
  (keine Rechte, Höchstzahl gilt) und dürfen auch Gebäude außerhalb der Expansionsliste sein (z. B. ein Brunnen für eine
  expandierende Brauerei).
  Baukosten, Werkzeuge und Arbeiter expandierender Aufträge stehen unter „angefragt“, solange sie nicht blockiert sind:
  Nur darüber entstehen aus ihnen benötigte Aufträge (z. B. Brettermangel → benötigtes Sägewerk).
- **Blockierte Aufträge zählen zu nichts** (Nutzer, 2026-11-17): Ein blockierter Auftrag existiert für keine Rechnung:
  nicht in „geplant“ (Baukosten, Werkzeuge, Arbeiter, Gehilfen), nicht bei der Anzahl als anderer Auftrag, nicht bei
  der Grenze der Bauarbeiter, nicht bei „für Aufträge darüber“ der Werkzeuge und Gehilfen. Ob der Auftrag darüber
  blockiert ist, spielt keine Rolle (vorher zählte ein benötigter Auftrag nicht, wenn einer darüber blockiert war).
  Benötigte und expandierende gleich; die frühere Grenze „expandierende nur so viele, wie Bauarbeiter da sind“ entfällt.
  - **Blockiert** (Lesart von Claude, vom Nutzer bestätigt 2026-11-18): kann nicht gebaut werden, bis sich die Lage
    ändert: nicht erforscht, kein Weg, kein Bauplatz, Höchstzahl des Typs, Lager voll, Eingang fehlt oder ist für einen
    Auftrag darüber vorbehalten (expandierend).
  - **Wartet auf Ressourcen** (kein Block, im Bericht „wartet“): Baumaterial, Bauarbeiter, Werkzeug, Gehilfen, Soldaten.
    Er wird gebaut, sobald sie da sind, und zählt wie ein wartender Auftrag. Grund: Zählen auch diese nicht (wörtliche
    Lesart), sieht die Prognose den Bedarf an Baumaterial nicht mehr, sobald alle Aufträge darauf warten; es kommt kein
    benötigter Holzfäller oder Steinbruch mehr, und die Wirtschaft bleibt stehen (Messung 2026-11-18: Land 10 082 /
    10 044 statt 13 116 / 17 560 vorher, Gebäude 126 / 93 statt 240 / 319, Zufallskarte 512, 4 KI, 2 h 50).
  - Es gilt der Zustand vom vorigen Schritt; am Ende jedes Schritts wird die Prognose mit den neuen Zuständen neu
    gerechnet (der Bericht passt zur Liste). Aufträge, die beim Abarbeiten entstehen (Erzeuger eines Eingangs), werden im
    selben Schritt abgearbeitet (bis zu `MAX_LIST_PASSES` = 4 Durchgänge).
  - Weiter gelten für blockierte Aufträge nur: Ein Auftrag zählt für seinen eigenen Bedarf (sonst käme jeden Schritt
    derselbe dazu) und für die Höchstzahl je Gebäudetyp. Ein benötigter Auftrag, dem Baumaterial fehlt, behält das
    vorhandene (Regel vom 15.11.; er wartet auf Ressourcen, ist also nicht blockiert).
- **Überschreiben:** Ein benötigter Auftrag ersetzt den gleichen expandierenden (gleiches Gebäude, gleiche Ware).
- **Eine Lösung für mehrere** (Nutzer, 2026-11-15): Fehlt einem Auftrag ein Eingang und gibt es für ihn schon einen benötigten Auftrag desselben Gebäudes (für einen anderen Auftrag, aus der Statistik oder schon
  platziert), ist dieser die Lösung für beide; es kommt keiner dazu. Er steht über allen, für die er gilt (Log:
  „Woodcutter (benötigt: Eingang, für Wood für Sawmill, Charburner)“). Ersetzt die frühere Übernahme des Auftrags aus der
  Statistik. Auch ein blockierter Auftrag ohne Weg gilt für alle Bedarfe derselben Ware mit demselben Gebäude.

**Warengruppen („Bedarfsgruppen“, statt Sonderregeln für „eins von“):**
- Eine Gruppe sind die Waren, die ein Abnehmer gleichwertig nimmt: die Eingänge „eins von“ (Nahrung der Minen), ein
  Baukosten-Eintrag nach Tags, die Werkzeuge eines Platzes und einer Art (Eisen- und Kupferaxt), dazu jede Ware allein.
  Die Gruppen kommen aus den Spieldaten und aus dem, was das Spiel anfragt; im Code ist keine Ware genannt.
- **Zuteilung der Einträge** (Fehler gefunden vom Nutzer 2026-11-17, ersetzt die Vereinigungen vom selben Tag): Vorher
  zählte ein Eintrag für jede Gruppe, die alle seine Waren enthält, nicht aber für die einzelnen Waren. Holz allein sah
  das Bauen nicht und stand im Überschuss (Prognose 75), während die Baugruppe mit Holz im Mangel war; die Vereinigungen
  (z. B. Wood/Boards/Stones/Thatch/Adobe/LoamBrick) waren Gruppen, die kein Abnehmer so nimmt. Jetzt:
  - Jede Anfrage ist ein Eintrag: Waren (eine davon reicht) und Menge. Offen: was das Spiel gerade anfragt. Verbrauch:
    was die Gebäude in der Bilanzlänge verbrauchen (eine Ware oder „eins von“). Geplant: was kommende Gebäude und die
    Aufträge der Liste anfragen werden, das Werkzeug des nächsten Geologen und Spähers.
  - Jede Ware hat ihren Bestand und ihre Herstellung in der Bilanzlänge. Die Einträge werden nacheinander auf ihre Waren
    verteilt: zuerst die mit den wenigsten Waren (eine Ware allein kann von nirgends sonst kommen), bei gleicher Zahl
    offen vor Verbrauch vor geplant, geplant in der Reihenfolge der Liste. In einem Eintrag zuerst die Waren, die
    weniger andere Einträge nehmen (Adobe vor Holz für die Mauern), bei Gleichstand die, von der mehr übrig ist. Jede
    Ware zählt nur einmal.
  - Eine Ware: ihr Bestand, ihre Herstellung und was ihr zugeteilt wurde (von allen Einträgen); was ihren eigenen
    Einträgen fehlt, macht ihre Prognose negativ.
  - Eine Gruppe: Bestand und Herstellung ihrer Waren, was ihren Waren zugeteilt wurde (von allen Einträgen, auch
    anderer Gruppen), und was den Einträgen genau dieser Gruppe von keiner Ware zugeteilt werden konnte (Bericht:
    „davon bekommt keine Ware“). Ein Mangel einer kleineren Gruppe in ihr zählt nicht: Ihre anderen Waren hätten den
    Einträgen dieser Gruppe geholfen.
  - Folge: Eine Ware im Überschuss hat wirklich etwas übrig; eine Gruppe mit ihr kann dann nur im Mangel sein, wenn
    deren Einträge die Ware nicht nehmen. Es gibt nur Gruppen, die ein Abnehmer so nimmt.
- Die Materialprüfung vor dem Platzieren (`DescribeMissingMaterial`, alte KI `HasMaterialFor`) zieht die Einträge
  nacheinander vom freien Material ab: zuerst die Einträge mit den wenigsten Waren, in jedem Eintrag zuerst die Waren,
  die weniger andere Einträge nehmen (Adobe vor Holz für die Mauern). Vorher prüfte jeder Eintrag für sich: Mit 4 Holz
  galten Mauern (4) und Dach (2) als vorhanden. Ein Auftrag löst sein Problem selbst, wenn seine Kette irgendeine Ware
  eines fehlenden Eintrags macht (ein Steinbruch für fehlende Mauern), nicht nur die erste.
- Über Aufträge entscheiden nur Gruppen, die ein Abnehmer genau so nimmt („demanded“). Die Ware einer Gruppe: die
  vorher gewählte, solange sie herstellbar ist, sonst die beste (bei Werkzeugen das bessere: Tempo und Ertrag, dann
  Haltbarkeit aus `tools.lua`).

**Soldaten als Ware:** Bestand = Soldaten in den Lagern, hergestellt = rekrutiert, verbraucht = ein Soldat verlässt ein
Lager zu einem Militärgebäude (Statistik `soldiersCreated/Used`, Spielstand 28), angefragt = fehlende Soldaten der
Militärgebäude. Fehlen Soldaten, werden die Rekrutierungswaren (`SOLDIER_RECRUIT_WARES` aus den Spieldaten: Schwert,
Schild, Bier) bestellt, soweit sie nicht reichen, und ein Lager für Gehilfen, wenn keine frei sind.

**Prognose** (Nutzer, 2026-11-15; ersetzt „Bilanz negativ = Mangel“): Jede Ware, Gruppe, die Soldaten und die Gehilfen
haben einen Wert für die nächste Bilanzlänge (`BALANCE_MINUTES`, 5 Minuten):

**Prognose = (Bestand − Angefragt) + voraussichtliche Herstellung − voraussichtlicher Verbrauch**

Beträge unter 0,005 gelten als 0 (2026-11-18): Rundungsfehler der Anteile und der Herstellung je Bilanzlänge
(z. B. −30 + 29,99999) sind kein Mangel, der Bericht zeigte sie als „Mangel … Prognose 0“.

- Angefragt = offen + geplant (Korrektur des Nutzers, 2026-11-17):
  - Offen: was das Spiel anfragt und kein Lager schicken konnte (Baukosten der Baustellen ohne verbaute, gelieferte und
    bestellte Waren, Eingänge stehender Gebäude, Werkzeugplätze, Münzen, Rüstung, Forschung, Expeditionen).
  - Geplant: jede Baustelle ihre Werkzeuge und ihr Arbeiter; jeder abgeschickte Baubefehl, dessen Baustelle noch nicht
    auf der Karte steht, volle Baukosten, Werkzeuge und Arbeiter; jeder Auftrag der Liste, der nicht platziert und
    nicht blockiert ist, Baukosten, Werkzeuge und Arbeiter (benötigte und expandierende gleich); das Werkzeug des
    nächsten Geologen und Spähers, wenn keiner im Lager ist.
  - Keine Eingangsplätze (Nutzer, 2026-11-17): Was ein Gebäude verbrauchen wird, steht als Verbrauch des kommenden
    Gebäudes in der Prognose (Wert je Gebäude, sonst Arbeitszeit). Vorher zählten die Eingangsplätze der Baustellen und
    Baubefehle (ein Sägewerk 6 Holz) zusätzlich.
- Herstellung = gemessen in der letzten Bilanzlänge (was die Arbeiter der Gebäude hergestellt und an die Fahne ihres
  Gebäudes gelegt haben, auch von inzwischen abgerissenen Gebäuden; nicht, was Träger an Fahnen ablegen) + kommende
  Gebäude (Baustellen, abgeschickte Baubefehle, deren Baustelle noch nicht auf der Karte steht, Gebäude, die vor weniger
  als einer Bilanzlänge fertig wurden, anteilig; auch expandierende) voll mit dem **gemessenen Wert je Gebäude** ihres
  Typs. Aufträge der Liste stellen nichts her. Stehende Gebäude stellen nur her, was gemessen ist (kein Zuschlag für
  einen gelösten Grund).
  **Angehaltene Gebäude** (Nutzer, 2026-11-22; vom Spieler „Produktion stoppen“, auch von der alten KI, oder von der
  Gesamtverteilung, automatisch oder manuell, kein Unterschied) zählen mit ihrer vollen Arbeitskraft: In den Minuten
  der Bilanzlänge, in denen sie angehalten waren, stellen sie den Wert je Gebäude her (hochgerechnet wie die gemessene
  Herstellung, auch abgerissene). Ihr Verbrauch zählt dafür nicht: Eingänge nehmen sie erst, wenn sie wieder arbeiten.
  Beispiel (Testspiel 21.11., Seed 5, Spieler 2, 1:15): 7 Kupfersammler angehalten (Überschuss: Warenzahl 10 > 8),
  Kupfererz Prognose −2 = frei 10 + Herstellung 0,0 − Verbrauch 12,0 (neuer Bronzeschmelzer) → benötigte Kupfermine.
  Neu: mit angenommen 0,5 Erz/min je Sammler +35, Prognose 33, keine Mine. Eine Sperre „kein weiterer Auftrag eines
  Typs, solange eines angehalten ist“ gibt es nicht (Nutzer: „Overkill“).
  **Nur im Bauplaner der KI** (`EconomyForecast::Extra::countStopped`). In der Gesamtverteilung, also für „Needed“, Überschuss und
  Preise, zählen angehaltene Gebäude gar nicht: bei Menschen seit 2026-12-25 (Nutzer: „Ein Mensch braucht keine angehalten Gebäude
  in der Rechnung, Baustellen schon.“), bei einer KI seit 2026-12-31. Vorher hielt sich ein Stillstand bei der KI selbst: Stehen alle
  FirewoodSplitter, zählte ihr Firewood trotzdem als Angebot. Firewood galt als reichlich da (x0.58), war fast nichts wert, die Splitter
  machten damit Verlust und blieben angehalten, während die Siedler zu 5 % mit Wärme versorgt waren (Partie des Nutzers).
  Baustellen zählen bei einem Menschen anteilig (nächster Absatz). Beispiel:
  1 Ofen arbeitet und bringt 12 Ziegel in 10 Minuten, 2 sind angehalten, 1 ist noch 5 Minuten im Bau. KI: 12 + 12 =
  24, Mensch: 12 + 6 = 18. Mensch ist,
  wer es beim Start oder Laden der Partie war (`GamePlayer::HasStartedAsHuman`). Verlässt er eine Mehrspielerpartie,
  bleibt es dabei: Die Rechner erfahren davon zu verschiedenen Spielschritten und würden sonst verschieden rechnen. Der
  Bauplaner der KI zählt sie immer mit.
  **Baustellen anteilig** (F-223, Nutzer 2026-12-25: „Ja, am besten schon.“; nur bei einem Menschen,
  `civ::countsSitesFully`): Eine Baustelle zählt mit Herstellung und Verbrauch nur für die Zeit der nächsten 10 Minuten,
  in der sie voraussichtlich fertig ist. Beispiel: noch 4 Minuten Bau, der Holzfäller bringt 6 Stämme in 10 Minuten: 3,6
  statt 6. Restliche Bauzeit (`noBuildingSite::GetExpectedRemainingGFs`) = noch nicht gebauter Teil × das Größere aus
  üblicher Bauzeit und Alter der Baustelle. Übliche Bauzeit (`GamePlayer::GetUsualBuildTime`) = Median der letzten 10
  fertigen Gebäude des Spielers vom Setzen der Baustelle an, vor dem ersten 5 Minuten. Das Alter zählt, damit eine
  Baustelle, die seit 20 Minuten auf Material wartet, nicht jede Minute als „in 5 Minuten fertig“ gilt. Bei der KI zählen
  Baustellen voll: Sie plant danach, was sie noch bauen muss.
- Wert je Gebäude (Nutzer, 2026-11-15): was alle Gebäude des Typs in der Bilanzlänge hergestellt bzw. verbraucht haben
  ÷ die Minuten, die sie in dieser Zeit fertig und nicht angehalten standen (Nutzer, 2026-11-22: angehaltene Minuten
  sagen nichts darüber, was ein Gebäude herstellt). Gebäude mit Problemen zählen mit (ein neues trifft
  wahrscheinlich auf ähnliche Probleme), auch das Warten auf Eingang, Werkzeug oder Arbeiter. Hat noch keines
  gearbeitet oder standen sie (fast) die ganze Zeit angehalten (weniger als eine Minute übrig), gilt die Arbeitszeit.
  Beispiel: 7 Sammler, 3 davon arbeiteten je 4 Minuten und machten 6 Erz: bisher 6 ÷ 70 = 0,09/min, neu 6 ÷ 12 =
  0,5/min. Statistik je Gebäudetyp: `EconomyStatistics::GetProducedBy/GetUsedBy` (Spielstand 29), angehaltene GF je
  Typ `GetStoppedBy` (Spielstand 31; gezählt bei jeder Rechnung der Gesamtverteilung, alle 200 GF je Spieler, mit dem
  Zustand in diesem Moment, `civ::recordStoppedBuildings`).
- Verbrauch = gemessener Verbrauch als Eingang von Gebäuden + kommende Gebäude mit dem gemessenen Wert je Gebäude +
  **jedes stehende Gebäude mit einem Problem** (Eingang, Werkzeug, Arbeiter, Fahne, Straße, Felder, Vorkommen weit,
  schlechtes Werkzeug) mit dem Teil, den es laut Arbeitszeit mehr verbrauchen würde (1 − Produktivität; Nutzer,
  2026-11-15: der Verbrauch zählt immer). Gebäude ohne Problem (die Diagnose findet nichts) stehen mit ihrem gemessenen
  Verbrauch drin; vom Spieler gestoppte und erschöpfte zählen nichts dazu. Was für Bau, Werkzeug, Soldaten,
  Forschung verbraucht wird, zählt hier nicht: Es wird vorher angefragt und steht in „Angefragt“ (sonst doppelt).
- Werkzeughersteller werden gemessen wie alle Gebäude (seit 2026-11-21: Die Gesamtverteilung steuert sie, es gibt keine
  Werkzeugbestellungen der KI mehr).
- Reserviert (Nutzer, 2026-11-21): Waren unterwegs (Straßen, Fahnen) zu einem Lager oder ohne Ziel zählen zum Bestand.
  Waren unterwegs zu einem Abnehmer zählen nicht, ihre Anfrage ist nicht mehr offen.
- Gehilfen: Bestand in den Lagern, angefragt = gesuchte Arbeiter + Arbeiter der Baustellen und Aufträge, deren Beruf
  nicht frei im Lager steht, Herstellung = von den Lagern erzeugt, Verbrauch = zu Soldaten oder Trägern geworden
  (Arbeiter stehen in „Angefragt“). Statistik `helpersForJobs` (Spielstand 29).
- Weniger als eine Minute gemessen (Spielstart): Die Zahlen werden wie eine Minute hochgerechnet, nicht die ersten
  Sekunden auf die ganze Bilanzlänge.
- **Mangel:** Prognose unter 0. **Überschuss:** Prognose über der Schwelle (10 × Verbrauch/min, mindestens 8, ohne
  unverbrauchten Startvorrat). Sonst normal.
- **Auswertung des Mangels mit dem Faktor Baumaterial** (Nutzer, 2026-11-21, `BUILDING_MATERIAL_FACTOR` = 0,5): Ob eine
  Warengruppe für benötigte Erzeuger im Mangel ist, wie viel pro Minute fehlt (Anzahl, auch Regel A) und ob ein
  Mangel-Auftrag noch nötig ist, entscheidet die **bewertete Prognose**: dieselbe Rechnung, aber alle Baukosten (offen
  bei den Baustellen und Expeditionen, geplant bei den Aufträgen und abgeschickten Baubefehlen, für alle Gebäude) zählen
  mal Faktor (0 = gar nicht, 1 = voll, 0,5 = zur Hälfte).
  - Grund: Ein Erzeuger von Baumaterial verbraucht erst Baumaterial, bevor er welches liefert. Voll gezählt vergrößern
    seine Baukosten den Mangel, es kommen weitere Erzeuger, deren Kosten ihn wieder vergrößern (Spirale). Die Kette
    bricht ab, wenn Faktor × Baukosten kleiner ist als das, was der Erzeuger in einer Bilanzlänge liefert (Holzfäller:
    4–6 Baumaterial der Gruppe, gemessen 0,5–0,9 Holz/min, also 5–9 in 10 Minuten; Faktor 1 kippt bei langsamen
    Holzfällern, 0,5 nicht). Da auch die offenen Baukosten mal Faktor zählen, verschlechtert keine Baustelle die
    Auswertung (auch keine Förster-Baustelle).
  - Der Faktor bestimmt auch, wie schnell der Rückstau wartender Aufträge abgebaut werden soll: Erzeuger kommen, bis
    die Herstellung einer Bilanzlänge Faktor × Baukosten − Bestand deckt, bei 0,5 also für etwa 20 statt 10 Minuten.
    Beispiel (Seed 9, Spieler 2, 30 min): Gruppe Holz/Bretter/Steine/Adobe Prognose −44,3 bei Bestand 8, geplant 99,9,
    Herstellung 45,5; bewertet −44,3 + 0,5 × 99,9 = +5,7, kein Mangel.
  - Nur dort. Die Prognose selbst zählt alles voll: Bericht (zusätzlich „bewertet …“), Reihenfolge der Liste, Regeln
    der Liste (Eingänge, Werkzeuge, Gehilfen; die Baumaterialregel prüft das freie Material im Lager), Zustand normal
    und Überschuss (expandierende Aufträge), Eingang eines Auftrags (sonst wartete er auf einen Eingang, für den kein
    Erzeuger mehr kommt), Gesamtverteilung („die Baukosten sollen ganz normal weiter so funktionieren“, „soll keinen
    Einfluss auf die Prioritätenliste haben“: Gälte der Faktor dort, hielte die KI mehr Gebäude für baubar, deren
    Kosten den geplanten Wert wieder hochtreiben).
  - Code: `EconomyForecast::Extra::constructionShare` (Anteil in 1/10 000), `WareStatus::evaluated`,
    `evaluatedShortage`, `evaluatedMissingPerMinute`. Bewertete und volle Prognose aus einer Rechnung
    (`RecomputeStatuses` mit denselben Messwerten). Test `ShortagesAreEvaluatedWithTheBuildingMaterialFactor`.
  - Sägewerk: eine richtige Lösung für einen Baumaterialmangel (Nutzer, 2026-11-21): Die Säge hat einen Ertragsbonus
    (`outputRatio` 0,4–0,7), aus 1 Holz werden 1,4–1,7 Bretter.
  - Testspiele (Zufallskarte 512, 4 KI, 3 h, je ein Spiel; Land und Gebäude als Summe der 4 Spieler): Faktor 1 Seed 5
    Land 39 654, Gebäude 1 381, Militärstärke wächst bei 1 Spieler ab 2:30; Seed 9 Land 39 749, Gebäude 1 232, 2
    Spieler ab 2:50. Faktor 0,75: Seed 5 36 104 / 1 278, 2 Spieler ab 2:10 und 2:30; Seed 9 43 446 / 1 193, 1 Spieler
    ab 2:00. Faktor 0,5: Seed 5 30 359 / 1 182, 1 Spieler ab 2:00; Seed 9 36 984 / 1 270, 2 Spieler ab 2:50 und 3:00.
    Benötigte Holzfäller wegen Mangel (Minutenberichte) bei 1 → 0,5: 381 → 78 und 458 → 88; auf Baumaterial wartende
    Aufträge +10 bis +13 %.
- **Eingang reicht** für einen weiteren Verbraucher: Überschuss, oder die Prognose bleibt mit seinem Verbrauch (Wert je
  Gebäude) bei 0 oder darüber. Gilt für jedes Gebäude, auch Werkzeughersteller.
- Wird in einem Schritt ein Gebäude platziert, wird die ganze Prognose neu gerechnet (die Aufträge darunter sehen es).

**Anzahl** (Nutzer, 2026-11-15: mindestens ein Auftrag, so viele, bis die Prognose 0 oder positiv ist), für jeden
Anlass: Erzeuger = ⌈fehlende Menge pro Minute ÷ Wert je Gebäude⌉, jeden Schritt neu (sinkt auch). Die Prognose enthält
die kommenden und stehenden Gebäude schon.
- Fehlend: Mangel = −Prognose ÷ Bilanzlänge; Eingang eines Auftrags = sein Verbrauch (Wert je Gebäude) − Prognose ÷
  Bilanzlänge.
- Alle nicht platzierten und nicht blockierten Aufträge für Gebäude, die eine Ware der Gruppe machen, zählen mit, auch für ein anderes Produkt
  (bei einem expandierenden Bedarf auch die expandierenden). Kleinere Gruppen werden zuerst bearbeitet; ihre Aufträge
  zählen für die größeren Gruppen mit ihren Waren (sonst bestellen „Fisch/Brot/Fleisch“ und „Brot/Fleisch“ getrennt).
- Die frühere Grenze „für einen anderen Auftrag höchstens einer je Ware“ entfällt: Auch für einen Eingang kommen so
  viele, bis die Prognose 0 erreicht.
- Grenzen: Reichen die Eingänge eines Erzeugers nicht oder lassen die Prognosen seiner Werkzeuge oder der Gehilfen keinen
  weiteren zu, wartet einer; ein Gebäude des Typs, das auf einen Eingang, ein Werkzeug oder einen Arbeiter wartet, zählt
  als dieser eine. Höchstens `MAX_ORDERS_PER_TYPE` je Gebäudetyp (ein benötigter Auftrag ersetzt den gleichen
  expandierenden, der zählt dafür nicht mit). Nie mehr wartende (nicht blockierte) benötigte Aufträge als Bauarbeiter
  (über alle Anlässe gezählt; ein Auftrag je Bedarf kommt immer, er zeigt, was fehlt).
- Ein Auftrag ist erledigt, sobald sein Gebäude fertig ist. Nur ein Förster bleibt bis nach seiner Anlaufzeit.

**Diagnose jedes Gebäudes** (Nutzer, 2026-11-15; ersetzt „Gebäude unter 80 % Produktivität“): jedes Gebäude, jeder
Schritt, unabhängig von seiner Produktivität. Das erste gefundene Problem:
- gestoppt (vom Spieler, nicht untersucht),
- keine Straße an der Fahne (nur gemeldet, Straßenbau kommt später),
- kein Arbeiter (kein Lager kann einen schicken) / Arbeiter unterwegs,
- kein Werkzeug: das Gebäude arbeitet ohne Werkzeug nicht (`baseSpeed` = 0) und hat keines, das Tempo gibt (Tempo 0);
  es wartet (Nutzer, 2026-11-18),
- Eingang fehlt,
- Fahne voll (nur gemeldet),
- nichts mehr in Reichweite (erschöpft),
- Felder fehlen: Bauernhof oder Plantage mit weniger als 4 Feldknoten in Reichweite,
- Vorkommen weit entfernt: nichts in der nahen Hälfte der Reichweite (nur gemeldet),
- Werkzeugplatz leer: ein Platz ist leer, das Gebäude arbeitet aber ohne dieses Werkzeug (langsam). Nur gemeldet, es
  zählt als arbeitend (nicht als wartendes Gebäude seines Typs, als Werkzeughersteller mit Kapazität); der Platz bestellt
  sein Werkzeug selbst (Nutzer, 2026-11-18),
- schlechtes Werkzeug: ein Werkzeug ist schlechter als das beste seines Platzes.

Reaktion: Eingang, Werkzeug, Arbeiter über die Prognose (der Verbrauch stehender Gebäude zählt, ihre Werkzeuge und
Arbeiter sind angefragt). Schlechtes Werkzeug: Das bessere wird zusätzlich angefragt, wenn die Prognose seiner Art einen
weiteren zulässt; das Gebäude nimmt es beim Bruch des alten aus dem Lager (Materialpriorität des Spiels). Felder fehlen:
Ein neuer Bauernhof bzw. eine neue Plantage kommt nur an einen Platz mit mindestens 4 Feldknoten. Im Bericht steht je
Gebäudetyp, wie viele Gebäude welches Problem haben.

**Werkzeuge** (Nutzer, 2026-11-15: mit der Wirtschaft verknüpft; jedes Gebäude mit Werkzeugplatz, unabhängig von
`baseSpeed`):
- Werkzeuge sind Waren mit Prognose. Gruppen: alle Werkzeuge einer Art (Eisen- und Kupferaxt), eines Werkzeugplatzes,
  ein einzelnes Werkzeug (z. B. als Forschungskosten).
- Angefragt zählt auch, was kommende Gebäude und alle Aufträge der Liste brauchen werden (die Werkzeuge der Plätze; das
  Werkzeug zum Rekrutieren des Arbeiters nur, wo der Beruf noch eines braucht).
  So entsteht der Mangel, bevor das Gebäude fertig ist.
- **Regel für jeden Auftrag:** Die Prognose jedes Werkzeugs, das das Gebäude zum Arbeiten braucht, muss mit ihm (und
  allen geplanten Werkzeugen der Baustellen und der Aufträge darüber) 0 oder mehr bleiben. Der Vorrat je Art ist für
  neue Gebäude da und sperrt sie nicht. Ein Werkzeughersteller rechnet die Werkzeuge, die er selbst machen würde, seit
  11.12. nicht mehr mit (Kreis, Abschnitt „Sackgassen erkennen und ausweichen").
  Sonst wartet der Auftrag („Werkzeug fehlt: Saw (Prognose …)“); der Werkzeugmangel bestellt die Werkzeuge und, wenn
  die Hersteller es nicht schaffen, weitere Hersteller.
- **Zum Arbeiten gebraucht** (Nutzer, 2026-11-18; Werkzeuge sind sonst nur ein Bonus): das Werkzeug zum Rekrutieren des
  Arbeiters (wo der Beruf eines braucht); bei der Werkzeugreform nur, wenn das Gebäude ohne Werkzeug nicht arbeitet
  (`baseSpeed` = 0), und dann ein Werkzeug irgendeines Platzes, das Tempo gibt (`speed` > 0; Tempo = `baseSpeed` +
  `speed` der Werkzeuge). Bei mehreren Plätzen: „Werkzeug fehlt: PickAxe (…) oder WoodenBucket (…)“. Ein Gebäude mit
  `baseSpeed` > 0 wartet nie auf Werkzeug. Die übrigen Werkzeuge (alle Plätze, auch die von Gebäuden mit
  `baseSpeed` > 0) zählen weiter als geplant und angefragt, ihre Hersteller kommen über die Prognose
  (`EconomyGraph::GetWorkTools`, `CheckToolsAndHelpers`). Dieselbe Regel gilt für „kann fertig arbeiten“ (höchstens ein
  wartender Auftrag je Typ) und für die Erreichbarkeit der Waren (`CivAI`: ein Platz genügt, vorher alle).
- Werkzeuge werden nicht bestellt (seit 2026-11-21): Ein Werkzeugmangel ist ein Mangel wie jeder andere, seine
  Hersteller kommen über „Anzahl“. Gebäude mit mehreren Produkten zählen nach Regel A (Abschnitt „Gesamtverteilung“).
- Gebäude mit mehreren Produkten dürfen expandierend kommen (Expansionsliste), aber nicht, solange ihre Gebäude
  schaffen, was alle ihre Produkte brauchen (Regel A ohne Mangel).

**Sortierung der Liste:**
1. Benötigte, die ihr eigenes Problem lösen, dann alle anderen benötigten, dann expandierende.
2. Benötigte: die Stufen der Grundwirtschaft (`ai.lua`), dann alle anderen. Darin Werkzeughersteller, Lager für
   Gehilfen und bei vollem Lager zuerst, dann nach der Prognose dessen, wofür sie sind (die niedrigste zuerst).
3. Expandierende (Nutzer, 2026-11-15): nur nach der Wirtschaft, keine Stufen, keine andere Regel. Wert = Prognose des
   Produkts; bei Verbrauchern (Prognose des Produkts − Prognose der Eingänge) ÷ 2, in Stück. Der kleinste Wert zuerst:
   Ein schwaches Produkt und ein Überschuss am Eingang schieben nach oben, ein knapper Eingang nach unten.
Ein Auftrag für einen anderen steht nie unter ihm.

**Abarbeitung:**
- Ein benötigter Auftrag, dem Baumaterial fehlt, behält das vorhandene in jedem Schritt (nicht nur im ersten). Er bearbeitet
  seine unerfüllte Regel in jedem Schritt (Bauarbeiter, Gehilfen): Ist seine Lösung weggefallen, wird sie neu bestellt.
  Für fehlendes Baumaterial bestellt er nichts (Nutzer, 2026-11-17).
- Löst er sein eigenes Problem, bekommt er das Material vor allen anderen; steckt die Kette 3 Minuten fest, werden
  Baustellen außerhalb der Kette ohne verbautes Material abgebrochen, nicht aber Baustellen benötigter Aufträge.
- Vorbehaltene Eingänge, Kind-Aufträge nur wenn alle Eingänge herstellbar, Höchstzahl je Gebäudetyp nur für
  expandierende Aufträge (benötigte ignorieren sie).
- Kein Bauplatz für einen Erzeuger: Stehen schon welche, ist der Weg nicht gesperrt (sie machen die Ware), es kommt nur
  keiner dazu. Wieder versucht, wenn sich das Gebiet ändert oder etwas erforscht wird.
- Blockierte Aufträge: nicht erforscht → bei neuer Forschung; kein Weg → jeden Schritt geprüft; kein Bauplatz → bei
  mehr Land oder weniger Gebäuden.

**Holzfäller und Förster:** Rodende Holzfäller und Förster stehen nie so, dass sich ihre Radien überschneiden (Abstand
größer als Radius des rodenden Holzfällers + Radius des Försters, in beide Richtungen): Der Förster würde den Wald
nachpflanzen, und der rodende Holzfäller würde nie abgerissen. Dauerhafte Holzfäller dürfen überall stehen, auch im
Bereich rodender; ihr Förster darf dort nicht hin, sie stehen dann still, bis der rodende abgerissen ist (Absicht des
Nutzers). Ein Förster ist benötigt, wenn weniger als 7 Bäume in Reichweite eines dauerhaften Holzfällers stehen. Einer
je Holzfäller zur Zeit; lassen die Prognosen seiner Werkzeuge oder der Gehilfen keinen weiteren zu, wartet einer, sonst
gilt die Grenze je Gebäudetyp.

**Rodender Holzfäller wird dauerhaft** (Nutzer, 2026-11-18): Hat ein fertiger rodender Holzfäller weniger als 7 Bäume
in Reichweite (`CLEARING_UPGRADE_BELOW`, Wert des Nutzers, 2026-11-18, vorher 5) und steht in der Liste ein benötigter Förster für einen Holzfäller (Anlass
„erneuert“, noch nicht platziert, nicht durch Forschung blockiert), wird dieser rodende Holzfäller dauerhaft (Befehl
„rodend“ aus) und bekommt den Förster. Von mehreren rodenden bekommt ihn der nächste zum ursprünglichen Holzfäller des
Försters; hat der Förster noch keinen Holzfäller mit Bauplatz, der nächste zu einem Lager, und der Auftrag dieses
Holzfällers ohne Bauplatz entfällt. Der Förster steht danach neben dem umgewandelten Holzfäller (Anlass „für den
Holzfäller (x,y) (rodend, jetzt dauerhaft)“), der ursprüngliche Holzfäller wartet auf den nächsten Förster. Logzeile
„rodender Holzfäller (x,y) wird dauerhaft, bekommt den Förster …“. Bis der Befehl ausgeführt ist, zählt der Holzfäller
schon als dauerhaft.

- **Offen (Nutzer, 2026-11-18, noch nicht umgesetzt):** Ein rodender Holzfäller wird nur dauerhaft, wenn sich ein
  Förster innerhalb seiner Reichweite platzieren lässt. Lässt sich keiner platzieren, bleibt er rodend.

**Eltern-Auftrag folgt sofort** (Nutzer, 2026-11-15; ohne eine Regel zu überspringen): Steht die Baustelle eines für
ihn platzierten Eingangs-Erzeugers, zählt sie voll in der Prognose, und der Auftrag wird im selben Schritt neu geprüft.
Reicht die Prognose seines Eingangs, folgt er sofort, möglichst nah an der Baustelle; reicht sie nicht, kommen weitere
Erzeuger, bis die Prognose 0 erreicht. Weitere Eingänge desselben Auftrags kommen nah an den ersten. Solange ein Auftrag
auf eine solche Baustelle wartet, plant die KI alle 20 GF (`FOLLOW_UP_GFS`), unabhängig vom Schwierigkeitsgrad.

**Platzwahl** (Nutzer, 2026-11-17: die Regeln vom 15.11., besser umgesetzt; die Plätze der alten KI gelten für den
Planer nicht mehr, nur die unten genannten Sperren bleiben). Gründe des Fehlschlags vom 15.11.: Der höchste Punktwert über
bis zu 8 Suchzentren gewann, größere Vorkommen (bis 40 Punkte) schlugen die Nähe (30 bzw. 20); Förster kamen mit dem
Code der alten KI an das Lager statt an den Holzfäller; Lager hatten keine Abstandsregel.
- **Anker**, zuerst in dieser Reihenfolge, je im Radius 15 (`SEARCH_RADIUS`): der vorgegebene Punkt (Förster an
  seinem Holzfäller, Abbauer neben seinem Anbauer), die Baustelle eines für den Auftrag platzierten Eingangs, bei
  verarbeitenden Gebäuden die drei Partner, die am nächsten an einem Lager stehen (Erzeuger eines Eingangs, Abnehmer des
  Produkts, Gebäude und Baustellen). Baumaterial-Erzeuger (Produkt steht in Baukosten) ankern nicht an Partnern.
  Danach die Gebäude mit Gebiet (Hauptquartier, Häfen, Militärgebäude), jedes in seinem Militärradius: zusammen
  decken sie das ganze Gebiet ab, für alle Gebäudetypen (Nutzer, 2026-11-18; vorher die Lager im Radius 15, Lager im
  Radius 25, Militärgebäude nur für Abbauer und Lager; Testpartie des Nutzers vom 18.11.: 7 gültige Bauplätze für einen
  Bauernhof lagen 21–28 vom nächsten Lager). Das nächste an einem Lager zuerst (kurze Wege; Claude, vorher reihum ab
  wechselndem Anker: im Vergleich mehr Land und früher Militärstärke). Bis zu 8 Anker je Schritt
  (`SEARCHES_PER_STEP`), die Suche geht im nächsten Schritt beim nächsten Anker weiter.
- **Nähe geht vor:** Gesucht wird vom Anker nach außen. Der nächste Platz, der alle Regeln erfüllt, legt die Entfernung
  fest; nur Plätze bis `PLACE_BAND` = 2 weiter kommen in Frage. Unter ihnen entscheiden die Vorlieben des Nutzers:
  Vorkommen in Reichweite (Abbauer, bis 40), −10 je Gebäude gleichen Typs in der Nähe (Abbauer doppelte Reichweite,
  sonst 8), −0,5 je Feld Abstand zum nächsten Partner (verarbeitende Gebäude). Gleich: der nächste am Anker.
  Plantagen dürfen bis zu 10 Knoten weiter weg, wenn ihre Pflanze dort mehr Ernte bringt (seit 2026-12-26, Abschnitt
  „Wachstum nach Klima“, Regel 10).
- **Regeln für jeden Platz:** erreichbar, eigenes Gebiet, Bauplatzgröße, Abstand zur Grenze außer Militär (11.11.),
  nicht an einem Hafenplatz, nicht auf Feldern und möglichen Feldplätzen von Plantagen; Mindestmenge in Reichweite
  (rodender Holzfäller 8 Bäume, dauerhafter Abbauer einer Quelle mit Erneuerer `RENEW_BELOW`, sonst 1); Bauernhof und
  Plantage mit mindestens 4 Feldknoten; rodender Holzfäller nicht im Bereich eines Försters; Köhler nicht im Bereich
  eines Försters (Radius Köhler + Förster, in beide Richtungen, wie bei rodenden Holzfällern; Nutzer 2026-11-17).
- **Sperren der alten KI, die bleiben** (`AIPlayerJH::IsPlaceAllowed`): Jäger erreicht mindestens 9 Tiere (ohne die
  Sperre „kein Jäger im Radius 14“); Steinbruch und Fischer erreichen ihre Steine und Fische; Lager 15 von anderen
  Lagern entfernt; Bauernhof Pflanzfläche ≥ 85, Köhler ≥ 86 und genug Bauplätze ringsum.
- **Entfallen** (Nutzer, 2026-11-17): höchstens 2 Holzfäller je Förster, Walddichte 8 % für Holzfäller ohne Förster (es
  gilt die Mindestmenge), Förster-Regeln der alten KI (die ersten 4 ohne Wald, ab dem 5. kein Förster/Köhler im Radius 8,
  Sägewerk und Lager im Radius 8), alle Sägewerk-Regeln, der steigende Mindestwert für Steinbrüche.
- Förster für einen Holzfäller: in dessen Reichweite, beste Pflanzfläche, nicht im Bereich rodender Holzfäller und
  Köhler (`AIPlayerJH::FindForesterPosition`).

**Militär im Planer** (Schritt 3, Nutzer 2026-11-17): Der Planer entscheidet, wann, wo und welche Militärgebäude gebaut
werden. Truppen, Angriffe, Münzen und Abriss bleiben bei der alten KI; sie baut im Zivilisationsmodus keine
Militärgebäude mehr (`AIPlayerJH::AddMilitaryBuildJob`).
- **Wann** (Anlass „Gebiet“, `OrderCause::Territory`):
  - Ein Auftrag findet keinen Bauplatz: ein Militärgebäude für ihn, benötigt für einen benötigten, expandierend für
    einen expandierenden. Für einen Weg ohne Bauplatz (der Auftrag geht, der nächste Weg wird versucht) gilt es, solange
    der Weg gesperrt ist.
  - Die Quelle eines Wegs liegt nur außerhalb des Gebiets (auf der Karte vorhanden, z. B. „nicht im Gebiet: Lehm“):
    benötigt, wenn der Bedarf benötigt ist, sonst expandierend. Gilt, solange der Bedarf besteht und die Quelle nicht im
    Gebiet ist.
  - Sonst ein expandierendes Militärgebäude (ohne Rechte, sortiert wie expandierende Aufträge nach der Prognose der
    Ware, für die seine Zielregion am meisten zählt). Immer nur eines, das noch nicht platziert ist.
  - Platzierte Militäraufträge bleiben bis zum fertigen Gebäude in der Liste: höchstens `MAX_ORDERS_PER_TYPE` je Typ
    mit ihren Baustellen. Die Grenze der alten KI von 20 Baustellen und das Freihalten von Material fürs Militär
    entfallen; es gelten dieselben Regeln wie für jeden Auftrag (Material, Bauarbeiter). Dazu die Regel der alten KI:
    je Militärbaustelle (mit der neuen) ein Soldat frei in den Lagern („keine Soldaten frei“).
- **Wo:** Regionen der Karte (8 × 8), deren Mitte höchstens `MAX_TERRITORY_DISTANCE` = 24 von einem eigenen
  Militärgebäude oder Lager liegt und keinem anderen Spieler gehört. Wert = Σ Knappheit × Menge außerhalb des Gebiets
  (je Quelle auf die größte Menge normiert) + Land (1 für ein Gebäude ohne Bauplatz, 0,25 beim Expandieren) − 0,5 ×
  Entfernung ÷ 24 − 1 je feindliches Militärgebäude in der Nähe. Knappheit aus der Prognose (Nutzer: niedriger
  Prognosewert = hohe Knappheit): (8 − Prognose) ÷ 8, ab 8 null. Für einen Bedarf zählt nur seine Quelle (ohne Quelle:
  Land). Die besten Regionen der Reihe nach (bis 4 je Suche): über Land erreichbar, Platz an der Grenze am nächsten
  Punkt des Gebiets (`FindPositionForBuildingAround` der alten KI, Grenzland).
- **Welcher Typ:** wie die alte KI an diesem Punkt (`AIConstruction::ChooseMilitaryBuilding`), der kleinste, wenn dafür
  kein Platz oder kein Material da ist. Geplant werden die Kosten des kleinsten.
- Bericht: „Barracks (benötigt: Gebiet für Storehouse, kein Bauplatz, Ziel (x,y))“, „(expandierend: Gebiet, für Wood,
  Ziel …)“, „… Lehm nur außerhalb“.

**Vergleich Schritt 3** (Zufallskarte 512 × 512 des Kartengenerators, 4 KI, 3 h, `ai-battle --random-map 512
--map-seed 5|9`; vorher = `5f33424b`, Militär der alten KI). Kleine Karten und 2 h sagen wenig (Nutzer, 2026-11-17: die KI
lebt so lange vom Startvorrat oder kämpft schon), wichtig ist, ab wann die Militärstärke wächst und um wie viel.

| Kartenzufall 5 / 9 | vorher | Schritt 3 |
|---|---|---|
| Land nach 30 min | 9 752 / 7 393 | 4 719 / 4 726 |
| Land nach 1 h | 13 611 / 7 966 | 6 793 / 4 726 |
| Land nach 2 h | 26 385 / 25 796 | 13 070 / 8 801 |
| Land nach 3 h | 34 790 / 38 888 | 23 592 / 22 707 |
| Gebäude / Militärgebäude nach 3 h | 488 / 181, 563 / 201 | 368 / 133, 392 / 136 |
| Förster nach 3 h | 22 / 30 | 24 / 24 |
| Militärstärke (Statistik) | 52 bei allen, 3 h lang | 52 bei allen, 3 h lang |
| Rechenzeit je Schritt (Mittel / Spitze) | 2,1 ms / 16–99 ms | 2,8–3,1 ms / 31–36 ms |

- Mit denselben Regeln für alle Aufträge wächst das Gebiet nur halb so schnell: Die expandierenden Militäraufträge
  stehen am Ende der Liste, die benötigten Aufträge behalten das wenige Baumaterial (z. B. 5 im Lager, 15 benötigte
  Aufträge, keiner vollständig). Weniger Land heißt weniger Bäume und Steine. Die alte KI hielt Material für das nächste
  Militärgebäude vor den expandierenden Aufträgen frei.
- Die Militärstärke wächst in keiner Fassung: Die Soldaten aus dem Startvorrat reichen 3 h für alle Besatzungen, die
  Soldaten sind nie knapp, also wird nie rekrutiert.

**Vergleich Korrektur der Rechnung** (2026-11-18: Zuteilung der Einträge, keine Eingangsplätze, blockierte Aufträge
zählen nicht; Zufallskarte 512 × 512, 4 KI, `--random_init 7`, Summe der 4 Spieler; vorher = `27d993dd`):

| Kartenzufall 5 / 9 | vorher | neu |
|---|---|---|
| Land nach 30 min | 4 637 / 4 891 | 5 903 / 5 233 |
| Land nach 1 h | 5 825 / 4 891 | 7 380 / 5 401 |
| Land nach 2 h | 9 629 / 9 140 | 12 885 / 11 030 |
| Land nach 2 h 50 | 13 116 / 17 560 | 20 224 / 17 886 |
| Gebäude nach 2 h 50 | 240 / 319 | 373 / 335 |
| Militärstärke | 208 durchgehend | 208 durchgehend (207 am Ende bei 5) |

- Wörtliche Lesart (auch auf Material wartende Aufträge zählen nicht): 10 082 / 10 044 Land, 126 / 93 Gebäude.
- `tools/checkEconomyLog.py`: im Log des Nutzers vom 17.11. 178 Überschüsse in einer Mangelgruppe, in den neuen Läufen
  keine Widersprüche.
- Die Militärstärke wächst weiter nicht (keine Rekrutierung, Soldaten nie knapp): offene Frage an den Nutzer.

**Vergleich Abbauer je Vorkommen und rodende Holzfäller** (2026-11-18; gleiche Karten und Einstellungen; vorher =
`8acc348`):

| Kartenzufall 5 / 9 | vorher | neu |
|---|---|---|
| Land nach 30 min | 5 903 / 5 233 | 6 152 / 5 362 |
| Land nach 1 h | 7 380 / 5 401 | 10 424 / 8 455 |
| Land nach 2 h | 12 885 / 11 030 | 25 534 / 21 618 |
| Land nach 2 h 50 | 20 224 / 17 886 | 34 793 / 31 073 |
| Gebäude nach 2 h 50 | 373 / 335 | 539 / 496 |
| Abbauer, nach weniger als 3 min abgerissen | 27 / 11 | 0 / 2 |
| Militärstärke | 208 (207 am Ende bei 5) | 208 durchgehend |

- Rechenzeit je Schritt im Mittel 2,9 → 3,6 ms. Die Spitzen (bis etwa 190 ms) kommen aus der Platzsuche der alten KI
  für den Jäger (`AnimalsInRange` mit Wegsuche je Tier, schon vorher so); sie zählt jetzt zuerst die Tiere und sucht
  Wege nur, wenn genug da sind (gleiches Ergebnis).
- `tools/checkEconomyLog.py`: keine Widersprüche.

**Vergleich Werkzeug nur als Bonus** (2026-11-18: ein Gebäude wartet nur auf Werkzeug, wenn es ohne nicht arbeitet;
Zufallskarte 512 × 512, 4 KI, 3 h, Startwaren „viel“ (`--wares alot`), `--random_init 7`, Spieldaten und Konstanten des
Nutzers vom 18.11.; vorher = `390ac0e`; neu mit der Rundung der Prognose):

| Kartenzufall 5 / 9 | vorher | neu |
|---|---|---|
| Land nach 30 min | 9 473 / 9 001 | 6 700 / 7 314 |
| Land nach 1 h | 15 479 / 16 922 | 13 371 / 12 695 |
| Land nach 2 h | 41 340 / 44 870 | 25 588 / 23 830 |
| Land nach 3 h | 56 051 / 63 302 | 43 049 / 55 365 |
| Gebäude nach 3 h | 870 / 966 | 1 347 / 1 560 |
| Militärstärke nach 3 h (Start 416) | 349 / 416 | 607 / 494 |
| Militärstärke wächst ab | nie / nie | 1 h 30 / 1 h 50 |
| Berichte „wartet: Werkzeug fehlt“ | 5 234 / 5 473 | 224 / 309 |
| Rechenzeit je Schritt im Mittel | 7,1 / 8,7 ms | 6,4 / 6,5 ms |

- Vorher warteten vor allem LoamPit und die Sammler (WoodenBucket), SpinningMill (WoodenSpindle), Förster und
  Holzfäller, alle mit `baseSpeed` 25. Jetzt warten nur noch Gebäude mit `baseSpeed` 0
  (Farm, Hunter, TinCollector, Goldmine, Slaughterhouse, Mint).
- Bis 1 h im Mittel weniger Militärbaustellen (2,7 / 2,4 statt 3,1 / 3,4): Die Wirtschaftsaufträge, die nicht mehr
  warten, stehen in der Liste über den Militäraufträgen und nehmen das Baumaterial. Daher bis 2 h weniger Land.

**Vergleich Platzsuche im ganzen Gebiet** (2026-11-18; Spieldaten und Konstanten des Nutzers vom 18.11. abends, u. a.
`UNITS_PER_HARVESTER` 32; vorher = `30efd3d`):

| Zufallskarte 512, 4 KI, `--wares alot`, Kartenzufall 5 / 9 | vorher | neu |
|---|---|---|
| Land nach 1 h | 14 467 / 15 503 | 12 532 / 12 561 |
| Land nach 2 h | 32 778 / 39 564 | 28 904 / 35 666 |
| Land nach 3 h | 63 062 / 63 811 | 54 425 / 59 570 |
| Gebäude nach 3 h | 1 620 / 1 771 | 1 598 / 1 746 |
| Militärstärke nach 3 h (Start 416) | 541 / 441 | 546 / 511 |
| Militärstärke wächst ab | 2 h 10 / 2 h 40 | 1 h 10 / 2 h |

| Karte der Testpartie des Nutzers, 8 KI, nach 1 h / 1 h 30 | vorher | neu |
|---|---|---|
| Land | 29 126 / 47 554 | 24 864 / 38 433 |
| Bauernhöfe | 51 / 110 | 80 / 119 |
| Köhler | 2 / 11 | 7 / 27 |
| Schlossereien | 0 / 0 | 0 / 7 |

- Reihum ab wechselndem Anker statt „nächstes am Lager zuerst“: Land nach 3 h 49 980 / 59 476, Militärstärke wächst
  ab 2 h / 2 h 20.
- Weniger Land: Die Wirtschaftsaufträge finden öfter einen Platz und nehmen das Baumaterial vor den Militäraufträgen.
- Rechenzeit je Schritt im Mittel 7,0 / 7,3 → 6,2 / 7,1 ms.

**Anbauer und Abbauer** (Nutzer, 2026-11-15): Findet ein benötigter dauerhafter Abbauer keinen Platz mit genug Vorkommen
in Reichweite, wird zuerst ein Anbauer für ihn beauftragt (Erneuerer der Quelle: Förster, Plantage aus Lua ohne Produkt;
Anlass „erneuert“, Kind des Abbauers, steht über ihm). Steht dessen Baustelle, kommt der Abbauer direkt daneben (nächster
Platz in Reichweite des Anbauers, Log „neben (x,y)“). Dort zählt die Menge in Reichweite nicht, alle anderen Regeln gelten
(Material, Bauarbeiter, Grenze). Der Anbauer erneuert danach um diesen Abbauer
(kein zweiter während seiner Anlaufzeit). Findet auch der Anbauer keinen Platz: kein Bauplatz für diesen Weg.

**Höchstzahl Abbauer je Vorkommenmenge** (Nutzer, 2026-11-18; gilt für alle Ressourcen auf der Karte: Bäume,
Steinhaufen, Kartenobjekte wie Kupfer, Zinn, Obsidian, Torf, Lehm, Erze und Fische): Jeder Abbauer bekommt höchstens
16 Einheiten (`UNITS_PER_HARVESTER`, für alle Quellen gleich; Wert des Nutzers, vorher 8) der Vorkommen in seiner Reichweite. Ein Knoten, den k andere
Abbauer derselben Quelle erreichen (stehende, Baustellen und im selben Schritt platzierte), zählt mit Menge / (k + 1).
Ein Platz ist nur gültig, wenn die so geteilte Menge mindestens 16 erreicht; teilt kein anderer Abbauer die Knoten,
genügt eine Einheit. Bäume, Steinhaufen und Kartenobjekte zählen nur, wenn der Arbeiter sie vom Platz aus zu Fuß
erreicht (Weg höchstens 20 Schritte, wie beim Arbeiter). Mengen: Baum 1, Steinhaufen und Kartenobjekte Größe + 1, Erz
und Fisch die Menge auf dem Knoten. Neben seinem Erneuerer (Anlass „neben (x,y)“) gilt die Regel nicht.

Ursache der Abbauer, die nie arbeiteten (Replay des Nutzers vom 18.11.: 16 Sammler, meist CopperCollector, ohne
einen Arbeitsgang nach etwa 5 min abgerissen): Bei den meisten hatten andere Sammler das Vorkommen während des Baus
abgebaut (im Mittel 2,1 Sammler derselben Art in Reichweite), bei einem war das Vorkommen nicht erreichbar (von
Granit umschlossen). Ein Spiel mit 8 KI auf der Karte und mit den Spieldaten des Nutzers (1 h 40) danach: kein Sammler
ohne Arbeitsgang, im Mittel 1,5 Sammler derselben Art in Reichweite.

**Bericht** (Log „ECONOMY“, jede Spielminute):
- „Mangel ohne eigenen Auftrag“: warum ein Mangel keinen Auftrag hat, z. B. „gedeckt: fehlen 1,8/min,
  andere Aufträge 1 (je 1,3/min)“ oder „Woodcutter: kein Bauplatz, es kommt keiner dazu (4 stehen)“.
- Am Auftrag: Eingänge ohne eigenen Auftrag und warum (Nutzer, 2026-11-18), z. B. „Charburner … wartet: Eingang fehlt:
  Grain – ohne eigenen Auftrag: Grain: Farm: kein Bauplatz, es kommt keiner dazu (5 stehen)“. Ein Eingangsauftrag ohne
  Bauplatz wird entfernt, sein Weg ist gesperrt, bis sich Gebiet oder Forschung ändern; der Grund stand vorher nur in
  „Mangel ohne eigenen Auftrag“ (Mangel der Ware), nicht am wartenden Auftrag.
- Jede Ware im Mangel und Überschuss mit ihrer Prognose: „Prognose −21 = frei −27 + Herstellung 15,0 − Verbrauch 8,9“.
  Zugeteilte Teile von Einträgen mehrerer Waren sind keine ganzen Zahlen (eine Nachkommastelle). Bei Gruppen „davon
  bekommt keine Ware X“: was den Einträgen genau dieser Gruppe fehlt.
- Prüfung der Logs: `tools/checkEconomyLog.py <log>` sucht Widersprüche (Formel, frei, Überschuss einer Ware in einer
  Mangelgruppe).
  Eigener Abschnitt „Werkzeugmangel“ je Werkzeuggruppe.
- „Zuletzt abgerissen“: Abbauer, die die alte KI wegen „nichts mehr in Reichweite“ abreißt, mit Anlass, Vorkommen beim
  Platzieren und Zeit mit Arbeiter (auch als eigene Logzeile).
- „Gehilfen“: die Prognose der Gehilfen wie bei den Soldaten.
- „Baustellen“: Militär (alte KI) und Wirtschaft mit dem Material, das sie noch brauchen, ohne Straße, ohne Material
  unterwegs.
- „Probleme“: je Gebäudetyp die Zahl der Gebäude mit jedem Problem der Diagnose.
- „offen: neu, im nächsten Schritt“: im Schritt entstanden (z. B. ein Kind-Auftrag). „offen: suche Bauplatz“: die Suche
  (8 Lager/Militärgebäude je Schritt) geht im nächsten Schritt weiter.
- Ein „eins von“-Eingang nennt die ganze Gruppe („Eingang fehlt: Fish/Meat/Bread“).

**Vergleich zur Prognose** (Karte und Einstellungen aus dem Replay des Nutzers vom 15.11., 8 KI; vorher = `4623c4e`):

| | vorher | neu |
|---|---|---|
| Berichte mit Holzmangel, 40 min, Zufallswert 7 / 11 | 205 / 180 | 24 / 46 |
| davon ohne benötigten Holzfäller | 53 / 43 | 4 / 6 |
| Mangel-Einträge mit über 100 im Lager, 2 h | 243 | 0 |
| Berichte „Förster blockiert: Werkzeug fehlt“, 2 h | 3 604 | 657 |
| Berichte „Werkzeug fehlt“ insgesamt, 2 h | 5 401 | 2 098 |
| Abgerissene Abbauer, 2 h | 1 091 | 632 |
| Land nach 40 min (Summe 8 Spieler), Zufallswert 7 / 11 | 35 417 / 34 340 | 33 331 / 33 260 |
| Gebäude nach 40 min | 677 / 683 | 657 / 694 |
| Land / Gebäude nach 2 h (Zufallswert 7) | 55 908 / 1 803 | 55 050 / 2 427 |
| Forschung nach 2 h (Ø Technologien) | 22,8 | 22,8 |
| Rechenzeit je Schritt (Mittel, 2 h) | 2,0 ms | 1,8 ms |

- Land und Gebäude streuen stark (ein bis zwei Läufe, Krieg der alten KI).
- Seltene Spitzen bis 45 ms (Platzsuche mit Bewertung über 8 Mittelpunkte).

**Vergleich zur Fassung vom 17.11.** (7 Karten wie unten, je 2 KI, 3 Zufallswerte = 42 Spieler, 2 h; Spieldaten und
Konstanten des Nutzers vom 15.11. in beiden Fassungen; vorher = `a4a1803`):

| | vorher | neu |
|---|---|---|
| Land nach 1 h / 2 h | 156 674 / 179 005 | 154 353 / 175 398 |
| Gebäude nach 1 h / 2 h | 4 143 / 6 532 | 4 149 / 5 533 |
| Militärgebäude nach 2 h | 2 090 | 2 059 |
| Spieler unter 1000 Land nach 2 h | 4 | 1 |
| Forschung (Ø Technologien) | 15,4 | 15,7 |
| Schlossereien nach 2 h (je Spieler) | 488 (11,6) | 115 (2,7) |
| Eisenschmelzen / Kohleminen / Eisenminen nach 2 h | 335 / 387 / 240 | 142 / 191 / 118 |
| Mühlen / Waffenschmieden nach 2 h | 335 / 82 | 123 / 43 |
| Holzfäller / Förster / Sägewerke nach 2 h | 679 / 343 / 262 | 731 / 472 / 296 |
| Bauernhöfe / Steinbrüche nach 2 h | 317 / 288 | 405 / 325 |

- Neue Fassung, je Bericht (Spieler und Minute): Sägewerke ohne Säge 0,18, Holzfäller ohne Axt 0,52, Eisenschmelzen ohne
  Tiegel 0,07; Bauernhöfe mit zu wenig Feldern 1,8.
- Mit den Spieldaten vom 17.11. (`cb4411e`) läuft der Planer fehlerfrei; die Wirtschaft ist kleiner (längere
  Arbeitszeiten). Beobachtet: Die Baustellen der Militärgebäude der alten KI belegen zeitweise fast das ganze Baumaterial
  (51 von 52); expandierende Aufträge (rodende Holzfäller) kommen dann lange nicht dran. Klärt sich mit Schritt 3.

**Prüfen auf der Karte eines Spiels:** `ai-battle --from-replay <datei.rpl> --ai aijh ...` nimmt Karte und Einstellungen
(Addons, Ziel, Startwaren) aus einer Aufzeichnung und spielt sie mit KI-Spielern. Ein Replay lässt sich nicht genau
nachspielen: Die alte KI würfelt mit echtem Zufall. Das Addon „Gebäude ohne Rohstoffe abreißen“ wird in `ai-battle`
abgeschaltet (es gilt nur für den lokalen Spieler, den es dort nicht gibt).

**Vergleich** (7 Karten, je 2 KI, je 3 Zufallswerte = 42 Spieler, gegen die Fassung vom 14.11., `7f59ed0`):

| | vorige Fassung | neu |
|---|---|---|
| Land nach 1 h | 161 762 | 164 799 |
| Gebäude nach 1 h | 3 684 | 4 147 |
| Militärgebäude nach 1 h | 1 234 | 1 222 |
| Forschung nach 1 h (Ø Technologien) | 11,6 | 12,8 |
| Land nach 2 h | 182 223 | 184 749 |
| Gebäude nach 2 h | 5 088 | 4 895 |
| Militärgebäude nach 2 h | 2 642 | 1 982 |
| Spieler unter 1000 Land nach 2 h | 6 | 10 |

- Karten: GreenPlains, Bergstrasse, DerGrosseSee, Hochebene, AufBreiter, TueranTuer, Landstr; Zufallswerte 7, 11, 23;
  Addon nur Zivilisationsmodus. Nach 2 h entscheidet oft der Krieg (Vorherrschaft): Die Ergebnisse streuen stark.
- Weniger Militär nach 2 h: Das Militär baut noch die alte KI; der Planer hält ihr Material nur vor den expandierenden
  Aufträgen frei, die benötigten (jetzt mehr) kommen davor.
- Rechenzeit (Release): im Mittel unter 1,5 ms je Schritt, Spitzen bis 26 ms; Liste höchstens 67 Einträge.

**Notprogramm** (Nutzer, 2026-11-17): Im Zivilisationsmodus gibt es kein Notprogramm. Es lieferte Bretter und Steine nur an
Holzfäller und Sägewerke, sobald Bretter oder Steine ≤ 10 waren und kein Sägewerk stand; mit den Baukosten nach Tags
(Holz, Lehmziegel, Stroh) war es fast immer aktiv und hielt alle anderen Baustellen an. Außerdem versucht eine
Baustelle mit „eins von“-Kosten jetzt die anderen Waren, wenn eine nicht geschickt werden kann
(`GamePlayer::OrderWare`).

**Offen:**
- Das Militär der alten KI verbrauchte das Baumaterial (bis 20 Baustellen, Material vor den expandierenden Aufträgen
  freigehalten). Mit Schritt 3 entschieden; Ergebnis siehe „Vergleich Schritt 3“.
- Förster: In den Testspielen vom 17.11. hatte kein Spieler einen Förster. Förster kommen nur für dauerhafte
  Holzfäller, die nur bei Holzmangel benötigt werden; mit den Baukosten nach Tags deckt meist ein Steinbruch die
  Baumaterialgruppe, die Holzfäller sind rodend.
- Forschung (Schritt 4, nach dem Militär): wählt das Spiel für die KI (`civ::chooseResearchForAI`), seit 05.12. mit
  Vorrang für die Forschung nach Bedarf (L6, „Korrekturen der Planung").
- Mangel eines Zwischenprodukts, dessen Endprodukt im Überschuss liegt: bewusst keine Regel (Nutzer, 2026-11-15).
- Umbau der Eingänge nach Tags (ein Eingang je Tag, mehr als 3, Mischen).

### Korrekturen der Planung (Stand 2026-12-05)

> **Ersetzt (2026-12-15):** Die Aufträge entstehen jetzt aus der Zielplanung (Abschnitt „Zielplanung“ weiter unten).
> Was dieser Abschnitt über die Entstehung der Aufträge sagt, gilt nicht mehr. Platzsuche, Regeln beim Platzieren und
> Bericht gelten weiter, soweit „Zielplanung“ nichts anderes sagt.

Analyse: `claude/analyse-2026-12-05-ki-alternativen.md` (Projektdokument). Freigegeben vom Nutzer am 05.12.; L4 und L5
abgelehnt (ersetzt durch „Sackgassen erkennen und ausweichen", unten), L8 (Kupferwerkzeuge) wartet auf eine Lösung des
Nutzers, L10 offen.

- **L1 – Holzfäller ohne Regel A.** Der Holzfäller hat seit den Baumarten ein Produkt je Holzart, wählt es aber nicht
  (er bringt das Holz des gefällten Baums). `IsMultiProduct` gilt nur für Gebäude, die ihr Produkt wählen; Gebäude
  mit Quelle „Bäume" fallen heraus. Vorher galt jeder Holzbedarf als „gedeckt" durch die Kapazität der stehenden
  Holzfäller, und für einen fehlenden Holz-Eingang (Köhler, ObsidianWorkshop, WoodWorkshop) kam nie ein Holzfäller.
  Ein Eingangsplatz mit mehreren Waren (z. B. „Wood" des Köhlers) ist ein Bedarf an allen seinen Waren: Leistung eines
  Holzfällers dafür = Summe seiner gemessenen Herstellung dieser Waren, Bedarf = Verbrauch des Gebäudes von allen
  Waren des Platzes minus Prognose der Gruppe ÷ Bilanzlänge. Der Bericht nennt bei Regel A den gerechneten Wert
  („gedeckt: fehlen 0.2/min, nach Regel A 0/min (stehende Metalworks)").
- **L2 – Probelauf mit der Platzregel der Sammler.** Für Sammler einer Quelle auf der Karte (Bäume, Steinhaufen,
  Kartenobjekte, Erz, Fisch) prüft `CheckWay`, ob ein weiterer im Gebiet etwas bekäme: ein Knoten der Quelle, den kein
  Sammler erreicht, oder geteilte Anteile (Einheiten ÷ (Sammler + 1)) von zusammen mindestens `UNITS_PER_HARVESTER`.
  Sonst wie „kein Bauplatz": stehen schon welche, ist der Weg nicht blockiert, aber es kommt keiner dazu; steht keiner,
  ist er blockiert („kein freies PeatDeposit (1 Knoten im Gebiet, 2 Sammler erreichen sie)"). Liegt mehr davon
  außerhalb: Militärauftrag „nur außerhalb". Gilt auch für die Sammler nach Vorkommen (`AddDepositOrders`). Gezählt je
  Quelle einmal je Planungsschritt (nach jedem platzierten Gebäude neu), nur in den Regionen mit der Quelle.
- **L3 – Kapazität eines Auftrags zählt einmal.** Ein Auftrag zählt für einen Bedarf nur mit dem Teil seiner Leistung,
  den andere Bedarfe in diesem Planungsschritt noch nicht bekommen haben (`outputUse_`). Seine Produkte teilen sich
  eine Kapazität (bei wählbaren Produkten seine Kapazität über alle, sonst die Summe seiner Herstellung); Nebenprodukte
  entstehen nebenbei und werden nicht geteilt. Zuerst bekommt ihn der Bedarf, für den er bestellt ist. Beispiel:
  Bronzeworks 1.1/min, Schaufeln fehlen 1.4/min → für Beile und Sensen bleibt nichts, sie bekommen ihren eigenen Weg
  (ObsidianWorkshop).
- **L6 – Forschung nach Bedarf.** Hat ein benötigter Bedarf (Mangel, Eingang eines benötigten Auftrags, Soldaten) keinen
  Weg, auf dem ein Gebäude dazukommen kann, merkt der Planer die Erzeuger vor, die nur nicht erforscht sind
  (Dringlichkeit: Prognose des Bedarfs). `GetResearchWanted` nennt die Technologien, die sie freischalten, oder deren
  erste erforschbare Voraussetzung, die dringendste zuerst. `AIPlayerJH::CheckResearch` erforscht sie vor allen
  anderen und wechselt eine laufende Forschung, die keinem Bedarf dient (der Fortschritt bleibt). Eine
  Bedarfsforschung wird nur gegen eine andere bezahlbare Bedarfsforschung gewechselt. Bericht: „Forschung nach Bedarf:
  Mint (Prognose −6); erforschen: currency".
- **L7 – Aufräumen bei Gruppen.** Hat ein Gruppenmangel wieder einen Weg, entfallen alle „kein Weg"-Aufträge dieses
  Mangels, auch für andere Waren der Gruppe.
- **L9 – Überschuss-Verbraucher, die die Ware selbst herstellen** (Regel des Nutzers): Ein Gebäude, das die Ware im
  Überschuss als Produkt oder Nebenprodukt (Technologie erforscht) herstellt, ist kein Verbraucher dafür: kein Auftrag,
  ein vorhandener „verarbeitet X" entfällt, „nutzt einen Überschuss" im Probelauf und die Sortierung expandierender
  Aufträge zählen einen solchen Eingang nicht. Bericht: „Überschuss ohne Verbraucher: ReedSeed (ReedFarm stellt ReedSeed
  selbst her)".
- **L11 – Volle Fahne.** Ein stehendes Gebäude mit voller Fahne zählt in der Prognose nicht mit seinem Verbrauch nach
  Arbeitszeit (gilt auch für die Gesamtverteilung).

### Sackgassen erkennen und ausweichen (Stand 2026-12-11)

> **Ersetzt (2026-12-15):** Die Aufträge entstehen jetzt aus der Zielplanung (Abschnitt „Zielplanung“ weiter unten).
> Was dieser Abschnitt über die Entstehung der Aufträge sagt, gilt nicht mehr. Platzsuche, Regeln beim Platzieren und
> Bericht gelten weiter, soweit „Zielplanung“ nichts anderes sagt.

Konzept: `claude/konzept-2026-12-05-problemloesung.md` (Projektdokument), vom Nutzer am 11.12. freigegeben: Sackgasse
nur über die Abhängigkeiten, ohne Zeitgrenze (F-79); kein Überbrücken mit schlechterem Werkzeug, solange die bessere
Kette läuft, nur bei einer Sackgasse ausweichen (F-80); Kupferbeil erst mit der Lösung des Nutzers für Schaufeln und
Sensen (F-81). Ziel: Die KI bleibt nicht stehen, wenn sie einen Auftrag nicht erfüllen kann, sondern erkennt es selbst
und sucht einen anderen Weg.

**Ablauf je Planungsschritt** (`EconomyPlanner::Step`):
1. `CheckDeadEndRetry`: Vermerke, deren Ursache weg ist, fallen weg (Regel 5).
2. `CreateOrders` und `ProcessList` wie bisher; Wege mit Vermerk gelten für ihren Bedarf als blockiert.
3. `AnalyzeProgress` (nach der Liste): was vorankommt (Regel 1), was feststeckt, Vermerke (Regeln 2 bis 4). Die
   Ausweichwege bestellt der Bedarf im nächsten Schritt (eine Reaktionszeit später, bei „hart" 1 s). Abweichung vom
   Konzept: Dort sollte innerhalb eines Schritts wiederholt werden. Ein zweiter Durchgang der Liste würde Baumaterial
   doppelt festhalten; die Analyse erfasst ohnehin alle Stufen einer Kette auf einmal.

**Woran ein Auftrag wartet** (`Order::wait`, gesetzt bei jeder Bearbeitung): kann gebaut werden; Baustelle eines
Auftrags für ihn unterwegs; Eingang einem Auftrag darüber vorbehalten; Aufträge für ihn (Erzeuger seiner Eingänge,
Förster, Militärgebäude); Eingang fehlt (die Bedarfe seiner Eingänge); eine Regel (Baumaterial, Bauarbeiter, Gehilfen,
Werkzeug, Forschung, Soldaten); kein Weg; kein Bauplatz. Stehende Gebäude, die warten (Eingang fehlt, kein Werkzeug,
kein Arbeiter), sind ebenfalls Knoten.

**Regel 1 – läuft:** Zuerst läuft nichts; dann wird wiederholt alles auf „läuft" gesetzt, dessen Bedingung erfüllt ist,
bis sich nichts mehr ändert. Ein Auftrag läuft, wenn alle seine Gründe laufen; ein Bedarf, wenn eine seiner Lösungen
läuft. Endpunkte:
- läuft: platziert; kann gebaut werden; Baustelle unterwegs; Vorbehalt (steckt der Auftrag darüber fest, gibt er den
  Eingang frei); Baumaterial oder Werkzeug, wenn eine Ware des Eintrags in der Bilanzlänge hergestellt wurde oder ein
  laufender Auftrag sie herstellt; Baumaterial, dessen Kette das Gebäude selbst angehört (es bekommt das Material vor
  allen anderen, `MarkSelfSolving`); Gehilfen bzw. Soldaten, wenn welche entstehen; Forschung, wenn die laufende
  Forschung zum Gebäude führt (auch über Voraussetzungen).
- läuft nicht: kein Weg, kein Bauplatz ohne Militärgebäude dafür, Bedarf ohne laufende Lösung.
- Lösungen eines Bedarfs: seine eigenen Aufträge (auch platzierte), die ihm angerechneten anderer Bedarfe (L3), „es
  fehlt nichts" bzw. stehende Gebäude mit mehreren Produkten schaffen es (Regel A), bei „ein X wartet schon" die
  wartenden Aufträge und Gebäude des Typs, bei „höchstens 5 Aufträge je Gebäudetyp" die Aufträge des Typs, ein
  Militärgebäude für eine Quelle nur außerhalb, die Forschung zu einem Erzeuger. Ein Bedarf ohne Eintrag in diesem
  Schritt (die Gruppe ist nicht im Mangel) läuft, außer ein Eingang im Kreis.
- Eine langsame Kette ist keine Sackgasse: Ein Bedarf läuft auch, wenn eine seiner Waren in der Bilanzlänge hergestellt
  wurde (gemessen). Beispiel: 7 SpinningMills stehen, es passt keine weitere hin, Garn fehlt weiter. Sie stellen Garn
  her, die wartende CordageShop bekommt es langsam. Stellen die stehenden Erzeuger nichts her (z. B. Köhler ohne Holz),
  läuft der Bedarf nicht.

**Aussicht (Regel 3):** Was nicht läuft, hat Aussicht, wenn darunter ausgewichen werden kann: ein anderer Weg für eine
Ware des Bedarfs ohne Vermerk, auf dem ein Gebäude dazukommen kann (nicht der Weg einer Lösung, die feststeckt), ein
nicht erforschter Erzeuger, den der Spieler erforschen kann, ein Militärgebäude zu einer Quelle außerhalb, oder eine
Lösung mit Aussicht. Ein Auftrag hat Aussicht, wenn alle seine Gründe sie haben. Baumaterial und Werkzeug haben
Aussicht, wenn kein Mangel diese Waren enthält (die Prognose bestellt die Erzeuger, sobald sie fehlen) oder ein solcher
Mangel Aussicht hat. **Kreis:** Ein Auftrag zählt dabei nie auf die Bedarfe, für die er selbst die Lösung ist (die
Metalworks wartet auf Zangen, die nur sie herstellen würde). Dafür entfällt die alte Regel „Ein Werkzeughersteller
rechnet die Werkzeuge mit, die er selbst machen wird" (Abschnitt „Werkzeuge"): Er wartet nur auf Werkzeuge, ohne die er
gar nicht arbeitet.

**Regel 4 – feststecken:** Ein benötigter Auftrag, der nicht läuft (`Order::deadEnd`), hält im nächsten Schritt nichts
fest: kein Baumaterial (`KeepMaterial`), keine Eingänge (`keptInputs_`), keine Werkzeuge und Gehilfen; er zählt für
keinen anderen Bedarf als Lösung. Seine Anfragen (Baukosten, Werkzeuge) bleiben in der Prognose, damit deren Erzeuger
bestellt werden. Ein Auftrag ohne Aussicht steckt fest: Sein Weg (Gebäude, Ware) bekommt einen Vermerk für seinen Bedarf
und für die Bedarfe, für die er angerechnet war; er selbst und seine nicht platzierten Aufträge entfallen, platzierte
Gebäude bleiben. Nicht für Aufträge, die nur zeigen, warum ein Mangel keinen Weg hat (ihr eigener Weg ist im Probelauf
blockiert). Hat ein Bedarf keine Aussicht, bekommen auch die Wege seiner wartenden Gebäude („ein X wartet schon") und
der Aufträge der Höchstzahl einen Vermerk. Stehende Gebäude ohne Aussicht zählen nicht als „ein X wartet schon".

**Vermerk** (`DeadEnd`): Bedarf (Mangel einer Gruppe, Ware für Soldaten; ein Eingang je **Gebäudetyp** des Verbrauchers,
nicht je Auftrag: Er gilt für jeden Auftrag des Typs und bleibt, wenn der Auftrag entfällt), Gebäude, Ware, Ursache
(Kette), Bedingungen für den Neuversuch. `RankProducersFor` und `ChooseWare` mit Bedarf behandeln vermerkte Wege als
blockiert; die nächste Ware der Gruppe bzw. des Eingangsplatzes kommt dran, sonst Forschung (L6) oder Militärgebäude.
Stecken alle Wege eines Mangels fest, gibt es keinen Auftrag; der Bericht nennt ihn unter „unlösbar".

**Regel 5 – Neuversuch** (ohne Zeitgrenze, jeden Schritt): Ein Vermerk fällt weg, sobald
- eine Ware eines fehlenden Eintrags (Baumaterial, Werkzeug) oder eines Bedarfs darunter dazukommt (hergestellt,
  zurückerstattet, ins Lager gelegt; gezählt seit Spielbeginn, verglichen mit dem Stand beim Vermerk),
- Gehilfen bzw. Soldaten entstehen,
- ein Bedarf darunter wieder einen Weg ohne Vermerk hat, auf dem ein Gebäude dazukommen kann. Fällt ein Vermerk unten
  weg, fallen so die darüber. Der Probelauf prüft dabei jeden Schritt auch „kein Bauplatz" (nach einer Änderung des
  Gebiets wird der Weg wieder versucht, wie bisher), „kein freies Vorkommen", „nicht im Gebiet" und „nicht erforscht",
- bei einem Auftrag ohne Bauplatz und ohne Militärgebäude dafür bzw. ohne Weg zu seiner eigenen Ware: das Gebiet sich
  ändert oder Gebäude abgerissen werden; bei „nicht erforscht": etwas erforscht wurde.
Bei „ein X wartet schon" und „höchstens 5 Aufträge je Gebäudetyp" gelten die Bedingungen der wartenden Gebäude und
Aufträge dieses Typs.
Dann gilt die normale Reihenfolge wieder (besseres Werkzeug zuerst): Die nicht platzierten Aufträge des Ausweichwegs
(nach dem Vermerk für den Bedarf bestellt, auf einem anderen Weg, ohne platzierten Auftrag darunter) entfallen.

**Bericht:** Abschnitt „Sackgassen: N Aufträge kommen nicht voran (halten nichts fest), M wartende Gebäude ohne
Aussicht, K Vermerke" mit den Zeilen „unlösbar: Mangel X: Kette", „neuer Vermerk: Bedarf: Gebäude (Ware) – Kette" und je
Vermerk „Bedarf: Gebäude (Ware), seit GF … – Kette". In der Liste steht bei einem Auftrag, der nicht vorankommt, „[kommt
nicht voran]". Beispiel: „Mangel Wood: Woodcutter (Wood) – Woodcutter ← Forester ← kein Shovel hergestellt".

### Bedarf (Stand 2026-12-14)

> **Ersetzt (2026-12-15):** Die Aufträge entstehen jetzt aus der Zielplanung (Abschnitt „Zielplanung“ weiter unten).
> Was dieser Abschnitt über die Entstehung der Aufträge sagt, gilt nicht mehr. Platzsuche, Regeln beim Platzieren und
> Bericht gelten weiter, soweit „Zielplanung“ nichts anderes sagt.

Konzept: `claude/konzept-2026-12-14-bedarf.md` (Projektdokument), vom Nutzer am 14.12. mit „Schreib den Code.“
freigegeben. Die Zielebene (T43) ist verworfen: Es gibt keine Ziele, nur Aufträge.

**Begriffe.**
- **Bedarf:** Eine Warengruppe hat Bedarf, wenn sie verbraucht oder verplant wird und nicht herstellbar ist. Der
  Lagerbestand zählt nicht. Beispiel: 200 Bretter im Lager, eine Baustelle braucht Bretter, kein Sawmill steht → Bedarf
  an Brettern, ein benötigtes Sawmill.
- **Herstellbar:** Ein fertiges Gebäude des Planers, das die Ware herstellt, hat eine dieser Diagnosen: arbeitet,
  von der Gesamtverteilung angehalten (vom Spieler angehalten zählt nicht, F-105), Werkzeugplatz leer, schlechtes
  Werkzeug, Vorkommen weit, wenige Felder, Fahne voll. Eine Ware, die mit einer anderen zusammen entsteht, ist herstellbar, wenn ihr Gebäude so
  herstellbar ist und seine Technologie erforscht ist (`ProducesWare`). „Fahne voll“ und „wenige Felder“ zählen als
  herstellbar (Entscheidung von Claude: Das Gebäude stellt her, nur langsamer). Bei keine Straße, kein Arbeiter,
  Arbeiter unterwegs, kein Werkzeug (Grundgeschwindigkeit 0) und Eingang fehlt ist es **trotzdem herstellbar, wenn das
  Gebäude in der Bilanzlänge mindestens eine Ware hergestellt hat** (Nutzer, 2026-12-15, F-111: „arbeitet“ heißt
  arbeitet gerade oder hat in den letzten 10 Minuten etwas hergestellt; gemessen mit `WorkTimeMeasure`). Beispiel: Eine
  SpinningMill hat vor 3 Minuten Yarn hergestellt und wartet jetzt auf Fasern: Yarn bleibt herstellbar, kein Bedarf.
  Nicht herstellbar: erschöpft (nichts mehr in Reichweite), sonst die genannten Diagnosen ohne hergestellte Ware.
- **Hergestellt** (Nutzer): Eine Ware gilt als hergestellt, wenn das Gebäude sie an seine Fahne legt (wie die
  Statistik zählt). Der Bedarf fragt nicht „hergestellt“, sondern „herstellbar“.

**Quellen des Bedarfs** (`EconomyPlanner::ComputeNeeds`, je Planungsschritt nach der Prognose), je Minute über die
Bilanzlänge (`BALANCE_MINUTES`):
- offene Baukosten der Baustellen, Warenkosten der laufenden Forschung, verplante Baukosten der Aufträge und der
  bestellten Baustellen (Baukosten zählen voll, nicht mit `BUILDING_MATERIAL_FACTOR`);
- Verbrauch der Gebäude, Baustellen, bestellten Baustellen und Aufträge je Eingangsplatz (Gruppe des Platzes).
  Arbeitende Gebäude, Baustellen und Aufträge mit `UsedPerBuilding`, wartende Gebäude (keine Straße, kein Arbeiter,
  Arbeiter unterwegs, kein Werkzeug, Eingang fehlt) nach Arbeitszeit. Angehaltene, erschöpfte Gebäude und Gebäude mit
  voller Fahne zählen nicht. Ein Eingang, den das Gebäude selbst herstellt (Selbstversorger, z. B. CornFarm und
  CornSeed), zählt nicht;
- Soldaten: freie Plätze der Militärgebäude (`openSoldiers`) + Militärbaustellen + bestellte Militärbaustellen +
  geplante Militäraufträge (je mit ihrer Soldatenzahl) + Reserve `SOLDIER_RESERVE` = 16, je Soldat 1 Ware jeder
  Rekrutierungsware (Bier, Schwert, Schild);
- Werkzeuge zum Rekrutieren: nur für Berufe, die ohne ihr Werkzeug nicht rekrutiert werden (mit Werkzeugreform:
  Bauarbeiter/Hammer, Planierer/Schaufel, Geologe/Hammer, Späher/Bogen), je fehlender Person (`jobsWanted`, beim
  Bauarbeiter auch je Auftrag, der an der Regel „kein Bauarbeiter“ wartet).

**Kein Bedarf:** Werkzeugplätze und Werkzeugvorrat (die Gebäude arbeiten ohne Werkzeug), Wissensmedien, Münzen und
Rüstungen (Nutzer, F-103), Gehilfen (Lager stellen sie her).

**Menge und Anzahl.** Je Bedarfsgruppe so viele Aufträge, wie die Menge je Minute verlangt: ⌈Rest ÷ Leistung je
Gebäude⌉. Erzeuger, die es schon gibt (fertige Gebäude, Baustellen, bestellte Baustellen), zählen mit ihrer Leistung ab
(je Gebäude das Größere aus Leistung nach Arbeitszeit und gemessener Leistung). Es gelten weiter die Grenze der
Bauarbeiter und `MAX_ORDERS_PER_TYPE` = 5.

**Pflicht und kein Zwang** (Nutzer: „so viele wie der Bedarf verlangt, aber kein Zwang“).
- Der erste nicht platzierte Bedarfsauftrag einer Gruppe (kleinste Nummer) ist Pflicht (`Order::mandatory`), solange
  es keinen Erzeuger gibt (`NeedHasProducer`: nicht erschöpfte Gebäude, Baustellen, bestellte Baustellen, platzierte
  Bedarfsaufträge). Er bekommt wie bisher Militärgebäude, Forschung und Lösungsaufträge.
- Weitere Bedarfsaufträge kommen nur, wenn sie jetzt gebaut werden können. Sie fallen weg (`DropOptional`, im Bericht
  „Ohne Zwang weggefallen“) bei: nicht erforscht, kein Bauplatz, kein Weg zu einem Eingang. Für sie gibt es kein
  Militärgebäude und keine Forschung. Bis sich Land oder Forschung ändern, kommt kein weiterer dazu (`needCaps_`).
- Lager voll (Nutzer, F-104) bleibt ein benötigter Pflichtauftrag.
- **Erneuerung (Förster und andere Erneuerer aus Lua), Nutzer 2026-12-15, F-110:** Nur der erste Erneuerer-Auftrag
  eines Typs ist benötigt und Pflicht, und nur solange der Spieler keinen Erneuerer dieses Typs hat (fertig, Baustelle
  oder platziert; `IsFirstRenewerOrder`). Alle weiteren sind expandierend: keine Vorrechte, Höchstzahl je Gebäudetyp nach
  Fläche, ohne Bauplatz nur ein expandierendes Militärgebäude. Die Arten werden in jedem Schritt neu verteilt
  (`UpdateRenewalKinds`): Fällt der benötigte weg, wird der älteste nicht platzierte benötigt; wird ein Erneuerer
  platziert, werden alle nicht platzierten expandierend. Beispiel: 6 Holzfäller mit wenigen Bäumen, kein Förster → der
  erste Förster-Auftrag ist benötigt und Pflicht, die anderen 5 expandierend. Ein platzierter expandierender Erneuerer
  bleibt wie ein benötigter in der Liste, bis er eine Bilanzlänge gearbeitet hat (sonst bekäme sein Sammler im nächsten
  Schritt den nächsten). Ein Erneuerer für einen Sammler ohne Bauplatz (Kind dieses Auftrags) hat dessen Art.
- **Ein Bedarfsauftrag zählt für alle Bedarfsgruppen, die sein Gebäude herstellt** (Nutzer, 2026-12-15, F-112):
  Beispiel Armory, die IronSword und IronShield herstellt: Der Bedarf an Schwertern bestellt eine Armory, der Bedarf an
  Schilden zählt diese Armory mit (mit dem, was ein Gebäude von seinen Waren nach Arbeitszeit herstellt) und bestellt
  keine zweite. Ist der Auftrag blockiert (z. B. kein Weg zu Iron), zeigt er für beide Bedarfe, warum. Pflicht ist nur
  der älteste dieser Aufträge (für beide Gruppen zusammen, `HasSharedNeedOrder`); verlangt die Menge mehr Armories,
  kommen weitere ohne Zwang (sie fallen weg, wenn sie jetzt nicht gebaut werden können). Im Bericht: „… aus dem Bedarf an
  IronSword stellt es mit her“.

**Ende des Bedarfs (Antwort A).** Ein Bedarfsauftrag gilt nur, solange seine Gruppe Bedarf hat. Wird die Ware
herstellbar, fallen die nicht platzierten Bedarfsaufträge weg; platzierte (Baustellen) bleiben und werden fertig gebaut.
Danach entscheidet die alte Logik nach Verbrauch und Produktion (expandierend).

**Benötigt und expandierend.**
- Benötigt: Bedarf, Lager voll, Erneuerung; ein Militärauftrag hat die Art des Auftrags, für den er ist.
- Expandierend: alle anderen Anlässe (Mangel, Eingang, Soldaten, Gehilfen, Expansion, nach Vorkommen). Ihre
  Lösungsaufträge sind expandierend, außer Bedarf. Die Höchstzahl je Gebäudetyp nach Fläche gilt für sie.
- Ein expandierender Auftrag kann Bedarf erzeugen (Nutzer): Er verplant Baukosten und Eingänge. Ist ein Eingang nicht
  herstellbar, legt `ProcessOrder` sofort einen Bedarfsauftrag für ihn an (Kind des Auftrags).
- **Vergrößerung (Anlass „Expansion“) nur, wenn die Eingänge des Gebäudes reichen** (Nutzer, 2026-12-15, F-111),
  `InputsSuffice`. Das gilt für beide Wege einer Vergrößerung: für eine Ware im normalen Zustand (`AddExpandingOrder`)
  und für einen Verbraucher eines Überschusses (`ResolveSurplus`: der Überschuss reicht, seine anderen Eingänge müssen
  reichen, sonst kommt der nächste Verbraucher in Frage). Ein Vergrößerungsauftrag, dessen Eingänge nicht mehr reichen,
  fällt weg (`IsCauseValid`). Beispiel: Kitchen braucht Water und Firewood, Firewood ist im Überschuss, Water ist knapp
  oder nicht herstellbar → keine Kitchen zur Vergrößerung (sie stünde nur da und wartete auf Water).
- **„Ein X wartet schon“ und Vergrößerung zählen Gebäude, die auf Eingang warten, nach der Messung**
  (`CountWaitingBuildings`, `WaitsForInput`, Nutzer 2026-12-15, F-111): Ein Gebäude wartet auf Eingang, wenn seine
  Produktivität der Bilanzlänge unter `WAITING_BELOW_PRODUCTIVITY` = 50 % liegt und mindestens die Hälfte der Zeit, die
  an der Soll-Arbeitszeit fehlt, Wartezeit auf Eingänge war. Beispiel: Soll 10 min, Ist 4 min (40 %), 4 der 6 fehlenden
  Minuten auf Eingänge gewartet → wartet auf Eingang; Fahne 5 min voll und 1 min auf Eingänge gewartet → wartet nicht
  auf Eingang. Mit weniger als 1 Minute Soll-Arbeitszeit (gerade erst besetzt) entscheidet der Augenblick („Eingang
  fehlt“). Kein Werkzeug und kein Arbeiter zählen weiter nach dem Augenblick.
- Für die Eingänge eines Bedarfsauftrags fehlt ein Eingang nur, wenn er weder reicht noch herstellbar ist
  (`NeedInputSuffices`): Wie viel kommt, regeln Verbrauch und Produktion.

**Spielregel Baumaterial** (nur im Zivilisationsmodus, `GamePlayer::MayTakeFromWarehouses`): Ein Verbrauchergebäude
(`nobUsual`) bekommt eine Ware, die auch Baumaterial ist, aus den Lagerhäusern nur, wenn danach für jeden
Baukosten-Eintrag mit dieser Ware (über alle Gebäude, `Content::GetCostEntriesWith`) noch mindestens 1 passende Ware in
allen Lagerhäusern zusammen liegt. Baustellen bekommen auch das letzte Stück. Beispiel: 1 Stein im Lager, eine Pottery
verbraucht Steine → sie bekommt ihn nicht; 2 Steine → sie bekommt einen.

**Bericht.** „Bedarf:“ je Gruppe (Menge je Minute, Zahl der Aufträge, ob einer Pflicht ist), „Bedarf ohne eigenen
Auftrag“, „Ohne Zwang weggefallen“, „Mangel (Verbrauch und Produktion, expandierend)“; in der Liste „Pflicht“.
„Auslastung (10 min):“ je Gebäudetyp die gemessene Produktivität mit Soll- und Ist-Arbeitszeit in Minuten, wie viel
Prozent der Soll-Arbeitszeit Eingänge fehlten und wie oft, die hergestellten Waren und wie viele Gebäude nach
`WaitsForInput` auf Eingang warten. Beispiel: „SpinningMill (4): 38 % (Soll 36.0 min, Ist 13.7 min), Eingänge fehlten
55 % (21-mal), 14 Waren, 3 wartet auf Eingang;“.

### Produktivität: Soll- und Ist-Arbeitszeit (Stand 2026-12-15, F-111)

Vorher maß das Spiel die Produktivität als Anteil der Zeit, in der der Arbeiter nicht „nicht arbeitete“, gemittelt über
7 × 400 GF (etwa 2,3 Minuten). Angehaltene Gebäude (vom Spieler oder der Gesamtverteilung) zählten als nicht arbeitend,
ein neues Gebäude begann mit der halben mittleren Produktivität seines Typs, und der Wert sprang mit kurzen Wartezeiten.
Der Planer entschied „steht still“ nur nach dem Augenblick (Diagnose). Nutzer: „Produktivität wird im Spiel seltsam
gemessen und liegt oft daneben. … Dazu sollte am besten die Soll-Arbeitszeit mit der Ist-Arbeitszeit verglichen werden
und auch ob die Inputs reichen bzw. wie oft sie fehlen.“

Jetzt misst jedes Gebäude mit Arbeiter (`WorkTimeMeasure`, gespeichert in `nobUsual`, Spielstand-Version 40) je
Spielminute der letzten Bilanzlänge (10 Minuten: die laufende Minute und die 9 davor):
- **Soll-Arbeitszeit:** Zeit, in der das Gebäude arbeiten sollte: Sein Arbeiter ist da, und weder der Spieler noch die
  Gesamtverteilung hat es angehalten.
- **Ist-Arbeitszeit:** Zeit davon, in der ein Arbeitsschritt lief (vom Beginn des Schritts mit Warten, Arbeit, Gang
  nach draußen bis zum Ablegen der Ware an der Fahne).
- **Wartezeit auf Eingänge:** Zeit davon, in der es nicht arbeiten konnte, weil die Waren für einen Arbeitsschritt
  fehlten (auch eine Plantage ohne Saatgut, die nichts zu ernten findet), und **wie oft** das anfing.
- **Andere Wartezeit:** Fahne voll, kein Werkzeug, nichts in Reichweite, kein Platz zum Pflanzen (Soll, aber kein Ist).
- **Hergestellte Waren:** an die Fahne gelegt (alle Waren).
- **Produktivität = Ist-Arbeitszeit ÷ Soll-Arbeitszeit**, alle 400 GF neu berechnet. Seit 2026-12-29 zählt davon nur, was
  etwas gebracht hat (siehe unten). „Nichts mehr in Reichweite“ setzt sie wie bisher auf 0.

**Nur Erfolg zählt (Nutzer, 2026-12-29).** Anlass: Ein ResinTapper stand auf 100 % und hatte nichts hergestellt. Die Gesamtverteilung
hatte ihn angehalten, weil genug Resin da war. Ohne Soll-Arbeitszeit blieb der letzte Wert für immer stehen, und kein
Fenster sagte, dass er angehalten ist. Jetzt gilt:
1. **Produktivität = (Ist-Arbeitszeit − vergebliche Arbeitszeit) ÷ Soll-Arbeitszeit.** Vergeblich ist ein Arbeitsschritt,
   von dem der Arbeiter ohne Ware heimkommt, vom Beginn des Schritts bis er wieder im Haus ist. *Beispiel:* Der Fischer
   arbeitet 10 Minuten ohne Pause, aber 4 davon gehören zu Gängen ohne Fisch: 60 %.
2. **Ohne Soll-Arbeitszeit ist sie 0**, ebenso bei einem neuen Gebäude bis zur ersten Messung. Ein Gebäude, das 10 Minuten nichts
   hergestellt hat, zeigt also nie 100 %. (Nur im Zivilisationsmodus. Förster und andere, die keine Ware herstellen,
   zählen ihre Arbeit wie bisher.)
3. **Der Grund steht im Gebäudefenster**, Abschnitt „Lost working time“: „In vain 38%, 6 of 14 trips“ (Tooltip: nichts gefangen oder
   gefunden, Ziel weg, Weg versperrt), „Wares missing“, „Fetching wares“, „Flag full“, „Nothing to do“. Ein angehaltenes
   Gebäude zeigt oben „Paused, nobody needs more“ und die Zeile „Paused: enough Resin“.
4. In der Gebäudeliste zählen angehaltene Gebäude nicht mehr in den Mittelwert. Sind alle eines Typs angehalten, steht
   dort „paused“.
5. Die Prognose und die Regel „ein X wartet schon“ benutzen weiter Ist ÷ Soll (`GetWorkedPercent`): Dort geht es darum,
   ob ein Gebäude stillsteht, nicht ob der letzte Gang Erfolg hatte.

Beispiel: In 10 Minuten war der Arbeiter 9 Minuten da und nicht angehalten (Soll 9 min). 3 Minuten wartete er auf
Eingänge, 1,5 Minuten war die Fahne voll, 4,5 Minuten arbeitete er: Produktivität 50 %, Eingänge fehlten 33 % der
Soll-Arbeitszeit. Langsame Werkzeuge senken die Produktivität nicht (der Arbeiter arbeitet die ganze Zeit), sie senken die
gemessene Herstellung je Arbeitsminute (`OutputPerWorkingMinute`).

Wer den Wert nutzt: die Anzeige im Gebäudefenster, die Prognose (`EconomyForecast`: stehende Gebäude mit Problem
verbrauchen nach Arbeitszeit × (1 − Produktivität), Herstellung je Arbeitsminute = hergestellt ÷ gemessene
Ist-Arbeitszeit) und der Planer (Herstellbar, „ein X wartet schon“, Vergrößerung, Bericht „Auslastung“). Der Grund des
Nichtarbeitens wird bestimmt, wenn der Arbeiter anhält (`nobUsual::StartNotWorking`), und alle 400 GF sowie bei jeder
Änderung durch die Gesamtverteilung neu geprüft (`RefreshWorkMode`).

**Tests** (`EconomyPlannerSuite`): `NeedOrdersTheChainFromTheBottom`, `EnoughStockIsNoShortageButANeed`,
`ProducibleWareHasNoNeed`, `StoppedBuildingsCountWithTheirFullWork`, `SoldiersAreAWare`, `SoldierReserveIsANeed`,
`SlowBuildingDoesNotWaitForItsTool` (Werkzeug kein Bedarf), `RecruitmentToolIsANeed`,
`OnlyTheFirstNeedOrderIsMandatory`, `ExpandingSiteCountsForTheNeed`, `NeedEndsOnceProducible`,
`ExpandingOrderCreatesANeed`, `OldCausesAreExpanding`, `EveryBuildingMayExpand`; seit 2026-12-15:
`ExpansionOnlyWhenTheInputsSuffice`, `ProducibleWhileItMadeSomethingInTheBalanceLength`, `OnlyTheFirstRenewerIsNeeded`,
`NoNeededRenewerWhenOneStands`, `OneNeedOrderForAllProductsOfItsBuilding`, `EconomyStatisticsSuite/
WorkTimeMeasureComparesTargetAndWorkedTime`, `CivContentSuite/WorkTimeIsMeasured`, `CivPlantsAndOresSuite/
PlantationUsesWaterOnlyWhenPlanting`, `CivPlantsAndOresSuite/FiguresWalkThroughMapObjects`; Spielregel:
`CivBuildingCostsSuite/ConsumerLeavesTheLastBuildingMaterial`; Ladefehler: `CivAISuite/ExpandingBuildingsListIsRemoved`.

### Zielplanung (Stand 2026-12-15, ersetzt „Bedarf“, „Sackgassen“ und die Aufträge aus Mangel, Überschuss, Expansion und Vorkommen)

Der Nutzer hat Claude am 2026-12-15 freie Hand gegeben: „Vergiss meine Regeln und überlege dir selbst, warum die KI
scheitert und wie man sie besser machen kann.“ Ziel: Nach 2 Stunden produziert die KI durchgängig Soldaten.

**Teilweise ersetzt am 2026-12-22** durch „KI plant nach Warenwerten“ (nächster Abschnitt): die Mengen der Ziele
Baumaterial, Soldaten und Werkzeuge, die Wahl des Erzeugers, die Wahl der Gebäude für Wissen und das Anhalten von Gebäuden.
Grundsatz, Weitergabe der Eingänge, Aufträge, Rücklage, Militär und Log gelten weiter.

#### Warum die KI vorher scheiterte

1. **Sie baute ohne Abnehmer und ohne Zulieferer.** Expandierende Aufträge entstanden für jede Ware im Zustand
   „normal“ (Jäger, Fischer, CornFarm), für jeden Überschuss einen Verbraucher (z. B. FirewoodSplitter für den
   Überschuss an Hämmern im Startvorrat) und für jedes Vorkommen auf der Karte einen Sammler (ResinTapper, LoamPit,
   IronCollector). Keine dieser Regeln fragte, ob jemand die Ware braucht. Seit die Expansionsliste (ai.lua) am
   2026-12-14 entfallen war, durfte jedes Gebäude so ein Auftrag sein.
2. **Das Log zeigte es nicht.** Der Bericht kam einmal je Spielminute. Ein expandierender Auftrag, der zwischen zwei
   Berichten angelegt und platziert wurde, verschwand sofort aus der Liste und stand nie im Log.
3. **Soldaten verbrauchten die Gehilfen.** Das Hauptquartier rekrutierte mit dem Startvorrat an Waffen und Bier sofort
   alle Gehilfen zu Soldaten (Regler Rekrutierung 100 %). Gehilfen sind aber die Arbeiter aller Werkstätten. Danach
   warteten die ersten Gebäude auf Arbeiter.
4. **Bedarf an Soldaten ab Spielbeginn.** Die Reserve von 16 Soldaten zählte als verbraucht, der Lagerbestand nicht.
   Dadurch waren Brauerei und Waffenschmiede ab der ersten Sekunde Pflichtaufträge.
5. **Kreise über Baukosten.** Der Brunnen kostet Rope. Rope entsteht aus Garn, Garn aus Fasern, und die Fasern kamen
   aus der Schaffarm, die Wasser braucht. Ohne Rope im Lager kam so nie ein Brunnen, also nie Bier.

#### Grundsatz

**Die KI baut nur, was einem Ziel dient.** Ein Ziel ist eine Menge Waren je Minute. Aus den Zielen folgt über die
Rezepte (Gebäude, Eingänge, Produkte aus Lua), welche Gebäude wie oft gebraucht werden, mit allen Zulieferern bis zu
den Rohstoffen. Das ist die **Zielwirtschaft**. Fehlt ein Gebäude der Zielwirtschaft, wird es ein Auftrag. Steht ein
Gebäude in keiner Kette zu einem Ziel, wird es nicht gebaut.

#### Die Ziele (in dieser Reihenfolge, das wichtigste zuerst)

| Ziel | Menge je Minute | Beispiel |
|---|---|---|
| Versorgung (seit T18, 2026-12-26, vor allen anderen Zielen) | Nahrung, Wasser und Wärme der Siedler, die arbeiten oder gebraucht werden (Abschnitt „Bevölkerung“) | 281 Siedler mit Arbeit: Nahrung für 349, also 7 je Minute |
| Baumaterial (Menge ersetzt 2026-12-22) | je Kostengruppe (Waren eines Eintrags der Baukosten): (Baustellen brauchen noch + Aufträge der Liste kosten − ½ × Lager) ÷ 10 Minuten, mindestens 0, dazu die Ausdehnung: die Kosten des billigsten Militärgebäudes ÷ 3 Minuten | Lager 28 Holz, Baustellen und Aufträge brauchen 87: (87 − 14) ÷ 10 = 7,3 je Minute, Ausdehnung 1,3 je Minute, zusammen 8,6 je Minute |
| Werkzeuge (langsamere Arbeit kein Ziel mehr, 2026-12-22) | je fehlendem Werkzeug 1 in 5 Minuten: Aufträge, die auf ein Werkzeug warten, Gebäude, die ohne Werkzeug nicht arbeiten, Gebäude der Soldatenkette, die mit leerem Werkzeugplatz langsamer arbeiten (Zielwirtschaft des letzten Schritts), fehlende Bauarbeiter (ihr Hammer) | 2 Holzfäller ohne Axt: 0,4 Äxte je Minute; 2 KangarooGrassFarms der Brauerei ohne Sense: 0,4 Sensen je Minute |
| Soldaten (erst wenn der Vorrat knapp wird, 2026-12-22) | je Ware der Rekrutierung (IronSword, IronShield, Beer): 0,5 je Minute, mit dem Land mehr (1 je 6000 Landknoten) | Land 3000: 0,5 je Minute; Land 9000: 1,5 je Minute |
| Transport (seit T84, 2026-12-25; Transportmittel seit T85, 2026-12-26) | fehlende Transportmittel in 30 Minuten und Ersatz für den Verschleiß der letzten 10 Minuten, dazu Futter nach dem Verbrauch der letzten 10 Minuten, sobald mindestens 45 Lagerträger arbeiten und mindestens die Hälfte ihrer Stellen besetzt ist (Abschnitt „Volumen und Transportmittel“) | 48 von 75 Stellen besetzt, 4 Handcart fehlen: Die Technologie `handcarts` wird vorgemerkt, danach macht der WoodWorkshop sie |
| Forschung | die noch fehlenden Warenkosten der Technologie, die die Zielwirtschaft als nächste braucht, ÷ 5 Minuten | brewing kostet nichts; Well kostet 1 Rope |
| Wissen (Wahl der Gebäude ersetzt 2026-12-22) | für die Technologie, die die Zielwirtschaft braucht, sonst für die laufende Forschung (seit 2026-12-23, vorher bekam sie keine und manche KI blieb stehen): ihre fehlenden Wissenspunkte (abzüglich der Punkte der Baustellen, die gerade entstehen), so viele Gebäude zusätzlich zu den vorhandenen, wie dafür nötig sind, höchstens 3 auf einmal. Gewählt wird das Gebäude mit den meisten Punkten dieser Art je Baukosten, dessen Eingänge im Lager oder herstellbar sind | metallurgy fehlen 6 IWP, ein Sägewerk gibt 3: 2 Sägewerke mehr |

#### Von der Ware zum Gebäude (PlanDemand)

Welcher Erzeuger kommt und wie viele: siehe „KI plant nach Warenwerten“ (seit 2026-12-22; vorher entschied die kürzeste
Kette). Ein Weg muss baubar sein (erforscht, Quelle im Gebiet, jedes Baumaterial vorhanden oder herstellbar, siehe unten),
und die Ware muss sein Hauptprodukt sein (der Holzfäller bringt LindenBast nur von Linden).

**Eingänge:** Was diese Menge an Eingängen verbraucht (Schritte × Menge je Schritt), wird als neuer Bedarf
weitergegeben, eine Stufe tiefer. Ein Eingang, den das Gebäude selbst herstellt (Saatgut der Plantagen), entfällt.
Eine Ware, die weiter oben in derselben Kette schon geplant wird, entfällt (Kreis).

**Kein Erzeuger:** Ist einer nur nicht erforscht, wird die Forschung dahin vorgemerkt (die billigste nach
Wissenspunkten zuerst, das wichtigere Ziel vor dem weniger wichtigen). Liegt seine Quelle nur außerhalb des Gebiets,
kommt ein Militärgebäude dafür, und die Ausdehnung zieht in Regionen mit dieser Quelle (bis 60 Felder weit). Gibt es
mehrere solche Quellen (ein Eingang mit Auswahl: die Brauerei nimmt Wheat, Corn oder Kangaroo Grass, und WheatDeposit,
CornDeposit und KangarooGrassDeposit liegen nur außerhalb), zieht die Ausdehnung zu allen. Das Militärgebäude kommt
für die erste Quelle, für die nicht schon eines ohne Bauplatz an der Grenze wartet. Der Bericht nennt alles unter
„Ohne Erzeuger“.

Beispiel (Seed 5, Spieler 1, Minute 90): Soldaten 0,5 je Minute → IronSword 0,5 und IronShield 0,5 → Armory 1,6
Gebäude → Iron 1 je Minute → Iron smelter 1,4 Gebäude → Coal 2 je Minute (Coal mine 1,9 Gebäude) und Iron ore
1 je Minute (Iron mine 1 Gebäude) → Nahrung für die Minen (Fishery 3,4 Gebäude). Beer 0,5 → Brewery 0,5 Gebäude →
Grain (KangarooGrassFarm 1) und Water (Well 1,6) → Wooden Bucket für die Brunnen (WoodWorkshop) → Resin (ResinTapper).

#### Aufträge aus der Zielwirtschaft

- Soll = Gebäude der Zielwirtschaft, aufgerundet ab einem Viertel (1,2 → 1; 1,3 → 2). Ist = fertige Gebäude außer
  erschöpften, Baustellen und bestellte Baustellen.
- Fehlen welche, kommen Aufträge dazu (Ursache „Ziel“, benötigt), höchstens 2 neue je Gebäudetyp und Schritt. Sind
  mehr Aufträge da als fehlen, fallen die neuesten weg.
- Reihenfolge der Liste: das wichtigere Ziel zuerst, innerhalb eines Ziels der Zulieferer vor dem Abnehmer (tiefere
  Stufe zuerst). Förster und Militärgebäude stehen zwischen Baumaterial und Werkzeugen. Lager (für Gehilfen und bei
  vollem Lager) stehen ganz oben.
- Seit 2026-12-16 wartet ein Auftrag der Zielwirtschaft auf seine Eingänge, bis jeder verfügbar ist (siehe „Walddichte,
  Eingänge vor dem Bau, Überschuss verwerten (Stand 2026-12-16)“). Vorher wurde er gleich platziert, weil seine
  Zulieferer selbst in der Zielwirtschaft und weiter oben in der Liste stehen.
- Findet ein Auftrag keinen Bauplatz, gilt dieser Weg als gescheitert, bis sich Land oder Forschung ändern; die
  Zielwirtschaft wählt dann einen anderen Erzeuger, und ein Militärgebäude holt Land für diesen.

#### Baumaterial: Rücklage und Kreise

- **Baumaterial ohne Weg:** Ein Gebäude ist kein Weg zu einer Ware, wenn eins seiner Baumaterialien fehlt, kein
  fertiges Gebäude es herstellt und es keinen Weg dazu gibt, der ohne dieses Gebäude auskommt. Der Brunnen ist so kein
  Weg zu Wasser, solange es kein Rope gibt und alle Wege zu Rope über Wasser führen. Die Zielwirtschaft nimmt dann
  Fasern ohne Wasser (Lein, Hanf, Baumwolle) oder dehnt sich zu ihnen aus.
- **Rücklage:** Von einem Baumaterial, das kein fertiges Gebäude herstellt, bekommen 3 Stück im Lager nur Aufträge
  der Kette, die es herstellt. So nimmt keine Mine das letzte Rope, das der Brunnen der Schaffarm braucht.
- **Platzieren vor dem Material:** Manches Baumaterial wird hergestellt, kommt aber nie ins Lager. Beispiel Rope: Die
  WoodWorkshop nimmt es als Befestigung, sobald die CordageShop es fertig hat; der Brunnen wartete deshalb 70 Minuten
  auf 1 Rope. Ein Auftrag darf darum ohne das Material platziert werden, wenn (a) jede fehlende Kostengruppe eine Ware
  hat, die ein fertiges Gebäude herstellt, (b) keine Baustelle des Spielers noch auf eine Ware dieser Gruppe wartet und
  (c) in diesem Schritt kein anderer Auftrag dafür früh platziert wurde. Die Baustelle fragt das Material an und
  bekommt es wie ein Gebäude seinen Eingang. So wartet höchstens eine Baustelle je Ware. Das Log schreibt dann
  „ohne Rope (wird hergestellt, die Baustelle fragt es an)“.

#### Förster

Ersetzt am 2026-12-16: Es gibt wieder rodende und dauerhafte Holzfäller, nur dauerhafte bekommen einen Förster, und
die Walddichte entscheidet (siehe „Walddichte, Eingänge vor dem Bau, Überschuss verwerten (Stand 2026-12-16)“). Stand
2026-12-15 war: jeder Holzfäller dauerhaft und sofort mit einem Förster, sobald keiner in 8 Feldern stand.

#### Militär und Rekrutierung

- Ausdehnung: höchstens 2 Militärbaustellen gleichzeitig (3, wenn militärische Wissenspunkte fehlen), benötigt.
- Je Anlass (kein Bauplatz für ein Gebäude, Quelle außerhalb) nur ein Militärgebäude, auch solange es platziert und
  noch nicht fertig ist. Vorher kam in jedem Schritt ein weiteres für denselben Anlass.
- Ein Militärgebäude wird nie im Umkreis von 4 um ein anderes gesetzt (Regel des Spiels). Vorher schlug der Bauauftrag
  fehl, und derselbe Platz wurde immer wieder gewählt.
- Der Bauplatz zu einer Zielregion wird an bis zu 5 Ankerpunkten gesucht: die eigenen Felder nächst der Region, je
  mindestens 5 Felder auseinander, der nächste zuerst. Am nächsten Feld ist oft kein Platz (Berg, Wasser, ein anderes
  Militärgebäude in 4 Feldern), ein paar Felder daneben schon. Findet sich zu den 4 besten Regionen nichts, werden seit
  2026-12-24 alle Plätze des Landes geprüft (siehe „Kein Bauplatz an der Grenze“).
- Rekrutiert wird nur, solange mehr als 30 Gehilfen im Lager sind oder weniger als 5 Soldaten frei sind. Die Gehilfen
  bleiben so für die Werkstätten.

#### Log

- **Jede Platzierung sofort:** `ENTSCHEIDUNG player 1, GF 54593 (0:45:29): PLATZIERT CordageShop bei (83,402) – Ziel
  Baumaterial: Rope für Baumaterial (Soll 1, vorher 0)`. Bei einem Militärgebäude steht der Anlass dabei
  (Ausdehnung, Bauplatz für …, Quelle für …), bei einem Förster der Holzfäller.
- **Bericht je Spielminute:** `STAND` (eine Zeile mit Land, Gebäuden, Militär, Soldaten, Gehilfen, Forschung,
  Wissenspunkten), `Ziele`, `Zielwirtschaft (Soll / Ist / Aufträge)` mit Kette und Leistung je Gebäude, `Ohne
  Erzeuger`, `Platziert seit dem letzten Bericht`, `Forschung` (was gebraucht wird und wie viele Wissenspunkte bis
  dahin fehlen), danach wie bisher Soldaten, Gehilfen, Probleme, Auslastung, Baustellen, Lager, Liste.

#### Was nicht mehr entscheidet

Bedarf (verbraucht oder verplant und nicht herstellbar), Mangel und Überschuss der Prognose, Expansion für Waren im
Zustand „normal“, Sammler nach Vorkommen, die Sackgassen-Analyse, die Stufen der Grundwirtschaft und die Höchstzahl je
Typ für expandierende Aufträge. Die Lua-Listen der beiden letzten (`rttr:SetAIBasicEconomy`,
`rttr:SetAIBuildingLimit`) hatten keine Wirkung mehr und sind seit 2026-12-22 entfernt. Der Startvorrat ohne Überschuss
(`rttr:SetAIStartStockNoSurplus`) wirkt weiter: Was vom Startvorrat noch übrig ist, macht eine dieser Waren im Bericht
und bei der Wahl der Eingänge nicht zum Überschuss (`EconomyPlanner::FinishStatus`). Die Prognose bleibt für die Gesamtverteilung und den
Bericht.

### KI plant nach Warenwerten (Stand 2026-12-22)

Entscheidungen des Nutzers vom 17. und 22.12.2026 (F-114 bis F-121). Grundlage: „Jede Ware hat einen eigenen Wert. Die
Werte ergeben sich aus der Gesamtverteilung.“ Und: „Im Idealfall sollte kein Gebäude jemals manuell angehalten werden.“
Ziele, Zielwirtschaft, Auftragsliste, Bauplatzsuche, Militär und Log der Zielplanung bleiben. Neu ist, **welcher**
Erzeuger kommt und **wie viele**: Darüber entscheiden Kosten und Nutzen in Warenwerten (Abschnitt „Warenwerte“ unter
„Gesamtverteilung“). Code: `ai/civ/EconomyPlanner.*`, Test-Suite `EconomyPlannerSuite`.

#### Ziele aus der Lage

- **Baumaterial:** (Baustellen und Aufträge brauchen − Lager) ÷ 10 Minuten. Das Lager zählt voll
  (`MATERIAL_STOCK_SHARE` = 1). Dazu kommt das Größere aus Ausdehnung (das billigste Militärgebäude alle 3 Minuten) und,
  nur wenn Material fehlt, dem laufenden Verbrauch der Baustellen (höchstens so viel, wie hergestellt wird). Beispiel: 6
  je Minute werden hergestellt und verbaut, 24 fehlen noch: gebraucht werden 6 + 24 ÷ 10 = 8,4 je Minute.
- **Soldaten** (F-114): kein Ziel von Beginn an. Es gilt, wenn (Soldaten im Lager − 16 Reserve) ÷ Verbrauch je Minute
  höchstens `SOLDIER_LEAD_MINUTES` = 60 Minuten ergibt, und endet erst bei mehr als 90 Minuten (kein Hin und Her). Der
  Verbrauch ist gemessen, mindestens was die Ausdehnung braucht. Beispiel: Barracks mit 2 Soldaten alle 3 Minuten = 0,67
  je Minute, das Ziel gilt ab 16 + 60 × 0,67 = 56 Soldaten im Lager. Menge: das Größte aus 0,5 je Minute, Land ÷ 6000 und
  Verbrauch. Waffen und Bier im Lager decken den Bedarf der ersten 10 Minuten. Ist Baumaterial übrig, wird das Ziel größer
  (F-125, unten „Schneller wachsen“).
- **Eine Ware der Rekrutierung ohne Weg** (erweitert am 2026-12-22 mit T37): Gibt es zu einem Eintrag der Rekrutierung noch
  keinen Weg (Brauerei nicht erforscht, Getreide nur außerhalb des Gebiets), warten die Ketten der anderen Einträge, sobald
  von ihnen so viel im Lager liegt wie von diesem. Waffen ohne Bier ergeben keinen Soldaten. Die Forschung läuft weiter, und
  die Ausdehnung zieht zur Quelle. Beispiel: 6 Bier im Startvorrat, noch keine Brauerei, 6 Schwerter: Es kommt keine
  ObsidianWorkshop für Waffen.
- **Werkzeuge:** Ein Ziel sind nur Werkzeuge, ohne die etwas stillsteht. Werkzeuge, die ein Gebäude schneller machen, sind
  eine Möglichkeit der Deckung (unten).

#### Von der Ware zum Gebäude (`PlanDemand`)

1. **Freie Leistung zuerst.** Vorhandene, pausierte und geplante Gebäude mit freier Leistung decken den Bedarf ohne
   Kosten, so weit auch ihre Eingänge frei sind (`GetSuppliedAmount`). Ein neues Gebäude eines Typs kommt erst, wenn die
   vorhandenen ausgelastet sind. Beispiel: 6 Holzfäller, davon 4 pausiert: Steigt der Bedarf, arbeiten zuerst diese 4.
2. **Danach die kürzeste Amortisationszeit**, Runde für Runde, bis der Bedarf gedeckt ist. Zur Wahl stehen:
   - vorhandene Gebäude, denen nur Zulieferer fehlen (Kosten: nur die Zulieferer),
   - Werkzeuge für leere Werkzeugplätze vorhandener Gebäude,
   - neue Erzeuger,
   - Umwandler. Das sind Gebäude, deren Eingang und Produkt zum selben Bedarf gehören. Beispiel Sägewerk: 1 Stamm → 2
     Bretter, beide sind Baumaterial, also 1 Baumaterial mehr je Arbeitsschritt. Ein Umwandler deckt höchstens so viel,
     wie er Eingang aus demselben Bedarf bekommt.

**Amortisationszeit = Fixkosten ÷ (Nettowert je Stück × Menge je Minute)**, in Minuten. Es gibt keine feste
Abschreibungszeit (F-115).

- **Fixkosten** (`GetFixedCost`): Baumaterial, Bauarbeit, Wege und Bauplatz in Warenwerten (seit 2026-12-30 ohne den Arbeiter: Er
  steht als Lohn im Nettowert), dazu Fläche, die das Gebäude allein
  nutzt (Felder einer Plantage; Wald und Anteil am Förster bei einem dauerhaften Holzfäller; nichts davon bei einem
  Holzfäller in freiem Wald, er wird danach abgerissen), und die Zulieferer, die für diese Menge fehlen. Bringt das Gebäude
  Wissenspunkte, die der gewünschten Forschung fehlen, sinken die Kosten um ihren Preis.
- **Nettowert:** Wert des Produkts − Wert der Eingänge − Verschleiß der Werkzeuge − Lohn − Weg ins Lager (die letzten beiden seit
  2026-12-30, T109). *Folge:* Sind Siedler knapp, plant die KI zuerst Gebäude, die mit wenig Arbeit viel herstellen.
- **Mehrere Waren je Arbeitsschritt:** Alle zählen gleich. Nur eine Ware, die es nicht bei jedem Schritt gibt (LindenBast nur von
  Linden), kommt hinter Gebäuden, die sie immer herstellen (`PlanOption::everyStep`).
- **Gemessene Leistung** (`PlanOutputPerBuilding`): hergestellte Waren ÷ (Soll-Arbeitszeit − Warten auf Eingänge), ab 10
  gemessenen Arbeitsminuten, begrenzt auf das 0,5- bis 3-fache der Spieldaten. Pausierte Gebäude drücken den Wert nicht.
- **Produkte einzelner Baumarten** (Fehler behoben am 22.12., `DependsOnTheTree`): LindenBast, BirchBark oder ein
  bestimmtes Holz bringt der Holzfäller nur von Bäumen dieser Art. Dafür gilt die untere Grenze (0,5-fach) nicht: Es
  zählt nur, was die vorhandenen Holzfäller wirklich davon brachten, auch 0. Neue Holzfäller kommen dafür nur, wenn
  mindestens die Hälfte der gefällten Bäume das Produkt gibt. Vorher rechnete die KI mit LindenBast aus einem Wald ohne
  Linden. Beispiel Testpartie Kartennummer 9, Spieler 1: SpinningMills ohne Fasern, deshalb kein Rope, deshalb keine
  Kohlemine, und die Forschung stand von Minute 65 bis zum Ende. Test: `ProductsOfATreeSpeciesCountAsMade`.
- Log: `Amortisation 15.5 min gegen Quarry 22.8 min, Sawmill 28.5 min`.

#### Werkzeuge und ihr Material

- **Mehrausstoß** eines Werkzeugs (`GetToolGain`): (1 + Tempo) × (1 + Ausbeute) − 1. Bronzeaxt: Tempo 25 %, Ausbeute 25 %
  → 56 %. Bei Arbeitern, die zu ihrer Quelle gehen (Holzfäller, Sammler), zählt das Tempo halb: Der Weg wird nicht kürzer.
- **Material:** Bis 2026-12-26 ordnete die KI den Regler „Werkzeuge“. Seit T90 holt jedes Gebäude von selbst das
  nützlichste Werkzeug (Abschnitt „Werkzeugreform“).
- Die Werft (Shipyard) ist jetzt der Erzeuger der Ware Boat (Werkzeug der Fishery). Die KI darf sie dafür überall bauen.
  Schiffe baut sie nur an einem Hafenplatz.

#### Forschung und Wissen

- **Forschung nach Wert:** Ein gesperrtes Gebäude wird erforscht, wenn es sich mit seiner Forschung in weniger als 80 % der
  Zeit der besten baubaren Möglichkeit bezahlt macht (`PlanResearchByValue`).
- **Wissenspunkte** (F-117, `ChooseKnowledgeBuilding`): 1. Gebäude, die die Zielwirtschaft ohnehin baut, zählen zuerst.
  2. Dann das erste Gebäude jedes Typs, das die Kette der gewünschten Forschung später braucht. 3. Erst dann Gebäude nur
  für Wissen, höchstens 3 auf einmal. In jeder Stufe das mit den geringsten Fixkosten je Punkt. Immer muss es arbeiten
  können: Eingänge vorhanden, eigenes Vorkommen, gültiger Bauplatz. Holzfäller kommen nie nur für Wissen.
- **Gebäude nur für Wissen brauchen volle Eingänge** (F-129, T50, Nutzer 2026-12-22, „Alle drei Regeln“). Anlass: 48 von 59
  AdobeProducern der KI standen nur für Wissen da und arbeiteten 24 % der Zeit. Eine Lehmgrube genügte der KI für beliebig
  viele. Jetzt gilt (`AddKnowledgeInputs`):
  1. **Von jedem Eingang ist genug für vollen Betrieb frei** (`GetFreeRate`): Herstellung je Minute (fertige Gebäude und
     Baustellen im vollen Betrieb) minus voller Verbrauch aller Abnehmer (fertige, Baustellen, Aufträge, auch pausierte).
     Was frei im Lager liegt, zählt verteilt auf 60 Minuten dazu (`KNOWLEDGE_STOCK_MINUTES`). Beispiel: 2 LoamPits bringen
     2,4 Loam je Minute, ein AdobeProducer verbraucht 1,7: Es reicht für einen. Für den zweiten bleiben 0,7, er kommt nicht.
  2. **Fehlende Zulieferer kommen mit** und zählen mit ihren Kosten und Punkten. Beispiel: 1 AdobeProducer + 2 LoamPits = 19
     Baumaterial für 4 Industrie-Wissenspunkte, also 4,75 je Punkt. Ein anderes Gebäude mit 4 je Punkt gewinnt. Zusammen
     höchstens 4 Gebäude (`MAX_KNOWLEDGE_BUNDLE`), die Zulieferer stehen in der Liste über dem Gebäude.
  3. **Kein Baumaterial, das auf Baustellen fehlt:** Brauchen Baustellen mehr Holz, Bretter, Steine oder Rope, als im Lager
     liegt, kommt kein Gebäude nur für Wissen, das davon verbraucht. Ausnahme (von Claude): Es macht mehr Baumaterial daraus,
     als es verbraucht (Sägewerk).
  Das erste Gebäude jedes Typs, das die Kette der gewünschten Forschung braucht (Stufe 2), ist davon nicht betroffen.
- **Wissensmedien zählen mit** (F-156, Nutzer 2026-12-23, `GetMediaPoints`): Zu den Punkten beim Bau kommen die Punkte, die
  das Gebäude in den nächsten 30 Minuten (`MEDIA_MINUTES`) mit Wissensmedien macht: Medien je Minute × Punkte × Faktor des
  Lagerorts × 30. Beispiel BoneCarver: 1,2 × 1 × 0,5 × 30 = 18, die Fishery bringt 2 beim Bau.
  - Nur so viel, wie die freien Eingänge reichen: Halb so viele Bones bringen 9 Punkte. Solche Gebäude dürfen auch ohne volle
    Eingänge kommen, die KI vergleicht die Kosten je Punkt mit und ohne neue Zulieferer.
  - Fehlen mehrere Arten, teilen sie sich die Punkte nach dem, was fehlt (danach wählt die Werkstatt, `getMediaWeights`).
  - Macht das Gebäude auch andere gebrauchte Waren (Pottery, CordageShop), teilt es seine Zeit gleichmäßig auf.
  - Was vorhandene Gebäude und Baustellen in den nächsten 30 Minuten an Medien machen, fehlt nicht mehr (`GetComingMedia`).
  - **Militärpunkte** kommen damit auch aus Medien, nicht nur aus neuen Militärgebäuden.
  Tests: `MediaCountForTheKnowledgeBuilding`, `MediaOnlyAsFarAsTheInputsGo`, `NoMediaWithoutInputs`, `MediaForMilitaryKnowledge`.
- **Kein Baumaterial für Wissen, das die Ausdehnung braucht** (`GetMaterialForKnowledge`): Solange die eigene Herstellung
  weniger liefert, als die Ausdehnung verbraucht, lebt die KI vom Vorrat. Dann bleibt vor jedem Gebäude nur für Wissen im
  Lager: was Baustellen und andere Aufträge brauchen, die Ausdehnung der nächsten 10 Minuten (Barracks: 20 Baumaterial) und
  drei Gebäude für eine Baumaterial-Kette ohne Holz (Lehmgrube, Faserfarm, AdobeProducer, `MATERIAL_CHAIN_BUILDINGS`).
  Grund: Eine KI ohne Bäume im Gebiet verbaute 84 ihrer 136 Baumaterialien für 14 Gebäude nur für Wissen und stand danach
  für immer still (Seed 9). Mit der Regel baut sie nach 7 Minuten Lehmgrube, Faserfarm und AdobeProducer und wächst.
- **Keine Forschung für einen Umwandler ohne Eingang:** Ohne Bäume im Gebiet und ohne Holzfäller deckt ein Sägewerk kein
  Baumaterial, seine Forschung wird dann nicht vorgemerkt.
- **Jäger:** Jedes Tier zählt geteilt durch die Jäger, die es erreichen. Ein Jäger braucht 9 (`ANIMALS_PER_HUNTER`).

#### Sammler nur an lohnenden Vorkommen (F-122, Nutzer 2026-12-22)

Vorher reichte 1 Einheit, wenn kein anderer Sammler das Vorkommen erreichte. Viele Sammler standen nur wenige Minuten und
brachten weniger ein, als sie kosteten. Jetzt muss das Vorkommen im Umkreis so viele Einheiten haben, dass ihr Nettowert
mindestens die Fixkosten des Sammlers deckt (`GetUnitsToPayOff`):

- Nötige Einheiten = Fixkosten (Baumaterial, Bauplatz) ÷ Nettowert je Ware (Warenwert minus Eingänge und
  Verschleiß). Beispiel LoamPit: Fixkosten 24 Arbeitsminuten, 1 Loam bringt 1,2: Er braucht 20 Loam. Wird Loam doppelt so
  knapp, reichen 10.
- Gezählt werden nur Einheiten, die der Arbeiter erreicht, geteilt durch die Sammler, die sie auch erreichen. Teilt er
  sie mit anderen, braucht er weiter mindestens 28 (`UNITS_PER_HARVESTER`).
- **Fisch, den sich mehrere teilen** (T105, Nutzer: „Die KI baut 8 Fischer nebeneinander an kleines Vorkommen“): Es zählt nur, was in
  30 Minuten nachwächst (6 je Knoten), nicht der Vorrat von 4 je Knoten, denn der ist bald gefangen (`getUnitsShare`). *Beispiel:* 14
  Knoten bringen 84 Fische in 30 Minuten, das reicht für 3 Fisheries, vorher durften es 5 sein.
- **Ausnahme:** Der erste Erzeuger einer Ware, die sonst niemand herstellt (kein Gebäude, keine Baustelle), darf an jedes
  Vorkommen.
- **Nicht betroffen:** Quellen, die nachwachsen (Bäume mit Förster, Harz, Bienenstöcke). Nachwachsende Vorkommen und
  Fischgründe (T11) zählen mit ihrer vollen Menge und dem, was in 30 Minuten nachwächst.
- Das Log nennt die Grenze: `das Vorkommen lohnt sich ab 20 Einheiten`. Gibt es im Gebiet kein so großes, steht der Grund
  unter „Ohne Erzeuger“, und die KI nimmt einen anderen Weg oder dehnt sich aus.

#### Schneller wachsen, wenn Baumaterial übrig ist (F-125, Nutzer 2026-12-22)

Antwort des Nutzers: „Mehr Land und Soldaten“. Vorher lagen Hunderte Baumaterial im Lager, während die KI höchstens 2
Militärbaustellen gleichzeitig hatte.

- **Was übrig ist** (`ComputeSpareMilitaryBuildings`), gemessen in Militärgebäuden des billigsten Typs: Lager minus Bedarf aller
  Baustellen und Aufträge minus die normale Ausdehnung der nächsten 10 Minuten. Es zählt nur, wenn die eigene Herstellung die
  normale Ausdehnung deckt, und ohne den Startvorrat: Am Anfang ist noch kein Ziel erfüllt. Beispiel: 150 Baumaterial im
  Lager, 30 davon verplant, 20 für die Ausdehnung, eine Barracks kostet 6: (150 − 50) ÷ 6 = 16,7.
- **Land:** 2 Militärbaustellen gleichzeitig, je 3 übrige Militärgebäude eine mehr, höchstens 6 (`GetMaxExpansionSites`).
- **Soldaten:** Ab 10 übrigen gilt das Soldatenziel immer, und seine Menge wächst: 1 + übrige ÷ 20, höchstens das Dreifache
  (`GetSoldierGrowth`). Beispiel: 20 übrig: 1 statt 0,5 Soldaten je Minute.
- **Abstand:** Eine zusätzliche Militärbaustelle (ab der dritten) steht mindestens 12 Felder von jeder anderen weg
  (`GROWTH_SITE_DISTANCE`). Direkt daneben brächte sie fast dasselbe Land und nähme den nächsten den Platz an der Grenze.
- Sinkt der Rest, gilt wieder das normale Tempo. Das Ziel Baumaterial bleibt dabei unverändert: Verbraucht wird nur, was
  übrig ist.

#### Forschung für gesperrte Zulieferer (Stand 2026-12-22)

Fehler bis dahin: War ein Gebäude erforscht, aber der Erzeuger eines seiner Eingänge nicht, merkte die KI keine Forschung vor.
Beispiel: Die Brewery ist erforscht, der Well für ihr Water nicht. Der Bericht nannte „kein Weg zu Water (Well nicht
erforscht)“, erforscht wurde er nie. Jetzt geht die KI die Kette der Eingänge hinunter und merkt die Forschung für jeden
gesperrten Erzeuger vor, dessen Quelle im Gebiet liegt (`AddResearchForInputs`). Test: `ResearchForALockedSupplier`.

#### Ergebnis der Änderungen vom 2026-12-22 (F-122, F-125, F-129, T37, gesperrte Zulieferer)

8 Karten (512 × 512, Seeds 3, 5, 9, 11, 13, 17, 21, 23), je 4 KI und 3 Stunden, Summe aller 32 KI:

| Kennzahl | vorher (`1878078`) | nachher |
|---|---|---|
| Land nach 1 / 2 / 3 Stunden | 97 079 / 172 410 / 241 575 | 93 765 / 211 369 / 329 772 |
| Militärstärke nach 1 / 2 / 3 Stunden | 1666 / 2166 / 3754 | 1664 / 2437 / 5103 |
| Hergestellte Soldaten | 1636 | 2720 |
| Erforschte Technologien | 617 | 721 |
| AdobeProducer: gebaut / davon nur für Wissen / Arbeitszeit | 194 / 167 / 23 % | 47 / 14 / 46 % |
| WoodWorkshop: gebaut / davon nur für Wissen / Arbeitszeit | 66 / 49 / 62 % | 50 / 23 / 90 % |
| CopperCollector / BronzeSmelter / BronzeArmory / ObsidianWorkshop gebaut | 30 / 8 / 0 / 5 | 343 / 70 / 79 / 22 |
| Abgerissene Sammler / davon mit weniger als 10 Minuten Arbeit | 1917 / 708 (37 %) | 2156 / 629 (29 %) |
| KI mit weniger als 5000 Land am Ende | 2 | 5 |

Die 5 KI mit wenig Land fanden kein Militärgebäude mit Bauplatz an der Grenze mehr (F-124). Behoben am 2026-12-24, siehe
nächster Abschnitt.

#### Kein Bauplatz an der Grenze (F-124, Stand 2026-12-24)

**Fehler bis dahin:** Einzelne KI wuchsen ab einem Zeitpunkt nie wieder, der Bericht nannte `kein Bauplatz an der Grenze`.
In 8 Testpartien (32 KI, 3 Stunden) waren es 6 KI. Zusammen standen alle KI 1024 Spielminuten lang mit dieser Meldung, und bei
jeder Stichprobe (alle 10 Minuten) gab es nach den Spielregeln erlaubte Plätze. Beispiel Seed 9, Spieler 1: letzte Suche in Minute 32,
danach 148 Minuten Stillstand bei 52 erlaubten Plätzen. Fünf Ursachen, die sich gegenseitig verstärkten:

| Ursache | jetzt |
|---|---|
| Gesucht wurde nur zu den 4 besten Zielregionen (Quadrate von 8 × 8 Knoten). Lag dort nichts, kamen die anderen (oft über 60) nie dran | Danach werden alle Plätze des eigenen Landes geprüft (`SearchAllMilitaryPlaces`) |
| Nach einem Fehlschlag wurde erst wieder gesucht, wenn sich die Landfläche änderte oder ein Gebäude wegfiel. Neues Land bringt aber nur ein Militärgebäude: Die KI blieb für immer stehen | Auch nach 1 Minute (`MILITARY_RETRY_GFS` = 1200 GF) |
| Je Suchpunkt wurden höchstens 8 Plätze angesehen, die zu nah (4 Knoten) an einem anderen Militärgebäude lagen, dann gab die Suche auf | Alle Plätze im Umkreis zählen (`AIPlayerJH::FindMilitaryPosition`) |
| War der beste Platz einer Umgebung gesperrt (Baustelle ohne Straßenanschluss, 10 Minuten), wurde kein anderer in dieser Umgebung genommen | Der nächstbeste ist dran |
| Eine neue Straße durfte nie an der Fahne eines Militärgebäudes enden. An der Grenze ist das oft die einzige erreichbare Fahne: Die Baustelle wurde wieder abgerissen und ihre Umgebung gesperrt | Zuerst andere Fahnen, dann auch die der Militärgebäude, für Militärbaustellen im Umkreis von 24 statt 14 Knoten (`ConnectFlagToRoadSytem`) |

**Suche über alle Plätze** (`EconomyPlanner::SearchAllMilitaryPlaces`), nur wenn die Suche zu den 4 besten Regionen nichts fand:

1. Alle eigenen Knoten, auf denen das Spiel ein Militärgebäude erlaubt: Bauplatz groß genug, kein anderes Militärgebäude in
   4 Knoten, nicht gesperrt, kein Feld eines Bauernhofs, kein freier Hafenplatz in 2 Knoten.
2. Zuerst für das Gebäude mit dem kleinsten Radius, danach für die größeren, wenn ihr Baumaterial da ist. *Beispiel:* Ein
   Platz liegt 11 Knoten vor der Grenze. Barracks (Radius 10) bringt dort kein Land, Guardhouse (Radius 12) schon.
3. Ein Platz zählt, wenn das Gebäude mindestens 20 neue Knoten Land bringt, die von dort aus zu Fuß erreichbar sind
   (`MIN_NEW_LAND`, 7 Knoten sind 1 Bauplatz). Land hinter einem Fluss zählt nicht.
4. Die Regionen kommen in ihrer Rangfolge dran (knappe Waren, Land, Entfernung, Gefahr). Je Region gewinnt der Platz, der ihr
   am nächsten liegt, wenn das Gebäude dort Land bringt oder das Gebiet näher an sie heranrückt. Passt keine Region, gewinnt
   der Platz mit dem meisten neuen Land.
5. Vor dem Bauauftrag prüft die KI den Straßenanschluss (`AIConstruction::CanConnectBuilding`). Ohne Anschluss kommt der
   nächste Platz dran, dieser hier wird nach 5 Minuten wieder geprüft. Höchstens 20 Prüfungen je Suche, der Rest folgt im
   nächsten Planungsschritt.

`kein Bauplatz an der Grenze` heißt damit: Im ganzen Land gibt es keinen erlaubten Platz, der neues Land bringt und sich
anschließen lässt. Die Regeln für Straßen und die Plätze im Umkreis gelten auch für die KI im Originalmodus.

Gibt es im ganzen Land keinen Platz, suchen auch die anderen Militäraufträge erst nach 1 Minute wieder (`noMilitaryPlace_`).
Eine Suche kostet im Mittel 17 ms, in 3 Stunden mit 4 KI waren es 236 (Release-Version, Seed 21).

**Ergebnis** (Karte 512 × 512, 4 KI, 3 Stunden, `--wares alot`, Seeds 3, 5, 9, 11, 13, 17, 21, 23, Summe aller 32 KI):

| | vorher (`5271dec`) | nachher |
|---|---|---|
| Land | 302 936 | 350 071 |
| KI unter 5 000 Land | 6 | 1 |
| Land der übrigen KI im Mittel | 10 933 | 11 176 |
| Gebäude | 5 239 | 5 965 |
| Militärstärke | 5 134 | 5 531 |
| Technologien je KI | 29,4 | 31,5 |
| Spielminuten mit „kein Bauplatz an der Grenze“ | 1 024 | 186 |

8 weitere Karten nur mit dem neuen Stand (Seeds 1, 2, 4, 6, 7, 8, 10, 12): Land 376 017, 1 KI unter 5 000 Land, 7 Spielminuten ohne
Bauplatz.

**Was übrig bleibt (3 von 64 KI):**

- **Wald versperrt die Grenze** (Seed 21, Spieler 3, und Seed 23, Spieler 0; fast alle der 186 Minuten): Die KI sitzt auf einer
  Halbinsel. Der einzige Weg zum freien Land führt durch dichten Wald, Bäume verhindern dort Gebäude und Straßen. Es gibt also
  wirklich keinen Platz. Behoben am 2026-12-25: Rodende Holzfäller machen die Grenze frei (nächster Abschnitt).
- **Baumaterial ganz aufgebraucht** (Seed 6, Spieler 1, ab Minute 64): andere Ursache. Alle Steinhaufen sind abgebaut, die
  Holzfäller haben keine Bäume in Reichweite, die Förster keine Setzlinge, und jeder neue Erzeuger kostet selbst Baumaterial.
  Behoben am 2026-12-25 (nächster Abschnitt).

Tests: `MilitaryPlacesSuite` (5 Fälle). 4 davon schlagen mit dem alten Verhalten fehl, der fünfte prüft den Straßenanschluss vor dem
Bauauftrag.

#### Roden als eigener Auftrag, Baumaterial ganz aufgebraucht (Stand 2026-12-25, F-205 „Holzfäller schlägt die Grenze frei“ und F-206 „Baumaterial ganz aufgebraucht“)

**Ursache F-205:** Bis 2026-12-15 gab es einen eigenen Auftrag für rodende Holzfäller. Mit der Zielplanung fiel er weg: Die KI baute
nur noch Holzfäller, wenn Holz fehlte. Wälder an der Grenze blieben stehen und versperrten den Weg zum freien Land.

**Ursache F-206:** Die KI maß die Leistung ihrer Holzfäller an allen, auch an denen ohne einen Baum in Reichweite. 3 untätige
halbierten den Wert (0,26 statt 0,53 Bäume je Minute). Jeder neue Holzfäller schien sich damit nicht zu lohnen, obwohl 500 Bäume im
Land standen. Dazu baute sie Förster und Holzfäller als Paar auf kahles Land, ohne einen Setzling zu haben: Keiner von beiden arbeitete je.

**Regeln:**

1. **Jeder Wald im eigenen Land wird gerodet** (`OrderCause::Clearing`, im Log „Roden“), auch wenn gerade kein Holz gebraucht wird.
   Es gibt keine Höchstzahl gleichzeitiger rodender Holzfäller (Nutzer, 2026-12-24). In der Liste steht immer nur ein offener Auftrag;
   ist er platziert, folgt im nächsten Planungsschritt (alle 20 GF) der nächste. Findet die Suche keinen Wald mehr, sucht die KI nach
   1 Minute wieder (`CLEARING_RETRY_GFS`).
2. **Ab 12 Bäumen** in der Reichweite (6 Knoten) des Holzfällers (`CLEARING_MIN_TREES`). Bäume, die schon ein anderer Holzfäller erreicht,
   zählen nicht. 12 davon muss er zu Fuß erreichen. Ein Platz, von dem aus das nicht geht (Wald auf einer Insel), kommt 5 Minuten lang nicht
   mehr dran.
3. **Wo zuerst:** Gibt es keinen Bauplatz an der Grenze, kommt der Platz zuerst dran, von dem aus der Holzfäller die Bäume auf den meisten
   verdeckten Militärplätzen erreicht. Ein verdeckter Militärplatz ist ein Knoten, auf dem ohne Bäume ein Militärgebäude stehen könnte, das
   neues Land bringt (`GetMilitaryPlacesUnderTrees`). Erreicht kein Holzfäller einen, der nächste daran: Sie arbeiten sich vom Waldrand vor.
   Sonst der Platz mit den meisten Bäumen.
4. **Abstand zu Förstern:** Zwischen einem rodenden Holzfäller und einem Förster liegen mehr als 12 Knoten (Reichweite 6 + 6,
   `GetClearingForesterDistance`), in beide Richtungen: Der Förster würde nachpflanzen, und der rodende würde nie fertig. Denselben Abstand
   hält ein rodender zu einem dauerhaften Holzfäller mit weniger als 12 Bäumen, weil der einen Förster braucht.
5. **Rodende fällen jeden Baum**, auch wenn sein Holz nach der Gesamtverteilung Überschuss ist, und halten nie an.
6. **Rang in der Liste:** nach dem Baumaterial und den Förstern, vor der Ausdehnung (`CLEARING_URGENCY`). Bei vollem Lager rodet die KI nur,
   wenn der Wald die Grenze versperrt.
7. **Aufstieg zum dauerhaften Holzfäller** nur, wenn kein anderer rodender in 12 Knoten steht (Nutzer, 2026-12-25; ganze Regel im
   Abschnitt „Holzfäller: rodend und dauerhaft“).
8. **Leistung messen:** Ein Sammler, bei dem nichts mehr in Reichweite ist, zählt nur mit der Zeit, in der er gearbeitet hat.
9. **Förster nur mit Setzlingen** (`HasSaplings`): Im Lager liegen mindestens 6 Setzlinge (`MIN_SAPLINGS`), oder ein Holzfäller hat Bäume in
   Reichweite (jeder gefällte Baum bringt Setzlinge). Das gilt auch für das Paar aus Förster und Holzfäller auf kahlem Land.

Beispiel: Eine KI besitzt eine Halbinsel, der Weg zum freien Land ist dichter Wald. In Minute 30 findet sie keinen Bauplatz an der Grenze.
Sie setzt einen rodenden Holzfäller an den Waldrand, der den verdeckten Militärplätzen am nächsten ist, 20 GF später den zweiten mit Abstand
dazu, und so weiter, bis kein Wald mit 12 unerreichten Bäumen übrig ist. Nach einigen Minuten ist der erste Platz frei, dort entsteht eine
Barracks. Ist der Wald gefällt, reißt die KI die Holzfäller ab. Braucht sie Holz und ist der letzte im Umkreis übrig, wird dieser dauerhaft
und bekommt einen Förster.

**Ergebnis** (Karte 512 × 512, 4 KI, 3 Stunden, `--wares alot`, Seeds 3, 5, 6, 9, 21, 23, Summe aller 24 KI; je Stand eine Partie je Karte):

| | vorher (`2574fa9`) | nachher |
|---|---|---|
| Land | 260 542 | 356 473 |
| Militärstärke | 3 865 | 6 381 |
| Gebäude | 2 713 | 3 583 |
| Technologien | 736 | 799 |
| Spielminuten mit „kein Bauplatz an der Grenze“ | 440 | 278 |
| KI unter 5 000 Land | 1 | 0 |
| Holzfäller für den Holzbedarf / zum Roden platziert | 407 / 0 | 84 / 1 899 |
| rodende zu dauerhaften Holzfällern aufgestiegen | 123 | 126 |
| mittlere Zeit vom Aufstieg bis zum Auftrag für den Förster | 2,8 Minuten (höchstens 47,8) | 0,3 Minuten (höchstens 8,9) |

- **Kein doppelter Bau:** Nur 5 der 84 Holzfäller für den Holzbedarf entstanden höchstens 6 Knoten neben einem, der in den 30 Minuten davor
  abgerissen worden war.
- **Eingeschlossene KI:** Auf der kleinen Karte 256 × 256 mit Seed 44 blieb Spieler 0 vorher bei 662 Land, jetzt hat er 9 001. Spieler 3 wird
  dort jetzt im Krieg fast ganz erobert (804 Land).
- **Harz, Honig und Obst:** Gefällte Wälder schaden den Sammlern im Wald nicht. Am Ende standen 35 statt 37 ResinTapper, 17 statt 9
  HoneyCollector und 83 statt 39 FruitPicker (die KI besitzt mehr Land).
- **Rechenzeit:** Eine Suche nach Wald dauert im Mittel 7,5 ms, höchstens 18 ms (Release-Version, Seed 5), höchstens eine je Planungsschritt und
  KI. Ein ganzer Planungsschritt dauert im Mittel 8 statt 5 ms, die KI besitzen dabei 37 % mehr Land.

Tests: `EconomyPlannerSuite` (`EveryForestIsCleared`, `NoClearingBesideAForester`, `NoPromotionBesideAnotherClearingWoodcutter`,
`IdleWoodcuttersDoNotLowerTheExpectedOutput`, `NoForesterWithoutSaplings`, `ForestOnAnIslandDoesNotStopTheClearing`), `MilitaryPlacesSuite/ForestAtTheBorderIsCleared`,
`CivTreesSuite/ClearingWoodcutterFellsEveryTree`. Jeder schlägt fehl, wenn man seine Regel zurücknimmt.

#### Förster

Rodende und dauerhafte Holzfäller wie bisher (nächster Abschnitt). Die Zahl der Förster folgt aus den Raten: Die Förster
einer Gruppe dauerhafter Holzfäller müssen zusammen 90 % der Bäume pflanzen, die die Holzfäller fällen
(`FORESTER_COVERAGE`). Ein Förster versorgt die Holzfäller in 8 Feldern; was einer nicht braucht, bekommt der nächste
(`ShareRenewers`). Beispiel nach den Spieldaten: Holzfäller 0,53 Bäume je Minute, Förster 0,78: 2 Förster für 3 Holzfäller.

#### Kein manuelles Anhalten

Die KI hält kein Gebäude mehr selbst an. `StopExcessBuildings`, `StopForesters` und `GuardConstructionMaterial` sind
entfernt. Pausiert die Gesamtverteilung ein Gebäude (Überschuss), ist es freie Leistung für den nächsten Bedarf. Ein
Förster mit vollem Gebiet findet keinen Platz und pflanzt nichts. Der Bericht nennt je Typ, wie viele Gebäude pausiert sind.

#### Fehler, die dabei behoben wurden

- **Gebäude standen für immer mit „Fahne voll“ still** (auch beim Menschen): Ein Arbeiter mit 8 oder mehr Waren wartete auf
  eine ganz leere Fahne, das Spiel lässt aber einen Platz frei (`rttr:SetFlagWorkLimit`, damals 7, seit T84 8). Beispiel: Eine Farm mit
  Sense erntet manchmal 3 Wheat, 3 Thatch und 3 WheatSeed = 9 Waren. Jetzt legt er so viele ab, wie erlaubt sind, und den
  Rest danach (`nofBuildingWorker::GetNumWaresToPutNow`).
- **Das Spiel fror ein**, wenn der KI jedes Baumaterial fehlte: Die Prüfung der Wege wuchs ohne Grenze. Jetzt höchstens
  3000 Prüfungen je Planungsschritt (`MAX_WAY_CHECKS`).
- Der Verbrauch je Minute war in der ersten Spielminute viel zu hoch (geteilt durch wenige Sekunden).

#### Tests und Ergebnisse

Neue Tests: `CivWareValuesSuite` (7 Fälle), dazu in `EconomyPlannerSuite` Soldatenziel nach Lage, kein manuelles Anhalten,
vorhandene Gebäude vor neuen, Umwandler statt weiterer Sammler, Anteil an Tieren je Jäger, Mehrausstoß der Bronzeaxt,
Förster einer Gruppe, Baumaterial für die Ausdehnung vor Wissen, und `MoreWaresThanMayLieAtTheFlag` (volle Fahne). In den
Integrationstests bleiben die 28 Fehlschläge von vorher; `MapTestSuite/HQPlacement` schlägt zusätzlich fehl, allein
gestartet aber auch mit dem alten Stand.

Testpartien (Karte 512 × 512, 4 KI, 3 Stunden, Seeds 3 und 5, Summe über 8 KI; je Stand eine Partie, die Streuung zwischen
zwei Partien ist groß):

| | vorher (`469ef08`) | jetzt |
|---|---|---|
| Gebäude manuell angehalten (Zahl der Befehle) | 5660 | 0 |
| Gebäude am Ende | 982 | 540 |
| davon pausiert oder angehalten | 439 (45 %) | 164 (30 %) |
| Holzfäller | 111 | 80 |
| Förster | 76 | 67 |
| Militärstärke | 916 | 841 |
| KI, die Soldaten herstellen | 5 von 8 | 6 von 8 |

Seed 9 fror vorher in Minute 12 ein. Jetzt läuft die Partie 3 Stunden, alle 4 KI wachsen und stellen Soldaten her.

#### Offen

- **Sägewerke kommen selten:** Sie brauchen einen mittleren Bauplatz. Der ist in den Warenwerten oft so teuer, dass
  Holzfäller in freiem Wald sich schneller bezahlt machen (Beispiel Seed 9: 15 gegen 28 Minuten).
- **Lange Amortisationszeiten:** Der Bedarf wird immer gedeckt, auch wenn sich das Gebäude erst nach Hunderten Minuten
  bezahlt macht. Eine Grenze wäre eine feste Abschreibungszeit; der Nutzer entscheidet.

### Walddichte, Eingänge vor dem Bau, Überschuss verwerten (Stand 2026-12-16)

Auftrag des Nutzers vom 2026-12-16 (nach seiner Testpartie mit der Zielplanung): Förster nur noch für dauerhafte
Holzfäller, neue Regeln für den Aufstieg rodend → dauerhaft, die Walddichte im Gebiet des Försters soll zählen („am Ende
rund doppelt so viel Wald im Gebiet der KI wie vorher“); keine Gebäude mehr, deren Eingang nicht verfügbar ist; der
Composter soll gestaute Saat und Setzlinge verwerten, dafür in Lua ein Eingang „nur Überschuss“. Volle Gestaltungsfreiheit,
„solange die KI besser läuft als jetzt“.

#### Holzfäller: rodend und dauerhaft

Ein **rodender** Holzfäller fällt einen vorhandenen Wald und bekommt keinen Förster. Ist in seiner Reichweite nichts mehr
zu fällen, reißt die KI ihn ab (alte Regel `AIPlayerJH::HandleNoMoreResourcesReachable`); sein Platz wird frei. Ein
**dauerhafter** Holzfäller bleibt stehen und bekommt einen Förster, sobald sein Wald knapp wird.

Grenze `WOOD_LOW_TREES` = 12 Bäume in der Reichweite des Holzfällers (Bäume, die der Holzfäller fällen kann, jede
Größe):

- **Neuer Holzfäller:** Stehen an seinem Platz mindestens 12 Bäume in seiner Reichweite, ist er rodend (die KI setzt die
  Markierung „rodend“ gleich nach dem Platzieren). Mit weniger ist er dauerhaft. Ein Holzfäller, der neben seinem
  Förster gebaut wird (es gab keinen Platz mit genug Bäumen), ist immer dauerhaft, seit 2026-12-25 auch jeder andere im
  Abstand von höchstens 12 Knoten zu einem Förster: Der pflanzt nach, ein rodender würde dort nie fertig.
- **Aufstieg rodend → dauerhaft** (`PromoteClearingWoodcutters`, alle 400 GF): Ein fertiger rodender Holzfäller wird
  dauerhaft, wenn alle vier Bedingungen gelten:
  1. In seiner Reichweite stehen weniger als 12 Bäume (sein Wald ist bald gefällt).
  2. Die Zielwirtschaft braucht mehr Holzfäller (Soll der Zeile Woodcutter), als dauerhafte da sind (fertig, Baustelle
     oder bestellt).
  3. Kein anderer rodender Holzfäller (fertig, Baustelle oder bestellt) steht im Abstand von höchstens 12 Knoten (Nutzer,
     2026-12-25). Neben einem rodenden darf kein Förster stehen, der dauerhafte bekäme also keinen, solange dort gerodet
     wird. Vorher wurden mehrere benachbarte dauerhaft und warteten bis zu 19 Minuten auf einen Förster.
  4. Ein Förster steht schon in 8 Feldern, oder ein Platz für einen Förster passt in seine Reichweite (dieselbe Suche
     wie für einen Förster, siehe unten).

  Mehrere Kandidaten: der nächste an einem Lager zuerst; höchstens 2 Platzsuchen je Prüfung. Log:
  `AUFSTIEG rodender Holzfäller bei (x,y) wird dauerhaft: 9 Bäume in Reichweite, die Zielwirtschaft braucht 7
  Holzfäller, dauerhaft 4`. Gilt eine Bedingung nicht, bleibt er rodend und wird abgerissen, wenn nichts mehr da ist.

Beispiel: Die Zielwirtschaft braucht 6 Holzfäller. Die KI baut 6 in einen großen Wald, alle rodend (je 20 bis 40
Bäume), keiner bekommt einen Förster. Nach 20 Minuten hat der erste nur noch 10 Bäume, aber 2 andere rodende stehen in
seinem Umkreis: Er bleibt rodend, fällt den Rest und wird abgerissen. Der letzte im Umkreis hat noch 10 Bäume, und kein
anderer rodet dort mehr: Er wird dauerhaft (0 von 6 dauerhaft) und bekommt sofort einen Förster. So geht es in jedem Wald
weiter, bis 6 dauerhaft sind. Danach wird keiner mehr dauerhaft, auch der letzte im Umkreis wird abgerissen.

#### Förster

- **Wann:** Nur ein dauerhafter Holzfäller bekommt einen Förster, und erst, wenn in seiner Reichweite weniger als 12 Bäume
  stehen und die Förster in 8 Feldern (fertig, Baustelle, bestellt oder als Auftrag) zu wenig für seine Gruppe pflanzen
  (Raten, seit 2026-12-22; vorher: kein Förster in 8 Feldern). Ein Förster-Auftrag
  entfällt, solange er nicht platziert ist, wenn um seinen Holzfäller wieder mindestens 12 Bäume stehen. Höchstens 2
  Förster-Aufträge warten gleichzeitig; ohne Platz neuer Versuch nach 5 Minuten, kein Militärgebäude dafür (wie bisher).
- **Wo:** in der Reichweite seines Holzfällers, der Platz mit der besten Pflanzfläche (alte Regel
  `AIPlayerJH::FindForesterPosition`), nicht in der Reichweite eines Köhlers, mehr als 12 Knoten von jedem rodenden
  Holzfäller entfernt (seit 2026-12-25), nur wenn es Setzlinge gibt (seit 2026-12-25), und **nur, wo in der Reichweite des
  Försters weniger als `FORESTER_MAX_TREES` = 20 Bäume stehen** (in einen dichten Wald pflanzt er nichts Nützliches).
- **Anhalten:** entfernt am 2026-12-22 (Nutzer: kein manuelles Anhalten). Die Zahl der Förster folgt aus den Raten (siehe
  „KI plant nach Warenwerten“).

Warum vorher so viel Wald entstand: Seit dem 2026-12-15 bekam jeder Holzfäller sofort einen Förster, auch mitten im Wald.
Förster pflanzen ohne Ende, und überzählige Holzfäller wurden angehalten, ihre Förster nicht.

#### Eingänge vor dem Bau

Vorher wartete ein Auftrag der Zielwirtschaft nicht auf seine Eingänge: Er wurde im selben Schritt platziert wie seine
Zulieferer, auch wenn diese keinen Platz fanden, auf Material warteten oder gar nicht gebaut werden konnten. Jetzt
(`CheckInputs`, vor den anderen Regeln) wird ein Gebäude nur gebaut, wenn **jeder Eingang verfügbar** ist. Ein Eingang
(ein Platz in `inputs`, bei mehreren Waren reicht eine davon) ist verfügbar, wenn eines gilt:

1. ein fertiges Gebäude stellt ihn her (herstellbar: es arbeitet oder hat in den letzten 10 Minuten eine Ware
   hergestellt),
2. er ist Überschuss,
3. das Lager reicht für ein weiteres Gebäude (Prognose minus 10 Minuten Verbrauch des neuen Gebäudes bleibt bei 0 oder
   darüber), oder
4. ein Erzeuger ist im Bau (Baustelle, bestellte Baustelle oder in diesem Schritt platziert) **und liefert bald**
   (`WillBeMadeSoon`, seit 2026-12-29, siehe „Keine Gebäude ohne Eingänge“).

Ein Eingang, den das Gebäude selbst herstellt (Saatgut der Plantagen), zählt nicht. Zusätzlich: Wartet schon ein Gebäude
desselben Typs auf Eingänge (gemessen über 10 Minuten: unter 50 % gearbeitet und mindestens die Hälfte der fehlenden
Zeit auf Eingänge gewartet), kommt kein weiteres, solange der Eingang kein Überschuss ist.

Ein wartender Auftrag ist blockiert (`RetryCondition::Kind::Input`, jeden Schritt neu geprüft) und fragt kein
Baumaterial an. Im Bericht: `Brewery … blockiert: Eingang Grain fehlt: nicht im Lager, kein Gebäude stellt ihn her, kein
Erzeuger im Bau` bzw. `Eingang Grain: ein Brewery wartet schon auf Eingänge`.

Beispiel: Soldaten brauchen Bier. Die Zielwirtschaft will eine Brauerei, zwei Getreidefarmen und einen Brunnen. Die
Farmen und der Brunnen stehen weiter oben in der Liste. Solange keine Farm im Bau ist (z. B. weil Bretter fehlen), wartet
die Brauerei. Seit 2026-12-29 kommt sie erst, wenn die Farm geerntet hat: Getreide muss wachsen.

#### Keine Gebäude ohne Eingänge (F-256, Nutzer 2026-12-29: „Ja“)

Anlass: Ein AdobeProducer stand die halbe Partie ohne Fibers da. Die KI hielt sie für gesichert, weil ein Woodcutter im
Bau war, der LindenBast bringen *kann*. Fünf Regeln:

1. **Eine Ware zählt nur mit ihrer Quelle** (`CanMakeAt`). Bringt ein Woodcutter eine Ware nur von bestimmten Bäumen, müssen
   an seinem Platz mindestens `MIN_TREES_FOR_WARE` = 6 davon stehen. Beim Hunter muss ein passendes Tier in der Nähe sein.
2. **Ohne möglichen Zulieferer kein Gebäude** (`IsOutOfReach`). Früher kostete so ein Eingang 100 000 Arbeitsminuten, und
   das Gebäude kam trotzdem, wenn es das einzige war. Jetzt scheidet es aus, und die KI sucht den Weg zum Eingang (Land,
   Forschung). Ausnahme: Das Lager reicht für `SUPPLY_FROM_STOCK_MINUTES` = 10 Minuten.
3. **Der Abnehmer wartet auf langsame Zulieferer** (`WillBeMadeSoon`). Ein Woodcutter oder ein DiggingPit im Bau reicht
   weiter: Er liefert sofort. Eine Plantage und eine Zucht müssen erst geliefert haben, ebenso ein Zulieferer, dem selbst
   noch etwas fehlt. *Beispiel:* FiberFarm und AdobeProducer kommen nicht mehr zusammen. Der AdobeProducer kommt, wenn
   die ersten Fibers da sind, statt 10 bis 20 Minuten leer zu stehen.
4. **Nur bauen, was auch beliefert wird** (`IsOutbid`). Sind die Eingänge nach den Preisen der Inputverteilung woanders viel
   mehr wert (ein Schritt bringt weniger als `OUTBID_SHARE` = 75 % ihres Preises) und bekommt der Typ noch nichts, wartet der
   Auftrag. Nicht für Nahrung, Wasser und Wärme der Siedler und nicht für Gebäude, die nur Wissen bringen sollen.
5. **Aufräumen** (`TearDownStarvedWorkshops`). Eine Werkstatt, die `STARVED_MINUTES` = 20 Minuten wegen fehlender Eingänge
   nichts hergestellt hat und deren Eingänge niemand mehr herstellt, reißt die KI ab. Nicht, wenn der Forschung sonst
   Wissenspunkte fehlen.

Tests: `NoBuildingWithoutAPossibleSupplier`, `OnlyAQuickSupplierCountsWhileItIsBuilt`, `StarvedWorkshopIsTornDown`,
`NobodyBuildsAConsumerThatWouldGetNothing`.

#### Überschuss verwerten (Composter)

**Spielregel** (alle Spieler): Ein Eingang kann in Lua `surplusOnly = true` haben, z. B.
`inputs = { { tags = "compostable", surplusOnly = true } }` beim Composter. So ein Eingang

- bestellt und nimmt nur Waren, die die Gesamtverteilung des Spielers gerade nicht will (Zustand „Überschuss“ oder vom
  Spieler angehalten), und nie ein Produkt des Gebäudes selbst (der Composter nimmt keinen Kompost),
- fragt nichts an (zählt nicht als offene Anfrage) und ist kein fehlender Eingang (Diagnose, Bericht),
- und ein Gebäude mit so einem Eingang hält die Gesamtverteilung nie an, auch wenn sein Produkt nicht gewollt ist.

Im Gebäudefenster steht hinter dem Eingang „(surplus only)“. Für die KI ist so ein Eingang kein Eingang
(`Recipe::surplusInputs`): Er erzeugt keinen Bedarf, und das Gebäude wartet nicht auf ihn.

**KI, Ziel 6 „Überschuss verwerten“** (`PlanDisposal`): Für jeden Gebäudetyp mit einem Eingang „nur Überschuss“ zählt
die KI die Waren dieses Eingangs, die die Gesamtverteilung nicht will und die über der Schwelle eines Überschusses
liegen (Lager minus max(16, 10 × Verbrauch je Minute)). Sind es zusammen mindestens 32 Waren, braucht die Zielwirtschaft
so viele dieser Gebäude, dass der Überschuss in 20 Minuten verwertet ist, dazu was netto hinzukommt (Bilanz der letzten 10
Minuten, wenn positiv), höchstens 3 je Typ. Findet keiner einen Bauplatz, kommt kein Militärgebäude dafür. Diese Gebäude
werden nie als überzählig angehalten.

Beispiel: 80 Setzlinge und 40 Saatkörner liegen im Lager, alle Überschuss, Schwelle je Ware 16: Überschuss 64 + 24 = 88.
Ein Composter schafft etwa 3 Schritte je Minute (je Schritt eine Ware): 88 ÷ 20 = 4,4 je Minute → 2 Composter.

#### Fehler, die dabei behoben wurden

- **Tempo 1179123338 %:** `Content::GetTool(GoodType::Nothing)` las für einen leeren Werkzeugplatz Speicher hinter dem
  Feld der Werkzeuge. Je nach Speicherinhalt bekam das Gebäude ein riesiges Tempo (und arbeitete entsprechend schnell)
  oder keins. Jetzt ist ein leerer Platz kein Werkzeug.
- **Gebäude hören auf zu arbeiten (Weizenfarmen):** Ein Arbeiter, der wartet, weil die Gesamtverteilung sein Gebäude
  angehalten hat, wurde nur geweckt, wenn eine Ware kam oder die Gesamtverteilung den Wechsel bei ihrer Berechnung sah.
  Gibt eine Forschung ein noch gebrauchtes Produkt frei (Bauernhof: WheatSeed und Thatch nach „agriculture“), ist
  das Gebäude sofort frei, ohne dass es jemand merkt; mit vollen Eingängen kam keine Ware mehr, und der Arbeiter wartete
  für immer. Jetzt prüft jedes Gebäude alle 400 GF, ob sein Arbeiter wartet, obwohl es nicht angehalten ist, und stößt
  ihn an.
- **Speicherfehler im Planer:** Die Baukosten-Einträge sind mit `GoodType::Nothing` aufgefüllt; der Planer schrieb dafür
  hinter die Felder `hasUse_` und `isMaterial_` in fremden Speicher. Behoben.
- **Daten des Nutzers (Commit `47776b5`):** In workshops.lua fehlte bei der Bakery eine schließende Klammer der
  `inputs` (Ladefehler, der Zivilisationsmodus startete nicht). In byproducts.lua hat der Well `amount = 0.9`; das war
  ein Ladefehler, weil Nebenprodukte nur ganze Zahlen kannten. Jetzt gibt es Kommazahlen (siehe unten). In
  techtree.lua kostete die Technologie „fortification“ `cost = { Stones = 4 }`; „Stones“ ist keine Ware, sondern nur ein
  Tag, und Kosten müssen Waren nennen (Ladefehler). Jetzt `cost = { Cobblestones = 4 }`.

#### Nebenprodukte mit Kommazahl

Überholt (2026-12-22): Nebenprodukte gibt es nicht mehr. Eine feste Menge je Arbeitsschritt, auch mit Komma, ist jetzt
`{ "WoodenBucket", amount = 0.9 }` in `recipes` (Abschnitt „Gruppen aus Eingängen und Produkten“).

#### Leistung (Debug-Version: 0,5 Bilder je Sekunde)

Gemessen mit `ai-battle` (Karte 512 × 512, 4 KI, 2 Stunden Spielzeit, Build mit Optimierung und eingeschalteten
Prüfungen) und `perf`:

- **Summen der Karte (`MapProfile::GetTotal`, `GetTotalOwned`):** Jeder Aufruf summierte alle 4096 Regionen der Karte
  (mit Speicheranforderungen je Region). Der Planer ruft das für jeden geprüften Weg auf: 54 % der gesamten Rechenzeit
  des Spiels. Jetzt laufende Summen, die jede neu gezählte Region anpasst. Ein Planungsschritt brauchte im Mittel 8,5
  bis 9,4 ms, jetzt 1,3 bis 1,5 ms; eine ganze Testpartie 303 bis 340 s, jetzt 87 bis 93 s. In der Debug-Version von
  Visual Studio ist der Unterschied größer (dort sind Speicheranforderungen und Feldzugriffe viel teurer).
- **Pflanzflächen:** Ob ein Kartenobjekt an einem Knoten natürlich wächst, wurde für jeden geprüften Knoten neu bestimmt
  (Suche nach Namen in allen Regeln des Kartengenerators). Jetzt einmal je Knoten und Objekt berechnet
  (`ClimateMap::GetGrowthCache`); Klima und Gelände ändern sich im Spiel nicht. Der Planer kennt die pflanzenden
  Gebäudetypen einmal (`planterTypes_`) statt alle 168 Typen je geprüftem Platz.
- **Prüfung beim Zerstören von Objekten:** `EventManager::DestroyCurrentObjects` prüfte in Debug-Builds für jedes
  zerstörte Objekt, ob es noch Ereignisse hat, und durchsuchte dafür alle Ereignisse des Spiels (12 % der Rechenzeit mit
  Prüfungen). Jetzt nur noch mit der Definition `RTTR_SLOW_ASSERTS`.
- **Prüfung `start != dest` beim Wegesuchen:** Die alte KI suchte einen Weg vom Bauplatz eines Jägers zu einem Tier,
  das genau auf dem Bauplatz stand (`AIPlayerJH::AnimalsInRange`). In Debug-Builds hielt das Spiel dort an (Haltepunkt,
  dann Ausnahme); die Testpartie Seed 3 brach so ab. Ein Tier auf dem Platz zählt jetzt ohne Wegesuche als erreichbar;
  ebenso im Planer (`HasUnitsForHarvester`, Zielregionen).

Die KI plant weiter alle 20 GF (Stufe „schwer“).

#### Nur bauen, wohin ein Lagerträger kommt (2026-12-30)

Ein Lagerträger geht höchstens `porterDistance` = 200 Knoten vom Lager weg (`transport.lua`), bis zum 30.12. waren es 40. Eine
Baustelle dahinter bekommt nie Material. *Beispiel aus einer Testpartie, noch mit 40:* Eine KI hatte nur das Hauptquartier. Alle 14 Baustellen lagen 41 bis 55 Knoten
weit weg, das Hauptquartier war voll, und die Technologie „Storage“ für das Storehouse fehlte noch. Es bewegte sich nichts
mehr, 30 Lagerträger hatten keine Arbeit, und die Siedler verhungerten.

1. **Plätze:** Militärgebäude und Lager baut die KI bis 200 Knoten vom nächsten Lager entfernt, alles andere nur bis 40, denn von
   dort gehen die Leute selbst ins Lager. Gerechnet wird der Weg auf den Straßen bis zu einer Fahne und von dort die Luftlinie
   (`IsTooFarForPorters`).
2. **Storehouse:** Liegt der einzige gute Platz weiter weg, baut sie ein Storehouse in seine Richtung, höchstens 160 Knoten vom
   nächsten Lager entfernt (`HasFarPlace`, `FindPlaceTowardsFarPlace`).
3. **Forschung:** Darf sie noch kein Storehouse bauen, erforscht sie „Storage“ zuerst, sobald die Lager zu 70 % voll sind, die
   Lagerträger nicht nachkommen oder ein guter Platz zu weit weg liegt.
4. **Abriss:** Eine Baustelle, die 3 Minuten lang kein Lagerträger erreicht (die Straße wurde länger als gedacht), reißt sie ab,
   sperrt den Platz 10 Minuten und will dort ein Storehouse (`RemoveSitesOutOfReach`). Nicht, wenn in der Nähe schon eins
   gebaut wird.

#### Baustelle ohne Anschluss an das Straßennetz

Fehler (bestand schon vor dieser Änderung): Findet eine Baustelle des Planers keinen Anschluss an das Straßennetz
(`AIConstruction::ConnectFlagToRoadSytem`: keine angeschlossene Fahne in 14 Feldern, seit 2026-12-24 für Militär 24, oder der Weg führt über mehr als 2
Felder hintereinander, auf denen keine Fahne stehen kann, z. B. zwischen Kartenobjekten wie PeatDeposit), reißt
`BuildJob::BuildMainRoad` sie ab und sperrte nur genau diesen Knoten (`failed_penalty`). Dann suchte die alte KI für
denselben Gebäudetyp selbst einen neuen Platz (`AddBuildJob`), und der Planer setzte im nächsten Schritt dieselbe
Baustelle ein Feld daneben wieder hin. Testpartie Seed 5, Spieler 3: bis zu 600 Militär-Baustellen in 30 Minuten an
derselben Stelle; das Militärgebäude für die Ausdehnung kam nie zustande, die KI wuchs nicht mehr.

Jetzt (`BuildJob::SetFromPlanner`, `EconomyPlanner::OnSiteNotConnected`): Bei einer Baustelle des Planers sucht die alte
KI keinen neuen Platz mehr. Der Planer sperrt alle Plätze im Umkreis `NO_ROAD_RADIUS` = 3 um die abgerissene Baustelle
für `NO_ROAD_GFS` = 12000 GF (10 Minuten bei normaler Geschwindigkeit), für Wirtschaftsgebäude (`IsPlaceValid`), Förster
und Militärgebäude (`SearchMilitaryPlace`). Log: `KEIN ANSCHLUSS Barracks bei (64,218): Baustelle ohne Anschluss an das
Straßennetz abgerissen, Plätze im Umkreis 3 für 12000 GF gesperrt`. Baustellen der alten KI selbst (ohne Planer)
verhalten sich wie bisher.

**Wohnhäuser der KI am Wasser** (2026-12-31): Die KI sucht für ein Wohnhaus zuerst in ihrem ganzen Land einen Platz, von dem die
Bewohner zu Fuß ein Ufer mit Süßwasser erreichen (`fetchDistance`, 40 Knoten; `EconomyPlanner::NeedsShore`, `civ::getShoreDistances`).
Erst wenn keiner frei ist, nimmt sie einen anderen. Dort hängen die Bewohner allein an den Brunnen, und die beliefern auch Kitchen und
Brewery. *Beispiel (Testpartie, Karte 3):* Bei einer KI verdursteten 169 Leute, die meisten in Hütten ohne Ufer, während ihr Land im
Mittel zu 94 % mit Water versorgt war. Test: `SettlersDrinkAtALake`.

**Baustellen, die ihren Weg verlieren oder nie einen bekommen** (2026-12-31): Alle paar Sekunden prüft
`AIPlayerJH::CheckForUnconnectedBuildingSites` jede Baustelle, die älter als 1 Minute ist, auf einen Weg zu einem Lager. Fehlt er, baut
die KI eine Straße. Ist nach 5 Minuten (`MAX_UNCONNECTED_MINUTES`) keine möglich, reißt sie die Baustelle ab, und der Planer sucht einen
anderen Platz. Vorher geschah nichts, solange irgendein Bauauftrag lief, also fast immer, und eine Straße, die nirgends hinführt, zählte
als Anschluss. *Beispiel (Testpartie):* Der erste FirewoodSplitter einer KI stand 3 Stunden ohne Straße da. Er zählte als „im Bau“, also
kam kein zweiter, die Wärme lag bei 1 %, und 51 Siedler erfroren.

#### Tests und Ergebnisse

Neue Tests: `EconomyPlannerSuite` – `NoForesterInADenseForest`, `ForesterWhenTheForestThins`,
`NoForesterBesideAForester`, `NewWoodcutterInAForestIsClearing`, `ClearingWoodcutterBecomesPermanentWhenNeeded`,
`ClearingWoodcutterInAForestStaysClearing`, `ForesterStopsInADenseForest`, `ConsumerWaitsForItsInput`,
`SurplusIsComposted` (ersetzen `EveryWoodcutterGetsAForester` und `ClearingWoodcutterBecomesPermanent`);
`CivInputsSuite` – `SurplusOnlyInputTakesOnlySurplus`, `SurplusOnlyIsReadFromLua`,
`WorkerWakesWhenTheDistributionReleasesTheBuilding`; `CivToolsSuite` – `EmptyToolSlotIsNoTool`; `CivContentSuite` –
`ByproductWithAFraction`; `EconomyPlannerSuite` – `SiteWithoutRoadBlocksItsSurroundings`. Ganzer Lauf von
`Test_integration`: nur die 11 bekannten Fehlschläge.

Testpartien (`ai-battle`, Karte 512 × 512, 4 KI, Startwaren normal, 3 Stunden, Seeds 3, 5 und 9), vorher (Stand
`47776b5` mit den Datenkorrekturen) gegen nachher (Summe bzw. Spanne über alle 12 KI):

| Wert | vorher | nachher |
| --- | --- | --- |
| Militärstärke nach 2 Stunden | 830 | 925 |
| Militärstärke nach 3 Stunden | 1721 | 1743 |
| erster Soldat (Mittel der KI, die Soldaten herstellen) | Minute 103 | Minute 90 |
| KI, die Soldaten herstellen | 11 von 12 | 10 von 12 |
| Land nach 3 Stunden | 98 858 | 91 900 |
| Walddichte im eigenen Land nach 2 Stunden (Mittel) | 17,4 % | 13,0 % |
| Composter je KI | 0 | 2 bis 3 |
| Rechenzeit einer Partie (3 Stunden) | 527 bis 542 s | 110 bis 117 s |

Ohne die Sperre bei fehlendem Straßenanschluss (erster Stand dieser Änderung) waren es nach 3 Stunden nur 1526: Die
Schleife „Baustelle setzen, abreißen, daneben setzen“ traf mit der neuen Wirtschaft andere Stellen. Je Seed (Militärstärke
nach 3 Stunden, vorher → nachher): Seed 3: 680 → 536; Seed 5: 465 → 566; Seed 9: 576 → 641. In Seed 3 stellt Spieler 3
keine Soldaten her (Getreidefarmen noch im Bau, die Brauerei wartet), in Seed 5 Spieler 2 vorher wie nachher keine.
Mittlere Walddichte der ganzen Karte etwa 9 %, im Startgebiet 27 bis 31 %. Weniger Gebäude und etwas weniger Land: Gebäude
ohne Eingang werden nicht mehr gebaut. Offen: Setzlinge stauen sich weiter (145 bis 322 je KI nach 2 Stunden), weil der
Composter nur bis zur Schwelle max(16, 10 × Verbrauch) verwertet und Setzlinge wenig verbraucht werden.

### Eselzucht, Platz für Meiler, Sammler nur für Wissen (Stand 2026-12-25)

Freigabe des Nutzers vom 25.12. zu T65 bis T68 nach den Testpartien (`claude/analyse-2026-12-25-testpartien.md` im
Projekt). Zwei weitere Regeln daraus gelten für alle Spieler: „Älteste Ware zuerst“ (mit T84 entfallen) und
„Werkzeugvorrat nur aus übrigen Eingängen“ (seit 2026-12-31 gibt es keinen Vorrat mehr, Abschnitt „Gesamtverteilung“,
Regel 4).

#### Eselzucht (F-208, entfallen mit T84 „Transport und Träger“)

Die KI baute einen DonkeyBreeder, sobald eine viel genutzte Straße keinen Esel bekam. Seit T84 tragen Esel im
Zivilisationsmodus nichts mehr auf Straßen. Esel sind seit T85 Transportmittel aus der DonkeyFarm (Technologie
`pack_animals`, Abschnitt „Volumen und Transportmittel“).

**Dabei behoben (`EconomyPlanner::NeedsPlantsToStart`):** Eine GrainFarm, die nur KangarooGrass anbaut, verbraucht kein
WheatSeed. Die KI schloss daraus, dass ein leeres Lager für „0 je Minute“ reicht, und baute GrainFarms für Wheat, auf
denen nie Weizen wuchs. Jetzt muss mindestens 1 Saatgut dieser Pflanze im Lager liegen, sonst braucht die Farm wilde
Pflanzen dieser Art in Reichweite. Test: `AINeedsSeedOfEachPlant`.

Tests: `DonkeyBreederForABusyRoad`, `NoDonkeyBreederWithoutGrain`, `NoDonkeyBreederWithADonkeyInStock`,
`DonkeyBreederStopsWithEnoughDonkeys`.

#### Platz für Meiler (F-209)

Ein Meiler braucht einen freien Knoten im Umkreis von 3 um den Charburner, dessen 6 Nachbarn auch frei sind (keine Gebäude,
Fahnen, Straßen, Bäume, Felder, anderen Meiler; `nofCharburner::CanPlacePileAt`).

1. Die KI setzt einen Charburner nur dorthin, wo mindestens 3 Meiler gleichzeitig stehen können
   (`EconomyPlanner::CountPilePlaces`, `MIN_PILE_PLACES`). Haus, Fahne und die Straße, die ihn anschließt, sind dabei
   abgezogen; wohin sie führt, steht vorher nicht fest, also zählt die ungünstigste Richtung. Freies Land hat Platz für 7.
2. Danach hält die KI seinen Umkreis frei: keine Straßen hindurch (`AIInterface::FindFreePathForNewRoad`), keine zweite
   Straße für ihn selbst, keine Gebäude oder Fahnen (`AIPlayerJH::SetCharburnerNodes`), keine Felder einer neuen Plantage.
   Gebäude, die schon vorher dort standen, dürfen angeschlossen werden.
3. **Für alle Spieler:** Hat ein Charburner alle Eingänge, aber im Umkreis weder einen Meiler noch Platz für einen,
   meldet er einmal „No space for a charcoal pile in range“. Die KI reißt ihn daraufhin ab und plant neu. Ein schwelender
   Meiler oder ein Feuer sind kein Grund für die Meldung, sie verschwinden von selbst.

Tests: `CharburnerNeedsSpaceForPiles`, `RoadsKeepAwayFromACharburner`, `CivCharburnerSuite` (3 Fälle).

#### Sammler nur für Wissen (F-211)

Ein Sammler, den die KI nur wegen seiner Wissenspunkte baut (Quarry, DiggingPit, OreCollector, Mine), kommt nur an ein
Vorkommen, das ihm mindestens 60 Minuten reicht (`KNOWLEDGE_SOURCE_MINUTES`, `GetLongSourceUnits`). Beispiel: Die Quarry
nimmt je Arbeitsschritt einen Stein. Ist das Vorkommen leer, reißt die KI sie ab, und ihre Punkte sind weg. Gibt es keinen
solchen Platz, wählt die KI ein anderes Gebäude, ein Militärgebäude kommt dafür nicht. Wird die Ware gebraucht, darf der
Sammler wie bisher auch an ein kleines Vorkommen. Nachwachsende Vorkommen reichen immer. Tests:
`KnowledgeHarvesterNeedsALongSource`, `NoKnowledgeHarvesterAtASmallSource`, `SmallSourceIsGoodEnoughForWares`.

Eine Fishery nur für Wissen baut die KI nicht, solange Fish Überschuss ist: Sie stünde von Anfang an still. Damit nicht
statt jeder Fishery ein ebenso stiller Jäger kommt, ist ein Hunter, von dessen Waren genug da ist, die letzte Wahl
(`KnowledgeOption::standsStill`): nur, wenn kein anderes Gebäude die Punkte bringt. Gebäude, die Wissensmedien
herstellen, sind von diesen Regeln nicht betroffen. Tests: `KnowledgeFisheryWhileFishIsNeeded`,
`NoKnowledgeFisheryWhileFishIsSurplus`.

#### Ergebnis der fünf Regeln (F-207 bis F-211)

Vorher `ad2271a`, nachher mit allen fünf Regeln. 10 Zufallskarten (Seeds 21, 31, 41, 42, 44, 51 bis 55; Startwaren viel, bei
Seed 31 sehr wenig; Seed 41 Inseln, Seed 42 heiß und trocken, Seed 44 256 × 256, sonst 512 × 512), je 4 KI, 2 Stunden, je Stand
eine Partie je Karte. Summen über alle 40 KI:

| Wert | vorher | nachher |
| --- | --- | --- |
| KI, bei denen irgendwann mindestens 10 Waren über 10 Minuten an Flaggen lagen (ohne KI mit vollem Lager) | 7 | 1 |
| Höchstwert solcher Waren bei einer KI | 51 | 11 |
| Eselzuchten bestellt / fertig seit 15 Minuten / davon ohne Weizen | 0 / 0 / 0 | 10 / 9 / 0 |
| Charburner mit mindestens 30 Minuten Arbeit, die nie Kohle machten | 15 von 55 | 0 von 48 |
| Kohle je Charburner und Stunde mit Eingängen | 16,3 | 22,8 |
| Kupfer- und Bronzewerkzeuge hergestellt / nie benutzt | 1 672 / 1 365 | 1 006 / 715 |
| Waffen und Schilde hergestellt | 2 559 | 3 062 |
| Waffen und Schilde je 100 Kohle | 34 | 47 |
| Quarry nur für Wissen gebaut / wieder abgerissen | 300 / 270 | 93 / 66 |
| Fishery gebaut / ohne einen Fang | 446 / 160 | 80 / 2 |
| Militärstärke | 4 530 | 4 775 |
| Land | 317 000 | 318 273 |
| Technologien | 1 068 | 1 080 |

Land und Technologien sind damit gleich geblieben (gepaarter Unterschied je KI nach 2 Stunden: Land +3 % ± 3 %, Technologien
+0,3 ± 0,7). Tests: kein neuer Fehlschlag, bekannt sind 9.

## Notizen aus den Lua-Dateien, Schritt 1 (Stand 2026-11-24)

Sammlung aller Notizen und Antworten des Nutzers: Projektdokument `claude/notizen-2026-11-22-lua-kommentare.md`,
Antworten im Dokument „S2 Modding – Offene Fragen zu den Lua-Notizen“ (Claude Docs). Umgesetzt in Schritt 1:

- **`kind` als Liste (A2):** `kind = "Ore"` oder `kind = { "Fibers", "BasicRoofMaterial" }` in `rttr:AddWare` und
  `rttr:SetWare`. `properties` bleibt unverändert (nur sie gibt `inheritProperties` weiter). Code:
  `WareDesc::kind`, `BuiltinWareDesc::kind` als `std::vector<std::string>` (gelesen mit `parseTagQuery`),
  `Content::SetTags`. Daten: „BasicRoofMaterial“ bei Holz, Brettern, Steinen und Thatch von `properties` nach `kind`
  (F-31), LoamBrick `kind = { "Stones", "BasicRoofMaterial" }` (F-25).
- **`worker.tool` entfernt (C4):** Der Arbeiter einer Werkstatt hat kein Werkzeug mehr; das Feld `tool` ist ein
  Ladefehler. Jeder Helfer wird ohne Werkzeug Arbeiter einer Werkstatt, auch ohne Werkzeugreform
  (`JOB_CONSTS[custom].tool` = `GoodType::Nothing`). Werkzeuge einer Werkstatt gibt es nur über `tools`; ohne `tools`
  braucht sie kein Werkzeug und arbeitet mit Tempo 100 (`makeDefaultTools(GoodType::Nothing)`). Die ObsidianWorkshop
  hatte `tools = { baseSpeed = 25 }` ohne Werkzeugtypen (immer 25 %); laut Nutzer (F-32) soll sie kein Werkzeug haben,
  die Zeile ist entfernt (Tempo 100).
- **Oder-Voraussetzung (D1):** `requires = { "storage", { "milling", "animal_husbandry" } }`: eine Liste in der Liste
  heißt „mindestens eine davon“, sie braucht mindestens 2 Einträge; jede Technologie darf nur einmal vorkommen.
  `TechnologyDesc::requirements` und `Technology::requirements` sind Gruppen (`std::vector<std::vector<…>>`),
  `civ::getTechState` prüft je Gruppe, das Forschungsfenster zeigt „A oder B“. Daten: „UndergroundMining“ verlangt
  `{ "milling", "animal_husbandry" }` statt „agriculture“ (beide setzen Ackerbau voraus).
- **Startvorrat der KI nach Tags (B1):** Jeder Eintrag von `rttr:SetAIStartStockNoSurplus` ist eine Tag-Abfrage, jede
  passende Ware bekommt die Regel. Gerechnet wird wie bisher im Wirtschaftsplaner: Startvorrat übrig je Ware, für eine
  Warengruppe die Summe ihrer Waren (Antwort F-7). Daten: `{ "BasicBuildingMaterial", "Fish", "Bread", "Meat" }`.
- **Gebäudegrenze der KI (B2, entfernt 2026-12-22):** `rttr:SetAIBuildingLimit{ base = 5, perArea = 1, areaSize = 331 }`, alle drei Pflicht.
  Grenze = base + perArea × ⌊Land ÷ areaSize⌋, ohne „mindestens 1 Gebiet“ (F-8). `perStartArea` gibt es nicht mehr.
- **Aufräumen:** erledigte Notizen entfernt, jede Ware und jedes Kartenobjekt in einer Zeile, keine
  „PLATZHALTER“-Markierungen mehr (Projektregel; in `world.lua` bleibt der Originalwert als „Original: …“ stehen,
  `platzhalterPakete` heißt `standardPakete`), Beschreibung der Technologie „Well“ (war der Text der
  Knochenschnitzerei), WP-Summen im Kopf von `techtree.lua`.
- **Eingebaute Waren ändern (A3, Antworten des Nutzers 2026-11-24):** `rttr:SetWare` ersetzt `rttr:SetWareTags`:
  `rttr:SetWare{ Wood = { name = "PineLog", kind = { "Wood", "Softwood" }, properties = { ... } } }`, alle Felder
  optional. `name` ist der neue Bezeichner und zugleich Anzeigename und Name-Tag (kein eigenes `title`). Danach heißt die
  Ware in allen Lua-Dateien so (`Content::FindGood` findet sie nur noch unter dem neuen Namen); der alte Name trifft sie
  nur noch als Tag, wenn er in `kind` steht. `look` und `transport` nennen weiter die Originalnamen (Originalgrafik,
  Original-Transportpriorität); die Originalnamen bleiben deshalb für neue Waren gesperrt. Ein umbenanntes eingebautes
  Werkzeug bleibt sein Werkzeugtyp (`Content::GetToolTypeOf`). Verhalten im Spiel unverändert (der Holzfäller legt
  weiter `GoodType::Wood` ab). Code: `BuiltinWareDesc`, `parseBuiltinWare` (`CivContentDesc.*`),
  `WorldDescription::builtinWares`, `GameDataLoader::SetWare`, `Content::GetBuiltinName` und `builtinNames_`,
  `WARE_NAMES` zeigt den neuen Namen. Kein neuer Spielstand nötig (gespeichert wird der Warentyp, nicht der Name).

## Notizen aus den Lua-Dateien, Schritt 2: Warengrenze (Stand 2026-11-24)

Punkt A1 der Notizensammlung (wares.lua „Das Warenlimit muss dringend aufgehoben oder auf über 500 erhöht werden“,
Antwort des Nutzers F-1: 512 Plätze, mehr später durch eine Zahl im Code).

- **Plätze:** `GoodType` hat 2 Byte (`uint16_t`) und 512 freie Plätze (`CustomLast = Custom0 + 511`, Werte 40–551,
  `Nothing` = 552). Werkstätten (`BuildingType`) und Berufe (`Job`) haben je 128 freie Plätze (Werte 40–167 bzw.
  38–165) und bleiben 1 Byte groß. Mehr Plätze: nur `CustomLast` ändern (bei Waren bis 65 494 freie Plätze möglich,
  bei Werkstätten und Berufen höchstens 215 bzw. 217, sonst muss auch dort der Typ 2 Byte bekommen). Jeder Platz kostet
  auch leer Speicher und Rechenzeit (Tabellen je Ware, Schleifen über alle Waren), deshalb nicht unnötig groß wählen.
- **Speichern und Netzwerk:** Jede Ware wird mit 2 Byte geschrieben (`helpers::pushEnum<uint16_t>`, gelesen mit
  `popEnum<GoodType>`, das den Typ des Enums nimmt). Die Liste der Waren einer geplanten Anfrage (`SetPlannedDemand`,
  `WareDistribution::planned_`) hat ihre Länge jetzt mit 2 Byte bzw. variabler Länge statt 1 Byte, damit eine
  Tag-Gruppe mehr als 255 Waren haben kann.
- **Versionen:** Spielstand-Daten 32 (`SerializedGameData.cpp`), ältere Spielstände laden nicht mehr (Fehlermeldung
  „Game data version … is too old“, Projektregel: keine Kompatibilität mit alten Spielständen). Spielbefehle Version 4
  (`GameCommand.cpp`), ältere Replays werden abgelehnt (`Replay::LoadHeader`), weil ihre Waren 1 Byte haben.
- **Fenster:** Lager, Warenübersicht (`iwWares`, `iwBaseWarehouse`) und Gesamtverteilung (`iwWareDistribution`)
  hatten schon Seiten, die mit der Zahl der benutzten Waren wachsen; leere Plätze werden nicht gezeigt. Das Baumenü
  (`iwAction`) zeigt alle freigeschalteten Gebäude einer Größe untereinander (5 je Zeile); bei sehr vielen Werkstätten
  einer Größe wird es entsprechend hoch.
- **Rechenzeit:** Schleifen über alle Waren, die oft laufen (Prognose `civ::EconomyForecast`, Wirtschaftsplaner,
  Gesamtverteilung, `takeEconomySnapshot`), laufen nur über die vorhandenen Waren: `civ::Content::GetGoods()` liefert
  `GoodType(0)` bis `GoodType(GetNumGoods() - 1)`, die eingebauten Waren und die belegten Plätze (Lua belegt die Plätze
  lückenlos ab `Custom0`). `Content::GetToolTypeOf` baut die Namen der eingebauten Werkzeuge nur einmal.
  `EconomyPlanner::GetWareStatus` liefert für unbenutzte Plätze einen leeren Stand (sie haben keine Gruppe mehr). Ohne
  diese Änderungen dauerte ein KI-Testspiel (512 × 512, 4 KI, 3 h) rund 20 % länger; mit ihnen gleich lang wie mit 64
  Plätzen.
- **Stapelspeicher:** Tabellen je Ware sind 5-mal so groß. Unter Windows hat das Hauptprogramm 1 MB Stapelspeicher.
  Deshalb liegt die Prognose in `WareDistribution::Update` auf dem Heap, `GamePlayer::SuggestPact` kopiert den
  Zielspieler nicht mehr (das kopierte den ganzen Spieler, rund 180 KB) und `CreatePlayers` baut die Spieler direkt im
  Vektor.
- **Tests:** `CivContentSuite/AllSlotsCanBeUsed` (512 Waren und 128 Werkstätten laden, eine mehr ist ein Ladefehler),
  `CivContentSuite/WaresInHighSlotsAreSaved` (Waren auf Plätzen über 255 überstehen Speichern und Laden).
- **Freigeschaltete Waren (eigener Commit):** Die Waren, die der Nutzer wegen der Grenze auskommentiert hatte, sind
  aktiv: Reed, Hemp, Flax, LindenBast, BirchBark, Beeswax, Honey, Resin, Pitch, Tar, Bitumen, Asphalt, Firewood
  (wares.lua, „Warenlimit von 64 erreicht, deswegen werden diese Waren ausgeblendet“) und WoodenHammer (wares.lua,
  Werkzeug in tools.lua, Produkt der WoodWorkshop laut Notiz „WoodenHammer erst wenn Warengesamtzahl erhöht wurde“).
  Beeswax hatte `look = "Coin"`, der eingebaute Name ist „Coins“ (sonst Ladefehler). Außer WoodenHammer stellt noch
  kein Gebäude diese Waren her. Weiter auskommentiert sind die Werkstätten AsphaltDrawer, BitumenProducer und
  FirewoodSplitter (workshops.lua): AsphaltDrawer hat `worker.look = "AsphaltDrawer"` (kein eingebauter Beruf) und
  verbraucht den Tag „Bucket“ (ein Werkzeug) als Eingang, BitumenProducer hat `look = "Leatherworks"` (eingebaut heißt
  es „LeatherWorks“), und keine der drei steht im Technologiebaum.

## Notizen aus den Lua-Dateien, Schritt 3: Eingänge als Plätze (A4, Stand 2026-11-24)

Antworten des Nutzers (24.11.): höchstens 10 Eingänge (F-6), aus einem gemischten Platz die Ware, von der am meisten dort
liegt (F-4 b), Menge je Arbeitsschritt (F-5 a), der Verbrauch hängt nur vom Arbeitsschritt ab und nie davon, wie viele
Waren herauskommen; Minen-Nahrung ein Platz mit 6 Plätzen.

- **Lua:** `inputs = { "Wood", { tags = "Food", amount = 1, storage = 6 }, { tags = { "Bretter", "Nadelholz" } } }`.
  Jeder Eintrag ist ein Platz für alle Waren der Tag-Abfrage, auch gemischt. Kurzform (Text oder Liste) = `amount` 1.
  `amount` 0,01 bis 99 Waren je Arbeitsschritt, `storage` 1 bis 99 Plätze (Standard: `storage` der Werkstatt, Standard
  6). Mehr als 10 Einträge, `amount` über `storage` und das alte Feld `consume` sind Ladefehler. Code: `InputDesc`
  (`CivContentDesc.h`, `parseInput`), `MAX_WORKSHOP_INPUTS`.
- **Daten:** `InputSlot` (`BuildingTypes.h`: Waren, `amount` in Hundertsteln, `storage`) in
  `BldWorkDescription::inputs`. Eingebaute Gebäude bekommen je Ware aus `waresNeeded` einen Platz
  (`BuildingWorkDescTable::operator[]`). `useOneWareEach = false` gibt es nur noch für die eingebauten Minen (ein
  Schritt braucht eine Ware in irgendeinem Platz und nimmt eine aus dem vollsten), Werkstätten haben immer `true`.
- **Verbrauch (`nobUsual`):** Je Platz die Waren je Ware (`InputStock::counts`), die bestellten Waren und das im Voraus
  Verbrauchte (`prepaid`, Hundertstel). Ein Schritt braucht je Platz ⌈(amount − prepaid) / 100⌉ Waren (mindestens 0) und
  beginnt erst, wenn jeder Platz sie hat. Danach `prepaid = prepaid + genommen · 100 − amount`. Beispiele: 0,5 → 1, 0, 1,
  0 …; 1,5 → 2, 1, 2, 1 …; 2 → 2 je Schritt. Aus einem gemischten Platz wird Stück für Stück die Ware mit den meisten
  Stücken genommen, bei Gleichstand die zuerst definierte. `lastConsumedWare_` ist die zuletzt aus dem ersten Platz
  verbrauchte Ware (Spielstand); sie bestimmt das Produkt bei `inheritProperties` (Zu jeder Ware des ersten Platzes muss
  es genau ein Produkt geben).
- **Bestellung:** Wie bisher alle 210 GF eine Ware für den nächsten Platz (reihum), dazu nach dem Verbrauch: hat der
  Platz weniger als (Waren eines Schritts + 1), werden so viele Waren bestellt, wie ein Schritt braucht (mindestens 1),
  solange Platz ist. Bestellt wird mit `GamePlayer::OrderWare(Warenliste)`: das nächste Lager mit einer der Waren, dort
  die erste der Liste, die es hat. Eine Ware ohne Bestellung (vom Hersteller verteilt) kommt in den ersten Platz, der sie
  nimmt und noch Platz hat (`FindInputFor`); ebenso `CalcDistributionPoints`. Seit diesem Schritt wird nie über
  `storage` hinaus bestellt (vorher konnte nach dem Verbrauch eine Ware zu viel kommen).
- **KI:** `Recipe::inputs` ist eine Liste von `RecipeInput` (Waren, `amount`), `Recipe::inputWares` alle Waren. Ein
  Platz mit einer Ware wird wie bisher ein einzelner Eingang behandelt, ein Platz mit mehreren Waren wie bisher „einer
  davon“ (Gruppe). `EconomyPlanner::InputSlotSuffices`, Prognose: Nennverbrauch je Ware = Schritte × amount, bei
  mehreren Waren durch ihre Zahl geteilt; stehende Gebäude verbrauchen Schritte × amount.
- **Fenster:** eine Zeile je Platz mit bis zu 8 Feldern (vorhandene Waren nacheinander, leere Felder mit der ersten
  Ware), darunter „Anzahl/storage“, bei `amount` ≠ 1 dazu „(0.5 je Schritt)“. Ab 4 Plätzen wird das Fenster je Platz
  29 Pixel höher. Die eingebauten Minen behalten ihre Anzeige 3 × 2.
- **Spielstand:** Version 33, ältere werden abgelehnt.
- **Daten des Nutzers:** Fisch, Fleisch und Brot haben den Tag „Food“ (`rttr:SetWare`, Honig hat ihn schon).
  CopperMine `inputs = { { tags = "Food", storage = 6 } }`; TinMine und LimeMine `inputs = { "Wood", { tags = "Food",
  storage = 6 } }` (Holz mit `storage = 2`, laut Notiz „immer 1 Wood, aber nur eines der drei Nahrungen“); SpinningMill
  `{ { tags = "Fibers" } }`; AdobeProducer `{ "Loam", { tags = "Fibers" } }`. Die erfüllten Notizen sind entfernt. Die
  ObsidianWorkshop bekommt „adhesive“ noch nicht, laut Notiz erst, wenn Klebstoffe auf der Karte gesammelt werden.
- **Prüfung:** Vor der Umstellung der Lua-Daten gab der Umbau (Plätze in `nobUsual`, KI, Fenster, mit den alten Daten)
  in den KI-Testspielen (512, 4 KI, 3 h, Kartenzufall 5 und 9) Zeile für Zeile dieselbe Ausgabe. Tests
  `CivInputsSuite` (Lua, Menge 0,5 / 1,5 / 2, gemischter Platz, alle Plätze nötig, Spielstand).

## Notizen aus den Lua-Dateien, Schritt 3: Arbeitsschritte je Produkt und Werkzeug-Ratios (Stand 2026-11-25)

Antworten des Nutzers (24./25.11.): Arbeitsschritte je Produkt „funktioniert exakt gleich wie das outputRatio, nur dass
es an einzelne Outputs gekoppelt ist“; Schreibweise `outputs = { "CopperSpear", { "CopperSword", steps = 1.5 } }`;
nicht zuerst die Ware fertig machen, für die Reste angespart sind („Wenn ein Arbeitsschritt fertig ist, kommt der nächste
Arbeitsschritt, egal ob das die selbe Ware betrifft. Angesparte Arbeitsschritte bleiben erhalten.“); 25.11.: „man spart
immer nur für eine Ware an, nicht ein allgemeines outputRatio. Also für jede Ware gibt es einen individuellen Sparwert.
Nach jedem Arbeitsschritt wird neu gewählt.“ (ersetzt die Antwort „das gewählte Produkt bleibt gewählt, bis das
Angesparte reicht“ und die Regel vom 12.11., nach der bei mehreren Waren je Schritt jede einzeln gewählt wurde);
outputRatio und inputRatio der Werkzeuge als Zahl für alles oder je Tag („Coal = -0.25 reduziert den Kohleverbrauch um
0.25 oder inputRatio = -0.2 reduziert den Input aller Waren“).

- **Lua, Werkstatt:** Ein Eintrag von `outputs` darf `steps` haben: `{ "CopperSword", steps = 1.5 }` (Tag-Abfrage wie
  bisher, dazu `steps` mehr als 0 bis 99, mindestens 0,01, Standard 1). Andere Felder im Eintrag sind ein Ladefehler.
  Trifft ein Eintrag mehrere Waren, gilt `steps` für jede. Code: `parseOutput`, `WorkshopDesc::outputSteps`, `CustomBuilding::productSteps`, `GetProductSteps`,
  `GetAllProducts`.
- **`output` entfällt (Nutzer 2026-11-25: „Lösche einfach output und lass outputs diese Rolle übernehmen“):** Jede
  Werkstatt mit Produkt hat `outputs`. Ein Eintrag ist eine Tag-Abfrage (Text = ein Tag, Liste = alle diese Tags), jede
  Ware, die er trifft, ist ein Produkt: `outputs = { "GeritzterKnochen" }` = alle geritzten Knochen (früher
  `output = "GeritzterKnochen"`), `outputs = { { "Saw", "Copper" } }` = die Ware mit beiden Tags (früher
  `output = { "Saw", "Copper" }`). Trifft ein Eintrag keine Ware oder kommt eine Ware zweimal vor, ist das ein
  Ladefehler. `outputs` geht jetzt auch für Sammler, Plantagen und Minen (genau ein Produkt) und mit `inheritProperties`
  Ohne `outputs`: Bibliothek oder Plantage, die nur pflanzt. `output` in Lua ist ein Ladefehler mit
  Hinweis auf `outputs`. Code: `WorkshopDesc::outputs` (Feld `output` entfernt), `Content` (alle Treffer jedes
  Eintrags). Alle Werkstätten in `workshops.lua` umgestellt.
- **Lua, Werkzeug:** `outputRatio` und `inputRatio` in `rttr:AddTool` sind eine Zahl (gilt für alle Produkte bzw. alle
  Eingänge) oder eine Tabelle `{ Tag = Zahl }` (gilt nur für Produkte mit dem Tag bzw. für Eingänge, deren Waren alle den
  Tag haben). Beide Formen auch negativ: `outputRatio` −8 bis 8, `inputRatio` −99 bis 99. Ein Tag, den keine Ware hat,
  ist ein Ladefehler. Trifft ein Produkt mehrere Tags der Tabelle, zählen alle (additiv). Code: `parseToolRatio`,
  `ToolDesc`, `ToolInfo::outputRatioByTag`/`inputRatioByTag` (Tag → alle Waren mit dem Tag), `GetOutputBonus`,
  `GetInputBonus`, `GetBestOutputBonus`.
- **Rechnung je Arbeitsschritt (alle Gebäude):** Jedes Produkt eines Gebäudes hat einen eigenen Sparwert
  (`nobUsual::productSavings_`, Hundertstel, Spielstand; Produkte mit 0 fehlen in der Liste). Zu Beginn jedes
  Arbeitsschritts wird das Produkt des Schritts gewählt; die Sparwerte spielen dabei keine Rolle. Werkstätten aus Lua:
  Gesamtverteilung oder Wissen, bei einem Produkt dieses, mit `inheritProperties` nach der Ware, die der Schritt aus dem
  ersten Eingang verbraucht hat (`nofCustomWorker::StartWorking`, `chosenProduct_` im Gebäude, Spielstand); eingebaute
  Gebäude wie bisher (Metallwerk zu Beginn, Waffenschmiede am Ende des Schritts). Am Ende des Schritts
  (`nobUsual::TakeNumProducts`) kommt der Ertrag des Schritts (outputRatio des Gebäudes + Werkzeuge mit dem Tag-Bonus
  für dieses Produkt, 0 bis 8) auf den Sparwert dieses Produkts; es entstehen Sparwert / `steps` Stück dieses Produkts,
  der Rest bleibt bei ihm. Alle Stück eines Schritts sind dieselbe Ware (`ProduceExtraWare` entfällt), jedes mit seinen
  Nebenprodukten. Beispiel outputRatio 1, Speer 1, Schwert 1,5: Schritt 1 Schwert → Schwert 1,0, nichts; Schritt 2
  Speer → ein Speer, Speer 0, Schwert weiter 1,0; Schritt 3 Schwert → Schwert 2,0, ein Schwert, 0,5 bleiben beim Schwert.
  outputRatio 2,5 mit Speer gewählt: 2 Speere, 0,5 bleiben beim Speer.
- **Bestellungen (Gesamtverteilung):** Eine Bestellung wird erst abgehakt, wenn das Produkt entsteht. Bei der Wahl ist
  bekannt, wie viele Stück der Schritt macht (`nobUsual::GetNumMadeInStep`: Sparwert + Ertrag mit den Werkzeugen des
  Schritts, geteilt durch `steps`); so viele Bestellungen werden abgehakt (`civ::processOrders`, aufgerufen von
  `chooseProduct`, von `startedWorkStep` bei einem Produkt und bei `inheritProperties` mit mehreren Produkten nach dem
  Verbrauch). Ein Schritt, der nur spart, lässt die Bestellung offen; das bestellte Produkt wird weiter zuerst gewählt.
  Vorher wurde die Bestellung bei jeder Wahl abgehakt, auch wenn der Schritt (outputRatio unter 1) nichts ergab.
- **Werkzeuge eines Schritts:** `BeginWorkStep` merkt sich die Werkzeuge in Gebrauch (`stepTools_`, Spielstand), bevor
  sie sich abnutzen. Sie zählen für den ganzen Schritt (Ertrag am Ende und Verbrauch der Eingänge), auch wenn eines zu
  Beginn kaputt geht. Produkte, die mit diesen Werkzeugen 0 ergeben, werden nicht gewählt (außer alle haben 0). Hat
  kein Produkt mehr als 0, arbeitet das Gebäude nicht (die Eingänge bleiben liegen).
- **Eingänge:** Waren je Schritt = `amount` des Platzes + `inputRatio` der Werkzeuge (für alle bzw. für die Tags, die
  alle Waren des Platzes haben), mindestens 0 (der Platz braucht nichts) und höchstens `storage` × 1 (sonst könnte das
  Gebäude nie arbeiten). Die Rechnung mit `prepaid` bleibt (`nobUsual::CalcInputAmount`, `GetInputAmount`). Geprüft wird
  mit den Werkzeugen in Gebrauch, verbraucht mit denen des Schritts (in derselben Spielrunde, also gleich); nimmt ein
  Schritt weniger, als er bräuchte (nur möglich, wenn sich die Werkzeuge dazwischen ändern), verfällt der Rest. Die
  eingebauten Minen (eine beliebige Nahrung je Schritt) beachten `inputRatio` nicht.
- **Fenster:** „Ertrag“ zeigt während eines Schritts den Ertrag für dessen Produkt (sonst ohne Tag-Bonus), „(x je
  Schritt)“ die Menge mit den Werkzeugen in Gebrauch.
- **KI:** `Recipe::outputRatio` (outputRatio des Gebäudes ohne Werkzeuge) und `Recipe::outputSteps`. Die Prognose
  rechnet die Nennleistung (nur solange keine Messung da ist) jetzt mit dem Ertrag: jedes Produkt bekommt einen gleichen
  Teil der Arbeitsschritte, je Minute also Schritte je Minute / Anzahl der Produkte × outputRatio / seine `steps`;
  Nebenprodukte je Produkt (`EconomyForecast::ProducedPerBuilding`, `nominalProducts_` = alle Produkte zusammen). Vorher zählte jeder Schritt als eine Ware, eine Werkstatt mit
  outputRatio 0,5 wurde doppelt so stark geschätzt. Bei outputRatio 1 und `steps` 1 ist das Ergebnis gleich wie vorher.
  Die Güte eines Werkzeugs für die Bestellung ist Tempo + bester Ertragsbonus (`GetBestOutputBonus`), mindestens 0.
- **Spielstand:** Version 35 (34 hatte für kurze Zeit ein allgemeines Angespartes), ältere werden abgelehnt. Der
  Arbeiter einer Werkstatt speichert kein Produkt mehr.
- **Tests:** `CivProductStepsSuite` (Lua, Produkt mit 2 Schritten, eigener Sparwert je Produkt, neue Wahl in jedem
  Schritt, mehrere Stück desselben Produkts in einem Schritt, Bestellung erst beim Herstellen abgehakt, Werkzeug-Bonus
  je Tag und für alle, Produkt ohne Ertrag wird nicht gewählt, negativer Bonus, inputRatio für alle, je Tag und bis 0,
  Spielstand).
- **Testspiele** (512 × 512, 4 KI, 3 h, Kartenzufall 5 und 9, ausgelieferte Daten):

| Kartenzufall | Land (Summe) | Gebäude | Militärstärke wächst ab (Ende) |
|---|---|---|---|
| 5 vorher (A4) | 32 277 | 1 130 | P1 2:17 (134), P2 2:05 (140), P0 und P3 nie |
| 5 allgemeines Angespartes (`df2e9c1`) | 34 885 | 1 152 | P1 2:13 (134), P2 1:27 (171), P3 2:22 (127), P0 nie |
| 5 Sparwert je Produkt | 32 524 | 1 084 | P0 2:18 (115), P2 2:07 (140), P3 2:59 (106), P1 nie |
| 9 vorher (A4) | 40 174 | 1 245 | P0 2:29 (146), P1 2:46 (116), P2 2:06 (132), P3 1:54 (129) |
| 9 allgemeines Angespartes (`df2e9c1`) | 36 866 | 1 171 | P0 1:51 (147), P1 2:04 (128), P2 1:57 (112), P3 1:55 (124) |
| 9 Sparwert je Produkt | 32 132 | 1 145 | P0 1:54 (140), P1 2:49 (113), P2 1:54 (131), P3 2:04 (126) |

  Mit einem Sparwert je Produkt dauert es bei Werkstätten mit vielen Produkten und outputRatio unter 1 länger, bis das
  erste Stück jedes Produkts entsteht (ObsidianWorkshop 7 Produkte mit 0,8, Copperworks 5 mit 0,5, Bronzeworks 9 mit
  0,8): jedes Produkt braucht eigene Schritte. Auf Dauer ist die Menge je Schritt gleich.

## Notizen aus den Lua-Dateien, Schritt 4: Militärgebäude in Lua (C5, Stand 2026-11-25)

Nutzer (25.11.): Vor C1 (eingebaute Gebäude aus Lua steuern) kommen Militärgebäude in Lua, „weil sie auch im Grundspiel
drinnen sind und du sie nicht adden kannst, bevor du Militärgebäude in Lua geadded hast“. Bestätigt: die Felder
soldiers, radius, Sichtweite, coins (F-12), dazu armor; die alte KI wählt nach den Werten statt nach dem Typ, mit den
Rollen nach der sortierten Reihenfolge („Ok, sieht gut aus“).

- **Lua:** `rttr:AddWorkshop{ name = "Palisade", title = "Palisade", size = "small", cost = { BasicBuildingMaterial = 3 },
  look = "Barracks", knowledge = { MWP = 1 }, military = { soldiers = 3, radius = 9, vision = 14, coins = 1, armor = 1 } }`.
  - `soldiers` (größte Besatzung, 1–255), `radius` (Landradius in Knoten, 1–255), `coins` (Plätze für Goldmünzen,
    0–255) sind Pflicht. `vision` (Sichtweite in Knoten vom Gebäude, 1–255) ist freiwillig, Standard Radius + 5 wie bei
    den eingebauten. `armor` (Plätze für Rüstungen, Leder-Addon, 0–255) ist freiwillig, Standard wie `coins`. Die
    Grenze 255 kommt vom Spielstand (Besatzungsregler, Münzen und Rüstungen je 1 Byte). Nur ganze Zahlen.
  - `look` muss Barracks, Guardhouse, Watchtower oder Fortress sein (Grafik, Positionen der Fahnen, Index `size` im
    Gebäude). `size` small, medium oder large, nicht mine.
  - Erlaubt sind nur name, title, description, size, cost, look, knowledge und military. worker, inputs, outputs,
    workTime, waitTime, storage, tools, outputRatio, library, collect, plant, mine, warehouse und aiNearBorder sind ein
    Ladefehler, ebenso `recipes`.
  - Code: `MilitaryDesc`, `WorkshopDesc::military` (`CivContentDesc`), `civ::MilitaryValues`,
    `CustomBuilding::military`, `Content::IsCustomMilitary`, `Content::GetMilitaryValues` (eingebaute aus den Tabellen in
    `MilitaryConsts.h`, je Volk). Kein Arbeiter (der Berufsplatz bleibt leer wie beim Lager aus Lua).
- **Spiel:** `BuildingProperties::IsMilitary` ist für diese Gebäude wahr, die Fabrik baut ein `nobMilitary`. Es nimmt
  Besatzung, Radius, Münzen, Rüstung und Sichtweite aus `Content::GetMilitaryValues` (`GetMaxTroopsCt`,
  `GetMilitaryRadius`, `GetMaxCoinCt`, `GetMaxArmorCt`, neu `nobBaseMilitary::GetVisualRange`: Radius + 5, beim
  Militärgebäude `vision`). Alles andere (Besetzen, Angriff, Eroberung, Besatzungsregler, Beförderung, Rüstung,
  Wissenspunkte ab Fertigstellung, Niederlage) gilt wie bei den eingebauten, weil es über `IsMilitary` und
  `nobMilitary` läuft. Spielstand unverändert (der Index `size` ist der der Grafik).
- **Suchweite:** Land und Sicht suchen Militärgebäude in `Content::GetMilitarySearchSquares()` Militärquadraten (je
  20 Knoten) statt fest 3: so viele, dass Gebäude bis 2 × größter Radius + 2 und bis zur größten Sichtweite gefunden
  werden, mindestens 3 (mit den eingebauten bleibt es 3). Betroffen: `GameWorld::CreateTerritoryRegion`,
  `GameWorld::IsPointCompletelyVisible`. Angriffe bleiben bei 3 (Laufweg höchstens 40 Knoten).
- **Fenster:** Das Militärgebäude-Fenster wird breiter, wenn mehr als 10 Soldaten, Münzen oder Rüstungen hineinpassen
  (22 Pixel je Platz); die Knöpfe rechts rücken mit. Im Baumenü stehen Militärgebäude aus Lua je nach Größe im passenden
  Reiter und sind nur wählbar, wo auch die eingebauten erlaubt sind (`iwAction`). Im Produktivitätsfenster fehlen sie
  wie die eingebauten.
- **KI (alte KI und Planer):** `Content::GetMilitaryBuildings()` = alle Militärgebäude, sortiert nach `soldiers`, dann
  `radius`, dann Reihenfolge der Definition (eingebaute zuerst); ersetzt `BuildingProperties::militaryBldTypes`. Rollen
  (`AIConstruction`): kleinstes = 1., Wachstube = 2. (`GetGuardhouseRole`), Wachturm = vorletztes
  (`GetWatchtowerRole`), größtes = letztes; „klein“ = 1. oder 2. (`IsSmallMilitary`, früher Baracke oder Wachstube),
  „groß“ = letztes oder vorletztes (`IsBigMilitary`, früher Wachturm oder Festung). Ist das Gebäude einer Rolle nicht
  erforscht, weicht die KI aus wie bisher. Umstieg auf ein größeres Gebäude an Plätzen, um die fast nichts bebaubar ist
  (`Jobs.cpp`): das erste der Reihenfolge mit größerem `size`. Platzsuche im Grenzland wie bei den eingebauten.
  Militärgebäude aus Lua werden nicht wie Werkstätten um die Lager herum gebaut (`AIPlayerJH`, `BuildingPlanner`),
  sondern wie die eingebauten über die Militäraufträge. Mit den vier eingebauten ist die Wahl genau wie vorher.
  Beispiel mit der Palisade: Baracke (2), Palisade (3, Radius 9), Wachstube (3, Radius 12), Wachturm (6), Festung (9);
  die Palisade hat die Rolle der Wachstube.
- **Katapult-Grenze** (Addon, Einstellung „proportional“): Militärgebäude aus Lua zählen wie das Gebäude ihres `look`
  (Baracke 1/8, Wachstube 1/4, Wachturm 1/2, Festung 1).
- **Tests:** `CivMilitarySuite` (Lua mit Standardwerten, Ladefehler, Reihenfolge und Suchweite, Rollen der alten KI,
  Land bis Radius 9, Sicht bis 14, Spielstand, Abriss).

## Notizen aus den Lua-Dateien, Schritt 5: Eingebaute Gebäude aus Lua steuern (C1 Teil 1, Stand 2026-11-25)

Punkt C1 der Notizensammlung (workshops.lua „alle Gebäude sollten hier als lua Werkstatt stehen oder zumindest von hier
aus ansteuerbar sein“, knowledge.lua und tools.lua „braucht man nicht mehr, wenn die Gebäude alle in workshops.lua
stehen“). Entscheidungen des Nutzers (25.11.):

- Zeiten in **Frames** wie im Original (`JOB_CONSTS`), auch bei `rttr:AddWorkshop` (bisherige Sekunden × 20).
- Neues Feld **`waitAfterTime`** (Frames; Standard wie im Original, bei Werkstätten 5).
- Die Arbeitsweisen sind nicht fest: Später darf ein eingebautes Gebäude jede Arbeitsweise von `rttr:AddWorkshop`
  bekommen (Steinbruch mit `collect = { object = "LoamDeposit" }`, Fischer, Jäger usw.). Das ist Teil 3.
- „Der Beruf heißt Miner wie bei allen Minen“: Ein Beruf ist in allen Gebäuden derselbe; verschiedene `worker.title`
  oder `worker.look` für denselben Beruf sind ein Ladefehler. Der Brunnen hat kein `worker` (Gehilfe).
- Außen vor (Arbeitsweise, Eingänge und Produkte bleiben fest; nur cost, knowledge, tools, outputRatio, aiNearBorder):
  Eselzucht, Werft, Katapult, Spähturm, Tempel. Dazu Hauptquartier (knowledge, Lagerkapazität) und Hafen (knowledge,
  Lagerkapazität, aiNearBorder; Baukosten fest).
- Die Addons für die Reichweite von Holzfäller, Förster und Steinmetz haben im Zivilisationsmodus keine Wirkung mehr.
- Eingebaute Objekte (Bäume, Steinhaufen, Fische, Tiere, Getreidefelder, Weinreben, Kohlenmeiler) bleiben vorerst ihren
  eigenen Gebäuden vorbehalten (Notiz unten, „Später: eingebaute Objekte für andere Gebäude“).
- In workshops.lua steht für jedes eingebaute Gebäude ein vollständiger Eintrag mit den jetzigen Werten. Die alten
  Funktionen `rttr:SetBuildingCost`, `rttr:SetBuildingKnowledge`, `rttr:SetBuildingTools`,
  `rttr:SetBuildingOutputRatio` und `rttr:SetWarehouseCapacity` sind entfernt; ein Aufruf ist ein Ladefehler, der die
  Ersetzung nennt. `buildingcosts.lua` und `knowledge.lua` sind gelöscht, die Listen in `tools.lua` und `storage.lua`
  entfernt (`SetFlagWorkLimit` bleibt). Die Notiz G (Dämmung/Stabilität) steht jetzt in `wares.lua`.
- Reihenfolge: Teil 1 (alle Werte außer Eingängen und Produkten, Frames, `waitAfterTime`, Datenumzug, gleiche
  Testspiele), Teil 2 (inputs, outputs, steps, inheritProperties, outputChoice für eingebaute Gebäude), Teil 3
  (Wechsel der Arbeitsweise).

### Teil 1 (umgesetzt)

- **Lua:** `rttr:SetBuilding{ name = "Woodcutter", ... }` (`GameDataLoader::SetBuilding`, `BuiltinBuildingDesc` in
  `CivContentDesc.*`, `WorldDescription::builtinBuildings`). Jedes Gebäude höchstens einmal. Kosten, Wissenspunkte,
  Werkzeuge, Ertrag und Lagerkapazität landen in den bisherigen Tabellen (`buildingCosts`, `buildingKnowledge`,
  `buildingTools`, `buildingOutputRatios`, `warehouseCapacity`); die Prüfungen dort bleiben.
- **Felder je Gebäude** (`Content::applyBuiltinBuildings`, ein nicht erlaubtes Feld ist ein Ladefehler):
  - Hauptquartier: knowledge, warehouse. Hafen: knowledge, warehouse, aiNearBorder. Lagerhaus: title, description,
    size, cost, look, knowledge, aiNearBorder, warehouse.
  - Militärgebäude: title, description, size, cost, look (eines der vier), knowledge, military.
  - Eselzucht, Werft, Katapult, Spähturm, Tempel: cost, knowledge, tools, outputRatio, aiNearBorder.
  - Produktionsgebäude: title, description, size, cost, look, worker (nicht Brunnen), knowledge, tools, outputRatio,
    storage (nur mit Eingängen), workTime (nicht Jäger), waitTime, waitAfterTime (nicht Sammler und Plantagen),
    aiNearBorder; `collect = { radius }` bei Holzfäller, Steinbruch, Fischer, Jäger; `plant = { radius }` bei Förster,
    Bauernhof, Weinberg, Köhler; `mine = { resource }` bei den vier Minen.
  - Werte: `workTime` 1–65535, `waitTime` 1–65535, `waitAfterTime` 0–65535 (0 = 1 Frame), Radius 1–20, `storage` 1–99,
    `warehouse.capacity` 1–100000, `size` "mine" genau bei Minen, `mine.resource` Granite/Coal/Iron/Gold oder ein Erz aus
    `rttr:AddOre`.
- **Spiel:**
  - Namen: `BUILDING_NAMES`, `BUILDING_HELP_STRINGS` und `JOB_NAMES` nehmen title/description/worker.title; ein englischer
    Originalname wird weiter übersetzt (die Texte laufen durch `_()`). Grafik: `civ::getLook` für Gebäude (auch
    `Loader::getBuildingSprites`, Stopp-Schilder des Militärgebäudes) und Beruf.
  - Größe: `BUILDING_SIZE` → `Content::GetBuiltinSize`.
  - Zeiten: Alle Arbeiter lesen `Content::GetWorkTimes(Gebäude)` (`work`, `wait`, `waitAfter`) statt
    `JOB_CONSTS[Beruf]` (nofWorkman, nofBuildingWorker, nofFarmhand, nofArmorer, nofSkinner, nofHunter). Die Zeiten
    gelten je Gebäude, nicht je Beruf (die vier Minen können verschieden schnell sein). Werkstätten: `workGFs`,
    `waitGFs`, `waitAfterGFs` direkt aus Lua.
  - Radius: `nofFarmhand::GetWorkRadius(BuildingType)` = `Content::GetWorkRadius` (Werkstätten: collect/plant;
    eingebaute im Zivilisationsmodus: `collect`/`plant` oder der Originalwert 6/6/8/7/2/2/3, ohne Addons), außerhalb
    des Modus wie bisher nach Beruf und Addon. Benutzt vom Sammeln und Pflanzen, vom Förster (Felder des Bauernhofs
    freihalten), Jäger (`HUNTER_RADIUS` 19 als Standard), Prognose und KI.
  - Mine: `nofMiner::GetRequiredResType` = `Content::GetMineResource`. Das Produkt steht seit Teil 2 in `outputs`.
  - Lagerplätze: `storage` setzt `numSpacesPerWare` und die Plätze aller Eingänge.
  - Militär: `Content::GetMilitaryValues` nimmt `military` und `look` der eingebauten Militärgebäude.
- **KI:** `AIConstruction::IsAllowedNearBorder` = `Content::IsAINearBorder` (die Liste `BUILDINGS_NEAR_BORDER` ist
  entfernt, ihr Inhalt ist der Standard). Alte KI: Platz einer eingebauten Mine nach ihrem Erz (`FindCustomMinePosition`
  nimmt jetzt das Erz), Jagdgebiet nach dem Radius des Jägers, Holzfäller-Radius aus dem Inhalt. Planer: Rezept-Takt aus
  `GetWorkTimes`, Reichweite nach Gebäude, Quelle der Minen nach ihrem Erz.
- **Werkstätten:** Zeiten jetzt in Frames (workshops.lua umgerechnet × 20, gleiches Spiel). Sammler und Plantagen haben
  kein `waitAfterTime` (Ladefehler).
- **Prüfung:** Zwei Testspiele (Zufallskarte 512, 4 KI, 3 h, Seed 5 und 9) sind nach dem Filter Zeile für Zeile gleich
  wie vor der Änderung. Tests: `CivBuiltinBuildingsSuite` (ausgelieferte Werte = Original, Werte aus Lua, Ladefehler,
  Kohlemine baut Eisen ab), `GameData/LoadBuiltinBuildings`, `GameData/DetectInvalidBuiltinBuildings`; die Tests der
  Kosten, Werkzeuge, Erträge, Lager und Wissenspunkte nutzen `rttr:SetBuilding`.

### Teil 2: Eingänge und Produkte (umgesetzt 2026-11-25)

Entscheidungen des Nutzers (25.11.):
- Keine eigene Schreibweise für „genau diese Ware“. Stattdessen werden die eingebauten Waren umbenannt, deren Name
  zugleich eine Warenart ist. Der ursprüngliche Name kommt als Tag in `kind` (`wares.lua`, `rttr:SetWare`):

  | eingebaut | neuer Name | Tag |
  |---|---|---|
  | Stones | Cobblestones | Stones |
  | Tongs, Hammer, Axe, Saw, PickAxe, Shovel, Crucible, Scythe, Cleaver | IronTongs, IronHammer, IronAxe, IronSaw, IronPickAxe, IronShovel, IronCrucible, IronScythe, IronCleaver | der alte Name |
  | Sword | IronSword | Sword |
  | Shield | IronShield | Shield |
  | Armor | LeatherArmor | Armor |

  Grund: Jeder Eintrag in `outputs` ist eine Tag-Abfrage. `"Stones"` träfe auch LoamBrick (kind Stones), `"Axe"` auch die
  Kupfer-, Bronze- und Obsidianäxte. Bow, Rollingpin und RodAndLine heißen weiter so (keine andere Ware hat diese
  Tags). Folgen in den Daten: `tools.lua` nennt die Werkzeuge mit den neuen Namen (`AddTool{ ware = "IronAxe" }`), die
  Technologiekosten in `techtree.lua` nennen `Cobblestones`. Baukosten `Stones = 4` treffen weiter Cobblestones und
  LoamBrick (wie vorher). Im Spiel heißen die Waren so (alle Schilde „IronShield“, `Content::GetBuiltinName` über
  `ConvertShields`).
- Nahrung der Minen: Variante B, wie bei TinMine und LimeMine: `inputs = { { tags = "Food", storage = 6 } }`, ein
  gemischter Platz mit 6 Plätzen, 1 beliebige Nahrung je Arbeitsschritt (auch Honig, Tag Food). „any“ des alten
  Modells ist genau so ein gemischter Platz; nicht nachbilden lässt sich nur die alte Aufteilung in 3 getrennte
  Plätze mit je 2. Das `inputRatio` der Werkzeuge wirkt jetzt auch in den eingebauten Minen.
- Testspiele nur noch, um zu prüfen, ob alles läuft; keine Vergleiche der KI.
- Köhler: Jeder Gang zum Meiler, der Holz oder Getreide bringt (Anlegen und Aufschichten), verbraucht alle Eingänge
  einmal, mit dem `inputRatio` der Werkzeuge. Die Stufen des Meilers bleiben.
- Neue Projektregel: Neue Erklärungen im C++-Code auf Deutsch, bestehende englische Kommentare bleiben; die deutschen
  Texte im Spiel und in den Lua-Daten bleiben vorerst.

Regeln:
- `rttr:SetBuilding` hat bei den Produktionsgebäuden zusätzlich `inputs`, `outputs` (mit `steps`), `inheritProperties`,
  Bedeutung wie bei `rttr:AddWorkshop`. Ohne `inputs`/`outputs` gilt das Originalspiel; `inputs = { }`
  heißt: keine Eingänge. `inheritProperties` nur mit `outputs` im selben Eintrag (Ladefehler).
- Sammler (Holzfäller, Steinbruch, Fischer, Jäger): genau 1 Produkt, `inputs` seit 2026-12-23 erlaubt (vorher nicht). Förster: `inputs` (je Pflanzen
  verbraucht), keine `outputs`. Bauernhof, Weinberg: `inputs` je Pflanzen verbraucht, Ernten braucht nichts, genau 1
  Produkt. Köhler: siehe oben, genau 1 Produkt. Minen: genau 1 Produkt. Alle anderen: bis zu 10 Eingänge, beliebig
  viele Produkte (Gesamtverteilung, Wissensmedien nach dem Bedarf der Forschung).
- Eselzucht, Werft, Katapult, Spähturm, Tempel, Lager und Militärgebäude haben keine dieser Felder.
- Ein Eingang aus Lua: jeder Arbeitsschritt braucht von jedem Eingang seine Menge (`useOneWareEach`); Plätze `storage`
  des Eingangs, sonst `storage` des Eintrags, sonst die Zahl des Originalspiels.
- Das Produkt „IronShield“ ergibt das Schild des eigenen Volkes (`nofBuildingWorker::TakeStepProduct`).
- Ein anderes Produkt als das des Originalspiels trägt der Arbeiter wie ein Träger
  (`nofBuildingWorker::HasCarryGraphic`, `DrawCarryingOtherWare`; Schlosserei: alle 12 Originalwerkzeuge, Waffenschmiede:
  Schwert und Schilde haben eigene Grafiken).
- Die Statistik „Gold“ der Münzprägerei zählt nur noch hergestellte Münzen.

Code:
- `civ::Products` (aus `CustomBuilding` herausgelöst; `CustomBuilding` erbt davon): Produkt, Produkte je Eingangsware,
  Wahl, steps. `Content::GetProducts(bld)` für Werkstätten und eingebaute Produktionsgebäude (`BuiltinBuilding::products`,
  ohne Lua die Produkte des Originalspiels: Schlosserei die 12 Werkzeuge, Waffenschmiede Schwert und Schild, beide mit
  Wahl nach der Gesamtverteilung). `nullptr` für Lager, Militär und die fünf Gebäude, die bleiben.
- `Content::resolveInputs`, `Content::resolveProducts`: gemeinsam für `rttr:AddWorkshop` und `rttr:SetBuilding`
  (gleiche Prüfungen und Meldungen).
- Arbeiter: Die Produktwahl aus `nofCustomWorker` ist nach `nofBuildingWorker` gewandert (`ChooseProduct`,
  `ChooseKnowledgeProduct`, `ChooseStepProduct`, `TakeStepProduct`). `nofWorkman::StartWorking` wählt für alle
  Handwerker (vor dem Verbrauch bei einer Wahl, danach sonst). Jede eingebaute Arbeiterklasse gibt ihr Produkt über
  `TakeStepProduct(Originalprodukt)` aus (außerhalb des Zivilisationsmodus unverändert das Original). Schlosserei und
  Waffenschmiede wählen im Modus nicht mehr selbst.
- Bauer und Förster: `WalkingStarted` verbraucht die Eingänge beim Pflanzen, der Bauer prüft vor dem Säen, ob sie da
  sind (`GetPointQuality`), `AreWaresAvailable` ist für ihn immer wahr (Ernten). Brunnen: prüft jetzt auch die Eingänge.
- `nobUsual::GetProductSteps`, `CanYieldProducts` und die KI (`EconomyGraph`: Produkte und steps der eingebauten
  Gebäude aus `Content::GetProducts`, Tempel wie bisher) nutzen dieselben Produkte.
- Daten: Jeder Eintrag der Produktionsgebäude in `workshops.lua` hat `inputs` und `outputs` mit den bisherigen Werten.
- Tests: `CivBuiltinBuildingsSuite` (ausgelieferte Eingänge/Produkte = Original, Minen mit Food-Platz, Werte aus Lua,
  Ladefehler, Steinmetz bringt das Lua-Produkt, Mühle mit anderem Eingang und Produkt, Bauer sät nur mit Eingängen,
  Mine nimmt jede Nahrung), `GameData/LoadBuiltinBuildings`, `GameData/DetectInvalidBuiltinBuildings`.

### Teil 3: Arbeitsweise (umgesetzt 2026-12-04)

Regeln (vom Nutzer am 04.12. bestätigt):
- Jedes der 27 eingebauten Produktionsgebäude (alle außer Lager, Hauptquartier, Hafen, Militär, Eselzucht, Werft,
  Katapult, Spähturm, Tempel) kann in `rttr:SetBuilding` eine Arbeitsweise von `rttr:AddWorkshop` bekommen. Die
  Arbeitsweise steht an `collect`, `plant` und `mine`, höchstens eins davon (sonst Ladefehler):

  | Arbeitsweise | Schreibweise | Arbeiter |
  |---|---|---|
  | Original | nichts, `collect = { radius }`/`plant = { radius }` ohne `object` (nur wo das Original so arbeitet), `mine = { resource }` bei den vier Minen | die eingebaute Klasse (nofWoodcutter, nofFarmer …) |
  | Sammler | `collect = { object = "LoamDeposit", radius = 8 }` | `nofCustomCollector` |
  | Plantage | `plant = { object = "WheatDeposit", radius = 2 }` | `nofCustomPlanter` |
  | Werkstatt | `collect = false` (Holzfäller, Steinbruch, Fischer, Jäger), `plant = false` (Förster, Bauernhof, Weinberg, Köhler), `mine = false` (vier Minen) | `nofCustomWorker` |
  | Mine | `mine = { resource = ... }` bei einem Gebäude, das im Original keine Mine ist, mit `size = "mine"` | `nofCustomWorker` (Mine) |

- `... = false` nur, wo das Original so arbeitet; `collect = true` gibt es nicht. `collect`/`plant` ohne `object` nur
  bei den Gebäuden, die im Original sammeln bzw. pflanzen.
- Eingebaute Objekte (Bäume, Steinhaufen, Fische, Tiere, Getreide- und Weinfelder, Meiler) gibt es noch nicht als
  `object` (kommt mit F1–F4, siehe unten). Nutzer am 04.12.: Teil 3 zuerst, weil F1–F4 darauf aufbauen.
- Ein Gebäude ist genau dann eine Mine, wenn `size = "mine"` ist (`BuildingProperties::IsMine` nach `BUILDING_SIZE`).
  Eine eingebaute Mine mit anderer Arbeitsweise braucht `size` "small", "medium" oder "large"; ein anderes Gebäude, das
  Mine wird, braucht `size = "mine"`. Das Baumenü ordnet jetzt auch die eingebauten Gebäude nach ihrer Größe in die
  Reiter (`iwAction`, vorher feste Listen; betraf schon `size` aus Teil 1).
- Felder je Arbeitsweise wie bei `rttr:AddWorkshop`: Sammler ohne `inputs`/`storage` (die Eingänge des Originals
  entfallen), ohne `waitAfterTime`, genau ein Produkt. Plantage: `inputs` je Pflanzen, kein `waitAfterTime`, ein Produkt
  (erntet selbst) oder keins (pflanzt nur). Werkstatt: `inputs`, `outputs` (beliebig viele), `waitAfterTime`. Mine:
  `inputs`, `waitAfterTime`, genau ein Produkt. Jede neue Arbeitsweise außer der Plantage braucht ein Produkt. Der Jäger
  braucht in einer neuen Arbeitsweise `workTime`, der Förster darf dann `outputs` haben.
- Bibliothek, Lager und Militär: nicht eingebaut (Nutzer: „Man braucht sie einfach nicht“). Solche Felder sind wie jedes
  andere Feld, das ein Gebäude nicht hat, ein Ladefehler.
- `look` und `worker` bleiben; die Arbeitsanimation folgt `worker.look` (`getLookWorkAnimation`,
  `getLookPlantAnimation`).
- Meldung bei leerem Umkreis wie bei den Werkstätten (`nobUsual::OnOutOfResources`: „No more <Objekt> in range“, Mine
  „This mine is exhausted“), mit dem Addon „Gebäude ohne Rohstoffe abreißen“ wird das Gebäude abgerissen. Plantagen
  melden nichts (wie der Bauer).
- Der Förster pflanzt keine Bäume auf Plätze, die ein eigener Bauernhof bepflanzen kann; bei einem Bauernhof mit
  `plant = { object }` sind das die Plätze, an denen er sein Objekt pflanzen kann (`nofCustomPlanter::CanPlantAt`).
- KI: wie eine Werkstatt mit derselben Arbeitsweise (Quelle `MapObject`/`Plantable`/`Ore`/keine, Erneuerer für eine
  Plantage ohne Produkt, Platzsuche `FindLuaWorkPosition`, Felder der Plantage freihalten `IsFieldPlace`,
  Prognose der Felder `civ::needsFields`/`countFieldNodes`, Selbstversorger-Regel). Die Sonderregeln der eingebauten
  Gebäude nur in der Arbeitsweise des Originals: rodender Holzfäller, Förster für Bäume, Abstand Förster–Köhler,
  `AIPlayerJH::IsPlaceAllowed` (Tiere, Steine, Fische, Ackerland), Folgeaufträge der alten KI (`Jobs.cpp`: Holzfäller
  zum Förster, Ackerland), Holzfäller nicht abreißen.
- Daten (Nutzer 04.12.): `GrainDeposit` heißt jetzt `WheatDeposit` (`mapobjects.lua`, `mapgen.lua`). Der Bauernhof ist
  eine Lua-Plantage: `plant = { object = "WheatDeposit", radius = 2 }`, er pflanzt WheatDeposit statt Getreidefeldern
  (Grafik: eingefärbter Steinhaufen) und erntet wilde und gepflanzte. Später sollen Kartenobjekte wie Getreidefelder
  aussehen und Wachstumsphasen zeigen. Der Anzeigename von CabbageDeposit war „GrainDeposit“, jetzt „CabbageDeposit“.

Code:
- Lader: `BuiltinBuildingDesc::collectObject`, `plantObject`, `noCollect`, `noPlant`, `noMine`
  (`readBuiltinWorkField`, `readBuiltinWorkArea`).
- Inhalt: `civ::LuaWork` (Sammler-, Pflanz-, Minenfelder, aus `CustomBuilding` herausgelöst; `CustomBuilding` erbt
  davon), `BuiltinBuilding::luaWork`/`hasLuaWork`, `Content::GetLuaWork(bld)` (Werkstatt immer, eingebautes Gebäude nur
  mit neuer Arbeitsweise), `Content::HarvestsPlants(bld)`. `getBuiltinWork` bestimmt die Arbeitsweise, die Prüfungen
  stehen in `applyBuiltinBuildings`.
- Spiel: `JobFactory` wählt die Klasse nach `GetLuaWork` des Gebäudes, nicht nach dem Beruf. `nofCustomCollector`,
  `nofCustomPlanter`, `nofCustomWorker` lesen Arbeitsweise und Produkt über den Gebäudetyp ihres Arbeitsplatzes (auch
  mit eingebautem Beruf). `nofFarmhand` unterscheidet Sammler und Plantage nach der Klasse (`GetGOT`), nicht nach dem
  Beruf. `nofCustomPlanter::CanPlantAt` nimmt eine `LuaWork`.
- Tests (`CivBuiltinBuildingsSuite`): `WaysOfWorkingFromLua`, `InvalidWaysOfWorking`, `QuarryCollectsAMapObjectOfLua`
  (mit Meldung), `FisheryWorksInTheBuilding`, `FarmPlantsAndHarvestsAMapObjectOfLua`, `WoodcutterBecomesAMine`,
  `AIKnowsTheWaysOfWorking`.

### Später: eingebaute Objekte für andere Gebäude (Entscheidung 25.11.: zusammen mit F1–F4)

Heute arbeitet jedes eingebaute Objekt nur mit seinem eigenen Gebäude. Ein Gebäude aus Lua (oder ein eingebautes mit
anderer Arbeitsweise, Teil 3) kann diese Objekte nicht sammeln oder pflanzen. Grund und Bauplan:

- **Wie es heute gebaut ist:** Der Beruf bestimmt die Arbeiterklasse (`JobFactory`): Holzfäller → `nofWoodcutter`
  (sucht ausgewachsene Bäume `noTree`, fällt sie, legt Holz ab), Steinmetz → `nofStonemason` (Steinhaufen `noGranite`,
  verkleinert sie), Fischer → `nofFisher` (Fisch als Bodenschatz im Wasser), Jäger → `nofHunter` (Tiere `noAnimal` sind
  Figuren: anschleichen, schießen, zerlegen), Förster → `nofForester` (pflanzt Bäume je nach Boden), Bauer →
  `nofFarmer` (Getreidefeld `noGrainfield`), Winzer → `nofWinegrower` (`noGrapefield`), Köhler → `nofCharburner`
  (Meiler `noCharburnerPile` in mehreren Stufen mit Holz und Getreide). Jede Klasse hat ihre Animation und ihr Produkt
  fest im Code.
- **Was zum Öffnen nötig ist:**
  1. Die eingebauten Objekte bekommen Namen für Lua, z. B. `"Tree"` (alle Bäume) und je Art `"Pine"`, `"Birch"`, `"Oak"`
     usw., `"Granite"`, `"Fish"`, `"Animal"` (je Tierart), `"Grainfield"`, `"Grapefield"`, `"CharburnerPile"`.
     Beispiel: `collect = { object = "Tree", radius = 6 }`, `plant = { object = "Birch", radius = 6 }`.
  2. Die Arbeiterklasse wird nach Gebäude und Objekt gewählt, nicht nach dem Beruf (`JobFactory` bekommt das Gebäude):
     Objekt „Tree“ → Fäll-Logik von `nofWoodcutter`, Objekt aus `mapobjects.lua` → `nofCustomCollector`. Seit Teil 3
     wählt `JobFactory` schon nach der Arbeitsweise des Gebäudes (`Content::GetLuaWork`); es fehlt die Wahl nach dem
     Objekt.
  3. Radius aus dem Gebäude (`Content::GetWorkRadius`, schon mit Teil 1 so).
  4. Animation nach `worker.look` statt nach der Klasse (wie `getLookWorkAnimation` bei den Werkstätten).
  5. Produkt aus `outputs` statt fest im Code (kommt mit Teil 2).
  6. KI: Quelle nach Objekt statt nach Gebäudetyp (`EconomyGraph` `getBuiltinSource`, Platzsuche der alten KI mit
     `AIResource::Wood`, `Stones`, `Fish` …).
- **Zusammenhang mit F1–F4** (Notizensammlung, Abschnitt F):
  - F1 Holzart je Baumart: Der Holzfäller legt die Holzware der gefällten Art ab. Braucht die Namen der Baumarten (1.)
    und das Produkt je Art (`rttr:SetTreeWood{ Pine = "Softwood", ... }` oder ein Feld an der Baumart).
  - F-19 neue Baumart (Linde): eine Baumart mit dem Aussehen (`look`) einer vorhandenen, eingefärbt wie die
    Kartenobjekte. Braucht die Baumarten als Daten statt als feste Nummern.
  - F3 Harz zapfen: ein Sammler, der Bäume nicht fällt, sondern zapft; der Baum merkt sich die letzte Ernte und ist nach
    einer Nachfüllzeit wieder voll.
  - F4 Bienenstöcke: ein Objekt an einem Baum (der Baum ist der Wirt, der Bienenstock der Gast). Fällt der Baum, ist der
    Stock weg (Vorschlag F-22). Gesammelt wie F3.
  - Alle vier setzen voraus, dass Bäume für Lua ansprechbar sind (1.) und dass die Arbeiterklasse nach Gebäude und
    Objekt gewählt wird (2.).

## Notizen aus den Lua-Dateien, Schritt 6: Baumarten (F1, F2, F5, F-18, F-19, Teil A, Stand 2026-12-04)

Konzept: Projektdokument `claude/konzept-2026-12-04-baeume-wirt-gast.md` (Teil A). Antworten des Nutzers am 04.12.:
neue Baumarten sind echte Bäume (F-33); der Holzfäller fällt alle Baumarten, kein Filter (F-34); der Förster braucht
als Eingang einen Setzling der Art und pflanzt dessen Art, Setzlinge bringt der Holzfäller mit (F-35); Claude
trägt Vorschläge für Waren und Arten ein (F-36); Claude legt die Pech-Werkstatt an (F-41).

Regeln:
- Baumarten: die 9 eingebauten mit den Nummern des Originals (0 Pine, 1 Birch, 2 Oak, 3 Palm1, 4 Palm2, 5 Pineapple,
  6 Cypress, 7 Cherry, 8 Fir), dazu neue aus `rttr:AddTree` ab Nummer 9 (höchstens 255 Arten insgesamt, die Nummer
  steht in `noTree::type`, in Karten und in Spielständen). `rttr:SetTree{ Birch = { title, wood, sapling } }` ändert
  eingebaute Arten, `rttr:AddTree{ name, title, look, tint, wood, sapling }` fügt neue hinzu (`mapobjects.lua`,
  Abschnitt „Bäume“). `look` ist eine eingebaute Art, deren 15 Bilder die neue Art nutzt (eingefärbt mit `tint`),
  auch die Tiere richten sich danach.
- `wood` und `sapling` sind Tag-Abfragen, die genau eine Ware treffen müssen. Ein Setzling gehört zu genau einer Art.
- Holzfäller: fällt jeden ausgewachsenen Baum einer fällbaren Art und bringt das `wood` der gefällten Art. Fällbar sind
  ohne Eintrag alle Arten außer der Ananas (wie im Original); mit eigenem `wood` auch die Ananas (F-18, in den Daten
  so eingetragen). Ohne `wood` bringt er sein Produkt aus `outputs` (Daten: PineLog).
  Die gefällte Art merkt er sich (`nofWoodcutter::felledTree_`, gespeichert) für das Holz und die Produkte je Art.
- Produkte je Art (seit 2026-12-22 in `recipes`, vorher Nebenprodukte): `{ "BirchBark", tree = "Birch" }` (eine Art oder
  eine Liste) entsteht nur, wenn er einen Baum dieser Art gefällt hat. `tree` gibt es nur beim Holzfäller in der
  Arbeitsweise des Originals.
- Förster: `inputs = { "Sapling" }` (Daten). Jedes Pflanzen verbraucht einen Setzling (`nobUsual::ConsumeWares` gibt
  die verbrauchten Waren zurück, aus einem Eingang mit mehreren Waren die, von der am meisten da ist). Ist darunter ein
  Setzling, pflanzt er dessen Art (`nofForester::plantSpecies_`, gespeichert), sonst wie im Original eine zufällige Art
  der Landschaft. Die Art des Setzlings wächst überall (Klima kommt später, siehe unten).
- Kartenobjekte dürfen wie ein Baum aussehen: `look = "Oak"` oder eine Art aus `rttr:AddTree`. Größte Größe =
  ausgewachsener Baum (Bild 0), die kleineren = die 3 Wachstumsstufen (Bilder 8–10) gleich verteilt
  (`civ::getPlaceholderTreeImage`). Die Vorlagen für eigene Bilder kommen aus denselben Bildern.
- Karten: Bäume der neuen Arten haben den Objekttyp 0xF0, Objektinfo = Nummer unter den Arten aus `rttr:AddTree`
  (`civ::CUSTOM_TREE_MAP_TYPE`). Ohne Zivilisationsmodus werden sie beim Laden weggelassen. Der Kartengenerator kennt
  die neuen Arten über `LoadCivMapObjects` (`CustomMapObjectInfo::isTree`); unbekannte Namen in den Zonenpaketen
  überspringt er mit einer Meldung im Log (die Daten der Welt und des Zivilisationsmodus werden getrennt geladen).
- KI: Das Rezept des Holzfällers hat das Holz jeder fällbaren Art als Produkt (gleich viele Arbeitsschritte wie sein
  Produkt). Die Quelle „Bäume“ zählt nur fällbare Bäume (die Ananas nur, wenn sie `wood` hat).
- Spielstände: Version 36 (Holzfäller und Förster speichern die Art), ältere werden nicht geladen.

Daten (Vorschlag von Claude, F-36):
- `Wood` heißt jetzt `PineLog` (Tags Wood, Softwood, BasicBuildingMaterial, BasicRoofMaterial). Neue Hölzer: BirchLog,
  OakLog, CherryLog, LindenLog (Hardwood), CypressLog, FirLog (Softwood), PalmLog (für Palm1 und Palm2), PineappleLog,
  alle mit Wood, BasicBuildingMaterial und BasicRoofMaterial. Alles, was „Wood“ als Tag-Abfrage nennt (Sägewerk,
  Köhler, Baukosten, FirewoodSplitter), nimmt jedes Holz.
- Setzlinge (Tag Sapling): PineSapling, BirchSapling, OakSapling, Palm1Sapling, Palm2Sapling, CypressSapling,
  CherrySapling, FirSapling, LindenSapling, PineappleSapling. Die Ananas ist damit fällbar (F-18).
- Neue Art Linden (Linde): Bilder der Eiche, eingefärbt 0xC8F0A0, in den gemäßigten Paketen von `mapgen.lua`.
- Weitere Produkte des Holzfällers: der Setzling der gefällten Art, BirchBark bei der Birke, LindenBast bei der Linde.
- Pech (F5): Werkstatt PitchBoiler, `inputs = { "BirchBark", "Firewood" }`, `outputs = { "Pitch" }`.

Später (Nutzer 04.12.):
- **Für Plantagen umgesetzt am 2026-12-26** (Abschnitt „Wachstum nach Klima“), für Förster und Bäume noch offen:
  Das Wachstum der Pflanzen hängt vom Klima ab. Plantagen und der Förster setzen die Art, die in ihrem Gebiet am besten
  wächst und gebraucht wird: gut wachsende und benötigte am häufigsten, schlecht wachsende und nicht benötigte selten
  bis nie. Die Wachstumsraten ergeben sich aus den Bedingungen des Kartengenerators (Temperatur, Feuchtigkeit, Höhe).
- Teil B: Wirt und Gast (Harz, Bienenstöcke), siehe Konzept.

Code:
- Lader: `TreeDesc`, `BuiltinTreeDesc`/`parseBuiltinTree`, `OutputDesc::trees`, `WorldDescription::trees`,
  `builtinTrees`, `GameDataLoader::AddTree`/`SetTree`.
- Inhalt: `civ::TreeSpecies`, `Content::GetTreeSpecies`, `FindTreeSpecies`, `GetTreeOfSapling`, `IsFellable`,
  `CustomMapObject::lookTree`, Signatur `T:<name>`; `RecipeProduct::trees`, `nobUsual::TakeRecipeProducts(..., felledTree)`,
  `nofBuildingWorker::GetFelledTree`.
- Spiel: `noTree` (Bilder und Tiere nach `look`, `ProducesWood` nach `IsFellable`, `GetSpecies`), `fowTree`,
  `nofWoodcutter`, `nofForester`, `MapLoader` (0xF0), `mapGenerator/Resources.cpp` (`FindTreeCode`),
  `civ::drawMapObject`, `CustomGraphics::loadMapObject`.
- Tests: `CivTreesSuite` (`TreeSpeciesFromLua`, `InvalidTreeSpecies`, `MapObjectLooksLikeATree`,
  `WoodcutterBringsTheWoodOfTheFelledSpecies`, `ForesterPlantsTheSpeciesOfTheSapling`, `AIKnowsTheWoodOfAllSpecies`,
  `GeneratedMapHasTheNewSpecies`).

## Notizen aus den Lua-Dateien, Schritt 7: Wirt und Gast (F3, F4, F-20 bis F-22, Teil B, Stand 2026-12-04)

Konzept: Projektdokument `claude/konzept-2026-12-04-baeume-wirt-gast.md` (Teil B). Antworten des Nutzers am 04.12.:
Gäste auch auf neu entstandenen Wirten (F-37); von jeder Art höchstens ein Gast je Wirt, jeder Gast hat eine
Mengenangabe (F-38); `spare` ist eine Liste (F-39); Gäste haben eine Platzhaltergrafik (F-40).

Regeln:
- Gast: `rttr:AddMapObject{ ..., guest = true, refill = 180 }`. Er sitzt auf einem Wirt statt auf einem eigenen
  Knoten. `sizes` = Menge seiner Ressourcen, wenn er voll ist. `refill` (Pflicht, 1–3600 s): so lange nach dem letzten
  Sammeln ist er wieder voll (auf einmal, nicht nach und nach). Gäste werden nicht gepflanzt (kein `growTime`) und
  stehen nicht in Karten (Kartenlader und Kartengenerator lassen sie weg).
- Wirte: ausgewachsene Bäume, die stehen (nicht gerade gefällt), und gewachsene Kartenobjekte, die keine Gäste sind
  (`civ::getHostGuests`). Gespeichert in `civ::GuestList` am Baum (`noTree`) bzw. am Kartenobjekt (`noDeposit`):
  je Gast Objekt, Menge und der GF, ab dem er wieder voll ist.
- Verteilen: `rttr:AddMapResource{ name, object = <Gast>, host = { Baumarten, Kartenobjekte }, amount = Prozent,
  terrain (optional, Standard alles), temperature, humidity, height, factor, exceptions, zones }`. `cluster`, `density`,
  `hqDistance` und ein Regler als `amount` sind mit `host` ein Ladefehler. `zones` (seit 2026-12-24): Der Gast kommt nur in
  diesen Zonen vor, auch auf Wirten, die später entstehen; auf Karten ohne Zonen (nicht erzeugt) zählt die Angabe nicht.
  Das Spiel verteilt (`civ::addGuests`), nicht
  der Generator: beim Start eines neuen Spiels auf jeder Karte (`civ::startNewGame`) und wenn ein Wirt neu entsteht
  (Baum ausgewachsen in `noTree::HandleEvent`, gepflanztes Objekt gewachsen in `noDeposit::HandleEvent`).
  Wahrscheinlichkeit = `amount` % mal Gewicht des Klimas (auf Karten ohne Klima nur das Gelände). Höchstens ein Gast
  je Art und Wirt. Zufall: der Spielzufall mit der Objekt-Nummer des Wirts.
- Sammeln: `collect = { object = <Gast>, radius }` (Werkstatt oder eingebautes Gebäude). Der Arbeiter
  (`nofCustomCollector`) geht zu einem Wirt, dessen Gast mindestens 1 Einheit hat, arbeitet, nimmt 1 Einheit, der Wirt
  bleibt. Sind alle Gäste im Umkreis leer, wartet er (`nofFarmhand::WaitsFor`): keine Meldung „keine Rohstoffe“, kein
  Abriss. Erst ohne einen einzigen Wirt mit diesem Gast im Umkreis ist das Gebäude ohne Rohstoffe.
- Wirt weg, Gast weg: Der Baum verliert seine Gäste, wenn er umfällt; das Kartenobjekt mit dem letzten Einsammeln.
- Verschonen: `collect = { radius = 6, spare = { "Beehive" } }` beim Holzfäller (auch in der Arbeitsweise des
  Originals) und bei Sammlern von Kartenobjekten, die keine Gäste sind. Der Arbeiter nimmt keinen Wirt mit einem dieser
  Gäste (auch leer). Bei anderen Gebäuden ist `spare` ein Ladefehler. `Content::GetSpare`.
- Zeichnen: Gäste mit mindestens 1 Einheit neben dem Fuß des Wirts (Platzhalter des Kartenobjekts in der Größe der
  Menge oder seine eigenen Bilder), bis zu 4 Stellen.
- Nebenbei behoben: Sammler nehmen keine noch wachsenden gepflanzten Objekte mehr (so stand es in `workshops.lua`, der
  Code prüfte es nicht).
- KI: Ein Gast ist eine Quelle `SourceKind::MapObject` mit dem Index des Gastes; gezählt werden die Wirte, die ihn
  tragen (Menge = `sizes`). Bäume mit einem Gast, den der Holzfäller verschont, zählen nicht als Bäume
  (`civai::isTreeForWoodcutter`); Bäume ohne Holz (die Ananas ohne `wood`) zählen jetzt auch in der
  Gebietsübersicht nicht mehr.
- `noDeposit` hat jetzt eine Position (`noCoordBase`, Konstruktor `noDeposit(pos, objIdx, state)`,
  `CreatePlanted(pos, objIdx)`).
- Spielstände: Version 37 (Gäste, Position der Kartenobjekte), ältere werden nicht geladen.

Daten:
- `mapobjects.lua`: Gäste ResinDeposit (1 Einheit, 180 s, Platzhalter Steinhaufen 1 bernsteinfarben) und Beehive
  (3 Einheiten, 600 s, Platzhalter Steinhaufen 2 gelb).
- `world/mapgen.lua`: Harz an jeder Kiefer und Tanne (`amount = 100`), Wildbienen in 5 % der Eichen, Linden und
  Kirschbäume bei Temperatur 40–100 und Feuchtigkeit 30–80.
- `workshops.lua`: ResinTapper (sammelt ResinDeposit, bringt Resin), HoneyCollector (sammelt Beehive, bringt Honey),
  Holzfäller verschont Bäume mit Bienenstock (`spare = { "Beehive" }`).
- `workshops.lua`, HoneyCollector: Beeswax mit jedem Honig (`recipes`).

Code: `civ/Guests.h/.cpp` (`GuestList`, `getHostGuests`, `addGuests`, `addGuestsOnMap`), `MapObjectDesc::guest/refill`,
`MapResourceDesc::hosts`, `WorkshopDesc::collectSpare`, `BuiltinBuildingDesc::collectSpare`,
`CustomMapObject::guest/refillGFs`, `LuaWork::spare`. Tests: `CivGuestsSuite`.

## Faktoren multiplizieren und Tooltip am Mauszeiger (T2a, T1, Stand 2026-12-11)

Aufgabenliste: Projektdokument `claude/aufgaben.md` (T1, T2a). Entscheidung F-30 (04.12.): Faktoren multiplizieren,
bei allen Regeln, mit Höhe. Die Vorschläge von Claude zu F-42 bis F-46 hat der Nutzer mit „Setze den Tooltip und das
Multiplizieren um“ übernommen.

### Kurven im Kartengenerator (T94, Stand 2026-12-30, ersetzt `weights`)

**Auftrag des Nutzers (27.12.):** „mehrere Feste Werte festzulegen und alle Werte zwischen diesen Werten werden linear
berechnet […] Beim Mapgenerators kann man die gleichen Dinge einstellen und somit "Weights" ablösen.“

- `factor = { temperature = { [20] = 0, [70] = 1, [100] = 0.5 }, humidity = { … }, height = { … } }` in `rttr:AddMapResource`:
  je Klimawert eine Kurve (Klasse `Curve`, siehe „Kurven und Effekte“), die Ergebnisse werden malgenommen. *Beispiel:*
  Temperatur 45 (0,5) und Feuchtigkeit mit 0,75 ergeben 0,375. Fehlt ein Klimawert, zählt er 1. Eine Zahl gilt überall.
- `exceptions = { { temperature = {80, 100}, humidity = {95, 100}, factor = 0 } }`: für zwei Bedingungen zugleich, das können
  Kurven nicht. Der erste passende Eintrag ersetzt das Ergebnis der Kurven.
- `mountainFactor` und `mountainExceptions` in `rttr:SetMapClimate`: dasselbe für den Anteil der Gebirge, ohne Höhe.
- `weights` und `mountainWeights` sind ein Ladefehler, der die neue Schreibweise nennt.
- Gilt überall, wo es vorher `weights` gab: Verteilung im Generator, wo Plantagen pflanzen dürfen (Faktor > 0), wie gut es dort
  wächst (Abschnitt „Wachstum nach Klima“), Gäste. Im Code `MapClimateFactor` (`MapGenDesc.*`).
- **Umrechnung der alten Werte:** Der Faktor jeder 20er-Stufe steht in ihrer Mitte. *Beispiel Corn:* Temperatur 59 war 0,67 und
  ist 0,82, Temperatur 61 war 1 und ist 0,85. `amount` ist so angepasst, dass bei gemäßigtem Klima gleich viele Pflanzen auf der
  Karte stehen (Corn 2,1 → 2,3).
- Tests: `GameData/CurvesAreLinearBetweenTheirPoints`, `ClimateFactorsAreMultiplied`.

### Tooltip am Mauszeiger (T1, F-42 bis F-45)

- Taste **O** schaltet ihn ein und aus, beim Start ist er aus (F-42). In jedem Spiel, auch ohne Zivilisationsmodus.
- Gezeichnet in `dskGameInterface::DrawNodeInfo` (am Ende von `Msg_PaintAfter`) wie die Tooltips der Knöpfe: rechts
  neben dem Mauszeiger, am rechten Rand links davon, nie unter den unteren Rand. Nicht, wenn der Mauszeiger über einem
  Fenster ist. Knoten = `GameWorldView::GetSelectedPt()` (der Knoten unter dem Mauszeiger, berechnet beim Zeichnen).
- Inhalt `civ::describeNode` (`civ/NodeInfo.cpp`), Texte auf Englisch, fehlende Werte als „-“ (F-45):
  ```
  Position: 123, 45
  Temperature: 62  Humidity: 71  Height: 18 %
  Zone: Africa
  Surface: Oak (grown)
  Guests: Beehive 2/3
  Animals: Deer
  Growth: Corn 75%, Rye 40%
  Underground: Coal 7
  ```
  - Höhe in Prozent des höchsten Punkts wie in den Regeln von `mapgen.lua` (F-44).
  - Oberfläche: Baum (Art, `grown`, `growing 1/3` bis `3/3`, `being felled`), Steinhaufen (`Stone pile 5/6`, noch
    1 bis 6 Steine), Kartenobjekt (Anzeigename, Einheiten/voll, `growing`), Getreide- und Weinfeld (`ripe`, wenn
    erntereif), Kohlenmeiler. Sonst „-“ (Gebäude, Fahnen, Deko zählen nicht).
  - „Guests“ nur auf Wirten mit Gästen (Einheiten jetzt/voll), „Animals“ nur, wenn Tiere auf dem Knoten stehen.
  - „Growth“ (seit 2026-12-26): so gut wachsen hier die Pflanze, die da steht, und alle, für die der Spieler Saatgut hat, beste
    zuerst, 4 je Zeile. „-“: keine davon wächst hier. Ohne solche Pflanzen fehlt die Zeile.
  - Untergrund: Eisen, Gold, Kohle, Granit, Grundwasser, Fische, Erze aus `rttr:AddOre` (Anzeigename) mit Menge.
  - Gezeigt wird alles, auch Nebel, unerforschtes Land und Bodenschätze ohne Geologen (F-43).
- Klima und Zone nur, wenn die Welt ein Klima hat (`GameWorldBase::HasClimate()`, damit der Tooltip außerhalb des
  Zivilisationsmodus keins anlegt) und die Karte erzeugt ist.
- **Zone in der Karte:** Ebene 10 der .swd, Bits 2 bis 7 = Nummer der Zone + 1 (`civ::encodeZone`/`decodeZone`,
  `MapCodes.h`), 0 = unbekannt. Bits 0 und 1 bleiben die Wasser-Bits. Beispiel: Zone 2 an einem Fluss = `(3 << 2) | 3
  = 15`. Bis zu 63 Zonen (Nummern 0 bis 62), weitere sind unbekannt. Der Generator schreibt sie (`Map::CreateArchiv`),
  `civ::ClimateMap` liest sie mit dem Klima (`GetZone`, -1 = unbekannt). Die Nummer bezieht sich auf die Reihenfolge
  von `rttr:AddMapZone` in der `mapgen.lua`, mit der die Karte erzeugt wurde; der Tooltip zeigt den Anzeigenamen
  (`title`) aus der jetzigen `mapgen.lua`. Karten, die vor dieser Änderung erzeugt wurden, haben keine Zonen („-“).
- Spielstände: Version 38 (Zone im Klima). Version 37 lädt weiter, dann ohne Zonen.
- `keyboardlayout.txt`: Taste O ergänzt.
- Tests: `CivPlantsAndOresSuite/TooltipDescribesTheNode`, Zonen in `MapCodesOfObjectsAndOres`,
  `GeneratedMapKeepsOresObjectsAndClimate` (Zone wie im Generator), `SerializePlantsOresAndClimate` (Zone im
  Spielstand).

## Menge je Ware innerhalb eines Platzes (T28, F-62, Stand 2026-12-11)

Aufgabenliste: Projektdokument `claude/aufgaben.md`, T28. Wunsch (Notizen workshops.lua, SpinningMill und
Slaughterhouse): Wolle gehört zu den Fasern (Tag „Fibers“), soll aber weniger verbraucht werden als andere Fasern;
Schweine gehören zu den Tieren („Animal“), sollen aber weniger verbraucht werden als andere Tiere. Entscheidung des
Nutzers (11.12., F-62): Das Prinzip gilt für alle Gebäude (Werkstätten und eingebaute Gebäude), die Umsetzung ist
Claude überlassen, Beispielwert 0,5.

- **Lua:** Feld `amounts` an einem Eingang in der Langform, in `rttr:AddWorkshop` und `rttr:SetBuilding`:
  `inputs = { { tags = "Fibers", amount = 1, amounts = { Wool = 0.5 } } }`. Jeder Schlüssel ist ein Tag (auch der Name
  einer Ware), jeder Wert Waren je Arbeitsschritt wie `amount` (mehr als 0 bis 99, Kommazahlen). Eine Ware des Platzes
  mit diesem Tag verbraucht diese Menge, alle anderen `amount`.
- **Ladefehler:** `amounts` keine Tabelle oder leer, ein Schlüssel kein Text, ein Wert keine Zahl oder außerhalb
  (0, 99] (beim Lesen, `parseInput` in `CivContentDesc.cpp`); ein Tag, der keine Ware des Platzes trifft (Tippfehler),
  eine Ware, die zwei Tags aus `amounts` hat (welche Menge gälte, wäre nicht eindeutig), und eine Menge über `storage`
  (beim Auflösen der Tags, `Content::resolveInputs`).
- **Daten im Code:** `InputDesc::amounts` (Tag, Hundertstel, nach Tag sortiert), `InputSlot::amounts` (Hundertstel je
  Ware in der Reihenfolge von `InputSlot::wares`, leer ohne `amounts`), `InputSlot::GetAmount(Index)`.
- **Verbrauch (`nobUsual`):** Das Vorausbezahlte (`InputStock::prepaid`) zählt jetzt **Teile eines Arbeitsschritts**
  statt Hundertstel einer Ware: `INPUT_STEP_PARTS = 720720` Teile sind ein Schritt (720720 ist durch 1 bis 16 teilbar,
  übliche Mengen gehen ohne Rundung auf). Eine Ware mit Menge a (Hundertstel) deckt `100 · 720720 / a` Teile
  (`GetStepPartsOfWare`, aufgerundet, wenn es nicht aufgeht). Ein Schritt nimmt Waren, jeweils die mit den meisten
  Stücken im Platz (Gleichstand: die zuerst definierte), bis sie zusammen mit dem Vorausbezahlten einen Schritt decken;
  der Rest bleibt vorausbezahlt, egal welche Ware ihn gebracht hat. Ein Schritt beginnt, wenn jeder Platz mit allen
  Waren darin einen Schritt deckt (`CalcInputSuffices`).
  - Beispiel SpinningMill (Fasern 1, Wolle 0,5), im Platz 1 Flachs und 1 Wolle: Schritt 1 nimmt den Flachs (gleich viele,
    Flachs zuerst definiert), deckt 1 Schritt. Schritt 2 nimmt die Wolle, deckt 2 Schritte, 1 bleibt. Schritt 3 braucht
    keine Ware.
  - Beispiel `amount = 2`, Fleisch 1, im Platz 1 Fisch und 2 Fleisch: Fisch deckt ½, Fleisch 1. Schritt 1 nimmt ein
    Fleisch (die meisten Stücke). Schritt 2: Fisch und Fleisch je 1, Fisch zuerst definiert → Fisch (½), dann Fleisch
    (1) → 1½, ½ bleibt. Danach reicht es nicht mehr für einen Schritt.
  - Ohne `amounts` rechnet das genauso wie vorher (⌈(amount − Vorausbezahltes) / 100⌉ Waren je Schritt), solange
    `100 · 720720` durch `amount` teilbar ist, also bei allen üblichen Mengen.
- **Werkzeuge:** `inputRatio` ändert die Menge jeder Ware des Platzes gleich (mindestens 0, höchstens `storage`).
  Menge 0: Haben alle Waren des Platzes 0, braucht der Schritt aus ihm nichts (wie bisher). Liegt eine Ware mit 0 im
  Platz, braucht der Schritt aus ihm ebenfalls nichts (sie wird nicht verbraucht). Das Vorausbezahlte zählt in
  Schritten; wechseln die Werkzeuge, behält es die Schritte, die es beim Nehmen der Ware gedeckt hat.
- **Bestellung:** Nach dem Verbrauch bestellt ein Platz, solange weniger als (Waren eines Schritts + 1) im Gebäude
  liegen, so viele, wie ein Schritt mit der Ware mit der höchsten Menge nimmt.
- **Fenster (`iwWorkplace`, `GetInputAmount`):** „0.5 per step“ zeigt die Menge der Ware, die der nächste Schritt
  nimmt; bei leerem Platz `amount`.
- **Gesamtverteilung und KI:** `RecipeInput::wareAmounts` (Menge je Ware). Die Schätzung der Gesamtverteilung nach der
  Arbeitszeit (Gebäude ohne gemessenen Verbrauch, `EconomyForecast::UsedPerBuilding` und stehende Gebäude) rechnet je
  Ware mit ihrer Menge, ein gemischter Platz mit dem Durchschnitt; der gemessene Verbrauch kommt ohnehin aus der
  Statistik. „Wartet auf Waren“ (`EconomySnapshot`, `EconomyForecast`) fragt `InputSufficesForStep`. Die KI
  (`EconomyPlanner`) rechnet unverändert mit `amount` (Nutzer 11.12.: KI vorerst nicht ändern); für Wolle schätzt sie
  den Verbrauch also doppelt so hoch, wie er ist.
- **Spielstand:** Version 39 (Vorausbezahltes in Teilen, 4 Byte). Versionen 37 und 38 laden weiter: das alte
  Vorausbezahlte (Hundertstel einer Ware) wird mit `amount` des Platzes in Teile umgerechnet.
- **Daten:** Wool `kind = { "Fibers", "Wool" }` (vorher `{"Fiber"}`, damit nahm kein Gebäude mit „Fibers“ Wolle an).
  SpinningMill `inputs = { { tags = "Fibers", amount = 1, amounts = { Wool = 0.5 } } }`, Slaughterhouse
  `inputs = { { tags = "Animal", amounts = { Pig = 0.5 } } }`. Wolle passt damit auch in die anderen Eingänge mit
  „Fibers“ (Charburner, Pottery, AdobeProducer), dort mit Menge 1. Die erfüllten Notizen sind entfernt, ebenso die
  erledigten Kommentare in workshops.lua (Kopf: eingebaute Gebäude anpassen, erledigt mit C1; LinFarm: Ware bleibt an
  der Fahne liegen, behoben am 02.12.).
- **Tests:** `CivInputsSuite/AmountsPerTagFromLua`, `AmountPerTagForOneWare`, `AmountPerTagBelowAndAboveOne`,
  `RestOfAWareCountsForAnyWare`, `PartsOfAStepAreExact`, `InputAmountShowsTheNextWare`,
  `PartsOfAStepAreSavedWithAmounts`; `CivBuiltinBuildingsSuite/InputsAndOutputsFromLua` (`amounts` bei `rttr:SetBuilding`).

## Gesamtverteilung (Stand 2026-12-24)

Entscheidungen des Nutzers vom 18. bis 21.11.2026 (Chats „Werkzeug-Prüfung für Gebäude“ und „Gesamtverteilung“) und vom
24.12.2026 (F-203 „Saatgut und Unerreichbares“, F-204 „Wert nach Bedarf“).
Code: `civ/EconomyForecast.*` (Rechnung), `civ/WareDistribution.*` (Spielregel), `ingameWindows/iwWareDistribution.*`
(Fenster), Befehle `gc::SetWareDistribution`, `gc::ChangeWareOrders`, `gc::SetPlannedDemand`.

### Ziel

Gebäude arbeiten von selbst, kein Spieler soll Regler nachjustieren. Vorbild ist das Werkzeugfenster von Siedler 2:
Dort steht je Werkzeug ein Regler, jede Schlosserei wählt bei jedem Arbeitsschritt gewichtet nach den Reglern, und ein
Regler steuert alle Schlossereien. Die Gesamtverteilung ist dasselbe für alle Waren, nur stellen sich die Regler selbst
ein: „Die Gesamtverteilung ist der Dirigent, die Gebäude sind nur die Marionetten.“ Später wird sie die Grundlage für
lokale Warenwerte (Märkte).

Kommentar des Nutzers in `distribution.lua` (Stand vor der Umsetzung, wörtlich): „Es sollte für alle Werkzeuge und
Ausrüstung eine einzige gesammelte Bestellungliste und Verteilungsliste geben. Und die Verteilung soll sich automatisch
nach dem aktuellen Bedarf einstellen. Diese GesamtVerteilung steuert dann automatisch alle Gebäude, die die Waren in der
Liste herstellen. Die Gebäude stellen dann unter Berücksichtigung der Verteilung die Waren her, die sie herstellen
können. In dieser Liste sind alle die Verteilungen für alle Gebäudeoutputs festgehalten (auch von Monooutput Gebäuden)
und deren Mengenverhältnis zueinander. Damit soll das ständige Nachjustieren von Reglereinstellungen sollte nicht in so
einem Spiel existieren. Alle Gebäude funktionieren automatisch, warum sollte man dann manche Gebäude manuell steuern
können? Das passt nicht zum Spiel.“

### Regeln

1. **Spielregel für alle Spieler** (Variante 1): Jeder Rechner rechnet für jeden Spieler, nur mit ganzen Zahlen
   (Hundertstel einer Ware, `civ::Amount`), nur aus dem Spielzustand. Nur im Zivilisationsmodus.
2. **Waren:** alle Waren, seit T90 (Nutzer 2026-12-26) auch die Wissensmedien (Abschnitt „Wissensmedien und Bibliothek“).
3. **Prognose und Warenzahl je Ware.** Aus der Prognose kommt der Wert (Regel 5), aus der Warenzahl der Überschuss (Regel
   4). Den Schalter „Werte aus Prognose oder Warenzahlen“ gibt es seit 2026-12-24 nicht mehr (F-204).
   - Prognose = (Lagerbestand + reserviert − offen − unterwegs zu Abnehmern − geplant) + Herstellung − Verbrauch, für
     die Bilanzlänge. Dieselbe Rechnung wie im Bauplaner (Abschnitt „Prognose“). Reserviert zählt nicht zusätzlich: Die
     Herstellung der nächsten Bilanzlänge steckt schon in der Prognose.
   - Geplant im Spiel: Werkzeuge der Baustellen und das Werkzeug des nächsten Geologen und Spähers (rechnet das Spiel
     selbst) und bei einer KI ihr geplanter Bedarf (Entscheidung des Nutzers, 2026-11-21): Baukosten und Werkzeuge der Aufträge ihrer Liste, die
     nicht platziert und nicht blockiert sind, in der Reihenfolge der Liste, immer voll (ohne den Faktor für Baumaterial
     des Bauplaners). Die KI schickt ihn nach jedem Planungsschritt als Befehl `gc::SetPlannedDemand`, wenn er sich
     geändert hat (Spielzustand, `WareDistribution::GetPlanned`). Ihre abgeschickten Baubefehle schickt sie nicht mit:
     Der Befehl geht mit ihnen ab, beim Ausführen stehen die Baustellen auf der Karte und ihre Baukosten sind offen.
     Damit ist die Prognose der Gesamtverteilung die des Bauplaners (Test `PlannedDemandGoesToTheGame`). Ein Mensch hat
     keinen geplanten Bedarf.
   - Warenzahl = Lagerbestand + reserviert − offen − unterwegs zu Abnehmern.
   - Reserviert = jede Ware, die das Spiel als unterwegs führt (`GamePlayer::GetWares`, Straßen und Fahnen), bis sie in
     ein Gebäude kommt. Unterwegs zu Abnehmern (`EconomySnapshot::inTransit`) wird abgezogen: Ihre Anfrage ist nicht
     mehr offen, sonst zählte die Ware doppelt. Beispiel: 5 Bretter im Lager, eine Baustelle fragt 2 an, 3 sind auf dem
     Weg ins Lager: vorher 5 + 3 − 2 − 0 = 6; das Lager schickt die 2 los: 3 + 5 − 0 − 2 = 6; alle angekommen: 6.
   - Gruppen: Anfragen, die mehrere Waren nehmen (Werkzeugplatz „Axe“, Baukosten nach Tags, Nahrung der Bergwerke),
     werden wie im Bauplaner zugeteilt (Abschnitt „Warengruppen“). Was keine Ware der Gruppe hat, steht nur bei der
     Gruppe. Die Zahl einer Ware ist deshalb die niedrigere aus ihrer eigenen Zahl und den Zahlen aller Gruppen, die sie
     enthalten und die ein Abnehmer genau so anfragt. Beispiel: Eisenaxt Vorrat 3, Kupferaxt 0, Obsidianaxt 1; eine
     Forschung will 1 Eisenaxt, 6 Plätze „Axe“ sind leer, 2 Baustellen planen je eine Axt: Einzeln stehen alle drei Äxte bei 0,
     die Gruppe bei −5. Alle drei bekommen −5, also sehen Schlosserei, Kupferwerk und Obsidianwerkstatt die Axt als
     knappstes Produkt; sobald eine davon eine Axt herstellt, steigt die Gruppenzahl für alle drei.
4. **Überschuss:** Warenzahl > max(16, 10 × Verbrauch pro Minute in der Bilanzlänge) (`civ::MIN_STOCK`), und seit 2026-12-31 außerdem
   genug für alles, was angefragt und geplant ist. *Beispiel:* Für 60 freie Soldatenplätze fehlt Beer (Needed x3.5), 17 liegen da: kein
   Überschuss. Vorher stand die Brewery daneben still, weil 17 mehr als 16 ist. Nicht nach der Prognose (Entscheidung
   des Nutzers, 2026-11-21: Mit der Prognose hielte ein Gebäude sonst wegen seiner eigenen Herstellung an, z. B. Holz
   Lager 3 + Herstellung 13 = Prognose 16 > 8). Für
   Gruppen gilt (Nutzer, 2026-12-22, F-121): Jede Gruppe, die ein Abnehmer genau so anfragt, hat ihre eigene Schwelle aus
   dem Verbrauch aller ihrer Waren. Eine Ware ist nur Überschuss, wenn sie selbst **und** jede dieser Gruppen über ihrer
   Schwelle liegen. Beispiel: Die Minen essen 5 Nahrung je Minute, fast nur Brot. 17 Fische und 2 Brote liegen im Lager:
   Fisch liegt über seiner Schwelle 16, die Nahrung mit 19 weit unter ihrer Schwelle 50. Fisch ist kein Überschuss, die
   Fischer arbeiten weiter (vorher pausierten sie). Der Startvorrat zählt mit (anders als im Bauplaner,
   Entscheidung des Nutzers). Der Verbrauch der Schwelle ist der gemessene, nicht der der Prognose (Nutzer,
   2026-11-22): Angehaltene Gebäude laufen wieder an, wenn die Warenzahl auf die Schwelle fällt oder der gemessene
   Verbrauch die Schwelle hebt.
   **Austauschbare Waren** (Nutzer, 2026-12-23): Für jede Ware, die kein Werkzeug ist, zählen ihre möglichen
   Abnehmer in den Spieldaten: Eingänge der Gebäude (ohne `surplusOnly`), Baukosten, Rekrutierung und
   Technologiekosten (`DistributionData::consumers`). Die Ware ist Überschuss, wenn **jeder** Abnehmer, der sie nimmt,
   von allen Waren zusammen, die er nimmt, mehr als dessen Schwelle hat. Beispiel: 400 PineLog und 0 CherryLog liegen im
   Lager. Baustellen, Sawmill und Charburner nehmen jedes Holz und haben genug. CherryLog fehlt niemandem und ist
   Überschuss. Vorher galt CherryLog als gebraucht, weil weniger als 16 davon dalagen, und die Holzfäller hörten nie auf.
   Eine Ware ohne Abnehmer zählt allein. Für Werkzeuge gilt der nächste Absatz. Test:
   `InterchangeableWaresAreSurplusTogether`.
   **Werkzeuge und Transportmittel nur, wenn sie sich lohnen** (T119, Nutzer 2026-12-31: „Wenn Werkzeuge nicht gebraucht werden,
   dann müssen sie nicht produziert werden.“ und „Es muss sich lohnen das Werkzeug herzustellen.“; `civ::ToolChooser` in
   `civ/ToolBenefit.*`, `addEquipment` in `EconomySnapshot.cpp`, `findNeededEquipment`):
   1. *Der beste Gewinn gewinnt.* Für jeden Werkzeugplatz zählt bei jedem passenden Werkzeug, was das Gebäude damit je Minute mehr
      einbringt, minus Preis ÷ Haltbarkeit. Das mit dem höchsten Gewinn fragt der Platz an, kein anderes.
   2. *Preis.* Liegt es im Lager: sein Preis jetzt, höchstens die Kosten eines neuen. Muss es erst hergestellt werden: die
      Herstellungskosten mit den Preisen von heute (`WareValues::GetCostNow`), und nur, wenn Gebäude des Spielers es jetzt
      herstellen können (`CanBeMadeNow`): Es ist erforscht, und jeden Eingang gibt es, oder andere fertige Gebäude können ihn
      herstellen. Angehaltene zählen mit. *Warum:* Will niemand Obsidian, steht der OreCollector. Gälten Obsidianwerkzeuge deshalb als
      nicht herstellbar, bestellte nie jemand eins, und er stünde für immer.
   3. *Menge.* So viele, wie es Plätze gibt, an denen genau dieses gewinnt, minus Lager und unterwegs: leere Plätze, Plätze neuer
      Gebäude (Baustellen, Aufträge der KI) und Plätze, die in den nächsten 10 Minuten Ersatz bestellen.
      - *Ein Stück im Lager zählt für einen Platz.* Ein neues zählt nur für so viele Plätze, wie die Gebäude in 10 Minuten davon
        schaffen, nach Arbeitszeit und Eingängen (`ToolChooser::FindMaker`, `Take`, `WareValues::GetAvailableSoon`). Alle Werkzeuge aus
        demselben Material teilen es sich. Die übrigen Plätze bekommen das nächstbeste. *Beispiel:* 14 Hunter brauchen Pfeile.
        BronzeArrow bringen am meisten, aber der Bronze Ingot reicht für 5: 5 Plätze fragen BronzeArrow an, 9 BoneArrow.
      - *Warum:* Ohne diese Grenze fragten in einer Testpartie alle Hunter Bronze an. 14 von 17 hatten 20 Minuten lang einen leeren
        Platz, niemand machte BoneArrow, und die KI baute 44 Sammler und Gruben für Bronze.
   4. *Lohnt sich keins,* bleibt der Platz leer, und es entsteht keins.
   5. *Getauscht wird nicht:* Ein Werkzeug im Gebäude wird erst ersetzt, wenn es verbraucht ist.
   - *Beispiel Woodcutter*, 1 Stamm ist 3,8 wert. Ohne Axt bringt er 3,80, mit FlintAxe (kostet 8,6, hält 100 Schritte) 4,54,
     CopperAxe (18,4 und 100) 4,81, ObsidianAxe (9,3 und 50) 5,13, IronAxe (23,9 und 200) 5,54: Nur IronAxe entstehen. Kostet Eisen
     fünfmal so viel, bringt die IronAxe 4,99, dann entstehen ObsidianAxe. Ein Gebäude, dessen Arbeitsgang nur 0,3 einbringt: IronAxe
     0,35, CopperAxe 0,21, eine CopperAxe aus Überschuss (Preis 1,8) 0,41. Es holt die CopperAxe aus dem Lager.
   - *Kann der Spieler keins herstellen,* fragt der Platz das beste an, für das er etwas bauen dürfte. So sieht er, was fehlt.
   - *Transportmittel* (`ToolChooser::ChooseGear`): Gewinn = Weg, den die größere Ladung spart, × Lohn, minus Preis ÷ Haltbarkeit
     und Futter, bei voller Ladung gerechnet. Gibt es eine Ware, die niemand mit bloßen Händen tragen kann, kommt auch eins, das
     sich nicht lohnt. Verschleiß: so viele, wie in den letzten 10 Minuten in Gebrauch kamen.
   - *Berufe:* Bauarbeiter, Planierer, Geologen und Späher nehmen jedes Werkzeug ihrer Art (`Content::GetJobTools`, Abschnitt „Siedler
     nach Bedarf“, Regel 8). Liegt eins im Lager, bekommen sie das einfachste davon. Sonst entsteht das billigste, das der Spieler jetzt
     herstellen kann (`ToolChooser::ChooseForJob`): Ihnen nützt jedes gleich viel. *Beispiel:* Ein Bauarbeiter fehlt, im Lager liegt
     kein Hammer. 1 RockWedge kostet 3, 1 BronzeHammer 20: Es entsteht 1 RockWedge, kein BronzeHammer.
   - *Geologe und Späher:* Der Spieler ruft sie zu einer Fahne. Ist keiner im Lager, wird das Werkzeug für den nächsten geplant,
     denn sonst fragt niemand danach.
   - *Bronzeworks, die trotz „Needed x10“ steht* (Nutzer 2026-12-31: „Wieso hält diese Bronzeworks an? Es werden doch BronzeTools
     gebraucht und es ist schon alles da.“): Der Vorrat von 2 je Werkzeugart zählte im Fenster als Bedarf (x10), beim Anhalten aber
     nicht. Seit es keinen Werkzeugvorrat mehr gibt, zeigen beide dasselbe: „Needed“ steigt nur, wenn jemand das Werkzeug braucht.
   - *Zustand* `NotNeeded`, im Fenster „A: not needed“. Der Tooltip eines Werkzeugplatzes nennt das Werkzeug, das dort gerade am
     meisten bringt („Earns the most now: Iron Axe“), oder „none pays off“.
   - *Waffen* haben keinen Vorrat (F-293, Nutzer 2027-01-01: „Ja“): Es entstehen so viele, wie es freie Soldatenplätze und bestellte
     Soldaten gibt, alle Arten zusammengezählt, minus Lager und unterwegs (`isWeaponEntry`). *Beispiel:* 5 freie Plätze, im Lager 2
     BoneSpear und 3 BronzeSword: Es entsteht keine Waffe. Speere entstehen außerdem als Werkzeug für Hunter und Fisheries. Bis dahin
     kamen 16 Waffen dazu, die niemand brauchte. Für Beer und Schilde gilt weiter die Schwelle aller Waren.
   - Eine Bestellung des Spielers geht vor.
   - Tests: `TheMostProfitableToolIsMade`, `AToolThatDoesNotPayIsNotMade`, `TheCheapestToolForAJobIsMade`, `ToolsAreReplacedInTime`,
     `PlacesDoNotWaitForWhatIsTooScarce`, `InputsCountIfABuildingCanMakeThem`, `ToolsNobodyNeedsAreNotMade`,
     `NeededToolIsMadeFromLackingInputs`, `WeaponsAreOnlyMadeForSoldiers`.
   **Wissensmedien auf Vorrat nur aus übrigen Eingängen** (F-210, Nutzer 2026-12-25): Fehlen der laufenden Forschung keine Punkte
   seiner Art, ist ein Medium unerwünscht, solange einem **anderen** Abnehmer ein Eingang fehlt, aus dem es entsteht
   (`WareDistribution::GetMediaWaitingForInputs`, Zustand `SavesInputs`, im Fenster „A: saves input“).
   - *Ein Eingang fehlt anderen:* Von jeder seiner Waren wird mehr gebraucht, als da ist und kommt (Wert über x1), und außer
     dem Gebäudetyp, der das Medium macht, nimmt sie noch jemand: ein anderer Gebäudetyp des Spielers, Baustellen,
     Rekrutierung, Treibstoff, Haushalte oder Technologien. *Beispiel:* Clay nimmt nur die Pottery. Dass er knapp ist, hält
     sie nicht von der ClayTablet ab.
   - Test: `MediaOnlyFromSpareInputs`.
   **Wissensmedien** (F-152, Nutzer, 2026-12-23): Ein Medium ist Überschuss, wenn für jede Art von Wissenspunkten, die es
   bringt, die freien Punkte des Spielers mindestens so hoch sind wie die Kosten aller Technologien zusammen, die er
   noch erforschen kann (`getOpenKnowledge`; ohne erforschte, ohne von anderen genommene und ohne solche, die nur über
   diese erreichbar wären). Dann stellt kein Gebäude mehr Medien dieser Art her. Beispiel: Offen sind Technologien für 20
   LWP und 30 IWP, frei sind 25 LWP und 10 IWP: Der BoneCarver macht keine Medien mit LWP mehr, nur noch die mit IWP. Test: `MediaStopWhenAllTechnologiesAreCovered`.
5. **Wert nach Bedarf** (F-204, Nutzer 2026-12-24): Wert = Bedarf ÷ Angebot in den nächsten 10 Minuten, von x0.10 bis x10.
   Es ist die Knappheit der Warenwerte (Abschnitt „Warenwerte“). x1: ausgeglichen. x4: Viermal so viel wird gebraucht, wie
   da ist. x0.10: Niemand braucht die Ware. Bis dahin verglich ein Wert von 0 bis 1000 (im Fenster in Prozent) die Stückzahl
   aller Waren miteinander. Beispiel: OldWorldCottonSeed stand bei 0 Stück auf 100 %, obwohl niemand es brauchte.
   Zustände: `Valued` (hat einen Wert), `Surplus`, `Paused`, `NoBuilding` (kein Gebäude des Spielers stellt sie her) und
   `NotPossible` (er hat so ein Gebäude, aber an keinem seiner Plätze ist die Ware möglich, F-203; im Fenster „A: not here“),
   `SavesInputs` (Medien auf Vorrat, deren Eingänge anderen fehlen, F-210) und `NotNeeded` (Werkzeuge, die niemand braucht).
   Der Spieler kann den Wert selbst festlegen (`WareSetting::manualScarcity`).
6. **Gebäude, die ein Produkt wählen** (`outputs` mit mehreren Produkten, Schlosserei, Waffenschmiede; Gebäude mit
   Gruppen siehe „Gruppen aus Eingängen und Produkten“) wählen bei jedem Arbeitsbeginn (Waffenschmiede beim Ablegen):
   - zuerst ein bestelltes Produkt (die Bestellung gilt für alle Gebäude, wer zuerst anfängt, erfüllt sie);
   - sonst unter den erwünschten Produkten: Gebäudewert = (Wert − niedrigster Wert der eigenen Produkte) ÷ (höchster −
     niedrigster), höchstes 100 %, niedrigstes 0 %; Wahrscheinlichkeit = Gebäudewert ÷ Summe. Beispiel Schlosserei:
     Axt x5, Sense x3, Säge x1, Hammer im Überschuss (fällt heraus) → Axt 100 %, Sense 50 %, Säge 0 % → 2/3 Äxte, 1/3
     Sensen. Alle gleich: gleich verteilt;
   - Bei Ertrag über 1 wird jede weitere Ware neu gewählt.
7. **Anhalten:** Eine Ware ist unerwünscht, wenn sie automatisch angehalten wird und Überschuss ist, oder wenn der
   Spieler sie angehalten hat. Ein Gebäude hält an, wenn alle seine erforschten Produkte
   unerwünscht sind und keines bestellt ist (Bauernhof: Getreide und Stroh). Eigenes Saatgut und Waren, die nur
   zurückkommen, zählen nicht (F-203, F-131). Bei Gebäuden mit mehreren Vorkommen, Pflanzen oder Erzen zählen nur die, die
   an ihrem Platz möglich sind. Angehalten heißt wie „Produktion
   stoppen“: kein Arbeitsschritt, keine Eingänge und Werkzeuge bestellen (`nobUsual::IsProductionStopped`). Was von
   selbst anhält, läuft von selbst wieder an; was der Spieler anhält, bleibt angehalten. Ein Gebäude speichert keinen
   eigenen Zustand dafür; ändert er sich, wird der Arbeiter geweckt bzw. gestoppt.
   **Holzfäller und Förster** (Nutzer, 2026-12-23, `isTreeWanted`): Eine Baumart ist gebraucht, wenn ihr Holz oder ein
   Produkt nur dieser Art (LindenBast, BirchBark) nicht unerwünscht oder bestellt ist. Setzlinge zählen dabei
   nicht. Der Holzfäller geht nur zu Bäumen gebrauchter Arten; stehen nur andere da, hält er an, und das Gebäude gilt
   nicht als erschöpft (F-203; der Jäger ebenso, wenn in seinem Gebiet nur Tiere leben, deren Waren Überschuss sind). Der Förster bestellt nur Setzlinge gebrauchter Arten und pflanzt sie zuerst. Ist keine Art
   gebraucht, halten beide an. Beispiel: 400 PineLog im Lager, der SpinningMill fehlt LindenBast: Es werden nur Linden
   gefällt und gepflanzt. Alle anderen Sammler, Plantagen und Minen haben ein Hauptprodukt und halten an, wenn alle ihre
   Produkte Überschuss sind. Tests: `WoodcutterFellsOnlyWantedSpecies`, `ForesterPlantsOnlyWantedSpecies`.
8. **Frequenz:** alle 200 GF (10 Sekunden), versetzt: Spieler p rechnet bei GF mod 200 = p × 200 ÷ Spielerzahl. Eine
   geänderte Einstellung wirkt sofort.
9. **Fenster „Ware distribution“** (`iwWareDistribution`, Hauptmenü): eine Zeile je Ware mit Bestand, freien Stück, Wert,
   Bedarf als Faktor (z. B. „x4.0“; rot ab x2, grün bis x0.50, dazwischen gelb; 21 Stufen, x1 in der Mitte; klicken oder
   ziehen = manuell; „-“, wenn seine Gebäude die Ware an keinem Platz bekommen), A/M für den Bedarf, Bestellungen mit +/−
   und dem Zustand der Herstellung (A: automatisch, „running“, „surplus“, „no building“, „not here“). Fehlt nur das
   Gebäude („no building“), steht der Bedarf seit 2026-12-25 da: Der Spieler sieht, wofür er eins braucht. Suche, Filter
   und Kategorien: Abschnitt „Oberfläche“. Siedler, Wohnraum, Soldaten und Bauplätze stehen seit 2026-12-28
   mit denselben Spalten unter „All wares“ und in der Kategorie „Land and people“ (Abschnitt „Warenwerte“).
10. **Waffenschmiede:** gehört dazu; das Addon „halbe Kosten für Militärausrüstung“ wirkt im Zivilisationsmodus nicht
    (es setzt das Abwechseln voraus). Schilde aller Völker zählen als eine Ware.
11. **Lua:** `outputChoice` gibt es nur noch als `"knowledge"`. `rttr:AddRegulator`, die Regler `Equipment`,
    `WoodenTools`, `ObsidianTools` und der Werkzeugregler je Art entfallen.
12. **KI:** Sie stellt keine Werkzeug-Regler mehr ein und bestellt keine Werkzeuge (`OrderTools`, `ResolveTools`,
    `ComputeToolFlows` entfallen, Werkzeughersteller werden gemessen wie alle Gebäude). Ihr Planer entscheidet nur, wie
    viele Gebäude es gibt. Angehaltene Gebäude (automatisch, manuell oder vom Spieler gestoppt) zählen mit ihrer vollen
    Arbeitskraft (Abschnitt „Prognose“, Herstellung; Nutzer, 2026-11-22).
    **Regel A** (Gebäude mit mehreren Produkten): Ihre Kapazität zählt einmal über alle Produkte. Was ihre Gebäude in der
    Bilanzlänge liefern müssen: je Produkt was sie davon jetzt herstellen, plus was fehlt, minus was übrig ist
    (höchstens 0 abgezogen); ein Gruppenmangel zählt nur beim Herstellertyp, den der Planer für die Gruppe wählt. Fehlt
    nach der Kapazität (Gebäude, die arbeiten können, angehaltene und kommende × Waren je Minute, während sie arbeiten ×
    Bilanzlänge) etwas, kommen so viele neue, bis es reicht. „Was sie jetzt herstellen“ enthält die volle Arbeitskraft
    der angehaltenen Minuten, wie die Prognose. Beispiel: 1 Schlosserei, 2 Werkzeuge/min, in 5 min 5 Äxte
    und 5 Sägen, Axt −8, Säge +3: Äxte 5 + 8 = 13, Sägen 5 − 3 = 2, zusammen 15, Kapazität 10, es fehlen 5 → 1 neue
    Schlosserei (je Produkt gerechnet wären es 2).
    Nicht für den Holzfäller: Er wählt sein Holz nicht (L1, „Korrekturen der Planung", 05.12.).

### Tests und Ergebnisse zu F-203 und F-204 (Stand 2026-12-24)

**Tests:** `CivSeveralSourcesSuite` (`OwnSeedDoesNotKeepTheFarmRunning`, `SurplusStopsTheFarm`,
`FarmAsksOnlyForSeedItCanGet`, `SeedsOfAllPlantsShareTheSpace`, `CollectorStopsWithOnlySurplusInReach`,
`EmptyCollectorTellsThePlayer`, `SourcesAreSaved`, `WindowShowsTheNeedAsAFactor`, `ForecastCountsWhatThePlaceOffers`,
`WorkTimeOfSeveralSourcesIsMeasured`), `CivOutputChoiceSuite` (`ScarcitySteps`, `ValueIsDemandComparedToSupply`,
`BuildingChoosesByTheDemand`). Dazu eine Partie nach 2 Stunden gespeichert, geladen und wieder gespeichert (beide
Spielstände gleich) und eine Aufzeichnung ohne Abweichung abgespielt.

**Testspiele:** Zufallskarte 512, 4 KI, 3 Stunden, „a lot“, Kartennummern 1, 3, 5 und 9. Vorher = ohne diese Änderung.

| Messung (niedrigster bis höchster Wert der 4 Karten) | vorher | nachher |
|---|---|---|
| Die Ware mit dem höchsten Wert ist an keinem Platz des Spielers möglich | 29 bis 78 % der Minuten | 0 bis 0,6 % |
| Angefragtes Saatgut je Farm im Mittel | 22 bis 55 Stück | 0 bis 2,6 Stück |
| Davon Saatgut, das der Spieler nicht bekommen kann | 87 bis 98 % | 0 bis 1,5 % |
| OreCollector angehalten (hätte halten sollen: vorher 53 bis 70 %, nachher 54 bis 65 %) | 4 bis 31 % | 54 bis 65 % |
| DiggingPit angehalten (hätte halten sollen: vorher 59 bis 74 %, nachher 51 bis 72 %) | 4 bis 25 % | 51 bis 72 % |
| Land aller KI zusammen, alle 4 Karten | 176 841 | 178 689 |

- Der Spieler hält alle Fasern an (Karte 5, ab Minute 90): vorher 0 von 1465 Gebäudeminuten der FiberFarm angehalten und
  2262 Pflanzen weiter geerntet, nachher 264 von 269 Gebäudeminuten angehalten und 0 geerntet.
- Die GrainFarm erntet weiter Weizen, der Überschuss ist, solange Thatch gebraucht wird: Beides kommt aus derselben Pflanze.
- **Kaum besser: die Genauigkeit der Prognose** für zusammengelegte Gebäude. Verglichen mit dem, was in den nächsten 10
  Minuten wirklich entstand, sagte sie auf den Karten 5 und 9 vorher 38 und 37 % zu viel voraus, nachher 42 und 35 %. Der
  Anteil für Waren, die der Spieler nirgends gewinnen kann, sank von 6 und 4 % auf 2 %. Der Rest kommt daher, dass die
  Prognose die letzten 10 Minuten fortschreibt, Sammler aber oft die Ware wechseln oder ihr Vorkommen leeren.

### Rekrutierung mit eigenen Waffen (T37, Stand 2026-12-22)

Entscheidungen des Nutzers: F-16, F-17 (Schreibweise und Regeln) und F-130 vom 22.12. („Ja, auch für die KI“).

`wares.lua`: `rttr:SetRecruitment{ "Beer", "Weapon", "Shield" }`. Jeder Eintrag ist eine Tag-Abfrage. Ein Lagerhaus macht aus
1 Gehilfen und von jedem Eintrag 1 passenden Ware einen Soldaten.

- Den Tag `Weapon` haben alle Schwerter und Speere (IronSword, CopperSword, BronzeSword, ObsidianSword, CopperSpear,
  BronzeSpear, ObsidianSpear), den Tag `Shield` alle Schilde (IronShield, CopperShield, BronzeShield). Speere zählen als
  Übergang bis zum neuen Militär (M3).
- Verbraucht wird je Eintrag die Ware, von der in diesem Lagerhaus am meisten liegt. Beispiel: 5 IronSword und 8 BronzeSword:
  Der nächste Soldat nimmt ein BronzeSword. Bei gleicher Zahl gilt die feste Reihenfolge der Waren (eingebaute zuerst).
- Alle Soldaten sind gleich stark, egal womit sie rekrutiert wurden. Unterschiede kommen erst mit M3.
- Eine Ware darf nur zu einem Eintrag passen, sonst Ladefehler. Ohne die Zeile gilt das Original (1 Schwert, 1 Schild, 1
  Bier).
- **Gesamtverteilung und Warenwerte:** Die Waren eines Eintrags sind eine Gruppe. Bronzeschwerter sind erst Überschuss, wenn
  alle Waffen zusammen für die freien Soldatenplätze reichen (kein Vorrat, F-293). Damit laufen BronzeArmory und BronzeSmelter, und Kupfererz hat einen Abnehmer.
- **KI:** Das Soldatenziel verlangt je Eintrag eine Menge, egal aus welchem Material. `PlanDemand` wählt den Erzeuger mit der
  kürzesten Amortisationszeit (Armory, BronzeArmory, ObsidianWorkshop). Ist keiner erforscht, forscht die KI zum billigsten.
  Beispiel: BronzeArmory braucht 8 Wissenspunkte nach dem BronzeAge, die Armory erst metallurgy und weaponsmithing.

Code: `Content::GetRecruitmentWares`, `nobBaseWarehouse::HandleRecrutingEvent`, `EconomyForecast` (Gruppen),
`EconomyPlanner::PlanGoals`. Tests: `CivRecruitmentSuite`.

**Freie Soldatenplätze sind Bedarf** (2026-12-31): Je freiem Platz in den Militärgebäuden fehlt von jedem Eintrag der Rekrutierung eine
Ware, solange der Regler der Rekrutierung über 0 steht (`getForecastExtra` in `civ/WareDistribution.cpp`), mindestens so viele wie
bestellte Soldaten. *Beispiel:* 36 Soldaten für 108 Plätze, 8 Beer, 40 Speere und kein Schild im Lager: 72 Schilde fehlen (x10), 64
Beer (x9), 32 Waffen (x1.8). Die Schmieden machen zuerst Schilde. Vorher zählte nur, was die Rekrutierung in den letzten 10 Minuten
verbraucht hatte: Ohne Schilde wurde niemand Soldat, also wurde keiner verbraucht, also galten Schilde als unnötig (x0.10), und kein
Gebäude machte welche. In einer Testpartie mit 8 KI und Startwaren „normal“ kam auch deshalb in 3 Stunden kein einziger Soldat dazu. Test:
`FreeSoldierPlacesNeedTheirWares`.

**Soldaten ohne Getreide:** Liegt kein Getreide im Gebiet einer KI, gibt es kein Beer und damit keinen neuen Soldaten. Das ist so
gewollt bis zur Militärreform (F-149 „Weg zu Soldaten ohne Getreide“). Der Bericht der KI nennt es: „zu Beer gibt es noch keinen Weg“.

**Ziel „Beförderung“ der KI** (T81, Nutzer: „Warum baut die KI keine Münzpräge?“): Ein Ziel der KI gab es für Nahrung, Baumaterial,
Werkzeuge, Soldaten, Transportmittel, Forschung und Wissen, aber keines für Coins. Deshalb kamen weder die Technologie „Coinage“
noch Goldgrube und Mint. `EconomyPlanner::PlanPromotion` zählt die Militärgebäude, die Coins annehmen und in denen noch Soldaten im
Rang steigen können: Ihre freien Plätze für Coins, ohne den Vorrat im Lager, sollen in 30 Minuten gefüllt sein. *Beispiel:* 6 Plätze, 1
Münze liegt darin: 5 fehlen, 0,17 je Minute. Das Ziel kommt nach „Soldaten“ und vor „Transport“.

**Besatzung im Landesinneren** (erster Teil von T14 „KI: Besatzung über den Regler“, F-312 „Soldaten im Landesinneren“, Nutzer 2027-01-01:
„Ja“, `AIPlayerJH::MilUpgradeOptim`): In den Gebäuden im Landesinneren, die die KI ausdünnt, bleibt 1 Soldat. Ihr Besatzungsregler steht dann
für jeden Rang auf 0: Der letzte Soldat geht nie, und das Gebäude fordert keinen neuen an. Kommt die Grenze näher, stellt die KI ihn wieder
auf voll. Die letzten 6 Gebäude der Liste (oder ein Fünftel, wenn das mehr ist), die Gebäude an der Grenze und das Ausbildungsgebäude ändern
sich nicht.
- *Warum:* Hatte die KI Münzen, verlangte sie im Landesinneren volle Gebäude (Militäreinstellung 4) und schickte zugleich alle 73 GF alle
  Soldaten bis auf einen weg. 17 bis 86 Soldaten je Minute liefen so im Kreis, und im Hauptquartier fehlten sie für neue Gebäude.
- Offen bleibt F-58 „Soldaten je Gebäude“: welcher Rang wo stehen soll. Test: `InlandBuildingsKeepOneSoldier`.

### Warenwerte (Stand 2026-12-30)

Idee des Nutzers (F-115, F-116): Jede Ware hat einen Wert, der sich aus der Lage ergibt. Alle Kosten sind Summen dieser
Werte. Seit 2026-12-30 (T109 „Worth neu aufbauen“, Nutzer: „Es sollte halt so wie in der echten Welt berechnet werden, damit
eine realistische Wirtschaft entstehen kann“) gehören alle Kosten dazu: Arbeit mit einem Lohn, Gebäude und Boden mit einem
Ertrag, und die Wege. Keine dieser Zahlen ist festgelegt, das Spiel rechnet sie aus der laufenden Partie.

Code: `civ/ProductionCosts.*` (Lohn, Ertrag, Wege), `civ/WareValues.*` (Preise), Test-Suiten `ProductionCostsSuite` und
`CivWareValuesSuite`. Nur ganze Zahlen, auf jedem Rechner gleich, im Spielstand gespeichert (Version 69, ältere Spielstände laden
nicht). Einheit: 1 ist der Wert einer durchschnittlichen Arbeitsminute (gespeichert in Tausendsteln).

**In Kürze**

1. *Normaler Preis* (`GetBase`): was es kostet, 1 Stück herzustellen und ins Lager zu bringen.
2. *Preis jetzt* (`GetWorth`): der normale Preis und die Knappheit. Was ein Abnehmer bezahlt (`GetUseWorth`), kann weniger sein, wenn
   ihm auch eine billigere Ware recht ist. Er gilt für alles: Fenster, Wahl der Produkte, Werkzeuge,
   Inputverteilung und KI.

#### Lohn: was eine Arbeitsminute kostet

- **Untergrenze sind die Lebenskosten eines Siedlers je Minute:** seine Nahrung, sein Wasser und seine Wärme zum Preis von
  **heute** der Waren, die die Haushalte zuletzt verbraucht haben, und die Miete für sein Bett. Die Miete ist der Ertrag (unten),
  den sein Anteil am Haus bringen muss. Kalte Orte brauchen mehr Brennholz, der Lohn ist dort also höher.
  - Hunger hebt also den Lohn (Nutzer 2026-12-31: „Ist das nicht genau der realistischste Effekt“). Alle anderen Waren werden dann
    teurer, die am wenigsten einträglichen Gebäude machen Verlust und halten an, und Werkzeuge lohnen sich eher.
  - Es zählt nur, was es zu kaufen gibt. *Beispiel:* Die Hälfte der Nahrung fehlt, sie kostet das 5,7-Fache. Jeder isst halb so
    viel und gibt dafür 2,8-mal so viel aus. Der Preis endet beim Zehnfachen (erreicht, wenn 60 % fehlen). Fehlt noch mehr, bleibt
    es bei dem, was ein Siedler dann ausgibt, dem 4-Fachen. Ohne diese Regel stiegen die Lebenskosten eines Reichs ohne Wasser in
    einer Testpartie auf das 7-Fache, für Wasser, das es gar nicht gab.
  - Ebenso die Miete: Wer kein Bett bekommt, zahlt keine. *Beispiel:* Es gibt halb so viele Betten wie Siedler, jedes kostet das
    Doppelte. Im Mittel zahlt ein Siedler so viel wie sonst. Zu viele Betten senken die Miete.
- **Gibt es Siedler ohne Arbeit, ist der Lohn genau das.** Niemand muss mehr bieten.
- **Fehlen Siedler, steigt er** auf das, was die am wenigsten einträgliche noch besetzte Stelle einbringt
  (`FindMarketWage`). *Beispiel:* 100 Stellen, 95 Siedler. Die 5 schlechtesten Stellen bringen 0,1 bis 0,3 je Minute, die nächste
  0,35. Der Lohn ist 0,35: Wer weniger einbringt, bekommt dafür niemanden.
- **Obergrenze ist 1,** der ganze Ertrag der Arbeit.
- Er folgt dem Markt langsam: in jeder Rechnung ein Sechzigstel des Unterschieds (10 Spielminuten).
- Ohne Bevölkerung (`rttr:SetPopulation` fehlt) ist der Lohn 1 und der Ertrag 0. Dann zählt nur die Arbeit.

#### Ertrag: was Gebäude und Boden kosten

Von dem, was die Arbeit einbringt, bleibt nach dem Lohn ein Rest. Er ist der Ertrag aller Gebäude und Bauplätze und verteilt sich
nach ihrem Wert. So bezahlen die Waren ihre Baukosten, ohne dass jemand festlegt, wie lange ein Gebäude steht (F-277).

- **Ertrag je Minute** = (1 − Lohn) × Leute, die gerade arbeiten ÷ Wert der Gebäude, in denen sie arbeiten.
  *Beispiel:* 100 Leute arbeiten, der Lohn ist 0,2. Je Minute bleiben 80 übrig. Die arbeitenden Gebäude sind zusammen 1600 wert:
  5 % je Minute. Ein Gebäude im Wert von 12 trägt je Minute 0,6 zu seinen Waren bei.
- **Wert eines Gebäudes** (`GetBuildingWorth`): Baumaterial, Arbeit des Bauarbeiters, Weg der Waren zur Baustelle, Bauplatz, und
  Fläche, die es allein nutzt (Felder, Wald eines Holzfällers mit Förster).
- **Folge, wie in der echten Welt:** Ist Arbeit billig, sind Gebäude und Maschinen im Vergleich teuer, und es lohnt sich
  Handarbeit. Ist Arbeit teuer, sind sie billig, und es lohnt sich, Arbeit durch Maschinen zu ersetzen.
- **Anlaufzeit** (Nutzer 2026-12-31, `START_UP_MINUTES` = 5): Was ein Gebäude in den ersten 5 Minuten seiner Arbeit tut (ab der
  Ankunft seines ersten Arbeiters, `nobUsual::GetStartedGF`), zählt in keinem Preis, weder beim Ertrag noch bei der Arbeitszeit
  seiner Waren noch beim Verlust. Danach zählt es mit der Zeit, die es seitdem gearbeitet hat, der Ertrag springt also nicht.
  *Warum 5:* gemessen in 2 Partien mit 8 KI an 840 neuen Gebäuden. In der 1. Minute stellt ein Gebäude 0,1 Waren her, in der 2.
  0,6, in der 3. 1,0, in der 4. 1,2, ab der 5. 1,5 und danach bleibt es dabei. Hat zu Beginn der Partie noch kein Gebäude seine
  Anlaufzeit hinter sich, ist nichts zu messen. Bis dahin gelten die Spieldaten: ein durchschnittliches Gebäude, das die ganze
  Zeit arbeitet.

#### Wege

Die Arbeitszeit der Lagerträger und der Ertrag der Lagerhäuser verteilen sich auf alle hergestellten Waren, nach Volumen × Weg vom
Gebäude zum nächsten Lager (`GetTransportCost`). *Beispiel:* Ein Stamm (Volumen 2) aus einem Wald 40 Knoten vom Lager trägt
gut 13-mal so viel wie ein Fisch (0,6) aus einer Fishery in 10 Knoten Entfernung. Die Zeit, in der Arbeiter und Träger eines
Gebäudes selbst Waren holen, und ihre Pausen gehören zu seiner Arbeit (`GetLabour`). Sind die Lagerträger zu Beginn der Partie
in 10 Minuten zusammen erst weniger als 12 Minuten gelaufen, gelten 20 übliche Gänge über 18 Knoten, danach nur die Messung.

#### Normaler Preis (`PriceCalculation::CalcNormalPrices`)

**Verbrauchte Waren + Verschleiß der Werkzeuge + Arbeitszeit × Lohn + Ertrag des Gebäudes und seines Bodens + Weg ins Lager.** Bei
Holz kommt die Arbeit der Förster dazu. Das Fenster zeigt diese Teile („Made of“).

- **Arbeitszeit** (`EconomyForecast::GetMadeSteps`): gemessen, Arbeitszeit aller Gebäude des Typs in den letzten 10 Minuten ÷
  Arbeitsschritte, die in ihren Waren stecken. Ohne Messung aus den Spieldaten.
- **Mehrere Waren in einem Arbeitsschritt** (Nutzer 2026-12-30: „Jede Ware hat ihren eigenen Preis […] Gebäude mit mehreren Waren
  haben halt einfach mehrere Waren“, ersetzt F-176): Die Kosten des Schritts verteilen sich nach Menge × Bedarf.
  *Beispiel:* Ein Schaf kostet 3 und bringt 1 Meat und 1 Wool. Fehlt Meat (x2) und liegt Wool herum (x0.5), trägt Meat 2,4 und
  Wool 0,6. Werden beide gleich gebraucht, trägt jede 1,5. Den Weg ins Lager bezahlt jede selbst. Der Bedarf ist dafür das Mittel
  von 10 Minuten (`costShares_`). Eine Hauptware gibt es nicht. Saatgut und Setzlinge tragen keine Kosten: Sie dienen nur dazu,
  dieselbe Pflanze wieder zu bekommen. Waren, die nur zurückkommen (WoodenBucket des Wassers), senken die Kosten der Eingänge.
- **Mehrere Gebäudetypen für dieselbe Ware** (`ChooseOffer`): Es zählt der teuerste, der für den Bedarf noch gebraucht wird.
  *Beispiel:* Hunter und Slaughterhouse liefern je 10 Meat, der Hunter für 1,5, das Slaughterhouse für 4. Werden alle 20
  gebraucht, kostet Meat 4, denn für 1,5 machte das Slaughterhouse keins mehr. Reichen 10, kostet es 1,5.
- **Nur Wege, die der Spieler gehen kann** (W2): Er muss das Gebäude bauen dürfen. Braucht das Rezept ein Vorkommen oder ein Erz,
  muss es eins im eigenen Land geben, oder ein Gebäude des Spielers hat in den letzten 10 Minuten so gearbeitet. Braucht es eine
  Pflanze, muss sie im eigenen Land wachsen können, und der Spieler muss Saatgut davon besitzen oder die Pflanze muss dort stehen
  (F-203). Alle anderen Wege zählen nur für Waren, die sonst gar keinen Preis hätten.
- **Mehrere mögliche Waren in einem Eingang** (W3): Es zählt die Mischung, die der Gebäudetyp in den letzten 10 Minuten wirklich
  verbraucht hat, ohne Verbrauch die billigste Ware.
- Höchstens das Dreifache des billigsten Wegs, damit sich Preise in Kreisläufen nicht hochschaukeln (`MAX_MIXTURE_FACTOR`).

#### Preis jetzt (`PriceCalculation::CalcPricesNow`)

- **Die Ware fehlt:** das Größere aus (a) ihren Kosten mit den heutigen Preisen ihrer Eingänge und (b) normaler Preis ×
  Preisanstieg. *Beispiel:* Iron kostet normal 5, davon 2 für Coal. Coal kostet gerade 10, von Iron fehlt die Hälfte: (a) 13,
  (b) 10. Iron kostet 13. So wandert Knappheit durch die Warenkette.
- **Es gibt zu viel:** Kosten mit den heutigen Preisen × Knappheit, der Preis sinkt also unter die Kosten.
- **Preisanstieg** (`calcPriceRise`): Fehlt die Hälfte (x2), kostet eine Ware das Doppelte. Bei Food, Water und Warmth gilt die
  Knappheit hoch 2,5, also das 5,7-Fache, denn auf sie kann niemand warten (`priceRise` in `population.lua`, nach den
  Getreidepreisen von Gregory King und Charles Davenant um 1700).
- **Grenzen:** ein Zehntel bis das Zehnfache des normalen Preises.
- **Der beste Käufer ist die Obergrenze** (`LimitToBestBuyer`): Eine Ware, die nur Werkstätten verbrauchen, ist nie mehr wert, als
  die beste davon daraus macht. *Beispiel:* Braucht nur noch der Pfeilmacher Kupfer und will niemand Pfeile, ist auch Kupfer billig.
- **Austauschbare Waren** (`GetUseWorth`, T119, Regel 6, Nutzer 2026-12-31): Nimmt ein Abnehmer auch andere Waren, bezahlt er für keine
  mehr als für die billigste davon, mal Knappheit. Bei mehreren Abnehmern zählt der, der am meisten bezahlt. Danach wählen Gebäude
  zwischen ihren Gruppen, und danach richtet sich der Verlust (unten). *Beispiel:* 1 BoneSpear kostet 3,6, 1 CopperSpear 24,5. Wer
  Soldaten rekrutiert, bezahlt für beide 3,6. Erst wenn 7-mal so viele Waffen fehlen, wie da sind, bezahlt er 25, und der CopperSpear
  lohnt sich.
  - **Nahrung, Wasser und Wärme:** Es zählt der Preis für denselben Nutzen (1 Bread ist so viel wie 2 Fish), und darauf kann niemand
    warten. Reicht das Billige nicht für alle, bezahlen die Haushalte auch das Teurere, das für den Rest nötig ist
    (`FindWaresForNeeds`). *Beispiel:* 40 Nahrung nötig, 25 Fish da, Bread kostet 8-mal so viel: Die 15 fehlenden bezahlen sie als
    Bread. Ohne diesen Zusatz verhungerte in einer Testpartie ein Reich: Wilde Früchte wären billig gewesen, es gab aber fast keine.
  - Test: `NobodyPaysMoreThanForTheCheapestSubstitute`.
- **Ein Preis für alles** (`getChoiceWorth`): Als Produkt und als Eingang zählt dieselbe Zahl. Hat der Spieler die Knappheit im
  Fenster festgelegt, gilt seine.

#### Verlust

Sind die Waren eines Rezepts 10 Minuten lang ununterbrochen weniger wert als die verbrauchten Waren, die Arbeit und der Weg, hält das
Gebäude an (`IsMakingLoss`, `isMakingLoss`). Das Fenster nennt den Grund („costs more than it earns“). Lohnt es sich wieder,
arbeitet es sofort weiter. Der Ertrag des Gebäudes zählt nicht mit: Es steht schon da. *Beispiel:* 1 Beer ist gerade 1,5 wert, Grain
und Water dafür kosten 3.

**Kein Gewinn, keine Herstellung** (T119, Regel 7, Nutzer 2026-12-31): Das gilt auch, wenn die Ware fehlt und niemand sonst sie
herstellt. Bis dahin war das eine Ausnahme. Fehlt etwas wirklich, steigt sein Preis, bis es sich lohnt. Steigt er nicht, bringt die Ware
ihrem Käufer weniger, als sie kostet. Kann ein Gebäude zwischen mehreren Waren wählen, zählt jede für sich (`isLossProduct`):
Die Copperworks machen CopperAxe mit Gewinn und keine CopperSpear, solange BoneSpear billiger sind. Ausnahmen:

- Werkzeuge und Transportmittel, die jemand braucht: Sie bringen ihm mehr, als sie kosten (Abschnitt „Gesamtverteilung“, Regel 4).
- Wissensmedien, solange einer Technologie, die der Spieler noch erforschen kann, Punkte ihrer Art fehlen.
- Kein Gebäude des Typs hat seine Anlaufzeit hinter sich.
- Der Spieler hat eine der Waren bestellt, ihren Bedarf festgelegt oder lässt sie von Hand laufen.
- Rodende Holzfäller (sie machen Land frei) und Gebäude mit einem Eingang „nur Überschuss“ (Composter).

#### Knappheit

- **Knappheit** (F-119): Bedarf ÷ Angebot in den nächsten 10 Minuten, zwischen 0,1 und 10, Mittel der letzten 6 Rechnungen
  (1 Minute). 1 heißt ausgeglichen. Bedarf = offene Anfragen + geplant + Verbrauch, Angebot = Lager + unterwegs +
  Herstellung.
  - **Austauschbare Waren** (T71, Nutzer 2026-12-25, `calcDemandGroups`): Gerechnet wird je Gruppe von Waren, die ein Abnehmer
    gleich gern nimmt. Eine Ware ist so knapp wie die knappste Gruppe, zu der sie gehört. Für sich allein zählt sie nur mit dem
    Bedarf der Abnehmer, die genau sie nehmen (`EconomyForecast::GetDemandAlone`).
    Beispiel (Karte 9, Minute 148): Baustellen haben in 10 Minuten 29 Cobblestones verbaut, 2 liegen noch da, dazu 43
    Limestone. Alle Stones zusammen stehen bei x0.56, jedes BasicBuildingMaterial bei x0.78: Cobblestones steht auf x0.78. Bis
    dahin zählten die 29 für Cobblestones allein, und es stand auf x1.7, obwohl nichts fehlte.
  - Verlangt jemand genau die eine Ware (eine Technologie kostet 1 Cobblestones), ist sie knapp, auch wenn Ersatz daliegt.
  - Fragt gerade niemand eine Gruppe mit ihr an, wurde sie aber in den letzten 10 Minuten verbraucht, zählt die Gruppe
    dessen, der sie verbraucht hat. Bei Baustellen ist nicht bekannt, für welchen Eintrag der Baukosten: Dann zählt der
    Abnehmer, dem am wenigsten fehlt.
  - Waren, die niemand gegen andere tauscht, zählen allein mit ihrem ganzen Bedarf. Ein Werkzeug fragt nur der Platz an, an dem es
    sich am meisten lohnt (Abschnitt „Gesamtverteilung“, Regel 4).
  - **Waffen, Schilde und Bier:** Was die freien Soldatenplätze und bestellten Soldaten brauchen, steht im geplanten Bedarf
    (Abschnitt „Rekrutierung mit eigenen Waffen“, „Freie Soldatenplätze sind Bedarf“). Test: `FreeSoldierPlacesNeedTheirWares`.
  - **Warengruppen** („Tags“, seit 2026-12-28 Teil des Spielzustands, `DistributionData::groups`): Alle Abnehmer, deren Waren
    denselben engsten Tag haben, fragen nach derselben Gruppe. Je Gruppe rechnet die Gesamtverteilung
    - den **Bedarf** mit demselben Mittel der letzten Minute wie bei den Waren (`WareValues::GetGroupScarcity`): der Abnehmer
      der Gruppe, dem am meisten fehlt. Eine Gruppe steht damit nie höher als ihre gesuchteste Ware.
    - die **Zahl** (`GetGroupNumber`): Bestand der Lager und unterwegs, minus alle Anfragen. Was einem Abnehmer fehlt, zählt
      einmal.

    Bis dahin rechnete nur das Fenster die Gruppen, und zwar falsch: Der Bedarf war der Augenblick statt des Mittels (Arrows
    x10 mit „Tags“, x2.6 ohne), und die Zahl war die Summe über alle Waren. Fehlen 6 Fibers, steht bei jeder der 12 Fasern −6,
    denn jede würde helfen. Zusammen zeigte das Fenster −72 (nachgespielt in der Partie des Nutzers vom 27.12.). Auf das Spiel
    selbst wirkte das nicht: Gebäude, Inputverteilung und KI rechnen je Ware.
  - Dieselben Gruppen gelten für die Liste der fehlenden Waren (Warenleiste, `WareGuide::FindNeeds`) und für den Wert der
    Endprodukte in der Inputverteilung. Der Tooltip der Spalte „Needed“ nennt sie, z. B. „Basic Building Material x1.9,
    Stones x0.56“ (`iwWareDistribution::GetNeedTooltip`).
  - Tests: `ASubstituteInStockMeansNoNeed`, `ConsumersOfOneWareCountAlone`.
- **Wissensmedien** (F-157, Nutzer 2026-12-23): Niemand verbraucht sie, deshalb hatten sie bis dahin immer die Knappheit
  0,1. Jetzt sind sie so knapp wie die Wissenspunkte ihrer Art (`calcKnowledgeDemand`): Punkte, die der laufenden
  Forschung fehlen ÷ Punkte, die in den nächsten 10 Minuten dazukommen (Herstellung der Medien und Medien unterwegs, mit
  dem Faktor ihres Lagerorts, dazu die Punkte der Baustellen). Beispiel: 12 LWP fehlen, 4 kommen: Knappheit 3. Ohne laufende
  Forschung oder wenn nichts fehlt: 0,1. Folge: Pottery und CordageShop machen eher Medien, solange Punkte fehlen. Je mehr
  sie machen, desto weniger ist das nächste wert, dann kommen wieder ihre anderen Waren dran. Welche Art ein
  Arbeitsschritt macht, bestimmt derselbe Bedarf (`getMediaWeights`, seit T90); der Wert der Gruppe ist das Mittel der
  Medien nach diesen Gewichten. Tests: `MediaAreWorthMoreWhileKnowledgeIsMissing`, `ScarcityOfKnowledgePoints`,
  `MediaFollowTheMissingPoints`.
- **Bedarf an einer Gruppe:** zählt mit der billigsten Ware der Gruppe, die der Spieler bekommen kann. Auf der Baustelle ist
  1 Brett so viel wert wie 1 Stamm. Waren, die ein Gebäude gezielt herstellt, gehen vor Waren, die immer nur mit einer anderen
  zusammen kommen (Thatch mit Wheat): Von diesen gibt es nicht gleich mehr, wenn jemand sie braucht (`GetCheapestOf`).
- **Bauplatz** (F-120, klein, mittel, groß, Mine), `WareValues::UpdatePlacesAndPeople`: Mehr Bauplätze gibt es nur durch
  Ausdehnung.
  - **Normaler Preis** = (Baukosten des billigsten erlaubten Militärgebäudes mit Bauarbeit und Wegen + volle Besatzung × Wert eines Soldaten) ÷ Bauplätze
    dieser Größe, die es bringt.
  - **Bauplätze, die es bringt** = Neuland je Militärgebäude (Knoten, Mittel der letzten 5 Messungen; vorher die halbe Fläche
    seines Radius) × Bauplätze je Knoten im Land ohne Besitzer, mindestens 0,1. Wasser und Gebirge zählen bei den Knoten mit,
    denn auch Neuland enthält sie.
  - **So viele Bauplätze gibt es** (seit 2026-12-28): Das Spiel geht Knoten für Knoten durch das Land und stellt in Gedanken
    überall ein Gebäude hin, wo eines stehen kann und keins der schon gedachten zu nah ist. Zwischen zwei kleinen oder
    mittleren Gebäuden liegt mindestens ein freier Knoten, zwischen zwei großen mindestens zwei. Ein großer Bauplatz trägt
    auch ein kleines Gebäude, er zählt also bei allen drei Größen. Bis dahin galt Knoten ÷ 7, auf großen Karten nur jeder
    vierte Knoten geprüft: Das ist die kleinste Zahl, die überhaupt möglich ist, nicht die wirkliche. Beispiel aus der Partie
    des Nutzers vom 27.12. (nach 58 Minuten): Die Bauhilfe zeigte 222 Symbole für Hütten, Häuser und Burgen, das Fenster nur
    26 kleine Bauplätze.
  - Die Zeilen heißen „Small plots“, „Medium plots“, „Large plots“ und „Mine plots“. Der Tooltip nennt beide Zahlen: wie viele gleichzeitig passen (`GetFreePlaces`) und auf wie vielen Knoten jetzt
    eines stehen kann (`GetPlaceNodes`, die Symbole der Bauhilfe).
  - **Knappheit** = Bauplätze, die gebraucht werden ÷ freie Bauplätze im eigenen Land, 0,1 bis 10. Gebraucht: alle Baustellen
    und alle Gebäude, die in den letzten 10 Minuten fertig wurden (bis 2026-12-30 ohne Wohnhäuser, Lager und Militärgebäude). Ein größeres Gebäude zählt auch bei den kleineren
    Größen mit, und ein größerer Bauplatz ist mindestens so knapp wie ein kleinerer (außer Mine).
  - Gezählt wird jede Minute (`countPlaces`).
  - Beispiel (Kartennummer 1, Spieler 1, Minute 100): Barracks kosten 6 Baumaterial × 0,7 = 4,2, dazu 2 Soldaten × 13,1 = 26,2,
    zusammen 30,4. Sie bringen 114 Knoten Neuland und damit 1,5 kleine Bauplätze. Normaler Preis 20,7, Knappheit 0,1 (126 frei), Wert
    2,1. Mittlere Bauplätze bringen sie nur 0,5: normaler Preis 57,3, Wert 5,7. (Zahlen von vor 2026-12-30.)
- **Siedler** (F-120, neu 2026-12-28, Nutzer: „vergleichbar mit Waren“), `Population::CalcBalance`:
  - **Bedarf** der nächsten 10 Minuten: offene Stellen, Stellen der Gebäude im Bau, Soldaten, für die Platz und Waffen da sind.
  - **Angebot:** Siedler ohne Arbeit und die neuen Siedler der nächsten 10 Minuten (je Behausung mit genug Nahrung Bewohner ×
    `growth`).
  - **Knappheit** = Bedarf ÷ Angebot. Beispiel: 6 offene Stellen und 2 auf Baustellen, 3 Siedler ohne Arbeit und 1 neuer:
    8 ÷ 4 = x2.0.
  - **Normaler Preis** = was seine Eltern verbrauchen, bis er da ist (Nahrung, Wasser und Wärme), und ein Bett. *Beispiel:* Aus 4
    Bewohnern werden in 10 Minuten 5. Jeder verbraucht in dieser Zeit für 1,2, zusammen 4,8.
  - Ohne Bevölkerung (`rttr:SetPopulation` fehlt) wie früher: Kosten eines Lagerhauses ÷ 100.
- **Wohnraum** (Bett, neu 2026-12-28): **Bedarf** = Siedler ohne Bett und die neuen Siedler der nächsten 10 Minuten.
  **Angebot** = freie Betten und Betten der Behausungen im Bau. **Normaler Preis** = Wert des billigsten Wohnhauses,
  das der Spieler bauen darf ÷ seine Betten.
- **Soldat** (F-120): Verbrauch der Eltern und die Waren der Rekrutierung. Soldaten brauchen kein Bett.

### Gemeinsame Rechnung

`civ::EconomyForecast` ist die Rechnung des Bauplaners (Prognose, Zuteilung, Diagnose, Werte je Gebäude), verlegt ins
Spiel und auf ganze Zahlen umgestellt. Der Bauplaner nutzt sie und gibt seine abgeschickten Baubefehle und seine
Auftragsliste dazu (`Extra`); die Gesamtverteilung gibt den geplanten Bedarf der KI dazu (Regel 3). Gemessen wird mit dem Spielzustand: Fertigstellung und Arbeiter seit (`nobUsual`,
Spielstand 30), abgerissene Gebäude der Bilanzlänge (`GamePlayer::GetGoneBuildings`).

**Zusammengelegte Gebäude** (`ComputeFlowsByPlace`, 2026-12-24): Für jede Baustelle und jedes Gebäude zählt nur, was an seinem
Platz möglich ist und gebraucht wird, zu gleichen Teilen. Beispiel: Eine Baustelle eines OreCollector am Kupfer bringt in der
Prognose CopperOre und kein TinOre. Vorher zählte jede das Mittel aller Gruppen, also auch Waren, die der Spieler nirgends
gewinnen kann.
**Junge Gebäude** (vor weniger als 10 Minuten fertig), die gerade angehalten sind, zählen wie andere angehaltene: mit dem, was
sie herstellen könnten, aber nicht mit dem, was sie brauchen. Dasselbe gilt für Baustellen zusammengelegter Gebäude, an deren
Platz nichts gebraucht wird.

### Offen

- Erstes Testspiel (Zufallskarte 512, 4 KI, „a lot“, 40 min): Land 1 432–1 646 statt 1 784–2 626, Gebäude 41–45 statt
  47–57. Holz: Lager 3, Herstellung 13 → Prognose 16 > 8 → Holzfäller angehalten, während die Gruppe Baumaterial im
  Bauplaner bei −80 steht: Die Aufträge der KI, die auf Material warten, sind keine Baustellen und fehlen in der
  Rechnung des Spiels. Vergleich über 3 h (Seed 5, `db898ba` gegen `607d399`): Land 2 382–3 861 statt 2 122–10 456,
  Gebäude 107–147 statt 72–256, Militärstärke wächst bei keinem Spieler (alt ab 2:00). Abhilfe: der geplante Bedarf
  der KI (Regel 3) und dem Überschuss nach der Warenzahl (Regel 4). Danach (`01c4ca7` gegen `607d399`, 3 h, Karte 512,
  4 KI): Seed 5 Land 8 460–11 401 statt 2 122–10 456, Gebäude 326–385 statt 72–256, Militärstärke wächst bei Spieler 3
  ab 2:30 (alt Spieler 1 ab 1:50, Spieler 3 ab 2:30); Seed 9 Land 7 639–12 312 statt 7 574–14 182, Gebäude 267–332
  statt 222–355, Militärstärke wächst bei Spieler 0 und 2 ab 2:50 (alt Spieler 3 ab 3:00). Etwa gleichauf mit dem alten
  Stand.

## Inputverteilung (Stand 2026-12-24, T60)

Idee des Nutzers (24.12.): „Das soll nicht nur für knappe Waren gelten, sondern für alle Waren. Die Inputwaren sollen sinnvoll
auf die Gebäude aufgeteilt werden.“ Die Gesamtverteilung bestimmt, **was** Gebäude herstellen. Die Inputverteilung bestimmt,
**woraus**: welches Gebäude wie viel von welcher Ware bekommt. Sie gilt im Zivilisationsmodus für alle Spieler und ersetzt dort die
alte Warenverteilung (Regler „Distribution of goods“). Im Originalmodus bleibt alles wie bisher.

Code: `civ/InputPlan.*` (die Rechnung, kennt nur Nummern), `civ/InputDistribution.*` (Spielregel: Lage des Spielers, Guthaben,
Lieferung), `ingameWindows/iwInputDistribution.*` (Fenster), Befehl `gc::SetInputShare`. Tests: `CivInputPlanSuite`,
`CivInputDistributionSuite`, `InputDistributionWindowSetsShares`. Nur ganze Zahlen, nur aus dem Spielzustand, im Spielstand
gespeichert (Version 48).

### Entscheidungen des Nutzers (24.12.)

- **F-175 „Baustellen“:** Baustellen bekommen ihr Material im selben Wettbewerb wie Werkstätten, ohne festen Vorrang. Beispiel: Ein
  Stamm kann erst ins Sägewerk gehen und als 2 Bretter zur Baustelle.
- **F-176 „Mehrere Waren je Arbeitsschritt“:** Die Kosten verteilten sich gleich auf alle. Seit 2026-12-30 verteilen sie sich nach
  dem Bedarf (Abschnitt „Warenwerte“).
- **F-177 „Handeinstellung“:** Der Spieler kann Anteile von Hand festlegen (Knopf A/M). Standard ist automatisch.

### Das Beispiel des Nutzers

Werte: Lin 0,5, Reed 0,4, SheepWool 0,7, Yarn 0,9, Leather 1,6, Kleidung 1,9. Die SpinningMill braucht je Schritt 1 Lin, 1 Reed oder
0,5 SheepWool, der Schneider 1 SheepWool oder 1 Leather. Die Frage ist immer: Was erspart 1 SheepWool dem Gebäude? Der SpinningMill 2
Reed (0,8), dem Schneider 1 Leather (1,6). Also bekommt der Schneider SheepWool, bis er voll ist, dann die SpinningMill. Beide schaffen
10 Schritte (Test `ExampleOfTheUser`):

| SheepWool | Schneider | SpinningMill | Verdrängungswert von SheepWool |
|---|---|---|---|
| 4 | 4 SheepWool, 6 Leather | 10 Reed | 1,6 |
| 10 | 10 SheepWool | 10 Reed | 1,6 |
| 14 | 10 SheepWool | 4 SheepWool, 2 Reed | 0,8 |
| 20 | 10 SheepWool | 5 SheepWool (5 bleiben übrig) | 0,7 |

### Begriffe

- **Abnehmer:** wer eine Ware verbraucht: jede Gruppe (`recipes`) oder jedes Produkt (`outputs`) eines Gebäudetyps, die Baustellen je
  Baukosten-Eintrag, und der übrige Bedarf (Forschung, Werkzeugplätze, geplanter Bedarf der KI) an Waren, die auch Eingang sind.
- **Restwert:** was 1 Stück wert ist, wenn es im Lager bleibt: das Kleinere aus normalem Preis und Preis jetzt.
- **Verdrängungswert:** was verloren geht, wenn 1 Stück woanders fehlt. Ist noch welche übrig, der Restwert. Sonst das Kleinste aus
  *Tausch* (ein Abnehmer nimmt eine andere Ware seines Platzes) und *Verzicht* (ein Abnehmer macht einen Schritt weniger).
- **Gebot:** so viel ist 1 Stück einer Ware einem Abnehmer wert. Gebote der letzten Rechnung bestimmen den Wert der
  Zwischenprodukte in der nächsten. So zählt die ganze Kette: Die Minen bieten für Meal so viel wie für Corn. Aus 2 Corn werden 3
  Meal, also geht Corn zuerst in die Kitchen (Test `TheWholeChainCounts`).

### Der Plan (alle 600 Spieltakte = 30 Sekunden, für die nächsten 10 Minuten)

1. **Angebot je Ware** = Lager + unterwegs ohne Ziel + Herstellung nach der Prognose, ohne angehaltene Gebäude. Was schon in den
   Gebäuden liegt, zählt nicht.
2. **Arbeitszeit je Gebäudetyp** = Schritte, die seine Gebäude in 10 Minuten schaffen, mit dem Tempo ihrer Werkzeuge. Es zählen nur
   Gebäude mit Straße und Arbeiter, die nicht angehalten sind. Eine niedrige Produktivität senkt sie nicht: Wer wegen fehlender
   Eingänge wenig arbeitet, bekäme sonst auch künftig wenig. Die Arbeitszeit wird behandelt wie eine Ware. Gebäude eines Typs, die
   Verschiedenes können (Mine auf Gold, Mine auf Kohle), sind getrennte Gruppen (`nobUsual::GetSourcesMask`).
3. **Wert der Produkte:** Endprodukte = normaler Preis × Bedarf ÷ Vorhandenes, zwischen 0,1 und 10; er sinkt mit jedem Stück. Beispiel:
   Bedarf 20 Beer. Das 10. Stück zählt doppelt, das 20. einfach, das 40. halb. Zwischenprodukte: die Gebote. Wissensmedien: ihr
   Warenwert. Stellt der Spieler den Wert einer Ware in der Gesamtverteilung von Hand ein, gilt dieser. Bestellte Stücke zählen
   zehnfach. Höhere Ausbeute durch Werkzeuge erhöht den Wert eines Schritts. Gebäude ohne Ware als Produkt (Eselzucht, Katapult,
   Werft beim Schiffbau): ein Schritt ist doppelt so viel wert wie seine Eingänge.
4. **Vergabe in Portionen:** Immer der Abnehmer mit dem größten Gewinn (Wert seiner Produkte minus Verdrängungswert seiner Eingänge)
   bekommt eine Portion, dreimal mit halbierter Portion. Danach geht Übriges ohne Preis an Abnehmer mit freier Arbeitszeit, und
   zuletzt werden Waren getauscht, solange das den Gesamtwert erhöht.
5. **Baustellen und übriger Bedarf** zählen dreifach dringend (`URGENCY`): Auch das letzte fehlende Stück ist noch das Dreifache des
   normalen Preises wert. Der geplante Bedarf der KI zählt einfach.
6. **Glättung:** neue Menge = (5 × alte + frisch gerechnete) ÷ 6. Ändert sich die Arbeitszeit des Typs, ändert sich die alte Menge im
   selben Verhältnis mit (Beispiel: Eine zweite Mine wird fertig, die alte Menge verdoppelt sich sofort).

Die Inputverteilung hält nie ein Gebäude an, das bleibt Sache der Gesamtverteilung.

### Die Lieferung (alle 200 Spieltakte = 10 Sekunden)

1. Jeder Anteil hat ein **Guthaben**. Es wächst mit der Planmenge (60-mal in 10 Minuten), höchstens auf die Menge einer Minute,
   mindestens auf 1 Stück. Jedes losgeschickte Stück kostet 1. Baustellen haben ihr ganzes Guthaben sofort.
2. **Aus den Lagern:** zuerst die Baustellen, dann das höchste Guthaben. Gebäude bestellen ihre Eingänge nicht mehr selbst.
3. **Fast leere Gebäude** (weniger als 2 Schritte Vorrat) bekommen bis zur Menge einer Minute im Voraus, ebenso Haushalte und Soldaten, bei
   denen sonst bald jemand stirbt (Abschnitt „Wohnhäuser“, Regel 8.8). Was der Plan übrig lässt, füllt
   die Plätze, die billigste Ware zuerst.
4. **Neue Ware an einer Fahne** geht nach denselben Guthaben direkt zum Abnehmer (`FindClient`), sonst ins Lager.
5. **Welches Gebäude des Typs:** fast leere vor anderen, darunter das mit der höchsten Ausbeute durch Werkzeuge, dann das leerste,
   dann das nächste. Beispiel: Bei knappem Iron kommt die Armory mit Hammer vor der ohne Hammer dran.
6. **Getrennte Straßennetze:** Jedes Lager versorgt nur Gebäude, die es erreichen kann (Häfen mit Schiffsverbindung gehören
   zusammen). Hat ein Netz keinen eingeplanten Abnehmer, bekommt der beste andere die Ware.
7. **Bis zum ersten Plan** (höchstens 30 Sekunden nach Spielstart) bestellen Gebäude selbst wie im Original.

### Was die Inputverteilung nicht verteilt

- Eingänge mit `surplusOnly` (Composter), Dünger, Zuchttiere, Setzlinge des Försters, das eigene Saatgut der Plantagen und die
  eingebauten Minen des Originalspiels: Sie bestellen selbst wie bisher (`isManagedInput`).
- Forschung, Werkzeugplätze und Rekrutierung nehmen ihre Waren weiter selbst aus dem Lager. Der Plan hält für sie Waren frei.
- Bibliotheken, Coins und Armor haben eigene Regeln.

### Das Fenster „Input distribution“

Es ersetzt im Zivilisationsmodus „Distribution of goods“. Links steht jede Ware mit mindestens zwei Abnehmern, rechts je Abnehmer der
Anteil in Prozent als Balken, die Stück in 10 Minuten und der Wert eines Stücks für ihn. Die Baustellen heißen „Construction sites“.
Verschiebt der Spieler einen Balken, gilt der Anteil von Hand (M). Der Knopf A/M schaltet zurück auf automatisch, der Knopf „Default“
alle Anteile. Ein Anteil von Hand ist der Teil des Angebots, den der Gebäudetyp bekommt. Kann er nicht so viel verbrauchen, geht der
Rest an die anderen. 0 % heißt: gar nichts, auch keine übrigen Waren. Suche, Filter und Gruppen: Abschnitt „Oberfläche“. Die
Reiter „Knowledge“ und „Tool materials“ gibt es seit T90 (2026-12-27) nicht mehr.

### Behobene Fehler

- **T62 „Lua-Werkstätten fallen aus der direkten Belieferung“:** Sobald ein Mensch einen Regler verschob, und bei jeder KI schon zu
  Spielbeginn, wurden alle Lua-Werkstätten aus der Liste der direkten Abnehmer gelöscht. Ein Fisch ging nie direkt zur Mine, sondern
  erst ins Lager. Die alten Regler wirken im Zivilisationsmodus jetzt nicht mehr (`GamePlayer::ChangeDistribution`,
  `AIPlayerJH::InitDistribution`).
- **Feste Reihenfolge statt Wert:** Ein Gebäude nahm von mehreren möglichen Waren immer die, die in `wares.lua` zuerst steht. SpinningMill,
  AdobeProducer und Charburner verbrauchten deshalb zuerst PapyrusPlant, obwohl nur die PapyrusPress daraus Schriftrollen macht (Test
  `TheScarceFiberGoesToThePress`).

### Tests und Ergebnisse

- **Speichern und Laden:** Eine Partie wurde bei Spielminute 75 gespeichert, geladen und dann 6 000 Spieltakte (5 Minuten) neben
  dem Original weitergespielt. Zufallszahlen, Lagerbestände und Guthaben aller 4 Spieler waren an allen 31 Vergleichspunkten
  gleich. Zwei Läufe derselben Partie über 3 Stunden trafen dieselben 1 285 Entscheidungen.
- **Originalmodus** (ohne Zivilisation): Dieselbe Partie mit 2 KI (128 × 128, 150 000 Spieltakte) endet mit der alten und der neuen
  Version gleich (Land, Gebäude und Militärstärke beider Spieler).
- **Rechenzeit** (Release-Version, 4 KI, Spielstunde 3): Der Plan kostet im Mittel 1,5 ms je Rechnung zusätzlich, die ganze Rechnung
  höchstens 15 ms, eine Lieferung im Mittel 1,2 ms, höchstens 7 ms. Ein Verteilen auf mehrere Spieltakte ist nicht nötig.
- **Testpartien** (512 × 512, 4 KI, 3 Stunden, 8 Karten, also 32 Computerspieler je Spalte; Mittel je Spieler):

| | vorher (`289b49d`) | nur Warenwerte W1 bis W4 | Warenwerte und Inputverteilung |
|---|---|---|---|
| Land | 10 456 | 10 364 | 9 692 |
| Gebäude | 176 | 183 | 164 |
| Militärstärke | 158 | 150 | 156 |
| Technologien | 30,0 | 30,8 | 29,3 |
| Spieler, die unter 5 000 Land bleiben | 2 | 2 | 4 |
| Land der übrigen Spieler | 11 010 ± 520 | 10 930 ± 560 | 10 730 ± 440 |

  Die KI wächst also **nicht schneller**. Ohne die stecken gebliebenen Spieler liegen die drei Spalten innerhalb der Schwankung. Die
  meisten stecken gebliebenen finden keinen Bauplatz für ein Militärgebäude an ihrer Grenze („blockiert: kein Bauplatz an der
  Grenze“), auch schon vorher. Ob die Inputverteilung das häufiger macht (4 statt 2 von 32), lässt sich mit so wenigen Fällen nicht
  sagen. Gestiegen ist die Auslastung einzelner Verarbeiter: Copperworks 52 → 59 %, WoodWorkshop 70 → 74 %, Sawmill 80 → 92 %.
  Gesunken ist sie bei SpinningMill (88 → 79 %), Brewery (77 → 70 %) und BronzeArmory (56 → 49 %).
- **Simulation** (30 zufällige Wirtschaften mit den echten Rezepten): Dort war der Vorteil deutlich (gedeckter Bedarf in 25
  Wirtschaften besser, in 4 schlechter als vorher). Im Spiel baut die KI ständig um und hat weite Wege, das fehlt der Simulation.

### Offen

- Der Bauplaner der KI fragt den Plan noch nicht, ob die Eingänge für ein neues Gebäude reichen und was sie kosten. Das wäre genauer
  als sein heutiger Eingangspreis.
- Welches Gebäude ein **Werkzeug** bekommt, bestimmt weiter die alte Regel. Dieselbe Rechnung passt später auch dafür.
## Oberfläche (Stand 2026-12-25)

Wunsch des Nutzers (2026-12-25): „Was mir aktuell am meisten fehlt, um Spielspaß zu haben, ist die Übersichtlichkeit.“ Er wollte im
Spiel sehen, welches Gebäude welche Ware braucht, eine Gebäudebeschreibung mit den reinen Infos (Baukosten, Eingänge, Produkte,
Werkzeugplätze, Arbeitsdauer), übersichtliche Fenster für Bestand, Gesamtverteilung und Inputverteilung mit Suche und Filtern und eine
Warenleiste am oberen Rand mit einstellbarem Filter. Das Aussehen war freigestellt. Alles gilt nur im Zivilisationsmodus. Ohne ihn
öffnen sich die Fenster des Originalspiels.

Nach der ersten Partie damit (2026-12-25): „Ich mag den Stil sehr“, aber die Fenster nahmen zu viel Platz ein, um sie beim Spielen offen
zu lassen, und das Baumenü ließ sich nicht mehr auf einen Blick erfassen. Daraus die **Grundregel für jedes Fenster:** alles auf
einmal zeigen, oder so viel wie möglich. Einzelheiten kommen beim Darüberfahren mit der Maus oder beim Klick.

### Breite und schmale Fassung

Stock, Ware distribution, Input distribution, Buildings, Wares and buildings, Research, Population und die Fenster der Lager gibt es
in zwei Fassungen. Ein Knopf rechts in der Titelleiste wechselt. Er zeigt die Form, die das Fenster danach hat.

- **Schmal** (Standard): 206 bis 276 Pixel breit, so hoch wie der Bildschirm unter der Warenleiste. Beim ersten Öffnen stellt sich das
  Fenster an den linken Rand, das nächste daneben (`iwFlat::MoveToFreeSlot`). Danach bleibt jedes, wo der Spieler es hinzieht. Es lässt
  sich nur seitlich schieben und nie über die Warenleiste. Lagerfenster stehen neben ihrem Gebäude und sind nur so hoch wie nötig.
- **Breit:** alle Spalten nebeneinander, so hoch, dass alles auf einmal zu sehen ist, höchstens bis zur Warenleiste.
- Die Einstellungen merken sich je Fenster die Fassung (`PersistentWindowSettings::isNarrow`) und die Position. Alle Lager teilen sich
  einen Eintrag (`CGI_WAREHOUSE`).
- **Tooltips ohne Klick:** Das Spiel schickt Mausbewegungen nur an das aktive Fenster, beim Spielen also an die Karte. Offene Fenster
  fragen den Mauszeiger deshalb selbst ab (`iwFlat::HoverWhileInactive`).

Technik: Der Konstruktor legt die Steuerelemente an, `Layout(size)` ordnet sie für die aktuelle Fassung an und wird bei jedem Wechsel
der Fassung, der Bildschirmgröße und der Warenleiste wieder aufgerufen. `GetWideHeight` sagt, wie hoch die breite Fassung sein muss.
Ein neues Fenster braucht dafür den Konstruktor mit `FlatWidths`, `Layout` und am Ende des Konstruktors `StartLayout()`.
Innerhalb einer Lambda-Funktion muss es `this->GetCtrl<…>(id)` heißen, nicht nur `GetCtrl<…>(id)`: Sonst bricht Visual Studio mit C2668
(„mehrdeutiger Aufruf“) ab, weil es sich nicht zwischen der const- und der nicht-const-Fassung entscheidet. gcc und clang melden das nicht.

| Fenster | Was die schmale Fassung anders macht |
|---|---|
| Stock | eine Spalte, die Kategorien als Bilder |
| Ware distribution | Spalten Ware, Bestand, Needed und ein Zeichen für die Produktion (Dreieck: läuft, zwei Striche: Überschuss, Quadrat: vom Spieler angehalten, blau: vom Spieler festgelegt). Klick auf eine Ware: unten Free, Worth, Bedarf automatisch oder von Hand, Bestellung und Produktion. Zieht man das Fenster breiter, kommen Shortage, Free und Worth als Spalten dazu. |
| Input distribution | alle Waren mit ihren Abnehmern in einer Liste. Wer nichts bekommt, ist ausgeblendet, „+3“ hinter der Ware sagt, wie viele das sind; ein Klick auf die Ware zeigt sie. |
| Buildings | der Pfeil am Zeilenende springt zum Gebäude |
| Wares and buildings | die Liste oben, die Seite darunter |
| Research | Liste statt Baum |
| Lager | die Einstellungen als Knöpfe mit einem Buchstaben: C = Collect, S = Send out, N = No entry |

### Größe, Suche und Spielerauswahl (Stand 2026-12-28)

- **Größe ziehen** (Nutzer: „Wie bei Windows“): Jedes Fenster dieses Stils lässt sich an seinen Rändern und unteren Ecken größer und
  kleiner ziehen, oben an den obersten 4 Pixeln der Titelleiste. Der Mauszeiger wird dort zum Doppelpfeil. Reicht die Breite für alle
  Spalten, wechselt das Fenster von selbst in die breite Fassung, darunter in die schmale. Auch dazwischen nutzt es den Platz: Die
  schmale Warenverteilung zeigt breiter gezogen erst „Free“, dann „Worth“. Die Größe steht je Fassung in den Einstellungen
  (`narrowSize`, `wideSize`). Was der Spieler nicht gezogen hat, bestimmt weiter das Fenster: Wer nur die Breite zieht, behält die Höhe
  des Bildschirms. Ein Doppelklick auf den Rand setzt die Größe zurück. Fenster einzelner Gebäude merken sich keine.
  Technik: `IngameWindow::IsResizable`, `GetEdgesAt`, `ResizeByUser`; `iwFlat::CalcContentSize`. `Layout(size)` muss die Größe benutzen,
  die es bekommt, nicht die Konstanten des Fensters.
- **Suche ohne Klick:** Öffnet der Spieler ein Fenster, hat sein Suchfeld den Fokus (`iwFlat::OnOpen`). Solange es ihn hat, tippt man in
  die Suche, und die Tasten des Spiels (G, W, Leertaste ...) wirken nicht. Eingabe, ein Klick auf die Karte oder in ein anderes Fenster
  gibt sie wieder frei. Fenster, die beim Start einer Partie von selbst erscheinen, nehmen den Fokus nicht.
- **Ein Spieler für alle Fenster:** Mit Cheats wählt der Spieler in einem beliebigen Fenster, wessen Zahlen er sieht. Alle Fenster und
  die Warenleiste zeigen dann diesen Spieler (`GameWorldViewer::GetShownPlayer`), die Leiste hat unten einen Strich in seiner Farbe.
  Einstellen lässt sich nur das Eigene.

### Dieselben Zahlen überall, und die Selbstprüfung (Stand 2026-12-28)

Alle Fenster und die Warenleiste holen Bestand, freie Stück, Bedarf, Verbrauch und Herstellung einer Ware oder Gruppe von einer Stelle
(`WareGuide::CalcValues`, `CalcGroupValues`) und beschreiben sie im Tooltip mit demselben Text (`DescribeNumbers`). „In stock“ ist alles,
was dem Spieler gehört, in Klammern steht, wie viel davon in den Lagern liegt.

`WareGuide::FindContradictions` prüft, ob sich Zahlen widersprechen, die der Spieler sieht. Die Regeln sind so einfach, wie ein Spieler
sie anwenden würde: Eine Gruppe wird nicht mehr gebraucht als ihre gesuchteste Ware; einer Gruppe fehlt nicht mehr als ihrer
knappsten Ware; zwischen Bauplätzen und bebaubaren Knoten passt das Verhältnis; Bewohner aller Häuser sind zusammen alle Siedler. Jedes Testspiel mit
`extras/ai-battle` prüft damit jede Minute alle Spieler und meldet „WIDERSPRUCH“. Mit den Regeln von vorher hätte es die drei Fehler vom
27.12. (70 Fibers, Arrows x10, Bauplätze) gemeldet.

Seit 2026-12-29 steht am Ende jedes Testspiels zusätzlich die Tabelle „Leerlauf“ (`IdleCheck` in `extras/ai-battle/HeadlessGame.*`): je
Gebäudeart, wie viel Prozent der Soll-Arbeitszeit auf Eingänge gewartet wurde, welche fehlten und wie viele Gebäude nie etwas
hergestellt haben, dazu der Anteil der Bewohner ohne Lager in Reichweite. Sie zeigt Regeln, die richtig gerechnet sind und im Spiel
keinen Sinn ergeben. *Beispiel:* „AdobeProducer: 48 % gewartet, Fibers fehlten 116 Minuten“.

#### Sinnprüfung

Seit 2026-12-31 (Nutzer: „Du hast sogar in deinen Antworten die Zahl der Toten gemeldet, aber warum diese Tot sind hast du nie
hinterfragt.“) sucht `SenseCheck` (`extras/ai-battle/SenseCheck.*`) in jedem Testspiel nach Zuständen, die keinen Sinn ergeben. Alle 30
Minuten steht je Spieler eine Zeile `SINN` mit Siedlern, Arbeitslosen, Betten, Soldaten, Erfüllung und Vorrat je Bedürfnis und Toten.
Am Anfang stehen Klima, Höhen und Bauplätze der Karte, am Ende Zeilen `AUFFÄLLIG`. **Jede davon muss erklärt oder behoben werden**
(`grep -a "SINN\|AUFF"`). Gemeldet wird:

- Leute sind unter 50 % versorgt oder sterben, obwohl die Lager für 10 Minuten genug haben.
- Ein Bedürfnis ist unter 75 % erfüllt, und mindestens die Hälfte der Gebäude dafür steht still.
- Eine Baustelle hat nach 5 Minuten keinen Weg zu einem Lager, oder sie wartet auf Leute, obwohl Siedler frei sind (mit Grund).
- Ein Gebäude steht, obwohl alle Eingänge da sind und sein Produkt mindestens x2 gebraucht wird.
- 60 Minuten am Stück kommt kein neuer Soldat dazu.
- Ab 10 Toten je Bedürfnis: die drei Gebäude, in denen es am meisten fehlte, mit Weg zum Ufer und zum Lager. Der Durchschnitt des
  Reichs verdeckt einzelne Orte ohne Versorgung.
- Mehr als ein Fünftel der Fisheries hat weniger als 3 Fischgründe für sich (jeder Fischgrund geteilt durch die, die ihn erreichen).

**Offen: Bremse des Wachstums (F-292).** Arbeitslose und fehlende Betten bremsen das Wachstum zusammen um höchstens 36 % (je 20 %, F-265).
Solange die Nahrung reicht, wächst die Bevölkerung deshalb weiter, bis die Nahrung nicht mehr reicht. Gemessen wurde heute gegen einen
Versuch, in dem 50 % Arbeitslose oder 20 % Siedler ohne Bett das Wachstum ganz anhalten (`population.lua`: `unemployed = { [5] = 1,
[50] = 0 }`, `homeless = { [0] = 1, [20] = 0 }`), Mittel je KI nach 3 Stunden:

| | Karte 5, 8 KI, heute | Versuch | Karte 3, 4 KI, heute | Versuch |
|---|---|---|---|---|
| Siedler | 906 | 649 | 1 260 | 821 |
| davon arbeiten | 469 | 460 | 673 | 673 |
| ohne Arbeit | 436 | 188 | 587 | 148 |
| Land | 7 960 | 8 088 | 13 275 | 12 651 |
| Tote aller KI | 277 | 39 | 117 | 75 |

Der Versuch ist nicht im Spiel, der Nutzer entscheidet.

Eine aufgezeichnete Partie lässt sich mit geänderten Regeln weiterspielen und speichern, um sie im Spiel anzusehen:
`ai-battle --play-replay <Datei> --ignore-checksums --save <Datei>`.

### Aufbau des Codes

- `civ/WareGuide.*`: die Daten zum Nachschlagen. Je Gebäude Baukosten, Gruppen aus Eingängen und Produkten, Werkzeugplätze mit allen
  Werkzeugen, Dauer eines Arbeitsschritts; je Ware, wer sie herstellt und wer sie braucht; die Kategorien der Waren; der Text, in dem
  die Suche sucht; `FindNeeds` (was dem Spieler fehlt). Alles wird aus den Spieldaten gelesen, nichts ist von Hand eingetragen: Eine
  neue Ware in Lua erscheint von selbst überall. `getWareGuide(world)` legt es einmal je Partie an.
- `controls/flatStyle.*`: Farben und Zeichenfunktionen (einfarbige Flächen statt der Steintexturen).
- `controls/ctrlRowList.*`: Liste, deren Zeilen das Fenster selbst zeichnet, mit Bildlaufleiste und Mausrad.
  `controls/ctrlSearch.*`: Suchfeld. `controls/ctrlFlatButton.*`: Knopf.
- `ingameWindows/iwFlat.*`: Grundlage aller neuen Fenster, dazu die breite und die schmale Fassung.
- Tests: `CivWindowsSuite` (`testCivWindows.cpp`), dazu `DistributionWindowsOfBothModes` und `InputDistributionWindowSetsShares`
  (`testWindows.cpp`). Sie öffnen und zeichnen mit den Daten des Spiels jede Seite des Nachschlagefensters und jedes Gebäudefenster.

### Fenster und Tasten

| Fenster | Öffnen | Inhalt |
|---|---|---|
| **Wares and buildings** (`iwGuide`) | Taste G, Hauptmenü, „Details“ in jedem Gebäudefenster, Klick auf eine Ware in jedem neuen Fenster | Links alle Gebäude, alle Waren oder alle Warengruppen („Tags“) mit Suche, rechts die Seite. Warengruppe (seit 2026-12-28): alle ihre Waren mit Bestand und Bedarf und wer eine davon nimmt. Gebäude: Baukosten, Eingänge → Produkte je Arbeitsschritt, Werkzeugplätze mit Bonus, Arbeitsdauer in Sekunden, welche Waren zu einer Gruppe wie „Basic Building Material“ gehören. Ware: wer sie herstellt, wer sie braucht. Jeder Name ist ein Link, „Back“ führt zurück. |
| **Research** (`iwResearch`) | Hauptmenü | Oben die Wissenspunkte (frei/gesamt) und die laufende Forschung mit Balken und dem, worauf sie wartet. Breit der ganze Technologiebaum: jede Technologie rechts von ihren Voraussetzungen, mit Linien verbunden, die Farbe zeigt den Zustand. Schmal eine Liste: Available, Points missing, Locked, Researched; der Pfeil am Zeilenende erforscht sofort. Zeitalter, Beschreibung, Voraussetzungen und Kosten stehen im Tooltip und unten bei der gewählten Technologie (F-68 „Spalten und Breite“). Die Suche findet auch, was eine Technologie freischaltet. |
| **Warenleiste** (`ctrlWareBar`, Auswahl `iwWareBarFilter`) | immer am oberen Rand, Taste W blendet sie aus und ein | Je Ware Symbol, Name, Bestand, rot die fehlenden Stück. Strich: rot = es fehlt viel, gelb = ausgeglichen, grün = genug. |
| **Stock** (`iwStock`) | Taste I, Hauptmenü | Bestand aller Waren und Leute, nach Kategorien, Suche, „Hide empty“, „Most first“. |
| **Ware distribution** (`iwWareDistribution`) | Hauptmenü | Gesamtverteilung. Filter: Available (Standard: vorhanden oder herstellbar), All, Needed, Surplus, Set by me, Not made. Sortieren durch Klick auf die Spalte. Spalte „Shortage“: Preis × fehlende Menge (Abschnitt „Was am meisten fehlt“). |
| **Input distribution** (`iwInputDistribution`) | Hauptmenü | Filter: In use (Standard), All, Set by me. Die Suche trifft auch die Abnehmer. |
| **Buildings** (`iwBuildingList`) | Hauptmenü | Zahl, Baustellen und Produktivität je Gebäudeart, „Go to“ springt der Reihe nach zu jedem. Ersetzt zwei Fenster, die höher als der Bildschirm waren. |
| **Gebäude** (`iwWorkplace`) | Klick auf das Gebäude | Arbeiter, Produktivität, Tempo, Ertrag, Eingänge mit Bestand, was es gerade herstellt, Werkzeuge mit Haltbarkeit. Eingänge, die das aktuelle Produkt nicht braucht, sind abgedunkelt. Der Tempel behält `iwTempleBuilding`. |
| **Baustelle** (`iwConstruction`) | Klick auf die Baustelle | Je Baustoff geliefert/nötig, was unterwegs ist und was fehlt. |
| **Lager, Hauptquartier, Hafen** (`iwWarehouse`) | Klick auf das Gebäude | Alle Waren mit Zahl und den Knöpfen Collect, Send out, No entry, dazu Reserve der Soldaten und Expeditionen. „All“ stellt alles ein, was gerade in der Liste steht. |
| **Baumenü** (`ctrlBuildMenu` in `iwAction`) | Klick auf einen Bauplatz | Alle Gebäude auf einen Blick, in vier Spalten nach dem Alphabet, mit Bild, Name und Anzahl. Kosten, Eingänge, Produkte und Werkzeuge im Tooltip. Suche nach Gebäude oder Ware und die Filter All, Needed (stellt etwas her, das fehlt), Small, Medium, Large heben hervor, was passt, und dunkeln den Rest ab. Jedes Gebäude bleibt an seinem Platz, damit der Spieler es beim nächsten Mal sofort findet. |

### Regeln der Warenleiste

- **Filter:** Most needed (Standard), Surplus, My selection, Most in stock, All wares und die neun Kategorien. Filter, Sortierung,
  Auswahl und Sichtbarkeit stehen in den Einstellungen des Spielers (`Settings::wareBar`) und gelten für alle Partien.
- **Sortierung:** Automatic (die Reihenfolge des Filters), Name, Stock, Free, Worth, Needed, Shortage. Das Dreieck rechts am Knopf dreht die
  Reihenfolge um. Zahlen fangen mit der höchsten an, Free mit dem, was am meisten fehlt.
- **Größe der Zellen:** Je mehr Waren, desto kleiner, damit möglichst viele auf einmal zu sehen sind: erst groß, dann zwei Reihen mit
  Namen, zuletzt zwei Reihen nur mit Symbol und Bestand (rot: davon fehlt etwas). Bei 1900 Pixeln Breite sind das 64 Waren.
- **Most needed:** zuerst, worauf gerade jemand wartet, danach nach Bedarf ÷ Angebot der nächsten 10 Minuten (dieselbe Prognose wie die
  Gesamtverteilung). Waren, die ein Abnehmer gleich gern nimmt, sind **ein** Eintrag. Beispiel: Eine Baustelle nimmt jedes Basic
  Building Material. Dann steht dort „Basic Building Material“ und nicht PineLog, Boards und Adobe einzeln.
- **My selection:** Waren, die der Spieler auf ihrer Seite im Nachschlagefenster mit „Pin to bar“ angeheftet hat.
- Passt auch das nicht hinein: Mausrad oder die Pfeile. Klick auf eine Ware: ihre Seite im Nachschlagefenster.

### Was am meisten fehlt: „Shortage“ (Stand 2026-12-31)

Nutzer: „Gibts ne Übersicht im UI wo ich den Preis mit der fehlenden Menge multipliziert sehe, damit ich weiß, was am meisten für die
Wirtschaft bringt?“

**Shortage = fehlende Stück der nächsten 10 Minuten × Preis eines Stücks jetzt** (`WareNumbers::GetShortage`). Fehlende Stück = Bedarf −
Angebot, dieselben Zahlen wie bei „Needed“ (`WareGuide::FindMissing`). „-“ heißt: Es fehlt nichts. *Beispiel:* In 10 Minuten werden
30 Boards gebraucht, 10 sind da oder kommen. 20 fehlen, eins ist 2,5 wert: Shortage 50.

- **Fenster „Ware distribution“:** Spalte „Shortage“, ein Klick auf die Überschrift sortiert, das Größte zuerst. In der schmalen Fassung
  erscheint sie, sobald man das Fenster 40 Pixel breiter zieht. Auch Siedler, Wohnraum, Soldaten und Bauplätze haben sie.
- **Warenleiste:** Sortierung „Shortage“. Die Zellen zeigen dann diese Zahl statt der fehlenden Stück.
- **Tooltip jeder Ware und Seite im Fenster „Wares and buildings“:** die Rechnung, z. B. „Missing in the next 10 min: 20 x 2.5 = 50.0
  worth“.
- **Gruppen („Tags“):** eine Zeile mit der Lücke der Gruppe und dem Preis der billigsten Ware, die der Spieler gezielt herstellen kann
  (`GetGroupWorth`). Das ist seitdem auch „Worth“ der Gruppe (vorher der Preis der wertvollsten). Ohne „Tags“ steht dieselbe Lücke bei
  jeder Ware, die sie schließen könnte: Fehlen 20 Fibers, steht bei Reed 20 × Preis von Reed und bei Hemp 20 × Preis von Hemp.
- **Wissensmedien:** so viele Stück, wie der laufenden Forschung Punkte fehlen, die nicht schon kommen.
- **Grenze:** Die Zahl zeigt die teuerste Lücke, nicht den Gewinn eines neuen Gebäudes. Was die Eingänge kosten, zieht sie nicht ab.
  Fehlt Boards, weil PineLog fehlt, stehen beide oben.

### Umkreis vor dem Bauen (T91, Nutzer 2026-12-26, umgesetzt 2026-12-27)

Das Baumenü zeigt hinter dem Namen, was das Gebäude an genau diesem Bauplatz vorfände: **rot**, wenn der Platz nicht taugt, **gelb**,
wenn der Platz taugt, aber das Saatgut fehlt. Der Tooltip nennt die Einzelheiten (`civ::PlaceSurvey`). Es ist nur eine Anzeige und wird
einmal beim Öffnen gerechnet. Das Menü ist dafür bis zu 960 Pixel breit (vorher 652), auf kleineren Bildschirmen so breit wie der Bildschirm.
Gezählt wird, was ein Arbeiter von der Fahne aus in höchstens 20 Schritten erreicht. Erze stehen auch ohne Geologen da.

| Gebäude | In der Zeile | Im Tooltip |
|---|---|---|
| Charburner | „4 piles“ | Meiler, die gleichzeitig Platz haben (`countPilePlaces`, dieselbe Rechnung wie bei der KI) |
| Farmen | „23 fields“ | freie Knoten, auf denen eine seiner Pflanzen wächst; je Pflanze das Wachstum, z. B. „Corn 80%“, „Rye 55%, no seeds“ |
| Forester | „40 fields“ | freie Plätze für Bäume |
| Hunter | „5 animals“ | je Tierart die Zahl |
| Höfe mit `capture` | „3 wild“ | wie viele Tiere er zum Anfangen braucht, je Art die Zahl, Zuchttiere im Lager |
| Woodcutter, Quarry, Fishery, Well | „34 trees“, „20 stones“, „60 fish“, „14 water“ | je Baumart die Zahl, junge Bäume, erschöpfte Fischgründe |
| Sammler | „34 wares“ | je Vorkommen die Menge |
| Mine | „34 ore“ | je Erz die Menge |

*Anlass:* Ein Charburner ohne Platz für einen Meiler meldet gleich nach dem Bau „No space for a charcoal pile in range“, und das
Addon „Gebäude ohne Rohstoffe abreißen“ reißt ihn dann sofort ab. Test: `PlaceSurveyCountsWhatIsInReach`.

### Verbrauch und Herstellung je Gebäude (T75, Nutzer 2026-12-26, umgesetzt 2026-12-27)

Das Gebäudefenster hat den Abschnitt „Last 10 min“. *Beispiel Pottery:* „Used: Clay 4, Firewood 4, Reed 2“, „Made: Clay Mold 3,
Clay Tablet 1“. Steht das Gebäude kürzer, steht dort z. B. „Last 4 min“. Gezählt wird je Ware und Spielminute in `WorkTimeMeasure`
(`WareFlow`):
- *Used:* Eingänge und Dünger beim Verbrauch, Futter und Treibstoff beim Einlagern, Werkzeuge und Transportmittel, wenn sie
  verschlissen sind.
- *Made:* was an die Fahne kommt, auch zurückgegebene Eimer.
- *Residents used:* was die Bewohner des Gebäudes für ihre Bedürfnisse geholt haben (nur, wenn es etwas gibt).

### Waren nach Tag zusammenfassen (T92, F-247, Nutzer 2026-12-26, umgesetzt 2026-12-27)

Knopf „Tags“ (im breiten Stock „Group by tag“) in Warenleiste, Ware distribution, Input distribution und Stock, je Fenster in den Einstellungen
gemerkt (`Settings::groupWares`). Eingeschaltet steht eine Zeile je Warengruppe statt der einzelnen Waren. *Beispiel:* „Fibers 7“ statt
Reed 3, Thatch 4, Hemp 0, Lin 0. Ein Klick auf die Zeile zeigt ihre Waren darunter, der Tooltip nennt sie mit ihrem Bestand.
- **Gruppen** (`WareGuide::GetGroups`): nur, was ein Eingang, eine Baustelle, ein Werkzeugplatz, die Rekrutierung, ein Haushalt oder
  eine Technologie genau so verlangt, mit mindestens zwei Waren. Eine Ware kann in mehreren stehen: Reed bei Fibers und bei Basic Roof
  Material. Waren ohne Gruppe bleiben einzeln.
- **Needed der Gruppe:** Bedarf ÷ Angebot aller ihrer Waren zusammen. Verlangt gerade niemand die Gruppe, gilt der Wert der Ware, die am
  wenigsten fehlt: Bei 20 CopperAxe im Lager fehlt Axe niemandem, auch wenn es keine IronAxe gibt.
- „Most needed“ in der Warenleiste zeigt schon immer Gruppen.

Test: `WaresGroupedByTag`.

### Werte der Werkzeuge (T93, Nutzer 2026-12-26, umgesetzt 2026-12-27)

Die Seite eines Werkzeugs im Fenster „Wares and buildings“ hat den Abschnitt „Tools of this kind“: Material,
Tempo, Ertrag (auch je Produkt), Änderung der Eingänge und Haltbarkeit in Arbeitsschritten, darunter alle Werkzeuge, die in dieselben
Plätze passen. Zuerst steht das mit dem höchsten Tempo × Ertrag, bei Gleichstand das haltbarere. *Beispiel:* „Iron Saw: Iron, +30% speed,
+0.3 output, lasts 200 work steps“. Auf der Seite des Gebäudes stehen dieselben Werte hinter jedem Werkzeug.

### Zwei Fehler, die dabei behoben wurden

- **Absturz der Gebäudebeschreibung:** Kein Gebäude aus Lua hat einen Beschreibungstext. Das Hilfefenster schrumpfte auf seinen leeren
  Text und war schmaler als die beiden Ecken seiner Titelleiste. Die Breite dazwischen war negativ, als Zahl ohne Vorzeichen über
  4 Milliarden Pixel, und das Spiel blieb beim Zeichnen stehen. Auf Deutsch zeigte dasselbe Fenster stattdessen den Kopf der
  Übersetzungsdatei. Jetzt hat jedes Fenster eine Mindestgröße (`IngameWindow::GetMinSize`), und der Knopf öffnet das
  Nachschlagefenster (`showBuildingHelp`).
- **Unsichtbare Gebäude:** Gebäude aus Lua, die wie die der Leder- oder Weinerweiterung aussehen (z. B. AdobeProducer, Brickworks),
  waren ohne diese Erweiterungen auf der Karte und im Baumenü unsichtbar. Der Zivilisationsmodus lädt ihre Bilder jetzt immer
  (`GameLoader::loadTextures`).

## Pause (Stand 2026-12-25, T74)

Wunsch des Nutzers (2026-12-25): „Ich will während Pause (P) auch alle Aktionen machen können. Aktuell ist bei Pause alles blockiert.
Der Screen soll bei Pause nicht dunkler werden.“ Vorher verwarf das Spiel in der Pause jeden Befehl ohne Meldung. Gilt für alle Spiele,
nicht nur im Zivilisationsmodus.

**Regeln:**

1. **Der Bildschirm bleibt hell.** Dass Pause ist, steht oben in der Mitte in einem kleinen Kasten: „Paused“.
2. **Ein Mensch im Spiel (allein gegen die KI):** Jeder Befehl wirkt sofort. *Beispiel:* P drücken, Woodcutter setzen, Straße ziehen:
   Baustelle und Straße stehen gleich da. Nur was Zeit braucht, wartet auf das Ende der Pause: Träger und Bauarbeiter laufen dann los.
3. **Mehrere Menschen im Spiel** (F-216, Nutzer: „Sammeln“): Alle Rechner müssen einen Befehl im selben Spielschritt ausführen. Die
   Befehle werden deshalb gemerkt und wirken in ihrer Reihenfolge, sobald das Spiel weiterläuft. Unter „Paused“ steht dann „Your
   commands take effect when the game continues“.
4. **Zuerst die älteren Befehle.** Zwischen Klick und Wirkung vergehen im laufenden Spiel drei bis vier Netzwerkschritte. Was der
   Spieler kurz vor der Pause befohlen hat, wird deshalb am Anfang der Pause ausgeführt. *Beispiel:* Regler auf 1, P, Regler auf 4: Er
   steht danach auf 4. Ohne die Regel käme die 1 nach der Pause noch an.
5. **Speichern in der Pause** enthält alles, was in der Pause befohlen wurde (bei Regel 2).
6. **Die KI wartet**, sie plant und befiehlt erst wieder nach der Pause.
7. Ein besiegter Spieler gibt weiter keine Befehle, ein Replay nimmt keine an.

**Grenze:** Zahlen, die aus dem Spielverlauf gerechnet werden (Needed, Prognose, die Anteile der Inputverteilung), ändern sich erst nach
der Pause, weil dafür Spielzeit vergehen muss. Eingestellte Werte stehen sofort in den Fenstern.

**Technik:**

- `GameClient::AddGC` nimmt Befehle auch in der Pause an. `GameClient::ExecuteCommandsInPause` läuft in der Pause in jedem Bild: Es nimmt
  die wartenden Befehle aus der Warteschlange des Netzwerks (`NWFInfo::takePlayerCmds`, die leeren Pakete bleiben stehen, damit die
  Netzwerkschritte weiter aufgehen), hängt die neuen an und führt sie aus. `AreCommandsExecutedInPause` sagt, ob Regel 2 oder 3 gilt.
- `Game::ExecuteCommandsInPause` vernichtet danach die Objekte, die sonst am Ende des Spielschritts vernichtet würden (z. B. den
  Bauarbeiter, der noch im Lager bereitsteht, wenn seine Baustelle abgerissen wird). Vorgemerkte Objekte lassen sich nicht speichern.
- **Aufzeichnung (Replay):** Befehle der Pause haben eine eigene Art (`Replay::CommandType::GameInPause`, Version 2 der Replay-Daten),
  damit das Abspielen sie genauso ausführt. Ihre Prüfsumme gilt direkt vor ihnen, die des nächsten Netzwerkschritts nach ihnen.
  Ältere Replays lassen sich weiter abspielen, das Format der Spielstände ist unverändert.
- Tests: `PauseSuite` (`testPause.cpp`). Sie spielen eine echte Partie mit Server und Client: bauen, abreißen, Regler, speichern, laden,
  Replay ohne Abweichung.

## Lagerkapazität (Stand 2026-11-14)

Entscheidungen des Nutzers (2026-11-14). Nur im Zivilisationsmodus; Einstellungen in
`data/RTTR/gamedata/civ/storage.lua`. Tests: `CivStorageSuite`.

- **Kapazität:** `rttr:SetWarehouseCapacity{ Headquarters = 500, HarborBuilding = 300, Storehouse = 200 }` (seit C1,
  2026-11-25: `warehouse = { capacity = N }` in `rttr:SetBuilding`, workshops.lua).
  - Gezählt werden nur Waren, keine Personen (`nobBaseWarehouse::GetLoad`).
  - Waren auf dem Weg zum Lager zählen schon mit.
  - Lager ohne Eintrag fassen beliebig viel.
- **Volles Lager:** Es nimmt keine Waren mehr an (`nobBaseWarehouse::CanStoreWare`, geprüft in den
  Lagersuchbedingungen `FW::AcceptsWare`, `FW::CollectsWare`).
- **Ausnahme:** Was im Lager selbst entsteht (Startvorrat, Werkzeuge zurückkehrender Arbeiter, Lua, Cheats), wird immer
  eingelagert, auch über die Grenze.
- **Alle Lager voll:** Die Ware bleibt ohne Ziel an der Flagge ihres Gebäudes liegen.
  - Jeder Käufer kann sie dort bestellen, und sobald ein Lager wieder Platz hat, holt sie einer seiner Träger
    (`civ::Haulage`, Abschnitt „Transport: Träger in Gebäuden“).
- **Arbeitsstopp an der Flagge:** `rttr:SetFlagWorkLimit(8)`. Ein Arbeiter legt sein Produkt nur ab, wenn danach
  höchstens 8 Waren an der Flagge liegen; sonst wartet er im Gebäude. Bis T84 waren es 7, damit ein Platz für
  durchlaufendes Baumaterial frei blieb. Seitdem wandern Waren nicht mehr von Flagge zu Flagge.
- **Anzeige:** Die Belegung steht im Titel des Lagerfensters, z. B. „Lagerhaus 120/200“.
- **Lager aus Lua:** `rttr:AddWorkshop{ ..., warehouse = { wares = { "Wood", "Stones" }, capacity = 100 } }`.
  - Es nimmt nur die genannten Waren auf (Tag-Abfragen) und keine Personen, erzeugt keine Gehilfen, hat keinen
    Arbeiter.
  - Technisch ist es ein `nobStorehouse` mit eigenem Gebäudetyp; `BuildingProperties::IsWareHouse` gilt auch dafür.
  - Der Schlüssel heißt `warehouse`, weil `storage` schon die Eingangsplätze einer Werkstatt meint.
  - Die KI baut solche Lager noch nicht.
- **KI:** `rttr:SetAIStorageFull(90)` in `ai.lua`. Ab 90 % Belegung aller Lager zusammen gibt es nur noch benötigte
  Aufträge, und ein benötigter Auftrag „Lagerhaus“ entsteht (einer zur Zeit, auch direkt neben einem anderen Lager).
  - **Baumaterial an Fahnen zählt mit** (2027-01-01, `AIConstruction::GetFreeConstructionMaterial`): Die KI rechnet als
    freies Baumaterial, was in den Lagern und was ohne Ziel an Fahnen liegt, denn beides bekommt eine Baustelle. Vorher
    zählte nur das Lager. War das Hauptquartier voll, kam dort kein Baumaterial mehr an, und das Lagerhaus, das Platz
    schaffen sollte, wurde nie gebaut. Beispiel (Testpartie, Karte 4): voll ab Minute 30, nach 3 Stunden noch kein
    Lagerhaus. Das entspricht der Regel „Waren ohne Ziel zählen zum Bestand“ (Nutzer, 2026-11-21).
- **Vergleich** (7 Karten, 2 KI, 2 h): Land 74 238 (ohne Kapazität 74 559). Die KI erreicht die 90 % selten, weil die
  alte KI weiter eigene Lagerhäuser baut. Das Hauptquartier startet mit 308 von 500 Waren.

## KI-Bauregeln (Wunsch des Nutzers 2026-10-23, gilt in allen Spielen)

- **Expansion gebremst:** höchstens `MAX_MILITARY_SITES` (derzeit 20) Militär-Baustellen gleichzeitig (auch gerade
  beauftragte), und nur wenn mindestens `MIN_SOLDIERS_PER_MILITARY_SITE` (derzeit 1) freie Soldaten je Militär-Baustelle
  (inkl. der neuen) in den Lagern sind. Sonst wird der Militärauftrag verworfen (die KI plant regelmäßig neue).
- **Material vor jedem Bauauftrag:** Bretter und Steine im echten Lagerbestand minus das, was bestehende und gerade
  beauftragte Baustellen noch brauchen, müssen für das Gebäude reichen. Sonst wartet der Auftrag (Militär: verworfen).
  Gilt auch für das Sägewerk, das die KI an neuen Lagern direkt setzt (sonst normaler Bauauftrag).
- **Wichtige Gebäude zuerst:** `IMPORTANT_BUILDINGS` (Waffenschmiede, Schlosserei, Eisenschmelze, Münzprägerei,
  Kohle-, Eisen-, Goldmine) werden in jeder Runde vor allen anderen Aufträgen bearbeitet. Wartet eines davon auf
  Material, bleibt dieses Material für die anderen Gebäude gesperrt.
- **Grenznähe frei für Militärgebäude (2026-11-09):** Bis `BORDER_RESERVE_RADIUS` = 4 Knoten an einer Landgrenze
  setzt die KI nur Militärgebäude und `BUILDINGS_NEAR_BORDER` (Holzfäller, Steinbruch, Fischer, alle Minen, Hafen,
  Katapult), im Zivilisationsmodus außerdem Werkstätten mit `aiNearBorder = true` in `workshops.lua` (gesetzt bei
  Lehmgrube und Kupfermine). Eine Grenze zählt nur, wenn dahinter innerhalb von 4 Knoten Land liegt, das nicht der KI
  gehört (`AIInterface::IsLandBorder`): Küsten mit nur Wasser davor bleiben normal bebaubar, Land hinter einem
  schmalen Fluss zählt dagegen. Gilt in allen Platzsuchen der KI (`AIPlayerJH::FindPositionForBuildingAround`, auch
  Sammler, Minen und Plantagen aus Lua und das Sägewerk am neuen Lager); bestehende Gebäude bleiben stehen,
  Lua-Bauaufträge mit fester Position (`forced`) sind ausgenommen.
  Vergleich 5 Karten (GreenPlains mit 2 Seeds, Bergstrasse, DerGrosseSee, Hochebene), 2 KI, 2 h Spielzeit: vorher
  standen 273 von 1030 solchen Baustellen in Grenznähe, jetzt 0 von 1150. Land und Gebäude insgesamt eher etwas mehr
  (49 060 statt 44 908 Knoten, 2029 statt 1814 Gebäude; nur ein Lauf je Karte, die Streuung ist groß).
- Einstellbar oben in `libs/s25main/ai/aijh/AIConstruction.cpp`; Prüfung in `BuildJob::CheckLimitsAndMaterial`
  (`Jobs.cpp`).
- Vergleich GreenPlains, 2 KI, 2 h, gleicher Seed: Militärgebäude 23/40 statt 50/61, höchstens 3 statt bis zu 10
  Militär-Baustellen, deutlich mehr Bretter/Steine im Lager. Die Zahl der Industriegebäude hängt weiter an den
  Bauwünschen in `BuildingPlanner.cpp` (z. B. Minen nur mit erreichten Bergen).

## Tests (Stand 2026-11-10)

Alle 20 Testprogramme (`ctest`) laufen grün, sowohl mit den Radien des Nutzers (HQ 10, Militär 10/12/14/16, größere
Sichtweiten) als auch mit den alten Werten (HQ 9, Militär 8–11). Ohne Soundkarte (z. B. auf einem Server) braucht
`Test_drivers` die Umgebungsvariable `SDL_AUDIODRIVER=dummy`.

- Viele Tests stammen aus dem Original (RttR) und prüfen das Grundspiel. Wo der Fork Werte bewusst ändert, leiten die
  Tests ihre Erwartung aus den Konstanten ab statt aus festen Zahlen: Radien (`HQ_RADIUS`, `MILITARY_RADIUS`,
  `SEAATTACK_DISTANCE`, Testweltgrößen), KI-Grenzwerte (`AIConstruction::GetMaxMilitarySites`,
  `GetMinSoldiersPerMilitarySite`, `GetBorderReserve`), Standard „HQ-Abstand Berg“ aus `MapSettings`.
- KI-Tests geben dem Hauptquartier Startwaren (`addStartResources`), weil die KI ohne Bauarbeiter und Material keine
  Baustelle eröffnet. `MilitarySitesNeedSoldiers` schaltet die HQ-Reserve ab (sonst hält das HQ 1 Soldaten je Rang
  zurück).
- `AIBuildsWorkshopsAndLibraries` nennt die Werkstatt `BoneCarver`: Von den Lua-Werkstätten mit Eingängen baut die KI
  nur diese und Werkstätten mit `outputChoice = "tools"` (`BuildingPlanner::UpdateCustomBuildingsWanted`, Test
  `AIBuildsToolWorkshop`).
- Seefahrt: Die Erkundungsfahrt erkundet zuerst Hafen 6, weil Hafen 8 über den Kartenrand nur etwa 16 Knoten vom
  Heimathafen entfernt ist und das Erkundungsschiff (`VISUALRANGE_EXPLORATION_SHIP`) ihn schon von dort sieht.
- **Cheat-Modus (Entscheidung 2026-11-10):** Im Einzelspielerspiel von Anfang an an, im Mehrspielerspiel aus und nicht
  einschaltbar (`Cheats::isCheatModeOn`). Vorher war er auch im Mehrspielerspiel an: Das Cheat-HQ wurde ohne Spielbefehl
  gesetzt (asynchroner Spielstand) und die Spielerauswahl in Gebäude-, Forschungs- und Inventurfenster zeigte die Daten
  der Gegner. Bleibt nach einem Mehrspielerstart nur ein Mensch übrig, schaltet er den Modus wie im Original mit
  „winter“ ein. Die Cheat-Tests beginnen mit ausgeschaltetem Modus; `CheatModeIsOnAtStart` und
  `CheatModeIsNeverOnInMultiplayer` prüfen den Standard.
- Erledigt: `Test_UI/IwMapGenerator` kompilierte nach dem Entfernen der Landschaftsauswahl nicht mehr,
  `GamePlayer::IsBuildingEnabled` stürzte ohne GameInterface ab, `ResearchSuite/DefaultTechTreeIsValid` prüft nur die
  Struktur, keine Balancing-Werte.

## Pflanzen und Tiere der Zonen (Stand 2026-12-23)

Umsetzung des Konzepts `claude/konzept-2026-12-23-pflanzen-tiere.md` im Projekt (dort stehen die Quellen).

### Regeln des Nutzers

1. Eine Art kommt nur in eine Zone, in der sie oder ihre wilde Stammform schon vor 12 000 Jahren lebte. Was Menschen später dorthin
   gebracht haben, zählt nicht. Ausgestorbene Tiere sind ohne Grenze erlaubt.
2. Eine Zone muss nicht alles haben. Europa und Ozeanien haben kein Getreide, Ozeanien und Australia kein Zuchttier.
3. Neuguinea gehört zu Ozeanien, Mittelamerika zu Northamerica.
4. Beer bleibt Pflicht für Soldaten, bis das Militär umgebaut wird. Eigene Getränke je Zone (KavaRoot, CiderSap, Saft der Agave) gibt
   es deshalb noch nicht.
5. Gleichartige Gebäude werden zusammengelegt: ein FruitPicker für alle Früchte, ein ResinTapper für alle Säfte und Harze.

Die Zone gilt nur für die erste Verteilung. Sobald ein Spieler Saatgut hat, wächst die Pflanze überall, wo das Klima passt.

**Zweite Prüfung (2026-12-24, Auftrag des Nutzers: „alle Tiere und Pflanzen im Code ausbessern, die zu Unrecht in bestimmten Zonen
vorkommen“):** Alle Arten der Zonenpakete und alle Regeln in `mapgen.lua` einzeln geprüft. Zwei standen noch falsch:

- **OldWorldCotton im Orient:** Die beiden Arten sind wild in Afrika und Südasien, in den Orient kamen sie durch den Handel. Jetzt nur
  Africa und Asia.
- **Honigbienen (Beehive) in Northamerica:** Sie saßen auf jeder passenden Oak, Linden und Cherry, also auch dort. Nach Amerika
  brachten sie erst europäische Siedler. Jetzt nur Europa, Orient, Asia und Africa. Dafür gibt es `zones` nun auch bei Gästen.

Der Test `ShippedSpeciesFitTogether` enthält eine Tabelle mit allen Zonen, in denen jede Art stehen darf. Er meldet eine Art in einer
falschen Zone und eine neue Art ohne Eintrag.

### Pflanzen

| Bauweise | Beispiel | So kommt man an die Ware |
|---|---|---|
| Feldpflanze | RyeDeposit → Rye, RyeSeed | GrainFarm, VegetableFarm oder FiberFarm erntet die wilde Pflanze und bekommt dabei Saatgut. Danach pflanzt sie selbst. |
| Baum mit Frucht | PeachTree trägt PeachCrop → Peach | FruitPicker. Der Baum bleibt stehen, die Frucht wächst in 10 Minuten nach. Bei jedem 8. Arbeitsschritt kommt ein Setzling mit. |
| Baum mit Saft oder Harz | RubberTree trägt LatexDeposit → Latex | ResinTapper |
| Nutzholz | MahoganyTree → MahoganyLog | Woodcutter, dazu der Setzling für den Forester. Die SagoPalm bringt beim Fällen auch Sago. |

- **`fellable = false`** (`rttr:AddTree`): Diese Bäume fällt niemand (16 Bäume mit Frucht, RubberTree, GrassTree). Der Woodcutter und die KI
  zählen sie nicht als Holz.
- **Obstwiesen-Regel** (`civ::isSaplingWantedBy`): Der Forester pflanzt solche Setzlinge nur, wenn (a) ein eigener Sammler dieser Frucht
  höchstens so weit entfernt steht, wie er sammelt, (b) die Frucht gebraucht wird und (c) um den Forester weniger als 10
  solcher Bäume stehen (`MAX_ORCHARD_TREES`). Grund: Weil niemand sie fällt, stünde sein Wald sonst nach einigen Stunden voll davon.
- **Eicheln:** Jede Oak trägt Acorn. Neuer Tag `Fodder` (Futter): alle Getreide und Acorn. Die PigFarm nimmt `Fodder`, so kann man in Europa
  Schweine ohne Getreide halten.
- **Genussmittel:** KolaNut, Cacao, TeaLeaves und CocaLeaves (Tag `Stimulant`) sind Werkzeuge zum Verbrauchen in der Mine: 10 Arbeitsschritte
  lang 20 Prozentpunkte schneller. Ohne sie arbeitet die Mine wie vorher.
- **Holz und Bauland überall:** In jedem Klima jeder Zone steht mindestens eine fällbare Baumart. Bäume, die niemand fällt, machen seit
  2026-12-25 höchstens etwa ein Zwanzigstel eines Waldes aus, vorher ein Zehntel (der Test `ShippedSpeciesFitTogether` erlaubt ein
  Zehntel). Sie bleiben für immer stehen: Bei einem Drittel (erster Entwurf) ließe sich ein Wald nie roden, um dort zu bauen.
- **Häufigkeit halbiert** (T78, Nutzer 2026-12-25: „halbieren erstmal die Pflanzen und Obstbäume“), nur in `world/mapgen.lua`:
  `amount` aller 33 Pflanzen, die eine Plantage anbaut, halbiert, auch Reed und Papyrus am Ufer. Bei den Bäumen haben alle
  fällbaren Arten das doppelte Gewicht, wo auch unfällbare wachsen. Gezählt beim Spielstart auf 4 Zufallskarten (512 × 512,
  Kartennummern 3, 5, 9 und 21, zusammen 545 041 Landknoten):

  | | vorher | nachher |
  |---|---|---|
  | Pflanzen | 12 171 (2,2 % des Landes) | 6 123 (1,1 %) |
  | unfällbare Bäume | 3 298 (3,9 % aller Bäume) | 1 700 (2,0 %) |
  | alle Bäume | 85 524 | 85 502 |

  Alle Arten kommen weiter vor. Seltene haben auf einer Karte manchmal weniger als 10 Pflanzen (z. B. PotatoDeposit 2 bis 9).

### Tiere

```lua
-- mapobjects.lua
rttr:AddAnimal{ name = "Elephant", title = "Elephant", look = "PolarBear", tint = 0x909090, yield = 4 }
-- workshops.lua, Hunter
{ "Ivory", amount = 2, animal = { "Elephant", "Mammoth", "Mastodon" } }
```
- **Nummern:** 0 bis 7 sind die eingebauten Arten (`Species`), ab 8 kommen die aus `rttr:AddAnimal` (`civ::AnimalKind`, `noAnimal::GetKind`). In
  der Karte stehen sie als 0x20 + Nummer (`civ/MapCodes.h`), höchstens 200.
- **`yield`:** So oft bringt ein Tier die Produkte des Jägers (Elephant: 4 Meat, 4 Bones). Produkte mit `amount` bleiben gleich (2 Ivory).
- **`animal`** an einem Produkt des Hunter: nur bei diesen Arten (12 Häute mit Tag `Skins`, Feathers, Ivory).
- **Jagd nach Bedarf** (`civ::isAnimalWanted`): Der Hunter erlegt nur Tiere, von deren Produkten gerade eins gebraucht oder bestellt ist.
- **Tiere bleiben in ihrer Zone** (`noTree::ProduceAnimal`): Bäume erzeugen auf erzeugten Karten nur Arten aus dem Paket der Zone, in der sie
  stehen, und dort auch Palmen (im Original nie). Sonst kämen in den heißen Zonen keine Tiere nach.
- Kein Tier greift jemanden an. Chimpanzee ist nicht jagdbar. Das Nashorn bringt kein Ivory.
- Meeresschildkröten sind ein Vorkommen an warmen Küsten (SeaTurtleColony), der SealHunter jagt sie.
- **Ivory** und Bones haben den Tag `CarvingMaterial`. Der BoneCarver braucht je Stück 1 Bones oder 0,33 Ivory.
- **Feathers** und Holz ergeben im WoodWorkshop 4 WoodenArrow für den Hunter.

### Zucht (`capture`)

`capture = { animals = { "WildBoar" }, count = 2, radius = 19, ware = "Pig" }` an einer Werkstatt oder einem eingebauten Gebäude:

1. Das Gebäude bekommt einen eigenen Platz für `count` Zuchttiere (`InputSlot::breeding`). Ohne sie arbeitet es nicht.
2. Liegen Tiere (Ware `ware`) in einem Lager, bestellt es sie sofort (`nobUsual::OrderBreeders`).
3. Für jedes fehlende geht der Züchter (`nofBreeder`) wie ein Jäger hinaus, wartet, bis das Wildtier stillhält, und bringt es lebend mit.
4. Danach arbeitet er im Gebäude. Kein Arbeitsschritt verbraucht die Zuchttiere.
5. Findet er 20-mal hintereinander kein Tier (15 Minuten), kommt die Meldung „No Wild Boar in range“.

| Hof | fängt | bringt |
|---|---|---|
| PigFarm | WildBoar (Europa, Orient, Africa, Asia) | Pig |
| CowFarm | Aurochs (Europa, Orient, Africa), Banteng, Gaur, IndianAurochs, WaterBuffalo, WildYak (Asia) | Cow, BeefCattle, Zebu, Buffalo, Yak, Ox, CowMilk, RichMilk, SheepWool |
| SheepFarm | Sheep (Orient), Vicuna (Southamerica) | Sheep, Alpaca, SheepWool, RichMilk |
| GoatFarm | WildGoat (Orient) | Goat, CowMilk |
| PoultryFarm | GuineaFowl (Africa), Junglefowl (Asia), Turkey (Northamerica), MuscovyDuck (Southamerica), GreylagGoose (Europa), SwanGoose (Asia) | Poultry, Goose, Feathers, Egg |
| PackAnimalFarm | WildAss (Africa, Orient), WildHorse (Europa, Asia), WildDromedary (Orient), WildBactrianCamel (Asia), Guanaco (Southamerica), Reindeer (Europa, Asia) | Donkey, Horse, Dromedary, BactrianCamel, Llama, Reindeer, CowMilk, SheepWool |
| SmallAnimalFarm | GuineaPig (Southamerica), WildRabbit (Europa) | GuineaPig, Rabbit |
| Dovecote | RockDove (Europa, Orient) | Pigeon, Manure |
| Kennel | Wolf (Europa, Orient, Asia), Wildcat (Orient, Africa) | Dog, Cat (Werkzeuge), Manure |

### KI

- **Produkte einzelner Tierarten** (`Recipe::byproductShares`): Häute, Feathers und Ivory zählt sie nur zu dem Anteil, den die Art an allen
  jagdbaren Arten hat; steht ein Hunter schon, zählt, was er wirklich bringt (`DependsOnTheTree`).
- **Zuchten** (`NeedsBreedersToStart`): Liegen nicht genug Zuchttiere im Lager, plant sie den Hof nur, wenn genug passende Wildtiere im
  Gebiet leben, und nur an einem Platz, der sie erreicht.
- Anbaubare Pflanzen: bis zu 63 statt 31 (`MapProfile::MAX_PLANTABLE`).

### Fenster und Tooltip

- Das Gebäudefenster einer Plantage zeigt nur die Eingänge der Pflanzen, die an ihrem Platz wachsen können.
- Der Platz der Zuchttiere trägt den Zusatz „breeding animals“. Der Tooltip am Mauszeiger nennt die Tierart.

### Tests

`testCivAnimals.cpp` (Tierarten, Jagd, Fangen mit Speichern und Laden, Obstwiese, erzeugte Karte, Prüfung aller Spieldaten),
`testEconomyPlanner.cpp` (`NoBreedingWithoutAnimals`, `BreedingNearWildAnimals`, `BreedingWithAnimalsFromTheStock`).

Testpartien (512 × 512, 4 KI, 3 Spielstunden, je 4 Spieler): 5 mit dem neuen Stand (Startzahlen 1, 2, 3, 2, 4; die letzten beiden mit dem
kleineren Anteil an Obstbäumen), 2 mit dem alten (1, 2), alle ohne Absturz. Endstände:

| Stand | Partien | Land je Spieler | Gebäude je Spieler | Technologien je Spieler |
|---|---|---|---|---|
| alt | 2 | 10049 | 164 | 34.4 |
| neu | 5 | 10417 | 186 | 34.2 |

Die KI baut FruitPicker, jagt nach Häuten und Federn und macht WoodenArrow. Zuchten baut sie selten (3 in 5 Partien), weil Früchte, Fisch
und Jagd billiger sind. Eine Partie rechnet etwa 40 % länger als vorher (7 statt 5 Minuten), weil die KI mehr Waren und Rezepte vergleicht.

## Inhaltsupdate Nutztiere (T122, seit 2027-01-01)

Konzept mit allen Arten, Mengen und Quellen: `claude/konzept-2027-01-01-nutztiere-pflanzen-rohstoffe.md` im Projekt. Grundsatz des Nutzers
(2027-01-01): „Vergiss nicht, dass viele Tiere sehr ähnliche Produkte liefern und es keinen Sinn macht, wenn ein Tier als einziges ein Produkt
liefert, was andere auch können.“ Gleiche Produkte sind deshalb dieselbe Ware.

### Schritt 1: Wildtiere

- **13 neue Arten** (`civ/mapobjects.lua`): WildRabbit, GreylagGoose (Europa), RockDove (Europa, Orient), Wildcat (Orient, Africa), WildDromedary
  (Orient), IndianAurochs, WildYak, Banteng, Gaur, WildBactrianCamel, SwanGoose (Asia), Vicuna, MuscovyDuck (Southamerica). Jäger erlegen sie,
  Höfe für sie kommen mit Schritt 4 bis 6.
- **Vorhandene Arten in weiteren Zonen:** Aurochs und WildBoar auch im Orient und in Africa, WildBoar auch in Asia, Wolf auch im Orient und in Asia,
  WildHorse in Europa und Asia, Reindeer auch in Asia.
- **AmericanHorse:** Das Wildpferd in Northamerica ist eine eigene Art. Es bleibt ein Jagdtier, kein Hof fängt es (F-299).
- **Chicken entfällt:** Die Art lebte nirgends und niemand fing sie. Ihren Platz in der Liste hat SwanGoose, damit die Nummern der anderen Arten
  gleich bleiben (sie stehen in Karten).
- **Mehr Landtiere:** `amount` der Regel `LandAnimals` 3 statt 2, weil sich jetzt mehr Arten die Plätze teilen.
- **Klimagrenzen einmal für alle Zonen** (`world/mapgen.lua`, Wunsch aus einem Kommentar des Nutzers): Temperatur und Feuchtigkeit je in drei Stufen, 0
  bis 33, 34 bis 66 und 67 bis 100 (das Schema, das der Nutzer für Northamerica gewählt hat). Jede Zone nennt nur noch `climatePackages{ hot_humid =
  ..., hot_medium = ..., hot_dry = ..., cold = ..., temperate = ... }`. Asia teilt die Kälte nach Feuchtigkeit: im Trockenen Yak, Trampeltier und
  Wildpferd, im Feuchten Rentier. Ein unbekannter Klimaname ist ein Fehler beim Laden.
- **Alle Namen der Regeln sind englisch** („bitte alles immer auf Englisch“, Kommentar des Nutzers), z. B. `Forest` statt `Wald`.

### Schritt 2: Produkte, Futter und Mist

- **Jedes Schlachttier gibt alles, was es hat** (Slaughterhouse, drei Gruppen): Fleisch, Knochen und Sehnen, dazu Hide (Haut von Kuh und
  Schwein) oder Pelt (Fell von Schaf, Ziege und Lama) und Tallow (Talg). Beispiel Kuh: 4 Meat, 4 Bones, 1 Hide, 2 AnimalTendon und 1,2 Tallow. Eine
  Kuh kommt dafür nur jeden 4. Arbeitsschritt dazu. Vorher gab sie 1 Fleisch und kam jeden Schritt. Der Skinner entfällt: Er machte aus einer
  ganzen Kuh 1 Haut.
- **Gemeinsame Waren:** CowSkin heißt Hide. GoatMilk und LlamaWool entfallen: Ziegen geben CowMilk (Titel „Milk“), Lamas SheepWool (Titel „Wool“).
  RichMilk ist die fette Milch des Schafs, 1 davon zählt beim Käse wie 2 CowMilk. Egg kommt von der PoultryFarm.
- **Futter in drei Tags:** Fodder (Getreide, Eicheln), Forage (Getreide, Gras), Feed (alles). Kuh, Schaf, Lama und Esel fressen Forage, Schwein und
  Geflügel Fodder, Ziege und Meerschweinchen Feed. 2 Hay ersetzen 1 Getreide.
- **Grasland** (GrasslandDeposit, alle Zonen) wächst wild nach. Die GrainFarm mäht es, 1 Einheit gibt 2 Hay. Sie pflanzt es nie, dafür steht
  `wildOnly = true` an ihrer Gruppe.
- **Neue Pflanzen:** Alfalfa (Luzerne, Orient: Futter), Ichu (Andengras, Southamerica: Futter, Faser und Dach), Calabash (Flaschenkürbis, Africa). Die
  Calabash ist ein Gefäß wie der WoodenBucket. Welches leere Gefäß ein Gebäude oder Haushalt zurückgibt, richtet sich danach, womit die Well in den
  letzten 10 Minuten geschöpft hat (`civ::getReturnedWare`). Beispiel: Schöpfte sie mit 3 Calabash und 1 WoodenBucket, sind 3 von 4 zurückgegebenen
  Gefäßen Calabash.
- **Nebenprodukte** (F-195): `byproduct = true` an einem Produkt. Es entsteht mit den anderen, aber niemand arbeitet nur dafür. Beispiel: Fehlt nur
  Manure (Mist), ruht die CowFarm. Auch die KI baut dafür kein Gebäude. Manure düngt Felder oder heizt Häuser, aus Tallow werden Fackeln.
- **Test für alle Gruppen:** `EveryShippedRecipeCanBeMade` baut jedes Gebäude der Spieldaten für jede seiner Gruppen einmal auf und prüft, dass alle
  Produkte entstehen. Ausgenommen sind Minen, Steinhaufen, Gäste auf Bäumen, Köhler, Brunnen und Composter.

### Schritt 3: Rohstoffe

Grundlage ist `claude/konzept-2026-12-24-neue-vorkommen.md` (Pakete 1 bis 7), angepasst an die Steinwerkzeuge des Nutzers. Nur Lua.

- **Küste:** Der **ShoreGatherer** sammelt am Ufer Muscheln (Nahrung, dazu Shell), Tang (Dünger und Futter), Guano (Dünger), Treibholz (Holz),
  Purpurschnecken und Wildreis (Northamerica, Getreide ohne Feld). Alles davon wächst nach.
- **Salz:** Die **Saltworks** nimmt Salzpfannen (ohne Feuerholz), Gezeitenbecken (0,5 Firewood je Salt) und Solequellen (0,25). Steinsalz kommt aus der
  Mine. Die Kitchen pökelt aus 4 Meat und 1 Salt 6 SaltedMeat, ohne Wasser und ohne Feuerholz.
- **Gips und Beton:** Der LimeKiln brennt Kalk und Muschelschalen zu Quicklime, Gips zu Plaster. Die **ConcreteWorks** macht aus 2 Cobblestones 3
  Concrete oder, mit Vulkanasche, 4 RomanConcrete. Beide zählen als Steine.
- **Metalle:** Gediegenes Kupfer (NativeCopper) hämmert die Copperworks kalt zu Messer, Axt, Speer und Pfeilen, ohne Coal. Dafür hat sie jetzt je
  Produkt eine Gruppe. Meteorite geben fertiges Eisen, Flussgold kommt aus der DiggingPit, Silber aus der Mine. Die Mint prägt 1 Gold oder 2
  SilverOre.
- **Steinwerkzeuge:** Neu sind JadeWedge und JadeAxe: so gut wie Feuerstein (14 %), halten 150 statt 100 Arbeitsschritte, brauchen aber 3 Arbeitsschritte
  in der Herstellung. Die Werte von Quartzite und Rock sind unverändert (F-310). Aus Speckstein macht der Stone Workshop (früher Obsidian
  Workshop) eine Gussform, die doppelt so lange hält wie die aus Ton. Der Schleifstein nützt jetzt Mill und Stone Workshop, die Ahle dem LeatherWorks,
  der Glätter der Tannery.
- **Farben** (Ocker, Purpur, Cochenille) haben noch keinen Abnehmer, so vom Nutzer gewünscht (2026-12-24).

### Schritt 4: Höfe für mehrere Tierarten

- **9 statt 8 Höfe, aber für 21 Tiere** (F-302): CowFarm („Cattle Farm“: Cow, BeefCattle, Zebu, Buffalo, Yak), SheepFarm (Sheep, Alpaca), GoatFarm
  (mittlerer Bauplatz), PigFarm, PoultryFarm (Poultry, Goose), PackAnimalFarm (ersetzt DonkeyFarm und LlamaFarm), SmallAnimalFarm (ersetzt
  GuineaPigFarm: GuineaPig, Rabbit), Dovecote (Pigeon) und Kennel (Dog, Cat).
- **Lua:** `capture = { count = 2, radius = 19, breeds = { { ware = "Zebu", animals = { "IndianAurochs" } }, ... } }`, und jede Gruppe nennt ihre Art:
  `{ breed = "Zebu", inputs = ..., outputs = ... }`. Mit nur einer Art gilt die alte Schreibweise weiter.
- **Ein Hof hält immer nur eine Art: die, die der Wirtschaft am meisten bringt** (`civ::chooseBreed`, Nutzer 2027-01-01: „Es sollte das
  gewählt werden, was am meisten für die Wirtschaft bringt unter Berücksichtigung des Klimas.“). Ein Arbeitsschritt bringt den Preis seiner
  Produkte (Bedarf ÷ Angebot im ganzen Reich) × Menge im Klima hier, minus Futter und andere Eingänge. Gras auf der Weide kostet nichts
  (`findPastureShares`). Zur Wahl stehen nur Arten, von denen 2 Tiere im Lager liegen oder im Umkreis leben.
  - *Beispiel in der Wüste (Temperatur 85):* Kühe geben dort je Schritt 0,58 Milk statt 1, von den Fleischrindern kommt wie üblich 1 in 4
    Schritten dazu. Fehlt Milk (1 Milk ist 6 wert, 1 Fleischrind 10), hält der Hof Kühe (3,5 gegen 2,5), obwohl Fleischrinder dort besser
    gedeihen.
  - **Wechsel** (`civ::updateBreeds`): Brächte eine andere Art 10 Minuten lang ununterbrochen mindestens ein Viertel mehr, wechselt er. Die
    alten Tiere kommen ins Lager. Je Hoftyp wechselt in 10 Minuten höchstens einer, zuerst der mit dem größten Gewinn: Sonst stellten alle
    auf einmal um, und dann fehlte, was sie vorher machten. Bis dahin wechselte ein Hof erst, wenn 30 Minuten lang niemand etwas von
    seiner Art brauchte.
- **Klima der Tiere** (`climate` an der Ware, `Content::GetAnimalYield`): In seinem Bereich bringt ein Tier die volle Menge, 30 Punkte daneben die
  Hälfte, nie weniger. Das Futter bleibt gleich. Beispiel: In der Wüste mit Temperatur 85 gibt die Kuh (20 bis 60) 58 % Milch, das Zebu (60 bis
  100) 100 % und frisst dabei nur 0,6 statt 1 Futter. Die KI rechnet beim Bau mit der Menge am Bauplatz.
- **Helfer:** Hunde vom Wolf sind ein Werkzeug für Hunter, SheepFarm und GoatFarm (200 Arbeitsschritte, + 15 % Tempo, + 0,25 Ausbeute), Katzen von der
  Falbkatze für Mill und Brewery (300 Arbeitsschritte, + 0,1 Ausbeute). Beide fressen Fleisch, die Katze auch Fisch. Niemand schlachtet sie.
- **Im Slaughterhouse** gibt jedes Tier so viel, wie es wiegt: Fleischrind 5 Meat, Kuh und Büffel 4, Zebu und Yak 3, Schwein, Lama und Rentier 2,
  Schaf, Ziege und Alpaka 1. Ein Arbeitsschritt braucht 2 Hühner, Gänse oder Meerschweinchen, 3 Kaninchen oder 4 Tauben.

### Schritt 5: Weide

- **Weidetiere** (F-309): Cow, BeefCattle, Zebu, Buffalo, Yak, Sheep, Alpaca, Goat, Goose und alle Packtiere. In der Wartezeit vor dem Arbeitsschritt
  geht der Züchter mit der Herde zum nächsten Grasland im Umkreis von 9 Knoten. Sie frisst dort 1 Einheit, und der Hof spart 1 Forage. Das kostet
  keine zusätzliche Zeit, wenn die Wartezeit für den Weg reicht.
- **Ist nichts zu fressen da,** nimmt der Hof Futter aus seinem Vorrat. Ohne Futter ruht er, kein Tier stirbt. Was die Herde frisst, kann die
  GrainFarm nicht mähen.
- **Lua:** Ein Hof braucht alle drei Angaben: `grazeRadius` in `capture`, `graze = true` am Futter und `grazes = { "GrasslandDeposit" }` am Zuchttier.
- **Yak und Rentier:** Der Yak steht bei den Rindern (Kälte und Hochland), das Rentier bei den Packtieren. Es frisst auch die Rentierflechte
  (LichenDeposit, nur in der Kälte von Europa und Asia, wächst sechsmal langsamer nach als Gras).
- **Keine Jahreszeiten** (F-308): Sie kommen erst, wenn die Karte einen Äquator hat (T123 „Äquator und Jahreszeiten“).

### Schritt 6: Packtiere, Ochse und Wagen

- **Ochse** (F-307): Mit der Technologie `ox_carts` macht die CowFarm aus jeder Rinderart auch Ochsen, 1 je 6 Arbeitsschritte. Der WoodWorkshop macht
  Wagen aus 3 Boards und 1 Seil (`fastener`).
- **Lua:** `speed` (Tempo in Prozent) und `pull = { capacity = 10, speed = 70, fuel = { tags = "Wagon", amount = 1, per = 8000 } }` an
  `rttr:AddTransportGear`. Ein Transportmittel hat damit ein oder zwei Arten der Benutzung (`civ::GearMode`): auf dem Rücken und vor dem Wagen.
  Der Wagen ist ein Verbrauchsgut wie das Futter: 1 Wagen je 8000 Knoten.

| Tier | auf dem Rücken: Tragkraft, Tempo | mit Wagen | Futter | Haltbarkeit in Knoten |
|---|---|---|---|---|
| Ox | – | + 10, 70 % | 1 Forage je 600 Knoten | 60 000 |
| Donkey | + 4, 100 % | + 6, 100 % | 1 Forage je 600 | 60 000 |
| Horse | + 3, 150 % | + 5, 130 % | 1 Grain je 300 | 50 000 |
| Dromedary | + 6, 100 % | – | 1 Forage je 1200 | 80 000 |
| BactrianCamel | + 6, 100 % | – | 1 Forage je 900 | 80 000 |
| Yak | + 4, 80 % | + 10, 70 % | 1 Forage je 900 | 60 000 |
| Llama | + 3, 100 % | – | 1 Forage je 1200 | 60 000 |
| Reindeer | + 2, 100 % | – | 1 Forage je 900 | 40 000 |

- **Wahl:** Passt die Ladung in die Hände, bleibt das Tier im Stall. Sonst nimmt eine Person das schnellste Transportmittel, das reicht, von gleich
  schnellen das kleinste. Beispiel: Für 5 Volumen nimmt sie den Esel und nicht den Ochsen, für 8 den Esel mit Wagen, für 12 den Ochsen.
- **Vorrat:** Hält eine Ware mehr als 16 Gänge, liegt nur eine davon im Gebäude. Deshalb hat jedes Gebäude höchstens 1 Wagen. Einen verzichtbaren Wagen
  (Esel, Pferd, Yak) fragt ein Gebäude erst an, wenn der Spieler Wagen herstellen darf.
- **Erster Ochse:** Ohne Wagen nützt er nichts. Kann der Spieler beides herstellen, fragt das Spiel Ochse und Wagen zusammen an
  (`Haulage::CanGetFuelFor`).
- **Futter holen:** Füllen die Waren eines Gebäudes ohne Träger die Hände immer ganz, kam nie Futter mit. Jetzt geht der Arbeiter einmal eigens dafür
  los, wenn sonst alle Tiere im Stall stehen (`nobUsual::NeedsFuelForGear`). Beispiel: Ein Sägewerk holt je Gang 1 Stamm, mit dem Esel danach 3.
- **Welches ein Gebäude am liebsten hat** (`civ::getUsefulGear`), richtet sich nach der Zeit statt nach der Zahl der Gänge.
- **Arbeitstiere** (Esel, Pferd, Kamele, Lama, Ochse) kommen nur ins Slaughterhouse, wenn sie niemand zum Tragen braucht (`surplusOnly`). Solche Gruppen
  stehen nicht im Produktionsgraphen der KI: In der ersten Testpartie hielt sie Fleisch sonst für kostenlos und baute 58 Slaughterhouses, von denen
  32 nie etwas herstellten. Jetzt waren es 11, und eines davon stand.
- **Milch** geben auch Pferd, Dromedar und Trampeltier, Wolle auch Trampeltier, Lama und Yak. Das geht ohne die Technologie `pack_animals`. Das
  Wildpferd in Northamerica (AmericanHorse) fängt kein Hof.
- **Bilder:** Alle Packtiere zeigen den eingefärbten Packesel (`tint`). Ein Bild für den Wagen gibt es nicht, er ist nicht zu sehen.

### Messung des Inhaltsupdates (2027-01-01)

Drei Karten (3, 4 und 5; 512 × 512, viele Startwaren, je 4 KI, 3 Stunden), Summe der drei Karten. Fassungen: „vorher“ `6a6b8c8`, „Schritt 1 bis
6“ `8e6658a`, „Lager“ `b8b274b` mit der Korrektur „Baumaterial an Fahnen zählt mit“ (Abschnitt „Lagerkapazität“), „Wirtschaft“ `0ef2881` mit der
Wahl nach dem Nutzen für die Wirtschaft und der Besatzung im Landesinneren.

| | vorher | Schritt 1 bis 6 | Lager | Wirtschaft |
|---|---|---|---|---|
| Land | 133 220 | 116 716 | 129 601 | 136 122 |
| Gebäude | 3 077 | 3 033 | 3 113 | 3 306 |
| Siedler | 16 828 | 15 365 | 16 600 | 17 337 |
| Tote | 52 | 322 | 31 | 36 |
| Militärstärke | 2 686 | 2 574 | 1 997 | 2 740 |
| Waren je GrainFarm in 10 Minuten (ab Minute 60) | – | – | 11,1 | 11,2 |
| Waren je FiberFarm | – | – | 13,1 | 14,8 |
| Waren je VegetableFarm | – | – | 7,0 | 8,8 |

Je Fassung und Karte gibt es nur eine Partie. Wie viel jede der beiden letzten Änderungen einzeln beiträgt, ist nicht gemessen.

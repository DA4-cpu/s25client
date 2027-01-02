// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "civ/Knowledge.h"
#include "civ/WareValues.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <functional>
#include <optional>
#include <vector>

class GamePlayer;
class GameWorldBase;
class nobUsual;

namespace civ {

class WareDistribution;

/// Gruppen aus Eingängen und Produkten (recipes in workshops.lua, Nutzer 2026-12-22): Ein Gebäude mit mehreren Gruppen
/// wählt zu Beginn jedes Arbeitsschritts eine. Ein Schritt verbraucht die Eingänge seiner Gruppe und bringt jedes
/// Produkt der Gruppe einen Schritt weiter. Regel des Spiels: nur ganze Zahlen, auf jedem Rechner gleich

/// Das Produkt gibt es für den Spieler (technology in outputs). -1: von Anfang an
bool isProductUnlocked(const GamePlayer& player, int technology);

/// Ein erforschtes Produkt der Gruppe ist gewollt (kein Überschuss, nicht vom Spieler angehalten) oder bestellt. Ein
/// Wissensmedium ist Überschuss, wenn seine Punkte für keine Technologie mehr fehlen (F-152). Gruppen mit einem Eingang
/// „nur Überschuss“ (surplusOnly): immer. Waren, die nur zurückkommen (BuildingProducts::IsReturned, z. B. der
/// WoodenBucket des Wassers), zählen nicht, eigenes Saatgut auch nicht (BuildingProducts::IsOwnSeed, F-203, Nutzer
/// 2026-12-24): Eine Plantage baut Lin nur an, wenn Lin gebraucht wird, nicht wegen LinSeed. Bestelltes Saatgut zählt
/// Nehmen die Gruppen Verschiedenes (OreCollector, Mine, GrainFarm), zählt nur, was es an diesem Platz gibt
/// (nobUsual::HasSourceForRecipe)
bool isRecipeWanted(const GameWorldBase& world, const nobUsual& building, unsigned recipe);
/// Dasselbe nur nach den Produkten der Gruppe, ohne den Platz und ohne Eingänge „nur Überschuss“
bool areRecipeProductsWanted(const GameWorldBase& world, unsigned playerId, BuildingType bld, unsigned recipe);

/// Diese Ware kommt nur zurück (BuildingProducts::IsReturned oder returns in population.lua), z. B. der WoodenBucket
/// des Wassers. Zurück kommt die Art, die der Spieler benutzt: Nehmen seine Brunnen WoodenBucket und Calabash, wird
/// nach ihrem Anteil am Verbrauch der letzten 10 Minuten gewürfelt (Nutzer 2027-01-01). Sonst entstünde aus jeder
/// Calabash ein WoodenBucket. Keine davon verbraucht: die Ware selbst
GoodType getReturnedWare(const GameWorldBase& world, unsigned playerId, GoodType good, unsigned objId);

/// Wert einer Ware, als Produkt wie als Eingang: ihr Preis jetzt (T109, Regel 10 „Ein Preis für alles“). Hat der
/// Spieler die Knappheit im Fenster „Ware distribution“ festgelegt, gilt seine
Worth getChoiceWorth(const WareDistribution& distribution, GoodType good);

/// Das Gebäude macht mit dieser Gruppe seit 10 Minuten Verlust (WareValues::IsMakingLoss): Seine Waren sind weniger
/// wert als das, was es verbraucht, und die Arbeit. Bestellt der Spieler eine davon, legt ihren Bedarf fest oder lässt
/// sie von Hand laufen, zählt das nicht. Gebäude ohne Gruppen: 0
bool isMakingLoss(const GameWorldBase& world, unsigned playerId, BuildingType bld, unsigned recipe);
/// Dasselbe für eine der Waren, zwischen denen ein Gebäude wählt (T119). Beispiel: Die Copperworks machen mit der
/// CopperAxe Gewinn und mit dem CopperSpear Verlust, weil der BoneSpear viel billiger ist: Sie machen keine CopperSpear
bool isLossProduct(const GameWorldBase& world, unsigned playerId, BuildingType bld, GoodType good);

/// Wissensmedien, von denen ein Arbeitsschritt eins macht (ein Eintrag von outputs trifft mehrere, T90 „Wissensmedien
/// nach Bedarf“, Nutzer 2026-12-26): Gewicht je Medium. Es gilt dieselbe Regel wie bei jeder Werkstatt mit mehreren
/// Produkten (chooseProduct): bestellte zuerst, dann gebrauchte (nicht IsUnwanted), gewichtet nach dem Bedarf
/// (GetScarcity). Beispiel: Der Forschung fehlen 12 IWP und 0 LWP: nur IWP-Medien. Haben alle denselben Bedarf, zählen
/// die Punkte, die für alle noch offenen Technologien fehlen. canMake: Das Gebäude kann das Medium mit seinen
/// Werkzeugen machen. types: die Wissensarten in derselben Reihenfolge
std::vector<unsigned> getMediaWeights(const GameWorldBase& world, unsigned playerId, const std::vector<GoodType>& media,
                                      const std::vector<KnowledgeType>& types,
                                      const std::function<bool(GoodType)>& canMake);

/// Wert eines Arbeitsschritts der Gruppe: alle Produkte, die er bringt, minus alle Eingänge, die er verbraucht. Beide
/// zählen mit demselben Preis (getChoiceWorth).
/// Beispiel CowFarm: 1 CowMilk und 1/3 Cow minus 1 Grain und 0,2 Bucket. Wissensmedien: der Wert dessen, das der
/// Schritt machen würde (getMediaWeights) Plantage: Die Produkte (nicht ihr Saatgut) zählen mit der Ernte, die das
/// Klima hier zulässt (T9)
Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, unsigned recipe);
/// Dasselbe, wenn das Gebäude diese Werkzeuge in Gebrauch hätte
Worth calcRecipeWorth(const GameWorldBase& world, const nobUsual& building, unsigned recipe,
                      const std::vector<GoodType>& tools);
/// Davon nur die Eingänge: je Eingang die billigste Ware, die der Spieler bekommen kann. In Hundertsteln wie
/// calcRecipeWorth
Worth calcInputsWorth(const GameWorldBase& world, const nobUsual& building, unsigned recipe,
                      const std::vector<GoodType>& tools);
/// Plantage: So viel Prozent der üblichen Ernte bringt die Pflanze der Gruppe hier im Mittel (Wachstum hier, ohne
/// Dünger). Andere Gebäude: 100
unsigned getHarvestAt(const nobUsual& building, unsigned recipe);
/// Plantage: was ein weiteres Feld dieser Pflanze der Wirtschaft bringt (Nutzer 2027-01-01: „Es sollte das gewählt
/// werden, was am meisten für die Wirtschaft bringt unter Berücksichtigung des Klimas.“). Wie calcRecipeWorth, aber
/// - mit den Preisen, die gelten, wenn alles geerntet ist, was auf den Feldern aller eigenen Plantagen steht
///   (WareValues::GetSowingShare). Je mehr von einer Pflanze schon wächst, desto weniger bringt das nächste Feld,
/// - je Arbeitsschritt des Bauern: Auch das Säen kostet einen. Wer 3-mal erntet, braucht 4 Schritte für 3 Ernten.
/// Beispiel: Corn und Rye sind je 6 wert, die Wirtschaft braucht von beiden. Bei Farm A wachsen sie zu 100 und 90 %,
/// bei Farm B zu 25 und 100 %. Farm A sät Corn (6,0 gegen 5,7), Farm B Rye (6,0 gegen 3,8). Fehlt Corn viel mehr und
/// ist es 12 wert, sät auch Farm B Corn (7,5 gegen 6,0), bis genug davon wächst
Worth calcSowingWorth(const GameWorldBase& world, const nobUsual& building, unsigned recipe);

enum class RecipeInputs
{
    /// Nur Gruppen, deren Waren für den nächsten Schritt im Gebäude liegen
    InBuilding,
    /// Dasselbe mit den Werkzeugen des laufenden Schritts (nach nobUsual::BeginWorkStep)
    InBuildingForStep,
    /// Jede Gruppe
    Any
};
/// Die Gruppe für den nächsten Arbeitsschritt (F-128): zuerst Gruppen mit einem bestellten Produkt, dann die gewollten
/// (isRecipeWanted), davon die mit dem höchsten Wert (calcRecipeWorth), bei gleichem Wert die zuerst genannte. Nichts:
/// Keine gewollte Gruppe hat ihre Waren
std::optional<unsigned> chooseRecipe(const GameWorldBase& world, const nobUsual& building, RecipeInputs inputs);
/// Gebäude, dessen Arbeiter hinausgeht und je Gruppe Verschiedenes nimmt oder pflanzt (OreCollector, GrainFarm): alle
/// gewollten Gruppen, die beste zuerst (wie chooseRecipe: Bestelltes vor allem anderen, dann der höchste Wert)
std::vector<unsigned> getRecipeOrder(const GameWorldBase& world, const nobUsual& building, RecipeInputs inputs);
/// Plantage: dieselbe Liste für das nächste Feld, nach calcSowingWorth. seeds: leer oder je Gruppe das Saatgut, das sie
/// schon hat. Der Wert zählt dann geteilt durch (Saatgut + 1), sonst holte sie nur Saatgut einer Pflanze und könnte
/// eine andere nicht säen, wenn die Wirtschaft sie braucht
std::vector<unsigned> getSowingOrder(const GameWorldBase& world, const nobUsual& building, RecipeInputs inputs,
                                     const std::vector<unsigned>& seeds = {});

/// Soll ein Baum dieser Art gefällt oder gepflanzt werden (Nutzer 2026-12-23)? Ja, wenn sein Holz oder ein anderes
/// Produkt, das der Holzfäller nur von ihm bekommt (LindenBast, BirchBark), gewollt oder bestellt ist. Sein Setzling
/// zählt nicht: Er dient nur dazu, wieder Holz zu bekommen. Beispiel: 400 PineLog im Lager, jede Baustelle nimmt jedes
/// Holz, aber LindenBast fehlt der SpinningMill: Nur Linden werden gefällt und gepflanzt
/// Obstbäume und andere Arten mit fellable = false (rttr:AddTree): Der Holzfäller fällt sie nicht. Gewollt sind sie,
/// wenn ein Sammler (collect mit einem Gast dieser Art, z. B. der FruitPicker) etwas von ihnen holt, das gewollt oder
/// bestellt ist
bool isTreeWanted(const GameWorldBase& world, unsigned playerId, unsigned species);
/// Soll der Förster diesen Setzling pflanzen (isTreeWanted für seine Baumart)? Andere Waren: ja
bool isSaplingWanted(const GameWorldBase& world, unsigned playerId, GoodType sapling);
/// Dasselbe für diesen Förster. Setzlinge von Bäumen, die niemand fällt (Obstbäume), pflanzt er nur, wenn
/// 1. ein eigener Sammler ihrer Früchte höchstens so weit entfernt steht, wie er sammelt, und
/// 2. im Umkreis des Försters weniger als MAX_ORCHARD_TREES solcher Bäume stehen.
/// Grund: Der Holzfäller fällt sie nie. Ohne Grenze wäre der Wald eines Försters nach einigen Stunden voll davon, und
/// es käme kein Holz mehr
bool isSaplingWantedBy(const GameWorldBase& world, const nobUsual& forester, GoodType sapling);
/// So viele Obstbäume pflanzt ein Förster höchstens um sich herum
constexpr unsigned MAX_ORCHARD_TREES = 10;

/// Soll der Jäger ein Tier dieser Art erlegen? Ja, wenn eins der Produkte, die es bringt, gewollt oder bestellt ist
bool isAnimalWanted(const GameWorldBase& world, unsigned playerId, unsigned kind);

} // namespace civ

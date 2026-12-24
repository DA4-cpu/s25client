// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "nofBuildingWorker.h"
#include "gameTypes/BuildingType.h"
class SerializedGameData;
class nobUsual;

/// Worker that walks out of his building and works at some point
class nofFarmhand : public nofBuildingWorker
{
public:
    enum class PointQuality
    {
        NotPossible, /// Work is not possible at this position
        Class1,      /// Work is possible, points are preferred to other points
        Class2,      /// Work is possible, points are preferred to other points class 2
        Class3,      /// Work is possible, points are only chosen if there are no other class 1/2's
        Class4       /// Pflanzen auf einem leeren nachwachsenden Vorkommen, nur wenn es im ganzen Umkreis nichts
                     /// anderes gibt (SearchPoint)
    };

protected:
    /// Point the worker is going to work at
    MapPoint dest;

    friend constexpr auto maxEnumValue(PointQuality) { return PointQuality::Class4; }

    /// Called by base class (noFigure) after having walked to new point
    void WalkedDerived() override;

    /// Stop work as workplace becomes unavailable
    void WorkAborted() override;
    unsigned GetOutsideWorkLength() const override;

    /// Start walking to work point
    void WalkToWorkpoint();
    /// Get ready to work back to workplace
    void StartWalkingHome();
    /// Do next step for walking home
    void WalkHome();

    /// Holt er etwas von der Karte (collect: Holzfäller, Steinmetz, Fischer, Sammler von Kartenobjekten)? Pflanzende
    /// Arbeiter verbrauchen ihre Eingänge selbst (beim Pflanzen)
    bool IsCollector() const;

    /// Sucht im Umkreis einen Punkt für den nächsten Arbeitsgang. wait: Es gibt gerade keinen, aber warten kann helfen.
    /// Wer mehrere Gruppen hat (OreCollector, GrainFarm), sucht nacheinander für jede und wählt sie dabei
    /// (nobUsual::SetChosenRecipe)
    virtual MapPoint FindWorkPoint(bool& wait);
    /// Eine Suche mit GetPointQuality. Wer pflanzt (Plantage, Förster, Bauer, Winzer, Köhler), nimmt ein leeres
    /// nachwachsendes Vorkommen erst, wenn es im ganzen Umkreis keinen anderen Platz gibt (Nutzer 2026-12-24, T11):
    /// Es wäre danach endgültig weg
    MapPoint SearchPoint(bool& wait);

    /// Inform derived class about the start of the whole working process
    /// (at the beginning when walking out of the house)
    virtual void WalkingStarted();
    /// Inform derived class when starting work at the work point
    virtual void WorkStarted() = 0;
    /// Inform derived class when work at work point is done
    virtual void WorkFinished() = 0;

    /// Draw in other work-related states
    void DrawOtherStates(DrawPoint drawPt) override;

public:
    nofFarmhand(Job job, MapPoint pos, unsigned char player, nobUsual* workplace);
    nofFarmhand(SerializedGameData& sgd, unsigned obj_id);

    /// Radius in which the worker of the building works (collectors and plantations)
    static unsigned GetWorkRadius(BuildingType bld);
    /// Original radius of the job (addons for the reach), for buildings outside the civilization mode
    static unsigned GetWorkRadius(Job job);

    void Serialize(SerializedGameData& sgd) const override;

    void HandleDerivedEvent(unsigned id) override;
    /// Return the quality of this working point (including if the worker can work here at all)
    /// isBeforeWork determines whether the evaluation happens before leaving for work or afterwards
    virtual PointQuality GetPointQuality(MapPoint pt, bool isBeforeWork) const = 0;
    /// Gibt es hier etwas, das später wieder geht (ein leerer Gast füllt sich wieder, ein leeres Vorkommen oder
    /// Fischgrund wächst nach)? Dann ist das Gebäude nicht ohne Rohstoffe, der Arbeiter wartet
    virtual bool WaitsFor(MapPoint /*pt*/) const { return false; }
    PointQuality GetPointQuality(MapPoint pt) const { return GetPointQuality(pt, false); }
};

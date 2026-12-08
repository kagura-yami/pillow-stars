#pragma once

#include "PillowStarsBedOcclusion.h"
#include "PillowStarsDoorway.h"

struct FPillowStarsEntrancePath
{
    TArray<FVector> Points;
    double Length = 0.0;
    double ThresholdDistance = 0.0;

    static FVector BedsideStand(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder& Platform,
        double UnitsPerCentimeter);
    bool Build(const FPillowStarsDoorway& Door, const TOptional<FVector>& Destination,
        TConstArrayView<FPillowStarsBedOccluder> Obstacles, double UnitsPerCentimeter);
    FVector Sample(double Distance, FVector& Direction) const;
    void Rebase(const FTransform& Delta)
    {
        for (FVector& Point : Points)
        {
            Point = Delta.TransformPosition(Point);
        }
        for (FVector& Point : WalkingPoints)
        {
            Point = Delta.TransformPosition(Point);
        }
        const double Scale = Delta.GetScale3D().X;
        Length *= Scale;
        ThresholdDistance *= Scale;
    }

private:
    TArray<FVector> WalkingPoints;
};

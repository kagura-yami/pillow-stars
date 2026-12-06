#pragma once

#include "PillowStarsBedOcclusion.h"
#include "PillowStarsDoorway.h"

struct FPillowStarsEntrancePath
{
    TArray<FVector> Points;
    double Length = 0.0;
    double ThresholdDistance = 0.0;

    bool Build(const FPillowStarsDoorway& Door, const TOptional<FVector>& Destination,
        TConstArrayView<FPillowStarsBedOccluder> Obstacles, double UnitsPerCentimeter);
    FVector Sample(double Distance, FVector& Direction) const;

private:
    TArray<FVector> WalkingPoints;
};

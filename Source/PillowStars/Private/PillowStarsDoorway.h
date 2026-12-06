#pragma once

#include "CoreMinimal.h"

struct FPillowStarsDoorway
{
    FVector Threshold = FVector::ZeroVector;
    FVector Inward = FVector::ZeroVector;
    double Width = 0.0;
    double Height = 0.0;
    bool bArched = false;
    TOptional<FVector> RoomApproach;

    bool IsValid() const
    {
        return !Threshold.ContainsNaN() && !Inward.ContainsNaN() && Inward.IsNormalized()
            && FMath::IsNearlyZero(Inward.Z) && FMath::IsFinite(Width) && FMath::IsFinite(Height)
            && Width > 0.0 && Height > 0.0 && (!RoomApproach || !RoomApproach->ContainsNaN());
    }

    FVector Right() const { return FVector::CrossProduct(FVector::UpVector, Inward); }
};

namespace PillowStarsDoorway
{
inline bool Choose(TConstArrayView<FPillowStarsDoorway> Doors, const FVector& Eye, FPillowStarsDoorway& OutDoor)
{
    OutDoor = {};
    if (Eye.ContainsNaN())
    {
        return false;
    }

    double ClosestDistance = TNumericLimits<double>::Max();
    for (const FPillowStarsDoorway& Door : Doors)
    {
        const FVector RoomSide = Eye - Door.Threshold;
        const double Distance = RoomSide.SizeSquared2D();
        if (!Door.IsValid() || Distance >= ClosestDistance)
        {
            continue;
        }

        ClosestDistance = Distance;
        OutDoor = Door;
        if (FVector::DotProduct(RoomSide, OutDoor.Inward) < 0.0)
        {
            OutDoor.Inward *= -1.0;
        }
    }
    return OutDoor.IsValid();
}

inline FPillowStarsDoorway DesktopFixture(const FTransform& RoomToWorld = FTransform::Identity)
{
    return {RoomToWorld.TransformPosition(FVector(365.0, -165.0, -136.0)),
        RoomToWorld.TransformVectorNoScale(FVector(-1.0, 0.0, 0.0)).GetSafeNormal2D(), 97.0, 207.0, true};
}

inline FPillowStarsDoorway SimulatorFixture(double WorldToMeters, const FTransform& LocalToWorld = FTransform::Identity)
{
    // Measured from four views of the stock bedroom. Coordinates here are OpenXR LOCAL converted to UE axes.
    return {LocalToWorld.TransformPosition(FVector(-0.36, 6.07, -1.285) * WorldToMeters),
        LocalToWorld.TransformVectorNoScale(FVector(0.0, -1.0, 0.0)).GetSafeNormal2D(),
        1.04 * WorldToMeters, 2.175 * WorldToMeters, true,
        LocalToWorld.TransformPosition(FVector(-0.36, 1.8, -1.285) * WorldToMeters)};
}
}

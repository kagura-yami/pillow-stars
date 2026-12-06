#pragma once

#include "CoreMinimal.h"

struct FPillowBodySphere
{
    FVector Center = FVector::ZeroVector;
    double Radius = 0.0;
};

struct FPillowBodyProbe
{
    FVector Center = FVector::ZeroVector;
    double Radius = 0.0;
};

FVector ResolvePlanarViewOverlap(const FVector& Pivot, const FQuat& Rotation, TConstArrayView<FPillowBodySphere> Spheres,
    const FPillowBodyProbe& Viewer, const FVector2D& MinShift, const FVector2D& MaxShift,
    const FVector& Along, const FVector& Across);

class FPillowStarsBodyPhysics
{
public:
    // The first probe represents the viewer; subsequent probes are compliant hand contacts.
    FQuat Advance(double DeltaSeconds, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres,
        TConstArrayView<FPillowBodyProbe> Probes, bool bYawOnly, double MaxDegrees);
    void Reset() { *this = {}; }

private:
    FQuat Rotation = FQuat::Identity;
    FVector AngularVelocity = FVector::ZeroVector;
    TArray<FVector, TInlineAllocator<4>> ViewNormals;
    TArray<FVector, TInlineAllocator<4>> PreviousCenters;
    TOptional<FVector> PreviousView;
};

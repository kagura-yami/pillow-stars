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

struct FPillowHandDeflection
{
    FQuat Spine = FQuat::Identity;
    FQuat Neck = FQuat::Identity;
};

class FPillowStarsHandPressure
{
public:
    FPillowHandDeflection Advance(double DeltaSeconds, const FVector& SpinePivot, const FVector& NeckPivot,
        const FPillowBodySphere& Skull, const FPillowBodySphere& Chest, TConstArrayView<FPillowBodyProbe> Hands, bool bLying);
    bool IsSettled() const;
    void Reset() { *this = {}; }

private:
    FVector SpineAngle = FVector::ZeroVector;
    FVector SpineVelocity = FVector::ZeroVector;
    FVector NeckAngle = FVector::ZeroVector;
    FVector NeckVelocity = FVector::ZeroVector;
    double PendingSeconds = 0.0;
};

class FPillowStarsBodyPhysics
{
public:
    // Apply the swept hard headset constraint after the compliant hand solve.
    FQuat Advance(double DeltaSeconds, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres,
        const FPillowBodyProbe& Viewer, bool bYawOnly, double MaxDegrees, bool bUseFallback = true);
    void ResetViewHistory();
    void Reset() { *this = {}; }

private:
    FQuat Rotation = FQuat::Identity;
    FVector AngularVelocity = FVector::ZeroVector;
    TArray<FVector, TInlineAllocator<4>> ViewNormals;
    TArray<FVector, TInlineAllocator<4>> PreviousCenters;
    TOptional<FVector> PreviousView;
};

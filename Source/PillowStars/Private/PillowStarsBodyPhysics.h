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

struct FPillowJointDeflection
{
    FQuat Spine = FQuat::Identity;
    FQuat Neck = FQuat::Identity;
};

using FPillowHandDeflection = FPillowJointDeflection;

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
    FPillowJointDeflection Advance(double DeltaSeconds, const FVector& Pivot, const FVector& Neck,
        const FPillowBodySphere& Skull, TConstArrayView<FPillowBodySphere> Torso,
        const FPillowBodyProbe& Viewer, bool bLying, double Support = 0.0);
    void ResetViewHistory() { PreviousView.Reset(); PendingSeconds = 0.0; }
    void Reset() { *this = {}; }

private:
    FVector SpineAngle = FVector::ZeroVector;
    FVector SpineVelocity = FVector::ZeroVector;
    FVector NeckAngle = FVector::ZeroVector;
    FVector NeckVelocity = FVector::ZeroVector;
    double PendingSeconds = 0.0;
    TOptional<FVector> PreviousView;
};

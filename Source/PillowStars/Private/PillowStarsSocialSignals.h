#pragma once

#include "CoreMinimal.h"

enum class EPillowSocialSignal : uint8 { None, Wave, Nod };

// One detector per viewer. Positions share the tracking space, with Z up.
struct FPillowSocialSignals
{
    void Reset();
    EPillowSocialSignal Advance(float DeltaSeconds, const FVector& Viewer, const FVector& ViewForward,
        const FVector& Head, double UnitsPerCm, const TOptional<FVector>& LeftPalm,
        const TOptional<FVector>& RightPalm, bool bAllowWave = true);

private:
    void DiscardTracking();

    struct FSweep
    {
        bool Advance(double Value, float Step, bool bPitch);

        double Pivot = 0.0;
        double Upper = 0.0;
        float Age = 0.0f;
        float UpperAge = 0.0f;
        int32 Direction = 0;
        int32 Strokes = 0;
        bool bStarted = false;
    };

    struct FHand
    {
        TOptional<FVector> Previous;
        FSweep Swing;
    };

    FSweep Nod;
    FHand Hands[2];
    FVector Origin = FVector::ZeroVector;
    FVector Facing = FVector::ZeroVector;
    FVector LastView = FVector::ZeroVector;
    FVector LastHead = FVector::ZeroVector;
    float WaveCooldown = 0.0f;
    float NodCooldown = 0.0f;
};

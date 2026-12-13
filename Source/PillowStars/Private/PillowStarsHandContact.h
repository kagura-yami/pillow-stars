#pragma once

#include "CoreMinimal.h"

enum class EPillowHandContact : uint8 { None, Stroke, Poke };

struct FPillowHandContactSample
{
    FVector IndexTip = FVector::ZeroVector;
    FVector IndexDistal = FVector::ZeroVector;
    FVector IndexKnuckle = FVector::ZeroVector;
    FVector Palm = FVector::ZeroVector;
    bool bTipExposed = true;
    bool bPalmExposed = true;
};

struct FPillowHandContactTargets
{
    FVector Head = FVector::ZeroVector;
    FVector Chest = FVector::ZeroVector;
};

struct FPillowHandContactEvent
{
    EPillowHandContact Type = EPillowHandContact::None;
    FVector Position = FVector::ZeroVector;
};

class FPillowHandContact
{
public:
    FPillowHandContactEvent Update(const FPillowHandContactSample& Hand, const FPillowHandContactTargets& Targets,
        double UnitsPerCentimeter, double Now);
    static bool IsNearCompanion(const FPillowHandContactSample& Hand, const FPillowHandContactTargets& Targets,
        double UnitsPerCentimeter);

private:
    FPillowHandContactSample PreviousHand;
    FPillowHandContactTargets PreviousTargets;
    double PreviousTime = 0.0;
    double NextReaction = 0.0;
    double StrokeDistance = 0.0;
    double StrokeTime = 0.0;
    double PressTime = 0.0;
    FVector StrokeOrigin = FVector::ZeroVector;
    bool bHasPrevious = false;
    bool bPokeLatched = false;
    bool bStrokeLatched = false;
    bool bPalmPress = false;
    bool bTipReady = false;
    bool bPalmReady = false;
    bool bStrokeFromPalm = false;
};

#pragma once

#include "PillowStarsEntrancePath.h"

class UPillowStarsCompanion;

// A short excursion on one side of the occupied seat. All poses are room anchors.
struct FPillowGuestWalk
{
    bool Place(UPillowStarsCompanion& Guest, const FTransform& Seat, double FloorZ,
        const FPillowStarsBedOccluder& Bed, TConstArrayView<FPillowStarsBedOccluder> Obstacles,
        const FVector& Viewer, double Unit);
    bool TryStroll(UPillowStarsCompanion& Guest, const FVector& Viewer,
        TConstArrayView<FPillowStarsBedOccluder> Obstacles);
    void Face(const FVector& WorldPoint);
    void Advance(UPillowStarsCompanion& Guest, float Step, const FVector& Viewer, bool bQuiet);
    const TOptional<FVector>& GetFootfall() const { return Footfall; }
    bool IsMoving() const { return Phase != EPhase::Idle; }
    void Rebase(const FTransform& Delta);

private:
    friend class FPillowStarsCompanionBenchmark;
    friend class FPillowStarsGuestWalkTest;
    FRandomStream RouteRandom;
    enum class EPhase : uint8 { Idle, Face, Align, Walk, Pause };
    EPhase Phase = EPhase::Idle;
    FTransform Floor = FTransform::Identity;
    FTransform Stand = FTransform::Identity;
    FPillowStarsBedOccluder Mattress;
    FPillowStarsEntrancePath Path;
    TOptional<FVector> Footfall;
    double UnitsPerCm = 0.0;
    double Side = 1.0;
    int32 Station = INDEX_NONE;
    int32 Previous = INDEX_NONE;
    double Travel = 0.0;
    double Speed = 0.0;
    double TurnFrom = 0.0;
    double TurnAngle = 0.0;
    double TurnTime = 0.0;
    int32 TurnSteps = 0;
    bool bStopping = false;

    void StartTurn(const FVector& Direction, EPhase Action);
    bool AdvanceTurn(UPillowStarsCompanion& Guest, double Seconds);
};

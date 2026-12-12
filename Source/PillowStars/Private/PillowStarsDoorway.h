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
constexpr double ArrivalViewerClearanceCm = 52.0;
constexpr double HingeSwingDegrees = 96.0;
constexpr double EntrySwingDegrees = 88.0;
constexpr double EntryOpenFraction = EntrySwingDegrees / HingeSwingDegrees;
constexpr double HingeDepthCm = 1.8;
constexpr double HingeInsetCm = 1.0;
constexpr double LeafTipClearanceCm = 22.0;
constexpr double HandDrivenClosingFraction = 0.16;

inline bool IsUsableScan(const FPillowStarsDoorway& Door, double WorldToMeters)
{
    // Match the walking path's minimum clearance before ranking doors by proximity.
    return Door.IsValid() && FMath::IsFinite(WorldToMeters) && WorldToMeters > 0.0
        && Door.Width >= 0.64 * WorldToMeters && Door.Width <= 2.5 * WorldToMeters
        && Door.Height >= 1.8 * WorldToMeters && Door.Height <= 3.5 * WorldToMeters;
}

inline bool IsViewerBlockingStep(const FVector& From, const FVector& To, const FVector& Viewer, double Clearance)
{
    const FVector2D Step(To.X - From.X, To.Y - From.Y);
    const FVector2D FromToViewer(Viewer.X - From.X, Viewer.Y - From.Y);
    const double TowardViewer = FVector2D::DotProduct(Step, FromToViewer);
    if (TowardViewer <= 0.0 || Step.SizeSquared() <= UE_SMALL_NUMBER)
    {
        return false;
    }
    const double AlongStep = FMath::Min(TowardViewer / Step.SizeSquared(), 1.0);
    return (FromToViewer - Step * AlongStep).SizeSquared() < FMath::Square(Clearance);
}

inline FVector ClosingStand(const FPillowStarsDoorway& Door, double Unit)
{
    // Stand just beyond the entire sweep, where the open latch edge is within arm's reach.
    const double Depth = Door.Width + (HingeDepthCm - 2.0 + LeafTipClearanceCm) * Unit;
    return Door.Threshold + Door.Inward * Depth - Door.Right() * (0.14 * Door.Width);
}

inline bool IsDoorVisibleThroughHall(const FPillowStarsDoorway& Door, const FVector& Viewer)
{
    if (!Door.RoomApproach)
    {
        return true;
    }
    const FVector Offset = Viewer - Door.Threshold;
    const double ViewerDepth = Offset | Door.Inward;
    const double HallDepth = (*Door.RoomApproach - Door.Threshold) | Door.Inward;
    if (ViewerDepth <= 0.0 || HallDepth <= UE_SMALL_NUMBER)
    {
        return false;
    }
    const double ViewerHalfWidth = FMath::Abs(Offset | Door.Right());
    const double MouthRay = HallDepth / FMath::Max(HallDepth, ViewerDepth);
    // Project the door edges onto the mouth of the simulated hall. Its wall is passthrough pixels.
    const double NearestEdge = ViewerHalfWidth * MouthRay - Door.Width * 0.5 * (1.0 - MouthRay);
    return NearestEdge < Door.Width * 0.83;
}

inline bool ChooseReachable(TConstArrayView<FPillowStarsDoorway> Doors, const FVector& Eye, FPillowStarsDoorway& OutDoor,
    TFunctionRef<bool(const FPillowStarsDoorway&)> TryRoute)
{
    OutDoor = {};
    if (Eye.ContainsNaN())
    {
        return false;
    }

    TArray<FPillowStarsDoorway, TInlineAllocator<4>> Candidates;
    for (const FPillowStarsDoorway& Door : Doors)
    {
        if (!Door.IsValid())
        {
            continue;
        }
        FPillowStarsDoorway& Candidate = Candidates.Add_GetRef(Door);
        if (FVector::DotProduct(Eye - Candidate.Threshold, Candidate.Inward) < 0.0)
        {
            Candidate.Inward *= -1.0;
        }
    }
    Candidates.StableSort([&Eye](const FPillowStarsDoorway& A, const FPillowStarsDoorway& B)
    {
        return FVector::DistSquared2D(Eye, A.Threshold) < FVector::DistSquared2D(Eye, B.Threshold);
    });
    for (const FPillowStarsDoorway& Candidate : Candidates)
    {
        if (TryRoute(Candidate))
        {
            OutDoor = Candidate;
            return true;
        }
    }
    return false;
}

inline bool Choose(TConstArrayView<FPillowStarsDoorway> Doors, const FVector& Eye, FPillowStarsDoorway& OutDoor)
{
    return ChooseReachable(Doors, Eye, OutDoor, [](const FPillowStarsDoorway&) { return true; });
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

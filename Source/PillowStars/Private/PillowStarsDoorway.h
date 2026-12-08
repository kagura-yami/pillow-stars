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
constexpr double EntrySwingDegrees = 55.0;
constexpr double EntryOpenFraction = EntrySwingDegrees / HingeSwingDegrees;
constexpr double HingeDepthCm = 1.8;
constexpr double HingeInsetCm = 1.0;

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
    const double Angle = FMath::DegreesToRadians(EntrySwingDegrees);
    const double Right = -0.36 * Door.Width;
    const double FromHinge = Right + 0.5 * Door.Width - HingeInsetCm * Unit;
    // The open leaf is closest to her. As it shuts the interior face moves away from this position.
    const double Depth = HingeDepthCm * Unit + (19.5 * Unit + FromHinge * FMath::Sin(Angle)) / FMath::Cos(Angle);
    return Door.Threshold + Door.Inward * Depth + Door.Right() * Right;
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

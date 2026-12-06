#pragma once

#include "Math/Transform.h"
#include "PillowStarsBedOcclusion.h"

namespace PillowStarsBedPosePlacement
{
constexpr double LengthEndToleranceMeters = 0.0125;
constexpr double ContactClearanceMeters = 0.0075;

inline bool ContainsLyingPose(const FPillowStarsBedOccluder& Bed, const FBox& Bounds, const FTransform& Pose,
    double WorldToMeters)
{
    if (!Bed.IsValid() || !Pose.IsValid() || !FMath::IsFinite(WorldToMeters) || WorldToMeters <= 0.0
        || !Bounds.IsValid || Bounds.Min.ContainsNaN() || Bounds.Max.ContainsNaN() || Bounds.GetSize().GetMin() <= 0.0)
    {
        return false;
    }

    const FVector Outward = Bed.Outward.GetSafeNormal2D();
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Outward);
    const bool bOutwardIsLength = Bed.HalfExtents.X >= Bed.HalfExtents.Y;
    const double AlongLimit = Bed.HalfExtents.X + (bOutwardIsLength ? LengthEndToleranceMeters * WorldToMeters : 0.0);
    const double AcrossLimit = Bed.HalfExtents.Y + (!bOutwardIsLength ? LengthEndToleranceMeters * WorldToMeters : 0.0);
    const double SupportZ = Bed.Center.Z + Bed.HalfExtents.Z + ContactClearanceMeters * WorldToMeters;
    constexpr double SupportToleranceMeters = 0.005;
    constexpr double CoordinateTolerance = 0.0001;
    for (const double X : {Bounds.Min.X, Bounds.Max.X})
    {
        for (const double Y : {Bounds.Min.Y, Bounds.Max.Y})
        {
            const FVector Corner = Pose.TransformPosition(FVector(X, Y, Bounds.Min.Z));
            const FVector Relative = Corner - Bed.Center;
            if (Relative.ContainsNaN() || FMath::Abs(Relative | Outward) > AlongLimit + CoordinateTolerance
                || FMath::Abs(Relative | Across) > AcrossLimit + CoordinateTolerance
                || FMath::Abs(Corner.Z - SupportZ) > SupportToleranceMeters * WorldToMeters)
            {
                return false;
            }
        }
    }
    return true;
}

inline bool TryResolveSeatOnMattress(const FPillowStarsBedOccluder& Bed, const FVector& Hit, const FVector& Viewer,
    double WorldToMeters, FVector& OutSeat, FVector& OutFacing)
{
    if (!Bed.IsValid() || Hit.ContainsNaN() || Viewer.ContainsNaN() || !FMath::IsFinite(WorldToMeters)
        || WorldToMeters <= 0.0)
    {
        return false;
    }

    constexpr double InnerEdgeToleranceMeters = 0.12;
    constexpr double OuterEdgeToleranceMeters = 0.18;
    constexpr double HeightToleranceMeters = 0.15;
    constexpr double SeatInsetMeters = 0.10;
    constexpr double CornerMarginMeters = 0.30;
    const FVector Outward = Bed.Outward.GetSafeNormal2D();
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Outward);
    const bool bOutwardIsLength = Bed.HalfExtents.X >= Bed.HalfExtents.Y;
    const FVector Length = bOutwardIsLength ? Outward : Across;
    const FVector Width = bOutwardIsLength ? Across : Outward;
    const double HalfLength = bOutwardIsLength ? Bed.HalfExtents.X : Bed.HalfExtents.Y;
    const double HalfWidth = bOutwardIsLength ? Bed.HalfExtents.Y : Bed.HalfExtents.X;
    const double SeatInset = SeatInsetMeters * WorldToMeters;
    const double Top = Bed.Center.Z + Bed.HalfExtents.Z;
    const double ViewerLateral = (Viewer - Bed.Center) | Width;
    const FVector Facing = ViewerLateral >= 0.0 ? Width : -Width;
    const FVector Offset = Hit - Bed.Center;
    const double FromSide = (Offset | Facing) - HalfWidth;
    const double AlongEdge = Offset | Length;
    if (HalfWidth <= SeatInset || FMath::Abs(Hit.Z - Top) > HeightToleranceMeters * WorldToMeters
        || FMath::Abs(ViewerLateral) < HalfWidth - InnerEdgeToleranceMeters * WorldToMeters
        || FromSide < -InnerEdgeToleranceMeters * WorldToMeters || FromSide > OuterEdgeToleranceMeters * WorldToMeters
        || FMath::Abs(AlongEdge) > HalfLength + OuterEdgeToleranceMeters * WorldToMeters)
    {
        return false;
    }

    const double Span = FMath::Max(0.0, HalfLength - CornerMarginMeters * WorldToMeters);
    OutSeat = Bed.Center + Facing * (HalfWidth - SeatInset) + Length * FMath::Clamp(AlongEdge, -Span, Span);
    OutSeat.Z = Top;
    OutFacing = Facing;
    return true;
}

// PoseBounds is in the rendered mesh's local units, with +X pointing toward its feet.
inline bool TryResolveLying(const FPillowStarsBedOccluder& Bed, const FVector& Viewer, double WorldToMeters,
    const FBox& PoseBounds, FVector& OutSupport, FVector& OutFacing,
    const FVector& PreferredFootDirection = FVector::ZeroVector)
{
    if (!Bed.IsValid() || Viewer.ContainsNaN() || !FMath::IsFinite(WorldToMeters) || WorldToMeters <= 0.0
        || !PoseBounds.IsValid || PoseBounds.Min.ContainsNaN() || PoseBounds.Max.ContainsNaN())
    {
        return false;
    }

    constexpr double MidpointDeadZoneMeters = 0.05;
    const bool bOutwardIsLength = Bed.HalfExtents.X >= Bed.HalfExtents.Y;
    const FVector Outward = Bed.Outward.GetSafeNormal2D();
    const FVector LengthAxis = bOutwardIsLength ? Outward : FVector::CrossProduct(FVector::UpVector, Outward);
    const double PreferredEnd = PreferredFootDirection.ContainsNaN() ? 0.0
        : FVector::DotProduct(PreferredFootDirection.GetSafeNormal2D(), LengthAxis);
    const double ViewerEnd = FVector::DotProduct(Viewer - Bed.Center, LengthAxis);
    const bool bFeetAlongAxis = FMath::Abs(PreferredEnd) >= 0.5 ? PreferredEnd > 0.0
        : ViewerEnd >= -MidpointDeadZoneMeters * WorldToMeters;
    const FVector Facing = bFeetAlongAxis ? LengthAxis : -LengthAxis;
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Facing);
    const FVector PoseCenter = PoseBounds.GetCenter();
    FVector Support = Bed.Center - Facing * PoseCenter.X - Across * PoseCenter.Y;
    Support.Z = Bed.Center.Z + Bed.HalfExtents.Z - PoseBounds.Min.Z + ContactClearanceMeters * WorldToMeters;
    if (!ContainsLyingPose(Bed, PoseBounds, FTransform(Facing.Rotation(), Support), WorldToMeters))
    {
        return false;
    }

    OutSupport = Support;
    OutFacing = Facing;
    return true;
}
}

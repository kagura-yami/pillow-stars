#pragma once

#include "PillowStarsBedOcclusion.h"

namespace PillowStarsBedPosePlacement
{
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

    constexpr double LengthToleranceMeters = 0.025;
    constexpr double ContactClearanceMeters = 0.0075;
    constexpr double MidpointDeadZoneMeters = 0.05;
    const FVector PoseSize = PoseBounds.GetSize();
    const bool bOutwardIsLength = Bed.HalfExtents.X >= Bed.HalfExtents.Y;
    const double BedLength = 2.0 * (bOutwardIsLength ? Bed.HalfExtents.X : Bed.HalfExtents.Y);
    const double BedWidth = 2.0 * (bOutwardIsLength ? Bed.HalfExtents.Y : Bed.HalfExtents.X);
    if (PoseSize.ContainsNaN() || PoseSize.GetMin() <= 0.0 || PoseSize.Y > BedWidth
        || PoseSize.X > BedLength + LengthToleranceMeters * WorldToMeters)
    {
        return false;
    }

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
    if (Support.ContainsNaN())
    {
        return false;
    }

    OutSupport = Support;
    OutFacing = Facing;
    return true;
}
}

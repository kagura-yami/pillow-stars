#pragma once

#include "PillowStarsBedOcclusion.h"

namespace PillowStarsScannedBedPlacement
{
inline bool TryResolveSeat(const FPillowStarsBedOccluder& Bed, const FVector& Eye, double WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, TFunctionRef<bool(const FVector&, const FVector&)> HasClearance)
{
    if (!Bed.IsValid() || Eye.ContainsNaN() || !FMath::IsFinite(WorldToMeters) || WorldToMeters <= 0.0)
    {
        return false;
    }

    const double Top = Bed.Center.Z + Bed.HalfExtents.Z;
    if (Eye.Z < Top - 0.10 * WorldToMeters)
    {
        return false;
    }

    const FVector Along = Bed.Outward.GetSafeNormal2D();
    const FVector Axes[] = {Along, FVector::CrossProduct(FVector::UpVector, Along)};
    const FVector Offset = Eye - Bed.Center;
    const double Inset = 0.13 * WorldToMeters;
    const double CornerMargin = 0.30 * WorldToMeters;
    double BestDistance = FMath::Square(3.2 * WorldToMeters);
    bool bFoundSeat = false;
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        const int32 Other = 1 - Axis;
        const double FromCenter = Offset | Axes[Axis];
        const double Edge = Bed.HalfExtents[Axis];
        if (FMath::Abs(FromCenter) <= Edge || Edge <= Inset)
        {
            continue;
        }

        const FVector Facing = (FromCenter > 0.0 ? 1.0 : -1.0) * Axes[Axis];
        const double Span = FMath::Max(0.0, Bed.HalfExtents[Other] - CornerMargin);
        const double AlongEdge = FMath::Clamp(Offset | Axes[Other], -Span, Span);
        FVector Seat = Bed.Center + Facing * (Edge - Inset) + Axes[Other] * AlongEdge;
        Seat.Z = Top;
        const double Distance = FVector::DistSquared(Eye, Seat);
        if (Distance < BestDistance && HasClearance(Seat, Facing))
        {
            BestDistance = Distance;
            bFoundSeat = true;
            OutSeat = Seat;
            OutFacing = Facing;
        }
    }
    return bFoundSeat;
}
}

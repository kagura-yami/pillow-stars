#pragma once

#include "PillowStarsBedOcclusion.h"

namespace PillowStarsScannedBedPlacement
{
inline bool IsSeatObstructed(const FPillowStarsBedOccluder& Bed, const FVector& Seat, const FVector& Facing,
    double WorldToMeters, TConstArrayView<FPillowStarsBedOccluder> Obstacles)
{
    // Include the hanging legs beyond the mattress. Compare in the furniture's local axes so a
    // cabinet at an angle to the bed does not block its entire world-aligned bounding rectangle.
    const double Clearance = 0.24 * WorldToMeters;
    const FVector Knees = Seat + Facing * (0.36 * WorldToMeters);
    for (const FPillowStarsBedOccluder& Box : Obstacles)
    {
        if (!Box.IsValid() || Box.Center.Z + Box.HalfExtents.Z <= Seat.Z - 0.48 * WorldToMeters
            || Box.Center.Z - Box.HalfExtents.Z >= Seat.Z + 0.95 * WorldToMeters
            || (Box.Center.Equals(Bed.Center) && Box.HalfExtents.Equals(Bed.HalfExtents) && Box.Outward.Equals(Bed.Outward)))
        {
            continue;
        }
        const FVector Along = Box.Outward.GetSafeNormal2D();
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
        for (const FVector& Center : {Seat, Knees})
        {
            const FVector Offset = Center - Box.Center;
            const double Dx = FMath::Max(0.0, FMath::Abs(Offset | Along) - Box.HalfExtents.X);
            const double Dy = FMath::Max(0.0, FMath::Abs(Offset | Across) - Box.HalfExtents.Y);
            if (Dx * Dx + Dy * Dy < FMath::Square(Clearance))
            {
                return true;
            }
        }
    }
    return false;
}

inline bool TryResolveSeat(const FPillowStarsBedOccluder& Bed, const FVector& Eye, double WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, TFunctionRef<bool(const FVector&, const FVector&)> HasClearance,
    TConstArrayView<FPillowStarsBedOccluder> Obstacles = {})
{
    if (!Bed.IsValid() || Eye.ContainsNaN() || !FMath::IsFinite(WorldToMeters) || WorldToMeters <= UE_SMALL_NUMBER)
    {
        return false;
    }

    const double Top = Bed.Center.Z + Bed.HalfExtents.Z;
    if (Eye.Z < Top - 0.10 * WorldToMeters || !Bed.Up.GetSafeNormal().Equals(FVector::UpVector, 0.001))
    {
        return false;
    }

    const FVector Along = Bed.Outward.GetSafeNormal2D();
    const FVector Axes[] = {Along, FVector::CrossProduct(FVector::UpVector, Along)};
    const FVector Offset = Eye - Bed.Center;
    const double Inset = 0.13 * WorldToMeters;
    const double CornerMargin = 0.30 * WorldToMeters;
    const double MaxReach = 3.2 * WorldToMeters;
    double BestDistanceSquared = FMath::Square(MaxReach);
    bool bFoundSeat = false;
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        const int32 Other = 1 - Axis;
        const double FromCenter = Offset | Axes[Axis];
        const double Edge = Bed.HalfExtents[Axis];
        if (FMath::Abs(FromCenter) <= Edge || Edge <= Inset || Bed.HalfExtents[Other] < CornerMargin)
        {
            continue;
        }

        const FVector Facing = (FromCenter > 0.0 ? 1.0 : -1.0) * Axes[Axis];
        const double Span = Bed.HalfExtents[Other] - CornerMargin;
        const double Nearest = FMath::Clamp(Offset | Axes[Other], -Span, Span);
        const auto TryPosition = [&](double AlongEdge)
        {
            FVector Seat = Bed.Center + Facing * (Edge - Inset) + Axes[Other] * AlongEdge;
            Seat.Z = Top;
            const double DistanceSquared = FVector::DistSquared(Eye, Seat);
            if (!FMath::IsFinite(DistanceSquared) || DistanceSquared >= BestDistanceSquared || !HasClearance(Seat, Facing)
                || IsSeatObstructed(Bed, Seat, Facing, WorldToMeters, Obstacles))
            {
                return false;
            }
            BestDistanceSquared = DistanceSquared;
            bFoundSeat = true;
            OutSeat = Seat;
            OutFacing = Facing;
            return true;
        };
        if (TryPosition(Nearest))
        {
            continue;
        }
        // A nearby headset or nightstand can block just the nearest point on an otherwise usable edge.
        for (const double Sign : {-1.0, 1.0})
        {
            const double Available = FMath::Min(Span - Sign * Nearest, MaxReach);
            const double Step = 0.20 * WorldToMeters;
            for (double Shift = 0.0; Shift < Available; )
            {
                Shift = FMath::Min(Shift + Step, Available);
                if (TryPosition(Nearest + Sign * Shift))
                {
                    break;
                }
            }
        }
    }
    return bFoundSeat;
}
}

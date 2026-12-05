#pragma once

#include "Math/Transform.h"
#include "Math/UnrealMathUtility.h"
#include "Math/Vector.h"

namespace PillowStarsBedsidePlacement
{
    constexpr double SeatInset = 10.0;

    inline bool TryResolveSeat(const FVector& RayOrigin, const FVector& RayDirection, double PlaneZ,
        const FVector& ViewerPosition, FVector& OutSeat)
    {
        constexpr double MinimumVerticalDirection = 0.04;
        constexpr double MinimumPointerDistance = 10.0;
        constexpr double MaximumPointerDistance = 450.0;
        constexpr double MinimumViewerHorizontalDistance = 75.0;
        constexpr double MaximumViewerDistance = 400.0;

        if (RayOrigin.ContainsNaN() || RayDirection.ContainsNaN() || ViewerPosition.ContainsNaN() || !FMath::IsFinite(PlaneZ))
        {
            return false;
        }

        const FVector Direction = RayDirection.GetSafeNormal();
        if (FMath::Abs(Direction.Z) < MinimumVerticalDirection)
        {
            return false;
        }

        const double Distance = (PlaneZ - RayOrigin.Z) / Direction.Z;
        if (Distance < MinimumPointerDistance || Distance > MaximumPointerDistance)
        {
            return false;
        }

        FVector Seat = RayOrigin + Direction * Distance;
        Seat.Z = PlaneZ;
        if (FVector::DistSquared2D(Seat, ViewerPosition) < FMath::Square(MinimumViewerHorizontalDistance)
            || FVector::DistSquared(Seat, ViewerPosition) > FMath::Square(MaximumViewerDistance))
        {
            return false;
        }

        OutSeat = Seat;
        return true;
    }

    inline bool IsSameTrackingSpace(const FTransform& Baseline, const FTransform& Current)
    {
        constexpr double TranslationTolerance = 15.0;
        constexpr double RotationToleranceDegrees = 8.0;
        constexpr double ScaleTolerance = 0.005;

        return Baseline.IsValid() && Current.IsValid()
            && FVector::DistSquared(Baseline.GetTranslation(), Current.GetTranslation()) <= FMath::Square(TranslationTolerance)
            && Baseline.GetRotation().AngularDistance(Current.GetRotation()) <= FMath::DegreesToRadians(RotationToleranceDegrees)
            && Baseline.GetScale3D().Equals(Current.GetScale3D(), ScaleTolerance);
    }
}

#pragma once

#include "Math/Transform.h"
#include "Math/UnrealMathUtility.h"
#include "Math/Vector.h"
#include "Misc/Optional.h"
#include "PillowStarsBedOcclusion.h"

namespace PillowStarsBedsidePlacement
{
    constexpr double SeatInset = 10.0;

    inline bool TryResolveSeat(const FVector& RayOrigin, const FVector& RayDirection, double PlaneZ,
        const FVector& ViewerPosition, FVector& OutSeat, double MinimumViewerHorizontalDistance = 75.0)
    {
        constexpr double MinimumVerticalDirection = 0.04;
        constexpr double MinimumPointerDistance = 10.0;
        constexpr double MaximumPointerDistance = 450.0;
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

    inline bool IsMeasuredLongEdge(const FVector& Foot, const FVector& Head, double WorldToMeters)
    {
        const double Length = FVector::Dist2D(Foot, Head);
        return WorldToMeters > 0.0 && Length >= 1.20 * WorldToMeters && Length <= 2.85 * WorldToMeters;
    }

    inline bool TryResolveMeasuredBed(const FVector& Foot, const FVector& Head, const FVector& AcrossHead,
        double WorldToMeters, FPillowStarsBedOccluder& OutSurface)
    {
        if (Foot.ContainsNaN() || Head.ContainsNaN() || AcrossHead.ContainsNaN()
            || !IsMeasuredLongEdge(Foot, Head, WorldToMeters)
            || !FMath::IsNearlyEqual(Foot.Z, Head.Z, 0.01 * WorldToMeters)
            || !FMath::IsNearlyEqual(Foot.Z, AcrossHead.Z, 0.01 * WorldToMeters))
        {
            return false;
        }

        const FVector LengthAxis = (Head - Foot).GetSafeNormal2D();
        const FVector WidthAxis = FVector::UpVector.Cross(LengthAxis);
        const FVector Across = AcrossHead - Head;
        const double Width = Across | WidthAxis;
        if (FMath::Abs(Across | LengthAxis) > 0.22 * WorldToMeters
            || FMath::Abs(Width) < 0.55 * WorldToMeters || FMath::Abs(Width) > 2.65 * WorldToMeters)
        {
            return false;
        }

        // The measured top is exact. A shallow proxy below it supplies occlusion without inferring bed frame or pillow.
        const double ProxyHalfDepth = 0.07 * WorldToMeters;
        FVector Center = (Foot + Head + WidthAxis * Width) * 0.5;
        Center.Z = Foot.Z - ProxyHalfDepth;
        OutSurface = {Center, LengthAxis, FVector(FVector::Dist2D(Foot, Head) * 0.5, FMath::Abs(Width) * 0.5, ProxyHalfDepth)};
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

    struct FTrackingReference
    {
        FTransform TrackingToWorld = FTransform::Identity;
        uint64 Session = 0;
        uint64 Space = 0;
        TOptional<FTransform> SimulatorLocalToWorld;

        bool IsValid() const { return Session != 0 && Space != 0 && TrackingToWorld.IsValid(); }
    };

    inline bool HasTrackingReferenceChanged(const FTrackingReference& Saved, const FTrackingReference& Current)
    {
        // No current reference during a pause or a temporary loss of tracking. Compare once it is usable again.
        return Saved.IsValid() && Current.IsValid()
            && (Saved.Session != Current.Session || Saved.Space != Current.Space
                || !IsSameTrackingSpace(Saved.TrackingToWorld, Current.TrackingToWorld));
    }

    inline TOptional<FTransform> ResolveTrackingRebase(const FTrackingReference& Saved, const FTrackingReference& Current)
    {
        if (!Saved.IsValid() || !Current.IsValid())
        {
            return {};
        }
        FTransform Delta;
        if (Saved.SimulatorLocalToWorld && Current.SimulatorLocalToWorld)
        {
            Delta = Saved.SimulatorLocalToWorld->Inverse() * *Current.SimulatorLocalToWorld;
        }
        else if (Saved.Session == Current.Session && Saved.Space == Current.Space)
        {
            Delta = Saved.TrackingToWorld.Inverse() * Current.TrackingToWorld;
        }
        else
        {
            return {};
        }

        // Room placements use world up for their floor, mattress and planted feet.
        const FVector Scale = Delta.GetScale3D();
        if (!Delta.IsValid() || Scale.X <= UE_SMALL_NUMBER || !Scale.Equals(FVector(Scale.X), 0.001)
            || !Delta.GetUnitAxis(EAxis::Z).Equals(FVector::UpVector, 0.01))
        {
            return {};
        }
        return FTransform(FRotator(0.0, Delta.Rotator().Yaw, 0.0), Delta.GetTranslation(), FVector(Scale.X));
    }
}

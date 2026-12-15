#pragma once

#include "CoreMinimal.h"
#include "PillowStarsPanelLayout.h"

namespace PillowPanelPlacement
{
inline constexpr double Distance = 145.0;

inline FTransform ViewFrame(const FVector& Eye, const FQuat& Orientation)
{
    // Level the panel against small head tilts, but keep the headset's up
    // direction when lying on one side or passing through the zenith.
    const FRotator R = Orientation.Rotator();
    const double Reclined = FMath::Max(FMath::SmoothStep(48.0, 78.0, FMath::Abs(R.Pitch)),
        FMath::SmoothStep(20.0, 70.0, FMath::Abs(R.Roll)));
    if (Reclined >= 1.0) { return FTransform(Orientation, Eye); }
    const FQuat Upright = FRotator(R.Pitch, R.Yaw, 0.0).Quaternion();
    return FTransform(FQuat::Slerp(Upright, Orientation, Reclined), Eye);
}

inline FQuat FaceEye(const FQuat& Frame, const FVector& FromEye)
{
    const FVector Forward = Frame.GetForwardVector();
    return FQuat::FindBetweenNormals(Forward, FromEye.GetSafeNormal(UE_SMALL_NUMBER, Forward)) * Frame;
}

// Sample only on open/recenter. An idle nod should never move a button under
// the pointer. Reserve the entire widget even if only the mini player is open.
inline FTransform Open(const FTransform& Frame, double Scale, const FVector& Head, const FVector& Chest,
    bool bWideView, const TOptional<FVector>& Lap = {})
{
    const FVector2D Half = PillowPanelLayout::Size * (0.5 * Scale);
    const double SideNorm = FMath::Sqrt(Distance * Distance + Half.X * Half.X);
    const double TopNorm = FMath::Sqrt(Distance * Distance + Half.Y * Half.Y);
    const FVector LocalHead = Frame.InverseTransformPosition(Head);
    const FVector LocalChest = Frame.InverseTransformPosition(Chest);
    const FVector LocalLap = Lap ? Frame.InverseTransformPosition(*Lap) : FVector::ZeroVector;
    const auto Penalty = [&](const FQuat& Rotation, const FVector& Anchor, double Radius)
    {
        if (Anchor.X <= 0.0) { return 0.0; }
        const FVector P = Rotation.UnrotateVector(Anchor);
        // Signed distance to the nearest edge of the projected panel cone.
        const double Clear = FMath::Max((FMath::Abs(P.Y) * Distance - P.X * Half.X) / SideNorm,
            (FMath::Abs(P.Z) * Distance - P.X * Half.Y) / TopNorm);
        return FMath::Max(0.0, Radius + 0.015 * Anchor.X - Clear);
    };

    // Leave room for the bottom controls and both outside corners in the
    // narrower 82 degree desktop camera. XR has more vertical clearance.
    const double HalfWidth = FMath::RadiansToDegrees(FMath::Atan(Half.X / Distance));
    const double HalfHeight = FMath::RadiansToDegrees(FMath::Atan(Half.Y / Distance));
    const double MaxYaw = (bWideView ? 44.0 : 38.0) - HalfWidth;
    const double MaxPitch = (bWideView ? 32.0 : 23.0) - HalfHeight;
    const double BasePitch = -FMath::Min(11.5, MaxPitch);
    double Best = TNumericLimits<double>::Max();
    FQuat Aim = FQuat::Identity;
    const auto Consider = [&](double Pitch, double Yaw)
    {
        if (FMath::Abs(Pitch) > MaxPitch || FMath::Abs(Yaw) > MaxYaw) { return; }
        const FQuat Rotation = FRotator(Pitch, Yaw, 0.0).Quaternion();
        // Match the head and chest hit spheres, so selecting a button does
        // not open the dialogue instead. Preserve head clearance first.
        // When the hands are resting on the knees, prefer a free side over
        // sliding down across both wrists. Never trade face clearance for it.
        const double Cost = FMath::Abs(Pitch - BasePitch) + 0.82 * FMath::Abs(Yaw)
            + 10.0 * Penalty(Rotation, LocalHead, 20.0) + 1.6 * Penalty(Rotation, LocalChest, 24.0)
            + 1.25 * Penalty(Rotation, LocalLap, 20.0);
        if (Cost < Best) { Best = Cost; Aim = Rotation; }
    };
    Consider(BasePitch, 0.0);
    if (Best > 0.0)
    {
        for (int32 Degrees = 2; Degrees <= 26; Degrees += 2)
        {
            if (Degrees <= 10) { Consider(BasePitch - Degrees, 0.0); }
            if (Degrees <= 22) { Consider(BasePitch + Degrees, 0.0); }
            Consider(BasePitch, -Degrees);
            Consider(BasePitch, Degrees);
        }
    }
    const FQuat WorldAim = Frame.GetRotation() * Aim;
    return FTransform(WorldAim, Frame.GetLocation() + WorldAim.GetForwardVector() * Distance);
}

inline FTransform Follow(const FTransform& From, const FTransform& To, float Seconds, bool& bMoving, bool bPointing)
{
    // Separate wake and settle thresholds. Tracking noise cannot start a
    // follow, while an intentional turn still ends at the exact chosen offset.
    const double Angle = FMath::RadiansToDegrees(From.GetRotation().AngularDistance(To.GetRotation()));
    const double Drift = FVector::Distance(From.GetLocation(), To.GetLocation());
    if (!bMoving && Angle < (bPointing ? 3.0 : 0.8) && Drift < (bPointing ? 3.5 : 0.85)) { return From; }
    if (Angle < 0.035 && Drift < 0.05) { bMoving = false; return To; }
    bMoving = true;
    const double Blend = 1.0 - FMath::Exp(-14.0 * FMath::Clamp<double>(Seconds, 0.0, 0.1));
    FQuat Rotation;
    // A diagonal turn between two level views must not introduce roll.
    if (FMath::Abs(From.GetRotation().GetRightVector().Z) < 1.e-6
        && FMath::Abs(To.GetRotation().GetRightVector().Z) < 1.e-6
        && From.GetRotation().GetUpVector().Z > 0.2 && To.GetRotation().GetUpVector().Z > 0.2)
    {
        const FRotator A = From.Rotator();
        const FRotator B = To.Rotator();
        Rotation = FRotator(FMath::Lerp(A.Pitch, B.Pitch, Blend),
            A.Yaw + FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw) * Blend, 0.0).Quaternion();
    }
    else { Rotation = FQuat::Slerp(From.GetRotation(), To.GetRotation(), Blend); }
    return FTransform(Rotation, FMath::Lerp(From.GetLocation(), To.GetLocation(), Blend));
}
}

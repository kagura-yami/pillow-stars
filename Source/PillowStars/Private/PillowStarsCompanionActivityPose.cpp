#include "PillowStarsCompanion.h"

#include "Math/RotationMatrix.h"

namespace
{
double PatAt(double Time, double Contact)
{
    return FMath::SmoothStep(Contact - 0.24, Contact - 0.025, Time)
        * (1.0 - FMath::SmoothStep(Contact + 0.07, Contact + 0.28, Time));
}

double PillowClearance(const FPillowStarsBedOccluder& Pillow, const FVector& Point, double EdgeMargin, double SurfaceMargin)
{
    const FVector Offset = Point - Pillow.Center;
    const FVector Across = Pillow.Up.Cross(Pillow.Outward);
    if (FMath::Abs(Offset | Pillow.Outward) > Pillow.HalfExtents.X + EdgeMargin
        || FMath::Abs(Offset | Across) > Pillow.HalfExtents.Y + EdgeMargin)
    {
        return 0.0;
    }
    return FMath::Max(0.0, Pillow.HalfExtents.Z + SurfaceMargin - (Offset | Pillow.Up));
}
}

void UPillowStarsCompanionRig::AimActivityHand(TArray<FTransform>& Pose, int32 Side,
    const FVector& FingerDirection, const FVector& Dorsal, double Weight) const
{
    const FLimb& Arm = Arms[Side];
    if (!Pose.IsValidIndex(Arm.Extension))
    {
        return;
    }
    const int32 Index = GetBoneIndex(Side == 0 ? FName(TEXT("J_Bip_L_Index1")) : FName(TEXT("J_Bip_R_Index1")));
    const int32 Little = GetBoneIndex(Side == 0 ? FName(TEXT("J_Bip_L_Little1")) : FName(TEXT("J_Bip_R_Little1")));
    if (!Pose.IsValidIndex(Index) || !Pose.IsValidIndex(Little))
    {
        AimJoint(Pose, Arm.End, Arm.Extension, FingerDirection);
        return;
    }

    const FVector RestForward = ReferencePose[Arm.Extension].GetLocation() - ReferencePose[Arm.End].GetLocation();
    const FVector RestAcross = ReferencePose[Index].GetLocation() - ReferencePose[Little].GetLocation();
    const double NormalSign = FVector::CrossProduct(RestForward, RestAcross).Z < 0.0 ? -1.0 : 1.0;
    const FVector OriginalForward = Pose[Arm.Extension].GetLocation() - Pose[Arm.End].GetLocation();
    const FVector OriginalAcross = Pose[Index].GetLocation() - Pose[Little].GetLocation();
    const FVector OriginalDorsal = FVector::CrossProduct(OriginalForward, OriginalAcross) * NormalSign;
    const FQuat From = FRotationMatrix::MakeFromXZ(OriginalForward, OriginalDorsal).ToQuat();
    const FQuat To = FRotationMatrix::MakeFromXZ(FingerDirection, Dorsal).ToQuat();
    RotateJoint(Pose, Arm.End, FQuat::Slerp(FQuat::Identity, To * From.Inverse(), Weight));
}

void UPillowStarsCompanionRig::ApplyActivityPose(TArray<FTransform>& Pose) const
{
    const FPillowCompanionActivityPose& Activity = ActivityPose;
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(ChestIndex))
    {
        return;
    }

    if (Activity.Dangle > UE_KINDA_SMALL_NUMBER)
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Phase = Activity.Clock * (PI * 1.02) + Side * PI;
            const double Swing = (1.0 + FMath::Sin(Phase)) * 0.5;
            const double Angle = Activity.Dangle * FMath::Lerp(0.8, 8.4, Swing);
            RotateJoint(Pose, Legs[Side].Lower, FRotator(Angle, 0.0, 0.0).Quaternion());
            RotateJoint(Pose, Legs[Side].End, FRotator(-Angle * 0.30, 0.0, 0.0).Quaternion());
        }
    }

    const FTransform& ToWorld = GetComponentTransform();
    const FVector Viewer = ToWorld.InverseTransformPosition(Activity.Viewer);
    const FVector ToViewer = Viewer - Pose[HeadIndex].GetLocation();
    const double LookYaw = FMath::Sin(Activity.Clock * 1.32) * 25.0 * Activity.Look;
    if (Activity.Look > UE_KINDA_SMALL_NUMBER || Activity.Lean > UE_KINDA_SMALL_NUMBER)
    {
        // Let the shoulders follow a little, keeping the pelvis on the bed.
        const FVector Toward = ToViewer.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
        const FVector LeanAxis = FVector::CrossProduct(FVector::UpVector, Toward);
        const FQuat Tilt(LeanAxis, FMath::DegreesToRadians(Activity.Lean * 6.0));
        RotateJoint(Pose, ChestIndex, Tilt * FRotator(0.0, 0.18 * LookYaw, 0.0).Quaternion());
        const double LeanYaw = FMath::Clamp(Toward.Rotation().Yaw, -24.0, 24.0) * Activity.Lean;
        RotateJoint(Pose, HeadIndex, FRotator(-5.0 * Activity.Lean, LookYaw + LeanYaw, -3.5 * Toward.Y * Activity.Lean).Quaternion());
    }

    const double RestYaw = Activity.Daydream * FMath::Sin(Activity.Clock * 0.54) * 7.0
        + Activity.Sleeping * FMath::Sin(Activity.Clock * 1.13) * 0.8;
    RotateJoint(Pose, HeadIndex, FRotator(0.0, RestYaw, 0.0).Quaternion());

    if (FMath::Max(Activity.Invite, Activity.Reach) <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }

    if (Activity.Invite > UE_KINDA_SMALL_NUMBER || Activity.Reach > UE_KINDA_SMALL_NUMBER)
    {
        const bool bInviting = Activity.Invite > UE_KINDA_SMALL_NUMBER;
        const double Weight = bInviting ? Activity.Invite : Activity.Reach;
        const FVector Contact = bInviting ? ToWorld.InverseTransformPosition(Activity.InvitePoint) : Viewer;
        const int32 Side = Contact.Y < 0.0 ? 0 : 1;
        const double Sign = Side == 0 ? -1.0 : 1.0;
        const FLimb& Arm = Arms[Side];
        if (!Arm.IsValid())
        {
            return;
        }

        if (bInviting)
        {
            // Bring the shoulder down to the mattress without rolling the pelvis off the seat.
            const FVector TowardSeat = Contact.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, Sign, 0.0));
            const FVector TipAxis = FVector::CrossProduct(FVector::UpVector, TowardSeat);
            RotateJoint(Pose, SpineIndex, FQuat(TipAxis, FMath::DegreesToRadians(24.0 * Weight)));
            RotateJoint(Pose, ChestIndex, FQuat(TipAxis, FMath::DegreesToRadians(12.0 * Weight)));
            RotateJoint(Pose, HeadIndex, FQuat(TipAxis, FMath::DegreesToRadians(-22.0 * Weight)));
        }

        const FVector Direction = bInviting ? FVector(0.72, Sign * 0.69, 0.0)
            : (Contact - Pose[Arm.Upper].GetLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
        const double PalmReach = Pose.IsValidIndex(Arm.Extension)
            ? FMath::Clamp(FVector::Distance(Pose[Arm.End].GetLocation(), Pose[Arm.Extension].GetLocation()) * 0.68, 3.5, 5.5)
            : 4.0;
        const double Pat = FMath::Max(PatAt(Activity.CueTime, 0.68), PatAt(Activity.CueTime, 1.23));
        const FVector PalmGoal = bInviting
            ? Contact + FVector::UpVector * FMath::Lerp(9.0, 1.5, Pat)
            : Contact - Direction * 12.0 + FVector(0.0, Sign * FMath::Sin(Activity.CueTime * 4.0) * 2.4, 7.0);
        const FVector WristGoal = PalmGoal - Direction * PalmReach;
        SolveLimb(Pose, Arm, FMath::Lerp(Pose[Arm.End].GetLocation(), WristGoal, Weight), FVector(-0.17, Sign, -0.47));
        AimActivityHand(Pose, Side, Direction, FVector::UpVector, Weight);
    }

}

void UPillowStarsCompanionRig::ApplyProneActivityPose(TArray<FTransform>& Pose) const
{
    const FPillowCompanionActivityPose& Activity = ActivityPose;
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(ChestIndex) || (Activity.ProneSupport <= UE_KINDA_SMALL_NUMBER && Activity.Reading <= UE_KINDA_SMALL_NUMBER))
    {
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    // Solve the contact after headset and hand reactions so they cannot push the reading pose back into the pillow.
    const FPillowStarsBedOccluder& Pillow = Activity.Pillow;
    const bool bHasPillow = Pillow.IsValid() && Activity.ProneSupport > UE_KINDA_SMALL_NUMBER;
    const double Scale = ToWorld.GetScale3D().GetMax();
    if (bHasPillow && Pose.IsValidIndex(SpineIndex) && Pose.IsValidIndex(NeckIndex))
    {
        const FVector Spine = Pose[SpineIndex].GetLocation();
        const FVector Head = Pose[HeadIndex].GetLocation();
        const FVector HeadCenter = Head + (Head - Pose[NeckIndex].GetLocation()).GetSafeNormal() * 7.0;
        const FVector Headward = (Head - Spine).GetSafeNormal2D(UE_SMALL_NUMBER, -FVector::ForwardVector);
        const FQuat LiftPose(Headward.Cross(FVector::UpVector), FMath::DegreesToRadians(25.0));
        const FVector RaisedCenter = ToWorld.TransformPosition(Spine + LiftPose.RotateVector(HeadCenter - Spine));
        const FVector OriginalCenter = ToWorld.TransformPosition(HeadCenter);
        const double Lift = PillowClearance(Pillow, OriginalCenter, 9.0 * Scale, 9.0 * Scale);
        // Raise the upper body around the spine just enough for the skull to clear the cushion.
        const double AvailableLift = (RaisedCenter - OriginalCenter) | Pillow.Up;
        if (Lift > 0.0 && AvailableLift > UE_KINDA_SMALL_NUMBER)
        {
            const double Weight = Activity.ProneSupport * FMath::Clamp(Lift / AvailableLift, 0.0, 1.0);
            RotateJoint(Pose, SpineIndex, FQuat::Slerp(FQuat::Identity, LiftPose, Weight));
        }
    }

    if (Activity.Reading > UE_KINDA_SMALL_NUMBER && Arms[0].IsValid() && Arms[1].IsValid())
    {
        const FVector Ahead = (Pose[HeadIndex].GetLocation() - Pose[ChestIndex].GetLocation()).GetSafeNormal2D(
            UE_SMALL_NUMBER, -FVector::ForwardVector);
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Ahead);
        RotateJoint(Pose, NeckIndex, FQuat(Across, FMath::DegreesToRadians(-16.0 * Activity.Reading)));
        const FVector Head = Pose[HeadIndex].GetLocation();
        FVector Book = Head + Ahead * 10.5;
        Book.Z = (Pose[Arms[0].End].GetLocation().Z + Pose[Arms[1].End].GetLocation().Z) * 0.5 + 2.6;
        if (bHasPillow)
        {
            // Clear the open cover and its corners when the hands are near the sloped face.
            const double Margin = 11.0 * Scale;
            const double Lift = PillowClearance(Pillow, ToWorld.TransformPosition(Book), Margin, Margin);
            if (Lift > 0.0)
            {
                Book -= Ahead * 5.0;
                const double Remaining = PillowClearance(Pillow, ToWorld.TransformPosition(Book), Margin, Margin);
                Book += ToWorld.InverseTransformVector(Pillow.Up * FMath::Min(Remaining, 22.0 * Scale));
            }
        }
        const FVector ReadDirection = Book + FVector::UpVector * 2.0 - Head;
        const FQuat ReadRotation = FRotationMatrix::MakeFromXZ(ReadDirection, FVector::UpVector).ToQuat()
            * ReferencePose[HeadIndex].GetRotation();
        RotateJoint(Pose, HeadIndex, FQuat::Slerp(FQuat::Identity,
            ReadRotation * Pose[HeadIndex].GetRotation().Inverse(), Activity.Reading));

        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Arm = Arms[Side];
            const double Sign = Side == 0 ? -1.0 : 1.0;
            const double FingersShift = Side == 1 ? FMath::Sin(Activity.Clock * 0.89) * 1.15 : 0.0;
            const FVector Grip = Book + Across * (Sign * 10.6) + Ahead * FingersShift;
            const FVector BentElbow = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
            const FVector ElbowDirection = BentElbow.GetSafeNormal() + Across * (Sign * 0.26) - FVector::UpVector * 0.08;
            SolveLimb(Pose, Arm, FMath::Lerp(Pose[Arm.End].GetLocation(), Grip, Activity.Reading), ElbowDirection);
            AimActivityHand(Pose, Side, Ahead * 0.44 - Across * (Sign * 0.83) + FVector::UpVector * 0.14,
                FVector::UpVector + Across * (Sign * 0.23), Activity.Reading);
        }
    }
}

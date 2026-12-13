#include "PillowStarsCompanion.h"

#include "Math/RotationMatrix.h"

namespace
{
// Transport the original elbow plane as the wrist leaves the lap. Using the final
// pole at the first IK sample makes the elbow jump, even when the hand barely moves.
FVector ReachPole(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist,
    const FVector& Goal, const FVector& TargetPole, double Weight)
{
    const FVector From = (Wrist - Shoulder).GetSafeNormal();
    const FVector To = (Goal - Shoulder).GetSafeNormal();
    const FVector Original = FVector::VectorPlaneProject(Elbow - Shoulder, From).GetSafeNormal();
    if (Weight >= 1.0 || Original.IsNearlyZero() || From.IsNearlyZero() || To.IsNearlyZero())
    {
        return TargetPole;
    }
    const FVector Transported = FQuat::FindBetweenNormals(From, To).RotateVector(Original);
    const FVector Final = FVector::VectorPlaneProject(TargetPole, To).GetSafeNormal();
    return FMath::Lerp(Transported, Final, Weight);
}

double PillowClearance(const FPillowStarsBedOccluder& Pillow, const FVector& Point, double EdgeMargin, double SurfaceMargin,
    double Feather = 0.0)
{
    const FVector Offset = Point - Pillow.Center;
    const FVector Across = Pillow.Up.Cross(Pillow.Outward);
    const double Edge = FMath::Max(FMath::Abs(Offset | Pillow.Outward) - Pillow.HalfExtents.X,
        FMath::Abs(Offset | Across) - Pillow.HalfExtents.Y);
    if (Edge > EdgeMargin) { return 0.0; }
    const double Coverage = Feather > 0.0 ? 1.0 - FMath::SmoothStep(EdgeMargin - Feather, EdgeMargin, Edge) : 1.0;
    return Coverage * FMath::Max(0.0, Pillow.HalfExtents.Z + SurfaceMargin - (Offset | Pillow.Up));
}
}

void UPillowStarsCompanionRig::ApplyBedTransfer(TArray<FTransform>& Pose) const
{
    if (BedMirror > UE_KINDA_SMALL_NUMBER && Pose.Num() == MirrorPartners.Num())
    {
        // Reflect each bone's motion relative to bind. VRM joints need not share local axes
        // and a negative mesh scale would also invert face winding and hand contacts.
        const auto Reflect = [&](int32 From, int32 To)
        {
            const FQuat Delta = Pose[From].GetRotation() * ReferencePose[From].GetRotation().Inverse();
            const FQuat Reflected(-Delta.X, Delta.Y, -Delta.Z, Delta.W);
            FVector Shift = Pose[From].GetLocation() - Delta.RotateVector(ReferencePose[From].GetLocation());
            Shift.Y = -Shift.Y;
            const FVector Target = Shift + Reflected.RotateVector(ReferencePose[To].GetLocation());
            const FQuat Rotation = Reflected * ReferencePose[To].GetRotation();
            if (BedMirror >= 1.0) { return FTransform(Rotation, Target, Pose[To].GetScale3D()); }
            return FTransform(FQuat::Slerp(Pose[To].GetRotation(), Rotation, BedMirror),
                FMath::Lerp(Pose[To].GetLocation(), Target, BedMirror), Pose[To].GetScale3D());
        };
        for (int32 Index = 0; Index < Pose.Num(); ++Index)
        {
            const int32 Other = MirrorPartners[Index];
            if (Other < Index) { continue; }
            const FTransform Mirrored = Reflect(Other, Index);
            if (Other != Index) { Pose[Other] = Reflect(Index, Other); }
            Pose[Index] = Mirrored;
        }
    }

    const FLimb& Arm = Arms[BedMirror > 0.5 ? 1 : 0];
    if (BraceWeight > UE_KINDA_SMALL_NUMBER && Arm.IsValid() && Pose.IsValidIndex(Arm.End))
    {
        const FVector Wrist = Pose[Arm.End].GetLocation();
        const FQuat Palm = Pose[Arm.End].GetRotation();
        const FVector Offset = GetComponentTransform().InverseTransformPosition(BraceTarget) - Wrist;
        const FVector Pole = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
        SolveLimb(Pose, Arm, Wrist + Offset.GetClampedToMaxSize(10.0) * BraceWeight, Pole);
        RotateJoint(Pose, Arm.End, Palm * Pose[Arm.End].GetRotation().Inverse());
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
    const int32 Index = IndexFingerBones[Side];
    const int32 Little = LittleFingerBones[Side];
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

void UPillowStarsCompanionRig::ApplyGesture(TArray<FTransform>& Pose) const
{
    if (GestureWave > UE_KINDA_SMALL_NUMBER)
    {
        const FLimb& Arm = Arms[1];
        if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.End))
        {
            return;
        }

        // Open the shoulder first. This keeps the sleeve out beside the cheek
        // while the hand turns up, and lets the elbow settle last on the way down.
        const double Lift = GestureWave;
        const double Arc = Lift * (1.0 - Lift);
        const double ShoulderWeight = Lift + 0.38 * Arc;
        const double ForearmWeight = Lift - 0.15 * Arc;
        const FVector Upper = (Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation()).GetSafeNormal();
        const FVector Forearm = (Pose[Arm.End].GetLocation() - Pose[Arm.Lower].GetLocation()).GetSafeNormal();
        const FVector RaisedUpper = FVector(0.28, 0.47 + 0.27 * Arc, -0.85).GetSafeNormal();
        const FQuat ShoulderTurn = FQuat::Slerp(FQuat::Identity,
            FQuat::FindBetweenNormals(Upper, RaisedUpper), ShoulderWeight);
        RotateJoint(Pose, Arm.Upper, ShoulderTurn);

        // Two soft beats. A small forearm turn leads a looser wrist and eases
        // away before the hand returns to the lap.
        const double Beat = (GesturePhase - 0.44) * 7.6;
        const double Swing = FMath::SmoothStep(0.27, 0.58, GesturePhase)
            * (1.0 - FMath::SmoothStep(1.23, 1.73, GesturePhase));
        const double Turn = 3.2 * Swing * FMath::Sin(Beat + 0.45);
        const FVector RaisedForearm = FVector(0.30, 0.39, 0.87).GetSafeNormal().RotateAngleAxis(Turn, FVector::ForwardVector);
        const FQuat ForearmLift = FQuat::Slerp(FQuat::Identity,
            FQuat::FindBetweenNormals(Forearm, RaisedForearm), ForearmWeight);
        const FVector LiftedForearm = ForearmLift.RotateVector(Forearm);
        AimJoint(Pose, Arm.Lower, Arm.End, LiftedForearm);
        const double WaveAngle = 12.0 * Swing * FMath::Sin(Beat);
        const FVector Fingers = LiftedForearm.RotateAngleAxis(WaveAngle, FVector::ForwardVector);
        AimActivityHand(Pose, 1, Fingers, -FVector::ForwardVector, Lift - 0.27 * Arc);
        return;
    }

    if (GestureStretch <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    // Start from the right shoulder. The ribs follow the reach while the other
    // hand stays on the thigh. Stretch is authored with a peak of 0.76.
    const FLimb& Arm = Arms[1];
    if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.End)) { return; }
    const FLimb& RestArm = Arms[0];
    const bool bRest = RestArm.IsValid() && Pose.IsValidIndex(RestArm.End);
    const FTransform Lap = bRest ? Pose[RestArm.End] : FTransform::Identity;
    const double Lift = FMath::Min(GestureStretch / 0.76, FMath::SmoothStep(0.03, 0.89, GesturePhase)
        * (1.0 - FMath::SmoothStep(1.21, 2.17, GesturePhase)));
    const double Bend = Lift * FMath::SmoothStep(0.31, 1.04, GesturePhase)
        * (1.0 - FMath::SmoothStep(1.24, 1.94, GesturePhase));
    RotateJoint(Pose, ChestIndex, FQuat(FVector::ForwardVector, FMath::DegreesToRadians(9.0 * Bend))
        * FRotator(3.5 * Bend, 0.0, 0.0).Quaternion());
    if (bRest && Bend > UE_KINDA_SMALL_NUMBER)
    {
        const FVector Pole = Pose[RestArm.Lower].GetLocation() - Pose[RestArm.Upper].GetLocation();
        SolveLimb(Pose, RestArm, Lap.GetLocation(), Pole);
        RotateJoint(Pose, RestArm.End, Lap.GetRotation() * Pose[RestArm.End].GetRotation().Inverse());
    }
    const FVector Upper = (Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation()).GetSafeNormal();
    const FVector Lower = (Pose[Arm.End].GetLocation() - Pose[Arm.Lower].GetLocation()).GetSafeNormal();
    const double Arc = Lift * (1.0 - Lift);
    const FVector RaisedUpper = FVector(0.10, 0.52, 0.85).GetSafeNormal();
    const FVector RaisedLower = FVector(0.09, -0.22 + 1.8 * Arc, 0.97).GetSafeNormal();
    RotateJoint(Pose, Arm.Upper, FQuat::Slerp(FQuat::Identity,
        FQuat::FindBetweenNormals(Upper, RaisedUpper), Lift - 0.15 * Arc));
    const FQuat RaiseForearm = FQuat::Slerp(FQuat::Identity,
        FQuat::FindBetweenNormals(Lower, RaisedLower), Lift + 0.26 * Arc);
    const FVector Forearm = RaiseForearm.RotateVector(Lower);
    AimJoint(Pose, Arm.Lower, Arm.End, Forearm);
    AimActivityHand(Pose, 1, Forearm.RotateAngleAxis(10.0 * Bend, FVector::ForwardVector),
        FVector(0.25, 1.0, 0.0), Lift - 0.32 * Arc);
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
        // A few gentle kicks, then a pause. The ankles trail the knees and the legs
        // relax during a reach instead of running an anti-phase loop indefinitely.
        const double Clock = Activity.Clock;
        const double Beat = Clock * 3.04 + 0.41 * FMath::Sin(Clock * 0.83);
        const double Rest = FMath::SmoothStep(0.20, 0.95, FMath::Sin(Clock * 0.56 - 1.6));
        const double Strength = Activity.Dangle * (1.0 - Rest)
            * (1.0 - 0.8 * FMath::Max3(Activity.Invite, GestureStretch, GestureWave));
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Phase = Beat + Side * (PI + 0.28 * FMath::Sin(Clock * 0.91));
            const double Amplitude = Strength * (Side == 0 ? 7.6 : 6.1);
            const double Angle = Amplitude * (0.5 + 0.5 * FMath::Sin(Phase));
            const double Toe = -0.32 * Amplitude * (0.5 + 0.5 * FMath::Sin(Phase - 0.37));
            RotateJoint(Pose, Legs[Side].Lower, FRotator(Angle, 0.0, 0.0).Quaternion());
            RotateJoint(Pose, Legs[Side].End, FRotator(Toe, 0.0, 0.0).Quaternion());
        }
    }

    if (!Activity.Glance.IsNearlyZero(0.02))
    {
        if (Pose.IsValidIndex(NeckIndex))
        {
            RotateJoint(Pose, NeckIndex, (Activity.Glance * 0.22).Quaternion());
        }
        RotateJoint(Pose, HeadIndex, (Activity.Glance * 0.56).Quaternion());
        for (const int32 EyeIndex : EyeIndices)
        {
            if (Pose.IsValidIndex(EyeIndex))
            {
                RotateJoint(Pose, EyeIndex, (Activity.Glance * 0.22).Quaternion());
            }
        }
    }

    if (Activity.Daydream > UE_KINDA_SMALL_NUMBER)
    {
        const double RestYaw = Activity.Daydream * FMath::Sin(Activity.Clock * 0.54) * 7.0;
        RotateJoint(Pose, HeadIndex, FRotator(0.0, RestYaw, 0.0).Quaternion());
    }

    if (Activity.Invite <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }

    const double Time = Activity.CueTime;
    const double Lean = FMath::Min(Activity.Invite, FMath::SmoothStep(0.0, 0.78, Time)
        * (1.0 - FMath::SmoothStep(2.20, 3.66, Time)));
    const double Reach = FMath::Min(Activity.Invite, FMath::SmoothStep(0.09, 0.84, Time)
        * (1.0 - FMath::SmoothStep(2.32, 3.52, Time)));
    const FVector Contact = GetComponentTransform().InverseTransformPosition(Activity.InvitePoint);
    const int32 Side = Contact.Y < 0.0 ? 0 : 1;
    const double Sign = Side == 0 ? -1.0 : 1.0;
    const FLimb& Arm = Arms[Side];
    if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.End))
    {
        return;
    }

    // Bring the shoulder down to the mattress without rolling the pelvis off the seat.
    const FLimb& RestArm = Arms[1 - Side];
    const bool bRest = RestArm.IsValid() && Pose.IsValidIndex(RestArm.End);
    const FTransform Lap = bRest ? Pose[RestArm.End] : FTransform::Identity;
    const FVector TowardSeat = Contact.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, Sign, 0.0));
    const FVector TipAxis = FVector::CrossProduct(FVector::UpVector, TowardSeat);
    RotateJoint(Pose, SpineIndex, FQuat(TipAxis, FMath::DegreesToRadians(24.0 * Lean)));
    RotateJoint(Pose, ChestIndex, FQuat(TipAxis, FMath::DegreesToRadians(12.0 * Lean)));
    RotateJoint(Pose, HeadIndex, FQuat(TipAxis, FMath::DegreesToRadians(-22.0 * Lean)));
    if (bRest && Lean > UE_KINDA_SMALL_NUMBER)
    {
        // Let the palm slide a little along the thigh as the far shoulder rises.
        // A rigidly pinned wrist would overextend the elbow during the deep lean.
        const FVector Support = Lap.GetLocation() + FVector(-5.5, Sign * 6.5, 0.0) * Lean;
        const FVector Pole = ReachPole(Pose[RestArm.Upper].GetLocation(), Pose[RestArm.Lower].GetLocation(),
            Pose[RestArm.End].GetLocation(), Support, FVector(-0.3, -Sign, -0.4), Lean);
        SolveLimb(Pose, RestArm, Support, Pole);
        RotateJoint(Pose, RestArm.End, Lap.GetRotation() * Pose[RestArm.End].GetRotation().Inverse());
    }
    if (Reach <= UE_KINDA_SMALL_NUMBER) { return; }

    const FVector Direction(0.72, Sign * 0.69, 0.0);
    const double PalmReach = Pose.IsValidIndex(Arm.Extension)
        ? FMath::Clamp(FVector::Distance(Pose[Arm.End].GetLocation(), Pose[Arm.Extension].GetLocation()) * 0.68, 3.5, 5.5)
        : 4.0;
    // The approach lands the first pat. Lift once for the second, then leave
    // the palm on the seat briefly before bringing the arm back over the skirt.
    const double Lift = FMath::SmoothStep(0.96, 1.22, Time) * (1.0 - FMath::SmoothStep(1.22, 1.47, Time));
    const FVector PalmGoal = Contact + FVector::UpVector * (1.5 + 5.6 * Lift);
    const FVector Wrist = Pose[Arm.End].GetLocation();
    const FVector Goal = FMath::Lerp(Wrist, PalmGoal - Direction * PalmReach, Reach)
        + FVector(0.0, Sign * 3.0, 8.0) * (4.0 * Reach * (1.0 - Reach));
    const FVector Pole = ReachPole(Pose[Arm.Upper].GetLocation(), Pose[Arm.Lower].GetLocation(), Wrist, Goal,
        FVector(-0.17, Sign, -0.47), Reach);
    SolveLimb(Pose, Arm, Goal, Pole);
    AimActivityHand(Pose, Side, Direction, FVector::UpVector, Reach);
}

void UPillowStarsCompanionRig::ApplyPillowSupport(TArray<FTransform>& Pose) const
{
    const FPillowCompanionActivityPose& Activity = ActivityPose;
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(ChestIndex) || (Activity.BedSupport <= UE_KINDA_SMALL_NUMBER && Activity.Reading <= UE_KINDA_SMALL_NUMBER))
    {
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    // Let the lower hand rest just below the cheek. Adjust for the actual size of the hand
    // so a long-fingered avatar does not cover her eyes during the roll.
    const FLimb& LowerArm = Arms[BedMirror > 0.5 ? 1 : 0];
    if (Activity.SideSupport > UE_KINDA_SMALL_NUMBER && LowerArm.IsValid() && Pose.IsValidIndex(LowerArm.Extension))
    {
        const FVector Wrist = Pose[LowerArm.End].GetLocation();
        const FVector Head = Pose[HeadIndex].GetLocation();
        const FVector TowardFeet = (Pose[ChestIndex].GetLocation() - Head).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
        const FVector Fingers = Pose[LowerArm.Extension].GetLocation() - Wrist;
        const double Relief = FMath::Clamp(Fingers.Length() * 1.40, 7.0, 10.0);
        const FVector Goal = Wrist + (TowardFeet * Relief - FVector::UpVector * 4.0) * Activity.SideSupport;
        const FVector Pole = Pose[LowerArm.Lower].GetLocation() - Pose[LowerArm.Upper].GetLocation();
        SolveLimb(Pose, LowerArm, Goal, Pole);
        const FVector Out = FVector::UpVector.Cross(TowardFeet) * (BedMirror > 0.5 ? 1.0 : -1.0);
        const FVector Flat = (-TowardFeet + Out * 0.58 - FVector::UpVector * 0.045).GetSafeNormal();
        AimActivityHand(Pose, BedMirror > 0.5 ? 1 : 0, Flat, FVector::UpVector, Activity.SideSupport);
    }

    // Solve contacts after headset and hand reactions, including throughout the roll.
    const FPillowStarsBedOccluder& Pillow = Activity.Pillow;
    const bool bHasPillow = Pillow.IsValid() && Activity.BedSupport > UE_KINDA_SMALL_NUMBER;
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
        const double Lift = PillowClearance(Pillow, OriginalCenter, 9.0 * Scale, 9.0 * Scale, 8.0 * Scale);
        // Raise the upper body around the spine just enough for the skull to clear the cushion.
        const double AvailableLift = (RaisedCenter - OriginalCenter) | Pillow.Up;
        if (Lift > 0.0 && AvailableLift > UE_KINDA_SMALL_NUMBER)
        {
            const double Weight = Activity.BedSupport * FMath::Clamp(Lift / AvailableLift, 0.0, 1.0);
            RotateJoint(Pose, SpineIndex, FQuat::Slerp(FQuat::Identity, LiftPose, Weight));
        }
        for (const FLimb& Arm : Arms)
        {
            if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.End)) { continue; }
            const FVector Wrist = Pose[Arm.End].GetLocation();
            const double Clearance = PillowClearance(Pillow, ToWorld.TransformPosition(Wrist),
                6.0 * Scale, 2.8 * Scale, 6.0 * Scale);
            if (Clearance > UE_KINDA_SMALL_NUMBER)
            {
                const FVector Raise = ToWorld.InverseTransformVector(Pillow.Up * FMath::Min(Clearance, 12.0 * Scale));
                const FVector Pole = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
                SolveLimb(Pose, Arm, Wrist + Raise * Activity.BedSupport, Pole);
            }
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

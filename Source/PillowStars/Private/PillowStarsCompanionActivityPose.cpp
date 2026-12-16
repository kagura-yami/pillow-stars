#include "PillowStarsCompanion.h"

#include "Math/RotationMatrix.h"

namespace
{
// A greeting has a broad first sweep, a shorter return and a little release.
// Sample this same path at successive delays along the arm.
double GreetingBeat(double Time)
{
    // Unwind the wrist on the lift, then carry the smaller second beat
    // slightly past centre. Each reversal has zero angular velocity.
    return -0.25 * FMath::SmoothStep(0.08, 0.29, Time)
        + 1.25 * FMath::SmoothStep(0.29, 0.62, Time)
        - 1.76 * FMath::SmoothStep(0.62, 0.91, Time)
        + 1.36 * FMath::SmoothStep(0.91, 1.17, Time)
        - 0.87 * FMath::SmoothStep(1.17, 1.40, Time)
        + 0.27 * FMath::SmoothStep(1.40, 1.67, Time);
}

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
    const bool bInTransfer = TransferClip != INDEX_NONE && TransferPhase > 0.0 && TransferPhase < 1.0;
    if ((bInTransfer || FMath::Abs(BedShoulderLead) > 0.001) && Pose.IsValidIndex(SpineIndex)
        && Pose.IsValidIndex(ChestIndex) && Pose.IsValidIndex(NeckIndex) && Pose.IsValidIndex(HipsIndex))
    {
        // Follow the measured shoulder/pelvis separation before mirroring.
        // Preserve the captured hand contacts as the ribs turn over the hips.
        const FVector Axis = (Pose[HipsIndex].GetLocation() - Pose[NeckIndex].GetLocation()).GetSafeNormal();
        FTransform Hands[2];
        for (int32 Side = 0; Side < 2; ++Side)
        {
            if (Arms[Side].IsValid()) { Hands[Side] = Pose[Arms[Side].End]; }
        }
        const double Lead = FMath::DegreesToRadians(BedShoulderLead);
        RotateJoint(Pose, SpineIndex, FQuat(Axis, 0.58 * Lead));
        RotateJoint(Pose, ChestIndex, FQuat(Axis, 0.42 * Lead));
        RotateJoint(Pose, NeckIndex, FQuat(Axis, -0.26 * Lead));
        if (bInTransfer) { ApplyTransferFollowThrough(Pose); }
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Arm = Arms[Side];
            if (!Arm.IsValid()) { continue; }
            const FVector Target = Hands[Side].GetLocation();
            const double Gather = Side == 1 && TransferClip == 1 ? FMath::SmoothStep(0.0, 0.12, TransferPhase)
                * (1.0 - FMath::SmoothStep(0.29, 0.49, TransferPhase)) : 0.0;
            const double Hold = (1.0 - Gather) * (1.0 - FMath::SmoothStep(4.0, 17.0, Target.Z));
            if (Hold <= 0.0) { continue; }
            const FQuat Orientation = FQuat::Slerp(Pose[Arm.End].GetRotation(), Hands[Side].GetRotation(), Hold);
            const FVector Pole = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
            SolveLimb(Pose, Arm, FMath::Lerp(Pose[Arm.End].GetLocation(), Target, Hold), Pole);
            RotateJoint(Pose, Arm.End, Orientation * Pose[Arm.End].GetRotation().Inverse());
        }
        if (TransferClip == 0 && TransferPhase > 0.38)
        {
            // Once loaded, turn the elbow out around the planted wrist.
            // Let the two palms release separately as the back reaches the
            // bed. Otherwise the final baked palm keys bend the hands back
            // against the forearms just before they settle by the hips.
            const double T = TransferPhase;
            const double End = 1.0 - FMath::SmoothStep(0.975, 1.0, T);
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FLimb& Arm = Arms[Side];
                if (!Arm.IsValid()) { continue; }
                const FVector Shoulder = Pose[Arm.Upper].GetLocation();
                const FTransform Wrist = Pose[Arm.End];
                const FVector Hand = Wrist.GetLocation();
                const double Weight = End * (Side ? FMath::SmoothStep(0.70, 0.90, T) : FMath::SmoothStep(0.45, 0.71, T));
                if (Weight > 0.0)
                {
                    const FVector Elbow = Pose[Arm.Lower].GetLocation();
                    const FVector Out = Side ? FVector(0.0, 1.0, -0.30)
                        : FMath::Lerp(FVector(-1.0, 0.08, -0.22), FVector(0.0, -1.0, -0.30), FMath::SmoothStep(0.61, 0.86, T));
                    SolveLimb(Pose, Arm, Hand, ReachPole(Shoulder, Elbow, Hand, Hand, Out, Weight));
                    RotateJoint(Pose, Arm.End, Wrist.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
                }

                const FVector Forearm = (Hand - Pose[Arm.Lower].GetLocation()).GetSafeNormal();
                const double Plant = Side ? FMath::SmoothStep(0.54, 0.67, T) : 1.0;
                const double Release = FMath::SmoothStep(0.79, 0.94, T);
                // Carry the fingertips around with the forearm rather than
                // twisting against a fixed compass bearing. At a vertical
                // plant the heel of the palm rolls toward the foot of the bed.
                const FVector AlongSheet(Forearm.X + (Side ? 0.32 : 0.0), Forearm.Y, 0.0);
                const FVector Slide = FMath::Lerp(AlongSheet.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector),
                    FVector(1.0, Side ? 0.14 : -0.14, 0.0), Release);
                const FVector Fingers = FMath::Lerp(Forearm, Slide, Plant);
                const FVector Normal = FMath::Lerp(FVector::ForwardVector, FVector::UpVector, Plant);
                const double Follow = (Side ? FMath::SmoothStep(0.38, 0.47, T) : FMath::SmoothStep(0.38, 0.56, T))
                    * (1.0 - FMath::SmoothStep(0.924, 1.0, T));
                AimActivityHand(Pose, Side, Fingers, Normal, Follow);
            }
        }
    }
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
    if (!Pose.IsValidIndex(Arm.Extension) || !Pose.IsValidIndex(Arm.End) || Weight <= 0.0)
    {
        return;
    }
    const int32 Index = IndexFingerBones[Side];
    const int32 Little = LittleFingerBones[Side];
    const FVector OriginalForward = Pose[Arm.Extension].GetLocation() - Pose[Arm.End].GetLocation();
    if (OriginalForward.IsNearlyZero() || FingerDirection.IsNearlyZero()) { return; }
    if (!Pose.IsValidIndex(Index) || !Pose.IsValidIndex(Little))
    {
        const FQuat Turn = FQuat::FindBetweenVectors(OriginalForward, FingerDirection);
        RotateJoint(Pose, Arm.End, FQuat::Slerp(FQuat::Identity, Turn, Weight));
        return;
    }

    const FVector RestForward = ReferencePose[Arm.Extension].GetLocation() - ReferencePose[Arm.End].GetLocation();
    const FVector RestAcross = ReferencePose[Index].GetLocation() - ReferencePose[Little].GetLocation();
    const double NormalSign = FVector::CrossProduct(RestForward, RestAcross).Z < 0.0 ? -1.0 : 1.0;
    const FVector OriginalAcross = Pose[Index].GetLocation() - Pose[Little].GetLocation();
    const FVector OriginalDorsal = FVector::CrossProduct(OriginalForward, OriginalAcross) * NormalSign;
    const FQuat From = FRotationMatrix::MakeFromXZ(OriginalForward, OriginalDorsal).ToQuat();
    const FQuat To = FRotationMatrix::MakeFromXZ(FingerDirection, Dorsal).ToQuat();
    RotateJoint(Pose, Arm.End, FQuat::Slerp(FQuat::Identity, To * From.Inverse(), Weight));
}

void UPillowStarsCompanionRig::ApplyGesture(TArray<FTransform>& Pose) const
{
    const auto RollShoulder = [&](double Raise, double Reach)
    {
        // Only move a real clavicle. Some imported armatures attach the
        // upper arm straight to the chest, which must keep its own pose.
        static const FName ClavicleName(TEXT("J_Bip_R_Shoulder"));
        const int32 Joint = Parents[Arms[1].Upper];
        if (Pose.IsValidIndex(Joint) && GetBoneIndex(ClavicleName) == Joint)
        {
            RotateJoint(Pose, Joint, FQuat(FVector::UpVector, -FMath::DegreesToRadians(Reach))
                * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Raise)));
        }
    };
    if (GestureWave > UE_KINDA_SMALL_NUMBER)
    {
        const FLimb& Arm = Arms[1];
        if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.End))
        {
            return;
        }

        // Lead with the elbow on the way up. The hand folds back toward the
        // lap on a different arc, with the elbow still out beside the ribs.
        const double Lift = GestureWave;
        const double Arc = Lift * (1.0 - Lift);
        const double Lowering = FMath::SmoothStep(1.27, 1.62, GesturePhase);
        const double ShoulderWeight = Lift + (0.60 + 0.12 * Lowering) * Arc;
        const double ForearmWeight = Lift - (0.24 + 0.19 * Lowering) * Arc;
        const double Cuff = CuffClearance / 5.5;
        const double Energy = 0.89 + 0.11 * FMath::Sin(ActivityPose.Clock * 0.52);
        const double Beat = GesturePhase + 0.08 * (Energy - 0.89);
        const double Lead = Energy * GreetingBeat(Beat + 0.085);
        const double Swing = Energy * GreetingBeat(Beat);
        const double Flick = Energy * GreetingBeat(Beat - 0.078);
        const FVector Upper = (Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation()).GetSafeNormal();
        const FVector Forearm = (Pose[Arm.End].GetLocation() - Pose[Arm.Lower].GetLocation()).GetSafeNormal();
        // Raise the shoulder before the hand leaves the lap. Settle the
        // shoulder as the first wave ends instead of holding it at its peak.
        const double Settle = FMath::SmoothStep(0.54, 1.23, Beat);
        RollShoulder((9.5 - 6.5 * Settle) * Lift + 11.0 * Arc,
            (6.0 + 2.6 * Lead) * Lift + 10.0 * Arc * (1.0 - Lowering));
        const FVector RaisedUpper = FVector(0.30 + 0.083 * Lead - 0.075 * Lowering,
            0.47 + (0.17 + 0.67 * Lowering) * Arc, -0.88 - 0.03 * Lowering).GetSafeNormal();
        const FQuat ShoulderTurn = FQuat::Slerp(FQuat::Identity,
            FQuat::FindBetweenNormals(Upper, RaisedUpper), ShoulderWeight);
        AimJoint(Pose, Arm.Upper, Arm.Lower, ShoulderTurn.RotateVector(Upper));

        // Keep the wrist over the elbow rather than extending a straight arm.
        // On long sleeves bring the fingers closer to vertical to clear the cuff.
        const FVector RaisedForearm = FVector(0.32 + 0.03 * Swing + 0.07 * Lowering,
            0.302 - 0.022 * Cuff, 0.91).GetSafeNormal().RotateAngleAxis(3.9 * Swing, FVector::ForwardVector);
        const FQuat ForearmLift = FQuat::Slerp(FQuat::Identity,
            FQuat::FindBetweenNormals(Forearm, RaisedForearm), ForearmWeight);
        const FVector LiftedForearm = ForearmLift.RotateVector(Forearm);
        AimJoint(Pose, Arm.Lower, Arm.End, LiftedForearm);
        const double WaveAngle = 3.0 + Cuff + (12.0 - Cuff) * Flick + (6.0 - 18.0 * Lowering) * Arc;
        const FVector Fingers = LiftedForearm.RotateAngleAxis(WaveAngle, FVector::ForwardVector);
        const FVector Dorsal(-1.0, 0.16 * Swing + 0.06, -0.11 * Flick);
        AimActivityHand(Pose, 1, Fingers, Dorsal, Lift - (0.55 - 0.76 * Lowering) * Arc);

        // The little and ring fingers uncurl last and soften first. Work in the
        // actual hand plane so the curl follows the wrist as the palm turns over.
        if (!Pose.IsValidIndex(Arm.Extension) || !Pose.IsValidIndex(IndexFingerBones[1])
            || !Pose.IsValidIndex(LittleFingerBones[1])) { return; }
        const int32 Bases[] = {IndexFingerBones[1], Arm.Extension, RightRingIndex, LittleFingerBones[1]};
        const FVector RestForward = ReferencePose[Arm.Extension].GetLocation() - ReferencePose[Arm.End].GetLocation();
        const FVector RestAcross = ReferencePose[Bases[0]].GetLocation() - ReferencePose[Bases[3]].GetLocation();
        const double CurlSign = RestForward.Cross(RestAcross).Z < 0.0 ? -1.0 : 1.0;
        const FVector Across = (Pose[Bases[0]].GetLocation() - Pose[Bases[3]].GetLocation()).GetSafeNormal() * CurlSign;
        if (Across.IsNearlyZero()) { return; }
        const FVector Fan = Across.Cross(Pose[Arm.Extension].GetLocation() - Pose[Arm.End].GetLocation()).GetSafeNormal();
        if (Fan.IsNearlyZero()) { return; }
        for (int32 Digit = 0; Digit < 4; ++Digit)
        {
            const int32 Base = Bases[Digit];
            if (!Pose.IsValidIndex(Base)) { continue; }
            const double Delay = 0.043 * Digit;
            const double Open = FMath::SmoothStep(0.19 + Delay, 0.49 + Delay, Beat)
                * (1.0 - FMath::SmoothStep(1.56 - Delay, 1.89 - Delay, Beat));
            const double Follow = Flick - Energy * GreetingBeat(Beat - 0.12 - Delay * 0.5);
            const double Curl = Lift * (1.0 + Digit * 1.3 + (1.0 - Open) * (9.0 + Digit * 2.5) + 5.0 * Follow * Follow);
            const double Spread = Lift * ((1.5 - Digit) * (3.8 * Open - 1.8) + 1.4 * Follow);
            RotateJoint(Pose, Base, FQuat(Fan, FMath::DegreesToRadians(Spread)) * FQuat(Across, FMath::DegreesToRadians(Curl)));
            for (const int32 Joint : Subtrees[Base])
            {
                if (Parents[Joint] == Base)
                {
                    RotateJoint(Pose, Joint, FQuat(Across, FMath::DegreesToRadians(Curl * 0.74)));
                    break;
                }
            }
        }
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
    const double Release = FMath::SmoothStep(1.08, 1.58, GesturePhase);
    RollShoulder(14.0 * Lift + 12.0 * Arc, 3.0 * Lift + 12.0 * Arc * (1.0 - Release));
    const FVector RaisedUpper = FVector(0.10 + 0.42 * Release * Arc, 0.52, 0.85).GetSafeNormal();
    const FVector RaisedLower = FVector(0.09, -0.22 + (1.8 - 0.85 * Release) * Arc, 0.97).GetSafeNormal();
    const FQuat RaiseUpper = FQuat::Slerp(FQuat::Identity,
        FQuat::FindBetweenNormals(Upper, RaisedUpper), Lift - 0.15 * Arc);
    AimJoint(Pose, Arm.Upper, Arm.Lower, RaiseUpper.RotateVector(Upper));
    const FQuat RaiseForearm = FQuat::Slerp(FQuat::Identity,
        FQuat::FindBetweenNormals(Lower, RaisedLower), Lift + 0.26 * Arc);
    const FVector Forearm = RaiseForearm.RotateVector(Lower);
    AimJoint(Pose, Arm.Lower, Arm.End, Forearm);
    AimActivityHand(Pose, 1, Forearm.RotateAngleAxis(10.0 * Bend, FVector::ForwardVector),
        FVector(0.25, 1.0, 0.0), Lift - 0.32 * Arc);
}

bool UPillowStarsCompanionRig::HasInvitationClearance(const FVector& WorldPoint) const
{
    if (TailSegments.IsEmpty()) { return true; }
    const auto& Pose = GetComponentSpaceTransforms();
    const FVector Target = GetComponentTransform().InverseTransformPosition(WorldPoint);
    const double Side = Target.Y < 0.0 ? -1.0 : 1.0;
    // Check the whole sweep of a sleeved forearm. A clear palm alone can still
    // leave the tail between wrist and elbow. Try the other seat before moving.
    const FVector Base = Target + FVector(4.0, -3.0 * Side, 2.5);
    const FVector Top = Target + FVector(-10.0, -10.0 * Side, 26.0);
    for (int32 Bone : TailSegments)
    {
        const int32 Parent = Parents[Bone];
        if (!Pose.IsValidIndex(Bone) || !Pose.IsValidIndex(Parent)) { return false; }
        FVector A, B;
        FMath::SegmentDistToSegmentSafe(Base, Top, Pose[Bone].GetLocation(), Pose[Parent].GetLocation(), A, B);
        if (FVector::DistSquared(A, B) < FMath::Square(16.0 + CuffClearance * 0.45)) { return false; }
    }
    return true;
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
    }
    if (!Activity.EyeAim.IsNearlyZero(0.02) && Activity.Reading <= 0.0 && Activity.BedSupport <= 0.0
        && ReferencePose.IsValidIndex(HeadIndex))
    {
        const FQuat Frame = Pose[HeadIndex].GetRotation() * ReferencePose[HeadIndex].GetRotation().Inverse();
        const FQuat Look = Frame * Activity.EyeAim.Quaternion() * Frame.Inverse();
        for (const int32 Eye : EyeIndices) { RotateJoint(Pose, Eye, Look); }
    }

    if (FMath::Abs(Activity.RestTurn) > 0.01 && Pose.IsValidIndex(NeckIndex))
    {
        const FVector Axis = (Pose[HeadIndex].GetLocation() - Pose[NeckIndex].GetLocation()).GetSafeNormal();
        if (!Axis.IsNearlyZero()) { RotateJoint(Pose, HeadIndex, FQuat(Axis, FMath::DegreesToRadians(Activity.RestTurn))); }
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
    RotateJoint(Pose, SpineIndex, FQuat(TipAxis, FMath::DegreesToRadians(16.0 * Lean)));
    RotateJoint(Pose, ChestIndex, FQuat(TipAxis, FMath::DegreesToRadians(8.0 * Lean)));
    RotateJoint(Pose, HeadIndex, FQuat(TipAxis, FMath::DegreesToRadians(-15.0 * Lean)));
    if (bRest && Lean > UE_KINDA_SMALL_NUMBER)
    {
        // Unload the far hand before leaning. The thigh stays under the skirt,
        // so sliding straight across to the middle would bury the entire cuff.
        const double Unload = FMath::SmoothStep(0.0, 0.82, Lean);
        const double LiftToKnee = FMath::Max(2.5, 20.0 + CuffClearance * 0.77 - Lap.GetLocation().Z);
        const FVector Support = Lap.GetLocation() + FVector(3.7, Sign * 2.8, 0.0) * Lean
            + FVector::UpVector * (LiftToKnee * Unload + 2.2 * FMath::Sin(UE_DOUBLE_PI * Unload));
        const FVector Pole = ReachPole(Pose[RestArm.Upper].GetLocation(), Pose[RestArm.Lower].GetLocation(),
            Pose[RestArm.End].GetLocation(), Support, FVector(-0.3, -Sign, -0.4), Lean);
        SolveLimb(Pose, RestArm, Support, Pole);
        RotateJoint(Pose, RestArm.End, Lap.GetRotation() * Pose[RestArm.End].GetRotation().Inverse());
        AimActivityHand(Pose, 1 - Side, FVector(0.86, Sign * 0.46, -0.32), FVector::UpVector, Unload);
    }
    if (Reach <= UE_KINDA_SMALL_NUMBER) { return; }

    // A relaxed pat leads with the finger pads, not a right-angle weight-bearing wrist.
    const double WristHeight = 3.25 + 0.29 * CuffClearance;
    // The approach lands the first pat. Lift once for the second, then leave
    // the palm on the seat briefly before bringing the arm back over the skirt.
    const double Lift = FMath::SmoothStep(0.96, 1.21, Time) * (1.0 - FMath::SmoothStep(1.21, 1.43, Time));
    const double Drift = FMath::SmoothStep(1.04, 1.44, Time);
    const FVector PalmGoal = Contact + FVector(3.4 + 0.70 * Drift, -Sign * (3.2 + 0.6 * Drift), WristHeight + 4.8 * Lift);
    const FVector Wrist = Pose[Arm.End].GetLocation();
    const FVector Goal = FMath::Lerp(Wrist, PalmGoal, Reach)
        + FVector(3.0, Sign * 4.0, 6.2) * (4.0 * Reach * (1.0 - Reach));
    // The elbow folds back, keeping the forearm diagonally above the palm.
    // A lateral pole puts the elbow outside the hand and reverses the wrist.
    const FVector Pole = ReachPole(Pose[Arm.Upper].GetLocation(), Pose[Arm.Lower].GetLocation(), Wrist, Goal,
        FVector(-1.0, -0.10 * Sign, -0.30), Reach);
    SolveLimb(Pose, Arm, Goal, Pole);
    // A loose wrist lets the fingertips leave the cushion after the palm.
    const double Lag = FMath::SmoothStep(1.04, 1.19, Time) * (1.0 - FMath::SmoothStep(1.19, 1.37, Time));
    const FVector Forearm = Pose[Arm.End].GetLocation() - Pose[Arm.Lower].GetLocation();
    const FVector Along = Forearm.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.75, 0.66 * Sign, 0.0));
    const FVector Direction = FMath::Lerp(Along, FVector(0.76, 0.65 * Sign, 0.0), 0.34).GetSafeNormal();
    const double Slope = (WristHeight - 0.8) / 13.5 + 0.14 * Lag + 0.34 * (1.0 - Reach);
    AimActivityHand(Pose, Side, Direction - FVector::UpVector * Slope, FVector::UpVector, Reach);
}

void UPillowStarsCompanionRig::ApplyPillowSupport(TArray<FTransform>& Pose) const
{
    const FPillowCompanionActivityPose& Activity = ActivityPose;
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(ChestIndex) || (Activity.BedSupport <= UE_KINDA_SMALL_NUMBER && Activity.Reading <= UE_KINDA_SMALL_NUMBER))
    {
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    // Sweep the lower forearm along the sheet, pivoting about the elbow.
    // The baked IK has two possible solutions as the wrist crosses in front
    // of the shoulder. Use one continuous arc for both directions of travel.
    const int32 SideIndex = BedMirror > 0.5 ? 1 : 0;
    const FLimb& LowerArm = Arms[SideIndex];
    const bool bRolling = TransferClip == 1;
    const double Contact = bRolling ? FMath::SmoothStep(0.18, 0.32, TransferPhase) : Activity.SideSupport;
    if (Contact > UE_KINDA_SMALL_NUMBER && LowerArm.IsValid() && Pose.IsValidIndex(LowerArm.Extension))
    {
        const FVector Shoulder = Pose[LowerArm.Upper].GetLocation();
        const FVector Elbow = Pose[LowerArm.Lower].GetLocation();
        const FVector Wrist = Pose[LowerArm.End].GetLocation();
        const double Sign = SideIndex ? -1.0 : 1.0;
        const double Arc = bRolling ? FMath::SmoothStep(0.30, 0.84, TransferPhase) : 1.0;
        const double ElbowHeight = 5.2 + (bRolling ? 3.3 * (1.0 - FMath::SmoothStep(0.30, 0.51, TransferPhase)) : 0.0);
        const auto Link = [Sign](double Length, double Height, double Yaw)
        {
            const double Dz = FMath::Clamp(Height, -0.97 * Length, 0.97 * Length);
            const double Radius = FMath::Sqrt(FMath::Max(0.0, Length * Length - Dz * Dz));
            const double Angle = FMath::DegreesToRadians(Sign * Yaw);
            return FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Dz);
        };
        const FVector Upper = Link(FVector::Distance(Elbow, Shoulder), ElbowHeight - Shoulder.Z, -30.0);
        const FVector Forearm = Link(FVector::Distance(Wrist, Elbow), 1.5 + 4.1 * Arc + 7.0 * FMath::Sin(UE_PI * Arc),
            -2.0 - 161.0 * Arc);
        SolveLimb(Pose, LowerArm, FMath::Lerp(Wrist, Shoulder + Upper + Forearm, Contact),
            FMath::Lerp(Elbow - Shoulder, Upper, Contact));
        // Set the palm before the arm bends through 90 degrees, so an
        // almost-opposite wrist rotation cannot flip the shortest-path blend.
        const FVector Fingers = Forearm.GetSafeNormal2D() - FVector::RightVector * (0.23 * Sign * Arc)
            - FVector::UpVector * 0.045;
        AimActivityHand(Pose, SideIndex, Fingers, FVector::UpVector, Contact);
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
        // Keep the wrists low as the chest lifts off the mattress. The head joint
        // sits roughly 10 cm behind the face in this pose. Leave room for the
        // forehead, the near edge of the book and a page standing upright.
        const double WristZ = (Pose[Arms[0].End].GetLocation().Z + Pose[Arms[1].End].GetLocation().Z) * 0.5;
        RotateJoint(Pose, SpineIndex, FQuat(Across, FMath::DegreesToRadians(-10.0 * Activity.Reading)));
        RotateJoint(Pose, NeckIndex, FQuat(Across, FMath::DegreesToRadians(-16.0 * Activity.Reading)));
        const FVector Head = Pose[HeadIndex].GetLocation();
        FVector Book = Head + Ahead * 27.5;
        Book.Z = WristZ + 2.6;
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
        // Read in short fixations, return to the next line, then follow a turning page.
        const double Line = FMath::Frac(Activity.ReadingTime / 1.48);
        const double Sweep = 0.31 * FMath::SmoothStep(0.05, 0.16, Line)
            + 0.36 * FMath::SmoothStep(0.30, 0.42, Line) + 0.33 * FMath::SmoothStep(0.58, 0.71, Line)
            - FMath::SmoothStep(0.86, 1.0, Line);
        const double Turn = Activity.PageTurn;
        const double Follow = FMath::SmoothStep(0.0, 0.17, Turn) * (1.0 - FMath::SmoothStep(0.83, 1.0, Turn));
        const double PageYaw = 5.5 - 11.0 * FMath::SmoothStep(0.12, 0.89, Turn);
        const double GazeYaw = FMath::Lerp(5.0 * Sweep - 2.5, PageYaw, Follow);
        const FQuat BookAxes = FRotationMatrix::MakeFromXZ(ReadDirection, FVector::UpVector).ToQuat();
        const FQuat ReadRotation = BookAxes * FRotator(0.0, Follow * PageYaw * 0.35, 0.0).Quaternion()
            * ReferencePose[HeadIndex].GetRotation();
        RotateJoint(Pose, HeadIndex, FQuat::Slerp(FQuat::Identity,
            ReadRotation * Pose[HeadIndex].GetRotation().Inverse(), Activity.Reading));
        const FQuat Tracking(BookAxes.GetAxisZ(), FMath::DegreesToRadians(GazeYaw * Activity.Reading));
        for (const int32 Eye : EyeIndices)
        {
            if (Pose.IsValidIndex(Eye)) { RotateJoint(Pose, Eye, Tracking); }
        }

        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Arm = Arms[Side];
            const double Sign = Side == 0 ? -1.0 : 1.0;
            // The prop is attached to the midpoint of the wrists. Keep both wrists
            // planted, flick the right edge and catch the paper with the left hand.
            const double Touch = Side == 1
                ? FMath::SmoothStep(0.0, 0.18, Turn) * (1.0 - FMath::SmoothStep(0.23, 0.52, Turn))
                : FMath::SmoothStep(0.56, 0.77, Turn) * (1.0 - FMath::SmoothStep(0.84, 1.0, Turn));
            const FVector Grip = Book + Across * (Sign * (14.2 + 0.30 * CuffClearance));
            const FVector BentElbow = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
            const FVector ElbowDirection = BentElbow.GetSafeNormal() + Across * (Sign * 0.26) - FVector::UpVector * 0.42;
            const FVector Goal = FMath::Lerp(Pose[Arm.End].GetLocation(), Grip, Activity.Reading);
            SolveLimb(Pose, Arm, Goal, ReachPole(Pose[Arm.Upper].GetLocation(), Pose[Arm.Lower].GetLocation(),
                Pose[Arm.End].GetLocation(), Goal, ElbowDirection, Activity.Reading));
            // Sweep around the outer edge before lifting the corner. Raising all
            // four fingertips straight up would drive them through the paper.
            const double Lift = FMath::SmoothStep(0.56, 1.0, Touch);
            AimActivityHand(Pose, Side, Ahead * (0.30 + 0.66 * Touch) - Across * (Sign * (0.94 - 0.76 * Touch))
                + FVector::UpVector * (0.10 + 0.19 * Lift),
                FVector::UpVector + Across * (Sign * 0.23), Activity.Reading);
            if (Touch > 0.0 && Pose.IsValidIndex(IndexFingerBones[Side]))
            {
                RotateJoint(Pose, IndexFingerBones[Side], FQuat(Ahead,
                    FMath::DegreesToRadians(-Sign * 10.0 * Lift * Activity.Reading)));
            }
        }
    }
}

void UPillowStarsCompanionRig::ApplyComfort(TArray<FTransform>& Pose) const
{
    const double Weight = Reply.Weight();
    if (Weight <= 0.0 || bBodyLying || Entrance || bProtectSupport) { return; }
    const bool bHug = Reply.Kind == EReply::Hug;
    const double Sign = Reply.Side == 0 ? -1.0 : 1.0;
    const double T = Reply.Age;
    const double Settle = FMath::SmoothStep(1.20, 1.70, T) - FMath::SmoothStep(1.70, 2.45, T);
    // Acknowledge a lower visitor with a nod, or rest the chin to the side of the hug.
    // The pelvis and the collision solver's correction stay untouched.
    const double Look = Weight * (bHug ? 10.5 : 16.0 + 4.5 * Settle);
    RotateJoint(Pose, NeckIndex, FRotator(-0.44 * Look, 0.0, 0.0).Quaternion());
    RotateJoint(Pose, HeadIndex, FRotator(-0.56 * Look, 4.0 * Weight * Sign,
        Weight * Sign * (bHug ? -6.0 : 2.5)).Quaternion());

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Arm = Arms[Side];
        if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.Extension)) { continue; }
        const bool bNear = Side == Reply.Side;
        const FVector Out(0.0, Side == 0 ? -1.0 : 1.0, 0.0);
        const FTransform Rest = Pose[Arm.End];
        const FVector Wrist = Rest.GetLocation();
        const FVector Shoulder = Pose[Arm.Upper].GetLocation();
        const FVector Elbow = Pose[Arm.Lower].GetLocation();
        const double Palm = 0.65 * FVector::Dist(Wrist, Pose[Arm.Extension].GetLocation());
        const double Reach = bNear ? Weight : FMath::SmoothStep(0.15, 1.0, Reply.Blend);
        const double Arc = 4.0 * Reach * (1.0 - Reach);
        FVector Fingers, Dorsal, Target;
        if (bHug)
        {
            // Reach around the outside in two staggered arcs. Keep the wrists below
            // eye level, with room for the headset and a loose sleeve on both sides.
            Fingers = (FVector(1.0, 0.0, bNear ? 0.42 : 0.16) - 0.23 * Out).GetSafeNormal();
            Dorsal = Out + FVector::UpVector * 0.20;
            const double Back = bNear ? 7.5 : 4.0;
            const double Height = bNear ? -3.8 + 1.2 * Settle : -10.0;
            Target = Reply.Eye + FVector(Back, 0.0, Height) + Out * (17.5 - 1.2 * Settle);
        }
        else
        {
            // Leave the middle clear. The nearer palm rises a little, then comes
            // to rest beside the visitor on the outer thigh as the nod settles.
            const double Lift = bNear ? 3.6 * (FMath::SmoothStep(0.98, 1.50, T)
                - FMath::SmoothStep(1.50, 1.98, T)) : 0.0;
            Fingers = (FVector(1.0, 0.0, -0.44) + 0.28 * Out).GetSafeNormal();
            Dorsal = FVector::UpVector + Out * 0.45;
            const double Width = FMath::Max(21.0, (Reply.Eye | Out) + 16.0);
            Target = FVector(Wrist.X + Palm - 3.5, 0.0, Wrist.Z + Lift) + Out * Width;
        }
        const FVector Goal = FMath::Lerp(Wrist, Target - Palm * Fingers, Reach)
            + Arc * (Out * (bHug ? 9.5 : 2.4) + FVector::UpVector * (bHug ? 3.0 : 2.5));
        const FVector Pole = Out * 0.70 + FVector(-0.54, 0.0, -1.0);
        SolveLimb(Pose, Arm, Goal, ReachPole(Shoulder, Elbow, Wrist, Goal, Pole, Reach));
        RotateJoint(Pose, Arm.End, Rest.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
        AimActivityHand(Pose, Side, Fingers, Dorsal, Reach);
    }
}

void UPillowStarsCompanionRig::ApplyCaress(TArray<FTransform>& Pose) const
{
    const double Reach = GetCaressWeight();
    if (Reach <= 0.0 || bBodyLying || Entrance || bProtectSupport) { return; }
    const int32 Side = Reply.Side;
    const FLimb& Arm = Arms[Side];
    if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.Extension)) { return; }

    const double Sign = Side == 0 ? -1.0 : 1.0;
    const FTransform Rest = Pose[Arm.End];
    const FVector Wrist = Rest.GetLocation();
    const FVector Shoulder = Pose[Arm.Upper].GetLocation();
    const FVector Elbow = Pose[Arm.Lower].GetLocation();
    const double PalmLength = FVector::Dist(Wrist, Pose[Arm.Extension].GetLocation());
    const double Time = Reply.Age;
    // Trace the crown in two unequal passes, lifting slightly to reset for the second one.
    const double Pass = FMath::SmoothStep(0.87, 1.98, Time);
    const double Reset = Reply.bShort ? 0.0 : FMath::SmoothStep(1.98, 2.50, Time);
    const double Finish = Reply.bShort ? 0.0 : FMath::SmoothStep(2.50, 3.50, Time);
    const double Sweep = 3.1 - 6.2 * Pass + 5.3 * Reset - 4.6 * Finish;
    const double Lift = 1.45 * 4.0 * Reset * (1.0 - Reset);

    // Use the actual HMD up vector. Bias toward the exposed upper side of the head when lying down.
    const FVector Out(0.0, Sign, 0.0);
    const FVector Top = (FVector::UpVector + Reply.Crown * 0.53 + Out * 0.07).GetSafeNormal();
    const FVector Along = FVector::VectorPlaneProject(FVector::ForwardVector - Out * 0.78, Top)
        .GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    const FVector Normal = (Top + Along * (Sweep / 11.65)).GetSafeNormal();
    const FVector Fingers = FVector::VectorPlaneProject(Along, Normal).GetSafeNormal();
    const FVector Contact = Reply.Eye + Normal * (11.65 + Lift);
    const FVector WristTarget = Contact - Fingers * (0.65 * PalmLength);
    const double Arc = 4.0 * Reach * (1.0 - Reach);
    const FVector Goal = FMath::Lerp(Wrist, WristTarget, Reach) + Arc * (Out * 8.0 + FVector::UpVector * 10.5);
    const FVector Pole = ReachPole(Shoulder, Elbow, Wrist, Goal, Out + FVector(0.03, 0.0, -0.55), Reach);
    SolveLimb(Pose, Arm, Goal, Pole);
    RotateJoint(Pose, Arm.End, Rest.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
    AimActivityHand(Pose, Side, Fingers, Normal, Reach - 0.13 * Arc);
}

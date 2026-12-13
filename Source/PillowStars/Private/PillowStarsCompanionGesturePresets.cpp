#include "PillowStarsCompanion.h"

void UPillowStarsCompanionRig::ApplyGesturePresets(TArray<FTransform>& Pose) const
{
    const bool bYawn = ActivityPose.Yawn > 0.0 && ActivityPose.Yawn < 1.0;
    const double Phase = bYawn ? ActivityPose.Yawn : ActivityPose.Thanks;
    if (Phase <= 0.0 || Phase >= 1.0 || !Pose.IsValidIndex(ChestIndex) || !Pose.IsValidIndex(NeckIndex)
        || !Pose.IsValidIndex(HeadIndex) || !ReferencePose.IsValidIndex(HeadIndex))
    {
        return;
    }

    const int32 Side = bYawn ? 1 : 0;
    const FLimb& Arm = Arms[Side];
    const FLimb& Other = Arms[1 - Side];
    if (!Arm.IsValid() || !Other.IsValid() || !Pose.IsValidIndex(Arm.End) || !Pose.IsValidIndex(Other.End))
    {
        return;
    }
    const auto Pulse = [this, Phase](double Start, double Peak, double Release, double End)
    {
        return ActivityPose.PresetBlend * FMath::SmoothStep(Start, Peak, Phase) * (1.0 - FMath::SmoothStep(Release, End, Phase));
    };
    const FTransform Rest = Pose[Other.End];
    const FTransform Lap = Pose[Arm.End];
    const double Reach = bYawn ? Pulse(0.025, 0.345, 0.66, 0.965) : Pulse(0.025, 0.37, 0.635, 0.965);
    const double Breath = bYawn ? Pulse(0.14, 0.48, 0.53, 0.81) : 0.0;
    const double Bow = bYawn ? Pulse(0.56, 0.78, 0.79, 1.0) : Pulse(0.12, 0.46, 0.52, 0.93);
    const double Nod = bYawn ? Pulse(0.57, 0.80, 0.81, 1.0) : Pulse(0.22, 0.52, 0.55, 1.0);
    // The hand arrives before the nod and starts lowering while the head is still settling.
    // Keep the hips planted and preserve the free hand's contact with the lap.
    RotateJoint(Pose, ChestIndex, FRotator(3.8 * Breath - (bYawn ? 2.8 : 6.2) * Bow, 2.0 * Reach, 0.0).Quaternion());
    RotateJoint(Pose, NeckIndex, FRotator(4.3 * Breath - (bYawn ? 4.2 : 7.6) * Nod,
        bYawn ? 4.0 * Reach : -2.8 * Nod, bYawn ? -3.0 * Breath : 3.0 * Bow).Quaternion());
    SolveLimb(Pose, Other, Rest.GetLocation(), Pose[Other.Lower].GetLocation() - Pose[Other.Upper].GetLocation());
    RotateJoint(Pose, Other.End, Rest.GetRotation() * Pose[Other.End].GetRotation().Inverse());
    if (Reach <= UE_KINDA_SMALL_NUMBER) { return; }

    // Follow the actual head and ribcage orientation. The seated meshes share a
    // hip height, but have different neck lengths, shoulder spans and palm sizes.
    const FQuat Basis = bYawn ? Pose[HeadIndex].GetRotation() * ReferencePose[HeadIndex].GetRotation().Inverse()
        : Pose[ChestIndex].GetRotation() * ReferencePose[ChestIndex].GetRotation().Inverse();
    const double Palm = Pose.IsValidIndex(Arm.Extension)
        ? FMath::Clamp(FVector::Distance(Pose[Arm.End].GetLocation(), Pose[Arm.Extension].GetLocation()), 5.5, 9.5)
        : 7.0;
    const FVector Shoulder = Pose[Arm.Upper].GetLocation();
    const FVector Elbow = Pose[Arm.Lower].GetLocation();
    const FVector Wrist = Pose[Arm.End].GetLocation();
    const double Length = FVector::Distance(Shoulder, Elbow) + FVector::Distance(Elbow, Wrist);
    const FVector Sternum = FMath::Lerp(Pose[ChestIndex].GetLocation(), Pose[NeckIndex].GetLocation(), 0.48);
    const FVector Contact = bYawn
        ? Pose[HeadIndex].GetLocation() + Basis.RotateVector(FVector(15.1 + 0.18 * Palm, 1.06 * Palm, -0.87 * Palm))
            + FVector(0.0, 0.20 * CuffClearance, -CuffClearance)
        : Sternum + Basis.RotateVector(FVector(15.8 + 0.15 * Palm, -1.43 * Palm, -0.6));
    const double Arc = 4.0 * Reach * (1.0 - Reach);
    // The elbow opens on the lift and falls back under the hand on the
    // return. Both arcs meet at the same contact and lap positions.
    const double Returning = FMath::SmoothStep(0.51, 0.65, Phase);
    const FVector Goal = FMath::Lerp(Lap.GetLocation(), Contact, Reach)
        + FVector((bYawn ? 0.22 : 0.16) - 0.042 * Returning,
            (bYawn ? 0.08 : -0.09) * (1.0 + 0.48 * Returning), -0.026 * Returning) * (Length * Arc);

    // Carry the initial elbow plane around the shoulder. Forcing the final
    // bend direction on the first frame would kick the elbow sideways.
    const FVector StartAxis = (Wrist - Shoulder).GetSafeNormal();
    const FVector Axis = (Goal - Shoulder).GetSafeNormal();
    const FVector OriginalBend = FVector::VectorPlaneProject(Elbow - Shoulder, StartAxis).GetSafeNormal();
    const FVector Bend = FQuat::FindBetweenNormals(StartAxis, Axis).RotateVector(OriginalBend);
    const FVector Outward = bYawn ? FVector(0.26, 0.63, -1.0) : FVector(0.45, -1.0, -0.68);
    const double ElbowWeight = Reach + (0.062 - 0.105 * Returning) * Arc;
    const FVector Pole = FMath::Lerp(Bend, FVector::VectorPlaneProject(Outward, Axis).GetSafeNormal(), ElbowWeight);
    SolveLimb(Pose, Arm, Goal, Pole);

    // Turn from the resting hand orientation, independent of the changing elbow pole.
    RotateJoint(Pose, Arm.End, Lap.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
    const FVector Fingers = Basis.RotateVector(bYawn ? FVector(0.0, -0.77, 0.64) : FVector(-0.23, 0.90, 0.38));
    const FVector Dorsal = Basis.RotateVector(bYawn ? FVector(-1.0, 0.02, 0.10) : FVector::ForwardVector);
    AimActivityHand(Pose, Side, Fingers, Dorsal, Reach - (0.11 - 0.15 * Returning) * Arc);
    if (!bYawn || !Pose.IsValidIndex(Arm.Extension)) { return; }

    // Loosely curl the fingers away from the mouth, leaving both eyes clear.
    if (Phase < 0.10 || Phase > 0.88) { return; }
    static const FName RightRing(TEXT("J_Bip_R_Ring1"));
    const int32 Bases[] = {IndexFingerBones[Side], Arm.Extension, GetBoneIndex(RightRing), LittleFingerBones[Side]};
    const FVector Along = Pose[Arm.Extension].GetLocation() - Pose[Arm.End].GetLocation();
    const FVector AxisAcross = Dorsal.Cross(Along).GetSafeNormal();
    if (AxisAcross.IsNearlyZero()) { return; }
    for (int32 Digit = 0; Digit < 4; ++Digit)
    {
        const int32 Base = Bases[Digit];
        if (!Pose.IsValidIndex(Base)) { continue; }
        const double Delay = 0.016 * Digit;
        const double Curl = Pulse(0.105 + Delay, 0.32 + Delay, 0.67 - Delay, 0.87 - Delay);
        if (Curl <= UE_KINDA_SMALL_NUMBER) { continue; }
        RotateJoint(Pose, Base, FQuat(AxisAcross, FMath::DegreesToRadians((26.0 + 4.0 * Digit) * Curl)));
        for (const int32 Next : Subtrees[Base])
        {
            if (Parents[Next] == Base)
            {
                RotateJoint(Pose, Next, FQuat(AxisAcross, FMath::DegreesToRadians(29.0 * Curl)));
                break;
            }
        }
    }
}

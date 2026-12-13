#include "PillowStarsCompanion.h"

// Phase is distance along the original stride. It stops on braking and
// continues at the same rate as the loaded foot even on a curved route.
void UPillowStarsCompanionRig::ApplyArmSwing(TArray<FTransform>& Pose, const FPillowCompanionEntrancePose& Step) const
{
    const double Walk = Step.WalkBlend;
    if (Walk <= UE_KINDA_SMALL_NUMBER) { return; }
    const double Angle = UE_TWO_PI * (Step.WalkCycle - 0.65 / 39.0);
    const double Reach = -FMath::Cos(Angle + 0.24) * Walk;
    const double Shift = FMath::Sin(Angle - 0.14) * Walk;
    const double Lift = FMath::Cos(2.0 * Angle - 0.56) * Walk;
    // The ribs lead the arm. The head counter-rotates instead of inheriting
    // the full shoulder roll and vertical nod of the walking clip.
    RotateJoint(Pose, SpineIndex, FRotator(-2.7 * Walk, 2.35 * Reach, -1.35 * Shift).Quaternion());
    RotateJoint(Pose, ChestIndex, FRotator(-1.2 * Walk + 0.65 * Lift, 1.65 * Reach, -0.90 * Shift).Quaternion());
    RotateJoint(Pose, NeckIndex, FRotator(2.5 * Walk - 1.05 * Lift, -3.65 * Reach, 2.5 * Shift).Quaternion());
    RotateJoint(Pose, HeadIndex, FRotator(0.55 * Lift, -1.2 * Shift, 0.85 * Reach).Quaternion());

    const double Elbow = -FMath::Cos(Angle - 0.34) * Walk;
    const double Wrist = -FMath::Cos(Angle - 0.73) * Walk;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Arm = Arms[Side];
        if (!Arm.IsValid()) { continue; }
        const double Sign = Side ? -1.0 : 1.0;
        // Keep the upper arm behind the forearm on the return stroke. Bend
        // the elbow most as the wrist comes through, then let the hand trail.
        RotateJoint(Pose, Arm.Upper, FRotator(-0.6 * Walk + Sign * 5.6 * Reach,
            -1.4 * Elbow, Sign * 1.4 * Walk + 0.75 * Shift).Quaternion());
        RotateJoint(Pose, Arm.Lower, FRotator(6.5 * Walk + Sign * 5.7 * Elbow,
            -1.7 * Wrist, -1.4 * Shift).Quaternion());
        RotateJoint(Pose, Arm.End, FRotator(-3.2 * Walk + Sign * 4.2 * Wrist,
            3.4 * Shift, -2.2 * Wrist).Quaternion());
    }
}

void UPillowStarsCompanionRig::ApplyTransferFollowThrough(TArray<FTransform>& Pose) const
{
    const double T = TransferPhase;
    const auto Beat = [T](double Begin, double Peak, double Release, double End)
    {
        return FMath::SmoothStep(Begin, Peak, T) * (1.0 - FMath::SmoothStep(Release, End, T));
    };
    // Use the moving torso frame. These rotations are evaluated before the
    // bed reflection, so either hand can carry the same load on the far edge.
    const FVector Down = (Pose[HipsIndex].GetLocation() - Pose[NeckIndex].GetLocation()).GetSafeNormal();
    const FQuat Trunk = Pose[ChestIndex].GetRotation() * ReferencePose[ChestIndex].GetRotation().Inverse();
    const FVector Right = FVector::VectorPlaneProject(Trunk.GetAxisY(), Down).GetSafeNormal();
    if (Down.IsNearlyZero() || Right.IsNearlyZero()) { return; }
    const auto Twist = [&](int32 Joint, const FVector& Axis, double Degrees)
    {
        if (FMath::Abs(Degrees) > 0.001)
        {
            RotateJoint(Pose, Joint, FQuat(Axis, FMath::DegreesToRadians(Degrees)));
        }
    };
    if (TransferClip == 0)
    {
        // Look down at the hand, lean into it, and keep the chin tucked
        // until the shoulders have taken the weight of the head.
        Twist(SpineIndex, Right, 3.2 * Beat(0.02, 0.14, 0.17, 0.38));
        Twist(ChestIndex, Down, 4.5 * Beat(0.05, 0.22, 0.26, 0.48));
        Twist(NeckIndex, Down, 9.5 * Beat(0.0, 0.12, 0.16, 0.33) - 4.0 * Beat(0.34, 0.53, 0.57, 0.79));
        Twist(NeckIndex, Right, 6.5 * Beat(0.02, 0.11, 0.17, 0.36) + 7.5 * Beat(0.43, 0.64, 0.70, 0.93));
        Twist(HeadIndex, Right, 3.0 * Beat(0.49, 0.69, 0.75, 0.98));

        // The free hand clears the lap while the other one is planted.
        const FLimb& Free = Arms[1];
        if (Free.IsValid())
        {
            Twist(Free.Upper, Right, -5.0 * Beat(0.07, 0.22, 0.27, 0.41));
            Twist(Free.Lower, Right, -9.0 * Beat(0.11, 0.25, 0.29, 0.43));
            Twist(Free.End, Right, 6.0 * Beat(0.16, 0.30, 0.33, 0.47));
            // When the original wrist passes over the body, the captured
            // elbow pole becomes parallel to the reach. Carry it out and up
            // through that singularity without moving the wrist.
            const double Guide = Beat(0.38, 0.48, 0.61, 0.72);
            if (Guide > 0.0)
            {
                const FTransform Hand = Pose[Free.End];
                const FVector Initial = Pose[Free.Lower].GetLocation() - Pose[Free.Upper].GetLocation();
                SolveLimb(Pose, Free, Hand.GetLocation(),
                    FMath::Lerp(Initial.GetSafeNormal(), FVector(-0.10, 1.0, -0.22), Guide));
                RotateJoint(Pose, Free.End, Hand.GetRotation() * Pose[Free.End].GetRotation().Inverse());
            }
        }
        return;
    }

    const bool bToSide = TransferClip == 1;
    const double Lead = bToSide ? 12.5 * Beat(0.09, 0.36, 0.45, 0.72) : 5.0 * Beat(0.10, 0.35, 0.39, 0.66);
    Twist(SpineIndex, Down, 0.32 * Lead);
    Twist(ChestIndex, Down, 0.68 * Lead);
    Twist(NeckIndex, Down, (bToSide ? 7.0 : 4.0) * Beat(0.025, 0.20, 0.24, 0.52) - 0.33 * Lead);
    Twist(HeadIndex, Right, (bToSide ? 3.5 : -4.0) * Beat(0.15, 0.39, 0.44, 0.72));
    if (bToSide && Arms[1].IsValid())
    {
        // Gather the upper arm before the knee drives the roll. The lower
        // palm is resolved separately against the bed after mirroring.
        Twist(Arms[1].Upper, Right, -6.0 * Beat(0.045, 0.21, 0.24, 0.44));
        Twist(Arms[1].Lower, Right, -14.0 * Beat(0.08, 0.24, 0.28, 0.48));
        Twist(Arms[1].End, Right, 9.0 * Beat(0.14, 0.28, 0.33, 0.52));
    }
}

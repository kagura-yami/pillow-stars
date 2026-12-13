#include "PillowStarsBodyPhysics.h"

namespace
{
constexpr double PhysicsStep = 0.005;
constexpr double MetersPerUnit = 0.01;
// Approximate segment masses informed by the ReflexBody skill11b mass distribution.
// The lever arms come from the current companion pose. Stiffness and travel are tuned for bed support.
constexpr double HeadNeckMass = 3.0;
constexpr double TorsoArmMass = 17.0;

double JointInertia(double Mass, double RadiusOfGyration, const FVector& LeverArm)
{
    return Mass * (FMath::Square(RadiusOfGyration) + LeverArm.SquaredLength());
}

void IntegrateJoint(FVector& Angle, FVector& Velocity, FVector Torque, double Inertia,
    double Stiffness, double Degrees, bool bYawOnly, double MaxSpeedDegrees = 36.0)
{
    if (bYawOnly)
    {
        Torque = FVector(0.0, 0.0, Torque.Z);
    }
    const double Damping = 2.05 * FMath::Sqrt(Stiffness * Inertia);
    Velocity += PhysicsStep * (Torque - Angle * Stiffness - Velocity * Damping) / Inertia;
    Velocity = Velocity.GetClampedToMaxSize(FMath::DegreesToRadians(MaxSpeedDegrees));
    const FVector Integrated = Angle + Velocity * PhysicsStep;
    // A supported pose has less travel. Ease into the tighter stop when a bed transfer begins.
    const double Limit = FMath::Max(FMath::DegreesToRadians(Degrees),
        Angle.Length() - PhysicsStep * FMath::DegreesToRadians(MaxSpeedDegrees));
    Angle = Integrated.GetClampedToMaxSize(Limit);
    if (Integrated.SquaredLength() > FMath::Square(Limit))
    {
        const FVector Outward = Angle.GetSafeNormal();
        Velocity -= Outward * FMath::Max(0.0, Velocity | Outward);
    }
}

FVector ContactForce(const FPillowBodyProbe& Probe, const FVector& Center, double Radius)
{
    const FVector Offset = Center - Probe.Center;
    const double Distance = Offset.Length();
    if (Probe.Radius <= 0.0 || Distance <= UE_SMALL_NUMBER || Distance >= Radius + Probe.Radius)
    {
        return FVector::ZeroVector;
    }
    // A tracked point can cross a surface without meeting physical resistance.
    // Saturate the spring and fade out the ill-defined normal near the centre.
    constexpr double ContactStiffness = 165.0;
    const double ForceLimit = Probe.Radius <= 1.5 ? 2.2 : 6.0;
    const double DepthMeters = (Radius + Probe.Radius - Distance) * MetersPerUnit;
    const double Load = ForceLimit * FMath::Tanh(DepthMeters * ContactStiffness / ForceLimit);
    return (Offset / Distance) * (Load * FMath::SmoothStep(0.0, Radius * 0.6, Distance));
}

// All contact positions are in world centimetres. Forces, inertia and angular integration use SI.
// Only one patch of the overlapping rib/shoulder spheres bears load at a time.
FVector ContactLoad(const FVector& Offset, double Radius, const FVector& RelativeSpeed)
{
    const double Distance = Offset.Length();
    if (Distance >= Radius || Distance < UE_SMALL_NUMBER)
    {
        return FVector::ZeroVector;
    }

    const FVector Normal = Offset / Distance;
    const double Depth = (Radius - Distance) * MetersPerUnit;
    const double Closing = RelativeSpeed | Normal;
    // Engage the dashpot over the first centimetre. No suction on separation.
    const double Load = FMath::Clamp(390.0 * Depth + 12.0 * Closing * FMath::SmoothStep(0.0, 0.01, Depth), 0.0, 22.0);
    const FVector Slip = RelativeSpeed - Normal * Closing;
    const FVector Friction = (Slip * 9.0).GetClampedToMaxSize(0.32 * Load);
    // Tracking can briefly put the probe through the sphere centre. Do not flip the load there.
    return (Normal * Load + Friction) * FMath::SmoothStep(0.0, 8.0, Distance);
}
}

bool FPillowStarsHandPressure::IsSettled() const
{
    // A passing hand can leave velocity behind even while the joint passes through neutral.
    constexpr double Tolerance = 1.0e-5;
    return SpineAngle.IsNearlyZero(Tolerance) && NeckAngle.IsNearlyZero(Tolerance)
        && SpineVelocity.IsNearlyZero(Tolerance) && NeckVelocity.IsNearlyZero(Tolerance);
}

FPillowHandDeflection FPillowStarsHandPressure::Advance(double DeltaSeconds, const FVector& SpinePivot,
    const FVector& NeckPivot, const FPillowBodySphere& Skull, const FPillowBodySphere& Chest,
    TConstArrayView<FPillowBodyProbe> Hands, bool bLying)
{
    if (IsSettled() && !Hands.ContainsByPredicate([&](const FPillowBodyProbe& Hand)
    {
        return Hand.Radius > 0.0 && (FVector::DistSquared(Hand.Center, Skull.Center) < FMath::Square(Skull.Radius + Hand.Radius)
            || FVector::DistSquared(Hand.Center, Chest.Center) < FMath::Square(Chest.Radius + Hand.Radius));
    }))
    {
        Reset();
        return {};
    }
    const FVector HeadLever = (Skull.Center - NeckPivot) * MetersPerUnit;
    const FVector ChestLever = (Chest.Center - SpinePivot) * MetersPerUnit;
    const double NeckInertia = JointInertia(HeadNeckMass, 0.095, HeadLever);
    const double SpineInertia = JointInertia(TorsoArmMass, 0.15, ChestLever)
        + JointInertia(HeadNeckMass, 0.095, (Skull.Center - SpinePivot) * MetersPerUnit);
    PendingSeconds += FMath::Clamp(DeltaSeconds, 0.0, 0.06);
    while (PendingSeconds >= PhysicsStep)
    {
        const FQuat Spine = FQuat::MakeFromRotationVector(SpineAngle);
        const FQuat Neck = FQuat::MakeFromRotationVector(NeckAngle);
        const FVector CurrentNeck = SpinePivot + Spine.RotateVector(NeckPivot - SpinePivot);
        const FVector HeadCenter = CurrentNeck + Spine.RotateVector(Neck.RotateVector(Skull.Center - NeckPivot));
        const FVector ChestCenter = SpinePivot + Spine.RotateVector(Chest.Center - SpinePivot);
        FVector OnHead = FVector::ZeroVector;
        FVector OnChest = FVector::ZeroVector;
        for (const FPillowBodyProbe& Hand : Hands)
        {
            OnHead += ContactForce(Hand, HeadCenter, Skull.Radius);
            OnChest += ContactForce(Hand, ChestCenter, Chest.Radius);
        }
        // Fingers and palms often overlap. Bound the combined load per body
        // segment after summing, so opposing contacts still balance.
        OnHead = OnHead.GetClampedToMaxSize(4.2);
        OnChest = OnChest.GetClampedToMaxSize(6.0);
        const FVector NeckTorque = ((HeadCenter - CurrentNeck) * MetersPerUnit).Cross(OnHead);
        const FVector SpineTorque = ((HeadCenter - SpinePivot) * MetersPerUnit).Cross(OnHead)
            + ((ChestCenter - SpinePivot) * MetersPerUnit).Cross(OnChest);
        IntegrateJoint(NeckAngle, NeckVelocity, Spine.UnrotateVector(NeckTorque), NeckInertia, 6.2, bLying ? 2.5 : 5.0, bLying);
        IntegrateJoint(SpineAngle, SpineVelocity, SpineTorque, SpineInertia, 48.0, bLying ? 1.0 : 2.2, bLying);
        PendingSeconds -= PhysicsStep;
    }
    if (IsSettled())
    {
        return {};
    }
    return {FQuat::MakeFromRotationVector(SpineAngle), FQuat::MakeFromRotationVector(NeckAngle)};
}

FPillowJointDeflection FPillowStarsBodyPhysics::Advance(double DeltaSeconds, const FVector& Pivot,
    const FVector& Neck, const FPillowBodySphere& Skull, TConstArrayView<FPillowBodySphere> Torso,
    const FPillowBodyProbe& Viewer, bool bLying, double Support)
{
    const auto Pose = [&]()
    {
        return FPillowJointDeflection{FQuat::MakeFromRotationVector(SpineAngle), FQuat::MakeFromRotationVector(NeckAngle)};
    };
    const double Frame = FMath::Clamp(DeltaSeconds, 0.0, 0.06);
    if (Viewer.Center.ContainsNaN() || Frame <= 0.0)
    {
        ResetViewHistory();
        return Pose();
    }
    const FVector Start = PreviousView.Get(Viewer.Center);
    PreviousView = Viewer.Center;
    const FVector Travel = Viewer.Center - Start;
    const FVector TrackedSpeed = Travel * (MetersPerUnit / Frame);
    const FVector ProbeVelocity = TrackedSpeed.GetClampedToMaxSize(1.2);
    // Only anticipate a fast, continuous approach on a direct collision course.
    // A single tracking jump or a lateral pass must not make the companion duck.
    const double SpeedSq = TrackedSpeed.SquaredLength();
    const bool bAnticipate = !bLying && SpeedSq > FMath::Square(1.0) && SpeedSq < FMath::Square(3.5);
    const FVector HeadLever = (Skull.Center - Neck) * MetersPerUnit;
    const FVector RibLever = Torso.IsEmpty() ? FVector::ZeroVector : (Torso[0].Center - Pivot) * MetersPerUnit;
    const double NeckInertia = JointInertia(HeadNeckMass, 0.095, HeadLever);
    const double SpineInertia = JointInertia(TorsoArmMass, 0.15, RibLever)
        + JointInertia(HeadNeckMass, 0.095, (Skull.Center - Pivot) * MetersPerUnit);

    PendingSeconds += Frame;
    while (PendingSeconds + 1.e-9 >= PhysicsStep)
    {
        PendingSeconds -= PhysicsStep;
        const FVector Probe = Start + Travel * FMath::Clamp(1.0 - PendingSeconds / Frame, 0.0, 1.0);
        const FPillowJointDeflection Joints = Pose();
        const FVector ToHead = Joints.Spine.RotateVector(Joints.Neck.RotateVector(HeadLever));
        const FVector HeadArm = Joints.Spine.RotateVector((Neck - Pivot) * MetersPerUnit) + ToHead;
        const FVector HeadSpeed = SpineVelocity.Cross(HeadArm) + Joints.Spine.RotateVector(NeckVelocity).Cross(ToHead);
        const FVector HeadOffset = Pivot + HeadArm / MetersPerUnit - Probe;
        double ContactRange = Skull.Radius + Viewer.Radius;
        if (bAnticipate && HeadOffset.SquaredLength() < FMath::Square(ContactRange + 24.0))
        {
            const double Closing = TrackedSpeed | HeadOffset.GetSafeNormal();
            const double MissSq = HeadOffset.SquaredLength() * FMath::Max(0.0, 1.0 - Closing * Closing / SpeedSq);
            const double Direct = 1.0 - FMath::SmoothStep(64.0, 324.0, MissSq);
            // Up to 90 ms of lead for an imminent impact, using the same spring, inertia and rate limits.
            ContactRange += 9.0 * FMath::Clamp(Closing, 0.0, 2.5) * FMath::SmoothStep(1.0, 1.9, Closing) * Direct;
        }
        const FVector OnHead = ContactLoad(HeadOffset, ContactRange, ProbeVelocity - HeadSpeed);
        FVector OnBody = FVector::ZeroVector;
        FVector BodyArm = FVector::ZeroVector;
        for (const FPillowBodySphere& Part : Torso)
        {
            const FVector Arm = Joints.Spine.RotateVector(Part.Center - Pivot);
            const FVector Load = ContactLoad(Pivot + Arm - Probe, Part.Radius + Viewer.Radius,
                ProbeVelocity - SpineVelocity.Cross(Arm * MetersPerUnit));
            if (Load.SquaredLength() > OnBody.SquaredLength())
            {
                OnBody = Load;
                BodyArm = Arm * MetersPerUnit;
            }
        }
        // A supported lap takes the load through the thighs and bed. Do not lever the ribs off the seat.
        const FVector SpineTorque = HeadArm.Cross(OnHead) + BodyArm.Cross(OnBody) * (1.0 - Support);
        const FVector NeckTorque = Joints.Spine.UnrotateVector(ToHead.Cross(OnHead));
        IntegrateJoint(NeckAngle, NeckVelocity, NeckTorque, NeckInertia, 11.5, bLying ? 3.0 : 7.0, bLying, 34.0);
        IntegrateJoint(SpineAngle, SpineVelocity, SpineTorque, SpineInertia, 79.0, bLying ? 2.5 : 6.0, bLying, 21.0);
    }
    if (SpineAngle.IsNearlyZero(1.e-5) && NeckAngle.IsNearlyZero(1.e-5)
        && SpineVelocity.IsNearlyZero(1.e-5) && NeckVelocity.IsNearlyZero(1.e-5))
    {
        SpineAngle = NeckAngle = SpineVelocity = NeckVelocity = FVector::ZeroVector;
        return {};
    }
    return Pose();
}

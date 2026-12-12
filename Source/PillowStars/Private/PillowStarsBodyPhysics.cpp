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
    double Stiffness, double Degrees, bool bYawOnly)
{
    if (bYawOnly)
    {
        Torque = FVector(0.0, 0.0, Torque.Z);
    }
    const double Damping = 1.9 * FMath::Sqrt(Stiffness * Inertia);
    Velocity += PhysicsStep * (Torque - Angle * Stiffness - Velocity * Damping) / Inertia;
    const FVector Integrated = Angle + Velocity * PhysicsStep;
    const double Limit = FMath::DegreesToRadians(Degrees);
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
    constexpr double ContactStiffness = 260.0;
    const double ForceLimit = Probe.Radius <= 1.5 ? 12.0 : 30.0;
    const double DepthMeters = (Radius + Probe.Radius - Distance) * MetersPerUnit;
    return (Offset / Distance) * FMath::Min(DepthMeters * ContactStiffness, ForceLimit);
}

FQuat LimitRotation(const FQuat& Rotation, bool bYawOnly, double MaxAngle)
{
    FVector Angles = Rotation.ToRotationVector();
    if (bYawOnly)
    {
        Angles = FVector(0.0, 0.0, Angles.Z);
    }
    return FQuat::MakeFromRotationVector(Angles.GetClampedToMaxSize(MaxAngle));
}

FVector EntryNormal(const FVector& Start, const FVector& End, double Radius)
{
    const FVector Travel = End - Start;
    const double Offset = Start.SquaredLength() - FMath::Square(Radius);
    const double LengthSquared = Travel.SquaredLength();
    const double Approach = Start | Travel;
    const double Discriminant = FMath::Square(Approach) - LengthSquared * Offset;
    if (Offset > 0.0 && LengthSquared > UE_SMALL_NUMBER && Approach < 0.0 && Discriminant >= 0.0)
    {
        const double Time = (-Approach - FMath::Sqrt(Discriminant)) / LengthSquared;
        if (Time >= 0.0 && Time <= 1.0)
        {
            return (Start + Travel * Time).GetSafeNormal();
        }
    }
    return FVector::ZeroVector;
}

void Separate(FQuat& Rotation, FVector& AngularVelocity, const FVector& Lever, const FVector& Away,
    double Depth, bool bYawOnly, double MaxAngle)
{
    FVector Axis = Lever.Cross(Away);
    if (bYawOnly)
    {
        Axis = FVector(0.0, 0.0, Axis.Z);
    }
    const double MomentArm = Axis.Length();
    if (Depth <= 0.0 || MomentArm < 0.25)
    {
        return;
    }

    Axis /= MomentArm;
    double Angle = FMath::Min(Depth / MomentArm, FMath::DegreesToRadians(15.0));
    const FVector LocalLever = Rotation.UnrotateVector(Lever);
    for (int32 Attempt = 0; Attempt < 4; ++Attempt)
    {
        const FQuat Candidate = LimitRotation(FQuat(Axis, Angle) * Rotation, bYawOnly, MaxAngle);
        const double Separation = (Candidate.RotateVector(LocalLever) - Lever) | Away;
        if (Separation > 0.0 && (Separation <= 1.25 * Depth || Attempt == 3))
        {
            Rotation = Candidate;
            AngularVelocity -= Axis * FMath::Min(AngularVelocity | Axis, 0.0);
            return;
        }
        // The linearized correction can overstep near a joint's singular direction.
        Angle *= Separation > Depth ? Depth / Separation : 0.5;
    }
}

double RemainingOverlap(const FQuat& Rotation, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres,
    const FPillowBodyProbe& Viewer)
{
    double Deepest = 0.0;
    for (const FPillowBodySphere& Sphere : Spheres)
    {
        const FVector Center = Pivot + Rotation.RotateVector(Sphere.Center - Pivot);
        Deepest = FMath::Max(Deepest, Sphere.Radius + Viewer.Radius - FVector::Distance(Center, Viewer.Center));
    }
    return Deepest;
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
        FVector SpineTorque = FVector::ZeroVector;
        FVector NeckTorque = FVector::ZeroVector;
        for (const FPillowBodyProbe& Hand : Hands)
        {
            const FVector OnHead = ContactForce(Hand, HeadCenter, Skull.Radius);
            const FVector OnChest = ContactForce(Hand, ChestCenter, Chest.Radius);
            // Normal force is collinear with its center lever extension, so it has the same torque at the surface.
            NeckTorque += ((HeadCenter - CurrentNeck) * MetersPerUnit).Cross(OnHead);
            SpineTorque += ((HeadCenter - SpinePivot) * MetersPerUnit).Cross(OnHead)
                + ((ChestCenter - SpinePivot) * MetersPerUnit).Cross(OnChest);
        }
        IntegrateJoint(NeckAngle, NeckVelocity, Spine.UnrotateVector(NeckTorque), NeckInertia, 5.5, bLying ? 4.0 : 12.0, bLying);
        IntegrateJoint(SpineAngle, SpineVelocity, SpineTorque, SpineInertia, 48.0, bLying ? 4.0 : 12.0, bLying);
        PendingSeconds -= PhysicsStep;
    }
    if (IsSettled())
    {
        return {};
    }
    return {FQuat::MakeFromRotationVector(SpineAngle), FQuat::MakeFromRotationVector(NeckAngle)};
}

FQuat FPillowStarsBodyPhysics::Advance(double DeltaSeconds, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres,
    const FPillowBodyProbe& Viewer, bool bYawOnly, double MaxDegrees, bool bUseFallback)
{
    const FQuat FrameStart = Rotation;
    const double MaxAngle = FMath::DegreesToRadians(MaxDegrees);
    if (DeltaSeconds > 0.0)
    {
        const double Frame = FMath::Min(DeltaSeconds, 0.06);
        const int32 Steps = FMath::CeilToInt(Frame / PhysicsStep);
        const double Step = Frame / Steps;
        FVector Angles = Rotation.ToRotationVector();
        for (int32 Index = 0; Index < Steps; ++Index)
        {
            AngularVelocity += (-95.0 * Angles - 19.0 * AngularVelocity) * Step;
            Angles += AngularVelocity * Step;
        }
        Rotation = LimitRotation(FQuat::MakeFromRotationVector(Angles), bYawOnly, MaxAngle);
    }

    if (Viewer.Radius <= 0.0 || Viewer.Center.ContainsNaN())
    {
        ResetViewHistory();
        return Rotation;
    }

    const double ViewTravel = PreviousView.IsSet() ? FVector::Distance(*PreviousView, Viewer.Center) : 0.0;
    const double FrameSeconds = FMath::Clamp(DeltaSeconds, 1.0 / 120.0, 0.06);
    const bool bHardCorrection = !PreviousView.IsSet() || ViewTravel >= FMath::Max(7.0, 390.0 * FrameSeconds);
    const bool bCanSweep = PreviousView.IsSet() && PreviousCenters.Num() == Spheres.Num()
        && ViewTravel < 100.0;
    if (!bCanSweep)
    {
        ViewNormals.Init(FVector::ZeroVector, Spheres.Num());
    }

    for (int32 Pass = 0; Pass < 5; ++Pass)
    {
        for (int32 Index = 0; Index < Spheres.Num(); ++Index)
        {
            const FPillowBodySphere& Sphere = Spheres[Index];
            const FVector Lever = Rotation.RotateVector(Sphere.Center - Pivot);
            const FVector RelativeView = Viewer.Center - (Pivot + Lever);
            const double Radius = Sphere.Radius + Viewer.Radius;
            FVector& Normal = ViewNormals[Index];
            if (Normal.IsNearlyZero() && bCanSweep && Pass == 0)
            {
                Normal = EntryNormal(*PreviousView - PreviousCenters[Index], RelativeView, Radius);
            }

            double Depth = 0.0;
            if (!Normal.IsNearlyZero())
            {
                constexpr double ReleaseMargin = 2.0;
                const FVector FromRestCenter = Viewer.Center - Sphere.Center;
                if ((FromRestCenter | Normal) < -(Radius + ReleaseMargin))
                {
                    // The swept contact has passed completely through the resting shell.
                    // Resolve any overlap with the displaced part toward its resting side.
                    Normal = -Normal;
                }
                const double Along = RelativeView | Normal;
                const double SideSquared = FMath::Max(0.0, RelativeView.SquaredLength() - FMath::Square(Along));
                if (SideSquared < FMath::Square(Radius) && Along < Radius + ReleaseMargin)
                {
                    Depth = FMath::Sqrt(FMath::Square(Radius) - SideSquared) - Along;
                }
                else
                {
                    Normal = FVector::ZeroVector;
                }
            }
            if (Normal.IsNearlyZero() && RelativeView.SquaredLength() < FMath::Square(Radius))
            {
                const double Distance = RelativeView.Length();
                Normal = Distance > UE_SMALL_NUMBER ? RelativeView / Distance : FVector::ForwardVector;
                Depth = Radius - Distance;
            }
            Separate(Rotation, AngularVelocity, Lever, -Normal, Depth, bYawOnly, MaxAngle);
        }
    }

    // If a head-on lever has no usable moment arm, look for a feasible retreat about the same joint.
    const double RemainingDepth = bUseFallback ? RemainingOverlap(Rotation, Pivot, Spheres, Viewer) : 0.0;
    if (RemainingDepth > 0.5)
    {
        const FQuat Attempt = Rotation;
        const double HistoryWeight = bHardCorrection ? 3.0 : 12.0;
        const double MinimumGain = bHardCorrection ? 0.01 : 0.12;
        double BestCost = RemainingDepth * 8.0 + FrameStart.AngularDistance(Attempt) * HistoryWeight;
        const int32 DirectionCount = bYawOnly ? 2 : 12;
        for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
        {
            const double Heading = 2.0 * UE_DOUBLE_PI * Direction / DirectionCount;
            const FVector Axis = bYawOnly ? FVector::UpVector * (Direction == 0 ? 1.0 : -1.0)
                : FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0);
            for (const double Fraction : {0.5, 0.75, 1.0})
            {
                const FQuat Candidate(Axis, Fraction * MaxAngle);
                const double Overlap = RemainingOverlap(Candidate, Pivot, Spheres, Viewer);
                const double Cost = Overlap * 8.0 + Attempt.AngularDistance(Candidate) * 4.0
                    + FrameStart.AngularDistance(Candidate) * HistoryWeight;
                if (RemainingDepth - Overlap >= MinimumGain && Cost < BestCost)
                {
                    Rotation = Candidate;
                    BestCost = Cost;
                }
            }
        }
    }

    if (!bHardCorrection)
    {
        const double AllowedDegrees = FMath::Min(8.0, 95.0 * FrameSeconds + ViewTravel * 1.8);
        const double AllowedAngle = FMath::DegreesToRadians(AllowedDegrees);
        const double Correction = FrameStart.AngularDistance(Rotation);
        if (Correction > AllowedAngle)
        {
            Rotation = FQuat::Slerp(FrameStart, Rotation, AllowedAngle / Correction);
        }
    }
    PreviousView = Viewer.Center;
    PreviousCenters.Reset(Spheres.Num());
    for (const FPillowBodySphere& Sphere : Spheres)
    {
        PreviousCenters.Add(Pivot + Rotation.RotateVector(Sphere.Center - Pivot));
    }
    return Rotation;
}

void FPillowStarsBodyPhysics::ResetViewHistory()
{
    PreviousView.Reset();
    PreviousCenters.Reset();
    ViewNormals.Reset();
}

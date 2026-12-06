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
    const double Angle = FMath::Min(Depth / MomentArm, FMath::DegreesToRadians(15.0));
    Rotation = LimitRotation(FQuat(Axis, Angle) * Rotation, bYawOnly, MaxAngle);
    AngularVelocity -= Axis * FMath::Min(AngularVelocity | Axis, 0.0);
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

FPillowHandDeflection FPillowStarsHandPressure::Advance(double DeltaSeconds, const FVector& SpinePivot,
    const FVector& NeckPivot, const FPillowBodySphere& Skull, const FPillowBodySphere& Chest,
    TConstArrayView<FPillowBodyProbe> Hands, bool bLying)
{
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
    return {FQuat::MakeFromRotationVector(SpineAngle), FQuat::MakeFromRotationVector(NeckAngle)};
}

FVector ResolvePlanarViewOverlap(const FVector& Pivot, const FQuat& Rotation, TConstArrayView<FPillowBodySphere> Spheres,
    const FPillowBodyProbe& Viewer, const FVector2D& MinShift, const FVector2D& MaxShift,
    const FVector& Along, const FVector& Across)
{
    TArray<FPillowBodySphere, TInlineAllocator<4>> Sections;
    double BestCost = 0.0;
    for (const FPillowBodySphere& Sphere : Spheres)
    {
        const FVector FromEye = Pivot + Rotation.RotateVector(Sphere.Center - Pivot) - Viewer.Center;
        const double RadiusSquared = FMath::Square(Sphere.Radius + Viewer.Radius) - FMath::Square(FromEye.Z);
        if (RadiusSquared > 0.0)
        {
            const double Radius = FMath::Sqrt(RadiusSquared);
            const FVector Center(FromEye | Along, FromEye | Across, 0.0);
            Sections.Add({Center, Radius});
            BestCost = FMath::Max(BestCost, (Radius - Center.Length()) * 8.0);
        }
    }
    if (BestCost <= UE_KINDA_SMALL_NUMBER)
    {
        return FVector::ZeroVector;
    }

    FVector BestShift = FVector::ZeroVector;
    for (int32 Index = 0; Index < 16; ++Index)
    {
        const double Angle = (2.0 * UE_DOUBLE_PI / 16.0) * Index;
        const FVector Ray(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
        double Travel = TNumericLimits<double>::Max();
        for (int32 Axis = 0; Axis < 2; ++Axis)
        {
            if (FMath::Abs(Ray[Axis]) > UE_SMALL_NUMBER)
            {
                const double Edge = Ray[Axis] > 0.0 ? MaxShift[Axis] : MinShift[Axis];
                Travel = FMath::Min(Travel, Edge / Ray[Axis]);
            }
        }
        if (Travel <= 0.0)
        {
            continue;
        }

        const auto Consider = [&](double Distance)
        {
            const FVector Shift = Ray * FMath::Clamp(Distance, 0.0, Travel);
            double Overlap = 0.0;
            for (const FPillowBodySphere& Section : Sections)
            {
                Overlap = FMath::Max(Overlap, Section.Radius - (Section.Center + Shift).Length());
            }
            const double Cost = Overlap * 8.0 + Shift.Length() * 0.1;
            if (Cost < BestCost)
            {
                BestCost = Cost;
                BestShift = Shift;
            }
        };
        Consider(Travel);
        for (const FPillowBodySphere& Section : Sections)
        {
            const double AlongRay = Section.Center | Ray;
            const double Discriminant = FMath::Square(AlongRay) + FMath::Square(Section.Radius) - Section.Center.SquaredLength();
            if (Discriminant >= 0.0)
            {
                Consider(-AlongRay + FMath::Sqrt(Discriminant) + 0.05);
            }
        }
    }
    return Along * BestShift.X + Across * BestShift.Y;
}

FQuat FPillowStarsBodyPhysics::Advance(double DeltaSeconds, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres,
    const FPillowBodyProbe& Viewer, bool bYawOnly, double MaxDegrees)
{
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
        PreviousView.Reset();
        ViewNormals.Reset();
        PreviousCenters.Reset();
        return Rotation;
    }

    const bool bCanSweep = PreviousView.IsSet() && PreviousCenters.Num() == Spheres.Num()
        && FVector::DistSquared(*PreviousView, Viewer.Center) < FMath::Square(100.0);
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
                const double Along = RelativeView | Normal;
                const double SideSquared = FMath::Max(0.0, RelativeView.SquaredLength() - FMath::Square(Along));
                if (SideSquared < FMath::Square(Radius) && Along < Radius + 2.0)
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
    const double BestOverlap = RemainingOverlap(Rotation, Pivot, Spheres, Viewer);
    if (BestOverlap > 0.5)
    {
        const FQuat Attempt = Rotation;
        double BestCost = BestOverlap * 8.0;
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
                const double Cost = Overlap * 8.0 + Attempt.AngularDistance(Candidate) * 4.0;
                if (Cost < BestCost)
                {
                    Rotation = Candidate;
                    BestCost = Cost;
                }
            }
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

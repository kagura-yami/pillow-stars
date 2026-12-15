#include "PillowStarsDrape.h"

namespace
{
    constexpr double StepSeconds = 1.0 / 120.0;
    constexpr int32 Iterations = 6;
    constexpr double Gravity = 980.665; // Unreal centimetres per second squared.

    struct FCapsule
    {
        FVector Origin, Axis;
        double InverseLength2, StartRadius, Taper, MinZ, MaxZ;

        FCapsule(const FVector& A, const FVector& B, double Start, double End)
            : Origin(A), Axis(B - A), InverseLength2(1.0 / FMath::Max(0.001, Axis.SizeSquared())),
              StartRadius(Start), Taper(End - Start),
              MinZ(FMath::Min(A.Z - Start, B.Z - End)), MaxZ(FMath::Max(A.Z + Start, B.Z + End)) {}

        void Project(FVector& P, const FVector& Outside) const
        {
            // Linear taper keeps the entire capsule within the two endpoint spheres' Z bounds.
            if (P.Z < MinZ || P.Z > MaxZ) { return; }
            const double T = FMath::Clamp(((P - Origin) | Axis) * InverseLength2, 0.0, 1.0);
            const FVector Center = Origin + Axis * T;
            const FVector Delta = P - Center;
            const double Radius = StartRadius + Taper * T;
            if (Delta.SizeSquared() < Radius * Radius)
            {
                P = Center + Radius * Delta.GetSafeNormal(UE_SMALL_NUMBER, Outside);
            }
        }
    };

    struct FMattress
    {
        FVector Top, X, Y, Z;
        double Width, Length, Depth;
        bool bValid;

        explicit FMattress(const FPillowStarsBedOccluder& Bed)
            : Top(Bed.Center + Bed.Up * Bed.HalfExtents.Z), X(Bed.Outward), Y(Bed.Up.Cross(Bed.Outward)), Z(Bed.Up),
              Width(Bed.HalfExtents.X), Length(Bed.HalfExtents.Y), Depth(FMath::Max(40.0, 2.0 * Bed.HalfExtents.Z)), bValid(Bed.IsValid()) {}

        double FoldSpace(const FVector& Point, double Scale) const
        {
            if (!bValid) { return 100.0; }
            const FVector D = Point - Top;
            const double Edge = FMath::Max(FMath::Abs(D | X) - Width, FMath::Abs(D | Y) - Length);
            if ((D | Z) < -Depth) { return 100.0; }
            return FMath::Max(FMath::Max(Edge, D | Z) / Scale, 0.0);
        }

        bool Project(FVector& P, double Margin) const
        {
            if (!bValid) { return false; }
            const FVector D = P - Top;
            const double H = D | Z;
            if (H >= Margin || H < -Depth) { return false; }
            const double A = D | X, B = D | Y;
            const double Dx = Width + Margin - FMath::Abs(A), Dy = Length + Margin - FMath::Abs(B);
            if (Dx <= 0 || Dy <= 0) { return false; }
            if (Margin - H <= FMath::Min(Dx, Dy)) { P += Z * (Margin - H); }
            else if (Dx < Dy) { P += X * FMath::Sign(A) * Dx; }
            else { P += Y * FMath::Sign(B) * Dy; }
            return true;
        }
    };
}

FQuat FPillowStarsDrape::Surface(int32 Row, int32 Col, bool bBind) const
{
    const auto Point = [&](int32 R, int32 C) -> const FVector&
    {
        const FSample& S = Samples[Index(R, C)];
        return bBind ? S.Rest : S.Point;
    };
    const FVector Along = Point(FMath::Min(Row + 1, Rings), Col) - Point(Row - 1, Col);
    const FVector Across = Point(Row, Col + 1) - Point(Row, Col - 1);
    if (Along.Cross(Across).IsNearlyZero()) { return FQuat::Identity; }
    return FRotationMatrix::MakeFromXY(Along, Across).ToQuat();
}

void FPillowStarsDrape::Bind(const TArray<FTransform>& Reference, int32 Pelvis, const TArray<int32>& Joints)
{
    Reset();
    Links.Reset();
    if (!Reference.IsValidIndex(Pelvis) || Joints.Num() != Count - Columns) { return; }
    for (int32 I = Columns; I < Count; ++I)
    {
        FSample& S = Samples[I];
        S.Bone = Joints[I - Columns];
        if (!Reference.IsValidIndex(S.Bone)) { return; }
        S.Rest = Reference[S.Bone].GetLocation() - Reference[Pelvis].GetLocation();
        S.BindRotation = Reference[S.Bone].GetRotation();
        S.BindScale = Reference[S.Bone].GetScale3D();
    }
    for (int32 C = 0; C < Columns; ++C)
    {
        Samples[C].Rest = 2.0 * Samples[Index(1, C)].Rest - Samples[Index(2, C)].Rest;
    }
    const auto Link = [&](int32 A, int32 B, double Compliance, double Compression)
    {
        Links.Add(FLink{A, B, FVector::Distance(Samples[A].Rest, Samples[B].Rest), Compliance, Compression});
    };
    Links.Reserve(Rings * Columns * 6);
    for (int32 R = 1; R <= Rings; ++R)
    {
        for (int32 C = 0; C < Columns; ++C)
        {
            const int32 I = Index(R, C);
            Samples[I].RestFrame = Surface(R, C, true);
            // Warp, weft and crossed bias fibres. The longer, softer links
            // resist sharp folds. The last column is stitched back to zero.
            Link(I, Index(R - 1, C), 0.000002, 0.80);
            Link(I, Index(R, C + 1), 0.000004, 0.73);
            Link(I, Index(R - 1, C + 1), 0.000045, 0.72);
            Link(I, Index(R - 1, C - 1), 0.000045, 0.72);
            Link(I, Index(R, C + 2), 0.00021, 0.65);
            if (R >= 2) { Link(I, Index(R - 2, C), 0.00017, 0.77); }
        }
    }
}

void FPillowStarsDrape::Hold()
{
    QuietSeconds = 0.0;
    for (FSample& S : Samples) { S.Velocity = FVector::ZeroVector; }
}

void FPillowStarsDrape::Initialize(const FFrame& Frame)
{
    Previous = Frame;
    Hold();
    const FVector Down = -Frame.Waist.GetUnitAxis(EAxis::Z);
    for (int32 C = 0; C < Columns; ++C)
    {
        // Seed a fresh placement on the exterior of an already bent thigh.
        // Subsequent frames are driven only by the moving pins, forces and contact.
        const FVector Pin = Samples[C].Rest;
        const int32 Side = Pin.Y >= 0.0 ? 1 : 0;
        const FVector Leg = (Frame.Knee[Side] - Frame.Hip[Side]).GetSafeNormal(UE_SMALL_NUMBER, Down);
        const double Blend = FMath::SmoothStep(-0.38, 0.52, Pin.GetSafeNormal2D().X);
        const FQuat Sweep = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Down, Leg), Blend);
        for (int32 R = 0; R <= Rings; ++R)
        {
            FSample& S = Samples[Index(R, C)];
            S.Point = Frame.Waist.TransformPosition(Pin) + Sweep.RotateVector(Frame.Waist.TransformVector(S.Rest - Pin));
        }
    }
    bInitialized = true;
}

bool FPillowStarsDrape::Step(const FFrame& Frame, double Dt, const FPillowStarsBedOccluder& Bed)
{
    const double InvDt2 = 1.0 / (Dt * Dt);
    const double Air = FMath::Exp(-10.0 * Dt);
    const double Scale = Frame.Waist.GetScale3D().GetAbsMax();
    const FMattress SurfaceBed(Bed);
    const double Pleat = FMath::Clamp((20.0 - Samples[Index(Rings, 0)].Rest.X) * 0.8, 0.0, 4.0);
    const FCapsule Body[] = {
        {Frame.Hip[0], Frame.Knee[0], (11.75 + Pleat) * Scale, (9.7 + Pleat) * Scale},
        {Frame.Hip[1], Frame.Knee[1], (11.75 + Pleat) * Scale, (9.7 + Pleat) * Scale},
        {Frame.Knee[0], Frame.Ankle[0], 7.7 * Scale, 4.2 * Scale},
        {Frame.Knee[1], Frame.Ankle[1], 7.7 * Scale, 4.2 * Scale},
        {Frame.Hip[0], Frame.Hip[1], (11.2 + Pleat) * Scale, (11.2 + Pleat) * Scale}
    };
    // An open hem has no opposing surface to stop it being turned inside
    // out. Tether the grain loosely to the swept leg envelope. These are
    // motion limits, not pins; only the waist follows the pose exactly.
    const FVector Across = Frame.Waist.GetUnitAxis(EAxis::Y);
    const FVector Facing = Frame.Waist.GetUnitAxis(EAxis::X);
    const FVector Up = Frame.Waist.GetUnitAxis(EAxis::Z);
    const FVector Hip = 0.5 * (Frame.Hip[0] + Frame.Hip[1]);
    FVector Guide[Count];
    FVector Start[Count];
    FVector NormalAt[Columns], Axis[Columns];
    struct FGrain { double U, V, Weight; };
    static const auto Grains = []
    {
        TStaticArray<FGrain, Columns> Result;
        for (int32 C = 0; C < Columns; ++C)
        {
            const double Angle = C * (UE_TWO_PI / Columns);
            const double V = FMath::Sin(Angle);
            Result[C] = {FMath::Cos(Angle), V, FMath::SmoothStep(-0.36, 0.36, V)};
        }
        return Result;
    }();
    // Neighbouring columns over the same thigh share one flex frame.
    FVector Thigh = FVector::ZeroVector, Normal = Facing, Direction = -Up;
    double Fold = 0.0;
    for (int32 I = 0; I < Columns; ++I)
    {
        const FVector Pin = Frame.Waist.TransformPosition(Samples[I].Rest);
        Samples[I].Point = Pin;
        const FVector Rest = Samples[Index(Rings, I)].Rest;
        const auto& [U, V, Weight] = Grains[I];
        if (I == 0 || Weight != Grains[I - 1].Weight)
        {
            Thigh = FMath::Lerp(Frame.Knee[0] - Frame.Hip[0], Frame.Knee[1] - Frame.Hip[1], Weight);
            const double Flex = FMath::Atan2(Thigh | Facing, -(Thigh | Up));
            Normal = FQuat(Across, -Flex).RotateVector(Facing);
            Direction = Thigh.GetSafeNormal();
            Fold = FMath::SmoothStep(0.32, 1.32, Flex) * FMath::SmoothStep(0.12, 0.76, Up.Z);
        }
        NormalAt[I] = Normal;
        Axis[I] = Direction;
        const FVector Straight = Hip + Direction * FMath::Abs(Rest.Z * Scale + ((Frame.Waist.GetLocation() - Hip) | Up))
            + (Normal * Rest.X + Across * Rest.Y) * Scale;
        FVector Folded;
        if (U > 0.0)
        {
            const double Reach = FMath::Clamp((-Rest.Z + 8.0) / 39.0, 0.75, 1.0);
            Folded = Hip + Thigh * (U * Reach) + Scale * (Normal * (10.0 * U) + Across * Rest.Y);
        }
        else
        {
            Folded = Frame.Waist.GetLocation() + Scale * (Facing * Rest.X + Across * Rest.Y - Up * 9.0);
        }
        const FVector Edge = FMath::Lerp(Straight, Folded, Fold);
        const FVector Out = Normal * U + Across * V;
        for (int32 Row = 1; Row <= Rings; ++Row)
        {
            Guide[Index(Row, I)] = FMath::Lerp(Pin, Edge, double(Row) / Rings) + Scale * Pleat * Out;
        }
    }
    for (int32 I = Columns; I < Count; ++I)
    {
        FSample& S = Samples[I];
        Start[I] = S.Point;
        S.Point += S.Velocity * (Dt * Air) + (Guide[I] - S.Point) * (105.0 * Dt * Dt);
        S.Point.Z -= Gravity * Dt * Dt;
    }

    for (FLink& L : Links) { L.Lambda = 0.0; }
    bool Contact[Count]{};
    const FVector Forward = Frame.Waist.GetUnitAxis(EAxis::X);
    for (int32 Pass = 0; Pass < Iterations; ++Pass)
    {
        // XPBD distance constraints. The multiplier belongs to one time step,
        // not one iteration. Fixed particles have inverse mass zero.
        for (int32 K = 0; K < Links.Num(); ++K)
        {
            FLink& L = Links[(Pass & 1) ? Links.Num() - 1 - K : K];
            FVector& A = Samples[L.A].Point;
            FVector& B = Samples[L.B].Point;
            const FVector D = A - B;
            const double Sq = D.SizeSquared();
            const double Rest = L.Length * Scale;
            const double MinLength = Rest * L.Compression;
            if (Sq >= MinLength * MinLength && Sq <= Rest * Rest) { L.Lambda = 0.0; continue; }
            const double Length = FMath::Sqrt(Sq);
            if (Length < UE_SMALL_NUMBER) { continue; }
            const double Error = Length - FMath::Clamp(Length, MinLength, Rest);
            const double Alpha = L.Compliance * InvDt2;
            const bool bPinned = L.B < Columns;
            const double DL = -(Error + Alpha * L.Lambda) / ((bPinned ? 1.0 : 2.0) + Alpha);
            L.Lambda += DL;
            const FVector Correction = D * (DL / Length);
            A += Correction;
            if (!bPinned) { B -= Correction; }
        }
        for (int32 I = Columns; I < Count; ++I)
        {
            FVector& P = Samples[I].Point;
            const double Range = Scale * (2.2 + 1.8 * (I / Columns));
            P = Guide[I] + (P - Guide[I]).GetClampedToMaxSize(Range);
            for (const FCapsule& Capsule : Body) { Capsule.Project(P, Forward); }
            const int32 C = I % Columns;
            if (C <= 2 || C >= Columns - 2)
            {
                // A front panel spans the gap between the legs. Keep the fabric
                // on the outer side even when the knees fold past a right angle.
                const FVector& N = NormalAt[C];
                const FVector& Anchor = C == 0 ? Hip : Frame.Hip[C < Columns / 2 ? 1 : 0];
                const double Depth = (P - Anchor) | N;
                const double Limit = ((C == 0 ? 6.2 : (C == 1 || C == Columns - 1 ? 10.3 : 6.5)) + Pleat) * Scale;
                P += N * FMath::Max(0.0, Limit - Depth);
                // Preserve the order of material along the thigh: a gathered
                // pleat can shorten but cannot fold back through the waist.
                const double Span = ((Guide[I] - Samples[C].Point) | Axis[C]) * 0.9;
                const double Along = (P - Samples[C].Point) | Axis[C];
                P += Axis[C] * FMath::Max(0.0, Span - Along);
                if (I >= Count - Columns)
                {
                    // A turned hem resists curling tightly away from the knee.
                    // Limit only the outward bend; the edge remains free to hang.
                    const FVector& Last = Samples[I - Columns].Point;
                    const double Flare = (P - Last) | N;
                    const double MaxBend = 1.4 * Scale + FMath::Max(0.0, ((Last - Samples[I - 2 * Columns].Point) | N) * 0.28);
                    P -= N * FMath::Max(0.0, Flare - MaxBend);
                }
            }
            const double Margin = 1.06;
            Contact[I] |= SurfaceBed.Project(P, Margin * Scale);
        }
    }
    bool bSettled = true;
    const double ContactFriction = FMath::Exp(-42.0 * Dt);
    for (int32 I = Columns; I < Count; ++I)
    {
        FSample& S = Samples[I];
        // Limit the release speed of a fold squeezed between two moving
        // colliders. A contact changing sides must not launch the entire hem.
        S.Point = Start[I] + (S.Point - Start[I]).GetClampedToMaxSize(296.0 * Dt * Scale);
        Contact[I] |= SurfaceBed.Project(S.Point, 0.35 * Scale);
        // Compress the pleats against the mattress. Bilinear skin weights
        // still span the four physical points; only the residual detail
        // projecting away from that patch loses thickness as it is pressed.
        const double Room = SurfaceBed.FoldSpace(S.Point, Scale);
        S.Loft = FMath::Clamp((Room - 0.72) / (4.9 + Pleat), 0.065, 1.0);
        const double Friction = Contact[I] ? ContactFriction : 1.0;
        S.Velocity = ((S.Point - Start[I]) * (Friction / Dt)).GetClampedToMaxSize(240.0);
        bSettled &= S.Velocity.SizeSquared() < FMath::Square(0.12 * Scale);
    }
    return bSettled;
}

bool FPillowStarsDrape::SameSupport(const FFrame& Frame, const FPillowStarsBedOccluder& Bed) const
{
    if (PreviousBed.Center != Bed.Center || PreviousBed.HalfExtents != Bed.HalfExtents
        || PreviousBed.Outward != Bed.Outward || PreviousBed.Up != Bed.Up
        || !Previous.Waist.Equals(Frame.Waist, 1.e-6)) { return false; }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        if (!Previous.Hip[Side].Equals(Frame.Hip[Side], 0.001) || !Previous.Knee[Side].Equals(Frame.Knee[Side], 0.001)
            || !Previous.Ankle[Side].Equals(Frame.Ankle[Side], 0.001)) { return false; }
    }
    return true;
}

void FPillowStarsDrape::Advance(const FFrame& Input, double Seconds, const FPillowStarsBedOccluder& Bed)
{
    if (!IsBound() || !Input.Waist.IsValid()) { return; }
    if (!bInitialized || FVector::DistSquared(Input.Waist.GetLocation(), Previous.Waist.GetLocation()) > 45.0 * 45.0
        || Input.Waist.GetRotation().AngularDistance(Previous.Waist.GetRotation()) > 1.3)
    {
        Initialize(Input);
        PreviousBed = Bed;
        // No free fall from the standing bind pose when spawned directly on a bed.
        for (int32 I = 0; I < 40; ++I) { Step(Input, StepSeconds, Bed); }
        Hold();
        return;
    }
    if (Seconds <= 0.0 || !FMath::IsFinite(Seconds)) { return; }
    // Only sleep the fully settled cage. Keep the last simulated pins, so a
    // sequence of sub-threshold movements still wakes it on accumulated motion.
    bool bQuiet = SameSupport(Input, Bed);
    if (bQuiet && IsSleeping()) { return; }
    const double Duration = FMath::Clamp(Seconds, 1.0 / 240.0, 1.0 / 15.0);
    const int32 Steps = FMath::CeilToInt(Duration / StepSeconds - 1.e-5);
    for (int32 StepIndex = 1; StepIndex <= Steps; ++StepIndex)
    {
        const double T = double(StepIndex) / Steps;
        FFrame Frame;
        Frame.Waist.Blend(Previous.Waist, Input.Waist, T);
        for (int32 I = 0; I < 2; ++I)
        {
            Frame.Hip[I] = FMath::Lerp(Previous.Hip[I], Input.Hip[I], T);
            Frame.Knee[I] = FMath::Lerp(Previous.Knee[I], Input.Knee[I], T);
            Frame.Ankle[I] = FMath::Lerp(Previous.Ankle[I], Input.Ankle[I], T);
        }
        bQuiet &= Step(Frame, Duration / Steps, Bed);
    }
    QuietSeconds = bQuiet ? QuietSeconds + Duration : 0.0;
    PreviousBed = Bed;
    Previous = Input;
}

void FPillowStarsDrape::Skin(TArray<FTransform>& Pose, const FTransform& Component) const
{
    if (!bInitialized) { return; }
    const FQuat Inverse = Component.GetRotation().Inverse();
    for (int32 I = Columns; I < Count; ++I)
    {
        const FSample& S = Samples[I];
        const FQuat Rotation = Surface(I / Columns, I % Columns, false) * S.RestFrame.Inverse();
        Pose[S.Bone].SetRotation((Inverse * Rotation * S.BindRotation).GetNormalized());
        Pose[S.Bone].SetScale3D(S.BindScale * S.Loft);
        Pose[S.Bone].SetLocation(Component.InverseTransformPosition(S.Point));
    }
}

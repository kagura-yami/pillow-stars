#include "PillowStarsDrapeRibbon.h"

#include "Components/SkeletalMeshComponent.h"

void FPillowStarsDrapeRibbon::Bind(const TArray<FTransform>& Reference, const USkeletalMeshComponent& Rig)
{
    Reset();
    PoseCount = 0;
    const auto Find = [&](const FString& Name) { return Rig.GetBoneIndex(FName(*Name)); };
    const auto Load = [&](FJoint& Joint, const FString& Name)
    {
        Joint.Bone = Find(Name);
        if (!Reference.IsValidIndex(Joint.Bone)) { return false; }
        Joint.Rest = Reference[Joint.Bone];
        return true;
    };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FBow& B = Bow[Side];
        const FString Prefix = Side == 0 ? TEXT("Ribbon_Cardigan_L_") : TEXT("Ribbon_Cardigan_R_");
        if (!Load(B.Knot[0], Prefix + TEXT("Root")) || !Load(B.Knot[1], Prefix + TEXT("1"))
            || !Load(B.Knot[2], Prefix + TEXT("2"))) { return; }
        const FString Leg = Side == 0 ? TEXT("J_Bip_L_") : TEXT("J_Bip_R_");
        B.Hip = Find(Leg + TEXT("UpperLeg"));
        B.Knee = Find(Leg + TEXT("LowerLeg"));
        B.Ankle = Find(Leg + TEXT("Foot"));
        if (!Reference.IsValidIndex(B.Hip) || !Reference.IsValidIndex(B.Knee)
            || !Reference.IsValidIndex(B.Ankle)) { return; }
        const int32 Column = Side == 0 ? 12 : 4;
        for (int32 I = 0; I < 2; ++I)
        {
            if (!Load(B.Pin[I], FString::Printf(TEXT("PS_Drape_%d_%02d"), I + 2, Column))) { return; }
        }
        const double Z = B.Pin[0].Rest.GetLocation().Z;
        const double Span = Z - B.Pin[1].Rest.GetLocation().Z;
        if (Span < UE_SMALL_NUMBER) { return; }
        B.Blend = FMath::Clamp((Z - B.Knot[0].Rest.GetLocation().Z) / Span, 0.0, 1.0);
        for (int32 Tail = 0; Tail < 2; ++Tail)
        {
            FStrip& S = B.Strip[Tail];
            const FString Base = Prefix + FString::FromInt(Tail + 3);
            for (int32 I = 0; I < Segments; ++I)
            {
                if (!Load(S.Joint[I], I ? Base + FString::Printf(TEXT("_%03d"), I) : Base)) { return; }
                if (I > 0)
                {
                    S.Edge[I - 1] = S.Joint[I].Rest.GetLocation() - S.Joint[I - 1].Rest.GetLocation();
                    if (S.Edge[I - 1].IsNearlyZero()) { return; }
                }
            }
            // The last 12 cm of fabric has no end joint in the imported VRM.
            S.Edge[Segments - 1] = S.Edge[Segments - 2].GetSafeNormal() * 12.3;
        }
    }
    PoseCount = Reference.Num();
}

void FPillowStarsDrapeRibbon::Hold()
{
    for (FBow& B : Bow)
    {
        for (FStrip& S : B.Strip)
        {
            for (FVector& V : S.Velocity) { V = FVector::ZeroVector; }
        }
    }
}

void FPillowStarsDrapeRibbon::Apply(TArray<FTransform>& Pose, const FTransform& World, double Dt,
    const FPillowStarsBedOccluder& Bed, bool bAdvance)
{
    if (PoseCount == 0 || Pose.Num() != PoseCount || !World.IsValid() || (!bInitialized && !bAdvance)) { return; }
    const double Scale = World.GetScale3D().GetAbsMax();
    if (Scale < UE_SMALL_NUMBER) { return; }
    const bool bBed = Bed.IsValid();
    const FVector Cross = Bed.Up.Cross(Bed.Outward);
    const auto ProjectBed = [&](FVector& P)
    {
        if (!bBed) { return false; }
        const FVector Delta = P - Bed.Center;
        const double X = Delta | Bed.Outward, Y = Delta | Cross;
        const double Margin = 3.6 * Scale;
        const double Dx = Bed.HalfExtents.X + Margin - FMath::Abs(X);
        const double Dy = Bed.HalfExtents.Y + Margin - FMath::Abs(Y);
        const double Dz = Bed.HalfExtents.Z + Margin - (Delta | Bed.Up);
        if (Dx <= 0.0 || Dy <= 0.0 || Dz <= 0.0 || Dz > 55.0 * Scale) { return false; }
        if (Dz <= FMath::Min(Dx, Dy)) { P += Bed.Up * Dz; }
        else if (Dx < Dy) { P += Bed.Outward * FMath::Sign(X) * Dx; }
        else { P += Cross * FMath::Sign(Y) * Dy; }
        return true;
    };
    const double Duration = bAdvance && FMath::IsFinite(Dt) ? FMath::Clamp(Dt, 0.0, 1.0 / 15.0) : 0.0;
    const auto Position = [&](int32 Index) { return World.TransformPosition(Pose[Index].GetLocation()); };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FBow& B = Bow[Side];
        const FVector Hip = Position(B.Hip), Knee = Position(B.Knee), Foot = Position(B.Ankle);
        const FVector Outside = (Hip - Position(Bow[1 - Side].Hip)).GetSafeNormal();
        const auto ProjectLeg = [&](FVector& P, const FVector& A, const FVector& End, double Top, double Bottom)
        {
            const FVector Axis = End - A;
            const double U = FMath::Clamp(((P - A) | Axis) / FMath::Max(0.001, Axis.SizeSquared()), 0.0, 1.0);
            const FVector Center = A + Axis * U;
            const double Radius = FMath::Lerp(Top, Bottom, U) * Scale;
            if ((P - Center).SizeSquared() < Radius * Radius)
            {
                P = Center + (P - Center).GetSafeNormal(UE_SMALL_NUMBER, Outside) * Radius;
            }
        };

        // Skin the seam by the same two ring transforms that deform its cloth.
        const auto Skin = [&](const FJoint& J)
        {
            const auto Pinned = [&](const FJoint& Pin)
            {
                return J.Rest.GetRelativeTransform(Pin.Rest) * Pose[Pin.Bone];
            };
            FTransform Result;
            Result.Blend(Pinned(B.Pin[0]), Pinned(B.Pin[1]), B.Blend);
            return Result;
        };
        for (const FJoint& Knot : B.Knot) { Pose[Knot.Bone] = Skin(Knot); }
        if (bBed)
        {
            // The loops extend almost 15 cm from the seam. Let them flatten
            // around their sewn centre, accounting for the skirt's own compression.
            const FTransform& Knot = Pose[B.Knot[0].Bone];
            const FVector Center = Knot.GetLocation();
            const FVector D = World.TransformPosition(Center) - Bed.Center;
            const double Edge = FMath::Max(FMath::Abs(D | Bed.Outward) - Bed.HalfExtents.X,
                FMath::Abs(D | Cross) - Bed.HalfExtents.Y);
            const double Height = (D | Bed.Up) - Bed.HalfExtents.Z;
            const double Loft = Knot.GetScale3D().GetAbsMax() / B.Knot[0].Rest.GetScale3D().GetAbsMax();
            const double Room = FMath::Max(Edge, Height) - 0.2 * Scale;
            const double Fold = FMath::Clamp(Room / FMath::Max(0.01, 15.0 * Loft * Scale), 0.35, 1.0);
            for (const FJoint& Loop : B.Knot)
            {
                FTransform& T = Pose[Loop.Bone];
                T.SetLocation(FMath::Lerp(Center, T.GetLocation(), Fold));
                T.SetScale3D(T.GetScale3D() * Fold);
            }
        }
        for (int32 Tail = 0; Tail < 2; ++Tail)
        {
            FStrip& S = B.Strip[Tail];
            const FTransform Root = Skin(S.Joint[0]) * World;
            const FVector Pin = Root.GetLocation();
            FQuat Swing = Root.GetRotation() * S.Joint[0].Rest.GetRotation().Inverse();
            const bool bStart = !bInitialized || (bAdvance && FVector::DistSquared(S.Point[0], Pin) > FMath::Square(40.0 * Scale));
            const int32 Steps = bStart ? 36 : FMath::CeilToInt(Duration * 120.0 - 1.e-5);
            const double H = bStart ? 1.0 / 120.0 : Duration / FMath::Max(1, Steps);
            if (bStart)
            {
                S.Point[0] = Pin;
                for (int32 I = 1; I <= Segments; ++I)
                {
                    S.Point[I] = S.Point[I - 1] + Swing.RotateVector(S.Edge[I - 1]) * Scale;
                    S.Velocity[I] = FVector::ZeroVector;
                    ProjectBed(S.Point[I]);
                }
            }
            const FVector Begin = S.Point[0];
            const double Drag = FMath::Exp(-6.0 * H);
            double Length[Segments];
            for (int32 I = 0; I < Segments; ++I) { Length[I] = S.Edge[I].Size() * Scale; }
            for (int32 Step = 1; Step <= Steps; ++Step)
            {
                FVector Old[Segments + 1];
                bool Contact[Segments + 1]{};
                S.Point[0] = FMath::Lerp(Begin, Pin, double(Step) / Steps);
                for (int32 I = 1; I <= Segments; ++I)
                {
                    Old[I] = S.Point[I];
                    S.Point[I] += S.Velocity[I] * (Drag * H);
                    S.Point[I].Z -= 980.665 * H * H;
                }
                for (int32 Pass = 0; Pass < 5; ++Pass)
                {
                    for (int32 I = 1; I <= Segments; ++I)
                    {
                        // Soft bending resistance avoids a collapsed chain on the mattress.
                        FVector& A = S.Point[I - 1];
                        FVector& P = S.Point[I];
                        if (I < Segments) { P += (0.5 * (A + S.Point[I + 1]) - P) * 0.035; }
                        const FVector Gap = P - A;
                        const FVector Fix = (Gap - Gap.GetSafeNormal(UE_SMALL_NUMBER, Outside) * Length[I - 1])
                            * (I == 1 ? 1.0 : 0.5);
                        P -= Fix;
                        if (I > 1) { A += Fix; }
                    }
                    // Adjacent particles can be clear of two different faces
                    // while the strip between them cuts through the bed edge.
                    if (bBed)
                    {
                        for (int32 I = 1; I <= Segments; ++I)
                        {
                            FVector& A = S.Point[I - 1];
                            FVector& P = S.Point[I];
                            const FVector Mid = (A + P) * 0.5;
                            FVector Projected = Mid;
                            if (!ProjectBed(Projected)) { continue; }
                            const FVector Push = (Projected - Mid).GetClampedToMaxSize(2.5 * Scale);
                            if (I > 1)
                            {
                                A += Push;
                                Contact[I - 1] = true;
                            }
                            P += Push * (I == 1 ? 2.0 : 1.0);
                            Contact[I] = true;
                        }
                    }
                    for (int32 I = 1; I <= Segments; ++I)
                    {
                        ProjectLeg(S.Point[I], Hip, Knee, 15.0, 11.0);
                        ProjectLeg(S.Point[I], Knee, Foot, 8.0, 5.0);
                        Contact[I] |= ProjectBed(S.Point[I]);
                    }
                }
                for (int32 I = 1; I <= Segments; ++I)
                {
                    const double Friction = Contact[I] ? FMath::Exp(-42.0 * H) : 1.0;
                    S.Velocity[I] = ((S.Point[I] - Old[I]) * (Friction / H)).GetClampedToMaxSize(220.0 * Scale);
                }
            }

            // Parallel transport the seam's twist down the simulated centreline.
            for (int32 I = 0; I < Segments; ++I)
            {
                const FVector Axis = Swing.RotateVector(S.Edge[I]).GetSafeNormal();
                const FVector Towards = (S.Point[I + 1] - S.Point[I]).GetSafeNormal(UE_SMALL_NUMBER, Axis);
                Swing = (FQuat::FindBetweenNormals(Axis, Towards) * Swing).GetNormalized();
                const FJoint& J = S.Joint[I];
                Pose[J.Bone].SetLocation(World.InverseTransformPosition(S.Point[I]));
                Pose[J.Bone].SetRotation((World.GetRotation().Inverse() * Swing * J.Rest.GetRotation()).GetNormalized());
            }
        }
    }
    bInitialized = true;
}

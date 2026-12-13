#include "PillowStarsCompanion.h"

void UPillowStarsCompanionRig::FindGarmentBones()
{
    Garment.Reset();
    if (!ReferencePose.IsValidIndex(HipsIndex) || !Legs[0].IsValid() || !Legs[1].IsValid()) { return; }
    const auto Add = [&](EPanel Kind, int32 Side, const FString& A, const FString& B, const FString& C, double Follow)
    {
        const int32 Root = GetBoneIndex(FName(*A));
        const int32 Middle = GetBoneIndex(FName(*B));
        const int32 Tip = GetBoneIndex(FName(*C));
        if (Root != INDEX_NONE && Middle != INDEX_NONE && Tip != INDEX_NONE
            && Parents[Middle] == Root && Parents[Tip] == Middle)
        {
            Garment.Add(FGarmentPanel{Kind, Side, Root, Middle, Tip, Follow});
        }
    };
    // The three outfits are skinned differently. Match real chains, never fall back to rotating a leg.
    const bool bLong = GetBoneIndex(TEXT("Skirt_6_L")) != INDEX_NONE;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FString Label = Side ? TEXT("R") : TEXT("L");
        const auto Flounce = [&](const TCHAR* Region, EPanel Kind)
        {
            const FString Name = TEXT("J_Sec_") + Label + TEXT("_Skirt") + Region;
            Add(Kind, Side, Name + TEXT("1"), Name + TEXT("2"), Name + TEXT("2_end"), 0.0);
        };
        Flounce(TEXT("Front"), EPanel::Front);
        Flounce(TEXT("Back"), EPanel::Back);
        Flounce(TEXT("Side"), EPanel::Side);

        for (int32 I = 1; I <= 7; ++I)
        {
            if (I == 7 && Side) { continue; }
            const FString Name = FString::Printf(TEXT("Skirt_%d"), I) + (I == 7 ? FString() : TEXT("_") + Label);
            const int32 Outer = bLong ? 3 : 2;
            const double Follow = I < Outer ? 0.88 : I == Outer ? (bLong ? 0.76 : 0.79) : 0.0;
            Add(EPanel::Pleat, Side, Name, Name + TEXT("_001"), Name + TEXT("_002"), Follow);
        }
    }
    Add(EPanel::Belt, 1, TEXT("Sailor_belt_2"), TEXT("Sailor_belt_001"), TEXT("Sailor_belt_002"), 0.0);
}

void UPillowStarsCompanionRig::ResetGarmentMotion()
{
    for (FGarmentPanel& Panel : Garment)
    {
        Panel.Lag = FVector::ZeroVector;
        Panel.bTracked = false;
    }
}

void UPillowStarsCompanionRig::ApplyGarment(TArray<FTransform>& Pose, bool bAdvance)
{
    if (Garment.IsEmpty() || Pose.Num() != ReferencePose.Num()) { return; }
    // Component Z=0 is the calibrated bed surface. A walking character may be entirely below it.
    const double Seat = Entrance ? FMath::SmoothStep(0.10, 0.82, Entrance->Sit) : 1.0;
    const double Supported = Entrance ? FMath::SmoothStep(0.36, 0.78, Entrance->Sit) : 1.0;
    const double Upright = Seat * (1.0 - ActivityPose.BedSupport);
    const double Dt = FMath::Clamp<double>(BodyStepSeconds, 0.0, 0.08);
    const FTransform& World = GetComponentTransform();
    const double Retain = FMath::Exp(-Dt * 12.0);
    const FQuat Pelvis = Pose[HipsIndex].GetRotation() * ReferencePose[HipsIndex].GetRotation().Inverse();
    const FVector Across = Pelvis.GetAxisY();
    const auto Shift = [&](int32 Joint, const FVector& Offset)
    {
        for (int32 Bone : Subtrees[Joint]) { Pose[Bone].AddToTranslation(Offset); }
    };
    const auto Raise = [&](int32 Joint, double Height)
    {
        const double Depth = Height - Pose[Joint].GetLocation().Z;
        if (Supported > 0.0 && Depth > 0.0) { Shift(Joint, FVector::UpVector * (Depth * Supported)); }
    };
    for (FGarmentPanel& Panel : Garment)
    {
        const int32 A = Panel.Root, B = Panel.Middle, C = Panel.Tip;
        const double Sign = Panel.Side ? 1.0 : -1.0;
        const FLimb& Leg = Legs[Panel.Side];
        const FVector Hip = Pose[Leg.Upper].GetLocation();
        const FVector Thigh = (Pose[Leg.Lower].GetLocation() - Hip).GetSafeNormal();
        const FVector Local = Pelvis.UnrotateVector(Thigh);
        const double Bend = FMath::Clamp(FMath::Atan2(Local.X, -Local.Z), -0.55, 2.30);
        const FVector Normal = FQuat(Across, -Bend).RotateVector(Pelvis.GetAxisX());
        const auto Aim = [&](int32 Joint, int32 Child, const FVector& Direction, double Weight)
        {
            const FVector From = (Pose[Child].GetLocation() - Pose[Joint].GetLocation()).GetSafeNormal();
            if (Weight > 0.0 && !From.IsNearlyZero() && !Direction.IsNearlyZero())
            {
                const FQuat Delta = FQuat::FindBetweenNormals(From, Direction.GetSafeNormal());
                RotateJoint(Pose, Joint, FQuat::Slerp(FQuat::Identity, Delta, Weight));
            }
        };
        const double OnSide = FMath::SmoothStep(0.68, 0.98, -Sign * Across.Z);
        if (Panel.Kind == EPanel::Belt)
        {
            // This ribbon inherits the thigh. Let the free part hang over the outer edge.
            Aim(A, B, FVector(0.84, 0.46, -0.30), Upright);
            Aim(B, C, FVector(0.18, 0.11, -0.98), Upright);
        }
        else if (Panel.Kind == EPanel::Pleat)
        {
            // These pleats inherit only the pelvis. The inner pleats follow the knee,
            // the outer ones fan out and the back can rest on the mattress.
            const double Lift = FMath::SmoothStep(1.56, 1.98, Bend);
            const FVector BindOffset = ReferencePose[A].GetLocation() - ReferencePose[HipsIndex].GetLocation();
            const bool bOuter = FMath::Abs(BindOffset.Y) >= 8.0;
            const double Drape = Upright * (1.0 - Lift) * FMath::SmoothStep(0.72, 1.53, Bend);
            const double Wrap = bOuter && Panel.Follow == 0.0 && FMath::Abs(BindOffset.X) < 2.0 ? 0.43 * Drape : 0.0;
            const double Fold = Bend * Panel.Follow + (Panel.Follow > 0.0 ? Lift * 0.35 : Wrap);
            RotateJoint(Pose, A, FQuat(Across, -Fold * 0.935));
            // The last two links fall away from the knee. Curl the lace down instead
            // of carrying the waist angle through to the leading edge.
            const double Hang = Panel.Follow > 0.0 ? Drape : 0.0;
            RotateJoint(Pose, B, FQuat(Across, -Fold * 0.13 + 0.085 * Hang));
            RotateJoint(Pose, C, FQuat(Across, Fold * 0.065 + 0.195 * Hang));
            if (bOuter)
            {
                // A lifted knee sweeps sideways on the way onto the bed. Let the outside
                // panels follow that arc, leaving the inner seam close to the other thigh.
                const double Sweep = FMath::Max(0.0, Sign * Local.Y - 0.12);
                const double Flare = Sweep * (Panel.Follow > 0.0 ? 0.85 : 1.05);
                const FVector Out = Sign * Across;
                const FVector Span = Pose[C].GetLocation() - Pose[A].GetLocation();
                Aim(A, C, Span + Out * (Flare * Span.Size()), 1.0);
                Shift(A, Out * (Sweep * 13.0));
            }
            if (Panel.Follow > 0.0)
            {
                // Protect the fold at the waist as the thigh comes up against the body.
                const double Gap = (Pose[B].GetLocation() - Hip) | Normal;
                Shift(A, Normal * FMath::Clamp(11.5 + 3.5 * Lift - Gap, 0.0, 12.0));
            }
        }
        else
        {
            // The flounced skirt has blended waist weights and two *independent*
            // skinned bands. Moving both by the same angle leaves the lining inside
            // the thigh. Use the measured bind clearance for each band in cm.
            const FVector Root = Pose[A].GetLocation();
            const FVector Edge = Pose[B].GetLocation();
            const auto Fit = [&](double Weight, FVector Top, double Pitch, double Roll,
                FVector Bottom, double Curl, double Twist)
            {
                const auto Turn = [&](double Y, double X)
                {
                    return FQuat(Across, FMath::DegreesToRadians(Y * Weight))
                        * FQuat(Pelvis.GetAxisX(), FMath::DegreesToRadians(X * Sign * Weight));
                };
                Pose[A].SetLocation(Root + Top * Weight);
                Pose[A].SetRotation(Turn(Pitch, Roll) * Pose[A].GetRotation());
                RotateJoint(Pose, B, Turn(Curl, Twist));
                Shift(B, Bottom * Weight);
            };
            const double Angle = FMath::RadiansToDegrees(Bend);
            const double Fold = Seat * FMath::SmoothStep(48.0, 83.0, Angle);
            const double Curl = FMath::SmoothStep(87.0, 112.0, Angle);
            const double Spread = FMath::SmoothStep(6.0, 23.0, Sign * ((Pose[Leg.Lower].GetLocation() - Hip) | Across));
            if (Panel.Kind == EPanel::Front)
            {
                const double Inner = (Root - Hip) | Normal;
                const double Outer = (Edge - Hip) | Normal;
                // Redirect the fold along the torso as the knee comes up. Only a
                // fraction of the inner band's displacement reaches the fabric.
                const double Extra = FMath::Max(0.0, Angle - 87.0);
                const FVector Up = FMath::Lerp(Normal, Pelvis.GetAxisZ(), Curl);
                const FVector Flare = Sign * Across * (7.0 * Curl + 6.0 * Spread);
                Fit(Fold, Up * FMath::Clamp(20.4 - Inner + 0.85 * Extra, 0.0, 42.0) + Flare, 25.0 + 18.0 * Curl, 37,
                    Normal * FMath::Clamp(5.1 - Outer + 0.20 * Extra, 0.0, 25.0), 10, 5);
            }
            else if (Panel.Kind == EPanel::Side)
            {
                Fit(Upright, FVector::ZeroVector, 0, 22, FVector(0, -Sign * 6, 7), 0, 52);
                Pose[A].AddToTranslation((Sign * Across * (11.0 * Spread + 8.0 * Curl)
                    + Pelvis.GetAxisZ() * (8.0 * Curl)) * Fold);
                if (OnSide > 0.0)
                {
                    // Flatten the two layers in opposite directions under the lower thigh.
                    const auto BendBand = [&](FVector Degrees)
                    {
                        return FQuat(Degrees.GetSafeNormal(), FMath::DegreesToRadians(Degrees.Size() * OnSide));
                    };
                    Pose[A].AddToTranslation(FVector::UpVector * (0.97 * OnSide));
                    Pose[A].SetRotation(BendBand(FVector(-17.0 * Sign, 18.4, 0)) * Pose[A].GetRotation());
                    RotateJoint(Pose, B, BendBand(FVector(8.5 * Sign, -13.0, 0)));
                    Shift(B, FVector::UpVector * (0.05 * OnSide));
                }
            }
            else
            {
                Fit(Upright, FVector::ZeroVector, 0, 5, FVector(0, 0, 3.5), 0, 24);
            }
        }

        // Finite, overdamped trailing motion in world space. The base follows the leg
        // immediately. Only the free edge lags, once per tracked update, never per eye.
        const FVector Target = World.TransformPosition(Pose[C].GetLocation());
        if (bAdvance && Dt > 0.0)
        {
            const FVector Travel = Panel.Previous - Target;
            Panel.Lag = Panel.bTracked && Travel.SizeSquared() < 25.0 * 25.0
                ? (Panel.Lag * Retain + Travel * (0.55 * (1.0 - Retain) / (12.0 * Dt))).GetClampedToMaxSize(3.3)
                : FVector::ZeroVector;
            Panel.Previous = Target;
            Panel.bTracked = true;
        }
        if (!Panel.Lag.IsNearlyZero(0.001))
        {
            const FVector Drag = World.InverseTransformVectorNoScale(Panel.Lag);
            Aim(B, C, Pose[C].GetLocation() - Pose[B].GetLocation() + Drag, 1.0);
        }
        if (Panel.Kind == EPanel::Belt || Supported <= 0.0) { continue; }
        if (Panel.Kind == EPanel::Pleat)
        {
            // Include the free fabric beyond the last joint. Test the hem itself
            // against the bed and bend at the waistband, keeping both link lengths.
            const FVector Waist = ReferencePose[A].GetLocation() - ReferencePose[HipsIndex].GetLocation();
            const FVector Radial = Waist.GetSafeNormal2D();
            const bool bLong = Waist.Z < 5.0;
            const FVector Hem = Radial * (bLong ? 5.7 : 4.6) - FVector::UpVector * (bLong ? 10.2 : 12.6);
            const FQuat EdgeRotation = Pose[C].GetRotation() * ReferencePose[C].GetRotation().Inverse();
            const FVector Contact = Pose[C].GetLocation() + EdgeRotation.RotateVector(Hem);
            const FVector Span = Contact - Pose[A].GetLocation();
            const double Down = FMath::Max(0.0, -Pelvis.RotateVector(Radial).Z);
            const double Margin = 1.5 + Down * (bLong ? 4.7 : 3.8) - OnSide * 1.7;
            if (Contact.Z < Margin)
            {
                const double Limit = FMath::Clamp((Margin - Pose[A].GetLocation().Z) / FMath::Max(Span.Size(), 1.0), -1.0, 1.0);
                // The downward panel passes through vertical during the pivot.
                // Bias it outwards there so its azimuth cannot flip in one frame.
                const double NearVertical = 1.0 - FMath::SmoothStep(4.0, 19.0, Span.Size2D());
                const FVector Bias = (Sign * Across + Pelvis.RotateVector(Radial)).GetSafeNormal2D();
                const FVector Flat = (Span + Bias * (NearVertical * 10.0)).GetSafeNormal2D(UE_SMALL_NUMBER, Bias);
                const FVector Dir = FVector(0, 0, Limit) + Flat * FMath::Sqrt(1.0 - Limit * Limit);
                const FQuat Turn = FQuat::FindBetweenNormals(Span.GetSafeNormal(), Dir);
                RotateJoint(Pose, A, FQuat::Slerp(FQuat::Identity, Turn, Supported));
            }
            Raise(A, 2.0);
            Raise(B, 2.0);
            Raise(C, 2.0);
            if (bLong && FMath::Abs(Waist.X) < 2.0)
            {
                // The ties start beyond the cardigan hem. Fold the knots and their
                // ribbons together rather than levering the entire panel upwards.
                for (int32 Tie : Subtrees[C])
                {
                    if (Parents[Tie] != C || Subtrees[Tie].Num() < 3) { continue; }
                    const FVector Bow = Pose[Tie].GetLocation();
                    const double Load = Supported * (1.0 - FMath::SmoothStep(1.5, 9.0, Bow.Z));
                    if (Load <= 0.0) { continue; }
                    Shift(Tie, FVector::UpVector * (Load * FMath::Max(0.0, 4.8 - Bow.Z)));
                    const FQuat Delta = Pose[Tie].GetRotation() * ReferencePose[Tie].GetRotation().Inverse();
                    const FVector Loop = Delta.RotateVector(FVector(-4.0, Sign * 7.0, -5.0));
                    const FVector Flat = Loop.GetSafeNormal2D(UE_SMALL_NUMBER, -FVector::ForwardVector);
                    RotateJoint(Pose, Tie, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(
                        Loop.GetSafeNormal(), Flat), Load));
                }
            }
            if (bLong && FMath::Abs(Waist.Y) > 11.0 && Waist.X > -2.0)
            {
                // Flatten the two opposing creases beside the bow. The upper band
                // must clear the bed without pushing the lower edge up into the leg.
                const double Press = Supported * FMath::SmoothStep(0.40, 0.91, -Sign * Across.Z);
                const auto FoldBand = [&](int32 Bone, double Roll, double Y, double Z)
                {
                    const FQuat Turn(FVector::ForwardVector, -Sign * Press * FMath::DegreesToRadians(Roll));
                    Pose[Bone].SetRotation(Turn * Pose[Bone].GetRotation());
                    Pose[Bone].AddToTranslation(Press * FVector(0, -Sign * Y, Z));
                };
                if (Press > 0.0 && Waist.X > 2.0)
                {
                    FoldBand(A, -67, 0.0, 2.7);
                    FoldBand(B, -67, 0.5, 1.1);
                    FoldBand(C, -38, 0.0, -0.5);
                }
                else if (Press > 0.0)
                {
                    FoldBand(A, 5, -1.0, 3.4);
                    FoldBand(B, 21, 1.5, 0.0);
                    RotateJoint(Pose, C, FQuat(FVector::ForwardVector, -Sign * Press * FMath::DegreesToRadians(22.0)));
                    Shift(C, Press * FVector(0, -Sign * 2.5, -2.2));
                    for (int32 Tie : Subtrees[C])
                    {
                        if (Parents[Tie] == C) { Shift(Tie, Press * FVector(0, -Sign * 3.7, -1.2)); }
                    }
                }
            }
            continue;
        }
        const double Margin = Panel.Kind == EPanel::Side ? 1.0 - OnSide : 1.0;
        Raise(A, 2.5 * Margin);
        Raise(B, 4.0 * Margin);
        const double Height = Pose[C].GetLocation().Z;
        if (Height < 3.0 * Margin)
        {
            const FVector Span = Pose[C].GetLocation() - Pose[B].GetLocation();
            const double Pressure = 1.0 - FMath::SmoothStep(0.0, 12.0, Span.Size2D());
            const FVector Outward = FVector(0, Sign * Pressure * 7.0, 0);
            Aim(B, C, Span + Outward + FVector::UpVector * (3.0 * Margin - Height), Supported);
            Raise(B, Pose[B].GetLocation().Z + 2.5 * Margin - Pose[C].GetLocation().Z);
        }
    }

    // The train spans both rear chains. Their tips can be above the mattress
    // while the blended centre and the seams still cut through it. Resolve a
    // few shared contact samples using the same bind-to-pose mapping as skinning.
    if (Supported <= 0.0 || Garment.Num() != 6 || !Pose.IsValidIndex(SpineIndex)) { return; }
    const FGarmentPanel* Back[2]{};
    const FGarmentPanel* Side[2]{};
    for (const FGarmentPanel& Panel : Garment)
    {
        if (Panel.Kind == EPanel::Back) { Back[Panel.Side] = &Panel; }
        if (Panel.Kind == EPanel::Side) { Side[Panel.Side] = &Panel; }
    }
    if (!Back[0] || !Back[1] || !Side[0] || !Side[1]) { return; }
    for (int32 I = 0; I < 2; ++I)
    {
        const double S = I ? 1.0 : -1.0;
        const int32 Waist = Back[I]->Root, Train = Back[I]->Middle;
        const int32 Other = Back[1 - I]->Middle, Seam = Side[I]->Middle;
        const auto Height = [&](int32 Bone, double X, double Y, double Z)
        {
            const FVector P = ReferencePose[HipsIndex].GetLocation() + FVector(X, S * Y, Z);
            return Pose[Bone].TransformPosition(ReferencePose[Bone].InverseTransformPosition(P)).Z;
        };
        const auto LowerZ = [&](int32 Bone) { return Height(Bone, -7.7, 21.9, -9.3); };
        const auto UpperZ = [&](int32 Bone) { return Height(Bone, -6.5, 19.8, -5.2); };
        const int32 Gusset = Side[I]->Root;
        const double Lower = 0.44 * LowerZ(Gusset) + 0.21 * LowerZ(Seam) + 0.27 * LowerZ(Waist) + 0.08 * LowerZ(Train);
        const double Upper = 0.32 * UpperZ(HipsIndex) + 0.37 * UpperZ(Gusset) + 0.10 * UpperZ(Seam) + 0.21 * UpperZ(Waist);
        const double Corner = FMath::Max((0.3 - Lower) / 0.44, (0.3 - Upper) / 0.37);
        Pose[Gusset].AddToTranslation(FVector::UpVector * (Supported * FMath::Clamp(Corner, 0.0, 8.0)));
        const auto WaistZ = [&](int32 Bone) { return Height(Bone, -14.8, 5.8, -1.0); };
        const double Load = 0.53 * WaistZ(HipsIndex) + 0.18 * WaistZ(SpineIndex)
            + 0.22 * WaistZ(Waist) + 0.07 * WaistZ(Back[1 - I]->Root);
        Pose[Waist].AddToTranslation(FVector::UpVector * (Supported * FMath::Clamp((0.25 - Load) / 0.26, 0.0, 11.0)));
        const auto OuterZ = [&](int32 Bone) { return Height(Bone, -17.7, 22.9, -26.4); };
        const auto InnerZ = [&](int32 Bone) { return Height(Bone, -27.7, 9.5, -26.1); };
        const auto CenterZ = [&](int32 Bone) { return Height(Bone, -28.8, 0.0, -26.0); };
        const double Outer = 0.26 * OuterZ(Seam) + 0.14 * OuterZ(Waist) + 0.55 * OuterZ(Train) + 0.05 * OuterZ(Other);
        const double Inner = 0.11 * InnerZ(Waist) + 0.60 * InnerZ(Train) + 0.02 * InnerZ(Back[1 - I]->Root) + 0.27 * InnerZ(Other);
        const double Center = 0.12 * CenterZ(Waist) + 0.49 * CenterZ(Train) + 0.39 * CenterZ(Other);
        const double Lift = FMath::Max3((0.4 - Outer) / 0.55, (0.8 - Inner) / 0.76, (0.9 - Center) / 0.65);
        Shift(Train, FVector::UpVector * (Supported * FMath::Clamp(Lift, 0.0, 16.0)));
    }
}

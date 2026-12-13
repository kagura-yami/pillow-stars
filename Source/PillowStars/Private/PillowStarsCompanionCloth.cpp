#include "PillowStarsCompanion.h"

void UPillowStarsCompanionRig::FindGarmentBones()
{
    TArray<int32> Bones;
    if (ReferencePose.IsValidIndex(HipsIndex) && Legs[0].IsValid() && Legs[1].IsValid())
    {
        for (int32 Row = 1; Row <= FPillowStarsDrape::Rings; ++Row)
        {
            for (int32 Col = 0; Col < FPillowStarsDrape::Columns; ++Col)
            {
                Bones.Add(GetBoneIndex(FName(*FString::Printf(TEXT("PS_Drape_%d_%02d"), Row, Col))));
            }
        }
    }
    Drape.Bind(ReferencePose, HipsIndex, Bones);
    Ribbon.Bind(ReferencePose, *this);
    Belt[0] = GetBoneIndex(TEXT("Sailor_belt_2"));
    Belt[1] = GetBoneIndex(TEXT("Sailor_belt_001"));
    Belt[2] = GetBoneIndex(TEXT("Sailor_belt_002"));
}

void UPillowStarsCompanionRig::ApplyGarment(TArray<FTransform>& Pose, bool bAdvance)
{
    if (Pose.Num() != ReferencePose.Num()) { return; }
    if (Drape.IsBound())
    {
        const FTransform& World = GetComponentTransform();
        if (GarmentBed.IsValid() && !Entrance)
        {
            // Some authored rolls put the lower knee inside the mattress. Leave
            // room for the knee and compressed fabric, keeping the ankle planted.
            const FVector Up = GarmentBed.Up;
            const auto AboveBed = [&](int32 Bone)
            {
                return ((World.TransformPosition(Pose[Bone].GetLocation()) - GarmentBed.Center) | Up)
                    - GarmentBed.HalfExtents.Z;
            };
            const double LowerHip = FMath::Min(AboveBed(Legs[0].Upper), AboveBed(Legs[1].Upper));
            const double Offset = FMath::Abs(ReferencePose[HipsIndex].GetLocation().Z - ReferencePose[Legs[0].Upper].GetLocation().Z);
            const double Cut = FMath::SmoothStep(4.0, 11.0, Offset);
            const double Clearance = 10.0 + 4.2 * Cut;
            const FQuat Facing = World.GetRotation() * Pose[HipsIndex].GetRotation() * ReferencePose[HipsIndex].GetRotation().Inverse();
            // Short-waisted rigs run out of room at the fixed waistband
            // sooner. Ease into the available hip flexion, leaving the torso,
            // planted hand and the angle of the pelvis untouched.
            const double Limit = FMath::DegreesToRadians(103.0 + Cut * 27.0);
            const double Ease = FMath::DegreesToRadians(6.0);
            const FVector Across = World.InverseTransformVectorNoScale(Facing.GetAxisY());
            const double Resting = 1.0 - FMath::SmoothStep(0.25, 0.78, FMath::Abs(Facing.GetAxisZ() | Up));
            const FVector Pelvis = World.TransformPosition(Pose[HipsIndex].GetLocation()) - GarmentBed.Center;
            const double InBed = FMath::Min(GarmentBed.HalfExtents.X - FMath::Abs(Pelvis | GarmentBed.Outward),
                GarmentBed.HalfExtents.Y - FMath::Abs(Pelvis | Up.Cross(GarmentBed.Outward)));
            // A thin layer of folded cloth bears part of the weight. Keep
            // shoulders, hands and head planted while the pelvis settles.
            const double Rise = FMath::Clamp(Clearance - LowerHip, 0.0, 2.15) * Resting
                * FMath::SmoothStep(0.0, 12.0, InBed) * FMath::SmoothStep(-1.0, 5.0, LowerHip);
            const FVector SupportLift = World.InverseTransformVector(Up * Rise);
            Pose[HipsIndex].AddToTranslation(SupportLift);
            for (const FLimb& Leg : Legs)
            {
                const FVector Hip = Pose[Leg.Upper].GetLocation();
                const FVector Knee = Pose[Leg.Lower].GetLocation();
                const FVector Foot = Pose[Leg.End].GetLocation();
                const FVector D = World.TransformPosition(Knee) - GarmentBed.Center;
                const FVector X = GarmentBed.Outward;
                const double Inset = FMath::Min(GarmentBed.HalfExtents.X - FMath::Abs(D | X),
                    GarmentBed.HalfExtents.Y - FMath::Abs(D | Up.Cross(X)));
                const double Height = (D | Up) - GarmentBed.HalfExtents.Z;
                const double Lift = FMath::Max(0.0, 10.0 - Height) * FMath::SmoothStep(0.0, 12.0, Inset)
                    * FMath::SmoothStep(-6.0, 2.0, Height);
                const FVector Thigh = Facing.UnrotateVector(World.TransformVectorNoScale(Knee - Hip));
                const double Flex = FMath::Atan2(Thigh.X, -Thigh.Z);
                const double Excess = FMath::Max(0.0, Flex - Limit + Ease);
                const double Bend = (Excess < 2.0 * Ease ? Excess * Excess / (4.0 * Ease) : Excess - Ease)
                    * FMath::SmoothStep(0.0, 12.0, InBed) * FMath::SmoothStep(12.0, 26.0, Height);
                if (Rise + Lift + Bend < UE_SMALL_NUMBER) { continue; }
                for (int32 Index : Subtrees[Leg.Upper]) { Pose[Index].AddToTranslation(SupportLift); }
                const FVector Target = FQuat(Across, Bend).RotateVector(Knee - Hip) + World.InverseTransformVector(Up * Lift);
                RotateJoint(Pose, Leg.Upper, FQuat::FindBetweenVectors(Knee - Hip, Target - SupportLift));
                const FVector Adjusted = Pose[Leg.Lower].GetLocation();
                RotateJoint(Pose, Leg.Lower, FQuat::FindBetweenVectors(Pose[Leg.End].GetLocation() - Adjusted, Foot - Adjusted));
            }
        }
        FPillowStarsBedOccluder Support = GarmentBed;
        if (!Support.IsValid() && !Entrance)
        {
            // Manual placement without a scan still has a known seat plane.
            Support = {World.GetLocation() - FVector::UpVector * 8.0, World.GetUnitAxis(EAxis::X), FVector(120, 100, 8)};
        }
        if (bAdvance)
        {
            FPillowStarsDrape::FFrame Frame;
            Frame.Waist = FTransform(Pose[HipsIndex].GetRotation() * ReferencePose[HipsIndex].GetRotation().Inverse(),
                Pose[HipsIndex].GetLocation()) * World;
            const auto Position = [&](int32 Index) { return World.TransformPosition(Pose[Index].GetLocation()); };
            for (int32 Side = 0; Side < 2; ++Side)
            {
                Frame.Hip[Side] = Position(Legs[Side].Upper);
                Frame.Knee[Side] = Position(Legs[Side].Lower);
                Frame.Ankle[Side] = Position(Legs[Side].End);
            }

            Drape.Advance(Frame, BodyStepSeconds, Support);
        }
        Drape.Skin(Pose, World);
        Ribbon.Apply(Pose, World, BodyStepSeconds, Support, bAdvance);
    }
    else if (Pose.IsValidIndex(Belt[0]) && Pose.IsValidIndex(Belt[1]) && Pose.IsValidIndex(Belt[2]))
    {
        // Chiffon's leg-mounted accessory has no garment surface.
        const double Weight = (Entrance ? FMath::SmoothStep(0.10, 0.82, Entrance->Sit) : 1.0)
            * (1.0 - ActivityPose.BedSupport);
        const auto Aim = [&](int32 Bone, int32 Child, const FVector& Direction)
        {
            const FVector From = (Pose[Child].GetLocation() - Pose[Bone].GetLocation()).GetSafeNormal();
            if (Weight > 0.0 && !From.IsNearlyZero())
            {
                const FQuat Turn = FQuat::FindBetweenNormals(From, Direction.GetSafeNormal());
                RotateJoint(Pose, Bone, FQuat::Slerp(FQuat::Identity, Turn, Weight));
            }
        };
        Aim(Belt[0], Belt[1], FVector(0.84, 0.46, -0.30));
        Aim(Belt[1], Belt[2], FVector(0.18, 0.11, -0.98));
    }
}

#include "PillowStarsCompanion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

void UPillowStarsCompanion::SetLightWarmth(float Warmth, const FVector& MoonDirection)
{
    TargetWarmth = FMath::Clamp(Warmth, -1.0f, 1.0f);
    if (MotionRig) { MotionRig->SetMoonDirection(MoonDirection); }
}

void UPillowStarsCompanionRig::SetMoonDirection(const FVector& Direction)
{
    // Preserve an overhead soft box even when the moon is near the horizon.
    // Only the selected sky can steer this light, never the tracked camera.
    const FVector Ceiling(-0.33, -0.50, 0.80);
    const FVector Sky(Direction.X, Direction.Y, FMath::Max(0.0, Direction.Z));
    TargetKey = (Ceiling + 0.72 * Sky.GetClampedToMaxSize(1.0)).GetSafeNormal();
}

void UPillowStarsCompanionRig::AdvanceLight(float Step, bool bSnap)
{
    if (LightKey == TargetKey) { return; }
    LightKey = bSnap || LightKey.Equals(TargetKey, 0.001) ? TargetKey
        : FMath::VInterpTo(LightKey, TargetKey, Step, 7.0f).GetSafeNormal();
}

void UPillowStarsCompanionRig::BuildContactShadows(UMaterialInstanceDynamic* Material)
{
    auto* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!Plane || !Material || !ContactShadows.IsEmpty()) { return; }
    // Heel/toe pairs on the floor, pelvis and shoulders on the mattress.
    // A shared translucent material reads the density of each patch from CPD 0.
    for (int32 I = 0; I < 4; ++I)
    {
        auto* Patch = NewObject<UStaticMeshComponent>(GetOwner());
        Patch->SetupAttachment(this);
        Patch->SetAbsolute(true, true, true);
        Patch->SetStaticMesh(Plane);
        Patch->SetMaterial(0, Material);
        Patch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Patch->SetGenerateOverlapEvents(false);
        Patch->SetCastShadow(false);
        Patch->SetVisibility(false);
        Patch->RegisterComponent();
        if (I < 2) { Patch->SetCustomPrimitiveDataFloat(1, 1.0f); }
        ContactShadows.Add(Patch);
    }
}

void UPillowStarsCompanionRig::SetContactVisibility(float Opacity)
{
    ShadowOpacity = Opacity;
    if (Opacity <= UE_KINDA_SMALL_NUMBER)
    {
        for (UStaticMeshComponent* Patch : ContactShadows)
        {
            if (Patch->GetVisibleFlag()) { Patch->SetVisibility(false); }
        }
    }
}

void UPillowStarsCompanionRig::ProjectContacts(const TArray<FTransform>& Pose)
{
    if (ShadowOpacity <= UE_KINDA_SMALL_NUMBER) { return; }
    const FTransform& World = GetComponentTransform();
    // One CPD write for the entire skinned mesh, shared across all of its material slots.
    // Use the final transforms after IK and pillow support. Static fallback meshes use
    // the material's default key and do not sample skeletal occlusion.
    if (Pose.IsValidIndex(HeadIndex) && Pose.IsValidIndex(NeckIndex))
    {
        float Data[20]{};
        const auto Pack = [&](int32 Index, const FVector& V)
        {
            Data[Index] = float(V.X);
            Data[Index + 1] = float(V.Y);
            Data[Index + 2] = float(V.Z);
        };
        const FVector Head = Pose[HeadIndex].GetLocation();
        const FVector Crown = (Head - Pose[NeckIndex].GetLocation()).GetSafeNormal();
        Pack(0, World.TransformPosition(Head + Crown * 10.0));
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Arm = Arms[Side];
            const FVector Palm = Pose.IsValidIndex(Arm.End) && Pose.IsValidIndex(Arm.Extension)
                ? FMath::Lerp(Pose[Arm.End].GetLocation(), Pose[Arm.Extension].GetLocation(), 0.62)
                : FVector(0, 0, -1000);
            Pack(4 + 4 * Side, World.TransformPosition(Palm));
        }
        Pack(12, LightKey);
        Pack(16, World.TransformVectorNoScale(Crown));
        SetCustomPrimitiveDataFloatArray(0, MakeArrayView(Data));
    }
    if (ContactShadows.IsEmpty()) { return; }
    const auto Hide = [&](int32 I)
    {
        if (ContactShadows[I]->GetVisibleFlag()) { ContactShadows[I]->SetVisibility(false); }
    };
    const auto Project = [&](int32 Index, FVector Center, double Surface, FVector Axis,
        double Length, double Width, double Strength, double SoftOffset)
    {
        const float Density = static_cast<float>(Strength * ShadowOpacity);
        if (Density < 0.004f) { Hide(Index); return; }
        UStaticMeshComponent* Patch = ContactShadows[Index];
        // Bias the broad penumbra away from the key. Contact stays under
        // the shoe; higher body parts can cast a slightly longer shadow.
        Center -= LightKey * SoftOffset;
        Center.Z = Surface + 0.22;
        const FRotator Yaw(0.0, FMath::RadiansToDegrees(FMath::Atan2(Axis.Y, Axis.X)), 0.0);
        const FTransform Projection(Yaw, Center, FVector(Length * 0.01, Width * 0.01, 1.0));
        const FTransform& Current = Patch->GetComponentTransform();
        if (!Current.GetLocation().Equals(Center, 0.035)
            || !Current.GetRotation().Equals(Projection.GetRotation(), 0.001)
            || !Current.GetScale3D().Equals(Projection.GetScale3D(), 0.001))
        {
            Patch->SetWorldTransform(Projection);
        }
        Patch->SetCustomPrimitiveDataFloat(0, FMath::RoundToFloat(Density * 255.0f) / 255.0f);
        if (!Patch->GetVisibleFlag()) { Patch->SetVisibility(true); }
    };

    const bool bMattress = GarmentBed.IsValid() && Pose.IsValidIndex(HipsIndex)
        && Pose.IsValidIndex(ChestIndex) && Pose.IsValidIndex(NeckIndex);
    const double Top = GarmentBed.Center.Z + GarmentBed.HalfExtents.Z;
    // Reuse the two foot patches for the supported legs during recline.
    // Dangling legs never cast onto an imaginary floor behind the mattress.
    for (int32 I = 0; I < 2; ++I)
    {
        const FLimb& Leg = Legs[I];
        if (!Entrance && bMattress && Leg.IsValid())
        {
            const FVector Knee = World.TransformPosition(Pose[Leg.Lower].GetLocation());
            const FVector Ankle = World.TransformPosition(Pose[Leg.End].GetLocation());
            const double Gap = FMath::Min(Knee.Z, Ankle.Z) - Top;
            const double Support = FMath::SmoothStep(-3.0, 2.0, Gap)
                * (1.0 - FMath::SmoothStep(10.0, 25.0, Gap));
            const double Span = FVector::Dist2D(Ankle, Knee);
            Project(I, FMath::Lerp(Knee, Ankle, 0.33), Top, Ankle - Knee,
                32.0 + 1.35 * Span, 29.0, 0.28 * Support, 4.5);
            continue;
        }
        if (!Entrance || !Pose.IsValidIndex(Leg.End) || !Pose.IsValidIndex(Leg.Extension))
        {
            Hide(I);
            continue;
        }
        const double Floor = Entrance->Floor.GetLocation().Z;
        const FVector Heel = World.TransformPosition(Pose[Leg.End].TransformPosition(ShoeOffsets[I][0]));
        const FVector Toe = World.TransformPosition(Pose[Leg.Extension].TransformPosition(ShoeOffsets[I][1]));
        const double Lift = FMath::Max(0.0, FMath::Min(Heel.Z, Toe.Z) - Floor);
        const double Weight = 0.5 + 0.32 * FMath::Clamp((Heel.Z - Toe.Z) / 10.0, -1.0, 1.0);
        const double Fade = (1.0 - FMath::SmoothStep(0.0, 18.0, Lift))
            * (1.0 - FMath::SmoothStep(0.58, 0.98, Entrance->Sit));
        const double Length = 26.0 + FVector::Dist2D(Heel, Toe);
        Project(I, FMath::Lerp(Heel, Toe, Weight), Floor, Toe - Heel,
            Length + 0.65 * Lift, 23.0 + 0.50 * Lift, 0.48 * Fade, 0.9 + 0.32 * Lift);
    }

    if (!bMattress)
    {
        Hide(2);
        Hide(3);
        return;
    }
    const FVector Hip = World.TransformPosition(Pose[HipsIndex].GetLocation());
    const FVector Chest = World.TransformPosition(FMath::Lerp(Pose[ChestIndex].GetLocation(),
        Pose[NeckIndex].GetLocation(), 0.70));
    const double HipWeight = 1.0 - FMath::SmoothStep(13.0, 36.0, Hip.Z - Top);
    // A short rig can have a low chest while seated. A second patch would
    // stack with the pelvis until the upper body actually reclines.
    const double Vertical = FMath::Abs((Chest - Hip).GetSafeNormal().Z);
    const double TorsoWeight = (1.0 - FMath::SmoothStep(14.0, 31.0, Chest.Z - Top))
        * (1.0 - FMath::SmoothStep(0.48, 0.88, Vertical));
    // Clip to the bed's actual footprint in the material, even at a corner.
    const FVector Along = (Chest - Hip).GetSafeNormal2D();
    const FVector Seat = Hip - Along * (7.0 * TorsoWeight);
    Project(2, Seat, Top, World.GetUnitAxis(EAxis::X), 80.0, 88.0 - 22.0 * TorsoWeight,
        (0.43 - 0.10 * TorsoWeight) * HipWeight, 3.0);
    Project(3, Chest, Top, Chest - Hip, 77.0, 69.0, 0.35 * TorsoWeight, 5.0);
}

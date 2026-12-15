#include "PillowStarsCompanion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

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
        Patch->SetStaticMesh(Plane);
        Patch->SetMaterial(0, Material);
        Patch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Patch->SetGenerateOverlapEvents(false);
        Patch->SetCastShadow(false);
        Patch->SetVisibility(false);
        Patch->RegisterComponent();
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
    if (ContactShadows.IsEmpty() || ShadowOpacity <= UE_KINDA_SMALL_NUMBER) { return; }
    const FTransform& World = GetComponentTransform();
    const auto Hide = [&](int32 I)
    {
        if (ContactShadows[I]->GetVisibleFlag()) { ContactShadows[I]->SetVisibility(false); }
    };
    const auto Project = [&](int32 Index, FVector Center, double Surface, FVector Axis,
        double Length, double Width, double Strength)
    {
        const float Density = static_cast<float>(Strength * ShadowOpacity);
        if (Density < 0.004f) { Hide(Index); return; }
        UStaticMeshComponent* Patch = ContactShadows[Index];
        Center.Z = Surface + 0.22;
        const FRotator Yaw(0.0, FMath::RadiansToDegrees(FMath::Atan2(Axis.Y, Axis.X)), 0.0);
        const FTransform Projection(Yaw, Center, FVector(Length * 0.01, Width * 0.01, 1.0));
        if (!Patch->GetComponentTransform().Equals(Projection, 0.0001)) { Patch->SetWorldTransform(Projection); }
        Patch->SetCustomPrimitiveDataFloat(0, FMath::RoundToFloat(Density * 255.0f) / 255.0f);
        if (!Patch->GetVisibleFlag()) { Patch->SetVisibility(true); }
    };

    // The floor is known during entry. Keep it through sitting down, then
    // release the shadows rather than projecting onto an assumed floor.
    for (int32 I = 0; I < 2; ++I)
    {
        const FLimb& Leg = Legs[I];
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
        Project(I, FMath::Lerp(Heel, Toe, Weight), Floor, Toe - Heel, 39.0 + Lift, 21.0 + Lift, 0.46 * Fade);
    }

    if (!GarmentBed.IsValid() || !Pose.IsValidIndex(HipsIndex) || !Pose.IsValidIndex(ChestIndex))
    {
        Hide(2);
        Hide(3);
        return;
    }
    const FVector Hip = World.TransformPosition(Pose[HipsIndex].GetLocation());
    const FVector Chest = World.TransformPosition(Pose[ChestIndex].GetLocation());
    const double Top = GarmentBed.Center.Z + GarmentBed.HalfExtents.Z;
    const double HipWeight = 1.0 - FMath::SmoothStep(13.0, 36.0, Hip.Z - Top);
    // A short rig can have a low chest while seated. A second patch would
    // stack with the pelvis until the upper body actually reclines.
    const double Vertical = FMath::Abs((Chest - Hip).GetSafeNormal().Z);
    const double TorsoWeight = (1.0 - FMath::SmoothStep(14.0, 31.0, Chest.Z - Top))
        * (1.0 - FMath::SmoothStep(0.48, 0.88, Vertical));
    // Clip to the bed's actual footprint in the material, even at a corner.
    Project(2, Hip, Top, World.GetUnitAxis(EAxis::X), 71.0, 82.0, 0.41 * HipWeight);
    Project(3, Chest, Top, Chest - Hip, 85.0, 66.0, 0.34 * TorsoWeight);
}

#include "PillowStarsAtmosphere.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "StaticMeshAttributes.h"

namespace
{
const FName Starlight(TEXT("Starlight"));
const FName Tint(TEXT("Tint"));
constexpr double RainHeight = 550.0;
constexpr double RainFloor = -125.0;

UStaticMesh* CreateCrescent(UObject* Outer, UMaterialInterface* Material)
{
    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    Attributes.GetVertexInstanceUVs().SetNumChannels(1);
    TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
    TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Binormals = Attributes.GetVertexInstanceBinormalSigns();
    const FPolygonGroupID Surface = Description.CreatePolygonGroup();
    const FName MaterialSlot(TEXT("Moonlight"));
    Attributes.GetPolygonGroupMaterialSlotNames()[Surface] = MaterialSlot;
    const auto AddVertex = [&](float X, float Y)
    {
        const FVertexID Vertex = Description.CreateVertex();
        Positions[Vertex] = FVector3f(X, Y, 0.0f);
        const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
        Normals[Instance] = FVector3f::UpVector;
        Tangents[Instance] = FVector3f::ForwardVector;
        Binormals[Instance] = 1.0f;
        return Instance;
    };

    constexpr float Radius = 78.0f;
    constexpr float Shift = 0.36f;
    constexpr int32 Segments = 40;
    const float OuterAngle = FMath::Acos(-Shift * 0.5f);
    const float InnerAngle = FMath::Acos(Shift * 0.5f);
    FVertexInstanceID PreviousOuter;
    FVertexInstanceID PreviousInner;
    for (int32 Index = 0; Index <= Segments; ++Index)
    {
        const float Phase = 1.0f - 2.0f * Index / Segments;
        const FVertexInstanceID Rim = AddVertex(Radius * FMath::Cos(Phase * OuterAngle), Radius * FMath::Sin(Phase * OuterAngle));
        const bool bTip = Index == 0 || Index == Segments;
        const FVertexInstanceID Cutout = bTip
            ? Rim
            : AddVertex(Radius * (FMath::Cos(Phase * InnerAngle) - Shift), Radius * FMath::Sin(Phase * InnerAngle));
        if (Index > 0)
        {
            const FVertexInstanceID Triangle[] = {PreviousOuter, Rim, PreviousInner};
            if (Index > 1)
            {
                Description.CreateTriangle(Surface, Triangle);
            }
            if (Index < Segments)
            {
                const FVertexInstanceID TipTriangle[] = {PreviousInner, Rim, Cutout};
                Description.CreateTriangle(Surface, TipTriangle);
            }
        }
        PreviousOuter = Rim;
        PreviousInner = Cutout;
    }

    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer);
    FStaticMaterial& Slot = Mesh->GetStaticMaterials().Emplace_GetRef(Material, MaterialSlot);
    // The runtime build leaves streaming metadata unset. This solid-color mesh uses no textures.
    Slot.UVChannelData = FMeshUVChannelInfo(0.0f);
    UStaticMesh::FBuildMeshDescriptionsParams Options;
    Options.bFastBuild = true;
    Options.bCommitMeshDescription = false;
    Options.bMarkPackageDirty = false;
    return Mesh->BuildFromMeshDescriptions({&Description}, Options) ? Mesh : nullptr;
}
}

void UPillowStarsAtmosphere::Build(float InDetailScale)
{
    DetailScale = InDetailScale;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Drop = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Stars.M_Stars"));
    UMaterialInterface* Moonlight = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    if (!Plane || !Drop || !Moonlight)
    {
        return;
    }

    RainMaterial = UMaterialInstanceDynamic::Create(Drop, this);
    Rain = NewObject<UInstancedStaticMeshComponent>(GetOwner());
    Rain->SetupAttachment(this);
    Rain->SetStaticMesh(Plane);
    Rain->SetMaterial(0, RainMaterial);
    Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Rain->SetCastShadow(false);
    Rain->SetVisibility(false);

    FRandomStream Random(7819);
    constexpr int32 DropCount = 96;
    Drops.Reserve(DropCount);
    RainTransforms.SetNum(DropCount);
    for (int32 Index = 0; Index < DropCount; ++Index)
    {
        const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
        const float Distance = Random.FRandRange(570.0f, 960.0f);
        Drops.Add({FVector(Distance * FMath::Cos(Angle), Distance * FMath::Sin(Angle), Random.FRandRange(0, RainHeight)),
            Random.FRandRange(78, 175), Random.FRandRange(0.09f, 0.21f)});
        RainTransforms[Index] = FTransform::Identity;
    }
    Rain->AddInstances(RainTransforms, false, false, false);
    Rain->RegisterComponent();

    MoonMaterial = UMaterialInstanceDynamic::Create(Moonlight, this);
    Moon = NewObject<UStaticMeshComponent>(GetOwner());
    Moon->SetupAttachment(this);
    Moon->SetStaticMesh(CreateCrescent(this, Moonlight));
    Moon->SetMaterial(0, MoonMaterial);
    Moon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Moon->SetCastShadow(false);
    const FVector Direction = FRotator(26, -14, 0).Vector();
    Moon->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXZ(FVector::RightVector, -Direction).Rotator(),
        Direction * 5100.0, FVector::OneVector));
    Moon->SetVisibility(false);
    Moon->RegisterComponent();
    SetSessionFade(1.0f);
    UE_LOG(LogTemp, Display, TEXT("Pillow Stars: rain and crescent scenes loaded."));
}

void UPillowStarsAtmosphere::Show(bool bShowRain, bool bShowMoon)
{
    if (Rain && Moon)
    {
        Rain->SetVisibility(bShowRain);
        Moon->SetVisibility(bShowMoon);
        if (bShowRain)
        {
            Advance(0.0f);
        }
    }
}

void UPillowStarsAtmosphere::PositionMoon(const FVector& Eye, const FRotator& ViewRotation)
{
    if (Moon)
    {
        const FRotator Look(FMath::Clamp(ViewRotation.Pitch + 16.0, -76.0, 76.0), ViewRotation.Yaw - 11.0, 0.0);
        const FVector Direction = Look.Vector();
        const FVector Horizontal = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
        Moon->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Horizontal, -Direction).Rotator(),
            Eye + Direction * 5100.0, FVector(1.22)));
    }
}

void UPillowStarsAtmosphere::SetSessionFade(float Fade)
{
    if (RainMaterial && MoonMaterial)
    {
        RainMaterial->SetScalarParameterValue(Starlight, 0.083f * DetailScale * Fade);
        MoonMaterial->SetVectorParameterValue(Tint, FLinearColor(0.24f, 0.28f, 0.31f) * (0.69f * DetailScale * Fade));
    }
}

void UPillowStarsAtmosphere::Advance(float DeltaSeconds)
{
    if (!Rain || !Rain->IsVisible())
    {
        return;
    }

    RainTime += DeltaSeconds;
    const FVector Slant(0.08, -0.14, -1.0);
    for (int32 Index = 0; Index < Drops.Num(); ++Index)
    {
        const FRainDrop& Drop = Drops[Index];
        const double Phase = FMath::Fmod(Drop.Position.Z + RainTime * Drop.Speed, RainHeight);
        const FVector Position(Drop.Position.X + Slant.X * Phase, Drop.Position.Y + Slant.Y * Phase, RainFloor + RainHeight - Phase);
        const double Edge = FMath::Clamp(FMath::Min(Phase, RainHeight - Phase) / 45.0, 0.02, 1.0);
        RainTransforms[Index] = FTransform(FRotationMatrix::MakeFromXZ(Slant, -Position).Rotator(), Position,
            FVector(Drop.Length * Edge, 0.005 * DetailScale * Edge, 1.0));
    }
    Rain->BatchUpdateInstancesTransforms(0, RainTransforms, false, true, true);
}

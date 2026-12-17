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
const FName StarFade(TEXT("StarFade"));
const FName Tint(TEXT("Tint"));
const FName GlowTint(TEXT("GlowTint"));
constexpr double RainHeight = 550.0;
constexpr double RainTop = 425.0;
constexpr float MoonRadius = 78.0f;
constexpr double MoonDistanceScale = 96.0;
constexpr double MoonDistance = 5100.0 * MoonDistanceScale;
const FVector RainSlant(0.08, -0.14, -1.0);

// Up to four waves per light. Evaluate a short arc around the nearest sample,
// always from absolute time so frame skips and long sessions cannot accumulate error.
struct FLightWaves
{
    static constexpr int32 Count = 256;
    static constexpr double Step = UE_DOUBLE_TWO_PI / Count;
    FVector2D Samples[Count];

    FLightWaves()
    {
        for (int32 I = 0; I < Count; ++I)
        {
            Samples[I] = FVector2D(FMath::Sin(I * Step), FMath::Cos(I * Step));
        }
    }

    double Sin(double Angle) const
    {
        const int64 Index = FMath::TruncToInt64(Angle * (1.0 / Step) + 0.5);
        const FVector2D& Base = Samples[Index & (Count - 1)];
        // |X| <= pi/256, so the cubic remainder is below 1e-9.
        const double X = Angle - Index * Step;
        return Base.X + X * (Base.Y - X * (0.5 * Base.X + X * (1.0 / 6.0) * Base.Y));
    }
};

FTransform MoonTransform(const FVector& Center, const FVector& Direction, double Size = 1.0)
{
    const FVector Horizontal = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
    return FTransform(FRotationMatrix::MakeFromXZ(Horizontal, -Direction).ToQuat(),
        Center + Direction * MoonDistance, FVector(MoonDistanceScale * Size));
}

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

    constexpr float Shift = 0.36f;
    constexpr int32 Segments = 40;
    const float OuterAngle = FMath::Acos(-Shift * 0.5f);
    const float InnerAngle = FMath::Acos(Shift * 0.5f);
    FVertexInstanceID PreviousOuter;
    FVertexInstanceID PreviousInner;
    for (int32 Index = 0; Index <= Segments; ++Index)
    {
        const float Phase = 1.0f - 2.0f * Index / Segments;
        const FVertexInstanceID Rim = AddVertex(MoonRadius * FMath::Cos(Phase * OuterAngle), MoonRadius * FMath::Sin(Phase * OuterAngle));
        const bool bTip = Index == 0 || Index == Segments;
        const FVertexInstanceID Cutout = bTip
            ? Rim
            : AddVertex(MoonRadius * (FMath::Cos(Phase * InnerAngle) - Shift), MoonRadius * FMath::Sin(Phase * InnerAngle));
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
    Rain = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("AtmosphereRain"));
    Rain->SetupAttachment(this);
    Rain->SetStaticMesh(Plane);
    Rain->SetMaterial(0, RainMaterial);
    Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Rain->SetCastShadow(false);
    Rain->SetVisibility(false);

    FRandomStream Random(7819);
    struct FRainLayer
    {
        int32 Count;
        float Near;
        float Far;
        float MinSpeed;
        float MaxSpeed;
        float Width;
    };
    constexpr FRainLayer Layers[] = {
        {36, 550.0f, 820.0f, 128.0f, 184.0f, 0.0061f},
        {48, 940.0f, 1320.0f, 89.0f, 144.0f, 0.0048f},
    };
    for (const FRainLayer& Layer : Layers)
    {
        for (int32 Index = 0; Index < Layer.Count; ++Index)
        {
            const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
            const float Distance = Random.FRandRange(Layer.Near, Layer.Far);
            const FVector Start(Distance * FMath::Cos(Angle), Distance * FMath::Sin(Angle), RainTop);
            // Projecting -Position onto the plane perpendicular to the fall line cancels the motion along it.
            Drops.Add({Start, FRotationMatrix::MakeFromXZ(RainSlant, -Start).ToQuat(), Random.FRandRange(0, RainHeight),
                Random.FRandRange(Layer.MinSpeed, Layer.MaxSpeed), Random.FRandRange(0.09f, 0.21f), Layer.Width * DetailScale});
        }
    }
    RainTransforms.SetNum(Drops.Num());
    UpdateRainTransforms(0.0f);
    Rain->AddInstances(RainTransforms, false, false, false);
    Rain->RegisterComponent();

    if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Firelight.M_Firelight")))
    {
        FirelightMaterial = UMaterialInstanceDynamic::Create(Glow, this);
        Firelight = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("AtmosphereFirelight"));
        Firelight->SetupAttachment(this);
        Firelight->SetStaticMesh(Plane);
        Firelight->SetMaterial(0, FirelightMaterial);
        Firelight->SetNumCustomDataFloats(1);
        Firelight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Firelight->SetCastShadow(false);
        Firelight->SetVisibility(false);
        Firelight->RegisterComponent();
    }

    MoonMaterial = UMaterialInstanceDynamic::Create(Moonlight, this);
    Moon = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("AtmosphereMoon"));
    Moon->SetupAttachment(this);
    Moon->SetStaticMesh(CreateCrescent(this, Moonlight));
    Moon->SetMaterial(0, MoonMaterial);
    Moon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Moon->SetCastShadow(false);
    Moon->SetRelativeTransform(MoonTransform(FVector::ZeroVector, FRotator(26, -14, 0).Vector()));
    Moon->SetVisibility(false);
    Moon->RegisterComponent();

    UMaterialInterface* Earthshine = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_CelestialStars.M_CelestialStars"));
    if (Earthshine && Moon->GetStaticMesh())
    {
        MoonDiscMaterial = UMaterialInstanceDynamic::Create(Earthshine, this);
        MoonDiscMaterial->SetScalarParameterValue(Starlight, 0.055f * DetailScale);
        MoonDisc = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("AtmosphereMoonEarthshine"));
        MoonDisc->SetupAttachment(Moon);
        MoonDisc->SetStaticMesh(Plane);
        MoonDisc->SetMaterial(0, MoonDiscMaterial);
        MoonDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        MoonDisc->SetCastShadow(false);
        // The existing antialiased disc covers a UV radius of 0.123 on the 100 cm plane.
        MoonDisc->SetRelativeLocation(FVector(0, 0, -2.0));
        MoonDisc->SetRelativeScale3D(FVector(MoonRadius / 12.3));
        MoonDisc->SetVisibility(false);
        MoonDisc->RegisterComponent();
    }
    UE_LOG(LogTemp, Display, TEXT("Pillow Stars: rain and crescent scenes loaded."));
}

void UPillowStarsAtmosphere::Show(bool bShowRain, bool bShowMoon, bool bShowFireflies, bool bShowEmbers)
{
    const EFirelight Next = bShowFireflies ? EFirelight::Fireflies : bShowEmbers ? EFirelight::Embers : EFirelight::None;
    const bool bChangeFirelight = Firelight && SelectedFirelight != Next;
    const bool bChangeRain = Rain && Rain->GetVisibleFlag() != bShowRain;
    const bool bChangeMoon = Moon && Moon->GetVisibleFlag() != bShowMoon;
    if (bChangeRain)
    {
        Rain->SetVisibility(bShowRain);
    }
    if (bChangeMoon)
    {
        Moon->SetVisibility(bShowMoon, true);
    }
    if (bChangeFirelight)
    {
        SelectedFirelight = Next;
        Firelight->SetVisibility(Next != EFirelight::None);
    }
    if (bChangeRain || bChangeMoon || bChangeFirelight)
    {
        ApplyVisibleLight();
    }
}

FVector UPillowStarsAtmosphere::GetMoonDirection() const
{
    // The disc's local Z points back into the room. Its orientation is independent of parallax.
    return Moon ? -Moon->GetUpVector() : FVector::ZeroVector;
}

void UPillowStarsAtmosphere::PositionMoon(const FVector& Eye, const FRotator& ViewRotation)
{
    if (Moon)
    {
        const FRotator Look(FMath::Clamp(ViewRotation.Pitch + 16.0, -76.0, 76.0), ViewRotation.Yaw - 11.0, 0.0);
        Moon->SetWorldTransform(MoonTransform(Eye, Look.Vector(), 1.22));
    }
}

void UPillowStarsAtmosphere::SetSessionFade(float Fade)
{
    if (SessionFade != Fade)
    {
        SessionFade = Fade;
        ApplyVisibleLight();
    }
}

void UPillowStarsAtmosphere::ApplyVisibleLight()
{
    // GetVisibleFlag retains the user's scene choice even when the fade reaches zero.
    const bool bDark = SessionFade <= KINDA_SMALL_NUMBER;
    if (Firelight && Firelight->GetVisibleFlag())
    {
        if (!bDark && PreparedFirelight != SelectedFirelight)
        {
            PrepareFirelight();
        }
        FirelightMaterial->SetScalarParameterValue(StarFade, SessionFade);
        Firelight->SetHiddenInGame(bDark);
    }
    if (Rain && Rain->GetVisibleFlag())
    {
        RainMaterial->SetScalarParameterValue(Starlight, 0.080f * DetailScale * SessionFade);
        Rain->SetHiddenInGame(bDark);
    }
    if (Moon && Moon->GetVisibleFlag())
    {
        MoonMaterial->SetVectorParameterValue(Tint, FLinearColor(0.28f, 0.30f, 0.31f) * (0.69f * DetailScale * SessionFade));
        if (MoonDiscMaterial)
        {
            MoonDiscMaterial->SetScalarParameterValue(StarFade, 0.27f * SessionFade);
        }
        // Propagating even an unchanged value marks the child disc's render state dirty.
        if (Moon->bHiddenInGame != bDark)
        {
            Moon->SetHiddenInGame(bDark, true);
        }
    }
}

void UPillowStarsAtmosphere::Advance(float DeltaSeconds)
{
    if (DeltaSeconds <= 0.0f || !FMath::IsFinite(DeltaSeconds))
    {
        return;
    }

    if (Firelight && Firelight->IsVisible())
    {
        UpdateFirelight(DeltaSeconds);
    }
    if (Rain && Rain->IsVisible())
    {
        UpdateRainTransforms(DeltaSeconds);
        // UE 5.6 tracks TransformChanged per instance. A full state rebuild recreates the proxy every frame.
        Rain->BatchUpdateInstancesTransforms(0, RainTransforms, false, false, true);
    }
}

void UPillowStarsAtmosphere::PrepareFirelight()
{
    const bool bEmbers = SelectedFirelight == EFirelight::Embers;
    FirelightMaterial->SetVectorParameterValue(Tint,
        bEmbers ? FLinearColor(0.71f, 0.32f, 0.065f) : FLinearColor(0.42f, 0.54f, 0.10f));
    FirelightMaterial->SetVectorParameterValue(GlowTint,
        bEmbers ? FLinearColor(0.46f, 0.095f, 0.013f) : FLinearColor(0.18f, 0.34f, 0.025f));

    // Scatter the insects across a broad band. Sparks share a handful of low updrafts.
    // The planes face the room origin, never the tracked head. The material fades out nearby fragments.
    constexpr int32 Plumes = 14;
    constexpr int32 Count = Plumes * 9;
    FRandomStream Random(bEmbers ? 7513 : 4621);
    Motes.Reset(Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const double Angle = bEmbers
            ? 2.0 * PI * (Index % Plumes) / Plumes + Random.FRandRange(-0.14f, 0.14f)
            : 2.0 * PI * Index / Count + Random.FRandRange(-0.08f, 0.08f);
        const double Distance = Random.FRandRange(385.0f, 665.0f);
        const FVector Outward(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
        const FVector Side(-Outward.Y, Outward.X, 0.0);
        const double Height = bEmbers ? Random.FRandRange(-0.40f, -0.24f)
            : -0.31 + 0.81 * FMath::Square(Random.FRand());
        const FVector Anchor = Distance * (Outward + FVector::UpVector * Height);
        const double Lift = bEmbers ? Distance * Random.FRandRange(0.31f, 0.58f) : Random.FRandRange(7.0f, 22.0f);
        const double Frequency = bEmbers ? Random.FRandRange(0.049f, 0.083f) : Random.FRandRange(0.104f, 0.185f);
        const FVector Axis = bEmbers ? Side + FVector::UpVector * Random.FRandRange(-0.33f, 0.33f) : Side;
        const FQuat Rotation = FRotationMatrix::MakeFromXZ(Axis, -Anchor).ToQuat();
        const double Scale = Distance * Random.FRandRange(0.00032f, 0.00061f) * FMath::Sqrt(DetailScale);
        Motes.Add({Anchor, Side, Rotation, Random.FRand(), Frequency, Lift, Scale});
    }
    MoteTransforms.SetNum(Count);
    MotePulses.SetNum(Count);
    PreparedFirelight = SelectedFirelight;
    UpdateFirelight(0.0f);
}

int32 UPillowStarsAtmosphere::FindEveningLight(const FVector& Eye, const FVector& Forward) const
{
    if (!Firelight || SelectedFirelight == EFirelight::None || SelectedFirelight != PreparedFirelight) { return INDEX_NONE; }
    const FTransform& Frame = Firelight->GetComponentTransform();
    int32 Chosen = INDEX_NONE;
    double Best = 0.0;
    for (int32 Index = 0; Index < MoteTransforms.Num(); ++Index)
    {
        const FVector Point = Frame.TransformPosition(MoteTransforms[Index].GetLocation());
        const FVector Direction = (Point - Eye).GetSafeNormal();
        const double Facing = Direction | Forward;
        if (Facing < 0.79 || FMath::Abs(Direction.Z) > 0.42) { continue; }
        const double Score = Facing + 0.36 * MotePulses[Index];
        if (Score > Best) { Chosen = Index; Best = Score; }
    }
    return Chosen;
}

bool UPillowStarsAtmosphere::GetEveningLight(int32 Index, FVector& OutPoint) const
{
    if (!Firelight || SelectedFirelight == EFirelight::None || SelectedFirelight != PreparedFirelight
        || !MoteTransforms.IsValidIndex(Index)) { return false; }
    OutPoint = Firelight->GetComponentTransform().TransformPosition(MoteTransforms[Index].GetLocation());
    return true;
}

template<bool bReference>
void UPillowStarsAtmosphere::UpdateFirelight(float DeltaSeconds)
{
    static const FLightWaves Waves;
    const auto Sin = [](double Angle) { return bReference ? FMath::Sin(Angle) : Waves.Sin(Angle); };
    const bool bEmbers = PreparedFirelight == EFirelight::Embers;
    double& Time = bEmbers ? EmberTime : FireflyTime;
    Time += DeltaSeconds;
    for (int32 Index = 0; Index < Motes.Num(); ++Index)
    {
        const FMote& Mote = Motes[Index];
        const double Cycle = Time * Mote.Frequency + Mote.Phase;
        const double Phase = 2.0 * PI * Cycle;
        FVector Position = Mote.Anchor;
        FVector Scale(Mote.Scale, Mote.Scale, 1.0);
        if (bEmbers)
        {
            const double Age = FMath::Frac(Cycle);
            Position.Z += Mote.Lift * Age;
            Position += Mote.Side * ((9.0 + 19.0 * Age) * Sin(1.63 * Phase) + 21.0 * Age);
            Scale.X *= 0.68 - 0.22 * Age;
            Scale.Y *= 1.43 - 0.56 * Age;
            // Complete the fade before recycling, even for a missed frame at the loop boundary.
            MotePulses[Index] = FMath::SmoothStep(0.02, 0.17, Age) * (1.0 - FMath::SmoothStep(0.53, 0.97, Age));
        }
        else
        {
            Position.Z += Mote.Lift * Sin(0.47 * Phase);
            Position += Mote.Side * (25.0 * Sin(0.34 * Phase) + 6.0 * Sin(0.84 * Phase));
            const double Wave = 0.5 + 0.5 * Sin(Phase);
            MotePulses[Index] = 0.065 + 0.935 * Wave * (0.45 + 0.55 * Wave);
        }
        MoteTransforms[Index] = FTransform(Mote.Rotation, Position, Scale);
    }

    if (Firelight->GetInstanceCount() == 0)
    {
        Firelight->AddInstances(MoteTransforms, false, false, false);
    }
    else
    {
        Firelight->BatchUpdateInstancesTransforms(0, MoteTransforms, false, false, true);
    }
    Firelight->SetCustomData(0, Motes.Num() - 1, MotePulses, false);
}

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
template void UPillowStarsAtmosphere::UpdateFirelight<false>(float);
template void UPillowStarsAtmosphere::UpdateFirelight<true>(float);
#endif

void UPillowStarsAtmosphere::UpdateRainTransforms(float DeltaSeconds)
{
    for (int32 Index = 0; Index < Drops.Num(); ++Index)
    {
        FRainDrop& Drop = Drops[Index];
        Drop.Phase += DeltaSeconds * Drop.Speed;
        if (Drop.Phase >= RainHeight)
        {
            Drop.Phase = FMath::Fmod(Drop.Phase, RainHeight);
        }
        const double Edge = FMath::Clamp(FMath::Min(Drop.Phase, RainHeight - Drop.Phase) / 45.0, 0.02, 1.0);
        RainTransforms[Index] = FTransform(Drop.Rotation, Drop.Start + RainSlant * Drop.Phase,
            FVector(Drop.Length * Edge, Drop.Width * Edge, 1.0));
    }
}

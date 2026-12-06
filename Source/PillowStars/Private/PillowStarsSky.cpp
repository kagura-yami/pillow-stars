#include "PillowStarsSky.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
constexpr float MagnitudeLimits[] = {0.5f, 1.8f, 2.8f, 3.8f, 4.65f, 7.0f};
constexpr float StarLuminance[] = {0.44f, 0.29f, 0.190f, 0.116f, 0.069f, 0.035f};
constexpr float StarQuadPadding = 3.5f;
constexpr int32 TailSegments = 6;
const FName Starlight(TEXT("Starlight"));
const FName StarFade(TEXT("StarFade"));
const FName Tint(TEXT("Tint"));

// A fixed winter observing preset. The south-facing sky is turned toward Orion at startup.
FVector ToLocalHorizon(double RightAscension, double Declination)
{
    const double Latitude = FMath::DegreesToRadians(34.0);
    const double HourAngle = FMath::DegreesToRadians(119.0) - RightAscension;
    const double Parallel = FMath::Cos(Declination) * FMath::Cos(HourAngle);
    const double North = FMath::Cos(Latitude) * FMath::Sin(Declination) - FMath::Sin(Latitude) * Parallel;
    const double West = FMath::Cos(Declination) * FMath::Sin(HourAngle);
    const double Up = FMath::Sin(Latitude) * FMath::Sin(Declination) + FMath::Cos(Latitude) * Parallel;
    return FRotator(0.0, -47.0, 0.0).RotateVector(FVector(-North, West, Up));
}

// International Meteor Organization Geminid radiant at maximum.
const FVector GeminidRadiant = ToLocalHorizon(FMath::DegreesToRadians(112.0), FMath::DegreesToRadians(33.0));

constexpr int32 ConstellationEdges[][2] = {
    // Orion, including the belt, shoulders and feet.
    {27989, 26207}, {26207, 25336}, {25336, 25930}, {25930, 26311}, {26311, 26727},
    {26727, 27989}, {25930, 24436}, {24436, 27366}, {27366, 26727},
    // Taurus and the two horns.
    {25428, 20889}, {20889, 20205}, {20205, 21421}, {21421, 26451},
    // Gemini.
    {36850, 34693}, {34693, 32246}, {32246, 30343}, {37826, 35550}, {35550, 34088}, {34088, 31681},
    // Cassiopeia and the Big Dipper asterism in Ursa Major.
    {746, 3179}, {3179, 4427}, {4427, 6686}, {6686, 8886},
    {54061, 53910}, {53910, 58001}, {58001, 59774}, {59774, 54061},
    {59774, 62956}, {62956, 65378}, {65378, 67301},
};

FTransform TracePlane(const FVector& From, const FVector& To, double Width)
{
    const FVector Center = (From + To) * 0.5;
    return FTransform(FRotationMatrix::MakeFromXZ(To - From, -Center).Rotator(), Center,
        FVector(FVector::Distance(From, To) / 100.0, Width / 100.0, 1.0));
}

FVector AlongArc(const FVector& Tangent, double Angle)
{
    return GeminidRadiant * FMath::Cos(Angle) + Tangent * FMath::Sin(Angle);
}
}

void UPillowStarsSky::Build()
{
    // Scale the whole sky so translation adds negligible parallax while its angular sizes stay the same.
    SetRelativeScale3D(FVector(DistanceScale));
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Stars = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_CelestialStars.M_CelestialStars"));
    UMaterialInterface* Disc = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Stars.M_Stars"));
    UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    TArray<FString> Rows;
    if (!Plane || !Stars || !Disc || !Flat
        || !FFileHelper::LoadFileToStringArray(Rows, *(FPaths::ProjectContentDir() / TEXT("Sky/BrightStars.csv"))))
    {
        UE_LOG(LogTemp, Error, TEXT("Pillow Stars: the local sky catalog or one of its materials could not be loaded."));
        return;
    }

    TArray<FTransform> Instances[UE_ARRAY_COUNT(MagnitudeLimits)];
    TMap<int32, FVector> Directions;
    for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
    {
        TArray<FString> Fields;
        Rows[RowIndex].ParseIntoArray(Fields, TEXT(","));
        if (Fields.Num() != 4)
        {
            continue;
        }

        const int32 Hip = FCString::Atoi(*Fields[0]);
        const FVector Direction = ToLocalHorizon(FCString::Atod(*Fields[1]), FCString::Atod(*Fields[2]));
        if (Direction.Z <= 0.0)
        {
            continue;
        }

        Directions.Add(Hip, Direction);
        const float Magnitude = FCString::Atof(*Fields[3]);
        int32 Group = 0;
        while (Group < UE_ARRAY_COUNT(MagnitudeLimits) - 1 && Magnitude > MagnitudeLimits[Group])
        {
            ++Group;
        }
        const float Size = FMath::Lerp(0.49f, 0.065f, FMath::Clamp((Magnitude + 1.5f) / 7.8f, 0.0f, 1.0f));
        // Give the antialiasing falloff space around the bright core.
        Instances[Group].Emplace(FRotationMatrix::MakeFromZ(-Direction).Rotator(), Direction * Radius,
            FVector(Size * StarQuadPadding));
    }

    const auto AddBatch = [this, Plane](UMaterialInstanceDynamic* Material, const TArray<FTransform>& Transforms)
    {
        UInstancedStaticMeshComponent* Batch = NewObject<UInstancedStaticMeshComponent>(GetOwner());
        Batch->SetupAttachment(this);
        Batch->SetStaticMesh(Plane);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCastShadow(false);
        Batch->InstancingRandomSeed = 73819;
        Batch->SetMaterial(0, Material);
        Batch->AddInstances(Transforms, false, false, false);
        Batch->RegisterComponent();
        return Batch;
    };

    for (int32 Group = 0; Group < UE_ARRAY_COUNT(MagnitudeLimits); ++Group)
    {
        UMaterialInstanceDynamic* Light = UMaterialInstanceDynamic::Create(Stars, this);
        Light->SetScalarParameterValue(Starlight, StarLuminance[Group]);
        StarMaterials.Add(Light);
        AddBatch(Light, Instances[Group]);
    }

    TArray<FTransform> GuideTransforms;
    for (const auto& Edge : ConstellationEdges)
    {
        const FVector* First = Directions.Find(Edge[0]);
        const FVector* Second = Directions.Find(Edge[1]);
        if (First && Second)
        {
            const FVector From = *First * (Radius + 15.0);
            const FVector To = *Second * (Radius + 15.0);
            const FVector Margin = (To - From).GetSafeNormal() * 18.0;
            FTransform Guide = TracePlane(From + Margin, To - Margin, 9.0);
            Guide.SetScale3D(Guide.GetScale3D() * FVector(1.16, 1.0, 1.0));
            GuideTransforms.Add(Guide);
        }
    }
    UMaterialInstanceDynamic* GuideMaterial = UMaterialInstanceDynamic::Create(Disc, this);
    GuideMaterial->SetScalarParameterValue(Starlight, 0.105f);
    ConstellationLines = AddBatch(GuideMaterial, GuideTransforms);

    for (int32 Segment = 0; Segment <= TailSegments; ++Segment)
    {
        const FName Name = Segment == 0 ? FName(TEXT("MeteorHead")) : FName(TEXT("MeteorTail"), Segment);
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(GetOwner(), Name);
        Mesh->SetupAttachment(this);
        Mesh->SetStaticMesh(Plane);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetVisibility(false);
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Segment == 0 ? Disc : Flat, Mesh);
        Mesh->SetMaterial(0, Material);
        Mesh->RegisterComponent();
        MeteorSegments.Add(Mesh);
        MeteorMaterials.Add(Material);
    }

    UE_LOG(LogTemp, Display, TEXT("Pillow Stars: %d catalog stars and %d constellation segments loaded."),
        Directions.Num(), GuideTransforms.Num());
}

void UPillowStarsSky::SetSkyVisibility(bool bSkyVisible, bool bShowConstellations)
{
    if (!bSkyVisible)
    {
        MeteorDuration = 0.0f;
        MeteorsQueued = 0;
        NextMeteor = SkyTime + 18.0f;
    }
    if (IsVisible() != bSkyVisible)
    {
        SetVisibility(bSkyVisible, true);
        if (bSkyVisible)
        {
            for (UStaticMeshComponent* Segment : MeteorSegments)
            {
                Segment->SetVisibility(false);
            }
        }
    }
    if (ConstellationLines)
    {
        ConstellationLines->SetVisibility(bSkyVisible && bShowConstellations);
    }
}

void UPillowStarsSky::StartShower()
{
    MeteorsQueued = 5;
    NextMeteor = SkyTime + 0.12f;
}

void UPillowStarsSky::SetSessionFade(float Fade)
{
    const float Exposure = 0.915f * ExposureScale;
    LightScale = Exposure * Fade;
    for (int32 Group = 0; Group < StarMaterials.Num(); ++Group)
    {
        StarMaterials[Group]->SetScalarParameterValue(Starlight, StarLuminance[Group] * Exposure);
        StarMaterials[Group]->SetScalarParameterValue(StarFade, Fade);
    }
    if (Fade < 1.0f)
    {
        MeteorsQueued = 0;
        NextMeteor = SkyTime + 18.0f;
    }
    if (ConstellationLines)
    {
        if (UMaterialInstanceDynamic* Guide = Cast<UMaterialInstanceDynamic>(ConstellationLines->GetMaterial(0)))
        {
            Guide->SetScalarParameterValue(Starlight, 0.105f * LightScale);
        }
    }
}

void UPillowStarsSky::Advance(float DeltaSeconds, const FVector& ViewForward)
{
    SkyTime += DeltaSeconds;
    if (MeteorSegments.IsEmpty())
    {
        return;
    }
    if (MeteorDuration > 0.0f)
    {
        MeteorAge += DeltaSeconds;
        if (MeteorAge < MeteorDuration)
        {
            UpdateMeteor();
            return;
        }

        for (UStaticMeshComponent* Segment : MeteorSegments)
        {
            Segment->SetVisibility(false);
        }
        MeteorDuration = 0.0f;
    }

    if (SkyTime >= NextMeteor)
    {
        if (MeteorsQueued == 0)
        {
            MeteorsQueued = MeteorRandom.RandRange(3, 5);
        }
        SpawnMeteor(ViewForward);
        --MeteorsQueued;
        NextMeteor = SkyTime + (MeteorsQueued > 0 ? MeteorRandom.FRandRange(1.6f, 2.8f) : MeteorRandom.FRandRange(34.0f, 55.0f));
    }
}

void UPillowStarsSky::SpawnMeteor(const FVector& ViewForward)
{
    const FVector Aim = GetComponentTransform().InverseTransformVectorNoScale(ViewForward).GetSafeNormal();
    FVector East, North;
    GeminidRadiant.FindBestAxisVectors(East, North);
    double BestScore = -2.0;
    for (int32 Candidate = 0; Candidate < 32; ++Candidate)
    {
        const float Bearing = MeteorRandom.FRandRange(0.0f, 2.0f * PI);
        const FVector Tangent = East * FMath::Cos(Bearing) + North * FMath::Sin(Bearing);
        const double Start = FMath::DegreesToRadians(MeteorRandom.FRandRange(12.0f, 62.0f));
        const double Travel = FMath::DegreesToRadians(MeteorRandom.FRandRange(6.5f, 14.0f));
        if (AlongArc(Tangent, Start + Travel).Z <= 0.06 || AlongArc(Tangent, Start).Z <= 0.06)
        {
            continue;
        }

        const double Score = FVector::DotProduct(AlongArc(Tangent, Start + Travel * 0.55), Aim) + MeteorRandom.FRandRange(0.0f, 0.13f);
        if (Score > BestScore)
        {
            BestScore = Score;
            MeteorTangent = Tangent;
            MeteorStart = Start;
            MeteorTravel = Travel;
        }
    }

    if (BestScore > -2.0)
    {
        MeteorAge = 0.0f;
        MeteorDuration = MeteorRandom.FRandRange(0.66f, 1.02f);
    }
}

void UPillowStarsSky::UpdateMeteor()
{
    const float Progress = MeteorAge / MeteorDuration;
    const float Glow = FMath::SmoothStep(0.0f, 0.16f, Progress) * (1.0f - FMath::SmoothStep(0.59f, 1.0f, Progress));
    const double Head = MeteorStart + MeteorTravel * Progress;
    const FVector Direction = AlongArc(MeteorTangent, Head);
    MeteorSegments[0]->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(-Direction).Rotator(),
        Direction * (Radius - 26.0), FVector(0.24)));
    MeteorMaterials[0]->SetScalarParameterValue(Starlight, Glow * 0.60f * LightScale);
    MeteorSegments[0]->SetVisibility(Glow > 0.02f);

    const double Tail = FMath::Min(Head - MeteorStart, FMath::DegreesToRadians(4.8));
    for (int32 Segment = 1; Segment <= TailSegments; ++Segment)
    {
        const double Fraction = static_cast<double>(Segment) / TailSegments;
        const double Previous = static_cast<double>(Segment - 1) / TailSegments;
        const FVector From = AlongArc(MeteorTangent, Head - Tail * Fraction) * (Radius - 24.0);
        const FVector To = AlongArc(MeteorTangent, Head - Tail * Previous) * (Radius - 24.0);
        const float Light = Glow * LightScale * FMath::Lerp(0.38f, 0.045f, static_cast<float>(Fraction));
        const FVector Overlap = (To - From).GetSafeNormal() * 3.0;
        MeteorSegments[Segment]->SetRelativeTransform(TracePlane(From - Overlap, To, FMath::Lerp(12.0, 3.2, Fraction)));
        MeteorMaterials[Segment]->SetVectorParameterValue(Tint, FLinearColor(Light * 0.92f, Light, Light));
        MeteorSegments[Segment]->SetVisibility(Light > 0.014f && Tail > 0.001);
    }
}

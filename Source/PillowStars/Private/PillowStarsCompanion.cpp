#include "PillowStarsCompanion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogPillowStarsCompanion, Log, All);

namespace
{
const FName Tint(TEXT("Tint"));
const FName CompanionFade(TEXT("CompanionFade"));
const FName BedCenter(TEXT("CompanionBedCenter"));
const FName BedOutward(TEXT("CompanionBedOutward"));
const FName BedHalfExtents(TEXT("CompanionBedHalfExtents"));
const FName BedEnabled(TEXT("CompanionBedEnabled"));
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> CVarBedOcclusion(TEXT("pillowstars.BedOcclusion"), 1,
    TEXT("Enable the calibrated companion mattress mask. Set to 0 for a comparison capture."));
#endif
constexpr TCHAR AwakePosePath[] = TEXT("/Game/PillowStars/Companion/SeatedOpen.SeatedOpen");
constexpr TCHAR RestPosePath[] = TEXT("/Game/PillowStars/Companion/SeatedClosed.SeatedClosed");
constexpr TCHAR LyingAwakePath[] = TEXT("/Game/PillowStars/Companion/LyingOpen.LyingOpen");
constexpr TCHAR LyingRestPath[] = TEXT("/Game/PillowStars/Companion/LyingClosed.LyingClosed");
const FLinearColor CloudColor(0.115f, 0.087f, 0.069f);
const FLinearColor FaceColor(0.18f, 0.135f, 0.101f);
const FLinearColor EyeColor(0.018f, 0.011f, 0.009f);
const FLinearColor BedColor(0.036f, 0.039f, 0.052f);

constexpr double CloudViewerClearance = 95.0;
constexpr double FigureRadius = 43.0;
constexpr double AuthoredHideDistance = 12.0;
constexpr double AuthoredFadeDistance = 40.0;
constexpr float RestVisibilityThreshold = 0.90f;
constexpr float AuthoredFadeStart = 0.82f;
const FVector FigureCenter(0.0, 0.0, 26.0);

FRotator FaceViewer(const FVector& FacingDirection)
{
    return FRotator(0.0, FacingDirection.GetSafeNormal2D().Rotation().Yaw, 0.0);
}

USceneComponent* AddPivot(AActor* Owner, USceneComponent* Parent, const FVector& Location)
{
    USceneComponent* Pivot = NewObject<USceneComponent>(Owner);
    Pivot->SetupAttachment(Parent);
    Pivot->SetRelativeLocation(Location);
    Pivot->SetVisibility(false);
    Pivot->RegisterComponent();
    return Pivot;
}

UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
    UMaterialInterface* Material, const FVector& Location, const FVector& Scale)
{
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
    Part->SetupAttachment(Parent);
    Part->SetStaticMesh(Mesh);
    if (Material)
    {
        Part->SetMaterial(0, Material);
    }
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCastShadow(false);
    Part->SetRelativeLocation(Location);
    Part->SetRelativeScale3D(Scale);
    Part->SetVisibility(false);
    Part->RegisterComponent();
    return Part;
}
}

void UPillowStarsCompanion::Build()
{
    if (Figure)
    {
        return;
    }

    UStaticMesh* AwakeMesh = LoadObject<UStaticMesh>(nullptr, AwakePosePath, nullptr, LOAD_NoWarn);
    UStaticMesh* RestMesh = LoadObject<UStaticMesh>(nullptr, RestPosePath, nullptr, LOAD_NoWarn);
    const bool bHasAuthoredModel = AwakeMesh && RestMesh && AwakeMesh->GetBoundingBox().IsValid && RestMesh->GetBoundingBox().IsValid;
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));

    SetAbsolute(true, true, true);
    AActor* Owner = GetOwner();
    if (bHasAuthoredModel)
    {
        Figure = AddPivot(Owner, this, FVector::ZeroVector);
        BuildAuthoredModel(AwakeMesh, RestMesh);
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Loaded the seated companion awake and resting poses."));
    }
    else if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")); Sphere && Base)
    {
        CloudMaterial = UMaterialInstanceDynamic::Create(Base, this);
        FaceMaterial = UMaterialInstanceDynamic::Create(Base, this);
        EyeMaterial = UMaterialInstanceDynamic::Create(Base, this);
        CloudMaterial->SetVectorParameterValue(Tint, CloudColor);
        FaceMaterial->SetVectorParameterValue(Tint, FaceColor);
        EyeMaterial->SetVectorParameterValue(Tint, EyeColor);

        Figure = AddPivot(Owner, this, FVector::ZeroVector);
        Body = AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(-6, 0, 16), FVector(0.39, 0.49, 0.32));
        AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(11, -15, 4), FVector(0.24, 0.13, 0.15));
        AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(11, 15, 4), FVector(0.24, 0.13, 0.15));

        HeadPivot = AddPivot(Owner, Figure, FVector(2, 0, 35));
        AddPart(Owner, HeadPivot, Sphere, FaceMaterial, FVector::ZeroVector, FVector(0.34, 0.39, 0.33));
        LeftEye = AddPart(Owner, HeadPivot, Sphere, EyeMaterial, FVector(15.3, -7.6, 2.0), FVector(0.036, 0.045, 0.035));
        RightEye = AddPart(Owner, HeadPivot, Sphere, EyeMaterial, FVector(15.3, 7.6, 2.0), FVector(0.036, 0.045, 0.035));
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Using the cloud companion fallback because the seated poses were unavailable."));
    }

    if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); Cube && Base)
    {
        UMaterialInstanceDynamic* BedMaterial = UMaterialInstanceDynamic::Create(Base, this);
        BedMaterial->SetVectorParameterValue(Tint, BedColor);
        PreviewBed = AddPart(Owner, this, Cube, BedMaterial, FVector(-67, 0, -15), FVector(1.48, 1.22, 0.30));
    }
}

void UPillowStarsCompanion::BuildAuthoredModel(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh)
{
    AActor* Owner = GetOwner();
    AuthoredPivot = AddPivot(Owner, Figure, FVector::ZeroVector);
    AwakePose = AddPart(Owner, AuthoredPivot, AwakeMesh, nullptr, FVector::ZeroVector, FVector::OneVector);
    RestPose = AddPart(Owner, AuthoredPivot, RestMesh, nullptr, FVector::ZeroVector, FVector::OneVector);
    SeatedBounds = AwakeMesh->GetBoundingBox() + RestMesh->GetBoundingBox();

    UStaticMesh* LyingAwake = LoadObject<UStaticMesh>(nullptr, LyingAwakePath, nullptr, LOAD_NoWarn);
    UStaticMesh* LyingRest = LoadObject<UStaticMesh>(nullptr, LyingRestPath, nullptr, LOAD_NoWarn);
    if (LyingAwake && LyingRest && LyingAwake->GetBoundingBox().IsValid && LyingRest->GetBoundingBox().IsValid)
    {
        LyingAwakePose = AddPart(Owner, AuthoredPivot, LyingAwake, nullptr, FVector::ZeroVector, FVector::OneVector);
        LyingRestPose = AddPart(Owner, AuthoredPivot, LyingRest, nullptr, FVector::ZeroVector, FVector::OneVector);
        LyingBounds = LyingAwake->GetBoundingBox() + LyingRest->GetBoundingBox();
    }

    TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Instances;
    for (UStaticMeshComponent* Pose : {AwakePose.Get(), RestPose.Get(), LyingAwakePose.Get(), LyingRestPose.Get()})
    {
        if (!Pose)
        {
            continue;
        }
        for (int32 Index = 0; Index < Pose->GetNumMaterials(); ++Index)
        {
            UMaterialInterface* Material = Pose->GetMaterial(Index);
            if (!Material)
            {
                continue;
            }

            UMaterialInstanceDynamic*& Instance = Instances.FindOrAdd(Material);
            if (!Instance)
            {
                Instance = UMaterialInstanceDynamic::Create(Material, this);
                Instance->SetScalarParameterValue(CompanionFade, 1.0f);
                AuthoredMaterials.Add(Instance);
            }
            Pose->SetMaterial(Index, Instance);
        }
    }
}

void UPillowStarsCompanion::Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview, bool bLieDown)
{
    if (!Figure || SeatLocation.ContainsNaN() || FacingDirection.ContainsNaN() || (bLieDown && !CanLieDown()))
    {
        return;
    }

    SetWorldLocationAndRotation(SeatLocation, FaceViewer(FacingDirection));
    SetBedOccluder({});
    bPlaced = true;
    bLying = bLieDown;
    bViewerClear = false;
    bShowPreview = bShowBedPreview;
    ElapsedSeconds = 0.0f;
    bResting = false;
    bAuthoredEyesClosed = false;
    SetSessionFade(1.0f);
    UpdateVisibility();
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion placed in its %s pose."), bLying ? TEXT("lying") : TEXT("seated"));
}

void UPillowStarsCompanion::Clear()
{
    SetBedOccluder({});
    bPlaced = false;
    bViewerClear = false;
    bResting = false;
    bAuthoredEyesClosed = false;
    UpdateVisibility();
}

void UPillowStarsCompanion::SetBedOccluder(const FPillowStarsBedOccluder& Bed)
{
    BedOccluder = Bed;
    BedOccluder.Outward = Bed.Outward.GetSafeNormal2D();
    if (BedOccluder.IsValid())
    {
        for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
        {
            Material->SetVectorParameterValue(BedCenter, FLinearColor(BedOccluder.Center));
            Material->SetVectorParameterValue(BedOutward, FLinearColor(BedOccluder.Outward));
            Material->SetVectorParameterValue(BedHalfExtents, FLinearColor(BedOccluder.HalfExtents));
        }
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Calibrated mattress mask: center %s, outward %s, half extents %s."),
            *BedOccluder.Center.ToString(), *BedOccluder.Outward.ToString(), *BedOccluder.HalfExtents.ToString());
    }
    UpdateBedOcclusion();
}

void UPillowStarsCompanion::UpdateBedOcclusion()
{
    bool bEnable = BedOccluder.IsValid();
#if !UE_BUILD_SHIPPING
    bEnable = bEnable && CVarBedOcclusion.GetValueOnGameThread() != 0;
#endif
    if (bEnable != bAppliedBedOcclusion)
    {
        bAppliedBedOcclusion = bEnable;
        for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
        {
            Material->SetScalarParameterValue(BedEnabled, bEnable ? 1.0f : 0.0f);
        }
    }
}

bool UPillowStarsCompanion::HasPlacementClearance(const FVector& Seat, const FVector& FacingDirection, const FVector& ViewOrigin,
    bool bLieDown) const
{
    if (!UsesAuthoredModel())
    {
        return true;
    }
    const FVector FromSeat = ViewOrigin - Seat;
    const FVector ViewerInPose = FaceViewer(FacingDirection).UnrotateVector(FromSeat);
    const FBox& PoseBounds = bLieDown ? LyingBounds : SeatedBounds;
    return PoseBounds.IsValid && PoseBounds.ComputeSquaredDistanceToPoint(ViewerInPose) >= FMath::Square(AuthoredFadeDistance);
}

void UPillowStarsCompanion::SetSessionFade(float Visibility)
{
    const float NewVisibility = FMath::Clamp(Visibility, 0.0f, 1.0f);
    if (!Figure || FMath::IsNearlyEqual(SessionVisibility, NewVisibility))
    {
        return;
    }

    SessionVisibility = NewVisibility;
    const bool bNewResting = bPlaced && NewVisibility <= RestVisibilityThreshold;
    if (bNewResting != bResting)
    {
        bResting = bNewResting;
        bAuthoredEyesClosed = bResting;
        if (bResting)
        {
            UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion entered its resting pose before fade completion."));
        }
    }

    if (!UsesAuthoredModel())
    {
        const float Glow = FMath::Lerp(0.34f, 1.0f, NewVisibility);
        CloudMaterial->SetVectorParameterValue(Tint, CloudColor * Glow);
        FaceMaterial->SetVectorParameterValue(Tint, FaceColor * Glow);
        EyeMaterial->SetVectorParameterValue(Tint, EyeColor * Glow);
        Figure->SetRelativeScale3D(FVector(FMath::SmoothStep(0.0f, 0.40f, NewVisibility)));
    }
    UpdateVisibility();
}

void UPillowStarsCompanion::Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid)
{
    if (!bPlaced)
    {
        return;
    }

    const bool bValidViewer = bViewValid && !ViewOrigin.ContainsNaN();
    if (UsesAuthoredModel())
    {
#if !UE_BUILD_SHIPPING
        UpdateBedOcclusion();
#endif
        ProximityVisibility = 0.0f;
        if (bValidViewer)
        {
            const FVector ViewerInPose = AuthoredPivot->GetComponentTransform().InverseTransformPosition(ViewOrigin);
            const FBox& PoseBounds = bLying ? LyingBounds : SeatedBounds;
            const double Distance = FMath::Sqrt(PoseBounds.ComputeSquaredDistanceToPoint(ViewerInPose));
            ProximityVisibility = static_cast<float>(FMath::SmoothStep(AuthoredHideDistance, AuthoredFadeDistance, Distance));
        }
        bViewerClear = ProximityVisibility > UE_KINDA_SMALL_NUMBER;
    }
    else
    {
        const double Clearance = CloudViewerClearance + FigureRadius + (bViewerClear ? 0.0 : 8.0);
        bViewerClear = bValidViewer
            && FVector::DistSquared(ViewOrigin, GetComponentLocation() + FigureCenter) >= FMath::Square(Clearance);
    }
    if (!bViewerClear || SessionVisibility <= UE_KINDA_SMALL_NUMBER)
    {
        UpdateVisibility();
        return;
    }

    ElapsedSeconds += DeltaSeconds;
    const float BlinkTime = FMath::Fmod(ElapsedSeconds, 7.3f);
    const float Blink = 1.0f - FMath::SmoothStep(0.0f, 0.14f, FMath::Abs(BlinkTime - 6.85f));
    const float Rest = 1.0f - FMath::SmoothStep(0.23f, 0.92f, SessionVisibility);
    const float Breath = FMath::Sin(ElapsedSeconds * (2.0f * PI / 10.0f));
    if (UsesAuthoredModel())
    {
        bAuthoredEyesClosed = bResting || Blink > 0.6f;
        AuthoredPivot->SetRelativeScale3D(FVector(1.0, 1.0, 1.0 + 0.006f * Breath));
        UpdateVisibility();
        return;
    }

    UpdateVisibility();
    Body->SetRelativeScale3D(FVector(0.39, 0.49, 0.32 + 0.008 * Breath));
    HeadPivot->SetRelativeLocation(FVector(2 + 3.5 * Rest, 0, 35 + 0.7 * Breath - 4 * Rest));
    HeadPivot->SetRelativeRotation(FRotator(-12.0 * Rest, 0, 0));

    const double EyeHeight = FMath::Lerp(0.035, 0.010, FMath::Max(Blink, Rest));
    LeftEye->SetRelativeScale3D(FVector(0.036, 0.045, EyeHeight));
    RightEye->SetRelativeScale3D(FVector(0.036, 0.045, EyeHeight));
}

void UPillowStarsCompanion::UpdateVisibility()
{
    const bool bShowFigure = bPlaced && bViewerClear && SessionVisibility > UE_KINDA_SMALL_NUMBER;
    if (Figure && Figure->IsVisible() != bShowFigure)
    {
        Figure->SetVisibility(bShowFigure, !UsesAuthoredModel());
    }
    if (UsesAuthoredModel())
    {
        const float Opacity = bShowFigure ? FMath::Min(SessionVisibility / AuthoredFadeStart, 1.0f) * ProximityVisibility : 0.0f;
        if (!FMath::IsNearlyEqual(AppliedAuthoredOpacity, Opacity))
        {
            AppliedAuthoredOpacity = Opacity;
            for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
            {
                Material->SetScalarParameterValue(CompanionFade, Opacity);
            }
        }
        AwakePose->SetVisibility(bShowFigure && !bLying && !bAuthoredEyesClosed);
        RestPose->SetVisibility(bShowFigure && !bLying && bAuthoredEyesClosed);
        if (CanLieDown())
        {
            LyingAwakePose->SetVisibility(bShowFigure && bLying && !bAuthoredEyesClosed);
            LyingRestPose->SetVisibility(bShowFigure && bLying && bAuthoredEyesClosed);
        }
    }
    if (PreviewBed)
    {
        const bool bShowBed = bPlaced && bViewerClear && bShowPreview;
        if (PreviewBed->IsVisible() != bShowBed)
        {
            PreviewBed->SetVisibility(bShowBed);
        }
    }
}

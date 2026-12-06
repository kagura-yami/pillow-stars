#include "PillowStarsCompanion.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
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
const FName BlinkMorph(TEXT("Blink"));
const FName BedShiftCurve(TEXT("PillowBedShift"));
const FName BedTurnCurve(TEXT("PillowBedTurn"));
const FName BedPivotCurve(TEXT("PillowBedPivot"));
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> CVarBedOcclusion(TEXT("pillowstars.BedOcclusion"), 1,
    TEXT("Enable the calibrated companion mattress mask. Set to 0 for a comparison capture."));
#endif
constexpr TCHAR AwakePosePath[] = TEXT("/Game/PillowStars/Companion/SeatedOpen.SeatedOpen");
constexpr TCHAR RestPosePath[] = TEXT("/Game/PillowStars/Companion/SeatedClosed.SeatedClosed");
constexpr TCHAR LyingAwakePath[] = TEXT("/Game/PillowStars/Companion/LyingOpen.LyingOpen");
constexpr TCHAR LyingRestPath[] = TEXT("/Game/PillowStars/Companion/LyingClosed.LyingClosed");
constexpr TCHAR MotionRigPath[] = TEXT("/Game/PillowStars/Companion/Motion/CompanionRig.CompanionRig");
const TCHAR* const PoseClipPaths[] = {
    TEXT("/Game/PillowStars/Companion/Motion/SeatToBack.SeatToBack"),
    TEXT("/Game/PillowStars/Companion/Motion/BackToSide.BackToSide"),
    TEXT("/Game/PillowStars/Companion/Motion/SideToProne.SideToProne")
};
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
constexpr float MaxPoseStepSeconds = 1.0f / 15.0f;
const FVector FigureCenter(0.0, 0.0, 26.0);

FRotator FaceViewer(const FVector& FacingDirection)
{
    return FRotator(0.0, FacingDirection.GetSafeNormal2D().Rotation().Yaw, 0.0);
}

FVector BedPivotLocation(const FTransform& Seat, const FTransform& Rest, double Turn)
{
    if (Turn <= 0.0)
    {
        return Seat.GetLocation();
    }
    if (Turn >= 1.0)
    {
        return Rest.GetLocation();
    }

    const FVector Travel = Rest.GetLocation() - Seat.GetLocation();
    const double Yaw = FMath::FindDeltaAngleDegrees(Seat.Rotator().Yaw, Rest.Rotator().Yaw);
    // The loaded hand is authored for a quarter-turn in one direction. Manual
    // placements with unrelated headings still use the same animation phase.
    if (FMath::Abs(Yaw - 90.0) > 20.0 || Travel.SizeSquared2D() <= UE_KINDA_SMALL_NUMBER)
    {
        return FMath::Lerp(Seat.GetLocation(), Rest.GetLocation(), Turn);
    }

    // In seated local coordinates, P - Rotate(P, Yaw) must equal the full planar travel.
    const FVector LocalTravel = Seat.GetRotation().UnrotateVector(Travel);
    const double Radians = FMath::DegreesToRadians(Yaw);
    const double OneMinusCos = 1.0 - FMath::Cos(Radians);
    const double Sin = FMath::Sin(Radians);
    const double Determinant = 2.0 * OneMinusCos;
    const FVector Pivot(
        (OneMinusCos * LocalTravel.X - Sin * LocalTravel.Y) / Determinant,
        (Sin * LocalTravel.X + OneMinusCos * LocalTravel.Y) / Determinant,
        0.0);
    const FQuat Sweep(FVector::UpVector, Turn * Radians);
    const FVector LocalOffset = Pivot - Sweep.RotateVector(Pivot) + FVector(0.0, 0.0, LocalTravel.Z * Turn);
    return Seat.GetLocation() + Seat.GetRotation().RotateVector(LocalOffset);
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

    BuildMotionRig();

    TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Instances;
    UMeshComponent* PoseMeshes[] = {AwakePose, RestPose, LyingAwakePose, LyingRestPose, MotionRig};
    for (UMeshComponent* Pose : PoseMeshes)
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

void UPillowStarsCompanion::BuildMotionRig()
{
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MotionRigPath, nullptr, LOAD_NoWarn);
    if (!Mesh || !Mesh->FindMorphTarget(BlinkMorph))
    {
        return;
    }

    for (const TCHAR* Path : PoseClipPaths)
    {
        UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path, nullptr, LOAD_NoWarn);
        if (!Clip || Clip->GetSkeleton() != Mesh->GetSkeleton() || Clip->GetPlayLength() <= UE_KINDA_SMALL_NUMBER)
        {
            PoseClips.Reset();
            return;
        }
        PoseClips.Add(Clip);
    }
    MotionRig = NewObject<USkeletalMeshComponent>(GetOwner());
    MotionRig->SetupAttachment(AuthoredPivot);
    MotionRig->SetSkeletalMeshAsset(Mesh);
    MotionRig->AddTickPrerequisiteActor(GetOwner());
    MotionRig->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MotionRig->SetCastShadow(false);
    MotionRig->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    MotionRig->SetVisibility(false);
    MotionRig->RegisterComponent();
    MotionRig->SetComponentTickEnabled(false);
    // Bed fit uses the measured endpoint envelope and the body support plane.
    SeatedBounds = FBox(FVector(-44.0, -32.0, -52.0), FVector(49.0, 32.0, 87.0));
    LyingBounds = FBox(FVector(-90.0, -51.0, 0.75), FVector(92.0, 51.0, 55.0));
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Loaded the companion motion rig and all three pose transitions."));
}

bool UPillowStarsCompanion::SupportsPose(EPillowCompanionPose Pose) const
{
    return Pose == EPillowCompanionPose::Seated || HasMotionRig()
        || (Pose == EPillowCompanionPose::Supine && LyingAwakePose && LyingRestPose);
}

void UPillowStarsCompanion::SetMotionFrame(UAnimSequence* Clip, float Time)
{
    if (ActiveClip != Clip)
    {
        ActiveClip = Clip;
        MotionRig->PlayAnimation(Clip, false);
        MotionRig->SetPlayRate(0.0f);
    }
    MotionRig->SetPosition(Time, false);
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
    RequestedPose = CurrentPose = StepPose = bLieDown ? EPillowCompanionPose::Supine : EPillowCompanionPose::Seated;
    if (bLieDown)
    {
        RestPlacement = GetComponentTransform();
    }
    else
    {
        SeatedPlacement = GetComponentTransform();
    }
    if (MotionRig)
    {
        UAnimSequence* Clip = PoseClips[0];
        SetMotionFrame(Clip, bLieDown ? Clip->GetPlayLength() : 0.0f);
        ClosedEyes = bLieDown ? 1.0f : 0.0f;
        MotionRig->SetMorphTarget(BlinkMorph, ClosedEyes);
    }
    bViewerClear = false;
    bShowPreview = bShowBedPreview;
    ElapsedSeconds = 0.0f;
    bResting = false;
    bAuthoredEyesClosed = false;
    SetSessionFade(1.0f);
    UpdateVisibility();
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion placed in its %s pose."), bLieDown ? TEXT("lying") : TEXT("seated"));
}

void UPillowStarsCompanion::TransitionTo(const FTransform& Placement, EPillowCompanionPose Pose, const FPillowStarsBedOccluder& Bed)
{
    if (!bPlaced || !Placement.IsValid() || !SupportsPose(Pose))
    {
        return;
    }
    if (!MotionRig)
    {
        Place(Placement.GetLocation(), Placement.GetUnitAxis(EAxis::X), bShowPreview, Pose != EPillowCompanionPose::Seated);
        SetBedOccluder(Bed);
        return;
    }

    if (Pose == EPillowCompanionPose::Seated)
    {
        SeatedPlacement = Placement;
    }
    else
    {
        RestPlacement = Placement;
    }
    RequestedPose = Pose;
    SetBedOccluder(Bed);
    if (!IsTransitioningPose())
    {
        StartPoseTransition();
    }
}

void UPillowStarsCompanion::StartPoseTransition()
{
    if (RequestedPose == CurrentPose)
    {
        return;
    }
    const int32 From = static_cast<int32>(CurrentPose);
    const int32 To = static_cast<int32>(RequestedPose);
    const bool bForward = From < To;
    StepPose = static_cast<EPillowCompanionPose>(From + (bForward ? 1 : -1));
    SegmentStart = GetComponentTransform();
    SegmentEnd = StepPose == EPillowCompanionPose::Seated ? SeatedPlacement : RestPlacement;
    SegmentElapsed = 0.0f;
    UAnimSequence* Clip = PoseClips[bForward ? From : From - 1];
    SetMotionFrame(Clip, bForward ? 0.0f : Clip->GetPlayLength());
}

void UPillowStarsCompanion::AdvancePoseTransition(float DeltaSeconds)
{
    if (!IsTransitioningPose())
    {
        return;
    }
    const float Duration = ActiveClip->GetPlayLength();
    // A stalled frame should not skip several contact poses at once.
    SegmentElapsed = FMath::Min(SegmentElapsed + FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds), Duration);
    const float Alpha = SegmentElapsed / Duration;
    const bool bForward = CurrentPose < StepPose;
    const float ClipAlpha = bForward ? Alpha : 1.0f - Alpha;
    const float ClipTime = Duration * ClipAlpha;
    SetMotionFrame(ActiveClip, ClipTime);

    // The bones and placement share the authored clip time so the loaded hand stays on the mattress.
    const FAnimExtractContext Context(static_cast<double>(ClipTime));
    if (ActiveClip == PoseClips[0] && ActiveClip->HasCurveData(BedPivotCurve, false))
    {
        // Play the same arc in reverse when sitting up.
        const FTransform& Seat = bForward ? SegmentStart : SegmentEnd;
        const FTransform& Rest = bForward ? SegmentEnd : SegmentStart;
        const double Turn = FMath::Clamp(ActiveClip->EvaluateCurveData(BedPivotCurve, Context), 0.0f, 1.0f);
        SetWorldLocationAndRotation(BedPivotLocation(Seat, Rest, Turn),
            FQuat::Slerp(Seat.GetRotation(), Rest.GetRotation(), Turn));
    }
    else
    {
        const float Shift = ActiveClip->HasCurveData(BedShiftCurve, false)
            ? ActiveClip->EvaluateCurveData(BedShiftCurve, Context) : FMath::SmoothStep(0.22f, 0.79f, ClipAlpha);
        const float Turn = ActiveClip->HasCurveData(BedTurnCurve, false)
            ? ActiveClip->EvaluateCurveData(BedTurnCurve, Context) : FMath::SmoothStep(0.15f, 0.76f, ClipAlpha);
        SetWorldLocationAndRotation(
            FMath::Lerp(SegmentStart.GetLocation(), SegmentEnd.GetLocation(), bForward ? Shift : 1.0f - Shift),
            FQuat::Slerp(SegmentStart.GetRotation(), SegmentEnd.GetRotation(), bForward ? Turn : 1.0f - Turn));
    }

    if (SegmentElapsed >= Duration)
    {
        CurrentPose = StepPose;
        StartPoseTransition();
    }
}

void UPillowStarsCompanion::Clear()
{
    SetBedOccluder({});
    bPlaced = false;
    RequestedPose = CurrentPose = StepPose = EPillowCompanionPose::Seated;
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

    AdvancePoseTransition(DeltaSeconds);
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
            const FBox& PoseBounds = CurrentPose != EPillowCompanionPose::Seated || StepPose != EPillowCompanionPose::Seated
                ? LyingBounds : SeatedBounds;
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
        bAuthoredEyesClosed = bResting || CurrentPose != EPillowCompanionPose::Seated || Blink > 0.6f;
        AuthoredPivot->SetRelativeScale3D(FVector(1.0, 1.0, 1.0 + 0.006f * Breath));
        if (MotionRig)
        {
            const bool bSettledOnBed = CurrentPose != EPillowCompanionPose::Seated && StepPose != EPillowCompanionPose::Seated;
            const float Target = bResting || bSettledOnBed ? 1.0f : Blink;
            ClosedEyes = FMath::FInterpConstantTo(ClosedEyes, Target, DeltaSeconds, 3.8f);
            MotionRig->SetMorphTarget(BlinkMorph, ClosedEyes);
        }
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
        const bool bShowStatic = bShowFigure && !MotionRig;
        const bool bLying = CurrentPose != EPillowCompanionPose::Seated;
        AwakePose->SetVisibility(bShowStatic && !bLying && !bAuthoredEyesClosed);
        RestPose->SetVisibility(bShowStatic && !bLying && bAuthoredEyesClosed);
        if (LyingAwakePose && LyingRestPose)
        {
            LyingAwakePose->SetVisibility(bShowStatic && bLying && !bAuthoredEyesClosed);
            LyingRestPose->SetVisibility(bShowStatic && bLying && bAuthoredEyesClosed);
        }
        if (MotionRig)
        {
            MotionRig->SetVisibility(bShowFigure);
            MotionRig->SetComponentTickEnabled(bShowFigure);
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

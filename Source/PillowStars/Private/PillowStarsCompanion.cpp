#include "PillowStarsCompanion.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Box2D.h"
#include "ReferenceSkeleton.h"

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
const FName HeadBone(TEXT("J_Bip_C_Head"));
const FName NeckBone(TEXT("J_Bip_C_Neck"));
const FName ChestBone(TEXT("J_Bip_C_Chest"));
const FName SpineBone(TEXT("J_Bip_C_Spine"));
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

constexpr double PlacementClearance = 40.0;
constexpr double HeadCenterFromJoint = 10.0;
constexpr double SolidHeadRadius = 18.0;
constexpr double SolidTorsoRadius = 20.0;
constexpr double ViewerRadius = 11.0;
constexpr double FingertipRadius = 0.9;
constexpr double PalmRadius = 3.2;
constexpr float RestVisibilityThreshold = 0.90f;
constexpr float AuthoredFadeStart = 0.82f;
constexpr float MaxPoseStepSeconds = 1.0f / 15.0f;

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

void UPillowStarsCompanionRig::FindContactBones()
{
    HeadIndex = GetBoneIndex(HeadBone);
    NeckIndex = GetBoneIndex(NeckBone);
    ChestIndex = GetBoneIndex(ChestBone);
    SpineIndex = GetBoneIndex(SpineBone);
    const FReferenceSkeleton& Skeleton = GetSkeletalMeshAsset()->GetRefSkeleton();
    for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
    {
        if (HeadIndex != INDEX_NONE && Index > HeadIndex && Skeleton.BoneIsChildOf(Index, HeadIndex))
        {
            HeadChildren.Add(Index);
        }
        if (SpineIndex != INDEX_NONE && (Index == SpineIndex || Skeleton.BoneIsChildOf(Index, SpineIndex)))
        {
            UpperBodyBones.Add(Index);
        }
        if (NeckIndex != INDEX_NONE && (Index == NeckIndex || Skeleton.BoneIsChildOf(Index, NeckIndex)))
        {
            HeadAndNeckBones.Add(Index);
        }
    }
}

bool UPillowStarsCompanionRig::GetContactPose(FVector& Head, FVector& Neck, FVector& Chest) const
{
    const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(NeckIndex) || !Pose.IsValidIndex(ChestIndex))
    {
        return false;
    }

    const FTransform& ToWorld = GetComponentTransform();
    Head = ToWorld.TransformPosition(Pose[HeadIndex].GetLocation());
    Neck = ToWorld.TransformPosition(Pose[NeckIndex].GetLocation());
    Chest = ToWorld.TransformPosition(Pose[ChestIndex].GetLocation());
    return !Head.ContainsNaN() && !Neck.ContainsNaN() && !Chest.ContainsNaN() && !Head.Equals(Neck);
}

void UPillowStarsCompanionRig::SetBodyCollisionFrame(float DeltaSeconds, const FVector& Viewer,
    TConstArrayView<FPillowBodyProbe> Hands, bool bTransitioning, bool bLying)
{
    if (bProtectSupport != bTransitioning || bBodyLying != bLying)
    {
        ResetBodyCollision();
    }
    bProtectSupport = bTransitioning;
    bBodyLying = bLying;
    BodyProbes.Reset();
    BodyProbes.Add({Viewer, ViewerRadius});
    for (const FPillowBodyProbe& Hand : Hands)
    {
        if (Hand.Radius > 0.0)
        {
            BodyProbes.Add(Hand);
        }
    }
    BodyStepSeconds = DeltaSeconds;
    bBodySolvePending = true;
}

void UPillowStarsCompanionRig::ResetBodyCollision()
{
    BodyPhysics.Reset();
    HandPressure.Reset();
    HandDeflection = {};
    BodyRotation = FQuat::Identity;
    BodySlide = FVector::ZeroVector;
    BodyProbes.Reset();
    bBodySolvePending = false;
}

void UPillowStarsCompanionRig::SetContactMattress(const FPillowStarsBedOccluder& Mattress, const FBox& LyingBounds)
{
    ContactMattress = Mattress;
    LyingSupportBounds = LyingBounds;
}

void UPillowStarsCompanionRig::UpdateLyingSlide(const FTransform& ToWorld, const FVector& Pivot,
    TConstArrayView<FPillowBodySphere> Spheres)
{
    if (!bBodyLying || !ContactMattress.IsValid() || !LyingSupportBounds.IsValid)
    {
        BodySlide = FVector::ZeroVector;
        return;
    }

    const FVector Along = ContactMattress.Outward.GetSafeNormal2D();
    const FVector Across = FVector::UpVector.Cross(Along);
    const auto Project = [&](const FVector& WorldPoint)
    {
        const FVector FromMattress = WorldPoint - ContactMattress.Center;
        return FVector2D(FromMattress.Dot(Along), FromMattress.Dot(Across));
    };

    FBox2D Footprint(ForceInit);
    for (const double X : {LyingSupportBounds.Min.X, LyingSupportBounds.Max.X})
    {
        for (const double Y : {LyingSupportBounds.Min.Y, LyingSupportBounds.Max.Y})
        {
            Footprint += Project(ToWorld.TransformPosition(FVector(X, Y, 0.0)));
        }
    }
    for (const FPillowBodySphere& Sphere : Spheres)
    {
        const FVector2D Center = Project(Pivot + BodyRotation.RotateVector(Sphere.Center - Pivot));
        const FVector2D Radius(Sphere.Radius, Sphere.Radius);
        Footprint += Center - Radius;
        Footprint += Center + Radius;
    }

    // Only allow motion within the planform that continues to support the pose.
    // If its existing hair envelope reaches past a rim, do not extend that overhang.
    constexpr double MaxSlide = 28.0;
    const FVector2D Extents(ContactMattress.HalfExtents.X, ContactMattress.HalfExtents.Y);
    const FVector2D MinShift(FMath::Clamp(-Extents.X - Footprint.Min.X, -MaxSlide, 0.0),
        FMath::Clamp(-Extents.Y - Footprint.Min.Y, -MaxSlide, 0.0));
    const FVector2D MaxShift(FMath::Clamp(Extents.X - Footprint.Max.X, 0.0, MaxSlide),
        FMath::Clamp(Extents.Y - Footprint.Max.Y, 0.0, MaxSlide));
    const FVector ContactShift = ResolvePlanarViewOverlap(Pivot, BodyRotation, Spheres, BodyProbes[0],
        MinShift, MaxShift, Along, Across);
    if (!ContactShift.IsNearlyZero())
    {
        BodySlide = ContactShift;
    }
    else
    {
        const double ReturnBlend = 1.0 - FMath::Exp(-8.0 * FMath::Clamp(BodyStepSeconds, 0.0f, MaxPoseStepSeconds));
        const double AlongShift = FMath::Clamp(BodySlide.Dot(Along) * (1.0 - ReturnBlend), MinShift.X, MaxShift.X);
        const double AcrossShift = FMath::Clamp(BodySlide.Dot(Across) * (1.0 - ReturnBlend), MinShift.Y, MaxShift.Y);
        BodySlide = Along * AlongShift + Across * AcrossShift;
    }
}

void UPillowStarsCompanionRig::ApplyBodyCollision(TArray<FTransform>& Pose)
{
    const bool bHeadOnly = bProtectSupport || !Pose.IsValidIndex(SpineIndex);
    const int32 PivotIndex = bHeadOnly ? NeckIndex : SpineIndex;
    if (BodyProbes.IsEmpty() || !Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(NeckIndex)
        || !Pose.IsValidIndex(ChestIndex) || !Pose.IsValidIndex(PivotIndex))
    {
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    const FVector Pivot = ToWorld.TransformPosition(Pose[PivotIndex].GetLocation());
    const FVector Neck = ToWorld.TransformPosition(Pose[NeckIndex].GetLocation());
    if (bBodySolvePending)
    {
        const FVector Head = ToWorld.TransformPosition(Pose[HeadIndex].GetLocation());
        const FVector Chest = ToWorld.TransformPosition(Pose[ChestIndex].GetLocation());
        const FVector Skull = Head + (Head - Neck).GetSafeNormal() * HeadCenterFromJoint;
        FPillowBodySphere Spheres[] = {{Skull, SolidHeadRadius}, {Chest, SolidTorsoRadius}};
        if (!bHeadOnly)
        {
            TArray<FPillowBodyProbe, TInlineAllocator<4>> Hands;
            for (int32 Index = 1; Index < BodyProbes.Num(); ++Index)
            {
                const FPillowBodyProbe& Hand = BodyProbes[Index];
                // The sampled hand touched last frame's displayed pose, including the headset's retreat.
                Hands.Add({Pivot + BodyRotation.UnrotateVector(Hand.Center - BodySlide - Pivot), Hand.Radius});
            }
            HandDeflection = HandPressure.Advance(BodyStepSeconds, Pivot, Neck, Spheres[0], Spheres[1], Hands, bBodyLying);
            const FVector SkullAfterNeck = Neck + HandDeflection.Neck.RotateVector(Skull - Neck);
            Spheres[0].Center = Pivot + HandDeflection.Spine.RotateVector(SkullAfterNeck - Pivot);
            Spheres[1].Center = Pivot + HandDeflection.Spine.RotateVector(Chest - Pivot);
        }
        const TConstArrayView<FPillowBodySphere> SolidParts(Spheres, bHeadOnly ? 1 : UE_ARRAY_COUNT(Spheres));
        const double MaxDegrees = bBodyLying ? 12.0 : (bHeadOnly ? 36.0 : 46.0);
        const FQuat PreviousRotation = BodyRotation;
        BodyRotation = BodyPhysics.Advance(BodyStepSeconds, Pivot, SolidParts, BodyProbes[0], bBodyLying, MaxDegrees);
        UpdateLyingSlide(ToWorld, Pivot, SolidParts);
        bBodySolvePending = false;
#if !UE_BUILD_SHIPPING
        constexpr double ContactMarker = 0.025;
        if ((PreviousRotation.GetAngle() > ContactMarker) != (BodyRotation.GetAngle() > ContactMarker))
        {
            UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion solid contact %s (%.1f degrees)"),
                BodyRotation.GetAngle() > ContactMarker ? TEXT("engaged") : TEXT("settled"),
                FMath::RadiansToDegrees(BodyRotation.GetAngle()));
        }
#endif
    }

    const auto ApplyJoint = [&](const FQuat& Rotation, const FVector& Joint, const TArray<int32>& Bones)
    {
        if (Rotation.IsIdentity())
        {
            return;
        }
        const FQuat ComponentRotation = ToWorld.GetRotation().Inverse() * Rotation * ToWorld.GetRotation();
        for (const int32 Index : Bones)
        {
            FTransform& Bone = Pose[Index];
            const FVector WorldLocation = ToWorld.TransformPosition(Bone.GetLocation());
            Bone.SetLocation(ToWorld.InverseTransformPosition(Joint + Rotation.RotateVector(WorldLocation - Joint)));
            Bone.SetRotation(ComponentRotation * Bone.GetRotation());
        }
    };
    ApplyJoint(HandDeflection.Neck, Neck, HeadAndNeckBones);
    ApplyJoint(BodyRotation * HandDeflection.Spine, Pivot, bHeadOnly ? HeadAndNeckBones : UpperBodyBones);
    if (!BodySlide.IsNearlyZero())
    {
        const FVector LocalSlide = ToWorld.InverseTransformVector(BodySlide);
        for (FTransform& Bone : Pose)
        {
            Bone.AddToTranslation(LocalSlide);
        }
    }
}

void UPillowStarsCompanionRig::FinalizeBoneTransform()
{
    if (bNeedToFlipSpaceBaseBuffers)
    {
        // Overlay the local expression and the world-space contact response before
        // publishing the animated pose. The hip and authored placement stay fixed.
        TArray<FTransform>& Pose = GetEditableComponentSpaceTransforms();
        if (!HeadReaction.IsIdentity() && Pose.IsValidIndex(HeadIndex))
        {
            FTransform& Head = Pose[HeadIndex];
            const FVector Joint = Head.GetLocation();
            Head.SetRotation(HeadReaction * Head.GetRotation());
            for (int32 Index : HeadChildren)
            {
                FTransform& Child = Pose[Index];
                Child.SetLocation(Joint + HeadReaction.RotateVector(Child.GetLocation() - Joint));
                Child.SetRotation(HeadReaction * Child.GetRotation());
            }
        }
        ApplyBodyCollision(Pose);
    }
    Super::FinalizeBoneTransform();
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
    MotionRig = NewObject<UPillowStarsCompanionRig>(GetOwner());
    MotionRig->SetupAttachment(AuthoredPivot);
    MotionRig->SetSkeletalMeshAsset(Mesh);
    MotionRig->FindContactBones();
    MotionRig->AddTickPrerequisiteActor(GetOwner());
    MotionRig->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MotionRig->SetCastShadow(false);
    MotionRig->bEnableUpdateRateOptimizations = false;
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
    SetContactMattress({});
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
        MotionRig->ResetBodyCollision();
    }
    ResetHandReaction();
    bViewerTracked = false;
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
    ResetHandReaction();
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
    SetContactMattress({});
    bPlaced = false;
    RequestedPose = CurrentPose = StepPose = EPillowCompanionPose::Seated;
    bViewerTracked = false;
    ResetHandReaction();
    if (MotionRig)
    {
        MotionRig->ResetBodyCollision();
    }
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

void UPillowStarsCompanion::SetContactMattress(const FPillowStarsBedOccluder& Mattress)
{
    if (MotionRig)
    {
        MotionRig->SetContactMattress(Mattress, LyingBounds);
    }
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
    return PoseBounds.IsValid && PoseBounds.ComputeSquaredDistanceToPoint(ViewerInPose) >= FMath::Square(PlacementClearance);
}

bool UPillowStarsCompanion::GetHandContactTargets(FVector& OutHead, FVector& OutChest) const
{
    if (!MotionRig || !bPlaced || !bViewerTracked || IsTransitioningPose() || SessionVisibility <= RestVisibilityThreshold)
    {
        return false;
    }

    FVector Head, Neck, Chest;
    if (!MotionRig->GetContactPose(Head, Neck, Chest))
    {
        return false;
    }
    OutHead = Head + (Head - Neck).GetSafeNormal() * HeadCenterFromJoint;
    OutChest = FMath::Lerp(Chest, Neck, 0.20);
    return true;
}

bool UPillowStarsCompanion::IsHandContactInsideBed(const FVector& WorldPoint) const
{
    if (!BedOccluder.IsValid() || WorldPoint.ContainsNaN())
    {
        return false;
    }
    const FVector Offset = WorldPoint - BedOccluder.Center;
    const FVector Along = BedOccluder.Outward;
    const FVector Across = FVector::UpVector.Cross(Along);
    const FVector& Extent = BedOccluder.HalfExtents;
    return FMath::Abs(Offset.Dot(Along)) <= Extent.X
        && FMath::Abs(Offset.Dot(Across)) <= Extent.Y
        && FMath::Abs(Offset.Z) <= Extent.Z;
}

void UPillowStarsCompanion::SetHandCollisionProbe(int32 Hand, const FVector& Finger, const FVector& Palm, bool bValid)
{
    check(Hand == 0 || Hand == 1);
    const bool bFingerExposed = bValid && !Finger.ContainsNaN() && !IsHandContactInsideBed(Finger);
    const bool bPalmExposed = bValid && !Palm.ContainsNaN() && !IsHandContactInsideBed(Palm);
    HandCollisionProbes[Hand][0] = {Finger, bFingerExposed ? FingertipRadius : 0.0};
    HandCollisionProbes[Hand][1] = {Palm, bPalmExposed ? PalmRadius : 0.0};
}

void UPillowStarsCompanion::ReactToHandContact(bool bPetting, const FVector& ContactWorldPosition)
{
    FVector HeadCenter, ChestCenter;
    if (ContactWorldPosition.ContainsNaN() || IsHandContactInsideBed(ContactWorldPosition)
        || !GetHandContactTargets(HeadCenter, ChestCenter))
    {
        return;
    }
    // Let an in-progress stroke settle before another gentle reaction. A tap
    // can interrupt it, but it starts from the head's current orientation.
    if (bPetting && HandReactionAge < 0.68f)
    {
        return;
    }

    FVector Head, Neck, Chest;
    if (!MotionRig->GetContactPose(Head, Neck, Chest))
    {
        return;
    }
    const FVector HeadUp = (Head - Neck).GetSafeNormal();
    const FVector TouchDirection = (ContactWorldPosition - HeadCenter).GetSafeNormal();
    FVector Axis = HeadUp.Cross(TouchDirection).GetSafeNormal();
    if (CurrentPose != EPillowCompanionPose::Seated)
    {
        // A resting head turns parallel to the mattress and keeps its pillow support.
        Axis = FVector::UpVector * (Axis.Z < 0.0 ? -1.0 : 1.0);
    }
    else if (Axis.IsNearlyZero())
    {
        Axis = HeadUp.Cross(MotionRig->GetForwardVector()).GetSafeNormal();
    }
    HandReactionAxis = MotionRig->GetComponentTransform().InverseTransformVectorNoScale(Axis * (bPetting ? 1.0 : -1.0));
    InitialHeadReaction = MotionRig->HeadReaction;
    bPettingReaction = bPetting;
    HandReactionAge = 0.0f;
}

float UPillowStarsCompanion::AdvanceHandReaction(float DeltaSeconds)
{
    const float Duration = bPettingReaction ? 0.90f : 0.34f;
    if (HandReactionAge >= Duration)
    {
        return 0.0f;
    }

    HandReactionAge = FMath::Min(HandReactionAge + FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds), Duration);
    const float Attack = FMath::SmoothStep(0.0f, bPettingReaction ? 0.24f : 0.075f, HandReactionAge);
    const float Release = 1.0f - FMath::SmoothStep(bPettingReaction ? 0.37f : 0.11f, Duration, HandReactionAge);
    const bool bSeated = CurrentPose == EPillowCompanionPose::Seated;
    const float Degrees = bPettingReaction ? (bSeated ? 5.0f : 3.0f) : (bSeated ? 8.0f : 4.0f);
    const FQuat Target(HandReactionAxis, FMath::DegreesToRadians(Degrees * Release));
    MotionRig->HeadReaction = FQuat::Slerp(InitialHeadReaction, Target, Attack);
    return (bPettingReaction ? 0.70f : 1.0f) * Attack * Release;
}

void UPillowStarsCompanion::ResetHandReaction()
{
    HandReactionAge = 1.0f;
    if (MotionRig)
    {
        MotionRig->HeadReaction = FQuat::Identity;
    }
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
            ResetHandReaction();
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
    const FPillowBodyProbe Hands[] = {HandCollisionProbes[0][0], HandCollisionProbes[0][1],
        HandCollisionProbes[1][0], HandCollisionProbes[1][1]};
    for (auto& Hand : HandCollisionProbes)
    {
        for (FPillowBodyProbe& Probe : Hand)
        {
            Probe.Radius = 0.0;
        }
    }
    if (!bPlaced)
    {
        return;
    }

    AdvancePoseTransition(DeltaSeconds);
    bViewerTracked = bViewValid && !ViewOrigin.ContainsNaN();
#if !UE_BUILD_SHIPPING
    if (UsesAuthoredModel())
    {
        UpdateBedOcclusion();
    }
#endif
    if (!bViewerTracked || SessionVisibility <= UE_KINDA_SMALL_NUMBER)
    {
        ResetHandReaction();
        if (MotionRig)
        {
            MotionRig->ResetBodyCollision();
        }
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
            const bool bTransitioning = IsTransitioningPose();
            MotionRig->SetBodyCollisionFrame(DeltaSeconds, ViewOrigin, Hands, bTransitioning,
                !bTransitioning && CurrentPose != EPillowCompanionPose::Seated);
            const bool bSettledOnBed = CurrentPose != EPillowCompanionPose::Seated && StepPose != EPillowCompanionPose::Seated;
            const float Target = bResting || bSettledOnBed ? 1.0f : Blink;
            ClosedEyes = FMath::FInterpConstantTo(ClosedEyes, Target, DeltaSeconds, 3.8f);
            const float TouchBlink = AdvanceHandReaction(DeltaSeconds);
            MotionRig->SetMorphTarget(BlinkMorph, FMath::Max(ClosedEyes, TouchBlink));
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
    const bool bShowFigure = bPlaced && bViewerTracked && SessionVisibility > UE_KINDA_SMALL_NUMBER;
    if (Figure && Figure->IsVisible() != bShowFigure)
    {
        Figure->SetVisibility(bShowFigure, !UsesAuthoredModel());
    }
    if (UsesAuthoredModel())
    {
        const float Opacity = bShowFigure ? FMath::Min(SessionVisibility / AuthoredFadeStart, 1.0f) : 0.0f;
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
        const bool bShowBed = bPlaced && bViewerTracked && bShowPreview;
        if (PreviewBed->IsVisible() != bShowBed)
        {
            PreviewBed->SetVisibility(bShowBed);
        }
    }
}

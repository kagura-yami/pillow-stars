#include "PillowStarsTrackedHand.h"
#include "Engine/SkeletalMesh.h"

namespace
{
const TCHAR* JointBoneSuffixes[] =
{
    TEXT("palm"), TEXT("wrist"),
    TEXT("thumb_metacarpal"), TEXT("thumb_proximal"), TEXT("thumb_distal"), TEXT("thumb_tip"),
    TEXT("index_metacarpal"), TEXT("index_proximal"), TEXT("index_intermediate"), TEXT("index_distal"), TEXT("index_tip"),
    TEXT("middle_metacarpal"), TEXT("middle_proximal"), TEXT("middle_intermediate"), TEXT("middle_distal"), TEXT("middle_tip"),
    TEXT("ring_metacarpal"), TEXT("ring_proximal"), TEXT("ring_intermediate"), TEXT("ring_distal"), TEXT("ring_tip"),
    TEXT("little_metacarpal"), TEXT("little_proximal"), TEXT("little_intermediate"), TEXT("little_distal"), TEXT("little_tip")
};
static_assert(UE_ARRAY_COUNT(JointBoneSuffixes) == EHandKeypointCount);
}

UPillowStarsTrackedHand::UPillowStarsTrackedHand()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCastShadow(false);
    SetHiddenInGame(true);
}

bool UPillowStarsTrackedHand::SetTrackedSide(EControllerHand Side)
{
    HideTrackedPose();
    if (Side != EControllerHand::Left && Side != EControllerHand::Right)
    {
        return false;
    }

    const bool bRight = Side == EControllerHand::Right;
    const TCHAR* MeshPath = bRight
        ? TEXT("/PICOOpenXR/Meshes/Hand/Right/SM_Hand_R.SM_Hand_R")
        : TEXT("/PICOOpenXR/Meshes/Hand/Left/SM_Hand_L.SM_Hand_L");
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
    if (!Mesh)
    {
        return false;
    }

    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    const FString SidePrefix = bRight ? TEXT("right_") : TEXT("left_");
    TArray<int32> Mapping;
    Mapping.Init(INDEX_NONE, Skeleton.GetNum());
    for (int32 Joint = 0; Joint < EHandKeypointCount; ++Joint)
    {
        const int32 Bone = Skeleton.FindBoneIndex(FName(*(SidePrefix + JointBoneSuffixes[Joint])));
        if (Bone == INDEX_NONE)
        {
            return false;
        }
        Mapping[Bone] = Joint;
    }

    TrackedSide = Side;
    BoneToJoint = MoveTemp(Mapping);
    ComponentSpacePose.SetNumUninitialized(Skeleton.GetNum());
    SetSkinnedAssetAndUpdate(Mesh);
    return true;
}

bool UPillowStarsTrackedHand::HasTrackedJoints(const FXRHandTrackingState& Tracking, double UnitsPerCentimeter)
{
    if (!Tracking.bValid || Tracking.TrackingStatus != ETrackingStatus::Tracked
        || Tracking.XRSpaceType != EXRSpaceType::UnrealWorldSpace || Tracking.HandKeyLocations.Num() != EHandKeypointCount
        || UnitsPerCentimeter <= UE_SMALL_NUMBER || !FMath::IsFinite(UnitsPerCentimeter))
    {
        return false;
    }
    // A runtime can report an active hand while individual joints contain default poses.
    const FVector& Wrist = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Wrist)];
    const FVector& Palm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
    if (Wrist.ContainsNaN() || FVector::DistSquared(Wrist, Palm) < FMath::Square(0.5 * UnitsPerCentimeter))
    {
        return false;
    }
    const double MaximumReachSquared = FMath::Square(34.0 * UnitsPerCentimeter);
    for (const FVector& Position : Tracking.HandKeyLocations)
    {
        if (Position.ContainsNaN() || FVector::DistSquared(Position, Wrist) > MaximumReachSquared)
        {
            return false;
        }
    }
    return true;
}

void UPillowStarsTrackedHand::UpdateTrackedPose(const FXRHandTrackingState& Tracking, double UnitsPerCentimeter)
{
    if (!GetSkinnedAsset() || Tracking.Hand != TrackedSide || !HasTrackedJoints(Tracking, UnitsPerCentimeter)
        || Tracking.HandKeyRotations.Num() != EHandKeypointCount || BoneSpaceTransforms.Num() != BoneToJoint.Num())
    {
        HideTrackedPose();
        return;
    }
    for (int32 Joint = 0; Joint < EHandKeypointCount; ++Joint)
    {
        if (Tracking.HandKeyRotations[Joint].ContainsNaN() || !Tracking.HandKeyRotations[Joint].IsNormalized())
        {
            HideTrackedPose();
            return;
        }
    }

    const int32 WristJoint = static_cast<int32>(EHandKeypoint::Wrist);
    const FTransform Wrist(Tracking.HandKeyRotations[WristJoint], Tracking.HandKeyLocations[WristJoint]);
    SetWorldTransform(Wrist);

    const FReferenceSkeleton& Skeleton = GetSkinnedAsset()->GetRefSkeleton();
    const TArray<FTransform>& ReferencePose = Skeleton.GetRefBonePose();
    // Parents precede their children. Convert the tracked world pose into bone-local transforms in one pass.
    for (int32 Bone = 0; Bone < BoneToJoint.Num(); ++Bone)
    {
        const int32 Joint = BoneToJoint[Bone];
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        const FTransform& ParentPose = Parent == INDEX_NONE ? FTransform::Identity : ComponentSpacePose[Parent];
        if (Joint == INDEX_NONE)
        {
            BoneSpaceTransforms[Bone] = ReferencePose[Bone];
            ComponentSpacePose[Bone] = ReferencePose[Bone] * ParentPose;
            continue;
        }

        const FTransform JointWorld(Tracking.HandKeyRotations[Joint], Tracking.HandKeyLocations[Joint]);
        ComponentSpacePose[Bone] = JointWorld.GetRelativeTransform(Wrist);
        BoneSpaceTransforms[Bone] = ComponentSpacePose[Bone].GetRelativeTransform(ParentPose);
    }

    RefreshBoneTransforms();
    // Wait for a second valid frame before revealing a freshly acquired hand.
    if (bHadValidFrame && bHiddenInGame)
    {
        SetHiddenInGame(false);
    }
    bHadValidFrame = true;
}

void UPillowStarsTrackedHand::HideTrackedPose()
{
    if (!bHiddenInGame)
    {
        SetHiddenInGame(true);
    }
    bHadValidFrame = false;
}

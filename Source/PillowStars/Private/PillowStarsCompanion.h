#pragma once

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Math/Box.h"
#include "PillowStarsBedOcclusion.h"
#include "PillowStarsBodyPhysics.h"
#include "PillowStarsCompanionPose.h"
#include "PillowStarsCompanion.generated.h"

class UMaterialInstanceDynamic;
class UAnimSequence;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsCompanionRig : public USkeletalMeshComponent
{
    GENERATED_BODY()

public:
    void FindContactBones();
    bool GetContactPose(FVector& Head, FVector& Neck, FVector& Chest) const;
    void SetBodyCollisionFrame(float DeltaSeconds, const FVector& Viewer, TConstArrayView<FPillowBodyProbe> Hands,
        bool bTransitioning, bool bLying);
    void SetContactMattress(const FPillowStarsBedOccluder& Mattress, const FBox& LyingBounds);
    void ResetBodyCollision();
    virtual void FinalizeBoneTransform() override;

    FQuat HeadReaction = FQuat::Identity;

private:
    void ApplyBodyCollision(TArray<FTransform>& Pose);
    void UpdateLyingSlide(const FTransform& ToWorld, const FVector& Pivot, TConstArrayView<FPillowBodySphere> Spheres);

    int32 HeadIndex = INDEX_NONE;
    int32 NeckIndex = INDEX_NONE;
    int32 ChestIndex = INDEX_NONE;
    int32 SpineIndex = INDEX_NONE;
    TArray<int32> HeadChildren;
    TArray<int32> UpperBodyBones;
    TArray<int32> HeadAndNeckBones;
    TArray<FPillowBodyProbe, TInlineAllocator<5>> BodyProbes;
    FPillowStarsBodyPhysics BodyPhysics;
    FPillowStarsHandPressure HandPressure;
    FPillowHandDeflection HandDeflection;
    FQuat BodyRotation = FQuat::Identity;
    FVector BodySlide = FVector::ZeroVector;
    FPillowStarsBedOccluder ContactMattress;
    FBox LyingSupportBounds{ForceInit};
    float BodyStepSeconds = 0.0f;
    bool bBodySolvePending = false;
    bool bProtectSupport = false;
    bool bBodyLying = false;
};

UCLASS()
class UPillowStarsCompanion : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build();
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false, bool bLieDown = false);
    void TransitionTo(const FTransform& Placement, EPillowCompanionPose Pose, const FPillowStarsBedOccluder& Bed);
    void SetBedOccluder(const FPillowStarsBedOccluder& Bed);
    void SetContactMattress(const FPillowStarsBedOccluder& Mattress);
    void Clear();
    bool IsPlaced() const { return bPlaced; }
    bool UsesAuthoredModel() const { return AwakePose != nullptr && RestPose != nullptr; }
    bool CanLieDown() const { return SupportsPose(EPillowCompanionPose::Supine); }
    bool IsLyingDown() const { return bPlaced && RequestedPose != EPillowCompanionPose::Seated; }
    bool HasMotionRig() const { return MotionRig != nullptr; }
    bool SupportsPose(EPillowCompanionPose Pose) const;
    EPillowCompanionPose GetCompanionPose() const { return RequestedPose; }
    bool IsTransitioningPose() const { return ActiveClip != nullptr && CurrentPose != StepPose; }
    const FBox& GetSeatedBounds() const { return SeatedBounds; }
    const FBox& GetLyingBounds() const { return LyingBounds; }
    bool IsResting() const { return bPlaced && bResting; }
    bool HasPlacementClearance(const FVector& Seat, const FVector& FacingDirection, const FVector& ViewOrigin,
        bool bLieDown = false) const;
    bool GetHandContactTargets(FVector& OutHead, FVector& OutChest) const;
    bool IsHandContactInsideBed(const FVector& WorldPoint) const;
    void SetHandCollisionProbe(int32 Hand, const FVector& Finger, const FVector& Palm, bool bValid);
    void ReactToHandContact(bool bPetting, const FVector& ContactWorldPosition);
    void SetSessionFade(float Visibility);
    void Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid = true);

private:
    void BuildAuthoredModel(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh);
    void BuildMotionRig();
    void SetMotionFrame(UAnimSequence* Clip, float Time);
    void StartPoseTransition();
    void AdvancePoseTransition(float DeltaSeconds);
    float AdvanceHandReaction(float DeltaSeconds);
    void ResetHandReaction();
    void UpdateVisibility();
    void UpdateBedOcclusion();

    UPROPERTY() TObjectPtr<USceneComponent> Figure;
    UPROPERTY() TObjectPtr<USceneComponent> AuthoredPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> AwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RestPose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingAwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingRestPose;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionRig> MotionRig;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> PoseClips;
    UPROPERTY() TObjectPtr<UAnimSequence> ActiveClip;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> AuthoredMaterials;
    UPROPERTY() TObjectPtr<USceneComponent> HeadPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftEye;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RightEye;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PreviewBed;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FaceMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> EyeMaterial;

    bool bPlaced = false;
    bool bViewerTracked = false;
    bool bShowPreview = false;
    bool bResting = false;
    bool bAuthoredEyesClosed = false;
    EPillowCompanionPose CurrentPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose StepPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose RequestedPose = EPillowCompanionPose::Seated;
    FTransform SeatedPlacement = FTransform::Identity;
    FTransform RestPlacement = FTransform::Identity;
    FTransform SegmentStart = FTransform::Identity;
    FTransform SegmentEnd = FTransform::Identity;
    float SegmentElapsed = 0.0f;
    float ClosedEyes = 0.0f;
    FBox SeatedBounds{ForceInit};
    FBox LyingBounds{ForceInit};
    FPillowStarsBedOccluder BedOccluder;
    bool bAppliedBedOcclusion = false;
    float SessionVisibility = 1.0f;
    float AppliedAuthoredOpacity = 1.0f;
    float ElapsedSeconds = 0.0f;
    bool bPettingReaction = false;
    float HandReactionAge = 1.0f;
    FVector HandReactionAxis = FVector::UpVector;
    FQuat InitialHeadReaction = FQuat::Identity;
    FPillowBodyProbe HandCollisionProbes[2][2]{};
};

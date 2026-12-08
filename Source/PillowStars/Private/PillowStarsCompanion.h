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
class UPillowStarsCompanionProps;

enum class EPillowCompanionGesture : uint8
{
    Greet,
    Look,
    Stretch,
    Invite,
    LeanIn,
    ReachOut,
};

enum class EPillowCompanionBedAction : uint8
{
    None,
    Daydream,
    Read,
    Settling,
    Sleep,
};

struct FPillowCompanionActivityPose
{
    FVector Viewer = FVector::ZeroVector;
    FVector InvitePoint = FVector::ZeroVector;
    FPillowStarsBedOccluder Pillow;
    double Clock = 0.0;
    double CueTime = 0.0;
    double Look = 0.0;
    double Dangle = 0.0;
    double Invite = 0.0;
    double Lean = 0.0;
    double Reach = 0.0;
    double Daydream = 0.0;
    double Reading = 0.0;
    double Sleeping = 0.0;
    double ProneSupport = 0.0;
};

struct FPillowCompanionEntrancePose
{
    FTransform Floor = FTransform::Identity;
    FVector Feet[2]{};
    FQuat FootYaw[2]{FQuat::Identity, FQuat::Identity};
    double FootLift[2]{};
    TOptional<FVector> DoorHandle;
    int32 DoorHand = 1;
    bool bClosingDoor = false;
    double StepPhase = 0.0;
    double Elapsed = 0.0;
    double TurnWeight = 0.0;
    double WalkBlend = 0.0;
    double WalkCycle = 0.0;
    double Peek = 0.0;
    double Wave = 0.0;
    double Sit = 0.0;
    bool bTurning = false;
    bool bWalking = false;
};

struct FPillowCompanionSeatedTurnPose
{
    FTransform Feet[2]{FTransform::Identity, FTransform::Identity};
    double WeightShift = 0.0;
    double Lean = 0.0;
    double LookPastSeat = 0.0;
    bool bConstrainFeet = false;
};

UCLASS()
class UPillowStarsCompanionRig : public USkeletalMeshComponent
{
    GENERATED_BODY()

public:
    void SetAuthoredMotionBounds(const FBox& LocalMotionBounds);
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
    void FindContactBones();
    bool GetContactPose(FVector& Head, FVector& Neck, FVector& Chest) const;
    bool GetActivityAnchors(FVector& Head, FVector& LeftHand, FVector& RightHand) const;
    void SetBodyCollisionFrame(float DeltaSeconds, const FVector& Viewer, TConstArrayView<FPillowBodyProbe> Hands,
        bool bTransitioning, bool bLying);
    void HoldBodyCollision();
    void ResetBodyCollision();
    void RebaseWorldContacts(const FTransform& Delta);
    virtual void FinalizeBoneTransform() override;
    bool SupportsEntrance() const;
    int32 GetUnloadedWalkFoot(const FTransform& Floor) const;
    void ResetWalkContacts();
    void CaptureStandingFeet(FPillowCompanionEntrancePose& Step) const;
    bool CaptureSeatedFoot(int32 Side, FTransform& Foot, FVector (&SolePoints)[2]) const;
#if WITH_DEV_AUTOMATION_TESTS
    bool GetWalkFootContact(int32 Side, FVector& Sole, FVector& Anchor, int32& Pivot, double& Weight) const;
#endif

    FQuat HeadReaction = FQuat::Identity;
    FQuat GestureHead = FQuat::Identity;
    double GestureWave = 0.0;
    double GestureStretch = 0.0;
    double GesturePhase = 0.0;
    float ChestBreath = 0.0f;
    FPillowCompanionActivityPose ActivityPose;
    TOptional<FPillowCompanionEntrancePose> Entrance;
    FPillowCompanionSeatedTurnPose SeatedTurn;

private:
    FBox AuthoredMotionBounds = FBox(ForceInit);

    struct FLimb
    {
        int32 Upper = INDEX_NONE;
        int32 Lower = INDEX_NONE;
        int32 End = INDEX_NONE;
        int32 Extension = INDEX_NONE;

        bool IsValid() const { return Upper != INDEX_NONE && Lower != INDEX_NONE && End != INDEX_NONE; }
    };

    struct FWalkFootPlant
    {
        FVector Anchor = FVector::ZeroVector;
        double Heading = 0.0;
        double Weight = 0.0;
        int32 Stride = INDEX_NONE;
        int32 Pivot = INDEX_NONE;
    };

    void RotateJoint(TArray<FTransform>& Pose, int32 Joint, const FQuat& Rotation) const;
    void AimJoint(TArray<FTransform>& Pose, int32 Joint, int32 Child, const FVector& Direction) const;
    void SolveLimb(TArray<FTransform>& Pose, const FLimb& Limb, const FVector& Target, const FVector& Pole) const;
    void ApplyEntrance(TArray<FTransform>& Pose);
    void ApplyWalkContacts(TArray<FTransform>& Pose, const FPillowCompanionEntrancePose& Step);
    void ApplyGesture(TArray<FTransform>& Pose) const;
    void ApplyActivityPose(TArray<FTransform>& Pose) const;
    void ApplyProneActivityPose(TArray<FTransform>& Pose) const;
    void AimActivityHand(TArray<FTransform>& Pose, int32 Side, const FVector& FingerDirection, const FVector& Dorsal,
        double Weight) const;
    void ApplySeatedTurn(TArray<FTransform>& Pose) const;
    int32 BuildViewerSpheres(const TArray<FTransform>& Pose, TArrayView<FPillowBodySphere> Parts, bool bHeadOnly) const;
    void ApplyBodyCollision(TArray<FTransform>& Pose);

    int32 HeadIndex = INDEX_NONE;
    int32 HipsIndex = INDEX_NONE;
    int32 NeckIndex = INDEX_NONE;
    int32 ChestIndex = INDEX_NONE;
    int32 SpineIndex = INDEX_NONE;
    TArray<int32> HeadChildren;
    TArray<int32> UpperBodyBones;
    TArray<int32> HeadAndNeckBones;
    TArray<FTransform> ReferencePose;
    TArray<int32> Parents;
    TArray<TArray<int32>> Subtrees;
    FLimb Legs[2];
    FLimb Arms[2];
    FVector ShoeOffsets[2][2]{};
    FWalkFootPlant WalkPlants[2];
    double WalkHipDrop = 0.0;
    double LastWalkSolveTime = -1.0;
    TArray<FPillowBodyProbe, TInlineAllocator<5>> BodyProbes;
    FPillowStarsBodyPhysics BodyPhysics;
    FPillowStarsBodyPhysics NeckPhysics;
    FPillowStarsHandPressure HandPressure;
    FPillowHandDeflection HandDeflection;
    FQuat BodyRotation = FQuat::Identity;
    FQuat NeckRotation = FQuat::Identity;
    FVector ViewerRetreat = FVector::ZeroVector;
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
    // Forward travel removed when baking the CMU walk onto this rig.
    static constexpr double WalkCycleCm = 125.69035;
    // The left shoe is already supporting weight under the pelvis at takeoff.
    static constexpr double WalkStartPhase = 9.62 / 39.0;

    void Build();
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false, bool bLieDown = false);
    bool BeginDoorEntrance(const FTransform& FloorPose, const FPillowStarsBedOccluder& Bed = {});
    void SetDoorEntranceFrame(const FTransform& FloorPose, double TurnStep, double MotionWeight, double PeekAlpha,
        double WaveAlpha, const TOptional<FVector>& DoorHandle = {}, bool bTurningInPlace = false,
        const TOptional<FTransform>& AnticipatedFloor = {}, bool bClosingDoor = false);
    void SetDoorWalkFrame(const FTransform& FloorPose, double TravelCm, double SpeedFraction);
    void BeginArrivalSit(const FTransform& Seat, const FPillowStarsBedOccluder& Bed);
    void FinishEntranceStanding();
    bool IsEntering() const { return bEntering; }
    bool IsStanding() const { return bStanding; }
    bool IsTurningToViewer() const { return SeatedFacing.bPending || SeatedFacing.bStepping; }
    void SetAutonomous(bool bEnabled);
    void SetActivityContext(const FPillowStarsBedOccluder& Mattress, bool bUserInteracting, float Volume);
    bool ConsumeSeatInvitation();
    EPillowCompanionBedAction GetBedAction() const { return BedAction; }
    void RequestGesture(EPillowCompanionGesture Gesture);
    bool GetActionAnchor(FVector& OutHead) const;
    bool RayHit(const FVector& Origin, const FVector& Direction, double& Distance) const;
    void TransitionTo(const FTransform& Placement, EPillowCompanionPose Pose, const FPillowStarsBedOccluder& Bed);
    void SetBedOccluder(const FPillowStarsBedOccluder& Bed);
    void SetPillowOccluder(const FPillowStarsBedOccluder& Pillow);
    void RebaseWorldAnchors(const FTransform& Delta);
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
    void SetRoomBrightness(float Brightness);
    void SetSessionFade(float Visibility);
    void Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid = true);

private:
    void BuildAuthoredModel(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh);
    void BuildMotionRig();
    void SetMotionFrame(UAnimSequence* Clip, float Time);
    void StartPoseTransition();
    void AdvancePoseTransition(float DeltaSeconds);
    void AdvanceSeatedFacing(float DeltaSeconds, const FVector& Viewer);
    void ResetSeatedFacing();
    void AdvanceGestures(float DeltaSeconds, const FVector& Viewer);
    void AdvanceBedActivity(float DeltaSeconds);
    void UpdateActivityPresentation(float DeltaSeconds, const FVector& Viewer, float Blink, float TouchBlink);
    void ResetActivity();
    TOptional<FVector> FindInvitationPoint(const FVector& Viewer) const;
    void SettleWalkFeet();
    void ResetEntrance();
    float AdvanceHandReaction(float DeltaSeconds);
    void ResetHandReaction();
    void ApplyRoomLighting();
    void UpdateVisibility();
    void UpdateBedOcclusion(bool bGeometryChanged = false);

    UPROPERTY() TObjectPtr<USceneComponent> Figure;
    UPROPERTY() TObjectPtr<USceneComponent> AuthoredPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> AwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RestPose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingAwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingRestPose;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionRig> MotionRig;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionProps> ActivityProps;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> PoseClips;
    UPROPERTY() TObjectPtr<UAnimSequence> NaturalWalk;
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
    bool bViewRenderable = false;
    bool bShowPreview = false;
    bool bResting = false;
    bool bAuthoredEyesClosed = false;
    bool bEntering = false;
    bool bArrivalSitting = false;
    bool bStanding = false;
    bool bAutonomous = false;
    int32 EntranceStep = INDEX_NONE;
    int32 SwingFoot = 0;
    FPillowCompanionEntrancePose EntrancePose;
    double TargetFootLift[2]{};
    double TargetWalkWeight = 0.0;
    double TargetTurnWeight = 0.0;
    FVector FootSwingStart = FVector::ZeroVector;
    FVector FootSwingEnd = FVector::ZeroVector;
    FQuat FootSwingStartYaw = FQuat::Identity;
    FQuat FootSwingEndYaw = FQuat::Identity;
    FVector PlantedFeet[2]{};
    FQuat PlantedFootYaw[2]{FQuat::Identity, FQuat::Identity};
    FRandomStream GestureRandom{60219};
    TOptional<EPillowCompanionGesture> ActiveGesture;
    float GestureTime = 0.0f;
    float GestureCooldown = 4.0f;
    double GestureYaw = 0.0;
    float NearbyGestureCooldown = 0.0f;
    float InvitationCooldown = 0.0f;
    float ActivityVolume = 1.0f;
    float BedActivityTime = 0.0f;
    float SmileWeight = 0.0f;
    float ExcitedWeight = 0.0f;
    float SmileTarget = 0.0f;
    float ExcitedTarget = 0.0f;
    EPillowCompanionBedAction BedAction = EPillowCompanionBedAction::None;
    FPillowStarsBedOccluder ActivityMattress;
    FVector InvitationPoint = FVector::ZeroVector;
    bool bUserInteracting = false;
    bool bWelcomedUser = false;
    bool bUserNearby = false;
    bool bAnnounceSeatInvitation = false;
    EPillowCompanionPose CurrentPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose StepPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose RequestedPose = EPillowCompanionPose::Seated;
    FTransform SeatedPlacement = FTransform::Identity;
    struct FSeatedFacingState
    {
        struct FFoot
        {
            FTransform Neutral = FTransform::Identity;
            FTransform From = FTransform::Identity;
            FTransform To = FTransform::Identity;
            FVector Sole[2]{};
            double TravelHeight = 0.0;
            double Duration = 0.0;
        };
        FTransform Anchor = FTransform::Identity;
        FFoot Feet[2];
        double Yaw = 0.0;
        double Candidate = 0.0;
        double FromYaw = 0.0;
        double ToYaw = 0.0;
        double Debounce = 0.0;
        double Time = 0.0;
        int32 Lead = 0;
        bool bHasFeet = false;
        bool bPending = false;
        bool bStepping = false;
    } SeatedFacing;
    FTransform RestPlacement = FTransform::Identity;
    FTransform SegmentStart = FTransform::Identity;
    FTransform SegmentEnd = FTransform::Identity;
    float SegmentElapsed = 0.0f;
    float ClosedEyes = 0.0f;
    FBox SeatedBounds{ForceInit};
    FBox LyingBounds{ForceInit};
    FPillowStarsBedOccluder BedOccluder;
    FPillowStarsBedOccluder PillowOccluder;
    bool bAppliedBedOcclusion = false;
    bool bAppliedPillowOcclusion = false;
    float SessionVisibility = 1.0f;
    float RoomBrightness = 1.0f;
    float AppliedAuthoredOpacity = 1.0f;
    float ElapsedSeconds = 0.0f;
    bool bPettingReaction = false;
    float HandReactionAge = 1.0f;
    FVector HandReactionAxis = FVector::UpVector;
    FQuat InitialHeadReaction = FQuat::Identity;
    FPillowBodyProbe HandCollisionProbes[2][2]{};
};

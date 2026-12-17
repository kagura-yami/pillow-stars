#pragma once

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Math/Box.h"
#include "PillowStarsBedOcclusion.h"
#include "PillowStarsBodyPhysics.h"
#include "PillowStarsDrape.h"
#include "PillowStarsDrapeRibbon.h"
#include "PillowStarsCompanionPose.h"
#include "PillowStarsCompanionPreferences.h"
#include "PillowStarsSocialSignals.h"
#include "PillowStarsCompanion.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UAnimSequence;
class UStaticMesh;
class UStaticMeshComponent;
class UPillowStarsCompanionProps;
class UPillowStarsCompanionDialogue;
enum class EPillowCompanionLine : uint8;
enum class EPillowEveningAction : uint8;

enum class EPillowCompanionGesture : uint8
{
    Greet,
    Stretch,
    Invite,
    Yawn,
    Thanks,
};

enum class EPillowCompanionBedAction : uint8
{
    None,
    Daydream,
    Read,
    Settling,
    Sleep,
};

enum class EPillowCompanionRestCue : uint8
{
    None,
    WindDown,
    LieOnSide,
    ReadInBed,
};

enum class EPillowCompanionRoutine : uint8
{
    Normal,
    Quiet,   // Keep still during guidance or a fade.
    Drowsy,  // The user explicitly asked to settle.
};

struct FPillowCompanionBreath
{
    explicit FPillowCompanionBreath(int32 Seed = 0) : Random(Seed) {}
    void Advance(float DeltaSeconds, float Calm, float Yawn, float YawnBlend, bool bVoice);
    float Chest = 0.0f;
    float Shoulder = 0.0f;
    float Exhale = 0.0f;

private:
    FRandomStream Random;
    float Phase = 0.0f, Period = 0.0f, Inhale = 0.0f, ExhaleEnd = 0.0f, Depth = 0.0f;
    float Ease = 0.0f, VoiceSeconds = 0.0f, VoiceBlend = 0.0f, YawnWeight = 0.0f;
};

struct FPillowCompanionActivityPose
{
    FVector InvitePoint = FVector::ZeroVector;
    FPillowStarsBedOccluder Pillow;
    FRotator Glance = FRotator::ZeroRotator;
    FRotator Ribcage = FRotator::ZeroRotator;
    FRotator HeadAccent = FRotator::ZeroRotator;
    FRotator EyeAim = FRotator::ZeroRotator;
    double LapShift[2]{};
    double ShoulderSet[2]{};
    double ElbowSet[2]{};
    double WristSet[2]{};
    double StandingShift = 0.0;
    double FingerRoll[2]{};
    double Cuff[2]{};
    double Brush = 0.0;
    double OfferWrist[2]{};
    double RestLook = 0.0;
    double FingerPhase = 0.0;
    double Clock = 0.0;
    double CueTime = 0.0;
    double Yawn = 0.0;
    double Thanks = 0.0;
    double PresetBlend = 1.0;
    double Dangle = 0.0;
    double Invite = 0.0;
    double Daydream = 0.0;
    double RestTurn = 0.0;
    double Reading = 0.0;
    double PageTurn = 0.0;
    double ReadingTime = 0.0;
    double Sleeping = 0.0;
    double BedSupport = 0.0;
    double SideSupport = 0.0;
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
    double TurnLead = 0.0;
    int32 BraceSide = 0;
    double Peek = 0.0;
    double Wave = 0.0;
    double Sit = 0.0;
    bool bTurning = false;
    bool bWalking = false;
};

// Frame of unamplified contact sound in the listener's coordinate system.
struct FPillowCareSound
{
    float Pan = 0.0f;
    float Hair = 0.0f;
    float Cloth = 0.0f;
    float Breath = 0.0f;
    float Heart = 0.0f;
};

UCLASS()
class UPillowStarsCompanionRig : public USkeletalMeshComponent
{
    GENERATED_BODY()

public:
    void SetAuthoredMotionBounds(const FBox& LocalMotionBounds);
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
    void FindContactBones();
    void BuildContactShadows(UMaterialInstanceDynamic* Material);
    void SetContactVisibility(float Opacity);
    void SetMoonDirection(const FVector& Direction);
    void AdvanceLight(float Step, bool bSnap);
    void ResetGarmentMotion() { Drape.Reset(); Ribbon.Reset(); }
    FPillowStarsBedOccluder GarmentBed;
    bool GetContactPose(FVector& Head, FVector& Neck, FVector& Chest) const;
    bool GetActivityHead(FVector& Head) const;
    bool GetActivityAnchors(FVector& Head, FVector& LeftHand, FVector& RightHand) const;
    bool HasInvitationClearance(const FVector& WorldPoint) const;
    void SetBodyCollisionFrame(float DeltaSeconds, const FVector& Viewer, TConstArrayView<FPillowBodyProbe> Hands,
        bool bTransitioning, bool bLying, bool bAllowReply, const FVector& ViewerUp);
    double GetLapSupport() const { return FMath::SmoothStep(0.0, 1.0, LapTime); }
    double GetCheekContact() const { return FMath::SmoothStep(0.12, 1.0, CheekTime); }
    double GetCaressWeight() const { return Reply.Kind == EReply::Caress ? Reply.Weight() : 0.0; }
    double GetCaressBearing() const { return FMath::Clamp(Reply.Anchor.Y / 14.0, -1.0, 1.0); }
    double GetNuzzleWeight() const { return Reply.Kind == EReply::Nuzzle ? Reply.Weight() : 0.0; }
    double GetShoulderWeight() const { return Reply.Kind == EReply::Shoulder ? Reply.Weight() : 0.0; }
    double GetForeheadWeight() const { return Reply.Kind == EReply::Forehead ? Reply.Weight() : 0.0; }
    double GetHugWeight() const { return Reply.Kind == EReply::Hug ? Reply.Weight() : 0.0; }
    double GetBellyWeight() const { return Reply.Kind == EReply::Belly ? Reply.Weight() : 0.0; }
    double ShoulderLean() const { return GetShoulderWeight() * (Reply.Side ? 1.0 : -1.0); }
    bool HasCloseContact() const { return LapTime > 0.0 || CheekTime > 0.0 || ShoulderTime > 0.0
        || Reply.IsTorso() || Reply.Blend > 0.0 || LapOffer > 0.0 || LapReady > 0.0; }
    void OfferLap() { LapOffer = 30.0; }
    void CancelLapOffer() { LapOffer = 0.0; }
    bool IsOfferingLap() const { return LapOffer > 0.0; }
    FPillowCareSound SampleCareSound(const FVector& Viewer, const FVector& Right, float Exhale) const;
    void HoldBodyCollision();
    void ResetBodyCollision();
    void RebaseWorldContacts(const FTransform& Delta);
    virtual void FinalizeBoneTransform() override;
    bool SupportsEntrance() const;
    int32 GetUnloadedWalkFoot(const FTransform& Floor) const;
    void ResetWalkContacts();
    void CaptureStandingFeet(FPillowCompanionEntrancePose& Step) const;
#if WITH_DEV_AUTOMATION_TESTS
    bool GetWalkFootContact(int32 Side, FVector& Sole, FVector& Anchor, int32& Pivot, double& Weight) const;
#endif

    FQuat HeadReaction = FQuat::Identity;
    FQuat GestureHead = FQuat::Identity;
    double GestureWave = 0.0;
    double GestureStretch = 0.0;
    double GesturePhase = 0.0;
    float ChestBreath = 0.0f;
    double BedMirror = 0.0;
    double TransferPhase = 0.0;
    int32 TransferClip = INDEX_NONE;
    double BedShoulderLead = 0.0;
    double BraceWeight = 0.0;
    FVector BraceTarget = FVector::ZeroVector;
    FPillowCompanionActivityPose ActivityPose;
    TOptional<FPillowCompanionEntrancePose> Entrance;

private:
    FBox AuthoredMotionBounds = FBox(ForceInit);
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ContactShadows;
    float ShadowOpacity = 0.0f;
    FVector LightKey = FVector(-0.33, -0.50, 0.80).GetSafeNormal();
    FVector TargetKey = LightKey;
    void ProjectContacts(const TArray<FTransform>& Pose);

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
    void ApplyArmSwing(TArray<FTransform>& Pose, const FPillowCompanionEntrancePose& Step) const;
    void ApplyTransferFollowThrough(TArray<FTransform>& Pose) const;
    void ApplyBedTransfer(TArray<FTransform>& Pose) const;
    void ApplyMannerisms(TArray<FTransform>& Pose) const;
    void ApplyPosture(TArray<FTransform>& Pose) const;
    void ApplyGesture(TArray<FTransform>& Pose) const;
    void ApplyGesturePresets(TArray<FTransform>& Pose) const;
    void ApplyActivityPose(TArray<FTransform>& Pose) const;
    void ApplyPillowSupport(TArray<FTransform>& Pose) const;
    void AimActivityHand(TArray<FTransform>& Pose, int32 Side, const FVector& FingerDirection, const FVector& Dorsal,
        double Weight) const;
    void UpdateCloseContact(const TArray<FTransform>& Pose, const FVector& Skull);
    void MakeRoomOnLap(TArray<FTransform>& Pose) const;
    enum class EReply : uint8 { None, Caress, Nuzzle, Shoulder, Forehead, Hug, Belly };
    EReply TorsoContact(const TArray<FTransform>& Pose, const FVector& Eye, bool bOverLap,
        double ThighGap) const;
    void AdvanceContactReply(double Step, EReply Requested, const FVector& LocalEye, const FVector& ToViewer);
    void ApplyCaress(TArray<FTransform>& Pose) const;
    void ApplyComfort(TArray<FTransform>& Pose) const;
    void ApplyNuzzle(TArray<FTransform>& Pose) const;
    void ApplyBodyCollision(TArray<FTransform>& Pose);

    FPillowStarsDrape Drape;
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
    friend class FPillowStarsCompanionBenchmark;
    struct FSampleTime { uint64 Stance = 0, Garment = 0, Shadows = 0, Body = 0; };
    FSampleTime* SampleTime = nullptr;
#endif
    FPillowStarsDrapeRibbon Ribbon;
    int32 Belt[3]{INDEX_NONE, INDEX_NONE, INDEX_NONE};
    void FindGarmentBones();
    void ApplyGarment(TArray<FTransform>& Pose, bool bAdvance);

    int32 HeadIndex = INDEX_NONE;
    float CuffClearance = 0.0f;
    int32 EyeIndices[2]{INDEX_NONE, INDEX_NONE};
    int32 HipsIndex = INDEX_NONE;
    int32 NeckIndex = INDEX_NONE;
    int32 ChestIndex = INDEX_NONE;
    int32 SpineIndex = INDEX_NONE;
    TArray<int32> HeadChildren;
    TArray<int32> TailSegments;
    TArray<int32> UpperBodyBones;
    TArray<int32> HeadAndNeckBones;
    TArray<FTransform> ReferencePose;
    // StandingScratch also holds the last planted base in component space.
    // The rest of the pose pipeline always works on the engine's own buffer.
    TArray<FTransform> StandingScratch;
    TArray<FTransform> AnimatedScratch;
    TOptional<FPillowCompanionEntrancePose> CachedStand;
    FTransform CachedStandWorld = FTransform::Identity;
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPillowStarsGuestWalkTest;
    uint32 StandCacheHits = 0;
#endif
    TArray<int32> MirrorPartners;
    TArray<int32> Parents;
    TArray<TArray<int32>> Subtrees;
    FLimb Legs[2];
    FLimb Arms[2];
    int32 IndexFingerBones[2]{INDEX_NONE, INDEX_NONE};
    int32 LittleFingerBones[2]{INDEX_NONE, INDEX_NONE};
    int32 RightRingIndex = INDEX_NONE;
    int32 LeftRingIndex = INDEX_NONE;
    FVector ShoeOffsets[2][2]{};
    FWalkFootPlant WalkPlants[2];
    double WalkHipDrop = 0.0;
    double LastWalkSolveTime = -1.0;
    TArray<FPillowBodyProbe, TInlineAllocator<5>> BodyProbes;
    FPillowStarsBodyPhysics BodyPhysics;
    FPillowStarsHandPressure HandPressure;
    FPillowHandDeflection HandDeflection;
    FQuat BodyRotation = FQuat::Identity;
    FQuat NeckRotation = FQuat::Identity;
    struct FContactReply
    {
        EReply Kind = EReply::None;
        FVector Anchor = FVector::ZeroVector;
        FVector Eye = FVector::ZeroVector;
        FVector Crown = FVector::UpVector;
        double Blend = 0.0;
        double Age = 0.0;
        double Wait = 0.0;
        int32 Side = 0;
        bool bReleasing = false;
        bool bShort = false;
        double ListeningTime = 0.0;

        bool IsTorso() const { return Kind == EReply::Hug || Kind == EReply::Belly; }
        struct FTiming
        {
            double Dwell, Rise, HoldUntil, Fall, Release;
        };
        FTiming Timing() const;
        double Weight() const { return FMath::SmoothStep(0.0, 1.0, Blend); }
    };
    FContactReply Reply;
    bool bAllowContactReply = false;
    FVector LocalViewerUp = FVector::UpVector;
    double LapTime = 0.0;
    double LapOffset = 0.0;
    double CheekTime = 0.0;
    double ShoulderTime = 0.0;
    double LapOffer = 0.0;
    double LapReady = 0.0;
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
    bool BuildGuest(const FString& AssetFolder);
    bool SetAvatarRig(const FString& AssetFolder);
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false, bool bLieDown = false);
    bool BeginDoorEntrance(const FTransform& FloorPose, const FPillowStarsBedOccluder& Bed = {});
    bool BeginGuestWalk();
    bool IsEveningBusy() const;
    bool IsYawning() const { return ActiveGesture == EPillowCompanionGesture::Yawn; }
    void ReactToEvening(EPillowEveningAction Action, float Duration, const FVector& Target);
    bool FollowEveningLight(const FVector& Point);
    TOptional<FVector> SetDoorEntranceFrame(const FTransform& FloorPose, double TurnStep, double MotionWeight, double PeekAlpha,
        double WaveAlpha, const TOptional<FVector>& DoorHandle = {}, bool bTurningInPlace = false,
        const TOptional<FTransform>& AnticipatedFloor = {}, bool bClosingDoor = false, double RemainingTurn = 0.0);
    TOptional<FVector> SetDoorWalkFrame(const FTransform& FloorPose, double TravelCm, double SpeedFraction,
        double UpcomingTurn = 0.0);
    void BeginArrivalSit(const FTransform& Seat, const FPillowStarsBedOccluder& Bed);
    void FinishEntranceStanding();
    bool IsEntering() const { return bEntering; }
    bool IsStanding() const { return bStanding; }
    void SetAutonomous(bool bEnabled);
    void SetPace(EPillowCompanionPace InPace);
    void SetDialogueExpression(const UPillowStarsCompanionDialogue* Dialogue);
    void AdvanceSocialExchange(float Step, const FVector& Viewer, const TOptional<FVector>& LeftPalm,
        const TOptional<FVector>& RightPalm, UPillowStarsCompanionDialogue& Dialogue, bool bAllowed);
#if WITH_DEV_AUTOMATION_TESTS
    void PreviewComicFace(int32 Index, float Strength);
#endif
    void SetActivityContext(const FPillowStarsBedOccluder& Mattress, bool bUserInteracting, float Volume,
        bool bConversing = false, const FVector& ViewDirection = FVector::ZeroVector,
        EPillowCompanionRoutine InRoutine = EPillowCompanionRoutine::Normal, bool bAllowSleepTurn = true);
    void DeferAutonomousRest();
    EPillowCompanionRestCue ConsumeRestCue(bool bCanRecline);
    bool ConsumeSeatInvitation();
    EPillowCompanionBedAction GetBedAction() const { return BedAction; }
    void RequestGesture(EPillowCompanionGesture Gesture);
    bool OfferLap();
    FPillowCareSound SampleCareSound(const FVector& Viewer, const FVector& Right) const;
    bool GetActionAnchor(FVector& OutHead) const;
    bool RayHit(const FVector& Origin, const FVector& Direction, double& Distance) const;
    void TransitionTo(const FTransform& Placement, EPillowCompanionPose Pose, const FPillowStarsBedOccluder& Bed);
    void SetBedOccluder(const FPillowStarsBedOccluder& Bed);
    void SetPillowOccluder(const FPillowStarsBedOccluder& Pillow);
    void RebaseWorldAnchors(const FTransform& Delta);
    void Clear();
    bool IsPlaced() const { return bPlaced; }
    bool UsesAuthoredModel() const { return MotionRig || (AwakePose && RestPose); }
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
    void SetLightWarmth(float Warmth, const FVector& MoonDirection = FVector::ZeroVector);
    void SetSessionFade(float Visibility);
    void Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid = true,
        const FVector& ViewUp = FVector::UpVector);

private:
    friend struct FPillowStarsPanelTestAccess;
    friend class FPillowOS6HandInteractionTest;
    friend class FPillowStarsMannerismsTest;
    friend class FPillowStarsEveningCapture;
    friend class FPillowStarsCompanionBenchmark;
    void BuildFallback(UMaterialInterface* Base);
    void BuildStaticPoses(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh);
    bool BuildMotionRig(const FString& AssetFolder, bool bStandingOnly);
    void ConfigureRigBounds(bool bDefaultAvatar);
    void RebuildAuthoredMaterials();
    void SetMotionFrame(UAnimSequence* Clip, float Time);
    void StartPoseTransition();
    void AdvancePoseTransition(float DeltaSeconds);
    void AdvanceGestures(float DeltaSeconds, const FVector& Viewer);
    void ResetMannerisms();
    bool HasMannerism() const { return Manner != EMannerism::None; }
    void AdvanceMannerisms(float Step, bool bSeated, bool bAvailable, FRotator& Ribs, FRotator& Head, FRotator& Eyes);
    void AdvancePosture(float Step, bool bSeated, bool bFree, bool bCanAttend);
    double AdvanceLegMotion(float Step, bool bCanDangle);
    void ChooseIdleAction(const FVector& Viewer, const FVector& ToViewer, double ViewerDistance, double Facing);
    void AdvanceQuietTime(float DeltaSeconds, const FVector& Viewer, bool bInterrupted);
    void AdvanceBedActivity(float DeltaSeconds);
    void UpdateActivityPresentation(float DeltaSeconds, const FVector& Viewer, float Blink, float TouchBlink);
    void BindFaceControls();
    void AdvanceDialogueFace(float Step, bool bSleepFace);
    void UpdateFaceControls(float Step, bool bSleepFace, float Blink, float TouchBlink);
    float AdvanceBlink(float Step);
    void ResetActivity();
    TOptional<FVector> FindInvitationPoint(const FVector& Viewer) const;
    void OfferSeat(const FVector& Spot);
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
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ContactMaterial;
    float TargetWarmth = 0.0f;
    float LightWarmth = 0.0f;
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
    double TargetTurnLead = 0.0;
    double TargetTurnWeight = 0.0;
    FVector FootSwingStart = FVector::ZeroVector;
    FVector FootSwingEnd = FVector::ZeroVector;
    FQuat FootSwingStartYaw = FQuat::Identity;
    FQuat FootSwingEndYaw = FQuat::Identity;
    FVector PlantedFeet[2]{};
    FQuat PlantedFootYaw[2]{FQuat::Identity, FQuat::Identity};
    FRandomStream GestureRandom{60219};
    enum class EIdleAction : uint8 { None, Peek, LookAround, Invite, Stretch };
    EIdleAction LastIdleAction = EIdleAction::None;
    FRandomStream IdleRandom{0};
    float YawnAfter = 13.0f;
    float LegMotionTime = 0.0f;
    float LegMotionLength = 0.0f;
    float LegMotionStrength = 0.0f;
    FRandomStream SleepRandom{89621};
    FRandomStream ExpressionRandom{31081};
    float NextBlink = 4.6f;
    float BlinkAge = 1.0f;
    bool bSecondBlink = false;
    float YawnCooldown = 0.0f;
    float ThanksCooldown = 0.0f;
    float SleepStillTime = 0.0f;
    float NextSleepTurn = 0.0f;
    bool bSleepTurning = false;
    bool bSleepTurnAllowed = true;
    TOptional<EPillowCompanionGesture> ActiveGesture;
    float GestureTime = 0.0f;
    float GestureCooldown = 14.0f;
    float IdlePause = 0.0f;
    bool bIdleOccupied = false;

    enum class EMannerism : uint8 { None, Fingers, Cuff, FarLook };
    EMannerism Manner = EMannerism::None;
    EMannerism LastManner = EMannerism::None;
    FRandomStream MannerRandom{0};
    float MannerDelay = 0.0f;
    float MannerPhase = 0.0f;
    float MannerDuration = 1.0f;
    float MannerRelease = 0.0f;
    int32 MannerHand = 0;
    float ApproachGlanceCooldown = 0.0f;
    float InvitationCooldown = 0.0f;
    float GlanceRemaining = 0.0f;
    float EveningRemaining = 0.0f;
    float EveningDuration = 0.0f;
    EPillowEveningAction EveningAction{};
    FVector EveningEye = FVector::ZeroVector;
    FVector EveningFocus = FVector::ZeroVector;
    float RoomLookDuration = 0.0f;
    float GazeLeadTime = 0.0f;
    float ShiftClock = 0.0f;
    float ShiftDuration = 5.8f;
    double ShiftSide = 1.0;
    double ResponseSide = 1.0;
    double ResponseScale = 1.0;
    double ResponsePace = 1.0;
    EPillowCompanionLine PreviousLine{};
    FRotator GlanceTarget = FRotator::ZeroRotator;
    float ActivityVolume = 1.0f;
    float BedActivityTime = 0.0f;
    float QuietTime = 0.0f;
    TOptional<FVector> QuietViewerAnchor;
    FVector QuietViewDirection = FVector::ZeroVector;
    FVector ActivityViewDirection = FVector::ZeroVector;
    float SmileWeight = 0.0f;
    float SmileTarget = 0.0f;
    struct FFaceControl
    {
        float Applied = -1.0f;
        bool bSupported = false;
    };
    enum class EComicFace : uint8
    {
        Squeeze, Owo, Blank, Wink, Puff, Shy, Sparkle, Tear, Tease, Smug, Heart, Dizzy, Sweat, Cat, None
    };
    static constexpr int32 BasicFaceCount = 7;
    static constexpr int32 ComicFaceCount = static_cast<int32>(EComicFace::None);
    FFaceControl FaceControls[BasicFaceCount + ComicFaceCount];
    struct FComicReaction
    {
        EComicFace Face = EComicFace::None;
        EPillowCompanionLine Line{};
        float Time = 0.0f;
        float Hold = 0.0f;
        float LastLineTime = 0.0f;
        float TouchCooldown = 0.0f;
        uint8 Taps = 0, Strokes = 0, Greetings = 0, Refusals = 0, Replies = 0;
        bool bTouch = false;
    };
    FComicReaction Comic;
    EComicFace ResolveFace(EComicFace Face) const;
    void PlayComicFace(EComicFace Face, float Delay, float Hold, bool bTouch = false);
    void ReactToComicTouch(bool bStroke);
    float AdvanceComicFace(float Step, bool bSleepFace);
    void ApplyFaceWeights(const float (&Base)[BasicFaceCount], EComicFace Face, float Weight);
    struct FDialogueFace
    {
        float MouthA = 0.0f;
        float MouthO = 0.0f;
        float Smile = 0.0f;
        float Joy = 0.0f;
        float Brow = 0.0f;
        float Relax = 0.0f;
    };
    FDialogueFace DialogueFace;
    EPillowCompanionLine DialogueLine{};
    float DialogueTime = 0.0f;
    float RelaxWeight = 0.0f;
    float BrowWeight = 0.0f;
    EPillowCompanionBedAction BedAction = EPillowCompanionBedAction::None;
    FPillowStarsBedOccluder ActivityMattress;
    FVector InvitationPoint = FVector::ZeroVector;
    struct FSocialExchange
    {
        FPillowSocialSignals Signals;
        EPillowSocialSignal Pending = EPillowSocialSignal::None;
        float ReplyDelay = 0.0f;
        float Attention = 0.0f;
        float Question = 0.0f;
        float Invitation = 0.0f;
        float NearSeat = 0.0f;
        EPillowCompanionLine Spoken{};
    };
    FSocialExchange Social;
    bool bUserInteracting = false;
    EPillowCompanionRoutine Routine = EPillowCompanionRoutine::Normal;
    EPillowCompanionPace Pace = EPillowCompanionPace::Natural;
    float SettlingCalm = 0.0f;
    bool bDrowsyPoseChosen = false;
    bool bConversing = false;
    bool bWasConversing = false;
    bool bUserNearby = false;
    bool bLookingAtRoom = false;
    bool bAnnounceSeatInvitation = false;
    bool bWindDownAnnounced = false;
    bool bReclineRequested = false;
    EPillowCompanionPose CurrentPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose StepPose = EPillowCompanionPose::Seated;
    EPillowCompanionPose RequestedPose = EPillowCompanionPose::Seated;
    FTransform SeatedPlacement = FTransform::Identity;
    FTransform RestPlacement = FTransform::Identity;
    FTransform SegmentStart = FTransform::Identity;
    FTransform SegmentEnd = FTransform::Identity;
    float SegmentElapsed = 0.0f;
    float SegmentRate = 1.0f;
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
    FPillowCompanionBreath Breath;
    bool bPettingReaction = false;
    float HandReactionAge = 1.0f;
    FVector HandReactionAxis = FVector::UpVector;
    FQuat InitialHeadReaction = FQuat::Identity;
    FPillowBodyProbe HandCollisionProbes[2][2]{};
};

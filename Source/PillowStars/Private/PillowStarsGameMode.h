#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "HeadMountedDisplayTypes.h"
#include "PillowStarsBedOcclusion.h"
#include "PillowStarsBedsidePlacement.h"
#include "PillowStarsCompanionPose.h"
#include "PillowStarsCompanionPreferences.h"
#include "PillowStarsEntrancePath.h"
#include "PillowStarsEvening.h"
#include "PillowStarsGuestWalk.h"
#include "PillowStarsHandContact.h"
#include "PillowStarsBedtime.h"
#include "PillowStarsRoutine.h"
#include "PillowStarsGameMode.generated.h"

class IOpenXRHMD;
struct FSoftObjectPath;
struct FStreamableHandle;
class UAudioComponent;
class UCameraComponent;
class UInputAction;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMotionControllerComponent;
class UPillowStarsPassthrough;
class UPillowStarsSky;
class UPillowStarsAtmosphere;
class UPillowStarsCompanion;
class UPillowStarsCompanionASMR;
class UPillowStarsCompanionDialogue;
class UPillowStarsEntranceDoor;
class UPillowStarsGoodnight;
class UPillowStarsBreathGuide;
class UPillowStarsSceneScan;
class UPillowStarsTrackedHand;
class USceneComponent;
class USoundWave;
class UStaticMesh;
class UStaticMeshComponent;
class UWidgetComponent;
enum class EPillowStarsSceneScanStatus : uint8;
enum class EPillowCompanionDirective : uint8;

UCLASS()
class APillowStarsGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    APillowStarsGameMode();
};

UCLASS()
class APillowStarsPawn : public APawn
{
    GENERATED_BODY()
public:
    APillowStarsPawn();
    void UseNightMode();
    void ToggleStars();
    void ToggleConstellations();
    void PlayMeteorShower();
    void ToggleNoise();
    void ToggleRain();
    void ToggleCompanion();
    void SummonCompanion();
    void CycleTimer();
    void Recenter();
    void TogglePanel();
    void EndSession();
    void IncreaseVolume();
    void DecreaseVolume();

    const FPillowNightProgram* GetNightProgram() const { return Bedtime.Program; }
    bool IsBreathing() const { return Bedtime.bGuiding; }
    bool IsDrowsy() const { return Bedtime.bDrowsy; }
    bool IsMiniPanel() const { return bMiniPanel; }
    bool IsTimeHidden() const { return bHideTime; }
    FText GetMiniTitle() const;
    bool IsSkyOff() const { return Scene == EPillowScene::Night; }
    FText GetNightStage() const;
    FText GetNightDetail() const;
    float GetNightProgress() const;
    bool IsStarMode() const { return Scene == EPillowScene::Stars; }
    bool AreConstellationsVisible() const { return IsStarMode() && bConstellations; }
    bool IsNoiseOn() const { return bNoise; }
    bool IsRainOn() const { return bRain; }
    bool IsCompanionOn() const { return bCompanion; }
    bool IsPlacingCompanion() const { return BedsidePlaneZ.IsSet(); }
    bool IsMeasuringBed() const { return IsPlacingCompanion() && bMeasuringBed; }
    bool IsPlacingLyingPose() const { return IsPlacingCompanion() && PlacementPose != EPillowCompanionPose::Seated; }
    bool IsCompanionLying() const;
    bool HasAvatarChoices() const { return AvailableAvatars.Num() > 1; }
    bool IsChoosingGuest() const { return bChoosingGuest; }
    bool HasGuest() const { return GuestAvatar != EPillowControl::None; }
    bool CanInviteGuest() const;
    EPillowControl GetGuestAvatar() const { return GuestAvatar; }
    EPillowControl GetMainAvatar() const { return SelectedAvatar; }
    const FText& GetGuestFeedback() const { return GuestFeedback; }
    FText GetCompanionPaceLabel() const;
    const FText& GetCompanionPreferenceFeedback() const { return CompanionPreferenceFeedback; }
    bool IsControlVisible(EPillowControl Control) const;
    bool IsWaitingForRoom() const { return PendingSummon != ESummonRequest::None; }
    bool IsInSettings() const { return SettingsSection != EPillowControl::None; }
    EPillowPanelPage GetPanelPage() const
    {
        if (IsInSettings()) { return EPillowPanelPage::Settings; }
        if (TimerDraft) { return EPillowPanelPage::CustomTimer; }
        return bChoosingTimer ? EPillowPanelPage::Timer : PanelPage;
    }
    const FText& GetSettingsFeedback() const { return SettingsFeedback; }
    FPillowControlBounds GetPanelBounds(const FPillowControlBounds& Bounds) const;
    FText GetAudioStatus() const;
    FText GetCompanionPlacementHint() const;
    FText GetSceneScanLabel() const;
    FText GetTimerLabel() const;
    FText GetTimerSummary() const;
    FText GetTimerSetting(EPillowControl Control) const;
    FText GetVolumeLabel() const;
    FText GetBrightnessLabel() const;
    float GetSliderValue(EPillowControl Control) const;
    EPillowControl GetNatureChoice() const { return LastNature; }
    bool HasSavedMix() const { return SavedMix.IsSet(); }
    FText GetMixerStatus() const;
    int32 GetRoutineArt(int32 Index) const;
    FText GetRoutineName(int32 Index) const;
    FText GetRoutineDetail(int32 Index) const;
    FText GetRoutineFeedback() const;
    bool IsDeletingRoutine(int32 Index) const { return ConfirmRoutineIndex == Index && bDeleteRoutine; }
    bool IsEnding() const { return bEnding; }
    bool IsControlSelected(EPillowControl Control) const;
    bool IsControlHovered(EPillowControl Control) const { return HoveredControl == Control; }
    bool IsControlPressed(EPillowControl Control) const { return bDragging ? Control == EPillowControl::Move : PressedControl == Control; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

private:
    friend struct FPillowStarsPanelTestAccess;
    friend class FPillowOS6HandInteractionTest;
    friend class FPillowStarsApproachCapture;
    friend class FPillowStarsCompositionCapture;
    friend class FPillowStarsEveningCapture;
    friend class FPillowStarsCompanionBenchmark;
    friend class FPillowStarsPanelBenchmark;

    enum class ESummonRequest : uint8 { None, Bedside, Doorway };

    struct FPanelHit
    {
        FVector Point = FVector::ZeroVector;
        FVector2D Pixel = FVector2D::ZeroVector;
        double Distance = 0.0;
        EPillowControl Control = EPillowControl::None;
        bool bOnPlane = false;
        bool bOnPanel = false;
    };

    struct FCompanionHit
    {
        FVector Point = FVector::ZeroVector;
        EPillowCompanionDirective Directive{};
        bool bBody = false;
        bool bGuest = false;
        bool IsValid() const { return bBody || static_cast<uint8>(Directive) != 0; }
    };

    FPanelHit TracePanel(const FVector& Origin, const FVector& Direction, bool bTestControls = true) const;
    FCompanionHit TraceCompanion(const FVector& Origin, const FVector& Direction, double MaxDistance) const;
    void AdvanceCompanionInteraction(float DeltaSeconds, const FVector& Viewer, bool bViewValid,
        const FVector& HeadForward = FVector::ZeroVector, const FVector& HeadUp = FVector::ZeroVector);
    void DeferCompanionRest();
    void ReceiveCompanionDirective(EPillowCompanionDirective Directive);
    bool TryStartDoorArrival();
    void AdvanceDoorArrival(float DeltaSeconds, const FVector& Viewer);
    bool AdvanceGroundedTurn(double DeltaSeconds, double TargetYaw, bool bClearToTurn = true);
    void BuildArrivalAudio(double Unit);
    void PlayArrivalSound(UAudioComponent* Audio, USoundWave* Sound, const FVector& Location);
    void PlayArrivalFootstep(const TOptional<FVector>& Contact);
    void CancelDoorArrival();
    void UpdatePanelRay(const FVector& Origin, const FVector& Direction, bool bPressed,
        bool bReleased, bool bShowBeam, float DeltaSeconds, const FTransform* TrackingPose = nullptr,
        bool bImmediateGrab = false, const FVector2D& PanelStick = FVector2D::ZeroVector,
        bool bHandPinch = false);
    void UpdateMousePanel(bool bPressed, bool bReleased, float DeltaSeconds);
    void DrawPointer(const FVector& Origin, const FVector& Direction, const FVector& End,
        double DotScale, bool bTargeted, bool bShowBeam);
    void CancelPanelPointer();
    void SetPanelDragging(bool bActive);
    void RequestPanelRefresh();
    void SetPanelPage(EPillowPanelPage Page);
    void AdvanceMiniPanel(double Now);
    void AdjustMiniVolume(double StickY, double Now);
    void ToggleDrowsy();
    void ReadPanelPreferences();
    void ActivateSettings(EPillowControl Control);
    void RestorePanelSizeAndPosition();
    void SelectCompanionAvatar(EPillowControl Control);
    void InviteGuest(EPillowControl Control);
    void DismissGuest();
    void AdvanceEvening(float Step, const FVector& Viewer, bool bQuiet);
    bool ApplyCompanionAvatar(EPillowControl Control);
    void LoadCompanionPreferences();
    void SaveCompanionPreferences();
    void ActivateCompanionPreference(EPillowControl Control);
    void SetBedsideTargetReady(bool bReady);
    void RebasePanelGrab(const FTransform& TrackingPose);
    void FollowPanelView(const FVector& Viewer, const FQuat& Orientation, float DeltaSeconds);
    void ApplyPanelViewFrame(const FTransform& Frame);
    int32 GetTimerSeconds(double Now) const;
    void SetTimerPicker(bool bOpen) { TimerDraft.Reset(); bChoosingTimer = bOpen; }
    void SetSleepTimer(int32 Minutes, int32 FadeMinutes = 0);
    void ExtendSleepTimer();
    void BeginBedtime(const FPillowNightProgram& Program, const FPillowRoutine* Routine = nullptr);
    void LoadRoutines();
    FString RoutinePath(int32 Index) const;
    void ActivateRoutineControl(EPillowControl Control);
    bool IsRoutineControlVisible(EPillowControl Control) const;
    void PlayRoutine(int32 Index);
    void SaveRoutine(int32 Index);
    void ResetRoutinePrompt();
    void ExitBedtime();
    void AdvanceBedtime(double Now, bool bViewValid);
    void SetNightGain(float Value);
    void SetNightLightGain(float Value);
    void UpdateNightGains(double Now);
    void ApplyTrackVolume();
    void InitializeAudio();
    void FadeOutAudio(float Seconds);
    float TrackVolume(const UAudioComponent* Track) const;
    void SetMixerLevel(EPillowControl Control, float Value);
    FPillowSavedMix CaptureMix() const;
    void ApplyMix(const FPillowSavedMix& Mix);
    void SaveCurrentMix();
    void PlaySavedMix();
    bool MatchesSavedMix() const;
    float CompanionVolume() const { return PlaybackVolume() * Levels.Companion; }
    void ToggleNightSky();
    float PlaybackVolume() const { return Volume * NightGain; }
    void ActivateControl(EPillowControl Control);
    void BuildSky();
    void LeaveGoodnight();
    void SelectScene(EPillowScene NewScene);
    void ToggleBedsidePlacement();
    void ToggleBedMeasurement();
    void CancelBedsidePlacement();
    void ConfirmBedMeasurement(const FVector& Point, const FPillowStarsBedOccluder& Surface);
    void BeginBedsidePlacement(EPillowCompanionPose Pose);
    void ToggleCompanionPose();
    void RequestCompanionPose(EPillowCompanionPose Pose);
    void UseSupineCompanionPose() { RequestCompanionPose(EPillowCompanionPose::Supine); }
    void UseSideCompanionPose() { RequestCompanionPose(EPillowCompanionPose::Side); }
    void UseProneCompanionPose() { RequestCompanionPose(EPillowCompanionPose::Prone); }
    void AdjustBedsideHeight(double Delta);
    void RequestSceneScan();
    void UpdateSceneScan();
    void RequestSummon(ESummonRequest Request);
    void CancelPendingSummon();
    bool TryPlaceScannedCompanion();
    bool TryResolveScannedSeat(FVector& Seat, FVector& Facing, FPillowStarsBedOccluder& Bed) const;
    bool TryPlaceSimulatorCompanion();
    void PlaceCompanionOrOpenBedside();
    void PlaceConfirmedBedsideSeat();
    bool TryGetSimulatorBedSeat(FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed = nullptr,
        FPillowStarsBedOccluder* OutMattress = nullptr, FPillowStarsBedOccluder* OutPillow = nullptr) const;
    void PlaceCompanion(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder* Bed = nullptr,
        const FPillowStarsBedOccluder* Mattress = nullptr, const FPillowStarsBedOccluder* Pillow = nullptr);
    void SetCompanionPlacement(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder* Bed,
        const FPillowStarsBedOccluder* Mattress, const FPillowStarsBedOccluder* Pillow);
    void ApplyCompanionPose(const FTransform& Placement, EPillowCompanionPose Pose, bool bImmediatePlacement = false);
    void ClearCompanion();
    void RequestBedsideReferenceRefresh();
    void CaptureBedsideTrackingReference();
    void RebaseBedsidePlacement(const FTransform& Delta);
#if PLATFORM_ANDROID
    bool RefreshBedsideTrackingReference(IOpenXRHMD& Hmd, double Now);
#endif
    void SynchronizeMode();
    void ApplyEnvironmentBrightness();
    void SyncSkyVisibility();
    void SetSliderValue(EPillowControl Control, float Value);
    void DarkenRoom();
    void BrightenRoom();
    void UseRainMode();
    void UseMoonMode();
    void StartTrack(UAudioComponent* Track, bool bEnabled);
    void ToggleRecording(EPillowControl Control);
    void CancelRecordingLoad();
    void SyncLoop(EPillowControl Layer);
    bool HasPendingAudio() const { return PendingRecordingLoad || PendingRainLoad || PendingNoiseLoad; }
    void SwitchPlayingRecording(int32 Index);
    void FinishLoadingRecording(int32 Index, FSoftObjectPath Path);
    void ReleaseStoppedRecording(UAudioComponent* Recording, int32 Index);
    void SetVolume(float Value);
    void BeginPanelShortcut();
    void ReleasePanelShortcut();
    void CancelPanelShortcut();
    void SelectPressed();
    void SelectReleased();
    void PositionControls();
    void UpdateXRInteraction(float DeltaSeconds, double Now, bool bViewValid);
    void ProcessXRInteraction(float DeltaSeconds, double Now, bool bFocused);
    UStaticMeshComponent* AddPart(USceneComponent* Parent, UStaticMesh* Mesh,
        const FVector& Position, const FVector& Size, const FRotator& Rotation,
        UMaterialInterface* Material);
    UMaterialInstanceDynamic* MakeTint(const FLinearColor& Color);

    UPROPERTY() TObjectPtr<UCameraComponent> View;
    UPROPERTY() TObjectPtr<UMotionControllerComponent> LeftAim;
    UPROPERTY() TObjectPtr<UMotionControllerComponent> RightAim;
    UPROPERTY() TObjectPtr<UMotionControllerComponent> LeftGrip;
    UPROPERTY() TObjectPtr<UMotionControllerComponent> RightGrip;
    UPROPERTY() TObjectPtr<UPillowStarsTrackedHand> LeftTrackedHand;
    UPROPERTY() TObjectPtr<UPillowStarsTrackedHand> RightTrackedHand;
    UPROPERTY() TObjectPtr<UInputAction> LeftSelect;
    UPROPERTY() TObjectPtr<UInputAction> RightSelect;
    UPROPERTY() TObjectPtr<UInputAction> LeftSqueeze;
    UPROPERTY() TObjectPtr<UInputAction> RightSqueeze;
    UPROPERTY() TObjectPtr<UInputAction> LeftPanelStick;
    UPROPERTY() TObjectPtr<UInputAction> RightPanelStick;
    UPROPERTY() TObjectPtr<USceneComponent> Controls;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RoomShade;
    UPROPERTY() TObjectPtr<UPillowStarsSky> Sky;
    UPROPERTY() TObjectPtr<UPillowStarsAtmosphere> Atmosphere;
    UPROPERTY() TObjectPtr<UPillowStarsCompanion> Companion;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionASMR> CareAudio;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionDialogue> CompanionDialogue;
    UPROPERTY() TObjectPtr<UPillowStarsCompanion> Guest;
    UPROPERTY() TObjectPtr<UPillowStarsCompanionDialogue> GuestDialogue;
    UPROPERTY() TObjectPtr<UPillowStarsEntranceDoor> EntranceDoor;
    UPROPERTY() TObjectPtr<UPillowStarsSceneScan> SceneScan;
    UPROPERTY() TObjectPtr<UPillowStarsGoodnight> Goodnight;
    UPROPERTY() TObjectPtr<UPillowStarsBreathGuide> BreathGuide;
    UPROPERTY() TObjectPtr<UPillowStarsPassthrough> PassthroughLayer;
    UPROPERTY() TObjectPtr<UWidgetComponent> Panel;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PointerDot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PointerBeam;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PointerMaterial;
    UPROPERTY() TObjectPtr<UAudioComponent> Noise;
    UPROPERTY() TObjectPtr<UAudioComponent> Rain;
    UPROPERTY() TObjectPtr<UAudioComponent> Purr;
    UPROPERTY() TObjectPtr<UAudioComponent> DoorAudio;
    UPROPERTY() TObjectPtr<UAudioComponent> FootstepAudio;
    UPROPERTY() TObjectPtr<USoundWave> DoorOpenSound;
    UPROPERTY() TObjectPtr<USoundWave> DoorCloseSound;
    UPROPERTY() TArray<TObjectPtr<USoundWave>> FootstepSounds;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Recordings;
    TSharedPtr<FStreamableHandle> PendingRecordingLoad;
    TSharedPtr<FStreamableHandle> PendingNoiseLoad;
    TSharedPtr<FStreamableHandle> PendingRainLoad;
    friend class FPillowStarsAudioTest;
    UPROPERTY() TObjectPtr<UMaterialInterface> TintMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PreviewShade;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TranslucentShade;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;

    struct FAnalogPanelButton
    {
        bool bArmed = false;
        bool bDown = false;
        double ReleaseAt = 0.0;

        bool Update(float Value, bool bTracked, double Now);
    };
    struct FHandInput
    {
        // Keep the three joint arrays allocated, but never reuse last frame's tracking validity.
        FXRHandTrackingState Joints;
        FXRHandTrackingState& BeginSample(EControllerHand Side)
        {
            Joints.bValid = false;
            Joints.TrackingStatus = ETrackingStatus::NotTracked;
            Joints.Hand = Side;
            Joints.HandKeyLocations.Reset();
            Joints.HandKeyRotations.Reset();
            Joints.HandKeyRadii.Reset();
            return Joints;
        }
        FAnalogPanelButton Trigger;
        FAnalogPanelButton Grip;
        FPillowHandContact CompanionContact;
        FPillowHandContact GuestContact;
        TOptional<FVector> SocialPalm;
        enum class ESource : uint8 { None, Palm, Grip, Aim };
        ESource SocialSource = ESource::None;
        bool bPinchArmed = false;
        bool bPinchDown = false;
        bool bLoggedTrackedJoints = false;
        double RevealAt = 0.0;
    };
    enum class EPanelPress : uint8 { None, Trigger, Grip, Pinch };
    FHandInput HandInputs[2];
    FVector SmoothedRayOrigin = FVector::ZeroVector;
    FVector SmoothedRayDirection = FVector::ForwardVector;
    int32 ActiveHand = INDEX_NONE;
    int32 CapturedHand = INDEX_NONE;
    EPanelPress CapturedPress = EPanelPress::None;
    bool bCapturedAimRay = false;
    EPillowControl HoveredControl = EPillowControl::None;
    EPillowControl PressedControl = EPillowControl::None;
    bool bPanelPressActive = false;
    float BlankPinchSeconds = 0.0f;
    bool bCompanionPressActive = false;
    bool bPointerHighlighted = false;
    FCompanionHit PressedCompanionTarget;
    bool bDragging = false;
    int32 PresentedTimerSeconds = 0;
    bool bGrabHasPose = false;
    FVector GrabStartPosition = FVector::ZeroVector;
    FVector GrabOffset = FVector::ZeroVector;
    double GrabDistance = 0.0;
    double GrabDepthOffset = 0.0;
    FTransform PanelViewFrame = FTransform::Identity;
    bool bPanelFollowing = false;
    bool bPanelMoved = false;
    bool bMouseDown = false;
    bool bDeviceXR = false;
    bool bCanPassthrough = false;
    bool bOS6Preview = false;
    bool bSimulatorRoom = false;
    bool bTriedTrackedHandAssets = false;
    EPillowScene Scene = EPillowScene::Stars;
    EPillowPanelPage PanelPage = EPillowPanelPage::Tonight;
    EPillowControl SettingsSection = EPillowControl::None;
    EPillowControl SettingsDocument = EPillowControl::Terms;
    FText SettingsFeedback;
    bool bFollowPanel = true;
    bool bHideTime = false;
    bool bMiniPanel = false;
    bool bMiniVolumeArmed = false;
    double MiniPanelDeadline = 0.0;
    double MiniFeedbackDeadline = 0.0;
    FPillowBedtimeSession Bedtime;
    FString RoutineDirectory;
    TOptional<FPillowRoutine> Routines[FPillowRoutine::Count];
    // Own the playback metadata separately from the editable slots.
    TOptional<FPillowNightProgram> PlayingRoutine;
    int32 ConfirmRoutineIndex = INDEX_NONE;
    bool bDeleteRoutine = false;
    bool bSaveWithBreath = false;
    FText RoutineFeedback;
    FPillowWindDown WindDown;
    float NightGain = 1.0f;
    float NightLightGain = 1.0f;
    EPillowControl SelectedAvatar = EPillowControl::AvatarVictoria;
    EPillowControl GuestAvatar = EPillowControl::None;
    bool bChoosingGuest = false;
    bool bAddressGuest = false;
    FText GuestFeedback;
    FPillowGuestWalk GuestWalk;
    FPillowEvening Evening;
    int32 FollowedLight = INDEX_NONE;
    EPillowScene FollowedScene = EPillowScene::Night;
    FPillowCompanionPreferences CompanionPreferences;
    FString CompanionPreferenceFile;
    FText CompanionPreferenceFeedback;
    TSet<EPillowControl> AvailableAvatars;
    FText AvatarSelectionError;
    FPillowMixLevels Levels{0.70f, 0.40f, 1.0f, 0.80f};
    EPillowControl LastNature = EPillowControl::Brook;
    TOptional<FPillowSavedMix> SavedMix;
    FString MixFile;
    bool bMixSaveFailed = false;
    // Selection changes immediately. Keep the previous loop until the replacement is ready.
    EPillowControl SelectedRecording = EPillowControl::None;
    int32 PlayingRecordingIndex = INDEX_NONE;
    bool bRecordingFailed = false;
    bool bConstellations = false;
    bool bNoise = false;
    bool bRain = false;
    bool bCompanion = false;
    bool bBedsideViewValid = true;
    bool bBedsideTargetReady = false;
    bool bMeasuringBed = false;
    bool bBedSurfaceMeasured = false;
    TArray<FVector, TInlineAllocator<2>> BedMeasurementCorners;
    EPillowCompanionPose PlacementPose = EPillowCompanionPose::Seated;
    bool bBedTooSmallForLying = false;
    TOptional<double> BedsidePlaneZ;
    double BedsideStartEyeZ = 0.0;
    TOptional<FVector> ConfirmedBedsideSeat;
    FVector ConfirmedBedsideFacing = FVector::ForwardVector;
    FTransform CurrentSeatedPose = FTransform::Identity;
    TOptional<FTransform> CurrentLyingPose;
    FPillowStarsBedOccluder CurrentBedOccluder;
    FPillowStarsBedOccluder CurrentMattress;
    FPillowStarsBedOccluder CurrentPillow;
    FVector PreferredFootDirection = FVector::ZeroVector;
    PillowStarsBedsidePlacement::FTrackingReference BedsideTrackingReference;
    double BedsideReferenceRefreshAt = 0.0;
    bool bUsingXRBedSeat = false;
    ESummonRequest PendingSummon = ESummonRequest::None;
    struct FDoorArrival
    {
        enum class EPhase : uint8 { CrossThreshold, SettleDoor, FacePlayer, Greet, FaceRoom, Walk, FaceBed };
        struct FTurn
        {
            double StartYaw = 0.0;
            double Angle = 0.0;
            double Time = 0.0;
            int32 Steps = 0;
        } Turn;
        FPillowStarsEntrancePath Path;
        FTransform FloorPose;
        TOptional<FPillowStarsDoorway> Door;
        TOptional<FTransform> Seat;
        double Elapsed = 0.0;
        double Travel = 0.0;
        double WalkStartTravel = 0.0;
        double Speed = 0.0;
        double PhaseSeconds = 0.0;
        int32 NextFootstepSound = 0;
        EPhase Phase = EPhase::CrossThreshold;
        bool bWalking = false;
        bool bDoorRetired = false;
    } DoorArrival;
    bool bCompanionSleepingAudio = false;
    TOptional<EPillowStarsSceneScanStatus> PresentedSceneScanStatus;
    bool bEnding = false;
    EPillowControl NightCollection = EPillowControl::TonightClassic;
    float SkyBrightness = 1.0f;
    bool bChoosingTimer = false;
    TOptional<FPillowTimerDraft> TimerDraft;
    int32 TimerMinutes = 0;
    float Volume = 0.45f;
    float Brightness = 1.0f;
    double TimerDeadline = 0.0;
    double FadeDeadline = 0.0;
    double GoodnightHintDeadline = 0.0;
    double PanelShortcutDeadline = 0.0;
};

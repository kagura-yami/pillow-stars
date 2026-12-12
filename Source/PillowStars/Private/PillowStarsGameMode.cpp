#include "PillowStarsGameMode.h"

#include "PillowStarsAtmosphere.h"
#include "PillowStarsBedPosePlacement.h"
#include "PillowStarsBedsidePlacement.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsEntranceDoor.h"
#include "PillowStarsGoodnight.h"
#include "PillowStarsOS6Reality.h"
#include "PillowStarsPanel.h"
#include "PillowStarsPassthrough.h"
#include "PillowStarsScannedBedPlacement.h"
#include "PillowStarsSceneScan.h"
#include "PillowStarsSky.h"
#include "PillowStarsTrackedHand.h"
#include "Algo/Find.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "MotionControllerComponent.h"
#include "OpenXRBlueprintFunctionLibrary.h"
#include "Sound/SoundWave.h"

#if PLATFORM_ANDROID
#include "Android/AndroidPlatformMisc.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "OpenXRCore.h"
#endif

#define LOCTEXT_NAMESPACE "PillowStars"

DEFINE_LOG_CATEGORY_STATIC(LogPillowPanel, Log, All);

namespace
{
constexpr float ControlDistance = 145.0f;
constexpr float PanelFollowSpeed = 18.0f;
constexpr double GoodnightFadeSeconds = 5.0;
constexpr double PanelShortcutHoldSeconds = 0.85;
constexpr float PointerReach = 420.0f;
constexpr double DefaultPanelScale = 0.084;
constexpr double MinimumPanelDistance = 80.0;
constexpr double MaximumPanelDistance = 310.0;
constexpr double MinimumPanelScale = DefaultPanelScale * 0.65;
constexpr double MaximumPanelScale = DefaultPanelScale * 1.6;
const FName TintParameter(TEXT("Tint"));
const FLinearColor PointerTargetTint(FColor::FromHex(TEXT("F0D5B5")));
const FLinearColor PointerIdleTint(FColor::FromHex(TEXT("C7C8CA")));
constexpr double ControllerReleaseGrace = 0.045;

FTransform UprightPanelView(const FVector& Location, const FQuat& Orientation)
{
    const FRotator ViewRotation = Orientation.Rotator();
    return FTransform(FRotator(FMath::ClampAngle(ViewRotation.Pitch, -80.0f, 80.0f), ViewRotation.Yaw, 0.0f), Location);
}

struct FRecording
{
    EPillowControl Control;
    const TCHAR* Asset;
};

constexpr FRecording AmbienceRecordings[] = {
    {EPillowControl::Ocean, TEXT("S_Ocean")},
    {EPillowControl::Brook, TEXT("S_Brook")},
    {EPillowControl::Crickets, TEXT("S_Crickets")},
    {EPillowControl::ForestWind, TEXT("S_ForestWind")},
    {EPillowControl::Campfire, TEXT("S_Campfire")},
};

struct FLocalAvatar
{
    EPillowControl Control;
    const TCHAR* Folder;
};

constexpr FLocalAvatar LocalAvatars[] = {
    {EPillowControl::AvatarEku, TEXT("/Game/PillowStars/LocalAvatars/Eku")},
    {EPillowControl::AvatarLime, TEXT("/Game/PillowStars/LocalAvatars/Lime")},
    {EPillowControl::AvatarChiffon, TEXT("/Game/PillowStars/LocalAvatars/Chiffon")},
    {EPillowControl::AvatarChocolat, TEXT("/Game/PillowStars/LocalAvatars/Chocolat")},
};

#if PLATFORM_ANDROID
PillowStarsBedsidePlacement::FTrackingReference GetPlacementTrackingReference(IOpenXRHMD& Hmd)
{
    return {GEngine->XRSystem->GetTrackingToWorldTransform(), reinterpret_cast<UPTRINT>(Hmd.GetSession()),
        reinterpret_cast<UPTRINT>(Hmd.GetTrackingSpace())};
}

void ResolveSimulatorLocalFrame(IOpenXRHMD& Hmd, float WorldToMeters,
    PillowStarsBedsidePlacement::FTrackingReference& Reference)
{
    FTransform LocalToWorld;
    if (PillowStarsOS6Reality::TryGetSimulatorLocalToWorld(Hmd, Reference.TrackingToWorld, WorldToMeters, LocalToWorld))
    {
        Reference.SimulatorLocalToWorld = LocalToWorld;
    }
}

bool SupportsPassthroughBlend(IOpenXRHMD& Hmd)
{
    uint32 Count = 0;
    XrEnvironmentBlendMode Modes[3];
    const XrResult Result = OpenXRDynamicAPI::xrEnumerateEnvironmentBlendModes(
        Hmd.GetInstance(), Hmd.GetSystem(), XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, UE_ARRAY_COUNT(Modes), &Count, Modes);
    return XR_SUCCEEDED(Result) && MakeArrayView(Modes, Count).Contains(XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND);
}
#endif

FLinearColor Tint(const TCHAR* Hex)
{
    return FLinearColor(FColor::FromHex(Hex));
}

FString SoundAssetPath(const TCHAR* Name)
{
    return FString::Printf(TEXT("/Game/PillowStars/Audio/%s.%s"), Name, Name);
}

void SetSound(UAudioComponent* Audio, const TCHAR* Name)
{
    Audio->SetSound(LoadObject<USoundWave>(nullptr, *SoundAssetPath(Name)));
}

void SetSpatialSound(UAudioComponent* Audio, float Radius)
{
    Audio->bOverrideAttenuation = true;
    Audio->AttenuationOverrides.bSpatialize = true;
    Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(Radius, 0, 0);
    Audio->AttenuationOverrides.FalloffDistance = 600;
}

UInputAction* LoadBedsideAction(const TCHAR* Name)
{
    return LoadObject<UInputAction>(nullptr, *FString::Printf(TEXT("/Game/PillowStars/Input/%s.%s"), Name, Name));
}

double ApplyStickDeadZone(double Axis)
{
    constexpr double DeadZone = 0.18;
    const double Strength = FMath::GetMappedRangeValueClamped(FVector2D(DeadZone, 1.0), FVector2D(0.0, 1.0), FMath::Abs(Axis));
    return FMath::Sign(Axis) * Strength;
}
}

APillowStarsGameMode::APillowStarsGameMode()
{
    DefaultPawnClass = APillowStarsPawn::StaticClass();
}

APillowStarsPawn::APillowStarsPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RoomOrigin")));

    View = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    View->SetupAttachment(GetRootComponent());
    View->SetFieldOfView(82.0f);

    Sky = CreateDefaultSubobject<UPillowStarsSky>(TEXT("Sky"));
    Sky->SetupAttachment(GetRootComponent());
    Atmosphere = CreateDefaultSubobject<UPillowStarsAtmosphere>(TEXT("Atmosphere"));
    Atmosphere->SetupAttachment(GetRootComponent());
    Companion = CreateDefaultSubobject<UPillowStarsCompanion>(TEXT("Companion"));
    Companion->SetupAttachment(GetRootComponent());
    CompanionDialogue = CreateDefaultSubobject<UPillowStarsCompanionDialogue>(TEXT("CompanionDialogue"));
    CompanionDialogue->SetupAttachment(GetRootComponent());
    EntranceDoor = CreateDefaultSubobject<UPillowStarsEntranceDoor>(TEXT("EntranceDoor"));
    EntranceDoor->SetupAttachment(GetRootComponent());
    SceneScan = CreateDefaultSubobject<UPillowStarsSceneScan>(TEXT("SceneScan"));
    Goodnight = CreateDefaultSubobject<UPillowStarsGoodnight>(TEXT("GoodnightHint"));
    Goodnight->SetupAttachment(GetRootComponent());

    LeftAim = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftHandAim"));
    LeftAim->SetupAttachment(GetRootComponent());
    LeftAim->SetTrackingMotionSource(TEXT("LeftAim"));
    RightAim = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightHandAim"));
    RightAim->SetupAttachment(GetRootComponent());
    RightAim->SetTrackingMotionSource(TEXT("RightAim"));
    LeftGrip = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftHandGrip"));
    LeftGrip->SetupAttachment(GetRootComponent());
    LeftGrip->SetTrackingMotionSource(TEXT("LeftGrip"));
    RightGrip = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightHandGrip"));
    RightGrip->SetupAttachment(GetRootComponent());
    RightGrip->SetTrackingMotionSource(TEXT("RightGrip"));

    Controls = CreateDefaultSubobject<USceneComponent>(TEXT("Controls"));
    Controls->SetupAttachment(GetRootComponent());

    Panel = CreateDefaultSubobject<UWidgetComponent>(TEXT("BedsideControls"));
    Panel->SetupAttachment(Controls);
    Panel->SetRelativeRotation(FRotator(0, 180, 0));
    Panel->SetRelativeScale3D(FVector(DefaultPanelScale));
    Panel->SetDrawSize(PillowPanelLayout::Size);
    Panel->SetWidgetSpace(EWidgetSpace::World);
    Panel->SetBlendMode(EWidgetBlendMode::Transparent);
    Panel->SetBackgroundColor(FLinearColor::Transparent);
    Panel->SetTranslucentSortPriority(1);
    Panel->SetManuallyRedraw(true);
    Panel->SetVisibility(false);
    Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    Noise = CreateDefaultSubobject<UAudioComponent>(TEXT("WhiteNoise"));
    Noise->SetupAttachment(GetRootComponent());
    Noise->bAutoActivate = false;
    Rain = CreateDefaultSubobject<UAudioComponent>(TEXT("BedsideRain"));
    Rain->SetupAttachment(GetRootComponent());
    Rain->SetRelativeLocation(FVector(145, -65, 20));
    Rain->bAutoActivate = false;
    SetSpatialSound(Rain, 250);
    Purr = CreateDefaultSubobject<UAudioComponent>(TEXT("CatPurr"));
    Purr->SetupAttachment(GetRootComponent());
    Purr->SetRelativeLocation(FVector(105, 48, -36));
    Purr->bAutoActivate = false;
    SetSpatialSound(Purr, 230);
}

void APillowStarsPawn::BeginPlay()
{
    Super::BeginPlay();
    Goodnight->Build();

#if PLATFORM_ANDROID
    bOS6Preview = PillowStarsOS6Reality::IsEnabled();
    if (bOS6Preview)
    {
        Brightness = 0.35f;
    }
#endif
    Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    TintMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    BuildSky();
    Atmosphere->Build(bOS6Preview ? 1.8f : 1.0f);
    Companion->Build();
    AvailableAvatars.Add(EPillowControl::AvatarVictoria);
    for (const FLocalAvatar& Avatar : LocalAvatars)
    {
        if (FPackageName::DoesPackageExist(FString(Avatar.Folder) / TEXT("CompanionRig")))
        {
            AvailableAvatars.Add(Avatar.Control);
        }
    }
    CompanionDialogue->Build();
    PointerMaterial = MakeTint(PointerIdleTint);
    PointerDot = AddPart(GetRootComponent(), Sphere, FVector::ZeroVector, FVector(0.9), FRotator::ZeroRotator, PointerMaterial);
    PointerDot->SetVisibility(false);
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    EntranceDoor->Build(Cube, Sphere, TintMaterial);
    PointerBeam = AddPart(GetRootComponent(), Cube, FVector::ZeroVector, FVector::OneVector, FRotator::ZeroRotator,
        MakeTint(Tint(TEXT("777984"))));
    PointerBeam->SetVisibility(false);
    Panel->SetSlateWidget(SNew(SPillowStarsPanel).Session(this));
    SetSound(Noise, TEXT("S_WhiteNoise"));
    SetSound(Rain, TEXT("S_Rain"));
    SetSound(Purr, TEXT("S_Purr"));
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(AmbienceRecordings); ++Index)
    {
        UAudioComponent* Recording = NewObject<UAudioComponent>(this);
        Recording->bAutoActivate = false;
        Recording->SetupAttachment(GetRootComponent());
        Recording->OnAudioFinishedNative.AddUObject(this, &APillowStarsPawn::ReleaseStoppedRecording, Index);
        Recording->RegisterComponent();
        Recordings.Add(Recording);
    }

#if !PLATFORM_ANDROID
    View->bLockToHmd = false;
    if (APlayerController* Player = Cast<APlayerController>(GetController()))
    {
        Player->bShowMouseCursor = true;
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        Player->SetInputMode(InputMode);
    }
#else
    bSimulatorRoom = bOS6Preview && FAndroidMisc::GetDeviceModel() == TEXT("swan_x86_64");
    FCoreDelegates::VRHeadsetRecenter.AddUObject(this, &APillowStarsPawn::RequestBedsideReferenceRefresh);
#endif

    PositionControls();
    SynchronizeMode();
    StartTrack(Rain, bRain);
}

void APillowStarsPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelRecordingLoad();
    Super::EndPlay(EndPlayReason);
}

void APillowStarsPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = FPlatformTime::Seconds();
    bool bViewValid = true;
    FVector ViewerPosition = View->GetComponentLocation();

#if PLATFORM_ANDROID
    IOpenXRHMD* Hmd = GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr;
    const bool bHasXR = Hmd && Hmd->IsRunning();
    const bool bXRHasFocus = bHasXR && (!FApp::UseVRFocus() || FApp::HasVRFocus());
    FQuat TrackingOrientation;
    FVector TrackingPosition;
    bViewValid = bXRHasFocus && GEngine->XRSystem->HasValidTrackingPosition()
        && GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, TrackingOrientation, TrackingPosition);
    if (bViewValid)
    {
        const FTransform TrackingToWorld = GEngine->XRSystem->GetTrackingToWorldTransform();
        ViewerPosition = TrackingToWorld.TransformPosition(TrackingPosition);
        bViewValid = !ViewerPosition.ContainsNaN() && !TrackingOrientation.ContainsNaN();
        if (bViewValid)
        {
            TrackingOrientation = TrackingToWorld.TransformRotation(TrackingOrientation);
        }
    }
    const bool bWasBedsideViewValid = bBedsideViewValid;
    bBedsideViewValid = bViewValid
        && (!(IsPlacingCompanion() || ConfirmedBedsideSeat || bUsingXRBedSeat) || RefreshBedsideTrackingReference(*Hmd, Now));
    if (bBedsideViewValid != bWasBedsideViewValid && IsPlacingCompanion())
    {
        Panel->RequestRenderUpdate();
    }
    if (!bXRHasFocus)
    {
        CancelPanelShortcut();
    }
    if (bHasXR != bDeviceXR)
    {
        bDeviceXR = bHasXR;
        bCanPassthrough = bHasXR && SupportsPassthroughBlend(*Hmd);
        if (bHasXR)
        {
            PillowStarsOS6Reality::LogRuntimeCapabilities(*Hmd);
            PositionControls();
            bool bSupported = false;
            bool bHasColor = false;
            bool bHasDepth = false;
            if (UPassthroughFunctionLibraryPICO::GetSupportedPassthroughPICO(bSupported, bHasColor, bHasDepth) && bSupported)
            {
                PassthroughLayer = NewObject<UPillowStarsPassthrough>(this);
                PassthroughLayer->SetupAttachment(GetRootComponent());
                PassthroughLayer->SetRoomTransmission(bOS6Preview ? 1.0f : Brightness);
                PassthroughLayer->RegisterComponent();
            }
        }
        else if (PassthroughLayer)
        {
            PassthroughLayer->DestroyComponent();
            PassthroughLayer = nullptr;
        }
        SynchronizeMode();
    }
    if (bViewValid)
    {
        FollowPanelView(ViewerPosition, TrackingOrientation, DeltaSeconds);
    }
    UpdateXRInteraction(DeltaSeconds, Now, bViewValid);
    UpdateSceneScan();
#else
    FollowPanelView(ViewerPosition, View->GetComponentQuat(), DeltaSeconds);
    UpdateMousePanel(false, false, DeltaSeconds);
#endif

    if (PanelShortcutDeadline > 0.0 && Now >= PanelShortcutDeadline)
    {
        CancelPanelShortcut();
        EndSession();
    }
    if (TimerDeadline > 0.0 && Now >= TimerDeadline)
    {
        EndSession();
    }
    if (Panel->IsVisible())
    {
        const int32 SecondsLeft = GetTimerSeconds(Now);
        if (PresentedTimerSeconds != SecondsLeft)
        {
            PresentedTimerSeconds = SecondsLeft;
            Panel->RequestRenderUpdate();
        }
    }
    if (FadeDeadline > 0.0)
    {
        const float Remaining = static_cast<float>(FMath::Clamp((FadeDeadline - Now) / GoodnightFadeSeconds, 0.0, 1.0));
        const float Fade = FMath::SmoothStep(0.0f, 1.0f, Remaining);
        Sky->SetSessionFade(Fade);
        Atmosphere->SetSessionFade(Fade);
        Companion->SetSessionFade(Fade);
        if (Remaining == 0.0f)
        {
            FadeDeadline = 0.0;
            ClearCompanion();
            Scene = EPillowScene::Night;
            SynchronizeMode();
        }
    }
    const bool bShowHint = bEnding && FadeDeadline == 0.0 && bViewValid && !Panel->IsVisible();
    if (bShowHint != Goodnight->IsVisible())
    {
        if (bShowHint)
        {
            const FVector Forward = View->GetForwardVector();
            Goodnight->SetWorldLocationAndRotation(View->GetComponentLocation() + Forward * 145.0, (-Forward).Rotation());
        }
        Goodnight->SetHintVisible(bShowHint);
    }
    if (IsStarMode())
    {
        Sky->Advance(DeltaSeconds, View->GetForwardVector());
    }
    Atmosphere->Advance(DeltaSeconds);
    AdvanceCompanionInteraction(DeltaSeconds, ViewerPosition, bBedsideViewValid);
}

bool APillowStarsPawn::FAnalogPanelButton::Update(float Value, bool bTracked, double Now)
{
    constexpr float ReleaseThreshold = 0.18f;
    constexpr float PressThreshold = 0.34f;
    if (!bTracked)
    {
        *this = {};
        return false;
    }
    if (!bArmed)
    {
        bArmed = Value <= ReleaseThreshold;
        return false;
    }

    if (!bDown)
    {
        bDown = Value >= PressThreshold;
        return bDown;
    }
    if (Value >= ReleaseThreshold)
    {
        ReleaseAt = 0.0;
    }
    else if (ReleaseAt == 0.0)
    {
        ReleaseAt = Now + ControllerReleaseGrace;
    }
    else if (Now >= ReleaseAt)
    {
        bDown = false;
        ReleaseAt = 0.0;
    }
    return false;
}

#if PLATFORM_ANDROID
void APillowStarsPawn::UpdateXRInteraction(float DeltaSeconds, double Now, bool bViewValid)
{
    if (!bDeviceXR || (FApp::UseVRFocus() && !FApp::HasVRFocus()))
    {
        HandInputs[0] = {};
        HandInputs[1] = {};
        ActiveHand = INDEX_NONE;
        if (LeftTrackedHand) { LeftTrackedHand->HideTrackedPose(); }
        if (RightTrackedHand) { RightTrackedHand->HideTrackedPose(); }
        CancelPanelPointer();
        return;
    }

    struct FHandRay
    {
        FVector Origin = FVector::ZeroVector;
        FVector Direction = FVector::ForwardVector;
        bool bTracked = false;
        bool bFromHand = false;
        bool bFromControllerAim = false;
        bool bOnCompanion = false;
        EPanelPress Pressed = EPanelPress::None;
    };

    const APlayerController* Player = Cast<APlayerController>(GetController());
    const UEnhancedPlayerInput* Input = Player ? Cast<UEnhancedPlayerInput>(Player->PlayerInput) : nullptr;
    const UInputAction* SelectActions[] = {LeftSelect.Get(), RightSelect.Get()};
    const UInputAction* GripActions[] = {LeftSqueeze.Get(), RightSqueeze.Get()};
    const UInputAction* StickActions[] = {LeftPanelStick.Get(), RightPanelStick.Get()};
    const UMotionControllerComponent* AimSources[] = {LeftAim.Get(), RightAim.Get()};
    const UMotionControllerComponent* GripSources[] = {LeftGrip.Get(), RightGrip.Get()};
    const EControllerHand Hands[] = {EControllerHand::Left, EControllerHand::Right};
    FHandRay Rays[2];
    const float UnitsPerCentimeter = GetWorldSettings()->WorldToMeters * 0.01f;
    const bool bPanelVisible = Panel->IsVisible();
    const bool bHandsNeedVisualGuide = bSimulatorRoom || Brightness <= UE_KINDA_SMALL_NUMBER
        || (!PassthroughLayer && !bCanPassthrough);
    const auto AddTrackedHand = [this](EControllerHand Side) -> UPillowStarsTrackedHand*
    {
        UPillowStarsTrackedHand* Hand = NewObject<UPillowStarsTrackedHand>(this);
        if (!Hand->SetTrackedSide(Side))
        {
            UE_LOG(LogPillowPanel, Warning, TEXT("Tracked %s hand mesh could not be loaded or mapped."),
                Side == EControllerHand::Left ? TEXT("left") : TEXT("right"));
            return nullptr;
        }
        Hand->SetupAttachment(GetRootComponent());
        Hand->RegisterComponent();
        return Hand;
    };
    FPillowHandContactTargets ContactTargets;
    const bool bCanTouchCompanion = bCompanion && bBedsideViewValid && !bEnding && !IsPlacingCompanion()
        && Companion->GetHandContactTargets(ContactTargets.Head, ContactTargets.Chest);
    FPillowHandContactEvent Contact;
    int32 SelectingHand = INDEX_NONE;
    bool bRevealPanel = false;
    bool bRecenterPanel = false;

    const auto UpdateButton = [Input, Now](const UInputAction* Action, FAnalogPanelButton& Button, bool bTracked)
    {
        const float Value = Input && Action ? Input->GetActionValue(Action).Get<float>() : 0.0f;
        return Button.Update(Value, bTracked && Input && Action, Now);
    };

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Hands); ++Index)
    {
        FHandInput& HandInput = HandInputs[Index];
        FHandRay& Ray = Rays[Index];
        const UMotionControllerComponent* Aim = AimSources[Index];
        const UMotionControllerComponent* Grip = GripSources[Index];
        const bool bControllerTracked = Aim->IsTracked() || Grip->IsTracked();
        const bool bTriggerPressed = UpdateButton(SelectActions[Index], HandInput.Trigger, bControllerTracked);
        const bool bGripPressed = UpdateButton(GripActions[Index], HandInput.Grip, bControllerTracked);
        bool bPinchPressed = false;

        FXRHandTrackingState Tracking;
        if (bViewValid)
        {
            UHeadMountedDisplayFunctionLibrary::GetHandTrackingState(this, EXRSpaceType::UnrealWorldSpace, Hands[Index], Tracking);
        }
        const int32 Thumb = static_cast<int32>(EHandKeypoint::ThumbTip);
        const int32 Finger = static_cast<int32>(EHandKeypoint::IndexTip);
        const bool bHandTracked = bViewValid && UPillowStarsTrackedHand::HasTrackedJoints(Tracking, UnitsPerCentimeter);
        if (bHandTracked)
        {
            if (!HandInput.bLoggedTrackedJoints)
            {
                UE_LOG(LogPillowPanel, Display, TEXT("Tracked %s hand acquired %d OpenXR joints."),
                    Index == 0 ? TEXT("left") : TEXT("right"), Tracking.HandKeyLocations.Num());
                HandInput.bLoggedTrackedJoints = true;
            }
            if (!bTriedTrackedHandAssets)
            {
                bTriedTrackedHandAssets = true;
                LeftTrackedHand = AddTrackedHand(EControllerHand::Left);
                RightTrackedHand = AddTrackedHand(EControllerHand::Right);
            }
            const double Gap = FVector::Distance(Tracking.HandKeyLocations[Thumb], Tracking.HandKeyLocations[Finger]);
            if (Gap >= 3.7 * UnitsPerCentimeter)
            {
                HandInput.bPinchArmed = true;
                HandInput.bPinchDown = false;
                HandInput.RevealAt = 0.0;
            }
            else if (HandInput.bPinchArmed && !HandInput.bPinchDown && Gap <= 2.45 * UnitsPerCentimeter)
            {
                HandInput.bPinchDown = true;
                HandInput.RevealAt = bPanelVisible ? 0.0 : Now + 0.55;
                bPinchPressed = true;
            }
        }
        else
        {
            HandInput.bPinchArmed = false;
            HandInput.bPinchDown = false;
            HandInput.RevealAt = 0.0;
        }

        const bool bUsingHand = CapturedHand == Index ? CapturedPress == EPanelPress::Pinch
            : bHandTracked && !HandInput.Trigger.bDown && !HandInput.Grip.bDown;
        const bool bFreeHand = bHandTracked && bUsingHand && !HandInput.bPinchDown && CapturedHand != Index;
        if (UPillowStarsTrackedHand* Hand = Index == 0 ? LeftTrackedHand.Get() : RightTrackedHand.Get())
        {
            bool bWithinCompanionReach = false;
            if (bCanTouchCompanion && bHandTracked)
            {
                // Keep the user's camera view clear until their hand is close enough to touch.
                const double Reach = (Hand->bHiddenInGame ? 47.0 : 55.0) * UnitsPerCentimeter;
                const FVector& Tip = Tracking.HandKeyLocations[Finger];
                const FVector& Palm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
                bWithinCompanionReach = FMath::Min3(FVector::DistSquared(Tip, ContactTargets.Head),
                    FVector::DistSquared(Tip, ContactTargets.Chest), FVector::DistSquared(Palm, ContactTargets.Head))
                    <= FMath::Square(Reach);
            }
            if (bUsingHand && bHandTracked && (bHandsNeedVisualGuide || bWithinCompanionReach))
            {
                Hand->UpdateTrackedPose(Tracking, UnitsPerCentimeter);
            }
            else
            {
                Hand->HideTrackedPose();
            }
        }
        if (bUsingHand && bHandTracked)
        {
            const FVector Palm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
            const FVector Wrist = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Wrist)];
            const FVector Knuckle = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::IndexProximal)];
            Ray.Origin = Knuckle;
            Ray.Direction = (Knuckle - (Palm + Wrist) * 0.5).GetSafeNormal();
            Ray.bTracked = !Ray.Direction.ContainsNaN() && !Ray.Direction.IsNearlyZero();
            Ray.bFromHand = Ray.bTracked;
        }
        else if (!bUsingHand && bControllerTracked)
        {
            const bool bUseAim = Aim->IsTracked()
                && (CapturedHand != Index || bCapturedAimRay || !Grip->IsTracked());
            const UMotionControllerComponent* PoseSource = bUseAim ? Aim : Grip;
            if (PoseSource->IsTracked())
            {
                Ray.Origin = PoseSource->GetComponentLocation();
                Ray.Direction = PoseSource->GetForwardVector();
                Ray.bTracked = true;
                Ray.bFromControllerAim = bUseAim;
            }
        }

        if (bCanTouchCompanion && bFreeHand)
        {
            FPillowHandContactSample Sample;
            Sample.IndexTip = Tracking.HandKeyLocations[Finger];
            Sample.IndexDistal = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::IndexDistal)];
            Sample.IndexKnuckle = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::IndexProximal)];
            Sample.Palm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
            Sample.bTipExposed = !Companion->IsHandContactInsideBed(Sample.IndexTip);
            Sample.bPalmExposed = !Companion->IsHandContactInsideBed(Sample.Palm);
            Companion->SetHandCollisionProbe(Index, Sample.IndexTip, Sample.Palm, true);
            const FPillowHandContactEvent HandContact = HandInput.CompanionContact.Update(Sample, ContactTargets,
                UnitsPerCentimeter, Now);
            if (Contact.Type == EPillowHandContact::None || HandContact.Type == EPillowHandContact::Poke)
            {
                Contact = HandContact;
            }
            if (bPanelVisible && FPillowHandContact::IsNearCompanion(Sample, ContactTargets, UnitsPerCentimeter))
            {
                // An open hand next to the companion does not draw a panel ray across the face.
                Ray.bTracked = false;
            }
        }
        else
        {
            HandInput.CompanionContact = {};
        }

        Ray.bOnCompanion = CapturedHand == INDEX_NONE && Ray.bTracked
            && TraceCompanion(Ray.Origin, Ray.Direction, PointerReach).IsValid();
        if (Ray.bOnCompanion && (bPinchPressed || bTriggerPressed))
        {
            HandInput.RevealAt = 0.0;
        }
        if (!bPanelVisible && !Ray.bOnCompanion && (bTriggerPressed || (HandInput.RevealAt > 0.0 && Now >= HandInput.RevealAt)))
        {
            HandInput.RevealAt = 0.0;
            bRevealPanel = true;
        }
        if (bGripPressed && bPanelVisible && Ray.bTracked && !Ray.bFromHand
            && TracePanel(Ray.Origin, Ray.Direction).bOnPanel)
        {
            Ray.Pressed = EPanelPress::Grip;
        }
        else if (bTriggerPressed && Ray.bTracked && !Ray.bFromHand)
        {
            Ray.Pressed = EPanelPress::Trigger;
        }
        else if (bPinchPressed && Ray.bFromHand)
        {
            Ray.Pressed = EPanelPress::Pinch;
        }
        else if (bGripPressed)
        {
            bRecenterPanel = true;
        }
        if (Ray.Pressed != EPanelPress::None)
        {
            SelectingHand = Index;
        }
    }

    if (Contact.Type != EPillowHandContact::None)
    {
        UE_LOG(LogPillowPanel, Display, TEXT("Tracked hand triggered a companion %s."),
            Contact.Type == EPillowHandContact::Stroke ? TEXT("stroke") : TEXT("poke"));
        Companion->ReactToHandContact(Contact.Type == EPillowHandContact::Stroke, Contact.Position);
        DeferCompanionRest();
    }
    const bool bRecenterRequested = bRecenterPanel && SelectingHand == INDEX_NONE && CapturedHand == INDEX_NONE;
    if (bRecenterRequested)
    {
        Recenter();
    }

    if (!bPanelVisible && CapturedHand == INDEX_NONE && (bRevealPanel || bRecenterRequested))
    {
        CancelPanelPointer();
        ActiveHand = INDEX_NONE;
        TogglePanel();
        return;
    }

    if (CapturedHand != INDEX_NONE && !Rays[CapturedHand].bTracked)
    {
        HandInputs[CapturedHand] = {};
        CancelPanelPointer();
        SelectingHand = INDEX_NONE;
    }

    int32 AimingHand = CapturedHand != INDEX_NONE ? CapturedHand : SelectingHand;
    if (AimingHand == INDEX_NONE)
    {
        AimingHand = ActiveHand != INDEX_NONE && Rays[ActiveHand].bTracked ? ActiveHand : (Rays[1].bTracked ? 1 : 0);
        const int32 OtherHand = 1 - AimingHand;
        const auto AimsAtControl = [this, &Rays, bPanelVisible](int32 Hand)
        {
            const FHandRay& Candidate = Rays[Hand];
            return Candidate.bTracked && (Candidate.bOnCompanion
                || (bPanelVisible && TracePanel(Candidate.Origin, Candidate.Direction, false).bOnPanel));
        };
        if (Rays[OtherHand].bTracked && (!Rays[AimingHand].bTracked
            || (!IsPlacingCompanion() && !AimsAtControl(AimingHand) && AimsAtControl(OtherHand))))
        {
            AimingHand = OtherHand;
        }
    }

    const FHandRay& Ray = Rays[AimingHand];
    if (!Ray.bTracked)
    {
        CancelPanelPointer();
        ActiveHand = INDEX_NONE;
        return;
    }

    const bool bPressed = CapturedHand == INDEX_NONE && SelectingHand != INDEX_NONE;
    const float Blend = AimingHand == ActiveHand && !bPressed ? 1.0f - FMath::Exp(-45.0f * DeltaSeconds) : 1.0f;
    SmoothedRayOrigin = FMath::Lerp(SmoothedRayOrigin, Ray.Origin, Blend);
    SmoothedRayDirection = FMath::Lerp(SmoothedRayDirection, Ray.Direction, Blend).GetSafeNormal();
    ActiveHand = AimingHand;

    const FHandInput& HandInput = HandInputs[AimingHand];
    const bool bHeld = (CapturedPress == EPanelPress::Trigger && HandInput.Trigger.bDown)
        || (CapturedPress == EPanelPress::Grip && HandInput.Grip.bDown)
        || (CapturedPress == EPanelPress::Pinch && HandInput.bPinchDown);
    const bool bReleased = CapturedHand != INDEX_NONE && !bHeld;
    const EPanelPress Press = CapturedHand != INDEX_NONE ? CapturedPress : Ray.Pressed;
    // Keep the grabbed point attached to the same tracked ray used to select the panel.
    const FTransform Pose(Ray.Direction.Rotation(), Ray.Origin);
    if (CapturedHand != INDEX_NONE && Press != EPanelPress::Pinch && Ray.bFromControllerAim != bCapturedAimRay)
    {
        if (!bDragging)
        {
            CancelPanelPointer();
            return;
        }
        RebasePanelGrab(Pose);
        bCapturedAimRay = Ray.bFromControllerAim;
        SmoothedRayOrigin = Ray.Origin;
        SmoothedRayDirection = Ray.Direction;
    }
    const UInputAction* StickAction = bHeld && (Press == EPanelPress::Trigger || Press == EPanelPress::Grip)
        ? StickActions[AimingHand] : nullptr;
    const FVector2D PanelStick = Input && StickAction ? Input->GetActionValue(StickAction).Get<FVector2D>() : FVector2D::ZeroVector;
    UpdatePanelRay(SmoothedRayOrigin, SmoothedRayDirection, bPressed, bReleased, true, DeltaSeconds,
        &Pose, Press == EPanelPress::Grip, PanelStick);
    if (bPressed && (bPanelPressActive || bCompanionPressActive))
    {
        CapturedHand = AimingHand;
        CapturedPress = Press;
        bCapturedAimRay = Ray.bFromControllerAim;
    }
}
#endif

APillowStarsPawn::FPanelHit APillowStarsPawn::TracePanel(const FVector& Origin, const FVector& Direction, bool bTestControls) const
{
    FPanelHit Hit;
    const FTransform& Transform = Panel->GetComponentTransform();
    const FVector Normal = Transform.GetUnitAxis(EAxis::X);
    const double Facing = FVector::DotProduct(Direction, Normal);
    if (Facing >= -0.001)
    {
        return Hit;
    }

    Hit.Distance = FVector::DotProduct(Transform.GetLocation() - Origin, Normal) / Facing;
    if (Hit.Distance < 0.0 || Hit.Distance > PointerReach)
    {
        return Hit;
    }

    Hit.Point = Origin + Direction * Hit.Distance;
    const FVector Local = Transform.InverseTransformPosition(Hit.Point);
    Hit.Pixel = FVector2D(-Local.Y, -Local.Z) + PillowPanelLayout::Size * Panel->GetPivot();
    Hit.bOnPlane = true;
    Hit.bOnPanel = PillowPanelLayout::Window.Contains(Hit.Pixel) || PillowPanelLayout::Navigation.Contains(Hit.Pixel);
    if (Hit.bOnPanel && bTestControls)
    {
        Hit.Control = PillowPanelLayout::HitTest(Hit.Pixel, PanelPage,
            [this](EPillowControl Control) { return IsControlVisible(Control); });
    }
    return Hit;
}

void APillowStarsPawn::UpdatePanelRay(const FVector& Origin, const FVector& Direction, bool bPressed,
    bool bReleased, bool bShowBeam, float DeltaSeconds, const FTransform* TrackingPose, bool bImmediateGrab,
    const FVector2D& PanelStick)
{
    const EPillowControl PreviousHover = HoveredControl;
    const EPillowControl PreviousPress = PressedControl;
    ON_SCOPE_EXIT
    {
        if (Panel->IsVisible() && (HoveredControl != PreviousHover || PressedControl != PreviousPress))
        {
            Panel->RequestRenderUpdate();
        }
    };
    FPanelHit Hit = Panel->IsVisible() && (!bDragging || bReleased) ? TracePanel(Origin, Direction) : FPanelHit{};
    const FCompanionHit CompanionHit = !bImmediateGrab && !bPanelPressActive
        ? TraceCompanion(Origin, Direction, Hit.bOnPanel ? Hit.Distance : PointerReach) : FCompanionHit{};
    CompanionDialogue->SetHovered(CompanionHit.Directive);
    if (bCompanionPressActive || CompanionHit.IsValid())
    {
        SetBedsideTargetReady(false);
        HoveredControl = EPillowControl::None;
        if (bPressed && CompanionHit.IsValid())
        {
            bCompanionPressActive = true;
            PressedCompanionTarget = CompanionHit;
        }
        if (bReleased)
        {
            if (bCompanionPressActive && PressedCompanionTarget.bBody && CompanionHit.bBody)
            {
                CompanionDialogue->Open();
            }
            else if (bCompanionPressActive && PressedCompanionTarget.Directive == CompanionHit.Directive && CompanionHit.IsValid()
                && !CompanionHit.bBody)
            {
                ReceiveCompanionDirective(CompanionHit.Directive);
            }
            bCompanionPressActive = false;
            PressedCompanionTarget = {};
            CapturedHand = INDEX_NONE;
            CapturedPress = EPanelPress::None;
            bCapturedAimRay = false;
        }
        PointerDot->SetVisibility(CompanionHit.IsValid());
        PointerBeam->SetVisibility(bShowBeam && CompanionHit.IsValid());
        if (CompanionHit.IsValid())
        {
            DrawPointer(Origin, Direction, CompanionHit.Point, 0.015, true, bShowBeam);
        }
        return;
    }
    if (!Panel->IsVisible())
    {
        SetBedsideTargetReady(false);
        PointerDot->SetVisibility(false);
        PointerBeam->SetVisibility(false);
        return;
    }
    FVector CandidateEdge = FVector::ZeroVector;
    FVector CandidateSeat = FVector::ZeroVector;
    FVector CandidateFacing = FVector::ForwardVector;
    const FVector Eye = View->GetComponentLocation();
    const bool bMeasureBed = IsMeasuringBed();
    const double WorldToMeters = GetWorldSettings()->WorldToMeters;
    FPillowStarsBedOccluder MeasuredSurface;
    bool bSeatTargeted = IsPlacingCompanion() && bBedsideViewValid && !Hit.bOnPanel && !bPanelPressActive
        && PillowStarsBedsidePlacement::TryResolveSeat(Origin, Direction, BedsidePlaneZ.GetValue(),
            Eye, CandidateEdge, bMeasureBed ? 0.20 * WorldToMeters : 75.0);
    if (bSeatTargeted && bMeasureBed)
    {
        if (BedMeasurementCorners.Num() == 1)
        {
            bSeatTargeted = PillowStarsBedsidePlacement::IsMeasuredLongEdge(
                BedMeasurementCorners[0], CandidateEdge, WorldToMeters);
        }
        else if (BedMeasurementCorners.Num() == 2)
        {
            bSeatTargeted = PillowStarsBedsidePlacement::TryResolveMeasuredBed(
                BedMeasurementCorners[0], BedMeasurementCorners[1], CandidateEdge, WorldToMeters, MeasuredSurface);
        }
    }
    else if (bSeatTargeted)
    {
        CandidateFacing = (Eye - CandidateEdge).GetSafeNormal2D();
        if (IsPlacingLyingPose())
        {
            const FBox& Bounds = Companion->GetLyingBounds();
            const FVector SeatOutward = CurrentSeatedPose.GetUnitAxis(EAxis::X);
            const FVector BedLength = FVector::CrossProduct(FVector::UpVector, SeatOutward);
            const FVector ToCenter = CandidateEdge - CurrentSeatedPose.GetLocation();
            const double Inward = -(ToCenter | SeatOutward);
            const double MinimumInward = FMath::Max(0.0, Bounds.GetExtent().Y - PillowStarsBedsidePlacement::SeatInset);
            const double EndView = (Eye - CandidateEdge) | BedLength;
            // Without a scan, accept a bed-center pick inward of the calibrated long edge.
            // The viewpoint may choose the end, but it cannot rotate the pose across the bed.
            bSeatTargeted = !CurrentMattress.IsValid() && Bounds.IsValid && Inward >= MinimumInward
                && Inward <= Bounds.GetSize().Y + PillowStarsBedsidePlacement::SeatInset
                && FMath::Abs(ToCenter | BedLength) <= Bounds.GetExtent().X
                && FMath::Abs(EndView) >= 0.5 * FVector::Dist2D(Eye, CandidateEdge);
            CandidateFacing = EndView >= 0.0 ? BedLength : -BedLength;
            const FVector Across = FVector::CrossProduct(FVector::UpVector, CandidateFacing);
            CandidateSeat = CandidateEdge - CandidateFacing * Bounds.GetCenter().X - Across * Bounds.GetCenter().Y;
            CandidateSeat.Z += 0.0075 * GetWorldSettings()->WorldToMeters - Bounds.Min.Z;
        }
        else if (CurrentMattress.IsValid())
        {
            bSeatTargeted = PillowStarsBedPosePlacement::TryResolveSeatOnMattress(CurrentMattress, CandidateEdge, Eye,
                GetWorldSettings()->WorldToMeters, CandidateSeat, CandidateFacing);
        }
        else
        {
            CandidateSeat = CandidateEdge - CandidateFacing * PillowStarsBedsidePlacement::SeatInset;
        }
        bSeatTargeted = bSeatTargeted
            && Companion->HasPlacementClearance(CandidateSeat, CandidateFacing, Eye, IsPlacingLyingPose());
    }
    SetBedsideTargetReady(bSeatTargeted);
    HoveredControl = Hit.Control;
    if (bSeatTargeted && bPressed && !bImmediateGrab)
    {
        if (bMeasureBed)
        {
            ConfirmBedMeasurement(CandidateEdge, MeasuredSurface);
        }
        else if (IsPlacingLyingPose())
        {
            CurrentLyingPose.Emplace(CandidateFacing.Rotation(), CandidateSeat);
            ApplyCompanionPose(CurrentLyingPose.GetValue(), PlacementPose);
        }
        else
        {
            ConfirmedBedsideSeat = CandidateSeat;
            ConfirmedBedsideFacing = CandidateFacing;
            PlaceConfirmedBedsideSeat();
        }
        bSeatTargeted = false;
    }
    if (bPressed && !bPanelPressActive && Hit.bOnPanel
        && (bImmediateGrab || Hit.Control != EPillowControl::None))
    {
        bPanelPressActive = true;
        PressedControl = bImmediateGrab ? EPillowControl::Move : Hit.Control;
        GrabDistance = Hit.Distance;
        GrabStartPosition = Controls->GetComponentLocation();
        bGrabHasPose = TrackingPose != nullptr;
        if (TrackingPose)
        {
            RebasePanelGrab(*TrackingPose);
        }
        else
        {
            GrabDepthOffset = 0.0;
            GrabOffset = GrabStartPosition - Hit.Point;
        }
    }

    const bool bSliding = bPanelPressActive && PillowPanelLayout::IsSlider(PressedControl);
    if (bSliding && Hit.bOnPlane && !bReleased)
    {
        SetSliderValue(PressedControl, PillowPanelLayout::SliderFraction(PressedControl, Hit.Pixel.X));
    }
    if (bPanelPressActive && !bSliding && !bDragging && !bReleased
        && (bImmediateGrab || PressedControl == EPillowControl::Move))
    {
        SetPanelDragging(true);
        UE_LOG(LogPillowPanel, Display, TEXT("Bedside panel grab started (%s)."), bGrabHasPose ? TEXT("tracked pose") : TEXT("ray"));
    }

    if (bDragging && !bPressed && !bReleased && (!bGrabHasPose || TrackingPose))
    {
        const FQuat CurrentRotation = Controls->GetComponentQuat();
        FVector DesiredLocation = bGrabHasPose
            ? TrackingPose->TransformPositionNoScale(GrabOffset)
            : Origin + Direction * GrabDistance + GrabOffset;
        const FVector ViewLocation = View->GetComponentLocation();
        const double StickSeconds = FMath::Min(DeltaSeconds, 0.05f);
        const double DepthInput = ApplyStickDeadZone(PanelStick.Y);
        if (DepthInput != 0.0 || GrabDepthOffset != 0.0)
        {
            constexpr double DepthSpeed = 100.0;
            const FVector FromView = DesiredLocation - ViewLocation;
            const double Distance = FromView.Size();
            const double TargetDistance = FMath::Clamp(Distance + GrabDepthOffset + DepthInput * DepthSpeed * StickSeconds,
                MinimumPanelDistance, MaximumPanelDistance);
            GrabDepthOffset = TargetDistance - Distance;
            DesiredLocation = ViewLocation + FromView.GetSafeNormal(UE_SMALL_NUMBER, View->GetForwardVector()) * TargetDistance;
        }
        const double ScaleInput = ApplyStickDeadZone(PanelStick.X);
        if (ScaleInput != 0.0)
        {
            constexpr double ScaleSpeed = 1.15;
            const double Scale = FMath::Clamp(
                Panel->GetRelativeScale3D().X * FMath::Exp(ScaleInput * ScaleSpeed * StickSeconds),
                MinimumPanelScale, MaximumPanelScale);
            Panel->SetRelativeScale3D(FVector(Scale));
        }
        const FQuat DesiredRotation = (DesiredLocation - ViewLocation).Rotation().Quaternion();
        const float Blend = 1.0f - FMath::Exp(-25.0f * DeltaSeconds);
        const FQuat Rotation = FQuat::Slerp(CurrentRotation, DesiredRotation, Blend);
        const FVector Position = FMath::Lerp(Controls->GetComponentLocation(), DesiredLocation, Blend);
        Controls->SetWorldLocationAndRotation(Position, Rotation);
        bPanelMoved = true;
    }

    if (bDragging && !bReleased)
    {
        Hit = TracePanel(Origin, Direction, false);
        HoveredControl = EPillowControl::None;
    }
    if (bReleased)
    {
        const EPillowControl ReleasedControl = PressedControl;
        const bool bLetGoOfPanel = bDragging;
        SetPanelDragging(false);
        bPanelPressActive = false;
        PressedControl = EPillowControl::None;
        CapturedHand = INDEX_NONE;
        CapturedPress = EPanelPress::None;
        bCapturedAimRay = false;
        if (bLetGoOfPanel)
        {
            UE_LOG(LogPillowPanel, Display, TEXT("Bedside panel moved %.1f cm (distance %.0f cm, scale %.0f%%)."),
                FVector::Distance(GrabStartPosition, Controls->GetComponentLocation()),
                FVector::Distance(View->GetComponentLocation(), Controls->GetComponentLocation()),
                Panel->GetRelativeScale3D().X * 100.0 / DefaultPanelScale);
        }
        else if (!bSliding && ReleasedControl != EPillowControl::None && ReleasedControl == Hit.Control)
        {
            ActivateControl(ReleasedControl);
            if (!Panel->IsVisible())
            {
                return;
            }
        }
    }

    const bool bShowDot = bShowBeam || Hit.bOnPanel || bDragging || bSliding || bSeatTargeted;
    PointerDot->SetVisibility(bShowDot);
    PointerBeam->SetVisibility(bShowBeam);
    if (!bShowDot)
    {
        return;
    }

    const FVector RayEnd = Origin + Direction * (bDragging ? GrabDistance : 165.0);
    const FVector PanelEnd = Hit.bOnPanel || (bSliding && Hit.bOnPlane) ? Hit.Point : RayEnd;
    const FVector End = bSeatTargeted ? CandidateEdge : PanelEnd;
    const bool bTargeted = bSeatTargeted || Hit.Control != EPillowControl::None || bDragging || (bSliding && !bReleased);
    DrawPointer(Origin, Direction, End, bSeatTargeted ? 0.027 : (bTargeted ? 0.015 : 0.009), bTargeted, bShowBeam);
}

void APillowStarsPawn::DrawPointer(const FVector& Origin, const FVector& Direction, const FVector& End,
    double DotScale, bool bTargeted, bool bShowBeam)
{
    const FVector TowardView = (View->GetComponentLocation() - End).GetSafeNormal();
    PointerDot->SetWorldTransform(FTransform(FQuat::Identity, End + TowardView * 0.9, FVector(DotScale)));
    if (bPointerHighlighted != bTargeted)
    {
        bPointerHighlighted = bTargeted;
        PointerMaterial->SetVectorParameterValue(TintParameter, bTargeted ? PointerTargetTint : PointerIdleTint);
    }

    if (bShowBeam)
    {
        const FVector Start = Origin + Direction * 6.0;
        const double Length = FVector::Distance(Start, End);
        PointerBeam->SetWorldTransform(FTransform(Direction.Rotation(), (Start + End) * 0.5,
            FVector(Length / 100.0, 0.0026, 0.0026)));
    }
}

void APillowStarsPawn::SetPanelDragging(bool bActive)
{
    if (bDragging == bActive)
    {
        return;
    }
    bDragging = bActive;
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::RebasePanelGrab(const FTransform& TrackingPose)
{
    GrabOffset = TrackingPose.InverseTransformPositionNoScale(Controls->GetComponentLocation());
    GrabDepthOffset = 0.0;
}

void APillowStarsPawn::UpdateMousePanel(bool bPressed, bool bReleased, float DeltaSeconds)
{
    if (!Panel->IsVisible() && !bCompanion)
    {
        return;
    }

    APlayerController* Player = Cast<APlayerController>(GetController());
    FVector Origin, Direction;
    if (Player && Player->DeprojectMousePositionToWorld(Origin, Direction))
    {
        UpdatePanelRay(Origin, Direction, bPressed, bReleased, false, DeltaSeconds);
    }
    else
    {
        CancelPanelPointer();
    }
}

void APillowStarsPawn::CancelPanelPointer()
{
    SetBedsideTargetReady(false);
    bCompanionPressActive = false;
    PressedCompanionTarget = {};
    CompanionDialogue->SetHovered(EPillowCompanionDirective::None);
    const bool bPointerStateChanged = HoveredControl != EPillowControl::None || PressedControl != EPillowControl::None;
    HoveredControl = EPillowControl::None;
    PressedControl = EPillowControl::None;
    bPanelPressActive = false;
    SetPanelDragging(false);
    bMouseDown = false;
    CapturedHand = INDEX_NONE;
    CapturedPress = EPanelPress::None;
    bCapturedAimRay = false;
    PointerDot->SetVisibility(false);
    PointerBeam->SetVisibility(false);
    if (bPointerStateChanged && Panel->IsVisible())
    {
        Panel->RequestRenderUpdate();
    }
}

void APillowStarsPawn::SetBedsideTargetReady(bool bReady)
{
    if (bBedsideTargetReady != bReady)
    {
        bBedsideTargetReady = bReady;
        Panel->RequestRenderUpdate();
    }
}

void APillowStarsPawn::SetPanelPage(EPillowPanelPage Page)
{
    if (PanelPage != Page)
    {
        PanelPage = Page;
        AvatarSelectionError = FText::GetEmpty();
        if (Page != EPillowPanelPage::Companion)
        {
            CancelBedsidePlacement();
        }
        Panel->RequestRenderUpdate();
    }
}

void APillowStarsPawn::SelectCompanionAvatar(EPillowControl Control)
{
    if (Control == SelectedAvatar || !AvailableAvatars.Contains(Control))
    {
        return;
    }
    const FLocalAvatar* Avatar = Algo::FindBy(LocalAvatars, Control, &FLocalAvatar::Control);
    const bool bReplaceAtBed = bCompanion && ConfirmedBedsideSeat.IsSet() && bBedsideViewValid
        && !Companion->IsEntering() && !Companion->IsStanding() && !IsPlacingCompanion();
    if (Companion->SetAvatarRig(Avatar ? FString(Avatar->Folder) : FString()))
    {
        SelectedAvatar = Control;
        AvatarSelectionError = FText::GetEmpty();
        ClearCompanion();
        StartTrack(Purr, false);
        if (bReplaceAtBed)
        {
            PlaceConfirmedBedsideSeat();
        }
    }
    else
    {
        AvatarSelectionError = LOCTEXT("AvatarUnavailable", "角色加载失败");
    }
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ActivateControl(EPillowControl Control)
{
    UE_LOG(LogPillowPanel, Display, TEXT("Bedside control confirmed: %d."), static_cast<int32>(Control));
    switch (Control)
    {
    case EPillowControl::PageScene: SetPanelPage(EPillowPanelPage::Scene); break;
    case EPillowControl::PageAudio: SetPanelPage(EPillowPanelPage::Audio); break;
    case EPillowControl::PageCompanion: SetPanelPage(EPillowPanelPage::Companion); break;
    case EPillowControl::AvatarVictoria:
    case EPillowControl::AvatarEku:
    case EPillowControl::AvatarLime:
    case EPillowControl::AvatarChiffon:
    case EPillowControl::AvatarChocolat: SelectCompanionAvatar(Control); break;
    case EPillowControl::Stars: SelectScene(EPillowScene::Stars); break;
    case EPillowControl::NightScene: UseNightMode(); break;
    case EPillowControl::RainScene: SelectScene(EPillowScene::Rain); break;
    case EPillowControl::MoonScene: SelectScene(EPillowScene::Moon); break;
    case EPillowControl::Constellations: ToggleConstellations(); break;
    case EPillowControl::Meteors: PlayMeteorShower(); break;
    case EPillowControl::Rain: ToggleRain(); break;
    case EPillowControl::Noise: ToggleNoise(); break;
    case EPillowControl::Companion:
        if (IsMeasuringBed()) { break; }
        if (bCompanion) { ToggleCompanion(); }
        else { SummonCompanion(); }
        break;
    case EPillowControl::BedsidePlacement: ToggleBedsidePlacement(); break;
    case EPillowControl::MeasureBed: ToggleBedMeasurement(); break;
    case EPillowControl::BedsideLower: AdjustBedsideHeight(-5.0); break;
    case EPillowControl::BedsideHigher: AdjustBedsideHeight(5.0); break;
    case EPillowControl::SceneScan:
        if (IsMeasuringBed()) { CancelBedsidePlacement(); }
        RequestSceneScan();
        break;
    case EPillowControl::CompanionPose: ToggleCompanionPose(); break;
    case EPillowControl::CompanionSupine: UseSupineCompanionPose(); break;
    case EPillowControl::CompanionSide: UseSideCompanionPose(); break;
    case EPillowControl::CompanionProne: UseProneCompanionPose(); break;
    case EPillowControl::Timer: CycleTimer(); break;
    case EPillowControl::Ocean:
    case EPillowControl::Brook:
    case EPillowControl::Crickets:
    case EPillowControl::ForestWind:
    case EPillowControl::Campfire: ToggleRecording(Control); break;
    case EPillowControl::Goodnight: EndSession(); break;
    case EPillowControl::Close: TogglePanel(); break;
    default: break;
    }
}

bool APillowStarsPawn::IsControlSelected(EPillowControl Control) const
{
    switch (Control)
    {
    case EPillowControl::PageScene: return PanelPage == EPillowPanelPage::Scene;
    case EPillowControl::PageAudio: return PanelPage == EPillowPanelPage::Audio;
    case EPillowControl::PageCompanion: return PanelPage == EPillowPanelPage::Companion;
    case EPillowControl::AvatarVictoria:
    case EPillowControl::AvatarEku:
    case EPillowControl::AvatarLime:
    case EPillowControl::AvatarChiffon:
    case EPillowControl::AvatarChocolat: return SelectedAvatar == Control;
    case EPillowControl::Stars: return IsStarMode();
    case EPillowControl::NightScene: return Scene == EPillowScene::Night;
    case EPillowControl::RainScene: return Scene == EPillowScene::Rain;
    case EPillowControl::MoonScene: return Scene == EPillowScene::Moon;
    case EPillowControl::Constellations: return AreConstellationsVisible();
    case EPillowControl::Rain: return IsRainOn();
    case EPillowControl::Noise: return IsNoiseOn();
    case EPillowControl::Companion: return IsCompanionOn() || (IsPlacingCompanion() && !IsPlacingLyingPose());
    case EPillowControl::BedsidePlacement: return IsPlacingCompanion();
    case EPillowControl::MeasureBed: return IsMeasuringBed() || bBedSurfaceMeasured;
    case EPillowControl::SceneScan: return SceneScan->IsBusy();
    case EPillowControl::CompanionPose: return IsPlacingLyingPose();
    case EPillowControl::CompanionSupine: return Companion->GetCompanionPose() == EPillowCompanionPose::Supine;
    case EPillowControl::CompanionSide: return Companion->GetCompanionPose() == EPillowCompanionPose::Side;
    case EPillowControl::CompanionProne: return Companion->GetCompanionPose() == EPillowCompanionPose::Prone;
    case EPillowControl::Timer: return TimerMinutes > 0;
    case EPillowControl::Ocean:
    case EPillowControl::Brook:
    case EPillowControl::Crickets:
    case EPillowControl::ForestWind:
    case EPillowControl::Campfire: return ActiveRecording == Control;
    default: return false;
    }
}

bool APillowStarsPawn::IsControlVisible(EPillowControl Control) const
{
    if (const TOptional<EPillowPanelPage> Page = PillowPanelLayout::GetControlPage(Control); Page && *Page != PanelPage)
    {
        return false;
    }
    if (Control >= EPillowControl::AvatarVictoria && Control <= EPillowControl::AvatarChocolat)
    {
        return AvailableAvatars.Contains(Control);
    }
    if (Control == EPillowControl::SceneScan)
    {
        return bDeviceXR || bOS6Preview;
    }
    if (Control == EPillowControl::MeasureBed)
    {
        return bDeviceXR && !bSimulatorRoom;
    }
    if (Control == EPillowControl::BedsidePlacement && IsMeasuringBed())
    {
        return false;
    }
    if (PillowPanelLayout::IsCompanionPoseControl(Control))
    {
        return false;
    }
    return !PillowPanelLayout::IsBedsideHeightControl(Control)
        || (IsMeasuringBed() ? BedMeasurementCorners.IsEmpty() : IsPlacingCompanion() && !CurrentMattress.IsValid());
}

bool APillowStarsPawn::IsCompanionLying() const
{
    return bCompanion && Companion->GetCompanionPose() != EPillowCompanionPose::Seated;
}

FText APillowStarsPawn::GetCompanionPlacementHint() const
{
    if (!IsPlacingCompanion())
    {
        return !AvatarSelectionError.IsEmpty() || !bBedSurfaceMeasured ? AvatarSelectionError
            : LOCTEXT("BedMeasured", "床面已标记");
    }
    if (!bBedsideViewValid)
    {
        return LOCTEXT("AwaitPlacementTracking", "等待头显定位");
    }
    if (IsMeasuringBed())
    {
        switch (BedMeasurementCorners.Num())
        {
        case 0: return LOCTEXT("MeasureFootCorner", "1/3 调到床面高度，点床尾角");
        case 1: return LOCTEXT("MeasureHeadCorner", "2/3 点同一长边的床头角");
        default: return LOCTEXT("MeasureAcrossCorner", "3/3 点对侧的床头角");
        }
    }
    if (bBedsideTargetReady)
    {
        return LOCTEXT("ConfirmBedsidePoint", "点击确认位置");
    }
    return IsPlacingLyingPose() ? LOCTEXT("AimBedCenter", "从床尾指床心")
        : LOCTEXT("PickBedsidePoint", "指向床沿，点击放置");
}

FText APillowStarsPawn::GetSceneScanLabel() const
{
    if (bAwaitingDoorSummon)
    {
        return LOCTEXT("ReadingDoorway", "寻找门口");
    }
    switch (SceneScan->GetStatus())
    {
    case EPillowStarsSceneScanStatus::Unavailable: return LOCTEXT("ScanUnavailable", "扫描不可用");
    case EPillowStarsSceneScanStatus::Querying: return LOCTEXT("ReadingRoom", "读取房间");
    case EPillowStarsSceneScanStatus::Capturing: return LOCTEXT("ScanningRoom", "扫描中");
    case EPillowStarsSceneScanStatus::NoBed: return SceneScan->GetDoors().IsEmpty()
        ? LOCTEXT("NoRoomFurnitureFound", "未找到门和床") : LOCTEXT("DoorWithoutBed", "已找到门，缺床");
    case EPillowStarsSceneScanStatus::BedsReady: return bOS6Preview
        ? LOCTEXT("RescanRoom", "重新扫描") : LOCTEXT("RecalibrateRoom", "重新标定");
    case EPillowStarsSceneScanStatus::PermissionDenied: return LOCTEXT("GrantSceneAccess", "授权扫描");
    case EPillowStarsSceneScanStatus::Failed: return LOCTEXT("RetryRoomScan", "重试扫描");
    default: return bOS6Preview ? LOCTEXT("ScanRoom", "空间扫描") : LOCTEXT("CalibrateRoom", "房间标定");
    }
}

void APillowStarsPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAction(TEXT("Select"), IE_Pressed, this, &APillowStarsPawn::SelectPressed);
    Input->BindAction(TEXT("Select"), IE_Released, this, &APillowStarsPawn::SelectReleased);
    Input->BindAction(TEXT("Night"), IE_Pressed, this, &APillowStarsPawn::UseNightMode);
    Input->BindAction(TEXT("Stars"), IE_Pressed, this, &APillowStarsPawn::ToggleStars);
    Input->BindAction(TEXT("Constellations"), IE_Pressed, this, &APillowStarsPawn::ToggleConstellations);
    Input->BindAction(TEXT("MeteorShower"), IE_Pressed, this, &APillowStarsPawn::PlayMeteorShower);
    Input->BindAction(TEXT("WhiteNoise"), IE_Pressed, this, &APillowStarsPawn::ToggleNoise);
    Input->BindAction(TEXT("Rain"), IE_Pressed, this, &APillowStarsPawn::ToggleRain);
    Input->BindAction(TEXT("Companion"), IE_Pressed, this, &APillowStarsPawn::SummonCompanion);
    Input->BindAction(TEXT("Timer"), IE_Pressed, this, &APillowStarsPawn::CycleTimer);
    Input->BindAction(TEXT("Recenter"), IE_Pressed, this, &APillowStarsPawn::Recenter);
    Input->BindAction(TEXT("Panel"), IE_Pressed, this, &APillowStarsPawn::TogglePanel);
    Input->BindAction(TEXT("Quiet"), IE_Pressed, this, &APillowStarsPawn::EndSession);
    Input->BindAction(TEXT("VolumeUp"), IE_Pressed, this, &APillowStarsPawn::IncreaseVolume);
    Input->BindAction(TEXT("VolumeDown"), IE_Pressed, this, &APillowStarsPawn::DecreaseVolume);
    Input->BindKey(EKeys::Zero, IE_Released, this, &APillowStarsPawn::ToggleCompanionPose);
    Input->BindKey(EKeys::H, IE_Pressed, this, &APillowStarsPawn::UseSupineCompanionPose);
    Input->BindKey(EKeys::J, IE_Pressed, this, &APillowStarsPawn::UseSideCompanionPose);
    Input->BindKey(EKeys::K, IE_Pressed, this, &APillowStarsPawn::UseProneCompanionPose);

#if PLATFORM_ANDROID
    if (PillowStarsOS6Reality::IsEnabled())
    {
        Input->BindKey(EKeys::LeftBracket, IE_Pressed, this, &APillowStarsPawn::DarkenRoom);
        Input->BindKey(EKeys::RightBracket, IE_Pressed, this, &APillowStarsPawn::BrightenRoom);
        Input->BindKey(EKeys::Seven, IE_Pressed, this, &APillowStarsPawn::UseRainMode);
        Input->BindKey(EKeys::Eight, IE_Pressed, this, &APillowStarsPawn::UseMoonMode);
        Input->BindKey(EKeys::Nine, IE_Pressed, this, &APillowStarsPawn::RequestSceneScan);
    }
#endif

    if (UEnhancedInputComponent* XRInput = Cast<UEnhancedInputComponent>(Input))
    {
        LeftSelect = LoadBedsideAction(TEXT("IA_LeftSelect"));
        RightSelect = LoadBedsideAction(TEXT("IA_RightSelect"));
        LeftSqueeze = LoadBedsideAction(TEXT("IA_LeftSqueeze"));
        RightSqueeze = LoadBedsideAction(TEXT("IA_RightSqueeze"));
        LeftPanelStick = LoadBedsideAction(TEXT("IA_LeftPanelStick"));
        RightPanelStick = LoadBedsideAction(TEXT("IA_RightPanelStick"));
        for (const UInputAction* Action : {LeftSelect.Get(), RightSelect.Get(), LeftSqueeze.Get(), RightSqueeze.Get(),
            LeftPanelStick.Get(), RightPanelStick.Get()})
        {
            if (Action)
            {
                XRInput->BindActionValue(Action);
            }
        }
        if (const UInputAction* ShowPanel = LoadBedsideAction(TEXT("IA_Panel")))
        {
            XRInput->BindAction(ShowPanel, ETriggerEvent::Started, this, &APillowStarsPawn::BeginPanelShortcut);
            XRInput->BindAction(ShowPanel, ETriggerEvent::Completed, this, &APillowStarsPawn::ReleasePanelShortcut);
            XRInput->BindAction(ShowPanel, ETriggerEvent::Canceled, this, &APillowStarsPawn::CancelPanelShortcut);
        }
        if (const UInputAction* Stars = LoadBedsideAction(TEXT("IA_Stars")))
        {
            XRInput->BindAction(Stars, ETriggerEvent::Started, this, &APillowStarsPawn::ToggleStars);
        }
    }
}

UStaticMeshComponent* APillowStarsPawn::AddPart(USceneComponent* Parent, UStaticMesh* Mesh,
    const FVector& Position, const FVector& Size, const FRotator& Rotation, UMaterialInterface* Material)
{
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
    Part->SetupAttachment(Parent);
    Part->SetRelativeLocationAndRotation(Position, Rotation);
    Part->SetRelativeScale3D(Size / 100.0);
    Part->SetStaticMesh(Mesh);
    Part->SetMaterial(0, Material);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCastShadow(false);
    Part->RegisterComponent();
    return Part;
}

UMaterialInstanceDynamic* APillowStarsPawn::MakeTint(const FLinearColor& Color)
{
    UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(TintMaterial, this);
    if (Material)
    {
        Material->SetVectorParameterValue(TEXT("Tint"), Color);
    }
    return Material;
}

void APillowStarsPawn::BuildSky()
{
    PreviewShade = MakeTint(Tint(TEXT("151515")));
    UMaterialInterface* Dimmer = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Dimmer.M_Dimmer"));
    TranslucentShade = UMaterialInstanceDynamic::Create(Dimmer, this);
    const double ShadeDiameter = 2.0 * (UPillowStarsSky::OuterRadius + 1800.0 * UPillowStarsSky::DistanceScale);
    RoomShade = AddPart(GetRootComponent(), Sphere, FVector::ZeroVector, FVector(ShadeDiameter),
        FRotator::ZeroRotator, PreviewShade);
    RoomShade->SetTranslucentSortPriority(-1);
    Sky->Build();
    Sky->SetExposureScale(bOS6Preview ? 1.8f : 1.0f);
    Sky->SetSessionFade(1.0f);
}

void APillowStarsPawn::PositionControls()
{
    PanelViewFrame = UprightPanelView(View->GetComponentLocation(), View->GetComponentQuat());
    Controls->SetWorldLocationAndRotation(
        PanelViewFrame.TransformPosition(FVector(ControlDistance, 0, -16)), PanelViewFrame.GetRotation());
}

void APillowStarsPawn::FollowPanelView(const FVector& Viewer, const FQuat& Orientation, float DeltaSeconds)
{
    const FTransform Target = UprightPanelView(Viewer, Orientation);
    if (bDragging)
    {
        // The grab owns the world pose. Use the latest view as the reference when the hand lets go.
        PanelViewFrame = Target;
        return;
    }
    if (bPanelPressActive || (!Panel->IsVisible() && !bPanelMoved) || PanelViewFrame.Equals(Target, 1.0e-5))
    {
        return;
    }

    const float Blend = 1.0f - FMath::Exp(-PanelFollowSpeed * FMath::Min(DeltaSeconds, 0.1f));
    const FRotator From = PanelViewFrame.Rotator();
    const FRotator To = Target.Rotator();
    const double Yaw = From.Yaw + FMath::FindDeltaAngleDegrees(From.Yaw, To.Yaw) * Blend;
    const FRotator Rotation(FMath::Lerp(From.Pitch, To.Pitch, Blend), Yaw, 0.0);
    const FTransform Followed(Rotation, FMath::Lerp(PanelViewFrame.GetLocation(), Viewer, Blend));
    const FTransform Offset = Controls->GetComponentTransform().GetRelativeTransform(PanelViewFrame);
    const FTransform Placement = Offset * Followed;
    Controls->SetWorldLocationAndRotation(Placement.GetLocation(), Placement.GetRotation());
    PanelViewFrame = Followed;
}

void APillowStarsPawn::SynchronizeMode()
{
    const bool bNativePassthrough = PassthroughLayer != nullptr;
    const bool bAlphaPassthrough = bDeviceXR && bCanPassthrough && !bNativePassthrough;
    // The OS 6 simulator composites its room under this dimmer, behind the virtual sky and panel.
    const bool bUseRoomDimmer = bAlphaPassthrough || (bNativePassthrough && bOS6Preview);
    RoomShade->SetMaterial(0, bUseRoomDimmer && TranslucentShade ? TranslucentShade : PreviewShade);
    Sky->SetSkyVisibility(IsStarMode(), bConstellations);
    Atmosphere->Show(Scene == EPillowScene::Rain, Scene == EPillowScene::Moon);
    ApplyEnvironmentBrightness();
    Panel->RequestRenderUpdate();
#if PLATFORM_ANDROID
    if (bDeviceXR)
    {
        // A reconstruction layer already supplies the background. Alpha blend is the fallback for runtimes that supply it themselves.
        UOpenXRBlueprintFunctionLibrary::SetEnvironmentBlendMode(
            bAlphaPassthrough ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND : XR_ENVIRONMENT_BLEND_MODE_OPAQUE);
    }
#endif
}

void APillowStarsPawn::ApplyEnvironmentBrightness()
{
    Companion->SetRoomBrightness(Brightness);
    const bool bUseTranslucentShade = TranslucentShade && RoomShade->GetMaterial(0) == TranslucentShade;
    RoomShade->SetVisibility((!PassthroughLayer || bOS6Preview) && (!bUseTranslucentShade || Brightness < 1.0f));
    const bool bCool = Scene == EPillowScene::Rain || Scene == EPillowScene::Moon;
    const float Preview = FMath::Lerp(0.0025f, 0.014f, Brightness);
    PreviewShade->SetVectorParameterValue(TintParameter, FLinearColor(Preview * (bCool ? 0.82f : 1.0f),
        Preview, Preview * (bCool ? 1.14f : 1.0f)));
    if (bUseTranslucentShade)
    {
        TranslucentShade->SetScalarParameterValue(TEXT("Shade"), 1.0f - Brightness);
    }
#if PLATFORM_ANDROID
    if (PassthroughLayer && !bOS6Preview)
    {
        PassthroughLayer->SetRoomTransmission(Brightness);
    }
#endif
}

void APillowStarsPawn::SetSliderValue(EPillowControl Control, float Value)
{
    const float Rounded = FMath::RoundToFloat(Value * 100.0f) / 100.0f;
    if (Control == EPillowControl::BrightnessSlider && Brightness != Rounded)
    {
        Brightness = Rounded;
        ApplyEnvironmentBrightness();
        Panel->RequestRenderUpdate();
        if (bOS6Preview)
        {
            UE_LOG(LogPillowPanel, Display, TEXT("OS 6 room transmission %.0f%%"), Brightness * 100.0f);
        }
    }
    else if (Control == EPillowControl::VolumeSlider && Volume != Rounded)
    {
        SetVolume(Rounded);
    }
}

void APillowStarsPawn::DarkenRoom()
{
    SetSliderValue(EPillowControl::BrightnessSlider, FMath::Max(0.0f, Brightness - 0.1f));
}

void APillowStarsPawn::BrightenRoom()
{
    SetSliderValue(EPillowControl::BrightnessSlider, FMath::Min(1.0f, Brightness + 0.1f));
}

void APillowStarsPawn::UseRainMode()
{
    SelectScene(EPillowScene::Rain);
}

void APillowStarsPawn::UseMoonMode()
{
    SelectScene(EPillowScene::Moon);
}

void APillowStarsPawn::StartTrack(UAudioComponent* Track, bool bEnabled)
{
    if (bEnabled && Track->Sound)
    {
        Track->SetVolumeMultiplier(Volume);
        if (Track->IsPlaying())
        {
            Track->AdjustVolume(0.45f, 1.0f, EAudioFaderCurve::SCurve);
        }
        else
        {
            Track->FadeIn(1.4f, 1.0f, 0.0f, EAudioFaderCurve::SCurve);
        }
    }
    else if (Track->IsPlaying())
    {
        Track->FadeOut(0.85f, 0.0f, EAudioFaderCurve::SCurve);
    }
}

void APillowStarsPawn::LeaveGoodnight()
{
    if (!bEnding)
    {
        return;
    }

    bEnding = false;
    FadeDeadline = 0.0;
    Goodnight->SetHintVisible(false);
    ClearCompanion();
    Sky->SetSessionFade(1.0f);
    Atmosphere->SetSessionFade(1.0f);
    Companion->SetSessionFade(1.0f);
}

void APillowStarsPawn::UseNightMode()
{
    SelectScene(EPillowScene::Night);
}

void APillowStarsPawn::ToggleStars()
{
    SelectScene(IsStarMode() ? EPillowScene::Night : EPillowScene::Stars);
}

void APillowStarsPawn::SelectScene(EPillowScene NewScene)
{
    LeaveGoodnight();
    Scene = NewScene;
    if (bOS6Preview && Scene == EPillowScene::Moon)
    {
        Atmosphere->PositionMoon(View->GetComponentLocation(), View->GetComponentRotation());
    }
    SynchronizeMode();
}

void APillowStarsPawn::ToggleConstellations()
{
    LeaveGoodnight();
    bConstellations = !IsStarMode() || !bConstellations;
    SelectScene(EPillowScene::Stars);
}

void APillowStarsPawn::PlayMeteorShower()
{
    SelectScene(EPillowScene::Stars);
    Sky->StartShower();
}

void APillowStarsPawn::ToggleNoise()
{
    LeaveGoodnight();
    bNoise = !bNoise;
    StartTrack(Noise, bNoise);
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ToggleRain()
{
    LeaveGoodnight();
    bRain = !bRain;
    StartTrack(Rain, bRain);
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ToggleCompanion()
{
    LeaveGoodnight();
    if (bCompanion || bAwaitingScannedBed)
    {
        BedsidePlaneZ.Reset();
        bAwaitingScannedBed = false;
        ClearCompanion();
        StartTrack(Purr, false);
        return;
    }

    if (bDeviceXR && bBedsideViewValid && !ConfirmedBedsideSeat.IsSet() && !IsPlacingCompanion()
        && (bSimulatorRoom || SceneScan->IsSupported()))
    {
        if (TryPlaceSimulatorCompanion() || TryPlaceScannedCompanion())
        {
            return;
        }
        SceneScan->RequestBeds();
        bAwaitingScannedBed = SceneScan->IsBusy();
        if (bAwaitingScannedBed)
        {
            return;
        }
    }

    PlaceCompanionOrOpenBedside();
}

void APillowStarsPawn::RequestSceneScan()
{
    if (!bDeviceXR || !bBedsideViewValid || !SceneScan->IsSupported() || SceneScan->IsBusy())
    {
        return;
    }
    LeaveGoodnight();
    SceneScan->RequestCapture();
    bAwaitingScannedBed = false;
    if (SceneScan->IsBusy())
    {
        BedsidePlaneZ.Reset();
    }
    UpdateSceneScan();
}

void APillowStarsPawn::UpdateSceneScan()
{
    if (!bDeviceXR && !bOS6Preview)
    {
        return;
    }
    const EPillowStarsSceneScanStatus Status = SceneScan->GetStatus();
    if (!PresentedSceneScanStatus.IsSet() || PresentedSceneScanStatus.GetValue() != Status)
    {
        PresentedSceneScanStatus = Status;
        Panel->RequestRenderUpdate();
    }
    if (bAwaitingDoorSummon && bBedsideViewValid && !SceneScan->IsBusy())
    {
        bAwaitingDoorSummon = false;
        if (!bCompanion && !bEnding && !TryStartDoorArrival() && !TryPlaceScannedCompanion())
        {
            PlaceCompanionOrOpenBedside();
        }
        Panel->RequestRenderUpdate();
    }
    if (bAwaitingScannedBed && bBedsideViewValid && !SceneScan->IsBusy())
    {
        bAwaitingScannedBed = false;
        if (!TryPlaceScannedCompanion() && !bCompanion && !bEnding)
        {
            PlaceCompanionOrOpenBedside();
        }
    }
}

bool APillowStarsPawn::TryPlaceScannedCompanion()
{
    if (!bBedsideViewValid || bEnding)
    {
        return false;
    }

    FVector Seat;
    FVector Facing;
    FPillowStarsBedOccluder Bed;
    if (!TryResolveScannedSeat(Seat, Facing, Bed))
    {
        return false;
    }
    ConfirmedBedsideSeat.Reset();
    PlaceCompanion(Seat, Facing, &Bed);
    UE_LOG(LogPillowPanel, Display, TEXT("Companion placed using the bed bounds from the saved room."));
    return true;
}

bool APillowStarsPawn::TryResolveScannedSeat(FVector& Seat, FVector& Facing, FPillowStarsBedOccluder& OutBed) const
{
    const FVector Eye = View->GetComponentLocation();
    const double WorldToMeters = GetWorldSettings()->WorldToMeters;
    const auto HasClearance = [this, &Eye](const FVector& Seat, const FVector& Facing)
    {
        return Companion->HasPlacementClearance(Seat, Facing, Eye);
    };
    const FPillowStarsBedOccluder* Selected = nullptr;
    double BestDistanceSquared = TNumericLimits<double>::Max();
    for (const FPillowStarsBedOccluder& Bed : SceneScan->GetBeds())
    {
        FVector CandidateSeat;
        FVector CandidateFacing;
        if (PillowStarsScannedBedPlacement::TryResolveSeat(Bed, Eye, WorldToMeters, CandidateSeat, CandidateFacing, HasClearance))
        {
            const double DistanceSquared = FVector::DistSquared(Eye, CandidateSeat);
            if (DistanceSquared < BestDistanceSquared)
            {
                Selected = &Bed;
                BestDistanceSquared = DistanceSquared;
                Seat = CandidateSeat;
                Facing = CandidateFacing;
            }
        }
    }
    if (!Selected)
    {
        return false;
    }

    OutBed = *Selected;
    return true;
}

void APillowStarsPawn::PlaceCompanionOrOpenBedside()
{
    if (ConfirmedBedsideSeat.IsSet())
    {
        PlaceConfirmedBedsideSeat();
    }
    else if (bDeviceXR)
    {
        if (TryPlaceSimulatorCompanion())
        {
            return;
        }
        if (!Panel->IsVisible())
        {
            TogglePanel();
        }
        if (!IsPlacingCompanion())
        {
            ToggleBedsidePlacement();
        }
    }
    else
    {
        const FVector Eye = View->GetComponentLocation();
        const FRotator Heading(0.0, View->GetComponentRotation().Yaw, 0.0);
        const FVector Seat = Eye + Heading.RotateVector(FVector(170.0, 56.0, -68.0));
        PlaceCompanion(Seat, Eye - Seat);
    }
}

bool APillowStarsPawn::TryPlaceSimulatorCompanion()
{
    FVector Seat;
    FVector Facing;
    FPillowStarsBedOccluder Bed;
    FPillowStarsBedOccluder Mattress;
    FPillowStarsBedOccluder Pillow;
    if (!TryGetSimulatorBedSeat(Seat, Facing, &Bed, &Mattress, &Pillow) || !Mattress.IsValid())
    {
        return false;
    }
    PlaceCompanion(Seat, Facing, &Bed, &Mattress, &Pillow);
    UE_LOG(LogPillowPanel, Display, TEXT("Companion placed at the calibrated simulator bedroom fixture."));
    return true;
}

void APillowStarsPawn::PlaceConfirmedBedsideSeat()
{
    const FPillowStarsBedOccluder Mattress = CurrentMattress;
    const FPillowStarsBedOccluder Bed = CurrentBedOccluder;
    const FPillowStarsBedOccluder Pillow = CurrentPillow;
    const FVector FootDirection = CurrentLyingPose.IsSet() ? CurrentLyingPose->GetUnitAxis(EAxis::X) : PreferredFootDirection;
    PlaceCompanion(ConfirmedBedsideSeat.GetValue(), ConfirmedBedsideFacing,
        Bed.IsValid() ? &Bed : nullptr, Mattress.IsValid() ? &Mattress : nullptr, Pillow.IsValid() ? &Pillow : nullptr);
    if (Mattress.IsValid())
    {
        PreferredFootDirection = FootDirection;
    }
}

void APillowStarsPawn::ToggleBedsidePlacement()
{
    if (Companion->IsEntering())
    {
        return;
    }
    CompanionDialogue->Dismiss();
    bAwaitingScannedBed = false;
    if (IsPlacingCompanion())
    {
        CancelBedsidePlacement();
    }
    else if (bBedsideViewValid)
    {
        BeginBedsidePlacement(EPillowCompanionPose::Seated);
    }
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ToggleBedMeasurement()
{
    if (IsMeasuringBed())
    {
        CancelBedsidePlacement();
        Panel->RequestRenderUpdate();
    }
    else if (bDeviceXR && !bSimulatorRoom && bBedsideViewValid && !Companion->IsEntering())
    {
        CompanionDialogue->Dismiss();
        bAwaitingDoorSummon = false;
        bAwaitingScannedBed = false;
        BeginBedsidePlacement(EPillowCompanionPose::Seated);
        bMeasuringBed = true;
    }
}

void APillowStarsPawn::CancelBedsidePlacement()
{
    BedsidePlaneZ.Reset();
    bMeasuringBed = false;
    BedMeasurementCorners.Reset();
    SetBedsideTargetReady(false);
}

void APillowStarsPawn::ConfirmBedMeasurement(const FVector& Point, const FPillowStarsBedOccluder& Surface)
{
    if (BedMeasurementCorners.Num() < 2)
    {
        BedMeasurementCorners.Add(Point);
        SetBedsideTargetReady(false);
        Panel->RequestRenderUpdate();
        return;
    }
    if (!Surface.IsValid())
    {
        return;
    }

    const FVector NearEdge = (BedMeasurementCorners[0] + BedMeasurementCorners[1]) * 0.5;
    const FVector Outward = (NearEdge - Surface.Center).GetSafeNormal2D();
    const FVector Feet = (BedMeasurementCorners[0] - BedMeasurementCorners[1]).GetSafeNormal2D();
    const double WorldToMeters = GetWorldSettings()->WorldToMeters;
    const FVector Seat = NearEdge - Outward * (0.10 * WorldToMeters);
    CancelBedsidePlacement();
    if (bCompanion && Companion->HasPlacementClearance(Seat, Outward, View->GetComponentLocation(), false))
    {
        PlaceCompanion(Seat, Outward, &Surface, &Surface);
    }
    else
    {
        if (bCompanion)
        {
            ClearCompanion();
            StartTrack(Purr, false);
        }
        SetCompanionPlacement(Seat, Outward, &Surface, &Surface, nullptr);
    }
    bBedSurfaceMeasured = true;
    PreferredFootDirection = Feet;
    Panel->RequestRenderUpdate();
    UE_LOG(LogPillowPanel, Display, TEXT("Measured mattress surface %.2f x %.2f m from three room points."),
        Surface.HalfExtents.X * 2.0 / WorldToMeters, Surface.HalfExtents.Y * 2.0 / WorldToMeters);
}

void APillowStarsPawn::BeginBedsidePlacement(EPillowCompanionPose Pose)
{
    LeaveGoodnight();
    SetPanelPage(EPillowPanelPage::Companion);
    CancelBedsidePlacement();
    PlacementPose = Pose;
    BedsideStartEyeZ = View->GetComponentLocation().Z;
    FVector SimulatorSeat;
    FVector SimulatorFacing;
    if (!CurrentMattress.IsValid() && TryGetSimulatorBedSeat(SimulatorSeat, SimulatorFacing, &CurrentBedOccluder,
        &CurrentMattress, &CurrentPillow)
        && CurrentMattress.IsValid())
    {
        PreferredFootDirection = FVector::CrossProduct(FVector::UpVector, CurrentMattress.Outward);
        bUsingXRBedSeat = true;
    }
    const double MattressHeight = CurrentMattress.IsValid()
        ? CurrentMattress.Center.Z + CurrentMattress.HalfExtents.Z : CurrentSeatedPose.GetLocation().Z;
    BedsidePlaneZ = CurrentMattress.IsValid() || Pose != EPillowCompanionPose::Seated ? MattressHeight
        : (ConfirmedBedsideSeat.IsSet() ? ConfirmedBedsideSeat->Z : BedsideStartEyeZ - 68.0);
    if (!ConfirmedBedsideSeat && !bCompanion)
    {
        CaptureBedsideTrackingReference();
    }
    UE_LOG(LogPillowPanel, Display, TEXT("Companion placement awaits a room position (pose %d)."), static_cast<int32>(Pose));
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ToggleCompanionPose()
{
    if (IsPlacingLyingPose())
    {
        BedsidePlaneZ.Reset();
        Panel->RequestRenderUpdate();
        return;
    }
    RequestCompanionPose(IsCompanionLying() ? EPillowCompanionPose::Seated : EPillowCompanionPose::Supine);
}

void APillowStarsPawn::RequestCompanionPose(EPillowCompanionPose Pose)
{
    if (!bCompanion || !bBedsideViewValid || bEnding || Companion->IsEntering() || Companion->IsStanding()
        || Pose == Companion->GetCompanionPose()
        || !Companion->SupportsPose(Pose))
    {
        return;
    }
    if (Pose == EPillowCompanionPose::Seated)
    {
        ApplyCompanionPose(CurrentSeatedPose, Pose);
        return;
    }
    if (IsPlacingLyingPose())
    {
        PlacementPose = Pose;
        return;
    }

    const FVector Eye = View->GetComponentLocation();
    if (CurrentMattress.IsValid())
    {
        const double WorldToMeters = GetWorldSettings()->WorldToMeters;
        const FBox& Bounds = Companion->GetLyingBounds();
        if (!CurrentLyingPose.IsSet() || !PillowStarsBedPosePlacement::ContainsLyingPose(CurrentMattress, Bounds,
            CurrentLyingPose.GetValue(), WorldToMeters))
        {
            CurrentLyingPose.Reset();
            FVector Position;
            FVector Facing;
            if (!PillowStarsBedPosePlacement::TryResolveLying(CurrentMattress, Eye, WorldToMeters, Bounds,
                Position, Facing, PreferredFootDirection))
            {
                bBedTooSmallForLying = true;
                Panel->RequestRenderUpdate();
                return;
            }
            CurrentLyingPose.Emplace(Facing.Rotation(), Position);
            PreferredFootDirection = Facing;
        }
        // A fitted sleeping pose stays at the mattress anchor as the viewer moves.
        ApplyCompanionPose(CurrentLyingPose.GetValue(), Pose);
        return;
    }
    if (CurrentLyingPose.IsSet())
    {
        ApplyCompanionPose(CurrentLyingPose.GetValue(), Pose);
        return;
    }
    if (IsCompanionLying())
    {
        return;
    }

    bAwaitingScannedBed = false;
    if (!Panel->IsVisible())
    {
        TogglePanel();
    }
    BeginBedsidePlacement(Pose);
}

void APillowStarsPawn::AdjustBedsideHeight(double Delta)
{
    if (IsMeasuringBed() ? BedMeasurementCorners.IsEmpty() : IsPlacingCompanion() && !CurrentMattress.IsValid())
    {
        BedsidePlaneZ = FMath::Clamp(BedsidePlaneZ.GetValue() + Delta, BedsideStartEyeZ - 125.0, BedsideStartEyeZ + 30.0);
    }
}

bool APillowStarsPawn::TryGetSimulatorBedSeat(FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed,
    FPillowStarsBedOccluder* OutMattress, FPillowStarsBedOccluder* OutPillow) const
{
#if PLATFORM_ANDROID
    if (bOS6Preview && bDeviceXR && GEngine->XRSystem.IsValid())
    {
        if (IOpenXRHMD* Hmd = GEngine->XRSystem->GetIOpenXRHMD())
        {
            return PillowStarsOS6Reality::TryGetSimulatorBedSeat(*Hmd, GEngine->XRSystem->GetTrackingToWorldTransform(),
                GetWorldSettings()->WorldToMeters, OutSeat, OutFacing, OutBed, OutMattress, OutPillow);
        }
    }
#endif
    return false;
}

void APillowStarsPawn::PlaceCompanion(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder* Bed,
    const FPillowStarsBedOccluder* Mattress, const FPillowStarsBedOccluder* Pillow)
{
    SetCompanionPlacement(Seat, Facing, Bed, Mattress, Pillow);
    if (Companion->IsStanding())
    {
        Companion->SetPillowOccluder(CurrentPillow);
        Companion->BeginArrivalSit(CurrentSeatedPose, CurrentBedOccluder);
        BedsidePlaneZ.Reset();
        Panel->RequestRenderUpdate();
        return;
    }
    ApplyCompanionPose(CurrentSeatedPose, EPillowCompanionPose::Seated, true);
}

void APillowStarsPawn::SetCompanionPlacement(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder* Bed,
    const FPillowStarsBedOccluder* Mattress, const FPillowStarsBedOccluder* Pillow)
{
    bBedSurfaceMeasured = bBedSurfaceMeasured && Mattress
        && Mattress->Center.Equals(CurrentMattress.Center) && Mattress->HalfExtents.Equals(CurrentMattress.HalfExtents)
        && Mattress->Outward.Equals(CurrentMattress.Outward);
    const FVector MeasuredFeet = PreferredFootDirection;
    bUsingXRBedSeat = Bed != nullptr || Mattress != nullptr;
    if (bUsingXRBedSeat)
    {
        ConfirmedBedsideSeat = Seat;
        ConfirmedBedsideFacing = Facing;
    }
    CaptureBedsideTrackingReference();
    CurrentBedOccluder = Bed ? *Bed : FPillowStarsBedOccluder{};
    CurrentMattress = Mattress ? *Mattress : CurrentBedOccluder;
    CurrentPillow = Pillow ? *Pillow : FPillowStarsBedOccluder{};
    PreferredFootDirection = Mattress ? FVector::CrossProduct(FVector::UpVector, Mattress->Outward) : FVector::ZeroVector;
    if (bBedSurfaceMeasured)
    {
        PreferredFootDirection = MeasuredFeet;
    }
    CurrentSeatedPose = FTransform(Facing.GetSafeNormal2D().Rotation(), Seat);
    CurrentLyingPose.Reset();
    bBedTooSmallForLying = false;
}

void APillowStarsPawn::ApplyCompanionPose(const FTransform& Placement, EPillowCompanionPose Pose, bool bImmediatePlacement)
{
    HandInputs[0].CompanionContact = {};
    HandInputs[1].CompanionContact = {};
    CancelBedsidePlacement();
    bCompanion = true;
    if (bImmediatePlacement)
    {
        Companion->Place(Placement.GetLocation(), Placement.GetUnitAxis(EAxis::X));
        Companion->SetBedOccluder(CurrentBedOccluder);
        Companion->SetAutonomous(true);
        DeferCompanionRest();
    }
    else
    {
        Companion->TransitionTo(Placement, Pose, CurrentBedOccluder);
    }
    Companion->SetPillowOccluder(CurrentPillow);
    Purr->SetWorldLocation(Placement.GetLocation());
    StartTrack(Purr, true);
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ClearCompanion()
{
    CancelDoorArrival();
    CompanionDialogue->Dismiss();
    HandInputs[0].CompanionContact = {};
    HandInputs[1].CompanionContact = {};
    bCompanion = false;
    bUsingXRBedSeat = false;
    if (!ConfirmedBedsideSeat.IsSet())
    {
        bBedSurfaceMeasured = false;
        BedsideTrackingReference = {};
        BedsideReferenceRefreshAt = 0.0;
        CurrentBedOccluder = {};
        CurrentMattress = {};
        CurrentPillow = {};
        PreferredFootDirection = FVector::ZeroVector;
    }
    CurrentLyingPose.Reset();
    bBedTooSmallForLying = false;
    Companion->Clear();
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::RequestBedsideReferenceRefresh()
{
    // OpenXR can deliver the reference-change event ahead of the first pose in the new space.
    BedsideReferenceRefreshAt = FPlatformTime::Seconds() + 0.2;
    CancelPanelPointer();
}

void APillowStarsPawn::CaptureBedsideTrackingReference()
{
#if PLATFORM_ANDROID
    IOpenXRHMD* Hmd = GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr;
    if (!Hmd || !Hmd->IsRunning())
    {
        return;
    }
    BedsideTrackingReference = GetPlacementTrackingReference(*Hmd);
    if (bSimulatorRoom && BedsideTrackingReference.IsValid())
    {
        ResolveSimulatorLocalFrame(*Hmd, GetWorldSettings()->WorldToMeters, BedsideTrackingReference);
    }
    BedsideReferenceRefreshAt = 0.0;
#endif
}

#if PLATFORM_ANDROID
bool APillowStarsPawn::RefreshBedsideTrackingReference(IOpenXRHMD& Hmd, double Now)
{
    using namespace PillowStarsBedsidePlacement;
    FTrackingReference Current = GetPlacementTrackingReference(Hmd);
    if (!Current.IsValid())
    {
        return false;
    }
    const bool bChanged = HasTrackingReferenceChanged(BedsideTrackingReference, Current);
    const bool bRefreshRequested = BedsideReferenceRefreshAt > 0.0;
    if (!bChanged && bRefreshRequested && Now < BedsideReferenceRefreshAt)
    {
        return false;
    }
    if (!bChanged && !bRefreshRequested && BedsideTrackingReference.IsValid()
        && (!bSimulatorRoom || BedsideTrackingReference.SimulatorLocalToWorld))
    {
        return true;
    }

    if (bSimulatorRoom)
    {
        ResolveSimulatorLocalFrame(Hmd, GetWorldSettings()->WorldToMeters, Current);
        if (BedsideTrackingReference.SimulatorLocalToWorld && !Current.SimulatorLocalToWorld)
        {
            return false;
        }
    }
    const TOptional<FTransform> Delta = ResolveTrackingRebase(BedsideTrackingReference, Current);
    if (Delta && !Delta->Equals(FTransform::Identity, UE_KINDA_SMALL_NUMBER))
    {
        RebaseBedsidePlacement(*Delta);
        UE_LOG(LogPillowPanel, Display, TEXT("Rebased companion anchors after an XR reference change."));
    }
    else if (!Delta && bChanged && DoorArrival.bWalking)
    {
        // No shared frame for a new room scan. Stop at the last placed position instead of walking a stale route.
        const FTransform LastFloorPose = DoorArrival.FloorPose;
        Companion->FinishEntranceStanding();
        CancelDoorArrival();
        DoorArrival.FloorPose = LastFloorPose;
        UE_LOG(LogPillowPanel, Display, TEXT("Held companion at the last pose after an unresolved XR reference change."));
    }
    if (!Delta && bChanged && (IsMeasuringBed() || bBedSurfaceMeasured))
    {
        CancelBedsidePlacement();
        if (bBedSurfaceMeasured)
        {
            ConfirmedBedsideSeat.Reset();
            ClearCompanion();
            StartTrack(Purr, false);
        }
        Panel->RequestRenderUpdate();
    }
    BedsideTrackingReference = MoveTemp(Current);
    BedsideReferenceRefreshAt = 0.0;
    return true;
}
#endif

void APillowStarsPawn::RebaseBedsidePlacement(const FTransform& Delta)
{
    CancelPanelPointer();
    HandInputs[0].CompanionContact = {};
    HandInputs[1].CompanionContact = {};
    if (ConfirmedBedsideSeat)
    {
        *ConfirmedBedsideSeat = Delta.TransformPosition(*ConfirmedBedsideSeat);
        ConfirmedBedsideFacing = Delta.TransformVectorNoScale(ConfirmedBedsideFacing).GetSafeNormal2D();
    }
    CurrentSeatedPose *= Delta;
    if (CurrentLyingPose)
    {
        *CurrentLyingPose *= Delta;
    }
    CurrentBedOccluder.Rebase(Delta);
    CurrentMattress.Rebase(Delta);
    CurrentPillow.Rebase(Delta);
    PreferredFootDirection = Delta.TransformVectorNoScale(PreferredFootDirection);
    for (FVector& Corner : BedMeasurementCorners)
    {
        Corner = Delta.TransformPosition(Corner);
    }
    if (BedsidePlaneZ)
    {
        *BedsidePlaneZ = Delta.TransformPosition(FVector(0.0, 0.0, *BedsidePlaneZ)).Z;
        BedsideStartEyeZ = Delta.TransformPosition(FVector(0.0, 0.0, BedsideStartEyeZ)).Z;
    }

    if (DoorArrival.Door || Companion->IsStanding())
    {
        DoorArrival.FloorPose *= Delta;
        const double Yaw = Delta.Rotator().Yaw;
        DoorArrival.Turn.StartYaw = FRotator::NormalizeAxis(DoorArrival.Turn.StartYaw + Yaw);
    }
    if (DoorArrival.Door)
    {
        DoorArrival.Path.Rebase(Delta);
        const double Scale = Delta.GetScale3D().X;
        DoorArrival.Travel *= Scale;
        DoorArrival.WalkStartTravel *= Scale;
        DoorArrival.Speed *= Scale;
        FPillowStarsDoorway& Door = *DoorArrival.Door;
        Door.Threshold = Delta.TransformPosition(Door.Threshold);
        Door.Inward = Delta.TransformVectorNoScale(Door.Inward).GetSafeNormal2D();
        Door.Width *= Scale;
        Door.Height *= Scale;
        if (Door.RoomApproach)
        {
            *Door.RoomApproach = Delta.TransformPosition(*Door.RoomApproach);
        }
        EntranceDoor->SetWorldTransform(EntranceDoor->GetComponentTransform() * Delta);
    }
    if (DoorArrival.Seat)
    {
        *DoorArrival.Seat *= Delta;
    }
    Companion->RebaseWorldAnchors(Delta);
    Purr->SetWorldLocation(Delta.TransformPosition(Purr->GetComponentLocation()));
}

void APillowStarsPawn::ToggleRecording(EPillowControl Control)
{
    LeaveGoodnight();
    const EPillowControl PreviousRecording = ActiveRecording;
    ActiveRecording = ActiveRecording == Control ? EPillowControl::None : Control;
    CancelRecordingLoad();

    for (int32 Index = 0; Index < Recordings.Num(); ++Index)
    {
        UAudioComponent* Recording = Recordings[Index];
        const FRecording& Ambience = AmbienceRecordings[Index];
        if (Ambience.Control == PreviousRecording)
        {
            StartTrack(Recording, false);
            ReleaseStoppedRecording(Recording, Index);
        }
        if (Ambience.Control == ActiveRecording)
        {
            if (Recording->Sound)
            {
                StartTrack(Recording, true);
                continue;
            }

            const FSoftObjectPath Path(SoundAssetPath(Ambience.Asset));
            PendingRecordingLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
                FStreamableDelegate::CreateUObject(this, &APillowStarsPawn::FinishLoadingRecording, Index, Path));
            if (!PendingRecordingLoad)
            {
                FinishLoadingRecording(Index, Path);
            }
        }
    }
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::CancelRecordingLoad()
{
    if (PendingRecordingLoad)
    {
        PendingRecordingLoad->CancelHandle();
        PendingRecordingLoad.Reset();
    }
}

void APillowStarsPawn::FinishLoadingRecording(int32 Index, FSoftObjectPath Path)
{
    if (bEnding || AmbienceRecordings[Index].Control != ActiveRecording)
    {
        return;
    }

    if (USoundWave* Sound = Cast<USoundWave>(Path.ResolveObject()))
    {
        UAudioComponent* Recording = Recordings[Index];
        Recording->SetSound(Sound);
        StartTrack(Recording, true);
    }
    else
    {
        ActiveRecording = EPillowControl::None;
        Panel->RequestRenderUpdate();
        UE_LOG(LogPillowPanel, Warning, TEXT("Could not load ambience %s."), *Path.ToString());
    }
    PendingRecordingLoad.Reset();
}

void APillowStarsPawn::ReleaseStoppedRecording(UAudioComponent* Recording, int32 Index)
{
    if (AmbienceRecordings[Index].Control != ActiveRecording && Recording->Sound && !Recording->IsPlaying())
    {
        Recording->SetSound(nullptr);
    }
}

void APillowStarsPawn::CycleTimer()
{
    LeaveGoodnight();
    TimerMinutes = TimerMinutes == 0 ? 15 : (TimerMinutes == 15 ? 30 : 0);
    TimerDeadline = TimerMinutes > 0 ? FPlatformTime::Seconds() + TimerMinutes * 60.0 : 0.0;
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::Recenter()
{
    CancelPanelPointer();
    bPanelMoved = false;
    PositionControls();
}

void APillowStarsPawn::TogglePanel()
{
    const bool bShow = !Panel->IsVisible();
    if (bShow && !bPanelMoved)
    {
        PositionControls();
    }
    Panel->SetVisibility(bShow);
    if (bShow)
    {
        Panel->RequestRenderUpdate();
    }
    else
    {
        CancelBedsidePlacement();
        CancelPanelPointer();
    }
}

void APillowStarsPawn::BeginPanelShortcut()
{
    PanelShortcutDeadline = FPlatformTime::Seconds() + PanelShortcutHoldSeconds;
}

void APillowStarsPawn::ReleasePanelShortcut()
{
    if (PanelShortcutDeadline <= 0.0)
    {
        return;
    }
#if PLATFORM_ANDROID
    if (!bDeviceXR || (FApp::UseVRFocus() && !FApp::HasVRFocus()))
    {
        CancelPanelShortcut();
        return;
    }
#endif
    const bool bHeld = FPlatformTime::Seconds() >= PanelShortcutDeadline;
    CancelPanelShortcut();
    if (bHeld)
    {
        EndSession();
    }
    else
    {
        TogglePanel();
    }
}

void APillowStarsPawn::CancelPanelShortcut()
{
    PanelShortcutDeadline = 0.0;
}

void APillowStarsPawn::EndSession()
{
    if (bEnding)
    {
        return;
    }

    bEnding = true;
    if (DoorArrival.bWalking)
    {
        ClearCompanion();
    }
    CancelDoorArrival();
    CompanionDialogue->Dismiss();
    bAwaitingScannedBed = false;
    CancelBedsidePlacement();
    ConfirmedBedsideSeat.Reset();
    if (Panel->IsVisible())
    {
        TogglePanel();
    }
    bNoise = false;
    bRain = false;
    ActiveRecording = EPillowControl::None;
    CancelRecordingLoad();
    TimerMinutes = 0;
    TimerDeadline = 0.0;
    FadeDeadline = FPlatformTime::Seconds() + GoodnightFadeSeconds;
    for (UAudioComponent* Track : {Noise.Get(), Rain.Get(), Purr.Get()})
    {
        if (Track->IsPlaying())
        {
            Track->FadeOut(GoodnightFadeSeconds, 0.0f, EAudioFaderCurve::SCurve);
        }
    }
    for (int32 Index = 0; Index < Recordings.Num(); ++Index)
    {
        UAudioComponent* Recording = Recordings[Index];
        if (Recording->IsPlaying())
        {
            Recording->FadeOut(GoodnightFadeSeconds, 0.0f, EAudioFaderCurve::SCurve);
        }
        ReleaseStoppedRecording(Recording, Index);
    }
}

void APillowStarsPawn::SetVolume(float Value)
{
    Volume = FMath::Clamp(Value, 0.0f, 1.0f);
    for (UAudioComponent* Track : {Noise.Get(), Rain.Get(), Purr.Get(), DoorAudio.Get(), FootstepAudio.Get()})
    {
        if (Track)
        {
            Track->SetVolumeMultiplier(Volume);
        }
    }
    for (UAudioComponent* Recording : Recordings)
    {
        Recording->SetVolumeMultiplier(Volume);
    }
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::IncreaseVolume()
{
    SetVolume(Volume + 0.05f);
}

void APillowStarsPawn::DecreaseVolume()
{
    SetVolume(Volume - 0.05f);
}

void APillowStarsPawn::SelectPressed()
{
    if ((Panel->IsVisible() || bCompanion) && !bDeviceXR && !bMouseDown)
    {
        bMouseDown = true;
        UpdateMousePanel(true, false, 0.0f);
    }
}

void APillowStarsPawn::SelectReleased()
{
    if (bMouseDown)
    {
        bMouseDown = false;
        UpdateMousePanel(false, true, 0.0f);
    }
}

int32 APillowStarsPawn::GetTimerSeconds(double Now) const
{
    return TimerMinutes == 0 ? 0 : FMath::Max(0, FMath::CeilToInt(TimerDeadline - Now));
}

FText APillowStarsPawn::GetTimerLabel() const
{
    if (TimerMinutes == 0)
    {
        return LOCTEXT("TimerOff", "定时");
    }
    const int32 Total = GetTimerSeconds(FPlatformTime::Seconds());
    return FText::Format(LOCTEXT("TimerOn", "{0}:{1}"), Total / 60, FText::FromString(FString::Printf(TEXT("%02d"), Total % 60)));
}

FText APillowStarsPawn::GetVolumeLabel() const
{
    return FText::Format(LOCTEXT("Volume", "音量 {0}%"), FMath::RoundToInt(Volume * 100.0f));
}

FText APillowStarsPawn::GetBrightnessLabel() const
{
    return FText::Format(LOCTEXT("RoomTransmission", "房间透视 {0}%"), FMath::RoundToInt(Brightness * 100.0f));
}

#undef LOCTEXT_NAMESPACE

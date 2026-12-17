#include "PillowStarsGameMode.h"
#include "Misc/Paths.h"

#include "PillowStarsAtmosphere.h"
#include "PillowStarsBedPosePlacement.h"
#include "PillowStarsBedsidePlacement.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionASMR.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsEntranceDoor.h"
#include "PillowStarsGoodnight.h"
#include "PillowStarsBreathGuide.h"
#include "PillowStarsOS6Reality.h"
#include "PillowStarsPanel.h"
#include "PillowStarsPanelPlacement.h"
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
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "Misc/App.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "MotionControllerComponent.h"
#include "OpenXRBlueprintFunctionLibrary.h"
#include "Sound/SoundWave.h"

#if PLATFORM_ANDROID
#include "Android/AndroidPlatformMisc.h"
#include "Engine/Engine.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#include "Misc/CoreDelegates.h"
#include "OpenXRCore.h"
#endif

#define LOCTEXT_NAMESPACE "PillowStars"

DEFINE_LOG_CATEGORY_STATIC(LogPillowPanel, Log, All);

namespace
{
constexpr double GoodnightFadeSeconds = 5.0;
constexpr double PanelShortcutHoldSeconds = 0.85;
constexpr double MiniPanelTimeout = 8.0;
constexpr double HintSeconds = 8.0;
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
    CareAudio = CreateDefaultSubobject<UPillowStarsCompanionASMR>(TEXT("CompanionASMR"));
    CareAudio->SetupAttachment(GetRootComponent());
    CompanionDialogue = CreateDefaultSubobject<UPillowStarsCompanionDialogue>(TEXT("CompanionDialogue"));
    CompanionDialogue->SetupAttachment(GetRootComponent());
    EntranceDoor = CreateDefaultSubobject<UPillowStarsEntranceDoor>(TEXT("EntranceDoor"));
    EntranceDoor->SetupAttachment(GetRootComponent());
    SceneScan = CreateDefaultSubobject<UPillowStarsSceneScan>(TEXT("SceneScan"));
    Goodnight = CreateDefaultSubobject<UPillowStarsGoodnight>(TEXT("GoodnightHint"));
    Goodnight->SetupAttachment(GetRootComponent());
    BreathGuide = CreateDefaultSubobject<UPillowStarsBreathGuide>(TEXT("BreathingLight"));
    BreathGuide->SetupAttachment(GetRootComponent());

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
    BreathGuide->Build();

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
    if (!GIsAutomationTesting && !FApp::IsUnattended())
    {
        CompanionPreferenceFile = FPaths::ProjectSavedDir() / TEXT("PillowStars/Companion.prefs");
        LoadCompanionPreferences();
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
    ReadPanelPreferences();
    RoutineDirectory = FPaths::ProjectSavedDir() / TEXT("PillowStars/Routines");
    LoadRoutines();
    Panel->SetSlateWidget(SNew(SPillowStarsPanel).Session(this));
    Panel->SetTickMode(ETickMode::Disabled);
    InitializeAudio();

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
    TogglePanel();
}

void APillowStarsPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Guest && !GetWorld()->bIsTearingDown) { DismissGuest(); }
    CancelRecordingLoad();
    Super::EndPlay(EndPlayReason);
}

void APillowStarsPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = FPlatformTime::Seconds();
    bool bViewValid = true;
    FVector ViewerPosition = View->GetComponentLocation();
    FVector HeadForward = View->GetForwardVector();
    FVector HeadUp = View->GetUpVector();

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
            HeadForward = TrackingOrientation.GetForwardVector();
            HeadUp = TrackingOrientation.GetUpVector();
        }
    }
    const bool bWasBedsideViewValid = bBedsideViewValid;
    bBedsideViewValid = bViewValid
        && (!(IsPlacingCompanion() || ConfirmedBedsideSeat || bUsingXRBedSeat) || RefreshBedsideTrackingReference(*Hmd, Now));
    if (bBedsideViewValid != bWasBedsideViewValid && Panel->IsVisible())
    {
        RequestPanelRefresh();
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
    AdvanceMiniPanel(Now);
    AdvanceBedtime(Now, bViewValid);
    if (TimerDeadline > 0.0 && Now >= TimerDeadline)
    {
        EndSession();
    }
    if (Panel->IsVisible() && !IsMiniPanel() && !IsTimeHidden() && GetPanelPage() != EPillowPanelPage::CustomTimer)
    {
        const int32 SecondsLeft = GetTimerSeconds(Now);
        if (PresentedTimerSeconds != SecondsLeft)
        {
            PresentedTimerSeconds = SecondsLeft;
            RequestPanelRefresh();
        }
    }
    if (FadeDeadline > 0.0)
    {
        const float Remaining = static_cast<float>(FMath::Clamp((FadeDeadline - Now) / GoodnightFadeSeconds, 0.0, 1.0));
        const float Fade = FMath::SmoothStep(0.0f, 1.0f, Remaining);
        Sky->SetSessionFade(Fade * NightLightGain);
        Atmosphere->SetSessionFade(Fade * NightLightGain * SkyBrightness);
        Companion->SetSessionFade(Fade);
        if (Guest) { Guest->SetSessionFade(Fade); }
        if (Remaining == 0.0f)
        {
            FadeDeadline = 0.0;
            GoodnightHintDeadline = Now + HintSeconds;
            ClearCompanion();
            Scene = EPillowScene::Night;
            SynchronizeMode();
        }
    }
    if (Panel->IsVisible()) { GoodnightHintDeadline = 0.0; }
    const bool bShowHint = bEnding && Now < GoodnightHintDeadline && bViewValid;
    if (bShowHint != Goodnight->IsVisible())
    {
        if (bShowHint)
        {
            const FVector Forward = View->GetForwardVector();
            Goodnight->SetWorldLocationAndRotation(View->GetComponentLocation() + Forward * 145.0, (-Forward).Rotation());
        }
        Goodnight->SetHintVisible(bShowHint);
    }
    if (bShowHint)
    {
        const float Alpha = FMath::SmoothStep(0.0f, 1.5f, static_cast<float>(GoodnightHintDeadline - Now));
        Goodnight->SetTintColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, Alpha));
    }
    if (IsStarMode() && SkyBrightness > 0.0f)
    {
        Sky->Advance(DeltaSeconds, View->GetForwardVector());
    }
    Atmosphere->Advance(DeltaSeconds);
    AdvanceCompanionInteraction(DeltaSeconds, ViewerPosition, bBedsideViewValid, HeadForward, HeadUp);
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
    const bool bFocused = bDeviceXR && bViewValid && (!FApp::UseVRFocus() || FApp::HasVRFocus());
    if (bFocused)
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(HandInputs); ++Index)
        {
            const EControllerHand Side = Index == 0 ? EControllerHand::Left : EControllerHand::Right;
            UHeadMountedDisplayFunctionLibrary::GetHandTrackingState(this, EXRSpaceType::UnrealWorldSpace,
                Side, HandInputs[Index].BeginSample(Side));
        }
    }
    ProcessXRInteraction(DeltaSeconds, Now, bFocused);
}
#endif

// Device and desktop replay share everything downstream of joint acquisition.
#if PLATFORM_ANDROID || (PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS)
void APillowStarsPawn::ProcessXRInteraction(float DeltaSeconds, double Now, bool bFocused)
{
    if (!bFocused)
    {
        HandInputs[0] = {};
        HandInputs[1] = {};
        bMiniVolumeArmed = false;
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
    UPillowStarsCompanion* People[] = {Companion.Get(), Guest.Get()};
    const int32 Count = Guest ? 2 : 1;
    FPillowHandContactTargets Targets[2];
    FPillowHandContactEvent Contacts[2];
    bool CanTouch[2]{};
    for (int32 Person = 0; Person < Count; ++Person)
    {
        CanTouch[Person] = bCompanion && bBedsideViewValid && !bEnding && !IsPlacingCompanion()
            && People[Person]->GetHandContactTargets(Targets[Person].Head, Targets[Person].Chest);
    }
    int32 SelectingHand = INDEX_NONE;
    bool bRevealPanel = false;
    bool bRevealByPinch = false;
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

        const FXRHandTrackingState& Tracking = HandInput.Joints;
        const int32 Thumb = static_cast<int32>(EHandKeypoint::ThumbTip);
        const int32 Finger = static_cast<int32>(EHandKeypoint::IndexTip);
        const bool bHandTracked = Tracking.Hand == Hands[Index]
            && UPillowStarsTrackedHand::HasTrackedJoints(Tracking, UnitsPerCentimeter);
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
        // Read unfiltered world positions from the current input pass, even if the hand mesh is hidden.
        using ESource = FHandInput::ESource;
        ESource Source = ESource::None;
        HandInput.SocialPalm.Reset();
        if (bFreeHand)
        {
            Source = ESource::Palm;
            HandInput.SocialPalm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
        }
        else if (!bUsingHand && !bHandTracked && bControllerTracked)
        {
            const auto* ControllerPose = Grip->IsTracked() && Grip->CurrentTrackingStatus == ETrackingStatus::Tracked ? Grip : Aim;
            if (ControllerPose->IsTracked() && ControllerPose->CurrentTrackingStatus == ETrackingStatus::Tracked)
            {
                Source = ControllerPose == Grip ? ESource::Grip : ESource::Aim;
                HandInput.SocialPalm = ControllerPose->GetComponentLocation();
            }
        }
        // A discontinuity between an aim pose, grip pose and a real palm is never part of a wave.
        if (Source != HandInput.SocialSource) { HandInput.SocialPalm.Reset(); }
        HandInput.SocialSource = Source;
        if (UPillowStarsTrackedHand* Hand = Index == 0 ? LeftTrackedHand.Get() : RightTrackedHand.Get())
        {
            bool bWithinCompanionReach = false;
            for (int32 Person = 0; bHandTracked && !bWithinCompanionReach && Person < Count; ++Person)
            {
                if (!CanTouch[Person]) { continue; }
                const auto& ContactTargets = Targets[Person];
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

        for (int32 Person = 0; Person < Count; ++Person)
        {
            auto& Detector = Person == 0 ? HandInput.CompanionContact : HandInput.GuestContact;
            if (!CanTouch[Person] || !bFreeHand) { Detector = {}; continue; }
            auto& Contact = Contacts[Person];
            const auto& ContactTargets = Targets[Person];
            FPillowHandContactSample Sample;
            Sample.IndexTip = Tracking.HandKeyLocations[Finger];
            Sample.IndexDistal = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::IndexDistal)];
            Sample.IndexKnuckle = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::IndexProximal)];
            Sample.Palm = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Palm)];
            Sample.bTipExposed = !People[Person]->IsHandContactInsideBed(Sample.IndexTip);
            Sample.bPalmExposed = !People[Person]->IsHandContactInsideBed(Sample.Palm);
            People[Person]->SetHandCollisionProbe(Index, Sample.IndexTip, Sample.Palm, true);
            const FPillowHandContactEvent HandContact = Detector.Update(Sample, ContactTargets,
                UnitsPerCentimeter, Now);
            if (Contact.Type == EPillowHandContact::None || HandContact.Type == EPillowHandContact::Poke)
            {
                Contact = HandContact;
            }
            if (FPillowHandContact::IsNearCompanion(Sample, ContactTargets, UnitsPerCentimeter))
            {
                // An open hand next to the companion does not draw a panel ray across the face.
                HandInput.SocialPalm.Reset();
                if (bPanelVisible || bOS6Preview) { Ray.bTracked = false; }
            }
        }

        Ray.bOnCompanion = CapturedHand == INDEX_NONE && Ray.bTracked
            && TraceCompanion(Ray.Origin, Ray.Direction, PointerReach).IsValid();
        if ((Ray.bOnCompanion && (bPinchPressed || bTriggerPressed))
            || (bOS6Preview && (!Ray.bFromHand || CapturedHand != INDEX_NONE)))
        {
            HandInput.RevealAt = 0.0;
        }
        if (!bPanelVisible && !Ray.bOnCompanion && (bTriggerPressed || (HandInput.RevealAt > 0.0 && Now >= HandInput.RevealAt)))
        {
            HandInput.RevealAt = 0.0;
            bRevealPanel = true;
            bRevealByPinch |= bOS6Preview && Ray.bFromHand && !bTriggerPressed;
        }
        if (bGripPressed && bPanelVisible && Ray.bTracked && !Ray.bFromHand
            && TracePanel(Ray.Origin, Ray.Direction, false).bOnPanel)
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

    if (IsMiniPanel() && Input)
    {
        // Either controller can adjust volume without aiming. Grabbing always owns the sticks.
        double StickY = 0.0;
        bool bCanAdjust = CapturedHand == INDEX_NONE && SelectingHand == INDEX_NONE;
        bool bHasStick = false;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Hands); ++Index)
        {
            if (!StickActions[Index] || !Rays[Index].bTracked || Rays[Index].bFromHand) { continue; }
            bHasStick = true;
            const FVector2D Axis = Input->GetActionValue(StickActions[Index]).Get<FVector2D>();
            bCanAdjust &= !HandInputs[Index].Grip.bDown && !HandInputs[Index].Trigger.bDown
                && FMath::Abs(Axis.X) < 0.50 && !Axis.ContainsNaN();
            if (FMath::Abs(Axis.Y) > FMath::Abs(StickY)) { StickY = Axis.Y; }
        }
        if (bHasStick && bCanAdjust) { AdjustMiniVolume(StickY, Now); }
        else { bMiniVolumeArmed = false; }
    }
    for (int32 Person = 0; Person < Count; ++Person)
    {
        const auto& Contact = Contacts[Person];
        if (Contact.Type == EPillowHandContact::None) { continue; }
        UE_LOG(LogPillowPanel, Display, TEXT("Tracked hand triggered a companion %s."),
            Contact.Type == EPillowHandContact::Stroke ? TEXT("stroke") : TEXT("poke"));
        People[Person]->ReactToHandContact(Contact.Type == EPillowHandContact::Stroke, Contact.Position);
        People[Person]->DeferAutonomousRest();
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
        if (bRevealByPinch) { UE_LOG(LogPillowPanel, Display, TEXT("OS6 hand: panel revealed.")); }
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
    const bool bPinch = bOS6Preview && Ray.bFromHand
        && (CapturedPress == EPanelPress::Pinch || Ray.Pressed == EPanelPress::Pinch);
    // A finger closing must not snap a previously steady cursor away from its button.
    const float Blend = AimingHand == ActiveHand && (!bPressed || bPinch)
        ? 1.0f - FMath::Exp(-45.0f * DeltaSeconds) : 1.0f;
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
        &Pose, Press == EPanelPress::Grip, PanelStick, bPinch);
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
    Hit.bOnPanel = IsMiniPanel() ? PillowPanelLayout::MiniWindow.Contains(Hit.Pixel)
        : PillowPanelLayout::Window.Contains(Hit.Pixel) || PillowPanelLayout::Navigation.Contains(Hit.Pixel);
    if (Hit.bOnPanel && bTestControls)
    {
        if (IsMiniPanel())
        {
            for (const auto& Rect : PillowPanelLayout::MiniControls)
            {
                if (Rect.Contains(Hit.Pixel)) { Hit.Control = Rect.Control; break; }
            }
            return Hit;
        }
        // Keep declaration order (overlapping choices), but never hit-test other pages.
        // Visibility and live row positions are still evaluated for each ray.
        struct FCandidate { FPillowControlBounds Bounds; bool bVariable; };
        static const auto ByPage = []
        {
            TStaticArray<TArray<FCandidate>, static_cast<int32>(EPillowPanelPage::Count)> Pages;
            for (const auto& Bounds : PillowPanelLayout::Controls)
            {
                if (Bounds.Control == EPillowControl::ExpandPanel) { continue; }
                const FCandidate Item{Bounds, PillowPanelLayout::HasVariableBounds(Bounds.Control)};
                if (const auto Page = PillowPanelLayout::GetControlPage(Bounds.Control))
                {
                    Pages[static_cast<int32>(*Page)].Add(Item);
                }
                else
                {
                    for (auto& Row : Pages) { Row.Add(Item); }
                }
            }
            return Pages;
        }();
        for (const auto& Item : ByPage[static_cast<int32>(GetPanelPage())])
        {
            const FPillowControlBounds& Bounds = Item.Bounds;
            if (Hit.Pixel.Y < Bounds.Y || Hit.Pixel.Y >= Bounds.Y + Bounds.Height) { continue; }
            if (Item.bVariable
                ? IsControlVisible(Bounds.Control) && GetPanelBounds(Bounds).Contains(Hit.Pixel)
                : Bounds.Contains(Hit.Pixel) && IsControlVisible(Bounds.Control))
            {
                Hit.Control = Bounds.Control;
                break;
            }
        }
    }
    return Hit;
}

void APillowStarsPawn::UpdatePanelRay(const FVector& Origin, const FVector& Direction, bool bPressed,
    bool bReleased, bool bShowBeam, float DeltaSeconds, const FTransform* TrackingPose, bool bImmediateGrab,
    const FVector2D& PanelStick, bool bHandPinch)
{
    const EPillowControl PreviousHover = HoveredControl;
    const EPillowControl PreviousPress = PressedControl;
    ON_SCOPE_EXIT
    {
        if (Panel->IsVisible() && (HoveredControl != PreviousHover || PressedControl != PreviousPress))
        {
            if (IsMiniPanel()) { MiniPanelDeadline = FPlatformTime::Seconds() + MiniPanelTimeout; }
            RequestPanelRefresh();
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
            if (bCompanionPressActive && PressedCompanionTarget.bBody && CompanionHit.bBody
                && PressedCompanionTarget.bGuest == CompanionHit.bGuest)
            {
                if (CompanionHit.bGuest && Guest)
                {
                    GuestDialogue->Dismiss();
                    GuestDialogue->Respond(EPillowCompanionDirective::Greet);
                    Guest->RequestGesture(EPillowCompanionGesture::Greet);
                }
                else { CompanionDialogue->Open(Companion->IsStanding(), Companion->GetCompanionPose()); }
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
        if (!CompanionHit.IsValid()) { PointerBeam->SetVisibility(false); }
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
    bool bSeatTargeted = IsPlacingCompanion() && bBedsideViewValid && !bChoosingTimer && !IsInSettings()
        && !Hit.bOnPanel && !bPanelPressActive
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
        && (bImmediateGrab || bHandPinch || Hit.Control != EPillowControl::None))
    {
        bPanelPressActive = true;
        BlankPinchSeconds = 0.0f;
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

    // Capture only a pinch that started in unused panel space. Crossing a
    // button while holding cannot click it. Rebase at grab time to avoid a jump.
    if (bHandPinch && bPanelPressActive && PressedControl == EPillowControl::None && !bReleased && !bPressed)
    {
        if (!Hit.bOnPanel)
        {
            CancelPanelPointer();
            return;
        }
        BlankPinchSeconds += FMath::Clamp(DeltaSeconds, 0.0f, 0.05f);
        if (BlankPinchSeconds >= 0.25f && TrackingPose)
        {
            RebasePanelGrab(*TrackingPose);
            PressedControl = EPillowControl::Move;
        }
    }
    const bool bSliding = bPanelPressActive && PillowPanelLayout::IsSlider(PressedControl);
    if (bSliding && Hit.bOnPlane && !bReleased)
    {
        SetSliderValue(PressedControl, PillowPanelLayout::SliderFraction(PressedControl, Hit.Pixel.X, IsMiniPanel()));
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
        const FQuat DesiredRotation = PillowPanelPlacement::FaceEye(
            PillowPanelPlacement::ViewFrame(ViewLocation, View->GetComponentQuat()).GetRotation(), DesiredLocation - ViewLocation);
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
        if (bHandPinch && (bLetGoOfPanel || bSliding))
        {
            UE_LOG(LogPillowPanel, Display, TEXT("OS6 hand: %s released."), bSliding ? TEXT("slider") : TEXT("grab"));
        }
        else if (bLetGoOfPanel)
        {
            UE_LOG(LogPillowPanel, Display, TEXT("Bedside panel moved %.1f cm (distance %.0f cm, scale %.0f%%)."),
                FVector::Distance(GrabStartPosition, Controls->GetComponentLocation()),
                FVector::Distance(View->GetComponentLocation(), Controls->GetComponentLocation()),
                Panel->GetRelativeScale3D().X * 100.0 / DefaultPanelScale);
        }
        else if (!bSliding && ReleasedControl != EPillowControl::None && ReleasedControl == Hit.Control)
        {
            if (bHandPinch) { UE_LOG(LogPillowPanel, Display, TEXT("OS6 hand: button confirmed.")); }
            ActivateControl(ReleasedControl);
            if (!Panel->IsVisible())
            {
                return;
            }
        }
    }

    const bool bShowDot = bShowBeam || Hit.bOnPanel || bDragging || bSliding || bSeatTargeted;
    PointerDot->SetVisibility(bShowDot);
    if (!bShowDot)
    {
        PointerBeam->SetVisibility(false);
        return;
    }

    const FVector RayEnd = Origin + Direction * (bDragging ? GrabDistance : 165.0);
    const FVector PanelEnd = Hit.bOnPanel || (bSliding && Hit.bOnPlane) ? Hit.Point : RayEnd;
    const FVector End = bSeatTargeted ? CandidateEdge : PanelEnd;
    const bool bTargeted = bSeatTargeted || Hit.Control != EPillowControl::None || bDragging || (bSliding && !bReleased);
    // Limit the cursor to a fraction of a glyph, even when the panel is scaled down.
    const double PanelDot = FMath::Clamp(Panel->GetRelativeScale3D().X * 0.105, 0.006, 0.011);
    const double DotScale = bSeatTargeted ? 0.027 : Hit.bOnPanel ? PanelDot : (bTargeted ? 0.015 : 0.009);
    DrawPointer(Origin, Direction, End, DotScale, bTargeted, bShowBeam);
}

void APillowStarsPawn::DrawPointer(const FVector& Origin, const FVector& Direction, const FVector& End,
    double DotScale, bool bTargeted, bool bShowBeam)
{
    const FVector Eye = View->GetComponentLocation();
    const FVector TowardView = (Eye - End).GetSafeNormal();
    const double Distance = FVector::Distance(Eye, End);
    DotScale *= FMath::Min(1.0, Distance / PillowPanelPlacement::Distance);
    PointerDot->SetWorldTransform(FTransform(FQuat::Identity, End + TowardView * FMath::Min(0.9, Distance * 0.02), FVector(DotScale)));
    if (bPointerHighlighted != bTargeted)
    {
        bPointerHighlighted = bTargeted;
        PointerMaterial->SetVectorParameterValue(TintParameter, bTargeted ? PointerTargetTint : PointerIdleTint);
    }

    // When sight and pointing rays coincide only the cursor is useful. The end face
    // of a beam near the lenses would otherwise cover the label and the slider.
    FVector Start = Origin + Direction * 6.0;
    const FVector Beam = End - Start;
    const double Length = Beam.Size();
    const FVector Axis = Beam.GetSafeNormal();
    const double Along = FVector::DotProduct(Eye - Start, Axis);
    const double OffsetSq = (Eye - Start - Along * Axis).SizeSquared();
    constexpr double Clearance = 27.0;
    if (OffsetSq < Clearance * Clearance)
    {
        Start += Axis * FMath::Max(0.0, Along + FMath::Sqrt(Clearance * Clearance - OffsetSq));
    }
    const double VisibleLength = FVector::DotProduct(End - Start, Axis);
    const bool bVisible = bShowBeam && OffsetSq > 2.0 * 2.0 && Length > 1.0 && VisibleLength > 1.0
        && FVector::DotProduct(Axis, Direction) > 0.0;
    PointerBeam->SetVisibility(bVisible);
    if (bVisible)
    {
        const double Width = FMath::Min(0.0020, FVector::Distance(Eye, Start) * 0.000047);
        PointerBeam->SetWorldTransform(FTransform(Axis.Rotation(), (Start + End) * 0.5,
            FVector(VisibleLength / 100.0, Width, Width)));
    }
}

void APillowStarsPawn::RequestPanelRefresh()
{
    // A hidden Slate widget cannot finish its pending draw. Reopening always paints current state.
    if (Panel->IsVisible() && !Panel->IsComponentTickEnabled()) { Panel->RequestRenderUpdate(); }
}

void APillowStarsPawn::SetPanelDragging(bool bActive)
{
    if (bDragging == bActive)
    {
        return;
    }
    bDragging = bActive;
    RequestPanelRefresh();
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
        RequestPanelRefresh();
    }
}

void APillowStarsPawn::SetBedsideTargetReady(bool bReady)
{
    if (bBedsideTargetReady != bReady)
    {
        bBedsideTargetReady = bReady;
        RequestPanelRefresh();
    }
}

bool APillowStarsPawn::ApplyCompanionAvatar(EPillowControl Control)
{
    if (!AvailableAvatars.Contains(Control)) { return false; }
    if (Control == SelectedAvatar) { return true; }
    const FLocalAvatar* Avatar = Algo::FindBy(LocalAvatars, Control, &FLocalAvatar::Control);
    if (!Companion->SetAvatarRig(Avatar ? FString(Avatar->Folder) : FString())) { return false; }
    SelectedAvatar = Control;
    return true;
}

void APillowStarsPawn::LoadCompanionPreferences()
{
    CompanionPreferences = FPillowCompanionPreferences::Load(CompanionPreferenceFile);
    CompanionPreferenceFeedback = FText::GetEmpty();
    Companion->SetPace(CompanionPreferences.Pace);
    // A public install may have fewer rigs. Never replace the stored choice on load.
    if (!ApplyCompanionAvatar(CompanionPreferences.Avatar))
    {
        ApplyCompanionAvatar(EPillowControl::AvatarVictoria);
        if (HasAvatarChoices())
        {
            CompanionPreferenceFeedback = LOCTEXT("RigFallback", "上次的角色不可用，已选默认角色");
        }
    }
}

void APillowStarsPawn::SaveCompanionPreferences()
{
    CompanionPreferenceFeedback = FText::GetEmpty();
    if (!CompanionPreferenceFile.IsEmpty() && !CompanionPreferences.Save(CompanionPreferenceFile))
    {
        CompanionPreferenceFeedback = LOCTEXT("PreferenceWriteError", "本次已生效，未能保存到本机");
    }
}

bool APillowStarsPawn::CanInviteGuest() const
{
    return HasAvatarChoices() && bCompanion && bBedsideViewValid && !IsPlacingCompanion() && !bEnding
        && !Companion->IsEntering() && !Companion->IsStanding();
}

void APillowStarsPawn::InviteGuest(EPillowControl Control)
{
    if (!CanInviteGuest())
    {
        GuestFeedback = LOCTEXT("GuestWait", "请等床位和追踪稳定后再试");
        RequestPanelRefresh();
        return;
    }
    if (!AvailableAvatars.Contains(Control) || Control == SelectedAvatar || Control == GuestAvatar)
    {
        return;
    }
    // Give all guest meshes, props and widgets one transient lifetime. Keep the
    // previous guest intact until the replacement has a rig and a clear spot.
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.ObjectFlags |= RF_Transient;
    AActor* Host = GetWorld()->SpawnActor<AActor>(Params);
    if (!Host)
    {
        GuestFeedback = LOCTEXT("GuestSpawnFailed", "暂时无法邀请同伴");
        RequestPanelRefresh();
        return;
    }
    auto* Candidate = NewObject<UPillowStarsCompanion>(Host);
    Host->SetRootComponent(Candidate);
    Candidate->RegisterComponent();
    const FLocalAvatar* Avatar = Algo::FindBy(LocalAvatars, Control, &FLocalAvatar::Control);
    const bool bLoaded = Candidate->BuildGuest(Avatar ? FString(Avatar->Folder) : FString());
    if (auto* Rig = Host->FindComponentByClass<UPillowStarsCompanionRig>()) { Rig->AddTickPrerequisiteActor(this); }
    const double Unit = GetWorldSettings()->WorldToMeters * 0.01;
    const double Top = CurrentSeatedPose.GetLocation().Z;
    const FVector Viewer = View->GetComponentLocation();
    FPillowStarsDoorway Door;
    double Floor = Top - 48.0 * Unit;
    const auto PlausibleFloor = [&](double Z) { return Top - Z >= 23.0 * Unit && Top - Z <= 85.0 * Unit; };
    if (SceneScan->TryGetDoor(Viewer, Door) && PlausibleFloor(Door.Threshold.Z))
    {
        Floor = Door.Threshold.Z;
    }
    else if (CurrentBedOccluder.IsValid())
    {
        const double Bottom = CurrentBedOccluder.Center.Z - CurrentBedOccluder.HalfExtents.Z;
        if (PlausibleFloor(Bottom)) { Floor = Bottom; }
    }
    FPillowGuestWalk Route;
    const auto& Bed = CurrentBedOccluder.IsValid() ? CurrentBedOccluder : CurrentMattress;
    if (!bLoaded || !Route.Place(*Candidate, CurrentSeatedPose, Floor, Bed, SceneScan->GetObstacles(), Viewer, Unit))
    {
        Host->Destroy();
        GuestFeedback = bLoaded ? LOCTEXT("GuestBlocked", "床边空间不足，请换个位置再试")
            : LOCTEXT("GuestLoadFailed", "同伴加载失败");
        RequestPanelRefresh();
        return;
    }
    auto* Bubble = NewObject<UPillowStarsCompanionDialogue>(Host);
    Bubble->SetupAttachment(Candidate);
    Bubble->RegisterComponent();
    Bubble->Build();
    DismissGuest();
    Guest = Candidate;
    GuestWalk = MoveTemp(Route);
    GuestDialogue = Bubble;
    GuestAvatar = Control;
    Guest->SetRoomBrightness(Brightness);
    Guest->SetPace(CompanionPreferences.Pace);
    SyncSkyVisibility();
    RequestPanelRefresh();
}

void APillowStarsPawn::DismissGuest()
{
    bChoosingGuest = bAddressGuest = false;
    GuestFeedback = FText::GetEmpty();
    FollowedLight = INDEX_NONE;
    Evening.Reset();
    if (!Guest) { return; }
    if (FootstepAudio) { FootstepAudio->Stop(); }
    GuestDialogue->Dismiss();
    Guest->Clear();
    Guest->GetOwner()->Destroy();
    Guest = nullptr;
    GuestDialogue = nullptr;
    GuestWalk = {};
    GuestAvatar = EPillowControl::None;
    for (auto& Hand : HandInputs) { Hand.GuestContact = {}; }
    RequestPanelRefresh();
}

void APillowStarsPawn::SelectCompanionAvatar(EPillowControl Control)
{
    if (Control == SelectedAvatar || Control == GuestAvatar || !AvailableAvatars.Contains(Control))
    {
        return;
    }
    const bool bReplaceAtBed = bCompanion && (ConfirmedBedsideSeat.IsSet() || HasGuest()) && bBedsideViewValid
        && !Companion->IsEntering() && !Companion->IsStanding() && !IsPlacingCompanion();
    if (ApplyCompanionAvatar(Control))
    {
        CancelPendingSummon();
        CancelBedsidePlacement();
        if (CompanionPreferences.bRememberAvatar)
        {
            CompanionPreferences.Avatar = Control;
            SaveCompanionPreferences();
        }
        AvatarSelectionError = FText::GetEmpty();
        if (bReplaceAtBed)
        {
            CompanionDialogue->Dismiss();
            CancelDoorArrival();
            Evening.Reset();
            ApplyCompanionPose(CurrentSeatedPose, EPillowCompanionPose::Seated, true);
        }
        else { ClearCompanion(); }
    }
    else
    {
        AvatarSelectionError = LOCTEXT("AvatarUnavailable", "角色加载失败");
    }
    RequestPanelRefresh();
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
    PanelViewFrame = PillowPanelPlacement::ViewFrame(View->GetComponentLocation(), View->GetComponentQuat());
    bPanelFollowing = false;
    FVector Head = PanelViewFrame.GetLocation();
    FVector Chest = Head;
    TOptional<FVector> Lap;
    if (bCompanion && !Companion->GetHandContactTargets(Head, Chest))
    {
        Companion->GetActionAnchor(Head);
    }
    else if (bCompanion && !Companion->IsStanding() && !Companion->IsLyingDown())
    {
        Lap = Companion->GetComponentTransform().TransformPosition(FVector(25.0, 0.0, 10.0));
    }
    const FTransform Placement = PillowPanelPlacement::Open(PanelViewFrame, Panel->GetRelativeScale3D().X,
        Head, Chest, bDeviceXR || View->FieldOfView >= 90.0f, Lap);
    Controls->SetWorldLocationAndRotation(Placement.GetLocation(), Placement.GetRotation());
}

void APillowStarsPawn::FollowPanelView(const FVector& Viewer, const FQuat& Orientation, float DeltaSeconds)
{
    if (!bFollowPanel || !Panel->IsVisible())
    {
        return;
    }
    const FTransform Target = PillowPanelPlacement::ViewFrame(Viewer, Orientation);
    if (bDragging)
    {
        // The grab owns the world pose. Use the latest view as the reference when the hand lets go.
        PanelViewFrame = Target;
        bPanelFollowing = false;
        return;
    }
    if (bPanelPressActive || bCompanionPressActive)
    {
        return;
    }

    const FTransform Followed = PillowPanelPlacement::Follow(PanelViewFrame, Target, DeltaSeconds, bPanelFollowing,
        HoveredControl != EPillowControl::None);
    ApplyPanelViewFrame(Followed);
}

void APillowStarsPawn::ApplyPanelViewFrame(const FTransform& Frame)
{
    if (Frame.Equals(PanelViewFrame, 1.0e-7)) { return; }
    const FTransform Offset = Controls->GetComponentTransform().GetRelativeTransform(PanelViewFrame);
    const FTransform Placement = Offset * Frame;
    Controls->SetWorldLocationAndRotation(Placement.GetLocation(), Placement.GetRotation());
    PanelViewFrame = Frame;
}

void APillowStarsPawn::SynchronizeMode()
{
    const bool bNativePassthrough = PassthroughLayer != nullptr;
    const bool bAlphaPassthrough = bDeviceXR && bCanPassthrough && !bNativePassthrough;
    // The OS 6 simulator composites its room under this dimmer, behind the virtual sky and panel.
    const bool bUseRoomDimmer = bAlphaPassthrough || (bNativePassthrough && bOS6Preview);
    RoomShade->SetMaterial(0, bUseRoomDimmer && TranslucentShade ? TranslucentShade : PreviewShade);
    SyncSkyVisibility();
    ApplyEnvironmentBrightness();
    RequestPanelRefresh();
#if PLATFORM_ANDROID
    if (bDeviceXR)
    {
        // A reconstruction layer already supplies the background. Alpha blend is the fallback for runtimes that supply it themselves.
        UOpenXRBlueprintFunctionLibrary::SetEnvironmentBlendMode(
            bAlphaPassthrough ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND : XR_ENVIRONMENT_BLEND_MODE_OPAQUE);
    }
#endif
}

void APillowStarsPawn::SyncSkyVisibility()
{
    // Keep the room exposure and the sky intensity slider independent.
    const float Warmth = Scene == EPillowScene::Embers ? 1.0f : Scene == EPillowScene::Fireflies ? 0.46f :
        Scene == EPillowScene::Moon ? -0.88f : Scene == EPillowScene::Rain ? -0.42f : 0.0f;
    const bool bLit = SkyBrightness > 0.0f;
    const FVector Moon = bLit && Scene == EPillowScene::Moon ? Atmosphere->GetMoonDirection() : FVector::ZeroVector;
    Companion->SetLightWarmth(bLit ? Warmth : 0.0f, Moon);
    if (Guest) { Guest->SetLightWarmth(bLit ? Warmth : 0.0f, Moon); }
    Sky->SetSkyVisibility(bLit && IsStarMode(), bConstellations);
    Atmosphere->Show(bLit && Scene == EPillowScene::Rain, bLit && Scene == EPillowScene::Moon,
        bLit && Scene == EPillowScene::Fireflies, bLit && Scene == EPillowScene::Embers);
}

void APillowStarsPawn::ApplyEnvironmentBrightness()
{
    Companion->SetRoomBrightness(Brightness);
    if (Guest) { Guest->SetRoomBrightness(Brightness); }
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
    // 120 whole minutes cannot be represented by the 101 percentage stops.
    if (Control == EPillowControl::TimerDuration || Control == EPillowControl::TimerFade)
    {
        if (!TimerDraft || !IsControlVisible(Control)) { return; }
        const int32 Minutes = TimerDraft->Minutes;
        const int32 Fade = TimerDraft->FadeMinutes;
        if (Control == EPillowControl::TimerDuration) { TimerDraft->SetDurationFraction(Value); }
        else { TimerDraft->SetFadeFraction(Value); }
        if (Minutes != TimerDraft->Minutes || Fade != TimerDraft->FadeMinutes) { RequestPanelRefresh(); }
        return;
    }
    const float Rounded = FMath::RoundToFloat(FMath::Clamp(Value, 0.0f, 1.0f) * 100.0f) / 100.0f;
    if (PillowPanelLayout::IsMixerSlider(Control))
    {
        SetMixerLevel(Control, Rounded);
        return;
    }
    if (Control == EPillowControl::SkyLevel && SkyBrightness != Rounded)
    {
        const bool bVisibilityChanged = (SkyBrightness == 0.0f) != (Rounded == 0.0f);
        SkyBrightness = Rounded;
        // A manual change while listening takes precedence when leaving a routine.
        Bedtime.bRestoreSkyBrightness = false;
        // Keep the optical dimmer and companion lighting untouched. Exposure does not interrupt a meteor shower.
        Sky->SetExposureScale((bOS6Preview ? 1.8f : 1.0f) * SkyBrightness);
        Atmosphere->SetSessionFade(NightLightGain * SkyBrightness);
        if (bVisibilityChanged) { SyncSkyVisibility(); }
        RequestPanelRefresh();
    }
    else if (Control == EPillowControl::BrightnessSlider && Brightness != Rounded)
    {
        Brightness = Rounded;
        ApplyEnvironmentBrightness();
        RequestPanelRefresh();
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

void APillowStarsPawn::LeaveGoodnight()
{
    if (!bEnding)
    {
        return;
    }

    bEnding = false;
    SetNightGain(1.0f);
    NightLightGain = 1.0f;
    FadeDeadline = 0.0;
    GoodnightHintDeadline = 0.0;
    Goodnight->SetHintVisible(false);
    ClearCompanion();
    Sky->SetSessionFade(1.0f);
    Atmosphere->SetSessionFade(SkyBrightness);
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

void APillowStarsPawn::ToggleCompanion()
{
    if (bCompanion || IsWaitingForRoom())
    {
        CancelBedsidePlacement();
        ClearCompanion();
        return;
    }
    RequestSummon(ESummonRequest::Bedside);
}

void APillowStarsPawn::SummonCompanion()
{
    RequestSummon(ESummonRequest::Doorway);
}

void APillowStarsPawn::RequestSummon(ESummonRequest Request)
{
    if (!bBedsideViewValid || IsWaitingForRoom() || IsPlacingCompanion() || (bCompanion && !bEnding))
    {
        return;
    }
    LeaveGoodnight();
    if (Request == ESummonRequest::Doorway && TryStartDoorArrival())
    {
        return;
    }
    if (!ConfirmedBedsideSeat && (TryPlaceSimulatorCompanion() || TryPlaceScannedCompanion()))
    {
        return;
    }
    if (bDeviceXR && !bSimulatorRoom && SceneScan->IsSupported()
        && (Request == ESummonRequest::Doorway || !ConfirmedBedsideSeat))
    {
        if (!SceneScan->IsBusy())
        {
            SceneScan->RequestRoom();
        }
        if (SceneScan->IsBusy())
        {
            PendingSummon = Request;
            RequestPanelRefresh();
            return;
        }
    }
    PlaceCompanionOrOpenBedside();
}

void APillowStarsPawn::CancelPendingSummon()
{
    bChoosingGuest = false;
    GuestFeedback = FText::GetEmpty();
    if (IsWaitingForRoom())
    {
        PendingSummon = ESummonRequest::None;
        SceneScan->CancelRoomQuery();
        RequestPanelRefresh();
    }
}

void APillowStarsPawn::RequestSceneScan()
{
    if (!bDeviceXR || !bBedsideViewValid || !SceneScan->IsSupported() || SceneScan->IsBusy())
    {
        return;
    }
    LeaveGoodnight();
    CancelPendingSummon();
    CancelBedsidePlacement();
    SceneScan->RequestCapture();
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
        RequestPanelRefresh();
    }
    if (!IsWaitingForRoom() || !bBedsideViewValid || SceneScan->IsBusy())
    {
        return;
    }

    const ESummonRequest Request = PendingSummon;
    PendingSummon = ESummonRequest::None;
    RequestPanelRefresh();
    if (bCompanion || bEnding || IsPlacingCompanion())
    {
        return;
    }
    if (Request == ESummonRequest::Doorway && TryStartDoorArrival())
    {
        return;
    }
    if (ConfirmedBedsideSeat || !TryPlaceScannedCompanion())
    {
        PlaceCompanionOrOpenBedside();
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
        if (PillowStarsScannedBedPlacement::TryResolveSeat(Bed, Eye, WorldToMeters, CandidateSeat, CandidateFacing, HasClearance, SceneScan->GetObstacles()))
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
    if (IsPlacingCompanion())
    {
        CancelBedsidePlacement();
    }
    else if (bBedsideViewValid)
    {
        BeginBedsidePlacement(EPillowCompanionPose::Seated);
    }
    RequestPanelRefresh();
}

void APillowStarsPawn::ToggleBedMeasurement()
{
    if (IsMeasuringBed())
    {
        CancelBedsidePlacement();
        RequestPanelRefresh();
    }
    else if (bDeviceXR && !bSimulatorRoom && bBedsideViewValid && !Companion->IsEntering())
    {
        CompanionDialogue->Dismiss();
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
        RequestPanelRefresh();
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
        }
        SetCompanionPlacement(Seat, Outward, &Surface, &Surface, nullptr);
    }
    bBedSurfaceMeasured = true;
    PreferredFootDirection = Feet;
    RequestPanelRefresh();
    UE_LOG(LogPillowPanel, Display, TEXT("Measured mattress surface from three room points."));
}

void APillowStarsPawn::BeginBedsidePlacement(EPillowCompanionPose Pose)
{
    LeaveGoodnight();
    CancelPendingSummon();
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
    RequestPanelRefresh();
}

void APillowStarsPawn::ToggleCompanionPose()
{
    if (IsPlacingLyingPose())
    {
        CancelBedsidePlacement();
        RequestPanelRefresh();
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
                RequestPanelRefresh();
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
        RequestPanelRefresh();
        return;
    }
    ApplyCompanionPose(CurrentSeatedPose, EPillowCompanionPose::Seated, true);
}

void APillowStarsPawn::SetCompanionPlacement(const FVector& Seat, const FVector& Facing, const FPillowStarsBedOccluder* Bed,
    const FPillowStarsBedOccluder* Mattress, const FPillowStarsBedOccluder* Pillow)
{
    DismissGuest();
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
    RequestPanelRefresh();
}

void APillowStarsPawn::ClearCompanion()
{
    CareAudio->Clear();
    DismissGuest();
    CancelPendingSummon();
    if (!bEnding)
    {
        StartTrack(Purr, false);
    }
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
    RequestPanelRefresh();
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
    if (!Delta && bChanged && Guest) { DismissGuest(); }
    if (!Delta && bChanged && (IsMeasuringBed() || bBedSurfaceMeasured))
    {
        CancelBedsidePlacement();
        if (bBedSurfaceMeasured)
        {
            ConfirmedBedsideSeat.Reset();
            ClearCompanion();
        }
        RequestPanelRefresh();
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
    if (Guest)
    {
        for (auto& Hand : HandInputs) { Hand.GuestContact = {}; }
        Guest->RebaseWorldAnchors(Delta);
        GuestWalk.Rebase(Delta);
    }
    Purr->SetWorldLocation(Delta.TransformPosition(Purr->GetComponentLocation()));
}

void APillowStarsPawn::CycleTimer()
{
    SetSleepTimer(TimerMinutes < 15 ? 15 : (TimerMinutes < 30 ? 30 : 0));
}

void APillowStarsPawn::SetSleepTimer(int32 Minutes, int32 FadeMinutes)
{
    if (Minutes > 0)
    {
        LeaveGoodnight();
    }
    SetTimerPicker(false);
    WindDown.Configure(Minutes, FadeMinutes);
    TimerMinutes = Minutes;
    const double Now = FPlatformTime::Seconds();
    TimerDeadline = TimerMinutes > 0 ? Now + TimerMinutes * 60.0 : 0.0;
    if (!bEnding) { UpdateNightGains(Now); }
    RequestPanelRefresh();
}

void APillowStarsPawn::ExtendSleepTimer()
{
    const double Now = FPlatformTime::Seconds();
    if (TimerMinutes <= 0 || TimerDeadline <= Now)
    {
        return;
    }
    WindDown.ExtendAt(TimerDeadline - Now);
    TimerMinutes += FPillowWindDown::ExtensionMinutes;
    TimerDeadline += FPillowWindDown::ExtensionMinutes * 60.0;
    UpdateNightGains(Now);
    SetTimerPicker(false);
    RequestPanelRefresh();
}

void APillowStarsPawn::Recenter()
{
    CancelPanelPointer();
    bPanelMoved = false;
    PositionControls();
}

void APillowStarsPawn::RestorePanelSizeAndPosition()
{
    Panel->SetRelativeScale3D(FVector(DefaultPanelScale));
    Recenter();
}

void APillowStarsPawn::TogglePanel()
{
    const bool bShow = !Panel->IsVisible();
    bMiniPanel = bShow && !bEnding && !IsPlacingCompanion() && !IsWaitingForRoom()
        && (Bedtime.Program || IsDrowsy() || TimerMinutes > 0 || bNoise || bRain || SelectedRecording != EPillowControl::None);
    MiniPanelDeadline = bMiniPanel ? FPlatformTime::Seconds() + MiniPanelTimeout : 0.0;
    bMiniVolumeArmed = false;
    MiniFeedbackDeadline = 0.0;
    GoodnightHintDeadline = 0.0;
    if (bShow && (!bPanelMoved || !bFollowPanel))
    {
        PositionControls();
    }
    else if (bShow)
    {
        // Reapply the user's offset once, before making the previously hidden panel visible.
        ApplyPanelViewFrame(PillowPanelPlacement::ViewFrame(View->GetComponentLocation(), View->GetComponentQuat()));
        bPanelFollowing = false;
    }
    Panel->SetVisibility(bShow);
    if (bShow)
    {
        Panel->RequestRenderUpdate();
    }
    else
    {
        Panel->SetComponentTickEnabled(false);
        ResetRoutinePrompt();
        SettingsSection = EPillowControl::None;
        SetTimerPicker(false);
        CancelPendingSummon();
        CancelBedsidePlacement();
        CancelPanelPointer();
    }
}

void APillowStarsPawn::AdjustMiniVolume(double StickY, double Now)
{
    if (!IsMiniPanel() || bPanelPressActive || bDragging || bCompanionPressActive)
    {
        bMiniVolumeArmed = false;
        return;
    }
    if (FMath::Abs(StickY) < 0.25) { bMiniVolumeArmed = true; }
    if (bMiniVolumeArmed && FMath::Abs(StickY) >= 0.7)
    {
        bMiniVolumeArmed = false;
        SetVolume(Volume + (StickY > 0.0 ? 0.05f : -0.05f));
        MiniPanelDeadline = Now + MiniPanelTimeout;
    }
}

void APillowStarsPawn::AdvanceMiniPanel(double Now)
{
    if (!IsMiniPanel()) { return; }
    if (MiniFeedbackDeadline > 0.0 && Now >= MiniFeedbackDeadline)
    {
        MiniFeedbackDeadline = 0.0;
        RequestPanelRefresh();
    }
    if (bPanelPressActive || bDragging || bCompanionPressActive || PanelShortcutDeadline > 0.0)
    {
        MiniPanelDeadline = Now + MiniPanelTimeout;
    }
    else if (Now >= MiniPanelDeadline)
    {
        TogglePanel();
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
    Bedtime = {};
    PlayingRoutine.Reset();
    ResetRoutinePrompt();
    WindDown = {};
    BreathGuide->ShowCue(0.0, false);
    PanelPage = EPillowPanelPage::Tonight;
    SettingsSection = EPillowControl::None;
    SetTimerPicker(false);
    CancelPendingSummon();
    if (DoorArrival.bWalking)
    {
        ClearCompanion();
    }
    CancelDoorArrival();
    CompanionDialogue->Dismiss();
    CancelBedsidePlacement();
    ConfirmedBedsideSeat.Reset();
    if (Panel->IsVisible())
    {
        TogglePanel();
    }
    TimerMinutes = 0;
    TimerDeadline = 0.0;
    FadeDeadline = FPlatformTime::Seconds() + GoodnightFadeSeconds;
    FadeOutAudio(GoodnightFadeSeconds);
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

FText APillowStarsPawn::GetTimerSummary() const
{
    if (TimerMinutes == 0)
    {
        return LOCTEXT("NoDeadline", "不定时 · 点「晚安」结束");
    }
    if (IsTimeHidden()) { return LOCTEXT("HiddenEnd", "已定时 · 到时自动淡出"); }
    const auto End = FDateTime::Now() + FTimespan::FromSeconds(FMath::Max(0.0, TimerDeadline - FPlatformTime::Seconds()));
    return FText::Format(LOCTEXT("EndTime", "剩余 {0}   ·   {1} 结束"), GetTimerLabel(), FText::FromString(End.ToString(TEXT("%H:%M"))));
}

FText APillowStarsPawn::GetTimerLabel() const
{
    if (TimerMinutes == 0)
    {
        return LOCTEXT("TimerOff", "定时");
    }
    if (IsTimeHidden()) { return LOCTEXT("HiddenClock", "已定时"); }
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

#include "PillowStarsGameMode.h"

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionASMR.h"
#include "PillowStarsAtmosphere.h"
#include "PillowStarsMotionLibrary.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsEntranceDoor.h"
#include "PillowStarsOS6Reality.h"
#include "PillowStarsSceneScan.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Sound/SoundWave.h"

#if PLATFORM_ANDROID
#include "Engine/Engine.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPillowArrival, Log, All);

namespace
{
constexpr double ReachSeconds = 0.92;
constexpr double UnlatchSeconds = 0.36;
constexpr double OpenSeconds = 1.42;
constexpr double PlantSeconds = 0.34;
constexpr double ClosingReachSeconds = 0.38;
constexpr double CloseSeconds = 1.12;
// The closing recording has a brief leaf movement before the latch transient.
constexpr double CloseCuePhase = PlantSeconds + ClosingReachSeconds + CloseSeconds - 0.27;
constexpr double WalkSpeed = 84.0;
constexpr double WalkAcceleration = 150.0;
constexpr double GreetingSeconds = 0.92;
constexpr double TurnStepSeconds = 0.47;
constexpr double MaxTurnStepDegrees = 38.0;
constexpr double GreetingReach = 150.0;
constexpr double GreetingHeadHeight = 150.0;
constexpr double GreetingConeDegrees = 55.0;
constexpr double GreetingAlignmentDegrees = 25.0;
constexpr double RayReach = 420.0;

TOptional<double> NearbyGreetingYaw(const FTransform& Floor, const FVector& Viewer, double Unit)
{
    const FVector Direction = Viewer - Floor.GetLocation();
    const FVector HeadToViewer = Direction - FVector::UpVector * (GreetingHeadHeight * Unit);
    if (Direction.ContainsNaN() || Direction.SizeSquared2D() < FMath::Square(PillowStarsDoorway::ArrivalViewerClearanceCm * Unit)
        || HeadToViewer.SizeSquared() > FMath::Square(GreetingReach * Unit))
    {
        return {};
    }
    return Direction.Rotation().Yaw;
}
}

void APillowStarsPawn::BuildArrivalAudio(double Unit)
{
    if (DoorAudio)
    {
        return;
    }
    const auto MakeEmitter = [this, Unit](double Radius, double Falloff)
    {
        UAudioComponent* Audio = NewObject<UAudioComponent>(this);
        Audio->SetupAttachment(GetRootComponent());
        Audio->SetAbsolute(true, true, true);
        Audio->bAutoActivate = false;
        Audio->bOverrideAttenuation = true;
        Audio->AttenuationOverrides.bSpatialize = true;
        Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(Radius * Unit, 0.0, 0.0);
        Audio->AttenuationOverrides.FalloffDistance = static_cast<float>(Falloff * Unit);
        Audio->RegisterComponent();
        return Audio;
    };
    DoorAudio = MakeEmitter(55.0, 560.0);
    FootstepAudio = MakeEmitter(30.0, 400.0);
    DoorOpenSound = LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_DoorOpen.S_DoorOpen"));
    DoorCloseSound = LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_DoorClose.S_DoorClose"));
    for (const TCHAR* Path : {
        TEXT("/Game/PillowStars/Audio/S_FootstepWood1.S_FootstepWood1"),
        TEXT("/Game/PillowStars/Audio/S_FootstepWood2.S_FootstepWood2"),
        TEXT("/Game/PillowStars/Audio/S_FootstepWood3.S_FootstepWood3")})
    {
        if (USoundWave* Sound = LoadObject<USoundWave>(nullptr, Path))
        {
            FootstepSounds.Add(Sound);
        }
    }
}

void APillowStarsPawn::PlayArrivalSound(UAudioComponent* Audio, USoundWave* Sound, const FVector& Location)
{
    if (Audio && Sound && CompanionVolume() > UE_KINDA_SMALL_NUMBER)
    {
        Audio->Stop();
        Audio->SetWorldLocation(Location);
        Audio->SetVolumeMultiplier(CompanionVolume());
        Audio->SetSound(Sound);
        Audio->Play();
    }
}

void APillowStarsPawn::PlayArrivalFootstep(const TOptional<FVector>& Contact)
{
    if (Contact && !FootstepSounds.IsEmpty())
    {
        PlayArrivalSound(FootstepAudio, FootstepSounds[DoorArrival.NextFootstepSound], *Contact);
        DoorArrival.NextFootstepSound = (DoorArrival.NextFootstepSound + 1) % FootstepSounds.Num();
    }
}

bool APillowStarsPawn::TryStartDoorArrival()
{
    const double WorldToMeters = GetWorldSettings()->WorldToMeters;
    const double Unit = WorldToMeters * 0.01;
    const FVector Eye = View->GetComponentLocation();
    FPillowStarsDoorway Door;
    TConstArrayView<FPillowStarsDoorway> ScannedDoors;
    FPillowStarsBedOccluder Platform;
#if !PLATFORM_ANDROID
    if (!bDeviceXR)
    {
        Door = PillowStarsDoorway::DesktopFixture(GetActorTransform());
    }
    else
#endif
    if (bSimulatorRoom)
    {
#if PLATFORM_ANDROID
        if (IOpenXRHMD* Hmd = GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr)
        {
            FTransform LocalToWorld;
            if (PillowStarsOS6Reality::TryGetSimulatorLocalToWorld(*Hmd, GEngine->XRSystem->GetTrackingToWorldTransform(),
                WorldToMeters, LocalToWorld))
            {
                Door = PillowStarsDoorway::SimulatorFixture(WorldToMeters, LocalToWorld);
                Platform = PillowStarsOS6Reality::SimulatorBedPlatform(WorldToMeters, LocalToWorld);
            }
        }
#endif
    }
    else if (SceneScan->IsSupported())
    {
        ScannedDoors = SceneScan->GetDoors();
    }
    if (!Door.IsValid() && ScannedDoors.IsEmpty())
    {
        return false;
    }

    FVector Seat;
    FVector Facing;
    FPillowStarsBedOccluder Bed;
    FPillowStarsBedOccluder Mattress;
    FPillowStarsBedOccluder Pillow;
    bool bHasSeat = false;
    const bool bSimulatorSeat = TryGetSimulatorBedSeat(Seat, Facing, &Bed, &Mattress, &Pillow);
    if (bSimulatorSeat)
    {
        bHasSeat = Mattress.IsValid();
    }
    else if (ConfirmedBedsideSeat.IsSet() && !bSimulatorRoom)
    {
        Seat = ConfirmedBedsideSeat.GetValue();
        Facing = ConfirmedBedsideFacing;
        Bed = CurrentBedOccluder;
        Mattress = CurrentMattress;
        Pillow = CurrentPillow;
        bHasSeat = true;
    }
    else if (!bDeviceXR)
    {
        Seat = GetActorTransform().TransformPosition(FVector(177.0, 56.0, -68.0));
        Facing = (Eye - Seat).GetSafeNormal2D();
        bHasSeat = true;
    }
    else
    {
        bHasSeat = TryResolveScannedSeat(Seat, Facing, Bed);
        Mattress = Bed;
    }

    TArray<FPillowStarsBedOccluder> Obstacles = SceneScan->GetObstacles();
    // A manually confirmed mattress may not be in the latest room scan.
    if (Bed.IsValid() && !Obstacles.ContainsByPredicate([&Bed](const FPillowStarsBedOccluder& Box)
        { return Box.Center.Equals(Bed.Center) && Box.HalfExtents.Equals(Bed.HalfExtents) && Box.Outward.Equals(Bed.Outward); }))
    {
        Obstacles.Add(Bed);
    }
    if (Platform.IsValid())
    {
        Obstacles.Add(Platform);
    }
    FDoorArrival Arrival;
    const auto FindRoute = [&](const TOptional<FVector>& Destination)
    {
        const auto TryDoor = [&](const FPillowStarsDoorway& Candidate)
        {
            return Arrival.Path.Build(Candidate, Destination, Obstacles, Unit)
                && FVector::DistSquared2D(Eye, Arrival.Path.Points[0]) >= FMath::Square(PillowStarsDoorway::ArrivalViewerClearanceCm * Unit);
        };
        // The calibrated fixtures already have an inward direction. Only scan normals need orienting.
        return ScannedDoors.IsEmpty() ? TryDoor(Door) : PillowStarsDoorway::ChooseReachable(ScannedDoors, Eye, Door, TryDoor);
    };
    if (bHasSeat)
    {
        // Try every door to the bed before accepting an entrance that ends just inside the room.
        bHasSeat = FindRoute(FPillowStarsEntrancePath::BedsideStand(Seat, Facing, Platform.IsValid() ? Platform : Bed, Unit));
    }
    if (!bHasSeat && !FindRoute({}))
    {
        UE_LOG(LogPillowArrival, Display, TEXT("No recognized doorway has a clear walking path into the room."));
        return false;
    }
    const FVector Start = Arrival.Path.Points[0];
    Arrival.FloorPose = FTransform(Door.Inward.Rotation(), Start);
    if (!EntranceDoor->ShowAt(Door, Unit))
    {
        return false;
    }
    if (!Companion->BeginDoorEntrance(Arrival.FloorPose, Bed))
    {
        EntranceDoor->Hide();
        return false;
    }

    if (bHasSeat)
    {
        SetCompanionPlacement(Seat, Facing, Bed.IsValid() ? &Bed : nullptr, Mattress.IsValid() ? &Mattress : nullptr,
            Pillow.IsValid() ? &Pillow : nullptr);
        Arrival.Seat = CurrentSeatedPose;
    }
    Companion->SetPillowOccluder(Pillow);
    // Even an arrival with no bed uses the tracked room frame that located its door.
    bUsingXRBedSeat |= bDeviceXR;
    if (!bHasSeat)
    {
        CaptureBedsideTrackingReference();
    }
    bCompanion = true;
    BedsidePlaneZ.Reset();
    Arrival.bWalking = true;
    Arrival.Door = Door;
    DoorArrival = MoveTemp(Arrival);
    BuildArrivalAudio(Unit);
    if (Panel->IsVisible())
    {
        TogglePanel();
    }
    UE_LOG(LogPillowArrival, Display, TEXT("Doorway arrival begins (%s)."),
        bSimulatorRoom ? TEXT("calibrated room") : (bDeviceXR ? TEXT("semantic door") : TEXT("desktop")));
    return true;
}

void APillowStarsPawn::AdvanceDoorArrival(float DeltaSeconds, const FVector& Viewer)
{
    using EPhase = FDoorArrival::EPhase;
    FDoorArrival& Arrival = DoorArrival;
    if (!Arrival.bDoorRetired && Arrival.Door.IsSet() && Arrival.Door->RoomApproach.IsSet())
    {
        const bool bOccluded = !PillowStarsDoorway::IsDoorVisibleThroughHall(*Arrival.Door, Viewer);
        const bool bLatched = Arrival.Phase != EPhase::CrossThreshold && Arrival.Phase != EPhase::SettleDoor;
        if (bOccluded && bLatched)
        {
            EntranceDoor->Hide();
            Arrival.bDoorRetired = true;
        }
        else
        {
            EntranceDoor->SetHiddenInGame(bOccluded, true);
        }
    }
    if (!Arrival.bWalking)
    {
        return;
    }
    const double Unit = GetWorldSettings()->WorldToMeters * 0.01;
    const double Step = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, 0.05);
    const double PreviousElapsed = Arrival.Elapsed;
    Arrival.Elapsed += Step;

    if (Arrival.Phase == EPhase::CrossThreshold)
    {
        // The wrist pushes the first few degrees, then releases as the leaf coasts open.
        EntranceDoor->SetOpen(PillowStarsDoorway::EntryOpenFraction * FMath::SmoothStep(UnlatchSeconds, OpenSeconds, Arrival.Elapsed));
        if (PreviousElapsed < UnlatchSeconds && Arrival.Elapsed >= UnlatchSeconds)
        {
            PlayArrivalSound(DoorAudio, DoorOpenSound, EntranceDoor->GetHandleLocation());
        }
        if (Arrival.Elapsed < ReachSeconds)
        {
            const double Reach = FMath::SmoothStep(0.0, 0.34, Arrival.Elapsed)
                * (1.0 - FMath::SmoothStep(0.54, 0.84, Arrival.Elapsed));
            Companion->SetDoorEntranceFrame(Arrival.FloorPose, 0.0, 0.0, Reach, 0.0, EntranceDoor->GetHandleLocation());
            return;
        }
    }

    const double PreviousPhaseSeconds = Arrival.PhaseSeconds;
    Arrival.PhaseSeconds += Step;
    const auto ChangePhase = [&Arrival](EPhase Phase)
    {
        Arrival.Phase = Phase;
        Arrival.PhaseSeconds = 0.0;
        Arrival.Speed = 0.0;
        if (Phase == EPhase::Walk)
        {
            Arrival.WalkStartTravel = Arrival.Travel;
        }
    };
    const auto FinishWalk = [this, &Arrival](bool bSit)
    {
        Arrival.bWalking = false;
        RequestPanelRefresh();
        if (bSit)
        {
            Companion->BeginArrivalSit(Arrival.Seat.GetValue(), CurrentBedOccluder);
            Purr->SetWorldLocation(Arrival.Seat->GetLocation());
            StartTrack(Purr, true);
            DeferCompanionRest();
        }
        else
        {
            Companion->FinishEntranceStanding();
        }
        UE_LOG(LogPillowArrival, Display, TEXT("Doorway walk ended (%s)."), bSit ? TEXT("bedside") : TEXT("standing"));
    };

    if (Arrival.Phase == EPhase::SettleDoor)
    {
        // Plant the last step and pull the latch edge. Release it once the leaf can swing shut on its own.
        const double ReachTime = Arrival.PhaseSeconds - PlantSeconds;
        const double ClosingTime = ReachTime - ClosingReachSeconds;
        const double Swing = FMath::SmoothStep(0.0, CloseSeconds, ClosingTime);
        EntranceDoor->SetOpen(PillowStarsDoorway::EntryOpenFraction * (1.0 - Swing));
        const double Reach = FMath::SmoothStep(0.0, ClosingReachSeconds, ReachTime)
            * (1.0 - FMath::SmoothStep(PillowStarsDoorway::HandDrivenClosingFraction, 0.34, Swing));
        const double Plant = FMath::Min(Arrival.PhaseSeconds / PlantSeconds, 0.99999);
        PlayArrivalFootstep(Companion->SetDoorEntranceFrame(Arrival.FloorPose, Plant, 0.42, Reach, 0.0,
            EntranceDoor->GetClosingPalm(), true, Arrival.FloorPose, true));
        if (PreviousPhaseSeconds < CloseCuePhase && Arrival.PhaseSeconds >= CloseCuePhase)
        {
            PlayArrivalSound(DoorAudio, DoorCloseSound, EntranceDoor->GetHandleLocation());
        }
        if (ClosingTime >= CloseSeconds)
        {
            Companion->SetDoorEntranceFrame(Arrival.FloorPose, 0.0, 0.0, 0.0, 0.0);
            ChangePhase(EPhase::FacePlayer);
        }
    }
    else if (Arrival.Phase == EPhase::FacePlayer)
    {
        const FPillowStarsDoorway& Door = *Arrival.Door;
        const TOptional<double> Facing = NearbyGreetingYaw(Arrival.FloorPose, Viewer, Unit);
        const bool bCanGreet = !IsDrowsy() && !Bedtime.bGuiding && CompanionPreferences.Pace != EPillowCompanionPace::Quiet
            && Facing.IsSet() && ((Viewer - Door.Threshold) | Door.Inward) > 0.0
            && FMath::Abs(FMath::FindDeltaAngleDegrees(Door.Inward.Rotation().Yaw, *Facing)) <= GreetingConeDegrees
            && PillowStarsDoorway::IsDoorVisibleThroughHall(Door, Viewer);
        if (AdvanceGroundedTurn(Step, Facing.Get(0.0), bCanGreet))
        {
            const bool bFacesViewer = bCanGreet
                && FMath::Abs(FMath::FindDeltaAngleDegrees(Arrival.FloorPose.Rotator().Yaw, *Facing)) < GreetingAlignmentDegrees;
            ChangePhase(bFacesViewer ? EPhase::Greet : EPhase::FaceRoom);
        }
    }
    else if (Arrival.Phase == EPhase::Greet)
    {
        const double Wave = FMath::SmoothStep(0.05, 0.23, Arrival.PhaseSeconds)
            * (1.0 - FMath::SmoothStep(0.53, GreetingSeconds, Arrival.PhaseSeconds));
        Companion->SetDoorEntranceFrame(Arrival.FloorPose, 0.0, 0.0, 0.0, Wave * 0.72);
        if (Arrival.PhaseSeconds >= GreetingSeconds)
        {
            ChangePhase(EPhase::FaceRoom);
        }
    }
    else if (Arrival.Phase == EPhase::FaceRoom || Arrival.Phase == EPhase::FaceBed)
    {
        const bool bFaceBed = Arrival.Phase == EPhase::FaceBed;
        if (!bFaceBed && Arrival.Path.Length <= Arrival.Travel + UE_SMALL_NUMBER)
        {
            FinishWalk(false);
            return;
        }
        FVector Segment;
        const FVector Ahead = Arrival.Path.Sample(Arrival.Travel + 18.0 * Unit, Segment);
        const FVector Facing = (Ahead - Arrival.FloorPose.GetLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, Segment);
        const double TargetYaw = bFaceBed ? Arrival.Seat->Rotator().Yaw : Facing.Rotation().Yaw;
        if (AdvanceGroundedTurn(Step, TargetYaw))
        {
            if (bFaceBed)
            {
                FinishWalk(true);
            }
            else
            {
                ChangePhase(EPhase::Walk);
            }
        }
    }
    else
    {
        const bool bCrossing = Arrival.Phase == EPhase::CrossThreshold;
        const double StopAt = bCrossing ? Arrival.Path.ThresholdDistance : Arrival.Path.Length;
        const double Remaining = FMath::Max(0.0, StopAt - Arrival.Travel);
        FVector Facing = Arrival.FloorPose.GetUnitAxis(EAxis::X);
        const FVector LookAhead = Arrival.Path.Sample(FMath::Min(Arrival.Travel + 34.0 * Unit, StopAt), Facing);
        const FVector Look = (LookAhead - Arrival.FloorPose.GetLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, Facing);
        const double CornerSpeed = Arrival.Path.CornerSpeed(Arrival.Travel, Unit, WalkSpeed, WalkAcceleration * 0.8);
        const double BrakingSpeed = PillowMotion::BrakingSpeed(Remaining / Unit, WalkSpeed);
        // Slow down ahead of a stationary viewer. Retain the final step sweep
        // below for a person moving suddenly into the route.
        const double Horizon = FMath::Min(Remaining, 40.0 * Unit);
        const double Gap = Arrival.Path.ViewerDistance(Arrival.Travel, Horizon, Viewer,
            PillowStarsDoorway::ArrivalViewerClearanceCm * Unit);
        const double YieldSpeed = Gap < Horizon
            ? FMath::Sqrt(2.0 * WalkAcceleration * 0.72 * FMath::Max(0.0, Gap / Unit - 1.0)) : WalkSpeed;
        const double WishSpeed = FMath::Min3(CornerSpeed, BrakingSpeed, YieldSpeed);
        Arrival.Speed = FMath::FInterpConstantTo(Arrival.Speed, WishSpeed, Step, WalkAcceleration);

        const double NextTravel = FMath::Min(Arrival.Travel + Arrival.Speed * Unit * Step, StopAt);
        const FVector Next = Arrival.Path.Sample(NextTravel, Facing);
        const bool bBlocked = PillowStarsDoorway::IsViewerBlockingStep(Arrival.FloorPose.GetLocation(), Next, Viewer,
            PillowStarsDoorway::ArrivalViewerClearanceCm * Unit);
        if (bBlocked)
        {
            Arrival.Speed = 0.0;
        }
        else
        {
            Arrival.Travel = NextTravel;
            const FVector HeadingAhead = Arrival.Path.Sample(FMath::Min(Arrival.Travel + 12.0 * Unit, StopAt), Facing);
            const FVector HeadingDirection = (HeadingAhead - Next).GetSafeNormal2D(UE_SMALL_NUMBER, Facing);
            const FRotator Heading = FMath::RInterpConstantTo(Arrival.FloorPose.Rotator(), HeadingDirection.Rotation(), Step, 115.0);
            Arrival.FloorPose = FTransform(Heading, Next);
        }
        double LookTurn = FMath::FindDeltaAngleDegrees(Arrival.FloorPose.Rotator().Yaw, Look.Rotation().Yaw);
        if (!bCrossing && Arrival.Seat.IsSet() && !bBlocked)
        {
            // Find the seat on the last stride, before the shoes change heading.
            const double ToSeat = FMath::FindDeltaAngleDegrees(Arrival.FloorPose.Rotator().Yaw, Arrival.Seat->Rotator().Yaw);
            const double Anticipate = 1.0 - FMath::SmoothStep(4.0, 37.0, Remaining / Unit);
            LookTurn = FMath::Lerp(LookTurn, FMath::Clamp(ToSeat, -46.0, 46.0), Anticipate);
        }
        PlayArrivalFootstep(Companion->SetDoorWalkFrame(Arrival.FloorPose, (Arrival.Travel - Arrival.WalkStartTravel) / Unit,
            Arrival.Speed / CornerSpeed, LookTurn));

        if (Arrival.Travel >= StopAt - UE_SMALL_NUMBER)
        {
            if (bCrossing)
            {
                ChangePhase(EPhase::SettleDoor);
            }
            else if (Arrival.Seat.IsSet())
            {
                ChangePhase(EPhase::FaceBed);
            }
            else
            {
                FinishWalk(false);
            }
        }
    }
}

bool APillowStarsPawn::AdvanceGroundedTurn(double DeltaSeconds, double TargetYaw, bool bClearToTurn)
{
    FDoorArrival& Arrival = DoorArrival;
    FDoorArrival::FTurn& Turn = Arrival.Turn;
    if (Turn.Steps == 0)
    {
        const double StartYaw = Arrival.FloorPose.Rotator().Yaw;
        const double Angle = FMath::FindDeltaAngleDegrees(StartYaw, TargetYaw);
        if (!bClearToTurn || FMath::Abs(Angle) < 8.0)
        {
            return true;
        }
        Turn = {StartYaw, Angle, 0.0, FMath::CeilToInt32(FMath::Abs(Angle) / MaxTurnStepDegrees)};
    }

    // Once a foot lifts, finish that plant even if the player moves within reach.
    const double EndStep = bClearToTurn ? Turn.Steps : FMath::CeilToDouble(FMath::Max(0.0, Turn.Time / TurnStepSeconds - UE_SMALL_NUMBER));
    const double EndTime = EndStep * TurnStepSeconds;
    Turn.Time = FMath::Min(Turn.Time + DeltaSeconds, EndTime);
    const double Progress = Turn.Time / TurnStepSeconds;
    const double Step = FMath::Clamp(Progress, 0.0, FMath::Max(0.0, EndStep - 0.00001));
    const double WholeStep = FMath::FloorToDouble(Step);
    const auto RotationAt = [&Turn](double StepPosition)
    {
        return FRotator(0.0, Turn.StartYaw + Turn.Angle * StepPosition / Turn.Steps, 0.0);
    };
    // Carry angular velocity across the intermediate foot plants. Only the
    // first lift and last landing come to a full stop.
    const double BodyStep = WholeStep + FMath::CubicInterp(0.0, WholeStep > 0.0 ? 0.94 : 0.0,
        1.0, WholeStep + 1.0 < EndStep ? 0.94 : 0.0, FMath::Clamp(Progress - WholeStep, 0.0, 1.0));
    Arrival.FloorPose.SetRotation(RotationAt(BodyStep).Quaternion());
    // Each landing slightly anticipates the next weight transfer.
    const FTransform FootTarget(RotationAt(FMath::Min(WholeStep + 1.32, EndStep)), Arrival.FloorPose.GetLocation());
    const double RemainingTurn = Turn.Angle * (EndStep - BodyStep) / Turn.Steps;
    PlayArrivalFootstep(Companion->SetDoorEntranceFrame(Arrival.FloorPose, Step, 0.42, 0.0, 0.0, {}, true,
        FootTarget, false, RemainingTurn));
    if (Turn.Time < EndTime)
    {
        return false;
    }

    Companion->SetDoorEntranceFrame(Arrival.FloorPose, 0.0, 0.0, 0.0, 0.0);
    Arrival.FloorPose.SetRotation(Companion->GetComponentQuat());
    Turn = {};
    return true;
}

void APillowStarsPawn::CancelDoorArrival()
{
    if (DoorAudio)
    {
        DoorAudio->Stop();
    }
    if (FootstepAudio)
    {
        FootstepAudio->Stop();
    }
    DoorArrival = {};
    EntranceDoor->Hide();
    bCompanionSleepingAudio = false;
}

void APillowStarsPawn::DeferCompanionRest()
{
    Companion->DeferAutonomousRest();
}

void APillowStarsPawn::AdvanceEvening(float Step, const FVector& Viewer, bool bQuiet)
{
    if (!bCompanion) { return; }
    using EAction = EPillowEveningAction;
    using EBed = EPillowCompanionBedAction;
    FPillowEveningContext Context;
    Context.Avatar = SelectedAvatar;
    Context.GuestAvatar = GuestAvatar;
    Context.bHasGuest = Guest != nullptr;
    Context.Scene = SkyBrightness > 0.0f ? Scene : EPillowScene::Night;
    Context.Brightness = Brightness;
    Context.bSeated = !Companion->IsLyingDown() && !Companion->IsStanding() && !Companion->IsEntering();
    Context.bReading = Companion->GetBedAction() == EBed::Read;
    Context.bSleeping = Companion->GetBedAction() == EBed::Sleep || Companion->GetBedAction() == EBed::Settling;
    Context.bYawning = Companion->IsYawning();
    Context.bPrimaryBusy = Companion->IsEveningBusy() || CompanionDialogue->GetLine() != EPillowCompanionLine::None;
    Context.bGuestBusy = Guest && (GuestWalk.IsMoving() || Guest->IsEveningBusy()
        || GuestDialogue->GetLine() != EPillowCompanionLine::None);
    Context.bQuiet = bQuiet || Companion->IsEntering() || Companion->IsTransitioningPose();
    FVector Glow;
    if (FollowedLight != INDEX_NONE)
    {
        bool bWatching = false;
        if (!Context.bQuiet && FollowedScene == Context.Scene && Atmosphere->GetEveningLight(FollowedLight, Glow))
        {
            bWatching = Companion->FollowEveningLight(Glow);
            if (Guest) { bWatching |= Guest->FollowEveningLight(Glow); }
        }
        if (!bWatching) { FollowedLight = INDEX_NONE; }
    }
    const auto Beat = Evening.Advance(FMath::Min(Step, 0.1f), Context);
    if (!Beat || (Beat->bGuest && !Guest)) { return; }
    auto* Person = Beat->bGuest ? Guest.Get() : Companion.Get();
    auto* Other = Beat->bGuest ? Companion.Get() : Guest.Get();
    auto* Bubble = Beat->bGuest ? GuestDialogue.Get() : CompanionDialogue.Get();
    EAction Action = Beat->Action;
    if (Action == EAction::Stroll)
    {
        if (Guest && GuestWalk.TryStroll(*Guest, Viewer, SceneScan->GetObstacles())) { return; }
        Action = EAction::LookAround;
    }
    // Both take a bearing on the same patch of sky, independent of head tracking.
    const double Unit = GetWorldSettings()->WorldToMeters * 0.01;
    FVector Focus = CurrentSeatedPose.TransformPositionNoScale(FVector(410.0, 45.0, 320.0) * Unit);
    if (Action == EAction::WatchGlow)
    {
        if (FollowedLight == INDEX_NONE)
        {
            FollowedScene = Context.Scene;
            FollowedLight = Atmosphere->FindEveningLight(CurrentSeatedPose.GetLocation() + FVector::UpVector * (74.0 * Unit),
                CurrentSeatedPose.GetUnitAxis(EAxis::X));
        }
        if (!Atmosphere->GetEveningLight(FollowedLight, Focus)) { Action = EAction::LookAround; }
    }
    if (Action == EAction::LookAtFriend && (!Other || !Other->GetActionAnchor(Focus))) { return; }
    if (Beat->bGuest && (Action == EAction::LookAtFriend || Action == EAction::LookUp || Action == EAction::WatchGlow))
    {
        const FVector Direction = (Focus - Guest->GetComponentLocation()).GetSafeNormal2D();
        if ((Direction | Guest->GetForwardVector()) < 0.74) { GuestWalk.Face(Focus); }
    }
    Person->ReactToEvening(Action, Beat->Duration, Focus);
    if (!Beat->Message.IsEmpty()) { Bubble->Say(Beat->Message); }
}

void APillowStarsPawn::AdvanceCompanionInteraction(float DeltaSeconds, const FVector& Viewer, bool bViewValid,
    const FVector& HeadForward, const FVector& HeadUp)
{
    const FVector Up = HeadUp.IsNearlyZero() ? View->GetUpVector() : HeadUp;
    const bool bPlacing = IsPlacingCompanion();
    const bool bConversing = bViewValid && !bEnding && !bPlacing && CompanionDialogue->IsConversing();
    const bool bUsingPanel = CompanionPreferences.Pace == EPillowCompanionPace::Gradual && Panel->IsVisible();
    const bool bUserInteracting = bEnding || bPlacing || bConversing || bPanelPressActive || bCompanionPressActive
        || bDragging || bUsingPanel;
    if (bViewValid && !bEnding)
    {
        AdvanceDoorArrival(DeltaSeconds, Viewer);
    }
    else if (!bViewValid)
    {
        DeferCompanionRest();
    }
    const bool bQuiet = bEnding || Bedtime.bGuiding || NightLightGain < 1.0f || NightGain < 1.0f;
    const EPillowCompanionRoutine Routine = IsDrowsy() ? EPillowCompanionRoutine::Drowsy
        : (bQuiet ? EPillowCompanionRoutine::Quiet : EPillowCompanionRoutine::Normal);
    const bool bAllowSleepTurn = !bEnding && !Bedtime.bGuiding && (TimerDeadline <= 0.0
        || TimerDeadline - FPlatformTime::Seconds() > WindDown.FadeSeconds);
    Companion->SetActivityContext(CurrentMattress, bUserInteracting, CompanionVolume(), bConversing,
        HeadForward.IsNearlyZero() ? View->GetForwardVector() : HeadForward, Routine, bAllowSleepTurn);
    const auto Busy = [](const FHandInput& Hand) { return Hand.Trigger.bDown || Hand.Grip.bDown || Hand.bPinchDown; };
    const bool bGuestTalking = GuestDialogue && GuestDialogue->IsConversing();
    const bool bUnoccupied = bViewValid && bCompanion && !bUserInteracting && !bGuestTalking
        && CapturedHand == INDEX_NONE && !Busy(HandInputs[0]) && !Busy(HandInputs[1]) && !IsWaitingForRoom();
    const bool bFreeToReply = bUnoccupied && !Panel->IsVisible();
    const bool bStill = Routine != EPillowCompanionRoutine::Normal || CompanionPreferences.Pace == EPillowCompanionPace::Quiet;
    if (Guest)
    {
        const FVector Forward = HeadForward.IsNearlyZero() ? View->GetForwardVector() : HeadForward;
        Guest->SetPace(CompanionPreferences.Pace);
        Guest->SetActivityContext({}, bUserInteracting, CompanionVolume(), bGuestTalking, Forward, Routine, false);
        // A small angular dead band keeps a single greeting addressed to one person.
        FVector A, B;
        if (GuestWalk.IsMoving() || !bViewValid || !Guest->GetActionAnchor(B)) { bAddressGuest = false; }
        else if (!Companion->GetActionAnchor(A) || Companion->IsLyingDown()) { bAddressGuest = true; }
        else
        {
            const double Bias = Forward | ((B - Viewer).GetSafeNormal() - (A - Viewer).GetSafeNormal());
            if (FMath::Abs(Bias) > 0.014) { bAddressGuest = Bias > 0.0; }
        }
        Guest->AdvanceSocialExchange(DeltaSeconds, Viewer, HandInputs[0].SocialPalm, HandInputs[1].SocialPalm,
            *GuestDialogue, bFreeToReply && bAddressGuest);
    }
    Companion->AdvanceSocialExchange(DeltaSeconds, Viewer, HandInputs[0].SocialPalm, HandInputs[1].SocialPalm,
        *CompanionDialogue, bFreeToReply && !bAddressGuest);
    AdvanceEvening(DeltaSeconds, Viewer, bStill || !bUnoccupied);
    if (Guest)
    {
        if (bViewValid)
        {
            const bool bSleeping = Companion->GetBedAction() == EPillowCompanionBedAction::Sleep;
            const bool bStop = bStill || bUserInteracting || bGuestTalking
                || (!Guest->IsStanding() && (bSleeping || Brightness <= 0.28f));
            GuestWalk.Advance(*Guest, DeltaSeconds, Viewer, bStop);
            if (!bStop && !bSleeping && Brightness > 0.28f) { PlayArrivalFootstep(GuestWalk.GetFootfall()); }
        }
        const bool bShow = bViewValid && !bEnding && !bPlacing;
        Guest->SetDialogueExpression(bShow ? GuestDialogue.Get() : nullptr);
        Guest->Advance(DeltaSeconds, Viewer, bViewValid, Up);
        FVector Anchor = FVector::ZeroVector;
        const bool bTarget = bShow && Guest->GetActionAnchor(Anchor);
        GuestDialogue->Advance(DeltaSeconds, Anchor, Viewer, bTarget);
    }
    Companion->SetDialogueExpression(bViewValid && !bEnding && !bPlacing ? CompanionDialogue.Get() : nullptr);
    Companion->Advance(DeltaSeconds, Viewer, bViewValid, Up);
    // One listener and one close-up source. A standing visitor never doubles it.
    const float CareVolume = CompanionVolume();
    if (bUnoccupied && CompanionPreferences.bASMR && Routine == EPillowCompanionRoutine::Normal
        && CareVolume > UE_KINDA_SMALL_NUMBER)
    {
        const FVector Right = HeadForward.IsNearlyZero() ? View->GetRightVector() : (Up ^ HeadForward).GetSafeNormal();
        const FPillowCareSound Cue = Companion->SampleCareSound(Viewer, Right);
        CareAudio->Update(CareVolume, Cue.Pan, Cue.Hair, Cue.Cloth, Cue.Breath, Cue.Heart);
    }
    else { CareAudio->Clear(); }
    FVector Head;
    const bool bDialogueTarget = bViewValid && bCompanion && !bEnding && !bPlacing && Companion->GetActionAnchor(Head);
    const bool bInvited = Companion->ConsumeSeatInvitation();
    if (bDialogueTarget && Routine != EPillowCompanionRoutine::Quiet)
    {
        const bool bHasRestSurface = !bBedTooSmallForLying && (CurrentMattress.IsValid() || CurrentLyingPose.IsSet());
        switch (Companion->ConsumeRestCue(bHasRestSurface))
        {
        case EPillowCompanionRestCue::WindDown:
            CompanionDialogue->Say(NSLOCTEXT("PillowStarsCompanionDialogue", "WindDown", "慢慢放松，我陪你"),
                EPillowCompanionLine::WindDown);
            break;
        case EPillowCompanionRestCue::LieOnSide:
            RequestCompanionPose(EPillowCompanionPose::Side);
            break;
        case EPillowCompanionRestCue::ReadInBed:
            RequestCompanionPose(EPillowCompanionPose::Prone);
            break;
        default:
            if (bInvited && Routine == EPillowCompanionRoutine::Normal)
            {
                CompanionDialogue->Say(NSLOCTEXT("PillowStarsCompanionDialogue", "SeatInvitation", "坐我旁边吧"),
                    EPillowCompanionLine::Invitation);
            }
            break;
        }
    }
    CompanionDialogue->Advance(DeltaSeconds, bDialogueTarget ? Head : FVector::ZeroVector, Viewer, bDialogueTarget);
    if (bCompanion && !bEnding)
    {
        const bool bSleeping = Companion->GetBedAction() == EPillowCompanionBedAction::Sleep;
        if (bSleeping != bCompanionSleepingAudio)
        {
            bCompanionSleepingAudio = bSleeping;
            StartTrack(Purr, !bSleeping);
        }
    }
}

APillowStarsPawn::FCompanionHit APillowStarsPawn::TraceCompanion(const FVector& Origin, const FVector& Direction,
    double MaxDistance) const
{
    FCompanionHit Hit;
    if (!bCompanion || !bBedsideViewValid || bEnding || IsPlacingCompanion() || Companion->IsEntering())
    {
        return Hit;
    }
    const EPillowCompanionDirective Directive = CompanionDialogue->HitTest(Origin, Direction, Hit.Point);
    if (Directive != EPillowCompanionDirective::None && FVector::DistSquared(Origin, Hit.Point) <= FMath::Square(MaxDistance))
    {
        Hit.Directive = Directive;
        return Hit;
    }
    double Distance = 0.0;
    Hit.bBody = Companion->RayHit(Origin, Direction, Distance) && Distance <= FMath::Min(RayReach, MaxDistance);
    double GuestDistance = 0.0;
    if (Guest && !GuestWalk.IsMoving() && Guest->RayHit(Origin, Direction, GuestDistance)
        && GuestDistance <= FMath::Min(RayReach, MaxDistance) && (!Hit.bBody || GuestDistance < Distance))
    {
        Hit.bBody = Hit.bGuest = true;
        Distance = GuestDistance;
    }
    if (Hit.bBody)
    {
        Hit.Point = Origin + Direction * Distance;
    }
    return Hit;
}

void APillowStarsPawn::ReceiveCompanionDirective(EPillowCompanionDirective Directive)
{
    if (Directive == EPillowCompanionDirective::Dismiss)
    {
        CompanionDialogue->Dismiss();
        return;
    }
    DeferCompanionRest();
    if (Directive == EPillowCompanionDirective::Lap)
    {
        if (Companion->OfferLap())
        {
            CompanionDialogue->Dismiss();
            CompanionDialogue->Say(NSLOCTEXT("PillowStarsCompanionDialogue", "LapOffer", "靠在我膝上吧"), EPillowCompanionLine::Nod);
        }
        else { CompanionDialogue->Respond(Directive, false); }
        return;
    }
    if (Directive == EPillowCompanionDirective::Greet)
    {
        Companion->RequestGesture(EPillowCompanionGesture::Greet);
        CompanionDialogue->Respond(Directive, true);
        return;
    }
    if (Companion->IsStanding() || Companion->IsEntering())
    {
        CompanionDialogue->Respond(Directive, false);
        return;
    }
    const EPillowCompanionPose Current = Companion->GetCompanionPose();
    EPillowCompanionPose Target = EPillowCompanionPose::Seated;
    if (Directive == EPillowCompanionDirective::LieDown)
    {
        Target = Current == EPillowCompanionPose::Seated ? EPillowCompanionPose::Supine : Current;
    }
    else if (Directive == EPillowCompanionDirective::ChangePose)
    {
        Target = Current == EPillowCompanionPose::Side ? EPillowCompanionPose::Prone
            : (Current == EPillowCompanionPose::Prone ? EPillowCompanionPose::Supine : EPillowCompanionPose::Side);
    }
    RequestCompanionPose(Target);
    CompanionDialogue->Respond(Directive, Companion->GetCompanionPose() == Target || IsPlacingLyingPose());
}

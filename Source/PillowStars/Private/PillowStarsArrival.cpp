#include "PillowStarsGameMode.h"

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsEntranceDoor.h"
#include "PillowStarsOS6Reality.h"
#include "PillowStarsSceneScan.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

#if PLATFORM_ANDROID
#include "Engine/Engine.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPillowArrival, Log, All);

namespace
{
constexpr double ReachSeconds = 1.48;
constexpr double CloseSeconds = 1.30;
constexpr double RestDelay = 74.0;
constexpr double RayReach = 420.0;
}

void APillowStarsPawn::SummonCompanion()
{
    LeaveGoodnight();
    if (bCompanion || bAwaitingDoorSummon || !bBedsideViewValid)
    {
        return;
    }
    if (TryStartDoorArrival())
    {
        return;
    }
    if (bOS6Preview && bDeviceXR && !bSimulatorRoom && SceneScan->IsSupported())
    {
        SceneScan->RequestRoom();
        bAwaitingDoorSummon = SceneScan->IsBusy();
        if (bAwaitingDoorSummon)
        {
            Panel->RequestRenderUpdate();
            return;
        }
    }
    PlaceCompanionOrOpenBedside();
}

bool APillowStarsPawn::TryStartDoorArrival()
{
    const double WorldToMeters = GetWorldSettings()->WorldToMeters;
    const double Unit = WorldToMeters * 0.01;
    const FVector Eye = View->GetComponentLocation();
    FPillowStarsDoorway Door;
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
            PillowStarsOS6Reality::TryGetSimulatorDoorway(*Hmd, GEngine->XRSystem->GetTrackingToWorldTransform(),
                WorldToMeters, Door);
        }
#endif
    }
    else if (bOS6Preview)
    {
        SceneScan->TryGetDoor(Eye, Door);
    }
    if (!Door.IsValid())
    {
        return false;
    }

    FVector Seat;
    FVector Facing;
    FPillowStarsBedOccluder Bed;
    FPillowStarsBedOccluder Mattress;
    bool bHasSeat = false;
    const bool bSimulatorSeat = TryGetSimulatorBedSeat(Seat, Facing, &Bed, &Mattress);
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
    if (bSimulatorSeat && Bed.IsValid())
    {
        Obstacles.Add(Bed);
    }
    FDoorArrival Arrival;
    if (bHasSeat)
    {
        const FVector Feet = Seat + Facing.GetSafeNormal2D() * (32.0 * Unit);
        bHasSeat = Arrival.Path.Build(Door, Feet, Obstacles, Unit);
    }
    if (!bHasSeat && !Arrival.Path.Build(Door, {}, Obstacles, Unit))
    {
        UE_LOG(LogPillowArrival, Display, TEXT("The recognized doorway has no clear walking path into the room."));
        return false;
    }
    Arrival.FloorPose = FTransform(Door.Inward.Rotation(), Arrival.Path.Points[0]);
    if (!EntranceDoor->ShowAt(Door, Unit))
    {
        return false;
    }
    if (!Companion->BeginDoorEntrance(Arrival.FloorPose))
    {
        EntranceDoor->Hide();
        return false;
    }

    if (bHasSeat)
    {
        SetCompanionPlacement(Seat, Facing, Bed.IsValid() ? &Bed : nullptr, Mattress.IsValid() ? &Mattress : nullptr);
        Arrival.Seat = CurrentSeatedPose;
        if (bDeviceXR && !bSimulatorSeat && Bed.IsValid())
        {
            ActiveBedScanGeneration = SceneScan->GetGeneration();
        }
    }
    // Even an arrival with no bed uses the tracked room frame that located its door.
    bUsingXRBedSeat |= bDeviceXR;
#if PLATFORM_ANDROID
    if (bDeviceXR)
    {
        if (IOpenXRHMD* Hmd = GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr)
        {
            BedsideTrackingReference = {GEngine->XRSystem->GetTrackingToWorldTransform(),
                reinterpret_cast<UPTRINT>(Hmd->GetSession()), reinterpret_cast<UPTRINT>(Hmd->GetTrackingSpace())};
        }
    }
#endif
    bCompanion = true;
    bAwaitingDoorSummon = false;
    BedsidePlaneZ.Reset();
    Arrival.bWalking = true;
    Arrival.bShowDoor = true;
    DoorArrival = MoveTemp(Arrival);
    if (Panel->IsVisible())
    {
        TogglePanel();
    }
    UE_LOG(LogPillowArrival, Display, TEXT("Doorway arrival begins at %s (%s, path %.0f cm)."),
        *Door.Threshold.ToString(), bSimulatorRoom ? TEXT("calibrated room") : (bDeviceXR ? TEXT("semantic door") : TEXT("desktop")),
        DoorArrival.Path.Length / Unit);
    return true;
}

void APillowStarsPawn::AdvanceDoorArrival(float DeltaSeconds, const FVector& Viewer)
{
    if (!DoorArrival.bWalking && !DoorArrival.bShowDoor)
    {
        return;
    }
    FDoorArrival& Arrival = DoorArrival;
    const double Unit = GetWorldSettings()->WorldToMeters * 0.01;
    const double Step = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, 0.05);
    Arrival.Elapsed += Step;

    if (Arrival.bWalking && Arrival.Elapsed < ReachSeconds)
    {
        const double Open = FMath::SmoothStep(0.27, ReachSeconds - 0.04, Arrival.Elapsed);
        const double Reach = FMath::SmoothStep(0.0, 0.28, Arrival.Elapsed)
            * (1.0 - FMath::SmoothStep(0.72, ReachSeconds, Arrival.Elapsed));
        EntranceDoor->SetOpen(Open);
        Companion->SetDoorEntranceFrame(Arrival.FloorPose, 0.0, 0.0, Reach, 0.0, EntranceDoor->GetHandleLocation());
        return;
    }

    if (Arrival.bWalking)
    {
        const double Remaining = Arrival.Path.Length - Arrival.Travel;
        const double Pace = (0.38 + 0.62 * FMath::SmoothStep(ReachSeconds, ReachSeconds + 0.46, Arrival.Elapsed))
            * (0.26 + 0.74 * FMath::SmoothStep(0.0, 46.0 * Unit, Remaining));
        const double NextTravel = FMath::Min(Arrival.Travel + 107.0 * Unit * Step * Pace, Arrival.Path.Length);
        FVector Facing = Arrival.FloorPose.GetUnitAxis(EAxis::X);
        const FVector Next = Arrival.Path.Sample(NextTravel, Facing);
        const double CurrentViewerDistance = FVector::Dist2D(Arrival.FloorPose.GetLocation(), Viewer);
        const double NextViewerDistance = FVector::Dist2D(Next, Viewer);
        const bool bBlocked = NextViewerDistance < 44.0 * Unit && NextViewerDistance < CurrentViewerDistance;
        const bool bInside = Arrival.Travel >= Arrival.Path.ThresholdDistance;
        Arrival.BlockedTime = bBlocked ? Arrival.BlockedTime + Step : 0.0;
        const bool bStopBeforeViewer = bInside && Arrival.BlockedTime > 2.8;
        if (!bBlocked)
        {
            Arrival.Travel = NextTravel;
            const bool bFinishing = Arrival.Seat.IsSet() && Remaining < 46.0 * Unit;
            const FVector Look = bFinishing ? Arrival.Seat->GetUnitAxis(EAxis::X) : Facing;
            const FRotator Turn = FMath::RInterpConstantTo(Arrival.FloorPose.Rotator(), Look.Rotation(), Step, 185.0);
            Arrival.FloorPose = FTransform(Turn, Next);
        }
        const double Wave = FMath::SmoothStep(0.28, 0.64, Arrival.Elapsed - ReachSeconds)
            * (1.0 - FMath::SmoothStep(1.36, 2.22, Arrival.Elapsed - ReachSeconds));
        Companion->SetDoorEntranceFrame(Arrival.FloorPose, Arrival.Travel / Unit, bBlocked ? 0.0 : Pace, 0.0, Wave);
        if (Arrival.Travel >= Arrival.Path.Length - UE_SMALL_NUMBER || bStopBeforeViewer)
        {
            Arrival.bWalking = false;
            if (Arrival.Seat.IsSet() && !bStopBeforeViewer)
            {
                Companion->BeginArrivalSit(Arrival.Seat.GetValue(), CurrentBedOccluder);
                Purr->SetWorldLocation(Arrival.Seat->GetLocation());
                StartTrack(Purr, true);
                RestOpportunityAt = GetWorld()->GetTimeSeconds() + RestDelay;
            }
            else
            {
                Companion->FinishEntranceStanding();
            }
            UE_LOG(LogPillowArrival, Display, TEXT("Doorway walk ended at %s (%s)."), *Arrival.FloorPose.GetLocation().ToString(),
                Arrival.Seat.IsSet() && !bStopBeforeViewer ? TEXT("bedside") : TEXT("standing"));
        }
    }

    if (Arrival.bShowDoor)
    {
        if (Arrival.Travel >= Arrival.Path.ThresholdDistance || !Arrival.bWalking)
        {
            Arrival.CloseTime += Step;
        }
        EntranceDoor->SetOpen(1.0 - FMath::SmoothStep(0.12, CloseSeconds, Arrival.CloseTime));
        if (Arrival.CloseTime >= CloseSeconds + 0.16)
        {
            EntranceDoor->Hide();
            Arrival.bShowDoor = false;
        }
    }
}

void APillowStarsPawn::CancelDoorArrival()
{
    DoorArrival = {};
    EntranceDoor->Hide();
    bAwaitingDoorSummon = false;
    RestOpportunityAt = 0.0;
}

void APillowStarsPawn::AdvanceCompanionInteraction(float DeltaSeconds, const FVector& Viewer, bool bViewValid)
{
    if (bViewValid && !bEnding)
    {
        AdvanceDoorArrival(DeltaSeconds, Viewer);
    }
    Companion->Advance(DeltaSeconds, Viewer, bViewValid);
    FVector Head;
    const bool bDialogueTarget = bViewValid && bCompanion && !bEnding && !IsPlacingCompanion() && Companion->GetActionAnchor(Head);
    CompanionDialogue->Advance(DeltaSeconds, bDialogueTarget ? Head : FVector::ZeroVector, Viewer, bDialogueTarget);
    if (RestOpportunityAt > 0.0 && GetWorld()->GetTimeSeconds() >= RestOpportunityAt && bDialogueTarget
        && CurrentMattress.IsValid() && !Companion->IsStanding() && !Companion->IsLyingDown()
        && !Companion->IsTransitioningPose() && !CompanionDialogue->HasChoices())
    {
        RestOpportunityAt = 0.0;
        RequestCompanionPose(EPillowCompanionPose::Side);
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
    RestOpportunityAt = GetWorld()->GetTimeSeconds() + RestDelay;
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

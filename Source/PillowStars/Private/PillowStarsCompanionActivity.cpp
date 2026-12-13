#include "PillowStarsCompanion.h"

#include "PillowStarsCompanionProps.h"
#include "PillowStarsBedPosePlacement.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogPillowCompanionActivity, Log, All);

namespace
{
constexpr float MaxActivityStep = 1.0f / 15.0f;
constexpr float MaxQuietSampleSeconds = 0.25f;
constexpr float ReadingStartSeconds = 1.1f;
constexpr float ReadingEndSeconds = 24.0f;
constexpr float SleepAfterReadingSeconds = 34.0f;
constexpr float DimBedtime = 0.28f;
constexpr float WindDownCueAt = 10.0f;
constexpr float ReclineAt = 24.0f;
constexpr float SleepAfterQuietSeconds = 12.0f;
constexpr float DrowsySettleSeconds = 1.65f;
constexpr float QuietPositionCm = 8.0f;
constexpr float QuietHeadingDot = 0.966f;

float GestureDuration(EPillowCompanionGesture Gesture)
{
    switch (Gesture)
    {
    case EPillowCompanionGesture::Invite: return 3.7f;
    case EPillowCompanionGesture::Yawn: return 3.6f;
    case EPillowCompanionGesture::Thanks: return 2.45f;
    default: return 2.2f;
    }
}
}

void UPillowStarsCompanion::SetActivityContext(const FPillowStarsBedOccluder& Mattress, bool bInteracting, float Volume,
    bool bAddressed, const FVector& ViewDirection, EPillowCompanionRoutine InRoutine, bool bAllowSleepTurn)
{
    ActivityMattress = Mattress;
    bSleepTurnAllowed = bAllowSleepTurn;
    bUserInteracting = bInteracting;
    bConversing = bAddressed;
    if (Routine != InRoutine)
    {
        Routine = InRoutine;
        bDrowsyPoseChosen = false;
        bAnnounceSeatInvitation = false;
        DeferAutonomousRest();
    }
    ActivityViewDirection = ViewDirection.GetSafeNormal();
    ActivityVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
}

void UPillowStarsCompanion::DeferAutonomousRest()
{
    QuietTime = 0.0f;
    QuietViewerAnchor.Reset();
    bReclineRequested = false;
}

EPillowCompanionRestCue UPillowStarsCompanion::ConsumeRestCue(bool bCanRecline)
{
    if (!bAutonomous || bResting || bEntering || bStanding || IsTransitioningPose() || Routine == EPillowCompanionRoutine::Quiet
        || CurrentPose != EPillowCompanionPose::Seated || bUserInteracting || bConversing)
    {
        return EPillowCompanionRestCue::None;
    }
    if (Routine == EPillowCompanionRoutine::Drowsy)
    {
        // An explicit request may never open the placement UI or override a later request to sit.
        if (bCanRecline && !bReclineRequested && !bDrowsyPoseChosen && !ActiveGesture && QuietTime >= DrowsySettleSeconds)
        {
            bReclineRequested = true;
            return EPillowCompanionRestCue::LieOnSide;
        }
        return EPillowCompanionRestCue::None;
    }
    if (RoomBrightness <= DimBedtime && QuietTime >= WindDownCueAt && !bWindDownAnnounced
        && (!bCanRecline || QuietTime < ReclineAt - 5.0f))
    {
        bWindDownAnnounced = true;
        return EPillowCompanionRestCue::WindDown;
    }
    // Lighting determines whether she can read, not how long the viewer must wait.
    if (bCanRecline && !bReclineRequested && QuietTime >= ReclineAt)
    {
        bReclineRequested = true;
        return RoomBrightness <= DimBedtime ? EPillowCompanionRestCue::LieOnSide : EPillowCompanionRestCue::ReadInBed;
    }
    return EPillowCompanionRestCue::None;
}

bool UPillowStarsCompanion::ConsumeSeatInvitation()
{
    const bool bInvited = bAnnounceSeatInvitation;
    bAnnounceSeatInvitation = false;
    return bInvited;
}

void UPillowStarsCompanion::ResetActivity()
{
    BedActivityTime = 0.0f;
    SleepStillTime = 0.0f;
    NextSleepTurn = SleepRandom.FRandRange(75.0f, 130.0f);
    bSleepTurning = false;
    DeferAutonomousRest();
    bWindDownAnnounced = false;
    bDrowsyPoseChosen = false;
    BedAction = EPillowCompanionBedAction::None;
    SmileWeight = SmileTarget = 0.0f;
    RelaxWeight = BrowWeight = 0.0f;
    ThanksCooldown = YawnCooldown = 0.0f;
    BlinkAge = 1.0f;
    NextBlink = ExpressionRandom.FRandRange(3.8f, 6.2f);
    bSecondBlink = false;
    ActiveGesture.Reset();
    GestureTime = 0.0f;
    GestureCooldown = GestureRandom.FRandRange(14.0f, 22.0f);
    ApproachGlanceCooldown = InvitationCooldown = GlanceRemaining = 0.0f;
    GlanceTarget = FRotator::ZeroRotator;
    bWasConversing = bUserNearby = bAnnounceSeatInvitation = bLookingAtRoom = false;
    InvitationPoint = FVector::ZeroVector;
    if (MotionRig)
    {
        MotionRig->ActivityPose = {};
        MotionRig->ClearMorphTargets();
        for (FFaceControl& Control : FaceControls) { Control.Applied = -1.0f; }
    }
    if (ActivityProps)
    {
        ActivityProps->Clear();
    }
}

void UPillowStarsCompanion::AdvanceQuietTime(float Step, const FVector& Viewer, bool bInterrupted)
{
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    const bool bDrowsy = Routine == EPillowCompanionRoutine::Drowsy;
    if (!bAutonomous || bEntering || bStanding || bResting || IsTransitioningPose() || bInterrupted
        || (!bDrowsy && FVector::DistSquared(Viewer, GetComponentLocation()) > FMath::Square(270.0 * Unit)))
    {
        DeferAutonomousRest();
        return;
    }
    // A deliberate wind-down survives rolling over. Only use head motion to infer normal idle time.
    if (!bDrowsy && (!QuietViewerAnchor || FVector::DistSquared(Viewer, *QuietViewerAnchor) > FMath::Square(QuietPositionCm * Unit)
        || (!ActivityViewDirection.IsNearlyZero() && (ActivityViewDirection | QuietViewDirection) < QuietHeadingDot)))
    {
        QuietViewerAnchor = Viewer;
        QuietViewDirection = ActivityViewDirection;
        QuietTime = 0.0f;
        return;
    }
    QuietTime = FMath::Min(QuietTime + Step, SleepAfterReadingSeconds);
}

TOptional<FVector> UPillowStarsCompanion::FindInvitationPoint(const FVector& Viewer) const
{
    if (!ActivityMattress.IsValid())
    {
        return {};
    }
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    const FVector Outward = ActivityMattress.Outward.GetSafeNormal2D();
    const FVector Across = FVector::UpVector.Cross(Outward);
    const FVector Right = GetRightVector().GetSafeNormal2D();
    const FVector Seat = GetComponentLocation();
    const double NearSide = (Viewer - Seat | Right) >= 0.0 ? 1.0 : -1.0;
    for (const double Side : {NearSide, -NearSide})
    {
        // The mesh's first axis can run along the long edge of a scanned mattress.
        FVector Point = Seat + Right * (Side * 38.0 * Unit) - GetForwardVector().GetSafeNormal2D() * (10.0 * Unit);
        Point.Z = ActivityMattress.Center.Z + ActivityMattress.HalfExtents.Z;
        const FVector Delta = Point - ActivityMattress.Center;
        const double EdgeMargin = 5.0 * Unit;
        if (FMath::Abs(Delta | Outward) <= ActivityMattress.HalfExtents.X - EdgeMargin
            && FMath::Abs(Delta | Across) <= ActivityMattress.HalfExtents.Y - EdgeMargin
            && FVector::DistSquared2D(Viewer, Point) > FMath::Square(31.0 * Unit))
        {
            return Point;
        }
    }
    return {};
}

void UPillowStarsCompanion::AdvanceBedActivity(float DeltaSeconds)
{
    const bool bDrowsy = Routine == EPillowCompanionRoutine::Drowsy;
    const bool bHandsOnCompanion = HandReactionAge < (bPettingReaction ? 0.90f : 0.34f);
    const bool bInterrupted = !bDrowsy && (bConversing || bHandsOnCompanion
        || (bUserInteracting && BedAction != EPillowCompanionBedAction::Sleep));
    if (bSleepTurning)
    {
        // A sleeping roll is one continuous sleep event, including its final frame.
        bSleepTurning = IsTransitioningPose() && bAutonomous && RequestedPose == StepPose && !bInterrupted;
        if (bSleepTurning)
        {
            return;
        }
    }
    if (BedAction != EPillowCompanionBedAction::Sleep || bUserInteracting || bHandsOnCompanion
        || bConversing || !bSleepTurnAllowed || Routine == EPillowCompanionRoutine::Quiet)
    {
        SleepStillTime = 0.0f;
    }
    else if (bAutonomous && !bResting && !IsTransitioningPose() && ClosedEyes >= 0.99f
        && (CurrentPose == EPillowCompanionPose::Side || CurrentPose == EPillowCompanionPose::Supine)
        && SupportsPose(EPillowCompanionPose::Side) && ActivityMattress.IsValid())
    {
        SleepStillTime += DeltaSeconds;
        if (SleepStillTime >= NextSleepTurn)
        {
            SleepStillTime = 0.0f;
            NextSleepTurn = SleepRandom.FRandRange(75.0f, 130.0f);
            if (PillowStarsBedPosePlacement::ContainsLyingPose(ActivityMattress, LyingBounds, RestPlacement,
                GetWorld()->GetWorldSettings()->WorldToMeters))
            {
                RequestedPose = CurrentPose == EPillowCompanionPose::Side
                    ? EPillowCompanionPose::Supine : EPillowCompanionPose::Side;
                bSleepTurning = true;
                StartPoseTransition();
                return;
            }
        }
    }
    if (BedAction == EPillowCompanionBedAction::Settling)
    {
        if (bAutonomous && !bResting && !bInterrupted && RequestedPose == EPillowCompanionPose::Side)
        {
            if (CurrentPose == EPillowCompanionPose::Side && !IsTransitioningPose())
            {
                BedAction = EPillowCompanionBedAction::Sleep;
            }
            return;
        }
        BedActivityTime = 0.0f;
        BedAction = EPillowCompanionBedAction::None;
    }

    const bool bOnBed = !bEntering && !bStanding && !IsTransitioningPose()
        && CurrentPose != EPillowCompanionPose::Seated;
    if (!bOnBed)
    {
        BedActivityTime = 0.0f;
        BedAction = EPillowCompanionBedAction::None;
        return;
    }
    if (!bAutonomous || bResting)
    {
        BedAction = EPillowCompanionBedAction::Sleep;
        return;
    }

    if (bInterrupted)
    {
        BedActivityTime = 0.0f;
        BedAction = EPillowCompanionBedAction::Daydream;
        return;
    }

    BedActivityTime += DeltaSeconds;
    const bool bCanRead = !bDrowsy && CurrentPose == EPillowCompanionPose::Prone && RoomBrightness > UE_KINDA_SMALL_NUMBER;
    const float SleepAt = bDrowsy ? DrowsySettleSeconds : (bCanRead ? SleepAfterReadingSeconds : SleepAfterQuietSeconds);
    if (bDrowsy && bDrowsyPoseChosen && CurrentPose == EPillowCompanionPose::Prone)
    {
        // Honour a direct request to stay prone without putting her to sleep face-down.
        BedAction = EPillowCompanionBedAction::Daydream;
        return;
    }
    // A change in room lighting makes a book available after waking, without waking a sleeping companion.
    if (BedAction == EPillowCompanionBedAction::Sleep || QuietTime >= SleepAt)
    {
        if (CurrentPose == EPillowCompanionPose::Prone || (bDrowsy && !bDrowsyPoseChosen
            && CurrentPose == EPillowCompanionPose::Supine && BedAction != EPillowCompanionBedAction::Sleep))
        {
            // Reuse the authored roll on the same mattress anchor.
            RequestedPose = EPillowCompanionPose::Side;
            BedAction = EPillowCompanionBedAction::Settling;
            StartPoseTransition();
        }
        else
        {
            BedAction = EPillowCompanionBedAction::Sleep;
        }
    }
    else if (bCanRead && BedActivityTime >= ReadingStartSeconds && BedActivityTime < ReadingEndSeconds)
    {
        BedAction = EPillowCompanionBedAction::Read;
    }
    else
    {
        BedAction = EPillowCompanionBedAction::Daydream;
    }
}

void UPillowStarsCompanion::AdvanceGestures(float DeltaSeconds, const FVector& Viewer)
{
    const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxActivityStep);
    const float QuietStep = FMath::Clamp(DeltaSeconds, 0.0f, MaxQuietSampleSeconds);
    const EPillowCompanionBedAction PreviousAction = BedAction;
    const bool bContact = HandReactionAge < (bPettingReaction ? 0.90f : 0.34f);
    const bool bDrowsy = Routine == EPillowCompanionRoutine::Drowsy;
    const bool bQuiet = Routine != EPillowCompanionRoutine::Normal;
    AdvanceQuietTime(QuietStep, Viewer, (!bDrowsy && bUserInteracting) || bConversing || bContact
        || ActiveGesture == EPillowCompanionGesture::Greet);
    AdvanceBedActivity(QuietStep);
    if (bAutonomous && BedAction != PreviousAction && BedAction != EPillowCompanionBedAction::None)
    {
        if (BedAction == EPillowCompanionBedAction::Settling)
        {
            UE_LOG(LogPillowCompanionActivity, Display, TEXT("Companion rolls onto her side before sleep."));
        }
        else
        {
            const TCHAR* ActivityName = BedAction == EPillowCompanionBedAction::Read ? TEXT("reading")
                : (BedAction == EPillowCompanionBedAction::Sleep ? TEXT("sleeping") : TEXT("daydreaming"));
            UE_LOG(LogPillowCompanionActivity, Display, TEXT("Companion settled into %s."), ActivityName);
        }
    }
    FPillowCompanionActivityPose& Activity = MotionRig->ActivityPose;
    Activity.Clock = ElapsedSeconds;
    Activity.Pillow = PillowOccluder;
    const bool bProneOnBed = CurrentPose == EPillowCompanionPose::Prone && !IsTransitioningPose();
    if (!IsTransitioningPose())
    {
        Activity.BedSupport = CurrentPose == EPillowCompanionPose::Seated ? 0.0 : 1.0;
        Activity.SideSupport = CurrentPose == EPillowCompanionPose::Side ? 1.0 : 0.0;
    }
    SmileTarget = 0.0f;

    const bool bAvailable = !bEntering && !bResting && !IsTransitioningPose() && BedAction == EPillowCompanionBedAction::None;
    const bool bSeated = bAvailable && !bStanding && CurrentPose == EPillowCompanionPose::Seated;
    const double WindDown = RoomBrightness <= DimBedtime ? FMath::SmoothStep(4.0f, 12.0f, QuietTime) : 0.0;
    const bool bIdle = bAvailable && bAutonomous && !bUserInteracting && !bConversing && !bQuiet;
    YawnCooldown = FMath::Max(0.0f, YawnCooldown - QuietStep);
    ThanksCooldown = FMath::Max(0.0f, ThanksCooldown - QuietStep);
    const bool bPettingNow = bPettingReaction && HandReactionAge < 0.9f;
    const bool bCanAttend = bAvailable && bAutonomous && !bPettingNow && ((!bQuiet && !bUserInteracting) || bConversing);
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    FVector Head;
    const bool bHasHead = bCanAttend && GetActionAnchor(Head);
    const FVector ToViewer = bHasHead ? Viewer - Head : FVector::ZeroVector;
    const double ViewerDistance = bHasHead ? ToViewer.Length() / Unit : 0.0;
    const double Facing = bHasHead ? ToViewer.GetSafeNormal2D() | GetForwardVector() : 0.0;
    const bool bCanGlanceAtViewer = bHasHead && ViewerDistance >= 28.0;
    const bool bNearby = bCanGlanceAtViewer && Facing >= (bUserNearby ? 0.12 : 0.24) && ViewerDistance < (bUserNearby ? 115.0 : 92.0);
    const bool bJustApproached = bNearby && !bUserNearby;
    const bool bJustAddressed = bConversing && !bWasConversing;
    bUserNearby = bNearby;
    bWasConversing = bConversing;

    const auto BeginGlance = [&](float Seconds)
    {
        // Capture one direction at the start of the glance rather than tracking every head movement.
        const FRotator Target = GetComponentTransform().InverseTransformVectorNoScale(ToViewer).Rotation();
        GlanceTarget = FRotator(FMath::Clamp(Target.Pitch, -9.0, 10.0), FMath::Clamp(Target.Yaw, -22.0, 22.0), 0.0);
        GlanceRemaining = Seconds;
        bLookingAtRoom = false;
    };
    const bool bCanHoldGlance = bLookingAtRoom ? bIdle && !bPettingNow : bCanGlanceAtViewer;
    GlanceRemaining = bCanHoldGlance ? FMath::Max(0.0f, GlanceRemaining - Step) : 0.0f;
    ApproachGlanceCooldown = FMath::Max(0.0f, ApproachGlanceCooldown - Step);
    const bool bAddressInView = bCanGlanceAtViewer && ViewerDistance < 240.0 && Facing > -0.16;
    const bool bGreeting = ActiveGesture == EPillowCompanionGesture::Greet;
    if (bAddressInView && (bJustAddressed || (bGreeting && GestureTime == 0.0f)))
    {
        BeginGlance(1.8f);
    }
    else if (bIdle && bJustApproached && ApproachGlanceCooldown <= 0.0f)
    {
        BeginGlance(1.05f);
        ApproachGlanceCooldown = 10.0f;
    }

    if (bIdle)
    {
        InvitationCooldown = FMath::Max(0.0f, InvitationCooldown - Step);
        if (bSeated && !ActiveGesture && !bContact && GlanceRemaining <= 0.0f && YawnCooldown <= 0.0f
            && QuietTime >= 13.0f && QuietTime < ReclineAt - 4.0f)
        {
            // Leave time to return the hand to the lap before the bed transfer.
            RequestGesture(EPillowCompanionGesture::Yawn);
        }
        else if (!ActiveGesture && !bPettingNow)
        {
            GestureCooldown -= Step;
            if (GestureCooldown <= 0.0f)
            {
                GestureCooldown = GestureRandom.FRandRange(15.0f, 26.0f);
                const float Choice = GestureRandom.GetFraction();
                if (Choice < 0.42f && GlanceRemaining <= 0.0f)
                {
                    if (bCanGlanceAtViewer && ViewerDistance < 145.0 && Facing > 0.25)
                    {
                        BeginGlance(GestureRandom.FRandRange(0.65f, 1.05f));
                    }
                    else if (bSeated && WindDown < 0.65)
                    {
                        // An occasional glance around the room uses the seat's local axes, independent of head tracking.
                        const double Sign = Choice < 0.21f ? -1.0 : 1.0;
                        GlanceTarget = FRotator(4.0, Sign * 18.0, Sign * 1.2);
                        GlanceRemaining = 1.35f;
                        bLookingAtRoom = true;
                    }
                }
                else if (bSeated && Choice >= 0.42f && WindDown < 0.65)
                {
                    const TOptional<FVector> Seat = Choice < 0.60f && Facing > 0.25 && ViewerDistance < 175.0
                        && InvitationCooldown <= 0.0f ? FindInvitationPoint(Viewer) : TOptional<FVector>{};
                    if (Seat)
                    {
                        InvitationPoint = *Seat;
                        RequestGesture(EPillowCompanionGesture::Invite);
                        InvitationCooldown = 55.0f;
                        bAnnounceSeatInvitation = true;
                    }
                    else
                    {
                        RequestGesture(EPillowCompanionGesture::Stretch);
                    }
                }
            }
        }
    }
    else if (!bAvailable || (bQuiet && (ActiveGesture == EPillowCompanionGesture::Thanks
        || ActiveGesture == EPillowCompanionGesture::Yawn)))
    {
        ActiveGesture.Reset();
    }

    Activity.Glance = FMath::RInterpTo(Activity.Glance, GlanceRemaining > 0.0f ? GlanceTarget : FRotator::ZeroRotator,
        Step, 10.0f);
    float Envelope = 0.0f;
    if (ActiveGesture)
    {
        GestureTime += Step;
        const float Duration = GestureDuration(*ActiveGesture);
        Envelope = FMath::SmoothStep(0.0f, 0.51f, GestureTime)
            * (1.0f - FMath::SmoothStep(Duration - 0.73f, Duration, GestureTime));
        if (GestureTime >= Duration)
        {
            ActiveGesture.Reset();
        }
    }
    Activity.CueTime = GestureTime;
    const bool bYawning = ActiveGesture == EPillowCompanionGesture::Yawn;
    const bool bThanking = ActiveGesture == EPillowCompanionGesture::Thanks;
    if (bYawning || bThanking)
    {
        const double Progress = GestureTime / GestureDuration(*ActiveGesture);
        Activity.Yawn = bYawning ? Progress : 0.0;
        Activity.Thanks = bThanking ? Progress : 0.0;
        Activity.PresetBlend = 1.0;
    }
    else if (Activity.Yawn > 0.0 || Activity.Thanks > 0.0)
    {
        // Leave from the actual hand position if a command interrupts the gesture.
        Activity.PresetBlend = FMath::FInterpConstantTo(Activity.PresetBlend, 0.0, Step, 2.8);
        if (Activity.PresetBlend <= 0.0 || FMath::Max(Activity.Yawn, Activity.Thanks) >= 0.97)
        {
            Activity.Thanks = Activity.Yawn = 0.0;
        }
    }
    Activity.InvitePoint = InvitationPoint;
    Activity.Invite = bSeated && ActiveGesture == EPillowCompanionGesture::Invite
        ? Envelope : FMath::FInterpConstantTo(Activity.Invite, 0.0, Step, 3.1);
    const bool bCanDangle = bSeated && bAutonomous && !bUserInteracting && !bQuiet && !bYawning && !bThanking;
    Activity.Dangle = FMath::FInterpTo(Activity.Dangle, bCanDangle ? FMath::Lerp(0.68, 0.24, WindDown) : 0.0, Step, 3.5);
    Activity.Daydream = FMath::FInterpTo(Activity.Daydream, !bDrowsy && bAutonomous && BedAction == EPillowCompanionBedAction::Daydream ? 1.0 : 0.0, Step, 4.0);
    // Ease the hands down before rolling onto the pillow.
    Activity.Reading = bDrowsy && bProneOnBed ? FMath::FInterpConstantTo(Activity.Reading, 0.0, Step, 0.85)
        : FMath::FInterpTo(Activity.Reading, BedAction == EPillowCompanionBedAction::Read ? 1.0 : 0.0, Step, 6.0);
    Activity.ReadingTime = FMath::Max(0.0f, BedActivityTime - ReadingStartSeconds);
    Activity.PageTurn = 0.0;
    Activity.Sleeping = FMath::FInterpTo(Activity.Sleeping, bAutonomous && BedAction == EPillowCompanionBedAction::Sleep ? 1.0 : 0.0, Step, 4.0);

    const bool bGreetingPose = bAvailable && bGreeting;
    const bool bWave = bGreetingPose && (bSeated || bStanding);
    const bool bStretch = bSeated && ActiveGesture == EPillowCompanionGesture::Stretch;
    MotionRig->GesturePhase = GestureTime;
    MotionRig->GestureWave = bWave ? Envelope : FMath::FInterpConstantTo(MotionRig->GestureWave, 0.0, Step, 3.1);
    MotionRig->GestureStretch = bStretch ? Envelope * 0.76 : FMath::FInterpConstantTo(MotionRig->GestureStretch, 0.0, Step, 2.4);
    if (bGreetingPose || bStretch)
    {
        MotionRig->GestureHead = FRotator(Envelope * (bGreetingPose ? 2.0 : -5.0), 0.0, -1.5 * Envelope).Quaternion();
    }
    else
    {
        MotionRig->GestureHead = FQuat::Slerp(MotionRig->GestureHead, FQuat::Identity, FMath::Min(1.0f, 13.0f * Step));
    }

    if (bResting || BedAction == EPillowCompanionBedAction::Sleep)
    {
        return;
    }
    if (bEntering)
    {
        SmileTarget = static_cast<float>(EntrancePose.Wave) * 0.34f;
        return;
    }

    SmileTarget = FMath::Max3(bGreetingPose ? Envelope * 0.50f : 0.0f,
        static_cast<float>(Activity.Invite) * 0.45f, bAutonomous && bPettingNow ? 0.52f : 0.0f);
    if (bThanking) { SmileTarget = FMath::Max(SmileTarget, Envelope * 0.48f); }
}

void UPillowStarsCompanion::UpdateActivityPresentation(float DeltaSeconds, const FVector& Viewer, float Blink, float TouchBlink)
{
    const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxActivityStep);
    SmileWeight = FMath::FInterpTo(SmileWeight, SmileTarget, Step, 7.5f);
    const bool bSleepFace = bResting || BedAction == EPillowCompanionBedAction::Sleep
        || (!bAutonomous && CurrentPose != EPillowCompanionPose::Seated && StepPose != EPillowCompanionPose::Seated);
    const bool bAutonomousClosure = bAutonomous && !bResting && bSleepFace;
    const float CloseStep = bAutonomousClosure ? Step : FMath::Max(0.0f, DeltaSeconds);
    ClosedEyes = FMath::FInterpConstantTo(ClosedEyes, bSleepFace ? 1.0f : 0.0f, CloseStep,
        bAutonomousClosure ? 1.2f : 3.8f);
    UpdateFaceControls(Step, bSleepFace, Blink, TouchBlink);

    if (!ActivityProps)
    {
        return;
    }
    const bool bShowActivities = bAutonomous && bViewRenderable && SessionVisibility >= 0.93f && !bResting;
    const bool bSleeping = bShowActivities && BedAction == EPillowCompanionBedAction::Sleep && ClosedEyes >= 0.83f;
    const bool bLoweringBook = Routine == EPillowCompanionRoutine::Drowsy && CurrentPose == EPillowCompanionPose::Prone && !IsTransitioningPose();
    const bool bReading = bShowActivities && (BedAction == EPillowCompanionBedAction::Read || bLoweringBook) && RoomBrightness > UE_KINDA_SMALL_NUMBER
        && MotionRig->ActivityPose.Reading >= 0.49;
    FVector Head = FVector::ZeroVector;
    FVector LeftHand = FVector::ZeroVector;
    FVector RightHand = FVector::ZeroVector;
    const bool bValidReading = bReading && MotionRig->GetActivityAnchors(Head, LeftHand, RightHand);
    const bool bValidSleep = bSleeping && MotionRig->GetActivityHead(Head);
    // Keep audio cooldowns and fades advancing even when no active prop needs a bone transform.
    ActivityProps->Update(Step, Viewer, Head, LeftHand, RightHand, bValidSleep, bValidReading, RoomBrightness, ActivityVolume,
        Routine != EPillowCompanionRoutine::Normal);
    MotionRig->ActivityPose.PageTurn = ActivityProps->PageTurnPhase();
}

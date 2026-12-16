#include "PillowStarsCompanion.h"

#include "PillowStarsCompanionProps.h"
#include "PillowStarsEvening.h"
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
constexpr float GradualReclineAt = 45.0f;
constexpr float GradualReadingEnd = 37.0f;
constexpr float GradualRollAt = GradualReadingEnd + 1.5f;
constexpr float GradualSleepAt = 26.0f;
constexpr float SleepAfterQuietSeconds = 12.0f;
constexpr float DrowsySettleSeconds = 1.65f;
constexpr float QuietPositionCm = 8.0f;
constexpr float QuietHeadingDot = 0.966f;
constexpr float SettleBeforeTransfer = 4.5f;

FRotator GlanceDirection(const FTransform& Seat, const FVector& ToViewer)
{
    // Take one bearing, never chase the headset during a look.
    const FRotator Target = Seat.InverseTransformVectorNoScale(ToViewer).Rotation();
    return FRotator(FMath::Clamp(Target.Pitch, -9.0, 10.0), FMath::Clamp(Target.Yaw, -22.0, 22.0), 0.0);
}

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

void UPillowStarsCompanion::SetPace(EPillowCompanionPace InPace)
{
    if (Pace == InPace) { return; }
    Pace = InPace;
    Social = {};
    bAnnounceSeatInvitation = false;
    DeferAutonomousRest();
    // Keep the current support and any running roll. An explicit sleep request takes priority.
    if (Routine == EPillowCompanionRoutine::Normal && BedAction != EPillowCompanionBedAction::Sleep)
    {
        BedActivityTime = 0.0f;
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
        if (MotionRig && Routine != EPillowCompanionRoutine::Normal) { MotionRig->CancelLapOffer(); }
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
    if ((MotionRig && MotionRig->HasCloseContact()) || !bAutonomous || bResting || bEntering || bStanding
        || IsTransitioningPose() || Routine == EPillowCompanionRoutine::Quiet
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
    if (Pace == EPillowCompanionPace::Quiet) { return EPillowCompanionRestCue::None; }
    const bool bGradual = Pace == EPillowCompanionPace::Gradual;
    if (!bGradual && RoomBrightness <= DimBedtime && QuietTime >= WindDownCueAt && !bWindDownAnnounced
        && (!bCanRecline || QuietTime < ReclineAt - 5.0f))
    {
        bWindDownAnnounced = true;
        return EPillowCompanionRestCue::WindDown;
    }
    // Lighting determines whether she can read, not how long the viewer must wait.
    if (bCanRecline && !bReclineRequested && QuietTime >= (bGradual ? GradualReclineAt : ReclineAt))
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
    EveningRemaining = EveningDuration = 0.0f;
    Social = {};
    if (IdleRandom.GetInitialSeed() == 0)
    {
        IdleRandom.GenerateNewSeed();
        SleepRandom.GenerateNewSeed();
        ExpressionRandom.GenerateNewSeed();
    }
    LastIdleAction = EIdleAction::None;
    IdlePause = 0.0f;
    bIdleOccupied = false;
    ResetMannerisms();
    RoomLookDuration = 0.0f;
    GazeLeadTime = 0.0f;
    ShiftClock = 0.0f;
    ShiftDuration = IdleRandom.FRandRange(5.3f, 7.1f);
    ShiftSide = IdleRandom.GetFraction() < 0.5f ? 1.0 : -1.0;
    ResponseSide = ShiftSide;
    ResponseScale = IdleRandom.FRandRange(0.85f, 1.07f);
    DialogueLine = PreviousLine = {};
    DialogueTime = 0.0f;
    YawnAfter = IdleRandom.FRandRange(13.3f, 14.2f);
    LegMotionTime = -IdleRandom.FRandRange(0.85f, 1.85f);
    LegMotionLength = LegMotionStrength = 0.0f;
    BedActivityTime = 0.0f;
    SettlingCalm = 0.0f;
    SleepStillTime = 0.0f;
    NextSleepTurn = SleepRandom.FRandRange(75.0f, 130.0f);
    bSleepTurning = false;
    DeferAutonomousRest();
    bWindDownAnnounced = false;
    bDrowsyPoseChosen = false;
    BedAction = EPillowCompanionBedAction::None;
    SmileWeight = SmileTarget = 0.0f;
    DialogueFace = {};
    DialogueLine = {};
    Comic = {};
    RelaxWeight = BrowWeight = 0.0f;
    ThanksCooldown = YawnCooldown = 0.0f;
    BlinkAge = 1.0f;
    NextBlink = ExpressionRandom.FRandRange(3.8f, 6.2f);
    bSecondBlink = false;
    ActiveGesture.Reset();
    GestureTime = 0.0f;
    GestureCooldown = IdleRandom.FRandRange(7.8f, 9.0f);
    ApproachGlanceCooldown = InvitationCooldown = GlanceRemaining = 0.0f;
    GlanceTarget = FRotator::ZeroRotator;
    bWasConversing = bUserNearby = bAnnounceSeatInvitation = bLookingAtRoom = false;
    InvitationPoint = FVector::ZeroVector;
    if (MotionRig)
    {
        MotionRig->ActivityPose = {};
        // Replacing or moving a companion cancels the old gesture. Its last
        // held arm pose must not fade through the first beat at the new seat.
        MotionRig->GestureHead = FQuat::Identity;
        MotionRig->GestureWave = MotionRig->GestureStretch = MotionRig->GesturePhase = 0.0;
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
    if (!bDrowsy && Pace == EPillowCompanionPace::Natural && (!QuietViewerAnchor
        || FVector::DistSquared(Viewer, *QuietViewerAnchor) > FMath::Square(QuietPositionCm * Unit)
        || (!ActivityViewDirection.IsNearlyZero() && (ActivityViewDirection | QuietViewDirection) < QuietHeadingDot)))
    {
        QuietViewerAnchor = Viewer;
        QuietViewDirection = ActivityViewDirection;
        QuietTime = 0.0f;
        return;
    }
    QuietTime = FMath::Min(QuietTime + Step, Pace == EPillowCompanionPace::Gradual ? GradualReclineAt : SleepAfterReadingSeconds);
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
        const FVector HandEnd = Delta + (GetForwardVector() * 14.0 + Right * (Side * 6.0)) * Unit;
        if (FMath::Max(FMath::Abs(Delta | Outward), FMath::Abs(HandEnd | Outward)) <= ActivityMattress.HalfExtents.X - EdgeMargin
            && FMath::Max(FMath::Abs(Delta | Across), FMath::Abs(HandEnd | Across)) <= ActivityMattress.HalfExtents.Y - EdgeMargin
            && FVector::DistSquared2D(Viewer, Point) > FMath::Square(31.0 * Unit)
            && MotionRig && MotionRig->HasInvitationClearance(Point))
        {
            return Point;
        }
    }
    return {};
}

void UPillowStarsCompanion::AdvanceBedActivity(float DeltaSeconds)
{
    const bool bDrowsy = Routine == EPillowCompanionRoutine::Drowsy;
    const bool bGradual = Pace == EPillowCompanionPace::Gradual && !bDrowsy;
    const bool bHandsOnCompanion = HandReactionAge < (bPettingReaction ? 0.90f : 0.34f);
    if (bGradual && BedAction == EPillowCompanionBedAction::Read && bUserInteracting
        && !bConversing && !bHandsOnCompanion && !MotionRig->HasCloseContact() && !IsTransitioningPose()
        && Routine == EPillowCompanionRoutine::Normal)
    {
        // Browsing the panel pauses the reading clock without dropping and re-opening the book.
        return;
    }
    const bool bInterrupted = !bDrowsy && (bConversing || bHandsOnCompanion
        || (bGradual && MotionRig->HasCloseContact())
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
        || bConversing || !bSleepTurnAllowed || Routine == EPillowCompanionRoutine::Quiet
        || (Pace == EPillowCompanionPace::Quiet && !bDrowsy))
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
                // After reading, wait on the side of the face, not face down on the pillow.
                BedActivityTime = 0.0f;
                BedAction = bGradual ? EPillowCompanionBedAction::Daydream : EPillowCompanionBedAction::Sleep;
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

    if (!bDrowsy && BedAction != EPillowCompanionBedAction::Sleep && (Pace == EPillowCompanionPace::Quiet
        || (bGradual && Routine == EPillowCompanionRoutine::Quiet)))
    {
        // Hold the chosen lying pose without initiating a book or rolling out of it.
        BedActivityTime = 0.0f;
        BedAction = EPillowCompanionBedAction::Daydream;
        return;
    }
    BedActivityTime += DeltaSeconds;
    const bool bProne = CurrentPose == EPillowCompanionPose::Prone;
    const bool bCanRead = !bDrowsy && bProne && RoomBrightness > (bGradual ? DimBedtime : UE_KINDA_SMALL_NUMBER);
    const float ReadingEnd = bGradual ? GradualReadingEnd : ReadingEndSeconds;
    const float SleepAt = bDrowsy ? DrowsySettleSeconds : (bGradual ? GradualSleepAt :
        (bCanRead ? SleepAfterReadingSeconds : SleepAfterQuietSeconds));
    const bool bReady = bGradual && bProne
        ? (bCanRead ? BedActivityTime >= GradualRollAt : BedActivityTime >= DrowsySettleSeconds && MotionRig->ActivityPose.Reading < 0.01)
        : QuietTime >= SleepAt;
    if (bDrowsy && bDrowsyPoseChosen && CurrentPose == EPillowCompanionPose::Prone)
    {
        // Honour a direct request to stay prone without putting her to sleep face-down.
        BedAction = EPillowCompanionBedAction::Daydream;
        return;
    }
    // A change in room lighting makes a book available after waking, without waking a sleeping companion.
    if (BedAction == EPillowCompanionBedAction::Sleep || bReady)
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
    else if (bCanRead && BedActivityTime >= ReadingStartSeconds && BedActivityTime < ReadingEnd)
    {
        BedAction = EPillowCompanionBedAction::Read;
    }
    else
    {
        BedAction = EPillowCompanionBedAction::Daydream;
    }
}

double UPillowStarsCompanion::AdvanceLegMotion(float Step, bool bCanDangle)
{
    // A negative clock is a pause. Interrupting a swing lets the leg settle
    // and postpones the next one instead of resuming midway through a kick.
    if (!bCanDangle)
    {
        LegMotionTime = FMath::Min(LegMotionTime, -1.2f);
        return 0.0;
    }
    const float Previous = LegMotionTime;
    LegMotionTime += Step;
    if (LegMotionTime < 0.0f) { return 0.0; }
    if (Previous < 0.0f)
    {
        LegMotionLength = IdleRandom.FRandRange(3.5f, 6.8f);
        LegMotionStrength = IdleRandom.FRandRange(0.46f, 0.68f);
    }
    if (LegMotionTime >= LegMotionLength)
    {
        LegMotionTime = -IdleRandom.FRandRange(3.2f, 8.4f);
        return 0.0;
    }
    const float Awake = FMath::Lerp(0.48f, 1.0f, FMath::SmoothStep(0.05f, 0.55f, RoomBrightness));
    return LegMotionStrength * Awake * FMath::SmoothStep(0.0f, 0.9f, LegMotionTime)
        * FMath::SmoothStep(0.0f, 1.35f, LegMotionLength - LegMotionTime);
}

void UPillowStarsCompanion::OfferSeat(const FVector& Spot)
{
    InvitationPoint = Spot;
    RequestGesture(EPillowCompanionGesture::Invite);
    InvitationCooldown = IdleRandom.FRandRange(62.0f, 91.0f);
    LastIdleAction = EIdleAction::Invite;
    Social.Question = 0.0f;
    Social.Invitation = 14.0f;
    Social.NearSeat = 0.0f;
}

void UPillowStarsCompanion::ChooseIdleAction(const FVector& Viewer, const FVector& ToViewer, double ViewerDistance, double Facing)
{
    const float Choice = IdleRandom.GetFraction();
    GestureCooldown = IdleRandom.FRandRange(13.0f, 23.0f);
    const bool bInFront = Facing > 0.25 && ViewerDistance >= 28.0;
    const bool bCanPeek = bInFront && ViewerDistance < 145.0 && ApproachGlanceCooldown <= 0.0f;
    const bool bWatching = ActivityViewDirection.IsNearlyZero() || (ActivityViewDirection | -ToViewer.GetSafeNormal()) > 0.38;
    // An invitation needs a free spot, a viewer who can see the offer and
    // enough room for the leaning arm. Never retry it on the next beat.
    if (Pace == EPillowCompanionPace::Natural && !bStanding && bInFront && bWatching && ViewerDistance > 64.0 && ViewerDistance < 175.0
        && InvitationCooldown <= 0.0f && LastIdleAction != EIdleAction::Invite
        && (Choice < 0.26f || LastIdleAction == EIdleAction::Peek || (!bCanPeek && LastIdleAction != EIdleAction::None)))
    {
        if (const TOptional<FVector> Spot = FindInvitationPoint(Viewer))
        {
            OfferSeat(*Spot);
            bAnnounceSeatInvitation = true;
            return;
        }
    }
    if (bCanPeek && LastIdleAction != EIdleAction::Peek && (Choice < 0.62f || LastIdleAction != EIdleAction::None))
    {
        GlanceTarget = GlanceDirection(GetComponentTransform(), ToViewer);
        GlanceRemaining = IdleRandom.FRandRange(0.62f, 1.0f);
        GazeLeadTime = 0.085f;
        bLookingAtRoom = false;
        LastIdleAction = EIdleAction::Peek;
    }
    else if (LastIdleAction != EIdleAction::LookAround
        && (Choice < 0.68f || bStanding || LastIdleAction == EIdleAction::Stretch))
    {
        const double Side = IdleRandom.GetFraction() < 0.5f ? -1.0 : 1.0;
        GlanceTarget = FRotator(IdleRandom.FRandRange(-4.0f, 5.0f), Side * IdleRandom.FRandRange(10.0f, 18.0f), Side);
        RoomLookDuration = IdleRandom.FRandRange(2.05f, 2.7f);
        GlanceRemaining = RoomLookDuration;
        bLookingAtRoom = true;
        LastIdleAction = EIdleAction::LookAround;
    }
    else if (!bStanding && ViewerDistance > 64.0 && LastIdleAction != EIdleAction::Stretch)
    {
        RequestGesture(EPillowCompanionGesture::Stretch);
        LastIdleAction = EIdleAction::Stretch;
    }
    else
    {
        LastIdleAction = EIdleAction::None;
    }
}

bool UPillowStarsCompanion::IsEveningBusy() const
{
    return !bPlaced || !bViewerTracked || !bAutonomous || bEntering || bResting || IsTransitioningPose()
        || CurrentPose != EPillowCompanionPose::Seated || !MotionRig || MotionRig->HasCloseContact()
        || HandReactionAge < 0.9f || EveningRemaining > 0.0f || GlanceRemaining > 0.0f
        || Social.Attention > 0.0f || Social.Pending != EPillowSocialSignal::None
        || ActiveGesture.IsSet() || HasMannerism() || bReclineRequested;
}

void UPillowStarsCompanion::ReactToEvening(EPillowEveningAction Action, float Duration, const FVector& Target)
{
    using EAction = EPillowEveningAction;
    if (Action == EAction::Yawn || Action == EAction::Stretch)
    {
        if (!bStanding && !HasMannerism() && LegMotionTime < 0.0f && ShiftClock <= 0.0f)
        {
            if (Action == EAction::Stretch) { RequestGesture(EPillowCompanionGesture::Stretch); }
            else if (YawnCooldown <= 0.0f) { RequestGesture(EPillowCompanionGesture::Yawn); }
        }
        return;
    }
    EveningAction = Action;
    EveningRemaining = EveningDuration = Duration;
    if (Action == EAction::LookAround || Action == EAction::LookUp || Action == EAction::LookAtFriend
        || Action == EAction::WatchGlow)
    {
        bLookingAtRoom = Action == EAction::LookAround;
        GlanceRemaining = Duration;
        GazeLeadTime = 0.095f;
        if (bLookingAtRoom)
        {
            RoomLookDuration = Duration;
            GlanceTarget = FRotator(0.0, IdleRandom.RandRange(0, 1) ? 17.0 : -17.0, 0.0);
        }
        else
        {
            if (!GetActionAnchor(EveningEye)) { EveningEye = GetComponentLocation(); }
            EveningFocus = Target;
        }
    }
}

bool UPillowStarsCompanion::FollowEveningLight(const FVector& Point)
{
    if (EveningRemaining <= 0.0f || EveningAction != EPillowEveningAction::WatchGlow) { return false; }
    EveningFocus = Point;
    return true;
}

void UPillowStarsCompanion::AdvanceGestures(float DeltaSeconds, const FVector& Viewer)
{
    const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxActivityStep);
    const float QuietStep = FMath::Clamp(DeltaSeconds, 0.0f, MaxQuietSampleSeconds);
    const EPillowCompanionBedAction PreviousAction = BedAction;
    const bool bClose = MotionRig->HasCloseContact();
    const bool bContact = bClose || HandReactionAge < (bPettingReaction ? 0.90f : 0.34f);
    const bool bDrowsy = Routine == EPillowCompanionRoutine::Drowsy;
    const bool bGradual = Pace == EPillowCompanionPace::Gradual && Routine == EPillowCompanionRoutine::Normal;
    const bool bQuiet = Routine != EPillowCompanionRoutine::Normal || Pace == EPillowCompanionPace::Quiet;
    const bool bReplying = Social.Attention > 0.0f || Social.Pending != EPillowSocialSignal::None;
    AdvanceQuietTime(QuietStep, Viewer, (!bDrowsy && bUserInteracting) || bConversing || bContact || bReplying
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
    // Let breathing carry through the seated-to-bed transfer even though QuietTime
    // restarts on each new support. Contact and conversation ease her back to alertness.
    const float SeatedCalm = FMath::SmoothStep(10.0f, 36.0f, QuietTime);
    const float LyingCalm = BedAction == EPillowCompanionBedAction::Read ? 0.48f :
        FMath::Lerp(0.55f, 0.95f, FMath::SmoothStep(4.0f, GradualSleepAt, QuietTime));
    const bool bAttending = bContact || bConversing || bUserInteracting || bStanding || bEntering;
    const float CalmTarget = !bGradual || bAttending ? 0.0f :
        (IsTransitioningPose() ? SettlingCalm : (bSeated ? SeatedCalm : LyingCalm));
    SettlingCalm = FMath::FInterpConstantTo(SettlingCalm, CalmTarget, Step, 0.28f);
    const double WindDown = bGradual ? SeatedCalm : (RoomBrightness <= DimBedtime ? FMath::SmoothStep(4.0f, 12.0f, QuietTime) : 0.0);
    const bool bIdle = bAvailable && bAutonomous && !bUserInteracting && !bConversing && !bQuiet && !bContact && !bReplying;
    if (EveningRemaining > 0.0f)
    {
        if (!bIdle || ActiveGesture)
        {
            EveningRemaining = 0.0f;
            if (!bReplying) { GlanceRemaining = 0.0f; }
        }
        else
        {
            EveningRemaining = FMath::Max(0.0f, EveningRemaining - Step);
            if (EveningAction == EPillowEveningAction::LookUp || EveningAction == EPillowEveningAction::WatchGlow
                || EveningAction == EPillowEveningAction::LookAtFriend)
            {
                // Recompute local yaw through a whole-body turn. Use the initial
                // eye position so neck animation cannot feed back into the target.
                const auto Aim = GetComponentTransform().InverseTransformVectorNoScale(EveningFocus - EveningEye).Rotation();
                GlanceTarget = FRotator(FMath::Clamp(Aim.Pitch, -20.0, 29.0), FMath::Clamp(Aim.Yaw, -48.0, 48.0), 0.0);
            }
        }
    }
    // Settle before the transfer cue. A missing bed must not freeze her indefinitely.
    const float TransferAt = bGradual ? GradualReclineAt : ReclineAt;
    const bool bPreparingForBed = bSeated && (bReclineRequested
        || (QuietTime >= TransferAt - SettleBeforeTransfer && QuietTime < TransferAt + MaxQuietSampleSeconds));
    YawnCooldown = FMath::Max(0.0f, YawnCooldown - QuietStep);
    ThanksCooldown = FMath::Max(0.0f, ThanksCooldown - QuietStep);
    const bool bPettingNow = bPettingReaction && HandReactionAge < 0.9f;
    const bool bCanAttend = bAvailable && bAutonomous && !bClose && !bPettingNow
        && ((!bQuiet && !bUserInteracting) || bConversing || bReplying);
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    FVector Head;
    // Track actual proximity during interaction too. Putting down the panel
    // or ending a stroke at the same location is not a second approach.
    const bool bHasHead = bAvailable && bAutonomous && GetActionAnchor(Head);
    const FVector ToViewer = bHasHead ? Viewer - Head : FVector::ZeroVector;
    const double ViewerDistance = bHasHead ? ToViewer.Length() / Unit : 0.0;
    const double Facing = bHasHead ? ToViewer.GetSafeNormal2D() | GetForwardVector() : 0.0;
    const bool bCanGlanceAtViewer = bCanAttend && bHasHead && ViewerDistance >= 28.0;
    const bool bNearby = bHasHead && (ViewerDistance >= 28.0 || bUserNearby)
        && Facing >= (bUserNearby ? 0.12 : 0.24) && ViewerDistance < (bUserNearby ? 115.0 : 92.0);
    const bool bJustApproached = bNearby && !bUserNearby;
    const bool bJustAddressed = bConversing && !bWasConversing;
    bUserNearby = bNearby;
    bWasConversing = bConversing;

    const auto BeginGlance = [&](float Seconds)
    {
        GlanceTarget = GlanceDirection(GetComponentTransform(), ToViewer);
        GlanceRemaining = Seconds;
        GazeLeadTime = 0.085f;
        bLookingAtRoom = false;
    };
    const bool bCanHoldGlance = bLookingAtRoom ? bIdle && !ActiveGesture : bCanGlanceAtViewer;
    GlanceRemaining = bCanHoldGlance ? FMath::Max(0.0f, GlanceRemaining - Step) : 0.0f;
    ApproachGlanceCooldown = FMath::Max(0.0f, ApproachGlanceCooldown - Step);
    const bool bAddressInView = bCanGlanceAtViewer && ViewerDistance < 240.0 && Facing > -0.16;
    if (bClose && ActiveGesture && ActiveGesture != EPillowCompanionGesture::Greet)
    {
        // Existing gesture weights ease out below. Do not finish a stretch or pat through the visitor.
        ActiveGesture.Reset();
    }
    const bool bGreeting = ActiveGesture == EPillowCompanionGesture::Greet;
    if (bAddressInView && (bJustAddressed || (bGreeting && GestureTime == 0.0f)))
    {
        BeginGlance(1.8f);
    }
    else if (bIdle && !ActiveGesture && bJustApproached && ApproachGlanceCooldown <= 0.0f)
    {
        EveningRemaining = 0.0f;
        BeginGlance(1.05f);
        ApproachGlanceCooldown = 10.0f;
    }

    // Share a short recovery interval across independent idle clocks. Only
    // spontaneous movements wait here. A new greeting, approach or touch can
    // still elicit an immediate response, and the sleep timer keeps running.
    const bool bOccupied = !bIdle || ActiveGesture.IsSet() || GlanceRemaining > 0.0f || EveningRemaining > 0.0f;
    IdlePause = FMath::Max(0.0f, IdlePause - Step);
    if (!bOccupied && bIdleOccupied)
    {
        IdlePause = FMath::Max(IdlePause, IdleRandom.FRandRange(0.72f, 1.22f));
    }
    if (bSeated && (bUserInteracting || bConversing || bContact) && ShiftClock <= 0.0f)
    {
        // Keep the hands at rest a little longer after an interaction.
        ShiftClock = FMath::Min(ShiftClock, -2.4f);
    }
    const bool bCanResume = !bOccupied && IdlePause <= 0.0f;
    bool bAboutToYawn = false;
    bool bShortGap = false;
    if (bIdle && !bPreparingForBed)
    {
        InvitationCooldown = FMath::Max(0.0f, InvitationCooldown - Step);
        // Give the dim-room wind-down line time to finish before the yawn.
        const float YawnAt = RoomBrightness <= DimBedtime ? FMath::Max(YawnAfter, WindDownCueAt + 3.5f) : YawnAfter;
        // Don't squeeze a long stretch or two seat pats into the gap before yawning.
        // In a bright room, give someone time to respond to an invitation
        // instead of yawning in their face as soon as the bubble fades.
        const bool bAwaitingGuest = LastIdleAction == EIdleAction::Invite && InvitationCooldown > 40.0f
            && RoomBrightness > DimBedtime;
        const bool bDue = bSeated && !bAwaitingGuest && YawnCooldown <= 0.0f
            && QuietTime < ReclineAt - SettleBeforeTransfer;
        const bool bYawnPending = bDue && QuietTime >= YawnAt - 4.25f;
        // The slowest cuff stroke takes 4.16 s plus up to 1.18 s to settle.
        // Do not queue another idle movement if it would run into the yawn.
        // Let an existing hand movement finish, and give legs a second to stop.
        const bool bAtRest = ShiftClock <= 0.0f && LegMotionTime < 0.0f;
        bAboutToYawn = bDue && !HasMannerism()
            && QuietTime >= YawnAt - (bAtRest ? 5.55f : 1.0f);
        if (bAboutToYawn && bCanResume && QuietTime >= YawnAt)
        {
            RequestGesture(EPillowCompanionGesture::Yawn);
            YawnAfter = IdleRandom.FRandRange(13.3f, 14.2f);
        }
        else if (!bYawnPending && !ActiveGesture && bHasHead && WindDown < 0.45 && RoomBrightness > 0.05f)
        {
            GestureCooldown -= Step;
            // Do not begin a several-second swing or weight shift in the
            // last few seconds before a cue. Finish any underway naturally.
            bShortGap = GestureCooldown < 3.8f;
            if (GestureCooldown <= 0.0f && bCanResume && !HasMannerism()
                && ShiftClock <= 0.0f && LegMotionTime < 0.0f && Activity.Dangle < 0.02)
            {
                ChooseIdleAction(Viewer, ToViewer, ViewerDistance, Facing);
            }
        }
    }
    else if (!bAvailable || (bQuiet && ActiveGesture != EPillowCompanionGesture::Greet)
        || ((bConversing || bUserInteracting || bContact) && (ActiveGesture == EPillowCompanionGesture::Invite
            || ActiveGesture == EPillowCompanionGesture::Stretch || ActiveGesture == EPillowCompanionGesture::Yawn)))
    {
        ActiveGesture.Reset();
        bAnnounceSeatInvitation = false;
    }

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
    // A new gesture starts its own clock while the reaching hand is still returning.
    if (ActiveGesture == EPillowCompanionGesture::Invite || Activity.Invite <= 0.0) { Activity.CueTime = GestureTime; }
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
    // A settling shoulder, a swing of the feet and a small hand movement
    // each get a turn. Keep integrating the release when a command arrives.
    const bool bFree = bCanResume && !ActiveGesture && GlanceRemaining <= 0.0f
        && !bPreparingForBed && !bAboutToYawn;
    const bool bWasDangling = LegMotionTime >= 0.0f;
    const bool bCanDangle = bSeated && bFree && ShiftClock < 0.0f && !HasMannerism() && WindDown < 0.9
        && (!bShortGap || bWasDangling);
    const double LegStrength = AdvanceLegMotion(Step, bCanDangle) * (1.0 - WindDown);
    Activity.Dangle = FMath::FInterpTo(Activity.Dangle, LegStrength, Step, 4.5);
    // Integrate the speed instead of rescaling elapsed time when the mood changes.
    Activity.Clock += Step * (bSeated ? 0.68 + 0.5 * LegMotionStrength : 1.0);
    const bool bDaydreaming = bAutonomous && !bQuiet && !bConversing && !bUserInteracting && !bContact
        && BedAction == EPillowCompanionBedAction::Daydream;
    const double Daydream = bDaydreaming ? 1.0 - 0.85 * FMath::SmoothStep(3.0f, SleepAfterQuietSeconds, QuietTime) : 0.0;
    Activity.Daydream = FMath::FInterpTo(Activity.Daydream, Daydream, Step, 4.0);
    // Rest the cheek at one bearing instead of sweeping back and forth on the pillow.
    const double Settle = FMath::SmoothStep(0.35f, 1.95f, BedActivityTime)
        * (1.0f - FMath::SmoothStep(4.7f, 7.9f, BedActivityTime));
    const double Turn = CurrentPose == EPillowCompanionPose::Supine ? 6.5 * ShiftSide : 0.0;
    Activity.RestTurn = FMath::FInterpTo(Activity.RestTurn, Turn * Settle * Daydream, Step, 4.0);
    // Ease the hands down before rolling onto the pillow.
    const bool bPuttingAway = bProneOnBed && (bDrowsy || (Pace != EPillowCompanionPace::Natural
        && BedAction != EPillowCompanionBedAction::Read));
    Activity.Reading = bPuttingAway ? FMath::FInterpConstantTo(Activity.Reading, 0.0, Step, 0.85)
        : FMath::FInterpTo(Activity.Reading, BedAction == EPillowCompanionBedAction::Read ? 1.0 : 0.0, Step, 6.0);
    Activity.ReadingTime = FMath::Max(0.0f, BedActivityTime - ReadingStartSeconds);
    Activity.PageTurn = 0.0;
    Activity.Sleeping = FMath::FInterpTo(Activity.Sleeping, bAutonomous && BedAction == EPillowCompanionBedAction::Sleep ? 1.0 : 0.0, Step, 4.0);

    const bool bGreetingPose = bAvailable && bGreeting;
    const bool bWave = bGreetingPose && (bSeated || bStanding);
    const bool bStretch = bSeated && ActiveGesture == EPillowCompanionGesture::Stretch;
    const bool bWasShifting = ShiftClock > 0.0f;
    const bool bCanSettle = bFree && !bWasDangling && LegMotionTime < 0.0f && Activity.Dangle < 0.02 && WindDown < 0.5
        && (!bShortGap || bWasShifting || ShiftClock < -Step || HasMannerism());
    AdvancePosture(Step, bSeated, bCanSettle, bCanAttend);
    bIdleOccupied = bOccupied || (bCanSettle && bWasShifting && ShiftClock <= 0.0f)
        || (bCanDangle && bWasDangling && LegMotionTime < 0.0f);
    MotionRig->GesturePhase = GestureTime;
    MotionRig->GestureWave = bWave ? Envelope : FMath::FInterpConstantTo(MotionRig->GestureWave, 0.0, Step, 3.1);
    MotionRig->GestureStretch = bStretch ? Envelope * 0.76 : FMath::FInterpConstantTo(MotionRig->GestureStretch, 0.0, Step, 2.4);
    if (bGreetingPose || bStretch)
    {
        MotionRig->GestureHead = FRotator(Envelope * (bGreetingPose ? 1.0 : -5.0), 0.0, -1.5 * Envelope).Quaternion();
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
    if (EveningRemaining > 0.0f && (EveningAction == EPillowEveningAction::Smile
        || EveningAction == EPillowEveningAction::LookAtFriend || EveningAction == EPillowEveningAction::Nod))
    {
        const float Ease = FMath::SmoothStep(0.1f, 0.72f, EveningDuration - EveningRemaining)
            * FMath::SmoothStep(0.0f, 0.8f, EveningRemaining);
        SmileTarget = FMath::Max(SmileTarget, Ease * (EveningAction == EPillowEveningAction::Smile ? 0.44f : 0.23f));
    }
}

void UPillowStarsCompanion::UpdateActivityPresentation(float DeltaSeconds, const FVector& Viewer, float Blink, float TouchBlink)
{
    const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxActivityStep);
    SmileWeight = FMath::FInterpTo(SmileWeight, SmileTarget, Step, 7.5f);
    const bool bSleepFace = bResting || BedAction == EPillowCompanionBedAction::Sleep
        || (!bAutonomous && CurrentPose != EPillowCompanionPose::Seated && StepPose != EPillowCompanionPose::Seated);
    const bool bAutonomousClosure = bAutonomous && !bResting && bSleepFace;
    const float CloseStep = bAutonomousClosure ? Step : FMath::Max(0.0f, DeltaSeconds);
    const bool bGradual = Pace == EPillowCompanionPace::Gradual && Routine == EPillowCompanionRoutine::Normal;
    // A slow blink and a short reopening precede full closure on the pillow.
    const bool bDrifting = bGradual && BedAction == EPillowCompanionBedAction::Daydream && !IsTransitioningPose()
        && (CurrentPose == EPillowCompanionPose::Side || CurrentPose == EPillowCompanionPose::Supine);
    const float HeavyLids = bDrifting ? 0.78f * FMath::SmoothStep(18.0f, 20.2f, QuietTime)
        * (1.0f - FMath::SmoothStep(20.8f, 22.4f, QuietTime)) + 0.54f * FMath::SmoothStep(23.0f, GradualSleepAt, QuietTime) : 0.0f;
    ClosedEyes = FMath::FInterpConstantTo(ClosedEyes, bSleepFace ? 1.0f : HeavyLids, CloseStep,
        bAutonomousClosure ? (bGradual ? 0.53f : 1.2f) : 3.8f);
    UpdateFaceControls(Step, bSleepFace, Blink, TouchBlink);

    if (!ActivityProps)
    {
        return;
    }
    const bool bShowActivities = bAutonomous && bViewRenderable && SessionVisibility >= 0.93f && !bResting;
    const bool bSleeping = bShowActivities && BedAction == EPillowCompanionBedAction::Sleep && ClosedEyes >= 0.83f;
    const bool bLoweringBook = (Routine == EPillowCompanionRoutine::Drowsy || Pace != EPillowCompanionPace::Natural)
        && CurrentPose == EPillowCompanionPose::Prone && !IsTransitioningPose();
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

#include "PillowStarsCompanion.h"

#include "PillowStarsCompanionProps.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogPillowCompanionActivity, Log, All);

namespace
{
const FName BlinkMorph(TEXT("Blink"));
const FName SmileMorph(TEXT("CompanionSmile"));
const FName ExcitedMorph(TEXT("CompanionExcited"));
constexpr float MaxActivityStep = 1.0f / 15.0f;
constexpr float ReadingStartSeconds = 1.1f;
constexpr float ReadingEndSeconds = 24.0f;
constexpr float DaydreamSeconds = 16.0f;
constexpr float SleepAfterReadingSeconds = 34.0f;

float GestureDuration(EPillowCompanionGesture Gesture)
{
    switch (Gesture)
    {
    case EPillowCompanionGesture::Invite: return 3.7f;
    case EPillowCompanionGesture::Look: return 3.4f;
    case EPillowCompanionGesture::LeanIn: return 3.0f;
    case EPillowCompanionGesture::ReachOut: return 2.6f;
    default: return 2.2f;
    }
}
}

void UPillowStarsCompanion::SetActivityContext(const FPillowStarsBedOccluder& Mattress, bool bInteracting, float Volume)
{
    ActivityMattress = Mattress;
    bUserInteracting = bInteracting;
    ActivityVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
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
    BedAction = EPillowCompanionBedAction::None;
    SmileWeight = ExcitedWeight = SmileTarget = ExcitedTarget = 0.0f;
    NearbyGestureCooldown = InvitationCooldown = 0.0f;
    bWelcomedUser = bUserNearby = bAnnounceSeatInvitation = false;
    InvitationPoint = FVector::ZeroVector;
    if (MotionRig)
    {
        MotionRig->ActivityPose = {};
    }
    if (ActivityProps)
    {
        ActivityProps->Clear();
    }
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
        FVector Point = Seat + Right * (Side * 38.0 * Unit) - Outward * (10.0 * Unit);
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
    const bool bHandsOnCompanion = HandReactionAge < (bPettingReaction ? 0.90f : 0.34f);
    const bool bInterrupted = bUserInteracting || bHandsOnCompanion;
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
    const bool bCanRead = CurrentPose == EPillowCompanionPose::Prone && RoomBrightness > UE_KINDA_SMALL_NUMBER;
    const float SleepAt = bCanRead ? SleepAfterReadingSeconds : DaydreamSeconds;
    // A change in room lighting makes a book available after waking, without waking a sleeping companion.
    if (BedAction == EPillowCompanionBedAction::Sleep || BedActivityTime >= SleepAt)
    {
        if (CurrentPose == EPillowCompanionPose::Prone)
        {
            // Reuse the authored roll in reverse on the same mattress anchor.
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
    const EPillowCompanionBedAction PreviousAction = BedAction;
    AdvanceBedActivity(Step);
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
    Activity.Viewer = Viewer;
    Activity.Clock = ElapsedSeconds;
    Activity.CueTime = 0.0;
    Activity.Pillow = PillowOccluder;
    const bool bProneOnBed = CurrentPose == EPillowCompanionPose::Prone && !IsTransitioningPose();
    Activity.ProneSupport = FMath::FInterpTo(Activity.ProneSupport, bProneOnBed ? 1.0 : 0.0, Step, 7.0);
    MotionRig->GestureHead = FQuat::Identity;
    MotionRig->GestureWave = 0.0;
    MotionRig->GestureStretch = 0.0;
    SmileTarget = ExcitedTarget = 0.0f;

    const bool bAvailable = !bEntering && !bResting && !IsTransitioningPose() && BedAction == EPillowCompanionBedAction::None;
    const bool bSeated = bAvailable && !bStanding && CurrentPose == EPillowCompanionPose::Seated;
    const bool bTurning = IsTurningToViewer();
    const bool bCanInitiate = bAvailable && bAutonomous && !bUserInteracting && !bTurning;
    const bool bPettingNow = bPettingReaction && HandReactionAge < 0.9f;
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    FVector Head;
    const bool bHasHead = GetActionAnchor(Head);
    const FVector ToViewer = bHasHead ? Viewer - Head : Viewer - GetComponentLocation();
    const double ViewerDistance = ToViewer.Length() / Unit;
    const double Facing = ToViewer.GetSafeNormal2D() | GetForwardVector();
    const bool bCanGreet = !bTurning && Facing >= 0.42;
    const bool bNearby = bSeated && bHasHead && Facing > 0.15 && ViewerDistance < (bUserNearby ? 116.0 : 98.0);
    bUserNearby = bNearby;

    if (bCanInitiate)
    {
        NearbyGestureCooldown = FMath::Max(0.0f, NearbyGestureCooldown - Step);
        InvitationCooldown = FMath::Max(0.0f, InvitationCooldown - Step);
        if (!ActiveGesture && !bPettingNow)
        {
            GestureCooldown -= Step;
            if (!bWelcomedUser && GestureCooldown <= 0.0f && (!bSeated || bCanGreet))
            {
                bWelcomedUser = true;
                RequestGesture(bSeated ? EPillowCompanionGesture::Greet : EPillowCompanionGesture::Look);
                GestureCooldown = 5.0f;
            }
            else if (bWelcomedUser && bNearby && NearbyGestureCooldown <= 0.0f)
            {
                const bool bInTouchRange = ViewerDistance >= 34.0 && ViewerDistance <= 53.0
                    && FMath::Abs(ToViewer.Z) < 23.0 * Unit && Facing > 0.54;
                RequestGesture(bInTouchRange ? EPillowCompanionGesture::ReachOut : EPillowCompanionGesture::LeanIn);
                NearbyGestureCooldown = 25.0f;
            }
            else if (bWelcomedUser && GestureCooldown <= 0.0f)
            {
                const TOptional<FVector> Seat = bSeated && Facing > -0.18 && ViewerDistance < 260.0
                    && InvitationCooldown <= 0.0f ? FindInvitationPoint(Viewer) : TOptional<FVector>{};
                if (Seat.IsSet())
                {
                    InvitationPoint = *Seat;
                    RequestGesture(EPillowCompanionGesture::Invite);
                    InvitationCooldown = 48.0f;
                    bAnnounceSeatInvitation = true;
                }
                else
                {
                    const float Choice = GestureRandom.GetFraction();
                    RequestGesture(!bSeated || !bCanGreet || Choice < 0.57f ? EPillowCompanionGesture::Look
                        : (Choice < 0.86f ? EPillowCompanionGesture::Stretch : EPillowCompanionGesture::Greet));
                }
            }
        }
    }
    else if (!bAvailable)
    {
        ActiveGesture.Reset();
    }

    float Envelope = 0.0f;
    const EPillowCompanionGesture Gesture = ActiveGesture.Get(EPillowCompanionGesture::Look);
    if (ActiveGesture && !bTurning)
    {
        if (GestureTime == 0.0f)
        {
            const FVector LocalView = GetComponentTransform().InverseTransformPosition(Viewer);
            GestureYaw = FMath::Clamp(LocalView.Rotation().Yaw, -24.0, 24.0);
        }
        GestureTime += Step;
        const float Duration = GestureDuration(Gesture);
        Envelope = FMath::SmoothStep(0.0f, 0.51f, GestureTime)
            * (1.0f - FMath::SmoothStep(Duration - 0.73f, Duration, GestureTime));
        if (GestureTime >= Duration)
        {
            ActiveGesture.Reset();
        }
    }
    Activity.CueTime = GestureTime;
    Activity.InvitePoint = InvitationPoint;
    Activity.Look = Gesture == EPillowCompanionGesture::Look ? Envelope * (bSeated ? 1.0 : 0.18) : 0.0;
    Activity.Invite = bSeated && Gesture == EPillowCompanionGesture::Invite ? Envelope : 0.0;
    Activity.Lean = bSeated && bNearby && Gesture == EPillowCompanionGesture::LeanIn ? Envelope : 0.0;
    Activity.Reach = bSeated && bNearby && ViewerDistance < 61.0 && Gesture == EPillowCompanionGesture::ReachOut ? Envelope : 0.0;
    const bool bCanDangle = bSeated && bAutonomous && !bUserInteracting && !bTurning;
    Activity.Dangle = FMath::FInterpTo(Activity.Dangle, bCanDangle ? 0.68 : 0.0, Step, bTurning ? 10.0 : 3.5);
    Activity.Daydream = FMath::FInterpTo(Activity.Daydream, bAutonomous && BedAction == EPillowCompanionBedAction::Daydream ? 1.0 : 0.0, Step, 4.0);
    Activity.Reading = FMath::FInterpTo(Activity.Reading, BedAction == EPillowCompanionBedAction::Read ? 1.0 : 0.0, Step, 6.0);
    Activity.Sleeping = FMath::FInterpTo(Activity.Sleeping, bAutonomous && BedAction == EPillowCompanionBedAction::Sleep ? 1.0 : 0.0, Step, 4.0);

    const bool bWave = bAvailable && bCanGreet && Gesture == EPillowCompanionGesture::Greet;
    const bool bStretch = bSeated && Gesture == EPillowCompanionGesture::Stretch;
    MotionRig->GesturePhase = GestureTime;
    MotionRig->GestureWave = bSeated && bWave ? Envelope : 0.0;
    MotionRig->GestureStretch = bStretch ? Envelope * 0.76 : 0.0;
    if (bWave || bStretch)
    {
        MotionRig->GestureHead = FRotator(Envelope * (bWave ? 4.0 : -5.0),
            Envelope * GestureYaw * (bWave ? 1.0 : 0.25), -1.5 * Envelope).Quaternion();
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

    const float Greeting = bWave ? Envelope : 0.0f;
    const float FriendlyCue = static_cast<float>(FMath::Max3(Activity.Invite, Activity.Lean, Activity.Reach));
    const bool bExpressiveTouch = bAutonomous && bPettingNow;
    SmileTarget = FMath::Max3(Greeting * 0.83f, FriendlyCue * 0.74f, bExpressiveTouch ? 0.72f : 0.0f);
    if (bAutonomous && bSeated && bNearby)
    {
        SmileTarget = FMath::Max(SmileTarget, 0.17f);
    }
    ExcitedTarget = FMath::Max(Greeting * FMath::SmoothStep(0.18f, 0.80f, Greeting), bExpressiveTouch ? 0.82f : 0.0f);
}

void UPillowStarsCompanion::UpdateActivityPresentation(float DeltaSeconds, const FVector& Viewer, float Blink, float TouchBlink)
{
    const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxActivityStep);
    SmileWeight = FMath::FInterpTo(SmileWeight, SmileTarget, Step, 7.5f);
    ExcitedWeight = FMath::FInterpTo(ExcitedWeight, ExcitedTarget, Step, 9.0f);
    const bool bSleepFace = bResting || BedAction == EPillowCompanionBedAction::Sleep
        || (!bAutonomous && CurrentPose != EPillowCompanionPose::Seated && StepPose != EPillowCompanionPose::Seated);
    ClosedEyes = FMath::FInterpConstantTo(ClosedEyes, bSleepFace ? 1.0f : Blink, FMath::Max(0.0f, DeltaSeconds), 3.8f);
    MotionRig->SetMorphTarget(SmileMorph, SmileWeight * (1.0f - ExcitedWeight));
    MotionRig->SetMorphTarget(ExcitedMorph, ExcitedWeight);
    MotionRig->SetMorphTarget(BlinkMorph, FMath::Max(ClosedEyes, TouchBlink) * (1.0f - ExcitedWeight));

    FVector Head, LeftHand, RightHand;
    if (ActivityProps && MotionRig->GetActivityAnchors(Head, LeftHand, RightHand))
    {
        const bool bShowActivities = bAutonomous && bViewRenderable && SessionVisibility >= 0.93f && !bResting;
        const bool bSleeping = bShowActivities && BedAction == EPillowCompanionBedAction::Sleep && ClosedEyes >= 0.83f;
        const bool bReading = bShowActivities && BedAction == EPillowCompanionBedAction::Read && RoomBrightness > UE_KINDA_SMALL_NUMBER
            && MotionRig->ActivityPose.Reading >= 0.49;
        ActivityProps->Update(Step, Viewer, Head, LeftHand, RightHand, bSleeping, bReading, RoomBrightness, ActivityVolume);
    }
    else if (ActivityProps)
    {
        ActivityProps->Clear();
    }
}

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

#define LOCTEXT_NAMESPACE "PillowStarsCompanionSocial"

void UPillowStarsCompanion::AdvanceSocialExchange(float Step, const FVector& Viewer,
    const TOptional<FVector>& LeftPalm, const TOptional<FVector>& RightPalm,
    UPillowStarsCompanionDialogue& Dialogue, bool bAllowed)
{
    using ELine = EPillowCompanionLine;
    using ESignal = EPillowSocialSignal;
    using EGesture = EPillowCompanionGesture;

    // A press, touch or lost tracking cancels unfinished gestures. Never displace a menu reply.
    FVector Head;
    if (!bAllowed || !bAutonomous || bResting || Routine != EPillowCompanionRoutine::Normal
        || bConversing || Dialogue.IsConversing() || bUserInteracting || IsTransitioningPose() || IsLyingDown()
        || SessionVisibility < 0.93f || HandReactionAge < (bPettingReaction ? 0.9f : 0.34f)
        || !(Step > 0.0f && Step <= 0.1f) || Viewer.ContainsNaN()
        || !GetActionAnchor(Head) || MotionRig->HasCloseContact())
    {
        if (Social.Spoken != ELine::None && Dialogue.GetLine() == Social.Spoken && !Dialogue.IsConversing())
        {
            Dialogue.Dismiss();
        }
        Social = {};
        return;
    }

    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    const FVector ToViewer = Viewer - Head;
    const double Facing = ToViewer.GetSafeNormal2D() | GetForwardVector();
    const double Range = ToViewer.Size() / Unit;
    const bool bInFront = Facing > 0.18 && Range >= 70.0 && Range <= 350.0;
    const auto Say = [&](const FText& Message, ELine Line, float LookTime)
    {
        if (Dialogue.GetLine() == Social.Spoken || Dialogue.GetLine() == ELine::Invitation) { Dialogue.Dismiss(); }
        Dialogue.Say(Message, Line);
        Social.Spoken = Line;
        Social.Attention = LookTime;
        DeferAutonomousRest();
        // Take one bearing. The eyes lead the head, then let the viewer move independently.
        const FRotator Target = GetComponentTransform().InverseTransformVectorNoScale(ToViewer).Rotation();
        GlanceTarget = FRotator(FMath::Clamp(Target.Pitch, -9.0, 10.0), FMath::Clamp(Target.Yaw, -22.0, 22.0), 0.0);
        GlanceRemaining = FMath::Min(1.55f, LookTime);
        GazeLeadTime = 0.085f;
        bLookingAtRoom = false;
        ApproachGlanceCooldown = 10.0f;
    };
    Social.Attention = FMath::Max(0.0f, Social.Attention - Step);
    Social.Question = FMath::Max(0.0f, Social.Question - Step);
    Social.Invitation = FMath::Max(0.0f, Social.Invitation - Step);

    // The user may answer either a spontaneous invitation or a wave by coming over.
    // Count only a sustained, seated-height approach to the spot she actually patted.
    if (Social.Invitation > 0.0f && ActivityMattress.IsValid() && !bStanding)
    {
        const FVector Offset = (Viewer - InvitationPoint) / Unit;
        const bool bBeside = Offset.SizeSquared2D() < FMath::Square(37.0) && Offset.Z > 39.0 && Offset.Z < 102.0
            && FVector::DistSquared2D(Viewer, GetComponentLocation()) > FMath::Square(25.0 * Unit);
        Social.NearSeat = bBeside ? Social.NearSeat + Step : 0.0f;
        if (Social.NearSeat >= 0.75f && !ActiveGesture && Social.Attention <= 0.0f)
        {
            Social = {};
            Say(LOCTEXT("Welcome", "有你在，真好"), ELine::Welcome, 2.4f);
            return;
        }
    }
    if (!bInFront || ActiveGesture == EGesture::Thanks || ActiveGesture == EGesture::Yawn
        || (Dialogue.GetLine() != ELine::None && Dialogue.GetLine() != Social.Spoken && Dialogue.GetLine() != ELine::Invitation))
    {
        Social.Signals.Reset();
        Social.Pending = ESignal::None;
        return;
    }

    const ESignal Signal = Social.Signals.Advance(Step, Viewer, ActivityViewDirection, Head, Unit, LeftPalm, RightPalm);
    if (Signal != ESignal::None && Social.Pending == ESignal::None)
    {
        Social.Pending = Signal;
        Social.ReplyDelay = Signal == ESignal::Wave ? 0.19f : 0.24f;
    }
    if (Social.Pending == ESignal::None) { return; }
    Social.ReplyDelay -= Step;
    // Finish lowering the waving hand before sending it toward the mattress.
    if (Social.ReplyDelay > 0.0f || ActiveGesture) { return; }
    const ESignal Reply = Social.Pending;
    Social.Pending = ESignal::None;
    const bool bCanOffer = Pace == EPillowCompanionPace::Natural && !bStanding && Range < 240.0
        && Social.Invitation <= 0.0f && InvitationCooldown <= 0.0f && RoomBrightness > 0.05f;
    if (Reply == ESignal::Wave && Social.Invitation <= 0.0f)
    {
        const bool bAsk = bCanOffer && FindInvitationPoint(Viewer).IsSet();
        Social.Question = bAsk ? 9.0f : 0.0f;
        RequestGesture(EGesture::Greet);
        Say(bAsk ? LOCTEXT("Ask", "要坐我旁边吗？") : LOCTEXT("Hello", "嗨，看到你啦"), ELine::Greet, 2.35f);
        return;
    }
    if (Social.Question > 0.0f && bCanOffer)
    {
        // Recheck the mattress at the answer, not only at the question.
        if (const auto Spot = FindInvitationPoint(Viewer))
        {
            OfferSeat(*Spot);
            Say(LOCTEXT("Join", "这里，给你留着呢"), ELine::Invitation, 2.8f);
            return;
        }
    }
    Social.Question = 0.0f;
    Say(Social.Invitation > 0.0f ? LOCTEXT("Here", "嗯，我等你") : LOCTEXT("Nod", "嗯，我在呢"),
        ELine::Nod, 1.8f);
}

#undef LOCTEXT_NAMESPACE

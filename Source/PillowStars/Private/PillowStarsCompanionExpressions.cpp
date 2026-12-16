#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"

#include "Engine/SkeletalMesh.h"

namespace
{
const FName ExpressionNames[] = {
    TEXT("Blink"), TEXT("CompanionSmile"), TEXT("CompanionMouthA"), TEXT("CompanionMouthO"),
    TEXT("CompanionJoy"), TEXT("CompanionRelax"), TEXT("CompanionBrow"),
    TEXT("CompanionSqueeze"), TEXT("CompanionOwo"), TEXT("CompanionBlank"), TEXT("CompanionWink"),
    TEXT("CompanionPuff"), TEXT("CompanionShy"), TEXT("CompanionSparkle"), TEXT("CompanionTear"),
    TEXT("CompanionTease"), TEXT("CompanionSmug"), TEXT("CompanionHeart"), TEXT("CompanionDizzy"),
    TEXT("CompanionSweat"), TEXT("CompanionCat")
};

float FacePulse(float Time, float Start, float Peak, float Hold, float End)
{
    return FMath::SmoothStep(Start, Peak, Time) * (1.0f - FMath::SmoothStep(Hold, End, Time));
}
}

void UPillowStarsCompanion::BindFaceControls()
{
    // Old personal rigs may provide only blink and smile. Resolve names only when swapping meshes.
    static_assert(UE_ARRAY_COUNT(ExpressionNames) == UE_ARRAY_COUNT(FaceControls));
    const USkeletalMesh* Mesh = MotionRig->GetSkeletalMeshAsset();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpressionNames); ++Index)
    {
        FaceControls[Index] = {-1.0f, Mesh && Mesh->FindMorphTarget(ExpressionNames[Index]) != nullptr};
    }
}

float UPillowStarsCompanion::AdvanceBlink(float Step)
{
    // Let the eyes finish reopening and hold the first look after waking.
    // A pending double blink must not close them again halfway through.
    if (ClosedEyes > 0.05f || (Comic.Face != EComicFace::None && Comic.Time >= -0.10f))
    {
        BlinkAge = 1.0f;
        NextBlink = FMath::Max(NextBlink, 1.25f);
        bSecondBlink = false;
        return 0.0f;
    }
    // Independent timing keeps a blink from repeating at the same point in every gesture.
    NextBlink -= Step;
    BlinkAge += Step;
    if (NextBlink <= 0.0f)
    {
        if (ActiveGesture == EPillowCompanionGesture::Yawn
            || ActiveGesture == EPillowCompanionGesture::Thanks || HandReactionAge < 0.65f)
        {
            NextBlink = 1.25f;
            bSecondBlink = false;
        }
        else
        {
            BlinkAge = 0.0f;
            bSecondBlink = !bSecondBlink && ExpressionRandom.GetFraction() < 0.12f;
            NextBlink = bSecondBlink ? 0.33f : ExpressionRandom.FRandRange(3.4f, 6.5f);
        }
    }
    return FacePulse(BlinkAge, 0.0f, 0.08f, 0.14f, 0.28f);
}

void UPillowStarsCompanion::SetDialogueExpression(const UPillowStarsCompanionDialogue* Dialogue)
{
    // Read the bubble's clock. A reply can replace another reply, or a choice
    // can time out, without a second timer drifting out of sync with the text.
    if (!Dialogue || !Dialogue->IsVisible())
    {
        DialogueLine = EPillowCompanionLine::None;
        if (!Dialogue) { DialogueFace = {}; }
        return;
    }
    DialogueLine = Dialogue->GetLine();
    DialogueTime = Dialogue->GetLineAge();
}

void UPillowStarsCompanion::AdvanceDialogueFace(float Step, bool bSleepFace)
{
    const EPillowCompanionLine Line = DialogueLine;
    DialogueLine = EPillowCompanionLine::None;
    if (bSleepFace || bEntering || Routine != EPillowCompanionRoutine::Normal || SessionVisibility < 0.93f)
    {
        DialogueFace = {};
        return;
    }

    // Brief silent accents follow the phrasing of the Chinese bubbles. The
    // gaps are intentional. A hand gesture mustn't separately animate the lips.
    const auto Pulse = [Time = DialogueTime](float Start, float Peak, float Hold, float End)
    {
        return FacePulse(Time, Start, Peak, Hold, End);
    };
    FDialogueFace Goal;
    switch (Line)
    {
    case EPillowCompanionLine::Listening:
        Goal.Brow = 0.32f * Pulse(0.0f, 0.23f, 0.38f, 0.92f);
        Goal.Smile = 0.19f * Pulse(0.15f, 0.56f, 0.93f, 1.60f);
        break;
    case EPillowCompanionLine::Greet:
        Goal.Brow = 0.42f * Pulse(0.0f, 0.18f, 0.27f, 0.64f);
        Goal.MouthA = 0.24f * Pulse(0.10f, 0.24f, 0.30f, 0.46f)
            + 0.15f * Pulse(0.66f, 0.78f, 0.87f, 1.03f);
        Goal.MouthO = 0.16f * Pulse(1.03f, 1.18f, 1.29f, 1.51f);
        Goal.Smile = 0.49f * Pulse(0.08f, 0.45f, 1.48f, 2.15f);
        Goal.Joy = 0.20f * Pulse(0.95f, 1.40f, 1.56f, 2.06f);
        break;
    case EPillowCompanionLine::Sit:
        Goal.MouthA = 0.19f * Pulse(0.09f, 0.21f, 0.26f, 0.43f)
            + 0.13f * Pulse(0.66f, 0.78f, 0.88f, 1.02f);
        Goal.MouthO = 0.16f * Pulse(1.07f, 1.20f, 1.26f, 1.38f)
            + 0.11f * Pulse(1.47f, 1.59f, 1.65f, 1.83f);
        Goal.Smile = 0.37f * Pulse(0.05f, 0.44f, 1.56f, 2.28f);
        Goal.Joy = 0.23f * Pulse(0.13f, 0.43f, 0.57f, 1.02f);
        break;
    case EPillowCompanionLine::LieDown:
        // A closed-mouth "嗯" first, followed by a softer reply.
        Goal.Relax = 0.34f * Pulse(0.01f, 0.27f, 0.39f, 0.82f);
        Goal.MouthA = 0.15f * Pulse(0.68f, 0.93f, 1.10f, 1.30f);
        Goal.MouthO = 0.10f * Pulse(1.29f, 1.42f, 1.51f, 1.76f);
        Goal.Smile = 0.30f * Pulse(0.02f, 0.42f, 1.54f, 2.32f);
        break;
    case EPillowCompanionLine::ChangePose:
        Goal.MouthO = 0.16f * Pulse(0.12f, 0.25f, 0.29f, 0.44f)
            + 0.12f * Pulse(0.90f, 1.08f, 1.23f, 1.47f);
        Goal.MouthA = 0.16f * Pulse(0.39f, 0.53f, 0.61f, 0.82f);
        Goal.Relax = 0.25f * Pulse(0.58f, 1.08f, 1.41f, 2.19f);
        Goal.Smile = 0.24f * Pulse(0.31f, 0.72f, 1.70f, 2.35f);
        break;
    case EPillowCompanionLine::Unavailable:
        Goal.Brow = 0.37f * Pulse(0.05f, 0.34f, 0.62f, 1.28f);
        Goal.MouthA = 0.12f * Pulse(0.21f, 0.32f, 0.37f, 0.50f)
            + 0.13f * Pulse(0.90f, 1.05f, 1.20f, 1.33f);
        Goal.MouthO = 0.11f * Pulse(0.54f, 0.66f, 0.72f, 0.84f)
            + 0.13f * Pulse(1.54f, 1.72f, 1.80f, 1.97f);
        break;
    case EPillowCompanionLine::Invitation:
        Goal.Brow = 0.35f * Pulse(0.06f, 0.29f, 0.46f, 0.78f);
        Goal.MouthO = 0.19f * Pulse(0.11f, 0.30f, 0.47f, 0.63f);
        Goal.MouthA = 0.15f * Pulse(0.71f, 0.86f, 0.93f, 1.07f)
            + 0.21f * Pulse(1.18f, 1.33f, 1.45f, 1.72f);
        Goal.Smile = 0.47f * Pulse(0.16f, 0.72f, 1.90f, 2.74f);
        Goal.Joy = 0.24f * Pulse(1.05f, 1.53f, 1.75f, 2.32f);
        break;
    case EPillowCompanionLine::WindDown:
        Goal.MouthA = 0.13f * Pulse(0.17f, 0.28f, 0.36f, 0.51f)
            + 0.11f * Pulse(0.57f, 0.76f, 0.84f, 1.02f);
        Goal.MouthO = 0.13f * Pulse(1.02f, 1.16f, 1.25f, 1.46f)
            + 0.11f * Pulse(1.82f, 1.97f, 2.09f, 2.28f);
        Goal.Smile = 0.25f * Pulse(0.26f, 0.95f, 2.33f, 3.08f);
        Goal.Relax = 0.31f * Pulse(0.46f, 1.34f, 1.69f, 2.81f);
        break;
    case EPillowCompanionLine::Nod:
        // Keep the lips together on the first beat until the chin starts to lift.
        Goal.Brow = 0.17f * Pulse(0.0f, 0.16f, 0.23f, 0.45f);
        Goal.Relax = 0.19f * Pulse(0.13f, 0.37f, 0.46f, 0.71f);
        Goal.MouthO = 0.14f * Pulse(0.54f, 0.65f, 0.71f, 0.82f);
        Goal.MouthA = 0.16f * Pulse(0.76f, 0.86f, 0.92f, 1.04f)
            + 0.09f * Pulse(1.00f, 1.10f, 1.14f, 1.27f);
        Goal.Smile = 0.35f * Pulse(0.16f, 0.56f, 1.21f, 1.62f);
        break;
    case EPillowCompanionLine::Welcome:
        // A brief breath separates the two halves of the welcome.
        Goal.MouthO = 0.14f * Pulse(0.08f, 0.21f, 0.26f, 0.38f)
            + 0.13f * Pulse(1.39f, 1.53f, 1.60f, 1.73f);
        Goal.MouthA = 0.08f * Pulse(0.33f, 0.42f, 0.46f, 0.55f)
            + 0.17f * Pulse(0.50f, 0.62f, 0.69f, 0.84f)
            + 0.11f * Pulse(1.05f, 1.15f, 1.20f, 1.31f)
            + 0.17f * Pulse(1.25f, 1.36f, 1.40f, 1.53f);
        Goal.Smile = 0.40f * Pulse(0.12f, 0.74f, 1.77f, 2.23f);
        Goal.Relax = 0.23f * Pulse(0.49f, 1.07f, 1.44f, 2.06f);
        break;
    default: break;
    }

    // Keep the hand reaction or yawn in control until it releases the mouth.
    if (HandReactionAge < (bPettingReaction ? 0.9f : 0.34f) || MotionRig->ActivityPose.Yawn > 0.0)
    {
        Goal = {};
    }
    const auto Ease = [Step](float& Weight, float Target, float Rate)
    {
        Weight = FMath::FInterpConstantTo(Weight, Target, Step, Rate);
    };
    Ease(DialogueFace.MouthA, Goal.MouthA, 2.1f);
    Ease(DialogueFace.MouthO, Goal.MouthO, 2.1f);
    Ease(DialogueFace.Smile, Goal.Smile, 1.6f);
    Ease(DialogueFace.Joy, Goal.Joy, 1.2f);
    Ease(DialogueFace.Brow, Goal.Brow, 2.1f);
    Ease(DialogueFace.Relax, Goal.Relax, 1.3f);
}

void UPillowStarsCompanion::UpdateFaceControls(float Step, bool bSleepFace, float Blink, float TouchBlink)
{
    const FPillowCompanionActivityPose& Pose = MotionRig->ActivityPose;
    const float Yawn = static_cast<float>(Pose.Yawn);
    const float Thanks = static_cast<float>(Pose.Thanks);
    const float Blend = static_cast<float>(Pose.PresetBlend);
    const float Wave = static_cast<float>(MotionRig->GestureWave);
    const float Sustained = FMath::SmoothStep(0.0f, 1.0f, ClosedEyes);
    const float Awake = bSleepFace ? 0.0f : 1.0f - Sustained;
    const float ExpressionWeight = Routine == EPillowCompanionRoutine::Normal ? Awake : 0.0f;
    const float Poke = bPettingReaction ? 0.0f : FacePulse(HandReactionAge, 0.06f, 0.14f, 0.18f, 0.34f);
    const float ComicWeight = AdvanceComicFace(Step, bSleepFace);
    AdvanceDialogueFace(Step, bSleepFace);

    // The palm rises before the intake of breath. The lips round on release, then
    // settle before the head lowers. There is no speech or audio tied to this curve.
    const float Inhale = Blend * FacePulse(Yawn, 0.23f, 0.44f, 0.51f, 0.69f);
    const float Exhale = Blend * FacePulse(Yawn, 0.49f, 0.65f, 0.68f, 0.83f);
    const float Close = Blend * FacePulse(Yawn, 0.25f, 0.40f, 0.60f, 0.79f);
    const float Cheek = static_cast<float>(MotionRig->GetCheekContact());
    const float Lap = static_cast<float>(MotionRig->GetLapSupport());
    const float Nuzzle = static_cast<float>(MotionRig->GetNuzzleWeight());
    const float Stroke = static_cast<float>(MotionRig->GetCaressWeight());
    const float Settle = static_cast<float>(FMath::Max3(MotionRig->GetShoulderWeight(),
        MotionRig->GetForeheadWeight(), MotionRig->GetHugWeight()));
    const float Bow = static_cast<float>(MotionRig->GetBellyWeight());
    const float Contentment = FMath::Max3(0.66f * Cheek, Nuzzle, Settle);
    const float Lids = FMath::Max(Sustained, Awake * FMath::Max3(Blink, TouchBlink, FMath::Max(Close, Contentment)));
    const float MouthA = ExpressionWeight * FMath::Max(0.58f * Inhale, DialogueFace.MouthA);
    const float MouthO = ExpressionWeight * FMath::Max(0.22f * Exhale + 0.13f * Poke, DialogueFace.MouthO);
    const float ContactSmile = 0.20f * Cheek + 0.16f * Nuzzle + 0.13f * Lap + 0.14f * Stroke + 0.12f * Settle + 0.18f * Bow;
    const float Smile = FMath::Max3(SmileWeight, DialogueFace.Smile, ContactSmile)
        * Awake * FMath::Max(0.0f, 1.0f - MouthA - MouthO);

    // Only one set of lids may close at once. The VRMs have different amounts of
    // eyelid displacement even for similarly named smile and sleepy expressions.
    const float Appreciation = Blend * FacePulse(Thanks, 0.18f, 0.38f, 0.53f, 0.79f);
    const float PoseJoy = FMath::Max3(0.90f * Appreciation, 0.12f * Wave, static_cast<float>(Pose.Invite) * 0.16f);
    const float Joy = ExpressionWeight * (1.0f - Lids) * FMath::Max(PoseJoy, DialogueFace.Joy);
    const float SoftLook = FMath::Max3(static_cast<float>(Pose.Reading) * 0.16f,
        static_cast<float>(Pose.Daydream) * 0.19f, static_cast<float>(MotionRig->GestureStretch) * 0.34f);
    const float Drowsy = Routine == EPillowCompanionRoutine::Drowsy ? 0.32f : 0.0f;
    RelaxWeight = FMath::FInterpTo(RelaxWeight, FMath::Max3(SoftLook, Drowsy, Inhale * 0.5f), Step, 4.5f);
    const float Relax = Awake * FMath::Max(0.0f, 1.0f - Lids - Joy) * FMath::Max(RelaxWeight, DialogueFace.Relax);
    const float Curious = GlanceRemaining > 0.0f && !bLookingAtRoom ? 0.19f : 0.0f;
    BrowWeight = FMath::FInterpTo(BrowWeight, FMath::Max3(Curious, 0.27f * Wave, 0.52f * Poke), Step, 9.0f);
    const float Brow = ExpressionWeight * FMath::Max(BrowWeight, DialogueFace.Brow) * (1.0f - Joy);

    const float Values[] = {Lids, Smile, MouthA, MouthO, Joy, Relax, Brow};
    ApplyFaceWeights(Values, Comic.Face, ComicWeight);
}

UPillowStarsCompanion::EComicFace UPillowStarsCompanion::ResolveFace(EComicFace Face) const
{
    const auto Supports = [this](EComicFace Choice)
    {
        return Choice != EComicFace::None && FaceControls[BasicFaceCount + static_cast<int32>(Choice)].bSupported;
    };
    if (Supports(Face)) { return Face; }
    // The two smaller exports have no hearts, swirls, sweat drops or cat pupils.
    switch (Face)
    {
    case EComicFace::Heart: Face = EComicFace::Sparkle; break;
    case EComicFace::Dizzy: Face = EComicFace::Puff; break;
    case EComicFace::Sweat: Face = EComicFace::Shy; break;
    case EComicFace::Cat: Face = EComicFace::Owo; break;
    default: return EComicFace::None;
    }
    return Supports(Face) ? Face : EComicFace::None;
}

void UPillowStarsCompanion::PlayComicFace(EComicFace Face, float Delay, float Hold, bool bTouch)
{
    Comic.Face = ResolveFace(Face);
    Comic.Time = -Delay;
    Comic.Hold = Hold * ExpressionRandom.FRandRange(0.94f, 1.06f);
    Comic.bTouch = bTouch;
}

void UPillowStarsCompanion::ReactToComicTouch(bool bStroke)
{
    if (Comic.TouchCooldown > 0.0f || bEntering || bResting || Routine != EPillowCompanionRoutine::Normal
        || CurrentPose != EPillowCompanionPose::Seated || IsTransitioningPose() || SessionVisibility < 0.93f)
    {
        return;
    }
    // The head recoil and reflex blink happen first. Leave the second half of
    // the thank-you bow to its own smile. Sustained contact cannot loop a pose.
    if (bStroke)
    {
        constexpr EComicFace Strokes[] = {EComicFace::Shy, EComicFace::Heart, EComicFace::Cat, EComicFace::Sparkle};
        PlayComicFace(Strokes[Comic.Strokes++ % UE_ARRAY_COUNT(Strokes)], 0.30f, 0.48f, true);
        Comic.TouchCooldown = 2.4f;
    }
    else
    {
        constexpr EComicFace Taps[] = {EComicFace::Squeeze, EComicFace::Blank, EComicFace::Puff,
            EComicFace::Dizzy, EComicFace::Tease, EComicFace::Smug};
        const auto Face = Taps[Comic.Taps++ % UE_ARRAY_COUNT(Taps)];
        PlayComicFace(Face, 0.235f, Face == EComicFace::Blank ? 0.31f : 0.48f, true);
        Comic.TouchCooldown = 1.1f;
    }
}

float UPillowStarsCompanion::AdvanceComicFace(float Step, bool bSleepFace)
{
    Comic.TouchCooldown = FMath::Max(0.0f, Comic.TouchCooldown - Step);
    const auto Line = DialogueLine;
    const bool bNewLine = Line != Comic.Line || DialogueTime < Comic.LastLineTime;
    Comic.Line = Line;
    Comic.LastLineTime = DialogueTime;
    if (MotionRig->HasCloseContact() || bSleepFace || bEntering || bResting || ClosedEyes > 0.01f || IsTransitioningPose()
        || SessionVisibility < 0.93f || Routine != EPillowCompanionRoutine::Normal
        || CurrentPose != EPillowCompanionPose::Seated || ActiveGesture == EPillowCompanionGesture::Yawn
        || Line == EPillowCompanionLine::WindDown || Line == EPillowCompanionLine::LieDown)
    {
        Comic.Face = EComicFace::None;
        return 0.0f;
    }

    const bool bContact = Comic.bTouch && Comic.Face != EComicFace::None;
    const bool bWave = ActiveGesture == EPillowCompanionGesture::Greet;
    const auto Greet = [this](float Delay)
    {
        constexpr EComicFace Faces[] = {EComicFace::Wink, EComicFace::Tease, EComicFace::Owo, EComicFace::Squeeze};
        PlayComicFace(Faces[Comic.Greetings++ % UE_ARRAY_COUNT(Faces)], Delay, 0.46f);
    };
    if (!bContact && bNewLine)
    {
        // End each spoken phrase before borrowing the mouth for a comic beat.
        Comic.Face = EComicFace::None;
        if (DialogueTime < 0.16f)
        {
            switch (Line)
            {
            case EPillowCompanionLine::Listening: PlayComicFace(EComicFace::Owo, 0.48f, 0.56f); break;
            case EPillowCompanionLine::Greet: Greet(1.52f); break;
            case EPillowCompanionLine::Sit:
                PlayComicFace((Comic.Replies++ % 2) ? EComicFace::Smug : EComicFace::Shy, 1.84f, 0.40f);
                break;
            case EPillowCompanionLine::ChangePose: PlayComicFace(EComicFace::Cat, 1.50f, 0.43f); break;
            case EPillowCompanionLine::Invitation: PlayComicFace(EComicFace::Sparkle, 1.75f, 0.64f); break;
            case EPillowCompanionLine::Unavailable:
                PlayComicFace((Comic.Refusals++ % 2) ? EComicFace::Tear : EComicFace::Sweat, 1.98f, 0.35f);
                break;
            default: break;
            }
        }
    }
    if (!bContact && Line == EPillowCompanionLine::None && bWave && GestureTime <= Step)
    {
        Greet(0.88f);
    }
    if (Comic.Face == EComicFace::None) { return 0.0f; }
    Comic.Time += Step;
    if (Comic.Time <= 0.0f) { return 0.0f; }
    // Some VRMs move the iris several centimetres to uncover the drawn eye.
    // A partial weight can expose the inside of the head. Switch these like a cel.
    const bool bCut = Comic.Face == EComicFace::Squeeze || Comic.Face == EComicFace::Blank;
    const float Ease = bCut ? 0.0f : 0.105f;
    if (Comic.Time >= Comic.Hold + 2.0f * Ease)
    {
        Comic.Face = EComicFace::None;
        return 0.0f;
    }
    return bCut ? 1.0f : FacePulse(Comic.Time, 0.0f, Ease, Ease + Comic.Hold, 2.0f * Ease + Comic.Hold);
}

void UPillowStarsCompanion::ApplyFaceWeights(const float (&Base)[BasicFaceCount], EComicFace Face, float Weight)
{
    if (Weight > 0.0f)
    {
        MotionRig->ActivityPose.EyeAim *= 1.0f - Weight;
    }
    const int32 Active = BasicFaceCount + static_cast<int32>(Face);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpressionNames); ++Index)
    {
        FFaceControl& Channel = FaceControls[Index];
        if (!Channel.bSupported) { continue; }
        const float Value = Index < BasicFaceCount ? FMath::Clamp(Base[Index], 0.0f, 1.0f) * (1.0f - Weight)
            : (Index == Active ? Weight : 0.0f);
        if (FMath::Abs(Channel.Applied - Value) > 0.001f || (Channel.Applied != Value && (Value == 0.0f || Value == 1.0f)))
        {
            MotionRig->SetMorphTarget(ExpressionNames[Index], Value);
            Channel.Applied = Value;
        }
    }
}

#if WITH_DEV_AUTOMATION_TESTS
void UPillowStarsCompanion::PreviewComicFace(int32 Index, float Strength)
{
    check(Index >= 0 && Index < ComicFaceCount);
    const auto Face = ResolveFace(static_cast<EComicFace>(Index));
    const float Neutral[BasicFaceCount] = {};
    const bool bCut = Face == EComicFace::Squeeze || Face == EComicFace::Blank;
    ApplyFaceWeights(Neutral, Face, bCut ? (Strength > 0.5f ? 1.0f : 0.0f) : Strength);
}
#endif

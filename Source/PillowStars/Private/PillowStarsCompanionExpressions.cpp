#include "PillowStarsCompanion.h"

#include "Engine/SkeletalMesh.h"

namespace
{
const FName ExpressionNames[] = {
    TEXT("Blink"), TEXT("CompanionSmile"), TEXT("CompanionMouthA"), TEXT("CompanionMouthO"),
    TEXT("CompanionJoy"), TEXT("CompanionRelax"), TEXT("CompanionBrow")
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
    // Independent timing keeps a blink from repeating at the same point in every gesture.
    NextBlink -= Step;
    BlinkAge += Step;
    if (NextBlink <= 0.0f)
    {
        if (ClosedEyes > 0.05f || ActiveGesture == EPillowCompanionGesture::Yawn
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

void UPillowStarsCompanion::UpdateFaceControls(float Step, bool bSleepFace, float Blink, float TouchBlink)
{
    const FPillowCompanionActivityPose& Pose = MotionRig->ActivityPose;
    const float Yawn = static_cast<float>(Pose.Yawn);
    const float Thanks = static_cast<float>(Pose.Thanks);
    const float Blend = static_cast<float>(Pose.PresetBlend);
    const float Wave = static_cast<float>(MotionRig->GestureWave);
    const float Sustained = FMath::SmoothStep(0.0f, 1.0f, ClosedEyes);
    const float Awake = bSleepFace ? 0.0f : 1.0f - Sustained;
    const float Social = Routine == EPillowCompanionRoutine::Normal ? Awake : 0.0f;
    const float Poke = bPettingReaction ? 0.0f : FacePulse(HandReactionAge, 0.06f, 0.14f, 0.18f, 0.34f);

    // The palm rises before the intake of breath. The lips round on release, then
    // settle before the head lowers. There is no speech or audio tied to this curve.
    const float Inhale = Blend * FacePulse(Yawn, 0.23f, 0.44f, 0.51f, 0.69f);
    const float Exhale = Blend * FacePulse(Yawn, 0.49f, 0.65f, 0.68f, 0.83f);
    const float Close = Blend * FacePulse(Yawn, 0.25f, 0.40f, 0.60f, 0.79f);
    const float Lids = FMath::Max(Sustained, Awake * FMath::Max3(Blink, TouchBlink, Close));
    const float MouthA = Social * (0.58f * Inhale + 0.16f * Wave * FacePulse(GestureTime, 0.20f, 0.42f, 0.54f, 0.83f));
    const float MouthO = Social * (0.22f * Exhale + 0.13f * Poke
        + 0.085f * Wave * FacePulse(GestureTime, 0.61f, 0.83f, 0.90f, 1.14f));
    const float Smile = SmileWeight * Awake * FMath::Max(0.0f, 1.0f - MouthA - MouthO);

    // Only one set of lids may close at once. The VRMs have different amounts of
    // eyelid displacement even for similarly named smile and sleepy expressions.
    const float Appreciation = Blend * FacePulse(Thanks, 0.18f, 0.38f, 0.53f, 0.79f);
    const float Joy = Social * (1.0f - Lids) * FMath::Max3(0.90f * Appreciation, 0.12f * Wave,
        static_cast<float>(Pose.Invite) * 0.16f);
    const float SoftLook = FMath::Max3(static_cast<float>(Pose.Reading) * 0.16f,
        static_cast<float>(Pose.Daydream) * 0.19f, static_cast<float>(MotionRig->GestureStretch) * 0.34f);
    const float Drowsy = Routine == EPillowCompanionRoutine::Drowsy ? 0.32f : 0.0f;
    RelaxWeight = FMath::FInterpTo(RelaxWeight, FMath::Max3(SoftLook, Drowsy, Inhale * 0.5f), Step, 4.5f);
    const float Relax = Awake * FMath::Max(0.0f, 1.0f - Lids - Joy) * RelaxWeight;
    const float Curious = GlanceRemaining > 0.0f && !bLookingAtRoom ? 0.19f : 0.0f;
    BrowWeight = FMath::FInterpTo(BrowWeight, FMath::Max3(Curious, 0.27f * Wave, 0.52f * Poke), Step, 9.0f);
    const float Brow = Social * BrowWeight * (1.0f - Joy);

    const float Values[] = {Lids, Smile, MouthA, MouthO, Joy, Relax, Brow};
    static_assert(UE_ARRAY_COUNT(Values) == UE_ARRAY_COUNT(ExpressionNames));
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
    {
        FFaceControl& Channel = FaceControls[Index];
        if (!Channel.bSupported) { continue; }
        const float Value = FMath::Clamp(Values[Index], 0.0f, 1.0f);
        if (FMath::Abs(Channel.Applied - Value) > 0.001f || (Channel.Applied != Value && (Value == 0.0f || Value == 1.0f)))
        {
            MotionRig->SetMorphTarget(ExpressionNames[Index], Value);
            Channel.Applied = Value;
        }
    }
}

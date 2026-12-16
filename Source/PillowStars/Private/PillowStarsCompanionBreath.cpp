#include "PillowStarsCompanion.h"

void FPillowCompanionBreath::Advance(float DeltaSeconds, float Calm, float Yawn, float YawnBlend, bool bVoice)
{
    if (DeltaSeconds <= 0.0f || !FMath::IsFinite(DeltaSeconds)) { return; }
    const float Step = FMath::Min(DeltaSeconds, 1.0f / 15.0f);
    const auto Follow = [Step](float Rate) { return 1.0f - FMath::Exp(-Rate * Step); };
    Ease = FMath::Lerp(Ease, FMath::Clamp(Calm, 0.0f, 1.0f), Follow(0.75f));

    // Only pick new timing at the bottom of the breath. The shared trough
    // and flat tangents keep the chest still during the end-expiratory pause.
    const auto BeginCycle = [this]()
    {
        Period = Random.FRandRange(4.35f, 5.45f);
        Inhale = Random.FRandRange(0.32f, 0.395f);
        ExhaleEnd = Random.FRandRange(0.84f, 0.945f);
        Depth = Random.FRandRange(1.40f, 1.76f);
    };
    if (Period == 0.0f)
    {
        if (Random.GetInitialSeed() == 0) { Random.GenerateNewSeed(); }
        BeginCycle();
        Depth = 1.60f;
        Phase = 0.5f * Inhale; // Enter from the neutral pose, mid-inhale.
    }
    const float Duration = Period * (1.0f + 0.40f * Ease);
    Phase += Step / Duration;
    if (Phase >= 1.0f)
    {
        const float Remainder = (Phase - 1.0f) * Period;
        BeginCycle();
        Phase = Remainder / Period;
    }
    const float Air = FMath::SmoothStep(0.0f, Inhale, Phase) - FMath::SmoothStep(Inhale, ExhaleEnd, Phase);
    // Airflow peaks halfway down the same smoothstep that lowers the chest.
    const float OutPhase = FMath::Clamp((Phase - Inhale) / (ExhaleEnd - Inhale), 0.0f, 1.0f);
    Exhale = bVoice ? 0.0f : 4.0f * OutPhase * (1.0f - OutPhase);
    float Target = (Depth * Air - 0.80f) * (1.0f - 0.30f * Ease);

    // A yawn replaces the current inhale. Return to the same point in the
    // cycle when the hand drops, including when a user interrupts the cue.
    const float Cue = FMath::SmoothStep(0.0f, 0.22f, Yawn) * FMath::Clamp(YawnBlend, 0.0f, 1.0f);
    YawnWeight = FMath::Lerp(YawnWeight, Cue, Follow(10.0f));
    if (Cue > 0.0f)
    {
        const float In = FMath::Clamp((Yawn - 0.12f) / 0.34f, 0.0f, 1.0f);
        const float Out = FMath::Clamp((Yawn - 0.50f) / 0.33f, 0.0f, 1.0f);
        const float Fill = FMath::SmoothStep(0.0f, 1.0f, In) - FMath::SmoothStep(0.0f, 1.0f, Out);
        Target = FMath::Lerp(Target, 1.68f * Fill - 0.64f, YawnWeight);
        if (YawnWeight > 0.95f) { Phase = In * Inhale + Out * (ExhaleEnd - Inhale); }
    }

    // CreateCompanionSleep.py has two 3.2 s breaths per audio loop.
    // Follow the sound clock through hitches, but bound the pose change.
    // Align peak chest velocity with the sound, allowing for chest lag.
    if (bVoice)
    {
        VoiceSeconds = VoiceBlend > 0.0f ? FMath::Fmod(VoiceSeconds + DeltaSeconds, 6.4f) : 0.0f;
        VoiceBlend = FMath::Min(VoiceBlend + Step * 0.80f, 1.0f);
        const float T = FMath::Fmod(VoiceSeconds, 3.2f) + 0.09f;
        const float In = FMath::Clamp((T - 0.19f) / 0.97f, 0.0f, 1.0f);
        const float Out = FMath::Clamp((T - 1.42f) / 1.46f, 0.0f, 1.0f);
        const float Fill = FMath::SmoothStep(0.0f, 1.0f, In) - FMath::SmoothStep(0.0f, 1.0f, Out);
        const float VoiceDepth = VoiceSeconds < 3.2f ? 0.74f : 0.68f;
        Target = FMath::Lerp(Target, VoiceDepth * Fill - 0.37f, FMath::SmoothStep(0.0f, 1.0f, VoiceBlend));
        if (VoiceBlend >= 1.0f) { Phase = In * Inhale + Out * (ExhaleEnd - Inhale); }
    }
    else
    {
        VoiceBlend = 0.0f;
    }

    const float Limit = Step * FMath::Lerp(1.78f, 1.14f, Ease);
    Chest += FMath::Clamp((Target - Chest) * Follow(10.0f), -Limit, Limit);
    Shoulder = FMath::Lerp(Shoulder, Chest, Follow(5.0f));
}

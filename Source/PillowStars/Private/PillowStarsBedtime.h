#pragma once

#include "CoreMinimal.h"
#include "PillowStarsMix.h"

enum class EPillowScene : uint8
{
    Night,
    Stars,
    Rain,
    Moon,
    Fireflies,
    Embers,
};

struct FPillowNightProgram
{
    EPillowControl Control;
    EPillowControl SceneControl;
    EPillowScene Scene;
    EPillowControl Recording;
    int32 Minutes;
    int32 Art;
    EPillowControl Layer;
    EPillowControl Collection;
    bool bBreath;
    FText Name;
    FText Description;

    static const FPillowNightProgram* Find(EPillowControl Control);
    static const FPillowNightProgram* ForScene(EPillowControl Control);
    static const FPillowNightProgram* ForScene(EPillowScene Scene);
};

// The editor never writes through to a running timer until the user confirms.
struct FPillowTimerDraft
{
    static constexpr int32 MaxMinutes = 120;
    static constexpr int32 MaxFadeMinutes = 10;
    int32 Minutes = 45;
    int32 FadeMinutes = 0; // First stop is the standard 75 s, followed by 2, 3, ... minutes.

    int32 MaxFadeIndex() const { return FMath::Clamp(Minutes - 2, 0, MaxFadeMinutes - 1); }
    void SetMinutes(int32 Value)
    {
        Minutes = FMath::Clamp(Value, 1, MaxMinutes);
        FadeMinutes = MaxFadeIndex() ? FMath::Min(FadeMinutes, MaxFadeIndex() + 1) : 0;
    }
    void SetDurationFraction(float Value)
    {
        SetMinutes(1 + FMath::RoundToInt(FMath::Clamp(Value, 0.0f, 1.0f) * (MaxMinutes - 1)));
    }
    void SetFadeFraction(float Value)
    {
        const int32 Index = FMath::RoundToInt(FMath::Clamp(Value, 0.0f, 1.0f) * MaxFadeIndex());
        FadeMinutes = Index ? Index + 1 : 0;
    }
    float DurationFraction() const { return static_cast<float>(Minutes - 1) / (MaxMinutes - 1); }
    float FadeFraction() const { return FadeMinutes > 0 ? static_cast<float>(FadeMinutes - 1) / MaxFadeIndex() : 0.0f; }
};

// Timer attenuation is independent of the user's volume, sky and passthrough sliders.
// Holding the two gains separately keeps an extension from relighting a dark room.
struct FPillowWindDown
{
    float AudioCeiling = 1.0f;
    float LightCeiling = 1.0f;
    static constexpr double WindDownSeconds = 45.0;
    static constexpr double LightStartSeconds = 75.0;
    static constexpr double DarkSeconds = 15.0;
    static constexpr int32 ExtensionMinutes = 5;
    int32 FadeMinutes = 0;
    double FadeSeconds = LightStartSeconds;

    void Configure(int32 Minutes, int32 InFadeMinutes)
    {
        *this = {};
        if (InFadeMinutes >= 2 && InFadeMinutes <= FPillowTimerDraft::MaxFadeMinutes && InFadeMinutes < Minutes)
        {
            FadeMinutes = InFadeMinutes;
            FadeSeconds = FadeMinutes * 60.0;
        }
        else if (Minutes == 1) { FadeSeconds = 60.0; }
    }

    double AudioStartSeconds() const { return FadeSeconds * (WindDownSeconds / LightStartSeconds); }

    static double Sample(double Remaining)
    {
        // Same 10 Hz wall-clock sample for the fade and the extension boundary.
        return FMath::FloorToDouble(FMath::Max(0.0, Remaining) * 10.0) * 0.1;
    }

    static float GainAt(double Remaining, double Start = WindDownSeconds)
    {
        return 0.40f + 0.60f * FMath::SmoothStep(0.0f, static_cast<float>(Start), static_cast<float>(Remaining));
    }

    static float LightAt(double Remaining, double Start = LightStartSeconds)
    {
        return FMath::SmoothStep(static_cast<float>(DarkSeconds), static_cast<float>(Start), static_cast<float>(Remaining));
    }

    float AudioGain(double Remaining) const
    {
        return Remaining >= AudioStartSeconds() ? AudioCeiling : AudioCeiling * GainAt(Sample(Remaining), AudioStartSeconds());
    }
    float LightGain(double Remaining) const
    {
        return Remaining >= FadeSeconds ? LightCeiling : LightCeiling * LightAt(Sample(Remaining), FadeSeconds);
    }

    void ExtendAt(double Remaining)
    {
        if (Remaining >= FadeSeconds) { return; }
        AudioCeiling = AudioGain(Remaining);
        LightCeiling = LightGain(Remaining);
        // A long fade may exceed the new time left. Start the next curve at the
        // captured levels, keeping the original preference for saved routines.
        FadeSeconds = FMath::Min(FadeSeconds, Sample(Remaining + ExtensionMinutes * 60.0));
    }
};

struct FPillowBedtimeSession
{
    const FPillowNightProgram* Program = nullptr;
    double Start = 0.0;
    FPillowWindDown PreviousWindDown;
    bool bDrowsy = false;
    double LightTransitionStart = 0.0;
    float LightFrom = 1.0f;
    bool bGuiding = false;
    EPillowScene SkyToRestore = EPillowScene::Stars;
    EPillowScene PreviousScene = EPillowScene::Stars;
    FPillowSavedMix PreviousMix;
    EPillowControl PreviousNature = EPillowControl::Brook;
    bool bPreviousConstellations = false;
    float PreviousSkyBrightness = 1.0f;
    bool bRestoreSkyBrightness = false;
    int32 PreviousMinutes = 0;
    double PreviousDeadline = 0.0;

    float QuietTarget() const { return bDrowsy ? 0.24f : 1.0f; }
    float QuietDuration() const { return bDrowsy ? 25.0f : 8.0f; }

    float QuietLight(double Now) const
    {
        const float Target = QuietTarget();
        if (LightFrom == Target || Now - LightTransitionStart >= QuietDuration()) { return Target; }
        const float Elapsed = static_cast<float>(FPillowWindDown::Sample(Now - LightTransitionStart));
        return FMath::Lerp(LightFrom, Target, FMath::SmoothStep(0.0f, QuietDuration(), Elapsed));
    }

    void SetDrowsy(bool bNewValue, double Now)
    {
        LightFrom = QuietLight(Now);
        LightTransitionStart = Now;
        bDrowsy = bNewValue;
        if (bDrowsy) { bGuiding = false; }
    }
};

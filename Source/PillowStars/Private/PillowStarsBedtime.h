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

// Timer attenuation is independent of the user's volume, sky and passthrough sliders.
// Holding the two gains separately keeps an extension from relighting a dark room.
struct FPillowWindDown
{
    float AudioCeiling = 1.0f;
    float LightCeiling = 1.0f;
    static constexpr double WindDownSeconds = 45.0;
    static constexpr double LightStartSeconds = 75.0;
    static constexpr double DarkSeconds = 15.0;

    static double Sample(double Remaining)
    {
        // Same 10 Hz wall-clock sample for the fade and the extension boundary.
        return FMath::FloorToDouble(FMath::Max(0.0, Remaining) * 10.0) * 0.1;
    }

    static float GainAt(double Remaining)
    {
        return 0.40f + 0.60f * FMath::SmoothStep(0.0f, static_cast<float>(WindDownSeconds), static_cast<float>(Remaining));
    }

    static float LightAt(double Remaining)
    {
        return FMath::SmoothStep(static_cast<float>(DarkSeconds), static_cast<float>(LightStartSeconds), static_cast<float>(Remaining));
    }

    void ExtendAt(double Remaining)
    {
        const double Left = Sample(Remaining);
        AudioCeiling *= GainAt(Left);
        LightCeiling *= LightAt(Left);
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

    float QuietLight(double Now) const
    {
        const float Target = bDrowsy ? 0.24f : 1.0f;
        if (LightFrom == Target) { return Target; }
        const float Duration = bDrowsy ? 25.0f : 8.0f;
        const float Elapsed = static_cast<float>(FPillowWindDown::Sample(Now - LightTransitionStart));
        return FMath::Lerp(LightFrom, Target, FMath::SmoothStep(0.0f, Duration, Elapsed));
    }

    void SetDrowsy(bool bNewValue, double Now)
    {
        LightFrom = QuietLight(Now);
        LightTransitionStart = Now;
        bDrowsy = bNewValue;
        if (bDrowsy) { bGuiding = false; }
    }
};

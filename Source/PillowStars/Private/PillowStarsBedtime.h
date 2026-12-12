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
};

struct FPillowBedtimeSession
{
    const FPillowNightProgram* Program = nullptr;
    double Start = 0.0;
    double RecoveryStart = 0.0;
    float RecoveryGain = 1.0f;
    bool bGuiding = false;
    EPillowScene SkyToRestore = EPillowScene::Stars;
    EPillowScene PreviousScene = EPillowScene::Stars;
    FPillowSavedMix PreviousMix;
    EPillowControl PreviousNature = EPillowControl::Brook;
    bool bPreviousConstellations = false;
    int32 PreviousMinutes = 0;
    double PreviousDeadline = 0.0;

    static constexpr double WindDownSeconds = 45.0;

    static float GainAt(double Remaining)
    {
        return 0.40f + 0.60f * FMath::SmoothStep(0.0f, static_cast<float>(WindDownSeconds), static_cast<float>(Remaining));
    }
};

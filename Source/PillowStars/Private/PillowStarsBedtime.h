#pragma once

#include "CoreMinimal.h"
#include "PillowStarsPanelLayout.h"

enum class EPillowScene : uint8
{
    Night,
    Stars,
    Rain,
    Moon,
};

struct FPillowNightProgram
{
    EPillowControl Control;
    EPillowScene Scene;
    EPillowControl Recording;
    int32 Minutes;
    int32 Art;
    bool bRain;
    bool bBreath;
    FText Name;
    FText Description;

    static const FPillowNightProgram* Find(EPillowControl Control);
};

struct FPillowBedtimeSession
{
    const FPillowNightProgram* Program = nullptr;
    double Start = 0.0;
    bool bGuiding = false;
    EPillowScene SkyToRestore = EPillowScene::Stars;
    EPillowScene PreviousScene = EPillowScene::Stars;
    EPillowControl PreviousRecording = EPillowControl::None;
    bool bPreviousRain = false;
    bool bPreviousNoise = false;
    bool bPreviousConstellations = false;
    int32 PreviousMinutes = 0;
    double PreviousDeadline = 0.0;

    static constexpr double WindDownSeconds = 45.0;

    static float GainAt(double Remaining)
    {
        return 0.40f + 0.60f * FMath::SmoothStep(0.0f, static_cast<float>(WindDownSeconds), static_cast<float>(Remaining));
    }
};

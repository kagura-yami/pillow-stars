#pragma once

#include "PillowStarsBedtime.h"

// A reusable starting point, never a snapshot of the running session or room.
struct FPillowRoutine
{
    static constexpr int32 Count = 3;

    EPillowScene Scene = EPillowScene::Stars;
    FPillowSavedMix Mix;
    float SkyBrightness = 1.0f;
    int32 Minutes = 0;
    bool bConstellations = false;
    bool bBreath = false;
    int32 FadeMinutes = 0; // Zero keeps the original 75-second fade.

    bool Save(const FString& Path) const;
    static TOptional<FPillowRoutine> Load(const FString& Path);
};

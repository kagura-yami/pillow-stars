#pragma once

#include "PillowStarsPanelLayout.h"
#include "Containers/UnrealString.h"

struct FPillowMixLevels
{
    float Rain = 1.0f;
    float Noise = 1.0f;
    float Nature = 1.0f;
    float Companion = 1.0f;
};

struct FPillowSavedMix
{
    FPillowMixLevels Levels;
    bool bRain = false;
    bool bNoise = false;
    EPillowControl Recording = EPillowControl::None;

    bool HasAudibleLayer() const;
    bool Save(const FString& Path) const;
    static TOptional<FPillowSavedMix> Load(const FString& Path);
};

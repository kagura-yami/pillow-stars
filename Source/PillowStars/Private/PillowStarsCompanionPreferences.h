#pragma once

#include "PillowStarsPanelLayout.h"
#include "Containers/UnrealString.h"

enum class EPillowCompanionPace : uint8
{
    Natural,
    Gradual,
    Quiet,
};

struct FPillowCompanionPreferences
{
    EPillowCompanionPace Pace = EPillowCompanionPace::Natural;
    bool bRememberAvatar = true;
    EPillowControl Avatar = EPillowControl::AvatarVictoria;
    bool bASMR = true;

    bool Save(const FString& Path) const;
    static FPillowCompanionPreferences Load(const FString& Path);
};

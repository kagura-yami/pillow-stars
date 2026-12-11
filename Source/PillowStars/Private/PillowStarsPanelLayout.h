#pragma once

#include "Math/Vector2D.h"
#include "Misc/Optional.h"
#include "Templates/Function.h"

enum class EPillowPanelPage : uint8
{
    Scene,
    Audio,
    Companion,
};

enum class EPillowControl : uint8
{
    None,
    Move,
    Stars,
    Constellations,
    Meteors,
    Rain,
    Noise,
    Companion,
    Timer,
    VolumeSlider,
    Goodnight,
    Close,
    NightScene,
    RainScene,
    MoonScene,
    BrightnessSlider,
    Ocean,
    Brook,
    Crickets,
    BedsidePlacement,
    BedsideLower,
    BedsideHigher,
    SceneScan,
    CompanionPose,
    CompanionSupine,
    CompanionSide,
    CompanionProne,
    ForestWind,
    Campfire,
    PageScene,
    PageAudio,
    PageCompanion,
    AvatarVictoria,
    AvatarEku,
    AvatarLime,
    AvatarChiffon,
    AvatarChocolat,
    MeasureBed,
};

struct FPillowControlBounds
{
    EPillowControl Control;
    int32 X;
    int32 Y;
    int32 Width;
    int32 Height;

    bool Contains(const FVector2D& Point) const
    {
        return Point.X >= X && Point.X < X + Width && Point.Y >= Y && Point.Y < Y + Height;
    }
};

namespace PillowPanelLayout
{
inline const FVector2D Size(1080, 390);
inline constexpr FPillowControlBounds BrightnessSlider{EPillowControl::BrightnessSlider, 28, 313, 314, 65};
inline constexpr FPillowControlBounds VolumeSlider{EPillowControl::VolumeSlider, 364, 313, 314, 65};
inline constexpr double TrackInset = 18.0;

inline constexpr FPillowControlBounds Controls[] = {
    {EPillowControl::PageScene,       26,  14, 122,  54},
    {EPillowControl::PageAudio,      158,  14, 122,  54},
    {EPillowControl::PageCompanion,  290,  14, 122,  54},
    {EPillowControl::Move,           496,  14, 216,  54},
    {EPillowControl::Close,          934,  14, 120,  54},

    {EPillowControl::NightScene,      26,  98, 332,  66},
    {EPillowControl::Stars,          374,  98, 332,  66},
    {EPillowControl::RainScene,      722,  98, 332,  66},
    {EPillowControl::MoonScene,       26, 178, 332,  66},
    {EPillowControl::Constellations, 374, 178, 332,  66},
    {EPillowControl::Meteors,        722, 178, 332,  66},

    {EPillowControl::Rain,            26,  98, 224,  66},
    {EPillowControl::Noise,           26, 178, 224,  66},
    {EPillowControl::Ocean,          284,  98, 246,  66},
    {EPillowControl::Brook,          546,  98, 246,  66},
    {EPillowControl::Crickets,       808,  98, 246,  66},
    {EPillowControl::ForestWind,     284, 178, 246,  66},
    {EPillowControl::Campfire,       546, 178, 246,  66},

    {EPillowControl::AvatarVictoria,  26,  98, 196,  66},
    {EPillowControl::AvatarEku,      234,  98, 192,  66},
    {EPillowControl::AvatarLime,     438,  98, 192,  66},
    {EPillowControl::AvatarChiffon,  642,  98, 192,  66},
    {EPillowControl::AvatarChocolat, 846,  98, 208,  66},
    {EPillowControl::Companion,       26, 178, 224,  66},
    {EPillowControl::BedsidePlacement, 266, 178, 166, 66},
    {EPillowControl::SceneScan,      448, 178, 215,  66},
    {EPillowControl::BedsideLower,   679, 178, 116,  66},
    {EPillowControl::BedsideHigher,  811, 178, 116,  66},
    {EPillowControl::MeasureBed,    940, 178, 114,  66},
    {EPillowControl::CompanionPose,  502, 255, 130,  42},
    {EPillowControl::CompanionSupine, 642, 255, 130, 42},
    {EPillowControl::CompanionSide,  782, 255, 130,  42},
    {EPillowControl::CompanionProne, 922, 255, 132,  42},

    BrightnessSlider,
    VolumeSlider,
    {EPillowControl::Timer,          710, 316, 164,  58},
    {EPillowControl::Goodnight,      890, 316, 164,  58},
};

inline TOptional<EPillowPanelPage> GetControlPage(EPillowControl Control)
{
    switch (Control)
    {
    case EPillowControl::NightScene:
    case EPillowControl::Stars:
    case EPillowControl::RainScene:
    case EPillowControl::MoonScene:
    case EPillowControl::Constellations:
    case EPillowControl::Meteors:
        return EPillowPanelPage::Scene;
    case EPillowControl::Rain:
    case EPillowControl::Noise:
    case EPillowControl::Ocean:
    case EPillowControl::Brook:
    case EPillowControl::Crickets:
    case EPillowControl::ForestWind:
    case EPillowControl::Campfire:
        return EPillowPanelPage::Audio;
    case EPillowControl::AvatarVictoria:
    case EPillowControl::AvatarEku:
    case EPillowControl::AvatarLime:
    case EPillowControl::AvatarChiffon:
    case EPillowControl::AvatarChocolat:
    case EPillowControl::Companion:
    case EPillowControl::BedsidePlacement:
    case EPillowControl::BedsideLower:
    case EPillowControl::BedsideHigher:
    case EPillowControl::MeasureBed:
    case EPillowControl::SceneScan:
    case EPillowControl::CompanionPose:
    case EPillowControl::CompanionSupine:
    case EPillowControl::CompanionSide:
    case EPillowControl::CompanionProne:
        return EPillowPanelPage::Companion;
    default:
        return {};
    }
}

inline bool IsSlider(EPillowControl Control)
{
    return Control == EPillowControl::BrightnessSlider || Control == EPillowControl::VolumeSlider;
}

inline bool IsBedsideHeightControl(EPillowControl Control)
{
    return Control == EPillowControl::BedsideLower || Control == EPillowControl::BedsideHigher;
}

inline bool IsCompanionPoseControl(EPillowControl Control)
{
    return Control == EPillowControl::CompanionPose || Control == EPillowControl::CompanionSupine
        || Control == EPillowControl::CompanionSide || Control == EPillowControl::CompanionProne;
}

inline float SliderFraction(EPillowControl Control, double X)
{
    const FPillowControlBounds& Bounds = Control == EPillowControl::BrightnessSlider ? BrightnessSlider : VolumeSlider;
    return static_cast<float>(FMath::Clamp((X - Bounds.X - TrackInset) / (Bounds.Width - 2.0 * TrackInset), 0.0, 1.0));
}

inline EPillowControl HitTest(const FVector2D& Point, EPillowPanelPage Page, TFunctionRef<bool(EPillowControl)> IsVisible)
{
    for (const FPillowControlBounds& Bounds : Controls)
    {
        if (Bounds.Contains(Point))
        {
            const TOptional<EPillowPanelPage> ControlPage = GetControlPage(Bounds.Control);
            if ((!ControlPage.IsSet() || ControlPage.GetValue() == Page) && IsVisible(Bounds.Control))
            {
                return Bounds.Control;
            }
        }
    }
    return EPillowControl::None;
}
}

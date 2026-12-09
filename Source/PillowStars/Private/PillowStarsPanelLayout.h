#pragma once

#include "Math/Vector2D.h"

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
inline const FVector2D Size(1080, 342);
inline constexpr FPillowControlBounds BrightnessSlider{EPillowControl::BrightnessSlider, 25, 252, 322, 68};
inline constexpr FPillowControlBounds VolumeSlider{EPillowControl::VolumeSlider, 372, 252, 322, 68};
inline constexpr double TrackInset = 18.0;

inline constexpr FPillowControlBounds Controls[] = {
    {EPillowControl::Move,           332,   3, 318,  48},
    {EPillowControl::NightScene,      25,  63, 157,  70},
    {EPillowControl::Stars,          194,  63, 157,  70},
    {EPillowControl::RainScene,      363,  63, 157,  70},
    {EPillowControl::MoonScene,      532,  63, 157,  70},
    {EPillowControl::Constellations, 728,  63, 148,  70},
    {EPillowControl::Meteors,        891,  63, 163,  70},
    {EPillowControl::Rain,            25, 157, 112,  70},
    {EPillowControl::Noise,          146, 157, 112,  70},
    {EPillowControl::Ocean,          267, 157, 112,  70},
    {EPillowControl::Brook,          388, 157, 112,  70},
    {EPillowControl::Crickets,       509, 157, 112,  70},
    {EPillowControl::ForestWind,     630, 157, 112,  70},
    {EPillowControl::Campfire,       751, 157, 112,  70},
    {EPillowControl::Companion,      870, 157,  89,  70},
    {EPillowControl::BedsidePlacement, 963, 157, 91,  70},
    {EPillowControl::BedsideLower,   224,   8,  82,  39},
    {EPillowControl::BedsideHigher,  663,   8,  82,  39},
    {EPillowControl::SceneScan,       25,   8, 173,  39},
    {EPillowControl::CompanionPose,  756,   8,  70,  39},
    {EPillowControl::CompanionSupine, 832,  8,  70,  39},
    {EPillowControl::CompanionSide,  908,   8,  70,  39},
    {EPillowControl::CompanionProne, 984,   8,  70,  39},
    BrightnessSlider,
    VolumeSlider,
    {EPillowControl::Timer,          724, 254, 118,  64},
    {EPillowControl::Goodnight,      850, 254,  98,  64},
    {EPillowControl::Close,          955, 254,  99,  64},
};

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

inline EPillowControl HitTest(const FVector2D& Point)
{
    for (const FPillowControlBounds& Bounds : Controls)
    {
        if (Bounds.Contains(Point))
        {
            return Bounds.Control;
        }
    }
    return EPillowControl::None;
}
}

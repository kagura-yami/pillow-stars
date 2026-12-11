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

struct FPillowPanelSurface
{
    FVector2D Position;
    FVector2D Size;
    double Radius;

    bool Contains(const FVector2D& Point) const
    {
        const FVector2D Local = Point - Position;
        if (Local.X < 0.0 || Local.Y < 0.0 || Local.X >= Size.X || Local.Y >= Size.Y)
        {
            return false;
        }
        const FVector2D CornerCenter(FMath::Clamp(Local.X, Radius, Size.X - Radius),
            FMath::Clamp(Local.Y, Radius, Size.Y - Radius));
        return (Local - CornerCenter).SizeSquared() <= FMath::Square(Radius);
    }
};

namespace PillowPanelLayout
{
inline const FVector2D Size(1080, 558);
inline const FPillowPanelSurface Window{FVector2D(16, 12), FVector2D(1048, 458), 39.0};
inline const FPillowPanelSurface Navigation{FVector2D(263, 487), FVector2D(554, 62), 31.0};
inline constexpr FPillowControlBounds BrightnessSlider{EPillowControl::BrightnessSlider, 222, 384, 183, 65};
inline constexpr FPillowControlBounds VolumeSlider{EPillowControl::VolumeSlider, 550, 384, 128, 65};
inline constexpr double TrackInset = 10.0;
inline constexpr double SliderTrackY = 29.0;

inline constexpr FPillowControlBounds Controls[] = {
    {EPillowControl::PageScene,      271,  493, 174, 50},
    {EPillowControl::PageAudio,      453,  493, 174, 50},
    {EPillowControl::PageCompanion,  635,  493, 174, 50},
    {EPillowControl::Move,           452,   28, 176, 54},
    {EPillowControl::Close,          912,   28, 122, 54},

    {EPillowControl::NightScene,      46,  144, 247, 94},
    {EPillowControl::Stars,          307,  144, 247, 94},
    {EPillowControl::RainScene,       46,  253, 247, 94},
    {EPillowControl::MoonScene,      307,  253, 247, 94},
    {EPillowControl::Constellations, 607,  152, 427, 78},
    {EPillowControl::Meteors,        607,  261, 427, 78},

    {EPillowControl::Rain,            46,  152, 252, 78},
    {EPillowControl::Noise,           46,  261, 252, 78},
    {EPillowControl::Ocean,          347,  152, 219, 78},
    {EPillowControl::Brook,          580,  152, 219, 78},
    {EPillowControl::Crickets,       813,  152, 221, 78},
    {EPillowControl::ForestWind,     347,  261, 219, 78},
    {EPillowControl::Campfire,       580,  261, 219, 78},

    {EPillowControl::AvatarVictoria,  46,  151, 187, 72},
    {EPillowControl::AvatarEku,      246,  151, 186, 72},
    {EPillowControl::AvatarLime,     445,  151, 186, 72},
    {EPillowControl::AvatarChiffon,  644,  151, 186, 72},
    {EPillowControl::AvatarChocolat, 843,  151, 191, 72},
    {EPillowControl::Companion,       46,  248, 190, 72},
    {EPillowControl::BedsidePlacement, 250, 248, 152, 72},
    {EPillowControl::MeasureBed,     416,  248, 152, 72},
    {EPillowControl::SceneScan,      582,  248, 194, 72},
    {EPillowControl::BedsideLower,   790,  248, 115, 72},
    {EPillowControl::BedsideHigher,  919,  248, 115, 72},
    {EPillowControl::CompanionPose,   502, 326, 130, 42},
    {EPillowControl::CompanionSupine, 636, 326, 130, 42},
    {EPillowControl::CompanionSide,   770, 326, 130, 42},
    {EPillowControl::CompanionProne,  904, 326, 130, 42},

    BrightnessSlider,
    VolumeSlider,
    {EPillowControl::Timer,          704, 391, 152,  54},
    {EPillowControl::Goodnight,      872, 391, 162,  54},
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

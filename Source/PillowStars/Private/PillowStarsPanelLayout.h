#pragma once

#include "Math/Vector2D.h"
#include "Misc/Optional.h"

enum class EPillowPanelPage : uint8
{
    Scene,
    Audio,
    Companion,
    Timer,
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
    UndoCorner,
    TimerOff,
    Timer15,
    Timer30,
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
inline constexpr FPillowControlBounds BrightnessSlider{EPillowControl::BrightnessSlider, 46, 382, 310, 72};
inline constexpr FPillowControlBounds VolumeSlider{EPillowControl::VolumeSlider, 381, 382, 286, 72};
inline constexpr double TrackInset = 14.0;
inline constexpr double SliderTrackY = 46.0;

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
    {EPillowControl::ForestWind,     347,  261, 336, 78},
    {EPillowControl::Campfire,       697,  261, 337, 78},

    // Companion rows are packed by GetPanelBounds according to model and device availability.
    {EPillowControl::AvatarVictoria,   46, 146, 187, 74},
    {EPillowControl::AvatarEku,       246, 146, 187, 74},
    {EPillowControl::AvatarLime,      446, 146, 187, 74},
    {EPillowControl::AvatarChiffon,   646, 146, 187, 74},
    {EPillowControl::AvatarChocolat,  846, 146, 188, 74},
    {EPillowControl::Companion,        46, 236, 230, 76},
    {EPillowControl::BedsidePlacement, 294, 236, 230, 76},
    {EPillowControl::MeasureBed,      542, 236, 230, 76},
    {EPillowControl::SceneScan,       790, 236, 244, 76},
    {EPillowControl::BedsideLower,    542, 236, 230, 76},
    {EPillowControl::BedsideHigher,   790, 236, 244, 76},
    {EPillowControl::UndoCorner,      542, 236, 230, 76},

    {EPillowControl::TimerOff,        46, 176, 314, 110},
    {EPillowControl::Timer15,        383, 176, 314, 110},
    {EPillowControl::Timer30,        720, 176, 314, 110},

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
    case EPillowControl::UndoCorner:
        return EPillowPanelPage::Companion;
    case EPillowControl::TimerOff:
    case EPillowControl::Timer15:
    case EPillowControl::Timer30:
        return EPillowPanelPage::Timer;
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

inline bool IsAvatar(EPillowControl Control)
{
    return Control >= EPillowControl::AvatarVictoria && Control <= EPillowControl::AvatarChocolat;
}

inline constexpr EPillowControl Avatars[] = {
    EPillowControl::AvatarVictoria, EPillowControl::AvatarEku, EPillowControl::AvatarLime,
    EPillowControl::AvatarChiffon, EPillowControl::AvatarChocolat
};

inline constexpr EPillowControl CompanionActions[] = {
    EPillowControl::Companion, EPillowControl::BedsidePlacement, EPillowControl::MeasureBed,
    EPillowControl::SceneScan, EPillowControl::BedsideLower, EPillowControl::BedsideHigher, EPillowControl::UndoCorner
};

inline float SliderFraction(EPillowControl Control, double X)
{
    const FPillowControlBounds& Bounds = Control == EPillowControl::BrightnessSlider ? BrightnessSlider : VolumeSlider;
    return static_cast<float>(FMath::Clamp((X - Bounds.X - TrackInset) / (Bounds.Width - 2.0 * TrackInset), 0.0, 1.0));
}
}

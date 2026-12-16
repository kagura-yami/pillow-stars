#pragma once

#include "Math/Vector2D.h"
#include "Misc/Optional.h"

enum class EPillowPanelPage : uint8
{
    Tonight,
    Scene,
    Audio,
    Mixer,
    Companion,
    Timer,
    Settings,
    Routines,
    CompanionPreferences,
    CustomTimer,
    Count,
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
    OpenMixer,
    PickSounds,
    RainLevel,
    NoiseLevel,
    NatureLevel,
    CompanionLevel,
    SaveMix,
    PlayMix,
    QuickMix,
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
    Timer10,
    Timer15,
    Timer20,
    Timer30,
    ForestWind,
    Campfire,
    PageTonight,
    StarBreath,
    ForestRain,
    MoonTide,
    ResumeBedtime,
    SkipBreath,
    BedtimeSky,
    ExitBedtime,
    PageScene,
    PageAudio,
    PageCompanion,
    AvatarVictoria,
    AvatarEku,
    AvatarLime,
    AvatarChiffon,
    AvatarChocolat,
    MeasureBed,
    TonightClassic,
    TonightWoodland,
    MeadowNight,
    HearthNight,
    QuietNight,
    FireflyScene,
    EmberScene,
    SkyLevel,
    Timer5,
    ExtendTimer,
    Settings,
    SettingsGeneral,
    SettingsAbout,
    SettingsUpdates,
    SettingsPrivacy,
    FollowView,
    ResetPanel,
    OpenRelease,
    Terms,
    Privacy,
    Credits,
    Drowsy,
    ExpandPanel,
    HideTime,
    OpenRoutines,
    RoutineBreath,
    // Keep each action's three slots contiguous for RoutineIndex().
    PlayRoutine1, PlayRoutine2, PlayRoutine3,
    SaveRoutine1, SaveRoutine2, SaveRoutine3,
    DeleteRoutine1, DeleteRoutine2, DeleteRoutine3,
    CancelRoutine1, CancelRoutine2, CancelRoutine3,
    ConfirmRoutine1, ConfirmRoutine2, ConfirmRoutine3,
    OpenCompanionPreferences,
    PaceNatural,
    PaceGradual,
    PaceQuiet,
    RememberAvatar,
    GuestPicker,
    DismissGuest,
    TimerCustom,
    TimerDuration,
    TimerFade,
    MinuteLess,
    MinuteMore,
    TimerApply,
    CompanionASMR,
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
inline const FPillowPanelSurface Navigation{FVector2D(172, 487), FVector2D(736, 62), 31.0};
inline const FPillowPanelSurface MiniWindow{FVector2D(162, 124), FVector2D(756, 310), 40.0};
inline constexpr FPillowControlBounds BrightnessSlider{EPillowControl::BrightnessSlider, 46, 382, 310, 72};
inline constexpr FPillowControlBounds VolumeSlider{EPillowControl::VolumeSlider, 381, 382, 286, 72};
inline constexpr FPillowControlBounds SkySlider{EPillowControl::SkyLevel, 650, 287, 384, 72};
inline constexpr FPillowControlBounds DurationSlider{EPillowControl::TimerDuration, 46, 172, 469, 84};
inline constexpr FPillowControlBounds FadeSlider{EPillowControl::TimerFade, 565, 172, 469, 84};
inline constexpr FPillowControlBounds MixerSliders[] = {
    {EPillowControl::RainLevel,        46, 111, 469, 76},
    {EPillowControl::NoiseLevel,      565, 111, 469, 76},
    {EPillowControl::NatureLevel,      46, 201, 469, 76},
    {EPillowControl::CompanionLevel,  565, 201, 469, 76},
};
inline constexpr double TrackInset = 14.0;
inline constexpr double SliderTrackY = 46.0;

// Share one set of rectangles between rendering, the controller ray and hand input.
inline constexpr FPillowControlBounds MiniVolume{EPillowControl::VolumeSlider, 304, 210, 598, 88};
inline constexpr FPillowControlBounds Expand{EPillowControl::ExpandPanel, 668, 142, 140, 58};
inline constexpr FPillowControlBounds MiniControls[] = {
    {EPillowControl::Move,          450, 142, 160, 58},
    Expand,
    {EPillowControl::Close,         826, 142,  62, 58},
    MiniVolume,
    {EPillowControl::ExtendTimer,   192, 324, 226, 80},
    {EPillowControl::Drowsy,        434, 324, 272, 80},
    {EPillowControl::Goodnight,     722, 324, 166, 80},
};

inline const FPillowControlBounds* FindMiniControl(EPillowControl Control)
{
    for (const auto& Rect : MiniControls)
    {
        if (Control == Rect.Control) { return &Rect; }
    }
    return nullptr;
}

inline constexpr int32 RoutineIndex(EPillowControl Control)
{
    return Control >= EPillowControl::PlayRoutine1 && Control <= EPillowControl::ConfirmRoutine3
        ? (static_cast<int32>(Control) - static_cast<int32>(EPillowControl::PlayRoutine1)) % 3 : INDEX_NONE;
}

inline constexpr int32 RoutineRowY(int32 Index) { return 156 + 72 * Index; }

inline constexpr FPillowControlBounds RoutineButton(EPillowControl Control, int32 X, int32 Width)
{
    return {Control, X, RoutineRowY(RoutineIndex(Control)), Width, 60};
}

inline constexpr FPillowControlBounds Controls[] = {
    Expand,
    {EPillowControl::PageTonight,    180,  493, 174, 50},
    {EPillowControl::PageScene,      362,  493, 174, 50},
    {EPillowControl::PageAudio,      544,  493, 174, 50},
    {EPillowControl::PageCompanion,  726,  493, 174, 50},
    {EPillowControl::Move,           333,   28, 184, 54},
    {EPillowControl::Settings,       765,   28, 132, 54},
    {EPillowControl::Close,          912,   28, 122, 54},

    {EPillowControl::OpenMixer,     556,  28, 194, 54},
    {EPillowControl::PickSounds,    556,  28, 194, 54},
    {EPillowControl::QuickMix,      556,  28, 194, 54},
    {EPillowControl::OpenCompanionPreferences, 556, 28, 194, 54},
    {EPillowControl::SettingsGeneral, 46, 108, 245, 54},
    {EPillowControl::SettingsAbout,   46, 172, 245, 54},
    {EPillowControl::SettingsUpdates, 46, 236, 245, 54},
    {EPillowControl::SettingsPrivacy, 46, 300, 245, 54},
    {EPillowControl::FollowView,     342, 208, 326, 72},
    {EPillowControl::ResetPanel,     683, 208, 351, 72},
    {EPillowControl::HideTime,       342, 292, 326, 62},
    {EPillowControl::OpenRelease,    342, 280, 316, 69},
    {EPillowControl::Terms,          342, 108, 218, 54},
    {EPillowControl::Privacy,        577, 108, 220, 54},
    {EPillowControl::Credits,        814, 108, 220, 54},

    MixerSliders[0], MixerSliders[1], MixerSliders[2], MixerSliders[3],
    {EPillowControl::PlayMix,       605, 292, 207, 62},
    {EPillowControl::SaveMix,       827, 292, 207, 62},

    {EPillowControl::TonightClassic, 404,  98, 204, 49},
    {EPillowControl::TonightWoodland,617,  98, 204, 49},
    {EPillowControl::OpenRoutines,   830,  98, 204, 49},
    {EPillowControl::MeadowNight,     46, 158, 316, 204},
    {EPillowControl::HearthNight,    382, 158, 316, 204},
    {EPillowControl::QuietNight,     718, 158, 316, 204},
    {EPillowControl::StarBreath,      46, 158, 316, 204},
    {EPillowControl::ForestRain,     382, 158, 316, 204},
    {EPillowControl::MoonTide,       718, 158, 316, 204},
    {EPillowControl::ResumeBedtime,  392, 268, 202,  78},
    {EPillowControl::SkipBreath,     610, 268, 202,  78},
    {EPillowControl::BedtimeSky,     610, 268, 202,  78},
    {EPillowControl::ExitBedtime,    828, 268, 206,  78},

    {EPillowControl::RoutineBreath,  774,  98, 260, 49},
    RoutineButton(EPillowControl::PlayRoutine1, 632, 140),
    RoutineButton(EPillowControl::PlayRoutine2, 632, 140),
    RoutineButton(EPillowControl::PlayRoutine3, 632, 140),
    RoutineButton(EPillowControl::SaveRoutine1, 784, 142),
    RoutineButton(EPillowControl::SaveRoutine2, 784, 142),
    RoutineButton(EPillowControl::SaveRoutine3, 784, 142),
    RoutineButton(EPillowControl::DeleteRoutine1, 938, 96),
    RoutineButton(EPillowControl::DeleteRoutine2, 938, 96),
    RoutineButton(EPillowControl::DeleteRoutine3, 938, 96),
    // A second press over either destructive action cancels instead of confirming it.
    RoutineButton(EPillowControl::CancelRoutine1, 784, 250),
    RoutineButton(EPillowControl::CancelRoutine2, 784, 250),
    RoutineButton(EPillowControl::CancelRoutine3, 784, 250),
    RoutineButton(EPillowControl::ConfirmRoutine1, 632, 140),
    RoutineButton(EPillowControl::ConfirmRoutine2, 632, 140),
    RoutineButton(EPillowControl::ConfirmRoutine3, 632, 140),

    {EPillowControl::NightScene,      46, 141, 178, 104},
    {EPillowControl::Stars,          236, 141, 178, 104},
    {EPillowControl::RainScene,      426, 141, 178, 104},
    {EPillowControl::MoonScene,       46, 255, 178, 104},
    {EPillowControl::FireflyScene,   236, 255, 178, 104},
    {EPillowControl::EmberScene,     426, 255, 178, 104},
    {EPillowControl::Constellations, 650, 141, 384,  62},
    {EPillowControl::Meteors,        650, 215, 384,  62},
    SkySlider,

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
    {EPillowControl::Companion,        46, 232, 186, 68},
    {EPillowControl::GuestPicker,     246, 232, 186, 68},
    {EPillowControl::DismissGuest,    547, 232, 487, 68},
    {EPillowControl::BedsidePlacement, 446, 232, 186, 68},
    {EPillowControl::MeasureBed,      646, 232, 186, 68},
    {EPillowControl::SceneScan,       846, 232, 188, 68},
    {EPillowControl::BedsideLower,    542, 232, 230, 68},
    {EPillowControl::BedsideHigher,   790, 232, 244, 68},
    {EPillowControl::UndoCorner,      542, 232, 230, 68},

    {EPillowControl::PaceNatural,      46, 146, 316, 132},
    {EPillowControl::PaceGradual,     382, 146, 316, 132},
    {EPillowControl::PaceQuiet,       718, 146, 316, 132},
    {EPillowControl::RememberAvatar,   46, 294, 316,  62},
    {EPillowControl::CompanionASMR,   718, 294, 316,  62},

    {EPillowControl::TimerOff,        46, 161, 153, 106},
    {EPillowControl::Timer5,         213, 161, 153, 106},
    {EPillowControl::Timer10,        380, 161, 153, 106},
    {EPillowControl::Timer15,        547, 161, 153, 106},
    {EPillowControl::Timer20,        714, 161, 153, 106},
    {EPillowControl::Timer30,        881, 161, 153, 106},
    {EPillowControl::TimerCustom,     46, 288, 403,  66},
    {EPillowControl::ExtendTimer,    753, 288, 281,  66},
    {EPillowControl::Drowsy,        465, 288, 272,  66},

    DurationSlider,
    FadeSlider,
    {EPillowControl::MinuteLess,      46, 276, 226,  78},
    {EPillowControl::MinuteMore,     289, 276, 226,  78},
    {EPillowControl::TimerApply,     565, 276, 469,  78},

    BrightnessSlider,
    VolumeSlider,
    {EPillowControl::Timer,          704, 391, 152,  54},
    {EPillowControl::Goodnight,      872, 391, 162,  54},
};

inline TOptional<EPillowPanelPage> GetControlPage(EPillowControl Control)
{
    if (Control == EPillowControl::RoutineBreath || RoutineIndex(Control) != INDEX_NONE)
    {
        return EPillowPanelPage::Routines;
    }
    switch (Control)
    {
    case EPillowControl::SettingsGeneral:
    case EPillowControl::SettingsAbout:
    case EPillowControl::SettingsUpdates:
    case EPillowControl::SettingsPrivacy:
    case EPillowControl::FollowView:
    case EPillowControl::HideTime:
    case EPillowControl::ResetPanel:
    case EPillowControl::OpenRelease:
    case EPillowControl::Terms:
    case EPillowControl::Privacy:
    case EPillowControl::Credits:
        return EPillowPanelPage::Settings;
    case EPillowControl::TonightClassic:
    case EPillowControl::TonightWoodland:
    case EPillowControl::OpenRoutines:
    case EPillowControl::MeadowNight:
    case EPillowControl::HearthNight:
    case EPillowControl::QuietNight:
    case EPillowControl::StarBreath:
    case EPillowControl::ForestRain:
    case EPillowControl::MoonTide:
    case EPillowControl::ResumeBedtime:
    case EPillowControl::SkipBreath:
    case EPillowControl::BedtimeSky:
    case EPillowControl::ExitBedtime:
        return EPillowPanelPage::Tonight;
    case EPillowControl::FireflyScene:
    case EPillowControl::EmberScene:
    case EPillowControl::SkyLevel:
    case EPillowControl::NightScene:
    case EPillowControl::Stars:
    case EPillowControl::RainScene:
    case EPillowControl::MoonScene:
    case EPillowControl::Constellations:
    case EPillowControl::Meteors:
        return EPillowPanelPage::Scene;
    case EPillowControl::PickSounds:
    case EPillowControl::RainLevel:
    case EPillowControl::NoiseLevel:
    case EPillowControl::NatureLevel:
    case EPillowControl::CompanionLevel:
    case EPillowControl::SaveMix:
    case EPillowControl::PlayMix:
        return EPillowPanelPage::Mixer;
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
    case EPillowControl::GuestPicker:
    case EPillowControl::DismissGuest:
    case EPillowControl::BedsidePlacement:
    case EPillowControl::BedsideLower:
    case EPillowControl::BedsideHigher:
    case EPillowControl::MeasureBed:
    case EPillowControl::SceneScan:
    case EPillowControl::UndoCorner:
        return EPillowPanelPage::Companion;
    case EPillowControl::PaceNatural:
    case EPillowControl::PaceGradual:
    case EPillowControl::PaceQuiet:
    case EPillowControl::RememberAvatar:
    case EPillowControl::CompanionASMR:
        return EPillowPanelPage::CompanionPreferences;
    case EPillowControl::TimerDuration:
    case EPillowControl::TimerFade:
    case EPillowControl::MinuteLess:
    case EPillowControl::MinuteMore:
    case EPillowControl::TimerApply:
        return EPillowPanelPage::CustomTimer;
    case EPillowControl::TimerCustom:
    case EPillowControl::Timer5:
    case EPillowControl::Drowsy:
    case EPillowControl::ExtendTimer:
    case EPillowControl::TimerOff:
    case EPillowControl::Timer10:
    case EPillowControl::Timer15:
    case EPillowControl::Timer20:
    case EPillowControl::Timer30:
        return EPillowPanelPage::Timer;
    default:
        return {};
    }
}

// The full panel only repacks companion rows and widens unused save slots.
// Mini controls live on a separate canvas with their own fixed rectangles.
inline bool HasVariableBounds(EPillowControl Control)
{
    return (Control >= EPillowControl::SaveRoutine1 && Control <= EPillowControl::SaveRoutine3)
        || GetControlPage(Control) == EPillowPanelPage::Companion;
}

inline bool IsMixerSlider(EPillowControl Control)
{
    return Control >= EPillowControl::RainLevel && Control <= EPillowControl::CompanionLevel;
}

inline bool IsSlider(EPillowControl Control)
{
    return Control == EPillowControl::BrightnessSlider || Control == EPillowControl::VolumeSlider
        || Control == EPillowControl::SkyLevel || IsMixerSlider(Control)
        || Control == EPillowControl::TimerDuration || Control == EPillowControl::TimerFade;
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
    EPillowControl::Companion, EPillowControl::GuestPicker, EPillowControl::DismissGuest,
    EPillowControl::BedsidePlacement, EPillowControl::MeasureBed,
    EPillowControl::SceneScan, EPillowControl::BedsideLower, EPillowControl::BedsideHigher, EPillowControl::UndoCorner
};

inline float SliderFraction(EPillowControl Control, double X, bool bMini = false)
{
    const auto Fraction = [X](const FPillowControlBounds& Bounds)
    {
        return static_cast<float>(FMath::Clamp((X - Bounds.X - TrackInset) / (Bounds.Width - 2.0 * TrackInset), 0.0, 1.0));
    };
    if (bMini && Control == EPillowControl::VolumeSlider) { return Fraction(MiniVolume); }
    if (Control == EPillowControl::SkyLevel) { return Fraction(SkySlider); }
    if (Control == EPillowControl::TimerDuration) { return Fraction(DurationSlider); }
    if (Control == EPillowControl::TimerFade) { return Fraction(FadeSlider); }
    for (const auto& Bounds : MixerSliders)
    {
        if (Bounds.Control == Control)
        {
            return Fraction(Bounds);
        }
    }
    return Fraction(Control == EPillowControl::BrightnessSlider ? BrightnessSlider : VolumeSlider);
}
}

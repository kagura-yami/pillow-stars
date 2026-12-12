#include "PillowStarsBedtime.h"

#include "PillowStarsGameMode.h"

#include "PillowStarsAtmosphere.h"
#include "PillowStarsBreathGuide.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsSky.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "HAL/PlatformTime.h"

#define LOCTEXT_NAMESPACE "PillowStarsBedtime"

const FPillowNightProgram* FPillowNightProgram::Find(EPillowControl Control)
{
    static const FPillowNightProgram Programs[] = {
        { EPillowControl::StarBreath, EPillowScene::Stars, EPillowControl::Brook, 10, 0, false, true,
            LOCTEXT("StarBreath", "星河呼吸"), LOCTEXT("StarSound", "一分钟呼吸 · 溪水") },
        { EPillowControl::ForestRain, EPillowScene::Rain, EPillowControl::ForestWind, 15, 1, true, false,
            LOCTEXT("ForestRain", "松林听雨"), LOCTEXT("ForestSound", "窗边细雨 · 林风") },
        { EPillowControl::MoonTide, EPillowScene::Moon, EPillowControl::Ocean, 20, 2, false, false,
            LOCTEXT("MoonTide", "月下潮汐"), LOCTEXT("TideSound", "一弯新月 · 海浪") },
    };
    for (const auto& Program : Programs)
    {
        if (Control == Program.Control)
        {
            return &Program;
        }
    }
    return nullptr;
}

void APillowStarsPawn::ApplyNightMix(EPillowScene NewScene, bool bWithRain, bool bWithNoise, EPillowControl Recording)
{
    SelectScene(NewScene);
    if (bWithRain != bRain)
    {
        ToggleRain();
    }
    if (bWithNoise != bNoise)
    {
        ToggleNoise();
    }
    if (SelectedRecording != Recording)
    {
        ToggleRecording(Recording);
    }
}

void APillowStarsPawn::BeginBedtime(const FPillowNightProgram& Program)
{
    if (Bedtime.Program)
    {
        return;
    }
    LeaveGoodnight();
    CompanionDialogue->Dismiss();
    SetPanelPage(EPillowPanelPage::Tonight);
    Bedtime.PreviousScene = Scene;
    Bedtime.bPreviousRain = bRain;
    Bedtime.bPreviousNoise = bNoise;
    Bedtime.bPreviousConstellations = bConstellations;
    Bedtime.PreviousRecording = SelectedRecording;
    Bedtime.PreviousMinutes = TimerMinutes;
    Bedtime.PreviousDeadline = TimerDeadline;

    Bedtime.Program = &Program;
    Bedtime.SkyToRestore = Program.Scene;
    Bedtime.bGuiding = Program.bBreath;
    Bedtime.Start = FPlatformTime::Seconds();
    bConstellations = false;
    bRecordingFailed = false;
    ApplyNightMix(Program.Scene, Program.bRain, false, Program.Recording);
    SetSleepTimer(Program.Minutes);
    if (Panel->IsVisible())
    {
        TogglePanel();
    }
}

void APillowStarsPawn::ExitBedtime()
{
    if (!Bedtime.Program)
    {
        return;
    }
    const auto Saved = Bedtime;
    Bedtime = {};
    BreathGuide->ShowCue(0.0, false);
    SetNightGain(1.0f);
    bConstellations = Saved.bPreviousConstellations;
    bRecordingFailed = false;
    ApplyNightMix(Saved.PreviousScene, Saved.bPreviousRain, Saved.bPreviousNoise, Saved.PreviousRecording);
    // A timer set before the program keeps its original wall-clock deadline.
    const bool bRestore = Saved.PreviousDeadline > FPlatformTime::Seconds();
    TimerMinutes = bRestore ? Saved.PreviousMinutes : 0;
    TimerDeadline = bRestore ? Saved.PreviousDeadline : 0.0;
    Panel->RequestRenderUpdate();
}

void APillowStarsPawn::ToggleNightSky()
{
    if (Scene == EPillowScene::Night)
    {
        SelectScene(Bedtime.SkyToRestore);
    }
    else
    {
        Bedtime.SkyToRestore = Scene;
        SelectScene(EPillowScene::Night);
    }
}

void APillowStarsPawn::SetNightGain(float Value)
{
    if (FMath::IsNearlyEqual(Value, NightGain, 0.0001f) && (Value != 1.0f || NightGain == 1.0f))
    {
        return;
    }
    NightGain = Value;
    ApplyTrackVolume();
    Sky->SetSessionFade(Value, true);
    Atmosphere->SetSessionFade(Value);
}

void APillowStarsPawn::AdvanceBedtime(double Now, bool bViewValid)
{
    if (!Bedtime.Program)
    {
        return;
    }
    const double Elapsed = Now - Bedtime.Start;
    if (Bedtime.bGuiding && Elapsed >= PillowStarsBreath::DurationSeconds)
    {
        Bedtime.bGuiding = false;
        Panel->RequestRenderUpdate();
    }
    const bool bShow = Bedtime.bGuiding && bViewValid && !Panel->IsVisible() && !IsPlacingCompanion();
    if (bShow && !BreathGuide->IsVisible())
    {
        // Place once, independent of a previously dragged panel. Never drive the camera.
        const FVector Forward = View->GetForwardVector();
        BreathGuide->SetWorldLocationAndRotation(View->GetComponentLocation() + Forward * 145.0, (-Forward).Rotation());
    }
    if (bShow || BreathGuide->IsVisible())
    {
        BreathGuide->ShowCue(Elapsed, bShow);
    }
    SetNightGain(TimerDeadline > 0.0 ? FPillowBedtimeSession::GainAt(TimerDeadline - Now) : 1.0f);
}

float APillowStarsPawn::GetNightProgress() const
{
    if (!Bedtime.Program || TimerMinutes <= 0)
    {
        return 0.0f;
    }
    const double Left = TimerDeadline - FPlatformTime::Seconds();
    return static_cast<float>(FMath::Clamp(1.0 - Left / (TimerMinutes * 60.0), 0.0, 1.0));
}

FText APillowStarsPawn::GetNightStage() const
{
    if (Bedtime.bGuiding)
    {
        return LOCTEXT("Guiding", "跟随光圈呼吸");
    }
    if (TimerMinutes > 0 && GetTimerSeconds(FPlatformTime::Seconds()) <= FPillowBedtimeSession::WindDownSeconds)
    {
        return LOCTEXT("Quiet", "声景渐弱，准备晚安");
    }
    return LOCTEXT("Listening", "静听声景");
}

FText APillowStarsPawn::GetNightDetail() const
{
    if (bRecordingFailed)
    {
        return LOCTEXT("SoundFailed", "录音加载失败，可在「声音」页重选");
    }
    if (Bedtime.bGuiding)
    {
        return LOCTEXT("GuideHelp", "光圈变大时吸气，变小时呼气");
    }
    if (PendingRecordingLoad)
    {
        return LOCTEXT("Loading", "正在加载声景…");
    }
    TArray<FText> MixLabels;
    if (Scene == EPillowScene::Stars) { MixLabels.Add(LOCTEXT("Sky", "星空")); }
    if (Scene == EPillowScene::Rain) { MixLabels.Add(LOCTEXT("RainScene", "雨丝")); }
    if (Scene == EPillowScene::Moon) { MixLabels.Add(LOCTEXT("Moon", "月夜")); }
    if (bRain) { MixLabels.Add(LOCTEXT("Rain", "细雨")); }
    if (bNoise) { MixLabels.Add(LOCTEXT("Noise", "白噪音")); }
    switch (SelectedRecording)
    {
    case EPillowControl::Ocean: MixLabels.Add(LOCTEXT("Sea", "海浪")); break;
    case EPillowControl::Brook: MixLabels.Add(LOCTEXT("Brook", "溪水")); break;
    case EPillowControl::Crickets: MixLabels.Add(LOCTEXT("Crickets", "夜虫")); break;
    case EPillowControl::ForestWind: MixLabels.Add(LOCTEXT("Wind", "林风")); break;
    case EPillowControl::Campfire: MixLabels.Add(LOCTEXT("Fire", "篝火")); break;
    default: break;
    }
    if (Volume == 0.0f) { MixLabels.Add(LOCTEXT("Muted", "已静音")); }
    return MixLabels.IsEmpty() ? LOCTEXT("QuietRoom", "保留房间原声") : FText::Join(FText::FromString(TEXT(" · ")), MixLabels);
}

#undef LOCTEXT_NAMESPACE

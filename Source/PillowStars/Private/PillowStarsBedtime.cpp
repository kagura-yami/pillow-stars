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

static TConstArrayView<FPillowNightProgram> GetPrograms()
{
    static const FPillowNightProgram Programs[] = {
        { EPillowControl::StarBreath, EPillowControl::Stars, EPillowScene::Stars, EPillowControl::Brook, 10, 0,
            EPillowControl::None, EPillowControl::TonightClassic, true,
            LOCTEXT("StarBreath", "星河呼吸"), LOCTEXT("StarSound", "一分钟呼吸 · 溪水") },
        { EPillowControl::ForestRain, EPillowControl::RainScene, EPillowScene::Rain, EPillowControl::ForestWind, 15, 1,
            EPillowControl::Rain, EPillowControl::TonightClassic, false,
            LOCTEXT("ForestRain", "松林听雨"), LOCTEXT("ForestSound", "窗边细雨 · 林风") },
        { EPillowControl::MoonTide, EPillowControl::MoonScene, EPillowScene::Moon, EPillowControl::Ocean, 20, 2,
            EPillowControl::None, EPillowControl::TonightClassic, false,
            LOCTEXT("MoonTide", "月下潮汐"), LOCTEXT("TideSound", "一弯新月 · 海浪") },
        { EPillowControl::MeadowNight, EPillowControl::FireflyScene, EPillowScene::Fireflies, EPillowControl::Crickets, 15, 3,
            EPillowControl::None, EPillowControl::TonightWoodland, false,
            LOCTEXT("MeadowNight", "萤火草甸"), LOCTEXT("MeadowSound", "草间流萤 · 夜虫") },
        { EPillowControl::HearthNight, EPillowControl::EmberScene, EPillowScene::Embers, EPillowControl::Campfire, 20, 4,
            EPillowControl::None, EPillowControl::TonightWoodland, false,
            LOCTEXT("HearthNight", "炉边余烬"), LOCTEXT("HearthSound", "点点火星 · 篝火") },
        { EPillowControl::QuietNight, EPillowControl::NightScene, EPillowScene::Night, EPillowControl::None, 5, 5,
            EPillowControl::Noise, EPillowControl::TonightWoodland, false,
            LOCTEXT("QuietNight", "静夜留白"), LOCTEXT("QuietSound", "无光效 · 白噪音") },
    };
    return Programs;
}

const FPillowNightProgram* FPillowNightProgram::ForScene(EPillowControl Control)
{
    for (const auto& Program : GetPrograms())
    {
        if (Control == Program.SceneControl)
        {
            return &Program;
        }
    }
    return nullptr;
}

const FPillowNightProgram* FPillowNightProgram::Find(EPillowControl Control)
{
    for (const auto& Program : GetPrograms())
    {
        if (Control == Program.Control)
        {
            return &Program;
        }
    }
    return nullptr;
}

const FPillowNightProgram* FPillowNightProgram::ForScene(EPillowScene Scene)
{
    for (const auto& Program : GetPrograms())
    {
        if (Program.Scene == Scene) { return &Program; }
    }
    return nullptr;
}

void APillowStarsPawn::BeginBedtime(const FPillowNightProgram& Program, const FPillowRoutine* Routine)
{
    if (Bedtime.Program && !Routine) { return; }
    LeaveGoodnight();
    CompanionDialogue->Dismiss();
    SetPanelPage(EPillowPanelPage::Tonight);
    if (!Bedtime.Program)
    {
        // A switch between saved routines must not replace the user's original return point.
        Bedtime.PreviousScene = Scene;
        Bedtime.PreviousMix = CaptureMix();
        Bedtime.PreviousNature = LastNature;
        Bedtime.bPreviousConstellations = bConstellations;
        Bedtime.PreviousMinutes = TimerMinutes;
        Bedtime.PreviousDeadline = TimerDeadline;
        Bedtime.PreviousWindDown = WindDown;
    }
    if (Routine)
    {
        if (!Bedtime.bRestoreSkyBrightness) { Bedtime.PreviousSkyBrightness = SkyBrightness; }
        SetSliderValue(EPillowControl::SkyLevel, Routine->SkyBrightness);
        Bedtime.bRestoreSkyBrightness = true;
    }

    BreathGuide->ShowCue(0.0, false);
    Bedtime.Program = &Program;
    Bedtime.SkyToRestore = Program.Scene != EPillowScene::Night ? Program.Scene
        : (Scene != EPillowScene::Night ? Scene : EPillowScene::Stars);
    Bedtime.bGuiding = Program.bBreath && !IsDrowsy();
    Bedtime.Start = FPlatformTime::Seconds();
    bConstellations = Routine && Routine->bConstellations;
    bRecordingFailed = false;
    SelectScene(Program.Scene);
    ApplyMix(Routine ? Routine->Mix : FPillowSavedMix{Levels, Program.Layer == EPillowControl::Rain,
        Program.Layer == EPillowControl::Noise, Program.Recording});
    SetSleepTimer(Program.Minutes, Routine ? Routine->FadeMinutes : 0);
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
    PlayingRoutine.Reset();
    BreathGuide->ShowCue(0.0, false);
    if (Saved.bRestoreSkyBrightness)
    {
        SetSliderValue(EPillowControl::SkyLevel, Saved.PreviousSkyBrightness);
    }
    bConstellations = Saved.bPreviousConstellations;
    bRecordingFailed = false;
    SelectScene(Saved.PreviousScene);
    LastNature = Saved.PreviousNature;
    ApplyMix(Saved.PreviousMix);
    // A timer set before the program keeps its original wall-clock deadline.
    const double Now = FPlatformTime::Seconds();
    const bool bRestore = Saved.PreviousDeadline > Now;
    TimerMinutes = bRestore ? Saved.PreviousMinutes : 0;
    TimerDeadline = bRestore ? Saved.PreviousDeadline : 0.0;
    WindDown = bRestore ? Saved.PreviousWindDown : FPillowWindDown{};
    UpdateNightGains(Now);
    RequestPanelRefresh();
}

void APillowStarsPawn::ToggleNightSky()
{
    if (SkyBrightness == 0.0f)
    {
        // Let the user choose how bright to go after deliberately dimming to zero.
        if (Scene == EPillowScene::Night) { SelectScene(Bedtime.SkyToRestore); }
        SetPanelPage(EPillowPanelPage::Scene);
        return;
    }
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
}

void APillowStarsPawn::SetNightLightGain(float Value)
{
    if (NightLightGain == Value) { return; }
    NightLightGain = Value;
    Sky->SetSessionFade(Value, !IsDrowsy());
    Atmosphere->SetSessionFade(Value * SkyBrightness);
}

void APillowStarsPawn::ToggleDrowsy()
{
    if (!IsDrowsy())
    {
        if (TimerMinutes == 0) { SetSleepTimer(10); }
        BreathGuide->ShowCue(0.0, false);
        CompanionDialogue->Dismiss();
    }
    Bedtime.SetDrowsy(!IsDrowsy(), FPlatformTime::Seconds());
    if (IsDrowsy() && Panel->IsVisible()) { TogglePanel(); }
    else { RequestPanelRefresh(); }
}

void APillowStarsPawn::UpdateNightGains(double Now)
{
    // The audio and visual envelopes also apply to free mixes and stand-alone timers.
    const double Left = TimerDeadline > 0.0 ? TimerDeadline - Now : WindDown.FadeSeconds;
    SetNightGain(WindDown.AudioGain(Left));
    SetNightLightGain(WindDown.LightGain(Left) * Bedtime.QuietLight(Now));
}

void APillowStarsPawn::AdvanceBedtime(double Now, bool bViewValid)
{
    if (bEnding) { return; }
    // No envelopes change during the long steady portion of a timer.
    if ((TimerDeadline > 0.0 && Now >= TimerDeadline - WindDown.FadeSeconds) || Bedtime.LightTransitionStart > 0.0)
    {
        UpdateNightGains(Now);
        if (Bedtime.LightTransitionStart > 0.0 && Now - Bedtime.LightTransitionStart >= Bedtime.QuietDuration())
        {
            Bedtime.LightFrom = Bedtime.QuietTarget();
            Bedtime.LightTransitionStart = 0.0;
        }
    }
    if (!Bedtime.Program) { return; }
    const double Elapsed = Now - Bedtime.Start;
    if (Bedtime.bGuiding && Elapsed >= PillowStarsBreath::DurationSeconds)
    {
        Bedtime.bGuiding = false;
        RequestPanelRefresh();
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
    if (TimerMinutes > 0 && GetTimerSeconds(FPlatformTime::Seconds()) <= WindDown.AudioStartSeconds())
    {
        return LOCTEXT("Quiet", "即将结束，准备晚安");
    }
    if (IsDrowsy()) { return LOCTEXT("DrowsyStage", "安心休息"); }
    return Volume > 0.0f && CaptureMix().HasAudibleLayer()
        ? LOCTEXT("Listening", "静听声景") : LOCTEXT("Rest", "安静放松");
}

FText APillowStarsPawn::GetMiniTitle() const
{
    if (MiniFeedbackDeadline > 0.0) { return LOCTEXT("Extended", "已加 5 分钟"); }
    if (bRecordingFailed) { return LOCTEXT("RetrySound", "声音加载失败"); }
    if (PlayingRoutine && Bedtime.Program == &PlayingRoutine.GetValue())
    {
        return PlayingRoutine->Description;
    }
    if (Bedtime.Program) { return Bedtime.Program->Name; }
    if (bNoise || bRain || SelectedRecording != EPillowControl::None) { return LOCTEXT("MyMix", "我的混音"); }
    return LOCTEXT("MyNight", "枕边星窗");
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
    if (SkyBrightness == 0.0f) { MixLabels.Add(LOCTEXT("NoLight", "光效已关闭")); }
    else if (Scene == EPillowScene::Stars) { MixLabels.Add(LOCTEXT("Sky", "星空")); }
    else if (Scene == EPillowScene::Rain) { MixLabels.Add(LOCTEXT("RainScene", "雨丝")); }
    else if (Scene == EPillowScene::Moon) { MixLabels.Add(LOCTEXT("Moon", "月夜")); }
    else if (Scene == EPillowScene::Fireflies) { MixLabels.Add(LOCTEXT("Meadow", "萤火")); }
    else if (Scene == EPillowScene::Embers) { MixLabels.Add(LOCTEXT("Ember", "余烬")); }
    CaptureMix().AppendLabels(MixLabels);
    if (Volume == 0.0f) { MixLabels.Add(LOCTEXT("Muted", "已静音")); }
    return MixLabels.IsEmpty() ? LOCTEXT("QuietRoom", "保留房间原声") : FText::Join(FText::FromString(TEXT(" · ")), MixLabels);
}

void FPillowSavedMix::AppendLabels(TArray<FText>& MixLabels) const
{
    if (bRain) { MixLabels.Add(LOCTEXT("Rain", "细雨")); }
    if (bNoise) { MixLabels.Add(LOCTEXT("Noise", "白噪音")); }
    switch (Recording)
    {
    case EPillowControl::Ocean: MixLabels.Add(LOCTEXT("Sea", "海浪")); break;
    case EPillowControl::Brook: MixLabels.Add(LOCTEXT("Brook", "溪水")); break;
    case EPillowControl::Crickets: MixLabels.Add(LOCTEXT("Crickets", "夜虫")); break;
    case EPillowControl::ForestWind: MixLabels.Add(LOCTEXT("Wind", "林风")); break;
    case EPillowControl::Campfire: MixLabels.Add(LOCTEXT("Fire", "篝火")); break;
    default: break;
    }
}

#undef LOCTEXT_NAMESPACE

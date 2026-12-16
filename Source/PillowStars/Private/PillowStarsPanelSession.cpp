#include "PillowStarsGameMode.h"

#include "PillowStarsCompanion.h"
#include "PillowStarsSceneScan.h"
#include "Components/WidgetComponent.h"
#include "HAL/PlatformTime.h"

#define LOCTEXT_NAMESPACE "PillowStars"

FText APillowStarsPawn::GetTimerSetting(EPillowControl Control) const
{
    if (Control == EPillowControl::TimerCustom)
    {
        return !IsTimeHidden() && IsControlSelected(Control)
            ? FText::Format(LOCTEXT("CustomDuration", "自定义 · {0} 分钟"), TimerMinutes)
            : LOCTEXT("ChooseTimer", "自定义 · 1–120 分钟");
    }
    if (!TimerDraft) { return FText::GetEmpty(); }
    if (Control == EPillowControl::TimerDuration)
    {
        return FText::Format(LOCTEXT("TimerDurationValue", "{0} 分钟"), TimerDraft->Minutes);
    }
    if (TimerDraft->FadeMinutes > 0)
    {
        return FText::Format(LOCTEXT("TimerFadeValue", "提前 {0} 分钟"), TimerDraft->FadeMinutes);
    }
    return TimerDraft->Minutes == 1 ? LOCTEXT("ShortFade", "全程 · 60 秒") : LOCTEXT("StandardFade", "标准 · 75 秒");
}

void APillowStarsPawn::SetPanelPage(EPillowPanelPage Page)
{
    if (PanelPage != Page || bChoosingTimer || bChoosingGuest || IsInSettings() || IsMiniPanel())
    {
        ResetRoutinePrompt();
        bMiniPanel = false;
        SettingsSection = EPillowControl::None;
        SetTimerPicker(false);
        bChoosingGuest = false;
        GuestFeedback = FText::GetEmpty();
        PanelPage = Page;
        AvatarSelectionError = FText::GetEmpty();
        if (Page != EPillowPanelPage::Companion)
        {
            CancelPendingSummon();
            CancelBedsidePlacement();
        }
        RequestPanelRefresh();
    }
}

void APillowStarsPawn::ActivateControl(EPillowControl Control)
{
    // A name only invites someone during an explicit invitation. Never leave this armed under an overlay.
    if (bChoosingGuest && (Control == EPillowControl::Settings || Control == EPillowControl::Timer))
    {
        SetPanelPage(EPillowPanelPage::Companion);
    }
    if (Control == EPillowControl::OpenCompanionPreferences ||
        PillowPanelLayout::GetControlPage(Control) == EPillowPanelPage::CompanionPreferences)
    {
        if (IsControlVisible(Control)) { ActivateCompanionPreference(Control); }
        return;
    }
    if (PillowPanelLayout::GetControlPage(Control) == EPillowPanelPage::Routines)
    {
        if (IsControlVisible(Control)) { ActivateRoutineControl(Control); }
        return;
    }
    if (PanelPage == EPillowPanelPage::Routines && (Control == EPillowControl::Settings || Control == EPillowControl::Timer))
    {
        ResetRoutinePrompt();
    }
    if (Control == EPillowControl::Settings || PillowPanelLayout::GetControlPage(Control) == EPillowPanelPage::Settings)
    {
        ActivateSettings(Control);
        return;
    }
    if (const auto* Program = FPillowNightProgram::Find(Control))
    {
        BeginBedtime(*Program);
        return;
    }
    if (const auto* Choice = FPillowNightProgram::ForScene(Control))
    {
        SelectScene(Choice->Scene);
        return;
    }
    switch (Control)
    {
    case EPillowControl::ExpandPanel:
        bMiniPanel = false;
        RequestPanelRefresh();
        break;
    case EPillowControl::Drowsy: ToggleDrowsy(); break;
    case EPillowControl::PageTonight: SetPanelPage(EPillowPanelPage::Tonight); break;
    case EPillowControl::OpenRoutines:
        bSaveWithBreath = Bedtime.Program && Bedtime.Program->bBreath;
        SetPanelPage(EPillowPanelPage::Routines);
        break;
    case EPillowControl::TonightClassic:
    case EPillowControl::TonightWoodland:
        NightCollection = Control;
        RequestPanelRefresh();
        break;
    case EPillowControl::ExitBedtime: ExitBedtime(); break;
    case EPillowControl::ResumeBedtime: TogglePanel(); break;
    case EPillowControl::SkipBreath:
        Bedtime.bGuiding = false;
        TogglePanel();
        break;
    case EPillowControl::BedtimeSky: ToggleNightSky(); break;
    case EPillowControl::PageScene: SetPanelPage(EPillowPanelPage::Scene); break;
    case EPillowControl::OpenMixer: SetPanelPage(EPillowPanelPage::Mixer); break;
    case EPillowControl::PickSounds: SetPanelPage(EPillowPanelPage::Audio); break;
    case EPillowControl::SaveMix: SaveCurrentMix(); break;
    case EPillowControl::PlayMix:
    case EPillowControl::QuickMix: PlaySavedMix(); break;
    case EPillowControl::PageAudio: SetPanelPage(EPillowPanelPage::Audio); break;
    case EPillowControl::PageCompanion: SetPanelPage(EPillowPanelPage::Companion); break;
    case EPillowControl::AvatarVictoria:
    case EPillowControl::AvatarEku:
    case EPillowControl::AvatarLime:
    case EPillowControl::AvatarChiffon:
    case EPillowControl::AvatarChocolat:
        if (!IsControlVisible(Control)) { break; }
        if (bChoosingGuest)
        {
            if (HasGuest() && Control == GetGuestAvatar()) { SetPanelPage(EPillowPanelPage::Companion); }
            else { InviteGuest(Control); }
        }
        else { SelectCompanionAvatar(Control); }
        break;
    case EPillowControl::GuestPicker:
        if (!IsControlVisible(Control)) { break; }
        if (bChoosingGuest) { SetPanelPage(EPillowPanelPage::Companion); }
        else
        {
            bChoosingGuest = true;
            GuestFeedback = FText::GetEmpty();
            AvatarSelectionError = FText::GetEmpty();
            RequestPanelRefresh();
        }
        break;
    case EPillowControl::DismissGuest:
        if (IsControlVisible(Control)) { DismissGuest(); }
        break;
    case EPillowControl::Constellations: ToggleConstellations(); break;
    case EPillowControl::Meteors: PlayMeteorShower(); break;
    case EPillowControl::Rain: ToggleRain(); break;
    case EPillowControl::Noise: ToggleNoise(); break;
    case EPillowControl::Companion:
        if (IsWaitingForRoom()) { CancelPendingSummon(); }
        else if (bCompanion) { ToggleCompanion(); }
        else { SummonCompanion(); }
        break;
    case EPillowControl::BedsidePlacement: ToggleBedsidePlacement(); break;
    case EPillowControl::MeasureBed: ToggleBedMeasurement(); break;
    case EPillowControl::BedsideLower: AdjustBedsideHeight(-5.0); break;
    case EPillowControl::BedsideHigher: AdjustBedsideHeight(5.0); break;
    case EPillowControl::SceneScan: RequestSceneScan(); break;
    case EPillowControl::UndoCorner:
        if (IsMeasuringBed() && !BedMeasurementCorners.IsEmpty())
        {
            BedMeasurementCorners.Pop();
            SetBedsideTargetReady(false);
            RequestPanelRefresh();
        }
        break;
    case EPillowControl::Timer:
        CancelPendingSummon();
        SetTimerPicker(IsInSettings() || TimerDraft.IsSet() || !bChoosingTimer);
        SettingsSection = EPillowControl::None;
        RequestPanelRefresh();
        break;
    case EPillowControl::TimerCustom:
        if (!IsControlVisible(Control)) { break; }
        TimerDraft.Emplace();
        if (TimerMinutes > 0)
        {
            TimerDraft->FadeMinutes = WindDown.FadeMinutes;
            TimerDraft->SetMinutes(TimerMinutes);
        }
        RequestPanelRefresh();
        break;
    case EPillowControl::MinuteLess:
    case EPillowControl::MinuteMore:
        if (!IsControlVisible(Control)) { break; }
        TimerDraft->SetMinutes(TimerDraft->Minutes + (Control == EPillowControl::MinuteLess ? -1 : 1));
        RequestPanelRefresh();
        break;
    case EPillowControl::TimerApply:
        if (IsControlVisible(Control)) { SetSleepTimer(TimerDraft->Minutes, TimerDraft->FadeMinutes); }
        break;
    case EPillowControl::ExtendTimer:
        if (IsMiniPanel()) { MiniFeedbackDeadline = FPlatformTime::Seconds() + 2.2; }
        if (IsMiniPanel() && TimerMinutes == 0) { SetSleepTimer(5); }
        else { ExtendSleepTimer(); }
        break;
    case EPillowControl::Timer5: SetSleepTimer(5); break;
    case EPillowControl::TimerOff: SetSleepTimer(0); break;
    case EPillowControl::Timer10: SetSleepTimer(10); break;
    case EPillowControl::Timer15: SetSleepTimer(15); break;
    case EPillowControl::Timer20: SetSleepTimer(20); break;
    case EPillowControl::Timer30: SetSleepTimer(30); break;
    case EPillowControl::Ocean:
    case EPillowControl::Brook:
    case EPillowControl::Crickets:
    case EPillowControl::ForestWind:
    case EPillowControl::Campfire: ToggleRecording(Control); break;
    case EPillowControl::Goodnight: EndSession(); break;
    case EPillowControl::Close: TogglePanel(); break;
    default: break;
    }
}

void APillowStarsPawn::ActivateCompanionPreference(EPillowControl Control)
{
    switch (Control)
    {
    case EPillowControl::OpenCompanionPreferences:
        SetPanelPage(GetPanelPage() == EPillowPanelPage::Companion
            ? EPillowPanelPage::CompanionPreferences : EPillowPanelPage::Companion);
        return;
    case EPillowControl::RememberAvatar:
        CompanionPreferences.bRememberAvatar = !CompanionPreferences.bRememberAvatar;
        CompanionPreferences.Avatar = CompanionPreferences.bRememberAvatar ? SelectedAvatar : EPillowControl::AvatarVictoria;
        break;
    case EPillowControl::CompanionASMR:
        CompanionPreferences.bASMR = !CompanionPreferences.bASMR;
        break;
    case EPillowControl::PaceNatural: CompanionPreferences.Pace = EPillowCompanionPace::Natural; break;
    case EPillowControl::PaceGradual: CompanionPreferences.Pace = EPillowCompanionPace::Gradual; break;
    case EPillowControl::PaceQuiet: CompanionPreferences.Pace = EPillowCompanionPace::Quiet; break;
    default: return;
    }
    Companion->SetPace(CompanionPreferences.Pace);
    SaveCompanionPreferences();
    RequestPanelRefresh();
}

FText APillowStarsPawn::GetCompanionPaceLabel() const
{
    switch (CompanionPreferences.Pace)
    {
    case EPillowCompanionPace::Gradual: return LOCTEXT("GradualLabel", "慢慢入睡");
    case EPillowCompanionPace::Quiet: return LOCTEXT("QuietLabel", "安静陪伴");
    default: return LOCTEXT("NaturalLabel", "自然陪伴");
    }
}

bool APillowStarsPawn::IsControlSelected(EPillowControl Control) const
{
    if (const auto* Choice = FPillowNightProgram::ForScene(Control))
    {
        return Scene == Choice->Scene;
    }
    switch (Control)
    {
    case EPillowControl::SettingsGeneral:
    case EPillowControl::SettingsAbout:
    case EPillowControl::SettingsUpdates:
    case EPillowControl::SettingsPrivacy: return SettingsSection == Control;
    case EPillowControl::Terms:
    case EPillowControl::Privacy:
    case EPillowControl::Credits: return SettingsSection == EPillowControl::SettingsPrivacy && Control == SettingsDocument;
    case EPillowControl::FollowView: return bFollowPanel;
    case EPillowControl::HideTime: return bHideTime;
    case EPillowControl::PageTonight:
        return GetPanelPage() == EPillowPanelPage::Tonight || GetPanelPage() == EPillowPanelPage::Routines;
    case EPillowControl::RoutineBreath: return bSaveWithBreath;
    case EPillowControl::PageScene: return GetPanelPage() == EPillowPanelPage::Scene;
    case EPillowControl::PageAudio: return GetPanelPage() == EPillowPanelPage::Audio || GetPanelPage() == EPillowPanelPage::Mixer;
    case EPillowControl::PageCompanion:
        return GetPanelPage() == EPillowPanelPage::Companion || GetPanelPage() == EPillowPanelPage::CompanionPreferences;
    case EPillowControl::PaceNatural: return CompanionPreferences.Pace == EPillowCompanionPace::Natural;
    case EPillowControl::PaceGradual: return CompanionPreferences.Pace == EPillowCompanionPace::Gradual;
    case EPillowControl::PaceQuiet: return CompanionPreferences.Pace == EPillowCompanionPace::Quiet;
    case EPillowControl::RememberAvatar: return HasAvatarChoices() && CompanionPreferences.bRememberAvatar;
    case EPillowControl::CompanionASMR: return CompanionPreferences.bASMR;
    case EPillowControl::AvatarVictoria:
    case EPillowControl::AvatarEku:
    case EPillowControl::AvatarLime:
    case EPillowControl::AvatarChiffon:
    case EPillowControl::AvatarChocolat:
        return bChoosingGuest ? HasGuest() && GetGuestAvatar() == Control : SelectedAvatar == Control;
    case EPillowControl::TonightClassic:
    case EPillowControl::TonightWoodland: return NightCollection == Control;
    case EPillowControl::Constellations: return AreConstellationsVisible();
    case EPillowControl::Rain: return IsRainOn();
    case EPillowControl::Noise: return IsNoiseOn();
    case EPillowControl::Companion: return IsCompanionOn();
    case EPillowControl::Timer: return TimerMinutes > 0 || (bChoosingTimer && !IsInSettings());
    case EPillowControl::TimerOff: return TimerMinutes == 0;
    case EPillowControl::Timer5: return TimerMinutes == 5 && !WindDown.FadeMinutes;
    case EPillowControl::Timer10: return TimerMinutes == 10 && !WindDown.FadeMinutes;
    case EPillowControl::Timer15: return TimerMinutes == 15 && !WindDown.FadeMinutes;
    case EPillowControl::Timer20: return TimerMinutes == 20 && !WindDown.FadeMinutes;
    case EPillowControl::Timer30: return TimerMinutes == 30 && !WindDown.FadeMinutes;
    case EPillowControl::TimerCustom:
        return TimerMinutes > 0 && (WindDown.FadeMinutes || (TimerMinutes != 5 && TimerMinutes != 10
            && TimerMinutes != 15 && TimerMinutes != 20 && TimerMinutes != 30));
    case EPillowControl::Ocean:
    case EPillowControl::Brook:
    case EPillowControl::Crickets:
    case EPillowControl::ForestWind:
    case EPillowControl::Campfire: return SelectedRecording == Control;
    default: return false;
    }
}

bool APillowStarsPawn::IsControlVisible(EPillowControl Control) const
{
    if (IsMiniPanel()) { return PillowPanelLayout::FindMiniControl(Control) != nullptr; }
    if (Control == EPillowControl::ExpandPanel) { return false; }
    if (Control == EPillowControl::OpenCompanionPreferences)
    {
        return GetPanelPage() == EPillowPanelPage::CompanionPreferences
            || (GetPanelPage() == EPillowPanelPage::Companion && !bChoosingGuest && !IsPlacingCompanion() && !IsWaitingForRoom());
    }
    if (Control == EPillowControl::QuickMix)
    {
        return GetPanelPage() == EPillowPanelPage::Tonight && !Bedtime.Program && HasSavedMix();
    }
    if (Control == EPillowControl::OpenMixer)
    {
        return GetPanelPage() == EPillowPanelPage::Audio || (GetPanelPage() == EPillowPanelPage::Tonight && Bedtime.Program);
    }
    const TOptional<EPillowPanelPage> Page = PillowPanelLayout::GetControlPage(Control);
    if (!Page)
    {
        return Control != EPillowControl::None;
    }
    if (*Page != GetPanelPage())
    {
        return false;
    }
    if (*Page == EPillowPanelPage::Routines) { return IsRoutineControlVisible(Control); }
    if (*Page == EPillowPanelPage::CustomTimer)
    {
        if (!TimerDraft) { return false; }
        if (Control == EPillowControl::TimerFade) { return TimerDraft->MaxFadeIndex() > 0; }
        if (Control == EPillowControl::MinuteLess) { return TimerDraft->Minutes > 1; }
        if (Control == EPillowControl::MinuteMore) { return TimerDraft->Minutes < FPillowTimerDraft::MaxMinutes; }
        return true;
    }
    if (*Page == EPillowPanelPage::CompanionPreferences)
    {
        return Control != EPillowControl::RememberAvatar || HasAvatarChoices();
    }
    if (*Page == EPillowPanelPage::Settings)
    {
        switch (Control)
        {
        case EPillowControl::FollowView:
        case EPillowControl::HideTime:
        case EPillowControl::ResetPanel: return SettingsSection == EPillowControl::SettingsGeneral;
        case EPillowControl::OpenRelease: return SettingsSection == EPillowControl::SettingsUpdates;
        case EPillowControl::Terms:
        case EPillowControl::Privacy:
        case EPillowControl::Credits: return SettingsSection == EPillowControl::SettingsPrivacy;
        default: return true;
        }
    }
    if (Control == EPillowControl::ExtendTimer) { return TimerMinutes > 0; }
    if (Control == EPillowControl::PlayMix) { return HasSavedMix() && !MatchesSavedMix(); }
    if (Control == EPillowControl::SaveMix) { return !PendingRecordingLoad && CaptureMix().HasAudibleLayer() && !MatchesSavedMix(); }
    if (*Page == EPillowPanelPage::Tonight)
    {
        if (Control == EPillowControl::OpenRoutines) { return true; }
        if (!Bedtime.Program)
        {
            if (Control == EPillowControl::TonightClassic || Control == EPillowControl::TonightWoodland) { return true; }
            const auto* Program = FPillowNightProgram::Find(Control);
            return Program && Program->Collection == NightCollection;
        }
        return Control == EPillowControl::ResumeBedtime || Control == EPillowControl::ExitBedtime
            || Control == (IsBreathing() ? EPillowControl::SkipBreath : EPillowControl::BedtimeSky);
    }
    if (*Page != EPillowPanelPage::Companion)
    {
        return true;
    }
    if (PillowPanelLayout::IsAvatar(Control))
    {
        if (!HasAvatarChoices() || IsPlacingCompanion() || !AvailableAvatars.Contains(Control)) { return false; }
        return bChoosingGuest ? Control != SelectedAvatar : !HasGuest() || Control != GetGuestAvatar();
    }
    if (IsPlacingCompanion())
    {
        if (PillowPanelLayout::IsBedsideHeightControl(Control))
        {
            return IsMeasuringBed() ? BedMeasurementCorners.IsEmpty() : !CurrentMattress.IsValid();
        }
        if (Control == EPillowControl::UndoCorner)
        {
            return IsMeasuringBed() && !BedMeasurementCorners.IsEmpty();
        }
        return Control == (IsMeasuringBed() ? EPillowControl::MeasureBed : EPillowControl::BedsidePlacement);
    }
    if (bChoosingGuest)
    {
        return Control == EPillowControl::GuestPicker || (Control == EPillowControl::DismissGuest && HasGuest());
    }
    switch (Control)
    {
    case EPillowControl::Companion: return bCompanion || IsWaitingForRoom() || bBedsideViewValid;
    case EPillowControl::GuestPicker: return HasGuest() || CanInviteGuest();
    case EPillowControl::BedsidePlacement: return bBedsideViewValid && !Companion->IsEntering();
    case EPillowControl::MeasureBed: return bDeviceXR && !bSimulatorRoom && bBedsideViewValid && !Companion->IsEntering();
    case EPillowControl::SceneScan:
        return bDeviceXR && bBedsideViewValid && SceneScan->IsSupported() && !SceneScan->IsBusy() && !Companion->IsEntering();
    default: return false;
    }
}

FPillowControlBounds APillowStarsPawn::GetPanelBounds(const FPillowControlBounds& Bounds) const
{
    using namespace PillowPanelLayout;
    if (IsMiniPanel())
    {
        if (const auto* Mini = FindMiniControl(Bounds.Control)) { return *Mini; }
        return Bounds;
    }
    if (Bounds.Control >= EPillowControl::SaveRoutine1 && Bounds.Control <= EPillowControl::SaveRoutine3
        && !Routines[RoutineIndex(Bounds.Control)])
    {
        return {Bounds.Control, 892, Bounds.Y, 142, Bounds.Height};
    }
    if (GetPanelPage() != EPillowPanelPage::Companion || GetControlPage(Bounds.Control) != EPillowPanelPage::Companion)
    {
        return Bounds;
    }
    const bool bAvatar = IsAvatar(Bounds.Control);
    const TConstArrayView<EPillowControl> Row = bAvatar
        ? TConstArrayView<EPillowControl>(Avatars) : TConstArrayView<EPillowControl>(CompanionActions);
    int32 Index = INDEX_NONE;
    int32 Count = 0;
    for (EPillowControl Control : Row)
    {
        if (IsControlVisible(Control))
        {
            if (Control == Bounds.Control)
            {
                Index = Count;
            }
            ++Count;
        }
    }
    if (Index == INDEX_NONE)
    {
        return Bounds;
    }
    constexpr int32 Gap = 14;
    constexpr int32 TotalWidth = 988;
    const int32 Width = Count == 1 ? 320 : (TotalWidth - (Count - 1) * Gap) / Count;
    return {Bounds.Control, 46 + Index * (Width + Gap), Bounds.Y, Width, Bounds.Height};
}

bool APillowStarsPawn::IsCompanionLying() const
{
    return bCompanion && Companion->GetCompanionPose() != EPillowCompanionPose::Seated;
}

FText APillowStarsPawn::GetCompanionPlacementHint() const
{
    if (!bBedsideViewValid)
    {
        return LOCTEXT("AwaitPlacementTracking", "等待头显定位");
    }
    if (IsMeasuringBed())
    {
        switch (BedMeasurementCorners.Num())
        {
        case 0: return LOCTEXT("MeasureFootCorner", "1 / 3   调好床面高度，点击床尾一角");
        case 1: return LOCTEXT("MeasureHeadCorner", "2 / 3   沿床的长边，点击同侧床头角");
        default: return LOCTEXT("MeasureAcrossCorner", "3 / 3   点击另一侧的床头角");
        }
    }
    if (IsPlacingCompanion())
    {
        if (bBedsideTargetReady)
        {
            return LOCTEXT("ConfirmBedsidePoint", "点击确认位置");
        }
        return IsPlacingLyingPose() ? LOCTEXT("AimBedCenter", "从床尾指向床心，点击确认")
            : LOCTEXT("PickBedsidePoint", "从床外指向床沿，点击放置");
    }
    if (!AvatarSelectionError.IsEmpty())
    {
        return AvatarSelectionError;
    }
    if (!GuestFeedback.IsEmpty()) { return GuestFeedback; }
    if (bChoosingGuest)
    {
        if (!HasGuest()) { return LOCTEXT("InviteByName", "点击名字邀请她加入，主角会留在原处"); }
        return AvailableAvatars.Num() > 2 ? LOCTEXT("SwapGuest", "选择其他名字更换同伴，主角会留在原处")
            : LOCTEXT("OnlyGuest", "收回同伴后，主角会继续陪你");
    }
    if (IsWaitingForRoom() || SceneScan->IsBusy())
    {
        return IsWaitingForRoom() ? LOCTEXT("WaitingForRoom", "正在寻找门和床，可随时取消")
            : LOCTEXT("ScanningRoom", "正在读取房间");
    }
    if (bBedTooSmallForLying)
    {
        return LOCTEXT("BedTooSmall", "当前床面无法容纳躺姿，请重新标记床面");
    }
    if (bBedSurfaceMeasured)
    {
        return LOCTEXT("BedMeasured", "床面已标记");
    }
    if (bCompanion)
    {
        return Companion->IsEntering() ? LOCTEXT("EnteringRoom", "正在进门") : FText::GetEmpty();
    }
    switch (SceneScan->GetStatus())
    {
    case EPillowStarsSceneScanStatus::NoBed: return LOCTEXT("NoBed", "没有找到床，可以手动选床沿");
    case EPillowStarsSceneScanStatus::PermissionDenied: return LOCTEXT("ScanDenied", "房间权限未开启，可以手动选床沿");
    case EPillowStarsSceneScanStatus::Failed: return LOCTEXT("ScanFailed", "读取房间失败，请重试或手动选床沿");
    default: return FText::GetEmpty();
    }
}

FText APillowStarsPawn::GetSceneScanLabel() const
{
    switch (SceneScan->GetStatus())
    {
    case EPillowStarsSceneScanStatus::BedsReady:
    case EPillowStarsSceneScanStatus::NoBed: return LOCTEXT("RescanRoom", "重新扫描");
    case EPillowStarsSceneScanStatus::PermissionDenied: return LOCTEXT("GrantSceneAccess", "授权扫描");
    case EPillowStarsSceneScanStatus::Failed: return LOCTEXT("RetryRoomScan", "重试扫描");
    default: return bOS6Preview ? LOCTEXT("ScanRoom", "空间扫描") : LOCTEXT("CalibrateRoom", "房间标定");
    }
}

FText APillowStarsPawn::GetAudioStatus() const
{
    if (bRecordingFailed)
    {
        return LOCTEXT("AudioFailed", "加载失败，请重试");
    }
    return HasPendingAudio() ? LOCTEXT("AudioLoading", "加载中…") : FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE

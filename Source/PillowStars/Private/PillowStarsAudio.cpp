#include "PillowStarsGameMode.h"

#include "Algo/IndexOf.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

#define LOCTEXT_NAMESPACE "PillowStarsAudio"

DEFINE_LOG_CATEGORY_STATIC(LogPillowAudio, Log, All);

namespace
{
struct FRecording
{
    EPillowControl Control;
    const TCHAR* Asset;
};

constexpr FRecording AmbienceRecordings[] = {
    {EPillowControl::Ocean, TEXT("S_Ocean")},
    {EPillowControl::Brook, TEXT("S_Brook")},
    {EPillowControl::Crickets, TEXT("S_Crickets")},
    {EPillowControl::ForestWind, TEXT("S_ForestWind")},
    {EPillowControl::Campfire, TEXT("S_Campfire")},
};

FString SoundAssetPath(const TCHAR* Name)
{
    return FString::Printf(TEXT("/Game/PillowStars/Audio/%s.%s"), Name, Name);
}

void CancelSoundLoad(TSharedPtr<FStreamableHandle>& Pending)
{
    if (Pending)
    {
        Pending->CancelHandle();
        Pending.Reset();
    }
}

}

void APillowStarsPawn::InitializeAudio()
{
    MixFile = FPaths::ProjectSavedDir() / TEXT("PillowStars/Favorite.mix");
    SavedMix = FPillowSavedMix::Load(MixFile);
    Purr->SetSound(LoadObject<USoundWave>(nullptr, *SoundAssetPath(TEXT("S_Purr"))));
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(AmbienceRecordings); ++Index)
    {
        UAudioComponent* Recording = NewObject<UAudioComponent>(this);
        Recording->bAutoActivate = false;
        Recording->SetupAttachment(GetRootComponent());
        Recording->OnAudioFinishedNative.AddUObject(this, &APillowStarsPawn::ReleaseStoppedRecording, Index);
        Recording->RegisterComponent();
        Recordings.Add(Recording);
    }
}

float APillowStarsPawn::TrackVolume(const UAudioComponent* Track) const
{
    if (Track == Rain) { return PlaybackVolume() * Levels.Rain; }
    if (Track == Noise) { return PlaybackVolume() * Levels.Noise; }
    if (Track == Purr || Track == DoorAudio || Track == FootstepAudio) { return CompanionVolume(); }
    return PlaybackVolume() * Levels.Nature;
}

void APillowStarsPawn::ApplyTrackVolume()
{
    const auto Apply = [this](UAudioComponent* Track, bool bOutgoing)
    {
        if (!Track || (!Track->Sound && !(Track == Rain && bRain) && !(Track == Noise && bNoise)))
        {
            return;
        }
        const float Target = TrackVolume(Track);
        // Restoring an earlier mix must not lift a fading tail. Muting still works.
        if (Target > Track->VolumeMultiplier && (bOutgoing || Track->GetPlayState() == EAudioComponentPlayState::FadingOut))
        {
            return;
        }
        if (!FMath::IsNearlyEqual(Track->VolumeMultiplier, Target))
        {
            Track->SetVolumeMultiplier(Target);
        }
    };
    Apply(Noise, !bNoise);
    Apply(Rain, !bRain);
    Apply(Purr, bEnding);
    Apply(DoorAudio, bEnding);
    Apply(FootstepAudio, bEnding);
    for (int32 Index = 0; Index < Recordings.Num(); ++Index)
    {
        Apply(Recordings[Index], AmbienceRecordings[Index].Control != SelectedRecording);
    }
}

void APillowStarsPawn::StartTrack(UAudioComponent* Track, bool bEnabled)
{
    if (bEnabled && Track->Sound)
    {
        Track->SetVolumeMultiplier(TrackVolume(Track));
        if (Track->IsPlaying())
        {
            Track->AdjustVolume(0.45f, 1.0f, EAudioFaderCurve::SCurve);
        }
        else
        {
            Track->FadeIn(1.4f, 1.0f, 0.0f, EAudioFaderCurve::SCurve);
        }
    }
    else if (Track->IsPlaying())
    {
        Track->FadeOut(0.85f, 0.0f, EAudioFaderCurve::SCurve);
    }
}

void APillowStarsPawn::SyncLoop(EPillowControl Layer)
{
    // Rain and white noise can overlap one another and a nature recording.
    // Keep a separate request for each, then retain the wave for instant replays.
    const bool bIsRain = Layer == EPillowControl::Rain;
    UAudioComponent* Track = bIsRain ? Rain.Get() : Noise.Get();
    const bool bEnabled = bIsRain ? bRain : bNoise;
    auto& Pending = bIsRain ? PendingRainLoad : PendingNoiseLoad;
    if (!bEnabled || Track->Sound)
    {
        CancelSoundLoad(Pending);
        StartTrack(Track, bEnabled);
        return;
    }
    if (Pending) { return; }
    Track->SetVolumeMultiplier(TrackVolume(Track));
    bRecordingFailed = false;
    const auto Finish = [this, bIsRain](TSharedPtr<FStreamableHandle> Handle)
    {
        auto& Latest = bIsRain ? PendingRainLoad : PendingNoiseLoad;
        if (Latest != Handle) { return; }
        Latest.Reset();
        bool& bWanted = bIsRain ? bRain : bNoise;
        if (bEnding || !bWanted) { return; }
        UAudioComponent* Loop = bIsRain ? Rain.Get() : Noise.Get();
        if (USoundWave* Wave = Handle ? Handle->GetLoadedAsset<USoundWave>() : nullptr)
        {
            Loop->SetSound(Wave);
            // Read the current mix, including any slider or bedtime changes during loading.
            StartTrack(Loop, true);
            RequestPanelRefresh();
            return;
        }
        bWanted = false;
        bRecordingFailed = true;
        UE_LOG(LogPillowAudio, Warning, TEXT("Could not load %s."), *Loop->GetName());
        RequestPanelRefresh();
    };
    const FSoftObjectPath Path(SoundAssetPath(bIsRain ? TEXT("S_Rain") : TEXT("S_WhiteNoise")));
    Pending = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
        FStreamableDelegateWithHandle::CreateWeakLambda(this, Finish));
    if (!Pending) { Finish(nullptr); }
}

void APillowStarsPawn::ToggleNoise()
{
    LeaveGoodnight();
    bMixSaveFailed = false;
    bNoise = !bNoise;
    SyncLoop(EPillowControl::Noise);
    RequestPanelRefresh();
}

void APillowStarsPawn::ToggleRain()
{
    LeaveGoodnight();
    bMixSaveFailed = false;
    bRain = !bRain;
    SyncLoop(EPillowControl::Rain);
    RequestPanelRefresh();
}

void APillowStarsPawn::ToggleRecording(EPillowControl Control)
{
    LeaveGoodnight();
    bMixSaveFailed = false;
    bRecordingFailed = false;
    CancelSoundLoad(PendingRecordingLoad);
    SelectedRecording = SelectedRecording == Control ? EPillowControl::None : Control;
    if (SelectedRecording == EPillowControl::None)
    {
        SwitchPlayingRecording(INDEX_NONE);
    }
    else
    {
        LastNature = Control;
        const int32 Index = Algo::IndexOfBy(AmbienceRecordings, SelectedRecording, &FRecording::Control);
        if (!Recordings.IsValidIndex(Index))
        {
            SelectedRecording = Recordings.IsValidIndex(PlayingRecordingIndex)
                ? AmbienceRecordings[PlayingRecordingIndex].Control : EPillowControl::None;
            bRecordingFailed = true;
        }
        else if (Recordings[Index]->Sound)
        {
            SwitchPlayingRecording(Index);
        }
        else
        {
            const FSoftObjectPath Path(SoundAssetPath(AmbienceRecordings[Index].Asset));
            PendingRecordingLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
                FStreamableDelegate::CreateUObject(this, &APillowStarsPawn::FinishLoadingRecording, Index, Path));
            if (!PendingRecordingLoad)
            {
                FinishLoadingRecording(Index, Path);
            }
        }
    }
    RequestPanelRefresh();
}

void APillowStarsPawn::SwitchPlayingRecording(int32 Index)
{
    const int32 Previous = PlayingRecordingIndex;
    if (Previous == Index)
    {
        // A superseded async replacement may have held the old loop at a lower level.
        ApplyTrackVolume();
        return;
    }
    PlayingRecordingIndex = Index;
    if (Recordings.IsValidIndex(Index))
    {
        StartTrack(Recordings[Index], true);
    }
    if (Recordings.IsValidIndex(Previous))
    {
        StartTrack(Recordings[Previous], false);
        ReleaseStoppedRecording(Recordings[Previous], Previous);
    }
}

void APillowStarsPawn::CancelRecordingLoad()
{
    CancelSoundLoad(PendingRecordingLoad);
    CancelSoundLoad(PendingNoiseLoad);
    CancelSoundLoad(PendingRainLoad);
}

void APillowStarsPawn::FinishLoadingRecording(int32 Index, FSoftObjectPath Path)
{
    if (bEnding || AmbienceRecordings[Index].Control != SelectedRecording)
    {
        return;
    }

    if (USoundWave* Sound = Cast<USoundWave>(Path.ResolveObject()))
    {
        Recordings[Index]->SetSound(Sound);
        SwitchPlayingRecording(Index);
    }
    else
    {
        SelectedRecording = Recordings.IsValidIndex(PlayingRecordingIndex)
            ? AmbienceRecordings[PlayingRecordingIndex].Control : EPillowControl::None;
        bRecordingFailed = true;
        if (SelectedRecording != EPillowControl::None)
        {
            LastNature = SelectedRecording;
        }
        ApplyTrackVolume();
        UE_LOG(LogPillowAudio, Warning, TEXT("Could not load ambience %s."), *Path.ToString());
    }
    PendingRecordingLoad.Reset();
    RequestPanelRefresh();
}

void APillowStarsPawn::ReleaseStoppedRecording(UAudioComponent* Recording, int32 Index)
{
    if (Index != PlayingRecordingIndex && Recording->Sound && !Recording->IsPlaying())
    {
        Recording->SetSound(nullptr);
    }
}

void APillowStarsPawn::FadeOutAudio(float Seconds)
{
    bNoise = false;
    bRain = false;
    bRecordingFailed = false;
    SelectedRecording = EPillowControl::None;
    PlayingRecordingIndex = INDEX_NONE;
    CancelRecordingLoad();
    for (UAudioComponent* Track : {Noise.Get(), Rain.Get(), Purr.Get()})
    {
        if (Track->IsPlaying())
        {
            Track->FadeOut(Seconds, 0.0f, EAudioFaderCurve::SCurve);
        }
    }
    for (int32 Index = 0; Index < Recordings.Num(); ++Index)
    {
        UAudioComponent* Recording = Recordings[Index];
        if (Recording->IsPlaying())
        {
            Recording->FadeOut(Seconds, 0.0f, EAudioFaderCurve::SCurve);
        }
        ReleaseStoppedRecording(Recording, Index);
    }
}

void APillowStarsPawn::SetVolume(float Value)
{
    Volume = FMath::Clamp(Value, 0.0f, 1.0f);
    ApplyTrackVolume();
    RequestPanelRefresh();
}

void APillowStarsPawn::IncreaseVolume()
{
    SetVolume(Volume + 0.05f);
}

void APillowStarsPawn::DecreaseVolume()
{
    SetVolume(Volume - 0.05f);
}

float APillowStarsPawn::GetSliderValue(EPillowControl Control) const
{
    switch (Control)
    {
    case EPillowControl::BrightnessSlider: return Brightness;
    case EPillowControl::SkyLevel: return SkyBrightness;
    case EPillowControl::VolumeSlider: return Volume;
    case EPillowControl::TimerDuration: return TimerDraft ? TimerDraft->DurationFraction() : 0.0f;
    case EPillowControl::TimerFade: return TimerDraft ? TimerDraft->FadeFraction() : 0.0f;
    case EPillowControl::RainLevel: return bRain ? Levels.Rain : 0.0f;
    case EPillowControl::NoiseLevel: return bNoise ? Levels.Noise : 0.0f;
    case EPillowControl::NatureLevel: return SelectedRecording != EPillowControl::None ? Levels.Nature : 0.0f;
    case EPillowControl::CompanionLevel: return Levels.Companion;
    default: return 0.0f;
    }
}

void APillowStarsPawn::SetMixerLevel(EPillowControl Control, float Value)
{
    if (FMath::IsNearlyEqual(Value, GetSliderValue(Control), 1.e-6f))
    {
        return;
    }
    bMixSaveFailed = false;
    const bool bOn = Value > 0.0f;
    // At the left stop, release the loop. Another drag starts it at the new level.
    switch (Control)
    {
    case EPillowControl::RainLevel:
        Levels.Rain = bOn ? Value : 0.70f;
        if (bOn != bRain) { ToggleRain(); }
        break;
    case EPillowControl::NoiseLevel:
        Levels.Noise = bOn ? Value : 0.40f;
        if (bOn != bNoise) { ToggleNoise(); }
        break;
    case EPillowControl::NatureLevel:
        Levels.Nature = bOn ? Value : 1.0f;
        if (bOn != (SelectedRecording != EPillowControl::None)) { ToggleRecording(LastNature); }
        break;
    case EPillowControl::CompanionLevel:
        Levels.Companion = Value;
        break;
    default:
        return;
    }
    ApplyTrackVolume();
    RequestPanelRefresh();
}

FPillowSavedMix APillowStarsPawn::CaptureMix() const
{
    return {Levels, bRain, bNoise, SelectedRecording};
}

void APillowStarsPawn::ApplyMix(const FPillowSavedMix& Mix)
{
    LeaveGoodnight();
    bMixSaveFailed = false;
    bRecordingFailed = false;
    Levels = Mix.Levels;
    if (Mix.bRain != bRain) { ToggleRain(); }
    if (Mix.bNoise != bNoise) { ToggleNoise(); }
    if (Mix.Recording != SelectedRecording) { ToggleRecording(Mix.Recording); }
    ApplyTrackVolume();
    RequestPanelRefresh();
}

bool APillowStarsPawn::MatchesSavedMix() const
{
    return SavedMix && SavedMix->bRain == bRain && SavedMix->bNoise == bNoise && SavedMix->Recording == SelectedRecording
        && (!bRain || FMath::IsNearlyEqual(Levels.Rain, SavedMix->Levels.Rain, 1.e-6f))
        && (!bNoise || FMath::IsNearlyEqual(Levels.Noise, SavedMix->Levels.Noise, 1.e-6f))
        && (SelectedRecording == EPillowControl::None || FMath::IsNearlyEqual(Levels.Nature, SavedMix->Levels.Nature, 1.e-6f))
        && FMath::IsNearlyEqual(Levels.Companion, SavedMix->Levels.Companion, 1.e-6f);
}

void APillowStarsPawn::SaveCurrentMix()
{
    const FPillowSavedMix Mix = CaptureMix();
    if (PendingRecordingLoad || !Mix.HasAudibleLayer() || MatchesSavedMix())
    {
        return;
    }
    bMixSaveFailed = !Mix.Save(MixFile);
    if (!bMixSaveFailed)
    {
        SavedMix = Mix;
    }
    RequestPanelRefresh();
}

void APillowStarsPawn::PlaySavedMix()
{
    if (SavedMix)
    {
        ApplyMix(*SavedMix);
        SetPanelPage(EPillowPanelPage::Mixer);
    }
}

FText APillowStarsPawn::GetMixerStatus() const
{
    if (bMixSaveFailed) { return LOCTEXT("SaveError", "收藏失败，请重试"); }
    if (bRecordingFailed || HasPendingAudio()) { return GetAudioStatus(); }
    if (Volume <= 0.0f) { return LOCTEXT("MasterMuted", "总音量已静音"); }
    if (MatchesSavedMix()) { return LOCTEXT("FavoriteActive", "正在听收藏的混音"); }
    if (!CaptureMix().HasAudibleLayer()) { return LOCTEXT("MixerHelp", "拖动滑块，开启想听的声音"); }
    return SavedMix ? LOCTEXT("Replace", "更新会替换原来的收藏") : LOCTEXT("Local", "收藏后可在「今晚」直接播放");
}

#undef LOCTEXT_NAMESPACE

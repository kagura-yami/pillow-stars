#include "PillowStarsGameMode.h"

#include "Components/WidgetComponent.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "PillowStarsRoutines"

namespace
{
FText RoutineSlotName(int32 Index)
{
    static const FText Names[] = {
        LOCTEXT("One", "方案一"), LOCTEXT("Two", "方案二"), LOCTEXT("Three", "方案三")
    };
    static_assert(UE_ARRAY_COUNT(Names) == FPillowRoutine::Count);
    return Names[Index];
}

FText RoutineSceneName(const FPillowRoutine& Routine)
{
    if (Routine.SkyBrightness == 0.0f) { return LOCTEXT("Unlit", "无光效"); }
    switch (Routine.Scene)
    {
    case EPillowScene::Stars: return Routine.bConstellations ? LOCTEXT("Lines", "星座") : LOCTEXT("Stars", "星空");
    case EPillowScene::Rain: return LOCTEXT("Rain", "雨夜");
    case EPillowScene::Moon: return LOCTEXT("Moon", "月夜");
    case EPillowScene::Fireflies: return LOCTEXT("Fireflies", "萤火");
    case EPillowScene::Embers: return LOCTEXT("Embers", "余烬");
    default: return LOCTEXT("Dark", "无光效");
    }
}

FText RoutineTitle(int32 Index, const FPillowRoutine& Routine)
{
    return FText::Format(LOCTEXT("Title", "{0} · {1}"), RoutineSlotName(Index), RoutineSceneName(Routine));
}
}

FString APillowStarsPawn::RoutinePath(int32 Index) const
{
    return RoutineDirectory / FString::Printf(TEXT("Routine%d.bin"), Index + 1);
}

void APillowStarsPawn::LoadRoutines()
{
    ResetRoutinePrompt();
    for (int32 Index = 0; Index < FPillowRoutine::Count; ++Index)
    {
        Routines[Index] = FPillowRoutine::Load(RoutinePath(Index));
    }
}

void APillowStarsPawn::ResetRoutinePrompt()
{
    ConfirmRoutineIndex = INDEX_NONE;
    bDeleteRoutine = false;
    RoutineFeedback = FText::GetEmpty();
}

bool APillowStarsPawn::IsRoutineControlVisible(EPillowControl Control) const
{
    if (Control == EPillowControl::RoutineBreath) { return true; }
    const int32 Index = PillowPanelLayout::RoutineIndex(Control);
    if (Index == INDEX_NONE) { return false; }
    if (Control >= EPillowControl::CancelRoutine1 && Control <= EPillowControl::ConfirmRoutine3)
    {
        return Index == ConfirmRoutineIndex;
    }
    return Index != ConfirmRoutineIndex && (Routines[Index].IsSet()
        || (Control >= EPillowControl::SaveRoutine1 && Control <= EPillowControl::SaveRoutine3));
}

void APillowStarsPawn::ActivateRoutineControl(EPillowControl Control)
{
    if (Control == EPillowControl::RoutineBreath)
    {
        ResetRoutinePrompt();
        bSaveWithBreath = !bSaveWithBreath;
        RoutineFeedback = bSaveWithBreath ? LOCTEXT("Include", "保存时加入呼吸引导") : LOCTEXT("Omit", "保存时跳过呼吸引导");
        RequestPanelRefresh();
        return;
    }
    const int32 Index = PillowPanelLayout::RoutineIndex(Control);
    if (Index == INDEX_NONE) { return; }
    const bool bConfirmed = Index == ConfirmRoutineIndex && Control >= EPillowControl::ConfirmRoutine1
        && Control <= EPillowControl::ConfirmRoutine3;
    const bool bRemove = bConfirmed && bDeleteRoutine;
    ResetRoutinePrompt();
    if (Control >= EPillowControl::PlayRoutine1 && Control <= EPillowControl::PlayRoutine3)
    {
        PlayRoutine(Index);
        return;
    }
    if (bRemove)
    {
        IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
        const FString Path = RoutinePath(Index);
        if (Files.DeleteFile(*Path) || !Files.FileExists(*Path))
        {
            Routines[Index].Reset();
            RoutineFeedback = FText::Format(LOCTEXT("Deleted", "已删除{0}"), RoutineSlotName(Index));
        }
        else { RoutineFeedback = LOCTEXT("DeleteError", "删除失败，请重试"); }
    }
    else if (bConfirmed || !Routines[Index])
    {
        SaveRoutine(Index);
    }
    else if (Control >= EPillowControl::SaveRoutine1 && Control <= EPillowControl::DeleteRoutine3)
    {
        ConfirmRoutineIndex = Index;
        bDeleteRoutine = Control >= EPillowControl::DeleteRoutine1;
    }
    RequestPanelRefresh();
}

void APillowStarsPawn::SaveRoutine(int32 Index)
{
    if (PendingRecordingLoad)
    {
        RoutineFeedback = LOCTEXT("Loading", "声音加载中，请稍后再保存");
        return;
    }
    const FPillowRoutine Current{Scene, CaptureMix(), SkyBrightness, TimerMinutes, bConstellations, bSaveWithBreath, WindDown.FadeMinutes};
    if (!Current.Save(RoutinePath(Index)))
    {
        RoutineFeedback = LOCTEXT("SaveError", "保存失败，请重试");
        return;
    }
    Routines[Index] = Current;
    RoutineFeedback = FText::Format(LOCTEXT("Saved", "已保存到{0}"), RoutineSlotName(Index));
}

void APillowStarsPawn::PlayRoutine(int32 Index)
{
    if (!Routines[Index]) { return; }
    const FPillowRoutine& Routine = *Routines[Index];
    const FPillowNightProgram* ArtSource = FPillowNightProgram::ForScene(Routine.SkyBrightness > 0.0f
        ? Routine.Scene : EPillowScene::Night);
    if (!ArtSource) { return; }
    PlayingRoutine = *ArtSource;
    PlayingRoutine->Scene = Routine.Scene;
    PlayingRoutine->Name = RoutineTitle(Index, Routine);
    PlayingRoutine->Description = RoutineSlotName(Index);
    PlayingRoutine->Minutes = Routine.Minutes;
    PlayingRoutine->bBreath = Routine.bBreath;
    PlayingRoutine->Recording = Routine.Mix.Recording;
    BeginBedtime(*PlayingRoutine, &Routine);
}

int32 APillowStarsPawn::GetRoutineArt(int32 Index) const
{
    if (!Routines[Index]) { return INDEX_NONE; }
    const auto& Routine = *Routines[Index];
    const auto* Source = FPillowNightProgram::ForScene(Routine.SkyBrightness > 0.0f ? Routine.Scene : EPillowScene::Night);
    return Source ? Source->Art : INDEX_NONE;
}

FText APillowStarsPawn::GetRoutineName(int32 Index) const
{
    if (!Routines[Index]) { return RoutineSlotName(Index); }
    const FPillowRoutine& Routine = *Routines[Index];
    FText Name = RoutineTitle(Index, Routine);
    if (Routine.bBreath) { Name = FText::Format(LOCTEXT("WithBreath", "{0} · 呼吸"), Name); }
    if (Routine.FadeMinutes && !IsTimeHidden())
    {
        Name = FText::Format(LOCTEXT("WithFade", "{0} · {1} 分钟渐暗"), Name, Routine.FadeMinutes);
    }
    return Name;
}

FText APillowStarsPawn::GetRoutineDetail(int32 Index) const
{
    if (!Routines[Index]) { return LOCTEXT("Empty", "保存当前的光效、混音和定时"); }
    const FPillowRoutine& Routine = *Routines[Index];
    TArray<FText> Labels;
    Routine.Mix.AppendLabels(Labels);
    if (Labels.IsEmpty()) { Labels.Add(LOCTEXT("Quiet", "房间原声")); }
    if (!IsTimeHidden())
    {
        Labels.Add(Routine.Minutes ? FText::Format(LOCTEXT("Minutes", "{0} 分钟"), Routine.Minutes) : LOCTEXT("Untimed", "不定时"));
    }
    return FText::Join(FText::FromString(TEXT(" · ")), Labels);
}

FText APillowStarsPawn::GetRoutineFeedback() const
{
    if (ConfirmRoutineIndex != INDEX_NONE)
    {
        return FText::Format(bDeleteRoutine ? LOCTEXT("DeletePrompt", "要删除{0}吗？") : LOCTEXT("ReplacePrompt", "用当前搭配替换{0}吗？"),
            RoutineSlotName(ConfirmRoutineIndex));
    }
    return RoutineFeedback.IsEmpty() ? LOCTEXT("Local", "保存时可加呼吸，播放沿用当前音量") : RoutineFeedback;
}

#undef LOCTEXT_NAMESPACE

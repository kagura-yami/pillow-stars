#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsPanelBenchmark, "PillowPerf.Panel",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsPanelBenchmark::RunTest(const FString& Parameters)
{
    APillowStarsPawn* Pawn = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
        const auto* Controller = Context.World()->GetFirstPlayerController();
        Pawn = Controller ? Cast<APillowStarsPawn>(Controller->GetPawn()) : nullptr;
        if (Pawn) { break; }
    }
    if (!TestNotNull(TEXT("Active session"), Pawn)) { return false; }
    auto* Panel = Pawn->Panel.Get();
    if (!Panel->IsVisible()) { Pawn->TogglePanel(); }
    Panel->SetTickWhenOffscreen(true);
    const auto Paint = [&]
    {
        Panel->RequestRenderUpdate();
        Panel->TickComponent(0.0f, LEVELTICK_All, &Panel->PrimaryComponentTick);
    };
    using Page = EPillowPanelPage;
    using Control = EPillowControl;
    struct FCase { const TCHAR* Name; Page Value; bool bMini = false; };
    const FCase Pages[] = {
        {TEXT("Tonight"), Page::Tonight}, {TEXT("Scene"), Page::Scene}, {TEXT("Audio"), Page::Audio},
        {TEXT("Mixer"), Page::Mixer}, {TEXT("Companion"), Page::Companion}, {TEXT("Timer"), Page::Timer},
        {TEXT("CustomTimer"), Page::CustomTimer}, {TEXT("Settings"), Page::Settings}, {TEXT("Routines"), Page::Routines},
        {TEXT("Preferences"), Page::CompanionPreferences}, {TEXT("Mini"), Page::Tonight, true}
    };
    // Trace through the actual panel transform. Offset the grid away from integer pixel boundaries.
    const FVector Eye = Pawn->View->GetComponentLocation();
    TArray<FVector> Rays;
    for (int32 Y = 2; Y < 558; Y += 9)
    {
        for (int32 X = 4; X < 1080; X += 9)
        {
            const FVector2D Local = PillowPanelLayout::Size * Panel->GetPivot() - FVector2D(X + 0.25, Y + 0.25);
            const FVector Target = Panel->GetComponentTransform().TransformPosition(FVector(0, Local.X, Local.Y));
            Rays.Add((Target - Eye).GetSafeNormal());
        }
    }
    const double Us = FPlatformTime::GetSecondsPerCycle64() * 1.e6;
    FString Csv = TEXT("page,draw_median_us,draw_p95_us,trace_ns,rays,hits,hit_crc,pixel_crc,idle_tick\n");
    for (const FCase& Item : Pages)
    {
        if (Item.Value == Page::CustomTimer)
        {
            Pawn->SetPanelPage(Page::Tonight);
            Pawn->ActivateControl(Control::Timer);
            Pawn->ActivateControl(Control::TimerCustom);
        }
        else { Pawn->SetPanelPage(Item.Value); }
        if (Item.Value == Page::Settings) { Pawn->SettingsSection = Control::SettingsGeneral; }
        Pawn->bMiniPanel = Item.bMini;
        Pawn->HoveredControl = Control::None;
        for (int32 I = 0; I < 4; ++I) { Paint(); }
        auto* Target = Panel->GetRenderTarget();
        if (!TestNotNull(TEXT("Panel render target"), Target)) { return false; }
        TArray<FColor> Pixels;
        if (!TestTrue(TEXT("Panel readback"), Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))) { return false; }
        const uint32 Image = FCrc::MemCrc32(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
        // Keep GPU synchronization and hit validation outside both measured intervals.
        TArray<uint64> Draws;
        Draws.Reserve(60);
        for (int32 I = 0; I < 60; ++I)
        {
            Pawn->HoveredControl = (I & 1) ? Control::None : Control::Close;
            const uint64 Begin = FPlatformTime::Cycles64();
            Paint();
            Draws.Add(FPlatformTime::Cycles64() - Begin);
        }
        Draws.Sort();
        const bool bIdleTick = Panel->IsComponentTickEnabled();
        TestFalse(TEXT("Idle panel tick after drawing"), bIdleTick);
        TArray<Control> Hits;
        Hits.SetNumUninitialized(Rays.Num());
        TArray<uint64> Trials;
        for (int32 Pass = 0; Pass < 9; ++Pass)
        {
            const uint64 Begin = FPlatformTime::Cycles64();
            for (int32 I = 0; I < Rays.Num(); ++I) { Hits[I] = Pawn->TracePanel(Eye, Rays[I]).Control; }
            Trials.Add(FPlatformTime::Cycles64() - Begin);
        }
        Trials.Sort();
        int32 HitCount = 0;
        for (const Control Hit : Hits) { HitCount += Hit != Control::None; }
        TestTrue(TEXT("Grid hits active controls"), HitCount > 0);
        // The flat reference intentionally knows nothing about page or fixed-bound shortcuts.
        const TConstArrayView<FPillowControlBounds> Rects = Item.bMini
            ? TConstArrayView<FPillowControlBounds>(PillowPanelLayout::MiniControls)
            : TConstArrayView<FPillowControlBounds>(PillowPanelLayout::Controls);
        int32 Mismatches = 0;
        for (int32 I = 0; I < Rays.Num(); ++I)
        {
            const auto Hit = Pawn->TracePanel(Eye, Rays[I], false);
            Control Expected = Control::None;
            if (Hit.bOnPanel)
            {
                for (const auto& Rect : Rects)
                {
                    if (Pawn->IsControlVisible(Rect.Control) && Pawn->GetPanelBounds(Rect).Contains(Hit.Pixel))
                    {
                        Expected = Rect.Control;
                        break;
                    }
                }
            }
            Mismatches += Hits[I] != Expected;
        }
        TestEqual(FString::Printf(TEXT("%s matches all reference hits"), Item.Name), Mismatches, 0);
        Csv += FString::Printf(TEXT("%s,%.2f,%.2f,%.2f,%d,%d,%08x,%08x,%d\n"), Item.Name,
            (Draws[29] + Draws[30]) * Us * 0.5, Draws[56] * Us, Trials[4] * Us * 1000.0 / Rays.Num(),
            Rays.Num(), HitCount, FCrc::MemCrc32(Hits.GetData(), Hits.Num() * sizeof(Control)), Image, int32(bIdleTick));
    }
    Pawn->SetPanelPage(Page::Tonight);
    Panel->SetTickWhenOffscreen(false);
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
    IFileManager::Get().MakeDirectory(*Directory, true);
    return TestTrue(TEXT("Saved panel timings"), FFileHelper::SaveStringToFile(Csv,
        *(Directory / TEXT("PanelCPU.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}

#endif

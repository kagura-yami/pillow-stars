#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsCompanion.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

// Opt-in. Measure synchronous simulation and pose publication only. This is
// not a headset frame time: no scene capture, GPU readback or file I/O is timed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionBenchmark, "PillowPerf.Companions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionBenchmark::RunTest(const FString& Parameters)
{
    APillowStarsPawn* Pawn = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
        const auto* Player = Context.World()->GetFirstPlayerController();
        Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
        if (Pawn) { break; }
    }
    if (!TestNotNull(TEXT("Active desktop session"), Pawn)) { return false; }
    Pawn->ClearCompanion();
    Pawn->SelectScene(EPillowScene::Stars);
    Pawn->SetSliderValue(EPillowControl::BrightnessSlider, 0.90f);
    if (Pawn->Panel->IsVisible()) { Pawn->TogglePanel(); }
    Pawn->ApplyCompanionAvatar(EPillowControl::AvatarVictoria);
    const FVector Eye = Pawn->View->GetComponentLocation();
    const FVector Seat = Eye + FVector(241, 42, -69);
    const FVector Top = Seat + FVector(58.5, 0, 0);
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), -FVector::ForwardVector, FVector(68.5, 103, 11)};
    const FPillowStarsBedOccluder Pillow{Top + FVector(0, 75, 4), -FVector::ForwardVector, FVector(40, 22, 4)};
    constexpr int32 Rate = 72, Count = 42 * Rate, Runs = 4;
    struct FSample
    {
        uint64 Logic, Total;
        UPillowStarsCompanionRig::FSampleTime Timers;
        FVector Hem, GuestHem, Foot;
        int32 Run, People, Tick;
        bool bContinuous;
        const TCHAR* Phase;
    };
    TArray<FSample> Samples;
    Samples.Reserve(Count * 4 * Runs);
    const auto Seed = [](UPillowStarsCompanion& Person, int32 Base)
    {
        Person.GestureRandom.Initialize(Base);
        Person.IdleRandom.Initialize(Base + 1);
        Person.ExpressionRandom.Initialize(Base + 2);
        Person.SleepRandom.Initialize(Base + 3);
        Person.MannerRandom.Initialize(Base + 4);
        Person.Breath = FPillowCompanionBreath(Base + 5);
        Person.SetAutonomous(true);
    };
    const bool bPair = Pawn->AvailableAvatars.Contains(EPillowControl::AvatarChocolat);
    double MaxDrift = 0.0;
    int32 PhaseDifferences = 0;
    // Compare adjacent playbacks in both orders to limit clock and background load bias.
    for (int32 Run = 1; Run <= Runs; ++Run)
    {
        for (int32 Pass = 0; Pass < (bPair ? 4 : 2); ++Pass)
        {
            const int32 People = Pass / 2 + 1;
            const bool bContinuous = (Run + Pass) % 2 == 1;
            Pawn->PlaceCompanion(Seat, -FVector::ForwardVector, &Bed, &Bed, &Pillow);
            auto* Main = Pawn->Companion.Get();
            Seed(*Main, 2337);
            if (People > 1)
            {
                Pawn->InviteGuest(EPillowControl::AvatarChocolat);
                if (!TestNotNull(TEXT("Guest placed"), Pawn->Guest.Get())) { return false; }
                Pawn->GuestWalk.RouteRandom.Initialize(42);
                Seed(*Pawn->Guest, 961);
            }
            Pawn->Evening.Reset(67);
            auto* A = Main->MotionRig.Get();
            auto* B = Pawn->Guest ? Pawn->Guest->MotionRig.Get() : nullptr;
            const FName Hem(TEXT("PS_Drape_4_00"));
            const FName Foot(TEXT("J_Bip_L_Foot"));
            if (!TestTrue(TEXT("Cloth-enabled rigs"), A && A->GetBoneIndex(Hem) != INDEX_NONE && A->Drape.IsBound()
                && (People == 1 || (B && B->GetBoneIndex(Hem) != INDEX_NONE && B->Drape.IsBound()))
                && (B ? B : A)->GetBoneIndex(Foot) != INDEX_NONE)) { return false; }
            int32 Walking = 0, Transfer = 0;
            for (int32 Tick = 0; Tick < Count; ++Tick)
            {
                FSample& S = Samples.AddDefaulted_GetRef();
                S.People = People;
                S.Run = Run;
                S.Tick = Tick;
                S.bContinuous = bContinuous;
                if (bContinuous)
                {
                    // Invalidate only reuse. Preserve positions, velocities and collision history.
                    for (auto* Rig : {A, B})
                    {
                        if (!Rig) { continue; }
                        Rig->Drape.QuietSeconds = 0.0;
                        Rig->CachedStand.Reset();
                    }
                }
                A->SampleTime = &S.Timers;
                if (B) { B->SampleTime = &S.Timers; }
                const uint64 Begin = FPlatformTime::Cycles64();
                Pawn->AdvanceCompanionInteraction(1.0f / Rate, Eye, true, FVector::ForwardVector);
                const uint64 LogicEnd = FPlatformTime::Cycles64();
                A->RefreshBoneTransforms();
                if (B) { B->RefreshBoneTransforms(); }
                S.Total = FPlatformTime::Cycles64() - Begin;
                S.Logic = LogicEnd - Begin;
                A->SampleTime = nullptr;
                if (B) { B->SampleTime = nullptr; }
                S.Hem = A->GetBoneLocation(Hem) - Eye;
                S.GuestHem = B ? B->GetBoneLocation(Hem) - Eye : FVector::ZeroVector;
                S.Foot = (B ? B : A)->GetBoneLocation(Foot) - Eye;
                Walking += Pawn->GuestWalk.IsMoving();
                Transfer += Main->IsTransitioningPose();
                S.Phase = Tick < Rate ? TEXT("warmup") : Main->IsTransitioningPose() ? TEXT("transfer")
                    : Pawn->GuestWalk.IsMoving() ? TEXT("moving") : Main->IsLyingDown() ? TEXT("bed") : TEXT("seated");
                if (Pass % 2 == 1)
                {
                    const FSample& Other = Samples[Samples.Num() - 1 - Count];
                    PhaseDifferences += FCString::Strcmp(S.Phase, Other.Phase) != 0;
                    MaxDrift = FMath::Max(MaxDrift, FMath::Max3(FVector::Dist(S.Hem, Other.Hem),
                        FVector::Dist(S.GuestHem, Other.GuestHem), FVector::Dist(S.Foot, Other.Foot)));
                }
            }
            TestTrue(TEXT("Playback includes transfer and guest motion"), Transfer > Rate && (!B || Walking > Rate));
            Pawn->ClearCompanion();
        }
    }
    const double Us = FPlatformTime::GetSecondsPerCycle64() * 1.e6;
    TestEqual(TEXT("Same activity at every tick"), PhaseDifferences, 0);
    AddInfo(FString::Printf(TEXT("Peak sampled hem or foot drift %.6f cm"), MaxDrift));
    TestTrue(TEXT("Reuse keeps sampled motion within half a millimetre"), MaxDrift < 0.05);
    FString Csv = TEXT("run,people,tick,phase,total_us,logic_us,stance_us,body_us,garment_us,shadows_us,hem_x,hem_y,hem_z,guest_x,guest_y,guest_z,foot_x,foot_y,foot_z,mode\n");
    Csv.Reserve(150 * Samples.Num());
    for (const FSample& S : Samples)
    {
        const auto& T = S.Timers;
        Csv += FString::Printf(TEXT("%d,%d,%d,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%s\n"),
            S.Run, S.People, S.Tick, S.Phase, S.Total * Us, S.Logic * Us, T.Stance * Us, T.Body * Us,
            T.Garment * Us, T.Shadows * Us, S.Hem.X, S.Hem.Y, S.Hem.Z, S.GuestHem.X, S.GuestHem.Y,
            S.GuestHem.Z, S.Foot.X, S.Foot.Y, S.Foot.Z, S.bContinuous ? TEXT("continuous") : TEXT("optimized"));
    }
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
    IFileManager::Get().MakeDirectory(*Directory, true);
    return TestTrue(TEXT("Saved CPU samples"), FFileHelper::SaveStringToFile(Csv,
        *(Directory / TEXT("CompanionCPU.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}

#endif

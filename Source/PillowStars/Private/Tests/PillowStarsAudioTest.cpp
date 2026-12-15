#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsAudioTest, "PillowStars.Desktop.AudioLoops",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsAudioTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Game world"), World)) { return false; }
    auto* Pawn = World->SpawnActor<APillowStarsPawn>();
    if (!TestNotNull(TEXT("Isolated audio session"), Pawn)) { return false; }
    Pawn->SetActorTickEnabled(false);
    Pawn->SetActorHiddenInGame(true);
    TestTrue(TEXT("Silent startup leaves both optional loops unloaded"),
        !Pawn->Rain->Sound && !Pawn->Noise->Sound && !Pawn->PendingRainLoad && !Pawn->PendingNoiseLoad);

    Pawn->ToggleRain();
    Pawn->ToggleNoise();
    const auto FirstRain = Pawn->PendingRainLoad;
    const auto FirstNoise = Pawn->PendingNoiseLoad;
    TestTrue(TEXT("Both sound pages reflect pending loops"),
        !Pawn->GetAudioStatus().IsEmpty() && Pawn->GetAudioStatus().EqualTo(Pawn->GetMixerStatus()));
    Pawn->ToggleRecording(EPillowControl::Brook);
    Pawn->ToggleRecording(EPillowControl::Brook);
    TestTrue(TEXT("Nature changes leave both independent loop requests intact"),
        FirstRain && FirstNoise && FirstRain != FirstNoise && FirstRain == Pawn->PendingRainLoad
        && FirstNoise == Pawn->PendingNoiseLoad && !Pawn->PendingRecordingLoad);
    Pawn->ToggleRain();
    TestTrue(TEXT("Switching rain off only cancels rain"),
        FirstRain && FirstRain->WasCanceled() && !Pawn->PendingRainLoad && Pawn->PendingNoiseLoad == FirstNoise);
    Pawn->EndSession();
    TestTrue(TEXT("Goodnight cancels the remaining loop"),
        FirstNoise && FirstNoise->WasCanceled() && !Pawn->PendingNoiseLoad && !Pawn->bNoise && !Pawn->bRain);

    Pawn->ToggleRain();
    const auto Restart = Pawn->PendingRainLoad;
    Pawn->SetMixerLevel(EPillowControl::RainLevel, 0.58f);
    Pawn->SetVolume(0.37f);
    Pawn->SetNightGain(0.43f);
    TestTrue(TEXT("A pending restart accepts gain edits without another load"),
        Restart && Restart != FirstRain && Restart == Pawn->PendingRainLoad);
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Pawn, Deadline = FPlatformTime::Seconds() + 8.0]()
    {
        if (Pawn->PendingRainLoad && FPlatformTime::Seconds() < Deadline) { return false; }
        TestTrue(TEXT("Only the restarted loop becomes resident with the latest gain"),
            Pawn->Rain->Sound && Pawn->Rain->Sound->GetFName() == TEXT("S_Rain")
            && !Pawn->Noise->Sound && !Pawn->HasPendingAudio() && Pawn->GetAudioStatus().IsEmpty() && !Pawn->bRecordingFailed
            && FMath::IsNearlyEqual(Pawn->Rain->VolumeMultiplier, 0.58f * 0.37f * 0.43f));
        Pawn->ToggleRain();
        Pawn->ToggleRain();
        TestTrue(TEXT("Replaying resident rain needs no second stream"),
            Pawn->bRain && Pawn->Rain->Sound && !Pawn->PendingRainLoad);
        Pawn->ToggleNoise();
        const auto InFlight = Pawn->PendingNoiseLoad;
        Pawn->Destroy();
        TestTrue(TEXT("Ending play cancels a pending loop"), InFlight && InFlight->WasCanceled());
        return true;
    }));
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsRoutine.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsRoutineTest, "PillowStars.Desktop.RoutineStorage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsRoutineTest::RunTest(const FString& Parameters)
{
    const FString Directory = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("RoutineTest-"), TEXT(""));
    const FString Path = Directory / TEXT("First");
    const FString SilentPath = Directory / TEXT("Second");
    const FString TimerPath = Directory / TEXT("Third");
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*Path);
        IFileManager::Get().Delete(*SilentPath);
        IFileManager::Get().Delete(*TimerPath);
        IFileManager::Get().DeleteDirectory(*Directory);
    };

    FPillowRoutine Routine;
    TestFalse(TEXT("Empty slots are not playable"), FPillowRoutine::Load(Path).IsSet());
    TestFalse(TEXT("An unset path never writes"), Routine.Save(FString()));
    Routine.Scene = EPillowScene::Night;
    Routine.SkyBrightness = 0.0f;
    Routine.Mix.Levels = {0.0f, 0.0f, 0.0f, 0.0f};
    TestTrue(TEXT("Silence without a timer is valid"), Routine.Save(SilentPath));
    Routine.Minutes = 5;
    TestTrue(TEXT("A timer alone is valid"), Routine.Save(TimerPath));

    Routine.Minutes = 35;
    Routine.SkyBrightness = 0.426f;
    Routine.Mix.Levels = {0.65f, 0.20f, 1.0f, 0.0f};
    Routine.Mix.bRain = true;
    Routine.bBreath = true;
    const EPillowScene Scenes[] = {EPillowScene::Night, EPillowScene::Stars, EPillowScene::Rain,
        EPillowScene::Moon, EPillowScene::Fireflies, EPillowScene::Embers};
    const EPillowControl Tracks[] = {EPillowControl::None, EPillowControl::Ocean, EPillowControl::Brook,
        EPillowControl::Crickets, EPillowControl::ForestWind, EPillowControl::Campfire};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Scenes); ++Index)
    {
        Routine.Scene = Scenes[Index];
        Routine.Mix.Recording = Tracks[Index];
        Routine.Mix.bNoise = Index == 2;
        Routine.bConstellations = Index == 1;
        TestTrue(TEXT("Save and replace an existing slot"), Routine.Save(Path));
        const auto Restored = FPillowRoutine::Load(Path);
        if (!TestTrue(TEXT("Read a saved routine"), Restored.IsSet())) { return false; }
        TestTrue(TEXT("Scene, recording and independent toggles round-trip"), Restored->Scene == Routine.Scene
            && Restored->Mix.Recording == Routine.Mix.Recording && Restored->Mix.bRain
            && Restored->Mix.bNoise == Routine.Mix.bNoise && Restored->bBreath
            && Restored->bConstellations == Routine.bConstellations);
        TestEqual(TEXT("An extended duration survives"), Restored->Minutes, 35);
        TestEqual(TEXT("Legacy routines keep the default fade"), Restored->FadeMinutes, 0);
        TestEqual(TEXT("Sky uses slider precision"), Restored->SkyBrightness, 0.43f, 1.e-6f);
        TestEqual(TEXT("Rain level"), Restored->Mix.Levels.Rain, 0.65f, 1.e-6f);
        TestEqual(TEXT("Even an inactive layer retains its level"), Restored->Mix.Levels.Noise, 0.20f, 1.e-6f);
        TestEqual(TEXT("Nature at maximum"), Restored->Mix.Levels.Nature, 1.0f);
        TestEqual(TEXT("Companion sounds stay muted"), Restored->Mix.Levels.Companion, 0.0f);
    }

    for (const int32 Minutes : {-5, -1, 65536, 65540})
    {
        Routine.Minutes = Minutes;
        TestFalse(TEXT("Invalid durations are not truncated or wrapped"), Routine.Save(Path));
    }
    Routine.Minutes = 35;
    for (const int32 Fade : {-1, 1, 11, 258})
    {
        Routine.FadeMinutes = Fade;
        TestFalse(TEXT("Invalid fades are rejected before narrowing to a byte"), Routine.Save(Path));
    }
    Routine.FadeMinutes = 5;
    for (const int32 Minutes : {0, 4, 5})
    {
        Routine.Minutes = Minutes;
        TestFalse(TEXT("Custom fades require a longer timer"), Routine.Save(Path));
    }
    Routine.FadeMinutes = 0;
    Routine.Minutes = 0;
    Routine.SkyBrightness = 1.1f;
    TestFalse(TEXT("Too much light is rejected"), Routine.Save(Path));
    Routine.SkyBrightness = 1.0f;
    Routine.Mix.Recording = EPillowControl::Stars;
    TestFalse(TEXT("Non-recording controls are rejected"), Routine.Save(Path));
    Routine.Mix.Recording = EPillowControl::Ocean;
    Routine.Scene = static_cast<EPillowScene>(255);
    TestFalse(TEXT("Unknown scenes are rejected"), Routine.Save(Path));
    Routine.Scene = EPillowScene::Stars;
    Routine.Mix.Levels.Companion = std::numeric_limits<float>::quiet_NaN();
    TestFalse(TEXT("Invalid sound levels are rejected"), Routine.Save(Path));
    const auto Previous = FPillowRoutine::Load(Path);
    TestTrue(TEXT("Rejected updates leave the old slot intact"), Previous && Previous->Scene == EPillowScene::Embers
        && Previous->Mix.Recording == EPillowControl::Campfire && Previous->Minutes == 35);

    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Routine v1 has a fixed length"), FFileHelper::LoadFileToArray(Bytes, *Path) && Bytes.Num() == 20))
    {
        return false;
    }
    const TArray<uint8> LegacyPayload = {'P', 'R', 'T', 'N', 1, 5, 5, 9, 35, 0, 43, 65, 20, 100, 0, 0};
    TestTrue(TEXT("Existing five-minute increments keep the v1 payload"),
        FMemory::Memcmp(Bytes.GetData(), LegacyPayload.GetData(), LegacyPayload.Num()) == 0);
    const auto Reject = [&](const TCHAR* Message, const TArray<uint8>& Invalid)
    {
        TestTrue(Message, FFileHelper::SaveArrayToFile(Invalid, *Path) && !FPillowRoutine::Load(Path));
    };
    // Preserve the CRC to exercise field validation independently of the integrity check.
    const auto RejectField = [&](const TCHAR* Message, int32 Offset, uint8 Value)
    {
        TArray<uint8> Invalid = Bytes;
        Invalid[Offset] = Value;
        const uint32 Crc = INTEL_ORDER32(FCrc::MemCrc32(Invalid.GetData(), 16));
        FMemory::Memcpy(Invalid.GetData() + 16, &Crc, sizeof(Crc));
        Reject(Message, Invalid);
    };
    RejectField(TEXT("Reject foreign records"), 0, 0);
    RejectField(TEXT("Reject newer versions"), 4, 3);
    RejectField(TEXT("Reject unknown scenes"), 5, 255);
    RejectField(TEXT("Reject unknown tracks"), 6, 255);
    RejectField(TEXT("Reject invalid flags"), 7, 128);
    RejectField(TEXT("Reject non-five-minute steps in v1"), 8, 31);
    RejectField(TEXT("Reject excessive sky exposure"), 10, 101);
    RejectField(TEXT("Reject excessive sound levels"), 14, 101);
    RejectField(TEXT("Even a valid custom fade is reserved in v1"), 15, 2);
    Bytes[10] ^= 1;
    Reject(TEXT("Detect a flipped bit in a valid percentage"), Bytes);
    Bytes.Pop();
    Reject(TEXT("Ignore partial writes"), Bytes);

    struct FTimerCase
    {
        int32 Minutes;
        int32 Fade;
        uint8 Version;
    };
    const FTimerCase Cases[] = {
        {1, 0, 2}, {3, 2, 2}, {11, 10, 2}, {121, 0, 2}, {125, 0, 1},
        {65535, 10, 2}, {65535, 0, 1}, {0, 0, 1}, {15, 5, 2}
    };
    FPillowRoutine Custom;
    for (const FTimerCase& Item : Cases)
    {
        Custom.Minutes = Item.Minutes;
        Custom.FadeMinutes = Item.Fade;
        if (!TestTrue(TEXT("Timer updates keep the fixed record size"), Custom.Save(Path)
            && FFileHelper::LoadFileToArray(Bytes, *Path) && Bytes.Num() == 20)) { return false; }
        TestEqual(TEXT("Write the earliest compatible version"), Bytes[4], Item.Version);
        TestEqual(TEXT("Store fade in the former reserved byte"), static_cast<int32>(Bytes[15]), Item.Fade);
        const auto Restored = FPillowRoutine::Load(Path);
        TestTrue(TEXT("Restore the exact timer and fade"), Restored
            && Restored->Minutes == Item.Minutes && Restored->FadeMinutes == Item.Fade);
    }

    // The last case is a 15-minute v2 timer with a 5-minute fade.
    RejectField(TEXT("Reject a v2 fade without a timer"), 8, 0);
    RejectField(TEXT("Reject a v2 fade longer than the timer"), 8, 4);
    RejectField(TEXT("Reject a v2 fade equal to the timer"), 8, 5);
    RejectField(TEXT("Reject a one-minute fade"), 15, 1);
    RejectField(TEXT("Reject a fade over ten minutes"), 15, 11);
    Bytes[15] ^= 1;
    Reject(TEXT("Checksum covers changes between valid fades"), Bytes);

    const auto Silent = FPillowRoutine::Load(SilentPath);
    const auto Timer = FPillowRoutine::Load(TimerPath);
    TestTrue(TEXT("Other slots survive damage to one file"), Silent && Timer && Silent->Minutes == 0
        && Silent->Scene == EPillowScene::Night && Silent->SkyBrightness == 0.0f && !Silent->bBreath
        && !Silent->Mix.HasAudibleLayer() && Timer->Minutes == 5 && !Timer->Mix.HasAudibleLayer());
    return true;
}

#endif

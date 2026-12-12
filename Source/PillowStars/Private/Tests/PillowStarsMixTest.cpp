#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsMix.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsMixTest, "PillowStars.Desktop.Mix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsMixTest::RunTest(const FString& Parameters)
{
    const FString Directory = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("MixTest-"), TEXT(""));
    const FString Path = Directory / TEXT("Test.mix");
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*Path);
        IFileManager::Get().DeleteDirectory(*Directory);
    };

    FPillowSavedMix Mix;
    TestFalse(TEXT("A fresh install has no favorite"), FPillowSavedMix::Load(Path).IsSet());
    TestFalse(TEXT("Companion gain alone cannot be saved"), Mix.HasAudibleLayer() || Mix.Save(Path));
    Mix.bRain = true;
    Mix.Levels = {0.004f, 0.75f, 1.0f, 0.41f};
    TestFalse(TEXT("Rounding to silence cannot create a favorite"), Mix.HasAudibleLayer() || Mix.Save(Path));
    Mix.Levels.Rain = 0.326f;
    for (const EPillowControl Track : {EPillowControl::None, EPillowControl::Ocean, EPillowControl::Brook,
        EPillowControl::Crickets, EPillowControl::ForestWind, EPillowControl::Campfire})
    {
        Mix.Recording = Track;
        TestTrue(TEXT("Writing or replacing a favorite succeeds"), Mix.Save(Path));
        const auto Restored = FPillowSavedMix::Load(Path);
        if (!TestTrue(TEXT("Favorite loads"), Restored.IsSet()))
        {
            return false;
        }
        TestTrue(TEXT("Recording and active layers round-trip"), Restored->Recording == Track && Restored->bRain && !Restored->bNoise);
        // Optimized reciprocal multiplication can differ from decimal constants by one float ULP.
        TestEqual(TEXT("Rain rounds to 33%"), Restored->Levels.Rain, 0.33f, 1.e-6f);
        TestEqual(TEXT("Noise stores 75%"), Restored->Levels.Noise, 0.75f, 1.e-6f);
        TestEqual(TEXT("Nature stores 100%"), Restored->Levels.Nature, 1.0f, 1.e-6f);
        TestEqual(TEXT("Companion stores 41%"), Restored->Levels.Companion, 0.41f, 1.e-6f);
    }

    Mix.bRain = false;
    TestTrue(TEXT("A recording alone can be saved"), Mix.Save(Path));
    Mix.Levels.Nature = 0.0f;
    TestFalse(TEXT("A selected but muted recording is silent"), Mix.Save(Path));
    Mix.bNoise = true;
    TestTrue(TEXT("White noise alone can be saved"), Mix.Save(Path));
    Mix.Recording = EPillowControl::Stars;
    TestFalse(TEXT("Non-audio controls are never recordings"), Mix.Save(Path));
    Mix.Recording = EPillowControl::Brook;
    Mix.Levels.Companion = std::numeric_limits<float>::quiet_NaN();
    TestFalse(TEXT("Nonfinite gains are rejected"), Mix.Save(Path));
    Mix.Levels.Companion = 1.0f;
    Mix.Levels.Rain = -0.01f;
    TestFalse(TEXT("Even disabled tracks require valid gains"), Mix.Save(Path));
    Mix.Levels.Rain = 0.0f;
    Mix.Levels.Noise = 1.01f;
    TestFalse(TEXT("Out of range levels are rejected"), Mix.Save(Path));
    const auto Previous = FPillowSavedMix::Load(Path);
    TestTrue(TEXT("Failed saves preserve the prior favorite"), Previous && !Previous->bRain && Previous->bNoise
        && Previous->Recording == EPillowControl::Campfire && Previous->Levels.Nature == 0.0f);

    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("The v1 record has a fixed size"),
        FFileHelper::LoadFileToArray(Bytes, *Path) && Bytes.Num() == 16))
    {
        return false;
    }
    TestTrue(TEXT("Campfire has a stable code independent of panel layout"), Bytes[7] == 5);
    const auto Reject = [&](const TCHAR* Message, TArray<uint8> Invalid)
    {
        TestTrue(Message, FFileHelper::SaveArrayToFile(Invalid, *Path) && !FPillowSavedMix::Load(Path));
    };
    // Recompute the checksum to exercise the field validators independently.
    const auto RejectField = [&](const TCHAR* Message, int32 Offset, uint8 Value)
    {
        TArray<uint8> Invalid = Bytes;
        Invalid[Offset] = Value;
        const uint32 Crc = INTEL_ORDER32(FCrc::MemCrc32(Invalid.GetData(), 12));
        FMemory::Memcpy(Invalid.GetData() + 12, &Crc, sizeof(Crc));
        Reject(Message, MoveTemp(Invalid));
    };
    RejectField(TEXT("Unknown file versions are ignored"), 4, 2);
    RejectField(TEXT("Malformed enable flags are ignored"), 5, 2);
    RejectField(TEXT("Unknown recording IDs are ignored"), 7, 255);
    RejectField(TEXT("A percentage greater than 100 is ignored"), 8, 101);
    RejectField(TEXT("A fully silent file is ignored"), 9, 0);
    Bytes[9] ^= 1;
    Reject(TEXT("Single-bit corruption in an otherwise valid gain is ignored"), Bytes);
    Bytes.Pop();
    Reject(TEXT("A partial write cannot be loaded"), Bytes);
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanionPreferences.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionPreferencesTest, "PillowStars.Desktop.CompanionPreferences",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionPreferencesTest::RunTest(const FString& Parameters)
{
    using FPreset = FPillowCompanionPreferences;
    using EPace = EPillowCompanionPace;
    const FString Directory = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("CompanionPrefTest-"), TEXT(""));
    const FString Path = Directory / TEXT("Preferences.bin");
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*Path);
        IFileManager::Get().DeleteDirectory(*Directory);
    };
    const auto HasDefaults = [&]
    {
        const FPreset Value = FPreset::Load(Path);
        return Value.Pace == EPace::Natural && Value.bRememberAvatar && Value.Avatar == EPillowControl::AvatarVictoria;
    };
    TestTrue(TEXT("New installations use the natural pace and default avatar"), HasDefaults());
    FPreset Choice;
    TestFalse(TEXT("An empty path never writes"), Choice.Save(FString()));
    for (const EPace Pace : {EPace::Natural, EPace::Gradual, EPace::Quiet})
    {
        Choice.Pace = Pace;
        for (const EPillowControl Avatar : PillowPanelLayout::Avatars)
        {
            Choice.Avatar = Avatar;
            TestTrue(TEXT("Save and replace companion preferences"), Choice.Save(Path));
            const FPreset Loaded = FPreset::Load(Path);
            TestTrue(TEXT("The pace and avatar round-trip together"),
                Loaded.Pace == Pace && Loaded.bRememberAvatar && Loaded.Avatar == Avatar);
        }
    }

    Choice.bRememberAvatar = false;
    TArray<uint8> Disabled;
    TestTrue(TEXT("Opting out replaces the saved choice"),
        Choice.Save(Path) && FFileHelper::LoadFileToArray(Disabled, *Path));
    const FPreset Forgotten = FPreset::Load(Path);
    TestTrue(TEXT("Opting out keeps the pace but forgets the avatar"),
        !Forgotten.bRememberAvatar && Forgotten.Avatar == EPillowControl::AvatarVictoria && Forgotten.Pace == EPace::Quiet);
    Choice.Avatar = EPillowControl::AvatarLime;
    TArray<uint8> Bytes;
    TestTrue(TEXT("Changing avatars after opt-out leaves no record of which one was chosen"),
        Choice.Save(Path) && FFileHelper::LoadFileToArray(Bytes, *Path) && Bytes == Disabled);

    Choice.bRememberAvatar = true;
    Choice.Pace = EPace::Gradual;
    if (!TestTrue(TEXT("Opting back in records the current avatar and pace using stable identifiers"),
        Choice.Save(Path) && FFileHelper::LoadFileToArray(Bytes, *Path) && Bytes.Num() == 12 && Bytes[5] == 1 && Bytes[6] == 3))
    {
        return false;
    }
    Choice.Avatar = EPillowControl::None;
    TestFalse(TEXT("No avatar is not a valid remembered choice"), Choice.Save(Path));
    Choice.Avatar = EPillowControl::PageCompanion;
    TestFalse(TEXT("A menu command is not an avatar"), Choice.Save(Path));
    Choice.Avatar = EPillowControl::AvatarVictoria;
    Choice.Pace = static_cast<EPace>(255);
    TestFalse(TEXT("Unknown paces cannot overwrite a valid file"), Choice.Save(Path));
    const FPreset Previous = FPreset::Load(Path);
    TestTrue(TEXT("Rejected writes preserve the last valid preferences"),
        Previous.bRememberAvatar && Previous.Pace == EPace::Gradual && Previous.Avatar == EPillowControl::AvatarLime);

    const auto Reject = [&](const TCHAR* Message, const TArray<uint8>& Invalid)
    {
        TestTrue(Message, FFileHelper::SaveArrayToFile(Invalid, *Path) && HasDefaults());
    };
    const auto RejectField = [&](const TCHAR* Message, int32 Offset, uint8 Value)
    {
        TArray<uint8> Invalid = Bytes;
        Invalid[Offset] = Value;
        const uint32 Crc = INTEL_ORDER32(FCrc::MemCrc32(Invalid.GetData(), 8));
        FMemory::Memcpy(Invalid.GetData() + 8, &Crc, sizeof(Crc));
        Reject(Message, Invalid);
    };
    RejectField(TEXT("Ignore foreign records"), 0, 0);
    RejectField(TEXT("Ignore unsupported versions"), 4, 2);
    RejectField(TEXT("Ignore unknown pace IDs"), 5, 255);
    RejectField(TEXT("Ignore unknown avatar IDs"), 6, 255);
    RejectField(TEXT("Ignore unsupported flags"), 7, 1);
    Bytes[5] ^= 1;
    Reject(TEXT("Detect a corrupted but in-range pace"), Bytes);
    Bytes.Pop();
    Reject(TEXT("Ignore incomplete writes"), Bytes);
    return true;
}

#endif

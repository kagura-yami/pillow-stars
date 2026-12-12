#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsVersion.h"

#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "PillowStarsOS6Reality.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsVersionTest, "PillowStars.Desktop.Version",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsVersionTest::RunTest(const FString& Parameters)
{
    const FString Number = PillowStarsVersion::Number();
    FString DisplayName;
    TestTrue(TEXT("The Android display version is configured"),
        GConfig && GConfig->GetString(TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"),
            TEXT("VersionDisplayName"), DisplayName, GEngineIni));
    // Android may append -spacepro and/or -personal to the common project version.
    TestTrue(TEXT("The About version matches the APK release number"),
        !Number.IsEmpty() && (DisplayName == Number || DisplayName.StartsWith(Number + TEXT("-"))));
    const FString Package = PillowStarsVersion::PackageHint();
#if PLATFORM_ANDROID
    const bool bOS6 = PillowStarsOS6Reality::IsEnabled();
    TestTrue(TEXT("The package hint points to the installed variant only"),
        Package.Contains(TEXT("OS6")) == bOS6 && Package.Contains(TEXT("PICO4Pro")) != bOS6);
#else
    TestTrue(TEXT("The desktop preview identifies both Android download options"),
        PillowStarsVersion::PlatformName().Contains(TEXT("Windows"))
        && Package.Contains(TEXT("PICO4Pro")) && Package.Contains(TEXT("OS6")));
#endif
    TestEqual(TEXT("The update action links to the project's latest release"),
        FString(PillowStarsVersion::ReleaseUrl()), FString(TEXT("https://github.com/kagura-yami/pillow-stars/releases/latest")));
    return true;
}

#endif

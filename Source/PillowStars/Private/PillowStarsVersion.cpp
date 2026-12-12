#include "PillowStarsVersion.h"

#include "Misc/ConfigCacheIni.h"
#include "PillowStarsOS6Reality.h"

namespace PillowStarsVersion
{
FString Number()
{
    // BuildAndroid.ps1 uses this same field for both APKs, before adding variant suffixes.
    FString Version;
    if (GConfig && GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),
        TEXT("ProjectVersion"), Version, GGameIni) && !Version.IsEmpty())
    {
        return Version;
    }
    return TEXT("未知");
}

FString PlatformName()
{
#if PLATFORM_ANDROID
    // The package variant, not the device's OS version, determines the upgrade path.
    return PillowStarsOS6Reality::IsEnabled() ? TEXT("OS 6") : TEXT("PICO 4 Pro");
#else
    return TEXT("Windows 预览");
#endif
}

FString PackageHint()
{
#if PLATFORM_ANDROID
    return PillowStarsOS6Reality::IsEnabled() ? TEXT("下载 OS6 版 · ARM64") : TEXT("下载 PICO4Pro 版 · ARM64");
#else
    return TEXT("按设备选择 PICO4Pro 或 OS6 版");
#endif
}

const TCHAR* ReleaseUrl()
{
    return TEXT("https://github.com/kagura-yami/pillow-stars/releases/latest");
}
}

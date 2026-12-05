#include "Modules/ModuleManager.h"

#if PLATFORM_ANDROID
#include "IOpenXRExtensionPlugin.h"
#include "PillowStarsOS6Reality.h"

namespace
{
class FPillowStarsSceneExtension final : public IOpenXRExtensionPlugin
{
public:
    FString GetDisplayName() override
    {
        return TEXT("Pillow Stars room scanning");
    }

    bool GetRequiredExtensions(TArray<const ANSICHAR*>& OutExtensions) override
    {
        // UE skips this extension plugin as a group when any dependency is unavailable.
        OutExtensions.Add("XR_EXT_future");
        OutExtensions.Add("XR_PICO_spatial_sensing");
        OutExtensions.Add("XR_PICO_scene_capture");
        return true;
    }
};
}
#endif

class FPillowStarsModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
#if PLATFORM_ANDROID
        if (PillowStarsOS6Reality::IsEnabled())
        {
            SceneExtension.RegisterOpenXRExtensionModularFeature();
            bRegistered = true;
        }
#endif
    }

    void ShutdownModule() override
    {
#if PLATFORM_ANDROID
        if (bRegistered)
        {
            SceneExtension.UnregisterOpenXRExtensionModularFeature();
        }
#endif
    }

private:
#if PLATFORM_ANDROID
    FPillowStarsSceneExtension SceneExtension;
    bool bRegistered = false;
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPillowStarsModule, PillowStars, "PillowStars");

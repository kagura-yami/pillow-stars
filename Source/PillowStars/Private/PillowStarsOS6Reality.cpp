#include "PillowStarsOS6Reality.h"

#include "Misc/ConfigCacheIni.h"

#if PLATFORM_ANDROID
#include "Android/AndroidPlatformMisc.h"
#include "IOpenXRHMD.h"
#include "OpenXRCore.h"

DEFINE_LOG_CATEGORY_STATIC(LogPillowOS6, Log, All);
#endif

bool PillowStarsOS6Reality::IsEnabled()
{
    bool bEnabled = false;
    return GConfig && GConfig->GetBool(TEXT("PillowStars.OS6"), TEXT("Enabled"), bEnabled, GGameIni)
        && bEnabled;
}

#if PLATFORM_ANDROID
void PillowStarsOS6Reality::LogRuntimeCapabilities(IOpenXRHMD& Hmd)
{
    static XrInstance LastLogged = XR_NULL_HANDLE;
    const XrInstance Instance = Hmd.GetInstance();
    const XrSystemId System = Hmd.GetSystem();
    if (!IsEnabled() || Instance == XR_NULL_HANDLE || System == XR_NULL_SYSTEM_ID || Instance == LastLogged)
    {
        return;
    }
    LastLogged = Instance;

    XrInstanceProperties Runtime{XR_TYPE_INSTANCE_PROPERTIES};
    const XrResult RuntimeResult = OpenXRDynamicAPI::xrGetInstanceProperties(Instance, &Runtime);
    XrSystemHandTrackingPropertiesEXT Hands{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
    XrSystemProperties Device{XR_TYPE_SYSTEM_PROPERTIES};
    const bool bCanQueryHands = Hmd.IsExtensionEnabled(TEXT("XR_EXT_hand_tracking"));
    if (bCanQueryHands)
    {
        Device.next = &Hands;
    }
    const XrResult DeviceResult = OpenXRDynamicAPI::xrGetSystemProperties(Instance, System, &Device);
    UE_LOG(LogPillowOS6, Display, TEXT("PICO OS 6 profile: Android %s (API %d), device %s, OpenXR runtime %s %u.%u.%u, system %s"),
        *FAndroidMisc::GetAndroidVersion(), FAndroidMisc::GetAndroidBuildVersion(), *FAndroidMisc::GetDeviceModel(),
        XR_SUCCEEDED(RuntimeResult) ? ANSI_TO_TCHAR(Runtime.runtimeName) : TEXT("unavailable"),
        static_cast<uint32>(XR_VERSION_MAJOR(Runtime.runtimeVersion)),
        static_cast<uint32>(XR_VERSION_MINOR(Runtime.runtimeVersion)),
        static_cast<uint32>(XR_VERSION_PATCH(Runtime.runtimeVersion)),
        XR_SUCCEEDED(DeviceResult) ? ANSI_TO_TCHAR(Device.systemName) : TEXT("unavailable"));
    if (XR_SUCCEEDED(DeviceResult))
    {
        UE_LOG(LogPillowOS6, Display, TEXT("PICO OS 6 tracking: position=%d orientation=%d hands=%s"),
            static_cast<int32>(Device.trackingProperties.positionTracking),
            static_cast<int32>(Device.trackingProperties.orientationTracking),
            bCanQueryHands ? (Hands.supportsHandTracking ? TEXT("supported") : TEXT("unsupported")) : TEXT("not enabled"));
    }

    uint32 ModeCount = 0;
    XrEnvironmentBlendMode Modes[3]{};
    const XrResult ModeResult = OpenXRDynamicAPI::xrEnumerateEnvironmentBlendModes(
        Instance, System, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, UE_ARRAY_COUNT(Modes), &ModeCount, Modes);
    if (XR_SUCCEEDED(ModeResult))
    {
        UE_LOG(LogPillowOS6, Display, TEXT("PICO OS 6 stereo blend: alpha=%d opaque=%d"),
            MakeArrayView(Modes, ModeCount).Contains(XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND),
            MakeArrayView(Modes, ModeCount).Contains(XR_ENVIRONMENT_BLEND_MODE_OPAQUE));
    }

    uint32 ExtensionCount = 0;
    XrResult ExtensionResult = OpenXRDynamicAPI::xrEnumerateInstanceExtensionProperties(nullptr, 0, &ExtensionCount, nullptr);
    TArray<XrExtensionProperties> Extensions;
    if (XR_SUCCEEDED(ExtensionResult) && ExtensionCount > 0)
    {
        Extensions.Init(XrExtensionProperties{XR_TYPE_EXTENSION_PROPERTIES}, ExtensionCount);
        ExtensionResult = OpenXRDynamicAPI::xrEnumerateInstanceExtensionProperties(
            nullptr, ExtensionCount, &ExtensionCount, Extensions.GetData());
    }
    if (XR_FAILED(ExtensionResult))
    {
        UE_LOG(LogPillowOS6, Warning, TEXT("PICO OS 6 extension enumeration failed: %d"), static_cast<int32>(ExtensionResult));
    }

    const TCHAR* const RequestedCapabilities[] = {
        TEXT("XR_KHR_vulkan_enable"), TEXT("XR_KHR_vulkan_enable2"),
        TEXT("XR_EXT_hand_tracking"), TEXT("XR_EXT_hand_interaction"),
        TEXT("XR_FB_passthrough"), TEXT("XR_EXT_composition_layer_inverted_alpha"),
        TEXT("XR_EXT_future"), TEXT("XR_PICO_spatial_sensing"), TEXT("XR_PICO_scene_capture"),
        TEXT("XR_PICO_spatial_plane"), TEXT("XR_PICO_spatial_mesh"), TEXT("XR_PICO_spatial_anchor"),
        TEXT("XR_EXT_plane_detection"), TEXT("XR_EXT_spatial_entity"), TEXT("XR_EXT_spatial_plane_tracking"),
        TEXT("XR_BD_spatial_scene"), TEXT("XR_BD_semi_auto_room_capture"),
    };
    for (const TCHAR* Name : RequestedCapabilities)
    {
        const bool bAdvertised = XR_SUCCEEDED(ExtensionResult) && Extensions.ContainsByPredicate([Name](const XrExtensionProperties& Extension)
        {
            return FCString::Strcmp(ANSI_TO_TCHAR(Extension.extensionName), Name) == 0;
        });
        UE_LOG(LogPillowOS6, Display, TEXT("PICO OS 6 extension %s advertised=%s instanceEnabled=%d"), Name,
            XR_FAILED(ExtensionResult) ? TEXT("unknown") : (bAdvertised ? TEXT("yes") : TEXT("no")),
            Hmd.IsExtensionEnabled(Name));
    }
}
#endif

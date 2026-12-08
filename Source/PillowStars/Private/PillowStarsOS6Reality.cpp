#include "PillowStarsOS6Reality.h"

#include "PillowStarsBedOcclusion.h"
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

FPillowStarsBedOccluder PillowStarsOS6Reality::SimulatorBedPlatform(double WorldToMeters, const FTransform& LocalToWorld)
{
    // Measured from the stock bedroom views in OpenXR LOCAL, converted to UE axes.
    // The walking footprint includes the lip of the wooden deck below the narrower duvet.
    return {LocalToWorld.TransformPosition(FVector(2.945, -0.320, -1.1775) * WorldToMeters),
        LocalToWorld.TransformVectorNoScale(FVector::RightVector).GetSafeNormal2D(),
        FVector(1.380, 1.345, 0.1075) * WorldToMeters};
}

FPillowStarsBedOccluder PillowStarsOS6Reality::SimulatorBedPillow(double WorldToMeters, const FTransform& LocalToWorld)
{
    // The stock pillows' sloped face rises from roughly (3.65, -0.83) to (3.96, -0.53)
    // along the bed length in UE's conversion of OpenXR LOCAL. Keep the box inside the rounded lip.
    const FVector Along = FVector(0.31, 0.0, 0.30).GetSafeNormal();
    const FVector Up = Along.Cross(FVector::RightVector);
    const FVector Surface(3.805, 0.08, -0.680);
    return {LocalToWorld.TransformPosition((Surface - Up * 0.058) * WorldToMeters),
        LocalToWorld.TransformVectorNoScale(Along), FVector(0.207, 0.630, 0.058) * WorldToMeters,
        LocalToWorld.TransformVectorNoScale(Up)};
}

#if PLATFORM_ANDROID
bool PillowStarsOS6Reality::TryGetSimulatorLocalToWorld(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FTransform& OutLocalToWorld)
{
    if (!PillowStarsOS6Reality::IsEnabled() || FAndroidMisc::GetDeviceModel() != TEXT("swan_x86_64") || !Hmd.IsRunning()
        || !FMath::IsFinite(WorldToMeters) || WorldToMeters <= 0.0f || !TrackingToWorld.IsValid())
    {
        return false;
    }

    const XrTime Time = Hmd.GetDisplayTime();
    const XrSession Session = Hmd.GetSession();
    const XrSpace Tracking = Hmd.GetTrackingSpace();
    if (Time <= 0 || Session == XR_NULL_HANDLE || Tracking == XR_NULL_HANDLE)
    {
        return false;
    }

    // The fixture is measured in the emulator's OpenXR LOCAL coordinates. UE can track in a different space.
    XrReferenceSpaceCreateInfo LocalInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    LocalInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    LocalInfo.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace Local = XR_NULL_HANDLE;
    if (XR_FAILED(OpenXRDynamicAPI::xrCreateReferenceSpace(Session, &LocalInfo, &Local)))
    {
        return false;
    }
    XrSpaceLocation Location{XR_TYPE_SPACE_LOCATION};
    const XrResult Result = OpenXRDynamicAPI::xrLocateSpace(Local, Tracking, Time, &Location);
    OpenXRDynamicAPI::xrDestroySpace(Local);
    constexpr XrSpaceLocationFlags ValidPose = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if (XR_FAILED(Result) || (Location.locationFlags & ValidPose) != ValidPose)
    {
        return false;
    }

    const FTransform LocalToTracking(ToFQuat(Location.pose.orientation), ToFVector(Location.pose.position, WorldToMeters));
    OutLocalToWorld = LocalToTracking * TrackingToWorld;
    return OutLocalToWorld.IsValid();
}

bool PillowStarsOS6Reality::TryGetSimulatorBedSeat(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed, FPillowStarsBedOccluder* OutMattress,
    FPillowStarsBedOccluder* OutPillow)
{
    if (OutBed)
    {
        *OutBed = {};
    }
    if (OutMattress)
    {
        *OutMattress = {};
    }
    if (OutPillow)
    {
        *OutPillow = {};
    }
    FVector SeatMeters;
    FVector Facing;
    FTransform LocalToWorld;
    const TCHAR* Section = TEXT("PillowStars.OS6SimulatorBedroom");
    if (!GConfig || !GConfig->GetVector(Section, TEXT("SeatInLocalMeters"), SeatMeters, GEngineIni)
        || !GConfig->GetVector(Section, TEXT("FacingInLocal"), Facing, GEngineIni)
        || SeatMeters.ContainsNaN() || Facing.ContainsNaN() || Facing.IsNearlyZero()
        || !TryGetSimulatorLocalToWorld(Hmd, TrackingToWorld, WorldToMeters, LocalToWorld))
    {
        return false;
    }

    const auto ToWorldPosition = [&](const FVector& Meters)
    {
        const FVector InUE(-Meters.Z, Meters.X, Meters.Y);
        return LocalToWorld.TransformPosition(InUE * WorldToMeters);
    };
    const auto ToWorldDirection = [&](const FVector& LocalDirection)
    {
        const FVector InUE(-LocalDirection.Z, LocalDirection.X, LocalDirection.Y);
        return LocalToWorld.TransformVectorNoScale(InUE);
    };
    OutSeat = ToWorldPosition(SeatMeters);
    OutFacing = ToWorldDirection(Facing);

    FVector CenterMeters;
    FVector Outward;
    FVector HalfExtentsMeters;
    if (OutBed && GConfig->GetVector(Section, TEXT("OccluderCenterInLocalMeters"), CenterMeters, GEngineIni)
        && GConfig->GetVector(Section, TEXT("OccluderOutwardInLocal"), Outward, GEngineIni)
        && GConfig->GetVector(Section, TEXT("OccluderHalfExtentsMeters"), HalfExtentsMeters, GEngineIni))
    {
        OutBed->Center = ToWorldPosition(CenterMeters);
        OutBed->Outward = ToWorldDirection(Outward).GetSafeNormal2D();
        OutBed->HalfExtents = HalfExtentsMeters * WorldToMeters;
    }
    if (OutMattress && GConfig->GetVector(Section, TEXT("MattressCenterInLocalMeters"), CenterMeters, GEngineIni)
        && GConfig->GetVector(Section, TEXT("MattressHalfExtentsMeters"), HalfExtentsMeters, GEngineIni))
    {
        OutMattress->Center = ToWorldPosition(CenterMeters);
        OutMattress->Outward = OutFacing.GetSafeNormal2D();
        OutMattress->HalfExtents = HalfExtentsMeters * WorldToMeters;
    }
    if (OutPillow)
    {
        *OutPillow = SimulatorBedPillow(WorldToMeters, LocalToWorld);
    }
    return !OutSeat.ContainsNaN() && !OutFacing.ContainsNaN();
}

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

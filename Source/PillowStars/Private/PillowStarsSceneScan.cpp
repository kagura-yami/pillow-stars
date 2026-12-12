#include "PillowStarsSceneScan.h"

#if PLATFORM_ANDROID
// Use the PICO SDK's definitions for its vendor extensions. The engine's OpenXR header
// does not contain the PICO scene-sensing ABI.
#include <openxr/openxr.h>
#include "AndroidPermissionCallbackProxy.h"
#include "AndroidPermissionFunctionLibrary.h"
#include "Engine/Engine.h"
#include "IOpenXRHMD.h"
#include "IXRTrackingSystem.h"
#include "OpenXRCore.h"
#if !UE_BUILD_SHIPPING
#include <android/log.h>
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPillowSceneScan, Log, All);

namespace
{
const FString SpatialPermission(TEXT("com.picovr.permission.SPATIAL_DATA"));
constexpr double OperationTimeoutSeconds = 15.0;
constexpr double CaptureTimeoutSeconds = 300.0;
constexpr double PollIntervalSeconds = 0.08;
constexpr uint32 MaxRoomEntities = 256;
XrSemanticLabelPICO RoomLabels[] = {XR_SEMANTIC_LABEL_BED_PICO, XR_SEMANTIC_LABEL_DOOR_PICO,
    XR_SEMANTIC_LABEL_TABLE_PICO, XR_SEMANTIC_LABEL_SOFA_PICO, XR_SEMANTIC_LABEL_CHAIR_PICO,
    XR_SEMANTIC_LABEL_CABINET_PICO, XR_SEMANTIC_LABEL_COLUMN_PICO};

IOpenXRHMD* GetOpenXR()
{
    return GEngine && GEngine->XRSystem.IsValid() ? GEngine->XRSystem->GetIOpenXRHMD() : nullptr;
}

template <typename FunctionType>
bool LoadFunction(XrInstance Instance, const ANSICHAR* Name, FunctionType& Function)
{
    PFN_xrVoidFunction Address = nullptr;
    const XrResult Result = OpenXRDynamicAPI::xrGetInstanceProcAddr(Instance, Name, &Address);
    Function = XR_SUCCEEDED(Result) ? reinterpret_cast<FunctionType>(Address) : nullptr;
    return Function != nullptr;
}

bool HasTrackedHead(IOpenXRHMD& Hmd)
{
    return Hmd.GetSession() && Hmd.IsRunning() && Hmd.IsFocused() && Hmd.GetDisplayTime() > 0
        && Hmd.GetTrackingSpace() && Hmd.GetIsTracked(IXRTrackingSystem::HMDDeviceId);
}

struct FSceneReference
{
    FTransform TrackingToWorld = FTransform::Identity;
    XrSpace Space = XR_NULL_HANDLE;
    float WorldToMeters = 0.0f;

    explicit FSceneReference(IOpenXRHMD& Hmd)
        : TrackingToWorld(GEngine->XRSystem->GetTrackingToWorldTransform())
        , Space(Hmd.GetTrackingSpace())
        , WorldToMeters(GEngine->XRSystem->GetWorldToMetersScale())
    {
    }

    bool IsValid() const
    {
        return Space && FMath::IsFinite(WorldToMeters) && WorldToMeters > 0.0f
            && !TrackingToWorld.ContainsNaN()
            && TrackingToWorld.GetScale3D().Equals(FVector::OneVector);
    }

    bool Matches(const FSceneReference& Other) const
    {
        return Space == Other.Space && FMath::IsNearlyEqual(WorldToMeters, Other.WorldToMeters)
            && TrackingToWorld.GetTranslation().Equals(Other.TrackingToWorld.GetTranslation(), 0.25)
            && TrackingToWorld.GetRotation().Equals(Other.TrackingToWorld.GetRotation(), 0.001)
            && TrackingToWorld.GetScale3D().Equals(Other.TrackingToWorld.GetScale3D());
    }
};
}

struct UPillowStarsSceneScan::FRuntime
{
    enum class EPhase : uint8
    {
        Idle,
        Permission,
        AwaitFocus,
        Starting,
        Query,
        Capture
    };

    EPhase Phase = EPhase::Idle;
    XrInstance Instance = XR_NULL_HANDLE;
    XrSystemId System = XR_NULL_SYSTEM_ID;
    XrSession Session = XR_NULL_HANDLE;
    XrSenseDataProviderPICO Provider = XR_NULL_HANDLE;
    XrFutureEXT Future{};
    double Deadline = 0.0;
    double NextPoll = 0.0;
    bool bLaunchCapture = false;
    bool bUserCapture = false;
    bool bRecheckPermission = false;
    bool bProviderRunning = false;
    TOptional<FSceneReference> QueryReference;
    TOptional<FSceneReference> PublishedReference;
    TWeakObjectPtr<UAndroidPermissionCallbackProxy> PermissionProxy;
    FDelegateHandle PermissionHandle;

    PFN_xrCreateSenseDataProviderPICO CreateProvider = nullptr;
    PFN_xrStartSenseDataProviderAsyncPICO StartProvider = nullptr;
    PFN_xrStartSenseDataProviderCompletePICO CompleteProvider = nullptr;
    PFN_xrStopSenseDataProviderPICO StopProvider = nullptr;
    PFN_xrDestroySenseDataProviderPICO DestroyProvider = nullptr;
    PFN_xrStartSceneCaptureAsyncPICO StartCapture = nullptr;
    PFN_xrStartSceneCaptureCompletePICO CompleteCapture = nullptr;
    PFN_xrQuerySenseDataAsyncPICO Query = nullptr;
    PFN_xrQuerySenseDataCompletePICO CompleteQuery = nullptr;
    PFN_xrGetQueriedSenseDataPICO GetEntities = nullptr;
    PFN_xrGetSpatialEntityComponentDataPICO GetComponentData = nullptr;
    PFN_xrDestroySenseDataSnapshotPICO DestroySnapshot = nullptr;
    PFN_xrPollFutureEXT Poll = nullptr;
    PFN_xrCancelFutureEXT Cancel = nullptr;

    void SetPhase(EPhase NewPhase, double Now, double Timeout = OperationTimeoutSeconds)
    {
        Phase = NewPhase;
        Deadline = Now + Timeout;
        NextPoll = Now;
    }

    bool Load(IOpenXRHMD& Hmd)
    {
        const bool bCapture = Hmd.IsExtensionEnabled(TEXT("XR_PICO_scene_capture"));
        const bool bSensing = Hmd.IsExtensionEnabled(TEXT("XR_PICO_spatial_sensing"));
        const bool bFuture = Hmd.IsExtensionEnabled(TEXT("XR_EXT_future"));
#if !UE_BUILD_SHIPPING
        __android_log_print(ANDROID_LOG_INFO, "PillowStarsScene", "OpenXR enabled: capture=%d sensing=%d future=%d.",
            bCapture, bSensing, bFuture);
#endif
        if (!bCapture || !bSensing || !bFuture)
        {
            UE_LOG(LogPillowSceneScan, Display, TEXT("OpenXR room capture unavailable: the PICO scene, sensing and future extensions are not enabled together."));
#if !UE_BUILD_SHIPPING
            uint32 Count = 0;
            if (OpenXRDynamicAPI::xrEnumerateInstanceExtensionProperties(nullptr, 0, &Count, nullptr) == XR_SUCCESS
                && Count > 0 && Count <= 1024)
            {
                TArray<XrExtensionProperties> Extensions;
                Extensions.Init(XrExtensionProperties{XR_TYPE_EXTENSION_PROPERTIES}, Count);
                if (OpenXRDynamicAPI::xrEnumerateInstanceExtensionProperties(nullptr, Count, &Count, Extensions.GetData()) == XR_SUCCESS)
                {
                    const auto Advertises = [&Extensions](const ANSICHAR* Name)
                    {
                        return Extensions.ContainsByPredicate([Name](const XrExtensionProperties& Extension)
                        {
                            return FCStringAnsi::Strcmp(Extension.extensionName, Name) == 0;
                        });
                    };
                    __android_log_print(ANDROID_LOG_INFO, "PillowStarsScene", "OpenXR advertised: capture=%d sensing=%d future=%d.",
                        Advertises("XR_PICO_scene_capture"), Advertises("XR_PICO_spatial_sensing"), Advertises("XR_EXT_future"));
                    if (Advertises("XR_BD_semi_auto_room_capture") && !Advertises("XR_BD_spatial_sensing"))
                    {
                        UE_LOG(LogPillowSceneScan, Display, TEXT("The device advertises legacy PICO room capture; this OpenXR provider cannot read legacy scene anchors."));
                    }
                }
            }
#endif
            return false;
        }

        XrSystemSceneCapturePropertiesPICO Scene{XR_TYPE_SYSTEM_SCENE_CAPTURE_PROPERTIES_PICO};
        XrSystemSpatialSensingPropertiesPICO Sensing{XR_TYPE_SYSTEM_SPATIAL_SENSING_PROPERTIES_PICO, &Scene};
        XrSystemProperties Properties{XR_TYPE_SYSTEM_PROPERTIES, &Sensing};
        const XrResult Result = OpenXRDynamicAPI::xrGetSystemProperties(Instance, System, &Properties);
#if !UE_BUILD_SHIPPING
        __android_log_print(ANDROID_LOG_INFO, "PillowStarsScene", "System capability: capture=%u sensing=%u result=%d.",
            Scene.supportsSceneCapture, Sensing.supportsSpatialSensing, static_cast<int32>(Result));
#endif
        UE_LOG(LogPillowSceneScan, Display, TEXT("OpenXR room capture capabilities: sensing=%u capture=%u result=%d."),
            Sensing.supportsSpatialSensing, Scene.supportsSceneCapture, static_cast<int32>(Result));
        if (XR_FAILED(Result) || !Scene.supportsSceneCapture || !Sensing.supportsSpatialSensing)
        {
            return false;
        }

        const bool bLoaded = LoadFunction(Instance, "xrCreateSenseDataProviderPICO", CreateProvider)
            && LoadFunction(Instance, "xrStartSenseDataProviderAsyncPICO", StartProvider)
            && LoadFunction(Instance, "xrStartSenseDataProviderCompletePICO", CompleteProvider)
            && LoadFunction(Instance, "xrStopSenseDataProviderPICO", StopProvider)
            && LoadFunction(Instance, "xrDestroySenseDataProviderPICO", DestroyProvider)
            && LoadFunction(Instance, "xrStartSceneCaptureAsyncPICO", StartCapture)
            && LoadFunction(Instance, "xrStartSceneCaptureCompletePICO", CompleteCapture)
            && LoadFunction(Instance, "xrQuerySenseDataAsyncPICO", Query)
            && LoadFunction(Instance, "xrQuerySenseDataCompletePICO", CompleteQuery)
            && LoadFunction(Instance, "xrGetQueriedSenseDataPICO", GetEntities)
            && LoadFunction(Instance, "xrGetSpatialEntityComponentDataPICO", GetComponentData)
            && LoadFunction(Instance, "xrDestroySenseDataSnapshotPICO", DestroySnapshot)
            && LoadFunction(Instance, "xrPollFutureEXT", Poll)
            && LoadFunction(Instance, "xrCancelFutureEXT", Cancel);
        if (!bLoaded)
        {
            UE_LOG(LogPillowSceneScan, Warning, TEXT("OpenXR room capture unavailable: required function missing."));
        }
        return bLoaded;
    }

    void RemovePermissionCallback()
    {
        if (UAndroidPermissionCallbackProxy* Proxy = PermissionProxy.Get(); Proxy && PermissionHandle.IsValid())
        {
            Proxy->OnPermissionsGrantedDelegate.Remove(PermissionHandle);
        }
        PermissionProxy.Reset();
        PermissionHandle.Reset();
    }

    void ReleaseProvider(bool bSessionStillValid)
    {
        if (bSessionStillValid && Future)
        {
            XrFutureCancelInfoEXT Info{XR_TYPE_FUTURE_CANCEL_INFO_EXT, nullptr, Future};
            Cancel(Instance, &Info);
        }
        if (bSessionStillValid && Provider)
        {
            if (bProviderRunning)
            {
                StopProvider(Provider);
            }
            DestroyProvider(Provider);
        }
        Provider = XR_NULL_HANDLE;
        Future = {};
        bProviderRunning = false;
        QueryReference.Reset();
    }

    XrResult BeginProvider()
    {
        XrSenseDataProviderCreateInfoSceneCapturePICO Info{XR_TYPE_SENSE_DATA_PROVIDER_CREATE_INFO_SCENE_CAPTURE_PICO};
        XrResult Result = CreateProvider(Session, reinterpret_cast<XrSenseDataProviderCreateInfoBaseHeaderPICO*>(&Info), &Provider);
        if (Result == XR_SUCCESS)
        {
            XrSenseDataProviderStartInfoPICO Start{XR_TYPE_SENSE_DATA_PROVIDER_START_INFO_PICO, nullptr, Provider};
            Result = StartProvider(Session, &Start, &Future);
        }
        return Result;
    }

    XrResult BeginQuery(IOpenXRHMD& Hmd)
    {
        QueryReference.Emplace(Hmd);
        XrSenseDataFilterSemanticPICO Filter{XR_TYPE_SENSE_DATA_FILTER_SEMANTIC_PICO, nullptr,
            static_cast<uint32>(UE_ARRAY_COUNT(RoomLabels)), RoomLabels};
        XrSenseDataQueryInfoPICO Info{XR_TYPE_SENSE_DATA_QUERY_INFO_PICO, nullptr,
            reinterpret_cast<XrSenseDataFilterBaseHeaderPICO*>(&Filter)};
        return Query(Provider, &Info, &Future);
    }

    bool ReadPose(XrSenseDataSnapshotPICO Snapshot, XrSpatialEntityIdPICO Entity, IOpenXRHMD& Hmd,
        const FSceneReference& Reference, FTransform& OutPose) const
    {
        XrSpatialEntityLocationGetInfoPICO LocateInfo{XR_TYPE_SPATIAL_ENTITY_LOCATION_GET_INFO_PICO, nullptr,
            Entity, XR_SPATIAL_ENTITY_COMPONENT_TYPE_LOCATION_PICO, Reference.Space, Hmd.GetDisplayTime()};
        XrSpatialEntityLocationDataPICO Location{XR_TYPE_SPATIAL_ENTITY_LOCATION_DATA_PICO};
        const XrResult LocateResult = GetComponentData(Snapshot,
            reinterpret_cast<XrSpatialEntityComponentGetInfoBaseHeaderPICO*>(&LocateInfo),
            reinterpret_cast<XrSpatialEntityComponentDataBaseHeaderPICO*>(&Location));
        constexpr XrSpaceLocationFlags Valid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (LocateResult != XR_SUCCESS || (Location.location.locationFlags & Valid) != Valid)
        {
            return false;
        }
        const FTransform EntityPose = ToFTransform(Location.location.pose, Reference.WorldToMeters);
        if (!EntityPose.IsValid())
        {
            return false;
        }
        OutPose = EntityPose * Reference.TrackingToWorld;
        return OutPose.IsValid();
    }

    bool ReadBox(XrSenseDataSnapshotPICO Snapshot, XrSpatialEntityIdPICO Entity, const FTransform& WorldPose,
        float WorldToMeters, FPillowStarsBedOccluder& Bounds) const
    {
        XrSpatialEntityBoundingBox3DGetInfoPICO BoxInfo{XR_TYPE_SPATIAL_ENTITY_BOUNDING_BOX_3D_GET_INFO_PICO, nullptr,
            Entity, XR_SPATIAL_ENTITY_COMPONENT_TYPE_BOUNDING_BOX_3D_PICO};
        XrSpatialEntityBoundingBox3DDataPICO Box{XR_TYPE_SPATIAL_ENTITY_BOUNDING_BOX_3D_DATA_PICO};
        if (GetComponentData(Snapshot, reinterpret_cast<XrSpatialEntityComponentGetInfoBaseHeaderPICO*>(&BoxInfo),
            reinterpret_cast<XrSpatialEntityComponentDataBaseHeaderPICO*>(&Box)) != XR_SUCCESS)
        {
            return false;
        }

        // The box center is relative to the scene entity. OpenXR +Y is up, +X is width and -Z is depth.
        const FTransform LocalBox = ToFTransform(Box.boundingBox3D.center, WorldToMeters);
        if (!LocalBox.IsValid())
        {
            return false;
        }
        const FTransform WorldBox = LocalBox * WorldPose;
        if ((WorldBox.GetUnitAxis(EAxis::Z) | FVector::UpVector) < 0.98)
        {
            return false;
        }
        const XrExtent3Df Extents = Box.boundingBox3D.extents;
        Bounds.Center = WorldBox.GetLocation();
        Bounds.Outward = WorldBox.GetUnitAxis(EAxis::X).GetSafeNormal2D();
        Bounds.HalfExtents = FVector(Extents.depth, Extents.width, Extents.height) * (0.5 * WorldToMeters);
        return Bounds.IsValid();
    }

    XrSemanticLabelPICO ReadLabel(XrSenseDataSnapshotPICO Snapshot, XrSpatialEntityIdPICO Entity) const
    {
        XrSpatialEntitySemanticGetInfoPICO Info{XR_TYPE_SPATIAL_ENTITY_SEMANTIC_GET_INFO_PICO, nullptr,
            Entity, XR_SPATIAL_ENTITY_COMPONENT_TYPE_SEMANTIC_PICO};
        XrSemanticLabelPICO Labels[16]{};
        XrSpatialEntitySemanticDataPICO Data{XR_TYPE_SPATIAL_ENTITY_SEMANTIC_DATA_PICO, nullptr,
            static_cast<uint32>(UE_ARRAY_COUNT(Labels)), 0, Labels};
        if (GetComponentData(Snapshot, reinterpret_cast<XrSpatialEntityComponentGetInfoBaseHeaderPICO*>(&Info),
            reinterpret_cast<XrSpatialEntityComponentDataBaseHeaderPICO*>(&Data)) == XR_SUCCESS
            && Data.semanticCountOutput <= Data.semanticCapacityInput)
        {
            for (XrSemanticLabelPICO Label : RoomLabels)
            {
                if (MakeArrayView(Labels, Data.semanticCountOutput).Contains(Label))
                {
                    return Label;
                }
            }
        }
        return XR_SEMANTIC_LABEL_UNKNOWN_PICO;
    }

    bool ReadDoor(XrSenseDataSnapshotPICO Snapshot, XrSpatialEntityIdPICO Entity, const FTransform& WorldPose,
        float WorldToMeters, FPillowStarsDoorway& Door) const
    {
        XrSpatialEntityBoundingBox2DGetInfoPICO Info{XR_TYPE_SPATIAL_ENTITY_BOUNDING_BOX_2D_GET_INFO_PICO, nullptr,
            Entity, XR_SPATIAL_ENTITY_COMPONENT_TYPE_BOUNDING_BOX_2D_PICO};
        XrSpatialEntityBoundingBox2DDataPICO Box{XR_TYPE_SPATIAL_ENTITY_BOUNDING_BOX_2D_DATA_PICO};
        const FVector Normal = WorldPose.GetUnitAxis(EAxis::X);
        const double UpAlignment = WorldPose.GetUnitAxis(EAxis::Z).Z;
        if (FMath::Abs(Normal.Z) <= 0.17 && FMath::Abs(UpAlignment) >= 0.97
            && GetComponentData(Snapshot, reinterpret_cast<XrSpatialEntityComponentGetInfoBaseHeaderPICO*>(&Info),
                reinterpret_cast<XrSpatialEntityComponentDataBaseHeaderPICO*>(&Box)) == XR_SUCCESS)
        {
            // PICO plane offsets measure the rectangle's center in pose-local right/up coordinates.
            const XrRect2Df& Rect = Box.boundingBox2D;
            Door.Threshold = WorldPose.TransformPosition(FVector(0.0, Rect.offset.x,
                Rect.offset.y - FMath::Sign(UpAlignment) * 0.5 * Rect.extent.height) * WorldToMeters);
            Door.Inward = Normal.GetSafeNormal2D();
            Door.Width = Rect.extent.width * WorldToMeters;
            Door.Height = Rect.extent.height * WorldToMeters;
            if (PillowStarsDoorway::IsUsableScan(Door, WorldToMeters))
            {
                return true;
            }
        }

        // A successful plane query can still expose an empty or partial rectangle.
        FPillowStarsBedOccluder Bounds;
        if (!ReadBox(Snapshot, Entity, WorldPose, WorldToMeters, Bounds)
            || FMath::Min(Bounds.HalfExtents.X, Bounds.HalfExtents.Y) > 0.18 * WorldToMeters)
        {
            return false;
        }
        const bool bDepthAlongOutward = Bounds.HalfExtents.X < Bounds.HalfExtents.Y;
        Door.Threshold = Bounds.Center - FVector::UpVector * Bounds.HalfExtents.Z;
        Door.Inward = bDepthAlongOutward ? Bounds.Outward : FVector::CrossProduct(FVector::UpVector, Bounds.Outward);
        Door.Width = 2.0 * (bDepthAlongOutward ? Bounds.HalfExtents.Y : Bounds.HalfExtents.X);
        Door.Height = 2.0 * Bounds.HalfExtents.Z;
        return PillowStarsDoorway::IsUsableScan(Door, WorldToMeters);
    }

    XrResult ReadRoom(XrSenseDataSnapshotPICO Snapshot, IOpenXRHMD& Hmd, const FSceneReference& Reference,
        TArray<FPillowStarsBedOccluder>& OutBeds, TArray<FPillowStarsDoorway>& OutDoors,
        TArray<FPillowStarsBedOccluder>& OutObstacles) const
    {
        XrQueriedSenseDataGetInfoPICO Info{XR_TYPE_QUERIED_SENSE_DATA_GET_INFO_PICO, nullptr, Snapshot};
        XrQueriedSenseDataPICO Data{XR_TYPE_QUERIED_SENSE_DATA_PICO};
        const XrResult CountResult = GetEntities(Provider, &Info, &Data);
        if (CountResult != XR_SUCCESS || Data.spatialEntityCountOutput == 0)
        {
            return CountResult;
        }
        if (Data.spatialEntityCountOutput > MaxRoomEntities)
        {
            return XR_ERROR_LIMIT_REACHED;
        }

        TArray<XrSpatialEntityStatePICO> Entities;
        Entities.Init(XrSpatialEntityStatePICO{XR_TYPE_SPATIAL_ENTITY_STATE_PICO}, Data.spatialEntityCountOutput);
        Data.spatialEntities = Entities.GetData();
        Data.spatialEntityCapacityInput = Entities.Num();
        const XrResult ReadResult = GetEntities(Provider, &Info, &Data);
        if (ReadResult != XR_SUCCESS || Data.spatialEntityCountOutput > Data.spatialEntityCapacityInput)
        {
            return ReadResult != XR_SUCCESS ? ReadResult : XR_ERROR_SIZE_INSUFFICIENT;
        }
        for (uint32 Index = 0; Index < Data.spatialEntityCountOutput; ++Index)
        {
            const XrSpatialEntityIdPICO Entity = Entities[Index].entity;
            const XrSemanticLabelPICO Label = ReadLabel(Snapshot, Entity);
            FTransform WorldPose;
            if (Label == XR_SEMANTIC_LABEL_UNKNOWN_PICO || !ReadPose(Snapshot, Entity, Hmd, Reference, WorldPose))
            {
                continue;
            }
            if (Label == XR_SEMANTIC_LABEL_DOOR_PICO)
            {
                FPillowStarsDoorway Door;
                if (ReadDoor(Snapshot, Entity, WorldPose, Reference.WorldToMeters, Door))
                {
                    OutDoors.Add(Door);
                }
            }
            else
            {
                FPillowStarsBedOccluder Bounds;
                if (ReadBox(Snapshot, Entity, WorldPose, Reference.WorldToMeters, Bounds))
                {
                    OutObstacles.Add(Bounds);
                    if (Label == XR_SEMANTIC_LABEL_BED_PICO)
                    {
                        OutBeds.Add(Bounds);
                    }
                }
            }
        }
        return XR_SUCCESS;
    }
};

void UPillowStarsSceneScan::FRuntimeDeleter::operator()(FRuntime* State) const
{
    delete State;
}
#endif

UPillowStarsSceneScan::UPillowStarsSceneScan()
{
#if PLATFORM_ANDROID
    PrimaryComponentTick.bCanEverTick = true;
#endif
}

UPillowStarsSceneScan::~UPillowStarsSceneScan() = default;

void UPillowStarsSceneScan::BeginPlay()
{
    Super::BeginPlay();
#if PLATFORM_ANDROID
    Runtime.Reset(new FRuntime());
#endif
}

void UPillowStarsSceneScan::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    Finish(EPillowStarsSceneScanStatus::Unavailable);
    ResetScan();
    bSupported = false;
#if PLATFORM_ANDROID
    Runtime.Reset();
#endif
    Super::EndPlay(EndPlayReason);
}

bool UPillowStarsSceneScan::IsBusy() const
{
    return Status == EPillowStarsSceneScanStatus::Querying || Status == EPillowStarsSceneScanStatus::Capturing;
}

void UPillowStarsSceneScan::RequestBeds()
{
    RequestRoom();
}

bool UPillowStarsSceneScan::TryGetDoor(const FVector& Eye, FPillowStarsDoorway& OutDoor) const
{
    return PillowStarsDoorway::Choose(Doors, Eye, OutDoor);
}

void UPillowStarsSceneScan::RequestRoom()
{
    Request(false);
}

void UPillowStarsSceneScan::RequestCapture()
{
    Request(true);
}

void UPillowStarsSceneScan::CancelRoomQuery()
{
#if PLATFORM_ANDROID
    if (Runtime && !Runtime->bUserCapture && Status == EPillowStarsSceneScanStatus::Querying)
    {
        Finish(EPillowStarsSceneScanStatus::Ready);
    }
#endif
}

void UPillowStarsSceneScan::Request(bool bCapture)
{
#if PLATFORM_ANDROID
    if (!Runtime || !IsSupported() || IsBusy())
    {
        return;
    }
    ResetScan();
    Runtime->bLaunchCapture = bCapture;
    Runtime->bUserCapture = bCapture;
    const double Now = FPlatformTime::Seconds();
    Status = bCapture ? EPillowStarsSceneScanStatus::Capturing : EPillowStarsSceneScanStatus::Querying;
    if (UAndroidPermissionFunctionLibrary::CheckPermission(SpatialPermission))
    {
        Runtime->SetPhase(FRuntime::EPhase::AwaitFocus, Now);
        return;
    }
    if (!bCapture)
    {
        Finish(EPillowStarsSceneScanStatus::PermissionDenied);
        return;
    }

    Runtime->SetPhase(FRuntime::EPhase::Permission, Now, CaptureTimeoutSeconds);
    // AcquirePermissions dispatches to Java before it creates its callback singleton. Bind first so
    // an immediate result (including a previously denied permission) cannot be lost on first use.
    UAndroidPermissionCallbackProxy* Proxy = UAndroidPermissionCallbackProxy::GetInstance();
    if (!Proxy)
    {
        Finish(EPillowStarsSceneScanStatus::PermissionDenied);
        return;
    }
    Runtime->PermissionProxy = Proxy;
    Runtime->PermissionHandle = Proxy->OnPermissionsGrantedDelegate.AddWeakLambda(this,
        [this](const TArray<FString>& Permissions, const TArray<bool>& Granted)
        {
            const int32 Index = Permissions.IndexOfByKey(SpatialPermission);
            if (Index == INDEX_NONE || !Runtime || Runtime->Phase != FRuntime::EPhase::Permission)
            {
                return;
            }
            Runtime->RemovePermissionCallback();
            if (Granted.IsValidIndex(Index) && Granted[Index])
            {
                Runtime->SetPhase(FRuntime::EPhase::AwaitFocus, FPlatformTime::Seconds());
            }
            else
            {
                Finish(EPillowStarsSceneScanStatus::PermissionDenied);
            }
        });
    UAndroidPermissionFunctionLibrary::AcquirePermissions({SpatialPermission});
#endif
}

void UPillowStarsSceneScan::ResetScan()
{
    if (!Beds.IsEmpty() || !Doors.IsEmpty() || !Obstacles.IsEmpty())
    {
        Beds.Reset();
        Doors.Reset();
        Obstacles.Reset();
        ++Generation;
    }
#if PLATFORM_ANDROID
    if (Runtime)
    {
        Runtime->PublishedReference.Reset();
        Runtime->bRecheckPermission = false;
        if (Runtime->Phase == FRuntime::EPhase::Query)
        {
            // The outstanding result belongs to the old reference space.
            Finish(EPillowStarsSceneScanStatus::Ready);
        }
    }
#endif
    if (Status == EPillowStarsSceneScanStatus::BedsReady || Status == EPillowStarsSceneScanStatus::NoBed)
    {
        Status = EPillowStarsSceneScanStatus::Ready;
    }
}

void UPillowStarsSceneScan::Finish(EPillowStarsSceneScanStatus NewStatus)
{
#if PLATFORM_ANDROID
    if (Runtime)
    {
        Runtime->RemovePermissionCallback();
        IOpenXRHMD* Hmd = GetOpenXR();
        Runtime->ReleaseProvider(Hmd && Runtime->Session && Hmd->GetSession() == Runtime->Session
            && Hmd->GetInstance() == Runtime->Instance);
        Runtime->Phase = FRuntime::EPhase::Idle;
        Runtime->bLaunchCapture = false;
        Runtime->bUserCapture = false;
    }
#endif
    Status = NewStatus;
}

void UPillowStarsSceneScan::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if PLATFORM_ANDROID
    if (!Runtime)
    {
        return;
    }
    using EPhase = FRuntime::EPhase;
    const double Now = FPlatformTime::Seconds();
    IOpenXRHMD* Hmd = GetOpenXR();
    if (!Hmd || !Hmd->GetInstance() || !Hmd->GetSystem())
    {
        if (Runtime->Instance)
        {
            if (Runtime->Phase == EPhase::Capture)
            {
                // The old provider and future died with the instance. Resume with a fresh query.
                Runtime->ReleaseProvider(false);
            }
            else
            {
                Finish(EPillowStarsSceneScanStatus::Unavailable);
            }
            ResetScan();
            Runtime->Instance = XR_NULL_HANDLE;
            Runtime->System = XR_NULL_SYSTEM_ID;
            Runtime->Session = XR_NULL_HANDLE;
            bSupported = false;
        }
        if (Runtime->Phase == EPhase::Capture && Now > Runtime->Deadline)
        {
            Finish(EPillowStarsSceneScanStatus::Unavailable);
        }
        return;
    }
    if (Runtime->Instance != Hmd->GetInstance() || Runtime->System != Hmd->GetSystem())
    {
        const bool bReturningFromCapture = Runtime->Phase == EPhase::Capture;
        Finish(EPillowStarsSceneScanStatus::Unavailable);
        ResetScan();
        Runtime->Instance = Hmd->GetInstance();
        Runtime->System = Hmd->GetSystem();
        Runtime->Session = Hmd->GetSession();
        bSupported = Runtime->Load(*Hmd);
        Status = bSupported ? EPillowStarsSceneScanStatus::Ready : EPillowStarsSceneScanStatus::Unavailable;
        if (bSupported && bReturningFromCapture)
        {
            UE_LOG(LogPillowSceneScan, Display, TEXT("XR instance changed during capture; querying saved room data after return."));
            Runtime->bUserCapture = true;
            Runtime->SetPhase(EPhase::AwaitFocus, Now, CaptureTimeoutSeconds);
            Status = EPillowStarsSceneScanStatus::Querying;
        }
    }
    if (!bSupported)
    {
        return;
    }

    if (Runtime->Session != Hmd->GetSession())
    {
        const EPhase PreviousPhase = Runtime->Phase;
        Runtime->ReleaseProvider(false);
        Runtime->Session = Hmd->GetSession();
        if (PreviousPhase == EPhase::Capture || PreviousPhase == EPhase::Starting || PreviousPhase == EPhase::Query)
        {
            // A system capture may recreate the session. Read the saved scan when the app next gets focus.
            Runtime->SetPhase(EPhase::AwaitFocus, Now, Runtime->bUserCapture ? CaptureTimeoutSeconds : OperationTimeoutSeconds);
            if (PreviousPhase == EPhase::Capture)
            {
                UE_LOG(LogPillowSceneScan, Display, TEXT("XR session changed during capture; querying saved room data after return."));
                Status = EPillowStarsSceneScanStatus::Querying;
            }
        }
        ResetScan();
    }
    if (!IsBusy() && !Runtime->PublishedReference)
    {
        return;
    }
    const FSceneReference CurrentReference(*Hmd);
    const bool bFocused = HasTrackedHead(*Hmd) && CurrentReference.IsValid();
    if (Runtime->PublishedReference)
    {
        // A user may revoke spatial data access in system settings while the app has lost focus.
        if (bFocused && Runtime->bRecheckPermission && !UAndroidPermissionFunctionLibrary::CheckPermission(SpatialPermission))
        {
            ResetScan();
            Finish(EPillowStarsSceneScanStatus::PermissionDenied);
            return;
        }
        Runtime->bRecheckPermission = !bFocused;
    }
    if (bFocused && ((Runtime->PublishedReference && !Runtime->PublishedReference->Matches(CurrentReference))
        || (Runtime->QueryReference && !Runtime->QueryReference->Matches(CurrentReference))))
    {
        ResetScan();
    }
    if (!IsBusy() || Runtime->Phase == EPhase::Idle)
    {
        return;
    }

    const bool bTimedOut = Now > Runtime->Deadline;
    if (bTimedOut && (Runtime->Phase != EPhase::Capture || !bFocused))
    {
        UE_LOG(LogPillowSceneScan, Warning, TEXT("OpenXR room capture timed out in phase %d."), static_cast<int32>(Runtime->Phase));
        Finish(EPillowStarsSceneScanStatus::Failed);
        return;
    }
    if (!bFocused || Now < Runtime->NextPoll || Runtime->Phase == EPhase::Permission)
    {
        return;
    }

    auto ReportResult = [this](const TCHAR* Operation, XrResult Result)
    {
        if (Result == XR_SUCCESS)
        {
            return true;
        }
        UE_LOG(LogPillowSceneScan, Warning, TEXT("OpenXR room capture %s result=%d."), Operation, static_cast<int32>(Result));
#if !UE_BUILD_SHIPPING
        __android_log_print(ANDROID_LOG_WARN, "PillowStarsScene", "%s result=%d.",
            TCHAR_TO_UTF8(Operation), static_cast<int32>(Result));
#endif
        Finish(Result == XR_ERROR_PERMISSION_INSUFFICIENT
            ? EPillowStarsSceneScanStatus::PermissionDenied : EPillowStarsSceneScanStatus::Failed);
        return false;
    };

    Runtime->NextPoll = Now + PollIntervalSeconds;
    if (Runtime->Phase == EPhase::AwaitFocus)
    {
        if (ReportResult(TEXT("start provider"), Runtime->BeginProvider()))
        {
            Runtime->SetPhase(EPhase::Starting, Now);
        }
        return;
    }

    XrFuturePollInfoEXT PollInfo{XR_TYPE_FUTURE_POLL_INFO_EXT, nullptr, Runtime->Future};
    XrFuturePollResultEXT PollResult{XR_TYPE_FUTURE_POLL_RESULT_EXT};
    if (!ReportResult(TEXT("poll"), Runtime->Poll(Runtime->Instance, &PollInfo, &PollResult)))
    {
        return;
    }
    if (PollResult.state != XR_FUTURE_STATE_READY_EXT)
    {
        if (bTimedOut)
        {
            UE_LOG(LogPillowSceneScan, Warning, TEXT("OpenXR room capture did not complete before returning to the app."));
            Finish(EPillowStarsSceneScanStatus::Failed);
        }
        return;
    }
    const XrFutureEXT Future = Runtime->Future;
    Runtime->Future = {};
    if (Runtime->Phase == EPhase::Starting)
    {
        XrSenseDataProviderStartCompletionPICO Completion{XR_TYPE_SENSE_DATA_PROVIDER_START_COMPLETION_PICO};
        if (!ReportResult(TEXT("complete provider"), Runtime->CompleteProvider(Runtime->Session, Future, &Completion))
            || !ReportResult(TEXT("provider"), Completion.futureResult))
        {
            return;
        }
        Runtime->bProviderRunning = true;
        if (Runtime->bLaunchCapture)
        {
            XrSceneCaptureStartInfoPICO CaptureInfo{XR_TYPE_SCENE_CAPTURE_START_INFO_PICO};
            if (ReportResult(TEXT("launch capture"), Runtime->StartCapture(Runtime->Provider, &CaptureInfo, &Runtime->Future)))
            {
                Runtime->bLaunchCapture = false;
                Runtime->SetPhase(EPhase::Capture, Now, CaptureTimeoutSeconds);
            }
        }
        else if (ReportResult(TEXT("query room"), Runtime->BeginQuery(*Hmd)))
        {
            Runtime->SetPhase(EPhase::Query, Now);
        }
        return;
    }

    if (Runtime->Phase == EPhase::Capture)
    {
        XrSceneCaptureStartCompletionPICO Completion{XR_TYPE_SCENE_CAPTURE_START_COMPLETION_PICO};
        if (ReportResult(TEXT("complete capture"), Runtime->CompleteCapture(Runtime->Provider, Future, &Completion))
            && ReportResult(TEXT("capture"), Completion.futureResult))
        {
            Runtime->ReleaseProvider(true);
            Runtime->SetPhase(EPhase::AwaitFocus, Now);
            Status = EPillowStarsSceneScanStatus::Querying;
        }
        return;
    }

    XrSenseDataQueryCompletionPICO Completion{XR_TYPE_SENSE_DATA_QUERY_COMPLETION_PICO};
    const XrResult QueryResult = Runtime->CompleteQuery(Runtime->Provider, Future, &Completion);
    // Free the snapshot before stopping the provider it belongs to.
    XrResult ReadResult = XR_SUCCESS;
    TArray<FPillowStarsBedOccluder> NewBeds;
    TArray<FPillowStarsDoorway> NewDoors;
    TArray<FPillowStarsBedOccluder> NewObstacles;
    if (Completion.snapshot)
    {
        if (QueryResult == XR_SUCCESS && Completion.futureResult == XR_SUCCESS)
        {
            ReadResult = Runtime->ReadRoom(Completion.snapshot, *Hmd, CurrentReference, NewBeds, NewDoors, NewObstacles);
        }
        Runtime->DestroySnapshot(Completion.snapshot);
    }
    if (!ReportResult(TEXT("complete query"), QueryResult) || !ReportResult(TEXT("query"), Completion.futureResult)
        || !ReportResult(TEXT("read room"), ReadResult))
    {
        return;
    }
    if (!Completion.snapshot)
    {
        UE_LOG(LogPillowSceneScan, Warning, TEXT("OpenXR room query returned no snapshot."));
        Finish(EPillowStarsSceneScanStatus::Failed);
        return;
    }
    Beds = MoveTemp(NewBeds);
    Doors = MoveTemp(NewDoors);
    Obstacles = MoveTemp(NewObstacles);
    ++Generation;
    Runtime->PublishedReference = CurrentReference;
    UE_LOG(LogPillowSceneScan, Display, TEXT("OpenXR room query produced %d beds, %d doors and %d furniture bounds."),
        Beds.Num(), Doors.Num(), Obstacles.Num());
#if !UE_BUILD_SHIPPING
    __android_log_print(ANDROID_LOG_INFO, "PillowStarsScene", "Saved room returned %d beds, %d doors and %d furniture bounds.",
        Beds.Num(), Doors.Num(), Obstacles.Num());
#endif
    Finish(Beds.IsEmpty() ? EPillowStarsSceneScanStatus::NoBed : EPillowStarsSceneScanStatus::BedsReady);
#endif
}

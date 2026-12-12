#pragma once

#include "Components/ActorComponent.h"
#include "PillowStarsBedOcclusion.h"
#include "PillowStarsDoorway.h"
#include "PillowStarsSceneScan.generated.h"

enum class EPillowStarsSceneScanStatus : uint8
{
    Unavailable,
    Ready,
    Querying,
    Capturing,
    NoBed,
    BedsReady,
    PermissionDenied,
    Failed
};

UCLASS()
class UPillowStarsSceneScan : public UActorComponent
{
    GENERATED_BODY()

public:
    UPillowStarsSceneScan();
    virtual ~UPillowStarsSceneScan() override;

    bool IsSupported() const { return bSupported; }
    bool IsBusy() const;
    EPillowStarsSceneScanStatus GetStatus() const { return Status; }
    const TArray<FPillowStarsBedOccluder>& GetBeds() const { return Beds; }
    const TArray<FPillowStarsDoorway>& GetDoors() const { return Doors; }
    const TArray<FPillowStarsBedOccluder>& GetObstacles() const { return Obstacles; }
    uint32 GetGeneration() const { return Generation; }

    bool TryGetDoor(const FVector& Eye, FPillowStarsDoorway& OutDoor) const;
    void RequestRoom();
    void RequestBeds();
    void RequestCapture();
    // Stop an implicit summon/placement lookup without interrupting a user-started system scan.
    void CancelRoomQuery();
    void ResetScan();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    void Request(bool bCapture);
    void Finish(EPillowStarsSceneScanStatus NewStatus);

#if PLATFORM_ANDROID
    struct FRuntime;
    struct FRuntimeDeleter
    {
        void operator()(FRuntime* State) const;
    };
    TUniquePtr<FRuntime, FRuntimeDeleter> Runtime;
#endif
    TArray<FPillowStarsBedOccluder> Beds;
    TArray<FPillowStarsDoorway> Doors;
    TArray<FPillowStarsBedOccluder> Obstacles;
    EPillowStarsSceneScanStatus Status = EPillowStarsSceneScanStatus::Unavailable;
    uint32 Generation = 0;
    bool bSupported = false;
};

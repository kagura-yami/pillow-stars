#pragma once

#include "Components/ActorComponent.h"
#include "PillowStarsBedOcclusion.h"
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
    uint32 GetGeneration() const { return Generation; }

    void RequestBeds();
    void RequestCapture();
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
    EPillowStarsSceneScanStatus Status = EPillowStarsSceneScanStatus::Unavailable;
    uint32 Generation = 0;
    bool bSupported = false;
};

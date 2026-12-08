#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsCompanionProps.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UWidgetComponent;
struct FPillowStarsBedOccluder;

UCLASS()
class UPillowStarsCompanionProps final : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build();
    void SetBedOccluders(const FPillowStarsBedOccluder& Bed, const FPillowStarsBedOccluder& Pillow, bool bEnabled);
    void Update(float DeltaSeconds, const FVector& Viewer, const FVector& Head, const FVector& LeftHand,
        const FVector& RightHand, bool bSleeping, bool bReading, float Brightness, float Volume);
    void Clear();

private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Book;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BookMaterials;
    UPROPERTY() TObjectPtr<UWidgetComponent> SleepBubble;
    UPROPERTY() TObjectPtr<UAudioComponent> SleepBreath;

    float BookBrightness = -1.0f;
    float SleepSeconds = 0.0f;
    float RedrawSeconds = 0.0f;
    float SleepVolume = -1.0f;
    bool bSleepVoiceActive = false;
};

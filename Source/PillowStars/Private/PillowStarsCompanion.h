#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsCompanion.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsCompanion : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build();
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false);
    void Clear();
    bool IsPlaced() const { return bPlaced; }
    void SetSessionFade(float Visibility);
    void Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid = true);

private:
    void UpdateVisibility();

    UPROPERTY() TObjectPtr<USceneComponent> Figure;
    UPROPERTY() TObjectPtr<USceneComponent> HeadPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftEye;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RightEye;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PreviewBed;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FaceMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> EyeMaterial;

    bool bPlaced = false;
    bool bViewerClear = false;
    bool bShowPreview = false;
    float SessionVisibility = 1.0f;
    float ElapsedSeconds = 0.0f;
};

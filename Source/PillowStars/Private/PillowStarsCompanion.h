#pragma once

#include "Components/SceneComponent.h"
#include "Math/Box.h"
#include "PillowStarsBedOcclusion.h"
#include "PillowStarsCompanion.generated.h"

class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsCompanion : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build();
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false);
    void SetBedOccluder(const FPillowStarsBedOccluder& Bed);
    void Clear();
    bool IsPlaced() const { return bPlaced; }
    bool UsesAuthoredModel() const { return AwakePose != nullptr && RestPose != nullptr; }
    bool IsResting() const { return bPlaced && bResting; }
    bool HasPlacementClearance(const FVector& Seat, const FVector& FacingDirection, const FVector& ViewOrigin) const;
    void SetSessionFade(float Visibility);
    void Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid = true);

private:
    void BuildAuthoredModel(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh);
    void UpdateVisibility();
    void UpdateBedOcclusion();

    UPROPERTY() TObjectPtr<USceneComponent> Figure;
    UPROPERTY() TObjectPtr<USceneComponent> AuthoredPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> AwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RestPose;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> AuthoredMaterials;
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
    bool bResting = false;
    bool bAuthoredEyesClosed = false;
    FBox AuthoredBounds{ForceInit};
    FPillowStarsBedOccluder BedOccluder;
    bool bAppliedBedOcclusion = false;
    float SessionVisibility = 1.0f;
    float ProximityVisibility = 0.0f;
    float AppliedAuthoredOpacity = 1.0f;
    float ElapsedSeconds = 0.0f;
};

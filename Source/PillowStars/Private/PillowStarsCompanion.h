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
    void Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview = false, bool bLieDown = false);
    void SetBedOccluder(const FPillowStarsBedOccluder& Bed);
    void Clear();
    bool IsPlaced() const { return bPlaced; }
    bool UsesAuthoredModel() const { return AwakePose != nullptr && RestPose != nullptr; }
    bool CanLieDown() const { return LyingAwakePose != nullptr && LyingRestPose != nullptr; }
    bool IsLyingDown() const { return bPlaced && bLying; }
    const FBox& GetLyingBounds() const { return LyingBounds; }
    bool IsResting() const { return bPlaced && bResting; }
    bool HasPlacementClearance(const FVector& Seat, const FVector& FacingDirection, const FVector& ViewOrigin,
        bool bLieDown = false) const;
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
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingAwakePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LyingRestPose;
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
    bool bLying = false;
    FBox SeatedBounds{ForceInit};
    FBox LyingBounds{ForceInit};
    FPillowStarsBedOccluder BedOccluder;
    bool bAppliedBedOcclusion = false;
    float SessionVisibility = 1.0f;
    float ProximityVisibility = 0.0f;
    float AppliedAuthoredOpacity = 1.0f;
    float ElapsedSeconds = 0.0f;
};

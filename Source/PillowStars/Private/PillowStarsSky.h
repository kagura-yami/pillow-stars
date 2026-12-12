#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsSky.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsSky : public USceneComponent
{
    GENERATED_BODY()

public:
    static constexpr double Radius = 6200.0;
    static constexpr double DistanceScale = 128.0;
    static constexpr double OuterRadius = Radius * DistanceScale;

    void Build();
    void SetSkyVisibility(bool bSkyVisible, bool bShowConstellations);
    void SetExposureScale(float Scale) { ExposureScale = Scale; ApplyVisibleLight(); }
    void SetSessionFade(float Fade, bool bAllowManualShower = false);
    void Advance(float DeltaSeconds, const FVector& ViewForward);
    void StartShower();

private:
    void ApplyVisibleLight();
    void SpawnMeteor(const FVector& ViewForward, bool bShower);
    void UpdateMeteor();
    void HideMeteor();

    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> StarMaterials;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ConstellationLines;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> MeteorHead;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> MeteorTail;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MeteorHeadMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MeteorTailMaterial;

    TArray<FTransform> MeteorTailTransforms;
    FRandomStream MeteorRandom{73819};
    FVector MeteorRadiant = FVector::ZeroVector;
    FVector MeteorTangent = FVector::ZeroVector;
    float SkyTime = 0.0f;
    float LightScale = 1.0f;
    float ExposureScale = 1.0f;
    float SessionFade = 1.0f;
    float AppliedExposure = -1.0f;
    float AppliedFade = -1.0f;
    float NextMeteor = 18.0f;
    float MeteorAge = 0.0f;
    float MeteorDuration = 0.0f;
    double MeteorStart = 0.0;
    double MeteorTravel = 0.0;
    int32 MeteorsQueued = 0;
};

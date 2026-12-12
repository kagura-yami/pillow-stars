#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsAtmosphere.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsAtmosphere : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build(float InDetailScale = 1.0f);
    void Show(bool bShowRain, bool bShowMoon);
    void PositionMoon(const FVector& Eye, const FRotator& ViewRotation);
    void SetSessionFade(float Fade);
    void Advance(float DeltaSeconds);

private:
    struct FRainDrop
    {
        FVector Start;
        FQuat Rotation;
        double Phase;
        double Speed;
        double Length;
        double Width;
    };

    void UpdateRainTransforms(float DeltaSeconds);
    void ApplyVisibleLight();

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Rain;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Moon;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> MoonDisc;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RainMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MoonMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MoonDiscMaterial;
    TArray<FRainDrop> Drops;
    TArray<FTransform> RainTransforms;
    float DetailScale = 1.0f;
    float SessionFade = 1.0f;
};

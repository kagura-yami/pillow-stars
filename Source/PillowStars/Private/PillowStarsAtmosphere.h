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
    void Show(bool bShowRain, bool bShowMoon, bool bShowFireflies = false, bool bShowEmbers = false);
    void PositionMoon(const FVector& Eye, const FRotator& ViewRotation);
    FVector GetMoonDirection() const;
    void SetSessionFade(float Fade);
    void Advance(float DeltaSeconds);
    int32 FindEveningLight(const FVector& Eye, const FVector& Forward) const;
    bool GetEveningLight(int32 Index, FVector& OutPoint) const;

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

    enum class EFirelight : uint8 { None, Fireflies, Embers };

    struct FMote
    {
        FVector Anchor;
        FVector Side;
        FQuat Rotation;
        double Phase;
        double Frequency;
        double Lift;
        double Scale;
    };

    void UpdateRainTransforms(float DeltaSeconds);
    void PrepareFirelight();
    friend class FPillowStarsAtmosphereBenchmark;
    template<bool bReference = false>
    void UpdateFirelight(float DeltaSeconds);
    void ApplyVisibleLight();

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Rain;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Moon;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> MoonDisc;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RainMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MoonMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MoonDiscMaterial;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Firelight;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FirelightMaterial;
    TArray<FRainDrop> Drops;
    TArray<FTransform> RainTransforms;
    TArray<FMote> Motes;
    TArray<FTransform> MoteTransforms;
    TArray<float> MotePulses;
    EFirelight SelectedFirelight = EFirelight::None;
    EFirelight PreparedFirelight = EFirelight::None;
    double FireflyTime = 0.0;
    double EmberTime = 0.0;
    float DetailScale = 1.0f;
    float SessionFade = 1.0f;
};

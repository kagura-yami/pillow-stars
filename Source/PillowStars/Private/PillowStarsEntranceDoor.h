#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsEntranceDoor.generated.h"

struct FPillowStarsDoorway;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class UPillowStarsEntranceDoor final : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build(UStaticMesh* Cube, UStaticMesh* Sphere, UMaterialInterface* Tint);
    bool ShowAt(const FPillowStarsDoorway& Door, double UnitsPerCentimeter);
    void SetOpen(double Fraction);
    double GetOpen() const;
    FVector GetHandleLocation() const;
    FVector GetClosingPalm() const;
    void Hide();

private:
    UPROPERTY() TObjectPtr<USceneComponent> Hinge;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Handle;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ArchTrim;
    UPROPERTY() TObjectPtr<UStaticMesh> BoxMesh;
    UPROPERTY() TObjectPtr<UStaticMesh> ArchedSlab;
    FVector2D ArcSize = FVector2D::ZeroVector;
    FVector ClosingPalm = FVector::ZeroVector;
};

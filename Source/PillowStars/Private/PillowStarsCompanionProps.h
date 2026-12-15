#pragma once

#include "Components/SceneComponent.h"
#include "PillowStarsCompanionProps.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class USoundWave;
class UStaticMeshComponent;
class UWidgetComponent;
struct FPillowStarsBedOccluder;

UCLASS()
class UPillowStarsCompanionProps final : public USceneComponent
{
    GENERATED_BODY()

public:
    void Build(bool bStandingOnly = false);
    void SetBedOccluders(const FPillowStarsBedOccluder& Bed, const FPillowStarsBedOccluder& Pillow, bool bEnabled);
    void Update(float DeltaSeconds, const FVector& Viewer, const FVector& Head, const FVector& LeftHand,
        const FVector& RightHand, bool bSleeping, bool bReading, float Brightness, float Volume, bool bQuiet);
    void PlayTouchSound(bool bHeadStroke, const FVector& Position, float Volume);
    void StopInteractionAudio();
    bool HasSleepVoice() const { return bSleepVoiceActive; }
    float PageTurnPhase() const { return TurnProgress; }
    void Clear();

private:
    void PlayInteractionSound(USoundWave* Sound, const FVector& Position, float Gain, float Volume);

    UPROPERTY() TObjectPtr<UStaticMeshComponent> Book;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TurningPage;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BookMaterials;
    UPROPERTY() TObjectPtr<UWidgetComponent> SleepBubble;
    UPROPERTY() TObjectPtr<UAudioComponent> SleepBreath;
    UPROPERTY() TObjectPtr<UAudioComponent> InteractionAudio;
    UPROPERTY() TObjectPtr<USoundWave> HeadStroke;
    UPROPERTY() TObjectPtr<USoundWave> ClothTouch;
    UPROPERTY() TObjectPtr<USoundWave> PageTurn;

    float BookBrightness = -1.0f;
    float SleepSeconds = 0.0f;
    float RedrawSeconds = 0.0f;
    float SleepVolume = -1.0f;
    float TouchSoundCooldown = 0.0f;
    float NextPageTurnSeconds = 0.0f;
    float TurnProgress = 0.0f;
    float InteractionGain = 0.0f;
    bool bSleepVoiceActive = false;
};

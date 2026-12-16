#pragma once

#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "PillowStarsCompanionASMR.generated.h"

struct FPillowASMRControls;
class FPillowASMRGenerator;

UCLASS(Transient)
class UPillowStarsASMRWave final : public USoundWaveProcedural
{
    GENERATED_BODY()

public:
    UPillowStarsASMRWave(const FObjectInitializer& Init);
    using Super::CreateSoundGenerator;
    ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;
    void SetMix(float Pan, float Hair, float Cloth, float Breath, float Heart = 0.0f);

private:
    TSharedPtr<FPillowASMRControls, ESPMode::ThreadSafe> Controls;
};

// One stereo voice per companion, with ear direction supplied in headset space.
UCLASS()
class UPillowStarsCompanionASMR final : public UAudioComponent
{
    GENERATED_BODY()

public:
    UPillowStarsCompanionASMR(const FObjectInitializer& Init);
    void Update(float Volume, float Pan, float Hair, float Cloth, float Breath, float Heart = 0.0f);
    void Clear();
#if WITH_DEV_AUTOMATION_TESTS
    bool HasPlaybackRequest() const { return bRequested; }
#endif

private:
    bool bRequested = false;
};

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
// Drive the same filters at 30 fps when -nosound is used for offscreen motion checks.
struct FPillowASMRTrack
{
    void AppendFrame(float Volume, float Pan, float Hair, float Cloth, float Breath, float Heart = 0.0f);
    bool Save(const FString& Path) const;

private:
    TSharedPtr<FPillowASMRGenerator, ESPMode::ThreadSafe> Generator;
    TArray<int16> Samples;
};
#endif

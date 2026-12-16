#include "PillowStarsCompanionASMR.h"

#include "Sound/SoundGenerator.h"
#include <atomic>

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
#include "Audio.h"
#include "Misc/FileHelper.h"
#endif

namespace
{
constexpr int32 Rate = 24000;
constexpr int32 Channels = 2;

float Level(float Value)
{
    return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : 0.0f;
}

float Follow(float& State, float Input, float Response)
{
    State += Response * (Input - State);
    return State;
}

// Broad resonances of air passing through the mouth. A moving centre frequency
// keeps the breath airy without adding a pitched note or a second breath clock.
struct FAirBand
{
    float Low = 0.0f;
    float Band = 0.0f;

    float Process(float Input, float Tuning)
    {
        Low += Tuning * Band;
        Band += Tuning * (Input - Low - 0.82f * Band);
        return Band;
    }
};
}

// One coherent control snapshot per audio buffer. The mixer owns the filter
// history and never touches a scene component or a live tracking transform.
struct FPillowASMRControls
{
    static_assert(std::atomic<uint64>::is_always_lock_free);
    std::atomic<uint64> Mix{0};

    void Set(float Pan, float Hair, float Cloth, float Breath)
    {
        const auto Pack = [](float Value) { return static_cast<uint64>(FMath::RoundToInt(Level(Value) * 65535.0f)); };
        const float Bearing = FMath::IsFinite(Pan) ? FMath::Clamp(Pan, -1.0f, 1.0f) : 0.0f;
        const uint64 Direction = static_cast<uint64>(FMath::RoundToInt(Bearing * 32767.0f) + 32767);
        Mix.store(Pack(Hair) | (Pack(Cloth) << 16) | (Pack(Breath) << 32) | (Direction << 48), std::memory_order_relaxed);
    }
};

class FPillowASMRGenerator final : public ISoundGenerator
{
public:
    FPillowASMRGenerator(TSharedRef<FPillowASMRControls, ESPMode::ThreadSafe> InControls, uint32 Seed)
        : Controls(MoveTemp(InControls)), State(Seed | 1u) {}

    int32 OnGenerateAudio(float* Output, int32 NumSamples) override
    {
        const uint64 Mix = Controls->Mix.load(std::memory_order_relaxed);
        const auto Unpack = [Mix](int32 Shift) { return static_cast<float>((Mix >> Shift) & 65535u) / 65535.0f; };
        const FVector3f Target(Unpack(0), Unpack(16), Unpack(32));
        const float TargetPan = static_cast<float>(Mix >> 48) / 32767.0f - 1.0f;
        if (!bStarted) { Pan = TargetPan; bStarted = true; }
        for (int32 I = 0; I + 1 < NumSamples; I += Channels)
        {
            // Smooth the motion envelopes across callback boundaries (~15 ms).
            Gain += (Target - Gain) * 0.0028f;
            Follow(Pan, TargetPan, 0.0016f);
            const float Dry = Texture();

            // At the far ear, combine a fractional delay of up to 0.54 ms with
            // high-frequency rolloff. Keep both channels audible at either ear.
            const float Amount = FMath::Abs(Pan);
            const float Offset = 13.0f * Amount;
            const int32 Whole = static_cast<int32>(Offset);
            Delay[Write] = Dry;
            const int32 Tap = (Write + 16 - Whole) & 15;
            const float Late = FMath::Lerp(Delay[Tap], Delay[(Tap + 15) & 15], Offset - Whole);
            Write = (Write + 1) & 15;
            const float Dull = Follow(Shadow, Late, 0.39f);
            const float FarEar = FMath::Lerp(Late, Dull, 0.78f * Amount) * (0.83f - 0.37f * Amount);
            const float NearEar = Dry * (0.83f + 0.17f * Amount);
            Output[I] = Pan > 0.0f ? FarEar : NearEar;
            Output[I + 1] = Pan > 0.0f ? NearEar : FarEar;
        }
        if (NumSamples & 1) { Output[NumSamples - 1] = 0.0f; }
        return NumSamples;
    }

    const TSharedRef<FPillowASMRControls, ESPMode::ThreadSafe> Controls;

private:
    float Noise()
    {
        State ^= State << 13;
        State ^= State >> 17;
        State ^= State << 5;
        return static_cast<float>(State >> 8) * (1.0f / 8388608.0f) - 1.0f;
    }

    float Texture()
    {
        // The wrist and chest define the long strokes. Uneven pressure, folds
        // and fine strands vary at three shorter, independent time scales.
        const float Drift = FMath::Clamp(Follow(Pressure, Noise(), 0.00068f) * 24.0f, -0.55f, 0.55f);
        const float Grain = FMath::Clamp(Follow(Fibres, Noise(), 0.014f) * 4.1f, -0.55f, 0.55f);
        const float Friction = Noise();
        const float Floor = Follow(Bass, Friction, 0.024f);
        const float Warm = Follow(Fold, Friction, 0.098f);
        const float Mid = Follow(Rub, Friction, 0.36f);
        const float High = Follow(Silk, Friction, 0.82f);
        const float Hair = ((High - Mid) * (0.18f + Grain * 0.08f) + (Mid - Warm) * 0.24f)
            * (1.0f + 0.46f * Drift + 0.65f * Grain);
        const float Cloth = ((Warm - Floor) * 0.55f + (Mid - Warm) * 0.083f)
            * (1.0f + Drift + 0.35f * Grain);

        const float Air = Noise();
        const float Breath = (Throat.Process(Air, 0.155f + 0.018f * Drift) * 0.24f
            + Mouth.Process(Air, 0.37f - 0.036f * Drift) * 0.074f) * (1.0f + 0.22f * Drift);
        return FMath::Clamp(Gain.X * Hair + Gain.Y * Cloth + Gain.Z * Breath, -0.86f, 0.86f);
    }

    uint32 State;
    FVector3f Gain = FVector3f::ZeroVector;
    bool bStarted = false;
    float Pan = 0.0f;
    float Pressure = 0.0f, Fibres = 0.0f;
    float Bass = 0.0f, Fold = 0.0f, Rub = 0.0f, Silk = 0.0f;
    FAirBand Throat, Mouth;
    float Delay[16]{};
    int32 Write = 0;
    float Shadow = 0.0f;
};

UPillowStarsASMRWave::UPillowStarsASMRWave(const FObjectInitializer& Init)
    : Super(Init), Controls(MakeShared<FPillowASMRControls, ESPMode::ThreadSafe>())
{
    NumChannels = Channels;
    SetSampleRate(Rate);
    Duration = INDEFINITELY_LOOPING_DURATION;
    bLooping = true;
    bCanProcessAsync = true;
    bRequiresStopFade = true;
}

ISoundGeneratorPtr UPillowStarsASMRWave::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FPillowASMRGenerator, ESPMode::ThreadSafe>(Controls.ToSharedRef(), GetTypeHash(Params.InstanceID) ^ 0x559dc361u);
}

void UPillowStarsASMRWave::SetMix(float Pan, float Hair, float Cloth, float Breath)
{
    Controls->Set(Pan, Hair, Cloth, Breath);
}

UPillowStarsCompanionASMR::UPillowStarsCompanionASMR(const FObjectInitializer& Init) : Super(Init)
{
    bAutoActivate = false;
    bAllowSpatialization = false;
    bStopWhenOwnerDestroyed = true;
}

void UPillowStarsCompanionASMR::Update(float Volume, float Pan, float Hair, float Cloth, float Breath)
{
    const float Master = Level(Volume);
    if (Master <= UE_KINDA_SMALL_NUMBER)
    {
        if (bRequested || IsPlaying()) { Stop(); }
        bRequested = false;
        return;
    }
    if (FMath::Max3(Level(Hair), Level(Cloth), Level(Breath)) <= UE_KINDA_SMALL_NUMBER)
    {
        Clear();
        return;
    }

    auto* Wave = Cast<UPillowStarsASMRWave>(GetSound());
    if (!Wave)
    {
        Wave = NewObject<UPillowStarsASMRWave>(this);
        SetSound(Wave);
    }
    Wave->SetMix(Pan, Hair, Cloth, Breath);
    if (VolumeMultiplier != Master) { SetVolumeMultiplier(Master); }
    if (!bRequested)
    {
        Play();
        bRequested = true;
    }
}

void UPillowStarsCompanionASMR::Clear()
{
    if (!bRequested) { return; }
    bRequested = false;
    FadeOut(0.08f, 0.0f);
}

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
void FPillowASMRTrack::AppendFrame(float Volume, float Pan, float Hair, float Cloth, float Breath)
{
    if (!Generator)
    {
        Generator = MakeShared<FPillowASMRGenerator, ESPMode::ThreadSafe>(
            MakeShared<FPillowASMRControls, ESPMode::ThreadSafe>(), 0x559dc361u);
    }
    Generator->Controls->Set(Pan, Hair, Cloth, Breath);
    float Buffer[Channels * Rate / 30];
    Generator->OnGenerateAudio(Buffer, UE_ARRAY_COUNT(Buffer));
    const float Scale = 32767.0f * Level(Volume);
    const int32 Base = Samples.AddUninitialized(UE_ARRAY_COUNT(Buffer));
    int16* Destination = Samples.GetData() + Base;
    for (float Value : Buffer) { *Destination++ = static_cast<int16>(FMath::RoundToInt(Scale * Value)); }
}

bool FPillowASMRTrack::Save(const FString& Path) const
{
    if (Samples.IsEmpty()) { return false; }
    TArray<uint8> Wave;
    SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16), Channels, Rate);
    return FFileHelper::SaveArrayToFile(Wave, *Path);
}
#endif

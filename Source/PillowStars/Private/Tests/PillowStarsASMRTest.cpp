#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanionASMR.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Sound/SoundGenerator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsASMRTest, "PillowStars.Desktop.CompanionASMR",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsASMRTest::RunTest(const FString& Parameters)
{
    auto* Audio = NewObject<UPillowStarsCompanionASMR>();
    Audio->Update(0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    Audio->Update(1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    TestTrue(TEXT("Muted and idle companions allocate no wave"), !Audio->GetSound() && !Audio->IsPlaying());

    // Take the same two-argument path as the audio mixer, even under -nosound.
    auto* Wave = NewObject<UPillowStarsASMRWave>();
    FSoundGeneratorInitParams Init{};
    Init.SampleRate = 48000.0f;
    Init.NumChannels = 2;
    auto Generator = static_cast<USoundBase*>(Wave)->CreateSoundGenerator(Init, {});
    if (!TestTrue(TEXT("Mixer can open a stereo procedural voice at its native rate"),
        Generator.IsValid() && Wave->bProcedural && Wave->NumChannels == 2 && Wave->GetSampleRateForCurrentPlatform() == 24000.0f))
    {
        return false;
    }

    struct FWindow
    {
        double Left = 0.0, Right = 0.0, Difference = 0.0;
        float Peak = 0.0f;
        float First = 0.0f, Second = 0.0f, Gap = 0.0f;
    };
    const auto Measure = [&](float Pan, float Hair, float Cloth, float Breath, float Heart = 0.0f)
    {
        Wave->SetMix(Pan, Hair, Cloth, Breath, Heart);
        FWindow Window;
        constexpr int32 BlockSize = 1024;
        float Buffer[BlockSize];
        for (int32 Block = 0; Block < 40; ++Block)
        {
            if (Generator->GetNextBuffer(Buffer, BlockSize) != BlockSize)
            {
                AddError(TEXT("Procedural stereo buffer was incomplete"));
                return Window;
            }
            for (int32 I = 0; I < BlockSize; I += 2)
            {
                const float L = Buffer[I], R = Buffer[I + 1];
                if (!FMath::IsFinite(L) || !FMath::IsFinite(R))
                {
                    AddError(TEXT("Non-finite sample in ASMR output"));
                    return Window;
                }
                const float Peak = FMath::Max(FMath::Abs(L), FMath::Abs(R));
                Window.Peak = FMath::Max(Window.Peak, Peak);
                // The first ~850 ms contain both pulses and the quiet intervals around them.
                if (Block < 8) { Window.First = FMath::Max(Window.First, Peak); }
                else if (Block >= 11 && Block < 20) { Window.Second = FMath::Max(Window.Second, Peak); }
                else { Window.Gap = FMath::Max(Window.Gap, Peak); }
                if (Block < 10) { continue; } // Exclude the smooth transition from the energy measurement.
                Window.Left += L * L;
                Window.Right += R * R;
                if (I >= 2) { Window.Difference += FMath::Square(L - Buffer[I - 2]) + FMath::Square(R - Buffer[I - 1]); }
            }
        }
        return Window;
    };
    const auto Brush = Measure(-1.0f, 1.0f, 0.0f, 0.0f);
    const auto Fabric = Measure(1.0f, 0.0f, 1.0f, 0.0f);
    const auto Air = Measure(0.0f, 0.0f, 0.0f, 1.0f);
    TestTrue(TEXT("Brush follows the left ear without silencing the far ear"),
        Brush.Left > 2.0 * Brush.Right && Brush.Right > 0.5);
    TestTrue(TEXT("Fabric follows the right ear without silencing the far ear"),
        Fabric.Right > 2.0 * Fabric.Left && Fabric.Left > 0.5);
    TestTrue(TEXT("Central breath remains balanced and audible"),
        Air.Left > 1.0 && FMath::Abs(Air.Left - Air.Right) < 0.01 * Air.Left);
    TestTrue(TEXT("Strands have more fine detail than cloth"),
        Brush.Difference * (Fabric.Left + Fabric.Right) > 1.35 * Fabric.Difference * (Brush.Left + Brush.Right));
    const auto Mixed = Measure(2.0f, 1.6f, 1.4f, 1.2f, 1.0f);
    TestTrue(TEXT("Simultaneous gestures leave headroom"), Mixed.Peak > 0.1f && Mixed.Peak < 0.90f);
    const auto Released = Measure(-1.0f, 0.0f, 0.0f, 0.0f);
    TestTrue(TEXT("The tails decay to silence"), Released.Left + Released.Right < 1.e-7);
    const auto Pulse = Measure(0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    TestTrue(TEXT("The isolated heartbeat has a soft onset and a quieter second beat"),
        Pulse.First > 0.05f && Pulse.First < 0.16f && Pulse.Second > 0.025f && Pulse.Second < Pulse.First);
    TestTrue(TEXT("Both ears hear the centered beat with silence in the gaps"),
        Pulse.Gap < 0.0001f && Pulse.Left > 0.1 && FMath::Abs(Pulse.Left - Pulse.Right) < 0.01 * Pulse.Left);
    const auto NoPulse = Measure(0.0f, 0.0f, 0.0f, 0.0f);
    TestTrue(TEXT("The four-parameter mix leaves no heartbeat behind"), NoPulse.Peak < 0.0001f);

    FPillowASMRTrack Track;
    for (int32 Frame = 0; Frame < 300; ++Frame)
    {
        const float T = Frame / 30.0f;
        const auto Swell = [T](float Start, float Peak, float End)
        {
            return FMath::SmoothStep(Start, Peak, T) - FMath::SmoothStep(Peak, End, T);
        };
        const float Hair = Swell(0.45f, 0.94f, 1.56f) + 0.87f * Swell(1.93f, 2.31f, 2.98f);
        const float Cloth = Swell(3.22f, 3.86f, 4.44f) + 0.76f * Swell(4.50f, 4.95f, 5.49f);
        const float Breath = Swell(5.83f, 6.88f, 8.11f) + 0.64f * Swell(8.19f, 8.77f, 9.60f);
        const float Pan = -0.78f + 1.52f * FMath::SmoothStep(1.82f, 4.03f, T) - 0.80f * FMath::SmoothStep(7.89f, 9.41f, T);
        Track.AppendFrame(1.0f, Pan, Hair, Cloth, Breath);
    }
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
    IFileManager::Get().MakeDirectory(*Dir, true);
    const FString Output = Dir / TEXT("CompanionASMR.wav");
    TestTrue(TEXT("Offline stereo track contains exactly ten seconds of PCM"),
        Track.Save(Output) && IFileManager::Get().FileSize(*Output) == 44 + 10 * 24000 * 2 * sizeof(int16));
    return true;
}

#endif

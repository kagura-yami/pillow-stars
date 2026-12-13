#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionBreathTest, "PillowStars.Companion.Breath",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionBreathTest::RunTest(const FString& Parameters)
{
    FPillowCompanionBreath Awake(7731), Calm(7731);
    constexpr float Step = 1.0f / 60.0f;
    int32 Cycles = 0, QuietCycles = 0, PreviousRise = 0, Shortest = 1000, Longest = 0;
    int32 PauseFrames = 0, LongestPause = 0, ShoulderLag = 0;
    for (int32 I = 0; I < 42 * 60; ++I)
    {
        const float Before = Awake.Chest;
        const float QuietBefore = Calm.Chest;
        const float BeforeShoulder = Awake.Shoulder;
        Awake.Advance(Step, 0.0f, 0.0f, 0.0f, false);
        Calm.Advance(Step, 1.0f, 0.0f, 0.0f, false);
        if (I == 0) { TestTrue(TEXT("Start at a neutral chest pose"), FMath::Abs(Awake.Chest) < 0.01f); }
        if (I == 60) { TestTrue(TEXT("The first breath is already visible"), Awake.Chest > 0.40f); }
        if (Before < 0 && Awake.Chest >= 0)
        {
            if (Cycles > 0)
            {
                Shortest = FMath::Min(Shortest, I - PreviousRise);
                Longest = FMath::Max(Longest, I - PreviousRise);
            }
            ++Cycles;
            PreviousRise = I;
        }
        if (QuietBefore < 0 && Calm.Chest >= 0) { ++QuietCycles; }
        if (BeforeShoulder < 0 && Awake.Shoulder >= 0) { ShoulderLag = I - PreviousRise; }
        PauseFrames = Awake.Chest < -0.78f && FMath::Abs(Awake.Chest - Before) < 0.001f ? PauseFrames + 1 : 0;
        LongestPause = FMath::Max(LongestPause, PauseFrames);
    }
    TestTrue(TEXT("Each breath can have a different duration"), Cycles >= 7 && Longest - Shortest > 12);
    TestTrue(TEXT("Settling lengthens the silent cycle"), QuietCycles + 1 < Cycles && QuietCycles > 3);
    TestTrue(TEXT("The shoulders trail the ribs and both can settle"), ShoulderLag >= 5 && ShoulderLag <= 18 && LongestPause > 12);

    // Sample the same 30-second performance at desktop and headset rates.
    FPillowCompanionBreath Runs[] = {FPillowCompanionBreath(7731), FPillowCompanionBreath(7731), FPillowCompanionBreath(7731)};
    float LargestDeviation = 0.0f;
    constexpr int32 Frames = 30 * 30;
    float Samples[Frames];
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        for (int32 Substeps = 1; Substeps <= 3; ++Substeps)
        {
            auto& Run = Runs[Substeps - 1];
            const float Dt = 1.0f / (30 * Substeps);
            for (int32 Sub = 0; Sub < Substeps; ++Sub)
            {
                const float Time = (Frame * Substeps + Sub) * Dt;
                const float Yawn = Time >= 6.0f && Time < 9.6f ? (Time - 6.0f) / 3.6f : 0.0f;
                Run.Advance(Dt, Time >= 12.0f ? 1.0f : 0.0f, Yawn, 1.0f, Time >= 15.0f && Time < 26.0f);
            }
            LargestDeviation = FMath::Max3(LargestDeviation, FMath::Abs(Run.Chest - Runs[0].Chest),
                FMath::Abs(Run.Shoulder - Runs[0].Shoulder));
        }
        Samples[Frame] = Runs[0].Chest;
    }
    TestTrue(FString::Printf(TEXT("30/60/90 Hz traces agree through yawning, sleep and muting (%.3f)"), LargestDeviation),
        LargestDeviation < 0.07f);
    const auto At = [&Samples](float Seconds) { return Samples[FMath::RoundToInt(Seconds * 30.0f) - 1]; };
    TestTrue(TEXT("A yawn opens the chest and releases with the mouth"), At(7.8f) > 0.80f && At(9.1f) < -0.40f);
    TestTrue(TEXT("Both breaths follow the sleep sound after it fades in"),
        At(16.2f) > 0.25f && At(17.9f) < -0.30f && At(19.4f) > 0.25f && At(21.1f) < -0.30f);
    const float Held = Awake.Chest;
    Awake.Advance(0.0f, 1.0f, 0.5f, 1.0f, true);
    TestEqual(TEXT("A paused frame holds the chest"), Awake.Chest, Held);
    Awake.Advance(0.8f, 1.0f, 0.5f, 1.0f, true);
    TestTrue(TEXT("A hitch cannot lurch the pose"), FMath::Abs(Awake.Chest - Held) < 0.12f);
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsSocialSignals.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsSocialSignalsTest, "PillowStars.Companion.SocialSignals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsSocialSignalsTest::RunTest(const FString& Parameters)
{
    const FVector Eye(112.0, -345.0, 168.0);
    const FVector Front = FRotator(0.0, 62.0, 0.0).Vector();
    const FVector Right = FVector::UpVector.Cross(Front);
    const auto Nod = EPillowSocialSignal::Nod;
    const auto Wave = EPillowSocialSignal::Wave;
    const auto None = EPillowSocialSignal::None;
    for (const int32 Rate : {30, 72, 90})
    {
        const double Unit = Rate == 30 ? 2.0 : 1.0;
        const float Step = 1.0f / Rate;
        const FVector Head = Eye + Unit * (Front * 140.0 + FVector::UpVector * (Rate == 72 ? 30.0 : -55.0));
        const FRotator Look = (Head - Eye).Rotation();
        const auto Palm = [&](double Lateral, double Height = -8.0, double Depth = 35.0)
        {
            return Eye + Unit * (Front * Depth + Right * Lateral + FVector::UpVector * Height);
        };
        const auto Bow = [&](double Angle) { return FRotator(Look.Pitch - Angle, Look.Yaw, 0.0).Vector(); };
        FPillowSocialSignals Signals;
        const auto Swing = [&](bool bLeft, double Height, double Depth, bool bEnabled)
        {
            int32 Count = 0;
            for (int32 Frame = 0; Frame < Rate; ++Frame)
            {
                const double Offset = 12.0 * FMath::Sin(4.0 * UE_DOUBLE_PI * Frame / Rate);
                TOptional<FVector> Left, RightHand;
                if (bLeft) { Left = Palm(-25.0 + Offset, Height, Depth); }
                else { RightHand = Palm(25.0 + Offset, Height, Depth); }
                Count += Signals.Advance(Step, Eye, Bow(0.0), Head, Unit, Left, RightHand, bEnabled) == Wave;
            }
            return Count;
        };
        TestEqual(TEXT("One raised left hand wave"), Swing(true, -8.0, 35.0, true), 1);
        TestEqual(TEXT("The other hand shares the wave cooldown"), Swing(false, -8.0, 35.0, true), 0);
        for (int32 Frame = 0; Frame < 3 * Rate; ++Frame)
        {
            Signals.Advance(Step, Eye, Bow(0.0), Head, Unit, {}, {});
        }
        TestEqual(TEXT("The right hand works after the cooldown"), Swing(false, 5.0, 36.0, true), 1);
        Signals.Reset();
        TestEqual(TEXT("Reaching across the lap is not a wave"), Swing(false, -38.0, 36.0, true), 0);
        TestEqual(TEXT("Adjusting the headset is not a wave"), Swing(false, 0.0, 8.0, true), 0);
        TestEqual(TEXT("Blocked hand input cannot wave"), Swing(true, 0.0, 36.0, false), 0);

        const auto Tilt = [&](double Amplitude, double Cycles, double Duration)
        {
            int32 Count = 0;
            const int32 Frames = FMath::RoundToInt(Duration * Rate);
            for (int32 Frame = 0; Frame <= Frames; ++Frame)
            {
                const double Angle = Amplitude * 0.5 * (1.0 - FMath::Cos(2.0 * UE_DOUBLE_PI * Cycles * Frame / Frames));
                Count += Signals.Advance(Step, Eye, Bow(Angle), Head, Unit, {}, {}, false) == Nod;
            }
            return Count;
        };
        Signals.Reset();
        TestEqual(TEXT("A fresh wave starts an exchange"), Swing(false, -8.0, 35.0, true), 1);
        TestEqual(TEXT("Two nods can answer the greeting during the wave cooldown"), Tilt(12.0, 2.0, 1.2), 1);
        TestEqual(TEXT("Continued nods do not repeat the reply"), Tilt(12.0, 2.0, 1.2), 0);
        TestEqual(TEXT("Nod cooldown does not block a new wave"), Swing(false, -8.0, 35.0, true), 1);
        Signals.Reset();
        for (int32 Frame = 0; Frame < FMath::RoundToInt(0.4 * Rate); ++Frame)
        {
            Signals.Advance(Step, Eye, Bow(0.0), Head, Unit, {}, {});
        }
        TestEqual(TEXT("Reading the prompt before nodding does not truncate the first nod"), Tilt(12.0, 2.0, 1.2), 1);
        Signals.Reset();
        TestEqual(TEXT("Looking down and up once is not a reply"), Tilt(12.0, 1.0, 0.6), 0);
        Signals.Advance(0.25f, Eye, Bow(0.0), Head, Unit, {}, {});
        TestEqual(TEXT("A tracking gap separates single nods"), Tilt(12.0, 1.0, 0.6), 0);
        Signals.Reset();
        TestEqual(TEXT("Small head drift stays quiet"), Tilt(3.0, 4.0, 2.0), 0);
        TestEqual(TEXT("Slow changes in gaze stay quiet"), Tilt(13.0, 2.0, 6.0), 0);
    }

    // A single trajectory interrupted at its midpoint cannot be stitched across hands or tracking gaps.
    for (int32 Mode = 0; Mode < 8; ++Mode)
    {
        FPillowSocialSignals Signals;
        bool bTriggered = false;
        for (int32 Frame = 0; Frame <= 45; ++Frame)
        {
            TOptional<FVector> Left, RightHand;
            const double Swing = 12.0 * FMath::Cos(UE_DOUBLE_PI * Frame / 15.0);
            const FVector Palm = Eye + 35.0 * Front + (24.0 + Swing) * Right;
            if (Mode == 0 && Frame > 22) { Left = Palm; }
            else if (Mode != 1 || Frame != 22) { RightHand = Palm; }
            const FVector Head = Eye + (Mode == 2 ? 410.0 : Mode == 3 ? 55.0 : 150.0) * Front;
            const FVector Gaze = Mode == 4 || (Mode == 5 && Frame == 22) ? Right : Front;
            if (Mode == 6 && Frame == 22) { RightHand = Palm - 48.0 * Right; }
            if (Mode == 7 && Frame == 22) { Signals.Reset(); }
            bTriggered |= Signals.Advance(1.0f / 60.0f, Eye, Gaze, Head, 1.0, Left, RightHand) != None;
        }
        TestFalse(FString::Printf(TEXT("Reject broken or misdirected wave %d"), Mode), bTriggered);
    }
    return true;
}

#endif

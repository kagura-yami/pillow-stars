#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBedtime.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCustomTimerTest, "PillowStars.Desktop.CustomTimer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCustomTimerTest::RunTest(const FString& Parameters)
{
    constexpr float Tolerance = 1.e-6f;
    FPillowTimerDraft Draft;
    TestTrue(TEXT("A new draft uses 45 minutes and the standard fade"), Draft.Minutes == 45 && Draft.FadeMinutes == 0);
    Draft.SetDurationFraction(-0.1f);
    TestEqual(TEXT("Dragging past the left edge cannot turn off the timer"), Draft.Minutes, 1);
    Draft.SetDurationFraction(1.1f);
    Draft.SetFadeFraction(1.1f);
    TestTrue(TEXT("Dragging past the right edges selects both maxima"), Draft.Minutes == 120 && Draft.FadeMinutes == 10);
    Draft.SetMinutes(5);
    TestTrue(TEXT("Shortening the draft keeps one full minute before a custom fade"),
        Draft.FadeMinutes == 4 && Draft.FadeFraction() == 1.0f);
    Draft.SetMinutes(2);
    TestTrue(TEXT("Shortening to two minutes leaves only the standard fade"),
        Draft.FadeMinutes == 0 && Draft.FadeFraction() == 0.0f && Draft.MaxFadeIndex() == 0);

    // Every detent must map back to the same choice when the panel is redrawn.
    for (int32 Minutes = 1; Minutes <= 120; ++Minutes)
    {
        const float Duration = (Minutes - 1) / 119.0f;
        Draft.SetDurationFraction(Duration);
        const int32 MaxIndex = FMath::Clamp(Minutes - 2, 0, 9);
        if (Draft.Minutes != Minutes || !FMath::IsNearlyEqual(Draft.DurationFraction(), Duration, Tolerance)
            || Draft.MaxFadeIndex() != MaxIndex)
        {
            AddError(FString::Printf(TEXT("Incorrect duration or fade range at %d minutes"), Minutes));
            return false;
        }
        for (int32 Index = 0; Index <= MaxIndex; ++Index)
        {
            const float Fraction = MaxIndex ? static_cast<float>(Index) / MaxIndex : 0.0f;
            Draft.SetFadeFraction(Fraction);
            const int32 Fade = Index ? Index + 1 : 0;
            if (Draft.FadeMinutes != Fade || !FMath::IsNearlyEqual(Draft.FadeFraction(), Fraction, Tolerance))
            {
                AddError(FString::Printf(TEXT("Incorrect fade choice at %d minutes, step %d"), Minutes, Index));
                return false;
            }
        }
    }

    FPillowWindDown WindDown;
    const auto CheckFade = [&](int32 Minutes, int32 Fade, double Seconds)
    {
        WindDown.Configure(Minutes, Fade);
        const double AudioStart = Seconds * 0.6;
        TestTrue(FString::Printf(TEXT("Light leads sound for %d minutes with fade %d"), Minutes, Fade),
            WindDown.FadeMinutes == Fade && WindDown.FadeSeconds == Seconds
            && FMath::IsNearlyEqual(WindDown.AudioStartSeconds(), AudioStart)
            && WindDown.LightGain(Seconds) == 1.0f && WindDown.AudioGain(AudioStart) == 1.0f
            && FMath::IsNearlyEqual(WindDown.LightGain((Seconds + 15.0) * 0.5), 0.5f, Tolerance)
            && FMath::IsNearlyEqual(WindDown.AudioGain(AudioStart * 0.5), 0.7f, Tolerance)
            && WindDown.LightGain(15.0) == 0.0f && WindDown.LightGain(15.5) > 0.0f
            && FMath::IsNearlyEqual(WindDown.AudioGain(0.0), 0.4f, Tolerance));
        float LastLight = 1.0f;
        float LastAudio = 1.0f;
        for (int32 Tick = static_cast<int32>(Seconds * 10); Tick >= 0; --Tick)
        {
            const double Left = Tick / 10.0;
            const float Light = WindDown.LightGain(Left);
            const float Audio = WindDown.AudioGain(Left);
            if (!(Light >= 0.0f && Light <= LastLight && Audio >= 0.4f && Audio <= LastAudio))
            {
                AddError(FString::Printf(TEXT("Gain reversed or left its range at %.1f seconds, fade %d"), Left, Fade));
                return;
            }
            LastLight = Light;
            LastAudio = Audio;
        }
    };
    CheckFade(1, 0, 60.0);
    CheckFade(45, 0, 75.0);
    TestTrue(TEXT("Both gains hold until the next tenth of a second"),
        WindDown.LightGain(30.09) == WindDown.LightGain(30.0)
        && WindDown.AudioGain(30.09) == WindDown.AudioGain(30.0)
        && WindDown.LightGain(30.0) > WindDown.LightGain(29.99)
        && WindDown.AudioGain(30.0) > WindDown.AudioGain(29.99));
    for (int32 Fade = 2; Fade <= 10; ++Fade) { CheckFade(Fade + 1, Fade, Fade * 60.0); }

    WindDown.Configure(5, 5);
    TestTrue(TEXT("An invalid full-duration fade falls back to the standard curve"),
        WindDown.FadeMinutes == 0 && WindDown.FadeSeconds == 75.0);
    WindDown.Configure(120, 10);
    WindDown.ExtendAt(790.0);
    TestEqual(TEXT("Adding time before the fade preserves its full duration"), WindDown.FadeSeconds, 600.0);
    TestEqual(TEXT("An early extension keeps full light"), WindDown.LightGain(600.0), 1.0f);
    TestEqual(TEXT("An early extension keeps full gain"), WindDown.AudioGain(600.0), 1.0f);

    // Extend inside a ten-minute fade, then repeat after the light has gone out.
    for (const double Left : {121.29, 37.78, 8.69})
    {
        const float Light = WindDown.LightGain(Left);
        const float Audio = WindDown.AudioGain(Left);
        const double Extended = Left + 300.0;
        WindDown.ExtendAt(Left);
        TestTrue(FString::Printf(TEXT("Adding five minutes at %.2f seconds preserves both sampled gains"), Left),
            WindDown.FadeMinutes == 10 && WindDown.FadeSeconds <= Extended
            && FMath::IsNearlyEqual(WindDown.LightGain(Extended), Light, Tolerance)
            && FMath::IsNearlyEqual(WindDown.AudioGain(Extended), Audio, Tolerance)
            && WindDown.LightGain(Extended - 1.0) <= Light && WindDown.AudioGain(Extended - 1.0) <= Audio);
    }
    TestEqual(TEXT("Extending during darkness never relights the sky"), WindDown.LightGain(300.0), 0.0f);
    WindDown.Configure(45, 0);
    TestTrue(TEXT("A fresh timer clears previous attenuation and shortened fade"),
        WindDown.LightGain(75.0) == 1.0f && WindDown.AudioGain(45.0) == 1.0f && WindDown.FadeSeconds == 75.0);
    return true;
}

#endif

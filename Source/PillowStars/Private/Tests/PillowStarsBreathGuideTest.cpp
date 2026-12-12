#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBreathGuide.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBreathGuideTest, "PillowStars.Desktop.BreathGuide",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBreathGuideTest::RunTest(const FString& Parameters)
{
    using namespace PillowStarsBreath;
    TestTrue(TEXT("The guide is transparent before and at the first frame"),
        Sample(-1.0).Opacity == 0.0f && Sample(0.0).Opacity == 0.0f);
    for (int32 Cycle = 0; Cycle < 6; ++Cycle)
    {
        const double Start = Cycle * 10.0;
        const FCue In = Sample(Start + 2.0);
        const FCue Turn = Sample(Start + 4.0);
        const FCue Out = Sample(Start + 7.0);
        TestTrue(TEXT("The lamp inhales for four seconds and exhales immediately at the peak"),
            Sample(Start).bInhale && Sample(Start).Expansion == 0.0f && In.bInhale && In.Expansion == 0.5f
            && Sample(Start + 3.99).bInhale && !Turn.bInhale && Turn.Expansion == 1.0f
            && !Out.bInhale && Out.Expansion == 0.5f && !Sample(Start + 9.99).bInhale);
        TestTrue(TEXT("The moving point covers one orbit per breath"),
            In.CycleFraction == 0.2f && Turn.CycleFraction == 0.4f && Out.CycleFraction == 0.7f);
        TestTrue(TEXT("The radius stays continuous through the peak and the cycle boundary"),
            FMath::IsNearlyEqual(Sample(Start + 3.999).Expansion, Sample(Start + 4.001).Expansion, 0.00001f)
            && Sample(Start + 9.999).Expansion < 0.00001f);
    }
    TestTrue(TEXT("The envelope enters gently and fades out on the sixth exhale without a seventh inhale"),
        FMath::IsNearlyEqual(Sample(0.4).Opacity, 0.5f) && Sample(58.0).Opacity == 1.0f
        && Sample(59.0).Opacity == 0.5f && Sample(60.0).Opacity == 0.0f && Sample(62.0).Opacity == 0.0f);
    return true;
}

#endif

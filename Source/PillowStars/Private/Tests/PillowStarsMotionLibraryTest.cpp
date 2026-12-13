#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsMotionLibrary.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsMotionLibraryTest, "PillowStars.Companion.MotionLibrary",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsMotionLibraryTest::RunTest(const FString& Parameters)
{
    using namespace PillowMotion;
    bool bBrake = BrakingSpeed(-1.0, 80.0) == 0.0 && BrakingSpeed(45.0, 80.0) == 80.0;
    bool bSit = SitDown(0).Travel == 0.0 && SitDown(1).Drop == 1.0;
    bool bTransfer = true;
    for (int32 SampleIndex = 1; SampleIndex <= 600; ++SampleIndex)
    {
        const float T = SampleIndex / 600.0f;
        const float Previous = (SampleIndex - 1) / 600.0f;
        bBrake &= BrakingSpeed(43.0 * T, 80.0) >= BrakingSpeed(43.0 * Previous, 80.0);
        const FSeatSample A = SitDown(Previous), B = SitDown(T);
        bSit &= B.Travel >= A.Travel && B.Drop >= A.Drop && B.Lean >= 0.0 && B.Lean < 30.0;
        for (int32 Segment = 0; Segment < 3; ++Segment)
        {
            const FBedSample Before = BedTransfer(Previous, Segment == 0, Segment == 2);
            const FBedSample After = BedTransfer(T, Segment == 0, Segment == 2);
            const float Delta = After.ClipPhase - Before.ClipPhase;
            bTransfer &= Delta > 0.0f && Delta < 1.5f / 600.0f && FMath::Abs(After.ShoulderLead) < 12.0
                && (SampleIndex != 1 || (Before.ClipPhase == 0 && Before.ShoulderLead == 0.0))
                && (SampleIndex != 600 || (After.ClipPhase == 1 && After.ShoulderLead == 0.0));
        }
    }
    TestTrue(TEXT("Braking reaches a full stop without a second push"), bBrake);
    TestTrue(TEXT("Hips recede before descending without rebounding"), bSit
        && SitDown(0.25).Travel > 0.22 && SitDown(0.25).Drop < 0.06);
    TestTrue(TEXT("Hands counterbalance separately and relax at seat contact"),
        SitDown(0.5).Reach[0] > SitDown(0.5).Reach[1] + 0.08 && SitDown(1).Reach[1] == 0.0);
    TestTrue(TEXT("All three bed paths reverse continuously and release both endpoints"), bTransfer);
    TestTrue(TEXT("The shoulder leads the pelvis, with less twist toward prone"),
        BedTransfer(0.5f, false, false).ShoulderLead > 8.0 && BedTransfer(0.5f, false, true).ShoulderLead < 6.0);
    return true;
}
#endif

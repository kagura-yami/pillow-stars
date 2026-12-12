#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBodyPhysics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBodyPhysicsTest, "PillowStars.Companion.BodyPhysics",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBodyPhysicsTest::RunTest(const FString& Parameters)
{
    constexpr double FrameTime = 1.0 / 60.0;
    constexpr double SeatedLimit = 42.0;
    constexpr double EyeRadius = 7.0;
    const FVector Pivot = FVector::ZeroVector;
    const FPillowBodySphere Head{FVector(0.0, 0.0, 60.0), 16.0};
    const FPillowBodySphere Seated[] = {Head};
    const auto Angle = [](const FQuat& Rotation)
    {
        return FMath::RadiansToDegrees(Rotation.AngularDistance(FQuat::Identity));
    };
    const auto RotateCenter = [&](const FPillowBodySphere& Body, const FQuat& Rotation)
    {
        return Pivot + Rotation.RotateVector(Body.Center - Pivot);
    };

    FPillowStarsBodyPhysics Physics;
    FPillowBodyProbe Eye{FVector(38.0, 0.0, 60.0), EyeRadius};
    const auto AdvanceSeat = [&]
    {
        return Physics.Advance(FrameTime, Pivot, Seated, Eye, false, SeatedLimit);
    };
    TestTrue(TEXT("A clear initial view leaves the seated companion at rest"), AdvanceSeat().IsIdentity());

    Eye.Center.X = -4.0;
    const FQuat Deflection = AdvanceSeat();
    const FVector DisplacedHead = RotateCenter(Head, Deflection);
    const double Clearance = Head.Radius + EyeRadius;
    TestTrue(TEXT("A headset crossing in one frame pushes the head along the approach and clears the headset"),
        DisplacedHead.X < Eye.Center.X && FVector::Dist(DisplacedHead, Eye.Center) >= Clearance - 0.4);
    TestTrue(TEXT("The head bends about its fixed seat pivot within the seated limit"),
        FMath::IsNearlyEqual(FVector::Dist(DisplacedHead, Pivot), FVector::Dist(Head.Center, Pivot), 0.01)
        && DisplacedHead.Z < Head.Center.Z - 1.0 && Angle(Deflection) <= SeatedLimit + 0.01);

    double MinimumClearance = TNumericLimits<double>::Max();
    FQuat Held = Deflection;
    for (int32 Frame = 0; Frame < 36; ++Frame)
    {
        Held = AdvanceSeat();
        MinimumClearance = FMath::Min(MinimumClearance, FVector::Dist(RotateCenter(Head, Held), Eye.Center));
    }
    TestTrue(FString::Printf(TEXT("A stationary nearby headset maintains %.2f cm of separation"), MinimumClearance),
        MinimumClearance >= Clearance - 0.4);

    // Leaving tracking briefly should discard the sweep, while preserving the rendered pose on the return frame.
    Physics.ResetViewHistory();
    const FPillowBodyProbe ClearEye{FVector(65.0, 0.0, 60.0), EyeRadius};
    TestTrue(TEXT("Discarding old tracking samples leaves the current physical pose intact"),
        Physics.Advance(0.0, Pivot, Seated, ClearEye, false, SeatedLimit).Equals(Held, 0.0001));

    Eye.Center.X = 65.0;
    FQuat Returning = AdvanceSeat();
    TestTrue(TEXT("After the viewer backs away the head eases out of its contact pose"),
        Angle(Returning) >= Angle(Held) * 0.25);
    for (int32 Frame = 0; Frame < 90; ++Frame)
    {
        Returning = AdvanceSeat();
    }
    TestTrue(TEXT("The head settles back at the original pose after release"), Angle(Returning) < 0.3);

    Eye.Center.X = -4.0;
    TestTrue(TEXT("Crossing into the resting head keeps contact on the entry side"),
        RotateCenter(Head, AdvanceSeat()).X < Eye.Center.X);
    Eye.Center.X = -(Clearance + 11.0);
    for (int32 Frame = 0; Frame < 90; ++Frame)
    {
        Returning = AdvanceSeat();
    }
    TestTrue(TEXT("Continuing out past the opposite side releases the head instead of trapping the retreat"),
        Angle(Returning) < 0.3 && FVector::Dist(RotateCenter(Head, Returning), Eye.Center) >= Clearance);

    Physics.Reset();
    double OutsideCrouchAngle = 0.0;
    Eye.Center.X = Clearance + 4.0;
    for (int32 Frame = 0; Frame <= 36; ++Frame)
    {
        Eye.Center.Z = Head.Center.Z + FMath::Lerp(45.0, -45.0, static_cast<double>(Frame) / 36.0);
        OutsideCrouchAngle = FMath::Max(OutsideCrouchAngle, Angle(AdvanceSeat()));
    }
    TestTrue(TEXT("Crouching within view but outside the contact shell does not move the companion"), OutsideCrouchAngle < 0.01);

    Eye.Center.Z = Head.Center.Z;
    Eye.Center.X = -4.0;
    AdvanceSeat();
    Physics.Reset();
    Eye.Center.X = 38.0;
    TestTrue(TEXT("Resetting after tracking loss consumes no stale probe sweep or pressure"), AdvanceSeat().IsIdentity());

    FPillowStarsBodyPhysics GrazingPhysics;
    FQuat PreviousGrazing = FQuat::Identity;
    FVector PreviousRetreat = FVector::ZeroVector;
    double MaxGrazingStep = 0.0;
    double MinRetreatAlignment = 1.0;
    FPillowBodyProbe GrazingEye{FVector::ZeroVector, EyeRadius};
    for (int32 Frame = 0; Frame <= 90; ++Frame)
    {
        // Nearly collinear with the head lever. Sub-centimeter changes can move the
        // cheapest discrete escape direction to either side of the head.
        GrazingEye.Center = FVector(Frame % 2 == 0 ? 0.11 : -0.11,
            0.17 * FMath::Sin(0.19 * Frame), FMath::Lerp(90.0, 79.0, FMath::Min(Frame / 50.0, 1.0)));
        const double Step = Frame % 3 == 0 ? 0.011 : (Frame % 3 == 1 ? 0.024 : 0.016);
        const FQuat Pose = GrazingPhysics.Advance(Step, Pivot, Seated, GrazingEye, false, SeatedLimit);
        const FVector Retreat = RotateCenter(Head, Pose) - Head.Center;
        MaxGrazingStep = FMath::Max(MaxGrazingStep, FMath::RadiansToDegrees(PreviousGrazing.AngularDistance(Pose)));
        if (Retreat.SizeSquared2D() > 9.0 && PreviousRetreat.SizeSquared2D() > 9.0)
        {
            MinRetreatAlignment = FMath::Min(MinRetreatAlignment,
                Retreat.GetSafeNormal2D() | PreviousRetreat.GetSafeNormal2D());
        }
        PreviousGrazing = Pose;
        PreviousRetreat = Retreat;
    }
    TestTrue(FString::Printf(TEXT("Slow irregular grazing moves at most %.2f degrees per frame with no side flip"), MaxGrazingStep),
        MaxGrazingStep < 3.0 && MinRetreatAlignment > 0.85);
    TestTrue(TEXT("Smoothing a grazing encounter still clears the viewer at rest"),
        FVector::Dist(RotateCenter(Head, PreviousGrazing), GrazingEye.Center) >= Clearance - 0.5);

    FPillowStarsBodyPhysics NeckOnly;
    const FPillowBodyProbe CenteredAbove{Head.Center + FVector(0.0, 0.0, Clearance - 4.0), EyeRadius};
    TestTrue(TEXT("An optional neck solve can leave a singular contact for the outer body constraint"),
        NeckOnly.Advance(FrameTime, FVector(0.0, 0.0, 47.0), Seated, CenteredAbove, false, 14.0, false).IsIdentity());

    const FPillowBodySphere Resting[] = {{FVector(44.0, 0.0, 18.0), Head.Radius}};
    Physics.Reset();
    Eye.Center = Resting[0].Center + FVector(0.0, 33.0, 0.0);
    Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 25.0);
    Eye.Center.Y = 7.0;
    const FQuat Yaw = Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 25.0);
    const FVector RestingHead = RotateCenter(Resting[0], Yaw);
    TestTrue(TEXT("The lying reaction yields sideways and keeps the head at pillow height"),
        Angle(Yaw) > 3.0 && Angle(Yaw) <= 25.01 && RestingHead.Y < 0.0
        && FMath::IsNearlyEqual(RestingHead.Z, Resting[0].Center.Z, 0.01));

    Physics.Reset();
    const FQuat LimitedYaw = Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 7.0);
    TestTrue(TEXT("An impossible overlap still respects the tighter sleeping limit"),
        Angle(LimitedYaw) > 0.5 && Angle(LimitedYaw) <= 7.01);

    const FVector SpinePivot(0.0, 0.0, 12.0);
    const FVector NeckPivot(0.0, 0.0, 47.0);
    const FPillowBodySphere Chest{FVector(0.0, 0.0, 30.0), 17.0};
    const FPillowBodyProbe ForeheadPress[] = {{Head.Center + FVector(15.0, 0.0, 0.0), 4.0}};
    const FPillowBodyProbe ChestPress[] = {{Chest.Center + FVector(16.0, 0.0, 0.0), 4.0}};
    FPillowStarsHandPressure HandPressure;
    const auto AdvanceHands = [&](double Step, TConstArrayView<FPillowBodyProbe> Hands)
    {
        return HandPressure.Advance(Step, SpinePivot, NeckPivot, Head, Chest, Hands, false);
    };

    const FPillowHandDeflection FirstTouch = AdvanceHands(FrameTime, ForeheadPress);
    FPillowHandDeflection ForeheadYield = FirstTouch;
    for (int32 Frame = 1; Frame < 18; ++Frame)
    {
        ForeheadYield = AdvanceHands(FrameTime, ForeheadPress);
    }
    const FVector NeckDeflectedHead = NeckPivot + ForeheadYield.Neck.RotateVector(Head.Center - NeckPivot);
    TestTrue(TEXT("A steady forehead press bends the neck first and transfers some force to the spine"),
        NeckDeflectedHead.X < -0.2 && Angle(ForeheadYield.Neck) > Angle(ForeheadYield.Spine)
        && Angle(ForeheadYield.Spine) > 0.02 && Angle(FirstTouch.Neck) < Angle(ForeheadYield.Neck));
    AddInfo(FString::Printf(TEXT("Forehead held for 0.30 s: neck %.2f degrees, spine %.2f degrees"),
        Angle(ForeheadYield.Neck), Angle(ForeheadYield.Spine)));

    FPillowHandDeflection Released = AdvanceHands(FrameTime, {});
    TestFalse(TEXT("Hand pressure continues settling when the hand leaves"), HandPressure.IsSettled());
    TestTrue(TEXT("Removing forehead pressure preserves joint momentum beyond the first frame"),
        Angle(Released.Neck) > Angle(ForeheadYield.Neck) * 0.65);
    for (int32 Frame = 1; Frame < 90; ++Frame)
    {
        Released = AdvanceHands(FrameTime, {});
    }
    TestTrue(TEXT("Both compliant joints return to the authored posture after release"),
        Angle(Released.Neck) < 0.2 && Angle(Released.Spine) < 0.2);

    const FPillowBodyProbe DistantHand[] = {{Head.Center + FVector(100.0, 0.0, 0.0), 4.0}};
    for (int32 Frame = 0; Frame < 240 && !HandPressure.IsSettled(); ++Frame)
    {
        AdvanceHands(FrameTime, DistantHand);
    }
    const FPillowHandDeflection Rested = AdvanceHands(FrameTime, DistantHand);
    TestTrue(TEXT("Tracked hands out of reach allow both joints to sleep at identity"),
        HandPressure.IsSettled() && Rested.Spine.IsIdentity(UE_SMALL_NUMBER) && Rested.Neck.IsIdentity(UE_SMALL_NUMBER));
    const FPillowHandDeflection Renewed = AdvanceHands(FrameTime, ForeheadPress);
    TestTrue(TEXT("A new contact wakes the joints immediately"), !HandPressure.IsSettled() && Angle(Renewed.Neck) > 0.0);

    HandPressure.Reset();
    FPillowHandDeflection ChestYield;
    for (int32 Frame = 0; Frame < 18; ++Frame)
    {
        ChestYield = AdvanceHands(FrameTime, ChestPress);
    }
    const FVector DeflectedChest = SpinePivot + ChestYield.Spine.RotateVector(Chest.Center - SpinePivot);
    TestTrue(TEXT("A press on the chest moves the spine without an independent neck bend"),
        DeflectedChest.X < -0.15 && ChestYield.Neck.IsIdentity());
    AddInfo(FString::Printf(TEXT("Chest held for 0.30 s: torso displacement %.2f cm, neck %.2f degrees"),
        FVector::Dist(DeflectedChest, Chest.Center), Angle(ChestYield.Neck)));

    const FPillowBodyProbe OpposingHands[] = {ForeheadPress[0], {Head.Center - FVector(15.0, 0.0, 0.0), 4.0}};
    HandPressure.Reset();
    FPillowHandDeflection Balanced;
    for (int32 Frame = 0; Frame < 18; ++Frame)
    {
        Balanced = AdvanceHands(FrameTime, OpposingHands);
    }
    TestTrue(TEXT("Equal opposing hand pressures reach a balanced pose"),
        Angle(Balanced.Neck) < 0.1 && Angle(Balanced.Spine) < 0.1);

    FPillowStarsHandPressure At30;
    FPillowStarsHandPressure At60;
    double MaximumSampleDifference = 0.0;
    for (int32 Sample = 0; Sample < 24; ++Sample)
    {
        const TConstArrayView<FPillowBodyProbe> Hands = Sample < 9 ? TConstArrayView<FPillowBodyProbe>(ForeheadPress)
            : TConstArrayView<FPillowBodyProbe>();
        const FPillowHandDeflection Slower = At30.Advance(2.0 * FrameTime, SpinePivot, NeckPivot, Head, Chest, Hands, false);
        At60.Advance(FrameTime, SpinePivot, NeckPivot, Head, Chest, Hands, false);
        const FPillowHandDeflection Faster = At60.Advance(FrameTime, SpinePivot, NeckPivot, Head, Chest, Hands, false);
        const double Difference = FMath::Max(Slower.Spine.AngularDistance(Faster.Spine), Slower.Neck.AngularDistance(Faster.Neck));
        MaximumSampleDifference = FMath::Max(MaximumSampleDifference, FMath::RadiansToDegrees(Difference));
    }
    TestTrue(FString::Printf(TEXT("At matched points in a press and release, 30 and 60 FPS differ by at most %.2f degrees"),
        MaximumSampleDifference), MaximumSampleDifference < 0.6);
    AddInfo(FString::Printf(TEXT("Matched 30 and 60 FPS hand-pressure trajectories differ by %.4f degrees"), MaximumSampleDifference));

    HandPressure.Reset();
    const FVector LyingNeck(25.0, 0.0, 18.0);
    const FPillowBodySphere LyingChest{FVector(10.0, 0.0, 18.0), Chest.Radius};
    const FPillowBodyProbe LyingHand[] = {{Resting[0].Center + FVector(0.0, 13.0, 0.0), 4.0}};
    FPillowHandDeflection LyingYield;
    for (int32 Frame = 0; Frame < 18; ++Frame)
    {
        LyingYield = HandPressure.Advance(FrameTime, Pivot, LyingNeck, Resting[0], LyingChest, LyingHand, true);
    }
    const FVector BedHead = LyingYield.Spine.RotateVector(LyingNeck + LyingYield.Neck.RotateVector(Resting[0].Center - LyingNeck));
    TestTrue(TEXT("Hand pressure yields sideways while lying and keeps the head and torso on the mattress"),
        BedHead.Y < -0.15 && FMath::IsNearlyEqual(BedHead.Z, Resting[0].Center.Z, 0.01)
        && LyingYield.Neck.RotateVector(FVector::UpVector).Equals(FVector::UpVector, 0.001)
        && LyingYield.Spine.RotateVector(FVector::UpVector).Equals(FVector::UpVector, 0.001));

    HandPressure.Reset();
    const FPillowHandDeflection Reacquired = AdvanceHands(FrameTime, {});
    TestTrue(TEXT("Reset clears both hand pressure springs before a new tracking sample"),
        Reacquired.Neck.IsIdentity() && Reacquired.Spine.IsIdentity());
    return true;
}

#endif

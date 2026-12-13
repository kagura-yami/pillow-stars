#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBodyPhysics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBodyPhysicsTest, "PillowStars.Companion.BodyPhysics",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBodyPhysicsTest::RunTest(const FString& Parameters)
{
    constexpr double FrameTime = 1.0 / 60.0;
    const FVector Pivot = FVector::ZeroVector;
    const FVector NeckBase(0, 0, 47);
    const FPillowBodySphere Head{FVector(0, 0, 60), 17.0};
    const FPillowBodySphere Ribs[] = {{FVector(0, 0, 28), 15.0}};
    const auto Angle = [](const FQuat& Rotation)
    {
        return FMath::RadiansToDegrees(Rotation.AngularDistance(FQuat::Identity));
    };
    const auto HeadAt = [&](const FPillowJointDeflection& Joints)
    {
        return Joints.Spine.RotateVector(NeckBase + Joints.Neck.RotateVector(Head.Center - NeckBase));
    };
    FPillowStarsBodyPhysics Physics;
    FPillowBodyProbe Eye{FVector(38, 0, 60), 8.0};
    const auto AdvanceSeat = [&]() { return Physics.Advance(FrameTime, Pivot, NeckBase, Head, Ribs, Eye, false); };
    TestTrue(TEXT("Outside the shell the viewer exerts no force"), AdvanceSeat().Spine.IsIdentity());

    Eye.Center.X = 13.0;
    FPillowJointDeflection Held = AdvanceSeat();
    TestTrue(TEXT("A tracking jump starts a finite impulse, never a one-frame tilt"),
        Angle(Held.Spine) < 0.43 && Angle(Held.Neck) < 0.69 && HeadAt(Held).X < 0.0);
    for (int32 Frame = 0; Frame < 60; ++Frame) { Held = AdvanceSeat(); }
    const double Gap = FVector::Dist(HeadAt(Held), Eye.Center);
    TestTrue(FString::Printf(TEXT("A sustained deep contact leaves %.2f cm to the skull centre"), Gap),
        Gap > 19.0 && Angle(Held.Spine) <= 6.01 && Angle(Held.Neck) <= 7.01);

    Physics.ResetViewHistory();
    Eye.Center.X = 55.0;
    const auto Paused = Physics.Advance(0.0, Pivot, NeckBase, Head, Ribs, Eye, false);
    TestTrue(TEXT("Tracking loss holds both joints without integrating an old sweep"),
        Paused.Neck.Equals(Held.Neck, 1.e-6) && Paused.Spine.Equals(Held.Spine, 1.e-6));
    TestTrue(TEXT("Leaving retains the loaded pose through the first release frame"),
        Angle(AdvanceSeat().Spine) > 0.9 * Angle(Held.Spine));
    for (int32 Frame = 0; Frame < 120; ++Frame) { Held = AdvanceSeat(); }
    TestTrue(TEXT("Unloaded joints settle at rest"), Angle(Held.Spine) < 0.03 && Angle(Held.Neck) < 0.03);

    // Check grazing, a centred load with no moment, and a headset passing right through the centre.
    for (int32 Trial = 0; Trial < 3; ++Trial)
    {
        Physics.Reset();
        FPillowJointDeflection Last;
        double MaxDelta = 0.0;
        double MaxTilt = 0.0;
        for (int32 Frame = 0; Frame < 100; ++Frame)
        {
            const double Step = Frame % 3 == 0 ? 0.011 : (Frame % 3 == 1 ? 0.024 : 0.016);
            Eye.Center = Head.Center + (Trial == 0 ? FVector(0.11 * FMath::Cos(double(Frame)), 0.17 * FMath::Sin(double(Frame)), 21.0)
                : (Trial == 1 ? FVector(0, 0, 18.0) : FVector(40.0 - Frame, 0, 0)));
            const auto Pose = Physics.Advance(Step, Pivot, NeckBase, Head, Ribs, Eye, false);
            MaxDelta = FMath::Max(MaxDelta, FMath::RadiansToDegrees(Pose.Spine.AngularDistance(Last.Spine)));
            MaxTilt = FMath::Max(MaxTilt, Angle(Pose.Spine));
            Last = Pose;
        }
        TestTrue(FString::Printf(TEXT("Approach %d: peak %.3f degrees, largest step %.3f"), Trial, MaxTilt, MaxDelta),
            MaxDelta < 0.54 && (Trial < 2 ? MaxTilt < 0.25 : MaxTilt > 1.0 && MaxTilt <= 6.01));
    }

    const auto RunSweep = [&](int32 Rate)
    {
        FPillowStarsBodyPhysics Solver;
        FPillowJointDeflection Pose;
        for (int32 Frame = 0; Frame <= Rate; ++Frame)
        {
            const double T = static_cast<double>(Frame) / Rate;
            const FVector Offset(FMath::Lerp(29.0, 18.0, T), 5.0 * T - 3.0, 0);
            Pose = Solver.Advance(1.0 / Rate, Pivot, NeckBase, Head, Ribs, {Head.Center + Offset, 8}, false);
        }
        return Pose;
    };
    const auto Slow = RunSweep(30), Standard = RunSweep(72), Fast = RunSweep(120);
    TestTrue(TEXT("Same cheek sweep at 30, 72 and 120 Hz ends within a millimetre"),
        FVector::Dist(HeadAt(Slow), HeadAt(Standard)) < 0.1 && FVector::Dist(HeadAt(Standard), HeadAt(Fast)) < 0.1);

    // Fast approach and a near miss use identical speed profiles. Only one is headed for the face.
    for (const bool bDirect : {true, false})
    {
        Physics.Reset();
        double Closest = 100.0, Peak = 0.0;
        for (int32 Frame = 0; Frame <= 32; ++Frame)
        {
            const double Distance = FMath::Lerp(75.0, 12.0, FMath::SmoothStep(0.0, 0.37, Frame * FrameTime));
            Eye.Center = Head.Center + FVector(Distance, bDirect ? 0.0 : 27.0, 0.0);
            Held = AdvanceSeat();
            Closest = FMath::Min(Closest, FVector::Dist(HeadAt(Held), Eye.Center));
            Peak = FMath::Max(Peak, Angle(Held.Spine));
        }
        TestTrue(FString::Printf(TEXT("Rapid approach: closest %.2f cm, peak %.2f degrees"), Closest, Peak),
            bDirect ? (Closest > 15.6 && Peak <= 6.01) : Peak < 0.01);
        if (bDirect)
        {
            const auto Supported = Physics.Advance(FrameTime, Pivot, NeckBase, Head, Ribs, Eye, true);
            TestTrue(TEXT("Entering bed support under load does not snap to a smaller joint limit"),
                FMath::RadiansToDegrees(Supported.Spine.AngularDistance(Held.Spine)) < 0.45
                && FMath::RadiansToDegrees(Supported.Neck.AngularDistance(Held.Neck)) < 0.7);
        }
    }

    const FPillowBodySphere Resting[] = {{FVector(44.0, 0.0, 18.0), Head.Radius}};
    Physics.Reset();
    const FVector OnPillow(31, 0, 18);
    Eye.Center = Resting[0].Center + FVector(0, 13, 0);
    for (int32 Frame = 0; Frame < 60; ++Frame)
    {
        Held = Physics.Advance(FrameTime, Pivot, OnPillow, Resting[0], {}, Eye, true);
    }
    const FVector RestingHead = Held.Spine.RotateVector(OnPillow + Held.Neck.RotateVector(Resting[0].Center - OnPillow));
    TestTrue(TEXT("Lying pressure yields along the pillow without lifting it"),
        RestingHead.Y < -0.2 && FMath::IsNearlyEqual(RestingHead.Z, 18.0, 0.01)
        && Angle(Held.Spine) <= 2.51 && Angle(Held.Neck) <= 3.01);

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

    HandPressure.Reset();
    const FPillowBodyProbe Finger[] = {{Head.Center + FVector(Head.Radius - 0.1, 0, 0), 0.9}};
    FPillowHandDeflection LightTouch;
    for (int32 Frame = 0; Frame < 18; ++Frame) { LightTouch = AdvanceHands(FrameTime, Finger); }
    TestTrue(TEXT("A fingertip pressing one centimetre into the cheek barely moves the torso"),
        Angle(LightTouch.Neck) > 0.1 && Angle(LightTouch.Neck) < 1.6 && Angle(LightTouch.Spine) < 0.6
        && Angle(LightTouch.Neck) < Angle(ForeheadYield.Neck));

    HandPressure.Reset();
    FPillowHandDeflection Last;
    double MaxNeck = 0.0, MaxSpine = 0.0, MaxStep = 0.0;
    for (int32 Frame = 0; Frame < 120; ++Frame)
    {
        // Overlapping hands can contribute four samples on a single cheek. A
        // tracking correction should not snap the head even if they swap sides.
        const FVector Direction(0.0, Frame < 60 ? 1.0 : -1.0, 0.0);
        const FPillowBodyProbe Contacts[] = {
            {Head.Center + Direction * 12.0, 3.2}, {Head.Center + Direction * 11.0, 0.9},
            {Head.Center + Direction * 13.0, 3.2}, {Head.Center + Direction * 12.0, 0.9}
        };
        const FPillowHandDeflection HeldHands = AdvanceHands(FrameTime, Contacts);
        MaxNeck = FMath::Max(MaxNeck, Angle(HeldHands.Neck));
        MaxSpine = FMath::Max(MaxSpine, Angle(HeldHands.Spine));
        MaxStep = FMath::Max(MaxStep, FMath::RadiansToDegrees(FMath::Max(
            Last.Neck.AngularDistance(HeldHands.Neck), Last.Spine.AngularDistance(HeldHands.Spine))));
        Last = HeldHands;
    }
    TestTrue(FString::Printf(TEXT("Overlapping palm and finger loads keep neck %.2f, spine %.2f, step %.2f degrees"),
        MaxNeck, MaxSpine, MaxStep), MaxNeck <= 5.01 && MaxSpine <= 2.21 && MaxStep <= 0.73 && MaxNeck > 1.0);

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

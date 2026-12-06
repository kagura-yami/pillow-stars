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
    FPillowBodyProbe Eye[] = {{FVector(38.0, 0.0, 60.0), EyeRadius}};
    const auto AdvanceSeat = [&]
    {
        return Physics.Advance(FrameTime, Pivot, Seated, Eye, false, SeatedLimit);
    };
    TestTrue(TEXT("A clear initial view leaves the seated companion at rest"), AdvanceSeat().IsIdentity());

    Eye[0].Center.X = -4.0;
    const FQuat Deflection = AdvanceSeat();
    const FVector DisplacedHead = RotateCenter(Head, Deflection);
    const double Clearance = Head.Radius + EyeRadius;
    TestTrue(TEXT("A headset crossing in one frame pushes the head along the approach and clears the headset"),
        DisplacedHead.X < Eye[0].Center.X && FVector::Dist(DisplacedHead, Eye[0].Center) >= Clearance - 0.4);
    TestTrue(TEXT("The head bends about its fixed seat pivot within the seated limit"),
        FMath::IsNearlyEqual(FVector::Dist(DisplacedHead, Pivot), FVector::Dist(Head.Center, Pivot), 0.01)
        && DisplacedHead.Z < Head.Center.Z - 1.0 && Angle(Deflection) <= SeatedLimit + 0.01);

    double MinimumClearance = TNumericLimits<double>::Max();
    FQuat Held = Deflection;
    for (int32 Frame = 0; Frame < 36; ++Frame)
    {
        Held = AdvanceSeat();
        MinimumClearance = FMath::Min(MinimumClearance, FVector::Dist(RotateCenter(Head, Held), Eye[0].Center));
    }
    TestTrue(FString::Printf(TEXT("A stationary nearby headset maintains %.2f cm of separation"), MinimumClearance),
        MinimumClearance >= Clearance - 0.4);

    Eye[0].Center.X = 65.0;
    FQuat Returning = AdvanceSeat();
    TestTrue(TEXT("After the viewer backs away the head eases out of its contact pose"),
        Angle(Returning) >= Angle(Held) * 0.25);
    for (int32 Frame = 0; Frame < 90; ++Frame)
    {
        Returning = AdvanceSeat();
    }
    TestTrue(TEXT("The head settles back at the original pose after release"), Angle(Returning) < 0.3);

    Eye[0].Center.X = -4.0;
    AdvanceSeat();
    Physics.Reset();
    Eye[0].Center.X = 38.0;
    TestTrue(TEXT("Resetting after tracking loss consumes no stale probe sweep or pressure"), AdvanceSeat().IsIdentity());

    const FPillowBodySphere Resting[] = {{FVector(44.0, 0.0, 18.0), Head.Radius}};
    Physics.Reset();
    Eye[0].Center = Resting[0].Center + FVector(0.0, 33.0, 0.0);
    Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 25.0);
    Eye[0].Center.Y = 7.0;
    const FQuat Yaw = Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 25.0);
    const FVector RestingHead = RotateCenter(Resting[0], Yaw);
    TestTrue(TEXT("The lying reaction yields sideways and keeps the head at pillow height"),
        Angle(Yaw) > 3.0 && Angle(Yaw) <= 25.01 && RestingHead.Y < 0.0
        && FMath::IsNearlyEqual(RestingHead.Z, Resting[0].Center.Z, 0.01));

    Physics.Reset();
    const FQuat LimitedYaw = Physics.Advance(FrameTime, Pivot, Resting, Eye, true, 7.0);
    TestTrue(TEXT("An impossible overlap still respects the tighter sleeping limit"),
        Angle(LimitedYaw) > 0.5 && Angle(LimitedYaw) <= 7.01);

    const FVector Slide = ResolvePlanarViewOverlap(Pivot, LimitedYaw, Resting, Eye[0], FVector2D(-28.0, -16.0),
        FVector2D(28.0, 5.0), FVector::ForwardVector, FVector::RightVector);
    const FVector HeadWithSlide = RotateCenter(Resting[0], LimitedYaw) + Slide;
    TestTrue(TEXT("Available mattress space clears the remaining overlap without lifting the sleeper"),
        Slide.X >= -28.01 && Slide.X <= 28.01 && Slide.Y >= -16.01 && Slide.Y <= 5.01
        && FMath::IsNearlyZero(Slide.Z) && FVector::Dist(HeadWithSlide, Eye[0].Center) >= Clearance - 0.4);
    TestTrue(TEXT("No withdrawal step is available when the mattress is already fully occupied"),
        ResolvePlanarViewOverlap(Pivot, LimitedYaw, Resting, Eye[0], FVector2D::ZeroVector, FVector2D::ZeroVector,
            FVector::ForwardVector, FVector::RightVector).IsNearlyZero());

    const auto RunHandPressure = [&](double EyeX)
    {
        FPillowStarsBodyPhysics HandPhysics;
        FPillowBodyProbe HandAndEye[] = {{FVector(EyeX, 0.0, 60.0), EyeRadius}, {FVector(25.0, 0.0, 60.0), 4.0}};
        HandPhysics.Advance(FrameTime, Pivot, Seated, HandAndEye, false, SeatedLimit);
        HandAndEye[1].Center.X = 13.0;
        FVector PreviousHead = Head.Center;
        double LargestStep = 0.0;
        for (int32 Frame = 0; Frame < 40; ++Frame)
        {
            const FQuat Rotation = HandPhysics.Advance(FrameTime, Pivot, Seated, HandAndEye, false, SeatedLimit);
            const FVector CurrentHead = RotateCenter(Head, Rotation);
            LargestStep = FMath::Max(LargestStep, FVector::Dist(CurrentHead, PreviousHead));
            PreviousHead = CurrentHead;
        }
        TestTrue(TEXT("A hand presses the head gradually while the headset stays at a distance"),
            PreviousHead.X < -0.5 && LargestStep < 8.0);
        return PreviousHead;
    };
    const FVector PushWithFrontViewer = RunHandPressure(100.0);
    const FVector PushWithRearViewer = RunHandPressure(-100.0);
    TestTrue(TEXT("Far-away headset position does not change the hand push"),
        PushWithFrontViewer.Equals(PushWithRearViewer, 0.05));
    return true;
}

#endif

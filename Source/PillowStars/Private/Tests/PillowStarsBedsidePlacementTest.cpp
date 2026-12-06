#include "PillowStarsBedsidePlacement.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBedsidePlacementTest, "PillowStars.Desktop.BedsidePlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBedsidePlacementTest::RunTest(const FString& Parameters)
{
    using namespace PillowStarsBedsidePlacement;

    const FVector Eye(0.0, 0.0, 165.0);
    const FVector Hand(15.0, 0.0, 115.0);
    constexpr double PlaneZ = 55.0;
    const FVector ExpectedSeat(185.0, 0.0, PlaneZ);
    FVector Seat = FVector::ZeroVector;
    TestTrue(TEXT("A forward ray resolves to the selected height"), TryResolveSeat(Hand, ExpectedSeat - Hand, PlaneZ, Eye, Seat));
    TestTrue(TEXT("The direction is normalized before measuring the distance"), Seat.Equals(ExpectedSeat));
    TestFalse(TEXT("A ray parallel to the plane is rejected"), TryResolveSeat(Hand, FVector::ForwardVector, PlaneZ, Eye, Seat));
    TestFalse(TEXT("An intersection behind the pointer is rejected"), TryResolveSeat(Hand, Hand - ExpectedSeat, PlaneZ, Eye, Seat));
    TestFalse(TEXT("A seat too close to the user is rejected"), TryResolveSeat(Hand, FVector(45.0, 0.0, -60.0), PlaneZ, Eye, Seat));
    TestFalse(TEXT("A seat beyond the allowed viewer distance is rejected"), TryResolveSeat(Hand, FVector(390.0, 0.0, -60.0), PlaneZ, Eye, Seat));
    TestTrue(TEXT("Rejected rays leave the last output alone"), Seat.Equals(ExpectedSeat));
    TestTrue(TEXT("The pointer can mark a nearby mattress edge"), TryResolveSeat(Hand, FVector(85.0, 0.0, -60.0), PlaneZ, Eye, Seat));

    const FTransform Baseline = FTransform::Identity;
    const FTransform Jitter(FQuat(FVector::UpVector, FMath::DegreesToRadians(2.0)), FVector(2.0, 0.0, 0.0));
    const FTransform Translated(FQuat::Identity, FVector(35.0, 0.0, 0.0));
    const FTransform Turned(FQuat(FVector::UpVector, FMath::DegreesToRadians(25.0)), FVector::ZeroVector);
    TestTrue(TEXT("Small pose variations preserve the candidate"), IsSameTrackingSpace(Baseline, Jitter));
    TestFalse(TEXT("A tracking origin translation invalidates the candidate"), IsSameTrackingSpace(Baseline, Translated));
    TestFalse(TEXT("A tracking origin rotation invalidates the candidate"), IsSameTrackingSpace(Baseline, Turned));
    const FTrackingReference Confirmed{Baseline, 1, 10};
    TestFalse(TEXT("A temporarily unavailable tracking sample leaves the confirmed anchor alone"),
        HasTrackingReferenceChanged(Confirmed, {}));
    TestFalse(TEXT("Regaining the original reference leaves the confirmed anchor in place"),
        HasTrackingReferenceChanged(Confirmed, {Jitter, 1, 10}));
    TestTrue(TEXT("An actual reference-space change invalidates the confirmed anchor"),
        HasTrackingReferenceChanged(Confirmed, {Baseline, 1, 11}));
    TestTrue(TEXT("A different XR session invalidates the confirmed anchor"),
        HasTrackingReferenceChanged(Confirmed, {Baseline, 2, 10}));
    return true;
}

#endif

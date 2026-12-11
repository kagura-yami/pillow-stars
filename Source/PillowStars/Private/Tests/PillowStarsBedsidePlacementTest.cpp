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
    TestTrue(TEXT("Room measurement can aim at a corner nearer than a safe seating point"),
        TryResolveSeat(Hand, FVector(32.0, 9.0, -60.0), PlaneZ, Eye, Seat, 20.0));

    const FVector BedLength = FRotator(0.0, 29.0, 0.0).Vector();
    const FVector BedWidth = FVector::UpVector.Cross(BedLength);
    const FVector FootCorner(125.0, 24.0, PlaneZ);
    const FVector HeadCorner = FootCorner + BedLength * 204.0;
    const FVector AcrossCorner = HeadCorner + BedWidth * 147.0 + BedLength * 5.0;
    FPillowStarsBedOccluder Surface;
    TestTrue(TEXT("Three real corners recover the rotated mattress footprint"),
        TryResolveMeasuredBed(FootCorner, HeadCorner, AcrossCorner, 100.0, Surface)
        && Surface.IsValid() && Surface.Outward.Equals(BedLength)
        && Surface.HalfExtents.Equals(FVector(102.0, 73.5, 7.0))
        && FMath::IsNearlyEqual(Surface.Center.Z + Surface.HalfExtents.Z, PlaneZ)
        && (Surface.Center + FVector::UpVector * Surface.HalfExtents.Z).Equals(
            FootCorner + BedLength * 102.0 + BedWidth * 73.5));
    TestFalse(TEXT("The opposite corner must be across the measured head edge"),
        TryResolveMeasuredBed(FootCorner, HeadCorner, AcrossCorner - BedLength * 65.0, 100.0, Surface));
    TestFalse(TEXT("Picking a nearby point twice does not invent a long edge"),
        IsMeasuredLongEdge(FootCorner, FootCorner + BedLength * 12.0, 100.0));

    const FTransform Baseline = FTransform::Identity;
    const FTransform Jitter(FQuat(FVector::UpVector, FMath::DegreesToRadians(2.0)), FVector(2.0, 0.0, 0.0));
    const FTransform Translated(FQuat::Identity, FVector(35.0, 0.0, 0.0));
    const FTransform Turned(FQuat(FVector::UpVector, FMath::DegreesToRadians(25.0)), FVector::ZeroVector);
    TestTrue(TEXT("Small pose variations preserve the candidate"), IsSameTrackingSpace(Baseline, Jitter));
    TestFalse(TEXT("A tracking origin translation requires a reference refresh"), IsSameTrackingSpace(Baseline, Translated));
    TestFalse(TEXT("A tracking origin rotation requires a reference refresh"), IsSameTrackingSpace(Baseline, Turned));
    const FTrackingReference Confirmed{Baseline, 1, 10};
    TestFalse(TEXT("A temporarily unavailable tracking sample leaves the confirmed anchor alone"),
        HasTrackingReferenceChanged(Confirmed, {}));
    TestFalse(TEXT("Regaining the original reference leaves the confirmed anchor in place"),
        HasTrackingReferenceChanged(Confirmed, {Jitter, 1, 10}));
    TestTrue(TEXT("A replacement reference space requires a refresh"),
        HasTrackingReferenceChanged(Confirmed, {Baseline, 1, 11}));
    TestTrue(TEXT("A different XR session requires a refresh"),
        HasTrackingReferenceChanged(Confirmed, {Baseline, 2, 10}));
    TestFalse(TEXT("An unrelated device room reference has no known rebase"),
        ResolveTrackingRebase(Confirmed, {Translated, 2, 11}).IsSet());
    TestFalse(TEXT("A missing tracking sample has no known rebase"), ResolveTrackingRebase(Confirmed, {}).IsSet());
    const TOptional<FTransform> TrackingRebase = ResolveTrackingRebase(Confirmed, {Translated, 1, 10});
    TestTrue(TEXT("The same tracking space can rebase a translated world origin"),
        TrackingRebase && TrackingRebase->TransformPosition(Seat).Equals(Translated.TransformPosition(Seat)));

    const FTransform OldSimulatorLocal(FRotator(0.0, -15.0, 0.0), FVector(20.0, 50.0, -5.0));
    const FTransform NewSimulatorLocal(FRotator(0.0, 23.0, 0.0), FVector(100.0, -40.0, 12.0));
    const TOptional<FTransform> FixtureRebase = ResolveTrackingRebase(
        {Baseline, 1, 10, OldSimulatorLocal}, {Baseline, 2, 11, NewSimulatorLocal});
    TestTrue(TEXT("The simulator fixture reprojects an established seat across XR space and session changes"),
        FixtureRebase && FixtureRebase->TransformPosition(OldSimulatorLocal.TransformPosition(Seat))
            .Equals(NewSimulatorLocal.TransformPosition(Seat), 0.001));
    const FTransform Tilted(FRotator(20.0, 0.0, 0.0), FVector::ZeroVector);
    TestFalse(TEXT("An unexpected tilted frame leaves the level bed and avatar in place"),
        ResolveTrackingRebase(Confirmed, {Tilted, 1, 10}).IsSet());
    return true;
}

#endif

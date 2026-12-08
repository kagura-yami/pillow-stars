#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PillowStarsEntrancePath.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsEntrancePathTest, "PillowStars.Companion.EntrancePath",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsEntrancePathTest::RunTest(const FString& Parameters)
{
    const FVector Threshold(20.0, -15.0, -40.0);
    const FVector HallwayEnd(180.0, -58.0, Threshold.Z);
    const FPillowStarsDoorway Door{Threshold, FVector::ForwardVector, 100.0, 215.0, false, HallwayEnd};
    const FVector Destination(369.0, -46.0, -16.0);
    const FPillowStarsBedOccluder Dresser{FVector(255.0, -49.0, 12.0), FVector::ForwardVector, FVector(22.0, 40.0, 48.0)};
    FPillowStarsEntrancePath Path;
    if (!TestTrue(TEXT("Doorway route can follow the calibrated hall and walk around a dresser"),
        Path.Build(Door, Destination, MakeArrayView(&Dresser, 1), 1.0)))
    {
        return false;
    }

    TestTrue(TEXT("The route passes through the calibrated hall waypoint before turning toward the bed"),
        Path.Points.ContainsByPredicate([&](const FVector& Point) { return Point.Equals(HallwayEnd, 0.05); }));
    TestTrue(TEXT("The route avoids the straight line blocked by the dresser"),
        Path.Length > FVector::Distance(Path.Points[0], FVector(Destination.X, Destination.Y, Threshold.Z)) + 8.0);
    FVector ThroughDoor;
    const FVector AtClosingStand = Path.Sample(Path.ThresholdDistance, ThroughDoor);
    TestTrue(TEXT("The route goes around the open leaf tip before entering the room-side closing stance"),
        AtClosingStand.Equals(PillowStarsDoorway::ClosingStand(Door, 1.0), 0.05)
        && ((Path.Points[1] - Threshold) | Door.Inward) > 110.0);

    bool bFlooredAndClear = true;
    for (double Travel = 0.0; Travel <= Path.Length; Travel += 1.0)
    {
        FVector Direction;
        const FVector Sample = Path.Sample(Travel, Direction);
        const FVector Offset = Sample - Dresser.Center;
        constexpr double TestedClearance = 17.0;
        const bool bInsideClearance = FMath::Abs(Offset.X) < Dresser.HalfExtents.X + TestedClearance
            && FMath::Abs(Offset.Y) < Dresser.HalfExtents.Y + TestedClearance;
        bFlooredAndClear &= FMath::IsNearlyEqual(Sample.Z, Threshold.Z, 0.05) && Direction.IsNormalized()
            && !bInsideClearance;
    }
    TestTrue(TEXT("Samples along the whole route remain on the floor with furniture clearance"), bFlooredAndClear);

    FVector EndFacing;
    TestTrue(TEXT("The route ends at the floor under the requested arrival pose"),
        Path.Sample(Path.Length, EndFacing).Equals(FVector(Destination.X, Destination.Y, Threshold.Z), 0.05));

    const FPillowStarsBedOccluder BlockedDoor{Threshold + FVector(5.0, 0.0, 45.0), FVector::ForwardVector,
        FVector(20.0, 90.0, 45.0)};
    TestFalse(TEXT("A doorway blocked across its width rejects the entrance"),
        Path.Build(Door, Destination, MakeArrayView(&BlockedDoor, 1), 1.0));
    TestTrue(TEXT("A blocked threshold cannot leave a usable stale path"), Path.Points.IsEmpty() && Path.Length == 0.0);
    return true;
}

#endif

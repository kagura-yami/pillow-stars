#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PillowStarsEntrancePath.h"
#include "PillowStarsOS6Reality.h"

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
    TestTrue(TEXT("The route crosses directly to the latch-side closing stance"),
        AtClosingStand.Equals(PillowStarsDoorway::ClosingStand(Door, 1.0), 0.05)
        && Path.ThresholdDistance < 175.0
        && Path.ThresholdDistance < FVector::Distance(Path.Points[0], AtClosingStand) + 7.0);

    const double OpenAngle = FMath::DegreesToRadians(PillowStarsDoorway::EntrySwingDegrees);
    const FVector Hinge = Threshold + Door.Inward * PillowStarsDoorway::HingeDepthCm
        + Door.Right() * (-Door.Width * 0.5 + PillowStarsDoorway::HingeInsetCm);
    const FVector Tip = Hinge + (Door.Inward * FMath::Sin(OpenAngle) + Door.Right() * FMath::Cos(OpenAngle)) * (Door.Width - 2.0);
    bool bClearAndForward = true;
    double PreviousDepth = -TNumericLimits<double>::Max();
    for (double Travel = 0.0; Travel <= Path.ThresholdDistance; Travel += 1.0)
    {
        FVector Direction;
        const FVector Sample = Path.Sample(Travel, Direction);
        const double Depth = (Sample - Threshold) | Door.Inward;
        bClearAndForward &= Depth >= PreviousDepth && FMath::PointDistToSegmentSquared(Sample, Hinge, Tip) > FMath::Square(18.0);
        PreviousDepth = Depth;
    }
    TestTrue(TEXT("A short direct passage still clears the open door leaf"), bClearAndForward);
    TestTrue(TEXT("At the closing stance the companion stays beyond the whole door sweep"),
        ((AtClosingStand - Hinge) | Door.Inward) >= Door.Width - 2.0 + PillowStarsDoorway::LeafTipClearanceCm - 0.01);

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

    const FPillowStarsDoorway SimulatorDoor = PillowStarsDoorway::SimulatorFixture(100.0);
    const FPillowStarsBedOccluder Platform = PillowStarsOS6Reality::SimulatorBedPlatform(100.0, FTransform::Identity);
    const FVector Seat(290.0, 70.5, -82.4);
    const FVector Facing = FVector::RightVector;
    const FVector Stand = FPillowStarsEntrancePath::BedsideStand(Seat, Facing, Platform, 1.0);
    const double Edge = (Platform.Center | Facing) + Platform.HalfExtents.X;
    const TConstArrayView<FPillowStarsBedOccluder> FloorObstacles(&Platform, 1);
    TestTrue(TEXT("The old standing point projects inside the wooden deck"), (Seat | Facing) + 32.0 < Edge);
    TestTrue(TEXT("The corrected stand leaves space for shoes to turn on the floor"), (Stand | Facing) >= Edge + 21.99);
    if (TestTrue(TEXT("The simulator entrance still reaches the corrected bedside stand"),
        Path.Build(SimulatorDoor, Stand, FloorObstacles, 1.0)))
    {
        TestTrue(TEXT("The corrected walk ends at the floor without changing the mattress anchor"),
            Path.Sample(Path.Length, EndFacing).Equals(FVector(Stand.X, Stand.Y, SimulatorDoor.Threshold.Z), 0.05));
        bool bClearsDeck = true;
        const FVector Across = FVector::UpVector.Cross(Platform.Outward);
        for (double Travel = 0.0; Travel < Path.Length; Travel += 2.0)
        {
            const FVector Offset = Path.Sample(Travel, EndFacing) - Platform.Center;
            bClearsDeck &= FMath::Abs(Offset | Platform.Outward) >= Platform.HalfExtents.X + 17.9
                || FMath::Abs(Offset | Across) >= Platform.HalfExtents.Y + 17.9;
        }
        TestTrue(TEXT("Walking and rounded corners keep the deck outside the character's path"), bClearsDeck);
    }
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsScannedBedPlacement.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsScannedBedPlacementTest, "PillowStars.Companion.ScannedBedPlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsScannedBedPlacementTest::RunTest(const FString& Parameters)
{
    FPillowStarsBedOccluder Bed;
    Bed.Center = FVector(120, -30, 32);
    Bed.HalfExtents = FVector(70, 110, 18);
    FVector Seat;
    FVector Facing;
    const auto IsClear = [](const FVector&, const FVector&) { return true; };
    TestTrue(TEXT("An eye outside the long side resolves to the scanned bed"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, FVector(290, 10, 142), 100, Seat, Facing, IsClear));
    TestTrue(TEXT("The seat follows the scanned mattress top and lies inside its edge"), Seat.Equals(FVector(177, 10, 50)));
    TestTrue(TEXT("The companion faces toward the viewer's side"), Facing.Equals(FVector::ForwardVector));
    TestTrue(TEXT("The same bounds occlude a point through the mattress"), Bed.Occludes(FVector(230, 10, 62), FVector(160, 10, 40)));
    const auto IsNorthEdgeClear = [](const FVector&, const FVector& Outward) { return Outward.Equals(FVector::RightVector); };
    TestTrue(TEXT("A blocked nearest edge gives way to another reachable edge"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, FVector(194, 132, 110), 100, Seat, Facing, IsNorthEdgeClear) && Facing.Equals(FVector::RightVector));

    const FTransform Room(FQuat(FVector::UpVector, FMath::DegreesToRadians(72.0)), FVector(32, -83, 7));
    Bed.Center = Room.TransformPosition(Bed.Center);
    Bed.Outward = Room.TransformVectorNoScale(FVector::ForwardVector);
    TestTrue(TEXT("A rotated bed uses the same bed-relative seat"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Room.TransformPosition(FVector(290, 60, 142)), 100, Seat, Facing, IsClear)
        && Seat.Equals(Room.TransformPosition(FVector(177, 50, 50))) && Facing.Equals(Bed.Outward));
    TestTrue(TEXT("An eye near the foot can use that external edge"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Room.TransformPosition(FVector(120, -240, 125)), 100, Seat, Facing, IsClear)
        && Seat.Equals(Room.TransformPosition(FVector(120, -127, 50))));

    const FVector PreviousSeat = Seat;
    TestFalse(TEXT("A viewer above the footprint leaves placement to manual adjustment"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Bed.Center + FVector::UpVector * 90, 100, Seat, Facing, IsClear));
    TestFalse(TEXT("A bed below the near floor is rejected from an eye under its top"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Room.TransformPosition(FVector(290, 10, 20)), 100, Seat, Facing, IsClear));
    TestFalse(TEXT("A far bed cannot be selected"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Room.TransformPosition(FVector(560, 10, 150)), 100, Seat, Facing, IsClear));
    TestFalse(TEXT("Invalid units are rejected"), PillowStarsScannedBedPlacement::TryResolveSeat(
        Bed, Room.TransformPosition(FVector(290, 10, 142)), 0, Seat, Facing, IsClear));
    TestTrue(TEXT("Rejected scans leave the caller's seat untouched"), Seat.Equals(PreviousSeat));
    return true;
}

#endif

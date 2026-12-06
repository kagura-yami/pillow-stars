#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PillowStarsDoorway.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsDoorwayTest, "PillowStars.Companion.Doorway",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsDoorwayTest::RunTest(const FString& Parameters)
{
    const FPillowStarsDoorway Doors[] = {
        {FVector(50, 0, 0), FVector::ForwardVector, 0, 210},
        {FVector(90, 0, 0), FVector::ForwardVector, 100, 210},
        {FVector(200, 100, 0), FVector::RightVector, 85, 200}
    };
    FPillowStarsDoorway Selected;
    TestTrue(TEXT("Nearest usable door belongs to the room scan"),
        PillowStarsDoorway::Choose(Doors, FVector(0, 0, 167), Selected));
    TestEqual(TEXT("Zero-width door is ignored"), Selected.Threshold, Doors[1].Threshold);
    TestEqual(TEXT("Normal points from the doorway into the room where it was summoned"),
        Selected.Inward, -FVector::ForwardVector);
    TestFalse(TEXT("Without a recognized door there is no real doorway to select"),
        PillowStarsDoorway::Choose({}, FVector::ZeroVector, Selected));
    TestFalse(TEXT("Failed selection discards the previous doorway"), Selected.IsValid());

    const FTransform RoomTransform(FRotator(0, 36, 0), FVector(1100, -500, 20));
    const FPillowStarsDoorway Fixture = PillowStarsDoorway::SimulatorFixture(150.0, RoomTransform);
    TestTrue(TEXT("Stock bedroom uses its measured arched opening"), Fixture.IsValid() && Fixture.bArched);
    TestEqual(TEXT("Measured door width uses current world scale"), Fixture.Width, 156.0);
    TestTrue(TEXT("Measured hall waypoint stays at floor level and approaches straight inward"),
        Fixture.RoomApproach && Fixture.RoomApproach->Equals(Fixture.Threshold + Fixture.Inward * 640.5, 0.001));
    return true;
}

#endif

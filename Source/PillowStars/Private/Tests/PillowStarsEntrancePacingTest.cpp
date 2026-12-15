#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PillowStarsEntrancePath.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsEntrancePacingTest, "PillowStars.Companion.EntrancePacing",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsEntrancePacingTest::RunTest(const FString& Parameters)
{
    // Both straight legs are clear. A wide fillet would clip the inside
    // corner of the furniture, leaving only a smaller arc available.
    FPillowStarsDoorway Door{FVector::ZeroVector, FVector::ForwardVector, 100.0, 210.0};
    const FVector Start = PillowStarsDoorway::ClosingStand(Door, 1.0);
    const FVector Corner = Start + FVector(100.0, 0.0, 0.0);
    Door.RoomApproach = Corner;
    const FVector Stand = Corner + FVector(0.0, 100.0, 0.0);
    const FPillowStarsBedOccluder Post{Corner + FVector(-30.0, 30.0, 42.0),
        FVector::ForwardVector, FVector(6.0, 6.0, 42.0)};
    FPillowStarsEntrancePath Path;
    if (!TestTrue(TEXT("Build a narrow right-angle passage"),
        Path.Build(Door, Stand, MakeArrayView(&Post, 1), 1.0))) { return false; }

    const double From = Path.ThresholdDistance;
    FVector Previous = FVector::ForwardVector;
    bool bClear = true;
    double LargestTurn = 0.0;
    for (double Travel = From + 0.5; Travel < Path.Length; Travel += 0.5)
    {
        FVector Direction;
        const FVector Offset = Path.Sample(Travel, Direction) - Post.Center;
        bClear &= FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)) >= Post.HalfExtents.X + 18.0;
        LargestTurn = FMath::Max(LargestTurn,
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Previous | Direction, -1.0, 1.0))));
        Previous = Direction;
    }
    TestTrue(TEXT("Round the corner without crossing the 18 cm clearance"), bClear && LargestTurn < 5.1);
    const auto Speed = [&Path, From](double Distance)
    {
        return Path.CornerSpeed(From + Distance, 1.0, 84.0, 120.0);
    };
    const double Apex = Speed(95.0);
    TestTrue(TEXT("Brake in advance, hold the speed past the apex, then recover"),
        Speed(20.0) > Speed(74.0) && Speed(74.0) > Apex && Apex > 20.0
        && FMath::IsNearlyEqual(Apex, Speed(104.0), 0.01) && Speed(170.0) > Apex);

    const FVector Viewer = Start + FVector(70.0, 0.0, 155.0);
    TestTrue(TEXT("Anticipate a viewer before the next step would hit the clearance circle"),
        FMath::IsNearlyEqual(Path.ViewerDistance(From, 40.0, Viewer, 52.0), 18.0, 0.01));
    TestTrue(TEXT("Close player behind the companion does not prevent walking away"),
        FMath::IsNearlyEqual(Path.ViewerDistance(From, 40.0, Start - FVector(5, 0, 0), 52.0), 40.0));
    const FTransform Delta(FRotator(0, 47, 0), FVector(-43, 56, 7), FVector(1.5));
    Path.Rebase(Delta);
    TestTrue(TEXT("A new tracking origin preserves corner timing and yielding in physical units"),
        FMath::IsNearlyEqual(Path.CornerSpeed((From + 95.0) * 1.5, 1.5, 84.0, 120.0), Apex, 0.01)
        && FMath::IsNearlyEqual(Path.ViewerDistance(From * 1.5, 60.0, Delta.TransformPosition(Viewer), 78.0), 27.0, 0.01));
    return true;
}

#endif

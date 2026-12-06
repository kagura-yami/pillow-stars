#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBedPosePlacement.h"

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBedPosePlacementTest, "PillowStars.Companion.BedPosePlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBedPosePlacementTest::RunTest(const FString& Parameters)
{
    using PillowStarsBedPosePlacement::ContainsLyingPose;
    using PillowStarsBedPosePlacement::TryResolveLying;
    using PillowStarsBedPosePlacement::TryResolveSeatOnMattress;

    FPillowStarsBedOccluder Mattress;
    Mattress.Center = FVector(70.0, 185.0, -220.0);
    Mattress.HalfExtents = FVector(100.0, 66.0, 18.0);
    const FBox Pose(FVector(-72.0, -20.0, -1.5), FVector(90.0, 24.0, 30.0));
    const FVector Viewer = Mattress.Center + FVector(130.0, 25.0, 90.0);
    FVector Support = FVector::ZeroVector;
    FVector Facing = FVector::ZeroVector;

    TestTrue(TEXT("The pose fits a known mattress"), TryResolveLying(Mattress, Viewer, 100.0, Pose, Support, Facing));
    TestTrue(TEXT("The default turns the feet toward the nearer end"), Facing.Equals(FVector::ForwardVector));
    TestTrue(TEXT("The pose footprint centers on the mattress with its bottom 0.75 cm above the top"),
        Support.Equals(FVector(61.0, 183.0, -199.75)));

    const FVector ChosenFootDirection = Facing;
    const FVector ViewerAcrossMidpoint = Mattress.Center + FVector(-130.0, 25.0, 90.0);
    TestTrue(TEXT("Reusing the chosen foot direction preserves the orientation"),
        TryResolveLying(Mattress, ViewerAcrossMidpoint, 100.0, Pose, Support, Facing, ChosenFootDirection)
        && Facing.Equals(ChosenFootDirection));
    TestTrue(TEXT("Calibration can choose the opposite end"),
        TryResolveLying(Mattress, Viewer, 100.0, Pose, Support, Facing, -FVector::ForwardVector)
        && Facing.Equals(-FVector::ForwardVector));

    Mattress.Outward = FRotator(0.0, 37.0, 0.0).Vector();
    Mattress.HalfExtents = FVector(66.0, 100.0, 18.0);
    const FVector LongerAxis = FVector::CrossProduct(FVector::UpVector, Mattress.Outward);
    const FVector ViewerNearEnd = Mattress.Center + LongerAxis * 140.0 + FVector::UpVector * 90.0;
    TestTrue(TEXT("The feet follow the longer axis of a rotated mattress"),
        TryResolveLying(Mattress, ViewerNearEnd, 100.0, Pose, Support, Facing) && Facing.Equals(LongerAxis));
    const FTransform Fitted(Facing.Rotation(), Support);
    TestTrue(TEXT("The fitted pose is fully supported by the mattress"), ContainsLyingPose(Mattress, Pose, Fitted, 100.0));
    FTransform Diagonal(FRotator(0.0, Facing.Rotation().Yaw + 45.0, 0.0), Support);
    TestFalse(TEXT("A centered pose with an out-of-bounds corner is rejected"), ContainsLyingPose(Mattress, Pose, Diagonal, 100.0));
    FTransform ByHeadboard = Fitted;
    ByHeadboard.AddToTranslation(LongerAxis * 30.0);
    TestFalse(TEXT("A pose crossing the headboard end is rejected"), ContainsLyingPose(Mattress, Pose, ByHeadboard, 100.0));
    FTransform AboveMattress = Fitted;
    AboveMattress.AddToTranslation(FVector::UpVector * 12.0);
    TestFalse(TEXT("A floating pose is rejected even when its footprint fits"), ContainsLyingPose(Mattress, Pose, AboveMattress, 100.0));

    const FVector MattressTop = Mattress.Center + FVector::UpVector * Mattress.HalfExtents.Z;
    const FVector SideViewer = MattressTop + Mattress.Outward * 106.0 + FVector::UpVector * 65.0;
    const FVector HitAtCorner = MattressTop + Mattress.Outward * 69.0 + LongerAxis * 106.0 - FVector::UpVector * 5.0;
    FVector EdgeSeat = FVector::ZeroVector;
    FVector EdgeFacing = FVector::ZeroVector;
    TestTrue(TEXT("A hit just beyond a long-side corner clamps inboard at mattress height"),
        TryResolveSeatOnMattress(Mattress, HitAtCorner, SideViewer, 100.0, EdgeSeat, EdgeFacing)
        && EdgeSeat.Equals(MattressTop + Mattress.Outward * 56.0 + LongerAxis * 70.0)
        && EdgeFacing.Equals(Mattress.Outward));
    TestFalse(TEXT("A hit far from the mattress does not snap to it"),
        TryResolveSeatOnMattress(Mattress, HitAtCorner + Mattress.Outward * 40.0, SideViewer, 100.0, EdgeSeat, EdgeFacing));
    TestFalse(TEXT("An interior hit is not interpreted as a bedside edge"),
        TryResolveSeatOnMattress(Mattress, MattressTop, SideViewer, 100.0, EdgeSeat, EdgeFacing));
    TestFalse(TEXT("The far side does not override the viewer's bedside edge"),
        TryResolveSeatOnMattress(Mattress, MattressTop - Mattress.Outward * 66.0, SideViewer, 100.0, EdgeSeat, EdgeFacing));

    Mattress.HalfExtents.Y = 80.0;
    TestTrue(TEXT("A two centimeter total overhang fits within the length tolerance"),
        TryResolveLying(Mattress, ViewerNearEnd, 100.0, Pose, Support, Facing));
    TestTrue(TEXT("Contact clearance follows the world meter conversion"),
        TryResolveLying(Mattress, ViewerNearEnd, 200.0, Pose, Support, Facing)
        && FMath::IsNearlyEqual(Support.Z + Pose.Min.Z, Mattress.Center.Z + Mattress.HalfExtents.Z + 1.5));

    const FVector LastSupport = Support;
    const FVector LastFacing = Facing;
    Mattress.HalfExtents.Y = 79.5;
    TestFalse(TEXT("A three centimeter total overhang exceeds the length tolerance"),
        TryResolveLying(Mattress, ViewerNearEnd, 100.0, Pose, Support, Facing));
    Mattress.HalfExtents = FVector(20.0, 100.0, 18.0);
    TestFalse(TEXT("A pose wider than the mattress is rejected"),
        TryResolveLying(Mattress, ViewerNearEnd, 100.0, Pose, Support, Facing));
    Mattress.HalfExtents.X = 66.0;
    TestFalse(TEXT("An inverted pose box is rejected"),
        TryResolveLying(Mattress, ViewerNearEnd, 100.0, FBox(Pose.Max, Pose.Min), Support, Facing));
    TestFalse(TEXT("Unknown mattress geometry is rejected"),
        TryResolveLying({}, ViewerNearEnd, 100.0, Pose, Support, Facing));
    TestTrue(TEXT("Failed placement leaves the previous result intact"),
        Support.Equals(LastSupport) && Facing.Equals(LastFacing));
    return true;
}

#endif

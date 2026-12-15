#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PillowStarsPanelPlacement.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsPanelPlacementTest, "PillowStars.Panel.Placement",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsPanelPlacementTest::RunTest(const FString& Parameters)
{
    namespace Placement = PillowPanelPlacement;
    const FVector Eye(30.0, -70.0, 160.0);
    const FTransform Frame(FRotator(0.0, 38.0, 0.0), Eye);
    constexpr double Scale = 0.084;
    const FTransform Default = Placement::Open(Frame, Scale, Eye, Eye, true);
    const FVector OnScreen = Frame.InverseTransformPosition(Default.GetLocation());
    TestTrue(TEXT("The top of the default menu sits below the sight line and the surface faces the eyes"),
        OnScreen.Z < -Scale * PillowPanelLayout::Size.Y * 0.5 && FMath::IsNearlyZero(OnScreen.Y)
        && FMath::IsNearlyEqual(OnScreen.Size(), Placement::Distance)
        && Default.GetRotation().GetForwardVector().Equals((Default.GetLocation() - Eye).GetSafeNormal(), 0.001));
    const FVector Behind = Frame.TransformPosition(FVector(-150, 0, 0));
    TestTrue(TEXT("A companion behind the viewer does not displace the controls"),
        Placement::Open(Frame, Scale, Behind, Behind, true).Equals(Default));

    const auto Clears = [&](const FTransform& Controls, const FVector& P, double Radius)
    {
        const FVector Local = Controls.GetRotation().UnrotateVector(P - Eye);
        const FVector2D Half = PillowPanelLayout::Size * (0.5 * Scale);
        return FMath::Abs(Local.Y) * Placement::Distance - Local.X * Half.X >
            Radius * FMath::Sqrt(FMath::Square(Placement::Distance) + FMath::Square(Half.X))
            || FMath::Abs(Local.Z) * Placement::Distance - Local.X * Half.Y >
            Radius * FMath::Sqrt(FMath::Square(Placement::Distance) + FMath::Square(Half.Y));
    };
    for (double Side : {-40.0, 0.0, 40.0})
    {
        const FVector Head = Frame.TransformPosition(FVector(196, Side, -12));
        const FVector Chest = Head - FVector(0, 0, 28);
        const FTransform Controls = Placement::Open(Frame, Scale, Head, Chest, true);
        const FVector Center = Frame.InverseTransformPosition(Controls.GetLocation());
        TestTrue(TEXT("The menu clears the face and torso hit regions when opening beside a seated companion"),
            Clears(Controls, Head, 20.0) && Clears(Controls, Chest, 24.0) && Side * Center.Y <= 0.0);
    }

    const FVector Seated = Frame.TransformPosition(FVector(184, 0, 23));
    const FVector Lap = Frame.TransformPosition(FVector(166, 0, -40));
    const FTransform Beside = Placement::Open(Frame, Scale, Seated, Seated - FVector(0, 0, 30), true, Lap);
    TestTrue(TEXT("Seated hands stay clear when there is room beside the companion"),
        Clears(Beside, Seated, 20.0) && Clears(Beside, Lap, 20.0));

    bool bMoving = false;
    const auto Turn = [&](double Yaw, double Shift)
    {
        return FTransform(FRotator(0, 38.0 + Yaw, 0), Eye + FVector(0, Shift, 0));
    };
    TestTrue(TEXT("Small tracking noise cannot carry the controls away"),
        Placement::Follow(Frame, Turn(0.6, 0.5), 0.05f, bMoving, false).Equals(Frame) && !bMoving);
    TestTrue(TEXT("A hovered button stays still for a slight change of posture"),
        Placement::Follow(Frame, Turn(2.5, 2.0), 0.05f, bMoving, true).Equals(Frame) && !bMoving);
    FTransform Following = Frame;
    const FTransform Target = Turn(62.0, 8.0);
    for (int32 I = 0; I < 90; ++I)
    {
        Following = Placement::Follow(Following, Target, 1.f / 90.f, bMoving, true);
    }
    TestTrue(TEXT("A purposeful turn reaches the new view and settles"), !bMoving && Following.Equals(Target));

    const auto Upward = [&](double Pitch)
    {
        return Placement::ViewFrame(Eye, FRotator(Pitch, 0, 0).Quaternion());
    };
    TestTrue(TEXT("Looking past the zenith does not flip the menu"),
        Upward(89.9).GetRotation().AngularDistance(Upward(90.1).GetRotation()) < 0.01);
    const FQuat SideLying = FRotator(0, 30, 90).Quaternion();
    const FQuat SideFrame = Placement::ViewFrame(Eye, SideLying).GetRotation();
    const FVector Aim = SideFrame.RotateVector(FVector(1, 0.15, -0.18)).GetSafeNormal();
    const FQuat Dragged = Placement::FaceEye(SideFrame, Aim);
    TestTrue(TEXT("A side-lying drag preserves a readable up direction"),
        Dragged.GetForwardVector().Equals(Aim, 0.001) && (Dragged.GetUpVector() | SideLying.GetUpVector()) > 0.95);
    return true;
}

#endif

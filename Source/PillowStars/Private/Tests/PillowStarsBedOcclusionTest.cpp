#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsBedOcclusion.h"

#include "Math/Transform.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsBedOcclusionTest, "PillowStars.Companion.BedOcclusion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsBedOcclusionTest::RunTest(const FString& Parameters)
{
    FPillowStarsBedOccluder Bed;
    Bed.Center = FVector(0.0, 0.0, 50.0);
    Bed.HalfExtents = FVector(40.0, 70.0, 40.0);

    const FVector Eye(150.0, 0.0, 115.0);
    const FVector Hip(-20.0, 0.0, 65.0);
    const FVector SkirtBehindBed(-65.0, 15.0, 60.0);
    const FVector FrontLeg(75.0, 12.0, 45.0);
    const FVector AboveMattress(-20.0, 0.0, 110.0);

    TestTrue(TEXT("The mattress proxy has valid positive extents"), Bed.IsValid());
    TestTrue(TEXT("The mattress clips the hip seen through its front face"), Bed.Occludes(Eye, Hip));
    TestTrue(TEXT("The mattress clips the skirt fragment on the other side"), Bed.Occludes(Eye, SkirtBehindBed));
    TestFalse(TEXT("The front leg remains visible before the mattress"), Bed.Occludes(Eye, FrontLeg));
    TestFalse(TEXT("The part above the mattress remains visible"), Bed.Occludes(Eye, AboveMattress));
    TestFalse(TEXT("The mattress outside the eye-to-point segment cannot clip the point"),
        Bed.Occludes(Eye, FVector(200.0, 0.0, 120.0)));

    const FVector SideEye(15.0, 160.0, 72.0);
    TestTrue(TEXT("A lateral view clips a body part behind the side face"),
        Bed.Occludes(SideEye, FVector(15.0, -110.0, 72.0)));
    TestFalse(TEXT("A ray parallel to the front face misses outside the bed"),
        Bed.Occludes(FVector(80.0, 160.0, 72.0), FVector(80.0, -110.0, 72.0)));
    TestFalse(TEXT("An eye inside the proxy keeps the companion visible"),
        Bed.Occludes(FVector(0.0, 0.0, 72.0), FVector(-110.0, 0.0, 72.0)));

    const FTransform Room(FQuat(FVector::UpVector, FMath::DegreesToRadians(37.0)), FVector(-220.0, 145.0, 35.0));
    FPillowStarsBedOccluder RotatedBed = Bed;
    RotatedBed.Center = Room.TransformPosition(Bed.Center);
    RotatedBed.Outward = Room.TransformVectorNoScale(Bed.Outward);
    TestTrue(TEXT("Translation and yaw preserve clipping in the bed frame"),
        RotatedBed.Occludes(Room.TransformPosition(Eye), Room.TransformPosition(Hip)));
    TestFalse(TEXT("Translation and yaw preserve visibility in front of the bed"),
        RotatedBed.Occludes(Room.TransformPosition(Eye), Room.TransformPosition(FrontLeg)));

    const FVector EdgePoint = Room.TransformPosition(FVector(-100.0, 71.0, 75.0));
    const FVector LeftEye = Room.TransformPosition(FVector(140.0, 67.0, 75.0));
    const FVector RightEye = Room.TransformPosition(FVector(140.0, 73.0, 75.0));
    TestTrue(TEXT("The mattress clips the fragment for the left eye near the outer edge"),
        RotatedBed.Occludes(LeftEye, EdgePoint));
    TestFalse(TEXT("The same fragment remains visible to the right eye"),
        RotatedBed.Occludes(RightEye, EdgePoint));

    const FVector PillowNormal = FVector(-1.0, 0.0, 1.0).GetSafeNormal();
    const FPillowStarsBedOccluder Cushion{FVector(58.0, 19.0, 51.0), FVector(1.0, 0.0, 1.0).GetSafeNormal(),
        FVector(21.0, 31.0, 5.5), PillowNormal};
    const FVector NearCover = Cushion.Center + PillowNormal * 16.0;
    const FVector FarCover = Cushion.Center - PillowNormal * 16.0;
    const FVector AcrossCushion = Cushion.Center + PillowNormal * 55.0;
    TestTrue(TEXT("An open page behind the tilted pillow is hidden"), Cushion.Occludes(AcrossCushion, FarCover, true));
    TestFalse(TEXT("A page being held in front of the pillow remains visible"), Cushion.Occludes(AcrossCushion, NearCover, true));
    TestTrue(TEXT("A page fragment inside the pillow stays hidden even if the eye is also inside"),
        Cushion.Occludes(Cushion.Center, Cushion.Center + PillowNormal, true));
    TestFalse(TEXT("A view within the approximate pillow still sees exterior page fragments"),
        Cushion.Occludes(Cushion.Center, NearCover, true));

    FPillowStarsBedOccluder InvalidBed = Bed;
    InvalidBed.HalfExtents.Z = 0.0;
    TestFalse(TEXT("A zero-height mattress is invalid"), InvalidBed.IsValid());
    TestFalse(TEXT("A zero-height mattress keeps the companion visible"), InvalidBed.Occludes(Eye, Hip));
    InvalidBed = Bed;
    InvalidBed.HalfExtents.Y = -70.0;
    TestFalse(TEXT("A negative mattress extent is invalid"), InvalidBed.IsValid());
    TestFalse(TEXT("A negative mattress extent keeps the companion visible"), InvalidBed.Occludes(Eye, Hip));
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionEntranceTest, "PillowStars.Companion.Entrance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionEntranceTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld())
        {
            World = Context.World();
            break;
        }
    }
    if (!TestNotNull(TEXT("Game world for the doorway entrance"), World))
    {
        return false;
    }

    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    UPillowStarsCompanionRig* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("The authored rig begins a doorway entrance"), Rig && Companion->BeginDoorEntrance(FTransform::Identity)))
    {
        Owner->Destroy();
        return false;
    }

    const FName LeftFoot(TEXT("J_Bip_L_Foot"));
    const FName RightFoot(TEXT("J_Bip_R_Foot"));
    const FName LeftKnee(TEXT("J_Bip_L_LowerLeg"));
    const FName RightKnee(TEXT("J_Bip_R_LowerLeg"));
    const FName LeftHip(TEXT("J_Bip_L_UpperLeg"));
    const FName RightHip(TEXT("J_Bip_R_UpperLeg"));
    const FName RightHand(TEXT("J_Bip_R_Hand"));
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const FName HeadBone(TEXT("J_Bip_C_Head"));
    const FVector Viewer(280.0, 250.0, 150.0);
    const auto Tick = [&]
    {
        Companion->Advance(1.0f / 60.0f, Viewer);
        Rig->RefreshBoneTransforms();
    };
    const auto Walk = [&](double Distance)
    {
        const FTransform Floor(FVector(Distance, 0.0, 0.0));
        Companion->SetDoorEntranceFrame(Floor, Distance, 1.0, 0.0, 0.0);
        Tick();
    };
    const FVector Handle(33.0, 26.0, 106.0);
    Companion->SetDoorEntranceFrame(FTransform::Identity, 0.0, 0.0, 1.0, 0.0, Handle);
    Tick();
    const double HandleGap = FVector::Distance(Handle, Rig->GetBoneLocation(RightHand));
    TestTrue(FString::Printf(TEXT("The opening gesture reaches the aligned knob (%.2f cm wrist gap)"), HandleGap), HandleGap < 9.0);
    Walk(0.0);
    const FVector InitialRight = Rig->GetBoneLocation(RightFoot);
    const FQuat InitialRightFacing = Rig->GetBoneQuaternion(RightFoot);
    const double InitialLeftHeight = Rig->GetBoneLocation(LeftFoot).Z;
    const int32 Stride = static_cast<int32>(UPillowStarsCompanion::WalkingStepCm);
    const int32 MidStride = Stride / 2;
    for (int32 Distance = 1; Distance <= MidStride; ++Distance)
    {
        Walk(Distance);
    }
    TestTrue(TEXT("The first shoe lifts while the opposite shoe retains its planted position and facing"),
        Rig->GetBoneLocation(RightFoot).Equals(InitialRight, 1.0) && Rig->GetBoneLocation(LeftFoot).Z > InitialLeftHeight + 3.0
        && InitialRightFacing.AngularDistance(Rig->GetBoneQuaternion(RightFoot)) < FMath::DegreesToRadians(0.15));
    for (int32 Distance = MidStride + 1; Distance <= Stride; ++Distance)
    {
        Walk(Distance);
    }
    const FVector LeftPlanted = Rig->GetBoneLocation(LeftFoot);
    for (int32 Distance = Stride + 1; Distance <= Stride + MidStride; ++Distance)
    {
        Walk(Distance);
    }
    TestTrue(TEXT("The next planted foot remains fixed while the other lifts"),
        Rig->GetBoneLocation(LeftFoot).Equals(LeftPlanted, 1.0) && Rig->GetBoneLocation(RightFoot).Z > InitialRight.Z + 3.0);

    const int32 ReachDistance = 2 * Stride + FMath::RoundToInt(0.61 * Stride);
    for (int32 Distance = Stride + MidStride + 1; Distance <= ReachDistance; ++Distance)
    {
        Walk(Distance);
    }
    const auto KneeBend = [Rig](FName Hip, FName Knee, FName Foot)
    {
        const FVector Upper = (Rig->GetBoneLocation(Knee) - Rig->GetBoneLocation(Hip)).GetSafeNormal();
        const FVector Lower = (Rig->GetBoneLocation(Foot) - Rig->GetBoneLocation(Knee)).GetSafeNormal();
        return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Upper | Lower, -1.0, 1.0)));
    };
    const FVector Rear = Rig->GetBoneLocation(RightFoot);
    const FVector Front = Rig->GetBoneLocation(LeftFoot);
    const FVector Waist = Rig->GetBoneLocation(Hips);
    const double RearBend = KneeBend(RightHip, RightKnee, RightFoot);
    const double FrontBend = KneeBend(LeftHip, LeftKnee, LeftFoot);
    const FVector RearLeg = Rig->GetBoneLocation(RightHip) - Rear;
    const double RearTilt = FMath::RadiansToDegrees(FMath::Atan2(RearLeg.Size2D(), RearLeg.Z));
    TestTrue(FString::Printf(TEXT("At reach, the waist stays over the shoe in profile, with the rear leg vertical and long (%.1fcm, %.1f tilt, %.1f bend)"),
        FMath::Abs(Waist.X - Rear.X), RearTilt, RearBend), FMath::Abs(Waist.X - Rear.X) < 5.5 && RearTilt < 5.0 && RearBend < 17.0);
    TestTrue(FString::Printf(TEXT("The front knee extends before heel contact (%.1fcm forward, %.1fcm high, %.1f degrees)"),
        Front.X - Rear.X, Front.Z - Rear.Z, FrontBend), Front.X - Rear.X > 23.0 && Front.Z > Rear.Z + 1.0 && FrontBend < 18.0);

    double MaximumWaistStep = 0.0;
    FVector PreviousWaist = Waist;
    const int32 TurnDistance = 3 * Stride;
    for (int32 Distance = ReachDistance + 1; Distance <= TurnDistance; ++Distance)
    {
        Walk(Distance);
        const FVector CurrentWaist = Rig->GetBoneLocation(Hips);
        MaximumWaistStep = FMath::Max(MaximumWaistStep, FVector::Dist2D(CurrentWaist, PreviousWaist));
        PreviousWaist = CurrentWaist;
    }
    TestTrue(FString::Printf(TEXT("The waist transfers continuously after the leading shoe plants (%.1fcm per frame)"), MaximumWaistStep),
        MaximumWaistStep < 4.2 && PreviousWaist.X - Waist.X > 12.0);

    // The room route can approach the mattress from the opposite direction of the eventual seat.
    const FVector TurnCenter(TurnDistance, 0.0, 0.0);
    for (int32 Frame = 0; Frame < 22; ++Frame)
    {
        Companion->SetDoorEntranceFrame(FTransform(TurnCenter), TurnDistance, 0.0, 0.0, 0.0);
        Tick();
    }
    double MinimumWidth = TNumericLimits<double>::Max();
    double MaximumHeadingJump = 0.0;
    double PriorHeading = Companion->GetComponentRotation().Yaw;
    for (int32 Frame = 0; Frame <= 126; ++Frame)
    {
        const double Progress = Frame / 126.0;
        const double LogicalStep = FMath::Min(Progress * 3.0, 2.99999);
        const double PlantProgress = (FMath::FloorToDouble(LogicalStep) + 1.0) / 3.0;
        const auto HeadingAt = [](double Fraction) { return 104.0 * FMath::SmoothStep(0.0, 1.0, Fraction); };
        const FTransform Floor(FRotator(0.0, HeadingAt(Progress), 0.0), TurnCenter);
        const FTransform Plant(FRotator(0.0, HeadingAt(PlantProgress), 0.0), TurnCenter);
        Companion->SetDoorEntranceFrame(Floor, (3.0 + LogicalStep) * UPillowStarsCompanion::WalkingStepCm,
            0.42, 0.0, 0.0, {}, true, Plant);
        Tick();
        const FVector Between = Rig->GetBoneLocation(RightFoot) - Rig->GetBoneLocation(LeftFoot);
        MinimumWidth = FMath::Min(MinimumWidth, Between | Companion->GetRightVector());
        const double Heading = Companion->GetComponentRotation().Yaw;
        MaximumHeadingJump = FMath::Max(MaximumHeadingJump, FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, Heading)));
        PriorHeading = Heading;
    }
    TestTrue(FString::Printf(TEXT("During the bedside turn the ankles keep their left-right order (%.1f cm)"), MinimumWidth),
        MinimumWidth > 8.0);
    TestTrue(FString::Printf(TEXT("The turn has no heading snap (%.1f degrees max per frame)"), MaximumHeadingJump),
        MaximumHeadingJump < 4.5 && FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, 104.0)) < 4.0);

    Companion->FinishEntranceStanding();
    for (int32 Frame = 0; Frame < 25; ++Frame) { Tick(); }
    FVector Head;
    double Distance = 0.0;
    TestTrue(TEXT("The standing arrival can be clicked with the head target"), !Companion->IsEntering() && Companion->IsStanding()
        && Companion->GetActionAnchor(Head) && Companion->RayHit(Viewer, Head - Viewer, Distance) && Distance > 0.0);

    const FTransform Seat(FRotator(0.0, 104.0, 0.0), TurnCenter - FRotator(0.0, 104.0, 0.0).Vector() * 32.0
        + FVector(0.0, 0.0, 52.0));
    const FVector BeforeSitHips = Rig->GetBoneLocation(Hips);
    Companion->BeginArrivalSit(Seat, {});
    Tick();
    TestTrue(TEXT("Beginning to sit preserves the displayed hips on the first frame"),
        Companion->IsEntering() && Rig->GetBoneLocation(Hips).Equals(BeforeSitHips, 1.5));
    for (int32 Frame = 0; Frame < 84; ++Frame) { Tick(); }
    TestTrue(TEXT("The arrival lands at the original seated anchor"), !Companion->IsEntering() && !Companion->IsStanding()
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    const FVector HandBefore = Rig->GetBoneLocation(RightHand);
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 43; ++Frame) { Tick(); }
    TestTrue(TEXT("A greeting moves a visible wrist without shifting the seat anchor"),
        FVector::Distance(HandBefore, Rig->GetBoneLocation(RightHand)) > 15.0
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    Companion->SetAutonomous(false);
    Tick();
    const FQuat NeutralHead = Rig->GetBoneQuaternion(HeadBone);
    Companion->SetAutonomous(true);
    for (int32 Frame = 0; Frame < 288; ++Frame) { Tick(); }
    TestTrue(TEXT("The seated companion starts an idle gesture without an input and keeps its bed anchor"),
        NeutralHead.AngularDistance(Rig->GetBoneQuaternion(HeadBone)) > FMath::DegreesToRadians(0.5)
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    Owner->Destroy();
    return true;
}

#endif

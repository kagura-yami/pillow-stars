#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsMannerismsTest, "PillowStars.Companion.Mannerisms",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsMannerismsTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Game world"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestNotNull(TEXT("Companion rig"), Rig)) { Owner->Destroy(); return false; }

    using EMove = UPillowStarsCompanion::EMannerism;
    const FVector Seat(0, 0, 52), Far(321, 0, 132);
    const FName Hand[]{TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand")};
    const FName Index[]{TEXT("J_Bip_L_Index3"), TEXT("J_Bip_R_Index3")};
    auto Tick = [&]()
    {
        Actor->Advance(1.0f / 60.0f, Far);
        Rig->RefreshBoneTransforms();
    };
    auto Start = [&](EMove Move, int32 Side)
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetAutonomous(true);
        Actor->SetRoomBrightness(0.85f);
        Actor->SetActivityContext({}, false, 0);
        Actor->Manner = Move;
        Actor->MannerHand = Side;
        Actor->MannerDuration = 3.5f;
        Actor->ShiftClock = -2.5f;
        Tick();
    };
    for (int32 I = 0; I < 2; ++I)
    {
        Start(EMove::Cuff, I);
        const FVector Base = Rig->GetBoneLocation(Hand[I]);
        const FVector Support = Rig->GetBoneLocation(Hand[1-I]);
        const FVector Hip = Rig->GetBoneLocation(TEXT("J_Bip_C_Hips"));
        FVector Last = Base;
        double MaxStep = 0, Drift = 0, Reach = 0, SupportLift = 0;
        for (int32 Frame = 0; Frame < 208; ++Frame)
        {
            Tick();
            const FVector At = Rig->GetBoneLocation(Hand[I]);
            MaxStep = FMath::Max(MaxStep, FVector::Dist(Last, At));
            Drift = FMath::Max(Drift, FVector::Dist(Hip, Rig->GetBoneLocation(TEXT("J_Bip_C_Hips"))));
            Reach = FMath::Max(Reach, FVector::Dist(At, Base));
            SupportLift = FMath::Max(SupportLift, Rig->GetBoneLocation(Hand[1-I]).Z - Support.Z);
            Last = At;
        }
        TestTrue(FString::Printf(TEXT("Sleeve %d reaches %.1f cm, lift %.1f, max step %.2f cm"), I, Reach, SupportLift, MaxStep),
            Reach > 13.0 && SupportLift > 2.0 && MaxStep < 1.4 && Drift < 0.05 && FVector::Dist(Base, Last) < 1.5);
        Start(EMove::Fingers, I);
        const auto Knuckle = [&]() { return Rig->GetBoneQuaternion(Hand[I]).Inverse() * Rig->GetBoneQuaternion(Index[I]); };
        const FQuat Rest = Knuckle();
        for (int32 Frame = 0; Frame < 94; ++Frame) { Tick(); }
        TestTrue(TEXT("The index curls independently of the wrist"), FMath::RadiansToDegrees(Rest.AngularDistance(Knuckle())) > 7.0);
        for (int32 Frame = 0; Frame < 116; ++Frame) { Tick(); }
        TestTrue(TEXT("The finger releases without leaving a bend"), FMath::RadiansToDegrees(Rest.AngularDistance(Knuckle())) < 0.1);
    }

    Start(EMove::FarLook, 0);
    for (int32 Frame = 0; Frame < 53; ++Frame) { Tick(); }
    TestTrue(TEXT("Resting gaze is independent of viewer tracking"), Rig->ActivityPose.RestLook > 0.85
        && Rig->ActivityPose.EyeAim.Yaw < -0.5 && Rig->ActivityPose.Glance.IsNearlyZero(0.1));
    Start(EMove::Cuff, 1);
    for (int32 Frame = 0; Frame < 104; ++Frame) { Tick(); }
    Actor->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 30; ++Frame) { Tick(); }
    TestTrue(TEXT("A greeting interrupts the sleeve movement"), !Actor->HasMannerism()
        && Rig->ActivityPose.Cuff[1] == 0.0 && Rig->GestureWave > 0.8);

    Start(EMove::Cuff, 0);
    for (int32 Frame = 0; Frame < 104; ++Frame) { Tick(); }
    Actor->SetActivityContext({}, false, 0, false, FVector::ForwardVector, EPillowCompanionRoutine::Quiet);
    for (int32 Frame = 0; Frame < 40; ++Frame) { Tick(); }
    TestTrue(TEXT("Quiet mode puts both hands down"), !Actor->HasMannerism() && Rig->ActivityPose.Cuff[0] == 0.0
        && Rig->ActivityPose.OfferWrist[0] == 0.0 && Rig->ActivityPose.FingerRoll[0] == 0.0);

    // A late cuff reach used to postpone the yawn past the wind-down cue.
    // Exercise the boundary directly, independent of the random action order.
    Actor->SetActivityContext({}, false, 0);
    Actor->SetAutonomous(true);
    const FVector Nearby(167.0, 9.0, 126.0);
    Actor->Advance(1.0f / 30.0f, Nearby);
    Actor->QuietTime = 9.4f;
    Actor->YawnAfter = 13.7f;
    Actor->MannerDelay = 0.0f;
    Actor->ShiftClock = -2.0f;
    Actor->LegMotionTime = -1.5f;
    bool bReserved = true, bYawn = false;
    for (int32 Frame = 0; Frame < 250; ++Frame)
    {
        Actor->Advance(1.0f / 30.0f, Nearby);
        bReserved &= !Actor->HasMannerism();
        bYawn |= Rig->ActivityPose.Yawn > 0.5;
    }
    TestTrue(TEXT("A pending yawn has space to finish before wind-down"),
        bReserved && bYawn && Rig->ActivityPose.Yawn == 0.0);

    Owner->Destroy();
    return true;
}

#endif

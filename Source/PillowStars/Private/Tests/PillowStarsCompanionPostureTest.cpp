#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsMotionLibrary.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionPostureTest, "PillowStars.Companion.Posture",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionPostureTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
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
    if (!TestNotNull(TEXT("Seated rig"), Rig)) { Owner->Destroy(); return false; }

    const FVector Seat(0, 0, 53), Far(305, 0, 122), Right(62, 35, 124);
    const FName Head(TEXT("J_Bip_C_Head")), Hip(TEXT("J_Bip_C_Hips")), Eye(TEXT("J_Adj_R_FaceEye"));
    const FName Hand[] = {TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand")};
    const auto Start = [&]()
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetRoomBrightness(0.9f);
        Actor->SetAutonomous(true);
        Actor->SetActivityContext({}, false, 0.0f);
        Rig->RefreshBoneTransforms();
    };
    const auto Tick = [&](const FVector& Viewer)
    {
        Actor->Advance(1.0f / 60.0f, Viewer);
        Rig->RefreshBoneTransforms();
    };
    Start();
    FBox HeadPath(ForceInit), HipPath(ForceInit), Hands[] = {FBox(ForceInit), FBox(ForceInit)};
    double WorstStep = 0.0;
    int32 ShoulderFrame = INDEX_NONE, ElbowFrame = INDEX_NONE, WristFrame = INDEX_NONE;
    double PalmTurn = 0.0;
    FQuat Rest[2];
    FVector Last = Rig->GetBoneLocation(Head);
    for (int32 I = 0; I < 360; ++I)
    {
        Tick(Far);
        const FVector Current = Rig->GetBoneLocation(Head);
        WorstStep = FMath::Max(WorstStep, FVector::Dist(Last, Current));
        Last = Current;
        HeadPath += Current;
        HipPath += Rig->GetBoneLocation(Hip);
        for (int32 J = 0; J < 2; ++J)
        {
            Hands[J] += Rig->GetBoneLocation(Hand[J]);
            const auto& A = Rig->ActivityPose;
            if (ShoulderFrame == INDEX_NONE && A.ShoulderSet[J] > 0.40) { ShoulderFrame = I; }
            if (ElbowFrame == INDEX_NONE && A.ElbowSet[J] > 0.40) { ElbowFrame = I; }
            if (WristFrame == INDEX_NONE && A.WristSet[J] > 0.40) { WristFrame = I; }
            const FQuat Turn = Rig->GetBoneQuaternion(Hand[J]);
            if (I == 0) { Rest[J] = Turn; }
            PalmTurn = FMath::Max(PalmTurn, FMath::RadiansToDegrees(Rest[J].AngularDistance(Turn)));
        }
    }
    const double Travel = HeadPath.GetSize().Size();
    const double Wrist = FMath::Max(Hands[0].GetSize().Size(), Hands[1].GetSize().Size());
    TestTrue(FString::Printf(TEXT("Unprompted settling, head %.2f cm, step %.2f cm, wrist %.2f cm"), Travel, WorstStep, Wrist),
        Travel > 1.2 && Travel < 8.0 && WorstStep < 0.6 && Wrist > 0.6 && Wrist < 4.0
        && HipPath.GetSize().Size() < 0.05 && Actor->GetComponentLocation().Equals(Seat, 0.01));
    TestTrue(FString::Printf(TEXT("Shoulder, elbow then wrist at frames %d/%d/%d, palm turns %.2f deg"),
        ShoulderFrame, ElbowFrame, WristFrame, PalmTurn), ShoulderFrame >= 0 && ShoulderFrame + 4 < ElbowFrame
        && ElbowFrame + 4 < WristFrame && PalmTurn > 2.0 && PalmTurn < 12.0);

    Start();
    Tick(Far);
    const auto EyeLocal = [&]() { return Rig->GetBoneQuaternion(Head).Inverse() * Rig->GetBoneQuaternion(Eye); };
    const FQuat Initial = EyeLocal();
    for (int32 I = 0; I < 3; ++I) { Tick(Right); }
    const double Early = FMath::RadiansToDegrees(Initial.AngularDistance(EyeLocal()));
    TestTrue(TEXT("The eye bone acquires the direction before the neck turns"),
        Early > 2.0 && Early < 6.0 && FMath::Abs(Rig->ActivityPose.Glance.Yaw) < 1.0);
    for (int32 I = 0; I < 34; ++I) { Tick(Right); }
    TestTrue(TEXT("The head follows an approach"), Rig->ActivityPose.Glance.Yaw > 14.0);
    for (int32 I = 0; I < 115; ++I) { Tick(Right); }
    TestTrue(TEXT("The player can remain close without being followed"),
        Rig->ActivityPose.Glance.IsNearlyZero(0.1) && Rig->ActivityPose.EyeAim.IsNearlyZero(0.1));
    const auto L = PillowMotion::LookAround(0.50, 1), R = PillowMotion::LookAround(0.50, -1);
    TestTrue(TEXT("The ribcage turns partway, and a look can go in either direction"),
        FMath::Abs(L.Head.Yaw) > FMath::Abs(L.Chest.Yaw) + 4.0 && FMath::Abs(L.Head.Yaw + R.Head.Yaw) < 0.01);
    if (TestTrue(TEXT("Start standing arrival"), Actor->BeginDoorEntrance(FTransform::Identity)))
    {
        for (int32 I = 0; I < 45; ++I) { Tick(Far); }
        TestTrue(TEXT("A pause in the doorway is not idle standing"), Rig->ActivityPose.StandingShift == 0.0);
        Actor->FinishEntranceStanding();
        const FName Foot[] = {TEXT("J_Bip_L_Foot"), TEXT("J_Bip_R_Foot")};
        FBox Pelvis(ForceInit), Feet[] = {FBox(ForceInit), FBox(ForceInit)};
        for (int32 I = 0; I < 198; ++I)
        {
            Tick(Far);
            Pelvis += Rig->GetBoneLocation(Hip);
            for (int32 J = 0; J < 2; ++J) { Feet[J] += Rig->GetBoneLocation(Foot[J]); }
        }
        const double Slip = FMath::Max(Feet[0].GetSize().Size(), Feet[1].GetSize().Size());
        TestTrue(FString::Printf(TEXT("Standing weight transfer %.2f cm, ankle drift %.3f cm"), Pelvis.GetSize().Y, Slip),
            Pelvis.GetSize().Y > 0.7 && Pelvis.GetSize().Y < 2.0 && Slip < 0.12);
        Actor->SetActivityContext({}, true, 0.0f);
        for (int32 I = 0; I < 36; ++I) { Tick(Far); }
        TestTrue(TEXT("Interaction releases the resting posture"),
            FMath::Abs(Rig->ActivityPose.StandingShift) < 0.02 && Rig->ActivityPose.WristSet[0] + Rig->ActivityPose.WristSet[1] < 0.01);
    }
    Owner->Destroy();
    return true;
}

#endif

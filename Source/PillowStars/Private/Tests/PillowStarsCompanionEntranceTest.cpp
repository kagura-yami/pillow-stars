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
    for (int32 Distance = 1; Distance <= 13; ++Distance)
    {
        Walk(Distance);
    }
    TestTrue(TEXT("The first shoe lifts while the opposite shoe retains its planted position and facing"),
        Rig->GetBoneLocation(RightFoot).Equals(InitialRight, 1.0) && Rig->GetBoneLocation(LeftFoot).Z > InitialLeftHeight + 3.0
        && InitialRightFacing.AngularDistance(Rig->GetBoneQuaternion(RightFoot)) < FMath::DegreesToRadians(0.15));
    for (int32 Distance = 14; Distance <= 27; ++Distance)
    {
        Walk(Distance);
    }
    const FVector LeftPlanted = Rig->GetBoneLocation(LeftFoot);
    for (int32 Distance = 28; Distance <= 40; ++Distance)
    {
        Walk(Distance);
    }
    TestTrue(TEXT("The next planted foot remains fixed while the other lifts"),
        Rig->GetBoneLocation(LeftFoot).Equals(LeftPlanted, 1.0) && Rig->GetBoneLocation(RightFoot).Z > InitialRight.Z + 3.0);

    Companion->FinishEntranceStanding();
    for (int32 Frame = 0; Frame < 25; ++Frame) { Tick(); }
    FVector Head;
    double Distance = 0.0;
    TestTrue(TEXT("The standing arrival can be clicked with the head target"), !Companion->IsEntering() && Companion->IsStanding()
        && Companion->GetActionAnchor(Head) && Companion->RayHit(Viewer, Head - Viewer, Distance) && Distance > 0.0);

    const FTransform Seat(FVector(8.0, 0.0, 52.0));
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

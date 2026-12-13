#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionGreetingTest, "PillowStars.Companion.Greeting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionGreetingTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("A game world is available"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestNotNull(TEXT("Greeting rig is present"), Rig)) { Owner->Destroy(); return false; }

    // Sample the high part of the wave. Measure motion relative to the shoulder
    // so movement of the torso alone cannot pass this test.
    Actor->Place(FVector(30, 40, 50), FVector::ForwardVector);
    Actor->Advance(1.0f / 60.0f, FVector(190, 40, 126));
    Rig->RefreshBoneTransforms();
    const FName Shoulder(TEXT("J_Bip_R_UpperArm")), Elbow(TEXT("J_Bip_R_LowerArm"));
    const FName Wrist(TEXT("J_Bip_R_Hand")), Knuckle(TEXT("J_Bip_R_Middle1"));
    FBox Reach(ForceInit);
    int32 ElbowPeak = 0, ForearmPeak = 0, HandPeak = 0;
    double Forward = -1.0, Inward = 1.0, Palm = 1.0;
    double Return = -1.0, Echo = 1.0;
    Rig->GestureWave = 1.0;
    for (int32 Frame = 30; Frame <= 87; ++Frame)
    {
        Rig->GesturePhase = Frame / 60.0;
        Rig->RefreshBoneTransforms();
        const FVector Upper = Rig->GetBoneLocation(Elbow) - Rig->GetBoneLocation(Shoulder);
        const FVector Lower = Rig->GetBoneLocation(Wrist) - Rig->GetBoneLocation(Elbow);
        const double Swing = Lower.GetSafeNormal().Y;
        const double Fingers = (Rig->GetBoneLocation(Knuckle) - Rig->GetBoneLocation(Wrist)).GetSafeNormal().Y;
        Reach += Upper + Lower;
        if (Frame < 45)
        {
            if (Upper.X > Forward) { Forward = Upper.X; ElbowPeak = Frame; }
            if (Swing < Inward) { Inward = Swing; ForearmPeak = Frame; }
            if (Fingers < Palm) { Palm = Fingers; HandPeak = Frame; }
        }
        else if (Frame < 63) { Return = FMath::Max(Return, Fingers); }
        else { Echo = FMath::Min(Echo, Fingers); }
    }
    TestTrue(TEXT("The shoulder opens before the forearm turns and the hand follows"),
        ElbowPeak >= 30 && ForearmPeak >= ElbowPeak + 2 && HandPeak >= ForearmPeak + 2);
    TestTrue(TEXT("The wrist moves in depth and the second sweep is softer"),
        Reach.GetSize().X > 1.5 && Return - Echo > 0.15 && Echo > Palm + 0.02);
    // Hold lift and body time fixed. Only the arm's phase should change.
    Rig->GestureWave = 0.5;
    const auto SampleWrist = [&](double Phase)
    {
        Rig->GesturePhase = Phase;
        Rig->RefreshBoneTransforms();
        return Rig->GetBoneLocation(Wrist);
    };
    const FVector Rising = SampleWrist(0.25);
    const FVector Falling = SampleWrist(1.85);
    TestTrue(TEXT("The hand takes a different arc back to the lap"),
        FVector::Distance(Rising, Falling) > 0.65);
    TestTrue(TEXT("Resampling a gesture does not accumulate offsets"),
        FVector::Distance(Rising, SampleWrist(0.25)) < 0.02);
    Owner->Destroy();
    return true;
}

#endif

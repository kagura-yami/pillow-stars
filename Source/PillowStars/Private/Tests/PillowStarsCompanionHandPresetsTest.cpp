#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionHandPresetsTest, "PillowStars.Companion.HandPresets",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionHandPresetsTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Game world available"), World)) { return false; }
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestNotNull(TEXT("Seated motion rig available"), Rig)) { Owner->Destroy(); return false; }

    const FVector Seat(40.0, -90.0, 52.0);
    const FName Hands[] = {TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand")};
    const FName Elbows[] = {TEXT("J_Bip_L_LowerArm"), TEXT("J_Bip_R_LowerArm")};
    const FName Fingers[] = {TEXT("J_Bip_L_Middle1"), TEXT("J_Bip_R_Middle1")};
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const auto Check = [&](const TCHAR* Avatar)
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->Advance(0.016f, Seat + FVector(180.0, 20.0, 70.0));
        Rig->RefreshBoneTransforms();
        const FVector Origin = Rig->GetBoneLocation(Hips);
        const FName Blink(TEXT("Blink")), Smile(TEXT("CompanionSmile")), A(TEXT("CompanionMouthA"));
        const FName O(TEXT("CompanionMouthO")), Joy(TEXT("CompanionJoy")), Relax(TEXT("CompanionRelax"));
        const FName Brow(TEXT("CompanionBrow"));
        for (const FName& Control : {Blink, Smile, A, O, Joy, Relax, Brow})
        {
            TestNotNull(FString(Avatar) + TEXT(" supports ") + Control.ToString(),
                Rig->GetSkeletalMeshAsset()->FindMorphTarget(Control));
        }
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const bool bYawn = Side == 1;
            const FVector Lap = Rig->GetBoneLocation(Hands[Side]);
            const FVector Free = Rig->GetBoneLocation(Hands[1 - Side]);
            FVector Previous = Lap;
            FVector PreviousElbow = Rig->GetBoneLocation(Elbows[Side]);
            double MaxStep = 0.0, MaxElbow = 0.0, FreeDrift = 0.0;
            bool bSeated = true;
            const int32 Count = bYawn ? 216 : 148;
            double& Progress = bYawn ? Rig->ActivityPose.Yawn : Rig->ActivityPose.Thanks;
            const FString Name = FString(Avatar) + (bYawn ? TEXT(" yawn") : TEXT(" thanks"));
            for (int32 Frame = 1; Frame <= Count; ++Frame)
            {
                Progress = static_cast<double>(Frame) / Count;
                Rig->RefreshBoneTransforms();
                const FVector Hand = Rig->GetBoneLocation(Hands[Side]);
                const FVector Elbow = Rig->GetBoneLocation(Elbows[Side]);
                bSeated &= Rig->GetBoneLocation(Hips).Equals(Origin, 0.02)
                    && !Hand.ContainsNaN() && !Elbow.ContainsNaN();
                MaxStep = FMath::Max(MaxStep, FVector::Distance(Hand, Previous));
                MaxElbow = FMath::Max(MaxElbow, FVector::Distance(Elbow, PreviousElbow));
                FreeDrift = FMath::Max(FreeDrift, FVector::Distance(Free, Rig->GetBoneLocation(Hands[1 - Side])));
                Previous = Hand;
                PreviousElbow = Elbow;
                if (Frame == Count / 2)
                {
                    const FVector Knuckle = Rig->GetBoneLocation(Fingers[Side]);
                    const FVector Head = Rig->GetBoneLocation(TEXT("J_Bip_C_Head"));
                    const FVector Chest = Rig->GetBoneLocation(TEXT("J_Bip_C_Chest"));
                    const FVector Offset = Knuckle - (bYawn ? Head : Chest);
                    const double Sleeve = FCString::Strcmp(Avatar, TEXT("Chiffon")) == 0 ? 5.5
                        : (FCString::Strcmp(Avatar, TEXT("Lime")) == 0 ? 3.6 : 0.0);
                    const bool bContact = bYawn
                        ? Offset.X > 11.0 && Offset.X < 21.0 && FMath::Abs(Offset.Z + Sleeve) < 5.0
                        : Offset.X > 9.0 && Offset.X < 23.0 && Offset.Z > 1.0 && Knuckle.Z < Head.Z - 6.0;
                    TestTrue(Name + TEXT(" knuckles aligned with the intended contact ") + Offset.ToString(),
                        bContact && FMath::Abs(Offset.Y) < 9.0 && Hand.Z > Lap.Z + 9.0);
                }
            }
            Progress = 0.0;
            TestTrue(Name + FString::Printf(TEXT(" smooth motion, wrist %.2f elbow %.2f lap %.2f cm"),
                MaxStep, MaxElbow, FreeDrift), MaxStep < 2.5 && MaxElbow < 2.5 && FreeDrift < 1.0
                && bSeated && Previous.Equals(Lap, 0.05));
        }

        const FVector Viewer = Seat + FVector(160.0, 12.0, 72.0);
        Actor->SetAutonomous(true);
        Actor->SetActivityContext({}, false, 0.5f);
        bool bNormalWeights = true;
        const auto Tick = [&]()
        {
            Actor->Advance(1.0f / 30.0f, Viewer);
            Rig->RefreshBoneTransforms();
            bNormalWeights &= Rig->GetMorphTarget(Blink) + Rig->GetMorphTarget(Joy) + Rig->GetMorphTarget(Relax) < 1.005f
                && Rig->GetMorphTarget(Smile) + Rig->GetMorphTarget(A) + Rig->GetMorphTarget(O) < 1.005f;
        };
        Tick();
        FVector Head, Chest;
        if (!TestTrue(TEXT("Seat exposes a head target"), Actor->GetHandContactTargets(Head, Chest))) { return; }
        Actor->ReactToHandContact(false, Head + FVector(0, 4, 1));
        bool bSurprised = false, bBlinkedAgain = false;
        for (int32 Frame = 0; Frame < 220; ++Frame)
        {
            Tick();
            bSurprised |= Frame < 10 && Rig->GetMorphTarget(O) > 0.10f && Rig->GetMorphTarget(Brow) > 0.10f;
            bBlinkedAgain |= Frame > 30 && Rig->GetMorphTarget(Blink) > 0.90f;
        }
        TestTrue(FString(Avatar) + TEXT(" recovers spontaneous blinks after a tap"),
            bSurprised && bBlinkedAgain && Rig->GetMorphTarget(O) < 0.01f);
        Actor->ReactToHandContact(true, Head + FVector(0, 1, 5));
        float PeakJoy = 0.0f;
        for (int32 Frame = 0; Frame < 86; ++Frame)
        {
            Tick();
            PeakJoy = FMath::Max(PeakJoy, Rig->GetMorphTarget(Joy));
        }
        TestTrue(FString(Avatar) + TEXT(" answers a stroke and returns to neutral"),
            PeakJoy > 0.8f && Rig->ActivityPose.Thanks == 0.0 && Rig->GetMorphTarget(Joy) < 0.01f);
        Actor->ReactToHandContact(true, Head + FVector(0, 1, 5));
        Tick();
        TestTrue(TEXT("Repeated strokes do not restart the bow"), Rig->ActivityPose.Thanks == 0.0);
        Actor->SetActivityContext({}, true, 0.5f);
        bool bUnasked = false;
        for (int32 Frame = 0; Frame < 480; ++Frame) { Tick(); bUnasked |= Rig->ActivityPose.Yawn > 0.0; }
        TestFalse(TEXT("Panel manipulation inhibits idle yawns"), bUnasked);
        Actor->SetActivityContext({}, false, 0.5f);
        bool bIntake = false, bRelease = false;
        for (int32 Frame = 0; Frame < 555; ++Frame)
        {
            Tick();
            bIntake |= Rig->ActivityPose.Yawn > 0.36 && Rig->GetMorphTarget(A) > 0.45f && Rig->GetMorphTarget(Blink) > 0.99f;
            bRelease |= bIntake && Rig->GetMorphTarget(O) > 0.18f && Rig->GetMorphTarget(A) < 0.2f;
        }
        TestTrue(FString(Avatar) + TEXT(" spontaneously yawns in quiet, then lowers the hand and closes the mouth"),
            bIntake && bRelease && Rig->ActivityPose.Yawn == 0.0 && Rig->GetMorphTarget(A) < 0.01f
            && Rig->GetMorphTarget(O) < 0.01f && bNormalWeights);
        Actor->SetActivityContext({}, false, 0.5f, false, FVector::ForwardVector, EPillowCompanionRoutine::Drowsy);
        Actor->RequestGesture(EPillowCompanionGesture::Yawn);
        Tick();
        TestTrue(TEXT("Explicit wind-down remains quiet"), Rig->ActivityPose.Yawn == 0.0 && Rig->ActivityPose.Thanks == 0.0);
        Actor->SetActivityContext({}, false, 0.5f);
        Actor->SetAutonomous(false);
    };
    Check(TEXT("Victoria"));
    if (FParse::Param(FCommandLine::Get(), TEXT("PillowRequireLocalAvatars")))
    {
        for (const TCHAR* Avatar : {TEXT("Eku"), TEXT("Lime"), TEXT("Chiffon"), TEXT("Chocolat")})
        {
            const FString Folder = FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar;
            if (TestTrue(Folder, Actor->SetAvatarRig(Folder))) { Check(Avatar); }
        }
    }
    Owner->Destroy();
    return true;
}

#endif

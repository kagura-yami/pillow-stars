#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionSeatedTest, "PillowStars.Companion.SeatedMotion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionSeatedTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld())
        {
            World = Context.World();
            break;
        }
    }
    if (!TestNotNull(TEXT("A game world is available"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    const FVector Seat(45.0, 60.0, 52.0);
    Companion->Place(Seat, FVector::ForwardVector);
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Seated motion uses the bundled rig"), Rig && Rig->GetSkeletalMeshAsset()))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Viewer = Seat + FVector(156.0, 0.0, 76.0);
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const FName Elbow[] = {TEXT("J_Bip_L_LowerArm"), TEXT("J_Bip_R_LowerArm")};
    const FName Hand[] = {TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand")};
    const FName Foot[] = {TEXT("J_Bip_L_Foot"), TEXT("J_Bip_R_Foot")};
    constexpr float Step = 1.0f / 60.0f;
    const auto Sample = [&]()
    {
        Companion->Advance(Step, Viewer);
        Rig->RefreshBoneTransforms();
    };
    Sample();
    const FVector Pelvis = Rig->GetBoneLocation(Hips);
    const auto Planted = [&]()
    {
        return Rig->GetBoneLocation(Hips).Equals(Pelvis, 0.05) && Companion->GetComponentLocation().Equals(Seat, 0.01);
    };
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    FVector Previous = Rig->GetBoneLocation(Hand[1]);
    double LargestStep = 0.0;
    FBox Sweep(ForceInit);
    bool bPlanted = true;
    for (int32 Frame = 0; Frame < 140; ++Frame)
    {
        Sample();
        const FVector Wrist = Rig->GetBoneLocation(Hand[1]);
        LargestStep = FMath::Max(LargestStep, FVector::Distance(Previous, Wrist));
        Previous = Wrist;
        bPlanted &= Planted();
        if (Rig->GestureWave > 0.99) { Sweep += Wrist; }
    }
    TestTrue(FString::Printf(TEXT("The forearm participates in the wave without a hand snap (%.2f cm sweep, %.2f cm step)"),
        Sweep.GetSize().Y, LargestStep), Sweep.IsValid && Sweep.GetSize().Y > 0.8 && Sweep.GetSize().Y < 5.0 && LargestStep < 3.6);

    Companion->RequestGesture(EPillowCompanionGesture::Stretch);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        Previous = Rig->GetBoneLocation(Elbow[Side]);
        LargestStep = 0.0;
        for (int32 Frame = 0; Frame < 140; ++Frame)
        {
            Sample();
            const FVector Current = Rig->GetBoneLocation(Elbow[Side]);
            LargestStep = FMath::Max(LargestStep, FVector::Distance(Previous, Current));
            Previous = Current;
            bPlanted &= Planted();
        }
        TestTrue(FString::Printf(TEXT("Elbow eases into and out of a stretch (%.2f cm step)"), LargestStep),
            LargestStep > 0.1 && LargestStep < 3.6);
        if (Side == 0) { Companion->RequestGesture(EPillowCompanionGesture::Stretch); }
    }

    // Drive both invitation targets directly. The autonomous scheduler randomly chooses
    // the available side and a single still cannot catch the elbow snap on release.
    auto& Pose = Rig->ActivityPose;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        Pose.InvitePoint = Seat + FVector(-10.0, Side == 0 ? -38.0 : 38.0, 0.0);
        Previous = Rig->GetBoneLocation(Elbow[Side]);
        LargestStep = 0.0;
        double Height[3]{};
        double PeakBend = 0.0, RearClearance = 100.0;
        const FName Middle(Side == 0 ? TEXT("J_Bip_L_Middle1") : TEXT("J_Bip_R_Middle1"));
        for (int32 Frame = 0; Frame <= 222; ++Frame)
        {
            Pose.CueTime = Frame / 60.0;
            Pose.Invite = FMath::SmoothStep(0.0, 0.51, Pose.CueTime) * (1.0 - FMath::SmoothStep(2.97, 3.70, Pose.CueTime));
            Rig->RefreshBoneTransforms();
            const FVector Current = Rig->GetBoneLocation(Elbow[Side]);
            LargestStep = FMath::Max(LargestStep, FVector::Distance(Previous, Current));
            Previous = Current;
            bPlanted &= Planted();
            const FVector Wrist = Rig->GetBoneLocation(Hand[Side]);
            const double Z = Wrist.Z - Seat.Z;
            if (Frame >= 54 && Frame <= 120)
            {
                const FVector Fingers = Rig->GetBoneLocation(Middle) - Wrist;
                PeakBend = FMath::Max(PeakBend, FMath::RadiansToDegrees(
                    FMath::Acos((Wrist - Current).GetSafeNormal() | Fingers.GetSafeNormal())));
                RearClearance = FMath::Min(RearClearance, Wrist.X - Current.X);
            }
            if (Frame == 54) { Height[0] = Z; }
            if (Frame == 73) { Height[1] = Z; }
            if (Frame == 93) { Height[2] = Z; }
        }
        TestTrue(FString::Printf(TEXT("Two light pats stay above the mattress (%.2f / %.2f / %.2f cm, elbow step %.2f cm)"),
            Height[0], Height[1], Height[2], LargestStep), LargestStep < 3.0
            && FMath::Min(Height[0], Height[2]) >= 0.0 && FMath::Max(Height[0], Height[2]) < 6.0
            && Height[1] > FMath::Max(Height[0], Height[2]) + 2.0);
        TestTrue(FString::Printf(TEXT("Elbow stays behind the wrist (%.2f cm), bend %.2f degrees"), RearClearance, PeakBend),
            RearClearance > 0.0 && PeakBend > 0.0 && PeakBend < 68.0);
    }

    Pose.Dangle = 0.68;
    Pose.Clock = 0.0;
    Rig->RefreshBoneTransforms();
    FVector PriorFeet[] = {Rig->GetBoneLocation(Foot[0]), Rig->GetBoneLocation(Foot[1])};
    int32 StillFrames = 0;
    double PeakTravel = 0.0;
    for (int32 Frame = 1; Frame <= 480; ++Frame)
    {
        Pose.Clock = Frame / 60.0;
        Rig->RefreshBoneTransforms();
        double Travel = 0.0;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FVector Current = Rig->GetBoneLocation(Foot[Side]);
            Travel += FVector::Distance(Current, PriorFeet[Side]);
            PriorFeet[Side] = Current;
        }
        if (Travel < 0.001) { ++StillFrames; }
        PeakTravel = FMath::Max(PeakTravel, Travel);
        bPlanted &= Planted();
    }
    TestTrue(TEXT("The dangling feet pause between bouts"), StillFrames >= 30 && PeakTravel > 0.04);
    TestTrue(TEXT("Seated gestures leave the pelvis and seat fixed"), bPlanted);
    Owner->Destroy();
    return true;
}

#endif

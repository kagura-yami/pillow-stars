#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsGarmentTest, "PillowStars.Companion.Garment",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsGarmentTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active game world"), World)) { return false; }
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Bundled motion rig"), Rig && Rig->GetSkeletalMeshAsset()))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Top(0, 0, 53);
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), FVector::ForwardVector, FVector(100, 68.5, 11)};
    const auto Sample = [&]()
    {
        Actor->Advance(1.0f / 60.0f, FVector(0, -245, 126));
        Rig->RefreshBoneTransforms();
    };
    const auto Check = [&](const FString& Avatar, bool bFlounce)
    {
        Actor->Place(Top + FVector(6.5, -58.5, 0), -FVector::RightVector);
        Actor->SetBedOccluder(Bed);
        Sample();
        TArray<FName> Bones;
        for (const FString& Side : {FString(TEXT("L")), FString(TEXT("R"))})
        {
            const FName Front(*(bFlounce ? TEXT("J_Sec_") + Side + TEXT("_SkirtFront1")
                                          : TEXT("Skirt_1_") + Side + TEXT("_002")));
            const FName Hip(*(TEXT("J_Bip_") + Side + TEXT("_UpperLeg")));
            if (!TestTrue(Avatar + TEXT(" thigh and front chain ") + Side,
                Rig->GetBoneIndex(Front) != INDEX_NONE && Rig->GetBoneIndex(Hip) != INDEX_NONE)) { return; }
            Bones.Add(Front);
            const double Clearance = Rig->GetBoneLocation(Front).Z - Rig->GetBoneLocation(Hip).Z;
            TestTrue(Avatar + Side + FString::Printf(TEXT(" seated front clears thigh (%.2f cm)"), Clearance),
                Clearance > 5.0);
            if (bFlounce)
            {
                const FName Hem(*(TEXT("J_Sec_") + Side + TEXT("_SkirtSide2_end")));
                TestTrue(Avatar + Side + TEXT(" hem rests above mattress"), Rig->GetBoneIndex(Hem) != INDEX_NONE
                    && Rig->GetBoneLocation(Hem).Z > Top.Z + 2.0);
                Bones.Add(Hem);
            }
        }
        TArray<FVector> Previous;
        for (FName Bone : Bones) { Previous.Add(Rig->GetBoneLocation(Bone)); }
        Actor->TransitionTo(FTransform(FQuat::Identity, Top), EPillowCompanionPose::Supine, Bed);
        bool bStable = true;
        double MaxStep = 0.0;
        for (int32 Frame = 0; Frame < 336; ++Frame)
        {
            Sample();
            for (int32 I = 0; I < Bones.Num(); ++I)
            {
                const FVector Point = Rig->GetBoneLocation(Bones[I]);
                bStable &= !Point.ContainsNaN();
                MaxStep = FMath::Max(MaxStep, FVector::Distance(Point, Previous[I]));
                Previous[I] = Point;
            }
            // A second evaluation for the same tracked frame must not integrate drag again.
            if (Frame % 30 == 0)
            {
                Rig->RefreshBoneTransforms();
                for (int32 I = 0; I < Bones.Num(); ++I)
                {
                    bStable &= Previous[I].Equals(Rig->GetBoneLocation(Bones[I]), 0.01);
                }
            }
        }
        TestTrue(Avatar + TEXT(" finite and repeatable samples"), bStable);
        TestTrue(Avatar + FString::Printf(TEXT(" continuous transfer (%.2f cm peak step)"), MaxStep),
            MaxStep > 0.1 && MaxStep < 5.0 && Actor->GetCompanionPose() == EPillowCompanionPose::Supine
            && !Actor->IsTransitioningPose());
    };
    Check(TEXT("Victoria"), true);
    if (FParse::Param(FCommandLine::Get(), TEXT("PillowRequireLocalAvatars")))
    {
        for (const TCHAR* Avatar : {TEXT("Lime"), TEXT("Chocolat")})
        {
            const FString Folder = FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar;
            if (TestTrue(Folder, Actor->SetAvatarRig(Folder))) { Check(Avatar, false); }
        }
    }
    Owner->Destroy();
    return true;
}

#endif

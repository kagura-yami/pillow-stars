#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsTrackedHand.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsTrackedHandTest, "PillowStars.Companion.TrackedHandMesh",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsTrackedHandTest::RunTest(const FString& Parameters)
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
    if (!TestNotNull(TEXT("A game world is available"), World))
    {
        return false;
    }

    const EControllerHand Sides[] = { EControllerHand::Left, EControllerHand::Right };
    for (const EControllerHand Side : Sides)
    {
        AActor* Owner = World->SpawnActor<AActor>();
        UPillowStarsTrackedHand* Mesh = NewObject<UPillowStarsTrackedHand>(Owner);
        Owner->SetRootComponent(Mesh);
        const bool bRight = Side == EControllerHand::Right;
        const TCHAR* Name = bRight ? TEXT("Right") : TEXT("Left");
        if (!TestTrue(FString::Printf(TEXT("%s mesh maps all OpenXR joints"), Name), Mesh->SetTrackedSide(Side)))
        {
            Owner->Destroy();
            continue;
        }
        Mesh->RegisterComponent();

        FXRHandTrackingState Pose;
        Pose.Hand = Side;
        Pose.XRSpaceType = EXRSpaceType::UnrealWorldSpace;
        Pose.TrackingStatus = ETrackingStatus::Tracked;
        Pose.bValid = true;
        const FVector Wrist(85, bRight ? 37.0 : -37.0, 110);
        const FQuat WristRotation(FVector::UpVector, 0.63);
        const FQuat TipRotation = WristRotation * FQuat(FVector::ForwardVector, 0.24);
        for (int32 Joint = 0; Joint < EHandKeypointCount; ++Joint)
        {
            const FVector Offset(2.0 + Joint * 0.55, Joint % 4 - 1.5, Joint % 3 - 1.0);
            Pose.HandKeyLocations.Add(Wrist + WristRotation.RotateVector(Offset));
            Pose.HandKeyRotations.Add(WristRotation);
        }
        const int32 WristJoint = static_cast<int32>(EHandKeypoint::Wrist);
        const int32 TipJoint = static_cast<int32>(EHandKeypoint::IndexTip);
        Pose.HandKeyLocations[WristJoint] = Wrist;
        Pose.HandKeyRotations[TipJoint] = TipRotation;

        TestTrue(FString::Printf(TEXT("%s tracked world joints are usable"), Name),
            UPillowStarsTrackedHand::HasTrackedJoints(Pose, 1.0));
        FXRHandTrackingState InvalidTip = Pose;
        InvalidTip.HandKeyLocations[TipJoint] = FVector::ZeroVector;
        TestFalse(FString::Printf(TEXT("%s transient default position cannot reach the touch detector"), Name),
            UPillowStarsTrackedHand::HasTrackedJoints(InvalidTip, 1.0));
        FXRHandTrackingState FlatPose = Pose;
        FlatPose.HandKeyLocations.Init(Wrist, EHandKeypointCount);
        TestFalse(FString::Printf(TEXT("%s collapsed palm does not become an active hand"), Name),
            UPillowStarsTrackedHand::HasTrackedJoints(FlatPose, 1.0));

        Mesh->UpdateTrackedPose(Pose, 1.0);
        TestTrue(FString::Printf(TEXT("%s hand stays hidden through initial acquisition"), Name), Mesh->bHiddenInGame);
        Mesh->UpdateTrackedPose(Pose, 1.0);
        const FTransform Tip = Mesh->GetBoneTransform(FName(bRight ? TEXT("right_index_tip") : TEXT("left_index_tip")));
        TestTrue(FString::Printf(TEXT("%s index fingertip matches its tracked world pose"), Name),
            !Mesh->bHiddenInGame && Tip.GetLocation().Equals(Pose.HandKeyLocations[TipJoint], 0.01)
            && Tip.GetRotation().Equals(TipRotation, 0.001));

        Pose.TrackingStatus = ETrackingStatus::NotTracked;
        Mesh->UpdateTrackedPose(Pose, 1.0);
        TestTrue(FString::Printf(TEXT("%s hand drops immediately if tracking is lost"), Name), Mesh->bHiddenInGame);
        Pose.TrackingStatus = ETrackingStatus::Tracked;
        Mesh->UpdateTrackedPose(Pose, 1.0);
        TestTrue(FString::Printf(TEXT("%s hand hides during reacquisition"), Name), Mesh->bHiddenInGame);
        Mesh->UpdateTrackedPose(Pose, 1.0);
        TestFalse(FString::Printf(TEXT("%s hand returns after valid poses resume"), Name), Mesh->bHiddenInGame);

        Mesh->HideTrackedPose();
        Mesh->UpdateTrackedPose(Pose, 1.0);
        TestTrue(FString::Printf(TEXT("%s hand clears its acquisition when explicitly hidden"), Name), Mesh->bHiddenInGame);
        Owner->Destroy();
    }
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionProximityTest, "PillowStars.Companion.Proximity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionProximityTest::RunTest(const FString& Parameters)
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

    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();

    UStaticMeshComponent* Awake = nullptr;
    UStaticMeshComponent* Resting = nullptr;
    UStaticMeshComponent* LyingAwake = nullptr;
    UStaticMeshComponent* LyingResting = nullptr;
    USkeletalMeshComponent* MotionRig = Owner->FindComponentByClass<USkeletalMeshComponent>();
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Owner);
    for (UStaticMeshComponent* Part : Meshes)
    {
        if (const UStaticMesh* Mesh = Part->GetStaticMesh())
        {
            const FName Name = Mesh->GetFName();
            if (Name == TEXT("SeatedOpen")) { Awake = Part; }
            if (Name == TEXT("SeatedClosed")) { Resting = Part; }
            if (Name == TEXT("LyingOpen")) { LyingAwake = Part; }
            if (Name == TEXT("LyingClosed")) { LyingResting = Part; }
        }
    }
    UMeshComponent* Displayed = MotionRig ? static_cast<UMeshComponent*>(MotionRig) : Awake;
    UMaterialInstanceDynamic* Material = Displayed ? Cast<UMaterialInstanceDynamic>(Displayed->GetMaterial(0)) : nullptr;
    if (!TestTrue(TEXT("Both seated poses and the opacity material are loaded"), Awake && Resting && Material))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Seat(15.0, -30.0, 60.0);
    Companion->Place(Seat, FVector::RightVector);
    const FBox& Bounds = Companion->GetSeatedBounds();
    const auto LookFrom = [&](double Gap, bool bTracked = true)
    {
        FVector EyeInPose = Bounds.GetCenter();
        EyeInPose.X = Bounds.Max.X + Gap;
        const FVector Eye = Awake->GetComponentTransform().TransformPosition(EyeInPose);
        Companion->Advance(0.0f, Eye, bTracked);
    };
    const auto Opacity = [&] { return Material->K2_GetScalarParameterValue(TEXT("CompanionFade")); };
    const auto AwakeVisible = [&] { return MotionRig ? MotionRig->IsVisible() : Awake->IsVisible(); };
    const auto RestVisible = [&] { return MotionRig ? MotionRig->IsVisible() : Resting->IsVisible(); };

    LookFrom(70.0);
    TestTrue(TEXT("Leaning within the old cutoff leaves the awake pose fully visible"),
        AwakeVisible() && (MotionRig || !Resting->IsVisible()) && FMath::IsNearlyEqual(Opacity(), 1.0f));
    LookFrom(26.0);
    TestTrue(TEXT("Close approach softens the visible pose without starting goodnight"),
        AwakeVisible() && !Companion->IsResting() && FMath::IsNearlyEqual(Opacity(), 0.5f));
    LookFrom(10.0);
    TestTrue(TEXT("Near clipping hides the mesh while retaining the seat"),
        !AwakeVisible() && !RestVisible() && Companion->IsPlaced() && FMath::IsNearlyZero(Opacity()));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away restores the original seat and full opacity"),
        Companion->GetComponentLocation().Equals(Seat) && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));

    LookFrom(70.0, false);
    TestTrue(TEXT("Tracking loss hides the mesh immediately"), !AwakeVisible() && FMath::IsNearlyZero(Opacity()));
    LookFrom(70.0);
    TestTrue(TEXT("A valid viewer restores the awake pose"), AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));

    Companion->SetSessionFade(0.41f);
    LookFrom(26.0);
    TestTrue(TEXT("Goodnight and proximity multiply while the closed pose is visible"),
        Companion->IsResting() && RestVisible() && (MotionRig || !Awake->IsVisible())
        && FMath::IsNearlyEqual(Opacity(), 0.25f, 0.001f));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away does not undo a goodnight fade"), RestVisible() && FMath::IsNearlyEqual(Opacity(), 0.5f));

    if (TestTrue(TEXT("The shipped companion includes the motion rig"), MotionRig != nullptr))
    {
        TestTrue(TEXT("The companion material renders morph targets"),
            Material->GetMaterial()->GetUsageByFlag(MATUSAGE_MorphTargets));
        Companion->Place(Seat, FVector::RightVector);
        const FTransform Mattress(FRotator::ZeroRotator, FVector(60.0, 25.0, 60.0));
        const FVector Viewer(120.0, -190.0, 180.0);
        const auto AdvanceInFrames = [&](int32 FrameCount)
        {
            for (int32 Frame = 0; Frame < FrameCount; ++Frame)
            {
                Companion->Advance(1.0f / 30.0f, Viewer);
            }
        };
        Companion->TransitionTo(Mattress, EPillowCompanionPose::Supine, {});
        TestTrue(TEXT("The seated companion starts a timed animation"), Companion->IsTransitioningPose());
        AdvanceInFrames(54);
        TestTrue(TEXT("The moving pose samples the clip and transfers onto the mattress"),
            Companion->IsTransitioningPose() && FMath::IsNearlyEqual(MotionRig->GetPosition(), 1.8f, 0.01f)
            && !Companion->GetComponentLocation().Equals(Seat) && !Companion->GetComponentLocation().Equals(Mattress.GetLocation()));
        const float TimeBeforeHitch = MotionRig->GetPosition();
        const FVector ShiftBeforeHitch = Companion->GetComponentLocation();
        Companion->Advance(0.4f, Viewer);
        const float MotionStep = MotionRig->GetPosition() - TimeBeforeHitch;
        const double WorldStep = FVector::Dist(Companion->GetComponentLocation(), ShiftBeforeHitch);
        TestTrue(FString::Printf(TEXT("The long frame advances %.3f s and shifts %.2f cm"), MotionStep, WorldStep),
            FMath::IsNearlyEqual(MotionStep, 1.0f / 15.0f, 0.001f) && WorldStep < 3.0);
        AdvanceInFrames(114);
        TestTrue(TEXT("The back pose settles on the mattress and closes the eyes"), !Companion->IsTransitioningPose()
            && Companion->GetComponentLocation().Equals(Mattress.GetLocation())
            && FMath::IsNearlyEqual(MotionRig->GetMorphTarget(TEXT("Blink")), 1.0f));

        Companion->TransitionTo(Mattress, EPillowCompanionPose::Prone, {});
        AdvanceInFrames(122);
        TestTrue(TEXT("A turn to prone passes through the side clip"), Companion->IsTransitioningPose());
        AdvanceInFrames(125);
        TestTrue(TEXT("The prone turn finishes on the original mattress anchor"), !Companion->IsTransitioningPose()
            && Companion->GetCompanionPose() == EPillowCompanionPose::Prone
            && Companion->GetComponentLocation().Equals(Mattress.GetLocation()));
        Companion->TransitionTo(FTransform(FVector::RightVector.Rotation(), Seat), EPillowCompanionPose::Seated, {});
        AdvanceInFrames(380);
        TestTrue(TEXT("The clips reverse to restore the original seat"), !Companion->IsTransitioningPose()
            && Companion->GetComponentLocation().Equals(Seat) && !Companion->IsLyingDown());

        const FVector FixtureSeat(290.0, 70.5, -82.4);
        const FVector FixtureBack(296.5, 12.0, -82.4);
        const FVector FixtureView(220.0, 192.0, -8.0);
        const FVector LocalPalmPivot(-26.0, -32.5, 0.0);
        const FVector PalmPivot(322.5, 44.5, -82.4);
        Companion->SetSessionFade(1.0f);
        Companion->Place(FixtureSeat, FVector::RightVector);
        Companion->Advance(0.0f, FixtureView);
        Companion->TransitionTo(FTransform(FRotator(0, 180, 0), FixtureBack), EPillowCompanionPose::Supine, {});
        FVector Midpoint = FixtureSeat;
        double PivotDrift = 0.0;
        double PelvisRadiusError = 0.0;
        double PalmOffset = 0.0;
        double LiftedPelvis = 0.0;
        int32 ArcSamples = 0;
        for (int32 Frame = 2; Frame <= 162; ++Frame)
        {
            Companion->Advance(1.0f / 30.0f, FixtureView);
            if (Frame == 79)
            {
                Midpoint = Companion->GetComponentLocation();
            }
            const double Turn = FMath::FindDeltaAngleDegrees(90.0, Companion->GetComponentRotation().Yaw);
            if (Turn < 15.0 || Turn > 75.0)
            {
                continue;
            }

            ++ArcSamples;
            MotionRig->RefreshBoneTransforms();
            const FVector RootPivot = Companion->GetComponentTransform().TransformPosition(LocalPalmPivot);
            const FVector Hips = MotionRig->GetBoneLocation(TEXT("J_Bip_C_Hips"));
            const FVector LeftWrist = MotionRig->GetBoneLocation(TEXT("J_Bip_L_Hand"));
            PivotDrift = FMath::Max(PivotDrift, FVector::Dist2D(RootPivot, PalmPivot));
            PelvisRadiusError = FMath::Max(PelvisRadiusError, FMath::Abs(FVector::Dist2D(Hips, PalmPivot) - LocalPalmPivot.Size2D()));
            PalmOffset = FMath::Max(PalmOffset, FVector::Dist2D(LeftWrist, PalmPivot));
            LiftedPelvis = FMath::Max(LiftedPelvis, Hips.Z - FixtureSeat.Z);
        }
        TestTrue(TEXT("The planted palm is the same center as the pivot of the body"),
            ArcSamples > 20 && PivotDrift < 0.25 && PelvisRadiusError < 1.0 && PalmOffset < 3.0);
        TestTrue(TEXT("The pelvis lifts while the legs swing around the palm"), LiftedPelvis > 17.0 && LiftedPelvis < 24.0);

        Companion->TransitionTo(FTransform(FRotator(0, 90, 0), FixtureSeat), EPillowCompanionPose::Seated, {});
        for (int32 Frame = 0; Frame < 78; ++Frame)
        {
            Companion->Advance(1.0f / 30.0f, FixtureView);
        }
        TestTrue(TEXT("Sitting up follows the same arc in reverse"), Companion->GetComponentLocation().Equals(Midpoint, 0.1));
    }
    else if (TestTrue(TEXT("Both lying poses load on the normal companion component"),
        Companion->CanLieDown() && LyingAwake && LyingResting))
    {
        const FVector Mattress(40.0, 60.0, 32.0);
        const FVector MattressViewer = Mattress + FVector(0.0, 120.0, 60.0);
        Companion->Place(Mattress, FVector::ForwardVector, false, true);
        Companion->Advance(0.0f, MattressViewer);
        TestTrue(TEXT("Lying loads a distinct pose at mattress height"),
            Companion->IsLyingDown() && LyingAwake->IsVisible() && !Awake->IsVisible() && !Resting->IsVisible()
            && Companion->GetLyingBounds().Min.Z >= 0.0 && Companion->GetLyingBounds().Min.Z <= 1.0);
        Companion->SetSessionFade(0.55f);
        TestTrue(TEXT("Goodnight switches to closed eyes in the lying pose"),
            Companion->IsResting() && LyingResting->IsVisible() && !LyingAwake->IsVisible());
        Companion->Place(Seat, FVector::RightVector);
        LookFrom(70.0);
        TestTrue(TEXT("Sitting up restores the seated pose and position"),
            !Companion->IsLyingDown() && Awake->IsVisible() && !LyingResting->IsVisible()
            && Companion->GetComponentLocation().Equals(Seat));
    }

    Owner->Destroy();
    return true;
}

#endif

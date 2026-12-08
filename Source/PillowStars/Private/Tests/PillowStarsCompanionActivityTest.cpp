#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionProps.h"

#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionActivityTest, "PillowStars.Companion.Activity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionActivityTest::RunTest(const FString& Parameters)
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
    if (!TestNotNull(TEXT("The activity test has a game world"), World))
    {
        return false;
    }

    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();

    UPillowStarsCompanionRig* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    UPillowStarsCompanionProps* Props = Owner->FindComponentByClass<UPillowStarsCompanionProps>();
    UStaticMeshComponent* Book = nullptr;
    UWidgetComponent* SleepBubble = nullptr;
    UAudioComponent* SleepVoice = nullptr;
    if (Props)
    {
        for (USceneComponent* Child : Props->GetAttachChildren())
        {
            if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Child)) { Book = Mesh; }
            if (UWidgetComponent* Bubble = Cast<UWidgetComponent>(Child)) { SleepBubble = Bubble; }
            if (UAudioComponent* Voice = Cast<UAudioComponent>(Child)) { SleepVoice = Voice; }
        }
    }
    if (!TestTrue(TEXT("The rig, reading book and sleep cues are registered"), Rig && Rig->GetSkeletalMeshAsset()
        && Book && Book->GetStaticMesh() && SleepBubble && SleepVoice && SleepVoice->GetSound()))
    {
        Owner->Destroy();
        return false;
    }

    const FName Smile(TEXT("CompanionSmile"));
    const FName Excited(TEXT("CompanionExcited"));
    const FName Blink(TEXT("Blink"));
    for (const FName Morph : {Smile, Blink})
    {
        TestNotNull(FString::Printf(TEXT("The skeletal asset has the %s morph"), *Morph.ToString()),
            Rig->GetSkeletalMeshAsset()->FindMorphTarget(Morph));
    }

    const FVector Seat(0.0, 0.0, 50.0);
    const FVector Viewer(147.0, 26.0, 137.0);
    const FPillowStarsBedOccluder Mattress{FVector(-55.0, 0.0, 39.0), FVector::ForwardVector, FVector(85.0, 92.0, 11.0)};
    const auto Tick = [&]
    {
        Companion->Advance(0.05f, Viewer);
        Rig->RefreshBoneTransforms();
    };

    const FTransform DoorFloor = FTransform::Identity;
    if (TestTrue(TEXT("The companion can greet at the doorway"), Companion->BeginDoorEntrance(DoorFloor)))
    {
        Companion->SetDoorEntranceFrame(DoorFloor, 0.0, 0.0, 0.0, 0.72);
        for (int32 Frame = 0; Frame < 12; ++Frame) { Tick(); }
        const float DoorSmile = Rig->GetMorphTarget(Smile);
        TestTrue(TEXT("She smiles gently with relaxed open eyes at the doorway"), DoorSmile > 0.15f && DoorSmile < 0.27f
            && Rig->GetMorphTarget(Excited) < 0.01f && Rig->GetMorphTarget(Blink) < 0.05f);
        Companion->SetDoorEntranceFrame(DoorFloor, 0.0, 0.0, 0.0, 0.0);
        Tick();
        const float FadingSmile = Rig->GetMorphTarget(Smile);
        for (int32 Frame = 0; Frame < 12; ++Frame) { Tick(); }
        TestTrue(TEXT("The doorway smile settles smoothly back to neutral"), FadingSmile > 0.05f
            && FadingSmile < DoorSmile && Rig->GetMorphTarget(Smile) < 0.01f);
    }

    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetAutonomous(true);
    Companion->SetActivityContext(Mattress, false, 0.55f);
    const FName LeftFoot(TEXT("J_Bip_L_Foot"));
    Tick();
    const FVector FirstShoe = Rig->GetBoneLocation(LeftFoot);
    float PeakSmile = 0.0f;
    float PeakExcited = 0.0f;
    float PeakBlink = 0.0f;
    bool bEyesReopened = false;
    double PeakWave = 0.0;
    double PeakInvitation = 0.0;
    double ShoeTravel = 0.0;
    double PatHeight = TNumericLimits<double>::Max();
    FVector Head, LeftHand, RightHand;
    bool bInvited = false;
    for (int32 Frame = 0; Frame < 320; ++Frame)
    {
        Tick();
        const float LidClosure = Rig->GetMorphTarget(Blink);
        PeakBlink = FMath::Max(PeakBlink, LidClosure);
        bEyesReopened |= PeakBlink > 0.95f && LidClosure < 0.05f;
        PeakWave = FMath::Max(PeakWave, Rig->GestureWave);
        if (Rig->GestureWave > 0.6 && LidClosure < 0.05f)
        {
            PeakSmile = FMath::Max(PeakSmile, Rig->GetMorphTarget(Smile));
            PeakExcited = FMath::Max(PeakExcited, Rig->GetMorphTarget(Excited));
        }
        bInvited |= Companion->ConsumeSeatInvitation();
        PeakInvitation = FMath::Max(PeakInvitation, Rig->ActivityPose.Invite);
        ShoeTravel = FMath::Max(ShoeTravel, FVector::Distance(FirstShoe, Rig->GetBoneLocation(LeftFoot)));
        if (Rig->ActivityPose.Invite > 0.9 && Rig->GetActivityAnchors(Head, LeftHand, RightHand))
        {
            const FVector& PatHand = Rig->ActivityPose.InvitePoint.Y > Seat.Y ? RightHand : LeftHand;
            PatHeight = FMath::Min(PatHeight, FMath::Abs(PatHand.Z - (Mattress.Center.Z + Mattress.HalfExtents.Z)));
        }
    }
    TestTrue(FString::Printf(TEXT("She starts an open-eyed wave with a gentle smile (wave %.2f, smile %.2f, eye squeeze %.2f)"),
        PeakWave, PeakSmile, PeakExcited), PeakWave > 0.8 && PeakSmile > 0.30f && PeakSmile <= 0.55f && PeakExcited < 0.01f);
    TestTrue(TEXT("An awake blink closes and reopens the eyelids without holding a squint"), bEyesReopened);
    TestTrue(FString::Printf(TEXT("She dangles a leg and pats an available spot (wrist %.1f cm from the mattress)"), PatHeight),
        ShoeTravel > 0.5 && bInvited && PeakInvitation > 0.7 && PatHeight < 6.0
        && Companion->GetComponentLocation().Equals(Seat, 0.01));

    if (TestTrue(TEXT("Her world-space head and hands are available for a nearby greeting"),
        Rig->GetActivityAnchors(Head, LeftHand, RightHand)))
    {
        const FVector NearViewer = Head + FVector(45.0, 11.0, 0.0);
        const double InitialDistance = FMath::Min(FVector::Distance(LeftHand, NearViewer), FVector::Distance(RightHand, NearViewer));
        double ClosestHand = InitialDistance;
        double ReachWeight = 0.0;
        for (int32 Frame = 0; Frame < 76; ++Frame)
        {
            Companion->Advance(0.05f, NearViewer);
            Rig->RefreshBoneTransforms();
            if (Rig->ActivityPose.Reach > 0.0 && Rig->GetActivityAnchors(Head, LeftHand, RightHand))
            {
                ReachWeight = FMath::Max(ReachWeight, Rig->ActivityPose.Reach);
                ClosestHand = FMath::Min(ClosestHand, FMath::Min(FVector::Distance(LeftHand, NearViewer), FVector::Distance(RightHand, NearViewer)));
            }
        }
        TestTrue(FString::Printf(TEXT("She offers a close-range greeting without reaching into the viewer (%.1f to %.1f cm)"),
            InitialDistance, ClosestHand), ReachWeight > 0.7 && ClosestHand > 8.0 && ClosestHand < InitialDistance - 8.0);
    }

    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetAutonomous(true);
    Companion->SetActivityContext(Mattress, false, 0.55f);
    Tick();
    FVector Chest;
    if (TestTrue(TEXT("The seated companion exposes her head to touch"), Companion->GetHandContactTargets(Head, Chest)))
    {
        Companion->ReactToHandContact(true, Head + FVector(0.0, 0.0, 6.0));
        for (int32 Frame = 0; Frame < 7; ++Frame) { Tick(); }
        TestTrue(TEXT("A stroke on the head produces a warm happy expression"),
            Rig->GetMorphTarget(Smile) > 0.10f && Rig->GetMorphTarget(Blink) < 0.05f
            && Rig->GetMorphTarget(Excited) < 0.01f);
    }

    Companion->SetRoomBrightness(0.5f);
    Companion->SetActivityContext(Mattress, false, 0.55f);
    Companion->TransitionTo(FTransform(FVector(-55.0, 0.0, 50.0)), EPillowCompanionPose::Prone, Mattress);
    for (int32 Frame = 0; Frame < 400 && !Book->IsVisible(); ++Frame) { Tick(); }
    TestTrue(TEXT("She reaches the prone pose and brings out an open book in usable light"),
        !Companion->IsTransitioningPose() && Companion->GetCompanionPose() == EPillowCompanionPose::Prone
        && Companion->GetBedAction() == EPillowCompanionBedAction::Read && Book->IsVisible());
    const FTransform RigToWorld = Rig->GetComponentTransform();
    const FBox RenderBounds = Rig->Bounds.GetBox();
    const FBox ProneBounds = Companion->GetLyingBounds();
    const FVector HeadSide = RigToWorld.TransformPosition(FVector(ProneBounds.Min.X, 0.0, ProneBounds.GetCenter().Z));
    const FVector FootSide = RigToWorld.TransformPosition(FVector(ProneBounds.Max.X, 0.0, ProneBounds.GetCenter().Z));
    TestTrue(TEXT("The published mesh render bounds include the prone head and feet far outside the standing reference"),
        RenderBounds.IsInside(HeadSide) && RenderBounds.IsInside(FootSide));

    for (int32 Frame = 0; Frame < 20; ++Frame) { Tick(); }
    const FVector OriginalBook = Book->GetComponentLocation();
    const FVector ProneAnchor = Companion->GetComponentLocation();
    const FVector PillowUp = FVector(1.0, 0.0, 1.0).GetSafeNormal();
    const FPillowStarsBedOccluder ReadingPillow{OriginalBook - PillowUp * 5.0, FVector(-1.0, 0.0, 1.0).GetSafeNormal(),
        FVector(18.0, 35.0, 5.0), PillowUp};
    Companion->SetPillowOccluder(ReadingPillow);
    for (int32 Frame = 0; Frame < 24; ++Frame) { Tick(); }

    const auto UsesPillowMask = [&](UMeshComponent* Mesh, float Enabled)
    {
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
            if (!Material || Material->GetBlendMode() != BLEND_Masked
                || !FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("CompanionPillowEnabled")), Enabled)
                || !Material->K2_GetVectorParameterValue(TEXT("CompanionPillowUp")).Equals(FLinearColor(PillowUp))
                || !FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("CompanionBedEnabled")), 1.0f))
            {
                return false;
            }
        }
        return Mesh->GetNumMaterials() > 0;
    };
    const double BookClearance = (Book->GetComponentLocation() - OriginalBook) | PillowUp;
    TestTrue(TEXT("All book and avatar surfaces use the same tilted pillow and mattress masks"),
        UsesPillowMask(Book, 1.0f) && UsesPillowMask(Rig, 1.0f));
    TestTrue(FString::Printf(TEXT("The held book clears the pillow without moving the prone anchor (%.2f cm)"), BookClearance),
        BookClearance > 3.0 && Book->IsVisible() && Companion->GetComponentLocation().Equals(ProneAnchor, 0.01)
        && Rig->GetActivityAnchors(Head, LeftHand, RightHand)
        && FVector::Distance(Book->GetComponentLocation(), (LeftHand + RightHand) * 0.5) < 4.0);
    TestTrue(TEXT("A fingertip inside the raised pillow is occluded from direct touch"),
        Companion->IsHandContactInsideBed(ReadingPillow.Center));
    Companion->SetPillowOccluder({});
    TestTrue(TEXT("Removing the pillow keeps the mattress mask active"), UsesPillowMask(Book, 0.0f) && UsesPillowMask(Rig, 0.0f));

    Companion->SetRoomBrightness(0.0f);
    Tick();
    TestTrue(TEXT("A fully dark room puts the book away and returns her to awake rest"),
        Companion->GetBedAction() == EPillowCompanionBedAction::Daydream && !Book->IsVisible()
        && !SleepBubble->IsVisible() && Rig->GetMorphTarget(Blink) < 0.95f);
    int32 RollFrames = 0;
    bool bEarlySleepCue = false;
    bool bKeptBedAnchor = true;
    for (int32 Frame = 0; Frame < 440 && !SleepBubble->IsVisible(); ++Frame)
    {
        Tick();
        if (Companion->GetBedAction() == EPillowCompanionBedAction::Settling)
        {
            ++RollFrames;
            bEarlySleepCue |= SleepBubble->IsVisible() || SleepVoice->IsPlaying() || Book->IsVisible();
            bKeptBedAnchor &= Companion->IsTransitioningPose() && Companion->GetComponentLocation().Equals(ProneAnchor, 0.2);
        }
    }
    TestTrue(TEXT("She uses a grounded roll on the same mattress before any sleep cue"), RollFrames > 15
        && !bEarlySleepCue && bKeptBedAnchor);
    TestTrue(TEXT("Idle rest becomes sleep with closed eyes, a ZZZ bubble and sound at her head"),
        Companion->GetBedAction() == EPillowCompanionBedAction::Sleep && Companion->GetCompanionPose() == EPillowCompanionPose::Side
        && !Companion->IsTransitioningPose() && Rig->GetMorphTarget(Blink) > 0.8f
        && SleepBubble->IsVisible() && !Book->IsVisible() && Rig->GetActivityAnchors(Head, LeftHand, RightHand)
        && FVector::Distance(Head, SleepVoice->GetComponentLocation()) < 6.0);

    if (World->GetAudioDevice().IsValid())
    {
        TestTrue(TEXT("Sleeping starts the looping breath on the audio device"), SleepVoice->IsPlaying());
    }
    Companion->SetActivityContext(Mattress, false, 0.0f);
    Tick();
    TestTrue(TEXT("Muting the session keeps the sleep bubble and stops the breath"),
        SleepBubble->IsVisible() && !SleepVoice->IsPlaying());

    Companion->Clear();
    TestTrue(TEXT("Removing the companion clears the book and both sleep cues"),
        !Book->IsVisible() && !SleepBubble->IsVisible() && !SleepVoice->IsPlaying());

    const bool bCaptureFacing = FParse::Param(FCommandLine::Get(), TEXT("CaptureCompanionFacing"));
    Companion->Place(Seat, FVector::ForwardVector, bCaptureFacing);
    const FPillowStarsBedOccluder TurnMattress{FVector(-75.0, 0.0, 39.0), FVector::ForwardVector, FVector(85.0, 92.0, 11.0)};
    // The capture uses a solid preview bed. The activity mattress still supplies the same foot support bounds.
    if (!bCaptureFacing)
    {
        Companion->SetBedOccluder(TurnMattress);
    }
    Companion->SetAutonomous(true);
    Companion->SetRoomBrightness(0.70f);
    Companion->SetActivityContext(TurnMattress, false, 0.55f);
    const FVector RearViewer(-135.0, 40.0, 140.0);
    const FVector TowardRearViewer = (RearViewer - Seat).GetSafeNormal2D();
    constexpr int32 CaptureWidth = 900;
    constexpr int32 CaptureHeight = 720;
    const FString CaptureDirectory = FPaths::ProjectSavedDir() / TEXT("CompanionFacingCapture");
    USceneCaptureComponent2D* Capture = nullptr;
    if (bCaptureFacing)
    {
        for (USceneComponent* Child : Companion->GetAttachChildren())
        {
            if (UStaticMeshComponent* Bed = Cast<UStaticMeshComponent>(Child))
            {
                Bed->SetAbsolute(true, true, true);
                Bed->SetWorldLocationAndRotation(TurnMattress.Center, FRotator::ZeroRotator);
                Bed->SetWorldScale3D(TurnMattress.HalfExtents * 0.02);
            }
        }
        IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
        Capture = NewObject<USceneCaptureComponent2D>(Owner);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->FOVAngle = 66.0f;
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(CaptureWidth, CaptureHeight, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(RearViewer, (Seat + FVector(0.0, 0.0, 16.0) - RearViewer).Rotation());
        Capture->RegisterComponent();
    }
    bool bTurnedToViewer = false;
    int32 FirstGreetingFrame = INDEX_NONE;
    double FirstGreetingAlignment = -1.0;
    for (int32 Frame = 0; Frame < 360; ++Frame)
    {
        Companion->Advance(0.05f, RearViewer);
        Rig->RefreshBoneTransforms();
        bTurnedToViewer |= Companion->IsTurningToViewer();
        if (Capture)
        {
            Capture->CaptureScene();
            TArray<FColor> Pixels;
            FReadSurfaceDataFlags Flags(RCM_UNorm);
            Flags.SetLinearToGamma(false);
            if (Capture->TextureTarget->GameThread_GetRenderTargetResource()->ReadPixels(Pixels, Flags))
            {
                for (FColor& Pixel : Pixels) { Pixel.A = 255; }
                TArray64<uint8> Png;
                FImageUtils::PNGCompressImageArray(CaptureWidth, CaptureHeight, MakeArrayView(Pixels), Png);
                FFileHelper::SaveArrayToFile(Png, *(CaptureDirectory / FString::Printf(TEXT("turn-%04d.png"), Frame)));
            }
        }
        if (FirstGreetingFrame == INDEX_NONE && Rig->GestureWave > 0.15)
        {
            FirstGreetingFrame = Frame;
            FirstGreetingAlignment = Companion->GetForwardVector() | TowardRearViewer;
        }
        if (FirstGreetingFrame != INDEX_NONE && (!Capture || Frame - FirstGreetingFrame >= 28))
        {
            break;
        }
    }
    TestTrue(FString::Printf(TEXT("She turns her seated body to a rear visitor before waving (alignment %.2f)"),
        FirstGreetingAlignment), bTurnedToViewer && FirstGreetingAlignment > 0.86);

    Companion->TransitionTo(FTransform(FVector(-55.0, 0.0, 50.0)), EPillowCompanionPose::Prone, TurnMattress);
    for (int32 Frame = 0; Frame < 420 && !Book->IsVisible(); ++Frame)
    {
        Companion->Advance(0.05f, RearViewer);
        Rig->RefreshBoneTransforms();
    }
    TestTrue(TEXT("From the turned seat she can return to the edge and settle into bed"),
        !Companion->IsTurningToViewer() && !Companion->IsTransitioningPose() && Book->IsVisible());

    Owner->Destroy();
    return true;
}

#endif

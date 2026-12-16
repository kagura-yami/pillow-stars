#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsCompanionProps.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundBase.h"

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
    UAudioComponent* InteractionAudio = nullptr;
    if (Props)
    {
        for (USceneComponent* Child : Props->GetAttachChildren())
        {
            if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Child)) { Book = Mesh; }
            if (UWidgetComponent* Bubble = Cast<UWidgetComponent>(Child)) { SleepBubble = Bubble; }
            if (UAudioComponent* Audio = Cast<UAudioComponent>(Child))
            {
                if (Audio->GetFName() == TEXT("PillowCompanionFoley")) { InteractionAudio = Audio; }
                else { SleepVoice = Audio; }
            }
        }
    }
    if (!TestTrue(TEXT("The rig, props and local audio sources are registered"), Rig && Rig->GetSkeletalMeshAsset()
        && Book && Book->GetStaticMesh() && SleepBubble && SleepVoice && SleepVoice->GetSound() && InteractionAudio))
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
    const auto HasInteractionSound = [InteractionAudio](FName Name)
    {
        return InteractionAudio->GetSound() && InteractionAudio->GetSound()->GetFName() == Name;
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
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    const FName LeftFoot(TEXT("J_Bip_L_Foot"));
    const FName RightFoot(TEXT("J_Bip_R_Foot"));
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
    for (int32 Frame = 0; Frame < 4200 && PatHeight >= 6.0; ++Frame)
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

    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetAutonomous(true);
    Companion->SetActivityContext(Mattress, false, 0.55f);
    Tick();
    FVector Chest;
    if (TestTrue(TEXT("The seated companion exposes her head to touch"), Companion->GetHandContactTargets(Head, Chest)))
    {
        Companion->ReactToHandContact(true, Head + FVector(0.0, 0.0, 6.0));
        TestTrue(TEXT("A head stroke starts spatial brushing audio at the head with session volume"),
            HasInteractionSound(TEXT("S_PetStroke")) && InteractionAudio->GetComponentLocation().Equals(Head, 0.01)
            && FMath::IsNearlyEqual(InteractionAudio->VolumeMultiplier, 0.55f * 0.72f));
        for (int32 Frame = 0; Frame < 7; ++Frame) { Tick(); }
        TestTrue(TEXT("A stroke on the head produces a warm happy expression"),
            Rig->GetMorphTarget(Smile) > 0.10f && Rig->GetMorphTarget(Blink) < 0.05f
            && Rig->GetMorphTarget(Excited) < 0.01f);
        Companion->GetHandContactTargets(Head, Chest);
        Companion->ReactToHandContact(false, Chest);
        TestTrue(TEXT("An immediate second touch keeps the active brushing clip"), HasInteractionSound(TEXT("S_PetStroke")));

        for (int32 Frame = 0; Frame < 45; ++Frame) { Tick(); }
        Companion->GetHandContactTargets(Head, Chest);
        Companion->ReactToHandContact(false, Chest);
        TestTrue(TEXT("A later torso poke uses the cloth sound at the chest"),
            HasInteractionSound(TEXT("S_ClothTouch")) && InteractionAudio->GetComponentLocation().Equals(Chest, 0.01));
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

    TestFalse(TEXT("The book stays quiet while the opening pose settles"), HasInteractionSound(TEXT("S_PageTurn")));
    auto* Page = Cast<UStaticMeshComponent>(Book->GetChildComponent(0));
    TestTrue(TEXT("The sheet starts hidden and shares the book's occlusion mask"),
        Page && Page->GetStaticMesh() && !Page->IsVisible() && UsesPillowMask(Page, 0.0f));
    for (int32 Frame = 0; Frame < 155 && !HasInteractionSound(TEXT("S_PageTurn")); ++Frame) { Tick(); }
    TestTrue(TEXT("Sustained reading starts an individual page sound at the visible book"),
        HasInteractionSound(TEXT("S_PageTurn")) && Book->IsVisible()
        && Props->PageTurnPhase() >= 0.15f && Props->PageTurnPhase() < 0.20f && Page && Page->IsVisible()
        && InteractionAudio->GetComponentLocation().Equals(Book->GetComponentLocation(), 0.01));
    Companion->SetActivityContext(Mattress, false, 0.0f);
    Tick();
    TestTrue(TEXT("Muting the page sound leaves the reading prop visible"), !InteractionAudio->IsPlaying() && Book->IsVisible());
    Companion->SetActivityContext(Mattress, false, 0.55f);
    if (Page)
    {
        TestTrue(TEXT("The loose sheet uses the same paper and ink as the bound pages"),
            Page->GetNumMaterials() == 2 && Page->GetMaterial(0) == Book->GetMaterial(2)
            && Page->GetMaterial(1) == Book->GetMaterial(3));
        const FVector Tip(0.0, 9.1, 0.0);
        bool bRight = false, bRaised = false, bLeft = false;
        double MinClearance = 1000.0;
        for (int32 Frame = 0; Frame < 32 && Page->IsVisible(); ++Frame)
        {
            if (!Rig->GetActivityHead(Head)) { AddError(TEXT("Lost the reading head anchor")); break; }
            const FTransform PageToWorld = Page->GetComponentTransform();
            const FVector Local = PageToWorld.InverseTransformPosition(Head);
            const FVector NearPage(FMath::Clamp(Local.X, -5.9, 5.9), FMath::Clamp(Local.Y, 0.0, 9.1), 0.0);
            MinClearance = FMath::Min(MinClearance, FVector::Distance(Head, PageToWorld.TransformPosition(NearPage)));
            const FVector Point = Page->GetRelativeTransform().TransformPosition(Tip);
            bRight |= Point.Y > 8.0;
            bRaised |= bRight && Point.Z > 8.8;
            bLeft |= bRaised && Point.Y < -8.0;
            Tick();
        }
        TestTrue(TEXT("The sheet lifts off the right page, passes the spine and settles on the left"),
            bLeft && !Page->IsVisible() && Props->PageTurnPhase() == 0.0f && Book->IsVisible());
        TestTrue(FString::Printf(TEXT("Turning page stays outside the reader's head (%.2f cm)"), MinClearance),
            MinClearance > 11.0 && MinClearance < 1000.0);
    }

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

    Companion->SetActivityContext(Mattress, true, 0.55f, true);
    for (int32 Frame = 0; Frame < 8; ++Frame) { Tick(); }
    TestTrue(TEXT("Addressing a sleeping companion opens her eyes and ends the sleep cues"),
        Companion->GetBedAction() == EPillowCompanionBedAction::Daydream && Rig->GetMorphTarget(Blink) < 0.2f
        && !SleepBubble->IsVisible() && !SleepVoice->IsPlaying());

    Companion->Clear();
    TestTrue(TEXT("Removing the companion clears the book and both sleep cues"),
        !Book->IsVisible() && !SleepBubble->IsVisible() && !SleepVoice->IsPlaying() && !InteractionAudio->IsPlaying());

    Companion->Place(Seat, FVector::ForwardVector);
    const FPillowStarsBedOccluder EdgeMattress{FVector(-75.0, 0.0, 39.0), FVector::ForwardVector, FVector(85.0, 92.0, 11.0)};
    Companion->SetBedOccluder(EdgeMattress);
    // The previous reading test leaves the room completely dark. Spontaneous
    // social gestures resume only after the light comes back.
    Companion->SetRoomBrightness(0.55f);
    Companion->SetAutonomous(true);
    Companion->SetActivityContext(EdgeMattress, false, 0.55f);
    Tick();
    if (TestTrue(TEXT("The seated rig exposes a head anchor for a short glance"), Companion->GetActionAnchor(Head)))
    {
        bool bSeatStayedPlanted = true;
        const auto TickAt = [&](const FVector& Position)
        {
            Companion->Advance(0.05f, Position);
            Rig->RefreshBoneTransforms();
            const FVector LeftShoe = Rig->GetBoneLocation(LeftFoot) - Seat;
            const FVector RightShoe = Rig->GetBoneLocation(RightFoot) - Seat;
            bSeatStayedPlanted &= Companion->GetComponentLocation().Equals(Seat, 0.01)
                && Companion->GetForwardVector().Equals(FVector::ForwardVector, 0.001)
                && FMath::Min(LeftShoe.X, RightShoe.X) > 23.0 && FMath::Max(LeftShoe.Z, RightShoe.Z) < -29.0;
        };
        const FVector Rear = Head + FVector(-55.0, 31.0, 4.0);
        const FVector NearRight = Head + FVector(63.0, 34.0, 4.0);
        const FVector NearLeft = Head + FVector(63.0, -34.0, 4.0);
        for (int32 Frame = 0; Frame < 55; ++Frame) { TickAt(Rear); }
        TestTrue(TEXT("A player behind her does not draw her gaze"), Rig->ActivityPose.Glance.IsNearlyZero(0.1));

        for (int32 Frame = 0; Frame < 8; ++Frame) { TickAt(NearRight); }
        for (int32 Frame = 0; Frame < 5; ++Frame) { TickAt(NearLeft); }
        TestTrue(TEXT("A close approach produces one soft glance in the original direction"),
            Rig->ActivityPose.Glance.Yaw > 12.0 && Rig->ActivityPose.Glance.Yaw <= 22.0
            && Rig->GestureWave < 0.01);
        for (int32 Frame = 0; Frame < 56; ++Frame) { TickAt(NearLeft); }
        TestTrue(TEXT("Remaining close lets the gaze return to idle"), Rig->ActivityPose.Glance.IsNearlyZero(0.1));

        Companion->SetActivityContext(EdgeMattress, true, 0.55f, true);
        for (int32 Frame = 0; Frame < 10; ++Frame) { TickAt(NearLeft); }
        TestTrue(TEXT("Opening the conversation gets a brief, directed look"), Rig->ActivityPose.Glance.Yaw < -12.0);
        for (int32 Frame = 0; Frame < 67; ++Frame) { TickAt(NearLeft); }
        TestTrue(TEXT("An open conversation does not lock the gaze"), Rig->ActivityPose.Glance.IsNearlyZero(0.1));

        Companion->SetActivityContext(EdgeMattress, false, 0.55f);
        const FVector RelaxedDistance = Head + FVector(115.0, 46.0, 5.0);
        bool bPeeked = false;
        bool bLookedAway = false;
        for (int32 Frame = 0; Frame < 3600 && !bLookedAway; ++Frame)
        {
            TickAt(RelaxedDistance);
            bPeeked |= Rig->ActivityPose.Glance.Yaw > 10.0;
            bLookedAway = bPeeked && Rig->ActivityPose.Glance.IsNearlyZero(0.1);
        }
        TestTrue(TEXT("A nearby player sometimes gets a brief, unsolicited sideways glance"), bPeeked && bLookedAway);
        TestTrue(TEXT("The seated pelvis stays at the edge and both shoes hang over the rim throughout"), bSeatStayedPlanted);
    }

    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetRoomBrightness(0.15f);
    Companion->SetAutonomous(true);
    TArray<EPillowCompanionRestCue> RestCues;
    const auto ObserveRest = [&](float Seconds, const FVector& Direction, bool bPanelActive, bool bFittedBed)
    {
        Companion->SetActivityContext(bFittedBed ? EdgeMattress : FPillowStarsBedOccluder{}, bPanelActive, 0.55f, false, Direction);
        for (int32 Frame = 0; Frame < FMath::CeilToInt(Seconds * 15.0f); ++Frame)
        {
            Companion->Advance(1.0f / 15.0f, Viewer);
            const EPillowCompanionRestCue Cue = Companion->ConsumeRestCue(bFittedBed);
            if (Cue != EPillowCompanionRestCue::None)
            {
                RestCues.Add(Cue);
            }
        }
    };
    for (int32 Turn = 0; Turn < 8; ++Turn)
    {
        ObserveRest(4.0f, Turn % 2 == 0 ? FVector::ForwardVector : FVector::RightVector, false, true);
    }
    TestTrue(TEXT("Looking around the room does not accumulate a quiet period"), RestCues.IsEmpty());
    ObserveRest(25.0f, FVector::ForwardVector, true, true);
    TestTrue(TEXT("Panel interaction defers the quiet routine"), RestCues.IsEmpty());
    ObserveRest(25.0f, FVector::ForwardVector, false, false);
    TestTrue(TEXT("A quiet dim room gives one calming cue without an automatic lie-down on an unknown surface"),
        RestCues.Num() == 1 && RestCues[0] == EPillowCompanionRestCue::WindDown);

    RestCues.Reset();
    Companion->DeferAutonomousRest();
    ObserveRest(8.0f, FVector::ForwardVector, false, true);
    TestTrue(TEXT("Fresh interaction gives the viewer time before settling"), RestCues.IsEmpty());
    ObserveRest(18.0f, FVector::ForwardVector, false, true);
    TestTrue(TEXT("After sustained quiet the companion chooses one side-lying action on a fitted bed"),
        RestCues.Num() == 1 && RestCues[0] == EPillowCompanionRestCue::LieOnSide);

    RestCues.Reset();
    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetRoomBrightness(1.0f);
    ObserveRest(18.0f, FVector::ForwardVector, false, true);
    TestTrue(TEXT("The companion leaves time for interaction before settling"), RestCues.IsEmpty());
    ObserveRest(8.0f, FVector::ForwardVector, false, true);
    TestTrue(TEXT("Full passthrough permits reading without delaying the fitted-bed cue"),
        RestCues.Num() == 1 && RestCues[0] == EPillowCompanionRestCue::ReadInBed);

    // Moving and turning the headset, then extending the timer, must not cancel an explicit wind-down.
    Companion->Place(Seat, FVector::ForwardVector);
    constexpr auto Drowsy = EPillowCompanionRoutine::Drowsy;
    const auto WindDownFrame = [&](int32 Frame, bool bBedKnown, bool bUsingPanel)
    {
        const bool bTurn = Frame % 2 != 0;
        Companion->SetActivityContext(bBedKnown ? Mattress : FPillowStarsBedOccluder{}, bUsingPanel, 0.55f,
            false, bTurn ? FVector::ForwardVector : FVector::RightVector, Drowsy);
        Companion->Advance(0.05f, Viewer + FVector(0.0, bTurn ? 24.0 : 0.0, 0.0));
        Rig->RefreshBoneTransforms();
        return Companion->ConsumeRestCue(bBedKnown);
    };
    bool bUninvited = false;
    for (int32 Frame = 0; Frame < 80; ++Frame)
    {
        bUninvited |= WindDownFrame(Frame, false, false) != EPillowCompanionRestCue::None
            || Companion->ConsumeSeatInvitation() || Rig->GestureWave > 0.0 || Rig->ActivityPose.Dangle > 0.0
            || !Rig->ActivityPose.Glance.IsNearlyZero(0.1);
    }
    TestTrue(TEXT("Without a bed, drowsy mode remains quietly seated and never requests placement"),
        !bUninvited && Companion->GetCompanionPose() == EPillowCompanionPose::Seated);
    TestTrue(TEXT("A panel press defers movement only until release, then one side-lying cue is issued"),
        WindDownFrame(81, true, true) == EPillowCompanionRestCue::None
        && WindDownFrame(82, true, false) == EPillowCompanionRestCue::LieOnSide
        && WindDownFrame(83, true, false) == EPillowCompanionRestCue::None);

    Companion->Place(Seat, FVector::ForwardVector);
    Companion->SetActivityContext(Mattress, false, 0.55f);
    Companion->TransitionTo(FTransform(FVector(-55.0, 0.0, 50.0)), EPillowCompanionPose::Prone, Mattress);
    for (int32 Frame = 0; Frame < 400 && !Book->IsVisible(); ++Frame) { Tick(); }
    for (int32 Frame = 0; Frame < 20; ++Frame) { Tick(); }
    TestTrue(TEXT("The companion is reading when the user initiates wind-down"), Book->IsVisible());
    const FVector BookAnchor = Companion->GetComponentLocation();
    WindDownFrame(0, true, false);
    TestTrue(TEXT("The hands begin lowering the book before rolling over"),
        Book->IsVisible() && Rig->ActivityPose.Reading > 0.6 && Rig->ActivityPose.Reading < 1.0
        && !Companion->IsTransitioningPose());
    bool bRolled = false;
    bool bQuietRoll = true;
    for (int32 Frame = 1; Frame < 160; ++Frame)
    {
        WindDownFrame(Frame, true, Frame % 8 == 0);
        bRolled |= Companion->IsTransitioningPose();
        bQuietRoll &= !SleepBubble->IsVisible() && (!bRolled || !Book->IsVisible())
            && Companion->GetComponentLocation().Equals(BookAnchor, 0.2);
    }
    TestTrue(TEXT("After putting the book away she sleeps on her side without a floating bubble"),
        bRolled && bQuietRoll && Companion->GetCompanionPose() == EPillowCompanionPose::Side
        && Companion->GetBedAction() == EPillowCompanionBedAction::Sleep && Rig->GetMorphTarget(Blink) > 0.95f
        && Rig->GetActivityHead(Head) && FVector::Distance(Head, SleepVoice->GetComponentLocation()) < 6.0);
    if (TestTrue(TEXT("A sleeping companion still accepts direct touch"), Companion->GetHandContactTargets(Head, Chest)))
    {
        Companion->ReactToHandContact(true, Head + FVector::UpVector * 6.0);
        Companion->DeferAutonomousRest();
        for (int32 Frame = 0; Frame < 6; ++Frame) { WindDownFrame(Frame, true, false); }
        const double Tilt = FMath::RadiansToDegrees(Rig->HeadReaction.GetAngle());
        TestTrue(TEXT("A stroke elicits a small tilt without opening her eyes or leaving the pillow"),
            Tilt > 0.1 && Tilt < 2.0 && Companion->GetBedAction() == EPillowCompanionBedAction::Sleep
            && Rig->GetMorphTarget(Blink) > 0.95f && !SleepBubble->IsVisible()
            && Companion->GetComponentLocation().Equals(BookAnchor, 0.2));
    }
    const double SupportHeight = BookAnchor.Z + Companion->GetLyingBounds().Min.Z - 0.75;
    const FPillowStarsBedOccluder Fitted{FVector(BookAnchor.X, BookAnchor.Y, SupportHeight - 11.0),
        FVector::ForwardVector, FVector(110.0, 85.0, 11.0)};
    const auto RestFor = [&](const FPillowStarsBedOccluder& Bed, bool bBusy, bool bAllow, float Seconds)
    {
        Companion->SetActivityContext(Bed, bBusy, 0.55f, false, FVector::ForwardVector, Drowsy, bAllow);
        bool bMoved = false;
        for (int32 Frame = 0; Frame < FMath::RoundToInt(Seconds * 10.0f); ++Frame)
        {
            Companion->Advance(0.1f, Viewer);
            bMoved |= Companion->IsTransitioningPose();
        }
        return bMoved;
    };
    TestFalse(TEXT("No automatic roll without a measured bed"), RestFor({}, false, true, 135.0f));
    TestFalse(TEXT("Manipulating the panel inhibits a new sleep roll"), RestFor(Fitted, true, true, 135.0f));
    TestFalse(TEXT("Timer fade inhibits a new sleep roll"), RestFor(Fitted, false, false, 135.0f));
    TestFalse(TEXT("There is a long still interval after the last interaction"), RestFor(Fitted, false, true, 74.0f));
    bool bSleptThrough = true;
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        bool bSawTurn = false;
        for (int32 Frame = 0; Frame < 137 * 20; ++Frame)
        {
            const float BeforeBreath = Rig->ChestBreath;
            Companion->Advance(0.05f, Viewer);
            bSleptThrough &= Companion->GetBedAction() == EPillowCompanionBedAction::Sleep
                && Rig->GetMorphTarget(Blink) > 0.95f && !SleepBubble->IsVisible()
                && FMath::Abs(Rig->ChestBreath - BeforeBreath) < 0.06f
                && Companion->GetComponentLocation().Equals(BookAnchor, 0.2);
            if (Companion->IsTransitioningPose())
            {
                Rig->RefreshBoneTransforms();
                bSawTurn = true;
            }
            else if (bSawTurn) { break; }
        }
        TestTrue(TEXT("Sleep rolls alternate back and side on the fitted bed"),
            bSawTurn && Companion->GetCompanionPose() == (Pass == 0 ? EPillowCompanionPose::Supine : EPillowCompanionPose::Side));
    }
    TestTrue(TEXT("Sleep, anchor and breathing stay continuous in both directions"), bSleptThrough);
    Companion->TransitionTo(FTransform(Seat), EPillowCompanionPose::Seated, Mattress);
    bool bRespectedSit = true;
    for (int32 Frame = 0; Frame < 300; ++Frame)
    {
        bRespectedSit &= WindDownFrame(Frame, true, false) == EPillowCompanionRestCue::None;
    }
    TestTrue(TEXT("A direct request to sit takes precedence over automatic rest"),
        bRespectedSit && !Companion->IsTransitioningPose() && Companion->GetCompanionPose() == EPillowCompanionPose::Seated);

    UPillowStarsCompanionDialogue* Dialogue = NewObject<UPillowStarsCompanionDialogue>(Owner);
    Dialogue->SetupAttachment(Companion);
    Dialogue->RegisterComponent();
    Dialogue->Build();
    const FVector DialogueHead(0.0, 0.0, 120.0);
    const auto SelectBubble = [&](double PixelX, double PixelY)
    {
        const FVector Target = Dialogue->GetComponentTransform().TransformPosition(FVector(0.0, 243.0 - PixelX, 176.0 - PixelY));
        FVector Impact;
        return Dialogue->HitTest(Viewer, (Target - Viewer).GetSafeNormal(), Impact);
    };
    using ECommand = EPillowCompanionDirective;
    Dialogue->Open(true, EPillowCompanionPose::Seated);
    Dialogue->Advance(0.05f, DialogueHead, Viewer, true);
    TestTrue(TEXT("Standing offers a greeting and close button without unsupported bed commands"),
        SelectBubble(144, 47) == ECommand::None && SelectBubble(342, 47) == ECommand::Greet
        && SelectBubble(84, 121) == ECommand::None && SelectBubble(243, 121) == ECommand::None
        && SelectBubble(389, 121) == ECommand::Dismiss);
    Dialogue->Open(false, EPillowCompanionPose::Seated);
    Dialogue->Advance(0.05f, DialogueHead, Viewer, true);
    TestTrue(TEXT("Lap is a separate seated command, with dismissal still in the same spot"),
        SelectBubble(144, 47) == ECommand::LieDown && SelectBubble(342, 47) == ECommand::Greet
        && SelectBubble(84, 121) == ECommand::ChangePose && SelectBubble(243, 121) == ECommand::Lap
        && SelectBubble(389, 121) == ECommand::Dismiss);
    Dialogue->SetHovered(ECommand::Greet);
    Dialogue->Advance(13.0f, DialogueHead, Viewer, true);
    TestTrue(TEXT("Aiming at a choice keeps the conversation open"), Dialogue->HasChoices());
    Dialogue->SetHovered(ECommand::None);
    Dialogue->Advance(13.0f, DialogueHead, Viewer, true);
    TestFalse(TEXT("An abandoned conversation no longer blocks quiet activities"), Dialogue->IsConversing());
    Dialogue->Open(false, EPillowCompanionPose::Side);
    Dialogue->Advance(0.05f, DialogueHead, Viewer, true);
    TestTrue(TEXT("In bed only sitting up or changing pose is offered"),
        SelectBubble(144, 47) == ECommand::Sit && SelectBubble(342, 47) == ECommand::ChangePose
        && SelectBubble(84, 121) == ECommand::None && SelectBubble(243, 121) == ECommand::None);
    Dialogue->Respond(ECommand::Sit);
    Dialogue->Advance(3.0f, DialogueHead, Viewer, false);
    TestFalse(TEXT("A reply expires even if tracking is lost"), Dialogue->IsConversing());

    Owner->Destroy();
    return true;
}

#endif

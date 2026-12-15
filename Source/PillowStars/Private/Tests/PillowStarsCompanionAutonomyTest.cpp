#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionAutonomyTest, "PillowStars.Companion.Autonomy",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionAutonomyTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("A game world is available"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestNotNull(TEXT("The companion has an animated rig"), Rig))
    {
        Owner->Destroy();
        return false;
    }
    const FVector Seat(0, 0, 50);
    const FPillowStarsBedOccluder Bed{FVector(-75, 0, 39), FVector::ForwardVector, FVector(85, 92, 11)};
    const auto Sit = [&]
    {
        Companion->Place(Seat, FVector::ForwardVector);
        Companion->SetAutonomous(true);
        Companion->SetRoomBrightness(0.85f);
        Rig->RefreshBoneTransforms();
    };
    const auto Tick = [&](const FVector& Viewer)
    {
        Companion->Advance(0.05f, Viewer);
        Rig->RefreshBoneTransforms();
    };
    Sit();
    const FVector Near = Seat + FVector(64.0, 29.0, 70.0);
    Companion->SetActivityContext(Bed, true, 0.0f);
    for (int32 Frame = 0; Frame < 20; ++Frame) { Tick(Near); }
    Companion->SetActivityContext(Bed, false, 0.0f);
    for (int32 Frame = 0; Frame < 16; ++Frame) { Tick(Near); }
    TestTrue(TEXT("Closing the panel in place does not fake a new approach or restart a kick"),
        Rig->ActivityPose.Glance.IsNearlyZero(0.1) && Rig->ActivityPose.Dangle < 0.001);

    double PeakMotion = 0.0;
    for (int32 Frame = 0; Frame < 80; ++Frame)
    {
        Tick(Near);
        PeakMotion = FMath::Max(PeakMotion, Rig->ActivityPose.Dangle);
    }
    Companion->SetActivityContext(Bed, false, 0.0f, true);
    for (int32 Frame = 0; Frame < 28; ++Frame) { Tick(Near); }
    TestTrue(TEXT("Listening settles the legs even when the panel is hidden"),
        PeakMotion > 0.32 && PeakMotion <= 0.68 + UE_KINDA_SMALL_NUMBER && Rig->ActivityPose.Dangle < 0.002);

    // Let the wave settle without immediately shifting the hands or
    // swinging the feet. A request in that pause must bypass idle pacing.
    Sit();
    Companion->SetActivityContext(Bed, false, 0.0f);
    const FVector Far = Seat + FVector(310.0, 20.0, 70.0);
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 45; ++Frame) { Tick(Far); }
    bool bReleased = true;
    for (int32 Frame = 0; Frame < 12; ++Frame)
    {
        Tick(Far);
        const auto& Pose = Rig->ActivityPose;
        bReleased &= Rig->GestureWave < 0.01 && Pose.ElbowSet[0] + Pose.ElbowSet[1] < 0.01 && Pose.Dangle < 0.01;
    }
    Companion->RequestGesture(EPillowCompanionGesture::Stretch);
    for (int32 Frame = 0; Frame < 5; ++Frame) { Tick(Far); }
    TestTrue(TEXT("A wave leaves a quiet beat which a direct request immediately interrupts"),
        bReleased && Rig->GestureStretch > 0.25);

    // Without an audience in reach, a stretch and a look around the room
    // should be separated by real stillness. Check ranges rather than a random seed.
    Sit();
    Companion->SetActivityContext(Bed, false, 0.0f);
    int32 LastAction = 0, Previous = 0, Count = 0, StillFrames = 0;
    bool bAlternated = true, bNoAttentionSeeking = true, bSeparate = true;
    for (int32 Frame = 0; Frame < 1500 && Count < 3; ++Frame)
    {
        Tick(Far);
        bNoAttentionSeeking &= !Companion->ConsumeSeatInvitation() && Rig->GestureWave < 0.01
            && Rig->ActivityPose.Invite < 0.01 && Rig->ActivityPose.Yawn == 0.0;
        const int32 Action = Rig->GestureStretch > 0.1 ? 1 : (FMath::Abs(Rig->ActivityPose.Glance.Yaw) > 4.0 ? 2 : 0);
        const auto& Pose = Rig->ActivityPose;
        const bool bSettling = Pose.ElbowSet[0] + Pose.ElbowSet[1] > 0.1;
        bSeparate &= Pose.Dangle < 0.05 || (!bSettling && Action == 0);
        if (Action != 0 && Previous == 0)
        {
            bAlternated &= LastAction != Action && StillFrames >= 100;
            LastAction = Action;
            ++Count;
        }
        StillFrames = Action == 0 ? StillFrames + 1 : 0;
        Previous = Action;
    }
    TestTrue(TEXT("Distant idle actions have pauses and do not repeat back to back"),
        Count == 3 && bAlternated && bNoAttentionSeeking && Companion->GetComponentLocation().Equals(Seat, 0.01));

    TestTrue(TEXT("The legs settle before changing support, stretching or scanning the room"), bSeparate);

    // Entering quiet mode mid-action should not make her inert to a direct command.
    Companion->SetActivityContext(Bed, false, 0.0f, false, FVector::ForwardVector, EPillowCompanionRoutine::Quiet);
    for (int32 Frame = 0; Frame < 45; ++Frame) { Tick(Far); }
    TestTrue(TEXT("Quiet mode winds down a pending action and stops incidental motion"),
        Rig->GestureStretch < 0.01 && Rig->ActivityPose.Glance.IsNearlyZero(0.1) && Rig->ActivityPose.Dangle < 0.001);
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 15; ++Frame) { Tick(Far); }
    TestTrue(TEXT("A direct greeting still works in quiet mode"), Rig->GestureWave > 0.8);

    Sit();
    Companion->SetActivityContext(Bed, false, 0.0f, false, FVector::ForwardVector);
    const FVector LookingAway = Seat + FVector(130, 20, 75);
    bool bNoOffer = true, bSettled = true;
    EPillowCompanionRestCue Cue = EPillowCompanionRestCue::None;
    for (int32 Frame = 0; Frame < 510 && Cue == EPillowCompanionRestCue::None; ++Frame)
    {
        Tick(LookingAway);
        bNoOffer &= !Companion->ConsumeSeatInvitation() && Rig->ActivityPose.Invite < 0.01;
        if (Frame > 440)
        {
            bSettled &= Rig->ActivityPose.Dangle < 0.01 && Rig->ActivityPose.Yawn == 0.0 && Rig->GestureStretch < 0.01;
        }
        Cue = Companion->ConsumeRestCue(true);
    }
    TestTrue(TEXT("No seat offer out of view and no kicking through a fitted-bed transfer cue"),
        bNoOffer && bSettled && Cue == EPillowCompanionRestCue::ReadInBed);

    // A quiet preference governs spontaneous actions, not direct requests or the user's sleep switch.
    Sit();
    Companion->SetPace(EPillowCompanionPace::Quiet);
    Companion->SetActivityContext(Bed, false, 0.0f);
    bool bStayedSeated = true;
    for (int32 Frame = 0; Frame < 1000; ++Frame)
    {
        Tick(LookingAway);
        bStayedSeated &= Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None
            && !Companion->ConsumeSeatInvitation() && Rig->ActivityPose.Dangle < 0.01;
    }
    TestTrue(TEXT("Quiet companionship stays at the edge even with a known bed"), bStayedSeated);
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 15; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("A requested greeting works while spontaneous invitations are off"), Rig->GestureWave > 0.8);
    Companion->SetActivityContext(Bed, false, 0.0f, false, FVector::ForwardVector, EPillowCompanionRoutine::Drowsy);
    for (int32 Frame = 0; Frame < 100; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("Explicit drowsiness still requires a fitted bed and overrides the quiet preference"),
        Companion->ConsumeRestCue(false) == EPillowCompanionRestCue::None
        && Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::LieOnSide);

    Sit();
    Companion->SetPace(EPillowCompanionPace::Gradual);
    Companion->SetRoomBrightness(0.18f);
    Companion->SetActivityContext(Bed, false, 0.0f);
    for (int32 Frame = 0; Frame < 800; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("Gradual wind-down softens the legs before transfer and skips invitations"),
        Rig->ActivityPose.Dangle < 0.02 && !Companion->ConsumeSeatInvitation()
        && Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None);
    Companion->SetActivityContext(Bed, true, 0.0f, true);
    Tick(LookingAway);
    Companion->SetActivityContext(Bed, false, 0.0f);
    for (int32 Frame = 0; Frame < 200; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("A conversation starts a fresh wait instead of triggering a delayed transfer"),
        Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None);
    for (int32 Frame = 0; Frame < 720; ++Frame)
    {
        const FVector Direction = (Frame / 80) % 2 ? FVector::ForwardVector : FVector::RightVector;
        Companion->SetActivityContext(Bed, false, 0.0f, false, Direction);
        Tick(LookingAway);
    }
    TestTrue(TEXT("An ordinary head turn does not restart pacing or bypass a missing bed"),
        Companion->ConsumeRestCue(false) == EPillowCompanionRestCue::None
        && Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::LieOnSide
        && Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None);
    Companion->TransitionTo(FTransform(Bed.Center + FVector(0, 0, 11)), EPillowCompanionPose::Side, Bed);
    for (int32 Frame = 0; Frame < 400 && Companion->IsTransitioningPose(); ++Frame) { Tick(LookingAway); }
    TestFalse(TEXT("The roll reaches a stable side pose"), Companion->IsTransitioningPose());
    const FName Blink(TEXT("Blink"));
    for (int32 Frame = 0; Frame < 405; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("A long blink precedes sleep in a dim room"),
        Companion->GetBedAction() == EPillowCompanionBedAction::Daydream && Rig->GetMorphTarget(Blink) > 0.55f);
    for (int32 Frame = 0; Frame < 52; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("She briefly reopens her eyes"), Rig->GetMorphTarget(Blink) < 0.15f);
    for (int32 Frame = 0; Frame < 110; ++Frame) { Tick(LookingAway); }
    TestTrue(TEXT("She closes her eyes without a book or a face-down sleep"),
        Companion->GetBedAction() == EPillowCompanionBedAction::Sleep && Rig->GetMorphTarget(Blink) > 0.95f
        && Companion->GetCompanionPose() == EPillowCompanionPose::Side && Rig->ActivityPose.Reading < 0.01);
    Companion->SetPace(EPillowCompanionPace::Natural);
    Tick(LookingAway);
    TestTrue(TEXT("Changing preference alone does not wake her"), Companion->GetBedAction() == EPillowCompanionBedAction::Sleep);
    Owner->Destroy();
    return true;
}

#endif

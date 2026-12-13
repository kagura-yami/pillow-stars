#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionDialogueExpressionsTest, "PillowStars.Companion.DialogueExpressions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionDialogueExpressionsTest::RunTest(const FString& Parameters)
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
    if (!TestNotNull(TEXT("A motion rig is available"), Rig)) { Owner->Destroy(); return false; }
    auto* Dialogue = NewObject<UPillowStarsCompanionDialogue>(Owner);
    Dialogue->SetupAttachment(Actor);
    Dialogue->RegisterComponent();
    Dialogue->Build();

    using ELine = EPillowCompanionLine;
    using ECommand = EPillowCompanionDirective;
    using ERoutine = EPillowCompanionRoutine;
    const FName A(TEXT("CompanionMouthA")), O(TEXT("CompanionMouthO")), Smile(TEXT("CompanionSmile"));
    const FName Blink(TEXT("Blink")), Brow(TEXT("CompanionBrow")), Joy(TEXT("CompanionJoy")), Relax(TEXT("CompanionRelax"));
    const FVector Seat(0.0, 0.0, 52.0), Viewer(170.0, 12.0, 125.0);
    const auto Check = [&](const FString& Avatar)
    {
        Dialogue->Dismiss();
        Actor->SetSessionFade(1.0f);
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetAutonomous(true);
        Actor->SetActivityContext({}, false, 0.0f);
        Actor->Advance(1.0f / 30.0f, Viewer);
        Rig->RefreshBoneTransforms();
        FVector Head;
        if (!TestTrue(Avatar + TEXT(" has a head anchor"), Actor->GetActionAnchor(Head))) { return; }
        const auto Mouth = [&]() { return Rig->GetMorphTarget(A) + Rig->GetMorphTarget(O); };
        bool bBalanced = true;
        const auto Tick = [&](int32 Frames, ERoutine Routine = ERoutine::Normal, bool bTracked = true)
        {
            constexpr float Step = 1.0f / 30.0f;
            for (int32 Frame = 0; Frame < Frames; ++Frame)
            {
                Dialogue->Advance(Step, Head, Viewer, bTracked);
                const bool bConversing = bTracked && Dialogue->IsConversing();
                Actor->SetActivityContext({}, bConversing, 0.0f, bConversing, -FVector::ForwardVector, Routine);
                Actor->SetDialogueExpression(bTracked ? Dialogue : nullptr);
                Actor->Advance(Step, Viewer, bTracked);
                bBalanced &= Mouth() + Rig->GetMorphTarget(Smile) <= 1.001f
                    && Rig->GetMorphTarget(Blink) + Rig->GetMorphTarget(Joy) + Rig->GetMorphTarget(Relax) <= 1.001f;
            }
        };

        Dialogue->Open(false, EPillowCompanionPose::Seated);
        Dialogue->SetHovered(ECommand::Greet);
        Tick(10);
        TestTrue(Avatar + TEXT(" listens without speaking"), Dialogue->GetLine() == ELine::Listening
            && Rig->GetMorphTarget(Brow) > 0.25f && Mouth() < 0.001f);
        Tick(70);
        TestTrue(Avatar + TEXT(" holding the pointer does not loop a listening smile"),
            Dialogue->HasChoices() && Dialogue->GetLineAge() > 2.5f && Rig->GetMorphTarget(Smile) < 0.01f);

        Actor->RequestGesture(EPillowCompanionGesture::Greet);
        Dialogue->Respond(ECommand::Greet);
        Tick(8);
        const bool bHi = Dialogue->GetLine() == ELine::Greet && Rig->GetMorphTarget(A) > 0.18f;
        Tick(9);
        const bool bPause = Mouth() < 0.01f && Rig->GetMorphTarget(Smile) > 0.30f;
        Tick(20);
        TestTrue(Avatar + TEXT(" greets, leaves a gap at the comma and rounds the final syllable"),
            bHi && bPause && Rig->GetMorphTarget(O) > 0.13f);
        Tick(45);
        TestTrue(Avatar + TEXT(" reply fades without repeating"), !Dialogue->IsConversing() && Mouth() < 0.001f);

        Dialogue->Respond(ECommand::Sit);
        Tick(7);
        TestTrue(Avatar + TEXT(" acknowledges a seat"), Dialogue->GetLine() == ELine::Sit && Rig->GetMorphTarget(A) > 0.15f);
        Dialogue->Respond(ECommand::LieDown);
        Tick(10);
        TestTrue(Avatar + TEXT(" replacing the reply starts with a closed-mouth hum"),
            Dialogue->GetLine() == ELine::LieDown && Mouth() < 0.01f && Rig->GetMorphTarget(Smile) > 0.15f);
        Tick(20);
        TestTrue(Avatar + TEXT(" continues the softer reply"), Rig->GetMorphTarget(A) > 0.12f && Mouth() < 0.17f);
        Dialogue->Respond(ECommand::ChangePose);
        Tick(8);
        TestTrue(Avatar + TEXT(" starts the pose reply on a different mouth shape"),
            Dialogue->GetLine() == ELine::ChangePose && Rig->GetMorphTarget(O) > 0.13f && Rig->GetMorphTarget(A) < 0.01f);
        Dialogue->Respond(ECommand::ChangePose, false);
        Tick(15);
        TestTrue(Avatar + TEXT(" a declined request doesn't get a happy grin"), Dialogue->GetLine() == ELine::Unavailable
            && Rig->GetMorphTarget(Smile) < 0.01f && Rig->GetMorphTarget(Brow) > 0.28f);
        Dialogue->Dismiss();

        Dialogue->Say(FText::FromString(TEXT("Invitation")), ELine::Invitation);
        Tick(12);
        TestTrue(Avatar + TEXT(" an invitation is expressive without opening the menu"),
            !Dialogue->IsConversing() && Rig->GetMorphTarget(O) > 0.16f);
        Dialogue->Dismiss();
        Tick(5);
        TestTrue(Avatar + TEXT(" dismissing an invitation releases the mouth"), Mouth() < 0.01f);
        Dialogue->Say(FText::FromString(TEXT("Wind down")), ELine::WindDown);
        Tick(36);
        const bool bSoft = Rig->GetMorphTarget(O) > 0.10f && Rig->GetMorphTarget(Smile) > 0.19f;
        Tick(13);
        TestTrue(Avatar + TEXT(" the bedtime line has a longer pause"), bSoft && Mouth() < 0.01f);
        Tick(11, ERoutine::Quiet);
        TestTrue(Avatar + TEXT(" guidance suppresses dialogue"), Mouth() < 0.01f && Rig->GetMorphTarget(Smile) < 0.01f);
        Dialogue->Respond(ECommand::Greet);
        Tick(8, ERoutine::Drowsy);
        TestTrue(Avatar + TEXT(" drowsy mode remains quiet"), Mouth() < 0.01f && Rig->GetMorphTarget(Smile) < 0.01f);
        Tick(81, ERoutine::Normal, false);
        Tick(1);
        TestTrue(Avatar + TEXT(" expired replies cannot replay after tracking recovers"),
            !Dialogue->IsVisible() && Mouth() < 0.001f);
        Dialogue->Respond(ECommand::Greet);
        Tick(8);
        Actor->SetSessionFade(0.2f);
        Tick(30);
        TestTrue(Avatar + TEXT(" resting closes the eyes and suppresses the reply"), Actor->IsResting()
            && Rig->GetMorphTarget(Blink) > 0.98f && Rig->GetMorphTarget(Smile) < 0.01f && Mouth() < 0.001f);
        TestTrue(Avatar + TEXT(" dialogue respects the eyelid and mouth blend limits"), bBalanced);
        Dialogue->Dismiss();
        Actor->SetSessionFade(1.0f);
        Actor->Clear();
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

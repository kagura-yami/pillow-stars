#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowCompanionReactionsTest, "PillowStars.Companion.ComicReactions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowCompanionReactionsTest::RunTest(const FString& Parameters)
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

    using ECue = EPillowCompanionLine;
    using EMode = EPillowCompanionRoutine;
    const FVector Seat(0.0, 0.0, 52.0), Viewer(170.0, 12.0, 125.0);
    const FName Faces[] = {TEXT("CompanionSqueeze"), TEXT("CompanionOwo"), TEXT("CompanionBlank"), TEXT("CompanionWink"),
        TEXT("CompanionPuff"), TEXT("CompanionShy"), TEXT("CompanionSparkle"), TEXT("CompanionTear"),
        TEXT("CompanionTease"), TEXT("CompanionSmug"), TEXT("CompanionHeart"), TEXT("CompanionDizzy"),
        TEXT("CompanionSweat"), TEXT("CompanionCat")};
    const auto Check = [&](const FString& Avatar)
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetAutonomous(true);
        Actor->SetActivityContext({}, true, 0.0f);
        Actor->Advance(1.0f / 30.0f, Viewer);
        Rig->RefreshBoneTransforms();
        FVector Head, Chest;
        if (!TestTrue(Avatar + TEXT(" accepts touch"), Actor->GetHandContactTargets(Head, Chest))) { return; }
        TSet<FName> Seen;
        bool bExclusive = true;
        float Sum = 0.0f;
        const auto Tick = [&](int32 Frames, EMode Mode = EMode::Normal, bool bTracked = true)
        {
            constexpr float Step = 1.0f / 30.0f;
            for (int32 Frame = 0; Frame < Frames; ++Frame)
            {
                Actor->SetActivityContext({}, true, 0.0f, Dialogue->IsConversing(), -FVector::ForwardVector, Mode);
                Actor->SetDialogueExpression(bTracked ? Dialogue : nullptr);
                Actor->Advance(Step, Viewer, bTracked);
                Dialogue->Advance(Step, Head, Viewer, bTracked);
                Sum = 0.0f;
                for (const FName Key : Faces)
                {
                    const float W = Rig->GetMorphTarget(Key);
                    if (W > 0.99f) { Seen.Add(Key); }
                    if (Key == Faces[0] || Key == Faces[2]) { bExclusive &= W == 0.0f || W == 1.0f; }
                    bExclusive &= W >= 0.0f && W <= 1.0f && (W == 0.0f || Sum == 0.0f);
                    Sum += W;
                }
                const auto Get = [&](const TCHAR* Key) { return Rig->GetMorphTarget(FName(Key)); };
                bExclusive &= Sum + Get(TEXT("Blink")) + Get(TEXT("CompanionJoy")) + Get(TEXT("CompanionRelax")) <= 1.005f
                    && Sum + Get(TEXT("CompanionMouthA")) + Get(TEXT("CompanionMouthO")) + Get(TEXT("CompanionSmile")) <= 1.005f;
            }
        };
        const auto Tap = [&]() { Actor->ReactToHandContact(false, Head + FVector(0, 4, 1)); };
        for (int32 Index = 0; Index < 6; ++Index)
        {
            Tap();
            Tick(12);
            if (Index == 0)
            {
                Tap();
                Tick(2);
                TestTrue(Avatar + TEXT(" contact jitter cannot replace the first squeeze"), Rig->GetMorphTarget(Faces[0]) == 1.0f);
            }
            if (Index == 1) { TestTrue(Avatar + TEXT(" the second tap gives a white-eye double take"), Rig->GetMorphTarget(Faces[2]) == 1.0f); }
            Tick(27);
            TestTrue(Avatar + TEXT(" tap expression released"), Sum == 0.0f);
        }
        for (int32 Stroke = 0; Stroke < 4; ++Stroke)
        {
            Actor->ReactToHandContact(true, Head + FVector(0, 1, 6));
            Tick(78);
        }
        for (auto Cue : {ECue::Listening, ECue::Greet, ECue::Unavailable, ECue::Unavailable, ECue::Invitation})
        {
            Dialogue->Say(FText::FromString(TEXT("Reply")), Cue);
            Tick(80);
            Dialogue->Dismiss();
            Tick(1);
        }
        for (const FName Key : Faces)
        {
            TestTrue(Avatar + TEXT(" reaches ") + Key.ToString() + TEXT(" in real interactions"), Seen.Contains(Key));
        }
        TestTrue(Avatar + TEXT(" uses at most one comic face and leaves no overlap at its peak"), bExclusive);
        Tap();
        Tick(12);
        Tick(1, EMode::Quiet);
        TestTrue(Avatar + TEXT(" wind-down clears a live reaction"), Sum == 0.0f);
        Tick(60, EMode::Drowsy);
        Tap();
        Tick(12, EMode::Drowsy);
        TestTrue(Avatar + TEXT(" drowsy touch stays quiet"), Sum == 0.0f);
        Tick(40);
        Tap();
        Tick(12);
        Tick(1, EMode::Normal, false);
        Tick(1);
        TestTrue(Avatar + TEXT(" tracking loss cancels the comic face"), Sum == 0.0f);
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

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsTrackedHand.h"
#include "PillowStarsPanelLayout.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowOS6HandInteractionTest, "PillowStars.OS6.HandInteraction",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowOS6HandInteractionTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active world"), World)) { return false; }
    auto* Pawn = World->SpawnActor<APillowStarsPawn>();
    if (!TestNotNull(TEXT("Isolated hand session"), Pawn)) { return false; }
    ON_SCOPE_EXIT { Pawn->Destroy(); };
    Pawn->bDeviceXR = Pawn->bOS6Preview = Pawn->bCanPassthrough = true;
    Pawn->PositionControls();
    if (Pawn->Panel->IsVisible()) { Pawn->TogglePanel(); }
    const FVector Eye = Pawn->View->GetComponentLocation();
    const FVector Forward = Pawn->View->GetForwardVector();
    const FVector Start = Eye + Forward * 32.0;
    constexpr float Step = 1.0f / 90.0f;
    double Time = 2.0;
    // Substitute only the device samples. Exercise the same joint validation,
    // hand selection, UI tracing, capture, release and touch response as Android.
    auto Frame = [&](int32 Side, FVector Knuckle, FVector Direction, double Gap, bool bFocus = true)
    {
        Pawn->HandInputs[0].BeginSample(EControllerHand::Left);
        Pawn->HandInputs[1].BeginSample(EControllerHand::Right);
        if (Side != INDEX_NONE)
        {
            auto& Hand = Pawn->HandInputs[Side].Joints;
            Hand.bValid = true;
            Hand.TrackingStatus = ETrackingStatus::Tracked;
            Hand.XRSpaceType = EXRSpaceType::UnrealWorldSpace;
            Hand.HandKeyLocations.Init(Knuckle, EHandKeypointCount);
            Hand.HandKeyRotations.Init(Direction.Rotation().Quaternion(), EHandKeypointCount);
            Hand.HandKeyRadii.Init(0.9f, EHandKeypointCount);
            auto Put = [&](EHandKeypoint Joint, double Distance, double Offset = 0)
            {
                Hand.HandKeyLocations[int32(Joint)] = Knuckle + Distance * Direction + FVector::UpVector * Offset;
            };
            Put(EHandKeypoint::Wrist, -9);
            Put(EHandKeypoint::Palm, -4);
            Put(EHandKeypoint::IndexDistal, 5);
            Put(EHandKeypoint::IndexTip, 7);
            Put(EHandKeypoint::ThumbTip, 7, Gap);
        }
        Time += Step;
        Pawn->ProcessXRInteraction(Step, Time, bFocus);
    };
    auto Pixel = [&](double X, double Y)
    {
        const FVector2D Local = Pawn->Panel->GetPivot() * PillowPanelLayout::Size - FVector2D(X, Y);
        return Pawn->Panel->GetComponentTransform().TransformPosition(FVector(0, Local.X, Local.Y));
    };
    auto Aim = [&](int32 Side, FVector Point, double Gap, int32 Frames = 1)
    {
        for (int32 I = 0; I < Frames; ++I) { Frame(Side, Start, (Point - Start).GetSafeNormal(), Gap); }
    };
    const FVector Air = Start + Forward * 100.0;
    Aim(0, Air, 1.5, 56);
    TestFalse(TEXT("Acquiring a closed hand does not open the panel"), Pawn->Panel->IsVisible());
    Aim(0, Air, 5.0);
    Aim(0, Air, 1.5, 40);
    TestFalse(TEXT("A short pinch in air does not open the panel"), Pawn->Panel->IsVisible());
    Aim(0, Air, 3.1, 14);
    TestTrue(TEXT("A sustained left pinch reveals the panel through gap hysteresis"), Pawn->Panel->IsVisible());
    Aim(0, Air, 5.0);
    const FVector SceneTab = Pixel(449, 518);
    Aim(1, SceneTab, 5.0, 16);
    TestTrue(TEXT("The right hand can aim and see the cursor"),
        Pawn->IsControlHovered(EPillowControl::PageScene) && Pawn->PointerDot->IsVisible());
    Aim(1, SceneTab, 1.5);
    TestTrue(TEXT("Right pinch captures the button before releasing"), Pawn->CapturedHand == 1
        && Pawn->IsControlPressed(EPillowControl::PageScene) && Pawn->GetPanelPage() == EPillowPanelPage::Tonight);
    Frame(INDEX_NONE, Start, Forward, 0);
    Aim(1, SceneTab, 1.5, 4);
    Aim(1, SceneTab, 5.0);
    TestTrue(TEXT("Lost tracking cancels rather than confirming a button"),
        Pawn->CapturedHand == INDEX_NONE && Pawn->GetPanelPage() == EPillowPanelPage::Tonight);
    Aim(1, SceneTab, 1.5);
    Aim(1, SceneTab, 5.0);
    TestTrue(TEXT("Release activates the selected tab"), Pawn->GetPanelPage() == EPillowPanelPage::Scene);
    const FVector HomeTab = Pixel(267, 518);
    Aim(0, HomeTab, 5.0, 16);
    Aim(0, HomeTab, 1.5);
    Aim(0, HomeTab, 5.0);
    TestTrue(TEXT("The other hand can take over"), Pawn->GetPanelPage() == EPillowPanelPage::Tonight);
    const FVector Low = Pixel(88, 423);
    const FVector High = Pixel(318, 423);
    Aim(0, Low, 5.0, 16);
    Aim(0, Low, 1.5);
    const float Before = Pawn->Brightness;
    Aim(0, High, 1.5, 32);
    TestTrue(TEXT("A held slider changes brightness without moving the panel"),
        Before < 0.25f && Pawn->Brightness > 0.8f && !Pawn->bDragging);
    Aim(0, High, 5.0);
    const FVector Blank = Pixel(144, 55);
    Aim(1, Blank, 5.0, 16);
    Aim(1, Blank, 1.5, 18);
    TestFalse(TEXT("A brief pinch on the title is not a grab"), Pawn->bDragging);
    Aim(1, Blank, 1.5, 9);
    TestTrue(TEXT("Holding blank panel space captures a hand grab"), Pawn->bDragging);
    const FVector OldPosition = Pawn->Controls->GetComponentLocation();
    for (int32 I = 0; I < 18; ++I)
    {
        Frame(1, Start + FVector(0, 10, 0), (Blank - Start).GetSafeNormal(), 1.5);
    }
    TestTrue(TEXT("Translating the wrist drags the grabbed panel"),
        Pawn->Controls->GetComponentLocation().Y > OldPosition.Y + 8.0);
    Frame(1, Start + FVector(0, 10, 0), (Blank - Start).GetSafeNormal(), 5.0);
    TestTrue(TEXT("Opening the fingers releases the panel"), !Pawn->bDragging && Pawn->CapturedHand == INDEX_NONE);
    const FVector Handle = Pixel(425, 55);
    Aim(1, Handle, 5.0, 20);
    Aim(1, Handle, 1.5);
    TestTrue(TEXT("The handle itself grabs immediately"), Pawn->bDragging);
    Frame(1, Start, Forward, 1.5, false);
    TestTrue(TEXT("Focus loss drops the grab and hides both pointer and mesh"),
        Pawn->CapturedHand == INDEX_NONE && !Pawn->bDragging && !Pawn->PointerDot->IsVisible()
        && Pawn->RightTrackedHand && Pawn->RightTrackedHand->bHiddenInGame);

    Pawn->TogglePanel();
    Pawn->PlaceCompanion(Eye + FVector(85, 0, -45), -FVector::ForwardVector);
    auto* Actor = Pawn->Companion.Get();
    if (!TestNotNull(TEXT("Companion rig"), Actor->MotionRig.Get())) { return false; }
    Actor->Advance(Step, Eye);
    Actor->MotionRig->RefreshBoneTransforms();
    FVector Head, Chest;
    if (!TestTrue(TEXT("Companion contact targets"), Actor->GetHandContactTargets(Head, Chest))) { return false; }
    auto Touch = [&](double Radius)
    {
        Frame(0, Head - FVector::ForwardVector * (Radius + 7), FVector::ForwardVector, 5.0);
    };
    Touch(22);
    Touch(19);
    Touch(17);
    TestTrue(TEXT("A fingertip approaching the face reaches the poke reaction"),
        Actor->HandReactionAge == 0.0f && !Actor->bPettingReaction);
    TestTrue(TEXT("A near hand is visible without a ray crossing the face"),
        Pawn->LeftTrackedHand && !Pawn->LeftTrackedHand->bHiddenInGame && !Pawn->PointerDot->IsVisible());
    Frame(INDEX_NONE, Start, Forward, 0);
    Actor->ResetHandReaction();
    Touch(19);
    for (int32 I = 0; I < 36; ++I) { Touch(FMath::Max(17.5, 19.0 - I * 0.15)); }
    TestTrue(TEXT("A slow touch and pause is a gentle reaction, not a poke"),
        Actor->bPettingReaction && Actor->HandReactionAge == 0.0f);
    Frame(INDEX_NONE, Start, Forward, 0);
    Aim(1, Head, 5.0, 12);
    Aim(1, Head, 1.5, 56);
    Aim(1, Head, 5.0);
    TestTrue(TEXT("A pinch directed at the companion opens choices without revealing the menu"),
        Pawn->CompanionDialogue->HasChoices() && !Pawn->Panel->IsVisible());
    return true;
}
#endif

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsAtmosphere.h"
#include "PillowStarsBedPosePlacement.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionASMR.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsCompanionProps.h"
#include "PillowStarsPanelPlacement.h"
#include "PillowStarsEntranceDoor.h"
#include "PillowStarsBedsidePlacement.h"
#include "PillowStarsGoodnight.h"
#include "PillowStarsBreathGuide.h"
#include "PillowStarsPassthrough.h"
#include "Algo/AllOf.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputMappingContext.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Tests/AutomationCommon.h"
#include "Widgets/SWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Layout/Children.h"

struct FPillowStarsPanelTestAccess
{
    static void CheckDoorArrivalAndDialogue(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        Pawn.ClearCompanion();
        if (!Pawn.Panel->IsVisible())
        {
            Pawn.TogglePanel();
        }
        Click(Pawn, Pawn.View->GetComponentLocation(), EPillowControl::Companion);
        const bool bEnteredDoorway = Pawn.IsCompanionOn() && Pawn.Companion->IsEntering()
            && Pawn.EntranceDoor->IsVisible() && Pawn.DoorArrival.Path.Points.Num() >= 2;
        if (!Test.TestTrue(TEXT("Summon starts the NPC behind a modeled door"), bEnteredDoorway))
        {
            return;
        }
        const FVector Viewer = Pawn.View->GetComponentLocation();
        const FTransform CameraBefore = Pawn.View->GetComponentTransform();
        const AController* Controller = Pawn.GetController();
        const FRotator ControlBefore = Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator;
        const FVector Start = Pawn.DoorArrival.FloorPose.GetLocation();
        const FVector BlockingViewer = Pawn.DoorArrival.Path.Points[1] + FVector(0, 0, 150);
        for (int32 Frame = 0; Frame < 240; ++Frame)
        {
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, BlockingViewer, true);
        }
        const double PausedTravel = Pawn.DoorArrival.Travel;
        for (int32 Frame = 0; Frame < 120; ++Frame)
        {
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, BlockingViewer, true);
        }
        Test.TestTrue(TEXT("A viewer blocking passage holds the leaf open and the rooted walk in place"),
            PausedTravel > 0.0 && PausedTravel < Pawn.DoorArrival.Path.ThresholdDistance
            && FMath::IsNearlyEqual(Pawn.DoorArrival.Travel, PausedTravel)
            && FMath::IsNearlyEqual(Pawn.EntranceDoor->GetOpen(), PillowStarsDoorway::EntryOpenFraction));

        bool bSawClosing = false;
        bool bClearWhileClosing = true;
        bool bTouchedBeforeMotion = false;
        bool bSawHandDrivenClosing = false;
        bool bLatchedBeforeWave = false;
        bool bFacedPlayerBeforeWave = false;
        bool bTestedRoomBlock = false;
        double LargestShoeHeightDifference = 0.0;
        double LargestPalmGap = 0.0;
        const FPillowStarsDoorway& Door = *Pawn.DoorArrival.Door;
        const FVector GreetingViewer = Door.Threshold + Door.Inward * 158.0 + Door.Right() * 32.0 + FVector(0.0, 0.0, 150.0);
        UPillowStarsCompanionRig* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        for (int32 Frame = 0; Frame < 1680; ++Frame)
        {
            if (!bTestedRoomBlock && Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::Walk)
            {
                const double BeforeBlock = Pawn.DoorArrival.Travel;
                FVector Heading;
                const FVector RoomBlocker = Pawn.DoorArrival.Path.Sample(BeforeBlock + 10.0, Heading) + FVector(0.0, 0.0, 150.0);
                for (int32 BlockFrame = 0; BlockFrame < 240; ++BlockFrame)
                {
                    Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, RoomBlocker, true);
                }
                Test.TestTrue(TEXT("An obstruction past the door pauses the route without abandoning the bedside destination"),
                    Pawn.DoorArrival.bWalking && Pawn.DoorArrival.Seat.IsSet()
                    && FMath::IsNearlyEqual(Pawn.DoorArrival.Travel, BeforeBlock));
                bTestedRoomBlock = true;
            }
            const bool bGreetingPlayer = Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::FacePlayer
                || Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::Greet;
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, bGreetingPlayer ? GreetingViewer : Viewer, true);
            const double Open = Pawn.EntranceDoor->GetOpen();
            if (Rig && Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::SettleDoor)
            {
                Rig->RefreshBoneTransforms();
                const FVector Target = Pawn.EntranceDoor->GetClosingPalm();
                const auto PalmGap = [Rig, &Target](const FName Wrist, const FName Finger)
                {
                    return FVector::Distance(Target, FMath::Lerp(Rig->GetBoneLocation(Wrist), Rig->GetBoneLocation(Finger), 0.5));
                };
                const double Gap = FMath::Min(PalmGap(TEXT("J_Bip_L_Hand"), TEXT("J_Bip_L_Middle1")),
                    PalmGap(TEXT("J_Bip_R_Hand"), TEXT("J_Bip_R_Middle1")));
                if (FMath::IsNearlyEqual(Open, PillowStarsDoorway::EntryOpenFraction))
                {
                    bTouchedBeforeMotion |= Gap < 9.0;
                }
                else if (Open > 0.01)
                {
                    bSawClosing = true;
                    bClearWhileClosing &= Pawn.DoorArrival.Travel >= Pawn.DoorArrival.Path.ThresholdDistance;
                    if (Open >= PillowStarsDoorway::EntryOpenFraction * (1.0 - PillowStarsDoorway::HandDrivenClosingFraction))
                    {
                        bSawHandDrivenClosing = true;
                        LargestPalmGap = FMath::Max(LargestPalmGap, Gap);
                    }
                    const double LeftZ = Rig->GetBoneLocation(TEXT("J_Bip_L_Foot")).Z;
                    const double RightZ = Rig->GetBoneLocation(TEXT("J_Bip_R_Foot")).Z;
                    LargestShoeHeightDifference = FMath::Max(LargestShoeHeightDifference, FMath::Abs(LeftZ - RightZ));
                }
            }
            else if (Rig && Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::CrossThreshold)
            {
                Rig->RefreshBoneTransforms();
            }
            if (Pawn.DoorArrival.Phase == APillowStarsPawn::FDoorArrival::EPhase::Greet)
            {
                bLatchedBeforeWave = FMath::IsNearlyZero(Open);
                const FVector ToPlayer = (GreetingViewer - Pawn.Companion->GetComponentLocation()).GetSafeNormal2D();
                bFacedPlayerBeforeWave |= (Pawn.Companion->GetForwardVector() | ToPlayer) > 0.97;
            }
        }
        Test.TestTrue(TEXT("The leaf returns after the NPC clears it and is latched before the greeting"),
            bSawClosing && bClearWhileClosing && bLatchedBeforeWave);
        Test.TestTrue(TEXT("The whole standing pose turns toward the player before the doorway greeting"), bFacedPlayerBeforeWave);
        Test.TestTrue(FString::Printf(TEXT("The palm catches the latch edge and starts closing the door (%.1f cm max gap)"),
            LargestPalmGap), bTouchedBeforeMotion && bSawHandDrivenClosing && LargestPalmGap < 9.0);
        Test.TestTrue(FString::Printf(TEXT("Both shoes have settled to the same floor before the leaf moves (%.1f cm ankle difference)"),
            LargestShoeHeightDifference), Rig && bSawClosing && LargestShoeHeightDifference < 4.0);
        Test.TestTrue(TEXT("Arrival and door contact preserve the player's camera transform and controller rotation"),
            Pawn.View->GetComponentTransform().Equals(CameraBefore, 0.001) &&
            (!Controller || Controller->GetControlRotation().Equals(ControlBefore, 0.001)));
        Test.TestTrue(TEXT("The NPC crosses the door and settles without another action"),
            bTestedRoomBlock && !Pawn.Companion->IsEntering() && !Pawn.Companion->IsStanding()
            && Pawn.EntranceDoor->IsVisible() && FMath::IsNearlyZero(Pawn.EntranceDoor->GetOpen())
            && FVector::Dist2D(Start, Pawn.DoorArrival.FloorPose.GetLocation()) > 100.0);
        FVector Head;
        if (Test.TestTrue(TEXT("The seated NPC has a live head target"), Pawn.Companion->GetActionAnchor(Head)))
        {
            const FVector AtHead = (Head - Viewer).GetSafeNormal();
            Point(Pawn, Viewer, Viewer + AtHead * 100.0, true);
            Point(Pawn, Viewer, Viewer + AtHead * 100.0, false, true);
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, Viewer, true);
            Test.TestTrue(TEXT("Clicking the NPC opens the head bubbles with the main menu closed"),
                Pawn.CompanionDialogue->HasChoices() && Pawn.CompanionDialogue->IsConversing() && !Pawn.Panel->IsVisible());
            auto* Dialogue = Pawn.CompanionDialogue.Get();
            Dialogue->SetTickWhenOffscreen(true);
            Dialogue->RequestRenderUpdate();
            Dialogue->TickComponent(0.0f, LEVELTICK_All, &Dialogue->PrimaryComponentTick);
            if (UTextureRenderTarget2D* Drawn = Dialogue->GetRenderTarget())
            {
                TArray<FColor> Pixels;
                if (Drawn->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))
                {
                    TArray64<uint8> Png;
                    FImageUtils::PNGCompressImageArray(Drawn->SizeX, Drawn->SizeY, MakeArrayView(Pixels), Png);
                    FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("DesktopChecks/SeatedChoices.png")));
                }
            }
            Dialogue->SetTickWhenOffscreen(false);
            const auto Greet = [Dialogue]() { return Dialogue->GetComponentTransform().TransformPosition(FVector(0.0, -99.0, 129.0)); };
            FVector Hit;
            Test.TestTrue(TEXT("The greeting bubble has an independent selectable ray target"),
                Pawn.CompanionDialogue->HitTest(Viewer, (Greet() - Viewer).GetSafeNormal(), Hit) == EPillowCompanionDirective::Greet);
            const FVector Lap = Pawn.CompanionDialogue->GetComponentTransform().TransformPosition(FVector(0.0, 0.0, 55.0));
            Test.TestTrue(TEXT("The seated lap invitation is separate from greeting and dismissal"),
                Pawn.CompanionDialogue->HitTest(Viewer, (Lap - Viewer).GetSafeNormal(), Hit) == EPillowCompanionDirective::Lap);
            Point(Pawn, Viewer, Lap, true);
            Point(Pawn, Viewer, Lap, false, true);
            Test.TestTrue(TEXT("Lap offer keeps her seated and frees the contact response immediately"),
                Rig && Rig->IsOfferingLap() && !Pawn.CompanionDialogue->IsConversing()
                && !Pawn.Companion->IsLyingDown() && Pawn.View->GetComponentTransform().Equals(CameraBefore, 0.001));
            if (Rig)
            {
                TGuardValue<float> Master(Pawn.Volume, 0.4f);
                TGuardValue<float> Mix(Pawn.Levels.Companion, 0.5f);
                TGuardValue<bool> Enabled(Pawn.CompanionPreferences.bASMR, false);
                // Manual pawn ticks skip the engine's skeletal mesh tick. Sample the seated legs,
                // not the last bones that were refreshed at the door latch.
                const auto Settle = [&]()
                {
                    for (int32 Frame = 0; Frame < 90; ++Frame)
                    {
                        Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, Viewer, true);
                        Rig->RefreshBoneTransforms();
                    }
                };
                Settle();
                const FVector Eye = FMath::Lerp(Rig->GetBoneLocation(TEXT("J_Bip_L_UpperLeg")),
                    Rig->GetBoneLocation(TEXT("J_Bip_L_LowerLeg")), 0.64) + FVector::UpVector * 16.0;
                const auto Rest = [&]()
                {
                    Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, Eye, true,
                        -Pawn.Companion->GetForwardVector(), FVector::UpVector);
                    Rig->RefreshBoneTransforms();
                };
                for (int32 Frame = 0; Frame < 120; ++Frame) { Rest(); }
                Test.TestTrue(FString::Printf(TEXT("Lap contact still strokes the head with ASMR muted (support %.2f, caress %.2f)"),
                    Rig->GetLapSupport(), Rig->GetCaressWeight()),
                    Rig->GetCaressWeight() > 0.9 && !Pawn.CareAudio->HasPlaybackRequest());
                Pawn.CompanionPreferences.bASMR = true;
                for (int32 Frame = 0; Frame < 32 && !Pawn.CareAudio->HasPlaybackRequest(); ++Frame) { Rest(); }
                Test.TestTrue(TEXT("The active stroke reaches the pawn audio component at the mixed level"),
                    Pawn.CareAudio->HasPlaybackRequest() && FMath::IsNearlyEqual(Pawn.CareAudio->VolumeMultiplier, 0.2f));
                Pawn.CompanionPreferences.bASMR = false;
                Rest();
                Test.TestTrue(TEXT("Disabling ASMR mid-stroke leaves the tracked camera and caress alone"),
                    !Pawn.CareAudio->HasPlaybackRequest() && Rig->GetCaressWeight() > 0.9
                    && Pawn.View->GetComponentTransform().Equals(CameraBefore, 0.001));
                Settle();
                Pawn.ReceiveCompanionDirective(EPillowCompanionDirective::Lap);
                Test.TestTrue(TEXT("A fresh invitation is accepted after lifting off"), Rig->IsOfferingLap());
            }
            Pawn.CompanionDialogue->Open(false, EPillowCompanionPose::Seated);
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, Viewer, true);
            Point(Pawn, Viewer, Greet(), true);
            Point(Pawn, Viewer, Greet(), false, true);
            Test.TestTrue(TEXT("Selecting the greeting replaces the choices with a conversational reply"),
                !Pawn.CompanionDialogue->HasChoices() && Pawn.CompanionDialogue->IsConversing() && Rig && !Rig->IsOfferingLap());
            Pawn.CompanionDialogue->Dismiss();
            Pawn.CompanionDialogue->Say(FText::FromString(TEXT("Ambient invitation")));
            Test.TestFalse(TEXT("An ambient invitation does not open a conversation"), Pawn.CompanionDialogue->IsConversing());
        }
        Pawn.ClearCompanion();
        Test.TestFalse(TEXT("Dismissing the companion clears the latched door"), Pawn.EntranceDoor->IsVisible());
    }

    static void CheckStandingStance(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        const FVector Floor = Pawn.GetActorTransform().TransformPosition(FVector(177.0, 56.0, -136.0));
        const FTransform Camera = Pawn.View->GetComponentTransform();
        const FTransform Stance(Pawn.GetActorRotation(), Floor);
        UPillowStarsCompanionRig* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        if (!Test.TestTrue(TEXT("The standing stance test can place a grounded rig"), Rig && Pawn.Companion->BeginDoorEntrance(Stance)))
        {
            return;
        }
        Pawn.bCompanion = true;
        Pawn.Companion->FinishEntranceStanding();
        Pawn.DoorArrival.FloorPose = Stance;
        const FVector Forward = Stance.GetUnitAxis(EAxis::X);
        const FVector Right = Stance.GetUnitAxis(EAxis::Y);
        const auto Tick = [&](const FVector& Viewer)
        {
            Pawn.AdvanceCompanionInteraction(1.0f / 60.0f, Viewer, true);
            Rig->RefreshBoneTransforms();
        };
        Tick(Floor + Forward * 180.0 + FVector(0.0, 0.0, 150.0));
        const FVector InitialLeft = Rig->GetBoneLocation(TEXT("J_Bip_L_Foot"));
        const FVector InitialRight = Rig->GetBoneLocation(TEXT("J_Bip_R_Foot"));
        for (int32 Frame = 0; Frame < 60; ++Frame)
        {
            Tick(Floor + Right * (Frame % 2 == 0 ? 180.0 : -180.0) + FVector(0.0, 0.0, 150.0));
        }
        for (int32 Frame = 0; Frame < 60; ++Frame)
        {
            Tick(Floor + Right * 32.0 + FVector(0.0, 0.0, 150.0));
        }
        for (int32 Frame = 0; Frame < 180; ++Frame)
        {
            const FVector Offset = Frame < 90 ? Right * 180.0 : -Forward * 120.0;
            Tick(Floor + Offset + FVector(0.0, 0.0, 150.0));
        }
        Test.TestTrue(TEXT("An idle standing companion keeps the grounded stance as the player moves around"),
            Pawn.Companion->IsStanding() && Pawn.DoorArrival.Turn.Steps == 0
            && (Pawn.Companion->GetForwardVector() | Forward) > 0.999
            && Rig->GetBoneLocation(TEXT("J_Bip_L_Foot")).Equals(InitialLeft, 0.5)
            && Rig->GetBoneLocation(TEXT("J_Bip_R_Foot")).Equals(InitialRight, 0.5));
        Test.TestTrue(TEXT("The idle stance keeps its position and the user camera"),
            Pawn.Companion->GetComponentLocation().Equals(Floor, 0.001)
            && Pawn.View->GetComponentTransform().Equals(Camera, 0.001));
        Pawn.ClearCompanion();
    }

    static void CheckSocialBoundaries(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        using ELine = EPillowCompanionLine;
        const FTransform Camera = Pawn.View->GetComponentTransform();
        const FVector Eye = Camera.GetLocation();
        const FVector Seat = Eye + FVector(145, 0, -68);
        const bool bOpen = Pawn.Panel->IsVisible();
        auto* Actor = Pawn.Companion.Get();
        auto* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        if (!Test.TestNotNull(TEXT("Social interaction uses an animated body"), Rig)) { return; }
        const auto Tick = [&](int32 Frame, bool bValid = true)
        {
            Pawn.HandInputs[0].SocialPalm.Reset();
            if (Frame >= 0) { Pawn.HandInputs[0].SocialPalm = Eye + FVector(37, -21 + 12 * FMath::Cos(Frame * UE_DOUBLE_PI / 15.0), -8); }
            Pawn.AdvanceCompanionInteraction(1.0f / 60, Eye, bValid, FVector::ForwardVector);
            Rig->RefreshBoneTransforms();
        };
        const auto Begin = [&]
        {
            Pawn.CompanionDialogue->Dismiss();
            Pawn.bCompanion = true;
            Pawn.CurrentMattress = {};
            Actor->Place(Seat, -FVector::ForwardVector);
            Actor->SetAutonomous(true);
            Actor->SetPace(EPillowCompanionPace::Natural);
            for (int32 I = 0; I < 15; ++I) { Tick(-1); }
        };
        const auto Wave = [&]
        {
            for (int32 I = 0; I < 88; ++I) { Tick(I); }
            return Pawn.CompanionDialogue->GetLine();
        };
        Begin();
        Pawn.Panel->SetVisibility(true);
        Test.TestTrue(TEXT("Movement over the menu is not a wave"), Wave() == ELine::None);
        Pawn.Panel->SetVisibility(false);
        Pawn.HandInputs[1].Trigger.bDown = true;
        Test.TestTrue(TEXT("A held trigger on either hand prevents replies"), Wave() == ELine::None);
        Pawn.HandInputs[1].Trigger.bDown = false;
        Pawn.Bedtime.bGuiding = true;
        Test.TestTrue(TEXT("A wave cannot interrupt a breathing guide"), Wave() == ELine::None);
        Pawn.Bedtime.bGuiding = false;
        Pawn.Bedtime.bDrowsy = true;
        Test.TestTrue(TEXT("A wave cannot interrupt the user's wind-down"), Wave() == ELine::None);
        Pawn.Bedtime.bDrowsy = false;
        Begin();
        Pawn.CompanionDialogue->Open(false, EPillowCompanionPose::Seated);
        Test.TestTrue(TEXT("A hand motion never replaces explicit choices"), Wave() == ELine::Listening);
        Begin();
        for (int32 I = 0; I < 45; ++I) { Tick(I, I != 22); }
        for (int32 I = 0; I < 25; ++I) { Tick(-1); }
        Test.TestTrue(TEXT("No deferred reply after interrupted tracking"), Pawn.CompanionDialogue->GetLine() == ELine::None);
        Begin();
        for (int32 I = 0; I < 65; ++I)
        {
            if (I == 19)
            {
                FVector Head, Chest;
                if (Actor->GetHandContactTargets(Head, Chest)) { Actor->ReactToHandContact(true, Head); }
            }
            Tick(I);
        }
        Test.TestTrue(TEXT("A stroke takes priority over the hand passing by the head"),
            Pawn.CompanionDialogue->GetLine() == ELine::None && Rig->GestureWave < 0.01);
        Begin();
        Test.TestTrue(TEXT("A free wave works without a known mattress and cannot promise a seat"),
            Wave() == ELine::Greet && Actor->Social.Question == 0.0f && Rig->GestureWave > 0.3);
        Begin();
        Actor->SetPace(EPillowCompanionPace::Quiet);
        Test.TestTrue(TEXT("Quiet companions answer deliberate waves without an invitation"),
            Wave() == ELine::Greet && Actor->Social.Question == 0.0f);
        Test.TestTrue(TEXT("Social replies move neither the viewer nor the seat"),
            Pawn.View->GetComponentTransform().Equals(Camera, 0.001) && Actor->GetComponentLocation().Equals(Seat, 0.01));
        Pawn.HandInputs[0].SocialPalm.Reset();
        Actor->SetPace(Pawn.CompanionPreferences.Pace);
        Pawn.ClearCompanion();
        Pawn.Panel->SetVisibility(bOpen);
    }

    static UWidgetComponent* GetPanel(const APillowStarsPawn& Pawn)
    {
        return Pawn.Panel;
    }

    static FVector OnPanel(APillowStarsPawn& Pawn, const FVector2D& Pixel)
    {
        const FVector2D Local = Pawn.Panel->GetPivot() * PillowPanelLayout::Size - Pixel;
        return Pawn.Panel->GetComponentTransform().TransformPosition(FVector(0.0, Local.X, Local.Y));
    }

    static FVector Center(APillowStarsPawn& Pawn, EPillowControl Control)
    {
        for (const FPillowControlBounds& Bounds : PillowPanelLayout::Controls)
        {
            if (Bounds.Control == Control)
            {
                const auto Resolved = Pawn.GetPanelBounds(Bounds);
                const FVector2D Pixel(Resolved.X + Resolved.Width * 0.5, Resolved.Y + Resolved.Height * 0.5);
                return OnPanel(Pawn, Pixel);
            }
        }
        return FVector::ZeroVector;
    }

    static bool TracePassesThroughPanelGap(APillowStarsPawn& Pawn, const FVector& Origin)
    {
        using namespace PillowPanelLayout;
        const FVector2D Gap(Size.X * 0.5, (Window.Position.Y + Window.Size.Y + Navigation.Position.Y) * 0.5);
        const FVector Direction = (OnPanel(Pawn, Gap) - Origin).GetSafeNormal();
        const auto Hit = Pawn.TracePanel(Origin, Direction);
        return Hit.bOnPlane && !Hit.bOnPanel && Hit.Control == EPillowControl::None;
    }

    static void Point(APillowStarsPawn& Pawn, const FVector& Origin, const FVector& Point,
        bool bPress = false, bool bRelease = false, const FTransform* Pose = nullptr, bool bImmediateGrab = false,
        const FVector2D& Stick = FVector2D::ZeroVector)
    {
        Pawn.UpdatePanelRay(Origin, (Point - Origin).GetSafeNormal(), bPress, bRelease, true, 1.0f / 90.0f, Pose, bImmediateGrab, Stick);
    }

    static void Click(APillowStarsPawn& Pawn, const FVector& Origin, EPillowControl Control)
    {
        const auto ClickVisible = [&](EPillowControl Button)
        {
            const FVector Target = Center(Pawn, Button);
            Point(Pawn, Origin, Target, true);
            Point(Pawn, Origin, Target, false, true);
        };
        const TOptional<EPillowPanelPage> Page = PillowPanelLayout::GetControlPage(Control);
        if (Page && *Page != Pawn.GetPanelPage())
        {
            switch (*Page)
            {
            case EPillowPanelPage::Tonight: ClickVisible(EPillowControl::PageTonight); break;
            case EPillowPanelPage::Routines:
                ClickVisible(EPillowControl::PageTonight);
                ClickVisible(EPillowControl::OpenRoutines);
                break;
            case EPillowPanelPage::Scene: ClickVisible(EPillowControl::PageScene); break;
            case EPillowPanelPage::Audio: ClickVisible(EPillowControl::PageAudio); break;
            case EPillowPanelPage::Mixer:
                ClickVisible(EPillowControl::PageAudio);
                ClickVisible(EPillowControl::OpenMixer);
                break;
            case EPillowPanelPage::Companion: ClickVisible(EPillowControl::PageCompanion); break;
            case EPillowPanelPage::CompanionPreferences:
                ClickVisible(EPillowControl::PageCompanion);
                ClickVisible(EPillowControl::OpenCompanionPreferences);
                break;
            case EPillowPanelPage::CustomTimer:
                if (Pawn.GetPanelPage() != EPillowPanelPage::Timer) { ClickVisible(EPillowControl::Timer); }
                ClickVisible(EPillowControl::TimerCustom);
                break;
            case EPillowPanelPage::Timer: ClickVisible(EPillowControl::Timer); break;
            case EPillowPanelPage::Settings: ClickVisible(EPillowControl::Settings); break;
            case EPillowPanelPage::Count: checkNoEntry(); break;
            }
        }
        ClickVisible(Control);
    }

    // Exercise precisely the surface under the controller, without implicit page navigation.
    static void PressVisible(FAutomationTestBase& Test, APillowStarsPawn& Pawn, EPillowControl Control)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        const FVector Target = Center(Pawn, Control);
        Point(Pawn, Eye, Target);
        if (Test.TestTrue(FString::Printf(TEXT("Ray reaches the visible button %d"), static_cast<int32>(Control)),
            Control != EPillowControl::OpenRelease && Pawn.IsControlVisible(Control) && Pawn.IsControlHovered(Control)))
        {
            Point(Pawn, Eye, Target, true);
            Point(Pawn, Eye, Target, false, true);
        }
    }

    static void ExpandPlaybackPanel(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        const double Deadline = Pawn.TimerDeadline;
        Test.TestTrue(TEXT("Playback reopens the mini panel"), Pawn.Panel->IsVisible() && Pawn.IsMiniPanel());
        PressVisible(Test, Pawn, EPillowControl::ExpandPanel);
        Test.TestTrue(TEXT("Expand opens full controls without changing playback time"),
            Pawn.Panel->IsVisible() && !Pawn.IsMiniPanel() && Pawn.TimerDeadline == Deadline);
    }

    // Check the rendered Slate branch, including nested card labels, not just the timer getter.
    static bool HasVisibleClock(SWidget& Widget, bool bIncludeDurations = false)
    {
        if (!Widget.GetVisibility().IsVisible()) { return false; }
        if (Widget.GetType() == TEXT("STextBlock"))
        {
            const FString Text = static_cast<STextBlock&>(Widget).GetText().ToString();
            if (bIncludeDurations && Text.Contains(TEXT("分钟"))) { return true; }
            for (int32 Index = 1; Index + 1 < Text.Len(); ++Index)
            {
                if ((Text[Index] == ':' || Text[Index] == 0xFF1A) && FChar::IsDigit(Text[Index - 1])
                    && FChar::IsDigit(Text[Index + 1])) { return true; }
            }
            return false;
        }
        FChildren* Children = Widget.GetChildren();
        for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
        {
            if (HasVisibleClock(Children->GetChildAt(Index).Get(), bIncludeDurations)) { return true; }
        }
        return false;
    }

    static void CheckPanelFollow(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        const FTransform Camera = Pawn.View->GetComponentTransform();
        const FTransform Before = Pawn.Controls->GetComponentTransform();
        const FVector Scale = Pawn.Panel->GetRelativeScale3D();
        const FTransform Offset = Before.GetRelativeTransform(Pawn.PanelViewFrame);
        const FRotator Turn(-24.0, Pawn.PanelViewFrame.Rotator().Yaw + 62.0, 17.0);
        const FVector Eye = Camera.GetLocation() + FVector(12.0, -8.0, 3.0);
        const FTransform Target(FRotator(Turn.Pitch, Turn.Yaw, 0.0), Eye);
        const FTransform Expected = Offset * Target;
        Pawn.FollowPanelView(Eye, Turn.Quaternion(), 1.0f / 90.0f);
        const FTransform FirstStep = Pawn.Controls->GetComponentTransform();
        Test.TestTrue(TEXT("A head turn moves the panel smoothly toward the new view"),
            !FirstStep.Equals(Before, 0.1) && !FirstStep.Equals(Expected, 0.1)
            && FMath::IsNearlyZero(Pawn.PanelViewFrame.Rotator().Roll, 0.01));

        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            Pawn.FollowPanelView(Eye, Turn.Quaternion(), 1.0f / 90.0f);
        }
        Test.TestTrue(TEXT("The panel follows the new view with its adjusted offset, depth, and scale"),
            Pawn.Controls->GetComponentTransform().Equals(Expected, 0.01)
            && Pawn.Panel->GetRelativeScale3D().Equals(Scale)
            && Pawn.View->GetComponentTransform().Equals(Camera));
        Point(Pawn, Eye, Center(Pawn, EPillowControl::Noise));
        Test.TestTrue(TEXT("A controller ray hits the relocated button"), Pawn.IsControlHovered(EPillowControl::Noise));

        const FVector Slider = Center(Pawn, EPillowControl::BrightnessSlider);
        const FTransform BeforePress = Pawn.Controls->GetComponentTransform();
        const float Brightness = Pawn.GetSliderValue(EPillowControl::BrightnessSlider);
        Point(Pawn, Eye, Slider, true);
        Pawn.FollowPanelView(Eye, Camera.GetRotation(), 0.1f);
        Test.TestTrue(TEXT("A held slider keeps the panel under the pointer through a head turn"),
            Pawn.bPanelPressActive && Pawn.Controls->GetComponentTransform().Equals(BeforePress));
        Point(Pawn, Eye, Slider, false, true);
        Pawn.SetSliderValue(EPillowControl::BrightnessSlider, Brightness);
        Pawn.FollowPanelView(Eye, Camera.GetRotation(), 1.0f / 90.0f);
        Test.TestTrue(TEXT("The panel resumes following on slider release"),
            !Pawn.Controls->GetComponentTransform().Equals(BeforePress, 0.1));

        const FVector Handle = Center(Pawn, EPillowControl::Move);
        const FTransform Grip((Handle - Eye).Rotation(), Eye);
        Point(Pawn, Eye, Handle, true, false, &Grip, true);
        const FTransform Grabbed = Pawn.Controls->GetComponentTransform();
        Pawn.FollowPanelView(Eye, Turn.Quaternion(), 0.1f);
        Test.TestTrue(TEXT("While grabbed, head movement does not move the panel"),
            Pawn.bDragging && Pawn.Controls->GetComponentTransform().Equals(Grabbed));
        Point(Pawn, Eye, Handle, false, true, &Grip);
        Pawn.FollowPanelView(Eye, Turn.Quaternion(), 1.0f / 90.0f);
        Test.TestTrue(TEXT("Releasing a grab keeps its placement relative to the latest view"),
            !Pawn.bDragging && Pawn.Controls->GetComponentTransform().Equals(Grabbed));
        const auto GrabOffset = Grabbed.GetRelativeTransform(Pawn.PanelViewFrame);
        const auto Reopened = GrabOffset * PillowPanelPlacement::ViewFrame(Camera.GetLocation(), Camera.GetRotation());
        Pawn.TogglePanel();
        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            Pawn.FollowPanelView(Camera.GetLocation(), Camera.GetRotation(), 1.0f / 90.0f);
        }
        Test.TestTrue(TEXT("A hidden custom panel has no ticks or tracking transform updates"),
            !Pawn.Panel->IsComponentTickEnabled() && Pawn.Controls->GetComponentTransform().Equals(Grabbed));
        Pawn.TogglePanel();
        Test.TestTrue(TEXT("Reopening in a new view restores the user's offset and size immediately"),
            Pawn.Controls->GetComponentTransform().Equals(Reopened, 0.01)
            && Pawn.Panel->GetRelativeScale3D().Equals(Scale) && Pawn.View->GetComponentTransform().Equals(Camera));
        ExpandPlaybackPanel(Test, Pawn);
    }

    static void RebaseGrab(APillowStarsPawn& Pawn, const FTransform& Pose)
    {
        Pawn.RebasePanelGrab(Pose);
    }

    static bool CursorVisible(const APillowStarsPawn& Pawn)
    {
        return Pawn.PointerDot->IsVisible() && Pawn.PointerBeam->IsVisible();
    }

    static bool RecordingsStartUnloaded(const APillowStarsPawn& Pawn)
    {
        return Pawn.Recordings.Num() == 5 && Algo::AllOf(Pawn.Recordings, [](const UAudioComponent* Recording)
        {
            return Recording && !Recording->Sound;
        });
    }

    static bool OnlyCampfireLoaded(const APillowStarsPawn& Pawn)
    {
        return Pawn.Recordings.Num() == 5 && Pawn.Recordings.Last()->Sound
            && Pawn.Recordings.Last()->Sound->GetFName() == TEXT("S_Campfire")
            && Algo::AllOf(MakeArrayView(Pawn.Recordings.GetData(), Pawn.Recordings.Num() - 1),
                [](const UAudioComponent* Recording) { return !Recording->Sound; });
    }

    static void CheckAudioHandoff(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        const int32 Campfire = Pawn.PlayingRecordingIndex;
        Pawn.ToggleRecording(EPillowControl::Ocean);
        Pawn.SetMixerLevel(EPillowControl::NatureLevel, 0.35f);
        Test.TestTrue(TEXT("A pending replacement retains the playing loop"),
            Pawn.PendingRecordingLoad && Pawn.PlayingRecordingIndex == Campfire && OnlyCampfireLoaded(Pawn));
        Pawn.ToggleRecording(EPillowControl::Campfire);
        Test.TestTrue(TEXT("Returning to the playing track cancels the replacement without dropping the loop"),
            !Pawn.PendingRecordingLoad && Pawn.PlayingRecordingIndex == Campfire && OnlyCampfireLoaded(Pawn)
            && FMath::IsNearlyEqual(Pawn.Recordings.Last()->VolumeMultiplier, 0.35f * Pawn.Volume));
        Pawn.SetMixerLevel(EPillowControl::NatureLevel, 1.0f);
    }

    static void CheckMixer(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using namespace PillowPanelLayout;
        const FVector Eye = Pawn.View->GetComponentLocation();
        const auto Before = Pawn.CaptureMix();
        const auto Room = Pawn.Brightness;
        const auto Scene = Pawn.Scene;
        const auto Deadline = Pawn.TimerDeadline;
        const float Master = Pawn.Volume;
        const FString Temp = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("TestMix-"), TEXT(".mix"));
        TGuardValue<FString> TestFile(Pawn.MixFile, Temp);
        TGuardValue<TOptional<FPillowSavedMix>> TestFavorite(Pawn.SavedMix, TOptional<FPillowSavedMix>());
        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        ExpandPlaybackPanel(Test, Pawn);
        Click(Pawn, Eye, EPillowControl::PageAudio);
        Click(Pawn, Eye, EPillowControl::OpenMixer);
        Test.TestTrue(TEXT("Mixer is inside Sound and intercepts only its visible controls"),
            Pawn.GetPanelPage() == EPillowPanelPage::Mixer && Pawn.IsControlSelected(EPillowControl::PageAudio)
            && !Pawn.IsControlVisible(EPillowControl::Campfire) && !Pawn.IsControlVisible(EPillowControl::QuickMix)
            && !Pawn.IsControlVisible(EPillowControl::PlayMix));
        const auto Drag = [&](const FPillowControlBounds& Rect, double Fraction)
        {
            const double X = Rect.X + TrackInset + Fraction * (Rect.Width - 2.0 * TrackInset);
            const FVector Target = OnPanel(Pawn, FVector2D(X, Rect.Y + SliderTrackY + 3.5));
            Point(Pawn, Eye, Center(Pawn, Rect.Control), true);
            Point(Pawn, Eye, Target);
            Point(Pawn, Eye, Target, false, true);
            Test.TestTrue(TEXT("Layer ray matches its own painted track"), FMath::IsNearlyEqual(
                Pawn.GetSliderValue(Rect.Control), static_cast<float>(Fraction), 0.001f));
        };
        Drag(MixerSliders[0], 0.58);
        Drag(MixerSliders[1], 0.17);
        Drag(MixerSliders[2], 0.84);
        Drag(MixerSliders[3], 0.32);
        Test.TestTrue(TEXT("All four layers have independent output and preserve master volume"),
            FMath::IsNearlyEqual(Pawn.Rain->VolumeMultiplier, Master * 0.58f)
            && FMath::IsNearlyEqual(Pawn.Noise->VolumeMultiplier, Master * 0.17f)
            && FMath::IsNearlyEqual(Pawn.Recordings.Last()->VolumeMultiplier, Master * 0.84f)
            && FMath::IsNearlyEqual(Pawn.Purr->VolumeMultiplier, Master * 0.32f)
            && Pawn.Volume == Master && Pawn.Brightness == Room && Pawn.Scene == Scene);
        Test.TestTrue(TEXT("An eye-origin ray draws a small cursor without the near beam cap"),
            Pawn.PointerDot->IsVisible() && !Pawn.PointerBeam->IsVisible());
        Capture(TEXT("Mixer.png"));
        const FVector CloseHand = Eye + FVector(8, 9, -5);
        Point(Pawn, CloseHand, Center(Pawn, EPillowControl::CompanionLevel));
        const FTransform Beam = Pawn.PointerBeam->GetComponentTransform();
        Test.TestTrue(TEXT("A nearby hand still points at the slider with a clipped beam"),
            CursorVisible(Pawn) && Pawn.IsControlHovered(EPillowControl::CompanionLevel)
            && FVector::Distance(Beam.TransformPosition(FVector(-50, 0, 0)), Eye) > 26.9);
        Capture(TEXT("MixerPointer.png"));
        Click(Pawn, Eye, EPillowControl::SaveMix);
        Pawn.SavedMix = FPillowSavedMix::Load(Temp);
        Test.TestTrue(TEXT("Saved levels round-trip without playing a second time"),
            Pawn.MatchesSavedMix() && !Pawn.IsControlVisible(EPillowControl::SaveMix));
        Drag(MixerSliders[0], 0.0);
        Drag(MixerSliders[1], 0.0);
        Drag(MixerSliders[3], 0.0);
        Test.TestTrue(TEXT("Zero turns off both beds and mutes spatial audio without muting nature"),
            !Pawn.bRain && !Pawn.bNoise && Pawn.CompanionVolume() == 0.0f && Pawn.IsControlVisible(EPillowControl::PlayMix)
            && Pawn.IsControlSelected(EPillowControl::Campfire));
        Capture(TEXT("MixerRecall.png"));
        Click(Pawn, Eye, EPillowControl::PageTonight);
        Test.TestTrue(TEXT("A favorite adds a start action to Tonight"), Pawn.IsControlVisible(EPillowControl::QuickMix));
        Capture(TEXT("TonightFavorite.png"));
        Click(Pawn, Eye, EPillowControl::QuickMix);
        Test.TestTrue(TEXT("A favorite restores only the sound layers"), Pawn.MatchesSavedMix() && Pawn.bRain && Pawn.bNoise
            && Pawn.GetPanelPage() == EPillowPanelPage::Mixer && Pawn.TimerDeadline == Deadline && Pawn.Volume == Master
            && Pawn.Scene == Scene && Pawn.Brightness == Room);
        Pawn.SetNightGain(0.4f);
        Test.TestTrue(TEXT("Taper multiplies rather than replacing custom gains"),
            FMath::IsNearlyEqual(Pawn.Recordings.Last()->VolumeMultiplier, Master * 0.84f * 0.4f));
        Pawn.ToggleRain();
        const float Tail = Pawn.Rain->VolumeMultiplier;
        Pawn.SetNightGain(1.0f);
        Test.TestEqual(TEXT("Restoring gain cannot amplify an outgoing rain loop"), Pawn.Rain->VolumeMultiplier, Tail);
        Pawn.ApplyMix(Before);
        Click(Pawn, Eye, EPillowControl::PickSounds);
        Test.TestTrue(TEXT("Mixer returns to source choices"), Pawn.GetPanelPage() == EPillowPanelPage::Audio
            && !Pawn.IsControlVisible(EPillowControl::RainLevel) && Pawn.IsControlVisible(EPillowControl::Noise));
        Pawn.TogglePanel();
        IFileManager::Get().Delete(*Temp);
    }

    static void CheckDefaultAvatar(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void()> Capture)
    {
        {
            TGuardValue<TSet<EPillowControl>> PublicBuild(Pawn.AvailableAvatars, TSet<EPillowControl>{EPillowControl::AvatarVictoria});
            Pawn.Panel->RequestRenderUpdate();
            Test.TestTrue(TEXT("One installed avatar has no dead selector and preserves summon and placement"),
                !Pawn.IsControlVisible(EPillowControl::AvatarVictoria) && Pawn.IsControlVisible(EPillowControl::Companion)
                && Pawn.IsControlVisible(EPillowControl::BedsidePlacement));
            Capture();
        }
        Pawn.Panel->RequestRenderUpdate();
    }

    static void CheckCompanionPreferences(FAutomationTestBase& Test, APillowStarsPawn& Pawn,
        TFunctionRef<void(const TCHAR*)> Capture)
    {
        using Button = EPillowControl;
        using Page = EPillowPanelPage;
        Test.TestTrue(TEXT("Automation starts with real companion preferences disconnected"), Pawn.CompanionPreferenceFile.IsEmpty());
        const FString Temp = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("TestCompanion-"), TEXT(".bin"));
        TGuardValue<FString> File(Pawn.CompanionPreferenceFile, Temp);
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const auto Snapshot = [&](const TCHAR* Name)
        {
            Pawn.CancelPanelPointer();
            Pawn.Panel->RequestRenderUpdate();
            Capture(Name);
        };
        const auto MeshPath = [&]() -> FString
        {
            const auto* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
            return Rig && Rig->GetSkeletalMeshAsset() ? Rig->GetSkeletalMeshAsset()->GetPathName() : FString();
        };
        const FString DefaultMesh = MeshPath();
        const double Deadline = Pawn.TimerDeadline;
        const float Volume = Pawn.Volume;
        const float CompanionLevel = Pawn.GetSliderValue(Button::CompanionLevel);
        const bool bHasChoices = Pawn.HasAvatarChoices();
        Button Selected = Button::AvatarVictoria;
        for (Button Avatar : PillowPanelLayout::Avatars)
        {
            if (Avatar != Button::AvatarVictoria && Pawn.IsControlVisible(Avatar))
            {
                Press(Avatar);
                Selected = Avatar;
                break;
            }
        }
        const FString SelectedMesh = MeshPath();
        Test.TestTrue(TEXT("The unplaced character can be selected without summoning"),
            Pawn.IsControlSelected(Selected) && !Pawn.IsCompanionOn() && !Pawn.Companion->IsPlaced()
            && (!bHasChoices || (Selected != Button::AvatarVictoria && !SelectedMesh.IsEmpty() && SelectedMesh != DefaultMesh)));
        Press(Button::OpenCompanionPreferences);
        Test.TestTrue(TEXT("Preferences stay inside Companion and hide placement actions"),
            Pawn.GetPanelPage() == Page::CompanionPreferences && Pawn.IsControlSelected(Button::PageCompanion)
            && !Pawn.IsControlVisible(Button::Companion) && !Pawn.IsControlVisible(Button::BedsidePlacement)
            && !Pawn.IsControlVisible(Selected) && Pawn.IsControlSelected(Button::PaceNatural)
            && Pawn.IsControlVisible(Button::CompanionASMR) && Pawn.IsControlSelected(Button::CompanionASMR)
            && Pawn.IsControlVisible(Button::RememberAvatar) == bHasChoices
            && (!bHasChoices || Pawn.IsControlSelected(Button::RememberAvatar)));
        Press(Button::PaceGradual);
        Test.TestTrue(TEXT("Gradual pacing is exclusive and saved locally"),
            Pawn.IsControlSelected(Button::PaceGradual) && !Pawn.IsControlSelected(Button::PaceNatural)
            && !Pawn.IsControlSelected(Button::PaceQuiet) && IFileManager::Get().FileSize(*Temp) > 0);
        Snapshot(TEXT("CompanionPace.png"));
        Press(Button::CompanionASMR);
        Test.TestTrue(TEXT("Muting near-ear sounds leaves playback, avatar and pacing untouched"),
            !Pawn.IsControlSelected(Button::CompanionASMR) && Pawn.IsControlSelected(Button::PaceGradual)
            && Pawn.TimerDeadline == Deadline && Pawn.Volume == Volume && Pawn.GetSliderValue(Button::CompanionLevel) == CompanionLevel
            && Pawn.IsControlSelected(Selected) && MeshPath() == SelectedMesh && !Pawn.IsCompanionOn());
        Snapshot(TEXT("CompanionASMROff.png"));
        Press(Button::OpenCompanionPreferences);
        Test.TestTrue(TEXT("The header returns to the character picker"),
            Pawn.GetPanelPage() == Page::Companion && !Pawn.IsControlVisible(Button::PaceQuiet)
            && !Pawn.IsControlVisible(Button::CompanionASMR));
        Snapshot(TEXT("CompanionGradual.png"));

        // Simulate opening the same profile in a default-only package, without erasing the personal selection.
        {
            TGuardValue<TSet<Button>> PublicBuild(Pawn.AvailableAvatars, TSet<Button>{Button::AvatarVictoria});
            Pawn.LoadCompanionPreferences();
            Press(Button::OpenCompanionPreferences);
            Test.TestTrue(TEXT("A missing remembered rig falls back to Victoria without losing pacing"),
                Pawn.IsControlSelected(Button::AvatarVictoria) && MeshPath() == DefaultMesh
                && Pawn.IsControlSelected(Button::PaceGradual) && !Pawn.IsControlVisible(Button::RememberAvatar));
            Test.TestTrue(TEXT("The default-only package also respects the saved ASMR opt-out"),
                Pawn.IsControlVisible(Button::CompanionASMR) && !Pawn.IsControlSelected(Button::CompanionASMR));
            Press(Button::CompanionASMR);
            Test.TestTrue(TEXT("The public build can restore near-ear sound without changing volume"),
                Pawn.IsControlSelected(Button::CompanionASMR) && Pawn.Volume == Volume
                && Pawn.GetSliderValue(Button::CompanionLevel) == CompanionLevel);
            Snapshot(TEXT("CompanionPacePublic.png"));
            Press(Button::PageCompanion);
            Test.TestTrue(TEXT("The Companion tab also returns to the picker"), Pawn.GetPanelPage() == Page::Companion);
        }
        Pawn.LoadCompanionPreferences();
        Test.TestTrue(TEXT("Reopening with the original rigs restores the saved mesh and keeps the room empty"),
            Pawn.IsControlSelected(Selected) && MeshPath() == SelectedMesh && !Pawn.IsCompanionOn() && !Pawn.IsWaitingForRoom()
            && Pawn.IsControlSelected(Button::CompanionASMR));
        Press(Button::OpenCompanionPreferences);
        if (bHasChoices)
        {
            Press(Button::RememberAvatar);
            Test.TestTrue(TEXT("Opting out keeps the current selection for this session"),
                !Pawn.IsControlSelected(Button::RememberAvatar) && Pawn.IsControlSelected(Selected) && MeshPath() == SelectedMesh);
        }
        Press(Button::PaceQuiet);
        Snapshot(TEXT("CompanionPaceOff.png"));
        Press(Button::PageCompanion);
        Pawn.LoadCompanionPreferences();
        Test.TestTrue(TEXT("Quiet pacing survives independently of avatar memory"),
            Pawn.IsControlSelected(Button::PaceQuiet) && !Pawn.IsControlSelected(Button::PaceGradual)
            && (!bHasChoices || !Pawn.IsControlSelected(Button::RememberAvatar))
            && Pawn.IsControlSelected(Button::AvatarVictoria) && MeshPath() == DefaultMesh
            && !Pawn.IsCompanionOn() && !Pawn.Companion->IsPlaced() && !Pawn.IsPlacingCompanion()
            && Pawn.TimerDeadline == Deadline && Pawn.Volume == Volume);
        Press(Button::OpenCompanionPreferences);
        if (IFileManager::Get().FileSize(*Temp) > 0)
        {
            // A file cannot also be a directory. Exercise failed saves without changing filesystem permissions.
            {
                TGuardValue<FString> Blocked(Pawn.CompanionPreferenceFile, Temp / TEXT("Child.bin"));
                Press(Button::PaceNatural);
                Test.TestTrue(TEXT("Failed persistence is explained while the new pace stays active"),
                    Pawn.IsControlSelected(Button::PaceNatural) && !Pawn.GetCompanionPreferenceFeedback().IsEmpty());
                Snapshot(TEXT("CompanionPaceError.png"));
            }
            Pawn.LoadCompanionPreferences();
            Test.TestTrue(TEXT("The last saved pace is still readable and clears the transient message"),
                Pawn.IsControlSelected(Button::PaceQuiet) && Pawn.GetCompanionPreferenceFeedback().IsEmpty());
        }
        Press(Button::PaceNatural);
        Test.TestTrue(TEXT("The natural pace button restores the default"),
            Pawn.IsControlSelected(Button::PaceNatural) && !Pawn.IsControlSelected(Button::PaceQuiet));
        Press(Button::PageCompanion);
        Pawn.CancelPanelPointer();
        Test.TestTrue(TEXT("Remove the isolated preferences"), IFileManager::Get().Delete(*Temp));
        Pawn.LoadCompanionPreferences();
        Test.TestTrue(TEXT("A fresh session has natural pacing and remembers only explicit selections"),
            Pawn.IsControlSelected(Button::PaceNatural) && (!bHasChoices || Pawn.IsControlSelected(Button::RememberAvatar)));
    }

    static void CheckGuestPicker(FAutomationTestBase& Test, APillowStarsPawn& Pawn,
        TFunctionRef<void(const TCHAR*)> Capture)
    {
        using Button = EPillowControl;
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const auto Snapshot = [&](const TCHAR* Name)
        {
            Pawn.CancelPanelPointer();
            Pawn.Panel->RequestRenderUpdate();
            Capture(Name);
        };
        const Button Main = Pawn.GetMainAvatar();
        const FVector Eye = Pawn.View->GetComponentLocation();
        const FVector Seat = Eye + FVector(186.0, -160.0, -68.0);
        Test.TestFalse(TEXT("An invitation requires a summoned companion"), Pawn.IsControlVisible(Button::GuestPicker));
        Pawn.ConfirmedBedsideSeat = Seat;
        Pawn.ConfirmedBedsideFacing = (Eye - Seat).GetSafeNormal2D();
        Pawn.PlaceConfirmedBedsideSeat();
        {
            TGuardValue<TSet<Button>> SingleAvatar(Pawn.AvailableAvatars, TSet<Button>{Main});
            Test.TestTrue(TEXT("A single-avatar build keeps placement but has no invitation controls"),
                !Pawn.IsControlVisible(Button::GuestPicker) && !Pawn.IsControlVisible(Button::DismissGuest)
                && Pawn.IsControlVisible(Button::BedsidePlacement));
        }
        TArray<Button> Choices;
        for (Button Avatar : PillowPanelLayout::Avatars)
        {
            if (Avatar != Main && Pawn.IsControlVisible(Avatar)) { Choices.Add(Avatar); }
        }
        if (!Choices.IsEmpty())
        {
            {
                TGuardValue<bool> HeadsetMode(Pawn.bDeviceXR, true);
                TGuardValue<bool> PhysicalRoom(Pawn.bSimulatorRoom, false);
                Test.TestTrue(TEXT("The headset keeps measurement alongside the invitation"),
                    Pawn.IsControlVisible(Button::MeasureBed) && Pawn.IsControlVisible(Button::GuestPicker));
                for (Button Action : PillowPanelLayout::CompanionActions)
                {
                    if (!Pawn.IsControlVisible(Action)) { continue; }
                    const FVector Direction = (Center(Pawn, Action) - Eye).GetSafeNormal();
                    Test.TestTrue(TEXT("Each packed action has its own ray target"), Pawn.TracePanel(Eye, Direction).Control == Action);
                }
            }
            Press(Button::GuestPicker);
            Test.TestTrue(TEXT("Invitation excludes the main avatar and hides unrelated controls"),
                Pawn.IsChoosingGuest() && !Pawn.IsControlVisible(Main) && Pawn.IsControlVisible(Choices[0])
                && !Pawn.IsControlVisible(Button::Companion) && !Pawn.IsControlVisible(Button::BedsidePlacement)
                && !Pawn.IsControlVisible(Button::DismissGuest) && !Pawn.IsControlVisible(Button::OpenCompanionPreferences));
            Snapshot(TEXT("GuestPicker.png"));
            Press(Button::GuestPicker);
            Test.TestTrue(TEXT("Back leaves the original selection untouched"),
                !Pawn.IsChoosingGuest() && !Pawn.HasGuest() && Pawn.IsControlSelected(Main));
            Press(Button::GuestPicker);
            Press(Button::Settings);
            Press(Button::Settings);
            Test.TestTrue(TEXT("Returning from settings never leaves invitations armed"),
                !Pawn.IsChoosingGuest() && Pawn.IsControlVisible(Main));
            Press(Button::GuestPicker);
            Press(Choices[0]);
            Test.TestTrue(TEXT("The guest joins independently without replacing the remembered main companion"),
                !Pawn.IsChoosingGuest() && Pawn.GetGuestAvatar() == Choices[0] && Pawn.Guest && Pawn.Guest->IsStanding()
                && Pawn.IsControlSelected(Main) && Pawn.CompanionPreferences.Avatar == Main && !Pawn.IsControlVisible(Choices[0])
                && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.01));
            if (Pawn.Guest && Pawn.GuestDialogue)
            {
                Test.TestTrue(TEXT("Guests load only the selected motion rig"),
                    Pawn.Guest->MotionRig && Pawn.Guest->NaturalWalk && Pawn.Guest->PoseClips.IsEmpty()
                    && !Pawn.Guest->CanLieDown() && !Pawn.Guest->PreviewBed && !Pawn.Guest->AwakePose && !Pawn.Guest->RestPose);
                const auto* Props = Pawn.Guest->ActivityProps.Get();
                Test.TestTrue(TEXT("Standing guests retain touch audio without reading or sleep props"),
                    Props && Props->GetAttachChildren().Num() == 1
                    && Props->GetAttachChildren()[0]->GetFName() == FName(TEXT("PillowCompanionFoley")));
                auto* Dialogue = Pawn.GuestDialogue.Get();
                Dialogue->Dismiss();
                Test.TestFalse(TEXT("Dismissed guest dialogue stops ticking"), Dialogue->IsComponentTickEnabled());
                Dialogue->Open(true, EPillowCompanionPose::Seated);
                for (bool bTracking : {true, false, true})
                {
                    Dialogue->Advance(0.016f, Seat + FVector(0, 0, 80), Eye, bTracking);
                    Test.TestTrue(TEXT("Dialogue requests a redraw on opening and on tracking recovery"),
                        Dialogue->IsVisible() == bTracking && Dialogue->IsComponentTickEnabled() == bTracking);
                }
                Dialogue->Dismiss();
            }
            Snapshot(TEXT("GuestPair.png"));
            Press(Button::GuestPicker);
            Test.TestTrue(TEXT("Manage highlights the current guest and allows a separate dismissal"),
                Pawn.IsControlSelected(Choices[0]) && Pawn.IsControlVisible(Button::DismissGuest));
            Snapshot(TEXT("GuestManage.png"));
            if (Choices.Num() > 1)
            {
                Press(Choices[1]);
                Test.TestTrue(TEXT("Replacing the guest keeps the main avatar seated"),
                    Pawn.GetGuestAvatar() == Choices[1] && Pawn.Guest && Pawn.IsControlSelected(Main)
                    && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.01));
                const auto* Visitor = Pawn.Guest.Get();
                Press(Choices[0]);
                Test.TestTrue(TEXT("Switching the main avatar leaves the guest intact"),
                    Pawn.GetMainAvatar() == Choices[0] && Pawn.Guest.Get() == Visitor && Pawn.GetGuestAvatar() == Choices[1]);
                Press(Main);
                Press(Button::GuestPicker);
            }
            Press(Button::DismissGuest);
            Test.TestTrue(TEXT("Dismissing only the guest preserves the seat and restores the picker"),
                !Pawn.HasGuest() && !Pawn.Guest && !Pawn.IsChoosingGuest() && Pawn.IsCompanionOn()
                && Pawn.IsControlSelected(Main) && Pawn.IsControlVisible(Choices[0]) && Pawn.IsControlVisible(Button::GuestPicker)
                && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.01));
            Press(Button::GuestPicker);
            Press(Choices[0]);
            Test.TestTrue(TEXT("A dismissed guest can be invited again"), Pawn.HasGuest());
            Press(Button::Companion);
            Test.TestTrue(TEXT("Dismiss all releases both companions and the guest dialogue"),
                !Pawn.HasGuest() && !Pawn.Guest && !Pawn.GuestDialogue && !Pawn.IsCompanionOn() && !Pawn.IsControlVisible(Button::GuestPicker));
        }
        Pawn.CancelPanelPointer();
        Pawn.ConfirmedBedsideSeat.Reset();
        Pawn.ClearCompanion();
    }

    static bool IsLoadingRecording(const APillowStarsPawn& Pawn)
    {
        return Pawn.PendingRecordingLoad.IsValid();
    }

    static bool HasUnfilteredRoom(APillowStarsPawn& Pawn, float ExpectedTransmission)
    {
        UPillowStarsPassthrough* Layer = NewObject<UPillowStarsPassthrough>(&Pawn);
        Layer->SetRoomTransmission(Pawn.GetSliderValue(EPillowControl::BrightnessSlider));
        const auto* Style = Cast<UPassthroughFullScreenLayerPICO>(Layer->Shape);
        return Style && !Style->bEnableColorMap && !Style->bEnableEdgeColor
            && Style->ColorMapType == EColorMapTypePICO::ColorMapType_None
            && FMath::IsNearlyEqual(Style->TextureOpacityFactor, ExpectedTransmission);
    }

    static bool HasPlacedCompanion(const APillowStarsPawn& Pawn)
    {
        return Pawn.Companion->IsPlaced();
    }

    static bool HasAuthoredCompanion(const APillowStarsPawn& Pawn)
    {
        return Pawn.Companion->UsesAuthoredModel();
    }

    static bool IsCompanionResting(const APillowStarsPawn& Pawn)
    {
        return Pawn.Companion->IsResting();
    }

    static const UStaticMeshComponent* FindAuthoredCompanionPose(const APillowStarsPawn& Pawn, bool bResting)
    {
        const FName MeshName(bResting ? TEXT("SeatedClosed") : TEXT("SeatedOpen"));
        TArray<USceneComponent*> Children;
        Pawn.Companion->GetChildrenComponents(true, Children);
        for (const USceneComponent* Child : Children)
        {
            const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
            if (Part && Part->GetStaticMesh() && Part->GetStaticMesh()->GetFName() == MeshName)
            {
                return Part;
            }
        }
        return nullptr;
    }

    static bool IsOnlyCompanionPoseVisible(const APillowStarsPawn& Pawn, bool bResting)
    {
        const UStaticMeshComponent* VisiblePose = FindAuthoredCompanionPose(Pawn, bResting);
        const UStaticMeshComponent* HiddenPose = FindAuthoredCompanionPose(Pawn, !bResting);
        if (const auto* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>())
        {
            const float Blink = Rig->GetMorphTarget(TEXT("Blink"));
            return Rig->IsVisible() && !VisiblePose && !HiddenPose
                && FMath::IsNearlyEqual(Blink, bResting ? 1.0f : 0.0f, 0.05f);
        }
        return VisiblePose && VisiblePose->IsVisible() && HiddenPose && !HiddenPose->IsVisible();
    }

    static float CompanionOpacity(const APillowStarsPawn& Pawn)
    {
        const UMeshComponent* Mesh = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        if (!Mesh)
        {
            Mesh = FindAuthoredCompanionPose(Pawn, IsCompanionResting(Pawn));
        }
        UMaterialInstanceDynamic* Material = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
        return Material ? Material->K2_GetScalarParameterValue(TEXT("CompanionFade")) : -1.0f;
    }

    static void HideCompanionInCapture(const APillowStarsPawn& Pawn, USceneCaptureComponent2D& Capture)
    {
        TArray<USceneComponent*> Children;
        Pawn.Companion->GetChildrenComponents(true, Children);
        for (USceneComponent* Child : Children)
        {
            if (UMeshComponent* Mesh = Cast<UMeshComponent>(Child); Mesh && Mesh->GetAttachParent() != Pawn.Companion)
            {
                Capture.HideComponent(Mesh);
            }
        }
    }

    static FRotator AimAtCompanion(const APillowStarsPawn& Pawn, const FVector& Eye)
    {
        const FBox& Bounds = Pawn.Companion->GetSeatedBounds();
        const FVector Center = Bounds.IsValid ? Bounds.GetCenter() : FVector(0.0, 0.0, 24.0);
        return (Pawn.Companion->GetComponentTransform().TransformPosition(Center) - Eye).Rotation();
    }

    static void FitSyntheticBedToCompanion(APillowStarsPawn& Pawn)
    {
        const FBox& Bounds = Pawn.Companion->GetSeatedBounds();
        if (!Bounds.IsValid)
        {
            return;
        }

        const double CompanionFront = Bounds.Max.X;
        for (USceneComponent* Child : Pawn.Companion->GetAttachChildren())
        {
            if (UStaticMeshComponent* PreviewBed = Cast<UStaticMeshComponent>(Child))
            {
                FVector Offset = PreviewBed->GetRelativeLocation();
                const double BedHalfDepth = PreviewBed->GetStaticMesh()->GetBoundingBox().GetExtent().X
                    * PreviewBed->GetRelativeScale3D().X;
                Offset.X = CompanionFront + 8.0 - BedHalfDepth;
                PreviewBed->SetRelativeLocation(Offset);
                return;
            }
        }
    }

    static void CheckLocalAvatars(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        if (!FParse::Param(FCommandLine::Get(), TEXT("PillowRequireLocalAvatars")))
        {
            return;
        }
        const FVector Eye = Pawn.View->GetComponentLocation();
        const FVector Seat = Eye + FVector(186.0, -160.0, -68.0);
        Pawn.ConfirmedBedsideSeat = Seat;
        Pawn.ConfirmedBedsideFacing = (Eye - Seat).GetSafeNormal2D();
        Pawn.PlaceConfirmedBedsideSeat();
        UPillowStarsCompanionRig* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        if (!Test.TestNotNull(TEXT("The existing avatar rig is ready for switching"), Rig))
        {
            Pawn.ConfirmedBedsideSeat.Reset();
            Pawn.ClearCompanion();
            return;
        }
        const struct
        {
            EPillowControl Control;
            const TCHAR* RigPath;
        } Avatars[] = {
            {EPillowControl::AvatarEku, TEXT("/LocalAvatars/Eku/")},
            {EPillowControl::AvatarLime, TEXT("/LocalAvatars/Lime/")},
            {EPillowControl::AvatarChiffon, TEXT("/LocalAvatars/Chiffon/")},
            {EPillowControl::AvatarChocolat, TEXT("/LocalAvatars/Chocolat/")},
            {EPillowControl::AvatarVictoria, TEXT("/Companion/Motion/")},
        };
        const FName UpperArm(TEXT("J_Bip_R_UpperArm"));
        const FName ElbowBone(TEXT("J_Bip_R_LowerArm"));
        const FName WristBone(TEXT("J_Bip_R_Hand"));
        const FName FingersBone(TEXT("J_Bip_R_Middle1"));
        const auto Joint = [Rig](FName Bone) { return Rig->GetSocketTransform(Bone, RTS_Component).GetLocation(); };
        for (const auto& Avatar : Avatars)
        {
            if (Test.TestTrue(FString::Printf(TEXT("Avatar option is visible: %s"), Avatar.RigPath),
                Pawn.IsControlVisible(Avatar.Control)))
            {
                Click(Pawn, Eye, Avatar.Control);
                Pawn.Companion->Advance(0.05f, Eye);
                Rig->RefreshBoneTransforms();
                const USkeletalMesh* Mesh = Rig->GetSkeletalMeshAsset();
                FVector Head;
                Test.TestTrue(FString::Printf(TEXT("Switch at the same bed anchor: %s"), Avatar.RigPath),
                    Pawn.IsControlSelected(Avatar.Control) && Mesh && Mesh->GetPathName().Contains(Avatar.RigPath)
                    && Mesh->FindMorphTarget(TEXT("Blink")) && Pawn.Companion->GetActionAnchor(Head)
                    && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.01));

                Pawn.Companion->RequestGesture(EPillowCompanionGesture::Greet);
                bool bCheckedWave = false;
                bool bHeldOutsideShoulder = true;
                double MinimumSwing = TNumericLimits<double>::Max();
                double MaximumSwing = -TNumericLimits<double>::Max();
                double LargestWristStep = 0.0;
                FVector PreviousWrist = Joint(WristBone);
                for (int32 Frame = 0; Frame < 46; ++Frame)
                {
                    Pawn.Companion->Advance(0.05f, Eye);
                    Rig->RefreshBoneTransforms();
                    const FVector Wrist = Joint(WristBone);
                    LargestWristStep = FMath::Max(LargestWristStep, FVector::Distance(PreviousWrist, Wrist));
                    PreviousWrist = Wrist;
                    if (Rig->GestureWave >= 0.99)
                    {
                        const FVector Shoulder = Joint(UpperArm);
                        const FVector Elbow = Joint(ElbowBone);
                        const double UpperLength = FVector::Distance(Elbow, Shoulder);
                        const FVector Fingers = (Joint(FingersBone) - Wrist).GetSafeNormal();
                        const FVector Forearm = (Wrist - Elbow).GetSafeNormal();
                        bCheckedWave = true;
                        bHeldOutsideShoulder &= Wrist.Y - Shoulder.Y > 0.6 * UpperLength
                            && FMath::Abs(Wrist.Z - Shoulder.Z) < 0.32 * UpperLength
                            && Shoulder.Z - Elbow.Z > 0.8 * UpperLength && (Fingers | Forearm) > 0.94;
                        MinimumSwing = FMath::Min(MinimumSwing, Fingers.Y);
                        MaximumSwing = FMath::Max(MaximumSwing, Fingers.Y);
                    }
                }
                Test.TestTrue(FString::Printf(TEXT("Greeting stays outside the shoulder and waves at the wrist: %s (swing %.2f, step %.2f cm)"),
                    Avatar.RigPath, MaximumSwing - MinimumSwing, LargestWristStep),
                    bCheckedWave && bHeldOutsideShoulder && MaximumSwing - MinimumSwing > 0.22
                    && LargestWristStep < 10.0 && Rig->GestureWave < 0.01
                    && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.01));
            }
        }
        Pawn.ConfirmedBedsideSeat.Reset();
        Pawn.ClearCompanion();
        Pawn.StartTrack(Pawn.Purr, false);
    }

    static void CheckBedsidePlacement(FAutomationTestBase& Test, APillowStarsPawn& Pawn,
        TFunctionRef<void()> CaptureSummon, TFunctionRef<void()> CaptureMeasurement)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        {
            TGuardValue<bool> HeadsetMode(Pawn.bDeviceXR, true);
            Pawn.PendingSummon = APillowStarsPawn::ESummonRequest::Doorway;
            Click(Pawn, Eye, EPillowControl::PageAudio);
            Pawn.UpdateSceneScan();
            Test.TestTrue(TEXT("Leaving the companion page cancels pending room placement"),
                !Pawn.IsWaitingForRoom() && !Pawn.IsPlacingCompanion() && !Pawn.IsCompanionOn());
            Click(Pawn, Eye, EPillowControl::PageCompanion);
            Pawn.PendingSummon = APillowStarsPawn::ESummonRequest::Doorway;
            Click(Pawn, Eye, EPillowControl::BedsidePlacement);
            Pawn.UpdateSceneScan();
            Test.TestTrue(TEXT("Manual placement supersedes the outstanding automatic request"),
                !Pawn.IsWaitingForRoom() && Pawn.IsPlacingCompanion() && !Pawn.IsCompanionOn());
            Click(Pawn, Eye, EPillowControl::BedsidePlacement);
            Click(Pawn, Eye, EPillowControl::Companion);
            Point(Pawn, Eye, Eye - Pawn.View->GetForwardVector() * 160.0);
            CaptureSummon();
            Pawn.SummonCompanion();
        }
        const FText InitialHint = Pawn.GetCompanionPlacementHint();
        Test.TestTrue(TEXT("Summoning without a known XR bed highlights the manual placement and explains the next step"),
            Pawn.IsPlacingCompanion() && !Pawn.IsCompanionOn() && !InitialHint.IsEmpty()
            && !Pawn.IsControlVisible(EPillowControl::Companion)
            && !Pawn.IsControlVisible(EPillowControl::OpenCompanionPreferences)
            && Pawn.IsControlVisible(EPillowControl::BedsidePlacement));
        if (!Pawn.IsPlacingCompanion())
        {
            return;
        }

        const double StartingHeight = Pawn.BedsidePlaneZ.GetValue();
        Click(Pawn, Eye, EPillowControl::BedsideHigher);
        Test.TestEqual(TEXT("Raise adjusts the candidate plane"), Pawn.BedsidePlaneZ.Get(0.0), StartingHeight + 5.0);
        Click(Pawn, Eye, EPillowControl::BedsidePlacement);
        Test.TestFalse(TEXT("Cancel leaves the current companion placement alone"), Pawn.IsPlacingCompanion() || Pawn.IsCompanionOn());

        Click(Pawn, Eye, EPillowControl::BedsidePlacement);
        Click(Pawn, Eye, EPillowControl::PageAudio);
        Test.TestTrue(TEXT("Leaving the companion page cancels the pending bedside placement"),
            Pawn.GetPanelPage() == EPillowPanelPage::Audio && !Pawn.IsPlacingCompanion());

        Click(Pawn, Eye, EPillowControl::BedsidePlacement);
        FVector Edge = Eye + FVector(170.0, 185.0, 0.0);
        Edge.Z = Pawn.BedsidePlaneZ.Get(StartingHeight);
        const FVector Outward = (Eye - Edge).GetSafeNormal2D();
        const FVector Seat = Edge - Outward * PillowStarsBedsidePlacement::SeatInset;
        Point(Pawn, Eye, Edge);
        const FText ReadyHint = Pawn.GetCompanionPlacementHint();
        Test.TestTrue(TEXT("A placeable target changes the hint to confirmation"),
            !ReadyHint.IsEmpty() && !ReadyHint.EqualTo(InitialHint));
        Point(Pawn, Eye, Edge, true);
        Test.TestFalse(TEXT("A valid room selection completes placement"), Pawn.IsPlacingCompanion());
        Test.TestTrue(TEXT("Placing the companion clears the selection hint"), Pawn.GetCompanionPlacementHint().IsEmpty());
        Test.TestTrue(TEXT("The companion is placed at the selected world location"),
            Pawn.Companion->IsPlaced() && Pawn.Companion->GetComponentLocation().Equals(Seat, 0.1)
            && Pawn.Companion->GetForwardVector().Equals(Outward, 0.001));
        Pawn.Recenter();
        Test.TestTrue(TEXT("Repositioning panel does not move the companion"), Pawn.Companion->GetComponentLocation().Equals(Seat, 0.1));
        Pawn.RequestBedsideReferenceRefresh();
        Test.TestTrue(TEXT("An announced XR reference refresh keeps the visible companion and confirmed seat"),
            Pawn.IsCompanionOn() && Pawn.Companion->IsPlaced() && Pawn.ConfirmedBedsideSeat
            && Pawn.ConfirmedBedsideSeat->Equals(Seat, 0.1));
        const FTransform Rebase(FRotator(0.0, 30.0, 0.0), FVector(100.0, -30.0, 20.0));
        Pawn.RebaseBedsidePlacement(Rebase);
        const FVector RebasedSeat = Rebase.TransformPosition(Seat);
        Test.TestTrue(TEXT("A resolved XR room shift moves the active pose and confirmed seat together"),
            Pawn.IsCompanionOn() && Pawn.Companion->GetComponentLocation().Equals(RebasedSeat, 0.1)
            && Pawn.ConfirmedBedsideSeat && Pawn.ConfirmedBedsideSeat->Equals(RebasedSeat, 0.1));

        FPillowStarsBedOccluder Mattress;
        Mattress.Center = Eye + FVector(200.0, 200.0, -80.0);
        Mattress.HalfExtents = FVector(90.0, 68.0, 12.0);
        const FVector MattressEdge = Mattress.Center + FVector(25.0, -68.0, 12.0);
        const FVector SnappedSeat = MattressEdge + FVector(0.0, 10.0, 0.0);
        Pawn.PlaceCompanion(SnappedSeat, -FVector::RightVector, &Mattress, &Mattress);
        Pawn.ToggleCompanion();
        Pawn.View->SetWorldLocation(Eye + FVector(25.0, -65.0, -40.0));
        Pawn.ToggleCompanion();
        Test.TestTrue(TEXT("An automatically placed companion returns to the same bed anchor after the user moves"),
            Pawn.IsCompanionOn() && Pawn.Companion->GetComponentLocation().Equals(SnappedSeat, 0.1)
            && Pawn.Companion->GetForwardVector().Equals(-FVector::RightVector, 0.001));
        Pawn.View->SetWorldLocation(Eye);
        Pawn.ToggleBedsidePlacement();
        Point(Pawn, Eye, MattressEdge - FVector(0.0, 40.0, 0.0), true);
        Test.TestTrue(TEXT("A ray outside a known mattress cannot replace its seat"), Pawn.IsPlacingCompanion()
            && Pawn.Companion->GetComponentLocation().Equals(SnappedSeat, 0.1));
        Point(Pawn, Eye, MattressEdge, true);
        Test.TestTrue(TEXT("A valid edge pick keeps the known mattress and surface height"), !Pawn.IsPlacingCompanion()
            && Pawn.CurrentMattress.Center.Equals(Mattress.Center)
            && Pawn.Companion->GetComponentLocation().Equals(SnappedSeat, 0.1));

        Pawn.ToggleCompanion();
        Pawn.ToggleCompanion();
        Test.TestTrue(TEXT("Toggling the companion preserves the mattress attached to the manual seat"),
            Pawn.IsCompanionOn() && Pawn.CurrentMattress.IsValid() && Pawn.CurrentMattress.Center.Equals(Mattress.Center));

        const FVector OriginalView = Pawn.View->GetComponentLocation();
        Pawn.View->SetWorldLocation(Mattress.Center + FVector(0.0, 0.0, 20.0));
        Pawn.CurrentLyingPose.Emplace(FRotator::ZeroRotator, Mattress.Center + FVector(140.0, 0.0, 90.0));
        Pawn.RequestCompanionPose(EPillowCompanionPose::Side);
        Test.TestTrue(TEXT("Near the bed, an out-of-bounds cache is refitted on the mattress rather than entering ray placement"),
            !Pawn.IsPlacingCompanion() && Pawn.IsCompanionLying() && Pawn.CurrentLyingPose.IsSet()
            && PillowStarsBedPosePlacement::ContainsLyingPose(Mattress, Pawn.Companion->GetLyingBounds(),
                Pawn.CurrentLyingPose.GetValue(), Pawn.GetWorldSettings()->WorldToMeters));
        Pawn.View->SetWorldLocation(OriginalView);
        Pawn.ConfirmedBedsideSeat.Reset();
        Pawn.ToggleCompanion();

        TGuardValue<bool> HeadsetMode(Pawn.bDeviceXR, true);
        Click(Pawn, Eye, EPillowControl::MeasureBed);
        if (!Test.TestTrue(TEXT("The physical companion panel starts mattress measurement"),
            Pawn.IsMeasuringBed() && Pawn.IsControlVisible(EPillowControl::BedsideHigher)
            && !Pawn.IsControlVisible(EPillowControl::BedsidePlacement)))
        {
            Pawn.CancelBedsidePlacement();
            return;
        }
        Point(Pawn, Eye, Eye - Pawn.View->GetForwardVector() * 160.0);
        CaptureMeasurement();
        FVector Foot = Eye + FVector(65.0, 135.0, 0.0);
        Foot.Z = Pawn.BedsidePlaneZ.GetValue();
        const FVector Head = Foot + FVector(186.0, 0.0, 0.0);
        const FVector AcrossHead = Head + FVector(0.0, 104.0, 0.0);
        Point(Pawn, Eye, Foot, true);
        Point(Pawn, Eye, Foot + FVector(10.0, 0.0, 0.0), true);
        Test.TestTrue(TEXT("After the first point the height is fixed and short edges are rejected"),
            Pawn.BedMeasurementCorners.Num() == 1 && !Pawn.IsControlVisible(EPillowControl::BedsideHigher));
        Point(Pawn, Eye, Head, true);
        Click(Pawn, Eye, EPillowControl::UndoCorner);
        Test.TestTrue(TEXT("Undo keeps the foot corner and permits resampling the head corner"),
            Pawn.BedMeasurementCorners.Num() == 1 && Pawn.BedMeasurementCorners[0].Equals(Foot, 0.01));
        Point(Pawn, Eye, Head, true);
        Point(Pawn, Eye, AcrossHead, true);
        Test.TestTrue(TEXT("Three valid rays preserve the measured top, footprint, and feet direction"),
            !Pawn.IsPlacingCompanion() && Pawn.bBedSurfaceMeasured && Pawn.ConfirmedBedsideSeat.IsSet()
            && Pawn.CurrentMattress.HalfExtents.Equals(FVector(93.0, 52.0, 7.0), 0.01)
            && FMath::IsNearlyEqual(Pawn.CurrentMattress.Center.Z + Pawn.CurrentMattress.HalfExtents.Z, Foot.Z)
            && Pawn.PreferredFootDirection.Equals(-FVector::ForwardVector, 0.01));
        Pawn.ConfirmedBedsideSeat.Reset();
        Pawn.ClearCompanion();
    }

    static void PlaceCompanionPreview(APillowStarsPawn& Pawn, const FVector& Eye, const FVector& Seat, bool bShowBed)
    {
        Pawn.Companion->Place(Seat, Eye - Seat, bShowBed);
        Pawn.Companion->Advance(0.0f, Eye);
    }

    static void CheckTriggerRearm(FAutomationTestBase& Test)
    {
        APillowStarsPawn::FHandInput Hand;
        auto& Valid = Hand.BeginSample(EControllerHand::Left);
        Valid.bValid = true;
        Valid.TrackingStatus = ETrackingStatus::Tracked;
        Valid.HandKeyLocations.AddZeroed(EHandKeypointCount);
        Valid.HandKeyRotations.AddDefaulted(EHandKeypointCount);
        Valid.HandKeyRadii.AddZeroed(EHandKeypointCount);
        const auto* PreviousStorage = Valid.HandKeyLocations.GetData();
        const auto& Empty = Hand.BeginSample(EControllerHand::Left);
        Test.TestTrue(TEXT("A missing hand sample preserves storage but never prior joint data"),
            !Empty.bValid && Empty.TrackingStatus == ETrackingStatus::NotTracked && Empty.HandKeyLocations.IsEmpty()
            && Empty.HandKeyRotations.IsEmpty() && Empty.HandKeyRadii.IsEmpty()
            && Empty.HandKeyLocations.GetData() == PreviousStorage);
        APillowStarsPawn::FAnalogPanelButton Button;
        Test.TestFalse(TEXT("A controller tracking in with its trigger held does not press"), Button.Update(1.0f, true, 10.0));
        Button.Update(0.0f, true, 10.01);
        Test.TestTrue(TEXT("A released and armed trigger can press"), Button.Update(0.4f, true, 10.02));
        Button.Update(0.0f, true, 10.03);
        Test.TestTrue(TEXT("A one-frame analog dropout preserves the hold"), Button.bDown);
        Button.Update(0.0f, false, 10.04);
        Test.TestFalse(TEXT("Tracking loss clears the held state"), Button.bDown);
        Test.TestFalse(TEXT("The trigger must release again after tracking returns"), Button.Update(1.0f, true, 10.05));

        Button.Update(0.0f, true, 10.06);
        Test.TestTrue(TEXT("The rearmed trigger can start another hold"), Button.Update(0.4f, true, 10.07));
        Button.Update(0.0f, true, 10.16);
        Test.TestTrue(TEXT("A first missing trigger sample keeps the hold across a slow frame"), Button.bDown);
        Test.TestFalse(TEXT("Resumed trigger input continues the original hold"), Button.Update(0.4f, true, 10.17));
        Button.Update(0.0f, true, 10.28);
        Button.Update(0.0f, true, 10.35);
        Test.TestFalse(TEXT("A sustained release ends the hold"), Button.bDown);
    }

    static void HoldPanelShortcut(APillowStarsPawn& Pawn)
    {
        Pawn.BeginPanelShortcut();
        Pawn.PanelShortcutDeadline = FPlatformTime::Seconds() - 1.0;
        Pawn.ReleasePanelShortcut();
    }

    static void TapPanelShortcut(APillowStarsPawn& Pawn)
    {
        Pawn.BeginPanelShortcut();
        Pawn.ReleasePanelShortcut();
    }

    static void CompleteGoodnightFade(APillowStarsPawn& Pawn)
    {
        Pawn.FadeDeadline = FPlatformTime::Seconds() - 1.0;
        Pawn.Tick(0.0f);
    }

    static void AdvanceHalfwayThroughGoodnightFade(APillowStarsPawn& Pawn)
    {
        const double Now = FPlatformTime::Seconds();
        Pawn.FadeDeadline = Now + (Pawn.FadeDeadline - Now) * 0.5;
        Pawn.Tick(0.30f);
    }

    static bool IsGoodnightHintVisible(const APillowStarsPawn& Pawn)
    {
        return Pawn.Goodnight->IsVisible();
    }

    static void StartNightPrograms(FAutomationTestBase& Test, APillowStarsPawn& Pawn)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        Pawn.BreathGuide->SetTickWhenOffscreen(true);
        if (!Pawn.Panel->IsVisible())
        {
            Pawn.TogglePanel();
        }
        Pawn.SetSleepTimer(30);
        const double OriginalDeadline = Pawn.TimerDeadline;
        Click(Pawn, Eye, EPillowControl::StarBreath);
        Test.TestTrue(TEXT("The previous timer deadline is retained for cancel"), Pawn.Bedtime.PreviousDeadline == OriginalDeadline);
        Test.TestTrue(TEXT("Star breathing starts the stream, a ten minute timer and closes the window"),
            Pawn.IsBreathing() && Pawn.IsStarMode() && Pawn.TimerMinutes == 10 && !Pawn.Panel->IsVisible()
            && Pawn.SelectedRecording == EPillowControl::Brook && !Pawn.bRain);
    }

    static void CheckNightPrograms(FAutomationTestBase& Test, APillowStarsPawn& Pawn,
        TFunctionRef<void(const TCHAR*, bool)> Capture)
    {
        if (!Pawn.GetNightProgram())
        {
            return;
        }
        Test.TestTrue(TEXT("Star breathing loads the stream from disk"), !Pawn.bRecordingFailed
            && !Pawn.PendingRecordingLoad && Pawn.PlayingRecordingIndex != INDEX_NONE);
        const FVector Eye = Pawn.View->GetComponentLocation();
        const double OriginalDeadline = Pawn.Bedtime.PreviousDeadline;
        const double Start = Pawn.Bedtime.Start;
        Pawn.AdvanceBedtime(Start + 2.0, true);
        Test.TestTrue(TEXT("Guide is visible in the room"), Pawn.BreathGuide->IsVisible());
        Pawn.BreathGuide->TickComponent(0.0f, LEVELTICK_All, &Pawn.BreathGuide->PrimaryComponentTick);
        Test.TestFalse(TEXT("A rendered breath frame does not keep ticking"), Pawn.BreathGuide->IsComponentTickEnabled());
        Capture(TEXT("BreathIn.png"), false);
        Pawn.AdvanceBedtime(Start + 4.1, true);
        Test.TestTrue(TEXT("The next breath sample wakes its widget"), Pawn.BreathGuide->IsComponentTickEnabled());
        Pawn.BreathGuide->TickComponent(0.0f, LEVELTICK_All, &Pawn.BreathGuide->PrimaryComponentTick);
        Capture(TEXT("BreathOut.png"), false);
        Pawn.AdvanceBedtime(Start + 5.0, false);
        Test.TestFalse(TEXT("Tracking loss hides the guide"), Pawn.BreathGuide->IsVisible());
        Pawn.AdvanceBedtime(Start + 5.2, true);
        Test.TestTrue(TEXT("The guide returns on the original timeline"), Pawn.BreathGuide->IsVisible());
        Pawn.TogglePanel();
        Pawn.AdvanceBedtime(Start + 12.0, true);
        Test.TestTrue(TEXT("The mini panel pauses the breathing cue without ending the exercise"),
            !Pawn.BreathGuide->IsVisible() && Pawn.IsBreathing() && !Pawn.IsControlVisible(EPillowControl::SkipBreath));
        Capture(TEXT("MiniBreathing.png"), true);
        Test.TestFalse(TEXT("The mini panel never shows a countdown"), HasVisibleClock(*Pawn.Panel->GetSlateWidget()));
        ExpandPlaybackPanel(Test, Pawn);
        Test.TestTrue(TEXT("Opening controls suppresses the lamp and offers skip"),
            !Pawn.BreathGuide->IsVisible() && Pawn.IsControlVisible(EPillowControl::SkipBreath)
            && !Pawn.IsControlVisible(EPillowControl::BedtimeSky));
        Capture(TEXT("TonightGuiding.png"), true);
        Test.TestTrue(TEXT("The full player shows the countdown by default"), HasVisibleClock(*Pawn.Panel->GetSlateWidget()));
        const double GuideDeadline = Pawn.TimerDeadline;
        const auto PreviousLevels = Pawn.Bedtime.PreviousMix.Levels;
        Pawn.SetMixerLevel(EPillowControl::NatureLevel, 0.23f);
        Pawn.SetMixerLevel(EPillowControl::CompanionLevel, 0.0f);
        Click(Pawn, Eye, EPillowControl::SkipBreath);
        Test.TestTrue(TEXT("Skipping keeps the mix and original deadline"),
            !Pawn.IsBreathing() && !Pawn.Panel->IsVisible() && Pawn.TimerDeadline == GuideDeadline);
        Pawn.TogglePanel();
        ExpandPlaybackPanel(Test, Pawn);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Test.TestTrue(TEXT("Exit restores the old deadline without prolonging the previous timer"),
            !Pawn.GetNightProgram() && Pawn.TimerDeadline == OriginalDeadline && Pawn.TimerMinutes == 30
            && PreviousLevels.Nature == Pawn.Levels.Nature && PreviousLevels.Companion == Pawn.Levels.Companion);
        Pawn.SetSleepTimer(0);
        Click(Pawn, Eye, EPillowControl::ForestRain);
        Test.TestTrue(TEXT("Forest rain pairs rain and wind for fifteen minutes"),
            Pawn.Scene == EPillowScene::Rain && Pawn.bRain && Pawn.SelectedRecording == EPillowControl::ForestWind
            && Pawn.TimerMinutes == 15 && !Pawn.IsBreathing());
        Pawn.TogglePanel();
        ExpandPlaybackPanel(Test, Pawn);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("Hiding the weather keeps both sound layers"), Pawn.IsSkyOff() && Pawn.bRain
            && Pawn.SelectedRecording == EPillowControl::ForestWind);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("Restoring the weather restores the rain"), Pawn.Scene == EPillowScene::Rain);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Click(Pawn, Eye, EPillowControl::MoonTide);
        Test.TestTrue(TEXT("Moon tide sets a twenty minute ocean program"),
            Pawn.TimerMinutes == 20 && Pawn.Scene == EPillowScene::Moon && !Pawn.bRain
            && Pawn.SelectedRecording == EPillowControl::Ocean && !Pawn.IsBreathing());
        Pawn.TogglePanel();
        ExpandPlaybackPanel(Test, Pawn);
    }

    static void CheckCustomTimer(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using Button = EPillowControl;
        using namespace PillowPanelLayout;
        const FVector Eye = Pawn.View->GetComponentLocation();
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const auto Slide = [&](const FPillowControlBounds& Slider, double Fraction)
        {
            const FVector Target = OnPanel(Pawn, FVector2D(Slider.X + TrackInset + Fraction * (Slider.Width - 2 * TrackInset),
                Slider.Y + SliderTrackY));
            Point(Pawn, Eye, Center(Pawn, Slider.Control), true);
            Point(Pawn, Eye, Target);
            Point(Pawn, Eye, Target, false, true);
        };
        const double Deadline = Pawn.TimerDeadline;
        const float Room = Pawn.Brightness;
        const float Volume = Pawn.Volume;
        Press(Button::Timer);
        Press(Button::TimerCustom);
        Slide(DurationSlider, 0.0);
        Test.TestTrue(TEXT("A one-minute timer has only a fitted fade"),
            !Pawn.IsControlVisible(Button::MinuteLess) && !Pawn.IsControlVisible(Button::TimerFade)
            && Pawn.TimerDraft && Pawn.TimerDraft->Minutes == 1);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TimerShort.png"));
        Slide(DurationSlider, 1.0);
        Slide(FadeSlider, 1.0);
        Test.TestTrue(TEXT("Both maxima are reachable without touching the running timer"),
            Pawn.TimerDraft && Pawn.TimerDraft->Minutes == 120 && Pawn.TimerDraft->FadeMinutes == 10
            && !Pawn.IsControlVisible(Button::MinuteMore) && Pawn.TimerDeadline == Deadline);
        Press(Button::Settings);
        Press(Button::Settings);
        Test.TestTrue(TEXT("Returning from settings preserves an uncommitted draft"),
            Pawn.TimerDraft && Pawn.TimerDraft->Minutes == 120 && Pawn.GetPanelPage() == EPillowPanelPage::CustomTimer);
        Press(Button::Timer);
        Test.TestTrue(TEXT("Cancel returns to presets without committing"),
            !Pawn.TimerDraft && Pawn.GetPanelPage() == EPillowPanelPage::Timer && Pawn.TimerDeadline == Deadline);
        Press(Button::TimerCustom);
        Test.TestTrue(TEXT("Reopening starts from the live timer"),
            Pawn.TimerDraft && Pawn.TimerDraft->Minutes == 15 && !Pawn.TimerDraft->FadeMinutes);
        Slide(DurationSlider, 47.0 / 119.0);
        Press(Button::MinuteLess);
        Press(Button::MinuteMore);
        Slide(FadeSlider, 4.0 / 9.0);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TimerCustom.png"));
        const double Now = FPlatformTime::Seconds();
        Press(Button::TimerApply);
        Test.TestTrue(TEXT("Confirm starts the chosen interval with the correct fade and original tab"),
            !Pawn.TimerDraft && Pawn.TimerMinutes == 48 && Pawn.WindDown.FadeSeconds == 300.0
            && Pawn.TimerDeadline >= Now + 48 * 60 && Pawn.GetPanelPage() == EPillowPanelPage::Scene
            && Pawn.IsControlSelected(Button::TimerCustom) && Pawn.Brightness == Room && Pawn.Volume == Volume);
        Pawn.AdvanceBedtime(Pawn.TimerDeadline - 211.0, true);
        Test.TestTrue(TEXT("Custom light fade begins before audio"), Pawn.NightLightGain < 1.0f && Pawn.NightGain == 1.0f);
        Press(Button::Timer);
        Press(Button::TimerCustom);
        Slide(DurationSlider, 1.0);
        Slide(FadeSlider, 1.0);
        Press(Button::TimerApply);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TimerLong.png"));
        Test.TestTrue(TEXT("A two-hour timer on the scene page keeps the longest custom fade"),
            Pawn.TimerMinutes == 120 && Pawn.WindDown.FadeMinutes == 10 && Pawn.GetPanelPage() == EPillowPanelPage::Scene);
        Press(Button::Timer);
        Press(Button::TimerCustom);
        Press(Button::PageScene);
        Test.TestTrue(TEXT("Tab switch discards editor and preserves the custom timer"),
            !Pawn.TimerDraft && Pawn.TimerMinutes == 120 && Pawn.WindDown.FadeMinutes == 10);
    }

    static void CheckWindDown(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void()> Capture)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        const float Volume = Pawn.Volume;
        const float Room = Pawn.Brightness;
        Test.TestTrue(TEXT("The active ocean loop is ready for the final taper"), !Pawn.bRecordingFailed
            && !Pawn.PendingRecordingLoad && Pawn.SelectedRecording == EPillowControl::Ocean
            && Pawn.PlayingRecordingIndex != INDEX_NONE);
        const double Now = FPlatformTime::Seconds();
        Pawn.TimerDeadline = Now + 22.5;
        Pawn.AdvanceBedtime(Pawn.TimerDeadline - 60.0, true);
        Test.TestTrue(TEXT("Moonlight softens before the ocean changes volume"),
            Pawn.NightLightGain < 1.0f && Pawn.NightLightGain > 0.0f && Pawn.NightGain == 1.0f);
        Pawn.AdvanceBedtime(Now, true);
        Test.TestTrue(TEXT("Last 45 seconds reduce playback, preserving volume and passthrough settings"),
            FMath::IsNearlyEqual(Pawn.NightGain, 0.70f, 0.01f) && Volume == Pawn.Volume && Room == Pawn.Brightness);
        Pawn.Panel->RequestRenderUpdate();
        Capture();
        Pawn.AdvanceBedtime(Pawn.TimerDeadline - 15.0, true);
        Test.TestTrue(TEXT("The moon is out while the ocean is still audible"),
            Pawn.NightLightGain == 0.0f && Pawn.NightGain > 0.0f && Room == Pawn.Brightness);
        Click(Pawn, Eye, EPillowControl::TimerOff);
        Test.TestTrue(TEXT("Removing the deadline cancels attenuation, not the mix"),
            Pawn.NightGain == 1.0f && Pawn.NightLightGain == 1.0f && Pawn.GetNightProgram() && !Pawn.TimerMinutes);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Click(Pawn, Eye, EPillowControl::StarBreath);
        Pawn.AdvanceBedtime(Pawn.Bedtime.Start + 60.0, true);
        Test.TestTrue(TEXT("The guide ends on its own without ending the program"),
            Pawn.GetNightProgram() && !Pawn.IsBreathing() && !Pawn.BreathGuide->IsVisible());
        TapPanelShortcut(Pawn);
        ExpandPlaybackPanel(Test, Pawn);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Click(Pawn, Eye, EPillowControl::StarBreath);
        const double Deadline = Pawn.TimerDeadline;
        Pawn.AdvanceBedtime(Pawn.Bedtime.Start + 2.0, true);
        Test.TestTrue(TEXT("The breathing guide is running before settling"), Pawn.BreathGuide->IsVisible());
        TapPanelShortcut(Pawn);
        PressVisible(Test, Pawn, EPillowControl::Drowsy);
        Pawn.AdvanceBedtime(Pawn.Bedtime.Start + 5.0, true);
        Test.TestTrue(TEXT("Drowsy stops the breathing cue without restarting the stream or timer"),
            Pawn.IsDrowsy() && !Pawn.IsBreathing() && !Pawn.BreathGuide->IsVisible() && !Pawn.Panel->IsVisible()
            && Pawn.SelectedRecording == EPillowControl::Brook && Pawn.TimerDeadline == Deadline);
        Pawn.TimerDeadline = FPlatformTime::Seconds() - 1.0;
        Pawn.Tick(0.0f);
        Test.TestTrue(TEXT("Program expiration uses the ordinary goodnight path without a stale loader"),
            Pawn.IsEnding() && !Pawn.GetNightProgram() && !Pawn.PendingRecordingLoad && !Pawn.TimerMinutes);
        CompleteGoodnightFade(Pawn);
        Test.TestTrue(TEXT("The program ends with the headset-removal hint"), IsGoodnightHintVisible(Pawn));
    }

    static void CheckWoodlandShelf(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using namespace PillowPanelLayout;
        const FVector Eye = Pawn.View->GetComponentLocation();
        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        Click(Pawn, Eye, EPillowControl::FireflyScene);
        Test.TestTrue(TEXT("The firefly tile selects only fireflies"), Pawn.Scene == EPillowScene::Fireflies
            && Pawn.IsControlSelected(EPillowControl::FireflyScene) && !Pawn.IsControlSelected(EPillowControl::EmberScene));
        Click(Pawn, Eye, EPillowControl::EmberScene);
        Test.TestTrue(TEXT("The ember tile replaces fireflies"), Pawn.Scene == EPillowScene::Embers
            && Pawn.IsControlSelected(EPillowControl::EmberScene) && !Pawn.IsControlSelected(EPillowControl::FireflyScene));

        const float Room = Pawn.Brightness;
        const float Master = Pawn.Volume;
        Test.TestEqual(TEXT("Sky brightness starts at full intensity"), Pawn.GetSliderValue(EPillowControl::SkyLevel), 1.0f);
        const auto DragSky = [&](float Fraction)
        {
            const double X = SkySlider.X + TrackInset + Fraction * (SkySlider.Width - 2.0 * TrackInset);
            const FVector Target = OnPanel(Pawn, FVector2D(X, SkySlider.Y + SliderTrackY + 3.5));
            Point(Pawn, Eye, Center(Pawn, EPillowControl::SkyLevel), true);
            Point(Pawn, Eye, Target);
            Point(Pawn, Eye, Target, false, true);
            Test.TestTrue(TEXT("Sky drag follows the painted track independently of room, volume and scene"),
                FMath::IsNearlyEqual(Pawn.GetSliderValue(EPillowControl::SkyLevel), Fraction, 0.001f)
                && Pawn.Brightness == Room && Pawn.Volume == Master && Pawn.Scene == EPillowScene::Embers);
        };
        DragSky(0.0f);
        DragSky(0.42f);
        Capture(TEXT("PanelScene64.png"));
        DragSky(1.0f);
        Click(Pawn, Eye, EPillowControl::NightScene);

        Click(Pawn, Eye, EPillowControl::Timer);
        Test.TestFalse(TEXT("An inactive timer cannot be extended"), Pawn.IsControlVisible(EPillowControl::ExtendTimer));
        Click(Pawn, Eye, EPillowControl::Timer5);
        Test.TestTrue(TEXT("Five minutes returns to the scene page with a new deadline"),
            Pawn.GetPanelPage() == EPillowPanelPage::Scene && Pawn.IsControlSelected(EPillowControl::Timer5)
            && FMath::IsNearlyEqual(Pawn.TimerDeadline - FPlatformTime::Seconds(), 300.0, 1.0));
        Click(Pawn, Eye, EPillowControl::TimerOff);
        Click(Pawn, Eye, EPillowControl::PageTonight);
        const auto CheckShelf = [&](bool bWoodland)
        {
            Test.TestTrue(TEXT("The active collection is selected and the other remains available"),
                Pawn.IsControlSelected(EPillowControl::TonightWoodland) == bWoodland
                && Pawn.IsControlSelected(EPillowControl::TonightClassic) != bWoodland);
            // Both collections occupy the same three hitboxes. Only the visible card may receive the ray.
            for (const auto Card : {EPillowControl::StarBreath, EPillowControl::ForestRain, EPillowControl::MoonTide,
                EPillowControl::MeadowNight, EPillowControl::HearthNight, EPillowControl::QuietNight})
            {
                const bool bNew = Card == EPillowControl::MeadowNight || Card == EPillowControl::HearthNight
                    || Card == EPillowControl::QuietNight;
                Point(Pawn, Eye, Center(Pawn, Card));
                Test.TestTrue(TEXT("Each collection exposes exactly its own three cards"),
                    Pawn.IsControlVisible(Card) == (bNew == bWoodland) && Pawn.IsControlHovered(Card) == (bNew == bWoodland));
            }
        };
        CheckShelf(false);
        Click(Pawn, Eye, EPillowControl::TonightWoodland);
        CheckShelf(true);
        Click(Pawn, Eye, EPillowControl::TonightClassic);
        CheckShelf(false);
        Click(Pawn, Eye, EPillowControl::TonightWoodland);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TonightWoodland.png"));
        Click(Pawn, Eye, EPillowControl::MeadowNight);
    }

    static void CheckWoodlandLoop(FAutomationTestBase& Test, APillowStarsPawn& Pawn, bool bMeadow)
    {
        const EPillowControl Program = bMeadow ? EPillowControl::MeadowNight : EPillowControl::HearthNight;
        const EPillowControl Track = bMeadow ? EPillowControl::Crickets : EPillowControl::Campfire;
        const FName Asset(bMeadow ? TEXT("S_Crickets") : TEXT("S_Campfire"));
        const int32 Index = Pawn.PlayingRecordingIndex;
        Test.TestTrue(TEXT("Woodland starts its timed scene with the panel and guide hidden"),
            Pawn.GetNightProgram() && Pawn.GetNightProgram()->Control == Program && !Pawn.IsBreathing()
            && !Pawn.Panel->IsVisible() && Pawn.TimerMinutes == (bMeadow ? 15 : 20)
            && Pawn.Scene == (bMeadow ? EPillowScene::Fireflies : EPillowScene::Embers));
        Test.TestTrue(FString::Printf(TEXT("Only the requested recording is active (%s)"), *Asset.ToString()),
            !Pawn.bRain && !Pawn.bNoise && !Pawn.bRecordingFailed && !Pawn.PendingRecordingLoad
            && Pawn.SelectedRecording == Track && Pawn.Recordings.IsValidIndex(Index) && Pawn.Recordings[Index]->Sound
            && Pawn.Recordings[Index]->Sound->GetFName() == Asset);
    }

    static void NextWoodlandProgram(FAutomationTestBase& Test, APillowStarsPawn& Pawn, bool bMeadow)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        const auto Scene = Pawn.Scene;
        const int32 Track = Pawn.PlayingRecordingIndex;
        const double Deadline = Pawn.TimerDeadline;
        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        ExpandPlaybackPanel(Test, Pawn);
        Test.TestTrue(TEXT("Playback replaces both shelves with program controls"),
            !Pawn.IsControlVisible(EPillowControl::TonightClassic) && !Pawn.IsControlVisible(EPillowControl::TonightWoodland)
            && !Pawn.IsControlVisible(EPillowControl::MeadowNight) && Pawn.IsControlVisible(EPillowControl::BedtimeSky));
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("Dimming the lights keeps the recording and deadline"),
            Pawn.IsSkyOff() && Pawn.PlayingRecordingIndex == Track && Pawn.TimerDeadline == Deadline);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("Restoring the lights returns to the active scene"), Pawn.Scene == Scene);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Test.TestTrue(TEXT("Leaving the collection program restores the untimed, silent room"),
            !Pawn.GetNightProgram() && Pawn.IsSkyOff() && !Pawn.TimerMinutes && Pawn.SelectedRecording == EPillowControl::None);
        if (!Pawn.IsControlVisible(EPillowControl::QuietNight)) { Click(Pawn, Eye, EPillowControl::TonightWoodland); }
        Click(Pawn, Eye, bMeadow ? EPillowControl::HearthNight : EPillowControl::QuietNight);
    }

    static void CheckQuietNight(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        const FVector Eye = Pawn.View->GetComponentLocation();
        Test.TestTrue(TEXT("Quiet Night starts five minutes of white noise without a recording or sky"),
            Pawn.GetNightProgram() && Pawn.GetNightProgram()->Control == EPillowControl::QuietNight
            && Pawn.IsSkyOff() && Pawn.bNoise && !Pawn.bRain && Pawn.TimerMinutes == 5 && !Pawn.IsBreathing()
            && !Pawn.PendingRecordingLoad && Pawn.PlayingRecordingIndex == INDEX_NONE && Pawn.SelectedRecording == EPillowControl::None);
        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        ExpandPlaybackPanel(Test, Pawn);
        Capture(TEXT("TonightQuiet.png"));
        const double OriginalDeadline = Pawn.TimerDeadline;
        Test.TestFalse(TEXT("Hiding the time is opt-in"), Pawn.IsTimeHidden());
        PressVisible(Test, Pawn, EPillowControl::Settings);
        PressVisible(Test, Pawn, EPillowControl::HideTime);
        Test.TestTrue(TEXT("General settings reflect the user's clock preference"),
            Pawn.IsTimeHidden() && Pawn.IsControlSelected(EPillowControl::HideTime));
        Pawn.CancelPanelPointer();
        Capture(TEXT("SettingsHideTime.png"));
        PressVisible(Test, Pawn, EPillowControl::Settings);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TonightHiddenTime.png"));
        Test.TestFalse(TEXT("The active card omits the hidden countdown"), HasVisibleClock(*Pawn.Panel->GetSlateWidget()));
        PressVisible(Test, Pawn, EPillowControl::Timer);
        Pawn.CancelPanelPointer();
        Capture(TEXT("TimerHiddenTime.png"));
        Test.TestTrue(TEXT("The picker still offers durations without showing a countdown or end time"),
            !HasVisibleClock(*Pawn.Panel->GetSlateWidget()) && Pawn.IsControlVisible(EPillowControl::Timer10)
            && Pawn.IsControlVisible(EPillowControl::ExtendTimer) && Pawn.IsControlSelected(EPillowControl::Timer5));
        PressVisible(Test, Pawn, EPillowControl::TimerCustom);
        Test.TestTrue(TEXT("Editing a duration exposes neither a wall clock nor countdown in hidden mode"),
            !HasVisibleClock(*Pawn.Panel->GetSlateWidget()) && Pawn.IsControlVisible(EPillowControl::TimerDuration));
        PressVisible(Test, Pawn, EPillowControl::Timer);
        PressVisible(Test, Pawn, EPillowControl::Timer);
        PressVisible(Test, Pawn, EPillowControl::Settings);
        PressVisible(Test, Pawn, EPillowControl::HideTime);
        PressVisible(Test, Pawn, EPillowControl::Settings);
        Test.TestTrue(TEXT("Clock preferences do not change the playing session"),
            !Pawn.IsTimeHidden() && Pawn.TimerDeadline == OriginalDeadline && Pawn.bNoise);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("A previously unlit room falls back to stars"), Pawn.IsStarMode() && Pawn.bNoise);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Pawn.SetSliderValue(EPillowControl::SkyLevel, 0.0f);
        Click(Pawn, Eye, EPillowControl::BedtimeSky);
        Test.TestTrue(TEXT("Zero brightness opens the light control without brightening the room"),
            Pawn.GetPanelPage() == EPillowPanelPage::Scene && Pawn.IsStarMode() && Pawn.bNoise
            && Pawn.GetSliderValue(EPillowControl::SkyLevel) == 0.0f);
        Pawn.SetSliderValue(EPillowControl::SkyLevel, 1.0f);
        Click(Pawn, Eye, EPillowControl::NightScene);
        Click(Pawn, Eye, EPillowControl::PageTonight);
        const double Start = Pawn.Bedtime.Start;
        const double Deadline = FPlatformTime::Seconds() + 22.5;
        Pawn.TimerDeadline = Deadline;
        Pawn.AdvanceBedtime(FPlatformTime::Seconds(), true);
        const float Taper = Pawn.NightGain;
        const float Light = Pawn.NightLightGain;
        Click(Pawn, Eye, EPillowControl::Timer);
        Test.TestTrue(TEXT("A running timer offers an extension during the taper"),
            Taper < 1.0f && Pawn.IsControlVisible(EPillowControl::ExtendTimer));
        Pawn.CancelPanelPointer();
        Capture(TEXT("TimerExtend.png"));
        Click(Pawn, Eye, EPillowControl::ExtendTimer);
        Test.TestTrue(TEXT("Extend adds five minutes to the existing deadline without restarting playback"),
            Pawn.TimerDeadline == Deadline + 300.0 && Pawn.GetPanelPage() == EPillowPanelPage::Tonight
            && Pawn.Bedtime.Start == Start && Pawn.GetNightProgress() > 0.0f && Pawn.bNoise && Pawn.IsSkyOff()
            && Pawn.NightGain <= Taper && Pawn.NightLightGain <= Light);
        // Wall time advances during the panel capture. Use the gains at the actual click as the ceiling.
        const float HeldGain = Pawn.NightGain;
        const float HeldLight = Pawn.NightLightGain;
        Pawn.AdvanceBedtime(FPlatformTime::Seconds() + 2.1, true);
        Test.TestTrue(TEXT("The extended program holds both gains instead of restoring the old levels"),
            FMath::IsNearlyEqual(Pawn.NightGain, HeldGain) && FMath::IsNearlyEqual(Pawn.NightLightGain, HeldLight));
        Pawn.AdvanceBedtime(Pawn.TimerDeadline - 10.0, true);
        Test.TestTrue(TEXT("The extended program still finishes with a taper"),
            Pawn.NightGain < HeldGain && Pawn.NightLightGain == 0.0f);
        Click(Pawn, Eye, EPillowControl::ExitBedtime);
        Test.TestTrue(TEXT("Leaving Quiet Night clears the extension and noise"),
            !Pawn.GetNightProgram() && !Pawn.bNoise && !Pawn.TimerMinutes && Pawn.IsSkyOff());
    }

    static void StartRoutineCheck(APillowStarsPawn& Pawn)
    {
        // Load a real third layer for the longest summary without changing the last manual track.
        TGuardValue<EPillowControl> KeepNature(Pawn.LastNature, Pawn.LastNature);
        Pawn.ToggleRecording(EPillowControl::ForestWind);
    }

    static void CheckRoutines(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using Button = EPillowControl;
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const auto Snapshot = [&](const TCHAR* Name)
        {
            Pawn.CancelPanelPointer();
            Capture(Name);
        };
        const auto Reopen = [&]
        {
            Test.TestFalse(TEXT("Playing a routine closes the panel"), Pawn.Panel->IsVisible());
            if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
            ExpandPlaybackPanel(Test, Pawn);
        };
        const auto ToggleClock = [&]
        {
            Press(Button::Settings);
            Press(Button::HideTime);
            Press(Button::Settings);
        };
        const FString Directory = Pawn.RoutineDirectory;
        Pawn.RoutineDirectory = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("TestRoutines-"), TEXT(""));
        Pawn.LoadRoutines();
        const auto OriginalLevels = Pawn.Levels;
        const float Room = Pawn.Brightness;
        const float Master = Pawn.Volume;
        const float Sky = Pawn.SkyBrightness;
        const bool bLines = Pawn.bConstellations;
        Test.TestTrue(TEXT("The multi-layer routine is ready to save"), !Pawn.PendingRecordingLoad && !Pawn.bRecordingFailed
            && Pawn.SelectedRecording == Button::ForestWind && Pawn.PlayingRecordingIndex != INDEX_NONE);
        Press(Button::PageScene);
        Press(Button::MoonScene);
        Pawn.SetSliderValue(Button::SkyLevel, 0.36f);
        Pawn.SetMixerLevel(Button::RainLevel, 0.42f);
        Pawn.SetMixerLevel(Button::NoiseLevel, 0.13f);
        Pawn.SetMixerLevel(Button::NatureLevel, 0.26f);
        Pawn.SetMixerLevel(Button::CompanionLevel, 0.0f);
        Press(Button::Timer);
        Press(Button::Timer30);
        Pawn.TimerDeadline -= 480.0;
        const double DeadlineAtSave = Pawn.TimerDeadline;
        Press(Button::PageTonight);
        Press(Button::OpenRoutines);
        Test.TestTrue(TEXT("Empty routines expose only save actions and an optional guide"),
            Pawn.GetPanelPage() == EPillowPanelPage::Routines && Pawn.IsControlSelected(Button::PageTonight)
            && !Pawn.IsControlVisible(Button::PlayRoutine1) && !Pawn.IsControlVisible(Button::DeleteRoutine2)
            && !Pawn.IsControlVisible(Button::ConfirmRoutine3) && !Pawn.IsControlSelected(Button::RoutineBreath));
        Snapshot(TEXT("RoutinesEmpty.png"));
        Press(Button::RoutineBreath);
        Press(Button::SaveRoutine1);
        Test.TestTrue(TEXT("Saving a guide leaves current playback and its deadline alone"),
            Pawn.Routines[0] && Pawn.Routines[0]->bBreath && !Pawn.GetNightProgram() && !Pawn.IsBreathing()
            && Pawn.TimerDeadline == DeadlineAtSave && Pawn.SelectedRecording == Button::ForestWind);

        Pawn.ApplyMix({OriginalLevels, false, true, Button::None});
        Pawn.SetSleepTimer(47, 6);
        Pawn.SetSliderValue(Button::SkyLevel, 0.62f);
        Press(Button::PageScene);
        Press(Button::Constellations);
        Press(Button::PageTonight);
        Press(Button::OpenRoutines);
        Test.TestFalse(TEXT("A manual mix defaults to no guide"), Pawn.IsControlSelected(Button::RoutineBreath));
        Press(Button::SaveRoutine2);
        Pawn.ApplyMix({OriginalLevels, false, false, Button::None});
        Pawn.SetSleepTimer(0);
        Pawn.SelectScene(EPillowScene::Night);
        Press(Button::SaveRoutine3);
        Pawn.SelectScene(EPillowScene::Fireflies);
        Press(Button::SaveRoutine3);
        Test.TestTrue(TEXT("Replacing an occupied slot first asks for confirmation"),
            Pawn.Routines[2] && Pawn.Routines[2]->Scene == EPillowScene::Night
            && !Pawn.IsDeletingRoutine(2) && !Pawn.IsControlVisible(Button::PlayRoutine3));
        Snapshot(TEXT("RoutineUpdate.png"));
        Press(Button::CancelRoutine3);
        Test.TestTrue(TEXT("Cancel preserves a silent, unlit, untimed routine"),
            Pawn.Routines[2] && Pawn.Routines[2]->Scene == EPillowScene::Night);
        Press(Button::SaveRoutine3);
        Press(Button::ConfirmRoutine3);
        Pawn.LoadRoutines();
        Test.TestTrue(TEXT("All three slots reload independently including the updated one"),
            Pawn.Routines[0] && Pawn.Routines[0]->bBreath && Pawn.Routines[0]->Minutes == 30
            && Pawn.Routines[1] && !Pawn.Routines[1]->bBreath && Pawn.Routines[1]->bConstellations
            && Pawn.Routines[2] && !Pawn.Routines[2]->Minutes && Pawn.Routines[2]->Scene == EPillowScene::Fireflies);
        Snapshot(TEXT("Routines.png"));
        Test.TestTrue(TEXT("Timed cards show their duration by default"),
            HasVisibleClock(*Pawn.Panel->GetSlateWidget(), true));
        ToggleClock();
        Snapshot(TEXT("RoutinesHiddenTime.png"));
        Test.TestTrue(TEXT("The saved list hides durations as well as countdowns"),
            Pawn.GetPanelPage() == EPillowPanelPage::Routines && Pawn.IsTimeHidden()
            && !HasVisibleClock(*Pawn.Panel->GetSlateWidget(), true));
        ToggleClock();

        // Start from a distinct, timed manual scene. A chain of recalls has just one return point.
        Pawn.SelectScene(EPillowScene::Embers);
        Pawn.SetSliderValue(Button::SkyLevel, 0.79f);
        Pawn.SetSliderValue(Button::BrightnessSlider, 0.81f);
        Pawn.SetVolume(0.0f);
        Pawn.SetSleepTimer(15, 3);
        const double ManualDeadline = Pawn.TimerDeadline;
        const double BeforePlay = FPlatformTime::Seconds();
        Press(Button::PlayRoutine1);
        Test.TestTrue(TEXT("Recall starts a full interval and the guide"),
            Pawn.GetNightProgram() && Pawn.IsBreathing() && Pawn.TimerDeadline >= BeforePlay + 1800.0);
        Test.TestTrue(TEXT("The moon, rain, noise and forest recording are all restored"),
            Pawn.Scene == EPillowScene::Moon && Pawn.bRain && Pawn.bNoise && Pawn.SelectedRecording == Button::ForestWind);
        Test.TestEqual(TEXT("Moon exposure"), Pawn.SkyBrightness, 0.36f, 1.e-6f);
        Test.TestEqual(TEXT("Rain level"), Pawn.Levels.Rain, 0.42f, 1.e-6f);
        Test.TestEqual(TEXT("Noise level"), Pawn.Levels.Noise, 0.13f, 1.e-6f);
        Test.TestEqual(TEXT("Nature level"), Pawn.Levels.Nature, 0.26f, 1.e-6f);
        Test.TestTrue(TEXT("Recall keeps both muted channels silent"), Pawn.Levels.Companion == 0.0f && Pawn.Volume == 0.0f);
        Test.TestEqual(TEXT("Passthrough on recall"), Pawn.Brightness, 0.81f, 1.e-6f);
        Reopen();
        Snapshot(TEXT("RoutinePlaying.png"));
        Press(Button::OpenRoutines);
        Test.TestTrue(TEXT("Saving from a guided routine defaults to including the guide"), Pawn.IsControlSelected(Button::RoutineBreath));
        Press(Button::RoutineBreath);
        Test.TestTrue(TEXT("Toggling the next save affects neither the slot nor playback"),
            Pawn.Routines[0] && Pawn.Routines[0]->bBreath && Pawn.IsBreathing());
        Press(Button::PlayRoutine2);
        Test.TestTrue(TEXT("Switching to the star routine replaces the guide, timer and audio"),
            Pawn.GetNightProgram() && Pawn.AreConstellationsVisible() && FMath::IsNearlyEqual(Pawn.SkyBrightness, 0.62f, 1.e-6f)
            && !Pawn.IsBreathing()
            && Pawn.TimerMinutes == 47 && Pawn.WindDown.FadeMinutes == 6 && Pawn.WindDown.FadeSeconds == 360.0
            && Pawn.bNoise && !Pawn.bRain && Pawn.SelectedRecording == Button::None
            && !Pawn.PendingRecordingLoad);
        Reopen();
        Press(Button::OpenRoutines);
        const double RunningDeadline = Pawn.TimerDeadline;
        const FText RunningName = Pawn.GetMiniTitle();
        Press(Button::DeleteRoutine2);
        Test.TestTrue(TEXT("Delete asks before changing the slot"), Pawn.Routines[1] && Pawn.IsDeletingRoutine(1));
        Snapshot(TEXT("RoutineDelete.png"));
        Press(Button::CancelRoutine2);
        Test.TestTrue(TEXT("Cancel keeps the slot playable"), Pawn.Routines[1] && Pawn.IsControlVisible(Button::PlayRoutine2));
        Press(Button::DeleteRoutine2);
        Press(Button::ConfirmRoutine2);
        Pawn.LoadRoutines();
        Test.TestTrue(TEXT("Deleting a stored slot leaves the running copy and other slots intact"),
            Pawn.Routines[0] && !Pawn.Routines[1] && Pawn.Routines[2] && Pawn.GetNightProgram()
            && RunningName.EqualTo(Pawn.GetMiniTitle()) && Pawn.TimerDeadline == RunningDeadline && Pawn.bNoise);
        Press(Button::PlayRoutine3);
        Reopen();
        Snapshot(TEXT("RoutineUntimed.png"));
        Test.TestTrue(TEXT("An untimed visual-only routine clears a prior countdown and audio"),
            Pawn.GetNightProgram() && Pawn.Scene == EPillowScene::Fireflies && !Pawn.TimerMinutes && Pawn.TimerDeadline == 0.0
            && !Pawn.bNoise && !Pawn.bRain && !HasVisibleClock(*Pawn.Panel->GetSlateWidget()));
        Press(Button::ExitBedtime);
        Test.TestTrue(TEXT("A single exit restores the original scene and wall-clock deadline"),
            !Pawn.GetNightProgram() && Pawn.Scene == EPillowScene::Embers && Pawn.TimerDeadline == ManualDeadline
            && Pawn.TimerMinutes == 15 && Pawn.WindDown.FadeMinutes == 3 && Pawn.WindDown.FadeSeconds == 180.0);
        Test.TestTrue(TEXT("Exit restores the original mix without unmuting the user"),
            !Pawn.bRain && !Pawn.bNoise && Pawn.Levels.Companion == OriginalLevels.Companion && Pawn.Volume == 0.0f);
        Test.TestEqual(TEXT("Exit restores manual sky brightness"), Pawn.SkyBrightness, 0.79f, 1.e-6f);
        Test.TestEqual(TEXT("Passthrough on exit"), Pawn.Brightness, 0.81f, 1.e-6f);

        Press(Button::OpenRoutines);
        Press(Button::PlayRoutine3);
        Reopen();
        Pawn.SetSliderValue(Button::SkyLevel, 0.18f);
        Pawn.Bedtime.PreviousDeadline = FPlatformTime::Seconds() - 1.0;
        Press(Button::ExitBedtime);
        Test.TestTrue(TEXT("An explicit dimmer adjustment survives exit and a lapsed timer stays off"),
            FMath::IsNearlyEqual(Pawn.SkyBrightness, 0.18f, 1.e-6f) && Pawn.TimerMinutes == 0 && Pawn.TimerDeadline == 0.0);

        Pawn.SetSleepTimer(0);
        Pawn.SetVolume(Master);
        Pawn.SetSliderValue(Button::BrightnessSlider, Room);
        Pawn.SetSliderValue(Button::SkyLevel, Sky);
        Pawn.bConstellations = bLines;
        Pawn.SelectScene(EPillowScene::Night);
        Pawn.ApplyMix({OriginalLevels, false, false, Button::None});
        Pawn.CancelPanelPointer();
        for (int32 Index = 0; Index < FPillowRoutine::Count; ++Index)
        {
            IFileManager::Get().Delete(*Pawn.RoutinePath(Index));
        }
        IFileManager::Get().DeleteDirectory(*Pawn.RoutineDirectory);
        Pawn.RoutineDirectory = Directory;
        Pawn.LoadRoutines();
    }

    static bool CheckDocumentBounds(FAutomationTestBase& Test, SWidget& Widget)
    {
        if (!Widget.GetVisibility().IsVisible()) { return false; }
        if (Widget.GetTag() == TEXT("SettingsDocument"))
        {
            const FVector2D Needed = Widget.GetDesiredSize();
            const FVector2D Allotted = Widget.GetPaintSpaceGeometry().GetLocalSize();
            Test.TestTrue(FString::Printf(TEXT("The whole settings document fits (%.1fx%.1f in %.1fx%.1f)"),
                Needed.X, Needed.Y, Allotted.X, Allotted.Y),
                Needed.X > 0 && Needed.Y > 0 && Needed.X <= Allotted.X && Needed.Y <= Allotted.Y);
            return true;
        }
        FChildren* Children = Widget.GetChildren();
        for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
        {
            if (CheckDocumentBounds(Test, Children->GetChildAt(Index).Get())) { return true; }
        }
        return false;
    }

    static void CheckSettings(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using Button = EPillowControl;
        const FVector Eye = Pawn.View->GetComponentLocation();
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const auto Snapshot = [&](const TCHAR* Name)
        {
            Pawn.CancelPanelPointer();
            Capture(Name);
            if (Pawn.IsControlSelected(Button::SettingsPrivacy))
            {
                const auto& Root = Pawn.Panel->GetSlateWidget();
                Test.TestTrue(TEXT("The active document was laid out"), Root && CheckDocumentBounds(Test, *Root));
            }
        };
        const auto CheckSection = [&](Button Section, const TCHAR* Name)
        {
            Test.TestTrue(FString::Printf(TEXT("Only the active controls are accessible in %s"), Name),
                Pawn.GetPanelPage() == EPillowPanelPage::Settings && Pawn.IsControlSelected(Section)
                && !Pawn.IsControlVisible(Button::Noise) && !Pawn.IsControlVisible(Button::OpenMixer)
                && !Pawn.IsControlVisible(Button::Timer10) && !Pawn.IsControlVisible(Button::QuickMix)
                && Pawn.IsControlVisible(Button::FollowView) == (Section == Button::SettingsGeneral)
                && Pawn.IsControlVisible(Button::HideTime) == (Section == Button::SettingsGeneral)
                && Pawn.IsControlVisible(Button::ResetPanel) == (Section == Button::SettingsGeneral)
                && Pawn.IsControlVisible(Button::OpenRelease) == (Section == Button::SettingsUpdates)
                && Pawn.IsControlVisible(Button::Terms) == (Section == Button::SettingsPrivacy)
                && Pawn.IsControlVisible(Button::Privacy) == (Section == Button::SettingsPrivacy)
                && Pawn.IsControlVisible(Button::Credits) == (Section == Button::SettingsPrivacy));
            for (const auto& Bounds : PillowPanelLayout::Controls)
            {
                Point(Pawn, Eye, Center(Pawn, Bounds.Control));
                Test.TestEqual(FString::Printf(TEXT("Ray routing for button %d in %s"), static_cast<int32>(Bounds.Control), Name),
                    Pawn.IsControlHovered(Bounds.Control), Pawn.IsControlVisible(Bounds.Control));
            }
            Snapshot(Name);
        };

        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        Press(Button::PageAudio);
        Press(Button::Noise);
        Press(Button::Timer);
        Press(Button::Timer10);
        const double Deadline = Pawn.TimerDeadline;
        const float Room = Pawn.Brightness;
        const float Master = Pawn.Volume;
        const float Lights = Pawn.GetSliderValue(Button::SkyLevel);
        const auto Scene = Pawn.Scene;
        Test.TestTrue(TEXT("Settings coexists with the audio shortcut and active timer"),
            Pawn.GetPanelPage() == EPillowPanelPage::Audio && Pawn.bNoise && Pawn.TimerMinutes == 10
            && Pawn.IsControlVisible(Button::OpenMixer) && Pawn.IsControlVisible(Button::Settings));
        Snapshot(TEXT("SettingsEntry.png"));
        Press(Button::Settings);
        CheckSection(Button::SettingsGeneral, TEXT("SettingsGeneral.png"));
        Test.TestTrue(TEXT("The panel follows the viewer by default"), Pawn.IsControlSelected(Button::FollowView));
        Press(Button::FollowView);
        const FTransform Pinned = Pawn.Controls->GetComponentTransform();
        const FTransform Camera = Pawn.View->GetComponentTransform();
        const FVector OtherEye = Eye + FVector(22.0, 12.0, 2.0);
        const FQuat Turn = FRotator(-17.0, 82.0, 0.0).Quaternion();
        Pawn.FollowPanelView(OtherEye, Turn, 0.1f);
        Test.TestTrue(TEXT("Pinned controls stay in room space when the viewer moves"),
            !Pawn.IsControlSelected(Button::FollowView) && Pinned.Equals(Pawn.Controls->GetComponentTransform()));
        Press(Button::FollowView);
        const FTransform Centered = Pawn.Controls->GetComponentTransform();
        const FVector OriginalScale = Pawn.Panel->GetRelativeScale3D();
        Pawn.FollowPanelView(OtherEye, Turn, 0.1f);
        Test.TestTrue(TEXT("The follow switch restores movement"), Pawn.IsControlSelected(Button::FollowView)
            && !Centered.Equals(Pawn.Controls->GetComponentTransform(), 0.1));
        Pawn.Panel->SetRelativeScale3D(OriginalScale * 1.2);
        Press(Button::ResetPanel);
        Test.TestTrue(TEXT("Reset restores position and size without moving the player"),
            Centered.Equals(Pawn.Controls->GetComponentTransform(), 0.01) && OriginalScale.Equals(Pawn.Panel->GetRelativeScale3D())
            && Camera.Equals(Pawn.View->GetComponentTransform()) && !Pawn.GetSettingsFeedback().IsEmpty());

        Press(Button::SettingsAbout);
        CheckSection(Button::SettingsAbout, TEXT("SettingsAbout.png"));
        Press(Button::SettingsUpdates);
        CheckSection(Button::SettingsUpdates, TEXT("SettingsUpdates.png"));
        Press(Button::SettingsPrivacy);
        Test.TestTrue(TEXT("The agreements section starts with usage terms"), Pawn.IsControlSelected(Button::Terms));
        CheckSection(Button::SettingsPrivacy, TEXT("SettingsTerms.png"));
        Press(Button::Privacy);
        Test.TestTrue(TEXT("Privacy replaces the usage terms"), Pawn.IsControlSelected(Button::Privacy)
            && !Pawn.IsControlSelected(Button::Terms));
        Snapshot(TEXT("SettingsPrivacy.png"));
        Press(Button::Credits);
        Test.TestTrue(TEXT("Credits replace privacy"), Pawn.IsControlSelected(Button::Credits)
            && !Pawn.IsControlSelected(Button::Privacy));
        Snapshot(TEXT("SettingsCredits.png"));
        Press(Button::Terms);
        Test.TestTrue(TEXT("The terms can be opened again"), Pawn.IsControlSelected(Button::Terms));
        Press(Button::Settings);
        Test.TestTrue(TEXT("Back returns to the audio page"), Pawn.GetPanelPage() == EPillowPanelPage::Audio
            && Pawn.IsControlVisible(Button::OpenMixer) && !Pawn.IsControlVisible(Button::SettingsAbout));
        Press(Button::Timer);
        Press(Button::Settings);
        Test.TestTrue(TEXT("The timer picker can open settings"), Pawn.GetPanelPage() == EPillowPanelPage::Settings
            && Pawn.IsControlSelected(Button::SettingsGeneral) && !Pawn.IsControlVisible(Button::ExtendTimer));
        Press(Button::Settings);
        Test.TestTrue(TEXT("Back preserves the open timer picker"), Pawn.GetPanelPage() == EPillowPanelPage::Timer
            && Pawn.IsControlVisible(Button::ExtendTimer) && Pawn.IsControlSelected(Button::Timer10));
        Press(Button::Settings);
        Press(Button::PageScene);
        Test.TestTrue(TEXT("Dock navigation leaves both settings and timer"), Pawn.GetPanelPage() == EPillowPanelPage::Scene);
        Press(Button::Settings);
        Press(Button::Close);
        Test.TestFalse(TEXT("Close hides the whole panel"), Pawn.Panel->IsVisible());
        if (!Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        ExpandPlaybackPanel(Test, Pawn);
        Test.TestTrue(TEXT("Reopening resumes the original page with all session values intact"),
            Pawn.GetPanelPage() == EPillowPanelPage::Scene && Pawn.Scene == Scene && Pawn.Brightness == Room
            && Pawn.GetSliderValue(Button::SkyLevel) == Lights && Pawn.Volume == Master && Pawn.bNoise
            && Pawn.TimerDeadline == Deadline && Pawn.TimerMinutes == 10 && Pawn.IsControlSelected(Button::FollowView));
        Press(Button::Timer);
        Press(Button::TimerOff);
        Press(Button::PageAudio);
        Press(Button::Noise);
        Press(Button::PageTonight);
        Pawn.CancelPanelPointer();
    }

    static void CheckMiniPlayback(FAutomationTestBase& Test, APillowStarsPawn& Pawn, TFunctionRef<void(const TCHAR*)> Capture)
    {
        using namespace PillowPanelLayout;
        using Button = EPillowControl;
        const auto Press = [&](Button Control) { PressVisible(Test, Pawn, Control); };
        const FTransform Camera = Pawn.View->GetComponentTransform();
        const FVector Eye = Camera.GetLocation();
        const float Room = Pawn.Brightness;
        const float Light = Pawn.SkyBrightness;
        Press(Button::PageScene);
        Press(Button::Stars);
        Press(Button::PageAudio);
        Press(Button::Rain);
        Press(Button::Noise);
        Press(Button::Close);
        TapPanelShortcut(Pawn);
        Test.TestTrue(TEXT("A manual mix without a program or timer also opens compact controls"),
            Pawn.IsMiniPanel() && Pawn.bRain && Pawn.bNoise && !Pawn.GetNightProgram() && !Pawn.TimerMinutes);
        for (const auto& Rect : Controls)
        {
            Point(Pawn, Eye, Center(Pawn, Rect.Control));
            Test.TestEqual(TEXT("The mini panel exposes only its own controls"),
                Pawn.IsControlVisible(Rect.Control), FindMiniControl(Rect.Control) != nullptr);
            Test.TestEqual(TEXT("The active mini controls match their ray targets"),
                Pawn.IsControlHovered(Rect.Control), Pawn.IsControlVisible(Rect.Control));
        }
        const FVector DockRay = (Center(Pawn, Button::PageAudio) - Eye).GetSafeNormal();
        Test.TestFalse(TEXT("The hidden dock cannot consume a ray"), Pawn.TracePanel(Eye, DockRay).bOnPanel);
        Pawn.CancelPanelPointer();
        Capture(TEXT("MiniMix.png"));

        const FVector Handle = Center(Pawn, Button::Move);
        const double Now = FPlatformTime::Seconds();
        const float BeforeGrab = Pawn.Volume;
        Point(Pawn, Eye, Handle, true);
        Pawn.AdjustMiniVolume(0.0, Now);
        Pawn.AdjustMiniVolume(-0.92, Now + 0.1);
        Test.TestEqual(TEXT("Dragging reserves the stick for panel placement"), Pawn.Volume, BeforeGrab);
        Pawn.AdvanceMiniPanel(Pawn.MiniPanelDeadline + 1.0);
        Test.TestTrue(TEXT("Idle timeout never interrupts a grab"), Pawn.bDragging && Pawn.Panel->IsVisible());
        Point(Pawn, Eye, Handle, false, true);
        const auto Slider = Pawn.GetPanelBounds(VolumeSlider);
        const double X = Slider.X + TrackInset + 0.31 * (Slider.Width - 2.0 * TrackInset);
        const FVector Target = OnPanel(Pawn, FVector2D(X, Slider.Y + SliderTrackY + 3.5));
        Point(Pawn, Eye, Center(Pawn, Button::VolumeSlider), true);
        Pawn.AdvanceMiniPanel(Pawn.MiniPanelDeadline + 1.0);
        Point(Pawn, Eye, Target);
        Test.TestTrue(TEXT("A held mini slider survives the timeout and uses the compact track coordinates"),
            Pawn.IsControlPressed(Button::VolumeSlider) && FMath::IsNearlyEqual(Pawn.Volume, 0.31f)
            && Pawn.Brightness == Room && Pawn.SkyBrightness == Light);
        Point(Pawn, Eye, Target, false, true);
        Pawn.AdjustMiniVolume(0.0, Now + 0.2);
        Pawn.AdjustMiniVolume(0.90, Now + 0.3);
        Pawn.AdjustMiniVolume(0.92, Now + 2.0);
        Test.TestTrue(TEXT("Holding the stick raises volume by exactly one step"),
            FMath::IsNearlyEqual(Pawn.Volume, 0.36f, 0.001f));
        Pawn.AdjustMiniVolume(0.0, Now + 2.1);
        Pawn.AdjustMiniVolume(-0.90, Now + 2.2);
        Test.TestTrue(TEXT("Centering the stick enables another volume step"),
            FMath::IsNearlyEqual(Pawn.Volume, 0.31f, 0.001f));
        Pawn.CancelPanelPointer();
        Pawn.AdvanceMiniPanel(Pawn.MiniPanelDeadline - 0.1);
        Test.TestTrue(TEXT("Release allows time for a second action"), Pawn.Panel->IsVisible());
        Pawn.AdvanceMiniPanel(Pawn.MiniPanelDeadline + 0.1);
        Test.TestTrue(TEXT("Idle controls hide without ending the mix"), !Pawn.Panel->IsVisible() && Pawn.bRain && Pawn.bNoise);

        TapPanelShortcut(Pawn);
        Press(Button::ExtendTimer);
        Test.TestTrue(TEXT("The first five-minute action starts a timer for an untimed mix"),
            Pawn.TimerMinutes == 5 && FMath::IsNearlyEqual(Pawn.TimerDeadline - FPlatformTime::Seconds(), 300.0, 1.0));
        const double Deadline = FPlatformTime::Seconds() + 10.0;
        Pawn.TimerDeadline = Deadline;
        Pawn.AdvanceBedtime(Deadline - 60.0, true);
        Test.TestTrue(TEXT("A standalone timer starts with light attenuation only"),
            Pawn.NightLightGain < 1.0f && Pawn.NightLightGain > 0.0f && Pawn.NightGain == 1.0f);
        Pawn.AdvanceBedtime(Deadline - 10.0, true);
        const float Audio = Pawn.NightGain;
        Test.TestTrue(TEXT("The two manual layers continue tapering after lights go out"),
            Pawn.NightLightGain == 0.0f && Audio < 1.0f && Audio > 0.0f
            && FMath::IsNearlyEqual(Pawn.Rain->VolumeMultiplier, 0.31f * Pawn.Levels.Rain * Audio, 0.0001f)
            && FMath::IsNearlyEqual(Pawn.Noise->VolumeMultiplier, 0.31f * Pawn.Levels.Noise * Audio, 0.0001f));
        Press(Button::ExtendTimer);
        Pawn.AdvanceBedtime(Deadline + 120.0, true);
        Test.TestTrue(TEXT("Extending a dark manual mix never relights it or raises its level"),
            Pawn.TimerDeadline == Deadline + 300.0 && Pawn.NightLightGain == 0.0f && Pawn.NightGain <= Audio
            && Pawn.Brightness == Room && Pawn.SkyBrightness == Light && Pawn.IsStarMode());
        ExpandPlaybackPanel(Test, Pawn);
        Press(Button::Timer);
        Press(Button::TimerOff);
        Press(Button::Timer);
        Press(Button::Drowsy);
        Test.TestTrue(TEXT("Drowsy from the timer page provides ten minutes for an untimed mix"),
            Pawn.IsDrowsy() && !Pawn.Panel->IsVisible() && Pawn.TimerMinutes == 10
            && FMath::IsNearlyEqual(Pawn.TimerDeadline - FPlatformTime::Seconds(), 600.0, 1.0));
        const double DrowsyDeadline = Pawn.TimerDeadline;
        Pawn.Bedtime.LightTransitionStart -= 30.0;
        Pawn.AdvanceBedtime(FPlatformTime::Seconds(), true);
        Test.TestTrue(TEXT("Drowsy settles the sky independently of the room, mix and camera"),
            Pawn.NightLightGain > 0.0f && Pawn.NightLightGain < 0.5f && Pawn.NightGain == 1.0f
            && Pawn.Brightness == Room && Pawn.SkyBrightness == Light && Pawn.bRain && Pawn.bNoise
            && Pawn.View->GetComponentTransform().Equals(Camera));
        const float Dimmed = Pawn.NightLightGain;
        TapPanelShortcut(Pawn);
        Pawn.CancelPanelPointer();
        Capture(TEXT("MiniDrowsy.png"));
        Test.TestFalse(TEXT("Drowsy controls are free of clocks"), HasVisibleClock(*Pawn.Panel->GetSlateWidget()));
        Press(Button::ExtendTimer);
        Test.TestTrue(TEXT("Extending leaves the quiet routine intact"), Pawn.IsDrowsy()
            && Pawn.TimerDeadline == DrowsyDeadline + 300.0 && FMath::IsNearlyEqual(Pawn.NightLightGain, Dimmed));
        Press(Button::Drowsy);
        Test.TestFalse(TEXT("The user can leave the quiet routine"), Pawn.IsDrowsy());
        Press(Button::Drowsy);
        Test.TestTrue(TEXT("Settling again preserves the chosen deadline"),
            Pawn.IsDrowsy() && Pawn.TimerDeadline == DrowsyDeadline + 300.0 && !Pawn.Panel->IsVisible());
        TapPanelShortcut(Pawn);
        Press(Button::Goodnight);
        Test.TestTrue(TEXT("Goodnight ends quiet playback from the mini panel"),
            Pawn.IsEnding() && !Pawn.IsDrowsy() && !Pawn.Panel->IsVisible() && !Pawn.TimerMinutes);
        CompleteGoodnightFade(Pawn);
        Test.TestTrue(TEXT("The headset hint appears once after quiet playback"), IsGoodnightHintVisible(Pawn));
        Pawn.GoodnightHintDeadline = FPlatformTime::Seconds() - 1.0;
        Pawn.Tick(0.0f);
        Test.TestFalse(TEXT("The headset hint expires"), IsGoodnightHintVisible(Pawn));
        TapPanelShortcut(Pawn);
        Test.TestTrue(TEXT("An ended session opens the full panel"), Pawn.Panel->IsVisible() && !Pawn.IsMiniPanel());
        TapPanelShortcut(Pawn);
        Pawn.Tick(0.0f);
        Test.TestFalse(TEXT("Closing controls cannot revive the hint"), IsGoodnightHintVisible(Pawn));
    }

    static void ExpireTimer(APillowStarsPawn& Pawn)
    {
        Pawn.CycleTimer();
        Pawn.TimerDeadline = FPlatformTime::Seconds() - 1.0;
        Pawn.Tick(0.0f);
    }

    static void PrepareBookMaterial(FAutomationTestBase& Test, APlayerController& Player)
    {
#if WITH_EDITOR
        // These renders run in one tick. The initially hidden book would otherwise
        // be recorded with a placeholder shader on a cold desktop cache.
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/PillowStars/Companion/M_CompanionBook.M_CompanionBook"));
        if (!Test.TestNotNull(TEXT("The book material is available"), Material)) { return; }
        Material->CacheShaders(EMaterialShaderPrecompileMode::Synchronous);
        auto* Resource = Material->GetMaterialResource(Player.GetWorld()->GetFeatureLevel());
        if (Resource) { Resource->FinishCompilation(); }
        Test.TestTrue(TEXT("Book shaders are ready for recording"), Resource && Resource->IsGameThreadShaderMapComplete());
#endif
    }

    // Isolated, opt-in render. The player, headset and production animation clock are never moved.
    static void RecordRest(FAutomationTestBase& Test, APlayerController& Player, APillowStarsPawn& Pawn)
    {
        auto* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!Test.TestTrue(TEXT("The authored companion and bed reference meshes are available"),
            Rig && Rig->GetSkeletalMeshAsset() && Cube && Pawn.Sphere && Pawn.TintMaterial)) { return; }

        constexpr int32 Width = 1024, Height = 640, Rate = 20;
        const bool bGradual = FParse::Param(FCommandLine::Get(), TEXT("PillowRestGradual"));
        const int32 FrameCount = (bGradual ? 132 : 31) * Rate;
        constexpr int32 RestStart = 10 * Rate, RollStart = RestStart + 14 * Rate;
        const bool bOpposite = FParse::Param(FCommandLine::Get(), TEXT("PillowRestOpposite"));
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / (bGradual ? TEXT("RestGradual") : (bOpposite ? TEXT("RestOpposite") : TEXT("Rest")));
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!Test.TestTrue(TEXT("Open companion frame stream"), Frames.IsValid())) { return; }

        // Keep the pillow and foot end fixed, including when the seat is on the opposite edge.
        const FVector Facing = bOpposite ? FVector::RightVector : -FVector::RightVector;
        const FVector Top = Pawn.GetActorLocation() + FVector(0, 0, 53);
        const FVector Seat = Top + Facing * 58.5 + FVector(6.5, 0, 0);
        const FVector Eye = Top + Facing * 290.0 + FVector(-108, 0, 104);
        const FVector Focus = Top + Facing * 26.0 + FVector(0, 0, 6);
        const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), FVector::ForwardVector, FVector(100, 68.5, 11)};
        const FPillowStarsBedOccluder Pillow{Top + FVector(-73, 0, 4), FVector::ForwardVector, FVector(22, 35, 4)};
        auto Reference = [&Pawn](UStaticMesh* Mesh, const FVector& Center, const FVector& Size, const FLinearColor& Color)
        {
            return Pawn.AddPart(Pawn.GetRootComponent(), Mesh, Center - Pawn.GetActorLocation(), Size,
                FRotator::ZeroRotator, Pawn.MakeTint(Color));
        };
        auto* Base = Reference(Cube, Top - FVector(0, 0, 37.5), FVector(192, 129, 31), FLinearColor(0.028f, 0.032f, 0.05f));
        auto* Mattress = Reference(Cube, Bed.Center, Bed.HalfExtents * 2.0, FLinearColor(0.10f, 0.135f, 0.18f));
        auto* Cushion = Reference(Pawn.Sphere, Pillow.Center, Pillow.HalfExtents * 2.0, FLinearColor(0.24f, 0.26f, 0.32f));
        Pawn.UseNightMode();
        Pawn.SetSliderValue(EPillowControl::BrightnessSlider, 0.88f);
        if (Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
        Pawn.PlaceCompanion(Seat, Facing, &Bed, &Bed, &Pillow);
        Pawn.PreferredFootDirection = FVector::ForwardVector;

        auto* Capture = NewObject<USceneCaptureComponent2D>(&Player);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->ShowFlags.SetSeparateTranslucency(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Capture->FOVAngle = 62.0f;
        Capture->RegisterComponentWithWorld(Player.GetWorld());
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        FString Trace = TEXT("seconds,transition,blink,head_x,head_y,head_z,left_x,left_y,left_z,right_x,right_y,right_z\n");
        bool bSawRoll = false;
        bool bEyesStayedClosed = true;
        const FName Blink(TEXT("Blink"));
        UPillowStarsCompanion* Actor = Pawn.Companion;
        // Keep the audience within normal conversation distance, independently of the wide camera.
        const FVector Viewer = bGradual ? Top + Facing * 164.0 + FVector(-28, 0, 90) : Eye;
        int32 ReadingFrames = 0, ReleasedFrames = 0, SideRestFrames = 0;
        if (bGradual)
        {
            PrepareBookMaterial(Test, Player);
            Pawn.ActivateCompanionPreference(EPillowControl::PaceGradual);
        }
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            if (!bGradual && Frame == Rate / 2) { Actor->RequestGesture(EPillowCompanionGesture::Greet); }
            if (!bGradual && Frame == 3 * Rate)
            {
                const TOptional<FVector> Spot = Actor->FindInvitationPoint(Eye);
                if (Test.TestTrue(TEXT("There is an open space beside the seated companion"), Spot.IsSet()))
                {
                    Actor->InvitationPoint = *Spot;
                    Actor->RequestGesture(EPillowCompanionGesture::Invite);
                }
            }
            if (!bGradual && Frame == 7 * Rate) { Actor->RequestGesture(EPillowCompanionGesture::Stretch); }
            if (!bGradual && Frame == RestStart) { Pawn.ToggleDrowsy(); }
            if (!bGradual && Frame == RollStart)
            {
                Test.TestTrue(TEXT("Side sleep precedes the turn"), !Actor->IsTransitioningPose()
                    && Actor->GetCompanionPose() == EPillowCompanionPose::Side
                    && Actor->GetBedAction() == EPillowCompanionBedAction::Sleep);
                // Skip only the long wait. The trigger, roll, rig, collision and eyelids run as in the app.
                Actor->SleepStillTime = Actor->NextSleepTurn + 0.01f;
            }
            for (int32 Substep = 0; Substep < 3; ++Substep)
            {
                Pawn.AdvanceCompanionInteraction(1.0f / (3 * Rate), Viewer, true);
                Rig->RefreshBoneTransforms();
            }
            FVector Head, Left, Right;
            if (!Rig->GetActivityAnchors(Head, Left, Right)) { break; }
            Head -= Top;
            Left -= Top;
            Right -= Top;
            const float Closed = Rig->GetMorphTarget(Blink);
            if (bGradual)
            {
                if (Rig->ActivityPose.Reading > 0.9) { ++ReadingFrames; }
                if (ReadingFrames > 0 && Actor->GetBedAction() == EPillowCompanionBedAction::Daydream
                    && Rig->ActivityPose.Reading < 0.01)
                {
                    if (Actor->GetCompanionPose() == EPillowCompanionPose::Prone) { ++ReleasedFrames; }
                    if (Actor->GetCompanionPose() == EPillowCompanionPose::Side) { ++SideRestFrames; }
                }
                bSawRoll |= ReadingFrames > 0 && Actor->IsTransitioningPose();
            }
            if (!bGradual && Frame == RollStart - 1)
            {
                const FName Middle = bOpposite ? TEXT("J_Bip_R_Middle3") : TEXT("J_Bip_L_Middle3");
                const FVector Finger = Rig->GetBoneLocation(Middle) - Top;
                Test.TestTrue(FString::Printf(TEXT("The lower hand rests below the eyes (%.1f cm toward the feet)"),
                    Finger.X - Head.X), Rig->GetBoneIndex(Middle) != INDEX_NONE && Finger.X - Head.X > 6.0);
            }
            if (!bGradual && Frame >= RollStart)
            {
                bSawRoll |= Actor->IsTransitioningPose();
                bEyesStayedClosed &= Closed > 0.94f;
            }
            Trace += FString::Printf(TEXT("%.3f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n"),
                static_cast<double>(Frame + 1) / Rate, static_cast<int32>(Actor->IsTransitioningPose()), Closed,
                Head.X, Head.Y, Head.Z, Left.X, Left.Y, Left.Z, Right.X, Right.Y, Right.Z);
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            if (Frame == Rate)
            {
                // The reference bed and backdrop are cool grey. Verify that the avatar
                // textures have loaded, even when the pose and eyelid checks succeed.
                int32 WarmPixels = 0;
                for (const FColor& Pixel : Pixels)
                {
                    WarmPixels += Pixel.R > 80 && Pixel.R > Pixel.B + 8;
                }
                Test.TestTrue(TEXT("The avatar is visible in color"), WarmPixels > 500);
            }
            Frames->Serialize(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
            if (Frames->IsError()) { break; }
        }
        const bool bComplete = Frames->Tell() == static_cast<int64>(FrameCount) * Width * Height * sizeof(FColor);
        Test.TestTrue(TEXT("Every frame and bone sample was recorded"), Frames->Close() && bComplete
            && FFileHelper::SaveStringToFile(Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        if (bGradual)
        {
            Test.TestTrue(TEXT("The autonomous reader rests her hands before rolling to sleep"),
                ReadingFrames > 32 * Rate && ReleasedFrames > 0 && ReleasedFrames < Rate && SideRestFrames > 22 * Rate
                && bSawRoll && !Actor->IsTransitioningPose()
                && Actor->GetCompanionPose() == EPillowCompanionPose::Side && Rig->GetMorphTarget(Blink) > 0.95f
                && Actor->GetBedAction() == EPillowCompanionBedAction::Sleep);
            Pawn.ActivateCompanionPreference(EPillowControl::PaceNatural);
        }
        else
        {
            Test.TestTrue(TEXT("The sleeper rolled onto her back and kept her eyes closed"), bSawRoll && bEyesStayedClosed
                && !Actor->IsTransitioningPose() && Actor->GetCompanionPose() == EPillowCompanionPose::Supine
                && Actor->GetBedAction() == EPillowCompanionBedAction::Sleep);
        }
        Capture->DestroyComponent();
        Cushion->DestroyComponent();
        Mattress->DestroyComponent();
        Base->DestroyComponent();
        Pawn.ClearCompanion();
        Pawn.EndSession();
    }

    static void RecordExpressions(FAutomationTestBase& Test, APlayerController& Player, APillowStarsPawn& Pawn, bool bWarmup)
    {
        FString Avatar = TEXT("Victoria");
        FParse::Value(FCommandLine::Get(), TEXT("PillowExpressionAvatar="), Avatar);
        const bool bReading = FParse::Param(FCommandLine::Get(), TEXT("PillowReading"));
        const bool bDialogue = FParse::Param(FCommandLine::Get(), TEXT("PillowDialogue"));
        const bool bSocial = FParse::Param(FCommandLine::Get(), TEXT("PillowSocial"));
        const bool bQuarter = bSocial && FParse::Param(FCommandLine::Get(), TEXT("PillowQuarterView"));
        const bool bIdle = FParse::Param(FCommandLine::Get(), TEXT("PillowIdle"));
        const bool bFaces = FParse::Param(FCommandLine::Get(), TEXT("PillowFaces"));
        const bool bLife = FParse::Param(FCommandLine::Get(), TEXT("PillowLife"));
        if (bLife && !Test.TestTrue(TEXT("Record the life sequence separately from the short portraits"),
            !bReading && !bDialogue && !bIdle && !bFaces)) { return; }
        const bool bTouch = !bReading && !bDialogue && !bIdle && !bLife && !bFaces && !bSocial;
        if (bReading && !Test.TestTrue(TEXT("The reading fixture uses Victoria"), Avatar == TEXT("Victoria"))) { return; }
        static const TMap<FString, EPillowControl> Choices{
            {TEXT("Victoria"), EPillowControl::AvatarVictoria}, {TEXT("Eku"), EPillowControl::AvatarEku},
            {TEXT("Lime"), EPillowControl::AvatarLime}, {TEXT("Chiffon"), EPillowControl::AvatarChiffon},
            {TEXT("Chocolat"), EPillowControl::AvatarChocolat}};
        const EPillowControl* Selected = Choices.Find(Avatar);
        if (!Test.TestTrue(TEXT("The requested portrait avatar is installed locally"),
            Selected && Pawn.AvailableAvatars.Contains(*Selected))) { return; }

        // A fixed camera keeps the hands in frame without following head reactions.
        FVector Eye = Pawn.View->GetComponentLocation();
        const FVector Seat = Eye + FVector(151, 24, -72);
        const FVector Facing = -FVector::ForwardVector;
        if (bWarmup)
        {
            Pawn.SelectCompanionAvatar(*Selected);
            Pawn.UseNightMode();
            Pawn.SetSliderValue(EPillowControl::BrightnessSlider, 0.88f);
            if (Pawn.Panel->IsVisible()) { Pawn.TogglePanel(); }
            Pawn.PlaceCompanion(Seat, Facing);
            return;
        }
        auto* Rig = Pawn.FindComponentByClass<UPillowStarsCompanionRig>();
        if (!Test.TestTrue(TEXT("The requested portrait rig loaded"), Pawn.SelectedAvatar == *Selected
            && Rig && Rig->GetSkeletalMeshAsset() && Pawn.Companion->IsPlaced())) { return; }

        constexpr int32 Width = 960, Height = 640, Rate = 20, PortraitSeconds = 14;
        const int32 FrameCount = (bLife ? 36 : bSocial ? 18 : PortraitSeconds) * Rate;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / (FString(bQuarter ? TEXT("Quarter-") : bSocial ? TEXT("Social-") : bFaces ? TEXT("Faces-") : bReading ? TEXT("Reading-") :
            (bDialogue ? TEXT("Dialogue-") : bLife ? TEXT("Life-") : bIdle ? TEXT("Idle-") : TEXT("Expressions-"))) + Avatar);
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!Test.TestTrue(TEXT("Open portrait stream"), Frames.IsValid())) { return; }

        // Reset only the simulated character after material warm-up. No settings are saved.
        UPillowStarsCompanion* Actor = Pawn.Companion;
        if (bLife)
        {
            // Ignore the number of live ticks elapsed while loading the mesh.
            // Only the greeting is prompted. The remaining time belongs to the
            // regular activity scheduler, including its quiet intervals.
            Actor->IdleRandom.Initialize(4721);
            int32 MannerSeed = 9307;
            FParse::Value(FCommandLine::Get(), TEXT("PillowLifeSeed="), MannerSeed);
            Actor->MannerRandom.Initialize(MannerSeed);
            Actor->GestureRandom.Initialize(60219);
            Actor->SleepRandom.Initialize(89621);
            Actor->ExpressionRandom.Initialize(31081);
            Actor->Breath = FPillowCompanionBreath(7731);
            Rig->ChestBreath = 0.0f;
        }
        Actor->Place(Seat, Facing, false, bReading);
        const FTransform Seated = Actor->GetComponentTransform();
        Actor->SetAutonomous(!bFaces);
        Actor->SetActivityContext({}, false, 0.5f, false, (Seat - Eye).GetSafeNormal());
        FVector Focus = Seated.TransformPosition(FVector(8, 0, bDialogue ? 64 : bLife ? 49 : bIdle ? 46 : 52));
        if (bFaces)
        {
            // Align once to the imported eyes. Keep the camera fixed through all the swaps.
            Actor->Advance(1.0f / 60.0f, Eye);
            Rig->RefreshBoneTransforms();
            const FName LeftEye(TEXT("J_Adj_L_FaceEye")), RightEye(TEXT("J_Adj_R_FaceEye"));
            if (!Test.TestTrue(TEXT("The portrait can be framed around both eyes"),
                Rig->DoesSocketExist(LeftEye) && Rig->DoesSocketExist(RightEye))) { return; }
            Focus = (Rig->GetSocketLocation(LeftEye) + Rig->GetSocketLocation(RightEye)) * 0.5 - FVector(0, 0, 1.5);
            Eye = Focus + Facing * 110.0;
        }
        UStaticMeshComponent* Book = nullptr;
        UStaticMeshComponent* Mattress = nullptr;
        if (bSocial)
        {
            Pawn.CompanionDialogue->Dismiss();
            Actor->SetPace(EPillowCompanionPace::Natural);
            Pawn.CurrentMattress = {Seat + FVector(66, 0, -10), Facing, FVector(80, 98, 10)};
            UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
            if (Cube)
            {
                Mattress = Pawn.AddPart(Pawn.GetRootComponent(), Cube, Pawn.CurrentMattress.Center - Pawn.GetActorLocation(),
                    Pawn.CurrentMattress.HalfExtents * 2.0, FRotator::ZeroRotator, Pawn.MakeTint(FLinearColor(0.06f, 0.08f, 0.12f)));
            }
            Focus = Seat + FVector(0, 0, 42);
        }
        if (bReading)
        {
            // Run the normal roll and opening off camera. Start after the hands have settled.
            if (Actor->ActivityProps)
            {
                for (USceneComponent* Child : Actor->ActivityProps->GetAttachChildren())
                {
                    Book = Cast<UStaticMeshComponent>(Child);
                    if (Book && Book->GetStaticMesh()) { break; }
                }
            }
            if (!Test.TestTrue(TEXT("The open book is available"), Book && Book->GetStaticMesh())) { return; }
            const FPillowStarsBedOccluder Bed{Seat - FVector(0, 0, 11), FVector::ForwardVector, FVector(105, 75, 11)};
            Eye = Seat + FVector(120, -45, 100);
            Actor->SetActivityContext(Bed, false, 0.5f);
            Actor->TransitionTo(Seated, EPillowCompanionPose::Prone, Bed);
            int32 VisibleFrames = 0;
            for (int32 Tick = 0; Tick < 800 && VisibleFrames < 56; ++Tick)
            {
                Actor->Advance(1.0f / 60.0f, Eye);
                Rig->RefreshBoneTransforms();
                VisibleFrames = Book->IsVisible() ? VisibleFrames + 1 : 0;
            }
            FVector Head;
            if (!Test.TestTrue(TEXT("Reading begins before recording"), VisibleFrames == 56
                && Actor->GetBedAction() == EPillowCompanionBedAction::Read && Rig->GetActivityHead(Head))) { return; }
            Focus = (Head + Book->GetComponentLocation()) * 0.5;
            Eye = Focus + FVector(91, -76, 69);
            PrepareBookMaterial(Test, Player);
            UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
            if (Cube)
            {
                Mattress = Pawn.AddPart(Pawn.GetRootComponent(), Cube, Bed.Center - Pawn.GetActorLocation(),
                    Bed.HalfExtents * 2.0, FRotator::ZeroRotator, Pawn.MakeTint(FLinearColor(0.06f, 0.08f, 0.12f)));
            }
        }
        auto* Capture = NewObject<USceneCaptureComponent2D>(&Player);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->ShowFlags.SetSeparateTranslucency(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Capture->FOVAngle = bReading ? 35.0f : (bDialogue ? 36.0f : bLife ? 53.0f : bIdle ? 51.0f : 56.0f);
        if (bDialogue || bSocial) { Capture->HiddenComponents.Add(Pawn.CompanionDialogue.Get()); }
        if (bQuarter)
        {
            const FVector Camera = Seat + FVector(-98, Avatar == TEXT("Victoria") ? -152 : 152, 62);
            Capture->SetWorldLocationAndRotation(Camera, (Focus - FVector(0, 0, 6) - Camera).Rotation());
        }
        if (bFaces)
        {
            Capture->FOVAngle = 24.0f;
            Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
            Capture->ShowOnlyComponent(Rig);
        }
        Capture->RegisterComponentWithWorld(Player.GetWorld());
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        const FName Expressions[] = {TEXT("Blink"), TEXT("CompanionSmile"), TEXT("CompanionMouthA"),
            TEXT("CompanionMouthO"), TEXT("CompanionRelax"), TEXT("CompanionJoy"), TEXT("CompanionBrow")};
        const FName Faces[] = {TEXT("CompanionSqueeze"), TEXT("CompanionOwo"), TEXT("CompanionBlank"),
            TEXT("CompanionWink"), TEXT("CompanionPuff"), TEXT("CompanionShy"), TEXT("CompanionSparkle"),
            TEXT("CompanionTear"), TEXT("CompanionTease"), TEXT("CompanionSmug"), TEXT("CompanionHeart"),
            TEXT("CompanionDizzy"), TEXT("CompanionSweat"), TEXT("CompanionCat")};
        static_assert(UE_ARRAY_COUNT(Faces) == PortraitSeconds);
        FString Trace = TEXT("seconds");
        for (const FName& Key : Expressions) { Trace += TEXT(",") + Key.ToString(); }
        if (bFaces) { Trace += TEXT(",requested_face,strength"); }
        for (const FName& Key : Faces) { Trace += TEXT(",") + Key.ToString(); }
        Trace += TEXT(",ActivityPose.Thanks,ActivityPose.Yawn");
        if (bReading) { Trace += TEXT(",ActivityPose.PageTurn,BookVisible"); }
        Trace += TEXT(",head_x,head_y,head_z,left_x,left_y,left_z,right_x,right_y,right_z");
        Trace += TEXT(",rib_pitch,rib_yaw,rib_roll,eye_pitch,eye_yaw,glance_yaw");
        if (bSocial) { Trace += TEXT(",line,wave,pat,nod,tilt,smile"); }
        if (bSocial) { Trace += TEXT(",arm,sx,sy,sz,ex,ey,ez,wx,wy,wz,fx,fy,fz,bend"); }
        const FName Shoulders[] = {TEXT("J_Bip_L_UpperArm"), TEXT("J_Bip_R_UpperArm")};
        const FName Hands[] = {TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand")};
        const FName Fingers[] = {TEXT("J_Bip_L_Index3"), TEXT("J_Bip_R_Index3")};
        if (bLife)
        {
            Trace += TEXT(",chest_breath,shoulder_breath,idle_pause,wave,stretch,dangle,invite,rest_look");
            for (const FString& Side : {FString(TEXT("left")), FString(TEXT("right"))})
            {
                for (const TCHAR* Metric : {TEXT("finger_roll"), TEXT("cuff"), TEXT("shoulder_z"),
                    TEXT("index_x"), TEXT("index_y"), TEXT("index_z")})
                {
                    Trace += TEXT(",") + Side + TEXT("_") + Metric;
                }
            }
        }
        Trace += TEXT("\n");
        double BreathLow = 1.0, BreathHigh = -1.0;
        int32 QuietFrames = 0;
        FBox IdleHead(ForceInit);
        double Wave = 0.0;
        bool bThanks = false;
        bool bYawn = false;
        bool bTap = false;
        bool bBookVisible = true;
        bool bFirstPage = false;
        bool bSecondPage = false;
        bool bReplied = false;
        bool bSettled = false;
        double Pat = 0.0, Nod = 0.0, Tilt = 0.0;
        int32 WelcomeCount = 0;
        FVector OfferedSeat = Seat;
        double PeakBend = 0.0;
        EPillowCompanionLine LastLine = EPillowCompanionLine::None;
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            const int32 FaceIndex = Frame / Rate;
            const float Beat = static_cast<float>(Frame % Rate + 1) / Rate;
            const float Strength = FMath::SmoothStep(0.1f, 0.2f, Beat) * (1.0f - FMath::SmoothStep(0.8f, 0.9f, Beat));
            if (bDialogue)
            {
                auto& Speech = *Pawn.CompanionDialogue;
                if (Frame == 0) { Speech.Open(false, EPillowCompanionPose::Seated); }
                if (Frame == 8 * Rate / 5) { Pawn.ReceiveCompanionDirective(EPillowCompanionDirective::Greet); }
                if (Frame == 9 * Rate / 2) { Speech.Respond(EPillowCompanionDirective::Sit); }
                if (Frame == 73 * Rate / 10) { Speech.Respond(EPillowCompanionDirective::ChangePose, false); }
                if (Frame == 101 * Rate / 10) { Speech.Say(FText::FromString(TEXT("慢慢放松，我陪你")), EPillowCompanionLine::WindDown); }
                Actor->SetActivityContext({}, false, 0.5f, Speech.IsConversing(), (Seat - Eye).GetSafeNormal());
            }
            if ((bTouch || bLife) && Frame == Rate / 2) { Actor->RequestGesture(EPillowCompanionGesture::Greet); }
            if (bTouch && Frame == 3 * Rate)
            {
                FVector Head, Chest;
                if (!Test.TestTrue(TEXT("The seated head accepts touch"), Actor->GetHandContactTargets(Head, Chest))) { break; }
                Actor->ReactToHandContact(true, Head + FVector(0, 2, 6));
            }
            if (bTouch && Frame == 13 * Rate / 2) { Actor->RequestGesture(EPillowCompanionGesture::Yawn); }
            if (bTouch && (Frame == 11 * Rate || Frame == 25 * Rate / 2))
            {
                FVector Head, Chest;
                if (!Test.TestTrue(TEXT("The head accepts a tap after the yawn"), Actor->GetHandContactTargets(Head, Chest))) { break; }
                Actor->ReactToHandContact(false, Head + FVector(0, 5, 1));
            }
            for (int32 Substep = 0; Substep < 3; ++Substep)
            {
                if (bSocial)
                {
                    // Only input samples are scripted. No direct animation or speech requests.
                    const double T = (Frame + Substep / 3.0) / Rate;
                    const double Approach = FMath::SmoothStep(7.8, 9.5, T) * (1.0 - FMath::SmoothStep(12.1, 13.6, T));
                    if (Actor->Social.Invitation > 0.0f) { OfferedSeat = Actor->InvitationPoint; }
                    const FVector Guest = FMath::Lerp(Eye, OfferedSeat + FVector(0, 0, 68), Approach);
                    FRotator Look = (Seat + FVector(0, 0, 66) - Guest).Rotation();
                    const double Dip = T < 10.0 ? T - 2.45 : T - 14.3;
                    if (Dip >= 0.0 && Dip <= 1.2) { Look.Pitch -= 6.0 * (1.0 - FMath::Cos(4.0 * UE_DOUBLE_PI * Dip / 1.2)); }
                    Pawn.HandInputs[1].SocialPalm.Reset();
                    if (T > 0.35 && T < 1.65)
                    {
                        Pawn.HandInputs[1].SocialPalm = Eye + FVector(35, 20 + 12 * FMath::Cos(3.5 * UE_DOUBLE_PI * (T - 0.35)), -8);
                    }
                    Pawn.AdvanceCompanionInteraction(1.0f / (3 * Rate), Guest, true, Look.Vector());
                    Rig->RefreshBoneTransforms();
                    continue;
                }
                if (bDialogue) { Actor->SetDialogueExpression(Pawn.CompanionDialogue.Get()); }
                Actor->Advance(1.0f / (3 * Rate), Eye, true);
                if (bFaces) { Actor->PreviewComicFace(FaceIndex, Strength); }
                Rig->RefreshBoneTransforms();
                if (bDialogue)
                {
                    FVector Anchor = FVector::ZeroVector;
                    const bool bTracked = Actor->GetActionAnchor(Anchor);
                    Pawn.CompanionDialogue->Advance(1.0f / (3 * Rate), Anchor, Eye, bTracked);
                }
            }
            Wave = FMath::Max(Wave, Rig->GestureWave);
            if (bDialogue)
            {
                bReplied |= Frame >= Rate && Frame < 4 * Rate && Rig->GetMorphTarget(TEXT("CompanionMouthA")) > 0.12f;
                bSettled |= Frame > 10 * Rate && Rig->GetMorphTarget(TEXT("CompanionRelax")) > 0.1f;
            }
            FVector Head, Left, Right;
            if (!Rig->GetActivityAnchors(Head, Left, Right)) { break; }
            Trace += FString::Printf(TEXT("%.3f"), static_cast<double>(Frame + 1) / Rate);
            for (const FName& Key : Expressions)
            {
                Trace += FString::Printf(TEXT(",%.4f"), Rig->GetMorphTarget(Key));
            }
            if (!bFaces)
            {
                for (const FName& Key : Faces)
                {
                    Trace += FString::Printf(TEXT(",%.4f"), Rig->GetMorphTarget(Key));
                }
            }
            else
            {
                const FName Requested = Faces[FaceIndex];
                Trace += FString::Printf(TEXT(",%s,%.4f"), *Requested.ToString(), Strength);
                float Total = 0.0f;
                for (const FName& Key : Faces)
                {
                    const float Value = Rig->GetMorphTarget(Key);
                    Total += FMath::Abs(Value);
                    Trace += FString::Printf(TEXT(",%.4f"), Value);
                }
                if (Frame % Rate == Rate / 2)
                {
                    // Rigs with no authored equivalent may select a different full-face preset.
                    const float Peak = Rig->GetSkeletalMeshAsset()->FindMorphTarget(Requested)
                        ? Rig->GetMorphTarget(Requested) : Total;
                    Test.TestTrue(Requested.ToString() + TEXT(" reaches an isolated peak"), Peak > 0.99f && Total <= 1.001f);
                }
                if (Frame % Rate == Rate - 1)
                {
                    for (const FName& Key : Expressions) { Total += FMath::Abs(Rig->GetMorphTarget(Key)); }
                    Test.TestTrue(Requested.ToString() + TEXT(" releases fully before the next portrait"), Total < 0.001f);
                }
            }
            const FPillowCompanionActivityPose& Pose = Rig->ActivityPose;
            Trace += FString::Printf(TEXT(",%.4f,%.4f"), Pose.Thanks, Pose.Yawn);
            if (bReading)
            {
                bBookVisible &= Book->IsVisible() && Actor->GetBedAction() == EPillowCompanionBedAction::Read;
                bFirstPage |= Frame < 8 * Rate && Pose.PageTurn > 0.35;
                bSecondPage |= Frame >= 8 * Rate && Pose.PageTurn > 0.35;
                Trace += FString::Printf(TEXT(",%.4f,%d"), Pose.PageTurn, static_cast<int32>(Book->IsVisible()));
            }
            bThanks |= Frame >= 3 * Rate && Frame < 13 * Rate / 2 && Pose.Thanks > 0.4;
            bYawn |= Frame >= 13 * Rate / 2 && Frame < 11 * Rate && Pose.Yawn > 0.4;
            bTap |= Frame >= 11 * Rate && Rig->GetMorphTarget(TEXT("CompanionMouthO")) > 0.09f
                && Rig->GetMorphTarget(TEXT("CompanionBrow")) > 0.10f;
            for (const FVector& WorldPosition : {Head, Left, Right})
            {
                const FVector Position = Seated.InverseTransformPosition(WorldPosition);
                Trace += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), Position.X, Position.Y, Position.Z);
            }
            if (bIdle && Frame < 5 * Rate) { IdleHead += Head; }
            Trace += FString::Printf(TEXT(",%.3f,%.3f,%.3f,%.3f,%.3f,%.3f"), Pose.Ribcage.Pitch,
                Pose.Ribcage.Yaw, Pose.Ribcage.Roll, Pose.EyeAim.Pitch, Pose.EyeAim.Yaw, Pose.Glance.Yaw);
            if (bSocial)
            {
                const auto Line = Pawn.CompanionDialogue->GetLine();
                if (Line == EPillowCompanionLine::Welcome)
                {
                    if (LastLine != Line) { ++WelcomeCount; }
                    Tilt = FMath::Max(Tilt, FMath::Abs(Pose.HeadAccent.Roll));
                }
                if (Line == EPillowCompanionLine::Nod) { Nod = FMath::Min(Nod, Pose.HeadAccent.Pitch); }
                if (Line == EPillowCompanionLine::Invitation) { Pat = FMath::Max(Pat, Pose.Invite); }
                Trace += FString::Printf(TEXT(",%d,%.4f,%.4f,%.4f,%.4f,%.4f"), static_cast<int32>(Line),
                    Rig->GestureWave, Pose.Invite, Pose.HeadAccent.Pitch, Pose.HeadAccent.Roll, Actor->DialogueFace.Smile);
                LastLine = Line;
                const int32 Side = Seated.InverseTransformPosition(Pose.InvitePoint).Y < 0.0 ? 0 : 1;
                const FVector S = Seated.InverseTransformPosition(Rig->GetBoneLocation(Shoulders[Side]));
                const FVector E = Seated.InverseTransformPosition(Rig->GetBoneLocation(
                    Side ? TEXT("J_Bip_R_LowerArm") : TEXT("J_Bip_L_LowerArm")));
                const FVector W = Seated.InverseTransformPosition(Rig->GetBoneLocation(Hands[Side]));
                const FVector F = Seated.InverseTransformPosition(Rig->GetBoneLocation(
                    Side ? TEXT("J_Bip_R_Middle1") : TEXT("J_Bip_L_Middle1")));
                const double Bend = FMath::RadiansToDegrees(FMath::Acos((W - E).GetSafeNormal() | (F - W).GetSafeNormal()));
                if (Pose.Invite > 0.9) { PeakBend = FMath::Max(PeakBend, Bend); }
                Trace += FString::Printf(TEXT(",%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f"),
                    Side, S.X, S.Y, S.Z, E.X, E.Y, E.Z, W.X, W.Y, W.Z, F.X, F.Y, F.Z, Bend);
            }
            if (bLife)
            {
                BreathLow = FMath::Min(BreathLow, static_cast<double>(Rig->ChestBreath));
                BreathHigh = FMath::Max(BreathHigh, static_cast<double>(Rig->ChestBreath));
                if (Frame >= 3 * Rate && Frame < 5 * Rate && !Actor->ActiveGesture && Actor->IdlePause > 0.0f)
                {
                    ++QuietFrames;
                }
                Trace += FString::Printf(TEXT(",%.5f,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),
                    Rig->ChestBreath, Actor->Breath.Shoulder, Actor->IdlePause, Rig->GestureWave,
                    Rig->GestureStretch, Pose.Dangle, Pose.Invite, Pose.RestLook);
                for (int32 Side = 0; Side < 2; ++Side)
                {
                    // Separate finger flexion from arm motion by measuring the
                    // distal index joint in the moving hand frame, in centimetres.
                    const FVector Shoulder = Seated.InverseTransformPosition(Rig->GetBoneLocation(Shoulders[Side]));
                    const FTransform Hand = Rig->GetSocketTransform(Hands[Side]);
                    const FVector Finger = Hand.InverseTransformPositionNoScale(Rig->GetBoneLocation(Fingers[Side]));
                    Trace += FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),
                        Pose.FingerRoll[Side], Pose.Cuff[Side], Shoulder.Z, Finger.X, Finger.Y, Finger.Z);
                }
            }
            Trace += TEXT("\n");
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            if (Frame == Rate || Frame == 8 * Rate)
            {
                int32 WarmPixels = 0;
                for (const FColor& Pixel : Pixels) { WarmPixels += Pixel.R > 80 && Pixel.R > Pixel.B + 8; }
                Test.TestTrue(TEXT("The portrait retains avatar color during the action"), WarmPixels > 500);
            }
            Frames->Serialize(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
            if (Frames->IsError()) { break; }
        }
        const bool bComplete = Frames->Tell() == static_cast<int64>(FrameCount) * Width * Height * sizeof(FColor);
        Test.TestTrue(TEXT("Every portrait frame and expression sample was recorded"), Frames->Close() && bComplete
            && FFileHelper::SaveStringToFile(Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        if (bSocial)
        {
            Test.TestTrue(TEXT("Tracked wave and double nod elicit a return wave and seat pat"), Wave > 0.88 && Pat > 0.88);
            Test.TestTrue(FString::Printf(TEXT("Hand follows the forearm through both pats (%.2f degrees)"), PeakBend),
                PeakBend > 0.0 && PeakBend < 68.0);
            Test.TestTrue(TEXT("A trailing tail excludes its side of this mattress"),
                (OfferedSeat.Y > Seat.Y) == (Avatar != TEXT("Victoria")));
            Test.TestTrue(TEXT("Settling at the offered place gets exactly one welcome"), WelcomeCount == 1 && Tilt > 3.5);
            Test.TestTrue(TEXT("A separate pair of nods gets one soft nod without sliding the seat"),
                Nod < -5.0 && Actor->GetComponentLocation().Equals(Seat, 0.01));
        }
        else if (bReading)
        {
            Test.TestTrue(TEXT("The book stays open through both page turns"), bBookVisible && bFirstPage && bSecondPage);
        }
        else if (bDialogue)
        {
            Test.TestTrue(TEXT("The greeting and quiet reply appear before the lips release"), Wave > 0.5
                && bReplied && bSettled && Rig->GetMorphTarget(TEXT("CompanionMouthA")) < 0.01f);
        }
        else if (bLife)
        {
            Test.TestTrue(TEXT("The greeting releases into a pause at the original seat"),
                Wave > 0.5 && QuietFrames >= Rate / 4 && Actor->GetComponentLocation().Equals(Seat, 0.01));
            Test.TestTrue(TEXT("The chest expands and settles during the continuous take"), BreathHigh - BreathLow > 0.6);
        }
        else if (bIdle)
        {
            Test.TestTrue(TEXT("Settling into the seat moves the head without a prompt or greeting"),
                IdleHead.IsValid && IdleHead.GetSize().Size() > 1.0 && Wave < 0.01
                && Actor->GetComponentLocation().Equals(Seat, 0.01));
        }
        else if (bTouch)
        {
            Test.TestTrue(TEXT("The greeting moves the arm and the seat stays anchored"),
                Wave > 0.5 && Actor->GetComponentLocation().Equals(Seat, 0.01) && !Actor->IsTransitioningPose());
            Test.TestTrue(TEXT("Petting the head elicited a thank-you gesture"), bThanks);
            Test.TestTrue(TEXT("A yawn followed the thank-you gesture"), bYawn);
            Test.TestTrue(TEXT("A tap raised the brows briefly and released the mouth"),
                bTap && Rig->GetMorphTarget(TEXT("CompanionMouthO")) < 0.01f);
        }
        Capture->DestroyComponent();
        if (Mattress) { Mattress->DestroyComponent(); }
        Pawn.ClearCompanion();
    }
};

namespace
{
constexpr int32 PreviewWidth = 1440;
constexpr int32 PreviewHeight = 900;
constexpr float CompanionPreviewFOV = 58.0f;

struct FCompanionPreviewComparison
{
    const APillowStarsPawn& Pawn;
    TArray<FColor>& Background;
};

bool CapturePreview(APlayerController& Player, const TCHAR* Name, bool bExpectStars = false,
    TArray<FColor>* CapturedPixels = nullptr, TOptional<FRotator> Direction = {}, TOptional<float> FieldOfView = {},
    const FCompanionPreviewComparison* Comparison = nullptr, bool bIncludeSeparateTranslucency = false,
    int32 MinimumLitPixels = 501)
{
    USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(&Player);
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->CaptureSource = SCS_FinalColorLDR;
    Capture->ShowFlags.SetSeparateTranslucency(bIncludeSeparateTranslucency);
    Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
    Capture->TextureTarget->InitCustomFormat(PreviewWidth, PreviewHeight, PF_B8G8R8A8, false);
    Capture->TextureTarget->UpdateResourceImmediate(true);

    const FMinimalViewInfo& View = Player.PlayerCameraManager->GetCameraCacheView();
    Capture->SetWorldLocationAndRotation(View.Location,
        Direction.Get(bExpectStars ? View.Rotation + FRotator(24.0, 0.0, 0.0) : View.Rotation));
    Capture->FOVAngle = FieldOfView.Get(View.FOV);
    Capture->RegisterComponentWithWorld(Player.GetWorld());
    Capture->CaptureScene();

    TArray<FColor> Pixels;
    FReadSurfaceDataFlags ReadFlags(RCM_UNorm);
    ReadFlags.SetLinearToGamma(false);
    FTextureRenderTargetResource* Resource = Capture->TextureTarget->GameThread_GetRenderTargetResource();
    const bool bRead = Resource->ReadPixels(Pixels, ReadFlags);
    bool bComparisonRead = true;
    if (bRead && Comparison)
    {
        FPillowStarsPanelTestAccess::HideCompanionInCapture(Comparison->Pawn, *Capture);
        Capture->CaptureScene();
        bComparisonRead = Resource->ReadPixels(Comparison->Background, ReadFlags)
            && Comparison->Background.Num() == Pixels.Num();
    }
    Capture->DestroyComponent();
    if (!bRead || !bComparisonRead || Pixels.Num() != PreviewWidth * PreviewHeight)
    {
        return false;
    }

    int32 LitPixels = 0;
    int32 StarsInUpperView = 0;
    for (int32 Index = 0; Index < Pixels.Num(); ++Index)
    {
        FColor& Pixel = Pixels[Index];
        Pixel.A = 255;
        LitPixels += Pixel.R > 65 || Pixel.G > 65 || Pixel.B > 65;
        StarsInUpperView += Index / PreviewWidth < PreviewHeight / 6 && Pixel.R > 65 && Pixel.G > 65;
    }

    TArray64<uint8> Png;
    FImageUtils::PNGCompressImageArray(PreviewWidth, PreviewHeight, MakeArrayView(Pixels), Png);
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
    IFileManager::Get().MakeDirectory(*Directory, true);
    const bool bSaved = FFileHelper::SaveArrayToFile(Png, *(Directory / Name));
    if (CapturedPixels)
    {
        *CapturedPixels = MoveTemp(Pixels);
    }
    return bSaved && (Comparison || (bExpectStars ? StarsInUpperView > 12 : LitPixels >= MinimumLitPixels));
}

// Opt-in only. Record the actual scene component in fixed 1/30 s steps so the preview
// does not change speed with the readback cost. Never compiled into an Android build.
bool RecordWoodlandPreview(APlayerController& Player, APillowStarsPawn& Pawn, bool bMeadow)
{
    UPillowStarsAtmosphere* Atmosphere = Pawn.FindComponentByClass<UPillowStarsAtmosphere>();
    if (!Atmosphere) { return false; }
    const FString Filename = FPaths::ProjectSavedDir() / TEXT("DesktopChecks")
        / (bMeadow ? TEXT("Fireflies.bgra") : TEXT("Embers.bgra"));
    TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*Filename));
    if (!Frames) { return false; }

    auto* Capture = NewObject<USceneCaptureComponent2D>(&Player);
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->CaptureSource = SCS_FinalColorLDR;
    Capture->ShowFlags.SetSeparateTranslucency(true);
    Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
    Capture->TextureTarget->InitCustomFormat(1152, 720, PF_B8G8R8A8, false);
    Capture->TextureTarget->UpdateResourceImmediate(true);
    Capture->SetWorldLocationAndRotation(Player.PlayerCameraManager->GetCameraLocation(),
        FRotator(bMeadow ? 0.0 : -10.0, 0.0, 0.0));
    Capture->FOVAngle = 90.0f;
    Capture->RegisterComponentWithWorld(Player.GetWorld());
    auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
    FReadSurfaceDataFlags Flags(RCM_UNorm);
    Flags.SetLinearToGamma(false);
    TArray<FColor> Frame;
    for (int32 Index = 0; Index < 240; ++Index)
    {
        Atmosphere->Advance(1.0f / 30.0f);
        Capture->CaptureScene();
        if (!Target->ReadPixels(Frame, Flags) || Frame.Num() != 1152 * 720) { break; }
        Frames->Serialize(Frame.GetData(), Frame.Num() * sizeof(FColor));
        if (Frames->IsError()) { break; }
    }
    Capture->DestroyComponent();
    const bool bComplete = Frames->Tell() == 240LL * 1152 * 720 * sizeof(FColor);
    return Frames->Close() && bComplete;
}

void CaptureWoodlandLights(FAutomationTestBase& Test, APlayerController& Player, bool bMeadow,
    TArray<FColor>& FirstFrame, bool bLater)
{
    const TCHAR* Name = bMeadow ? (bLater ? TEXT("FirefliesLater.png") : TEXT("Fireflies.png"))
        : (bLater ? TEXT("EmbersLater.png") : TEXT("Embers.png"));
    TArray<FColor> Frame;
    const FRotator View(bMeadow ? 0.0 : -10.0, 0.0, 0.0);
    Test.TestTrue(FString::Printf(TEXT("Capture sparse lights in %s"), Name),
        CapturePreview(Player, Name, false, &Frame, View, 90.0f, nullptr, true, 21));
    const auto IsLight = [bMeadow](const FColor& Pixel)
    {
        return bMeadow ? Pixel.G > 65 && Pixel.G > Pixel.R + 4 && Pixel.R > Pixel.B + 16
            : Pixel.R > 65 && Pixel.R > Pixel.G + 8 && Pixel.G > Pixel.B + 8;
    };
    int32 Lights = 0;
    int32 Appeared = 0;
    int32 Disappeared = 0;
    for (int32 Index = 0; Index < Frame.Num(); ++Index)
    {
        const bool bLight = IsLight(Frame[Index]);
        Lights += bLight;
        if (bLater && FirstFrame.IsValidIndex(Index))
        {
            const bool bWasLight = IsLight(FirstFrame[Index]);
            Appeared += bLight && !bWasLight;
            Disappeared += bWasLight && !bLight;
        }
    }
    Test.TestTrue(FString::Printf(TEXT("Distinctive light color in %s (%d pixels)"), Name, Lights), Lights > 20);
    if (bLater)
    {
        Test.TestTrue(FString::Printf(TEXT("Lights move with a fixed view in %s (+%d, -%d)"), Name, Appeared, Disappeared),
            Appeared > 5 && Disappeared > 5);
    }
    else
    {
        FirstFrame = MoveTemp(Frame);
    }
}

bool CapturePanelPreview(APlayerController& Player, const APillowStarsPawn& Pawn, const TCHAR* Name, TArray<FColor>* OutPixels = nullptr)
{
    UWidgetComponent* Widget = FPillowStarsPanelTestAccess::GetPanel(Pawn);
    Widget->TickComponent(0.0f, LEVELTICK_All, &Widget->PrimaryComponentTick);
    const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
    return CapturePreview(Player, Name, false, OutPixels, (Widget->GetComponentLocation() - Eye).Rotation(), 58.0f,
        nullptr, true);
}

int32 CountCompanionPixels(const TArray<FColor>& Pixels, const TArray<FColor>& Background,
    const FIntRect& Region = FIntRect(340, 45, 1100, 855))
{
    if (Pixels.Num() != PreviewWidth * PreviewHeight || Background.Num() != Pixels.Num())
    {
        return 0;
    }

    int32 ChangedPixels = 0;
    for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
    {
        for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
        {
            const int32 Index = Y * PreviewWidth + X;
            const FColor& Pixel = Pixels[Index];
            const FColor& Reference = Background[Index];
            ChangedPixels += FMath::Max3(FMath::Abs(Pixel.R - Reference.R), FMath::Abs(Pixel.G - Reference.G),
                FMath::Abs(Pixel.B - Reference.B)) > 7;
        }
    }
    return ChangedPixels;
}

void Tap(APlayerController& Player, const FKey& Key)
{
    Player.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
    Player.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f));
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckDesktopSession, FAutomationTestBase*, Test);

bool FCheckDesktopSession::Update()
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
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APillowStarsPawn* Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
    UWidgetComponent* Panel = Pawn ? FPillowStarsPanelTestAccess::GetPanel(*Pawn) : nullptr;
    if (!Test->TestNotNull(TEXT("Bedside panel in the active game world"), Panel))
    {
        return true;
    }

    Panel->SetTickWhenOffscreen(true);
    FAutomationTestBase* const Check = Test;
    const TSharedRef<TArray<FColor>> FirstStars = MakeShared<TArray<FColor>>();
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel, FirstStars]()
    {
        Check->TestTrue(TEXT("Starts with sparse stars"), Pawn->IsStarMode());
        Check->TestTrue(TEXT("A new session offers programs without starting sound or a countdown"),
            Panel->IsVisible() && Pawn->GetPanelPage() == EPillowPanelPage::Tonight
            && !Pawn->IsRainOn() && !Pawn->IsNoiseOn() && !Pawn->GetNightProgram()
            && !Pawn->IsControlSelected(EPillowControl::Timer));
        Check->TestTrue(TEXT("Tonight renders at startup"), CapturePanelPreview(*Player, *Pawn, TEXT("Tonight.png")));
        FPillowStarsPanelTestAccess::Click(*Pawn, Player->PlayerCameraManager->GetCameraLocation(), EPillowControl::PageScene);
        Pawn->TogglePanel();
        Check->TestTrue(TEXT("Sparse white stars render across the view"), CapturePreview(*Player, TEXT("Stars.png"), true, &FirstStars.Get()));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.6f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, FirstStars]()
    {
        TArray<FColor> LaterStars;
        Check->TestTrue(TEXT("Sparse stars remain visible over time"), CapturePreview(*Player, TEXT("StarsLater.png"), true, &LaterStars));
        int32 VisibleStarPixels = 0;
        int32 PersistentStarPixels = 0;
        int32 BrightenedStarPixels = 0;
        int32 DimmedStarPixels = 0;
        if (FirstStars->Num() == LaterStars.Num() && LaterStars.Num() == PreviewWidth * PreviewHeight)
        {
            for (int32 Index = 0; Index < PreviewWidth * PreviewHeight / 6; ++Index)
            {
                const int32 Before = (*FirstStars)[Index].R;
                const int32 After = LaterStars[Index].R;
                if (FMath::Max(Before, After) > 65)
                {
                    ++VisibleStarPixels;
                    PersistentStarPixels += FMath::Min(Before, After) > 65;
                    BrightenedStarPixels += After - Before > 2;
                    DimmedStarPixels += Before - After > 2;
                }
            }
        }
        Check->TestTrue(TEXT("Stars brighten and dim independently with the camera fixed"),
            BrightenedStarPixels > 12 && DimmedStarPixels > 12);
        Check->TestTrue(TEXT("At least 90 percent of bright star pixels remain visible during twinkle"),
            VisibleStarPixels > 12 && PersistentStarPixels * 10 >= VisibleStarPixels * 9);
        *FirstStars = MoveTemp(LaterStars);
        Tap(*Player, EKeys::C);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, FirstStars]()
    {
        Check->TestTrue(TEXT("C displays constellation guides"), Pawn->AreConstellationsVisible());
        TArray<FColor> WithGuides;
        Check->TestTrue(TEXT("The constellation sky renders"), CapturePreview(*Player, TEXT("Constellations.png"), true, &WithGuides));
        int32 GuidePixels = 0;
        if (WithGuides.Num() == FirstStars->Num())
        {
            for (int32 Index = 0; Index < WithGuides.Num(); ++Index)
            {
                GuidePixels += static_cast<int32>(WithGuides[Index].G) - (*FirstStars)[Index].G > 25;
            }
        }
        Check->TestTrue(TEXT("Constellation guides add visible light above the dark sky"), GuidePixels > 80);
        Tap(*Player, EKeys::C);
        Tap(*Player, EKeys::M);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.44f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        UStaticMeshComponent* Head = FindObjectFast<UStaticMeshComponent>(Pawn, TEXT("MeteorHead"));
        Check->TestTrue(TEXT("M shows a meteor with a position above the horizon"),
            Head && Head->IsVisible() && Head->GetRelativeLocation().Z > 0.0);
        if (Head && Head->IsVisible())
        {
            const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
            CapturePreview(*Player, TEXT("Meteor.png"), true, nullptr, (Head->GetComponentLocation() - Eye).Rotation());
        }
        Tap(*Player, EKeys::One);
        Tap(*Player, EKeys::Tab);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.85f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel]()
    {
        Check->TestFalse(TEXT("1 selects night without stars"), Pawn->IsStarMode());
        Check->TestTrue(TEXT("Tab reveals the panel on the scene page"),
            Panel->IsVisible() && Pawn->GetPanelPage() == EPillowPanelPage::Scene
            && Pawn->IsControlSelected(EPillowControl::PageScene));
        Check->TestTrue(TEXT("The revealed scene controls render"), CapturePanelPreview(*Player, *Pawn, TEXT("PanelScene.png")));
        Check->TestFalse(TEXT("The panel sleeps after its requested redraw"), Panel->IsComponentTickEnabled());
        Pawn->TogglePanel();
        Tap(*Player, EKeys::Two);
        Tap(*Player, EKeys::One);
        Check->TestFalse(TEXT("Changes while hidden do not wake the panel"), Panel->IsComponentTickEnabled());
        Pawn->TogglePanel();
        Check->TestTrue(TEXT("Reopening always requests current content"), Panel->IsComponentTickEnabled());
        const FVector2D DesiredSize = Panel->GetSlateWidget()->GetDesiredSize();
        const FVector2D DrawSize = Panel->GetDrawSize();
        Check->TestTrue(TEXT("The panel fits its draw surface"), DesiredSize.X <= DrawSize.X && DesiredSize.Y <= DrawSize.Y);
        Tap(*Player, EKeys::Two);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel]()
    {
        Check->TestTrue(TEXT("2 selects star mode"), Pawn->IsStarMode());
        using PanelTest = FPillowStarsPanelTestAccess;
        PanelTest::CheckTriggerRearm(*Check);
        const FVector Origin = Player->PlayerCameraManager->GetCameraLocation() + FVector(12.0, 12.0, -30.0);
        Check->TestTrue(TEXT("The transparent gap between the window and tab dock does not consume XR rays"),
            PanelTest::TracePassesThroughPanelGap(*Pawn, Origin));
        const FVector Away = Origin + FVector(30.0, 110.0, 0.0);
        PanelTest::Point(*Pawn, Origin, Away);
        Check->TestTrue(TEXT("A tracked ray shows its cursor before reaching the panel"), PanelTest::CursorVisible(*Pawn));
        for (const FPillowControlBounds& Bounds : PillowPanelLayout::Controls)
        {
            PanelTest::Point(*Pawn, Origin, PanelTest::Center(*Pawn, Bounds.Control));
            Check->TestEqual(TEXT("The XR ray hits controls only on the visible page"),
                Pawn->IsControlHovered(Bounds.Control), Pawn->IsControlVisible(Bounds.Control));
        }

        PanelTest::Click(*Pawn, Origin, EPillowControl::Timer);
        Check->TestTrue(TEXT("Opening timer choices keeps the current sleep timer unchanged"),
            Pawn->GetPanelPage() == EPillowPanelPage::Timer && Pawn->IsControlSelected(EPillowControl::TimerOff)
            && !Pawn->IsControlSelected(EPillowControl::PageScene));
        Check->TestTrue(TEXT("Sleep timer choices render"), CapturePanelPreview(*Player, *Pawn, TEXT("PanelTimer.png")));
        PanelTest::Click(*Pawn, Origin, EPillowControl::Timer15);
        Check->TestTrue(TEXT("Selecting 15 minutes restores the original tab"),
            Pawn->GetPanelPage() == EPillowPanelPage::Scene && Pawn->IsControlSelected(EPillowControl::Timer15));
        PanelTest::CheckCustomTimer(*Check, *Pawn, [&](const TCHAR* Name)
        {
            Check->TestTrue(TEXT("Timer settings render"), CapturePanelPreview(*Player, *Pawn, Name));
        });
        PanelTest::Click(*Pawn, Origin, EPillowControl::TimerOff);
        Check->TestTrue(TEXT("Timer can be disabled without cycling other values"),
            Pawn->GetPanelPage() == EPillowPanelPage::Scene && !Pawn->IsControlSelected(EPillowControl::Timer));
        PanelTest::Click(*Pawn, Origin, EPillowControl::PageAudio);
        Check->TestTrue(TEXT("The audio tab selects its page and hides scene actions"),
            Pawn->GetPanelPage() == EPillowPanelPage::Audio
            && Pawn->IsControlSelected(EPillowControl::PageAudio) && !Pawn->IsControlSelected(EPillowControl::PageScene)
            && Pawn->IsControlVisible(EPillowControl::Noise) && !Pawn->IsControlVisible(EPillowControl::Stars)
            && Pawn->IsControlVisible(EPillowControl::BrightnessSlider) && Pawn->IsControlVisible(EPillowControl::VolumeSlider));
        PanelTest::Point(*Pawn, Origin, PanelTest::Center(*Pawn, EPillowControl::Stars));
        Check->TestFalse(TEXT("A covered scene control cannot be hit from the audio page"), Pawn->IsControlHovered(EPillowControl::Stars));

        PanelTest::Click(*Pawn, Origin, EPillowControl::Rain);
        Check->TestTrue(TEXT("Rain is opt-in from the audio page"), Pawn->IsRainOn());
        const FVector Noise = PanelTest::Center(*Pawn, EPillowControl::Noise);
        PanelTest::Point(*Pawn, Origin, Noise, true);
        Check->TestFalse(TEXT("Pressing a button does not fire before release"), Pawn->IsNoiseOn());
        PanelTest::Point(*Pawn, Origin, Away, false, true);
        Check->TestFalse(TEXT("Releasing off the button cancels the click"), Pawn->IsNoiseOn());
        PanelTest::Point(*Pawn, Origin, Noise, true);
        PanelTest::Point(*Pawn, Origin, Noise, false, true);
        Check->TestTrue(TEXT("An XR press and release on the button toggles white noise"), Pawn->IsNoiseOn());

        const FVector Before = Panel->GetComponentLocation();
        const FVector Handle = PanelTest::Center(*Pawn, EPillowControl::Move);
        PanelTest::Point(*Pawn, Origin, Handle, true);
        Check->TestTrue(TEXT("Pressing the handle keeps the original panel position"), Panel->GetComponentLocation().Equals(Before));
        Check->TestTrue(TEXT("Grabbing the panel caches its texture and highlights only the handle"),
            Panel->GetManuallyRedraw() && Pawn->IsControlPressed(EPillowControl::Move)
            && !Pawn->IsControlHovered(EPillowControl::Move));
        const FVector Dragged = Handle + FVector(0.0, 48.0, 20.0);
        for (int32 Frame = 0; Frame < 30; ++Frame)
        {
            PanelTest::Point(*Pawn, Origin, Dragged);
        }
        PanelTest::Point(*Pawn, Origin, Dragged, false, true);
        const FVector After = Panel->GetComponentLocation();
        Check->TestTrue(TEXT("Holding the handle moves the panel along the tracked ray"), FVector::Distance(Before, After) > 28.0);
        Check->TestTrue(TEXT("Releasing the handle clears its press while retaining event-driven redraw"),
            Panel->GetManuallyRedraw() && !Pawn->IsControlPressed(EPillowControl::Move));
        PanelTest::Point(*Pawn, Origin, Away);
        Check->TestTrue(TEXT("The panel stays put once the grab has been released"), Panel->GetComponentLocation().Equals(After));
        const FVector MovedNoise = PanelTest::Center(*Pawn, EPillowControl::Noise);
        PanelTest::Point(*Pawn, Origin, MovedNoise, true);
        PanelTest::Point(*Pawn, Origin, MovedNoise, false, true);
        Check->TestFalse(TEXT("Button hits use the panel's new transform"), Pawn->IsNoiseOn());
        PanelTest::Point(*Pawn, Origin, MovedNoise, true);
        PanelTest::Point(*Pawn, Origin, MovedNoise, false, true);

        const FVector BeforeLongPress = Panel->GetComponentLocation();
        const FVector OrdinaryButton = PanelTest::Center(*Pawn, EPillowControl::Noise);
        const FTransform GripStart(FQuat::Identity, Origin);
        const FTransform TranslatedGrip(FQuat::Identity, Origin + FVector(0.0, 34.0, 10.0));
        PanelTest::Point(*Pawn, Origin, OrdinaryButton, true, false, &GripStart);
        for (int32 Frame = 0; Frame < 48; ++Frame)
        {
            PanelTest::Point(*Pawn, Origin, OrdinaryButton, false, false, &TranslatedGrip);
        }
        PanelTest::Point(*Pawn, Origin, OrdinaryButton, false, true, &TranslatedGrip);
        Check->TestTrue(TEXT("Holding a button with a tracked trigger leaves the panel in place"),
            Panel->GetComponentLocation().Equals(BeforeLongPress, 0.01));
        Check->TestFalse(TEXT("Releasing the held trigger over its original button still toggles it"), Pawn->IsNoiseOn());
        PanelTest::Click(*Pawn, Origin, EPillowControl::Noise);

        Pawn->Recenter();
        const FVector AimHandle = PanelTest::Center(*Pawn, EPillowControl::Move);
        const FVector BeforeAimGrab = Panel->GetComponentLocation();
        const FRotator AimRotation = (AimHandle - Origin).Rotation();
        const FTransform AimStart(AimRotation, Origin);
        const FTransform AimedSideways(AimRotation + FRotator(0.0, 21.0, 0.0), Origin);
        const FVector AimedTarget = Origin + AimedSideways.GetRotation().GetForwardVector() * 150.0;
        PanelTest::Point(*Pawn, Origin, AimHandle, true, false, &AimStart);
        for (int32 Frame = 0; Frame < 30; ++Frame)
        {
            PanelTest::Point(*Pawn, Origin, AimedTarget, false, false, &AimedSideways);
        }
        const FVector BeforeFallback = Panel->GetComponentLocation();
        Check->TestTrue(TEXT("Turning the aim ray while holding the handle moves the panel without moving the controller origin"),
            FVector::Distance(BeforeAimGrab, BeforeFallback) > 25.0);

        const FVector FallbackOrigin = Origin + FVector(0.0, -28.0, 12.0);
        const FTransform Fallback(AimRotation + FRotator(7.0, -17.0, 0.0), FallbackOrigin);
        const FVector FallbackTarget = FallbackOrigin + Fallback.GetRotation().GetForwardVector() * 150.0;
        PanelTest::RebaseGrab(*Pawn, Fallback);
        PanelTest::Point(*Pawn, FallbackOrigin, FallbackTarget, false, false, &Fallback);
        Check->TestTrue(TEXT("Switching to a different pose source during a grab keeps the panel in place"),
            Panel->GetComponentLocation().Equals(BeforeFallback, 0.1));

        FTransform MovedFallback = Fallback;
        const FVector FallbackShift(0.0, -22.0, 0.0);
        MovedFallback.AddToTranslation(FallbackShift);
        for (int32 Frame = 0; Frame < 24; ++Frame)
        {
            PanelTest::Point(*Pawn, FallbackOrigin + FallbackShift, FallbackTarget + FallbackShift, false, false, &MovedFallback);
        }
        const FVector AfterFallback = Panel->GetComponentLocation();
        Check->TestTrue(TEXT("The ongoing grab follows movement from the fallback pose"),
            FVector::Distance(BeforeFallback, AfterFallback) > 18.0);
        PanelTest::Point(*Pawn, FallbackOrigin + FallbackShift, FallbackTarget + FallbackShift, false, true, &MovedFallback);
        Pawn->Recenter();

        const UInputMappingContext* Mappings = LoadObject<UInputMappingContext>(
            nullptr, TEXT("/Game/PillowStars/Input/IMC_Bedside.IMC_Bedside"));
        const auto HasMapping = [Mappings](FName Key, FName Action, EInputActionValueType Type)
        {
            return Mappings && Mappings->GetMappings().ContainsByPredicate([Key, Action, Type](const FEnhancedActionKeyMapping& Mapping)
            {
                return Mapping.Key.GetFName() == Key && Mapping.Action && Mapping.Action->GetFName() == Action
                    && Mapping.Action->ValueType == Type;
            });
        };
        Check->TestTrue(TEXT("PICO 4 grip axes are bound separately for each hand"),
            HasMapping(TEXT("PICO4_Left_Grip_Axis"), TEXT("IA_LeftSqueeze"), EInputActionValueType::Axis1D)
            && HasMapping(TEXT("PICO4_Right_Grip_Axis"), TEXT("IA_RightSqueeze"), EInputActionValueType::Axis1D));
        Check->TestTrue(TEXT("PICO 4 thumbsticks are bound as independent 2D actions"),
            HasMapping(TEXT("PICO4_Left_Thumbstick_2D"), TEXT("IA_LeftPanelStick"), EInputActionValueType::Axis2D)
            && HasMapping(TEXT("PICO4_Right_Thumbstick_2D"), TEXT("IA_RightPanelStick"), EInputActionValueType::Axis2D));
        const FVector BeforeSqueeze = Panel->GetComponentLocation();
        const FVector GripTarget = PanelTest::Center(*Pawn, EPillowControl::Noise);
        PanelTest::Point(*Pawn, Origin, GripTarget, true, false, &GripStart, true);
        PanelTest::Point(*Pawn, Origin, GripTarget, false, false, &TranslatedGrip);
        PanelTest::Point(*Pawn, Origin, GripTarget, false, true, &TranslatedGrip);
        Check->TestTrue(TEXT("Squeezing the grip over a button moves the panel immediately"),
            FVector::Distance(BeforeSqueeze, Panel->GetComponentLocation()) > 5.0);
        Check->TestTrue(TEXT("Releasing squeeze over a button leaves it alone"), Pawn->IsNoiseOn());

        Pawn->Recenter();
        const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
        const FVector MoveTarget = PanelTest::Center(*Pawn, EPillowControl::Move);
        const FVector InitialScale = Panel->GetRelativeScale3D();
        const auto Distance = [Panel, Eye] { return FVector::Distance(Eye, Panel->GetComponentLocation()); };
        const double InitialDistance = Distance();
        const auto ApplyStick = [&](const FVector2D& Stick, int32 Frames)
        {
            for (int32 Frame = 0; Frame < Frames; ++Frame)
            {
                PanelTest::Point(*Pawn, Origin, MoveTarget, false, false, &GripStart, false, Stick);
            }
        };
        ApplyStick(FVector2D(1.0, 1.0), 12);
        Check->TestTrue(TEXT("Thumbstick input has no effect outside a panel grab"),
            FMath::IsNearlyEqual(Distance(), InitialDistance) && Panel->GetRelativeScale3D().Equals(InitialScale));
        PanelTest::Point(*Pawn, Origin, MoveTarget, true, false, &GripStart, true);
        ApplyStick(FVector2D(0.10, -0.10), 25);
        Check->TestTrue(TEXT("The stick center dead zone keeps the grabbed panel steady"),
            FMath::IsNearlyEqual(Distance(), InitialDistance, 0.1) && Panel->GetRelativeScale3D().Equals(InitialScale));
        ApplyStick(FVector2D(0.0, 1.0), 55);
        const double PushedDistance = Distance();
        Check->TestTrue(TEXT("Pushing the stick moves the panel farther without resizing it"),
            PushedDistance > InitialDistance + 40.0 && Panel->GetRelativeScale3D().Equals(InitialScale));
        ApplyStick(FVector2D(0.0, -1.0), 30);
        ApplyStick(FVector2D::ZeroVector, 28);
        const double PulledDistance = Distance();
        Check->TestTrue(TEXT("Pulling the stick brings the panel closer"), PulledDistance < PushedDistance - 20.0);
        ApplyStick(FVector2D(1.0, 0.0), 20);
        const double EnlargedScale = Panel->GetRelativeScale3D().X;
        Check->TestTrue(TEXT("Right enlarges the panel without changing its depth"),
            EnlargedScale > InitialScale.X * 1.20 && FMath::IsNearlyEqual(Distance(), PulledDistance, 0.1));
        ApplyStick(FVector2D(-1.0, 0.0), 18);
        Check->TestTrue(TEXT("Left shrinks the panel"), Panel->GetRelativeScale3D().X < EnlargedScale * 0.85);
        ApplyStick(FVector2D(1.0, 1.0), 260);
        Check->TestTrue(TEXT("Holding the stick respects maximum size and distance"),
            FMath::IsNearlyEqual(Distance(), 310.0, 0.1) && FMath::IsNearlyEqual(Panel->GetRelativeScale3D().X / InitialScale.X, 1.6, 0.001));
        ApplyStick(FVector2D(-1.0, -1.0), 270);
        Check->TestTrue(TEXT("Holding the stick respects minimum size and distance"),
            FMath::IsNearlyEqual(Distance(), 80.0, 0.2) && FMath::IsNearlyEqual(Panel->GetRelativeScale3D().X / InitialScale.X, 0.65, 0.001));
        PanelTest::Point(*Pawn, Origin, MoveTarget, false, true, &GripStart, false, FVector2D(-1.0, -1.0));
        const FTransform ReleasedPanel = Panel->GetComponentTransform();
        ApplyStick(FVector2D(1.0, 1.0), 25);
        Pawn->TogglePanel();
        Pawn->TogglePanel();
        Check->TestTrue(TEXT("The new size and depth persist after release and reopening"),
            Panel->GetComponentTransform().Equals(ReleasedPanel));
        PanelTest::ExpandPlaybackPanel(*Check, *Pawn);
        Check->TestTrue(TEXT("Expanding keeps the mini panel's transform"), Panel->GetComponentTransform().Equals(ReleasedPanel));
        PanelTest::Point(*Pawn, Origin, PanelTest::Center(*Pawn, EPillowControl::Noise));
        Check->TestTrue(TEXT("Button hits follow the resized panel"), Pawn->IsControlHovered(EPillowControl::Noise));
        PanelTest::CheckPanelFollow(*Check, *Pawn);

        Pawn->Recenter();
        Panel->SetRelativeScale3D(InitialScale);
        const FVector BeforeSlider = Panel->GetComponentLocation();
        const auto Brightness = EPillowControl::BrightnessSlider;
        const auto Volume = EPillowControl::VolumeSlider;
        using namespace PillowPanelLayout;
        const double BrightnessY = BrightnessSlider.Y + SliderTrackY + 3.5;
        const float VolumeBefore = Pawn->GetSliderValue(Volume);
        Check->TestTrue(TEXT("Room passthrough starts at full opacity with its color map disabled"),
            PanelTest::HasUnfilteredRoom(*Pawn, 1.0f));
        PanelTest::Point(*Pawn, Origin, PanelTest::Center(*Pawn, Brightness), true, false, &GripStart);
        Check->TestTrue(TEXT("Pressing the center of the brightness track updates it immediately"),
            FMath::IsNearlyEqual(Pawn->GetSliderValue(Brightness), 0.50f));
        Check->TestTrue(TEXT("A midrange brightness value keeps unfiltered room passthrough"),
            PanelTest::HasUnfilteredRoom(*Pawn, 0.50f));
        for (int32 Frame = 0; Frame < 48; ++Frame)
        {
            PanelTest::Point(*Pawn, Origin, PanelTest::OnPanel(*Pawn, FVector2D(-30.0, BrightnessY)), false, false,
                &TranslatedGrip, false, FVector2D(1.0, 1.0));
        }
        Check->TestTrue(TEXT("Dragging past the left edge sets zero passthrough opacity"),
            PanelTest::HasUnfilteredRoom(*Pawn, 0.0f));
        Check->TestTrue(TEXT("The brightness label reports zero at the left edge"),
            Pawn->GetBrightnessLabel().ToString().EndsWith(TEXT(" 0%")));
        const FVector BeyondRight = PanelTest::OnPanel(*Pawn, FVector2D(Size.X + 60.0, BrightnessY));
        PanelTest::Point(*Pawn, Origin, BeyondRight, false, false, &TranslatedGrip);
        PanelTest::Point(*Pawn, Origin, BeyondRight, false, true, &TranslatedGrip);
        Check->TestTrue(TEXT("Dragging past the right edge restores unfiltered full opacity"),
            PanelTest::HasUnfilteredRoom(*Pawn, 1.0f));
        Check->TestTrue(TEXT("Dragging a brightness slider leaves the panel position, size, and volume in place"),
            Panel->GetComponentLocation().Equals(BeforeSlider) && Panel->GetRelativeScale3D().Equals(InitialScale)
            && Pawn->GetSliderValue(Volume) == VolumeBefore);
        const double VolumeY = VolumeSlider.Y + SliderTrackY + 3.5;
        const FVector Mute = PanelTest::OnPanel(*Pawn, FVector2D(VolumeSlider.X + TrackInset, VolumeY));
        PanelTest::Point(*Pawn, Origin, Mute, true);
        Check->TestEqual(TEXT("Volume track can mute immediately on press"), Pawn->GetSliderValue(Volume), 0.0f);
        const double VolumeTrackWidth = VolumeSlider.Width - 2.0 * TrackInset;
        const FVector VolumeTarget = PanelTest::OnPanel(*Pawn, FVector2D(VolumeSlider.X + TrackInset + VolumeTrackWidth * 0.72, VolumeY));
        PanelTest::Point(*Pawn, Origin, VolumeTarget);
        PanelTest::Point(*Pawn, Origin, VolumeTarget, false, true);
        Check->TestTrue(TEXT("Volume drag reaches an intermediate value"),
            FMath::IsNearlyEqual(Pawn->GetSliderValue(Volume), 0.72f, UE_KINDA_SMALL_NUMBER));
        Check->TestTrue(TEXT("Volume drag preserves the current room brightness"), PanelTest::HasUnfilteredRoom(*Pawn, 1.0f));
        PanelTest::Click(*Pawn, Origin, Brightness);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        Check->TestTrue(TEXT("The updated sliders render"), CapturePreview(*Player, TEXT("Sliders.png")));
        const FVector Origin = Player->PlayerCameraManager->GetCameraLocation() + FVector(12.0, 12.0, -30.0);
        PanelTest::Click(*Pawn, Origin, EPillowControl::RainScene);
        Check->TestTrue(TEXT("Rain preset is selected"), Pawn->IsControlSelected(EPillowControl::RainScene));
        Check->TestFalse(TEXT("Rain preset hides the catalog star field"), Pawn->IsStarMode());
        Pawn->TogglePanel();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.55f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        CapturePreview(*Player, TEXT("RainScene.png"), false, nullptr, FRotator(10.0, -25.0, 0.0));
        Pawn->TogglePanel();
        PanelTest::ExpandPlaybackPanel(*Check, *Pawn);
        const FVector Origin = Player->PlayerCameraManager->GetCameraLocation() + FVector(12.0, 12.0, -30.0);
        PanelTest::Click(*Pawn, Origin, EPillowControl::MoonScene);
        Check->TestTrue(TEXT("Moon preset is selected"), Pawn->IsControlSelected(EPillowControl::MoonScene));
        Pawn->TogglePanel();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.55f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        TArray<FColor> MoonPixels;
        CapturePreview(*Player, TEXT("MoonScene.png"), false, &MoonPixels, FRotator(26.0, -14.0, 0.0));
        int32 MoonLight = 0;
        for (int32 Y = PreviewHeight / 2 - 26; Y < PreviewHeight / 2 + 26; ++Y)
        {
            for (int32 X = PreviewWidth / 2 - 26; X < PreviewWidth / 2 + 26; ++X)
            {
                const int32 Pixel = Y * PreviewWidth + X;
                MoonLight += MoonPixels.IsValidIndex(Pixel) && MoonPixels[Pixel].R > 70;
            }
        }
        Check->TestTrue(TEXT("The crescent renders softly near the center of the moon preview"), MoonLight > 30);
        Pawn->TogglePanel();
        PanelTest::ExpandPlaybackPanel(*Check, *Pawn);
        const FVector Origin = Player->PlayerCameraManager->GetCameraLocation() + FVector(12.0, 12.0, -30.0);
        PanelTest::Click(*Pawn, Origin, EPillowControl::Stars);
        Check->TestTrue(TEXT("Star preset can be restored from moon mode"), Pawn->IsStarMode());
        Check->TestTrue(TEXT("Optional ambience stays unloaded until selected"), PanelTest::RecordingsStartUnloaded(*Pawn));
        PanelTest::Click(*Pawn, Origin, EPillowControl::Ocean);
        Check->TestTrue(TEXT("Ocean ambience can be selected"), Pawn->IsControlSelected(EPillowControl::Ocean));
        PanelTest::Click(*Pawn, Origin, EPillowControl::Brook);
        Check->TestFalse(TEXT("Switching recording deselects the previous recording"), Pawn->IsControlSelected(EPillowControl::Ocean));
        Check->TestTrue(TEXT("Brook ambience can be selected"), Pawn->IsControlSelected(EPillowControl::Brook));
        PanelTest::Click(*Pawn, Origin, EPillowControl::ForestWind);
        Check->TestTrue(TEXT("The forest wind replaces the selected brook track"),
            Pawn->IsControlSelected(EPillowControl::ForestWind) && !Pawn->IsControlSelected(EPillowControl::Brook));
        PanelTest::Click(*Pawn, Origin, EPillowControl::Campfire);
        Check->TestTrue(TEXT("A campfire can replace the forest wind"),
            Pawn->IsControlSelected(EPillowControl::Campfire) && !Pawn->IsControlSelected(EPillowControl::ForestWind));
        Check->TestTrue(TEXT("All ambience controls fit the audio page"),
            CapturePanelPreview(*Player, *Pawn, TEXT("PanelAudio.png")));

        Check->TestFalse(TEXT("The companion starts disabled"), PanelTest::HasPlacedCompanion(*Pawn));
        Check->TestTrue(TEXT("Both seated companion meshes load at runtime"), PanelTest::HasAuthoredCompanion(*Pawn));
        PanelTest::Click(*Pawn, Origin, EPillowControl::PageCompanion);
        Check->TestTrue(TEXT("The companion tab exposes the default avatar and the summon action"),
            Pawn->GetPanelPage() == EPillowPanelPage::Companion
            && Pawn->IsControlSelected(EPillowControl::PageCompanion)
            && (Pawn->IsControlVisible(EPillowControl::AvatarVictoria) == Pawn->HasAvatarChoices())
            && Pawn->IsControlSelected(EPillowControl::AvatarVictoria)
            && Pawn->IsControlVisible(EPillowControl::Companion)
            && !Pawn->IsControlVisible(EPillowControl::Campfire));
        Check->TestTrue(TEXT("The companion picker renders"), CapturePanelPreview(*Player, *Pawn, TEXT("PanelCompanion.png")));
        PanelTest::CheckDefaultAvatar(*Check, *Pawn, [&]
        {
            Check->TestTrue(TEXT("The one-avatar version renders"), CapturePanelPreview(*Player, *Pawn, TEXT("PanelPublic.png")));
        });
        const auto CaptureCompanionPanel = [&](const TCHAR* Name)
        {
            Check->TestTrue(FString::Printf(TEXT("Companion panel capture %s"), Name), CapturePanelPreview(*Player, *Pawn, Name));
        };
        PanelTest::CheckCompanionPreferences(*Check, *Pawn, CaptureCompanionPanel);
        PanelTest::CheckGuestPicker(*Check, *Pawn, CaptureCompanionPanel);
        PanelTest::CheckLocalAvatars(*Check, *Pawn);
        PanelTest::CheckBedsidePlacement(*Check, *Pawn, [&]
        {
            Check->TestTrue(TEXT("The initial summon guidance renders on the panel"),
                CapturePanelPreview(*Player, *Pawn, TEXT("SummonBedside.png")));
        }, [&]
        {
            Check->TestTrue(TEXT("The physical room measurement guidance renders on the panel"),
                CapturePanelPreview(*Player, *Pawn, TEXT("MeasureBed.png")));
        });
        Pawn->ToggleCompanion();
        Check->TestTrue(TEXT("The seated preview is available for placement and occlusion checks"), PanelTest::HasPlacedCompanion(*Pawn));
        Check->TestTrue(TEXT("The interaction hint is visible after summoning"),
            CapturePanelPreview(*Player, *Pawn, TEXT("SocialHint.png")));
        Pawn->TogglePanel();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Deadline = 0.0]() mutable
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        const double Now = FPlatformTime::Seconds();
        if (Deadline == 0.0)
        {
            Deadline = Now + 3.0;
        }
        if (PanelTest::IsLoadingRecording(*Pawn) && Now < Deadline)
        {
            return false;
        }
        Check->TestTrue(TEXT("Rapid ambience changes load only the final selected recording"), PanelTest::OnlyCampfireLoaded(*Pawn));
        PanelTest::CheckAudioHandoff(*Check, *Pawn);
        return true;
    }));
    // Give asynchronous rig texture requests time to reach the scene after all five switches.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        PanelTest::CheckMixer(*Check, *Pawn, [&](const TCHAR* Name)
        {
            TArray<FColor> Pixels;
            const bool bCheckEye = FCString::Strcmp(Name, TEXT("Mixer.png")) == 0;
            const bool bRendered = CapturePanelPreview(*Player, *Pawn, Name, bCheckEye ? &Pixels : nullptr);
            Check->TestTrue(TEXT("Mixer preview renders"), bRendered);
            if (bRendered && bCheckEye)
            {
                // The default avatar sits just right of the mixer in the fixed 1440 x 900 test view.
                int32 Black = 0;
                for (int32 Y = 284; Y < 332; ++Y)
                {
                    for (int32 X = 1135; X < 1225; ++X)
                    {
                        const FColor& Pixel = Pixels[Y * PreviewWidth + X];
                        Black += FMath::Max3(Pixel.R, Pixel.G, Pixel.B) < 18;
                    }
                }
                Check->TestTrue(TEXT("No solid black eye mask after returning to Victoria"), Black < 1000);
            }
        });
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
        const FVector AwakeSeat = Eye + FVector(208.0, 45.0, -68.0);
        PanelTest::PlaceCompanionPreview(*Pawn, Eye, AwakeSeat, false);
        Check->TestTrue(TEXT("The awake model is visible and its resting mesh is hidden"), PanelTest::IsOnlyCompanionPoseVisible(*Pawn, false));
        TArray<FColor> CompanionPixels;
        TArray<FColor> Background;
        const FCompanionPreviewComparison Comparison{*Pawn, Background};
        const bool bPreviewCaptured = CapturePreview(*Player, TEXT("Companion.png"), false, &CompanionPixels,
            PanelTest::AimAtCompanion(*Pawn, Eye), CompanionPreviewFOV, &Comparison);
        Check->TestTrue(TEXT("The companion preview renders"), bPreviewCaptured && CountCompanionPixels(CompanionPixels, Background) > 500);

        const FVector Seat = Eye + FVector(208.0, 45.0, 22.0);
        TArray<FColor> NoBed;
        PanelTest::PlaceCompanionPreview(*Pawn, Eye, Seat, false);
        const FRotator Look = PanelTest::AimAtCompanion(*Pawn, Eye);
        const bool bNoBedCaptured = CapturePreview(*Player, TEXT("CompanionWithoutBed.png"), false, &NoBed, Look, {}, &Comparison);
        const int32 VisibleWithoutBed = CountCompanionPixels(NoBed, Background);
        TArray<FColor> WithBed;
        PanelTest::PlaceCompanionPreview(*Pawn, Eye, Seat, true);
        PanelTest::FitSyntheticBedToCompanion(*Pawn);
        const bool bBedCaptured = CapturePreview(*Player, TEXT("CompanionSyntheticBed.png"), false, &WithBed, Look, {}, &Comparison);
        const int32 VisibleWithBed = CountCompanionPixels(WithBed, Background);
        const FIntRect HeadRegion(460, 80, 980, PreviewHeight / 2);
        Check->TestTrue(TEXT("The synthetic bed hides part of the companion while leaving its head visible"),
            bNoBedCaptured && bBedCaptured && VisibleWithBed > 500 && VisibleWithoutBed - VisibleWithBed > VisibleWithoutBed / 20
            && CountCompanionPixels(WithBed, Background, HeadRegion) > 100);

        PanelTest::PlaceCompanionPreview(*Pawn, Eye, AwakeSeat, false);
        Pawn->TogglePanel();

        Tap(*Player, EKeys::Three);
        Tap(*Player, EKeys::Four);
        Pawn->ToggleCompanion();
        Tap(*Player, EKeys::Six);
        Tap(*Player, EKeys::Tab);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel]()
    {
        Check->TestFalse(TEXT("3 turns white noise off"), Pawn->IsNoiseOn());
        Check->TestFalse(TEXT("4 turns rain off"), Pawn->IsRainOn());
        Check->TestFalse(TEXT("Clearing the preview hides the companion"), Pawn->IsCompanionOn());
        Check->TestFalse(TEXT("Tab hides the panel"), Panel->IsVisible());
        const FString Timer = Pawn->GetTimerLabel().ToString();
        Check->TestTrue(TEXT("6 starts the 15-minute timer"), Timer.EndsWith(TEXT("15:00")) || Timer.Contains(TEXT("14:")));
        Tap(*Player, EKeys::Six);
        Tap(*Player, EKeys::Tab);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        Check->TestTrue(TEXT("Tab shows the panel again"), Panel->IsVisible());
        PanelTest::ExpandPlaybackPanel(*Check, *Pawn);
        const FString Timer = Pawn->GetTimerLabel().ToString();
        Check->TestTrue(TEXT("6 advances to the 30-minute timer"), Timer.EndsWith(TEXT("30:00")) || Timer.Contains(TEXT("29:")));
        PanelTest::TapPanelShortcut(*Pawn);
        Check->TestFalse(TEXT("The menu shortcut can dismiss the panel without a pointer"), Panel->IsVisible());
        Tap(*Player, EKeys::Three);
        Pawn->ToggleCompanion();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Panel]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        Check->TestTrue(TEXT("The bedside preview can be placed for the resting checks"), PanelTest::HasPlacedCompanion(*Pawn));
        const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
        PanelTest::PlaceCompanionPreview(*Pawn, Eye, Eye + FVector(208.0, 45.0, -68.0), false);
        const FRotator Portrait = PanelTest::AimAtCompanion(*Pawn, Eye);
        TArray<FColor> AwakePixels;
        TArray<FColor> Background;
        const FCompanionPreviewComparison Comparison{*Pawn, Background};
        const bool bAwakeCaptured = CapturePreview(*Player, TEXT("CompanionAwake.png"), false, &AwakePixels,
            Portrait, CompanionPreviewFOV, &Comparison);
        Check->TestTrue(TEXT("Opening goodnight starts with the authored awake pose"),
            !PanelTest::IsCompanionResting(*Pawn) && PanelTest::IsOnlyCompanionPoseVisible(*Pawn, false)
            && FMath::IsNearlyEqual(PanelTest::CompanionOpacity(*Pawn), 1.0f)
            && bAwakeCaptured && CountCompanionPixels(AwakePixels, Background) > 500);

        PanelTest::HoldPanelShortcut(*Pawn);
        Check->TestFalse(TEXT("Goodnight turns white noise off"), Pawn->IsNoiseOn());
        Check->TestEqual(TEXT("Goodnight clears the timer"), Pawn->GetTimerLabel().ToString(), FString(TEXT("定时")));
        Check->TestTrue(TEXT("Holding the menu shortcut enters goodnight even with the panel hidden"), Pawn->IsEnding());
        Check->TestFalse(TEXT("Goodnight hides the controls"), Panel->IsVisible());
        Check->TestFalse(TEXT("The goodnight hint waits for fade completion"), PanelTest::IsGoodnightHintVisible(*Pawn));
        const float RoomTransmission = Pawn->GetSliderValue(EPillowControl::BrightnessSlider);
        PanelTest::AdvanceHalfwayThroughGoodnightFade(*Pawn);
        TArray<FColor> RestingPixels;
        const bool bRestingCaptured = CapturePreview(*Player, TEXT("CompanionResting.png"), false, &RestingPixels,
            Portrait, CompanionPreviewFOV, &Comparison);
        const float RestingOpacity = PanelTest::CompanionOpacity(*Pawn);
        Check->TestTrue(TEXT("The companion closes its eyes while still visible during the real goodnight fade"),
            PanelTest::IsCompanionResting(*Pawn) && PanelTest::IsOnlyCompanionPoseVisible(*Pawn, true)
            && RestingOpacity > 0.0f && RestingOpacity < 1.0f
            && bRestingCaptured && CountCompanionPixels(RestingPixels, Background) > 500);
        Check->TestFalse(TEXT("The goodnight hint is still hidden halfway through the fade"), PanelTest::IsGoodnightHintVisible(*Pawn));
        PanelTest::CompleteGoodnightFade(*Pawn);
        Check->TestFalse(TEXT("Goodnight fade clears the companion"), PanelTest::HasPlacedCompanion(*Pawn));
        Check->TestFalse(TEXT("Goodnight returns the scene to night"), Pawn->IsStarMode());
        Check->TestTrue(TEXT("Goodnight keeps room transmission independent of virtual dimming"),
            PanelTest::HasUnfilteredRoom(*Pawn, RoomTransmission));
        Check->TestTrue(TEXT("The completed fade shows the headset removal hint"), PanelTest::IsGoodnightHintVisible(*Pawn));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn]()
    {
        using PanelTest = FPillowStarsPanelTestAccess;
        CapturePreview(*Player, TEXT("Goodnight.png"));
        PanelTest::CheckDoorArrivalAndDialogue(*Check, *Pawn);
        PanelTest::CheckStandingStance(*Check, *Pawn);
        Pawn->ToggleStars();
        Check->TestTrue(TEXT("Selecting a scene starts a new session"), Pawn->IsStarMode() && !Pawn->IsEnding());
        Check->TestFalse(TEXT("A new session hides the headset removal hint"), PanelTest::IsGoodnightHintVisible(*Pawn));
        PanelTest::CheckSocialBoundaries(*Check, *Pawn);
        PanelTest::ExpireTimer(*Pawn);
        Check->TestTrue(TEXT("The timer starts the same goodnight flow"), Pawn->IsEnding());
        PanelTest::CompleteGoodnightFade(*Pawn);
        Check->TestTrue(TEXT("The timer shows the same headset removal hint"), PanelTest::IsGoodnightHintVisible(*Pawn));
        PanelTest::StartNightPrograms(*Check, *Pawn);
        return true;
    }));
    // Let the widget register its render target and the asynchronous ambience reach the mixer.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.45f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Deadline = FPlatformTime::Seconds() + 60.0]()
    {
        if (FPillowStarsPanelTestAccess::IsLoadingRecording(*Pawn) && FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        int32 LastRadius = 0;
        FPillowStarsPanelTestAccess::CheckNightPrograms(*Check, *Pawn, [&](const TCHAR* Name, bool bPanel)
        {
            if (bPanel)
            {
                Check->TestTrue(TEXT("The guide controls render"), CapturePanelPreview(*Player, *Pawn, Name));
                return;
            }
            TArray<FColor> Frame;
            Check->TestTrue(FString::Printf(TEXT("Bedtime capture %s"), Name),
                CapturePreview(*Player, Name, false, &Frame, Player->PlayerCameraManager->GetCameraRotation(), 58.0f, nullptr, true));
            int32 AmberPixels = 0;
            int32 Radius = 0;
            int32 WordPixels = 0;
            for (int32 Index = 0; Index < Frame.Num(); ++Index)
            {
                const int32 X = FMath::Abs(Index % PreviewWidth - PreviewWidth / 2);
                const int32 Y = FMath::Abs(Index / PreviewWidth - PreviewHeight / 2);
                const FColor Pixel = Frame[Index];
                if (X < 145 && Y < 145 && Pixel.R > 140 && Pixel.R - Pixel.B > 30)
                {
                    ++AmberPixels;
                    Radius = FMath::Max(Radius, X);
                }
                WordPixels += X < 36 && Y < 19 && Pixel.R > 185 && Pixel.G > 155;
            }
            Check->TestTrue(FString::Printf(TEXT("Amber ring and cue word visible in %s (%d, %d)"), Name, AmberPixels, WordPixels),
                AmberPixels > 750 && WordPixels > 140);
            Check->TestTrue(TEXT("The ring expands towards exhale"), Radius > LastRadius + 6);
            LastRadius = Radius;
        });
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, Deadline = FPlatformTime::Seconds() + 60.0]()
    {
        if (FPillowStarsPanelTestAccess::IsLoadingRecording(*Pawn) && FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        FPillowStarsPanelTestAccess::CheckWindDown(*Check, *Pawn, [&]
        {
            Check->TestTrue(TEXT("The final taper renders"), CapturePanelPreview(*Player, *Pawn, TEXT("TonightWindDown.png")));
        });
        return true;
    }));
    const auto CapturePanel = [Check, Player, Pawn](const TCHAR* Name)
    {
        Check->TestTrue(FString::Printf(TEXT("Panel capture %s"), Name), CapturePanelPreview(*Player, *Pawn, Name));
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Pawn, CapturePanel]()
    {
        FPillowStarsPanelTestAccess::CheckWoodlandShelf(*Check, *Pawn, CapturePanel);
        return true;
    }));
    for (const bool bMeadow : {true, false})
    {
        const TSharedRef<TArray<FColor>> FirstFrame = MakeShared<TArray<FColor>>();
        // Panel captures can consume an entire wall-clock delay in a single game tick.
        // Give the new instance batch two actual frame submissions before reading its colors.
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([StartFrame = uint64(0)]() mutable
        {
            if (!StartFrame) { StartFrame = GFrameCounter; }
            return GFrameCounter >= StartFrame + 2;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, bMeadow, FirstFrame, Deadline = 0.0]() mutable
        {
            if (Deadline == 0.0) { Deadline = FPlatformTime::Seconds() + 10.0; }
            if (FPillowStarsPanelTestAccess::IsLoadingRecording(*Pawn) && FPlatformTime::Seconds() < Deadline)
            {
                return false;
            }
            FPillowStarsPanelTestAccess::CheckWoodlandLoop(*Check, *Pawn, bMeadow);
            CaptureWoodlandLights(*Check, *Player, bMeadow, FirstFrame.Get(), false);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.85f));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Player, Pawn, bMeadow, FirstFrame]()
        {
            CaptureWoodlandLights(*Check, *Player, bMeadow, FirstFrame.Get(), true);
            if (FParse::Param(FCommandLine::Get(), TEXT("PillowCaptureWoodland")))
            {
                Check->TestTrue(TEXT("Export eight seconds of fixed-step atmosphere"),
                    RecordWoodlandPreview(*Player, *Pawn, bMeadow));
            }
            FPillowStarsPanelTestAccess::NextWoodlandProgram(*Check, *Pawn, bMeadow);
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Pawn, CapturePanel]()
    {
        FPillowStarsPanelTestAccess::CheckQuietNight(*Check, *Pawn, CapturePanel);
        FPillowStarsPanelTestAccess::StartRoutineCheck(*Pawn);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Pawn, CapturePanel, Deadline = 0.0]() mutable
    {
        const double Now = FPlatformTime::Seconds();
        if (Deadline == 0.0) { Deadline = Now + 10.0; }
        if (FPillowStarsPanelTestAccess::IsLoadingRecording(*Pawn) && Now < Deadline) { return false; }
        FPillowStarsPanelTestAccess::CheckRoutines(*Check, *Pawn, CapturePanel);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Pawn, CapturePanel]()
    {
        FPillowStarsPanelTestAccess::CheckSettings(*Check, *Pawn, CapturePanel);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Pawn, CapturePanel]()
    {
        FPillowStarsPanelTestAccess::CheckMiniPlayback(*Check, *Pawn, CapturePanel);
        return true;
    }));
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsDesktopTest, "PillowStars.Desktop.Session",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsDesktopTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckDesktopSession(this));
    return true;
}

// Kept outside PillowStars.* so a normal regression run never writes a gigabyte of raw video.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowRestCapture, "PillowCapture.Rest",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowRestCapture::RunTest(const FString& Parameters)
{
    // Give the renderer a game frame to register the skinned mesh and its dynamic materials.
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]()
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
            auto* Player = Context.World()->GetFirstPlayerController();
            if (APillowStarsPawn* Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr)
            {
                Pawn->ToggleCompanion();
                break;
            }
        }
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
            auto* Player = Context.World()->GetFirstPlayerController();
            APillowStarsPawn* Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
            if (Pawn)
            {
                FPillowStarsPanelTestAccess::RecordRest(*this, *Player, *Pawn);
                return true;
            }
        }
        AddError(TEXT("No active Pillow Stars player for rest capture"));
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowExpressionCapture, "PillowCapture.Expressions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowExpressionCapture::RunTest(const FString& Parameters)
{
    const auto Record = [this](bool bWarmup)
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
            auto* Player = Context.World()->GetFirstPlayerController();
            if (APillowStarsPawn* Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr)
            {
                FPillowStarsPanelTestAccess::RecordExpressions(*this, *Player, *Pawn, bWarmup);
                return true;
            }
        }
        AddError(TEXT("No active Pillow Stars player for portrait capture"));
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Record]() { return Record(true); }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Record]() { return Record(false); }));
    return true;
}

#endif

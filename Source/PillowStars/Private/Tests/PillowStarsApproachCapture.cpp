#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsClothTrace.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "PillowStarsCaptureLighting.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsApproachCapture, "PillowCapture.Approach",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsApproachCapture::RunTest(const FString& Parameters)
{
    const auto Record = [this](bool bWarmup)
    {
        APillowStarsPawn* Pawn = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
            const auto* Player = Context.World()->GetFirstPlayerController();
            Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
            if (Pawn) { break; }
        }
        if (!TestNotNull(TEXT("Active Pillow Stars player"), Pawn)) { return true; }
        FString Avatar = TEXT("Victoria");
        FParse::Value(FCommandLine::Get(), TEXT("PillowApproachAvatar="), Avatar);
        const TMap<FString, EPillowControl> Choices{
            {TEXT("Victoria"), EPillowControl::AvatarVictoria}, {TEXT("Eku"), EPillowControl::AvatarEku},
            {TEXT("Lime"), EPillowControl::AvatarLime}, {TEXT("Chiffon"), EPillowControl::AvatarChiffon},
            {TEXT("Chocolat"), EPillowControl::AvatarChocolat}};
        const EPillowControl* Choice = Choices.Find(Avatar);
        if (!TestTrue(TEXT("The requested companion is installed"), Choice && Pawn->AvailableAvatars.Contains(*Choice))) { return true; }
        if (bWarmup)
        {
            Pawn->SelectCompanionAvatar(*Choice);
            Pawn->UseNightMode();
            Pawn->SetSliderValue(EPillowControl::BrightnessSlider, 0.88f);
            if (Pawn->Panel->IsVisible()) { Pawn->TogglePanel(); }
            Pawn->PlaceCompanion(Pawn->GetActorLocation() + FVector(150, 0, 50), -FVector::ForwardVector);
            return true;
        }
        auto* Rig = Pawn->FindComponentByClass<UPillowStarsCompanionRig>();
        auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!TestTrue(TEXT("Avatar and reference geometry are available"),
            Pawn->SelectedAvatar == *Choice && Rig && Rig->GetSkeletalMeshAsset() && Cube && Pawn->TintMaterial)) { return true; }
        const FName Bones[] = {TEXT("J_Bip_L_Foot"), TEXT("J_Bip_R_Foot"), TEXT("J_Bip_C_Hips"),
            TEXT("J_Bip_C_Chest"), TEXT("J_Bip_C_Head"), TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand"),
            TEXT("J_Bip_L_LowerLeg"), TEXT("J_Bip_R_LowerLeg")};
        for (const FName& Bone : Bones)
        {
            if (!TestTrue(Bone.ToString(), Rig->GetBoneIndex(Bone) != INDEX_NONE)) { return true; }
        }

        const bool bProfile = FParse::Param(FCommandLine::Get(), TEXT("PillowApproachProfile"));
        const bool bBend = FParse::Param(FCommandLine::Get(), TEXT("PillowApproachBend"));
        constexpr int32 Width = 1024, Height = 640, Rate = 30;
        const int32 FrameCount = (bBend ? 11 : 9) * Rate;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Prefix = bBend ? TEXT("ApproachBend") : TEXT("Approach");
        const FString Path = Directory / (Prefix + (bProfile ? TEXT("Profile-") : TEXT("-")) + Avatar);
        FString Trace = TEXT("seconds,phase,travel_cm,yaw_deg,sit,floor_z,left_ankle_x,left_ankle_y,left_ankle_z,")
            TEXT("right_ankle_x,right_ankle_y,right_ankle_z,hips_x,hips_y,hips_z,chest_x,chest_y,chest_z,head_x,head_y,head_z,")
            TEXT("left_wrist_x,left_wrist_y,left_wrist_z,right_wrist_x,right_wrist_y,right_wrist_z,")
            TEXT("left_knee_x,left_knee_y,left_knee_z,right_knee_x,right_knee_y,right_knee_z,")
            TEXT("left_support,left_slip_cm,right_support,right_slip_cm,bed_z");
        if (bBend) { Trace += TEXT(",route_x,route_y,speed_cm_s"); }
        FPillowStarsClothTrace Cloth(*Rig);
        if (!TestTrue(TEXT("Recorded approach bind transforms"), Cloth.Begin(Trace, Path, FrameCount))) { return true; }
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open approach frame stream"), Frames.IsValid())) { return true; }

        // Begin just beyond the doorway. Let the app compute acceleration,
        // braking, the grounded turn, the arrival sit and the residual motion.
        const FVector Ground = Pawn->GetActorLocation();
        const FVector Facing = -FVector::RightVector;
        const FVector Seat = Ground + FVector(6.5, -58.5, 53);
        const FPillowStarsBedOccluder Mattress{Ground + FVector(0, 0, 42), FVector::ForwardVector, FVector(100, 68.5, 11)};
        const FPillowStarsBedOccluder Bed{Ground + FVector(0, 0, 26.5), FVector::ForwardVector, FVector(100, 68.5, 26.5)};
        FVector Stand = FPillowStarsEntrancePath::BedsideStand(Seat, Facing, {}, 1.0);
        Stand.Z = Ground.Z;
        const FVector Start = bBend ? Ground + FVector(-147, 7, 0) : Stand - FVector(218, 0, 0);
        Pawn->ClearCompanion();
        Pawn->SetCompanionPlacement(Seat, Facing, &Bed, &Mattress, nullptr);
        auto& Arrival = Pawn->DoorArrival;
        using EPhase = APillowStarsPawn::FDoorArrival::EPhase;
        if (bBend)
        {
            // Resume from the latch stance. The calibrated hall runs down
            // one side of the bed and the seat is past its near corner.
            FPillowStarsDoorway Door{FVector::ZeroVector, -FVector::RightVector, 92.0, 210.0, false,
                Ground + FVector(-147, -105, 0)};
            Door.Threshold = Start - PillowStarsDoorway::ClosingStand(Door, 1.0);
            if (!TestTrue(TEXT("Build the approach around the mattress from the doorway"),
                Arrival.Path.Build(Door, Stand, MakeArrayView(&Bed, 1), 1.0))) { return true; }
            Arrival.Travel = Arrival.WalkStartTravel = Arrival.Path.ThresholdDistance;
            Arrival.FloorPose = FTransform(Door.Inward.Rotation(), Start);
        }
        else
        {
            Arrival.Path.Points = {Start, Stand};
            Arrival.Path.Length = FVector::Distance(Start, Stand);
            Arrival.FloorPose = FTransform(Start);
        }
        Arrival.Seat = Pawn->CurrentSeatedPose;
        Arrival.Phase = EPhase::Walk;
        if (!TestTrue(TEXT("Begin a walk from room level"), Pawn->Companion->BeginDoorEntrance(Arrival.FloorPose, Bed))) { return true; }
        Pawn->bCompanion = true;
        const FVector Focus = bBend ? Ground + FVector(-70, -60, 80)
            : Stand + (bProfile ? FVector(-26, 10, 80) : FVector(-107, 0, 80));
        const FVector Eye = bBend ? Ground + (bProfile ? FVector(308, -164, 136) : FVector(80, -390, 199))
            : Focus + (bProfile ? FVector(310, -123, 45) : FVector(65, -320, 42));
        auto* Capture = NewObject<USceneCaptureComponent2D>(Pawn);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Capture->ShowOnlyComponent(Rig);
        for (USceneComponent* Child : Rig->GetAttachChildren())
        {
            if (auto* Shadow = Cast<UStaticMeshComponent>(Child)) { Capture->ShowOnlyComponent(Shadow); }
        }
        if (!TestTrue(TEXT("Approach materials ready"), PreparePillowCaptureLighting(Rig))) { return true; }
        Capture->ShowFlags.SetSeparateTranslucency(true);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Capture->FOVAngle = 60.0f;
        Capture->RegisterComponentWithWorld(Pawn->GetWorld());
        TArray<UStaticMeshComponent*> Parts;
        const auto Box = [&](FVector Offset, FVector Size, FLinearColor Tint)
        {
            auto* Part = Pawn->AddPart(Pawn->GetRootComponent(), Cube, Offset, Size, FRotator::ZeroRotator, Pawn->MakeTint(Tint));
            Capture->ShowOnlyComponent(Part);
            Parts.Add(Part);
        };
        Box(FVector(-100, 0, -1), FVector(1300, 1000, 2), FLinearColor(0.048f, 0.041f, 0.046f));
        Box(FVector(0, 0, 15.5), FVector(191, 128, 31), FLinearColor(0.028f, 0.032f, 0.05f));
        Box(Mattress.Center - Ground - FVector(0, 0, 0.5), Mattress.HalfExtents * 2.0 - FVector(0, 0, 1), FLinearColor(0.10f, 0.135f, 0.18f));
        Box(FVector(0, 0, 52.5), FVector(198, 135, 1), FLinearColor(0.15f, 0.17f, 0.21f));
        // Narrow floor seams make planted-foot drift visible against a static reference.
        for (int32 Index = -6; Index <= 2; ++Index)
        {
            Box(FVector(Index * 40.0, -142, 0.01), FVector(0.4, 154, 0.02), FLinearColor(0.031f, 0.028f, 0.035f));
        }

        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        bool bSawTurn = false, bSawSit = false, bInFrame = true;
        bool bSlowedInBend = false, bResumed = false, bClearOfBed = true;
        int32 StableFrames = 0;
        int32 Contacts[2]{};
        double StandingHip = 0, FinalHip = 0, WorstPlant = 0;
        const double TanFov = FMath::Tan(FMath::DegreesToRadians(0.5 * Capture->FOVAngle));
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            if (Frame == Rate / 2) { Arrival.bWalking = true; }
            for (int32 Sample = 0; Sample < 2; ++Sample)
            {
                Pawn->AdvanceCompanionInteraction(1.0f / (Rate * 2), Eye, true);
                Rig->RefreshBoneTransforms();
            }
            const bool bWalk = Arrival.bWalking && Arrival.Phase == EPhase::Walk;
            const bool bTurn = Arrival.bWalking && Arrival.Phase == EPhase::FaceBed;
            const bool bSit = !Arrival.bWalking && Pawn->Companion->IsEntering() && Frame >= Rate / 2;
            const bool bSeated = !Pawn->Companion->IsEntering() && !Pawn->Companion->IsStanding();
            bSawTurn |= bTurn;
            bSawSit |= bSawTurn && bSit;
            StableFrames = bSeated ? StableFrames + 1 : 0;
            const TCHAR* Phase = bWalk ? TEXT("walk") : bTurn ? TEXT("turn") : bSit ? TEXT("sit")
                : bSeated ? TEXT("seated") : TEXT("stand");
            const double Blend = Rig->Entrance ? Rig->Entrance->Sit : (bSeated ? 1.0 : 0.0);
            Trace += FString::Printf(TEXT("%.4f,%s,%.3f,%.3f,%.4f,%.3f"), static_cast<double>(Frame + 1) / Rate,
                Phase, Arrival.Travel, Pawn->Companion->GetComponentRotation().Yaw, Blend, Ground.Z);
            for (const FName& Bone : Bones)
            {
                const FVector Point = Rig->GetBoneLocation(Bone);
                const FVector Local = Capture->GetComponentTransform().InverseTransformPosition(Point);
                bInFrame &= !Point.ContainsNaN() && Local.X > 0 && FMath::Abs(Local.Y) < Local.X * TanFov
                    && FMath::Abs(Local.Z) < Local.X * TanFov * Height / Width;
                Trace += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), Point.X, Point.Y, Point.Z);
                if (Bone == Bones[2])
                {
                    if (Frame == Rate / 2 - 1) { StandingHip = Point.Z; }
                    FinalHip = Point.Z;
                }
            }
            for (int32 Side = 0; Side < 2; ++Side)
            {
                FVector Sole, Anchor;
                int32 Pivot = INDEX_NONE;
                double Weight = 0.0, Slip = 0.0;
                if (bWalk && Rig->GetWalkFootContact(Side, Sole, Anchor, Pivot, Weight))
                {
                    Slip = FVector::Dist2D(Sole, Anchor);
                    if (Weight >= 0.98)
                    {
                        ++Contacts[Side];
                        WorstPlant = FMath::Max(WorstPlant, Slip);
                    }
                }
                Trace += FString::Printf(TEXT(",%.4f,%.3f"), Weight, Slip);
            }
            Trace += FString::Printf(TEXT(",%.3f"), Seat.Z);
            if (bBend)
            {
                const FVector Root = Arrival.FloorPose.GetLocation() - Ground;
                Trace += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), Root.X, Root.Y, Arrival.Speed);
                if (bWalk)
                {
                    const double Yaw = Arrival.FloorPose.Rotator().Yaw;
                    bSlowedInBend |= Yaw > -65.0 && Yaw < -25.0 && Arrival.Speed < 78.0;
                    bResumed |= bSlowedInBend && Yaw > -10.0 && Arrival.Speed > 80.0;
                    bClearOfBed &= FMath::Abs(Root.X) >= Bed.HalfExtents.X + 18.0
                        || FMath::Abs(Root.Y) >= Bed.HalfExtents.Y + 18.0;
                }
            }
            Cloth.AppendFrame(Trace);
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            if (Frame == Rate || Frame == FrameCount - 1)
            {
                // Compare with the same floor and bedding, excluding only the
                // rig. The color of a costume is not a visibility signal.
                Capture->HideComponent(Rig);
                Capture->CaptureScene();
                TArray<FColor> Empty;
                const bool bRead = Target->ReadPixels(Empty, Flags) && Empty.Num() == Pixels.Num();
                Capture->ClearHiddenComponents();
                if (!bRead) { break; }
                int32 LitPixels = 0;
                for (int32 I = 0; I < Pixels.Num(); ++I)
                {
                    const FColor& P = Pixels[I];
                    const FColor& B = Empty[I];
                    const int32 Difference = FMath::Max3(FMath::Abs(int32(P.R) - B.R),
                        FMath::Abs(int32(P.G) - B.G), FMath::Abs(int32(P.B) - B.B));
                    LitPixels += Difference > 12 && FMath::Max3(P.R, P.G, P.B) > 80;
                }
                AddInfo(FString::Printf(TEXT("Frame %d: %d lit avatar pixels"), Frame, LitPixels));
                TestTrue(TEXT("The avatar is visible against the floor and bed"), LitPixels > 1500);
            }
            Frames->Serialize(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
            if (Frames->IsError()) { break; }
        }
        const bool bComplete = Frames->Tell() == static_cast<int64>(FrameCount) * Width * Height * sizeof(FColor);
        TestTrue(TEXT("Every approach frame and bone sample was recorded"), Frames->Close() && bComplete
            && FFileHelper::SaveStringToFile(Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        TestTrue(TEXT("The tracked joints stay inside the fixed camera frustum"), bInFrame);
        if (bBend)
        {
            TestTrue(TEXT("Slow down around the bed and regain speed on the straight"), bSlowedInBend && bResumed);
            TestTrue(TEXT("Keep the planned body clearance throughout the turn"), bClearOfBed);
        }
        TestTrue(FString::Printf(TEXT("Both feet take support during the approach (maximum anchor error %.2f cm)"), WorstPlant),
            Contacts[0] > 2 && Contacts[1] > 2 && WorstPlant < 3.0);
        TestTrue(TEXT("Walk, turn, sit and hold on the original mattress anchor"), bSawTurn && bSawSit && StableFrames >= Rate
            && StandingHip - FinalHip > 12.0 && Pawn->Companion->GetComponentLocation().Equals(Seat, 0.1)
            && Pawn->Companion->GetForwardVector().Equals(Facing, 0.01));
        Capture->DestroyComponent();
        for (auto* Part : Parts) { Part->DestroyComponent(); }
        Pawn->ClearCompanion();
        Pawn->EndSession();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Record]() { return Record(true); }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Record]() { return Record(false); }));
    return true;
}

#endif

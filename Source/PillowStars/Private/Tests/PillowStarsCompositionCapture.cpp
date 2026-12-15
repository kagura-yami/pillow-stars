#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsCompanion.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "PillowStarsCaptureLighting.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompositionCapture, "PillowCapture.Composition",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompositionCapture::RunTest(const FString& Parameters)
{
    APillowStarsPawn* Pawn = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
        const auto* Player = Context.World()->GetFirstPlayerController();
        Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
        if (Pawn) { break; }
    }
    if (!TestNotNull(TEXT("Pillow Stars player"), Pawn)) { return false; }

    // Same bed box for the rendered mattress and the app's contact geometry.
    const FVector Origin = Pawn->GetActorLocation();
    const FVector Seat = Origin + FVector(186, 0, 53);
    const FPillowStarsBedOccluder Bed{Origin + FVector(246, 0, 26.5), -FVector::ForwardVector, FVector(70, 100, 26.5)};
    const FPillowStarsBedOccluder Mattress{Origin + FVector(246, 0, 42), -FVector::ForwardVector, FVector(70, 100, 11)};
    Pawn->UseNightMode();
    Pawn->SetSliderValue(EPillowControl::BrightnessSlider, 0.9f);
    Pawn->View->SetFieldOfView(92.0f);
    Pawn->View->SetWorldLocationAndRotation(Origin + FVector(0, 0, 120), FRotator(-6, 0, 0));
    Pawn->PlaceCompanion(Seat, Bed.Outward, &Bed, &Mattress);
    Pawn->Companion->SetAutonomous(false);
    Pawn->bFollowPanel = true;
    if (!Pawn->Panel->IsVisible()) { Pawn->TogglePanel(); }
    Pawn->SetPanelPage(EPillowPanelPage::Tonight);
    Pawn->RestorePanelSizeAndPosition();
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.6f));
    const auto Record = [this, Pawn, Seat]()
    {
        auto* Rig = Pawn->FindComponentByClass<UPillowStarsCompanionRig>();
        auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!TestTrue(TEXT("Bed, seated rig and panel available"),
            Cube && Pawn->TintMaterial && Rig && Rig->GetSkeletalMeshAsset() && Pawn->Panel->IsVisible())) { return true; }
        constexpr int32 Width = 1440, Height = 1152, Rate = 20, Count = 8 * Rate;
        if (!TestTrue(TEXT("Bedside materials ready"), PreparePillowCaptureLighting(Rig))) { return true; }
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Folder, true);
        const FString Path = Folder / TEXT("Composition");
        TUniquePtr<FArchive> Stream(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open camera stream"), Stream.IsValid())) { return true; }
        FString Trace = TEXT("seconds,brightness,eye_x,eye_y,eye_z,pitch,yaw,hfov,seat_x,seat_y,seat_z,")
            TEXT("head_x,head_y,head_z,panel_x,panel_y,panel_z,panel_pitch,panel_yaw,panel_distance_cm,head_behind_panel\n");
        auto* Capture = NewObject<USceneCaptureComponent2D>(Pawn);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->ShowFlags.SetSeparateTranslucency(true);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->FOVAngle = 92.0f;
        Capture->RegisterComponentWithWorld(Pawn->GetWorld());
        auto* Resource = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Read(RCM_UNorm);
        Read.SetLinearToGamma(false);
        TArray<FColor> Frame;
        TArray<UStaticMeshComponent*> Parts;
        TArray<FLinearColor> Colors;
        const auto Box = [&](FVector Offset, FVector Size, FLinearColor Color)
        {
            Parts.Add(Pawn->AddPart(Pawn->GetRootComponent(), Cube, Offset, Size, FRotator::ZeroRotator, Pawn->MakeTint(Color)));
            Colors.Add(Color);
        };
        Box(FVector(140, 0, -1), FVector(920, 920, 2), FLinearColor(0.048f, 0.041f, 0.046f));
        Box(FVector(246, 0, 15.5), FVector(135, 196, 31), FLinearColor(0.036f, 0.038f, 0.055f));
        Box(FVector(246, 0, 42), FVector(140, 200, 22), FLinearColor(0.10f, 0.135f, 0.18f));
        const auto SavePNG = [&](const TCHAR* Label)
        {
            for (FColor& Pixel : Frame) { Pixel.A = 255; }
            TArray64<uint8> Png;
            FImageUtils::PNGCompressImageArray(Width, Height, MakeArrayView(Frame), Png);
            TestTrue(Label, FFileHelper::SaveArrayToFile(Png, *(Path + Label + TEXT(".png"))));
        };
        bool bClear = true;
        double SideLuma = 0.0;
        Pawn->Recenter();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            // Look past the companion, then walk in an arc to one side. Hold
            // the final camera while dimming so that lighting can be compared.
            const double T = double(Index) / Rate;
            const double Turn = FMath::SmoothStep(1.0, 2.0, T) - FMath::SmoothStep(2.2, 3.4, T);
            const double Arc = 36.0 * FMath::SmoothStep(3.0, 5.0, T);
            const FVector Eye = Seat + FRotator(0, Arc, 0).RotateVector(FVector(-186, 0, 67));
            const FRotator View(-6, Arc - 19.0 * Turn, 0);
            const float Dim = static_cast<float>(FMath::SmoothStep(6.0, 7.1, T));
            if (Dim > 0.0f)
            {
                Pawn->SetSliderValue(EPillowControl::BrightnessSlider, 0.90f - Dim * 0.65f);
                for (int32 I = 0; I < Parts.Num(); ++I)
                {
                    Parts[I]->SetVectorParameterValueOnMaterials(TEXT("Tint"), FVector(Colors[I]) * (1.0 - 0.78 * Dim));
                }
            }
            Pawn->View->SetWorldLocationAndRotation(Eye, View);
            for (int32 Step = 0; Step < 3; ++Step)
            {
                Pawn->Companion->Advance(1.0f / 60.0f, Eye);
                Rig->RefreshBoneTransforms();
                Pawn->FollowPanelView(Eye, View.Quaternion(), 1.0f / 60.0f);
            }
            Pawn->Panel->TickComponent(1.0f / Rate, LEVELTICK_All, &Pawn->Panel->PrimaryComponentTick);
            const FVector Panel = Pawn->Panel->GetComponentLocation();
            const FRotator Facing = Pawn->Panel->GetComponentRotation();
            FVector Head;
            if (!Pawn->Companion->GetActionAnchor(Head)) { break; }
            const auto Hit = Pawn->TracePanel(Eye, (Head - Eye).GetSafeNormal(), false);
            const bool bBlocked = Hit.bOnPanel && Hit.Distance < FVector::Dist(Head, Eye);
            bClear &= !bBlocked;
            Trace += FString::Printf(TEXT("%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.2f,%.2f,%.2f,")
                TEXT("%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d\n"), T, Pawn->Brightness, Eye.X, Eye.Y, Eye.Z,
                View.Pitch, View.Yaw, Capture->FOVAngle, Seat.X, Seat.Y, Seat.Z, Head.X, Head.Y, Head.Z,
                Panel.X, Panel.Y, Panel.Z, Facing.Pitch, Facing.Yaw, FVector::Dist(Panel, Eye), int32(bBlocked));
            Capture->SetWorldLocationAndRotation(Eye, View);
            Capture->CaptureScene();
            if (!Resource->ReadPixels(Frame, Read) || Frame.Num() != Width * Height) { break; }
            Stream->Serialize(Frame.GetData(), Frame.Num() * sizeof(FColor));
            if (Stream->IsError()) { break; }
            const TCHAR* Label = Index == 16 ? TEXT("Front") : Index == 43 ? TEXT("Turn") :
                Index == 115 ? TEXT("Side") : Index == 155 ? TEXT("Dim") : nullptr;
            if (!Label) { continue; }
            SavePNG(Label);
            Capture->HideComponent(Pawn->Panel);
            Capture->CaptureScene();
            TArray<FColor> WithoutPanel;
            if (!Resource->ReadPixels(WithoutPanel, Read) || WithoutPanel.Num() != Frame.Num()) { break; }
            int32 Different = 0;
            for (int32 I = 0; I < Frame.Num(); ++I)
            {
                Different += FMath::Abs(int32(WithoutPanel[I].G) - Frame[I].G) > 8;
            }
            TestTrue(TEXT("Visible panel changes rendered pixels"), Different > 1000);
            Frame = MoveTemp(WithoutPanel);
            SavePNG(*(FString(Label) + TEXT("Bare")));
            // A valid skeleton can still be invisible. Compare a matched
            // empty frame so the reference mattress cannot pass for the rig.
            Capture->HideComponent(Rig);
            Capture->CaptureScene();
            TArray<FColor> Empty;
            if (!Resource->ReadPixels(Empty, Read) || Empty.Num() != Frame.Num()) { break; }
            int32 Visible = 0;
            double Luma = 0.0;
            for (int32 I = 0; I < Frame.Num(); ++I)
            {
                const FColor& Pixel = Frame[I];
                if (FMath::Abs(int32(Pixel.G) - Empty[I].G) <= 8) { continue; }
                ++Visible;
                Luma += 0.213 * Pixel.R + 0.715 * Pixel.G + 0.072 * Pixel.B;
            }
            TestTrue(TEXT("Companion renders against reference bed"), Visible > 1500);
            Luma /= FMath::Max(Visible, 1);
            TestTrue(TEXT("The subject has a lit surface, not a fallback silhouette"), Luma > (Index == 155 ? 16.0 : 54.0));
            if (Index == 115)
            {
                for (USceneComponent* Child : Rig->GetAttachChildren())
                {
                    if (auto* Patch = Cast<UStaticMeshComponent>(Child)) { Capture->HideComponent(Patch); }
                }
                Capture->CaptureScene();
                TArray<FColor> Plain;
                if (!Resource->ReadPixels(Plain, Read) || Plain.Num() != Empty.Num()) { break; }
                int32 Shadow = 0;
                for (int32 I = 0; I < Plain.Num(); ++I) { Shadow += int32(Plain[I].G) - Empty[I].G > 6; }
                AddInfo(FString::Printf(TEXT("Mattress contact shadow: %d pixels"), Shadow));
                TestTrue(TEXT("The calibrated mattress receives the shaded footprint"), Shadow > 100);
            }
            AddInfo(FString::Printf(TEXT("%s: %d panel pixels, %d avatar pixels, mean luma %.1f"), Label, Different, Visible, Luma));
            if (Index == 115) { SideLuma = Luma; }
            if (Index == 155) { TestTrue(TEXT("Avatar dims with the room at the same viewing angle"), Luma < SideLuma); }
            Capture->ClearHiddenComponents();
        }
        const bool bComplete = Stream->Tell() == int64(Count) * Width * Height * sizeof(FColor);
        TestTrue(TEXT("All composition frames recorded"), Stream->Close() && bComplete);
        TestTrue(TEXT("Tracked head remains clear of menu"), bClear);
        TestTrue(TEXT("Saved world-space camera and menu trace"), FFileHelper::SaveStringToFile(
            Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        Capture->DestroyComponent();
        for (auto* Part : Parts) { Part->DestroyComponent(); }
        Pawn->ClearCompanion();
        Pawn->EndSession();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Record));
    return true;
}

#endif

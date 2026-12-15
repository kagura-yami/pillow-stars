#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGameMode.h"
#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsEveningCapture, "PillowCapture.Evening",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsEveningCapture::RunTest(const FString& Parameters)
{
    APillowStarsPawn* Pawn = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (!Context.World() || !Context.World()->IsGameWorld()) { continue; }
        auto* Player = Context.World()->GetFirstPlayerController();
        Pawn = Player ? Cast<APillowStarsPawn>(Player->GetPawn()) : nullptr;
        if (Pawn) { break; }
    }
    if (!TestNotNull(TEXT("Game session"), Pawn)) { return false; }
    Pawn->ClearCompanion();
    Pawn->SelectScene(EPillowScene::Stars);
    Pawn->SetSliderValue(EPillowControl::BrightnessSlider, 0.90f);
    if (Pawn->Panel->IsVisible()) { Pawn->TogglePanel(); }
    if (!TestTrue(TEXT("Local rigs required"), Pawn->ApplyCompanionAvatar(EPillowControl::AvatarChiffon))) { return false; }
    const FVector Eye = Pawn->View->GetComponentLocation();
    const FVector Facing = -FVector::ForwardVector;
    const FVector Seat = Eye + FVector(241.0, 42.0, -69.0);
    const FVector Top = Seat - Facing * 58.5;
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), Facing, FVector(68.5, 103, 11)};
    const FPillowStarsBedOccluder Pillow{Top + FVector(0, 75, 4), Facing, FVector(40, 22, 4)};
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    const auto Part = [Pawn](UStaticMesh* Mesh, const FVector& Center, const FVector& Size, FLinearColor Color)
    {
        Pawn->AddPart(Pawn->GetRootComponent(), Mesh, Center - Pawn->GetActorLocation(), Size,
            FRotator::ZeroRotator, Pawn->MakeTint(Color));
    };
    Part(Cube, Top - FVector(0, 0, 49), FVector(1300, 1600, 2), FLinearColor(0.035f, 0.049f, 0.072f));
    Part(Cube, Top - FVector(0, 0, 35), FVector(129, 198, 26), FLinearColor(0.06f, 0.061f, 0.09f));
    Part(Cube, Bed.Center, Bed.HalfExtents * 2.0, FLinearColor(0.125f, 0.146f, 0.20f));
    Part(Pawn->Sphere, Pillow.Center, Pillow.HalfExtents * 2.0, FLinearColor(0.28f, 0.29f, 0.37f));
    Pawn->PlaceCompanion(Seat, Facing, &Bed, &Bed, &Pillow);
    Pawn->InviteGuest(EPillowControl::AvatarChocolat);
    if (!TestNotNull(TEXT("Distinct guest rig"), Pawn->Guest.Get())) { return false; }
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.7f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Pawn, Eye, Seat]()
    {
        auto* Host = Pawn->Companion.Get();
        auto* Visitor = Pawn->Guest.Get();
        if (!TestTrue(TEXT("Both rigs loaded"), Visitor && Host->MotionRig && Visitor->MotionRig)) { return true; }
        Pawn->Evening.Reset(67);
        constexpr int32 Width = 960, Height = 640, Rate = 20, Count = 36 * Rate;
        auto* Capture = NewObject<USceneCaptureComponent2D>(Pawn);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        const FVector Camera = Eye - FVector(101, 0, 7);
        const FVector Aim = Eye + FVector(195, 0, -34);
        Capture->SetWorldLocationAndRotation(Camera, (Aim - Camera).Rotation());
        Capture->FOVAngle = 75.0f;
        Capture->RegisterComponentWithWorld(Pawn->GetWorld());
        // Slate doesn't tick inside this frame loop. Capture the two meshes without stale widget textures.
        Capture->HideComponent(Pawn->CompanionDialogue);
        Capture->HideComponent(Pawn->GuestDialogue);
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / TEXT("Evening");
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open frame stream"), Frames.IsValid())) { return true; }
        FString Trace = TEXT("seconds,main_pitch,guest_pitch,guest_x,guest_y,guest_yaw,step,bed_action,pose\n");
        const FVector Start = Visitor->GetComponentLocation();
        double Travel = 0.0;
        int32 HostLook = -1, VisitorLook = -1;
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            for (int32 Tick = 0; Tick < 3; ++Tick)
            {
                Pawn->AdvanceCompanionInteraction(1.0f / (3 * Rate), Eye, true, FVector::ForwardVector);
                Host->MotionRig->RefreshBoneTransforms();
                Visitor->MotionRig->RefreshBoneTransforms();
            }
            const FVector Here = Visitor->GetComponentLocation();
            Travel = FMath::Max(Travel, FVector::Dist2D(Start, Here));
            const double A = Host->MotionRig->ActivityPose.Glance.Pitch;
            const double B = Visitor->MotionRig->ActivityPose.Glance.Pitch;
            if (HostLook < 0 && A > 11.0) { HostLook = Frame; }
            if (VisitorLook < 0 && B > 11.0) { VisitorLook = Frame; }
            Trace += FString::Printf(TEXT("%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d\n"),
                static_cast<double>(Frame + 1) / Rate, A, B, Here.X - Seat.X, Here.Y - Seat.Y,
                Visitor->GetComponentRotation().Yaw, int32(Pawn->GuestWalk.IsMoving()), int32(Host->GetBedAction()),
                int32(Host->GetCompanionPose()));
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            Frames->Serialize(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
            if (Frames->IsError()) { break; }
        }
        const bool bFull = Frames->Tell() == static_cast<int64>(Count) * Width * Height * sizeof(FColor);
        TestTrue(TEXT("Every frame recorded"), Frames->Close() && bFull && FFileHelper::SaveStringToFile(
            Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        TestTrue(TEXT("Both look toward the sky with staggered starts"),
            HostLook >= 0 && VisitorLook >= 0 && FMath::Abs(HostLook - VisitorLook) > Rate / 2);
        TestTrue(TEXT("Independent walk away from the occupied seat"), Travel > 54.0);
        TestTrue(TEXT("The social scene does not postpone resting"), Host->IsLyingDown());
        FVector Head;
        if (TestTrue(TEXT("Guest remains addressable"), Visitor->GetActionAnchor(Head)))
        {
            const FVector Ray = (Head - Eye).GetSafeNormal();
            TestTrue(TEXT("Aim resolves to the guest"), Pawn->TraceCompanion(Eye, Ray, 500.0).bGuest);
            Pawn->UpdatePanelRay(Eye, Ray, true, false, false, 0.016f);
            Pawn->UpdatePanelRay(Eye, Ray, false, true, false, 0.016f);
            TestTrue(TEXT("Guest greets without opening main actions"),
                Pawn->GuestDialogue->IsConversing() && !Pawn->CompanionDialogue->HasChoices());
        }
        Capture->DestroyComponent();
        Pawn->ClearCompanion();
        return true;
    }));
    return true;
}

#endif

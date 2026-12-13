#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsClothTrace.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsClothCapture, "PillowCapture.Cloth",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsClothCapture::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active game world"), World)) { return false; }
    FString Avatar = TEXT("Victoria");
    FParse::Value(FCommandLine::Get(), TEXT("PillowClothAvatar="), Avatar);
    const TArray<FString> Names{TEXT("Victoria"), TEXT("Eku"), TEXT("Lime"), TEXT("Chiffon"), TEXT("Chocolat")};
    if (!TestTrue(TEXT("Known avatar"), Names.Contains(Avatar))) { return false; }
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->SetRoomBrightness(0.88f);
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Cloth rig available"), Rig && (Avatar == TEXT("Victoria")
        || Actor->SetAvatarRig(FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar))))
    {
        Owner->Destroy();
        return false;
    }
    const bool bSide = FParse::Param(FCommandLine::Get(), TEXT("PillowClothSide"));
    const FVector Top(0, 0, 53);
    const FVector Seat = Top + FVector(6.5, -58.5, 0);
    const FVector Facing = -FVector::RightVector;
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), FVector::ForwardVector, FVector(100, 68.5, 11)};
    const FPillowStarsBedOccluder Pillow{Top + FVector(-73, 0, 4), FVector::ForwardVector, FVector(22, 35, 4)};
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    if (!TestTrue(TEXT("Bed references loaded"), Cube && Sphere && Tint)) { Owner->Destroy(); return false; }
    // Keep all reference surfaces stationary while the root pivots onto the mattress.
    const auto Surface = [&](UStaticMesh* Mesh, const FPillowStarsBedOccluder& Shape, const FLinearColor& Color)
    {
        auto* Part = NewObject<UStaticMeshComponent>(Owner);
        Part->SetAbsolute(true, true, true);
        Part->SetWorldLocation(Shape.Center);
        Part->SetWorldScale3D(Shape.HalfExtents * 0.02);
        Part->SetStaticMesh(Mesh);
        auto* Material = UMaterialInstanceDynamic::Create(Tint, Owner);
        Material->SetVectorParameterValue(TEXT("Tint"), Color);
        Part->SetMaterial(0, Material);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        return Part;
    };
    auto* Mattress = Surface(Cube, Bed, FLinearColor(.10f, .135f, .18f));
    auto* Cushion = Surface(Sphere, Pillow, FLinearColor(.24f, .26f, .32f));
    const auto Setup = [Actor, Rig, Seat, Facing, Bed, Pillow]()
    {
        Actor->Place(Seat, Facing);
        Actor->SetBedOccluder(Bed);
        Actor->SetPillowOccluder(Pillow);
        Actor->SetAutonomous(true);
        Actor->SetActivityContext(Bed, false, 0.0f);
        Actor->Advance(1.0f / 60.0f, Seat + Facing * 210.0);
        Rig->RefreshBoneTransforms();
    };
    Setup();
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.6f));
    const auto Record = [this, Owner, Actor, Rig, Mattress, Cushion, Seat, Facing, Top, Bed, Avatar, bSide, Setup]()
    {
        Setup();
        const FVector Viewer = Seat + Facing * 190.0 + FVector::UpVector * 64.0;
        constexpr int32 Width = 960, Height = 720, Rate = 30, FrameCount = 16 * Rate;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / (FString(TEXT("Cloth-")) + Avatar + (bSide ? TEXT("-Side") : TEXT("-Front")));
        FString Trace = TEXT("seconds,phase,transition,dangle,lap,caress,bed_z");
        FPillowStarsClothTrace Cloth(*Rig);
        if (!TestTrue(TEXT("Recorded cloth bind transforms"), Cloth.Begin(Trace, Path, FrameCount)))
        {
            Owner->Destroy();
            return true;
        }
        const FVector Lap = FMath::Lerp(Rig->GetBoneLocation(TEXT("J_Bip_L_UpperLeg")),
            Rig->GetBoneLocation(TEXT("J_Bip_L_LowerLeg")), 0.64) + FVector::UpVector * 16.0;
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open cloth stream"), Frames.IsValid())) { Owner->Destroy(); return true; }
        const FVector Focus = Top + FVector(0, -36, 16);
        const FVector Eye = Focus + (bSide ? FVector(-295, 0, 75) : FVector(-108, -279, 90));
        auto* Capture = NewObject<USceneCaptureComponent2D>(Owner);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Capture->ShowOnlyComponent(Rig);
        Capture->ShowOnlyComponent(Mattress);
        Capture->ShowOnlyComponent(Cushion);
        Capture->ShowFlags.SetSeparateTranslucency(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Capture->FOVAngle = 44.0f;
        Capture->RegisterComponentWithWorld(Owner->GetWorld());
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        const FTransform Rest(FQuat::Identity, Top);
        bool bSawLap = false, bSawSupine = false;
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            const double Time = (Frame + 1.0) / Rate;
            if (Frame == 6 * Rate) { Actor->TransitionTo(Rest, EPillowCompanionPose::Supine, Bed); }
            if (Frame == 12 * Rate) { Actor->TransitionTo(Rest, EPillowCompanionPose::Side, Bed); }
            for (int32 Sub = 1; Sub <= 2; ++Sub)
            {
                const double T = (2 * Frame + Sub) / (2.0 * Rate);
                const double Blend = FMath::SmoothStep(2.4, 3.1, T) * (1.0 - FMath::SmoothStep(4.95, 5.66, T));
                Actor->Advance(1.0f / (2 * Rate), FMath::Lerp(Viewer, Lap, Blend));
                Rig->RefreshBoneTransforms();
            }
            bSawLap |= Rig->GetLapSupport() > 0.9;
            const bool bMoving = Actor->IsTransitioningPose();
            bSawSupine |= Actor->GetCompanionPose() == EPillowCompanionPose::Supine && !bMoving;
            const TCHAR* Phase = Frame >= 12 * Rate ? (bMoving ? TEXT("roll") : TEXT("side"))
                : Frame >= 6 * Rate ? (bMoving ? TEXT("transfer") : TEXT("supine"))
                : Rig->GetLapSupport() > 0.0 ? TEXT("lap") : TEXT("seat");
            Trace += FString::Printf(TEXT("%.4f,%s,%d,%.4f,%.4f,%.4f,%.2f"), Time, Phase, bMoving ? 1 : 0,
                Rig->ActivityPose.Dangle, Rig->GetLapSupport(), Rig->GetCaressWeight(), Top.Z);
            Cloth.AppendFrame(Trace);
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            if (Frame == Rate)
            {
                int32 Visible = 0;
                for (const auto& P : Pixels) { Visible += P.R > 80 && P.R > P.B + 8; }
                TestTrue(TEXT("Rendered the seated model"), Visible > 500);
            }
            Frames->Serialize(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
            if (Frames->IsError()) { break; }
        }
        const bool bComplete = Frames->Tell() == static_cast<int64>(FrameCount) * Width * Height * sizeof(FColor);
        TestTrue(TEXT("Saved all frames and traces"), Frames->Close() && bComplete
            && FFileHelper::SaveStringToFile(Trace, *(Path + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        TestTrue(TEXT("Recorded lap, supine and side poses"), bSawLap && bSawSupine
            && Actor->GetCompanionPose() == EPillowCompanionPose::Side && !Actor->IsTransitioningPose());
        Capture->DestroyComponent();
        Owner->Destroy();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Record));
    return true;
}

#endif

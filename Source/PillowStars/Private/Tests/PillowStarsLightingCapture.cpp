#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "PillowStarsCaptureLighting.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsLightingCapture, "PillowCapture.Lighting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsLightingCapture::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active game world"), World)) { return false; }
    FString Avatar = TEXT("Victoria");
    FParse::Value(FCommandLine::Get(), TEXT("PillowLightAvatar="), Avatar);
    const TArray<FString> Names{TEXT("Victoria"), TEXT("Eku"), TEXT("Lime"), TEXT("Chiffon"), TEXT("Chocolat")};
    if (!TestTrue(TEXT("Known avatar"), Names.Contains(Avatar))) { return false; }
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks/Lighting") / Avatar;
    IFileManager::Get().MakeDirectory(*Directory, true);
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    if (!TestTrue(TEXT("Rig and reference surfaces"), Rig && Cube && Sphere && Tint && (Avatar == TEXT("Victoria")
        || Actor->SetAvatarRig(FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar))))
    {
        Owner->Destroy();
        return false;
    }
    const FVector Top(0, 0, 53);
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), FVector::ForwardVector, FVector(100, 68.5, 11)};
    const FPillowStarsBedOccluder Pillow{Top + FVector(-73, 0, 4), FVector::ForwardVector, FVector(22, 35, 4)};
    // Neutral, unlit references remain fixed as the avatar changes orientation.
    const auto Surface = [&](UStaticMesh* Mesh, FVector Center, FVector HalfSize, float Gray)
    {
        auto* Part = NewObject<UStaticMeshComponent>(Owner);
        Part->SetAbsolute(true, true, true);
        Part->SetWorldLocation(Center);
        Part->SetWorldScale3D(HalfSize * 0.02);
        Part->SetStaticMesh(Mesh);
        auto* Material = UMaterialInstanceDynamic::Create(Tint, Owner);
        Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Gray, Gray, Gray));
        Part->SetMaterial(0, Material);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        return Part;
    };
    auto* Mattress = Surface(Cube, Bed.Center, Bed.HalfExtents, 0.16f);
    auto* Cushion = Surface(Sphere, Pillow.Center, Pillow.HalfExtents, 0.24f);
    auto* Floor = Surface(Cube, FVector(0, 0, -2), FVector(2000, 2000, 2), 0.09f);
    const FVector Seat(0, -58.5, 53);
    Actor->Place(Seat, -FVector::RightVector);
    Actor->SetBedOccluder(Bed);
    Actor->SetPillowOccluder(Pillow);
    Actor->SetAutonomous(false);
    const float ExpectedAtlas = Avatar == TEXT("Victoria") ? 1.f : Avatar == TEXT("Eku") ? 3.f : 2.f;
    int32 EyeSurfaces = 0;
    for (int32 Index = 0; Index < Rig->GetNumMaterials(); ++Index)
    {
        auto* Slot = Cast<UMaterialInstanceDynamic>(Rig->GetMaterial(Index));
        if (!Slot) { continue; }
        const FLinearColor Response = Slot->K2_GetVectorParameterValue(TEXT("CompanionSurface"));
        if (Response.R > 0 && Response.A > 0)
        {
            ++EyeSurfaces;
            TestEqual(TEXT("Painted iris uses the correct atlas"), Response.A, ExpectedAtlas);
        }
    }
    TestTrue(TEXT("Only the iris and its dedicated highlight can use the eye response"),
        EyeSurfaces > 0 && EyeSurfaces <= (Avatar == TEXT("Victoria") ? 2 : 1));
    Actor->SetActivityContext(Bed, true, 0.0f);
    Actor->Advance(1.0f / 60.0f, Seat + FVector(0, -220, 60));
    Rig->RefreshBoneTransforms();

    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.6f));
    const auto Record = [this, Owner, Actor, Rig, Directory, Mattress, Cushion, Floor, Top, Bed, Pillow, Seat]()
    {
        if (!TestTrue(TEXT("Avatar and contact materials ready"), PreparePillowCaptureLighting(Rig)))
        {
            Owner->Destroy();
            return true;
        }
        constexpr int32 Size = 896;
        auto* Capture = NewObject<USceneCaptureComponent2D>(Owner);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Capture->ShowOnlyComponent(Rig);
        Capture->ShowOnlyComponent(Mattress);
        Capture->ShowOnlyComponent(Cushion);
        Capture->ShowOnlyComponent(Floor);
        Capture->ShowFlags.SetSeparateTranslucency(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Size, Size, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->RegisterComponentWithWorld(Owner->GetWorld());
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        const auto Shoot = [&](const TCHAR* Name, FVector Eye, FVector Aim, float Fov, bool bPair = false)
        {
            Capture->SetWorldLocationAndRotation(Eye, (Aim - Eye).Rotation());
            Capture->FOVAngle = Fov;
            // Expose exactly the same geometry with and without the live shadow meshes.
            TArray<UStaticMeshComponent*> Contacts;
            for (USceneComponent* Child : Rig->GetAttachChildren())
            {
                if (auto* Part = Cast<UStaticMeshComponent>(Child); Part && Part->IsVisible())
                {
                    Capture->ShowOnlyComponent(Part);
                    Contacts.Add(Part);
                }
            }
            if (bPair) { TestTrue(FString(Name) + TEXT(" has active contacts"), !Contacts.IsEmpty()); }
            for (int32 Pass = 0; Pass < (bPair ? 2 : 1); ++Pass)
            {
                Capture->CaptureScene();
                const FString File = FString(Name) + (Pass ? TEXT("-bare.png") : TEXT(".png"));
                if (TestTrue(File, Target->ReadPixels(Pixels, Flags) && Pixels.Num() == Size * Size))
                {
                    for (auto& Pixel : Pixels) { Pixel.A = 255; }
                    TArray64<uint8> PNG;
                    FImageUtils::PNGCompressImageArray(Size, Size, MakeArrayView(Pixels), PNG);
                    TestTrue(File, FFileHelper::SaveArrayToFile(PNG, *(Directory / File)));
                }
                for (auto* Part : Contacts) { Capture->RemoveShowOnlyComponent(Part); }
            }
        };
        const auto Settle = [&](FVector Viewer)
        {
            for (int32 Frame = 0; Frame < 42; ++Frame)
            {
                Actor->Advance(1.0f / 60.0f, Viewer);
                Rig->RefreshBoneTransforms();
            }
        };
        const auto Sit = [&](double Sign, float Brightness, float Warmth)
        {
            const FVector Point(Seat.X, Sign * Seat.Y, Seat.Z);
            const FVector Forward(0, -Sign, 0);
            Actor->SetRoomBrightness(Brightness);
            Actor->SetLightWarmth(Warmth);
            Actor->Place(Point, Forward);
            Actor->SetBedOccluder(Bed);
            Actor->SetPillowOccluder(Pillow);
            Actor->SetActivityContext(Bed, true, 0.0f);
            Settle(Point + Forward * 220.0 + FVector(0, 0, 60));
        };
        const FVector Focus = Seat + FVector(0, -7, 20);
        const FVector Front = Focus + FVector(0, -245, 38);
        Sit(1.0, 0.88f, 0.0f);
        Shoot(TEXT("Front"), Front, Focus, 36.0f);
        Shoot(TEXT("Side"), Focus + FVector(190, -122, 75), Focus, 37.0f, true);
        FVector Head;
        if (TestTrue(TEXT("Face anchor"), Rig->GetActivityHead(Head)))
        {
            Shoot(TEXT("Face"), Head + FVector(17, -97, 3), Head, 29.0f);
            Actor->SetRoomBrightness(1.0f);
            Actor->SetLightWarmth(0.46f);
            Settle(Seat + FVector(0, -220, 60));
            Shoot(TEXT("Warm"), Head + FVector(17, -97, 3), Head, 29.0f);
        }
        Sit(-1.0, 0.88f, 0.0f);
        Shoot(TEXT("Reverse"), FVector(0, -Front.Y, Front.Z), FVector(0, -Focus.Y, Focus.Z), 36.0f);
        Sit(1.0, 0.12f, -0.88f);
        Shoot(TEXT("Dim"), Front, Focus, 36.0f);
        if (Rig->GetActivityHead(Head))
        {
            Shoot(TEXT("Night"), Head + FVector(17, -97, 3), Head, 29.0f);
        }
        Actor->SetRoomBrightness(0.88f);
        Actor->SetLightWarmth(0.0f);
        Actor->Place(Top, FVector::ForwardVector, false, true);
        Actor->SetBedOccluder(Bed);
        Actor->SetPillowOccluder(Pillow);
        Actor->SetActivityContext(Bed, true, 0.0f);
        const FVector Above = Top + FVector(55, -218, 166);
        Settle(Above);
        Shoot(TEXT("Rest"), Above, Top + FVector(0, 0, 12), 42.0f, true);
        const FVector Stand(160, -90, 0);
        if (TestTrue(TEXT("Standing rig"), Actor->BeginDoorEntrance(FTransform(Stand), Bed)))
        {
            Actor->FinishEntranceStanding();
            Settle(Stand + FVector(225, -64, 120));
            Shoot(TEXT("Feet"), Stand + FVector(99, -74, 55), Stand + FVector(3, 0, 8), 33.0f, true);
        }
        Capture->DestroyComponent();
        Owner->Destroy();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Record));
    return true;
}
#endif

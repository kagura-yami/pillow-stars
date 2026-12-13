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
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsContactCapture, "PillowCapture.Contact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsContactCapture::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active game world"), World)) { return false; }
    FString Avatar = TEXT("Victoria");
    FParse::Value(FCommandLine::Get(), TEXT("PillowContactAvatar="), Avatar);
    const TArray<FString> Names{TEXT("Victoria"), TEXT("Eku"), TEXT("Lime"), TEXT("Chiffon"), TEXT("Chocolat")};
    if (!TestTrue(TEXT("Known avatar"), Names.Contains(Avatar))) { return false; }
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->SetRoomBrightness(0.88f);
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Contact rig available"), Rig && (Avatar == TEXT("Victoria")
        || Actor->SetAvatarRig(FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar))))
    {
        Owner->Destroy();
        return false;
    }
    const FVector Seat(0, 0, 53);
    Actor->Place(Seat, FVector::ForwardVector);
    Actor->SetAutonomous(false);
    Actor->SetActivityContext({}, true, 0.0f);
    Actor->Advance(1.0f / 60.0f, Seat + FVector(150, 0, 65));
    Rig->RefreshBoneTransforms();

    auto* Bed = NewObject<UStaticMeshComponent>(Owner);
    Bed->SetupAttachment(Actor);
    Bed->SetRelativeLocation(FVector(-75, 0, -12));
    Bed->SetRelativeScale3D(FVector(1.76, 1.40, 0.24));
    Bed->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    auto* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    if (!TestNotNull(TEXT("Bed material"), Tint)) { Owner->Destroy(); return false; }
    auto* Cover = UMaterialInstanceDynamic::Create(Tint, Owner);
    Cover->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.10f, .135f, .18f));
    Bed->SetMaterial(0, Cover);
    Bed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bed->RegisterComponent();

    // Warm up the imported rig and masked materials before advancing the fixed clock.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.6f));
    const auto Record = [this, Owner, Actor, Rig, Bed, Seat, Avatar]()
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetAutonomous(false);
        Actor->SetActivityContext({}, true, 0.0f);
        Actor->Advance(1.0f / 60.0f, Seat + FVector(150, 0, 65));
        Rig->RefreshBoneTransforms();
        FVector Skull, Torso;
        if (!TestTrue(TEXT("Resting contact anchors"), Actor->GetHandContactTargets(Skull, Torso)))
        {
            Owner->Destroy();
            return true;
        }
        const FName Bones[] = {TEXT("J_Bip_C_Head"), TEXT("J_Bip_C_Neck"), TEXT("J_Bip_C_Chest"),
            TEXT("J_Bip_C_Hips"), TEXT("J_Bip_L_UpperLeg"), TEXT("J_Bip_L_LowerLeg")};
        for (const auto& Bone : Bones)
        {
            if (!TestTrue(Bone.ToString(), Rig->GetBoneIndex(Bone) != INDEX_NONE)) { Owner->Destroy(); return true; }
        }
        const auto Joint = [&](int32 Index) { return Rig->GetBoneLocation(Bones[Index]); };
        const FVector Lap = FMath::Lerp(Joint(4), Joint(5), .64);
        const FVector Hip = Joint(3);
        const FVector RestHead = Joint(0);
        const FVector RestChest = Joint(2);
        const FVector Far = Skull + FVector(75, -4, 0);
        constexpr int32 Width = 768, Height = 704, Rate = 30, FrameCount = 14 * Rate;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / (FString(TEXT("Contact-")) + Avatar);
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open contact stream"), Frames.IsValid())) { Owner->Destroy(); return true; }
        const FVector Focus = Seat + FVector(12, 0, 39);
        const FVector Eye = Focus + FVector(116, -244, 34);
        auto* Capture = NewObject<USceneCaptureComponent2D>(Owner);
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        Capture->ShowOnlyComponent(Rig);
        Capture->ShowOnlyComponent(Bed);
        Capture->ShowFlags.SetSeparateTranslucency(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
        Capture->TextureTarget->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
        Capture->TextureTarget->UpdateResourceImmediate(true);
        Capture->SetWorldLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Capture->FOVAngle = 29.0f;
        Capture->RegisterComponentWithWorld(Owner->GetWorld());
        auto* Target = Capture->TextureTarget->GameThread_GetRenderTargetResource();
        FReadSurfaceDataFlags Flags(RCM_UNorm);
        Flags.SetLinearToGamma(false);
        TArray<FColor> Pixels;
        FString Trace = TEXT("seconds,phase,head_x,head_y,head_z,neck_x,neck_y,neck_z,chest_x,chest_y,chest_z,")
            TEXT("hips_x,hips_y,hips_z,skull_x,skull_y,skull_z,viewer_x,viewer_y,viewer_z,palm_x,palm_y,palm_z,")
            TEXT("rest_head_x,rest_head_y,rest_head_z,rest_chest_x,rest_chest_y,rest_chest_z,")
            TEXT("rest_skull_x,rest_skull_y,rest_skull_z,lap_x,lap_y,lap_z,probe_u,probe_v,head_deg,chest_deg\n");
        const FQuat RestHeadRotation = Rig->GetBoneQuaternion(Bones[0]);
        const FQuat RestChestRotation = Rig->GetBoneQuaternion(Bones[2]);
        const double Focal = 0.5 * Width / FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle * 0.5));
        bool bStable = true;
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            FVector Viewer = Far, Palm = FVector::ZeroVector;
            bool bHand = false;
            const TCHAR* Phase = TEXT("cheek");
            for (int32 Substep = 1; Substep <= 2; ++Substep)
            {
                const double T = (Frame * 2 + Substep) / (Rate * 2.0);
                const auto Pulse = [T](double Start, double Peak, double Hold, double End)
                {
                    return FMath::SmoothStep(Start, Peak, T) * (1.0 - FMath::SmoothStep(Hold, End, T));
                };
                // All paths use the original landmarks, never the displaced pose.
                Viewer = Far;
                Palm = FVector::ZeroVector;
                if (T <= 4.25)
                {
                    const double Rub = Pulse(1.25, 1.65, 2.95, 3.35) * FMath::Sin((T - 1.45) * 6.0);
                    Viewer = FMath::Lerp(Far, Skull + FVector(16, -5 + 3.5 * Rub, Rub),
                        Pulse(.40, 1.70, 3.10, 4.20));
                }
                else if (T <= 7.75)
                {
                    bHand = true;
                    Phase = T < 6.0 ? TEXT("palm") : TEXT("crown");
                    const double Angle = FMath::SmoothStep(5.55, 6.58, T) * UE_DOUBLE_HALF_PI;
                    const double Radius = 30.0 - 14.5 * Pulse(4.35, 5.00, 7.05, 7.65);
                    Palm = Skull + FVector(.82 * FMath::Cos(Angle), -.57 * FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
                    Palm.X -= 5.0 * FMath::SmoothStep(6.50, 7.15, T);
                    Actor->SetHandCollisionProbe(0, Palm + FVector(0, -8, 0), Palm, true);
                }
                else if (T <= 11.5)
                {
                    Phase = TEXT("lap");
                    Viewer = FMath::Lerp(Far, Lap + FVector(0, 0, 16), Pulse(7.8, 8.95, 10.30, 11.4));
                }
                else
                {
                    Phase = TEXT("quick");
                    Viewer = FMath::Lerp(Far, Skull + FVector(12, 0, 0), Pulse(11.9, 12.27, 12.45, 12.90));
                }
                Actor->Advance(1.0f / (Rate * 2), Viewer);
                Rig->RefreshBoneTransforms();
            }
            FVector HeadCenter = Skull, ChestCenter = Torso;
            bStable &= Actor->GetHandContactTargets(HeadCenter, ChestCenter) && Joint(3).Equals(Hip, .05);
            const FVector Marker = bHand ? Palm : Viewer;
            const FVector Local = Capture->GetComponentTransform().InverseTransformPosition(Marker);
            const double U = Width * .5 + Local.Y * Focal / Local.X;
            const double V = Height * .5 - Local.Z * Focal / Local.X;
            Trace += FString::Printf(TEXT("%.4f,%s"), (Frame + 1.0) / Rate, Phase);
            for (const FVector& Point : {Joint(0), Joint(1), Joint(2), Joint(3), HeadCenter, Viewer, Palm,
                RestHead, RestChest, Skull, Lap})
            {
                Trace += FString::Printf(TEXT(",%.4f,%.4f,%.4f"), Point.X, Point.Y, Point.Z);
            }
            Trace += FString::Printf(TEXT(",%.2f,%.2f,%.3f,%.3f\n"), U, V,
                FMath::RadiansToDegrees(RestHeadRotation.AngularDistance(Rig->GetBoneQuaternion(Bones[0]))),
                FMath::RadiansToDegrees(RestChestRotation.AngularDistance(Rig->GetBoneQuaternion(Bones[2]))));
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            // The dot is a diagnostic overlay only; it adds no physical body or camera offset.
            const FColor Color = bHand ? FColor(255, 193, 104) : FColor(102, 229, 255);
            const int32 CX = FMath::RoundToInt32(U), CY = FMath::RoundToInt32(V);
            for (int32 Y = FMath::Max(0, CY - 9); Y <= FMath::Min(Height - 1, CY + 9); ++Y)
            {
                for (int32 X = FMath::Max(0, CX - 9); X <= FMath::Min(Width - 1, CX + 9); ++X)
                {
                    const double D = FMath::Square(X - U) + FMath::Square(Y - V);
                    if (D < 12.0 || (D > 40.0 && D < 64.0)) { Pixels[Y * Width + X] = Color; }
                }
            }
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
        TestTrue(TEXT("Seat stays planted through every contact"), bStable);
        Capture->DestroyComponent();
        Owner->Destroy();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Record));
    return true;
}

#endif

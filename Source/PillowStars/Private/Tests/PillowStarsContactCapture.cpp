#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionASMR.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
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
    Actor->SetRoomBrightness(FParse::Param(FCommandLine::Get(), TEXT("PillowContactASMR")) ? 0.55f : 0.88f);
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Contact rig available"), Rig && (Avatar == TEXT("Victoria")
        || Actor->SetAvatarRig(FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar))))
    {
        Owner->Destroy();
        return false;
    }
    const FVector Seat(0, 0, 53);
    const bool bASMR = FParse::Param(FCommandLine::Get(), TEXT("PillowContactASMR"));
    const bool bCare = bASMR || FParse::Param(FCommandLine::Get(), TEXT("PillowContactCare"));
    Actor->Place(Seat, FVector::ForwardVector);
    Actor->SetAutonomous(false);
    Actor->SetActivityContext({}, !bCare, 0.0f);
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
    const auto Record = [this, Owner, Actor, Rig, Bed, Seat, Avatar, bCare, bASMR]()
    {
        Actor->Place(Seat, FVector::ForwardVector);
        Actor->SetAutonomous(false);
        Actor->SetActivityContext({}, !bCare, 0.0f);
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
        const FName Hands[] = {TEXT("J_Bip_L_Hand"), TEXT("J_Bip_L_Middle1"), TEXT("J_Bip_R_Hand"), TEXT("J_Bip_R_Middle1")};
        FQuat ReferenceHead = FQuat::Identity;
        if (bCare)
        {
            for (const FName Bone : Hands)
            {
                if (!TestTrue(Bone.ToString(), Rig->GetBoneIndex(Bone) != INDEX_NONE)) { Owner->Destroy(); return true; }
            }
            // The VRM head joint's local X axis need not be the direction of the face.
            const FReferenceSkeleton& Skeleton = Rig->GetSkeletalMeshAsset()->GetRefSkeleton();
            for (int32 Index = Rig->GetBoneIndex(Bones[0]); Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
            {
                ReferenceHead = Skeleton.GetRefBonePose()[Index].GetRotation() * ReferenceHead;
            }
        }
        const auto Joint = [&](int32 Index) { return Rig->GetBoneLocation(Bones[Index]); };
        const FVector Lap = FMath::Lerp(Joint(4), Joint(5), .64);
        const FVector Hip = Joint(3);
        const FVector RestHead = Joint(0);
        const FVector RestChest = Joint(2);
        const FVector Far = Skull + FVector(75, -4, 0);
        constexpr int32 Width = 768, Height = 704, Rate = 30;
        constexpr int32 ChestStart = 26, BellyStart = 32, ASMRDuration = 38;
        const int32 FrameCount = (bASMR ? ASMRDuration : 14) * Rate;
        const FVector Shoulder = Rig->GetBoneLocation(TEXT("J_Bip_L_UpperArm"));
        // Freeze both targets before the torso can lean or the shoulders can turn.
        const FVector InFront = Actor->GetForwardVector() * 23.0 - Actor->GetRightVector() * 3.0;
        const FVector ChestRest = FMath::Lerp(Hip, Joint(1), 0.70) + InFront;
        const FVector BellyRest = FMath::Lerp(Hip, Joint(1), 0.34) + InFront;
        FPillowASMRTrack Sound;
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("DesktopChecks");
        IFileManager::Get().MakeDirectory(*Directory, true);
        const FString Path = Directory / (FString(bASMR ? TEXT("ASMR-") : bCare ? TEXT("Care-") : TEXT("Contact-")) + Avatar);
        TUniquePtr<FArchive> Frames(IFileManager::Get().CreateFileWriter(*(Path + TEXT(".bgra"))));
        if (!TestTrue(TEXT("Open contact stream"), Frames.IsValid())) { Owner->Destroy(); return true; }
        const FVector Focus = Seat + (bCare ? FVector(14, -3, 42) : FVector(12, 0, 39));
        const FVector Eye = Focus + (bASMR ? FVector(203, -123, 63) : bCare ? FVector(148, -192, 58) : FVector(116, -244, 34));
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
            TEXT("rest_skull_x,rest_skull_y,rest_skull_z,lap_x,lap_y,lap_z,probe_u,probe_v,head_deg,chest_deg");
        if (bCare)
        {
            Trace += TEXT(",left_wrist_x,left_wrist_y,left_wrist_z,left_middle_x,left_middle_y,left_middle_z,")
                TEXT("right_wrist_x,right_wrist_y,right_wrist_z,right_middle_x,right_middle_y,right_middle_z,")
                TEXT("head_forward_x,head_forward_y,head_forward_z,nuzzle,caress");
        }
        if (bASMR) { Trace += TEXT(",shoulder,forehead,pan,hair,cloth,breath,hug,belly,heart"); }
        Trace += TEXT("\n");
        const FQuat RestHeadRotation = Rig->GetBoneQuaternion(Bones[0]);
        const FQuat RestChestRotation = Rig->GetBoneQuaternion(Bones[2]);
        const double Focal = 0.5 * Width / FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle * 0.5));
        bool bStable = true;
        double Peaks[4]{};
        double HugPeak = 0.0, BellyPeak = 0.0;
        float HugHeart = 0.0f, BellySound = 0.0f, OtherHeart = 0.0f;
        for (int32 Frame = 0; Frame < FrameCount; ++Frame)
        {
            if (bASMR && Frame == 5 * Rate) { TestTrue(TEXT("Offer before the head arrives"), Actor->OfferLap()); }
            if (bASMR && Frame == ChestStart * Rate)
            {
                // Keep the seated body and both arms in view, with enough parallax to see the head marker.
                const FVector SideFocus = Seat + FVector(11, -3, 20);
                const FVector SideEye = SideFocus + FVector(198, -303, 61);
                Capture->SetWorldLocationAndRotation(SideEye, (SideFocus - SideEye).Rotation());
            }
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
                if (bCare)
                {
                    const FVector Away = Skull + FVector(49, -6, 0);
                    if (T <= 5.0)
                    {
                        // One brief rub, then a still probe to isolate the companion's own motion.
                        const double Rub = Pulse(1.20, 1.52, 1.58, 1.95);
                        const FVector Touch = Skull + FVector(20, -10 + 3.0 * Rub, 1.5 * Rub);
                        Viewer = FMath::Lerp(Away, Touch, Pulse(.15, 1.10, 4.30, 5.0));
                    }
                    else if (T < 14.0)
                    {
                        Phase = T <= 13.0 ? TEXT("lap") : TEXT("lift");
                        Viewer = FMath::Lerp(Away, Lap + FVector(0, 0, 16), Pulse(5.0, 6.25, 13.0, 13.62));
                    }
                    else if (T < 18.5)
                    {
                        Phase = TEXT("forehead");
                        Viewer = FMath::Lerp(Away, Skull + FVector(18, 0, 12), Pulse(14.0, 14.85, 17.55, 18.5));
                    }
                    else if (T <= ChestStart)
                    {
                        Phase = TEXT("shoulder");
                        Viewer = FMath::Lerp(Away, Shoulder + FVector(9, -8, 13), Pulse(18.5, 19.6, 24.75, 25.7));
                    }
                    else
                    {
                        const bool bChest = T <= BellyStart;
                        const double Start = bChest ? ChestStart : BellyStart;
                        Phase = bChest ? TEXT("chest") : TEXT("belly");
                        Viewer = FMath::Lerp(Away, bChest ? ChestRest : BellyRest,
                            Pulse(Start + 0.05, Start + 1.15, Start + 4.70, Start + 5.50));
                    }
                }
                else if (T <= 4.25)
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
            Trace += FString::Printf(TEXT(",%.2f,%.2f,%.3f,%.3f"), U, V,
                FMath::RadiansToDegrees(RestHeadRotation.AngularDistance(Rig->GetBoneQuaternion(Bones[0]))),
                FMath::RadiansToDegrees(RestChestRotation.AngularDistance(Rig->GetBoneQuaternion(Bones[2]))));
            if (bCare)
            {
                for (const FName Bone : Hands)
                {
                    const FVector P = Rig->GetBoneLocation(Bone);
                    Trace += FString::Printf(TEXT(",%.4f,%.4f,%.4f"), P.X, P.Y, P.Z);
                }
                const FVector Forward = (Rig->GetBoneQuaternion(Bones[0]) * ReferenceHead.Inverse()).GetAxisX();
                Trace += FString::Printf(TEXT(",%.5f,%.5f,%.5f,%.4f,%.4f"),
                    Forward.X, Forward.Y, Forward.Z, Rig->GetNuzzleWeight(), Rig->GetCaressWeight());
            }
            if (bASMR)
            {
                const FPillowCareSound Cue = Actor->SampleCareSound(Viewer, -FVector::RightVector);
                const double Hug = Rig->GetHugWeight(), Belly = Rig->GetBellyWeight();
                Sound.AppendFrame(0.85f, Cue.Pan, Cue.Hair, Cue.Cloth, Cue.Breath, Cue.Heart);
                Trace += FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),
                    Rig->GetShoulderWeight(), Rig->GetForeheadWeight(), Cue.Pan, Cue.Hair, Cue.Cloth, Cue.Breath,
                    Hug, Belly, Cue.Heart);
                Peaks[0] = FMath::Max(Peaks[0], Rig->GetNuzzleWeight());
                Peaks[1] = FMath::Max(Peaks[1], static_cast<double>(Cue.Hair));
                Peaks[2] = FMath::Max(Peaks[2], Rig->GetForeheadWeight());
                Peaks[3] = FMath::Max(Peaks[3], Rig->GetShoulderWeight());
                if (Frame >= ChestStart * Rate && Frame < BellyStart * Rate)
                {
                    HugPeak = FMath::Max(HugPeak, Hug);
                    if (Hug > 0.25) { HugHeart = FMath::Max(HugHeart, Cue.Heart); }
                }
                else { OtherHeart = FMath::Max(OtherHeart, FMath::Abs(Cue.Heart)); }
                if (Frame >= BellyStart * Rate)
                {
                    BellyPeak = FMath::Max(BellyPeak, Belly);
                    if (Belly > 0.25) { BellySound = FMath::Max3(BellySound, Cue.Cloth, Cue.Breath); }
                }
            }
            Trace += TEXT("\n");
            Capture->CaptureScene();
            if (!Target->ReadPixels(Pixels, Flags) || Pixels.Num() != Width * Height) { break; }
            // The dot is a diagnostic overlay only; it adds no physical body or camera offset.
            const FColor Color = bHand ? FColor(255, 193, 104) : FColor(102, 229, 255);
            const int32 CX = FMath::RoundToInt32(U), CY = FMath::RoundToInt32(V);
            // Thin projected outline for the approximate 11 cm eye-to-crown reach. It never occludes the hand.
            const double Radius = bCare ? 11.0 * Focal / Local.X : 0.0;
            const int32 Extent = bCare ? FMath::CeilToInt(Radius + 2.0) : 9;
            for (int32 Y = FMath::Max(0, CY - Extent); Y <= FMath::Min(Height - 1, CY + Extent); ++Y)
            {
                for (int32 X = FMath::Max(0, CX - Extent); X <= FMath::Min(Width - 1, CX + Extent); ++X)
                {
                    const double D = FMath::Square(X - U) + FMath::Square(Y - V);
                    FColor& Pixel = Pixels[Y * Width + X];
                    if (!bCare)
                    {
                        if (D < 12.0 || (D > 40.0 && D < 64.0)) { Pixel = Color; }
                        continue;
                    }
                    const double Distance = FMath::Sqrt(D);
                    const double Fade = FMath::Clamp(1.45 - FMath::Abs(Distance - Radius), 0.0, 1.0);
                    const double Alpha = Distance <= 3.5 ? 0.8 : Fade * 0.52;
                    if (Alpha > 0.0)
                    {
                        Pixel.R = FMath::RoundToInt(FMath::Lerp(double(Pixel.R), double(Color.R), Alpha));
                        Pixel.G = FMath::RoundToInt(FMath::Lerp(double(Pixel.G), double(Color.G), Alpha));
                        Pixel.B = FMath::RoundToInt(FMath::Lerp(double(Pixel.B), double(Color.B), Alpha));
                    }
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
        if (bASMR)
        {
            TestTrue(TEXT("Save synchronised stereo contact samples"), Sound.Save(Path + TEXT(".wav")));
            for (int32 I = 0; I < 4; ++I)
            {
                TestTrue(FString::Printf(TEXT("Contact phase %d reaches the expected response (%.2f)"), I, Peaks[I]), Peaks[I] > 0.55);
            }
            TestTrue(FString::Printf(TEXT("Chest rest produces a hug (%.2f) with heartbeat (%.2f)"), HugPeak, HugHeart),
                HugPeak > 0.55 && HugHeart > 0.02f);
            TestTrue(TEXT("The heartbeat is silent outside chest rest"), OtherHeart < UE_KINDA_SMALL_NUMBER);
            TestTrue(FString::Printf(TEXT("Belly rest responds (%.2f) with cloth or breath (%.2f)"), BellyPeak, BellySound),
                BellyPeak > 0.55 && BellySound > 0.02f);
        }
        Capture->DestroyComponent();
        Owner->Destroy();
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Record));
    return true;
}

#endif

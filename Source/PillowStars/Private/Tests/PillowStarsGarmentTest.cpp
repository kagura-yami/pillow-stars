#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsDrape.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsGarmentTest, "PillowStars.Companion.Garment",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsGarmentTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active game world"), World)) { return false; }
    auto* Owner = World->SpawnActor<AActor>();
    auto* Actor = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Actor);
    Actor->RegisterComponent();
    Actor->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("Bundled motion rig"), Rig && Rig->GetSkeletalMeshAsset()))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Top(0, 0, 53);
    const FPillowStarsBedOccluder Bed{Top - FVector(0, 0, 11), FVector::ForwardVector, FVector(100, 68.5, 11)};
    const auto Sample = [&]()
    {
        Actor->Advance(1.0f / 60.0f, FVector(0, -245, 126));
        Rig->RefreshBoneTransforms();
    };
    const auto Check = [&](const FString& Avatar)
    {
        Actor->Place(Top + FVector(6.5, -58.5, 0), -FVector::RightVector);
        Actor->SetBedOccluder(Bed);
        Sample();
        constexpr int32 Columns = 16, Rings = 4;
        TArray<FName> Bones;
        TArray<FVector> Previous;
        for (int32 Ring = 1; Ring <= Rings; ++Ring)
        {
            for (int32 Column = 0; Column < Columns; ++Column)
            {
                const FName Bone(*FString::Printf(TEXT("PS_Drape_%d_%02d"), Ring, Column));
                if (!TestTrue(Avatar + TEXT(" ") + Bone.ToString(), Rig->GetBoneIndex(Bone) != INDEX_NONE)) { return; }
                Bones.Add(Bone);
                Previous.Add(Rig->GetBoneLocation(Bone));
            }
        }
        const FName Legs[] = {TEXT("J_Bip_L_UpperLeg"), TEXT("J_Bip_L_LowerLeg"), TEXT("J_Bip_L_Foot"),
            TEXT("J_Bip_R_UpperLeg"), TEXT("J_Bip_R_LowerLeg"), TEXT("J_Bip_R_Foot")};
        for (const FName& Bone : Legs)
        {
            if (!TestTrue(Avatar + TEXT(" ") + Bone.ToString(), Rig->GetBoneIndex(Bone) != INDEX_NONE)) { return; }
        }
        const auto Measure = [&](EPillowCompanionPose Pose, int32 Frames, const TCHAR* Name)
        {
            bool bStable = true;
            double MaxStep = 0.0, RestStep = 0.0, ThighGap = 1000.0, ShinGap = 1000.0, BedGap = 1000.0;
            const FString Label = Avatar + TEXT(" ") + Name;
            for (int32 Frame = 0; Frame < Frames; ++Frame)
            {
                Sample();
                FVector Leg[6];
                for (int32 I = 0; I < 6; ++I) { Leg[I] = Rig->GetBoneLocation(Legs[I]); }
                for (int32 I = 0; I < Bones.Num(); ++I)
                {
                    const FVector P = Rig->GetBoneLocation(Bones[I]);
                    bStable &= !P.ContainsNaN() && !Previous[I].ContainsNaN();
                    const double Step = FVector::Distance(P, Previous[I]);
                    MaxStep = FMath::Max(MaxStep, Step);
                    if (Frame >= Frames - 24) { RestStep = FMath::Max(RestStep, Step); }
                    Previous[I] = P;
                    if (FMath::Abs(P.X) < Bed.HalfExtents.X && FMath::Abs(P.Y) < Bed.HalfExtents.Y)
                    {
                        BedGap = FMath::Min(BedGap, P.Z - Top.Z);
                    }
                    // The two free rings may pass the knees. Check both leg capsules.
                    if (I < 2 * Columns) { continue; }
                    for (int32 J : {0, 3})
                    {
                        ThighGap = FMath::Min<double>(ThighGap, FMath::PointDistToSegment(P, Leg[J], Leg[J + 1]));
                        ShinGap = FMath::Min<double>(ShinGap, FMath::PointDistToSegment(P, Leg[J + 1], Leg[J + 2]));
                    }
                }
                if (Frame % 30 == 0 || Frame == Frames - 1)
                {
                    Rig->RefreshBoneTransforms();
                    for (int32 I = 0; I < Bones.Num(); ++I)
                    {
                        bStable &= Previous[I].Equals(Rig->GetBoneLocation(Bones[I]), 0.01);
                    }
                }
            }
            AddInfo(Label + FString::Printf(TEXT(" cm: peak step %.2f, rest %.2f, thigh %.2f, shin %.2f, bed %.2f"),
                MaxStep, RestStep, ThighGap, ShinGap, BedGap));
            TestTrue(Label + TEXT(" finite and repeatable"), bStable);
            TestTrue(Label + TEXT(" settled on target"), Actor->GetCompanionPose() == Pose && !Actor->IsTransitioningPose());
            TestTrue(Label + TEXT(" no jumps or drift at rest"), MaxStep < 7.0 && RestStep < 1.0);
            TestTrue(Label + TEXT(" clears knees and legs"), ThighGap > 4.0 && ShinGap > 3.0);
            TestTrue(Label + TEXT(" supported by mattress"), BedGap > -1.0 && BedGap < 10.0);
        };
        Measure(EPillowCompanionPose::Seated, 120, TEXT("placed"));
        const double Front = Previous[(Rings - 1) * Columns].Z - Rig->GetBoneLocation(Legs[1]).Z;
        TestTrue(Avatar + FString::Printf(TEXT(" seated front over knees (%.2f cm)"), Front), Front > 2.0 && Front < 21.0);
        const FTransform Rest(FQuat::Identity, Top);
        Actor->TransitionTo(Rest, EPillowCompanionPose::Supine, Bed);
        Measure(EPillowCompanionPose::Supine, 360, TEXT("supine"));
        Actor->TransitionTo(Rest, EPillowCompanionPose::Side, Bed);
        Measure(EPillowCompanionPose::Side, 300, TEXT("side"));
    };
    Check(TEXT("Victoria"));
    if (FParse::Param(FCommandLine::Get(), TEXT("PillowRequireLocalAvatars")))
    {
        for (const TCHAR* Avatar : {TEXT("Lime"), TEXT("Chocolat")})
        {
            const FString Folder = FString(TEXT("/Game/PillowStars/LocalAvatars/")) + Avatar;
            if (TestTrue(Folder, Actor->SetAvatarRig(Folder))) { Check(Avatar); }
        }
    }
    Owner->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsDrapePhysicsTest, "PillowStars.Companion.DrapePhysics",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsDrapePhysicsTest::RunTest(const FString& Parameters)
{
    // Same tapered cross sections as BindCompanionDrape.py. No animation, world or mesh is loaded.
    constexpr int32 Columns = FPillowStarsDrape::Columns, Rings = FPillowStarsDrape::Rings;
    TArray<FTransform> Pose{FTransform::Identity};
    TArray<int32> Joints;
    for (int32 Row = 1; Row <= Rings; ++Row)
    {
        const double T = double(Row) / Rings;
        for (int32 C = 0; C < Columns; ++C)
        {
            const double Angle = 2.0 * UE_DOUBLE_PI * C / Columns;
            const double X = FMath::Cos(Angle);
            const double Radius = X > 0.0 ? 12.0 + T * 10.0 : 10.0 + T * 19.0;
            Joints.Add(Pose.Emplace(FVector(X * Radius, FMath::Sin(Angle) * (14.0 + T * 17.0), 9.0 - T * 39.0)));
        }
    }
    // Blender FBX rigs use a 100x reference bone scale. Flattening a
    // contact patch must not destroy the authored scale of the free edge.
    for (int32 Joint : Joints) { Pose[Joint].SetScale3D(FVector(100.0)); }
    FPillowStarsDrape Drape;
    Drape.Bind(Pose, 0, Joints);
    if (!TestTrue(TEXT("Synthetic cloth cage bound"), Drape.IsBound())) { return false; }
    const auto Advance = [&](double Y, const FPillowStarsBedOccluder& Support, int32 Frames)
    {
        FPillowStarsDrape::FFrame Body;
        Body.Waist = FTransform(FVector(0, Y, 90));
        for (int32 Side = 0; Side < 2; ++Side)
        {
            Body.Hip[Side] = FVector(0, Y + (Side ? 7.5 : -7.5), 86);
            Body.Knee[Side] = Body.Hip[Side] - FVector(0, 0, 40);
            Body.Ankle[Side] = Body.Knee[Side] - FVector(0, 0, 39);
        }
        for (int32 I = 0; I < Frames; ++I) { Drape.Advance(Body, 1.0 / 60.0, Support); }
        Drape.Skin(Pose, FTransform::Identity);
        FVector Sum = FVector::ZeroVector;
        for (int32 C = 0; C < Columns; ++C) { Sum += Pose[Joints[(Rings - 1) * Columns + C]].GetLocation(); }
        return Sum / Columns;
    };
    // Use the measured free hang as the datum, then remove a shelf without moving any body joint.
    const double FreeZ = Advance(0, {}, 90).Z;
    TestTrue(TEXT("Still fabric sleeps after settling"), Drape.IsSleeping());
    const FPillowStarsBedOccluder Shelf{FVector(0, 0, FreeZ - 3.0), FVector::ForwardVector, FVector(80, 80, 11)};
    Advance(0, Shelf, 1);
    TestFalse(TEXT("A change in mattress contact wakes stationary fabric"), Drape.IsSleeping());
    const double HeldZ = Advance(0, Shelf, 44).Z;
    const double FirstDrop = HeldZ - Advance(0, {}, 1).Z;
    const FVector Released = Advance(0, {}, 100);
    TestTrue(TEXT("Skin retains imported bone scale away from the mattress"),
        Pose[Joints.Last()].GetScale3D().Equals(FVector(100.0), 0.01));
    const double Drop = HeldZ - Released.Z;
    FVector Moving = Released;
    for (int32 I = 1; I <= 4; ++I) { Moving = Advance(I * 2.0, {}, 1); }
    const double Lag = 8.0 - (Moving.Y - Released.Y);
    const double Residual = FMath::Abs(8.0 - (Advance(8.0, {}, 120).Y - Released.Y));
    TestTrue(TEXT("Fabric can settle again after a step"), Drape.IsSleeping());
    Advance(8.1, {}, 1);
    TestFalse(TEXT("Small waist motion wakes the solver immediately"), Drape.IsSleeping());
    Advance(8.1, {}, 120);
    Drape.Hold();
    TestFalse(TEXT("Tracking loss clears the solver sleep state"), Drape.IsSleeping());
    AddInfo(FString::Printf(TEXT("Drape cm: supported gain %.2f, first drop %.2f, total drop %.2f, lag %.2f, residual %.2f"),
        HeldZ - FreeZ, FirstDrop, Drop, Lag, Residual));
    TestTrue(TEXT("Shelf lifts the hem"), HeldZ - FreeZ > 5.0);
    TestTrue(TEXT("Gravity lowers the hem over multiple frames"), Drop > 4.0 && FirstDrop > 0.0 && FirstDrop < Drop * 0.5);
    TestTrue(TEXT("Hem trails the waist and then catches up"), Lag > 0.5 && Residual < 2.0 && Residual < Lag);
    return true;
}

#endif

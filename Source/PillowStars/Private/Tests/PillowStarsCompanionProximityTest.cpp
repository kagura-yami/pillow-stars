#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsMotionLibrary.h"
#include "Animation/AnimSingleNodeInstance.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionProximityTest, "PillowStars.Companion.Proximity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionProximityTest::RunTest(const FString& Parameters)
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
    if (!TestNotNull(TEXT("A game world is available"), World))
    {
        return false;
    }

    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    constexpr float DimRoom = 0.25f;
    Companion->SetRoomBrightness(DimRoom);
    Companion->Build();

    UStaticMeshComponent* Awake = nullptr;
    UStaticMeshComponent* Resting = nullptr;
    UStaticMeshComponent* LyingAwake = nullptr;
    UStaticMeshComponent* LyingResting = nullptr;
    auto* MotionRig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Owner);
    for (UStaticMeshComponent* Part : Meshes)
    {
        if (const UStaticMesh* Mesh = Part->GetStaticMesh())
        {
            const FName Name = Mesh->GetFName();
            if (Name == TEXT("SeatedOpen")) { Awake = Part; }
            if (Name == TEXT("SeatedClosed")) { Resting = Part; }
            if (Name == TEXT("LyingOpen")) { LyingAwake = Part; }
            if (Name == TEXT("LyingClosed")) { LyingResting = Part; }
        }
    }
    UMeshComponent* Displayed = MotionRig ? static_cast<UMeshComponent*>(MotionRig) : Awake;
    UMaterialInstanceDynamic* Material = Displayed ? Cast<UMaterialInstanceDynamic>(Displayed->GetMaterial(0)) : nullptr;
    if (!TestTrue(TEXT("Both seated poses and the opacity material are loaded"), Awake && Resting && Material))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Seat(15.0, -30.0, 60.0);
    Companion->Place(Seat, FVector::RightVector);
    const FBox& Bounds = Companion->GetSeatedBounds();
    const auto LookFrom = [&](double Gap, bool bTracked = true, float DeltaSeconds = 0.0f)
    {
        FVector EyeInPose = Bounds.GetCenter();
        EyeInPose.X = Bounds.Max.X + Gap;
        const FVector Eye = Awake->GetComponentTransform().TransformPosition(EyeInPose);
        Companion->Advance(DeltaSeconds, Eye, bTracked);
    };
    const auto Opacity = [&] { return Material->K2_GetScalarParameterValue(TEXT("CompanionFade")); };
    const auto AwakeVisible = [&] { return MotionRig ? MotionRig->IsVisible() : Awake->IsVisible(); };
    const auto RestVisible = [&] { return MotionRig ? MotionRig->IsVisible() : Resting->IsVisible(); };

    const FName TintParameter(TEXT("CompanionTint"));
    const FName MaskParameter(TEXT("CompanionBedEnabled"));
    const FName BedCenterParameter(TEXT("CompanionBedCenter"));
    TMap<UMaterialInstanceDynamic*, FLinearColor> AuthoredTints;
    UMeshComponent* AuthoredPoses[] = {Awake, Resting, LyingAwake, LyingResting, MotionRig};
    for (const UMeshComponent* Pose : AuthoredPoses)
    {
        if (!Pose)
        {
            continue;
        }
        for (int32 Slot = 0; Slot < Pose->GetNumMaterials(); ++Slot)
        {
            UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(Pose->GetMaterial(Slot));
            FLinearColor AuthoredTint;
            if (TestTrue(TEXT("Each authored pose slot has a dynamic tint inherited from its material"),
                Instance && Instance->Parent && Instance->Parent->GetVectorParameterValue(TintParameter, AuthoredTint)))
            {
                AuthoredTints.Add(Instance, AuthoredTint);
            }
        }
    }

    const FPillowStarsBedOccluder BrightnessFixture{Seat - FVector(0.0, 0.0, 12.0), FVector::ForwardVector, FVector(90.0, 65.0, 12.0)};
    Companion->SetBedOccluder(BrightnessFixture);
    LookFrom(70.0);
    const auto CheckRoomTint = [&](const TCHAR* Stage, float ExpectedMultiplier)
    {
        TestTrue(TEXT("Brightness keeps the awake companion visible and anchored"),
            AwakeVisible() && Companion->GetComponentLocation().Equals(Seat));
        for (const TPair<UMaterialInstanceDynamic*, FLinearColor>& Slot : AuthoredTints)
        {
            const FLinearColor& Base = Slot.Value;
            const FLinearColor ExpectedTint(Base.R * ExpectedMultiplier, Base.G * ExpectedMultiplier, Base.B * ExpectedMultiplier, Base.A);
            TestTrue(FString::Printf(TEXT("%s preserves authored hue and alpha for %s"), Stage, *Slot.Key->Parent->GetName()),
                Slot.Key->K2_GetVectorParameterValue(TintParameter).Equals(ExpectedTint, 0.0001f));
            TestTrue(TEXT("Changing RGB preserves material opacity and calibrated bed masking"),
                FMath::IsNearlyEqual(Slot.Key->K2_GetScalarParameterValue(TEXT("CompanionFade")), 1.0f)
                && FMath::IsNearlyEqual(Slot.Key->K2_GetScalarParameterValue(MaskParameter), 1.0f)
                && Slot.Key->K2_GetVectorParameterValue(BedCenterParameter).Equals(FLinearColor(BrightnessFixture.Center), 0.0001f));
        }
    };
    const float DimMultiplier = FMath::Lerp(0.075f, 0.90f, FMath::Pow(DimRoom, 1.75f));
    CheckRoomTint(TEXT("Brightness set before Build"), DimMultiplier);
    Companion->SetRoomBrightness(-0.2f);
    CheckRoomTint(TEXT("Clamped minimum brightness"), 0.075f);
    Companion->SetRoomBrightness(1.2f);
    CheckRoomTint(TEXT("Clamped maximum brightness"), 0.90f);
    Companion->SetRoomBrightness(DimRoom);
    Companion->SetRoomBrightness(DimRoom);
    CheckRoomTint(TEXT("Repeated brightness after dimming again"), DimMultiplier);
    Companion->SetRoomBrightness(1.0f);
    Companion->SetBedOccluder({});

    LookFrom(70.0);
    TestTrue(TEXT("The awake pose is fully visible at a normal viewing distance"),
        AwakeVisible() && (MotionRig || !Resting->IsVisible()) && FMath::IsNearlyEqual(Opacity(), 1.0f));
    LookFrom(26.0);
    TestTrue(TEXT("The awake pose stays fully opaque at hand interaction distance"),
        AwakeVisible() && !Companion->IsResting() && FMath::IsNearlyEqual(Opacity(), 1.0f));
    LookFrom(10.0);
    TestTrue(TEXT("The close viewer can still see the character in its original seat"),
        AwakeVisible() && Companion->IsPlaced() && Companion->GetComponentLocation().Equals(Seat)
        && FMath::IsNearlyEqual(Opacity(), 1.0f));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away preserves the same seat and full opacity"),
        Companion->GetComponentLocation().Equals(Seat) && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));

    bool bSteadyDuringGaps = true;
    for (int32 Gap = 0; Gap < 4; ++Gap)
    {
        LookFrom(26.0, false, 0.085f);
        bSteadyDuringGaps &= AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f);
        LookFrom(70.0, true, 1.0f / 72.0f);
        bSteadyDuringGaps &= AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f);
    }
    TestTrue(TEXT("Scattered tracking gaps keep the companion steadily visible"), bSteadyDuringGaps);

    const FTransform HeldPose = Companion->GetComponentTransform();
    for (int32 Frame = 0; Frame < 4; ++Frame)
    {
        LookFrom(70.0, false, 0.25f);
    }
    TestTrue(TEXT("Sustained tracking loss keeps the visible companion in its last world pose"),
        AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f) && Companion->GetComponentTransform().Equals(HeldPose));
    FVector UntrackedTarget;
    TestFalse(TEXT("Lost tracking suspends companion actions"), Companion->GetActionAnchor(UntrackedTarget));
    LookFrom(70.0);
    TestTrue(TEXT("Valid tracking resumes from the same seat"),
        AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f) && Companion->GetComponentLocation().Equals(Seat));

    Companion->SetSessionFade(0.41f);
    LookFrom(26.0);
    TestTrue(TEXT("The closed pose displays only the goodnight fade at close range"),
        Companion->IsResting() && RestVisible() && (MotionRig || !Awake->IsVisible())
        && FMath::IsNearlyEqual(Opacity(), 0.5f, 0.001f));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away preserves the goodnight fade"), RestVisible() && FMath::IsNearlyEqual(Opacity(), 0.5f));
    LookFrom(10.0, false, 0.035f);
    TestTrue(TEXT("A brief tracking gap preserves the current goodnight opacity"),
        RestVisible() && FMath::IsNearlyEqual(Opacity(), 0.5f));
    Companion->SetSessionFade(0.0f);
    LookFrom(10.0, false, 0.035f);
    TestTrue(TEXT("The completed goodnight fade hides the close companion during a tracking gap"),
        !AwakeVisible() && !RestVisible() && FMath::IsNearlyZero(Opacity()));

    if (TestTrue(TEXT("The shipped companion includes the motion rig"), MotionRig != nullptr))
    {
        TestTrue(TEXT("The companion material renders morph targets"),
            Material->GetMaterial()->GetUsageByFlag(MATUSAGE_MorphTargets));
        Companion->Place(Seat, FVector::RightVector);
        const FTransform Mattress(FRotator::ZeroRotator, FVector(60.0, 25.0, 60.0));
        const FVector Viewer(120.0, -190.0, 180.0);
        const auto AdvanceInFrames = [&](int32 FrameCount)
        {
            for (int32 Frame = 0; Frame < FrameCount; ++Frame)
            {
                Companion->Advance(1.0f / 30.0f, Viewer);
            }
        };

        const FName HeadBone(TEXT("J_Bip_C_Head"));
        const FName ChestBone(TEXT("J_Bip_C_Chest"));
        const FName HipsBone(TEXT("J_Bip_C_Hips"));
        const FName LeftShoeBone(TEXT("J_Bip_L_Foot"));
        const FName RightShoeBone(TEXT("J_Bip_R_Foot"));
        const auto BoneRotation = [&](FName Bone)
        {
            return MotionRig->GetBoneQuaternion(Bone, EBoneSpaces::ComponentSpace);
        };
        const auto ApplyView = [&](const FVector& Eye, bool bTracked = true)
        {
            Companion->Advance(1.0f / 72.0f, Eye, bTracked);
            MotionRig->RefreshBoneTransforms();
        };
        const auto VerifyShoulderClearance = [&](const TCHAR* PoseName)
        {
            const FName ShoulderBone(TEXT("J_Bip_R_UpperArm"));
            ApplyView(Viewer);
            const FVector Anchor = Companion->GetComponentLocation();
            const FVector Hips = MotionRig->GetBoneLocation(HipsBone);
            const FVector LeftShoe = MotionRig->GetBoneLocation(LeftShoeBone);
            const FVector RightShoe = MotionRig->GetBoneLocation(RightShoeBone);
            const FVector Shoulder = MotionRig->GetBoneLocation(ShoulderBone);
            const FVector Approach = (-Companion->GetForwardVector() + Companion->GetRightVector() * 0.55).GetSafeNormal();
            ApplyView(Shoulder + Approach * 67.0);
            ApplyView(Shoulder + Approach * 22.0);
            const FVector Eye = Shoulder + Approach * 1.0;
            double MinimumGap = TNumericLimits<double>::Max();
            bool bFixedSupport = true;
            for (int32 Frame = 0; Frame < 26; ++Frame)
            {
                ApplyView(Eye);
                MinimumGap = FMath::Min(MinimumGap, FVector::Distance(Eye, MotionRig->GetBoneLocation(ShoulderBone)));
                bFixedSupport &= Companion->GetComponentLocation().Equals(Anchor, 0.01)
                    && MotionRig->GetBoneLocation(HipsBone).Equals(Hips, 0.01)
                    && MotionRig->GetBoneLocation(LeftShoeBone).Equals(LeftShoe, 0.01)
                    && MotionRig->GetBoneLocation(RightShoeBone).Equals(RightShoe, 0.01);
            }
            TestTrue(FString::Printf(TEXT("%s rear shoulder never enters the eye shell (%.2f cm)"), PoseName, MinimumGap),
                MinimumGap >= 19.1);
            TestTrue(FString::Printf(TEXT("%s keeps support fixed and stays fully visible"), PoseName),
                bFixedSupport && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));
            for (int32 Frame = 0; Frame < 90; ++Frame)
            {
                ApplyView(Viewer);
            }
            TestTrue(FString::Printf(TEXT("%s recovers the same shoulder after backing away"), PoseName),
                Shoulder.Equals(MotionRig->GetBoneLocation(ShoulderBone), 0.4));
        };
        const auto VerifyRearClearance = [&]
        {
            const FName NeckBone(TEXT("J_Bip_C_Neck"));
            const FName LeftShoulder(TEXT("J_Bip_L_UpperArm"));
            const FName RightShoulder(TEXT("J_Bip_R_UpperArm"));
            const FReferenceSkeleton& Skeleton = MotionRig->GetSkeletalMeshAsset()->GetRefSkeleton();
            FTransform ReferenceHead = FTransform::Identity;
            for (int32 Index = MotionRig->GetBoneIndex(HeadBone); Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
            {
                ReferenceHead = ReferenceHead * Skeleton.GetRefBonePose()[Index];
            }
            const auto LowerHair = [&]
            {
                const FQuat HeadPose = MotionRig->GetBoneQuaternion(HeadBone) * ReferenceHead.GetRotation().Inverse();
                return MotionRig->GetBoneLocation(HeadBone) + HeadPose.RotateVector(FVector(-17.0, 0.0, -15.0));
            };
            const auto BackOfCollar = [&]
            {
                const FVector Up = (MotionRig->GetBoneLocation(HeadBone) - MotionRig->GetBoneLocation(NeckBone)).GetSafeNormal();
                const FVector Side = MotionRig->GetBoneLocation(RightShoulder) - MotionRig->GetBoneLocation(LeftShoulder);
                const FVector Facing = Side.Cross(Up).GetSafeNormal();
                return FMath::Lerp(MotionRig->GetBoneLocation(ChestBone), MotionRig->GetBoneLocation(NeckBone), 0.58)
                    - Facing * 8.5;
            };

            const FTransform Anchor = Companion->GetComponentTransform();
            // Repeat the emulator's approach from directly behind the seated companion at collar height.
            ApplyView(Anchor.TransformPosition(FVector(-75.0, 4.0, 50.0)));
            const FVector RestingHair = LowerHair();
            const FVector Hips = MotionRig->GetBoneLocation(HipsBone);
            const FVector LeftShoe = MotionRig->GetBoneLocation(LeftShoeBone);
            const FVector RightShoe = MotionRig->GetBoneLocation(RightShoeBone);
            const FVector Eye = Anchor.TransformPosition(FVector(-10.5, 4.0, 50.0));
            double HairGap = TNumericLimits<double>::Max();
            double CollarGap = TNumericLimits<double>::Max();
            bool bStaysGrounded = true;
            for (int32 Frame = 0; Frame < 30; ++Frame)
            {
                ApplyView(Eye);
                HairGap = FMath::Min(HairGap, FVector::Distance(Eye, LowerHair()));
                CollarGap = FMath::Min(CollarGap, FVector::Distance(Eye, BackOfCollar()));
                bStaysGrounded &= Companion->GetComponentTransform().Equals(Anchor, 0.01)
                    && MotionRig->GetBoneLocation(HipsBone).Equals(Hips, 0.01)
                    && MotionRig->GetBoneLocation(LeftShoeBone).Equals(LeftShoe, 0.01)
                    && MotionRig->GetBoneLocation(RightShoeBone).Equals(RightShoe, 0.01)
                    && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f);
            }
            TestTrue(FString::Printf(TEXT("The rear eye stays clear of the long hair (%.2f cm) and collar (%.2f cm)"),
                HairGap, CollarGap), HairGap >= 26.0 && CollarGap >= 27.5
                && FVector::Distance(LowerHair(), RestingHair) > 5.0);
            TestTrue(TEXT("The rear-approach replay preserves feet, pelvis, root and opacity"), bStaysGrounded);
        };
        const auto VerifyViewContact = [&](const FVector& Head, const FVector& Approach, bool bLying)
        {
            ApplyView(Head + Approach * 600.0);
            TestTrue(TEXT("A distant observer can still see the anchored companion"), AwakeVisible());
            const FVector FarEye = Head + Approach * 75.0;
            ApplyView(FarEye);
            const FVector Anchor = Companion->GetComponentLocation();
            const FVector Hips = MotionRig->GetBoneLocation(HipsBone);
            const FVector LeftShoe = MotionRig->GetBoneLocation(LeftShoeBone);
            const FVector RightShoe = MotionRig->GetBoneLocation(RightShoeBone);
            const FQuat ChestRotation = BoneRotation(ChestBone);
            const auto SupportIsFixed = [&]
            {
                return Companion->GetComponentLocation().Equals(Anchor, 0.01)
                    && MotionRig->GetBoneLocation(HipsBone).Equals(Hips, 0.01)
                    && MotionRig->GetBoneLocation(LeftShoeBone).Equals(LeftShoe, 0.01)
                    && MotionRig->GetBoneLocation(RightShoeBone).Equals(RightShoe, 0.01);
            };
            const FVector NearEye = Head + Approach * (bLying ? 24.0 : 27.5);
            ApplyView(NearEye);
            FVector YieldingHead = FVector::ZeroVector;
            FVector YieldingChest = FVector::ZeroVector;
            const bool bHasTargets = Companion->GetHandContactTargets(YieldingHead, YieldingChest);
            if (bLying)
            {
                TestTrue(TEXT("A close pass by the pillow yields horizontally with fixed hips and shoes"),
                    bHasTargets && SupportIsFixed() && FVector::Dist2D(YieldingHead, Head) > 0.2
                    && FMath::IsNearlyEqual(YieldingHead.Z, Head.Z, 0.01) && AwakeVisible());
            }
            else
            {
                TestTrue(TEXT("A shallow approach clears the headset with neck movement and no chest swing"),
                    bHasTargets && SupportIsFixed() && FVector::Dist(YieldingHead, NearEye) >= 28.6
                    && FVector::Dist(YieldingHead, Head) > 0.25
                    && ChestRotation.AngularDistance(BoneRotation(ChestBone)) < FMath::DegreesToRadians(0.15));
            }

            const FVector CloserEye = Head + Approach * 13.0;
            ApplyView(CloserEye);
            TestTrue(TEXT("Deep contact leaves the rendered seat and all lower-body support points in place"),
                SupportIsFixed() && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));
            if (!bLying)
            {
                TestTrue(TEXT("At deep seated contact the torso yields enough to preserve headset clearance"),
                    Companion->GetHandContactTargets(YieldingHead, YieldingChest)
                    && FVector::Dist(YieldingHead, CloserEye) >= 28.6
                    && ChestRotation.AngularDistance(BoneRotation(ChestBone)) > FMath::DegreesToRadians(1.0));
            }
            const FQuat ContactHead = BoneRotation(HeadBone);
            const FQuat ContactChest = BoneRotation(ChestBone);
            const FVector ContactHeadLocation = MotionRig->GetBoneLocation(HeadBone);
            bool bHeldContact = true;
            bool bHandsSuspended = true;
            for (int32 Frame = 0; Frame < 3; ++Frame)
            {
                ApplyView(FarEye, false);
                bHeldContact &= AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f) && SupportIsFixed()
                    && ContactHead.Equals(BoneRotation(HeadBone), 0.0001) && ContactChest.Equals(BoneRotation(ChestBone), 0.0001)
                    && MotionRig->GetBoneLocation(HeadBone).Equals(ContactHeadLocation, 0.02);
                bHandsSuspended &= !Companion->GetHandContactTargets(YieldingHead, YieldingChest);
            }
            TestTrue(TEXT("Brief tracking loss holds the rendered head and chest contact pose"), bHeldContact);
            TestTrue(TEXT("Hand targeting stops from the first invalid tracking sample"), bHandsSuspended);
            ApplyView(CloserEye);
            TestTrue(TEXT("Tracking reacquisition resumes hand targeting without resetting the current contact pose"),
                AwakeVisible() && SupportIsFixed() && Companion->GetHandContactTargets(YieldingHead, YieldingChest)
                && ContactHead.AngularDistance(BoneRotation(HeadBone)) < FMath::DegreesToRadians(1.0)
                && ContactChest.AngularDistance(BoneRotation(ChestBone)) < FMath::DegreesToRadians(1.0));
            ApplyView(Viewer);
        };
        const auto VerifyReaction = [&](const FVector& Head, bool bPetting, bool bLying)
        {
            const FQuat InitialHead = BoneRotation(HeadBone);
            const FQuat InitialChest = BoneRotation(ChestBone);
            const FVector InitialAnchor = Companion->GetComponentLocation();
            float PeakBlink = 0.0f;
            double PeakHeadAngle = 0.0;
            double PeakChestAngle = 0.0;
            Companion->ReactToHandContact(bPetting, Head + Companion->GetRightVector() * 12.0);
            for (int32 Frame = 0; Frame < 12; ++Frame)
            {
                AdvanceInFrames(1);
                MotionRig->RefreshBoneTransforms();
                PeakHeadAngle = FMath::Max(PeakHeadAngle, InitialHead.AngularDistance(BoneRotation(HeadBone)));
                PeakChestAngle = FMath::Max(PeakChestAngle, InitialChest.AngularDistance(BoneRotation(ChestBone)));
                PeakBlink = FMath::Max(PeakBlink, MotionRig->GetMorphTarget(TEXT("Blink")));
            }
            const TCHAR* Gesture = bPetting ? TEXT("Petting") : TEXT("Poking");
            TestTrue(FString::Printf(TEXT("%s moves only the head and leaves the bed anchor in place"), Gesture),
                PeakHeadAngle > FMath::DegreesToRadians(0.5) && PeakChestAngle < FMath::DegreesToRadians(0.1)
                && Companion->GetComponentLocation().Equals(InitialAnchor));
            TestTrue(FString::Printf(TEXT("%s respects the current pose's eye state"), Gesture),
                bLying ? FMath::IsNearlyEqual(PeakBlink, 1.0f) : PeakBlink > 0.2f);
            AdvanceInFrames(60);
            MotionRig->RefreshBoneTransforms();
            TestTrue(FString::Printf(TEXT("The head returns to rest after %s"), Gesture),
                InitialHead.Equals(BoneRotation(HeadBone), 0.001));
        };

        AdvanceInFrames(1);
        MotionRig->RefreshBoneTransforms();
        FVector SeatedHead = FVector::ZeroVector;
        FVector SeatedChest = FVector::ZeroVector;
        if (TestTrue(TEXT("The visible seated character has separate head and chest contact targets"),
            Companion->GetHandContactTargets(SeatedHead, SeatedChest)
            && FVector::Dist(SeatedHead, MotionRig->GetBoneLocation(HeadBone)) < 20.0
            && FVector::Dist(SeatedChest, MotionRig->GetBoneLocation(ChestBone)) < 20.0
            && FVector::Dist(SeatedHead, SeatedChest) > 20.0))
        {
            VerifyReaction(SeatedHead, true, false);
            VerifyReaction(SeatedHead, false, false);
            if (Companion->GetHandContactTargets(SeatedHead, SeatedChest))
            {
                VerifyViewContact(SeatedHead, Companion->GetForwardVector(), false);
            }
        }
        LookFrom(10.0, false);
        FVector RestHead = FVector::ZeroVector;
        FVector RestChest = FVector::ZeroVector;
        TestFalse(TEXT("Tracking loss disables the contact targets"), Companion->GetHandContactTargets(RestHead, RestChest));
        LookFrom(10.0);

        Companion->TransitionTo(Mattress, EPillowCompanionPose::Supine, {});
        TestTrue(TEXT("The seated companion starts a timed animation"), Companion->IsTransitioningPose());
        TestFalse(TEXT("A bed transition disables the contact targets"), Companion->GetHandContactTargets(RestHead, RestChest));
        TestTrue(TEXT("Replies keep their head anchor while touch is disabled"), Companion->GetActionAnchor(RestHead));
        AdvanceInFrames(54);
        UAnimSingleNodeInstance* Clip = MotionRig->GetSingleNodeInstance();
        if (!TestTrue(TEXT("Bed transfer has an active sequence"), Clip && Clip->GetLength() > 1.9f)) { return false; }
        const auto AtTime = [Length = Clip->GetLength()](float Seconds)
        {
            return Length * PillowMotion::BedTransfer(Seconds / Length, true, false).ClipPhase;
        };
        TestTrue(TEXT("The moving pose samples the clip and transfers onto the mattress"),
            Companion->IsTransitioningPose() && FMath::IsNearlyEqual(MotionRig->GetPosition(), AtTime(1.8f), 0.001f)
            && !Companion->GetComponentLocation().Equals(Seat) && !Companion->GetComponentLocation().Equals(Mattress.GetLocation()));
        const float TimeBeforeHitch = MotionRig->GetPosition();
        const FVector ShiftBeforeHitch = Companion->GetComponentLocation();
        Companion->Advance(0.10f, Viewer, false);
        MotionRig->RefreshBoneTransforms();
        TestTrue(TEXT("A tracking gap holds the bed transition at its last rendered frame and position"),
            AwakeVisible() && FMath::IsNearlyEqual(MotionRig->GetPosition(), TimeBeforeHitch)
            && Companion->GetComponentLocation().Equals(ShiftBeforeHitch, 0.01));
        Companion->Advance(0.4f, Viewer);
        const float MotionStep = MotionRig->GetPosition() - TimeBeforeHitch;
        const double WorldStep = FVector::Dist(Companion->GetComponentLocation(), ShiftBeforeHitch);
        TestTrue(FString::Printf(TEXT("The long frame advances %.3f s and shifts %.2f cm"), MotionStep, WorldStep),
            FMath::IsNearlyEqual(MotionStep, AtTime(1.8f + 1.0f / 15.0f) - AtTime(1.8f), 0.001f)
            && MotionStep > 0.0f && MotionStep <= 1.0f / 15.0f && WorldStep < 3.0);
        AdvanceInFrames(114);
        TestTrue(TEXT("The back pose settles on the mattress and closes the eyes"), !Companion->IsTransitioningPose()
            && Companion->GetComponentLocation().Equals(Mattress.GetLocation())
            && FMath::IsNearlyEqual(MotionRig->GetMorphTarget(TEXT("Blink")), 1.0f));
        MotionRig->RefreshBoneTransforms();
        if (TestTrue(TEXT("The settled contact zones follow the new head and chest positions"),
            Companion->GetHandContactTargets(RestHead, RestChest)
            && FVector::Dist(RestHead, MotionRig->GetBoneLocation(HeadBone)) < 20.0
            && FVector::Dist(RestChest, MotionRig->GetBoneLocation(ChestBone)) < 20.0
            && FVector::Dist(RestHead, SeatedHead) > 35.0))
        {
            VerifyReaction(RestHead, true, true);
            if (Companion->GetHandContactTargets(RestHead, RestChest))
            {
                const FVector MattressSide = FVector::UpVector.Cross((RestHead - RestChest).GetSafeNormal2D());
                VerifyViewContact(RestHead, MattressSide, true);
            }
        }

        Companion->TransitionTo(Mattress, EPillowCompanionPose::Prone, {});
        AdvanceInFrames(122);
        TestTrue(TEXT("A turn to prone passes through the side clip"), Companion->IsTransitioningPose());
        AdvanceInFrames(125);
        TestTrue(TEXT("The prone turn finishes on the original mattress anchor"), !Companion->IsTransitioningPose()
            && Companion->GetCompanionPose() == EPillowCompanionPose::Prone
            && Companion->GetComponentLocation().Equals(Mattress.GetLocation()));
        Companion->TransitionTo(FTransform(FVector::RightVector.Rotation(), Seat), EPillowCompanionPose::Seated, {});
        AdvanceInFrames(380);
        TestTrue(TEXT("The clips reverse to restore the original seat"), !Companion->IsTransitioningPose()
            && Companion->GetComponentLocation().Equals(Seat) && !Companion->IsLyingDown());

        const FVector FixtureSeat(290.0, 70.5, -82.4);
        const FVector FixtureBack(296.5, 12.0, -82.4);
        const FVector FixtureView(220.0, 192.0, -8.0);
        const FVector LocalPalmPivot(-26.0, -32.5, 0.0);
        const FVector PalmPivot(322.5, 44.5, -82.4);
        Companion->SetSessionFade(1.0f);
        Companion->Place(FixtureSeat, FVector::RightVector);
        Companion->Advance(0.0f, FixtureView);
        Companion->TransitionTo(FTransform(FRotator(0, 180, 0), FixtureBack), EPillowCompanionPose::Supine, {});
        FVector Midpoint = FixtureSeat;
        double PivotDrift = 0.0;
        double PelvisRadiusError = 0.0;
        double PalmOffset = 0.0;
        double LiftedPelvis = 0.0;
        int32 ArcSamples = 0;
        for (int32 Frame = 2; Frame <= 162; ++Frame)
        {
            Companion->Advance(1.0f / 30.0f, FixtureView);
            if (Frame == 79)
            {
                Midpoint = Companion->GetComponentLocation();
            }
            const double Turn = FMath::FindDeltaAngleDegrees(90.0, Companion->GetComponentRotation().Yaw);
            if (Turn < 15.0 || Turn > 75.0)
            {
                continue;
            }

            ++ArcSamples;
            MotionRig->RefreshBoneTransforms();
            const FVector RootPivot = Companion->GetComponentTransform().TransformPosition(LocalPalmPivot);
            const FVector Hips = MotionRig->GetBoneLocation(TEXT("J_Bip_C_Hips"));
            const FVector LeftWrist = MotionRig->GetBoneLocation(TEXT("J_Bip_L_Hand"));
            PivotDrift = FMath::Max(PivotDrift, FVector::Dist2D(RootPivot, PalmPivot));
            PelvisRadiusError = FMath::Max(PelvisRadiusError, FMath::Abs(FVector::Dist2D(Hips, PalmPivot) - LocalPalmPivot.Size2D()));
            PalmOffset = FMath::Max(PalmOffset, FVector::Dist2D(LeftWrist, PalmPivot));
            LiftedPelvis = FMath::Max(LiftedPelvis, Hips.Z - FixtureSeat.Z);
        }
        TestTrue(TEXT("The planted palm is the same center as the pivot of the body"),
            ArcSamples > 20 && PivotDrift < 0.25 && PelvisRadiusError < 1.0 && PalmOffset < 3.0);
        TestTrue(TEXT("The pelvis lifts while the legs swing around the palm"), LiftedPelvis > 17.0 && LiftedPelvis < 24.0);

        Companion->TransitionTo(FTransform(FRotator(0, 90, 0), FixtureSeat), EPillowCompanionPose::Seated, {});
        for (int32 Frame = 0; Frame < 78; ++Frame)
        {
            Companion->Advance(1.0f / 30.0f, FixtureView);
        }
        TestTrue(TEXT("Sitting up follows the same arc in reverse"), Companion->GetComponentLocation().Equals(Midpoint, 0.1));

        // Same mattress, opposite edge. The right hand bears weight on this side.
        const FVector OppositeSeat(290.0, -46.5, -82.4);
        const FVector RightPivot(322.5, -20.5, -82.4);
        Companion->Place(OppositeSeat, -FVector::RightVector);
        Companion->TransitionTo(FTransform(FRotator(0, 180, 0), FixtureBack), EPillowCompanionPose::Supine, {});
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            int32 Supported = 0;
            double Drift = 0.0;
            double WristError = 0.0;
            for (int32 Frame = 0; Frame < 320; ++Frame)
            {
                Companion->Advance(1.0f / 60.0f, FixtureView);
                const double Turn = FMath::FindDeltaAngleDegrees(-90.0, Companion->GetComponentRotation().Yaw);
                if (Turn > -15.0 || Turn < -75.0) { continue; }
                MotionRig->RefreshBoneTransforms();
                ++Supported;
                const FVector Pivot = Companion->GetComponentTransform().TransformPosition(FVector(-26.0, 32.5, 0.0));
                Drift = FMath::Max(Drift, FVector::Dist2D(Pivot, RightPivot));
                const FVector RightWrist = MotionRig->GetBoneLocation(TEXT("J_Bip_R_Hand"));
                WristError = FMath::Max(WristError, FVector::Dist2D(RightWrist, RightPivot));
            }
            TestTrue(TEXT("Both travel directions keep the right palm over the opposite edge pivot"),
                Supported > 40 && Drift < 0.25 && WristError < 3.0);
            if (Pass == 0)
            {
                Companion->TransitionTo(FTransform(FRotator(0, -90, 0), OppositeSeat), EPillowCompanionPose::Seated, {});
            }
        }
        TestTrue(TEXT("The seated rig is restored without residual reflection or wrist pinning"),
            Companion->GetComponentLocation().Equals(OppositeSeat) && MotionRig->BedMirror == 0.0 && MotionRig->BraceWeight == 0.0);

        Companion->Place(Seat, FVector::RightVector);
        VerifyShoulderClearance(TEXT("Seated pose"));
        Companion->Place(Seat, FVector::RightVector);
        VerifyRearClearance();
        if (TestTrue(TEXT("The motion rig can enter through a doorway"), Companion->BeginDoorEntrance(FTransform::Identity)))
        {
            VerifyShoulderClearance(TEXT("Entrance pose"));
        }
    }
    else if (TestTrue(TEXT("Both lying poses load on the normal companion component"),
        Companion->CanLieDown() && LyingAwake && LyingResting))
    {
        const FVector Mattress(40.0, 60.0, 32.0);
        const FVector MattressViewer = Mattress + FVector(0.0, 120.0, 60.0);
        Companion->Place(Mattress, FVector::ForwardVector, false, true);
        Companion->Advance(0.0f, MattressViewer);
        TestTrue(TEXT("Lying loads a distinct pose at mattress height"),
            Companion->IsLyingDown() && LyingAwake->IsVisible() && !Awake->IsVisible() && !Resting->IsVisible()
            && Companion->GetLyingBounds().Min.Z >= 0.0 && Companion->GetLyingBounds().Min.Z <= 1.0);
        Companion->SetSessionFade(0.55f);
        TestTrue(TEXT("Goodnight switches to closed eyes in the lying pose"),
            Companion->IsResting() && LyingResting->IsVisible() && !LyingAwake->IsVisible());
        Companion->Place(Seat, FVector::RightVector);
        LookFrom(70.0);
        TestTrue(TEXT("Sitting up restores the seated pose and position"),
            !Companion->IsLyingDown() && Awake->IsVisible() && !LyingResting->IsVisible()
            && Companion->GetComponentLocation().Equals(Seat));
    }

    Owner->Destroy();
    return true;
}

#endif

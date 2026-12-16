#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "PillowStarsMotionLibrary.h"
#include "Animation/AnimSingleNodeInstance.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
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
    const bool bExpectedMeshes = MotionRig ? (!Awake && !Resting && !LyingAwake && !LyingResting) : (Awake && Resting);
    if (!TestTrue(TEXT("Only the active rig or its static fallback and opacity material are loaded"), bExpectedMeshes && Material))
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
        const FVector Eye = Displayed->GetComponentTransform().TransformPosition(EyeInPose);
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
        const auto CaptureSupport = [&]
        {
            const FTransform Anchor = Companion->GetComponentTransform();
            const FVector Hips = MotionRig->GetBoneLocation(HipsBone);
            const FVector LeftShoe = MotionRig->GetBoneLocation(LeftShoeBone);
            const FVector RightShoe = MotionRig->GetBoneLocation(RightShoeBone);
            return [&, Anchor, Hips, LeftShoe, RightShoe]
            {
                return Companion->GetComponentTransform().Equals(Anchor, 0.01)
                    && MotionRig->GetBoneLocation(HipsBone).Equals(Hips, 0.01)
                    && MotionRig->GetBoneLocation(LeftShoeBone).Equals(LeftShoe, 0.01)
                    && MotionRig->GetBoneLocation(RightShoeBone).Equals(RightShoe, 0.01)
                    && AwakeVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f);
            };
        };
        const auto VerifySuddenApproach = [&](const TCHAR* PoseName, bool bBehind)
        {
            const FName ShoulderBone(TEXT("J_Bip_R_UpperArm"));
            ApplyView(Viewer);
            const auto SupportIsFixed = CaptureSupport();
            const FVector Shoulder = MotionRig->GetBoneLocation(ShoulderBone);
            const FVector Head = MotionRig->GetBoneLocation(HeadBone);
            const FQuat ChestRotation = BoneRotation(ChestBone);
            const FVector Approach = (-Companion->GetForwardVector() + Companion->GetRightVector() * 0.55).GetSafeNormal();
            const FTransform Anchor = Companion->GetComponentTransform();
            // Replay a tracking jump through the rear hair and collar, or directly into a shoulder.
            // A one-frame teleport cannot be separated instantly without wrenching the whole body.
            const FVector Eye = bBehind ? Anchor.TransformPosition(FVector(-10.5, 4.0, 50.0)) : Shoulder + Approach;
            ApplyView(bBehind ? Anchor.TransformPosition(FVector(-75.0, 4.0, 50.0)) : Shoulder + Approach * 67.0);
            bool bFixedSupport = true;
            double PeakHeadStep = 0.0;
            double PeakChestStep = 0.0;
            double PeakChestAngle = 0.0;
            for (int32 Frame = 0; Frame < 180; ++Frame)
            {
                const FVector BeforeHead = MotionRig->GetBoneLocation(HeadBone);
                const FQuat BeforeChest = BoneRotation(ChestBone);
                ApplyView(Frame < 54 ? Eye : Viewer);
                const FQuat Chest = BoneRotation(ChestBone);
                PeakHeadStep = FMath::Max(PeakHeadStep, FVector::Dist(BeforeHead, MotionRig->GetBoneLocation(HeadBone)));
                PeakChestStep = FMath::Max(PeakChestStep, FMath::RadiansToDegrees(BeforeChest.AngularDistance(Chest)));
                PeakChestAngle = FMath::Max(PeakChestAngle, FMath::RadiansToDegrees(ChestRotation.AngularDistance(Chest)));
                bFixedSupport &= SupportIsFixed();
            }
            TestTrue(FString::Printf(TEXT("%s tracks a jump and release continuously (head %.2f cm/frame, chest %.2f deg/frame, peak %.2f deg)"),
                PoseName, PeakHeadStep, PeakChestStep, PeakChestAngle),
                PeakHeadStep < 1.1 && PeakChestStep < 0.8 && PeakChestAngle <= 6.1);
            TestTrue(FString::Printf(TEXT("%s keeps feet, pelvis, root and opacity fixed throughout"), PoseName), bFixedSupport);
            TestTrue(FString::Printf(TEXT("%s recovers the shoulder and head after backing away"), PoseName),
                Shoulder.Equals(MotionRig->GetBoneLocation(ShoulderBone), 0.4)
                && Head.Equals(MotionRig->GetBoneLocation(HeadBone), 0.5));
        };
        const auto VerifyViewContact = [&](const FVector& Head, const FVector& Approach, bool bLying)
        {
            ApplyView(Head + Approach * 600.0);
            TestTrue(TEXT("A distant observer can still see the anchored companion"), AwakeVisible());
            const FVector FarEye = Head + Approach * 75.0;
            ApplyView(FarEye);
            const auto SupportIsFixed = CaptureSupport();
            const FName NeckBone(TEXT("J_Bip_C_Neck"));
            const FQuat ChestRotation = BoneRotation(ChestBone);
            const FQuat RelativeNeck = ChestRotation.Inverse() * BoneRotation(NeckBone);
            const FVector NearEye = Head + Approach * 23.5;
            const FVector CloserEye = Head + Approach * 13.0;
            // Move relative to the starting head, not the displaced target, to avoid chasing the solver.
            bool bContinuous = true;
            const auto MoveAndHold = [&](FVector From, FVector To, int32 ApproachFrames, int32 HoldFrames)
            {
                for (int32 Frame = 1; Frame <= ApproachFrames + HoldFrames; ++Frame)
                {
                    const FVector BeforeHead = MotionRig->GetBoneLocation(HeadBone);
                    const FQuat BeforeChest = BoneRotation(ChestBone);
                    ApplyView(FMath::Lerp(From, To, FMath::Min(1.0, double(Frame) / ApproachFrames)));
                    bContinuous &= SupportIsFixed()
                        && FVector::Dist(BeforeHead, MotionRig->GetBoneLocation(HeadBone)) < 1.1
                        && BeforeChest.AngularDistance(BoneRotation(ChestBone)) < FMath::DegreesToRadians(0.8);
                }
            };
            MoveAndHold(FarEye, NearEye, 72, 36);
            FVector YieldingHead = FVector::ZeroVector;
            FVector YieldingChest = FVector::ZeroVector;
            const bool bHasTargets = Companion->GetHandContactTargets(YieldingHead, YieldingChest);
            if (bLying)
            {
                TestTrue(TEXT("At the pillow, contact yields horizontally without lifting the head"),
                    bHasTargets && SupportIsFixed() && FVector::Dist2D(YieldingHead, Head) > 0.1
                    && FMath::IsNearlyEqual(YieldingHead.Z, Head.Z, 0.01));
            }
            else
            {
                const FQuat Chest = BoneRotation(ChestBone);
                const double ChestAngle = FMath::RadiansToDegrees(ChestRotation.AngularDistance(Chest));
                const double NeckAngle = FMath::RadiansToDegrees(RelativeNeck.AngularDistance(Chest.Inverse() * BoneRotation(NeckBone)));
                const double Retreat = (Head - YieldingHead) | Approach;
                TestTrue(FString::Printf(TEXT("Light pressure yields at the neck first (neck %.2f deg, chest %.2f deg, retreat %.2f cm)"),
                    NeckAngle, ChestAngle, Retreat), bHasTargets && SupportIsFixed() && Retreat > 0.2
                    && NeckAngle > ChestAngle && NeckAngle <= 7.1 && ChestAngle < 1.6);
            }

            MoveAndHold(NearEye, CloserEye, 36, 51);
            TestTrue(TEXT("Increasing contact preserves feet, pelvis, seat, opacity and bounded joint speeds"), bContinuous);
            const bool bDeepTargets = Companion->GetHandContactTargets(YieldingHead, YieldingChest);
            const double Gap = FVector::Dist(YieldingHead, CloserEye);
            const double Lean = FMath::RadiansToDegrees(ChestRotation.AngularDistance(BoneRotation(ChestBone)));
            if (bLying)
            {
                TestTrue(TEXT("Deep pillow contact stays on the mattress without activating lap support"),
                    bDeepTargets && Gap > 13.0 && FMath::IsNearlyEqual(YieldingHead.Z, Head.Z, 0.01)
                    && MotionRig->GetLapSupport() < 0.01 && Lean <= 6.1);
            }
            else
            {
                TestTrue(FString::Printf(TEXT("Deep seated contact builds clearance gradually (gap %.2f cm, lean %.2f deg)"), Gap, Lean),
                    bDeepTargets && Gap >= 19.5 && Lean > 0.1 && Lean <= 6.1);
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
            for (int32 Frame = 0; Frame < 144; ++Frame) { ApplyView(Viewer); }
            TestTrue(TEXT("Backing away releases the pressure without losing the support pose"),
                SupportIsFixed() && Companion->GetHandContactTargets(YieldingHead, YieldingChest)
                && YieldingHead.Equals(Head, 0.5) && MotionRig->GetCheekContact() < 0.02);
        };
        const auto Silent = [](const FPillowCareSound& Cue)
        {
            return Cue.Hair == 0.0f && Cue.Cloth == 0.0f && Cue.Breath == 0.0f && Cue.Heart == 0.0f;
        };
        const auto VerifyCheekContact = [&]
        {
            ApplyView(Viewer);
            FVector Skull, Torso;
            if (!TestTrue(TEXT("Cheek contact starts from an unobstructed face"), Companion->GetHandContactTargets(Skull, Torso)))
            {
                return;
            }
            const auto SupportIsFixed = CaptureSupport();
            const FVector Forward = Companion->GetForwardVector();
            const FVector Side = Companion->GetRightVector();
            const FQuat Chest = BoneRotation(ChestBone);
            bool bSteady = true;
            bool bBlended = false;
            double MinimumContact = 1.0;
            float MinimumLidClosure = 1.0f;
            for (int32 Frame = 0; Frame < 180; ++Frame)
            {
                // Approach one cheek, then move sideways several times across the contact patch.
                const double Distance = FMath::Lerp(50.0, 16.0, FMath::SmoothStep(0.0, 54.0, double(Frame)));
                const double Stroke = 2.0 * FMath::Sin(2.0 * UE_DOUBLE_PI * Frame / 60.0);
                const FVector BeforeHead = MotionRig->GetBoneLocation(HeadBone);
                ApplyView(Skull + Forward * Distance + Side * (5.0 + Stroke));
                const double Contact = MotionRig->GetCheekContact();
                bBlended |= Contact > 0.01 && Contact < 0.95;
                bSteady &= SupportIsFixed() && MotionRig->GetLapSupport() < 0.01
                    && FVector::Dist(BeforeHead, MotionRig->GetBoneLocation(HeadBone)) < 1.1
                    && Chest.AngularDistance(BoneRotation(ChestBone)) <= FMath::DegreesToRadians(6.1);
                if (Frame >= 108)
                {
                    MinimumContact = FMath::Min(MinimumContact, Contact);
                    MinimumLidClosure = FMath::Min(MinimumLidClosure, MotionRig->GetMorphTarget(TEXT("Blink")));
                }
            }
            TestTrue(FString::Printf(TEXT("A cheek rub stays engaged through direction changes (minimum %.2f)"), MinimumContact),
                bBlended && bSteady && MinimumContact > 0.25);
            TestTrue(TEXT("Sustained cheek contact visibly softens the eyelids"), MinimumLidClosure > 0.25f);
            ApplyView(Viewer);
            TestTrue(TEXT("Cheek contact eases out on release"), MotionRig->GetCheekContact() > 0.01);
            for (int32 Frame = 0; Frame < 144; ++Frame) { ApplyView(Viewer); }
            FVector RelaxedHead;
            TestTrue(TEXT("Cheek contact releases and the head settles over the original seat"),
                MotionRig->GetCheekContact() < 0.02 && SupportIsFixed() && Companion->GetHandContactTargets(RelaxedHead, Torso)
                && RelaxedHead.Equals(Skull, 0.5));

            // Hold the input still after the approach. Motion during this interval must come from the rig,
            // not from following a moving target or from the initial collision impulse.
            for (const double Sign : {-1.0, 1.0})
            {
                Companion->Place(Seat, FVector::RightVector);
                ApplyView(Viewer);
                const FVector Cheek = Skull + Forward * 20.0 + Side * (10.0 * Sign);
                float PeakCloth = 0.0f, PeakBreath = 0.0f;
                double Peak = 0.0, HeadTurn = 0.0, MaxStep = 0.0, NeutralGap = 0.0, TowardViewer = 0.0;
                bool bPaused = false, bStillSeated = true;
                FQuat Neutral = BoneRotation(HeadBone);
                for (int32 Frame = 0; Frame < 324; ++Frame)
                {
                    const FQuat Before = BoneRotation(HeadBone);
                    ApplyView(Cheek);
                    const FQuat Now = BoneRotation(HeadBone);
                    const double Weight = MotionRig->GetNuzzleWeight();
                    const auto Cue = Companion->SampleCareSound(Cheek, Side);
                    PeakCloth = FMath::Max(PeakCloth, Cue.Cloth);
                    PeakBreath = FMath::Max(PeakBreath, Cue.Breath);
                    bStillSeated &= Cue.Hair == 0.0f && Cue.Heart == 0.0f && (Frame >= 26 || Silent(Cue));
                    FVector Center;
                    if (!MotionRig->GetActivityHead(Center)) { bStillSeated = false; break; }
                    const double Gap = FVector::Distance(Cheek, Center);
                    if (Frame < 26)
                    {
                        bStillSeated &= Weight < 0.01;
                        Neutral = Now;
                        NeutralGap = Gap;
                    }
                    if (Weight > 0.50)
                    {
                        HeadTurn = FMath::Max(HeadTurn, FMath::RadiansToDegrees(Neutral.AngularDistance(Now)));
                        TowardViewer = FMath::Max(TowardViewer, NeutralGap - Gap);
                    }
                    Peak = FMath::Max(Peak, Weight);
                    MaxStep = FMath::Max(MaxStep, FMath::RadiansToDegrees(Before.AngularDistance(Now)));
                    bPaused |= Peak > 0.5 && Weight < 0.01 && MotionRig->GetCheekContact() > 0.9;
                    bStillSeated &= SupportIsFixed() && MotionRig->GetCaressWeight() < 0.01;
                }
                TestTrue(FString::Printf(TEXT("Stationary cheek %.0f gets a delayed nuzzle then a pause (closer %.2f cm, head %.2f deg, step %.2f deg)"),
                    Sign, TowardViewer, HeadTurn, MaxStep),
                    bStillSeated && bPaused && TowardViewer > 0.35 && HeadTurn > 0.6 && MaxStep < 1.5);
                TestTrue(TEXT("Cheek response mixes a short rustle with exhalation"), PeakCloth > 0.3f && PeakBreath > 0.1f);
                for (int32 Frame = 0; Frame < 120; ++Frame) { ApplyView(Viewer); }
                TestTrue(TEXT("Leaving the cheek clears both contact and the response"),
                    MotionRig->GetNuzzleWeight() < 0.01 && MotionRig->GetCheekContact() < 0.01);
            }
            Companion->Place(Seat, FVector::RightVector);
            double GlancingResponse = 0.0;
            for (int32 Frame = 0; Frame < 108; ++Frame)
            {
                ApplyView(Frame < 12 ? Skull + Forward * 20.0 + Side * 10.0 : Viewer);
                GlancingResponse = FMath::Max(GlancingResponse, MotionRig->GetNuzzleWeight());
            }
            TestTrue(TEXT("A passing cheek never starts a delayed nuzzle"), GlancingResponse < 0.01);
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
                bool bStillAsleep = true;
                for (int32 Frame = 0; Frame < 216; ++Frame)
                {
                    ApplyView(RestHead + MattressSide * 21.0);
                    bStillAsleep &= MotionRig->GetNuzzleWeight() < 0.01 && MotionRig->GetCaressWeight() < 0.01
                        && MotionRig->GetMorphTarget(TEXT("Blink")) > 0.98f;
                }
                TestTrue(TEXT("Close contact on the pillow does not start either seated response"), bStillAsleep);
                for (int32 Frame = 0; Frame < 120; ++Frame) { ApplyView(Viewer); }
            }
        }

        Companion->TransitionTo(Mattress, EPillowCompanionPose::Prone, {});
        // Follow the whole turn at 30 Hz. Checking only the two rest poses
        // misses a wrist half-turn and an elbow pole change in the middle.
        const FName LowerHand(TEXT("J_Bip_L_Hand"));
        const FName LowerElbow(TEXT("J_Bip_L_LowerArm"));
        MotionRig->RefreshBoneTransforms();
        FQuat PreviousWrist = MotionRig->GetBoneQuaternion(LowerHand);
        FVector PreviousElbow = MotionRig->GetBoneLocation(LowerElbow);
        double LargestWristStep = 0.0;
        double LargestElbowStep = 0.0;
        for (int32 Frame = 0; Frame < 122; ++Frame)
        {
            AdvanceInFrames(1);
            MotionRig->RefreshBoneTransforms();
            const FQuat Wrist = MotionRig->GetBoneQuaternion(LowerHand);
            const FVector Elbow = MotionRig->GetBoneLocation(LowerElbow);
            LargestWristStep = FMath::Max(LargestWristStep, FMath::RadiansToDegrees(PreviousWrist.AngularDistance(Wrist)));
            LargestElbowStep = FMath::Max(LargestElbowStep, FVector::Distance(PreviousElbow, Elbow));
            PreviousWrist = Wrist;
            PreviousElbow = Elbow;
        }
        TestTrue(FString::Printf(TEXT("The lower wrist and elbow roll continuously (%.1f deg, %.2f cm per frame)"),
            LargestWristStep, LargestElbowStep), LargestWristStep < 30.0 && LargestElbowStep < 4.0);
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
        VerifySuddenApproach(TEXT("Seated shoulder"), false);
        Companion->Place(Seat, FVector::RightVector);
        VerifySuddenApproach(TEXT("Rear collar"), true);
        Companion->Place(Seat, FVector::RightVector);
        VerifyCheekContact();

        // A supported head stays on the thighs beyond the 24 s autonomous recline timer.
        Companion->Place(Seat, FVector::RightVector);
        Companion->SetAutonomous(true);
        const FVector Forward = Companion->GetForwardVector();
        const FPillowStarsBedOccluder Bed{Seat - Forward * 75.0 - FVector::UpVector * 11.0, Forward, FVector(85, 92, 11)};
        Companion->SetActivityContext(Bed, false, 0.0f, false, Forward);
        const FVector OffLap = Seat + Forward * 130.0 + FVector::UpVector * 75.0;
        ApplyView(OffLap);
        const auto LapIsFixed = CaptureSupport();
        const auto Thigh = [&](FName Upper, FName Knee)
        {
            return FMath::Lerp(MotionRig->GetBoneLocation(Upper), MotionRig->GetBoneLocation(Knee), 0.64);
        };
        const FVector LeftThigh = Thigh(TEXT("J_Bip_L_UpperLeg"), TEXT("J_Bip_L_LowerLeg"));
        const FVector RightThigh = Thigh(TEXT("J_Bip_R_UpperLeg"), TEXT("J_Bip_R_LowerLeg"));
        const FVector LapEye = (LeftThigh + RightThigh) * 0.5 + FVector::UpVector * 16.0;
        const FVector Across = (RightThigh - LeftThigh).GetSafeNormal2D();
        const FName LeftHandBone(TEXT("J_Bip_L_Hand")), RightHandBone(TEXT("J_Bip_R_Hand"));
        const FName LeftKnuckle(TEXT("J_Bip_L_Middle1")), RightKnuckle(TEXT("J_Bip_R_Middle1"));
        const auto Palm = [&](bool bLeft)
        {
            return FMath::Lerp(MotionRig->GetBoneLocation(bLeft ? LeftHandBone : RightHandBone),
                MotionRig->GetBoneLocation(bLeft ? LeftKnuckle : RightKnuckle), 0.65);
        };
        const FVector LeftHand = MotionRig->GetBoneLocation(LeftHandBone);
        const FVector RightHand = MotionRig->GetBoneLocation(RightHandBone);
        const auto TickActivity = [&](const FVector& Eye)
        {
            Companion->Advance(0.05f, Eye);
            MotionRig->RefreshBoneTransforms();
        };
        TestTrue(TEXT("A seated companion can offer her lap"), Companion->OfferLap());
        for (int32 Frame = 0; Frame < 500; ++Frame) { TickActivity(OffLap); }
        TestTrue(TEXT("An invitation opens the hands and defers autonomous rest without faking touch"),
            MotionRig->IsOfferingLap() && MotionRig->GetLapSupport() == 0.0 && MotionRig->GetCaressWeight() == 0.0
            && ((MotionRig->GetBoneLocation(RightHandBone) - RightHand) | Across) > 1.0
            && Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None
            && Silent(Companion->SampleCareSound(OffLap, Across)));
        for (int32 Frame = 0; Frame < 130; ++Frame) { TickActivity(OffLap); }
        TestFalse(TEXT("An unanswered invitation releases the seat"), MotionRig->HasCloseContact());
        TestTrue(TEXT("A fresh invitation is available after timeout"), Companion->OfferLap());
        bool bLapSettled = true;
        bool bNoInterruption = true;
        bool bLapBlended = false;
        double MinimumSupport = 1.0;
        double MinimumWristTravel = TNumericLimits<double>::Max();
        int32 Bouts = 0, PausedFrames = 0, ContactFrames = 0, FirstStroke = 0, SecondStroke = 0;
        bool bReaching = false, bPausedBetween = false, bTrackingHeld = false;
        double MaxWristStep = 0.0;
        for (int32 Frame = 0; Frame < 600; ++Frame)
        {
            const FVector BeforeLeft = MotionRig->GetBoneLocation(LeftHandBone);
            const FVector BeforeRight = MotionRig->GetBoneLocation(RightHandBone);
            TickActivity(LapEye);
            const double Weight = MotionRig->GetLapSupport();
            const double Reach = MotionRig->GetCaressWeight();
            const FVector Left = MotionRig->GetBoneLocation(LeftHandBone);
            const FVector Right = MotionRig->GetBoneLocation(RightHandBone);
            MaxWristStep = FMath::Max3(MaxWristStep, FVector::Dist(BeforeLeft, Left), FVector::Dist(BeforeRight, Right));
            if (Frame < 10) { bLapSettled &= Reach < 0.01; }
            if (Reach > 0.8)
            {
                if (!bReaching)
                {
                    bPausedBetween |= Bouts > 0 && PausedFrames >= 16;
                    ++Bouts;
                    PausedFrames = 0;
                    bReaching = true;
                }
                const FVector L = Palm(true) - LapEye, R = Palm(false) - LapEye;
                const FVector Nearest = L.SquaredLength() < R.SquaredLength() ? L : R;
                if (Bouts == 1) { ++FirstStroke; }
                if (Bouts == 2) { ++SecondStroke; }
                ContactFrames += Nearest.Z > 6.0 && Nearest.Length() < 16.0;
                if (!bTrackingHeld)
                {
                    for (int32 Lost = 0; Lost < 3; ++Lost) { ApplyView(OffLap, false); }
                    bTrackingHeld = Left.Equals(MotionRig->GetBoneLocation(LeftHandBone), 0.02)
                        && Right.Equals(MotionRig->GetBoneLocation(RightHandBone), 0.02)
                        && FMath::IsNearlyEqual(Reach, MotionRig->GetCaressWeight(), 1.e-5);
                    TestTrue(TEXT("Tracking loss freezes the active stroke through repeated rig updates"), bTrackingHeld);
                    TestTrue(TEXT("Tracking loss immediately silences the frozen pose"),
                        Silent(Companion->SampleCareSound(LapEye, Across)));
                    if (!bTrackingHeld) { break; }
                }
            }
            else if (Reach < 0.01)
            {
                bReaching = false;
                ++PausedFrames;
            }
            bLapBlended |= Weight > 0.01 && Weight < 0.95;
            bNoInterruption &= Companion->ConsumeRestCue(true) == EPillowCompanionRestCue::None
                && !Companion->ConsumeSeatInvitation() && !Companion->IsTransitioningPose() && !Companion->IsLyingDown();
            if (Frame >= 24)
            {
                MinimumSupport = FMath::Min(MinimumSupport, Weight);
                const double LeftOut = (LeftHand - Left) | Across;
                const double RightOut = (Right - RightHand) | Across;
                // Both wrists rest clear between bouts. Only the stroking hand may leave the outside of the thigh.
                const double Outside = Reach < 0.01 ? FMath::Min(LeftOut, RightOut) : FMath::Max(LeftOut, RightOut);
                MinimumWristTravel = FMath::Min(MinimumWristTravel, Outside);
                bLapSettled &= LapIsFixed() && MotionRig->GetCheekContact() < 0.01 && MotionRig->ActivityPose.Dangle < 0.01
                    && MotionRig->ActivityPose.Invite < 0.01 && MotionRig->GestureStretch < 0.01 && MotionRig->GestureWave < 0.01
                    && MotionRig->GetNuzzleWeight() < 0.01 && MotionRig->GetHugWeight() == 0.0
                    && MotionRig->GetBellyWeight() == 0.0 && Companion->SampleCareSound(LapEye, Across).Heart == 0.0f;
            }
        }
        TestTrue(FString::Printf(TEXT("One hand strokes the crown in spaced bouts (%d bouts, %d contact frames, %.2f cm/step at 20 Hz)"),
            Bouts, ContactFrames, MaxWristStep), bTrackingHeld && Bouts >= 2 && Bouts <= 5 && bPausedBetween
            && ContactFrames >= 16 && MaxWristStep < 6.0);
        TestTrue(TEXT("A shorter second stroke follows the longer greeting"), SecondStroke > 8 && FirstStroke > SecondStroke + 8);
        TestTrue(FString::Printf(TEXT("Lap support blends in and resting wrists clear the head (weight %.2f, outward %.2f cm)"),
            MinimumSupport, MinimumWristTravel), bLapBlended && MinimumSupport > 0.55 && MinimumWristTravel > 1.0);
        TestTrue(TEXT("Thirty seconds on the lap keep legs still and suspend gestures and autonomous bed transfers"),
            bLapSettled && bNoInterruption && !MotionRig->IsOfferingLap());
        ApplyView(OffLap);
        TestTrue(TEXT("Lap support eases out after the viewer lifts their head"), MotionRig->GetLapSupport() > 0.01);
        EPillowCompanionRestCue AfterLap = EPillowCompanionRestCue::None;
        int32 QuietFrames = 0;
        while (QuietFrames < 540 && AfterLap == EPillowCompanionRestCue::None)
        {
            TickActivity(OffLap);
            ++QuietFrames;
            AfterLap = Companion->ConsumeRestCue(true);
        }
        TestTrue(TEXT("Leaving the lap starts a fresh quiet interval before autonomous rest"),
            MotionRig->GetLapSupport() < 0.01 && MotionRig->GetCaressWeight() < 0.01
            && QuietFrames >= 470 && AfterLap == EPillowCompanionRestCue::ReadInBed);
        Companion->SetAutonomous(false);

        // Use each animated shoulder and the skull, with the character facing across the room.
        for (const int32 Side : {-1, 0, 1})
        {
            Companion->Place(Seat, Forward);
            Companion->SetActivityContext(Bed, false, 0.5f, false, Forward);
            ApplyView(OffLap);
            const auto Fixed = CaptureSupport();
            FVector Skull;
            if (!TestTrue(TEXT("Head center available"), MotionRig->GetActivityHead(Skull))) { break; }
            const FVector Joint = MotionRig->GetBoneLocation(Side < 0 ? TEXT("J_Bip_L_UpperArm") : TEXT("J_Bip_R_UpperArm"));
            const FVector Up = FVector::UpVector;
            const FVector Eye = Side ? Joint + Across * (Side * 7.0) + Forward * 9.0
                + Up * FMath::Clamp(Skull.Z - Joint.Z - 7.0, 10.0, 14.0) : Skull + Forward * 18.0 + Up * 12.0;
            const auto Weight = [&] { return Side ? MotionRig->GetShoulderWeight() : MotionRig->GetForeheadWeight(); };
            bool bClean = true;
            for (int32 Frame = 0; Frame < 25; ++Frame)
            {
                TickActivity(Frame < 4 ? Eye : OffLap);
                bClean &= Weight() == 0.0 && Silent(Companion->SampleCareSound(Eye, Across));
            }
            TestTrue(TEXT("A pass through the contact area makes no delayed response"), bClean);
            double Peak = 0.0, Turn = 0.0;
            float Cloth = 0.0f, Air = 0.0f;
            FQuat Before = BoneRotation(HeadBone);
            for (int32 Frame = 0; Frame < 150; ++Frame)
            {
                TickActivity(Eye);
                const auto Cue = Companion->SampleCareSound(Eye, Across);
                Cloth = FMath::Max(Cloth, Cue.Cloth);
                Air = FMath::Max(Air, Cue.Breath);
                Peak = FMath::Max(Peak, Weight());
                bClean &= Fixed() && Cue.Hair == 0.0f && Cue.Heart == 0.0f && MotionRig->GetNuzzleWeight() == 0.0
                    && MotionRig->GetCaressWeight() == 0.0 && (Frame >= 8 || Silent(Cue));
                if (Frame == 7) { Before = BoneRotation(HeadBone); }
                if (Weight() > 0.8)
                {
                    const FRotator Change = (BoneRotation(HeadBone) * Before.Inverse()).Rotator();
                    Turn = FMath::Max(Turn, Side ? Change.Roll * Side : -Change.Pitch);
                }
                if (Side && Cue.Cloth > 0.3f)
                {
                    bClean &= Cue.Pan * Side < -0.12f
                        && FMath::IsNearlyEqual(Cue.Pan, -Companion->SampleCareSound(Eye, -Across).Pan);
                }
            }
            TestTrue(FString::Printf(TEXT("Shoulder (%d) or forehead (0) response: weight %.2f, roll/nod %.2f, cloth %.2f, breath %.2f"),
                Side, Peak, Turn, Cloth, Air), bClean && Peak > 0.9 && Turn > 1.0 && Air > 0.25f && (Side ? Cloth > 0.5f : Cloth == 0.0f));
            for (int32 Frame = 0; Frame < 25; ++Frame) { TickActivity(OffLap); }
            TestTrue(TEXT("Leaving the shoulder or forehead releases the contact"), !MotionRig->HasCloseContact()
                && Silent(Companion->SampleCareSound(Eye, Across)));
        }

        // Record both points before either animation moves the spine. The tracked viewer stays
        // fixed in the room, including when the companion leans in or exhales.
        {
            Companion->Place(Seat, Forward);
            Companion->SetActivityContext(Bed, false, 0.5f, false, Forward);
            ApplyView(OffLap);
            const auto Fixed = CaptureSupport();
            const FVector Hip = MotionRig->GetBoneLocation(HipsBone);
            const FVector Neck = MotionRig->GetBoneLocation(TEXT("J_Bip_C_Neck"));
            const FVector ChestEye = FMath::Lerp(Hip, Neck, 0.70) + Forward * 23.0 + Across * 3.0;
            const FVector BellyEye = FMath::Lerp(Hip, Neck, 0.34) + Forward * 23.0 - Across * 3.0;
            const auto Released = [&] { return MotionRig->GetHugWeight() == 0.0 && MotionRig->GetBellyWeight() == 0.0; };
            for (const FVector& Eye : {ChestEye, BellyEye})
            {
                bool bIgnored = true;
                for (int32 Frame = 0; Frame < 90; ++Frame)
                {
                    const bool bBehind = Frame >= 25 && Frame < 65;
                    const FVector View = Frame < 4 ? Eye : (bBehind ? Eye - Forward * 46.0 : OffLap);
                    TickActivity(View);
                    bIgnored &= Released() && Silent(Companion->SampleCareSound(View, Across));
                }
                TestTrue(TEXT("Passing the torso or waiting behind it elicits no close response"), bIgnored);
            }

            const FVector LeftRest = Palm(true), RightRest = Palm(false);
            const FQuat HeadRest = BoneRotation(HeadBone);
            // Switch directly from chest to abdomen. The old arm can withdraw but its
            // heartbeat must stop even while the second point is still being qualified.
            for (const bool bChest : {true, false})
            {
                const FVector Eye = bChest ? ChestEye : BellyEye;
                int32 HeldFrames = 0;
                double ArmTravel = 0.0, Bow = 0.0;
                float Heart = 0.0f, Cloth = 0.0f, Breath = 0.0f;
                bool bClean = true;
                for (int32 Frame = 0; Frame < 150; ++Frame)
                {
                    TickActivity(Eye);
                    const auto Cue = Companion->SampleCareSound(Eye, Across);
                    Heart = FMath::Max(Heart, Cue.Heart);
                    Cloth = FMath::Max(Cloth, Cue.Cloth);
                    Breath = FMath::Max(Breath, Cue.Breath);
                    const double Weight = bChest ? MotionRig->GetHugWeight() : MotionRig->GetBellyWeight();
                    bClean &= Fixed() && Cue.Heart >= 0.0f && Cue.Heart <= 1.0f && (bChest || Cue.Heart == 0.0f)
                        && MotionRig->GetLapSupport() == 0.0 && MotionRig->GetCaressWeight() == 0.0
                        && MotionRig->GetShoulderWeight() == 0.0 && MotionRig->GetNuzzleWeight() == 0.0
                        && MotionRig->GetForeheadWeight() == 0.0 && (Frame >= 8 || (Weight == 0.0 && Silent(Cue)));
                    if (Weight < 0.8) { continue; }
                    ++HeldFrames;
                    ArmTravel = FMath::Max3(ArmTravel, FVector::Dist(LeftRest, Palm(true)), FVector::Dist(RightRest, Palm(false)));
                    Bow = FMath::Max(Bow, -(BoneRotation(HeadBone) * HeadRest.Inverse()).Rotator().Pitch);
                }
                TestTrue(FString::Printf(TEXT("%s at 20 Hz: %d held frames, hand %.1f cm, bow %.1f deg, heart %.2f, cloth %.2f, air %.2f"),
                    bChest ? TEXT("Chest") : TEXT("Abdomen"), HeldFrames, ArmTravel, Bow, Heart, Cloth, Breath),
                    bClean && HeldFrames >= 10 && Cloth > 0.01f && Breath > 0.01f
                    && (bChest ? Heart > 0.01f && ArmTravel > 3.0 : Bow > 1.0));
            }
            // The seated abdomen is only a few centimetres above the lap on shorter rigs.
            const FVector OnThigh = LeftThigh + FVector::UpVector * 14.0;
            bool bReturnedToLap = false;
            for (int32 Frame = 0; Frame < 100; ++Frame)
            {
                TickActivity(OnThigh);
                bReturnedToLap |= Released() && MotionRig->GetCaressWeight() > 0.8
                    && Companion->SampleCareSound(OnThigh, Across).Hair > 0.1f;
            }
            TestTrue(TEXT("Moving from the abdomen onto a thigh hands the response back to lap care"), bReturnedToLap);
            for (int32 Frame = 0; Frame < 30; ++Frame) { TickActivity(OffLap); }
            TestTrue(TEXT("Moving away clears close contact and stops its audio"),
                Released() && !MotionRig->HasCloseContact() && Silent(Companion->SampleCareSound(OnThigh, Across)));

            // Settle just above or below the divide. Ordinary tracking noise
            // must not drop a hug or start a heartbeat during the lower nod.
            const FVector Divide = FMath::Lerp(Hip, Neck, 0.52) + Forward * 23.0;
            for (const double Direction : {-1.0, 1.0})
            {
                for (int32 Frame = 0; Frame < 53; ++Frame)
                {
                    TickActivity(Divide + FVector::UpVector * (Direction * 1.7));
                }
                bool bSteady = true;
                for (int32 Frame = 0; Frame < 33; ++Frame)
                {
                    const FVector Eye = Divide + FVector::UpVector * (Frame % 2 ? 0.75 : -0.75);
                    TickActivity(Eye);
                    const float Pulse = Companion->SampleCareSound(Eye, Across).Heart;
                    bSteady &= Direction > 0.0 ? MotionRig->GetHugWeight() > 0.9 && Pulse > 0.9f
                        : MotionRig->GetBellyWeight() > 0.9 && Pulse == 0.0f;
                }
                TestTrue(TEXT("A still viewer near the chest and abdomen boundary keeps the same response"), bSteady);
                for (int32 Frame = 0; Frame < 30; ++Frame) { TickActivity(OffLap); }
            }
        }

        // Test each thigh separately at headset rate. On the right the viewer also rolls their head.
        // Interrupt in mid-stroke, while the hand would otherwise still follow its target.
        for (const bool bLeft : {true, false})
        {
            Companion->Place(Seat, Forward);
            Companion->SetActivityContext(Bed, false, 0.0f, false, Forward);
            ApplyView(OffLap);
            const auto Fixed = CaptureSupport();
            const FVector Eye = (bLeft ? LeftThigh : RightThigh) + FVector::UpVector * 16.0;
            const FVector Up = bLeft ? FVector::UpVector : (FVector::UpVector + Across * 0.50).GetSafeNormal();
            const FName Wrist = bLeft ? LeftHandBone : RightHandBone;
            const auto Step = [&](const FVector& Position)
            {
                const FVector Before = MotionRig->GetBoneLocation(Wrist);
                Companion->Advance(1.0f / 72.0f, Position, true, Up);
                MotionRig->RefreshBoneTransforms();
                return FVector::Dist(Before, MotionRig->GetBoneLocation(Wrist));
            };
            FBox Stroke(ForceInit);
            int32 AtCrown = 0;
            float Hair = 0.0f;
            double LargestStep = 0.0, Closest = 100.0, FarthestLift = 0.0;
            bool bOtherHandClear = true;
            for (int32 Frame = 0; Frame < 190; ++Frame)
            {
                LargestStep = FMath::Max(LargestStep, Step(Eye));
                const auto Cue = Companion->SampleCareSound(Eye, Across);
                Hair = FMath::Max(Hair, Cue.Hair);
                bOtherHandClear &= Cue.Cloth == 0.0f && Cue.Heart == 0.0f && (Frame >= 50 || Silent(Cue));
                if (MotionRig->GetCaressWeight() < 0.95) { continue; }
                const FVector Contact = Palm(bLeft) - Eye;
                Closest = FMath::Min(Closest, Contact.Length());
                bOtherHandClear &= FVector::Dist(Palm(!bLeft), Eye) > 17.0;
                if ((Contact | Up) > 6.0 && Contact.Length() < 16.0)
                {
                    Stroke += Contact;
                    ++AtCrown;
                }
            }
            const double Travel = AtCrown > 0 ? Stroke.GetSize().Length() : 0.0;
            TestTrue(FString::Printf(TEXT("Thigh %d uses the near palm to stroke the crown (%d frames, closest %.2f cm, excursion %.2f cm)"),
                bLeft ? 0 : 1, AtCrown, Closest, Travel), Fixed() && bOtherHandClear && AtCrown >= 18 && Travel > 0.8
                && Closest > 7.5 && MotionRig->GetCaressWeight() > 0.5);
            const FVector AtLift = Palm(bLeft);
            TestTrue(TEXT("A stroke on either thigh brushes hair and a tracking jump rejects stale sound"),
                Hair > 0.4f && Silent(Companion->SampleCareSound(OffLap, Across)));
            for (int32 Frame = 1; Frame <= 108; ++Frame)
            {
                const double Lift = FMath::SmoothStep(0.0, 18.0, double(Frame));
                LargestStep = FMath::Max(LargestStep, Step(Eye + (Forward * 26.0 + FVector::UpVector * 38.0) * Lift));
                FarthestLift = FMath::Max(FarthestLift, Palm(bLeft).Z - AtLift.Z);
            }
            TestTrue(FString::Printf(TEXT("Withdrawal releases the stroke instead of following the head (rise %.2f cm, wrist %.2f cm/frame)"),
                FarthestLift, LargestStep), FarthestLift < 10.0 && LargestStep < 2.5 && Fixed()
                && MotionRig->GetCaressWeight() < 0.01 && MotionRig->GetLapSupport() < 0.01);
        }
        // A reclined viewer can roll either way. Inspect the entire rise and return, not only the hold.
        for (const FVector& Up : {Across, -Across, Forward, -Forward, FVector::UpVector})
        {
            Companion->Place(Seat, Forward);
            Companion->SetActivityContext(Bed, false, 0.0f, false, FVector::UpVector);
            ApplyView(OffLap);
            const bool bOuterEdge = Up.Z > 0.99;
            const FVector Eye = LeftThigh + FVector::UpVector * 16.0 - Across * (bOuterEdge ? 8.0 : 0.0);
            double MinPalm = 100.0, MinDigit = 100.0, TowardCrown = 0.0;
            for (int32 Frame = 0; Frame < 380; ++Frame)
            {
                Companion->Advance(1.0f / 72.0f, Eye, true, Up);
                MotionRig->RefreshBoneTransforms();
                if (MotionRig->GetCaressWeight() <= 0.0) { continue; }
                const FVector Offset = Palm(true) - Eye;
                MinPalm = FMath::Min(MinPalm, Offset.Length());
                if (MotionRig->GetCaressWeight() > 0.95) { TowardCrown = FMath::Max(TowardCrown, Offset | Up); }
                for (const FName Bone : {FName(TEXT("J_Bip_L_Index3")), FName(TEXT("J_Bip_L_Middle3")), LeftKnuckle})
                {
                    MinDigit = FMath::Min(MinDigit, FVector::Dist(MotionRig->GetBoneLocation(Bone), Eye));
                }
            }
            TestTrue(FString::Printf(TEXT("Reclined head %s: palm %.2f cm, fingers %.2f cm, toward crown %.2f cm"),
                *Up.ToString(), MinPalm, MinDigit, TowardCrown), MinPalm > 10.0 && MinDigit > 8.0 && TowardCrown > 3.0);
        }
        Companion->Place(Seat, Forward);
        Companion->SetActivityContext(Bed, false, 0.0f, false, Forward, EPillowCompanionRoutine::Quiet);
        bool bQuietLap = true;
        for (int32 Frame = 0; Frame < 100; ++Frame)
        {
            TickActivity(LapEye);
            bQuietLap &= MotionRig->GetCaressWeight() <= 0.0 && Silent(Companion->SampleCareSound(LapEye, Across));
        }
        TestTrue(TEXT("Wind-down keeps lap support without starting a stroke"), bQuietLap && MotionRig->GetLapSupport() > 0.95);

        Companion->SetActivityContext({}, false, 0.0f);
        Companion->Place(Seat, FVector::RightVector);
        if (TestTrue(TEXT("The motion rig can enter through a doorway"), Companion->BeginDoorEntrance(FTransform::Identity)))
        {
            VerifySuddenApproach(TEXT("Entrance shoulder"), false);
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

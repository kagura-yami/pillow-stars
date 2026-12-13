#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Box2D.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionEntranceTest, "PillowStars.Companion.Entrance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
UWorld* FindCompanionGameWorld()
{
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld())
        {
            return Context.World();
        }
    }
    return nullptr;
}
}

bool FPillowStarsCompanionEntranceTest::RunTest(const FString& Parameters)
{
    UWorld* World = FindCompanionGameWorld();
    if (!TestNotNull(TEXT("Game world for the doorway entrance"), World))
    {
        return false;
    }

    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    UPillowStarsCompanionRig* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    const FPillowStarsBedOccluder Bed{FVector(150.0, 140.0, 26.0), FVector::RightVector, FVector(58.0, 92.0, 26.0)};
    if (!TestTrue(TEXT("The authored rig begins a doorway entrance"), Rig && Companion->BeginDoorEntrance(FTransform::Identity, Bed)))
    {
        Owner->Destroy();
        return false;
    }
    const auto HasBedMask = [Rig, &Bed]
    {
        const int32 Slots = Rig->GetNumMaterials();
        for (int32 Slot = 0; Slot < Slots; ++Slot)
        {
            UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Rig->GetMaterial(Slot));
            if (!Material || !FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("CompanionBedEnabled")), 1.0f)
                || !Material->K2_GetVectorParameterValue(TEXT("CompanionBedCenter")).Equals(FLinearColor(Bed.Center)))
            {
                return false;
            }
        }
        return Slots > 0;
    };
    TestTrue(TEXT("The standing rig receives the calibrated bed mask as soon as the door opens"), HasBedMask());

    const FName LeftFoot(TEXT("J_Bip_L_Foot"));
    const FName RightFoot(TEXT("J_Bip_R_Foot"));
    const FName LeftHand(TEXT("J_Bip_L_Hand"));
    const FName RightHand(TEXT("J_Bip_R_Hand"));
    const FName LeftShoulder(TEXT("J_Bip_L_UpperArm"));
    const FName RightShoulder(TEXT("J_Bip_R_UpperArm"));
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const FName HeadBone(TEXT("J_Bip_C_Head"));
    FVector Viewer(280.0, 250.0, 150.0);
    const auto Tick = [&]
    {
        Companion->Advance(1.0f / 60.0f, Viewer);
        Rig->RefreshBoneTransforms();
    };
    const auto Walk = [&](double Distance)
    {
        const FTransform Floor(FVector(Distance, 0.0, 0.0));
        const TOptional<FVector> Contact = Companion->SetDoorWalkFrame(Floor, Distance, 1.0);
        Tick();
        return Contact;
    };
    const FVector Handle(33.0, 26.0, 106.0);
    Companion->SetDoorEntranceFrame(FTransform::Identity, 0.0, 0.0, 1.0, 0.0, Handle);
    Tick();
    const double HandleGap = FVector::Distance(Handle, Rig->GetBoneLocation(RightHand));
    TestTrue(FString::Printf(TEXT("The opening gesture reaches the aligned knob (%.2f cm wrist gap)"), HandleGap), HandleGap < 9.0);
    const FVector SwingingHandle(33.0, -1.5, 106.0);
    Companion->SetDoorEntranceFrame(FTransform::Identity, 0.0, 0.0, 1.0, 0.0, SwingingHandle);
    Tick();
    const double SameHandGap = FVector::Distance(SwingingHandle, Rig->GetBoneLocation(RightHand));
    TestTrue(FString::Printf(TEXT("The right wrist keeps the latch when the knob crosses the centerline (%.2f cm wrist gap)"),
        SameHandGap), SameHandGap < 9.0);

    const FVector LaunchSupport = Rig->GetBoneLocation(LeftFoot);
    double LaunchDrift = 0.0;
    double Travel = 0.0;
    for (int32 Frame = 1; Frame <= 20; ++Frame)
    {
        const double Speed = 150.0 * Frame / 60.0;
        Travel += Speed / 60.0;
        Companion->SetDoorWalkFrame(FTransform(FVector(Travel, 0.0, 0.0)), Travel, Speed / 84.0);
        Tick();
        LaunchDrift = FMath::Max(LaunchDrift, FVector::Dist2D(LaunchSupport, Rig->GetBoneLocation(LeftFoot)));
    }
    TestTrue(FString::Printf(TEXT("The supporting shoe stays planted through takeoff (%.1f cm drift)"), LaunchDrift), LaunchDrift < 5.0);

    const double CycleCm = UPillowStarsCompanion::WalkCycleCm;
    constexpr int32 FramesPerCycle = 80;
    constexpr int32 WarmupFrames = 21;
    struct FWalkSample
    {
        FVector Feet[2];
        FVector Pelvis;
        FVector2D WristSwing;
    };
    TArray<FWalkSample> Samples;
    int32 WalkContacts = 0;
    bool bWalkContactsOnFloor = true;
    FBox PelvisBounds(ForceInit);
    FBox2D WristBounds(ForceInit);
    FBox2D FlexionBounds(ForceInit);
    const auto ElbowFlexion = [Rig](FName Shoulder, FName Elbow, FName Wrist)
    {
        const FVector Bend = Rig->GetBoneLocation(Elbow);
        const FVector Upper = (Bend - Rig->GetBoneLocation(Shoulder)).GetSafeNormal();
        const FVector Lower = (Rig->GetBoneLocation(Wrist) - Bend).GetSafeNormal();
        return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Upper | Lower, -1.0, 1.0)));
    };
    for (int32 Frame = 0; Frame <= 2 * FramesPerCycle; ++Frame)
    {
        const double TravelCm = Travel + CycleCm * Frame / FramesPerCycle;
        if (const TOptional<FVector> Contact = Walk(TravelCm))
        {
            ++WalkContacts;
            bWalkContactsOnFloor &= FMath::IsNearlyZero(Contact->Z) && FMath::Abs(Contact->X - TravelCm) < 70.0;
        }
        if (Frame >= WarmupFrames)
        {
            const FWalkSample Sample{{Rig->GetBoneLocation(LeftFoot), Rig->GetBoneLocation(RightFoot)}, Rig->GetBoneLocation(Hips),
                FVector2D(Rig->GetBoneLocation(LeftHand).X - Rig->GetBoneLocation(LeftShoulder).X,
                    Rig->GetBoneLocation(RightHand).X - Rig->GetBoneLocation(RightShoulder).X)};
            Samples.Add(Sample);
            PelvisBounds += Sample.Pelvis - FVector(TravelCm, 0.0, 0.0);
            WristBounds += Sample.WristSwing;
            FlexionBounds += FVector2D(ElbowFlexion(LeftShoulder, TEXT("J_Bip_L_LowerArm"), LeftHand),
                ElbowFlexion(RightShoulder, TEXT("J_Bip_R_LowerArm"), RightHand));
        }
    }

    for (int32 Side = 0; Side < 2; ++Side)
    {
        double Lowest = TNumericLimits<double>::Max();
        double Highest = -TNumericLimits<double>::Max();
        for (const FWalkSample& Sample : Samples)
        {
            Lowest = FMath::Min(Lowest, Sample.Feet[Side].Z);
            Highest = FMath::Max(Highest, Sample.Feet[Side].Z);
        }
        TestTrue(FString::Printf(TEXT("Shoe %d lifts during the stride (%.1f cm ankle travel)"), Side, Highest - Lowest),
            Highest - Lowest > 4.0);
    }

    FVector2D WristMean = FVector2D::ZeroVector;
    for (const FWalkSample& Sample : Samples)
    {
        WristMean += Sample.WristSwing;
    }
    WristMean /= Samples.Num();
    FVector2D WristVariance = FVector2D::ZeroVector;
    double WristCovariance = 0.0;
    for (const FWalkSample& Sample : Samples)
    {
        const FVector2D Deviation = Sample.WristSwing - WristMean;
        WristVariance += Deviation * Deviation;
        WristCovariance += Deviation.X * Deviation.Y;
    }
    const double Reciprocity = WristCovariance / FMath::Sqrt(FMath::Max(1.0, WristVariance.X * WristVariance.Y));
    const FVector2D WristRange = WristBounds.GetSize();
    TestTrue(FString::Printf(TEXT("The arms swing reciprocally with relaxed amplitude (%.1f, %.1f cm, correlation %.2f)"),
        WristRange.X, WristRange.Y, Reciprocity), WristRange.GetMin() > 4.0 && WristRange.GetMax() < 36.0 && Reciprocity < -0.40);

    // A single rigid arm can still pass the reciprocal wrist travel check.
    const FVector2D FlexionRange = FlexionBounds.GetSize();
    TestTrue(FString::Printf(TEXT("Each elbow softens over the stride (%.1f, %.1f degrees of travel)"),
        FlexionRange.X, FlexionRange.Y), FlexionRange.GetMin() > 4.0 && FlexionRange.GetMax() < 22.0);

    const FVector PelvisRange = PelvisBounds.GetSize();
    const double DistanceToSeam = CycleCm * (1.0 - UPillowStarsCompanion::WalkStartPhase) - Travel;
    const int32 Seam = FMath::CeilToInt(FramesPerCycle * DistanceToSeam / CycleCm) - WarmupFrames;
    const FWalkSample& BeforeLoop = Samples[Seam - 1];
    const FWalkSample& AfterLoop = Samples[Seam];
    const double PelvisJump = FVector::Distance(BeforeLoop.Pelvis, AfterLoop.Pelvis);
    const double FootJump = FMath::Max(FVector::Distance(BeforeLoop.Feet[0], AfterLoop.Feet[0]),
        FVector::Distance(BeforeLoop.Feet[1], AfterLoop.Feet[1]));
    TestTrue(FString::Printf(TEXT("The pelvis moves modestly and the walk loops without snapping (%.1f cm lateral, %.1f cm rise, %.1f/%.1f cm seam)"),
        PelvisRange.Y, PelvisRange.Z, PelvisJump, FootJump), PelvisRange.Y < 12.0 && PelvisRange.Z < 8.0
        && PelvisJump < 3.5 && FootJump < 5.5);

    // The room route can approach the mattress from the opposite direction of the eventual seat.
    const double TurnDistance = Travel + 2.0 * CycleCm;
    const FVector TurnCenter(TurnDistance, 0.0, 0.0);
    TestTrue(TEXT("Two recorded gait cycles emit four floor contacts for audio"), WalkContacts == 4 && bWalkContactsOnFloor);
    TestFalse(TEXT("An unchanged walk frame does not emit another contact"),
        Companion->SetDoorWalkFrame(FTransform(TurnCenter), TurnDistance, 1.0).IsSet());
    for (int32 Frame = 0; Frame < 22; ++Frame)
    {
        Companion->SetDoorEntranceFrame(FTransform(TurnCenter), 0.0, 0.0, 0.0, 0.0);
        Tick();
    }
    double MinimumWidth = TNumericLimits<double>::Max();
    double MaximumHeadingJump = 0.0;
    double PriorHeading = Companion->GetComponentRotation().Yaw;
    const FQuat FacingAtRest = Rig->GetBoneQuaternion(HeadBone);
    double MaxHeadLead = 0.0;
    int32 TurnContacts = 0;
    for (int32 Frame = 0; Frame <= 126; ++Frame)
    {
        const double Progress = Frame / 126.0;
        const double LogicalStep = FMath::Min(Progress * 3.0, 2.99999);
        const double PlantProgress = (FMath::FloorToDouble(LogicalStep) + 1.0) / 3.0;
        const auto HeadingAt = [](double Fraction) { return 104.0 * FMath::SmoothStep(0.0, 1.0, Fraction); };
        const FTransform Floor(FRotator(0.0, HeadingAt(Progress), 0.0), TurnCenter);
        const FTransform Plant(FRotator(0.0, HeadingAt(PlantProgress), 0.0), TurnCenter);
        if (const TOptional<FVector> Contact = Companion->SetDoorEntranceFrame(Floor, LogicalStep, 0.42, 0.0, 0.0,
            {}, true, Plant, false, 104.0 - HeadingAt(Progress)))
        {
            TurnContacts += FMath::IsNearlyZero(Contact->Z);
        }
        Tick();
        const FVector Between = Rig->GetBoneLocation(RightFoot) - Rig->GetBoneLocation(LeftFoot);
        MinimumWidth = FMath::Min(MinimumWidth, Between | Companion->GetRightVector());
        const double Heading = Companion->GetComponentRotation().Yaw;
        const FQuat HeadDelta = Rig->GetBoneQuaternion(HeadBone) * FacingAtRest.Inverse();
        MaxHeadLead = FMath::Max(MaxHeadLead, FMath::FindDeltaAngleDegrees(Heading, HeadDelta.Rotator().Yaw));
        MaximumHeadingJump = FMath::Max(MaximumHeadingJump, FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, Heading)));
        PriorHeading = Heading;
    }
    TestTrue(FString::Printf(TEXT("During the bedside turn the ankles keep their left-right order (%.1f cm)"), MinimumWidth),
        MinimumWidth > 8.0);
    TestTrue(FString::Printf(TEXT("The turn has no heading snap (%.1f degrees max per frame)"), MaximumHeadingJump),
        MaximumHeadingJump < 4.5 && FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, 104.0)) < 4.0);
    TestEqual(TEXT("Each of the three turning steps emits one floor contact for audio"), TurnContacts, 3);
    TestTrue(FString::Printf(TEXT("The gaze anticipates the pivot without twisting behind her (%.1f degrees)"), MaxHeadLead),
        MaxHeadLead > 12.0 && MaxHeadLead < 34.0);
    TestTrue(TEXT("The standing rig keeps the bed mask through the walk and turn"), HasBedMask());

    Companion->FinishEntranceStanding();
    for (int32 Frame = 0; Frame < 25; ++Frame) { Tick(); }
    FVector Head;
    double Distance = 0.0;
    TestTrue(TEXT("The standing arrival can be clicked with the head target"), !Companion->IsEntering() && Companion->IsStanding()
        && Companion->GetActionAnchor(Head) && Companion->RayHit(Viewer, Head - Viewer, Distance) && Distance > 0.0);
    TestTrue(TEXT("The bed still masks the rig when arrival finishes standing"), HasBedMask());

    const FTransform Seat(FRotator(0.0, 104.0, 0.0), TurnCenter - FRotator(0.0, 104.0, 0.0).Vector() * 32.0
        + FVector(0.0, 0.0, 52.0));
    Viewer = Seat.GetLocation() + Seat.GetUnitAxis(EAxis::X) * 150.0 + FVector(0.0, 0.0, 90.0);
    const FVector BeforeSitHips = Rig->GetBoneLocation(Hips);
    Companion->BeginArrivalSit(Seat, Bed);
    Tick();
    TestTrue(TEXT("Beginning to sit preserves the displayed hips on the first frame"),
        Companion->IsEntering() && Rig->GetBoneLocation(Hips).Equals(BeforeSitHips, 1.5));
    bool bCheckedSeat = false;
    double LargestRebound = 0.0;
    double PreviousHip = Rig->GetBoneLocation(Hips).Z;
    for (int32 Frame = 0; Frame < 84; ++Frame)
    {
        Tick();
        const FVector Brace = Seat.InverseTransformPosition(Rig->GetBoneLocation(RightHand));
        const FVector Balance = Seat.InverseTransformPosition(Rig->GetBoneLocation(LeftHand));
        bCheckedSeat |= Brace.Y > 21.0 && Brace.Z > 2.0 && Brace.Z < 14.0 && Balance.X > Brace.X + 10.0;
        const double Height = Rig->GetBoneLocation(Hips).Z;
        LargestRebound = FMath::Max(LargestRebound, Height - PreviousHip);
        PreviousHip = Height;
    }
    TestTrue(TEXT("One hand checks the bed edge while the other balances in front"), bCheckedSeat);
    TestTrue(TEXT("Loading the seat does not bounce the hips back up"), LargestRebound < 0.1);
    TestTrue(TEXT("The arrival lands at the original seated anchor"), !Companion->IsEntering() && !Companion->IsStanding()
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    const FVector HandBefore = Rig->GetBoneLocation(RightHand);
    Companion->RequestGesture(EPillowCompanionGesture::Greet);
    for (int32 Frame = 0; Frame < 43; ++Frame) { Tick(); }
    TestTrue(TEXT("A greeting moves a visible wrist without shifting the seat anchor"),
        FVector::Distance(HandBefore, Rig->GetBoneLocation(RightHand)) > 15.0
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    Companion->SetAutonomous(false);
    Tick();
    const FQuat NeutralHead = Rig->GetBoneQuaternion(HeadBone);
    Companion->SetAutonomous(true);
    Companion->GetActionAnchor(Head);
    Viewer = Head + Seat.GetUnitAxis(EAxis::X) * 115.0 + Seat.GetUnitAxis(EAxis::Y) * 42.0;
    bool bGlanceReachedHead = false;
    for (int32 Frame = 0; Frame < 7200 && !bGlanceReachedHead; ++Frame)
    {
        Tick();
        bGlanceReachedHead = Rig->ActivityPose.Glance.Yaw > 12.0
            && NeutralHead.AngularDistance(Rig->GetBoneQuaternion(HeadBone)) > FMath::DegreesToRadians(5.0);
    }
    TestTrue(TEXT("An occasional glance moves the actual head without shifting the seat"),
        bGlanceReachedHead
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    Owner->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsGroundedGaitTest, "PillowStars.Companion.GroundedGait",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsGroundedGaitTest::RunTest(const FString& Parameters)
{
    UWorld* World = FindCompanionGameWorld();
    if (!TestNotNull(TEXT("Game world for the grounded gait"), World))
    {
        return false;
    }

    constexpr double FloorHeight = 27.0;
    const FVector Start(-30.0, -45.0, FloorHeight);
    const FVector Viewer(40.0, -230.0, 162.0);
    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    UPillowStarsCompanionRig* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestTrue(TEXT("The rig can walk on an elevated floor"), Rig && Companion->BeginDoorEntrance(FTransform(Start))))
    {
        Owner->Destroy();
        return false;
    }

    constexpr double StraightLength = 2.0 * UPillowStarsCompanion::WalkCycleCm + 42.0;
    constexpr double TurnRadius = 42.0;
    constexpr double TurnLength = 0.5 * PI * TurnRadius;
    constexpr double RouteLength = StraightLength + TurnLength + 80.0;
    const auto FloorAt = [&Start](double Distance)
    {
        const double AroundCorner = Distance - StraightLength;
        const double Yaw = FMath::Clamp(AroundCorner / TurnRadius, 0.0, 0.5 * PI);
        const FVector Offset(FMath::Min(Distance, StraightLength) + TurnRadius * FMath::Sin(Yaw),
            TurnRadius * (1.0 - FMath::Cos(Yaw)) + FMath::Max(0.0, AroundCorner - TurnLength), 0.0);
        return FTransform(FRotator(0.0, FMath::RadiansToDegrees(Yaw), 0.0), Start + Offset);
    };

    struct FContactStats
    {
        FVector FirstSole = FVector::ZeroVector;
        int32 PreviousPivot = INDEX_NONE;
        int32 RunningSamples = 0;
        int32 LongestStance = 0;
        double MaxDrift = 0.0;
        double MaxFloorError = 0.0;
        double MaxAnchorError = 0.0;
    };
    enum ESection { Straight, MovingTurn, Braking, SectionCount };
    FContactStats Contacts[SectionCount][2];
    const auto SampleContacts = [Rig, &Contacts](int32 Section)
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            FContactStats& Stats = Contacts[Section][Side];
            FVector Sole;
            FVector Anchor;
            int32 Pivot = INDEX_NONE;
            double Weight = 0.0;
            if (!Rig->GetWalkFootContact(Side, Sole, Anchor, Pivot, Weight) || Weight < 0.98)
            {
                Stats.PreviousPivot = INDEX_NONE;
                Stats.RunningSamples = 0;
                continue;
            }
            if (Stats.PreviousPivot != Pivot)
            {
                Stats.FirstSole = Sole;
                Stats.PreviousPivot = Pivot;
                Stats.RunningSamples = 0;
            }
            ++Stats.RunningSamples;
            Stats.LongestStance = FMath::Max(Stats.LongestStance, Stats.RunningSamples);
            Stats.MaxDrift = FMath::Max(Stats.MaxDrift, FVector::Dist2D(Sole, Stats.FirstSole));
            Stats.MaxFloorError = FMath::Max(Stats.MaxFloorError, FMath::Abs(Sole.Z - FloorHeight));
            Stats.MaxAnchorError = FMath::Max(Stats.MaxAnchorError, FVector::Distance(Sole, Anchor));
        }
    };

    constexpr double TickSeconds = 1.0 / 60.0;
    const FName AnkleBones[] = {TEXT("J_Bip_L_Foot"), TEXT("J_Bip_R_Foot")};
    const FName KneeBones[] = {TEXT("J_Bip_L_LowerLeg"), TEXT("J_Bip_R_LowerLeg")};
    const FName ThighBones[] = {TEXT("J_Bip_L_UpperLeg"), TEXT("J_Bip_R_UpperLeg")};
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const auto Tick = [&]
    {
        Companion->Advance(static_cast<float>(TickSeconds), Viewer);
        Rig->RefreshBoneTransforms();
    };
    Tick();
    FVector PriorAnkles[] = {Rig->GetBoneLocation(AnkleBones[0]), Rig->GetBoneLocation(AnkleBones[1])};
    FVector PriorKnees[] = {Rig->GetBoneLocation(KneeBones[0]), Rig->GetBoneLocation(KneeBones[1])};
    FVector PriorHips = Rig->GetBoneLocation(Hips);
    double MaxAnkleProgress = 0.0;
    double MaxPelvisProgress = 0.0;
    double MaxKneeProgress = 0.0;
    FVector PeakAnkleStart = FVector::ZeroVector;
    FVector PeakAnkleEnd = FVector::ZeroVector;
    double PeakAnkleAt = 0.0;
    double PeakPelvisAt = 0.0;
    double PeakKneeAt = 0.0;
    int32 PeakKneeSide = 0;
    double Distance = 0.0;
    const auto SampleBody = [&]
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FVector Ankle = Rig->GetBoneLocation(AnkleBones[Side]);
            const double Progress = FVector::Distance(Ankle, PriorAnkles[Side]);
            if (Progress > MaxAnkleProgress)
            {
                MaxAnkleProgress = Progress;
                PeakAnkleStart = PriorAnkles[Side];
                PeakAnkleEnd = Ankle;
                PeakAnkleAt = Distance;
            }
            PriorAnkles[Side] = Ankle;

            const FVector Knee = Rig->GetBoneLocation(KneeBones[Side]);
            const double KneeProgress = FVector::Distance(Knee, PriorKnees[Side]);
            if (KneeProgress > MaxKneeProgress)
            {
                MaxKneeProgress = KneeProgress;
                PeakKneeAt = Distance;
                PeakKneeSide = Side;
            }
            PriorKnees[Side] = Knee;
        }
        const FVector Pelvis = Rig->GetBoneLocation(Hips);
        const double Progress = FVector::Distance(Pelvis, PriorHips);
        if (Progress > MaxPelvisProgress)
        {
            MaxPelvisProgress = Progress;
            PeakPelvisAt = Distance;
        }
        PriorHips = Pelvis;
    };

    constexpr int32 LandingWindowFrames = 7;
    struct FLandingStats
    {
        bool bAwaitingHeelStrike = false;
        int32 FramesRemaining = 0;
        int32 CompletedWindows = 0;
        FVector HeelAtLanding = FVector::ZeroVector;
        double LowestHeel = 0.0;
        double LowestPelvis = 0.0;
        double PreviousKneeFlexion = 0.0;
        double PreviousKneeStep = 0.0;
        double MaxHeelDrift = 0.0;
        double MaxHeelRise = 0.0;
        double MaxPelvisRise = 0.0;
        double MaxPelvisKick = 0.0;
        double MaxKneeKick = 0.0;
    };
    FLandingStats Landings[2];
    const auto KneeFlexion = [Rig, &ThighBones, &KneeBones, &AnkleBones](int32 Side)
    {
        const FVector Knee = Rig->GetBoneLocation(KneeBones[Side]);
        const FVector Thigh = (Knee - Rig->GetBoneLocation(ThighBones[Side])).GetSafeNormal();
        const FVector Calf = (Rig->GetBoneLocation(AnkleBones[Side]) - Knee).GetSafeNormal();
        return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Thigh | Calf, -1.0, 1.0)));
    };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        Landings[Side].PreviousKneeFlexion = KneeFlexion(Side);
    }
    double PreviousPelvisHeight = PriorHips.Z;
    double PreviousPelvisStep = 0.0;
    const auto SampleLandings = [&]
    {
        const double PelvisStep = PriorHips.Z - PreviousPelvisHeight;
        const double PelvisKick = PelvisStep - PreviousPelvisStep;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            FLandingStats& Stats = Landings[Side];
            const double Flexion = KneeFlexion(Side);
            const double KneeStep = Flexion - Stats.PreviousKneeFlexion;
            const double KneeKick = FMath::Abs(KneeStep - Stats.PreviousKneeStep);
            Stats.PreviousKneeFlexion = Flexion;
            Stats.PreviousKneeStep = KneeStep;

            FVector Sole;
            FVector Anchor;
            int32 Pivot = INDEX_NONE;
            double Weight = 0.0;
            const bool bHasContact = Rig->GetWalkFootContact(Side, Sole, Anchor, Pivot, Weight);
            if (!bHasContact || Pivot != 0)
            {
                Stats.bAwaitingHeelStrike = !bHasContact;
                Stats.FramesRemaining = 0;
                continue;
            }
            if (Stats.bAwaitingHeelStrike && Sole.Z <= FloorHeight + 1.0)
            {
                Stats.bAwaitingHeelStrike = false;
                Stats.FramesRemaining = LandingWindowFrames;
                Stats.HeelAtLanding = Sole;
                Stats.LowestHeel = Sole.Z;
                Stats.LowestPelvis = PriorHips.Z;
            }
            if (Stats.FramesRemaining > 0)
            {
                if (--Stats.FramesRemaining == 0)
                {
                    ++Stats.CompletedWindows;
                }
                Stats.LowestHeel = FMath::Min(Stats.LowestHeel, Sole.Z);
                Stats.LowestPelvis = FMath::Min(Stats.LowestPelvis, PriorHips.Z);
                Stats.MaxHeelDrift = FMath::Max(Stats.MaxHeelDrift, FVector::Dist2D(Sole, Stats.HeelAtLanding));
                Stats.MaxHeelRise = FMath::Max(Stats.MaxHeelRise, Sole.Z - Stats.LowestHeel);
                Stats.MaxPelvisRise = FMath::Max(Stats.MaxPelvisRise, PriorHips.Z - Stats.LowestPelvis);
                Stats.MaxPelvisKick = FMath::Max(Stats.MaxPelvisKick, PelvisKick);
                Stats.MaxKneeKick = FMath::Max(Stats.MaxKneeKick, KneeKick);
            }
        }
        PreviousPelvisHeight = PriorHips.Z;
        PreviousPelvisStep = PelvisStep;
    };

    double Speed = 0.0;
    for (int32 Frame = 0; Frame < 600 && Distance < RouteLength; ++Frame)
    {
        const double Corner = FMath::SmoothStep(StraightLength - 22.0, StraightLength, Distance)
            * (1.0 - FMath::SmoothStep(StraightLength + TurnLength, StraightLength + TurnLength + 22.0, Distance));
        const double CornerSpeed = FMath::Lerp(84.0, 42.0, Corner);
        const double BrakingSpeed = FMath::Sqrt(300.0 * (RouteLength - Distance));
        Speed = FMath::FInterpConstantTo(Speed, FMath::Min(CornerSpeed, BrakingSpeed), TickSeconds, 150.0);
        Distance = FMath::Min(RouteLength, Distance + Speed * TickSeconds);
        Companion->SetDoorWalkFrame(FloorAt(Distance), Distance, Speed / CornerSpeed);
        Tick();
        SampleBody();
        SampleLandings();
        if (Distance < StraightLength)
        {
            SampleContacts(Straight);
        }
        else if (Distance < StraightLength + TurnLength)
        {
            SampleContacts(MovingTurn);
        }
        else if (BrakingSpeed < CornerSpeed)
        {
            SampleContacts(Braking);
        }
    }

    const TCHAR* Sections[] = {TEXT("Straight"), TEXT("Corner"), TEXT("Braking")};
    const int32 MinimumSamples[] = {12, 5, 6};
    for (int32 Section = 0; Section < SectionCount; ++Section)
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FContactStats& Stats = Contacts[Section][Side];
            const bool bEnoughSamples = Section == Braking || Stats.LongestStance >= MinimumSamples[Section];
            TestTrue(FString::Printf(TEXT("%s shoe %d stays on its floor contact (%d frames, %.2f cm slip, %.2f cm height, %.2f cm anchor gap)"),
                Sections[Section], Side, Stats.LongestStance, Stats.MaxDrift, Stats.MaxFloorError, Stats.MaxAnchorError),
                bEnoughSamples && Stats.MaxDrift <= 1.0 && Stats.MaxFloorError <= 1.0 && Stats.MaxAnchorError <= 1.0);
        }
    }
    TestTrue(TEXT("At least one shoe still holds the floor as the gait brakes"),
        FMath::Max(Contacts[Braking][0].LongestStance, Contacts[Braking][1].LongestStance) >= MinimumSamples[Braking]);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLandingStats& Stats = Landings[Side];
        AddInfo(FString::Printf(TEXT("Shoe %d landing diagnostics (%d complete strikes, %.3f cm heel drift, %.3f cm heel rise, %.3f cm pelvis rise, %.3f cm/tick^2 pelvis kick, %.2f deg/tick^2 knee kick)"),
            Side, Stats.CompletedWindows, Stats.MaxHeelDrift, Stats.MaxHeelRise, Stats.MaxPelvisRise, Stats.MaxPelvisKick, Stats.MaxKneeKick));
        TestTrue(FString::Printf(TEXT("Shoe %d hits the floor repeatedly with a full landing window"), Side), Stats.CompletedWindows >= 2);
        TestTrue(FString::Printf(TEXT("Shoe %d heel stays near its landing point while it takes weight"), Side),
            Stats.MaxHeelDrift <= 1.5 && Stats.MaxHeelRise <= 0.25);
        TestTrue(FString::Printf(TEXT("Shoe %d settles into support without a pelvis rebound or knee snap"), Side),
            Stats.MaxPelvisRise <= 0.75 && Stats.MaxPelvisKick <= 0.30 && Stats.MaxKneeKick <= 3.0);
    }

    const FTransform End = FloorAt(RouteLength);
    for (int32 Frame = 0; Frame < 30; ++Frame)
    {
        Companion->SetDoorEntranceFrame(End, 0.0, 0.0, 0.0, 0.0);
        Tick();
        SampleBody();
    }
    TestTrue(FString::Printf(TEXT("Walking and braking keep the hips and shoes continuous (hips %.2f cm at %.2f, ankle %.2f cm at %.2f from %s to %s)"),
        MaxPelvisProgress, PeakPelvisAt, MaxAnkleProgress, PeakAnkleAt, *PeakAnkleStart.ToCompactString(), *PeakAnkleEnd.ToCompactString()),
        Distance == RouteLength && MaxPelvisProgress < 4.0 && MaxAnkleProgress < 8.0);
    TestTrue(FString::Printf(TEXT("The knees travel continuously through loading and toe-off (knee %d moves at most %.2f cm/tick at %.2f cm traveled)"),
        PeakKneeSide, MaxKneeProgress, PeakKneeAt), MaxKneeProgress < 6.0);
    TestTrue(TEXT("The stopped character reaches the floor-space destination"), Companion->GetComponentLocation().Equals(End.GetLocation(), 0.01));
    Owner->Destroy();
    return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/Box2D.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsCompanionEntranceTest, "PillowStars.Companion.Entrance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsCompanionEntranceTest::RunTest(const FString& Parameters)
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
    if (!TestTrue(TEXT("The authored rig begins a doorway entrance"), Rig && Companion->BeginDoorEntrance(FTransform::Identity)))
    {
        Owner->Destroy();
        return false;
    }

    const FName LeftFoot(TEXT("J_Bip_L_Foot"));
    const FName RightFoot(TEXT("J_Bip_R_Foot"));
    const FName LeftHand(TEXT("J_Bip_L_Hand"));
    const FName RightHand(TEXT("J_Bip_R_Hand"));
    const FName LeftShoulder(TEXT("J_Bip_L_UpperArm"));
    const FName RightShoulder(TEXT("J_Bip_R_UpperArm"));
    const FName Hips(TEXT("J_Bip_C_Hips"));
    const FName HeadBone(TEXT("J_Bip_C_Head"));
    const FVector Viewer(280.0, 250.0, 150.0);
    const auto Tick = [&]
    {
        Companion->Advance(1.0f / 60.0f, Viewer);
        Rig->RefreshBoneTransforms();
    };
    const auto Walk = [&](double Distance)
    {
        const FTransform Floor(FVector(Distance, 0.0, 0.0));
        Companion->SetDoorWalkFrame(Floor, Distance, 1.0);
        Tick();
    };
    const FVector Handle(33.0, 26.0, 106.0);
    Companion->SetDoorEntranceFrame(FTransform::Identity, 0.0, 0.0, 1.0, 0.0, Handle);
    Tick();
    const double HandleGap = FVector::Distance(Handle, Rig->GetBoneLocation(RightHand));
    TestTrue(FString::Printf(TEXT("The opening gesture reaches the aligned knob (%.2f cm wrist gap)"), HandleGap), HandleGap < 9.0);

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
    FBox PelvisBounds(ForceInit);
    FBox2D WristBounds(ForceInit);
    for (int32 Frame = 0; Frame <= 2 * FramesPerCycle; ++Frame)
    {
        const double TravelCm = CycleCm * Frame / FramesPerCycle;
        Walk(TravelCm);
        if (Frame >= WarmupFrames)
        {
            const FWalkSample Sample{{Rig->GetBoneLocation(LeftFoot), Rig->GetBoneLocation(RightFoot)}, Rig->GetBoneLocation(Hips),
                FVector2D(Rig->GetBoneLocation(LeftHand).X - Rig->GetBoneLocation(LeftShoulder).X,
                    Rig->GetBoneLocation(RightHand).X - Rig->GetBoneLocation(RightShoulder).X)};
            Samples.Add(Sample);
            PelvisBounds += Sample.Pelvis - FVector(TravelCm, 0.0, 0.0);
            WristBounds += Sample.WristSwing;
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
        constexpr int32 PlantFrames = 12;
        double BestPlantDrift = TNumericLimits<double>::Max();
        for (int32 Start = 0; Start + PlantFrames < Samples.Num(); ++Start)
        {
            const FVector Anchor = Samples[Start].Feet[Side];
            double Drift = 0.0;
            bool bNearGround = true;
            for (int32 Index = Start; Index <= Start + PlantFrames; ++Index)
            {
                const FVector Foot = Samples[Index].Feet[Side];
                Drift = FMath::Max(Drift, FVector::Dist2D(Foot, Anchor));
                bNearGround &= Foot.Z <= Lowest + 3.0;
            }
            if (bNearGround)
            {
                BestPlantDrift = FMath::Min(BestPlantDrift, Drift);
            }
        }
        TestTrue(FString::Printf(TEXT("Shoe %d lifts and stabilizes on contact (%.1f cm lift, %.1f cm drift)"), Side,
            Highest - Lowest, BestPlantDrift), Highest - Lowest > 4.0 && BestPlantDrift <= 5.0);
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

    const FVector PelvisRange = PelvisBounds.GetSize();
    const int32 Seam = FMath::CeilToInt(FramesPerCycle * (1.0 - UPillowStarsCompanion::WalkStartPhase)) - WarmupFrames;
    const FWalkSample& BeforeLoop = Samples[Seam - 1];
    const FWalkSample& AfterLoop = Samples[Seam];
    const double PelvisJump = FVector::Distance(BeforeLoop.Pelvis, AfterLoop.Pelvis);
    const double FootJump = FMath::Max(FVector::Distance(BeforeLoop.Feet[0], AfterLoop.Feet[0]),
        FVector::Distance(BeforeLoop.Feet[1], AfterLoop.Feet[1]));
    TestTrue(FString::Printf(TEXT("The pelvis moves modestly and the walk loops without snapping (%.1f cm lateral, %.1f cm rise, %.1f/%.1f cm seam)"),
        PelvisRange.Y, PelvisRange.Z, PelvisJump, FootJump), PelvisRange.Y < 12.0 && PelvisRange.Z < 8.0
        && PelvisJump < 3.5 && FootJump < 5.5);

    // The room route can approach the mattress from the opposite direction of the eventual seat.
    const double TurnDistance = 2.0 * CycleCm;
    const FVector TurnCenter(TurnDistance, 0.0, 0.0);
    for (int32 Frame = 0; Frame < 22; ++Frame)
    {
        Companion->SetDoorEntranceFrame(FTransform(TurnCenter), 0.0, 0.0, 0.0, 0.0);
        Tick();
    }
    double MinimumWidth = TNumericLimits<double>::Max();
    double MaximumHeadingJump = 0.0;
    double PriorHeading = Companion->GetComponentRotation().Yaw;
    for (int32 Frame = 0; Frame <= 126; ++Frame)
    {
        const double Progress = Frame / 126.0;
        const double LogicalStep = FMath::Min(Progress * 3.0, 2.99999);
        const double PlantProgress = (FMath::FloorToDouble(LogicalStep) + 1.0) / 3.0;
        const auto HeadingAt = [](double Fraction) { return 104.0 * FMath::SmoothStep(0.0, 1.0, Fraction); };
        const FTransform Floor(FRotator(0.0, HeadingAt(Progress), 0.0), TurnCenter);
        const FTransform Plant(FRotator(0.0, HeadingAt(PlantProgress), 0.0), TurnCenter);
        Companion->SetDoorEntranceFrame(Floor, LogicalStep, 0.42, 0.0, 0.0, {}, true, Plant);
        Tick();
        const FVector Between = Rig->GetBoneLocation(RightFoot) - Rig->GetBoneLocation(LeftFoot);
        MinimumWidth = FMath::Min(MinimumWidth, Between | Companion->GetRightVector());
        const double Heading = Companion->GetComponentRotation().Yaw;
        MaximumHeadingJump = FMath::Max(MaximumHeadingJump, FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, Heading)));
        PriorHeading = Heading;
    }
    TestTrue(FString::Printf(TEXT("During the bedside turn the ankles keep their left-right order (%.1f cm)"), MinimumWidth),
        MinimumWidth > 8.0);
    TestTrue(FString::Printf(TEXT("The turn has no heading snap (%.1f degrees max per frame)"), MaximumHeadingJump),
        MaximumHeadingJump < 4.5 && FMath::Abs(FMath::FindDeltaAngleDegrees(PriorHeading, 104.0)) < 4.0);

    Companion->FinishEntranceStanding();
    for (int32 Frame = 0; Frame < 25; ++Frame) { Tick(); }
    FVector Head;
    double Distance = 0.0;
    TestTrue(TEXT("The standing arrival can be clicked with the head target"), !Companion->IsEntering() && Companion->IsStanding()
        && Companion->GetActionAnchor(Head) && Companion->RayHit(Viewer, Head - Viewer, Distance) && Distance > 0.0);

    const FTransform Seat(FRotator(0.0, 104.0, 0.0), TurnCenter - FRotator(0.0, 104.0, 0.0).Vector() * 32.0
        + FVector(0.0, 0.0, 52.0));
    const FVector BeforeSitHips = Rig->GetBoneLocation(Hips);
    Companion->BeginArrivalSit(Seat, {});
    Tick();
    TestTrue(TEXT("Beginning to sit preserves the displayed hips on the first frame"),
        Companion->IsEntering() && Rig->GetBoneLocation(Hips).Equals(BeforeSitHips, 1.5));
    for (int32 Frame = 0; Frame < 84; ++Frame) { Tick(); }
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
    for (int32 Frame = 0; Frame < 288; ++Frame) { Tick(); }
    TestTrue(TEXT("The seated companion starts an idle gesture without an input and keeps its bed anchor"),
        NeutralHead.AngularDistance(Rig->GetBoneQuaternion(HeadBone)) > FMath::DegreesToRadians(0.5)
        && Companion->GetComponentLocation().Equals(Seat.GetLocation(), 0.01));

    Owner->Destroy();
    return true;
}

#endif

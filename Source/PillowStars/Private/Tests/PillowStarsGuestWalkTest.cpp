#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsGuestWalk.h"
#include "PillowStarsCompanion.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FPillowStarsGuestWalkTest, "PillowStars.Companion.GuestWalk",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

void FPillowStarsGuestWalkTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    // Different departure and post-yield headings, including the long turn back into the room.
    for (int32 Seed : {0, 4, 13, 14, 41, 50, 59})
    {
        Names.Add(FString::Printf(TEXT("Route%d"), Seed));
        Commands.Add(FString::FromInt(Seed));
    }
}

bool FPillowStarsGuestWalkTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Game world for the visiting companion"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    UPillowStarsCompanion* Guest = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Guest);
    Guest->RegisterComponent();
    if (!TestTrue(TEXT("Load the walking guest rig"), Guest->BuildGuest(FString()))) { Owner->Destroy(); return false; }
    UPillowStarsCompanionRig* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    if (!TestNotNull(TEXT("Authored walking rig"), Rig)) { Owner->Destroy(); return false; }

    FPillowGuestWalk Walk;
    const FTransform Seat(FVector(0.0, 0.0, 48.0));
    const FPillowStarsBedOccluder Bed{FVector(-72.0, 0.0, 24.0), FVector::ForwardVector, FVector(72.0, 98.0, 24.0)};
    const FVector Viewer(200.0, 0.0, 152.0);
    TArray<FPillowStarsBedOccluder> Furniture{
        {FVector(80.0, 110.0, 60.0), FVector::ForwardVector, FVector(90.0, 66.0, 60.0)},
        {FVector(80.0, -110.0, 60.0), FVector::ForwardVector, FVector(90.0, 66.0, 60.0)}};
    TestFalse(TEXT("No free side leaves the visitor unplaced"), Walk.Place(*Guest, Seat, 0.0, Bed, Furniture, Viewer, 1.0));
    TestFalse(TEXT("A failed search doesn't spawn inside furniture"), Guest->IsPlaced());
    Furniture.Pop();
    if (!TestTrue(TEXT("Use the unobstructed side"), Walk.Place(*Guest, Seat, 0.0, Bed, Furniture, Viewer, 1.0)))
    {
        Owner->Destroy();
        return false;
    }
    Walk.RouteRandom.Initialize(FCString::Atoi(*Parameters));
    const FVector Start = Guest->GetComponentLocation();
    const double Separation = (Start - Viewer).GetSafeNormal2D() | (Seat.GetLocation() - Viewer).GetSafeNormal2D();
    TestTrue(TEXT("Two distinct silhouettes in the same view"), Separation > 0.82 && Separation < 0.96);
    TestTrue(TEXT("Stand with clear feet on the floor"), Guest->IsStanding() && Start.Y < -60.0
        && Start.X > 27.0 && FMath::IsNearlyZero(Start.Z));

    const auto Tick = [&](const FVector& Eye, bool bQuiet = false)
    {
        constexpr float Step = 1.0f / 60.0f;
        Walk.Advance(*Guest, Step, Eye, bQuiet);
        Guest->Advance(Step, Eye);
        Rig->RefreshBoneTransforms();
    };
    Tick(Viewer);
    if (TestTrue(TEXT("A stationary visitor has a reusable standing base"), Rig->Entrance && Rig->CachedStand))
    {
        const auto Original = *Rig->Entrance;
        const uint32 Hits = Rig->StandCacheHits;
        const TArray<FTransform> Solved = Rig->StandingScratch;
        TArray<FTransform> Pose = Rig->ReferencePose;
        Rig->Entrance->Elapsed += 1.0;
        Rig->ApplyEntrance(Pose);
        bool bExact = Pose.Num() == Solved.Num();
        for (int32 I = 0; bExact && I < Pose.Num(); ++I) { bExact = Pose[I].Equals(Solved[I], 0.0); }
        TestTrue(TEXT("Elapsed time alone reuses every planted bone unchanged"), bExact && Rig->StandCacheHits == Hits + 1);
        Rig->Entrance->Feet[0].X += 1.0;
        Rig->ApplyEntrance(Pose);
        Rig->Entrance->FootYaw[1] = FRotator(0, 5, 0).Quaternion() * Original.FootYaw[1];
        Rig->ApplyEntrance(Pose);
        Rig->Entrance->Floor.AddToTranslation(FVector(0, 0, 2));
        Rig->ApplyEntrance(Pose);
        TestTrue(TEXT("Moving either foot or floor recomputes the base"), Rig->StandCacheHits == Hits + 1);
        Rig->Entrance->Wave = 0.5;
        Rig->ApplyEntrance(Pose);
        TestFalse(TEXT("A doorway wave releases the planted cache"), Rig->CachedStand.IsSet());
        Rig->Entrance = Original;
        Rig->ApplyEntrance(Pose);
        TestTrue(TEXT("A planted pose can be cached again"), Rig->CachedStand.IsSet());
        Rig->FindContactBones();
        TestFalse(TEXT("Rebinding even a same-size skeleton invalidates the base"), Rig->CachedStand.IsSet());
    }
    const FVector Heading = -Guest->GetForwardVector();
    Walk.Face(Start + Heading * 100.0);
    TestTrue(TEXT("A large change in attention takes steps"), Walk.IsMoving());
    for (int32 I = 0; Walk.IsMoving() && I < 240; ++I) { Tick(Viewer); }
    TestTrue(TEXT("Turn in place with the whole body"), !Walk.IsMoving() && Guest->IsStanding()
        && Start.Equals(Guest->GetComponentLocation(), 0.01) && (Guest->GetForwardVector() | Heading) > 0.95);

    // Fence the two exits. Both are only 2 cm thick and leave the start
    // and the distant destinations free, so endpoint checks alone fail.
    Furniture.Add({Start + FVector(34.0, 0.0, 28.0), FVector::ForwardVector, FVector(1.0, 90.0, 28.0)});
    Furniture.Add({Start + FVector(0.0, -34.0, 28.0), FVector::ForwardVector, FVector(90.0, 1.0, 28.0)});
    TestFalse(TEXT("Reject paths across low, thin barriers"), Walk.TryStroll(*Guest, Viewer, Furniture));
    Furniture.Reset();
    TestTrue(TEXT("A clear short stroll starts from standing"), Walk.TryStroll(*Guest, Viewer, Furniture));
    TestTrue(TEXT("Starting a walk does not replace the avatar"), Start.Equals(Guest->GetComponentLocation()));
    TestFalse(TEXT("A second walk cannot interrupt a transfer of weight"), Walk.TryStroll(*Guest, Viewer, Furniture));
    for (int32 I = 0; I < 200 && FVector::Dist2D(Start, Guest->GetComponentLocation()) < 6.0; ++I) { Tick(Viewer); }
    const FVector BeforeYield = Guest->GetComponentLocation();
    TestTrue(TEXT("The visitor left the station"), FVector::Dist2D(Start, BeforeYield) >= 6.0);
    const FVector InWay = BeforeYield + Guest->GetForwardVector() * 74.0 + FVector::UpVector * 140.0;
    double Closest = 74.0;
    for (int32 I = 0; Walk.IsMoving() && I < 240; ++I)
    {
        Tick(InWay);
        Closest = FMath::Min(Closest, FVector::Dist2D(Guest->GetComponentLocation(), InWay));
    }
    TestTrue(TEXT("Yield smoothly and plant before entering the player's space"), Closest < 73.0
        && Closest >= PillowStarsDoorway::ArrivalViewerClearanceCm && !Walk.IsMoving() && Guest->IsStanding());

    TestTrue(TEXT("Can leave the new stopping point"), Walk.TryStroll(*Guest, Viewer, Furniture));
    const FTransform Delta(FRotator(0.0, 63.0, 0.0), FVector(70.0, -51.0, 10.0));
    Tick(Viewer);
    Guest->RebaseWorldAnchors(Delta);
    Walk.Rebase(Delta);
    const FVector NewViewer = Delta.TransformPosition(Viewer);
    const FVector NewStart = Guest->GetComponentLocation();
    double MaxStep = 0.0;
    bool bClear = true;
    int32 ArrivalFrame = INDEX_NONE;
    int32 Frames = 0;
    // At 60 Hz the final pause (0.78 s) and five possible 0.46 s pivot steps
    // can outlast the walk itself. Check travel and reorientation separately.
    for (; Walk.IsMoving() && Frames < 380 + 186; ++Frames)
    {
        const FVector Before = Guest->GetComponentLocation();
        Tick(NewViewer);
        const FVector After = Guest->GetComponentLocation();
        if (ArrivalFrame == INDEX_NONE && Walk.Phase == FPillowGuestWalk::EPhase::Pause)
        {
            ArrivalFrame = Frames + 1;
        }
        MaxStep = FMath::Max(MaxStep, FVector::Dist(Before, After));
        const FVector Local = Delta.InverseTransformPosition(After);
        bClear &= Local.X > 27.0 && Local.Y < -60.0 && FMath::Abs(Local.Z) < 0.01;
    }
    TestTrue(TEXT("Rebasing preserves floor height, a free approach and continuous speed"), bClear && MaxStep < 1.4);
    AddInfo(FString::Printf(TEXT("Route %s reached stop %d in %d frames, settled in %d total"),
        *Parameters, Walk.Station, ArrivalFrame, Frames));
    TestTrue(TEXT("The guest reaches the intended station within the walk budget"),
        ArrivalFrame > 0 && ArrivalFrame <= 380 && FMath::IsNearlyEqual(Walk.Travel, Walk.Path.Length, 0.01));
    TestTrue(TEXT("Only the pause and pivot remain after arrival"), Frames - ArrivalFrame <= 186);
    TestTrue(TEXT("A short trip ends on another station"), !Walk.IsMoving() && Guest->IsStanding()
        && FVector::Dist2D(NewStart, Guest->GetComponentLocation()) > 55.0);
    TestTrue(TEXT("A new outing is possible"), Walk.TryStroll(*Guest, NewViewer, Furniture));
    for (int32 I = 0; Walk.IsMoving() && I < 60; ++I) { Tick(NewViewer, true); }
    TestTrue(TEXT("Quiet time returns to standing"), !Walk.IsMoving() && Guest->IsStanding());
    Owner->Destroy();
    return true;
}

#endif

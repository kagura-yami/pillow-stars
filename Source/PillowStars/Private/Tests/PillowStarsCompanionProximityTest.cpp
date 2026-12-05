#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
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
    Companion->Build();

    UStaticMeshComponent* Awake = nullptr;
    UStaticMeshComponent* Resting = nullptr;
    UStaticMeshComponent* LyingAwake = nullptr;
    UStaticMeshComponent* LyingResting = nullptr;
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
    UMaterialInstanceDynamic* Material = Awake ? Cast<UMaterialInstanceDynamic>(Awake->GetMaterial(0)) : nullptr;
    if (!TestTrue(TEXT("Both seated poses and the opacity material are loaded"), Awake && Resting && Material))
    {
        Owner->Destroy();
        return false;
    }

    const FVector Seat(15.0, -30.0, 60.0);
    Companion->Place(Seat, FVector::RightVector);
    const FBox Bounds = Awake->GetStaticMesh()->GetBoundingBox() + Resting->GetStaticMesh()->GetBoundingBox();
    const auto LookFrom = [&](double Gap, bool bTracked = true)
    {
        FVector EyeInPose = Bounds.GetCenter();
        EyeInPose.X = Bounds.Max.X + Gap;
        const FVector Eye = Awake->GetComponentTransform().TransformPosition(EyeInPose);
        Companion->Advance(0.0f, Eye, bTracked);
    };
    const auto Opacity = [&] { return Material->K2_GetScalarParameterValue(TEXT("CompanionFade")); };

    LookFrom(70.0);
    TestTrue(TEXT("Leaning within the old cutoff leaves the awake pose fully visible"),
        Awake->IsVisible() && !Resting->IsVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));
    LookFrom(26.0);
    TestTrue(TEXT("Close approach softens the visible pose without starting goodnight"),
        Awake->IsVisible() && !Companion->IsResting() && FMath::IsNearlyEqual(Opacity(), 0.5f));
    LookFrom(10.0);
    TestTrue(TEXT("Near clipping hides the mesh while retaining the seat"),
        !Awake->IsVisible() && !Resting->IsVisible() && Companion->IsPlaced() && FMath::IsNearlyZero(Opacity()));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away restores the original seat and full opacity"),
        Companion->GetComponentLocation().Equals(Seat) && Awake->IsVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));

    LookFrom(70.0, false);
    TestTrue(TEXT("Tracking loss hides the mesh immediately"), !Awake->IsVisible() && FMath::IsNearlyZero(Opacity()));
    LookFrom(70.0);
    TestTrue(TEXT("A valid viewer restores the awake pose"), Awake->IsVisible() && FMath::IsNearlyEqual(Opacity(), 1.0f));

    Companion->SetSessionFade(0.41f);
    LookFrom(26.0);
    TestTrue(TEXT("Goodnight and proximity multiply while the closed pose is visible"),
        Companion->IsResting() && Resting->IsVisible() && !Awake->IsVisible() && FMath::IsNearlyEqual(Opacity(), 0.25f, 0.001f));
    LookFrom(70.0);
    TestTrue(TEXT("Backing away does not undo a goodnight fade"), Resting->IsVisible() && FMath::IsNearlyEqual(Opacity(), 0.5f));

    if (TestTrue(TEXT("Both lying poses load on the normal companion component"),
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

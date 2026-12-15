#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsSky.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsSkyTest, "PillowStars.Desktop.SkyStability",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsSkyTest::RunTest(const FString& Parameters)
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
    UPillowStarsSky* Sky = NewObject<UPillowStarsSky>(Owner);
    Owner->SetRootComponent(Sky);
    Sky->RegisterComponent();
    Sky->Build();
    Sky->SetSkyVisibility(true, false);

    const FVector SkyCenter = Sky->GetComponentLocation();
    const FVector TranslatedEye = SkyCenter + FVector(0.0, 150.0, 0.0);
    TArray<USceneComponent*> Children;
    Sky->GetChildrenComponents(false, Children);
    TArray<UInstancedStaticMeshComponent*> StarBatches;
    TArray<FTransform> OriginalStars;
    UInstancedStaticMeshComponent* Guides = nullptr;
    UInstancedStaticMeshComponent* Tail = nullptr;
    double MaxDriftDegrees = 0.0;
    TArray<int32> BatchCounts;
    bool bFacingCenter = true;
    for (USceneComponent* Child : Children)
    {
        UInstancedStaticMeshComponent* Batch = Cast<UInstancedStaticMeshComponent>(Child);
        if (!Batch)
        {
            continue;
        }
        if (Batch->GetFName() == TEXT("ConstellationGuides"))
        {
            Guides = Batch;
            continue;
        }
        if (Batch->GetFName() == TEXT("MeteorTail"))
        {
            Tail = Batch;
            continue;
        }

        StarBatches.Add(Batch);
        BatchCounts.Add(Batch->GetInstanceCount());
        for (int32 Index = 0; Index < Batch->GetInstanceCount(); ++Index)
        {
            FTransform Star;
            Batch->GetInstanceTransform(Index, Star, true);
            OriginalStars.Add(Star);
            const FVector Start = (Star.GetLocation() - SkyCenter).GetSafeNormal();
            bFacingCenter &= Star.GetRotation().GetAxisZ().Equals(-Start, 0.00001);
            const FVector End = (Star.GetLocation() - TranslatedEye).GetSafeNormal();
            const double Angle = FMath::Atan2(FVector::CrossProduct(Start, End).Length(), FVector::DotProduct(Start, End));
            MaxDriftDegrees = FMath::Max(MaxDriftDegrees, FMath::RadiansToDegrees(Angle));
        }
    }
    BatchCounts.Sort();
    // Reference counts from the bundled winter catalogue, in ascending group size.
    TestTrue(TEXT("Catalog parsing preserves every magnitude band"),
        BatchCounts == TArray<int32>{7, 13, 46, 132, 316, 1111});
    TestTrue(TEXT("Star planes face the sky centre"), bFacingCenter);
    TestEqual(TEXT("The winter sky contains all visible catalogue stars"), OriginalStars.Num(), 1625);
    TestTrue(FString::Printf(TEXT("A 1.5 metre lateral move shifts any star by at most 0.02 degrees (%.4f degrees)"), MaxDriftDegrees),
        MaxDriftDegrees <= 0.02);

    Sky->SetSkyVisibility(true, true);
    FTransform GuideBefore;
    const bool bGuideVisible = Guides && Guides->IsVisible() && Guides->GetInstanceTransform(0, GuideBefore, true);
    TestTrue(TEXT("Constellation guides are toggleable and on the distant sky shell"), bGuideVisible
        && FVector::Distance(GuideBefore.GetLocation(), SkyCenter) > UPillowStarsSky::OuterRadius * 0.9);
    TestTrue(TEXT("The sky includes the added Auriga, Perseus and Winter Triangle segments"),
        Guides && Guides->GetInstanceCount() == 44);
    TestTrue(TEXT("The batched meteor tail stays hidden until a meteor starts"), Tail && !Tail->IsVisible());

    Sky->StartShower();
    Sky->Advance(0.15f, FVector::ForwardVector);
    Sky->Advance(0.23f, FVector::RightVector);
    Sky->Advance(0.27f, FVector::UpVector);
    TestTrue(TEXT("Shower draws the whole fading meteor trail through one instanced batch"),
        Tail && Tail->IsVisible() && Tail->GetInstanceCount() == 6);

    bool bFixedStars = true;
    int32 StarIndex = 0;
    for (UInstancedStaticMeshComponent* Batch : StarBatches)
    {
        for (int32 Index = 0; Index < Batch->GetInstanceCount(); ++Index, ++StarIndex)
        {
            FTransform Current;
            bFixedStars &= Batch->GetInstanceTransform(Index, Current, true) && OriginalStars.IsValidIndex(StarIndex)
                && Current.Equals(OriginalStars[StarIndex]);
        }
    }
    TestTrue(TEXT("Changing the view direction during a meteor shower keeps catalog positions, sizes, and rotations fixed"),
        bFixedStars && StarIndex == OriginalStars.Num());

    FTransform GuideAfter;
    TestTrue(TEXT("Changing the view direction keeps guide lines fixed"), bGuideVisible
        && Guides->GetInstanceTransform(0, GuideAfter, true) && GuideBefore.Equals(GuideAfter));

    Sky->SetSessionFade(0.0f, true);
    bool bHiddenStars = true;
    for (UInstancedStaticMeshComponent* Batch : StarBatches)
    {
        bHiddenStars &= Batch->GetVisibleFlag() && !Batch->IsVisible();
    }
    TestTrue(TEXT("Blackout hides all selected star and guide batches and stops the active trail"),
        bHiddenStars && Guides && Guides->GetVisibleFlag() && !Guides->IsVisible() && Tail && !Tail->GetVisibleFlag());
    Sky->Advance(1800.0f, FVector::ForwardVector);
    Sky->StartShower();
    Sky->SetExposureScale(0.5f);
    Sky->SetSessionFade(0.01f, true);
    bool bFaintStars = true;
    for (UInstancedStaticMeshComponent* Batch : StarBatches)
    {
        auto* Material = Cast<UMaterialInstanceDynamic>(Batch->GetMaterial(0));
        bFaintStars &= Batch->IsVisible() && Material && Material->K2_GetScalarParameterValue(TEXT("StarFade")) == 0.01f;
    }
    auto* GuideMaterial = Guides ? Cast<UMaterialInstanceDynamic>(Guides->GetMaterial(0)) : nullptr;
    TestTrue(TEXT("First faint frame restores all batches with the exposure selected during blackout"),
        bFaintStars && GuideMaterial && Guides->IsVisible()
        && FMath::IsNearlyEqual(GuideMaterial->K2_GetScalarParameterValue(TEXT("Starlight")), 0.105f * 0.915f * 0.5f * 0.01f));
    Sky->SetSessionFade(1.0f);
    bool bSawMeteor = false;
    for (int32 Step = 0; Step < 40; ++Step)
    {
        Sky->Advance(0.1f, FVector::ForwardVector);
        bSawMeteor |= Tail && Tail->IsVisible();
    }
    TestFalse(TEXT("An extended blackout neither accumulates meteors nor replays a requested shower"), bSawMeteor);

    Sky->SetSessionFade(0.0f);
    Sky->SetSkyVisibility(false, false);
    Sky->SetSessionFade(1.0f);
    TestFalse(TEXT("Leaving the sky while dark keeps it off as the fade clears"), Sky->IsVisible());
    Sky->SetSkyVisibility(true, false);
    Sky->StartShower();
    Sky->Advance(0.15f, FVector::ForwardVector);
    Sky->Advance(0.23f, FVector::ForwardVector);
    TestTrue(TEXT("A new shower works after relighting without enabling guides"), Tail && Tail->IsVisible()
        && Guides && !Guides->IsVisible());
    Sky->SetSkyVisibility(false, false);
    Sky->SetSkyVisibility(true, false);
    TestTrue(TEXT("Switching scenes clears the previous meteor trail"), Tail && !Tail->IsVisible());
    Owner->Destroy();
    return true;
}

#endif

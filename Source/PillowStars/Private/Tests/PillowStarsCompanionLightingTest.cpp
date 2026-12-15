#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsCompanion.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsLightingTest, "PillowStars.Companion.ContactLighting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsLightingTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Game world"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Companion = NewObject<UPillowStarsCompanion>(Owner);
    Owner->SetRootComponent(Companion);
    Companion->RegisterComponent();
    Companion->Build();
    auto* Rig = Owner->FindComponentByClass<UPillowStarsCompanionRig>();
    TArray<UStaticMeshComponent*> Patches;
    if (Rig)
    {
        for (USceneComponent* Child : Rig->GetAttachChildren())
        {
            if (auto* Part = Cast<UStaticMeshComponent>(Child)) { Patches.Add(Part); }
        }
    }
    if (!TestTrue(TEXT("Contact planes use the shared material with individual opacity"),
        Patches.Num() == 4 && Patches[0]->GetCustomPrimitiveDataIndexForScalarParameter(TEXT("ContactDensity")) == 0
        && Patches[0]->GetMaterial(0) == Patches.Last()->GetMaterial(0)))
    {
        Owner->Destroy();
        return false;
    }
    const FVector Eye(200.0, 0.0, 150.0);
    const FPillowStarsBedOccluder Bed{FVector(-80, 0, 34.5), FVector::ForwardVector, FVector(90, 100, 26.5)};
    const auto Sample = [&]()
    {
        Companion->Advance(1.0f / 60.0f, Eye);
        Rig->RefreshBoneTransforms();
    };
    const auto VisibleAt = [&](double Surface)
    {
        int32 Count = 0;
        for (auto* Patch : Patches)
        {
            if (!Patch->IsVisible()) { continue; }
            const double Height = Patch->GetComponentLocation().Z - Surface;
            if (Height <= 0.0 || Height > 0.35) { return -1; }
            ++Count;
        }
        return Count;
    };
    Companion->Place(FVector(0, 0, 61), FVector::ForwardVector);
    Sample();
    TestEqual(TEXT("No invented support plane"), VisibleAt(61), 0);
    Companion->SetBedOccluder(Bed);
    Sample();
    TestEqual(TEXT("Only seated pelvis casts on the mattress"), VisibleAt(61), 1);
    auto* Material = Cast<UMaterialInstanceDynamic>(Rig->GetMaterial(0));
    if (TestNotNull(TEXT("Dynamic companion lighting"), Material))
    {
        const FLinearColor Before = Material->K2_GetVectorParameterValue(TEXT("CompanionTint"));
        Companion->SetLightWarmth(-0.88f);
        Sample();
        const float AfterOne = Material->K2_GetScalarParameterValue(TEXT("CompanionWarmth"));
        for (int32 I = 0; I < 36; ++I) { Sample(); }
        TestTrue(TEXT("The key cools gradually without altering room exposure"),
            AfterOne < 0.0f && AfterOne > -0.05f
            && FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("CompanionWarmth")), -0.88f)
            && Before.Equals(Material->K2_GetVectorParameterValue(TEXT("CompanionTint"))));
    }
    Companion->Place(FVector(-80, 0, 61), FVector::ForwardVector, false, true);
    Companion->SetBedOccluder(Bed);
    Sample();
    TestEqual(TEXT("Reclining brings the upper body into contact"), VisibleAt(61), 2);
    Companion->SetSessionFade(0.0f);
    TestEqual(TEXT("Goodnight leaves no shadow"), VisibleAt(61), 0);
    Companion->BeginDoorEntrance(FTransform(FVector(100, 0, 8)), Bed);
    Sample();
    TestEqual(TEXT("Two shoe contacts follow the entrance floor"), VisibleAt(8), 2);
    Companion->Clear();
    TestEqual(TEXT("Removing a companion clears floor contacts"), VisibleAt(8), 0);
    Owner->Destroy();
    return true;
}
#endif

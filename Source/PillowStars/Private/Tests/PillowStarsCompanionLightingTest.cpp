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
    TestTrue(TEXT("The rig and contact material use the expected primitive data slots"),
        Rig->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("CompanionLightHead")) == 0
        && Rig->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("CompanionLightLeftPalm")) == 4
        && Rig->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("CompanionLightRightPalm")) == 8
        && Rig->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("CompanionLightKey")) == 12
        && Rig->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("CompanionLightCrown")) == 16
        && Patches[0]->GetCustomPrimitiveDataIndexForScalarParameter(TEXT("ContactElongated")) == 1);
    bool HasFace = false, HasHair = false, HasFabric = false, HasIris = false;
    for (int32 Index = 0; Index < Rig->GetNumMaterials(); ++Index)
    {
        auto* Slot = Cast<UMaterialInstanceDynamic>(Rig->GetMaterial(Index));
        if (!Slot || !Slot->Parent) { continue; }
        const FLinearColor Response = Slot->K2_GetVectorParameterValue(TEXT("CompanionSurface"));
        const FString Name = Slot->Parent->GetName();
        HasFace |= Name == TEXT("MI_Surface_00") && Response.R == 1 && Response.B == 1 && Response.A == 0;
        HasIris |= Name == TEXT("MI_Surface_05") && Response.R == 1 && Response.A == 1;
        HasHair |= Name == TEXT("MI_Surface_12") && Response.G == 1 && Response.R == 0;
        HasFabric |= Response.R == 0 && Response.G == 0 && Response.B == 0;
    }
    TestTrue(TEXT("The default rig separates face, iris, hair and matte clothing"),
        HasFace && HasIris && HasHair && HasFabric);
    const auto Probe = [Rig](int32 Index)
    {
        const auto& Data = Rig->GetCustomPrimitiveData().Data;
        return Data.IsValidIndex(Index + 2) ? FVector(Data[Index], Data[Index + 1], Data[Index + 2]) : FVector::ZeroVector;
    };
    FVector Head;
    TestTrue(TEXT("The head and hand probes follow the final world pose"), Rig->GetActivityHead(Head)
        && Probe(0).Equals(Head, 0.01)
        && Probe(16).IsNormalized()
        && FVector::Distance(Probe(4), Rig->GetBoneLocation(TEXT("J_Bip_L_Hand"))) < 10.0
        && FVector::Distance(Probe(8), Rig->GetBoneLocation(TEXT("J_Bip_R_Hand"))) < 10.0);
    const FVector Key = Probe(12);
    Companion->Advance(1.0f / 60.0f, FVector(0, 300, 145));
    Rig->RefreshBoneTransforms();
    TestTrue(TEXT("Changing the viewer does not move the key"), Key.IsNormalized() && Key.Equals(Probe(12), 0.0001));
    auto* Material = Cast<UMaterialInstanceDynamic>(Rig->GetMaterial(0));
    if (TestNotNull(TEXT("Dynamic companion lighting"), Material))
    {
        const FLinearColor Before = Material->K2_GetVectorParameterValue(TEXT("CompanionTint"));
        Companion->SetLightWarmth(-0.88f, FVector::ForwardVector);
        Sample();
        const FVector FirstStep = Probe(12);
        const float AfterOne = Material->K2_GetScalarParameterValue(TEXT("CompanionWarmth"));
        for (int32 I = 0; I < 36; ++I) { Sample(); }
        TestTrue(TEXT("The key cools gradually without altering room exposure"),
            AfterOne < 0.0f && AfterOne > -0.05f
            && FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("CompanionWarmth")), -0.88f)
            && Before.Equals(Material->K2_GetVectorParameterValue(TEXT("CompanionTint"))));
        TestTrue(TEXT("The visible moon gradually biases the overhead light toward its own direction"),
            Key.X < FirstStep.X && FirstStep.X < Probe(12).X && Probe(12).X > 0.0 && Probe(12).Z > 0.5);
    }
    Companion->Place(FVector(-80, 0, 61), FVector::ForwardVector, false, true);
    Companion->SetBedOccluder(Bed);
    Sample();
    TestEqual(TEXT("Reclining reuses the foot patches for the lower legs"), VisibleAt(61), 4);
    TestTrue(TEXT("Pelvis and upper torso do not form one stacked dark disc"),
        FVector::Dist2D(Patches[2]->GetComponentLocation(), Patches[3]->GetComponentLocation()) > 26.0);
    Companion->SetBedOccluder({});
    Sample();
    TestEqual(TEXT("Removing the bed also clears the leg shadows"), VisibleAt(61), 0);
    Companion->SetBedOccluder(Bed);
    Sample();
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

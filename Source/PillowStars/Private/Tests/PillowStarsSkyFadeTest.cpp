#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsAtmosphere.h"
#include "PillowStarsSky.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsSkyFadeTest, "PillowStars.Desktop.SkyFade",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsSkyFadeTest::RunTest(const FString& Parameters)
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
    UPillowStarsAtmosphere* Weather = NewObject<UPillowStarsAtmosphere>(Owner);
    Owner->SetRootComponent(Weather);
    Weather->RegisterComponent();
    Weather->Build();
    Weather->Show(true, true);
    UPillowStarsSky* Sky = NewObject<UPillowStarsSky>(Owner);
    Sky->SetupAttachment(Weather);
    Sky->RegisterComponent();
    Sky->Build();
    Sky->SetSkyVisibility(true, true);
    Sky->StartShower();
    Sky->Advance(0.15f, FVector::ForwardVector);
    Sky->Advance(0.23f, FVector::ForwardVector);

    // Let the initial visibility changes reach the renderer before measuring a steady frame.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Owner, Weather, Sky]()
    {
        auto* Rain = FindObjectFast<UInstancedStaticMeshComponent>(Owner, TEXT("AtmosphereRain"));
        auto* Disc = FindObjectFast<UStaticMeshComponent>(Owner, TEXT("AtmosphereMoonEarthshine"));
        auto* Tail = FindObjectFast<UInstancedStaticMeshComponent>(Owner, TEXT("MeteorTail"));
        auto* Guides = FindObjectFast<UInstancedStaticMeshComponent>(Owner, TEXT("ConstellationGuides"));
        if (!TestTrue(TEXT("Rain, earthshine, shower and guide layers are available"),
            Rain && Disc && Tail && Tail->IsVisible() && Guides))
        {
            Owner->Destroy();
            return true;
        }
        const auto Scalar = [](UStaticMeshComponent* Mesh, FName Name)
        {
            auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
            return Material ? Material->K2_GetScalarParameterValue(Name) : -1.0f;
        };
        Weather->Advance(0.016f);
        Sky->Advance(0.016f, FVector::ForwardVector);
        TestTrue(TEXT("Rain streams transforms without rebuilding its render state"),
            Rain->IsRenderInstancesDirty() && !Rain->IsRenderStateDirty());
        TestTrue(TEXT("A moving shower streams its tail as instance data"),
            Tail->IsRenderInstancesDirty() && !Tail->IsRenderStateDirty());
        Weather->SetSessionFade(0.8f);
        TestFalse(TEXT("Fading a visible moon preserves the earthshine render state"), Disc->IsRenderStateDirty());

        Weather->Show(false, false);
        Sky->SetSkyVisibility(false, false);
        Weather->SetSessionFade(0.5f);
        Sky->SetSessionFade(0.5f, true);
        TestTrue(TEXT("Hidden materials skip the intermediate fade"),
            FMath::IsNearlyEqual(Scalar(Rain, TEXT("Starlight")), 0.080f * 0.8f)
            && FMath::IsNearlyEqual(Scalar(Disc, TEXT("StarFade")), 0.27f * 0.8f)
            && FMath::IsNearlyEqual(Scalar(Guides, TEXT("Starlight")), 0.105f * 0.915f));
        Weather->Show(true, true);
        Sky->SetSkyVisibility(true, true);
        TestTrue(TEXT("Revealing the layers applies the latest gain immediately"),
            FMath::IsNearlyEqual(Scalar(Rain, TEXT("Starlight")), 0.080f * 0.5f)
            && FMath::IsNearlyEqual(Scalar(Disc, TEXT("StarFade")), 0.27f * 0.5f)
            && FMath::IsNearlyEqual(Scalar(Guides, TEXT("Starlight")), 0.105f * 0.915f * 0.5f));
        Weather->SetSessionFade(0.0f);
        TestTrue(TEXT("A finished fade hides both weather layers"), !Rain->IsVisible() && !Disc->IsVisible());
        Weather->Show(false, false);
        Weather->SetSessionFade(1.0f);
        Weather->Show(false, true);
        TestTrue(TEXT("Returning from goodnight reveals only the chosen layer"), !Rain->IsVisible() && Disc->IsVisible());
        Owner->Destroy();
        return true;
    }));
    return true;
}

#endif

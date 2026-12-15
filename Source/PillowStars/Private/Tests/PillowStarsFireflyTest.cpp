#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsAtmosphere.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsFireflyTest, "PillowStars.Desktop.Fireflies",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsFireflyTest::RunTest(const FString& Parameters)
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
    auto* Atmosphere = NewObject<UPillowStarsAtmosphere>(Owner);
    Owner->SetRootComponent(Atmosphere);
    Atmosphere->RegisterComponent();
    auto* Camera = NewObject<UCameraComponent>(Owner);
    Camera->SetupAttachment(Atmosphere);
    Camera->RegisterComponent();
    Atmosphere->Build();
    Atmosphere->Show(false, false, true);
    auto* Lights = FindObjectFast<UInstancedStaticMeshComponent>(Owner, TEXT("AtmosphereFirelight"));
    auto* Material = Lights ? Cast<UMaterialInstanceDynamic>(Lights->GetMaterial(0)) : nullptr;
    if (!TestTrue(TEXT("Fireflies share a visible batch with one pulse per light"), Material && Lights->IsVisible()
        && Lights->GetInstanceCount() > 0 && Lights->GetInstanceCount() == Lights->PerInstanceSMCustomData.Num()))
    {
        Owner->Destroy();
        return false;
    }
    const auto Position = [Lights](int32 Index)
    {
        FTransform Pose;
        Lights->GetInstanceTransform(Index, Pose, true);
        return Pose.GetLocation();
    };
    const FVector Start = Position(0);
    const int32 Watched = Atmosphere->FindEveningLight(FVector::ZeroVector, FVector::ForwardVector);
    FVector First, Second;
    TestTrue(TEXT("A companion notices a real, forward light"), Atmosphere->GetEveningLight(Watched, First)
        && First.X > 0.0 && First.Equals(Position(Watched), 0.01));
    const TArray<float> Pulses = Lights->PerInstanceSMCustomData;
    Camera->SetRelativeLocationAndRotation(FVector(75, 22, 14), FRotator(17, 112, 0));
    Atmosphere->Show(false, false, true);
    Atmosphere->Advance(0.0f);
    TestTrue(TEXT("Turning and moving the head does not reposition fireflies"), Start.Equals(Position(0)));
    Atmosphere->Advance(0.5f);
    const FVector Hover = Position(0);
    TestTrue(TEXT("The same light carries the gaze as it moves"), Atmosphere->GetEveningLight(Watched, Second)
        && !First.Equals(Second) && Second.Equals(Position(Watched), 0.01));
    TestTrue(TEXT("A firefly drifts slowly"), !Start.Equals(Hover) && FVector::Distance(Hover, Start) < 12.0);
    bool bBrighter = false;
    bool bDimmer = false;
    for (int32 Index = 0; Index < Pulses.Num(); ++Index)
    {
        bBrighter |= Lights->PerInstanceSMCustomData[Index] > Pulses[Index];
        bDimmer |= Lights->PerInstanceSMCustomData[Index] < Pulses[Index];
    }
    TestTrue(TEXT("Pulses brighten and dim independently"), bBrighter && bDimmer);
    Atmosphere->SetSessionFade(0.35f);
    TestEqual(TEXT("The sky slider attenuates the shared material"), Material->K2_GetScalarParameterValue(TEXT("StarFade")), 0.35f);
    Atmosphere->Show(false, false);
    TestFalse(TEXT("Switching the effect off releases the target"), Atmosphere->GetEveningLight(Watched, Second));
    Atmosphere->SetSessionFade(0.7f);
    Atmosphere->Advance(8.0f);
    TestTrue(TEXT("Deselected lights suspend motion and material changes"), !Lights->IsVisible()
        && Position(0).Equals(Hover) && Material->K2_GetScalarParameterValue(TEXT("StarFade")) == 0.35f);
    Atmosphere->Show(false, false, false, true);
    TestTrue(TEXT("Embers pick up the current gain"), Lights->IsVisible()
        && Material->K2_GetScalarParameterValue(TEXT("StarFade")) == 0.7f);

    // Every spark must recycle invisibly over a full lifetime, with no downward movement mid-flight.
    int32 Wraps = 0;
    bool bSmoothRise = true;
    for (int32 Step = 0; Step < 88; ++Step)
    {
        const double PreviousZ = Position(0).Z;
        const float LastPulse = Lights->PerInstanceSMCustomData[0];
        Atmosphere->Advance(0.25f);
        const double Rise = Position(0).Z - PreviousZ;
        if (Rise < 0.0)
        {
            ++Wraps;
            bSmoothRise &= LastPulse < 0.01f && Lights->PerInstanceSMCustomData[0] < 0.01f;
        }
        else
        {
            bSmoothRise &= Rise > 0.0 && Rise < 9.0;
        }
    }
    TestTrue(TEXT("Embers rise steadily and recycle out of sight"), bSmoothRise && Wraps > 0);
    const FVector Ember = Position(0);
    Atmosphere->SetSessionFade(0.0f);
    Atmosphere->Advance(7.0f);
    TestTrue(TEXT("Goodnight suspends rendering and motion"), !Lights->IsVisible() && Position(0).Equals(Ember));
    Atmosphere->Show(false, false, true);
    Atmosphere->SetSessionFade(1.0f);
    TestTrue(TEXT("A scene chosen in the dark resumes at its own paused phase"), Lights->IsVisible() && Position(0).Equals(Hover));
    Owner->Destroy();
    return true;
}

#endif

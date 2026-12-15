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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsAtmosphereBenchmark, "PillowPerf.Atmosphere",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsAtmosphereBenchmark::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    }
    if (!TestNotNull(TEXT("Active desktop session"), World)) { return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Weather = NewObject<UPillowStarsAtmosphere>(Owner);
    Owner->SetRootComponent(Weather);
    Weather->RegisterComponent();
    Weather->Build();
    // Measure the game thread including the instance and custom data submissions.
    // Compare every light outside the timer. Switch order each frame and sample
    // both a fresh session and an eight-hour continuous session.
    constexpr int32 Count = 4096;
    for (bool bEmbers : {false, true})
    {
        Weather->Show(false, false, !bEmbers, bEmbers);
        if (!TestEqual(TEXT("All lights loaded"), Weather->MoteTransforms.Num(), 126)) { break; }
        double& Time = bEmbers ? Weather->EmberTime : Weather->FireflyTime;
        TArray<FTransform> First;
        TArray<float> Pulses;
        TArray<uint64> Timings[2];
        double PeakDistance = 0.0;
        float PeakPulse = 0.0f;
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            const double At = Frame / 72.0 + (Frame >= Count / 2 ? 28800.0 : 0.0);
            for (int32 Pass = 0; Pass < 2; ++Pass)
            {
                const int32 Mode = (Pass + Frame) % 2;
                Time = At;
                const uint64 Start = FPlatformTime::Cycles64();
                if (Mode == 0) { Weather->UpdateFirelight<true>(0.0f); }
                else { Weather->UpdateFirelight<false>(0.0f); }
                const uint64 End = FPlatformTime::Cycles64();
                Timings[Mode].Add(End - Start);
                if (Pass == 0) { First = Weather->MoteTransforms; Pulses = Weather->MotePulses; }
            }
            for (int32 I = 0; I < First.Num(); ++I)
            {
                PeakDistance = FMath::Max(PeakDistance, FVector::Dist(First[I].GetLocation(), Weather->MoteTransforms[I].GetLocation()));
                PeakPulse = FMath::Max(PeakPulse, FMath::Abs(Pulses[I] - Weather->MotePulses[I]));
            }
        }
        const double Us = FPlatformTime::GetSecondsPerCycle64() * 1.e6;
        for (auto& Times : Timings) { Times.Sort(); }
        AddInfo(FString::Printf(TEXT("%s %d paired frames. Direct vs table median %.2f/%.2f us, P95 %.2f/%.2f us. Peak error %.3g cm, pulse %.3g."),
            bEmbers ? TEXT("Embers") : TEXT("Fireflies"), Count,
            Timings[0][Count / 2] * Us, Timings[1][Count / 2] * Us, Timings[0][Count * 95 / 100] * Us,
            Timings[1][Count * 95 / 100] * Us, PeakDistance, PeakPulse));
        TestTrue(TEXT("Light trajectories and independent pulses match direct evaluation"),
            PeakDistance < 1.e-6 && PeakPulse <= 1.e-7f);
    }
    Owner->Destroy();
    return true;
}

#endif

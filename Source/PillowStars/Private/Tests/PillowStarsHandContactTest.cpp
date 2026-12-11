#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsHandContact.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsHandContactTest, "PillowStars.Companion.HandContact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsHandContactTest::RunTest(const FString& Parameters)
{
    const FPillowHandContactTargets Targets{FVector(100, 200, 150), FVector(100, 200, 112)};
    const auto PointingHand = [](const FVector& Tip)
    {
        return FPillowHandContactSample{Tip, Tip + FVector(2, 0, 0), Tip + FVector(6, 0, 0), Tip + FVector(11, 0, -3)};
    };
    const EPillowHandContact None = EPillowHandContact::None;
    const EPillowHandContact Poke = EPillowHandContact::Poke;
    const EPillowHandContact Stroke = EPillowHandContact::Stroke;

    FPillowHandContact RightHand;
    const auto Approach = [&](const FVector& Target, double Distance, double Now)
    {
        return RightHand.Update(PointingHand(Target + FVector(Distance, 0, 0)), Targets, 1.0, Now);
    };
    TestTrue(TEXT("Aiming at the avatar from a distance does not count as contact"),
        Approach(Targets.Head, 65.0, 1.0).Type == None && Approach(Targets.Head, 60.0, 1.05).Type == None);
    Approach(Targets.Head, 22.0, 1.25);
    const FPillowHandContactEvent HeadTap = Approach(Targets.Head, 16.0, 1.30);
    TestTrue(TEXT("An extended index finger reaching the head produces a single poke at the fingertip"),
        HeadTap.Type == Poke && HeadTap.Position.Equals(Targets.Head + FVector(16, 0, 0)));
    TestTrue(TEXT("Holding the finger and moving slightly inside the head do not repeat the poke"),
        Approach(Targets.Head, 15.0, 1.38).Type == None && Approach(Targets.Head, 17.0, 1.46).Type == None);
    Approach(Targets.Head, 22.0, 1.77);
    TestTrue(TEXT("Withdrawing releases the poke for a later touch"), Approach(Targets.Head, 16.0, 1.82).Type == Poke);

    FPillowHandContact LeftHand;
    const auto ChestTap = [&](FPillowHandContact& Detector, bool bExposed)
    {
        FPillowHandContactSample Hand = PointingHand(Targets.Chest + FVector(22, 0, 0));
        Detector.Update(Hand, Targets, 1.0, 3.0);
        Hand = PointingHand(Targets.Chest + FVector(15, 0, 0));
        Hand.bTipExposed = bExposed;
        return Detector.Update(Hand, Targets, 1.0, 3.05).Type;
    };
    TestTrue(TEXT("Another hand can independently poke the chest"), ChestTap(LeftHand, true) == Poke);
    LeftHand = {};
    TestTrue(TEXT("A fingertip inside the bed does not poke through the mattress"), ChestTap(LeftHand, false) == None);

    RightHand = {};
    RightHand.Update(PointingHand(Targets.Head + FVector(22, 0, 0)), Targets, 1.0, 4.0);
    TestTrue(TEXT("Reacquiring a hand already inside the volume does not report a poke"),
        RightHand.Update(PointingHand(Targets.Head + FVector(16, 0, 0)), Targets, 1.0, 4.3).Type == None);
    RightHand = {};
    Approach(Targets.Head, 22.0, 4.5);
    FPillowHandContactSample BentFinger = PointingHand(Targets.Head + FVector(16, 0, 0));
    BentFinger.IndexDistal = BentFinger.IndexTip + FVector(0, -2, 0);
    TestTrue(TEXT("A curled finger does not poke on distance alone"),
        RightHand.Update(BentFinger, Targets, 1.0, 4.55).Type == None);
    RightHand = {};
    Approach(Targets.Head, 18.4, 4.6);
    TestTrue(TEXT("A gentle forward touch can trigger a reaction without a jab"),
        Approach(Targets.Head, 17.8, 4.66).Type == Poke);
    RightHand = {};
    Approach(Targets.Head, 18.03, 4.7);
    TestTrue(TEXT("Tracking jitter at the surface does not count as a touch"),
        Approach(Targets.Head, 17.98, 4.76).Type == None);

    const auto RunPalmStroke = [&](bool bJitter, double Scale)
    {
        FPillowHandContact Detector;
        const FPillowHandContactTargets ScaledTargets{Targets.Head * Scale, Targets.Chest * Scale};
        int32 Strokes = 0;
        for (int32 Frame = 0; Frame <= 12; ++Frame)
        {
            const double Angle = bJitter ? (Frame % 2) * 0.06 : (Frame - 6) * 0.084;
            FPillowHandContactSample Hand = PointingHand((Targets.Head + FVector(0, 0, 32)) * Scale);
            Hand.Palm = (Targets.Head + 20.0 * FVector(0, FMath::Sin(Angle), FMath::Cos(Angle))) * Scale;
            Strokes += Detector.Update(Hand, ScaledTargets, Scale, 5.0 + Frame / 60.0).Type == Stroke;
        }
        return Strokes;
    };
    TestEqual(TEXT("A palm sweeping along the scalp produces one stroke"), RunPalmStroke(false, 1.0), 1);
    TestEqual(TEXT("World scale leaves the gesture unchanged"), RunPalmStroke(false, 2.0), 1);
    TestEqual(TEXT("A jittering hand held by the head does not count as a stroke"), RunPalmStroke(true, 1.0), 0);
    return true;
}

#endif

#include "PillowStarsSocialSignals.h"

bool FPillowSocialSignals::FSweep::Advance(double Value, float Step, bool bPitch)
{
    // Follow the last extremum. Small tracking reversals do not start a new stroke.
    Age += Step;
    if (!bStarted || Age > (bPitch ? 0.48f : 0.55f))
    {
        Pivot = Upper = Value;
        Age = UpperAge = 0.0f;
        Direction = bPitch ? 1 : 0; // A nod starts downward. A wave can start either way.
        Strokes = 0;
        bStarted = true;
        return false;
    }
    if (!Direction)
    {
        // Acquisition (or cooldown expiry) may be halfway through the first swing.
        // Track both extrema until one whole stroke picks the initial direction.
        UpperAge += Step;
        if (Value <= Pivot) { Pivot = Value; Age = 0.0f; }
        if (Value >= Upper || UpperAge > 0.55f) { Upper = Value; UpperAge = 0.0f; }
        if (Value - Pivot >= 10.0) { Direction = 1; }
        else if (Upper - Value >= 10.0)
        {
            Direction = -1;
            Pivot = Upper;
            Age = UpperAge;
        }
        else { return false; }
    }
    const double Travel = Value - Pivot;
    // Start timing on movement. A pause while reading the invitation must not consume
    // part of the first nod, but a pause between two separate nods breaks the pair.
    if (bPitch && Strokes == 0 && FMath::Abs(Travel) < 1.0)
    {
        Age = 0.0f;
        return false;
    }
    if (Travel * Direction < 0.0)
    {
        Pivot = Value;
        Age = 0.0f;
        return false;
    }
    if (Travel * Direction < (bPitch ? 7.0 : 10.0)) { return false; }
    if (Age < (bPitch ? 0.055f : 0.04f))
    {
        *this = {};
        return false;
    }
    Pivot = Value;
    Age = 0.0f;
    Direction = -Direction;
    return ++Strokes == (bPitch ? 4 : 3);
}

void FPillowSocialSignals::Reset()
{
    *this = {};
}

void FPillowSocialSignals::DiscardTracking()
{
    Nod = {};
    Hands[0] = {};
    Hands[1] = {};
    Facing = FVector::ZeroVector;
}

EPillowSocialSignal FPillowSocialSignals::Advance(float DeltaSeconds, const FVector& Viewer,
    const FVector& ViewForward, const FVector& Head, double UnitsPerCm,
    const TOptional<FVector>& LeftPalm, const TOptional<FVector>& RightPalm, bool bAllowWave)
{
    constexpr EPillowSocialSignal None = EPillowSocialSignal::None;
    if (FMath::IsFinite(DeltaSeconds) && DeltaSeconds > 0.0f)
    {
        WaveCooldown = FMath::Max(0.0f, WaveCooldown - DeltaSeconds);
        NodCooldown = FMath::Max(0.0f, NodCooldown - DeltaSeconds);
    }
    if (!(DeltaSeconds > 0.0f && DeltaSeconds <= 0.10f) || !FMath::IsFinite(UnitsPerCm)
        || UnitsPerCm <= UE_SMALL_NUMBER || Viewer.ContainsNaN() || ViewForward.ContainsNaN() || Head.ContainsNaN())
    {
        DiscardTracking();
        return None;
    }
    const FVector Forward = ViewForward.GetSafeNormal();
    const FVector ToHead = (Head - Viewer) / UnitsPerCm;
    const double Range = ToHead.Size();
    if (Range < 70.0 || Range > 350.0 || ToHead.SizeSquared2D() < FMath::Square(35.0)
        || (Forward | ToHead) < Range * FMath::Cos(FMath::DegreesToRadians(25.0)))
    {
        DiscardTracking();
        return None;
    }

    // Hold the horizontal frame still, so turning the headset cannot swing a stationary hand.
    const FVector Yaw = Forward.GetSafeNormal2D();
    if (Yaw.IsNearlyZero()) { DiscardTracking(); return None; }
    if ((Facing | Yaw) < FMath::Cos(FMath::DegreesToRadians(11.0))
        || FVector::DistSquared(Origin, Viewer) > FMath::Square(8.0 * UnitsPerCm)
        || FVector::DistSquared(LastHead, Head) > FMath::Square(9.0 * UnitsPerCm)
        || (Forward | LastView) < FMath::Cos(FMath::DegreesToRadians(1.5 + DeltaSeconds * 270.0)))
    {
        DiscardTracking();
        Origin = Viewer;
        Facing = Yaw;
    }
    LastHead = Head;
    LastView = Forward;

    const FVector Right = FVector::UpVector.Cross(Facing);
    const auto Waved = [&](FHand& Hand, const TOptional<FVector>& Palm)
    {
        if (!bAllowWave || !Palm || Palm->ContainsNaN())
        {
            Hand = {};
            return false;
        }
        const FVector Offset = (*Palm - Viewer) / UnitsPerCm;
        const double Depth = Facing | Offset;
        if (Offset.Z < -25.0 || Offset.Z > 42.0 || Depth < 15.0 || Offset.SizeSquared() > FMath::Square(90.0)
            || Offset.SizeSquared() < FMath::Square(23.0) || (Offset - ToHead).SizeSquared() < FMath::Square(30.0)
            || (Hand.Previous && FVector::DistSquared(*Hand.Previous, *Palm)
                > FMath::Square((2.0 + 370.0 * DeltaSeconds) * UnitsPerCm)))
        {
            Hand = {};
            return false;
        }
        Hand.Previous = *Palm;
        const double Lateral = ((*Palm - Origin) | Right) / UnitsPerCm;
        return Hand.Swing.Advance(Lateral, DeltaSeconds, false);
    };
    // A wave can begin a conversation and the viewer can answer with a nod right away.
    if (WaveCooldown <= 0.0f && (Waved(Hands[0], LeftPalm) || Waved(Hands[1], RightPalm)))
    {
        DiscardTracking();
        WaveCooldown = 3.0f;
        return EPillowSocialSignal::Wave;
    }
    if (NodCooldown <= 0.0f && Nod.Advance(-FMath::RadiansToDegrees(FMath::Asin(Forward.Z)), DeltaSeconds, true))
    {
        DiscardTracking();
        NodCooldown = 3.0f;
        return EPillowSocialSignal::Nod;
    }
    return None;
}

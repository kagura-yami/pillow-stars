#include "PillowStarsHandContact.h"

namespace
{
constexpr double HeadRadius = 18.0;
constexpr double ChestRadius = 20.0;
constexpr double MinimumPokeApproachSpeed = 24.0;
constexpr double GentlePressDelay = 0.22;

double StrokeStep(const FVector& Previous, const FVector& Current, const FVector& Travel,
    double InsideRadius, double OutsideRadius, double Delta)
{
    const double Distance = Current.Length();
    if (Distance < InsideRadius || Distance > OutsideRadius || Previous.Length() > OutsideRadius + 1.0)
    {
        return 0.0;
    }

    const FVector SurfaceNormal = Current / Distance;
    const FVector Step = Current - Previous;
    // Require tangential motion from the hand itself, independent of the avatar's head movement.
    const double Tangential = FVector::VectorPlaneProject(Step, SurfaceNormal).Length();
    const double HandTangential = FVector::VectorPlaneProject(Travel, SurfaceNormal).Length();
    if (Tangential < 2.0 * Delta || HandTangential < 2.0 * Delta || Tangential < FMath::Abs(Step | SurfaceNormal)
        || Travel.Length() > 150.0 * Delta)
    {
        return 0.0;
    }
    return FMath::Min(Tangential, HandTangential);
}

bool Poked(const FVector& Previous, const FVector& Current, const FVector& Travel,
    const FVector& FingerDirection, double Radius, double Delta)
{
    if (Previous.SquaredLength() <= FMath::Square(Radius) || (Current - Previous).IsNearlyZero())
    {
        return false;
    }

    const FVector Closest = FMath::ClosestPointOnSegment(FVector::ZeroVector, Previous, Current);
    const FVector Inward = -Previous.GetSafeNormal();
    // Sliding past the edge of the cheek should not turn into a jab.
    const double Approach = Travel | Inward;
    return Closest.SquaredLength() <= FMath::Square(Radius) && Approach >= MinimumPokeApproachSpeed * Delta
        && Approach >= 0.72 * Travel.Length() && ((Current - Previous) | Inward) >= 0.5 * Approach
        && (FingerDirection | Inward) >= 0.55;
}

bool StartedPress(const FVector& Previous, const FVector& Current, const FVector& Travel, double Radius, double Delta)
{
    const double Approach = Travel | (-Previous.GetSafeNormal());
    return Previous.Length() > Radius && Current.Length() <= Radius && Approach >= 2.0 * Delta
        && Travel.Length() < MinimumPokeApproachSpeed * Delta;
}
}

bool FPillowHandContact::IsNearCompanion(const FPillowHandContactSample& Hand,
    const FPillowHandContactTargets& Targets, double UnitsPerCentimeter)
{
    return (Hand.bTipExposed && (FVector::DistSquared(Hand.IndexTip, Targets.Head)
               <= FMath::Square((HeadRadius + 6.0) * UnitsPerCentimeter)
           || FVector::DistSquared(Hand.IndexTip, Targets.Chest) <= FMath::Square((ChestRadius + 5.0) * UnitsPerCentimeter)))
        || (Hand.bPalmExposed && FVector::DistSquared(Hand.Palm, Targets.Head)
            <= FMath::Square((HeadRadius + 8.0) * UnitsPerCentimeter));
}

FPillowHandContactEvent FPillowHandContact::Update(const FPillowHandContactSample& Hand,
    const FPillowHandContactTargets& Targets, double UnitsPerCentimeter, double Now)
{
    if (UnitsPerCentimeter <= 0.0 || !FMath::IsFinite(UnitsPerCentimeter) || !FMath::IsFinite(Now)
        || Hand.IndexTip.ContainsNaN() || Hand.IndexDistal.ContainsNaN() || Hand.IndexKnuckle.ContainsNaN()
        || Hand.Palm.ContainsNaN() || Targets.Head.ContainsNaN() || Targets.Chest.ContainsNaN())
    {
        *this = {};
        return {};
    }

    const FPillowHandContactSample LastHand = PreviousHand;
    const FPillowHandContactTargets LastTargets = PreviousTargets;
    const double Delta = Now - PreviousTime;
    const bool bContinuous = bHasPrevious && Delta > 0.0 && Delta <= 0.12
        && FVector::DistSquared(LastTargets.Head, Targets.Head) <= FMath::Square(8.0 * UnitsPerCentimeter)
        && FVector::DistSquared(LastTargets.Chest, Targets.Chest) <= FMath::Square(8.0 * UnitsPerCentimeter);
    PreviousHand = Hand;
    PreviousTargets = Targets;
    PreviousTime = Now;
    bHasPrevious = true;

    const FVector TipTravel = (Hand.IndexTip - LastHand.IndexTip) / UnitsPerCentimeter;
    const FVector PalmTravel = (Hand.Palm - LastHand.Palm) / UnitsPerCentimeter;
    if (!bContinuous || TipTravel.Length() > 650.0 * Delta || PalmTravel.Length() > 650.0 * Delta)
    {
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        PressTime = 0.0;
        bTipReady = bPalmReady = false;
        bPokeLatched = false;
        bStrokeLatched = false;
        return {};
    }

    const FVector TipToHead = (Hand.IndexTip - Targets.Head) / UnitsPerCentimeter;
    const FVector TipToChest = (Hand.IndexTip - Targets.Chest) / UnitsPerCentimeter;
    const FVector PreviousTipToHead = (LastHand.IndexTip - LastTargets.Head) / UnitsPerCentimeter;
    const FVector PreviousTipToChest = (LastHand.IndexTip - LastTargets.Chest) / UnitsPerCentimeter;
    const FVector PalmToHead = (Hand.Palm - Targets.Head) / UnitsPerCentimeter;
    const FVector PreviousPalmToHead = (LastHand.Palm - LastTargets.Head) / UnitsPerCentimeter;
    const bool bTip = Hand.bTipExposed && LastHand.bTipExposed;
    const bool bPalm = Hand.bPalmExposed && LastHand.bPalmExposed;
    bTipReady = bTip && (bTipReady || PreviousTipToHead.Length() > HeadRadius + 0.35);
    bPalmReady = bPalm && (bPalmReady || PreviousPalmToHead.Length() > HeadRadius + 3.5);
    if ((!Hand.bTipExposed || TipToHead.Length() > HeadRadius + 3.0)
        && (!Hand.bPalmExposed || PalmToHead.Length() > HeadRadius + 5.0))
    {
        bStrokeLatched = false;
        StrokeTime = StrokeDistance = PressTime = 0.0;
    }
    if (TipToHead.Length() > HeadRadius + 3.0 && TipToChest.Length() > ChestRadius + 3.0)
    {
        bPokeLatched = false;
    }

    const FVector FingerDirection = (Hand.IndexTip - Hand.IndexDistal).GetSafeNormal();
    const FVector IndexDirection = (Hand.IndexDistal - Hand.IndexKnuckle).GetSafeNormal();
    if (!bPokeLatched && !bStrokeLatched && bTip
        && (FingerDirection | IndexDirection) >= 0.60
        && (Poked(PreviousTipToHead, TipToHead, TipTravel, FingerDirection, HeadRadius, Delta)
            || Poked(PreviousTipToChest, TipToChest, TipTravel, FingerDirection, ChestRadius, Delta)))
    {
        bPokeLatched = true;
        PressTime = 0.0;
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        if (Now >= NextReaction)
        {
            NextReaction = Now + 0.40;
            return {EPillowHandContact::Poke, Hand.IndexTip};
        }
    }

    if (bPokeLatched || bStrokeLatched) { return {}; }

    // Require a fresh approach from the hand before accepting a resting touch.
    // Reacquiring tracking inside the face or the head moving into a still hand do not qualify.
    if (PressTime > 0.0)
    {
        const double Gap = bPalmPress ? PalmToHead.Length() - HeadRadius - 3.0 : TipToHead.Length() - HeadRadius;
        if (!(bPalmPress ? bPalm : bTip) || Gap > 0.8 || Gap < -6.0)
        {
            PressTime = 0.0;
        }
        else if ((PressTime += Delta) >= GentlePressDelay)
        {
            bStrokeLatched = true;
            if (Now >= NextReaction)
            {
                NextReaction = Now + 0.5;
                return {EPillowHandContact::Stroke, bPalmPress ? Hand.Palm : Hand.IndexTip};
            }
            return {};
        }
    }
    else
    {
        bPalmPress = bPalmReady && StartedPress(PreviousPalmToHead, PalmToHead, PalmTravel, HeadRadius + 3.0, Delta);
        if (bPalmPress || (bTipReady && StartedPress(PreviousTipToHead, TipToHead, TipTravel, HeadRadius, Delta)))
        {
            bTipReady = bPalmReady = false;
            PressTime = Delta;
        }
    }
    const double FingerStroke = bTip
        ? StrokeStep(PreviousTipToHead, TipToHead, TipTravel, HeadRadius - 5.0, HeadRadius + 2.0, Delta) : 0.0;
    const double PalmStroke = bPalm
        ? StrokeStep(PreviousPalmToHead, PalmToHead, PalmTravel, HeadRadius - 4.0, HeadRadius + 4.0, Delta) : 0.0;
    const double Stroke = FMath::Max(FingerStroke, PalmStroke);
    if (Stroke <= 0.0)
    {
        StrokeDistance = FMath::Max(0.0, StrokeDistance - Delta * 22.0);
        StrokeTime = FMath::Max(0.0, StrokeTime - Delta * 1.5);
        return {};
    }

    const bool bUsePalm = PalmStroke > 0.0 && (FingerStroke <= 0.0 || (StrokeTime > 0.0 && bStrokeFromPalm));
    const FVector& ContactPoint = bUsePalm ? Hand.Palm : Hand.IndexTip;
    if (StrokeTime <= 0.0 || bUsePalm != bStrokeFromPalm)
    {
        StrokeOrigin = bUsePalm ? LastHand.Palm : LastHand.IndexTip;
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        bStrokeFromPalm = bUsePalm;
    }
    StrokeDistance += bUsePalm ? PalmStroke : FingerStroke;
    StrokeTime += Delta;
    if (StrokeDistance >= 2.2 && StrokeTime >= 0.16 && Now >= NextReaction
        && FVector::DistSquared(ContactPoint, StrokeOrigin) >= FMath::Square(1.8 * UnitsPerCentimeter))
    {
        NextReaction = Now + 0.5;
        bStrokeLatched = true;
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        return {EPillowHandContact::Stroke, ContactPoint};
    }
    return {};
}

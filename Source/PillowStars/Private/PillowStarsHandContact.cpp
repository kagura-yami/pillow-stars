#include "PillowStarsHandContact.h"

namespace
{
constexpr double HeadRadius = 18.0;
constexpr double ChestRadius = 20.0;
constexpr double MinimumPokeApproachSpeed = 8.0;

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
    if (Tangential < 8.0 * Delta || HandTangential < 8.0 * Delta || Tangential < FMath::Abs(Step | SurfaceNormal)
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
    return Closest.SquaredLength() <= FMath::Square(Radius) && (Travel | Inward) >= MinimumPokeApproachSpeed * Delta
        && (FingerDirection | Inward) >= 0.55;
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
        bPokeLatched = false;
        return {};
    }

    const FVector TipToHead = (Hand.IndexTip - Targets.Head) / UnitsPerCentimeter;
    const FVector TipToChest = (Hand.IndexTip - Targets.Chest) / UnitsPerCentimeter;
    const FVector PreviousTipToHead = (LastHand.IndexTip - LastTargets.Head) / UnitsPerCentimeter;
    const FVector PreviousTipToChest = (LastHand.IndexTip - LastTargets.Chest) / UnitsPerCentimeter;
    if (TipToHead.Length() > HeadRadius + 3.0 && TipToChest.Length() > ChestRadius + 3.0)
    {
        bPokeLatched = false;
    }

    const FVector FingerDirection = (Hand.IndexTip - Hand.IndexDistal).GetSafeNormal();
    const FVector IndexDirection = (Hand.IndexDistal - Hand.IndexKnuckle).GetSafeNormal();
    if (!bPokeLatched && Hand.bTipExposed && LastHand.bTipExposed
        && (FingerDirection | IndexDirection) >= 0.60
        && (Poked(PreviousTipToHead, TipToHead, TipTravel, FingerDirection, HeadRadius, Delta)
            || Poked(PreviousTipToChest, TipToChest, TipTravel, FingerDirection, ChestRadius, Delta)))
    {
        bPokeLatched = true;
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        if (Now >= NextReaction)
        {
            NextReaction = Now + 0.40;
            return {EPillowHandContact::Poke, Hand.IndexTip};
        }
    }

    const double FingerStroke = Hand.bTipExposed && LastHand.bTipExposed
        ? StrokeStep(PreviousTipToHead, TipToHead, TipTravel, HeadRadius - 3.0, HeadRadius + 2.0, Delta) : 0.0;
    const double PalmStroke = Hand.bPalmExposed && LastHand.bPalmExposed
        ? StrokeStep((LastHand.Palm - LastTargets.Head) / UnitsPerCentimeter,
            (Hand.Palm - Targets.Head) / UnitsPerCentimeter, PalmTravel, HeadRadius - 2.0, HeadRadius + 4.0, Delta) : 0.0;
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
    if (StrokeDistance >= 3.5 && StrokeTime >= 0.16 && Now >= NextReaction
        && FVector::DistSquared(ContactPoint, StrokeOrigin) >= FMath::Square(2.8 * UnitsPerCentimeter))
    {
        NextReaction = Now + 0.5;
        StrokeDistance = 0.0;
        StrokeTime = 0.0;
        return {EPillowHandContact::Stroke, ContactPoint};
    }
    return {};
}

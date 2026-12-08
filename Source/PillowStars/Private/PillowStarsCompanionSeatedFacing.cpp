#include "PillowStarsCompanion.h"

#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Math/Box2D.h"

namespace
{
constexpr double StartTurnAngle = 14.0;
constexpr double MaximumStepAngle = 29.0;
constexpr double StableHeadingSeconds = 0.32;

FQuat YawRotation(double Degrees)
{
    return FQuat(FVector::UpVector, FMath::DegreesToRadians(Degrees));
}

bool ShoeOverBed(const FPillowStarsBedOccluder& Bed, const FTransform& Shoe,
    const FVector (&Sole)[2], double Margin)
{
    if (!Bed.IsValid())
    {
        return false;
    }
    const FVector Along = Bed.Outward.GetSafeNormal2D();
    const FVector Across = FVector::UpVector.Cross(Along);
    for (const FVector& Point : Sole)
    {
        const FVector Offset = Shoe.TransformPosition(Point) - Bed.Center;
        if (FMath::Abs(Offset | Along) <= Bed.HalfExtents.X + Margin
            && FMath::Abs(Offset | Across) <= Bed.HalfExtents.Y + Margin)
        {
            return true;
        }
    }
    return false;
}

double CushionHeight(const FPillowStarsBedOccluder& Bed, const FTransform& Shoe,
    const FVector (&Sole)[2], double Clearance)
{
    const double LowestSole = FMath::Min(Shoe.TransformVector(Sole[0]).Z, Shoe.TransformVector(Sole[1]).Z);
    return Bed.Center.Z + Bed.HalfExtents.Z + Clearance - LowestSole;
}

FVector CushionInset(const FPillowStarsBedOccluder& Mattress, TConstArrayView<FVector> Soles, double Unit)
{
    const FVector Along = Mattress.Outward.GetSafeNormal2D();
    const FVector Across = FVector::UpVector.Cross(Along);
    FBox2D Footprint(ForceInit);
    for (const FVector& Sole : Soles)
    {
        const FVector Offset = Sole - Mattress.Center;
        Footprint += FVector2D(Offset | Along, Offset | Across);
    }
    // Move the footprint as a pair so the inside shoe can sit on the cushion without crossing the other.
    const double Margin = 4.5 * Unit;
    const auto Fit = [Margin](double Extent, double Min, double Max)
    {
        const double Lower = -Extent + Margin - Min;
        const double Upper = Extent - Margin - Max;
        return Lower <= Upper ? FMath::Clamp(0.0, Lower, Upper) : (Lower + Upper) * 0.5;
    };
    const double ShiftAlong = Fit(Mattress.HalfExtents.X, Footprint.Min.X, Footprint.Max.X);
    const double ShiftAcross = Fit(Mattress.HalfExtents.Y, Footprint.Min.Y, Footprint.Max.Y);
    return Along * ShiftAlong + Across * ShiftAcross;
}
}

bool UPillowStarsCompanionRig::CaptureSeatedFoot(int32 Side, FTransform& Foot, FVector (&SolePoints)[2]) const
{
    const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
    const FLimb& Leg = Legs[Side];
    if (!Leg.IsValid() || !Pose.IsValidIndex(Leg.End) || !Pose.IsValidIndex(Leg.Extension))
    {
        return false;
    }
    const FTransform& Base = Pose[Leg.End];
    // During the first update after arrival, the rig may still be publishing the last standing pose.
    if (Base.GetLocation().X < 17.0 || Base.GetLocation().Z > -20.0)
    {
        return false;
    }
    Foot = Base * GetComponentTransform();
    SolePoints[0] = ShoeOffsets[Side][0];
    SolePoints[1] = Base.InverseTransformPosition(Pose[Leg.Extension].TransformPosition(ShoeOffsets[Side][1]));
    return true;
}

void UPillowStarsCompanionRig::ApplySeatedTurn(TArray<FTransform>& Pose) const
{
    if (SeatedTurn.bConstrainFeet && Pose.IsValidIndex(HipsIndex))
    {
        for (const int32 Bone : Subtrees[HipsIndex])
        {
            Pose[Bone].AddToTranslation(FVector(0.0, SeatedTurn.WeightShift, 0.0));
        }
        const FTransform& ToWorld = GetComponentTransform();
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Leg = Legs[Side];
            const FTransform Shoe = SeatedTurn.Feet[Side].GetRelativeTransform(ToWorld);
            const FVector Target = Shoe.GetLocation();
            const double Lift = FMath::SmoothStep(-33.0, -6.0, Target.Z);
            const FVector KneeBend = Pose[Leg.Lower].GetLocation() - Pose[Leg.Upper].GetLocation();
            const FVector FloorPole = KneeBend.GetSafeNormal();
            const FVector CushionPole(0.70, Side == 0 ? -0.19 : 0.19, 0.90);
            SolveLimb(Pose, Leg, Target, FMath::Lerp(FloorPole, CushionPole, Lift));
            RotateJoint(Pose, Leg.End, Shoe.GetRotation() * Pose[Leg.End].GetRotation().Inverse());
        }
    }
    RotateJoint(Pose, SpineIndex, FRotator(-SeatedTurn.Lean, 0.63 * SeatedTurn.LookPastSeat, 0.0).Quaternion());
    RotateJoint(Pose, ChestIndex, FRotator(0.0, 0.37 * SeatedTurn.LookPastSeat, 0.0).Quaternion());
    RotateJoint(Pose, HeadIndex, FRotator(0.0, 0.40 * SeatedTurn.LookPastSeat, 0.0).Quaternion());
}

void UPillowStarsCompanion::ResetSeatedFacing()
{
    SeatedFacing = {};
    if (MotionRig)
    {
        MotionRig->SeatedTurn = {};
    }
}

void UPillowStarsCompanion::AdvanceSeatedFacing(float DeltaSeconds, const FVector& Viewer)
{
    if (bEntering || bStanding || IsTransitioningPose() || CurrentPose != EPillowCompanionPose::Seated)
    {
        return;
    }
    FSeatedFacingState& Facing = SeatedFacing;
    FPillowCompanionSeatedTurnPose& Pose = MotionRig->SeatedTurn;
    const double Step = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, 0.065);
    const double Unit = GetWorld()->GetWorldSettings()->WorldToMeters * 0.01;
    const bool bReturningToBed = RequestedPose != EPillowCompanionPose::Seated;
    const bool bCanFollow = bAutonomous && !bResting && !bUserInteracting && HandReactionAge > 0.32f;
    const FVector ToViewer = Viewer - GetComponentLocation();
    const FPillowStarsBedOccluder& Mattress = ActivityMattress.IsValid() ? ActivityMattress : BedOccluder;
    const FPillowStarsBedOccluder& Blocker = BedOccluder.IsValid() ? BedOccluder : Mattress;
    const FVector MattressAhead = Mattress.Outward.GetSafeNormal2D();
    const FVector FromMattress = GetComponentLocation() - Mattress.Center;
    const bool bCanTuckFeet = Mattress.IsValid()
        && FMath::Min(Mattress.HalfExtents.X, Mattress.HalfExtents.Y) >= 48.0 * Unit
        && FMath::Abs(FromMattress | MattressAhead) <= Mattress.HalfExtents.X + Unit
        && FMath::Abs(FromMattress | FVector::UpVector.Cross(MattressAhead)) <= Mattress.HalfExtents.Y + Unit
        && FMath::Abs(Mattress.Center.Z + Mattress.HalfExtents.Z - GetComponentLocation().Z) < 16.0 * Unit;

    if (!Facing.bStepping)
    {
        if (bReturningToBed && FMath::IsNearlyZero(Facing.Yaw, 0.01))
        {
            ResetSeatedFacing();
            StartPoseTransition();
            return;
        }
        if (!bReturningToBed && (!bCanFollow || ToViewer.SizeSquared2D() < FMath::Square(35.0 * Unit)))
        {
            Facing.bPending = false;
            Facing.Debounce = 0.0;
            Pose.LookPastSeat = FMath::FInterpConstantTo(Pose.LookPastSeat, 0.0, Step, 36.0);
            return;
        }
        if (!Facing.bHasFeet)
        {
            Facing.Anchor = GetComponentTransform();
        }
        const double ViewerYaw = FMath::FindDeltaAngleDegrees(Facing.Anchor.Rotator().Yaw, ToViewer.Rotation().Yaw);
        const double Offset = bReturningToBed ? 0.0 : (bCanTuckFeet ? ViewerYaw : FMath::Clamp(ViewerYaw, -38.0, 38.0));
        const double TurnDelta = FMath::FindDeltaAngleDegrees(Facing.Yaw, Offset);
        const double Residual = bCanTuckFeet || bReturningToBed ? 0.0
            : FMath::Clamp(FMath::FindDeltaAngleDegrees(Offset, ViewerYaw), -21.0, 21.0);
        Pose.LookPastSeat = FMath::FInterpConstantTo(Pose.LookPastSeat, Residual, Step, 36.0);
        if (!bReturningToBed && FMath::Abs(TurnDelta) < (Facing.bPending ? 8.0 : StartTurnAngle))
        {
            Facing.bPending = false;
            Facing.Debounce = 0.0;
            return;
        }
        Facing.bPending = true;
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Facing.Candidate, Offset)) > 13.0)
        {
            Facing.Candidate = Offset;
            Facing.Debounce = 0.0;
        }
        Facing.Debounce += Step;
        if (Facing.Debounce < StableHeadingSeconds || MotionRig->ActivityPose.Dangle > 0.10)
        {
            return;
        }
        if (!Facing.bHasFeet)
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                FSeatedFacingState::FFoot& Foot = Facing.Feet[Side];
                if (!MotionRig->CaptureSeatedFoot(Side, Foot.From, Foot.Sole))
                {
                    return;
                }
                Foot.Neutral = Foot.From.GetRelativeTransform(Facing.Anchor);
                Foot.To = Foot.From;
            }
            Facing.bHasFeet = true;
        }

        Facing.FromYaw = Facing.Yaw;
        Facing.ToYaw = Facing.Yaw + FMath::Clamp(TurnDelta, -MaximumStepAngle, MaximumStepAngle);
        Facing.Time = 0.0;
        Facing.Lead = TurnDelta > 0.0 ? 1 : 0;
        const FTransform Heading(Facing.Anchor.GetRotation() * YawRotation(Facing.ToYaw), Facing.Anchor.GetLocation(),
            Facing.Anchor.GetScale3D());
        bool bOnCushion[2]{};
        TArray<FVector, TInlineAllocator<4>> CushionSoles;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            FSeatedFacingState::FFoot& Foot = Facing.Feet[Side];
            Foot.From = Foot.To;
            Foot.To = Foot.Neutral * Heading;
            if (bCanTuckFeet && !FMath::IsNearlyZero(FRotator::NormalizeAxis(Facing.ToYaw), 0.01)
                && ShoeOverBed(Blocker, Foot.To, Foot.Sole, 3.5 * Unit))
            {
                bOnCushion[Side] = true;
                CushionSoles.Add(Foot.To.TransformPosition(Foot.Sole[0]));
                CushionSoles.Add(Foot.To.TransformPosition(Foot.Sole[1]));
            }
        }
        const FVector Inset = CushionSoles.IsEmpty() ? FVector::ZeroVector : CushionInset(Mattress, CushionSoles, Unit);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            FSeatedFacingState::FFoot& Foot = Facing.Feet[Side];
            if (bOnCushion[Side])
            {
                FVector Target = Foot.To.GetLocation() + Inset;
                Target.Z = CushionHeight(Mattress, Foot.To, Foot.Sole, 0.75 * Unit);
                Foot.To.SetLocation(Target);
            }
            Foot.TravelHeight = FMath::Max(Foot.From.GetLocation().Z, Foot.To.GetLocation().Z) + 3.0 * Unit;
            for (double Sample : {0.0, 0.25, 0.50, 0.75, 1.0})
            {
                FTransform SampleFoot;
                SampleFoot.Blend(Foot.From, Foot.To, Sample);
                if (bCanTuckFeet && ShoeOverBed(Blocker, SampleFoot, Foot.Sole, 3.5 * Unit))
                {
                    const double Cushion = CushionHeight(Blocker, SampleFoot, Foot.Sole, 4.0 * Unit);
                    Foot.TravelHeight = FMath::Max(Foot.TravelHeight, Cushion);
                }
            }
            const bool bChangingLevel = Foot.TravelHeight - FMath::Min(Foot.From.GetLocation().Z, Foot.To.GetLocation().Z)
                > 12.0 * Unit;
            const double TravelCm = FVector::Dist2D(Foot.From.GetLocation(), Foot.To.GetLocation()) / Unit;
            Foot.Duration = bChangingLevel ? FMath::Clamp(0.51 + 0.004 * TravelCm, 0.60, 0.76)
                : FMath::Clamp(0.22 + 0.005 * TravelCm, 0.25, 0.42);
        }
        Facing.bStepping = true;
    }

    Facing.Time += Step;
    const double FirstTime = Facing.Feet[Facing.Lead].Duration;
    const double TotalTime = FirstTime + Facing.Feet[1 - Facing.Lead].Duration;
    const double Portion = FMath::Min(1.0, Facing.Time / TotalTime);
    const double Turn = FMath::SmoothStep(0.15, 0.88, Portion);
    Facing.Yaw = FMath::Lerp(Facing.FromYaw, Facing.ToYaw, Turn);
    SetWorldRotation(Facing.Anchor.GetRotation() * YawRotation(Facing.Yaw));

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FSeatedFacingState::FFoot& Foot = Facing.Feet[Side];
        const double Start = Side == Facing.Lead ? 0.0 : FirstTime;
        const double Phase = FMath::Clamp((Facing.Time - Start) / Foot.Duration, 0.0, 1.0);
        const double Swing = FMath::SmoothStep(0.30, 0.75, Phase);
        Pose.Feet[Side].Blend(Foot.From, Foot.To, Swing);
        FVector Position = Pose.Feet[Side].GetLocation();
        Position.Z = Phase <= 0.52
            ? FMath::Lerp(Foot.From.GetLocation().Z, Foot.TravelHeight, FMath::SmoothStep(0.0, 0.30, Phase))
            : FMath::Lerp(Foot.TravelHeight, Foot.To.GetLocation().Z, FMath::SmoothStep(0.75, 1.0, Phase));
        Pose.Feet[Side].SetLocation(Position);
    }
    const bool bLeadMoving = Facing.Time < FirstTime;
    const int32 Moving = bLeadMoving ? Facing.Lead : 1 - Facing.Lead;
    const double Phase = (Facing.Time - (bLeadMoving ? 0.0 : FirstTime)) / Facing.Feet[Moving].Duration;
    const double Load = FMath::Sin(PI * FMath::Clamp(Phase, 0.0, 1.0));
    Pose.WeightShift = Load * (Moving == 0 ? 1.6 : -1.6);
    Pose.Lean = Load * 6.0;
    Facing.bStepping = Portion < 1.0;
    Pose.bConstrainFeet = Facing.bStepping;
    if (!Facing.bStepping)
    {
        Facing.Yaw = FRotator::NormalizeAxis(Facing.Yaw);
        for (const FSeatedFacingState::FFoot& Foot : Facing.Feet)
        {
            Pose.bConstrainFeet |= FMath::Abs(Foot.To.GetLocation().Z - Foot.Neutral.GetLocation().Z
                - Facing.Anchor.GetLocation().Z) > 1.0;
        }
    }
    else if (bReturningToBed)
    {
        Facing.Debounce = StableHeadingSeconds;
    }
}

#include "PillowStarsCompanion.h"

void UPillowStarsCompanionRig::UpdateCloseContact(const TArray<FTransform>& Pose, const FVector& Skull)
{
    const FTransform& World = GetComponentTransform();
    const FVector Eye = BodyProbes[0].Center;
    const bool bSeated = !bBodyLying && !bProtectSupport && !Entrance;
    const double Step = FMath::Clamp<double>(BodyStepSeconds, 0.0, 0.06);
    // Measure over the thighs, not around the component origin. Keep the boundary stable as the legs settle.
    bool bOverLap = false;
    for (const FLimb& Leg : Legs)
    {
        if (!bSeated || !Leg.IsValid()) { continue; }
        const FVector Hip = World.TransformPosition(Pose[Leg.Upper].GetLocation());
        const FVector Knee = World.TransformPosition(Pose[Leg.Lower].GetLocation());
        const FVector Thigh = Knee - Hip;
        if (Thigh.SizeSquared2D() < 100.0) { continue; }
        const double Along = FVector::DotProduct(Eye - Hip, FVector(Thigh.X, Thigh.Y, 0.0)) / Thigh.SizeSquared2D();
        const FVector Offset = Eye - (Hip + Thigh * Along);
        const double Margin = LapTime > 0.0 ? 3.5 : 0.0;
        bOverLap |= Along > 0.18 - Margin * 0.02 && Along < 1.02 + Margin * 0.02
            && Offset.SizeSquared2D() < FMath::Square(16.0 + Margin)
            && Offset.Z > 7.0 - Margin && Offset.Z < 26.0 + Margin;
    }
    const FVector LocalEye = World.InverseTransformPosition(Eye);
    // Rest farther out when the viewer is near the outside edge of one thigh. Freeze this offset
    // on departure so that lifting the head cannot drag the wrist along with it.
    if (bOverLap)
    {
        const double Target = FMath::Clamp(LocalEye.Y - FMath::Clamp(LocalEye.Y, -10.0, 10.0), -15.0, 15.0);
        LapOffset = LapTime > 0.0 ? FMath::Lerp(LapOffset, Target, 1.0 - FMath::Exp(-7.0 * Step)) : Target;
    }
    // Allow a short crossing without starting a new social action. Ease the wrists off the lap and back.
    LapTime = FMath::Clamp(LapTime + Step * (bOverLap ? 2.1 : -1.6), 0.0, 1.0);
    const FVector Offset = Eye - Skull;
    const FVector HeadUp = (Pose[HeadIndex].GetLocation() - Pose[NeckIndex].GetLocation()).GetSafeNormal();
    const FVector Local = World.InverseTransformVectorNoScale(Offset);
    const bool bCheek = !bOverLap && !bProtectSupport && !Entrance
        && Offset.SquaredLength() < FMath::Square(CheekTime > 0.0 ? 27.0 : 25.0)
        && FMath::Abs(Local | HeadUp) < 13.5 && Local.X > -4.0;
    CheekTime = FMath::Clamp(CheekTime + Step * (bCheek ? 2.5 : -1.9), 0.0, 1.0);
    AdvanceContactReply(Step, bOverLap, bCheek, LocalEye, Local);
}

void UPillowStarsCompanionRig::MakeRoomOnLap(TArray<FTransform>& Pose) const
{
    const double Weight = GetLapSupport();
    if (Weight <= 0.0 || Entrance || bBodyLying || bProtectSupport) { return; }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Arm = Arms[Side];
        const FLimb& Leg = Legs[Side];
        if (!Arm.IsValid() || !Leg.IsValid()) { continue; }
        const FVector Hip = Pose[Leg.Upper].GetLocation();
        const FVector Thigh = Pose[Leg.Lower].GetLocation() - Hip;
        const FVector Shoulder = Pose[Arm.Upper].GetLocation();
        const FVector Elbow = Pose[Arm.Lower].GetLocation();
        const FTransform Wrist = Pose[Arm.End];
        const double SideSign = Shoulder.Y < 0.0 ? -1.0 : 1.0;
        const double Clearance = FMath::Max(0.0, SideSign * LapOffset);
        const FVector Outside = Hip + Thigh * 0.30 + FVector(0.0, SideSign * (18.0 + Clearance), 8.0 + 0.48 * Clearance);
        // A shallow arc clears the knees. Preserve the resting wrist and finger orientation.
        const FVector Target = FMath::Lerp(Wrist.GetLocation(), Outside, Weight)
            + FVector::UpVector * (18.0 * Weight * (1.0 - Weight));
        SolveLimb(Pose, Arm, Target, Elbow - Shoulder + FVector(0.0, SideSign * Weight * (6.0 + 0.95 * Clearance), 0.0));
        RotateJoint(Pose, Arm.End, Wrist.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
    }
}

void UPillowStarsCompanionRig::AdvanceContactReply(double Step, bool bOnLap, bool bAtCheek,
    const FVector& LocalEye, const FVector& ToViewer)
{
    if (Step <= 0.0) { return; }
    // Stay still through a glance, a foreground pass, or a deep tracking overlap.
    const bool bFace = bAtCheek && ToViewer.Size() >= 14.5 && ToViewer.X >= 0.0;
    const EReply Requested = !bAllowContactReply ? EReply::None
        : bOnLap ? EReply::Caress : bFace ? EReply::Nuzzle : EReply::None;
    const bool bStroking = Reply.Kind == EReply::Caress;
    const auto BeginWait = [&]()
    {
        Reply = {};
        Reply.Kind = Requested;
        Reply.Anchor = LocalEye;
        Reply.Wait = Requested == EReply::Caress ? 0.68 : 0.46;
    };

    // During withdrawal the hand leaves the last contact point. Never follow a rising headset.
    const bool bMoved = FVector::DistSquared(LocalEye, Reply.Anchor) > FMath::Square(bStroking ? 7.5 : 8.0);
    if (Requested != Reply.Kind || bMoved || Reply.bReleasing)
    {
        if (Reply.Blend > 0.0)
        {
            Reply.bReleasing = true;
            Reply.Blend = FMath::Max(0.0, Reply.Blend - Step / (bStroking ? 0.56 : 0.38));
        }
        else if (Requested != EReply::None || Reply.Kind != EReply::None)
        {
            BeginWait();
        }
        return;
    }
    if (Reply.Kind == EReply::None) { return; }
    if (Reply.Wait > 0.0)
    {
        if (FVector::DistSquared(LocalEye, Reply.Anchor) > FMath::Square(bStroking ? 3.4 : 4.2))
        {
            Reply.Anchor = LocalEye;
            Reply.Wait = FMath::Max(Reply.Wait, bStroking ? 0.55 : 0.35);
        }
        Reply.Wait -= Step;
        if (Reply.Wait > 0.0) { return; }
        // Lock one side for the whole motion even when the player rests between the knees.
        Reply.Side = (bStroking ? LocalEye.Y : ToViewer.Y) > 0.0 ? 1 : 0;
        Reply.Anchor = Reply.Eye = LocalEye;
        Reply.Crown = LocalViewerUp;
    }

    Reply.Age += Step;
    const double Rise = bStroking ? 0.90 : 0.61;
    const double End = bStroking ? (Reply.bShort ? 2.38 : 3.56) : (Reply.bShort ? 1.18 : 1.65);
    const double Fall = bStroking ? 0.90 : 0.63;
    Reply.Blend = FMath::Min(FMath::Clamp(Reply.Age / Rise, 0.0, 1.0),
        FMath::Clamp((End + Fall - Reply.Age) / Fall, 0.0, 1.0));
    if (Reply.Age < End)
    {
        const double Follow = 1.0 - FMath::Exp(-Step * 9.0);
        Reply.Eye = FMath::Lerp(Reply.Eye, LocalEye, Follow);
        Reply.Crown = FMath::Lerp(Reply.Crown, LocalViewerUp, Follow).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    }
    if (Reply.Age >= End + Fall)
    {
        // Let the player rest. Follow a double stroke with a shorter single stroke and a longer pause.
        Reply.Wait = bStroking ? (Reply.bShort ? 7.1 : 4.9) : (Reply.bShort ? 8.2 : 5.6);
        Reply.bShort = !Reply.bShort;
        Reply.Age = 0.0;
        Reply.Anchor = LocalEye;
    }
}

void UPillowStarsCompanionRig::ApplyNuzzle(TArray<FTransform>& Pose) const
{
    const double Weight = GetNuzzleWeight();
    if (Weight <= 0.0 || bBodyLying || Entrance || bProtectSupport) { return; }
    const FVector Neck = Pose[NeckIndex].GetLocation();
    const FVector Head = Pose[HeadIndex].GetLocation();
    const FVector Up = (Head - Neck).GetSafeNormal();
    const FVector Skull = Head + Up * 10.0;
    const FVector ToEye = Reply.Eye - Skull;
    const FVector Toward = FVector::VectorPlaneProject(ToEye, Up).GetSafeNormal();
    const FVector Across = Up.Cross(Toward);
    if (Across.IsNearlyZero()) { return; }

    // The neck leans into the touch, then rolls along the cheek. Ease off the normal load
    // before the tangential stroke is over, keeping the existing passive clearance.
    const double Sign = Reply.Side == 0 ? -1.0 : 1.0;
    const double Time = Reply.Age / (Reply.bShort ? 0.76 : 1.0);
    const double Rub = FMath::SmoothStep(0.41, 0.99, Time) - FMath::SmoothStep(0.99, 1.68, Time);
    const double Room = FMath::SmoothStep(19.5, 22.6, ToEye.Length());
    const double Lean = (Reply.bShort ? 4.7 : 6.4) * Room * (1.0 - 0.30 * Rub);
    const double Roll = Sign * (1.3 - 5.2 * Rub);
    const FVector Swing = (Across * Lean + Toward * Roll) * FMath::DegreesToRadians(Weight);
    RotateJoint(Pose, NeckIndex, FQuat::MakeFromRotationVector(Swing));
    RotateJoint(Pose, HeadIndex, FQuat(Up, FMath::DegreesToRadians(-Sign * Weight * (1.4 + 3.2 * Rub))));
}

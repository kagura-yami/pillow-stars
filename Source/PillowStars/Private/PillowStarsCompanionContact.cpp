#include "PillowStarsCompanion.h"

// Motion and cloth sounds share a clock. When the viewer moves away, use a
// shorter release from the current blend instead of completing the motion.
UPillowStarsCompanionRig::FContactReply::FTiming UPillowStarsCompanionRig::FContactReply::Timing() const
{
    switch (Kind)
    {
    case EReply::Hug:      return {0.80, 1.45, bShort ? 3.10 : 4.80, 1.35, 0.72};
    case EReply::Belly:    return {0.80, 1.10, bShort ? 3.10 : 4.80, 1.35, 0.72};
    case EReply::Caress:   return {0.68, 0.90, bShort ? 2.38 : 3.56, 0.90, 0.56};
    case EReply::Shoulder: return {0.84, 1.30, bShort ? 3.80 : 5.00, 1.35, 0.38};
    default:               return {0.46, 0.61, bShort ? 1.18 : 1.65, 0.63, 0.38};
    }
}

FPillowCareSound UPillowStarsCompanion::SampleCareSound(const FVector& Viewer, const FVector& Right) const
{
    if (!MotionRig || !bPlaced || !bViewerTracked || !bViewRenderable || bEntering || bStanding || bResting
        || bShowPreview || bConversing || IsTransitioningPose() || ActiveGesture || CurrentPose != EPillowCompanionPose::Seated
        || Routine != EPillowCompanionRoutine::Normal || SessionVisibility < 0.93f) { return {}; }
    return MotionRig->SampleCareSound(Viewer, Right, Breath.Exhale);
}

FPillowCareSound UPillowStarsCompanionRig::SampleCareSound(const FVector& Viewer, const FVector& Right, float Exhale) const
{
    if (!bAllowContactReply || Reply.ListeningTime <= 0.0 || Reply.bReleasing || Reply.Kind == EReply::None
        || Viewer.ContainsNaN() || Right.ContainsNaN()) { return {}; }
    // The final bone pose trails tracking by one frame. Reject the old sound at
    // once after a tracking jump instead of projecting it across the new room.
    const FTransform& World = GetComponentTransform();
    if (FVector::DistSquared(Viewer, World.TransformPosition(Reply.Anchor)) > FMath::Square(10.0)) { return {}; }
    FVector Source;
    if (!GetActivityHead(Source)) { return {}; }
    FPillowCareSound Cue;
    const double T = Reply.Age;
    const double Weight = Reply.Weight();
    const auto Pass = [T](double Start, double End)
    {
        // Derivative of the smoothstep used by the wrist, silent on the way back.
        const double U = FMath::Clamp((T - Start) / (End - Start), 0.0, 1.0);
        return 4.0 * U * (1.0 - U);
    };
    // Ease in even if the user arrives in the middle of a full exhale.
    Cue.Breath = Exhale * static_cast<float>(FMath::SmoothStep(0.08, 0.48, Reply.ListeningTime));
    if (Reply.Kind == EReply::Caress)
    {
        Cue.Breath *= 0.16f;
        const FLimb& Hand = Arms[Reply.Side];
        const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
        if (Weight > 0.0 && Hand.IsValid() && Pose.IsValidIndex(Hand.Extension))
        {
            const FVector Palm = World.TransformPosition(FMath::Lerp(Pose[Hand.End].GetLocation(),
                Pose[Hand.Extension].GetLocation(), 0.65));
            const double Contact = 1.0 - FMath::SmoothStep(15.0, 21.0, FVector::Dist(Palm, Viewer));
            const double Sweep = Pass(0.87, 1.98) + (Reply.bShort ? 0.0 : 0.82 * Pass(2.50, 3.50));
            Cue.Hair = static_cast<float>(Weight * Contact * Sweep);
            Source = FMath::Lerp(Source, Palm, Weight);
        }
    }
    else if (Reply.IsTorso())
    {
        const bool bHug = Reply.Kind == EReply::Hug;
        const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
        if (!Pose.IsValidIndex(HipsIndex) || !Pose.IsValidIndex(NeckIndex)) { return {}; }
        // Centre the sound at the clothes, not the face. The heart stays audible
        // between arm movements, but a zone change or lost tracking stops it.
        const FVector Origin = FMath::Lerp(Pose[HipsIndex].GetLocation(), Pose[NeckIndex].GetLocation(),
            bHug ? 0.70 : 0.34);
        Source = World.TransformPosition(Origin + FVector(7.0, bHug ? -3.0 : 0.0, 0.0));
        const float Ease = static_cast<float>(FMath::SmoothStep(0.0, 0.88, Reply.ListeningTime));
        const double In = Reply.Timing().Rise;
        const double Rustle = bHug ? 0.24 * Pass(0.40, In) : 0.28 * Pass(1.50, 1.98);
        Cue.Cloth = static_cast<float>(0.51 * Pass(0.0, In) + Rustle + 0.10 * Ease * Exhale);
        Cue.Breath *= bHug ? 0.43f : 0.31f;
        Cue.Heart = bHug ? Ease : 0.0f;
    }
    else if (Reply.Kind == EReply::Shoulder)
    {
        const FLimb& Arm = Arms[Reply.Side];
        if (Arm.IsValid())
        {
            const FVector Shoulder = World.TransformPosition(GetComponentSpaceTransforms()[Arm.Upper].GetLocation());
            Source = FMath::Lerp(Source, Shoulder, 0.55);
        }
        const auto Timing = Reply.Timing();
        Cue.Cloth = static_cast<float>(0.84 * Pass(0.0, Timing.Rise)
            + 0.57 * Pass(Timing.HoldUntil, Timing.HoldUntil + Timing.Fall) + 0.09 * Exhale * Weight);
        Cue.Breath *= 0.65f;
    }
    else if (Reply.Kind == EReply::Nuzzle)
    {
        const double Scale = Reply.bShort ? 0.76 : 1.0;
        Cue.Cloth = static_cast<float>(Weight * (0.60 * Pass(0.41 * Scale, 0.99 * Scale)
            + 0.46 * Pass(0.99 * Scale, 1.68 * Scale)));
    }
    else { Cue.Breath *= 0.80f; }
    // World-space source and the actual ear axis, including the roll of a reclined listener.
    Cue.Pan = static_cast<float>(FMath::Clamp(((Source - Viewer) | Right) / 17.0, -0.88, 0.88));
    return Cue;
}

UPillowStarsCompanionRig::EReply UPillowStarsCompanionRig::TorsoContact(const TArray<FTransform>& Pose,
    const FVector& Eye, bool bOverLap, double ThighGap) const
{
    if (!Pose.IsValidIndex(HipsIndex)) { return EReply::None; }
    const FVector Hip = Pose[HipsIndex].GetLocation();
    const FVector Spine = Pose[NeckIndex].GetLocation() - Hip;
    if (Spine.Z < 20.0) { return EReply::None; }

    // Use the spine at eye height. Projecting the forward gap onto a leaning
    // spine instead would move the boundary whenever she took a breath.
    const double Height = (Eye.Z - Hip.Z) / Spine.Z;
    const FVector Gap = Eye - (Hip + Height * Spine);
    const bool bHeld = Reply.IsTorso() && !Reply.bReleasing;
    const double Margin = bHeld ? 2.5 : 0.0;
    if (Gap.X < 15.5 - Margin || Gap.X > 30.0 + Margin || FMath::Abs(Gap.Y) > 14.0 + Margin
        || Height < (bHeld ? 0.275 : 0.30) || Height > (bHeld ? 0.93 : 0.88))
    {
        return EReply::None;
    }
    // A resting head is about 16 cm above the thigh. Keep this band even
    // between the knees. The shortest separation in the seated rigs is ~3 cm.
    if (bOverLap && ThighGap < (bHeld ? 17.0 : (Reply.Kind == EReply::Caress ? 18.4 : 17.8)))
    {
        return EReply::None;
    }
    const double Divide = !bHeld ? 0.52 : (Reply.Kind == EReply::Hug ? 0.46 : 0.58);
    return Height >= Divide ? EReply::Hug : EReply::Belly;
}

void UPillowStarsCompanionRig::UpdateCloseContact(const TArray<FTransform>& Pose, const FVector& Skull)
{
    const FTransform& World = GetComponentTransform();
    const FVector Eye = BodyProbes[0].Center;
    const bool bSeated = !bBodyLying && !bProtectSupport && !Entrance;
    const double Step = FMath::Clamp<double>(BodyStepSeconds, 0.0, 0.06);
    // Measure over the thighs, not around the component origin. Keep the boundary stable as the legs settle.
    bool bOverLap = false;
    double ThighGap = TNumericLimits<double>::Max();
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
        if (Along > 0.18 - Margin * 0.02 && Along < 1.02 + Margin * 0.02
            && Offset.SizeSquared2D() < FMath::Square(16.0 + Margin)
            && Offset.Z > 7.0 - Margin && Offset.Z < 26.0 + Margin)
        {
            bOverLap = true;
            ThighGap = FMath::Min(ThighGap, Offset.Z);
        }
    }
    const FVector LocalEye = World.InverseTransformPosition(Eye);
    const EReply Torso = bSeated ? TorsoContact(Pose, LocalEye, bOverLap, ThighGap) : EReply::None;
    bOverLap &= Torso == EReply::None;
    // Rest farther out when the viewer is near the outside edge of one thigh. Freeze this offset
    // on departure so that lifting the head cannot drag the wrist along with it.
    if (bOverLap)
    {
        const double Target = FMath::Clamp(LocalEye.Y - FMath::Clamp(LocalEye.Y, -10.0, 10.0), -15.0, 15.0);
        LapOffset = LapTime > 0.0 ? FMath::Lerp(LapOffset, Target, 1.0 - FMath::Exp(-7.0 * Step)) : Target;
    }
    // Allow a short crossing without starting a new social action. Ease the wrists off the lap and back.
    LapTime = FMath::Clamp(LapTime + Step * (bOverLap ? 2.1 : -1.6), 0.0, 1.0);
    // The invitation opens her hands in advance. It never simulates contact or drives the viewer.
    LapOffer = !bSeated || LapTime >= 0.70 ? 0.0 : FMath::Max(0.0, LapOffer - Step);
    LapReady = FMath::Clamp(LapReady + Step * (LapOffer > 0.0 && bAllowContactReply ? 0.94 : -1.15), 0.0, 1.0);
    const FVector Offset = Eye - Skull;
    const FVector HeadUp = (Pose[HeadIndex].GetLocation() - Pose[NeckIndex].GetLocation()).GetSafeNormal();
    const FVector Local = World.InverseTransformVectorNoScale(Offset);
    // Project into the animated shoulder frame on both sides. Avoid the neck, the
    // space behind the back and deep intersections. The exit band absorbs HMD jitter.
    bool bShoulder = false;
    const double Margin = ShoulderTime > 0.0 ? 3.0 : 0.0;
    if (bSeated && !bOverLap && FMath::Abs(Local.Y) > 15.0 - Margin && Local.Z < -4.5 + Margin
        && Offset.SquaredLength() >= FMath::Square(17.0))
    {
        for (const FLimb& Arm : Arms)
        {
            if (!Arm.IsValid()) { continue; }
            const FVector FromShoulder = World.InverseTransformVectorNoScale(
                Eye - World.TransformPosition(Pose[Arm.Upper].GetLocation()));
            bShoulder |= FromShoulder.X > -8.0 - Margin && FromShoulder.Z > 8.0 - Margin
                && FromShoulder.SquaredLength() < FMath::Square(23.0 + Margin);
        }
    }
    ShoulderTime = FMath::Clamp(ShoulderTime + Step * (bShoulder ? 3.0 : -2.0), 0.0, 1.0);
    const bool bCheek = !bOverLap && !bShoulder && !bProtectSupport && !Entrance
        && Offset.SquaredLength() < FMath::Square(CheekTime > 0.0 ? 27.0 : 25.0)
        && (Local | HeadUp) > -13.5 && (Local | HeadUp) < 18.0 && Local.X > -4.0;
    CheekTime = FMath::Clamp(CheekTime + Step * (bCheek ? 2.5 : -1.9), 0.0, 1.0);
    EReply Requested = Torso;
    if (bOverLap) { Requested = EReply::Caress; }
    else if (bShoulder) { Requested = EReply::Shoulder; }
    else if (bCheek && Offset.SquaredLength() >= FMath::Square(14.5) && Local.X >= 0.0)
    {
        const bool bHigh = (Local | HeadUp) > (Reply.Kind == EReply::Forehead ? 5.5 : 9.0);
        Requested = bHigh && FMath::Abs(Local.Y) < 12.0 && Local.X > 8.0 ? EReply::Forehead : EReply::Nuzzle;
    }
    AdvanceContactReply(Step, bAllowContactReply ? Requested : EReply::None, LocalEye, Local);
}

void UPillowStarsCompanionRig::MakeRoomOnLap(TArray<FTransform>& Pose) const
{
    const double Weight = FMath::Max(GetLapSupport(), 0.80 * FMath::SmoothStep(0.0, 1.0, LapReady));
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
        // Relax the elbow behind the wrist instead of lifting both upper arms out to the sides.
        const FVector RestPole(-18.0, SideSign * (7.0 + 0.55 * Clearance), -10.0);
        SolveLimb(Pose, Arm, Target, FMath::Lerp(Elbow - Shoulder, RestPole, Weight));
        RotateJoint(Pose, Arm.End, Wrist.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
    }
}

void UPillowStarsCompanionRig::AdvanceContactReply(double Step, EReply Requested,
    const FVector& LocalEye, const FVector& ToViewer)
{
    if (Step <= 0.0) { return; }
    const bool bStroking = Reply.Kind == EReply::Caress;
    const auto BeginWait = [&]()
    {
        Reply = {};
        Reply.Kind = Requested;
        Reply.Anchor = LocalEye;
        Reply.Wait = Reply.Timing().Dwell;
    };

    // During withdrawal the hand leaves the last contact point. Never follow a rising headset.
    const bool bMoved = FVector::DistSquared(LocalEye, Reply.Anchor) > FMath::Square(bStroking ? 7.5 : 8.0);
    if (Requested != Reply.Kind || bMoved || Reply.bReleasing)
    {
        if (Reply.Blend > 0.0)
        {
            Reply.bReleasing = true;
            Reply.Blend = FMath::Max(0.0, Reply.Blend - Step / Reply.Timing().Release);
        }
        else if (Requested != EReply::None || Reply.Kind != EReply::None)
        {
            BeginWait();
        }
        return;
    }
    if (Reply.Kind == EReply::None) { return; }
    if (Reply.ListeningTime > 0.0) { Reply.ListeningTime = FMath::Min(1.0, Reply.ListeningTime + Step); }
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
        Reply.Side = (bStroking || Reply.IsTorso() ? LocalEye.Y : ToViewer.Y) > 0.0 ? 1 : 0;
        if (Reply.IsTorso()) { LapOffer = 0.0; }
        Reply.Anchor = Reply.Eye = LocalEye;
        Reply.Crown = LocalViewerUp;
        if (Reply.ListeningTime == 0.0) { Reply.ListeningTime = Step; }
    }

    Reply.Age += Step;
    const auto Timing = Reply.Timing();
    const double Finish = Timing.HoldUntil + Timing.Fall;
    Reply.Blend = FMath::Min(FMath::Clamp(Reply.Age / Timing.Rise, 0.0, 1.0),
        FMath::Clamp((Finish - Reply.Age) / Timing.Fall, 0.0, 1.0));
    if (Reply.Age < Timing.HoldUntil)
    {
        const double Follow = 1.0 - FMath::Exp(-Step * 9.0);
        Reply.Eye = FMath::Lerp(Reply.Eye, LocalEye, Follow);
        Reply.Crown = FMath::Lerp(Reply.Crown, LocalViewerUp, Follow).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    }
    if (Reply.Age >= Finish)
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
    const double Weight = Reply.Weight();
    if (Weight <= 0.0 || bBodyLying || Entrance || bProtectSupport || Reply.Kind == EReply::Caress) { return; }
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
    if (Reply.Kind == EReply::Shoulder)
    {
        // Let the neck settle toward the occupied shoulder. Leave clearance
        // for the headset when the two heads are already touching.
        const double Room = FMath::SmoothStep(20.0, 26.0, ToEye.Length());
        RotateJoint(Pose, NeckIndex, FQuat(Across, FMath::DegreesToRadians(Weight * Room * 5.0)));
        RotateJoint(Pose, HeadIndex, FRotator(-3.0 * Weight, Sign * Weight * 4.0, Sign * Weight * 6.5).Quaternion());
        return;
    }
    if (Reply.Kind == EReply::Forehead)
    {
        const double Nod = FMath::SmoothStep(0.08, 0.76, Time) - FMath::SmoothStep(0.85, 1.85, Time);
        RotateJoint(Pose, NeckIndex, FRotator(-Weight * 2.2, 0.0, 0.0).Quaternion());
        RotateJoint(Pose, HeadIndex, FRotator(-Weight * (1.8 + 4.2 * Nod), 0.0, 0.0).Quaternion());
        return;
    }
    const double Rub = FMath::SmoothStep(0.41, 0.99, Time) - FMath::SmoothStep(0.99, 1.68, Time);
    const double Room = FMath::SmoothStep(19.5, 22.6, ToEye.Length());
    const double Lean = (Reply.bShort ? 4.7 : 6.4) * Room * (1.0 - 0.30 * Rub);
    const double Roll = Sign * (1.3 - 5.2 * Rub);
    const FVector Swing = (Across * Lean + Toward * Roll) * FMath::DegreesToRadians(Weight);
    RotateJoint(Pose, NeckIndex, FQuat::MakeFromRotationVector(Swing));
    RotateJoint(Pose, HeadIndex, FQuat(Up, FMath::DegreesToRadians(-Sign * Weight * (1.4 + 3.2 * Rub))));
}

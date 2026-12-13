#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsMotionLibrary.h"

namespace
{
struct FReplyPose
{
    FRotator Ribs = FRotator::ZeroRotator;
    FRotator Head = FRotator::ZeroRotator;
    double LookDown = 0.0;
};

FReplyPose ReplyAt(EPillowCompanionLine Line, double Time, double Side)
{
    const auto Beat = [Time](double Start, double Peak, double Hold, double End)
    {
        return FMath::SmoothStep(Start, Peak, Time) * (1.0 - FMath::SmoothStep(Hold, End, Time));
    };
    // The jaw follows syllables. The head marks a thought once, then settles.
    FReplyPose Pose;
    using ELine = EPillowCompanionLine;
    switch (Line)
    {
    case ELine::Listening:
        Pose.Ribs = FRotator(-4.2, 1.8 * Side, 1.6 * Side) * Beat(0.08, 0.61, 0.96, 2.33);
        Pose.Head = FRotator(2.7, -1.1 * Side, 6.7 * Side) * Beat(0.01, 0.44, 0.78, 1.85);
        break;
    case ELine::Greet:
        Pose.Ribs = FRotator(-3.8, -3.7, -2.4) * Beat(0.0, 0.52, 1.20, 2.14);
        Pose.Head.Pitch = 3.5 * Beat(0.0, 0.19, 0.26, 0.46) - 6.5 * Beat(0.40, 0.72, 0.75, 1.16);
        Pose.Head.Roll = 4.3 * Beat(0.28, 0.89, 1.31, 2.16);
        break;
    case ELine::Sit:
        Pose.Ribs.Pitch = -3.6 * Beat(0.08, 0.54, 0.75, 1.64);
        Pose.Head.Pitch = -9.0 * Beat(0.06, 0.33, 0.39, 0.78) + 2.5 * Beat(0.68, 0.91, 1.07, 1.60);
        Pose.Head.Roll = -3.3 * Side * Beat(0.71, 1.24, 1.55, 2.21);
        break;
    case ELine::Unavailable:
        Pose.Ribs = FRotator(1.2, -2.8 * Side, -2.9 * Side) * Beat(0.12, 0.72, 1.05, 2.18);
        Pose.Head.Yaw = Side * (6.2 * Beat(0.09, 0.39, 0.44, 0.84) - 5.5 * Beat(0.68, 0.99, 1.04, 1.55));
        Pose.Head.Pitch = -4.6 * Beat(0.24, 0.85, 1.31, 2.09);
        Pose.LookDown = Beat(0.06, 0.28, 0.86, 1.43);
        break;
    case ELine::Invitation:
        // The pat already carries the upper body. Look at the space being offered.
        Pose.LookDown = Beat(0.16, 0.35, 0.99, 1.44);
        Pose.Head = FRotator(-9.0, 11.0 * Side, 0.0) * Beat(0.28, 0.66, 1.12, 1.76);
        break;
    case ELine::WindDown:
        Pose.Ribs = FRotator(-3.2, 2.0 * Side, 2.7 * Side) * Beat(0.10, 0.93, 1.58, 3.25);
        Pose.Head = FRotator(-5.7, 0.0, 5.0 * Side) * Beat(0.21, 0.91, 1.38, 2.77);
        Pose.LookDown = Beat(0.0, 0.30, 0.76, 1.16);
        break;
    case ELine::LieDown:
    case ELine::ChangePose:
        // Only while still waiting for a bed. On contact the bed clip owns the torso.
        Pose.LookDown = Beat(0.0, 0.25, 0.69, 1.08);
        Pose.Head = FRotator(-6.0, 4.0 * Side, 1.0 * Side) * Beat(0.07, 0.43, 0.61, 1.32);
        break;
    default: break;
    }
    return Pose;
}
}

void UPillowStarsCompanion::AdvancePosture(float Step, bool bSeated, bool bFree, bool bCanAttend)
{
    auto& Pose = MotionRig->ActivityPose;
    const auto Follow = [Step](double Rate) { return 1.0 - FMath::Exp(-Rate * Step); };
    const bool bLook = GlanceRemaining > 0.0f;
    FRotator Aim = bLook ? GlanceTarget : FRotator::ZeroRotator;
    FRotator Ribs = FRotator::ZeroRotator, Accent = FRotator::ZeroRotator;
    const bool bAwake = bAutonomous && Routine == EPillowCompanionRoutine::Normal && SessionVisibility > 0.93f;
    const bool bSocial = bSeated && bAwake && bCanAttend;
    if (bLookingAtRoom && bLook && RoomLookDuration > 0.0f)
    {
        const double T = 1.0 - GlanceRemaining / RoomLookDuration;
        const auto Sweep = PillowMotion::LookAround(T, GlanceTarget.Yaw > 0 ? -1.0 : 1.0);
        Aim = Sweep.Head * (FMath::Abs(GlanceTarget.Yaw) / 15.0);
        if (bSocial) { Ribs = Sweep.Chest; }
    }
    else if (bSocial)
    {
        // A nearby person gets a short glance, never a continuously tracked look.
        Ribs.Yaw = Pose.Glance.Yaw * 0.20;
        Ribs.Roll = Pose.Glance.Yaw * 0.07;
    }
    const double HeadStep = bLook && !bLookingAtRoom ? FMath::Max(0.0f, Step - GazeLeadTime) : Step;
    GazeLeadTime = FMath::Max(0.0f, GazeLeadTime - Step);
    Pose.Glance = FMath::Lerp(Pose.Glance, Aim, 1.0 - FMath::Exp(-HeadStep * (bLookingAtRoom ? 10.0 : 7.6)));

    const auto Line = bSocial ? DialogueLine : EPillowCompanionLine::None;
    if (Line != PreviousLine && Line != EPillowCompanionLine::None)
    {
        ResponseSide = IdleRandom.GetFraction() < 0.5f ? -1.0 : 1.0;
        ResponseScale = IdleRandom.FRandRange(0.84f, 1.08f);
        ResponsePace = IdleRandom.FRandRange(0.94f, 1.08f);
    }
    PreviousLine = Line;
    const double Side = Line == EPillowCompanionLine::Invitation
        ? FMath::Sign(GetComponentTransform().InverseTransformPosition(InvitationPoint).Y) : ResponseSide;
    const auto Reply = ReplyAt(Line, DialogueTime * ResponsePace, Side);
    double Slide[2]{};
    if (bSeated && bAutonomous)
    {
        // Change support once after sitting down, then leave real pauses. An
        // interruption cancels the weight shift instead of resuming mid-move.
        const bool bRest = bFree && bAwake && !bLook && Line == EPillowCompanionLine::None;
        if (!bRest && ShiftClock > 0.0f) { ShiftClock = -IdleRandom.FRandRange(1.8f, 4.2f); }
        if (bRest)
        {
            ShiftClock += Step;
            if (ShiftClock >= ShiftDuration)
            {
                ShiftClock = -IdleRandom.FRandRange(4.0f, 9.0f);
                ShiftDuration = IdleRandom.FRandRange(5.3f, 7.1f);
                ShiftSide *= -1.0;
            }
            if (ShiftClock > 0.0f)
            {
                const double T = ShiftClock / ShiftDuration;
                const auto Shift = PillowMotion::Settle(T, ShiftSide);
                const double Release = 1.0 - FMath::SmoothStep(0.78, 1.0, T);
                Ribs += Shift.Chest * (0.82 * Release);
                Accent += Shift.Head * (0.70 * Release);
                // The resting hand readjusts a little after the shoulder.
                Slide[ShiftSide > 0 ? 0 : 1] = -1.8 * FMath::SmoothStep(0.07, 0.25, T) * Release;
            }
        }
        // The ribcage rises with the existing breath clock even in quiet mode.
        Ribs.Pitch += (bAwake ? 0.97 : 0.42) * MotionRig->ChestBreath;
        if (bSocial)
        {
            Ribs += Reply.Ribs * ResponseScale;
            Accent += Reply.Head * ResponseScale;
            if (MotionRig->GestureWave > 0.0 && Line != EPillowCompanionLine::Greet)
            {
                Ribs += FRotator(-2.8, -3.5, -2.0) * MotionRig->GestureWave;
                Accent.Roll += 4.6 * MotionRig->GestureWave;
            }
        }
        for (int32 I = 0; I < 2; ++I)
        {
            Slide[I] += FMath::Clamp(-0.28 * Ribs.Pitch + (I ? -0.12 : 0.12) * Ribs.Roll, -0.9, 1.5);
        }
    }
    const double Stroke = bSeated ? MotionRig->GetCaressWeight() : 0.0;
    const double Bearing = Stroke * MotionRig->GetCaressBearing();
    if (bSeated)
    {
        // Briefly watch the hand, using the bearing at the start of the stroke instead of tracking every twitch.
        Accent.Pitch -= 6.0 * MotionRig->GetLapSupport() + 13.0 * Stroke;
        Accent.Yaw += 9.0 * Bearing;
        Accent.Roll -= 2.8 * Bearing;
    }
    // Eyes acquire the bearing first, then give up the excess angle as the head
    // arrives. Preserve independent blink, reading and pillow controls.
    const bool bEyes = bAwake && (bStanding || bSeated) && bCanAttend && ClosedEyes < 0.1f;
    const FRotator Eyes = bEyes ? FRotator(
        FMath::Clamp(Aim.Pitch - 0.78 * Pose.Glance.Pitch - 2.5 * Reply.LookDown, -2.6, 2.6),
        FMath::Clamp(Aim.Yaw - 0.78 * Pose.Glance.Yaw, -5.0, 5.0), 0.0) : FRotator::ZeroRotator;
    const FRotator WatchHand(-2.6 * Stroke, 3.1 * Bearing, 0.0);
    Pose.EyeAim = FMath::Lerp(Pose.EyeAim, Eyes + WatchHand, Follow(32.0));
    Pose.HeadAccent = FMath::Lerp(Pose.HeadAccent, Accent, Follow(13.0));
    Pose.Ribcage = FMath::Lerp(Pose.Ribcage, Ribs, Follow(bSeated ? 6.8 : 15.0));
    for (int32 I = 0; I < 2; ++I)
    {
        Pose.LapShift[I] = FMath::Lerp(Pose.LapShift[I], Slide[I], Follow(bSeated ? 5.6 : 15.0));
    }
}

void UPillowStarsCompanionRig::ApplyPosture(TArray<FTransform>& Pose) const
{
    const auto& A = ActivityPose;
    if (!Pose.IsValidIndex(SpineIndex) || !Pose.IsValidIndex(ChestIndex) || !Pose.IsValidIndex(NeckIndex)
        || !Pose.IsValidIndex(HeadIndex) || A.BedSupport > 0.0 || Entrance.IsSet()) { return; }
    const bool bShift = !A.Ribcage.IsNearlyZero(0.01) || FMath::Abs(A.LapShift[0]) + FMath::Abs(A.LapShift[1]) > 0.01;
    if (!bShift && A.HeadAccent.IsNearlyZero(0.01)) { return; }
    if (bShift)
    {
        FTransform Rest[2];
        for (int32 I = 0; I < 2; ++I)
        {
            if (Arms[I].IsValid()) { Rest[I] = Pose[Arms[I].End]; }
        }
        RotateJoint(Pose, SpineIndex, (A.Ribcage * 0.65).Quaternion());
        RotateJoint(Pose, ChestIndex, (A.Ribcage * 0.35).Quaternion());
        for (int32 I = 0; I < 2; ++I)
        {
            const auto& Arm = Arms[I];
            if (!Arm.IsValid()) { continue; }
            const FVector Elbow = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
            const FVector Palm = Rest[I].GetLocation() + FVector(A.LapShift[I], 0.0, 0.0);
            SolveLimb(Pose, Arm, Palm, Elbow);
            RotateJoint(Pose, Arm.End, Rest[I].GetRotation() * Pose[Arm.End].GetRotation().Inverse());
        }
    }
    // Counter-rotate at the neck so a chest lean doesn't pull the gaze down.
    RotateJoint(Pose, NeckIndex, (A.HeadAccent * 0.38 - A.Ribcage * 0.79).Quaternion());
    RotateJoint(Pose, HeadIndex, (A.HeadAccent * 0.62).Quaternion());
}

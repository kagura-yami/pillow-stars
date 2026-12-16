#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionDialogue.h"
#include "PillowStarsMotionLibrary.h"
#include "PillowStarsEvening.h"

namespace
{
bool FeetSettled(const FPillowCompanionEntrancePose& Step)
{
    return !Step.bWalking && !Step.DoorHandle && Step.WalkBlend <= 0.0 && Step.TurnWeight <= 0.0
        && FMath::Abs(Step.TurnLead) < 0.05 && Step.FootLift[0] <= 0.0 && Step.FootLift[1] <= 0.0
        && Step.Peek <= 0.0 && Step.Wave <= 0.0 && Step.Sit <= 0.0;
}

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
    case ELine::Nod:
        // A single answer after meeting the visitor's eyes. The chest follows the chin.
        Pose.Head.Pitch = -7.8 * Beat(0.12, 0.38, 0.46, 0.89);
        Pose.Ribs.Pitch = -2.1 * Beat(0.19, 0.53, 0.62, 1.18);
        Pose.Head.Roll = 1.9 * Side * Beat(0.55, 0.91, 1.07, 1.52);
        break;
    case ELine::Welcome:
        Pose.Ribs = FRotator(-1.8, 0.0, 1.3 * Side) * Beat(0.12, 0.69, 1.08, 1.94);
        Pose.Head.Roll = 5.4 * Side * Beat(0.24, 0.86, 1.33, 2.10);
        Pose.Head.Pitch = -2.4 * Beat(0.89, 1.28, 1.43, 1.94);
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
    const bool bPlanted = bStanding && MotionRig->Entrance && FeetSettled(*MotionRig->Entrance);
    const bool bUpright = bSeated || bPlanted;
    const bool bSocial = bUpright && bAwake && bCanAttend;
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
    double Slide[2]{}, Shoulder[2]{}, Elbow[2]{}, Wrist[2]{};
    double Transfer = 0.0;
    FRotator RestEyes = FRotator::ZeroRotator;
    const bool bBetween = bFree && bAwake && bUpright && !bLook && Line == EPillowCompanionLine::None;
    AdvanceMannerisms(Step, bSeated, bBetween, Ribs, Accent, RestEyes);
    if (bSocial && EveningRemaining > 0.0f)
    {
        const double Phase = 1.0 - EveningRemaining / EveningDuration;
        const double Ease = FMath::SmoothStep(0.04, 0.34, Phase) * (1.0 - FMath::SmoothStep(0.72, 1.0, Phase));
        if (EveningAction == EPillowEveningAction::Nod)
        {
            const double Dip = FMath::SmoothStep(0.11, 0.36, Phase) * (1.0 - FMath::SmoothStep(0.39, 0.76, Phase));
            Accent.Pitch -= 10.0 * Dip;
            Ribs.Pitch -= 2.6 * Dip;
        }
        else if (EveningAction == EPillowEveningAction::Listen)
        {
            // Settle one shoulder and tip an ear toward the rain.
            Accent.Roll += 8.0 * ShiftSide * Ease;
            Accent.Pitch -= 3.5 * Ease;
            Ribs.Roll += 2.0 * ShiftSide * Ease;
            RestEyes.Pitch -= 2.1 * Ease;
        }
        else if (EveningAction == EPillowEveningAction::LookAtFriend)
        {
            Ribs.Yaw += 0.21 * Pose.Glance.Yaw * Ease;
        }
        else if (EveningAction == EPillowEveningAction::LookUp) { Ribs.Pitch += 3.0 * Ease; }
        else if (EveningAction == EPillowEveningAction::Smile) { Accent.Roll += 3.0 * ShiftSide * Ease; }
    }
    if (bUpright && bAutonomous)
    {
        // Change support once after sitting down, then leave real pauses. An
        // interruption cancels the weight shift instead of resuming mid-move.
        const bool bRest = bBetween && !HasMannerism() && IdlePause <= 0.0f;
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
                Ribs += Shift.Chest * ((bSeated ? 0.82 : 0.36) * Release);
                Accent += Shift.Head * ((bSeated ? 0.70 : 0.48) * Release);
                // Unload one arm before bending the elbow and setting the hand
                // down again. Hold the new position until weight shifts back.
                const int32 Arm = ShiftSide > 0 ? 0 : 1;
                const double Support = FMath::SmoothStep(0.01, 0.17, T) * (1.0 - FMath::SmoothStep(0.70, 0.92, T));
                Shoulder[Arm] = 0.32 * Support + 0.82 * FMath::SmoothStep(0.02, 0.095, T)
                    * (1.0 - FMath::SmoothStep(0.11, 0.26, T));
                Shoulder[1 - Arm] = -0.24 * Support;
                Elbow[Arm] = FMath::SmoothStep(0.06, 0.19, T) * (1.0 - FMath::SmoothStep(0.73, 0.94, T));
                Wrist[Arm] = FMath::SmoothStep(0.10, 0.26, T) * Release;
                if (bSeated) { Slide[Arm] = -1.65 * Wrist[Arm]; }
                else { Transfer = 1.35 * ShiftSide * Support; }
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
            // Let the collarbones settle after the chest, including during
            // pauses. Hands busy with another person keep priority.
            if (bCanAttend && !ActiveGesture) { Shoulder[I] += 0.19 * Breath.Shoulder; }
            if (bSeated) { Slide[I] += FMath::Clamp(-0.28 * Ribs.Pitch + (I ? -0.12 : 0.12) * Ribs.Roll, -0.9, 1.5); }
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
        const double Lean = MotionRig->ShoulderLean();
        Ribs.Roll += 1.9 * Lean;
        Ribs.Yaw += 2.6 * Lean;
        Shoulder[Lean > 0.0 ? 1 : 0] -= 0.46 * FMath::Abs(Lean);
        const double Hug = MotionRig->GetHugWeight();
        Shoulder[0] -= 0.40 * Hug;
        Shoulder[1] -= 0.40 * Hug;
        Ribs.Pitch -= 1.3 * MotionRig->GetBellyWeight();
    }
    // Eyes acquire the bearing first, then give up the excess angle as the head
    // arrives. Preserve independent blink, reading and pillow controls.
    const bool bEyes = bAwake && (bStanding || bSeated) && bCanAttend && ClosedEyes < 0.1f;
    const FRotator Eyes = bEyes ? FRotator(
        FMath::Clamp(Aim.Pitch - 0.78 * Pose.Glance.Pitch - 2.5 * Reply.LookDown + RestEyes.Pitch, -2.6, 2.6),
        FMath::Clamp(Aim.Yaw - 0.78 * Pose.Glance.Yaw + RestEyes.Yaw, -5.0, 5.0), 0.0) : FRotator::ZeroRotator;
    const FRotator WatchHand(-2.6 * Stroke - 2.5 * MotionRig->GetBellyWeight(), 3.1 * Bearing, 0.0);
    Pose.EyeAim = FMath::Lerp(Pose.EyeAim, Eyes + WatchHand, Follow(32.0));
    Pose.HeadAccent = FMath::Lerp(Pose.HeadAccent, Accent, Follow(13.0));
    Pose.Ribcage = FMath::Lerp(Pose.Ribcage, Ribs, Follow(bUpright ? 6.8 : 15.0));
    Pose.StandingShift = bPlanted ? FMath::Lerp(Pose.StandingShift, Transfer, Follow(9.0)) : 0.0;
    for (int32 I = 0; I < 2; ++I)
    {
        Pose.LapShift[I] = FMath::Lerp(Pose.LapShift[I], Slide[I], Follow(bSeated ? 5.6 : 15.0));
        Pose.ShoulderSet[I] = FMath::Lerp(Pose.ShoulderSet[I], Shoulder[I], Follow(bFree ? 9.0 : 16.0));
        Pose.ElbowSet[I] = FMath::Lerp(Pose.ElbowSet[I], Elbow[I], Follow(bFree ? 8.0 : 16.0));
        Pose.WristSet[I] = FMath::Lerp(Pose.WristSet[I], Wrist[I], Follow(bFree ? 6.0 : 16.0));
    }
}

void UPillowStarsCompanionRig::ApplyPosture(TArray<FTransform>& Pose) const
{
    const auto& A = ActivityPose;
    if (!Pose.IsValidIndex(SpineIndex) || !Pose.IsValidIndex(ChestIndex) || !Pose.IsValidIndex(NeckIndex)
        || !Pose.IsValidIndex(HeadIndex) || A.BedSupport > 0.0 || (Entrance && !FeetSettled(*Entrance))) { return; }
    if (Entrance && FMath::Abs(A.StandingShift) > 0.001 && Subtrees.IsValidIndex(HipsIndex)
        && Legs[0].IsValid() && Legs[1].IsValid())
    {
        // Keep both ankle transforms in floor space as the pelvis loads one foot.
        const FVector Offset(0.0, A.StandingShift, -0.14 * FMath::Abs(A.StandingShift));
        for (int32 Bone : Subtrees[HipsIndex]) { Pose[Bone].AddToTranslation(Offset); }
        for (const auto& Leg : Legs)
        {
            const FTransform Foot = Pose[Leg.End];
            const FVector Knee = Pose[Leg.Lower].GetLocation() - Pose[Leg.Upper].GetLocation();
            SolveLimb(Pose, Leg, Foot.GetLocation() - Offset, Knee);
            RotateJoint(Pose, Leg.End, Foot.GetRotation() * Pose[Leg.End].GetRotation().Inverse());
        }
    }
    const bool bShift = !A.Ribcage.IsNearlyZero(0.01) || FMath::Abs(A.LapShift[0]) + FMath::Abs(A.LapShift[1]) > 0.01
        || FMath::Abs(A.ShoulderSet[0]) + FMath::Abs(A.ShoulderSet[1]) + A.WristSet[0] + A.WristSet[1] > 0.001;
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
            const double Side = I ? 1.0 : -1.0;
            const int32 Clavicle = Parents[Arm.Upper];
            if (Pose.IsValidIndex(Clavicle) && Clavicle != ChestIndex && Clavicle != SpineIndex
                && Arms[1 - I].IsValid() && Clavicle != Parents[Arms[1 - I].Upper])
            {
                RotateJoint(Pose, Clavicle, (FRotator(0, -Side * 2.3, -Side * 3.2) * A.ShoulderSet[I]).Quaternion());
            }
            const double Curl = A.WristSet[I];
            if (Entrance)
            {
                // Free hanging wrists trail the chest. Avoid pulling them up to
                // seated lap targets or overwriting the standing elbow bend.
                RotateJoint(Pose, Arm.Upper, (FRotator(-2.6, 0, Side * 1.4) * A.ElbowSet[I]).Quaternion());
                RotateJoint(Pose, Arm.Lower, (FRotator(5.0, Side * 1.2, 0) * Curl).Quaternion());
                RotateJoint(Pose, Arm.End, (FRotator(3.0, Side * 4.0, 0) * Curl).Quaternion());
                continue;
            }
            const FVector Elbow = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation()
                + FVector(-0.65, Side * 2.1, 0.0) * A.ElbowSet[I];
            const FVector Palm = Rest[I].GetLocation() + FVector(A.LapShift[I], Side * 0.55 * Curl, 2.0 * Curl * (1.0 - Curl));
            SolveLimb(Pose, Arm, Palm, Elbow);
            const FQuat Relax = (FRotator(1.8, Side * 4.2, -Side * 2.0) * Curl).Quaternion();
            RotateJoint(Pose, Arm.End, Relax * Rest[I].GetRotation() * Pose[Arm.End].GetRotation().Inverse());
        }
    }
    // Counter-rotate at the neck so a chest lean doesn't pull the gaze down.
    RotateJoint(Pose, NeckIndex, (A.HeadAccent * 0.38 - A.Ribcage * 0.79).Quaternion());
    RotateJoint(Pose, HeadIndex, (A.HeadAccent * 0.62).Quaternion());
}

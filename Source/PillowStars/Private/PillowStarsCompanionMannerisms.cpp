#include "PillowStarsCompanion.h"

void UPillowStarsCompanion::ResetMannerisms()
{
    if (MannerRandom.GetInitialSeed() == 0) { MannerRandom.GenerateNewSeed(); }
    LastManner = Manner = EMannerism::None;
    MannerPhase = MannerRelease = 0.0f;
    MannerDelay = MannerRandom.FRandRange(3.6f, 5.2f);
}

void UPillowStarsCompanion::AdvanceMannerisms(float Step, bool bSeated, bool bAvailable,
    FRotator& Ribs, FRotator& Head, FRotator& Eyes)
{
    auto& A = MotionRig->ActivityPose;
    A.Cuff[0] = A.Cuff[1] = A.FingerRoll[0] = A.FingerRoll[1] = 0.0;
    A.Brush = A.OfferWrist[0] = A.OfferWrist[1] = A.RestLook = A.FingerPhase = 0.0;
    if (!HasMannerism())
    {
        // Count time during the previous weight shift, but never take a hand
        // off the thigh while it is taking weight. A long pause earns one
        // small movement, not a backlog of missed movements.
        if (!bAutonomous || (!bSeated && !bStanding) || Routine != EPillowCompanionRoutine::Normal) { return; }
        if (bUserInteracting || bConversing || SessionVisibility < 0.94f
            || (ActiveGesture && ActiveGesture != EPillowCompanionGesture::Greet)) { return; }
        MannerDelay = FMath::Max(0.0f, MannerDelay - Step);
        if (!bAvailable || MannerDelay > 0.0f || ShiftClock >= 0.0f || A.Dangle >= 0.02 || IdlePause > 0.0f) { return; }

        const bool bCanReach = bSeated && RoomBrightness > 0.22f;
        // A choice with no immediate repeats. The long reach is seated only.
        EMannerism Choices[3];
        int32 Count = 0;
        if (LastManner != EMannerism::Fingers) { Choices[Count++] = EMannerism::Fingers; }
        if (LastManner != EMannerism::FarLook) { Choices[Count++] = EMannerism::FarLook; }
        if (LastManner != EMannerism::Cuff && bCanReach) { Choices[Count++] = EMannerism::Cuff; }
        Manner = LastManner = Choices[MannerRandom.RandRange(0, Count - 1)];
        MannerHand = MannerRandom.RandRange(0, 1);
        const float Length = Manner == EMannerism::Cuff ? 3.65f : (Manner == EMannerism::Fingers ? 2.15f : 3.2f);
        MannerDuration = Length * MannerRandom.FRandRange(0.90f, 1.14f);
        MannerRelease = MannerPhase = 0.0f;
        // Sometimes blink while disengaging from the distant point. Do not
        // interrupt a blink or move one into an expression that owns the lids.
        if (Manner == EMannerism::FarLook && !bSecondBlink && BlinkAge > 0.85f && NextBlink > 1.5f
            && MannerRandom.GetFraction() < 0.52f)
        {
            NextBlink = FMath::Min(NextBlink, MannerDuration * 0.72f);
        }
    }

    // Commands win immediately. Let the *current* pose unload instead of
    // racing to the end of the reach or picking up halfway through it later.
    if (!bAvailable || MannerRelease > 0.0f)
    {
        MannerRelease = FMath::Min(1.0f, MannerRelease + Step / (Manner == EMannerism::Cuff ? 0.43f : 0.25f));
    }
    else { MannerPhase += Step / MannerDuration; }
    if (MannerPhase >= 1.0f || MannerRelease >= 1.0f)
    {
        Manner = EMannerism::None;
        MannerDelay = MannerRandom.FRandRange(5.8f, 10.5f);
        ShiftClock = FMath::Min(ShiftClock, -MannerRandom.FRandRange(1.1f, 2.6f));
        IdlePause = FMath::Max(IdlePause, MannerRandom.FRandRange(0.68f, 1.18f));
        return;
    }
    const double T = MannerPhase;
    const double Weight = 1.0 - FMath::SmoothStep(0.0f, 1.0f, MannerRelease);
    const double Side = MannerHand == 0 ? -1.0 : 1.0;
    const auto Pulse = [T, Weight](double In, double Peak, double Hold, double End)
    {
        return Weight * FMath::SmoothStep(In, Peak, T) * (1.0 - FMath::SmoothStep(Hold, End, T));
    };
    switch (Manner)
    {
    case EMannerism::FarLook:
    {
        // Settle on one point, make a smaller correction, then let the eyes
        // return ahead of the head. The point is independent of the player.
        const double Acquire = Pulse(0.00, 0.052, 0.66, 0.76);
        const double Inspect = Pulse(0.36, 0.405, 0.58, 0.69);
        A.RestLook = Pulse(0.05, 0.29, 0.68, 0.98);
        Eyes += FRotator(1.55 * Acquire - 1.15 * Inspect, Side * (4.4 * Acquire - 2.7 * A.RestLook + 1.6 * Inspect), 0);
        Head += FRotator(3.2, 6.4 * Side, -1.8 * Side) * A.RestLook;
        Ribs += FRotator(0.8, 1.7 * Side, 0.55 * Side) * Pulse(0.14, 0.42, 0.71, 1.0);
        break;
    }
    case EMannerism::Cuff:
        // Eyes drop to the opposite sleeve first. The palm makes a short
        // smoothing stroke, remains there for a beat, then lifts away.
        Eyes += FRotator(-2.5, -Side * 3.8, 0) * Pulse(0.00, 0.068, 0.59, 0.69);
        Head += FRotator(-13.8, -Side * 9.0, Side * 3.5) * Pulse(0.048, 0.28, 0.64, 0.96);
        Ribs += FRotator(-3.6, -Side * 4.4, -Side * 1.7) * Pulse(0.10, 0.36, 0.65, 0.97);
        A.OfferWrist[MannerHand] = Pulse(0.08, 0.32, 0.71, 0.98);
        A.Cuff[MannerHand] = Pulse(0.12, 0.40, 0.67, 0.99);
        A.Brush = Pulse(0.425, 0.61, 0.74, 0.98);
        A.FingerRoll[MannerHand] = 0.52 * Pulse(0.36, 0.48, 0.55, 0.71);
        A.FingerPhase = 0.5;
        break;
    case EMannerism::Fingers:
        // Curl from the little finger to the index, then loosely open
        // them again. Only the first knuckles move on the returning beat.
        A.FingerPhase = T;
        A.FingerRoll[MannerHand] = Pulse(0.0, 0.26, 0.49, 0.86) + 0.23 * Pulse(0.72, 0.83, 0.85, 1.0);
        Head += FRotator(-2.6, Side * 2.1, Side * 1.5) * Pulse(0.11, 0.34, 0.51, 0.95);
        Eyes += FRotator(-1.7, Side * 2.2, 0) * Pulse(0.025, 0.115, 0.43, 0.65);
        break;
    default:
        break;
    }
}

void UPillowStarsCompanionRig::ApplyMannerisms(TArray<FTransform>& Pose) const
{
    const auto& A = ActivityPose;
    if (A.BedSupport > 0.0) { return; }
    for (int32 I = 0; I < 2; ++I)
    {
        const double Reach = A.Cuff[I];
        const double Roll = A.FingerRoll[I];
        if (Reach + Roll + A.OfferWrist[I] < UE_KINDA_SMALL_NUMBER) { continue; }
        const FLimb& Arm = Arms[I];
        if (!Arm.IsValid() || !Pose.IsValidIndex(Arm.Extension)) { continue; }
        const double Side = I ? 1.0 : -1.0;
        const FLimb& Other = Arms[1 - I];
        if ((Reach > 0.0 || A.OfferWrist[I] > 0.0) && !Entrance && Other.IsValid())
        {
            // Present the other wrist first. The fingertips meet the outer
            // surface of the sleeve rather than reaching through its centre.
            const FTransform Support = Pose[Other.End];
            const FVector Sleeve = Support.GetLocation() + FVector(-1.25, Side * 1.9, 3.6) * A.OfferWrist[I];
            const FVector Pole = Pose[Other.Lower].GetLocation() - Pose[Other.Upper].GetLocation();
            SolveLimb(Pose, Other, Sleeve, Pole);
            const FQuat Turn = (FRotator(4.5, Side * 6.0, -Side * 8.0) * A.OfferWrist[I]).Quaternion();
            RotateJoint(Pose, Other.End, Turn * Support.GetRotation() * Pose[Other.End].GetRotation().Inverse());
            if (Reach <= UE_KINDA_SMALL_NUMBER) { continue; }
            const FVector UpSleeve = (Pose[Other.Lower].GetLocation() - Sleeve).GetSafeNormal();
            const FVector Shoulder = Pose[Arm.Upper].GetLocation();
            const FTransform Start = Pose[Arm.End];
            const FVector Rest = Start.GetLocation();
            const FVector Fingers(-0.09, -0.92 * Side, -0.365);
            const double Width = FVector::Distance(Rest, Pose[Arm.Extension].GetLocation());
            const FVector Touch = Sleeve + UpSleeve * (1.0 + 3.4 * A.Brush)
                + FVector(5.2 + 0.56 * CuffClearance, 0.0, 3.9 + 0.46 * CuffClearance);
            const FVector Goal = Touch - Fingers * (1.35 * Width + 0.65 * CuffClearance);
            const double Arch = 4.0 * Reach * (1.0 - Reach);
            const FVector Path = FMath::Lerp(Rest, Goal, Reach) + FVector(2.6 - A.Brush, 0.0, 4.7 + 0.5 * CuffClearance) * Arch;
            const FVector Initial = (Rest - Shoulder).GetSafeNormal();
            const FVector Toward = (Path - Shoulder).GetSafeNormal();
            const FVector Bend = FVector::VectorPlaneProject(Pose[Arm.Lower].GetLocation() - Shoulder, Initial).GetSafeNormal();
            const FVector Carried = FQuat::FindBetweenNormals(Initial, Toward).RotateVector(Bend);
            const FVector Outside = FVector::VectorPlaneProject(FVector(0.28, Side, -0.65), Toward).GetSafeNormal();
            SolveLimb(Pose, Arm, Path, FMath::Lerp(Carried, Outside, Reach));
            RotateJoint(Pose, Arm.End, Start.GetRotation() * Pose[Arm.End].GetRotation().Inverse());
            AimActivityHand(Pose, I, Fingers, FVector::UpVector, Reach - 0.11 * Arch);
        }
        if (Roll <= UE_KINDA_SMALL_NUMBER) { continue; }
        if (Reach <= 0.0)
        {
            RotateJoint(Pose, Arm.End, (FRotator(7.0, -Side * 4.0, Side * 8.0) * Roll).Quaternion());
        }
        const int32 Bases[] = {IndexFingerBones[I], Arm.Extension, I ? RightRingIndex : LeftRingIndex, LittleFingerBones[I]};
        if (!Pose.IsValidIndex(Bases[0]) || !Pose.IsValidIndex(Bases[3])) { continue; }
        const FVector Forward = ReferencePose[Arm.Extension].GetLocation() - ReferencePose[Arm.End].GetLocation();
        const FVector Across = ReferencePose[Bases[0]].GetLocation() - ReferencePose[Bases[3]].GetLocation();
        const double Sign = Forward.Cross(Across).Z < 0.0 ? -1.0 : 1.0;
        const FVector Curl = (Pose[Bases[0]].GetLocation() - Pose[Bases[3]].GetLocation()).GetSafeNormal() * Sign;
        if (Curl.IsNearlyZero()) { continue; }
        for (int32 Digit = 0; Digit < 4; ++Digit)
        {
            const int32 Base = Bases[Digit];
            if (!Pose.IsValidIndex(Base)) { continue; }
            const double Delay = (3 - Digit) * 0.047;
            const double T = A.FingerPhase - Delay;
            const double Flex = FMath::SmoothStep(0.01, 0.23, T) * (1.0 - FMath::SmoothStep(0.36, 0.67, T));
            const double CurlAngle = FMath::DegreesToRadians((9.0 + 3.3 * Digit) * Roll);
            RotateJoint(Pose, Base, FQuat(Curl, CurlAngle * (0.38 + 0.62 * Flex)));
            for (int32 Next : Subtrees[Base])
            {
                if (Parents[Next] == Base)
                {
                    RotateJoint(Pose, Next, FQuat(Curl, 0.85 * CurlAngle * Flex));
                    break;
                }
            }
        }
    }
}

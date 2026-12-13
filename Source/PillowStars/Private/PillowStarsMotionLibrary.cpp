#include "PillowStarsMotionLibrary.h"

namespace PillowMotion
{
namespace
{
#include "PillowStarsMotionSamples.inl"

// Uniform samples with shape-preserving tangents. A pause in a capture should
// never move the planted hip back, or kick the eyes beyond the last sample.
template <int32 N>
double Sample(const float (&Values)[N], double Phase)
{
    const double Cursor = FMath::Clamp(Phase, 0.0, 1.0) * (N - 1);
    const int32 I = FMath::Min(FMath::FloorToInt(Cursor), N - 2);
    const auto Slope = [](double A, double B) { return A * B > 0.0 ? 2.0 * A * B / (A + B) : 0.0; };
    const double A = Values[I], B = Values[I + 1];
    if (A == B) { return A; }
    const double M0 = I > 0 ? Slope(A - Values[I - 1], B - A) : 0.0;
    const double M1 = I + 2 < N ? Slope(B - A, Values[I + 2] - B) : 0.0;
    return FMath::CubicInterp(A, M0, B, M1, Cursor - I);
}
}

FSeatedSample LookAround(double Phase, double Side)
{
    // Keep the different peak times of head and chest. The recorded subject
    // looks over a shoulder, so attenuate the turn for a casual glance.
    return {
        FRotator(Sample(SurveyChestPitch, Phase), Side * Sample(SurveyChestYaw, Phase),
            Side * Sample(SurveyChestRoll, Phase)) * 0.32,
        FRotator(Sample(SurveyHeadPitch, Phase), Side * Sample(SurveyHeadYaw, Phase),
            Side * Sample(SurveyHeadRoll, Phase)) * 0.55};
}

FSeatedSample Settle(double Phase, double Side)
{
    return {
        FRotator(Sample(SettleChestPitch, Phase), Side * Sample(SettleChestYaw, Phase),
            Side * Sample(SettleChestRoll, Phase)),
        FRotator(Sample(SettleHeadPitch, Phase), Side * Sample(SettleHeadYaw, Phase),
            Side * Sample(SettleHeadRoll, Phase))};
}

double BrakingSpeed(double RemainingCm, double CruiseSpeed)
{
    // CMU 16_33. The last measured sample still moves, ease onto the exact
    // destination instead of integrating an asymptotic speed forever.
    const double Distance = FMath::Max(0.0, RemainingCm);
    return CruiseSpeed * Sample(StopSpeed, Distance / 43.0) * FMath::Min(1.0, FMath::Sqrt(Distance / 1.2));
}

FSeatSample SitDown(double Phase)
{
    // CMU 143_18 includes a deep, rapid bow. Retain the lead and recovery but
    // scale the bend for a slower, quieter sit on a high mattress.
    return {Sample(SeatTravel, Phase), Sample(SeatDrop, Phase),
        Sample(SeatLean, Phase) * 0.60, Sample(SeatHead, Phase) * 0.44,
        {Sample(LeftReach, Phase), Sample(RightReach, Phase)}};
}

FBedSample BedTransfer(float Phase, bool bReclining, bool bTurningProne)
{
    // CMU 111_12 and 111_21 are floor captures. Preserve the authored contact
    // paths and retime the bones AND placement together, in either direction.
    const double T = FMath::Clamp(static_cast<double>(Phase), 0.0, 1.0);
    const double Warp = bReclining ? Sample(Recline, T) : Sample(Roll, T);
    const double Influence = bReclining ? 0.20 : (bTurningProne ? 0.14 : 0.24);
    const double Offset = bReclining ? Sample(ElbowSupport, T) * 0.16
        : Sample(RibLead, T) * (bTurningProne ? 0.19 : 0.34);
    return {static_cast<float>(FMath::Lerp(T, Warp, Influence)), Offset};
}
}

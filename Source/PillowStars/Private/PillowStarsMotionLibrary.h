#pragma once

#include "CoreMinimal.h"

namespace PillowMotion
{
struct FSeatSample
{
    double Travel;
    double Drop;
    double Lean;
    double Gaze;
    double Reach[2];
};

struct FBedSample
{
    float ClipPhase;
    double ShoulderLead;
};

struct FSeatedSample
{
    FRotator Chest;
    FRotator Head;
};

FSeatedSample LookAround(double Phase, double Side);
FSeatedSample Settle(double Phase, double Side);

double BrakingSpeed(double RemainingCm, double CruiseSpeed);
FSeatSample SitDown(double Phase);
FBedSample BedTransfer(float Phase, bool bReclining, bool bTurningProne);
}

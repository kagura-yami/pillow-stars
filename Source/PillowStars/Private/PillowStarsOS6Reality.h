#pragma once

#include "CoreMinimal.h"

class IOpenXRHMD;
struct FPillowStarsBedOccluder;

namespace PillowStarsOS6Reality
{
bool IsEnabled();
FPillowStarsBedOccluder SimulatorBedPlatform(double WorldToMeters, const FTransform& LocalToWorld);
FPillowStarsBedOccluder SimulatorBedPillow(double WorldToMeters, const FTransform& LocalToWorld);

#if PLATFORM_ANDROID
void LogRuntimeCapabilities(IOpenXRHMD& Hmd);
bool TryGetSimulatorLocalToWorld(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FTransform& OutLocalToWorld);
bool TryGetSimulatorBedSeat(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed, FPillowStarsBedOccluder* OutMattress,
    FPillowStarsBedOccluder* OutPillow);
#endif
}

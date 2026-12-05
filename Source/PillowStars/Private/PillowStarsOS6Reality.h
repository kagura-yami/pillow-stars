#pragma once

#include "CoreMinimal.h"

class IOpenXRHMD;
struct FPillowStarsBedOccluder;

namespace PillowStarsOS6Reality
{
bool IsEnabled();

#if PLATFORM_ANDROID
void LogRuntimeCapabilities(IOpenXRHMD& Hmd);
bool TryGetSimulatorBedSeat(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed, FPillowStarsBedOccluder* OutMattress);
#endif
}

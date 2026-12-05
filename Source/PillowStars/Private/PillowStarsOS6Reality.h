#pragma once

#include "CoreMinimal.h"

class IOpenXRHMD;

namespace PillowStarsOS6Reality
{
bool IsEnabled();

#if PLATFORM_ANDROID
void LogRuntimeCapabilities(IOpenXRHMD& Hmd);
bool TryGetSimulatorBedSeat(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FVector& OutSeat, FVector& OutFacing);
#endif
}

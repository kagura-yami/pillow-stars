#pragma once

#include "CoreMinimal.h"

class IOpenXRHMD;
struct FPillowStarsBedOccluder;
struct FPillowStarsDoorway;

namespace PillowStarsOS6Reality
{
bool IsEnabled();

#if PLATFORM_ANDROID
void LogRuntimeCapabilities(IOpenXRHMD& Hmd);
bool TryGetSimulatorLocalToWorld(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FTransform& OutLocalToWorld);
bool TryGetSimulatorBedSeat(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FVector& OutSeat, FVector& OutFacing, FPillowStarsBedOccluder* OutBed, FPillowStarsBedOccluder* OutMattress);
bool TryGetSimulatorDoorway(IOpenXRHMD& Hmd, const FTransform& TrackingToWorld, float WorldToMeters,
    FPillowStarsDoorway& OutDoor);
#endif
}

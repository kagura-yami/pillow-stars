#pragma once

#include "HAL/Platform.h"

class IOpenXRHMD;

namespace PillowStarsOS6Reality
{
bool IsEnabled();

#if PLATFORM_ANDROID
void LogRuntimeCapabilities(IOpenXRHMD& Hmd);
#endif
}

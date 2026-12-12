#pragma once

#include "CoreTypes.h"
#include "Templates/SharedPointer.h"

struct FSlateDynamicImageBrush;

namespace PillowStarsNightArt
{
    TSharedPtr<FSlateDynamicImageBrush> MakeBrush(int32 Index);
}

#pragma once

#include "Components/WidgetComponent.h"
#include "PillowStarsBreathGuide.generated.h"

namespace PillowStarsBreath
{
inline constexpr double InhaleSeconds = 4.0;
inline constexpr double CycleSeconds = InhaleSeconds + 6.0;
inline constexpr double DurationSeconds = 6.0 * CycleSeconds;

struct FCue
{
    bool bInhale = false;
    float Expansion = 0.0f;
    float Opacity = 0.0f;
    float CycleFraction = 0.0f;
};

FCue Sample(double ElapsedSeconds);
}

UCLASS()
class UPillowStarsBreathGuide final : public UWidgetComponent
{
    GENERATED_BODY()

public:
    explicit UPillowStarsBreathGuide(const FObjectInitializer& ObjectInitializer);

    void Build();
    void ShowCue(double ElapsedSeconds, bool bShow);

private:
    int32 PresentedFrame = INDEX_NONE;
};

#pragma once

#include "Components/WidgetComponent.h"
#include "PillowStarsGoodnight.generated.h"

UCLASS()
class UPillowStarsGoodnight final : public UWidgetComponent
{
    GENERATED_BODY()

public:
    explicit UPillowStarsGoodnight(const FObjectInitializer& ObjectInitializer);

    void Build();
    void SetHintVisible(bool bShow);
};

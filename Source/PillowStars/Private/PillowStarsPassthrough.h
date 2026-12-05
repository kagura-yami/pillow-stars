#pragma once

#include "PICO_PassthroughLayer.h"
#include "PillowStarsPassthrough.generated.h"

UCLASS()
class UPillowStarsPassthrough : public UPassthroughLayerComponentPICO
{
    GENERATED_BODY()

public:
    void SetRoomTransmission(float Transmission)
    {
        if (!Shape)
        {
            auto* Room = NewObject<UPassthroughFullScreenLayerPICO>(this);
            Room->LayerOrder = PassthroughLayerOrder_Underlay;
            Room->bEnableColorMap = false;
            Room->ColorMapType = EColorMapTypePICO::ColorMapType_None;
            Shape = Room;
        }
        CastChecked<UPassthroughFullScreenLayerPICO>(Shape)->SetTextureOpacity(Transmission);
    }

private:
    friend struct FPillowStarsPanelTestAccess;
};

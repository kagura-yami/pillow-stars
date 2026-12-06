#pragma once

#include "Components/PoseableMeshComponent.h"
#include "HeadMountedDisplayTypes.h"
#include "PillowStarsTrackedHand.generated.h"

UCLASS()
class UPillowStarsTrackedHand final : public UPoseableMeshComponent
{
    GENERATED_BODY()

public:
    UPillowStarsTrackedHand();

    bool SetTrackedSide(EControllerHand Side);
    void UpdateTrackedPose(const FXRHandTrackingState& Tracking);
    void HideTrackedPose();

private:
    EControllerHand TrackedSide = EControllerHand::AnyHand;
    TArray<int32> BoneToJoint;
    TArray<FTransform> ComponentSpacePose;
    bool bHadValidFrame = false;
};

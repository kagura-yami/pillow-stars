#pragma once

#include "CoreMinimal.h"
#include "PillowStarsBedOcclusion.h"

class USkeletalMeshComponent;

// Lime's two bows are sewn to the skirt. Each bow has two independently
// hanging ribbons whose tips extend well below the last ring of the skirt.
class FPillowStarsDrapeRibbon
{
public:
    void Bind(const TArray<FTransform>& Reference, const USkeletalMeshComponent& Rig);
    void Reset() { bInitialized = false; }
    void Hold();
    void Apply(TArray<FTransform>& Pose, const FTransform& World, double Dt,
        const FPillowStarsBedOccluder& Bed, bool bAdvance);

private:
    struct FJoint
    {
        int32 Bone = INDEX_NONE;
        FTransform Rest;
    };
    static constexpr int32 Segments = 4;
    struct FStrip
    {
        FJoint Joint[Segments];
        FVector Edge[Segments];
        FVector Point[Segments + 1];
        FVector Velocity[Segments + 1];
    };
    struct FBow
    {
        FJoint Pin[2];
        double Blend = 0.0;
        FJoint Knot[3];
        FStrip Strip[2];
        int32 Hip = INDEX_NONE, Knee = INDEX_NONE, Ankle = INDEX_NONE;
    };
    FBow Bow[2];
    int32 PoseCount = 0;
    bool bInitialized = false;
};
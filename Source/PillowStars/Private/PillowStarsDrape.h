#pragma once

#include "CoreMinimal.h"
#include "PillowStarsBedOcclusion.h"

// World-space cloth cage. The original textured mesh is skinned to its four
// moving rings in Blender. The fixed top ring shares the hips' bind transform.
class FPillowStarsDrape
{
public:
    static constexpr int32 Columns = 16;
    static constexpr int32 Rings = 4;
    static constexpr int32 Count = (Rings + 1) * Columns;

    struct FFrame
    {
        FTransform Waist;
        FVector Hip[2], Knee[2], Ankle[2];
    };

    void Bind(const TArray<FTransform>& Reference, int32 Pelvis, const TArray<int32>& Joints);
    void Reset() { bInitialized = false; QuietSeconds = 0.0; }
    bool IsSleeping() const { return QuietSeconds >= 0.25; }
    void Hold();
    bool IsBound() const { return !Links.IsEmpty(); }
    void Advance(const FFrame& Input, double Seconds, const FPillowStarsBedOccluder& Bed);
    void Skin(TArray<FTransform>& Pose, const FTransform& Component) const;

private:
    friend class FPillowStarsCompanionBenchmark;
    struct FLink
    {
        int32 A, B;
        double Length, Compliance, Compression;
        double Lambda = 0.0;
    };
    struct FSample
    {
        FVector Rest;
        FQuat BindRotation;
        FVector BindScale;
        FQuat RestFrame;
        int32 Bone = INDEX_NONE;
        FVector Point;
        FVector Velocity;
        double Loft = 1.0;
    };
    static int32 Index(int32 Row, int32 Column) { return Row * Columns + (Column + Columns) % Columns; }
    FQuat Surface(int32 Row, int32 Column, bool bBind) const;
    void Initialize(const FFrame& Input);
    bool Step(const FFrame& Frame, double Dt, const FPillowStarsBedOccluder& Bed);
    bool SameSupport(const FFrame& Frame, const FPillowStarsBedOccluder& Bed) const;

    FSample Samples[Count];
    TArray<FLink> Links;
    FFrame Previous;
    FPillowStarsBedOccluder PreviousBed;
    double QuietSeconds = 0.0;
    bool bInitialized = false;
};

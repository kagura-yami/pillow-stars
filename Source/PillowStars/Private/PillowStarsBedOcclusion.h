#pragma once

#include "CoreMinimal.h"

struct FPillowStarsBedOccluder
{
    FVector Center = FVector::ZeroVector;
    FVector Outward = FVector::ForwardVector;
    // Along Outward, Up cross Outward, and world Up, in Unreal units.
    FVector HalfExtents = FVector::ZeroVector;

    bool IsValid() const
    {
        return !Center.ContainsNaN() && !Outward.ContainsNaN() && !Outward.GetSafeNormal2D().IsNearlyZero()
            && !HalfExtents.ContainsNaN() && HalfExtents.GetMin() > 0.0;
    }

    void Rebase(const FTransform& Delta)
    {
        if (IsValid())
        {
            Center = Delta.TransformPosition(Center);
            Outward = Delta.TransformVectorNoScale(Outward).GetSafeNormal2D();
            HalfExtents *= Delta.GetScale3D().X;
        }
    }

#if WITH_DEV_AUTOMATION_TESTS
    // Segment/box reference for the companion material's opacity mask.
    bool Occludes(const FVector& Eye, const FVector& Point) const
    {
        if (!IsValid())
        {
            return false;
        }
        const FVector Along = Outward.GetSafeNormal2D();
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
        const FVector Offset = Eye - Center;
        const FVector Ray = Point - Eye;
        const FVector Origin(Offset | Along, Offset | Across, Offset.Z);
        const FVector Delta(Ray | Along, Ray | Across, Ray.Z);
        const FVector Distance = Origin.GetAbs();
        if (Distance.X <= HalfExtents.X && Distance.Y <= HalfExtents.Y && Distance.Z <= HalfExtents.Z)
        {
            return false;
        }

        double Enter = 0.0;
        double Exit = 1.0 - 0.25 / FMath::Max(Ray.Length(), 0.25);
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            if (FMath::Abs(Delta[Axis]) < 0.0001)
            {
                if (FMath::Abs(Origin[Axis]) > HalfExtents[Axis])
                {
                    return false;
                }
                continue;
            }
            const double A = (-HalfExtents[Axis] - Origin[Axis]) / Delta[Axis];
            const double B = ( HalfExtents[Axis] - Origin[Axis]) / Delta[Axis];
            Enter = FMath::Max(Enter, FMath::Min(A, B));
            Exit = FMath::Min(Exit, FMath::Max(A, B));
        }
        return Enter < Exit;
    }
#endif
};

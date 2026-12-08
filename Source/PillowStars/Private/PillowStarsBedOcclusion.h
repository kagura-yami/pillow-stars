#pragma once

#include "CoreMinimal.h"

struct FPillowStarsBedOccluder
{
    FVector Center = FVector::ZeroVector;
    FVector Outward = FVector::ForwardVector;
    // Along Outward, Up cross Outward, and Up, in Unreal units.
    FVector HalfExtents = FVector::ZeroVector;
    FVector Up = FVector::UpVector;

    bool IsValid() const
    {
        return !Center.ContainsNaN() && !Outward.ContainsNaN() && !Up.ContainsNaN()
            && !Outward.IsNearlyZero() && !Up.IsNearlyZero()
            && FMath::Abs(Outward.GetSafeNormal() | Up.GetSafeNormal()) < 0.001
            && !HalfExtents.ContainsNaN() && HalfExtents.GetMin() > 0.0;
    }

    bool ContainsPoint(const FVector& Point) const
    {
        if (!IsValid() || Point.ContainsNaN())
        {
            return false;
        }
        const FVector Along = Outward.GetSafeNormal();
        const FVector Normal = Up.GetSafeNormal();
        const FVector Across = Normal.Cross(Along);
        const FVector Offset = Point - Center;
        return FMath::Abs(Offset | Along) <= HalfExtents.X
            && FMath::Abs(Offset | Across) <= HalfExtents.Y
            && FMath::Abs(Offset | Normal) <= HalfExtents.Z;
    }

    void Rebase(const FTransform& Delta)
    {
        if (IsValid())
        {
            Center = Delta.TransformPosition(Center);
            Outward = Delta.TransformVectorNoScale(Outward).GetSafeNormal();
            Up = Delta.TransformVectorNoScale(Up).GetSafeNormal();
            HalfExtents *= Delta.GetScale3D().X;
        }
    }

#if WITH_DEV_AUTOMATION_TESTS
    // Segment/box reference for the companion material's opacity mask.
    bool Occludes(const FVector& Eye, const FVector& Point, bool bClipInterior = false) const
    {
        if (!IsValid())
        {
            return false;
        }
        const FVector Along = Outward.GetSafeNormal();
        const FVector Normal = Up.GetSafeNormal();
        const FVector Across = Normal.Cross(Along);
        const FVector Offset = Eye - Center;
        const FVector Ray = Point - Eye;
        const FVector Origin(Offset | Along, Offset | Across, Offset | Normal);
        const FVector Delta(Ray | Along, Ray | Across, Ray | Normal);
        const FVector Distance = Origin.GetAbs();
        if (Distance.X <= HalfExtents.X && Distance.Y <= HalfExtents.Y && Distance.Z <= HalfExtents.Z)
        {
            return bClipInterior && ContainsPoint(Point);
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

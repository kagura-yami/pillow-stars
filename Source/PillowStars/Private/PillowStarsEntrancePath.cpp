#include "PillowStarsEntrancePath.h"

namespace
{
bool Obstructs(const FPillowStarsBedOccluder& Box, const FVector& A, const FVector& B, double Clearance)
{
    const FVector Along = Box.Outward.GetSafeNormal2D();
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
    const FVector2D Origin((A - Box.Center) | Along, (A - Box.Center) | Across);
    const FVector2D Delta((B - A) | Along, (B - A) | Across);
    const FVector2D Extent(Box.HalfExtents.X + Clearance, Box.HalfExtents.Y + Clearance);
    double Enter = 0.0;
    double Exit = 1.0;
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        if (FMath::Abs(Delta[Axis]) <= UE_SMALL_NUMBER)
        {
            if (FMath::Abs(Origin[Axis]) > Extent[Axis])
            {
                return false;
            }
            continue;
        }
        const double Low = (-Extent[Axis] - Origin[Axis]) / Delta[Axis];
        const double High = (Extent[Axis] - Origin[Axis]) / Delta[Axis];
        Enter = FMath::Max(Enter, FMath::Min(Low, High));
        Exit = FMath::Min(Exit, FMath::Max(Low, High));
    }
    return Enter < Exit;
}
}

bool FPillowStarsEntrancePath::Build(const FPillowStarsDoorway& Door, const TOptional<FVector>& Destination,
    TConstArrayView<FPillowStarsBedOccluder> Obstacles, double UnitsPerCentimeter)
{
    *this = {};
    if (!Door.IsValid() || !FMath::IsFinite(UnitsPerCentimeter) || UnitsPerCentimeter <= UE_SMALL_NUMBER
        || Door.Width < 64.0 * UnitsPerCentimeter || Door.Height < 180.0 * UnitsPerCentimeter)
    {
        return false;
    }

    const double Clearance = 18.0 * UnitsPerCentimeter;
    const FVector ToLatch = Door.Right() * (Door.Width * 0.10);
    const FVector Start = Door.Threshold - Door.Inward * (36.0 * UnitsPerCentimeter) + ToLatch;
    const FVector AcrossThreshold = Door.Threshold + Door.Inward * FMath::Max(65.0 * UnitsPerCentimeter, Door.Width * 0.74) + ToLatch;
    const double Floor = Door.Threshold.Z;
    const auto OnFloor = [Floor](FVector Point) { Point.Z = Floor; return Point; };
    const auto OnRoomSide = [&Door, UnitsPerCentimeter](const FVector& Point)
    {
        return (Point - Door.Threshold | Door.Inward) > 10.0 * UnitsPerCentimeter;
    };
    const auto AtWalkingHeight = [Floor, UnitsPerCentimeter](const FPillowStarsBedOccluder& Box)
    {
        return Box.IsValid() && Box.Center.Z + Box.HalfExtents.Z > Floor + 5.0 * UnitsPerCentimeter
            && Box.Center.Z - Box.HalfExtents.Z < Floor + 172.0 * UnitsPerCentimeter;
    };
    const auto ClearSegment = [&Obstacles, &AtWalkingHeight, Clearance](const FVector& A, const FVector& B)
    {
        for (const FPillowStarsBedOccluder& Box : Obstacles)
        {
            if (AtWalkingHeight(Box) && Obstructs(Box, A, B, Clearance))
            {
                return false;
            }
        }
        return true;
    };
    if (!ClearSegment(Start, AcrossThreshold))
    {
        return false;
    }

    Points = {Start, AcrossThreshold};
    ThresholdDistance = FVector::Distance(Start, AcrossThreshold);
    Length = ThresholdDistance;
    FVector Inside = AcrossThreshold;
    if (Door.RoomApproach.IsSet())
    {
        const FVector Approach = OnFloor(Door.RoomApproach.GetValue());
        const double ApproachDistance = FVector::Distance(Inside, Approach);
        if (!OnRoomSide(Approach) || !ClearSegment(Inside, Approach))
        {
            return false;
        }
        if (ApproachDistance > UnitsPerCentimeter)
        {
            Points.Add(Approach);
            Length += ApproachDistance;
            Inside = Approach;
        }
    }
    if (!Destination.IsSet())
    {
        return true;
    }

    const FVector End = OnFloor(Destination.GetValue());
    if (!OnRoomSide(End))
    {
        return false;
    }
    if (ClearSegment(Inside, End))
    {
        if (FVector::Distance(Inside, End) > UnitsPerCentimeter)
        {
            Points.Add(End);
            Length += FVector::Distance(Inside, End);
        }
        return true;
    }

    // The clearance corners form a small visibility graph when furniture blocks the straight walk.
    TArray<FVector> Nodes{Inside, End};
    const double Margin = Clearance + 8.0 * UnitsPerCentimeter;
    for (const FPillowStarsBedOccluder& Box : Obstacles)
    {
        if (!AtWalkingHeight(Box))
        {
            continue;
        }
        const FVector X = Box.Outward.GetSafeNormal2D() * (Box.HalfExtents.X + Margin);
        const FVector Y = FVector::CrossProduct(FVector::UpVector, Box.Outward.GetSafeNormal2D()) * (Box.HalfExtents.Y + Margin);
        for (double Side : {-1.0, 1.0})
        {
            for (double Edge : {-1.0, 1.0})
            {
                const FVector Point = OnFloor(Box.Center + X * Side + Y * Edge);
                if (OnRoomSide(Point))
                {
                    Nodes.Add(Point);
                }
            }
        }
    }

    TArray<double> Cost;
    TArray<int32> Previous;
    TBitArray<> Visited(false, Nodes.Num());
    Cost.Init(TNumericLimits<double>::Max(), Nodes.Num());
    Previous.Init(INDEX_NONE, Nodes.Num());
    Cost[0] = 0.0;
    for (int32 Pass = 0; Pass < Nodes.Num(); ++Pass)
    {
        int32 Here = INDEX_NONE;
        double Closest = TNumericLimits<double>::Max();
        for (int32 Index = 0; Index < Cost.Num(); ++Index)
        {
            if (!Visited[Index] && Cost[Index] < Closest)
            {
                Here = Index;
                Closest = Cost[Index];
            }
        }
        if (Here == INDEX_NONE || Here == 1)
        {
            break;
        }
        Visited[Here] = true;
        for (int32 Next = 1; Next < Nodes.Num(); ++Next)
        {
            const double Candidate = Closest + FVector::Distance(Nodes[Here], Nodes[Next]);
            if (!Visited[Next] && Candidate < Cost[Next] && ClearSegment(Nodes[Here], Nodes[Next]))
            {
                Cost[Next] = Candidate;
                Previous[Next] = Here;
            }
        }
    }

    if (Previous[1] == INDEX_NONE || Cost[1] > 950.0 * UnitsPerCentimeter)
    {
        return false;
    }
    TArray<int32> Reverse;
    for (int32 Node = 1; Node > 0; Node = Previous[Node])
    {
        Reverse.Add(Node);
    }
    for (int32 Index = Reverse.Num() - 1; Index >= 0; --Index)
    {
        Points.Add(Nodes[Reverse[Index]]);
    }
    Length += Cost[1];
    return true;
}

FVector FPillowStarsEntrancePath::Sample(double Distance, FVector& Direction) const
{
    for (int32 Index = 1; Index < Points.Num(); ++Index)
    {
        const FVector Offset = Points[Index] - Points[Index - 1];
        const double Segment = Offset.Length();
        if (Segment > UE_SMALL_NUMBER && (Distance <= Segment || Index == Points.Num() - 1))
        {
            Direction = Offset / Segment;
            return Points[Index - 1] + Offset * FMath::Clamp(Distance / Segment, 0.0, 1.0);
        }
        Distance -= Segment;
    }
    return Points.IsEmpty() ? FVector::ZeroVector : Points.Last();
}

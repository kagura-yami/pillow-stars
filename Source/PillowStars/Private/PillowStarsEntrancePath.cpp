#include "PillowStarsEntrancePath.h"

namespace
{
constexpr double WalkingClearanceCm = 18.0;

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

FVector FPillowStarsEntrancePath::BedsideStand(const FVector& Seat, const FVector& Facing,
    const FPillowStarsBedOccluder& Platform, double UnitsPerCentimeter)
{
    const FVector Forward = Facing.GetSafeNormal2D();
    double StandDistance = 32.0 * UnitsPerCentimeter;
    if (Platform.IsValid())
    {
        const FVector Along = Platform.Outward.GetSafeNormal2D();
        const FVector Across = FVector::UpVector.Cross(Along);
        const double EdgeDistance = ((Platform.Center - Seat) | Forward)
            + FMath::Abs(Along | Forward) * Platform.HalfExtents.X + FMath::Abs(Across | Forward) * Platform.HalfExtents.Y;
        StandDistance = FMath::Max(StandDistance, EdgeDistance + (WalkingClearanceCm + 4.0) * UnitsPerCentimeter);
    }
    return Seat + Forward * StandDistance;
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

    const double Clearance = WalkingClearanceCm * UnitsPerCentimeter;
    const FVector Right = Door.Right();
    const FVector Start = Door.Threshold - Door.Inward * (36.0 * UnitsPerCentimeter) + Right * (Door.Width * 0.10);
    const FVector ClosingPosition = PillowStarsDoorway::ClosingStand(Door, UnitsPerCentimeter);
    // Walk straight through the open doorway and angle the last step toward the latch edge.
    const FVector InsideThreshold = ClosingPosition
        + (-26.0 * Door.Inward + 19.0 * Right) * UnitsPerCentimeter;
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
    const auto Finish = [this, &Door, &ClosingPosition, &ClearSegment, &OnRoomSide, UnitsPerCentimeter]()
    {
        WalkingPoints = {Points[0]};
        for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
        {
            FVector Corner = Points[Index];
            if (Corner.Equals(ClosingPosition))
            {
                WalkingPoints.Add(Corner);
                continue;
            }
            const bool bHallwayEnd = Door.RoomApproach.IsSet() && FVector::DistSquared2D(Corner, *Door.RoomApproach) < 1.0;
            if (bHallwayEnd)
            {
                // Enter the room a little farther before easing around the doorway's inside wall.
                const FVector LaterCorner = Corner + (Corner - Points[Index - 1]).GetSafeNormal() * (12.0 * UnitsPerCentimeter);
                if (ClearSegment(Corner, LaterCorner) && ClearSegment(LaterCorner, Points[Index + 1]))
                {
                    Corner = LaterCorner;
                }
            }
            const FVector Incoming = Corner - Points[Index - 1];
            const FVector Outgoing = Points[Index + 1] - Corner;
            const double Radius = FMath::Min3((bHallwayEnd ? 28.0 : 42.0) * UnitsPerCentimeter,
                Incoming.Size() * 0.32, Outgoing.Size() * 0.32);
            const FVector Start = Corner - Incoming.GetSafeNormal() * Radius;
            const FVector End = Corner + Outgoing.GetSafeNormal() * Radius;
            TArray<FVector, TInlineAllocator<9>> Arc{Start};
            bool bClear = Radius > 3.0 * UnitsPerCentimeter && ClearSegment(WalkingPoints.Last(), Start);
            for (int32 SampleIndex = 1; bClear && SampleIndex <= 8; ++SampleIndex)
            {
                const double T = static_cast<double>(SampleIndex) / 8.0;
                const FVector Point = FMath::Lerp(FMath::Lerp(Start, Corner, T), FMath::Lerp(Corner, End, T), T);
                bClear = OnRoomSide(Point) && ClearSegment(Arc.Last(), Point);
                Arc.Add(Point);
            }
            bClear = bClear && ClearSegment(End, Points[Index + 1]);
            if (bClear)
            {
                WalkingPoints.Append(Arc);
            }
            else
            {
                WalkingPoints.Add(Points[Index]);
            }
        }
        if (Points.Num() > 2)
        {
            WalkingPoints.Add(Points.Last());
        }
        Length = 0.0;
        for (int32 Index = 1; Index < WalkingPoints.Num(); ++Index)
        {
            Length += FVector::Distance(WalkingPoints[Index - 1], WalkingPoints[Index]);
            if (WalkingPoints[Index].Equals(ClosingPosition))
            {
                ThresholdDistance = Length;
            }
        }
        const double Angle = FMath::DegreesToRadians(PillowStarsDoorway::EntrySwingDegrees);
        const FVector Hinge = Door.Threshold + Door.Inward * (PillowStarsDoorway::HingeDepthCm * UnitsPerCentimeter)
            + Door.Right() * (-Door.Width * 0.5 + PillowStarsDoorway::HingeInsetCm * UnitsPerCentimeter);
        const FVector Tip = Hinge + (Door.Inward * FMath::Sin(Angle) + Door.Right() * FMath::Cos(Angle))
            * (Door.Width - 2.0 * UnitsPerCentimeter);
        for (double Travel = 0.0; Travel < ThresholdDistance; Travel += 3.0 * UnitsPerCentimeter)
        {
            FVector Heading;
            const FVector Position = Sample(Travel, Heading);
            if (FMath::PointDistToSegmentSquared(Position, Hinge, Tip) < FMath::Square(18.0 * UnitsPerCentimeter))
            {
                *this = {};
                return false;
            }
        }
        return true;
    };
    if (!ClearSegment(Start, InsideThreshold) || !ClearSegment(InsideThreshold, ClosingPosition))
    {
        return false;
    }

    Points = {Start, InsideThreshold, ClosingPosition};
    FVector Inside = ClosingPosition;
    if (Door.RoomApproach.IsSet())
    {
        const FVector Approach = OnFloor(Door.RoomApproach.GetValue());
        const double ApproachDistance = FVector::Distance(Inside, Approach);
        if (!OnRoomSide(Approach) || !ClearSegment(Inside, Approach))
        {
            *this = {};
            return false;
        }
        if (ApproachDistance > UnitsPerCentimeter)
        {
            Points.Add(Approach);
            Inside = Approach;
        }
    }
    if (!Destination.IsSet())
    {
        return Finish();
    }

    const FVector End = OnFloor(Destination.GetValue());
    if (!OnRoomSide(End))
    {
        *this = {};
        return false;
    }
    if (ClearSegment(Inside, End))
    {
        if (FVector::Distance(Inside, End) > UnitsPerCentimeter)
        {
            Points.Add(End);
        }
        return Finish();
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
        *this = {};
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
    return Finish();
}

FVector FPillowStarsEntrancePath::Sample(double Distance, FVector& Direction) const
{
    const TArray<FVector>& Route = WalkingPoints.IsEmpty() ? Points : WalkingPoints;
    for (int32 Index = 1; Index < Route.Num(); ++Index)
    {
        const FVector Offset = Route[Index] - Route[Index - 1];
        const double Segment = Offset.Length();
        if (Segment > UE_SMALL_NUMBER && (Distance <= Segment || Index == Route.Num() - 1))
        {
            Direction = Offset / Segment;
            return Route[Index - 1] + Offset * FMath::Clamp(Distance / Segment, 0.0, 1.0);
        }
        Distance -= Segment;
    }
    return Route.IsEmpty() ? FVector::ZeroVector : Route.Last();
}

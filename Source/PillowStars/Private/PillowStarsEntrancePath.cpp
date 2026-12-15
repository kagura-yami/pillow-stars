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
    const auto Finish = [this, &Door, &ClosingPosition, &ClearSegment, &OnRoomSide, &OnFloor, UnitsPerCentimeter]()
    {
        // The stock bedroom's wall is part of passthrough, not a scanned
        // obstacle. Keep shoulder room at its mouth. Adjust the control point
        // before fitting either adjacent arc, leaving the surveyed point intact.
        TArray<FVector, TInlineAllocator<8>> Controls(Points);
        constexpr int32 Hall = 3; // Start, inside threshold, closing stance, hall mouth.
        const bool bHasHallTurn = Door.RoomApproach && Controls.IsValidIndex(Hall + 1)
            && Controls[Hall].Equals(OnFloor(*Door.RoomApproach));
        if (Door.bArched && bHasHallTurn)
        {
            const FVector Forward = (Controls[Hall] - Controls[Hall - 1]).GetSafeNormal();
            const double Lead = 12.0 * UnitsPerCentimeter;
            const FVector Exit = Controls[Hall] + Forward * Lead;
            const FVector Out = Controls[Hall + 1] - Controls[Hall];
            // Never overshoot the next turn or send a straight walk on a detour.
            if ((Out | Forward) >= Lead && FMath::Abs(Out | Door.Right()) > Door.Width * 0.5
                && ClearSegment(Controls[Hall], Exit) && ClearSegment(Exit, Controls[Hall + 1]))
            {
                Controls[Hall] = Exit;
            }
        }
        WalkingPoints = {Points[0]};
        const auto Append = [this](const FVector& Point)
        {
            Length += FVector::Distance(WalkingPoints.Last(), Point);
            WalkingPoints.Add(Point);
        };
        for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
        {
            const FVector Corner = Controls[Index];
            if (Corner.Equals(ClosingPosition))
            {
                Append(Corner);
                ThresholdDistance = Length;
                continue;
            }

            // A circular fillet keeps the turn rate constant through the bend.
            // Keep each tangent inside its own half of the adjoining segment.
            const FVector Incoming = Corner - Controls[Index - 1];
            const FVector Outgoing = Controls[Index + 1] - Corner;
            const FVector In = Incoming.GetSafeNormal();
            const FVector Out = Outgoing.GetSafeNormal();
            const double Cos = FMath::Clamp(In | Out, -1.0, 1.0);
            const double Turn = FMath::Acos(Cos);
            const FVector Side = (Out - In * Cos).GetSafeNormal();
            const bool bHallwayEnd = bHasHallTurn && Index == Hall;
            // Even with no wall mesh, don't start cutting across the hall until
            // the character can pass through its mouth with shoulder clearance.
            const double MaxTrim = bHallwayEnd ? FMath::Min(Door.Width * 0.50, 52.0 * UnitsPerCentimeter)
                                               : 68.0 * UnitsPerCentimeter;
            double Trim = FMath::Min3(MaxTrim, Incoming.Size() * 0.45, Outgoing.Size() * 0.45);
            bool bRounded = false;
            const int32 Chords = FMath::Max(4, FMath::CeilToInt32(FMath::RadiansToDegrees(Turn) / 5.0));
            // Try a smaller radius before falling back to the safe visibility vertex.
            for (; Trim > 2.0 * UnitsPerCentimeter && Cos < 0.9999 && !Side.IsNearlyZero(); Trim *= 0.65)
            {
                const double Radius = Trim / FMath::Tan(Turn * 0.5);
                const FVector ArcStart = Corner - In * Trim;
                const FVector ArcEnd = Corner + Out * Trim;
                TArray<FVector, TInlineAllocator<37>> Arc{ArcStart};
                bool bClear = OnRoomSide(ArcStart) && ClearSegment(WalkingPoints.Last(), ArcStart);
                for (int32 Chord = 1; bClear && Chord <= Chords; ++Chord)
                {
                    const double Theta = Turn * Chord / Chords;
                    const FVector Point = Chord == Chords ? ArcEnd : ArcStart
                        + (In * FMath::Sin(Theta) + Side * (1.0 - FMath::Cos(Theta))) * Radius;
                    bClear = OnRoomSide(Point) && ClearSegment(Arc.Last(), Point);
                    Arc.Add(Point);
                }
                if (!bClear || !ClearSegment(ArcEnd, Controls[Index + 1])) { continue; }
                Append(ArcStart);
                const double Begin = Length;
                for (int32 Chord = 1; Chord <= Chords; ++Chord) { Append(Arc[Chord]); }
                Bends.Add(FBend{Begin, Length, Radius / UnitsPerCentimeter});
                bRounded = true;
                break;
            }
            if (!bRounded)
            {
                Append(Corner);
                if (Cos < 0.98) { Bends.Add(FBend{Length, Length, 0.0}); }
            }
        }
        Append(Points.Last());
        if (Points.Last().Equals(ClosingPosition)) { ThresholdDistance = Length; }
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

double FPillowStarsEntrancePath::CornerSpeed(double Travel, double Unit, double Cruise, double Acceleration) const
{
    // Budget 94 degrees/s for the body (the rig can turn at 115). Apply the
    // braking envelope before entry and accelerate only after clearing the arc.
    double SpeedSquared = FMath::Square(Cruise);
    for (const FBend& Bend : Bends)
    {
        if ((Travel < ThresholdDistance) != (Bend.Start < ThresholdDistance)) { continue; }
        const double GapCm = FMath::Max3(Bend.Start - Travel, Travel - Bend.End, 0.0) / Unit;
        const double Limit = FMath::Max(20.0, FMath::DegreesToRadians(94.0) * Bend.RadiusCm);
        SpeedSquared = FMath::Min(SpeedSquared, FMath::Square(Limit) + 2.0 * Acceleration * GapCm);
    }
    return FMath::Sqrt(SpeedSquared);
}

double FPillowStarsEntrancePath::ViewerDistance(double Travel, double Horizon, const FVector& Viewer, double Clearance) const
{
    // Intersect the upcoming part of the actual route with the player's
    // clearance circle. A close player behind us must not block a step away.
    const TArray<FVector>& Route = WalkingPoints.IsEmpty() ? Points : WalkingPoints;
    double Along = 0.0;
    for (int32 Index = 1; Index < Route.Num() && Along < Travel + Horizon; ++Index)
    {
        const FVector Delta = Route[Index] - Route[Index - 1];
        const double Segment = Delta.Size();
        const double Begin = FMath::Max(0.0, Travel - Along);
        Along += Segment;
        if (Segment <= Begin || Segment <= UE_SMALL_NUMBER) { continue; }
        const FVector Direction = Delta / Segment;
        const FVector Offset = Viewer - Route[Index - 1] - Direction * Begin;
        const double Toward = Offset | Direction;
        if (Toward <= 0.0) { continue; }
        const double Discriminant = FMath::Square(Clearance) - (Offset.SizeSquared2D() - FMath::Square(Toward));
        if (Discriminant <= 0.0) { continue; }
        const double Hit = Begin + FMath::Max(0.0, Toward - FMath::Sqrt(Discriminant));
        if (Hit <= Segment)
        {
            return FMath::Clamp(Along - Segment + Hit - Travel, 0.0, Horizon);
        }
    }
    return Horizon;
}

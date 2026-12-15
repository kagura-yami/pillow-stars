#include "PillowStarsGuestWalk.h"

#include "PillowStarsCompanion.h"
#include "PillowStarsMotionLibrary.h"

namespace
{
// Forward from the safe stand at the bed edge, then to the side in cm.
// The entire segment between any two stops leaves the seated companion's
// legs and the final approach to the seat free.
const FVector2D GuestStops[] = {
    {12.0, 72.0}, {84.0, 95.0}, {20.0, 143.0}, {97.0, 67.0}, {10.0, 111.0}, {61.0, 132.0}};
constexpr double GuestStepSeconds = 0.46;
constexpr double GuestCruise = 74.0;
constexpr double GuestAcceleration = 134.0;

FVector GuestStation(const FTransform& Stand, int32 Index, double Side, double Unit)
{
    const FVector2D Offset = GuestStops[Index];
    return Stand.TransformPositionNoScale(FVector(Offset.X, Side * Offset.Y, 0.0) * Unit);
}

bool GuestRouteClear(const FVector& Start, const FVector& End, const FVector& Viewer,
    const FPillowStarsBedOccluder& Bed, TConstArrayView<FPillowStarsBedOccluder> Obstacles, double Unit)
{
    const double Radius = PillowStarsDoorway::ArrivalViewerClearanceCm * Unit;
    if (FVector::DistSquared2D(Start, Viewer) < FMath::Square(Radius)
        || PillowStarsDoorway::IsViewerBlockingStep(Start, End, Viewer, Radius))
    {
        return false;
    }

    const auto Blocks = [&](const FPillowStarsBedOccluder& Box)
    {
        if (!Box.IsValid()) { return false; }
        const FVector X = Box.Outward.GetSafeNormal();
        const FVector Z = Box.Up.GetSafeNormal();
        const FVector Y = Z.Cross(X);
        const auto Local = [&](const FVector& Point)
        {
            const FVector D = Point - Box.Center;
            return FVector(D | X, D | Y, D | Z);
        };
        // Sweep the full upright body (5–175 cm above the floor) in box
        // space, including the corners of rotated furniture between stops.
        const auto Pad = [Unit](double Vertical)
        {
            return Unit * (85.0 * FMath::Abs(Vertical) + 27.0 * FMath::Sqrt(FMath::Max(0.0, 1.0 - Vertical * Vertical)));
        };
        const FVector Extent = Box.HalfExtents + FVector(Pad(X.Z), Pad(Y.Z), Pad(Z.Z));
        const FVector Center = FVector::UpVector * (90.0 * Unit);
        const FVector A = Local(Start + Center);
        const FVector B = Local(End + Center);
        if (FMath::LineBoxIntersection(FBox(-Extent, Extent), A, B, B - A)) { return true; }

        // Avoid placing a visible companion on the other side of a wall.
        const FVector Eye = Local(Viewer);
        const FVector Head = Local(End + FVector::UpVector * (137.0 * Unit));
        return FMath::LineBoxIntersection(FBox(-Box.HalfExtents, Box.HalfExtents), Eye, Head, Head - Eye);
    };
    if (Blocks(Bed)) { return false; }
    for (const FPillowStarsBedOccluder& Box : Obstacles)
    {
        if (Blocks(Box)) { return false; }
    }
    return true;
}
}

bool FPillowGuestWalk::Place(UPillowStarsCompanion& Guest, const FTransform& Seat, double FloorZ,
    const FPillowStarsBedOccluder& Bed, TConstArrayView<FPillowStarsBedOccluder> Obstacles,
    const FVector& Viewer, double Unit)
{
    if (!Seat.IsValid() || !FMath::IsFinite(FloorZ) || !FMath::IsFinite(Unit)
        || Unit <= UE_SMALL_NUMBER || Viewer.ContainsNaN()) { return false; }
    const FVector Forward = Seat.GetUnitAxis(EAxis::X).GetSafeNormal2D();
    if (Forward.IsNearlyZero()) { return false; }
    FVector Origin = FPillowStarsEntrancePath::BedsideStand(Seat.GetLocation(), Forward, Bed, Unit);
    Origin.Z = FloorZ;
    const FTransform Anchor(Forward.Rotation(), Origin);
    const FVector ToSeat = (Seat.GetLocation() - Viewer).GetSafeNormal2D();
    double Best = TNumericLimits<double>::Max();
    FPillowGuestWalk Choice;
    for (double Sign : {1.0, -1.0})
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(GuestStops); ++Index)
        {
            const FVector Point = GuestStation(Anchor, Index, Sign, Unit);
            if (!GuestRouteClear(Point, Point, Viewer, Bed, Obstacles, Unit)) { continue; }
            // Keep both silhouettes in view. At two metres, seek ~26 degrees
            // of separation with the visitor slightly nearer than the seat.
            const FVector ToPoint = (Point - Viewer).GetSafeNormal2D();
            const double Score = FMath::Abs((ToPoint | ToSeat) - 0.90) * 300.0
                + FMath::Abs(FVector::Dist2D(Point, Viewer) / Unit - 170.0) * 0.22 + Index * 4.0;
            if (Score >= Best) { continue; }
            Best = Score;
            const FVector TowardBed = (Seat.GetLocation() - Point).GetSafeNormal2D();
            const FVector Heading = (TowardBed - ToPoint).GetSafeNormal2D(UE_SMALL_NUMBER, Forward);
            Choice.Floor = FTransform(Heading.Rotation(), Point);
            Choice.Station = Index;
            Choice.Side = Sign;
        }
    }
    if (Choice.Station == INDEX_NONE || !Guest.BeginDoorEntrance(Choice.Floor, Bed)) { return false; }
    Guest.FinishEntranceStanding();
    Choice.Stand = Anchor;
    Choice.Mattress = Bed;
    Choice.UnitsPerCm = Unit;
    Choice.RouteRandom.GenerateNewSeed();
    *this = MoveTemp(Choice);
    return true;
}

bool FPillowGuestWalk::TryStroll(UPillowStarsCompanion& Guest, const FVector& Viewer,
    TConstArrayView<FPillowStarsBedOccluder> Obstacles)
{
    if (IsMoving() || Station == INDEX_NONE || !Guest.IsStanding() || Viewer.ContainsNaN()) { return false; }
    const FVector Start = Floor.GetLocation();
    int32 Target = INDEX_NONE;
    // Vary the destination without ever doubling straight back when another
    // destination is reachable. The choice is made once, never per frame.
    const int32 First = RouteRandom.RandHelper(UE_ARRAY_COUNT(GuestStops));
    for (int32 N = 0; N < UE_ARRAY_COUNT(GuestStops); ++N)
    {
        const int32 Index = (First + N) % UE_ARRAY_COUNT(GuestStops);
        const FVector Point = GuestStation(Stand, Index, Side, UnitsPerCm);
        const double Distance = FVector::Dist2D(Start, Point) / UnitsPerCm;
        if (Distance < 58.0 || Distance > 132.0
            || !GuestRouteClear(Start, Point, Viewer, Mattress, Obstacles, UnitsPerCm)) { continue; }
        Target = Index;
        if (Target != Previous) { break; }
    }
    if (Target == INDEX_NONE || !Guest.BeginGuestWalk()) { return false; }
    Previous = Station;
    Station = Target;
    const FVector Goal = GuestStation(Stand, Target, Side, UnitsPerCm);
    Path.Points = {Start, Goal};
    Path.Length = FVector::Dist2D(Start, Goal);
    Travel = Speed = 0.0;
    StartTurn(Goal - Start, EPhase::Align);
    return true;
}

void FPillowGuestWalk::Face(const FVector& WorldPoint)
{
    if (IsMoving() || Station == INDEX_NONE || WorldPoint.ContainsNaN()) { return; }
    const FVector Look = WorldPoint - Floor.GetLocation();
    if (Look.SizeSquared2D() > UE_SMALL_NUMBER) { StartTurn(Look, EPhase::Face); }
}

void FPillowGuestWalk::StartTurn(const FVector& Direction, EPhase Action)
{
    TurnFrom = Floor.Rotator().Yaw;
    TurnAngle = FMath::FindDeltaAngleDegrees(TurnFrom, Direction.Rotation().Yaw);
    TurnTime = 0.0;
    TurnSteps = FMath::CeilToInt32(FMath::Abs(TurnAngle) / 36.0);
    bStopping = false;
    Phase = FMath::Abs(TurnAngle) < 8.0 ? (Action == EPhase::Align ? EPhase::Walk : EPhase::Idle) : Action;
}

bool FPillowGuestWalk::AdvanceTurn(UPillowStarsCompanion& Guest, double Seconds)
{
    // Land the lifted shoe even if the player steps close during a turn.
    const double End = bStopping ? FMath::CeilToDouble(TurnTime / GuestStepSeconds) : TurnSteps;
    if (End <= 0.0) { return true; }
    TurnTime = FMath::Min(TurnTime + Seconds, End * GuestStepSeconds);
    const double Progress = FMath::Min(TurnTime / GuestStepSeconds, End - 0.00001);
    const double Whole = FMath::FloorToDouble(Progress);
    const double Body = Whole + FMath::CubicInterp(0.0, Whole > 0.0 ? 0.94 : 0.0,
        1.0, Whole + 1.0 < End ? 0.94 : 0.0, Progress - Whole);
    const double Angle = TurnAngle / TurnSteps;
    Floor.SetRotation(FRotator(0.0, TurnFrom + Angle * Body, 0.0).Quaternion());
    const FTransform Landing(FRotator(0.0, TurnFrom + Angle * FMath::Min(Whole + 1.32, End), 0.0), Floor.GetLocation());
    Footfall = Guest.SetDoorEntranceFrame(Floor, Progress, 0.40, 0.0, 0.0, {}, true, Landing, false, Angle * (End - Body));
    if (TurnTime < End * GuestStepSeconds) { return false; }
    Guest.SetDoorEntranceFrame(Floor, 0.0, 0.0, 0.0, 0.0);
    Floor.SetRotation(Guest.GetComponentQuat());
    return true;
}

void FPillowGuestWalk::Advance(UPillowStarsCompanion& Guest, float Step, const FVector& Viewer, bool bQuiet)
{
    Footfall.Reset();
    if (!IsMoving() || !FMath::IsFinite(Step) || Step <= 0.0f || Viewer.ContainsNaN()) { return; }
    const double Seconds = FMath::Min(Step, 0.05f);
    const double Clearance = PillowStarsDoorway::ArrivalViewerClearanceCm * UnitsPerCm;
    bStopping |= bQuiet || FVector::DistSquared2D(Viewer, Floor.GetLocation()) < FMath::Square(Clearance);
    if (Phase == EPhase::Pause)
    {
        // Let the last step settle before opening the stance toward the room.
        if (bStopping) { Phase = EPhase::Idle; return; }
        TurnTime += Seconds;
        if (TurnTime >= 0.78)
        {
            const FVector Across = (Stand.GetLocation() - Floor.GetLocation()).GetSafeNormal2D();
            const FVector IntoRoom = (Viewer - Floor.GetLocation()).GetSafeNormal2D();
            StartTurn(IntoRoom + 0.74 * Across, EPhase::Face);
        }
        return;
    }
    if (Phase != EPhase::Walk)
    {
        if (!AdvanceTurn(Guest, Seconds)) { return; }
        if (Phase == EPhase::Align && !bStopping) { Phase = EPhase::Walk; }
        else
        {
            if (Phase == EPhase::Align) { Guest.FinishEntranceStanding(); }
            Phase = EPhase::Idle;
        }
        return;
    }

    const double Remaining = Path.Length - Travel;
    const double Gap = Path.ViewerDistance(Travel, Remaining, Viewer, Clearance);
    const double Open = Gap < Remaining ? FMath::Max(0.0, Gap - UnitsPerCm) : Remaining;
    const double Desired = bStopping ? 0.0 : PillowMotion::BrakingSpeed(Open / UnitsPerCm, GuestCruise);
    Speed = FMath::FInterpConstantTo(Speed, Desired, Seconds, GuestAcceleration);
    const double Next = Travel + FMath::Min(Open, Speed * UnitsPerCm * Seconds);
    FVector Direction;
    const FVector Point = Path.Sample(Next, Direction);
    if (Next > Travel && !PillowStarsDoorway::IsViewerBlockingStep(Floor.GetLocation(), Point, Viewer, Clearance))
    {
        Travel = Next;
        Floor = FTransform(FMath::RInterpConstantTo(Floor.Rotator(), Direction.Rotation(), Seconds, 100.0), Point);
    }
    else { Speed = 0.0; }
    if (Travel > 0.0) { Footfall = Guest.SetDoorWalkFrame(Floor, Travel / UnitsPerCm, Speed / GuestCruise); }
    if (Speed <= UE_SMALL_NUMBER || Travel >= Path.Length - UE_SMALL_NUMBER)
    {
        Guest.FinishEntranceStanding();
        Phase = !bStopping && Travel >= Path.Length - UE_SMALL_NUMBER ? EPhase::Pause : EPhase::Idle;
        TurnTime = 0.0;
    }
}

void FPillowGuestWalk::Rebase(const FTransform& Delta)
{
    if (Station == INDEX_NONE || !Delta.IsValid() || Delta.GetScale3D().X <= UE_SMALL_NUMBER) { return; }
    Floor *= Delta;
    Stand *= Delta;
    Mattress.Rebase(Delta);
    Path.Rebase(Delta);
    Travel *= Delta.GetScale3D().X;
    UnitsPerCm *= Delta.GetScale3D().X;
    TurnFrom += Delta.Rotator().Yaw;
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDRoads.h"
#include "RANDCity.h"

namespace
{
	/** As Scripts/roads.py writes them: centimetres round the middle of the town, x east, y south. */
	struct FTownPoint { float X, Y; };
	struct FTownRoad { int16 A, B; int16 First, Num; uint8 Kind; bool bOneWay; int16 Name; };
#include "RANDRoadsData.inl"

	/** The same widths and lanes as Scripts/town_plan.py, which draws the tar and paints the lines. */
	struct FKindInfo { double Half, Lane; float Speed; int32 Lanes; double LaneWide; };
	const FKindInfo& KindInfo(ERANDRoad Kind)
	{
		static const FKindInfo Table[] = { { 540.0, 0.0, 500.0f, 1, 0.0 }, { 470.0, 225.0, 900.0f, 1, 0.0 }, { 620.0, 290.0, 1200.0f, 1, 0.0 }, { 980.0, 600.0, 1500.0f, 2, 360.0 }, { 1450.0, 1025.0, 3100.0f, 3, 370.0 } };
		return Table[static_cast<int32>(Kind)];
	}
}

FVector2D FRANDRoads::Middle(ERANDTown Town)
{
	switch (Town)
	{
	case ERANDTown::Sandton: return FVector2D(30000.0, -272000.0);
	case ERANDTown::Centurion: return FVector2D(120000.0, -612000.0);
	default: return FVector2D(0.0, 600.0);
	}
}

FVector2D FRANDRoads::Reach(ERANDTown Town)
{
	switch (Town)
	{
	case ERANDTown::Sandton: return FVector2D(83000.0, 74000.0);
	case ERANDTown::Centurion: return FVector2D(88000.0, 97000.0);
	default: return FVector2D(48500.0, 48500.0);
	}
}

ERANDTown FRANDRoads::TownAt(const FVector2D& P)
{
	for (const ERANDTown Town : { ERANDTown::Joburg, ERANDTown::Sandton, ERANDTown::Centurion })
	{
		const FVector2D Off = (P - Middle(Town)).GetAbs(), Far = Reach(Town);
		if (Off.X < Far.X && Off.Y < Far.Y) return Town;
	}
	return ERANDTown::Highway;
}

const FRANDRoads& FRANDRoads::Get()
{
	static const FRANDRoads All;
	return All;
}

int32 FRANDRoads::AddJunction(const FVector2D& At, double Join)
{
	for (int32 i = 0; i < Junctions.Num(); ++i) if (Junctions[i].At.Equals(At, Join)) return i;
	FRANDJunction& New = Junctions.AddDefaulted_GetRef();
	New.At = At;
	return Junctions.Num() - 1;
}

int32 FRANDRoads::AddRoad(int32 A, int32 B, const TArray<FVector2D>& Line, const FString& Name, ERANDRoad Kind, bool bOneWay)
{
	const int32 Id = Roads.Num();
	FRANDRoad& R = Roads.AddDefaulted_GetRef();
	R.A = A;
	R.B = B;
	R.Line = Line;
	R.Line[0] = Junctions[A].At;
	R.Line.Last() = Junctions[B].At;
	R.Name = Name == TEXT("Unnamed road") ? FString(TEXT("the side road")) : Name;
	R.Kind = Kind;
	R.bOneWay = bOneWay;
	const FKindInfo& Info = KindInfo(Kind);
	R.Half = Info.Half;
	R.Lane = Info.Lane;
	R.Speed = Info.Speed;
	R.Lanes = Info.Lanes;
	R.LaneWide = Info.LaneWide;
	R.Along.Add(0.0);
	for (int32 i = 1; i < R.Line.Num(); ++i) R.Along.Add(R.Along.Last() + FVector2D::Distance(R.Line[i - 1], R.Line[i]));
	R.Length = R.Along.Last();
	Junctions[A].Roads.Add(Id);
	if (B != A) Junctions[B].Roads.Add(Id);
	return Id;
}

FRANDRoads::FRANDRoads()
{
	// The old town: straight, sixteen metres wide, and the drive of the estate.
	using namespace RANDStreets;
	for (const bool bAcross : { true, false }) for (int32 i = 0; i < N; ++i) for (int32 j = 0; j < N; ++j)
	{
		if (!URANDCity::HasPiece(bAcross, i, j)) continue;
		const FVector2D P(X[i], Y[j]), Q(bAcross ? X[i + 1] : X[i], bAcross ? Y[j] : Y[j + 1]);
		const int32 Id = AddRoad(AddJunction(P), AddJunction(Q), { P, Q }, URANDCity::StreetName(bAcross, bAcross ? j : i), ERANDRoad::Street, false);
		Roads[Id].Half = RoadWidth * 0.5;
		Roads[Id].Lane = 330.0;
		Roads[Id].Speed = 1100.0f;
	}
	for (int32 i = 0; i < N; ++i) for (int32 j = 0; j < N; ++j)
	{
		if (!URANDCity::HasCrossing(i, j)) continue;
		FRANDJunction& Here = Junctions[AddJunction(FVector2D(X[i], Y[j]))];
		Here.bRobots = URANDCity::HasRobots(i, j);
		Here.Offset = URANDCity::SignalOffset(i, j);
	}
	// Up to the house, from a crossing on Marshall Street.
	{
		const FVector2D Foot(DriveX, DriveStart), Top(DriveX, DriveEnd);
		AddRoad(AddJunction(Foot), AddJunction(Top), { Foot, Top }, TEXT("the drive of Highveld House"), ERANDRoad::Drive, false);
	}
	const int32 OldTown = Junctions.Num(), OldRoads = Roads.Num();

	// The two real ones.
	const auto Town = [this](ERANDTown Which, TConstArrayView<FTownPoint> Points, TConstArrayView<FTownPoint> Bends, TConstArrayView<FTownRoad> Table)
	{
		const FVector2D At = Middle(Which);
		TArray<int32> Ids;
		for (const FTownPoint& P : Points) Ids.Add(AddJunction(At + FVector2D(P.X, P.Y)));
		for (const FTownRoad& R : Table)
		{
			TArray<FVector2D> Line;
			for (int32 i = 0; i < R.Num; ++i) Line.Add(At + FVector2D(Bends[R.First + i].X, Bends[R.First + i].Y));
			AddRoad(Ids[R.A], Ids[R.B], Line, RoadNames[R.Name], static_cast<ERANDRoad>(R.Kind), R.bOneWay);
		}
	};
	Town(ERANDTown::Sandton, SandtonPoints, SandtonBends, SandtonRoads);
	Town(ERANDTown::Centurion, CenturionPoints, CenturionBends, CenturionRoads);

	// And the highway that joins them, end to end with the streets it comes from.
	for (const FHighwayBit& Bit : HighwayRoads)
	{
		TArray<FVector2D> Line;
		for (int32 i = 0; i < Bit.Num; ++i) Line.Add(FVector2D(HighwayBends[Bit.First + i].X, HighwayBends[Bit.First + i].Y));
		AddRoad(AddJunction(Line[0], 60.0), AddJunction(Line.Last(), 60.0), Line, Bit.Name, static_cast<ERANDRoad>(Bit.Kind), false);
	}

	// Where people stop: clear of the widest street they have to cross, and further back the sharper it comes in.
	for (int32 Id = OldRoads; Id < Roads.Num(); ++Id) for (const bool bAtA : { true, false })
	{
		FRANDRoad& R = Roads[Id];
		const int32 J = bAtA ? R.A : R.B;
		const FVector2D Mine = WayOut(Id, J);
		double Most = 300.0;
		for (const int32 O : Junctions[J].Roads)
		{
			if (O == Id) continue;
			const FVector2D His = WayOut(O, J);
			const double Along = Mine | His, Over = FMath::Abs(Mine.X * His.Y - Mine.Y * His.X);
			if (Over > 0.3 && Along > -0.9) Most = FMath::Max(Most, (Roads[O].Half + R.Half * Along) / Over);
		}
		(bAtA ? R.StopA : R.StopB) = FMath::Min3(Most + 120.0, 2600.0, 0.42 * R.Length);
	}

	for (int32 i = OldTown; i < Junctions.Num(); ++i)
	{
		FRANDJunction& Here = Junctions[i];
		double Widest = 0.0;
		int32 Big = 0;
		for (const int32 R : Here.Roads)
		{
			Widest = FMath::Max(Widest, Roads[R].Half);
			Big += Roads[R].Kind >= ERANDRoad::Street;
		}
		Here.Half = Widest + 60.0;
		Here.bRobots = Here.Roads.Num() > 2 && Big > 1;
		// The widest road that comes in sets the pattern.
		for (const int32 R : Here.Roads) if (Roads[R].Half == Widest) { Here.Turn = static_cast<float>(FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(WayOut(R, i).Y, WayOut(R, i).X)) + 360.0, 90.0)); break; }
		Here.Offset = FMath::Frac(static_cast<float>((Here.At.X + Here.At.Y) / 31200.0));
		// Real streets meet at any angle, so the pairs go by street. Scripts/town_plan.py sets the robots by the same rule.
		for (const int32 R : Here.Roads) if (Roads[R].Kind != ERANDRoad::Highway && (Here.FirstA == INDEX_NONE || Roads[R].Half > Roads[Here.FirstA].Half)) Here.FirstA = R;
		double Straight = -0.75;
		for (const int32 R : Here.Roads)
		{
			if (R == Here.FirstA || Here.FirstA == INDEX_NONE || Roads[R].Kind == ERANDRoad::Highway) continue;
			const double Dot = WayOut(R, i) | WayOut(Here.FirstA, i);
			if (Dot < Straight) { Straight = Dot; Here.FirstB = R; }
		}
	}
	Finish();
}

void FRANDRoads::Finish()
{
	for (int32 r = 0; r < Roads.Num(); ++r) for (int32 i = 0; i + 1 < Roads[r].Line.Num(); ++i)
	{
		const FVector2D A = Roads[r].Line[i], B = Roads[r].Line[i + 1];
		const int32 Steps = FMath::CeilToInt32(FVector2D::Distance(A, B) / (Cell * 0.4)) + 1;
		for (int32 k = 0; k <= Steps; ++k)
		{
			const FVector2D P = FMath::Lerp(A, B, static_cast<double>(k) / Steps);
			Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(P.X / Cell), FMath::FloorToInt32(P.Y / Cell))).AddUnique(FIntPoint(r, i));
		}
	}
}

int32 FRANDRoads::Nearest(const FVector2D& From, FVector2D* OutOn, double* OutAlong, double Within) const
{
	const FIntPoint Mid(FMath::FloorToInt32(From.X / Cell), FMath::FloorToInt32(From.Y / Cell));
	int32 Best = INDEX_NONE;
	double Least = Within * Within;
	for (int32 Ring = 0; Ring < 60; ++Ring)
	{
		// Nothing in a ring further out can be nearer than what has been found.
		if (Ring > 1 && FMath::Square((Ring - 1) * Cell) > Least) break;
		for (int32 x = -Ring; x <= Ring; ++x) for (int32 y = -Ring; y <= Ring; ++y)
		{
			if (FMath::Max(FMath::Abs(x), FMath::Abs(y)) != Ring) continue;
			const TArray<FIntPoint>* Here = Squares.Find(Mid + FIntPoint(x, y));
			if (!Here) continue;
			for (const FIntPoint& Bit : *Here)
			{
				const FRANDRoad& R = Roads[Bit.X];
				const FVector2D On = FMath::ClosestPointOnSegment2D(From, R.Line[Bit.Y], R.Line[Bit.Y + 1]);
				const double D = FVector2D::DistSquared(On, From);
				if (D >= Least) continue;
				Least = D;
				Best = Bit.X;
				if (OutOn) *OutOn = On;
				if (OutAlong) *OutAlong = R.Along[Bit.Y] + FVector2D::Distance(R.Line[Bit.Y], On);
			}
		}
	}
	return Best;
}

FVector2D FRANDRoads::PointAt(int32 Road, double Along, FVector2D* OutWay) const
{
	const FRANDRoad& R = Roads[Road];
	Along = FMath::Clamp(Along, 0.0, R.Length);
	int32 i = 0;
	while (i + 2 < R.Line.Num() && Along > R.Along[i + 1]) ++i;
	const FVector2D Way = (R.Line[i + 1] - R.Line[i]).GetSafeNormal();
	if (OutWay) *OutWay = Way;
	return R.Line[i] + Way * (Along - R.Along[i]);
}

FVector2D FRANDRoads::WayOut(int32 Road, int32 Junction) const
{
	const FRANDRoad& R = Roads[Road];
	return R.A == Junction ? (R.Line[1] - R.Line[0]).GetSafeNormal() : (R.Line[R.Line.Num() - 2] - R.Line.Last()).GetSafeNormal();
}

void FRANDRoads::Near(const FVector2D& From, double Within, TArray<int32>& Out) const
{
	Out.Reset();
	const FIntPoint Low(FMath::FloorToInt32((From.X - Within) / Cell), FMath::FloorToInt32((From.Y - Within) / Cell)), High(FMath::FloorToInt32((From.X + Within) / Cell), FMath::FloorToInt32((From.Y + Within) / Cell));
	for (int32 x = Low.X; x <= High.X; ++x) for (int32 y = Low.Y; y <= High.Y; ++y)
	{
		const TArray<FIntPoint>* Here = Squares.Find(FIntPoint(x, y));
		if (!Here) continue;
		for (const FIntPoint& Bit : *Here)
		{
			const FRANDRoad& R = Roads[Bit.X];
			if (!Out.Contains(Bit.X) && FVector2D::DistSquared(FMath::ClosestPointOnSegment2D(From, R.Line[Bit.Y], R.Line[Bit.Y + 1]), From) < Within * Within) Out.Add(Bit.X);
		}
	}
}

int32 FRANDRoads::Running(const FVector2D& On, const FVector2D& Way) const
{
	TArray<int32> Here;
	Near(On, 500.0, Here);
	int32 Best = INDEX_NONE;
	double Most = -1.0;
	for (const int32 Id : Here)
	{
		const FRANDRoad& R = Roads[Id];
		double Least = 1.0e12, Fit = 0.0;
		for (int32 i = 0; i + 1 < R.Line.Num(); ++i)
		{
			const double D = FVector2D::DistSquared(FMath::ClosestPointOnSegment2D(On, R.Line[i], R.Line[i + 1]), On);
			if (D < Least) { Least = D; Fit = FMath::Abs((R.Line[i + 1] - R.Line[i]).GetSafeNormal() | Way) - FMath::Sqrt(D) / 4000.0; }
		}
		if (Fit > Most) { Most = Fit; Best = Id; }
	}
	return Best != INDEX_NONE ? Best : Nearest(On);
}

TArray<FVector2D> FRANDRoads::Plan(const FVector2D& From, const FVector2D& To, const FVector2D& Facing) const
{
	const bool bWheels = !Facing.IsNearlyZero();
	// Behind the garden walls there is no way but the drive, however near the street outside is.
	const auto Start = [this](const FVector2D& P, FVector2D& On, double& Along)
	{
		if (!URANDCity::InGarden(P)) return Nearest(P, &On, &Along);
		const int32 Drive = Roads.IndexOfByPredicate([](const FRANDRoad& R) { return R.Kind == ERANDRoad::Drive; });
		On = FMath::ClosestPointOnSegment2D(P, Roads[Drive].Line[0], Roads[Drive].Line.Last());
		Along = FVector2D::Distance(On, Roads[Drive].Line[0]);
		return Drive;
	};
	FVector2D Out, In;
	double OutAt = 0.0, InAt = 0.0;
	const int32 First = Start(From, Out, OutAt), Last = Start(To, In, InAt);
	if (First == INDEX_NONE || Last == INDEX_NONE || Out.Equals(In, 1.0)) return { From, To };

	struct FOpen { double Cost; int32 At; bool operator<(const FOpen& O) const { return Cost < O.Cost; } };
	TArray<double> Cost;
	TArray<int32> By, Before; // the road he came by, and the junction before
	Cost.Init(DBL_MAX, Junctions.Num());
	By.Init(INDEX_NONE, Junctions.Num());
	Before.Init(INDEX_NONE, Junctions.Num());
	TArray<FOpen> Open;
	const auto Reach = [&](int32 J, double C, int32 Road, int32 Prev)
	{
		if (C >= Cost[J]) return;
		Cost[J] = C;
		By[J] = Road;
		Before[J] = Prev;
		Open.HeapPush({ C, J });
	};
	const FRANDRoad& S = Roads[First];
	const FRANDRoad& E = Roads[Last];
	// Rather round the block than round in the road.
	const auto Turning = [&](double Sign) { FVector2D Way; PointAt(First, OutAt, &Way); return bWheels && ((Way * Sign) | Facing) < -0.5 ? 4000.0 : 0.0; };
	int32 Corner = NearestJunction(From, 1500.0);
	if (Corner != INDEX_NONE && FVector2D::Distance(Junctions[Corner].At, From) >= Junctions[Corner].Half + 240.0) Corner = INDEX_NONE; // near it, not on it
	if (Corner != INDEX_NONE)
	{
		// On a crossing every street that meets there is open to him, whichever kerb he is nearer.
		Reach(Corner, 0.0, INDEX_NONE, INDEX_NONE);
	}
	else
	{
		Reach(S.B, S.Length - OutAt + Turning(1.0), First, INDEX_NONE);
		if (!S.bOneWay || !bWheels) Reach(S.A, OutAt + Turning(-1.0), First, INDEX_NONE);
	}
	double Best = DBL_MAX;
	int32 End = INDEX_NONE; // the junction he comes to the last road from; none: he never leaves the first
	const bool bAhead = InAt >= OutAt;
	if (First == Last && Corner == INDEX_NONE && (bAhead || !S.bOneWay || !bWheels)) Best = FMath::Abs(InAt - OutAt) + Turning(bAhead ? 1.0 : -1.0);
	while (Open.Num() > 0)
	{
		FOpen Now;
		Open.HeapPop(Now, EAllowShrinking::No);
		if (Now.Cost > Cost[Now.At]) continue;
		if (Now.Cost >= Best) break;
		if (Now.At == E.A && Now.Cost + InAt < Best) { Best = Now.Cost + InAt; End = Now.At; }
		if (Now.At == E.B && (!E.bOneWay || !bWheels) && Now.Cost + E.Length - InAt < Best) { Best = Now.Cost + E.Length - InAt; End = Now.At; }
		for (const int32 Id : Junctions[Now.At].Roads)
		{
			if (!bWheels || CanEnter(Id, Now.At)) Reach(Other(Id, Now.At), Now.Cost + Roads[Id].Length, Id, Now.At);
		}
	}
	// The bends of a road between two distances along it, in the order he meets them.
	const auto Bends = [this](TArray<FVector2D>& Into, int32 Id, double A, double B)
	{
		const FRANDRoad& R = Roads[Id];
		if (A <= B) { for (int32 i = 0; i < R.Line.Num(); ++i) if (R.Along[i] > A + 1.0 && R.Along[i] < B - 1.0) Into.Add(R.Line[i]); }
		else for (int32 i = R.Line.Num() - 1; i >= 0; --i) if (R.Along[i] < A - 1.0 && R.Along[i] > B + 1.0) Into.Add(R.Line[i]);
	};
	TArray<FVector2D> Way;
	if (End == INDEX_NONE)
	{
		// No legal way out, as at the end of a one-way street: then the way everybody would take.
		if (Best == DBL_MAX) return bWheels ? Plan(From, To, FVector2D::ZeroVector) : TArray<FVector2D>{ From, To };
		Way.Add(Out);
		Bends(Way, First, OutAt, InAt);
	}
	else
	{
		TArray<int32> Corners;
		for (int32 J = End; J != INDEX_NONE; J = Before[J]) Corners.Insert(J, 0);
		if (By[Corners[0]] != INDEX_NONE)
		{
			Way.Add(Out);
			Bends(Way, First, OutAt, Corners[0] == S.B ? S.Length : 0.0);
		}
		for (int32 i = 0; i < Corners.Num(); ++i)
		{
			Way.Add(Junctions[Corners[i]].At);
			if (i + 1 < Corners.Num()) Bends(Way, By[Corners[i + 1]], Roads[By[Corners[i + 1]]].A == Corners[i] ? 0.0 : Roads[By[Corners[i + 1]]].Length, Roads[By[Corners[i + 1]]].A == Corners[i] ? Roads[By[Corners[i + 1]]].Length : 0.0);
		}
		Bends(Way, Last, End == E.A ? 0.0 : E.Length, InAt);
	}
	Way.Add(In);
	// What he goes straight over is not a corner.
	for (int32 i = Way.Num() - 2; i > 0; --i)
	{
		const FVector2D A = (Way[i] - Way[i - 1]).GetSafeNormal(), B = (Way[i + 1] - Way[i]).GetSafeNormal();
		if (A.IsNearlyZero() || B.IsNearlyZero() || (A | B) > 0.9998) Way.RemoveAt(i);
	}
	Way.Insert(From, 0);
	Way.Add(To);
	return Way;
}

bool FRANDRoads::IsFirstPair(int32 Junction, int32 Road) const
{
	const FRANDJunction& Here = Junctions[Junction];
	if (Here.FirstA != INDEX_NONE)
	{
		return Road == Here.FirstA || Road == Here.FirstB || (Roads[Road].Kind == ERANDRoad::Highway && FMath::Abs(WayOut(Road, Junction) | WayOut(Here.FirstA, Junction)) > 0.75);
	}
	const FVector2D Way = WayOut(Road, Junction).GetRotated(-Junctions[Junction].Turn);
	return FMath::Abs(Way.X) > FMath::Abs(Way.Y);
}

ERANDSignal FRANDRoads::Signal(int32 Junction, int32 Road, double Now) const
{
	return URANDCity::SignalFor(Junctions[Junction].Offset, IsFirstPair(Junction, Road), Now);
}

int32 FRANDRoads::NearestJunction(const FVector2D& From, double Within) const
{
	int32 Best = INDEX_NONE;
	double Least = Within * Within;
	for (int32 i = 0; i < Junctions.Num(); ++i)
	{
		const double D = FVector2D::DistSquared(Junctions[i].At, From);
		if (D < Least) { Least = D; Best = i; }
	}
	return Best;
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDErrands.h"
#include "RANDRoads.h"
#include "DialogueComponent.h"
#include "HealthComponent.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDMissionManager.h"
#include "RANDNPCAIController.h"
#include "RANDShop.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "EngineUtils.h"

namespace
{
	/** The part of town with a standing crowd of its own. They keep to it. */
	constexpr double CoreEdge = 11200.0;

	const TArray<FVector4>& ErrandBlocks()
	{
		static const TArray<FVector4> All = URANDCity::Blocks();
		return All;
	}

	double Beyond(const FVector4& B, const FVector2D& P)
	{
		return FMath::Max(0.0, FMath::Max(B.X - P.X, P.X - B.Z)) + FMath::Max(0.0, FMath::Max(B.Y - P.Y, P.Y - B.W));
	}

	int32 BlockAt(const FVector2D& P)
	{
		int32 Best = 0;
		double Least = 1.0e12;
		const TArray<FVector4>& All = ErrandBlocks();
		for (int32 i = 0; i < All.Num(); ++i) if (const double Far = Beyond(All[i], P); Far < Least) { Least = Far; Best = i; }
		return Best;
	}

	/** A block's pavement as a loop: how far round it a point is, clockwise from the north-west corner, and back again. */
	struct FRing
	{
		double X0, Y0, X1, Y1;
		FRing(const FVector4& B, double In) : X0(B.X + In), Y0(B.Y + In), X1(B.Z - In), Y1(B.W - In) {}
		double W() const { return X1 - X0; }
		double H() const { return Y1 - Y0; }
		double Length() const { return 2.0 * (W() + H()); }
		FVector2D At(double S) const
		{
			S = FMath::Fmod(FMath::Fmod(S, Length()) + Length(), Length());
			if (S < W()) return FVector2D(X0 + S, Y0);
			S -= W();
			if (S < H()) return FVector2D(X1, Y0 + S);
			S -= H();
			if (S < W()) return FVector2D(X1 - S, Y1);
			return FVector2D(X0, Y1 - (S - W()));
		}
		double Of(const FVector2D& P) const
		{
			const double X = FMath::Clamp(P.X, X0, X1), Y = FMath::Clamp(P.Y, Y0, Y1);
			const double North = Y - Y0, South = Y1 - Y, West_ = X - X0, East_ = X1 - X;
			const double Least = FMath::Min(FMath::Min(North, South), FMath::Min(West_, East_));
			if (Least == North) return X - X0;
			if (Least == East_) return W() + (Y - Y0);
			if (Least == South) return W() + H() + (X1 - X);
			return 2.0 * W() + H() + (Y1 - Y);
		}
		double Corner(int32 i) const { return i == 0 ? 0.0 : i == 1 ? W() : i == 2 ? W() + H() : 2.0 * W() + H(); }
		/** From one point on it to another, the short way, with the corners in between. */
		void Along(double From, double To, TArray<FVector2D>& Out, TArray<bool>& Over) const
		{
			const double L = Length();
			double Ahead = FMath::Fmod(To - From + 2.0 * L, L);
			const bool bBack = Ahead > L * 0.5;
			if (bBack) Ahead = L - Ahead;
			TArray<double> Corners;
			for (int32 i = 0; i < 4; ++i)
			{
				const double C = bBack ? FMath::Fmod(From - Corner(i) + 2.0 * L, L) : FMath::Fmod(Corner(i) - From + 2.0 * L, L);
				if (C > 1.0 && C < Ahead - 1.0) Corners.Add(C);
			}
			Corners.Sort();
			for (const double C : Corners) { Out.Add(At(bBack ? From - C : From + C)); Over.Add(false); }
			Out.Add(At(To));
			Over.Add(false);
		}
	};

	bool IsCore(const FVector& P) { return FMath::Abs(P.X) < CoreEdge && FMath::Abs(P.Y) < CoreEdge; }

	/** Free to be talked to: standing or strolling, and not one of those who have to be where they are. */
	bool CanChat(const ARANDCharacter_NPC& One)
	{
		if (One.bPosted || One.Leash > 0.0f || One.NPCType == ENPCType::Police || One.IsHostile() || One.IsLeaving() || One.GetHealthComponent()->IsDead() || One.GetDialogueComponent()->HasDialogue()) return false;
		const ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(One.GetController());
		return AI && AI->IsIdle();
	}
}

void RANDErrands::Walk(const FVector2D& From, const FVector2D& To, double Inset, TArray<FVector2D>& OutLegs, TArray<bool>& OutCrosses)
{
	const TArray<FVector4>& All = ErrandBlocks();
	const int32 Goal = BlockAt(To);
	int32 Here = BlockAt(From);
	FVector2D P = From;
	for (int32 Hop = 0; Hop < 8 && Here != Goal; ++Hop)
	{
		const FVector4& A = All[Here];
		const FVector4& B = All[Goal];
		const FRing Ring(A, Inset);
		// Sideways first unless they are one above the other.
		const bool bEast = B.X > A.Z - 1.0, bWest = B.Z < A.X + 1.0, bSouth = B.Y > A.W - 1.0, bNorth = B.W < A.Y + 1.0;
		const bool bAcross = (bEast || bWest) && (!(bSouth || bNorth) || FMath::Abs((B.X + B.Z) - (A.X + A.Z)) >= FMath::Abs((B.Y + B.W) - (A.Y + A.W)));
		FVector2D Corner, Way;
		if (bAcross)
		{
			Way = FVector2D(bEast ? 1.0 : -1.0, 0.0);
			Corner = FVector2D(bEast ? Ring.X1 : Ring.X0, FMath::Abs(P.Y - Ring.Y0) + FMath::Abs(To.Y - Ring.Y0) < FMath::Abs(P.Y - Ring.Y1) + FMath::Abs(To.Y - Ring.Y1) ? Ring.Y0 : Ring.Y1);
		}
		else
		{
			Way = FVector2D(0.0, bSouth ? 1.0 : -1.0);
			Corner = FVector2D(FMath::Abs(P.X - Ring.X0) + FMath::Abs(To.X - Ring.X0) < FMath::Abs(P.X - Ring.X1) + FMath::Abs(To.X - Ring.X1) ? Ring.X0 : Ring.X1, bSouth ? Ring.Y1 : Ring.Y0);
		}
		Ring.Along(Ring.Of(P), Ring.Of(Corner), OutLegs, OutCrosses);
		const FVector2D Over = Corner + Way * (RANDStreets::RoadWidth + 2.0 * Inset);
		const int32 Next = BlockAt(Over);
		if (Next == Here || Beyond(All[Next], Over) > 1.0) return; // the edge of town
		OutLegs.Add(Over);
		OutCrosses.Add(true);
		P = Over;
		Here = Next;
	}
	const FRing Ring(All[Here], Inset);
	Ring.Along(Ring.Of(P), Ring.Of(To), OutLegs, OutCrosses);
}

bool RANDErrands::IsClear(const UWorld* World, const FVector& From, const FVector& To)
{
	const FVector2D Mid((From + To) * 0.5);
	const auto Coming = [&](const FVector& At, const FVector2D& Way, double Speed)
	{
		const FVector2D Gap = Mid - FVector2D(At);
		const double Ahead = Gap | Way;
		// He needs about nine seconds for a street.
		return Speed > 80.0 && Ahead > -300.0 && Ahead < FMath::Min(3200.0, 500.0 + Speed * 3.5) && (Gap - Way * Ahead).Size() < 900.0;
	};
	for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) if (Coming(It->GetActorLocation(), FVector2D(It->GetActorForwardVector()).GetSafeNormal(), It->Speed)) return false;
	for (TActorIterator<ARANDVehicle> It(World); It; ++It)
	{
		const FVector2D V(It->GetVelocity());
		if (Coming(It->GetActorLocation(), V.GetSafeNormal(), V.Size())) return false;
	}
	return true;
}

FRANDErrand RANDErrands::Next(const ARANDCharacter_NPC& Who, const FVector& Home)
{
	FRANDErrand Out;
	const FVector Me = Who.GetActorLocation();
	if (FRANDRoads::TownAt(FVector2D(Me)) != ERANDTown::Joburg)
	{
		const FRANDRoads& Net = FRANDRoads::Get();
		FVector2D On, Way;
		double Along = 0.0;
		int32 Road = Net.Nearest(FVector2D(Me), &On, &Along, 9000.0);
		if (Road == INDEX_NONE) return Out;
		Net.PointAt(Road, Along, &Way);
		// On his own side of the road, forty to a hundred metres on, round the corner if it ends first.
		const double Side = (FVector2D(Me) - On) | FVector2D(-Way.Y, Way.X), Off = FMath::Sign(Side) * (Net.Roads[Road].Half + FMath::FRandRange(190.0, 330.0));
		const double Far = FMath::FRandRange(4000.0, 10000.0) * (FMath::RandBool() ? 1.0 : -1.0);
		const double To = FMath::Clamp(Along + Far, Net.Roads[Road].Half + 300.0, FMath::Max(Net.Roads[Road].Half + 301.0, Net.Roads[Road].Length - Net.Roads[Road].Half - 300.0));
		const FVector2D At = Net.PointAt(Road, To, &Way);
		const FVector Spot(At + FVector2D(-Way.Y, Way.X) * Off, 30.0);
		Out.Kind = FMath::RandHelper(3) ? ERANDErrand::Stroll : ERANDErrand::Loiter;
		Out.Legs.Add(Spot);
		Out.Crosses.Add(false);
		Out.Face = FVector(At, 0.0);
		Out.StayMin = 3.0f;
		Out.StayMax = 14.0f;
		return Out;
	}
	const bool bCore = IsCore(Home);
	const double Inset = FMath::FRandRange(190.0, 320.0);
	const TArray<FVector4>& All = ErrandBlocks();
	const FVector4& Mine = All[BlockAt(FVector2D(Me))];
	const FRing Ring(Mine, Inset);
	const double Now = Ring.Of(FVector2D(Me));
	FVector2D To = Ring.At(Now);
	const int32 Roll = FMath::RandHelper(100);

	TArray<FVector2D> Inside;   // off the pavement, once he is there
	if (Who.NPCType == ENPCType::Police)
	{
		// Round the block, always the same way, stopping at every corner to look down the street.
		Out.Kind = ERANDErrand::Beat;
		int32 Corner = 0;
		double Least = 1.0e12;
		for (int32 i = 0; i < 4; ++i)
		{
			const double Ahead = FMath::Fmod(Ring.Corner(i) - Now + 2.0 * Ring.Length(), Ring.Length());
			if (Ahead > 500.0 && Ahead < Least) { Least = Ahead; Corner = i; }
		}
		To = Ring.At(Ring.Corner(Corner));
		Out.Face = FVector(To + (To - FVector2D((Mine.X + Mine.Z) * 0.5, (Mine.Y + Mine.W) * 0.5)).GetSafeNormal() * 1000.0, 0.0);
		Out.StayMin = 5.0f;
		Out.StayMax = 12.0f;
	}
	else if (Who.NPCType == ENPCType::Criminal)
	{
		// Hangs about on a corner with his back to the wall, and now and then on another one.
		Out.Kind = ERANDErrand::Loiter;
		const int32 Corner = FMath::RandHelper(4);
		const double Off = FMath::FRandRange(-600.0, 600.0);
		To = Ring.At(Ring.Corner(Corner) + Off);
		Out.Face = FVector(To + (To - FVector2D((Mine.X + Mine.Z) * 0.5, (Mine.Y + Mine.W) * 0.5)).GetSafeNormal() * 1000.0, 0.0);
		Out.StayMin = 18.0f;
		Out.StayMax = 45.0f;
	}
	else
	{
		if (Roll < 24)
		{
			// Somebody he knows, standing about nearby.
			double Nearest = 2200.0;
			for (TActorIterator<ARANDCharacter_NPC> It(Who.GetWorld()); It; ++It)
			{
				const double Far = FVector::Dist2D(It->GetActorLocation(), Me);
				if (*It == &Who || Far > Nearest || Far < 100.0 || BlockAt(FVector2D(It->GetActorLocation())) != BlockAt(FVector2D(Me)) || !CanChat(**It)) continue;
				Nearest = Far;
				Out.Friend = *It;
			}
			if (const ARANDCharacter_NPC* Pal = Out.Friend.Get())
			{
				Out.Kind = ERANDErrand::Talk;
				Out.Legs.Add(Pal->GetActorLocation() + (Me - Pal->GetActorLocation()).GetSafeNormal2D() * 125.0);
				Out.Crosses.Add(false);
				Out.Face = Pal->GetActorLocation();
				Out.StayMin = 12.0f;
				Out.StayMax = 22.0f;
				return Out;
			}
		}
		if (Roll < 52)
		{
			// To the shop, if there is one within a few minutes' walk.
			const ARANDShop* Shop = nullptr;
			double Nearest = bCore ? 9000.0 : 14000.0;
			for (TActorIterator<ARANDShop> It(Who.GetWorld()); It; ++It)
			{
				const double Far = FVector::Dist2D(It->GetDoor(), Me) * FMath::FRandRange(0.7, 1.4);
				if (Far < Nearest) { Nearest = Far; Shop = *It; }
			}
			if (Shop)
			{
				Out.Kind = ERANDErrand::Shop;
				To = FVector2D(Shop->GetDoor());
				const FVector Shelf = Shop->GetShelf(FMath::RandHelper(4));
				Inside = { FVector2D(Shop->GetDoor()), FVector2D(Shelf) };
				Out.Face = Shelf + (Shelf - Shop->GetDoor()).GetSafeNormal2D() * 300.0;
				Out.StayMin = 10.0f;
				Out.StayMax = 24.0f;
			}
		}
		if (Out.Kind == ERANDErrand::Stroll && Roll >= 52 && Roll < 64)
		{
			// The rank: a loose line along the kerb, looking up the road.
			const AActor* Rank = URANDMissionManager::FindPlace(&Who, TEXT("Place_ParkStation"));
			if (Rank && FVector::Dist2D(Rank->GetActorLocation(), Me) < 9000.0)
			{
				Out.Kind = ERANDErrand::Queue;
				const FVector4& Block = All[BlockAt(FVector2D(Rank->GetActorLocation()))];
				const FRing There(Block, 150.0);
				To = There.At(There.Of(FVector2D(Rank->GetActorLocation())) + 90.0 * FMath::RandRange(-7, 7));
				Out.Face = FVector(To + (To - FVector2D((Block.X + Block.Z) * 0.5, (Block.Y + Block.W) * 0.5)).GetSafeNormal() * 600.0, 0.0);
				Out.StayMin = 20.0f;
				Out.StayMax = 45.0f;
			}
		}
		if (Out.Kind == ERANDErrand::Stroll)
		{
			// An address: this block or one near it. He looks at the shop front when he gets there.
			Out.Kind = Roll % 3 ? ERANDErrand::Look : ERANDErrand::Stroll;
			TArray<int32> Near;
			for (int32 i = 0; i < All.Num(); ++i)
			{
				if (Beyond(All[i], FVector2D((Mine.X + Mine.Z) * 0.5, (Mine.Y + Mine.W) * 0.5)) > 6800.0) continue;
				if (bCore && !IsCore(FVector((All[i].X + All[i].Z) * 0.5, (All[i].Y + All[i].W) * 0.5, 0.0))) continue;
				Near.Add(i);
			}
			const FVector4& Block = Near.Num() > 0 && Roll % 2 ? All[Near[FMath::RandHelper(Near.Num())]] : Mine;
			const FRing There(Block, Inset);
			To = There.At(FMath::FRandRange(0.0, There.Length()));
			Out.Face = FVector((Block.X + Block.Z) * 0.5, (Block.Y + Block.W) * 0.5, 0.0);
			if (FMath::Abs(To.X - There.X0) < 1.0 || FMath::Abs(To.X - There.X1) < 1.0) Out.Face.Y = To.Y; else Out.Face.X = To.X;
			Out.StayMin = Out.Kind == ERANDErrand::Look ? 5.0f : 1.0f;
			Out.StayMax = Out.Kind == ERANDErrand::Look ? 12.0f : 3.0f;
		}
	}
	TArray<FVector2D> Legs;
	Walk(FVector2D(Me), To, Inset, Legs, Out.Crosses);
	for (const FVector2D& P : Inside) { Legs.Add(P); Out.Crosses.Add(false); }
	for (const FVector2D& P : Legs) Out.Legs.Add(FVector(P, 40.0));
	return Out;
}

FString RANDErrands::Chat(int32 Which, bool bAnswer)
{
	static const TCHAR* const Lines[][2] = {
		{ TEXT("Howzit. Long time."), TEXT("Too long. How's your mother?") }, { TEXT("They cut the power again at four."), TEXT("At four? I had a pot on the stove.") },
		{ TEXT("Did you see the match?"), TEXT("Don't talk to me about the match.") }, { TEXT("The taxi took an hour."), TEXT("Only an hour? You were lucky.") },
		{ TEXT("They say he bought the big house."), TEXT("With what money? A consultant?") }, { TEXT("Petrol is going up on Wednesday."), TEXT("Petrol is always going up on Wednesday.") },
		{ TEXT("My cousin is still waiting for that tender."), TEXT("Your cousin must learn who to buy lunch for.") }, { TEXT("Eish, this heat."), TEXT("It will rain at five. It always rains at five.") },
		{ TEXT("There was shooting by the yard again."), TEXT("I heard. I was under the counter.") }, { TEXT("You still at the municipality?"), TEXT("The municipality is still at me.") },
		{ TEXT("Lend me fifty rand."), TEXT("You still have my last fifty rand.") }, { TEXT("They fixed the pothole."), TEXT("No, a car fell in it. Now it's level.") } };
	return Lines[(Which % UE_ARRAY_COUNT(Lines) + UE_ARRAY_COUNT(Lines)) % UE_ARRAY_COUNT(Lines)][bAnswer ? 1 : 0];
}

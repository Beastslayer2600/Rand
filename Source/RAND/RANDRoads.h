// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class ERANDSignal : uint8;

/** What sort of road it is: how wide, how fast, who uses it. */
enum class ERANDRoad : uint8 { Drive, Lane, Street, Avenue, Highway };

/** One road from one junction to the next, with every bend in it. */
struct FRANDRoad
{
	int32 A = INDEX_NONE, B = INDEX_NONE;
	/** From junction A to junction B, both included. */
	TArray<FVector2D> Line;
	/** How far each of those points is from A. */
	TArray<double> Along;
	double Length = 0.0;
	FString Name;
	ERANDRoad Kind = ERANDRoad::Street;
	/** Only from A to B. */
	bool bOneWay = false;
	/** Half the tar, kerb to middle. */
	double Half = 800.0;
	/** From the middle to where people drive, on their left; the outer lane where there are more. */
	double Lane = 330.0;
	/** Lanes each way, and how wide each is. */
	int32 Lanes = 1;
	double LaneWide = 0.0;
	/** From the junction at A, and at B, to the line where people stop for it. */
	double StopA = 860.0, StopB = 860.0;
	/** What people drive there, cm/s. */
	float Speed = 1100.0f;
};

/** Where roads meet, or one ends. */
struct FRANDJunction
{
	FVector2D At = FVector2D::ZeroVector;
	/** Every road that starts or ends here. */
	TArray<int32> Roads;
	bool bRobots = false;
	/** Which way its main road runs, degrees 0 to 90: the robots are set out by it. */
	float Turn = 0.0f;
	/** In the towns, the street that has green together: the widest way in and whatever lies straight across. */
	int32 FirstA = INDEX_NONE, FirstB = INDEX_NONE;
	/** How far this one is ahead of the clock, as a part of one round. */
	float Offset = 0.0f;
	/** From the middle to where the stop lines are. */
	double Half = 860.0;
};

/** The towns that are not Johannesburg, and the road between them. */
enum class ERANDTown : uint8 { Joburg, Sandton, Centurion, Highway };

/**
 * FRANDRoads - every road there is, as a network: the streets of the old town (URANDCity's grid),
 * the real streets of Sandton and Centurion (RANDRoadsData.inl, from OpenStreetMap by way of
 * Scripts/roads.py) and the highway that joins them. Traffic drives on it, the navigator plans on
 * it, the police come down it, people walk beside it, the maps draw it.
 */
class RAND_API FRANDRoads
{
public:
	static const FRANDRoads& Get();

	TArray<FRANDRoad> Roads;
	TArray<FRANDJunction> Junctions;

	/** The road nearest to a point, where on it, and how far along; INDEX_NONE if none is within reach. */
	int32 Nearest(const FVector2D& From, FVector2D* OutOn = nullptr, double* OutAlong = nullptr, double Within = 1.0e9) const;
	/** A point so far along a road, and the way the road runs there (from A to B). */
	FVector2D PointAt(int32 Road, double Along, FVector2D* OutWay = nullptr) const;
	/** Of the roads that pass here, the one that runs this way: at a crossing the nearest is a matter of luck. */
	int32 Running(const FVector2D& On, const FVector2D& Way) const;
	/** The way a road runs as it leaves this junction. */
	FVector2D WayOut(int32 Road, int32 Junction) const;
	/** From the middle of this junction to the line where people on that road stop for it. */
	double Back(int32 Road, int32 Junction) const { return Roads[Road].A == Junction ? Roads[Road].StopA : Roads[Road].StopB; }
	/** The junction at the other end. */
	int32 Other(int32 Road, int32 Junction) const { return Roads[Road].A == Junction ? Roads[Road].B : Roads[Road].A; }
	/** May somebody drive into this road from here. */
	bool CanEnter(int32 Road, int32 Junction) const { return !Roads[Road].bOneWay || Roads[Road].A == Junction; }
	/** Every road with some of it within this far of a point. */
	void Near(const FVector2D& From, double Within, TArray<int32>& Out) const;
	/** The shortest way by road from one point to another: From, every bend and corner in between, To. Facing zero: on foot, any street either way. */
	TArray<FVector2D> Plan(const FVector2D& From, const FVector2D& To, const FVector2D& Facing) const;
	int32 NearestJunction(const FVector2D& From, double Within = 1.0e9) const;

	/** What the robots of that junction show to whoever comes down that road. */
	ERANDSignal Signal(int32 Junction, int32 Road, double Now) const;
	/** Two streets each get their turn: is this road one of the first pair, or of the second. */
	bool IsFirstPair(int32 Junction, int32 Road) const;

	static ERANDTown TownAt(const FVector2D& P);
	/** The middle of a town in the world, and how far it reaches either way. */
	static FVector2D Middle(ERANDTown Town);
	static FVector2D Reach(ERANDTown Town);

private:
	FRANDRoads();
	int32 AddJunction(const FVector2D& At, double Join = 1.0);
	int32 AddRoad(int32 A, int32 B, const TArray<FVector2D>& Line, const FString& Name, ERANDRoad Kind, bool bOneWay);
	void Finish();

	static constexpr double Cell = 6000.0;
	/** Which bits of which roads are in each square of the map. */
	TMap<FIntPoint, TArray<FIntPoint>> Squares;
};

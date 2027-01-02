// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RANDCity.generated.h"

/** Where the streets run, west to east and north to south. */
namespace RANDStreets
{
	inline constexpr int32 N = 12;
	inline constexpr double X[N] = { -46000, -34400, -25200, -18000, -10800, -3600, 3600, 10800, 18000, 25200, 34400, 46000 };
	inline constexpr double Y[N] = { -46000, -34400, -25200, -18000, -10800, -3600, 3600, 10800, 18600, 26400, 35600, 47200 };
	inline constexpr double RoadWidth = 1600.0;
	/** The drive of the estate: up from Marshall Street to the front of the house. */
	inline constexpr double DriveX = 3600.0, DriveStart = 10800.0, DriveEnd = 16600.0;
}

enum class ERANDSignal : uint8 { Green, Amber, Red };

/** The parts of town. Each has its own buildings and its own people. */
UENUM(BlueprintType)
enum class ERANDArea : uint8 { Marshalltown, Braamfontein, Hillbrow, Maboneng, Fordsburg, Parktown, CityDeep, Highveld, Sandton, Centurion, Highway };

/**
 * URANDCity — where the streets are. The one place that knows: the map script
 * (Scripts/make_marshalltown.py) asks it from Python, the traffic drives on it, the
 * navigator leads along it, and both maps draw it.
 *
 * Twelve streets each way, west to east and north to south; north is -Y. A "piece" is a
 * street from one crossing to the next. Some are left out, which makes the big blocks:
 * the estate, the park and the container depot.
 */
UCLASS()
class RAND_API URANDCity : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Inside the garden walls of the estate: the only way in is the drive. */
	static bool InGarden(const FVector2D& P) { return P.X > -2400.0 && P.X < 9600.0 && P.Y > 14700.0 && P.Y < 25000.0; }
	static bool OnDrive(const FVector2D& P) { return FMath::Abs(P.X - RANDStreets::DriveX) < 2.0 && P.Y > RANDStreets::DriveStart + 50.0 && P.Y < RANDStreets::DriveEnd + 50.0; }

	/** The street from crossing (I,J) east (bAcross) or south to the next one. */
	UFUNCTION(BlueprintPure, Category = "City") static bool HasPiece(bool bAcross, int32 I, int32 J);
	UFUNCTION(BlueprintPure, Category = "City") static bool HasCrossing(int32 I, int32 J);
	/** From crossing (I,J) one block on: 0 east, 1 south, 2 west, 3 north. */
	static bool CanGo(int32 I, int32 J, int32 Dir);

	UFUNCTION(BlueprintPure, Category = "City") static TArray<float> LinesX();
	UFUNCTION(BlueprintPure, Category = "City") static TArray<float> LinesY();
	/** The blocks between the streets, kerb to kerb: west, north, east, south edge. */
	UFUNCTION(BlueprintPure, Category = "City") static TArray<FVector4> Blocks();

	UFUNCTION(BlueprintPure, Category = "City") static ERANDArea AreaAt(FVector2D P);
	/** This side of the last fence (WORLD in Scripts/veld_plan.py). */
	static bool InWorld(const FVector2D& P) { return (FMath::Abs(P.X) < 64500.0 && FMath::Abs(P.Y) < 64500.0) || (P.X > -64500.0 && P.X < 228500.0 && P.Y > -723500.0 && P.Y < -61500.0); }
	UFUNCTION(BlueprintPure, Category = "City") static FString AreaName(ERANDArea Area);
	UFUNCTION(BlueprintPure, Category = "City") static FString StreetName(bool bAcross, int32 Line);
	/** Robots stand where at least three streets meet, except between gardens. M_Robot (make_street.py) shows the same clock. */
	UFUNCTION(BlueprintPure, Category = "City") static bool HasRobots(int32 I, int32 J);
	UFUNCTION(BlueprintPure, Category = "City") static float SignalSeconds() { return 26.0f; }
	UFUNCTION(BlueprintPure, Category = "City") static float SignalGreen() { return 0.41f; }
	/** How far this crossing is ahead of the clock, as a part of one round: a car at town speed finds the next one green. */
	UFUNCTION(BlueprintPure, Category = "City") static float SignalOffset(int32 I, int32 J);
	/** The same clock for any junction: its own offset, and which of its two streets. */
	static ERANDSignal SignalFor(float Offset, bool bAcross, double Now);
	/** bAcross: for traffic going east or west. */
	static ERANDSignal Signal(int32 I, int32 J, bool bAcross, double Now);
	/** Which street runs nearest to that coordinate. */
	static int32 Nearest(const double* Lines, double At);
	static FBox2D Bounds() { return FBox2D(FVector2D(RANDStreets::X[0], RANDStreets::Y[0]), FVector2D(RANDStreets::X[RANDStreets::N - 1], RANDStreets::Y[RANDStreets::N - 1])); }
};

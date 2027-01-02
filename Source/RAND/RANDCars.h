// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RANDCars.generated.h"

class UStaticMesh;
enum class ERANDArea : uint8;

/** One kind of car. The bodies are made by Scripts/make_cars.py; the coupe is Epic's template car. */
struct FRANDCarInfo
{
	const TCHAR* Name;     // "the <name>"
	const TCHAR* Title;    // in the showroom
	const TCHAR* Mesh;     // empty: the coupe
	const TCHAR* Line;     // one line about it
	float Price;
	float Mass;            // kg
	float Torque;          // Nm
	float Grip;            // against the coupe's tyres
	float Balance;         // height of the centre of mass, cm
};

/** What a garage has done to a car besides its engine and tyres. Nought everywhere is how it left the factory. */
USTRUCT()
struct FRANDCarWork
{
	GENERATED_BODY()

	UPROPERTY() int32 Brakes = 0;      // stages
	UPROPERTY() int32 Springs = 0;
	UPROPERTY() int32 Cage = 0;
	UPROPERTY() int32 Nitrous = 0;
	UPROPERTY() int32 Finish = 0;      // RANDGarage has the lists these look into
	UPROPERTY() int32 Stripe = 0;
	UPROPERTY() int32 Rims = 0;
	UPROPERTY() int32 Tint = 0;
	UPROPERTY() int32 Neon = 0;
	UPROPERTY() int32 Plate = 0;
	UPROPERTY() int32 Wing = 0;        // 1 a lip, 2 a tall one
	UPROPERTY() bool bKit = false;     // splitter, skirts, diffuser
	UPROPERTY() bool bScoop = false;

	// Under the paint: RANDTune says what each of these does.
	UPROPERTY() int32 Swap = 0;        // another engine
	UPROPERTY() int32 Turbo = 0;
	UPROPERTY() int32 Gearbox = 0;
	UPROPERTY() int32 Drive = 0;       // 0 as built, else 1 + RANDTune::EDrive
	UPROPERTY() int32 Light = 0;       // what has been thrown out of it
	UPROPERTY() bool bForged = false;
	UPROPERTY() bool bExhaust = false;
	UPROPERTY() int32 TuneGearing = 0; // the spanner: nought is how it left the factory
	UPROPERTY() int32 TuneBalance = 0;
	UPROPERTY() int32 TuneBrakes = 0;
	UPROPERTY() int32 TuneSprings = 0;
};

/** A car of his that outlives the session: bought, or parked in his garage. */
USTRUCT()
struct FRANDSavedCar
{
	GENERATED_BODY()

	UPROPERTY() int32 Model = 0;
	UPROPERTY() FLinearColor Paint = FLinearColor::Black;
	UPROPERTY() int32 EngineStage = 0;
	UPROPERTY() int32 TyreStage = 0;
	UPROPERTY() FRANDCarWork Work;
	UPROPERTY() FTransform At;
	/** Of a full tank. */
	UPROPERTY() float Fuel = 1.0f;
	/** A car that belongs to the map is moved, not made again. */
	UPROPERTY() FName MapName;
};

namespace RANDCars
{
	enum { Coupe, Hatch, Sedan, Classic, Bakkie, DoubleCab, SUV, Offroader, Minibus, Van, Supercar, Police, Egoli, Num };

	RAND_API const FRANDCarInfo& Info(int32 Model);
	/** A wing, lip or the like, made to measure for that car (Scripts/car_kit.py), or null. */
	RAND_API UStaticMesh* LoadPart(int32 Model, const TCHAR* Part);
	/** Null for the coupe, or when the bodies have not been made. */
	RAND_API UStaticMesh* LoadMesh(int32 Model);
	/** What somebody in that part of town drives. */
	RAND_API int32 Pick(ERANDArea Area);
	RAND_API FLinearColor PickPaint(int32 Model);
	/** What a witness would call it. */
	RAND_API const TCHAR* PaintName(const FLinearColor& Paint);
	/** The bodywork's box: x along the car, z up from the road. */
	RAND_API FBox Size(int32 Model);
}

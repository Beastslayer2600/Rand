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

/** A car of his that outlives the session: bought, or parked in his garage. */
USTRUCT()
struct FRANDSavedCar
{
	GENERATED_BODY()

	UPROPERTY() int32 Model = 0;
	UPROPERTY() FLinearColor Paint = FLinearColor::Black;
	UPROPERTY() int32 EngineStage = 0;
	UPROPERTY() int32 TyreStage = 0;
	UPROPERTY() FTransform At;
	/** A car that belongs to the map is moved, not made again. */
	UPROPERTY() FName MapName;
};

namespace RANDCars
{
	enum { Coupe, Hatch, Sedan, Classic, Bakkie, DoubleCab, SUV, Offroader, Minibus, Van, Supercar, Police, Num };

	RAND_API const FRANDCarInfo& Info(int32 Model);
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

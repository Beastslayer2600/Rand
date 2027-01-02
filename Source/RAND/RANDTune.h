// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ARANDVehicle;
struct FRANDCarWork;
struct FRANDOffer;

/**
 * RANDTune: what a car is under its paint. How each of them drives from the factory, the engines
 * and turbos that can go into it, and what comes of all that together: one FSpec, from which
 * ARANDVehicle sets up its physics and the workshop reads its figures.
 */
namespace RANDTune
{
	enum class EDrive : uint8 { Rear, Front, All };

	struct FSpec
	{
		EDrive Drive = EDrive::Rear;
		/** All four driven: how much of it goes to the back. */
		float ToRear = 0.5f;
		/** Without the turbo: that comes and goes. */
		float Torque = 420.0f;
		float Redline = 7000.0f;
		/** Pull at a standstill, at 36% and 64% of the red line and at the red line. */
		float Curve[4] = { 0.75f, 0.95f, 1.0f, 0.75f };
		float Final = 2.81f;
		TArray<float> Gears;
		float ChangeTime = 0.2f;
		float Mass = 1500.0f;
		/** Of the centre of mass, cm: forward, and up from the road. */
		float Forward = 5.0f, High = 42.0f;
		float Drag = 0.31f, Downforce = 0.3f;
		/** Lock and how fast the wheel turns, against the coupe's. */
		float Steer = 1.0f, Hands = 1.0f;
		float FrontGrip = 1.0f, RearGrip = 1.0f;
		float FrontBrake = 1.0f, RearBrake = 1.0f;
		/** 0 soft, 1 as a car, 2 for two tonnes, 3 hard. */
		int32 Springs = 1;
		/** How often it fires in one turn: half its cylinders. */
		float Beat = 3.0f;
		/** What a turbo adds at full blow, from and up to which revs, and the seconds it takes. Nought: none. */
		float Blow = 0.0f, BlowFrom = 0.0f, BlowFull = 1.0f, Lag = 0.0f;
	};

	RAND_API FSpec Of(int32 Model, const FRANDCarWork& Work, int32 EngineStage);
	/** At its best revs, with the turbo blowing. */
	RAND_API float Kilowatts(const FSpec& Spec);
	RAND_API const TCHAR* DriveName(EDrive Drive);
	RAND_API const TCHAR* EngineName(int32 Swap);
	/** "212 kW, 480 Nm, 1,320 kg, rear wheels" */
	RAND_API FString Sheet(const ARANDVehicle& Car);

	using FAdd = TFunctionRef<void(const FString& Name, const FString& Detail, float Price, const FString& Blocked, TFunction<bool(FString&)> Take)>;
	RAND_API void FillEngine(ARANDVehicle& Car, FAdd Add);
	RAND_API void FillDriveline(ARANDVehicle& Car, FAdd Add);
	RAND_API void FillSetup(ARANDVehicle& Car, FAdd Add);
}

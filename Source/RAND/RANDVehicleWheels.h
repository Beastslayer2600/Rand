// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "RANDVehicleWheels.generated.h"

/** Steered front wheel (figures follow Epic's sports car template). */
UCLASS()
class RAND_API URANDWheelFront : public UChaosVehicleWheel
{
	GENERATED_BODY()
public:
	URANDWheelFront();
};

/** Driven rear wheel with the handbrake. */
UCLASS()
class RAND_API URANDWheelRear : public UChaosVehicleWheel
{
	GENERATED_BODY()
public:
	URANDWheelRear();
};

/** The same two under a bakkie or a bus: springs for two tonnes. */
UCLASS()
class RAND_API URANDWheelFrontHeavy : public URANDWheelFront
{
	GENERATED_BODY()
public:
	URANDWheelFrontHeavy() { SpringRate = 145.0f; RollbarScaling = 0.45f; }
};

UCLASS()
class RAND_API URANDWheelRearHeavy : public URANDWheelRear
{
	GENERATED_BODY()
public:
	URANDWheelRearHeavy() { SpringRate = 145.0f; RollbarScaling = 0.35f; }
};

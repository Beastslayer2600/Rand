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

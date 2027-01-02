// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "RANDVehicleWheels.generated.h"

/**
 * The engine keeps what it works out for a wheel (is it driven, how much of the pull, how it is damped) in the wheel
 * class's defaults, so the last car made decides for all of them. Here every car has its own.
 */
UCLASS()
class RAND_API URANDWheels : public UChaosWheeledVehicleMovementComponent
{
	GENERATED_BODY()

public:
	bool IsDriven(int32 Wheel) const { return OwnWheels.IsValidIndex(Wheel) && OwnWheels[Wheel].EngineEnabled; }

protected:
	virtual void SetupVehicle(TUniquePtr<Chaos::FSimpleWheeledVehicle>& PVehicle) override;

private:
	TArray<Chaos::FSimpleWheelConfig> OwnWheels;
	TArray<Chaos::FSimpleSuspensionConfig> OwnSprings;
};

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

/** Under something old or cheap: it leans before it turns. */
UCLASS()
class RAND_API URANDWheelFrontSoft : public URANDWheelFront
{
	GENERATED_BODY()
public:
	URANDWheelFrontSoft() { SpringRate = 88.0f; RollbarScaling = 0.18f; }
};

UCLASS()
class RAND_API URANDWheelRearSoft : public URANDWheelRear
{
	GENERATED_BODY()
public:
	URANDWheelRearSoft() { SpringRate = 88.0f; RollbarScaling = 0.12f; }
};

/** Under something that is only there to go round corners. */
UCLASS()
class RAND_API URANDWheelFrontHard : public URANDWheelFront
{
	GENERATED_BODY()
public:
	URANDWheelFrontHard() { SpringRate = 175.0f; RollbarScaling = 0.5f; }
};

UCLASS()
class RAND_API URANDWheelRearHard : public URANDWheelRear
{
	GENERATED_BODY()
public:
	URANDWheelRearHard() { SpringRate = 175.0f; RollbarScaling = 0.4f; }
};

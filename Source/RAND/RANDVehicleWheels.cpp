// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDVehicleWheels.h"

URANDWheelFront::URANDWheelFront()
{
	AxleType = EAxleType::Front;
	bAffectedBySteering = true;
	MaxSteerAngle = 35.0f;
	WheelRadius = 39.0f;
	WheelWidth = 35.0f;
	FrictionForceMultiplier = 2.75f;
	SpringRate = 110.0f;
	RollbarScaling = 0.3f;
	MaxBrakeTorque = 6500.0f;
	MaxHandBrakeTorque = 40000.0f; // only when parked or abandoned; must match the rear or it spins
}

URANDWheelRear::URANDWheelRear()
{
	AxleType = EAxleType::Rear;
	bAffectedByHandbrake = true;
	bAffectedByEngine = true;
	MaxSteerAngle = 0.0f;
	WheelRadius = 40.0f;
	WheelWidth = 40.0f;
	FrictionForceMultiplier = 3.05f;
	SpringRate = 110.0f;
	RollbarScaling = 0.2f;
	// Far past locking. Chaos shares grip between braking and cornering by how hard each
	// asks, so anything less leaves a locked tyre still holding the tail in line.
	MaxHandBrakeTorque = 40000.0f;
}

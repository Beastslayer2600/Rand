// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDVehicleWheels.h"

URANDWheelFront::URANDWheelFront()
{
	AxleType = EAxleType::Front;
	bAffectedBySteering = true;
	MaxSteerAngle = 35.0f;
	WheelRadius = 39.0f;
	WheelWidth = 35.0f;
	FrictionForceMultiplier = 1.7f;
	SpringRate = 110.0f;
	RollbarScaling = 0.3f;
	MaxBrakeTorque = 4500.0f;
	MaxHandBrakeTorque = 6000.0f;
}

URANDWheelRear::URANDWheelRear()
{
	AxleType = EAxleType::Rear;
	bAffectedByHandbrake = true;
	bAffectedByEngine = true;
	MaxSteerAngle = 0.0f;
	WheelRadius = 40.0f;
	WheelWidth = 40.0f;
	FrictionForceMultiplier = 1.8f;
	SpringRate = 110.0f;
	RollbarScaling = 0.2f;
	MaxHandBrakeTorque = 6000.0f;
}

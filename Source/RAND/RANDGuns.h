// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RANDGuns.generated.h"

enum class ERANDSound : uint8;

UENUM(BlueprintType)
enum class ERANDGun : uint8
{
	Pistol,
	SMG			UMETA(DisplayName = "Submachine gun"),
	Shotgun,
	Rifle,
	Count		UMETA(Hidden),
};

/** What one kind of gun does. The table is in the cpp. */
struct FRANDGunInfo
{
	const TCHAR* Name;
	const TCHAR* Mesh;
	float Price, AmmoPrice;
	int32 AmmoRounds, Mag;
	float Damage;          // per pellet
	int32 Pellets;
	float Cooldown;        // seconds between shots
	bool bAuto;            // keeps going while the trigger is held
	bool bLong;            // two hands and the rifle stance
	float Reload;
	float HipSpread, AimSpread, Bloom;   // degrees off centre: from the hip, aimed, and added by each shot
	float Kick;            // how far each shot climbs, degrees
	float Zoom;            // field of view when aimed
	float Heat;            // what one shot costs with SAPS
	float Muzzle;          // cm from the grip to the end of the barrel, along the mesh's Y
	float MuzzleUp;
	float Hold, HoldUp;      // where the left hand goes under a long gun, the same way
	ERANDSound Sound;
};

namespace RANDGuns
{
	constexpr int32 Num = static_cast<int32>(ERANDGun::Count);
	RAND_API const FRANDGunInfo& Info(ERANDGun Gun);
	/** Null if its mesh has not been made or copied in. */
	RAND_API class UStaticMesh* LoadMesh(ERANDGun Gun);
}

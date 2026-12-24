// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDGuns.h"
#include "RANDAudio.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"

const FRANDGunInfo& RANDGuns::Info(ERANDGun Gun)
{
	static const FRANDGunInfo Table[Num] = {
		// name, mesh, price, ammo price, rounds, mag, damage, pellets, cooldown, auto, long, reload, hip, aim, bloom, kick, zoom, heat, muzzle, up, left hand, up, sound
		{ TEXT("9mm pistol"), TEXT("/Game/RAND/Weapons/SM_Pistol"), 12000.0f, 2500.0f, 24, 12, 28.0f, 1, 0.24f, false, false, 1.6f, 2.0f, 0.35f, 0.7f, 0.55f, 62.0f, 18.0f, 20.0f, 9.5f, 0.0f, 0.0f, ERANDSound::Gun },
		{ TEXT("Submachine gun"), TEXT("/Game/RAND/Weapons/SM_SMG"), 35000.0f, 4000.0f, 60, 30, 19.0f, 1, 0.085f, true, true, 2.1f, 2.6f, 0.8f, 0.32f, 0.26f, 62.0f, 7.0f, 32.0f, 6.6f, 23.0f, 4.6f, ERANDSound::GunSmall },
		{ TEXT("Pump shotgun"), TEXT("/Game/RAND/Weapons/SM_Shotgun"), 28000.0f, 3000.0f, 12, 6, 13.0f, 8, 0.95f, false, true, 2.6f, 3.6f, 2.4f, 0.0f, 2.4f, 66.0f, 22.0f, 59.0f, 7.4f, 34.0f, 2.6f, ERANDSound::GunShotgun },
		{ TEXT("Assault rifle"), TEXT("/Game/RAND/Weapons/SM_Rifle"), 65000.0f, 6000.0f, 60, 30, 34.0f, 1, 0.12f, true, true, 2.3f, 2.8f, 0.22f, 0.36f, 0.42f, 45.0f, 12.0f, 51.0f, 9.9f, 30.0f, 2.9f, ERANDSound::GunRifle } };
	return Table[FMath::Clamp(static_cast<int32>(Gun), 0, Num - 1)];
}

UStaticMesh* RANDGuns::LoadMesh(ERANDGun Gun)
{
	const FString Path = Info(Gun).Mesh;
	if (!FPackageName::DoesPackageExist(Path)) return nullptr;
	return LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)));
}

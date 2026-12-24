// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDGuns.h"
#include "RANDCombatComponent.generated.h"

/** URANDCombatComponent — the guns he carries, the one in his hand, and what happens when he pulls the trigger. */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDCombatComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Pressed or let go. Automatic guns keep going until it is let go. */
	void SetTrigger(bool bDown);

	/** One shot, if the gun is ready for it. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void Fire();

	UFUNCTION(BlueprintCallable, Category = "Combat")
	void Reload();

	/** Loose rounds for the gun in his hand. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void AddReserve(int32 Rounds);

	/** With a gun in hand (a pistol if he has none), or with none at all. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void SetArmed(bool bInArmed);

	/** His from now on, with a full magazine and one more, and in his hand. */
	void Give(ERANDGun Gun);
	void Select(ERANDGun Gun);
	/** The next gun up or down. */
	void Cycle(int32 Way);
	/** Away with it, or out again. */
	void Holster();

	/** The gun in his hand is out. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsArmed() const { return bOut && Has(Gun); }
	bool Has(ERANDGun Which) const { return (Carried & Bit(Which)) != 0; }
	/** Bought or given at some point, even if the police have it now. */
	bool EverHad(ERANDGun Which) const { return (Known & Bit(Which)) != 0; }
	bool HasAny() const { return Carried != 0; }
	ERANDGun GetGun() const { return Gun; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	int32 GetMag() const { return Mag[Index()]; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	int32 GetReserve() const { return Reserve[Index()]; }

	/** Full magazine and at least one box over, for every gun he carries. */
	void Restock();

	/** Plenty for every gun while a drill lasts. Afterwards he has what he came with, and that is also what gets saved. */
	void HouseRounds(bool bOn);

	/** How far off centre the next round may go, in degrees. */
	float GetSpread() const;
	/** 0 to 1 while reloading, otherwise -1. */
	float GetReloadProgress() const;
	/** Seconds since he last hit somebody or something that counts. */
	float GetSinceHit() const;
	/** Rounds that left the barrel, for the range and the playtest bot. */
	int32 GetShotsFired() const { return ShotsFired; }

	void SaveState(int32& OutCarried, int32& OutKnown, int32& OutGun, bool& bOutOut, TArray<int32>& OutMags, TArray<int32>& OutReserves) const;
	void LoadState(int32 InCarried, int32 InKnown, int32 InGun, bool bInOut, const TArray<int32>& InMags, const TArray<int32>& InReserves);
	/** A save from when there was only the pistol. */
	void LoadPistol(bool bInArmed, int32 InMag, int32 InReserve);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float WeaponRange = 12000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float WitnessPingRadius = 1800.0f;

private:
	static uint8 Bit(ERANDGun Which) { return static_cast<uint8>(1 << static_cast<int32>(Which)); }
	int32 Index() const { return static_cast<int32>(Gun); }

	uint8 Carried = 0, Known = 0;
	ERANDGun Gun = ERANDGun::Pistol;
	bool bOut = false, bTrigger = false;
	int32 Mag[RANDGuns::Num], Reserve[RANDGuns::Num];

	bool bHouseRounds = false;
	int32 OwnMag[RANDGuns::Num], OwnReserve[RANDGuns::Num];

	double NextShot = 0.0, QueuedUntil = 0.0, LastHit = -100.0, LastPing = -100.0;
	double ReloadFrom = -1.0;
	float Bloom = 0.0f;
	int32 ShotsFired = 0;

	/** Everyone in earshot reacts; at most two of them actually phone it in. */
	void NotifyNearbyWitnesses(const FVector& ShotOrigin, bool bReport);
	bool MayShoot() const;
};

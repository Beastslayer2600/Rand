// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDGuns.h"
#include "RANDGunman.generated.h"

class AAIController;
class ARANDCharacter;
class ARANDCharacter_NPC;
class UStaticMeshComponent;

/**
 * URANDGunmanComponent — a gun in somebody else's hands, and the sense to use it.
 *
 * Given to a person the first time he needs one. It stays under his jacket until the
 * controller calls Fight; then he closes in until he has a shot, fires in bursts, runs
 * for something solid when he is hit or empty, reloads there and comes out again.
 * Every round is a real one: it goes where the barrel points, more or less, and hits
 * whatever is in the way.
 */
UCLASS()
class RAND_API URANDGunmanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDGunmanComponent();

	/** Puts a gun on him, or a different one if he has one already. */
	static URANDGunmanComponent* Arm(ARANDCharacter_NPC* Who, ERANDGun Gun);

	/** Called by his controller, several times a second, for as long as he is after Andre. */
	void Fight(ARANDCharacter& Him, bool bMayFire, bool bMayChase = true);
	/** It is over: the gun goes away. */
	void StandDown();
	/** Hit: whatever he was shooting at can wait. */
	void Flinch();
	/** Dead. The gun stays in his hand. */
	void Finish();

	ERANDGun GetGun() const { return Gun; }
	bool IsOut() const { return bOut; }
	/** Gun up and square to his man. */
	bool IsAiming() const { return bOut && bAiming; }
	float GetAimPitch() const { return AimPitch; }
	/** 0 to 1 while reloading, below zero otherwise. */
	float GetReloadProgress() const;
	/** Seconds since he last laid eyes on Andre. */
	float GetSinceSaw() const;
	bool IsHiding() const { return Doing == EDoing::Hide || Doing == EDoing::Wait; }
	bool IsFiring() const { return RoundsLeft > 0; }

	/** For the shootout test. */
	int32 GetShotsFired() const { return ShotsFired; }
	int32 GetHits() const { return Hits; }
	int32 GetReloads() const { return Reloads; }
	int32 GetHides() const { return Hides; }
	/** How many are in the middle of a burst. Never more than MaxFiring. */
	static int32 CountFiring(const UWorld* World);
	static constexpr int32 MaxFiring = 2;

protected:
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	enum class EDoing : uint8 { Close, Stand, Shift, Hide, Wait };
	EDoing Doing = EDoing::Close;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> GunMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tracers;

	ERANDGun Gun = ERANDGun::Pistol;
	int32 Mag = 0, RoundsLeft = 0, Bursts = 0;
	bool bOut = false, bAiming = false, bHurt = false, bDone = false;
	float AimPitch = 0.0f;
	double ReloadFrom = -1.0, NextShot = 0.0, NextBurst = 0.0, FlashUntil = 0.0;
	double LastSaw = -100.0, SeenFrom = 0.0, ReactAt = 0.0, LastClear = 0.0, Since = 0.0, Patience = 0.0, LastShout = -100.0;
	int32 ShotsFired = 0, Hits = 0, Reloads = 0, Hides = 0;

	ARANDCharacter_NPC* Self() const;
	AAIController* Brain() const;
	float Range() const;
	bool Sees(const ARANDCharacter& Him) const;
	/** Somewhere on him that nothing and nobody is in front of. */
	bool FindShot(const ARANDCharacter& Him, FVector& OutAim) const;
	float Spread(const ARANDCharacter& Him) const;
	void FireRound(ARANDCharacter& Him);
	void HideShot();
	void Reload();
	void Shout();
	void Do(EDoing What);
	void Step(const ARANDCharacter& Him);
	void TakeCover(const ARANDCharacter& Him);
	bool FindCover(const ARANDCharacter& Him, FVector& Out) const;
};

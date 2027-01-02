// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RANDCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
struct FInputActionValue;
class UInteractionComponent;
class UHealthComponent;
class UWantedComponent;
class URANDEconomyComponent;
class URANDBusinessManager;
class URANDCareerComponent;
class URANDReputationComponent;
class URANDCombatComponent;
class URANDInventoryComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UStaticMesh;
class ARANDVehicle;

UCLASS()
class RAND_API ARANDCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARANDCharacter();

	/**
	 * The player's Andre, whether he is on foot or behind a wheel. Use this instead
	 * of GetPlayerCharacter, which returns null while a car is possessed.
	 */
	static ARANDCharacter* Get(const UObject* WorldContext);

	/** Seats Andre in (or, with null, takes him out of) a car: hides and carries him. */
	void SetDriving(ARANDVehicle* Vehicle);
	ARANDVehicle* GetVehicle() const { return DrivenVehicle; }

	UFUNCTION(BlueprintPure, Category = "Wanted")
	UWantedComponent* GetWantedComponent() const { return WantedComponent; }

	UFUNCTION(BlueprintPure, Category = "Health")
	UHealthComponent* GetHealthComponent() const { return HealthComponent; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	UInteractionComponent* GetInteractionComponent() const { return InteractionComponent; }

	UFUNCTION(BlueprintPure, Category = "Economy")
	URANDEconomyComponent* GetEconomyComponent() const { return EconomyComponent; }

	UFUNCTION(BlueprintPure, Category = "Business")
	URANDBusinessManager* GetBusinessManager() const { return BusinessManager; }

	UFUNCTION(BlueprintPure, Category = "Career")
	URANDCareerComponent* GetCareerComponent() const { return CareerComponent; }
	/** In the Commission's hall, which lies under the city. */
	bool IsInHall() const;

	UFUNCTION(BlueprintPure, Category = "Reputation")
	URANDReputationComponent* GetReputationComponent() const { return ReputationComponent; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	URANDCombatComponent* GetCombatComponent() const { return CombatComponent; }

	UFUNCTION(BlueprintPure, Category = "Inventory")
	URANDInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	/** Where a round went: the flash and bang for the first of a shot, a streak of light, and the hole it left. */
	void ShowShot(const FVector& End, const FHitResult* Hit, bool bFirst);
	/** A bullet hole, whoever made it. */
	void LeaveHole(const FHitResult& Hit);
	/** Somebody fired at him from there. */
	void ShotAt(const FVector& From, bool bByPolice, bool bHit);
	/** People who are not the police have shot at him in the last few seconds: shooting back is only sensible. */
	bool IsUnderRivalFire() const;
	/** What the police make of him hurting somebody. Before is their heat before he did it; bEnemy, that everyone hurt was after him. */
	void AnswerForViolence(float Heat, float Before, bool bEnemy);
	/** The gun jumps. */
	void Recoil(float Degrees);

	/** Gun up and body square to the camera: holding aim, or just fired. */
	bool IsAiming() const;
	/** The aim button itself: closer view, tighter shots, slower feet. */
	bool IsAimHeld() const;

	/** On his feet, whole, wherever he is: the end of dying, or a save being loaded. */
	void StandUp(bool bHeal = true);

	/** On his feet again at the start point. */
	void Respawn();

	/** The car he drove last: his, as far as the street sweepers are concerned. */
	ARANDVehicle* GetLastVehicle() const { return LastVehicle.Get(); }

	/** Cuffed: fined, disarmed, and let go down the road with the street heat gone. */
	void Arrest();
	/** Since the game was started. */
	int32 GetTimesArrested() const { return TimesArrested; }
	/** Mid-conversation or mid-chase, it is over. */
	void LoseEverything();

	UPROPERTY(BlueprintReadWrite, Category = "Story")
	bool bAcceptedBribe = false;

	/** First-aid kits on him: G opens one. */
	int32 Kits = 0;
	/** How often StayDown had to step in. */
	int32 TimesThrown = 0;
	/** Who he is pushing at and who he is squeezing past, for the tests. */
	FString DescribeWay() const { return FString::Printf(TEXT("pushes %s for %.1f s, passes %d"), *GetNameSafe(InHisWay.Get()), Pushed, Passing.Num()); }
	static constexpr int32 MaxKits = 3;
	void UseKit();

	/** What he is wearing: his own suit, or one from a tailor. */
	static constexpr int32 NumOutfits = 5;
	static const TCHAR* OutfitName(int32 Index);
	int32 GetOutfit() const { return Outfit; }
	void SetOutfit(int32 Index);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void MoveBlockedBy(const FHitResult& Impact) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY() TObjectPtr<UInputAction> AimAction;
	UPROPERTY() TObjectPtr<UInputAction> CycleAction;
	UPROPERTY() TObjectPtr<UInputAction> HolsterAction;
	UPROPERTY() TObjectPtr<UInputAction> KitAction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (AllowPrivateAccess = "true"))
	float WalkSpeed = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (AllowPrivateAccess = "true"))
	float AimSpeed = 230.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (AllowPrivateAccess = "true"))
	float SprintSpeed = 650.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInteractionComponent> InteractionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wanted", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UWantedComponent> WantedComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDEconomyComponent> EconomyComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Business", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDBusinessManager> BusinessManager;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Career", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDCareerComponent> CareerComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Reputation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDReputationComponent> ReputationComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDInventoryComponent> InventoryComponent;

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint(const FInputActionValue& Value);
	void StopSprint(const FInputActionValue& Value);
	void HandleInteract(const FInputActionValue& Value);
	void HandleFire(const FInputActionValue& Value);
	void StopFire(const FInputActionValue& Value);
	void StartAim(const FInputActionValue& Value) { bAimHeld = true; }
	void StopAim(const FInputActionValue& Value) { bAimHeld = false; }
	void HandleCycle(const FInputActionValue& Value);
	void HandleHolster(const FInputActionValue& Value);
	void HandleJump(const FInputActionValue& Value);

	UFUNCTION()
	void HandleDeath();

private:
	int32 TimesArrested = 0;

	/** The gun in his right hand, shown while it is out. */
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GunMesh;
	/** Every model, so changing guns never waits for the disk. */
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> GunModels;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tracers;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Spark;
	UPROPERTY() TObjectPtr<UPointLightComponent> FlashLight;
	/** Bullet holes; the oldest is moved to make a new one. */
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Holes;
	int32 NextTracer = 0, NextHole = 0, ShownGun = -1;
	FTimerHandle TracerTimer;

	int32 Outfit = 0;
	bool bAimHeld = false, bSprinting = false;
	/** Nobody is thrown over the roofs, whatever he stood on or was hit by. */
	void StayDown();
	/** Somebody who will not make way: after a moment he squeezes past. */
	void SqueezePast(float DeltaSeconds);
	TWeakObjectPtr<APawn> InHisWay;
	TArray<TWeakObjectPtr<AActor>> Passing;
	/** Shut in between a car that waits for him and something solid, he may get past the car. */
	void GetUnpinned(float DeltaSeconds);
	FVector PinnedAt = FVector::ZeroVector;
	float PinnedFor = 0.0f;
	float Pushed = 0.0f;
	double PushedAt = -1.0;
	double LastShot = -100.0, LastRivalFire = -100.0;
	void UpdateStance(float DeltaSeconds);
	void HideShot();

	UPROPERTY()
	TObjectPtr<ARANDVehicle> DrivenVehicle;

	TWeakObjectPtr<ARANDVehicle> LastVehicle;

	FTimerHandle ReviveTimer;
	FTimerHandle FallTimer;
	void ConfigureInputMappings();
	FVector RespawnLocation = FVector::ZeroVector;
};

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

	UFUNCTION(BlueprintPure, Category = "Reputation")
	URANDReputationComponent* GetReputationComponent() const { return ReputationComponent; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	URANDCombatComponent* GetCombatComponent() const { return CombatComponent; }

	UFUNCTION(BlueprintPure, Category = "Inventory")
	URANDInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	/** One upper-body move over whatever his legs are doing. */
	void PlayAction(const TCHAR* AnimPath);

	/** Recoil, and a streak of light to where the round went. */
	void ShowShot(const FVector& End);

	/** On his feet, whole, wherever he is: the end of dying, or a save being loaded. */
	void StandUp();

	/** On his feet again at the start point. */
	void Respawn();

	/** The car he drove last: his, as far as the street sweepers are concerned. */
	ARANDVehicle* GetLastVehicle() const { return LastVehicle.Get(); }

	/** Cuffed: fined, disarmed, and let go down the road with the street heat gone. */
	void Arrest();
	/** Mid-conversation or mid-chase, it is over. */
	void LoseEverything();

	UPROPERTY(BlueprintReadWrite, Category = "Story")
	bool bAcceptedBribe = false;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (AllowPrivateAccess = "true"))
	float WalkSpeed = 400.0f;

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
	void HandleJump(const FInputActionValue& Value);

	UFUNCTION()
	void HandleDeath();

private:
	/** Placeholder sidearm in the right hand, shown while armed. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SidearmMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Tracer;
	FTimerHandle TracerTimer;

	UPROPERTY()
	TObjectPtr<ARANDVehicle> DrivenVehicle;

	TWeakObjectPtr<ARANDVehicle> LastVehicle;

	FTimerHandle ReviveTimer;
	FTimerHandle FallTimer;
	void ConfigureInputMappings();
	FVector RespawnLocation = FVector::ZeroVector;
};

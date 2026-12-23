// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WheeledVehiclePawn.h"
#include "IInteractable.h"
#include "RANDVehicle.generated.h"

class ARANDCharacter;
class UCameraComponent;
class UChaosWheeledVehicleMovementComponent;
class UInputAction;
class UInputMappingContext;
class URANDRadioComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UWantedComponent;
struct FInputActionValue;

/**
 * ARANDVehicle — a drivable car on Chaos wheeled physics.
 *
 * Walk up and press E to get in, F to get out. The player controller possesses
 * the car; Andre is hidden and carried along by ARANDCharacter::SetDriving, so
 * every system that asks ARANDCharacter::Get still finds him. Setup follows
 * Epic's sports car template and needs no Blueprint.
 *
 * Theft heat: if bOwned is false, the first time Andre takes the car it is grand
 * theft auto and his UWantedComponent gets a SAPS heat bump.
 */
UCLASS()
class RAND_API ARANDVehicle : public AWheeledVehiclePawn, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDVehicle();

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	/** When false, taking this vehicle is theft (adds SAPS heat, once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	bool bOwned = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	float TheftHeat = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	FString DisplayName = TEXT("car");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	FLinearColor PaintColor = FLinearColor(0.02f, 0.02f, 0.025f);

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	bool IsOccupied() const { return DriverCharacter != nullptr; }

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	ARANDCharacter* GetDriver() const { return DriverCharacter; }

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	float GetSpeedKmh() const;

	UFUNCTION(BlueprintPure, Category = "Radio")
	URANDRadioComponent* GetRadioComponent() const { return RadioComponent; }

	/** Drops Andre out at the driver door and gives him back control. */
	void ExitVehicle();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Heat layer for the vehicle itself (e.g. plates flagged after a chase). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wanted")
	TObjectPtr<UWantedComponent> WantedComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radio")
	TObjectPtr<URANDRadioComponent> RadioComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UStaticMeshComponent> Chassis;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UStaticMeshComponent> Glass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TArray<TObjectPtr<UStaticMeshComponent>> WheelMeshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> ChaseCamera;

private:
	UPROPERTY() TObjectPtr<ARANDCharacter> DriverCharacter;
	UPROPERTY() TObjectPtr<AController> SavedController;

	UPROPERTY() TObjectPtr<UInputMappingContext> VehicleMappingContext;
	UPROPERTY() TObjectPtr<UInputAction> ThrottleAction;
	UPROPERTY() TObjectPtr<UInputAction> BrakeAction;
	UPROPERTY() TObjectPtr<UInputAction> SteerAction;
	UPROPERTY() TObjectPtr<UInputAction> HandbrakeAction;
	UPROPERTY() TObjectPtr<UInputAction> LookAction;
	UPROPERTY() TObjectPtr<UInputAction> ExitAction;
	/** R while driving cycles the radio (reload keeps R on foot). */
	UPROPERTY() TObjectPtr<UInputAction> RadioAction;

	float LastLookTime = -100.0f;
	float UpsideDownSeconds = 0.0f;

	UChaosWheeledVehicleMovementComponent* Wheels() const;
	void ConfigurePhysics();
	void ConfigureInputMappings();
	void SetParkedState(bool bParked);

	void Throttle(const FInputActionValue& Value);
	void Brake(const FInputActionValue& Value);
	void Steer(const FInputActionValue& Value);
	void HandbrakeOn(const FInputActionValue& Value);
	void HandbrakeOff(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void HandleExit(const FInputActionValue& Value);
	void HandleRadio(const FInputActionValue& Value);

	/** Hitting someone at speed hurts them, and people notice. */
	UFUNCTION()
	void HandleCarHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);
};

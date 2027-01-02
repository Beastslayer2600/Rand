// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WheeledVehiclePawn.h"
#include "IInteractable.h"
#include "RANDCars.h"
#include "RANDVehicle.generated.h"

class ARANDCharacter;
class UBoxComponent;
class UCameraComponent;
class UChaosWheeledVehicleMovementComponent;
class UInputAction;
class UInputMappingContext;
class URANDCrashComponent;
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
 * Crashes: URANDCrashComponent carries the bodywork on a node-and-beam lattice
 * that meets the world and crumples. Chaos only collides the cabin inside it; the
 * Hull box is what people bump into. Bent structure costs engine power, steering
 * and grip, and hard stops hurt the driver. Backspace repairs.
 *
 * Theft heat: if bOwned is false, the first time Andre takes the car it is grand
 * theft auto and his UWantedComponent gets a SAPS heat bump.
 */
UCLASS()
class RAND_API ARANDVehicle : public AWheeledVehiclePawn, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDVehicle(const FObjectInitializer& Init = FObjectInitializer::Get());

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	/** When false, taking this vehicle is theft (adds SAPS heat, once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	bool bOwned = false;
	/** How the map had it, before anybody bought or took anything: what a load goes back to. */
	bool bOwnedAtFirst = false;
	FLinearColor PaintAtFirst = FLinearColor::Black;
	/** The way the map had it: for a save from before anything was done to it. */
	void ForgetWork();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	float TheftHeat = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	FString DisplayName = TEXT("car");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	FLinearColor PaintColor = FLinearColor(0.02f, 0.02f, 0.025f);

	/** Which car it is: RANDCars. Set before it is put in the world; 0 is the coupe. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle")
	int32 Model = 0;

	/** From the workshop: 0 is how it left the factory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle") int32 EngineStage = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vehicle") int32 TyreStage = 0;
	static constexpr int32 MaxStage = 3;
	FRANDCarWork Work;
	/** Puts the looks of Work on the car. */
	void ApplyWork();
	/** Seconds of nitrous left, and how many a full bottle holds. */
	float GetBoost() const { return Boost; }
	float GetBoostFull() const { return Work.Nitrous > 0 ? 1.5f + 1.5f * Work.Nitrous : 0.0f; }
	bool IsBoosting() const { return bBoosting; }

	/** Bought, or put in his garage: it is saved with the game, and nobody sweeps it up. */
	bool bKept = false;

	/** One that stands on the map from the start. */
	bool IsFromMap() const { return HasAnyFlags(RF_WasLoaded); }
	/** Worth a panel-beater's time. */
	bool IsBent() const;

	const FRANDCarInfo& GetInfo() const { return RANDCars::Info(Model); }
	void SetPaint(const FLinearColor& Color);
	/** Reads the stages into the engine and the tyres. */
	void ApplyTuning() { ApplyMechanicalDamage(); }
	/** After another engine, gearbox or anything else that changes what the car is: its physics is made again. Standing still. */
	void Rebuild();
	float GetTorque() const;
	/** How hard the turbo blows, 0 to 1; less than nought when there is none. */
	float GetSpool() const;
	/** What is in the tank, 0 to 1. Empty, it coughs along. */
	float Fuel = 1.0f;
	/** Times it fires in one turn of the engine. */
	float GetBeat() const { return Fires; }

	FRANDSavedCar Describe() const;
	/** Puts one of his cars back where it was, whole. */
	static ARANDVehicle* Restore(UWorld* World, const FRANDSavedCar& Saved);
	/** A car of this kind there, or null. */
	static ARANDVehicle* Create(UWorld* World, int32 Model, const FLinearColor& Paint, const FTransform& At);

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	bool IsOccupied() const { return DriverCharacter != nullptr || bDriven; }

	// --- Somebody else at the wheel (URANDPursuitDriver) ---------------------

	/** The driver gets in, or out. */
	void SetDriven(bool bNow);
	bool IsDriven() const { return bDriven; }
	/** Pedals 0 to 1, stick -1 left to 1 right: what the keys would do. The brake held at a standstill backs up. */
	void DriveBy(float InThrottle, float InBrake, float InStick, bool bInHandbrake);
	/** Degrees the front wheels turn at full stick, at this speed. */
	float GetSteerLimit() const;
	/** The film camera has the picture: his keys do nothing and the car stops. */
	void SetHeld(bool bOn);
	/** Blue lights. The noise is made by URANDAudio, from the nearest of them. */
	void SetSiren(bool bOn);
	bool IsSirenOn() const { return bSiren; }

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	ARANDCharacter* GetDriver() const { return DriverCharacter; }

	UFUNCTION(BlueprintPure, Category = "Vehicle")
	float GetSpeedKmh() const;

	/** For the ears: engine speed, how hard it is pulling, and how much the tyres are sliding (0 to 1). */
	float GetEngineRpm() const;
	float GetEngineLoad() const;
	float GetTyreSlip() const;

	bool IsHandbrakeOn() const { return bHandbrake; }

	UFUNCTION(BlueprintPure, Category = "Radio")
	URANDRadioComponent* GetRadioComponent() const { return RadioComponent; }

	UFUNCTION(BlueprintPure, Category = "Crash")
	URANDCrashComponent* GetCrashComponent() const { return Crash; }

	/** 1 = factory fresh, 0 = dead engine. */
	UFUNCTION(BlueprintPure, Category = "Crash")
	float GetEngineHealth() const { return EngineHealth; }

	/**
	 * Panel-beaters: straight body, full power, back on its wheels, moved to the
	 * nearest spot where a whole car fits. False when there is none.
	 */
	UFUNCTION(BlueprintCallable, Category = "Crash")
	bool Repair();
	/** Put down somewhere else, standing still and undamaged by the trip. */
	void PlaceAt(const FVector& Location, float Yaw);

	/** The call-out for this much damage. */
	UFUNCTION(BlueprintPure, Category = "Crash")
	float GetRepairCost() const;

	/** Drops Andre out at the driver door and gives him back control. */
	void ExitVehicle();

protected:
	virtual void PreRegisterAllComponents() override;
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crash")
	TObjectPtr<URANDCrashComponent> Crash;

	/** The car's outline for people, bullets and the interaction prompt. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crash")
	TObjectPtr<UBoxComponent> Hull;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> ChaseCamera;

	/** One lamp for both sides: half the cost, and nobody can tell. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<class USpotLightComponent> Headlights;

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

	UPROPERTY() TObjectPtr<UInputAction> RepairAction;
	/** T, in a garage: what can be done to this car. */
	UPROPERTY() TObjectPtr<UInputAction> GarageAction;
	UPROPERTY() TObjectPtr<UInputAction> BoostAction;

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Extras;
	UPROPERTY() TArray<TObjectPtr<class UTextRenderComponent>> Plates;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Glow;
	float Boost = 0.0f;
	bool bWantsBoost = false, bBoosting = false;
	/** The turbo: how far it has spun up, and what the engine was last told to give. */
	float Spool = 0.0f, Given = 0.0f;
	int32 BrakesAt = 0;
	float Blow = 0.0f, BlowFrom = 0.0f, BlowFull = 1.0f, Lag = 0.0f, Fires = 3.0f, FullTorque = 0.0f;
	float SteerShare = 1.0f, HandShare = 1.0f, FrontGrip = 1.0f, RearGrip = 1.0f, FrontBrake = 1.0f, RearBrake = 1.0f;
	void UpdateTurbo(float DeltaSeconds);
	void GiveTorque();
	void UpdateBoost(float DeltaSeconds);
	/** One accident is one injury, however many things he hits before he stands still. */
	double HurtAt = -100.0, ShovedAt = -100.0;
	float HurtSoFar = 0.0f;

	float LastLookTime = -100.0f;
	float EngineHealth = 1.0f;
	float SteerPull = 0.0f;
	float SteerInput = 0.0f;
	float SteerWheel = 0.0f;
	/** Degrees the front wheels have turned themselves toward the slide. */
	float Castor = 0.0f;
	bool bHandbrake = false;
	bool bDriven = false, bSiren = false, bHeld = false;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Beacon;
	UPROPERTY() TArray<TObjectPtr<class UTextRenderComponent>> Lettering;
	FVector WheelShift[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	bool bWheelBent[4] = {};
	/** Wheel mesh against its bone, whose own axes point wherever Epic's rig left them. */
	FTransform WheelRest[4];
	FVector LastVelocity = FVector::ZeroVector;
	/** How far over the car the camera sits; higher behind something tall. */
	float CameraRise = 75.0f;
	float Shake = 0.0f;
	float UpsideDownSeconds = 0.0f;

	UChaosWheeledVehicleMovementComponent* Wheels() const;
	void ConfigurePhysics();
	/** The body, outline, weight and wheels of whichever model it is. */
	void BecomeModel();
	void ConfigureInputMappings();
	void SetParkedState(bool bParked);
	bool IsOnWheels() const;
	/** Which way the rear axle travels against where it points: 0 rolling cleanly, positive to the right. */
	float GetTailSlide() const;
	/** Turns the keys into a front wheel angle that suits the speed and any slide. */
	void UpdateSteering(float DeltaSeconds);
	void SetHandbrake(bool bOn);
	/** Tyre grip from bent suspension and locked wheels. */
	void ApplyGrip();

	void Throttle(const FInputActionValue& Value);
	void Brake(const FInputActionValue& Value);
	void Steer(const FInputActionValue& Value);
	void HandbrakeOn(const FInputActionValue& Value);
	void HandbrakeOff(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void HandleExit(const FInputActionValue& Value);
	void HandleRadio(const FInputActionValue& Value);

	void HandleRepair(const FInputActionValue& Value);
	void HandleGarage(const FInputActionValue& Value);
	void BoostOn(const FInputActionValue& Value);
	void BoostOff(const FInputActionValue& Value);

	/** Hitting someone at speed hurts them, and people notice. */
	void StrikePedestrians();

	/** The hit itself: camera, screen, broken bits. */
	void HandleImpact(float G, FVector Direction);
	/** The bill, once everything has stopped moving. */
	void HandleCrash(float DeltaVKmh, float PeakG);
	/** Further out with every try. bWholeCars: clear of other cars from bumper to bumper, not only of their cabins. */
	bool FindRoomFor(FVector& OutLocation, int32 Tries = 14, bool bWholeCars = false) const;

	/** Reads the bent structure back into engine, steering and wheels. */
	void ApplyMechanicalDamage();
	void PoseWheels();
};

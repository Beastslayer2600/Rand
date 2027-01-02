// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDEveryday.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class ARANDVehicle;
struct FRANDOffer;
struct FRANDPlace;

/** What the city wants from him, as the save keeps it. */
USTRUCT()
struct FRANDEverydayState
{
	GENERATED_BODY()

	UPROPERTY() float FinesDue = 0.0f;
	UPROPERTY() int32 Fines = 0;
	/** The last day his cars are covered. */
	UPROPERTY() int32 InsuredUntil = 0;
};

/**
 * URANDEveryday - what owning a car in Johannesburg comes with: petrol and the man at the pump, car
 * guards, speeding fines, insurance, a number to ring when it will not start, and people at the
 * robots after dark who want the whole thing.
 */
UCLASS()
class RAND_API URANDEveryday : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDEveryday();
	static URANDEveryday* Get(const UObject* WorldContext);

	static constexpr float PerLitre = 24.0f;
	/** Metres from a full tank, for a car of 400 Nm. */
	static constexpr float FullTank = 34000.0f;

	const FRANDEverydayState& GetState() const { return State; }
	void Load(const FRANDEverydayState& In);
	bool IsInsured() const;
	/** A camera has had a look at his own car. */
	void Flash(const ARANDVehicle& Car, float Kmh, float Limit);

	/** Rows for the book on J. */
	void Fill(TArray<FRANDOffer>& Out);
	void AddPlaces(TArray<FRANDPlace>& Out) const;
	const TArray<FVector>& GetPumps() const { return Pumps; }
	ARANDCharacter_NPC* GetGuard() const { return Guard.Get(); }
	/** Two men who want the car, now. */
	bool Hijack();
	/** The car of his that would be brought to him. */
	ARANDVehicle* FindMine() const;
	bool BringCar(FString& Said);
	bool Ride(FString& Said);
	float RideCost() const;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FRANDEverydayState State;
	TArray<FVector> Pumps;
	bool bLaid = false;
	TWeakObjectPtr<ARANDVehicle> Last;
	TWeakObjectPtr<ARANDCharacter_NPC> Guard;
	FVector Was = FVector::ZeroVector;
	float Seconds = 0.0f, Left = 0.0f, Filling = 0.0f, Litres = 0.0f, Halted = 0.0f, NextHijack = 420.0f, NextHawker = 60.0f, NextWarning = 0.0f;
	bool bBroken = false;
	/** What a ride took, put on the clock once it has been paid. */
	int32 Minutes = 0;

	void Lay();
	void Burn(ARANDVehicle& Car, float DeltaTime);
	void AtPump(ARANDCharacter& Him, ARANDVehicle& Car, float DeltaTime);
	void AtRobot(ARANDCharacter& Him, ARANDVehicle& Car, float DeltaTime);
	void GotOut(ARANDCharacter& Him, ARANDVehicle& Car);
	void Settle(ARANDCharacter& Him);
	void GotIn(ARANDCharacter& Him, ARANDVehicle& Car);
	UFUNCTION() void HandleHourPassed(int32 Day, int32 Hour);
};

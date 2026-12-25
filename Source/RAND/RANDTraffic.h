// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDTraffic.generated.h"

class ARANDVehicle;
class UBoxComponent;
class UStaticMeshComponent;

/**
 * ARANDTaxi — a minibus taxi built from boxes. Parked at the rank or driven by
 * ARANDTraffic. The crash solver treats the Taxi tag as 1.9 tonnes that can be
 * shoved, at which point it stops being driven and is just a thing in the road.
 */
UCLASS()
class RAND_API ARANDTaxi : public AActor
{
	GENERATED_BODY()

public:
	ARANDTaxi();
	bool IsKnockedAway() const;
	/** Standing on its wheels again after a bump: ready to be driven on. */
	void Settle();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Taxi") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(VisibleAnywhere, Category = "Taxi") TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};

/**
 * ARANDTrafficCar — a coupe on rails: only meshes and a box, so a street full of
 * them costs little. Becomes a real ARANDVehicle, at the same speed, the moment
 * somebody is about to hit it or pulls the door open.
 */
UCLASS()
class RAND_API ARANDTrafficCar : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDTrafficCar();

	FLinearColor Paint = FLinearColor(0.3f, 0.3f, 0.3f);
	float Speed = 0.0f;

	/** Swaps itself for the full car. Null if there was no room. */
	ARANDVehicle* BecomeReal();
	void ApplyPaint();
	void Roll(float Distance);

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

private:
	UPROPERTY() TObjectPtr<UBoxComponent> Hull;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Chassis;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Glass;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tyres;
	float Turned = 0.0f;
};

/**
 * ARANDTraffic — drives taxis and coupes round the streets of URANDCity near the player. Keeps left, takes
 * turns at the junctions one car at a time, and stops for whoever is in the road.
 */
UCLASS()
class RAND_API ARANDTraffic : public AActor
{
	GENERATED_BODY()

public:
	ARANDTraffic();

	/** Traffic is only ever round the player: put down out of his way within the first, taken off beyond the second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float Near = 15000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float Far = 23000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float LaneOffset = 330.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float JunctionHalf = 860.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") int32 Cars = 12;

	/** How many are on the road, and how far they have driven altogether (for the playtest bot). */
	int32 CountMoving() const;
	AActor* FindDriving(TSubclassOf<AActor> Kind) const;
	double TotalDistance = 0.0;
	/** One line per driver: where, how fast, what for. */
	TArray<FString> Describe() const;

	/** A real car that came off the traffic: swept up once he has left it behind. */
	void Adopt(ARANDVehicle* Car) { if (Car) Abandoned.AddUnique(Car); }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FDriver
	{
		TWeakObjectPtr<AActor> Body;
		mutable TWeakObjectPtr<AActor> InFront;      // who or what it last stopped for
		int32 X = 0, Y = 0, Dir = 0, NextDir = 0;   // heading for junction X,Y; leaving it towards NextDir
		float Along = 0.0f;                          // distance on the current piece
		bool bTurning = false;
		FVector Off = FVector::ZeroVector;           // still this far off its line after a bump
		float OffYaw = 0.0f, Rest = 0.0f;
		float Speed = 0.0f, Cruise = 1100.0f, Clear = 0.0f, Waited = 0.0f, NextLook = 0.0f, Stuck = 0.0f;
	};
	TArray<FDriver> Drivers;
	TArray<FDriver> Shaken;                          // taxis somebody hit, until they drive on or are swept up
	void Recover(float Dt);
	TMap<int32, int32> Junctions;                    // junction -> driver holding it
	TArray<TWeakObjectPtr<ARANDVehicle>> Abandoned;
	float RefillIn = 5.0f;

	FVector2D Entry(int32 X, int32 Y, int32 Dir) const;
	FVector2D Exit(int32 X, int32 Y, int32 Dir) const;
	int32 PickTurn(int32 X, int32 Y, int32 Dir) const;
	bool AddDriver(bool bAnywhere);
	void Drive(int32 Index, float Dt);
	float LookAhead(FDriver& D) const;
	void MakeRoomForCrashes();
	void Tidy();
};

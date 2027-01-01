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
 * ARANDTaxi — a minibus taxi. Parked at the rank or driven by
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
	UPROPERTY(VisibleAnywhere, Category = "Taxi") TObjectPtr<UStaticMeshComponent> Body;
};

/**
 * ARANDTrafficCar — a car on rails: only meshes and a box, so a street full of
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
	/** Which car: RANDCars. ApplyPaint reads it. */
	int32 Model = 0;
	float Speed = 0.0f;
	/** At the kerb with nobody in it. */
	bool bParked = false;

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
	/** Cars standing at the kerbs near him: anybody's, until he takes one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") int32 MostParked = 16;

	/** How many are on the road, and how far they have driven altogether (for the playtest bot). */
	int32 CountMoving() const;
	int32 CountParked() const { return Parked.Num(); }
	AActor* FindDriving(TSubclassOf<AActor> Kind) const;
	/** Somebody is at the wheel, and it is not parked. */
	bool IsDriving(const AActor* Car) const { return Drivers.ContainsByPredicate([Car](const FDriver& D) { return D.Body == Car; }); }
	ARANDTrafficCar* FindParked(const FVector& To) const;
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
		int32 Road = 0, To = 0, Next = 0;            // on this road, heading for that junction, leaving it by the next road
		int32 Pick = 0;                              // which lane he likes, from the kerb, where there is a choice
		float Haste = 1.0f;                          // his own idea of the speed limit
		float Along = 0.0f;                          // distance on the current piece
		bool bTurning = false;
		bool bHolds = false;                         // the junction ahead is his to cross
		float Pause = 0.0f;                          // a taxi letting somebody out, wherever it happens to be
		FVector Off = FVector::ZeroVector;           // still this far off its line after a bump
		float OffYaw = 0.0f, Rest = 0.0f;
		float Aside = 0.0f;                          // 0 to 1: over to the left, for blue lights
		float Through = 0.0f;                        // until then he squeezes past the others on the junction
		float Speed = 0.0f, Cruise = 1100.0f, Clear = 0.0f, Waited = 0.0f, NextLook = 0.0f, Stuck = 0.0f;
	};
	TArray<FDriver> Drivers;
	TArray<FDriver> Shaken;                          // taxis somebody hit, until they drive on or are swept up
	void Recover(float Dt);
	/** Somebody is crossing the junction ahead whose way would cut this one's. */
	bool IsTaken(const FDriver& D) const;
	/** He waits on a junction for somebody who, one way or another, waits for him; of all in that ring he is the one to go. */
	bool IsInRing(int32 Index) const;
	/** Nobody is ahead of him in his lane. */
	bool IsFirst(const FDriver& D) const;
	bool bRobotsWork = true;                         // not during load shedding: then everybody takes turns
	struct FParkedCar { TWeakObjectPtr<ARANDTrafficCar> Body; int32 Slot = 0; };
	TArray<FParkedCar> Parked;
	TArray<FVector2D> KeepClear;                     // shop doors and the like: nobody parks there
	float KerbIn = 0.0f, SirensIn = 0.0f;
	TArray<FVector2D> Sirens;                        // police cars with their lights on
	void WatchKerbs(bool bFirst);
	/** Where he was a moment ago: streets away means he has only just arrived here. */
	FVector Was = FVector::ZeroVector;
	TArray<TWeakObjectPtr<ARANDVehicle>> Abandoned;
	float RefillIn = 5.0f;

	FVector2D OnLane(int32 Road, int32 To, double Gone, int32 Pick, FVector2D* OutWay = nullptr) const;
	static bool LeadsNowhere(int32 Road);
	/** From the line of the junction behind to the line of the one ahead. */
	double DriveLength(int32 Road, int32 To) const;
	int32 PickTurn(int32 Road, int32 To) const;
	bool AddDriver(bool bAnywhere);
	void Drive(int32 Index, float Dt);
	float LookAhead(FDriver& D) const;
	void MakeRoomForCrashes();
	void Tidy();
	/** Every body stays loaded: a street must not stutter when a new kind of car turns up. */
	UPROPERTY() TArray<TObjectPtr<class UStaticMesh>> Bodies;
};

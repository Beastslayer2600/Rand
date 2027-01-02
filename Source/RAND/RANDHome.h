// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDCars.h"
#include "RANDHome.generated.h"

class ARANDCharacter;
class ARANDHomePlot;
class ARANDVehicle;
struct FRANDOffer;

/** What can be added to Highveld House. The order is the order in the save. */
enum class ERANDUpgrade : uint8 { Guards, Solar, Armoury, Workshop, Bays, Gym, Garden, Num };

struct FRANDUpgradeInfo
{
	const TCHAR* Name;
	const TCHAR* Line;
	float Price;
	/** The actors on the map that turn up with it: "Home_" and this. */
	const TCHAR* Part;
};

/**
 * URANDHomeComponent — what is his behind his own walls.
 *
 * Inside the garden of a house he owns he is safe: the police stop at the gate and go,
 * the other rank's men turn round, and the street forgets him faster. A car left in one
 * of the bays becomes his for good. The house book by the front door adds to the house.
 */
UCLASS()
class RAND_API URANDHomeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDHomeComponent();
	static URANDHomeComponent* Get(const UObject* WorldContext);

	static const TCHAR* const House;   // Highveld House
	static const TCHAR* const Plot;    // Parktown plot

	/** Behind walls that are his. */
	static bool IsHisGround(const UObject* WorldContext, const FVector& At);
	/** Andre is, on foot or in a car. */
	static bool IsSafe(const UObject* WorldContext);

	static const FRANDUpgradeInfo& Info(ERANDUpgrade What);
	bool Has(ERANDUpgrade What) const { return (Upgrades & (1 << static_cast<int32>(What))) != 0; }
	void Add(ERANDUpgrade What);
	int32 GetUpgrades() const { return Upgrades; }
	int32 GetWalls() const { return Walls; }
	void SetWalls(int32 Paint);
	void Load(int32 InUpgrades, int32 InWalls);

	/** Under a garage roof of his. */
	bool InGarage(const FVector& At) const;
	int32 GetBays() const;
	int32 CountKept() const;
	/** Every car of his that is not already there, put in a free bay. How many came. */
	int32 BringCarsHome();
	/** The house's cars, as a save wants them. */
	TArray<FRANDSavedCar> DescribeCars() const;
	void RestoreCars(const TArray<FRANDSavedCar>& Cars);

	/** The rows of the house book. */
	void FillBook(TArray<FRANDOffer>& Out);
	/** He has slept in his own bed. */
	void HandleRested(ARANDCharacter& Him);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	int32 Upgrades = 0, Walls = 0;
	bool bWasSafe = false, bToldFull = false;
	UPROPERTY() TArray<TObjectPtr<class ARANDCharacter_NPC>> Guards;

	void ShowParts();
	void WatchGarage();
	/** The one-off: there as soon as he has a garage, and at whichever of his houses he comes home to. */
	void WatchEgoli();
	float EgoliIn = 6.0f;
	bool bToldNoRoom = false;
	void WatchGuards();
	TArray<FTransform> FreeBays() const;
};

/** The gate in a garden wall. Slides open for him, on foot or in a car, and shuts behind him. Until the place is his it stands open. */
UCLASS()
class RAND_API ARANDGate : public AActor
{
	GENERATED_BODY()

public:
	ARANDGate();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FString HouseName;
	/** 0 shut, 1 out of the way. */
	float GetOpen() const { return Open; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Gate") TObjectPtr<class UStaticMeshComponent> Leaf;
	UPROPERTY(VisibleAnywhere, Category = "Gate") TObjectPtr<class UBoxComponent> Bar;
	float Open = 0.0f;
	bool bMoving = false;
};

/** On the table by the front door: what has been done to the house, and what could be. */
UCLASS()
class RAND_API ARANDHouseBook : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDHouseBook();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "House") FString HouseName;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

private:
	UPROPERTY(VisibleAnywhere, Category = "House") TObjectPtr<class UBoxComponent> Reach;
	UPROPERTY(VisibleAnywhere, Category = "House") TObjectPtr<class UStaticMeshComponent> Book;
};

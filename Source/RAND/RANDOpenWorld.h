// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDOpenWorld.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class ARANDVehicle;
class ARANDWaypoint;
class AStaticMeshActor;
class URANDTrip;
struct FRANDPlace;

/** What he has seen and found, as the save keeps it. */
USTRUCT()
struct FRANDWorldFound
{
	GENERATED_BODY()

	/** One bit for each sight. */
	UPROPERTY() int32 Sights = 0;
	/** Krugerrands picked up. */
	UPROPERTY() TArray<int32> Coins;
	/** The best speed past each camera, km/h. */
	UPROPERTY() TArray<float> Cameras;
	UPROPERTY() int32 Deeds = 0;
};

/** Something that happens to him on the way somewhere. */
enum class ERANDHappening : uint8 { None, Lift, Snatch, Breakdown, Race, Num };

/**
 * URANDOpenWorld - what makes the way there worth it: people who want something from him, sights
 * that pay the first time he reaches them, cameras to beat and gold lying about. Nothing of it
 * belongs to the story and none of it starts while the police or a clock are after him.
 */
UCLASS()
class RAND_API URANDOpenWorld : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDOpenWorld();
	static URANDOpenWorld* Get(const UObject* WorldContext);

	static constexpr int32 NumCoins = 30;
	static constexpr int32 NumCameras = 12;
	static int32 NumSights();

	const FRANDWorldFound& GetFound() const { return Found; }
	void Load(const FRANDWorldFound& In);
	/** Of everything there is to see and find, 0 to 100. */
	int32 GetPercent() const;
	void AddPlaces(TArray<FRANDPlace>& Out) const;

	/** Now, if there is room for it round here. */
	bool Start(ERANDHappening What);
	ERANDHappening GetNow() const { return Now; }
	void Stop();
	/** Nothing and nobody is after him just now: something may happen. */
	bool IsFree(const ARANDCharacter& Him) const;
	FVector GetSpot() const { return Spot; }
	FVector GetGoal() const { return Goal; }
	ARANDCharacter_NPC* GetSomebody() const { return Somebody.Get(); }
	URANDTrip* GetRival() const { return Rival.Get(); }
	int32 GetStage() const { return Stage; }
	FVector GetSight(int32 Index) const;
	bool GetCamera(int32 Index, FVector& OutAt, FVector2D& OutWay) const;
	FVector GetCoinNear() const { return Coin.IsValid() ? CoinAt : FVector::ZeroVector; }
	FVector GetCoinAbout(int32 Index) const { return CoinSpots.IsValidIndex(Index) ? FVector(CoinSpots[Index], 0.0) : FVector::ZeroVector; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FRANDWorldFound Found;
	struct FCamera { FVector2D At, Way; double Half; };
	TArray<FCamera> Cameras;
	TArray<FVector2D> CoinSpots;
	TWeakObjectPtr<AActor> Coin;
	FVector CoinAt = FVector::ZeroVector;
	int32 CoinIndex = INDEX_NONE;
	FVector Was = FVector::ZeroVector;
	float Seconds = 0.0f;

	ERANDHappening Now = ERANDHappening::None;
	int32 Stage = 0;
	float NextAt = 40.0f, StageFor = 0.0f, TimeLeft = 0.0f, NextLine = 0.0f, Far = 0.0f, Stake = 0.0f, Health = 0.0f;
	bool bTrap = false, bMyPin = false;
	FVector Spot = FVector::ZeroVector, Goal = FVector::ZeroVector;
	TWeakObjectPtr<ARANDCharacter_NPC> Somebody, Victim;
	TWeakObjectPtr<ARANDVehicle> Their;
	TWeakObjectPtr<URANDTrip> Rival;
	UPROPERTY() TObjectPtr<ARANDWaypoint> Point;

	void Lay();
	/** A piece of pavement beside a street, so far from him. */
	bool FindKerb(const FVector& From, double Least, double Most, bool bHighway, FVector& OutKerb, FTransform& OutLane) const;
	ARANDCharacter_NPC* Person(const FVector& At, uint8 Type, const TCHAR* Name);
	AStaticMeshActor* Thing(const TCHAR* Mesh, const FVector& At, const FRotator& Turn, const FVector& Scale, const FLinearColor& Color, float Glow) const;
	void PutPoint(const FVector& At, const FString& Name);
	void Finish(bool bGood, const FString& Title, const FString& Line, float Pay);
	void WatchSights(const ARANDCharacter& Him);
	void WatchCameras(const ARANDCharacter& Him);
	void WatchCoins(ARANDCharacter& Him);
	void Happen(ARANDCharacter& Him, float DeltaTime);
};

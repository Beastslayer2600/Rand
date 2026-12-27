// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "RANDStreetLife.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class UTextRenderComponent;

/** What somebody stands there for. Board is nobody: a headline board on a lamp post. */
UENUM(BlueprintType)
enum class ERANDSpot : uint8 { Fruit, Sweets, Phones, Hair, Mielies, Waiting, Guard, Board, Num };

/** Every place in the city with somebody at it. Written by make_marshalltown.py, one of them on the map. */
UCLASS()
class RAND_API ARANDSpots : public AActor
{
	GENERATED_BODY()

public:
	ARANDSpots();

	UFUNCTION(BlueprintCallable, Category = "Street")
	void Add(ERANDSpot Kind, FVector At, float Yaw);

	UPROPERTY() TArray<ERANDSpot> Kinds;
	UPROPERTY() TArray<FVector> Places;
	UPROPERTY() TArray<float> Yaws;

private:
	UPROPERTY(VisibleAnywhere, Category = "Street") TObjectPtr<USceneComponent> Root;
};

/** What a hawker sells. */
struct FRANDWares
{
	const TCHAR* Prompt;
	const TCHAR* Thanks;
	float Price;
	float Heals;
	float StreetHeat;     // off his description
	float PaperHeat;      // off the Hawks' file
};

/**
 * URANDStreetLife - the people who are always in the same place: hawkers at their tables, somebody
 * waiting for a bus, a guard at a boom. Only those near him exist. They pack up after dark. It
 * also writes the headline boards within reading distance.
 */
UCLASS()
class RAND_API URANDStreetLife : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDStreetLife();

	static const FRANDWares* WaresOf(ERANDSpot Kind);
	/** Buys what this one sells, if he can pay. */
	static void Buy(ARANDCharacter_NPC& Seller, ARANDCharacter& Him);
	/** Why not, or nothing: a haircut in the middle of a chase, or a second one the same day. */
	static FString WhyNot(ERANDSpot Kind, const ARANDCharacter& Him);

	int32 CountPeople() const;
	/** For the playtest: where the nearest one of a kind is. */
	bool FindNearest(ERANDSpot Kind, const FVector& To, FVector& OutAt, float& OutYaw) const;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY() TObjectPtr<ARANDSpots> Spots;
	UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Words;
	TMap<int32, TWeakObjectPtr<ARANDCharacter_NPC>> There;
	TArray<int32> OnBoard;
	/** The day he last bought one of each: what helps against the police does so once a day. */
	int32 BoughtOn[static_cast<int32>(ERANDSpot::Num)] = {};

	/** Where he was a moment ago: if that is streets away he has just arrived, and they were here all along. */
	FVector Was = FVector(1.0e9);
	void WatchPeople(const FVector& Him, bool bArrived);
	void WatchBoards(const FVector& Him);
};

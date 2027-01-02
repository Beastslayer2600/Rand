// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WantedComponent.h"
#include "RANDWantedResponseComponent.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class URANDPursuitDriver;
enum class ERANDArea : uint8;

/**
 * URANDWantedResponseComponent - the desk. Decides who goes out for Andre: how many cars, from
 * where and how soon, when a street is closed off, and when an officer standing over him has him
 * in cuffs. What a car or an officer does once out is their business (URANDPursuitDriver, the NPC
 * controller). Also what the slower files do: Hawks raids, and people sent by the other rank.
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDWantedResponseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDWantedResponseComponent();

	/** Cars after him at Wanted, and at Manhunt and worse. */
	static constexpr int32 CarsAtWanted = 2;
	static constexpr int32 CarsAtManhunt = 3;
	/** Police cars on the map at most, empty ones and roadblocks included. */
	static constexpr int32 MostCars = 7;
	/** Officers on foot at most, crews that got out included. */
	static constexpr int32 MostOnFoot = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Response")
	float SpawnRadius = 1800.0f;

	/** How long the first car takes to reach this part of town. */
	static float ResponseSeconds(ERANDArea Area);

	/** A save has been loaded: whoever was after him belongs to the life he just left. */
	void Reset();

	/** They were round the corner anyway: the first car is there in this many seconds. */
	void Hurry(float Seconds);

	/** The other rank sends this many people, with guns to match how much they mind. */
	void SendEnforcers(EHeatLevel Level);
	/** The same men, without a word on the phone, coming from round a corner near there. */
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> SendCrew(EHeatLevel Level, const FVector& Around, float Seconds);

	/** An officer who got out of his car: from now on he is sent home with the rest. */
	void Adopt(ARANDCharacter_NPC* One);

	/** Every police car that is out, the ones going home included. */
	TArray<URANDPursuitDriver*> GetCars() const;
	int32 CountOnFoot() const;
	/** One of those sent after him, and not somebody who happens to walk his beat there. */
	bool Has(const ARANDCharacter_NPC* One) const { return ActiveUnits.Contains(One); }
	int32 GetRoadblocks() const { return Roadblocks; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TArray<TObjectPtr<ARANDCharacter_NPC>> ActiveUnits;

	TArray<TWeakObjectPtr<URANDPursuitDriver>> Cars;
	double NextCar = 0.0, NextBlock = 0.0, NextRadio = 0.0, FailedSince = 0.0;
	/** When there were last as many cars on him as there should be, and how many this chase has had. */
	double FullAt = 0.0;
	int32 CarsSent = 0;
	int32 Roadblocks = 0;
	bool bCalledOut = false, bHadHim = false;

	FTimerHandle PulseTimer;

	/** Once a second. */
	UFUNCTION()
	void Pulse();

	UFUNCTION()
	void HandleHeatChanged(EAgency Agency, EHeatLevel OldLevel, EHeatLevel NewLevel);
	void HandleEscaped();
	/** Somebody has seen the car race past. */
	void HandleCaller();
	bool bToldToSlow = false;

	void Dispatch(const ARANDCharacter& Him, EHeatLevel Level);
	/** Somewhere on a street near him that he cannot see, nose towards him. */
	bool FindRoad(const ARANDCharacter& Him, float Nearest, float Furthest, bool bAhead, FTransform& Out) const;
	/** Two cars across the street he is driving along, far enough on to see them in time. */
	bool CloseTheRoad(const ARANDCharacter& Him);
	/** What control tells the cars, for him to overhear. */
	void Radio(const FString& Words, bool bUrgent = false);
	void FollowOnRadio(const ARANDCharacter& Him);

	/** Officers standing over him: hold still and he is arrested, move and he may not be. */
	void CheckArrest();
	FTimerHandle ArrestTimer;
	float HeldSeconds = 0.0f;

	/** What the slower files do: the Hawks raid businesses, the other rank sends people. */
	UFUNCTION()
	void HandleHourPassed(int32 Day, int32 Hour);
	bool bHawksWarned = false;

	void BindToPlayer();
	void StandDown();
	void DespawnAll();
	ARANDCharacter_NPC* SpawnUnit(const FVector& Around, float Nearest);
};

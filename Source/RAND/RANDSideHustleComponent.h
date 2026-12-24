// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDSideHustleComponent.generated.h"

class ARANDWaypoint;

/**
 * URANDSideHustleComponent — small jobs that arrive by phone. Saying yes puts a
 * green marker on the map: collect something, take it somewhere, get paid. They
 * run beside the story and never block it.
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDSideHustleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDSideHustleComponent();

	static URANDSideHustleComponent* Get(const UObject* WorldContext);

	/** A save is being loaded: whatever was on offer or under way is gone. */
	void ResetOffer();

	/** Texts him a job now: a given one, or any of them. False while the phone is waiting for another answer. */
	bool OfferJob(int32 Which = INDEX_NONE);
	/** Bra Mike does not text strangers: he comes in with mission 3. */
	static bool KnowsMike(const UObject* Context);
	/** What a save has to remember: the job he is on (-1 for none) and whether he has the goods. */
	int32 GetRunning() const { return Running; }
	bool IsCarrying() const { return bCarrying; }
	void Resume(int32 Job, bool bInCarrying);
	bool IsBusy() const { return Offered != INDEX_NONE || Running != INDEX_NONE; }
	static int32 NumJobs();

protected:
	virtual void BeginPlay() override;

private:
	/** -1 nothing; else an index into the job list. */
	int32 Offered = INDEX_NONE;
	int32 Running = INDEX_NONE;
	bool bCarrying = false;
	int32 HoursSinceOffer = 1;
	UPROPERTY() TObjectPtr<ARANDWaypoint> Point;

	UFUNCTION() void HandleHourPassed(int32 Day, int32 Hour);
	UFUNCTION() void HandlePhoneOption(FName ActionId);
	void BindPhone();
	void NextLeg();
	void Reached();

	FTimerHandle BindTimer;
};

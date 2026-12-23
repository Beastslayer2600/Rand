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
	void OfferJob();
	void NextLeg();
	void Reached();

	FTimerHandle BindTimer;
};

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDAct3Director.generated.h"

/** URANDAct3Director — the last act, and the sum of everything he said yes to. */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDAct3Director : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDAct3Director();

	static const FName Mission9ID;
	static const FName Mission10ID;
	static const FName Mission11ID;

	/** Starts one of ours by name, fresh or from a save. */
	bool ResumeMission(FName MissionID);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandleMissionComplete(FName MissionID);
	UFUNCTION() void HandlePhoneOption(FName ActionId);
	void Bind();
	void StartMission9();
	void StartMission10();
	void StartMission11();
	void Finish();

	/** What he did with everything he had seen, if nobody offered him the seat. */
	bool bTold = false;
	FTimerHandle BindTimer;
};

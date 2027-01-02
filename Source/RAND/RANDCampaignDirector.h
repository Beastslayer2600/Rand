// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDCampaignDirector.generated.h"

/**
 * URANDCampaignDirector — acts 1 and 2. Writes each mission as a list of steps
 * for URANDMissionSteps, and settles what every phone answer costs and earns.
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDCampaignDirector : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Once in a lifetime: enough for the house on the hill, and something over to furnish it. */
	static constexpr float Inheritance = 400000.0f;
	void Inherit(bool bTellHim);
	/** What he has made himself: his money, and the house it may have gone into, without the inheritance. */
	static float Earned(const class ARANDCharacter* Player);

	URANDCampaignDirector();

	static const FName Mission2ID;
	static const FName Mission3ID;
	static const FName Mission4ID;
	static const FName Mission5ID;
	static const FName Mission6ID;
	static const FName Mission7ID;
	static const FName Mission8ID;

	/** Starts one of ours by name, fresh or from a save. False if it is not one of ours. */
	bool ResumeMission(FName MissionID);

	/** "Three weeks later": a black card, days that go by, and then the next mission. */
	/** A save is being loaded: the next chapter that was on its way is not this life's. */
	void CancelLater();
	void Later(const FString& Title, const FString& Detail, int32 Days, int32 Hour, FName Next);

	/** The opening beat has run (money seeded, phone bound), so a save can be applied over it. */
	bool IsReady() const { return bSeeded; }

protected:
	virtual void BeginPlay() override;

private:
	bool bSeeded = false;
	/** Mission 8, for this attempt: what fighting costs is charged once it is over, so a reload cannot charge it twice. */
	bool bFoughtDocket = false;
	FTimerHandle KickTimer;
	FTimerHandle MessageTimer;
	FTimerHandle LaterTimer;

	UFUNCTION() void Kickoff();
	UFUNCTION() void HandleMissionComplete(FName MissionID);
	UFUNCTION() void HandlePhoneOption(FName ActionId);

	void SeedStartingLife();
	void EnsureConsultationExists();
	void BindPhone();

	/** The first parcel and the chase after it, from the phone answer or from a save made after it. */
	TArray<struct FRANDStep> FirstParcel();

	void StartMission2();
	void StartMission3();
	void StartMission4();
	void StartMission5();
	void StartMission6();
	void StartMission7();
	void StartMission8();
	void FinishAct1();
	void FinishAct2();
};

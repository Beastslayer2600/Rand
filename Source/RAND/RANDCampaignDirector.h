// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DialogueComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCampaignDirector.generated.h"

class ARANDCharacter_NPC;
class AActor;

UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDCampaignDirector : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDCampaignDirector();

	static const FName Mission2ID;
	static const FName Mission3ID;
	static const FName Mission4ID;
	static const FName Mission5ID;
	static const FName Mission6ID;
	static const FName Mission7ID;
	static const FName Mission8ID;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetAct1Index() const { return ActIndex; }

	/** Picks the campaign up at a mission from a save. False if it is not one of ours. */
	bool ResumeMission(FName MissionID);

	/** The opening beat has run (money seeded, phone bound), so a save can be applied over it. */
	bool IsReady() const { return bSeeded; }

protected:
	virtual void BeginPlay() override;

private:
	int32 ActIndex = 1;
	bool bSeeded = false;

	UPROPERTY() TObjectPtr<ARANDCharacter_NPC> ActiveNPC;
	UPROPERTY() TObjectPtr<AActor> ActiveTriggerActor;

	FTimerHandle KickTimer;
	FTimerHandle MessageTimer;

	UFUNCTION() void Kickoff();
	UFUNCTION() void HandleMissionComplete(FName MissionID);
	UFUNCTION() void HandlePhoneOption(FName ActionId);

	void SeedStartingLife();
	void EnsureConsultationExists();
	void BindPhone();

	void StartMission2();
	void StartMission3();
	void StartMission4();
	void StartMission5();
	void FinishAct1();
	void StartMission6();
	void StartMission7();
	void StartMission8();
	void FinishAct2();

	/** Puts someone to talk to at a named place in the level (or near Andre if it is missing). */
	void SpawnTalkObjective(const FString& NPCName, const FText& Line, FName Place);
	void PayForTalk(int32 FinishedAct);

	UFUNCTION() void CompleteActiveTalk();

	void Send(const FString& Sender, const FText& Text);
	void SendChoice(const FString& Sender, const FText& Text,
		const FText& ALabel, FName AId, const FText& BLabel, FName BId);
};

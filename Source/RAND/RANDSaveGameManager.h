// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDSaveGameManager.generated.h"

class UInputMappingContext;
class UInputAction;

UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDSaveGameManager : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDSaveGameManager();

	/** His own slot, or the autosave beside it. False when there was nothing safe to write. */
	bool SaveGame(bool bAuto = false);

	bool LoadGame(const FString& Slot);

	/** The story from its first morning, with everything he owns. The game as it was is kept under another name. */
	bool StoryAgain(FString& Said);
	static FString BeforeSlot();
	/** The title screen: his other game, the one he kept, changes places with the one he is playing. Names the slot to load. */
	static FString SwapLives();

	/** The level was reopened to load something: true once, for the title screen to step aside. */
	static bool TakeLoadOnArrival(FString& OutSlot);

	/** Loads as soon as the campaign has finished its opening beat ("Continue" on the title). */
	void LoadWhenReady(const FString& Slot);

	/** Somebody is out to kill him: a save now would be a way out of the fight. */
	bool AreRivalsAfterHim() const;

protected:
	virtual void BeginPlay() override;

private:
	/** This playthrough; a load carries on with the saved one's. */
	FGuid Run;
	/** A save is waiting for the opening beat: until it is in, there is nothing here worth saving. */
	bool bLoadPending = false;
	bool IsReady() const;

	void SetupInput();
	void RestoreCampaign(FName MissionID);

	UFUNCTION()
	void HandleManualSave();

	UFUNCTION()
	void HandleManualLoad();

	UFUNCTION()
	void HandleHourPassed(int32 Day, int32 Hour);

	UPROPERTY()
	TObjectPtr<UInputMappingContext> SaveMappingContext;

	UPROPERTY()
	TObjectPtr<UInputAction> SaveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LoadAction;

	FTimerHandle InputSetupTimer;
	FTimerHandle LoadTimer;
	static FString LoadOnArrival;
};

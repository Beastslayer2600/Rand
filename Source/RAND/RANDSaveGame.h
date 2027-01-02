// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "RANDCareerComponent.h"
#include "RANDInventoryComponent.h"
#include "RANDCars.h"
#include "RANDEmpire.h"
#include "RANDEveryday.h"
#include "RANDOpenWorld.h"
#include "RANDSaveGame.generated.h"

UCLASS()
class RAND_API URANDSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Playtest runs (-RANDPlaytest) use their own slot, so the bot never touches a real save. */
	static FString GetSlotName(bool bAuto = false);

	/** Whichever of his own save and the autosave is newer; empty when there is neither. */
	static FString GetNewestSlot();

	UPROPERTY() float Balance = 0.0f;
	UPROPERTY() TArray<FRANDTransaction> TransactionLog;
	UPROPERTY() TArray<FRANDBusiness> OwnedBusinesses;
	UPROPERTY() float HeatSAPS = 0.0f;
	UPROPERTY() float HeatHawks = 0.0f;
	UPROPERTY() float HeatRivals = 0.0f;
	UPROPERTY() int32 Day = 1;
	UPROPERTY() int32 Hour = 8;
	UPROPERTY() int32 Minute = 0;
	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() bool bAcceptedBribe = false;
	UPROPERTY() ERANDCareerStage CareerStage = ERANDCareerStage::Consultant;
	UPROPERTY() ERANDEnding Ending = ERANDEnding::None;
	UPROPERTY() TArray<float> ContactStandings;
	UPROPERTY() bool bArmed = false;
	UPROPERTY() float InflationMultiplier = 1.0f;
	UPROPERTY() bool bSARSInvestigation = false;
	UPROPERTY() TArray<ERANDItem> Inventory;
	UPROPERTY() FName ActiveMission;
	UPROPERTY() FDateTime SavedAt;
	/** Which playthrough this belongs to: F9 never jumps into another one. */
	UPROPERTY() FGuid Run;
	UPROPERTY() bool bEndingShown = false;
	UPROPERTY() int32 Dirt = 0;
	UPROPERTY() TArray<FName> Facts;
	UPROPERTY() TArray<FRANDEvidence> Evidence;
	UPROPERTY() int32 DarkUntilDay = 0;
	UPROPERTY() int32 DarkUntilHour = 0;
	UPROPERTY() bool bFiledThisWeek = false;
	UPROPERTY() int32 LastFiledDay = 0;
	UPROPERTY() int32 SideJob = -1;
	UPROPERTY() bool bSideCarrying = false;
	UPROPERTY() int32 Mag = 12;
	UPROPERTY() int32 Reserve = 24;
	/** The guns, since there is more than one. Empty lists mean a save from before that. */
	UPROPERTY() int32 GunsCarried = 0;
	UPROPERTY() int32 GunsKnown = 0;
	UPROPERTY() int32 GunInHand = 0;
	UPROPERTY() TArray<int32> GunMags;
	UPROPERTY() TArray<int32> GunReserves;
	UPROPERTY() int32 RangeBest = 0;
	/** The day he last emptied the yard behind the rank. */
	UPROPERTY() int32 TurfTakenDay = 0;
	/** The day the crew there fell and he left the money lying. */
	UPROPERTY() int32 TurfFellDay = 0;
	/** Bra Mike has warned him about it. */
	UPROPERTY() bool bTurfTold = false;
	/** His oupa's estate has paid out. Saves from before there was one get it when they are loaded. */
	UPROPERTY() bool bInherited = false;
	/** His cars, wherever they stand. */
	UPROPERTY() TArray<FRANDSavedCar> Cars;
	/** Highveld House: what has been added to it, and the colour of its walls. */
	UPROPERTY() int32 HouseUpgrades = 0;
	UPROPERTY() int32 HouseWalls = 0;
	/** What he has built in Parktown: a letter for every square. */
	UPROPERTY() FString PlotPlan;
	UPROPERTY() int32 PlotCoat = 0;
	/** Who holds which part of town, and what he has seen and found. */
	UPROPERTY() FRANDEmpireState Empire;
	UPROPERTY() FRANDEverydayState Everyday;
	UPROPERTY() FRANDWorldFound World;
	UPROPERTY() float Armour = 0.0f;
	UPROPERTY() int32 Kits = 0;
	UPROPERTY() int32 Outfit = 0;
};

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDMissionManager.generated.h"

/** Lifecycle state of a mission. */
UENUM(BlueprintType)
enum class EMissionStatus : uint8
{
	Inactive	UMETA(DisplayName = "Inactive"),
	Active		UMETA(DisplayName = "Active"),
	Complete	UMETA(DisplayName = "Complete"),
	Failed		UMETA(DisplayName = "Failed"),
};

/** A single objective within a mission. */
USTRUCT(BlueprintType)
struct FRANDObjective
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	FText ObjectiveText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	bool bIsComplete = false;

	/** Optional objectives don't block mission completion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	bool bIsOptional = false;
};

/** A mission: an identifier, display name, ordered objectives, and status. */
USTRUCT(BlueprintType)
struct FRANDMission
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	FName MissionID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	FText MissionName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	TArray<FRANDObjective> Objectives;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	EMissionStatus Status = EMissionStatus::Inactive;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMissionStarted, FName, MissionID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnObjectiveComplete, FName, MissionID, int32, ObjectiveIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMissionComplete, FName, MissionID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMissionFailed, FName, MissionID);

/**
 * URANDMissionManager — lives on ARANDGameMode and tracks all missions.
 *
 * Missions are registered (definition + objectives), then driven via
 * StartMission / CompleteObjective / CompleteMission / FailMission. Completing
 * the last required objective auto-completes the mission. One mission is
 * "active" at a time for HUD display.
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDMissionManager : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDMissionManager();

	/** Resolves the manager from the active game mode. */
	static URANDMissionManager* Get(const UObject* WorldContext);

	// --- Registration / flow ------------------------------------------------

	/** Add (or replace) a mission definition keyed by its MissionID. */
	UFUNCTION(BlueprintCallable, Category = "Mission")
	void RegisterMission(const FRANDMission& Mission);

	/** Marks a registered mission Active and becomes the displayed mission. */
	UFUNCTION(BlueprintCallable, Category = "Mission")
	bool StartMission(FName MissionID);

	/** Marks one objective complete; auto-completes the mission when all required objectives are done. */
	UFUNCTION(BlueprintCallable, Category = "Mission")
	bool CompleteObjective(FName MissionID, int32 ObjectiveIndex);

	UFUNCTION(BlueprintCallable, Category = "Mission")
	bool CompleteMission(FName MissionID);

	UFUNCTION(BlueprintCallable, Category = "Mission")
	bool FailMission(FName MissionID);

	/** Clears the active mission without completing it (a save is taking over). */
	void AbandonActive() { ActiveMissionID = NAME_None; ObjectiveTarget = nullptr; }

	/** One more objective on a mission that is already running. */
	void AddObjective(FName MissionID, const FText& Text);

	/** The mission that starts next, during the pause between two of them. */
	void SetPending(FName MissionID) { PendingMissionID = MissionID; }

	/** Where the story is: the running mission, or the one about to start. */
	/** He lost what he fetched: that step is to do again. */
	void ReopenObjective(FName MissionID, int32 ObjectiveIndex);

	FName GetStoryPosition() const { return ActiveMissionID.IsNone() ? PendingMissionID : ActiveMissionID; }

	// --- Where to go --------------------------------------------------------

	/** Actor the HUD marker and minimap point at; null for "check your phone" steps. */
	void SetObjectiveTarget(AActor* Target) { ObjectiveTarget = Target; }
	AActor* GetObjectiveTarget() const { return ObjectiveTarget.Get(); }

	/** The same for the side job he has taken on, if any. */
	void SetSideTarget(AActor* Target) { SideTarget = Target; }
	AActor* GetSideTarget() const { return SideTarget.Get(); }

	/** A named spot in the level (TargetPoint tagged Tag), or null. */
	static AActor* FindPlace(const UObject* WorldContext, FName Tag);

	// --- Queries ------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Mission")
	bool GetMission(FName MissionID, FRANDMission& OutMission) const;

	UFUNCTION(BlueprintPure, Category = "Mission")
	bool GetActiveMission(FRANDMission& OutMission) const;

	UFUNCTION(BlueprintPure, Category = "Mission")
	FName GetActiveMissionID() const { return ActiveMissionID; }

	// --- Delegates ----------------------------------------------------------

	UPROPERTY(BlueprintAssignable, Category = "Mission")
	FOnMissionStarted OnMissionStarted;

	UPROPERTY(BlueprintAssignable, Category = "Mission")
	FOnObjectiveComplete OnObjectiveComplete;

	UPROPERTY(BlueprintAssignable, Category = "Mission")
	FOnMissionComplete OnMissionComplete;

	UPROPERTY(BlueprintAssignable, Category = "Mission")
	FOnMissionFailed OnMissionFailed;

private:
	UPROPERTY()
	TMap<FName, FRANDMission> Missions;

	FName ActiveMissionID = NAME_None;
	FName PendingMissionID = NAME_None;
	TWeakObjectPtr<AActor> ObjectiveTarget;
	TWeakObjectPtr<AActor> SideTarget;

	/** True when every non-optional objective of the mission is complete. */
	static bool AreRequiredObjectivesComplete(const FRANDMission& Mission);
};

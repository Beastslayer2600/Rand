// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WantedComponent.h"
#include "RANDWantedResponseComponent.generated.h"

class ARANDCharacter_NPC;

UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDWantedResponseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDWantedResponseComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Response")
	int32 UnitsAtWanted = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Response")
	int32 UnitsAtManhunt = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Response")
	int32 UnitsAtBurned = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Response")
	float SpawnRadius = 1800.0f;

	/** A save has been loaded: whoever was after him belongs to the life he just left. */
	void Reset();

	/** The other rank sends this many people, with guns to match how much they mind. */
	void SendEnforcers(EHeatLevel Level);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TArray<TObjectPtr<ARANDCharacter_NPC>> ActiveUnits;

	FTimerHandle PulseTimer;

	UFUNCTION()
	void Pulse();

	UFUNCTION()
	void HandleHeatChanged(EAgency Agency, EHeatLevel OldLevel, EHeatLevel NewLevel);

	/** Officers standing over him: hold still and he is arrested, move and he may not be. */
	void CheckArrest();
	FTimerHandle ArrestTimer;
	float HeldSeconds = 0.0f;

	/** What the slower files do: the Hawks raid businesses, the other rank sends people. */
	UFUNCTION()
	void HandleHourPassed(int32 Day, int32 Hour);
	bool bHawksWarned = false;

	void BindToPlayer();
	void EnsureUnitCount(int32 Desired);
	void DespawnAll();
	ARANDCharacter_NPC* SpawnUnit(const FVector& Around, float Nearest);
};
